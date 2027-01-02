// SPDX-License-Identifier: LGPL-2.1-or-later
// Changes the size of a solid with a different factor for each axis. For one factor, the session uses a normal movement (gp_Trsf).
#include "kernel.h"
#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <BRepBuilderAPI_GTransform.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepLib.hxx>
#include <BRepTools_ReShape.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <Geom_Plane.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Iterator.hxx>
#include <cmath>
#include <gp_GTrsf.hxx>

namespace vrcad {
// OpenCASCADE makes splines from all planes and lines. This function makes planes and lines again. Thus a sketch, a hole and a pattern can use them.
// "was" is the solid before the change. Its faces and edges have the same sequence.
static TopoDS_Shape simple(const TopoDS_Shape& was, const TopoDS_Shape& now, const gp_GTrsf& g) {
    TopTools_IndexedMapOfShape f0, f1, e0, e1; TopExp::MapShapes(was, TopAbs_FACE, f0); TopExp::MapShapes(now, TopAbs_FACE, f1); TopExp::MapShapes(was, TopAbs_EDGE, e0); TopExp::MapShapes(now, TopAbs_EDGE, e1);
    if (f0.Extent() != f1.Extent() || e0.Extent() != e1.Extent()) return now;
    auto flat = [&](const TopoDS_Shape& f) { return BRepAdaptor_Surface(TopoDS::Face(f), false).GetType() == GeomAbs_Plane; };
    TopTools_IndexedDataMapOfShapeListOfShape at; TopExp::MapShapesAndAncestors(was, TopAbs_EDGE, TopAbs_FACE, at);
    Handle(BRepTools_ReShape) edges = new BRepTools_ReShape, faces = new BRepTools_ReShape;
    for (int i = 1; i <= e0.Extent(); ++i) {   // An edge of a curved face stays a spline, because it also has a curve on that face.
        const TopoDS_Edge e = TopoDS::Edge(e0(i)); if (BRep_Tool::Degenerated(e) || BRepAdaptor_Curve(e).GetType() != GeomAbs_Line) continue;
        bool all = true; for (auto& f : at.FindFromKey(e)) all &= flat(f); if (!all) continue;
        const TopoDS_Edge n = TopoDS::Edge(e1(i).Oriented(TopAbs_FORWARD)); TopoDS_Vertex a, b; TopExp::Vertices(n, a, b); if (a.IsNull() || b.IsNull()) continue;
        BRepBuilderAPI_MakeEdge m(a, b); if (m.IsDone()) edges->Replace(n, m.Edge());
    }
    const TopoDS_Shape lines = edges->Apply(now); TopTools_IndexedMapOfShape f2; TopExp::MapShapes(lines, TopAbs_FACE, f2); if (f2.Extent() != f0.Extent()) return now;
    for (int i = 1; i <= f0.Extent(); ++i) if (flat(f0(i))) {
        const gp_Ax3 p = BRepAdaptor_Surface(TopoDS::Face(f0(i)), false).Plane().Position(); const gp_Vec n = gp_Vec(p.XDirection()).Crossed(gp_Vec(p.YDirection()));
        const gp_Dir d(n.X() / g.Value(1, 1), n.Y() / g.Value(2, 2), n.Z() / g.Value(3, 3)); gp_XYZ o = p.Location().XYZ(); g.Transforms(o);   // The normal has the opposite factors.
        const TopoDS_Face old = TopoDS::Face(f2(i).Oriented(TopAbs_FORWARD)); TopoDS_Face face; BRep_Builder b; b.MakeFace(face, new Geom_Plane(gp_Ax3(gp_Pnt(o), d)), BRep_Tool::Tolerance(old));
        for (TopoDS_Iterator w(old); w.More(); w.Next()) b.Add(face, w.Value());
        faces->Replace(old, face);
    }
    const TopoDS_Shape out = faces->Apply(lines); return BRepCheck_Analyzer(out).IsValid() ? out : now;
}
TopoDS_Shape stretch(const TopoDS_Shape& s, double x, double y, double z, const gp_Pnt& at) {
    try {
        gp_GTrsf g; g.SetValue(1, 1, x); g.SetValue(2, 2, y); g.SetValue(3, 3, z); g.SetTranslationPart(gp_XYZ(at.X() * (1 - x), at.Y() * (1 - y), at.Z() * (1 - z)));
        // A triangle mesh on a spline face stops OpenCASCADE 7.9.3. Thus this uses a copy without meshes.
        BRepBuilderAPI_GTransform m(BRepBuilderAPI_Copy(s, true, false).Shape(), g, true); if (!m.IsDone()) throw KernelError{"The app cannot change the scale of this solid"};
        try {
            TopoDS_Shape now = m.Shape(), out = simple(s, now, g); if (!out.IsSame(now) || BRepCheck_Analyzer(now).IsValid()) return out;
            // Rarely, an edge is farther from its spline face than its tolerance permits. This gives the edge the correct tolerance.
            now = BRepBuilderAPI_Copy(now).Shape(); BRepLib::SameParameter(now, 1e-6, true); out = simple(s, now, g); if (BRepCheck_Analyzer(out).IsValid()) return out;
            // Rarely, two edges that meet smoothly cross each other beside their common corner, by less than 0.000001 mm. A larger tolerance of the corner permits this.
            for (double t : {1e-5, 1e-4, 1e-3}) {
                const TopoDS_Shape q = BRepBuilderAPI_Copy(out).Shape(); BRep_Builder b; const BRepCheck_Analyzer good(q);
                for (TopExp_Explorer f(q, TopAbs_FACE); f.More(); f.Next()) if (!good.IsValid(f.Current())) for (TopExp_Explorer v(f.Current(), TopAbs_VERTEX); v.More(); v.Next()) b.UpdateVertex(TopoDS::Vertex(v.Current()), t);
                if (BRepCheck_Analyzer(q).IsValid()) return q;
            }
            return out;
        } catch (const Standard_Failure&) { return m.Shape(); }
    } catch (const Standard_Failure&) { throw KernelError{"The app cannot change the scale of this solid"}; }
}
}
