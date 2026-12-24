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
    bool isGround;
    Shape3D() : role(kRoleMain), isGround(true) {}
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

// Unified true projective ground-plane homography (+u right, +v forward along road).
// Because d > 0 everywhere on the visible road, every convex quad/tri remains strictly convex
// and the arrowhead lies flat on the road plane together with the shaft and curved elbow.
const double kSlabHeight3d = 6.5;

inline V projectGround3d(double u, double v) {
    const double z = v / 100.0;
    double d = 1.0 + 1.35 * z;
    if (d < 0.45) d = 0.45;
    return mk(u / d, -(1.25 * v) / d);
}

inline V projectGroundShadow3d(double u, double v, double h) {
    const double z = v / 100.0;
    double d = 1.0 + 1.35 * z;
    if (d < 0.45) d = 0.45;
    return mk(u / d, -(1.25 * v) / d + h / d);
}

// Pure convex triangle/quad helpers for flat road-plane 3D arrows (+u right, +v forward).
inline Shape3D makeTri3D(PolyRole role, V a, V b, V c, bool isGround = true) {
    Shape3D s;
    s.role = role;
    s.isGround = isGround;
    s.p.push_back(a);
    s.p.push_back(b);
    s.p.push_back(c);
    return s;
}

inline Shape3D makeQuad3D(PolyRole role, V a, V b, V c, V d, bool isGround = true) {
    Shape3D s;
    s.role = role;
    s.isGround = isGround;
    s.p.push_back(a);
    s.p.push_back(b);
    s.p.push_back(c);
    s.p.push_back(d);
    return s;
}

inline void appendArrowHead3D(Shapes3D& o, PolyRole role, V base, V dir, double len, double halfW) {
    const V d = norm(dir);
    const V nn = mk(-d.y, d.x);
    o.push_back(makeTri3D(
        role,
        mk(base.x + nn.x * halfW, base.y + nn.y * halfW),
        mk(base.x - nn.x * halfW, base.y - nn.y * halfW),
        mk(base.x + d.x * len, base.y + d.y * len),
        true));
}

inline void appendArcQuads3D(Shapes3D& o, PolyRole role, double cx, double cy,
                             double rOut, double rIn, double th0, double th1, int segs) {
    for (int i = 0; i < segs; ++i) {
        const double t0 = (double)i / (double)segs;
        const double t1 = (double)(i + 1) / (double)segs;
        const double a0 = th0 + (th1 - th0) * t0;
        const double a1 = th0 + (th1 - th0) * t1;
        o.push_back(makeQuad3D(
            role,
            mk(cx + rOut * cos(a0), cy + rOut * sin(a0)),
            mk(cx + rOut * cos(a1), cy + rOut * sin(a1)),
            mk(cx + rIn * cos(a1), cy + rIn * sin(a1)),
            mk(cx + rIn * cos(a0), cy + rIn * sin(a0)),
            true));
    }
}

inline void mirrorShapesX(Shapes3D& o) {
    for (size_t i = 0; i < o.size(); ++i) {
        std::vector<V>& pts = o[i].p;
        for (size_t k = 0; k < pts.size(); ++k) pts[k].x = -pts[k].x;
        for (size_t k = 0; k < pts.size() / 2; ++k) {
            const V tmp = pts[k];
            pts[k] = pts[pts.size() - 1 - k];
            pts[pts.size() - 1 - k] = tmp;
        }
    }
}

inline void straight3d(Shapes3D& o) {
    o.push_back(makeQuad3D(kRoleMain, mk(-16.0, 0.0), mk(16.0, 0.0), mk(16.0, 86.0), mk(-16.0, 86.0)));
    o.push_back(makeTri3D(kRoleMain, mk(-40.0, 82.0), mk(40.0, 82.0), mk(0.0, 152.0)));
}

