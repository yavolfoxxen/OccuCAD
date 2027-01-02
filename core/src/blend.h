// SPDX-License-Identifier: LGPL-2.1-or-later
// "Smooth connection": a curve between the ends of two curves (blend.cpp). Idea: "Connect Curve" of CATIA and "Bridge Curve" of Inventor. The code is our own.
#pragma once
#include <string>
#include "sketch.h"
namespace vrcad {
struct BlendEnd { V2 p, t; double turn = 0; };   // t: the direction in which the curve would continue (length 1). turn: 1 / radius there, positive to the left of t
bool blendEnd(const Geometry& g, int pos, BlendEnd& e);   // False if the curve has no end at pos
// The points of the curve. smooth: also the curvature agrees at the two ends. sa, sb: the strengths. 1 is usual.
std::vector<V2> blendPoints(const BlendEnd& a, const BlendEnd& b, double sa, double sb, bool smooth);
int addBlend(Sketch& s, Ref a, Ref b, bool smooth, const std::string& sa, const std::string& sb, double va, double vb);   // Gives 0 if it is not possible.
}
