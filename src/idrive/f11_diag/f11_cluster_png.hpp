#ifndef F11_CLUSTER_PNG_HPP
#define F11_CLUSTER_PNG_HPP

// BMW F11 525d xDrive Vehicle Display — 2x5 horizontal bar grid matching the reference iDrive cluster.
// Renders 760x340 24-bit RGB PNG compressed with pure-C++ RFC1951 fixed-Huffman DEFLATE (~25-45 KB).
// Zero external dependencies (no libpng/zlib), C++98 / -fno-exceptions / -fno-rtti clean.

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace f11viz {

enum {
    W = 668,
    H = 340,
    MAX_PNG_BYTES = 262144
};

// BMW NBT Dark-Graphite & Amber/White Instrument Palette
enum ColorIdx {
    C_BG        = 0,  // #07090D deep iDrive black
    C_CARD      = 1,  // #151921 card fill
    C_CARD_TOP  = 2,  // #1D232E subtle top highlight
    C_BORDER    = 3,  // #343D4D crisp thin card border
    C_TRACK     = 4,  // #0C0F14 bar track groove
    C_TRACK_BDR = 5,  // #3A4250 bar groove outline
    C_LABEL     = 6,  // #C8D2DE clean silver-white label
    C_VALUE     = 7,  // #F4F7FA crisp bright white value
    C_UNIT      = 8,  // #94A0B0 subtle unit
    C_AMBER     = 9,  // #E87A14 BMW classic amber bar
    C_AMBER_HI  = 10, // #FFA838 bright amber tip
    C_WHITE_BAR = 11, // #DCE4EE white/silver indicator bar
    C_RED       = 12, // #E53935 high temp / alert
    C_BLUE      = 13, // #38BDF8 cold temp / xDrive front
    C_GREEN     = 14, // #22C55E live / healthy batt / normal
    C_ICON      = 15, // #D8E0EA crisp icon white
    C_BLUE_DIM  = 16, // #174663 dim blue (idle front axle)
    C_AMBER_DIM = 17, // #5E3410 dim amber (low rear load)
    C_NUM_COLORS = 18
};

static const uint8_t kPalette[C_NUM_COLORS][3] = {
    {  7,   9,  13 }, // C_BG
    { 21,  25,  33 }, // C_CARD
    { 29,  35,  46 }, // C_CARD_TOP
    { 52,  61,  77 }, // C_BORDER
    { 12,  15,  20 }, // C_TRACK
    { 58,  66,  80 }, // C_TRACK_BDR
    {200, 210, 222 }, // C_LABEL
    {244, 247, 250 }, // C_VALUE
    {148, 160, 176 }, // C_UNIT
    {232, 122,  20 }, // C_AMBER
    {255, 168,  56 }, // C_AMBER_HI
    {220, 228, 238 }, // C_WHITE_BAR
    {229,  57,  53 }, // C_RED
    { 56, 189, 248 }, // C_BLUE
    { 34, 197,  94 }, // C_GREEN
    {216, 224, 234 }, // C_ICON
    { 23,  70,  99 }, // C_BLUE_DIM
    { 94,  52,  16 }  // C_AMBER_DIM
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
    float eng_trq_nm;
    float xdrv_front_nm;
    int xdrv_ok;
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
            case 'Q': { static const uint8_t g[7]={0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}; return g; }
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
            case '(': { static const uint8_t g[7]={0x02,0x04,0x08,0x08,0x08,0x04,0x02}; return g; }
            case ')': { static const uint8_t g[7]={0x08,0x04,0x02,0x02,0x02,0x04,0x08}; return g; }
            case '<': { static const uint8_t g[7]={0x02,0x04,0x08,0x10,0x08,0x04,0x02}; return g; }
            case '=': { static const uint8_t g[7]={0x00,0x00,0x1F,0x00,0x1F,0x00,0x00}; return g; }
            case '>': { static const uint8_t g[7]={0x08,0x04,0x02,0x01,0x02,0x04,0x08}; return g; }
            case '*': { static const uint8_t g[7]={0x0C,0x12,0x12,0x0C,0x00,0x00,0x00}; return g; }
            default:  { static const uint8_t g[7]={0,0,0,0,0,0,0}; return g; }
        }
    }

    int textWidth(const char* s, int scale) const {
        if (!s || !*s) return 0;
        int len = (int)strlen(s);
        return (len * 6 - 1) * scale;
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

    void drawTextRight(int rx, int y, const char* s, int scale, uint8_t c) {
        drawText(rx - textWidth(s, scale), y, s, scale, c);
    }

    void drawTextCenter(int cx, int y, const char* s, int scale, uint8_t c) {
        drawText(cx - textWidth(s, scale) / 2, y, s, scale, c);
    }

    void drawCircleOutline(int cx, int cy, int r, uint8_t c) {
        for (int deg = 0; deg < 360; deg += 2) {
            float rad = (float)deg * 0.01745329f;
            plot(cx + (int)(cosf(rad) * (float)r), cy + (int)(sinf(rad) * (float)r), c);
        }
    }

    // Thick circular arc sweep in degrees (0=right, 90=down, 180=left, 270=up)
    void drawArcRing(int cx, int cy, int rOuter, int rInner, float startDeg, float endDeg, uint8_t c) {
        if (endDeg <= startDeg) return;
        const int r2o = rOuter * rOuter;
        const int r2i = rInner * rInner;
        for (int dy = -rOuter; dy <= rOuter; ++dy) {
            for (int dx = -rOuter; dx <= rOuter; ++dx) {
                int d2 = dx * dx + dy * dy;
                if (d2 > r2o || d2 < r2i) continue;
                float ang = atan2f((float)dy, (float)dx) * 57.29578f;
                if (ang < startDeg - 180.0f) ang += 360.0f;
                if (ang < startDeg) ang += 360.0f;
                if (ang >= startDeg && ang <= endDeg) {
                    plot(cx + dx, cy + dy, c);
                }
            }
        }
    }

    // BMW NBT Sport Display circular arc gauge (144 deg .. 396 deg = 252 deg sweep)
    void drawArcGauge(int cx, int cy, int r, float frac, const char* label,
                      const char* valStr, const char* unitStr, uint8_t fillColor, bool redZone) {
        if (frac < 0.0f) frac = 0.0f;
        if (frac > 1.0f) frac = 1.0f;
        const float a0 = 144.0f;
        const float a1 = 396.0f;
        // Background track
        drawArcRing(cx, cy, r, r - 9, a0, a1, C_CARD_TOP);
        drawArcRing(cx, cy, r - 1, r - 8, a0, a1, C_TRACK);
        // Subtle tick marks (11 ticks)
        for (int i = 0; i <= 10; ++i) {
            float deg = a0 + (a1 - a0) * ((float)i / 10.0f);
            float rad = deg * 0.01745329f;
            uint8_t tc = (redZone && i >= 8) ? C_RED : C_BORDER;
            for (int rr = r - 15; rr <= r - 10; ++rr) {
                plot(cx + (int)(cosf(rad) * (float)rr), cy + (int)(sinf(rad) * (float)rr), tc);
            }
        }
        // Active arc fill
        if (frac > 0.005f) {
            float af = a0 + (a1 - a0) * frac;
            drawArcRing(cx, cy, r, r - 9, a0, af, fillColor);
            float tip = af - 4.0f;
            if (tip < a0) tip = a0;
            drawArcRing(cx, cy, r, r - 9, tip, af,
                        fillColor == (uint8_t)C_AMBER ? (uint8_t)C_AMBER_HI : (fillColor == (uint8_t)C_BLUE ? (uint8_t)C_VALUE : fillColor));
        }
        // Centered label, value, unit
        drawTextCenter(cx, cy - 22, label, 1, C_LABEL);
        drawTextCenter(cx, cy - 6, valStr, 2, C_VALUE);
        if (unitStr && unitStr[0]) {
            drawTextCenter(cx, cy + 16, unitStr, 1, C_UNIT);
        }
    }

    // BMW 6WA Black-Panel Amber style row (pure black, thin divider, 22-segment glowing bar)
    void draw6waCell(int x, int y, int w, int h, int iconKind,
                     const char* label, const char* valueStr, const char* unitStr,
                     bool hasBar, float barFrac, uint8_t barColor) {
        fillRect(x, y, w, h, C_TRACK);
        fillRect(x, y + h - 1, w, 1, C_BORDER);

        drawIcon(x + 8, y + 9, iconKind);
        drawText(x + 28, y + 12, label, 1, C_LABEL);

        int unitW = (unitStr && unitStr[0]) ? textWidth(unitStr, 1) + 4 : 0;
        if (unitStr && unitStr[0]) {
            drawTextRight(x + w - 8, y + 18, unitStr, 1, C_UNIT);
        }
        drawTextRight(x + w - 8 - unitW, y + 11, valueStr, 2, C_VALUE);

        if (hasBar) {
            if (barFrac < 0.0f) barFrac = 0.0f;
            if (barFrac > 1.0f) barFrac = 1.0f;
            int bx = x + 10;
            int by = y + h - 16;
            int bw = w - 20;
            int bh = 8;
            const int segs = 22;
            int filled = (int)(barFrac * (float)segs + 0.5f);
            int sw = (bw - (segs - 1) * 2) / segs;
            if (sw < 2) sw = 2;
            for (int i = 0; i < segs; ++i) {
                uint8_t sc = C_CARD;
                if (i < filled) {
                    sc = (i == filled - 1 && barColor == (uint8_t)C_AMBER) ? (uint8_t)C_AMBER_HI : barColor;
                }
                fillRect(bx + i * (sw + 2), by, sw, bh, sc);
            }
        }
    }

    // Minimal crisp 16x14 BMW-style icons inside each card
    void drawIcon(int x, int y, int kind) {
        if (kind == 0) { // Tachometer / Accel dial
            drawRect(x + 2, y + 2, 12, 10, C_ICON);
            fillRect(x + 7, y + 4, 2, 5, C_AMBER);
        } else if (kind == 1) { // Turbo / Boost snail
            drawRect(x + 2, y + 3, 10, 9, C_ICON);
            fillRect(x + 5, y + 6, 4, 3, C_AMBER);
            fillRect(x + 12, y + 3, 3, 3, C_ICON);
        } else if (kind == 2) { // Temperature / Thermometer
            fillRect(x + 6, y + 1, 3, 9, C_ICON);
            fillRect(x + 4, y + 9, 7, 4, C_AMBER);
            fillRect(x + 10, y + 3, 4, 1, C_ICON);
            fillRect(x + 10, y + 6, 4, 1, C_ICON);
        } else if (kind == 3) { // Gearbox / Oil drop
            drawRect(x + 2, y + 2, 12, 10, C_ICON);
            fillRect(x + 5, y + 5, 6, 4, C_AMBER);
        } else if (kind == 4) { // Battery
            drawRect(x + 1, y + 4, 14, 9, C_ICON);
            fillRect(x + 3, y + 2, 3, 2, C_ICON);
            fillRect(x + 10, y + 2, 3, 2, C_ICON);
            fillRect(x + 4, y + 8, 3, 1, C_GREEN);
            fillRect(x + 9, y + 8, 3, 1, C_AMBER);
        } else { // DPF / Exhaust
            drawRect(x + 2, y + 4, 11, 7, C_ICON);
            fillRect(x + 5, y + 6, 5, 3, C_AMBER);
            fillRect(x + 13, y + 6, 3, 2, C_ICON);
        }
    }

    // Reference BMW Vehicle Display horizontal bar cell (368 x 60 px)
    void drawCell(int x, int y, int w, int h, int iconKind,
                  const char* label, const char* value, const char* unit,
                  bool hasBar, float ratio, uint8_t barCol) {
        // Card body + subtle top sheen + crisp border
        fillRect(x, y, w, h, C_CARD);
        fillRect(x + 1, y + 1, w - 2, 2, C_CARD_TOP);
        drawRect(x, y, w, h, C_BORDER);

        // Left icon + title
        drawIcon(x + 10, y + 8, iconKind);
        drawText(x + 32, y + 10, label, 2, C_LABEL);

        // Right-aligned large value + smaller unit
        int unitW = unit && unit[0] ? textWidth(unit, 1) + 5 : 0;
        if (unit && unit[0]) {
            drawTextRight(x + w - 12, y + 32, unit, 1, C_UNIT);
        }
        drawTextRight(x + w - 12 - unitW, y + 22, value, 3, C_VALUE);

        // Horizontal progress bar on the lower-left (matching reference layout)
        if (hasBar) {
            int bx = x + 12;
            int by = y + h - 14;
            int bw = w - 150;
            if (bw < 110) bw = 110;
            fillRect(bx, by, bw, 8, C_TRACK);
            drawRect(bx, by, bw, 8, C_TRACK_BDR);
            // Mid tick mark
            fillRect(bx + bw / 2, by - 2, 1, 12, C_BORDER);

            if (ratio < 0.0f) ratio = 0.0f;
            if (ratio > 1.0f) ratio = 1.0f;
            int fw = (int)((bw - 2) * ratio + 0.5f);
            if (fw > 0) {
                fillRect(bx + 1, by + 1, fw, 6, barCol);
                if (fw >= 4) fillRect(bx + fw - 2, by + 1, 3, 6, C_AMBER_HI);
            }
        }
    }
};

