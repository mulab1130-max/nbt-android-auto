#ifndef F11_CLUSTER_PNG_HPP
#define F11_CLUSTER_PNG_HPP

// Self-contained BMW F11 525d Vehicle Display visual cluster renderer -> 8-bit Indexed PNG.
// Zero external dependencies (no libpng/zlib needed), C++98/-fno-exceptions/-fno-rtti clean.

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace f11viz {

enum {
    W = 560,
    H = 300,
    MAX_PNG_BYTES = 200000
};

// BMW NBT Dark-Amber Instrument Cluster Palette (8-bit indexed PNG)
enum ColorIdx {
    C_BG        = 0,  // #090C11 deep dark
    C_PANEL     = 1,  // #121822 card background
    C_BORDER    = 2,  // #263244 subtle border
    C_TRACK     = 3,  // #1F2937 gauge track
    C_MUTED     = 4,  // #7C8CA3 label grey
    C_TEXT      = 5,  // #E8EEF5 bright white
    C_AMBER     = 6,  // #FF8C00 BMW amber primary
    C_AMBER_HI  = 7,  // #FFB84D bright amber highlight
    C_RED       = 8,  // #EF4444 redline / alert
    C_GREEN     = 9,  // #22C55E live / OK / TJA
    C_BLUE      = 10, // #38BDF8 cool temp
    C_CYAN      = 11, // #06B6D4 intake / IC
    C_DIAL_BG   = 12, // #0E131B dial face
    C_TICK      = 13, // #94A3B8 dial tick
    C_HUB       = 14, // #CBD5E1 needle hub
    C_NUM_COLORS = 15
};

static const uint8_t kPalette[C_NUM_COLORS][3] = {
    {  9,  12,  17 }, // C_BG
    { 18,  24,  34 }, // C_PANEL
    { 38,  50,  68 }, // C_BORDER
    { 31,  41,  55 }, // C_TRACK
    {124, 140, 163 }, // C_MUTED
    {232, 238, 245 }, // C_TEXT
    {255, 140,   0 }, // C_AMBER
    {255, 184,  77 }, // C_AMBER_HI
    {239,  68,  68 }, // C_RED
    { 34, 197,  94 }, // C_GREEN
    { 56, 189, 248 }, // C_BLUE
    {  6, 182, 212 }, // C_CYAN
    { 14,  19,  27 }, // C_DIAL_BG
    {148, 163, 184 }, // C_TICK
    {203, 213, 225 }  // C_HUB
};

struct Telemetry {
    int connected;
    int tja_active;
    float rpm;
    float accel_pct;
    float boost_bar;
    float coolant_c;
    float trans_oil_c;
    float engine_oil_c;
    float intake_c;
    float post_ic_c;
    float egt_c;
    float batt_v;
    float batt_soc;
};

class Canvas {
public:
    uint8_t px[H][W];

    void clear(uint8_t c) { memset(px, c, sizeof(px)); }

    inline void plot(int x, int y, uint8_t c) {
        if ((unsigned)x < (unsigned)W && (unsigned)y < (unsigned)H) px[y][x] = c;
    }

    void fillRect(int x, int y, int w, int h, uint8_t c) {
        if (w <= 0 || h <= 0) return;
        int x0 = x < 0 ? 0 : x;
        int y0 = y < 0 ? 0 : y;
        int x1 = x + w > W ? W : x + w;
        int y1 = y + h > H ? H : y + h;
        for (int yy = y0; yy < y1; ++yy) {
            if (x1 > x0) memset(&px[yy][x0], c, (size_t)(x1 - x0));
        }
    }

    void drawRect(int x, int y, int w, int h, uint8_t c) {
        fillRect(x, y, w, 1, c);
        fillRect(x, y + h - 1, w, 1, c);
        fillRect(x, y, 1, h, c);
        fillRect(x + w - 1, y, 1, h, c);
    }

    void fillCircle(int cx, int cy, int r, uint8_t c) {
        int r2 = r * r;
        for (int dy = -r; dy <= r; ++dy) {
            for (int dx = -r; dx <= r; ++dx) {
                if (dx * dx + dy * dy <= r2) plot(cx + dx, cy + dy, c);
            }
        }
    }

    static inline int iabs(int v) { return v < 0 ? -v : v; }

    void drawThickLine(int x0, int y0, int x1, int y1, int thickness, uint8_t c) {
        int dx = x1 - x0, dy = y1 - y0;
        int steps = iabs(dx) > iabs(dy) ? iabs(dx) : iabs(dy);
        if (steps == 0) { fillCircle(x0, y0, thickness / 2, c); return; }
        int rad = thickness > 1 ? thickness / 2 : 0;
        for (int i = 0; i <= steps; ++i) {
            int x = x0 + (dx * i) / steps;
            int y = y0 + (dy * i) / steps;
            if (rad == 0) plot(x, y, c);
            else fillCircle(x, y, rad, c);
        }
    }

    // Draw circular arc from degStart to degEnd (0 deg = 3 o'clock, clockwise)
    void drawArc(int cx, int cy, int rIn, int rOut, float degStart, float degEnd, uint8_t c) {
        const double kDeg2Rad = 3.141592653589793 / 180.0;
        int steps = (int)((degEnd - degStart) * 2.5f);
        if (steps < 8) steps = 8;
        for (int i = 0; i <= steps; ++i) {
            double a = (degStart + (degEnd - degStart) * (double)i / (double)steps) * kDeg2Rad;
            double ca = cos(a), sa = sin(a);
            for (int r = rIn; r <= rOut; ++r) {
                plot(cx + (int)(ca * r + 0.5), cy + (int)(sa * r + 0.5), c);
            }
        }
    }

    // Minimal 5x7 uppercase/digits/symbols bitmap font
    static const uint8_t* glyph5x7(char ch) {
        if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 'a' + 'A');
        switch (ch) {
            case '0': { static const uint8_t g[7]={0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}; return g; }
            case '1': { static const uint8_t g[7]={0x04,0x0C,0x04,0x04,0x04,0x04,0x0E}; return g; }
            case '2': { static const uint8_t g[7]={0x0E,0x11,0x01,0x02,0x04,0x08,0x1F}; return g; }
            case '3': { static const uint8_t g[7]={0x1E,0x01,0x01,0x0E,0x01,0x01,0x1E}; return g; }
            case '4': { static const uint8_t g[7]={0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}; return g; }
            case '5': { static const uint8_t g[7]={0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E}; return g; }
            case '6': { static const uint8_t g[7]={0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}; return g; }
            case '7': { static const uint8_t g[7]={0x1F,0x01,0x02,0x04,0x08,0x08,0x08}; return g; }
            case '8': { static const uint8_t g[7]={0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}; return g; }
            case '9': { static const uint8_t g[7]={0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}; return g; }
            case 'A': { static const uint8_t g[7]={0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}; return g; }
            case 'B': { static const uint8_t g[7]={0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E}; return g; }
            case 'C': { static const uint8_t g[7]={0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}; return g; }
            case 'D': { static const uint8_t g[7]={0x1C,0x12,0x11,0x11,0x11,0x12,0x1C}; return g; }
            case 'E': { static const uint8_t g[7]={0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}; return g; }
            case 'F': { static const uint8_t g[7]={0x1F,0x10,0x10,0x1E,0x10,0x10,0x10}; return g; }
            case 'G': { static const uint8_t g[7]={0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}; return g; }
            case 'H': { static const uint8_t g[7]={0x11,0x11,0x11,0x1F,0x11,0x11,0x11}; return g; }
            case 'I': { static const uint8_t g[7]={0x0E,0x04,0x04,0x04,0x04,0x04,0x0E}; return g; }
            case 'J': { static const uint8_t g[7]={0x07,0x02,0x02,0x02,0x12,0x12,0x0C}; return g; }
            case 'K': { static const uint8_t g[7]={0x11,0x12,0x14,0x18,0x14,0x12,0x11}; return g; }
            case 'L': { static const uint8_t g[7]={0x10,0x10,0x10,0x10,0x10,0x10,0x1F}; return g; }
            case 'M': { static const uint8_t g[7]={0x11,0x1B,0x15,0x15,0x11,0x11,0x11}; return g; }
            case 'N': { static const uint8_t g[7]={0x11,0x19,0x15,0x13,0x11,0x11,0x11}; return g; }
            case 'O': { static const uint8_t g[7]={0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}; return g; }
            case 'P': { static const uint8_t g[7]={0x1E,0x11,0x11,0x1E,0x10,0x10,0x10}; return g; }
            case 'R': { static const uint8_t g[7]={0x1E,0x11,0x11,0x1E,0x14,0x12,0x11}; return g; }
            case 'S': { static const uint8_t g[7]={0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}; return g; }
            case 'T': { static const uint8_t g[7]={0x1F,0x04,0x04,0x04,0x04,0x04,0x04}; return g; }
            case 'U': { static const uint8_t g[7]={0x11,0x11,0x11,0x11,0x11,0x11,0x0E}; return g; }
            case 'V': { static const uint8_t g[7]={0x11,0x11,0x11,0x11,0x11,0x0A,0x04}; return g; }
            case 'W': { static const uint8_t g[7]={0x11,0x11,0x11,0x15,0x15,0x1B,0x11}; return g; }
            case 'X': { static const uint8_t g[7]={0x11,0x11,0x0A,0x04,0x0A,0x11,0x11}; return g; }
            case 'Y': { static const uint8_t g[7]={0x11,0x11,0x0A,0x04,0x04,0x04,0x04}; return g; }
            case 'Z': { static const uint8_t g[7]={0x1F,0x01,0x02,0x04,0x08,0x10,0x1F}; return g; }
            case '.': { static const uint8_t g[7]={0x00,0x00,0x00,0x00,0x00,0x0C,0x0C}; return g; }
            case ':': { static const uint8_t g[7]={0x00,0x0C,0x0C,0x00,0x0C,0x0C,0x00}; return g; }
            case '-': { static const uint8_t g[7]={0x00,0x00,0x00,0x1F,0x00,0x00,0x00}; return g; }
            case '+': { static const uint8_t g[7]={0x00,0x04,0x04,0x1F,0x04,0x04,0x00}; return g; }
            case '%': { static const uint8_t g[7]={0x19,0x1A,0x02,0x04,0x08,0x0B,0x13}; return g; }
            case '/': { static const uint8_t g[7]={0x01,0x02,0x02,0x04,0x08,0x08,0x10}; return g; }
            case '[': { static const uint8_t g[7]={0x0E,0x08,0x08,0x08,0x08,0x08,0x0E}; return g; }
            case ']': { static const uint8_t g[7]={0x0E,0x02,0x02,0x02,0x02,0x02,0x0E}; return g; }
            case '|': { static const uint8_t g[7]={0x04,0x04,0x04,0x04,0x04,0x04,0x04}; return g; }
            case '*': { static const uint8_t g[7]={0x0C,0x12,0x12,0x0C,0x00,0x00,0x00}; return g; } // degree symbol
            default:  { static const uint8_t g[7]={0,0,0,0,0,0,0}; return g; }
        }
    }

    void drawText(int x, int y, const char* s, int scale, uint8_t c) {
        if (!s) return;
        int curX = x;
        while (*s) {
            const uint8_t* g = glyph5x7(*s++);
            for (int r = 0; r < 7; ++r) {
                for (int col = 0; col < 5; ++col) {
                    if (g[r] & (1 << (4 - col))) {
                        fillRect(curX + col * scale, y + r * scale, scale, scale, c);
                    }
                }
            }
            curX += 6 * scale;
        }
    }

    void drawTextCentered(int cx, int y, const char* s, int scale, uint8_t c) {
        int len = (int)strlen(s);
        int w = len > 0 ? (len * 6 - 1) * scale : 0;
        drawText(cx - w / 2, y, s, scale, c);
    }

    void drawDial(int cx, int cy, int radius, float value, float minV, float maxV, float redV,
                  const char* title, const char* valStr, const char* unitStr) {
        const float startDeg = 135.0f;
        const float sweepDeg = 270.0f;
        fillCircle(cx, cy, radius, C_DIAL_BG);
        drawArc(cx, cy, radius - 10, radius - 2, startDeg, startDeg + sweepDeg, C_TRACK);

        // Redline arc
        if (redV < maxV) {
            float redRatio = (redV - minV) / (maxV - minV);
            if (redRatio < 0.0f) redRatio = 0.0f;
            if (redRatio > 1.0f) redRatio = 1.0f;
            drawArc(cx, cy, radius - 10, radius - 2,
                    startDeg + sweepDeg * redRatio, startDeg + sweepDeg, C_RED);
        }

        // Active value arc
        float ratio = (value - minV) / (maxV - minV);
        if (ratio < 0.0f) ratio = 0.0f;
        if (ratio > 1.0f) ratio = 1.0f;
        if (ratio > 0.01f) {
            uint8_t arcCol = (value >= redV) ? C_RED : C_AMBER;
            drawArc(cx, cy, radius - 10, radius - 2, startDeg, startDeg + sweepDeg * ratio, arcCol);
        }

        // Major ticks (9 ticks)
        const double kDeg2Rad = 3.141592653589793 / 180.0;
        for (int i = 0; i <= 8; ++i) {
            double a = (startDeg + sweepDeg * (double)i / 8.0) * kDeg2Rad;
            int x0 = cx + (int)(cos(a) * (radius - 16));
            int y0 = cy + (int)(sin(a) * (radius - 16));
            int x1 = cx + (int)(cos(a) * (radius - 11));
            int y1 = cy + (int)(sin(a) * (radius - 11));
            drawThickLine(x0, y0, x1, y1, 1, C_TICK);
        }

        // Needle
        double na = (startDeg + sweepDeg * ratio) * kDeg2Rad;
        int nx = cx + (int)(cos(na) * (radius - 15));
        int ny = cy + (int)(sin(na) * (radius - 15));
        drawThickLine(cx, cy, nx, ny, 3, C_AMBER_HI);
        fillCircle(cx, cy, 5, C_HUB);

        drawTextCentered(cx, cy - 30, title, 1, C_MUTED);
        drawTextCentered(cx, cy + 18, valStr, 2, C_TEXT);
        drawTextCentered(cx, cy + 38, unitStr, 1, C_AMBER);
    }

    void drawMiniCard(int x, int y, int w, int h, const char* title, const char* valStr,
                      float ratio, uint8_t barCol) {
        fillRect(x, y, w, h, C_PANEL);
        drawRect(x, y, w, h, C_BORDER);
        drawText(x + 8, y + 6, title, 1, C_MUTED);
        drawText(x + 8, y + 18, valStr, 2, C_TEXT);
        int bx = x + 8, by = y + h - 10, bw = w - 16;
        fillRect(bx, by, bw, 5, C_TRACK);
        if (ratio < 0.0f) ratio = 0.0f;
        if (ratio > 1.0f) ratio = 1.0f;
        int fw = (int)(bw * ratio + 0.5f);
        if (fw > 0) fillRect(bx, by, fw, 5, barCol);
    }
};

