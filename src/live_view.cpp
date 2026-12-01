#include "live_view.h"
#include "gnuplot_out.h"
#include "panel_map.h"
#include "png_plot.h"
#include <cmath>
#include <cstdio>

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

static void renderLive(const std::vector<double>& grid, const std::string& outdir,
                       const std::string& plotdir, const std::string& name,
                       PngBackend be, bool mapLog, uint64_t events, uint64_t clusters) {
    HitMap hm(PANEL_DIM, PANEL_DIM);
    for (int r = 0; r < PANEL_DIM; r++)
        for (int c = 0; c < PANEL_DIM; c++)
            hm.add(r, c, (uint64_t)llround(grid[(size_t)r * PANEL_DIM + c]));

    std::string title =
        "Live hitmap_panel - cluster hit pixels, intensity = ToT/amplitude";
    gp::writeMap(outdir, plotdir, name, hm, title, name + ".png",
                 "panel x", "panel y (0 = bottom)", "# panel y x hits", true);

    PngBackend b = be;
    if (b == PngBackend::Auto) b = gp::gnuplotAvailable() ? PngBackend::Gnuplot : PngBackend::Builtin;
    std::string plt = plotdir + "/" + name + ".plt";
    std::string png = plotdir + "/" + name + ".png";
    if (b == PngBackend::Gnuplot && gp::gnuplotAvailable()) {
        gp::runGnuplotFiles({plt});
    } else {
        png::renderMapPng(hm, mapLog, title, png, "PANEL X", "PANEL Y", true);
    }
    printf("live: events=%llu clusters=%llu -> wrote %s/%s.dat and %s (%s)\n",
           (unsigned long long)events, (unsigned long long)clusters,
           outdir.c_str(), name.c_str(), png.c_str(),
           b == PngBackend::Gnuplot ? "gnuplot" : "built-in");
}

bool LiveView::maybeRender(const std::string& outdir, const std::string& plotdir,
                           const std::string& name, PngBackend backend, bool mapLog,
                           uint64_t events, uint64_t clusters) {
    auto now = std::chrono::steady_clock::now();
    if (!has_last_) { last_ = now; has_last_ = true; return false; }
    double dt = std::chrono::duration<double>(now - last_).count();
    if (dt < interval_s_) return false;
    last_ = now;
    renderLive(grid_, outdir, plotdir, name, backend, mapLog, events, clusters);
    return true;
}

void LiveView::render(const std::string& outdir, const std::string& plotdir,
                      const std::string& name, PngBackend backend, bool mapLog,
                      uint64_t events, uint64_t clusters) {
    last_ = std::chrono::steady_clock::now();
    has_last_ = true;
    renderLive(grid_, outdir, plotdir, name, backend, mapLog, events, clusters);
}
