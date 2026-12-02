#include "options.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

void printUsage(const char* prog) {
    printf(
"rawread - reader for FERS-5200 raw files (A5202 x N on a DT5215, raw mode)\n"
"\n"
"usage: %s --input FILE.frd [--input FILE2.frd ...]\n"
"          or: %s --input-dir DIR [--ext .frd]\n"
"\n"
"options:\n"
"  --mode MODE          auto | timing | spectroscopy-timing   (default auto)\n"
"  --pixels LIST        pixels for the per-pixel histograms, e.g. \"0,5,130\"\n"
"                       (global id = link*64 + channel) or \"0:3,2:17\" (link:ch)\n"
"  --tot-min/--tot-max/--tot-bins N   ToT histogram range/bins (default 0 1024 256)\n"
"  --amp-min/--amp-max/--amp-bins N   amplitude histogram range/bins (default 0 16384 1024)\n"
"  --gain lg            use low-gain ADC for the amplitude histogram (default hg)\n"
"  --nlinks N           links (rows) of the hit map (default 8)\n"
"  --nch N              channels per board of the hit map (default 64)\n"
"  --map-log            log scale for the hit map PNG\n"
"  --panel              also write the 2x2 panel hit map (16x16) built from the\n"
"                       4 links (link i = 8x8 SiPM matrix i; matrix 0=top-left,\n"
"                       1=top-right, 2=bottom-left, 3=bottom-right) using the\n"
"                       built-in Hamamatsu pixel map (default on)\n"
"  --no-panel           do not write the panel hit map\n"
"  --panel-map FILE     custom pixel map: 64 integers, entry ch = pixel index\n"
"                       (row-major 0..63 in one 8x8 matrix) of channel ch\n"
"  --reco / --no-reco   reconstruction: sort hits by time (tstamp+ToA), cluster\n"
"                       them in a time window, compute the center of gravity\n"
"                       (weight = ToT in timing mode, amplitude otherwise) and\n"
"                       fill the oversampled virtual-pixel panel map (default on)\n"
"  --cluster-window NS  clustering time window in ns (default 100)\n"
"  --min-cluster-size N clusters with fewer hits are not used for the\n"
"                       center-of-gravity map (default 3)\n"
"  --live               live view: start a gnuplot window BEFORE reading and\n"
"                       update it while reading; shows every cluster's hit pixels\n"
"                       on hitmap_panel with intensity = ToT/amplitude\n"
"  --live-interval S    live view refresh interval in seconds (default 0.5)\n"
"  --live-terminal TERM gnuplot terminal of the live window (default wxt;\n"
"                       try x11 or qt if wxt is unavailable)\n"
"  --method cog|mle     position reconstruction: center of gravity (default)\n"
"                       or maximum likelihood on the simulated detector\n"
"                       response given by --response FILE\n"
"  --response FILE      simulated detector response for --method mle:\n"
"                       text file, optional header 'NX NY', then NX*NY*256\n"
"                       values R[node][pixel] (row-major; pixel = py*16+px);\n"
"                       node (ix,iy) = panel position ((ix+0.5)/NX, (iy+0.5)/NY)\n"
"                       of the 16x16-pixel panel; or a 3D optics map\n"
"                       'nx ny nz sx sy sz' + nx*ny*nz cells of 'ce pix_prob[0..64]';\n"
"                       or 'gaussian[:SIGMA_MM]' for a built-in Gaussian PSF\n"
"                       (96x96 nodes over the panel, default sigma = pixel-mm/2)\n"
"  --matrix N           extract a single SiPM matrix (link N, 0..3) before\n"
"                       clustering: clusters.dat, the virtual-pixel map and the\n"
"                       live view then use only that matrix (default: all)\n"
"  --pixel-mm MM        SiPM pixel pitch in mm (default 3.0)\n"
"  --virt-mm MM         virtual pixel size in mm (default 0.1)\n"
"  --out DIR            output data directory (default data)\n"
"  --plot-dir DIR       plot directory for .plt and .png (default data/plot)\n"
"  --prefix STR         prefix for output file names\n"
"  --no-png             do not render PNGs (still writes .dat/.plt)\n"
"  --png-backend B      auto | gnuplot | builtin  (default auto: gnuplot if\n"
"                       installed, else the built-in renderer)\n"
"  --gnuplot            same as --png-backend gnuplot\n"
"  --dump N             hex-dump the first N raw events to stdout\n"
"  --stats-only         only print readout statistics\n"
"  -h, --help           this help\n"
"\n"
"outputs (all .dat files are gnuplot-readable):\n"
"  <out>/<prefix>tot_hist_pixel_<id>.dat (+ .plt, + data/plot/*.png)\n"
"  <out>/<prefix>amp_hist_pixel_<id>.dat (+ .plt, + png)\n"
"  <out>/<prefix>hitmap.dat (gnuplot matrix) and <prefix>hitmap_xyz.dat\n"
"  <out>/<prefix>summary.txt\n",
    prog, prog);
}

