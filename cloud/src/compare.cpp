// SPDX-License-Identifier: LGPL-2.1-or-later
// The distance from each point of the scan to the surface of a solid. The solid is a list of triangles.
// The search uses a tree of boxes. Method for the nearest point of a triangle: C. Ericson, "Real-Time Collision Detection", 5.1.5.
#include "cloud.h"
#include <algorithm>
#include <cfloat>
#include <numeric>
namespace occucloud {
namespace {
D3 nearest(D3 p, D3 a, D3 b, D3 c) {
    const D3 ab = b - a, ac = c - a, ap = p - a;
    const double d1 = dot(ab, ap), d2 = dot(ac, ap);
    if (d1 <= 0 && d2 <= 0) return a;
    const D3 bp = p - b;
    const double d3 = dot(ab, bp), d4 = dot(ac, bp);
    if (d3 >= 0 && d4 <= d3) return b;
    const double vc = d1 * d4 - d3 * d2;
    if (vc <= 0 && d1 >= 0 && d3 <= 0) return a + ab * (d1 / (d1 - d3));
    const D3 cp = p - c;
    const double d5 = dot(ab, cp), d6 = dot(ac, cp);
    if (d6 >= 0 && d5 <= d6) return c;
    const double vb = d5 * d2 - d1 * d6;
    if (vb <= 0 && d2 >= 0 && d6 <= 0) return a + ac * (d2 / (d2 - d6));
    const double va = d3 * d6 - d5 * d4;
    if (va <= 0 && d4 >= d3 && d5 >= d6) return b + (c - b) * ((d4 - d3) / ((d4 - d3) + (d5 - d6)));
    const double k = 1 / (va + vb + vc);
    return a + ab * (vb * k) + ac * (vc * k);
}
struct Surface {
    struct Face { D3 a, b, c, n; };
    struct Node { V3 lo, hi; uint32_t first, count, right; };   // count 0: the left part is the next node.
    std::vector<Face> faces;
    std::vector<Node> nodes;
    Surface(const std::vector<V3>& t, Task& task) {
        for (size_t i = 0; i + 2 < t.size(); i += 3) {
            const D3 a = t[i], b = t[i + 1], c = t[i + 2], n = cross(b - a, c - a);
            if (length(n) > 0) faces.push_back({a, b, c, unit(n)});
        }
        if (faces.empty()) throw Error("There is no solid to compare with.");
        std::vector<uint32_t> id(faces.size());
        std::iota(id.begin(), id.end(), 0u);
        add(id, 0, id.size(), task);
        std::vector<Face> f(faces.size());
        for (size_t i = 0; i < id.size(); ++i) f[i] = faces[id[i]];
        faces.swap(f);
    }
    void add(std::vector<uint32_t>& id, size_t a, size_t b, Task& task) {
        const size_t me = nodes.size();
        if (me % 1024 == 0) task.at(0.f);
        nodes.push_back({{FLT_MAX, FLT_MAX, FLT_MAX}, {-FLT_MAX, -FLT_MAX, -FLT_MAX}, uint32_t(a), uint32_t(b - a), 0});
        V3 lo = nodes[me].lo, hi = nodes[me].hi;
        for (size_t i = a; i < b; ++i) for (const D3& q : {faces[id[i]].a, faces[id[i]].b, faces[id[i]].c}) {
            const V3 p = q.f();
            lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
            hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
        }
        nodes[me].lo = lo; nodes[me].hi = hi;
        if (b - a <= 4) return;
        const float x = hi.x - lo.x, y = hi.y - lo.y, z = hi.z - lo.z;
        const int d = x >= y && x >= z ? 0 : y >= z ? 1 : 2;
        const auto middle = [&](uint32_t i) { const Face& f = faces[i]; const D3 s = f.a + f.b + f.c; return d == 0 ? s.x : d == 1 ? s.y : s.z; };
        const size_t m = (a + b) / 2;
        std::nth_element(id.begin() + ptrdiff_t(a), id.begin() + ptrdiff_t(m), id.begin() + ptrdiff_t(b), [&](uint32_t i, uint32_t j) { return middle(i) < middle(j); });
        nodes[me].count = 0;
        add(id, a, m, task);
        nodes[me].right = uint32_t(nodes.size());
        add(id, m, b, task);
    }
    static double away(const Node& n, const V3& p) {
        double r = 0;
        for (int d = 0; d < 3; ++d) { const double q = std::max({double(n.lo[d]) - p[d], 0.0, double(p[d]) - n.hi[d]}); r += q * q; }
        return r;
    }
    // More than 0: outside. At an edge, two triangles have the same distance. The one that points more to the point gives the side.
    double distance(const V3& at) const {
        const D3 p = at;
        double best = DBL_MAX, side = 0;
        uint32_t stack[64]; int top = 0;
        stack[top++] = 0;
        while (top) {
            const uint32_t me = stack[--top];
            const Node& n = nodes[me];
            const double limit = best + best * 1e-6 + 1e-12;
            if (away(n, at) > limit) continue;
            if (!n.count) {
                const uint32_t l = me + 1, r = n.right;
                const bool first = away(nodes[l], at) < away(nodes[r], at);
                stack[top++] = first ? r : l;
                stack[top++] = first ? l : r;
                continue;
            }
            for (uint32_t i = n.first; i < n.first + n.count; ++i) {
                const Face& f = faces[i];
                const D3 v = p - nearest(p, f.a, f.b, f.c);
                const double q = dot(v, v), s = dot(v, f.n);
                const double near = std::min(best, q) * 1e-6 + 1e-12;
                if (q < best - near) { best = q; side = s; }
                else if (q <= best + near) { best = std::min(best, q); if (std::fabs(s) > std::fabs(side)) side = s; }
            }
        }
        return side < 0 ? -std::sqrt(best) : std::sqrt(best);
    }
};
}

Comparison Cloud::compare(const std::vector<V3>& triangles, Task& t, double range) {
    t.range(0.f, 0.05f);
    const Surface s(triangles, t);
    std::vector<float> d(pos.size());   // Also for deleted points. Undo can show them again.
    t.range(0.05f, 1.f);
    parallel(t, pos.size(), [&](size_t a, size_t b) { for (size_t i = a; i < b; ++i) d[i] = float(s.distance(pos[i])); }, 1024);
    Comparison r;
    std::vector<float> v;
    double sum = 0;
    for (size_t i = 0; i < pos.size(); ++i) {
        if ((state[i] & kDeleted) || hidden(pos[i])) continue;
        if (v.empty() || d[i] > r.outside) { r.outside = d[i]; r.outside_at = pos[i]; }
        if (v.empty() || d[i] < r.inside) { r.inside = d[i]; r.inside_at = pos[i]; }
        v.push_back(std::fabs(d[i]));
        sum += double(d[i]);
    }
    if (v.empty()) throw Error("There are no points to compare.");
    r.count = v.size();
    r.mean = sum / double(v.size());
    const auto part = [&](double k) { const auto m = v.begin() + ptrdiff_t(double(v.size() - 1) * k); std::nth_element(v.begin(), m, v.end()); return double(*m); };
    r.usual = part(0.5);
    // The range of the colors: 1, 2 or 5, times a power of 10. It contains 90 percent of the points.
    const double want = std::max(part(0.9), 1e-3), ten = std::pow(10, std::floor(std::log10(want)));
    r.range = 10 * ten;
    for (double k : {5.0, 2.0, 1.0}) if (want <= k * ten * 1.0001) r.range = k * ten;
    if (range > 0 && std::isfinite(range)) r.range = range;
    away_ = std::move(d);
    range_ = r.range;
    recolor();
    return r;
}
void Cloud::recolor() { for (uint8_t& b : dirty) b |= kStateChanged; }
void Cloud::compareRange(double range) {
    if (away_.empty()) throw Error("Compare the scan with the solid first.");
    if (!(range > 0) || !std::isfinite(range)) throw Error("The range must be more than 0.");
    range_ = range;
    recolor();
}
void Cloud::compareOff() {
    if (away_.empty()) return;
    away_.clear(); away_.shrink_to_fit();
    recolor();
}
// Blue: inside the solid. Green: on the surface. Red is the color of selected points, thus outside is yellow to magenta.
Color Cloud::shown(size_t i) const {
    if (away_.empty()) return rgb[i];
    static constexpr double C[5][3] = {{40, 60, 255}, {40, 200, 235}, {60, 200, 80}, {250, 215, 40}, {235, 60, 215}};
    const double k = std::clamp(double(away_[i]) / range_, -1.0, 1.0) * 2 + 2;
    const int a = std::min(3, int(k));
    const double f = k - a;
    const auto mix = [&](int c) { return uint8_t(C[a][c] + (C[a + 1][c] - C[a][c]) * f + 0.5); };
    return {mix(0), mix(1), mix(2)};
}
}
