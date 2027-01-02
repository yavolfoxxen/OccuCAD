// SPDX-License-Identifier: LGPL-2.1-or-later
#pragma once
#include <BRep_CurveRepresentation.hxx>
#include <TopoDS_Shape.hxx>
#include <TopoDS_TShape.hxx>
#include <functional>
#include <gp_Pnt.hxx>
#include <map>
#include <vector>
namespace vrcad {
// Keeps the data of solids during a feature. OpenCASCADE changes the edges and the corners of a solid that it only reads, also if the feature does not work.
// The earlier steps use the same edges, so a later calculation could then give an incorrect solid.
class KeepData {
public:
    explicit KeepData(const std::map<int, TopoDS_Shape>& bodies);
    // If the feature changed the data: "each" gives all new shapes to a function that replaces them by copies. Then the initial data comes back.
    void restore(const std::function<void(const std::function<void(TopoDS_Shape&)>&)>& each);
private:
    struct Item { opencascade::handle<TopoDS_TShape> shape; double tolerance = 0; bool same = false, range = false; gp_Pnt at; std::vector<opencascade::handle<Standard_Transient>> data; };
    std::vector<Item> all_;
    static bool changed(const Item& k);
};
}
