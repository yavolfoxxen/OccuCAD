// SPDX-License-Identifier: LGPL-2.1-or-later
// Measurements between points, edges and faces. A kept measurement stays in the document, follows its solids, and its name is a value for later sizes.
#pragma once
#include "session.h"
namespace vrcad {
inline const char* const kMeasures[] = {"shortest", "longest", "centers", "angle", "x", "y", "z"};
struct Measured { std::string error; double value = 0; json data = json::object(), items; };   // data: all values, for the interface. items: the newest data of the ends. The keys are a, b and c
// The greatest distance between two items (edges, faces or points), and its two points
double farthest(const TopoDS_Shape& x, const TopoDS_Shape& y, gp_Pnt& p, gp_Pnt& q);
json measureNow(const json& c, const std::map<int, BodyResult>& bodies, bool longest);   // "a", "b" and "c" of a command, with the numbers of faces and edges
json measureItem(const json& c, const std::map<int, BodyResult>& bodies, const Moves& moves);   // The data of one end for the document
Measured measureKept(const json& m, const std::map<int, TopoDS_Shape>& bodies, const Moves& moves);   // It does not throw.
json measureData(const json& m);   // Makes sure that the data of a file is correct.
const json* measureOf(const Document& d, const std::string& name);
void addMeasures(const Document& d, std::map<std::string, double>& vars);   // The last value of each measurement
json viewData(const json& v);
}
