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

// Live panel view. start() must be called BEFORE the readout begins: it
// writes <plotdir>/<name>_live.gp (a pause/reread loop) and spawns gnuplot on
// it, so a live window shows the panel while the file is being read. During
// the run, maybeRender() only rewrites the weighted matrix .dat every
// interval seconds (the gnuplot window replots it by itself). If gnuplot is
// not available, start() returns false and maybeRender() falls back to
// re-rendering the PNG each interval. finish() writes the final .dat/.plt/.png.
class LiveView {
public:
    explicit LiveView(double interval_s) : interval_s_(interval_s) {}

    bool start(const std::string& outdir, const std::string& plotdir,
               const std::string& name, const std::string& terminal,
               PngBackend backend, bool mapLog);

    void addCluster(const std::vector<RecHit>& cluster);

    // Update the live view if the interval elapsed since the last update.
    bool maybeRender(uint64_t events, uint64_t clusters);

    // Final outputs: .dat + .plt + .png.
    void finish(uint64_t events, uint64_t clusters);

    uint64_t totalWeight() const;

private:
    void writeDat();  // atomic rewrite of datPath_

    double interval_s_;
    std::vector<double> grid_;  // 16x16, [y*16+x], weighted hits
    std::chrono::steady_clock::time_point last_;
    bool has_last_ = false;

    bool window_ = false;  // live gnuplot window is running
    std::string outdir_, plotdir_, name_, terminal_;
    PngBackend backend_ = PngBackend::Auto;
    bool mapLog_ = false;
    std::string datPath_;
};
