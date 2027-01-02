// SPDX-License-Identifier: LGPL-2.1-or-later
// "Complete sketch": finds the constraints that the geometry already obeys, then the sizes that are still necessary.
#include "sketch.h"
#include "edge_dims.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <numbers>
#include <set>
#include <tuple>
namespace vrcad {
namespace {
constexpr double kTouch = 2e-3;    // mm. Geometry with a smaller error agrees with a constraint.
constexpr double kTurn = 2e-4;     // The same for a direction, in radians
constexpr double kMoved = 2e-2;    // mm. A step that moves a point more than this has no effect.
constexpr size_t kMany = 150;      // With more curves, sizes start at the origin. Then the solver can divide the sketch into small groups.
double dist(V2 a, V2 b) { return std::hypot(a.x - b.x, a.y - b.y); }
Constraint wish(Con t, Ref a, Ref b = {}) { Constraint k; k.type = t; k.a = a; k.b = b; return k; }
bool isRound(const Geometry& g) { return g.type == Geo::Circle || g.type == Geo::Arc; }
V2 lineDir(const Geometry& g) { const double x = g.v[2] - g.v[0], y = g.v[3] - g.v[1], n = std::max(1e-12, std::hypot(x, y)); return {x / n, y / n}; }
bool level(const Geometry& g) { return g.type == Geo::Line && std::fabs(g.v[3] - g.v[1]) < kTouch; }
bool upright(const Geometry& g) { return g.type == Geo::Line && std::fabs(g.v[2] - g.v[0]) < kTouch; }
double size(const Geometry& g) { return g.type == Geo::Line ? std::hypot(g.v[2] - g.v[0], g.v[3] - g.v[1]) : g.v[2]; }
std::vector<int> points(const Geometry& g) {
    switch (g.type) {
        case Geo::Point: return {Start};
        case Geo::Line: return {Start, End};
        case Geo::Circle: return {Center};
        case Geo::Arc: return {Center, Start, End};
        case Geo::Ellipse: return g.part() ? std::vector<int>{Center, Start, End, Knot, Knot + 1} : std::vector<int>{Center, Start, End};
        case Geo::Spline: break;
    }
    std::vector<int> out{Start, End}; for (size_t i = 1; i + 1 < g.pts.size(); ++i) out.push_back(Knot + (int)i); return out;
}
// The direction of a line or an arc at one end
V2 endDir(const Geometry& g, int pos) {
    if (g.type == Geo::Line) return lineDir(g);
    const V2 p = g.at(pos); const double n = std::max(1e-12, dist(p, {g.v[0], g.v[1]})); return {-(p.y - g.v[1]) / n, (p.x - g.v[0]) / n};
}
struct Spot { Ref r; V2 p; };
// The points of the sketch. Points with the same root are connected.
struct Spots {
    std::vector<Spot> all; std::map<std::pair<int, int>, size_t> at; std::vector<size_t> up;
    explicit Spots(const Sketch& s) {
        add({kAxisX, Start}, {0, 0}); for (auto& g : s.geos) for (int q : points(g)) add({g.id, q}, g.at(q));
        for (auto& k : s.cons) if (k.type == Con::Coincident) join(k.a, k.b);
    }
    void add(Ref r, V2 p) { at[{r.geo, r.pos}] = all.size(); up.push_back(all.size()); all.push_back({r, p}); }
    size_t root(size_t i) { while (up[i] != i) i = up[i] = up[up[i]]; return i; }
    size_t root(Ref r) { auto i = at.find({r.geo, r.pos}); return i == at.end() ? (size_t)-1 : root(i->second); }
    bool join(Ref a, Ref b) { const size_t i = root(a), j = root(b); if (i == (size_t)-1 || j == (size_t)-1 || i == j) return false; up[std::max(i, j)] = std::min(i, j); return true; }
};
}
Sketch::Completed Sketch::complete(const std::map<std::string, double>& vars, const std::set<int>& ids, bool constraints, bool sizes) {
    Completed out; out.result = solve(vars); SolveResult& r = out.result; if (!r.ok) return out;
    const int first = nextId; auto in = [&](int id) { return id < 0 || ids.empty() || ids.count(id); };
    std::set<int> open; auto see = [&] { open = std::set<int>(r.freeGeos.begin(), r.freeGeos.end()); }; see();
    auto use = [&](int a, int b = -1) { return in(a) && in(b) && (open.count(a) || open.count(b)); };
    auto step = [&](const Wish& w) {
        if (w.empty() || !r.dof) return;
        const Wish good = independentOf(w, vars, 1e-3); if (good.empty()) return;
        const Sketch was = *this; const int from = nextId; SolveResult q = addWishes(good, vars);
        // Near a special position, the next solve can find that a new constraint is redundant. Then it goes away.
        for (int i = 0; i < 3 && q.ok; ++i) { q = solve(vars); std::set<int> no; for (int k : q.redundant) if (k >= from) no.insert(k); if (no.empty()) break; for (int k : no) removeConstraint(k); q = solve(vars); }
        bool ok = q.ok && q.redundant.size() <= r.redundant.size();
        for (size_t i = 0; ok && i < geos.size(); ++i) for (int p : points(geos[i])) ok = ok && dist(geos[i].at(p), was.geos[i].at(p)) < kMoved;
        if (ok) { r = q; see(); } else *this = was;
    };
    const bool many = geos.size() > kMany;
    // In a large sketch, equal and parallel lines must be in the same connected part. If not, all parts become one large group.
    std::map<int, int> part; auto parts = [&] {
        part.clear(); if (!many) return;
        for (auto& g : geos) part[g.id] = g.id; auto root = [&](int i) { while (part[i] != i) i = part[i] = part[part[i]]; return i; };
        for (auto& k : cons) for (int a : {k.b.geo, k.c.geo}) if (k.a.geo > 0 && a > 0) part[root(k.a.geo)] = root(a);
        for (auto& g : geos) part[g.id] = root(g.id);
    };
    if (constraints) {
        {   // Points at the same position
            Spots s(*this); Wish w; auto sorted = s.all; std::sort(sorted.begin(), sorted.end(), [](auto& a, auto& b) { return a.p.x < b.p.x; });
            for (size_t i = 0; i < sorted.size(); ++i) for (size_t j = i + 1; j < sorted.size() && sorted[j].p.x - sorted[i].p.x < kTouch; ++j)
                if (Spot a = sorted[i], b = sorted[j]; a.r.geo != b.r.geo && dist(a.p, b.p) < kTouch && use(a.r.geo, b.r.geo)) { if (b.r.geo < 0) std::swap(a, b); if (s.join(a.r, b.r)) w.push_back(wish(Con::Coincident, a.r, b.r)); }
            step(w);
        }
        { Wish w; for (auto& g : geos) if (use(g.id) && size(g) > 10 * kTouch) { if (level(g)) w.push_back(wish(Con::Horizontal, {g.id, Edge})); else if (upright(g)) w.push_back(wish(Con::Vertical, {g.id, Edge})); } step(w); }
        {   // Points on an axis, on a line, on a circle or on an arc
            Spots s(*this); Wish w; std::set<size_t> axis[2];
            auto ends = [&](const Geometry& g, size_t root) { for (int q : points(g)) if (s.root(Ref{g.id, q}) == root) return true; return false; };
            for (size_t i = 1; i < s.all.size(); ++i) {
                const Spot& t = s.all[i]; const size_t root = s.root(i); if (root == 0 || !in(t.r.geo)) continue;
                if (use(t.r.geo)) for (int k : {0, 1}) if (std::fabs(k ? t.p.x : t.p.y) < kTouch && axis[k].insert(root).second) w.push_back(wish(Con::PointOnObject, t.r, {k ? kAxisY : kAxisX, Edge}));
                if (root != i || geos.size() > 1000) continue;   // One point of each set is sufficient.
                for (auto& g : geos) {
                    if (g.id == t.r.geo || !use(t.r.geo, g.id)) continue;
                    bool on = false;
                    if (g.type == Geo::Line) { const V2 d = lineDir(g); const double x = t.p.x - g.v[0], y = t.p.y - g.v[1], a = x * d.x + y * d.y; on = std::fabs(x * d.y - y * d.x) < kTouch && a > 0 && a < size(g); }
                    else if (isRound(g) && std::fabs(dist(t.p, {g.v[0], g.v[1]}) - g.v[2]) < kTouch) on = g.type == Geo::Circle || arcSpan(g.v[3], std::atan2(t.p.y - g.v[1], t.p.x - g.v[0])) < g.v[4] - g.v[3];
                    if (on && !ends(g, root)) w.push_back(wish(Con::PointOnObject, t.r, {g.id, Edge}));
                }
            }
            step(w);
        }
        {   // Smooth ends, then lines and circles that touch
            Spots s(*this); Wish w; std::map<size_t, std::vector<Ref>> ends;
            for (auto& g : geos) if (g.type == Geo::Line || g.type == Geo::Arc) for (int q : {Start, End}) ends[s.root(Ref{g.id, q})].push_back({g.id, q});
            for (auto& [root, l] : ends) for (size_t i = 0; i < l.size(); ++i) for (size_t j = i + 1; j < l.size(); ++j) {
                const Geometry &a = *geo(l[i].geo), &b = *geo(l[j].geo); if (a.id == b.id || (a.type == Geo::Line && b.type == Geo::Line) || !use(a.id, b.id)) continue;
                const V2 u = endDir(a, l[i].pos), v = endDir(b, l[j].pos); if (std::fabs(u.x * v.y - u.y * v.x) < kTurn) w.push_back(wish(Con::Tangent, l[i], l[j]));
            }
            if (geos.size() <= 1000) for (auto& c : geos) if (c.type == Geo::Circle) for (auto& g : geos) {
                if (g.id == c.id || !use(g.id, c.id)) continue;
                const V2 o{c.v[0], c.v[1]};
                if (g.type == Geo::Line) { const V2 d = lineDir(g); const double x = o.x - g.v[0], y = o.y - g.v[1], a = x * d.x + y * d.y; if (std::fabs(std::fabs(x * d.y - y * d.x) - c.v[2]) < kTouch && a > 0 && a < size(g)) w.push_back(wish(Con::Tangent, {g.id, Edge}, {c.id, Edge})); }
                else if (g.type == Geo::Circle && g.id > c.id) { const double D = dist(o, {g.v[0], g.v[1]}); if (D > kTouch && (std::fabs(D - c.v[2] - g.v[2]) < kTouch || std::fabs(D - std::fabs(c.v[2] - g.v[2])) < kTouch)) w.push_back(wish(Con::Tangent, {c.id, Edge}, {g.id, Edge})); }
            }
            step(w);
        }
        {   // Parallel lines, each to the first one of its direction. Then the directions that are perpendicular.
            parts(); std::vector<const Geometry*> dir; Wish w, p; const auto old = geos;
            for (auto& g : old) if (g.type == Geo::Line && !level(g) && !upright(g) && in(g.id) && size(g) > 10 * kTouch) {
                const V2 d = lineDir(g); auto cross = [&](const Geometry* h) { const V2 e = lineDir(*h); return part[h->id] != part[g.id] ? 9 : std::fabs(d.x * e.y - d.y * e.x); }; auto dot = [&](const Geometry* h) { const V2 e = lineDir(*h); return part[h->id] != part[g.id] ? 9 : std::fabs(d.x * e.x + d.y * e.y); };
                if (auto h = std::find_if(dir.begin(), dir.end(), [&](auto* h) { return cross(h) < kTurn; }); h != dir.end()) { if (use((*h)->id, g.id)) w.push_back(wish(Con::Parallel, {(*h)->id, Edge}, {g.id, Edge})); continue; }
                if (auto h = std::find_if(dir.begin(), dir.end(), [&](auto* h) { return dot(h) < kTurn; }); h != dir.end() && use((*h)->id, g.id)) p.push_back(wish(Con::Perpendicular, {(*h)->id, Edge}, {g.id, Edge}));
                dir.push_back(&g);
            }
            step(w); step(p);
        }
        {   // Equal circles and lines, each to the first one of its size
            std::vector<const Geometry*> l; for (auto& g : geos) if ((isRound(g) || (g.type == Geo::Line && g.text.empty())) && in(g.id)) l.push_back(&g);
            std::stable_sort(l.begin(), l.end(), [&](auto* a, auto* b) { return std::tuple(part[a->id], !isRound(*a), size(*a)) < std::tuple(part[b->id], !isRound(*b), size(*b)); });
            Wish w; for (size_t i = 0; i < l.size();) { size_t j = i + 1; for (; j < l.size() && part[l[j]->id] == part[l[i]->id] && isRound(*l[j]) == isRound(*l[i]) && size(*l[j]) - size(*l[i]) < kTouch; ++j) if (use(l[i]->id, l[j]->id)) w.push_back(wish(Con::Equal, {l[i]->id, Edge}, {l[j]->id, Edge})); i = j; }
            step(w);
        }
    }
    if (sizes) {
        Wish w; const Spots s(*this);
        auto dim = [&](Con t, Ref a, Ref b = {}) {
            Constraint k = wish(t, a, b); const std::string e = control(k); if (e.empty()) return;
            char text[48]; const bool inner = e.starts_with("180 - ("); const double v = std::strtod(e.c_str() + (inner ? 7 : 0), nullptr);
            if (!inner && v < kTouch) return;
            std::snprintf(text, sizeof text, inner ? "180 - (%.12g)" : "%.12g", std::round(v * 1e6) / 1e6); k.expr = text; w.push_back(k);
        };
        for (auto& g : geos) if (use(g.id)) { if (g.type == Geo::Circle) dim(Con::Diameter, {g.id, Edge}); else if (g.type == Geo::Arc) dim(Con::Radius, {g.id, Edge}); else if (g.type == Geo::Ellipse) { dim(Con::Distance, {g.id, Center}, {g.id, Start}); dim(Con::Distance, {g.id, Center}, {g.id, End}); } }
        for (auto& g : geos) if (use(g.id) && (level(g) || upright(g) || !g.text.empty())) dim(Con::Distance, {g.id, Edge});
        for (auto& g : geos) if (use(g.id) && g.type == Geo::Line && !level(g) && !upright(g)) if (const V2 d = lineDir(g); std::fabs(std::remainder(std::atan2(d.y, d.x) * 180 / std::numbers::pi, 15)) < 0.01) { dim(Con::Angle, {kAxisX, Edge}, {g.id, Edge}); dim(Con::Distance, {g.id, Edge}); }
        // The positions start at the lower left corner. The corner gets its distance from the origin.
        Spot base = s.all[0]; bool fixed = false;
        for (size_t i = 1; i < s.all.size(); ++i) fixed = fixed || (dist(s.all[i].p, {0, 0}) < kTouch && geo(s.all[i].r.geo)->type == Geo::Line);
        if (!fixed && !many) { double best = 1e300; for (auto& t : s.all) if (t.r.geo > 0 && in(t.r.geo) && !geo(t.r.geo)->construction && t.r.pos != Center) if (const double v = t.p.x + t.p.y; v < best - kTouch) { best = v; base = t; } }
        auto place = [&](const Spot& from, const Spot& to) {
            const double x = to.p.x - from.p.x, y = to.p.y - from.p.y;
            auto one = [&](double d, Con size, Con same, int axis) { if (std::fabs(d) >= kTouch) dim(size, from.r, to.r); else if (constraints) w.push_back(from.r.geo < 0 ? wish(Con::PointOnObject, to.r, {axis, Edge}) : wish(same, from.r, to.r)); };
            one(x, Con::DistanceX, Con::Vertical, kAxisY); one(y, Con::DistanceY, Con::Horizontal, kAxisX);
        };
        if (base.r.geo > 0) place(s.all[0], base);
        // A point at the same height as an earlier point needs no size.
        for (const bool center : {true, false}) { std::vector<Spot> before; for (size_t i = 1; i < s.all.size(); ++i) {
            const Spot& t = s.all[i]; if ((t.r.pos == Center) != center || !use(t.r.geo)) continue;
            const Geometry& g = *geo(t.r.geo); if (g.type == Geo::Spline && g.pts.size() > 12) continue;   // A long spline would get a size for each point. It stays free.
            if (constraints && !many) for (const bool x : {true, false}) if (auto k = std::find_if(before.begin(), before.end(), [&](auto& q) { return q.r.geo != t.r.geo && std::fabs(x ? q.p.x - t.p.x : q.p.y - t.p.y) < kTouch; }); k != before.end()) w.push_back(wish(x ? Con::Vertical : Con::Horizontal, k->r, t.r));
            before.push_back(t); place(base, t);
        } }
        step(w);
    }
    for (auto& k : cons) if (k.id >= first) { const bool size = !k.expr.empty(); k.weak = size; (size ? out.sizes : out.constraints).push_back(k.id); }
    return out;
}
// New constraints that do not agree with the weak sizes: removes those that are not necessary after it. Gives their ids.
std::vector<int> Sketch::dropWeak(const Wish& add, const std::map<std::string, double>& vars) {
    Sketch t = *this; Wish weak; std::vector<int> id, gone;
    std::erase_if(t.cons, [&](auto& k) { if (!k.weak) return false; weak.push_back(k); id.push_back(k.id); return true; });
    if (weak.empty()) return {};
    for (auto& k : add) t.addConstraint(k.type, k.a, k.b, k.c, k.expr);
    const int first = t.nextId; for (auto& k : weak) k.id = first + (int)(&k - weak.data());
    std::set<int> good; for (auto& k : t.independentOf(weak, vars)) good.insert(k.id);
    for (size_t i = 0; i < weak.size(); ++i) if (!good.count(weak[i].id)) gone.push_back(id[i]);
    for (int g : gone) removeConstraint(g);
    return gone;
}
}
