// SPDX-License-Identifier: LGPL-2.1-or-later
// A solid that turns around its axis while it goes up, for gears with slanted teeth (twist.cpp).
#pragma once
#include <TopoDS_Edge.hxx>
#include <TopoDS_Shape.hxx>
#include <gp_Ax3.hxx>
#include <vector>
namespace vrcad {
struct Level { double z, turn; };   // The turn of the outline at the height z, in radians
// outline: a closed line of edges in the plane of ax, in the direction to the left around the axis. Each edge is a B-spline, or a circle of ax.Ax2() around the axis.
// circle: the radius of a hole in the middle (or 0). If ring is true, the outline is the hole, and the circle is the outer side.
TopoDS_Shape twistedSolid(const gp_Ax3& ax, const std::vector<TopoDS_Edge>& outline, const std::vector<Level>& levels, double circle, bool ring);
}
