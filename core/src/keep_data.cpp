// SPDX-License-Identifier: LGPL-2.1-or-later
#include "keep_data.h"
#include "own_copy.h"
#include <BRep_GCurve.hxx>
#include <BRep_PointRepresentation.hxx>
#include <BRep_TEdge.hxx>
#include <BRep_TFace.hxx>
#include <BRep_TVertex.hxx>
#include <Geom2d_Curve.hxx>
#include <Geom_Curve.hxx>
#include <Geom_Surface.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <unordered_set>
namespace vrcad {
namespace {
bool triangles(const BRep_CurveRepresentation& c) { return c.IsPolygon3D() || c.IsPolygonOnTriangulation() || c.IsPolygonOnSurface(); }   // They belong to the mesh of the face, and the mesh stays.
bool equal(const BRep_CurveRepresentation& a, const BRep_CurveRepresentation& b) {
    if (a.DynamicType() != b.DynamicType() || !(a.Location() == b.Location())) return false;
    if (a.IsCurve3D() && a.Curve3D() != b.Curve3D()) return false;
    if (a.IsCurveOnSurface() && (a.Surface() != b.Surface() || a.PCurve() != b.PCurve())) return false;
    if (a.IsCurveOnClosedSurface() && a.PCurve2() != b.PCurve2()) return false;
    const auto *p = dynamic_cast<const BRep_GCurve*>(&a), *q = dynamic_cast<const BRep_GCurve*>(&b); return !p || !q || (p->First() == q->First() && p->Last() == q->Last());
}
}
KeepData::KeepData(const std::map<int, TopoDS_Shape>& bodies) {
    TopTools_IndexedMapOfShape m; for (auto& [id, b] : bodies) TopExp::MapShapes(b, m);
    std::unordered_set<const TopoDS_TShape*> seen;
    for (int i = 1; i <= m.Extent(); ++i) {
        Item k; k.shape = m(i).TShape(); if (!seen.insert(k.shape.get()).second) continue;
        if (const auto e = Handle(BRep_TEdge)::DownCast(k.shape); !e.IsNull()) { k.tolerance = e->Tolerance(); k.same = e->SameParameter(); k.range = e->SameRange(); for (auto& c : e->Curves()) if (!triangles(*c)) k.data.push_back(c->Copy()); }
        else if (const auto v = Handle(BRep_TVertex)::DownCast(k.shape); !v.IsNull()) { k.tolerance = v->Tolerance(); k.at = v->Pnt(); for (auto& p : v->Points()) k.data.push_back(p); }
        else if (const auto f = Handle(BRep_TFace)::DownCast(k.shape); !f.IsNull()) k.tolerance = f->Tolerance();
        else continue;
        all_.push_back(std::move(k));
    }
}
bool KeepData::changed(const Item& k) {
    size_t n = 0;
    if (const auto e = Handle(BRep_TEdge)::DownCast(k.shape); !e.IsNull()) {
        if (e->Tolerance() != k.tolerance || e->SameParameter() != k.same || e->SameRange() != k.range) return true;
        for (auto& c : e->Curves()) if (!triangles(*c)) { if (n >= k.data.size() || !equal(*c, *Handle(BRep_CurveRepresentation)::DownCast(k.data[n]))) return true; ++n; }
        return n != k.data.size();
    }
    if (const auto v = Handle(BRep_TVertex)::DownCast(k.shape); !v.IsNull()) {
        if (v->Tolerance() != k.tolerance || !v->Pnt().IsEqual(k.at, 0)) return true;
        for (auto& p : v->Points()) { if (n >= k.data.size() || p != k.data[n]) return true; ++n; }
        return n != k.data.size();
    }
    return Handle(BRep_TFace)::DownCast(k.shape)->Tolerance() != k.tolerance;
}
void KeepData::restore(const std::function<void(const std::function<void(TopoDS_Shape&)>&)>& each) {
    std::vector<const Item*> bad; std::unordered_set<const TopoDS_TShape*> which;
    for (auto& k : all_) if (changed(k)) { bad.push_back(&k); which.insert(k.shape.get()); }
    if (bad.empty()) return;
    OwnCopies copies(&which); each([&](TopoDS_Shape& s) { s = copies.of(s); });
    for (const Item* k : bad) {
        if (const auto e = Handle(BRep_TEdge)::DownCast(k->shape); !e.IsNull()) {
            e->Tolerance(k->tolerance); e->SameParameter(k->same); e->SameRange(k->range); auto& l = e->ChangeCurves(); BRep_ListOfCurveRepresentation mesh; for (auto& c : l) if (triangles(*c)) mesh.Append(c);
            l.Clear(); for (auto& c : k->data) l.Append(Handle(BRep_CurveRepresentation)::DownCast(c)); l.Append(mesh);
        } else if (const auto v = Handle(BRep_TVertex)::DownCast(k->shape); !v.IsNull()) {
            v->Tolerance(k->tolerance); v->Pnt(k->at); auto& l = v->ChangePoints(); l.Clear(); for (auto& p : k->data) l.Append(Handle(BRep_PointRepresentation)::DownCast(p));
        } else Handle(BRep_TFace)::DownCast(k->shape)->Tolerance(k->tolerance);
    }
}
}
