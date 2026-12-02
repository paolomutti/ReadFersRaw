#pragma once
#include <cstdint>
#include <string>
#include <vector>

// Simple 1D histogram with fixed binning, gnuplot-friendly output.
class Hist1D {
public:
    Hist1D() = default;
    Hist1D(double min, double max, int nbins);

    void fill(double x);
    void fillBin(int i, uint64_t w = 1);  // direct bin fill (projections)
    uint64_t entries() const { return entries_; }
    uint64_t underflow() const { return underflow_; }
    uint64_t overflow() const { return overflow_; }
    int nbins() const { return nbins_; }
    double min() const { return min_; }
    double max() const { return max_; }
    double binWidth() const { return (max_ - min_) / nbins_; }
    double binCenter(int i) const { return min_ + (i + 0.5) * binWidth(); }
    uint64_t binContent(int i) const { return bins_[i]; }
    int findMaxBin() const;

    // "x y" two-column data file readable by gnuplot (bin center, counts)
    bool writeDat(const std::string& path) const;

private:
    double min_ = 0, max_ = 1;
    int nbins_ = 0;
    std::vector<uint64_t> bins_;
    uint64_t entries_ = 0, underflow_ = 0, overflow_ = 0;
};
