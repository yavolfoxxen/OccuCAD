// SPDX-License-Identifier: LGPL-2.1-or-later
// Basic data of a mesh, the simple shapes, triangles, the smooth surface and the pointer.
#include "mesh.h"
#include <algorithm>
#include <limits>
#include <numeric>
#include <queue>
namespace occumesh {
constexpr double kPi = 3.14159265358979323846;
static V newell(const Mesh& m, const Face& f) {   // The length is two times the area.
    V n; const V& o = m.points[(size_t)f[0]];
    for (size_t i = 1; i + 1 < f.size(); ++i) n += cross(m.points[(size_t)f[i]] - o, m.points[(size_t)f[i + 1]] - o);
    return n;
}
V Mesh::normal(size_t f) const { return unit(newell(*this, faces[f])); }
V Mesh::center(size_t f) const { V c; for (int i : faces[f]) c += points[(size_t)i]; return c * (1.0 / (double)faces[f].size()); }
double Mesh::volume() const {
    double v = 0;
    for (auto& f : faces) for (size_t i = 1; i + 1 < f.size(); ++i) v += dot(points[(size_t)f[0]], cross(points[(size_t)f[i]], points[(size_t)f[i + 1]])) / 6;
    return v;
}
size_t Mesh::triangles() const { size_t n = 0; for (auto& f : faces) n += f.size() - 2; return n; }

Topology::Topology(const Mesh& m) : pointFaces(m.points.size()), pointPoints(m.points.size()) {
    for (size_t f = 0; f < m.faces.size(); ++f) {
        auto& c = m.faces[f];
        for (size_t i = 0; i < c.size(); ++i) { pointFaces[(size_t)c[i]].push_back((int)f); edges[edgeOf(c[i], c[(i + 1) % c.size()])].push_back((int)f); }
    }
    for (auto& [e, f] : edges) { pointPoints[(size_t)e.first].push_back(e.second); pointPoints[(size_t)e.second].push_back(e.first); }
}
Check check(const Mesh& m) {
    Check r; std::map<Edge, std::array<int, 2>> n; std::vector<char> used(m.points.size());
    for (auto& f : m.faces) for (size_t i = 0; i < f.size(); ++i) { const int a = f[i], b = f[(i + 1) % f.size()]; ++n[edgeOf(a, b)][a < b]; used[(size_t)a] = 1; }
    for (auto& [e, k] : n) { const int s = k[0] + k[1]; if (s == 1) ++r.open; else if (s > 2) ++r.crowded; else if (k[0] != 1) ++r.turned; }
    r.loose = (int)std::count(used.begin(), used.end(), 0);
    return r;
}
void clean(Mesh& m, Selection* s, const std::vector<char>* loose) {
    // Equal corners in sequence become one. A face that touches itself at a point becomes two faces.
    std::vector<Face> out; std::vector<int> faceNow(m.faces.size(), -1);
    for (size_t k = 0; k < m.faces.size(); ++k) {
        std::vector<Face> todo{m.faces[k]};
        while (!todo.empty()) {
            Face f = std::move(todo.back()), g; todo.pop_back();
            for (int i : f) if (g.empty() || g.back() != i) g.push_back(i);
            while (g.size() > 1 && g.front() == g.back()) g.pop_back();
            bool two = false;
            for (size_t i = 0; i < g.size() && !two; ++i) for (size_t j = i + 1; j < g.size() && !two; ++j) if (g[i] == g[j]) {
                todo.push_back(Face(g.begin() + (std::ptrdiff_t)i, g.begin() + (std::ptrdiff_t)j)); Face r(g.begin(), g.begin() + (std::ptrdiff_t)i); r.insert(r.end(), g.begin() + (std::ptrdiff_t)j, g.end()); todo.push_back(r); two = true;
            }
            if (two || g.size() < 3) continue;
            if (faceNow[k] < 0) faceNow[k] = (int)out.size();
            out.push_back(g);
        }
    }
    // Two faces with the same corners in opposite directions have no space between them.
    std::map<Face, std::vector<size_t>> same; for (size_t i = 0; i < out.size(); ++i) { Face f = out[i]; std::sort(f.begin(), f.end()); same[f].push_back(i); }
    std::vector<char> gone(out.size());
    auto turned = [](Face f) { std::rotate(f.begin(), std::min_element(f.begin(), f.end()), f.end()); return f; };
    for (auto& [key, v] : same) if (v.size() > 1) for (size_t a = 0; a < v.size(); ++a) for (size_t b = a + 1; b < v.size() && !gone[v[a]]; ++b) {
        if (gone[v[b]]) continue;
        Face r(out[v[b]].rbegin(), out[v[b]].rend());
        if (turned(out[v[a]]) == turned(r)) gone[v[a]] = gone[v[b]] = 1; else if (turned(out[v[a]]) == turned(out[v[b]])) gone[v[b]] = 1;
    }
    std::vector<int> place(out.size(), -1); m.faces.clear();
    for (size_t i = 0; i < out.size(); ++i) if (!gone[i]) { place[i] = (int)m.faces.size(); m.faces.push_back(std::move(out[i])); }
    std::vector<char> used(m.points.size()); for (auto& f : m.faces) for (int i : f) used[(size_t)i] = 1;
    if (loose) for (size_t i = 0; i < loose->size(); ++i) if ((*loose)[i]) used[i] = 1;
    std::vector<int> now(m.points.size(), -1); std::vector<V> p;
    for (size_t i = 0; i < used.size(); ++i) if (used[i]) { now[i] = (int)p.size(); p.push_back(m.points[i]); }
    m.points = std::move(p); std::set<Edge> have;
    for (auto& f : m.faces) for (int& i : f) i = now[(size_t)i];
    for (auto& f : m.faces) for (size_t i = 0; i < f.size(); ++i) have.insert(edgeOf(f[i], f[(i + 1) % f.size()]));
    auto edges = [&](const std::set<Edge>& v) { std::set<Edge> r; for (auto& e : v) if ((size_t)e.second < now.size() && now[(size_t)e.first] >= 0 && now[(size_t)e.second] >= 0) if (Edge q = edgeOf(now[(size_t)e.first], now[(size_t)e.second]); have.count(q)) r.insert(q); return r; };
    m.sharp = edges(m.sharp);
    if (!s) return;
    s->edges = edges(s->edges); std::set<int> r;
    for (int i : s->points) if ((size_t)i < now.size() && now[(size_t)i] >= 0) r.insert(now[(size_t)i]);
    s->points = r; r.clear();
    for (int i : s->faces) if ((size_t)i < faceNow.size() && faceNow[(size_t)i] >= 0 && place[(size_t)faceNow[(size_t)i]] >= 0) r.insert(place[(size_t)faceNow[(size_t)i]]);
    s->faces = r;
}

// --- Shapes ---
static Mesh cube(int n, double size) {   // Points of a box with n x n faces on each side
    Mesh m; std::map<std::array<int, 3>, int> id;
    auto at = [&](std::array<int, 3> k) { auto [it, fresh] = id.try_emplace(k, (int)m.points.size()); if (fresh) m.points.push_back({(double(k[0]) / n - 0.5) * size, (double(k[1]) / n - 0.5) * size, (double(k[2]) / n - 0.5) * size}); return it->second; };
    for (int a = 0; a < 3; ++a) for (int side = 0; side < 2; ++side) for (int i = 0; i < n; ++i) for (int j = 0; j < n; ++j) {
        const int u = (a + 1) % 3, v = (a + 2) % 3; Face f;
        for (auto [du, dv] : {std::pair{0, 0}, {1, 0}, {1, 1}, {0, 1}}) { std::array<int, 3> k{}; k[(size_t)a] = side * n; k[(size_t)u] = i + du; k[(size_t)v] = j + dv; f.push_back(at(k)); }
        if (!side) std::reverse(f.begin(), f.end());
        m.faces.push_back(f);
    }
    return m;
}
static void positive(std::initializer_list<double> v) { for (double x : v) if (!(x > 1e-6 && x <= 1e6)) throw Error("The size must be more than 0"); }
Mesh box(V size, int parts) {
    positive({size.x, size.y, size.z}); Mesh m = cube(std::clamp(parts, 1, 40), 1);
    for (V& p : m.points) p = {p.x * size.x, p.y * size.y, p.z * size.z};
    return m;
}
Mesh ball(double radius, int parts) {
    positive({radius}); Mesh m = cube(std::clamp(parts, 2, 40), 2);
    for (V& p : m.points) { V q; for (int a = 0; a < 3; ++a) q[a] = std::tan(p[a] * kPi / 4); p = unit(q) * radius; }   // The faces then have almost the same size.
    return m;
}
Mesh cylinder(double r, double h, int n) {
    positive({r, h}); n = std::clamp(n, 3, 200); Mesh m; Face top, bottom;
    for (int k = 0; k < 2; ++k) for (int i = 0; i < n; ++i) m.points.push_back({r * std::cos(2 * kPi * i / n), r * std::sin(2 * kPi * i / n), (k - 0.5) * h});
    for (int i = 0; i < n; ++i) { const int j = (i + 1) % n; m.faces.push_back({i, j, n + j, n + i}); top.push_back(n + i); bottom.insert(bottom.begin(), i); }
    m.faces.push_back(top); m.faces.push_back(bottom); return m;
}
Mesh cone(double r, double h, int n) {
    positive({r, h}); n = std::clamp(n, 3, 200); Mesh m; Face bottom;
    for (int i = 0; i < n; ++i) m.points.push_back({r * std::cos(2 * kPi * i / n), r * std::sin(2 * kPi * i / n), -h / 2});
    m.points.push_back({0, 0, h / 2});
    for (int i = 0; i < n; ++i) { m.faces.push_back({i, (i + 1) % n, n}); bottom.insert(bottom.begin(), i); }
    m.faces.push_back(bottom); return m;
}
Mesh torus(double r, double t, int n, int k) {
    positive({r, t}); if (t >= r) throw Error("The tube must be smaller than the ring"); n = std::clamp(n, 3, 200); k = std::clamp(k, 3, 100); Mesh m;
    for (int i = 0; i < n; ++i) for (int j = 0; j < k; ++j) { const double a = 2 * kPi * i / n, b = 2 * kPi * j / k, q = r + t * std::cos(b); m.points.push_back({q * std::cos(a), q * std::sin(a), t * std::sin(b)}); }
    for (int i = 0; i < n; ++i) for (int j = 0; j < k; ++j) { const int a = (i + 1) % n, b = (j + 1) % k; m.faces.push_back({i * k + j, a * k + j, a * k + b, i * k + b}); }
    return m;
}
Mesh sheet(double x, double y, int n) {
    positive({x, y}); n = std::clamp(n, 1, 100); Mesh m;
    for (int j = 0; j <= n; ++j) for (int i = 0; i <= n; ++i) m.points.push_back({(double(i) / n - 0.5) * x, (double(j) / n - 0.5) * y, 0});
    for (int j = 0; j < n; ++j) for (int i = 0; i < n; ++i) { const int a = j * (n + 1) + i; m.faces.push_back({a, a + 1, a + n + 2, a + n + 1}); }
    return m;
}
struct Cell { int64_t x, y, z; bool operator==(const Cell& o) const { return x == o.x && y == o.y && z == o.z; } };
struct CellHash { size_t operator()(const Cell& c) const { return (size_t)((uint64_t)c.x * 73856093 ^ (uint64_t)c.y * 19349663 ^ (uint64_t)c.z * 83492791); } };
Mesh fromTriangles(const std::vector<V>& c, double weld) {
    Mesh m; std::unordered_multimap<Cell, int, CellHash> grid; const double k = std::max(weld, 1e-9) * 2; std::vector<int> id;
    for (const V& p : c) {
        if (!(std::fabs(p.x) + std::fabs(p.y) + std::fabs(p.z) < 1e7)) throw Error("The mesh has a position that is not correct");
        const Cell o{(int64_t)std::floor(p.x / k), (int64_t)std::floor(p.y / k), (int64_t)std::floor(p.z / k)}; int found = -1;
        for (int a = -1; a < 2 && found < 0; ++a) for (int b = -1; b < 2 && found < 0; ++b) for (int d = -1; d < 2 && found < 0; ++d) {
            auto r = grid.equal_range({o.x + a, o.y + b, o.z + d}); for (auto i = r.first; i != r.second; ++i) if (length(m.points[(size_t)i->second] - p) <= weld) { found = i->second; break; }
        }
        if (found < 0) { found = (int)m.points.size(); m.points.push_back(p); grid.insert({o, found}); }
        id.push_back(found);
    }
    for (size_t i = 0; i + 2 < id.size(); i += 3) if (id[i] != id[i + 1] && id[i + 1] != id[i + 2] && id[i] != id[i + 2]) m.faces.push_back({id[i], id[i + 1], id[i + 2]});
    clean(m); return m;
}

// --- Triangles ---
static void plane2d(const V& n, V& u, V& v) { u = unit(cross(std::fabs(n.x) < 0.8 ? V{1, 0, 0} : V{0, 1, 0}, n)); v = cross(n, u); }
static void ears(const Mesh& m, const Face& f, std::vector<std::array<int, 3>>& out) {
    if (f.size() == 3) { out.push_back({f[0], f[1], f[2]}); return; }
    V n = unit(newell(m, f)), u, v; plane2d(n, u, v);
    std::vector<std::array<double, 2>> q; double size = 0; for (int i : f) { const V d = m.points[(size_t)i] - m.points[(size_t)f[0]]; q.push_back({dot(d, u), dot(d, v)}); size = std::max(size, length(d)); }
    const double eps = 1e-12 * size * size;
    auto area = [&](size_t a, size_t b, size_t c) { return (q[b][0] - q[a][0]) * (q[c][1] - q[a][1]) - (q[b][1] - q[a][1]) * (q[c][0] - q[a][0]); };
    if (f.size() == 4) {   // The shorter diagonal that is in the face
        const bool a = area(0, 1, 2) > eps && area(0, 2, 3) > eps, b = area(1, 2, 3) > eps && area(1, 3, 0) > eps;
        const double la = length(m.points[(size_t)f[0]] - m.points[(size_t)f[2]]), lb = length(m.points[(size_t)f[1]] - m.points[(size_t)f[3]]);
        if (a && (!b || la <= lb * (1 + 1e-9))) { out.push_back({f[0], f[1], f[2]}); out.push_back({f[0], f[2], f[3]}); return; }
        if (b) { out.push_back({f[1], f[2], f[3]}); out.push_back({f[1], f[3], f[0]}); return; }
    }
    std::vector<size_t> left(f.size()); std::iota(left.begin(), left.end(), 0);
    std::vector<double> good(f.size(), -1);   // A corner that can go away stays possible until one of its neighbours goes away. Thus a face with many corners is quick.
    while (left.size() > 3) {
        const size_t k = left.size(); double best = -1; size_t cut = k;
        for (size_t i = 0; i < k; ++i) {
            if (const double g = good[left[i]]; g >= 0) { if (g > best) { best = g; cut = i; } continue; }
            const size_t a = left[(i + k - 1) % k], b = left[i], c = left[(i + 1) % k]; const double s = area(a, b, c); if (s <= eps) continue;
            bool in = false; for (size_t p : left) if (p != a && p != b && p != c && area(a, b, p) >= -eps && area(b, c, p) >= -eps && area(c, a, p) >= -eps) { in = true; break; }
            if (in) continue;
            auto len = [&](size_t x, size_t y) { return (q[x][0] - q[y][0]) * (q[x][0] - q[y][0]) + (q[x][1] - q[y][1]) * (q[x][1] - q[y][1]); };
            good[b] = s / (len(a, b) + len(b, c) + len(c, a)); if (good[b] > best) { best = good[b]; cut = i; }
        }
        if (cut == k) {   // Only corners on a straight line are left, or the face crosses itself. A corner on a line that would give no area waits for a better one.
            cut = 0; double most = -std::numeric_limits<double>::max(); for (size_t i = 0; i < k; ++i) if (double s = area(left[(i + k - 1) % k], left[i], left[(i + 1) % k]); s > most) { most = s; cut = i; }
        }
        out.push_back({f[left[(cut + k - 1) % k]], f[left[cut]], f[left[(cut + 1) % k]]}); good[left[(cut + k - 1) % k]] = good[left[(cut + 1) % k]] = -1; left.erase(left.begin() + (std::ptrdiff_t)cut);
    }
    out.push_back({f[left[0]], f[left[1]], f[left[2]]});
}
std::vector<std::array<int, 3>> triangulate(const Mesh& m, std::vector<int>* face) {
    std::vector<std::array<int, 3>> out; out.reserve(m.faces.size() * 2); if (face) face->clear();
    for (size_t i = 0; i < m.faces.size(); ++i) { ears(m, m.faces[i], out); if (face) face->resize(out.size(), (int)i); }
    return out;
}

// --- Smooth surface: the rules of Catmull and Clark, with sharp edges ---
Mesh smoothed(const Mesh& in, int levels) {
    Mesh m = in; if (levels <= 0) return m;
    levels = std::min(levels, kMostLevels);
    while (levels-- > 0) {
        Mesh o; std::map<Edge, std::pair<int, std::vector<int>>> edges; const size_t np = m.points.size();
        for (size_t f = 0; f < m.faces.size(); ++f) for (size_t i = 0; i < m.faces[f].size(); ++i) edges[edgeOf(m.faces[f][i], m.faces[f][(i + 1) % m.faces[f].size()])].second.push_back((int)f);
        o.points = m.points; std::vector<V> fc; for (size_t f = 0; f < m.faces.size(); ++f) { fc.push_back(m.center(f)); o.points.push_back(fc.back()); }
        std::vector<V> sumF(np), sumE(np), sumS(np); std::vector<int> nF(np), nE(np), nS(np);
        for (size_t f = 0; f < m.faces.size(); ++f) for (int i : m.faces[f]) { sumF[(size_t)i] += fc[f]; ++nF[(size_t)i]; }
        for (auto& [e, k] : edges) {
            const V mid = (m.points[(size_t)e.first] + m.points[(size_t)e.second]) * 0.5; const bool sharp = k.second.size() != 2 || m.sharp.count(e);
            k.first = (int)o.points.size(); o.points.push_back(sharp ? mid : mid * 0.5 + (fc[(size_t)k.second[0]] + fc[(size_t)k.second[1]]) * 0.25);
            if (sharp && m.sharp.count(e)) { o.sharp.insert(edgeOf(e.first, k.first)); o.sharp.insert(edgeOf(e.second, k.first)); }
            for (int i : {e.first, e.second}) { sumE[(size_t)i] += mid; ++nE[(size_t)i]; if (sharp) { sumS[(size_t)i] += mid; ++nS[(size_t)i]; } }
        }
        for (size_t i = 0; i < np; ++i) {
            if (!nF[i] || nS[i] > 2) continue;                                                 // A corner stays.
            if (nS[i] == 2) o.points[i] = m.points[i] * 0.5 + sumS[i] * 0.25;                  // On a sharp line
            else { const double n = nF[i]; o.points[i] = (sumF[i] * (1 / n) + sumE[i] * (2.0 / nE[i]) + m.points[i] * (n - 3)) * (1 / n); }
        }
        for (size_t f = 0; f < m.faces.size(); ++f) { auto& c = m.faces[f]; const size_t n = c.size(); for (size_t i = 0; i < n; ++i) o.faces.push_back({c[i], edges[edgeOf(c[i], c[(i + 1) % n])].first, (int)(np + f), edges[edgeOf(c[(i + n - 1) % n], c[i])].first}); }
        m = std::move(o);
    }
    return m;
}

// --- Faces that go through each other ---
static bool through(const V& a, const V& b, const V& p, const V& q, const V& r) {   // The line from a to b goes through the triangle, and not only through its border.
    const V n = cross(q - p, r - p); const double l = length(n), da = dot(a - p, n), db = dot(b - p, n), size = std::max({length(q - p), length(r - p), length(b - a)}), eps = 1e-7 * l * size;
    if (l < 1e-14 || (da > -eps && db > -eps) || (da < eps && db < eps)) return false;
    const V x = a + (b - a) * (da / (da - db)); const double e = 1e-7 * l * l;
    return dot(cross(q - p, x - p), n) > e && dot(cross(r - q, x - q), n) > e && dot(cross(p - r, x - r), n) > e;
}
bool crossing(const Mesh& m, size_t limit) {
    if (m.triangles() > limit) return false;
    auto t = triangulate(m); struct Box { double lo[3], hi[3]; int t; }; std::vector<Box> b;
    V lo{1e30, 1e30, 1e30}, hi{-1e30, -1e30, -1e30};
    for (size_t i = 0; i < t.size(); ++i) {
        Box x; x.t = (int)i; for (int a = 0; a < 3; ++a) { x.lo[a] = 1e30; x.hi[a] = -1e30; for (int k : t[i]) { x.lo[a] = std::min(x.lo[a], m.points[(size_t)k][a]); x.hi[a] = std::max(x.hi[a], m.points[(size_t)k][a]); } lo[a] = std::min(lo[a], x.lo[a]); hi[a] = std::max(hi[a], x.hi[a]); }
        b.push_back(x);
    }
    int axis = 0; for (int a = 1; a < 3; ++a) if (hi[a] - lo[a] > hi[axis] - lo[axis]) axis = a;
    std::sort(b.begin(), b.end(), [&](auto& p, auto& q) { return p.lo[axis] < q.lo[axis]; });
    for (size_t i = 0; i < b.size(); ++i) for (size_t j = i + 1; j < b.size() && b[j].lo[axis] <= b[i].hi[axis]; ++j) {
        const int u = (axis + 1) % 3, v = (axis + 2) % 3;
        if (b[i].lo[u] > b[j].hi[u] || b[j].lo[u] > b[i].hi[u] || b[i].lo[v] > b[j].hi[v] || b[j].lo[v] > b[i].hi[v]) continue;
        auto &p = t[(size_t)b[i].t], &q = t[(size_t)b[j].t]; auto P = [&](int k) -> const V& { return m.points[(size_t)k]; };
        auto has = [](const std::array<int, 3>& x, int k) { return x[0] == k || x[1] == k || x[2] == k; };
        for (int k = 0; k < 3; ++k) {
            if (!has(q, p[(size_t)k]) && !has(q, p[(size_t)(k + 1) % 3]) && through(P(p[(size_t)k]), P(p[(size_t)(k + 1) % 3]), P(q[0]), P(q[1]), P(q[2]))) return true;
            if (!has(p, q[(size_t)k]) && !has(p, q[(size_t)(k + 1) % 3]) && through(P(q[(size_t)k]), P(q[(size_t)(k + 1) % 3]), P(p[0]), P(p[1]), P(p[2]))) return true;
        }
    }
    return false;
}

// --- Fewer faces: edges with the smallest error go away first (quadric error, Garland and Heckbert 1997) ---
void reduce(Mesh& m, size_t want) {
    want = std::max<size_t>(want, 4);
    { auto t = triangulate(m); m.faces.clear(); for (auto& x : t) m.faces.push_back({x[0], x[1], x[2]}); }
    if (m.faces.size() <= want) return;
    struct Q { double a[10] = {}; void add(const V& n, double d, double w) { const double k[4] = {n.x, n.y, n.z, d}; int i = 0; for (int r = 0; r < 4; ++r) for (int c = r; c < 4; ++c) a[i++] += w * k[r] * k[c]; } void add(const Q& q) { for (int i = 0; i < 10; ++i) a[i] += q.a[i]; }
        double at(const V& p) const { return a[0] * p.x * p.x + 2 * a[1] * p.x * p.y + 2 * a[2] * p.x * p.z + 2 * a[3] * p.x + a[4] * p.y * p.y + 2 * a[5] * p.y * p.z + 2 * a[6] * p.y + a[7] * p.z * p.z + 2 * a[8] * p.z + a[9]; } };
    const size_t np = m.points.size(); std::vector<Q> q(np); std::vector<std::vector<int>> of(np); std::vector<char> dead(m.faces.size()), gone(np), border(np);
    std::vector<int> stamp(np); std::map<Edge, int> count; V o; for (auto& p : m.points) o += p; o = o * (1.0 / (double)np); for (auto& p : m.points) p = p - o;   // Numbers near 0 are more accurate.
    double size = 0; for (auto& p : m.points) size = std::max(size, length(p));
    for (size_t f = 0; f < m.faces.size(); ++f) { const V k = newell(m, m.faces[f]), n = unit(k); const double w = length(k) / 2; for (int i : m.faces[f]) { q[(size_t)i].add(n, -dot(n, m.points[(size_t)i]), w); of[(size_t)i].push_back((int)f); } for (size_t i = 0; i < 3; ++i) ++count[edgeOf(m.faces[f][i], m.faces[f][(i + 1) % 3])]; }
    for (auto& [e, n] : count) if (n != 2) border[(size_t)e.first] = border[(size_t)e.second] = 1;   // An open edge stays as it is.
    struct Item { double cost; int a, b, sa, sb; V p; bool operator<(const Item& x) const { return cost > x.cost; } }; std::priority_queue<Item> heap;
    auto push = [&](int a, int b) {
        if (border[(size_t)a] || border[(size_t)b]) return;
        Q s = q[(size_t)a]; s.add(q[(size_t)b]); const V A = m.points[(size_t)a], B = m.points[(size_t)b]; V best = (A + B) * 0.5; double cost = s.at(best);
        const double det = s.a[0] * (s.a[4] * s.a[7] - s.a[5] * s.a[5]) - s.a[1] * (s.a[1] * s.a[7] - s.a[5] * s.a[2]) + s.a[2] * (s.a[1] * s.a[5] - s.a[4] * s.a[2]), tr = s.a[0] + s.a[4] + s.a[7];
        auto tryIt = [&](const V& p) { if (double c = s.at(p); c < cost) { cost = c; best = p; } }; tryIt(A); tryIt(B);
        if (std::fabs(det) > 1e-6 * tr * tr * tr) {
            const V r{-s.a[3], -s.a[6], -s.a[8]}, c0{s.a[0], s.a[1], s.a[2]}, c1{s.a[1], s.a[4], s.a[5]}, c2{s.a[2], s.a[5], s.a[7]};
            const V p{dot(r, cross(c1, c2)) / det, dot(c0, cross(r, c2)) / det, dot(c0, cross(c1, r)) / det}; if (length(p - best) < 2 * length(A - B)) tryIt(p);
        }
        heap.push({std::max(cost, 0.0) + 1e-9 * dot(A - B, A - B) * dot(A - B, A - B) / std::max(size * size, 1e-30), a, b, stamp[(size_t)a], stamp[(size_t)b], best});
    };
    for (auto& [e, n] : count) push(e.first, e.second);
    size_t left = m.faces.size();
    while (left > want && !heap.empty()) {
        const Item i = heap.top(); heap.pop(); const size_t a = (size_t)i.a, b = (size_t)i.b;
        if (gone[a] || gone[b] || stamp[a] != i.sa || stamp[b] != i.sb) continue;
        auto live = [&](size_t p) { auto& v = of[p]; v.erase(std::remove_if(v.begin(), v.end(), [&](int f) { return dead[(size_t)f]; }), v.end()); }; live(a); live(b);
        std::set<int> na, nb, common; for (int f : of[a]) for (int k : m.faces[(size_t)f]) na.insert(k); for (int f : of[b]) for (int k : m.faces[(size_t)f]) nb.insert(k);
        for (int k : na) if (nb.count(k) && k != i.a && k != i.b) common.insert(k);
        if (common.size() != 2) continue;                     // The surface would touch itself.
        if (std::all_of(common.begin(), common.end(), [&](int k) { live((size_t)k); return of[(size_t)k].size() > 3; }) == false) continue;
        bool bad = false; for (size_t p : {a, b}) for (int f : of[p]) {
            auto& c = m.faces[(size_t)f]; if (std::count(c.begin(), c.end(), i.a) && std::count(c.begin(), c.end(), i.b)) continue;
            V x[3]; for (size_t k = 0; k < 3; ++k) x[k] = c[k] == i.a || c[k] == i.b ? i.p : m.points[(size_t)c[k]];
            const V n = cross(x[1] - x[0], x[2] - x[0]), was = newell(m, c); const double longest = std::max({length(x[1] - x[0]), length(x[2] - x[1]), length(x[0] - x[2])});
            if (dot(unit(n), unit(was)) < 0.2 || length(n) < 1e-3 * longest * longest) bad = true;
        }
        if (bad) continue;
        m.points[a] = i.p; q[a].add(q[b]); gone[b] = 1; ++stamp[a];
        for (int f : of[b]) { auto& c = m.faces[(size_t)f]; if (std::count(c.begin(), c.end(), i.a)) { dead[(size_t)f] = 1; --left; } else { std::replace(c.begin(), c.end(), i.b, i.a); of[a].push_back(f); } }
        live(a); std::set<int> near; for (int f : of[a]) for (int k : m.faces[(size_t)f]) if (k != i.a) near.insert(k);
        for (int k : near) push(std::min(i.a, k), std::max(i.a, k));
    }
    std::vector<Face> f; for (size_t i = 0; i < m.faces.size(); ++i) if (!dead[i]) f.push_back(m.faces[i]);
    m.faces = std::move(f); m.sharp.clear(); for (auto& p : m.points) p += o; clean(m);
}

// --- Pointer ---
Hit pick(const Mesh& m, Kind kind, V o, V d, double angle) {
    Hit h; h.kind = kind; d = unit(d); double front = std::numeric_limits<double>::max(); Hit face; face.kind = Kind::Face;
    std::vector<int> of; auto t = triangulate(m, &of);
    for (size_t i = 0; i < t.size(); ++i) {
        const V &a = m.points[(size_t)t[i][0]], u = m.points[(size_t)t[i][1]] - a, v = m.points[(size_t)t[i][2]] - a, p = cross(d, v); const double det = dot(u, p); if (std::fabs(det) < 1e-14) continue;
        const V s = o - a; const double x = dot(s, p) / det; if (x < 0 || x > 1) continue;
        const V q = cross(s, u); const double y = dot(d, q) / det; if (y < 0 || x + y > 1) continue;
        const double k = dot(v, q) / det; if (k > 0 && k < front) { front = k; face.item = of[i]; face.at = o + d * k; face.distance = k; }
    }
    if (kind == Kind::Face) return face;
    // An element on the visible side is not behind the first face by more than its distance from the ray.
    struct Near { int i; Edge e; V p; double off, k; }; std::vector<Near> all; double first = std::numeric_limits<double>::max();
    auto test = [&](int i, Edge e, const V& p) { const V w = p - o; const double k = dot(w, d); if (k <= 0) return; const double off = length(w - d * k) / k; if (off < angle && k <= front + std::max(3 * off * k, 1e-3 * k)) { all.push_back({i, e, p, off, k}); first = std::min(first, k); } };
    if (kind == Kind::Point) for (size_t i = 0; i < m.points.size(); ++i) test((int)i, h.edge, m.points[i]);
    else for (auto& f : m.faces) for (size_t i = 0; i < f.size(); ++i) {
        const Edge e = edgeOf(f[i], f[(i + 1) % f.size()]);   // A closed mesh has each edge two times. This is quicker than a list of the edges.
        const V a = m.points[(size_t)e.first], u = m.points[(size_t)e.second] - a, w = a - o; const double b = dot(d, u), c = dot(u, u), det = c - b * b; if (c < 1e-24) continue;
        test(-1, e, a + u * (det > 1e-12 * c ? std::clamp((b * dot(d, w) - dot(u, w)) / det, 0.0, 1.0) : 0));
    }
    double best = std::numeric_limits<double>::max();   // Of two elements with a similar distance from the ray, the user means the one in front.
    for (auto& n : all) if (const double q = n.off + 0.5 * angle * (n.k / first - 1); q < best) { best = q; h.item = n.i; h.edge = n.e; h.at = n.p; h.distance = length(n.p - o); }
    return h;
}
}
