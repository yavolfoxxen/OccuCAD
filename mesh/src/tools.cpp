// SPDX-License-Identifier: LGPL-2.1-or-later
// The tools that change a mesh
#include "mesh.h"
#include <algorithm>
#include <functional>
#include <numeric>
namespace occumesh {
using Way = std::pair<int, int>;                        // An edge with its direction
static std::vector<char> looseOf(const Mesh& m) { std::vector<char> l(m.points.size(), 1); for (auto& f : m.faces) for (int i : f) l[(size_t)i] = 0; return l; }
static V at(const Mesh& m, int i) { return m.points[(size_t)i]; }
static void needFaces(const Selection& s) { if (s.kind != Kind::Face || s.faces.empty()) throw Error("Select one face or more"); }

// Edges that are gone cannot be sharp.
static void trimSharp(Mesh& m) { if (m.sharp.empty()) return; std::set<Edge> r; for (auto& f : m.faces) for (size_t i = 0; i < f.size(); ++i) if (const Edge e = edgeOf(f[i], f[(i + 1) % f.size()]); m.sharp.count(e)) r.insert(e); m.sharp = r; }
// The last test of a tool: it must not open a closed mesh. This can occur if some parts of the mesh touch only at a point or have no thickness.
static void mustStay(const Mesh& was, const Mesh& now) { const Check a = check(was), b = check(now); if ((a.closed() && !b.closed()) || (!a.crowded && b.crowded)) throw Error("This tool cannot change these elements, because some parts of the mesh touch there"); }
// The connected groups of the selected faces
static std::vector<std::vector<int>> groupsOf(const Mesh& m, const std::set<int>& faces, bool each) {
    std::vector<std::vector<int>> r; if (each) { for (int f : faces) r.push_back({f}); return r; }
    std::map<Edge, std::vector<int>> of; for (int f : faces) { auto& c = m.faces[(size_t)f]; for (size_t i = 0; i < c.size(); ++i) of[edgeOf(c[i], c[(i + 1) % c.size()])].push_back(f); }
    std::set<int> seen;
    for (int s : faces) if (seen.insert(s).second) {
        std::vector<int> g{s}; for (size_t k = 0; k < g.size(); ++k) { auto& c = m.faces[(size_t)g[k]]; for (size_t i = 0; i < c.size(); ++i) for (int o : of[edgeOf(c[i], c[(i + 1) % c.size()])]) if (seen.insert(o).second) g.push_back(o); }
        r.push_back(g);
    }
    return r;
}
// The border of a group: the edges with their direction, and their face
static std::map<Way, int> borderOf(const Mesh& m, const std::vector<int>& g) {
    std::map<Way, int> all, r; for (int f : g) { auto& c = m.faces[(size_t)f]; for (size_t i = 0; i < c.size(); ++i) all[{c[i], c[(i + 1) % c.size()]}] = f; }
    for (auto& [w, f] : all) if (!all.count({w.second, w.first})) r[w] = f;
    return r;
}
// Gives the group its own points along the border, and makes the faces between the old and the new border. The result: old point to new point.
static std::map<int, int> split(Mesh& m, const std::vector<int>& g, const std::map<Way, int>& border) {
    std::map<int, int> now; for (auto& [w, f] : border) for (int i : {w.first, w.second}) if (now.try_emplace(i, (int)m.points.size()).second) m.points.push_back(at(m, i));
    std::set<Edge> sharp; for (auto& e : m.sharp) { auto a = now.find(e.first), b = now.find(e.second); if (a != now.end() || b != now.end()) sharp.insert(edgeOf(a == now.end() ? e.first : a->second, b == now.end() ? e.second : b->second)); }
    for (int f : g) for (int& i : m.faces[(size_t)f]) if (auto k = now.find(i); k != now.end()) i = k->second;
    for (auto& [w, f] : border) m.faces.push_back({w.first, w.second, now[w.second], now[w.first]});
    m.sharp.insert(sharp.begin(), sharp.end()); return now;
}
void extrude(Mesh& in, Selection& sel, double d, bool each) {
    Mesh m = in; const auto loose = looseOf(m);
    if (sel.kind == Kind::Edge) {   // Open edges become new faces.
        const Topology t(m); std::map<int, int> now; Selection s; s.kind = Kind::Edge; std::map<int, V> way; std::vector<Way> ways;
        if (sel.edges.empty()) throw Error("Select one edge or more");
        for (auto& e : sel.edges) { auto& f = t.edges.at(e); if (f.size() != 1) throw Error("Only an open edge can make a new face. Select faces for a closed mesh"); auto& c = m.faces[(size_t)f[0]]; Way w{e.first, e.second}; for (size_t i = 0; i < c.size(); ++i) if (c[i] == e.second && c[(i + 1) % c.size()] == e.first) w = {e.second, e.first}; ways.push_back(w);
            const V out = unit(cross(at(m, w.second) - at(m, w.first), m.normal((size_t)f[0]))); way[w.first] += out; way[w.second] += out; }
        for (auto& [i, v] : way) { now[i] = (int)m.points.size(); m.points.push_back(at(m, i) + unit(v) * d); }
        for (auto w : ways) { m.faces.push_back({w.second, w.first, now[w.first], now[w.second]}); s.edges.insert(edgeOf(now[w.first], now[w.second])); }
        in = std::move(m); sel = s; return;
    }
    needFaces(sel); const Topology t(m); std::vector<Face> bottoms;
    for (auto& g : groupsOf(m, sel.faces, each)) {
        const auto border = borderOf(m, g); if (border.empty()) throw Error("A closed surface has no border. Select only some of its faces");
        // A sheet that is not a part of a larger mesh becomes a closed solid.
        const bool sheet = std::all_of(border.begin(), border.end(), [&](auto& b) { return t.edges.at(edgeOf(b.first.first, b.first.second)).size() == 1; });
        std::map<int, int> under; if (sheet) { for (int f : g) { Face r(m.faces[(size_t)f].rbegin(), m.faces[(size_t)f].rend()); bottoms.push_back(r); } }
        const auto now = split(m, g, border);
        if (sheet) {   // The points in the middle belong to the top and to the bottom, so they need a copy too.
            std::set<int> inner; for (int f : g) for (int i : m.faces[(size_t)f]) inner.insert(i); for (auto& [a, b] : now) inner.erase(b);
            std::map<int, int> copy; for (int i : inner) { copy[i] = (int)m.points.size(); m.points.push_back(at(m, i)); }
            for (size_t k = bottoms.size() - g.size(); k < bottoms.size(); ++k) for (int& i : bottoms[k]) if (auto c = copy.find(i); c != copy.end()) i = c->second;
        }
        if (d != 0) { V n; for (int f : g) { auto& c = m.faces[(size_t)f]; for (size_t i = 1; i + 1 < c.size(); ++i) n += cross(at(m, c[i]) - at(m, c[0]), at(m, c[i + 1]) - at(m, c[0])); } n = unit(n); std::set<int> p; for (int f : g) p.insert(m.faces[(size_t)f].begin(), m.faces[(size_t)f].end()); for (int i : p) m.points[(size_t)i] += n * d; }
    }
    m.faces.insert(m.faces.end(), bottoms.begin(), bottoms.end());
    trimSharp(m); if (d < 0 && !bottoms.empty() && check(m).closed()) outward(m);
    mustStay(in, m); in = std::move(m);
}
void inset(Mesh& in, Selection& sel, double d, bool each) {
    needFaces(sel); if (!(d > 0)) throw Error("The distance must be more than 0"); Mesh m = in;
    for (auto& g : groupsOf(m, sel.faces, each)) {
        const auto border = borderOf(m, g); if (border.empty()) throw Error("A closed surface has no border. Select only some of its faces");
        std::map<int, Way> to, from; for (auto& [w, f] : border) if (!from.try_emplace(w.first, w).second || !to.try_emplace(w.second, w).second) throw Error("Two selected faces touch only at a point. Select them one after the other");
        std::map<int, V> move;
        for (auto& [i, b] : from) {
            const Way a = to.at(i); const V u = unit(at(m, a.second) - at(m, a.first)), v = unit(at(m, b.second) - at(m, b.first)), p = cross(m.normal((size_t)border.at(a)), u), q = cross(m.normal((size_t)border.at(b)), v); const double c = 1 + dot(p, q);
            if (c < 0.02) throw Error("The corner is too sharp for this tool"); move[i] = (p + q) * (d / c);
        }
        for (auto& [w, f] : border) { const V a = at(m, w.second) - at(m, w.first), b = a + move[w.second] - move[w.first]; if (dot(a, b) <= 1e-9 * dot(a, a)) throw Error("The distance is too large for this face"); }
        if (each || g.size() == 1) { V n0 = m.normal((size_t)g[0]); Mesh k; k.faces.push_back({}); for (int i : m.faces[(size_t)g[0]]) { k.faces[0].push_back((int)k.points.size()); k.points.push_back(at(m, i) + (move.count(i) ? move[i] : V{})); } V n1; for (size_t i = 1; i + 1 < k.points.size(); ++i) n1 += cross(k.points[i] - k.points[0], k.points[i + 1] - k.points[0]); if (dot(n0, n1) <= 0) throw Error("The distance is too large for this face"); }
        for (auto& [i, k] : split(m, g, border)) m.points[(size_t)k] += move[i];
    }
    trimSharp(m); mustStay(in, m); in = std::move(m);
}

// --- Bevel ---
// Each selected edge becomes a face. At its ends, the points go along the other edges, or into the face between two selected edges.
struct BevelPlan { std::map<std::pair<int, int>, V> slide; double most = 1e30; };   // (point, other end) to the direction for a width of 1
static BevelPlan bevelPlan(const Mesh& m, const std::set<Edge>& sel, const Topology& t) {
    BevelPlan r; std::map<std::pair<int, int>, int> n;
    std::set<int> pts; for (auto& e : sel) { auto it = t.edges.find(e); if (it == t.edges.end() || it->second.size() != 2) throw Error("Select edges with two faces"); pts.insert(e.first); pts.insert(e.second); }
    for (int p : pts) for (int f : t.pointFaces[(size_t)p]) {
        auto& c = m.faces[(size_t)f]; const size_t k = c.size(), i = (size_t)(std::find(c.begin(), c.end(), p) - c.begin()); const int a = c[(i + k - 1) % k], b = c[(i + 1) % k];
        const bool sa = sel.count(edgeOf(p, a)), sb = sel.count(edgeOf(p, b)); if (sa == sb) continue;
        const int free = sa ? b : a, held = sa ? a : b; const V u = at(m, free) - at(m, p), w = unit(at(m, held) - at(m, p)); const double s = length(cross(unit(u), w)); if (s < 0.02) throw Error("Two edges are almost on one line. This tool cannot change them");
        auto [it, fresh] = r.slide.try_emplace({p, free}, unit(u) * (1 / s)); if (!fresh) it->second = (it->second * n[{p, free}] + unit(u) * (1 / s)) * (1.0 / (n[{p, free}] + 1)); ++n[{p, free}];
    }
    for (auto& [k, v] : r.slide) { const double l = length(at(m, k.second) - at(m, k.first)); r.most = std::min(r.most, (r.slide.count({k.second, k.first}) ? 0.49 : 0.98) * l / length(v)); }
    return r;
}
double largestBevel(const Mesh& m, const Selection& s) { const Topology t(m); auto e = converted(m, s, Kind::Edge).edges; return e.empty() ? 0 : bevelPlan(m, e, t).most; }
// The corner between three round edges or more: rings of faces from the border to a point in the middle, on a ball if the border is on one.
static void roundCorner(Mesh& m, size_t f, int rings, std::set<int>& made) {
    const Face c = m.faces[f]; const size_t n = c.size(); V mid; for (int i : c) mid += at(m, i) * (1.0 / (double)n); double size = 0; for (int i : c) size = std::max(size, length(at(m, i) - mid));
    double a[4][5] = {};   // The ball with the smallest error: |q|^2 = 2 q o + k, with q from the middle
    for (int i : c) { const V q = (at(m, i) - mid) * (1 / size); const double r[5] = {2 * q.x, 2 * q.y, 2 * q.z, 1, dot(q, q)}; for (int y = 0; y < 4; ++y) for (int x = 0; x < 5; ++x) a[y][x] += r[y] * r[x]; }
    bool ball = size > 0; for (int k = 0; k < 4 && ball; ++k) { int b = k; for (int y = k + 1; y < 4; ++y) if (std::fabs(a[y][k]) > std::fabs(a[b][k])) b = y; if (std::fabs(a[b][k]) < 1e-6) { ball = false; break; } std::swap(a[k], a[b]); for (int y = 0; y < 4; ++y) if (y != k) { const double z = a[y][k] / a[k][k]; for (int x = k; x < 5; ++x) a[y][x] -= z * a[k][x]; } }
    V o; if (ball) { o = V{a[0][4] / a[0][0], a[1][4] / a[1][1], a[2][4] / a[2][2]}; ball = length(o) < 20; o = mid + o * size; } V top; double r = 0; if (ball) { for (int i : c) { top += unit(at(m, i) - o); r += length(at(m, i) - o) / (double)n; } ball = length(top) > 0.1 * (double)n; top = unit(top); }
    auto place = [&](const V& p, double t) { if (!ball) return p * (1 - t) + mid * t; const V q = p - o; return o + unit(unit(q) * (1 - t) + top * t) * (length(q) * (1 - t) + r * t); };
    Face last = c; made.erase((int)f); bool used = false; auto add = [&](Face q) { if (!used) { m.faces[f] = q; made.insert((int)f); used = true; } else { made.insert((int)m.faces.size()); m.faces.push_back(q); } };
    for (int k = 1; k < rings; ++k) { Face now; for (int i : c) { const V p = place(at(m, i), (double)k / rings); now.push_back((int)m.points.size()); m.points.push_back(p); } for (size_t i = 0; i < n; ++i) add({last[i], last[(i + 1) % n], now[(i + 1) % n], now[i]}); last = now; }
    const int p = (int)m.points.size(); m.points.push_back(place(at(m, c[0]), 1)); for (size_t i = 0; i < n; ++i) add({last[i], last[(i + 1) % n], p});
}
static void putPoints(Mesh& m, const std::map<Way, std::vector<int>>& on, const std::set<int>& skip);
void bevel(Mesh& in, Selection& s, double w, int steps) {
    if (steps < 1 || steps > 20) throw Error("Use 1 to 20 steps");
    const auto sel = converted(in, s, Kind::Edge).edges; if (sel.empty()) throw Error("Select one edge or more"); if (!(w > 0)) throw Error("The width must be more than 0");
    Mesh m = in; const Topology t(m); const auto loose = looseOf(m); const auto plan = bevelPlan(m, sel, t); if (w > plan.most) throw Error("The width is too large for these edges");
    std::set<int> pts; for (auto& e : sel) { pts.insert(e.first); pts.insert(e.second); }
    std::map<std::pair<int, int>, int> slid; for (auto& [k, v] : plan.slide) { slid[k] = (int)m.points.size(); m.points.push_back(at(m, k.first) + v * w); }
    std::map<std::pair<int, int>, int> inner;   // (point, face) to the new corner between two selected edges
    std::vector<Face> faces; std::map<Way, int> first, second;   // For each selected edge and direction: the new points at its two ends
    for (size_t f = 0; f < in.faces.size(); ++f) {
        auto& c = in.faces[f]; Face o; const size_t k = c.size();
        for (size_t i = 0; i < k; ++i) {
            const int p = c[i], a = c[(i + k - 1) % k], b = c[(i + 1) % k]; if (!pts.count(p)) { o.push_back(p); continue; }
            const bool sa = sel.count(edgeOf(p, a)), sb = sel.count(edgeOf(p, b));
            if (sa && sb) {
                const V n = in.normal(f), u = unit(at(in, p) - at(in, a)), v = unit(at(in, b) - at(in, p)), x = cross(n, u), y = cross(n, v); const double q = 1 + dot(x, y); if (q < 0.02) throw Error("The corner is too sharp for this tool");
                const int id = (int)m.points.size(); m.points.push_back(at(in, p) + (x + y) * (w / q)); inner[{p, (int)f}] = id; o.push_back(id); second[{a, p}] = id; first[{p, b}] = id;
            } else if (sa) { o.push_back(slid.at({p, b})); second[{a, p}] = o.back(); }
            else if (sb) { o.push_back(slid.at({p, a})); first[{p, b}] = o.back(); }
            else { const auto x = slid.find({p, a}), y = slid.find({p, b}); if (x != slid.end()) o.push_back(x->second); if (x == slid.end() || y == slid.end()) o.push_back(p); if (y != slid.end()) o.push_back(y->second); }
        }
        for (size_t i = 0; i < k; ++i) if (const int a = c[i], b = c[(i + 1) % k]; sel.count(edgeOf(a, b))) if (dot(m.points[(size_t)second[{a, b}]] - m.points[(size_t)first[{a, b}]], at(in, b) - at(in, a)) <= 0) throw Error("The width is too large for these edges");
        faces.push_back(o);
    }
    Selection r; r.kind = Kind::Face; m.faces = faces;
    for (auto& e : sel) { for (auto* k : {&first, &second}) if (!k->count({e.first, e.second}) || !k->count({e.second, e.first})) throw Error("The two faces of this edge have opposite sides. Select Outside first");
        r.faces.insert((int)m.faces.size()); m.faces.push_back({second.at({e.first, e.second}), first.at({e.first, e.second}), second.at({e.second, e.first}), first.at({e.second, e.first})}); }
    // The hole that stays at a point gets a face. Its border is the set of directions that no face has.
    std::set<Way> have; for (auto& f : m.faces) for (size_t i = 0; i < f.size(); ++i) if (f[i] != f[(i + 1) % f.size()]) have.insert({f[i], f[(i + 1) % f.size()]});
    std::map<int, int> next; std::set<Way> old; for (auto& f : in.faces) for (size_t i = 0; i < f.size(); ++i) old.insert({f[i], f[(i + 1) % f.size()]});
    for (auto& [a, b] : have) if (!have.count({b, a}) && (a >= (int)in.points.size() || b >= (int)in.points.size())) next[b] = a;
    while (!next.empty()) { Face f; int i = next.begin()->first; const int start = i; for (;;) { auto it = next.find(i); if (it == next.end()) break; f.push_back(i); i = it->second; next.erase(it); } if (i == start && f.size() > 2) { r.faces.insert((int)m.faces.size()); m.faces.push_back(f); } }
    if (steps > 1) {   // The ends of each new face become arcs, and the face becomes a row of faces.
        std::map<Way, std::vector<int>> arcs; std::map<int, int> ends; for (auto& e : sel) { ++ends[e.first]; ++ends[e.second]; } const std::set<int> made = r.faces; std::set<int> strips; std::vector<std::pair<int, std::array<std::vector<int>, 2>>> rows; std::set<int> inside; for (auto& [k, i] : inner) inside.insert(i);
        auto arc = [&](int a, int b, int p, int o, double weight) {
            if (a == b) return std::vector<int>((size_t)steps - 1, a); if (auto k = arcs.find({a, b}); k != arcs.end()) return k->second; if (auto k = arcs.find({b, a}); k != arcs.end()) return std::vector<int>(k->second.rbegin(), k->second.rend());
            const V x = at(m, a), y = at(m, b), d = unit(at(in, o) - at(in, p)), c = at(in, p) + d * (ends[p] > 2 && inside.count(a) && inside.count(b) ? std::min(dot(x - at(in, p), d), dot(y - at(in, p), d)) : 0.0); std::vector<int> l;
            for (int i = 1; i < steps; ++i) { const double h = std::acos(std::clamp(weight, 0.0, 1.0)), q = 2.0 * i / steps - 1, z = h > 1e-3 ? std::tan(h * q / 2) / std::tan(h / 2) : q, t = (z + 1) / 2; /* equal angles */ const double u = 1 - t, k = u * u + 2 * weight * u * t + t * t; l.push_back((int)m.points.size()); m.points.push_back((x * (u * u) + c * (2 * weight * u * t) + y * (t * t)) * (1 / k)); }
            return arcs[{a, b}] = l;
        };
        size_t at_ = in.faces.size();
        for (auto& e : sel) { const int f = (int)at_++; strips.insert(f); auto& g = t.edges.at(e); const double weight = std::sqrt(std::max(0.0, (1 + dot(in.normal((size_t)g[0]), in.normal((size_t)g[1]))) / 2)); const Face q = m.faces[(size_t)f]; rows.push_back({f, {arc(q[0], q[3], e.second, e.first, weight), arc(q[1], q[2], e.first, e.second, weight)}}); }
        const std::map<Way, std::vector<int>> on = arcs; std::vector<int> holes; for (int f : made) if (!strips.count(f)) { auto& c = m.faces[(size_t)f]; int n = 0; for (size_t i = 0; i < c.size(); ++i) n += on.count({c[i], c[(i + 1) % c.size()]}) || on.count({c[(i + 1) % c.size()], c[i]}); if (n > 2) holes.push_back(f); }
        putPoints(m, on, strips);
        for (auto& [f, l] : rows) { const Face q = m.faces[(size_t)f]; auto a = l[0], b = l[1]; a.insert(a.begin(), q[0]); a.push_back(q[3]); b.insert(b.begin(), q[1]); b.push_back(q[2]); for (size_t i = 0; i + 1 < a.size(); ++i) { const Face k{a[i], b[i], b[i + 1], a[i + 1]}; if (i == 0) m.faces[(size_t)f] = k; else { r.faces.insert((int)m.faces.size()); m.faces.push_back(k); } } }
        for (int f : holes) roundCorner(m, (size_t)f, std::max(1, steps / 2), r.faces);
    }
    m.sharp.clear(); for (auto& e : in.sharp) if (!sel.count(e)) { auto end = [&](int p, int o) { auto k = slid.find({p, o}); return k == slid.end() ? p : k->second; }; m.sharp.insert(edgeOf(end(e.first, e.second), end(e.second, e.first))); }
    clean(m, &r, &loose); mustStay(in, m); in = std::move(m); s = r;
}

// --- Loop cut ---
struct Strip { std::vector<Way> edges; std::vector<int> faces; bool ring = false; };   // The edges have the same direction. faces[i] is between edges[i] and edges[i + 1].
static Strip stripOf(const Mesh& m, Edge e) {
    const Topology t(m); auto it = t.edges.find(e); if (it == t.edges.end()) throw Error("Point to an edge"); Strip s; std::set<int> used; std::set<Edge> seen{e};
    auto walk = [&](Way w, int f, bool front) {
        while (f >= 0 && m.faces[(size_t)f].size() == 4 && !used.count(f)) {
            auto& c = m.faces[(size_t)f]; size_t i = 0; while (i < 4 && edgeOf(c[i], c[(i + 1) % 4]) != edgeOf(w.first, w.second)) ++i;
            const int a = c[i], x = c[(i + 2) % 4], y = c[(i + 3) % 4]; const Way o = a == w.first ? Way{y, x} : Way{x, y};   // The opposite edge with the same direction
            const Edge oe = edgeOf(o.first, o.second); used.insert(f);
            if (oe == e) { s.ring = true; s.faces.insert(front ? s.faces.begin() : s.faces.end(), f); return; }
            if (!seen.insert(oe).second) { used.erase(f); return; }
            s.faces.insert(front ? s.faces.begin() : s.faces.end(), f); s.edges.insert(front ? s.edges.begin() : s.edges.end(), o);
            auto& n = t.edges.at(oe); int g = -1; if (n.size() == 2) g = n[0] == f ? n[1] : n[0]; w = o; f = g;
        }
    };
    s.edges.push_back({e.first, e.second}); auto& f = it->second; if (f.size() > 2) throw Error("More than two faces use this edge");
    walk({e.first, e.second}, f[0], false); if (!s.ring && f.size() == 2) walk({e.first, e.second}, f[1], true);
    if (s.faces.empty()) throw Error("Point to an edge of a face with four corners");
    return s;
}
static std::vector<double> places(int cuts, double p) { if (cuts < 1 || cuts > 50) throw Error("Use 1 to 50 cuts"); std::vector<double> r; if (cuts == 1) r.push_back(std::clamp(p, 0.001, 0.999)); else for (int i = 1; i <= cuts; ++i) r.push_back(double(i) / (cuts + 1)); return r; }
std::vector<std::vector<V>> loopCutLines(const Mesh& m, Edge e, int cuts, double p) {
    const Strip s = stripOf(m, e); std::vector<std::vector<V>> r;
    for (double k : places(cuts, p)) { std::vector<V> l; for (auto& w : s.edges) l.push_back(at(m, w.first) * (1 - k) + at(m, w.second) * k); if (s.ring) l.push_back(l[0]); r.push_back(l); }
    return r;
}
// Puts points on edges. The faces that keep the edge get the points too.
static void putPoints(Mesh& m, const std::map<Way, std::vector<int>>& on, const std::set<int>& skip) {
    for (size_t f = 0; f < m.faces.size(); ++f) if (!skip.count((int)f)) {
        auto& c = m.faces[f]; Face o; for (size_t i = 0; i < c.size(); ++i) { const int a = c[i], b = c[(i + 1) % c.size()]; o.push_back(a); if (auto x = on.find({a, b}); x != on.end()) o.insert(o.end(), x->second.begin(), x->second.end()); else if (auto y = on.find({b, a}); y != on.end()) o.insert(o.end(), y->second.rbegin(), y->second.rend()); }
        c = o;
    }
    for (auto& [w, p] : on) if (m.sharp.erase(edgeOf(w.first, w.second))) { int a = w.first; for (int i : p) { m.sharp.insert(edgeOf(a, i)); a = i; } m.sharp.insert(edgeOf(a, w.second)); }
}
void loopCut(Mesh& in, Selection& sel, Edge e, int cuts, double pos) {
    Mesh m = in; const Strip s = stripOf(m, e); const auto k = places(cuts, pos); std::map<Way, std::vector<int>> on; std::vector<std::vector<int>> line;
    for (auto& w : s.edges) { std::vector<int> l; for (double q : k) { l.push_back((int)m.points.size()); m.points.push_back(at(m, w.first) * (1 - q) + at(m, w.second) * q); } on[w] = l; line.push_back(l); }
    putPoints(m, on, std::set<int>(s.faces.begin(), s.faces.end())); Selection r; r.kind = Kind::Edge;
    for (size_t i = 0; i < s.faces.size(); ++i) {
        const size_t j = (i + 1) % s.edges.size(); Way a = s.edges[i], b = s.edges[j]; auto x = line[i], y = line[j]; const Face c = m.faces[(size_t)s.faces[i]];
        x.insert(x.begin(), a.first); x.push_back(a.second); y.insert(y.begin(), b.first); y.push_back(b.second);
        bool ahead = false; for (size_t q = 0; q < 4; ++q) ahead |= c[q] == a.first && c[(q + 1) % 4] == a.second;
        // In a ring with a twist (a Moebius strip), the last edge has the opposite direction.
        if (i + 1 == s.faces.size() && s.ring) { bool ok = false; for (size_t q = 0; q < 4; ++q) ok |= edgeOf(c[q], c[(q + 1) % 4]) == edgeOf(a.second, b.second); if (!ok) std::reverse(y.begin(), y.end()); }
        for (size_t q = 0; q + 1 < x.size(); ++q) { Face f = ahead ? Face{x[q], x[q + 1], y[q + 1], y[q]} : Face{y[q], y[q + 1], x[q + 1], x[q]}; if (q == 0) m.faces[(size_t)s.faces[i]] = f; else m.faces.push_back(f); if (q > 0) r.edges.insert(edgeOf(x[q], y[q])); }
    }
    mustStay(in, m); in = std::move(m); sel = r;
}
int cutEdge(Mesh& m, Selection& s, Edge e, double t) {
    const Topology g(m); if (!g.edges.count(e)) throw Error("Point to an edge"); const int i = (int)m.points.size(); t = std::clamp(t, 0.001, 0.999); m.points.push_back(at(m, e.first) * (1 - t) + at(m, e.second) * t);
    putPoints(m, {{Way{e.first, e.second}, {i}}}, {}); s = {}; s.kind = Kind::Point; s.points.insert(i); return i;
}
void connect(Mesh& in, Selection& s) {
    const auto p = pointsOf(in, s); if (p.size() < 2) throw Error("Select two points of a face"); Mesh m = in; Selection r; r.kind = Kind::Edge; const size_t n = m.faces.size(); const Topology t(m);
    std::vector<size_t> todo(n); std::iota(todo.begin(), todo.end(), 0);
    while (!todo.empty()) {
        const size_t f = todo.back(); todo.pop_back(); auto c = m.faces[f]; const size_t k = c.size(); std::vector<size_t> on; for (size_t i = 0; i < k; ++i) if (p.count(c[i])) on.push_back(i);
        double best = 1e30; size_t a = 0, b = 0;   // The shortest new edge
        for (size_t i = 0; i < on.size(); ++i) for (size_t j = i + 1; j < on.size(); ++j) { const size_t d = on[j] - on[i]; if (d < 2 || d + 1 >= k || t.edges.count(edgeOf(c[on[i]], c[on[j]])) || r.edges.count(edgeOf(c[on[i]], c[on[j]]))) continue; if (double l = length(at(m, c[on[i]]) - at(m, c[on[j]])); l < best) { best = l; a = on[i]; b = on[j]; } }
        if (a == b) continue;
        Face x(c.begin() + (std::ptrdiff_t)a, c.begin() + (std::ptrdiff_t)b + 1), y(c.begin() + (std::ptrdiff_t)b, c.end()); y.insert(y.end(), c.begin(), c.begin() + (std::ptrdiff_t)a + 1);
        r.edges.insert(edgeOf(c[a], c[b])); m.faces[f] = x; m.faces.push_back(y); todo.push_back(f); todo.push_back(m.faces.size() - 1);
    }
    if (r.edges.empty()) throw Error("The points must be corners of the same face, and not have an edge between them");
    in = std::move(m); s = r;
}
void divide(Mesh& in, Selection& s) {
    if (s.empty()) throw Error("Select one element or more"); Mesh m = in; const Selection e = converted(in, s, Kind::Edge); std::map<Way, std::vector<int>> on; Selection r; r.kind = s.kind == Kind::Face ? Kind::Face : Kind::Point;
    if (e.edges.empty()) throw Error("Select one edge or more");
    for (auto& k : e.edges) { on[{k.first, k.second}] = {(int)m.points.size()}; r.points.insert((int)m.points.size()); m.points.push_back((at(m, k.first) + at(m, k.second)) * 0.5); }
    putPoints(m, on, s.kind == Kind::Face ? s.faces : std::set<int>{});
    if (s.kind == Kind::Face) {
        r.points.clear(); auto mid = [&](int a, int b) { const Edge q = edgeOf(a, b); return on.at({q.first, q.second})[0]; };
        for (int f : s.faces) { const Face c = in.faces[(size_t)f]; const size_t n = c.size(); const int o = (int)m.points.size(); m.points.push_back(in.center((size_t)f)); for (size_t i = 0; i < n; ++i) { Face q{c[i], mid(c[i], c[(i + 1) % n]), o, mid(c[(i + n - 1) % n], c[i])}; if (i == 0) { m.faces[(size_t)f] = q; r.faces.insert(f); } else { r.faces.insert((int)m.faces.size()); m.faces.push_back(q); } } }
    }
    in = std::move(m); s = r;
}
void planeCut(Mesh& in, Selection& s, V o, V n) {
    Mesh m = in; n = unit(n); if (length(n) < 0.5) throw Error("The plane is not correct"); double size = 0; for (auto& p : m.points) size = std::max(size, length(p - o)); const double eps = 1e-7 * size + 1e-12;
    std::vector<double> d; for (auto& p : m.points) { double k = dot(p - o, n); if (std::fabs(k) < eps) { p = p - n * k; k = 0; } d.push_back(k); }
    std::map<Way, std::vector<int>> on; const Topology t(m);
    for (auto& [e, f] : t.edges) if (double a = d[(size_t)e.first], b = d[(size_t)e.second]; a * b < 0) { on[{e.first, e.second}] = {(int)m.points.size()}; m.points.push_back(at(m, e.first) + (at(m, e.second) - at(m, e.first)) * (a / (a - b))); }
    d.resize(m.points.size(), 0); putPoints(m, on, {}); std::set<Edge> have; for (auto& [e, f] : Topology(m).edges) have.insert(e); Selection r; r.kind = Kind::Edge;
    for (size_t f = 0; f < m.faces.size(); ++f) {   // A face that is not convex can have more than one cut. Each cut goes from one side of the outline to the next one along the line.
        for (bool again = true; again;) {
            again = false; const Face c = m.faces[f]; const size_t k = c.size(); std::vector<size_t> z; bool up = false, down = false; for (size_t i = 0; i < k; ++i) { if (d[(size_t)c[i]] == 0) z.push_back(i); up |= d[(size_t)c[i]] > 0; down |= d[(size_t)c[i]] < 0; }
            if (!up || !down || z.size() < 2) break;
            const V dir = unit(cross(m.normal(f), n)); std::sort(z.begin(), z.end(), [&](size_t a, size_t b) { return dot(at(m, c[a]), dir) < dot(at(m, c[b]), dir); });
            for (size_t q = 0; q + 1 < z.size() && !again; ++q) {
                const size_t a = std::min(z[q], z[q + 1]), b = std::max(z[q], z[q + 1]); if (b - a < 2 || a + k - b < 2 || have.count(edgeOf(c[a], c[b]))) continue;
                Face x(c.begin() + (std::ptrdiff_t)a, c.begin() + (std::ptrdiff_t)b + 1), y(c.begin() + (std::ptrdiff_t)b, c.end()); y.insert(y.end(), c.begin(), c.begin() + (std::ptrdiff_t)a + 1);
                Mesh u, v; u.points = v.points = m.points; u.faces = {x}; v.faces = {y}; if (dot(u.normal(0), m.normal(f)) < 0.5 || dot(v.normal(0), m.normal(f)) < 0.5) continue;   // This part of the line is outside the face.
                m.faces[f] = x; m.faces.push_back(y); have.insert(edgeOf(c[a], c[b])); again = true;
            }
        }
    }
    const Topology now(m); for (auto& [e, f] : now.edges) if (d[(size_t)e.first] == 0 && d[(size_t)e.second] == 0) r.edges.insert(e);
    if (r.edges.empty()) throw Error("The plane does not touch the mesh"); mustStay(in, m);
    in = std::move(m); s = r;
}

// --- Delete, dissolve, merge ---
void remove(Mesh& m, Selection& s) {
    if (s.empty()) throw Error("Select one element or more"); auto loose = looseOf(m); std::set<int> gone = s.kind == Kind::Face ? s.faces : std::set<int>{};
    if (s.kind == Kind::Point) for (int i : s.points) loose[(size_t)i] = 0;
    for (size_t f = 0; f < m.faces.size(); ++f) { auto& c = m.faces[f]; for (size_t i = 0; i < c.size(); ++i) if (s.kind == Kind::Point ? s.points.count(c[i]) > 0 : s.kind == Kind::Edge && s.edges.count(edgeOf(c[i], c[(i + 1) % c.size()])) > 0) gone.insert((int)f); }
    std::vector<Face> k; for (size_t f = 0; f < m.faces.size(); ++f) if (!gone.count((int)f)) k.push_back(m.faces[f]);
    m.faces = k; const Kind kind = s.kind; s = {}; s.kind = kind; clean(m, nullptr, &loose);
}
// Joins faces to one face. Gives false if the result has a hole or touches itself.
static bool joined(const Mesh& m, const std::vector<int>& g, Face& out) {
    std::map<int, int> next; const auto b = borderOf(m, g); for (auto& [w, f] : b) if (!next.emplace(w.first, w.second).second) return false;
    if (next.size() < 3) return false; out.clear(); const int s = next.begin()->first; int i = s; do { out.push_back(i); auto it = next.find(i); if (it == next.end()) return false; i = it->second; } while (i != s && out.size() <= next.size());
    return out.size() == next.size();
}
static void joinGroups(Mesh& m, const std::vector<std::vector<int>>& groups, std::set<int>& made) {
    std::vector<char> gone(m.faces.size()); std::vector<Face> add;
    for (auto& g : groups) if (g.size() > 1) { Face f; if (!joined(m, g, f)) throw Error("These faces cannot become one face, because the new face would have a hole"); for (int i : g) gone[(size_t)i] = 1; add.push_back(f); }
    std::vector<Face> k; for (size_t f = 0; f < m.faces.size(); ++f) if (!gone[f]) k.push_back(m.faces[f]);
    for (auto& f : add) { made.insert((int)k.size()); k.push_back(f); }
    m.faces = k;
}
// Removes points with only two edges
static void dropPoints(Mesh& m, const std::set<int>& pts) {
    const Topology t(m); for (int p : pts) { if ((size_t)p >= t.pointPoints.size() || t.pointPoints[(size_t)p].size() != 2 || t.pointFaces[(size_t)p].empty()) continue; bool ok = true; for (int f : t.pointFaces[(size_t)p]) ok &= m.faces[(size_t)f].size() > 3; if (!ok) continue;
        const int a = t.pointPoints[(size_t)p][0], b = t.pointPoints[(size_t)p][1]; const bool sharp = m.sharp.count(edgeOf(a, p)) && m.sharp.count(edgeOf(p, b)); for (int f : t.pointFaces[(size_t)p]) { auto& c = m.faces[(size_t)f]; c.erase(std::remove(c.begin(), c.end(), p), c.end()); } if (sharp) m.sharp.insert(edgeOf(a, b)); }
}
void dissolve(Mesh& in, Selection& s) {
    if (s.empty()) throw Error("Select one element or more"); Mesh m = in; const auto loose = looseOf(m); Selection r; r.kind = Kind::Face;
    if (s.kind == Kind::Face) { joinGroups(m, groupsOf(m, s.faces, false), r.faces); clean(m, &r, &loose); if (r.faces.empty()) throw Error("Select two faces or more that touch"); in = std::move(m); s = r; return; }
    std::vector<int> up(m.faces.size()); std::iota(up.begin(), up.end(), 0); std::function<int(int)> root = [&](int i) { while (up[(size_t)i] != i) i = up[(size_t)i] = up[(size_t)up[(size_t)i]]; return i; }; const Topology t(m); std::set<int> ends;
    if (s.kind == Kind::Edge) for (auto& e : s.edges) { auto& f = t.edges.at(e); if (f.size() != 2) throw Error("An edge of a hole has only one face, so it cannot go away"); up[(size_t)root(f[0])] = root(f[1]); ends.insert(e.first); ends.insert(e.second); }
    else for (int p : s.points) { auto& f = t.pointFaces[(size_t)p]; ends.insert(p); if (t.pointPoints[(size_t)p].size() > 2) for (int k : f) up[(size_t)root(k)] = root(f[0]); }
    std::map<int, std::vector<int>> by; for (size_t f = 0; f < up.size(); ++f) by[root((int)f)].push_back((int)f); std::vector<std::vector<int>> g; for (auto& [k, v] : by) g.push_back(v);
    joinGroups(m, g, r.faces); dropPoints(m, ends);
    if (s.kind == Kind::Point) for (auto& f : m.faces) if (f.size() > 3) for (int p : s.points) if (t.pointPoints[(size_t)p].size() > 2 && f.size() > 3) f.erase(std::remove(f.begin(), f.end(), p), f.end());   // A point on the border of a hole
    r.kind = Kind::Face; auto lo = loose; for (int p : s.points) lo[(size_t)p] = 0; clean(m, &r, &lo); in = std::move(m); s = r;
}
static void mergeTo(Mesh& m, Selection& r, const std::vector<int>& to) {
    auto loose = looseOf(m); for (auto& f : m.faces) for (int& i : f) i = to[(size_t)i];
    std::set<Edge> sharp; for (auto& e : m.sharp) if (int a = to[(size_t)e.first], b = to[(size_t)e.second]; a != b) sharp.insert(edgeOf(a, b)); m.sharp = sharp;
    for (size_t i = 0; i < to.size(); ++i) if (to[i] != (int)i) loose[i] = 0;
    clean(m, &r, &loose);
}
void merge(Mesh& in, Selection& s) {
    const auto p = pointsOf(in, s); if (p.size() < 2) throw Error("Select two points or more"); Mesh m = in; std::vector<int> to(m.points.size()); std::iota(to.begin(), to.end(), 0);
    std::vector<std::vector<int>> groups; if (s.kind == Kind::Point) groups.push_back({p.begin(), p.end()});
    else { std::map<int, std::vector<int>> near; for (auto& e : converted(m, s, Kind::Edge).edges) if (s.kind == Kind::Face || s.edges.count(e)) { near[e.first].push_back(e.second); near[e.second].push_back(e.first); } std::set<int> seen; for (int i : p) if (seen.insert(i).second) { std::vector<int> g{i}; for (size_t k = 0; k < g.size(); ++k) for (int q : near[g[k]]) if (seen.insert(q).second) g.push_back(q); groups.push_back(g); } }
    Selection r; r.kind = Kind::Point; for (auto& g : groups) { V c; for (int i : g) c += at(m, i); m.points[(size_t)g[0]] = c * (1.0 / (double)g.size()); for (int i : g) to[(size_t)i] = g[0]; r.points.insert(g[0]); }
    mergeTo(m, r, to); if (m.faces.empty() && !in.faces.empty()) throw Error("The mesh would have no faces"); in = std::move(m); s = r;
}
int weld(Mesh& in, Selection& s, double d) {
    if (!(d > 0)) throw Error("The distance must be more than 0"); Mesh m = in; auto p = pointsOf(m, s); if (p.empty()) for (size_t i = 0; i < m.points.size(); ++i) p.insert((int)i);
    std::vector<std::pair<double, int>> by; for (int i : p) by.push_back({at(m, i).x, i}); std::sort(by.begin(), by.end()); std::vector<int> to(m.points.size()); std::iota(to.begin(), to.end(), 0); int n = 0;
    for (size_t i = 0; i < by.size(); ++i) { const int a = by[i].second; if (to[(size_t)a] != a) continue; for (size_t j = i + 1; j < by.size() && by[j].first - by[i].first <= d; ++j) if (int b = by[j].second; to[(size_t)b] == b && length(at(m, a) - at(m, b)) <= d) { to[(size_t)b] = a; ++n; } }
    if (n) { mergeTo(m, s, to); if (m.faces.empty() && !in.faces.empty()) throw Error("The mesh would have no faces"); in = std::move(m); }
    return n;
}

// --- New faces ---
// The lines of open edges. Each line has the direction that a new face needs. Only edges in "use", or all if it is null.
static std::vector<Face> openLoops(const Mesh& m, const std::set<Edge>* use) {
    std::set<Way> have; for (auto& f : m.faces) for (size_t i = 0; i < f.size(); ++i) have.insert({f[i], f[(i + 1) % f.size()]});
    std::map<int, std::vector<int>> next; const Topology t(m); for (auto& [a, b] : have) if (t.edges.at(edgeOf(a, b)).size() == 1 && (!use || use->count(edgeOf(a, b)))) next[b].push_back(a);
    std::vector<Face> r;
    while (!next.empty()) {   // At a point with two holes, the walk closes the first loop that it finds.
        Face w; std::map<int, size_t> pos; int i = next.begin()->first;
        for (;;) {
            if (auto k = pos.find(i); k != pos.end()) { const size_t from = k->second; r.push_back(Face(w.begin() + (std::ptrdiff_t)from, w.end())); for (size_t q = from; q < w.size(); ++q) pos.erase(w[q]); w.resize(from); }
            auto it = next.find(i); if (it == next.end()) break; pos[i] = w.size(); w.push_back(i); const int n = it->second.back(); it->second.pop_back(); if (it->second.empty()) next.erase(it); i = n;
        }
    }
    r.erase(std::remove_if(r.begin(), r.end(), [](auto& f) { return f.size() < 3; }), r.end()); return r;
}
static void addFace(Mesh& m, Face f, const V& view, bool fixed) {
    std::map<Way, int> have; for (auto& c : m.faces) for (size_t i = 0; i < c.size(); ++i) ++have[{c[i], c[(i + 1) % c.size()]}];
    auto clash = [&](const Face& c) { int n = 0; for (size_t i = 0; i < c.size(); ++i) n += have.count({c[i], c[(i + 1) % c.size()]}) > 0; return n; };
    Face r(f.rbegin(), f.rend()); if (!fixed) { const int a = clash(f), b = clash(r); if (b < a) f = r; else if (a == b) { Mesh k; k.points = m.points; k.faces = {f}; if (dot(k.normal(0), view) < 0) f = r; } }
    for (size_t i = 0; i < f.size(); ++i) { const int a = f[i], b = f[(i + 1) % f.size()]; if (have.count({a, b}) && have.count({b, a})) throw Error("An edge already has two faces. Delete one of them first"); }
    Mesh k; k.points = m.points; k.faces = {f}; if (length(k.normal(0)) < 0.5) throw Error("The points are on one line"); m.faces.push_back(f);
}
void fill(Mesh& in, Selection& s, V view) {
    Mesh m = in; Selection r; r.kind = Kind::Face; const Selection e = converted(m, s, Kind::Edge); const size_t before = m.faces.size();
    if (s.kind == Kind::Face) throw Error("Select points or edges of the hole");
    for (auto& f : openLoops(m, &e.edges)) { std::set<int> k(f.begin(), f.end()); if (s.kind == Kind::Edge || k.size() == s.points.size()) addFace(m, f, view, true); }
    if (m.faces.size() == before) {   // No closed line: one face through the points
        const auto p = pointsOf(m, s); if (p.size() < 3) throw Error("Select three points or more"); V c; for (int i : p) c += at(m, i); c = c * (1.0 / (double)p.size());
        V n; std::vector<int> v(p.begin(), p.end()); for (size_t i = 0; i < v.size(); ++i) for (size_t j = i + 1; j < v.size(); ++j) if (V k = cross(at(m, v[i]) - c, at(m, v[j]) - c); length(k) > length(n)) n = k;
        n = unit(n); if (length(n) < 0.5) throw Error("The points are on one line"); if (dot(n, view) < 0) n = n * -1; const V u = unit(cross(std::fabs(n.x) < 0.8 ? V{1, 0, 0} : V{0, 1, 0}, n)), w = cross(n, u);
        std::sort(v.begin(), v.end(), [&](int a, int b) { const V x = at(m, a) - c, y = at(m, b) - c; return std::atan2(dot(x, w), dot(x, u)) < std::atan2(dot(y, w), dot(y, u)); }); addFace(m, v, view, false);
    }
    for (size_t i = before; i < m.faces.size(); ++i) r.faces.insert((int)i); in = std::move(m); s = r;
}
int closeHoles(Mesh& in, Selection& s) {
    Mesh m = in; const size_t n = m.faces.size(); for (auto& f : openLoops(m, nullptr)) m.faces.push_back(f); Selection r; r.kind = Kind::Face; for (size_t i = n; i < m.faces.size(); ++i) r.faces.insert((int)i);
    const int k = (int)(m.faces.size() - n); clean(m, &r); if (k) { in = std::move(m); s = r; } return k;
}
void bridge(Mesh& in, Selection& s) {
    Mesh m = in; std::vector<Face> loops; const auto loose = looseOf(m); const char* need = "Select two faces, or the open edges of two holes";
    if (s.kind == Kind::Face) {
        const auto g = groupsOf(m, s.faces, false); if (g.size() != 2) throw Error(need);
        for (auto& k : g) { Face f; if (!joined(m, k, f)) throw Error("The selected faces must have one border without a hole"); loops.push_back(f); }
        std::vector<Face> k; for (size_t f = 0; f < m.faces.size(); ++f) if (!s.faces.count((int)f)) k.push_back(m.faces[f]); m.faces = k;
    } else { const auto e = converted(m, s, Kind::Edge); loops = openLoops(m, &e.edges); if (loops.size() != 2) throw Error(need); }
    Face a = loops[0], b = loops[1]; std::reverse(b.begin(), b.end()); for (int i : a) if (std::count(b.begin(), b.end(), i)) throw Error("The two sides must not have a common point");
    // The two lines now go in the same direction. Start at the pair that gives the shortest edges.
    const size_t na = a.size(), nb = b.size(); double best = 1e300; size_t turn = 0;
    for (size_t k = 0; k < nb; ++k) { double d = 0; const size_t n = std::max(na, nb); for (size_t i = 0; i < n; ++i) d += length(at(m, a[i * na / n]) - at(m, b[(k + i * nb / n) % nb])); if (d < best) { best = d; turn = k; } }
    std::rotate(b.begin(), b.begin() + (std::ptrdiff_t)turn, b.end()); const size_t first = m.faces.size();
    if (na == nb) for (size_t i = 0; i < na; ++i) { const size_t j = (i + 1) % na; m.faces.push_back({a[i], a[j], b[j], b[i]}); }
    else for (size_t i = 0, j = 0; i < na || j < nb;) {
        const bool stepA = j >= nb || (i < na && length(at(m, a[(i + 1) % na]) - at(m, b[j % nb])) <= length(at(m, a[i % na]) - at(m, b[(j + 1) % nb])));
        if (stepA) { m.faces.push_back({a[i], a[(i + 1) % na], b[j % nb]}); ++i; } else { m.faces.push_back({a[i % na], b[(j + 1) % nb], b[j]}); ++j; }
    }
    Selection r; r.kind = Kind::Face; for (size_t i = first; i < m.faces.size(); ++i) r.faces.insert((int)i); clean(m, &r, &loose); in = std::move(m); s = r;
}

// --- Other tools ---
void flip(Mesh& m, Selection& s) { needFaces(s); for (int f : s.faces) std::reverse(m.faces[(size_t)f].begin(), m.faces[(size_t)f].end()); }
void outward(Mesh& m) {
    const Topology t(m); std::vector<char> seen(m.faces.size());
    auto has = [&](size_t f, int a, int b) { auto& c = m.faces[f]; for (size_t i = 0; i < c.size(); ++i) if (c[i] == a && c[(i + 1) % c.size()] == b) return true; return false; };
    for (size_t s = 0; s < m.faces.size(); ++s) if (!seen[s]) {
        std::vector<size_t> g{s}; seen[s] = 1; double v = 0; V o = at(m, m.faces[s][0]);
        for (size_t k = 0; k < g.size(); ++k) { const Face c = m.faces[g[k]]; for (size_t i = 1; i + 1 < c.size(); ++i) v += dot(at(m, c[0]) - o, cross(at(m, c[i]) - o, at(m, c[i + 1]) - o));
            for (size_t i = 0; i < c.size(); ++i) { const int a = c[i], b = c[(i + 1) % c.size()]; auto& e = t.edges.at(edgeOf(a, b)); if (e.size() != 2) continue; const size_t n = (size_t)(e[0] == (int)g[k] ? e[1] : e[0]); if (seen[n]) continue; seen[n] = 1; if (has(n, a, b)) std::reverse(m.faces[n].begin(), m.faces[n].end()); g.push_back(n); } }
        if (v < 0) for (size_t f : g) std::reverse(m.faces[f].begin(), m.faces[f].end());
    }
}
void flatten(Mesh& m, const Selection& s) {
    const auto p = pointsOf(m, s); if (p.size() < 4) throw Error("Select four points or more"); V c, n; for (int i : p) c += at(m, i); c = c * (1.0 / (double)p.size());
    const auto f = converted(m, s, Kind::Face).faces; for (int k : f) n += m.normal((size_t)k);
    if (length(n) < 0.1) { double a[3][3] = {}; for (int i : p) { const V d = at(m, i) - c; for (int x = 0; x < 3; ++x) for (int y = 0; y < 3; ++y) a[x][y] += d[x] * d[y]; }   // The direction with the smallest size: inverse iteration on the matrix
        const double tr = a[0][0] + a[1][1] + a[2][2]; V q{0.3, 0.5, 0.8}; for (int k = 0; k < 200; ++k) { V r; for (int x = 0; x < 3; ++x) r[x] = tr * q[x] - a[x][0] * q.x - a[x][1] * q.y - a[x][2] * q.z; q = unit(r); } n = q; }
    n = unit(n); for (int a = 0; a < 3; ++a) if (std::fabs(n[a]) > 0.9999) { V k; k[a] = n[a] < 0 ? -1 : 1; n = k; }   // Almost a main direction
    for (int i : p) m.points[(size_t)i] = at(m, i) - n * dot(at(m, i) - c, n);
}
void relax(Mesh& m, const Selection& s, double k) {
    auto p = pointsOf(m, s); if (p.empty()) for (size_t i = 0; i < m.points.size(); ++i) p.insert((int)i); const Topology t(m); const auto was = m.points; std::set<int> border; for (auto& [e, f] : t.edges) if (f.size() != 2) { border.insert(e.first); border.insert(e.second); }
    for (int i : p) { auto& n = t.pointPoints[(size_t)i]; V c; int q = 0; for (int j : n) if (!border.count(i) || t.edges.at(edgeOf(i, j)).size() != 2) { c += was[(size_t)j]; ++q; } if (q) m.points[(size_t)i] = was[(size_t)i] + (c * (1.0 / q) - was[(size_t)i]) * std::clamp(k, 0.0, 1.0); }
}
void duplicate(Mesh& m, Selection& s) { needFaces(s); std::map<int, int> now; Selection r; r.kind = Kind::Face; for (int f : s.faces) { Face c = m.faces[(size_t)f]; for (int& i : c) { auto [it, fresh] = now.try_emplace(i, (int)m.points.size()); if (fresh) m.points.push_back(at(m, i)); i = it->second; } r.faces.insert((int)m.faces.size()); m.faces.push_back(c); } for (auto& e : std::set<Edge>(m.sharp)) if (now.count(e.first) && now.count(e.second)) m.sharp.insert(edgeOf(now[e.first], now[e.second])); s = r; clean(m, &s); }
void symmetrize(Mesh& in, Selection& s, int axis, bool plus) {
    Mesh m = in; V n; n[axis] = 1; Selection r; r.kind = Kind::Edge; double lo = 1e30, hi = -1e30; for (auto& p : m.points) { lo = std::min(lo, p[axis]); hi = std::max(hi, p[axis]); }
    if ((plus ? hi : -lo) <= 1e-9) throw Error("The mesh has nothing on this side"); if (lo < 0 && hi > 0) planeCut(m, r, {}, n);
    std::vector<Face> keep; const double eps = 1e-7 * (hi - lo);
    for (size_t f = 0; f < m.faces.size(); ++f) { const double c = m.center(f)[axis]; if (plus ? c > eps : c < -eps) keep.push_back(m.faces[f]); }
    const int k = (int)m.points.size(); for (int i = 0; i < k; ++i) { if (std::fabs(at(m, i)[axis]) <= eps) m.points[(size_t)i][axis] = 0; V p = at(m, i); p[axis] = -p[axis]; m.points.push_back(p); }
    auto other = [&](int i) { return at(m, i)[axis] == 0 ? i : i + k; }; m.faces = keep; for (auto& f : keep) { Face q; for (int i : f) q.insert(q.begin(), other(i)); m.faces.push_back(q); } for (auto& e : std::set<Edge>(m.sharp)) m.sharp.insert(edgeOf(other(e.first), other(e.second)));
    s = {}; s.kind = Kind::Face; clean(m); in = std::move(m);
}
void setSharp(Mesh& m, const Selection& s, bool on) { const auto e = converted(m, s, Kind::Edge).edges; if (e.empty()) throw Error("Select one edge or more"); for (auto& k : e) if (on) m.sharp.insert(k); else m.sharp.erase(k); }
int addPoint(Mesh& m, Selection& s, V p) { if (s.kind != Kind::Point) s = {}; s.kind = Kind::Point; m.points.push_back(p); s.points.insert((int)m.points.size() - 1); return (int)m.points.size() - 1; }
void joinMesh(Mesh& m, Selection& s, Mesh o) { const int k = (int)m.points.size(); s = {}; s.kind = Kind::Face; m.points.insert(m.points.end(), o.points.begin(), o.points.end()); for (Face f : o.faces) { for (int& i : f) i += k; s.faces.insert((int)m.faces.size()); m.faces.push_back(f); } for (auto& e : o.sharp) m.sharp.insert({e.first + k, e.second + k}); }

// --- Larger faces ---
static void joinPairs(Mesh& m, double degrees, bool quads) {
    const double flat = std::cos(degrees * 3.14159265358979323846 / 180); const Topology t(m); std::vector<V> n; for (size_t f = 0; f < m.faces.size(); ++f) n.push_back(m.normal(f));
    std::vector<std::pair<double, Edge>> todo; for (auto& [e, f] : t.edges) if (f.size() == 2 && !m.sharp.count(e) && dot(n[(size_t)f[0]], n[(size_t)f[1]]) >= flat) todo.push_back({-length(at(m, e.first) - at(m, e.second)), e});
    std::sort(todo.begin(), todo.end()); std::vector<int> up(m.faces.size()); std::iota(up.begin(), up.end(), 0); std::function<int(int)> root = [&](int i) { while (up[(size_t)i] != i) i = up[(size_t)i] = up[(size_t)up[(size_t)i]]; return i; };
    for (bool again = true; again;) {
        again = false;
        for (auto& [l, e] : todo) {
            auto& f = t.edges.at(e); const int a = root(f[0]), b = root(f[1]); if (a == b || dot(n[(size_t)a], n[(size_t)b]) < flat) continue; if (quads && (m.faces[(size_t)a].size() != 3 || m.faces[(size_t)b].size() != 3)) continue;
            Face o; if (!joined(m, {a, b}, o)) continue;
            if (quads) { bool good = true; for (size_t i = 0; i < 4; ++i) { const V u = unit(at(m, o[(i + 1) % 4]) - at(m, o[i])), v = unit(at(m, o[(i + 3) % 4]) - at(m, o[i])); good &= dot(cross(u, v), n[(size_t)a]) > 0.3; } if (!good) continue; }
            m.faces[(size_t)a] = o; m.faces[(size_t)b].clear(); up[(size_t)b] = a; again = !quads;
        }
    }
    std::vector<Face> k; for (auto& f : m.faces) if (!f.empty()) k.push_back(f); m.faces = k; clean(m);
}
void joinQuads(Mesh& m, double degrees) { joinPairs(m, degrees, true); }
void joinFlat(Mesh& m, double degrees) {
    joinPairs(m, degrees, false); const Topology t(m); std::set<int> line;   // Points in the middle of a straight edge
    for (size_t i = 0; i < m.points.size(); ++i) if (auto& p = t.pointPoints[i]; p.size() == 2 && dot(unit(at(m, p[0]) - m.points[i]), unit(m.points[i] - at(m, p[1]))) > std::cos(degrees * 3.14159265358979323846 / 180)) line.insert((int)i);
    dropPoints(m, line);
    clean(m);
}
}
