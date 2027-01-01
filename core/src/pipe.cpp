// SPDX-License-Identifier: LGPL-2.1-or-later
// The path of a pipe through points in space: straight parts with round corners, or one smooth curve.
#include "kernel.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <BRepAdaptor_CompCurve.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepTools_WireExplorer.hxx>
#include <GC_MakeArcOfCircle.hxx>
#include <GCPnts_AbscissaPoint.hxx>
#include <GeomAPI_Interpolate.hxx>
#include <Standard_Failure.hxx>
#include <TColStd_HArray1OfReal.hxx>
#include <TColgp_HArray1OfPnt.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Circ.hxx>

namespace vrcad {
namespace {
[[noreturn]] void fail(const std::string& text) { throw KernelError{text}; }
gp_Pnt pnt(Vec3 p) { return {p.x, p.y, p.z}; }
std::string nth(size_t i) { return std::to_string(i + 1); }   // The user counts the points from 1.
// A point of the path on each part of the line. The distance between two of them is "step" or less.
struct Spot { gp_Pnt p; double at; size_t part; };
std::vector<Spot> spots(const TopoDS_Wire& w, double step) {
    std::vector<Spot> out; double L = 0; size_t part = 0;
    for (BRepTools_WireExplorer e(w); e.More(); e.Next(), ++part) {
        BRepAdaptor_Curve c(e.Current()); const double len = GCPnts_AbscissaPoint::Length(c, 1e-6), a = c.FirstParameter(), b = c.LastParameter(); const bool back = e.Current().Orientation() == TopAbs_REVERSED;
        const double count = std::ceil(len / step); if (count + (double)out.size() > 100000) return {};   // Too many for a quick test
        const int n = std::max(1, (int)count); for (int i = part ? 1 : 0; i <= n; ++i) { const double k = (double)i / n; out.push_back({c.Value(back ? b + (a - b) * k : a + (b - a) * k), L + len * k, part}); }
        L += len;
    }
    return out;
}
}
TopoDS_Shape pipePath(const std::vector<Vec3>& points, double bend, bool smooth) {
    const size_t n = points.size(); if (n < 2) fail("A pipe needs two points or more"); if (n > kMostPipePoints) fail("A pipe can have 200 points or less"); if (bend < 0) fail("The radius of the corners must not be negative");
    for (size_t i = 0; i + 1 < n; ++i) if (pnt(points[i]).Distance(pnt(points[i + 1])) < 1e-3) fail("Points " + nth(i) + " and " + nth(i + 1) + " are at the same position. Remove one of them");
    try {
        BRepBuilderAPI_MakeWire w;
        if (smooth && n > 2) {
            Handle(TColgp_HArray1OfPnt) p = new TColgp_HArray1OfPnt(1, (int)n); Handle(TColStd_HArray1OfReal) at = new TColStd_HArray1OfReal(1, (int)n); double L = 0;
            for (size_t i = 0; i < n; ++i) { if (i) L += std::sqrt(pnt(points[i]).Distance(pnt(points[i - 1]))); p->SetValue((int)i + 1, pnt(points[i])); at->SetValue((int)i + 1, L); }   // With the root of the distance, the curve makes no loop between two near points.
            GeomAPI_Interpolate c(p, at, false, 1e-7); c.Perform(); if (!c.IsDone()) fail("The app cannot make a smooth curve through these points"); return BRepBuilderAPI_MakeWire(BRepBuilderAPI_MakeEdge(c.Curve())).Wire();
        }
        // The distance from each corner to the start of its arc. A point on a straight line has no corner.
        std::vector<double> cut(n, 0), turn(n, 0);
        for (size_t i = 1; i + 1 < n; ++i) {
            const gp_Vec a(pnt(points[i - 1]), pnt(points[i])), b(pnt(points[i]), pnt(points[i + 1])); turn[i] = a.Angle(b);
            if (turn[i] > 3.1) fail("The path turns back at point " + nth(i) + ". Move this point"); if (turn[i] > 1e-6) cut[i] = bend * std::tan(turn[i] / 2);
        }
        for (size_t i = 0; i + 1 < n; ++i) if (cut[i] + cut[i + 1] > pnt(points[i]).Distance(pnt(points[i + 1])) + 1e-7) fail("The radius at point " + nth(cut[i] > cut[i + 1] ? i : i + 1) + " is too large for the parts next to it. Use a smaller radius or move the point");
        gp_Pnt from = pnt(points[0]); auto line = [&](const gp_Pnt& to) { if (from.Distance(to) > 1e-6) w.Add(BRepBuilderAPI_MakeEdge(from, to)); from = to; };
        for (size_t i = 1; i + 1 < n; ++i) {
            const gp_Pnt p = pnt(points[i]); if (turn[i] <= 1e-6) continue; if (cut[i] < 1e-6) { line(p); continue; }
            const gp_Vec a = gp_Vec(pnt(points[i - 1]), p).Normalized(), b = gp_Vec(p, pnt(points[i + 1])).Normalized(); const gp_Pnt s = p.Translated(a * -cut[i]), e = p.Translated(b * cut[i]);
            line(s); w.Add(BRepBuilderAPI_MakeEdge(GC_MakeArcOfCircle(from, a, e).Value())); from = e;
        }
        line(pnt(points[n - 1])); if (!w.IsDone()) fail("The app cannot make a path through these points"); return w.Wire();
    } catch (const Standard_Failure&) { fail("The app cannot make a path through these points"); }
}
gp_Ax3 pipeStart(const TopoDS_Shape& path) {
    BRepTools_WireExplorer e(TopoDS::Wire(path)); BRepAdaptor_Curve c(e.Current()); const bool back = e.Current().Orientation() == TopAbs_REVERSED; gp_Pnt p; gp_Vec t; c.D1(back ? c.LastParameter() : c.FirstParameter(), p, t); if (back) t.Reverse(); t.Normalize();
    gp_Vec y = gp_Vec(0, 0, 1) - t * t.Z(); if (y.Magnitude() < 1e-3) y = gp_Vec(0, 1, 0) - t * t.Y(); return gp_Ax3(p, gp_Dir(t), gp_Dir(y.Crossed(t)));
}
TopoDS_Shape pipe(const TopoDS_Shape& path, double diameter, double wall) {
    if (diameter < 0.01) fail("The diameter must be more than zero"); if (wall < 0) fail("The wall must not be negative"); const double r = diameter / 2; if (wall > 0 && wall > r - 0.005) fail("The wall must be less than half of the diameter");
    const TopoDS_Wire w = TopoDS::Wire(path); std::map<size_t, bool> straight; size_t k = 0;
    for (BRepTools_WireExplorer e(w); e.More(); e.Next()) {
        BRepAdaptor_Curve c(e.Current()); straight[k++] = c.GetType() == GeomAbs_Line;
        if (c.GetType() == GeomAbs_Circle && c.Circle().Radius() < r * 1.001) fail("The radius of the corners must be more than half of the diameter");
    }
    // Two parts of the path that are too near to each other. Along a curve with a correct radius, this is only possible after a half turn. Two straight parts with a common corner can always touch there.
    const double step = r / 2; const auto all = spots(w, step); std::map<std::array<long, 3>, std::vector<size_t>> grid; auto cell = [&](double x) { return (long)std::floor(x / diameter); };
    for (size_t i = 0; i < all.size(); ++i) {
        const Spot& a = all[i]; const long x = cell(a.p.X()), y = cell(a.p.Y()), z = cell(a.p.Z());
        for (long dx = -1; dx <= 1; ++dx) for (long dy = -1; dy <= 1; ++dy) for (long dz = -1; dz <= 1; ++dz) if (auto g = grid.find({x + dx, y + dy, z + dz}); g != grid.end()) for (size_t j : g->second) {
            const Spot& b = all[j]; if (a.at - b.at < M_PI * r * 1.1 || b.p.Distance(a.p) > diameter * 0.98) continue;
            if (a.part == b.part + 1 && straight[a.part] && straight[b.part]) continue; if (a.part == b.part && straight[a.part]) continue;
            fail("The pipe touches itself. Move a point or use a smaller diameter");
        }
        grid[{x, y, z}].push_back(i);
    }
    const gp_Ax3 s = pipeStart(path); auto ring = [&](double q) { return BRepBuilderAPI_MakeWire(BRepBuilderAPI_MakeEdge(gp_Circ(s.Ax2(), q))).Wire(); };
    BRepBuilderAPI_MakeFace f(ring(r), true); if (wall > 0) f.Add(TopoDS::Wire(ring(r - wall).Reversed())); return sweep(f.Face(), path);
}
TopoDS_Shape pipeShape(const TopoDS_Shape& path, const TopoDS_Shape& face, const gp_Ax3& plane) {
    gp_Trsf t; t.SetDisplacement(plane, pipeStart(path)); return sweep(BRepBuilderAPI_Transform(face, t, true).Shape(), path);
}
std::vector<Vec3> pathLine(const TopoDS_Shape& path) {
    std::vector<Vec3> out; if (path.IsNull()) return out;
    for (BRepTools_WireExplorer e(TopoDS::Wire(path)); e.More(); e.Next()) {
        BRepAdaptor_Curve c(e.Current()); const double a = c.FirstParameter(), b = c.LastParameter(); const bool back = e.Current().Orientation() == TopAbs_REVERSED;
        const int n = c.GetType() == GeomAbs_Line ? 1 : c.GetType() == GeomAbs_Circle ? std::max(2, (int)std::ceil((b - a) / (M_PI / 24))) : std::min(2000, 12 * std::max(4, c.NbKnots()));
        for (int i = out.empty() ? 0 : 1; i <= n; ++i) { const gp_Pnt p = c.Value(back ? b + (a - b) * i / n : a + (b - a) * i / n); out.push_back({p.X(), p.Y(), p.Z()}); }
    }
    return out;
}
}
