// Generates synthetic FERS raw (.frd) files in data/ for testing the reader.
// The files follow exactly the DT5215 concentrator stream layout parsed by
// raw_reader.cpp (see src/fers_format.h):
//   block = [0xFFFFFFFF, 0xFFFFFFFF, (nrows<<8)|link] + table(nrows*8) + data
// Known content: in sample_timing.frd, pixel (link0,ch5) has ToT ~ 200 LSB and
// pixel (link1,ch3) has ToT ~ 400 LSB; in sample_spectro_timing.frd the same
// pixels have HG amplitude ~ 3000 and ~ 6000 counts and ToT ~ 250 / ~ 450.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <random>
#include <algorithm>
#include <string>
#include <vector>

static void put32(std::vector<uint32_t>& v, uint32_t w) { v.push_back(w); }
static void putLE(FILE* f, uint32_t w) {
    unsigned char b[4] = {(unsigned char)w, (unsigned char)(w >> 8),
                          (unsigned char)(w >> 16), (unsigned char)(w >> 24)};
    fwrite(b, 1, 4, f);
}

struct Ev {
    uint8_t dqf;
    int node = 0;
    uint64_t trgid, tstamp, pktid;
    std::vector<uint32_t> payload;
};

static void appendBlock(std::vector<uint32_t>& out, int link, const std::vector<Ev>& evs,
                        bool gaps) {
    uint32_t nrows = (uint32_t)evs.size();
    put32(out, 0xFFFFFFFFu);
    put32(out, 0xFFFFFFFFu);
    put32(out, (nrows << 8) | (uint32_t)link);
    size_t tablePos = out.size();
    out.resize(tablePos + (size_t)nrows * 8, 0);
    uint32_t pnt = 0;
    for (size_t i = 0; i < evs.size(); i++) {
        const Ev& ev = evs[i];
        if (gaps && i > 0 && (i % 2 == 1)) {  // filler words between events
            for (int g = 0; g < 3; g++) put32(out, 0xDEADBEEFu);
            pnt += 3;
        }
        uint32_t* row = &out[tablePos + i * 8];
        uint32_t evsize = (uint32_t)ev.payload.size();
        uint64_t ts = ev.tstamp & 0xFFFFFFFFFFFFull;
        uint64_t tg = ev.trgid & 0xFFFFFFFFFFFFull;
        uint64_t pk = ev.pktid & 0xFFFFFFFFFFFFull;
        row[0] = (evsize & 0xFFFFFF) | (((pnt >> 0) & 0xFF) << 24);
        row[1] = ((pnt >> 8) & 0xFFFFFF) | ((uint32_t)(ts & 0xFF) << 24);
        row[2] = (uint32_t)((ts >> 8) & 0xFFFFFFFFu);
        row[3] = (uint32_t)((ts >> 40) & 0xFFFF) | ((uint32_t)(tg & 0xFFFF) << 16);
        row[4] = (uint32_t)((tg >> 16) & 0xFFFFFFFFu);
        row[5] = (uint32_t)(tg >> 48) | ((uint32_t)(pk & 0xFFFFFF) << 8);
        row[6] = (uint32_t)((pk >> 24) & 0xFFFFFFFFu);
        row[7] = (uint32_t)ev.node | ((uint32_t)ev.dqf << 8) | (0xFFFFu << 17);
        for (uint32_t w : ev.payload) put32(out, w);
        pnt += evsize;
    }
}

static void writeFile(const std::string& path, const std::vector<uint32_t>& words) {
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) { fprintf(stderr, "cannot write %s\n", path.c_str()); return; }
    for (uint32_t w : words) putLE(f, w);
    fclose(f);
    printf("wrote %s (%zu words)\n", path.c_str(), words.size());
}

// A5202 hit word: bit31=0, ch[30:25], ToT[24:16], ToA[15:0]
static uint32_t hitWord(int ch, uint32_t toa, uint32_t tot) {
    return ((uint32_t)(ch & 0x7F) << 25) | ((tot & 0x1FF) << 16) | (toa & 0xFFFF);
}
static uint32_t trefWord(std::mt19937& rng) {
    return 0x80000000u | (rng() & 0x7FFFFFFFu);
}

