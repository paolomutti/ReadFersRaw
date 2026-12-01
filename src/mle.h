#pragma once
#include <string>
#include <utility>
#include <vector>

// Simulated detector response used for Maximum-Likelihood position
// reconstruction. Text file format:
//   - lines starting with '#' are comments
//   - optionally one header line "NX NY" (position grid dimensions)
//   - then NX*NY*256 numbers, row-major [position node][pixel]:
//       R[node][pixel] = expected response (mean light / probability) of
//       panel pixel (py*16+px) for a source at the node
//   - node (ix,iy) is the panel position
//       x = (ix+0.5)*panel_mm/NX,  y = (iy+0.5)*panel_mm/NY
//     (the panel is 16x16 SiPM pixels; panel_mm = 16 * pixel pitch)
// If no header is present, NX = NY = sqrt(count/256) must be an integer.
class ResponseMap {
public:
    bool load(const std::string& path, double panel_mm, std::string& err);

    int nx() const { return nx_; }
    int ny() const { return ny_; }

    // ML position (mm) of a cluster given as (pixel index, weight) pairs.
    // Global search over the response grid + local bilinear refinement.
    // bestLogL receives the maximal log-likelihood
    //   logL(x,y) = sum_i  w_i * log( R_i(x,y) + eps )
    std::pair<double, double> estimate(const std::vector<std::pair<int, double>>& pixW,
                                        double& bestLogL) const;

private:
    double at(int pos, int pixel) const { return r_[(size_t)pos * 256 + pixel]; }
    double logLAt(double x_mm, double y_mm,
                  const std::vector<std::pair<int, double>>& pixW) const;

    int nx_ = 0, ny_ = 0;
    double panel_mm_ = 0;
    std::vector<float> r_;  // [pos][pixel]
};
