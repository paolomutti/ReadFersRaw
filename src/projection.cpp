#include "projection.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdint>

Hist1D projectX(const HitMap& m, double virtMm) {
    Hist1D h(0, m.nch() * virtMm, m.nch());
    for (int c = 0; c < m.nch(); c++) {
        uint64_t s = 0;
        for (int r = 0; r < m.nlinks(); r++) s += m.get(r, c);
        h.fillBin(c, s);
    }
    return h;
}

Hist1D projectY(const HitMap& m, double virtMm) {
    Hist1D h(0, m.nlinks() * virtMm, m.nlinks());
    for (int r = 0; r < m.nlinks(); r++) {
        uint64_t s = 0;
        for (int c = 0; c < m.nch(); c++) s += m.get(r, c);
        h.fillBin(r, s);
    }
    return h;
}

// solve A x = b (n x n, small n) by Gaussian elimination with partial pivoting
static bool solveLin(double A[4][4], double b[4], double x[4]) {
    for (int col = 0; col < 4; col++) {
        int piv = col;
        for (int r = col + 1; r < 4; r++)
            if (std::fabs(A[r][col]) > std::fabs(A[piv][col])) piv = r;
        if (std::fabs(A[piv][col]) < 1e-30) return false;
        if (piv != col) {
            for (int c = 0; c < 4; c++) std::swap(A[piv][c], A[col][c]);
            std::swap(b[piv], b[col]);
        }
        for (int r = col + 1; r < 4; r++) {
            double f = A[r][col] / A[col][col];
            for (int c = col; c < 4; c++) A[r][c] -= f * A[col][c];
            b[r] -= f * b[col];
        }
    }
    for (int r = 3; r >= 0; r--) {
        double s = b[r];
        for (int c = r + 1; c < 4; c++) s -= A[r][c] * x[c];
        x[r] = s / A[r][r];
    }
    return true;
}

// Levenberg-Marquardt fit of A*exp(-(x-mu)^2/(2*sigma^2)) + B.
// If freeBg is false, B is fixed to 0 (used to refit when the free
// background comes out negative, which is unphysical for counts).
static GaussFit fitGaussianCore(const Hist1D& h, bool freeBg) {
    GaussFit g;
    int n = h.nbins();
    if (n < 5) return g;

    uint64_t tot = 0, cmax = 0, cmin = UINT64_MAX;
    double sx = 0, sxx = 0;
    for (int i = 0; i < n; i++) {
        double x = h.binCenter(i);
        uint64_t c = h.binContent(i);
        tot += c; sx += c * x; sxx += c * x * x;
        cmax = std::max(cmax, c);
        cmin = std::min(cmin, c);
    }
    if (tot == 0) return g;

    // moment-based initial guess
    double mu0 = sx / tot;
    double var = sxx / tot - mu0 * mu0;
    double sigma0 = std::sqrt(std::max(var, 1e-12));
    if (sigma0 < h.binWidth()) sigma0 = h.binWidth();
    double bg0 = freeBg ? (double)cmin : 0.0;
    double amp0 = (double)cmax - bg0;
    if (amp0 <= 0) amp0 = (double)cmax;
    double p[4] = {amp0, mu0, sigma0, bg0};

    auto chi2of = [&](const double* q) {
        double c = 0;
        for (int i = 0; i < n; i++) {
            double x = h.binCenter(i);
            uint64_t N = h.binContent(i);
            double d = x - q[1];
            double f = q[0] * std::exp(-d * d / (2 * q[2] * q[2])) + q[3];
            double w = 1.0 / std::max<double>(N, 1);
            double r = N - f;
            c += w * r * r;
        }
        return c;
    };

    double lambda = 1e-3;
    double chi2 = chi2of(p);
    for (int it = 0; it < 200; it++) {
        double JTJ[4][4] = {}, JTr[4] = {};
        for (int i = 0; i < n; i++) {
            double x = h.binCenter(i);
            uint64_t N = h.binContent(i);
            double w = 1.0 / std::max<double>(N, 1);
            double d = x - p[1];
            double e = std::exp(-d * d / (2 * p[2] * p[2]));
            double J[4] = {e, p[0] * e * d / (p[2] * p[2]),
                           p[0] * e * d * d / (p[2] * p[2] * p[2]), freeBg ? 1.0 : 0.0};
            double r = (double)N - (p[0] * e + p[3]);
            for (int a = 0; a < 4; a++) {
                JTr[a] += w * J[a] * r;
                for (int b = 0; b < 4; b++) JTJ[a][b] += w * J[a] * J[b];
            }
        }
        double A[4][4], b[4], dp[4];
        for (int a = 0; a < 4; a++) {
            for (int c = 0; c < 4; c++) A[a][c] = JTJ[a][c];
            A[a][a] += lambda * (JTJ[a][a] > 0 ? JTJ[a][a] : 1.0);
            b[a] = JTr[a];
        }
        if (!solveLin(A, b, dp)) { lambda *= 10; if (lambda > 1e12) break; continue; }
        double pn[4];
        double maxdp = 0;
        for (int a = 0; a < 4; a++) { pn[a] = p[a] + dp[a]; maxdp = std::max(maxdp, std::fabs(dp[a])); }
        if (!(pn[2] > 0)) { lambda *= 10; if (lambda > 1e12) break; continue; }
        double cn = chi2of(pn);
        if (cn < chi2) {
            for (int a = 0; a < 4; a++) p[a] = pn[a];
            chi2 = cn;
            lambda = std::max(lambda / 3, 1e-12);
            if (maxdp < 1e-7) break;
        } else {
            lambda *= 10;
            if (lambda > 1e12) break;
        }
    }
    g.ok = p[0] > 0 && p[2] > 0;
    g.amp = p[0];
    g.mu = p[1];
    g.sigma = p[2];
    g.bg = p[3];
    g.chi2 = chi2;
    g.ndof = n - (freeBg ? 4 : 3);
    return g;
}

GaussFit fitGaussian(const Hist1D& h) {
    GaussFit g = fitGaussianCore(h, true);
    if (g.ok && g.bg < 0) g = fitGaussianCore(h, false);
    return g;
}

bool writeFitCurveDat(const std::string& path, const GaussFit& f,
                      double xmin, double xmax, int npts) {
    if (!f.ok || npts < 2) return false;
    FILE* fp = fopen(path.c_str(), "w");
    if (!fp) return false;
    fprintf(fp, "# x_mm gauss_fit (A=%.6g mu=%.6g sigma=%.6g bg=%.6g)\n",
            f.amp, f.mu, f.sigma, f.bg);
    for (int i = 0; i < npts; i++) {
        double x = xmin + (xmax - xmin) * i / (npts - 1);
        double d = x - f.mu;
        fprintf(fp, "%.10g %.10g\n", x,
                f.amp * std::exp(-d * d / (2 * f.sigma * f.sigma)) + f.bg);
    }
    fclose(fp);
    return true;
}
