// SPDX-License-Identifier: LGPL-2.1-or-later
// A fillet with two radii: the radius changes smoothly from one end of each chain of smooth edges to the other end.
#include "kernel.h"
#include <BRepAdaptor_Curve.hxx>
#include <BRepFilletAPI_MakeFillet.hxx>
#include <BRep_Tool.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Vertex.hxx>
#include <cmath>
#include <set>
namespace vrcad {
namespace {
struct Chain { int contour = 0; gp_Pnt from, to; Vec3 along; };   // along: the direction at the middle of the edge, from the start of the chain to its end
// The smooth chain of an edge. It starts at the end that is lower, then more to the front, then more to the left.
Chain chainOf(const BRepFilletAPI_MakeFillet& f, const TopoDS_Edge& edge) {
    Chain c; c.contour = f.Contour(edge); if (!c.contour) throw KernelError("An edge was not found. Delete this feature and select the edges again");
    if (f.ClosedAndTangent(c.contour) || f.Closed(c.contour)) throw KernelError("Two radii need an edge with two ends. These edges make a closed ring");
    c.from = BRep_Tool::Pnt(f.FirstVertex(c.contour)); c.to = BRep_Tool::Pnt(f.LastVertex(c.contour)); int k = 1; while (!f.Edge(c.contour, k).IsSame(edge)) ++k;
    const TopoDS_Edge q = f.Edge(c.contour, k); TopoDS_Vertex a, b; TopExp::Vertices(q, a, b, true); const BRepAdaptor_Curve u(q); gp_Pnt p; gp_Vec v; u.D1((u.FirstParameter() + u.LastParameter()) / 2, p, v); if (v.Magnitude() < 1e-9) v = gp_Vec(c.from, c.to); else v.Normalize();
    if (q.Orientation() == TopAbs_REVERSED) v.Reverse();
    if (f.Abscissa(c.contour, a) > f.Abscissa(c.contour, b)) v.Reverse();
    c.along = {v.X(), v.Y(), v.Z()}; return c;
}
bool turned(const Chain& c, const Vec3* old) {
    if (old) return c.along.x * old->x + c.along.y * old->y + c.along.z * old->z < 0;
    const double d[3] = {c.to.Z() - c.from.Z(), c.to.Y() - c.from.Y(), c.to.X() - c.from.X()}; for (double x : d) if (std::fabs(x) > 1e-6) return x < 0;
    return false;
}
}
void addTwoRadii(BRepFilletAPI_MakeFillet& f, const TopoDS_Shape& s, const std::vector<EdgeSig>& e, double first, double last, bool flip, std::vector<Vec3>& along) {
    TopTools_IndexedMapOfShape m; TopExp::MapShapes(s, TopAbs_EDGE, m); const bool known = along.size() == e.size(); std::vector<Vec3> now; std::set<int> done;
    for (size_t i = 0; i < e.size(); ++i) {
        const TopoDS_Edge edge = TopoDS::Edge(m(e[i].index)); if (!f.Contour(edge)) f.Add(edge);
        Chain c = chainOf(f, edge); const bool back = turned(c, known ? &along[i] : nullptr); if (back) c.along = {-c.along.x, -c.along.y, -c.along.z};
        now.push_back(c.along); if (!done.insert(c.contour).second) continue;   // It continues smoothly from an edge before it.
        f.SetRadius(back != flip ? last : first, c.contour, f.FirstVertex(c.contour)); f.SetRadius(back != flip ? first : last, c.contour, f.LastVertex(c.contour));
    }
    along = now;
}
Vec3 filletEnd(const TopoDS_Shape& s, int edge, const Vec3& along, bool end) {
    BRepFilletAPI_MakeFillet f(s); TopTools_IndexedMapOfShape m; TopExp::MapShapes(s, TopAbs_EDGE, m); const TopoDS_Edge e = TopoDS::Edge(m(edge)); f.Add(e);
    const Chain c = chainOf(f, e); const gp_Pnt p = turned(c, &along) == end ? c.from : c.to; return {p.X(), p.Y(), p.Z()};
}
}
