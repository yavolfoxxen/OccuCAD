// SPDX-License-Identifier: LGPL-2.1-or-later
// Puts a solid on a different solid: face on face, axis on axis.
// Each pair uses a part of the free movement: first the direction, then the position. Thus no numeric solver is necessary.
#include "kernel.h"
#include <BRepAdaptor_Curve.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <algorithm>
#include <cmath>
#include <gp_Quaternion.hxx>

namespace vrcad {
namespace {
constexpr double kPi = 3.14159265358979323846, kSmall = 1e-6, kTurn = 1e-4;   // kTurn is an angle in radians.
[[noreturn]] void fail(const std::string& s) { throw KernelError{s}; }
gp_Vec across(const gp_Vec& a, const gp_Vec& v) { return a - v * a.Dot(v); }   // The part of a that is at a right angle to v
gp_Vec anyAcross(const gp_Vec& v) { return across(std::fabs(v.X()) > 0.9 ? gp_Vec(0, 1, 0) : gp_Vec(1, 0, 0), v).Normalized(); }
gp_Trsf turn(const gp_Pnt& o, const gp_Vec& axis, double angle) { gp_Trsf t; t.SetRotation(gp_Ax1(o, gp_Dir(axis)), angle); return t; }
gp_Trsf shift(const gp_Vec& v) { gp_Trsf t; t.SetTranslation(v); return t; }
double angleAbout(const gp_Vec& a, const gp_Vec& b, const gp_Vec& r) { const gp_Vec x = across(a, r), y = across(b, r); return std::atan2(x.Crossed(y).Dot(r), x.Dot(y)); }
}
PlaceItem placeItem(const TopoDS_Shape& s, const Item& i) {
    PlaceItem r; const char* text = "Select flat faces, or round faces and edges"; gp_Ax1 line;
    if (i.face) {
        const FaceInfo f = faceInfo(s, i.face); r.at = gp_Pnt(f.origin.x, f.origin.y, f.origin.z);
        if (f.planar) { r.flat = true; r.dir = gp_Vec(f.normal.x, f.normal.y, f.normal.z); return r; }
        if (!axisOf(s, i, line)) fail(text);
    } else {
        if (!axisOf(s, i, line)) fail(text);
        const EdgeSig e = edgeSig(s, i.edge); r.at = gp_Pnt(e.mid.x, e.mid.y, e.mid.z);
        TopTools_IndexedMapOfShape m; TopExp::MapShapes(s, TopAbs_EDGE, m); r.center = BRepAdaptor_Curve(TopoDS::Edge(m(i.edge))).GetType() == GeomAbs_Circle;
    }
    r.dir = gp_Vec(line.Direction()); r.at = line.Location().Translated(r.dir * gp_Vec(line.Location(), r.at).Dot(r.dir)); return r;
}
Placed placeSolid(const std::vector<PlacePair>& pairs, double distance, double angle, double x, double y) {
    Placed out; gp_Trsf& t = out.move; bool turns = true; gp_Pnt o; gp_Vec r;   // The free rotation is around the line (o, r).
    std::vector<gp_Vec> slide;   // The free directions. They are at right angles.
    const char* never = "The faces of this pair cannot agree after the pairs before it";
    for (size_t n = 0; n < pairs.size(); ++n) {
        const auto& [a, b, flip] = pairs[n]; if (a.flat != b.flat) fail("Select two flat faces, or two round faces or edges");
        gp_Pnt p = a.at.Transformed(t); gp_Vec u = a.dir.Transformed(t), v = b.dir; auto move = [&](const gp_Trsf& m) { t = m * t; p.Transform(m); u.Transform(m); };
        if (n == 0) {
            gp_Vec want = a.flat ? -v : u.Dot(v) < 0 ? -v : v; if (flip) want.Reverse();   // Flat faces look at each other. Axes use the nearest direction.
            const double k = u.Angle(want); if (k > 1e-12) move(turn(p, k > kPi - 1e-9 ? anyAcross(u) : u.Crossed(want), k));
            gp_Vec go = gp_Vec(p, b.at); const gp_Vec X = anyAcross(v), Y = v.Crossed(X);
            if (a.flat) go += X * x + Y * y; else { if (x != 0 || y != 0) fail("Only flat faces can have a distance along the face"); if (!(a.center && b.center)) go = across(go, v); }
            move(shift(go + v * distance)); o = p; r = v; slide = a.flat ? std::vector{X, Y} : std::vector{v}; continue;
        }
        const bool along = u.Crossed(r).Magnitude() < kTurn;
        if (turns && !along) {   // Turn until the directions agree.
            gp_Vec want = v; const double now = u.Dot(r), one = v.Dot(r); const bool plus = std::fabs(now - one) < kTurn, minus = std::fabs(now + one) < kTurn; if (!plus && !minus) fail(never);
            if (plus && minus) { if (std::fabs(angleAbout(u, v, r)) > kPi / 2 + 1e-9) want.Reverse(); if (flip) want.Reverse(); } else { if (flip) fail(never); if (minus) want.Reverse(); }
            move(turn(o, r, angleAbout(u, want, r))); turns = false;
        } else {
            if (u.Crossed(v).Magnitude() > kTurn) fail(never);
            const bool fixed = std::all_of(slide.begin(), slide.end(), [&](auto& s) { return s.Crossed(r).Magnitude() < kTurn; });
            if (!a.flat && turns && fixed) {   // A second axis at the same direction, for example a second hole: turn until it is there.
                const gp_Vec from = across(gp_Vec(o, p), r), to = across(gp_Vec(o, b.at), r);
                if (from.Magnitude() < kSmall || to.Magnitude() < kSmall) { out.rest = std::max(out.rest, std::fabs(from.Magnitude() - to.Magnitude())); continue; }
                move(turn(o, r, angleAbout(from, to, r) + (flip ? kPi : 0))); turns = false; out.rest = std::max(out.rest, across(gp_Vec(p, b.at), r).Magnitude()); continue;
            }
        }
        // The first direction has the largest part along v. The second one has no part along v.
        if (slide.size() == 2) { const double c = slide[0].Dot(v), d = slide[1].Dot(v), k = std::hypot(c, d); if (k > kTurn) slide = {(slide[0] * c + slide[1] * d) / k, (slide[1] * c - slide[0] * d) / k}; }
        std::vector<gp_Vec> free; gp_Vec go(0, 0, 0), need = gp_Vec(p, b.at); if (a.flat) need = v * need.Dot(v); else need = across(need, v);
        for (auto& s : slide) {
            const gp_Vec part = a.flat ? v * s.Dot(v) : across(s, v);   // The part of this movement that the pair uses
            if (part.Magnitude() < kTurn) free.push_back(s); else go += s * (need.Dot(part) / part.SquareMagnitude());
        }
        move(shift(go)); slide = free; const gp_Vec left = gp_Vec(p, b.at); out.rest = std::max(out.rest, a.flat ? std::fabs(left.Dot(v)) : across(left, v).Magnitude());
        o.Translate(go); if (!a.flat && turns) o = p;
    }
    if (angle != 0) { if (!turns) fail("The pairs give the angle. Remove the angle or the last pair"); t = turn(o, r, angle * kPi / 180) * t; }
    return out;
}
}
