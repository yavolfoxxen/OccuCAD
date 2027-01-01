// SPDX-License-Identifier: LGPL-2.1-or-later
// Finds if two solids touch. The exact distance between two threads can need some minutes in OpenCASCADE. Thus the triangles show first where the solids are near.
#include "kernel.h"
#include <Bnd_Box.hxx>
#include <BRep_Tool.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepExtrema_ShapeProximity.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <Standard_Failure.hxx>
#include <TColStd_PackedMapOfInteger.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopTools_IndexedMapOfShape.hxx>

namespace vrcad {
namespace {
constexpr double kNear = 1e-4;
bool near(const TopoDS_Shape& a, const TopoDS_Shape& b) { BRepExtrema_DistShapeShape d(a, b); return d.IsDone() && d.NbSolution() && d.Value() < kNear; }
bool freeForm(const TopoDS_Shape& s) {
    for (TopExp_Explorer e(s, TopAbs_FACE); e.More(); e.Next()) if (BRepAdaptor_Surface(TopoDS::Face(e.Current()), false).GetType() >= GeomAbs_BezierSurface) return true;
    return false;
}
bool cornerIn(const TopoDS_Shape& from, const TopoDS_Shape& s) {
    TopTools_IndexedMapOfShape v; TopExp::MapShapes(from, TopAbs_VERTEX, v); Bnd_Box box; BRepBndLib::Add(s, box); box.Enlarge(kNear);
    for (TopExp_Explorer e(s, TopAbs_SOLID); e.More(); e.Next()) {
        BRepClass3d_SolidClassifier in(e.Current()); int n = 0;
        for (int i = 1; i <= v.Extent() && n < 20; ++i) {
            const gp_Pnt p = BRep_Tool::Pnt(TopoDS::Vertex(v(i))); if (box.IsOut(p)) continue;
            ++n; in.Perform(p, kNear / 10); if (in.State() == TopAbs_IN || in.State() == TopAbs_ON) return true;
        }
    }
    return false;
}
}
bool touches(const TopoDS_Shape& a, const TopoDS_Shape& b) {
    if (!boxesMeet(a, b)) return false;
    try {
        if (!freeForm(a) && !freeForm(b)) return near(a, b);
        if (cornerIn(b, a) || cornerIn(a, b)) return true;
        constexpr double kError = 0.05;   // The distance between the triangles and the surface
        auto mesh = [](const TopoDS_Shape& s) { const TopoDS_Shape c = BRepBuilderAPI_Copy(s, false, false).Shape(); BRepMesh_IncrementalMesh m(c, kError, false, 0.3); return c; };
        BRepExtrema_ShapeProximity p(4 * kError); if (!p.LoadShape1(mesh(a)) || !p.LoadShape2(mesh(b))) return near(a, b);
        p.Perform(); if (!p.IsDone()) return false;   // No triangles are near each other.
        for (BRepExtrema_MapOfIntegerPackedMapOfInteger::Iterator i(p.OverlapSubShapes1()); i.More(); i.Next())
            for (TColStd_PackedMapOfInteger::Iterator j(i.Value()); j.More(); j.Next()) if (near(p.GetSubShape1(i.Key()), p.GetSubShape2(j.Key()))) return true;
        return false;
    } catch (const Standard_Failure&) { throw KernelError{"Search for the solid did not work"}; }
}
}
