// SPDX-License-Identifier: LGPL-2.1-or-later
// Removes a full hole, pocket or raised shape, for example one shape of a pattern or one letter.
// Its border is an inner border of the face around it. Without this border, the face is complete again, and no intersection is necessary.
#include "kernel.h"
#include <BRepCheck_Analyzer.hxx>
#include <BRepTools.hxx>
#include <BRepTools_ReShape.hxx>
#include <BRep_Builder.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Iterator.hxx>
#include <map>
namespace vrcad {
TopoDS_Shape withoutShapes(const TopoDS_Shape& s, const std::set<int>& faces, bool* all) {
    *all = false; TopTools_IndexedMapOfShape F; TopExp::MapShapes(s, TopAbs_FACE, F); TopTools_IndexedDataMapOfShapeListOfShape at; TopExp::MapShapesAndAncestors(s, TopAbs_EDGE, TopAbs_FACE, at);
    try {
        std::map<int, std::vector<std::pair<TopoDS_Shape, TopTools_IndexedMapOfShape>>> inner;   // For each face with inner borders: the wires and their edges
        for (int i = 1; i <= F.Extent(); ++i) {
            int wires = 0; for (TopoDS_Iterator w(F(i)); w.More(); w.Next()) ++wires; if (wires < 2) continue;
            const TopoDS_Wire outer = BRepTools::OuterWire(TopoDS::Face(F(i)));
            for (TopoDS_Iterator w(F(i)); w.More(); w.Next()) if (w.Value().ShapeType() == TopAbs_WIRE && !w.Value().IsSame(outer)) { TopTools_IndexedMapOfShape e; TopExp::MapShapes(w.Value(), TopAbs_EDGE, e); inner[i].push_back({w.Value(), e}); }
        }
        auto border = [&](int face, const TopoDS_Shape& edge) { auto k = inner.find(face); if (k != inner.end()) for (size_t n = 0; n < k->second.size(); ++n) if (k->second[n].second.Contains(edge)) return (int)n; return -1; };
        // Go from face to face, but not through an inner border into the face around the shape.
        std::set<int> shape = faces; std::vector<int> todo(faces.begin(), faces.end()); std::map<int, std::set<int>> close;
        while (!todo.empty()) {
            const int i = todo.back(); todo.pop_back();
            for (TopExp_Explorer e(F(i), TopAbs_EDGE); e.More(); e.Next()) for (auto& q : at.FindFromKey(e.Current())) {
                const int k = F.FindIndex(q); if (shape.count(k)) continue;
                if (const int n = border(k, e.Current()); n >= 0) close[k].insert(n); else { shape.insert(k); todo.push_back(k); }
            }
        }
        for (int i : shape) close.erase(i);
        if (close.empty() || (int)shape.size() >= F.Extent()) return {};
        BRepTools_ReShape change; BRep_Builder b;
        for (int i : shape) change.Remove(F(i));
        for (auto& [i, wires] : close) {
            for (int n : wires) for (int e = 1; e <= inner[i][(size_t)n].second.Extent(); ++e) for (auto& q : at.FindFromKey(inner[i][(size_t)n].second(e))) if (const int k = F.FindIndex(q); k != i && !shape.count(k)) return {};   // A different shape also uses this border.
            const TopoDS_Shape old = F(i).Oriented(TopAbs_FORWARD); TopoDS_Shape face = old.EmptyCopied();
            for (TopoDS_Iterator w(old); w.More(); w.Next()) { bool out = false; for (int n : wires) out |= w.Value().IsSame(inner[i][(size_t)n].first); if (!out) b.Add(face, w.Value()); }
            change.Replace(old, face);
        }
        const TopoDS_Shape r = change.Apply(s); int solids = 0; for (TopExp_Explorer e(r, TopAbs_SOLID); e.More(); e.Next()) ++solids;
        if (!solids || !BRepCheck_Analyzer(r).IsValid() || volume(r) <= 0) return {};
        *all = shape == faces; return r;
    } catch (const Standard_Failure&) { return {}; }
}
}
