// SPDX-License-Identifier: LGPL-2.1-or-later
// The print plate: where each object of a 3D print is on the plate of the printer. The model does not move.
#pragma once
#include "kernel.h"
namespace vrcad {
struct PlatePlace { double x = 0, y = 0, angle = 0; };   // The center of the object in mm from the front left corner of the plate, and its turn in degrees
struct PlateBox { int id = 0; double w = 0, d = 0; };    // One copy of an object: its size in X and Y
// Puts the boxes on the plate without an overlap, with the distance "gap" between them. A box can turn by 90 degrees.
// "used" has the boxes that stay: center and size. The boxes that do not fit go in a line to the right of the plate. "outside" is their number.
struct PlateUsed { double x = 0, y = 0, w = 0, d = 0; };
std::vector<PlatePlace> arrangePlate(const std::vector<PlateBox>& boxes, const std::vector<PlateUsed>& used, double width, double depth, double gap, int& outside);
std::vector<V2> convexOutline(std::vector<V2> p);        // Counterclockwise, without points on a straight line
}
