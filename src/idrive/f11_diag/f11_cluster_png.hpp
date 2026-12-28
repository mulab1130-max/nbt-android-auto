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
#include <unistd.h>

namespace f11viz {

enum {
    W = 668,
    H = 340,
    MAX_PNG_BYTES = 98304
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
    C_QR_DARK   = 18, // #000000 pure black QR module
    C_QR_LIGHT  = 19, // #E8E8E8 crisp anti-bloom light gray QR background
    C_NUM_COLORS = 20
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
    { 94,  52,  16 }, // C_AMBER_DIM
    {  0,   0,   0 }, // C_QR_DARK
    {232, 232, 232 }  // C_QR_LIGHT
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
    bool most;
    unsigned mask;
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
        // Crisp visible metallic track ring (13 px thick)
        drawArcRing(cx, cy, r, r - 13, a0, a1, C_BORDER);
        drawArcRing(cx, cy, r - 2, r - 11, a0, a1, C_CARD_TOP);
        // Tick marks (11 ticks)
        for (int i = 0; i <= 10; ++i) {
            float deg = a0 + (a1 - a0) * ((float)i / 10.0f);
            float rad = deg * 0.01745329f;
            uint8_t tc = (redZone && i >= 8) ? C_RED : C_UNIT;
            for (int rr = r - 20; rr <= r - 14; ++rr) {
                int px0 = cx + (int)(cosf(rad) * (float)rr);
                int py0 = cy + (int)(sinf(rad) * (float)rr);
                plot(px0, py0, tc);
                plot(px0 + 1, py0, tc);
            }
        }
        // Active arc fill
        if (frac > 0.005f) {
            float af = a0 + (a1 - a0) * frac;
            drawArcRing(cx, cy, r - 1, r - 12, a0, af, fillColor);
            float tip = af - 5.0f;
            if (tip < a0) tip = a0;
            drawArcRing(cx, cy, r - 1, r - 12, tip, af,
                        fillColor == (uint8_t)C_AMBER ? (uint8_t)C_AMBER_HI : (fillColor == (uint8_t)C_BLUE ? (uint8_t)C_VALUE : fillColor));
        }
        // Large centered value (scale=3), unit (scale=1/2), and bold bottom label (scale=2)
        int vScale = (strlen(valStr) <= 4) ? 3 : 2;
        int vY = (vScale == 3) ? (cy - 14) : (cy - 10);
        drawTextCenter(cx, vY, valStr, vScale, C_VALUE);
        if (unitStr && unitStr[0]) {
            drawTextCenter(cx, cy + 12, unitStr, 2, C_UNIT);
        }
        if (label && label[0]) {
            drawTextCenter(cx, cy + r - 22, label, 2, C_LABEL);
        }
    }

