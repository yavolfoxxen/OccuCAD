// SPDX-License-Identifier: LGPL-2.1-or-later
#pragma once
#include <BRep_CurveRepresentation.hxx>
#include <TopoDS_Shape.hxx>
#include <TopoDS_TShape.hxx>
#include <unordered_map>
#include <unordered_set>
#include <vector>
namespace vrcad {
// Copies of solids for a different thread. OpenCASCADE changes the edges of a solid that it only reads: it adds and removes the points of the triangles,
// and "UnifySameDomain" changes curves. The steps of a part use the same edges. Thus the thread that calculates keeps its solids, and all other code gets these copies.
// The curves, the surfaces and the finished triangles do not change, so the copies share them. A face that did not change gives the same copy again.
class OwnCopies {
public:
    explicit OwnCopies(const std::unordered_set<const TopoDS_TShape*>* only = nullptr) : only_(only) {}   // only: copies these parts and what contains them. All other parts stay the same.
    TopoDS_Shape of(const TopoDS_Shape& s);
    void done();                           // The end of a result: removes the copies that this result did not use.
private:
    struct Item { opencascade::handle<TopoDS_TShape> from, to; std::vector<opencascade::handle<Standard_Transient>> data; std::vector<const void*> parts; std::vector<double> ranges; double tolerance = 0;   // "data" holds its objects, so that a new object cannot get the address of an old one.
        unsigned run = 0; };
    std::unordered_map<const TopoDS_TShape*, Item> all_; unsigned run_ = 1; const std::unordered_set<const TopoDS_TShape*>* only_;
    const opencascade::handle<TopoDS_TShape>& copy(const TopoDS_Shape& s);
};
}
