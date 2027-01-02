// SPDX-License-Identifier: LGPL-2.1-or-later
// The places of the copies of a pattern
#pragma once
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>
#include <gp_Trsf.hxx>
#include <vector>
namespace vrcad {
struct RowPlace { int i = 0, j = 0; gp_Trsf t; };                      // i, j: the number of the copy in each direction. A number below zero is on the other side of the first shape.
struct CopyPlace { int i = 0, j = 0; gp_Pnt at; bool off = false; int body = 0; };   // at: the middle of the copy. body: the solid that it changes. off: the user left it out.
struct CopyRow { gp_Dir dir; int count = 1; double step = 0; bool both = false, full = false; };   // full: "step" is the distance from the first copy to the last one
std::vector<RowPlace> rowPlaces(const CopyRow& a, const CopyRow& b);   // All places without the first shape
gp_Dir rightAngle(const gp_Dir& d);   // The second direction that the core proposes: Y for X, X for Y and Z
}
