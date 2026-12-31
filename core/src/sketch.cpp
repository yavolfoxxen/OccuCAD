// SPDX-License-Identifier: LGPL-2.1-or-later
#include "sketch.h"
#include "expr.h"
#include "GCS.h"
#include <Geom2dAPI_Interpolate.hxx>
#include <Geom2d_BSplineCurve.hxx>
#include <TColgp_HArray1OfPnt2d.hxx>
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
bool onArc(const Geometry& g, V2 p) {
    if (g.type != Geo::Arc) return true;
    double sweep = norm2pi(g.v[4] - g.v[3]); if (sweep < 1e-12) sweep = 2 * kPi;
    return norm2pi(std::atan2(p.y - g.v[1], p.x - g.v[0]) - g.v[3]) <= sweep + 1e-9;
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
V2 Geometry::at(int pos) const {
    switch (type) {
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
    if (type == Geo::Spline) {
        if (pts.size() < 3) return pts;
        Handle(TColgp_HArray1OfPnt2d) h = new TColgp_HArray1OfPnt2d(1, (int)pts.size());
        for (size_t i = 0; i < pts.size(); ++i) h->SetValue((int)i + 1, gp_Pnt2d(pts[i].x, pts[i].y));
        try {
            Geom2dAPI_Interpolate in(h, false, 1e-7); in.Perform();
            if (!in.IsDone()) return pts;
            Handle(Geom2d_BSplineCurve) c = in.Curve();
            int k = 10 * ((int)pts.size() - 1); std::vector<V2> r;
            for (int i = 0; i <= k; ++i) { gp_Pnt2d p = c->Value(c->FirstParameter() + (c->LastParameter() - c->FirstParameter()) * i / k); r.push_back({p.X(), p.Y()}); }
            return r;
        } catch (...) { return pts; }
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

// The time of the solver increases with the third power of the number of values.
// Thus divide the sketch into parts that have no common constraint, and solve small groups of these parts.
SolveResult Sketch::solve(const std::map<std::string, double>& vars, const Ref* drag, V2 target) {
    constexpr size_t kGroup = 40;   // Values in one group. Very small groups are also slow, because each group has a fixed cost.
    std::map<int, size_t> at; for (size_t i = 0; i < geos.size(); ++i) at[geos[i].id] = i;
    std::vector<size_t> up(geos.size()); std::iota(up.begin(), up.end(), size_t(0));
    auto root = [&](size_t i) { while (up[i] != i) i = up[i] = up[up[i]]; return i; };
    auto index = [&](const Constraint& k) { for (int id : {k.a.geo, k.b.geo, k.c.geo}) if (auto it = at.find(id); it != at.end()) return it->second; return size_t(0); };
    for (auto& k : cons) for (int id : {k.a.geo, k.b.geo, k.c.geo}) if (auto it = at.find(id); it != at.end()) up[root(it->second)] = root(index(k));
    auto size = [](const Geometry& g) -> size_t { switch (g.type) { case Geo::Point: return 2; case Geo::Line: return 4; case Geo::Circle: return 3; case Geo::Arc: return 9; case Geo::Spline: return 2 * g.pts.size(); } return 0; };
    std::vector<size_t> values(geos.size()), group(geos.size()); for (size_t i = 0; i < geos.size(); ++i) values[root(i)] += size(geos[i]);
    size_t count = 0, used = kGroup;
    for (size_t i = 0; i < geos.size(); ++i) if (root(i) == i) { if (used + values[i] > kGroup) { ++count; used = 0; } used += values[i]; group[i] = count - 1; }
    if (count < 2) return solveGroup(vars, drag, target);
    std::vector<Sketch> parts(count);
    for (size_t i = 0; i < geos.size(); ++i) parts[group[root(i)]].geos.push_back(geos[i]);
    for (auto& k : cons) parts[group[root(index(k))]].cons.push_back(k);
    SolveResult all; all.ok = true; all.dof = 0;
    for (auto& t : parts) {
        const SolveResult r = t.solveGroup(vars, drag && t.geo(drag->geo) ? drag : nullptr, target);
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
// A dimension has no side. After a large change of a value, the solver can put a line on the other side.
// Then the values go from the old ones to the new ones in small steps, and each step starts from the result before it.
static bool lineTurned(const Sketch& a, const Sketch& b) {
    for (auto& g : a.geos) {
        const Geometry* h = b.geo(g.id);
        if (g.type != Geo::Line || !h || h->type != Geo::Line) continue;
        if ((g.v[2] - g.v[0]) * (h->v[2] - h->v[0]) + (g.v[3] - g.v[1]) * (h->v[3] - h->v[1]) < 0) return true;
    }
    return false;
}
SolveResult Sketch::solveKeepingDirections(const std::map<std::string, double>& vars) {
    const Sketch start = *this;
    SolveResult direct = solve(vars);
    if (!direct.ok || !lineTurned(start, *this)) return direct;
    const Sketch flipped = *this;
    *this = start;
    std::vector<std::string> exprs;
    std::vector<double> from, to;
    for (auto& c : cons) {
        exprs.push_back(c.expr);
        double x = c.value; std::string e;
        if (!c.expr.empty() && !evalExpr(c.expr, vars, x, e)) x = c.value;
        from.push_back(c.value); to.push_back(x);
    }
    auto restore = [&] { for (size_t i = 0; i < cons.size(); ++i) cons[i].expr = exprs[i]; };
    auto at = [&](double t) {   // The dimensions get values between the old and the new ones.
        for (size_t i = 0; i < cons.size(); ++i) if (!exprs[i].empty()) {
            char b[40]; std::snprintf(b, sizeof b, "%.17g", from[i] + (to[i] - from[i]) * t); cons[i].expr = b;
        }
    };
    std::function<bool(double, double, int)> go = [&](double t0, double t1, int depth) {
        const Sketch before = *this;
        at(t1);
        SolveResult r = solve(vars);
        if (r.ok && !lineTurned(before, *this)) return true;
        *this = before;
        if (depth >= 12) return false;
        double mid = (t0 + t1) / 2;
        return go(t0, mid, depth + 1) && go(mid, t1, depth + 1);
    };
    bool ok = go(0, 1, 0);
    restore();
    if (!ok) { *this = flipped; return direct; }   // The line must turn, for example a signed distance changes its sign.
    SolveResult r = solve(vars);   // Puts the expressions and their exact values back.
    if (!r.ok) { *this = flipped; return direct; }   // Each step kept the directions. A line can turn more than 90 degrees in many small steps.
    return r;
}
SolveResult Sketch::solveGroup(const std::map<std::string, double>& vars, const Ref* drag, V2 target) {
    SolveResult res;
    std::deque<double> pool;  // A deque keeps the addresses of its items.
    std::vector<double*> unknown;
    auto fixedP = [&](double v) { pool.push_back(v); return &pool.back(); };
    auto freeP = [&](double v) { double* p = fixedP(v); unknown.push_back(p); return p; };
    struct Slot { Geo type; std::vector<GCS::Point> k; GCS::Point p; GCS::Line l; GCS::Circle c; GCS::Arc a; };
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
                s.l.p1 = GCS::Point(x1, y1); s.l.p2 = GCS::Point(x2, y2); break;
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
            case Geo::Spline: for (V2 q : g.pts) { double* x = freeP(q.x); s.k.push_back(GCS::Point(x, freeP(q.y))); } break;
        }
        slot[g.id] = s;
    }
    for (auto& [id, s] : slot) if (s.type == Geo::Arc) sys.addConstraintArcRules(s.a);

    auto point = [&](Ref r) -> GCS::Point* {
        auto it = slot.find(r.geo); if (it == slot.end()) return nullptr;
        Slot& s = it->second;
        switch (s.type) {
            case Geo::Point: return &s.p;
            case Geo::Line: return r.pos == Start ? &s.l.p1 : r.pos == End ? &s.l.p2 : nullptr;
            case Geo::Circle: return r.pos == Center ? &s.c.center : nullptr;
            case Geo::Arc: return r.pos == Start ? &s.a.start : r.pos == End ? &s.a.end : r.pos == Center ? &s.a.center : nullptr;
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
    auto curve = [&](Ref r) -> GCS::Curve* { if (auto* l = line(r)) return l; return circ(r); };
    auto leftOf = [](GCS::Point& p, GCS::Line& l) {
        return (*l.p2.x - *l.p1.x) * (*p.y - *l.p1.y) - (*l.p2.y - *l.p1.y) * (*p.x - *l.p1.x) >= 0;
    };
    std::vector<double> newValue(cons.size());
    for (size_t i = 0; i < cons.size(); ++i) {
        auto& k = cons[i]; const int tag = k.id;
        double val = 0;
        newValue[i] = k.value;
        if (!k.expr.empty()) {
            if (!evalExpr(k.expr, vars, val, res.error)) return res;
            newValue[i] = val;
            bool positive = k.type == Con::Distance || k.type == Con::Radius || k.type == Con::Diameter;
            if (positive && val < 0) { res.error = "The value must not be negative"; return res; }
            if ((k.type == Con::Radius || k.type == Con::Diameter) && val == 0) { res.error = "The value must be more than zero"; return res; }
        }
        double* d = fixedP(k.type == Con::Angle ? val * kPi / 180 : val);
        GCS::Point *pa = point(k.a), *pb = point(k.b), *pc = point(k.c);
        GCS::Line *la = k.a.pos == Edge ? line(k.a) : nullptr, *lb = k.b.pos == Edge ? line(k.b) : nullptr;
        GCS::Circle *ca = k.a.pos == Edge ? circ(k.a) : nullptr, *cb = k.b.pos == Edge ? circ(k.b) : nullptr;
        bool ok = true;
        switch (k.type) {
            case Con::Coincident: if ((ok = pa && pb)) sys.addConstraintP2PCoincident(*pa, *pb, tag); break;
            case Con::PointOnObject:
                if (pa && lb) sys.addConstraintPointOnLine(*pa, *lb, tag);
                else if (pa && cb) sys.addConstraintPointOnCircle(*pa, *cb, tag);
                else ok = false; break;
            case Con::Horizontal:
                if (la) sys.addConstraintHorizontal(*la, tag); else if (pa && pb) sys.addConstraintHorizontal(*pa, *pb, tag); else ok = false; break;
            case Con::Vertical:
                if (la) sys.addConstraintVertical(*la, tag); else if (pa && pb) sys.addConstraintVertical(*pa, *pb, tag); else ok = false; break;
            case Con::Parallel: if ((ok = la && lb)) sys.addConstraintParallel(*la, *lb, tag); break;
            case Con::Perpendicular: if ((ok = la && lb)) sys.addConstraintPerpendicular(*la, *lb, tag); break;
            case Con::Tangent:
                if (pa && pb && k.a.pos != Edge && k.b.pos != Edge) {
                    // The curves touch at their end points. An angle at that point is stable for the solver.
                    GCS::Curve *u = curve(k.a), *w = curve(k.b);
                    if (!(ok = u && w)) break;
                    double e = std::remainder(sys.calculateAngleViaPoint(*u, *w, *pa), 2 * kPi);
                    *d = std::fabs(e) > kPi / 2 ? kPi : 0;
                    sys.addConstraintP2PCoincident(*pa, *pb, tag);
                    sys.addConstraintAngleViaPoint(*u, *w, *pa, d, tag);
                } else if (pa && (lb || cb) && k.a.pos != Edge && curve(k.a)) {
                    // The end point of curve a touches curve b.
                    GCS::Curve* w = curve(k.b);
                    double e = std::remainder(sys.calculateAngleViaPoint(*curve(k.a), *w, *pa), 2 * kPi);
                    *d = std::fabs(e) > kPi / 2 ? kPi : 0;
                    if (lb) sys.addConstraintPointOnLine(*pa, *lb, tag); else sys.addConstraintPointOnCircle(*pa, *cb, tag);
                    sys.addConstraintAngleViaPoint(*curve(k.a), *w, *pa, d, tag);
                } else if (la && cb) sys.addConstraintTangent(*la, *cb, leftOf(cb->center, *la), tag);
                else if (lb && ca) sys.addConstraintTangent(*lb, *ca, leftOf(ca->center, *lb), tag);
                else if (ca && cb) sys.addConstraintTangent(*ca, *cb, tag);
                else ok = false; break;
            case Con::Equal:
                if (la && lb) sys.addConstraintEqualLength(*la, *lb, tag); else if (ca && cb) sys.addConstraintEqual(ca->rad, cb->rad, tag); else ok = false; break;
            case Con::Symmetric:
                if (pa && pb && k.c.pos == Edge && line(k.c)) sys.addConstraintP2PSymmetric(*pa, *pb, *line(k.c), tag);
                else if (pa && pb && pc) sys.addConstraintP2PSymmetric(*pa, *pb, *pc, tag);
                else ok = false; break;
            case Con::Distance:
                if (la && !k.b.geo) sys.addConstraintP2PDistance(la->p1, la->p2, d, tag);
                else if (pa && pb) sys.addConstraintP2PDistance(*pa, *pb, d, tag);
                else if (pa && lb) sys.addConstraintP2LDistance(*pa, *lb, d, leftOf(*pa, *lb), tag);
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
            case Con::Lock:
                if ((ok = pa)) { sys.addConstraintCoordinateX(*pa, fixedP(*pa->x), tag); sys.addConstraintCoordinateY(*pa, fixedP(*pa->y), tag); } break;
        }
        if (!ok) { res.error = "This constraint cannot use the selected geometry"; return res; }
    }
    if (drag) {
        if (GCS::Point* p = point(*drag)) {
            sys.addConstraintCoordinateX(*p, fixedP(target.x), GCS::DefaultTemporaryConstraint);
            sys.addConstraintCoordinateY(*p, fixedP(target.y), GCS::DefaultTemporaryConstraint);
        } else if (GCS::Circle* c = circ(*drag); c && drag->pos == Edge) {
            GCS::Point t(fixedP(target.x), fixedP(target.y));
            sys.addConstraintPointOnCircle(t, *c, GCS::DefaultTemporaryConstraint);
        }
    }
    if (unknown.empty()) { res.ok = true; res.dof = 0; return res; }
    sys.declareUnknowns(unknown);
    sys.initSolution();
    res.dof = sys.dofsNumber();
    sys.getConflicting(res.conflicting);
    sys.getRedundant(res.redundant);
    {   // The solver gives the parameters that it cannot fix. They tell which geometry can move.
        GCS::VEC_pD open; sys.getDependentParams(open);
        std::set<double*> o(open.begin(), open.end());
        auto isFree = [&](Slot& t) {
            auto P = [&](GCS::Point& q) { return o.count(q.x) || o.count(q.y); };
            switch (t.type) {
                case Geo::Point: return P(t.p);
                case Geo::Line: return P(t.l.p1) || P(t.l.p2);
                case Geo::Circle: return P(t.c.center) || o.count(t.c.rad);
                case Geo::Arc: return P(t.a.center) || o.count(t.a.rad) || P(t.a.start) || P(t.a.end);
                case Geo::Spline: for (auto& q : t.k) if (P(q)) return true; return false;
            }
            return false;
        };
        for (auto& [id, t] : slot) if (id > 0 && (sys.isEmptyDiagnoseMatrix() || isFree(t))) res.freeGeos.push_back(id);
    }
    if (!res.conflicting.empty()) { res.error = "Constraints are in conflict"; return res; }
    auto st = GCS::SolveStatus::Failed;
    for (auto alg : {GCS::DogLeg, GCS::LevenbergMarquardt, GCS::BFGS}) {
        st = sys.solve(alg);
        if (st == GCS::SolveStatus::Success || st == GCS::SolveStatus::Converged) break;
    }
    // With drag, the solver cannot always reach the target. The geometry stays correct.
    if (st != GCS::SolveStatus::Success && st != GCS::SolveStatus::Converged) { res.error = "The solver found no solution"; return res; }
    sys.applySolution();
    for (double* p : unknown) if (!std::isfinite(*p)) { res.error = "The solver found no solution"; return res; }
    for (auto& [id, s] : slot) {
        if (s.type == Geo::Line && id > 0 && std::hypot(*s.l.p1.x - *s.l.p2.x, *s.l.p1.y - *s.l.p2.y) < 1e-6) { res.error = "A line has no length"; return res; }
        if (auto* c = id > 0 ? circ({id, Edge}) : nullptr; c && *c->rad < 1e-6) { res.error = "A circle has no radius"; return res; }
    }
    for (auto& g : geos) {
        Slot& s = slot[g.id];
        switch (g.type) {
            case Geo::Point: g.v[0] = *s.p.x; g.v[1] = *s.p.y; break;
            case Geo::Line: g.v[0] = *s.l.p1.x; g.v[1] = *s.l.p1.y; g.v[2] = *s.l.p2.x; g.v[3] = *s.l.p2.y; break;
            case Geo::Circle: g.v[0] = *s.c.center.x; g.v[1] = *s.c.center.y; g.v[2] = *s.c.rad; break;
            case Geo::Arc: g.v[0] = *s.a.center.x; g.v[1] = *s.a.center.y; g.v[2] = *s.a.rad; g.v[3] = *s.a.startAngle; g.v[4] = *s.a.endAngle; break;
            case Geo::Spline: for (size_t i = 0; i < g.pts.size(); ++i) g.pts[i] = {*s.k[i].x, *s.k[i].y}; break;
        }
    }
    for (size_t i = 0; i < cons.size(); ++i) cons[i].value = newValue[i];
    res.ok = true;
    return res;
}

namespace {
bool inSeg(const Geometry& g, V2 p) {
    double dx = g.v[2] - g.v[0], dy = g.v[3] - g.v[1], t = ((p.x - g.v[0]) * dx + (p.y - g.v[1]) * dy) / (dx * dx + dy * dy);
    return t >= -1e-9 && t <= 1 + 1e-9;
}
void lineCircle(const Geometry& l, const Geometry& c, std::vector<V2>& out) {
    double dx = l.v[2] - l.v[0], dy = l.v[3] - l.v[1], fx = l.v[0] - c.v[0], fy = l.v[1] - c.v[1];
    double A = dx * dx + dy * dy, B = 2 * (fx * dx + fy * dy), C = fx * fx + fy * fy - c.v[2] * c.v[2], D = B * B - 4 * A * C;
    if (A == 0 || D < 0) return;
    for (double s : {-1.0, 1.0}) {
        double t = (-B + s * std::sqrt(D)) / (2 * A); V2 p{l.v[0] + t * dx, l.v[1] + t * dy};
        if (t >= -1e-9 && t <= 1 + 1e-9 && onArc(c, p)) out.push_back(p);
    }
}
void intersect(const Geometry& a, const Geometry& b, std::vector<V2>& out) {
    for (auto* g : {&a, &b}) if (g->type == Geo::Point || g->type == Geo::Spline) return;
    if (a.type == Geo::Line && b.type == Geo::Line) {
        double ax = a.v[2] - a.v[0], ay = a.v[3] - a.v[1], bx = b.v[2] - b.v[0], by = b.v[3] - b.v[1], d = ax * by - ay * bx;
        if (std::fabs(d) < 1e-12) return;
        double t = ((b.v[0] - a.v[0]) * by - (b.v[1] - a.v[1]) * bx) / d;
        V2 p{a.v[0] + t * ax, a.v[1] + t * ay};
        if (t >= -1e-9 && t <= 1 + 1e-9 && inSeg(b, p)) out.push_back(p);
    } else if (a.type == Geo::Line) lineCircle(a, b, out);
    else if (b.type == Geo::Line) lineCircle(b, a, out);
    else {
        double d = std::hypot(b.v[0] - a.v[0], b.v[1] - a.v[1]), r = a.v[2], s = b.v[2];
        if (d < 1e-9 || d > r + s || d < std::fabs(r - s)) return;
        double x = (d * d + r * r - s * s) / (2 * d), h = std::sqrt(std::max(0.0, r * r - x * x));
        double ux = (b.v[0] - a.v[0]) / d, uy = (b.v[1] - a.v[1]) / d;
        for (double k : {-h, h}) { V2 p{a.v[0] + x * ux - k * uy, a.v[1] + x * uy + k * ux}; if (onArc(a, p) && onArc(b, p)) out.push_back(p); }
    }
}
}
std::vector<SnapHit> Sketch::snap(V2 p, double radius, int mask, double grid, const V2* anchor) const {
    std::vector<SnapHit> hits;
    auto add = [&](int kind, V2 q, Ref r, int geo2 = 0) {
        double d = dist(p, q);
        if (!(mask & kind) || d > radius) return;
        for (auto& h : hits) if (dist(h.p, q) < 1e-7) return;  // The first kind at one location wins.
        hits.push_back({kind, q, r, d, geo2});
    };
    add(SnapPoint, {0, 0}, {kAxisX, Start});
    for (auto& g : geos) {
        if (g.type == Geo::Point) add(SnapPoint, g.at(Start), {g.id, Start});
        if (g.type == Geo::Line || g.type == Geo::Arc) { add(SnapPoint, g.at(Start), {g.id, Start}); add(SnapPoint, g.at(End), {g.id, End}); }
        if (g.type == Geo::Spline) for (size_t i = 0; i < g.pts.size(); ++i) add(SnapPoint, g.pts[i], {g.id, i == 0 ? Start : i + 1 == g.pts.size() ? End : Knot + (int)i});
    }
    for (auto& g : geos) {
        if (g.type == Geo::Circle || g.type == Geo::Arc) add(SnapCenter, g.at(Center), {g.id, Center});
        if (g.type == Geo::Line) add(SnapMid, g.at(Center), {g.id, Edge});
        if (g.type == Geo::Arc) { double m = g.v[3] + norm2pi(g.v[4] - g.v[3]) / 2; add(SnapMid, {g.v[0] + g.v[2] * std::cos(m), g.v[1] + g.v[2] * std::sin(m)}, {g.id, Edge}); }
    }
    // A long sketch has many pairs. Test only the curves that are near p.
    std::vector<std::pair<const Geometry*, V2>> close;
    for (auto& g : geos) {
        if (g.type == Geo::Point || g.type == Geo::Spline) continue;
        V2 q;
        if (g.type == Geo::Line) {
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
        if (g->type == Geo::Line) continue;
        for (int i = 0; i < 4; ++i) { V2 k{g->v[0] + g->v[2] * std::cos(i * kPi / 2), g->v[1] + g->v[2] * std::sin(i * kPi / 2)}; if (onArc(*g, k)) add(SnapQuadrant, k, {g->id, Edge}); }
    }
    if (anchor) for (auto& [g, q] : close) {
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
int Sketch::addSpline(const std::vector<V2>& pts) {
    std::vector<V2> q;
    for (V2 p : pts) if (q.empty() || dist(q.back(), p) > 1e-6) q.push_back(p);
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
int Sketch::addFillet(int ia, int ib, double r) {
    Geometry *a = geo(ia), *b = geo(ib);
    if (!a || !b || ia == ib || a->type != Geo::Line || b->type != Geo::Line || r < 1e-6) return 0;
    int ea = 0, eb = 0;
    for (int i : {Start, End}) for (int j : {Start, End}) if (dist(a->at(i), b->at(j)) < 1e-5) { ea = i; eb = j; }
    if (!ea) return 0;
    V2 k = a->at(ea), pa = a->at(3 - ea), pb = b->at(3 - eb);
    double la = dist(k, pa), lb = dist(k, pb);
    V2 u{(pa.x - k.x) / la, (pa.y - k.y) / la}, w{(pb.x - k.x) / lb, (pb.y - k.y) / lb};
    double ang = std::acos(std::clamp(u.x * w.x + u.y * w.y, -1.0, 1.0));
    if (ang < 1e-3 || kPi - ang < 1e-3) return 0;
    double t = r / std::tan(ang / 2);
    if (t >= la - 1e-6 || t >= lb - 1e-6) return 0;
    V2 ta{k.x + u.x * t, k.y + u.y * t}, tb{k.x + w.x * t, k.y + w.y * t};
    double h = r / std::sin(ang / 2), bx = u.x + w.x, by = u.y + w.y, bl = std::hypot(bx, by);
    V2 o{k.x + bx / bl * h, k.y + by / bl * h};
    // The corner moves, so the old constraints between the two end points cannot stay.
    cons.erase(std::remove_if(cons.begin(), cons.end(), [&](const Constraint& c) {
        auto at = [&](Ref q) { return (q.geo == ia && q.pos == ea) || (q.geo == ib && q.pos == eb); };
        return at(c.a) || at(c.b) || at(c.c) || ((c.a.geo == ia || c.a.geo == ib) && !c.b.geo && (c.type == Con::Distance || c.type == Con::DistanceX || c.type == Con::DistanceY));
    }), cons.end());
    auto set = [](Geometry* g, int e, V2 p) { g->v[e == Start ? 0 : 2] = p.x; g->v[e == Start ? 1 : 3] = p.y; };
    set(a, ea, ta); set(b, eb, tb);
    double aa = std::atan2(ta.y - o.y, ta.x - o.x), ab = std::atan2(tb.y - o.y, tb.x - o.x);
    bool fwd = norm2pi(ab - aa) < kPi;
    int id = fwd ? addArc(o, r, aa, ab) : addArc(o, r, ab, aa);  // This call can move the items of geos.
    addConstraint(Con::Tangent, {ia, ea}, {id, fwd ? Start : End});
    addConstraint(Con::Tangent, {ib, eb}, {id, fwd ? End : Start});
    return id;
}
bool Sketch::trim(int id, V2 p) {
    const Geometry* g = geo(id);
    if (!g || g->type == Geo::Point || g->type == Geo::Spline) return false;
    const Geometry o = *g;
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
    auto touch = [&](int gid, int pos, int other) { addConstraint(Con::PointOnObject, {gid, pos}, {other, Edge}); };
    auto lerp = [&](double k) { return V2{o.v[0] + k * (o.v[2] - o.v[0]), o.v[1] + k * (o.v[3] - o.v[1])}; };
    if (o.type == Geo::Circle) {
        if (!lo) lo = &cut.back();
        if (!hi) hi = &cut.front();
        auto l = *lo, h = *hi;
        removeGeo(id);
        int n = addArc({o.v[0], o.v[1]}, o.v[2], h.first, l.first);
        if (!n) return true;
        touch(n, Start, h.second); touch(n, End, l.second);
        return true;
    }
    auto dropAt = [&](int pos) {
        cons.erase(std::remove_if(cons.begin(), cons.end(), [&](const Constraint& c) {
            for (Ref r : {c.a, c.b, c.c}) if (r.geo == id && r.pos == pos) return true;
            return c.a.geo == id && !c.b.geo && (c.type == Con::Distance || c.type == Con::DistanceX || c.type == Con::DistanceY);
        }), cons.end());
    };
    auto l = lo ? *lo : std::pair<double, int>{0, 0}, h = hi ? *hi : std::pair<double, int>{full, 0};
    Geometry* m = geo(id);
    if (!lo) {         // The start part goes away.
        dropAt(Start);
        if (o.type == Geo::Line) { V2 q = lerp(h.first); m->v[0] = q.x; m->v[1] = q.y; } else m->v[3] = base + h.first;
        touch(id, Start, h.second);
    } else if (!hi) {  // The end part goes away.
        dropAt(End);
        if (o.type == Geo::Line) { V2 q = lerp(l.first); m->v[2] = q.x; m->v[3] = q.y; } else m->v[4] = base + l.first;
        touch(id, End, l.second);
    } else {           // The middle part goes away. The end part becomes a new curve.
        std::vector<Constraint> moved;
        for (auto& c : cons) for (Ref r : {c.a, c.b, c.c}) if (r.geo == id && r.pos == End) { moved.push_back(c); break; }
        dropAt(End);
        m = geo(id);
        int n;
        if (o.type == Geo::Line) {
            V2 q = lerp(l.first); m->v[2] = q.x; m->v[3] = q.y;
            n = addLine(lerp(h.first), o.at(End));
            addConstraint(Con::Parallel, {id, Edge}, {n, Edge});
        } else {
            m->v[4] = base + l.first;
            n = addArc({o.v[0], o.v[1]}, o.v[2], base + h.first, o.v[4]);
            addConstraint(Con::Coincident, {id, Center}, {n, Center}); addConstraint(Con::Equal, {id, Edge}, {n, Edge});
        }
        geo(n)->construction = o.construction;
        for (auto c : moved) if (c.type == Con::Coincident || c.type == Con::PointOnObject || c.type == Con::Tangent) {
            for (Ref* r : {&c.a, &c.b, &c.c}) if (r->geo == id) r->geo = n;
            addConstraint(c.type, c.a, c.b, c.c, c.expr);
        }
        touch(id, End, l.second); touch(n, Start, h.second);
    }
    return true;
}
std::vector<int> Sketch::mirror(const std::vector<int>& ids, Ref axis) {
    V2 p{0, 0}, d{1, 0};
    if (axis.geo == kAxisY) d = {0, 1};
    else if (axis.geo > 0) {
        const Geometry* l = geo(axis.geo);
        if (!l || l->type != Geo::Line) return {};
        p = l->at(Start); double n = dist(l->at(Start), l->at(End)); d = {(l->v[2] - l->v[0]) / n, (l->v[3] - l->v[1]) / n};
    }
    auto m = [&](V2 q) { double t = (q.x - p.x) * d.x + (q.y - p.y) * d.y; return V2{2 * (p.x + t * d.x) - q.x, 2 * (p.y + t * d.y) - q.y}; };
    double ad = 2 * std::atan2(d.y, d.x);
    std::vector<int> out;
    for (int id : ids) {
        const Geometry* g = geo(id);
        if (!g || id == axis.geo) continue;
        Geometry n = *g; n.id = nextId++;
        auto sym = [&](int a, int b) { addConstraint(Con::Symmetric, {id, a}, {n.id, b}, axis); };
        switch (n.type) {
            case Geo::Point: { V2 q = m(g->at(Start)); n.v[0] = q.x; n.v[1] = q.y; sym(Start, Start); break; }
            case Geo::Line: { V2 q = m(g->at(Start)), r = m(g->at(End)); n.v[0] = q.x; n.v[1] = q.y; n.v[2] = r.x; n.v[3] = r.y; sym(Start, Start); sym(End, End); break; }
            case Geo::Circle: { V2 q = m(g->at(Center)); n.v[0] = q.x; n.v[1] = q.y; sym(Center, Center); addConstraint(Con::Equal, {id, Edge}, {n.id, Edge}); break; }
            case Geo::Arc: {
                V2 q = m(g->at(Center)); n.v[0] = q.x; n.v[1] = q.y;
                n.v[3] = norm2pi(ad - g->v[4]); n.v[4] = n.v[3] + norm2pi(g->v[4] - g->v[3]);
                sym(Start, End); sym(End, Start); addConstraint(Con::Equal, {id, Edge}, {n.id, Edge}); break;
            }
            case Geo::Spline: for (size_t i = 0; i < n.pts.size(); ++i) { n.pts[i] = m(g->pts[i]); sym(Knot + (int)i, Knot + (int)i); } break;
        }
        geos.push_back(n); out.push_back(n.id);
    }
    return out;
}
std::vector<int> Sketch::polar(const std::vector<int>& ids, V2 c, int count, double total) {
    std::vector<int> out;
    if (count < 2 || count > 360) return out;
    double step = total * kPi / 180 / (std::fabs(std::fabs(total) - 360) < 1e-9 ? count : count - 1);
    for (int i = 1; i < count; ++i) {
        double t = step * i, cs = std::cos(t), sn = std::sin(t);
        auto r = [&](V2 q) { return V2{c.x + (q.x - c.x) * cs - (q.y - c.y) * sn, c.y + (q.x - c.x) * sn + (q.y - c.y) * cs}; };
        for (int id : ids) {
            const Geometry* g = geo(id); if (!g) continue;
            Geometry n = *g; n.id = nextId++;
            V2 q = r({g->v[0], g->v[1]}); n.v[0] = q.x; n.v[1] = q.y;
            if (n.type == Geo::Line) { V2 e = r(g->at(End)); n.v[2] = e.x; n.v[3] = e.y; addConstraint(Con::Equal, {id, Edge}, {n.id, Edge}); }
            if (n.type == Geo::Circle) addConstraint(Con::Equal, {id, Edge}, {n.id, Edge});
            if (n.type == Geo::Arc) { double sw = norm2pi(g->v[4] - g->v[3]); n.v[3] = norm2pi(g->v[3] + t); n.v[4] = n.v[3] + sw; addConstraint(Con::Equal, {id, Edge}, {n.id, Edge}); }
            for (V2& p : n.pts) p = r(p);
            geos.push_back(n); out.push_back(n.id);
        }
    }
    return out;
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
std::vector<int> Sketch::offset(const std::vector<int>& ids, double d) {
    // Puts the curves in the order of a chain. Then moves each curve and connects the moved curves again.
    struct Item { Geometry g; bool rev; };
    std::vector<Geometry> todo;
    for (int id : ids) if (auto* g = geo(id); g && g->type != Geo::Point && g->type != Geo::Spline) todo.push_back(*g);
    std::vector<int> out;
    if (std::fabs(d) < 1e-9) return out;
    for (size_t i = 0; i < todo.size();) {
        if (todo[i].type != Geo::Circle) { ++i; continue; }
        double r = todo[i].v[2] + d;
        if (r > 1e-6) { int n = addCircle(todo[i].at(Center), r); out.push_back(n); addConstraint(Con::Coincident, {todo[i].id, Center}, {n, Center}); }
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
        std::vector<int> made;
        for (size_t i = 0; i < n; ++i) {   // A curve that changes its direction is too small for this offset.
            if (mv[i].type == Geo::Line && (mv[i].v[2] - mv[i].v[0]) * (ch[i].g.v[2] - ch[i].g.v[0]) + (mv[i].v[3] - mv[i].v[1]) * (ch[i].g.v[3] - ch[i].g.v[1]) <= 0) return {};
            mv[i].id = nextId++; mv[i].construction = false; geos.push_back(mv[i]); made.push_back(mv[i].id);
            if (mv[i].type == Geo::Line) addConstraint(Con::Parallel, {ch[i].g.id, Edge}, {mv[i].id, Edge});
            else addConstraint(Con::Coincident, {ch[i].g.id, Center}, {mv[i].id, Center});
        }
        for (size_t i = 0; i + (closed ? 0 : 1) < n; ++i) { size_t j = (i + 1) % n; addConstraint(Con::Coincident, {made[i], ch[i].rev ? Start : End}, {made[j], ch[j].rev ? End : Start}); }
        out.insert(out.end(), made.begin(), made.end());
    }
    return out;
}

bool Sketch::updateExternal(int id, const Geometry& now, const EdgeSig& sig) {
    Geometry* g = geo(id);
    if (!g || g->type != now.type || g->pts.size() != now.pts.size()) return false;
    double change = 0;
    for (int i = 0; i < 5; ++i) { double d = std::fabs(g->v[i] - now.v[i]); if (i > 2) d = std::fabs(std::remainder(d, 2 * kPi)); change = std::max(change, d); }
    for (size_t i = 0; i < now.pts.size(); ++i) change = std::max(change, dist(g->pts[i], now.pts[i]));
    if (change < 1e-7) return false;
    for (int i = 0; i < 5; ++i) g->v[i] = now.v[i];
    g->pts = now.pts; g->ext = sig;
    for (auto& c : cons) if (c.a.geo == id && c.type == Con::Radius && !c.b.geo) { char b[40]; std::snprintf(b, sizeof b, "%.12g", now.v[2]); c.expr = b; }
    return true;
}
}
