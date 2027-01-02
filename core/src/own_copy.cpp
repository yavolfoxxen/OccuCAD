// SPDX-License-Identifier: LGPL-2.1-or-later
#include "own_copy.h"
#include <BRep_Builder.hxx>
#include <BRep_GCurve.hxx>
#include <BRep_TEdge.hxx>
#include <BRep_TFace.hxx>
#include <BRep_TVertex.hxx>
#include <Geom_Surface.hxx>
#include <Poly_Triangulation.hxx>
#include <TopoDS_Iterator.hxx>
namespace vrcad {
TopoDS_Shape OwnCopies::of(const TopoDS_Shape& s) { if (s.IsNull()) return s; TopoDS_Shape r = s; r.TShape(copy(s)); return r; }
void OwnCopies::done() { std::erase_if(all_, [&](auto& k) { return k.second.run != run_; }); ++run_; }
const Handle(TopoDS_TShape)& OwnCopies::copy(const TopoDS_Shape& s) {
    const Handle(TopoDS_TShape)& t = s.TShape(); if (auto i = all_.find(t.get()); i != all_.end() && i->second.run == run_) return i->second.to;
    Item n; n.from = t; n.run = run_; std::vector<TopoDS_Shape> parts;
    TopoDS_Shape plain; plain.TShape(t);   // Without the position and the direction of "s"
    for (TopoDS_Iterator e(plain, false, false); e.More(); e.Next()) { TopoDS_Shape p = e.Value(); p.TShape(copy(e.Value())); parts.push_back(p); n.parts.push_back(p.TShape().get()); }
    if (only_ && !only_->count(t.get())) {
        size_t i = 0; bool same = true; for (TopoDS_Iterator e(plain, false, false); e.More(); e.Next()) same &= e.Value().TShape() == parts[i++].TShape();
        if (same) { n.to = t; return (all_[t.get()] = std::move(n)).to; }
    }
    const auto type = t->ShapeType(); Handle(BRep_TEdge) edge; Handle(BRep_TFace) face; Handle(BRep_TVertex) vertex;
    if (type == TopAbs_EDGE) { edge = Handle(BRep_TEdge)::DownCast(t); n.tolerance = edge->Tolerance(); for (auto& c : edge->Curves()) { n.data.push_back(c); if (const auto g = Handle(BRep_GCurve)::DownCast(c); !g.IsNull()) { n.ranges.push_back(g->First()); n.ranges.push_back(g->Last()); } } }
    else if (type == TopAbs_FACE) { face = Handle(BRep_TFace)::DownCast(t); n.tolerance = face->Tolerance(); n.data.push_back(face->Surface()); n.data.push_back(face->ActiveTriangulation()); }
    else if (type == TopAbs_VERTEX) { vertex = Handle(BRep_TVertex)::DownCast(t); n.tolerance = vertex->Tolerance(); for (auto& p : vertex->Points()) n.data.push_back(p); }
    if (auto i = all_.find(t.get()); i != all_.end() && i->second.tolerance == n.tolerance && i->second.data == n.data && i->second.ranges == n.ranges && i->second.parts == n.parts) { i->second.run = run_; return i->second.to; }
    n.to = t->EmptyCopy(); TopoDS_Shape r; r.TShape(n.to); BRep_Builder b;
    for (auto& p : parts) b.Add(r, p);
    if (!edge.IsNull()) {
        const Handle(BRep_TEdge) e = Handle(BRep_TEdge)::DownCast(n.to); auto& l = e->ChangeCurves(); l.Clear(); for (auto& c : edge->Curves()) l.Append(c->Copy());
        e->SameParameter(edge->SameParameter()); e->SameRange(edge->SameRange()); e->Degenerated(edge->Degenerated());
    } else if (!face.IsNull()) {
        const Handle(BRep_TFace) f = Handle(BRep_TFace)::DownCast(n.to); f->NaturalRestriction(face->NaturalRestriction()); if (!face->ActiveTriangulation().IsNull()) f->Triangulation(face->ActiveTriangulation());
    } else if (!vertex.IsNull()) Handle(BRep_TVertex)::DownCast(n.to)->ChangePoints() = vertex->Points();
    n.to->Free(t->Free()); n.to->Modified(t->Modified()); n.to->Checked(t->Checked()); n.to->Orientable(t->Orientable()); n.to->Closed(t->Closed()); n.to->Infinite(t->Infinite()); n.to->Convex(t->Convex());
    return (all_[t.get()] = std::move(n)).to;
}
}
