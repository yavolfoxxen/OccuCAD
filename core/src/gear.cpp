// SPDX-License-Identifier: LGPL-2.1-or-later
// Gears with straight or slanted teeth. This is our own calculation, not the code of FreeCAD. "Gears" in docs/DESIGN.md tells why.
#include "kernel.h"
#include "bevel.h"
#include "twist.h"
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <GC_MakeArcOfCircle.hxx>
#include <GeomAPI_Interpolate.hxx>
#include <GeomConvert.hxx>
#include <Geom_BSplineCurve.hxx>
#include <Geom_TrimmedCurve.hxx>
#include <Geom_Circle.hxx>
#include <Standard_Failure.hxx>
#include <TColgp_HArray1OfPnt.hxx>
#include <BRep_Tool.hxx>
#include <TopExp.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Vertex.hxx>
#include <gp_Circ.hxx>
#include <gp_Pln.hxx>
#include <algorithm>
#include <cmath>
namespace vrcad {
namespace {
constexpr double kPi = 3.14159265358979323846, kRoot = 1.25, kRound = 0.38;   // The depth below the pitch circle and the radius of the corner of the standard rack (ISO 53), for the module 1
constexpr double kBase = 2.25;   // The bottom of a bevel gear is this number of modules below its pitch circle, along the back cone.
constexpr double kFront = 1.5;   // The flat front of a bevel gear is this number of modules below the pitch circle at the small end.
constexpr double kRingTip = 0.6;   // The teeth of an internal gear are shorter than 1. If not, their tips touch the root of the gear inside.
[[noreturn]] void fail(const char* t) { throw KernelError{t}; }
double inv(double a) { return std::tan(a) - a; }
struct P2 { double x, y; };
P2 polar(double r, double a) { return {r * std::cos(a), r * std::sin(a)}; }
P2 turned(P2 p, double a) { return {p.x * std::cos(a) - p.y * std::sin(a), p.x * std::sin(a) + p.y * std::cos(a)}; }
// Half of one space between two teeth, from the end of the root circle to the tip. The middle of the space is on the X axis, and y is positive.
struct Half { std::vector<P2> corner, side; P2 middle{}; double root = 0, tip = 0; };   // The corner of an internal gear is an arc: its start, a point on it, and its end.
struct Tooth {   // m, a and backlash are in the plane of the outline. deep: the module for the height of the teeth. With slanted teeth, it is smaller than m.
    double m, a, r, rb, z; double backlash, deep; int steps = 8;
    // Half of the angle of the space at the radius R
    double outside(double R) const { return kPi / (2 * z) + backlash / (2 * r) + inv(std::acos(std::min(1.0, rb / R))) - inv(a); }
    double inside(double R) const { return kPi / (2 * z) + backlash / (2 * r) - inv(std::acos(std::min(1.0, rb / R))) + inv(a); }
    std::vector<P2> flank(double from, double to, bool ring) const {   // Equal steps of the angle along the involute
        const double t0 = std::sqrt(std::max(0.0, from * from / (rb * rb) - 1)), t1 = std::sqrt(to * to / (rb * rb) - 1); std::vector<P2> o;
        for (int i = 0; i <= steps; ++i) { const double t = t0 + (t1 - t0) * i / steps, R = i == 0 ? from : i == steps ? to : rb * std::hypot(1, t); o.push_back(polar(R, ring ? inside(R) : outside(R))); } return o;
    }
};
// The shape that the standard rack cuts. A gear with few teeth has an undercut, so that the tip of the other gear does not touch it.
Half cut(const Tooth& g) {
    const double wide = kPi * g.m / 4 + g.backlash / 2, tan = std::tan(g.a); double rho = std::min(kRound * g.deep, (wide - kRoot * g.deep * tan) / (1 / std::cos(g.a) - tan)); if (!(rho > 0.01 * g.deep)) fail("The backlash or the pressure angle is too large for this gear");
    const double d = kRoot * g.deep - rho, xc = std::max(0.0, wide - d * tan - rho / std::cos(g.a)), f0 = -xc / g.r, f1 = (d / tan - xc) / g.r;   // The center of the corner of the rack: d below the pitch line, xc from the middle
    auto at = [&](double f) { const double y = xc + g.r * f, l = std::hypot(d, y); return turned({g.r - d - rho * d / l, y + rho * y / l}, -f); };
    double end = f1, from; const bool under = d / std::sin(g.a) + rho > g.r * std::sin(g.a);
    auto over = [&](double f) { const P2 p = at(f); const double R = std::hypot(p.x, p.y); return R <= g.rb ? 1.0 : std::atan2(p.y, p.x) - g.outside(R); };   // Positive: the corner of the rack cuts the involute away.
    if (under) {
        double lo = f0, hi = f1; const int n = 400; bool found = false;
        for (int i = 1; i <= n && !found; ++i) { const double f = f0 + (f1 - f0) * i / n; if (over(f) < 0) { hi = f; found = true; } else lo = f; }
        if (found) for (int i = 0; i < 60; ++i) { const double f = (lo + hi) / 2; (over(f) < 0 ? hi : lo) = f; }
        end = found ? hi : f1;
    }
    Half h; for (int i = 0; i <= 8; ++i) h.corner.push_back(at(f0 + (end - f0) * i / 8)); from = std::hypot(h.corner.back().x, h.corner.back().y);
    h.root = g.r - kRoot * g.deep; h.tip = g.r + g.deep; if (!(from < h.tip) || h.root < 0.05 * g.deep) fail("A gear with these values is not possible"); h.side = g.flank(std::max(from, g.rb), h.tip, false); h.side.front() = h.corner.back(); return h;
}
Half ring(const Tooth& g) {
    Half h; h.root = g.r + kRoot * g.deep; h.tip = std::max(g.r - kRingTip * g.deep, g.rb * (1 + 1e-6));
    for (double rho = kRound * g.deep; rho > 0.02 * g.deep; rho *= 0.8) {
        auto center = [&](double R) { const double a = std::acos(std::min(1.0, g.rb / R)), w = g.inside(R); const P2 p = polar(R, w), n = turned({-std::sin(a), -std::cos(a)}, w); return P2{p.x + rho * n.x, p.y + rho * n.y}; };
        double lo = h.tip, hi = h.root; for (int i = 0; i < 60; ++i) { const double R = (lo + hi) / 2; const P2 c = center(R); (std::hypot(c.x, c.y) < h.root - rho ? lo : hi) = R; }
        const P2 c = center(lo); if (c.y <= 0 || lo < g.r + 0.8 * g.deep * (g.z > 12)) continue;
        const double k = h.root / std::hypot(c.x, c.y); h.side = g.flank(h.tip, lo, true); const P2 e{c.x * k, c.y * k}, s = h.side.back(); const double l = std::hypot((e.x + s.x) / 2 - c.x, (e.y + s.y) / 2 - c.y);
        h.corner = {e, {c.x + rho * ((e.x + s.x) / 2 - c.x) / l, c.y + rho * ((e.y + s.y) / 2 - c.y) / l}, s}; std::reverse(h.side.begin(), h.side.end()); return h;
    }
    fail("The teeth of this internal gear are too narrow at the root. Decrease the pressure angle, or use more teeth");
}
}
// The pressure angle in the plane of the outline. Across the slanted teeth, it is g.pressure.
static double flatPressure(const GearShape& g) { return g.helix == 0 ? g.pressure * kPi / 180 : std::atan(std::tan(g.pressure * kPi / 180) / std::cos(g.helix * kPi / 180)); }
// The teeth of a bevel gear go to the tip of the pitch cone. At their outer end they are on the back cone, which is perpendicular to the pitch cone.
BevelSize bevelSize(const GearShape& g) {
    const double w = g.shaft * kPi / 180, cone = std::atan2(std::sin(w), (double)g.bevel / g.teeth + std::cos(w)), side = g.module * g.teeth / 2 / std::sin(cone);
    return {cone, side, side * std::cos(cone) + kBase * g.module * std::sin(cone)};
}
GearSize gearSize(const GearShape& g) {
    if (g.worm && (g.teeth < 1 || g.teeth > 12)) fail("A worm must have from 1 to 12 starts");
    if (!g.worm && (g.teeth < (g.rack ? 2 : 6) || g.teeth > 400)) fail(g.rack ? "The number of teeth must be from 2 to 400" : "The number of teeth must be from 6 to 400"); if (!(g.module >= 0.05)) fail("The module must be 0.05 mm or more");
    if (!(g.pressure >= 10 && g.pressure <= 35)) fail("The pressure angle must be from 10 to 35 degrees"); if (g.backlash < 0 || g.backlash > g.module) fail("The backlash must be from zero to one module");
    if (!(std::fabs(g.helix) <= (g.worm ? 89 : 45))) fail("The slant of the teeth must be from -45 to 45 degrees");
    if (g.bevel) {
        if (g.bevel < 6 || g.bevel > 400) fail("The number of teeth must be from 6 to 400"); if (g.internal || g.rack || g.helix != 0) fail("A bevel gear has straight teeth on the outside"); if (!(g.shaft >= 20 && g.shaft <= 160)) fail("The angle between the axes must be from 20 to 160 degrees");
        const BevelSize b = bevelSize(g); const double k = std::cos(b.cone), q = g.module * g.teeth; if (!(g.height < 0.7 * b.side)) fail("The teeth are too long for this bevel gear");
        if (!(g.bore / 2 < std::min(q / 2 - kBase * g.module * k, (q / 2 - kFront * g.module * k) * (1 - g.height / b.side)) - 0.02 * g.module)) fail("The hole is too large for this gear"); if (b.cone + std::atan(g.module / b.side) > 88 * kPi / 180) fail("This gear is too flat. Use a smaller angle between the axes, or a different number of teeth"); return {q, q + 2 * g.module * k, q - 2 * kRoot * g.module * k};
    }
    const double r = g.module / std::cos(g.helix * kPi / 180) * g.teeth / 2, rb = r * std::cos(flatPressure(g)); return {2 * r, 2 * (g.internal ? std::max(r - kRingTip * g.module, rb * (1 + 1e-6)) : r + g.module), 2 * (g.internal ? r + kRoot * g.module : r - kRoot * g.module)};
}
TopoDS_Shape makeGear(const gp_Ax3& ax, const GearShape& g) {
    const GearSize size = gearSize(g); if (!(g.height > 1e-6)) fail("The height must be more than zero");
    const double slant = std::cos(g.helix * kPi / 180), press = flatPressure(g); const BevelSize cone = g.bevel ? bevelSize(g) : BevelSize{}; const double lean = std::cos(cone.cone);   // The back cone, made flat, is a part of a gear with teeth / lean teeth.
    const Tooth t = g.bevel ? Tooth{g.module, press, size.pitch / 2 / lean, size.pitch / 2 / lean * std::cos(press), g.teeth / lean, g.backlash, g.module} : Tooth{g.module / slant, press, size.pitch / 2, size.pitch / 2 * std::cos(press), (double)g.teeth, g.backlash / slant, g.module, g.worm ? 32 : 8}; const Half h = g.internal ? ring(t) : cut(t);
    const double step = 2 * kPi / t.z, half = std::atan2(h.side.back().y, h.side.back().x); if (!(step / 2 - half > 1e-4 * step)) fail("The teeth have no width at the tip. Decrease the backlash or the pressure angle");
    if (g.bevel) try {
        const double turn = 2 * kPi / g.teeth, begin = g.angle * kPi / 180 + turn / 2; std::vector<std::vector<ConePoint>> o;
        auto at = [&](P2 p, double w, bool back) { return ConePoint{std::hypot(p.x, p.y), w + std::atan2(back ? -p.y : p.y, p.x) / lean}; }; auto curve = [&](std::vector<P2> q, bool back, double w) { if (back) std::reverse(q.begin(), q.end()); o.emplace_back(); for (auto& p : q) o.back().push_back(at(p, w, back)); };
        for (int i = 0; i < g.teeth; ++i) { const double w = begin + i * turn; const P2 foot = h.corner.front(), tip = h.side.back(); if (foot.y > 1e-6 * g.module) o.push_back({at(foot, w, true), at(foot, w, false)}); curve(h.corner, false, w); curve(h.side, false, w); o.push_back({at(tip, w, false), at(tip, w + turn, true)}); curve(h.side, true, w + turn); curve(h.corner, true, w + turn); }
        return bevelSolid(ax, o, cone, 1 - g.height / cone.side, t.r - kBase * g.module, t.r - kFront * g.module, g.bore / 2);
    } catch (const Standard_Failure&) { fail("A gear with these values is not possible"); }
    try {
        auto P = [&](P2 p) { return gp_Pnt(ax.Location().XYZ() + ax.XDirection().XYZ() * p.x + ax.YDirection().XYZ() * p.y); };
        auto mirrored = [](P2 p) { return P2{p.x, -p.y}; };
        std::vector<TopoDS_Edge> all; TopoDS_Vertex first, last;
        auto add = [&](const Handle(Geom_Curve)& c, P2 to, bool close = false) {
            const TopoDS_Vertex v = close ? first : BRepBuilderAPI_MakeVertex(P(to)).Vertex(); BRepBuilderAPI_MakeEdge e(c, last, v); if (!e.IsDone()) fail("A gear with these values is not possible"); all.push_back(e.Edge()); last = v;
        };
        auto round = [&](P2 a, P2 c) {   // A part of a circle around the axis. With slanted teeth, its parameter is the angle around the axis.
            if (g.helix == 0) return false; const TopoDS_Vertex v = BRepBuilderAPI_MakeVertex(P(c)).Vertex(); const double from = std::atan2(a.y, a.x); double to = std::atan2(c.y, c.x); while (to <= from) to += 2 * kPi;
            BRepBuilderAPI_MakeEdge e(new Geom_Circle(ax.Ax2(), std::hypot(a.x, a.y)), last, v, from, to); if (!e.IsDone()) fail("A gear with these values is not possible"); all.push_back(e.Edge()); last = v; return true;
        };
        auto arc = [&](P2 a, P2 b, P2 c, bool close = false) { const Handle(Geom_TrimmedCurve) k = GC_MakeArcOfCircle(P(a), P(b), P(c)).Value(); if (g.helix == 0) add(k, c, close); else add(GeomConvert::CurveToBSplineCurve(k), c, close); };
        auto curve = [&](std::vector<P2> q, bool back, double turn) {
            for (auto& p : q) p = turned(back ? mirrored(p) : p, turn); if (back) std::reverse(q.begin(), q.end());
            Handle(TColgp_HArray1OfPnt) a = new TColgp_HArray1OfPnt(1, (int)q.size()); for (int i = 0; i < (int)q.size(); ++i) a->SetValue(i + 1, P(q[(size_t)i]));
            GeomAPI_Interpolate in(a, false, 1e-9); in.Perform(); if (!in.IsDone()) fail("A gear with these values is not possible"); add(in.Curve(), q.back());
        };
        const bool flat = h.corner.front().y > 1e-6 * g.module;   // The root circle has a length between the two corners.
        const double r0 = h.root, begin = g.angle * kPi / 180 + step / 2;   // A tooth is on the X axis
        P2 start = turned(mirrored(h.corner.front()), begin); if (!flat) start = turned(h.corner.front(), begin); first = last = BRepBuilderAPI_MakeVertex(P(start)).Vertex();
        for (int i = 0; i < g.teeth; ++i) {
            const double w = begin + i * step; const bool end = i == g.teeth - 1; auto T = [&](P2 p, double a) { return turned(p, a); };
            if (flat && !round(T(mirrored(h.corner.front()), w), T(h.corner.front(), w))) arc(T(mirrored(h.corner.front()), w), polar(r0, w), T(h.corner.front(), w));
            if (g.internal) arc(T(h.corner[0], w), T(h.corner[1], w), T(h.corner[2], w)); else curve(h.corner, false, w);
            curve(h.side, false, w); const P2 tip = h.side.back(); if (!round(T(tip, w), T(mirrored(tip), w + step))) arc(T(tip, w), polar(h.tip, w + step / 2), T(mirrored(tip), w + step)); curve(h.side, true, w + step);
            if (g.internal) arc(T(mirrored(h.corner[2]), w + step), T(mirrored(h.corner[1]), w + step), T(mirrored(h.corner[0]), w + step), end);
            else if (end) { curve(h.corner, true, w + step); const TopoDS_Edge e = all.back(); double u, v; Handle(Geom_Curve) c = BRep_Tool::Curve(e, u, v); all.pop_back(); last = TopExp::LastVertex(all.back()); add(c, {}, true); }
            else curve(h.corner, true, w + step);
        }
        if (g.helix != 0) {
            if (!g.internal && g.bore > size.root - 0.02 * g.module) fail("The hole is too large for this gear"); const double turn = std::tan(g.helix * kPi / 180) / t.r;
            std::vector<Level> levels = g.twice ? std::vector<Level>{{0, 0}, {g.height / 2, turn * g.height / 2}, {g.height, 0}} : std::vector<Level>{{0, 0}};
            if (!g.twice) { const int n = std::max(1, (int)std::ceil(std::fabs(turn) * g.height / kPi - 1e-9)); for (int i = 1; i <= n; ++i) levels.push_back({g.height * i / n, turn * g.height * i / n}); }   // OpenCASCADE has problems with a face of more than one turn.
            return twistedSolid(ax, all, levels, g.internal ? size.root / 2 + (g.rim > 0 ? g.rim : 2.5 * g.module) : g.bore / 2, g.internal);
        }
        BRepBuilderAPI_MakeWire w; for (auto& e : all) w.Add(e); if (!w.IsDone()) fail("A gear with these values is not possible");
        const gp_Pln plane(ax); auto circle = [&](double r) { return BRepBuilderAPI_MakeWire(BRepBuilderAPI_MakeEdge(gp_Circ(ax.Ax2(), r))).Wire(); };
        TopoDS_Face f;
        if (g.internal) {
            const double rim = g.rim > 0 ? g.rim : 2.5 * g.module; BRepBuilderAPI_MakeFace k(plane, circle(size.root / 2 + rim)); k.Add(TopoDS::Wire(w.Wire().Reversed())); f = k.Face();
        } else {
            BRepBuilderAPI_MakeFace k(plane, w.Wire()); if (g.bore > 0) { if (g.bore > size.root - 0.02 * g.module) fail("The hole is too large for this gear"); k.Add(TopoDS::Wire(circle(g.bore / 2).Reversed())); } f = k.Face();
        }
        return BRepPrimAPI_MakePrism(f, gp_Vec(ax.Direction()) * g.height).Shape();
    } catch (const Standard_Failure&) { fail("A gear with these values is not possible"); }
}
}
