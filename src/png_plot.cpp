#include "png_plot.h"
#include "palette.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace png {

// ---------------------------------------------------------------------------
// CRC32 (IEEE) and Adler32 for the PNG/zlib container
// ---------------------------------------------------------------------------
static uint32_t crc32(const uint8_t* data, size_t n) {
    static uint32_t table[256];
    static bool init = false;
    if (!init) {
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++)
                c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            table[i] = c;
        }
        init = true;
    }
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; i++)
        c = table[(c ^ data[i]) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

static uint32_t adler32(const uint8_t* data, size_t n) {
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < n; i++) {
        a = (a + data[i]) % 65521;
        b = (b + a) % 65521;
    }
    return (b << 16) | a;
}

static void putBE32(std::vector<uint8_t>& out, uint32_t v) {
    out.push_back((uint8_t)(v >> 24));
    out.push_back((uint8_t)(v >> 16));
    out.push_back((uint8_t)(v >> 8));
    out.push_back((uint8_t)v);
}

static void putChunk(std::vector<uint8_t>& png, const char type[4],
                     const std::vector<uint8_t>& data) {
    putBE32(png, (uint32_t)data.size());
    size_t tpos = png.size();
    png.insert(png.end(), type, type + 4);
    png.insert(png.end(), data.begin(), data.end());
    uint32_t crc = crc32(png.data() + tpos, 4 + data.size());
    putBE32(png, crc);
}

// ---------------------------------------------------------------------------
// Minimal 3x5 bitmap font (chars ASCII 32..95), row = 3 bits, bit 4 = left
// ---------------------------------------------------------------------------
static const uint8_t FONT[64][5] = {
    {0,0,0,0,0},   // space
    {2,2,2,0,2},   // !
    {5,5,0,0,0},   // "
    {5,7,5,7,5},   // #
    {7,1,2,0,2},   // $ (as ?-like)
    {5,1,2,4,5},   // %
    {7,1,2,0,2},   // &
    {2,2,0,0,0},   // '
    {2,4,4,4,2},   // (
    {2,1,1,1,2},   // )
    {5,2,5,0,0},   // *
    {0,2,7,2,0},   // +
    {0,0,0,2,4},   // ,
    {0,0,7,0,0},   // -
    {0,0,0,0,2},   // .
    {1,1,2,4,4},   // /
    {7,5,5,5,7},   // 0
    {2,6,2,2,7},   // 1
    {7,1,7,4,7},   // 2
    {7,1,7,1,7},   // 3
    {5,5,7,1,1},   // 4
    {7,4,7,1,7},   // 5
    {7,4,7,5,7},   // 6
    {7,1,1,2,2},   // 7
    {7,5,7,5,7},   // 8
    {7,5,7,1,7},   // 9
    {0,2,0,2,0},   // :
    {0,2,0,2,4},   // ;
    {1,2,4,2,1},   // <
    {0,7,0,7,0},   // =
    {4,2,1,2,4},   // >
    {7,1,2,0,2},   // ?
    {7,1,2,0,2},   // @
    {2,5,7,5,5},   // A
    {6,5,6,5,6},   // B
    {3,4,4,4,3},   // C
    {6,5,5,5,6},   // D
    {7,4,6,4,7},   // E
    {7,4,6,4,4},   // F
    {3,4,5,5,3},   // G
    {5,5,7,5,5},   // H
    {7,2,2,2,7},   // I
    {1,1,1,5,2},   // J
    {5,5,6,5,5},   // K
    {4,4,4,4,7},   // L
    {5,7,7,5,5},   // M
    {5,7,7,7,5},   // N
    {2,5,5,5,2},   // O
    {6,5,6,4,4},   // P
    {2,5,5,6,3},   // Q
    {6,5,6,5,5},   // R
    {3,4,2,1,6},   // S
    {7,2,2,2,2},   // T
    {5,5,5,5,7},   // U
    {5,5,5,5,2},   // V
    {5,5,7,7,5},   // W
    {5,5,2,5,5},   // X
    {5,5,2,2,2},   // Y
    {7,1,2,4,7},   // Z
    {6,4,4,4,6},   // [
    {4,4,2,1,1},   // backslash
    {6,2,2,2,6},   // ]
    {2,5,0,0,0},   // ^
    {0,0,0,0,7},   // _
};

static const uint8_t* glyphOf(char c) {
    if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    if (c < 32 || c > 95) return FONT['?' - 32];
    return FONT[c - 32];
}

// ---------------------------------------------------------------------------
// Image
// ---------------------------------------------------------------------------
Image::Image(int w, int h, uint8_t r, uint8_t g, uint8_t b) : w_(w), h_(h) {
    px_.assign((size_t)w * h * 3, 0);
    fillRect(0, 0, w, h, r, g, b);
}

void Image::set(int x, int y, uint8_t r, uint8_t g, uint8_t b) {
    if (x < 0 || y < 0 || x >= w_ || y >= h_) return;
    size_t i = ((size_t)y * w_ + x) * 3;
    px_[i] = r; px_[i + 1] = g; px_[i + 2] = b;
}