bool parsePixels(const std::string& s, int nch, std::vector<int>& out) {
    size_t i = 0;
    while (i < s.size()) {
        size_t j = s.find(',', i);
        if (j == std::string::npos) j = s.size();
        std::string tok = s.substr(i, j - i);
        i = j + 1;
        if (tok.empty()) continue;
        size_t colon = tok.find(':');
        if (colon != std::string::npos) {
            int link = atoi(tok.substr(0, colon).c_str());
            int ch = atoi(tok.substr(colon + 1).c_str());
            if (link < 0 || link > 7 || ch < 0 || ch >= nch) {
                fprintf(stderr, "error: bad pixel '%s'\n", tok.c_str());
                return false;
            }
            out.push_back(link * nch + ch);
        } else {
            int g = atoi(tok.c_str());
            if (g < 0) { fprintf(stderr, "error: bad pixel '%s'\n", tok.c_str()); return false; }
            out.push_back(g);
        }
    }
    return true;
}

static bool needVal(int argc, char** argv, int& i, const char*& v) {
    if (i + 1 >= argc) { fprintf(stderr, "error: missing value for %s\n", argv[i]); return false; }
    v = argv[++i];
    return true;
}

bool parseOptions(int argc, char** argv, Options& o) {
    for (int i = 1; i < argc; i++) {
        const char* a = argv[i];
        const char* v = nullptr;
        if (!strcmp(a, "-h") || !strcmp(a, "--help")) { printUsage(argv[0]); exit(0); }
        else if (!strcmp(a, "--input")) { if (!needVal(argc, argv, i, v)) return false; o.inputs.push_back(v); }
        else if (!strcmp(a, "--input-dir")) { if (!needVal(argc, argv, i, v)) return false; o.inputDir = v; }
        else if (!strcmp(a, "--ext")) { if (!needVal(argc, argv, i, v)) return false; o.ext = v; }
        else if (!strcmp(a, "--mode")) { if (!needVal(argc, argv, i, v)) return false;
            if (!parseAcqMode(v, o.mode)) { fprintf(stderr, "error: bad --mode '%s'\n", v); return false; } }
        else if (!strcmp(a, "--pixels")) { if (!needVal(argc, argv, i, v)) return false;
            if (!parsePixels(v, o.nch, o.pixels)) return false; }
        else if (!strcmp(a, "--tot-min")) { if (!needVal(argc, argv, i, v)) return false; o.totMin = atof(v); }
        else if (!strcmp(a, "--tot-max")) { if (!needVal(argc, argv, i, v)) return false; o.totMax = atof(v); }
        else if (!strcmp(a, "--tot-bins")) { if (!needVal(argc, argv, i, v)) return false; o.totBins = atoi(v); }
        else if (!strcmp(a, "--amp-min")) { if (!needVal(argc, argv, i, v)) return false; o.ampMin = atof(v); }
        else if (!strcmp(a, "--amp-max")) { if (!needVal(argc, argv, i, v)) return false; o.ampMax = atof(v); }
        else if (!strcmp(a, "--amp-bins")) { if (!needVal(argc, argv, i, v)) return false; o.ampBins = atoi(v); }
        else if (!strcmp(a, "--gain")) { if (!needVal(argc, argv, i, v)) return false;
            if (!strcmp(v, "lg")) o.gainLg = true; else if (!strcmp(v, "hg")) o.gainLg = false;
            else { fprintf(stderr, "error: --gain must be hg|lg\n"); return false; } }
        else if (!strcmp(a, "--nlinks")) { if (!needVal(argc, argv, i, v)) return false; o.nlinks = atoi(v); }
        else if (!strcmp(a, "--nch")) { if (!needVal(argc, argv, i, v)) return false; o.nch = atoi(v); }
        else if (!strcmp(a, "--map-log")) { o.mapLog = true; }
        else if (!strcmp(a, "--panel")) { o.panel = true; }
        else if (!strcmp(a, "--no-panel")) { o.panel = false; }
        else if (!strcmp(a, "--panel-map")) { if (!needVal(argc, argv, i, v)) return false; o.panelMapFile = v; }
        else if (!strcmp(a, "--reco")) { o.reco = true; }
        else if (!strcmp(a, "--no-reco")) { o.reco = false; }
        else if (!strcmp(a, "--cluster-window")) { if (!needVal(argc, argv, i, v)) return false; o.clusterWindowNs = atof(v); }
        else if (!strcmp(a, "--min-cluster-size")) { if (!needVal(argc, argv, i, v)) return false; o.minClusterSize = atoi(v); }
        else if (!strcmp(a, "--live")) { o.live = true; }
        else if (!strcmp(a, "--live-interval")) { if (!needVal(argc, argv, i, v)) return false; o.liveIntervalS = atof(v); }
        else if (!strcmp(a, "--live-terminal")) { if (!needVal(argc, argv, i, v)) return false; o.liveTerminal = v; }
        else if (!strcmp(a, "--method")) { if (!needVal(argc, argv, i, v)) return false;
            if (v == std::string("cog") || v == std::string("mle")) o.method = v;
            else { fprintf(stderr, "error: --method must be cog|mle\n"); return false; } }
        else if (!strcmp(a, "--response")) { if (!needVal(argc, argv, i, v)) return false; o.responseFile = v; }
        else if (!strcmp(a, "--matrix")) { if (!needVal(argc, argv, i, v)) return false;
            o.matrix = atoi(v);
            if (o.matrix < -1 || o.matrix > 3) { fprintf(stderr, "error: --matrix must be -1..3\n"); return false; } }
        else if (!strcmp(a, "--pixel-mm")) { if (!needVal(argc, argv, i, v)) return false; o.pixelMm = atof(v); }
        else if (!strcmp(a, "--virt-mm")) { if (!needVal(argc, argv, i, v)) return false; o.virtMm = atof(v); }
        else if (!strcmp(a, "--out")) { if (!needVal(argc, argv, i, v)) return false; o.outdir = v; }
        else if (!strcmp(a, "--plot-dir")) { if (!needVal(argc, argv, i, v)) return false; o.plotdir = v; }
        else if (!strcmp(a, "--prefix")) { if (!needVal(argc, argv, i, v)) return false; o.prefix = v; }
        else if (!strcmp(a, "--no-png")) { o.makePng = false; }
        else if (!strcmp(a, "--gnuplot")) { o.pngBackend = PngBackend::Gnuplot; }
        else if (!strcmp(a, "--png-backend")) { if (!needVal(argc, argv, i, v)) return false;
            if (!strcmp(v, "auto")) o.pngBackend = PngBackend::Auto;
            else if (!strcmp(v, "gnuplot")) o.pngBackend = PngBackend::Gnuplot;
            else if (!strcmp(v, "builtin")) o.pngBackend = PngBackend::Builtin;
            else { fprintf(stderr, "error: --png-backend must be auto|gnuplot|builtin\n"); return false; } }
        else if (!strcmp(a, "--dump")) { if (!needVal(argc, argv, i, v)) return false; o.dump = atoi(v); }
        else if (!strcmp(a, "--stats-only")) { o.statsOnly = true; }
        else { fprintf(stderr, "error: unknown option '%s'\n", a); printUsage(argv[0]); return false; }
    }
    if (o.inputs.empty() && o.inputDir.empty()) {
        o.inputDir = "data";  // default: scan ./data for raw files
    }
    if (o.pixels.empty()) o.pixels.push_back(0);  // default pixel: link0 ch0
    return true;
}
