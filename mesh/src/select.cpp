// SPDX-License-Identifier: LGPL-2.1-or-later
// Selection and movement
#include "mesh.h"
#include <algorithm>
#include <functional>
namespace occumesh {
std::set<int> pointsOf(const Mesh& m, const Selection& s) {
    std::set<int> r;
    if (s.kind == Kind::Point) return s.points;
    if (s.kind == Kind::Edge) for (auto& e : s.edges) { r.insert(e.first); r.insert(e.second); }
    else for (int f : s.faces) r.insert(m.faces[(size_t)f].begin(), m.faces[(size_t)f].end());
    return r;
}
Selection converted(const Mesh& m, const Selection& s, Kind kind) {
    if (s.kind == kind) return s;
    Selection r; r.kind = kind; const auto p = pointsOf(m, s);
    if (kind == Kind::Point) r.points = p;
    for (size_t f = 0; f < m.faces.size() && kind != Kind::Point; ++f) {
        auto& c = m.faces[f]; const size_t n = c.size();
        if (kind == Kind::Face) { bool all = true; for (size_t i = 0; i < n && all; ++i) all = s.kind == Kind::Edge ? s.edges.count(edgeOf(c[i], c[(i + 1) % n])) > 0 : p.count(c[i]) > 0; if (all) r.faces.insert((int)f); }
        else for (size_t i = 0; i < n; ++i) if (s.kind == Kind::Face ? s.faces.count((int)f) > 0 : p.count(c[i]) && p.count(c[(i + 1) % n])) r.edges.insert(edgeOf(c[i], c[(i + 1) % n]));
    }
    return r;
}
void selectAll(const Mesh& m, Selection& s) {
    s.clear();
    if (s.kind == Kind::Point) for (size_t i = 0; i < m.points.size(); ++i) s.points.insert((int)i);
    else for (size_t f = 0; f < m.faces.size(); ++f) { s.faces.insert((int)f); auto& c = m.faces[f]; if (s.kind == Kind::Edge) for (size_t i = 0; i < c.size(); ++i) s.edges.insert(edgeOf(c[i], c[(i + 1) % c.size()])); }
    if (s.kind == Kind::Edge) s.faces.clear();
}
void selectInvert(const Mesh& m, Selection& s) {
    Selection all; all.kind = s.kind; selectAll(m, all);
    for (int i : s.points) all.points.erase(i); for (int i : s.faces) all.faces.erase(i); for (auto& e : s.edges) all.edges.erase(e);
    s = all;
}
void selectGrow(const Mesh& m, Selection& s) {
    const auto p = pointsOf(m, s);
    if (s.kind == Kind::Point) { const Topology t(m); for (int i : p) for (int k : t.pointPoints[(size_t)i]) s.points.insert(k); }
    else for (size_t f = 0; f < m.faces.size(); ++f) {
        auto& c = m.faces[f]; bool near = false; for (int i : c) near |= p.count(i) > 0; if (near && s.kind == Kind::Face) s.faces.insert((int)f);
        if (s.kind == Kind::Edge) for (size_t i = 0; i < c.size(); ++i) if (int a = c[i], b = c[(i + 1) % c.size()]; p.count(a) || p.count(b)) s.edges.insert(edgeOf(a, b));
    }
}
void selectShrink(const Mesh& m, Selection& s) { selectInvert(m, s); selectGrow(m, s); selectInvert(m, s); }
void selectLinked(const Mesh& m, Selection& s) { for (size_t n = 0; n != s.size();) { n = s.size(); selectGrow(m, s); } }
void selectOpen(const Mesh& m, Selection& s) { const Topology t(m); s = {}; s.kind = Kind::Edge; for (auto& [e, f] : t.edges) if (f.size() == 1) s.edges.insert(e); }
static Edge opposite(const Face& f, Edge e) { for (size_t i = 0; i < 4; ++i) if (edgeOf(f[i], f[(i + 1) % 4]) == e) return edgeOf(f[(i + 2) % 4], f[(i + 3) % 4]); return e; }
void selectRing(const Mesh& m, Selection& s) {
    const Topology t(m); std::vector<Edge> todo(s.edges.begin(), s.edges.end());
    while (!todo.empty()) { const Edge e = todo.back(); todo.pop_back(); auto it = t.edges.find(e); if (it == t.edges.end()) continue; for (int f : it->second) if (m.faces[(size_t)f].size() == 4) if (Edge o = opposite(m.faces[(size_t)f], e); s.edges.insert(o).second) todo.push_back(o); }
}
void selectLoop(const Mesh& m, Selection& s) {
    const Topology t(m);
    if (s.kind == Kind::Face) {   // The strip goes through two faces that touch. With one face, it takes the longer strip.
        Selection e; e.kind = Kind::Edge; std::map<int, int> n;
        for (auto& [k, f] : t.edges) if (f.size() == 2 && s.faces.count(f[0]) && s.faces.count(f[1])) e.edges.insert(k);
        if (e.edges.empty()) {
            std::set<int> best; for (int f : s.faces) if (m.faces[(size_t)f].size() == 4) for (size_t i = 0; i < 2; ++i) { Selection q; q.kind = Kind::Edge; q.edges.insert(edgeOf(m.faces[(size_t)f][i], m.faces[(size_t)f][i + 1])); selectRing(m, q); std::set<int> r{f}; for (auto& k : q.edges) for (int g : t.edges.at(k)) if (m.faces[(size_t)g].size() == 4) r.insert(g); if (r.size() > best.size()) best = r; }
            s.faces.insert(best.begin(), best.end()); return;
        }
        selectRing(m, e); for (auto& k : e.edges) for (int g : t.edges.at(k)) if (m.faces[(size_t)g].size() == 4) s.faces.insert(g);
        return;
    }
    if (s.kind == Kind::Point) {
        Selection e; e.kind = Kind::Edge; for (auto& [k, f] : t.edges) if (s.points.count(k.first) && s.points.count(k.second)) e.edges.insert(k);
        if (e.edges.empty()) throw Error("Select two adjacent points"); selectLoop(m, e); const auto p = pointsOf(m, e); s.points.insert(p.begin(), p.end()); return;
    }
    std::vector<Edge> start(s.edges.begin(), s.edges.end());
    for (const Edge& e0 : start) for (int way = 0; way < 2; ++way) {
        Edge e = e0; int at = way ? e.second : e.first;
        for (size_t guard = 0; guard <= t.edges.size(); ++guard) {
            auto& around = t.pointPoints[(size_t)at]; auto& fe = t.edges.at(e); int next = -1;
            const bool open = fe.size() == 1;
            for (int k : around) {
                const Edge q = edgeOf(at, k); if (q == e) continue; auto& fq = t.edges.at(q);
                if (open) { if (fq.size() == 1) { next = next < 0 ? k : -2; if (next == -2) break; } continue; }   // The border of a hole
                if (around.size() != 4 || fq.size() != 2) continue;
                bool shared = false; for (int f : fq) shared |= std::count(fe.begin(), fe.end(), f) > 0; if (!shared) { next = k; break; }
            }
            if (next < 0) break;
            e = edgeOf(at, next); at = next; if (!s.edges.insert(e).second) break;
        }
    }
}
static std::vector<int> partners(const Mesh& m, int axis) {   // The point at the mirrored position, or -1
    double size = 1e-9; for (auto& p : m.points) size = std::max({size, std::fabs(p.x), std::fabs(p.y), std::fabs(p.z)});
    const double eps = size * 1e-5; const int u = (axis + 1) % 3; std::vector<std::pair<double, int>> by; for (size_t i = 0; i < m.points.size(); ++i) by.push_back({m.points[i][u], (int)i});
    std::sort(by.begin(), by.end()); std::vector<int> r(m.points.size(), -1);
    for (size_t i = 0; i < m.points.size(); ++i) {
        V p = m.points[i]; p[axis] = -p[axis]; double best = eps;
        for (auto it = std::lower_bound(by.begin(), by.end(), std::pair{p[u] - eps, -1}); it != by.end() && it->first <= p[u] + eps; ++it) if (double d = length(m.points[(size_t)it->second] - p); d < best || (d <= best && it->second == (int)i)) { best = d; r[i] = it->second; }
    }
    return r;
}
void selectMirror(const Mesh& m, Selection& s, int axis) {
    const auto p = partners(m, axis);
    if (s.kind == Kind::Point) { for (int i : std::set<int>(s.points)) if (p[(size_t)i] >= 0) s.points.insert(p[(size_t)i]); return; }
    if (s.kind == Kind::Edge) { const Topology t(m); for (auto& e : std::set<Edge>(s.edges)) if (int a = p[(size_t)e.first], b = p[(size_t)e.second]; a >= 0 && b >= 0 && t.edges.count(edgeOf(a, b))) s.edges.insert(edgeOf(a, b)); return; }
    std::map<Face, int> of; for (size_t f = 0; f < m.faces.size(); ++f) { Face k = m.faces[f]; std::sort(k.begin(), k.end()); of[k] = (int)f; }
    for (int f : std::set<int>(s.faces)) { Face k; for (int i : m.faces[(size_t)f]) k.push_back(p[(size_t)i]); std::sort(k.begin(), k.end()); if (auto it = of.find(k); it != of.end()) s.faces.insert(it->second); }
}
void selectSphere(const Mesh& m, Selection& s, V c, double r, bool add) {
    auto put = [&](auto& set, auto item) { if (add) set.insert(item); else set.erase(item); };
    auto near = [&](const V& p) { return length(p - c) <= r; };
    if (s.kind == Kind::Point) for (size_t i = 0; i < m.points.size(); ++i) { if (near(m.points[i])) put(s.points, (int)i); }
    else for (size_t f = 0; f < m.faces.size(); ++f) {
        if (s.kind == Kind::Face) { if (near(m.center(f))) put(s.faces, (int)f); continue; }
        auto& k = m.faces[f]; for (size_t i = 0; i < k.size(); ++i) { const int a = k[i], b = k[(i + 1) % k.size()]; if (near((m.points[(size_t)a] + m.points[(size_t)b]) * 0.5)) put(s.edges, edgeOf(a, b)); }
    }
}

// --- Movement ---
Mover::Mover(const Mesh& m, const Selection& s, double radius, int ax, V grab) : from(m.points), axis(ax) {
    std::map<int, double> w; const auto sel = pointsOf(m, s); for (int i : sel) w[i] = 1;
    if (radius > 0 && !sel.empty()) for (size_t i = 0; i < m.points.size(); ++i) if (!sel.count((int)i)) {
        double d = radius; for (int k : sel) d = std::min(d, length(m.points[(size_t)k] - m.points[i]));
        if (const double x = 1 - d / radius; x > 0) w[(int)i] = x * x * (3 - 2 * x);
    }
    if (axis >= 0) {
        const auto p = partners(m, axis); const double side = grab[axis] < 0 ? -1 : 1; std::map<int, double> all;
        for (auto [i, k] : w) { if (int q = p[(size_t)i]; q >= 0) { all[q] = std::max(all.count(q) ? all[q] : 0, k); } all[i] = std::max(all.count(i) ? all[i] : 0, k); }
        for (auto [i, k] : all) { points.push_back({i, k}); const bool self = p[(size_t)i] == i; middle.push_back(self); mirrored.push_back(!self && p[(size_t)i] >= 0 && m.points[(size_t)i][axis] * side < 0); }
    } else for (auto [i, k] : w) { points.push_back({i, k}); middle.push_back(0); mirrored.push_back(0); }
}
void Mover::apply(Mesh& m, const Affine& a) const {
    for (size_t n = 0; n < points.size(); ++n) {
        const auto [i, w] = points[n]; V p = from[(size_t)i]; if (mirrored[n]) p[axis] = -p[axis];
        V q = p + (a(p) - p) * w; if (mirrored[n]) q[axis] = -q[axis]; if (middle[n]) q[axis] = from[(size_t)i][axis];
        m.points[(size_t)i] = q;
    }
}
void Mover::slide(Mesh& m, const std::vector<V>& dir, double d) const {
    for (size_t n = 0; n < points.size(); ++n) { const auto [i, w] = points[n]; V q = from[(size_t)i] + dir[(size_t)i] * (w * d); if (middle[n]) q[axis] = from[(size_t)i][axis]; m.points[(size_t)i] = q; }
}
std::vector<V> pointNormals(const Mesh& m, const Selection& s) {
    std::vector<V> sum(m.points.size()), out(m.points.size()); std::vector<std::vector<V>> n(m.points.size());
    const Selection f = converted(m, s, Kind::Face); const bool some = !f.faces.empty();
    auto add = [&](size_t k) {
        const V q = m.normal(k); auto& c = m.faces[k];
        for (size_t i = 0; i < c.size(); ++i) {   // The weight is the angle, so the way of cutting a face in parts has no effect.
            const V p = m.points[(size_t)c[i]], a = unit(m.points[(size_t)c[(i + 1) % c.size()]] - p), b = unit(m.points[(size_t)c[(i + c.size() - 1) % c.size()]] - p);
            sum[(size_t)c[i]] += q * std::acos(std::clamp(dot(a, b), -1.0, 1.0)); n[(size_t)c[i]].push_back(q);
        }
    };
    if (some) for (int k : f.faces) add((size_t)k);
    const auto have = sum; const auto had = n; if (!some) for (size_t k = 0; k < m.faces.size(); ++k) add(k);
    else { for (size_t k = 0; k < m.faces.size(); ++k) if (!f.faces.count((int)k)) add(k); for (size_t i = 0; i < sum.size(); ++i) if (!had[i].empty()) { sum[i] = have[i]; n[i] = had[i]; } }
    for (size_t i = 0; i < sum.size(); ++i) { const V u = unit(sum[i]); double least = 1; for (auto& q : n[i]) least = std::min(least, dot(u, q)); out[i] = u * (1 / std::max(least, 0.25)); }
    return out;
}
}
