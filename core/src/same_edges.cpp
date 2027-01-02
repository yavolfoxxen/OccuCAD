// SPDX-License-Identifier: LGPL-2.1-or-later
// The edges of a solid that are the same as the selected edges, for example the four vertical edges of a box.
#include "kernel.h"
#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRep_Tool.hxx>
#include <Geom2d_Curve.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <algorithm>
#include <cmath>
namespace vrcad {
namespace {
gp_Vec outside(const TopoDS_Edge& e, const TopoDS_Face& f) {   // The normal at the middle of the edge, away from the material
    double a, b; Handle(Geom2d_Curve) c = BRep_Tool::CurveOnSurface(e, f, a, b); if (c.IsNull()) return {};
    const gp_Pnt2d q = c->Value((a + b) / 2); gp_Pnt p; gp_Vec u, v; BRepAdaptor_Surface(f).D1(q.X(), q.Y(), p, u, v);
    gp_Vec n = u.Crossed(v); if (n.Magnitude() < 1e-12) return {};
    if (f.Orientation() == TopAbs_REVERSED) n.Reverse(); return n.Normalized();
}
// More than 0: an outer corner. Less than 0: an inner corner.
double corner(const TopoDS_Edge& e, const TopTools_ListOfShape& faces) {
    if (faces.Extent() != 2) return 0;
    const TopoDS_Face f = TopoDS::Face(faces.First()), g = TopoDS::Face(faces.Last());
    for (TopExp_Explorer x(f, TopAbs_EDGE); x.More(); x.Next()) if (x.Current().IsSame(e)) {
        const TopoDS_Edge k = TopoDS::Edge(x.Current()); BRepAdaptor_Curve c(k); gp_Pnt p; gp_Vec t; c.D1((c.FirstParameter() + c.LastParameter()) / 2, p, t);
        if (k.Orientation() == TopAbs_REVERSED) t.Reverse();
        const gp_Vec into = outside(k, f).Crossed(t);   // From the edge into the first face
        return -into.Dot(outside(e, g));
    }
    return 0;
}
}
std::vector<int> sameEdges(const TopoDS_Shape& s, const std::vector<int>& like) {
    TopTools_IndexedMapOfShape edges; TopExp::MapShapes(s, TopAbs_EDGE, edges); TopTools_IndexedDataMapOfShapeListOfShape near; TopExp::MapShapesAndAncestors(s, TopAbs_EDGE, TopAbs_FACE, near);
    std::vector<int> all = sharpEdges(s), out = like; all.insert(all.end(), like.begin(), like.end()); std::sort(all.begin(), all.end()); all.erase(std::unique(all.begin(), all.end()), all.end());
    struct Look { ItemInfo item; double length, side; }; std::vector<Look> looks;
    for (int i : all) { const TopoDS_Edge e = TopoDS::Edge(subEdge(s, i)); looks.push_back({itemInfo(s, {0, i}), edgeSig(s, i).length, corner(e, near.FindFromKey(e))}); }
    for (int i : like) {
        const Look& a = looks[size_t(std::find(all.begin(), all.end(), i) - all.begin())];
        for (size_t k = 0; k < all.size(); ++k) {
            const Look& b = looks[k]; const double far = 1e-4 * std::max(1.0, a.length);
            if (a.item.kind != b.item.kind || std::fabs(a.length - b.length) > far || std::fabs(a.item.radius - b.item.radius) > far || (a.side > 0) != (b.side > 0)) continue;
            if (a.item.hasDir && std::fabs(a.item.dir.x * b.item.dir.x + a.item.dir.y * b.item.dir.y + a.item.dir.z * b.item.dir.z) < 1 - 1e-8) continue;
            out.push_back(all[k]);
        }
    }
    std::sort(out.begin(), out.end()); out.erase(std::unique(out.begin(), out.end()), out.end()); return out;
}
}
