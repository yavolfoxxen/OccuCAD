// SPDX-License-Identifier: LGPL-2.1-or-later
// Fills a flat face with a pattern of equal shapes: honeycomb, round holes, slots or diamonds.
#include "kernel.h"
#include <algorithm>
#include <cmath>
#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepGProp.hxx>
#include <BRepOffsetAPI_MakeOffset.hxx>
#include <BRepTools.hxx>
#include <BRepTools_WireExplorer.hxx>
#include <BRep_Builder.hxx>
#include <GCPnts_TangentialDeflection.hxx>
#include <GC_MakeArcOfCircle.hxx>
#include <GProp_GProps.hxx>
#include <ShapeFix_Face.hxx>
#include <Standard_Failure.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Face.hxx>
#include <gp_Circ.hxx>
#include <gp_Pln.hxx>

namespace vrcad {
namespace {
constexpr double kPi = 3.14159265358979323846;
[[noreturn]] void fail(const char* text) { throw KernelError{text}; }
double dot(V2 a, V2 b) { return a.x * b.x + a.y * b.y; }
V2 sub(V2 a, V2 b) { return {a.x - b.x, a.y - b.y}; }
double cross(V2 a, V2 b) { return a.x * b.y - a.y * b.x; }
double toSegment(V2 p, V2 a, V2 b) { const V2 d = sub(b, a), q = sub(p, a); const double n = dot(d, d), t = n > 0 ? std::clamp(dot(q, d) / n, 0.0, 1.0) : 0; return std::hypot(q.x - d.x * t, q.y - d.y * t); }
double apart(V2 a, V2 b, V2 c, V2 d) {   // The distance between two lines with ends
    const V2 u = sub(b, a), v = sub(d, c); const double s = cross(u, sub(c, a)), t = cross(u, sub(d, a)), x = cross(v, sub(a, c)), y = cross(v, sub(b, c));
    if (((s < 0) != (t < 0)) && ((x < 0) != (y < 0))) return 0;
    return std::min({toSegment(a, c, d), toSegment(b, c, d), toSegment(c, a, b), toSegment(d, a, b)});
}
struct Seg { V2 a, b; };
// The edges of the area as short lines. An error of 0.001 mm is permitted.
std::vector<Seg> borderOf(const TopoDS_Shape& area, const gp_Ax3& ax) {
    std::vector<Seg> out; const gp_Vec X(ax.XDirection()), Y(ax.YDirection());
    for (TopExp_Explorer e(area, TopAbs_EDGE); e.More(); e.Next()) {
        BRepAdaptor_Curve c(TopoDS::Edge(e.Current())); GCPnts_TangentialDeflection p(c, 0.1, 0.001); V2 last{};
        for (int i = 1; i <= p.NbPoints(); ++i) { const gp_Vec v(ax.Location(), p.Value(i)); const V2 q{v.Dot(X), v.Dot(Y)}; if (i > 1) out.push_back({last, q}); last = q; }
    }
    return out;
}
bool inside(const std::vector<Seg>& l, V2 p) { bool in = false; for (auto& s : l) if ((s.a.y > p.y) != (s.b.y > p.y) && p.x < s.a.x + (p.y - s.a.y) / (s.b.y - s.a.y) * (s.b.x - s.a.x)) in = !in; return in; }
// One shape around (0, 0): a polygon ("bone") that is "round" mm thicker on all sides. For a round hole it is a point, for a slot it is a line.
struct Cell { std::vector<V2> bone; double round = 0, area = 0; };
Cell cellOf(const FillShape& f) {
    Cell c; const double s = f.size;
    if (f.kind == FillShape::Honeycomb) { const double r = s / std::sqrt(3.0); for (int i = 0; i < 6; ++i) c.bone.push_back({r * std::cos((30 + 60 * i) * kPi / 180), r * std::sin((30 + 60 * i) * kPi / 180)}); c.area = s * s * std::sqrt(3.0) / 2; }
    else if (f.kind == FillShape::Diamond) { const double r = s / std::sqrt(2.0); c.bone = {{r, 0}, {0, r}, {-r, 0}, {0, -r}}; c.area = s * s; }
    else if (f.kind == FillShape::Slot) { const double h = (f.length - s) / 2; c.bone = {{-h, 0}, {h, 0}}; c.round = s / 2; c.area = kPi * s * s / 4 + 2 * h * s; }
    else { c.bone = {{0, 0}}; c.round = s / 2; c.area = kPi * s * s / 4; }
    return c;
}
TopoDS_Face faceAt(const Cell& c, V2 m, const gp_Ax3& ax) {
    auto P = [&](double x, double y) { return gp_Pnt(ax.Location().XYZ() + ax.XDirection().XYZ() * (m.x + x) + ax.YDirection().XYZ() * (m.y + y)); }; const gp_Pln plane(ax); const double r = c.round;
    if (c.bone.size() == 1) return BRepBuilderAPI_MakeFace(plane, BRepBuilderAPI_MakeWire(BRepBuilderAPI_MakeEdge(gp_Circ(gp_Ax2(P(0, 0), ax.Direction(), ax.XDirection()), r))).Wire()).Face();
    if (c.bone.size() == 2) {
        const double h = c.bone[1].x; BRepBuilderAPI_MakeWire w; w.Add(BRepBuilderAPI_MakeEdge(P(-h, -r), P(h, -r)).Edge());
        w.Add(BRepBuilderAPI_MakeEdge(GC_MakeArcOfCircle(P(h, -r), P(h + r, 0), P(h, r)).Value()).Edge()); w.Add(BRepBuilderAPI_MakeEdge(P(h, r), P(-h, r)).Edge());
        w.Add(BRepBuilderAPI_MakeEdge(GC_MakeArcOfCircle(P(-h, r), P(-h - r, 0), P(-h, -r)).Value()).Edge()); return BRepBuilderAPI_MakeFace(plane, w.Wire()).Face();
    }
    BRepBuilderAPI_MakePolygon w; for (auto& q : c.bone) w.Add(P(q.x, q.y)); w.Close(); return BRepBuilderAPI_MakeFace(plane, w.Wire()).Face();
}
double areaOf(const TopoDS_Shape& s) { GProp_GProps g; BRepGProp::SurfaceProperties(s, g); return std::fabs(g.Mass()); }
}
// The area without its border. The result can have some faces.
TopoDS_Shape smallerArea(const TopoDS_Shape& area, double border) {
    if (border < 1e-6) return area;
    BRep_Builder b; TopoDS_Compound out; b.MakeCompound(out);
    for (TopExp_Explorer e(area, TopAbs_FACE); e.More(); e.Next()) {
        const TopoDS_Face f = TopoDS::Face(e.Current()); BRepOffsetAPI_MakeOffset o(f, GeomAbs_Arc); o.Perform(-border); if (!o.IsDone()) fail("The border is not possible for this face. Use only full shapes"); if (o.Shape().IsNull()) continue;
        // Each outer wire gets its holes.
        std::vector<TopoDS_Face> w; for (TopExp_Explorer k(o.Shape(), TopAbs_WIRE); k.More(); k.Next()) { const gp_Pln p = BRepAdaptor_Surface(f).Plane(); BRepBuilderAPI_MakeFace m(p, TopoDS::Wire(k.Current()), true); if (m.IsDone()) w.push_back(m.Face()); }
        std::vector<int> depth(w.size()); std::vector<std::vector<size_t>> in(w.size()); const gp_Ax3 ax = BRepAdaptor_Surface(f).Plane().Position(); std::vector<std::vector<Seg>> l; for (auto& x : w) l.push_back(borderOf(x, ax));
        for (size_t i = 0; i < w.size(); ++i) for (size_t j = 0; j < w.size(); ++j) if (i != j && !l[i].empty() && inside(l[j], l[i][0].a)) { ++depth[i]; in[i].push_back(j); }
        for (size_t i = 0; i < w.size(); ++i) if (depth[i] % 2 == 0) {
            BRepBuilderAPI_MakeFace m(BRepAdaptor_Surface(f).Plane(), BRepTools::OuterWire(w[i]), true);
            for (size_t j = 0; j < w.size(); ++j) if (depth[j] == depth[i] + 1 && std::count(in[j].begin(), in[j].end(), i)) m.Add(TopoDS::Wire(BRepTools::OuterWire(w[j]).Reversed()));
            ShapeFix_Face x(m.Face()); x.FixOrientation(); b.Add(out, x.Face());
        }
    }
    return out;
}
TopoDS_Shape fillFace(const TopoDS_Shape& area, const gp_Ax3& plane, const FillShape& f, int* count, std::vector<std::vector<Vec3>>* lines) {
    if (!(f.size >= 0.01)) fail("The size of the shapes must be more than zero");
    if (!(f.wall >= 0.01)) fail("The wall between the shapes must be more than zero");
    if (!(f.border >= 0)) fail("The border must not be negative");
    if (f.kind == FillShape::Slot && !(f.length > f.size * 1.001)) fail("The length of a slot must be more than its width");
    try {
        gp_Ax3 ax = plane; ax.Rotate(gp_Ax1(plane.Location(), plane.Direction()), f.angle * kPi / 180);
        const auto edge = borderOf(area, ax); if (edge.empty()) fail("The face has no border");
        V2 lo{1e99, 1e99}, hi{-1e99, -1e99}; for (auto& s : edge) for (V2 p : {s.a, s.b}) { lo = {std::min(lo.x, p.x), std::min(lo.y, p.y)}; hi = {std::max(hi.x, p.x), std::max(hi.y, p.y)}; }
        // The middle of the pattern is the middle of the area. Each second row moves by half of a step.
        const V2 mid{(lo.x + hi.x) / 2, (lo.y + hi.y) / 2}; const double step = f.size + f.wall; const Cell cell = cellOf(f);
        const double dx = f.kind == FillShape::Slot ? f.length + f.wall : f.kind == FillShape::Diamond ? step * std::sqrt(2.0) : step, dy = f.kind == FillShape::Slot ? step : f.kind == FillShape::Diamond ? step / std::sqrt(2.0) : step * std::sqrt(3.0) / 2;
        const double nx = (hi.x - lo.x) / dx + 3, ny = (hi.y - lo.y) / dy + 3; if (nx * ny > 40.0 * kMostFill) fail("The pattern has too many shapes. Use a larger size");
        double reach = cell.round; for (auto& p : cell.bone) reach = std::max(reach, std::hypot(p.x, p.y) + cell.round);
        std::vector<V2> full, part; const int I = (int)(nx / 2) + 1, J = (int)(ny / 2) + 1;
        for (int j = -J; j <= J; ++j) {
            const double y = mid.y + j * dy; if (y < lo.y - reach || y > hi.y + reach) continue;
            std::vector<Seg> near; for (auto& s : edge) if (std::max(s.a.y, s.b.y) > y - reach - f.border - 1e-3 && std::min(s.a.y, s.b.y) < y + reach + f.border + 1e-3) near.push_back(s);
            for (int i = -I; i <= I; ++i) {
                const V2 c{mid.x + (i + (j % 2 ? 0.5 : 0.0)) * dx, y}; if (c.x < lo.x - reach || c.x > hi.x + reach) continue;
                double d = 1e99; const size_t n = cell.bone.size();
                for (auto& s : near) for (size_t k = 0; k < std::max<size_t>(1, n == 2 ? 1 : n); ++k) { const V2 a{c.x + cell.bone[k].x, c.y + cell.bone[k].y}, b{c.x + cell.bone[(k + 1) % n].x, c.y + cell.bone[(k + 1) % n].y}; d = std::min(d, apart(a, b, s.a, s.b)); }
                const bool in = inside(edge, c), whole = in && d >= cell.round + f.border - 1e-5;
                if (whole) full.push_back(c); else if (f.cut && (in || d < cell.round)) part.push_back(c);
                if (full.size() + part.size() > kMostFill) fail("The pattern has too many shapes. Use a larger size");
            }
        }
        BRep_Builder b; TopoDS_Compound out; b.MakeCompound(out); int total = 0;
        auto add = [&](const TopoDS_Face& q) { b.Add(out, q); ++total; if (lines) for (TopExp_Explorer w(q, TopAbs_WIRE); w.More(); w.Next()) {
            std::vector<Vec3> l; for (BRepTools_WireExplorer e(TopoDS::Wire(w.Current()), q); e.More(); e.Next()) {
                BRepAdaptor_Curve c(e.Current()); GCPnts_TangentialDeflection p(c, 0.5, 0.2); const bool back = e.Current().Orientation() == TopAbs_REVERSED; const int n = p.NbPoints();
                for (int i = l.empty() ? 1 : 2; i <= n; ++i) { const gp_Pnt v = p.Value(back ? n + 1 - i : i); l.push_back({v.X(), v.Y(), v.Z()}); }
            }
            lines->push_back(l); } };
        for (auto& c : full) add(faceAt(cell, c, ax));
        if (!part.empty()) {
            const TopoDS_Shape region = smallerArea(area, f.border); TopTools_ListOfShape tools, args; for (TopExp_Explorer e(region, TopAbs_FACE); e.More(); e.Next()) tools.Append(e.Current()); for (auto& c : part) args.Append(faceAt(cell, c, ax));
            if (!tools.IsEmpty()) {
                BRepAlgoAPI_Common o; o.SetArguments(args); o.SetTools(tools); o.SetNonDestructive(true); o.Build(); if (o.HasErrors()) fail("The border is not possible for this face. Use only full shapes");
                for (TopExp_Explorer e(o.Shape(), TopAbs_FACE); e.More(); e.Next()) if (areaOf(e.Current()) > 0.1 * cell.area) add(TopoDS::Face(e.Current()));   // A very small opening is not useful.
            }
        }
        if (!total) fail("No shape fits in this face. Use a smaller size or a smaller border");
        if (count) *count = total;
        return out;
    } catch (const Standard_Failure&) { fail("The pattern does not work on this face"); }
}
}