    // BMW 6WA Black-Panel Amber style row (pure black, thin divider, 20-segment glowing bar, large fonts)
    void draw6waCell(int x, int y, int w, int h, int iconKind,
                     const char* label, const char* valueStr, const char* unitStr,
                     bool hasBar, float barFrac, uint8_t barColor) {
        fillRect(x, y, w, h, C_TRACK);
        fillRect(x, y + h - 1, w, 1, C_BORDER);

        drawIcon(x + 8, y + 10, iconKind);
        drawText(x + 28, y + 11, label, 2, C_LABEL);

        int unitW = (unitStr && unitStr[0]) ? textWidth(unitStr, 2) + 4 : 0;
        if (unitStr && unitStr[0]) {
            drawTextRight(x + w - 8, y + 16, unitStr, 2, C_UNIT);
        }
        int vScale = (strlen(valueStr) <= 7) ? 3 : 2;
        int vY = (vScale == 3) ? (y + 8) : (y + 12);
        drawTextRight(x + w - 8 - unitW, vY, valueStr, vScale, C_VALUE);

        if (hasBar) {
            if (barFrac < 0.0f) barFrac = 0.0f;
            if (barFrac > 1.0f) barFrac = 1.0f;
            int bx = x + 10;
            int by = y + h - 18;
            int bw = w - 20;
            int bh = 12;
            const int segs = 20;
            int filled = (int)(barFrac * (float)segs + 0.5f);
            int sw = (bw - (segs - 1) * 3) / segs;
            if (sw < 2) sw = 2;
            for (int i = 0; i < segs; ++i) {
                uint8_t sc = C_CARD_TOP;
                if (i < filled) {
                    sc = (i == filled - 1 && barColor == (uint8_t)C_AMBER) ? (uint8_t)C_AMBER_HI : barColor;
                }
                fillRect(bx + i * (sw + 3), by, sw, bh, sc);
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
    char status_msg[96];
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

// 1) Drive Display (구동계정보, 668x340): BMW NBT Sport Display style (large visibility)
//    Top: 4 large Sport Arc Gauges (RPM, BOOST, TORQUE, ACCEL)
//    Bottom: 2x3 compact bars (COOLANT, ENGINE OIL, TRANS OIL, DPF, IN / IC, BATTERY)
static inline size_t renderClusterPng(const Telemetry& t, uint8_t* outPng, size_t outMax) {
    static Canvas cv;
    cv.clear(C_BG);

    char v[32];
    if (!t.connected) {
        const bool paused = access("/fs/ram3/f11-commute.lock/owner", F_OK) == 0;
        cv.drawTextCenter(W/2, 45, paused ? "DIAG PAUSED" : "RECONNECTING", 4, C_AMBER);
        cv.drawTextCenter(W/2, 105, "RPM --   BOOST --   TORQUE --   ACCEL --", 2, C_LABEL);
        cv.drawTextCenter(W/2, 160, "COOLANT       ENGINE OIL", 3, C_LABEL);
        char coolant[16] = "--", oil[16] = "--";
        if (t.coolant_c != 0) snprintf(coolant, sizeof(coolant), "%.0f*C", t.coolant_c);
        if (t.engine_oil_c != 0) snprintf(oil, sizeof(oil), "%.0f*C", t.engine_oil_c);
        cv.drawTextCenter(184, 207, coolant, 4, C_VALUE);
        cv.drawTextCenter(455, 207, oil, 4, C_VALUE);
        cv.drawTextCenter(W/2, 284, "TRANS --   DPF --   IN/IC --   BATT --", 2, C_LABEL);
        return encodeCompressedRgb24Png(cv, H, outPng, outMax);
    }
    const float trqDisp = ((t.rpm < 100.0f && (t.mask & 1)) || t.eng_trq_nm < 0.0f) ? 0.0f : t.eng_trq_nm;

    // Top row: 4 large circular arc gauges across 668px (centers at 85, 251, 417, 583; r=70)
    const int cy = 80;
    const int r = 70;

    snprintf(v, sizeof(v), "%.0f", t.rpm);
    if (t.most && !(t.mask&1)) strcpy(v,"--");
    cv.drawArcGauge(85, cy, r, t.rpm / 5000.0f, "RPM", v, "rpm",
                    t.rpm >= 4300.0f ? C_RED : C_AMBER, true);

    snprintf(v, sizeof(v), "%.2f", t.boost_bar);
    if (t.most && (t.mask&6)!=6) strcpy(v,"--");
    cv.drawArcGauge(251, cy, r, (t.boost_bar + 0.1f) / 2.3f, "BOOST", v, "bar",
                    t.boost_bar >= 1.9f ? C_RED : C_AMBER, true);

    snprintf(v, sizeof(v), "%.0f", trqDisp);
    if (t.most && !(t.mask&256)) strcpy(v,"--");
    cv.drawArcGauge(417, cy, r, trqDisp / 500.0f, "TORQUE", v, "Nm",
                    C_AMBER, false);

    snprintf(v, sizeof(v), "%.0f", t.accel_pct);
    if (t.most && !(t.mask&16)) strcpy(v,"--");
    cv.drawArcGauge(583, cy, r, t.accel_pct / 100.0f, "ACCEL", v, "%",
                    C_WHITE_BAR, false);

    // Bottom 2x3 compact sport bar cards (y = 156..334, ch=55, gapY=6)
    const int padX = 8, gapX = 10, gapY = 6, topY = 156;
    const int cw = (W - padX * 2 - gapX) / 2; // 321 px
    const int ch = 55;
    const int col0 = padX;
    const int col1 = padX + cw + gapX;

    // Row 0: COOLANT | ENGINE OIL
    snprintf(v, sizeof(v), "%.0f", t.coolant_c);
    if (t.most && !(t.mask&32) && !t.coolant_c) strcpy(v,"--");
    cv.drawCell(col0, topY + 0 * (ch + gapY), cw, ch, 2,
                "COOLANT", v, "*C", true, (t.coolant_c - 20.0f) / 100.0f,
                t.coolant_c < 70.0f ? C_BLUE : (t.coolant_c > 102.0f ? C_RED : C_AMBER));

    snprintf(v, sizeof(v), "%.0f", t.engine_oil_c);
    if (t.most && !(t.mask&256) && !t.engine_oil_c) strcpy(v,"--");
    cv.drawCell(col1, topY + 0 * (ch + gapY), cw, ch, 2,
                "ENGINE OIL", v, "*C", true, (t.engine_oil_c - 20.0f) / 110.0f,
                t.engine_oil_c < 65.0f ? C_BLUE : (t.engine_oil_c > 118.0f ? C_RED : C_AMBER));

    // Row 1: TRANS OIL | DPF (pre-DPF EGT)
    snprintf(v, sizeof(v), "%.0f", t.trans_oil_c);
    if (t.most && !(t.mask&128)) strcpy(v,"--");
    cv.drawCell(col0, topY + 1 * (ch + gapY), cw, ch, 3,
                "TRANS OIL", v, "*C", true, (t.trans_oil_c - 20.0f) / 100.0f,
                t.trans_oil_c < 50.0f ? C_BLUE : (t.trans_oil_c > 105.0f ? C_RED : C_AMBER));

    snprintf(v, sizeof(v), "%.0f", t.egt_c);
    if (t.most && !(t.mask&256)) strcpy(v,"--");
    cv.drawCell(col1, topY + 1 * (ch + gapY), cw, ch, 5,
                "DPF", v, "*C", true, t.egt_c / 700.0f,
                t.egt_c > 550.0f ? C_RED : C_AMBER);

    // Row 2: IN / IC | BATTERY
    snprintf(v, sizeof(v), "%.0f/%.0f", t.intake_c, t.post_ic_c);
    if (t.most && (t.mask&264)!=264) strcpy(v,"--");
    cv.drawCell(col0, topY + 2 * (ch + gapY), cw, ch, 5,
                "IN / IC", v, "*C", false, 0.0f, C_AMBER);

    if (t.most && !(t.mask & 64)) {
        strcpy(v,"--");
    } else if (t.batt_soc > 0.5f) {
        snprintf(v, sizeof(v), "%.1fV/%.0f%%", t.batt_v, t.batt_soc);
    } else {
        snprintf(v, sizeof(v), "%.1fV", t.batt_v);
    }
    cv.drawCell(col1, topY + 2 * (ch + gapY), cw, ch, 4,
                "BATTERY", v, "", false, 0.0f,
                t.batt_v >= 12.2f ? C_GREEN : C_RED);

    return encodeCompressedRgb24Png(cv, H, outPng, outMax);
}

enum { DPF_H = 240 };

// 2) DPF Diagnosis (DPF 진단 및 재생, 668x240 below Regen + Force Refresh buttons): BMW 6WA Black-Panel Amber style
static inline size_t renderDpfPng(const DpfTelemetry& d, uint8_t* outPng, size_t outMax) {
    static Canvas cv;
    cv.clear(C_BG);

    // Bottom status banner (always visible so regen OK / REJECTED reasons show immediately).
    const int barX = 8, barW = W - 16, barH = 22, barY = DPF_H - barH - 2; // y=216..237
    const char* smsg = d.status_msg[0] ? d.status_msg
                     : (d.connected ? "2E 5FB4 READY" : "DIAGD / MOST2 WAIT");
    uint8_t scol = C_AMBER;
    if (strncmp(smsg, "OK", 2) == 0) scol = C_GREEN;
    else if (strncmp(smsg, "REJECTED", 8) == 0 ||
             strncmp(smsg, "Comm error", 10) == 0 ||
             strncmp(smsg, "nbt_diagd offline", 17) == 0) scol = C_RED;

    if (!d.connected) {
        cv.drawTextCenter(W/2, 92, "DPF WAIT", 4, C_AMBER);
        cv.fillRect(barX, barY, barW, barH, C_CARD);
        cv.drawRect(barX, barY, barW, barH, scol);
        int sScale = (strlen(smsg) <= 52) ? 2 : 1;
        int sY = barY + (barH - 7 * sScale) / 2;
        cv.drawTextCenter(W/2, sY, smsg, sScale, scol);
        return encodeCompressedRgb24Png(cv, DPF_H, outPng, outMax);
    }
    const int padX = 8, topY = 3, gapX = 12, gapY = 3;
    const int cw = (W - padX * 2 - gapX) / 2;         // 320 px
    const int ch = 50;                                // 3 + 4*50 + 3*3 = 212 px (above y=216)
    const int col0 = padX;
    const int col1 = padX + cw + gapX;

    char v[32];

    // Row 0: SOOT MASS (0..60 g) | OIL ASH (0..80 g)
    snprintf(v, sizeof(v), "%.1f", d.soot_g);
    cv.draw6waCell(col0, topY + 0 * (ch + gapY), cw, ch, 5,
                   "SOOT", v, "g", true, d.soot_g / 60.0f,
                   d.soot_g >= 50.0f ? C_RED : (d.soot_g >= 35.0f ? C_AMBER : C_GREEN));

    snprintf(v, sizeof(v), "%.1f", d.ash_g);
    cv.draw6waCell(col1, topY + 0 * (ch + gapY), cw, ch, 5,
                   "OIL ASH", v, "g", true, d.ash_g / 80.0f,
                   d.ash_g >= 60.0f ? C_RED : C_AMBER);

    // Row 1: COOLANT (20..120 C) | DPF EGT (0..700 C)
    snprintf(v, sizeof(v), "%.0f", d.coolant_c);
    cv.draw6waCell(col0, topY + 1 * (ch + gapY), cw, ch, 2,
                   "COOLANT", v, "*C", true, (d.coolant_c - 20.0f) / 100.0f,
                   d.coolant_c < 75.0f ? C_BLUE : (d.coolant_c > 102.0f ? C_RED : C_AMBER));

    snprintf(v, sizeof(v), "%.0f", d.egt_c);
    cv.draw6waCell(col1, topY + 1 * (ch + gapY), cw, ch, 5,
                   "DPF EGT", v, "*C", true, d.egt_c / 700.0f,
                   d.egt_c >= 550.0f ? C_RED : C_AMBER);

    // Row 2: AVG REGEN INTERVAL | DIFF PRESSURE (hPa)
    snprintf(v, sizeof(v), "%u", d.avg_km);
    cv.draw6waCell(col0, topY + 2 * (ch + gapY), cw, ch, 0,
                   "AVG RGN", v, "km", false, 0.0f, C_WHITE_BAR);

    const float diffp_hpa = d.diffp_bar * 1000.0f;
    snprintf(v, sizeof(v), "%.0f", diffp_hpa);
    cv.draw6waCell(col1, topY + 2 * (ch + gapY), cw, ch, 1,
                   "DIFF P", v, "hPa", true,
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
                   "REGEN", rstate, "", false, 0.0f, rcol);

    unsigned hrs = d.time_s / 3600U;
    unsigned mins = (d.time_s % 3600U) / 60U;
    snprintf(v, sizeof(v), "%uKM %02u:%02u", d.since_km, hrs, mins);
    cv.draw6waCell(col1, topY + 3 * (ch + gapY), cw, ch, 0,
                   "LAST", v, "", false, 0.0f, C_WHITE_BAR);

    // Bottom status bar (OK / REJECTED / READY)
    cv.fillRect(barX, barY, barW, barH, C_CARD);
    cv.drawRect(barX, barY, barW, barH, scol);
    int sScale = (strlen(smsg) <= 52) ? 2 : 1;
    int sY = barY + (barH - 7 * sScale) / 2;
    cv.drawTextCenter(W/2, sY, smsg, sScale, scol);

    return encodeCompressedRgb24Png(cv, DPF_H, outPng, outMax);
}

// 3) xDrive Torque Split (xDrive 구동력, 668x340): BMW NBT Sport Display + large glowing 4-wheel chassis
static inline size_t renderXdrivePng(const Telemetry& t, uint8_t* outPng, size_t outMax) {
    static Canvas cv;
    cv.clear(C_BG);

    // VTG 22 40 03 (STATUS_ISTMOMENT) is the ATC35L multi-plate clutch clamping capacity (Nm),
    // NOT axle torque: car-verified 0 Nm (P), 23 Nm (coast), 146 Nm (creep), 406-485 Nm (light accel), ~1000 Nm (full lock).
    // Map clutch lockup (0..1000 Nm = 0..100%) to BMW xDrive's physical front/rear split (0:100 .. 50:50).
    // In P/N gears (CDS /fs/ram3/nbt-aa-gear: 1=N, 3=P, 15=P), transmission clutches are open -> 0 Nm at wheels.
    bool inParkOrNeutral = false;
    {
        FILE* gf = fopen("/fs/ram3/nbt-aa-gear", "r");
        if (gf) {
            char gb[32];
            size_t gn = fread(gb, 1, sizeof(gb) - 1, gf);
            fclose(gf);
            gb[gn] = '\0';
            const char* p = gb;
            while (*p && (*p < '0' || *p > '9')) ++p;
            if (*p) {
                int gearCode = atoi(p);
                if (gearCode == 1 || gearCode == 3 || gearCode == 15) inParkOrNeutral = true;
            }
        }
    }

    float clutchNm = (t.xdrv_ok && t.xdrv_front_nm > 0.0f) ? t.xdrv_front_nm : 0.0f;
    float engNm    = (t.rpm >= 100.0f && t.eng_trq_nm > 0.0f) ? t.eng_trq_nm : 0.0f;
    float driveNm  = inParkOrNeutral ? 0.0f : engNm;
    float lockFrac = inParkOrNeutral ? 0.0f : (clutchNm / 1000.0f);
    if (lockFrac < 0.0f) lockFrac = 0.0f;
    if (lockFrac > 1.0f) lockFrac = 1.0f;
    float fRatio   = lockFrac * 0.5f;   // 0..50% front (physical 50:50 max on normal pavement)
    float frontNm  = driveNm * fRatio;
    float rearNm   = driveNm - frontNm;

    float fFrac = frontNm / 225.0f;
    if (fFrac > 1.0f) fFrac = 1.0f;
    float rFrac = rearNm / 225.0f;
    if (rFrac > 1.0f) rFrac = 1.0f;

    int fPct = 0, rPct = inParkOrNeutral ? 0 : 100;
    if (!inParkOrNeutral && (driveNm > 1.0f || clutchNm > 1.0f)) {
        fPct = (int)(fRatio * 100.0f + 0.5f);
        if (fPct < 0) fPct = 0;
        if (fPct > 50) fPct = 50;
        rPct = 100 - fPct;
    }

    // Left panel: large bold 4-wheel glowing drivetrain diagram (x=8..342, y=6..334)
    const int lx = 8, ly = 6, lw = 334, lh = 328;
    cv.fillRect(lx, ly, lw, lh, C_TRACK);
    cv.drawRect(lx, ly, lw, lh, C_BORDER);

    const int cx = lx + lw / 2;   // 175
    const int cy = ly + lh / 2;   // 170
    const int fy = cy - 76;       // front axle Y
    const int ry = cy + 76;       // rear axle Y

    // Car chassis outline
    cv.drawRect(cx - 102, cy - 122, 204, 244, C_BORDER);
    cv.drawRect(cx - 101, cy - 121, 202, 242, C_CARD_TOP);

    const bool frontOn = frontNm > 15.0f;
    const bool rearOn  = rearNm  > 15.0f;
    uint8_t frontCol = frontOn ? C_BLUE : C_BLUE_DIM;
    uint8_t rearCol  = rearOn  ? C_AMBER : C_AMBER_DIM;
    uint8_t rearTip  = rearNm  > 60.0f ? (uint8_t)C_AMBER_HI : rearCol;

    // Thick center driveshaft (transfer case -> rear diff)
    cv.fillRect(cx - 6, cy - 26, 12, (ry - (cy - 26)), rearCol);
    if (rearNm > 60.0f) cv.fillRect(cx - 3, cy - 26, 6, (ry - (cy - 26)), rearTip);

    // Front propeller shaft
    cv.fillRect(cx - 4, fy, 8, (cy - 20) - fy, frontCol);

    // Thick front axle bar
    cv.fillRect(cx - 84, fy - 6, 168, 12, frontCol);
    if (frontNm > 60.0f) cv.fillRect(cx - 84, fy - 2, 168, 4, C_VALUE);

    // Thick rear axle bar
    cv.fillRect(cx - 84, ry - 6, 168, 12, rearCol);
    if (rearNm > 60.0f) cv.fillRect(cx - 84, ry - 2, 168, 4, C_AMBER_HI);

    // Engine block (front center)
    cv.fillRect(cx - 26, fy - 26, 52, 42, C_CARD_TOP);
    cv.drawRect(cx - 26, fy - 26, 52, 42, C_UNIT);
    cv.drawTextCenter(cx, fy - 12, "ENG", 2, C_LABEL);

    // Transfer case (center)
    cv.fillRect(cx - 24, cy - 22, 48, 44, C_CARD_TOP);
    cv.drawRect(cx - 24, cy - 22, 48, 44, frontOn ? C_BLUE : (rearOn ? C_AMBER : C_BORDER));
    cv.drawRect(cx - 23, cy - 21, 46, 42, frontOn ? C_BLUE : (rearOn ? C_AMBER : C_BORDER));
    cv.drawTextCenter(cx, cy - 7, "VTG", 2, C_VALUE);

    // Rear differential
    cv.fillRect(cx - 18, ry - 14, 36, 28, C_CARD_TOP);
    cv.drawRect(cx - 18, ry - 14, 36, 28, rearCol);

    // Draw 4 large wheels (42x76) with live torque fill inside each tire
    const int wx[4] = { cx - 88, cx + 88, cx - 88, cx + 88 };
    const int wy[4] = { fy, fy, ry, ry };
    for (int i = 0; i < 4; ++i) {
        bool isFront = (i < 2);
        float wf = isFront ? fFrac : rFrac;
        uint8_t wc = isFront ? frontCol : rearCol;
        uint8_t wFill = isFront ? frontCol : rearCol;
        int x0 = wx[i] - 21, y0 = wy[i] - 38;
        cv.fillRect(x0, y0, 42, 76, C_CARD);
        cv.drawRect(x0, y0, 42, 76, wc);
        cv.drawRect(x0 + 1, y0 + 1, 40, 74, wc);
        cv.drawRect(x0 + 2, y0 + 2, 38, 72, wc);
        int fh = (int)(64.0f * wf + 0.5f);
        if (fh > 64) fh = 64;
        if (fh > 0) {
            cv.fillRect(x0 + 6, y0 + 70 - fh, 30, fh, wFill);
        }
    }

    cv.drawTextCenter(cx, ly + 10, "FRONT", 2, frontOn ? C_BLUE : C_LABEL);
    cv.drawTextCenter(cx, ly + lh - 22, "REAR", 2, rearOn ? C_AMBER_HI : C_LABEL);

    // Right panel: Large Sport Arc Gauge (TORQUE) + FRONT/REAR bars + SPLIT ratio bar
    const int rx = 352, rw = W - rx - 8; // 308 px
    char v[32];

    snprintf(v, sizeof(v), "%.0f", engNm);
    cv.drawArcGauge(rx + rw / 2, 78, 68, engNm / 500.0f,
                    t.connected ? "TORQUE" : "WAIT", v, "Nm", C_AMBER, false);

    snprintf(v, sizeof(v), "%.0f", frontNm);
    cv.drawCell(rx, 156, rw, 54, 0, "FRONT", v, "Nm", true, fFrac, C_BLUE);

    snprintf(v, sizeof(v), "%.0f", rearNm);
    cv.drawCell(rx, 216, rw, 54, 0, "REAR", v, "Nm", true, rFrac, C_AMBER);

    // Split bar card (y = 276..334, h = 58)
    const int by = 276, bh = 58;
    cv.fillRect(rx, by, rw, bh, C_CARD);
    cv.drawRect(rx, by, rw, bh, C_BORDER);
    snprintf(v, sizeof(v), "F %d%% : R %d%%", fPct, rPct);
    cv.drawTextCenter(rx + rw / 2, by + 8, v, 2, C_VALUE);

    const int bx = rx + 10, bw = rw - 20, barY = by + 30, barH = 20;
    cv.fillRect(bx, barY, bw, barH, C_TRACK);
    int fw = (bw * fPct) / 100;
    if (fw > 0) cv.fillRect(bx, barY, fw, barH, C_BLUE);
    if (bw - fw > 0) cv.fillRect(bx + fw, barY, bw - fw, barH, C_AMBER);
    cv.drawRect(bx, barY, bw, barH, C_TRACK_BDR);

    return encodeCompressedRgb24Png(cv, H, outPng, outMax);
}

// 4) Trip Summary QR Sync (주행요약 QR 회수, 668x340): left 324x324 integer-scaled QR + right status card
static inline size_t renderQrPng(const uint8_t* qrModules, int qrSize,
                                 bool (*getModuleFn)(const uint8_t*, int, int),
                                 int pageIdx, int pageCnt, int totalTrips,
                                 int skippedActive, uint32_t batchId,
                                 int qrVersion, int eccLow, int pageTrips,
                                 const char* latestLine,
                                 uint8_t* outPng, size_t outMax) {
    static Canvas cv;
    cv.clear(C_BG);

    // Left 324x324 quiet-zone box (integer pixel scale, zero interpolation)
    const int boxX = 8, boxY = 8, boxW = 324;
    if (totalTrips > 0 && qrModules && getModuleFn && qrSize >= 21 && qrSize <= 73) {
        cv.fillRect(boxX, boxY, boxW, boxW, C_QR_LIGHT);
        int scale = boxW / (qrSize + 8); // >= 4px up to V14 (73+8=81, 324/81=4)
        if (scale < 1) scale = 1;
        int drawn = qrSize * scale;
        int ox = boxX + (boxW - drawn) / 2;
        int oy = boxY + (boxW - drawn) / 2;
        for (int my = 0; my < qrSize; ++my) {
            for (int mx = 0; mx < qrSize; ++mx) {
                if (getModuleFn(qrModules, mx, my)) {
                    cv.fillRect(ox + mx * scale, oy + my * scale, scale, scale, C_QR_DARK);
                }
            }
        }
    } else {
        cv.fillRect(boxX, boxY, boxW, boxW, C_CARD);
        cv.drawRect(boxX, boxY, boxW, boxW, C_BORDER);
        cv.drawTextCenter(boxX + boxW / 2, 118, "NO FINISHED", 3, C_AMBER);
        cv.drawTextCenter(boxX + boxW / 2, 152, "TRIPS READY", 3, C_AMBER);
        char skipTxt[32];
        snprintf(skipTxt, sizeof(skipTxt), "ACTIVE SKIP: %d", skippedActive);
        cv.drawTextCenter(boxX + boxW / 2, 206, skipTxt, 2, C_LABEL);
        cv.drawTextCenter(boxX + boxW / 2, 238, "PARK + RETRY", 2, C_UNIT);
    }

    // Right status panel (x=344..659, w=316, y=8..331, h=324)
    const int rx = 344, ry = 8, rw = W - rx - 8, rh = 324;
    cv.fillRect(rx, ry, rw, rh, C_CARD);
    cv.fillRect(rx + 1, ry + 1, rw - 2, 2, C_CARD_TOP);
    cv.drawRect(rx, ry, rw, rh, C_BORDER);

    cv.drawText(rx + 16, ry + 16, "TRIP QR SYNC", 2, C_AMBER_HI);
    cv.drawTextRight(rx + rw - 16, ry + 18, "F11QR", 1, C_UNIT);
    cv.fillRect(rx + 14, ry + 38, rw - 28, 1, C_BORDER);

    char line[48];
    if (pageCnt > 0) {
        snprintf(line, sizeof(line), "PAGE %d / %d", pageIdx + 1, pageCnt);
    } else {
        snprintf(line, sizeof(line), "PAGE 0 / 0");
    }
    cv.drawText(rx + 16, ry + 54, line, 3, C_VALUE);

    // Cycle progress bar
    const int bx = rx + 16, by = ry + 88, bw = rw - 32, bh = 12;
    cv.fillRect(bx, by, bw, bh, C_TRACK);
    cv.drawRect(bx, by, bw, bh, C_TRACK_BDR);
    if (pageCnt > 0) {
        int fw = ((bw - 2) * (pageIdx + 1)) / pageCnt;
        if (fw < 4) fw = 4;
        if (fw > bw - 2) fw = bw - 2;
        cv.fillRect(bx + 1, by + 1, fw, bh - 2, C_BLUE);
    }

    snprintf(line, sizeof(line), "TRIPS: %d  (PAGE %d)", totalTrips, pageTrips);
    cv.drawText(rx + 16, ry + 118, line, 2, C_LABEL);

    snprintf(line, sizeof(line), "ACTIVE SKIP: %d", skippedActive);
    cv.drawText(rx + 16, ry + 146, line, 2, skippedActive > 0 ? C_AMBER : C_GREEN);

    snprintf(line, sizeof(line), "BATCH: %08X", (unsigned)batchId);
    cv.drawText(rx + 16, ry + 174, line, 2, C_LABEL);

    if (totalTrips > 0 && qrVersion > 0) {
        int scale = boxW / (qrSize + 8);
        if (scale < 1) scale = 1;
        snprintf(line, sizeof(line), "QR V%d-%c  %dPX", qrVersion, eccLow ? 'L' : 'M', scale);
    } else {
        snprintf(line, sizeof(line), "QR IDLE");
    }
    cv.drawText(rx + 16, ry + 202, line, 2, C_UNIT);

    cv.fillRect(rx + 14, ry + 230, rw - 28, 1, C_BORDER);
    cv.drawText(rx + 16, ry + 242, "LATEST:", 1, C_UNIT);
    cv.drawText(rx + 16, ry + 256, latestLine && latestLine[0] ? latestLine : "--", 2, C_VALUE);

    cv.drawText(rx + 16, ry + 292, "SCAN: CARLOG PWA", 1, C_BLUE);
    cv.drawTextRight(rx + rw - 16, ry + 292, "BACK = EXIT", 1, C_UNIT);

    return encodeCompressedRgb24Png(cv, H, outPng, outMax);
}

struct MonitorData {
    Telemetry drive;
    DpfTelemetry dpf;
    double rail, maf, egr, minV, ambient, idleP, loadP, ibsV, altA, battTemp, fuelTemp, railTgt;
    bool railOk, mafOk, egrOk, minOk, ambientOk, idleOk, loadOk, ibsVOk, altAOk, battTempOk, fuelTempOk, railTgtOk;
};

static inline size_t renderMonitor(int tab,const MonitorData& m,uint8_t* out,size_t cap) {
    const Telemetry& v=m.drive;
    const DpfTelemetry& d=m.dpf;
    if (tab==0) return renderClusterPng(v,out,cap);
    if (tab==1) return renderXdrivePng(v,out,cap);
    if (tab==2) return renderDpfPng(d,out,cap);
    static Canvas cv;
    cv.clear(C_BG);
    const char* title=tab==3 ? "INJECTION / TURBO" : tab==4 ? "8HP / TRANSMISSION" :
                      tab==5 ? "BATTERY / IBS" : "DPF / STATISTICS";
    cv.drawText(16,12,title,3,C_AMBER);
    char val[8][24];
    const char* name[8];
    for (int j=0;j<8;++j) strcpy(val[j],"--");
    if (tab==3) {
        const char* keys[]={"CYL 1 MG","CYL 2 MG","CYL 3 MG","CYL 4 MG","RAIL BAR","MAF KG/H","BOOST BAR","EGR CMD %"};
        memcpy(name,keys,sizeof name);
        if (m.railOk && m.railTgtOk) snprintf(val[4],24,"%.0f/%.0f",m.rail,m.railTgt);
        else if (m.railOk) snprintf(val[4],24,"%.1f",m.rail);
        if (m.mafOk) snprintf(val[5],24,"%.1f",m.maf);
        if (v.connected && (v.mask&6)==6) snprintf(val[6],24,"%.2f",v.boost_bar);
        if (m.egrOk) snprintf(val[7],24,"%.1f",m.egr);
    } else if (tab==4) {
        if (v.connected && (v.mask&128)) snprintf(val[0],24,"%.0f C",v.trans_oil_c);
        cv.drawTextRight(W-16,12,val[0],3,C_VALUE);
        cv.drawText(30,65,"CLUTCH",2,C_LABEL);
        cv.drawText(210,65,"FILL MBAR",2,C_LABEL);
        cv.drawText(430,65,"FAST MS",2,C_LABEL);
        for (int j=0;j<5;++j) {
            char label[2]={(char)('A'+j),0};
            cv.drawText(56,102+j*43,label,3,C_AMBER);
            cv.drawText(244,102+j*43,"--",3,C_VALUE);
            cv.drawText(457,102+j*43,"--",3,C_VALUE);
        }
        return encodeCompressedRgb24Png(cv,H,out,cap);
    } else if (tab==5) {
        const char* keys[]={"DDE V","IBS V","CURRENT A","ALT A","SOC %","BAT TEMP C","AMBIENT C","TRIP MIN V"};
        memcpy(name,keys,sizeof name);
        if (v.connected && (v.mask&64)) snprintf(val[0],24,"%.2f",v.batt_v);
        if (m.ibsVOk) snprintf(val[1],24,"%.2f",m.ibsV);
        if (m.altAOk) snprintf(val[3],24,"%.0f",m.altA);
        if (v.batt_soc>0 && v.batt_soc<=100) snprintf(val[4],24,"%.0f",v.batt_soc);
        if (m.battTempOk) snprintf(val[5],24,"%.0f",m.battTemp);
        if (m.ambientOk) snprintf(val[6],24,"%.1f",m.ambient);
        if (m.minOk) snprintf(val[7],24,"%.2f",m.minV);
    } else {
        const char* keys[]={"SOOT G","ASH G","IDLE HPA","LOAD HPA","SINCE KM","AVG KM","STATE","NEXT EST KM"};
        memcpy(name,keys,sizeof name);
        if (m.idleOk) snprintf(val[2],24,"%.1f",m.idleP);
        if (m.loadOk) snprintf(val[3],24,"%.1f",m.loadP);
        if (d.connected) {
            snprintf(val[0],24,"%.1f",d.soot_g);
            snprintf(val[1],24,"%.1f",d.ash_g);
            snprintf(val[4],24,"%u",d.since_km);
            snprintf(val[5],24,"%u",d.avg_km);
            strcpy(val[6],d.regen_active ? "ACTIVE" : d.regen_blocked ? "BLOCK" : "IDLE");
            if (d.avg_km>d.since_km) snprintf(val[7],24,"%u",d.avg_km-d.since_km);
        }
    }
    for (int j=0;j<8;++j)
        cv.drawCell(8+330*(j%2),49+72*(j/2),322,66,0,name[j],val[j],"",false,0,C_AMBER);
    return encodeCompressedRgb24Png(cv,H,out,cap);
}

enum { PREV_H = 300 };

// Compact 668x300 preview for the OEM-style toolbarHmiState right pane (below button 509).
static inline size_t renderMonitorPreview(int tab,const MonitorData& m,const char* dtcLine,
                                          uint8_t* out,size_t cap) {
    const Telemetry& t=m.drive;
    const DpfTelemetry& d=m.dpf;
    static Canvas cv;
    cv.clear(C_BG);
    char v[32];

    if (tab==0) {
        if (!t.connected) {
            const bool paused = access("/fs/ram3/f11-commute.lock/owner", F_OK) == 0;
            cv.drawTextCenter(W/2, 40, paused ? "DIAG PAUSED" : "RECONNECTING", 4, C_AMBER);
            cv.drawTextCenter(W/2, 98, "RPM --   BOOST --   TORQUE --   ACCEL --", 2, C_LABEL);
            cv.drawTextCenter(W/2, 148, "COOLANT       ENGINE OIL", 3, C_LABEL);
            char coolant[16] = "--", oil[16] = "--";
            if (t.coolant_c != 0) snprintf(coolant, sizeof(coolant), "%.0f*C", t.coolant_c);
            if (t.engine_oil_c != 0) snprintf(oil, sizeof(oil), "%.0f*C", t.engine_oil_c);
            cv.drawTextCenter(184, 190, coolant, 4, C_VALUE);
            cv.drawTextCenter(455, 190, oil, 4, C_VALUE);
            cv.drawTextCenter(W/2, 258, "CLICK OR RIGHT JOG FOR FULLSCREEN", 2, C_UNIT);
            return encodeCompressedRgb24Png(cv,PREV_H,out,cap);
        }
        const float trqDisp = ((t.rpm < 100.0f && (t.mask & 1)) || t.eng_trq_nm < 0.0f) ? 0.0f : t.eng_trq_nm;
        const int cy = 66, r = 58;
        snprintf(v, sizeof(v), "%.0f", t.rpm);
        if (t.most && !(t.mask&1)) strcpy(v,"--");
        cv.drawArcGauge(85, cy, r, t.rpm / 5000.0f, "RPM", v, "", t.rpm >= 4300.0f ? C_RED : C_AMBER, true);
        snprintf(v, sizeof(v), "%.2f", t.boost_bar);
        if (t.most && (t.mask&6)!=6) strcpy(v,"--");
        cv.drawArcGauge(251, cy, r, (t.boost_bar + 0.1f) / 2.3f, "BOOST", v, "", t.boost_bar >= 1.9f ? C_RED : C_AMBER, true);
        snprintf(v, sizeof(v), "%.0f", trqDisp);
        if (t.most && !(t.mask&256)) strcpy(v,"--");
        cv.drawArcGauge(417, cy, r, trqDisp / 500.0f, "TRQ", v, "", C_AMBER, false);
        snprintf(v, sizeof(v), "%.0f", t.accel_pct);
        if (t.most && !(t.mask&16)) strcpy(v,"--");
        cv.drawArcGauge(583, cy, r, t.accel_pct / 100.0f, "ACCEL", v, "", C_WHITE_BAR, false);

        const int padX = 8, gapX = 10, gapY = 4, topY = 132, ch = 52;
        const int cw = (W - padX * 2 - gapX) / 2;
        const int col0 = padX, col1 = padX + cw + gapX;

        snprintf(v, sizeof(v), "%.0f", t.coolant_c);
        if (t.most && !(t.mask&32) && !t.coolant_c) strcpy(v,"--");
        cv.drawCell(col0, topY, cw, ch, 2, "COOLANT", v, "*C", true, (t.coolant_c - 20.0f) / 100.0f,
                    t.coolant_c < 70.0f ? C_BLUE : (t.coolant_c > 102.0f ? C_RED : C_AMBER));
        snprintf(v, sizeof(v), "%.0f", t.engine_oil_c);
        if (t.most && !(t.mask&256) && !t.engine_oil_c) strcpy(v,"--");
        cv.drawCell(col1, topY, cw, ch, 2, "ENGINE OIL", v, "*C", true, (t.engine_oil_c - 20.0f) / 110.0f,
                    t.engine_oil_c < 65.0f ? C_BLUE : (t.engine_oil_c > 118.0f ? C_RED : C_AMBER));
        snprintf(v, sizeof(v), "%.0f", t.trans_oil_c);
        if (t.most && !(t.mask&128)) strcpy(v,"--");
        cv.drawCell(col0, topY + (ch + gapY), cw, ch, 3, "TRANS OIL", v, "*C", true, (t.trans_oil_c - 20.0f) / 100.0f,
                    t.trans_oil_c < 50.0f ? C_BLUE : (t.trans_oil_c > 105.0f ? C_RED : C_AMBER));
        snprintf(v, sizeof(v), "%.0f", t.egt_c);
        if (t.most && !(t.mask&256)) strcpy(v,"--");
        cv.drawCell(col1, topY + (ch + gapY), cw, ch, 5, "DPF", v, "*C", true, t.egt_c / 700.0f,
                    t.egt_c > 550.0f ? C_RED : C_AMBER);
        snprintf(v, sizeof(v), "%.0f/%.0f", t.intake_c, t.post_ic_c);
        if (t.most && (t.mask&264)!=264) strcpy(v,"--");
        cv.drawCell(col0, topY + 2 * (ch + gapY), cw, ch, 5, "IN / IC", v, "*C", false, 0.0f, C_AMBER);
        if (t.most && !(t.mask & 64)) strcpy(v,"--");
        else if (t.batt_soc > 0.5f) snprintf(v, sizeof(v), "%.1fV/%.0f%%", t.batt_v, t.batt_soc);
        else snprintf(v, sizeof(v), "%.1fV", t.batt_v);
        cv.drawCell(col1, topY + 2 * (ch + gapY), cw, ch, 4, "BATTERY", v, "", false, 0.0f,
                    t.batt_v >= 12.2f ? C_GREEN : C_RED);
        return encodeCompressedRgb24Png(cv,PREV_H,out,cap);
    }

    if (tab==1) {
        bool inParkOrNeutral = false;
        FILE* gf = fopen("/fs/ram3/nbt-aa-gear", "r");
        if (gf) {
            char gb[32];
            size_t gn = fread(gb, 1, sizeof(gb) - 1, gf);
            fclose(gf);
            gb[gn] = '\0';
            const char* p = gb;
            while (*p && (*p < '0' || *p > '9')) ++p;
            if (*p) {
                int gearCode = atoi(p);
                if (gearCode == 1 || gearCode == 3 || gearCode == 15) inParkOrNeutral = true;
            }
        }
        float clutchNm = (t.xdrv_ok && t.xdrv_front_nm > 0.0f) ? t.xdrv_front_nm : 0.0f;
        float engNm    = (t.rpm >= 100.0f && t.eng_trq_nm > 0.0f) ? t.eng_trq_nm : 0.0f;
        float driveNm  = inParkOrNeutral ? 0.0f : engNm;
        float lockFrac = inParkOrNeutral ? 0.0f : (clutchNm / 1000.0f);
        if (lockFrac < 0.0f) lockFrac = 0.0f;
        if (lockFrac > 1.0f) lockFrac = 1.0f;
        float fRatio = lockFrac * 0.5f;
        float frontNm = driveNm * fRatio, rearNm = driveNm - frontNm;
        float fFrac = frontNm / 225.0f; if (fFrac > 1.0f) fFrac = 1.0f;
        float rFrac = rearNm / 225.0f; if (rFrac > 1.0f) rFrac = 1.0f;
        int fPct = 0, rPct = inParkOrNeutral ? 0 : 100;
        if (!inParkOrNeutral && (driveNm > 1.0f || clutchNm > 1.0f)) {
            fPct = (int)(fRatio * 100.0f + 0.5f);
            if (fPct < 0) fPct = 0; if (fPct > 50) fPct = 50;
            rPct = 100 - fPct;
        }
        const int lx = 8, ly = 4, lw = 334, lh = 292;
        cv.fillRect(lx, ly, lw, lh, C_TRACK);
        cv.drawRect(lx, ly, lw, lh, C_BORDER);
        const int cx = lx + lw / 2, cy = ly + lh / 2, fy = cy - 66, ry = cy + 66;
        cv.drawRect(cx - 102, cy - 108, 204, 216, C_BORDER);
        const bool frontOn = frontNm > 15.0f, rearOn = rearNm > 15.0f;
        uint8_t frontCol = frontOn ? C_BLUE : C_BLUE_DIM;
        uint8_t rearCol  = rearOn  ? C_AMBER : C_AMBER_DIM;
        cv.fillRect(cx - 6, cy - 22, 12, (ry - (cy - 22)), rearCol);
        cv.fillRect(cx - 4, fy, 8, (cy - 18) - fy, frontCol);
        cv.fillRect(cx - 84, fy - 6, 168, 12, frontCol);
        cv.fillRect(cx - 84, ry - 6, 168, 12, rearCol);
        cv.fillRect(cx - 24, fy - 22, 48, 36, C_CARD_TOP);
        cv.drawRect(cx - 24, fy - 22, 48, 36, C_UNIT);
        cv.drawTextCenter(cx, fy - 10, "ENG", 2, C_LABEL);
        cv.fillRect(cx - 24, cy - 20, 48, 40, C_CARD_TOP);
        cv.drawRect(cx - 24, cy - 20, 48, 40, frontOn ? C_BLUE : (rearOn ? C_AMBER : C_BORDER));
        cv.drawTextCenter(cx, cy - 7, "VTG", 2, C_VALUE);
        const int wx[4] = { cx - 88, cx + 88, cx - 88, cx + 88 };
        const int wy[4] = { fy, fy, ry, ry };
        for (int i = 0; i < 4; ++i) {
            bool isFront = (i < 2);
            float wf = isFront ? fFrac : rFrac;
            uint8_t wc = isFront ? frontCol : rearCol;
            int x0 = wx[i] - 20, y0 = wy[i] - 32;
            cv.fillRect(x0, y0, 40, 64, C_CARD);
            cv.drawRect(x0, y0, 40, 64, wc);
            cv.drawRect(x0 + 1, y0 + 1, 38, 62, wc);
            int fh = (int)(54.0f * wf + 0.5f); if (fh > 54) fh = 54;
            if (fh > 0) cv.fillRect(x0 + 5, y0 + 59 - fh, 30, fh, wc);
        }
        cv.drawTextCenter(cx, ly + 8, "FRONT", 2, frontOn ? C_BLUE : C_LABEL);
        cv.drawTextCenter(cx, ly + lh - 22, "REAR", 2, rearOn ? C_AMBER_HI : C_LABEL);

        const int rx = 352, rw = W - rx - 8;
        snprintf(v, sizeof(v), "%.0f", engNm);
        cv.drawArcGauge(rx + rw / 2, 62, 54, engNm / 500.0f, t.connected ? "TORQUE" : "WAIT", v, "", C_AMBER, false);
        snprintf(v, sizeof(v), "%.0f", frontNm);
        cv.drawCell(rx, 124, rw, 52, 0, "FRONT", v, "Nm", true, fFrac, C_BLUE);
        snprintf(v, sizeof(v), "%.0f", rearNm);
        cv.drawCell(rx, 180, rw, 52, 0, "REAR", v, "Nm", true, rFrac, C_AMBER);
        cv.fillRect(rx, 236, rw, 58, C_CARD);
        cv.drawRect(rx, 236, rw, 58, C_BORDER);
        snprintf(v, sizeof(v), "F %d%% : R %d%%", fPct, rPct);
        cv.drawTextCenter(rx + rw / 2, 244, v, 2, C_VALUE);
        const int bx = rx + 10, bw = rw - 20, barY = 266, barH = 20;
        cv.fillRect(bx, barY, bw, barH, C_TRACK);
        int fw = (bw * fPct) / 100;
        if (fw > 0) cv.fillRect(bx, barY, fw, barH, C_BLUE);
        if (bw - fw > 0) cv.fillRect(bx + fw, barY, bw - fw, barH, C_AMBER);
        cv.drawRect(bx, barY, bw, barH, C_TRACK_BDR);
        return encodeCompressedRgb24Png(cv,PREV_H,out,cap);
    }

    if (tab==2) {
        cv.fillRect(8, 4, W - 16, 32, C_CARD);
        cv.drawRect(8, 4, W - 16, 32, C_BORDER);
        cv.drawText(18, 12, "DPF MONITOR", 2, C_AMBER);
        cv.drawTextRight(W - 18, 14, "CLICK / RIGHT -> REGEN & STATS", 1, C_UNIT);
        const int barX = 8, barW = W - 16, barH = 22, barY = 274;
        const char* smsg = d.status_msg[0] ? d.status_msg : (d.connected ? "2E 5FB4 READY" : "DIAGD / MOST2 WAIT");
        uint8_t scol = C_AMBER;
        if (strncmp(smsg, "OK", 2) == 0) scol = C_GREEN;
        else if (strncmp(smsg, "REJECTED", 8) == 0 || strncmp(smsg, "Comm error", 10) == 0) scol = C_RED;
        if (!d.connected) {
            cv.drawTextCenter(W/2, 132, "DPF WAIT", 4, C_AMBER);
        } else {
            const int padX = 8, topY = 42, gapX = 12, gapY = 3, ch = 55;
            const int cw = (W - padX * 2 - gapX) / 2;
            const int col0 = padX, col1 = padX + cw + gapX;
            snprintf(v, sizeof(v), "%.1f", d.soot_g);
            cv.draw6waCell(col0, topY, cw, ch, 5, "SOOT", v, "g", true, d.soot_g / 60.0f,
                           d.soot_g >= 50.0f ? C_RED : (d.soot_g >= 35.0f ? C_AMBER : C_GREEN));
            snprintf(v, sizeof(v), "%.1f", d.ash_g);
            cv.draw6waCell(col1, topY, cw, ch, 5, "OIL ASH", v, "g", true, d.ash_g / 80.0f,
                           d.ash_g >= 60.0f ? C_RED : C_AMBER);
            snprintf(v, sizeof(v), "%.0f", d.coolant_c);
            cv.draw6waCell(col0, topY + (ch + gapY), cw, ch, 2, "COOLANT", v, "*C", true, (d.coolant_c - 20.0f) / 100.0f,
                           d.coolant_c < 75.0f ? C_BLUE : (d.coolant_c > 102.0f ? C_RED : C_AMBER));
            snprintf(v, sizeof(v), "%.0f", d.egt_c);
            cv.draw6waCell(col1, topY + (ch + gapY), cw, ch, 5, "DPF EGT", v, "*C", true, d.egt_c / 700.0f,
                           d.egt_c >= 550.0f ? C_RED : C_AMBER);
            snprintf(v, sizeof(v), "%u", d.avg_km);
            cv.draw6waCell(col0, topY + 2 * (ch + gapY), cw, ch, 0, "AVG RGN", v, "km", false, 0.0f, C_WHITE_BAR);
            const float diffp_hpa = d.diffp_bar * 1000.0f;
            snprintf(v, sizeof(v), "%.0f", diffp_hpa);
            cv.draw6waCell(col1, topY + 2 * (ch + gapY), cw, ch, 1, "DIFF P", v, "hPa", true,
                           diffp_hpa > 0.0f ? (diffp_hpa / 300.0f) : 0.0f, diffp_hpa >= 250.0f ? C_RED : C_AMBER);
            const char* rstate = d.regen_active ? "ACTIVE" : (d.regen_blocked ? "BLOCKED" : (d.regen_req ? "REQUEST" : "NORMAL"));
            uint8_t rcol = d.regen_active ? C_AMBER : (d.regen_blocked ? C_RED : (d.regen_req ? C_AMBER_HI : C_GREEN));
            cv.draw6waCell(col0, topY + 3 * (ch + gapY), cw, ch, 3, "REGEN", rstate, "", false, 0.0f, rcol);
            unsigned hrs = d.time_s / 3600U, mins = (d.time_s % 3600U) / 60U;
            snprintf(v, sizeof(v), "%uKM %02u:%02u", d.since_km, hrs, mins);
            cv.draw6waCell(col1, topY + 3 * (ch + gapY), cw, ch, 0, "LAST", v, "", false, 0.0f, C_WHITE_BAR);
        }
        cv.fillRect(barX, barY, barW, barH, C_CARD);
        cv.drawRect(barX, barY, barW, barH, scol);
        int sScale = (strlen(smsg) <= 52) ? 2 : 1;
        cv.drawTextCenter(W/2, barY + (barH - 7 * sScale) / 2, smsg, sScale, scol);
        return encodeCompressedRgb24Png(cv,PREV_H,out,cap);
    }

    if (tab==3 || tab==5) {
        const char* title = tab==3 ? "INJECTION / TURBO" : "BATTERY / IBS";
        cv.drawText(16, 8, title, 2, C_AMBER);
        cv.drawTextRight(W - 16, 11, "CLICK / RIGHT -> FULLSCREEN", 1, C_UNIT);
        char val[8][24];
        const char* name[8];
        for (int j=0;j<8;++j) strcpy(val[j],"--");
        if (tab==3) {
            const char* keys[]={"CYL 1 MG","CYL 2 MG","CYL 3 MG","CYL 4 MG","RAIL BAR","MAF KG/H","BOOST BAR","EGR CMD %"};
            memcpy(name,keys,sizeof name);
            if (m.railOk && m.railTgtOk) snprintf(val[4],24,"%.0f/%.0f",m.rail,m.railTgt);
            else if (m.railOk) snprintf(val[4],24,"%.1f",m.rail);
            if (m.mafOk) snprintf(val[5],24,"%.1f",m.maf);
            if (t.connected && (t.mask&6)==6) snprintf(val[6],24,"%.2f",t.boost_bar);
            if (m.egrOk) snprintf(val[7],24,"%.1f",m.egr);
        } else {
            const char* keys[]={"DDE V","IBS V","CURRENT A","ALT A","SOC %","BAT TEMP C","AMBIENT C","TRIP MIN V"};
            memcpy(name,keys,sizeof name);
            if (t.connected && (t.mask&64)) snprintf(val[0],24,"%.2f",t.batt_v);
            if (m.ibsVOk) snprintf(val[1],24,"%.2f",m.ibsV);
            if (m.altAOk) snprintf(val[3],24,"%.0f",m.altA);
            if (t.batt_soc>0 && t.batt_soc<=100) snprintf(val[4],24,"%.0f",t.batt_soc);
            if (m.battTempOk) snprintf(val[5],24,"%.0f",m.battTemp);
            if (m.ambientOk) snprintf(val[6],24,"%.1f",m.ambient);
            if (m.minOk) snprintf(val[7],24,"%.2f",m.minV);
        }
        for (int j=0;j<8;++j)
            cv.drawCell(8+330*(j%2),32+67*(j/2),322,63,0,name[j],val[j],"",false,0,C_AMBER);
        return encodeCompressedRgb24Png(cv,PREV_H,out,cap);
    }

    if (tab==4) {
        cv.drawText(16, 8, "8HP / TRANSMISSION", 2, C_AMBER);
        char atf[24] = "--";
        if (t.connected && (t.mask&128)) snprintf(atf,24,"%.0f C",t.trans_oil_c);
        cv.drawTextRight(W - 16, 8, atf, 2, C_VALUE);
        cv.drawText(30, 44, "CLUTCH", 2, C_LABEL);
        cv.drawText(210, 44, "FILL MBAR", 2, C_LABEL);
        cv.drawText(430, 44, "FAST MS", 2, C_LABEL);
        for (int j=0;j<5;++j) {
            char label[2] = {(char)('A'+j),0};
            cv.drawText(56, 76+j*44, label, 3, C_AMBER);
            cv.drawText(244, 76+j*44, "--", 3, C_VALUE);
            cv.drawText(457, 76+j*44, "--", 3, C_VALUE);
        }
        return encodeCompressedRgb24Png(cv,PREV_H,out,cap);
    }

    // tab == 6: Fault Codes summary card
    cv.fillRect(16, 16, W - 32, PREV_H - 32, C_CARD);
    cv.fillRect(17, 17, W - 34, 2, C_CARD_TOP);
    cv.drawRect(16, 16, W - 32, PREV_H - 32, C_BORDER);
    cv.drawTextCenter(W/2, 34, "FAULT CODES (9 ECUS)", 3, C_AMBER);
    cv.fillRect(36, 68, W - 72, 1, C_BORDER);
    const char* head = (dtcLine && dtcLine[0]) ? dtcLine : "PRESS CLICK OR RIGHT JOG TO SCAN";
    int hScale = (strlen(head) <= 32) ? 2 : 1;
    cv.drawTextCenter(W/2, 118, head, hScale, C_VALUE);
    cv.drawTextCenter(W/2, 180, "CLICK / RIGHT JOG -> SCAN & CLEAR", 2, C_BLUE);
    cv.drawTextCenter(W/2, 232, "DDE / EGS / VTG / DSC / ICM / FEM / KOMBI / IHKA / NBT", 1, C_UNIT);
    return encodeCompressedRgb24Png(cv,PREV_H,out,cap);
}

} // namespace f11viz

#endif // F11_CLUSTER_PNG_HPP
