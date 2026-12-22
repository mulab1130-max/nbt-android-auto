// cluster_arrows.hpp - the maneuver arrows nbt_cluster draws into the instrument cluster and the HUD, as polygons.
//
// One design for every display: the shapes are laid out in design units (about 100 high, the car comes in from the
// bottom), then scaled and moved into the display's box, and shrunk when a shape would not fit. Nothing leaves the box:
// before this, a roundabout exit straight ahead ran its arrow head past the top edge of the 6WB's plane (it showed as a
// fork), sharp turns ran out at the bottom, and a turn to the right ended on the distance bar (owner's photos
// 2026-12-13/14; test_cluster_arrows_host.cpp).
//
// No MOST, no files: only geometry, so a PC can test it.
#pragma once
#include <math.h>
#include <stdlib.h>
#include <string>
#include <vector>

namespace carrow {

struct Pt { int x, y; };
struct Poly { int type; std::vector<Pt> p; };        // ImagePolygon 21D: type 2 = line, 3 = filled

// A display's drawing box and look.
struct Style {
    double x0, y0, x1, y1;   // the box every point stays in
    double u;                // area units per design unit
    double sy;               // vertical stretch (the 6WB's plane shows heights about 0.9 as long as widths)
    double shaft;            // half the shaft width, design units
    double head;             // arrow head size, 1 = 24 long and 20 to each side
    bool filled;             // filled arrows (6WA) or outlines (6WB)
};
// 6WB, plane 0x1F (221 x 158, all of it visible). Left and right edges keep the arrow, with its line width of 6, clear
// of the distance bar, which covers the plane from x 193 on down to y 90; the box is centred on the plane's x 116,
// which is the middle of the navigation area.
inline Style style6wb() { Style s = { 50, 8, 182, 148, 1.25, 1.12, 8, 1.0, false }; return s; }
// 6WA, buffers 0x05/0x06: the box BMW's own arrows use there (x 48..124, y 37..107).
inline Style style6wa() { Style s = { 48, 37, 124, 107, 0.70, 1.0, 10, 1.3, true }; return s; }

struct V { double x, y; };
struct Shape { int type; std::vector<V> p; };
typedef std::vector<Shape> Shapes;

const double kPi = 3.14159265358979;
inline V mk(double x, double y) { V v = { x, y }; return v; }
inline V norm(V a) { const double l = sqrt(a.x * a.x + a.y * a.y); return mk(l > 0 ? a.x / l : 0, l > 0 ? a.y / l : 0); }
// from o, len in the direction angDeg: 0 = up (ahead), 90 = right
inline V at(V o, double angDeg, double len) { const double a = angDeg * kPi / 180; return mk(o.x + sin(a) * len, o.y - cos(a) * len); }

// The outline of a thick path that ends in an arrow head. path: the centre line, from the car to the base of the head.
// At a joint the inner side meets in the miter point; the outer side is bevelled when the turn is sharp (car
// 2026-11-08: a 135 degree miter shot far out and drew a big triangle).
inline Shape arrow(const std::vector<V>& path, double half, double headLen, double headHalf, int type) {
    Shape out; out.type = type;
    const size_t n = path.size();
    if (n < 2) return out;
    std::vector<V> sideA, sideB;                         // A = +normal side, B = -normal side
    for (size_t i = 0; i < n; ++i) {
        const V d1 = i > 0 ? norm(mk(path[i].x - path[i - 1].x, path[i].y - path[i - 1].y))
                           : norm(mk(path[1].x - path[0].x, path[1].y - path[0].y));
        const V d2 = i + 1 < n ? norm(mk(path[i + 1].x - path[i].x, path[i + 1].y - path[i].y)) : d1;
        const V n1 = mk(-d1.y, d1.x), n2 = mk(-d2.y, d2.x);
        const double dot = d1.x * d2.x + d1.y * d2.y, cross = d1.x * d2.y - d1.y * d2.x;
        const V m = norm(mk(n1.x + n2.x, n1.y + n2.y));
        double c = m.x * n1.x + m.y * n1.y; if (c < 0.2) c = 0.2;
        const double k = half / c;
        const V mA = mk(path[i].x + m.x * k, path[i].y + m.y * k), mB = mk(path[i].x - m.x * k, path[i].y - m.y * k);
        if (i == 0 || i + 1 == n || dot > 0.5) { sideA.push_back(mA); sideB.push_back(mB); continue; }
        const V a1 = mk(path[i].x + n1.x * half, path[i].y + n1.y * half), a2 = mk(path[i].x + n2.x * half, path[i].y + n2.y * half);
        const V b1 = mk(path[i].x - n1.x * half, path[i].y - n1.y * half), b2 = mk(path[i].x - n2.x * half, path[i].y - n2.y * half);
        if (cross > 0) { sideA.push_back(mA); sideB.push_back(b1); sideB.push_back(b2); }     // B is the outer side
        else { sideA.push_back(a1); sideA.push_back(a2); sideB.push_back(mB); }                // A is the outer side
    }
    const V d = norm(mk(path[n - 1].x - path[n - 2].x, path[n - 1].y - path[n - 2].y)), nn = mk(-d.y, d.x);
    for (size_t i = 0; i < sideA.size(); ++i) out.p.push_back(sideA[i]);
    out.p.push_back(mk(path[n - 1].x + nn.x * headHalf, path[n - 1].y + nn.y * headHalf));
    out.p.push_back(mk(path[n - 1].x + d.x * headLen, path[n - 1].y + d.y * headLen));
    out.p.push_back(mk(path[n - 1].x - nn.x * headHalf, path[n - 1].y - nn.y * headHalf));
    for (size_t i = sideB.size(); i-- > 0;) out.p.push_back(sideB[i]);
    if (type == 2) out.p.push_back(out.p[0]);            // a line is closed by hand; a filled polygon closes itself
    return out;
}
inline Shape line(V a, V b) { Shape s; s.type = 2; s.p.push_back(a); s.p.push_back(b); return s; }

// ---- the shapes, in design units: x 0 = the car's line, y 0 = where the car comes in, y grows downwards ---------------
inline void turn(Shapes& o, const Style& s, double angDeg) {
    const int type = s.filled ? 3 : 2;
    std::vector<V> p; p.push_back(mk(0, 0));
    if (angDeg == 0) { p.push_back(mk(0, -66)); o.push_back(arrow(p, s.shaft, 24 * s.head, 20 * s.head, type)); return; }
    // the sharper the turn, the longer the way to it and the shorter the arm, so every direction fills about the same box
    const double sharp = 1 - cos(angDeg * kPi / 180);            // 0 straight .. 1 at 90 .. 1.7 at 135 degrees
    const V knee = mk(0, -(38 + 14 * sharp));
    p.push_back(knee);
    // past 90 degrees the arm comes back down beside the way in: long enough that its head stays clear of it (at 135
    // degrees the head's inner corner is 5 units away from the way in's edge)
    const double back = 20 * s.head + (s.shaft + 5) * 1.4143;
    p.push_back(at(knee, angDeg, sharp <= 1 ? 30 - 6 * sharp : 24 + (back - 24) * (sharp - 1) / 0.7071));
    o.push_back(arrow(p, s.shaft, 24 * s.head, 20 * s.head, type));
}
inline void uTurn(Shapes& o, const Style& s, bool left) {
    const double d = left ? -1 : 1;                              // the side the car comes back on
    std::vector<V> p;
    p.push_back(mk(-d * 18, 0)); p.push_back(mk(-d * 18, -66)); p.push_back(mk(d * 18, -66)); p.push_back(mk(d * 18, -40));
    o.push_back(arrow(p, s.shaft, 22 * s.head, 19 * s.head, s.filled ? 3 : 2));
}
// exitDeg: where the car leaves, 0 = straight ahead, 90 = to the right, +-180 = back. others: the roundabout's other
// exits as nav.state has them ("90,180,270": 180 - value = their direction), drawn as short stubs so that the exit can be
// counted. clockwise: left-hand traffic.
inline void roundabout(Shapes& o, const Style& s, double exitDeg, const std::string& others, bool clockwise) {
    const double R = 22;
    const V c = mk(0, -(20 + R));
    while (exitDeg > 180) exitDeg -= 360;
    while (exitDeg <= -180) exitDeg += 360;
    // An exit back towards the car would lie on the way in (owner's photo 2026-12-13): it is drawn at 120 degrees at
    // the most. Straight back is on the side the traffic leaves on: the left when it runs counter-clockwise.
    if (fabs(exitDeg) > 179) exitDeg = clockwise ? 120 : -120;
    if (exitDeg > 120) exitDeg = 120;
    if (exitDeg < -120) exitDeg = -120;
    const double in = s.shaft * 0.75;                            // the way in: narrower than an arrow's shaft
    if (s.filled) {
        // the ring as four filled quarter bands: a filled look needs a ring with some width, and a line's width is
        // not known to be settable on the 6WA
        const double t = s.shaft * 0.4;
        for (int q = 0; q < 4; ++q) {
            Shape band; band.type = 3;
            for (int i = 0; i <= 4; ++i) band.p.push_back(at(c, q * 90 + i * 22.5, R + t));
            for (int i = 4; i >= 0; --i) band.p.push_back(at(c, q * 90 + i * 22.5, R - t));
            o.push_back(band);
        }
        Shape stem; stem.type = 3;
        stem.p.push_back(mk(-in, 0)); stem.p.push_back(mk(in, 0)); stem.p.push_back(mk(in, -20)); stem.p.push_back(mk(-in, -20));
        o.push_back(stem);
    } else {
        Shape ring; ring.type = 2;
        for (int i = 0; i <= 16; ++i) ring.p.push_back(at(c, i * 22.5, R));
        o.push_back(ring);
        const double top = c.y + sqrt(R * R - in * in);          // where a line at x = in meets the ring
        o.push_back(line(mk(-in, 0), mk(-in, top)));
        o.push_back(line(mk(in, 0), mk(in, top)));
    }
    for (size_t i = 0; i < others.size();) {
        double d = 180.0 - atof(others.c_str() + i);
        while (d > 180) d -= 360;
        while (d <= -180) d += 360;
        if (fabs(d - exitDeg) > 25 && fabs(d) < 150) o.push_back(line(at(c, d, R), at(c, d, R + 9)));   // not under the arrow, not on the way in
        const size_t e = others.find(',', i);
        if (e == std::string::npos) break;
        i = e + 1;
    }
    std::vector<V> ex; ex.push_back(at(c, exitDeg, R)); ex.push_back(at(c, exitDeg, R + 10));
    o.push_back(arrow(ex, s.shaft * 0.8, 20 * s.head, 16 * s.head, s.filled ? 3 : 2));
}
inline void destination(Shapes& o, const Style& s) {
    if (s.filled) {
        Shape pole; pole.type = 3;
        pole.p.push_back(mk(-14, 0)); pole.p.push_back(mk(-9, 0)); pole.p.push_back(mk(-9, -88)); pole.p.push_back(mk(-14, -88));
        o.push_back(pole);
    } else o.push_back(line(mk(-12, 0), mk(-12, -88)));
    Shape flag; flag.type = 3;
    const double x = s.filled ? -9 : -12;
    flag.p.push_back(mk(x, -88)); flag.p.push_back(mk(x + 44, -71)); flag.p.push_back(mk(x, -54));
    o.push_back(flag);
}

// Android Auto's maneuver numbers (what nav.state carries; CarPlay's are mapped onto them) -> the shapes
inline Shapes shapes(int type, bool hasAngle, long long angle, const std::string& exits, const Style& s) {
    Shapes o;
    switch (type) {
        case 3: case 5: turn(o, s, -45); break;               // keep / slight left
        case 4: case 6: turn(o, s, 45); break;                // keep / slight right
        case 7: turn(o, s, -90); break;                       // turn left
        case 8: turn(o, s, 90); break;                        // turn right
        case 9: turn(o, s, -135); break;                      // sharp left
        case 10: turn(o, s, 135); break;                      // sharp right
        case 11: uTurn(o, s, true); break;
        case 12: uTurn(o, s, false); break;
        case 13: case 15: case 17: case 19: case 21: case 23: case 25: case 27: turn(o, s, -35); break;   // ramps, fork, merge left
        case 14: case 16: case 18: case 20: case 22: case 24: case 26: case 28: turn(o, s, 35); break;    // ... right
        case 29: case 30: case 31: case 32: case 33: case 34: case 35: case 43: case 44: case 45: case 46: {
            // counter-clockwise (right-hand traffic): the exit angle is counted counter-clockwise from the way in
            const bool cw = type == 32 || type == 33 || type == 43 || type == 44;
            const double exitDeg = !hasAngle ? 0.0 : cw ? (double)angle - 180.0 : 180.0 - (double)angle;
            roundabout(o, s, exitDeg, exits, cw);
            break;
        }
        case 39: case 40: case 41: case 42: destination(o, s); break;
        default: turn(o, s, 0); break;                        // straight, depart, name change, unknown
    }
    return o;
}

// Design units -> the display's box: scaled by the style, the foot on the box's lower edge, the whole drawing centred
// between left and right, made smaller when it is still wider or higher than the box.
inline std::vector<Poly> place(const Shapes& in, const Style& s) {
    std::vector<Poly> out;
    double ax = 1e9, ay = 1e9, bx = -1e9, by = -1e9;
    for (size_t i = 0; i < in.size(); ++i)
        for (size_t k = 0; k < in[i].p.size(); ++k) {
            const double x = in[i].p[k].x * s.u, y = in[i].p[k].y * s.u * s.sy;
            if (x < ax) ax = x;
            if (x > bx) bx = x;
            if (y < ay) ay = y;
            if (y > by) by = y;
        }
    if (bx < ax) return out;
    double f = 1;
    if (bx - ax > s.x1 - s.x0) f = (s.x1 - s.x0) / (bx - ax);
    if ((by - ay) * f > s.y1 - s.y0) f = (s.y1 - s.y0) / (by - ay);
    const double dx = (s.x0 + s.x1) / 2 - (ax + bx) / 2 * f, dy = s.y1 - by * f;
    for (size_t i = 0; i < in.size(); ++i) {
        Poly q; q.type = in[i].type;
        for (size_t k = 0; k < in[i].p.size(); ++k) {
            Pt p;
            p.x = (int)floor(in[i].p[k].x * s.u * f + dx + 0.5);
            p.y = (int)floor(in[i].p[k].y * s.u * s.sy * f + dy + 0.5);
            if (p.x < (int)s.x0) p.x = (int)s.x0;             // rounding only: the fit above already holds
            if (p.x > (int)s.x1) p.x = (int)s.x1;
            if (p.y < (int)s.y0) p.y = (int)s.y0;
            if (p.y > (int)s.y1) p.y = (int)s.y1;
            q.p.push_back(p);
        }
        out.push_back(q);
    }
    return out;
}
inline std::vector<Poly> maneuver(int type, bool hasAngle, long long angle, const std::string& exits, const Style& s) {
    return place(shapes(type, hasAngle, angle, exits, s), s);
}

// The distance bar next to the arrow (PotentiometerSetValue, 0..255): a countdown to the maneuver. It appears full
// kBarFrom metres before it and is empty there; further out there is no bar (-1), the number alone says how far.
// Until 2026-12-14 it ran over the last kilometre: a fifth full at 200 m and all but empty for the whole approach,
// which told the driver nothing (owner).
const int kBarFrom = 300;
inline int barValue(long long distM) {
    if (distM < 0 || distM > kBarFrom) return -1;
    return (int)(distM * 255 / kBarFrom);
}

// ---- 3D perspective filled arrows for F11 6WA+HUD (MOST 21D type 3, <=40 verts/poly) --------------------------------
enum PolyRole {
    kRoleMain = 0,
    kRoleDim = 1
};

struct Poly3D {
    int type;
    PolyRole role;
    std::vector<Pt> p;
};

struct Shape3D {
    PolyRole role;
    std::vector<V> p;
};

typedef std::vector<Shape3D> Shapes3D;

inline bool isRampOrFork(int type) {
    return type >= 13 && type <= 28;
}

inline bool isInversionEligible(int type) {
    return (type >= 3 && type <= 35) || (type >= 43 && type <= 46);
}

// City turn <= 150 m, highway or ramp/fork <= 350 m; Straight and Destination never invert.
inline bool shouldInvertColor(int type, long long distM, bool isHighway) {
    if (!isInversionEligible(type) || distM < 0) return false;
    const long long thresh = (isHighway || isRampOrFork(type)) ? 350 : 150;
    return distM <= thresh;
}

inline V project3d(double u, double v) {
    const double z = v / 100.0;
    double d = 1.0 + 1.25 * z;
    if (d < 0.45) d = 0.45;
    const double scale = 1.0 / d;
    const double yp = (z / d) * 190.0;
    return mk(u * scale, -yp);
}

inline void bezierQuad(V p0, V p1, V p2, int segs, std::vector<V>& out, bool skipFirst) {
    for (int i = skipFirst ? 1 : 0; i <= segs; ++i) {
        const double t = (double)i / (double)segs;
        const double mt = 1.0 - t;
        out.push_back(mk(
            mt * mt * p0.x + 2.0 * mt * t * p1.x + t * t * p2.x,
            mt * mt * p0.y + 2.0 * mt * t * p1.y + t * t * p2.y));
    }
}

inline Shape3D makeShape3D(PolyRole role, const std::vector<V>& pts) {
    Shape3D s;
    s.role = role;
    s.p = pts;
    return s;
}

// Single closed simple polygon along a road-plane polyline (+y UP), ending in an arrowhead.
// Uses clamped miter normals (c >= 0.45) to keep corners smooth and avoid self-intersections.
inline std::vector<V> ribbonArrowPoly2d(const std::vector<V>& path, double halfW, double headLen, double headHalf) {
    std::vector<V> out;
    const size_t n = path.size();
    if (n < 2) return out;
    std::vector<V> left, right;
    left.reserve(n);
    right.reserve(n);
    for (size_t i = 0; i < n; ++i) {
        const V d1 = (i == 0)
            ? norm(mk(path[1].x - path[0].x, path[1].y - path[0].y))
            : norm(mk(path[i].x - path[i - 1].x, path[i].y - path[i - 1].y));
        const V d2 = (i + 1 < n)
            ? norm(mk(path[i + 1].x - path[i].x, path[i + 1].y - path[i].y))
            : d1;
        const V n1 = mk(-d1.y, d1.x);
        const V n2 = mk(-d2.y, d2.x);
        const V m = norm(mk(n1.x + n2.x, n1.y + n2.y));
        double c = m.x * n1.x + m.y * n1.y;
        if (c < 0.45) c = 0.45;
        const double k = halfW / c;
        left.push_back(mk(path[i].x + m.x * k, path[i].y + m.y * k));
        right.push_back(mk(path[i].x - m.x * k, path[i].y - m.y * k));
    }
    const V d = norm(mk(path[n - 1].x - path[n - 2].x, path[n - 1].y - path[n - 2].y));
    const V nn = mk(-d.y, d.x);
    const V base = path[n - 1];
    out.reserve(n * 2 + 3);
    for (size_t i = 0; i < n; ++i) out.push_back(left[i]);
    out.push_back(mk(base.x + nn.x * headHalf, base.y + nn.y * headHalf));
    out.push_back(mk(base.x + d.x * headLen, base.y + d.y * headLen));
    out.push_back(mk(base.x - nn.x * headHalf, base.y - nn.y * headHalf));
    for (size_t i = n; i-- > 0;) out.push_back(right[i]);
    return out;
}

inline void straight3d(Shapes3D& o) {
    std::vector<V> path;
    path.push_back(mk(0.0, 0.0));
    path.push_back(mk(0.0, 70.0));
    o.push_back(makeShape3D(kRoleMain, ribbonArrowPoly2d(path, 13.5, 38.0, 32.0)));
}

inline void slightTurn3d(Shapes3D& o, double side) {
    std::vector<V> path;
    path.push_back(mk(0.0, 0.0));
    path.push_back(mk(0.0, 34.0));
    bezierQuad(mk(0.0, 34.0), mk(0.0, 58.0), mk(side * 28.0, 82.0), 10, path, true);
    o.push_back(makeShape3D(kRoleMain, ribbonArrowPoly2d(path, 13.0, 36.0, 30.0)));
}

inline void turn90_3d(Shapes3D& o, double side) {
    std::vector<V> path;
    path.push_back(mk(-side * 16.0, 0.0));
    path.push_back(mk(-side * 16.0, 48.0));
    bezierQuad(mk(-side * 16.0, 48.0), mk(-side * 16.0, 76.0), mk(side * 12.0, 76.0), 10, path, true);
    path.push_back(mk(side * 34.0, 76.0));
    o.push_back(makeShape3D(kRoleMain, ribbonArrowPoly2d(path, 12.8, 35.0, 30.0)));
}

inline void sharpTurn3d(Shapes3D& o, double side) {
    std::vector<V> path;
    path.push_back(mk(-side * 18.0, 0.0));
    path.push_back(mk(-side * 18.0, 50.0));
    bezierQuad(mk(-side * 18.0, 50.0), mk(-side * 18.0, 98.0), mk(side * 18.0, 68.0), 12, path, true);
    path.push_back(mk(side * 28.0, 52.0));
    o.push_back(makeShape3D(kRoleMain, ribbonArrowPoly2d(path, 11.2, 32.0, 27.0)));
}

// 14-segment semicircular arch: 19 path pts -> 37 verts (<= 40 MOST host-test cap).
inline void uTurn3d(Shapes3D& o, double side) {
    const double cy = 62.0;
    const double R = 23.0;
    const double entryX = -side * R;
    const double exitX = side * R;
    std::vector<V> path;
    path.push_back(mk(entryX, 0.0));
    path.push_back(mk(entryX, cy));
    const int segs = 14;
    for (int i = 1; i <= segs; ++i) {
        const double frac = (double)i / (double)segs;
        const double ang = (side > 0.0) ? (kPi * (1.0 - frac)) : (kPi * frac);
        path.push_back(mk(R * cos(ang), cy + R * sin(ang)));
    }
    path.push_back(mk(exitX, 44.0));
    o.push_back(makeShape3D(kRoleMain, ribbonArrowPoly2d(path, 11.2, 31.0, 26.5)));
}

// Two-tone fork/ramp/keep: dim straight branch '|' first, active branching arrow on top.
inline void fork3d(Shapes3D& o, double side) {
    const double sU = -side * 10.0;
    std::vector<V> straightPath;
    straightPath.push_back(mk(sU, 0.0));
    straightPath.push_back(mk(sU, 88.0));
    o.push_back(makeShape3D(kRoleDim, ribbonArrowPoly2d(straightPath, 10.0, 28.0, 22.0)));

    std::vector<V> activePath;
    activePath.push_back(mk(sU, 0.0));
    activePath.push_back(mk(sU, 26.0));
    bezierQuad(mk(sU, 26.0), mk(sU, 52.0), mk(side * 30.0, 78.0), 10, activePath, true);
    o.push_back(makeShape3D(kRoleMain, ribbonArrowPoly2d(activePath, 12.2, 33.0, 28.0)));
}

inline V rdbtPtAt(double cy, double deg, double rad) {
    const double a = deg * kPi / 180.0;
    return mk(sin(a) * rad, cy + cos(a) * rad);
}

inline std::vector<V> rdbtArcBand(double cy, double R, double halfRing, double degStart, double degEnd, int segs) {
    std::vector<V> pts;
    pts.reserve((size_t)(segs + 1) * 2);
    for (int i = 0; i <= segs; ++i) {
        const double d = degStart + (degEnd - degStart) * ((double)i / (double)segs);
        pts.push_back(rdbtPtAt(cy, d, R + halfRing));
    }
    for (int i = segs; i >= 0; --i) {
        const double d = degStart + (degEnd - degStart) * ((double)i / (double)segs);
        pts.push_back(rdbtPtAt(cy, d, R - halfRing));
    }
    return pts;
}

// Two-tone 24-segment perspective roundabout (dim ring first, active stem + arc + exit on top).
// Clockwise (left-hand traffic) mirrors the counter-clockwise geometry across u = 0.
inline void roundabout3d(Shapes3D& o, double exitDeg, bool clockwise) {
    const double cy = 62.0;
    const double R = 26.0;
    const double halfRing = 9.0;
    const double stemHw = 9.0;
    Shapes3D tmp;

    double ex = clockwise ? -exitDeg : exitDeg;
    while (ex > 180.0) ex -= 360.0;
    while (ex <= -180.0) ex += 360.0;

    // 1) Full dimmed ring: 4 quarter-bands x 6 segs = 24-seg ellipse (14 verts each)
    for (int q = 0; q < 4; ++q) {
        tmp.push_back(makeShape3D(kRoleDim, rdbtArcBand(cy, R, halfRing, q * 90.0, (q + 1) * 90.0, 6)));
    }

    // 2) Active entry stem + smooth bottom-right join into CCW arc
    const double yBot = cy - R - halfRing;
    const double yIn = cy - R + halfRing;
    std::vector<V> stem;
    stem.push_back(mk(-stemHw, 0.0));
    stem.push_back(mk(stemHw, 0.0));
    stem.push_back(mk(stemHw, yBot));
    stem.push_back(rdbtPtAt(cy, 162.0, R + halfRing));
    stem.push_back(mk(0.0, yIn * 0.99));
    stem.push_back(mk(-stemHw, yIn * 0.99));
    tmp.push_back(makeShape3D(kRoleMain, stem));

    // 3) Active CCW arc (180 -> 90 -> 0 -> -90 -> -138)
    const double target = (fabs(ex) >= 170.0) ? -138.0 : ex;
    double sweep = 180.0 - target;
    if (sweep < 0.0) sweep += 360.0;
    int totalSegs = (int)ceil(sweep / 15.0);
    if (totalSegs < 6) totalSegs = 6;
    if (totalSegs <= 12) {
        tmp.push_back(makeShape3D(kRoleMain, rdbtArcBand(cy, R, halfRing, 180.0, 180.0 - sweep, totalSegs)));
    } else {
        const double mid = 180.0 - sweep * 0.5;
        const int s1 = totalSegs / 2;
        const int s2 = totalSegs - s1;
        tmp.push_back(makeShape3D(kRoleMain, rdbtArcBand(cy, R, halfRing, 180.0, mid, s1)));
        tmp.push_back(makeShape3D(kRoleMain, rdbtArcBand(cy, R, halfRing, mid, 180.0 - sweep, s2)));
    }

    // 4) Exit arrow emerging cleanly off the ring at target angle
    std::vector<V> stub;
    stub.push_back(rdbtPtAt(cy, target, R - 4.0));
    stub.push_back(rdbtPtAt(cy, target, R + 13.0));
    tmp.push_back(makeShape3D(kRoleMain, ribbonArrowPoly2d(stub, 8.6, 28.0, 23.0)));

    for (size_t i = 0; i < tmp.size(); ++i) {
        if (clockwise) {
            for (size_t k = 0; k < tmp[i].p.size(); ++k) tmp[i].p[k].x = -tmp[i].p[k].x;
        }
        o.push_back(tmp[i]);
    }
}

inline void destination3d(Shapes3D& o) {
    std::vector<V> base;
    base.push_back(mk(-30.0, 0.0));
    base.push_back(mk(0.0, 0.0));
    base.push_back(mk(-3.0, 8.0));
    base.push_back(mk(-27.0, 8.0));
    o.push_back(makeShape3D(kRoleDim, base));

    std::vector<V> pole;
    pole.push_back(mk(-20.0, 2.0));
    pole.push_back(mk(-11.0, 2.0));
    pole.push_back(mk(-11.0, 98.0));
    pole.push_back(mk(-20.0, 98.0));
    o.push_back(makeShape3D(kRoleMain, pole));

    std::vector<V> flag;
    bezierQuad(mk(-11.0, 96.0), mk(14.0, 90.0), mk(48.0, 71.0), 4, flag, false);
    bezierQuad(mk(48.0, 67.0), mk(14.0, 56.0), mk(-11.0, 52.0), 4, flag, false);
    o.push_back(makeShape3D(kRoleMain, flag));
}

inline Shapes3D shapes3d(int type, bool hasAngle, long long angle) {
    Shapes3D o;
    switch (type) {
        case 3: fork3d(o, -1.0); break;                       // keep left (two-tone)
        case 4: fork3d(o, 1.0); break;                        // keep right (two-tone)
        case 5: slightTurn3d(o, -1.0); break;                 // slight left
        case 6: slightTurn3d(o, 1.0); break;                  // slight right
        case 7: turn90_3d(o, -1.0); break;                    // turn left
        case 8: turn90_3d(o, 1.0); break;                     // turn right
        case 9: sharpTurn3d(o, -1.0); break;                  // sharp left
        case 10: sharpTurn3d(o, 1.0); break;                  // sharp right
        case 11: uTurn3d(o, -1.0); break;                     // U-turn left
        case 12: uTurn3d(o, 1.0); break;                      // U-turn right
        case 13: case 15: case 17: case 19: case 21: case 23: case 25: case 27: fork3d(o, -1.0); break;
        case 14: case 16: case 18: case 20: case 22: case 24: case 26: case 28: fork3d(o, 1.0); break;
        case 29: case 30: case 31: case 32: case 33: case 34: case 35: case 43: case 44: case 45: case 46: {
            const bool cw = type == 32 || type == 33 || type == 43 || type == 44;
            const double exitDeg = !hasAngle ? 0.0 : cw ? (double)angle - 180.0 : 180.0 - (double)angle;
            roundabout3d(o, exitDeg, cw);
            break;
        }
        case 39: case 40: case 41: case 42: destination3d(o); break;
        default: straight3d(o); break;
    }
    return o;
}

inline std::vector<Poly3D> place3d(const Shapes3D& in, const Style& s) {
    std::vector<Poly3D> out;
    Shapes3D proj;
    proj.reserve(in.size());
    double ax = 1e9, ay = 1e9, bx = -1e9, by = -1e9;
    for (size_t i = 0; i < in.size(); ++i) {
        Shape3D ps;
        ps.role = in[i].role;
        ps.p.reserve(in[i].p.size());
        for (size_t k = 0; k < in[i].p.size(); ++k) {
            const V v = project3d(in[i].p[k].x, in[i].p[k].y);
            if (v.x < ax) ax = v.x;
            if (v.x > bx) bx = v.x;
            if (v.y < ay) ay = v.y;
            if (v.y > by) by = v.y;
            ps.p.push_back(v);
        }
        proj.push_back(ps);
    }
    if (bx < ax) return out;
    const double pad = 2.0;
    const double kExtrudeY = 4.0;
    const double tw = (s.x1 - s.x0) - 2.0 * pad;
    const double th = (s.y1 - s.y0) - 2.0 * pad - kExtrudeY;
    const double bw = (bx - ax) > 1e-6 ? (bx - ax) : 1e-6;
    const double bh = (by - ay) > 1e-6 ? (by - ay) : 1e-6;
    const double fx = tw / bw;
    const double fy = th / bh;
    const double sc = fx < fy ? fx : fy;
    const double dx = (s.x0 + s.x1) * 0.5 - (ax + bx) * 0.5 * sc;
    const double dy = (s.y1 - pad - kExtrudeY) - by * sc;
    out.reserve(proj.size() * 2);
    // Strict kRoleDim-before-kRoleMain order:
    // 1) Original dim shapes shifted down (+kExtrudeY) to the road surface level.
    for (size_t i = 0; i < proj.size(); ++i) {
        if (proj[i].role != kRoleDim) continue;
        Poly3D q;
        q.type = 3;
        q.role = kRoleDim;
        q.p.reserve(proj[i].p.size());
        for (size_t k = 0; k < proj[i].p.size(); ++k) {
            Pt pt;
            pt.x = (int)floor(proj[i].p[k].x * sc + dx + 0.5);
            pt.y = (int)floor(proj[i].p[k].y * sc + dy + kExtrudeY + 0.5);
            if (pt.x < (int)s.x0) pt.x = (int)s.x0;
            if (pt.x > (int)s.x1) pt.x = (int)s.x1;
            if (pt.y < (int)s.y0) pt.y = (int)s.y0;
            if (pt.y > (int)s.y1) pt.y = (int)s.y1;
            q.p.push_back(pt);
        }
        out.push_back(q);
    }
    // 2) Extruded 3D slab underside for main shapes shifted down (+kExtrudeY), vertical only for exact mirror symmetry.
    for (size_t i = 0; i < proj.size(); ++i) {
        if (proj[i].role != kRoleMain) continue;
        Poly3D q;
        q.type = 3;
        q.role = kRoleDim;
        q.p.reserve(proj[i].p.size());
        for (size_t k = 0; k < proj[i].p.size(); ++k) {
            Pt pt;
            pt.x = (int)floor(proj[i].p[k].x * sc + dx + 0.5);
            pt.y = (int)floor(proj[i].p[k].y * sc + dy + kExtrudeY + 0.5);
            if (pt.x < (int)s.x0) pt.x = (int)s.x0;
            if (pt.x > (int)s.x1) pt.x = (int)s.x1;
            if (pt.y < (int)s.y0) pt.y = (int)s.y0;
            if (pt.y > (int)s.y1) pt.y = (int)s.y1;
            q.p.push_back(pt);
        }
        out.push_back(q);
    }
    // 3) Top surface of main shapes (+0 shift).
    for (size_t i = 0; i < proj.size(); ++i) {
        if (proj[i].role != kRoleMain) continue;
        Poly3D q;
        q.type = 3;
        q.role = kRoleMain;
        q.p.reserve(proj[i].p.size());
        for (size_t k = 0; k < proj[i].p.size(); ++k) {
            Pt pt;
            pt.x = (int)floor(proj[i].p[k].x * sc + dx + 0.5);
            pt.y = (int)floor(proj[i].p[k].y * sc + dy + 0.5);
            if (pt.x < (int)s.x0) pt.x = (int)s.x0;
            if (pt.x > (int)s.x1) pt.x = (int)s.x1;
            if (pt.y < (int)s.y0) pt.y = (int)s.y0;
            if (pt.y > (int)s.y1) pt.y = (int)s.y1;
            q.p.push_back(pt);
        }
        out.push_back(q);
    }
    return out;
}

inline std::vector<Poly3D> maneuver3d(int type, bool hasAngle, long long angle, const Style& s) {
    return place3d(shapes3d(type, hasAngle, angle), s);
}

}  // namespace carrow