int main() {
    std::mt19937 rng(42);
    auto uni = [&](int a, int b) { return std::uniform_int_distribution<int>(a, b)(rng); };
    auto ampOf = [&](int link, int ch) {  // HG amplitude, hot pixels (0,5)=3000, (1,3)=6000
        if (link == 0 && ch == 5) return 3000 + uni(-10, 10);
        if (link == 1 && ch == 3) return 6000 + uni(-10, 10);
        return uni(100, 12000);
    };

    // ---------------- timing mode file ----------------
    {
        std::vector<uint32_t> out;
        uint64_t trg = 1000, ts = 500000;
        for (int link = 0; link < 4; link++) {
            for (int blk = 0; blk < 3; blk++) {
                std::vector<Ev> evs;
                for (int e = 0; e < 3; e++) {
                    Ev ev;
                    ev.dqf = 0x02;  // DTQ_TIMING
                    ev.node = 0;
                    ev.trgid = trg++; ev.tstamp = ts; ev.pktid = trg;
                    ts += 137;
                    std::vector<int> chans;
                    int nh = uni(2, 4);
                    for (int h = 0; h < nh; h++) chans.push_back(uni(0, 63));
                    if (uni(0, 2) == 0) chans.push_back(link == 0 ? 5 : 3);  // hot pixels
                    std::vector<uint32_t> pl;
                    pl.push_back(trefWord(rng));  // Tref word (bit31 = 1)
                    for (int ch : chans) {
                        uint32_t tot;
                        if (link == 0 && ch == 5) tot = 200 + uni(-3, 3);
                        else if (link == 1 && ch == 3) tot = 400 + uni(-3, 3);
                        else tot = uni(20, 500);
                        pl.push_back(hitWord(ch, uni(20, 250), tot));
                    }
                    ev.payload = pl;
                    evs.push_back(ev);
                }
                if (link == 0 && blk == 0) {  // one service event to be skipped
                    Ev sv; sv.dqf = 0x2F; sv.node = 0; sv.trgid = trg++; sv.tstamp = ts; sv.pktid = 0;
                    for (int i = 0; i < 10; i++) sv.payload.push_back(0xABCD0000 + i);
                    evs.insert(evs.begin(), sv);
                }
                appendBlock(out, link, evs, blk == 1);
            }
        }
        writeFile("data/sample_timing.frd", out);
    }

    // ---------------- spectroscopy+timing mode file ----------------
    {
        std::vector<uint32_t> out;
        uint64_t trg = 5000, ts = 900000;
        for (int link = 0; link < 4; link++) {
            for (int blk = 0; blk < 4; blk++) {
                std::vector<Ev> evs;
                for (int e = 0; e < 2; e++) {
                    Ev ev;
                    // alternate the two energy encodings: 0x03 = one 16-bit
                    // half per channel, 0x13 = one word with both gains
                    ev.dqf = (e % 2 == 0) ? 0x03 : 0x13;  // DTQ_TSPECT
                    ev.node = 0;
                    ev.trgid = trg++; ev.tstamp = ts; ev.pktid = trg;
                    ts += 211;
                    std::vector<int> chans;
                    int nh = uni(1, 3);
                    for (int h = 0; h < nh; h++) chans.push_back(uni(0, 63));
                    if (uni(0, 1) == 0) chans.push_back(link == 0 ? 5 : 3);
                    std::sort(chans.begin(), chans.end());
                    chans.erase(std::unique(chans.begin(), chans.end()), chans.end());
                    uint64_t chmask = 0;
                    for (int ch : chans) chmask |= (1ull << ch);
                    std::vector<uint32_t> pl;
                    pl.push_back((uint32_t)(chmask >> 32));          // high word first
                    pl.push_back((uint32_t)(chmask & 0xFFFFFFFFu));  // low word
                    if (ev.dqf & 0x10) {  // both gains, one word per channel
                        for (int ch : chans) {
                            uint32_t hg = ampOf(link, ch);
                            uint32_t lg = hg / 10;
                            pl.push_back(((lg & 0x3FFF) << 16) | (hg & 0x3FFF));
                        }
                    } else {  // 16-bit halves: low half of word, then high half
                        std::vector<uint32_t> ens;
                        for (int ch : chans) ens.push_back(ampOf(link, ch) & 0x3FFF);
                        for (size_t i = 0; i < ens.size(); i += 2) {
                            uint32_t w = ens[i];
                            if (i + 1 < ens.size()) w |= (ens[i + 1] << 16);
                            pl.push_back(w);
                        }
                    }
                    // TSPECT trailing timing list: Tref word + one hit word per channel
                    pl.push_back(trefWord(rng));
                    for (int ch : chans) {
                        uint32_t tot;
                        if (link == 0 && ch == 5) tot = 250 + uni(-3, 3);
                        else if (link == 1 && ch == 3) tot = 450 + uni(-3, 3);
                        else tot = uni(20, 500);
                        pl.push_back(hitWord(ch, uni(20, 250), tot));
                    }
                    ev.payload = pl;
                    evs.push_back(ev);
                }
                appendBlock(out, link, evs, blk == 2);
            }
        }
        writeFile("data/sample_spectro_timing.frd", out);
    }

    // ------------- test detector response for --method mle -------------
    // 16x16 grid over the 48 mm panel (3 mm pixels), Gaussian PSF sigma 1.5 mm:
    // R[node][pixel] = exp(-d^2 / (2 sigma^2)) between node and pixel center
    {
        const int N = 16;
        const double panel = 48.0, sigma = 1.5;
        FILE* f = fopen("data/test_response.dat", "w");
        if (!f) { fprintf(stderr, "cannot write data/test_response.dat\n"); return 1; }
        fprintf(f, "# simulated detector response: NX NY then NX*NY*256 values R[node][pixel]\n");
        fprintf(f, "%d %d\n", N, N);
        for (int iy = 0; iy < N; iy++) {
            for (int ix = 0; ix < N; ix++) {
                double x = (ix + 0.5) * panel / N, y = (iy + 0.5) * panel / N;
                for (int py = 0; py < 16; py++) {
                    for (int px = 0; px < 16; px++) {
                        double cx = (px + 0.5) * 3.0, cy = (py + 0.5) * 3.0;
                        double d2 = (x - cx) * (x - cx) + (y - cy) * (y - cy);
                        fprintf(f, "%.6f%c", exp(-d2 / (2 * sigma * sigma)),
                                (py == 15 && px == 15) ? '\n' : ' ');
                    }
                }
            }
        }
        fclose(f);
        printf("wrote data/test_response.dat (%dx%d nodes)\n", N, N);
    }

    // ------------- test optics map (3D) for --method mle -------------
    // "nx ny nz sx sy sz" + per cell "ce pix_prob[0..64]": 4x4x4 cells over a
    // 24x24x4 mm crystal; pix_prob peaked at the pixel nearest the cell
    {
        const int N = 4;
        const double sx = 24.0, sy = 24.0, sz = 4.0;
        const int pm[64] = {47,45,39,37,38,36,46,44,55,53,63,61,62,60,54,52,
                         43,41,35,33,34,32,42,40,51,49,59,57,58,56,50,48,
                         10, 8, 2, 0, 3, 1,11, 9,18,16,26,24,27,25,19,17,
                         14,12, 6, 4, 7, 5,15,13,22,20,30,28,31,29,23,21};
        int inv[64];
        for (int ch = 0; ch < 64; ch++) inv[pm[ch]] = ch;
        FILE* f = fopen("data/test_optics.dat", "w");
        if (!f) { fprintf(stderr, "cannot write data/test_optics.dat\n"); return 1; }
        fprintf(f, "# optics map: nx ny nz sx sy sz, then per cell: ce pix_prob[0..64]\n");
        fprintf(f, "%d %d %d %.0f %.0f %.0f\n", N, N, N, sx, sy, sz);
        const double sigma = 3.0;  // light-sharing kernel width (mm, 1 pixel)
        for (int iz = 0; iz < N; iz++)
            for (int iy = 0; iy < N; iy++)
                for (int ix = 0; ix < N; ix++) {
                    double x = (ix + 0.5) * sx / N, y = (iy + 0.5) * sy / N;
                    // Gaussian light sharing over all 64 pixels of the matrix
                    double prob[65] = {};
                    double s = 0;
                    for (int p = 0; p < 64; p++) {
                        int ch = inv[p];
                        int px = pm[ch] % 8, py = pm[ch] / 8;  // map row from bottom
                        double cx = (px + 0.5) * 3.0, cy = (py + 0.5) * 3.0;
                        double d2 = (x - cx) * (x - cx) + (y - cy) * (y - cy);
                        prob[p] = exp(-d2 / (2 * sigma * sigma));
                        s += prob[p];
                    }
                    fprintf(f, "1");
                    for (int j = 0; j < 65; j++)
                        fprintf(f, " %.6f", j < 64 ? prob[j] / s : 0.0);
                    fprintf(f, "\n");
                }
        fclose(f);
        printf("wrote data/test_optics.dat (%dx%dx%d cells)\n", N, N, N);
    }
    return 0;
}