// ---- Pure-C++ RFC1951 Fixed-Huffman DEFLATE + PNG Encoder (zero external libs) ----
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

struct BitWriter {
    uint8_t* buf;
    size_t maxLen;
    size_t pos;
    uint32_t bitBuf;
    int bitCnt;
    bool overflow;

    BitWriter(uint8_t* b, size_t m) : buf(b), maxLen(m), pos(0), bitBuf(0), bitCnt(0), overflow(false) {}

    inline void putBits(uint32_t val, int n) {
        bitBuf |= (val << bitCnt);
        bitCnt += n;
        while (bitCnt >= 8) {
            if (pos < maxLen) buf[pos++] = (uint8_t)(bitBuf & 0xFF);
            else overflow = true;
            bitBuf >>= 8;
            bitCnt -= 8;
        }
    }

    inline void putRevBits(uint32_t val, int n) {
        uint32_t rev = 0;
        for (int i = 0; i < n; ++i) rev = (rev << 1) | ((val >> i) & 1u);
        putBits(rev, n);
    }

    inline void emitLitLen(int sym) {
        if (sym <= 143)      putRevBits((uint32_t)(0x30 + sym), 8);
        else if (sym <= 255) putRevBits((uint32_t)(0x190 + (sym - 144)), 9);
        else if (sym <= 279) putRevBits((uint32_t)(sym - 256), 7);
        else                 putRevBits((uint32_t)(0xC0 + (sym - 280)), 8);
    }

