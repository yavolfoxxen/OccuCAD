// SPDX-License-Identifier: LGPL-2.1-or-later
// "Shell" for a solid with the same outline at each height, for example a pad or a gear. Its hollow space is a pad of the smaller outline.
// The general function of OpenCASCADE compares all pairs of walls in 3D. This needs seconds or minutes if the walls are curved, and it gives no result where two walls meet, as in a narrow tooth.
#include "kernel.h"
#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepTools.hxx>
#include <GCPnts_TangentialDeflection.hxx>
#include <Standard_Failure.hxx>
#include <TColStd_Array1OfReal.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <algorithm>
#include <cmath>
namespace vrcad {
namespace {
std::vector<std::vector<gp_Pnt>> linesOf(const TopoDS_Shape& s) {
    TopTools_IndexedMapOfShape m; TopExp::MapShapes(s, TopAbs_EDGE, m); std::vector<std::vector<gp_Pnt>> out;
    for (int i = 1; i <= m.Extent(); ++i) { BRepAdaptor_Curve c(TopoDS::Edge(m(i))); GCPnts_TangentialDeflection p(c, 0.1, 0.001); std::vector<gp_Pnt> l; for (int j = 1; j <= p.NbPoints(); ++j) l.push_back(p.Value(j)); out.push_back(l); }
    return out;
}
// True if each point of the smaller outline has the distance t from the outline. The short lines of linesOf() are near the curves, but not exactly on them.
bool exactWall(const TopoDS_Shape& in, const TopoDS_Shape& outline, double t) {
    const auto a = linesOf(in), b = linesOf(outline);
    for (auto& l : a) for (auto& p : l) {
        double best = 1e300; for (auto& k : b) for (size_t i = 0; i + 1 < k.size(); ++i) { const gp_Vec d(k[i], k[i + 1]), q(k[i], p); const double n = d.SquareMagnitude(), u = n > 0 ? std::clamp(q.Dot(d) / n, 0.0, 1.0) : 0; best = std::min(best, (q - d * u).SquareMagnitude()); }
        if (const double d = std::sqrt(best) - t; std::fabs(d) > 0.01) return false;
    }
    return !a.empty();
}
// The exact volume of a solid that has only walls parallel to "up" and flat ends. The walls give no volume if we integrate along "up", thus only the areas of the ends are necessary.
// exactVolume() gives the same, but needs up to 1 s for spline walls.
double prismVolume(const TopoDS_Shape& s, const gp_Dir& up, const gp_Pnt& at) {
    static const double x[4] = {0.1834346424956498, 0.5255324099163290, 0.7966664774136267, 0.9602898564975363}, w[4] = {0.3626837833783620, 0.3137066458778873, 0.2223810344533745, 0.1012285362903763}; double sum = 0;   // Gauss with 8 points
    for (TopExp_Explorer f(s, TopAbs_FACE); f.More(); f.Next()) {
        const TopoDS_Face face = TopoDS::Face(f.Current()); const BRepAdaptor_Surface a(face, false); if (a.GetType() != GeomAbs_Plane) continue;
        const gp_Pln p = a.Plane(); gp_Dir n = p.Position().Direct() ? p.Axis().Direction() : p.Axis().Direction().Reversed(); if (face.Orientation() == TopAbs_REVERSED) n.Reverse(); if (std::fabs(n.Dot(up)) < 0.5) continue;
        const gp_Pnt o = p.Location(); double area = 0;
        for (TopExp_Explorer e(face.Oriented(TopAbs_FORWARD), TopAbs_EDGE); e.More(); e.Next()) {
            const TopoDS_Edge q = TopoDS::Edge(e.Current()); if (q.Orientation() != TopAbs_FORWARD && q.Orientation() != TopAbs_REVERSED) continue;
            const BRepAdaptor_Curve c(q); TColStd_Array1OfReal part(1, c.NbIntervals(GeomAbs_CN) + 1); c.Intervals(part, GeomAbs_CN); double one = 0;
            for (int i = 1; i < part.Upper(); ++i) for (int k = 0; k < 4; ++k) { const double h = (part(i + 1) - part(i)) / 8, m = part(i) + h * (2 * k + 1); for (int g = 0; g < 8; ++g) { gp_Pnt z; gp_Vec d; c.D1(m + (g & 1 ? 1 : -1) * h * x[g >> 1], z, d); one += w[g >> 1] * h * gp_Vec(o, z).Crossed(d).Dot(gp_Vec(up)) / 2; } }
            area += q.Orientation() == TopAbs_REVERSED ? -one : one;
        }
        sum += (n.Dot(up) > 0 ? 1 : -1) * std::fabs(area) * gp_Vec(at, o).Dot(gp_Vec(up));
    }
    return sum;
}
}
bool curvedWalls(const TopoDS_Shape& s) {
    for (TopExp_Explorer e(s, TopAbs_FACE); e.More(); e.Next()) if (const auto t = BRepAdaptor_Surface(TopoDS::Face(e.Current()), false).GetType(); t != GeomAbs_Plane && t != GeomAbs_Cylinder && t != GeomAbs_Cone && t != GeomAbs_Sphere && t != GeomAbs_Torus) return true;
    return false;
}
TopoDS_Shape prismShell(const TopoDS_Shape& s, const std::vector<int>& open, double t, bool* thick) {
    try {
        TopTools_IndexedMapOfShape m; TopExp::MapShapes(s, TopAbs_FACE, m); if (open.empty() || open.size() > 2) return {};
        for (int i : open) if (i < 1 || i > m.Extent()) return {};
        const FaceInfo top = faceInfo(s, open[0]); if (!top.planar) return {};
        const gp_Dir up(top.normal.x, top.normal.y, top.normal.z); const gp_Pnt at(top.origin.x, top.origin.y, top.origin.z); double height = 0; int bottom = 0;
        for (int i = 1; i <= m.Extent(); ++i) {
            if (i == open[0]) continue;
            const TopoDS_Face f = TopoDS::Face(m(i)); const BRepAdaptor_Surface a(f); double u0, u1, v0, v1; BRepTools::UVBounds(f, u0, u1, v0, v1); bool wall = true;
            for (int j = 0; j < 16 && wall; ++j) { gp_Pnt p; gp_Vec du, dv; a.D1(u0 + (u1 - u0) * ((j & 3) + 0.5) / 4, v0 + (v1 - v0) * ((j >> 2) + 0.5) / 4, p, du, dv); const gp_Vec n = du.Crossed(dv); wall = n.Magnitude() > 1e-12 && std::fabs(n.Dot(gp_Vec(up))) < 1e-5 * n.Magnitude(); }
            if (wall) continue;
            if (bottom || a.GetType() != GeomAbs_Plane) return {};
            const FaceInfo q = faceInfo(s, i); if (q.normal.x * up.X() + q.normal.y * up.Y() + q.normal.z * up.Z() > -1 + 1e-9) return {};
            bottom = i; height = -gp_Vec(at, gp_Pnt(q.origin.x, q.origin.y, q.origin.z)).Dot(gp_Vec(up));
        }
        const bool through = open.size() == 2; if (!bottom || (through && open[1] != bottom) || height <= 1e-6) return {};
        const TopoDS_Shape outline = subFace(s, open[0]); const double v = volume(s);
        if (std::fabs(volume(extrude(outline, up, 0, -height)) - v) > 1e-6 * v) return {};
        const TopoDS_Shape in = smallerArea(outline, t); if (in.IsNull() || !TopExp_Explorer(in, TopAbs_FACE).More() || (!through && height <= t * (1 + 1e-9))) { if (thick) *thick = true; return {}; }
        if (!exactWall(in, outline, t)) return {};
        const double deep = through ? height : height - t; const TopoDS_Shape space = extrude(in, up, 0, -deep); const double w = prismVolume(space, up, at); if (!(w > 0)) return {};
        const TopoDS_Shape r = boolean(s, space, '-');
        const double all = prismVolume(s, up, at); return BRepCheck_Analyzer(r).IsValid() && std::fabs(prismVolume(r, up, at) - (all - w)) < 1e-5 * all ? r : TopoDS_Shape();
    } catch (const KernelError&) {} catch (const Standard_Failure&) {}
    return {};
}
}
