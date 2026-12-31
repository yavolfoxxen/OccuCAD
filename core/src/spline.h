// SPDX-License-Identifier: LGPL-2.1-or-later
// The curve of a spline. It goes through all points and has no jump in direction or curvature.
#pragma once
#include "sketch.h"
namespace vrcad {
struct SplineCurve {
    std::vector<double> t;      // The parameter at each point. The first is 0.
    std::vector<V2> p, m;       // The points, and the derivative at each point.
    explicit SplineCurve(const Geometry& g);
    bool ok() const { return !m.empty(); }            // False if two points have the same position.
    double end() const { return t.empty() ? 0 : t.back(); }
    V2 at(double u) const;      // Before the start and after the end, the curve continues as a straight line.
    V2 d1(double u) const;
    // The parameter of the nearest point. With beyond, this point can be on the straight continuation.
    double nearest(V2 q, bool beyond = false, int n = 12) const;
    // The same, with the straight continuation. It starts at u, so it is faster and stays on the same part of the curve.
    double nearestFrom(V2 q, double u) const;
    // Parameters for sample points. n is the number of steps between two points.
    std::vector<double> steps(int n) const;
private:
    size_t part(double& u) const;
};
// The part of a spline between two parameters. It has the same shape. from gives the first point of g that is
// in the part, and to gives the last one. A point of g that is at a cut becomes the end of the part.
Geometry splinePart(const Geometry& g, double u0, double u1, int& from, int& to);
}