    inline void emitMatch(int length, int dist) {
        // Length code (RFC 1951 section 3.2.5)
        static const uint16_t kLenBase[29] = {
            3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,
            35,43,51,59,67,83,99,115,131,163,195,227,258
        };
        static const uint8_t kLenExtra[29] = {
            0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,
            3,3,3,3,4,4,4,4,5,5,5,5,0
        };
        int lc = 0;
        while (lc < 28 && length >= kLenBase[lc + 1]) ++lc;
        emitLitLen(257 + lc);
        if (kLenExtra[lc] > 0) putBits((uint32_t)(length - kLenBase[lc]), kLenExtra[lc]);

        // Distance code (supports dist 1..4096; we use dist=1 or dist=3 for RGB pixel runs)
        static const uint16_t kDistBase[24] = {
            1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,
            257,385,513,769,1025,1537,2049,3073
        };
        static const uint8_t kDistExtra[24] = {
            0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,
            7,7,8,8,9,9,10,10
        };
        int dc = 0;
        while (dc < 23 && dist >= kDistBase[dc + 1]) ++dc;
        putRevBits((uint32_t)dc, 5);
        if (kDistExtra[dc] > 0) putBits((uint32_t)(dist - kDistBase[dc]), kDistExtra[dc]);
    }

    void flush() {
        if (bitCnt > 0) {
            if (pos < maxLen) buf[pos++] = (uint8_t)(bitBuf & 0xFF);
            else overflow = true;
            bitBuf = 0;
            bitCnt = 0;
        }
    }
};

