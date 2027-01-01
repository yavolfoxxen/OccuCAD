// SPDX-License-Identifier: LGPL-2.1-or-later
// Joins two solids with a hinge that a 3D printer makes in one print. Cones hold the round parts together.
#include "kernel.h"
#include <algorithm>
#include <cmath>
#include <BRepAdaptor_Curve.hxx>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRepPrimAPI_MakeRevol.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <ElCLib.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <gp_Ax3.hxx>
#include <gp_Lin.hxx>

namespace vrcad {
namespace {
[[noreturn]] void fail(const char* text) { throw KernelError{text}; }
struct Line { gp_Lin line; double from = 0, to = 0; };   // from, to: along the line
bool straight(const TopoDS_Shape& e, Line& out) {
    if (BRep_Tool::Degenerated(TopoDS::Edge(e))) return false;
    const BRepAdaptor_Curve c(TopoDS::Edge(e)); if (c.GetType() != GeomAbs_Line) return false;
    out = {c.Line(), c.FirstParameter(), c.LastParameter()}; return true;
}
struct Common { gp_Ax2 axis; double length = 0; };
// The longest part of an edge of "b" that is beside the edge of "a"
bool meet(const TopoDS_Shape& a, int edge, const TopoDS_Shape& b, Common& out) {
    TopTools_IndexedMapOfShape m, n; TopExp::MapShapes(a, TopAbs_EDGE, m); TopExp::MapShapes(b, TopAbs_EDGE, n);
    Line x; if (edge < 1 || edge > m.Extent() || !straight(m(edge), x)) fail("Select a straight edge");
    const gp_Dir d = x.line.Direction(); auto on = [&](const gp_Pnt& p) { return gp_Vec(x.line.Location(), p).Dot(gp_Vec(d)); }; out.length = 0;
    for (int i = 1; i <= n.Extent(); ++i) {
        Line y; if (!straight(n(i), y) || !y.line.Direction().IsParallel(d, 1e-4)) continue;
        const gp_Pnt p = ElCLib::Value(y.from, y.line), q = ElCLib::Value(y.to, y.line); if (x.line.Distance(p) > 1 || x.line.Distance(q) > 1) continue;
        const double from = std::max(x.from, std::min(on(p), on(q))), to = std::min(x.to, std::max(on(p), on(q))); if (to - from <= out.length + 1e-6) continue;
        const gp_Vec side(ElCLib::Value(on(p), x.line), p); out.length = to - from; out.axis = gp_Ax2(ElCLib::Value(from, x.line).Translated(side / 2), d);   // With a space between the edges, the axis is in the middle.
    }
    return out.length > 1e-6;
}
TopoDS_Shape turned(const gp_Ax2& a, const std::vector<std::pair<double, double>>& outline) {   // Radius and height
    BRepBuilderAPI_MakePolygon p; for (auto& [r, h] : outline) p.Add(a.Location().Translated(gp_Vec(a.XDirection()) * r + gp_Vec(a.Direction()) * h)); p.Close();
    return BRepPrimAPI_MakeRevol(BRepBuilderAPI_MakeFace(p.Wire(), true).Face(), a.Axis()).Shape();
}
int solids(const TopoDS_Shape& s) { int n = 0; for (TopExp_Explorer e(s, TopAbs_SOLID); e.More(); e.Next()) ++n; return n; }
// The layer of "b" that touches "a" in a plane through the axis
TopoDS_Shape layer(const TopoDS_Shape& a, const TopoDS_Shape& b, const gp_Ax2& axis, double depth) {
    struct Flat { int face; gp_Vec normal; }; auto flats = [&](const TopoDS_Shape& s) {
        std::vector<Flat> v; TopTools_IndexedMapOfShape m; TopExp::MapShapes(s, TopAbs_FACE, m);
        for (int i = 1; i <= m.Extent(); ++i) { const FaceInfo q = faceInfo(s, i); if (!q.planar) continue; const gp_Vec n(q.normal.x, q.normal.y, q.normal.z); if (std::fabs(n.Dot(gp_Vec(axis.Direction()))) < 1e-4 && std::fabs(gp_Vec(gp_Pnt(q.origin.x, q.origin.y, q.origin.z), axis.Location()).Dot(n)) < 1e-4) v.push_back({i, n}); }
        return v; };
    TopoDS_Compound out; BRep_Builder k; k.MakeCompound(out); bool any = false; const auto of = flats(a);
    for (auto& y : flats(b)) for (auto& x : of) if (x.normal.Dot(y.normal) < -1 + 1e-6) {
        BRepAlgoAPI_Common c(subFace(a, x.face), subFace(b, y.face)); if (!c.IsDone()) continue;
        for (TopExp_Explorer e(c.Shape(), TopAbs_FACE); e.More(); e.Next()) { k.Add(out, BRepPrimAPI_MakePrism(e.Current(), y.normal * -depth).Shape()); any = true; }
    }
    return any ? TopoDS_Shape(out) : TopoDS_Shape();
}
}
int hingeMate(const TopoDS_Shape& a, int edge, const std::map<int, TopoDS_Shape>& others) {
    int best = 0; double length = 0; Common c;
    for (auto& [id, b] : others) if (meet(a, edge, b, c) && c.length > length + 1e-6) { best = id; length = c.length; }
    return best;
}
int hingeParts(double length, double diameter) { const int n = (int)(length / (1.5 * diameter)); return std::clamp(n - (n + 1) % 2, 3, 21); }
void makeHinge(TopoDS_Shape& a, int edge, TopoDS_Shape& b, const HingeSpec& s, int* parts) {
    try {
        const double R = s.diameter / 2, g = s.gap;
        if (!(s.diameter >= 2 && s.diameter <= 100)) fail("The diameter must be from 2 to 100 mm");
        if (!(g >= 0.05 && g <= R / 3)) fail("The gap must be from 0.05 mm to a sixth of the diameter");
        if (!(s.border >= 0)) fail("The distance from the ends must be zero or more");
        Common c; if (!meet(a, edge, b, c)) fail("Select an edge where the two solids touch");
        const double L = c.length - 2 * s.border; const int n = s.parts ? s.parts : hingeParts(L, s.diameter); if (n < 2 || n > 100) fail("The number of parts must be from 2 to 100");
        const double one = (L - (n - 1) * g) / n, r = 0.7 * R, tip = 0.25 * R, high = r - tip; if (!(one >= high + 2 * g + 0.5)) fail("The edge is too short for this hinge. Use fewer parts or a smaller diameter");
        if (parts) *parts = n;
        // A hinge turns only if there is free space beside the edge.
        { const gp_Pnt m = c.axis.Location().Translated(gp_Vec(c.axis.Direction()) * (c.length / 2)); BRepClass3d_SolidClassifier x(a), y(b); int open = 0; const int steps = 36;
          for (int i = 0; i < steps; ++i) { const double w = 2 * M_PI * (i + 0.5) / steps; const gp_Pnt p = m.Translated(gp_Vec(c.axis.XDirection()) * (R * std::cos(w)) + gp_Vec(c.axis.YDirection()) * (R * std::sin(w))); x.Perform(p, 1e-6); y.Perform(p, 1e-6); open += x.State() == TopAbs_OUT && y.State() == TopAbs_OUT; }
          if (open < 3) fail("The hinge has no free space to turn. Select an outer edge"); }
        TopoDS_Compound round[2], around[2], holes[2]; BRep_Builder k; for (int i = 0; i < 2; ++i) { k.MakeCompound(round[i]); k.MakeCompound(around[i]); k.MakeCompound(holes[i]); }
        const double t = g * std::sqrt(2.0);   // The cones have a space of "g" at a right angle to their sides.
        for (int i = 0; i < n; ++i) {
            const double from = s.border + i * (one + g), to = from + one; const int of = i % 2;
            if (i + 1 < n) k.Add(round[of], turned(c.axis, {{0, from}, {R, from}, {R, to}, {r, to}, {tip, to + high}, {0, to + high}})); else k.Add(round[of], turned(c.axis, {{0, from}, {R, from}, {R, to}, {0, to}}));
            k.Add(around[1 - of], turned(c.axis, {{0, from - g}, {R + g, from - g}, {R + g, to + g}, {0, to + g}}));
            if (i) { const double base = from - g, low = tip + g * (std::sqrt(2.0) - 1); k.Add(holes[of], turned(c.axis, {{0, base}, {r + t, base}, {low, base + r + t - low}, {0, base + r + t - low}})); }
        }
        TopoDS_Shape q[2] = {a, b}; const int before[2] = {solids(a), solids(b)};
        if (s.space) if (const TopoDS_Shape l = layer(a, b, c.axis, g); !l.IsNull()) q[1] = boolean(q[1], l, '-');
        for (int i = 0; i < 2; ++i) {
            q[i] = boolean(boolean(q[i], around[i], '-'), round[i], '+'); if (n > 2 || i) q[i] = boolean(q[i], holes[i], '-');
            if (solids(q[i]) != before[i]) fail("The hinge divides a solid, or does not touch it. Use a smaller diameter");
        }
        a = q[0]; b = q[1];
    } catch (const Standard_Failure&) { fail("The hinge did not work. Use other sizes"); }
}
}
