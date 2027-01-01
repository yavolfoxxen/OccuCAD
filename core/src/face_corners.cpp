// SPDX-License-Identifier: LGPL-2.1-or-later
// The corners of a flat face, for holes that have the same distance from the edges at each corner.
#include "kernel.h"
#include <BRepAdaptor_Curve.hxx>
#include <BRepTools.hxx>
#include <BRepTools_WireExplorer.hxx>
#include <BRep_Tool.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Vertex.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Circ.hxx>
#include <algorithm>
#include <cmath>
namespace vrcad {
namespace {
struct Side { int edge; V2 a, b; bool line; };
double cross(V2 a, V2 b) { return a.x * b.y - a.y * b.x; }
V2 unit(V2 a, V2 b) { const double l = std::hypot(b.x - a.x, b.y - a.y); return l > 1e-9 ? V2{(b.x - a.x) / l, (b.y - a.y) / l} : V2{}; }
}
FaceCorners faceCorners(const TopoDS_Shape& s, int face) {
    const FaceInfo info = faceInfo(s, face); if (!info.planar) throw KernelError{"Select a flat face"};
    TopTools_IndexedMapOfShape faces, edges; TopExp::MapShapes(s, TopAbs_FACE, faces); TopExp::MapShapes(s, TopAbs_EDGE, edges);
    const gp_Dir x(info.xdir.x, info.xdir.y, info.xdir.z), y = gp_Dir(info.normal.x, info.normal.y, info.normal.z).Crossed(x);
    auto flat = [&](const gp_Pnt& p) { const gp_Vec v(gp_Pnt(info.origin.x, info.origin.y, info.origin.z), p); return V2{v.Dot(gp_Vec(x)), v.Dot(gp_Vec(y))}; };
    const TopoDS_Face f = TopoDS::Face(faces(face)); const TopoDS_Wire w = BRepTools::OuterWire(f);
    FaceCorners out; if (w.IsNull()) return out;
    std::vector<Side> l; double area = 0; bool round = true;
    for (TopExp_Explorer e(f, TopAbs_EDGE); e.More(); e.Next()) {
        const BRepAdaptor_Curve c(TopoDS::Edge(e.Current())); if (c.GetType() != GeomAbs_Circle) continue;
        const V2 m = flat(c.Circle().Location());
        if (std::none_of(out.centers.begin(), out.centers.end(), [&](const RoundEdge& q) { return std::hypot(q.center.x - m.x, q.center.y - m.y) < 1e-6; })) out.centers.push_back({edges.FindIndex(e.Current()), m});
    }
    for (BRepTools_WireExplorer e(w, f); e.More(); e.Next()) {
        const BRepAdaptor_Curve c(e.Current()); const V2 a = flat(BRep_Tool::Pnt(e.CurrentVertex()));
        l.push_back({edges.FindIndex(e.Current()), a, a, c.GetType() == GeomAbs_Line});
        if (c.GetType() != GeomAbs_Circle) { round = false; continue; }
        const V2 m = flat(c.Circle().Location()); const double r = c.Circle().Radius();
        if (out.edge && (std::hypot(m.x - out.center.x, m.y - out.center.y) > 1e-6 || std::abs(r - out.radius) > 1e-6)) round = false;
        if (!out.edge) out.edge = l.back().edge, out.center = m, out.radius = r;
    }
    if (!round) out.edge = 0, out.radius = 0, out.center = {};
    const size_t n = l.size(); for (size_t i = 0; i < n; ++i) l[i].b = l[(i + 1) % n].a;
    for (auto& q : l) area += cross(q.a, q.b);
    const double side = area < 0 ? -1 : 1;   // The material is on the left of a line (1) or on the right.
    std::vector<double> used(n, 0), from(n, 0), to(n, 0); std::vector<char> hasFrom(n, 0), hasTo(n, 0);
    for (size_t i = 0; i < n && n > 1; ++i) {
        size_t k = (i + 1) % n; if (!l[i].line) continue;
        if (!l[k].line) k = (k + 1) % n;   // One curve, for example a fillet, can be between the two lines.
        if (!l[k].line || k == i) continue;
        const V2 p = unit(l[i].a, l[i].b), q = unit(l[k].a, l[k].b); const double turn = cross(p, q) * side; if (turn < 0.17) continue;   // 10 degrees
        const double t = cross({l[k].a.x - l[i].a.x, l[k].a.y - l[i].a.y}, q) / cross(p, q); const V2 at{l[i].a.x + p.x * t, l[i].a.y + p.y * t};
        out.corners.push_back({at, l[i].edge, l[k].edge, {-p.y * side, p.x * side}, {-q.y * side, q.x * side}});
        const double run = turn / (1 + p.x * q.x + p.y * q.y);   // A point at the distance d from the two lines is d * run from the corner, along each line.
        to[i] = run; hasTo[i] = 1; from[k] = run; hasFrom[k] = 1;
        l[i].b = at; l[k].a = at;
    }
    for (size_t i = 0; i < n; ++i) if (hasFrom[i] || hasTo[i]) { const double d = std::hypot(l[i].b.x - l[i].a.x, l[i].b.y - l[i].a.y) / (from[i] + to[i]); out.most = out.most > 0 ? std::min(out.most, d) : d; }
    return out;
}
}
