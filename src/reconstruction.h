#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "hitmap.h"

class ResponseMap;  // mle.h

// One reconstructed hit: absolute time (trigger timestamp + ToA), panel
// position of its pixel (center, in mm) and its weight (ToT or ADC
// amplitude, depending on the acquisition mode).
struct RecHit {
    int    link = 0;   // optical link / board
    int    px = 0, py = 0;  // panel pixel (x = column, y = row, 0 at bottom)
    double t_ns = 0;
    double x_mm = 0, y_mm = 0;
    double w = 0;
};

// A time cluster of hits with its center of gravity.
struct Cluster {
    int    link = 0;      // optical link / board of the cluster
    double t_ns = 0;      // time of the first hit of the cluster
    double x_mm = 0, y_mm = 0;  // center of gravity (weight = ToT/amplitude)
    double w = 0;         // sum of the hit weights
    size_t nhits = 0;
    std::vector<std::pair<int, double>> pixW;  // (panel pixel = py*16+px, weight sum)
    double mle_x = -1, mle_y = -1;  // ML position (mm) when a response map is used
};

// Sort the hits by time and group them into clusters: consecutive hits
// whose time gap is <= window_ns belong to the same cluster. The boards
// share the same 8 ns clock (started together by the DT5215), so the
// descriptor tstamp + ToA is a single global time axis across all links
// (note: trgid is a per-board counter, do not group by it). The COG of
// each cluster is computed with the hit weights (ToT / amplitude).
std::vector<Cluster> clusterHits(std::vector<RecHit>& hits, double window_ns);

// Oversampled virtual-pixel map: SiPM pixel pitch pixel_mm, virtual pixel
// virt_mm (e.g. 3.0 / 0.1 -> 30x30 virtual pixels per SiPM pixel, panel of
// 16*os x 16*os). Each cluster with nhits >= minSize generates a single hit
// (count 1) in the virtual pixel containing its reconstructed position
// (MLE position if mle != nullptr and the cluster has one, else the COG),
// so the map dynamics is the number of clusters per virtual pixel. If nUsed
// is given, it receives the number of clusters used.
HitMap buildVirtualMap(const std::vector<Cluster>& clusters,
                       double pixel_mm, double virt_mm,
                       size_t minSize = 1, size_t* nUsed = nullptr,
                       const ResponseMap* mle = nullptr);

// "link t_ns x_mm y_mm weight nhits mle_x_mm mle_y_mm" table, gnuplot-readable.
bool writeClustersDat(const std::string& path, const std::vector<Cluster>& clusters);