static size_t appendChunk(uint8_t* out, size_t pos, const char tag[4], const uint8_t* data, size_t len) {
    putBe32(out + pos, (uint32_t)len);
    memcpy(out + pos + 4, tag, 4);
    if (len > 0) memcpy(out + pos + 8, data, len);
    uint32_t crc = crc32Update(0, out + pos + 4, 4 + len);
    putBe32(out + pos + 8 + len, crc);
    return pos + 12 + len;
}

struct DpfTelemetry {
    int connected;
    int regen_active;
    int regen_req;
    int regen_blocked;
    int regen_aborted;
    float soot_g;
    float ash_g;
    float coolant_c;
    float egt_c;
    float backp_bar;
    float diffp_bar;
    unsigned rem_km;
    unsigned avg_km;
    unsigned since_km;
    float fuel_l;
    unsigned time_s;
    char status_msg[64];
};

static size_t encodeCompressedRgb24Png(const Canvas& cv, int imgH, uint8_t* out, size_t outMax) {
    static const uint8_t kSig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (outMax < 128 || imgH <= 0 || imgH > H) return 0;

    size_t pos = 0;
    memcpy(out + pos, kSig, 8);
    pos += 8;

    // IHDR: 760 x imgH, 8-bit truecolor RGB24 (color_type=2)
    uint8_t ihdr[13];
    putBe32(ihdr + 0, W);
    putBe32(ihdr + 4, (uint32_t)imgH);
    ihdr[8] = 8; ihdr[9] = 2; ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;
    pos = appendChunk(out, pos, "IHDR", ihdr, 13);

    // IDAT placeholder header
    size_t idatStart = pos;
    memcpy(out + pos + 4, "IDAT", 4);
    uint8_t* zp = out + pos + 8;
    size_t zMax = outMax - pos - 24;
    if (zMax < 64) return 0;

    zp[0] = 0x78; zp[1] = 0x01; // zlib header
    BitWriter bw(zp + 2, zMax - 6);
    bw.putBits(1, 1); // BFINAL = 1
    bw.putBits(1, 2); // BTYPE = 01 (Fixed Huffman)

    uint32_t s1 = 1, s2 = 0;
    static uint8_t rowBuf[1 + W * 3];
    const size_t rowLen = 1 + (size_t)W * 3;

    for (int y = 0; y < imgH; ++y) {
        rowBuf[0] = 0; // PNG filter type 0 (None)
        for (int x = 0; x < W; ++x) {
            uint8_t idx = cv.px[y][x];
            if (idx >= C_NUM_COLORS) idx = 0;
            rowBuf[1 + x * 3 + 0] = kPalette[idx][0];
            rowBuf[1 + x * 3 + 1] = kPalette[idx][1];
            rowBuf[1 + x * 3 + 2] = kPalette[idx][2];
        }
        // Update Adler-32 over raw row
        for (size_t i = 0; i < rowLen; ++i) {
            s1 += rowBuf[i]; if (s1 >= 65521) s1 -= 65521;
            s2 += s1;        if (s2 >= 65521) s2 -= 65521;
        }
        // Fast RGB-stride RLE compression (matches dist=3 for identical horizontal RGB pixels!)
        size_t i = 0;
        while (i < rowLen) {
            int bestLen = 0;
            int bestDist = 3;
            if (i >= 3) {
                int m = 0;
                while (m < 258 && i + (size_t)m < rowLen && rowBuf[i + m] == rowBuf[i + m - 3]) ++m;
                if (m >= 3) { bestLen = m; bestDist = 3; }
            }
            if (bestLen >= 3) {
                bw.emitMatch(bestLen, bestDist);
                i += (size_t)bestLen;
            } else {
                bw.emitLitLen(rowBuf[i]);
                ++i;
            }
        }
    }
    bw.emitLitLen(256); // End of block
    bw.flush();
    if (bw.overflow) return 0;

    size_t zLen = 2 + bw.pos + 4;
    putBe32(zp + 2 + bw.pos, (s2 << 16) | s1);
    putBe32(out + idatStart, (uint32_t)zLen);
    uint32_t idatCrc = crc32Update(0, out + idatStart + 4, 4 + zLen);
    putBe32(out + idatStart + 8 + zLen, idatCrc);
    pos = idatStart + 12 + zLen;

    pos = appendChunk(out, pos, "IEND", NULL, 0);
    return pos;
}

