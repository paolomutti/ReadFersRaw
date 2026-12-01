#include "reconstruction.h"
#include "mle.h"
#include "panel_map.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>

std::vector<Cluster> clusterHits(std::vector<RecHit>& hits, double window_ns) {
    std::sort(hits.begin(), hits.end(),
              [](const RecHit& a, const RecHit& b) { return a.t_ns < b.t_ns; });
    std::vector<Cluster> out;
    size_t i = 0;
    while (i < hits.size()) {
        size_t j = i + 1;
        while (j < hits.size() && hits[j].t_ns - hits[j - 1].t_ns <= window_ns) j++;
        Cluster c;
        c.link = hits[i].link;
        c.t_ns = hits[i].t_ns;
        c.nhits = j - i;
        double sw = 0, sx = 0, sy = 0;
        std::map<int, double> pw;
        for (size_t k = i; k < j; k++) {
            sw += hits[k].w;
            sx += hits[k].w * hits[k].x_mm;
            sy += hits[k].w * hits[k].y_mm;
            pw[hits[k].py * PANEL_DIM + hits[k].px] += hits[k].w;
        }
        c.pixW.assign(pw.begin(), pw.end());
        if (sw > 0) {
            c.x_mm = sx / sw;
            c.y_mm = sy / sw;
        } else {  // unweighted mean if all weights are zero
            double mx = 0, my = 0;
            for (size_t k = i; k < j; k++) { mx += hits[k].x_mm; my += hits[k].y_mm; }
            c.x_mm = mx / (j - i);
            c.y_mm = my / (j - i);
        }
        c.w = sw;
        out.push_back(c);
        i = j;
    }
    return out;
}

HitMap buildVirtualMap(const std::vector<Cluster>& clusters,
                       double pixel_mm, double virt_mm,
                       size_t minSize, size_t* nUsed,
                       const ResponseMap* mle) {
    int os = (int)llround(pixel_mm / virt_mm);
    if (os < 1) os = 1;
    int V = PANEL_DIM * os;
    HitMap map(V, V);
    size_t used = 0;
    for (const Cluster& c : clusters) {
        if (c.nhits < minSize) continue;  // too small for position reconstruction
        double px_mm = c.x_mm, py_mm = c.y_mm;
        if (mle && c.mle_x >= 0) { px_mm = c.mle_x; py_mm = c.mle_y; }
        int vx = (int)std::floor(px_mm / virt_mm);
        int vy = (int)std::floor(py_mm / virt_mm);
        if (vx < 0) vx = 0;
        if (vx >= V) vx = V - 1;
        if (vy < 0) vy = 0;
        if (vy >= V) vy = V - 1;
        map.add(vy, vx, 1);  // one hit per cluster in the virtual-pixel grid
        used++;
    }
    if (nUsed) *nUsed = used;
    return map;
}

bool writeClustersDat(const std::string& path, const std::vector<Cluster>& clusters) {
    FILE* f = fopen(path.c_str(), "w");
    if (!f) return false;
    fprintf(f, "# link t_ns cog_x_mm cog_y_mm weight nhits mle_x_mm mle_y_mm\n");
    for (const Cluster& c : clusters)
        fprintf(f, "%d %.3f %.4f %.4f %.1f %zu %.4f %.4f\n",
                c.link, c.t_ns, c.x_mm, c.y_mm, c.w, c.nhits, c.mle_x, c.mle_y);
    fclose(f);
    return true;
}
