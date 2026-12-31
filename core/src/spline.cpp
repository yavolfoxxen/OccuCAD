// SPDX-License-Identifier: LGPL-2.1-or-later
#include "spline.h"
#include <algorithm>
#include <cmath>
namespace vrcad {
namespace {
V2 operator+(V2 a, V2 b) { return {a.x + b.x, a.y + b.y}; }
V2 operator-(V2 a, V2 b) { return {a.x - b.x, a.y - b.y}; }
V2 operator*(double k, V2 a) { return {k * a.x, k * a.y}; }
double dot(V2 a, V2 b) { return a.x * b.x + a.y * b.y; }
double len(V2 a) { return std::hypot(a.x, a.y); }
}
SplineCurve::SplineCurve(const Geometry& g) : t{0}, p(g.pts) {
    const size_t n = p.size(); if (n < 2) return;
    std::vector<double> h(n - 1); std::vector<V2> s(n - 1);
    for (size_t i = 0; i + 1 < n; ++i) {
        h[i] = len(p[i + 1] - p[i]) * (i < g.pace.size() ? g.pace[i] : 1);
        if (!(h[i] > 1e-9)) return;
        s[i] = 1 / h[i] * (p[i + 1] - p[i]); t.push_back(t.back() + h[i]);
    }
    // An end without a direction uses the polynomial through the last 4 points. OpenCASCADE uses the same rule.
    auto natural = [&](size_t e, int dir) {
        size_t k = std::min<size_t>(4, n); std::vector<size_t> id; for (size_t i = 0; i < k; ++i) id.push_back(e + dir * i);
        auto w = [&](size_t a) { double r = 1; for (size_t b : id) if (b != a) r /= t[a] - t[b]; return r; };
        V2 r; for (size_t a : id) if (a != e) r = r + w(a) / w(e) / (t[e] - t[a]) * (p[a] - p[e]);
        return r;
    };
    const bool a = len(g.tan[0]) > 0, b = len(g.tan[1]) > 0, ring = g.ring && n > 3 && len(p[0] - p[n - 1]) < 0.01 * std::min(len(p[1] - p[0]), len(p[n - 1] - p[n - 2]));
    std::vector<V2> d(n);
    d[0] = a ? g.tan[0] : natural(0, 1); d[n - 1] = b ? g.tan[1] : natural(n - 1, -1);
    if (n == 2 && a != b) (a ? d[1] : d[0]) = 2 * s[0] - (a ? d[0] : d[1]);   // A parabola.
    if (n > 2) {   // The curvature is the same on the two sides of each inner point.
        std::vector<double> c(n); std::vector<V2> r(n); r[0] = d[0];
        for (size_t i = 1; i + 1 < n; ++i) {
            double q = 1 / (2 * (h[i - 1] + h[i]) - h[i] * c[i - 1]); c[i] = h[i - 1] * q;
            r[i] = q * (3 * h[i] * s[i - 1] + 3 * h[i - 1] * s[i] - h[i] * r[i - 1]);
        }
        auto back = [&] { for (size_t i = n - 2; i > 0; --i) d[i] = r[i] - c[i] * d[i + 1]; };
        if (ring) {   // The two ends have the same derivative D. Each other derivative is d + e * D.
            std::vector<double> q(n), e(n); q[0] = e[0] = e[n - 1] = 1;
            for (size_t i = 1; i + 1 < n; ++i) q[i] = -h[i] * q[i - 1] / (2 * (h[i - 1] + h[i]) - h[i] * c[i - 1]);
            for (size_t i = n - 2; i > 0; --i) e[i] = q[i] - c[i] * e[i + 1];
            V2 D = a ? g.tan[0] : g.tan[1];
            if (!a && !b) {   // The curvature is also the same at the start and at the end.
                r[0] = d[0] = d[n - 1] = {};
                for (size_t i = 1; i + 1 < n; ++i) r[i] = 1 / (2 * (h[i - 1] + h[i]) - h[i] * c[i - 1]) * (3 * h[i] * s[i - 1] + 3 * h[i - 1] * s[i] - h[i] * r[i - 1]);
                back(); const double x = h[n - 2], y = h[0];
                D = 1 / (2 * (x + y) + y * e[n - 2] + x * e[1]) * (3 * y * s[n - 2] + 3 * x * s[0] - y * d[n - 2] - x * d[1]);
                for (size_t i = 1; i + 1 < n; ++i) d[i] = d[i] + e[i] * D;
                d[0] = d[n - 1] = D;
            } else {
                r[0] = d[0] = d[n - 1] = D;
                for (size_t i = 1; i + 1 < n; ++i) r[i] = 1 / (2 * (h[i - 1] + h[i]) - h[i] * c[i - 1]) * (3 * h[i] * s[i - 1] + 3 * h[i - 1] * s[i] - h[i] * r[i - 1]);
                back();
            }
        } else back();
    }
    m = std::move(d);
}
size_t SplineCurve::part(double& u) const {
    size_t i = std::upper_bound(t.begin(), t.end(), u) - t.begin();
    i = std::clamp<size_t>(i, 1, t.size() - 1) - 1; u -= t[i]; return i;
}
V2 SplineCurve::at(double u) const {
    if (u < 0) return p[0] + u * m[0];
    if (u > end()) return p.back() + (u - end()) * m.back();
    size_t i = part(u); double h = t[i + 1] - t[i], x = u / h, y = 1 - x;
    return y * y * (1 + 2 * x) * p[i] + x * x * (3 - 2 * x) * p[i + 1] + h * x * y * y * m[i] - h * x * x * y * m[i + 1];
}
V2 SplineCurve::d1(double u) const {
    if (u <= 0) return m[0];
    if (u >= end()) return m.back();
    size_t i = part(u); double h = t[i + 1] - t[i], x = u / h;
    return 6 * x * (1 - x) / h * (p[i + 1] - p[i]) + (1 - x) * (1 - 3 * x) * m[i] + x * (3 * x - 2) * m[i + 1];
}
std::vector<double> SplineCurve::steps(int n) const {
    std::vector<double> r{0};
    for (size_t i = 0; i + 1 < t.size(); ++i) for (int k = 1; k <= n; ++k) r.push_back(k == n ? t[i + 1] : t[i] + (t[i + 1] - t[i]) * k / n);
    return r;
}
double SplineCurve::nearest(V2 q, bool beyond, int n) const {
    auto f = [&](double u) { return dot(at(u) - q, d1(u)); };   // The slope of the distance. It is zero at the nearest point.
    double best = 0, low = 1e300;
    auto test = [&](double u) { if (double e = len(at(u) - q); e < low) { low = e; best = u; } };
    auto s = steps(n); double fa = f(0), fb = 0, k0 = dot(m[0], m[0]), k1 = dot(m.back(), m.back());
    test(beyond && fa > 0 && k0 > 0 ? -fa / k0 : 0);
    for (size_t i = 0; i + 1 < s.size(); ++i, fa = fb) {   // The distance has a minimum where the slope changes from - to +.
        fb = f(s[i + 1]); if (fa > 0 || fb < 0) continue;
        double a = s[i], b = s[i + 1], ga = fa, gb = fb, c = a;
        for (int j = 0, side = 0; j < 60 && b - a > 1e-14 * end(); ++j) {   // The Illinois method.
            c = gb > ga ? (a * gb - b * ga) / (gb - ga) : (a + b) / 2;
            double g = f(c); if (std::fabs(g) <= 1e-14 * (fb - fa)) break;
            if (g > 0) { b = c; gb = g; if (side == 1) ga /= 2; side = 1; } else { a = c; ga = g; if (side == 2) gb /= 2; side = 2; }
        }
        test(c);
    }
    test(beyond && fa < 0 && k1 > 0 ? end() - fa / k1 : end());
    return best;
}
double SplineCurve::nearestFrom(V2 q, double u) const {
    for (int i = 0; i < 12; ++i) {
        V2 r = at(u) - q, d = d1(u), c{0, 0};
        if (u > 0 && u < end()) {
            double v = u; size_t k = part(v); double h = t[k + 1] - t[k], x = v / h;
            c = 6 * (1 - 2 * x) / (h * h) * (p[k + 1] - p[k]) + 1 / h * ((6 * x - 4) * m[k] + (6 * x - 2) * m[k + 1]);
        }
        double g = dot(d, d) + dot(r, c); if (!(g > 1e-3 * dot(d, d))) break;   // Not near a minimum.
        double s = dot(r, d) / g; u -= s; if (std::fabs(s) < 1e-12 * end()) return u;
    }
    return nearest(q, true);
}
Geometry splinePart(const Geometry& g, double u0, double u1, int& from, int& to) {
    const SplineCurve c(g); Geometry r = g; r.ring = false; const int n = (int)g.pts.size(); const double near = 1e-5;
    r.pts = {c.at(u0)}; r.pace.clear(); std::vector<double> u{u0};
    from = n; to = -1;
    auto keep = [&](int i) { from = std::min(from, i); to = std::max(to, i); };
    for (int i = 0; i < n; ++i) {
        if (len(g.pts[i] - c.at(u0)) < near && std::fabs(c.t[i] - u0) < 1e-3 * c.end()) { keep(i); continue; }
        if (len(g.pts[i] - c.at(u1)) < near && std::fabs(c.t[i] - u1) < 1e-3 * c.end()) { keep(i); continue; }
        if (c.t[i] > u0 && c.t[i] < u1) { keep(i); r.pts.push_back(g.pts[i]); u.push_back(c.t[i]); }
    }
    r.pts.push_back(c.at(u1)); u.push_back(u1);
    for (size_t i = 0; i + 1 < u.size(); ++i) r.pace.push_back((u[i + 1] - u[i]) / len(r.pts[i + 1] - r.pts[i]));
    r.tan[0] = c.d1(u0); r.tan[1] = c.d1(u1);
    return r;
}
}
