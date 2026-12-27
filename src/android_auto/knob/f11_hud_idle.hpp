// f11_hud_idle.hpp - F11 6WA+HUD idle date/time + bold gear glyph with wide scrolling compass tape
// and navigation top-line remaining distance / ETA glance formatting.
// Strict C++98 (-fno-exceptions -fno-rtti) for QNX 6.5.0 GCC 4.4.2 and host unit tests.
#ifndef F11_HUD_IDLE_HPP
#define F11_HUD_IDLE_HPP

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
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

enum IdleColorRole {
    kIdleNormal = 0,
    kIdleNorth = 1,
    kIdlePointer = 2
};

// Every shape emitted here is a convex filled polygon (MOST 21D type 3),
// safe for the F11 6WA+HUD mirror (thin type-2 outlines vanish).
struct Poly {
    IdleColorRole role;
    std::vector<Pt> p;
    Poly() : role(kIdleNormal) {}
};

inline Poly withRole(Poly q, IdleColorRole r) {
    q.role = r;
    return q;
}

enum NavTopMode {
    kTopRoad = 0,
    kTopRemainDist = 1,
    kTopEta = 2,
    kTopDateTime = 3,
    kTopColdTemp = 4
};

// Verified F11 6WA+HUD gear box (same bounds as carrow::style6wa()) and widened compass tape canvas.
const int kBoxX0 = 48;
const int kBoxY0 = 37;
const int kBoxX1 = 124;
const int kBoxY1 = 107;
const int kCanvasX0 = 10;
const int kCanvasX1 = 162;
const int kCanvasY0 = 14;
const int kCanvasY1 = 107;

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

