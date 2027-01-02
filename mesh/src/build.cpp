// SPDX-License-Identifier: LGPL-2.1-or-later
// Tools that make larger structures or open the mesh: spin, thicken, wire frame, grid, rip, separate. Also the tools that change the form of the selection.
#include "mesh.h"
#include <algorithm>
#include <functional>
namespace occumesh {
using Way = std::pair<int, int>;                        // An edge with its direction
static const V& at(const Mesh& m, int i) { return m.points[(size_t)i]; }
static constexpr double kPi = 3.14159265358979323846;
static std::vector<char> looseOf(const Mesh& m) { std::vector<char> l(m.points.size(), 1); for (auto& f : m.faces) for (int i : f) l[(size_t)i] = 0; return l; }
static std::map<Way, int> borderOf(const Mesh& m, const std::set<int>& g) {
    std::map<Way, int> all, r; for (int f : g) { auto& c = m.faces[(size_t)f]; for (size_t i = 0; i < c.size(); ++i) all[{c[i], c[(i + 1) % c.size()]}] = f; }
    for (auto& [w, f] : all) if (!all.count({w.second, w.first})) r[w] = f;
    return r;
}
static std::set<int> facesOrAll(const Mesh& m, const Selection& s) { if (s.kind == Kind::Face && !s.faces.empty()) return s.faces; std::set<int> r; for (size_t f = 0; f < m.faces.size(); ++f) r.insert((int)f); return r; }
static void mustStay(const Mesh& was, const Mesh& now) { const Check a = check(was), b = check(now); if ((a.closed() && !b.closed()) || (!a.crowded && b.crowded)) throw Error("This tool cannot change these elements, because some parts of the mesh touch there"); }
static void limit(size_t n) { if (n > 100000) throw Error("The mesh would have too many points"); }

// --- Spin ---
void spin(Mesh& in, Selection& sel, V o, V axis, double degrees, int steps, double rise) {
    axis = unit(axis); if (length(axis) < 0.5) throw Error("The axis is not correct"); if (steps < 1 || steps > 200) throw Error("Use 1 to 200 steps");
    if (std::fabs(degrees) < 0.01) throw Error("The angle must not be 0"); if (std::fabs(degrees) > 360 + 1e-9 && rise == 0) throw Error("More than one turn needs a height"); if (std::fabs(degrees) > 36000) throw Error("The angle is too large");
    const bool full = rise == 0 && std::fabs(std::fabs(degrees) - 360) < 1e-6; if (full && steps < 3) throw Error("A full turn needs 3 steps or more"); if (std::fabs(degrees) / steps > 179) throw Error("Use more steps for this angle");
    Mesh m = in; const auto loose = looseOf(m); const Topology t(m); std::map<Way, int> border; bool sheetLike = true; const bool faces = sel.kind == Kind::Face;
    if (sel.empty() || sel.kind == Kind::Point) throw Error("Select faces or edges");
    if (faces) { border = borderOf(m, sel.faces); if (border.empty()) throw Error("A closed surface has no border. Select only some of its faces"); for (auto& [w, f] : border) sheetLike &= t.edges.at(edgeOf(w.first, w.second)).size() == 1; if (full && !sheetLike) throw Error("For a full turn, select all faces of a flat mesh. For faces of a solid, use less than 360 degrees"); }
    else for (auto& e : sel.edges) { auto& f = t.edges.at(e); auto& c = m.faces[(size_t)f[0]]; Way w{e.first, e.second}; for (size_t i = 0; i < c.size(); ++i) if (c[i] == e.second && c[(i + 1) % c.size()] == e.first) w = {e.second, e.first}; border[w] = f[0]; sheetLike &= f.size() == 1; }
    const bool attach = faces || (sheetLike && !full);   // Edges that have two faces, and edges for a full turn, give a separate surface.
    double size = 0; for (auto& p : m.points) size = std::max(size, length(p - o)); const double eps = 1e-6 * size + 1e-12;
    auto turned = [&](const V& p, double part) { const V w = p - o, h = axis * dot(w, axis), x = w - h, y = cross(axis, x); const double a = degrees * kPi / 180 * part; return o + h + x * std::cos(a) + y * std::sin(a) + axis * (rise * part); };
    std::set<int> ring; for (auto& [w, f] : border) { ring.insert(w.first); ring.insert(w.second); } limit(m.points.size() + ring.size() * (size_t)(steps + 1));
    std::map<int, int> first; std::vector<int> made; Mesh alone; Mesh& out = attach ? m : alone; std::map<int, int> nowAt; std::set<int> fixed;
    for (int i : ring) { if (rise == 0) if (const V w = at(m, i) - o; length(w - axis * dot(w, axis)) < eps) fixed.insert(i); if (attach) first[i] = i; else { first[i] = (int)alone.points.size(); alone.points.push_back(at(m, i)); } }
    std::vector<Face> bottoms; if (faces && !full && sheetLike) for (int f : sel.faces) bottoms.push_back(Face(m.faces[(size_t)f].rbegin(), m.faces[(size_t)f].rend()));
    std::map<int, int> last = first; Selection r; r.kind = Kind::Face;
    for (int k = 1; k <= steps; ++k) {
        std::map<int, int> next; for (int i : ring) { if (fixed.count(i)) next[i] = first[i]; else if (full && k == steps) next[i] = first[i]; else { next[i] = (int)out.points.size(); const V p = turned(at(in, i), double(k) / steps); out.points.push_back(p); } }
        for (auto& [w, f] : border) { Face q = faces ? Face{last[w.first], last[w.second], next[w.second], next[w.first]} : Face{last[w.second], last[w.first], next[w.first], next[w.second]}; out.faces.push_back(q); }
        last = next;
    }
    if (faces && !full) {   // The selected faces go to the end. A flat mesh keeps a copy at the start.
        std::set<int> inner; for (int f : sel.faces) for (int i : m.faces[(size_t)f]) if (!ring.count(i)) inner.insert(i);
        std::map<int, int> copy; if (sheetLike) for (int i : inner) { copy[i] = (int)m.points.size(); const V p = at(m, i); m.points.push_back(p); }
        for (auto& b : bottoms) { for (int& i : b) if (auto c = copy.find(i); c != copy.end()) i = c->second; }
        for (int i : inner) m.points[(size_t)i] = turned(at(in, i), 1);
        for (int f : sel.faces) for (int& i : m.faces[(size_t)f]) if (auto k = last.find(i); k != last.end()) i = k->second;
        m.faces.insert(m.faces.end(), bottoms.begin(), bottoms.end());
    } else if (faces) { std::vector<Face> k; for (size_t f = 0; f < m.faces.size(); ++f) if (!sel.faces.count((int)f)) k.push_back(m.faces[f]); m.faces = k; }
    if (!attach) { outward(alone); clean(alone); joinMesh(m, r, alone); }
    if (faces && !full) r.faces = sel.faces;
    std::set<Edge> sharp; for (auto& [e, f] : Topology(m).edges) if (m.sharp.count(e)) sharp.insert(e); m.sharp = sharp;
    clean(m, &r, &loose); if (sheetLike && faces) outward(m);
    const Check a = check(in), b = check(m); if ((a.closed() && attach && !b.closed()) || (!a.crowded && b.crowded)) throw Error("This tool cannot change these elements, because some parts of the mesh would touch"); if (m.faces.empty()) throw Error("The selection is on the axis");
    in = std::move(m); sel = r;
}

// --- Thicken and wire frame: two surfaces with a distance ---
void thicken(Mesh& in, Selection& s, double d) {
    if (d == 0) throw Error("The thickness must not be 0"); Mesh m = in; Selection f; f.kind = Kind::Face; f.faces = facesOrAll(m, s); selectLinked(m, f); const auto g = f.faces; Mesh part; part.points = m.points; for (int i : g) part.faces.push_back(m.faces[(size_t)i]);
    if (const Check c = check(part); c.crowded || c.turned) throw Error("The faces do not have the same side. Select Outside first");
    const auto n = pointNormals(part, {}); std::map<int, int> front, back; limit(m.points.size() * 3);
    // All faces of a piece get the thickness.
    std::set<int> used; for (auto& c : part.faces) used.insert(c.begin(), c.end());
    for (int i : used) { front[i] = (int)m.points.size(); m.points.push_back(at(in, i)); } for (int i : used) { back[i] = (int)m.points.size(); m.points.push_back(at(in, i) - n[(size_t)i] * d); }
    const auto border = borderOf(in, g); std::vector<Face> keep; for (size_t k = 0; k < in.faces.size(); ++k) if (!g.count((int)k)) keep.push_back(in.faces[k]); const size_t own = keep.size(); m.faces = keep; Selection r; r.kind = Kind::Face;
    for (auto& c : part.faces) { Face a, b; for (int i : c) { a.push_back(front[i]); b.insert(b.begin(), back[i]); } for (size_t i = 0; i < c.size(); ++i) { const int p = c[i], q = c[(i + 1) % c.size()]; if (dot(at(m, back[q]) - at(m, back[p]), at(in, q) - at(in, p)) <= 0) throw Error("The thickness is too large for this shape"); } m.faces.push_back(a); m.faces.push_back(b); }
    for (auto& [w, k] : border) m.faces.push_back({front[w.second], front[w.first], back[w.first], back[w.second]});
    for (size_t k = own; k < m.faces.size(); ++k) r.faces.insert((int)k);
    std::set<Edge> sharp; const Topology t(m); for (auto& e : in.sharp) { if (t.edges.count(e)) sharp.insert(e); if (front.count(e.first) && front.count(e.second)) for (auto* k : {&front, &back}) if (const Edge q = edgeOf((*k)[e.first], (*k)[e.second]); t.edges.count(q)) sharp.insert(q); } m.sharp = sharp;
    const auto loose = looseOf(in); clean(m, &r, &loose); if (d < 0) outward(m); mustStay(in, m); in = std::move(m); s = r;
}
void wireFrame(Mesh& in, Selection& s, double w) {
    if (!(w > 0)) throw Error("The width must be more than 0"); if (const Check c = check(in); c.crowded || c.turned) throw Error("The faces do not have the same side. Select Outside first");
    const auto open = facesOrAll(in, s); Mesh m = in; const auto n = pointNormals(in, {}); const int k = (int)in.points.size(); limit((size_t)k * 2 + in.triangles() * 6);
    for (int i = 0; i < k; ++i) m.points.push_back(at(in, i) - n[(size_t)i] * w); m.faces.clear(); Selection r; r.kind = Kind::Face;
    for (size_t f = 0; f < in.faces.size(); ++f) {
        const Face& c = in.faces[f]; const size_t q = c.size(); const V u = in.normal(f);
        if (!open.count((int)f)) { m.faces.push_back(c); Face b; for (int i : c) b.insert(b.begin(), i + k); m.faces.push_back(b); continue; }
        std::vector<V> p; for (size_t i = 0; i < q; ++i) { const V a = at(in, c[(i + q - 1) % q]), b = at(in, c[i]), e = at(in, c[(i + 1) % q]), x = cross(u, unit(b - a)), y = cross(u, unit(e - b)); const double z = 1 + dot(x, y); if (z < 0.02) throw Error("The corner is too sharp for this tool"); p.push_back(b + (x + y) * (w / z)); }
        for (size_t i = 0; i < q; ++i) if (dot(p[(i + 1) % q] - p[i], at(in, c[(i + 1) % q]) - at(in, c[i])) <= 0) throw Error("The width is too large for these faces");
        const int a = (int)m.points.size(); for (auto& x : p) m.points.push_back(x);   // The bar between two faces at 90 degrees is square.
        for (size_t i = 0; i < q; ++i) { const int j = (int)((i + 1) % q), h = (int)i, x = c[i], y = c[(i + 1) % q]; m.faces.push_back({x, y, a + j, a + h}); m.faces.push_back({y + k, x + k, a + h, a + j}); }
    }
    std::map<Way, int> all; for (size_t f = 0; f < in.faces.size(); ++f) for (size_t i = 0; i < in.faces[f].size(); ++i) all[{in.faces[f][i], in.faces[f][(i + 1) % in.faces[f].size()]}] = 1;
    for (auto& [e, f] : all) if (!all.count({e.second, e.first})) m.faces.push_back({e.second, e.first, e.first + k, e.second + k});
    for (auto& e : in.sharp) m.sharp.insert({e.first + k, e.second + k}); for (size_t f = 0; f < m.faces.size(); ++f) r.faces.insert((int)f);
    const auto loose = looseOf(in); std::vector<char> l = loose; l.resize((size_t)k * 2, 0); clean(m, &r, &l); mustStay(in, m); in = std::move(m); s = r;
}

// --- Grid ---
void gridFill(Mesh& in, Selection& s) {
    Mesh m = in; Face loop; const auto loose = looseOf(in);
    if (s.kind == Kind::Face) { if (s.faces.size() != 1) throw Error("Select one face, or the edges around a hole"); loop = m.faces[(size_t)*s.faces.begin()]; m.faces.erase(m.faces.begin() + *s.faces.begin()); }
    else {
        const auto e = converted(in, s, Kind::Edge).edges; const Topology t(in); std::map<int, int> next; if (e.size() < 4) throw Error("Select the edges around a hole");
        for (auto& k : e) { auto& f = t.edges.at(k); if (f.size() != 1) throw Error("Select only the edges around a hole"); auto& c = in.faces[(size_t)f[0]]; Way w{k.second, k.first}; for (size_t i = 0; i < c.size(); ++i) if (c[i] == k.second && c[(i + 1) % c.size()] == k.first) w = {k.first, k.second}; if (!next.emplace(w.first, w.second).second) throw Error("Select the edges of only one hole"); }
        int i = next.begin()->first; do { loop.push_back(i); auto k = next.find(i); if (k == next.end()) throw Error("The edges must go around the hole"); i = k->second; } while (i != loop[0] && loop.size() <= next.size()); if (loop.size() != next.size()) throw Error("Select the edges of only one hole");
    }
    const size_t n = loop.size(); if (n < 4 || n % 2) throw Error("The border must have an even number of edges, 4 or more"); if (n > 400) throw Error("The border has too many edges");
    std::vector<double> turn; for (size_t i = 0; i < n; ++i) turn.push_back(std::acos(std::clamp(dot(unit(at(m, loop[i]) - at(m, loop[(i + n - 1) % n])), unit(at(m, loop[(i + 1) % n]) - at(m, loop[i]))), -1.0, 1.0)));
    double best = -1e9; size_t a = 1, from = 0; for (size_t x = 1; x < n / 2; ++x) for (size_t o = 0; o < n; ++o) { const double k = turn[o] + turn[(o + x) % n] + turn[(o + n / 2) % n] + turn[(o + x + n / 2) % n] - 0.5 * std::fabs((double)x - (double)n / 4) / (double)n; if (k > best + 1e-9) { best = k; a = x; from = o; } }
    std::rotate(loop.begin(), loop.begin() + (std::ptrdiff_t)from, loop.end()); const size_t b = n / 2 - a; std::vector<std::vector<int>> g(a + 1, std::vector<int>(b + 1, -1));
    for (size_t i = 0; i <= a; ++i) { g[i][0] = loop[i]; g[a - i][b] = loop[a + b + i]; } for (size_t j = 0; j <= b; ++j) { g[a][j] = loop[a + j]; g[0][b - j] = loop[(2 * a + b + j) % n]; }
    for (size_t i = 1; i < a; ++i) for (size_t j = 1; j < b; ++j) { const double u = (double)i / (double)a, v = (double)j / (double)b; auto q = [&](size_t x, size_t y) { return at(m, g[x][y]); };
        const V p = q(i, 0) * (1 - v) + q(i, b) * v + q(0, j) * (1 - u) + q(a, j) * u - (q(0, 0) * ((1 - u) * (1 - v)) + q(a, 0) * (u * (1 - v)) + q(0, b) * ((1 - u) * v) + q(a, b) * (u * v)); g[i][j] = (int)m.points.size(); m.points.push_back(p); }
    Selection r; r.kind = Kind::Face; for (size_t i = 0; i < a; ++i) for (size_t j = 0; j < b; ++j) { r.faces.insert((int)m.faces.size()); m.faces.push_back({g[i][j], g[i + 1][j], g[i + 1][j + 1], g[i][j + 1]}); }
    const Check x = check(in), y = check(m); if ((x.closed() && !y.closed()) || (!x.crowded && y.crowded)) throw Error("The grid would touch other faces. Divide them first"); clean(m, &r, &loose); in = std::move(m); s = r;
}

// --- Rip and separate ---
void rip(Mesh& in, Selection& s) {
    Mesh m = in; const Topology t(m); std::set<Edge> cut; Selection r = s;
    if (s.kind == Kind::Face) { if (s.faces.empty()) throw Error("Select one element or more"); for (auto& [w, f] : borderOf(m, s.faces)) if (t.edges.at(edgeOf(w.first, w.second)).size() > 1) cut.insert(edgeOf(w.first, w.second)); if (cut.empty()) throw Error("These faces are separate already"); }
    else { for (auto& e : converted(m, s, Kind::Edge).edges) if (t.edges.at(e).size() > 1) cut.insert(e); if (cut.empty()) throw Error("Select a line of edges in the surface"); }
    std::set<int> pts; for (auto& e : cut) { pts.insert(e.first); pts.insert(e.second); } std::map<std::pair<int, int>, int> group;   // (point, face) to the new number of the point
    bool any = false;
    for (int p : pts) {   // The faces around the point, in groups that the line of edges divides
        auto& f = t.pointFaces[(size_t)p]; std::map<int, int> up; for (int i : f) up[i] = i; std::function<int(int)> root = [&](int i) { while (up[i] != i) i = up[i]; return i; };
        for (int q : t.pointPoints[(size_t)p]) if (const Edge e = edgeOf(p, q); !cut.count(e)) { auto& g = t.edges.at(e); for (size_t i = 1; i < g.size(); ++i) up[root(g[i])] = root(g[0]); }
        std::map<int, std::vector<int>> by; for (int i : f) by[root(i)].push_back(i); if (by.size() < 2) continue; any = true; size_t most = 0; int keep = -1;
        for (auto& [k, l] : by) { const bool mine = s.kind == Kind::Face && std::any_of(l.begin(), l.end(), [&](int i) { return s.faces.count(i) > 0; }); if (!mine && l.size() > most) { most = l.size(); keep = k; } }
        for (auto& [k, l] : by) if (k != keep) { const int n = (int)m.points.size(); const V o = at(m, p); m.points.push_back(o); for (int i : l) group[{p, i}] = n; }
    }
    if (!any) throw Error("Select a longer line of edges. One edge inside the surface cannot open");
    std::set<Edge> sharp; for (size_t f = 0; f < m.faces.size(); ++f) { auto& c = m.faces[f]; const Face old = c; for (int& i : c) if (auto k = group.find({i, (int)f}); k != group.end()) i = k->second; for (size_t i = 0; i < c.size(); ++i) if (in.sharp.count(edgeOf(old[i], old[(i + 1) % c.size()]))) sharp.insert(edgeOf(c[i], c[(i + 1) % c.size()])); } m.sharp = sharp;
    if (s.kind != Kind::Face) {   // Select one side of the gap. (edge, face) is a side. Two sides are together if their faces are in the same group at a common point.
        r = {}; r.kind = Kind::Edge; auto now = [&](int p, int f) { auto k = group.find({p, f}); return k == group.end() ? p : k->second; }; std::set<std::pair<Edge, int>> seen; std::set<Edge> done; std::map<int, std::vector<Edge>> of; for (auto& e : cut) { of[e.first].push_back(e); of[e.second].push_back(e); }
        for (auto& e : cut) if (!done.count(e)) { std::vector<std::pair<Edge, int>> todo{{e, t.edges.at(e).back()}}; while (!todo.empty()) { const auto [k, f] = todo.back(); todo.pop_back(); if (!done.insert(k).second) continue; r.edges.insert(edgeOf(now(k.first, f), now(k.second, f)));
            for (int p : {k.first, k.second}) for (auto& o : of[p]) if (!done.count(o)) for (int g : t.edges.at(o)) if (now(p, g) == now(p, f)) { todo.push_back({o, g}); break; } } }
    }
    in = std::move(m); s = r;
}
Mesh separate(Mesh& in, Selection& s) {
    if (s.kind != Kind::Face || s.faces.empty()) throw Error("Select one face or more"); if (s.faces.size() == in.faces.size()) throw Error("Select only some of the faces");
    Mesh m = in, o; const auto loose = looseOf(in); o.points = in.points; o.sharp = in.sharp; for (int f : s.faces) o.faces.push_back(in.faces[(size_t)f]);
    std::vector<Face> k; for (size_t f = 0; f < in.faces.size(); ++f) if (!s.faces.count((int)f)) k.push_back(in.faces[f]); m.faces = k;
    for (Mesh* x : {&m, &o}) { std::set<Edge> e; for (auto& [q, f] : Topology(*x).edges) if (x->sharp.count(q)) e.insert(q); x->sharp = e; }
    clean(m, nullptr, &loose); clean(o); in = std::move(m); s = {}; s.kind = Kind::Face; return o;
}

// --- The form of the selection ---
void deform(Mesh& in, const Selection& s, Form form, int axis, bool other, double value) {
    const auto p = pointsOf(in, s); if (p.size() < 2) throw Error("Select two points or more"); if (!std::isfinite(value)) throw Error("The value is not correct"); Mesh m = in; V lo = at(m, *p.begin()), hi = lo, c; for (int i : p) { const V q = at(m, i); c += q; for (int a = 0; a < 3; ++a) { lo[a] = std::min(lo[a], q[a]); hi[a] = std::max(hi[a], q[a]); } } c = c * (1.0 / (double)p.size());
    if (form == Form::Ball) { double r = 0; for (int i : p) r += length(at(m, i) - c) / (double)p.size(); if (r < 1e-12) throw Error("The points are at one position"); for (int i : p) { const V w = at(m, i) - c; if (length(w) > 1e-9 * r) m.points[(size_t)i] = c + w * (1 - value) + unit(w) * (r * value); } in = std::move(m); return; }
    const double h = hi[axis] - lo[axis]; if (!(h > 1e-9)) throw Error("The selection is flat in this direction. Use a different direction"); const V mid = (lo + hi) * 0.5; int u = (axis + 1) % 3, v = (axis + 2) % 3; if (other) std::swap(u, v);
    const double rad = value * kPi / 180; if (form == Form::Lean && std::fabs(value) > 80) throw Error("Use an angle of 80 degrees or less"); if (form == Form::Bend && std::fabs(value) > 360) throw Error("Use an angle of 360 degrees or less"); if (form == Form::Twist && std::fabs(value) > 36000) throw Error("The angle is too large"); if (form == Form::Taper && value < 0) throw Error("The value must be 0 or more");
    for (int i : p) {
        V& q = m.points[(size_t)i]; const double t = (q[axis] - lo[axis]) / h, x = q[u] - mid[u], y = q[v] - mid[v];
        if (form == Form::Lean) q[u] += std::tan(rad) * t * h;
        else if (form == Form::Taper) { const double k = 1 + (value - 1) * t; q[u] = mid[u] + x * k; q[v] = mid[v] + y * k; }
        else if (form == Form::Twist) { const double a = rad * t * (other ? -1 : 1); q[u] = mid[u] + x * std::cos(a) - y * std::sin(a); q[v] = mid[v] + x * std::sin(a) + y * std::cos(a); }
        else if (std::fabs(rad) > 1e-9) { const double r = h / rad, a = t * rad; if ((r - x) * r <= 0) throw Error("The angle is too large for the width of the selection"); q[axis] = lo[axis] + (r - x) * std::sin(a); q[u] = mid[u] + r - (r - x) * std::cos(a); }
    }
    in = std::move(m);
}
}
