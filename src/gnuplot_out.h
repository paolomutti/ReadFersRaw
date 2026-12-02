#pragma once
#include <string>
#include <vector>
#include "histogram.h"
#include "hitmap.h"
#include "projection.h"

// Writes gnuplot-readable data files (.dat) and gnuplot scripts (.plt).
// All paths are relative to the project root by convention; run gnuplot
// from the project root (or use `make plots`).
namespace gp {

// Histogram: <outdir>/<name>.dat + <plotdir>/<name>.plt
bool writeHist(const std::string& outdir, const std::string& plotdir,
               const std::string& name, const Hist1D& h,
               const std::string& title, const std::string& xlabel,
               const std::string& pngName);

// 1D projection: <outdir>/<name>.dat + optional <outdir>/<name>_fit.dat
// (sampled Gaussian fit curve) + <plotdir>/<name>.plt plotting both.
bool writeProj(const std::string& outdir, const std::string& plotdir,
               const std::string& name, const Hist1D& h,
               const std::string& title, const std::string& xlabel,
               const std::string& pngName, const GaussFit* fit);

// Hit map: <outdir>/<name>.dat (matrix) + <outdir>/<name>_xyz.dat + plt
// Row 0 of the matrix is plotted at the top (yrange is reversed).
bool writeMap(const std::string& outdir, const std::string& plotdir,
              const std::string& name, const HitMap& map,
              const std::string& title, const std::string& pngName,
              const std::string& xlabel = "channel",
              const std::string& ylabel = "link (optical link / board)",
              const std::string& xyzHeader = "# link channel hits",
              bool yZeroAtBottom = false);

// Run gnuplot on the given .plt scripts (if gnuplot is installed).
// Returns the number of scripts executed successfully.
int runGnuplotFiles(const std::vector<std::string>& pltPaths);

// Run gnuplot on every .plt file in plotdir (if gnuplot is installed).
int runGnuplot(const std::string& plotdir);

bool gnuplotAvailable();

} // namespace gp
