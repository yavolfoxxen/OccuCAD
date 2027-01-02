// SPDX-License-Identifier: LGPL-2.1-or-later
#include "sketch.h"
#include "edge_dims.h"
#include "solve_memory.h"
#include "expr.h"
#include "along.h"
#include "spline.h"
#include "GCS.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numeric>
#include <deque>
#include <functional>
#include <memory>
#include <set>
namespace vrcad {
namespace {
constexpr double kPi = 3.14159265358979323846;
double dist(V2 a, V2 b) { return std::hypot(a.x - b.x, a.y - b.y); }
double norm2pi(double a) { a = std::fmod(a, 2 * kPi); return a < 0 ? a + 2 * kPi : a; }
constexpr double kNear = 1e-7;   // The solver gives positions with a small error.
bool onArc(const Geometry& g, V2 p) {
    if (g.type != Geo::Arc) return true;
    double sweep = norm2pi(g.v[4] - g.v[3]); if (sweep < 1e-12) sweep = 2 * kPi;
    const double a = norm2pi(std::atan2(p.y - g.v[1], p.x - g.v[0]) - g.v[3]); return a <= sweep + kNear || a >= 2 * kPi - kNear;   // A point immediately before the start
}
bool circle3(V2 a, V2 b, V2 c, V2& o, double& r) {
    double d = 2 * (a.x * (b.y - c.y) + b.x * (c.y - a.y) + c.x * (a.y - b.y));
    double scale = std::max({dist(a, b), dist(b, c), dist(a, c)});
    if (std::fabs(d) < 1e-6 * scale * scale || scale == 0) return false;
    double A = a.x * a.x + a.y * a.y, B = b.x * b.x + b.y * b.y, C = c.x * c.x + c.y * c.y;
    o = {(A * (b.y - c.y) + B * (c.y - a.y) + C * (a.y - b.y)) / d, (A * (c.x - b.x) + B * (a.x - c.x) + C * (b.x - a.x)) / d};
    r = dist(o, a);
    return true;
}
}
namespace {
bool hasDir(V2 t) { return t.x != 0 || t.y != 0; }
V2 turn(V2 v, V2 from, V2 to) {   // Turns v by the angle between two directions.
    double k = std::hypot(from.x, from.y) * std::hypot(to.x, to.y); if (k < 1e-18) return v;
    double c = (from.x * to.x + from.y * to.y) / k, s = (from.x * to.y - from.y * to.x) / k;
    return {c * v.x - s * v.y, s * v.x + c * v.y};
}
V2 chord(const Geometry& g, int e) { size_t i = e ? g.pts.size() - 1 : 1; return {g.pts[i].x - g.pts[i - 1].x, g.pts[i].y - g.pts[i - 1].y}; }
// Puts new points in a spline. An end direction turns with the curve.
void movePoints(Geometry& g, const std::vector<V2>& pts) {
    const V2 a = chord(g, 0), b = chord(g, 1); g.pts = pts;
    g.tan[0] = turn(g.tan[0], a, chord(g, 0)); g.tan[1] = turn(g.tan[1], b, chord(g, 1));
}
int splineEnd(const Geometry& g, int pos) {   // 0 start, 1 end, -1 no end
    if (g.type != Geo::Spline) return -1;
    return pos == Start || pos == Knot ? 0 : pos == End || pos == Knot + (int)g.pts.size() - 1 ? 1 : -1;
}
// The spline with the values of the solver. They start at v[2]. out: the place of the point that gives the direction at each end, or 0.
static Geometry splineFrom(const Geometry& from, const int out[2], const double* v) {
    Geometry g = from; std::vector<V2> q; for (size_t i = 0; i < g.pts.size(); ++i) q.push_back({v[2 + 2 * i], v[3 + 2 * i]});
    movePoints(g, q);
    for (int e : {0, 1}) if (out[e]) {
        V2 p = e ? q.back() : q[0], d{v[out[e]] - p.x, v[out[e] + 1] - p.y};
        double k = (e ? -1 : 1) * std::hypot(from.tan[e].x, from.tan[e].y) / std::max(1e-12, std::hypot(d.x, d.y)); g.tan[e] = {d.x * k, d.y * k};
    }
    return g;
}
// The solver can move the point, the points of the spline and its end directions.
class PointOnSpline : public GCS::Constraint {
public:
    // out: the point that gives the direction at each end, or null.
    PointOnSpline(GCS::Point p, const std::vector<GCS::Point>& k, const Geometry& g, GCS::Point* const out[2]) : g_(g) {
        pvec = {p.x, p.y}; for (auto& q : k) { pvec.push_back(q.x); pvec.push_back(q.y); }
        for (int e : {0, 1}) if (out[e]) { out_[e] = (int)pvec.size(); pvec.push_back(out[e]->x); pvec.push_back(out[e]->y); }
        origpvec = pvec; rescale();
    }
    void errorgrad(double* err, double* grad, double* param) override {
        std::vector<double> v; for (double* p : pvec) v.push_back(*p);
        if (v != last_) {   // The normal at the nearest point. The solver asks for many derivatives with the same values.
            last_ = v; SplineCurve c(make(v)); ok_ = c.ok();
            if (ok_) { if (!known_) { start_ = c.nearest({v[0], v[1]}, true); known_ = true; } u_ = c.nearestFrom({v[0], v[1]}, start_); V2 d = c.d1(u_); double k = std::hypot(d.x, d.y); ok_ = k > 1e-12; n_ = {-d.y / k, d.x / k}; }
        }
        if (!ok_) { if (err) *err = 1; if (grad) *grad = 0; return; }
        if (err) *err = value(v);
        if (!grad) return;
        *grad = 0;
        double h = 1e-5 * std::max(1.0, std::hypot(v[4] - v[2], v[5] - v[3]));
        for (size_t i = 0; i < pvec.size(); ++i) if (pvec[i] == param) {
            if (i < 2) { *grad += i ? n_.y : n_.x; continue; }
            auto a = v, b = v; a[i] -= h; b[i] += h; *grad += (value(b) - value(a)) / (2 * h);
        }
    }
private:
    Geometry g_; int out_[2] = {0, 0};
    std::vector<double> last_; double u_ = 0; V2 n_;
    // Each search starts at the same parameter. Thus the error depends only on the positions. If a search started at the last result,
    // the solver could get two errors for one position. Then GCS::lineSearch made its step smaller without an end, and the app stopped.
    double start_ = 0;
    bool ok_ = false, known_ = false;
    Geometry make(const std::vector<double>& v) const { return splineFrom(g_, out_, v.data()); }
    // u_ stays the same here. The curve does not move along the normal when u changes a little, so the derivative is correct.
    double value(const std::vector<double>& v) const { SplineCurve c(make(v)); if (!c.ok()) return 0; V2 q = c.at(u_); return (v[0] - q.x) * n_.x + (v[1] - q.y) * n_.y; }
};
// An equation for the solver that calculates its derivatives with small steps.
class Equation : public GCS::Constraint {
public:
    using F = std::function<double(const double*)>;
    using G = std::function<void(const double*, double*)>;   // The exact derivatives. Without them, small errors can hide that a constraint is redundant.
    Equation(const std::vector<GCS::Point>& p, F f, G g = {}) : f_(std::move(f)), g_(std::move(g)) { for (auto& q : p) { pvec.push_back(q.x); pvec.push_back(q.y); } origpvec = pvec; rescale(); }
    void errorgrad(double* err, double* grad, double* param) override {
        std::vector<double> v; for (double* p : pvec) v.push_back(*p);
        if (err) *err = f_(v.data());
        if (!grad) return;
        *grad = 0;
        if (g_) { std::vector<double> d(v.size(), 0.0); g_(v.data(), d.data()); for (size_t i = 0; i < v.size(); ++i) if (pvec[i] == param) *grad += d[i]; return; }
        for (size_t i = 0; i < v.size(); ++i) if (pvec[i] == param) {
            const double x = v[i], h = 1e-5 * std::max(1.0, std::fabs(x)); v[i] = x + h; double b = f_(v.data()); v[i] = x - h; *grad += (b - f_(v.data())) / (2 * h); v[i] = x;
        }
    }
private:
    F f_; G g_;
};
// All points at equal lengths along one ellipse or spline. They share the calculation, because each one needs the length of the full curve.
struct AlongShared {
    using At = std::function<std::vector<V2>(const double* v, const std::vector<double>& parts)>;   // The values of the curve start at v[2].
    At at; std::vector<double> parts, last; std::vector<V2> now; std::map<size_t, std::vector<V2>> change;   // change: for each value of the curve, the derivative of all points
    void update(const std::vector<double>& v) { if (!last.empty() && std::equal(v.begin() + 2, v.end(), last.begin() + 2, last.end())) return; last = v; now = at(v.data(), parts); now.resize(parts.size()); change.clear(); }
    const std::vector<V2>& derivative(size_t i) {
        auto [it, first] = change.try_emplace(i); if (!first) return it->second;
        auto v = last; const double h = 1e-5 * std::max(1.0, std::fabs(v[i])); v[i] += h; auto b = at(v.data(), parts); v[i] -= 2 * h; const auto a = at(v.data(), parts);
        b.resize(parts.size()); for (size_t k = 0; k < std::min(a.size(), b.size()); ++k) b[k] = {(b[k].x - a[k].x) / (2 * h), (b[k].y - a[k].y) / (2 * h)};
        return it->second = b;
    }
};
class AlongCurve : public GCS::Constraint {
public:
    AlongCurve(std::shared_ptr<AlongShared> s, size_t n, bool y, GCS::Point p, const std::vector<GCS::Point>& k) : s_(std::move(s)), n_(n), y_(y) { pvec = {p.x, p.y}; for (auto& q : k) { pvec.push_back(q.x); pvec.push_back(q.y); } origpvec = pvec; rescale(); }
    void errorgrad(double* err, double* grad, double* param) override {
        std::vector<double> v; for (double* p : pvec) v.push_back(*p);
        s_->update(v); auto part = [&](V2 q) { return y_ ? q.y : q.x; };
        if (err) *err = v[y_] - part(s_->now[n_]);
        if (!grad) return;
        *grad = pvec[y_] == param ? 1 : 0; for (size_t i = 2; i < pvec.size(); ++i) if (pvec[i] == param) *grad -= part(s_->derivative(i)[n_]);
    }
private:
    std::shared_ptr<AlongShared> s_; size_t n_; bool y_;
};
// The shape of an ellipse from three points: the center and one end of each axis.
struct Oval {
    V2 c, a, b;
    explicit Oval(const double* v) : c{v[0], v[1]}, a{v[2] - v[0], v[3] - v[1]}, b{v[4] - v[0], v[5] - v[1]} {}
    double from = 0, span = 2 * kPi;   // The part of the ellipse
    explicit Oval(const Geometry& g) : c(g.at(Center)), a{g.v[2] - c.x, g.v[3] - c.y} {
        V2 e = g.at(End); b = {e.x - c.x, e.y - c.y};
        if (g.part()) { from = angle(g.pts[0]); span = norm2pi(angle(g.pts[1]) - from); if (span < 1e-9) span = 2 * kPi; }
    }
    double angle(V2 p) const { V2 q = local(p); return std::atan2(q.y, q.x); }
    bool full() const { return span > 2 * kPi - 1e-9; }
    bool on(double t) const { const double k = norm2pi(t - from); return full() || k <= span + 1e-7 || k >= 2 * kPi - 1e-7; }
    V2 at(double t) const { double k = std::cos(t), s = std::sin(t); return {c.x + k * a.x + s * b.x, c.y + k * a.y + s * b.y}; }
    V2 d1(double t) const { double k = std::cos(t), s = std::sin(t); return {k * b.x - s * a.x, k * b.y - s * a.y}; }
    V2 local(V2 p) const {   // In this system the ellipse is a circle with radius 1.
        double x = p.x - c.x, y = p.y - c.y; return {(x * a.x + y * a.y) / std::max(1e-18, a.x * a.x + a.y * a.y), (x * b.x + y * b.y) / std::max(1e-18, b.x * b.x + b.y * b.y)};
    }
    V2 normal(V2 p) const {  // Not a unit vector. It goes out.
        V2 q = local(p); double A = std::max(1e-18, a.x * a.x + a.y * a.y), B = std::max(1e-18, b.x * b.x + b.y * b.y), r = std::max(1e-12, std::hypot(q.x, q.y));
        return {(q.x * a.x / A + q.y * b.x / B) / r, (q.x * a.y / A + q.y * b.y / B) / r};
    }
    double gap(V2 p) const { V2 q = local(p), n = normal(p); return (std::hypot(q.x, q.y) - 1) / std::max(1e-12, std::hypot(n.x, n.y)); }   // Near the ellipse, this is the distance.
    double nearest(V2 p) const {
        auto f = [&](double t) { V2 q = at(t), d = d1(t); return (q.x - p.x) * d.x + (q.y - p.y) * d.y; };
        double best = from, low = 1e300; if (!full()) { low = dist(at(from + span), p); best = from + span; }
        for (int i = 0; i < 48; ++i) {
            double s = from + span * i / 48, e = from + span * (i + 1) / 48, d = dist(at(s), p); if (d < low) { low = d; best = s; }
            if (f(s) > 0 || f(e) < 0) continue;
            for (int k = 0; k < 50; ++k) { double m = (s + e) / 2; (f(m) > 0 ? e : s) = m; }
            if (d = dist(at(s), p); d <= low) { low = d; best = s; }
        }
        return best;
    }
};
}
V2 Geometry::at(int pos) const {
    switch (type) {
        case Geo::Ellipse: {
            if (part() && pos >= Knot) return pts[pos > Knot];
            if (pos == Start) return {v[2], v[3]};
            double x = v[2] - v[0], y = v[3] - v[1], n = std::hypot(x, y); if (pos != End || n < 1e-12) return {v[0], v[1]};
            return {v[0] - y / n * v[4], v[1] + x / n * v[4]};
        }
        case Geo::Line: return pos == End ? V2{v[2], v[3]} : pos == Center ? V2{(v[0] + v[2]) / 2, (v[1] + v[3]) / 2} : V2{v[0], v[1]};
        case Geo::Arc:
            if (pos == Start) return {v[0] + v[2] * std::cos(v[3]), v[1] + v[2] * std::sin(v[3])};
            if (pos == End) return {v[0] + v[2] * std::cos(v[4]), v[1] + v[2] * std::sin(v[4])};
            return {v[0], v[1]};
        case Geo::Spline: {
            if (pts.empty()) return {};
            int i = pos >= Knot ? pos - Knot : pos == End ? (int)pts.size() - 1 : 0;
            return pts[std::min<size_t>(i, pts.size() - 1)];
        }
        default: return {v[0], v[1]};
    }
}
std::vector<V2> Geometry::polyline(int n) const {
    if (type == Geo::Point) return {at(Start)};
    if (type == Geo::Line) return {at(Start), at(End)};
    if (part()) { Oval o(*this); std::vector<V2> r{pts[0]}; const int k = std::max(2, (int)std::ceil(n * o.span / (2 * kPi))); for (int i = 1; i < k; ++i) r.push_back(o.at(o.from + o.span * i / k)); r.push_back(pts[1]); return r; }
    if (type == Geo::Ellipse) { Oval o(*this); std::vector<V2> r; for (int i = 0; i <= n; ++i) r.push_back(i == n ? at(Start) : o.at(2 * kPi * i / n)); return r; }
    if (type == Geo::Spline) {
        SplineCurve c(*this);
        if (!c.ok() || (pts.size() == 2 && !hasDir(tan[0]) && !hasDir(tan[1]))) return pts;
        std::vector<V2> r; for (double u : c.steps(10)) r.push_back(c.at(u));
        return r;
    }
    double a0 = type == Geo::Arc ? v[3] : 0, sw = 2 * kPi;
    if (type == Geo::Arc) { sw = norm2pi(v[4] - v[3]); if (sw < 1e-12) sw = 2 * kPi; }
    int k = std::max(2, (int)std::ceil(n * sw / (2 * kPi)));
    std::vector<V2> r;
    for (int i = 0; i <= k; ++i) { double a = a0 + sw * i / k; r.push_back({v[0] + v[2] * std::cos(a), v[1] + v[2] * std::sin(a)}); }
    return r;
}
static int put(Sketch& s, Geo t, std::initializer_list<double> v) {
    Geometry g; g.id = s.nextId++; g.type = t; std::copy(v.begin(), v.end(), g.v); s.geos.push_back(g); return g.id;
}
int Sketch::addPoint(V2 p) { return put(*this, Geo::Point, {p.x, p.y}); }
int Sketch::addLine(V2 a, V2 b) { return dist(a, b) < 1e-7 ? 0 : put(*this, Geo::Line, {a.x, a.y, b.x, b.y}); }
int Sketch::addCircle(V2 c, double r) { return r < 1e-7 ? 0 : put(*this, Geo::Circle, {c.x, c.y, r}); }
int Sketch::addArc(V2 c, double r, double a0, double a1) {
    if (r < 1e-7) return 0;
    a0 = norm2pi(a0); a1 = a0 + norm2pi(a1 - a0);
    return a1 - a0 < 1e-9 ? 0 : put(*this, Geo::Arc, {c.x, c.y, r, a0, a1});
}
int Sketch::addArc3(V2 a, V2 m, V2 b) {
    V2 o; double r;
    if (!circle3(a, m, b, o, r)) return 0;
    double aa = std::atan2(a.y - o.y, a.x - o.x), am = std::atan2(m.y - o.y, m.x - o.x), ab = std::atan2(b.y - o.y, b.x - o.x);
    return norm2pi(am - aa) <= norm2pi(ab - aa) ? addArc(o, r, aa, ab) : addArc(o, r, ab, aa);
}
// Arc that continues a line or an arc at one of its end points, with the same direction there.
int Sketch::addTangentArc(Ref from, V2 end) {
    Geometry* g = geo(from.geo);
    if (!g || (from.pos != Start && from.pos != End) || (g->type != Geo::Line && g->type != Geo::Arc)) return 0;
    V2 s = g->at(from.pos), t;
    if (g->type == Geo::Line) { V2 o = g->at(from.pos == Start ? End : Start); t = {s.x - o.x, s.y - o.y}; }
    else {   // An arc goes counterclockwise from its start to its end.
        double a = from.pos == Start ? g->v[3] : g->v[4];
        t = from.pos == End ? V2{-std::sin(a), std::cos(a)} : V2{std::sin(a), -std::cos(a)};
    }
    double tl = std::hypot(t.x, t.y);
    if (tl < 1e-12) return 0;
    t = {t.x / tl, t.y / tl};
    V2 d{end.x - s.x, end.y - s.y};
    double dd = d.x * d.x + d.y * d.y, side = -t.y * d.x + t.x * d.y;
    if (dd < 1e-12 || std::fabs(side) < 1e-6 * std::sqrt(dd)) return 0;   // The end is on the tangent line: the arc would be a line.
    V2 n{-t.y, t.x};
    if (side < 0) { n = {t.y, -t.x}; side = -side; }
    double r = dd / (2 * side);
    V2 c{s.x + n.x * r, s.y + n.y * r};
    double as = std::atan2(s.y - c.y, s.x - c.x), ae = std::atan2(end.y - c.y, end.x - c.x);
    bool fwd = -std::sin(as) * t.x + std::cos(as) * t.y > 0;   // The arc goes from s to end counterclockwise.
    int id = fwd ? addArc(c, r, as, ae) : addArc(c, r, ae, as);   // This call can move the items of geos.
    if (id) addConstraint(Con::Tangent, {from.geo, from.pos}, {id, fwd ? Start : End});
    return id;
}
int Sketch::addCircle3(V2 a, V2 b, V2 c) { V2 o; double r; return circle3(a, b, c, o, r) ? addCircle(o, r) : 0; }
std::vector<int> Sketch::addRect(V2 a, V2 b) {
    if (std::fabs(a.x - b.x) < 1e-7 || std::fabs(a.y - b.y) < 1e-7) return {};
    V2 p[4] = {a, {b.x, a.y}, b, {a.x, b.y}};
    std::vector<int> id;
    for (int i = 0; i < 4; ++i) id.push_back(addLine(p[i], p[(i + 1) % 4]));
    for (int i = 0; i < 4; ++i) addConstraint(Con::Coincident, {id[i], End}, {id[(i + 1) % 4], Start});
    for (int i = 0; i < 4; ++i) addConstraint(i % 2 ? Con::Vertical : Con::Horizontal, {id[i], Edge});
    return id;
}
int Sketch::addConstraint(Con t, Ref a, Ref b, Ref c, const std::string& e) {
    Constraint k; k.id = nextId++; k.type = t; k.a = a; k.b = b; k.c = c; k.expr = e; cons.push_back(k); return k.id;
}
const Geometry* Sketch::geo(int id) const { for (auto& g : geos) if (g.id == id) return &g; return nullptr; }
Geometry* Sketch::geo(int id) { for (auto& g : geos) if (g.id == id) return &g; return nullptr; }
bool Sketch::removeGeo(int id) {
    auto it = std::find_if(geos.begin(), geos.end(), [&](auto& g) { return g.id == id; });
    if (it == geos.end()) return false;
    geos.erase(it);
    cons.erase(std::remove_if(cons.begin(), cons.end(), [&](auto& c) { return c.a.geo == id || c.b.geo == id || c.c.geo == id; }), cons.end());
    return true;
}
bool Sketch::removeConstraint(int id) {
    auto it = std::find_if(cons.begin(), cons.end(), [&](auto& c) { return c.id == id; });
    if (it == cons.end()) return false;
    cons.erase(it); return true;
}

// The points that constraints connect. A point of a spline can have two numbers.
struct Joined {
    std::map<std::pair<int, int>, std::pair<int, int>> up;
    std::set<int> held;   // Tangent constraints between points that other constraints connect already
    static std::pair<int, int> key(const Sketch& s, Ref r) {
        const Geometry* g = s.geo(r.geo); const int e = g ? splineEnd(*g, r.pos) : -1;
        return {r.geo, e < 0 ? r.pos : e ? End : Start};
    }
    std::pair<int, int> root(std::pair<int, int> a) const { for (auto i = up.find(a); i != up.end(); i = up.find(a)) a = i->second; return a; }
    explicit Joined(const Sketch& s) {
        for (Con t : {Con::Coincident, Con::Tangent}) for (auto& k : s.cons) if (k.type == t && k.a.pos != Edge && k.b.pos != Edge) {
            const auto a = root(key(s, k.a)), b = root(key(s, k.b));
            if (a != b) up[a] = b; else if (t == Con::Tangent) held.insert(k.id);
        }
    }
};
bool Sketch::commonEnd(int a, int b, Ref& ra, Ref& rb) const {
    const Joined j(*this);
    for (int p : {Start, End}) for (int q : {Start, End}) if (j.root({a, p}) == j.root({b, q})) { ra = {a, p}; rb = {b, q}; return true; }
    return false;
}

// The time of the solver increases with the third power of the number of values.
// Thus divide the sketch into parts that have no common constraint, and solve small groups of these parts.
// The value that a dimension has in the geometry now. Gives false if the geometry cannot tell the value.
static bool round(const Geometry& g) { return g.type == Geo::Circle || g.type == Geo::Arc; }
static bool measured(const Sketch& s, const Constraint& k, double& out) {
    auto line = [&](Ref r, V2& a, V2& b) {
        if (r.pos != Edge) return false;
        if (r.geo == kAxisX || r.geo == kAxisY) { a = {0, 0}; b = r.geo == kAxisX ? V2{1, 0} : V2{0, 1}; return true; }
        const Geometry* g = s.geo(r.geo); if (!g || g->type != Geo::Line) return false;
        a = g->at(Start); b = g->at(End); return true;
    };
    auto point = [&](Ref r, V2& p) {
        if (r.geo == kAxisX || r.geo == kAxisY) { if (r.pos != Start && r.pos != End) return false; p = r.pos == Start ? V2{0, 0} : r.geo == kAxisX ? V2{1, 0} : V2{0, 1}; return true; }
        const Geometry* g = s.geo(r.geo); if (!g || (r.pos == Edge && g->type != Geo::Point)) return false;
        if (g->type == Geo::Circle && r.pos != Center) return false;
        p = g->at(r.pos); return true;
    };
    V2 a, b, c, d, p, q; const bool la = line(k.a, a, b), lb = line(k.b, c, d), pa = point(k.a, p), pb = point(k.b, q);
    switch (k.type) {
        case Con::Distance:
            if (const Geometry *g = s.geo(k.a.geo), *h = s.geo(k.b.geo); g && h && k.a.pos == Edge && k.b.pos == Edge && round(*g) && round(*h)) out = std::fabs(g->v[2] - h->v[2]);
            else if (la && !k.b.geo) out = dist(a, b);
            else if (pa && pb) out = dist(p, q);
            else if (pa && lb) out = std::fabs((d.x - c.x) * (p.y - c.y) - (d.y - c.y) * (p.x - c.x)) / std::max(1e-12, dist(c, d));
            else return false;
            return true;
        case Con::DistanceX: case Con::DistanceY:
            if (la && !k.b.geo) { p = a; q = b; } else if (!pa || !pb) return false;
            out = k.type == Con::DistanceX ? q.x - p.x : q.y - p.y; return true;
        case Con::Radius: case Con::Diameter: {
            const Geometry* g = s.geo(k.a.geo); if (!g || (g->type != Geo::Circle && g->type != Geo::Arc)) return false;
            out = g->v[2] * (k.type == Con::Diameter ? 2 : 1); return true;
        }
        case Con::Angle: {
            if (!la) return false;
            double u = std::atan2(b.y - a.y, b.x - a.x);
            if (lb) u = std::atan2(d.y - c.y, d.x - c.x) - u; else if (k.b.geo) return false;
            out = u * 180 / kPi; return true;
        }
        case Con::Gap: case Con::Far: {
            const Geometry *g = k.a.pos == Edge ? s.geo(k.a.geo) : nullptr, *h = k.b.pos == Edge ? s.geo(k.b.geo) : nullptr; const bool ra = g && round(*g), rb = h && round(*h);
            if (!(pa || ra) || !(rb || (ra && lb)) || (pa && !rb)) return false;
            if (ra) p = g->at(Center); if (rb) q = h->at(Center); const double v[6] = {p.x, p.y, c.x, c.y, d.x, d.y}, D = lb ? std::fabs(beside(v)) : dist(p, q), x = ra ? g->v[2] : 0, y = rb ? h->v[2] : 0;
            out = edgeValue(edgeForm(k.type, lb, D, x, y), D, x, y); return true;
        }
        case Con::Across: { if (!pa || !lb) return false; const double v[6] = {p.x, p.y, c.x, c.y, d.x, d.y}; out = 2 * std::fabs(beside(v)); return true; }
        case Con::ArcLength: case Con::ArcAngle: { const Geometry* g = s.geo(k.a.geo); if (!g || g->type != Geo::Arc) return false; out = arcSpan(g->v[3], g->v[4]) * (k.type == Con::ArcLength ? g->v[2] : 180 / kPi); return true; }
        default: return false;
    }
}
// The angle that the user sees: between the two lines at their intersection. "x" is the angle between their directions.
static double shownAngle(const Sketch& s, const Constraint& k, double x) {
    x = std::fabs(std::remainder(x, 360)); if (!k.b.geo) return x;
    V2 p[2], d[2], m[2]; int n = 0;
    for (Ref r : {k.a, k.b}) {
        const Geometry* g = s.geo(r.geo); V2 a{0, 0}, b = r.geo == kAxisY ? V2{0, 1} : V2{1, 0}; if (g) { a = g->at(Start); b = g->at(End); }
        p[n] = a; d[n] = {b.x - a.x, b.y - a.y}; m[n++] = {(a.x + b.x) / 2, (a.y + b.y) / 2};
    }
    const double c = d[0].x * d[1].y - d[0].y * d[1].x; if (std::fabs(c) < 1e-9 * std::hypot(d[0].x, d[0].y) * std::hypot(d[1].x, d[1].y)) return x;
    const double t = ((p[1].x - p[0].x) * d[1].y - (p[1].y - p[0].y) * d[1].x) / c; const V2 q{p[0].x + d[0].x * t, p[0].y + d[0].y * t};
    auto front = [&](int i) { return (m[i].x - q.x) * d[i].x + (m[i].y - q.y) * d[i].y >= 0; };
    return front(0) == front(1) ? x : 180 - x;
}
void Sketch::measureReferences() {
    for (auto& k : cons) if (double x; k.reference && measured(*this, k, x)) k.value = k.type == Con::Angle ? shownAngle(*this, k, x) : std::fabs(x);
}
std::string Sketch::control(Constraint& k) const {
    double x = 0; if (!measured(*this, k, x)) return "";
    if (k.type == Con::Angle) x = std::remainder(x, 360);
    if (x < 0 && k.b.geo && k.type != Con::Gap) { std::swap(k.a, k.b); x = -x; }   // Angles and horizontal distances have a direction.
    char b[48]; const double shown = k.type == Con::Angle ? shownAngle(*this, k, x) : x;
    std::snprintf(b, sizeof b, std::fabs(shown - std::fabs(x)) > 1e-6 ? "180 - (%.12g)" : "%.12g", shown); return b;
}
// Gives true if a line points in the opposite direction, or if a corner of two lines turns to the other side.
static bool turnedOver(const Sketch& before, const Sketch& now) {
    auto dir = [](const Sketch& s, int id, V2& d) {
        const Geometry* g = s.geo(id); if (!g || g->type != Geo::Line) return false;
        d = {g->v[2] - g->v[0], g->v[3] - g->v[1]}; double n = std::hypot(d.x, d.y); if (n < 1e-9) return false;
        d = {d.x / n, d.y / n}; return true;
    };
    for (auto& g : before.geos) { V2 a, b; if (dir(before, g.id, a) && dir(now, g.id, b) && a.x * b.x + a.y * b.y < 0) return true; }
    for (auto& g : before.geos) if (g.type == Geo::Arc) {   // The middle of an arc goes to the other side.
        const Geometry* n = now.geo(g.id); if (n && n->type == Geo::Arc && std::fabs(std::remainder((g.v[3] + g.v[4] - n->v[3] - n->v[4]) / 2, 2 * kPi)) > 1) return true;
    }
    constexpr double kTurn = 0.1;   // A corner that is almost straight can change its side in a correct movement.
    for (auto& k : now.cons) if (k.type == Con::Coincident && k.a.pos != Edge && k.b.pos != Edge && k.a.geo != k.b.geo) {
        V2 a, b, c, d; if (!dir(before, k.a.geo, a) || !dir(before, k.b.geo, b) || !dir(now, k.a.geo, c) || !dir(now, k.b.geo, d)) continue;
        double u = a.x * b.y - a.y * b.x, w = c.x * d.y - c.y * d.x;
        if (std::fabs(u) > kTurn && std::fabs(w) > kTurn && (u > 0) != (w > 0)) return true;
    }
    return false;
}
// The position of a projected edge between two positions
static Geometry between(const Geometry& a, const Geometry& b, double t) {
    Geometry g = b; const bool full = a.cut && a.pts.size() == 2;
    auto mix = [&](double x, double y) { return x + (y - x) * t; };
    for (int i = 0; i < 5; ++i) g.v[i] = b.type == Geo::Arc && i > 2 ? b.v[i] - (1 - t) * std::remainder(b.v[i] - a.v[i], 2 * kPi) : mix(a.v[i], b.v[i]);
    if (full && b.type == Geo::Line) for (int i = 0; i < 2; ++i) { g.v[2 * i] = mix(a.pts[i].x, b.v[2 * i]); g.v[2 * i + 1] = mix(a.pts[i].y, b.v[2 * i + 1]); }
    if (a.pts.size() == b.pts.size()) for (size_t i = 0; i < b.pts.size(); ++i) g.pts[i] = {mix(a.pts[i].x, b.pts[i].x), mix(a.pts[i].y, b.pts[i].y)};
    return g;
}
// The examination of a group (rank, redundant constraints) uses a dense matrix. Its time increases with the third power of
// the number of values. The sparse method is 3 times quicker for 300 values, but FreeCAD found incorrect ranks for some
// sketches. During a drag, the constraints do not change. Thus the result of the sparse method must agree with the last
// result of the dense method. If it does not, the dense method does the work again.
static thread_local int tQuick = 0;
static thread_local struct Pick { int first; std::set<int> good; double least = 1e-7; }* tPick = nullptr;   // See Sketch::addWishes.
static thread_local bool tStep = false;   // One small step of solve(). It does not need the message of a failure.
// The time of a live pull. It is the time of the thread, so that other programs have no effect on the result.
static thread_local double tEnd = 0;
static double threadTime() { timespec t; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
static bool late() { return tEnd > 0 && threadTime() > tEnd; }
struct LiveTime {
    const double before = tEnd;
    explicit LiveTime(bool live) { if (live && !tEnd) tEnd = threadTime() + Sketch::liveSeconds; }
    ~LiveTime() { tEnd = before; }
};
// One step of a drag
SolveResult Sketch::dragOnce(const std::map<std::string, double>& vars, const Pulls& pulls, const SolveResult* last) {
    if (last && last->ok && last->conflicting.empty()) {
        constexpr int kQuick = 60;
        const Sketch start = *this;
        tQuick = kQuick; SolveResult r; try { r = solveOnce(vars, pulls); } catch (...) { tQuick = 0; throw; } tQuick = 0;
        auto sorted = [](std::vector<int> v) { std::sort(v.begin(), v.end()); return v; };
        if (r.conflicting.empty() && sorted(r.redundant) == sorted(last->redundant)) { r.freeGeos = last->freeGeos; return r; }
        if (late()) {   // There is no time for the dense method. solveValues() examined each constraint, thus a position that it found is correct.
            if (r.ok) { r.freeGeos = last->freeGeos; r.redundant = last->redundant; r.dof = last->dof; } else *this = start;
            return r;
        }
        *this = start;
    }
    return solveOnce(vars, pulls);
}
// The solver can find a position that is correct but very far away. Then go to the target in small steps, and stop before such a position.
SolveResult Sketch::dragTo(const std::map<std::string, double>& vars, const Pulls& pulls, const SolveResult* last) {
    if (pulls.empty()) return solveOnce(vars, {});
    const Sketch start = *this; const auto [drag, target, hold] = pulls[0]; const Geometry* g = start.geo(drag.geo);
    SolveResult r = dragOnce(vars, pulls, last); if (!g || (!r.ok && late())) return r;
    const SolveResult whole = r;   // If the full movement has no solution, small steps can have one.
    V2 hand = g->at(drag.pos == Edge ? (int)Start : drag.pos);   // The start of the movement
    if (drag.pos == Edge && (g->type == Geo::Circle || g->type == Geo::Arc)) { V2 c = g->at(Center); double d = std::max(1e-12, dist(c, target)); hand = {c.x + (target.x - c.x) / d * g->v[2], c.y + (target.y - c.y) / d * g->v[2]}; }
    double size = 0; for (auto& q : start.geos) for (int e : {Start, End}) size = std::max(size, dist(q.at(e), hand));
    auto jumps = [&](const Sketch& a, V2 from, V2 to) {
        const double limit = 10 * (dist(from, to) + size) + 1;
        for (size_t i = 0; i < a.geos.size() && i < geos.size(); ++i) for (int e : {Start, End}) if (!(dist(a.geos[i].at(e), geos[i].at(e)) <= limit)) return true;
        return false;
    };
    if (r.ok && !jumps(start, hand, target)) return r;
    for (int n : {8, 64}) {
        if (late() || (!whole.ok && n > 8)) break;
        *this = start; V2 from = hand; bool good = true; SolveResult now;
        for (int i = 1; i <= n && good; ++i) {
            const Sketch before = *this; const V2 to{hand.x + (target.x - hand.x) * i / n, hand.y + (target.y - hand.y) * i / n};
            Pulls part = pulls; for (auto& p : part) if (!p.hold) p.to = {p.to.x + to.x - target.x, p.to.y + to.y - target.y};   // All points move by the same distance.
            now = dragOnce(vars, part, nullptr); good = now.ok && !jumps(before, from, to); if (good) { r = now; from = to; continue; }
            *this = before; if ((n == 64 || late()) && i > 1) return r;   // The hand moves on, and the sketch stays here.
        }
        if (good) return r;
    }
    *this = start; if (!whole.ok) return whole; r = {}; r.ok = false; r.error = "The sketch cannot follow this movement"; return r;
}
SolveResult Sketch::move(const std::map<std::string, double>& vars, const std::vector<Ref>& refs, V2 delta, const SolveResult* last) {
    const LiveTime limit(last); Pulls pulls; std::set<std::pair<int, int>> done;
    auto add = [&](const Geometry& g, int pos) { if (!done.insert({g.id, pos}).second) return; const V2 p = g.at(pos); pulls.push_back({{g.id, pos}, {p.x + delta.x, p.y + delta.y}}); };
    for (auto& r : refs) {
        const Geometry* g = geo(r.geo); if (!g || g->extBody) continue;   // A projected edge follows the solid.
        if (r.pos != Edge) { add(*g, r.pos); continue; }
        switch (g->type) {
            case Geo::Point: add(*g, Start); break;
            case Geo::Line: add(*g, Start); add(*g, End); break;
            case Geo::Circle: add(*g, Center); break;
            case Geo::Arc: case Geo::Ellipse: add(*g, Center); add(*g, Start); add(*g, End); if (g->part()) { add(*g, Knot); add(*g, Knot + 1); } break;
            case Geo::Spline: add(*g, Start); for (size_t i = 1; i + 1 < g->pts.size(); ++i) add(*g, Knot + (int)i); add(*g, End); break;
        }
    }
    if (pulls.empty()) { SolveResult r; r.error = "Select a curve that can move"; return r; }
    return dragTo(vars, pulls, last);
}
SolveResult Sketch::solve(const std::map<std::string, double>& vars, const Ref* drag, V2 target, const SolveResult* last, const std::vector<EdgeMove>* moves) {
    const LiveTime limit(drag && last);
    if (drag) {
        const Geometry* g = geo(drag->geo); if (g && drag->pos == Edge && (g->type == Geo::Circle || g->type == Geo::Arc)) {   // The radius changes. The center stays, if the constraints let the edge go to the target.
            const Sketch start = *this; SolveResult r = dragTo(vars, {{*drag, target}, {{g->id, Center}, g->at(Center), true}}, last);
            if (g = geo(drag->geo); r.ok && std::fabs(dist(g->at(Center), target) - g->v[2]) < 1e-3) return r;
            *this = start;
        }
        if (!g || g->type != Geo::Line || drag->pos != Edge) return dragTo(vars, {{*drag, target}}, last);
        const V2 a = g->at(Start), b = g->at(End); const double x = b.x - a.x, y = b.y - a.y, u = std::clamp(((target.x - a.x) * x + (target.y - a.y) * y) / std::max(1e-12, x * x + y * y), 0.0, 1.0);
        return move(vars, {*drag}, {target.x - a.x - u * x, target.y - a.y - u * y}, last);   // The nearest point of the line goes to the target.
    }
    const Sketch start = *this;
    auto put = [&](double t) { if (moves) for (auto& m : *moves) if (const Geometry* g = start.geo(m.id)) updateExternal(m.id, t < 1 ? between(*g, m.now, t) : m.now, m.sig); };
    if (moves) for (auto& k : cons) {   // An edge can move past the geometry that has a distance from it. Thus keep the sides from before.
        Ref l = k.b, p = k.a; const Geometry *g = geo(k.a.geo), *h = geo(k.b.geo); double x, y;
        if (k.type == Con::Tangent && k.a.pos == Edge && k.b.pos == Edge && g && g->type == Geo::Line) { std::swap(l, p); std::swap(g, h); }
        else if (k.type != Con::Tangent && k.type != Con::Distance && k.type != Con::Gap && k.type != Con::Far && k.type != Con::Across) continue;
        if (!h || h->type != Geo::Line || l.pos != Edge) continue;
        if (g && p.pos == Edge && k.type != Con::Distance && g->type != Geo::Line && g->type != Geo::Point && g->type != Geo::Spline) { x = g->v[0]; y = g->v[1]; }
        else if (g && k.type != Con::Tangent && (p.pos != Edge || g->type == Geo::Point)) { V2 q = g->at(p.pos); x = q.x; y = q.y; }
        else if (p.geo == kAxisX && p.pos == Start && k.type != Con::Tangent) x = y = 0;
        else continue;
        k.side = (h->v[2] - h->v[0]) * (y - h->v[1]) - (h->v[3] - h->v[1]) * (x - h->v[0]) >= 0 ? 1 : -1;
    }
    struct Clear { Sketch& s; ~Clear() { for (auto& k : s.cons) k.side = 0; } } clear{*this};
    put(1);
    SolveResult direct = solveOnce(vars, {});
    if (moves ? direct.ok && !turnedOver(start, *this) : !direct.ok || !turnedOver(start, *this)) return direct;
    // Go from the values in the start geometry to the new values. Each step starts from the result of the step before it.
    struct Dim { int id; double from, to; };
    std::vector<Dim> dims;
    for (auto& k : start.cons) if (!k.expr.empty()) {
        double from, to = 0; for (auto& n : cons) if (n.id == k.id) to = n.value;
        if (!measured(start, k, from)) continue;
        if (k.type == Con::Angle) from = to + std::remainder(from - to, 360.0);   // Use the short way.
        if (std::fabs(from - to) > 1e-9 * std::max(1.0, std::fabs(to))) dims.push_back({k.id, from, to});
    }
    if (dims.empty() && !moves) return direct;
    const Sketch result = *this; for (size_t i = 0; i < cons.size(); ++i) { const int side = cons[i].side; cons[i] = start.cons[i]; cons[i].side = side; }
    geos = start.geos;
    double size = 1, change = 0;
    for (auto& g : start.geos) for (int e : {Start, End}) size = std::max(size, std::hypot(g.at(e).x, g.at(e).y));
    for (auto& d : dims) { double u = std::fabs(d.to - d.from); for (auto& k : start.cons) if (k.id == d.id && k.type == Con::Angle) u *= kPi / 180 * size; change += u; }
    if (moves) for (auto& m : *moves) if (auto* g = start.geo(m.id)) for (int e : {Start, End}) change += dist(g->at(e), m.now.at(e));
    auto moved = [](const Sketch& a, const Sketch& b) { double m = 0; for (size_t i = 0; i < a.geos.size(); ++i) for (int e : {Start, End}) m = std::max(m, dist(a.geos[i].at(e), b.geos[i].at(e))); return m; };
    constexpr double kSmallest = 1.0 / 512;
    const double many = 4.0 * (double)geos.size(); const int most = (int)std::clamp(1e9 / (many * many * many), 12.0, 100.0);   // One step of a large sketch can need 0.5 s.
    double t = 0, step = 0.5; SolveResult r;
    for (int n = 0; n < most && t < 1; ++n) {
        const double next = std::min(1.0, t + step); const Sketch here = *this;
        std::map<int, double> values; for (auto& d : dims) values[d.id] = next >= 1 ? d.to : d.from + (d.to - d.from) * next;
        put(next); { struct Mark { Mark() { tStep = true; } ~Mark() { tStep = false; } } mark; r = solveOnce(vars, {}, &values); }
        // A line can turn over in a correct movement, when its length goes through zero. Then its points move only a small distance.
        const bool smooth = r.ok && (!turnedOver(here, *this) || (step <= kSmallest && moved(here, *this) < 8 * change * step));
        if (smooth) { t = next; step = std::min(0.5, step * 2); continue; }
        *this = here; r.ok = false; if (step <= kSmallest) break;
        step /= 2;
    }
    if (t >= 1 && r.ok) return r;
    *this = result; return direct;   // The small steps did not help.
}
static void turnCurve(const Geometry& a, V2 c, double t, Geometry& n);
static void shiftCurve(const Geometry& a, V2 d, Geometry& n) { turnCurve(a, {0, 0}, 0, n); if (n.type != Geo::Spline) { n.v[0] += d.x; n.v[1] += d.y; } if (n.type == Geo::Line || n.type == Geo::Ellipse) { n.v[2] += d.x; n.v[3] += d.y; } for (V2& p : n.pts) p = {p.x + d.x, p.y + d.y}; }
SolveResult Sketch::solveOnce(const std::map<std::string, double>& vars, const Pulls& pulls, const std::map<int, double>* fixed) {
    // A new distance in a line pattern moves the free end of its guide line. Otherwise the solver also changes the size of the initial curves.
    std::set<int> guides; for (auto& k : cons) if (k.type == Con::Shifted) guides.insert(k.c.geo);
    if (!guides.empty() && pulls.empty()) for (auto& k : cons) if (k.type == Con::Distance && k.a.pos == Edge && !k.b.geo && guides.count(k.a.geo)) {
        double to = 0; std::string e; Geometry* g = geo(k.a.geo); if (!g || k.expr.empty() || !evalExpr(k.expr, vars, to, e)) continue;
        if (fixed) if (auto it = fixed->find(k.id); it != fixed->end()) to = it->second;
        const double x = g->v[2] - g->v[0], y = g->v[3] - g->v[1], l = std::hypot(x, y);
        if (l > 1e-9 && to > 0) { g->v[2] = g->v[0] + x * to / l; g->v[3] = g->v[1] + y * to / l; }
    }
    // The solver does not need a turned copy that has no other constraint. Calculate it from the initial curve after the solver.
    std::map<int, int> uses; for (auto& k : cons) for (int id : {k.a.geo, k.b.geo, k.c.geo}) ++uses[id];
    std::map<int, const Constraint*> turned;
    for (auto& k : cons) if ((k.type == Con::Rotated || k.type == Con::Shifted) && uses[k.b.geo] == 1 && std::none_of(pulls.begin(), pulls.end(), [&](const Pull& p) { return p.r.geo == k.b.geo; })) {
        const Geometry *a = geo(k.a.geo), *b = geo(k.b.geo); if (a && b && a->type == b->type && (k.c.geo == kAxisX || geo(k.c.geo))) turned[k.b.geo] = &k;
    }
    if (!turned.empty()) {
        Sketch few; for (auto& g : geos) if (!turned.count(g.id)) few.geos.push_back(g);
        for (auto& k : cons) if (!turned.count(k.b.geo)) few.cons.push_back(k);
        SolveResult r = few.solveOnce(vars, pulls, fixed);
        const std::set<int> open(r.freeGeos.begin(), r.freeGeos.end());
        for (auto& [id, k] : turned) if (open.count(k->a.geo) || open.count(k->c.geo)) r.freeGeos.push_back(id);
        std::sort(r.freeGeos.begin(), r.freeGeos.end()); if (!r.ok) return r;
        size_t n = 0; for (auto& g : geos) if (!turned.count(g.id)) g = std::move(few.geos[n++]);
        for (auto& [id, k] : turned) if (k->type == Con::Shifted) { const Geometry* c = geo(k->c.geo); shiftCurve(*geo(k->a.geo), {k->value * (c->v[2] - c->v[0]), k->value * (c->v[3] - c->v[1])}, *geo(id)); }
        else { const Geometry* c = geo(k->c.geo); turnCurve(*geo(k->a.geo), c ? c->at(k->c.pos) : V2{0, 0}, k->value * kPi / 180, *geo(id)); }
        n = 0; for (auto& k : cons) if (!turned.count(k.b.geo)) k.value = few.cons[n++].value;
        return r;
    }
    constexpr size_t kGroup = 40;   // Values in one group. Very small groups are also slow, because each group has a fixed cost.
    std::map<int, size_t> at; for (size_t i = 0; i < geos.size(); ++i) at[geos[i].id] = i;
    std::vector<size_t> up(geos.size()); std::iota(up.begin(), up.end(), size_t(0));
    auto root = [&](size_t i) { while (up[i] != i) i = up[i] = up[up[i]]; return i; };
    auto index = [&](const Constraint& k) { for (int id : {k.a.geo, k.b.geo, k.c.geo}) if (auto it = at.find(id); it != at.end()) return it->second; return size_t(0); };
    for (auto& k : cons) for (int id : {k.a.geo, k.b.geo, k.c.geo}) if (auto it = at.find(id); it != at.end()) up[root(it->second)] = root(index(k));
    auto size = [](const Geometry& g) -> size_t { switch (g.type) { case Geo::Point: return 2; case Geo::Line: return 4; case Geo::Circle: return 3; case Geo::Arc: return 9; case Geo::Spline: return 2 * g.pts.size(); case Geo::Ellipse: return 6 + 2 * g.pts.size(); } return 0; };
    std::vector<size_t> values(geos.size()), group(geos.size()); for (size_t i = 0; i < geos.size(); ++i) values[root(i)] += size(geos[i]);
    size_t count = 0, used = kGroup;
    for (size_t i = 0; i < geos.size(); ++i) if (root(i) == i) { if (used + values[i] > kGroup) { ++count; used = 0; } used += values[i]; group[i] = count - 1; }
    if (count < 2) return solveGroup(vars, pulls, fixed);
    std::vector<Sketch> parts(count);
    for (size_t i = 0; i < geos.size(); ++i) parts[group[root(i)]].geos.push_back(geos[i]);
    for (auto& k : cons) parts[group[root(index(k))]].cons.push_back(k);
    SolveResult all; all.ok = true; all.dof = 0;
    for (auto& t : parts) {
        Pulls mine; for (auto& p : pulls) if (t.geo(p.r.geo)) mine.push_back(p);
        const SolveResult r = t.solveGroup(vars, mine, fixed);
        if (!r.ok && all.ok) { all.ok = false; all.error = r.error; }
        all.dof = r.dof < 0 || all.dof < 0 ? -1 : all.dof + r.dof;
        for (auto [to, from] : {std::pair{&all.freeGeos, &r.freeGeos}, {&all.conflicting, &r.conflicting}, {&all.redundant, &r.redundant}}) to->insert(to->end(), from->begin(), from->end());
    }
    for (auto* v : {&all.freeGeos, &all.conflicting, &all.redundant}) std::sort(v->begin(), v->end());
    if (!all.ok) return all;
    std::vector<size_t> g(count), c(count);
    for (size_t i = 0; i < geos.size(); ++i) { size_t n = group[root(i)]; geos[i] = std::move(parts[n].geos[g[n]++]); }
    for (auto& k : cons) { size_t n = group[root(index(k))]; k.value = parts[n].cons[c[n]++].value; }
    return all;
}
// The examination of a group needs a time in proportion to the third power of the number of its values. In a usual sketch, most
// constraints only tell that two values are equal: connected points, horizontal and vertical lines, equal circles. If two such
// values are equal at the start, they become one unknown, and the constraint is not necessary. This does not change the rank.
struct Sketch::Shared {
    std::vector<size_t> up;                  // One item for each value. The item of the first value of a set points to itself.
    std::map<int, size_t> first;             // The first value of each geometry, in the sequence of solveGroup()
    std::set<std::pair<int, int>> done;      // Constraint and direction (0: x or radius, 1: y) that are not necessary now
    bool loop = false;                       // A constraint has no effect. Then the full examination must tell which one.
    size_t root(size_t i) { while (up[i] != i) i = up[i] = up[up[i]]; return i; }
    explicit Shared(const Sketch& s) {
        std::vector<double> v;
        auto two = [&](V2 p) { v.push_back(p.x); v.push_back(p.y); };
        for (auto& g : s.geos) {
            first[g.id] = v.size();
            switch (g.type) {
                case Geo::Point: v.insert(v.end(), g.v, g.v + 2); break;
                case Geo::Line: v.insert(v.end(), g.v, g.v + 4); break;
                case Geo::Circle: v.insert(v.end(), g.v, g.v + 3); break;
                case Geo::Arc: v.insert(v.end(), g.v, g.v + 5); two(g.at(Start)); two(g.at(End)); break;
                case Geo::Ellipse: for (int e : {Center, Start, End}) two(g.at(e)); for (V2 q : g.pts) two(q); break;
                case Geo::Spline: for (V2 q : g.pts) two(q); break;
            }
        }
        up.resize(v.size()); std::iota(up.begin(), up.end(), size_t(0));
        constexpr size_t kNone = size_t(-1);
        auto point = [&](Ref r) -> size_t {   // The x value of a point
            const Geometry* g = r.geo > 0 ? s.geo(r.geo) : nullptr; if (!g) return kNone;
            const size_t a = first[r.geo];
            switch (g->type) {
                case Geo::Point: return a;
                case Geo::Line: return r.pos == Start ? a : r.pos == End ? a + 2 : kNone;
                case Geo::Circle: return r.pos == Center ? a : kNone;
                case Geo::Arc: return r.pos == Center ? a : r.pos == Start ? a + 5 : r.pos == End ? a + 7 : kNone;
                case Geo::Ellipse: return r.pos == Center ? a : r.pos == Start ? a + 2 : r.pos == End ? a + 4 : g->part() && r.pos >= Knot && r.pos <= Knot + 1 ? a + 6 + 2 * size_t(r.pos - Knot) : kNone;
                case Geo::Spline: {
                    if (r.pos == Edge || r.pos == Center) return kNone;
                    const size_t i = r.pos >= Knot ? size_t(r.pos - Knot) : r.pos == End ? g->pts.size() - 1 : 0;
                    return i < g->pts.size() ? a + 2 * i : kNone;
                }
            }
            return kNone;
        };
        auto radius = [&](Ref r) { const Geometry* g = r.geo > 0 && r.pos == Edge ? s.geo(r.geo) : nullptr; return g && (g->type == Geo::Circle || g->type == Geo::Arc) ? first[r.geo] + 2 : kNone; };
        auto join = [&](const Constraint& k, int dir, size_t a, size_t b) {
            if (a == kNone || b == kNone || std::fabs(v[a] - v[b]) > 1e-7) return;
            a = root(a); b = root(b); if (a == b) { loop = true; return; }
            up[std::max(a, b)] = std::min(a, b); done.insert({k.id, dir});
        };
        const Joined joined(s);
        for (auto& k : s.cons) switch (k.type) {
            case Con::Tangent: if (k.a.pos == Edge || k.b.pos == Edge || joined.held.count(k.id)) break; [[fallthrough]];
            case Con::Coincident: if (const size_t a = point(k.a), b = point(k.b); a != kNone && b != kNone) { join(k, 0, a, b); join(k, 1, a + 1, b + 1); } break;
            case Con::Horizontal: case Con::Vertical: {
                const Geometry* g = k.a.pos == Edge ? s.geo(k.a.geo) : nullptr; const bool line = g && g->type == Geo::Line;
                const size_t a = line ? point({k.a.geo, Start}) : point(k.a), b = line ? point({k.a.geo, End}) : point(k.b), y = k.type == Con::Horizontal;
                if (a != kNone && b != kNone) join(k, (int)y, a + y, b + y);
                break;
            }
            case Con::Equal: join(k, 0, radius(k.a), radius(k.b)); break;
            default: break;
        }
    }
};
// Finds the constraints from number "first" that remove a free movement at the present position. The others have priority.
// Each constraint is a row with the change of its error for each value. A good row has a part that no combination of the
// good rows before it gives (method of Gram and Schmidt). This needs approximately the time of one examination by the solver.
static void independent(const std::vector<GCS::Constraint*>& all, const std::vector<double*>& unknown, int first, std::set<int>& good, double least) {
    const Eigen::Index n = (Eigen::Index)unknown.size(); Eigen::MatrixXd base(n, n); Eigen::Index rank = 0;
    std::map<double*, std::vector<Eigen::Index>> at; for (Eigen::Index i = 0; i < n; ++i) at[unknown[(size_t)i]].push_back(i);
    auto add = [&](GCS::Constraint* c, double limit = 1e-7) {
        if (rank == n) return false;
        Eigen::VectorXd v = Eigen::VectorXd::Zero(n); for (double* p : c->params()) if (auto it = at.find(p); it != at.end()) for (auto i : it->second) v[i] = c->grad(p);
        const double size = v.norm(); if (!(size > 1e-12)) return false; v /= size;
        for (int i = 0; i < 2; ++i) { const auto q = base.leftCols(rank); const Eigen::VectorXd k = q.transpose() * v; v.noalias() -= q * k; }   // The second time removes the rounding error.
        const double rest = v.norm(); if (!(rest > limit)) return false;
        base.col(rank++) = v / rest; return true;
    };
    std::map<int, std::vector<GCS::Constraint*>> wishes;   // A wish can have some rows.
    for (auto* c : all) if (c->getTag() >= first) wishes[c->getTag()].push_back(c); else add(c);
    for (auto& [id, rows] : wishes) { const auto before = rank; bool ok = true; for (auto* c : rows) ok = ok && add(c, least); if (ok) good.insert(id); else rank = before; }
}
SolveResult Sketch::solveGroup(const std::map<std::string, double>& vars, const Pulls& pulls, const std::map<int, double>* fixed) {
    if (!shareValues || tPick || tStep || !pulls.empty() || cons.size() < 30) return examineGroup(vars, pulls, fixed);   // A small group is quick.
    static thread_local SolveMemory memory; std::string key = SolveMemory::key(*this, vars, fixed);
    SolveResult r; if (memory.find(key, *this, r)) return r;
    r = examineGroup(vars, pulls, fixed); memory.keep(std::move(key), *this, r); return r;
}
SolveResult Sketch::examineGroup(const std::map<std::string, double>& vars, const Pulls& pulls, const std::map<int, double>* fixed) {
    constexpr size_t kLarge = 80;   // For a small group, the full examination is quick.
    if (shareValues && !tPick) {
        Shared s(*this);
        if (s.up.size() >= kLarge && !s.done.empty() && !s.loop) {
            const auto start = geos;
            SolveResult r = solveValues(vars, pulls, fixed, &s);
            if (r.ok) return r;
            if ((tQuick || tStep) && (!s.loop || late())) { geos = start; return r; }   // A live pull must be quick. The hand moves on, and the sketch stays here.
            geos = start;   // The full examination finds the constraints for the message.
        }
    }
    return solveValues(vars, pulls, fixed, nullptr);
}
SolveResult Sketch::solveValues(const std::map<std::string, double>& vars, const Pulls& pulls, const std::map<int, double>* fixed, Shared* shared) {
    SolveResult res;
    // The solver sorts its data by address. One block of memory gives the same sequence each time, and thus the same result.
    size_t most = 64 + 12 * cons.size(); for (auto& g : geos) most += 24 + 2 * g.pts.size(); most += 2 * pulls.size();
    std::vector<double> block; block.reserve(most);
    std::deque<double> pool;  // More space. A deque keeps the addresses of its items.
    std::vector<double*> unknown;
    auto fixedP = [&](double v) { if (block.size() < block.capacity()) { block.push_back(v); return &block.back(); } pool.push_back(v); return &pool.back(); };
    std::vector<double*> values; if (shared) values.resize(shared->up.size(), nullptr);
    size_t next = 0;   // The values of the geometry come first, in the sequence of Shared.
    auto freeP = [&](double v) {
        const size_t i = next++, a = shared && i < values.size() ? shared->root(i) : i;
        if (a < i) return values[a];   // The first value of a set always comes before the others.
        double* p = fixedP(v); unknown.push_back(p); if (shared && i < values.size()) values[i] = p; return p;
    };
    struct Slot { Geo type; std::vector<GCS::Point> k; GCS::Line e[2]; bool turns[2]; GCS::Point p; GCS::Line l; GCS::Circle c; GCS::Arc a; };
    std::map<int, Slot> slot;
    {
        Slot x{}, y{}; x.type = y.type = Geo::Line;
        x.l.p1 = GCS::Point(fixedP(0), fixedP(0)); x.l.p2 = GCS::Point(fixedP(1), fixedP(0));
        y.l.p1 = GCS::Point(fixedP(0), fixedP(0)); y.l.p2 = GCS::Point(fixedP(0), fixedP(1));
        slot[kAxisX] = x; slot[kAxisY] = y;
    }
    GCS::System sys;
    for (auto& g : geos) {
        Slot s{}; s.type = g.type;
        switch (g.type) {
            case Geo::Point: { double* x = freeP(g.v[0]); s.p = GCS::Point(x, freeP(g.v[1])); break; }
            case Geo::Line: {
                double *x1 = freeP(g.v[0]), *y1 = freeP(g.v[1]), *x2 = freeP(g.v[2]), *y2 = freeP(g.v[3]);
                s.l.p1 = GCS::Point(x1, y1); s.l.p2 = GCS::Point(x2, y2);
                if (g.extBody && g.cut) {   // The free end of a projected edge moves only along the edge.
                    GCS::Line edge; double* v[4]; for (int i = 0; i < 4; ++i) v[i] = fixedP(g.v[i]);
                    edge.p1 = GCS::Point(v[0], v[1]); edge.p2 = GCS::Point(v[2], v[3]);
                    if (g.cut & 1) sys.addConstraintPointOnLine(s.l.p1, edge);
                    if (g.cut & 2) sys.addConstraintPointOnLine(s.l.p2, edge);
                }
                break;
            }
            case Geo::Circle: { double *x = freeP(g.v[0]), *y = freeP(g.v[1]); s.c.center = GCS::Point(x, y); s.c.rad = freeP(g.v[2]); break; }
            case Geo::Arc: {
                V2 p = g.at(Start), q = g.at(End);
                double *x = freeP(g.v[0]), *y = freeP(g.v[1]);
                s.a.center = GCS::Point(x, y); s.a.rad = freeP(g.v[2]);
                s.a.startAngle = freeP(g.v[3]); s.a.endAngle = freeP(g.v[4]);
                double *sx = freeP(p.x), *sy = freeP(p.y), *ex = freeP(q.x), *ey = freeP(q.y);
                s.a.start = GCS::Point(sx, sy); s.a.end = GCS::Point(ex, ey); break;
            }
            case Geo::Ellipse:   // The center and one end of each axis. The axes are perpendicular.
                for (int e : {Center, Start, End}) { V2 q = g.at(e); double* x = freeP(q.x); s.k.push_back(GCS::Point(x, freeP(q.y))); }
                sys.addConstraintPerpendicular(s.k[0], s.k[1], s.k[0], s.k[2]);
                for (V2 q : g.pts) { double* x = freeP(q.x); s.k.push_back(GCS::Point(x, freeP(q.y))); }   // The ends of a part
                break;
            case Geo::Spline: for (V2 q : g.pts) { double* x = freeP(q.x); s.k.push_back(GCS::Point(x, freeP(q.y))); } break;
        }
        slot[g.id] = s;
    }
    // A spline end with a tangent constraint gets one more unknown: its direction. A short line gives it.
    // The line goes from the end into the curve. The direction of a projected edge cannot change.
    for (auto& k : cons) if (k.type == Con::Tangent) for (Ref r : {k.a, k.b}) {
        Geometry* g = geo(r.geo); int e = g ? splineEnd(*g, r.pos) : -1; if (e < 0) continue;
        Slot& s = slot[r.geo]; if (s.e[e].p1.x) continue;
        SplineCurve c(*g); if (!c.ok()) { res.error = "A spline has two points at the same position"; return res; }
        V2 d = e ? c.m.back() : c.m[0], p = g->pts[e ? g->pts.size() - 1 : 0], h = chord(*g, e);
        double n = std::hypot(d.x, d.y), L = std::hypot(h.x, h.y); if (n < 1e-9) { d = h; n = L; }
        if (!g->extBody && !hasDir(g->tan[e])) g->tan[e] = {d.x / n, d.y / n};
        double f = (e ? -L : L) / n; V2 q{p.x + d.x * f, p.y + d.y * f};
        auto put = [&](double v) { return g->extBody ? fixedP(v) : freeP(v); };
        double* x = put(q.x); s.e[e].p2 = GCS::Point(x, put(q.y)); s.e[e].p1 = s.k[e ? s.k.size() - 1 : 0]; s.turns[e] = !g->extBody;
        if (s.turns[e]) sys.addConstraintP2PDistance(s.e[e].p1, s.e[e].p2, fixedP(L));
    }
    // The direction of a curve at one of its ends, into the curve.
    auto into = [&](Ref r) -> V2 {
        Slot& s = slot[r.geo]; bool end = r.pos == End;
        if (s.type == Geo::Arc) { double a = end ? *s.a.endAngle : *s.a.startAngle, k = end ? -1 : 1; return {-k * std::sin(a), k * std::cos(a)}; }
        GCS::Line l = s.type == Geo::Spline ? s.e[std::max(0, splineEnd(*geo(r.geo), r.pos))] : s.l; if (s.type == Geo::Line && end) std::swap(l.p1, l.p2);
        double x = *l.p2.x - *l.p1.x, y = *l.p2.y - *l.p1.y, n = std::max(1e-12, std::hypot(x, y)); return {x / n, y / n};
    };
    // Gives a spline end the start direction for a smooth joint, without a sharp turn back.
    auto smooth = [&](Ref a, Ref b) {
        auto T = [&](Ref r) -> GCS::Line* { const Geometry* g = geo(r.geo); int e = g ? splineEnd(*g, r.pos) : -1; return e >= 0 && slot[r.geo].turns[e] ? &slot[r.geo].e[e] : nullptr; };
        GCS::Line *p = T(a), *q = T(b); if (!p && !q) return;
        V2 u = into(a), w = into(b), d = p && q ? V2{u.x - w.x, u.y - w.y} : p ? V2{-w.x, -w.y} : u;
        double n = std::hypot(d.x, d.y); if (n < 1e-6) { d = u; n = 1; }
        auto set = [&](GCS::Line* l, double k) { double L = std::hypot(*l->p2.x - *l->p1.x, *l->p2.y - *l->p1.y) * k / n; *l->p2.x = *l->p1.x + d.x * L; *l->p2.y = *l->p1.y + d.y * L; };
        if (p) set(p, 1);
        if (q) set(q, -1);
    };
    for (auto& [id, s] : slot) if (s.type == Geo::Arc) sys.addConstraintArcRules(s.a);

    auto point = [&](Ref r) -> GCS::Point* {
        auto it = slot.find(r.geo); if (it == slot.end()) return nullptr;
        Slot& s = it->second;
        switch (s.type) {
            case Geo::Point: return &s.p;
            case Geo::Line: return r.pos == Start ? &s.l.p1 : r.pos == End ? &s.l.p2 : nullptr;
            case Geo::Circle: return r.pos == Center ? &s.c.center : nullptr;
            case Geo::Arc: return r.pos == Start ? &s.a.start : r.pos == End ? &s.a.end : r.pos == Center ? &s.a.center : nullptr;
            case Geo::Ellipse: return r.pos == Center ? &s.k[0] : r.pos == Start ? &s.k[1] : r.pos == End ? &s.k[2] : r.pos >= Knot && size_t(r.pos - Knot) + 3 < s.k.size() ? &s.k[3 + size_t(r.pos - Knot)] : nullptr;
            case Geo::Spline: {
                if (s.k.empty() || r.pos == Edge || r.pos == Center) return nullptr;
                size_t i = r.pos >= Knot ? r.pos - Knot : r.pos == End ? s.k.size() - 1 : 0;
                return i < s.k.size() ? &s.k[i] : nullptr;
            }
        }
        return nullptr;
    };
    auto line = [&](Ref r) -> GCS::Line* { auto it = slot.find(r.geo); return it != slot.end() && it->second.type == Geo::Line ? &it->second.l : nullptr; };
    auto arc = [&](Ref r) -> GCS::Arc* { auto it = slot.find(r.geo); return it != slot.end() && it->second.type == Geo::Arc ? &it->second.a : nullptr; };
    auto circ = [&](Ref r) -> GCS::Circle* {
        auto it = slot.find(r.geo); if (it == slot.end()) return nullptr;
        return it->second.type == Geo::Circle ? &it->second.c : it->second.type == Geo::Arc ? static_cast<GCS::Circle*>(&it->second.a) : nullptr;
    };
    auto curve = [&](Ref r) -> GCS::Curve* {
        if (auto* l = line(r)) return l;
        if (const Geometry* g = geo(r.geo); g && g->type == Geo::Spline) { int e = splineEnd(*g, r.pos); return e < 0 ? nullptr : &slot[r.geo].e[e]; }
        return circ(r);
    };
    auto oval = [&](Ref r) -> std::vector<GCS::Point>* { auto it = slot.find(r.geo); return it != slot.end() && it->second.type == Geo::Ellipse && r.pos == Edge ? &it->second.k : nullptr; };
    auto one = [&](const Constraint& k, int dir) { return shared && shared->done.count({k.id, dir}) > 0; };   // The two values are one unknown.
    auto coincide = [&](const Constraint& k, GCS::Point& p, GCS::Point& q, int tag) {
        if (!one(k, 0)) sys.addConstraintEqual(p.x, q.x, tag);
        if (!one(k, 1)) sys.addConstraintEqual(p.y, q.y, tag);
    };
    auto equation = [&](std::vector<GCS::Point> p, const std::vector<GCS::Point>& e, int tag, Equation::F f, Equation::G g = {}) {
        p.insert(p.end(), e.begin(), e.end()); auto* c = new Equation(p, std::move(f), std::move(g)); c->setTag(tag); sys.addConstraint(c);
    };
    // The position of the point in the axes of the ellipse is (x, y). On the ellipse, its length is 1. "size" gives the error in mm.
    auto onOval = [&](GCS::Point* p, std::vector<GCS::Point>* e, int tag) {
        struct At { V2 p, a, b; double A, B, x, y, h; explicit At(const double* v) : p{v[0] - v[2], v[1] - v[3]}, a{v[4] - v[2], v[5] - v[3]}, b{v[6] - v[2], v[7] - v[3]}, A(std::max(1e-18, a.x * a.x + a.y * a.y)), B(std::max(1e-18, b.x * b.x + b.y * b.y)), x((p.x * a.x + p.y * a.y) / A), y((p.x * b.x + p.y * b.y) / B), h(std::max(1e-9, std::hypot(x, y))) {} };
        const double v[8] = {*p->x, *p->y, *(*e)[0].x, *(*e)[0].y, *(*e)[1].x, *(*e)[1].y, *(*e)[2].x, *(*e)[2].y}, size = std::sqrt(std::min(At(v).A, At(v).B));
        equation({*p, (*e)[0], (*e)[1], (*e)[2]}, {}, tag, [size](const double* v) { return size * (At(v).h - 1); }, [size](const double* v, double* g) {
            const At t(v); const double x = size * t.x / t.h, y = size * t.y / t.h; auto add = [&](int i, double k, V2 d) { g[i] += k * d.x; g[i + 1] += k * d.y; };
            for (auto [k, d, D, w, i] : {std::tuple{x, t.a, t.A, t.x, 4}, std::tuple{y, t.b, t.B, t.y, 6}}) { add(0, k / D, d); add(2, -k / D, d); add(i, k / D, t.p); add(2, -k / D, t.p); add(i, -2 * w * k / D, d); add(2, 2 * w * k / D, d); }
        });
    };
    for (auto& [id, s] : slot) if (s.type == Geo::Ellipse) for (size_t i = 3; i < s.k.size(); ++i) onOval(&s.k[i], &s.k, 0);
    auto leftOf = [](GCS::Point& p, GCS::Line& l) {
        return (*l.p2.x - *l.p1.x) * (*p.y - *l.p1.y) - (*l.p2.y - *l.p1.y) * (*p.x - *l.p1.x) >= 0;
    };
    auto side = [&](const Constraint& k, GCS::Point& p, GCS::Line& l) { return k.side ? k.side > 0 : leftOf(p, l); };
    const Joined joined(*this);
    std::vector<double> newValue(cons.size()); std::map<int, std::shared_ptr<AlongShared>> walks; std::vector<std::tuple<double*, double*, double>> spans;   // The arcs with points at equal lengths
    for (size_t i = 0; i < cons.size(); ++i) {
        auto& k = cons[i]; const int tag = k.id;
        double val = 0;
        newValue[i] = k.value;
        if (k.reference) continue;
        if (!k.expr.empty()) {
            if (!evalExpr(k.expr, vars, val, res.error)) return res;
            if (fixed) if (auto it = fixed->find(k.id); it != fixed->end()) val = it->second;
            newValue[i] = val;
            bool positive = (isLength(k.type) && k.type != Con::DistanceX && k.type != Con::DistanceY) || k.type == Con::ArcAngle;
            if (positive && val < 0) { res.error = "The value must not be negative"; return res; }
            if ((k.type == Con::Radius || k.type == Con::Diameter || ofArc(k.type)) && val == 0) { res.error = "The value must be more than zero"; return res; }
            if (k.type == Con::ArcAngle && val >= 360) { res.error = "The angle of an arc must be less than 360 degrees"; return res; }
        }
        double* d = fixedP(k.type == Con::Angle ? val * kPi / 180 : val);
        GCS::Point *pa = point(k.a), *pb = point(k.b), *pc = point(k.c);
        GCS::Line *la = k.a.pos == Edge ? line(k.a) : nullptr, *lb = k.b.pos == Edge ? line(k.b) : nullptr;
        GCS::Circle *ca = k.a.pos == Edge ? circ(k.a) : nullptr, *cb = k.b.pos == Edge ? circ(k.b) : nullptr;
        bool ok = true;
        switch (k.type) {
            case Con::Coincident: if ((ok = pa && pb)) coincide(k, *pa, *pb, tag); break;
            case Con::PointOnObject:
                if (pa && lb) sys.addConstraintPointOnLine(*pa, *lb, tag);
                else if (pa && cb) sys.addConstraintPointOnCircle(*pa, *cb, tag);
                else if (const Geometry* g = geo(k.b.geo); pa && g && g->type == Geo::Spline && k.b.pos == Edge && k.a.geo != k.b.geo) {
                    Slot& s = slot[k.b.geo]; GCS::Point* out[2]; for (int e : {0, 1}) out[e] = s.turns[e] ? &s.e[e].p2 : nullptr;
                    auto* c = new PointOnSpline(*pa, s.k, *g, out); c->setTag(tag); sys.addConstraint(c);
                } else if (auto* o = oval(k.b); pa && o && k.a.geo != k.b.geo) onOval(pa, o, tag);
                else ok = false; break;
            case Con::Horizontal:
                if (one(k, 1)) break;
                if (la) sys.addConstraintHorizontal(*la, tag); else if (pa && pb) sys.addConstraintHorizontal(*pa, *pb, tag); else ok = false; break;
            case Con::Vertical:
                if (one(k, 0)) break;
                if (la) sys.addConstraintVertical(*la, tag); else if (pa && pb) sys.addConstraintVertical(*pa, *pb, tag); else ok = false; break;
            case Con::Parallel: if ((ok = la && lb)) sys.addConstraintParallel(*la, *lb, tag); break;
            case Con::Perpendicular:
                if (GCS::Line* l = pa ? line(k.a) : nullptr) {   // At the end of the line, on an ellipse or a spline
                    GCS::Point& q = k.a.pos == Start ? l->p2 : l->p1; auto unit = [](V2 n) { const double m = std::max(1e-12, std::hypot(n.x, n.y)); return V2{n.x / m, n.y / m}; };
                    if (auto* o = oval(k.b)) equation({*pa, q}, *o, tag, [unit](const double* v) { const V2 n = unit(Oval(v + 4).normal({v[0], v[1]})), d = unit({v[2] - v[0], v[3] - v[1]}); return n.x * d.y - n.y * d.x; });
                    else if (const Geometry* g = geo(k.b.geo); (ok = g && g->type == Geo::Spline && k.b.pos == Edge)) {
                        const SplineCurve c(*g); if (!c.ok()) { res.error = "A spline has two points at the same position"; return res; }
                        Slot& s = slot[k.b.geo]; std::vector<GCS::Point> all{*pa}; all.insert(all.end(), s.k.begin(), s.k.end()); std::array<int, 2> out{0, 0}; for (int e : {0, 1}) if (s.turns[e]) { out[e] = 2 * (int)all.size(); all.push_back(s.e[e].p2); }
                        const size_t far = 2 * all.size(); all.push_back(q); const double from = c.nearest({*pa->x, *pa->y}, true);
                        equation(all, {}, tag, [=, g = *g](const double* v) { const SplineCurve c(splineFrom(g, out.data(), v)); if (!c.ok()) return 1.; const V2 t = unit(c.d1(c.nearestFrom({v[0], v[1]}, from))), d = unit({v[far] - v[0], v[far + 1] - v[1]}); return t.x * d.x + t.y * d.y; });
                    }
                } else if ((ok = la && lb)) sys.addConstraintPerpendicular(*la, *lb, tag);
                break;
            case Con::Middle:   // The mirror image of each end of line a is on line c.
                if (GCS::Line* lc = line(k.c); (ok = la && lb && lc)) for (GCS::Point* p : {&la->p1, &la->p2}) equation({*p, lb->p1, lb->p2, lc->p1, lc->p2}, {}, tag, [](const double* v) {
                    const double x = v[4] - v[2], y = v[5] - v[3], t = ((v[0] - v[2]) * x + (v[1] - v[3]) * y) / std::max(1e-18, x * x + y * y), q[6] = {2 * (v[2] + t * x) - v[0], 2 * (v[3] + t * y) - v[1], v[6], v[7], v[8], v[9]}; return beside(q);
                });
                break;
            case Con::Along: {
                const double f = k.value; if (!(ok = pa && (lb || (k.b.pos == Edge && k.a.geo != k.b.geo)))) break;
                if (lb) for (int i : {0, 1}) equation({*pa, lb->p1, lb->p2}, {}, tag, [i, f](const double* v) { return v[i] - (1 - f) * v[2 + i] - f * v[4 + i]; }, [i, f](const double*, double* g) { g[i] = 1; g[2 + i] = f - 1; g[4 + i] = -f; });
                else if (GCS::Arc* a = arc(k.b)) {
                    double turns = 0; arcSpan(*a->startAngle, *a->endAngle, &turns); spans.push_back({a->startAngle, a->endAngle, turns}); auto both = [](double* r) { return GCS::Point(r, r); };
                    for (int i : {0, 1}) equation({*pa, a->center, both(a->rad), both(a->startAngle), both(a->endAngle)}, {}, tag, [=](const double* v) { const double t = v[6] + f * (v[8] - v[6] + turns); return v[i] - v[2 + i] - v[4] * (i ? std::sin(t) : std::cos(t)); }, [=](const double* v, double* g) {
                        const double t = v[6] + f * (v[8] - v[6] + turns), d = v[4] * (i ? -std::cos(t) : std::sin(t)); g[i] = 1; g[2 + i] = -1; g[4] = i ? -std::sin(t) : -std::cos(t); g[6] = (1 - f) * d; g[8] = f * d; });
                } else {
                    const Geometry* g = geo(k.b.geo); if (!(ok = g && (g->type == Geo::Spline || g->type == Geo::Ellipse))) break;
                    Slot& s = slot[k.b.geo]; std::vector<GCS::Point> all = s.k; auto& shared_ = walks[k.b.geo];
                    if (!shared_) shared_ = std::make_shared<AlongShared>();
                    if (g->type == Geo::Ellipse) shared_->at = [](const double* v, const std::vector<double>& parts) { const Oval o(v + 2); const V2 ends[2] = {{v[8], v[9]}, {v[10], v[11]}}; return alongOval(o.c, o.a, o.b, ends, parts); };
                    if (g->type == Geo::Ellipse && !g->part()) shared_->at = [](const double* v, const std::vector<double>& parts) { const Oval o(v + 2); return alongOval(o.c, o.a, o.b, nullptr, parts); };
                    if (g->type == Geo::Spline) { std::array<int, 2> out{0, 0}; for (int e : {0, 1}) if (s.turns[e]) { out[e] = 2 + 2 * (int)all.size(); all.push_back(s.e[e].p2); } shared_->at = [out, g = *g](const double* v, const std::vector<double>& parts) { return along(splineFrom(g, out.data(), v), parts); }; }
                    shared_->parts.push_back(f); for (bool y : {false, true}) { auto* c = new AlongCurve(shared_, shared_->parts.size() - 1, y, *pa, all); c->setTag(tag); sys.addConstraint(c); }
                }
                break;
            }
            case Con::Tangent:
                if (k.a.pos == Center || k.b.pos == Center) { ok = false; break; }   // A curve has no direction at its center.
                if (pa && pb && k.a.pos != Edge && k.b.pos != Edge) {
                    // The curves touch at their end points. An angle at that point is stable for the solver.
                    GCS::Curve *u = curve(k.a), *w = curve(k.b);
                    if (!(ok = u && w)) break;
                    smooth(k.a, k.b);
                    double e = std::remainder(sys.calculateAngleViaPoint(*u, *w, *pa), 2 * kPi);
                    *d = std::fabs(e) > kPi / 2 ? kPi : 0;
                    if (!joined.held.count(k.id)) coincide(k, *pa, *pb, tag);
                    sys.addConstraintAngleViaPoint(*u, *w, *pa, d, tag);
                } else if (pa && (lb || cb) && k.a.pos != Edge && curve(k.a)) {
                    // The end point of curve a touches curve b.
                    GCS::Curve* w = curve(k.b);
                    double e = std::remainder(sys.calculateAngleViaPoint(*curve(k.a), *w, *pa), 2 * kPi);
                    *d = std::fabs(e) > kPi / 2 ? kPi : 0;
                    if (lb) sys.addConstraintPointOnLine(*pa, *lb, tag); else sys.addConstraintPointOnCircle(*pa, *cb, tag);
                    sys.addConstraintAngleViaPoint(*curve(k.a), *w, *pa, d, tag);
                } else if (auto* o = oval(k.b); pa && o && k.a.pos != Edge && curve(k.a)) {
                    // The end point of curve a touches an ellipse. The normal of the ellipse is perpendicular to the curve there.
                    onOval(pa, o, tag);
                    auto unit = [](V2 n) { double l = std::max(1e-12, std::hypot(n.x, n.y)); return V2{n.x / l, n.y / l}; };
                    if (GCS::Circle* c = circ(k.a)) equation({*pa, c->center}, *o, tag, [unit](const double* v) { V2 n = unit(Oval(v + 4).normal({v[0], v[1]})), d = unit({v[2] - v[0], v[3] - v[1]}); return n.x * d.y - n.y * d.x; });
                    else { auto* l = static_cast<GCS::Line*>(curve(k.a)); equation({*pa, l->p1, l->p2}, *o, tag, [unit](const double* v) { V2 n = unit(Oval(v + 6).normal({v[0], v[1]})), d = unit({v[4] - v[2], v[5] - v[3]}); return n.x * d.x + n.y * d.y; }); }
                } else if (auto *o = oval(k.a) ? oval(k.a) : oval(k.b); o && (la || lb)) {
                    // The distance from the center to a tangent line depends on the direction of the line.
                    GCS::Line* l = la ? la : lb; double side = k.side ? k.side : leftOf((*o)[0], *l) ? 1 : -1;
                    equation({l->p1, l->p2}, *o, tag, [side](const double* v) {
                        Oval e(v + 4); double x = v[2] - v[0], y = v[3] - v[1], n = std::max(1e-12, std::hypot(x, y)); V2 m{-y / n, x / n};
                        return side * ((e.c.x - v[0]) * m.x + (e.c.y - v[1]) * m.y) - std::hypot(e.a.x * m.x + e.a.y * m.y, e.b.x * m.x + e.b.y * m.y);
                    });
                } else if (la && cb) sys.addConstraintTangent(*la, *cb, side(k, cb->center, *la), tag);
                else if (lb && ca) sys.addConstraintTangent(*lb, *ca, side(k, ca->center, *lb), tag);
                else if (ca && cb) sys.addConstraintTangent(*ca, *cb, tag);
                else ok = false; break;
            case Con::Equal:
                if (one(k, 0)) break;
                if (la && lb) sys.addConstraintEqualLength(*la, *lb, tag); else if (ca && cb) sys.addConstraintEqual(ca->rad, cb->rad, tag);
                else {   // Two ellipses. With position End, only the second axis is equal.
                    auto *o = oval({k.a.geo, Edge}), *q = oval({k.b.geo, Edge});
                    if (!(ok = o && q && o != q && k.a.pos == k.b.pos && (k.a.pos == Edge || k.a.pos == End))) break;
                    for (int i : {1, 2}) if (i == 2 || k.a.pos == Edge) { GCS::Line u, w; u.p1 = (*o)[0]; u.p2 = (*o)[i]; w.p1 = (*q)[0]; w.p2 = (*q)[i]; sys.addConstraintEqualLength(u, w, tag); }
                }
                break;
            case Con::Symmetric:
                // The functions of planegcs divide by the distance of the two points. If the points are at the same place, they give no number, and then all constraints seem to be in conflict.
                if (pa && pb && k.c.pos == Edge && line(k.c)) {
                    GCS::Line* l = line(k.c); struct At { double x, y, n, a, b; };   // x, y: the direction of the line. n: its length.
                    auto across = [](const double* v) { At t{v[6] - v[4], v[7] - v[5], 0, v[2] - v[0], v[3] - v[1]}; t.n = std::max(1e-12, std::hypot(t.x, t.y)); return t; };   // a, b: from one point to the other
                    auto middle = [](const double* v) { At t{v[6] - v[4], v[7] - v[5], 0, (v[0] + v[2]) / 2 - v[4], (v[1] + v[3]) / 2 - v[5]}; t.n = std::max(1e-12, std::hypot(t.x, t.y)); return t; };   // a, b: from the line to the middle
                    equation({*pa, *pb, l->p1, l->p2}, {}, tag, [across](const double* v) { const At t = across(v); return (t.a * t.x + t.b * t.y) / t.n; }, [across](const double* v, double* g) {
                        const At t = across(v); const double x = t.x / t.n, y = t.y / t.n, f = t.a * x + t.b * y; g[0] = -x; g[1] = -y; g[2] = x; g[3] = y; g[6] = (t.a - f * x) / t.n; g[7] = (t.b - f * y) / t.n; g[4] = -g[6]; g[5] = -g[7];
                    });
                    equation({*pa, *pb, l->p1, l->p2}, {}, tag, [middle](const double* v) { const At t = middle(v); return (t.a * t.y - t.b * t.x) / t.n; }, [middle](const double* v, double* g) {
                        const At t = middle(v); const double x = t.x / t.n, y = t.y / t.n, f = t.a * y - t.b * x; g[0] = g[2] = y / 2; g[1] = g[3] = -x / 2; g[6] = (-t.b - f * x) / t.n; g[7] = (t.a - f * y) / t.n; g[4] = -g[6] - y; g[5] = -g[7] + x;
                    });
                } else if (pa && pb && pc) for (int i : {0, 1}) equation({*pa, *pb, *pc}, {}, tag, [i](const double* v) { return (v[i] + v[2 + i]) / 2 - v[4 + i]; }, [i](const double*, double* g) { g[i] = g[2 + i] = 0.5; g[4 + i] = -1; });
                else ok = false; break;
            case Con::Distance:
                if (la && !k.b.geo) sys.addConstraintP2PDistance(la->p1, la->p2, d, tag);
                else if (pa && pb) sys.addConstraintP2PDistance(*pa, *pb, d, tag);
                else if (pa && lb) sys.addConstraintP2LDistance(*pa, *lb, d, side(k, *pa, *lb), tag);
                else if (ca && cb) { const bool out = *ca->rad >= *cb->rad; sys.addConstraintDifference(out ? cb->rad : ca->rad, out ? ca->rad : cb->rad, d, tag); }   // Two curves with a common center
                else ok = false; break;
            case Con::DistanceX: case Con::DistanceY: {
                GCS::Point *p = pa, *q = pb;
                if (la && !k.b.geo) { p = &la->p1; q = &la->p2; }
                if (!(ok = p && q)) break;
                bool X = k.type == Con::DistanceX;
                sys.addConstraintDifference(X ? p->x : p->y, X ? q->x : q->y, d, tag); break;
            }
            case Con::Radius: if ((ok = ca)) sys.addConstraintEqual(ca->rad, d, tag); break;
            case Con::Diameter: if ((ok = ca)) { *d /= 2; sys.addConstraintEqual(ca->rad, d, tag); } break;
            case Con::Angle:
                if (la && lb) sys.addConstraintL2LAngle(*la, *lb, d, tag);
                else if (la && !k.b.geo) sys.addConstraintP2PAngle(la->p1, la->p2, d, tag);
                else ok = false; break;
            case Con::Gap: case Con::Far: {
                if (!(ok = (pa || ca) && (cb || (ca && lb)))) break;
                GCS::Point& p = ca ? ca->center : *pa; double *ra = ca ? ca->rad : nullptr, *rb = cb ? cb->rad : nullptr;
                auto both = [](double* r) { return GCS::Point(r, r); };   // A radius is one value: only x is in use.
                if (lb) {
                    const double s = side(k, p, *lb) ? 1 : -1, r = k.type == Con::Far ? 1 : -1;
                    equation({p, lb->p1, lb->p2, both(ra)}, {}, tag, [=](const double* v) { return s * beside(v) + r * v[6] - val; }, [=](const double* v, double* g) { beside(v, g, s); g[6] = r; });
                    break;
                }
                GCS::Point& q = cb->center; const EdgeForm f = edgeForm(k.type, false, std::hypot(*p.x - *q.x, *p.y - *q.y), ra ? *ra : 0, *rb);
                std::vector<GCS::Point> all{p, q, both(rb)}; if (ra) all.push_back(both(ra));
                equation(all, {}, tag, [=](const double* v) { return edgeValue(f, std::hypot(v[0] - v[2], v[1] - v[3]), ra ? v[6] : 0, v[4]) - val; }, [=](const double* v, double* g) {
                    const double x = v[0] - v[2], y = v[1] - v[3], D = std::hypot(x, y); g[0] = f.d * (D < 1e-12 ? 1 : x / D); g[1] = D < 1e-12 ? 0 : f.d * y / D; g[2] = -g[0]; g[3] = -g[1]; g[4] = f.b; if (ra) g[6] = f.a;
                });
                break;
            }
            case Con::Even:
                if (GCS::Point* pc = point(k.c); pa && pb && pc) equation({*pa, *pb, *pc}, {}, tag, [](const double* v) { return std::hypot(v[2] - v[0], v[3] - v[1]) - std::hypot(v[4] - v[2], v[5] - v[3]); });
                else if (GCS::Line* lc = line(k.c); lb && (pa || la) && (pc || lc)) equation({pa ? *pa : la->p1, pc ? *pc : lc->p1, lb->p1, lb->p2}, {}, tag, [](const double* v) { const double p[6] = {v[0], v[1], v[4], v[5], v[6], v[7]}, q[6] = {v[2], v[3], v[4], v[5], v[6], v[7]}; return beside(p) + beside(q); });
                else ok = false;
                break;
            case Con::Across: if ((ok = pa && lb)) { *d /= 2; sys.addConstraintP2LDistance(*pa, *lb, d, side(k, *pa, *lb), tag); } break;
            case Con::ArcLength: case Con::ArcAngle: {
                const Geometry* g = geo(k.a.geo); if (!(ok = g && g->type == Geo::Arc && k.a.pos == Edge)) break;
                GCS::Arc& a = slot[k.a.geo].a; double turns = 0; arcSpan(*a.startAngle, *a.endAngle, &turns); auto both = [](double* r) { return GCS::Point(r, r); };
                if (k.type == Con::ArcAngle) { const double to = val * kPi / 180 - turns; equation({both(a.startAngle), both(a.endAngle)}, {}, tag, [to](const double* v) { return v[2] - v[0] - to; }, [](const double*, double* g) { g[0] = -1; g[2] = 1; }); }
                else equation({both(a.startAngle), both(a.endAngle), both(a.rad)}, {}, tag, [turns, val](const double* v) { return v[4] * (v[2] - v[0] + turns) - val; }, [turns](const double* v, double* g) { g[0] = -v[4]; g[2] = v[4]; g[4] = v[2] - v[0] + turns; });
                break;
            }
            case Con::Lock:
                if ((ok = pa)) { sys.addConstraintCoordinateX(*pa, fixedP(*pa->x), tag); sys.addConstraintCoordinateY(*pa, fixedP(*pa->y), tag); } break;
            case Con::Rotated: case Con::Shifted: {
                const bool shift = k.type == Con::Shifted; GCS::Line* step = shift ? line(k.c) : nullptr;
                Geometry *g = geo(k.a.geo), *h = geo(k.b.geo); if (!(ok = g && h && (shift ? step != nullptr : pc != nullptr) && g->type == h->type && g != h)) break;
                const double t = shift ? 0 : k.value * kPi / 180, co = std::cos(t), si = std::sin(t), f = k.value;
                auto turned = [&](GCS::Point& p, GCS::Point& q) {
                    if (shift) {
                        equation({p, q, step->p1, step->p2}, {}, tag, [f](const double* v) { return v[2] - v[0] - f * (v[6] - v[4]); }, [f](const double*, double* g) { g[0] = -1; g[2] = 1; g[4] = f; g[6] = -f; });
                        equation({p, q, step->p1, step->p2}, {}, tag, [f](const double* v) { return v[3] - v[1] - f * (v[7] - v[5]); }, [f](const double*, double* g) { g[1] = -1; g[3] = 1; g[5] = f; g[7] = -f; });
                        return;
                    }
                    equation({p, q, *pc}, {}, tag, [co, si](const double* v) { return v[2] - v[4] - co * (v[0] - v[4]) + si * (v[1] - v[5]); }, [co, si](const double*, double* g) { g[0] = -co; g[1] = si; g[2] = 1; g[4] = co - 1; g[5] = -si; });
                    equation({p, q, *pc}, {}, tag, [co, si](const double* v) { return v[3] - v[5] - si * (v[0] - v[4]) - co * (v[1] - v[5]); }, [co, si](const double*, double* g) { g[0] = -si; g[1] = -co; g[3] = 1; g[4] = si; g[5] = co - 1; });
                };
                Slot &s = slot[g->id], &u = slot[h->id];
                switch (g->type) {
                    case Geo::Point: turned(s.p, u.p); break;
                    case Geo::Line: turned(s.l.p1, u.l.p1); turned(s.l.p2, u.l.p2); break;
                    case Geo::Circle: turned(s.c.center, u.c.center); sys.addConstraintEqual(s.c.rad, u.c.rad, tag); break;
                    case Geo::Arc: {
                        turned(s.a.center, u.a.center); sys.addConstraintEqual(s.a.rad, u.a.rad, tag);
                        auto angle = [&](double* p, double* q) { sys.addConstraintDifference(p, q, fixedP(t + 2 * kPi * std::round((*q - *p - t) / (2 * kPi))), tag); };
                        angle(s.a.startAngle, u.a.startAngle); angle(s.a.endAngle, u.a.endAngle); break;
                    }
                    case Geo::Ellipse: { turned(s.k[0], u.k[0]); turned(s.k[1], u.k[1]); GCS::Line x, y; x.p1 = s.k[0]; x.p2 = s.k[2]; y.p1 = u.k[0]; y.p2 = u.k[2]; sys.addConstraintEqualLength(x, y, tag); if ((ok = s.k.size() == u.k.size())) for (size_t i = 3; i < s.k.size(); ++i) turned(s.k[i], u.k[i]); break; }
                    case Geo::Spline: if ((ok = s.k.size() == u.k.size())) for (size_t i = 0; i < s.k.size(); ++i) turned(s.k[i], u.k[i]); break;
                }
                break;
            }
        }
        if (!ok) { res.error = "This constraint cannot use the selected geometry"; return res; }
    }
    for (auto& [r, to, hold] : pulls) {
        if (GCS::Point* p = point(r)) {
            sys.addConstraintCoordinateX(*p, fixedP(to.x), GCS::DefaultTemporaryConstraint);
            sys.addConstraintCoordinateY(*p, fixedP(to.y), GCS::DefaultTemporaryConstraint);
        } else if (GCS::Circle* c = circ(r); c && r.pos == Edge) {
            GCS::Point t(fixedP(to.x), fixedP(to.y));
            sys.addConstraintPointOnCircle(t, *c, GCS::DefaultTemporaryConstraint);
        }
    }
    if (unknown.empty()) { res.ok = true; res.dof = 0; return res; }
    if (tPick) { independent(sys.constraints(), unknown, tPick->first, tPick->good, tPick->least); res.ok = true; return res; }
    if (mostEquations && sys.constraints().size() > mostEquations) { res.error = "These are too many connected curves for one step. Select fewer curves"; return res; }
    sys.declareUnknowns(unknown);
    // The test for redundant constraints solves the full group again. One step needs a time in proportion to the third power
    // of the number of values. In a group of 700 values, 100 steps were 4 seconds. Fewer steps for a large group keep the time
    // below 0.5 seconds on a PC. If the steps are not sufficient, the solver reports a conflict and the command has no effect.
    { const double n = (double)unknown.size(); sys.maxIterRedundant = (int)std::clamp(1e9 / (n * n * n), 4.0, 100.0); }
    sys.late = late;
    if (tQuick) sys.autoQRThreshold = tQuick;   // planegcs uses the sparse method from this number of values.
    sys.qrpivotThreshold = 1e-10;   // The solver has an error of 1e-10 mm. With a smaller limit, this error can hide that a constraint is redundant.
    sys.initSolution();
    res.dof = sys.dofsNumber();
    sys.getConflicting(res.conflicting);
    sys.getRedundant(res.redundant);
    if (shared) {   // With shared values, the solver can also find that only a part of a constraint is redundant.
        GCS::VEC_I part; sys.getPartiallyRedundant(part);
        if (!part.empty() || !res.redundant.empty() || !res.conflicting.empty()) { shared->loop = true; res.error = "Use the full examination"; return res; }
    }
    {   // The solver gives the free parameters. They tell which geometry can move.
        GCS::VEC_pD open; sys.getDependentParams(open);
        std::set<double*> o(open.begin(), open.end());
        auto isFree = [&](Slot& t) {
            auto P = [&](GCS::Point& q) { return o.count(q.x) || o.count(q.y); };
            switch (t.type) {
                case Geo::Point: return P(t.p);
                case Geo::Line: return P(t.l.p1) || P(t.l.p2);
                case Geo::Circle: return P(t.c.center) || o.count(t.c.rad);
                case Geo::Arc: return P(t.a.center) || o.count(t.a.rad) || P(t.a.start) || P(t.a.end);
                case Geo::Ellipse: return std::any_of(t.k.begin(), t.k.end(), P);
                case Geo::Spline: for (auto& q : t.k) if (P(q)) return true; return (t.turns[0] && P(t.e[0].p2)) || (t.turns[1] && P(t.e[1].p2));
            }
            return false;
        };
        for (auto& [id, t] : slot) if (id > 0 && (sys.isEmptyDiagnoseMatrix() || isFree(t))) res.freeGeos.push_back(id);
    }
    if (!res.conflicting.empty()) { res.error = "Constraints are in conflict"; return res; }
    auto st = GCS::SolveStatus::Failed; int steps = 100;
    // If a large group has a solution, the solver finds it in a few steps. If it has none, 100 steps of 700 values are some seconds.
    { const double n = (double)unknown.size(); steps = (int)std::clamp(1e9 / (n * n * n), 20.0, 100.0); }
    // In a live pull, only the first method is quick. In a random test, the others also found nothing in this case.
    // LevenbergMarquardt is slow, and in a random test it found no solution that the others did not find. Thus only the full examination uses it.
    auto solved = [&] { for (auto* c : sys.constraints()) if (c->getTag() >= 0 && c->isDriving() && !(std::fabs(c->error()) < 1e-6)) return false; return true; };
    for (auto alg : {GCS::DogLeg, GCS::LevenbergMarquardt, GCS::BFGS}) {
        sys.maxIter = alg == GCS::BFGS ? 100 : steps;   // One step of BFGS is quick.
        if (shared && alg == GCS::LevenbergMarquardt) continue;
        st = sys.solve(alg);
        // "Converged" tells that the solver found the smallest error, and not that the error is zero. Thus examine each constraint.
        if (st == GCS::SolveStatus::Success || st == GCS::SolveStatus::Converged) { sys.applySolution(); if (!solved()) st = GCS::SolveStatus::Failed; }
        if (st == GCS::SolveStatus::Success || st == GCS::SolveStatus::Converged || tQuick) break;
    }
    // With drag, the solver cannot always reach the target. The geometry stays correct.
    if (st != GCS::SolveStatus::Success && st != GCS::SolveStatus::Converged) { res.error = "The solver found no solution"; return res; }
    for (auto& [a, b, turns] : spans) if (const double w = *b - *a + turns; !(w > 1e-6 && w < 2 * kPi + 1e-9)) { res.error = "An arc with points at equal lengths cannot become zero"; return res; }   // The end went past the start.
    double far = 1e3; for (auto& g : geos) for (double v : g.v) far = std::max(far, std::fabs(v));
    for (double* p : unknown) if (!(std::fabs(*p) < 100 * far)) {   // Constraints that do not agree can move a point almost without end. A file with this point does not open.
        res.error = "The solver found no solution"; return res; }
    // The errors of the solver are in proportion to the length. Thus it can make a line almost zero to fulfil constraints that do not agree.
    auto tooShort = [&](double now, int id, bool minor = false) { const Geometry* g = geo(id); if (!g || now < 1e-6 || now > 0.01) return now < 1e-6; return now < 1e-3 * (g->type == Geo::Line || (g->type == Geo::Ellipse && !minor) ? std::hypot(g->v[2] - g->v[0], g->v[3] - g->v[1]) : g->type == Geo::Ellipse ? std::fabs(g->v[4]) : g->v[2]); };
    for (auto& [id, s] : slot) {
        if (s.type == Geo::Line && id > 0 && tooShort(std::hypot(*s.l.p1.x - *s.l.p2.x, *s.l.p1.y - *s.l.p2.y), id)) { res.error = "A line has no length"; return res; }
        if (auto* c = id > 0 ? circ({id, Edge}) : nullptr; c && tooShort(*c->rad, id)) { res.error = "A circle has no radius"; return res; }
        if (s.type == Geo::Ellipse) { for (int i : {1, 2}) if (tooShort(std::hypot(*s.k[i].x - *s.k[0].x, *s.k[i].y - *s.k[0].y), id, i == 2)) { res.error = "An ellipse has no size"; return res; } }
        else for (size_t i = 1; i < s.k.size(); ++i) if (std::hypot(*s.k[i].x - *s.k[i - 1].x, *s.k[i].y - *s.k[i - 1].y) < 1e-6) { res.error = "A spline has two points at the same position"; return res; }
    }
    // planegcs divides the error of a direction by the lengths at the start. Thus the error of two lines that became very short is small, also if the direction is not correct.
    for (auto& k : cons) if (k.type == Con::Parallel || k.type == Con::Perpendicular) if (GCS::Line *m = line(k.a), *n = line(k.b); m && n) {
        const double x = *m->p2.x - *m->p1.x, y = *m->p2.y - *m->p1.y, u = *n->p2.x - *n->p1.x, w = *n->p2.y - *n->p1.y;
        if (std::fabs(k.type == Con::Parallel ? x * w - y * u : x * u + y * w) > 1e-3 * std::hypot(x, y) * std::hypot(u, w)) { res.error = "The solver found no solution"; return res; }
    }
    for (auto& g : geos) {
        Slot& s = slot[g.id];
        switch (g.type) {
            case Geo::Point: g.v[0] = *s.p.x; g.v[1] = *s.p.y; break;
            case Geo::Line: g.v[0] = *s.l.p1.x; g.v[1] = *s.l.p1.y; g.v[2] = *s.l.p2.x; g.v[3] = *s.l.p2.y; break;
            case Geo::Circle: g.v[0] = *s.c.center.x; g.v[1] = *s.c.center.y; g.v[2] = *s.c.rad; break;
            case Geo::Arc: g.v[0] = *s.a.center.x; g.v[1] = *s.a.center.y; g.v[2] = *s.a.rad; g.v[3] = *s.a.startAngle; g.v[4] = *s.a.endAngle; break;
            case Geo::Ellipse: {
                g.v[0] = *s.k[0].x; g.v[1] = *s.k[0].y; g.v[2] = *s.k[1].x; g.v[3] = *s.k[1].y;
                double x = g.v[2] - g.v[0], y = g.v[3] - g.v[1], p = *s.k[2].x - g.v[0], q = *s.k[2].y - g.v[1]; g.v[4] = (x * q - y * p) / std::hypot(x, y); for (size_t i = 0; i < g.pts.size(); ++i) g.pts[i] = {*s.k[3 + i].x, *s.k[3 + i].y}; break;
            }
            case Geo::Spline: {
                std::vector<V2> q; for (auto& p : s.k) q.push_back({*p.x, *p.y});
                movePoints(g, q);
                for (int e : {0, 1}) if (s.turns[e]) { V2 d = into({g.id, e ? End : Start}); double n = (e ? -1 : 1) * std::hypot(g.tan[e].x, g.tan[e].y); g.tan[e] = {d.x * n, d.y * n}; }
                break;
            }
        }
    }
    for (auto& k : cons) if (k.type == Con::Symmetric && k.c.pos == Edge) {   // The end directions of a mirror copy.
        Geometry *a = geo(k.a.geo), *b = geo(k.b.geo); if (!a || !b || a == b) continue;
        int e = splineEnd(*a, k.a.pos), f = splineEnd(*b, k.b.pos); if (e < 0 || e != f || a->extBody || b->extBody) continue;
        bool ta = slot[a->id].turns[e], tb = slot[b->id].turns[e]; if (ta == tb) continue;
        GCS::Line* l = line(k.c); if (!l) continue;
        double dx = *l->p2.x - *l->p1.x, dy = *l->p2.y - *l->p1.y, n = dx * dx + dy * dy; if (n < 1e-18) continue;
        V2 t = (ta ? a : b)->tan[e]; double m = 2 * (t.x * dx + t.y * dy) / n; (ta ? b : a)->tan[e] = {m * dx - t.x, m * dy - t.y};
    }
    for (auto& k : cons) if (k.type == Con::Rotated || k.type == Con::Shifted) if (Geometry *a = geo(k.a.geo), *b = geo(k.b.geo); a && b && a->type == Geo::Spline) {   // The end directions of a turned copy
        const double t = k.type == Con::Shifted ? 0 : k.value * kPi / 180, co = std::cos(t), si = std::sin(t);
        for (int e : {0, 1}) if (!slot[b->id].turns[e]) b->tan[e] = {a->tan[e].x * co - a->tan[e].y * si, a->tan[e].x * si + a->tan[e].y * co};
    }
    for (size_t i = 0; i < cons.size(); ++i) cons[i].value = newValue[i];
    measureReferences();
    res.ok = true;
    return res;
}

namespace {
bool inSeg(const Geometry& g, V2 p) {
    double dx = g.v[2] - g.v[0], dy = g.v[3] - g.v[1], t = ((p.x - g.v[0]) * dx + (p.y - g.v[1]) * dy) / (dx * dx + dy * dy);
    return t >= -kNear && t <= 1 + kNear;
}
void lineCircle(const Geometry& l, const Geometry& c, std::vector<V2>& out) {
    double dx = l.v[2] - l.v[0], dy = l.v[3] - l.v[1], fx = l.v[0] - c.v[0], fy = l.v[1] - c.v[1];
    double A = dx * dx + dy * dy, B = 2 * (fx * dx + fy * dy), C = fx * fx + fy * fy - c.v[2] * c.v[2], D = B * B - 4 * A * C;
    if (A == 0) return;
    if (std::fabs(D) < 8 * A * c.v[2] * kNear) D = 0;   // The line touches the circle at one point.
    if (D < 0) return;
    for (double s : {-1.0, 1.0}) {
        if (D == 0 && s > 0) break;
        double t = (-B + s * std::sqrt(D)) / (2 * A); V2 p{l.v[0] + t * dx, l.v[1] + t * dy};
        if (t >= -kNear && t <= 1 + kNear && onArc(c, p)) out.push_back(p);
    }
}
// A spline or an ellipse with a parameter from 0 to end
struct Path {
    std::function<V2(double)> at, d1; double end = 0; std::vector<double> steps; bool loop = false;
    explicit Path(const Geometry& g) {
        if (g.type == Geo::Ellipse) { Oval o(g); at = [o](double t) { return o.at(o.from + t); }; d1 = [o](double t) { return o.d1(o.from + t); }; end = o.span; loop = o.full(); for (int i = 0; i <= 96; ++i) steps.push_back(end * i / 96); }
        else if (SplineCurve c(g); c.ok()) { end = c.end(); steps = c.steps(16); at = [c](double t) { return c.at(t); }; d1 = [c](double t) { return c.d1(t); }; }
    }
    double limit(double t) const { return loop ? t : std::clamp(t, 0.0, end); }
};
// Finds the common points of a spline or an ellipse and a different curve.
void pathCross(const Geometry& s, const Geometry& o, std::vector<V2>& out) {
    Path c(s); if (!c.at) return;
    auto add = [&](V2 p) { for (V2 q : out) if (dist(p, q) < 1e-6) return; out.push_back(p); };
    const auto& u = c.steps;
    if (o.type == Geo::Spline || o.type == Geo::Ellipse) {
        Path d(o); if (!d.at) return;
        const auto& w = d.steps; std::vector<V2> P, Q; for (double x : u) P.push_back(c.at(x)); for (double x : w) Q.push_back(d.at(x));
        for (size_t i = 0; i + 1 < P.size(); ++i) for (size_t j = 0; j + 1 < Q.size(); ++j) {
            V2 a = P[i], b = P[i + 1], e = Q[j], f = Q[j + 1]; double r = 0.1 * (dist(a, b) + dist(e, f));
            if (std::min(a.x, b.x) > std::max(e.x, f.x) + r || std::max(a.x, b.x) < std::min(e.x, f.x) - r || std::min(a.y, b.y) > std::max(e.y, f.y) + r || std::max(a.y, b.y) < std::min(e.y, f.y) - r) continue;
            double x = (u[i] + u[i + 1]) / 2, y = (w[j] + w[j + 1]) / 2;   // Newton steps from the middle of the two parts.
            for (int k = 0; k < 20; ++k) {
                V2 p = c.at(x), q = d.at(y), m = c.d1(x), n = d.d1(y); double D = m.y * n.x - m.x * n.y; if (std::fabs(D) < 1e-12) break;
                double rx = q.x - p.x, ry = q.y - p.y; x = c.limit(x + (ry * n.x - rx * n.y) / D); y = d.limit(y + (m.x * ry - m.y * rx) / D);
            }
            if (dist(c.at(x), d.at(y)) < 1e-7) add(c.at(x));
        }
        return;
    }
    auto f = [&](double x) {   // The distance to the line or to the circle, with a sign
        V2 p = c.at(x); if (o.type != Geo::Line) return dist(p, {o.v[0], o.v[1]}) - o.v[2];
        double dx = o.v[2] - o.v[0], dy = o.v[3] - o.v[1]; return (dx * (p.y - o.v[1]) - dy * (p.x - o.v[0])) / std::hypot(dx, dy);
    };
    auto test = [&](double x) {
        V2 p = c.at(x); bool on = o.type == Geo::Line ? inSeg(o, p) : onArc(o, p);
        if (on || (o.type != Geo::Circle && std::min(dist(p, o.at(Start)), dist(p, o.at(End))) < 1e-6)) add(p);
    };
    for (size_t i = 0; i < u.size(); ++i) {
        double a = u[i], fa = f(a); if (std::fabs(fa) < 1e-7) { test(a); continue; }
        if (i + 1 == u.size()) break;
        double b = u[i + 1], fb = f(b); if (std::fabs(fb) < 1e-7 || (fa > 0) == (fb > 0)) continue;
        for (int k = 0; k < 60; ++k) { double m = (a + b) / 2; ((f(m) > 0) == (fa > 0) ? a : b) = m; }
        test((a + b) / 2);
    }
}
void intersect(const Geometry& a, const Geometry& b, std::vector<V2>& out) {
    if (a.type == Geo::Point || b.type == Geo::Point) return;
    if (a.type == Geo::Spline || a.type == Geo::Ellipse) return pathCross(a, b, out);
    if (b.type == Geo::Spline || b.type == Geo::Ellipse) return pathCross(b, a, out);
    if (a.type == Geo::Line && b.type == Geo::Line) {
        double ax = a.v[2] - a.v[0], ay = a.v[3] - a.v[1], bx = b.v[2] - b.v[0], by = b.v[3] - b.v[1], d = ax * by - ay * bx;
        if (std::fabs(d) < 1e-12) return;
        double t = ((b.v[0] - a.v[0]) * by - (b.v[1] - a.v[1]) * bx) / d;
        V2 p{a.v[0] + t * ax, a.v[1] + t * ay};
        if (t >= -kNear && t <= 1 + kNear && inSeg(b, p)) out.push_back(p);
    } else if (a.type == Geo::Line) lineCircle(a, b, out);
    else if (b.type == Geo::Line) lineCircle(b, a, out);
    else {
        double d = std::hypot(b.v[0] - a.v[0], b.v[1] - a.v[1]), r = a.v[2], s = b.v[2];
        if (d < 1e-9 || d > r + s + kNear || d < std::fabs(r - s) - kNear) return;
        double x = (d * d + r * r - s * s) / (2 * d), h = std::sqrt(std::max(0.0, r * r - x * x));
        if (std::fabs(r * r - x * x) < 2 * r * kNear) h = 0;   // The circles touch at one point.
        double ux = (b.v[0] - a.v[0]) / d, uy = (b.v[1] - a.v[1]) / d;
        for (double k : {-h, h}) { V2 p{a.v[0] + x * ux - k * uy, a.v[1] + x * uy + k * ux}; if (onArc(a, p) && onArc(b, p)) out.push_back(p); if (h == 0) break; }
    }
}
}
std::vector<SnapHit> Sketch::snap(V2 p, double radius, int mask, double grid, const V2* anchor, const std::vector<const Geometry*>* only) const {
    std::vector<const Geometry*> all; if (!only) for (auto& g : geos) all.push_back(&g);
    const auto& list = only ? *only : all;
    std::vector<SnapHit> hits;
    auto add = [&](int kind, V2 q, Ref r, int geo2 = 0) {
        double d = dist(p, q);
        if (!(mask & kind) || d > radius) return;
        for (auto& h : hits) if (dist(h.p, q) < 1e-7) return;  // The first kind at one location wins.
        hits.push_back({kind, q, r, d, geo2});
    };
    add(SnapPoint, {0, 0}, {kAxisX, Start});
    for (auto* item : list) {
        const Geometry& g = *item;
        if (g.type == Geo::Point) add(SnapPoint, g.at(Start), {g.id, Start});
        if (g.type == Geo::Line || g.type == Geo::Arc) { add(SnapPoint, g.at(Start), {g.id, Start}); add(SnapPoint, g.at(End), {g.id, End}); }
        if (g.part()) for (int e : {Knot + 0, Knot + 1}) add(SnapPoint, g.at(e), {g.id, e});
        if (g.type == Geo::Ellipse) for (int e : {Start, End}) add(SnapPoint, g.at(e), {g.id, e});
        if (g.type == Geo::Spline) for (size_t i = 0; i < g.pts.size(); ++i) add(SnapPoint, g.pts[i], {g.id, i == 0 ? Start : i + 1 == g.pts.size() ? End : Knot + (int)i});
    }
    for (auto* item : list) {
        const Geometry& g = *item;
        if (g.type == Geo::Circle || g.type == Geo::Arc || g.type == Geo::Ellipse) add(SnapCenter, g.at(Center), {g.id, Center});
        if (g.type == Geo::Line) add(SnapMid, g.at(Center), {g.id, Edge});
        if (g.type == Geo::Arc) { double m = g.v[3] + norm2pi(g.v[4] - g.v[3]) / 2; add(SnapMid, {g.v[0] + g.v[2] * std::cos(m), g.v[1] + g.v[2] * std::sin(m)}, {g.id, Edge}); }
    }
    // A long sketch has many pairs. Test only the curves that are near p.
    std::vector<std::pair<const Geometry*, V2>> close;
    for (auto* item : list) {
        const Geometry& g = *item;
        if (g.type == Geo::Point) continue;
        V2 q;
        if (g.type == Geo::Spline) { SplineCurve c(g); if (!c.ok()) continue; q = c.at(c.nearest(p)); }
        else if (g.type == Geo::Ellipse) { Oval o(g); q = o.at(o.nearest(p)); }
        else if (g.type == Geo::Line) {
            double dx = g.v[2] - g.v[0], dy = g.v[3] - g.v[1], t = ((p.x - g.v[0]) * dx + (p.y - g.v[1]) * dy) / (dx * dx + dy * dy);
            t = std::clamp(t, 0.0, 1.0); q = {g.v[0] + t * dx, g.v[1] + t * dy};
        } else {
            double d = dist(p, {g.v[0], g.v[1]}); if (d < 1e-9) continue;
            q = {g.v[0] + (p.x - g.v[0]) * g.v[2] / d, g.v[1] + (p.y - g.v[1]) * g.v[2] / d};
            if (!onArc(g, q)) q = dist(p, g.at(Start)) < dist(p, g.at(End)) ? g.at(Start) : g.at(End);
        }
        if (dist(p, q) <= radius) close.push_back({&g, q});
    }
    for (size_t i = 0; i < close.size(); ++i) for (size_t j = i + 1; j < close.size(); ++j) {
        std::vector<V2> x; intersect(*close[i].first, *close[j].first, x);
        for (V2 q : x) add(SnapIntersection, q, {close[i].first->id, Edge}, close[j].first->id);
    }
    for (auto& [g, q] : close) {
        if (g->type == Geo::Ellipse) for (int i = 0; i < 4; ++i) if (Oval o(*g); o.on(i * kPi / 2)) add(SnapQuadrant, o.at(i * kPi / 2), {g->id, Edge});
        if (g->type != Geo::Circle && g->type != Geo::Arc) continue;
        for (int i = 0; i < 4; ++i) { V2 k{g->v[0] + g->v[2] * std::cos(i * kPi / 2), g->v[1] + g->v[2] * std::sin(i * kPi / 2)}; if (onArc(*g, k)) add(SnapQuadrant, k, {g->id, Edge}); }
    }
    if (anchor) for (auto& [g, q] : close) {
        if (g->type == Geo::Spline) continue;
        if (g->type == Geo::Ellipse) {
            Oval o(*g); V2 l = o.local(*anchor); double d = std::hypot(l.x, l.y), b = std::atan2(l.y, l.x);
            if (d > 1 + 1e-9) for (double s : {-1.0, 1.0}) if (const double t = b + s * std::acos(1 / d); o.on(t)) add(SnapTangent, o.at(t), {g->id, Edge});
            continue;
        }
        if (g->type == Geo::Line) {
            double dx = g->v[2] - g->v[0], dy = g->v[3] - g->v[1], t = ((anchor->x - g->v[0]) * dx + (anchor->y - g->v[1]) * dy) / (dx * dx + dy * dy);
            V2 f{g->v[0] + t * dx, g->v[1] + t * dy};
            if (t >= 0 && t <= 1 && dist(f, *anchor) > 1e-7) add(SnapPerpendicular, f, {g->id, Edge});
        } else {
            double d = dist(*anchor, {g->v[0], g->v[1]}), r = g->v[2], b = std::atan2(anchor->y - g->v[1], anchor->x - g->v[0]);
            if (d > r + 1e-9) for (double s : {-1.0, 1.0}) {
                double a = b + s * std::acos(r / d); V2 t{g->v[0] + r * std::cos(a), g->v[1] + r * std::sin(a)};
                if (onArc(*g, t)) add(SnapTangent, t, {g->id, Edge});
            }
        }
    }
    for (auto& [g, q] : close) add(SnapOnCurve, q, {g->id, Edge});
    add(SnapOnCurve, {p.x, 0}, {kAxisX, Edge}); add(SnapOnCurve, {0, p.y}, {kAxisY, Edge});
    if (grid > 0) add(SnapGrid, {std::round(p.x / grid) * grid, std::round(p.y / grid) * grid}, {});
    // Exact points come before curve and grid snaps. In each group the nearest is first.
    auto rank = [](int k) { return k == SnapGrid ? 2 : k == SnapOnCurve ? 1 : 0; };
    std::stable_sort(hits.begin(), hits.end(), [&](auto& a, auto& b) { return rank(a.kind) != rank(b.kind) ? rank(a.kind) < rank(b.kind) : a.dist < b.dist; });
    return hits;
}
}

namespace vrcad {
int Sketch::addEllipse(V2 c, V2 a, double b) { return dist(c, a) < 1e-6 || std::fabs(b) < 1e-6 ? 0 : put(*this, Geo::Ellipse, {c.x, c.y, a.x, a.y, b}); }
int Sketch::addSpline(const std::vector<V2>& pts) {
    std::vector<V2> q;
    for (V2 p : pts) if (q.empty() || dist(q.back(), p) > 1e-3) q.push_back(p);
    if (q.size() < 2) return 0;
    int id = put(*this, Geo::Spline, {}); geos.back().pts = q; return id;
}
std::vector<int> Sketch::addPolygon(V2 c, V2 k, int n) {
    double r = dist(c, k), a = std::atan2(k.y - c.y, k.x - c.x);
    if (n < 3 || n > 64 || r < 1e-6) return {};
    std::vector<int> id;
    auto pt = [&](int i) { double t = a + 2 * kPi * i / n; return V2{c.x + r * std::cos(t), c.y + r * std::sin(t)}; };
    for (int i = 0; i < n; ++i) id.push_back(addLine(pt(i), pt((i + 1) % n)));
    int circle = addCircle(c, r); geo(circle)->construction = true;
    for (int i = 0; i < n; ++i) {
        addConstraint(Con::Coincident, {id[i], End}, {id[(i + 1) % n], Start});
        addConstraint(Con::PointOnObject, {id[i], Start}, {circle, Edge});
        if (i) addConstraint(Con::Equal, {id[0], Edge}, {id[i], Edge});
    }
    id.push_back(circle);
    return id;
}
std::vector<int> Sketch::addRect3(V2 a, V2 b, V2 q) {
    const double n = dist(a, b); if (n < 1e-6) return {};
    const V2 u{(b.x - a.x) / n, (b.y - a.y) / n}; const double w = u.x * (q.y - a.y) - u.y * (q.x - a.x); if (std::fabs(w) < 1e-6) return {};
    const V2 d{-u.y * w, u.x * w}, p[4] = {a, b, {b.x + d.x, b.y + d.y}, {a.x + d.x, a.y + d.y}};
    std::vector<int> id; for (int i = 0; i < 4; ++i) id.push_back(addLine(p[i], p[(i + 1) % 4]));
    for (int i = 0; i < 4; ++i) addConstraint(Con::Coincident, {id[i], End}, {id[(i + 1) % 4], Start});
    for (int i = 0; i < 3; ++i) addConstraint(Con::Perpendicular, {id[i], Edge}, {id[i + 1], Edge});
    return id;
}
std::vector<int> Sketch::addArcSlot(V2 c, V2 p, V2 q, double r) {
    const double R = dist(c, p); if (R < 1e-6 || r < 1e-6 || r > R - 1e-6 || dist(c, q) < 1e-6) return {};
    const double a = std::atan2(p.y - c.y, p.x - c.x); double s = norm2pi(std::atan2(q.y - c.y, q.x - c.x) - a);
    if (s * R < 1e-6 || 2 * kPi - s < 1e-9 || (s > kPi && 2 * R * std::sin(s / 2) < 2 * r + 1e-6)) return {};   // The two ends touch.
    const double b = a + s; const V2 e{c.x + R * std::cos(b), c.y + R * std::sin(b)};
    const int out = addArc(c, R + r, a, b), cap = addArc(e, r, b, b + kPi), in = addArc(c, R - r, a, b), first = addArc(p, r, a + kPi, a + 2 * kPi);
    addConstraint(Con::Tangent, {out, End}, {cap, Start}); addConstraint(Con::Tangent, {cap, End}, {in, End});
    addConstraint(Con::Tangent, {in, Start}, {first, Start}); addConstraint(Con::Tangent, {first, End}, {out, Start});
    addConstraint(Con::Coincident, {in, Center}, {out, Center});
    return {out, cap, in, first};
}
namespace {
// Position numbers of a spline with n points
int knotOf(int pos, int n) { return pos == Start ? 0 : pos == End ? n - 1 : pos >= Knot ? pos - Knot : -1; }
int posOf(int i, int n) { return i == 0 ? Start : i == n - 1 ? End : Knot + i; }
}
// Gives new position numbers to the constraints of a spline. "to" gives the new number of a point, or -1 if the point is gone.
static void renumber(Sketch& s, int id, int was, int n, const std::function<int(int)>& to) {
    std::erase_if(s.cons, [&](Constraint& k) {
        for (Ref* r : {&k.a, &k.b, &k.c}) if (r->geo == id && r->pos != Edge) {
            const int i = knotOf(r->pos, was); if (i < 0) continue;
            const int j = to(i); if (j < 0) return true;
            r->pos = posOf(j, n); if (k.type == Con::Tangent && r->pos >= Knot) return true;   // Only an end has a direction.
        }
        return false;
    });
}
static std::vector<int> family(const Sketch& s, int id) {
    std::vector<int> v{id}; for (size_t i = 0; i < v.size(); ++i) for (int k : s.copiesOf(v[i])) if (!std::count(v.begin(), v.end(), k)) v.push_back(k);
    return v;
}
std::string Sketch::addKnot(int id, V2 p) {
    const Geometry* g = geo(id); if (!g || g->type != Geo::Spline) return "Select a spline";
    const SplineCurve c(*g); if (!c.ok()) return "The spline is not correct";
    const double u = c.nearest(p, false, 64); const int n = (int)g->pts.size(), at = (int)(std::upper_bound(c.t.begin(), c.t.end(), u) - c.t.begin()); if (at < 1 || at >= n) return "Use a different position on the curve";
    const auto all = family(*this, id); const size_t old = cons.size();
    for (int i : all) if (geo(i)->extBody) return "This spline follows an edge of the solid, so its points cannot change";
    if (dist(c.at(u), g->pts[at - 1]) < 1e-3 || dist(c.at(u), g->pts[at]) < 1e-3) return "There is a point at this position already";
    for (int i : all) {
        Geometry& k = *geo(i); if (k.type != Geo::Spline || (int)k.pts.size() != n) continue;
        const SplineCurve o(k); if (!o.ok()) return "The spline is not correct"; const double part = (u - c.t[at - 1]) / (c.t[at] - c.t[at - 1]), v = o.t[at - 1] + part * (o.t[at] - o.t[at - 1]); const V2 q = o.at(v);
        // The parameters of the curve stay, so the curve stays.
        if (k.pace.empty()) k.pace.assign(n - 1, 1.0);
        k.pace[at - 1] = (v - o.t[at - 1]) / dist(q, k.pts[at - 1]); k.pace.insert(k.pace.begin() + at, (o.t[at] - v) / dist(q, k.pts[at]));
        k.pts.insert(k.pts.begin() + at, q);
        renumber(*this, i, n, n + 1, [&](int j) { return j < at ? j : j + 1; });
    }
    std::set<std::pair<int, int>> done;
    for (size_t j = 0; j < old && j < cons.size(); ++j) {   // The new point of a copy follows the new point of the first spline.
        Constraint k = cons[j]; const bool copy = k.type == Con::Rotated || k.type == Con::Shifted || (k.type == Con::Symmetric && k.c.pos == Edge);
        if (!copy || k.a.pos == Edge || k.b.pos == Edge || knotOf(k.a.pos, n + 1) != knotOf(k.b.pos, n + 1) || !std::count(all.begin(), all.end(), k.a.geo) || !std::count(all.begin(), all.end(), k.b.geo) || !done.insert({k.a.geo, k.b.geo}).second) continue;
        k.id = nextId++; k.a.pos = k.b.pos = Knot + at; cons.push_back(k);
    }
    return "";
}
std::string Sketch::removeKnot(int id, int pos) {
    const Geometry* g = geo(id); if (!g || g->type != Geo::Spline) return "Select a point of a spline";
    const int n = (int)g->pts.size(), at = knotOf(pos, n); if (at < 0 || at >= n) return "Select a point of a spline";
    const bool ring = g->ring; if (n <= (ring ? 4 : 2)) return ring ? "A closed spline needs 3 points" : "A spline needs 2 points";
    const auto all = family(*this, id); for (int i : all) if (geo(i)->extBody) return "This spline follows an edge of the solid, so its points cannot change";
    for (int i : all) {
        Geometry& k = *geo(i); if (k.type != Geo::Spline || (int)k.pts.size() != n) continue;
        const bool end = at == 0 || at == n - 1; const std::vector<V2> p = k.pts;
        if (end && ring) {   // The next point becomes the start and the end.
            k.pts.erase(k.pts.begin()); k.pts.back() = k.pts[0]; k.tan[0] = k.tan[1] = {};
            if (!k.pace.empty()) k.pace.erase(k.pace.begin());
            renumber(*this, i, n, n - 1, [&](int j) { return j == 0 || j == n - 1 ? -1 : j - 1; });
            addConstraint(Con::Coincident, {i, Start}, {i, End});
        } else {
            k.pts.erase(k.pts.begin() + at); if (end) k.tan[at ? 1 : 0] = {};
            if (!k.pace.empty()) {
                if (!end) {   // One part gets the parameters of the two parts.
                    const double t = k.pace[at - 1] * dist(p[at - 1], p[at]) + k.pace[at] * dist(p[at], p[at + 1]), d = dist(p[at - 1], p[at + 1]);
                    k.pace[at - 1] = d > 1e-6 ? std::clamp(t / d, 0.1, 10.0) : 1;
                }
                k.pace.erase(k.pace.begin() + std::min<size_t>(at, k.pace.size() - 1));
            }
            renumber(*this, i, n, n - 1, [&](int j) { return j == at ? -1 : j > at ? j - 1 : j; });
        }
        for (size_t j = 1; j < k.pts.size(); ++j) if (dist(k.pts[j], k.pts[j - 1]) < 1e-6) return "Two points of the spline would have the same position";
    }
    return "";
}
bool Sketch::turnRing(int id, int m) {
    Geometry* g = geo(id); if (!g || !g->ring || g->tan[0].x != 0 || g->tan[0].y != 0 || g->tan[1].x != 0 || g->tan[1].y != 0) return false;
    const int n = (int)g->pts.size(), N = n - 1; if (m <= 0 || m >= N) return m == 0 || m == N;
    std::vector<V2> p; for (int i = 0; i <= N; ++i) p.push_back(g->pts[(i + m) % N]);
    if (!g->pace.empty()) std::rotate(g->pace.begin(), g->pace.begin() + m, g->pace.end());
    g->pts = p; std::erase_if(cons, [&](const Constraint& k) { return k.type == Con::Coincident && k.a.geo == id && k.b.geo == id && knotOf(k.a.pos, n) % N == 0 && knotOf(k.b.pos, n) % N == 0; });
    renumber(*this, id, n, n, [&](int j) { return (j % N - m + N) % N; });
    addConstraint(Con::Coincident, {id, Start}, {id, End}); return true;
}
std::vector<int> Sketch::addSlot(V2 a, V2 b, double r) {
    double d = dist(a, b);
    if (d < 1e-6 || r < 1e-6) return {};
    double t = std::atan2(b.y - a.y, b.x - a.x), nx = -std::sin(t) * r, ny = std::cos(t) * r;
    int l1 = addLine({a.x - nx, a.y - ny}, {b.x - nx, b.y - ny}), a1 = addArc(b, r, t - kPi / 2, t + kPi / 2);
    int l2 = addLine({b.x + nx, b.y + ny}, {a.x + nx, a.y + ny}), a2 = addArc(a, r, t + kPi / 2, t + 3 * kPi / 2);
    addConstraint(Con::Tangent, {l1, End}, {a1, Start}); addConstraint(Con::Tangent, {a1, End}, {l2, Start});
    addConstraint(Con::Tangent, {l2, End}, {a2, Start}); addConstraint(Con::Tangent, {a2, End}, {l1, Start});
    addConstraint(Con::Equal, {a1, Edge}, {a2, Edge});
    return {l1, a1, l2, a2};
}
namespace {
// A line or an arc that ends at a corner. The parameter t is the distance from the corner. For an arc, it is an angle.
struct Side {
    bool line; int end; V2 k, u, c; double r = 0, from = 0, len;
    Side(const Geometry& g, int e) : line(g.type == Geo::Line), end(e), k(g.at(e)) {
        if (line) { const V2 p = g.at(3 - e); len = std::max(dist(k, p), 1e-12); u = {(p.x - k.x) / len, (p.y - k.y) / len}; }
        else { c = {g.v[0], g.v[1]}; r = g.v[2]; from = g.v[e == Start ? 3 : 4]; len = g.v[4] - g.v[3]; u = away(k); }
    }
    double turn() const { return end == Start ? 1 : -1; }
    V2 away(V2 p) const { return line ? u : V2{-(p.y - c.y) / r * turn(), (p.x - c.x) / r * turn()}; }   // The direction from the corner at the point p
    double param(V2 p) const { return line ? (p.x - k.x) * u.x + (p.y - k.y) * u.y : norm2pi((std::atan2(p.y - c.y, p.x - c.x) - from) * turn()); }
    V2 at(double t) const { return line ? V2{k.x + u.x * t, k.y + u.y * t} : V2{c.x + r * std::cos(from + t * turn()), c.y + r * std::sin(from + t * turn())}; }
    bool in(double t) const { const double e = line ? 1e-6 : 1e-6 / r; return t > e && t < len - e; }
    void cut(Geometry& g, double t) const { const V2 p = at(t); if (line) { g.v[end == Start ? 0 : 2] = p.x; g.v[end == Start ? 1 : 3] = p.y; } else g.v[end == Start ? 3 : 4] += t * turn(); }
};
// The points that have the distance r from the two curves
std::vector<V2> centers(const Side& a, const Side& b, double r) {
    std::vector<V2> out;
    for (double i : {-r, r}) for (double j : {-r, r}) {
        if ((!a.line && a.r + i < 1e-9) || (!b.line && b.r + j < 1e-9)) continue;
        auto on = [](const Side& s, double d) { return V2{s.k.x - s.u.y * d, s.k.y + s.u.x * d}; };
        if (a.line && b.line) {
            const V2 p = on(a, i), q = on(b, j); const double n = a.u.x * b.u.y - a.u.y * b.u.x; if (std::abs(n) < 1e-9) continue;
            const double t = ((q.x - p.x) * b.u.y - (q.y - p.y) * b.u.x) / n; out.push_back({p.x + a.u.x * t, p.y + a.u.y * t});
        } else if (a.line || b.line) {
            const Side &l = a.line ? a : b, &c = a.line ? b : a; const V2 p = on(l, a.line ? i : j); const double R = c.r + (a.line ? j : i);
            const double t = (c.c.x - p.x) * l.u.x + (c.c.y - p.y) * l.u.y; const V2 f{p.x + l.u.x * t, p.y + l.u.y * t}; const double h = R * R - dist(f, c.c) * dist(f, c.c); if (h < 0) continue;
            for (double e : {-std::sqrt(h), std::sqrt(h)}) out.push_back({f.x + l.u.x * e, f.y + l.u.y * e});
        } else {
            const double R = a.r + i, S = b.r + j, d = dist(a.c, b.c); if (d < 1e-9) continue;
            const double t = (d * d + R * R - S * S) / (2 * d), h = R * R - t * t; if (h < 0) continue;
            const V2 n{(b.c.x - a.c.x) / d, (b.c.y - a.c.y) / d}; for (double e : {-std::sqrt(h), std::sqrt(h)}) out.push_back({a.c.x + n.x * t - n.y * e, a.c.y + n.y * t + n.x * e});
        }
    }
    return out;
}
}
int Sketch::addFillet(int ia, int ib, double r, const std::string& text, int* cut, const V2* place) {
    Geometry *a = geo(ia), *b = geo(ib);
    auto usable = [](const Geometry* g) { return g && ((g->type == Geo::Line && g->outline.empty()) || g->type == Geo::Arc); };
    if (!usable(a) || !usable(b) || ia == ib || r < 1e-6) return 0;
    for (auto& c : cons) if (c.type == Con::Rotated || c.type == Con::Shifted) for (const Geometry* g : {a, b}) if (g->type == Geo::Arc && (c.a.geo == g->id || c.b.geo == g->id)) return 0;   // The copy must have the same arc.
    int ea = 0, eb = 0;
    for (int i : {Start, End}) for (int j : {Start, End}) if (dist(a->at(i), b->at(j)) < 1e-5 && (!place || dist(*place, a->at(i)) < 1e-5)) { ea = i; eb = j; }
    if (!ea) return 0;
    const Side sa(*a, ea), sb(*b, eb); const V2 k = sa.k, pa = a->at(3 - ea), pb = b->at(3 - eb);
    if (std::abs(sa.u.x * sb.u.y - sa.u.y * sb.u.x) < 1e-3 && (sa.line == sb.line || sa.u.x * sb.u.x + sa.u.y * sb.u.y < 0)) return 0;   // No corner
    double qa = 0, qb = 0; V2 o{}; bool fwd = true, found = false;   // qa, qb: the new ends. fwd: the new arc goes from curve a to curve b.
    if (cut) {
        auto chord = [&](const Side& s) { return s.line ? r : r < 2 * s.r ? 2 * std::asin(r / 2 / s.r) : 1e9; };
        qa = chord(sa); qb = chord(sb); found = sa.in(qa) && sb.in(qb) && dist(sa.at(qa), sb.at(qb)) > 1e-6;
    } else for (V2 c : centers(sa, sb, r)) {
        double t[2]; int side[2], n = 0;
        for (const Side* s : {&sa, &sb}) {
            t[n] = s->param(s->line || dist(c, s->c) < 1e-9 ? c : V2{s->c.x + (c.x - s->c.x) / dist(c, s->c) * s->r, s->c.y + (c.y - s->c.y) / dist(c, s->c) * s->r});
            const V2 f = s->at(t[n]), d = s->away(f); side[n] = (f.x - c.x) * d.y - (f.y - c.y) * d.x > 0 ? 1 : -1; ++n;
        }
        if (!sa.in(t[0]) || !sb.in(t[1]) || side[0] == side[1]) continue;   // The new arc arrives on curve a and goes away on curve b.
        if (found && dist(k, sa.at(t[0])) + dist(k, sb.at(t[1])) >= dist(k, sa.at(qa)) + dist(k, sb.at(qb))) continue;
        qa = t[0]; qb = t[1]; o = c; fwd = side[1] > 0; found = true;
    }
    if (!found) return 0;
    const V2 ta = sa.at(qa), tb = sb.at(qb);
    // The ends of the lines go away from the corner. Thus a point stays there. It gets the constraints of the corner and the lengths of the lines.
    const int corner = addPoint(k); geo(corner)->construction = true;
    const Ref K{corner, Start};
    int guide[2] = {0, 0};   // "equal" and the copies of a round pattern need a line: a guide line with the old length.
    auto isEnd = [&](Ref q) { return (q.geo == ia && q.pos == ea) || (q.geo == ib && q.pos == eb); };
    const std::vector<Constraint> old = std::move(cons); cons.clear();
    std::vector<Constraint> later;
    for (Constraint c : old) {
        const Geometry *ga = geo(c.a.geo), *gb = geo(c.b.geo);
        const bool ends = isEnd(c.a) || isEnd(c.b) || isEnd(c.c);
        if (ends) {
            if (c.type == Con::Lock && ga->extBody) continue;                       // The projected edge holds the corner.
            if (isEnd(c.a) && isEnd(c.b)) continue;
            auto onEither = [&](Ref q) { return q.pos == Edge && (q.geo == ia || q.geo == ib); };
            if (c.type == Con::PointOnObject && (onEither(c.a) || onEither(c.b))) continue;
            if (c.type == Con::Tangent) { if (!isEnd(c.a)) std::swap(c.a, c.b); c.type = c.b.pos == Edge ? Con::PointOnObject : Con::Coincident; }   // A point has no direction.
            for (Ref* q : {&c.a, &c.b, &c.c}) if (isEnd(*q)) *q = K;
        } else if (!c.b.geo && c.a.pos == Edge && (c.a.geo == ia || c.a.geo == ib) && (c.type == Con::Distance || c.type == Con::DistanceX || c.type == Con::DistanceY)) {
            const int id = c.a.geo, e = id == ia ? ea : eb; const Ref far{id, 3 - e};
            c.a = e == Start ? K : far; c.b = e == Start ? far : K;
        } else if (ofArc(c.type) && (c.a.geo == ia || c.a.geo == ib)) continue;   // The arc becomes shorter.
        else if ((c.type == Con::Equal || c.type == Con::Rotated || c.type == Con::Shifted) && ga && gb && ga->type == Geo::Line) {
            for (Ref* q : {&c.a, &c.b}) for (int i : {0, 1}) if (q->geo == (i ? ib : ia)) {
                if (!guide[i]) {
                    const int id = q->geo, e = i ? eb : ea; const Ref far{id, 3 - e}; const V2 f = i ? pb : pa;
                    guide[i] = e == Start ? addLine(k, f) : addLine(f, k); geo(guide[i])->construction = true;
                    for (auto [m, n] : {std::pair{Ref{guide[i], e}, K}, {Ref{guide[i], 3 - e}, far}}) { Constraint j; j.id = nextId++; j.type = Con::Coincident; j.a = m; j.b = n; later.push_back(j); }
                }
                q->geo = guide[i]; break;
            }
        }
        cons.push_back(c);
    }
    cons.insert(cons.end(), later.begin(), later.end());
    for (int id : {ia, ib}) addConstraint(Con::PointOnObject, K, {id, Edge});
    auto set = [&](int id, const Side& s, double t) { Geometry* g = geo(id); s.cut(*g, t); if (g->extBody) { g->cut |= s.end; lockEdge(id); } };
    for (Geometry* g : {geo(ia), geo(ib)}) if (g->type == Geo::Line && g->extBody && !g->cut) g->pts = {g->at(Start), g->at(End)};
    set(ia, sa, qa); set(ib, sb, qb);
    char n[40]; std::snprintf(n, sizeof n, "%.12g", r);
    const std::string size = text.empty() ? n : text;
    if (cut) {   // Two guide lines go from the corner to the ends of the new line. They have the same length.
        const int id = addLine(ta, tb), ga = addLine(k, ta), gb = addLine(k, tb);
        for (int g : {ga, gb}) { geo(g)->construction = true; addConstraint(Con::Coincident, {g, Start}, K); }
        for (auto [p, g, i] : {std::tuple{Ref{ia, ea}, ga, Start}, {Ref{ib, eb}, gb, End}}) { addConstraint(Con::Coincident, p, {id, i}); addConstraint(Con::Coincident, {g, End}, p); }
        addConstraint(Con::Equal, {ga, Edge}, {gb, Edge});
        addConstraint(Con::Distance, {ga, Edge}, {}, {}, size);
        *cut = ga;
        return id;
    }
    double aa = std::atan2(ta.y - o.y, ta.x - o.x), ab = std::atan2(tb.y - o.y, tb.x - o.x);
    int id = fwd ? addArc(o, r, aa, ab) : addArc(o, r, ab, aa);
    addConstraint(Con::Tangent, {ia, ea}, {id, fwd ? Start : End});
    addConstraint(Con::Tangent, {ib, eb}, {id, fwd ? End : Start});
    addConstraint(Con::Radius, {id, Edge}, {}, {}, size);
    return id;
}
std::vector<int> Sketch::addCorners(const std::vector<int>& lines, const std::vector<Ref>& points, double r, const std::string& text, bool cut) {
    struct Corner { V2 p; std::vector<int> lines; bool all; };   // lines: also arcs. all: find them in the full sketch.
    std::vector<Corner> found;
    auto at = [&](V2 p) { return std::find_if(found.begin(), found.end(), [&](const Corner& c) { return dist(c.p, p) < 1e-5; }); };
    for (Ref q : points) if (const Geometry* g = geo(q.geo); g || q.geo < 0) { const V2 p = g ? g->at(q.pos) : V2{0, 0}; if (at(p) == found.end()) found.push_back({p, {}, true}); }
    for (int id : lines) if (const Geometry* g = geo(id); g && (g->type == Geo::Line || g->type == Geo::Arc)) for (int e : {Start, End}) if (at(g->at(e)) == found.end()) found.push_back({g->at(e), {}, false});
    for (auto& g : geos) if ((g.type == Geo::Line && g.outline.empty()) || g.type == Geo::Arc) for (int e : {Start, End})
        if (auto c = at(g.at(e)); c != found.end() && (c->all || std::count(lines.begin(), lines.end(), g.id))) c->lines.push_back(g.id);
    std::vector<int> out; int first = 0;
    for (auto& c : found) {
        if (c.lines.size() > 2) std::erase_if(c.lines, [&](int id) { return geo(id)->construction; });
        if (c.lines.size() < 2 && !c.all) continue;   // The free end of a chain
        if (c.lines.size() != 2) return {};
        const Geometry *ga = geo(c.lines[0]), *gb = geo(c.lines[1]); auto end = [&](const Geometry* g) { return dist(g->at(Start), c.p) < 1e-5 ? Start : End; };
        const V2 u = Side(*ga, end(ga)).u, w = Side(*gb, end(gb)).u;
        if (std::abs(u.x * w.y - u.y * w.x) < 1e-3 && u.x * w.x + u.y * w.y < 0 && !c.all && lines.size() > 2) continue;   // The curves continue smoothly, for example at a round corner.
        int guide = 0; const int id = addFillet(c.lines[0], c.lines[1], r, text, cut ? &guide : nullptr, &c.p);
        if (!id) return {};
        const int sized = cut ? guide : id;
        if (!first) first = sized;
        else {   // The same size as the first corner
            std::erase_if(cons, [&](const Constraint& k) { return k.a.geo == sized && !k.b.geo && k.a.pos == Edge && !k.reference && (k.type == Con::Radius || k.type == Con::Distance); });
            addConstraint(Con::Equal, {first, Edge}, {sized, Edge});
        }
        out.push_back(id);
    }
    return out;
}
void Sketch::lockEdge(int id) {
    Geometry* g = geo(id); if (!g || !g->extBody) return;
    cons.erase(std::remove_if(cons.begin(), cons.end(), [&](const Constraint& c) { return c.a.geo == id && !c.b.geo && !c.reference && (c.type == Con::Lock || c.type == Con::Radius); }), cons.end());
    if (g->type == Geo::Arc) addConstraint(Con::Lock, {id, Center});
    for (int e : {Start, End}) if (!(g->cut & e)) addConstraint(Con::Lock, {id, e});
    if (g->type == Geo::Arc && g->cut == 3) { char b[40]; std::snprintf(b, sizeof b, "%.12g", g->v[2]); addConstraint(Con::Radius, {id, Edge}, {}, {}, b); }
}
bool Sketch::trimSpline(const Geometry& was, V2 p) {
    Geometry o = was;
    if (o.ring && !hasDir(o.tan[0]) && !hasDir(o.tan[1])) {   // The start goes to the part that goes away.
        const SplineCurve c(o); if (!c.ok()) return false;
        const V2 q = c.at(c.nearest(p, false, 64)); const auto near = [&](V2 k) { return dist(k, q) < 2e-3; };
        if (std::none_of(o.pts.begin(), o.pts.end(), near)) addKnot(o.id, q);
        const auto& k = geo(o.id)->pts; const auto at = std::find_if(k.begin(), k.end(), near);
        if (at != k.end()) turnRing(o.id, int(at - k.begin()) % int(k.size() - 1));
        o = *geo(o.id);
    }
    SplineCurve c(o); if (!c.ok()) return false;
    std::vector<std::pair<double, int>> cut;
    for (auto& k : geos) if (k.id != o.id && !k.construction) {
        std::vector<V2> x; intersect(o, k, x);
        for (V2 q : x) if (dist(q, o.pts.front()) > 1e-5 && dist(q, o.pts.back()) > 1e-5) cut.push_back({c.nearest(q, false, 64), k.id});
    }
    std::sort(cut.begin(), cut.end());
    double u = c.nearest(p, false, 64); const std::pair<double, int>*lo = nullptr, *hi = nullptr;
    for (auto& k : cut) { if (k.first <= u) lo = &k; else if (!hi) hi = &k; }
    if (!lo && !hi) return removeGeo(o.id);
    if (o.ring && (!lo || !hi)) { if (cut.size() < 2) return removeGeo(o.id); lo = &cut.back(); hi = &cut.front(); }   // One part stays, from the first cut to the last cut.
    const bool one = o.ring && lo > hi;
    // The parts that stay. The first one keeps the id.
    struct Piece { Geometry g; double a, b; int from = 0, to = 0; };
    std::vector<Piece> keep;
    if (one) keep.push_back({{}, hi->first, lo->first});
    else if (lo) keep.push_back({{}, 0, lo->first});
    if (hi && !one) keep.push_back({{}, hi->first, c.end()});
    for (auto& k : keep) { k.g = splinePart(o, k.a, k.b, k.from, k.to); if (&k != &keep[0]) k.g.id = nextId++; }
    // Moves each constraint to the part that has its point. Removes it if the point went away.
    std::vector<Constraint> stay;
    for (auto k : cons) {
        bool good = true; const Ref old[3] = {k.a, k.b, k.c}; int i = 0;
        for (Ref* r : {&k.a, &k.b, &k.c}) {
            const Ref other = old[i ? 0 : 1]; ++i;
            if (r->geo != o.id) continue;
            bool found = false;
            if (r->pos == Edge) {
                const Geometry* g = geo(other.geo); if (!g || k.type != Con::PointOnObject) { good = false; continue; }
                double t = c.nearest(g->at(other.pos), false, 64);
                for (auto& q : keep) if (!found && t > q.a - 1e-6 && t < q.b + 1e-6) { r->geo = q.g.id; found = true; }
            } else {
                int n = (int)o.pts.size(), at = r->pos == End ? n - 1 : r->pos >= Knot ? r->pos - Knot : 0;
                for (auto& q : keep) if (!found && at >= q.from && at <= q.to) {
                    // The direction at a cut is not the direction of the constraint.
                    double t = c.t[at]; int m = (int)q.g.pts.size(), pos = Knot;
                    if (std::fabs(t - q.a) < 1e-3 * c.end() && at == q.from && dist(o.pts[at], q.g.pts[0]) < 1e-5) pos = Start;
                    else if (std::fabs(t - q.b) < 1e-3 * c.end() && at == q.to && dist(o.pts[at], q.g.pts.back()) < 1e-5) pos = End;
                    else { double best = 1e300; for (int j = 0; j < m; ++j) if (double d = dist(q.g.pts[j], o.pts[at]); d < best) { best = d; pos = Knot + j; } }
                    *r = {q.g.id, pos}; found = true;
                }
            }
            good &= found;
        }
        if (good) stay.push_back(k);
    }
    cons = std::move(stay);
    const auto l = lo ? *lo : std::pair<double, int>{}, h = hi ? *hi : std::pair<double, int>{};
    *geo(o.id) = keep[0].g; if (keep.size() > 1) geos.push_back(keep[1].g);
    auto touch = [&](int gid, int pos, int other) {   // A cut at a point of the spline can have its constraint already.
        for (auto& k : cons) if (k.type == Con::Coincident && ((k.a.geo == gid && k.a.pos == pos && k.b.geo == other) || (k.b.geo == gid && k.b.pos == pos && k.a.geo == other))) return;
        if (const Geometry* g = geo(other); g->hasEnds()) for (int e : {g->first(), g->last()}) if (dist(geo(gid)->at(pos), g->at(e)) < 1e-6) { addConstraint(Con::Coincident, {gid, pos}, {other, e}); return; }
        addConstraint(Con::PointOnObject, {gid, pos}, {other, Edge});
    };
    if (lo) connectEnd(o.id, End, l.second);
    if (hi) connectEnd(keep.back().g.id, Start, h.second);
    return true;
}
// A copy does not follow the edge of the solid. It follows the curve that it copies.
static Geometry copyOf(const Geometry& g, int id) { Geometry n = g; n.id = id; n.extBody = 0; n.ext = {}; n.corner = {}; if (n.cut) n.pts.clear(); n.cut = 0; return n; }
static Constraint wished(Con t, Ref a, Ref b, const std::string& e = "") { Constraint k; k.type = t; k.a = a; k.b = b; k.expr = e; return k; }
// Trims a curve that has copies, or a projected spline. The copies and the solid need the full curve. Thus it becomes a guide line, and
// the parts that stay are on it. The guide line gets a new id and all the constraints.
bool Sketch::trimOnGuide(int id, V2 p, Wish* wish) {
    const Sketch before = *this; const int g = nextId++, first = nextId;
    for (auto& c : cons) for (Ref* q : {&c.a, &c.b, &c.c}) if (q->geo == id) q->geo = g;
    Geometry full = *geo(id); full.id = g; full.construction = true;
    { Geometry* n = geo(id); *n = copyOf(full, id); n->construction = before.geo(id)->construction && !full.extBody; }
    geos.push_back(full);
    if (full.type == Geo::Spline) for (size_t i = 0; i < full.pts.size(); ++i) addConstraint(Con::Coincident, {id, Knot + (int)i}, {g, Knot + (int)i});
    if (!trim(id, p, wish)) { *this = before; return false; }
    if (!geo(id)) { *this = before; return removeGeo(id); }   // No other curve crosses it.
    std::vector<int> parts{id}; for (auto& k : geos) if (k.id >= first) parts.push_back(k.id);
    auto isPart = [&](int k) { return std::count(parts.begin(), parts.end(), k) > 0; };
    cons.erase(std::remove_if(cons.begin(), cons.end(), [&](const Constraint& c) { return isPart(c.a.geo) && isPart(c.b.geo) && c.a.geo != c.b.geo; }), cons.end());
    auto add = [&](Con t, Ref a, Ref b) { if (wish) wish->push_back(wished(t, a, b)); else addConstraint(t, a, b); };
    for (int k : parts) {
        const Geometry n = *geo(k); bool held = false;
        if (n.type == Geo::Arc) addConstraint(Con::Coincident, {k, Center}, {g, Center});
        if (n.part()) { sameEllipse(k, g); if (full.part()) for (int e : {Knot + 0, Knot + 1}) if (dist(n.at(e), full.at(e)) < 1e-6) addConstraint(Con::Coincident, {k, e}, {g, e}); continue; }
        for (int e : {Start, End}) {
            bool end = false; if (n.type == Geo::Spline) for (V2 q : full.pts) end |= dist(q, n.at(e)) < 1e-5;
            if (n.type != Geo::Spline && full.type != Geo::Circle && dist(n.at(e), full.at(e)) < 1e-6) { end = held = true; addConstraint(Con::Coincident, {k, e}, {g, e}); }
            if (!end && n.type != Geo::Arc) add(Con::PointOnObject, {k, e}, {g, Edge});
        }
        if (n.type == Geo::Arc && !held) add(Con::Equal, {k, Edge}, {g, Edge});
    }
    return true;
}
void Sketch::reconnect(const std::vector<int>& ids, Wish& wish) const {
    auto open = [](const Geometry& g) { return g.hasEnds(); };
    for (size_t i = 0; i < geos.size(); ++i) for (size_t j = i + 1; j < geos.size(); ++j) {
        const Geometry &a = geos[i], &b = geos[j]; if (!open(a) || !open(b) || wish.size() > 200 || !(std::count(ids.begin(), ids.end(), a.id) || std::count(ids.begin(), ids.end(), b.id))) continue;
        for (int e : {a.first(), a.last()}) for (int f : {b.first(), b.last()}) if (dist(a.at(e), b.at(f)) < 1e-6) wish.push_back(wished(Con::Coincident, {a.id, e}, {b.id, f}));
    }
}
std::vector<int> Sketch::copiesOf(int id) const {
    std::vector<int> v;
    for (auto& c : cons) if (c.type == Con::Rotated || c.type == Con::Shifted || (c.type == Con::Symmetric && c.c.pos == Edge)) for (auto [m, n] : {std::pair{c.a.geo, c.b.geo}, {c.b.geo, c.a.geo}}) if (m == id && n != id && n > 0) v.push_back(n);
    return v;
}
void Sketch::connectEnd(int gid, int pos, int other) {
    // The other curve can end here. Then connect the two ends.
    const Geometry* k = geo(other); const V2 q = geo(gid)->at(pos);
    if (k->hasEnds()) for (int e : {k->first(), k->last()}) if (dist(k->at(e), q) < 1e-6) {
        for (auto& c : cons) for (auto [m, n] : {std::pair{&c.a, &c.b}, {&c.b, &c.a}}) if (m->geo == other && m->pos == e && n->geo == gid) {
            if (n->pos == pos && (c.type == Con::Coincident || c.type == Con::Tangent)) return;
            if (n->pos == Edge && c.type == Con::Tangent) { n->pos = pos; return; }
            if (n->pos == Edge && c.type == Con::PointOnObject) { n->pos = pos; c.type = Con::Coincident; return; }
        }
        addConstraint(Con::Coincident, {gid, pos}, {other, e}); return;
    }
    addConstraint(Con::PointOnObject, {gid, pos}, {other, Edge});
}
void Sketch::freeEnd(int id, int pos, bool copies) {
    const Geometry* g = geo(id); if (!g) return;
    const bool line = g->type == Geo::Line;
    auto level = [&](Con t) { return std::any_of(cons.begin(), cons.end(), [&](const Constraint& c) { return c.type == t && c.a.geo == id && !c.b.geo; }); };
    const bool flat = level(Con::Horizontal), up = level(Con::Vertical);
    cons.erase(std::remove_if(cons.begin(), cons.end(), [&](const Constraint& c) {
        if (copies && c.type == Con::Symmetric && c.c.pos == Edge) return false;
        // The height of a horizontal line is the same at the new end.
        if (c.b.geo && c.a.geo != c.b.geo && ((c.type == Con::DistanceY && flat) || (c.type == Con::DistanceX && up))) return false;
        for (Ref r : {c.a, c.b, c.c}) if (r.geo == id && r.pos == pos) return true;
        if (c.type == Con::Equal && line) return c.a.geo == id || c.b.geo == id;   // The line has a different length now.
        return c.a.geo == id && !c.b.geo && (c.type == Con::Distance || c.type == Con::DistanceX || c.type == Con::DistanceY || ofArc(c.type));
    }), cons.end());
}
void Sketch::sameEllipse(int id, int other) {
    addConstraint(Con::Coincident, {id, Center}, {other, Center}); addConstraint(Con::Coincident, {id, Start}, {other, Start}); addConstraint(Con::Equal, {id, End}, {other, End});
}
bool Sketch::trimEllipse(const Geometry& was, V2 p) {
    const Geometry o = was; const Oval c(o); const int id = o.id;
    auto par = [&](V2 q) { return norm2pi(c.angle(q) - c.from); };
    std::vector<std::pair<double, int>> cut;
    for (auto& k : geos) if (k.id != id && !k.construction) {
        std::vector<V2> x; intersect(o, k, x);
        for (V2 q : x) if (const double t = par(q); !o.part() || (t > 1e-6 && t < c.span - 1e-6)) cut.push_back({t, k.id});
    }
    std::sort(cut.begin(), cut.end()); cut.erase(std::unique(cut.begin(), cut.end(), [](auto& a, auto& b) { return b.first - a.first < 1e-7; }), cut.end());
    if (cut.empty() || (!o.part() && cut.size() < 2)) return removeGeo(id);
    const double t = std::clamp(c.nearest(p) - c.from, 0.0, c.span); const std::pair<double, int>*lo = nullptr, *hi = nullptr;
    for (auto& k : cut) { if (k.first <= t) lo = &k; else if (!hi) hi = &k; }
    if (!o.part()) { if (!lo) lo = &cut.back(); if (!hi) hi = &cut.front(); }
    auto at = [&](const std::pair<double, int>* k) { return c.at(c.from + k->first); };
    if (!o.part()) {   // The part keeps the id, and thus the center and the axes.
        geo(id)->pts = {at(hi), at(lo)}; connectEnd(id, Knot, hi->second); connectEnd(id, Knot + 1, lo->second); return true;
    }
    if (!lo) { freeEnd(id, Knot, false); geo(id)->pts[0] = at(hi); connectEnd(id, Knot, hi->second); return true; }
    if (!hi) { freeEnd(id, Knot + 1, false); geo(id)->pts[1] = at(lo); connectEnd(id, Knot + 1, lo->second); return true; }
    // The middle goes away. The end becomes a new curve and gets the constraints of the last point.
    Geometry n = o; n.id = nextId++; n.pts = {at(hi), o.pts[1]}; geos.push_back(n); geo(id)->pts[1] = at(lo);
    for (auto& k : cons) for (Ref* r : {&k.a, &k.b, &k.c}) if (r->geo == id && r->pos == Knot + 1) r->geo = n.id;
    sameEllipse(n.id, id); connectEnd(id, Knot + 1, lo->second); connectEnd(n.id, Knot, hi->second);
    return true;
}
bool Sketch::trim(int id, V2 p, Wish* wish) {
    const Geometry* g = geo(id);
    if (!g || g->type == Geo::Point) return false;
    const Geometry o = *g;
    if (!o.outline.empty()) return removeGeo(id);   // Trim removes the full text.
    if ((o.type == Geo::Spline && o.extBody) || !copiesOf(id).empty()) return trimOnGuide(id, p, wish);
    if (o.type == Geo::Spline) return trimSpline(o, p);
    if (o.type == Geo::Ellipse) return trimEllipse(o, p);
    // Parameter: 0 to 1 on a line, angle from the start on a circle or an arc.
    double full = o.type == Geo::Line ? 1 : o.type == Geo::Circle ? 2 * kPi : norm2pi(o.v[4] - o.v[3]);
    double base = o.type == Geo::Arc ? o.v[3] : 0;
    auto par = [&](V2 q) {
        if (o.type != Geo::Line) return norm2pi(std::atan2(q.y - o.v[1], q.x - o.v[0]) - base);
        double dx = o.v[2] - o.v[0], dy = o.v[3] - o.v[1];
        return ((q.x - o.v[0]) * dx + (q.y - o.v[1]) * dy) / (dx * dx + dy * dy);
    };
    std::vector<std::pair<double, int>> cut;
    for (auto& k : geos) if (k.id != id && !k.construction) {
        std::vector<V2> x; intersect(o, k, x);
        for (V2 q : x) { double t = par(q); if (o.type == Geo::Circle || (t > 1e-6 && t < full - 1e-6)) cut.push_back({t, k.id}); }
    }
    std::sort(cut.begin(), cut.end());
    cut.erase(std::unique(cut.begin(), cut.end(), [](auto& a, auto& b) { return b.first - a.first < 1e-7; }), cut.end());
    if (cut.empty() || (o.type == Geo::Circle && cut.size() < 2)) return removeGeo(id);
    double t = par(p);
    const std::pair<double, int>*lo = nullptr, *hi = nullptr;
    for (auto& c : cut) { if (c.first <= t) lo = &c; else if (!hi) hi = &c; }
    auto lerp = [&](double k) { return V2{o.v[0] + k * (o.v[2] - o.v[0]), o.v[1] + k * (o.v[3] - o.v[1])}; };
    if (o.type == Geo::Circle) {
        if (!lo) lo = &cut.back();
        if (!hi) hi = &cut.front();
        auto l = *lo, h = *hi;
        if (norm2pi(l.first - h.first) < 1e-9) return removeGeo(id);
        Geometry* m = geo(id);   // The arc keeps the id, and thus the center, the size and the other constraints.
        m->type = Geo::Arc; m->v[3] = h.first; m->v[4] = h.first + norm2pi(l.first - h.first);
        if (m->extBody) { m->cut = 3; lockEdge(id); }
        connectEnd(id, Start, h.second); connectEnd(id, End, l.second);
        return true;
    }
    if (o.type == Geo::Line && o.extBody && !o.cut) geo(id)->pts = {o.at(Start), o.at(End)};
    auto l = lo ? *lo : std::pair<double, int>{0, 0}, h = hi ? *hi : std::pair<double, int>{full, 0};
    Geometry* m = geo(id);
    if (!lo) {         // The start part goes away.
        freeEnd(id, Start, false);
        if (o.type == Geo::Line) { V2 q = lerp(h.first); m->v[0] = q.x; m->v[1] = q.y; } else m->v[3] = base + h.first;
        if (o.extBody) { m->cut |= 1; lockEdge(id); }
        connectEnd(id, Start, h.second);
    } else if (!hi) {  // The end part goes away.
        freeEnd(id, End, false);
        if (o.type == Geo::Line) { V2 q = lerp(l.first); m->v[2] = q.x; m->v[3] = q.y; } else m->v[4] = base + l.first;
        if (o.extBody) { m->cut |= 2; lockEdge(id); }
        connectEnd(id, End, l.second);
    } else {           // The middle part goes away. The end part becomes a new curve.
        std::vector<Constraint> moved;
        for (auto& c : cons) for (Ref r : {c.a, c.b, c.c}) if (r.geo == id && r.pos == End) { moved.push_back(c); break; }
        freeEnd(id, End, false);
        m = geo(id);
        int n;
        if (o.type == Geo::Line) {
            V2 q = lerp(l.first); m->v[2] = q.x; m->v[3] = q.y;
            n = addLine(lerp(h.first), o.at(End));
            if (!o.extBody) addConstraint(Con::Parallel, {id, Edge}, {n, Edge});
        } else {
            m->v[4] = base + l.first;
            n = addArc({o.v[0], o.v[1]}, o.v[2], base + h.first, o.v[4]);
            if (!o.extBody) { addConstraint(Con::Coincident, {id, Center}, {n, Center}); addConstraint(Con::Equal, {id, Edge}, {n, Edge}); }
        }
        geo(n)->construction = o.construction;
        if (o.extBody) {   // The two parts follow the same edge.
            Geometry* q = geo(n); q->extBody = o.extBody; q->ext = o.ext; q->pts = geo(id)->pts; q->cut = o.cut | 1; geo(id)->cut |= 2; lockEdge(id); lockEdge(n);
        }
        for (auto c : moved) if (c.type == Con::Coincident || c.type == Con::PointOnObject || c.type == Con::Tangent) {
            for (Ref* r : {&c.a, &c.b, &c.c}) if (r->geo == id) r->geo = n;
            addConstraint(c.type, c.a, c.b, c.c, c.expr);
        }
        connectEnd(id, End, l.second); connectEnd(n, Start, h.second);
    }
    return true;
}
// Gives true if the two curves have the same shape at the same position.
static bool sameCurve(const Geometry& a, const Geometry& b) {
    auto eq = [](V2 p, V2 q) { return dist(p, q) < 1e-6; };
    auto ends = [&] { return (eq(a.at(Start), b.at(Start)) && eq(a.at(End), b.at(End))) || (eq(a.at(Start), b.at(End)) && eq(a.at(End), b.at(Start))); };
    switch (a.type) {
        case Geo::Point: return eq(a.at(Start), b.at(Start));
        case Geo::Line: return ends();
        case Geo::Circle: return eq(a.at(Center), b.at(Center));
        case Geo::Arc: return eq(a.at(Center), b.at(Center)) && eq(a.at(Start), b.at(Start)) && eq(a.at(End), b.at(End));
        case Geo::Ellipse: {
            if (!eq(a.at(Center), b.at(Center))) return false;
            auto on = [&](V2 p) { for (int e : {Start, End}) for (double k : {1.0, -1.0}) { V2 q = b.at(e), c = b.at(Center); if (eq(p, {c.x + k * (q.x - c.x), c.y + k * (q.y - c.y)})) return true; } return false; };
            return a.pts.size() == b.pts.size() && on(a.at(Start)) && on(a.at(End)) && (!a.part() || (eq(a.pts[0], b.pts[0]) && eq(a.pts[1], b.pts[1])));
        }
        case Geo::Spline: {
            bool f = a.pts.size() == b.pts.size(), r = f; const size_t n = a.pts.size();
            for (size_t i = 0; i < n && (f || r); ++i) { f = f && eq(a.pts[i], b.pts[i]); r = r && eq(a.pts[i], b.pts[n - 1 - i]); }
            return f || r;
        }
    }
    return false;
}
Sketch::Wish Sketch::independentOf(const Wish& wish, const std::map<std::string, double>& vars, double least) const {
    const int first = nextId; Pick pick{first, {}, least}; struct Mark { Mark(Pick* p) { tPick = p; } ~Mark() { tPick = nullptr; } } mark(&pick);
    Sketch z = *this; for (auto& k : wish) z.addConstraint(k.type, k.a, k.b, k.c, k.expr); z.solveOnce(vars, {});
    Wish out; for (size_t i = 0; i < wish.size(); ++i) if (pick.good.count(first + (int)i)) out.push_back(wish[i]); return out;
}
SolveResult Sketch::addWishes(const Wish& wish, const std::map<std::string, double>& vars) {
    SolveResult now = solve(vars); if (!now.ok || wish.empty()) return now;
    // Most wishes are good. Thus try all of them first. Then remove the redundant ones, until the solver finds no more of them.
    // Each step solves the full sketch, so the number of steps must be small.
    auto test = [&](const Wish& w, SolveResult& r) { Sketch q = *this; for (auto& k : w) q.addConstraint(k.type, k.a, k.b, k.c, k.expr); r = q.solve(vars); return q; };
    Wish good = wish; const int first = nextId; int dof = 0;
    if (wish.size() > 8) {   // For many wishes, calculate which of them are good. Then one step is sufficient.
        SolveResult r; Sketch q = test(wish, r); if (r.ok && r.redundant.size() <= now.redundant.size()) { *this = q; return r; }
        const Wish some = independentOf(wish, vars);
        SolveResult t; Sketch u = test(some, t); if (t.ok && (!r.ok || t.dof == r.dof) && t.redundant.size() <= now.redundant.size()) { *this = u; return t; }
    }
    for (int n = 0; n < 12 && !good.empty(); ++n) {
        SolveResult r; Sketch q = test(good, r); if (!r.ok || (n && r.dof != dof)) break;
        if (r.redundant.size() <= now.redundant.size()) { *this = q; return r; }
        dof = r.dof; Wish rest; for (size_t i = 0; i < good.size(); ++i) if (!std::count(r.redundant.begin(), r.redundant.end(), first + (int)i)) rest.push_back(good[i]);
        if (rest.size() == good.size()) break;
        good = std::move(rest);
    }
    // One of them is not possible. Divide the list to find it, and use the others.
    std::function<void(size_t, size_t)> add = [&](size_t a, size_t b) {
        SolveResult r; Sketch q = test(Wish(wish.begin() + a, wish.begin() + b), r);
        if (r.ok && (r.redundant.size() <= now.redundant.size() || (b - a == 1 && r.dof < now.dof))) { *this = q; now = r; return; }
        if (b - a > 1) { const size_t m = (a + b) / 2; add(a, m); add(m, b); }
    };
    if (wish.size() == 1) add(0, 1); else { add(0, wish.size() / 2); add(wish.size() / 2, wish.size()); }
    return now;
}
std::vector<int> Sketch::mirror(const std::vector<int>& ids, Ref axis, Wish* wish) {
    V2 p{0, 0}, d{1, 0};
    if (axis.geo == kAxisY) d = {0, 1};
    else if (axis.geo > 0) {
        const Geometry* l = geo(axis.geo);
        if (!l || l->type != Geo::Line) return {};
        p = l->at(Start); double n = dist(l->at(Start), l->at(End)); d = {(l->v[2] - l->v[0]) / n, (l->v[3] - l->v[1]) / n};
    }
    auto m = [&](V2 q) { double t = (q.x - p.x) * d.x + (q.y - p.y) * d.y; return V2{2 * (p.x + t * d.x) - q.x, 2 * (p.y + t * d.y) - q.y}; };
    auto on = [&](V2 q) { return std::fabs((q.x - p.x) * d.y - (q.y - p.y) * d.x) < 1e-6; };
    double ad = 2 * std::atan2(d.y, d.x);
    std::vector<int> out;
    for (int id : ids) {
        const Geometry* g = geo(id);
        if (!g || id == axis.geo) continue;
        Geometry n = copyOf(*g, nextId);
        switch (n.type) {
            case Geo::Point: { V2 q = m(g->at(Start)); n.v[0] = q.x; n.v[1] = q.y; break; }
            case Geo::Line: { V2 q = m(g->at(Start)), r = m(g->at(End)); n.v[0] = q.x; n.v[1] = q.y; n.v[2] = r.x; n.v[3] = r.y; for (auto& k : n.outline) for (auto& e : k) { e.p.y = -e.p.y; e.c.y = -e.c.y; } break; }
            case Geo::Circle: { V2 q = m(g->at(Center)); n.v[0] = q.x; n.v[1] = q.y; break; }
            case Geo::Ellipse: { V2 q = m(g->at(Center)), r = m(g->at(Start)); n.v[0] = q.x; n.v[1] = q.y; n.v[2] = r.x; n.v[3] = r.y; n.v[4] = -g->v[4]; for (V2& k : n.pts) k = m(k); break; }
            case Geo::Arc: { V2 q = m(g->at(Center)); n.v[0] = q.x; n.v[1] = q.y; n.v[3] = norm2pi(ad - g->v[4]); n.v[4] = n.v[3] + norm2pi(g->v[4] - g->v[3]); break; }
            case Geo::Spline: for (V2& q : n.pts) q = m(q); for (V2& t : n.tan) { double k = 2 * (t.x * d.x + t.y * d.y); t = {k * d.x - t.x, k * d.y - t.y}; } break;
        }
        if (n.outline.empty() && sameCurve(*g, n)) continue;   // The curve is its own copy.
        ++nextId;
        // A point on the mirror line is at the same position as its copy. "symmetric" does not work for it.
        auto sym = [&](int a, int b) {
            if (!on(g->at(a))) { addConstraint(Con::Symmetric, {id, a}, {n.id, b}, axis); return; }
            addConstraint(Con::Coincident, {id, a}, {n.id, b}); if (wish) wish->push_back(wished(Con::PointOnObject, {id, a}, {axis.geo, Edge}));
        };
        switch (n.type) {
            case Geo::Point: sym(Start, Start); break;
            case Geo::Line: sym(Start, Start); sym(End, End); break;
            case Geo::Circle: sym(Center, Center); addConstraint(Con::Equal, {id, Edge}, {n.id, Edge}); break;
            case Geo::Ellipse: sym(Center, Center); sym(Start, Start); addConstraint(Con::Equal, {id, End}, {n.id, End}); if (n.part()) { sym(Knot, Knot); sym(Knot + 1, Knot + 1); } break;
            case Geo::Arc:
                sym(Start, End); sym(End, Start);
                // Half of a circle between two common ends stays half of a circle. "equal" is not sufficient for this position of the center.
                if (on(g->at(Start)) && on(g->at(End)) && on(g->at(Center))) {
                    addConstraint(Con::PointOnObject, {n.id, Center}, {axis.geo, Edge}); if (wish) wish->push_back(wished(Con::PointOnObject, {id, Center}, {axis.geo, Edge}));
                }
                else addConstraint(Con::Equal, {id, Edge}, {n.id, Edge});
                break;
            case Geo::Spline: for (size_t i = 0; i < n.pts.size(); ++i) sym(Knot + (int)i, Knot + (int)i); break;
        }
        geos.push_back(n); out.push_back(n.id);
    }
    return out;
}
// Turns the data of "a" around c and puts it in "n".
static void turnCurve(const Geometry& a, V2 c, double t, Geometry& n) {
    const double cs = std::cos(t), sn = std::sin(t);
    auto r = [&](V2 q) { return V2{c.x + (q.x - c.x) * cs - (q.y - c.y) * sn, c.y + (q.x - c.x) * sn + (q.y - c.y) * cs}; };
    for (int i = 0; i < 5; ++i) n.v[i] = a.v[i];
    V2 q = r({a.v[0], a.v[1]}); n.v[0] = q.x; n.v[1] = q.y;
    if (a.type == Geo::Line || a.type == Geo::Ellipse) { V2 e = r({a.v[2], a.v[3]}); n.v[2] = e.x; n.v[3] = e.y; }
    if (a.type == Geo::Arc) { n.v[3] = norm2pi(a.v[3] + t); n.v[4] = n.v[3] + norm2pi(a.v[4] - a.v[3]); }
    n.pts = a.pts; n.pace = a.pace; for (V2& p : n.pts) p = r(p);
    for (int e : {0, 1}) n.tan[e] = {a.tan[e].x * cs - a.tan[e].y * sn, a.tan[e].x * sn + a.tan[e].y * cs};
}
// If a copy touches the initial curves, the shapes make one chain. The ends must stay connected.
static void chain(const std::vector<Geometry>& from, const std::vector<Geometry>& first, const V2* center, Sketch::Wish* wish) {
    auto open = [](const Geometry& g) { return g.hasEnds(); };
    if (wish) for (auto& a : from) for (auto& b : first) if (open(a) && open(b)) for (int e : {a.first(), a.last()}) for (int f : {b.first(), b.last()})
        if (dist(a.at(e), b.at(f)) < 1e-6 && (!center || dist(a.at(e), *center) > 1e-6)) wish->push_back(wished(Con::Coincident, {a.id, e}, {b.id, f}));
}
std::vector<int> Sketch::polar(const std::vector<int>& ids, V2 c, int count, double total, Wish* wish) {
    std::vector<int> out;
    if (count < 2 || count > 360) return out;
    double step = total * kPi / 180 / (std::fabs(std::fabs(total) - 360) < 1e-9 ? count : count - 1);
    // The copies turn around a point of the sketch. If there is no point at the center, add one that does not move.
    Ref center{0, Start}; if (std::hypot(c.x, c.y) < 1e-6) center.geo = kAxisX;
    for (auto& g : geos) if (!center.geo) for (int e : {Start, End, Center}) {
        if (e == Center ? g.type == Geo::Point || g.type == Geo::Line || g.type == Geo::Spline : g.type == Geo::Circle) continue;
        if (dist(g.at(e), c) < 1e-6) { center = {g.id, e}; break; }
    }
    std::vector<Geometry> from; for (int id : ids) if (const Geometry* g = geo(id)) from.push_back(*g);
    std::vector<Geometry> first;
    for (int i = 1; i < count; ++i) {
        const double t = step * i;
        for (const Geometry& g : from) {
            Geometry n = copyOf(g, nextId); turnCurve(copyOf(g, 0), c, t, n);
            if (sameCurve(g, n)) continue;   // The curve is its own copy, for example a circle around the center.
            if (!center.geo) { center.geo = addPoint(c); geo(center.geo)->construction = true; addConstraint(Con::Lock, center); n.id = nextId; }
            ++nextId; geos.push_back(n); out.push_back(n.id);
            addConstraint(Con::Rotated, {g.id, Edge}, {n.id, Edge}, center); cons.back().value = t * 180 / kPi;
            if (i == 1) first.push_back(n);
        }
    }
    chain(from, first, &c, wish);
    return out;
}
std::vector<int> Sketch::linear(const std::vector<int>& ids, V2 d, int count, const std::string& text, Wish* wish) {
    std::vector<int> out; const double length = std::hypot(d.x, d.y);
    std::vector<Geometry> from; for (int id : ids) if (const Geometry* g = geo(id)) from.push_back(*g);
    if (count < 2 || count > 360 || length < 1e-6 || from.empty()) return out;
    // The guide line starts at the first curve, and thus it moves with this curve.
    const Geometry& g0 = from[0]; const int at = g0.type == Geo::Circle || g0.type == Geo::Ellipse ? Center : Start; const V2 p = g0.at(at);
    const int guide = addLine(p, {p.x + d.x, p.y + d.y}); geo(guide)->construction = true;
    addConstraint(Con::Coincident, {guide, Start}, {g0.id, at});
    if (std::fabs(d.y) < 1e-6 * length) addConstraint(Con::Horizontal, {guide, Edge}); else if (std::fabs(d.x) < 1e-6 * length) addConstraint(Con::Vertical, {guide, Edge});
    if (!text.empty()) addConstraint(Con::Distance, {guide, Edge}, {}, {}, text);
    std::vector<Geometry> first;
    for (int i = 1; i < count; ++i) for (const Geometry& g : from) {
        Geometry n = copyOf(g, nextId++); shiftCurve(copyOf(g, 0), {d.x * i, d.y * i}, n); geos.push_back(n); out.push_back(n.id);
        addConstraint(Con::Shifted, {g.id, Edge}, {n.id, Edge}, {guide, Edge}); cons.back().value = i;
        if (i == 1) first.push_back(n);
    }
    chain(from, first, nullptr, wish);
    return out;
}
std::vector<int> Sketch::copy(const std::vector<int>& ids, V2 d, std::map<int, int>* made) {
    std::vector<int> out; std::map<int, int> to; std::vector<Geometry> from; std::set<int> fixed;
    for (int id : ids) if (const Geometry* g = geo(id); g && !to.count(id)) { from.push_back(*g); if (g->extBody) fixed.insert(id); to[id] = 0; }
    for (const Geometry& g : from) { Geometry n = copyOf(g, nextId++); shiftCurve(copyOf(g, 0), d, n); geos.push_back(n); out.push_back(n.id); to[g.id] = n.id; }
    const std::vector<Constraint> old = cons;
    for (auto& c : old) {
        if (c.type == Con::Lock || !to.count(c.a.geo) || (c.type == Con::Radius && fixed.count(c.a.geo))) continue;   // A copy can move, also the copy of a projected edge.
        if ((c.b.geo && !to.count(c.b.geo)) || (c.c.geo && !to.count(c.c.geo))) continue;
        auto m = [&](Ref r) { return r.geo ? Ref{to[r.geo], r.pos} : r; };
        addConstraint(c.type, m(c.a), m(c.b), m(c.c), c.expr); cons.back().value = c.value; cons.back().reference = c.reference;
    }
    if (made) *made = to;
    return out;
}
bool Sketch::turn(const std::vector<int>& ids, V2 center, double deg) {
    std::set<int> in; for (int id : ids) if (const Geometry* g = geo(id); g && !g->extBody) in.insert(id);
    if (in.empty()) return false;
    const double t = deg * kPi / 180; for (int id : in) { const Geometry a = *geo(id); turnCurve(a, center, t, *geo(id)); }
    const int quarter = std::fabs(std::remainder(deg, 90)) < 1e-9 ? int(std::lround(deg / 90) % 4 + 4) % 4 : -1; const bool odd = quarter == 1 || quarter == 3;
    auto near = [&](Ref a, Ref b) { auto at = [&](Ref r) { const Geometry* g = geo(r.geo); return g ? g->at(r.pos) : V2{0, 0}; }; return dist(at(a), at(b)) < 1e-6; };
    char number[40]; std::snprintf(number, sizeof number, "%.12g", deg);
    std::vector<Constraint> keep; int level = 0; bool levelFlat = false;   // The first horizontal or vertical line gives the direction of the others.
    for (Constraint c : cons) {
        int inside = 0, outside = 0; for (Ref r : {c.a, c.b, c.c}) if (r.geo) ++(in.count(r.geo) ? inside : outside);
        if (!inside) { keep.push_back(c); continue; }
        if (outside) {
            const bool copyFollows = (c.type == Con::Rotated || c.type == Con::Shifted) && in.count(c.a.geo) && !in.count(c.b.geo);
            const bool points = (c.type == Con::Coincident || c.type == Con::Tangent) && c.a.pos != Edge && c.b.pos != Edge;
            if (points && near(c.a, c.b)) { c.type = Con::Coincident; keep.push_back(c); }
            else if (c.type == Con::Equal || copyFollows) keep.push_back(c);
            continue;
        }
        const Geometry* g = geo(c.a.geo); const bool line = c.a.pos == Edge && g->type == Geo::Line && !c.b.geo;
        if (c.type == Con::Horizontal || c.type == Con::Vertical) {
            const bool flat = c.type == Con::Horizontal;
            if (quarter >= 0) { if (odd) c.type = flat ? Con::Vertical : Con::Horizontal; }
            else if (!line) continue;
            else if (!level) {
                level = c.a.geo; levelFlat = flat; c.type = Con::Angle; double w = std::atan2(g->v[3] - g->v[1], g->v[2] - g->v[0]) * 180 / kPi; if (w < 0) w += 360;
                std::snprintf(number, sizeof number, "%.9g", w); c.expr = number; c.value = w; std::snprintf(number, sizeof number, "%.12g", deg);
            } else { c.type = flat == levelFlat ? Con::Parallel : Con::Perpendicular; c.b = {level, Edge}; }
        } else if (c.type == Con::DistanceX || c.type == Con::DistanceY) {
            if (quarter < 0) continue;
            if (line) { c.a = {g->id, Start}; c.b = {g->id, End}; }
            if (quarter == 2 || (quarter == 1) == (c.type == Con::DistanceY)) std::swap(c.a, c.b);   // The distance has a direction.
            if (odd) c.type = c.type == Con::DistanceX ? Con::DistanceY : Con::DistanceX;
        } else if (c.type == Con::Angle && line) c.expr = "(" + c.expr + ")+" + (deg < 0 ? "(" + std::string(number) + ")" : number);
        keep.push_back(c);
    }
    cons = std::move(keep); return true;
}
bool Sketch::scale(const std::vector<int>& ids, V2 center, double f) {
    std::set<int> in; for (auto& g : geos) if (!g.extBody && (ids.empty() || std::find(ids.begin(), ids.end(), g.id) != ids.end())) in.insert(g.id);
    if (in.empty()) return false;
    auto to = [&](double& x, double& y) { x = center.x + (x - center.x) * f; y = center.y + (y - center.y) * f; };
    for (int id : in) {   // "tan" and "pace" of a spline have no unit.
        Geometry& g = *geo(id); to(g.v[0], g.v[1]); for (V2& p : g.pts) to(p.x, p.y);
        if (g.type == Geo::Line || g.type == Geo::Ellipse) to(g.v[2], g.v[3]);
        if (g.type == Geo::Circle || g.type == Geo::Arc) g.v[2] *= f;
        if (g.type == Geo::Ellipse) g.v[4] *= f;
    }
    const bool onX = std::fabs(center.y) < 1e-9, onY = std::fabs(center.x) < 1e-9;   // An axis through the center stays at its position.
    auto stays = [&](Ref r) { return in.count(r.geo) || (r.pos == Edge ? (r.geo == kAxisX && onX) || (r.geo == kAxisY && onY) : (r.geo == kAxisX || r.geo == kAxisY) && r.pos == Start && onX && onY); };
    auto at = [&](Ref r) { const Geometry* g = geo(r.geo); return g ? g->at(r.pos) : V2{0, 0}; };
    std::vector<Constraint> keep;
    for (Constraint c : cons) {
        bool inside = false, outside = false; for (Ref r : {c.a, c.b, c.c}) if (r.geo) { inside |= in.count(r.geo) > 0; outside |= !stays(r); }
        if (!inside) { keep.push_back(c); continue; }
        const bool size = isLength(c.type);
        if (outside) {
            const bool points = c.a.pos != Edge && c.b.pos != Edge; const V2 p = at(c.a), q = at(c.b); double now = 0; bool good = false;
            switch (c.type) {
                case Con::Coincident: case Con::Tangent: good = points && dist(p, q) < 1e-6; c.type = Con::Coincident; break;
                case Con::Parallel: case Con::Perpendicular: case Con::Angle: good = !points; break;   // The directions are the same.
                case Con::Horizontal: good = points && std::fabs(p.y - q.y) < 1e-6; break;
                case Con::Vertical: good = points && std::fabs(p.x - q.x) < 1e-6; break;
                case Con::Rotated: case Con::Shifted: good = in.count(c.a.geo) && !in.count(c.b.geo); break;   // The copy follows.
                default: good = size && (c.reference || (measured(*this, c, now) && std::fabs(now - c.value) < 1e-6)); break;
            }
            if (!good) continue;
        } else if (size && !c.reference) {
            char t[40]; char* end = nullptr; const double v = std::strtod(c.expr.c_str(), &end);
            if (end != c.expr.c_str() && !*end) { std::snprintf(t, sizeof t, "%.9g", v * f); c.expr = t; }
            else { std::snprintf(t, sizeof t, "%.12g", f); c.expr = "(" + c.expr + ")*" + t; }
            c.value *= f;
        }
        keep.push_back(c);
    }
    cons = std::move(keep); return true;
}
Sketch::Extension Sketch::extension(int id, V2 p) const {
    Extension e; const Geometry* g = geo(id); if (!g || !g->outline.empty() || (g->type != Geo::Line && g->type != Geo::Arc)) return e;
    for (auto& c : cons) if ((c.type == Con::Rotated || c.type == Con::Shifted) && c.b.geo == id) return e;   // A copy has the size of its initial curve.
    e.pos = dist(p, g->at(Start)) < dist(p, g->at(End)) ? Start : End; const V2 end = g->at(e.pos);
    double size = 1; for (auto& k : geos) for (V2 q : k.polyline(8)) size = std::max(size, dist(q, end));
    Geometry& w = e.part; w.type = g->type; double x = 0, y = 0;
    if (g->type == Geo::Line) {
        const V2 far = g->at(3 - e.pos); const double n = std::max(1e-12, dist(far, end)); x = (end.x - far.x) / n; y = (end.y - far.y) / n;
        w.v[0] = end.x; w.v[1] = end.y; w.v[2] = end.x + 2 * size * x; w.v[3] = end.y + 2 * size * y;
    } else {   // The part of the circle that the arc does not use
        for (int i = 0; i < 3; ++i) w.v[i] = g->v[i];
        w.v[3] = norm2pi(g->v[4]); w.v[4] = w.v[3] + 2 * kPi - norm2pi(g->v[4] - g->v[3]);
    }
    auto along = [&](V2 q) {
        if (g->type == Geo::Line) return (q.x - end.x) * x + (q.y - end.y) * y;
        const double t = std::atan2(q.y - g->v[1], q.x - g->v[0]); return g->v[2] * (e.pos == End ? norm2pi(t - g->v[4]) : norm2pi(g->v[3] - t));
    };
    const double most = g->type == Geo::Line ? 1e300 : g->v[2] * (w.v[4] - w.v[3]) - 1e-5; double best = most;
    for (auto& k : geos) if (k.id != id && k.type != Geo::Point) {
        std::vector<V2> hits; intersect(w, k, hits);
        for (V2 q : hits) if (const double d = along(q); d > 1e-5 && d < best) { best = d; e.to = q; e.other = k.id; e.found = true; }
    }
    if (!e.found) return e;
    if (g->type == Geo::Line) { w.v[2] = e.to.x; w.v[3] = e.to.y; }
    else { const double t = std::atan2(e.to.y - g->v[1], e.to.x - g->v[0]); if (e.pos == End) w.v[4] = w.v[3] + norm2pi(t - w.v[3]); else { w.v[3] = norm2pi(t); w.v[4] = w.v[3] + norm2pi(g->v[3] - t); } }
    return e;
}
bool Sketch::extend(int id, V2 p) {
    const Extension e = extension(id, p); if (!e.found) return false;
    Geometry* g = geo(id); if (g->type == Geo::Line && g->extBody && !g->cut) g->pts = {g->at(Start), g->at(End)};
    freeEnd(id, e.pos, true); g = geo(id);
    if (g->type == Geo::Line) { g->v[e.pos == Start ? 0 : 2] = e.to.x; g->v[e.pos == Start ? 1 : 3] = e.to.y; }
    else if (e.pos == End) g->v[4] = g->v[3] + norm2pi(e.part.v[4] - g->v[3]);
    else { const double end = g->v[4]; g->v[3] = e.part.v[3]; g->v[4] = g->v[3] + norm2pi(end - g->v[3]); }
    if (g->extBody) { g->cut |= e.pos; lockEdge(id); }
    connectEnd(id, e.pos, e.other); return true;
}

Sketch::Guide Sketch::guide(V2 a, V2 b, double tolDeg, const std::vector<int>& near) const {
    Guide g; double L = dist(a, b); if (L < 1e-9) return g;
    double best = tolDeg * kPi / 180;
    auto test = [&](double dx, double dy, Con t, int id) {
        double n = std::hypot(dx, dy); dx /= n; dy /= n;
        double along = (b.x - a.x) * dx + (b.y - a.y) * dy, ang = std::acos(std::clamp(std::fabs(along) / L, 0.0, 1.0));
        if (ang < best - 1e-9) { best = ang; g = {t, id, {a.x + dx * along, a.y + dy * along}, true}; }
    };
    test(1, 0, Con::Horizontal, 0); test(0, 1, Con::Vertical, 0);
    for (int id : near) if (auto* l = geo(id); l && l->type == Geo::Line) {
        double dx = l->v[2] - l->v[0], dy = l->v[3] - l->v[1];
        test(dx, dy, Con::Parallel, id); test(-dy, dx, Con::Perpendicular, id);
    }
    return g;
}
std::vector<int> Sketch::offset(const std::vector<int>& ids, double d, const std::string& text, Wish* wish) {
    // The distance as a dimension. A dimension has no sign.
    std::string e = d < 0 ? "-(" + text + ")" : text;
    if (const size_t i = text.find_first_not_of(' '); d < 0 && i != std::string::npos && text[i] == '-' && text.find_first_not_of("0123456789. ", i + 1) == std::string::npos) e = text.substr(i + 1);
    auto size = [&](Ref a, int b) { if (wish && !text.empty()) wish->push_back(wished(Con::Distance, a, {b, Edge}, e)); };
    // Puts the curves in the order of a chain. Then moves each curve and connects the moved curves again.
    struct Item { Geometry g; bool rev; };
    std::vector<Geometry> todo;
    for (int id : ids) if (auto* g = geo(id); g && g->type != Geo::Point && g->type != Geo::Spline && g->type != Geo::Ellipse && g->outline.empty()) todo.push_back(copyOf(*g, g->id));
    std::vector<int> out;
    if (std::fabs(d) < 1e-9) return out;
    for (size_t i = 0; i < todo.size();) {
        if (todo[i].type != Geo::Circle) { ++i; continue; }
        double r = todo[i].v[2] + d;
        if (r > 1e-6) { int n = addCircle(todo[i].at(Center), r); out.push_back(n); addConstraint(Con::Coincident, {todo[i].id, Center}, {n, Center}); size({n, Edge}, todo[i].id); }
        todo.erase(todo.begin() + i);
    }
    while (!todo.empty()) {
        std::vector<Item> ch{{todo[0], false}}; todo.erase(todo.begin());
        auto head = [&] { return ch.front().g.at(ch.front().rev ? End : Start); };
        auto tail = [&] { return ch.back().g.at(ch.back().rev ? Start : End); };
        for (bool more = true; more;) {
            more = false;
            for (size_t i = 0; i < todo.size(); ++i) {
                V2 s = todo[i].at(Start), e = todo[i].at(End); bool hit = true;
                if (dist(s, tail()) < 1e-4) ch.push_back({todo[i], false});
                else if (dist(e, tail()) < 1e-4) ch.push_back({todo[i], true});
                else if (dist(e, head()) < 1e-4) ch.insert(ch.begin(), {todo[i], false});
                else if (dist(s, head()) < 1e-4) ch.insert(ch.begin(), {todo[i], true});
                else hit = false;
                if (hit) { todo.erase(todo.begin() + i); more = true; break; }
            }
        }
        bool closed = ch.size() > 1 && dist(head(), tail()) < 1e-4;
        double area = 0;   // The sign of the area gives the direction of a closed chain.
        for (auto& c : ch) { auto l = c.g.polyline(); if (c.rev) std::reverse(l.begin(), l.end()); for (size_t i = 0; i + 1 < l.size(); ++i) area += l[i].x * l[i + 1].y - l[i + 1].x * l[i].y; }
        double side = closed && area < 0 ? -d : d;      // + is to the right of the direction of movement.
        std::vector<Geometry> mv;
        for (auto& c : ch) {
            Geometry g = c.g; double k = c.rev ? -side : side;
            if (g.type == Geo::Line) { double dx = g.v[2] - g.v[0], dy = g.v[3] - g.v[1], n = std::hypot(dx, dy), ox = dy / n * k, oy = -dx / n * k; g.v[0] += ox; g.v[1] += oy; g.v[2] += ox; g.v[3] += oy; }
            else { g.v[2] += k; if (g.v[2] < 1e-6) return {}; }
            mv.push_back(g);
        }
        // Finds the common point of the two moved carrier curves that is nearest to the old corner.
        auto meet = [&](Geometry a, Geometry b, V2 old, V2& p) {
            auto big = [](Geometry& g) { if (g.type == Geo::Arc) g.type = Geo::Circle; else { double x = g.v[2] - g.v[0], y = g.v[3] - g.v[1]; double f = 1e4 / std::hypot(x, y); g.v[0] -= x * f; g.v[1] -= y * f; g.v[2] += x * f; g.v[3] += y * f; } };
            big(a); big(b); std::vector<V2> x; intersect(a, b, x);
            double m = 1e300; for (V2 q : x) if (dist(q, old) < m) { m = dist(q, old); p = q; }
            return m < 20 * std::fabs(d) + 1e-6;
        };
        auto setEnd = [](Geometry& g, int pos, V2 p) {
            if (g.type == Geo::Line) { g.v[pos == Start ? 0 : 2] = p.x; g.v[pos == Start ? 1 : 3] = p.y; }
            else { double a = std::atan2(p.y - g.v[1], p.x - g.v[0]); if (pos == Start) g.v[3] = a; else g.v[4] = a; g.v[4] = g.v[3] + norm2pi(g.v[4] - g.v[3]); }
        };
        size_t n = ch.size();
        for (size_t i = 0; i + (closed ? 0 : 1) < n; ++i) {
            size_t j = (i + 1) % n; V2 old = ch[i].g.at(ch[i].rev ? Start : End), p;
            V2 e = mv[i].at(ch[i].rev ? Start : End), f = mv[j].at(ch[j].rev ? End : Start);
            if (dist(e, f) < 1e-6) p = e; else if (!meet(mv[i], mv[j], old, p)) return {};
            setEnd(mv[i], ch[i].rev ? Start : End, p); setEnd(mv[j], ch[j].rev ? End : Start, p);
        }
        std::vector<int> made; std::vector<bool> turns(n);
        for (size_t i = 0; i < n; ++i) {   // A curve that changes its direction is too small for this offset.
            if (mv[i].type == Geo::Line && (mv[i].v[2] - mv[i].v[0]) * (ch[i].g.v[2] - ch[i].g.v[0]) + (mv[i].v[3] - mv[i].v[1]) * (ch[i].g.v[3] - ch[i].g.v[1]) <= 0) return {};
            mv[i].id = nextId++; mv[i].construction = false; geos.push_back(mv[i]); made.push_back(mv[i].id);
            if (mv[i].type != Geo::Line) { addConstraint(Con::Coincident, {ch[i].g.id, Center}, {mv[i].id, Center}); size({mv[i].id, Edge}, ch[i].g.id); }
        }
        for (size_t i = 0; i + (closed ? 0 : 1) < n; ++i) {
            const size_t j = (i + 1) % n; const int e = ch[i].rev ? Start : End, f = ch[j].rev ? End : Start;
            // Two curves that touch smoothly need "tangent". With "coincident", the solver cannot calculate this position.
            const Ref a{ch[i].g.id, e}, b{ch[j].g.id, f}; auto same = [](Ref x, Ref y) { return x.geo == y.geo && x.pos == y.pos; };
            const bool smooth = std::any_of(cons.begin(), cons.end(), [&](const Constraint& c) { return c.type == Con::Tangent && ((same(c.a, a) && same(c.b, b)) || (same(c.a, b) && same(c.b, a))); });
            if (smooth) turns[i] = turns[j] = true;
            addConstraint(smooth ? Con::Tangent : Con::Coincident, {made[i], e}, {made[j], f});
        }
        for (size_t i = 0; i < n; ++i) if (mv[i].type == Geo::Line) {   // With "tangent", the direction of the line is possibly redundant.
            if (turns[i] && wish) wish->push_back(wished(Con::Parallel, {ch[i].g.id, Edge}, {made[i], Edge})); else addConstraint(Con::Parallel, {ch[i].g.id, Edge}, {made[i], Edge});
            size({made[i], Start}, ch[i].g.id);
        }
        out.insert(out.end(), made.begin(), made.end());
    }
    return out;
}

bool Sketch::updateExternal(int id, const Geometry& edge, const EdgeSig& sig) {
    Geometry* g = geo(id); Geometry now = edge;
    std::vector<V2> full;
    if (g && g->cut) {   // A trimmed edge: move the line, and keep the free ends near their position.
        if (g->type == Geo::Line && now.type == Geo::Line) {
            const V2 a = now.at(Start); full = {a, now.at(End)}; const double dx = now.v[2] - a.x, dy = now.v[3] - a.y, n = dx * dx + dy * dy; if (n < 1e-18) return false;
            for (int e : {Start, End}) if (g->cut & e) { const V2 q = g->at(e); const double t = ((q.x - a.x) * dx + (q.y - a.y) * dy) / n; now.v[2 * e - 2] = a.x + t * dx; now.v[2 * e - 1] = a.y + t * dy; }
        } else if (g->type == Geo::Arc && (now.type == Geo::Arc || now.type == Geo::Circle)) {
            now.type = Geo::Arc; for (int e : {Start, End}) if (g->cut & e) now.v[2 + e] = g->v[2 + e];
            now.v[4] = now.v[3] + norm2pi(now.v[4] - now.v[3]);
        }
    }
    if (!g || g->type != now.type || (!g->cut && g->pts.size() != now.pts.size())) return false;
    double change = 0;
    for (int i = 0; i < 5; ++i) { double d = std::fabs(g->v[i] - now.v[i]); if (i > 2) d = std::fabs(std::remainder(d, 2 * kPi)); change = std::max(change, d); }
    for (size_t i = 0; i < now.pts.size(); ++i) change = std::max(change, dist(g->pts[i], now.pts[i]));
    if (!full.empty() && g->pts.size() == 2) for (int i : {0, 1}) change = std::max(change, dist(g->pts[i], full[i]));
    if (change < 1e-7) {   // The face can change when its line does not. Keep its newest data for the next search.
        const EdgeSig& o = g->ext; auto far = [](const Vec3& a, const Vec3& b) { return std::fabs(a.x - b.x) + std::fabs(a.y - b.y) + std::fabs(a.z - b.z) > 1e-6; };
        if (!g->isSection() || (o.index == sig.index && o.other == sig.other && !far(o.mid, sig.mid) && !far(o.at, sig.at) && !far(o.dir, sig.dir) && !far(o.rel, sig.rel))) return false;
    }
    for (int i = 0; i < 5; ++i) g->v[i] = now.v[i];
    g->pts = g->cut ? full : now.pts; g->ext = sig; g->corner = now.corner;
    for (auto& c : cons) if (c.a.geo == id && c.type == Con::Radius && !c.b.geo && !c.reference) { char b[40]; std::snprintf(b, sizeof b, "%.12g", now.v[2]); c.expr = b; }
    return true;
}
}