// 1) Drive Display (구동계정보, 668x340): BMW NBT Sport Display style
//    Top: 4 Sport Arc Gauges (RPM, BOOST, TORQUE, ACCEL)
//    Bottom: 2x3 compact bars (COOLANT, ENGINE OIL, TRANS OIL, DPF, IN / IC, BATTERY)
static inline size_t renderClusterPng(const Telemetry& t, uint8_t* outPng, size_t outMax) {
    static Canvas cv;
    cv.clear(C_BG);

    char v[32];

    // Top row: 4 circular arc gauges across 668px (centers at 85, 251, 417, 583; r=56)
    const int cy = 84;
    const int r = 56;

    snprintf(v, sizeof(v), "%.0f", t.rpm);
    cv.drawArcGauge(85, cy, r, t.rpm / 5000.0f, "RPM", v, "rpm",
                    t.rpm >= 4300.0f ? C_RED : C_AMBER, true);

    snprintf(v, sizeof(v), "%.2f", t.boost_bar);
    cv.drawArcGauge(251, cy, r, (t.boost_bar + 0.1f) / 2.3f, "BOOST", v, "bar",
                    t.boost_bar >= 1.9f ? C_RED : C_AMBER, true);

    snprintf(v, sizeof(v), "%.0f", t.eng_trq_nm);
    cv.drawArcGauge(417, cy, r, t.eng_trq_nm > 0.0f ? (t.eng_trq_nm / 500.0f) : 0.0f,
                    "TORQUE", v, "Nm", C_AMBER, false);

    snprintf(v, sizeof(v), "%.0f", t.accel_pct);
    cv.drawArcGauge(583, cy, r, t.accel_pct / 100.0f, "ACCEL", v, "%",
                    C_WHITE_BAR, false);

    // Bottom 2x3 compact sport bar cards (y = 162..334, ch=52, gapY=6)
    const int padX = 8, gapX = 10, gapY = 6, topY = 162;
    const int cw = (W - padX * 2 - gapX) / 2; // 321 px
    const int ch = 52;
    const int col0 = padX;
    const int col1 = padX + cw + gapX;

    // Row 0: COOLANT | ENGINE OIL
    snprintf(v, sizeof(v), "%.0f", t.coolant_c);
    cv.drawCell(col0, topY + 0 * (ch + gapY), cw, ch, 2,
                "COOLANT", v, "*C", true, (t.coolant_c - 20.0f) / 100.0f,
                t.coolant_c < 70.0f ? C_BLUE : (t.coolant_c > 102.0f ? C_RED : C_AMBER));

    snprintf(v, sizeof(v), "%.0f", t.engine_oil_c);
    cv.drawCell(col1, topY + 0 * (ch + gapY), cw, ch, 2,
                "ENGINE OIL", v, "*C", true, (t.engine_oil_c - 20.0f) / 110.0f,
                t.engine_oil_c < 65.0f ? C_BLUE : (t.engine_oil_c > 118.0f ? C_RED : C_AMBER));

    // Row 1: TRANS OIL | DPF (pre-DPF EGT)
    snprintf(v, sizeof(v), "%.0f", t.trans_oil_c);
    cv.drawCell(col0, topY + 1 * (ch + gapY), cw, ch, 3,
                "TRANS OIL", v, "*C", true, (t.trans_oil_c - 20.0f) / 100.0f,
                t.trans_oil_c < 50.0f ? C_BLUE : (t.trans_oil_c > 105.0f ? C_RED : C_AMBER));

    snprintf(v, sizeof(v), "%.0f", t.egt_c);
    cv.drawCell(col1, topY + 1 * (ch + gapY), cw, ch, 5,
                "DPF", v, "*C", true, t.egt_c / 700.0f,
                t.egt_c > 550.0f ? C_RED : C_AMBER);

    // Row 2: IN / IC | BATTERY
    snprintf(v, sizeof(v), "%.0f/%.0f", t.intake_c, t.post_ic_c);
    cv.drawCell(col0, topY + 2 * (ch + gapY), cw, ch, 5,
                "IN / IC", v, "*C", false, 0.0f, C_AMBER);

    if (t.batt_soc > 0.5f) {
        snprintf(v, sizeof(v), "%.1fV/%.0f%%", t.batt_v, t.batt_soc);
    } else {
        snprintf(v, sizeof(v), "%.1fV", t.batt_v);
    }
    cv.drawCell(col1, topY + 2 * (ch + gapY), cw, ch, 4,
                "BATTERY", v, "", false, 0.0f,
                t.batt_v >= 12.2f ? C_GREEN : C_RED);

    return encodeCompressedRgb24Png(cv, H, outPng, outMax);
}

