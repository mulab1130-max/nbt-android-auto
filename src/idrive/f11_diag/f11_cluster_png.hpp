#ifndef F11_CLUSTER_PNG_HPP
#define F11_CLUSTER_PNG_HPP

// BMW F11 525d xDrive Vehicle Display — 2x5 horizontal bar grid matching the reference iDrive cluster.
// Renders 760x340 24-bit RGB PNG compressed with pure-C++ RFC1951 fixed-Huffman DEFLATE (~25-45 KB).
// Zero external dependencies (no libpng/zlib), C++98 / -fno-exceptions / -fno-rtti clean.

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace f11viz {

enum {
    W = 760,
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
    C_BLUE      = 13, // #38BDF8 cold temp
    C_GREEN     = 14, // #22C55E live / TJA / healthy batt
    C_ICON      = 15, // #D8E0EA crisp icon white
    C_NUM_COLORS = 16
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
    {216, 224, 234 }  // C_ICON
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

static inline size_t renderClusterPng(const Telemetry& t, uint8_t* outPng, size_t outMax) {
    static Canvas cv;
    cv.clear(C_BG);

    // 2 columns x 5 rows matching the reference BMW Vehicle Display layout
    const int padX = 8, padY = 6, gapX = 10, gapY = 6;
    const int cw = (W - padX * 2 - gapX) / 2;   // 367 px each
    const int ch = (H - padY * 2 - gapY * 4) / 5; // 60 px each
    const int col0 = padX;
    const int col1 = padX + cw + gapX;

    char v[32];

    // Row 0: ENGINE RPM | ACCEL %
    snprintf(v, sizeof(v), "%.0f", t.rpm);
    cv.drawCell(col0, padY + 0 * (ch + gapY), cw, ch, 0,
                "ENGINE RPM", v, "rpm", true, t.rpm / 5000.0f,
                t.rpm >= 4400.0f ? C_RED : C_AMBER);

    snprintf(v, sizeof(v), "%.0f", t.accel_pct);
    cv.drawCell(col1, padY + 0 * (ch + gapY), cw, ch, 0,
                "ACCEL", v, "%", true, t.accel_pct / 100.0f, C_WHITE_BAR);

    // Row 1: BOOST | COOLANT
    snprintf(v, sizeof(v), "%.2f", t.boost_bar);
    cv.drawCell(col0, padY + 1 * (ch + gapY), cw, ch, 1,
                "BOOST", v, "bar", true, (t.boost_bar + 0.2f) / 2.4f,
                t.boost_bar >= 1.9f ? C_RED : C_AMBER);

    snprintf(v, sizeof(v), "%.0f", t.coolant_c);
    cv.drawCell(col1, padY + 1 * (ch + gapY), cw, ch, 2,
                "COOLANT", v, "*C", true, (t.coolant_c - 20.0f) / 100.0f,
                t.coolant_c < 70.0f ? C_BLUE : (t.coolant_c > 102.0f ? C_RED : C_AMBER));

    // Row 2: TRANS OIL | ENGINE OIL
    snprintf(v, sizeof(v), "%.0f", t.trans_oil_c);
    cv.drawCell(col0, padY + 2 * (ch + gapY), cw, ch, 3,
                "TRANS OIL", v, "*C", true, (t.trans_oil_c - 20.0f) / 100.0f,
                t.trans_oil_c < 50.0f ? C_BLUE : (t.trans_oil_c > 105.0f ? C_RED : C_AMBER));

    snprintf(v, sizeof(v), "%.0f", t.engine_oil_c);
    cv.drawCell(col1, padY + 2 * (ch + gapY), cw, ch, 2,
                "ENGINE OIL", v, "*C", true, (t.engine_oil_c - 20.0f) / 110.0f,
                t.engine_oil_c < 65.0f ? C_BLUE : (t.engine_oil_c > 118.0f ? C_RED : C_AMBER));

    // Row 3: INTAKE / POST-IC | EXHAUST (PRE-DPF)
    snprintf(v, sizeof(v), "%.0f/%.0f", t.intake_c, t.post_ic_c);
    cv.drawCell(col0, padY + 3 * (ch + gapY), cw, ch, 5,
                "IN / IC", v, "*C", false, 0.0f, C_AMBER);

    snprintf(v, sizeof(v), "%.0f", t.egt_c);
    cv.drawCell(col1, padY + 3 * (ch + gapY), cw, ch, 5,
                "EGT (DPF)", v, "*C", true, t.egt_c / 700.0f,
                t.egt_c > 550.0f ? C_RED : C_AMBER);

    // Row 4: XDRIVE / ENGINE TORQUE | BATTERY V / SOC
    if (!t.connected) {
        cv.drawCell(col0, padY + 4 * (ch + gapY), cw, ch, 3,
                    "XDRV / TRQ", "WAIT", "", false, 0.0f, C_AMBER);
    } else if (t.xdrv_ok) {
        snprintf(v, sizeof(v), "%.0f/%.0f", t.xdrv_front_nm, t.eng_trq_nm);
        cv.drawCell(col0, padY + 4 * (ch + gapY), cw, ch, 3,
                    "XDRV / TRQ", v, "Nm", true,
                    t.xdrv_front_nm > 0.0f ? (t.xdrv_front_nm / 450.0f) : 0.0f,
                    t.xdrv_front_nm > 10.0f ? C_BLUE : C_AMBER);
    } else {
        snprintf(v, sizeof(v), "%.0f", t.eng_trq_nm);
        cv.drawCell(col0, padY + 4 * (ch + gapY), cw, ch, 3,
                    "ENG TRQ", v, "Nm", true,
                    t.eng_trq_nm > 0.0f ? (t.eng_trq_nm / 450.0f) : 0.0f, C_AMBER);
    }

    if (t.batt_soc > 0.5f) {
        snprintf(v, sizeof(v), "%.1fV/%.0f%%", t.batt_v, t.batt_soc);
    } else {
        snprintf(v, sizeof(v), "%.1fV", t.batt_v);
    }
    cv.drawCell(col1, padY + 4 * (ch + gapY), cw, ch, 4,
                "BATTERY", v, "", false, 0.0f,
                t.batt_v >= 12.2f ? C_GREEN : C_RED);

    return encodeCompressedRgb24Png(cv, H, outPng, outMax);
}

enum { DPF_H = 290 };

static inline size_t renderDpfPng(const DpfTelemetry& d, uint8_t* outPng, size_t outMax) {
    static Canvas cv;
    cv.clear(C_BG);

    // Top status strip (26 px): LIVE LED + Active/Req/Blocked badges + regen status text
    cv.fillRect(0, 0, W, 24, C_CARD);
    cv.fillRect(0, 24, W, 2, C_AMBER);
    cv.drawText(10, 8, d.connected ? "LIVE" : "WAIT", 1, d.connected ? C_GREEN : C_AMBER);

    // Status pills: ACTIVE / REQ / BLOCKED
    cv.fillRect(54, 4, 66, 16, d.regen_active ? C_AMBER : C_TRACK);
    cv.drawRect(54, 4, 66, 16, d.regen_active ? C_AMBER_HI : C_BORDER);
    cv.drawText(62, 8, "ACTIVE", 1, d.regen_active ? C_BG : C_UNIT);

    cv.fillRect(126, 4, 48, 16, d.regen_req ? C_AMBER : C_TRACK);
    cv.drawRect(126, 4, 48, 16, d.regen_req ? C_AMBER_HI : C_BORDER);
    cv.drawText(136, 8, "REQ", 1, d.regen_req ? C_BG : C_UNIT);

    cv.fillRect(180, 4, 72, 16, d.regen_blocked ? C_RED : C_TRACK);
    cv.drawRect(180, 4, 72, 16, d.regen_blocked ? C_RED : C_BORDER);
    cv.drawText(188, 8, "BLOCKED", 1, d.regen_blocked ? C_VALUE : C_UNIT);

    if (d.status_msg[0]) {
        cv.drawText(264, 8, d.status_msg, 1, C_AMBER_HI);
    } else {
        cv.drawText(264, 8, "REQ: CLT >= 75C / SOOT <= 60G", 1, C_UNIT);
    }

    // 2 columns x 4 rows matching Vehicle Display card style
    const int padX = 8, topY = 32, gapX = 10, gapY = 6;
    const int cw = (W - padX * 2 - gapX) / 2;       // 367 px
    const int ch = (DPF_H - topY - 6 - gapY * 3) / 4; // 58 px
    const int col0 = padX;
    const int col1 = padX + cw + gapX;

    char v[32];

    // Row 0: SOOT MASS (0..60 g) | OIL ASH (0..80 g)
    snprintf(v, sizeof(v), "%.1f", d.soot_g);
    cv.drawCell(col0, topY + 0 * (ch + gapY), cw, ch, 5,
                "SOOT MASS", v, "g", true, d.soot_g / 60.0f,
                d.soot_g >= 50.0f ? C_RED : (d.soot_g >= 35.0f ? C_AMBER : C_GREEN));

    snprintf(v, sizeof(v), "%.1f", d.ash_g);
    cv.drawCell(col1, topY + 0 * (ch + gapY), cw, ch, 5,
                "OIL ASH", v, "g", true, d.ash_g / 80.0f,
                d.ash_g >= 60.0f ? C_RED : C_AMBER);

    // Row 1: COOLANT (20..120 C) | PRE-DPF EGT (0..700 C)
    snprintf(v, sizeof(v), "%.0f", d.coolant_c);
    cv.drawCell(col0, topY + 1 * (ch + gapY), cw, ch, 2,
                "COOLANT", v, "*C", true, (d.coolant_c - 20.0f) / 100.0f,
                d.coolant_c < 75.0f ? C_BLUE : (d.coolant_c > 102.0f ? C_RED : C_GREEN));

    snprintf(v, sizeof(v), "%.0f", d.egt_c);
    cv.drawCell(col1, topY + 1 * (ch + gapY), cw, ch, 5,
                "PRE-DPF EGT", v, "*C", true, d.egt_c / 700.0f,
                d.egt_c >= 550.0f ? C_RED : C_AMBER);

    // Row 2: AVG REGEN INTERVAL | DIFF PRESSURE (hPa)
    snprintf(v, sizeof(v), "%u", d.avg_km);
    cv.drawCell(col0, topY + 2 * (ch + gapY), cw, ch, 0,
                "AVG REGEN", v, "km", false, 0.0f, C_WHITE_BAR);

    const float diffp_hpa = d.diffp_bar * 1000.0f;
    snprintf(v, sizeof(v), "%.0f", diffp_hpa);
    cv.drawCell(col1, topY + 2 * (ch + gapY), cw, ch, 1,
                "DIFF PRESS", v, "hPa", true,
                diffp_hpa > 0.0f ? (diffp_hpa / 300.0f) : 0.0f,
                diffp_hpa >= 250.0f ? C_RED : C_AMBER);

    // Row 3: REGEN STATE | LAST REGEN (KM / TIME)
    const char* rstate = d.regen_active ? "ACTIVE"
                       : (d.regen_blocked ? "BLOCKED"
                       : (d.regen_req ? "REQUEST" : "NORMAL"));
    uint8_t rcol = d.regen_active ? C_AMBER
                 : (d.regen_blocked ? C_RED
                 : (d.regen_req ? C_AMBER_HI : C_GREEN));
    cv.drawCell(col0, topY + 3 * (ch + gapY), cw, ch, 3,
                "REGEN ST", rstate, "", false, 0.0f, rcol);

    unsigned hrs = d.time_s / 3600U;
    unsigned mins = (d.time_s % 3600U) / 60U;
    snprintf(v, sizeof(v), "%uKM %02u:%02u", d.since_km, hrs, mins);
    cv.drawCell(col1, topY + 3 * (ch + gapY), cw, ch, 0,
                "LAST RGN", v, "", false, 0.0f, C_WHITE_BAR);

    return encodeCompressedRgb24Png(cv, DPF_H, outPng, outMax);
}

} // namespace f11viz

#endif // F11_CLUSTER_PNG_HPP