// Designed for right slight turn (side > 0), mirrored across u = 0 for left.
inline void slightTurn3d(Shapes3D& o, double side) {
    Shapes3D t;
    t.push_back(makeQuad3D(kRoleMain, mk(-18.0, 0.0), mk(12.0, 0.0), mk(12.0, 38.0), mk(-18.0, 38.0)));
    const double cx = 72.0, cy = 38.0, rOut = 90.0, rIn = 60.0;
    const double sweep = 36.0 * kPi / 180.0;
    const double th1 = kPi - sweep;
    appendArcQuads3D(t, kRoleMain, cx, cy, rOut, rIn, kPi, th1, 4);
    const V d = mk(sin(sweep), cos(sweep));
    const V nn = mk(-d.y, d.x);
    const V pOut = mk(cx + rOut * cos(th1), cy + rOut * sin(th1));
    const V pIn = mk(cx + rIn * cos(th1), cy + rIn * sin(th1));
    const V mid = mk((pOut.x + pIn.x) * 0.5, (pOut.y + pIn.y) * 0.5);
    const double hw = 15.0;
    const V pBack = mk(mid.x - d.x * 2.0, mid.y - d.y * 2.0);
    const V pEnd = mk(mid.x + d.x * 12.0, mid.y + d.y * 12.0);
    t.push_back(makeQuad3D(
        kRoleMain,
        mk(pBack.x + nn.x * hw, pBack.y + nn.y * hw),
        mk(pBack.x - nn.x * hw, pBack.y - nn.y * hw),
        mk(pEnd.x - nn.x * hw, pEnd.y - nn.y * hw),
        mk(pEnd.x + nn.x * hw, pEnd.y + nn.y * hw)));
    appendArrowHead3D(t, kRoleMain, mk(pEnd.x - d.x * 2.0, pEnd.y - d.y * 2.0), d, 56.0, 32.0);
    if (side < 0.0) mirrorShapesX(t);
    o.insert(o.end(), t.begin(), t.end());
}

// Smooth curved ground-plane 90-deg arrow (6-quad arc + flat road-plane arrowhead).
// Designed for left turn (side < 0), mirrored across u = 0 for right turn (side > 0).
inline void turn90_3d(Shapes3D& o, double side) {
    Shapes3D t;
    t.push_back(makeQuad3D(kRoleMain, mk(8.0, 0.0), mk(38.0, 0.0), mk(38.0, 64.0), mk(8.0, 64.0)));
    appendArcQuads3D(t, kRoleMain, -10.0, 64.0, 48.0, 18.0, 0.0, kPi * 0.5, 6);
    t.push_back(makeQuad3D(kRoleMain, mk(-24.0, 82.0), mk(-10.0, 82.0), mk(-10.0, 112.0), mk(-24.0, 112.0)));
    t.push_back(makeTri3D(kRoleMain, mk(-21.0, 65.0), mk(-21.0, 129.0), mk(-82.0, 97.0)));
    if (side > 0.0) mirrorShapesX(t);
    o.insert(o.end(), t.begin(), t.end());
}

