// SPDX-License-Identifier: LGPL-2.1-or-later
// A sketch that copies all edges of a face: after a change of the face, the sketch gets the new edges and loses the old ones.
#include "session_util.h"
#include <algorithm>
namespace vrcad {
std::vector<std::pair<int, Geometry>> faceLines(const TopoDS_Shape& s, int face, const gp_Ax3& plane) {
    std::vector<std::pair<int, Geometry>> out;
    for (int e : faceEdges(s, face)) {   // From the side, two edges can be one line, and an edge can be a point.
        Geometry g = projectEdge(s, e, plane);
        if (g.type == Geo::Point || std::any_of(out.begin(), out.end(), [&](auto& k) { return farFrom(g, k.second) < 1e-5; })) continue;
        out.push_back({e, g});
    }
    return out;
}
bool faceCopyOk(const Sketch& s, const FaceCopy& c) {
    return c.body && !c.ids.empty() && std::all_of(c.ids.begin(), c.ids.end(), [&](int id) { const Geometry* g = s.geo(id); return g && g->extBody == c.body && !g->cut && !g->isCorner() && !g->isSection(); });
}
int followFaces(Sketch& s, const std::map<int, TopoDS_Shape>& bodies, const gp_Ax3& plane, const std::function<gp_Trsf(int)>& since) {
    int change = 0;
    for (size_t n = 0; n < s.faces.size(); ++n) {
        FaceCopy c = s.faces[n]; auto b = bodies.find(c.body); if (b == bodies.end() || !faceCopyOk(s, c)) continue;
        const int face = findFace(b->second, movedSig(c.face, since(c.body))); if (!face) continue;
        const auto lines = faceLines(b->second, face, plane); std::vector<bool> used(lines.size());
        std::vector<int> ids, gone;
        for (int id : c.ids) {
            const Geometry& g = *s.geo(id); const int e = findEdge(b->second, movedSig(g.ext, since(c.body))); size_t i = lines.size();
            if (e) { const Geometry now = projectEdge(b->second, e, plane); for (i = 0; i < lines.size(); ++i) if (!used[i] && lines[i].second.type == g.type && (lines[i].first == e || farFrom(lines[i].second, now) < 1e-5)) break; }
            if (i < lines.size()) { used[i] = true; ids.push_back(id); } else gone.push_back(id);
        }
        const bool all = std::all_of(used.begin(), used.end(), [](bool u) { return u; });
        if (!gone.empty() || !all) {
            // A line with a constraint or a dimension of the user stays. Then the usual search finds its edge or gives the error.
            auto held = [&](int id) { return std::any_of(s.cons.begin(), s.cons.end(), [&](auto& k) { return (k.a.geo == id || k.b.geo == id || k.c.geo == id) && (k.b.geo || k.reference || !k.name.empty() || (k.type != Con::Lock && k.type != Con::Radius)); }); };
            if (std::any_of(gone.begin(), gone.end(), held)) continue;
            const bool guide = s.geo(c.ids[0])->construction;
            for (int id : gone) if (std::none_of(s.faces.begin(), s.faces.end(), [&](auto& o) { return &o != &s.faces[n] && faceCopyOk(s, o) && std::count(o.ids.begin(), o.ids.end(), id); })) s.removeGeo(id);
            for (size_t i = 0; i < lines.size(); ++i) if (!used[i]) {
                Geometry g = lines[i].second; g.id = s.nextId++; g.construction = guide; g.extBody = c.body; g.ext = edgeSig(b->second, lines[i].first);
                // The evaluator moves "ext" of each line with the solid. This one is new.
                if (const gp_Trsf t = since(c.body); t.Form() != gp_Identity) g.ext = movedSig(g.ext, t.Inverted());
                s.geos.push_back(g); fixGeo(s, g); ids.push_back(g.id);
            }
            c.ids = ids; change = 2;
        }
        if (const EdgeSig k = faceSig(b->second, face); sig(k) != sig(c.face)) { c.face = k; change = std::max(change, 1); }
        s.faces[n] = c;
    }
    return change;
}
}
