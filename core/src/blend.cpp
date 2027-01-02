// SPDX-License-Identifier: LGPL-2.1-or-later
#include "blend.h"
#include "spline.h"
#include <algorithm>
#include <cmath>
#include <set>
namespace vrcad {
bool blendEnd(const Geometry& g, int pos, BlendEnd& e) {
    V2 d{0, 0}, k{0, 0}; bool end = false;   // The first and the second derivative, in the direction of the curve
    if (g.type == Geo::Line) { if (pos != Start && pos != End) return false; end = pos == End; e.p = g.at(pos); const V2 a = g.at(Start), b = g.at(End); d = {b.x - a.x, b.y - a.y}; }
    else if (g.type == Geo::Arc) { if (pos != Start && pos != End) return false; end = pos == End; e.p = g.at(pos); k = {g.v[0] - e.p.x, g.v[1] - e.p.y}; d = {k.y, -k.x}; }
    else if (g.part()) {
        if (pos != Knot && pos != Knot + 1) return false;
        end = pos == Knot + 1; e.p = g.pts[end]; const V2 c = g.at(Center), a{g.v[2] - c.x, g.v[3] - c.y}, h = g.at(End), b{h.x - c.x, h.y - c.y}; k = {c.x - e.p.x, c.y - e.p.y};
        const double x = -(k.x * a.x + k.y * a.y) / std::max(1e-18, a.x * a.x + a.y * a.y), y = -(k.x * b.x + k.y * b.y) / std::max(1e-18, b.x * b.x + b.y * b.y); d = {x * b.x - y * a.x, x * b.y - y * a.y};
    } else if (g.type == Geo::Spline) {
        const int n = (int)g.pts.size(); if (pos == Knot) pos = Start; if (pos == Knot + n - 1) pos = End; if ((pos != Start && pos != End) || g.ring) return false;
        end = pos == End; const SplineCurve c(g); if (!c.ok()) return false; const size_t i = end ? (size_t)n - 2 : 0; const double h = c.t[i + 1] - c.t[i]; const V2 s{c.p[i + 1].x - c.p[i].x, c.p[i + 1].y - c.p[i].y}, m = c.m[i], q = c.m[i + 1];
        e.p = end ? c.p.back() : c.p[0]; d = end ? q : m;
        k = end ? V2{-6 * s.x / (h * h) + (2 * m.x + 4 * q.x) / h, -6 * s.y / (h * h) + (2 * m.y + 4 * q.y) / h} : V2{6 * s.x / (h * h) - (4 * m.x + 2 * q.x) / h, 6 * s.y / (h * h) - (4 * m.y + 2 * q.y) / h};
    } else return false;
    const double l = std::hypot(d.x, d.y), f = end ? 1 : -1; if (!(l > 1e-12)) return false;
    e.t = {f * d.x / l, f * d.y / l}; e.turn = f * (d.x * k.y - d.y * k.x) / (l * l * l); return true;
}
std::vector<V2> blendPoints(const BlendEnd& a, const BlendEnd& b, double sa, double sb, bool smooth) {
    const double size = std::hypot(b.p.x - a.p.x, b.p.y - a.p.y); V2 P[6];   // One Bezier curve. The position, the direction and the curvature of each end give three of its points.
    auto side = [&](const BlendEnd& e, double s, V2& p0, V2& p1, V2& p2) {
        const double d = s * size, k = smooth ? e.turn * d * d / 20 : 0; p0 = e.p; p1 = {p0.x + d / 5 * e.t.x, p0.y + d / 5 * e.t.y}; p2 = {2 * p1.x - p0.x - k * e.t.y, 2 * p1.y - p0.y + k * e.t.x};
    };
    side(a, sa, P[0], P[1], P[2]); side(b, sb, P[5], P[4], P[3]);
    constexpr int n = 16; std::vector<V2> out;
    for (int i = 0; i <= n; ++i) {
        const double u = (1 - std::cos(3.14159265358979323846 * i / n)) / 2, w = 1 - u, f[6] = {w * w * w * w * w, 5 * u * w * w * w * w, 10 * u * u * w * w * w, 10 * u * u * u * w * w, 5 * u * u * u * u * w, u * u * u * u * u};   // More points near the ends, because the curvature must be exact there
        V2 q{0, 0}; for (int j = 0; j < 6; ++j) { q.x += f[j] * P[j].x; q.y += f[j] * P[j].y; } out.push_back(q);
    }
    return out;
}
int addBlend(Sketch& s, Ref a, Ref b, bool smooth, const std::string& sa, const std::string& sb, double va, double vb) {
    BlendEnd p, q; const Geometry *g = s.geo(a.geo), *h = s.geo(b.geo); if (!g || !h || !blendEnd(*g, a.pos, p) || !blendEnd(*h, b.pos, q) || std::hypot(p.p.x - q.p.x, p.p.y - q.p.y) < 1e-3) return 0;
    const int id = s.addSpline(blendPoints(p, q, va, vb, smooth)); if (!id || s.geo(id)->pts.size() != 17) return 0;
    s.geo(id)->tan[0] = p.t; s.geo(id)->tan[1] = {-q.t.x, -q.t.y};
    s.addConstraint(Con::Coincident, {id, Start}, a); s.addConstraint(Con::Coincident, {id, End}, b); s.addConstraint(Con::Blend, a, b, {id, Edge}); s.cons.back().value = smooth ? 2 : 1;
    s.addConstraint(Con::Strength, {id, Start}, {}, {}, sa); s.addConstraint(Con::Strength, {id, End}, {}, {}, sb); return id;
}
void Sketch::releaseCurve(int id) {
    for (auto& k : cons) if (k.type == Con::Along && k.b.geo == id) { k.type = Con::PointOnObject; k.value = 0; }
    std::erase_if(cons, [&](auto& k) { return k.type == Con::Blend && k.c.geo == id; }); dropStrengths();
}
void Sketch::dropStrengths() { std::erase_if(cons, [&](auto& k) { return k.type == Con::Strength && std::none_of(cons.begin(), cons.end(), [&](auto& b) { return b.type == Con::Blend && b.c.geo == k.a.geo; }); }); }
std::vector<std::pair<int, V2>> Sketch::blendEnds() const {
    std::vector<std::pair<int, V2>> v; for (auto& k : cons) if (k.type == Con::Blend) for (Ref r : {k.a, k.b}) { const Geometry* g = geo(r.geo); v.push_back({k.id, g ? g->at(r.pos) : V2{0, 0}}); } return v;
}
// After a trim or a split: an end can be on a different curve now. A connection without its end becomes a usual spline.
void Sketch::findBlendEnds(const std::vector<std::pair<int, V2>>& was) {
    std::set<int> lost;
    for (size_t i = 0; i < was.size(); ++i) for (auto& k : cons) if (k.id == was[i].first && k.type == Con::Blend) {
        Ref& r = i && was[i - 1].first == was[i].first ? k.b : k.a; const V2 p = was[i].second; auto near = [&](Ref q) { BlendEnd e; const Geometry* g = geo(q.geo); return g && q.geo != k.c.geo && blendEnd(*g, q.pos, e) && std::hypot(e.p.x - p.x, e.p.y - p.y) < 1e-6; };
        if (near(r)) continue;
        bool found = false; for (auto& g : geos) for (int pos : {g.first(), g.last()}) if (!found && near({g.id, pos})) { r = {g.id, pos}; found = true; }
        if (!found) lost.insert(k.id);
    }
    std::erase_if(cons, [&](auto& k) { return lost.count(k.id) > 0; }); dropStrengths();
}
}