// Designed for right sharp turn (side > 0), mirrored across u = 0 for left.
inline void sharpTurn3d(Shapes3D& o, double side) {
    Shapes3D t;
    t.push_back(makeQuad3D(kRoleMain, mk(-34.0, 0.0), mk(-6.0, 0.0), mk(-6.0, 64.0), mk(-34.0, 64.0)));
    const double cx = 10.0, cy = 64.0, rOut = 44.0, rIn = 16.0;
    const double sweep = 135.0 * kPi / 180.0;
    const double th1 = kPi - sweep;
    appendArcQuads3D(t, kRoleMain, cx, cy, rOut, rIn, kPi, th1, 7);
    const V d = mk(sin(sweep), cos(sweep));
    const V nn = mk(-d.y, d.x);
    const V pOut = mk(cx + rOut * cos(th1), cy + rOut * sin(th1));
    const V pIn = mk(cx + rIn * cos(th1), cy + rIn * sin(th1));
    const V mid = mk((pOut.x + pIn.x) * 0.5, (pOut.y + pIn.y) * 0.5);
    const double hw = 14.0;
    const V pBack = mk(mid.x - d.x * 2.0, mid.y - d.y * 2.0);
    const V pEnd = mk(mid.x + d.x * 12.0, mid.y + d.y * 12.0);
    t.push_back(makeQuad3D(
        kRoleMain,
        mk(pBack.x + nn.x * hw, pBack.y + nn.y * hw),
        mk(pBack.x - nn.x * hw, pBack.y - nn.y * hw),
        mk(pEnd.x - nn.x * hw, pEnd.y - nn.y * hw),
        mk(pEnd.x + nn.x * hw, pEnd.y + nn.y * hw)));
    appendArrowHead3D(t, kRoleMain, mk(pEnd.x - d.x * 2.0, pEnd.y - d.y * 2.0), d, 46.0, 28.0);
    if (side < 0.0) mirrorShapesX(t);
    o.insert(o.end(), t.begin(), t.end());
}

// Smooth 8-quad semicircular U-turn on the flat road plane.
// Designed for right U-turn (side > 0), mirrored across u = 0 for left.
inline void uTurn3d(Shapes3D& o, double side) {
    Shapes3D t;
    t.push_back(makeQuad3D(kRoleMain, mk(-42.0, 0.0), mk(-16.0, 0.0), mk(-16.0, 66.0), mk(-42.0, 66.0)));
    appendArcQuads3D(t, kRoleMain, 0.0, 66.0, 42.0, 16.0, kPi, 0.0, 8);
    t.push_back(makeQuad3D(kRoleMain, mk(16.0, 67.0), mk(42.0, 67.0), mk(42.0, 40.0), mk(16.0, 40.0)));
    t.push_back(makeTri3D(kRoleMain, mk(4.0, 43.0), mk(54.0, 43.0), mk(29.0, 8.0)));
    if (side < 0.0) mirrorShapesX(t);
    o.insert(o.end(), t.begin(), t.end());
}

// Two-tone fork/ramp/keep: dim straight branch + smooth active curving branch on the road plane.
// Designed for right branch (side > 0), mirrored across u = 0 for left.
inline void fork3d(Shapes3D& o, double side) {
    Shapes3D t;
    // Keep the shared foot and separate the arrowheads above the split after projection.
    t.push_back(makeQuad3D(kRoleDim, mk(-22.0, 0.0), mk(-2.0, 0.0), mk(-14.0, 92.0), mk(-34.0, 92.0)));
    t.push_back(makeTri3D(kRoleDim, mk(-46.0, 88.0), mk(-2.0, 88.0), mk(-24.0, 140.0)));
    const double cx = 62.0, cy = 20.0, rOut = 84.0, rIn = 56.0;
    t.push_back(makeQuad3D(kRoleMain, mk(-22.0, 0.0), mk(6.0, 0.0), mk(6.0, cy), mk(-22.0, cy)));
    const double sweep = 66.0 * kPi / 180.0;
    const double th1 = kPi - sweep;
    appendArcQuads3D(t, kRoleMain, cx, cy, rOut, rIn, kPi, th1, 5);
    const V d = mk(sin(sweep), cos(sweep));
    const V nn = mk(-d.y, d.x);
    const V pOut = mk(cx + rOut * cos(th1), cy + rOut * sin(th1));
    const V pIn = mk(cx + rIn * cos(th1), cy + rIn * sin(th1));
    const V mid = mk((pOut.x + pIn.x) * 0.5, (pOut.y + pIn.y) * 0.5);
    const double hw = 14.0;
    const V pBack = mk(mid.x - d.x * 2.0, mid.y - d.y * 2.0);
    const V pEnd = mk(mid.x + d.x * 12.0, mid.y + d.y * 12.0);
    t.push_back(makeQuad3D(
        kRoleMain,
        mk(pBack.x + nn.x * hw, pBack.y + nn.y * hw),
        mk(pBack.x - nn.x * hw, pBack.y - nn.y * hw),
        mk(pEnd.x - nn.x * hw, pEnd.y - nn.y * hw),
        mk(pEnd.x + nn.x * hw, pEnd.y + nn.y * hw)));
    appendArrowHead3D(t, kRoleMain, mk(pEnd.x - d.x * 2.0, pEnd.y - d.y * 2.0), d, 54.0, 30.0);
    if (side < 0.0) mirrorShapesX(t);
    o.insert(o.end(), t.begin(), t.end());
}

