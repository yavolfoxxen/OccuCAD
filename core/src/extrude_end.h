// SPDX-License-Identifier: LGPL-2.1-or-later
// The ends of a pad or a pocket that are not a plane: a curved face, or the next face of the solids.
#pragma once
#include "kernel.h"
namespace vrcad {
// f: a flat shape. d: its normal. The result goes from f to the full surface of `to`, for example to the full cylinder of a part of a cylinder.
// gap: the distance that stays before the surface. want: 1 or -1 for the direction along d if the surface is on the two sides, or 0. end: the distance from the middle of f to the surface.
TopoDS_Shape extrudeToCurved(const TopoDS_Shape& f, const gp_Dir& d, const TopoDS_Shape& to, double gap, int want, double* end, double lean);
// The shape stops where it touches the first solid (inside = false), or where it leaves the solids (inside = true). side: 1 or -1, the direction along d. gap: along the direction.
TopoDS_Shape extrudeToNext(const TopoDS_Shape& f, const gp_Dir& d, const std::vector<TopoDS_Shape>& solids, int side, bool inside, double gap, double* end, double lean);
}
