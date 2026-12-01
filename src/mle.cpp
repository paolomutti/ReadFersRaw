#include "mle.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>

bool ResponseMap::load(const std::string& path, double panel_mm, std::string& err) {
    FILE* f = fopen(path.c_str(), "r");
    if (!f) { err = "cannot open '" + path + "'"; return false; }
    std::vector<double> tok;
    {
        std::string line;
        char buf[65536];
        while (fgets(buf, sizeof buf, f)) {
            line = buf;
            size_t h = line.find('#');
            if (h != std::string::npos) line.erase(h);
            std::istringstream ss(line);
            double v;
            while (ss >> v) tok.push_back(v);
        }
        fclose(f);
    }
    if (tok.empty()) { err = "empty response file '" + path + "'"; return false; }

    size_t off = 0;
    long nx = 0, ny = 0;
    // optional header "NX NY"
    if (tok.size() >= 2 && tok[0] == std::floor(tok[0]) && tok[1] == std::floor(tok[1]) &&
        tok.size() == 2 + (size_t)tok[0] * (size_t)tok[1] * 256) {
        nx = (long)tok[0];
        ny = (long)tok[1];
        off = 2;
    } else {
        if (tok.size() % 256 != 0) {
            err = "response file '" + path + "' has " + std::to_string(tok.size()) +
                  " values, not a multiple of 256 (16x16 pixels)";
            return false;
        }
        long k = (long)(tok.size() / 256);
        long s = (long)std::llround(std::sqrt((double)k));
        if (s * s != k) {
            err = "response file '" + path + "' has " + std::to_string(k) +
                  " positions, not a square grid (add a 'NX NY' header)";
            return false;
        }
        nx = ny = s;
    }
    if (nx <= 0 || ny <= 0) { err = "bad response grid size"; return false; }

    nx_ = (int)nx;
    ny_ = (int)ny;
    panel_mm_ = panel_mm;
    r_.assign((size_t)nx * ny * 256, 0.0f);
    for (size_t i = 0; i < r_.size(); i++) {
        double v = tok[off + i];
        if (v < 0) v = 0;
        r_[i] = (float)v;
    }
    return true;
}

double ResponseMap::logLAt(double x_mm, double y_mm,
                           const std::vector<std::pair<int, double>>& pixW) const {
    const double eps = 1e-12;
    double gx = x_mm / panel_mm_ * nx_ - 0.5;
    double gy = y_mm / panel_mm_ * ny_ - 0.5;
    if (gx < 0) gx = 0;
    if (gy < 0) gy = 0;
    if (gx > nx_ - 1) gx = nx_ - 1.000001;
    if (gy > ny_ - 1) gy = ny_ - 1.000001;
    int ix = (int)std::floor(gx), iy = (int)std::floor(gy);
    if (ix > nx_ - 2) ix = nx_ - 2;
    if (iy > ny_ - 2) iy = ny_ - 2;
    if (ix < 0) ix = 0;
    if (iy < 0) iy = 0;
    double fx = gx - ix, fy = gy - iy;

    double ll = 0;
    for (const auto& pw : pixW) {
        int p = pw.first;
        double r00 = at(iy * nx_ + ix, p);
        double r10 = at(iy * nx_ + ix + 1, p);
        double r01 = at((iy + 1) * nx_ + ix, p);
        double r11 = at((iy + 1) * nx_ + ix + 1, p);
        double r = (r00 * (1 - fx) + r10 * fx) * (1 - fy) +
                   (r01 * (1 - fx) + r11 * fx) * fy;
        ll += pw.second * std::log(r + eps);
    }
    return ll;
}

std::pair<double, double> ResponseMap::estimate(
        const std::vector<std::pair<int, double>>& pixW, double& bestLogL) const {
    const double eps = 1e-12;
    // global search over the response grid nodes
    double best = -1e300;
    int bx = 0, by = 0;
    for (int iy = 0; iy < ny_; iy++) {
        for (int ix = 0; ix < nx_; ix++) {
            int pos = iy * nx_ + ix;
            double ll = 0;
            for (const auto& pw : pixW)
                ll += pw.second * std::log(at(pos, pw.first) + eps);
            if (ll > best) { best = ll; bx = ix; by = iy; }
        }
    }
    // local refinement: 21x21 sub-grid around the best node (+-1 node, /10 steps)
    double x0 = (bx + 0.5) * panel_mm_ / nx_;
    double y0 = (by + 0.5) * panel_mm_ / ny_;
    double step = panel_mm_ / nx_ / 10.0;
    double bxm = x0, bym = y0, bl = best;
    for (int dy = -10; dy <= 10; dy++) {
        for (int dx = -10; dx <= 10; dx++) {
            double x = x0 + dx * step, y = y0 + dy * step;
            if (x < 0 || y < 0 || x > panel_mm_ || y > panel_mm_) continue;
            double ll = logLAt(x, y, pixW);
            if (ll > bl) { bl = ll; bxm = x; bym = y; }
        }
    }
    bestLogL = bl;
    return {bxm, bym};
}