inline V rdbtRoadPt(double cy, double deg, double r) {
    const double a = deg * kPi / 180.0;
    return mk(sin(a) * r, cy + cos(a) * r);
}

// True circular roundabout ring and exit arrowhead on the flat road plane (convex 3/4-vert only).
inline void roundabout3d(Shapes3D& o, double exitDeg, bool clockwise) {
    const double cy = 88.0;
    const double R = 46.0;
    const double hw = 11.0;
    Shapes3D tmp;

    double ex = clockwise ? -exitDeg : exitDeg;
    while (ex > 180.0) ex -= 360.0;
    while (ex <= -180.0) ex += 360.0;

    // 1) Full dimmed circular road-plane ring: 12 convex 4-vert quads (30 deg each)
    for (int q = 0; q < 12; ++q) {
        const double d0 = q * 30.0;
        const double d1 = (q + 1) * 30.0;
        tmp.push_back(makeQuad3D(
            kRoleDim,
            rdbtRoadPt(cy, d0, R + hw),
            rdbtRoadPt(cy, d1, R + hw),
            rdbtRoadPt(cy, d1, R - hw),
            rdbtRoadPt(cy, d0, R - hw)));
    }

    // 2) Active entry road quad
    tmp.push_back(makeQuad3D(kRoleMain, mk(-14.0, 0.0), mk(14.0, 0.0), mk(14.0, 46.0), mk(-14.0, 46.0)));

    // 3) Active CCW arc (180 -> target) split into convex 4-vert quads
    const double target = (fabs(ex) >= 170.0) ? -138.0 : ex;
    double sweep = 180.0 - target;
    if (sweep < 0.0) sweep += 360.0;
    int nSegs = (int)ceil(sweep / 25.0);
    if (nSegs < 4) nSegs = 4;
    for (int i = 0; i < nSegs; ++i) {
        const double d0 = 180.0 - sweep * ((double)i / (double)nSegs);
        const double d1 = 180.0 - sweep * ((double)(i + 1) / (double)nSegs);
        tmp.push_back(makeQuad3D(
            kRoleMain,
            rdbtRoadPt(cy, d0, R + hw),
            rdbtRoadPt(cy, d1, R + hw),
            rdbtRoadPt(cy, d1, R - hw),
            rdbtRoadPt(cy, d0, R - hw)));
    }

    // 4) Exit neck quad + flat road-plane arrowhead triangle pointing radially outward
    const V dir = norm(rdbtRoadPt(0.0, target, 1.0));
    const V nn = mk(-dir.y, dir.x);
    const V p0 = rdbtRoadPt(cy, target, R - 4.0);
    const V p1 = rdbtRoadPt(cy, target, R + hw + 10.0);
    tmp.push_back(makeQuad3D(
        kRoleMain,
        mk(p0.x + nn.x * hw, p0.y + nn.y * hw),
        mk(p0.x - nn.x * hw, p0.y - nn.y * hw),
        mk(p1.x - nn.x * hw, p1.y - nn.y * hw),
        mk(p1.x + nn.x * hw, p1.y + nn.y * hw)));
    appendArrowHead3D(tmp, kRoleMain, p1, dir, 44.0, 26.0);

    if (clockwise) mirrorShapesX(tmp);
    o.insert(o.end(), tmp.begin(), tmp.end());
}

