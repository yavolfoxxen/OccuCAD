// SPDX-License-Identifier: LGPL-2.1-or-later
// Dimensions from the edge of a circle or an arc, and the length and the angle of an arc.
#pragma once
#include "sketch.h"
#include <algorithm>
#include <cmath>
#include <numbers>
namespace vrcad {
inline bool isLength(Con t) { return t == Con::Distance || t == Con::DistanceX || t == Con::DistanceY || t == Con::Radius || t == Con::Diameter || t == Con::Gap || t == Con::Far || t == Con::Across || t == Con::ArcLength; }
inline bool isDimension(Con t) { return isLength(t) || t == Con::Angle || t == Con::ArcAngle; }
inline bool ofArc(Con t) { return t == Con::ArcLength || t == Con::ArcAngle; }
// Gap and Far are d * (distance of the centers, or of the center and the line) + a * (first radius) + b * (second radius). A point has the radius 0.
struct EdgeForm { double d = 1, a = 0, b = 0; };
inline EdgeForm edgeForm(Con t, bool line, double D, double ra, double rb) {
    const double out = t == Con::Far ? 1 : -1;
    if (line || D >= std::max(ra, rb)) return {1, out, out};       // One is beside the other.
    return {out, ra >= rb ? 1.0 : -1.0, ra >= rb ? -1.0 : 1.0};   // One is in the other: the smallest or the largest wall between them
}
inline double edgeValue(const EdgeForm& f, double D, double ra, double rb) { return f.d * D + f.a * ra + f.b * rb; }
// The angle of an arc, from its start to its end. turns: what to add to the difference of the two angles.
inline double arcSpan(double from, double to, double* turns = nullptr) { double s = std::fmod(to - from, 2 * std::numbers::pi); if (s <= 1e-12) s += 2 * std::numbers::pi; if (turns) *turns = s - (to - from); return s; }
// The distance of a point from a line, with its side. v: the point, then the two points of the line. g: the derivatives
inline double beside(const double* v, double* g = nullptr, double k = 1) {
    const double dx = v[4] - v[2], dy = v[5] - v[3], n = std::max(1e-12, std::hypot(dx, dy)), x = dx / n, y = dy / n, ux = v[0] - v[2], uy = v[1] - v[3], s = x * uy - y * ux;
    if (g) { const double a = (uy - s * x) / n, b = (-ux - s * y) / n; g[0] = -k * y; g[1] = k * x; g[4] = k * a; g[5] = k * b; g[2] = -g[0] - g[4]; g[3] = -g[1] - g[5]; }
    return s;
}
}