enum { DPF_H = 290 };

// 2) DPF Diagnosis (DPF 진단 및 재생, 668x290): BMW 6WA Black-Panel Amber style
//    Clean 2x4 segmented amber bars, NO top clutter strip below the regen button.
static inline size_t renderDpfPng(const DpfTelemetry& d, uint8_t* outPng, size_t outMax) {
    static Canvas cv;
    cv.clear(C_BG);

    const int padX = 8, topY = 8, gapX = 12, gapY = 6;
    const int cw = (W - padX * 2 - gapX) / 2;       // 320 px
    const int ch = (DPF_H - topY - 8 - gapY * 3) / 4; // 64 px
    const int col0 = padX;
    const int col1 = padX + cw + gapX;

    char v[32];

    // Row 0: SOOT MASS (0..60 g) | OIL ASH (0..80 g)
    snprintf(v, sizeof(v), "%.1f", d.soot_g);
    cv.draw6waCell(col0, topY + 0 * (ch + gapY), cw, ch, 5,
                   "SOOT MASS", v, "g", true, d.soot_g / 60.0f,
                   d.soot_g >= 50.0f ? C_RED : (d.soot_g >= 35.0f ? C_AMBER : C_GREEN));

    snprintf(v, sizeof(v), "%.1f", d.ash_g);
    cv.draw6waCell(col1, topY + 0 * (ch + gapY), cw, ch, 5,
                   "OIL ASH", v, "g", true, d.ash_g / 80.0f,
                   d.ash_g >= 60.0f ? C_RED : C_AMBER);

    // Row 1: COOLANT (20..120 C) | PRE-DPF EGT (0..700 C)
    snprintf(v, sizeof(v), "%.0f", d.coolant_c);
    cv.draw6waCell(col0, topY + 1 * (ch + gapY), cw, ch, 2,
                   "COOLANT", v, "*C", true, (d.coolant_c - 20.0f) / 100.0f,
                   d.coolant_c < 75.0f ? C_BLUE : (d.coolant_c > 102.0f ? C_RED : C_AMBER));

    snprintf(v, sizeof(v), "%.0f", d.egt_c);
    cv.draw6waCell(col1, topY + 1 * (ch + gapY), cw, ch, 5,
                   "PRE-DPF EGT", v, "*C", true, d.egt_c / 700.0f,
                   d.egt_c >= 550.0f ? C_RED : C_AMBER);

    // Row 2: AVG REGEN INTERVAL | DIFF PRESSURE (hPa)
    snprintf(v, sizeof(v), "%u", d.avg_km);
    cv.draw6waCell(col0, topY + 2 * (ch + gapY), cw, ch, 0,
                   "AVG REGEN", v, "km", false, 0.0f, C_WHITE_BAR);

    const float diffp_hpa = d.diffp_bar * 1000.0f;
    snprintf(v, sizeof(v), "%.0f", diffp_hpa);
    cv.draw6waCell(col1, topY + 2 * (ch + gapY), cw, ch, 1,
                   "DIFF PRESS", v, "hPa", true,
                   diffp_hpa > 0.0f ? (diffp_hpa / 300.0f) : 0.0f,
                   diffp_hpa >= 250.0f ? C_RED : C_AMBER);

    // Row 3: REGEN STATE | LAST REGEN (KM / TIME)
    const char* rstate = !d.connected ? "WAIT"
                       : (d.regen_active ? "ACTIVE"
                       : (d.regen_blocked ? "BLOCKED"
                       : (d.regen_req ? "REQUEST" : "NORMAL")));
    uint8_t rcol = !d.connected ? C_AMBER
                 : (d.regen_active ? C_AMBER
                 : (d.regen_blocked ? C_RED
                 : (d.regen_req ? C_AMBER_HI : C_GREEN)));
    cv.draw6waCell(col0, topY + 3 * (ch + gapY), cw, ch, 3,
                   "REGEN ST", rstate, "", false, 0.0f, rcol);

    unsigned hrs = d.time_s / 3600U;
    unsigned mins = (d.time_s % 3600U) / 60U;
    snprintf(v, sizeof(v), "%uKM %02u:%02u", d.since_km, hrs, mins);
    cv.draw6waCell(col1, topY + 3 * (ch + gapY), cw, ch, 0,
                   "LAST RGN", v, "", false, 0.0f, C_WHITE_BAR);

    return encodeCompressedRgb24Png(cv, DPF_H, outPng, outMax);
}

