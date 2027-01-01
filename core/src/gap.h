// SPDX-License-Identifier: LGPL-2.1-or-later
// Parts that go into each other (gap.cpp)
#pragma once
#include "kernel.h"
namespace vrcad {
extern const char* const kNoWay;
TopoDS_Shape withGap(const TopoDS_Shape& s, double gap, bool triangles = false);   // triangles: do not try the exact calculation.
// A larger solid. Each face moves out by the gap. If the exact calculation does not work, the result has flat triangles.
TopoDS_Shape openWay(const TopoDS_Shape& s, const Vec3& direction, double length, bool triangles = false);   // The space that the solid goes through when it moves in this direction
}
