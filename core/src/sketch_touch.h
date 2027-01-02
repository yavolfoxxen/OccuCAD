// SPDX-License-Identifier: LGPL-2.1-or-later
// A line, a circle or an arc that touches two or three lines, circles or arcs
#pragma once
#include "sketch.h"
namespace vrcad {
struct Touch { V2 c; double r = 0, a0 = 0, a1 = 0; int first = 0; std::vector<V2> at; double score = 0; };   // at: where it touches each curve. first: the curve at the start of the arc
// kind: "line", "circle" or "arc". near: one point for each curve. The first solution is the nearest one to these points. radius: only for two curves
std::vector<Touch> touching(const Sketch& s, const std::string& kind, const std::vector<int>& curves, const std::vector<V2>& near, double radius);
Geometry shapeOf(const Touch& t, const std::string& kind);
int addTouch(Sketch& s, const Touch& t, const std::string& kind, const std::vector<int>& curves, const std::string& radius);
}
