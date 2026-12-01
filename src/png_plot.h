#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "histogram.h"
#include "hitmap.h"

// Self-contained PNG plotting (no external library): renders the TOT /
// amplitude histograms and the hit map directly to PNG files in plotdir.
// The same data is also written as gnuplot .dat/.plt by gnuplot_out.
namespace png {

class Image {
public:
    Image(int w, int h, uint8_t r = 255, uint8_t g = 255, uint8_t b = 255);
    int w() const { return w_; }
    int h() const { return h_; }
    void set(int x, int y, uint8_t r, uint8_t g, uint8_t b);
    void fillRect(int x, int y, int w, int h, uint8_t r, uint8_t g, uint8_t b);
    void rect(int x, int y, int w, int h, uint8_t r, uint8_t g, uint8_t b);
    void line(int x0, int y0, int x1, int y1, uint8_t r, uint8_t g, uint8_t b);
    void text(int x, int y, const std::string& s, int scale,
              uint8_t r = 0, uint8_t g = 0, uint8_t b = 0);
    int textWidth(const std::string& s, int scale) const;
    bool writePng(const std::string& path) const;
private:
    int w_, h_;
    std::vector<uint8_t> px_;  // RGB
};

bool renderHistPng(const Hist1D& h, const std::string& title,
                   const std::string& xlabel, const std::string& path);

bool renderMapPng(const HitMap& map, bool logScale, const std::string& title,
                  const std::string& path,
                  const std::string& xlabel = "CHANNEL",
                  const std::string& ylabel = "LINK",
                  bool yZeroAtBottom = false);

} // namespace png
