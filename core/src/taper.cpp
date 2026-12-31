// SPDX-License-Identifier: LGPL-2.1-or-later
// Extrudes a profile with inclined sides.
// The sides of a line are planes and the sides of an arc are cones, thus the shape is exact. Other curves first become arcs that are tangent to each other.
// At the height h, the outline moved by d = h * tan(angle) to the side of the material. During this movement a side can become too short, for example
// a small fillet. It then ends in a point, and the sides next to it continue and meet. The movement stops when two other sides touch.
// The draft operation of OpenCASCADE is not used here: it does not accept splines, it cannot remove a side, and with some letters it does not end.
#include "kernel.h"
#include <BRepAdaptor_Curve.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepLib.hxx>
#include <BRepTools.hxx>
#include <BRepTools_WireExplorer.hxx>
#include <BRep_Builder.hxx>
#include <ElSLib.hxx>
#include <Geom2dAPI_Interpolate.hxx>
#include <Geom2d_BSplineCurve.hxx>
#include <Geom2d_Line.hxx>
#include <GeomAPI_Interpolate.hxx>
#include <Geom_BezierCurve.hxx>
#include <Geom_Circle.hxx>
#include <Geom_ConicalSurface.hxx>
#include <Geom_Line.hxx>
#include <Geom_Plane.hxx>
#include <Standard_Failure.hxx>
#include <TColStd_Array1OfInteger.hxx>
#include <TColStd_Array1OfReal.hxx>
#include <TColStd_HArray1OfReal.hxx>
#include <TColgp_Array1OfPnt2d.hxx>
#include <TColgp_HArray1OfPnt.hxx>
#include <TColgp_HArray1OfPnt2d.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <optional>