// ---- Minimal PNG encoder (8-bit indexed palette, uncompressed DEFLATE) ----
static inline void putBe32(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)((v >> 24) & 0xFF);
    p[1] = (uint8_t)((v >> 16) & 0xFF);
    p[2] = (uint8_t)((v >> 8) & 0xFF);
    p[3] = (uint8_t)(v & 0xFF);
}

static uint32_t crc32Update(uint32_t crc, const uint8_t* data, size_t len) {
    crc ^= 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int b = 0; b < 8; ++b) {
            crc = (crc >> 1) ^ (0xEDB88320u & (uint32_t)(-(int32_t)(crc & 1u)));
        }
    }
    return crc ^ 0xFFFFFFFFu;
}

static size_t appendChunk(uint8_t* out, size_t pos, const char tag[4], const uint8_t* data, size_t len) {
    putBe32(out + pos, (uint32_t)len);
    memcpy(out + pos + 4, tag, 4);
    if (len > 0) memcpy(out + pos + 8, data, len);
    uint32_t crc = crc32Update(0, out + pos + 4, 4 + len);
    putBe32(out + pos + 8 + len, crc);
    return pos + 12 + len;
}

static size_t encodeIndexedPng(const Canvas& cv, uint8_t* out, size_t outMax) {
    static const uint8_t kSig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    const size_t rawRow = 1 + W;
    const size_t rawTotal = rawRow * H;
    // Stored DEFLATE blocks (max 65535 bytes each)
    const size_t nBlocks = (rawTotal + 65534) / 65535;
    const size_t zLen = 2 + rawTotal + nBlocks * 5 + 4;
    if (outMax < 8 + 25 + 12 + C_NUM_COLORS * 3 + 12 + zLen + 12) return 0;

    size_t pos = 0;
    memcpy(out + pos, kSig, 8);
    pos += 8;

    // IHDR: width, height, bit_depth=8, color_type=3 (indexed), comp=0, filter=0, interlace=0
    uint8_t ihdr[13];
    putBe32(ihdr + 0, W);
    putBe32(ihdr + 4, H);
    ihdr[8] = 8; ihdr[9] = 3; ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;
    pos = appendChunk(out, pos, "IHDR", ihdr, 13);

    // PLTE
    uint8_t plte[C_NUM_COLORS * 3];
    for (int i = 0; i < C_NUM_COLORS; ++i) {
        plte[i * 3 + 0] = kPalette[i][0];
        plte[i * 3 + 1] = kPalette[i][1];
        plte[i * 3 + 2] = kPalette[i][2];
    }
    pos = appendChunk(out, pos, "PLTE", plte, sizeof(plte));

    // IDAT (zlib header + stored DEFLATE blocks + Adler32)
    putBe32(out + pos, (uint32_t)zLen);
    memcpy(out + pos + 4, "IDAT", 4);
    uint8_t* zp = out + pos + 8;
    size_t z = 0;
    zp[z++] = 0x78; zp[z++] = 0x01; // zlib no-compression header

    uint32_t s1 = 1, s2 = 0;
    size_t rawIdx = 0;
    for (size_t b = 0; b < nBlocks; ++b) {
        size_t chunkLen = rawTotal - rawIdx;
        if (chunkLen > 65535) chunkLen = 65535;
        uint8_t bfinal = (b + 1 == nBlocks) ? 1 : 0;
        zp[z++] = bfinal;
        zp[z++] = (uint8_t)(chunkLen & 0xFF);
        zp[z++] = (uint8_t)((chunkLen >> 8) & 0xFF);
        uint16_t nlen = (uint16_t)(~chunkLen);
        zp[z++] = (uint8_t)(nlen & 0xFF);
        zp[z++] = (uint8_t)((nlen >> 8) & 0xFF);

        for (size_t k = 0; k < chunkLen; ++k) {
            size_t r = rawIdx / rawRow;
            size_t c = rawIdx % rawRow;
            uint8_t byteVal = (c == 0) ? 0 : cv.px[r][c - 1];
            zp[z++] = byteVal;
            s1 += byteVal; if (s1 >= 65521) s1 -= 65521;
            s2 += s1;      if (s2 >= 65521) s2 -= 65521;
            rawIdx++;
        }
    }
    putBe32(zp + z, (s2 << 16) | s1);
    z += 4;
    uint32_t idatCrc = crc32Update(0, out + pos + 4, 4 + z);
    putBe32(out + pos + 8 + z, idatCrc);
    pos += 12 + z;

    pos = appendChunk(out, pos, "IEND", NULL, 0);
    return pos;
}