// Destination: ground-projected dim pad + standing upright pole and waving 2-quad flag (screen space, +y down).
inline void destination3d(Shapes3D& o) {
    o.push_back(makeQuad3D(
        kRoleDim,
        projectGround3d(-28.0, 0.0),
        projectGround3d(14.0, 0.0),
        projectGround3d(14.0, 18.0),
        projectGround3d(-28.0, 18.0),
        false));
    o.push_back(makeQuad3D(kRoleMain, mk(-11.0, -6.0), mk(-4.0, -6.0), mk(-4.0, -92.0), mk(-11.0, -92.0), false));
    o.push_back(makeQuad3D(kRoleMain, mk(-4.0, -56.0), mk(20.0, -60.0), mk(20.0, -86.0), mk(-4.0, -90.0), false));
    o.push_back(makeQuad3D(kRoleMain, mk(19.0, -60.0), mk(42.0, -66.0), mk(42.0, -77.0), mk(19.0, -86.0), false));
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

inline std::vector<Poly3D> place3d(const Shapes3D& in, const Style& s, bool withSlab = true) {
    std::vector<Poly3D> out;
    Shapes3D proj;
    proj.reserve(in.size() * 2);
    double ax = 1e9, ay = 1e9, bx = -1e9, by = -1e9;
    for (size_t i = 0; i < in.size(); ++i) {
        Shape3D ps;
        ps.role = in[i].role;
        ps.isGround = in[i].isGround;
        ps.p.reserve(in[i].p.size());
        for (size_t k = 0; k < in[i].p.size(); ++k) {
            const V v = in[i].isGround ? projectGround3d(in[i].p[k].x, in[i].p[k].y) : in[i].p[k];
            if (v.x < ax) ax = v.x;
            if (v.x > bx) bx = v.x;
            if (v.y < ay) ay = v.y;
            if (v.y > by) by = v.y;
            ps.p.push_back(v);
        }
        proj.push_back(ps);
        if (withSlab && in[i].isGround && in[i].role == kRoleMain) {
            Shape3D sh;
            sh.role = kRoleDim;
            sh.isGround = true;
            sh.p.reserve(in[i].p.size());
            for (size_t k = 0; k < in[i].p.size(); ++k) {
                const V v = projectGroundShadow3d(in[i].p[k].x, in[i].p[k].y, kSlabHeight3d);
                if (v.x < ax) ax = v.x;
                if (v.x > bx) bx = v.x;
                if (v.y < ay) ay = v.y;
                if (v.y > by) by = v.y;
                sh.p.push_back(v);
            }
            proj.push_back(sh);
        }
    }
    if (bx < ax) return out;
    const double pad = 1.0;
    const double tw = (s.x1 - s.x0) - 2.0 * pad;
    const double th = (s.y1 - s.y0) - 2.0 * pad;
    const double bw = (bx - ax) > 1e-6 ? (bx - ax) : 1e-6;
    const double bh = (by - ay) > 1e-6 ? (by - ay) : 1e-6;
    const double fx = tw / bw;
    const double fy = th / bh;
    const double sc = fx < fy ? fx : fy;
    const double dx = (s.x0 + s.x1) * 0.5 - (ax + bx) * 0.5 * sc;
    const double dy = (s.y1 - pad) - by * sc;
    out.reserve(proj.size());
    // Strict kRoleDim-before-kRoleMain order (pure convex 3/4-vert filled primitives).
    for (int targetRole = (int)kRoleDim; targetRole >= (int)kRoleMain; --targetRole) {
        for (size_t i = 0; i < proj.size(); ++i) {
            if ((int)proj[i].role != targetRole) continue;
            Poly3D q;
            q.type = 3;
            q.role = proj[i].role;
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
    }
    return out;
}

inline std::vector<Poly3D> maneuver3d(int type, bool hasAngle, long long angle, const Style& s, bool withSlab = true) {
    return place3d(shapes3d(type, hasAngle, angle), s, withSlab);
}

}  // namespace carrow
