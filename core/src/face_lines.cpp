// SPDX-License-Identifier: LGPL-2.1-or-later
// All edges of a face, to copy them into a sketch.
#include "kernel.h"
#include <BRep_Tool.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <algorithm>
namespace vrcad {
std::vector<int> faceEdges(const TopoDS_Shape& s, int face) {
    TopTools_IndexedMapOfShape faces, edges, use; TopExp::MapShapes(s, TopAbs_FACE, faces); TopExp::MapShapes(s, TopAbs_EDGE, edges);
    if (face < 1 || face > faces.Extent()) throw KernelError{"The face does not exist"};
    TopTools_IndexedDataMapOfShapeListOfShape near; TopExp::MapShapesAndAncestors(s, TopAbs_EDGE, TopAbs_FACE, near);
    TopExp::MapShapes(faces(face), TopAbs_EDGE, use); std::vector<int> out;
    for (int i = 1; i <= use.Extent(); ++i) {
        if (BRep_Tool::Degenerated(TopoDS::Edge(use(i)))) continue;
        const TopTools_ListOfShape& f = near.FindFromKey(use(i));
        if (f.Extent() == 2 && f.First().IsSame(f.Last())) continue;   // The line where a cylinder closes is not an edge for the user.
        out.push_back(edges.FindIndex(use(i)));
    }
    std::sort(out.begin(), out.end()); return out;
}
}