static size_t renderClusterPng(const Telemetry& t, uint8_t* outPng, size_t outMax) {
    static Canvas cv; // static to avoid putting 168 KB on QNX HMI thread stack
    cv.clear(C_BG);

    // Top BMW Amber header bar
    cv.fillRect(0, 0, W, 28, C_PANEL);
    cv.fillRect(0, 28, W, 2, C_AMBER);
    cv.drawText(12, 10, "BMW F11 525D XDRIVE  |  VEHICLE DISPLAY", 1, C_TEXT);
    if (t.tja_active) {
        cv.fillRect(W - 142, 6, 62, 16, C_GREEN);
        cv.drawText(W - 135, 10, "TJA ON", 1, C_BG);
    }
    cv.fillCircle(W - 60, 14, 4, t.connected ? C_GREEN : C_AMBER);
    cv.drawText(W - 50, 10, t.connected ? "LIVE" : "WAIT", 1, t.connected ? C_GREEN : C_AMBER);

    // Two large analog dials: BOOST (left) & RPM (right)
    char buf[32];
    snprintf(buf, sizeof(buf), "%+.2f", t.boost_bar);
    cv.drawDial(145, 118, 72, t.boost_bar, -0.5f, 2.2f, 1.9f, "BOOST", buf, "BAR");

    snprintf(buf, sizeof(buf), "%.0f", t.rpm);
    cv.drawDial(415, 118, 72, t.rpm, 0.0f, 5000.0f, 4400.0f, "ENGINE", buf, "RPM");

    // Center column: ACCEL % bar + Intake/IC + Battery
    cv.fillRect(232, 46, 96, 46, C_PANEL);
    cv.drawRect(232, 46, 96, 46, C_BORDER);
    cv.drawTextCentered(280, 52, "ACCEL", 1, C_MUTED);
    snprintf(buf, sizeof(buf), "%.0f%%", t.accel_pct);
    cv.drawTextCentered(280, 64, buf, 2, C_AMBER_HI);
    cv.fillRect(240, 82, 80, 5, C_TRACK);
    int accW = (int)(80.0f * (t.accel_pct < 0 ? 0 : (t.accel_pct > 100 ? 100 : t.accel_pct)) / 100.0f);
    if (accW > 0) cv.fillRect(240, 82, accW, 5, C_AMBER);

    cv.fillRect(232, 98, 96, 44, C_PANEL);
    cv.drawRect(232, 98, 96, 44, C_BORDER);
    cv.drawTextCentered(280, 104, "IN / IC", 1, C_MUTED);
    snprintf(buf, sizeof(buf), "%.0f/%.0f*", t.intake_c, t.post_ic_c);
    cv.drawTextCentered(280, 118, buf, 1, C_CYAN);

    cv.fillRect(232, 148, 96, 44, C_PANEL);
    cv.drawRect(232, 148, 96, 44, C_BORDER);
    cv.drawTextCentered(280, 154, "BATTERY", 1, C_MUTED);
    snprintf(buf, sizeof(buf), "%.1fV %.0f%%", t.batt_v, t.batt_soc);
    cv.drawTextCentered(280, 168, buf, 1, t.batt_v >= 12.2f ? C_GREEN : C_RED);

    // Bottom 4 temperature gauge cards
    const int cw = 130, ch = 56, cy = 204, gap = 8;
    int x0 = 8;

    snprintf(buf, sizeof(buf), "%.0f*C", t.coolant_c);
    uint8_t cltCol = t.coolant_c < 70 ? C_BLUE : (t.coolant_c > 102 ? C_RED : C_GREEN);
    cv.drawMiniCard(x0, cy, cw, ch, "COOLANT", buf, (t.coolant_c - 20.0f) / 100.0f, cltCol);

    snprintf(buf, sizeof(buf), "%.0f*C", t.trans_oil_c);
    uint8_t atfCol = t.trans_oil_c < 50 ? C_BLUE : (t.trans_oil_c > 105 ? C_RED : C_AMBER);
    cv.drawMiniCard(x0 + (cw + gap), cy, cw, ch, "8HP TRANS OIL", buf, (t.trans_oil_c - 20.0f) / 100.0f, atfCol);

    snprintf(buf, sizeof(buf), "%.0f*C", t.engine_oil_c);
    uint8_t oilCol = t.engine_oil_c < 65 ? C_BLUE : (t.engine_oil_c > 118 ? C_RED : C_AMBER);
    cv.drawMiniCard(x0 + 2 * (cw + gap), cy, cw, ch, "ENGINE OIL", buf, (t.engine_oil_c - 20.0f) / 110.0f, oilCol);

    snprintf(buf, sizeof(buf), "%.0f*C", t.egt_c);
    uint8_t egtCol = t.egt_c > 550 ? C_RED : (t.egt_c > 350 ? C_AMBER : C_CYAN);
    cv.drawMiniCard(x0 + 3 * (cw + gap), cy, cw, ch, "PRE-DPF EGT", buf, t.egt_c / 700.0f, egtCol);

    // Footer hint
    cv.drawText(10, H - 14, "LIVE HSFZ/UDS TELEMETRY  |  N47D20D DDE731 + ZF 8HP", 1, C_MUTED);

    return encodeIndexedPng(cv, outPng, outMax);
}

} // namespace f11viz

#endif // F11_CLUSTER_PNG_HPP
