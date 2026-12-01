#pragma once
#include <chrono>
#include <cstdint>
#include <string>
#include <vector>
#include "options.h"
#include "reconstruction.h"

// Incremental clusterer for a live stream: hits are added in (global) time
// order; when the gap to the previous hit exceeds window_ns, the buffered
// hits are emitted as one cluster (the vector of its hits).
class StreamClusterer {
public:
    explicit StreamClusterer(double window_ns) : window_ns_(window_ns) {}
    void add(const RecHit& h, std::vector<RecHit>& out_cluster);
    void flush(std::vector<RecHit>& out_cluster);
private:
    double window_ns_;
    std::vector<RecHit> buf_;
    bool has_last_ = false;
    double last_t_ = 0;
};

// Live panel view: for every cluster, its hit pixels are accumulated with
// intensity = hit weight (ToT or ADC amplitude, depending on the mode), and
// the panel map (.dat/.plt/.png) is re-rendered every interval seconds.
class LiveView {
public:
    explicit LiveView(double interval_s) : interval_s_(interval_s) {}

    void addCluster(const std::vector<RecHit>& cluster);

    // Re-render if the interval elapsed since the last render.
    bool maybeRender(const std::string& outdir, const std::string& plotdir,
                     const std::string& name, PngBackend backend, bool mapLog,
                     uint64_t events, uint64_t clusters);

    // Final render.
    void render(const std::string& outdir, const std::string& plotdir,
                const std::string& name, PngBackend backend, bool mapLog,
                uint64_t events, uint64_t clusters);

    uint64_t totalWeight() const;

private:
    double interval_s_;
    std::vector<double> grid_;  // 16x16, [y*16+x], weighted hits
    std::chrono::steady_clock::time_point last_;
    bool has_last_ = false;
};
