// SPDX-License-Identifier: LGPL-2.1-or-later
// Finds the faces and edges of an old solid on the new solid. It compares the two solids as a whole: which faces touch each other, and where they are.
// docs/DESIGN.md, "References to faces and edges", explains the method.
#include "track.h"
#include <algorithm>
#include <set>
#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRep_Tool.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Vertex.hxx>
#include <cmath>
namespace vrcad {
namespace {
constexpr int kLine = 1, kPlane = 11, kCylinder = 12, kSphere = 13;   // EdgeSig::kind
constexpr size_t kMostPairs = 300000;   // Above this, the comparison is too slow.
double dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 sub(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
double len(Vec3 a) { return std::sqrt(dot(a, a)); }
double ratio(double a, double b) { a = std::fabs(a); b = std::fabs(b); return std::max(a, b) < 1e-9 ? 1 : std::min(a, b) / std::max(a, b); }
struct Link { int face = 0, kind = 0; bool operator==(const Link&) const = default; };   // A face beside this one, and the type of the edge between them
// True if the material is outside a round face, for example at a hole. The normal of a flat face already tells its side.
bool hollow(const TopoDS_Face& f) {
    BRepAdaptor_Surface a(f); const bool back = f.Orientation() == TopAbs_REVERSED;
    switch (a.GetType()) {
        case GeomAbs_Plane: return false;
        case GeomAbs_Cylinder: return back == a.Cylinder().Position().Direct();
        case GeomAbs_Cone: return back == a.Cone().Position().Direct();
        case GeomAbs_Sphere: return back == a.Sphere().Position().Direct();
        case GeomAbs_Torus: return back == a.Torus().Position().Direct();
        default: return back;
    }
}
// The faces and edges of a solid, with the numbers of the core (from 1)
struct Net {
    TopoDS_Shape shape; TopTools_IndexedMapOfShape F, E; double size = 1;
    std::vector<EdgeSig> face; std::vector<char> back; std::vector<std::array<int, 3>> edge;   // edge: its two faces and its type
    std::vector<std::vector<Link>> links; mutable std::map<int, EdgeSig> known; mutable TopTools_IndexedDataMapOfShapeListOfShape at;
    explicit Net(const TopoDS_Shape& s) : shape(s) {
        TopExp::MapShapes(s, TopAbs_FACE, F); TopExp::MapShapes(s, TopAbs_EDGE, E); const size_t n = (size_t)F.Extent(); face.resize(n + 1); back.resize(n + 1); links.resize(n + 1); edge.resize((size_t)E.Extent() + 1, {0, 0, 0});
        for (int i = 1; i <= F.Extent(); ++i) {
            back[(size_t)i] = hollow(TopoDS::Face(F(i)));
            for (TopExp_Explorer x(F(i), TopAbs_EDGE); x.More(); x.Next()) { auto& q = edge[(size_t)E.FindIndex(x.Current())]; if (!q[0]) q[0] = i; else if (!q[1]) q[1] = i; }
        }
        for (int i = 1; i <= E.Extent(); ++i) { auto& q = edge[(size_t)i]; const TopoDS_Edge e = TopoDS::Edge(E(i)); q[2] = BRep_Tool::Degenerated(e) ? -1 : 1 + (int)BRepAdaptor_Curve(e).GetType(); if (q[2] > 0 && q[1] && q[0] != q[1]) { links[(size_t)q[0]].push_back({q[1], q[2]}); links[(size_t)q[1]].push_back({q[0], q[2]}); } }
    }
    void read() {
        std::vector<int> all; for (int i = 1; i <= F.Extent(); ++i) all.push_back(i);
        measureFaces(shape); auto r = itemSigs(shape, all, true); Vec3 lo{1e300, 1e300, 1e300}, hi{-1e300, -1e300, -1e300};
        for (size_t i = 0; i < r.size(); ++i) { face[i + 1] = r[i]; const Vec3 m = r[i].mid; lo = {std::min(lo.x, m.x), std::min(lo.y, m.y), std::min(lo.z, m.z)}; hi = {std::max(hi.x, m.x), std::max(hi.y, m.y), std::max(hi.z, m.z)}; }
        size = std::max(1e-3, len(sub(hi, lo)));
    }
    const EdgeSig& edgeAt(int i) const { auto& k = known[i]; if (!k.index) k = itemSigs(shape, {i}, false)[0]; return k; }
    // The faces that touch only the ends of an edge
    std::vector<std::set<int>> ends(int i) const {
        if (!at.Extent()) TopExp::MapShapesAndAncestors(shape, TopAbs_VERTEX, TopAbs_FACE, at);
        TopoDS_Vertex a, b; TopExp::Vertices(TopoDS::Edge(E(i)), a, b); std::vector<std::set<int>> r; const auto& q = edge[(size_t)i];
        for (auto& v : {a, b}) if (!v.IsNull() && at.Contains(v)) { std::set<int> s; for (auto& f : at.FindFromKey(v)) if (const int k = F.FindIndex(f); k != q[0] && k != q[1]) s.insert(k); r.push_back(s); }
        return r;
    }
};
bool alike(const EdgeSig& a, const EdgeSig& b, double min) {
    if (a.kind != b.kind) return false;
    return a.kind == kPlane ? dot(a.dir, b.dir) > min : a.kind == kCylinder ? std::fabs(dot(a.dir, b.dir)) > min : true;
}
bool sameSurface(const EdgeSig& a, const EdgeSig& b) {
    if (!alike(a, b, 1 - 1e-8)) return false;
    const Vec3 d = sub(b.at, a.at); const double k = dot(d, a.dir);
    if (a.kind == kPlane) return std::fabs(k) < 1e-4;
    if (a.kind == kCylinder) return len({d.x - k * a.dir.x, d.y - k * a.dir.y, d.z - k * a.dir.z}) < 1e-4;   // The radius can change.
    return len(d) < 1e-4;
}
bool identical(const EdgeSig& a, const EdgeSig& b) { return sameSurface(a, b) && len(sub(a.mid, b.mid)) < 1e-4 && std::fabs(a.radius - b.radius) < 1e-4 && std::fabs(a.length - b.length) < 1e-3 * (1 + a.length); }
// 1 or 0: a flat face at this end of the solid. -1: between the ends
int endOf(const EdgeSig& a) {
    const double x = std::fabs(a.dir.x), y = std::fabs(a.dir.y), z = std::fabs(a.dir.z); if (a.kind != kPlane || std::max({x, y, z}) < 1 - 1e-6) return -1;
    const double r = x > 0.5 ? a.rel.x : y > 0.5 ? a.rel.y : a.rel.z; return r < 1e-6 ? 0 : r > 1 - 1e-6 ? 1 : -1;
}
}
struct Track::Map { Net a, b; std::vector<int> to, from; Map(const TopoDS_Shape& x, const TopoDS_Shape& y) : a(x), b(y), to((size_t)a.F.Extent() + 1, 0), from((size_t)b.F.Extent() + 1, 0) { match(); }
    // True if the new face j can be the old face i beside the old face u. Not if j is a different old face beside u.
    bool possible(size_t i, int j, int u) const {
        if (a.back[i] != b.back[(size_t)j] || !alike(a.face[i], b.face[(size_t)j], 0.9)) return false;
        const int p = from[(size_t)j]; return !p || p == (int)i || std::none_of(a.links[(size_t)u].begin(), a.links[(size_t)u].end(), [&](auto& k) { return k.face == p; });
    }
    // The same number of faces and edges, and the same neighbors: only sizes changed, and each face keeps its number.
    bool sameNet() const {
        if (a.F.Extent() != b.F.Extent() || a.edge != b.edge) return false;
        for (size_t i = 1; i < a.face.size(); ++i) if (!alike(a.face[i], b.face[i], 0.5) || a.back[i] != b.back[i]) return false;
        return true;
    }
    void match() {
        a.read(); b.read(); const size_t n = a.face.size(), m = b.face.size(); size_t fixed = 0;
        for (size_t i = 1; i < n; ++i) for (size_t j = 1; j < m; ++j) if (!from[j] && a.back[i] == b.back[j] && identical(a.face[i], b.face[j])) { to[i] = (int)j; from[j] = (int)i; ++fixed; break; }
        if (fixed + 1 < n && sameNet()) { for (size_t i = 1; i < n; ++i) to[i] = from[i] = (int)i; return; }
        // The likeness of each possible pair: first from the position and the size, and then also from the neighbors.
        struct Pair { int i, j; double own, now, next; }; std::vector<Pair> l; std::vector<std::vector<std::pair<int, int>>> of(n);   // of: for each old face, the new face and the number of the pair
        const double s = std::max(a.size, b.size);
        for (size_t i = 1; i < n; ++i) for (size_t j = 1; j < m; ++j) {
            if (to[i] ? to[i] != (int)j : from[j] != 0) continue;
            const EdgeSig &p = a.face[i], &q = b.face[j]; double w = 1;
            if (!to[i]) {
                if (a.back[i] != b.back[j] || !alike(p, q, 0.9)) continue;
                const int end = endOf(p); const double same = sameSurface(p, q) ? 1 : end >= 0 && end == endOf(q) ? 0.8 : 0;
                w = 0.35 * same + 0.2 * std::exp(-len(sub(p.mid, q.mid)) / (0.1 * s)) + 0.2 * std::exp(-len(sub(p.rel, q.rel)) / 0.1) + 0.15 * (p.kind == kCylinder || p.kind == kSphere ? ratio(p.radius, q.radius) : ratio(p.length, q.length)) + 0.1 * ratio((double)a.links[i].size(), (double)b.links[j].size());
            }
            of[i].push_back({(int)j, (int)l.size()}); l.push_back({(int)i, (int)j, w, w, w}); if (l.size() > kMostPairs) { std::fill(to.begin(), to.end(), 0); return; }
        }
        auto likeness = [&](int i, int j) { auto& q = of[(size_t)i]; auto k = std::lower_bound(q.begin(), q.end(), std::pair{j, -1}); return k != q.end() && k->first == j ? l[(size_t)k->second].now : 0; };
        for (int turn = 0; turn < 5; ++turn) {
            for (auto& q : l) { if (to[(size_t)q.i]) continue; const auto &x = a.links[(size_t)q.i], &y = b.links[(size_t)q.j]; double sum = 0; for (auto& u : x) { double best = 0; for (auto& v : y) if (u.kind == v.kind) best = std::max(best, likeness(u.face, v.face)); sum += best; } const size_t c = std::max(x.size(), y.size()); q.next = c ? 0.5 * q.own + 0.5 * sum / (double)c : q.own; }
            for (auto& q : l) q.now = q.next;
        }
        // A pair is certain if each of its two faces has no other face that is almost as similar. Then the remaining faces get another chance.
        for (double least = 0.35, gap = 0.01; least > 0.1;) {
            bool more = false; std::vector<std::array<double, 2>> x(n, {0, 0}), y(m, {0, 0}); auto put = [](std::array<double, 2>& q, double v) { if (v > q[0]) q = {v, q[0]}; else q[1] = std::max(q[1], v); };
            for (auto& q : l) if (!to[(size_t)q.i] && !from[(size_t)q.j]) { put(x[(size_t)q.i], q.now); put(y[(size_t)q.j], q.now); }
            for (auto& q : l) if (!to[(size_t)q.i] && !from[(size_t)q.j] && q.now > least && q.now >= x[(size_t)q.i][0] && q.now >= y[(size_t)q.j][0] && q.now > x[(size_t)q.i][1] + gap && q.now > y[(size_t)q.j][1] + gap) { to[(size_t)q.i] = q.j; from[(size_t)q.j] = q.i; more = true; }
            if (!more) { least -= 0.15; gap = 0.05; }   // Many features changed: a face with few equal neighbors must be clearly better than all others.
        }
        // Two faces can have each other's partner, for example if a small block now has the old height of the plate. The neighbors show this.
        auto agree = [&](size_t i, int j) { int c = 0; for (auto& u : a.links[i]) if (const int t = to[(size_t)u.face]) c += std::any_of(b.links[(size_t)j].begin(), b.links[(size_t)j].end(), [&](auto& v) { return v.face == t && v.kind == u.kind; }); return c; };
        std::vector<size_t> odd; for (size_t i = 1; i < n; ++i) if (to[i] && !identical(a.face[i], b.face[(size_t)to[i]]) && agree(i, to[i]) < (int)a.links[i].size()) odd.push_back(i);
        for (const size_t i : odd) for (size_t k = 1; k < n; ++k) if (k != i && to[k]) {
            const int j = to[i], h = to[k]; if (a.back[i] != a.back[k] || identical(a.face[k], b.face[(size_t)h]) || !alike(a.face[i], b.face[(size_t)h], 0.9) || !alike(a.face[k], b.face[(size_t)j], 0.9)) continue;
            if (agree(i, h) > agree(i, j) && agree(k, j) >= agree(k, h)) { to[i] = h; to[k] = j; from[(size_t)h] = (int)i; from[(size_t)j] = (int)k; }
        }
        for (const size_t i : odd) {   // The same if the other face has no partner yet: all neighbors must agree there
            const int j = to[i], all = (int)a.links[i].size(); if (agree(i, j) + 2 > all) continue; int h = 0, c = 0;
            for (size_t q = 1; q < m; ++q) if (!from[q] && a.back[i] == b.back[q] && alike(a.face[i], b.face[q], 0.9) && agree(i, (int)q) == all) { h = (int)q; ++c; }
            if (c != 1) continue;
            to[i] = h; from[(size_t)h] = (int)i; from[(size_t)j] = 0; size_t k = 0; c = 0;
            for (size_t q = 1; q < n; ++q) if (!to[q] && !a.links[q].empty() && a.back[q] == b.back[(size_t)j] && alike(a.face[q], b.face[(size_t)j], 0.9) && agree(q, j) == (int)a.links[q].size()) { k = q; ++c; }
            if (c == 1) { to[k] = j; from[(size_t)j] = (int)k; }
        }
        // The end of the solid moved, and a step now has its old height. Then the end goes to the new end, and the old step goes to the step.
        auto last = [](const Net& s, size_t i) { const EdgeSig& p = s.face[i]; return p.kind == kPlane && std::none_of(s.face.begin() + 1, s.face.end(), [&](auto& q) { return q.kind == kPlane && dot(p.dir, q.dir) > 1 - 1e-8 && dot(sub(q.at, p.at), p.dir) > 1e-4; }); };
        for (size_t i = 1; i < n; ++i) if (to[i] && last(a, i) && !last(b, (size_t)to[i])) {
            const int j = to[i]; const EdgeSig &p = a.face[i], &now = b.face[(size_t)j]; int h = 0, k = 0, c = 0, d = 0;
            for (size_t q = 1; q < m; ++q) if (!from[q] && a.back[i] == b.back[q] && alike(p, b.face[q], 1 - 1e-8) && last(b, q)) { h = (int)q; ++c; }
            for (size_t q = 1; q < n; ++q) if (!to[q] && a.back[q] == b.back[(size_t)j] && alike(a.face[q], now, 1 - 1e-8) && !last(a, q) && ratio(a.face[q].length, now.length) > 0.5) { k = (int)q; ++d; }
            if (c != 1 || d != 1 || ratio(p.length, b.face[(size_t)h].length) < 2 * ratio(p.length, now.length) || !agree(i, h)) continue;
            to[i] = h; from[(size_t)h] = (int)i; to[(size_t)k] = j; from[(size_t)j] = k;
        }
        // A face that moved only along X, Y or Z, for example the top of a pad after a change of the height. It must be the only possible one.
        auto moved = [&](size_t i, size_t j) {
            const EdgeSig &p = a.face[i], &q = b.face[j]; if (a.back[i] != b.back[j] || !alike(p, q, 0.9) || ratio(p.length, q.length) < 0.3) return false;
            const Vec3 d = sub(p.mid, q.mid); const double far = 0.02 * std::sqrt(std::fabs(p.length)); return (std::fabs(d.x) < far) + (std::fabs(d.y) < far) + (std::fabs(d.z) < far) >= 2;
        };
        std::vector<int> one(n, 0), other(m, 0);   // The number of the possible face, or -1 for more than one
        for (size_t i = 1; i < n; ++i) if (!to[i]) for (size_t j = 1; j < m; ++j) if (!from[j] && moved(i, j)) { one[i] = one[i] ? -1 : (int)j; other[j] = other[j] ? -1 : (int)i; }
        for (size_t i = 1; i < n; ++i) if (one[i] > 0 && other[(size_t)one[i]] == (int)i) { to[i] = one[i]; from[(size_t)one[i]] = (int)i; }
        // Two old faces can become one, for example the tops of two pads that now touch. The neighbors then show the new face.
        for (bool more = true; more;) {
            more = false;
            for (size_t i = 1; i < n; ++i) if (!to[i]) {
                std::map<int, int> votes; for (auto& u : a.links[i]) if (const int f = to[(size_t)u.face]) { std::set<int> seen; for (auto& v : b.links[(size_t)f]) if (v.kind == u.kind && possible(i, v.face, u.face) && seen.insert(v.face).second) ++votes[v.face]; }
                int best = 0, most = 0, second = 0; for (auto& [j, c] : votes) if (c > most) { second = most; most = c; best = j; } else second = std::max(second, c);
                if (most && most == second) {   // Then all neighbors count, also those that already had a face on the same plane
                    int high = -1; bool two = false; for (auto& [j, c] : votes) if (c == most) { const int k = agree(i, j); if (k > high) { high = k; best = j; two = false; } else if (k == high) two = true; }
                    if (!two) second = 0;
                }
                if (most > second && 2 * most >= (int)std::min(a.links[i].size(), b.links[(size_t)best].size())) { to[i] = best; more = true; }
            }
        }
    }
    int edgeOf(int i) const {
        const auto& q = a.edge[(size_t)i]; if (q[2] < 0 || !q[0]) return 0; const int f = to[(size_t)q[0]], g = q[1] ? to[(size_t)q[1]] : 0; if (!f && !g) return 0;
        if (!q[1]) return nearest(i, [&](auto& k) { return k[0] == f && !k[1]; });
        if (f && g) if (const int j = nearest(i, [&](auto& k) { return (k[0] == f && k[1] == g) || (k[0] == g && k[1] == f); })) return j;
        // The other face is a part of an old face, or it is a part of a larger face now.
        // If the two faces are still there, the other part must be on the same surface. If not, a cut removed the edge.
        for (auto [sure, old, other] : {std::array{f, q[0], q[1]}, std::array{g, q[1], q[0]}}) if (sure) {
            const int now = to[(size_t)other]; auto fits = [&](int k) { return k && possible((size_t)other, k, old) && (!now || sameSurface(b.face[(size_t)k], b.face[(size_t)now])); };
            if (const int j = nearest(i, [&](auto& k) { return (k[0] == sure && fits(k[1])) || (k[1] == sure && fits(k[0])); })) return j;
        }
        return 0;
    }
    template <class Fits> int nearest(int i, Fits fits) const {
        const auto& q = a.edge[(size_t)i];
        const EdgeSig& e = a.edgeAt(i); int best = 0; double low = 1e300; const auto x = a.ends(i);
        for (int j = 1; j <= b.E.Extent(); ++j) {
            const auto& k = b.edge[(size_t)j]; if (k[2] != q[2] || !fits(k)) continue;
            const EdgeSig& h = b.edgeAt(j); if (h.kind == kLine && std::fabs(dot(h.dir, e.dir)) < 0.5) continue;
            // Two faces can have more than one common edge. The faces at the ends show the correct one, and then the position.
            double wrong = 0; const auto y = b.ends(j); if (x.size() == 2 && y.size() == 2) { auto miss = [&](const std::set<int>& u, const std::set<int>& v) { double c = 0; for (int t : u) c += !v.count(to[(size_t)t]); return c; }; wrong = std::min(miss(x[0], y[0]) + miss(x[1], y[1]), miss(x[0], y[1]) + miss(x[1], y[0])); }
            const double d = 10 * wrong + len(sub(h.rel, e.rel)) + len(sub(h.mid, e.mid)) / std::max(a.size, b.size); if (d < low) { low = d; best = j; }
        }
        return best;
    }
};
Track::Track(std::vector<Past> past) : past_(std::move(past)), outer_(now_) { now_ = this; }
Track::~Track() { now_ = outer_; }
thread_local Track* Track::now_ = nullptr;
// True if the two solids have the same faces with the same numbers, for example after a feature is hidden and shown again
// If the two solids are the same: the number of the item on the second one. The numbers can be different, for example after a shell. If not: 0
static int twin(const TopoDS_Shape& a, const TopoDS_Shape& b, int item, bool face) {
    TopTools_IndexedMapOfShape f, g, k, l; TopExp::MapShapes(a, TopAbs_FACE, f); TopExp::MapShapes(b, TopAbs_FACE, g); TopExp::MapShapes(a, TopAbs_EDGE, k); TopExp::MapShapes(b, TopAbs_EDGE, l); if (f.Extent() != g.Extent() || k.Extent() != l.Extent()) return 0;
    measureFaces(a); measureFaces(b); std::vector<int> all; for (int i = 1; i <= f.Extent(); ++i) all.push_back(i);
    const auto x = itemSigs(a, all, true), y = itemSigs(b, all, true); const size_t n = x.size(); std::vector<char> used(n, 0); bool order = true; int now = 0;
    for (size_t i = 0; i < n; ++i) {
        size_t q = i; if (used[i] || !identical(x[i], y[i])) for (q = 0; q < n && (used[q] || !identical(x[i], y[q])); ++q);
        if (q == n) return 0;
        used[q] = 1; order &= q == i; if ((int)i + 1 == item) now = (int)q + 1;
    }
    if (face || order) return face ? now : item;
    const EdgeSig e = itemSigs(a, {item}, false)[0];
    for (int i = 1; i <= l.Extent(); ++i) { if (BRep_Tool::Degenerated(TopoDS::Edge(l(i)))) continue; const EdgeSig q = itemSigs(b, {i}, false)[0]; if (q.kind == e.kind && len(sub(q.mid, e.mid)) < 1e-4 && len(sub(q.at, e.at)) < 1e-4 && std::fabs(q.length - e.length) < 1e-3 * (1 + e.length)) return i; }
    return 0;
}
// The item of an old solid on the new solid. If the new solid is the same as an older one, the item that the feature used there is the correct one:
// one face can become two faces again, and then a comparison with the newest old solid cannot know the correct one.
int Track::find(size_t at, int body, int item, const TopoDS_Shape& s, bool face) {
    int old = item;
    for (size_t k = at;;) {
        const auto& l = past_[k].links; const auto i = std::find_if(l.begin(), l.end(), [&](auto& x) { return x.body == body && x.face == face && x.item == old; }); if (i == l.end()) break;
        k += (size_t)i->back; old = i->from; if (k >= past_.size()) break; const auto b = past_[k].bodies.find(body); if (b == past_[k].bodies.end() || b->second.IsNull()) break;
        if (const int i = twin(b->second, s, old, face)) return i;
    }
    const TopoDS_Shape& a = past_[at].bodies.at(body); auto& m = maps_[{a.TShape().get(), s.TShape().get()}]; if (!m) m = std::make_shared<Map>(a, s);
    return face ? m->to[(size_t)item] : m->edgeOf(item);
}
int Track::find(const TopoDS_Shape& s, const EdgeSig& e, bool face, int found) {
    if (!now_ || e.index < 1) return 0;
    try {
        for (size_t at = 0; at < now_->past_.size(); ++at) for (auto& [id, old] : now_->past_[at].bodies) {
            if (old.IsNull()) continue; auto& count = now_->counts_[old.TShape().get()];
            if (!count[0]) { TopTools_IndexedMapOfShape f, g; TopExp::MapShapes(old, TopAbs_FACE, f); TopExp::MapShapes(old, TopAbs_EDGE, g); count = {f.Extent(), g.Extent()}; }
            if (e.count != count[face ? 0 : 1] || e.other != count[face ? 1 : 0] || e.index > e.count) continue;
            const EdgeSig k = itemSigs(old, {e.index}, face)[0]; if (k.kind != e.kind || len(sub(k.mid, e.mid)) > 1e-4 || std::fabs(k.length - e.length) > 1e-3 * (1 + e.length)) continue;
            if (found) { now_->links_.push_back({id, found, face, e.index, (int)at + 1}); return found; }
            if (old.IsSame(s)) return e.index;
            if (const int i = now_->find(at, id, e.index, s, face)) { now_->links_.push_back({id, i, face, e.index, (int)at + 1}); return i; }
        }
    } catch (const Standard_Failure&) {} catch (const KernelError&) {}
    return 0;
}
double Track::tube(const TopoDS_Shape& s, const EdgeSig& e) {
    if (!now_ || e.index < 1) return 0;
    try {
        for (auto& past : now_->past_) for (auto& [id, old] : past.bodies) {
            if (old.IsNull()) continue; TopTools_IndexedMapOfShape f; TopExp::MapShapes(old, TopAbs_FACE, f); if (e.count != f.Extent() || e.index > e.count) continue;
            const EdgeSig k = itemSigs(old, {e.index}, true)[0]; if (k.kind != e.kind || len(sub(k.mid, e.mid)) > 1e-4 || std::fabs(k.length - e.length) > 1e-3 * (1 + e.length)) continue;
            auto& m = now_->maps_[{old.TShape().get(), s.TShape().get()}]; if (!m) m = std::make_shared<Map>(old, s);
            auto same = [&](const EdgeSig& q) { const Vec3 d = sub(q.at, e.at); const double t = d.x * e.dir.x + d.y * e.dir.y + d.z * e.dir.z; return q.kind == e.kind && std::fabs(q.radius - e.radius) < 1e-4 && len(sub(d, {e.dir.x * t, e.dir.y * t, e.dir.z * t})) < 1e-4 && std::fabs(q.dir.x * e.dir.x + q.dir.y * e.dir.y + q.dir.z * e.dir.z) > 1 - 1e-8; };
            double r = 0;
            for (size_t i = 1; i < m->a.face.size(); ++i) if (m->to[i] && m->a.back[i] == m->a.back[(size_t)e.index] && same(m->a.face[i])) { const double q = m->b.face[(size_t)m->to[i]].radius; if (r && std::fabs(q - r) > 1e-4) return 0; r = q; }
            return r;
        }
    } catch (const Standard_Failure&) {} catch (const KernelError&) {}
    return 0;
}
}