void Image::fillRect(int x, int y, int w, int h, uint8_t r, uint8_t g, uint8_t b) {
    for (int j = y; j < y + h; j++)
        for (int i = x; i < x + w; i++)
            set(i, j, r, g, b);
}

void Image::rect(int x, int y, int w, int h, uint8_t r, uint8_t g, uint8_t b) {
    line(x, y, x + w - 1, y, r, g, b);
    line(x, y + h - 1, x + w - 1, y + h - 1, r, g, b);
    line(x, y, x, y + h - 1, r, g, b);
    line(x + w - 1, y, x + w - 1, y + h - 1, r, g, b);
}

void Image::line(int x0, int y0, int x1, int y1, uint8_t r, uint8_t g, uint8_t b) {
    int dx = std::abs(x1 - x0), dy = -std::abs(y1 - y0);
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        set(x0, y0, r, g, b);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

int Image::textWidth(const std::string& s, int scale) const {
    return (int)s.size() * 4 * scale;
}

void Image::text(int x, int y, const std::string& s, int scale, uint8_t r, uint8_t g, uint8_t b) {
    int cx = x;
    for (char c : s) {
        const uint8_t* gl = glyphOf(c);
        for (int row = 0; row < 5; row++) {
            for (int col = 0; col < 3; col++) {
                if (gl[row] & (4 >> col))
                    fillRect(cx + col * scale, y + row * scale, scale, scale, r, g, b);
            }
        }
        cx += 4 * scale;
    }
}

bool Image::writePng(const std::string& path) const {
    // raw scanlines with filter byte 0
    std::vector<uint8_t> raw;
    raw.reserve((size_t)h_ * (1 + 3 * w_));
    for (int y = 0; y < h_; y++) {
        raw.push_back(0);
        raw.insert(raw.end(), px_.begin() + (size_t)y * w_ * 3,
                   px_.begin() + (size_t)(y + 1) * w_ * 3);
    }
    // zlib stream with stored deflate blocks
    std::vector<uint8_t> z;
    z.push_back(0x78); z.push_back(0x01);
    size_t off = 0;
    while (off < raw.size() || (off == 0 && raw.empty())) {
        size_t len = std::min<size_t>(65535, raw.size() - off);
        bool last = (off + len == raw.size());
        z.push_back(last ? 1 : 0);
        z.push_back((uint8_t)len);
        z.push_back((uint8_t)(len >> 8));
        z.push_back((uint8_t)(~len & 0xFF));
        z.push_back((uint8_t)((~len >> 8) & 0xFF));
        z.insert(z.end(), raw.begin() + off, raw.begin() + off + len);
        off += len;
        if (raw.empty()) break;
    }
    uint32_t ad = adler32(raw.data(), raw.size());
    putBE32(z, ad);

    std::vector<uint8_t> png;
    const uint8_t sig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    png.insert(png.end(), sig, sig + 8);
    std::vector<uint8_t> ihdr;
    putBE32(ihdr, (uint32_t)w_);
    putBE32(ihdr, (uint32_t)h_);
    ihdr.push_back(8);   // bit depth
    ihdr.push_back(2);   // color type RGB
    ihdr.push_back(0);   // compression
    ihdr.push_back(0);   // filter
    ihdr.push_back(0);   // interlace
    putChunk(png, "IHDR", ihdr);
    putChunk(png, "IDAT", z);
    putChunk(png, "IEND", {});

    FILE* f = fopen(path.c_str(), "wb");
    if (!f) return false;
    bool ok = fwrite(png.data(), 1, png.size(), f) == png.size();
    fclose(f);
    return ok;
}

// ---------------------------------------------------------------------------
// Histogram renderer
// ---------------------------------------------------------------------------
bool renderHistPng(const Hist1D& h, const std::string& title,
                   const std::string& xlabel, const std::string& path) {
    const int W = 900, H = 650;
    const int L = 80, R = 30, T = 70, B = 80;
    Image img(W, H);
    int pw = W - L - R, ph = H - T - B;

    uint64_t ymax = 0;
    for (int i = 0; i < h.nbins(); i++) ymax = std::max(ymax, h.binContent(i));
    if (ymax == 0) ymax = 1;
    double ytop = ymax * 1.08;

    auto X = [&](double v) { return L + (int)((v - h.min()) / (h.max() - h.min()) * pw); };
    auto Y = [&](double v) { return T + ph - (int)(v / ytop * ph); };

    // axes
    img.line(L, T, L, T + ph, 0, 0, 0);
    img.line(L, T + ph, L + pw, T + ph, 0, 0, 0);

    // bars
    double bw = h.binWidth();
    for (int i = 0; i < h.nbins(); i++) {
        uint64_t c = h.binContent(i);
        if (c == 0) continue;
        int x0 = X(h.binCenter(i) - bw / 2);
        int x1 = X(h.binCenter(i) + bw / 2);
        int y0 = Y(c), y1 = T + ph;
        img.fillRect(x0, y0, std::max(1, x1 - x0), y1 - y0, 70, 130, 180);
    }
    // step outline (stays visible when bins are sub-pixel wide)
    {
        int px = -1, py = -1;
        for (int i = 0; i < h.nbins(); i++) {
            int x = X(h.binCenter(i));
            int y = Y(h.binContent(i));
            if (px >= 0) {
                img.line(px, py, x, py, 20, 40, 90);   // horizontal step
                img.line(x, py, x, y, 20, 40, 90);     // vertical step
            }
            px = x; py = y;
        }
    }

    // ticks + labels
    char buf[64];
    int sc = 2;
    snprintf(buf, sizeof buf, "%.6g", h.min());
    img.text(L, T + ph + 10, buf, sc);
    snprintf(buf, sizeof buf, "%.6g", (h.min() + h.max()) / 2);
    img.text(L + pw / 2 - img.textWidth(buf, sc) / 2, T + ph + 10, buf, sc);
    snprintf(buf, sizeof buf, "%.6g", h.max());
    img.text(L + pw - img.textWidth(buf, sc), T + ph + 10, buf, sc);
    snprintf(buf, sizeof buf, "0");
    img.text(L - 8 * sc, T + ph - 4, buf, sc);
    snprintf(buf, sizeof buf, "%llu", (unsigned long long)ymax);
    img.text(L - 10 * sc, Y(ymax) - 2, buf, sc);
    snprintf(buf, sizeof buf, "%llu", (unsigned long long)(ymax / 2));
    img.text(L - 10 * sc, Y(ymax / 2) - 2, buf, sc);

    // titles
    img.text(L + pw / 2 - img.textWidth(title, 3) / 2, 20, title, 3);
    img.text(L + pw / 2 - img.textWidth(xlabel, 2) / 2, H - 30, xlabel, 2);
    img.text(L + 6, T + 6, "COUNTS", 2);

    return img.writePng(path);
}

// ---------------------------------------------------------------------------
// Hit map renderer (heat map, rows = links, cols = channels)
// ---------------------------------------------------------------------------
bool renderMapPng(const HitMap& map, bool logScale, const std::string& title,
                  const std::string& path, const std::string& xlabel,
                  const std::string& ylabel, bool yZeroAtBottom) {
    const int L = 70, R = 30, T = 60, B = 70;
    // adaptive cell size so the cells stay square and the map fits nicely
    int cs = 640 / std::max(map.nch(), map.nlinks());
    if (cs < 1) cs = 1;
    if (cs > 32) cs = 32;
    const int fcs = cs > 1 ? cs - 1 : 1;  // filled cell size (square) px
    int W = L + map.nch() * cs + R;
    int H = T + map.nlinks() * cs + B;
    Image img(W, H);

    uint64_t mx = map.maxCount();
    double logMax = (mx > 1) ? std::log((double)mx + 1.0) : 1.0;

    for (int l = 0; l < map.nlinks(); l++) {
        int sr = yZeroAtBottom ? map.nlinks() - 1 - l : l;  // screen row
        for (int c = 0; c < map.nch(); c++) {
            uint64_t v = map.get(l, c);
            double t = 0;
            if (mx > 0) {
                if (logScale) t = std::log((double)v + 1.0) / logMax;
                else t = (double)v / (double)mx;
            }
            t = std::min(1.0, std::max(0.0, t));
            Rgb col = janusPaletteColor(t);  // same colormap as the Janus reference image
            img.fillRect(L + c * cs, T + sr * cs, fcs, fcs, col.r, col.g, col.b);
        }
    }
    img.rect(L, T, map.nch() * cs, map.nlinks() * cs, 0, 0, 0);

    // axis labels
    char buf[64];
    int sc = 2;
    for (int c = 0; c < map.nch(); c += 8) {
        snprintf(buf, sizeof buf, "%d", c);
        img.text(L + c * cs - img.textWidth(buf, sc) / 2, T + map.nlinks() * cs + 8, buf, sc);
    }
    for (int l = 0; l < map.nlinks(); l++) {
        int sr = yZeroAtBottom ? map.nlinks() - 1 - l : l;
        snprintf(buf, sizeof buf, "%d", l);
        img.text(L - 6 * sc, T + sr * cs + cs / 2 - 5, buf, sc);
    }
    img.text(L + map.nch() * cs / 2 - img.textWidth(xlabel, sc) / 2,
             H - 26, xlabel, sc);
    img.text(6, T - 20, ylabel, sc);
    snprintf(buf, sizeof buf, "MAX=%llu%s", (unsigned long long)mx, logScale ? " LOG" : "");
    img.text(W - L - img.textWidth(buf, sc) - 4, T - 20, buf, sc);
    img.text(L + map.nch() * cs / 2 - img.textWidth(title, 3) / 2, 18, title, 3);

    return img.writePng(path);
}

} // namespace png
