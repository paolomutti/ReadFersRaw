#include "event_decoder.h"
#include "fers_format.h"
#include <cstring>

const char* acqModeName(AcqMode m) {
    switch (m) {
        case AcqMode::Auto:          return "auto";
        case AcqMode::Timing:        return "timing";
        case AcqMode::SpectroTiming: return "spectroscopy-timing";
    }
    return "?";
}

bool parseAcqMode(const std::string& s, AcqMode& m) {
    if (s == "auto")                  { m = AcqMode::Auto;          return true; }
    if (s == "timing" || s == "list"){ m = AcqMode::Timing;        return true; }
    if (s == "spectro_timing" || s == "spectroscopy-timing" || s == "tspect" || s == "spectro-timing") {
        m = AcqMode::SpectroTiming; return true;
    }
    return false;
}

// DTQ_TIMING payload (list mode): payload[0] = nhits (low 16 bit),
// then one 32-bit word per hit: ch[31:26] | ToA[25:10] | ToT[9:0]
static void decodeTiming(const RawEvent& ev, DecodedEvent& out) {
    if (ev.payload.empty()) return;
    uint32_t nhits = ev.payload[0] & LIST_NHITS_MASK;
    size_t avail = ev.payload.size() - 1;
    if (nhits > avail) nhits = (uint32_t)avail;
    out.hits.reserve(nhits);
    for (uint32_t i = 0; i < nhits; i++) {
        uint32_t w = ev.payload[1 + i];
        Hit h;
        h.link = ev.link;
        h.node = ev.node;
        h.ch   = (w >> HIT_CH_SHIFT) & HIT_CH_MASK;
        h.toa_lsb = (w >> HIT_TOA_SHIFT) & HIT_TOA_MASK;
        h.tot_lsb = (w >> HIT_TOT_SHIFT) & HIT_TOT_MASK;
        h.has_tot = true;
        out.hits.push_back(h);
    }
}

// DTQ_TSPECT / DTQ_SPECT payload: chmask (2 words), qdmask (2 words),
// then per set channel (ascending): wordE (HG[27:14], LG[13:0]) and,
// for TSPECT, wordT (ToA[25:10], ToT[9:0]).
static void decodeSpect(const RawEvent& ev, bool withTiming, DecodedEvent& out) {
    if (ev.payload.size() < 4) return;
    uint64_t chmask = (uint64_t)ev.payload[0] | ((uint64_t)ev.payload[1] << 32);
    size_t p = 4;
    int per_ch = withTiming ? 2 : 1;
    for (int ch = 0; ch < A5202_NCH; ch++) {
        if (!((chmask >> ch) & 1)) continue;
        if (p + (size_t)per_ch > ev.payload.size()) break;
        uint32_t wE = ev.payload[p++];
        Hit h;
        h.link = ev.link;
        h.node = ev.node;
        h.ch   = ch;
        h.energy_hg = (wE >> EN_HG_SHIFT) & EN_HG_MASK;
        h.energy_lg = (wE >> EN_LG_SHIFT) & EN_LG_MASK;
        h.has_energy = true;
        if (withTiming) {
            uint32_t wT = ev.payload[p++];
            h.toa_lsb = (wT >> HIT_TOA_SHIFT) & HIT_TOA_MASK;
            h.tot_lsb = (wT >> HIT_TOT_SHIFT) & HIT_TOT_MASK;
            h.has_tot = true;
        }
        out.hits.push_back(h);
    }
}

bool decodeEvent(const RawEvent& ev, AcqMode mode, DecodedEvent& out) {
    out = DecodedEvent();
    out.link = ev.link;
    out.node = ev.node;
    out.dqf  = ev.dqf;
    out.trgid = ev.trgid;
    out.tstamp = ev.tstamp;

    switch (ev.dqf) {
        case DTQ_TIMING:
            if (mode == AcqMode::SpectroTiming) return false;
            decodeTiming(ev, out);
            return true;
        case DTQ_TSPECT:
            if (mode == AcqMode::Timing) return false;
            decodeSpect(ev, true, out);
            return true;
        case DTQ_SPECT:
            if (mode == AcqMode::Timing) return false;
            decodeSpect(ev, false, out);
            return true;
        default:
            return false;  // service / start / counting / wave / test
    }
}