namespace vrcad {
namespace {
constexpr double kPi = 3.14159265358979323846, kChord = 0.005;   // The arcs of a spline are at most this distance from it (mm), as in a DXF file.
[[noreturn]] void fail(const std::string& s) { throw KernelError{s}; }
double dot(V2 a, V2 b) { return a.x * b.x + a.y * b.y; }
double cross(V2 a, V2 b) { return a.x * b.y - a.y * b.x; }
V2 add(V2 a, V2 b, double k = 1) { return {a.x + b.x * k, a.y + b.y * k}; }
V2 sub(V2 a, V2 b) { return {a.x - b.x, a.y - b.y}; }
V2 left(V2 a) { return {-a.y, a.x}; }
double len(V2 a) { return std::hypot(a.x, a.y); }
V2 unit(V2 a) { const double l = len(a); return l > 0 ? V2{a.x / l, a.y / l} : V2{1, 0}; }
double turnOf(V2 a, V2 b) { return std::atan2(cross(a, b), dot(a, b)); }

// A line or an arc with a direction. The material is on the left side.
struct Side {
    bool arc = false; V2 t{1, 0}, c; double k = 0, r = 0; int s = 1, id = -1;   // line: direction t, left(t) * x = k. arc: center, radius, 1 = counterclockwise
    V2 a, b;   // The ends in the sketch
    double radius(double d) const { return r - s * d; }
    V2 tangent(V2 p) const { if (!arc) return t; const V2 q = left(unit(sub(p, c))); return {q.x * s, q.y * s}; }
    V2 normal(V2 p) const { return left(tangent(p)); }
};
Side lineSide(V2 a, V2 b) { Side q; q.t = unit(sub(b, a)); q.k = dot(left(q.t), a); q.a = a; q.b = b; return q; }
Side arcSide(V2 c, double r, int s, V2 a, V2 b) { Side q; q.arc = true; q.c = c; q.r = r; q.s = s; q.a = a; q.b = b; return q; }

// The point where two sides meet, at each distance d
struct Joint {
    int i, j; bool smooth = false; int sign = 1; V2 at, n; double from = 0, to = 0;   // smooth: the point goes along the normal n.
    int v0 = -1, v1 = -1, key = -1;   // The points at the two ends. key: the corner of the profile
};
std::optional<V2> meet(const Side& a, const Side& b, const Joint& q, double d) {
    if (q.smooth) return add(q.at, q.n, d - q.from);
    if (!a.arc && !b.arc) { const double x = cross(a.t, b.t); if (std::fabs(x) < 1e-12) return {}; const V2 n = left(a.t), m = left(b.t); const double k = a.k + d, l = b.k + d; return V2{(k * m.y - l * n.y) / x, (n.x * l - m.x * k) / x}; }
    V2 p, u; double h;   // The two possible points are p + u * h and p - u * h.
    if (a.arc && b.arc) {
        const double r = a.radius(d), s = b.radius(d); if (r < -1e-9 || s < -1e-9) return {};
        const V2 v = sub(b.c, a.c); const double l = len(v); if (l < 1e-12) return {};
        const double x = (l * l + r * r - s * s) / (2 * l); h = r * r - x * x; p = add(a.c, v, x / l); u = left(unit(v));
    } else {
        const Side &l = a.arc ? b : a, &c = a.arc ? a : b; const double r = c.radius(d); if (r < -1e-9) return {};
        const V2 n = left(l.t); const double e = l.k + d - dot(n, c.c); h = r * r - e * e; p = add(c.c, n, e); u = l.t;
    }
    if (h < -1e-10) return {};
    h = std::sqrt(std::max(0.0, h)); const V2 x = add(p, u, h), y = add(p, u, -h);
    return q.sign * cross(a.tangent(x), b.tangent(x)) >= q.sign * cross(a.tangent(y), b.tangent(y)) ? x : y;
}
bool makeJoint(const std::vector<Side>& all, Joint& q, double limit) {
    const V2 a = all[q.i].tangent(q.at), b = all[q.j].tangent(q.at); const double x = cross(a, b);
    if (std::fabs(x) < limit) { if (dot(a, b) < 0) return false; q.smooth = true; q.n = left(unit(add(a, b))); }
    else q.sign = x > 0 ? 1 : -1;
    return true;
}

// The movement of one closed outline
struct Loop {
    std::vector<Side> all, sides; std::vector<Joint> joints;   // sides: without the cones at inner corners
    struct Step { double from, to; std::vector<int> on, in, out; };   // The sides that exist, with the joints at their starts and ends
    std::vector<Step> steps; std::vector<V2> points; double end = 0; bool gone = false;   // end: the movement is correct until here.
    bool circle() const { return all.size() == 1; }
    std::optional<double> length(const Step& s, size_t k, double d, double& turn) const {   // turn: the last angle of the arc
        const Side& q = all[s.on[k]]; if (q.arc && q.radius(d) <= 0) return {};
        const Joint &x = joints[s.in[k]], &y = joints[s.out[k]]; const auto a = meet(all[x.i], all[x.j], x, d), b = meet(all[y.i], all[y.j], y, d); if (!a || !b) return {};
        if (!q.arc) return dot(sub(*b, *a), q.t);
        double w = q.s * turnOf(sub(*a, q.c), sub(*b, q.c)); turn += std::remainder(w - turn, 2 * kPi); return turn * q.radius(d);
    }
    void run(double D) {
        steps.clear(); joints.clear(); points.clear(); if (!sides.empty()) all = sides; else sides = all; end = D; gone = false;
        if (circle()) { if (all[0].radius(D) <= 1e-6) { end = all[0].r; gone = true; } steps.push_back({0, end, {0}, {}, {}}); return; }
        const std::vector<Side> old = all; const int count = (int)old.size(); all.clear(); std::vector<double> turn;
        for (int i = 0; i < count; ++i) {
            Joint q; q.i = i; q.j = (i + 1) % count; q.at = {(old[i].b.x + old[q.j].a.x) / 2, (old[i].b.y + old[q.j].a.y) / 2}; q.to = D; q.key = i; q.v0 = (int)points.size(); points.push_back(q.at);
            if (!makeJoint(old, q, 1e-5)) { end = 0; gone = true; return; }
            all.push_back(old[i]); all.back().id = i; const bool sharp = q.smooth || q.sign > 0 || meet(old[q.i], old[q.j], q, D); q.i = (int)all.size() - 1; q.j = q.i + 1;
            if (sharp) { joints.push_back(q); continue; }
            // An inner corner next to a curve can open. Then a cone with its point at the corner is between the two sides.
            const V2 n = old[i].normal(q.at), m = old[(i + 1) % count].normal(q.at); q.smooth = true; q.n = n; joints.push_back(q);
            all.push_back(arcSide(q.at, 0, -1, n, m)); q.i = q.j; ++q.j; q.n = m; joints.push_back(q);
        }
        const int n = (int)all.size(); joints.back().j = 0; Step s{0, D, {}, {}, {}}; turn.resize(n); std::vector<double> stop(n, -1);
        for (int i = 0; i < n; ++i) s.on.push_back(i), s.in.push_back((i + n - 1) % n), s.out.push_back(i);
        for (int i = 0; i < n; ++i) if (all[i].id < 0) turn[i] = -turnOf(all[i].a, all[i].b); else if (all[i].arc) { double w = std::fmod(all[i].s * turnOf(sub(all[i].a, all[i].c), sub(all[i].b, all[i].c)) + 2 * kPi, 2 * kPi); turn[i] = w; }
        double now = 0;
        for (int guard = 0; guard <= n; ++guard) {
            // The distance at which each side ends
            double next = D; bool hit = false;
            for (size_t k = 0; k < s.on.size(); ++k) {
                const int i = s.on[k];
                if (stop[i] < 0) {
                    double lo = now, w = turn[i], hi = -1; constexpr int kN = 16;
                    for (int m = 1; m <= kN && hi < 0; ++m) { const double x = now + (D - now) * m / kN; double v = w; auto l = length(s, k, x, v); if (!l || *l <= 0) hi = x; else lo = x, w = v; }
                    if (hi < 0) stop[i] = 2 * D + 1; else { for (int m = 0; m < 60 && hi - lo > 1e-15 * (1 + hi); ++m) { const double x = (lo + hi) / 2; double v = w; auto l = length(s, k, x, v); if (!l || *l <= 0) hi = x; else lo = x, w = v; } stop[i] = lo; }
                }
                if (stop[i] <= next) next = stop[i], hit = true;
            }
            for (size_t k = 0; k < s.on.size(); ++k) length(s, k, next, turn[s.on[k]]);
            s.from = now; s.to = next; steps.push_back(s); now = next;
            if (!hit) return;
            // Remove the sides that have no length now.
            const size_t m = s.on.size(); std::vector<bool> off(m); size_t left = m;
            for (size_t k = 0; k < m; ++k) { double w = turn[s.on[k]]; auto l = length(s, k, now, w); if (all[s.on[k]].arc && all[s.on[k]].radius(now) < 1e-7) l = 0; if (l && *l < 1e-5) off[k] = true, --left; }
            if (left == m || left < 2) { end = now; gone = left < 2; return; }
            size_t first = 0; while (off[first]) ++first;
            Step t = s; t.on.clear(); t.in.clear(); t.out.clear(); std::vector<int> fresh;
            for (size_t u = 0; u < m;) {
                const size_t k = (first + u) % m; size_t v = u + 1; while (off[(first + v) % m]) ++v;   // The next side that stays
                int out = s.out[k];
                if (v > u + 1) {
                    V2 p{0, 0}; int c = 0; for (size_t w = u; w < v; ++w) { const Joint& q = joints[s.out[(first + w) % m]]; if (auto x = meet(all[q.i], all[q.j], q, now)) p = add(p, *x), ++c; }
                    Joint q; q.i = s.on[k]; q.j = s.on[(first + v) % m]; q.at = {p.x / c, p.y / c}; q.from = now; q.to = D;
                    if (!makeJoint(all, q, 1e-6)) { end = now; return; }
                    if (auto x = meet(all[q.i], all[q.j], q, now); x && len(sub(*x, q.at)) < 1e-4) q.at = *x;
                    q.v0 = (int)points.size(); points.push_back(q.at);
                    for (size_t w = u; w < v; ++w) { Joint& o = joints[s.out[(first + w) % m]]; o.to = now; o.v1 = q.v0; }
                    out = (int)joints.size(); joints.push_back(q); stop[q.i] = stop[q.j] = -1;
                }
                t.on.push_back(s.on[k]); t.out.push_back(out); u = v;
            }
            for (size_t k = 0; k < t.on.size(); ++k) t.in.push_back(t.out[(k + t.on.size() - 1) % t.on.size()]);
            s = t;
        }
        end = now;
    }
};

// One side at one distance
struct Piece { const Side* s; double r; V2 a, b; double x0, x1, y0, y1; bool full = false; int loop, in, out; bool smooth = false; };
double sweepOf(const Piece& p) { return p.full ? 2 * kPi : std::fmod(p.s->s * turnOf(sub(p.a, p.s->c), sub(p.b, p.s->c)) + 2 * kPi, 2 * kPi); }
bool holds(const Piece& p, V2 q) {
    constexpr double e = 1e-7;
    if (!p.s->arc) { const double x = dot(sub(q, p.a), p.s->t); return x > -e && x < dot(sub(p.b, p.a), p.s->t) + e; }
    if (p.full) return true;
    const double w = std::fmod(p.s->s * turnOf(sub(p.a, p.s->c), sub(q, p.s->c)) + 2 * kPi, 2 * kPi), t = e / std::max(p.r, 1e-6); return w < sweepOf(p) + t || w > 2 * kPi - t;
}
bool touch(const Piece& p, const Piece& q) {
    if (p.x0 > q.x1 || q.x0 > p.x1 || p.y0 > q.y1 || q.y0 > p.y1) return false;
    std::vector<V2> at;
    if (!p.s->arc && !q.s->arc) {
        const double x = cross(p.s->t, q.s->t);
        if (std::fabs(x) < 1e-9) { if (std::fabs(cross(p.s->t, sub(q.a, p.a))) < 1e-7) at = {q.a, q.b, p.a, p.b}; }
        else at.push_back(add(p.a, p.s->t, cross(sub(q.a, p.a), q.s->t) / x));
    } else if (p.s->arc && q.s->arc) {
        const V2 v = sub(q.s->c, p.s->c); const double l = len(v);
        if (l < 1e-9) { if (std::fabs(p.r - q.r) < 1e-7) at = {q.a, q.b, p.a, p.b}; }
        else { const double x = (l * l + p.r * p.r - q.r * q.r) / (2 * l), h = p.r * p.r - x * x; if (h >= 0) { const V2 m = add(p.s->c, v, x / l), u = left(unit(v)); at = {add(m, u, std::sqrt(h)), add(m, u, -std::sqrt(h))}; } }
    } else {
        const Piece &l = p.s->arc ? q : p, &c = p.s->arc ? p : q; const double x = dot(sub(c.s->c, l.a), l.s->t); const V2 m = add(l.a, l.s->t, x); const double h = c.r * c.r - dot(sub(c.s->c, m), sub(c.s->c, m));
        if (h >= 0) at = {add(m, l.s->t, std::sqrt(h)), add(m, l.s->t, -std::sqrt(h))};
    }
    const bool after = p.loop == q.loop && p.out >= 0 && p.out == q.in, before = p.loop == q.loop && p.in >= 0 && p.in == q.out;
    for (V2 x : at) if (holds(p, x) && holds(q, x)) {
        if (after && (p.smooth || len(sub(x, p.b)) < 1e-4)) continue;
        if (before && (q.smooth || len(sub(x, p.a)) < 1e-4)) continue;
        return true;
    }
    return false;
}
bool apart(const std::vector<Loop>& loops, double d) {   // True if no two sides touch
    std::vector<Piece> all;
    for (size_t n = 0; n < loops.size(); ++n) {
        const Loop& l = loops[n]; const Loop::Step* s = nullptr; for (auto& q : l.steps) if (d >= q.from && d <= q.to) s = &q; if (!s) return false;
        for (size_t k = 0; k < s->on.size(); ++k) {
            Piece p; p.s = &l.all[s->on[k]]; p.r = p.s->arc ? p.s->radius(d) : 0; p.loop = (int)n; p.in = p.out = -1;
            if (l.circle()) p.full = true, p.a = p.b = add(p.s->c, V2{1, 0}, p.r);
            else { p.in = s->in[k]; p.out = s->out[k]; const Joint &x = l.joints[p.in], &y = l.joints[p.out]; auto a = meet(l.all[x.i], l.all[x.j], x, d), b = meet(l.all[y.i], l.all[y.j], y, d); if (!a || !b) return false; p.a = *a; p.b = *b; p.smooth = y.smooth; }
            p.x0 = std::min(p.a.x, p.b.x); p.x1 = std::max(p.a.x, p.b.x); p.y0 = std::min(p.a.y, p.b.y); p.y1 = std::max(p.a.y, p.b.y);
            if (p.s->arc) for (int i = 0; i < 4; ++i) { const V2 e = add(p.s->c, V2{i == 0 ? 1. : i == 1 ? -1. : 0., i == 2 ? 1. : i == 3 ? -1. : 0.}, p.r); if (holds(p, e)) p.x0 = std::min(p.x0, e.x), p.x1 = std::max(p.x1, e.x), p.y0 = std::min(p.y0, e.y), p.y1 = std::max(p.y1, e.y); }
            all.push_back(p);
        }
    }
    std::sort(all.begin(), all.end(), [](auto& a, auto& b) { return a.x0 < b.x0; });
    for (size_t i = 0; i < all.size(); ++i) for (size_t j = i + 1; j < all.size() && all[j].x0 <= all[i].x1; ++j) if (touch(all[i], all[j])) return false;
    return true;
}
// The largest distance that is correct, not more than D
double reach(std::vector<Loop>& loops, double D) {
    double end = D; for (auto& l : loops) l.run(D), end = std::min(end, l.end);
    std::vector<double> at; for (int i = 1; i <= 16; ++i) at.push_back(end * i / 16 * (end < D && i == 16 ? 1 - 1e-6 : 1));
    for (auto& l : loops) for (auto& s : l.steps) if (s.to - s.from > 1e-6 && s.to <= end) at.push_back((s.from + s.to) / 2);
    std::sort(at.begin(), at.end()); double good = 0;
    for (double d : at) { if (apart(loops, d)) { good = d; continue; } double hi = d; for (int i = 0; i < 40; ++i) { const double m = (good + hi) / 2; (apart(loops, m) ? good : hi) = m; } return good; }
    return end;
}

// Curves to lines and arcs
struct Curve { std::function<V2(double)> at, dir; int kind = 0, cuts = 0; Side exact; V2 a, b, ta, tb; };   // kind 0 = other, 1 = line, 2 = arc, 3 = circle
bool arcTo(std::vector<Side>& out, V2 a, V2 t, V2 b) {   // Starts at a in the direction t. Gives false if the arc is half a circle or more.
    const V2 v = sub(b, a); const double l = len(v), x = cross(t, v); if (l < 1e-7) return true; if (dot(t, v) <= 0) return false;
    if (std::fabs(x) < 1e-6 * l) { out.push_back(lineSide(a, b)); return true; }
    const double r = l * l / (2 * x); out.push_back(arcSide(add(a, left(t), r), std::fabs(r), r > 0 ? 1 : -1, a, b)); return true;
}
void biarcs(std::vector<Side>& out, const Curve& c, double u, double v, V2 tu, V2 tv, int depth) {
    const V2 a = c.at(u), b = c.at(v), w = sub(b, a); std::vector<Side> two; bool good = len(w) > 1e-9;
    if (good) {
        const V2 t = add(tu, tv); const double k = 2 * (1 - dot(tu, tv)), vt = dot(w, t), q = std::fabs(k) < 1e-12 ? (std::fabs(dot(w, tv)) < 1e-12 ? -1 : dot(w, w) / (4 * dot(w, tv))) : (-vt + std::sqrt(vt * vt + k * dot(w, w))) / k;
        good = q > 0;
        if (good) { const V2 p = add(a, tu, q), r = add(b, tv, -q), m{(p.x + r.x) / 2, (p.y + r.y) / 2}, tm = unit(sub(r, p)); good = arcTo(two, a, tu, m) && arcTo(two, m, tm, b) && !two.empty(); }
    }
    if (good) for (double k : {0.1, 0.25, 0.4, 0.5, 0.6, 0.75, 0.9}) { const V2 p = c.at(u + (v - u) * k); double e = 1e9; for (auto& s : two) e = std::min(e, s.arc ? std::fabs(len(sub(p, s.c)) - s.r) : std::fabs(dot(left(s.t), p) - s.k)); if (e > kChord) good = false; }
    if ((!good && depth < 12) || depth < c.cuts) { const double m = (u + v) / 2; const V2 t = unit(c.dir(m)); biarcs(out, c, u, m, tu, t, depth + 1); biarcs(out, c, m, v, t, tv, depth + 1); return; }
    if (!good) fail("The sides of this profile cannot be inclined"); out.insert(out.end(), two.begin(), two.end());
}
Loop loopOf(const TopoDS_Wire& w, const TopoDS_Face& f, const gp_Ax3& a, bool outer) {
    const gp_XYZ X = a.XDirection().XYZ(), Y = a.YDirection().XYZ(), O = a.Location().XYZ(); std::vector<Curve> all; int n = 0;
    for (TopExp_Explorer e(w, TopAbs_EDGE); e.More(); e.Next()) if (!BRep_Tool::Degenerated(TopoDS::Edge(e.Current()))) ++n;
    for (BRepTools_WireExplorer e(w, f); e.More(); e.Next()) {
        auto g = std::make_shared<BRepAdaptor_Curve>(e.Current()); const bool back = e.Orientation() == TopAbs_REVERSED; const double p = back ? g->LastParameter() : g->FirstParameter(), q = back ? g->FirstParameter() : g->LastParameter();
        Curve c; c.at = [=](double t) { const gp_XYZ v = g->Value(p + (q - p) * t).XYZ() - O; return V2{v * X, v * Y}; };
        c.dir = [=](double t) { gp_Pnt x; gp_Vec v; g->D1(p + (q - p) * t, x, v); if (v.Magnitude() < 1e-9) { const double h = t < 0.5 ? 1e-4 : -1e-4; v = gp_Vec(x, g->Value(p + (q - p) * (t + h))) * (h * (q - p) > 0 ? 1 : -1); } return V2{v.XYZ() * X * (back ? -1 : 1), v.XYZ() * Y * (back ? -1 : 1)}; };
        c.a = c.at(0); c.b = c.at(1); c.ta = unit(c.dir(0)); c.tb = unit(c.dir(1));
        if (g->GetType() == GeomAbs_Line) c.kind = 1, c.exact = lineSide(c.a, c.b);
        else if (g->GetType() == GeomAbs_Circle) { const gp_XYZ o = g->Circle().Location().XYZ() - O; const V2 m{o * X, o * Y}; const bool full = std::fabs(std::fabs(q - p) - 2 * kPi) < 1e-9; c.kind = full ? 3 : 2; c.exact = arcSide(m, g->Circle().Radius(), cross(sub(c.a, m), c.ta) > 0 ? 1 : -1, c.a, c.b); }
        else c.cuts = g->GetType() == GeomAbs_Ellipse ? 2 : g->GetType() == GeomAbs_BSplineCurve && g->NbKnots() > 2 ? std::min(5, (int)std::ceil(std::log2(g->NbKnots() - 1))) : 0;
        all.push_back(c);
    }
    if ((int)all.size() != n || !n) fail("The sides of this profile cannot be inclined");
    // Letters have corners that are almost smooth. Make them smooth, because the sides there are almost parallel.
    for (int i = 0; i < n; ++i) { Curve &x = all[i], &y = all[(i + 1) % n]; if ((x.kind && y.kind) || std::fabs(turnOf(x.tb, y.ta)) > 3 * kPi / 180) continue; const V2 t = x.kind ? x.tb : y.kind ? y.ta : unit(add(x.tb, y.ta)); x.tb = y.ta = t; }
    Loop l; double size = 0;
    for (auto& c : all) { if (c.kind) l.all.push_back(c.exact); else biarcs(l.all, c, 0, 1, c.ta, c.tb, 0); }
    if (l.all.size() == 1 && all[0].kind != 3) fail("The sides of this profile cannot be inclined");
    for (auto& s : l.all) { size += cross(s.a, s.b) / 2; if (s.arc) { const double t = l.all.size() == 1 ? 2 * kPi : std::fmod(s.s * turnOf(sub(s.a, s.c), sub(s.b, s.c)) + 2 * kPi, 2 * kPi); size += s.s * s.r * s.r * (t - std::sin(t)) / 2; } }
    if ((size > 0) != outer) {   // The other direction
        std::reverse(l.all.begin(), l.all.end());
        for (auto& s : l.all) { std::swap(s.a, s.b); s.s = -s.s; if (!s.arc) s.t = {-s.t.x, -s.t.y}, s.k = -s.k; }
    }
    return l;
}

// The solid
struct Maker {
    const gp_Ax3& ax; double tan; bool inside = false;   // inside: the material is on the right side of the outlines.
    BRep_Builder b; TopoDS_Shell shell; std::map<std::pair<int, int>, TopoDS_Edge> base; std::map<std::pair<int, int>, TopoDS_Vertex> corner;
    gp_Pnt at(V2 p, double h) const { return ax.Location().XYZ() + ax.XDirection().XYZ() * p.x + ax.YDirection().XYZ() * p.y + ax.Direction().XYZ() * h; }
    gp_Vec vec(V2 p, double h = 0) const { return ax.XDirection().XYZ() * p.x + ax.YDirection().XYZ() * p.y + ax.Direction().XYZ() * h; }
    TopoDS_Vertex vertex(V2 p, double h) { TopoDS_Vertex v; b.MakeVertex(v, at(p, h), 1e-7); return v; }
    TopoDS_Edge edge(const Handle(Geom_Curve)& c, double f, double l, const TopoDS_Vertex& x, const TopoDS_Vertex& y) {
        TopoDS_Edge e; b.MakeEdge(e, c, 1e-7); b.Add(e, x.Oriented(TopAbs_FORWARD)); b.Add(e, y.Oriented(TopAbs_REVERSED)); b.Range(e, f, l);
        const double p = c->Value(f).Distance(BRep_Tool::Pnt(x)), q = c->Value(l).Distance(BRep_Tool::Pnt(y)); if (p > 1e-7) b.UpdateVertex(x, p * 1.01); if (q > 1e-7) b.UpdateVertex(y, q * 1.01); return e;
    }
    TopoDS_Edge line(const TopoDS_Vertex& x, const TopoDS_Vertex& y) { const gp_Pnt p = BRep_Tool::Pnt(x), q = BRep_Tool::Pnt(y); return edge(new Geom_Line(p, gp_Dir(gp_Vec(p, q))), 0, p.Distance(q), x, y); }
    TopoDS_Edge flat(const Side& s, double h, double r, const TopoDS_Vertex& x, const TopoDS_Vertex& y) {   // The side at one height
        if (!s.arc) return line(x, y);
        const gp_Pnt c = at(s.c, h); const gp_Dir z = ax.Direction().XYZ() * s.s;
        if (x.IsSame(y)) return edge(new Geom_Circle(gp_Ax2(c, z, gp_Dir(vec({1, 0}))), r), 0, 2 * kPi, x, y);
        const gp_Vec p(c, BRep_Tool::Pnt(x)), q(c, BRep_Tool::Pnt(y)); double t = p.AngleWithRef(q, gp_Vec(z)); if (t <= 0) t += 2 * kPi;
        return edge(new Geom_Circle(gp_Ax2(c, z, gp_Dir(p)), r), 0, t, x, y);
    }
    // The edge between two sides. All sides have the same angle, thus it is a line or a part of a conic.
    TopoDS_Edge rising(const Side& s, const Side& t, const Joint& q, double d0, double d1, int up, const TopoDS_Vertex& x, const TopoDS_Vertex& y) {
        if (q.smooth || (!s.arc && !t.arc)) return line(x, y);
        const double k = up / tan; auto point = [&](double d) { auto p = meet(s, t, q, d); if (!p) fail("The sides of this profile cannot be inclined"); return at(*p, d * k); };
        const gp_Pnt a = BRep_Tool::Pnt(x), c = BRep_Tool::Pnt(y), m = point((d0 + d1) / 2); const gp_Vec v(a, c); if (gp_Vec(a, m).Crossed(v).Magnitude() < 1e-8 * v.Magnitude()) return line(x, y);
        auto speed = [&](double d) { V2 p = *meet(s, t, q, d), n = s.normal(p), o = t.normal(p); const double w = cross(n, o); return std::fabs(w) < 1e-9 ? gp_Vec() : vec({(o.y - n.y) / w, (n.x - o.x) / w}, k); };
        const gp_Vec u = speed(d0), w = speed(d1), z = v.Crossed(gp_Vec(a, m)); const double g = u.Crossed(w).Dot(z);
        if (std::fabs(g) > 1e-20) {
            const double l = v.Crossed(w).Dot(z) / g; const gp_Pnt mid = a.Translated(u * l);   // The two tangents meet here.
            const gp_Vec e1(a, mid); const double area = e1.Crossed(v).Dot(z); const gp_Vec o(a, m);   // m = a + p * (mid - a) + r * (c - a)
            const double p = o.Crossed(v).Dot(z) / area, r = e1.Crossed(o).Dot(z) / area, j = 1 - p - r;
            if (l * up * tan > 0 && p > 1e-12 && r > 1e-12 && j > 1e-12) {
                TColgp_Array1OfPnt ps(1, 3); ps(1) = a; ps(2) = mid; ps(3) = c; TColStd_Array1OfReal ws(1, 3); ws(1) = ws(3) = 1; ws(2) = p / (2 * std::sqrt(j * r));
                if (ws(2) > 1e-3 && ws(2) < 1e3) { Handle(Geom_BezierCurve) b = new Geom_BezierCurve(ps, ws); return edge(b, 0, 1, x, y); }
            }
        }
        Handle(TColgp_HArray1OfPnt) ps = new TColgp_HArray1OfPnt(1, 17); ps->SetValue(1, a); ps->SetValue(17, c); for (int i = 1; i < 16; ++i) ps->SetValue(i + 1, point(d0 + (d1 - d0) * i / 16));
        GeomAPI_Interpolate i(ps, false, 1e-9); i.Perform(); if (!i.IsDone()) fail("The sides of this profile cannot be inclined"); return edge(i.Curve(), i.Curve()->FirstParameter(), i.Curve()->LastParameter(), x, y);
    }
    // Puts the curve of an edge on a cone. "u" is the angle at its start in the direction of the edge, and then at its end. Thus the edges stay together at the seam.
    void trace(const TopoDS_Edge& e, const Handle(Geom_ConicalSurface)& c, std::optional<double>& u) {
        double f, l; const Handle(Geom_Curve) g = BRep_Tool::Curve(e, f, l); const bool simple = !Handle(Geom_Line)::DownCast(g).IsNull() || !Handle(Geom_Circle)::DownCast(g).IsNull(); constexpr int n = 41; const bool back = e.Orientation() == TopAbs_REVERSED;
        std::vector<gp_Pnt2d> all(n); for (int i = 0; i < n; ++i) { double u, v; ElSLib::Parameters(c->Cone(), g->Value(f + (l - f) * i / (n - 1)), u, v); if (i) u = all[i - 1].X() + std::remainder(u - all[i - 1].X(), 2 * kPi); all[i] = {u, v}; }
        auto turns = [&](double x) { return u ? 2 * kPi * std::round((*u - x) / (2 * kPi)) : 0; }; Handle(Geom2d_Curve) q;
        if (simple) {   // One end can be the point of the cone. There, the angle is not known.
            const double r0 = c->RefRadius(), sn = std::sin(c->SemiAngle()); gp_Pnt2d a = all[0], b = all[n - 1]; if (!Handle(Geom_Line)::DownCast(g).IsNull()) { if (std::fabs(r0 + a.Y() * sn) < std::fabs(r0 + b.Y() * sn)) a.SetX(b.X()); else b.SetX(a.X()); }
            const double w = turns(back ? b.X() : a.X()); a.SetX(a.X() + w); b.SetX(b.X() + w); u = back ? a.X() : b.X();
            TColgp_Array1OfPnt2d ps(1, 2); ps(1) = a; ps(2) = b; TColStd_Array1OfReal ks(1, 2); ks(1) = f; ks(2) = l; TColStd_Array1OfInteger ms(1, 2); ms(1) = ms(2) = 2; q = new Geom2d_BSplineCurve(ps, ks, ms, 1);
        } else {
            Handle(TColgp_HArray1OfPnt2d) ps = new TColgp_HArray1OfPnt2d(1, n); Handle(TColStd_HArray1OfReal) ts = new TColStd_HArray1OfReal(1, n);
            const double w = turns(all[back ? n - 1 : 0].X()); for (int i = 0; i < n; ++i) ts->SetValue(i + 1, f + (l - f) * i / (n - 1)), ps->SetValue(i + 1, all[i].Translated(gp_Vec2d(w, 0)));
            u = all[back ? 0 : n - 1].X() + w;
            Geom2dAPI_Interpolate i(ps, ts, false, 1e-12); i.Perform(); if (!i.IsDone()) fail("The sides of this profile cannot be inclined"); q = i.Curve();
        }
        b.UpdateEdge(e, q, c, TopLoc_Location(), 1e-7);
    }
    // Adds a face. The edges go counterclockwise around "turn". "out" is the direction away from the material.
    void face(const Handle(Geom_Surface)& s, std::vector<std::vector<TopoDS_Edge>> wires, const gp_Vec& normal, const gp_Vec& turn, const gp_Vec& out, const std::function<void(TopoDS_Face&, TopoDS_Wire&)>& more = {}) {
        TopoDS_Face f; b.MakeFace(f, s, 1e-7); const bool cone = !Handle(Geom_ConicalSurface)::DownCast(s).IsNull();
        for (auto& l : wires) {
            TopoDS_Wire w; b.MakeWire(w); std::optional<double> u; for (auto& e : l) { b.Add(w, e); if (cone) trace(e, Handle(Geom_ConicalSurface)::DownCast(s), u); }
            if (more) more(f, w); w.Closed(true); b.Add(f, normal.Dot(turn) > 0 ? w : TopoDS::Wire(w.Reversed()));
        }
        b.Add(shell, f.Oriented(normal.Dot(out) > 0 ? TopAbs_FORWARD : TopAbs_REVERSED));
    }
    // One direction, from the distance d0 to d1. k: the height for each unit of d. The result has the edges at the two ends.
    void sides(std::vector<Loop>& loops, double d0, double d1, double k, bool shared, std::vector<std::vector<TopoDS_Edge>>& low, std::vector<std::vector<TopoDS_Edge>>& high) {
        const int up = k > 0 ? 1 : -1; const double small = 1e-7; low.clear(); high.clear();
        for (size_t n = 0; n < loops.size(); ++n) {
            Loop& l = loops[n]; low.emplace_back(); high.emplace_back();
            if (l.circle()) {
                const Side& s = l.all[0]; const double r0 = s.radius(d0), r1 = s.radius(d1); TopoDS_Vertex x = shared && corner.count({(int)n, 0}) ? corner[{(int)n, 0}] : vertex(add(s.c, {1, 0}, r0), d0 * k), y = vertex(add(s.c, {1, 0}, r1), d1 * k);
                TopoDS_Edge e = shared && base.count({(int)n, 0}) ? base[{(int)n, 0}] : flat(s, d0 * k, r0, x, x), g = flat(s, d1 * k, r1, y, y), seam = line(x, y); if (shared) corner[{(int)n, 0}] = x, base[{(int)n, 0}] = e;
                low.back() = {e}; high.back() = {g}; Handle(Geom_ConicalSurface) c = cone(s, k, vec({1, 0})); const double ca = std::cos(c->SemiAngle()), v0 = d0 * k * up / ca, v1 = d1 * k * up / ca; const int w = s.s * up;
                const TopLoc_Location here; b.UpdateEdge(e, new Geom2d_Line(gp_Pnt2d(w > 0 ? 0 : 2 * kPi, v0), gp_Dir2d(w, 0)), c, here, 1e-7); b.UpdateEdge(g, new Geom2d_Line(gp_Pnt2d(w > 0 ? 0 : 2 * kPi, v1), gp_Dir2d(w, 0)), c, here, 1e-7);
                Handle(Geom2d_Line) z = new Geom2d_Line(gp_Pnt2d(0, v0), gp_Dir2d(0, 1)), q = new Geom2d_Line(gp_Pnt2d(2 * kPi, v0), gp_Dir2d(0, 1));
                TopoDS_Edge f = seam;
                const gp_Pnt p = at(add(s.c, {1, 0}, r0), d0 * k); const V2 t = s.tangent(add(s.c, {1, 0}, r0));
                // The first curve is for the forward edge in the face. face0() can change the direction of the wire.
                if ((w > 0) == (normalAt(c, p, k).Dot(vec(t).Crossed(vec({0, 0}, up))) > 0)) b.UpdateEdge(f, q, z, c, here, 1e-7); else b.UpdateEdge(f, z, q, c, here, 1e-7);
                face0(c, {e, f, TopoDS::Edge(g.Reversed()), TopoDS::Edge(f.Reversed())}, normalAt(c, p, k), vec(t).Crossed(vec({0, 0}, up)), vec(left(t)) * (inside ? 1 : -1));
                continue;
            }
            auto pointOf = [&](const Joint& q, double d) { auto p = meet(l.all[q.i], l.all[q.j], q, d); if (!p) fail("The sides of this profile cannot be inclined"); return *p; };
            std::map<int, TopoDS_Vertex> inner, first, last; std::map<int, TopoDS_Edge> rise;   // The points where a side ends; the ends and the edge of each joint
            std::map<int, TopoDS_Vertex> own;
            auto within = [&](int v, double d) { if (!inner.count(v)) inner[v] = vertex(l.points[v], d * k); return inner[v]; };
            for (int i = 0; i < (int)l.joints.size(); ++i) {
                const Joint& q = l.joints[i]; const double f = std::max(q.from, d0), t = std::min(q.v1 >= 0 ? q.to : d1, d1); if (t < f - 1e-12) continue; if (q.from > d1) continue;
                if (q.from > d0) first[i] = within(q.v0, q.from);
                else if (d0 > 0 || q.key < 0) first[i] = vertex(pointOf(q, d0), d0 * k);
                else { auto& v = shared ? corner[{(int)n, q.key}] : own[q.key]; if (v.IsNull()) v = vertex(pointOf(q, d0), 0); first[i] = v; }
                if (t - f < small) { last[i] = first[i]; if (q.v1 >= 0 && q.to <= d1) inner[q.v1] = first[i]; continue; }
                last[i] = q.v1 >= 0 && q.to <= d1 ? within(q.v1, q.to) : vertex(pointOf(q, d1), d1 * k);
                rise[i] = rising(l.all[q.i], l.all[q.j], q, f, t, up, first[i], last[i]);
            }
            for (int i = 0; i < (int)l.all.size(); ++i) {   // Each side is one face. Its two borders can have more than one joint.
                std::vector<int> in, out; double stop = -1; int in0 = -1, out0 = -1, in1 = -1, out1 = -1;
                for (auto& s : l.steps) for (size_t m = 0; m < s.on.size(); ++m) if (s.on[m] == i && s.to >= d0) {
                    if (s.from > d1) continue; if (in.empty() || in.back() != s.in[m]) in.push_back(s.in[m]); if (out.empty() || out.back() != s.out[m]) out.push_back(s.out[m]); stop = s.to;
                }
                if (stop < 0) continue; in0 = in.front(); out0 = out.front(); in1 = in.back(); out1 = out.back(); const Side& s = l.all[i]; std::vector<TopoDS_Edge> e;
                if (!first.count(in0) || !first.count(out0)) continue;
                TopoDS_Edge foot; if (!first[in0].IsSame(first[out0])) { auto key = std::pair{(int)n, s.id}; foot = shared && base.count(key) ? base[key] : flat(s, d0 * k, s.radius(d0), first[in0], first[out0]); if (shared) base[key] = foot; e.push_back(foot); low.back().push_back(foot); }
                for (int q : out) if (rise.count(q)) e.push_back(rise[q]);
                const bool point = last[in1].IsSame(last[out1]); if (!point) { TopoDS_Edge g = flat(s, d1 * k, s.radius(d1), last[in1], last[out1]); high.back().push_back(g); e.push_back(TopoDS::Edge(g.Reversed())); }
               
                for (auto q = in.rbegin(); q != in.rend(); ++q) if (rise.count(*q)) e.push_back(TopoDS::Edge(rise[*q].Reversed()));
                if (e.size() < 3) { if (e.size() < 2 || !foot.IsNull()) continue; }
                double dm = d1; for (int q : {in0, out0}) if (l.joints[q].v1 >= 0) dm = std::min(dm, l.joints[q].to);
                dm = (d0 + dm) / 2; const V2 p0 = pointOf(l.joints[out0], dm), t = s.tangent(p0); const gp_Vec turn = vec(t).Crossed(vec({0, 0}, up)), away = vec(left(t)) * (inside ? 1 : -1);
                if (!s.arc) {   // The plane goes through the line of the side and leans to the material.
                    const gp_Vec lean = vec({-t.y, t.x}, k), z = vec(t).Crossed(lean); face(new Geom_Plane(at(p0, dm * k), gp_Dir(z)), {e}, z, turn, away); continue;
                }
                const V2 a = pointOf(l.joints[in0], dm); const double w = std::fmod(s.s * turnOf(sub(a, s.c), sub(p0, s.c)) + 2 * kPi, 2 * kPi), mid = std::atan2(a.y - s.c.y, a.x - s.c.x) + s.s * w / 2;
                Handle(Geom_ConicalSurface) c = cone(s, k, vec({-std::cos(mid), -std::sin(mid)}));   // The seam is opposite to the arc.
                const bool tip = point && s.radius(stop) < 1e-6, start = s.radius(d0) < 1e-9;
                face(c, {e}, normalAt(c, at(p0, dm * k), k), turn, away, [&](TopoDS_Face&, TopoDS_Wire& wire) {
                    // The point of a cone needs an edge without length. x and y: the joints at its two ends, at: the point.
                    auto close = [&](const TopoDS_Vertex& at, int x, int y, bool end) {
                        TopoDS_Edge z; b.MakeEdge(z); b.Add(z, at.Oriented(TopAbs_FORWARD)); b.Add(z, at.Oriented(TopAbs_REVERSED));
                        auto angle = [&](int q) { double f, l; auto g = BRep_Tool::CurveOnSurface(rise[q], c, TopLoc_Location(), f, l); return g->Value(end ? l : f).X(); };
                        const double u0 = angle(x), u1 = angle(y), v = -c->RefRadius() / std::sin(c->SemiAngle());
                        b.UpdateEdge(z, new Geom2d_Line(gp_Pnt2d(u0, v), gp_Dir2d(u1 > u0 ? 1 : -1, 0)), c, TopLoc_Location(), 1e-7); b.Range(z, 0, std::fabs(u1 - u0)); b.Degenerated(z, true); b.Add(wire, z);
                    };
                    if (tip) close(last[in1], out1, in1, true); if (start) close(first[in0], in0, out0, false);
                });
            }
        }
    }
    void face0(const Handle(Geom_Surface)& s, const std::vector<TopoDS_Edge>& e, const gp_Vec& normal, const gp_Vec& turn, const gp_Vec& out) {
        TopoDS_Face f; b.MakeFace(f, s, 1e-7); TopoDS_Wire w; b.MakeWire(w); for (auto& q : e) b.Add(w, q); w.Closed(true); b.Add(f, normal.Dot(turn) > 0 ? w : TopoDS::Wire(w.Reversed())); b.Add(shell, f.Oriented(normal.Dot(out) > 0 ? TopAbs_FORWARD : TopAbs_REVERSED));
    }
    Handle(Geom_ConicalSurface) cone(const Side& s, double k, const gp_Vec& x) { const int up = k > 0 ? 1 : -1; return new Geom_ConicalSurface(gp_Ax3(at(s.c, 0), gp_Dir(vec({0, 0}, up)), gp_Dir(x)), -s.s * std::atan(up / k), s.r); }
    gp_Vec normalAt(const Handle(Geom_ConicalSurface)& c, const gp_Pnt& p, double) { double u, v; ElSLib::Parameters(c->Cone(), p, u, v); gp_Pnt q; gp_Vec x, y; c->D1(u, v, q, x, y); return x.Crossed(y); }
    void cap(const std::vector<Loop>&, const std::vector<std::vector<TopoDS_Edge>>& e, double h, bool top) { const gp_Vec z = vec({0, 0}, 1), out = top ? z : z.Reversed(); face(new Geom_Plane(at({0, 0}, h), ax.Direction()), e, z, inside ? z.Reversed() : z, out); }
};
}

TopoDS_Shape taper(const TopoDS_Shape& f, const gp_Ax3& ax, double from, double to, double degrees) {
    if (std::fabs(degrees) < 1e-9) return extrude(f, ax.Direction(), from, to);
    if (std::fabs(degrees) > 80) fail("The angle of the sides must be from -80 to 80 degrees");
    if (from > to) std::swap(from, to); if (to - from < 1e-6) fail("The length must not be zero");
    try {
        const double t = std::tan(degrees * kPi / 180); const bool both = from < -1e-9 && to > 1e-9; std::vector<std::vector<Loop>> parts, down; std::vector<Loop> all;
        std::vector<size_t> count;
        for (TopExp_Explorer e(f, TopAbs_FACE); e.More(); e.Next()) {
            const TopoDS_Face q = TopoDS::Face(e.Current().Oriented(TopAbs_FORWARD)); const TopoDS_Wire o = BRepTools::OuterWire(q); all.push_back(loopOf(o, q, ax, true)); count.push_back(1);
            for (TopExp_Explorer w(q, TopAbs_WIRE); w.More(); w.Next()) if (!w.Current().IsSame(o)) all.push_back(loopOf(TopoDS::Wire(w.Current()), q, ax, false)), ++count.back();
        }
        // The distance is positive when the material becomes smaller. For a negative angle, use the opposite direction of each outline.
        if (t < 0) for (auto& l : all) { std::reverse(l.all.begin(), l.all.end()); for (auto& s : l.all) { std::swap(s.a, s.b); s.s = -s.s; if (!s.arc) s.t = {-s.t.x, -s.t.y}, s.k = -s.k; } }
        const double k = 1 / std::fabs(t); auto moved = all;
        auto test = [&](std::vector<Loop>& l, double h) {
            const double D = h / k; double r = reach(l, D); if (r >= D * (1 - 1e-12)) return;
            for (int i = 0; i < 8; ++i) { const double w = r * (1 - 1e-6), next = reach(l, w); if (next >= w * (1 - 1e-12)) break; r = next; }   // Inner corners can be different with a smaller length. Thus examine the result.
            const double most = std::floor(r * k * 100 - 1e-6) / 100; if (most <= 0) fail("The sides touch each other. Use a different angle");
            char s[160]; snprintf(s, sizeof s, "The inclined sides touch each other. With this angle, the length can be at most %g mm", most); fail(s);
        };
        TopoDS_Shape out; BRep_Builder b; TopoDS_Compound c; b.MakeCompound(c); int n = 0; const double hi = both ? to : std::max(std::fabs(from), std::fabs(to)), lo = both ? 0 : std::min(std::fabs(from), std::fabs(to)); const int up = both || to > 1e-9 ? 1 : -1;
        test(all, hi); if (both) test(moved, -from);
        size_t at = 0;
        for (size_t m : count) {
            Maker w{ax, std::fabs(t)}; b.MakeShell(w.shell); std::vector<Loop> one(all.begin() + at, all.begin() + at + m), two(moved.begin() + at, moved.begin() + at + m); at += m; std::vector<std::vector<TopoDS_Edge>> low, high;
            w.inside = t < 0; w.sides(one, lo / k, hi / k, up * k, both, low, high); w.cap(one, high, up * hi, up > 0);
            if (both) { w.sides(two, 0, -from / k, -k, true, low, high); w.cap(two, high, from, false); } else w.cap(one, low, up * lo, up < 0);
            w.shell.Closed(true); BRepLib::SameParameter(w.shell, 1e-7, true); TopoDS_Solid s; b.MakeSolid(s); b.Add(s, w.shell);
            if (!BRepCheck_Analyzer(s).IsValid()) fail("The sides of this profile cannot be inclined with this angle. Use a different angle or a smaller length");
            b.Add(c, s); out = s; ++n;
        }
        return n == 1 ? out : TopoDS_Shape(c);
    } catch (const Standard_Failure&) { fail("The sides of this profile cannot be inclined with this angle. Use a different angle or a smaller length"); }
}
}
