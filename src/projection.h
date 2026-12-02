#pragma once
#include <string>
#include "histogram.h"
#include "hitmap.h"

// x/y projections of a 2D hit map (1D histograms, bin width = virtMm in mm)
// and a Gaussian fit of a projection: f(x) = A*exp(-(x-mu)^2/(2*sigma^2)) + B.
struct GaussFit {
    bool ok = false;
    double amp = 0, mu = 0, sigma = 0, bg = 0, chi2 = 0;
    int ndof = 0;
    double fwhm() const { return 2.3548200450309493 * sigma; }  // 2*sqrt(2*ln2)*sigma
};

Hist1D projectX(const HitMap& m, double virtMm);  // sum over rows, binned in x
Hist1D projectY(const HitMap& m, double virtMm);  // sum over cols, binned in y

GaussFit fitGaussian(const Hist1D& h);

// Sampled fit curve ("# x_mm gauss_fit" + rows), for plotting next to the data.
bool writeFitCurveDat(const std::string& path, const GaussFit& f,
                      double xmin, double xmax, int npts);
