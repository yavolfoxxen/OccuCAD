// SPDX-License-Identifier: LGPL-2.1-or-later
#include "along.h"
#include "spline.h"
#include <algorithm>
#include <cmath>
namespace vrcad {
namespace {
constexpr double kPi = 3.14159265358979323846;
V2 sub(V2 a, V2 b) { return {a.x - b.x, a.y - b.y}; }
double dot(V2 a, V2 b) { return a.x * b.x + a.y * b.y; }
double cross(V2 a, V2 b) { return a.x * b.y - a.y * b.x; }
double len(V2 a) { return std::hypot(a.x, a.y); }
V2 unit(V2 a) { const double l = std::max(1e-300, len(a)); return {a.x / l, a.y / l}; }
Constraint wish(Con t, Ref a, Ref b = {}, Ref c = {}) { Constraint k; k.type = t; k.a = a; k.b = b; k.c = c; return k; }
double turned(double t) { t = std::fmod(t, 2 * kPi); return t < 0 ? t + 2 * kPi : t; }
struct Round { V2 c, a, b; double from = 0, span = 2 * kPi;   // An ellipse, a circle or a part of one
    Round(V2 c, V2 a, V2 b, const V2* ends) : c(c), a(a), b(b) { if (ends) { from = angle(ends[0]); span = turned(angle(ends[1]) - from); if (span < 1e-9) span = 2 * kPi; } }
    double angle(V2 p) const { const V2 q = sub(p, c); return std::atan2(dot(q, b) / std::max(1e-18, dot(b, b)), dot(q, a) / std::max(1e-18, dot(a, a))); }
    V2 at(double t) const { const double k = std::cos(t), s = std::sin(t); return {c.x + k * a.x + s * b.x, c.y + k * a.y + s * b.y}; }
    V2 d1(double t) const { const double k = std::cos(t), s = std::sin(t); return {k * b.x - s * a.x, k * b.y - s * a.y}; }
    std::vector<double> breaks() const { std::vector<double> v; for (int i = 0; i <= 32; ++i) v.push_back(from + span * i / 32); return v; }
};
Round roundOf(const Geometry& g) {
    const V2 c = g.type == Geo::Ellipse ? g.at(Center) : V2{g.v[0], g.v[1]};
    if (g.type == Geo::Ellipse) return Round(c, sub(g.at(Start), c), sub(g.at(End), c), g.part() ? g.pts.data() : nullptr);
    const V2 e[2] = {g.type == Geo::Arc ? g.at(Start) : V2{}, g.type == Geo::Arc ? g.at(End) : V2{}}; return Round(c, {g.v[2], 0}, {0, g.v[2]}, g.type == Geo::Arc ? e : nullptr);
}
Segment lineOf(const Sketch& s, int id) { if (id < 0) return {{0, 0}, id == kAxisX ? V2{1, 0} : V2{0, 1}}; const Geometry* g = s.geo(id); return {g->at(Start), g->at(End)}; }
bool isLine(const Sketch& s, int id) { const Geometry* g = s.geo(id); return id == kAxisX || id == kAxisY || (g && g->type == Geo::Line); }
}
std::vector<V2> walk(const std::vector<double>& b, const std::function<V2(double)>& at, const std::function<V2(double)>& d1, const std::vector<double>& parts) {
    static constexpr double x[5] = {0, 0.5384693101056831, -0.5384693101056831, 0.9061798459386640, -0.9061798459386640}, w[5] = {0.5688888888888889, 0.4786286704993665, 0.4786286704993665, 0.2369268850561891, 0.2369268850561891};
    auto length = [&](double u, double v) { const double m = (u + v) / 2, h = (v - u) / 2; double l = 0; for (int i = 0; i < 5; ++i) l += w[i] * len(d1(m + h * x[i])); return l * h; };
    std::vector<double> sum{0}; for (size_t i = 1; i < b.size(); ++i) sum.push_back(sum.back() + length(b[i - 1], b[i]));
    std::vector<V2> out;
    for (double f : parts) {
        if (f <= 0 || f >= 1 || !(sum.back() > 1e-12)) { out.push_back(at(f <= 0 ? b.front() : b.back())); continue; }
        const double want = f * sum.back(); const size_t i = std::min(b.size() - 2, (size_t)(std::upper_bound(sum.begin(), sum.end(), want) - sum.begin()) - 1);
        double u = b[i] + (b[i + 1] - b[i]) * (want - sum[i]) / std::max(1e-300, sum[i + 1] - sum[i]);
        for (int k = 0; k < 20; ++k) { const double e = sum[i] + length(b[i], u) - want, step = e / std::max(1e-12, len(d1(u))); u = std::clamp(u - step, b[i], b[i + 1]); if (std::fabs(e) < 1e-14 * sum.back()) break; }
        out.push_back(at(u));
    }
    return out;
}
std::vector<V2> alongOval(V2 c, V2 a, V2 b, const V2* ends, const std::vector<double>& parts) {
    const Round r(c, a, b, ends); return walk(r.breaks(), [&](double t) { return r.at(t); }, [&](double t) { return r.d1(t); }, parts);
}
std::vector<V2> along(const Geometry& g, const std::vector<double>& parts) {
    if (g.type == Geo::Spline) { const SplineCurve c(g); return c.ok() ? walk(c.steps(4), [&](double u) { return c.at(u); }, [&](double u) { return c.d1(u); }, parts) : std::vector<V2>(); }
    if (g.type == Geo::Ellipse) { const Round r = roundOf(g); return alongOval(r.c, r.a, r.b, g.part() ? g.pts.data() : nullptr, parts); }
    std::vector<V2> out; const V2 a = g.at(Start), b = g.at(End); const Round r = g.type == Geo::Line ? Round({}, {}, {}, nullptr) : roundOf(g);
    for (double f : parts) out.push_back(g.type == Geo::Line ? V2{a.x + f * (b.x - a.x), a.y + f * (b.y - a.y)} : r.at(r.from + f * r.span));
    return out;
}
std::vector<Segment> middleLines(const Sketch& s, int ia, int ib) {
    if (ia == ib || !isLine(s, ia) || !isLine(s, ib)) return {};
    const Segment a = lineOf(s, ia), b = lineOf(s, ib); const V2 u = unit(sub(a.b, a.a)); V2 v = unit(sub(b.b, b.a)); if (dot(u, v) < 0) v = {-v.x, -v.y};
    auto shown = [&](V2 o, V2 d) {   // As long as the two lines
        double lo = 1e300, hi = -1e300; for (auto& [id, l] : {std::pair{ia, a}, {ib, b}}) if (id > 0) for (V2 p : {l.a, l.b}) { const double t = dot(sub(p, o), d); lo = std::min(lo, t); hi = std::max(hi, t); }
        if (!(hi > lo)) { lo = 0; hi = 20; } if (const double least = std::max(len(sub(a.b, a.a)), len(sub(b.b, b.a))) / 2, m = (lo + hi) / 2; hi - lo < least) { lo = m - least / 2; hi = m + least / 2; }
        return Segment{{o.x + lo * d.x, o.y + lo * d.y}, {o.x + hi * d.x, o.y + hi * d.y}};
    };
    const double turn = cross(u, v);
    if (std::fabs(turn) < 1e-7) { const double d = cross(u, sub(b.a, a.a)) / 2; if (std::fabs(d) < 1e-6) return {}; return {shown({a.a.x - u.y * d, a.a.y + u.x * d}, u)}; }
    const double t = cross(sub(b.a, a.a), v) / turn; const V2 x{a.a.x + t * u.x, a.a.y + t * u.y};
    auto out = [&](const Segment& l, V2 d, int id) { const V2 m = id < 0 ? x : V2{(l.a.x + l.b.x) / 2, (l.a.y + l.b.y) / 2}; return dot(sub(m, x), d) < 0 ? V2{-d.x, -d.y} : d; };   // From the corner to the line
    const V2 p = out(a, u, ia), q = out(b, v, ib); return {shown(x, unit({p.x + q.x, p.y + q.y})), shown(x, unit({p.x - q.x, p.y - q.y}))};
}
bool crossPoint(const Sketch& s, V2 from, int geo, V2 near, V2& at, V2& across) {
    if (isLine(s, geo)) { const Segment l = lineOf(s, geo); const V2 d = unit(sub(l.b, l.a)); const double t = dot(sub(from, l.a), d); at = {l.a.x + t * d.x, l.a.y + t * d.y}; across = {-d.y, d.x}; return true; }
    const Geometry* g = s.geo(geo); if (!g || g->type == Geo::Point) return false;
    std::function<V2(double)> p, d; std::vector<double> b; const SplineCurve c(g->type == Geo::Spline ? *g : Geometry{}); const Round r = g->type == Geo::Spline ? Round({}, {}, {}, nullptr) : roundOf(*g);
    if (g->type == Geo::Spline) { if (!c.ok()) return false; p = [&](double u) { return c.at(u); }; d = [&](double u) { return c.d1(u); }; b = c.steps(16); }
    else { p = [&](double u) { return r.at(u); }; d = [&](double u) { return r.d1(u); }; b = r.breaks(); if (std::hypot(from.x - r.c.x, from.y - r.c.y) < 1e-6 && g->type != Geo::Ellipse) return false; }   // From the center, each direction is perpendicular.
    auto f = [&](double u) { return dot(sub(p(u), from), d(u)); }; double best = 1e300;
    auto take = [&](double u) { const V2 q = p(u); if (const double l = len(sub(q, near)); l < best) { best = l; at = q; const V2 t = unit(d(u)); across = {-t.y, t.x}; } };
    for (size_t i = 0; i < b.size(); ++i) {
        if (len(sub(p(b[i]), from)) < 1e-7) take(b[i]); if (i == 0) continue;
        double u = b[i - 1], v = b[i], fu = f(u); if ((fu > 0) == (f(v) > 0)) continue;
        for (int k = 0; k < 60; ++k) { const double m = (u + v) / 2, fm = f(m); if ((fm > 0) == (fu > 0)) { u = m; fu = fm; } else v = m; }
        take((u + v) / 2);
    }
    return best < 1e299;
}
void Sketch::releaseAlong(int curve) { for (auto& k : cons) if (k.type == Con::Along && k.b.geo == curve) { k.type = Con::PointOnObject; k.value = 0; } }
std::vector<double> dividing(const Geometry& g, int n, bool ends) {
    std::vector<double> v; const bool closed = g.type == Geo::Circle || (g.type == Geo::Ellipse && !g.part()) || (g.type == Geo::Spline && g.ring);
    for (int i = 0; i < n; ++i) v.push_back(closed ? (double)i / n : ends ? (n < 2 ? 0.5 : (double)i / (n - 1)) : (double)(i + 1) / (n + 1));
    return v;
}
int addMiddleLine(Sketch& s, int a, int b, const Segment& l) {
    const int id = s.addLine(l.a, l.b); s.geo(id)->construction = true; if (a < 0) std::swap(a, b);   // The ends of the first line give the equations. An axis is short.
    s.addConstraint(Con::Middle, {a, Edge}, {id, Edge}, {b, Edge}); return id;
}
int addCrossLine(Sketch& s, int geo, Ref from, V2 a, V2 b, bool on, Sketch::Wish& w) {
    const int id = s.addLine(a, b); const Ref end{id, on ? Start : End}; const Geometry* g = s.geo(geo); if (from.geo) w.push_back(wish(Con::Coincident, {id, Start}, from));
    w.push_back(wish(Con::PointOnObject, end, {geo, Edge}));
    if (!g || g->type == Geo::Line) w.push_back(wish(Con::Perpendicular, {id, Edge}, {geo, Edge})); else if (g->type == Geo::Circle || g->type == Geo::Arc) w.push_back(wish(Con::PointOnObject, {geo, Center}, {id, Edge})); else w.push_back(wish(Con::Perpendicular, end, {geo, Edge}));
    return id;
}
std::vector<int> addDivision(Sketch& s, int geo, int n, bool ends, Sketch::Wish& w) {
    const Geometry g = *s.geo(geo); const auto parts = dividing(g, n, ends); const auto at = along(g, parts); std::vector<int> ids; for (V2 p : at) ids.push_back(s.addPoint(p));
    for (size_t i = 0; i < at.size(); ++i) {
        if (g.type == Geo::Circle && i == 0) { w.push_back(wish(Con::PointOnObject, {ids[0], Start}, {geo, Edge})); w.push_back(wish(Con::Horizontal, {ids[0], Start}, {geo, Center})); continue; }
        if (g.type == Geo::Circle) s.addConstraint(Con::Rotated, {ids[0], Edge}, {ids[i], Edge}, {geo, Center}); else s.addConstraint(Con::Along, {ids[i], Start}, {geo, Edge});
        s.cons.back().value = g.type == Geo::Circle ? 360 * parts[i] : parts[i];
    }
    return ids;
}
}
