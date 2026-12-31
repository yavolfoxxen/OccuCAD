// SPDX-License-Identifier: LGPL-2.1-or-later
// Finds the triangle that a ray hits. A tree of boxes makes the search fast for a solid with many triangles.
#include "kernel.h"
#include <algorithm>
#include <cmath>
namespace vrcad {
namespace {
constexpr int kLeaf = 4;   // The largest number of triangles in a box without children.
struct Builder {
    const Mesh& m; Bvh& b; std::vector<float> mid;   // mid: the center of each triangle
    void grow(Bvh::Node& n, int tri) const {
        for (int k = 0; k < 3; ++k) { const float* p = &m.pos[3 * (size_t)m.tri[3 * (size_t)tri + k]]; for (int a = 0; a < 3; ++a) { n.lo[a] = std::min(n.lo[a], p[a]); n.hi[a] = std::max(n.hi[a], p[a]); } }
    }
    int make(int first, int count) {
        const int id = (int)b.nodes.size(); Bvh::Node n; n.first = first; n.count = count;
        for (int a = 0; a < 3; ++a) { n.lo[a] = INFINITY; n.hi[a] = -INFINITY; }
        for (int i = first; i < first + count; ++i) grow(n, b.order[i]);
        b.nodes.push_back(n);
        if (count <= kLeaf) return id;
        int ax = 0; for (int a = 1; a < 3; ++a) if (n.hi[a] - n.lo[a] > n.hi[ax] - n.lo[ax]) ax = a;
        const int half = count / 2; auto at = b.order.begin() + first;
        std::nth_element(at, at + half, at + count, [&](int x, int y) { return mid[3 * (size_t)x + ax] < mid[3 * (size_t)y + ax]; });
        b.nodes[id].count = 0;
        make(first, half);                                   // The first child is the next node.
        const int right = make(first + half, count - half); b.nodes[id].right = right;
        return id;
    }
};
}
void buildBvh(Mesh& m) {
    Bvh& b = m.bvh; b.nodes.clear(); const int n = (int)m.tri.size() / 3; b.order.resize(n); if (!n) return;
    Builder k{m, b, std::vector<float>(3 * (size_t)n)};
    for (int t = 0; t < n; ++t) { b.order[t] = t; for (int a = 0; a < 3; ++a) k.mid[3 * (size_t)t + a] = (m.pos[3 * (size_t)m.tri[3 * (size_t)t] + a] + m.pos[3 * (size_t)m.tri[3 * (size_t)t + 1] + a] + m.pos[3 * (size_t)m.tri[3 * (size_t)t + 2] + a]) / 3; }
    b.nodes.reserve(2 * (size_t)n / kLeaf + 2); k.make(0, n);
}
MeshHit rayMesh(const Mesh& m, Vec3 from, Vec3 dir) {
    MeshHit h; const Bvh& b = m.bvh; if (b.nodes.empty()) return h;
    const double o[3] = {from.x, from.y, from.z}, d[3] = {dir.x, dir.y, dir.z}; double best = INFINITY;
    if (!(d[0] * d[0] + d[1] * d[1] + d[2] * d[2] > 1e-24)) return h;
    auto corner = [&](int tri, int k, double* p) { const float* f = &m.pos[3 * (size_t)m.tri[3 * (size_t)tri + k]]; p[0] = f[0]; p[1] = f[1]; p[2] = f[2]; };
    int stack[64], top = 0; stack[top++] = 0;
    while (top) {
        const Bvh::Node& n = b.nodes[stack[--top]]; double t0 = 0, t1 = best; bool miss = false;
        for (int a = 0; a < 3 && !miss; ++a) {
            const double lo = n.lo[a] - 1e-4, hi = n.hi[a] + 1e-4;
            if (std::fabs(d[a]) < 1e-300) { miss = o[a] < lo || o[a] > hi; continue; }
            double x = (lo - o[a]) / d[a], y = (hi - o[a]) / d[a]; if (x > y) std::swap(x, y);
            t0 = std::max(t0, x); t1 = std::min(t1, y); miss = t0 > t1;
        }
        if (miss) continue;
        if (!n.count) { if (top + 2 <= 64) { stack[top++] = n.right; stack[top++] = (int)(&n - b.nodes.data()) + 1; } continue; }
        for (int i = n.first; i < n.first + n.count; ++i) {
            const int tri = b.order[i]; double p[3], q[3], r[3]; corner(tri, 0, p); corner(tri, 1, q); corner(tri, 2, r);
            const double e[3] = {q[0] - p[0], q[1] - p[1], q[2] - p[2]}, f[3] = {r[0] - p[0], r[1] - p[1], r[2] - p[2]};
            const double c[3] = {d[1] * f[2] - d[2] * f[1], d[2] * f[0] - d[0] * f[2], d[0] * f[1] - d[1] * f[0]};
            const double det = e[0] * c[0] + e[1] * c[1] + e[2] * c[2]; if (std::fabs(det) < 1e-300) continue;
            const double s[3] = {o[0] - p[0], o[1] - p[1], o[2] - p[2]}, u = (s[0] * c[0] + s[1] * c[1] + s[2] * c[2]) / det; if (u < -1e-9 || u > 1 + 1e-9) continue;
            const double g[3] = {s[1] * e[2] - s[2] * e[1], s[2] * e[0] - s[0] * e[2], s[0] * e[1] - s[1] * e[0]};
            const double v = (d[0] * g[0] + d[1] * g[1] + d[2] * g[2]) / det; if (v < -1e-9 || u + v > 1 + 1e-9) continue;
            const double t = (f[0] * g[0] + f[1] * g[1] + f[2] * g[2]) / det; if (t < 0 || t >= best) continue;
            const double nx = e[1] * f[2] - e[2] * f[1], ny = e[2] * f[0] - e[0] * f[2], nz = e[0] * f[1] - e[1] * f[0], l = std::sqrt(nx * nx + ny * ny + nz * nz); if (l < 1e-300) continue;
            best = t; h.tri = tri; h.t = t; h.p = {o[0] + d[0] * t, o[1] + d[1] * t, o[2] + d[2] * t}; h.n = {nx / l, ny / l, nz / l};
        }
    }
    return h;
}
}
