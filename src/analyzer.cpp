#include "analyzer.h"
#include "event_decoder.h"
#include "fers_format.h"
#include "gnuplot_out.h"
#include "live_view.h"
#include "panel_map.h"
#include "png_plot.h"
#include "projection.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>

// Cluster/COG weight of a hit: ToT in timing mode, ADC amplitude otherwise.
static double hitWeight(const Hit& h, AcqMode mode, bool gainLg) {
    if (mode == AcqMode::Timing) return h.has_tot ? (double)h.tot_lsb : 1.0;
    if (h.has_energy) return gainLg ? (double)h.energy_lg : (double)h.energy_hg;
    return h.has_tot ? (double)h.tot_lsb : 1.0;
}
#include <cinttypes>
#include <cstdio>
#include <cstring>
#include <functional>
#include <dirent.h>
#include <map>
#include <sys/stat.h>

static void mkdirs(const std::string& p) {
    std::string cur;
    for (size_t i = 0; i < p.size(); i++) {
        cur += p[i];
        if (p[i] == '/' || i + 1 == p.size()) {
            if (!cur.empty() && cur != "/") mkdir(cur.c_str(), 0755);
        }
    }
}

static std::vector<std::string> listFiles(const std::string& dir, const std::string& ext) {
    std::vector<std::string> out;
    DIR* d = opendir(dir.c_str());
    if (!d) return out;
    struct dirent* e;
    while ((e = readdir(d))) {
        std::string fn = e->d_name;
        if (fn.size() > ext.size() && fn.substr(fn.size() - ext.size()) == ext)
            out.push_back(dir + "/" + fn);
    }
    closedir(d);
    std::sort(out.begin(), out.end());
    return out;
}

Analyzer::Analyzer(const Options& o)
    : opt_(o), map_(o.nlinks, o.nch) {
    for (size_t i = 0; i < o.pixels.size(); i++) {
        totH_.emplace_back(o.totMin, o.totMax, o.totBins);
        ampH_.emplace_back(o.ampMin, o.ampMax, o.ampBins);
    }
}

void Analyzer::dumpEvent(const RawEvent& ev) {
    printf("event link=%d node=%d dqf=0x%02X size=%u trgid=%" PRIu64 " tstamp=%" PRIu64 "\n",
           ev.link, ev.node, ev.dqf, ev.evsize, ev.trgid, ev.tstamp);
    for (size_t i = 0; i < ev.payload.size(); i++)
        printf("  [%3zu] 0x%08X\n", i, ev.payload[i]);
}