// 3) xDrive Torque Split (xDrive 구동력, 668x340): BMW NBT Sport Display + glowing 4-wheel chassis
static inline size_t renderXdrivePng(const Telemetry& t, uint8_t* outPng, size_t outMax) {
    static Canvas cv;
    cv.clear(C_BG);

    float frontNm = (t.xdrv_ok && t.xdrv_front_nm > 0.0f) ? t.xdrv_front_nm : 0.0f;
    float engNm   = t.eng_trq_nm > 0.0f ? t.eng_trq_nm : 0.0f;
    float rearNm  = engNm > frontNm ? (engNm - frontNm) : 0.0f;

    float fFrac = frontNm / 220.0f;
    if (fFrac > 1.0f) fFrac = 1.0f;
    float rFrac = rearNm / 320.0f;
    if (rFrac > 1.0f) rFrac = 1.0f;

    int fPct = 0, rPct = 100;
    if (frontNm + rearNm > 1.0f) {
        fPct = (int)((frontNm * 100.0f) / (frontNm + rearNm) + 0.5f);
        if (fPct < 0) fPct = 0;
        if (fPct > 100) fPct = 100;
        rPct = 100 - fPct;
    }

    // Left panel: 4-wheel glowing drivetrain wireframe (x=8..342, y=8..332)
    const int lx = 8, ly = 8, lw = 334, lh = 324;
    cv.fillRect(lx, ly, lw, lh, C_TRACK);
    cv.drawRect(lx, ly, lw, lh, C_BORDER);

    const int cx = lx + lw / 2;   // 175
    const int cy = ly + lh / 2;   // 170
    const int fy = cy - 76;       // front axle Y
    const int ry = cy + 78;       // rear axle Y

    // Subtle car chassis silhouette
    cv.drawRect(cx - 88, cy - 122, 176, 244, C_CARD_TOP);
    cv.drawRect(cx - 87, cy - 121, 174, 242, C_CARD);

    uint8_t frontCol = frontNm > 15.0f ? C_BLUE : C_BLUE_DIM;
    uint8_t rearCol  = rearNm  > 45.0f ? C_AMBER : C_AMBER_DIM;
    uint8_t rearTip  = rearNm  > 120.0f ? (uint8_t)C_AMBER_HI : rearCol;

    // Center driveshaft (transfer case -> rear diff)
    cv.fillRect(cx - 4, cy - 28, 8, (ry - (cy - 28)), rearCol);
    if (rearNm > 80.0f) cv.fillRect(cx - 2, cy - 28, 4, (ry - (cy - 28)), rearTip);

    // Front propeller shaft (transfer case -> front axle)
    cv.fillRect(cx - 3, fy, 6, (cy - 20) - fy, frontCol);

    // Front axle bar
    cv.fillRect(cx - 72, fy - 4, 144, 8, frontCol);
    if (frontNm > 60.0f) cv.fillRect(cx - 72, fy - 2, 144, 4, C_VALUE);

    // Rear axle bar
    cv.fillRect(cx - 72, ry - 4, 144, 8, rearCol);
    if (rearNm > 120.0f) cv.fillRect(cx - 72, ry - 2, 144, 4, C_AMBER_HI);

    // Engine block (front center)
    cv.fillRect(cx - 20, fy - 24, 40, 38, C_CARD_TOP);
    cv.drawRect(cx - 20, fy - 24, 40, 38, C_UNIT);
    cv.drawTextCenter(cx, fy - 9, "N47", 1, C_LABEL);

    // Transfer case (center)
    cv.fillRect(cx - 16, cy - 24, 32, 42, C_CARD_TOP);
    cv.drawRect(cx - 16, cy - 24, 32, 42, frontNm > 15.0f ? C_BLUE : C_AMBER);
    cv.drawTextCenter(cx, cy - 6, "VTG", 1, C_VALUE);

    // Rear differential
    cv.fillRect(cx - 14, ry - 12, 28, 24, C_CARD_TOP);
    cv.drawRect(cx - 14, ry - 12, 28, 24, rearCol);

    // Draw 4 wheels with live torque fill inside each tire
    const int wx[4] = { cx - 76, cx + 76, cx - 76, cx + 76 };
    const int wy[4] = { fy, fy, ry, ry };
    for (int i = 0; i < 4; ++i) {
        bool isFront = (i < 2);
        float wf = isFront ? fFrac : rFrac;
        uint8_t wc = isFront ? frontCol : rearCol;
        uint8_t wFill = isFront ? (frontNm > 15.0f ? C_BLUE : C_BLUE_DIM)
                                : (rearNm > 45.0f ? C_AMBER : C_AMBER_DIM);
        int x0 = wx[i] - 16, y0 = wy[i] - 32;
        cv.fillRect(x0, y0, 32, 64, C_CARD);
        cv.drawRect(x0, y0, 32, 64, wc);
        cv.drawRect(x0 + 1, y0 + 1, 30, 62, wc);
        int fh = (int)(54.0f * wf + 0.5f);
        if (fh > 54) fh = 54;
        if (fh > 0) {
            cv.fillRect(x0 + 5, y0 + 59 - fh, 22, fh, wFill);
        }
    }

    cv.drawTextCenter(cx, ly + 10, "FRONT AXLE (VTG)", 1, frontNm > 15.0f ? C_BLUE : C_LABEL);
    cv.drawTextCenter(cx, ly + lh - 18, "REAR AXLE (EST)", 1, rearNm > 45.0f ? C_AMBER_HI : C_LABEL);

    // Right panel: Sport Arc Gauge (ENGINE TRQ) + FRONT/REAR bars + SPLIT ratio bar
    const int rx = 352, rw = W - rx - 8; // 308 px
    char v[32];

    snprintf(v, sizeof(v), "%.0f", engNm);
    cv.drawArcGauge(rx + rw / 2, 82, 58, engNm / 500.0f,
                    t.connected ? "ENGINE TRQ" : "WAIT", v, "Nm", C_AMBER, false);

    snprintf(v, sizeof(v), "%.0f", frontNm);
    cv.drawCell(rx, 158, rw, 52, 0, "FRONT (XDRV)", v, "Nm", true, fFrac, C_BLUE);

    snprintf(v, sizeof(v), "%.0f", rearNm);
    cv.drawCell(rx, 216, rw, 52, 0, "REAR (EST)", v, "Nm", true, rFrac, C_AMBER);

    // Split bar card (y = 274..332, h = 58)
    const int by = 274, bh = 58;
    cv.fillRect(rx, by, rw, bh, C_CARD);
    cv.drawRect(rx, by, rw, bh, C_BORDER);
    snprintf(v, sizeof(v), "SPLIT  F %d%% : R %d%%", fPct, rPct);
    cv.drawText(rx + 10, by + 10, v, 1, C_VALUE);

    const int bx = rx + 10, bw = rw - 20, barY = by + 30, barH = 16;
    cv.fillRect(bx, barY, bw, barH, C_TRACK);
    int fw = (bw * fPct) / 100;
    if (fw > 0) cv.fillRect(bx, barY, fw, barH, C_BLUE);
    if (bw - fw > 0) cv.fillRect(bx + fw, barY, bw - fw, barH, C_AMBER);
    cv.drawRect(bx, barY, bw, barH, C_TRACK_BDR);

    return encodeCompressedRgb24Png(cv, H, outPng, outMax);
}

} // namespace f11viz

#endif // F11_CLUSTER_PNG_HPP
