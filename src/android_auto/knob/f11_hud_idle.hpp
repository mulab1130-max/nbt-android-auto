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

// Hybrid compass icon fitted strictly inside x 48..124, y 37..107:
//   - Upper (y 37..78): bold 12-segment filled ring + North marker + rotating arrow (2 convex tris)
//   - Lower (y 83..107): short, thick scrolling compass tape (+/-60 deg, 15 deg ticks, fixed center caret)
inline std::vector<Poly> compassPolys(bool hasHeading, double headingDeg) {
    std::vector<Poly> out;
    const double cx = 86.0;
    const double cy = 59.0;
    const double rIn = 14.5;
    const double rOut = 19.0;
    const int segs = 12;
    const double kPi = 3.14159265358979323846;

    // 1. Thick annular compass ring (12 convex quads)
    for (int i = 0; i < segs; ++i) {
        const double a0 = (double)i * (2.0 * kPi / (double)segs);
        const double a1 = (double)(i + 1) * (2.0 * kPi / (double)segs);
        const double c0 = cos(a0), s0 = sin(a0);
        const double c1 = cos(a1), s1 = sin(a1);
        Poly q;
        q.p.push_back(Pt(clampInt(roundInt(cx + rOut * c0), kBoxX0, kBoxX1),
                         clampInt(roundInt(cy + rOut * s0), kBoxY0, kBoxY1)));
        q.p.push_back(Pt(clampInt(roundInt(cx + rOut * c1), kBoxX0, kBoxX1),
                         clampInt(roundInt(cy + rOut * s1), kBoxY0, kBoxY1)));
        q.p.push_back(Pt(clampInt(roundInt(cx + rIn * c1), kBoxX0, kBoxX1),
                         clampInt(roundInt(cy + rIn * s1), kBoxY0, kBoxY1)));
        q.p.push_back(Pt(clampInt(roundInt(cx + rIn * c0), kBoxX0, kBoxX1),
                         clampInt(roundInt(cy + rIn * s0), kBoxY0, kBoxY1)));
        out.push_back(q);
    }

    // 2. North triangle tick atop the ring
    out.push_back(makeTri(Pt(86, 37), Pt(81, 42), Pt(91, 42)));

    // 3. Rotating directional arrow inside the ring (2 convex triangles)
    if (hasHeading) {
        const double rad = normDeg(headingDeg) * (kPi / 180.0);
        const double fx = sin(rad), fy = -cos(rad);   // forward (0 deg = North / up)
        const double rx = cos(rad), ry = sin(rad);    // right perpendicular
        const Pt tip(roundInt(cx + fx * 12.5), roundInt(cy + fy * 12.5));
        const Pt left(roundInt(cx - fx * 8.0 - rx * 8.5), roundInt(cy - fy * 8.0 - ry * 8.5));
        const Pt right(roundInt(cx - fx * 8.0 + rx * 8.5), roundInt(cy - fy * 8.0 + ry * 8.5));
        const Pt notch(roundInt(cx - fx * 3.5), roundInt(cy - fy * 3.5));
        out.push_back(makeTri(tip, left, notch));
        out.push_back(makeTri(tip, notch, right));
    }

    // 4. Lower short, thick scrolling compass tape (x 48..124, y 83..107)
    out.push_back(makeQuad(48, 96, 124, 99));   // baseline bar (3 px thick)
    out.push_back(makeQuad(48, 92, 51, 101));   // left end cap
    out.push_back(makeQuad(121, 92, 124, 101)); // right end cap
    out.push_back(makeTri(Pt(86, 99), Pt(80, 107), Pt(92, 107))); // fixed bottom center pointer

    if (hasHeading) {
        const double hdg = normDeg(headingDeg);
        const double halfSpanDeg = 60.0;
        const double tapeHalfW = 34.0;          // inner span x 52..120 (clears end caps)
        const double pxPerDeg = tapeHalfW / halfSpanDeg;
        for (int deg = 0; deg < 360; deg += 15) {
            const double diff = signedAngleDiffDeg((double)deg, hdg);
            if (fabs(diff) > halfSpanDeg - 2.0) continue;
            const int tx = roundInt(cx + diff * pxPerDeg);
            if (deg % 90 == 0) {
                // Bold major cardinal tick (5 px wide)
                out.push_back(makeQuad(tx - 2, 85, tx + 3, 96));
                if (deg == 0) {
                    // Distinct bold T-cap marking North on the compact tape
                    out.push_back(makeQuad(tx - 4, 83, tx + 5, 86));
                }
            } else if (deg % 45 == 0) {
                // Intercardinal tick (4 px wide)
                out.push_back(makeQuad(tx - 2, 88, tx + 2, 96));
            } else {
                // Minor 15 deg tick (2 px wide)
                out.push_back(makeQuad(tx - 1, 91, tx + 1, 96));
            }
        }
    }

    return out;
}

}  // namespace f11hud

#endif  // F11_HUD_IDLE_HPP
