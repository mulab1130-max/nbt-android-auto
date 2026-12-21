// f11_hud_idle.hpp - F11 6WA+HUD idle date/time + hybrid compass (ring arrow + thick scrolling tape)
// and navigation top-line remaining distance / ETA glance formatting.
// Strict C++98 (-fno-exceptions -fno-rtti) for QNX 6.5.0 GCC 4.4.2 and host unit tests.
#ifndef F11_HUD_IDLE_HPP
#define F11_HUD_IDLE_HPP

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <string>
#include <vector>

namespace f11hud {

struct Pt {
    int x, y;
    Pt() : x(0), y(0) {}
    Pt(int x_, int y_) : x(x_), y(y_) {}
};

// Every shape emitted here is a convex filled polygon (MOST 21D type 3),
// safe for the F11 6WA+HUD mirror (thin type-2 outlines vanish).
struct Poly {
    std::vector<Pt> p;
};

enum NavTopMode {
    kTopRoad = 0,
    kTopRemainDist = 1,
    kTopEta = 2
};

// Verified F11 6WA+HUD draw box (same bounds as carrow::style6wa()).
const int kBoxX0 = 48;
const int kBoxY0 = 37;
const int kBoxX1 = 124;
const int kBoxY1 = 107;

inline int clampInt(int v, int lo, int hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

inline int roundInt(double v) {
    return (int)floor(v + 0.5);
}

inline double normDeg(double deg) {
    double d = fmod(deg, 360.0);
    if (d < 0.0) d += 360.0;
    return d;
}

inline double signedAngleDiffDeg(double target, double current) {
    double d = fmod(target - current + 540.0, 360.0) - 180.0;
    if (d < -180.0) d += 360.0;
    return d;
}

inline double angleDiffDeg(double a, double b) {
    const double d = signedAngleDiffDeg(a, b);
    return d < 0.0 ? -d : d;
}

inline const char* cardinal8(double deg) {
    static const char* const kNames[8] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
    const int idx = ((int)floor((normDeg(deg) + 22.5) / 45.0)) % 8;
    return kNames[idx];
}

// 4-char max Latin-1 text for 6WA HUD unit slot (0x0D). 0xB0 is Latin-1 degree sign.
inline std::string formatAngle(double deg, bool withDegreeSign = true) {
    const int rounded = ((int)floor(normDeg(deg) + 0.5)) % 360;
    char buf[16];
    if (withDegreeSign) snprintf(buf, sizeof(buf), "%03d\xB0", rounded);
    else snprintf(buf, sizeof(buf), "%03d", rounded);
    return std::string(buf);
}

inline int carClockMin(int carMin, long long nowMs, long long carMinAt) {
    if (carMin < 0) return -1;
    long long deltaMin = (nowMs >= carMinAt) ? ((nowMs - carMinAt) / 60000LL) : 0LL;
    long long m = ((long long)carMin + deltaMin) % 1440LL;
    if (m < 0) m += 1440LL;
    return (int)m;
}

inline bool utcTm(time_t t, struct tm& out) {
#if defined(_WIN32)
    struct tm* p = gmtime(&t);
    if (!p) return false;
    out = *p;
    return true;
#else
    return gmtime_r(&t, &out) != 0;
#endif
}

inline bool localTm(time_t t, struct tm& out) {
#if defined(_WIN32)
    struct tm* p = localtime(&t);
    if (!p) return false;
    out = *p;
    return true;
#else
    return localtime_r(&t, &out) != 0;
#endif
}

// Format "MM/DD(요일) HH:MM" (15 display columns, fits 21-col 0x0C slot without paging).
// Derives local calendar date from MOST E0 515 dashboard clock offset vs UTC when available
// (automatically handles KST +9h, DST, etc. and midnight rollover). Falls back to localtime
// or UTC+9 (KST) if E0 515 has not arrived yet.
inline std::string formatDateTime(time_t nowSec, int carMin, long long nowMs, long long carMinAt) {
    static const char* const kWday[7] = {
        "\xEC\x9D\xBC", // 일
        "\xEC\x9B\x94", // 월
        "\xED\x99\x94", // 화
        "\xEC\x88\x98", // 수
        "\xEB\xAA\xA9", // 목
        "\xEA\xB8\x88", // 금
        "\xED\x86\xA0"  // 토
    };
    const int curMin = carClockMin(carMin, nowMs, carMinAt);
    const bool validEpoch = ((long long)nowSec > 1700000000LL);
    char buf[48];

    if (curMin >= 0 && validEpoch) {
        struct tm u;
        if (utcTm(nowSec, u)) {
            const int utcMin = u.tm_hour * 60 + u.tm_min;
            int diff = curMin - utcMin;
            while (diff > 720) diff -= 1440;
            while (diff < -720) diff += 1440;
            // Round to nearest 30 minutes so small car/NBT clock drift never jitters the date.
            const int offMin = ((diff >= 0 ? diff + 15 : diff - 15) / 30) * 30;
            const time_t carSec = nowSec + (time_t)offMin * 60;
            struct tm loc;
            if (utcTm(carSec, loc)) {
                const int w = (loc.tm_wday >= 0 && loc.tm_wday < 7) ? loc.tm_wday : 0;
                snprintf(buf, sizeof(buf), "%02d/%02d(%s) %02d:%02d",
                         loc.tm_mon + 1, loc.tm_mday, kWday[w], curMin / 60, curMin % 60);
                return std::string(buf);
            }
        }
    }
    if (curMin >= 0) {
        snprintf(buf, sizeof(buf), "%02d:%02d", curMin / 60, curMin % 60);
        return std::string(buf);
    }
    if (validEpoch) {
        struct tm u, loc;
        if (utcTm(nowSec, u) && localTm(nowSec, loc)) {
            // QNX NBT runs with UTC OS clock; fall back to KST (+9h) when local == UTC.
            if (loc.tm_hour == u.tm_hour && loc.tm_min == u.tm_min && loc.tm_mday == u.tm_mday) {
                const time_t kstSec = nowSec + (time_t)(9 * 3600);
                utcTm(kstSec, loc);
            }
            const int w = (loc.tm_wday >= 0 && loc.tm_wday < 7) ? loc.tm_wday : 0;
            snprintf(buf, sizeof(buf), "%02d/%02d(%s) %02d:%02d",
                     loc.tm_mon + 1, loc.tm_mday, kWday[w], loc.tm_hour, loc.tm_min);
            return std::string(buf);
        }
    }
    return std::string();
}

// "남은거리 12.4km" (15 cols), "남은거리 850m" (13 cols), "남은거리 124km" (14 cols).
inline std::string formatRemainingDist(long long destM) {
    if (destM < 0) return std::string();
    char buf[48];
    if (destM < 1000) {
        snprintf(buf, sizeof(buf), "\xEB\x82\xA8\xEC\x9D\x80\xEA\xB1\xB0\xEB\xA6\xAC %lldm", destM);
    } else if (destM < 100000) {
        snprintf(buf, sizeof(buf), "\xEB\x82\xA8\xEC\x9D\x80\xEA\xB1\xB0\xEB\xA6\xAC %.1fkm", (double)destM / 1000.0);
    } else {
        snprintf(buf, sizeof(buf), "\xEB\x82\xA8\xEC\x9D\x80\xEA\xB1\xB0\xEB\xA6\xAC %lldkm", (destM + 500) / 1000);
    }
    return std::string(buf);
}

// "도착 23:56 (31분)" (17 cols for <60 min), "도착 01:25 (2h15m)" (18 cols for >=60 min).
inline std::string formatEta(long long etaS, int carMin, long long nowMs, long long carMinAt) {
    if (etaS < 0) return std::string();
    const int curMin = carClockMin(carMin, nowMs, carMinAt);
    if (curMin < 0) return std::string();
    const long long mins = (etaS + 30) / 60;
    const int arrive = (int)(((long long)curMin + mins) % 1440LL);
    char buf[48];
    if (mins < 60) {
        snprintf(buf, sizeof(buf), "\xEB\x8F\x84\xEC\xB0\xA9 %02d:%02d (%lld\xEB\xB6\x84)",
                 arrive / 60, arrive % 60, mins);
    } else {
        const long long h = mins / 60;
        const long long m = mins % 60;
        if (m == 0) {
            snprintf(buf, sizeof(buf), "\xEB\x8F\x84\xEC\xB0\xA9 %02d:%02d (%lldh)",
                     arrive / 60, arrive % 60, h);
        } else {
            snprintf(buf, sizeof(buf), "\xEB\x8F\x84\xEC\xB0\xA9 %02d:%02d (%lldh%lldm)",
                     arrive / 60, arrive % 60, h, m);
        }
    }
    return std::string(buf);
}

// Top-line selector during active guidance:
//   - Near a turn (0..80 m) or no ETA info -> road name only.
//   - With road name + ETA info -> 20 s cycle: 14 s road, 3 s remaining distance, 3 s ETA.
//   - Without road name + ETA info -> 6 s cycle: 3 s remaining distance, 3 s ETA.
inline NavTopMode navTopMode(long long elapsedMs, bool hasRoad, bool hasEtaInfo, long long turnDistM) {
    if (!hasEtaInfo) return kTopRoad;
    if (turnDistM >= 0 && turnDistM <= 80) return kTopRoad;
    if (elapsedMs < 0) elapsedMs = 0;
    const long long sec = elapsedMs / 1000LL;
    if (!hasRoad) return (sec / 3) % 2 == 0 ? kTopRemainDist : kTopEta;
    const long long phase = sec % 20;
    if (phase < 14) return kTopRoad;
    if (phase < 17) return kTopRemainDist;
    return kTopEta;
}

inline Poly makeQuad(int x0, int y0, int x1, int y1) {
    x0 = clampInt(x0, kBoxX0, kBoxX1);
    x1 = clampInt(x1, kBoxX0, kBoxX1);
    y0 = clampInt(y0, kBoxY0, kBoxY1);
    y1 = clampInt(y1, kBoxY0, kBoxY1);
    Poly q;
    q.p.push_back(Pt(x0, y0));
    q.p.push_back(Pt(x1, y0));
    q.p.push_back(Pt(x1, y1));
    q.p.push_back(Pt(x0, y1));
    return q;
}

inline Poly makeTri(Pt a, Pt b, Pt c) {
    Poly t;
    a.x = clampInt(a.x, kBoxX0, kBoxX1); a.y = clampInt(a.y, kBoxY0, kBoxY1);
    b.x = clampInt(b.x, kBoxX0, kBoxX1); b.y = clampInt(b.y, kBoxY0, kBoxY1);
    c.x = clampInt(c.x, kBoxX0, kBoxX1); c.y = clampInt(c.y, kBoxY0, kBoxY1);
    t.p.push_back(a);
    t.p.push_back(b);
    t.p.push_back(c);
    return t;
}

// Vector letter strokes (convex filled quads/parallelograms) for N / E / S / W on the scrolling tape.
// Each letter is 6 px wide x 9 px tall, stroke 2 px so glyphs survive the F11 6WA+HUD mirror.
inline void appendCardinalLetter(std::vector<Poly>& out, char ch, int cx, int y0) {
    const int x0 = cx - 3;
    const int x1 = cx + 3;
    const int y1 = y0 + 9;
    if (x0 < kBoxX0 || x1 > kBoxX1) return;
    if (ch == 'N') {
        out.push_back(makeQuad(x0, y0, x0 + 2, y1));
        out.push_back(makeQuad(x1 - 2, y0, x1, y1));
        Poly d;
        d.p.push_back(Pt(x0, y0));
        d.p.push_back(Pt(x0 + 2, y0));
        d.p.push_back(Pt(x1, y1));
        d.p.push_back(Pt(x1 - 2, y1));
        out.push_back(d);
    } else if (ch == 'E') {
        out.push_back(makeQuad(x0, y0, x0 + 2, y1));
        out.push_back(makeQuad(x0, y0, x1, y0 + 2));
        out.push_back(makeQuad(x0, y0 + 4, x1 - 1, y0 + 6));
        out.push_back(makeQuad(x0, y1 - 2, x1, y1));
    } else if (ch == 'S') {
        out.push_back(makeQuad(x0, y0, x1, y0 + 2));
        out.push_back(makeQuad(x0, y0, x0 + 2, y0 + 5));
        out.push_back(makeQuad(x0, y0 + 4, x1, y0 + 6));
        out.push_back(makeQuad(x1 - 2, y0 + 4, x1, y1));
        out.push_back(makeQuad(x0, y1 - 2, x1, y1));
    } else if (ch == 'W') {
        // Bold compact W (8 px wide) made of 4 crisp filled bars with solid joins.
        const int wx0 = cx - 4;
        const int wx1 = cx + 4;
        if (wx0 < kBoxX0 || wx1 > kBoxX1) return;
        out.push_back(makeQuad(wx0, y0, wx0 + 2, y1));
        out.push_back(makeQuad(wx1 - 2, y0, wx1, y1));
        Poly l;
        l.p.push_back(Pt(wx0 + 1, y1 - 2));
        l.p.push_back(Pt(wx0 + 2, y1));
        l.p.push_back(Pt(cx + 1, y0 + 5));
        l.p.push_back(Pt(cx - 1, y0 + 3));
        out.push_back(l);
        Poly r;
        r.p.push_back(Pt(cx - 1, y0 + 5));
        r.p.push_back(Pt(cx + 1, y0 + 3));
        r.p.push_back(Pt(wx1 - 1, y1 - 2));
        r.p.push_back(Pt(wx1 - 2, y1));
        out.push_back(r);
    }
}

// Matches f11_panel.h f11_gear() (CDS driving.gear sequence observed on this F11).
inline const char* gearLabel(int code) {
    static const char* const kGears[13] = {
        "--", "N", "R", "P", "D", "D1", "D2", "D3", "D4", "D5", "D6", "D7", "D8"
    };
    if (code == 15) return "P";
    return (code >= 0 && code <= 12) ? kGears[code] : "--";
}

// Extract first non-negative integer from CDS file content (e.g. "{\"gear\":5}" or "5"), -1 if missing/negative.
inline int parseGearText(const char* text) {
    if (!text) return -1;
    const char* p = text;
    while (*p && (*p < '0' || *p > '9')) ++p;
    if (!*p) return -1;
    if (p > text && *(p - 1) == '-') return -1;
    return atoi(p);
}

// Read /fs/ram3/nbt-aa-gear (written only on gear change, so no mtime staleness cutoff).
inline int readGearFile(const char* path) {
    if (!path) return -1;
    FILE* f = fopen(path, "r");
    if (!f) return -1;
    char buf[64];
    const size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = 0;
    return parseGearText(buf);
}

inline Poly makeQuad4(Pt a, Pt b, Pt c, Pt d) {
    Poly q;
    a.x = clampInt(a.x, kBoxX0, kBoxX1); a.y = clampInt(a.y, kBoxY0, kBoxY1);
    b.x = clampInt(b.x, kBoxX0, kBoxX1); b.y = clampInt(b.y, kBoxY0, kBoxY1);
    c.x = clampInt(c.x, kBoxX0, kBoxX1); c.y = clampInt(c.y, kBoxY0, kBoxY1);
    d.x = clampInt(d.x, kBoxX0, kBoxX1); d.y = clampInt(d.y, kBoxY0, kBoxY1);
    q.p.push_back(a);
    q.p.push_back(b);
    q.p.push_back(c);
    q.p.push_back(d);
    return q;
}

// Shared slim scrolling compass tape in the bottom band (x 48..124, y 80..107).
inline void appendTapePolys(std::vector<Poly>& out, bool hasHeading, double headingDeg) {
    const double cx = 86.0;
    out.push_back(makeQuad(48, 97, 124, 99));   // slim baseline bar (2 px thick)
    out.push_back(makeQuad(48, 94, 50, 101));   // left end cap
    out.push_back(makeQuad(122, 94, 124, 101)); // right end cap
    out.push_back(makeTri(Pt(86, 100), Pt(82, 107), Pt(90, 107))); // fixed bottom center pointer

    if (!hasHeading) return;
    static const char kCards[4] = { 'N', 'E', 'S', 'W' };
    const double hdg = normDeg(headingDeg);
    const double halfSpanDeg = 60.0;
    const double tapeHalfW = 34.0;              // inner span x 52..120 (clears end caps)
    const double pxPerDeg = tapeHalfW / halfSpanDeg;
    for (int deg = 0; deg < 360; deg += 15) {
        const double diff = signedAngleDiffDeg((double)deg, hdg);
        if (fabs(diff) > halfSpanDeg - 2.0) continue;
        const int tx = roundInt(cx + diff * pxPerDeg);
        if (deg % 90 == 0) {
            out.push_back(makeQuad(tx - 1, 91, tx + 1, 97));
            appendCardinalLetter(out, kCards[(deg / 90) % 4], tx, 80);
        } else if (deg % 45 == 0) {
            out.push_back(makeQuad(tx - 1, 93, tx + 1, 97));
        } else {
            out.push_back(makeQuad(tx - 1, 95, tx + 1, 97));
        }
    }
}

// Crisp motorsport-style geometric glyph strokes (all convex quads) in y 38..72.
inline void appendGearChar(std::vector<Poly>& out, char ch, int x0, int w) {
    const int y0 = 38;
    const int h = 34;
    const int t = 5;
    const int x1 = x0 + w;
    const int y1 = y0 + h;
    const int ym = y0 + h / 2;
    const int yt = ym - 2; // centered 5 px middle bar: yt .. yt+5
    const int yb = yt + t;

    if (ch == 'D') {
        out.push_back(makeQuad(x0, y0, x0 + t, y1));
        out.push_back(makeQuad(x0, y0, x1 - 4, y0 + t));
        out.push_back(makeQuad(x0, y1 - t, x1 - 4, y1));
        out.push_back(makeQuad(x1 - t, y0 + 4, x1, y1 - 4));
        out.push_back(makeQuad4(Pt(x1 - 5, y0), Pt(x1, y0 + 4), Pt(x1 - t, y0 + 6), Pt(x1 - 6, y0 + t)));
        out.push_back(makeQuad4(Pt(x1 - 5, y1), Pt(x1 - 6, y1 - t), Pt(x1 - t, y1 - 6), Pt(x1, y1 - 4)));
    } else if (ch == 'P') {
        out.push_back(makeQuad(x0, y0, x0 + t, y1));
        out.push_back(makeQuad(x0, y0, x1 - 2, y0 + t));
        out.push_back(makeQuad(x0, yt, x1 - 2, yb));
        out.push_back(makeQuad(x1 - t, y0 + 2, x1, yb - 1));
    } else if (ch == 'R') {
        out.push_back(makeQuad(x0, y0, x0 + t, y1));
        out.push_back(makeQuad(x0, y0, x1 - 2, y0 + t));
        out.push_back(makeQuad(x0, yt, x1 - 2, yb));
        out.push_back(makeQuad(x1 - t, y0 + 2, x1, yb - 1));
        out.push_back(makeQuad4(Pt(x0 + 8, yb - 1), Pt(x0 + 14, yb - 1), Pt(x1, y1), Pt(x1 - 6, y1)));
    } else if (ch == 'N') {
        out.push_back(makeQuad(x0, y0, x0 + t, y1));
        out.push_back(makeQuad(x1 - t, y0, x1, y1));
        out.push_back(makeQuad4(Pt(x0, y0), Pt(x0 + t + 1, y0), Pt(x1, y1), Pt(x1 - t - 1, y1)));
    } else if (ch == '1') {
        const int xm = x0 + w / 2;
        out.push_back(makeQuad(xm - 2, y0, xm + 3, y1));
        out.push_back(makeQuad4(Pt(xm - 7, y0 + 8), Pt(xm + 1, y0), Pt(xm + 1, y0 + 5), Pt(xm - 6, y0 + 12)));
        out.push_back(makeQuad(xm - 8, y1 - t, xm + 8, y1));
    } else if (ch == '2') {
        out.push_back(makeQuad(x0, y0, x1 - 2, y0 + t));
        out.push_back(makeQuad(x1 - t, y0 + 2, x1, yb));
        out.push_back(makeQuad(x0 + 2, yt, x1 - 2, yb));
        out.push_back(makeQuad(x0, yt, x0 + t, y1 - 2));
        out.push_back(makeQuad(x0, y1 - t, x1, y1));
    } else if (ch == '3') {
        out.push_back(makeQuad(x0 + 1, y0, x1 - 2, y0 + t));
        out.push_back(makeQuad(x0 + 4, yt, x1 - 2, yb));
        out.push_back(makeQuad(x0 + 1, y1 - t, x1 - 2, y1));
        out.push_back(makeQuad(x1 - t, y0 + 2, x1, y1 - 2));
    } else if (ch == '4') {
        out.push_back(makeQuad(x0, y0, x0 + t, yb + 1));
        out.push_back(makeQuad(x0, yt, x1, yb));
        out.push_back(makeQuad(x1 - t, y0, x1, y1));
    } else if (ch == '5') {
        out.push_back(makeQuad(x0, y0, x1, y0 + t));
        out.push_back(makeQuad(x0, y0, x0 + t, yb));
        out.push_back(makeQuad(x0, yt, x1 - 2, yb));
        out.push_back(makeQuad(x1 - t, yt + 2, x1, y1 - 2));
        out.push_back(makeQuad(x0, y1 - t, x1 - 2, y1));
    } else if (ch == '6') {
        out.push_back(makeQuad(x0, y0 + 2, x0 + t, y1 - 2));
        out.push_back(makeQuad(x0 + 2, y0, x1 - 1, y0 + t));
        out.push_back(makeQuad(x0, yt, x1 - 2, yb));
        out.push_back(makeQuad(x1 - t, yt + 2, x1, y1 - 2));
        out.push_back(makeQuad(x0 + 2, y1 - t, x1 - 2, y1));
    } else if (ch == '7') {
        out.push_back(makeQuad(x0, y0, x1, y0 + t));
        out.push_back(makeQuad4(Pt(x1 - t, y0 + t - 1), Pt(x1, y0 + t - 1), Pt(x0 + 10, y1), Pt(x0 + 4, y1)));
    } else if (ch == '8') {
        out.push_back(makeQuad(x0 + 2, y0, x1 - 2, y0 + t));
        out.push_back(makeQuad(x0 + 2, yt, x1 - 2, yb));
        out.push_back(makeQuad(x0 + 2, y1 - t, x1 - 2, y1));
        out.push_back(makeQuad(x0, y0 + 2, x0 + t, yt + 1));
        out.push_back(makeQuad(x0, yb - 1, x0 + t, y1 - 2));
        out.push_back(makeQuad(x1 - t, y0 + 2, x1, yt + 1));
        out.push_back(makeQuad(x1 - t, yb - 1, x1, y1 - 2));
    }
}

// Idle HUD layout: bold gear indicator (upper y 38..72) + slim scrolling compass tape (lower y 80..107).
inline std::vector<Poly> gearTapePolys(const std::string& gear, bool hasHeading, double headingDeg) {
    std::vector<Poly> out;
    if (gear == "--" || gear.empty()) {
        out.push_back(makeQuad(66, 53, 81, 58));
        out.push_back(makeQuad(91, 53, 106, 58));
    } else if (gear.size() == 1) {
        appendGearChar(out, gear[0], 75, 22);
    } else {
        appendGearChar(out, gear[0], 62, 21);
        appendGearChar(out, gear[1], 89, 20);
    }
    appendTapePolys(out, hasHeading, headingDeg);
    return out;
}

// Alternative hybrid compass icon (seamless 20-seg ring + rotating arrow + scrolling tape).
inline std::vector<Poly> compassPolys(bool hasHeading, double headingDeg) {
    std::vector<Poly> out;
    const double cx = 86.0;
    const double cy = 56.0;
    const double rIn = 14.0;
    const double rOut = 17.5;
    const int segs = 20;
    const double kPi = 3.14159265358979323846;

    // 1. Seamless annular compass ring (20 convex quads sharing exact modulo vertices)
    int ox[20], oy[20], ix[20], iy[20];
    for (int i = 0; i < segs; ++i) {
        const double a = (double)i * (2.0 * kPi / (double)segs);
        const double ca = cos(a), sa = sin(a);
        ox[i] = clampInt(roundInt(cx + rOut * ca), kBoxX0, kBoxX1);
        oy[i] = clampInt(roundInt(cy + rOut * sa), kBoxY0, kBoxY1);
        ix[i] = clampInt(roundInt(cx + rIn * ca), kBoxX0, kBoxX1);
        iy[i] = clampInt(roundInt(cy + rIn * sa), kBoxY0, kBoxY1);
    }
    for (int i = 0; i < segs; ++i) {
        const int next = (i + 1) % segs;
        Poly q;
        q.p.push_back(Pt(ox[i], oy[i]));
        q.p.push_back(Pt(ox[next], oy[next]));
        q.p.push_back(Pt(ix[next], iy[next]));
        q.p.push_back(Pt(ix[i], iy[i]));
        out.push_back(q);
    }

    // 2. Slim North triangle crest atop the ring
    out.push_back(makeTri(Pt(86, 37), Pt(82, 41), Pt(90, 41)));

    // 3. Sleek rotating directional arrow inside the ring (2 convex triangles)
    if (hasHeading) {
        const double rad = normDeg(headingDeg) * (kPi / 180.0);
        const double fx = sin(rad), fy = -cos(rad);   // forward (0 deg = North / up)
        const double rx = cos(rad), ry = sin(rad);    // right perpendicular
        const Pt tip(roundInt(cx + fx * 11.5), roundInt(cy + fy * 11.5));
        const Pt left(roundInt(cx - fx * 7.5 - rx * 6.8), roundInt(cy - fy * 7.5 - ry * 6.8));
        const Pt right(roundInt(cx - fx * 7.5 + rx * 6.8), roundInt(cy - fy * 7.5 + ry * 6.8));
        const Pt notch(roundInt(cx - fx * 3.8), roundInt(cy - fy * 3.8));
        out.push_back(makeTri(tip, left, notch));
        out.push_back(makeTri(tip, notch, right));
    }

    // 4. Lower slim scrolling compass tape
    appendTapePolys(out, hasHeading, headingDeg);
    return out;
}

}  // namespace f11hud

#endif  // F11_HUD_IDLE_HPP
