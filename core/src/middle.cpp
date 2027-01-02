// SPDX-License-Identifier: LGPL-2.1-or-later
// The middle of shapes in a sketch, and the middle of the flat face below them. The middle is that of the box around them, along the axes of the sketch.
#include "kernel.h"
#include "sketch.h"
#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <Bnd_Box.hxx>
#include <TopExp.hxx>
#include <TopLoc_Location.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <algorithm>
#include <cmath>
namespace vrcad {
bool shapesMiddle(const Sketch& s, const std::vector<int>& ids, V2& at) {
    double x0 = 1e300, y0 = 1e300, x1 = -1e300, y1 = -1e300;
    auto add = [&](V2 p) { x0 = std::min(x0, p.x); y0 = std::min(y0, p.y); x1 = std::max(x1, p.x); y1 = std::max(y1, p.y); };
    for (int id : ids) {
        const Geometry* g = s.geo(id); if (!g) continue;
        if (g->outline.empty()) { for (V2 p : g->polyline(1000)) add(p); continue; }
        for (auto& contour : g->outline) {   // Letters: the base line does not count.
            V2 last; for (auto& q : contour) {
                const V2 a = last, c = q.c, p = q.p; last = p;
                if (q.curve) for (int i = 1; i < 32; ++i) { const double t = i / 32.0, u = 1 - t; add(g->onText({u * u * a.x + 2 * u * t * c.x + t * t * p.x, u * u * a.y + 2 * u * t * c.y + t * t * p.y})); }
                add(g->onText(p));
            }
        }
    }
    if (x0 > x1) return false;
    at = {(x0 + x1) / 2, (y0 + y1) / 2}; return true;
}
bool faceMiddle(const TopoDS_Shape& s, const gp_Ax3& plane, V2 near, V2& at, double& distance) {
    gp_Trsf flat; flat.SetTransformation(plane); const TopoDS_Shape q = s.Moved(TopLoc_Location(flat)); bool found = false;
    const TopoDS_Shape point = BRepBuilderAPI_MakeVertex(gp_Pnt(near.x, near.y, 0));
    TopTools_IndexedMapOfShape faces; TopExp::MapShapes(q, TopAbs_FACE, faces);
    for (int i = 1; i <= faces.Extent(); ++i) {
        const FaceInfo f = faceInfo(q, i); if (!f.planar || std::fabs(std::fabs(f.normal.z) - 1) > 1e-9 || std::fabs(f.origin.z) > 1e-5) continue;
        BRepExtrema_DistShapeShape d(point, faces(i)); if (!d.IsDone() || !d.NbSolution() || d.Value() >= distance) continue;
        Bnd_Box b; BRepBndLib::AddOptimal(faces(i), b, false, false); if (b.IsVoid()) continue;
        double x0, y0, z0, x1, y1, z1; b.Get(x0, y0, z0, x1, y1, z1);
        distance = d.Value(); at = {(x0 + x1) / 2, (y0 + y1) / 2}; found = true;
    }
    return found;
}
}
