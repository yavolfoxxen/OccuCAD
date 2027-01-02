// SPDX-License-Identifier: LGPL-2.1-or-later
// Slide, knife, circle, and more types of selection
#include "mesh.h"
#include <algorithm>
#include <limits>
#include <queue>
#include <functional>
namespace occumesh {
static const V& at(const Mesh& m, int i) { return m.points[(size_t)i]; }
static constexpr double kPi = 3.14159265358979323846;

// --- Slide ---
namespace {
// The two sides of a line of edges. Each point has one target on each side.
struct Line { std::map<int, std::array<V, 2>> to; std::map<int, std::array<bool, 2>> has; std::vector<Edge> edges; };
}
// From an edge, goes around the point p through the faces of one side. Gives the far ends of the edges between, and the face where it stops at the next selected edge (or -1).
static int around(const Mesh& m, const Topology& t, const std::set<Edge>& sel, Edge e, int p, int f, std::vector<int>& ends) {
    for (size_t guard = 0; guard <= t.pointFaces[(size_t)p].size(); ++guard) {
        auto& c = m.faces[(size_t)f]; const size_t n = c.size(), i = (size_t)(std::find(c.begin(), c.end(), p) - c.begin()); const int a = c[(i + n - 1) % n], b = c[(i + 1) % n];
        const int far = edgeOf(p, a) == e ? b : a; const Edge o = edgeOf(p, far); if (sel.count(o)) return f;
        ends.push_back(far); auto& g = t.edges.at(o); if (g.size() != 2) return -1; f = g[0] == f ? g[1] : g[0]; e = o;
    }
    return -1;
}
static std::vector<Line> linesOf(const Mesh& m, const std::set<Edge>& sel) {
    const Topology t(m); const std::vector<Edge> e(sel.begin(), sel.end()); std::map<Edge, int> id; std::map<int, std::vector<int>> at_;
    for (size_t i = 0; i < e.size(); ++i) { if (t.edges.at(e[i]).size() > 2) throw Error("More than two faces use this edge"); id[e[i]] = (int)i; at_[e[i].first].push_back((int)i); at_[e[i].second].push_back((int)i); }
    for (auto& [p, l] : at_) if (l.size() > 2) throw Error("Select a line of edges without branches");
    // Each edge has the side of its first face and the side of its second face. Adjacent edges agree about the sides.
    std::vector<std::array<int, 2>> side(e.size(), {0, 0}); std::vector<int> group(e.size(), -1); std::vector<Line> r;
    for (size_t s = 0; s < e.size(); ++s) if (group[s] < 0) {
        const int g = (int)r.size(); r.push_back({}); group[s] = g; side[s] = {1, 2}; std::vector<int> todo{(int)s};
        for (size_t q = 0; q < todo.size(); ++q) {
            const size_t i = (size_t)todo[q]; auto& f = t.edges.at(e[i]); r.back().edges.push_back(e[i]);
            for (int p : {e[i].first, e[i].second}) for (size_t k = 0; k < f.size(); ++k) {
                std::vector<int> ends; const int w = side[i][k] - 1, stop = around(m, t, sel, e[i], p, f[k], ends); auto& l = r.back();
                if (!l.to.count(p)) { l.to[p] = {at(m, p), at(m, p)}; l.has[p] = {false, false}; }
                const auto& c = m.faces[(size_t)f[k]]; const size_t n = c.size(), j = (size_t)(std::find(c.begin(), c.end(), p) - c.begin());
                if (!l.has[p][(size_t)w]) {
                    if (at_[p].size() == 1) { l.to[p][(size_t)w] = at(m, edgeOf(p, c[(j + 1) % n]) == e[i] ? c[(j + n - 1) % n] : c[(j + 1) % n]); l.has[p][(size_t)w] = true; }
                    else if (!ends.empty()) { l.to[p][(size_t)w] = at(m, ends[ends.size() / 2]); l.has[p][(size_t)w] = true; }
                    else if (stop >= 0) { const V u = at(m, c[(j + 1) % n]) - at(m, p), v = at(m, c[(j + n - 1) % n]) - at(m, p); l.to[p][(size_t)w] = at(m, p) + (u + v) * (dot(cross(u, v), m.normal((size_t)f[k])) < 0 ? -0.5 : 0.5); l.has[p][(size_t)w] = true; }   // A corner of one face: into the face
                }
                if (at_[p].size() < 2) continue;
                const int o = at_[p][0] == (int)i ? at_[p][1] : at_[p][0]; if (group[(size_t)o] < 0) { group[(size_t)o] = g; todo.push_back(o); }
                if (stop < 0) continue;
                auto& of = t.edges.at(e[(size_t)o]); const size_t z = of[0] == stop ? 0 : 1; if (side[(size_t)o][0] == 0) side[(size_t)o] = z == 0 ? std::array{w + 1, 2 - w} : std::array{2 - w, w + 1};
                else if (side[(size_t)o][z] != w + 1) throw Error("These edges have no two sides");
            }
            // An edge at a hole can get its place in the line without a common face.
            for (int o : todo) if (side[(size_t)o][0] == 0) side[(size_t)o] = {1, 2};
        }
    }
    return r;
}
double slide(Mesh& in, const Selection& s, V grab, V hand, double part, int axis) {
    if (s.kind == Kind::Face || s.empty()) throw Error("Select points or edges first"); Mesh m = in; constexpr double kMost = 0.98;
    auto sided = [&](const V& p, V& g, V& d) { g = grab; d = hand; if (axis >= 0 && p[axis] * grab[axis] < 0) { g[axis] = -g[axis]; d[axis] = -d[axis]; } };
    auto share = [](const V& d, const V& v) { const double k = dot(v, v); return k > 1e-18 ? dot(d, v) / k : 0.0; };
    double value = 0, near = std::numeric_limits<double>::max(); V g, d;
    if (s.kind == Kind::Edge) {
        const auto lines = linesOf(in, s.edges); std::vector<size_t> way;
        for (auto& l : lines) {   // The edge nearest to the hand follows the hand, and tells the side.
            V mid; for (auto& [p, q] : l.to) mid += at(in, p); sided(mid * (1.0 / (double)l.to.size()), g, d); double best = std::numeric_limits<double>::max(), k[2] = {0, 0}; for (auto& q : l.edges) { const V c = (at(in, q.first) + at(in, q.second)) * 0.5; if (const double a = length(c - g); a < best) { best = a; for (size_t w = 0; w < 2; ++w) k[w] = share(d, (l.to.at(q.first)[w] + l.to.at(q.second)[w]) * 0.5 - c); } }
            const size_t w = k[1] > k[0] ? 1 : 0; way.push_back(w); if (best < near) { near = best; value = std::clamp(k[w], 0.0, kMost); if (w) value = -value; }
        }
        if (part >= 0) value = std::copysign(std::min(part, kMost), value);
        for (size_t i = 0; i < lines.size(); ++i) for (auto& [p, q] : lines[i].to) m.points[(size_t)p] = at(in, p) + (q[way[i]] - at(in, p)) * std::fabs(value);
    } else {
        if (length(hand) < 1e-12) throw Error("Move the hand along an edge first");
        const Topology t(in); std::map<int, V> to;
        for (int p : s.points) {
            sided(at(in, p), g, d); double most = 0; const bool flat = axis >= 0 && std::fabs(at(in, p)[axis]) < 1e-9; if (flat) d[axis] = 0;
            for (int q : t.pointPoints[(size_t)p]) { const V v = at(in, q) - at(in, p); if (flat && std::fabs(v[axis]) > 1e-9) continue; if (const double k = dot(d, unit(v)); k > most) { most = k; to[p] = v; } }
            if (const double a = length(at(in, p) - g); a < near) { near = a; value = to.count(p) ? std::clamp(share(d, to[p]), 0.0, kMost) : 0; }
        }
        if (part >= 0) value = std::min(part, kMost);
        for (auto& [p, v] : to) m.points[(size_t)p] = at(in, p) + v * value;
    }
    in = std::move(m); return value;
}

// --- Knife ---
int knife(Mesh& in, Selection& s, int from, int item, Edge e, double k, int axis) {
    Mesh m = in; const int n = (int)in.points.size(); if (from >= n || item >= n) throw Error("Point to the mesh");
    auto cut = [&](int a, int b, Edge q, double x) {
        Selection l; if (b < 0) b = cutEdge(m, l, q, x);
        if (a < 0 || a == b || Topology(m).edges.count(edgeOf(a, b))) return b;
        l = {}; l.kind = Kind::Point; l.points = {a, b}; try { connect(m, l); } catch (const Error&) { throw Error("The next point must be on the same face"); }
        const V u = at(m, b) - at(m, a); for (auto& f : m.faces) if (std::count(f.begin(), f.end(), a) && std::count(f.begin(), f.end(), b)) { double off = 0; for (int i : f) off = std::max(off, length(cross(at(m, i) - at(m, a), u))); if (off < 1e-7 * dot(u, u)) throw Error("The two points are on the same edge"); }
        return b;
    };
    const int r = cut(from, item, e, k);
    if (axis >= 0) {
        double size = 1; for (auto& p : m.points) size = std::max(size, length(p)); const double eps = 1e-6 * size; auto other = [&](int i) { V p = at(m, i); p[axis] = -p[axis]; return p; };
        auto find = [&](const V& p) { int b = -1; double d = eps; for (size_t i = 0; i < m.points.size(); ++i) if (const double x = length(m.points[i] - p); x < d) { d = x; b = (int)i; } return b; };
        const int a = from < 0 ? -1 : find(other(from)); const V p = other(r); int b = find(p); Edge q{-1, -1}; double x = 0;
        if (b < 0) { const Topology t(m); for (auto& [y, f] : t.edges) { const V u = at(m, y.second) - at(m, y.first); const double c = dot(p - at(m, y.first), u) / std::max(dot(u, u), 1e-30); if (c > 0 && c < 1 && length(at(m, y.first) + u * c - p) < eps) { q = y; x = c; break; } } }
        if (b >= 0 || q.first >= 0) try { cut(a, b, q, x); } catch (const Error&) {}   // The other side can be different.
    }
    in = std::move(m); s = {}; s.kind = Kind::Point; s.points = {r}; return r;
}

// --- Circle, and smaller faces ---
// The closed lines of edges around the selection
static std::vector<Face> ringsOf(const Mesh& m, const Selection& s) {
    std::set<Edge> e; if (s.kind == Kind::Face) { Selection b = s; selectBorder(m, b); e = b.edges; } else e = converted(m, s, Kind::Edge).edges;
    std::map<int, std::vector<int>> next; for (auto& k : e) { next[k.first].push_back(k.second); next[k.second].push_back(k.first); }
    if (next.empty()) throw Error("Select a closed line of edges, or faces"); for (auto& [p, n] : next) if (n.size() != 2) throw Error("Select a closed line of edges, or faces");
    std::vector<Face> r; std::set<int> seen;
    for (auto& [p, n] : next) if (!seen.count(p)) { Face l; int i = p; while (i >= 0) { l.push_back(i); seen.insert(i); auto& q = next.at(i); i = !seen.count(q[0]) ? q[0] : !seen.count(q[1]) ? q[1] : -1; } r.push_back(l); }
    return r;
}
static V centerOf(const Mesh& m, const Face& l, V& n) { V c; n = {}; for (int i : l) c += at(m, i); c = c * (1.0 / (double)l.size()); for (size_t i = 0; i < l.size(); ++i) n += cross(at(m, l[i]) - c, at(m, l[(i + 1) % l.size()]) - c); n = unit(n); if (length(n) < 0.5) throw Error("The points are on one line"); return c; }
double circleRadius(const Mesh& m, const Selection& s) { const Face l = ringsOf(m, s)[0]; V n; const V c = centerOf(m, l, n); double r = 0; for (int i : l) { const V v = at(m, i) - c; r += length(v - n * dot(v, n)); } return r / (double)l.size(); }
void circle(Mesh& in, const Selection& s, double radius) {
    if (!(radius > 0)) throw Error("The radius must be more than 0"); Mesh m = in;
    for (auto& l : ringsOf(m, s)) {
        V n; const V c = centerOf(m, l, n), u = unit(cross(std::fabs(n.x) < 0.8 ? V{1, 0, 0} : V{0, 1, 0}, n)), w = cross(n, u); const double step = 2 * kPi / (double)l.size(); double x = 0, y = 0;
        for (size_t i = 0; i < l.size(); ++i) { const V v = at(m, l[i]) - c; const double a = std::atan2(dot(v, w), dot(v, u)) - step * (double)i; x += std::cos(a); y += std::sin(a); }   // The start angle that moves the points the least
        const double a = std::atan2(y, x); for (size_t i = 0; i < l.size(); ++i) { const double b = a + step * (double)i; m.points[(size_t)l[i]] = c + u * (radius * std::cos(b)) + w * (radius * std::sin(b)); }
    }
    in = std::move(m);
}
void poke(Mesh& in, Selection& s) {
    if (s.kind != Kind::Face || s.faces.empty()) throw Error("Select one face or more"); Mesh m = in; Selection r; r.kind = Kind::Point;
    for (int f : s.faces) {
        const Face c = in.faces[(size_t)f]; const V n = in.normal((size_t)f), o = in.center((size_t)f); const int p = (int)m.points.size(); m.points.push_back(o); r.points.insert(p);
        for (size_t i = 0; i < c.size(); ++i) { const int a = c[i], b = c[(i + 1) % c.size()]; if (dot(cross(at(in, a) - o, at(in, b) - o), n) <= 0) throw Error("The middle of this face is outside its border. Divide the face first"); if (i == 0) m.faces[(size_t)f] = {a, b, p}; else m.faces.push_back({a, b, p}); }
    }
    in = std::move(m); s = r;
}
void splitTriangles(Mesh& in, Selection& s) {
    Mesh m = in; const bool all = s.kind != Kind::Face || s.faces.empty(); Selection r; r.kind = Kind::Face; std::vector<int> of; const auto t = triangulate(in, &of); m.faces.clear(); std::vector<char> done(in.faces.size());
    for (size_t i = 0; i < t.size(); ++i) { const int f = of[i]; if (!all && !s.faces.count(f)) { if (!done[(size_t)f]) m.faces.push_back(in.faces[(size_t)f]); done[(size_t)f] = 1; continue; } if (!all) r.faces.insert((int)m.faces.size()); m.faces.push_back({t[i][0], t[i][1], t[i][2]}); }
    const Check a = check(in), b = check(m); if ((a.closed() && !b.closed()) || (!a.crowded && b.crowded)) throw Error("This tool cannot change these elements, because some parts of the mesh touch there");
    in = std::move(m); if (!all) s = r; else if (s.kind == Kind::Edge) s.edges.clear();
}

// --- Selection ---
void selectBorder(const Mesh& m, Selection& s) {
    if (s.kind != Kind::Face || s.faces.empty()) throw Error("Select one face or more"); const Topology t(m); Selection r; r.kind = Kind::Edge;
    for (auto& [e, f] : t.edges) { const auto n = std::count_if(f.begin(), f.end(), [&](int i) { return s.faces.count(i) > 0; }); if (n > 0 && ((size_t)n < f.size() || f.size() == 1)) r.edges.insert(e); }
    if (r.edges.empty()) throw Error("A closed surface has no border. Select only some of its faces"); s = r;
}
void selectFlat(const Mesh& m, Selection& s, double degrees) {
    if (s.kind != Kind::Face || s.faces.empty()) throw Error("Select one face or more"); const Topology t(m); const double least = std::cos(degrees * kPi / 180);
    for (int first : std::set<int>(s.faces)) {   // All faces compare with the first one, so a round surface does not become one area.
        const V n = m.normal((size_t)first); std::vector<int> todo{first}; std::set<int> seen{first};
        while (!todo.empty()) { const Face c = m.faces[(size_t)todo.back()]; todo.pop_back(); for (size_t i = 0; i < c.size(); ++i) for (int f : t.edges.at(edgeOf(c[i], c[(i + 1) % c.size()]))) if (dot(m.normal((size_t)f), n) >= least && seen.insert(f).second) { todo.push_back(f); s.faces.insert(f); } }
    }
}
void selectCorners(const Mesh& m, Selection& s, double degrees) {
    const Topology t(m); const double most = std::cos(degrees * kPi / 180); s = {}; s.kind = Kind::Edge;
    for (auto& [e, f] : t.edges) if (f.size() == 2 && dot(m.normal((size_t)f[0]), m.normal((size_t)f[1])) < most) s.edges.insert(e);
    if (s.edges.empty()) throw Error("The mesh has no corner edges");
}
void selectPath(const Mesh& m, Selection& s, Element a, Element b) {
    const Topology t(m); std::vector<V> mid; std::vector<std::vector<int>> next; std::vector<Edge> edges; int from = a.item, to = b.item;
    if (s.kind == Kind::Point) { mid = m.points; next = t.pointPoints; }
    else if (s.kind == Kind::Face) { next.resize(m.faces.size()); for (size_t f = 0; f < m.faces.size(); ++f) mid.push_back(m.center(f)); for (auto& [e, f] : t.edges) for (int x : f) for (int y : f) if (x != y) next[(size_t)x].push_back(y); }
    else { std::vector<std::vector<int>> of(m.points.size()); from = to = -1; for (auto& [e, f] : t.edges) { const int i = (int)edges.size(); if (e == a.edge) from = i; if (e == b.edge) to = i; edges.push_back(e); mid.push_back((at(m, e.first) + at(m, e.second)) * 0.5); of[(size_t)e.first].push_back(i); of[(size_t)e.second].push_back(i); }
        next.resize(edges.size()); for (auto& l : of) for (int x : l) for (int y : l) if (x != y) next[(size_t)x].push_back(y); }
    if (from < 0 || to < 0 || from >= (int)mid.size() || to >= (int)mid.size() || from == to) throw Error("Select two elements");
    std::vector<double> d(mid.size(), std::numeric_limits<double>::max()); std::vector<int> back(mid.size(), -1); std::priority_queue<std::pair<double, int>, std::vector<std::pair<double, int>>, std::greater<>> q; d[(size_t)from] = 0; q.push({0, from});
    while (!q.empty()) { const auto [l, i] = q.top(); q.pop(); if (i == to) break; if (l > d[(size_t)i]) continue; for (int k : next[(size_t)i]) if (const double x = l + length(mid[(size_t)k] - mid[(size_t)i]) + 1e-12; x < d[(size_t)k]) { d[(size_t)k] = x; back[(size_t)k] = i; q.push({x, k}); } }
    if (back[(size_t)to] < 0) throw Error("The two elements are not connected");
    for (int i = to; i >= 0; i = back[(size_t)i]) if (s.kind == Kind::Point) s.points.insert(i); else if (s.kind == Kind::Face) s.faces.insert(i); else s.edges.insert(edges[(size_t)i]);
}
void selectSimilar(const Mesh& m, Selection& s, double part) {
    if (s.empty()) throw Error("Select one element or more"); const Topology t(m); auto near = [&](double a, double b) { return std::fabs(a - b) <= part * std::max(a, b) + 1e-12; };
    if (s.kind == Kind::Point) { std::set<size_t> n; for (int i : s.points) n.insert(t.pointPoints[(size_t)i].size()); for (size_t i = 0; i < m.points.size(); ++i) if (n.count(t.pointPoints[i].size())) s.points.insert((int)i); return; }
    std::vector<std::pair<size_t, double>> want; auto fits = [&](size_t n, double x) { return std::any_of(want.begin(), want.end(), [&](auto& w) { return w.first == n && near(w.second, x); }); };
    if (s.kind == Kind::Edge) { auto size = [&](Edge e) { return length(at(m, e.first) - at(m, e.second)); }; for (auto& e : s.edges) if (!fits(0, size(e))) want.push_back({0, size(e)}); for (auto& [e, f] : t.edges) if (fits(0, size(e))) s.edges.insert(e); return; }
    auto area = [&](size_t f) { V n; auto& c = m.faces[f]; for (size_t i = 1; i + 1 < c.size(); ++i) n += cross(at(m, c[i]) - at(m, c[0]), at(m, c[i + 1]) - at(m, c[0])); return length(n) / 2; };
    for (int f : s.faces) if (const size_t n = m.faces[(size_t)f].size(); !fits(n, area((size_t)f))) want.push_back({n, area((size_t)f)});
    for (size_t f = 0; f < m.faces.size(); ++f) if (fits(m.faces[f].size(), area(f))) s.faces.insert((int)f);
}
void selectSecond(const Mesh& m, Selection& s, Element from) {
    if (s.size() < 3) throw Error("Select three elements or more"); const Topology t(m); const Selection was = s; s.clear();
    auto go = [&](auto& all, auto& out, auto start, auto near) {   // Counts the steps from the start in each connected group.
        std::map<std::decay_t<decltype(start)>, int> n; auto walk = [&](auto b) { std::queue<std::decay_t<decltype(start)>> q; q.push(b); n[b] = 0; while (!q.empty()) { const auto i = q.front(); q.pop(); near(i, [&](auto k) { if (all.count(k) && !n.count(k)) { n[k] = n[i] + 1; q.push(k); } }); } };
        if (all.count(start)) walk(start); for (auto& i : all) if (!n.count(i)) walk(i); for (auto& [i, k] : n) if (k % 2 == 0) out.insert(i);
    };
    if (was.kind == Kind::Point) go(was.points, s.points, from.item, [&](int i, auto f) { for (int k : t.pointPoints[(size_t)i]) f(k); });
    else if (was.kind == Kind::Face) go(was.faces, s.faces, from.item, [&](int i, auto f) { auto& c = m.faces[(size_t)i]; for (size_t k = 0; k < c.size(); ++k) for (int o : t.edges.at(edgeOf(c[k], c[(k + 1) % c.size()]))) f(o); });
    else go(was.edges, s.edges, from.edge, [&](Edge e, auto f) { for (int p : {e.first, e.second}) for (int k : t.pointPoints[(size_t)p]) f(edgeOf(p, k)); for (int k : t.edges.at(e)) if (auto& c = m.faces[(size_t)k]; c.size() == 4) for (size_t i = 0; i < 4; ++i) if (edgeOf(c[i], c[(i + 1) % 4]) == e) f(edgeOf(c[(i + 2) % 4], c[(i + 3) % 4])); });
}
Selection loopAt(const Mesh& m, Kind kind, Element h, V o, V d) {
    Edge best = h.edge; d = unit(d);
    if (kind != Kind::Edge) {   // The edge of this element that is nearest to the ray
        double near = std::numeric_limits<double>::max(); std::vector<Edge> all; const Topology t(m);
        if (kind == Kind::Point) for (int k : t.pointPoints.at((size_t)h.item)) all.push_back(edgeOf(h.item, k)); else { auto& c = m.faces.at((size_t)h.item); for (size_t i = 0; i < c.size(); ++i) all.push_back(edgeOf(c[i], c[(i + 1) % c.size()])); }
        for (auto& e : all) {
            const V a = at(m, e.first), b = at(m, e.second); double off = std::numeric_limits<double>::max();   // At a point, all edges touch the ray. Thus the middle of the edge tells the direction.
            if (kind == Kind::Point) { const V p = at(m, h.item), u = unit((e.first == h.item ? b : a) - p), w = p - o, r = d * dot(w, d) - w; off = length(r) > 1e-9 * length(w) ? -dot(unit(r), u) : -length(b - a); }
            else { const V u = b - a, w = a - o; const double x = dot(d, u), c = dot(u, u), det = c - x * x; const V p = a + u * (det > 1e-12 * c ? std::clamp((x * dot(d, w) - dot(u, w)) / det, 0.0, 1.0) : 0) - o; off = length(p - d * dot(p, d)); }
            if (off < near) { near = off; best = e; }
        }
        if (best.first < 0) throw Error("This point has no edges");
    }
    Selection r; r.kind = Kind::Edge; r.edges = {best};
    if (kind == Kind::Face) { const Topology t(m); selectRing(m, r); Selection f; f.kind = Kind::Face; f.faces = {h.item}; if (m.faces[(size_t)h.item].size() == 4) for (auto& e : r.edges) for (int i : t.edges.at(e)) if (m.faces[(size_t)i].size() == 4) f.faces.insert(i); return f; }
    selectLoop(m, r); return converted(m, r, kind);
}
}