int Analyzer::run() {
    if (!opt_.inputs.empty()) {
        inputFiles_ = opt_.inputs;
    } else {
        inputFiles_ = listFiles(opt_.inputDir, opt_.ext);
        if (inputFiles_.empty()) {
            fprintf(stderr, "error: no '*%s' files found in '%s' (use --input or --input-dir)\n",
                    opt_.ext.c_str(), opt_.inputDir.c_str());
            return 1;
        }
    }
    printf("input files:\n");
    for (auto& f : inputFiles_) printf("  %s\n", f.c_str());

    std::map<int, size_t> sel;  // global pixel id -> index in opt_.pixels
    for (size_t i = 0; i < opt_.pixels.size(); i++) sel[opt_.pixels[i]] = i;
    int dumped = 0;

    pmap_ = HAMAMATSU_PANEL_MAP;
    {
        std::string merr;
        if (!opt_.panelMapFile.empty() && !loadPanelMapFile(opt_.panelMapFile, pmap_, merr))
            fprintf(stderr, "warning: %s; using the built-in Hamamatsu panel map\n", merr.c_str());
    }

    if (opt_.reco && opt_.method == "mle") {
        if (opt_.responseFile.empty()) {
            fprintf(stderr, "error: --method mle requires --response FILE (simulated detector responses)\n");
            return 1;
        }
        std::string rerr, rdesc = opt_.responseFile;
        bool ok;
        if (opt_.responseFile == "gaussian" || opt_.responseFile.rfind("gaussian:", 0) == 0) {
            double sigma = opt_.pixelMm / 2.0;
            if (opt_.responseFile.size() > 9) {
                sigma = atof(opt_.responseFile.c_str() + 9);
                if (!(sigma > 0)) {
                    fprintf(stderr, "error: invalid sigma in --response %s\n",
                            opt_.responseFile.c_str());
                    return 1;
                }
            }
            ok = resp_.makeGaussian(96, 96, sigma, opt_.pixelMm);
            char b[64];
            snprintf(b, sizeof b, "gaussian, sigma=%.3f mm", sigma);
            rdesc = b;
        } else {
            ok = resp_.load(opt_.responseFile, pmap_, opt_.matrix, opt_.pixelMm, rerr);
        }
        if (!ok) {
            fprintf(stderr, "error: %s\n", rerr.empty() ? "cannot build gaussian response" : rerr.c_str());
            return 1;
        }
        haveResp_ = true;
        printf("  response map: %dx%d nodes, step %.3f mm (%s%s)\n",
               resp_.nx(), resp_.ny(), resp_.nx() > 0 ? (PANEL_DIM * opt_.pixelMm) / resp_.nx() : 0.0,
               rdesc.c_str(), opt_.matrix >= 0 ? ", single matrix" : "");
        {
            double rsx = resp_.spanX(), rsy = resp_.spanY();
            double pside = PANEL_DIM * opt_.pixelMm;
            if (std::fabs(rsx - pside) > 1e-6 || std::fabs(rsy - pside) > 1e-6)
                printf("  note: response lattice spans %.3f x %.3f mm but the panel is %.1f mm "
                       "(16 x --pixel-mm %.3f); consider --pixel-mm %.4f\n",
                       rsx, rsy, pside, opt_.pixelMm, rsx / PANEL_DIM);
        }
    }

    std::unique_ptr<StreamClusterer> streamCl;
    std::unique_ptr<LiveView> live;
    uint64_t liveClusters = 0;
    if (opt_.live) {
        if (opt_.panel) {
            mkdirs(opt_.outdir);
            mkdirs(opt_.plotdir);
            streamCl.reset(new StreamClusterer(opt_.clusterWindowNs));
            live.reset(new LiveView(opt_.liveIntervalS));
            // the gnuplot window must be up before the readout starts
            if (!live->start(opt_.outdir, opt_.plotdir, opt_.prefix + "live_hitmap_panel",
                             opt_.liveTerminal, opt_.pngBackend, opt_.mapLog))
                fprintf(stderr, "note: live gnuplot window not started (gnuplot missing or "
                                "terminal '%s' unavailable?); falling back to PNG updates every %.2f s\n",
                        opt_.liveTerminal.c_str(), opt_.liveIntervalS);
        } else {
            fprintf(stderr, "warning: --live requires the panel map (--panel); ignoring --live\n");
        }
    }

    RawFileReader reader;
    reader.readFiles(inputFiles_, [&](const RawEvent& ev) {
        if (dumped < opt_.dump) { dumpEvent(ev); dumped++; }
        DecodedEvent dec;
        if (!decodeEvent(ev, opt_.mode, dec)) {
            if (isDataDqf(ev.dqf)) skippedByMode_++;
            return;
        }
        decodedEvents_++;
        for (const Hit& h : dec.hits) {
            hits_++;
            map_.add(h.link, h.ch);
            if (opt_.panel && opt_.reco) {
                int px, py;
                if ((opt_.matrix < 0 || h.link == opt_.matrix) &&
                    panelXY(pmap_, h.link, h.ch, px, py)) {
                    RecHit r;
                    r.link = h.link;
                    r.px = px;
                    r.py = py;
                    r.t_ns = (double)ev.tstamp * CLK_PERIOD_5202_NS
                           + (double)h.toa_lsb * TOA_LSB_NS;
                    r.x_mm = (px + 0.5) * opt_.pixelMm;
                    r.y_mm = (py + 0.5) * opt_.pixelMm;
                    r.w = hitWeight(h, opt_.mode, opt_.gainLg);
                    recHits_.push_back(r);
                    if (streamCl) {
                        std::vector<RecHit> out;
                        streamCl->add(r, out);
                        if (!out.empty()) {
                            live->addCluster(out);
                            liveClusters++;
                            if ((liveClusters & 0x3FF) == 0)
                                live->maybeRender(stats_.events, liveClusters);
                        }
                    }
                }
            }
            if (h.ch >= opt_.nch) { badChannelHits_++; continue; }
            int g = h.link * opt_.nch + h.ch;
            auto it = sel.find(g);
            if (it == sel.end()) continue;
            size_t idx = it->second;
            if (h.has_tot) totH_[idx].fill(h.tot_lsb);
            if (h.has_energy) ampH_[idx].fill(opt_.gainLg ? h.energy_lg : h.energy_hg);
        }
    }, &stats_);

    if (streamCl) {
        std::vector<RecHit> out;
        streamCl->flush(out);
        if (!out.empty()) {
            live->addCluster(out);
            liveClusters++;
        }
        live->finish(stats_.events, liveClusters);
    }

    if (opt_.panel && opt_.reco && !recHits_.empty()) {
        if (opt_.matrix >= 0)
            printf("  reconstruction restricted to matrix/link %d\n", opt_.matrix);
        clusters_ = clusterHits(recHits_, opt_.clusterWindowNs);
        if (haveResp_) {
            for (Cluster& c : clusters_) {
                double ll;
                auto pos = resp_.estimate(c.pixW, ll);
                c.mle_x = pos.first;
                c.mle_y = pos.second;
                if (getenv("DEBUG_MLE")) {
                    fprintf(stderr, "DBG cluster nhits=%zu pixW:", c.nhits);
                    for (auto& pw : c.pixW)
                        if (pw.second > 0)
                            fprintf(stderr, " (q=%d[px=%d,py=%d] w=%.1f)",
                                    pw.first, pw.first % 16, pw.first / 16, pw.second);
                    fprintf(stderr, " -> (%.2f,%.2f) ll=%.3f\n", pos.first, pos.second, ll);
                }
            }
        }
        size_t used = 0;
        virtMap_ = buildVirtualMap(clusters_, opt_.pixelMm, opt_.virtMm,
                                   (size_t)opt_.minClusterSize, &used,
                                   haveResp_ ? &resp_ : nullptr);
        haveVirt_ = true;
        printf("  reconstruction: %zu hits -> %zu clusters (window %.1f ns, %zu used for the COG map, min size %d, virtual pixels %.1f mm)\n",
               recHits_.size(), clusters_.size(), opt_.clusterWindowNs, used,
               opt_.minClusterSize, opt_.virtMm);
    }

    printf("\nreadout statistics:\n");
    printf("  files: %" PRIu64 "  blocks: %" PRIu64 "  events: %" PRIu64 "  decoded: %" PRIu64 "  hits: %" PRIu64 "\n",
           stats_.files, stats_.blocks, stats_.events, decodedEvents_, hits_);
    printf("  skipped words (resync/fillers): %" PRIu64 "  crc errors: %" PRIu64 "\n",
           stats_.skipped_words, stats_.crc_errors);
    for (auto& kv : stats_.per_link)
        printf("  link %d: %" PRIu64 " events\n", kv.first, kv.second);
    for (auto& kv : stats_.per_dqf)
        printf("  dqf 0x%02X: %" PRIu64 " events\n", kv.first, kv.second);
    if (badChannelHits_ > 0)
        printf("  WARNING: %" PRIu64 " hits with channel >= %d (payload layout mismatch?)\n",
               badChannelHits_, opt_.nch);
    if (skippedByMode_ > 0)
        printf("  note: %" PRIu64 " data events were skipped by --mode %s "
               "(see the dqf list above; use --mode auto to decode every data event)\n",
               skippedByMode_, acqModeName(opt_.mode));

    if (opt_.statsOnly) return 0;
    writeOutputs();
    return 0;
}

