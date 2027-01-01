// SPDX-License-Identifier: LGPL-2.1-or-later
// "Shell" for a solid with the same outline at each height, for example a pad or a gear. Its hollow space is a pad of the smaller outline.
// The general function of OpenCASCADE compares all pairs of walls in 3D. This needs seconds or minutes if the walls are curved, and it gives no result where two walls meet, as in a narrow tooth.
#include "kernel.h"
#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepTools.hxx>
#include <BRepTools_WireExplorer.hxx>
#include <BRep_Tool.hxx>
#include <BRep_Builder.hxx>
#include <GCPnts_TangentialDeflection.hxx>
#include <GeomAdaptor_Curve.hxx>
#include <GeomConvert_ApproxCurve.hxx>
#include <Geom_BSplineCurve.hxx>
#include <Geom_TrimmedCurve.hxx>
#include <ShapeFix_Face.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Vertex.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Pln.hxx>
#include <algorithm>
#include <cmath>
namespace vrcad {
namespace {
// The function for a smaller outline gives offset curves, and their copies on the plane are not exact. Thus each of them becomes a spline with the same ends.
TopoDS_Face clean(const TopoDS_Face& f) {
    TopTools_IndexedMapOfShape v; TopExp::MapShapes(f, TopAbs_VERTEX, v); std::vector<TopoDS_Vertex> own; for (int i = 1; i <= v.Extent(); ++i) own.push_back(BRepBuilderAPI_MakeVertex(BRep_Tool::Pnt(TopoDS::Vertex(v(i)))).Vertex());
    auto wire = [&](const TopoDS_Wire& w) {
        BRepBuilderAPI_MakeWire m;
        for (BRepTools_WireExplorer e(w, f); e.More(); e.Next()) {
            const TopoDS_Edge q = e.Current(); double a, b; Handle(Geom_Curve) c = BRep_Tool::Curve(q, a, b); if (c.IsNull()) throw KernelError{"no curve"};
            if (GeomAdaptor_Curve(c).GetType() == GeomAbs_OffsetCurve || GeomAdaptor_Curve(c).GetType() == GeomAbs_OtherCurve) { GeomConvert_ApproxCurve x(new Geom_TrimmedCurve(c, a, b), 1e-6, GeomAbs_C1, 100, 8); if (!x.HasResult()) throw KernelError{"no curve"}; c = x.Curve(); a = c->FirstParameter(); b = c->LastParameter(); }
            const int i = v.FindIndex(TopExp::FirstVertex(q)), j = v.FindIndex(TopExp::LastVertex(q)); BRepBuilderAPI_MakeEdge g(c, own[(size_t)i - 1], own[(size_t)j - 1], a, b);
            if (!g.IsDone()) { BRep_Builder k; for (auto [n, u] : {std::pair{i, a}, std::pair{j, b}}) k.UpdateVertex(own[(size_t)n - 1], own[(size_t)n - 1].IsNull() ? 0 : 1e-7 + c->Value(u).Distance(BRep_Tool::Pnt(own[(size_t)n - 1]))); g = BRepBuilderAPI_MakeEdge(c, own[(size_t)i - 1], own[(size_t)j - 1], a, b); }
            if (!g.IsDone()) throw KernelError{"no edge"};
            m.Add(TopoDS::Edge(g.Edge().Oriented(q.Orientation()))); if (!m.IsDone()) throw KernelError{"no outline"};
        }
        return m.Wire();
    };
    const TopoDS_Wire o = BRepTools::OuterWire(f); BRepBuilderAPI_MakeFace m(BRepAdaptor_Surface(f).Plane(), wire(o), true);
    for (TopExp_Explorer e(f, TopAbs_WIRE); e.More(); e.Next()) if (!e.Current().IsSame(o)) m.Add(wire(TopoDS::Wire(e.Current())));
    ShapeFix_Face x(m.Face()); x.FixOrientation(); return x.Face();
}
std::vector<std::vector<gp_Pnt>> linesOf(const TopoDS_Shape& s) {
    TopTools_IndexedMapOfShape m; TopExp::MapShapes(s, TopAbs_EDGE, m); std::vector<std::vector<gp_Pnt>> out;
    for (int i = 1; i <= m.Extent(); ++i) { BRepAdaptor_Curve c(TopoDS::Edge(m(i))); GCPnts_TangentialDeflection p(c, 0.1, 0.001); std::vector<gp_Pnt> l; for (int j = 1; j <= p.NbPoints(); ++j) l.push_back(p.Value(j)); out.push_back(l); }
    return out;
}
// True if each point of the smaller outline has the distance t from the outline. Where two walls meet at a small angle, OpenCASCADE uses short lines, and the wall can be 0.02 mm thicker there.
bool exactWall(const TopoDS_Shape& in, const TopoDS_Shape& outline, double t) {
    const auto a = linesOf(in), b = linesOf(outline);
    for (auto& l : a) for (auto& p : l) {
        double best = 1e300; for (auto& k : b) for (size_t i = 0; i + 1 < k.size(); ++i) { const gp_Vec d(k[i], k[i + 1]), q(k[i], p); const double n = d.SquareMagnitude(), u = n > 0 ? std::clamp(q.Dot(d) / n, 0.0, 1.0) : 0; best = std::min(best, (q - d * u).SquareMagnitude()); }
        if (const double d = std::sqrt(best) - t; d < -0.003 || d > 0.02 + 0.01 * t) return false;
    }
    return !a.empty();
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
        // The function for the smaller outline can be incorrect without an error. Thus measure it.
        BRep_Builder k; TopoDS_Compound area; k.MakeCompound(area); for (TopExp_Explorer e(in, TopAbs_FACE); e.More(); e.Next()) k.Add(area, clean(TopoDS::Face(e.Current())));
        if (!exactWall(area, outline, t)) return {};
        const double deep = through ? height : height - t; const TopoDS_Shape space = extrude(area, up, 0, -deep); const double w = volume(space); if (!(w > 0)) return {};
        const TopoDS_Shape r = boolean(s, space, '-');
        return BRepCheck_Analyzer(r).IsValid() && std::fabs(volume(r) - (v - w)) < 1e-6 * v ? r : TopoDS_Shape();
    } catch (const KernelError&) {} catch (const Standard_Failure&) {}
    return {};
}
}
