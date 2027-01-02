// SPDX-License-Identifier: LGPL-2.1-or-later
// "Screw connection": screws that go through one or more solids into the last solid. Each solid gets its holes.
#pragma once
#include "session_util.h"
namespace vrcad {
struct ScrewJoint {
    const Screw* screw = nullptr; HoleSize hole{};   // hole: in all solids before the last one
    enum End { Thread, Insert, Nut } end = Thread;
    double size = 3, d = 2.5, deep = 9, angle = 0, gap = 0.2, length = 0;   // size: the diameter of the screw. d and deep: of the hole in the last solid. length: of the screw, or 0
};
struct ScrewHoles {
    int first = 0, last = 0; std::vector<std::pair<int, TopoDS_Shape>> cuts;   // For each solid: what the screws remove
    double length = 0; bool thin = false;   // length: of the screw, or 0 if no usual length fits. thin: the last solid is too thin for this screw
    TopoDS_Shape model;
};
ScrewJoint screwJoint(const json& p, const std::map<std::string, double>& vars);
// at: the positions on the plane. The screws go against its normal. first and last can be 0: then the nearest solid, and the solid behind it.
ScrewHoles screwHoles(const ScrewJoint& q, const gp_Ax3& a, const std::vector<V2>& at, const std::map<int, TopoDS_Shape>& bodies, int first, int last, bool model);
}