// 4-char max ASCII text for 6WA HUD unit slot (0x0D). Uses ASCII apostrophe (') because 0xB0 degree glyph is missing on F11 HUD.
inline std::string formatAngle(double deg, bool withDegreeSign = true) {
    const int rounded = ((int)floor(normDeg(deg) + 0.5)) % 360;
    char buf[16];
    if (withDegreeSign) snprintf(buf, sizeof(buf), "%03d'", rounded);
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
            // Round to nearest 30 minutes so small car/NBT clock drift never jitters the date,
            // then adjust by the residual minute drift so midnight rollover picks the exact date.
            const int offMin = ((diff >= 0 ? diff + 15 : diff - 15) / 30) * 30;
            const time_t approxCarSec = nowSec + (time_t)offMin * 60;
            struct tm approxLoc, loc;
            if (utcTm(approxCarSec, approxLoc)) {
                int driftMin = curMin - (approxLoc.tm_hour * 60 + approxLoc.tm_min);
                while (driftMin > 720) driftMin -= 1440;
                while (driftMin < -720) driftMin += 1440;
                if (utcTm(approxCarSec + (time_t)driftMin * 60, loc)) {
                    const int w = (loc.tm_wday >= 0 && loc.tm_wday < 7) ? loc.tm_wday : 0;
                    snprintf(buf, sizeof(buf), "%02d/%02d(%s) %02d:%02d",
                             loc.tm_mon + 1, loc.tm_mday, kWday[w], curMin / 60, curMin % 60);
                    return std::string(buf);
                }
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
//   - Near a turn (0..80 m) -> road name only.
//   - No ETA info: road name only unless warming up (10 s road / 5 s cold temp, or cold temp only if no road).
//   - With ETA info, normal: road+ETA -> 23 s (14 s road, 3 s dist, 3 s ETA, 3 s date/time); no-road -> 9 s (3/3/3).
//   - With ETA info, warming up: road+ETA -> 25 s (12 s road, 3 s dist, 3 s ETA, 3 s date/time, 4 s cold temp);
//                                no-road -> 13 s (3 s dist, 3 s ETA, 3 s date/time, 4 s cold temp).
inline NavTopMode navTopMode(long long elapsedMs, bool hasRoad, bool hasEtaInfo, long long turnDistM, bool isColdWarming = false) {
    if (turnDistM >= 0 && turnDistM <= 80) return kTopRoad;
    if (elapsedMs < 0) elapsedMs = 0;
    const long long sec = elapsedMs / 1000LL;
    if (!hasEtaInfo) {
        if (!isColdWarming) return kTopRoad;
        if (!hasRoad) return kTopColdTemp;
        return ((sec % 15) >= 10) ? kTopColdTemp : kTopRoad;
    }
    if (!isColdWarming) {
        if (!hasRoad) {
            const long long slot = (sec / 3) % 3;
            if (slot == 0) return kTopRemainDist;
            if (slot == 1) return kTopEta;
            return kTopDateTime;
        }
        const long long phase = sec % 23;
        if (phase < 14) return kTopRoad;
        if (phase < 17) return kTopRemainDist;
        if (phase < 20) return kTopEta;
        return kTopDateTime;
    }
    if (!hasRoad) {
        const long long phase = sec % 13;
        if (phase < 3) return kTopRemainDist;
        if (phase < 6) return kTopEta;
        if (phase < 9) return kTopDateTime;
        return kTopColdTemp;
    }
    const long long phase = sec % 25;
    if (phase < 12) return kTopRoad;
    if (phase < 15) return kTopRemainDist;
    if (phase < 18) return kTopEta;
    if (phase < 21) return kTopDateTime;
    return kTopColdTemp;
}

// Alternate 3 s speedcam camcorder icon / 3 s turn arrow during active guidance when > 80 m from a turn.
inline bool navCamIconPhase(bool wantNav, bool camActive, bool nearTurn, long long camElapsedMs) {
    if (!wantNav || !camActive || nearTurn || camElapsedMs < 0) return false;
    return ((camElapsedMs / 3000LL) % 2) == 0;
}

inline Poly makeQuad(int x0, int y0, int x1, int y1) {
    x0 = clampInt(x0, kCanvasX0, kCanvasX1);
    x1 = clampInt(x1, kCanvasX0, kCanvasX1);
    y0 = clampInt(y0, kCanvasY0, kCanvasY1);
    y1 = clampInt(y1, kCanvasY0, kCanvasY1);
    Poly q;
    q.p.push_back(Pt(x0, y0));
    q.p.push_back(Pt(x1, y0));
    q.p.push_back(Pt(x1, y1));
    q.p.push_back(Pt(x0, y1));
    return q;
}

inline Poly makeTri(Pt a, Pt b, Pt c) {
    Poly t;
    a.x = clampInt(a.x, kCanvasX0, kCanvasX1); a.y = clampInt(a.y, kCanvasY0, kCanvasY1);
    b.x = clampInt(b.x, kCanvasX0, kCanvasX1); b.y = clampInt(b.y, kCanvasY0, kCanvasY1);
    c.x = clampInt(c.x, kCanvasX0, kCanvasX1); c.y = clampInt(c.y, kCanvasY0, kCanvasY1);
    t.p.push_back(a);
    t.p.push_back(b);
    t.p.push_back(c);
    return t;
}

// Vector letter strokes (convex filled quads/parallelograms) for N / E / S / W on the scrolling tape.
// Each letter is 10 px wide x 12 px tall ('W' 12 px wide) for crisp legibility on F11 6WA+HUD.
inline void appendCardinalLetter(std::vector<Poly>& out, char ch, int cx, int y0) {
    const int x0 = cx - 5;
    const int x1 = cx + 5;
    const int y1 = y0 + 12;
    if (x0 < kCanvasX0 + 2 || x1 > kCanvasX1 - 2) return;
    if (ch == 'N') {
        out.push_back(withRole(makeQuad(x0, y0, x0 + 3, y1), kIdleNorth));
        out.push_back(withRole(makeQuad(x1 - 3, y0, x1, y1), kIdleNorth));
        Poly d;
        d.role = kIdleNorth;
        d.p.push_back(Pt(x0, y0));
        d.p.push_back(Pt(x0 + 3, y0));
        d.p.push_back(Pt(x1, y1));
        d.p.push_back(Pt(x1 - 3, y1));
        out.push_back(d);
    } else if (ch == 'E') {
        out.push_back(makeQuad(x0, y0, x0 + 3, y1));
        out.push_back(makeQuad(x0, y0, x1, y0 + 2));
        out.push_back(makeQuad(x0, y0 + 5, x1 - 1, y0 + 7));
        out.push_back(makeQuad(x0, y1 - 2, x1, y1));
    } else if (ch == 'S') {
        out.push_back(makeQuad(x0, y0, x1, y0 + 2));
        out.push_back(makeQuad(x0, y0, x0 + 3, y0 + 7));
        out.push_back(makeQuad(x0, y0 + 5, x1, y0 + 7));
        out.push_back(makeQuad(x1 - 3, y0 + 5, x1, y1));
        out.push_back(makeQuad(x0, y1 - 2, x1, y1));
    } else if (ch == 'W') {
        // Bold compact W (12 px wide) made of 4 crisp filled bars with solid joins.
        const int wx0 = cx - 6;
        const int wx1 = cx + 6;
        if (wx0 < kCanvasX0 + 2 || wx1 > kCanvasX1 - 2) return;
        out.push_back(makeQuad(wx0, y0, wx0 + 3, y1));
        out.push_back(makeQuad(wx1 - 3, y0, wx1, y1));
        Poly l;
        l.p.push_back(Pt(wx0 + 2, y1 - 3));
        l.p.push_back(Pt(wx0 + 3, y1));
        l.p.push_back(Pt(cx + 1, y0 + 6));
        l.p.push_back(Pt(cx - 1, y0 + 3));
        out.push_back(l);
        Poly r;
        r.p.push_back(Pt(cx - 1, y0 + 6));
        r.p.push_back(Pt(cx + 1, y0 + 3));
        r.p.push_back(Pt(wx1 - 2, y1 - 3));
        r.p.push_back(Pt(wx1 - 3, y1));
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

// Parse a persisted heading angle in [0.0, 360.0], rejecting empty/non-numeric/NaN/out-of-range input.
inline bool parseHeadingText(const char* text, double& degOut) {
    if (!text) return false;
    while (*text == ' ' || *text == '\t' || *text == '\r' || *text == '\n') ++text;
    if (!*text) return false;
    char* end = 0;
    const double v = strtod(text, &end);
    if (end == text) return false;
    if (v != v || v < 0.0 || v > 360.0) return false; // reject NaN & out-of-range
    degOut = normDeg(v);
    return true;
}

inline bool readLastHeadingFile(const char* path, double& degOut) {
    if (!path) return false;
    FILE* f = fopen(path, "r");
    if (!f) return false;
    char buf[64];
    const size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = 0;
    return parseHeadingText(buf, degOut);
}

// Atomically persist last driving heading for idle compass tape (isolated from speed camera matching).
inline bool writeLastHeadingFile(const char* path, double deg) {
    if (!path || deg != deg) return false;
    const std::string tmp = std::string(path) + ".tmp";
    FILE* f = fopen(tmp.c_str(), "w");
    if (!f) return false;
    const int n = fprintf(f, "%.1f\n", normDeg(deg));
    if (fclose(f) != 0 || n <= 0) return false;
    return rename(tmp.c_str(), path) == 0;
}

// Flash-wear-safe save throttle:
//   - first valid heading fix after boot
//   - while driving: >= 15 s elapsed and >= 10 deg change
//   - when stopped (< 2 km/h): >= 5 s elapsed and >= 3 deg change
inline bool shouldPersistHeading(double curDeg, bool hasLastSaved, double lastSavedDeg,
                                 long long nowMs, long long lastSavedMs, double speedKmh) {
    if (curDeg != curDeg) return false;
    if (!hasLastSaved) return true;
    const double diff = angleDiffDeg(curDeg, lastSavedDeg);
    const long long elapsed = nowMs - lastSavedMs;
    if (elapsed >= 15000 && diff >= 10.0) return true;
    if (speedKmh < 2.0 && elapsed >= 5000 && diff >= 3.0) return true;
    return false;
}

inline Poly makeQuad4(Pt a, Pt b, Pt c, Pt d) {
    Poly q;
    a.x = clampInt(a.x, kCanvasX0, kCanvasX1); a.y = clampInt(a.y, kCanvasY0, kCanvasY1);
    b.x = clampInt(b.x, kCanvasX0, kCanvasX1); b.y = clampInt(b.y, kCanvasY0, kCanvasY1);
    c.x = clampInt(c.x, kCanvasX0, kCanvasX1); c.y = clampInt(c.y, kCanvasY0, kCanvasY1);
    d.x = clampInt(d.x, kCanvasX0, kCanvasX1); d.y = clampInt(d.y, kCanvasY0, kCanvasY1);
    q.p.push_back(a);
    q.p.push_back(b);
    q.p.push_back(c);
    q.p.push_back(d);
    return q;
}

// Wide scrolling compass tape in the bottom band (x 10..162, y 80..107).
inline void appendTapePolys(std::vector<Poly>& out, bool hasHeading, double headingDeg) {
    const double cx = 86.0;
    out.push_back(makeQuad(kCanvasX0, 98, kCanvasX1, 100));          // wide baseline bar (2 px thick)
    out.push_back(makeQuad(kCanvasX0, 94, kCanvasX0 + 3, 103));      // left end cap
    out.push_back(makeQuad(kCanvasX1 - 3, 94, kCanvasX1, 103));      // right end cap
    out.push_back(withRole(makeTri(Pt(86, 101), Pt(81, 107), Pt(91, 107)), kIdlePointer));   // fixed bottom center pointer

    if (!hasHeading) return;
    static const char kCards[4] = { 'N', 'E', 'S', 'W' };
    const double hdg = normDeg(headingDeg);
    const double halfSpanDeg = 60.0;
    const double tapeHalfW = 70.0;              // inner span x 16..156 (clears end caps)
    const double pxPerDeg = tapeHalfW / halfSpanDeg;
    for (int deg = 0; deg < 360; deg += 15) {
        const double diff = signedAngleDiffDeg((double)deg, hdg);
        if (fabs(diff) > halfSpanDeg - 2.0) continue;
        const int tx = roundInt(cx + diff * pxPerDeg);
        if (deg % 90 == 0) {
            out.push_back(makeQuad(tx - 1, 93, tx + 2, 98));
            appendCardinalLetter(out, kCards[(deg / 90) % 4], tx, 80);
        } else if (deg % 45 == 0) {
            out.push_back(makeQuad(tx - 1, 94, tx + 1, 98));
        } else {
            out.push_back(makeQuad(tx - 1, 96, tx + 1, 98));
        }
    }
}

// Crisp motorsport-style geometric glyph strokes (all convex quads) in y 16..60 (44 px tall, 20 px gap above compass tape).
inline void appendGearChar(std::vector<Poly>& out, char ch, int x0, int w) {
    const int y0 = 16;
    const int h = 44;
    const int t = 5;
    const int x1 = x0 + w;
    const int y1 = y0 + h;
    const int ym = y0 + h / 2;
    const int yt = ym - 2; // centered 5 px middle bar: yt .. yt+5 (36..41)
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
        out.push_back(makeQuad(x0, y0, x1 - 3, y0 + t));
        out.push_back(makeQuad(x0, yt, x1 - 3, yb));
        out.push_back(makeQuad(x1 - t, y0 + 3, x1, yb - 1));
    } else if (ch == 'R') {
        out.push_back(makeQuad(x0, y0, x0 + t, y1));
        out.push_back(makeQuad(x0, y0, x1 - 3, y0 + t));
        out.push_back(makeQuad(x0, yt, x1 - 3, yb));
        out.push_back(makeQuad(x1 - t, y0 + 3, x1, yb - 1));
        out.push_back(makeQuad4(Pt(x0 + 8, yb - 1), Pt(x0 + 14, yb - 1), Pt(x1, y1), Pt(x1 - 6, y1)));
    } else if (ch == 'N') {
        out.push_back(makeQuad(x0, y0, x0 + t, y1));
        out.push_back(makeQuad(x1 - t, y0, x1, y1));
        out.push_back(makeQuad4(Pt(x0, y0), Pt(x0 + t + 1, y0), Pt(x1, y1), Pt(x1 - t - 1, y1)));
    } else if (ch == '1') {
        const int xm = x0 + w / 2;
        out.push_back(makeQuad(xm - 2, y0, xm + 3, y1));
        out.push_back(makeQuad4(Pt(xm - 7, y0 + 7), Pt(xm + 1, y0), Pt(xm + 1, y0 + 5), Pt(xm - 6, y0 + 11)));
        out.push_back(makeQuad(xm - 7, y1 - t, xm + 8, y1));
    } else if (ch == '2') {
        out.push_back(makeQuad(x0, y0, x1 - 3, y0 + t));
        out.push_back(makeQuad(x1 - t, y0 + 3, x1, yb));
        out.push_back(makeQuad(x0 + 3, yt, x1 - 3, yb));
        out.push_back(makeQuad(x0, yt, x0 + t, y1 - 3));
        out.push_back(makeQuad(x0, y1 - t, x1, y1));
    } else if (ch == '3') {
        out.push_back(makeQuad(x0 + 1, y0, x1 - 3, y0 + t));
        out.push_back(makeQuad(x0 + 3, yt, x1 - 3, yb));
        out.push_back(makeQuad(x0 + 1, y1 - t, x1 - 3, y1));
        out.push_back(makeQuad(x1 - t, y0 + 3, x1, y1 - 3));
    } else if (ch == '4') {
        out.push_back(makeQuad(x0, y0, x0 + t, yb + 1));
        out.push_back(makeQuad(x0, yt, x1, yb));
        out.push_back(makeQuad(x1 - t, y0, x1, y1));
    } else if (ch == '5') {
        out.push_back(makeQuad(x0, y0, x1, y0 + t));
        out.push_back(makeQuad(x0, y0, x0 + t, yb));
        out.push_back(makeQuad(x0, yt, x1 - 3, yb));
        out.push_back(makeQuad(x1 - t, yt + 3, x1, y1 - 3));
        out.push_back(makeQuad(x0, y1 - t, x1 - 3, y1));
    } else if (ch == '6') {
        out.push_back(makeQuad(x0, y0 + 3, x0 + t, y1 - 3));
        out.push_back(makeQuad(x0 + 3, y0, x1 - 1, y0 + t));
        out.push_back(makeQuad(x0, yt, x1 - 3, yb));
        out.push_back(makeQuad(x1 - t, yt + 3, x1, y1 - 3));
        out.push_back(makeQuad(x0 + 3, y1 - t, x1 - 3, y1));
    } else if (ch == '7') {
        out.push_back(makeQuad(x0, y0, x1, y0 + t));
        out.push_back(makeQuad4(Pt(x1 - t, y0 + t - 1), Pt(x1, y0 + t - 1), Pt(x0 + 9, y1), Pt(x0 + 3, y1)));
    } else if (ch == '8') {
        out.push_back(makeQuad(x0 + 3, y0, x1 - 3, y0 + t));
        out.push_back(makeQuad(x0 + 3, yt, x1 - 3, yb));
        out.push_back(makeQuad(x0 + 3, y1 - t, x1 - 3, y1));
        out.push_back(makeQuad(x0, y0 + 3, x0 + t, yt + 1));
        out.push_back(makeQuad(x0, yb - 1, x0 + t, y1 - 3));
        out.push_back(makeQuad(x1 - t, y0 + 3, x1, yt + 1));
        out.push_back(makeQuad(x1 - t, yb - 1, x1, y1 - 3));
    }
}

// Reserve the leading four columns on every non-paged HUD line.
inline std::string formatTopLine(const std::string& text, bool tjaActive) {
    if (!tjaActive) return text;
    if (text.empty()) return std::string("TJA");
    return std::string("TJA ") + text;
}

// Keep the arrival time and duration together within the remaining 17 columns.
inline std::string compactEta(std::string eta) {
    const size_t pos = eta.find(" (");
    if (pos != std::string::npos && eta[eta.size()-1] == ')') {
        eta.erase(eta.size()-1);
        eta.erase(pos+1, 1);
    }
    return eta;
}

// Only adjust fresh metric turns, never a destination, reroute or next step.
inline long long turnHudMeters(int type, int unit, long long meters, double kmh, long long ageSec) {
    if (type < 5 || type > 10 || unit != 1 || meters <= 1 || meters > 999 ||
        ageSec < 0 || ageSec > 2 || !(kmh >= 5.0 && kmh <= 300.0)) return meters;
    int lead = (int)(kmh * 0.8 / 3.6 + 0.5);
    if (lead > 15) lead = 15;
    return meters > lead ? meters - lead : 1;
}

struct NavHudDist {
    long long meters;
    int unit;          // 1 = m, 2/3 = km
    std::string text;
};

// Format a clamped guidance distance consistently with predictNavHudDist().
inline NavHudDist formatNavHudDist(long long meters, int origUnit) {
    NavHudDist out;
    out.meters = meters;
    char buf[24];
    if ((origUnit == 2 || origUnit == 3) && meters >= 1000) {
        out.unit = origUnit;
        snprintf(buf, sizeof(buf), "%.1f", (double)meters / 1000.0);
        out.text = buf;
    } else {
        out.unit = 1;
        if (meters < 1) out.meters = 1;
        snprintf(buf, sizeof(buf), "%lld", out.meters);
        out.text = buf;
    }
    return out;
}

// Fast dead-reckoned guidance distance countdown between 1-2 s Android Auto nav packets.
// Covers all active forward maneuvers (turns, forks, ramps, roundabouts), excluding destination (19).
inline NavHudDist predictNavHudDist(int type, int unit, long long rawMeters,
                                    const std::string& rawText,
                                    double kmh, long long elapsedMs) {
    NavHudDist raw;
    raw.meters = rawMeters;
    raw.unit = unit;
    raw.text = rawText;
    if (type < 1 || type == 19 || elapsedMs < 0 || elapsedMs > 2500 ||
        !(kmh >= 5.0 && kmh <= 300.0)) {
        return raw;
    }
    const double speedMs = kmh / 3.6;
    double travelM = speedMs * ((double)elapsedMs / 1000.0 + 0.5);
    const double maxAdvance = speedMs * 3.0;
    if (travelM > maxAdvance) travelM = maxAdvance;

    if (unit == 1 && rawMeters > 1 && rawMeters <= 999) {
        double rem = (double)rawMeters - travelM;
        if (rem < 1.0) rem = 1.0;
        long long q = 1;
        if (rem >= 200.0) q = ((long long)((rem + 5.0) / 10.0)) * 10;
        else if (rem >= 10.0) q = ((long long)((rem + 2.5) / 5.0)) * 5;
        else q = (long long)(rem + 0.5);
        if (q < 1) q = 1;
        if (q > rawMeters) q = rawMeters;
        return formatNavHudDist(q, 1);
    }
    if ((unit == 2 || unit == 3) && rawMeters >= 1000 && rawMeters < 10000) {
        double rem = (double)rawMeters - travelM;
        if (rem < 995.0) {
            long long q = ((long long)((rem + 5.0) / 10.0)) * 10;
            if (q < 10) q = 10;
            return formatNavHudDist(q, 1);
        }
        long long q = ((long long)((rem + 50.0) / 100.0)) * 100;
        if (q < 1000) q = 1000;
        if (q > rawMeters) q = rawMeters;
        return formatNavHudDist(q, unit);
    }
    return raw;
}

// ---- Cold-engine warning HUD (N47D20D MOST2 /fs/ram3/f11-most-live line 3) ----
struct ColdSample {
    bool valid;
    bool hasCoolant;
    bool hasOil;
    bool hasRpm;
    bool hasBoost;
    int coolantC;
    double oilC;
    double rpm;
    double boostBar;
    ColdSample()
        : valid(false), hasCoolant(false), hasOil(false), hasRpm(false), hasBoost(false),
          coolantC(0), oilC(0.0), rpm(0.0), boostBar(0.0) {}
};

inline bool parseJsonDouble(const char* json, const char* key, double& out) {
    if (!json || !key) return false;
    const char* p = strstr(json, key);
    if (!p) return false;
    p += strlen(key);
    while (*p == ' ' || *p == '\t') ++p;
    char* end = 0;
    const double v = strtod(p, &end);
    if (end == p || v != v) return false;
    out = v;
    return true;
}

inline bool parseDriveLiveJson(const char* json, ColdSample& out) {
    out = ColdSample();
    if (!json) return false;
    double maskD = 0.0;
    if (!parseJsonDouble(json, "\"drive_mask\":", maskD) || maskD < 0.0) return false;
    const unsigned mask = (unsigned)maskD;
    double v = 0.0;
    if ((mask & 1u) != 0 && parseJsonDouble(json, "\"rpm\":", v)) {
        out.hasRpm = true;
        out.rpm = v;
    }
    if ((mask & 6u) == 6u && parseJsonDouble(json, "\"boost\":", v)) {
        out.hasBoost = true;
        out.boostBar = v;
    }
    if ((mask & 32u) != 0 && parseJsonDouble(json, "\"coolant\":", v)) {
        out.hasCoolant = true;
        out.coolantC = roundInt(v);
    }
    if ((mask & 256u) != 0 && parseJsonDouble(json, "\"engine_oil\":", v)) {
        out.hasOil = true;
        out.oilC = v;
    }
    out.valid = (out.hasCoolant || out.hasOil);
    return out.valid;
}

enum ColdLevel {
    kColdNone = 0,
    kColdWarming = 1,
    kColdOverload = 2,
    kColdWarmReady = 3
};

struct ColdTracker {
    bool isCold;
    bool isOverload;
    long long overloadSinceMs;
    long long warmReadyUntilMs;
    ColdTracker() : isCold(false), isOverload(false), overloadSinceMs(-1), warmReadyUntilMs(-1) {}

    ColdLevel update(const ColdSample& s, long long nowMs, bool enabled) {
        if (!enabled) {
            isCold = false;
            isOverload = false;
            overloadSinceMs = -1;
            warmReadyUntilMs = -1;
            return kColdNone;
        }
        if (!s.valid) {
            isOverload = false;
            overloadSinceMs = -1;
            if (warmReadyUntilMs > 0 && nowMs < warmReadyUntilMs) return kColdWarmReady;
            return kColdNone;
        }
        if (!isCold) {
            if ((s.hasCoolant && s.coolantC < 60) || (s.hasOil && s.oilC < 65.0)) {
                isCold = true;
                warmReadyUntilMs = -1;
            }
        } else {
            if ((!s.hasCoolant || s.coolantC >= 65) && (!s.hasOil || s.oilC >= 70.0)) {
                isCold = false;
                isOverload = false;
                overloadSinceMs = -1;
                warmReadyUntilMs = nowMs + 3000LL;
            }
        }
        if (!isCold) {
            if (warmReadyUntilMs > 0 && nowMs < warmReadyUntilMs) return kColdWarmReady;
            warmReadyUntilMs = -1;
            return kColdNone;
        }
        const bool engineRunning = !s.hasRpm || s.rpm >= 300.0;
        const bool highLoad = engineRunning && ((s.hasRpm && s.rpm >= 2300.0) || (s.hasBoost && s.boostBar >= 0.8));
        const bool calmLoad = !engineRunning || ((!s.hasRpm || s.rpm < 2000.0) && (!s.hasBoost || s.boostBar < 0.5));
        if (!isOverload) {
            if (highLoad) {
                if (overloadSinceMs < 0) overloadSinceMs = nowMs;
                if (nowMs - overloadSinceMs >= 1000LL) isOverload = true;
            } else {
                overloadSinceMs = -1;
            }
        } else {
            if (calmLoad) {
                isOverload = false;
                overloadSinceMs = -1;
            }
        }
        return isOverload ? kColdOverload : kColdWarming;
    }
};

// "!!냉간 부하 주의!!" (18 display cols <= 21)
inline std::string coldAlertText() {
    return std::string("\x21\x21\xEB\x83\x89\xEA\xB0\x84 \xEB\xB6\x80\xED\x95\x98 \xEC\xA3\xBC\xEC\x9D\x98\x21\x21");
}

// "예열 완료" (9 display cols <= 21)
inline std::string coldWarmReadyText() {
    return std::string("\xEC\x98\x88\xEC\x97\xB4 \xEC\x99\x84\xEB\xA3\x8C");
}

// "수온42도 유온38도" (17 cols, max 19 cols at -15/-15 <= 21).
inline std::string formatColdTempLine(const ColdSample& s) {
    char buf[64];
    const int oilC = roundInt(s.oilC);
    if (s.hasCoolant && s.hasOil) {
        snprintf(buf, sizeof(buf), "\xEC\x88\x98\xEC\x98\xA8%d\xEB\x8F\x84 \xEC\x9C\xA0\xEC\x98\xA8%d\xEB\x8F\x84", s.coolantC, oilC);
        return std::string(buf);
    }
    if (s.hasCoolant) {
        snprintf(buf, sizeof(buf), "\xEC\x88\x98\xEC\x98\xA8%d\xEB\x8F\x84", s.coolantC);
        return std::string(buf);
    }
    if (s.hasOil) {
        snprintf(buf, sizeof(buf), "\xEC\x9C\xA0\xEC\x98\xA8%d\xEB\x8F\x84", oilC);
        return std::string(buf);
    }
    return std::string();
}

// Idle cold top-line cycle: 10 s date/time, 5 s cold coolant/oil temp.
inline bool idleColdTempPhase(long long nowMs) {
    if (nowMs < 0) nowMs = 0;
    return ((nowMs / 1000LL) % 15LL) >= 10LL;
}

// DPF active regeneration HUD telemetry (reuses MOST2 Row 0 already polled every 8 s — zero extra bus traffic).
struct DpfHudSample {
    bool valid;
    bool active;
    bool hasSoot;
    double sootG;
    bool hasEgt;
    double egtC;
    DpfHudSample() : valid(false), active(false), hasSoot(false), sootG(0.0), hasEgt(false), egtC(0.0) {}
};

inline bool parseDpfLiveJson(const char* json, DpfHudSample& out) {
    out = DpfHudSample();
    if (!json || !json[0]) return false;
    const char* act = strstr(json, "\"dpf_active\":");
    if (!act) return false;
    out.valid = true;
    out.active = atoi(act + 13) > 0;
    const char* soot = strstr(json, "\"dpf_soot\":");
    if (soot) {
        out.hasSoot = true;
        out.sootG = atof(soot + 11);
    }
    const char* egt = strstr(json, "\"egt_pre_dpf\":");
    if (egt) {
        out.hasEgt = true;
        out.egtC = atof(egt + 14);
    }
    return true;
}

// Format concise UTF-8 HUD warning (fits <=16 display columns for 6WA HUD slot 0x0C):
//   - Park gear (P): "DPF재생 시동유지" (warns owner not to shut off engine mid-regen)
//   - Driving:       "DPF재생 18g 610C" (or "DPF재생 18g" if EGT missing)
inline std::string formatDpfRegenLine(const DpfHudSample& d, bool inParkGear) {
    if (!d.valid || !d.active) return std::string();
    if (inParkGear) {
        return std::string("DPF\xEC\x9E\xAC\xEC\x83\x9D \xEC\x8B\x9C\xEB\x8F\x99\xEC\x9C\xA0\xEC\xA7\x80");
    }
    char buf[48];
    if (d.hasSoot && d.hasEgt && d.egtC > 0.0) {
        snprintf(buf, sizeof(buf), "DPF\xEC\x9E\xAC\xEC\x83\x9D %.0fg %.0fC", d.sootG, d.egtC);
    } else if (d.hasSoot) {
        snprintf(buf, sizeof(buf), "DPF\xEC\x9E\xAC\xEC\x83\x9D %.0fg", d.sootG);
    } else {
        return std::string("DPF \xEC\x9E\xAC\xEC\x83\x9D\xEC\xA4\x91");
    }
    return std::string(buf);
}

// Periodic HUD phase for active DPF regeneration while driving (alternates 4 s alert / 6 s normal).
inline bool dpfRegenAlertPhase(long long nowMs) {
    if (nowMs < 0) nowMs = 0;
    return ((nowMs / 1000LL) % 10LL) < 4LL;
}

// Idle HUD layout: bold gear indicator (upper y 16..60, 44 px) + 20 px gap + wide scrolling compass tape (lower y 80..107).
// When tjaActive is true, adds perspective lane bars flanking the gear glyph and a compact steering-wheel icon on the left.
// Otherwise when coldIcon is true, draws a compact thermometer icon in the left margin (orange role on overload).
inline std::vector<Poly> gearTapePolys(const std::string& gear, bool hasHeading, double headingDeg,
                                       bool tjaActive = false, bool coldIcon = false, bool coldAlert = false) {
    std::vector<Poly> out;
    if (gear == "--" || gear.empty()) {
        out.push_back(makeQuad(64, 36, 80, 41));
        out.push_back(makeQuad(92, 36, 108, 41));
    } else if (gear.size() == 1) {
        appendGearChar(out, gear[0], 74, 24);
    } else {
        appendGearChar(out, gear[0], 60, 22);
        appendGearChar(out, gear[1], 90, 22);
    }
    if (tjaActive) {
        // Perspective lane bars flanking the gear digits (clear of D4 x 60..112)
        out.push_back(makeQuad4(Pt(44, 61), Pt(48, 61), Pt(56, 17), Pt(52, 17)));
        out.push_back(makeQuad4(Pt(116, 17), Pt(120, 17), Pt(128, 61), Pt(124, 61)));

        // Compact steering-wheel icon on the left (centre 27,38; 8 segments for faster MOST draw)
        const double wcx = 27.0, wcy = 38.0, rIn = 8.0, rOut = 11.5;
        const int segs = 8;
        Pt outer[8], inner[8];
        for (int i = 0; i < segs; ++i) {
            const double a = (double)i * (2.0 * 3.141592653589793 / (double)segs);
            outer[i] = Pt(roundInt(wcx + rOut * cos(a)), roundInt(wcy + rOut * sin(a)));
            inner[i] = Pt(roundInt(wcx + rIn * cos(a)), roundInt(wcy + rIn * sin(a)));
        }
        for (int i = 0; i < segs; ++i) {
            const int next = (i + 1) % segs;
            out.push_back(makeQuad4(outer[i], outer[next], inner[next], inner[i]));
        }
        out.push_back(makeQuad(17, 36, 37, 40));  // horizontal spoke
        out.push_back(makeQuad(25, 38, 29, 49));  // lower vertical spoke
        out.push_back(makeQuad(23, 35, 31, 42));  // centre hub
    } else if (coldIcon) {
        const IdleColorRole r = coldAlert ? kIdleNorth : kIdleNormal;
        out.push_back(withRole(makeQuad(27, 25, 31, 44), r)); // tube
        out.push_back(withRole(makeQuad(24, 44, 34, 51), r)); // bulb wide
        out.push_back(withRole(makeQuad(26, 42, 32, 53), r)); // bulb vertical
        out.push_back(withRole(makeQuad(32, 29, 36, 31), r)); // upper tick
        out.push_back(withRole(makeQuad(32, 36, 36, 38), r)); // lower tick
    }
    appendTapePolys(out, hasHeading, headingDeg);
    return out;
}

// Freeze the lead while slowing for the same target so its countdown cannot
// increase just because speed dropped. Reset on a new target or lost guidance.
struct HudCountdown {
    long long lastRaw, lastShown;
    HudCountdown() : lastRaw(-1), lastShown(-1) {}
    long long update(long long raw, long long adjusted, bool sameTarget) {
        if (sameTarget && raw > 0 && raw <= lastRaw && lastShown > 0 && adjusted > lastShown)
            adjusted = lastShown;
        lastRaw = raw;
        lastShown = adjusted;
        return adjusted;
    }
};

// Stop&Go standstill latch for BMW 5AR TJA (ICM 1C DC3B byte[0] drops 0x21 -> 0x20 when halted).
// Keeps HUD TJA active while stopped in D (<3 km/h, up to 60 s), clearing on P/N/R or moving >=5 km/h without 0x21.
struct TjaLatch {
    bool active;
    bool holding;
    long long lastRawOnMs;
    long long holdStartMs;
    long long movingNoRawMs;
    long long lastStopSpeedMs;

    TjaLatch() : active(false), holding(false), lastRawOnMs(-1), holdStartMs(-1), movingNoRawMs(-1), lastStopSpeedMs(-1) {}

    bool update(bool rawTja, bool inDriveGear, double speedKmh, bool hasSpeed, long long nowMs) {
        if (!inDriveGear) {
            active = false;
            holding = false;
            holdStartMs = -1;
            movingNoRawMs = -1;
            return false;
        }
        if (rawTja) {
            active = true;
            holding = false;
            lastRawOnMs = nowMs;
            holdStartMs = -1;
            movingNoRawMs = -1;
            return true;
        }
        if (!active) {
            holding = false;
            return false;
        }
        if (hasSpeed && speedKmh < 3.0) {
            lastStopSpeedMs = nowMs;
            if (holdStartMs < 0) holdStartMs = nowMs;
            movingNoRawMs = -1;
            if (nowMs - holdStartMs <= 60000LL) {
                holding = true;
                return true;
            }
            active = false;
            holding = false;
            return false;
        }
        if (hasSpeed && (speedKmh >= 5.0 || (speedKmh >= 3.0 && (holdStartMs >= 0 || movingNoRawMs >= 0)))) {
            holdStartMs = -1;
            if (movingNoRawMs < 0) movingNoRawMs = nowMs;
            if (nowMs - movingNoRawMs <= 1500LL) {
                holding = true;
                return true;
            }
            active = false;
            holding = false;
            return false;
        }
        // Do not lose a confirmed stop on a brief GPS gap. Never extend past the hold limit.
        if (!hasSpeed && holdStartMs >= 0 && nowMs - holdStartMs <= 60000LL &&
            nowMs - lastStopSpeedMs <= 2000LL) {
            holding = true;
            return true;
        }
        // 3..5 km/h or no valid speed: brief grace period only
        if (lastRawOnMs >= 0 && nowMs - lastRawOnMs <= 2000LL) {
            holding = true;
            return true;
        }
        active = false;
        holding = false;
        return false;
    }
};

}  // namespace f11hud

#endif  // F11_HUD_IDLE_HPP
