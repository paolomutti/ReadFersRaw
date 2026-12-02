#pragma once
#include "options.h"
#include "raw_reader.h"
#include "histogram.h"
#include "hitmap.h"
#include "mle.h"
#include "reconstruction.h"
#include <array>
#include <vector>
#include <string>

// Runs the full analysis: read raw files -> decode events -> accumulate
// per-pixel ToT / amplitude histograms and the hit map -> write outputs.
class Analyzer {
public:
    explicit Analyzer(const Options& o);

    // Returns 0 on success.
    int run();

private:
    void writeOutputs();
    void dumpEvent(const RawEvent& ev);

    Options opt_;
    RawReaderStats stats_;
    std::vector<Hist1D> totH_;   // one per selected pixel
    std::vector<Hist1D> ampH_;
    HitMap map_;
    uint64_t decodedEvents_ = 0;
    uint64_t hits_ = 0;
    uint64_t badChannelHits_ = 0;
    uint64_t skippedByMode_ = 0;  // data events rejected by the --mode filter
    std::vector<std::string> inputFiles_;
    // reconstruction state
    std::array<int32_t, 64> pmap_;
    std::vector<RecHit> recHits_;
    std::vector<Cluster> clusters_;
    HitMap virtMap_;
    bool haveVirt_ = false;
    ResponseMap resp_;       // simulated detector response (--method mle)
    bool haveResp_ = false;
    std::vector<std::string> extraSummary_;  // extra summary.txt lines (fits)
};
