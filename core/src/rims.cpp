// SPDX-License-Identifier: LGPL-2.1-or-later
// OpenCASCADE cannot make a chamfer at a cone if the circle of the edge goes in the opposite direction to the cone. This file turns such circles. The shape does not change.
#include "kernel.h"
#include <BRepAdaptor_Surface.hxx>
#include <BRepTools_ReShape.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <Geom2d_Circle.hxx>
#include <Geom2d_Line.hxx>
#include <Geom_Circle.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Vertex.hxx>
namespace vrcad {
TopoDS_Shape turnedRims(const TopoDS_Shape& s) {
    TopTools_IndexedDataMapOfShapeListOfShape all; TopExp::MapShapesAndAncestors(s, TopAbs_EDGE, TopAbs_FACE, all); BRepTools_ReShape out; bool found = false; const BRep_Builder b;
    for (int i = 1; i <= all.Extent(); ++i) {
        const TopoDS_Edge e = TopoDS::Edge(all.FindKey(i).Oriented(TopAbs_FORWARD)); if (BRep_Tool::Degenerated(e)) continue;
        double from, to; TopLoc_Location at; const Handle(Geom_Circle) c = Handle(Geom_Circle)::DownCast(BRep_Tool::Curve(e, at, from, to)); if (c.IsNull()) continue;
        bool against = false; for (auto& f : all(i)) { const TopoDS_Face k = TopoDS::Face(f); if (BRepAdaptor_Surface(k, false).GetType() != GeomAbs_Cone) continue; double p, q; const Handle(Geom2d_Curve) l = BRep_Tool::CurveOnSurface(e, k, p, q); against |= !l.IsNull() && l->Value(q).X() < l->Value(p).X(); }
        if (!against) continue;
        TopoDS_Edge n; b.MakeEdge(n, Handle(Geom_Curve)::DownCast(c->Reversed()), at, BRep_Tool::Tolerance(e)); const double first = c->ReversedParameter(to), last = c->ReversedParameter(from);
        TopoDS_Vertex x, y; TopExp::Vertices(e, x, y); b.Add(n, y.Oriented(TopAbs_FORWARD)); b.Add(n, x.Oriented(TopAbs_REVERSED)); bool good = true;
        for (auto& f : all(i)) {
            const TopoDS_Face k = TopoDS::Face(f.Oriented(TopAbs_FORWARD)); double p, q; const Handle(Geom2d_Curve) l = BRep_Tool::CurveOnSurface(e, k, p, q); Handle(Geom2d_Curve) r;
            if (const Handle(Geom2d_Line) d = Handle(Geom2d_Line)::DownCast(l); !d.IsNull()) { const gp_Dir2d v = d->Direction().Reversed(); r = new Geom2d_Line(l->Value(q).Translated(gp_Vec2d(v) * -first), v); } else if (!Handle(Geom2d_Circle)::DownCast(l).IsNull()) r = Handle(Geom2d_Curve)::DownCast(l->Reversed());
            good = !r.IsNull() && !BRep_Tool::IsClosed(e, k); if (!good) break;
            b.UpdateEdge(n, r, k, BRep_Tool::Tolerance(e));
        }
        if (!good) continue;
        b.Range(n, first, last); b.SameParameter(n, true); b.SameRange(n, true); out.Replace(e, n.Reversed()); found = true;
    }
    return found ? out.Apply(s) : TopoDS_Shape();
}
}
