// SPDX-License-Identifier: LGPL-2.1-or-later
#pragma once
#include "kernel.h"
#include <vector>
namespace vrcad {
struct ConePoint { double radius, angle; };   // The distance from the tip of the back cone, and the angle around the axis of the gear
// outline: lines that make a closed path to the left around the axis. A line with two points is an arc around the axis.
// small: the scale of the small end. low and in: the radius (on the back cone) of the flat bottom and of the flat front. hole: the radius of the hole in the middle, or 0.
TopoDS_Shape bevelSolid(const gp_Ax3& at, const std::vector<std::vector<ConePoint>>& outline, const BevelSize& size, double small, double low, double in, double hole);
}
