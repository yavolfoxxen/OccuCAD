// SPDX-License-Identifier: LGPL-2.1-or-later
// Points at equal lengths along a curve, the middle line of two lines, and a line across a curve (along.cpp)
#pragma once
#include <functional>
#include "sketch.h"
namespace vrcad {
// The positions at parts of the length of a curve. breaks: the parameters between which the curve is smooth. parts: 0 is the start, 1 is the end.
std::vector<V2> walk(const std::vector<double>& breaks, const std::function<V2(double)>& at, const std::function<V2(double)>& d1, const std::vector<double>& parts);
std::vector<V2> along(const Geometry& g, const std::vector<double>& parts);
std::vector<V2> alongOval(V2 c, V2 a, V2 b, const V2* ends, const std::vector<double>& parts);   // a, b: the half axes. ends: the two ends of a part, or null.
struct Segment { V2 a, b; };
std::vector<Segment> middleLines(const Sketch& s, int a, int b);   // One for parallel lines, two for the others. The first one is between the two lines. Empty if the lines are on one line.
bool crossPoint(const Sketch& s, V2 from, int geo, V2 near, V2& at, V2& across);   // at: the place on the curve, near "near", where a line from "from" is perpendicular. across: the direction of the line
std::vector<double> dividing(const Geometry& g, int count, bool ends);
// These add the geometry and the constraints. "wish" gets the constraints that can be redundant.
int addMiddleLine(Sketch& s, int a, int b, const Segment& l);
// on: "from" is on the curve, and the line starts there.
int addCrossLine(Sketch& s, int geo, Ref from, V2 a, V2 b, bool on, Sketch::Wish& wish);
std::vector<int> addDivision(Sketch& s, int geo, int count, bool ends, Sketch::Wish& wish);
}
