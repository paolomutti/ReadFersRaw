#include "live_view.h"
#include "gnuplot_out.h"
#include "palette.h"
#include "panel_map.h"
#include "png_plot.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>

void StreamClusterer::add(const RecHit& h, std::vector<RecHit>& out_cluster) {
    if (has_last_ && h.t_ns - last_t_ > window_ns_) {
        out_cluster = buf_;
        buf_.clear();
    }
    buf_.push_back(h);
    last_t_ = h.t_ns;
    has_last_ = true;
}

void StreamClusterer::flush(std::vector<RecHit>& out_cluster) {
    if (!buf_.empty()) {
        out_cluster = buf_;
        buf_.clear();
    }
    has_last_ = false;
}

void LiveView::addCluster(const std::vector<RecHit>& cluster) {
    if (grid_.empty()) grid_.assign(PANEL_DIM * PANEL_DIM, 0.0);
    for (const RecHit& h : cluster) {
        if (h.px >= 0 && h.px < PANEL_DIM && h.py >= 0 && h.py < PANEL_DIM)
            grid_[(size_t)h.py * PANEL_DIM + h.px] += h.w;
    }
}

uint64_t LiveView::totalWeight() const {
    double s = 0;
    for (double v : grid_) s += v;
    return (uint64_t)llround(s);
}

void LiveView::writeDat() {
    if (grid_.empty()) grid_.assign(PANEL_DIM * PANEL_DIM, 0.0);
    HitMap hm(PANEL_DIM, PANEL_DIM);
    for (int r = 0; r < PANEL_DIM; r++)
        for (int c = 0; c < PANEL_DIM; c++)
            hm.add(r, c, (uint64_t)llround(grid_[(size_t)r * PANEL_DIM + c]));
    std::string tmp = datPath_ + ".tmp";
    if (!hm.writeMatrixDat(tmp)) return;
    rename(tmp.c_str(), datPath_.c_str());  // atomic: gnuplot never reads a half-written file
}

bool LiveView::start(const std::string& outdir, const std::string& plotdir,
                     const std::string& name, const std::string& terminal,
                     PngBackend backend, bool mapLog) {
    outdir_ = outdir;
    plotdir_ = plotdir;
    name_ = name;
    terminal_ = terminal;
    backend_ = backend;
    mapLog_ = mapLog;
    datPath_ = outdir + "/" + name + ".dat";

    writeDat();  // initial (empty) map so the window has data immediately

    if (!gp::gnuplotAvailable()) return false;

    // driver script: replot the .dat every interval seconds, forever
    std::string gpPath = plotdir + "/" + name + "_live.gp";
    std::string s;
    char buf[64];
    s += "# live driver - started before the readout; replots every " +
         std::to_string(interval_s_) + " s\n";
    s += "set terminal " + terminal + " size 900,900 title 'live hitmap_panel'\n";
    s += "set palette defined (" + janusPaletteGnuplot() + ")\n";
    s += "set xrange [0.5:16.5]\nset yrange [0.5:16.5]\n";
    std::string xt, yt;
    for (int i = 1; i <= PANEL_DIM; i++) {
        snprintf(buf, sizeof buf, "'%d' %d%s", i - 1, i, i == PANEL_DIM ? "" : ", ");
        xt += buf;
        yt += buf;
    }
    s += "set xtics (" + xt + ")\nset ytics (" + yt + ")\n";
    s += "set xlabel 'panel x'\nset ylabel 'panel y (0 = bottom)'\n";
    s += "set cblabel 'weight (ToT/amplitude)'\n";
    s += "plot '" + datPath_ + "' matrix with image notitle\n";
    snprintf(buf, sizeof buf, "%.3f", interval_s_);
    s += "pause " + std::string(buf) + "\n";
    s += "reread\n";
    FILE* f = fopen(gpPath.c_str(), "w");
    if (!f) return false;
    fputs(s.c_str(), f);
    fclose(f);

    std::string cmd = "gnuplot '" + gpPath + "' >/dev/null 2>&1 &";
    if (system(cmd.c_str()) != 0) return false;
    window_ = true;
    printf("live: gnuplot window started on %s (terminal %s); updating %s every %.2f s\n",
           gpPath.c_str(), terminal.c_str(), datPath_.c_str(), interval_s_);
    return true;
}

bool LiveView::maybeRender(uint64_t events, uint64_t clusters) {
    auto now = std::chrono::steady_clock::now();
    if (!has_last_) { last_ = now; has_last_ = true; return false; }
    double dt = std::chrono::duration<double>(now - last_).count();
    if (dt < interval_s_) return false;
    last_ = now;

    if (window_) {
        writeDat();  // the gnuplot window replots it by itself
        printf("live: events=%llu clusters=%llu (updated %s)\n",
               (unsigned long long)events, (unsigned long long)clusters, datPath_.c_str());
        return true;
    }

    // fallback without gnuplot: re-render the PNG
    HitMap hm(PANEL_DIM, PANEL_DIM);
    for (int r = 0; r < PANEL_DIM; r++)
        for (int c = 0; c < PANEL_DIM; c++)
            hm.add(r, c, (uint64_t)llround(grid_[(size_t)r * PANEL_DIM + c]));
    std::string title = "Live hitmap_panel - cluster hit pixels, intensity = ToT/amplitude";
    gp::writeMap(outdir_, plotdir_, name_, hm, title, name_ + ".png",
                 "panel x", "panel y (0 = bottom)", "# panel y x hits", true);
    PngBackend b = backend_;
    if (b == PngBackend::Auto) b = gp::gnuplotAvailable() ? PngBackend::Gnuplot : PngBackend::Builtin;
    std::string png = plotdir_ + "/" + name_ + ".png";
    if (b == PngBackend::Gnuplot && gp::gnuplotAvailable())
        gp::runGnuplotFiles({plotdir_ + "/" + name_ + ".plt"});
    else
        png::renderMapPng(hm, mapLog_, title, png, "PANEL X", "PANEL Y", true);
    printf("live: events=%llu clusters=%llu -> %s (PNG fallback)\n",
           (unsigned long long)events, (unsigned long long)clusters, png.c_str());
    return true;
}

void LiveView::finish(uint64_t events, uint64_t clusters) {
    writeDat();
    HitMap hm(PANEL_DIM, PANEL_DIM);
    for (int r = 0; r < PANEL_DIM; r++)
        for (int c = 0; c < PANEL_DIM; c++)
            hm.add(r, c, (uint64_t)llround(grid_[(size_t)r * PANEL_DIM + c]));
    std::string title = "Live hitmap_panel - cluster hit pixels, intensity = ToT/amplitude";
    gp::writeMap(outdir_, plotdir_, name_, hm, title, name_ + ".png",
                 "panel x", "panel y (0 = bottom)", "# panel y x hits", true);
    PngBackend b = backend_;
    if (b == PngBackend::Auto) b = gp::gnuplotAvailable() ? PngBackend::Gnuplot : PngBackend::Builtin;
    if (b == PngBackend::Gnuplot && gp::gnuplotAvailable())
        gp::runGnuplotFiles({plotdir_ + "/" + name_ + ".plt"});
    else
        png::renderMapPng(hm, mapLog_, title, plotdir_ + "/" + name_ + ".png",
                          "PANEL X", "PANEL Y", true);
    printf("live: done - events=%llu clusters=%llu, final %s/%s.dat (+ .plt, + .png)\n",
           (unsigned long long)events, (unsigned long long)clusters,
           outdir_.c_str(), name_.c_str());
}
