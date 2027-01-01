// SPDX-License-Identifier: LGPL-2.1-or-later
// Puts the curves of a 2D drawing (DXF or SVG) in a sketch.
#pragma once
#include "formats.h"
#include "spline.h"
#include <algorithm>
#include <cmath>
#include <functional>
namespace vrcad {
inline constexpr double kPi = 3.14159265358979323846;
[[noreturn]] inline void fail(const std::string& t) { throw KernelError{t}; }
// A position in a drawing. It moves, turns, scales and mirrors: p = x * X + y * Y + O.
struct Place2 {
    V2 X{1, 0}, Y{0, 1}, O{0, 0};
    V2 dir(V2 p) const { return {X.x * p.x + Y.x * p.y, X.y * p.x + Y.y * p.y}; }
    V2 at(V2 p) const { V2 d = dir(p); return {d.x + O.x, d.y + O.y}; }
    Place2 operator*(const Place2& b) const { return {dir(b.X), dir(b.Y), at(b.O)}; }
};
struct CurveWriter {
    Sketch& s; Drawing out;
    void keep(int id) { if (id) out.ids.push_back(id); if (out.ids.size() > 500) fail("The drawing has more than 500 lines"); }
    void line(V2 a, V2 b) { if (std::hypot(a.x - b.x, a.y - b.y) > 1e-6) keep(s.addLine(a, b)); }
    static void check(V2 p) { if (!(std::fabs(p.x) < 1e7 && std::fabs(p.y) < 1e7)) fail("The file is damaged"); }   // Too large, or not a number.
    // Sends a curve that a function gives. end(t) gives the derivative at the ends.
    void curve(const std::vector<double>& knots, bool exact, const std::function<V2(double)>& at, const std::function<V2(double)>& slope) {
        std::vector<double> t = knots; Geometry g; g.type = Geo::Spline;
        for (;;) {
            g.pts.clear(); g.pace.clear(); for (double u : t) { g.pts.push_back(at(u)); check(g.pts.back()); }
            for (size_t i = 1; i < t.size(); ++i) { const double c = std::hypot(g.pts[i].x - g.pts[i - 1].x, g.pts[i].y - g.pts[i - 1].y); if (c < 2e-3) { if (t.size() == 2) return; g.pace.clear(); break; } g.pace.push_back((t[i] - t[i - 1]) / c); }
            if (g.pace.size() + 1 == t.size()) { g.tan[0] = slope(t.front()); g.tan[1] = slope(t.back()); }
            else {   // Points that are too near: use fewer of them.
                std::vector<double> q{t[0]}; for (size_t i = 1; i < t.size(); ++i) { V2 a = at(q.back()), b = at(t[i]); if (std::hypot(a.x - b.x, a.y - b.y) >= 2e-3) q.push_back(t[i]); }
                if (q.size() < 2) return; q.back() = t.back(); if (q.size() == t.size()) return; t = q; exact = false; continue;
            }
            if (exact || t.size() > 100) break;
            SplineCurve c(g); if (!c.ok()) return; double off = 0; std::vector<double> q{t[0]};
            for (size_t i = 1; i < t.size(); ++i) { const double u = (t[i - 1] + t[i]) / 2; V2 a = at(u), b = c.at(u - t[0]); off = std::max(off, std::hypot(a.x - b.x, a.y - b.y)); q.push_back(u); q.push_back(t[i]); }
            if (off < 1e-3) break;   // One micrometre
            t = q;
        }
        const int id = s.addSpline(g.pts); keep(id); if (Geometry* k = s.geo(id); k && k->pts.size() == g.pts.size()) { k->tan[0] = g.tan[0]; k->tan[1] = g.tan[1]; k->pace = g.pace; }
    }
    // The curve c + u cos(t) + w sin(t), from t0 to t1. This is a part of a circle or of an ellipse.
    void round(V2 c, V2 u, V2 w, double t0, double t1) {
        check(c); check(u); check(w);
        const double a = std::hypot(u.x, u.y), b = std::hypot(w.x, w.y), dot = u.x * w.x + u.y * w.y, turn = u.x * w.y - u.y * w.x; const bool full = t1 - t0 > 2 * kPi - 1e-9;
        if (std::fabs(a - b) < 1e-6 * a && std::fabs(dot) < 1e-6 * a * a) {
            const double at = std::atan2(u.y, u.x);
            if (full) keep(s.addCircle(c, a)); else if (turn > 0) keep(s.addArc(c, a, at + t0, at + t1)); else keep(s.addArc(c, a, at - t1, at - t0));
            return;
        }
        if (std::fabs(turn) < 1e-9 * a * b || !(a > 0 && b > 0)) { ++out.skipped; return; }
        auto at = [=](double t) { return V2{c.x + u.x * std::cos(t) + w.x * std::sin(t), c.y + u.y * std::cos(t) + w.y * std::sin(t)}; };
        auto slope = [=](double t) { return V2{w.x * std::cos(t) - u.x * std::sin(t), w.y * std::cos(t) - u.y * std::sin(t)}; };
        if (full) { const double t = std::atan2(2 * dot, a * a - b * b) / 2; V2 k = at(t), d = slope(t); keep(s.addEllipse(c, k, std::hypot(d.x, d.y))); return; }
        std::vector<double> t; const int m = std::max(2, (int)std::ceil((t1 - t0) / (kPi / 8))); for (int i = 0; i <= m; ++i) t.push_back(t0 + (t1 - t0) * i / m);
        curve(t, false, at, slope);
    }
};
// Examines the new curves, and connects the ends that touch.
inline void finishDrawing(Sketch& s, const std::vector<int>& ids) {
    if (ids.empty()) fail("The drawing has no lines that the app can use");
    for (int id : ids) { auto* g = s.geo(id); for (double v : g->v) if (!std::isfinite(v) || std::fabs(v) > 1e6) fail("The file is damaged"); for (V2 p : g->pts) if (!(std::fabs(p.x) < 1e6 && std::fabs(p.y) < 1e6)) fail("The file is damaged"); }
    // Connect the ends that touch.
    std::vector<Ref> ends; for (int id : ids) { auto t = s.geo(id)->type; if (t == Geo::Line || t == Geo::Arc || t == Geo::Spline) { ends.push_back({id, Start}); ends.push_back({id, End}); } }
    std::vector<bool> used(ends.size());
    for (size_t i = 0; i < ends.size(); ++i) if (!used[i]) for (size_t k = i + 1; k < ends.size(); ++k) if (!used[k] && ends[k].geo != ends[i].geo) { V2 p = s.geo(ends[i].geo)->at(ends[i].pos), q = s.geo(ends[k].geo)->at(ends[k].pos); if (std::hypot(p.x - q.x, p.y - q.y) < 1e-3) { s.addConstraint(Con::Coincident, ends[i], ends[k]); used[k] = true; } }
}
}
