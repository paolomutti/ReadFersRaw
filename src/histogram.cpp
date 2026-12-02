#include "histogram.h"
#include <cstdio>

Hist1D::Hist1D(double min, double max, int nbins) : min_(min), max_(max), nbins_(nbins) {
    if (nbins_ > 0) bins_.assign(nbins_, 0);
}

void Hist1D::fill(double x) {
    entries_++;
    if (x < min_) { underflow_++; return; }
    if (x >= max_) { overflow_++; return; }
    int i = (int)((x - min_) / (max_ - min_) * nbins_);
    if (i >= nbins_) i = nbins_ - 1;
    bins_[i]++;
}

void Hist1D::fillBin(int i, uint64_t w) {
    if (i < 0 || i >= nbins_) return;
    bins_[i] += w;
    entries_ += w;
}

int Hist1D::findMaxBin() const {
    int best = 0;
    for (int i = 1; i < nbins_; i++)
        if (bins_[i] > bins_[best]) best = i;
    return best;
}

bool Hist1D::writeDat(const std::string& path) const {
    FILE* f = fopen(path.c_str(), "w");
    if (!f) return false;
    fprintf(f, "# bin_center counts\n");
    for (int i = 0; i < nbins_; i++)
        fprintf(f, "%.10g %llu\n", binCenter(i), (unsigned long long)bins_[i]);
    fclose(f);
    return true;
}
