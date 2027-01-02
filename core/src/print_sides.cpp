// SPDX-License-Identifier: LGPL-2.1-or-later
// The flat faces on which a solid can stand on a printer.
#include "session.h"
#include "session_util.h"
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
namespace vrcad {
// The largest face is the first one. If more faces are on one plane, the result has only the largest of them.
json Session::printSides(int body) {
    auto r = result(); const auto it = r->bodies.find(body); if (it == r->bodies.end() || !it->second.mesh) bad("The body does not exist");
    const Mesh& m = *it->second.mesh; const int count = (int)m.pos.size() / 3;
    struct Side { int face; double area; Vec3 n; double d; }; std::vector<Side> sides;
    TopTools_IndexedMapOfShape f; TopExp::MapShapes(it->second.shape, TopAbs_FACE, f);
    for (int i = 1; i <= f.Extent(); ++i) {
        const FaceInfo q = faceInfo(TopoDS::Face(f(i)), 1); if (!q.planar) continue;
        auto along = [&](double x, double y, double z) { return x * q.normal.x + y * q.normal.y + z * q.normal.z; };
        const double d = along(q.origin.x, q.origin.y, q.origin.z); bool all = true;
        for (int k = 0; k < count && all; ++k) all = along(m.pos[3 * (size_t)k], m.pos[3 * (size_t)k + 1], m.pos[3 * (size_t)k + 2]) < d + 0.01;
        if (all) sides.push_back({i, q.area, q.normal, d});
    }
    std::stable_sort(sides.begin(), sides.end(), [](auto& a, auto& b) { return a.area > b.area + 1e-6; });
    std::vector<Side> out; json faces = json::array(), down = json::array();
    for (auto& s : sides) if (std::none_of(out.begin(), out.end(), [&](auto& o) { return o.n.x * s.n.x + o.n.y * s.n.y + o.n.z * s.n.z > 1 - 1e-6; })) { out.push_back(s); faces.push_back(s.face); if (s.n.z < -1 + 1e-6) down.push_back(s.face); }
    return {{"faces", faces}, {"down", down.empty() ? json(0) : down[0]}};
}
}