void Analyzer::writeOutputs() {
    mkdirs(opt_.outdir);
    mkdirs(opt_.plotdir);

    const std::string pre = opt_.prefix;

    // 1) write all gnuplot-readable data files and .plt scripts
    std::vector<std::string> pltPaths;                 // scripts to run through gnuplot
    std::vector<std::function<void()>> builtinJobs;    // fallback PNG renders

    for (size_t i = 0; i < opt_.pixels.size(); i++) {
        int g = opt_.pixels[i];
        int link = g / opt_.nch, ch = g % opt_.nch;

        std::string totName = pre + "tot_hist_pixel_" + std::to_string(g);
        std::string ampName = pre + "amp_hist_pixel_" + std::to_string(g);
        char title[256];

        snprintf(title, sizeof title, "ToT histogram - pixel %d (link %d, ch %d)", g, link, ch);
        if (gp::writeHist(opt_.outdir, opt_.plotdir, totName, totH_[i], title,
                          "ToT [LSB]", totName + ".png")) {
            printf("wrote %s/%s.dat (+ .plt)\n", opt_.outdir.c_str(), totName.c_str());
            pltPaths.push_back(opt_.plotdir + "/" + totName + ".plt");
            const Hist1D* h = &totH_[i];
            std::string t = title, xl = "ToT [LSB]", pp = opt_.plotdir + "/" + totName + ".png";
            builtinJobs.push_back([h, t, xl, pp]() { png::renderHistPng(*h, t, xl, pp); });
        }

        snprintf(title, sizeof title, "ADC amplitude histogram - pixel %d (link %d, ch %d)", g, link, ch);
        std::string ampXl = std::string("ADC amplitude [counts, ") + (opt_.gainLg ? "LG" : "HG") + "]";
        if (gp::writeHist(opt_.outdir, opt_.plotdir, ampName, ampH_[i], title, ampXl, ampName + ".png")) {
            printf("wrote %s/%s.dat (+ .plt)\n", opt_.outdir.c_str(), ampName.c_str());
            pltPaths.push_back(opt_.plotdir + "/" + ampName + ".plt");
            const Hist1D* h = &ampH_[i];
            std::string t = title, pp = opt_.plotdir + "/" + ampName + ".png";
            builtinJobs.push_back([h, t, ampXl, pp]() { png::renderHistPng(*h, t, ampXl, pp); });
        }
    }

    std::string mapName = pre + "hitmap";
    if (gp::writeMap(opt_.outdir, opt_.plotdir, mapName, map_,
                     "Hits per pixel (rows = optical link, cols = channel)", mapName + ".png")) {
        printf("wrote %s/%s.dat (+ _xyz.dat, + .plt)\n", opt_.outdir.c_str(), mapName.c_str());
        pltPaths.push_back(opt_.plotdir + "/" + mapName + ".plt");
        const HitMap* m = &map_;
        bool lg = opt_.mapLog;
        std::string pp = opt_.plotdir + "/" + mapName + ".png";
        builtinJobs.push_back([m, lg, pp]() { png::renderMapPng(*m, lg, "Hits per pixel (link x channel)", pp); });
    }

    // 2x2 panel of 8x8 SiPM matrices (link i = matrix i, Hamamatsu pixel map)
    if (opt_.panel) {
        std::string perr;
        HitMap panel = buildPanelMap(map_, pmap_, perr);
        if (!perr.empty()) {
            fprintf(stderr, "warning: panel hit map not built: %s\n", perr.c_str());
        } else {
            std::string panelName = pre + "hitmap_panel";
            std::string ptitle =
                "Hits per panel pixel (2x2 of 8x8 SiPM: matrix 0=TL, 1=TR, 2=BL, 3=BR)";
            if (gp::writeMap(opt_.outdir, opt_.plotdir, panelName, panel, ptitle,
                             panelName + ".png", "panel column x", "panel row y (0 = bottom)",
                             "# panel y x hits", true)) {
                printf("wrote %s/%s.dat (+ _xyz.dat, + .plt)\n",
                       opt_.outdir.c_str(), panelName.c_str());
                pltPaths.push_back(opt_.plotdir + "/" + panelName + ".plt");
                bool lg = opt_.mapLog;
                std::string pp = opt_.plotdir + "/" + panelName + ".png";
                builtinJobs.push_back([panel, lg, ptitle, pp]() {
                    png::renderMapPng(panel, lg, ptitle, pp, "PANEL X", "PANEL Y", true);
                });
            }
        }
    }

    // reconstruction: clusters + center of gravity on oversampled virtual pixels
    if (opt_.panel && opt_.reco && haveVirt_) {
        std::string clName = pre + "clusters";
        if (writeClustersDat(opt_.outdir + "/" + clName + ".dat", clusters_))
            printf("wrote %s/%s.dat (%zu clusters)\n",
                   opt_.outdir.c_str(), clName.c_str(), clusters_.size());

        char vtitle[256];
        snprintf(vtitle, sizeof vtitle,
                 "%s on %.1fx%.1f mm virtual pixels (1 hit/cluster, min size %d, cluster weight: %s)",
                 opt_.method == "mle" ? "MLE position" : "Center of gravity",
                 opt_.virtMm, opt_.virtMm, opt_.minClusterSize,
                 opt_.mode == AcqMode::Timing ? "ToT" : "amplitude");
        std::string vName = pre + "hitmap_panel_virt";
        if (gp::writeMap(opt_.outdir, opt_.plotdir, vName, virtMap_, vtitle,
                         vName + ".png", "virtual pixel x", "virtual pixel y (0 = bottom)",
                         "# virtual pixel y x hits", true)) {
            printf("wrote %s/%s.dat (+ _xyz.dat, + .plt)\n", opt_.outdir.c_str(), vName.c_str());
            pltPaths.push_back(opt_.plotdir + "/" + vName + ".plt");
            bool lg = opt_.mapLog;
            std::string pp = opt_.plotdir + "/" + vName + ".png";
            builtinJobs.push_back([vm = virtMap_, lg, vt = std::string(vtitle), pp]() {
                png::renderMapPng(vm, lg, vt, pp, "VIRT X", "VIRT Y", true);
            });
        }

        // x/y projections of the virtual map in virtual-pixel units, each
        // fitted with a Gaussian (outputs sigma and FWHM, in px and mm)
        Hist1D projs[2] = {projectX(virtMap_, 1.0), projectY(virtMap_, 1.0)};
        GaussFit fits[2] = {fitGaussian(projs[0]), fitGaussian(projs[1])};
        for (int axis = 0; axis < 2; axis++) {
            const char* ax = axis == 0 ? "x" : "y";
            std::string pn = pre + "hitmap_panel_virt_proj_" + ax;
            char ptitle[256];
            snprintf(ptitle, sizeof ptitle,
                     "Virtual hit map %s projection (1 hit/cluster, 1 px = %.1f mm)",
                     ax, opt_.virtMm);
            std::string xl = std::string("virtual pixel ") + ax;
            if (gp::writeProj(opt_.outdir, opt_.plotdir, pn, projs[axis], ptitle, xl,
                              pn + ".png", &fits[axis])) {
                printf("wrote %s/%s.dat (+ _fit.dat, + .plt)\n",
                       opt_.outdir.c_str(), pn.c_str());
                pltPaths.push_back(opt_.plotdir + "/" + pn + ".plt");
                std::string pp = opt_.plotdir + "/" + pn + ".png";
                std::string t = ptitle;
                builtinJobs.push_back([h = projs[axis], t, xl, pp]() {
                    png::renderHistPng(h, t, xl, pp);
                });
            }
            char line[384];
            if (fits[axis].ok)
                snprintf(line, sizeof line,
                         "virt proj %s: gaussian fit amp=%.1f mu=%.2f px sigma=%.3f px "
                         "(%.3f mm) FWHM=%.3f mm (%.1f px) bg=%.1f chi2/dof=%.2f/%d",
                         ax, fits[axis].amp, fits[axis].mu, fits[axis].sigma,
                         fits[axis].sigma * opt_.virtMm, fits[axis].fwhm() * opt_.virtMm,
                         fits[axis].fwhm(), fits[axis].bg, fits[axis].chi2, fits[axis].ndof);
            else
                snprintf(line, sizeof line, "virt proj %s: gaussian fit failed (empty projection?)", ax);
            extraSummary_.push_back(line);
            printf("  %s\n", line);
        }
    }

    // 2) produce the PNGs in plotdir
    if (opt_.makePng) {
        PngBackend be = opt_.pngBackend;
        if (be == PngBackend::Auto)
            be = gp::gnuplotAvailable() ? PngBackend::Gnuplot : PngBackend::Builtin;
        if (be == PngBackend::Gnuplot) {
            if (gp::gnuplotAvailable()) {
                int n = gp::runGnuplotFiles(pltPaths);
                printf("gnuplot: %d/%zu plot scripts executed -> PNGs in %s\n",
                       n, pltPaths.size(), opt_.plotdir.c_str());
            } else {
                fprintf(stderr, "warning: --png-backend gnuplot but gnuplot is not installed; no PNGs written\n");
            }
        } else {
            for (auto& j : builtinJobs) j();
            printf("built-in renderer: %zu PNGs written to %s (install gnuplot for nicer plots via .plt)\n",
                   builtinJobs.size(), opt_.plotdir.c_str());
        }
    }

    // summary
    std::string sp = opt_.outdir + "/" + pre + "summary.txt";
    FILE* f = fopen(sp.c_str(), "w");
    if (f) {
        fprintf(f, "files: %llu\nblocks: %llu\nevents: %llu\ndecoded events: %llu\nhits: %llu\n",
                (unsigned long long)stats_.files, (unsigned long long)stats_.blocks,
                (unsigned long long)stats_.events, (unsigned long long)decodedEvents_,
                (unsigned long long)hits_);
        if (skippedByMode_ > 0)
            fprintf(f, "skipped by --mode %s: %llu\n", acqModeName(opt_.mode),
                    (unsigned long long)skippedByMode_);
        for (size_t i = 0; i < opt_.pixels.size(); i++) {
            int g = opt_.pixels[i];
            fprintf(f, "pixel %d (link %d ch %d): tot entries=%llu amp entries=%llu\n",
                    g, g / opt_.nch, g % opt_.nch,
                    (unsigned long long)totH_[i].entries(),
                    (unsigned long long)ampH_[i].entries());
        }
        for (const std::string& l : extraSummary_) fprintf(f, "%s\n", l.c_str());
        fclose(f);
        printf("wrote %s\n", sp.c_str());
    }

    if (opt_.makePng && opt_.pngBackend == PngBackend::Auto && gp::gnuplotAvailable())
        printf("note: re-run anytime with `make plots` to re-render all data/plot/*.plt with gnuplot\n");
}
