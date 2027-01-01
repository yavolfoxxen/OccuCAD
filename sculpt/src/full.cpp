// SPDX-License-Identifier: LGPL-2.1-or-later
// Functions for the full clay: solids, cut, resolution, loose pieces, file data.
#include "clay.h"
#include "reader.h"
#include <algorithm>
#include <cstring>
#include <numeric>
namespace occuclay {
namespace {
int blockOf(float v) { return int(std::floor(v / kN)); }
// The nearest point of a triangle (Ericson, "Real-Time Collision Detection", 5.1.5)
float distance2(V3 p, V3 a, V3 b, V3 c) {
    const V3 ab = b - a, ac = c - a, ap = p - a;
    const float d1 = ab.dot(ap), d2 = ac.dot(ap);
    if (d1 <= 0 && d2 <= 0) return ap.dot(ap);
    const V3 bp = p - b; const float d3 = ab.dot(bp), d4 = ac.dot(bp);
    if (d3 >= 0 && d4 <= d3) return bp.dot(bp);
    const float vc = d1 * d4 - d3 * d2;
    if (vc <= 0 && d1 >= 0 && d3 <= 0) { const V3 q = ap - ab * (d1 / (d1 - d3)); return q.dot(q); }
    const V3 cp = p - c; const float d5 = ab.dot(cp), d6 = ac.dot(cp);
    if (d6 >= 0 && d5 <= d6) return cp.dot(cp);
    const float vb = d5 * d2 - d1 * d6;
    if (vb <= 0 && d2 >= 0 && d6 <= 0) { const V3 q = ap - ac * (d2 / (d2 - d6)); return q.dot(q); }
    const float va = d3 * d6 - d5 * d4;
    if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) { const V3 q = bp - (c - b) * ((d4 - d3) / ((d4 - d3) + (d5 - d6))); return q.dot(q); }
    const float k = 1 / (va + vb + vc); const V3 q = ap - ab * (vb * k) - ac * (vc * k);
    return q.dot(q);
}
float axis(V3 p, int a) { return a == 0 ? p.x : a == 1 ? p.y : p.z; }
// Moves the test lines a little, so that they do not go exactly through a corner or an edge.
constexpr double kOffU = 1.7320508e-3, kOffV = 1.4142136e-3;
}

template <class F> void Clay::over(const std::vector<Key>& keys, const F& f) {
    // Large jobs have pieces, so that the user can stop them. The blocks change only at the end.
    std::vector<std::pair<bool, BlockPtr>> made(keys.size());
    const size_t piece = 256;
    for (size_t a = 0; a < keys.size(); a += piece) {
        const size_t n = std::min(piece, keys.size() - a);
        pool.run(int(n), [&](int i) { made[a + size_t(i)] = f(keys[a + size_t(i)]); });
        progress = float(a + n) / float(keys.size());
        if (stop) throw Error("The user stopped the command.");
    }
    for (size_t i = 0; i < keys.size(); ++i) if (made[i].first) put(keys[i], std::move(made[i].second));
}

template <class F> void Clay::change(const F& f) {
    if (drawing_) end();
    const auto count = [&] { size_t n = 0; for (auto& b : blocks) n += b.second != full(); return n; };
    const size_t was = count();
    startStep();
    try {
        f();
        if (const size_t n = count(); n > kMostBlocks && n > was) throw Error("The clay is too large for this resolution. Use a lower resolution.");
    } catch (...) {
        stepping_ = false;
        for (auto& [k, b] : Blocks(std::move(now_.old))) put(k, b);
        for (auto& [k, b] : Shades(std::move(now_.shades))) putShade(k, b);
        step = now_.step; origin = now_.origin; hollow = now_.hollow; allChanged();
        throw;
    }
    endStep();
}

// --- Solids ---

Voxels::Voxels(const std::vector<V3>& t) {
    lo = {1e30f, 1e30f, 1e30f}; hi = {-1e30f, -1e30f, -1e30f};
    for (size_t i = 0; i + 2 < t.size(); i += 3) {
        const V3 a = t[i], b = t[i + 1], c = t[i + 2];
        for (V3 p : {a, b, c}) {
            if (!std::isfinite(p.x + p.y + p.z)) throw Error("The mesh has incorrect numbers.");
            lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)}; hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
        }
        tris_.push_back({a, b, c});
    }
    if (tris_.empty()) throw Error("The solid has no surface.");
    if ((hi - lo).length() > 4000) throw Error("The solid is too large for this resolution. Use a lower resolution.");
    const float m = kBand + 1;
    for (size_t i = 0; i < tris_.size(); ++i) {
        const auto& q = tris_[i];
        const V3 l{std::min({q.a.x, q.b.x, q.c.x}) - m, std::min({q.a.y, q.b.y, q.c.y}) - m, std::min({q.a.z, q.b.z, q.c.z}) - m}, h{std::max({q.a.x, q.b.x, q.c.x}) + m, std::max({q.a.y, q.b.y, q.c.y}) + m, std::max({q.a.z, q.b.z, q.c.z}) + m};
        V3 n = (q.b - q.a).cross(q.c - q.a); const float len = n.length(); n = len > 0 ? n * (1 / len) : V3();
        for (int z = blockOf(l.z); z <= blockOf(h.z); ++z) for (int y = blockOf(l.y); y <= blockOf(h.y); ++y) for (int x = blockOf(l.x); x <= blockOf(h.x); ++x) {
            const V3 c{(x + 0.5f) * kN, (y + 0.5f) * kN, (z + 0.5f) * kN};
            if (std::fabs((c - q.a).dot(n)) <= kN * 0.87f + m) near_[keyOf(x, y, z)].push_back(uint32_t(i));
        }
        if (near_.size() > 2 * kMostBlocks) throw Error("The solid is too large for this resolution. Use a lower resolution.");
    }
    for (int a = 0; a < 3; ++a) {
        Lines& g = lines_[a]; const int u = (a + 1) % 3, v = (a + 2) % 3;
        g.u0 = int(std::floor(axis(lo, u))) - 1; g.v0 = int(std::floor(axis(lo, v))) - 1;
        g.nu = int(std::ceil(axis(hi, u))) + 2 - g.u0; g.nv = int(std::ceil(axis(hi, v))) + 2 - g.v0;
        // The first round counts the points of each line, and the second round keeps them.
        g.first.assign(size_t(g.nu) * size_t(g.nv) + 1, 0);
        for (int round = 0; round < 2; ++round) { for (const auto& q : tris_) {
            const double p[3][3] = {{axis(q.a, u), axis(q.a, v), axis(q.a, a)}, {axis(q.b, u), axis(q.b, v), axis(q.b, a)}, {axis(q.c, u), axis(q.c, v), axis(q.c, a)}};
            const double area = (p[1][0] - p[0][0]) * (p[2][1] - p[0][1]) - (p[1][1] - p[0][1]) * (p[2][0] - p[0][0]);
            if (area == 0) continue;
            const int i0 = int(std::ceil(std::min({p[0][0], p[1][0], p[2][0]}) - kOffU)), i1 = int(std::floor(std::max({p[0][0], p[1][0], p[2][0]}) - kOffU));
            const int j0 = int(std::ceil(std::min({p[0][1], p[1][1], p[2][1]}) - kOffV)), j1 = int(std::floor(std::max({p[0][1], p[1][1], p[2][1]}) - kOffV));
            for (int j = j0; j <= j1; ++j) for (int i = i0; i <= i1; ++i) {
                const double x = i + kOffU, y = j + kOffV;
                // The same two corners always give the same number, so two adjacent triangles agree.
                const auto side = [&](int s, int e) { const bool swap = p[s][0] > p[e][0] || (p[s][0] == p[e][0] && p[s][1] > p[e][1]); if (swap) std::swap(s, e); const double k = (p[e][0] - p[s][0]) * (y - p[s][1]) - (p[e][1] - p[s][1]) * (x - p[s][0]); return swap ? -k : k; };
                const double w0 = side(1, 2), w1 = side(2, 0), w2 = side(0, 1);
                if (!((w0 > 0 && w1 > 0 && w2 > 0) || (w0 < 0 && w1 < 0 && w2 < 0))) continue;
                uint32_t& at = g.first[size_t(j - g.v0) * size_t(g.nu) + size_t(i - g.u0)];
                if (round) g.hits[--at] = float((w0 * p[0][2] + w1 * p[1][2] + w2 * p[2][2]) / (w0 + w1 + w2)); else ++at;
            }
        }
        if (!round) { std::partial_sum(g.first.begin(), g.first.end(), g.first.begin()); g.hits.resize(g.first.back()); } }
        for (size_t i = 0; i + 1 < g.first.size(); ++i) std::sort(g.hits.begin() + g.first[i], g.hits.begin() + g.first[i + 1]);
    }
}

void Voxels::block(Key key, float* out) const {
    const I3 c = cellOf(key); const int o[3] = {c.x * kN, c.y * kN, c.z * kN}, stride[3] = {1, kN, kNN};
    uint8_t votes[kN * kNN] = {};
    for (int a = 0; a < 3; ++a) {
        const Lines& g = lines_[a]; const int u = (a + 1) % 3, v = (a + 2) % 3;
        for (int j = 0; j < kN; ++j) for (int i = 0; i < kN; ++i) {
            const int x = o[u] + i - g.u0, y = o[v] + j - g.v0;
            if (x < 0 || y < 0 || x >= g.nu || y >= g.nv) continue;
            const size_t line = size_t(y) * size_t(g.nu) + size_t(x); const float *h = g.hits.data() + g.first[line], *end = g.hits.data() + g.first[line + 1];
            if (h == end) continue;
            size_t n = size_t(std::lower_bound(h, end, float(o[a])) - h); const size_t all = size_t(end - h);
            for (int k = 0; k < kN; ++k) { while (n < all && h[n] < float(o[a] + k)) ++n; votes[i * stride[u] + j * stride[v] + k * stride[a]] += n & 1; }
        }
    }
    float best[kN * kNN]; std::fill(std::begin(best), std::end(best), kBand * kBand);
    if (const auto it = near_.find(key); it != near_.end()) for (uint32_t t : it->second) {
        const Tri& q = tris_[t];
        const auto range = [&](float a, float b, float d, int from, int& s, int& e) { s = std::max(0, int(std::floor(std::min({a, b, d}) - kBand)) - from); e = std::min(kN - 1, int(std::ceil(std::max({a, b, d}) + kBand)) - from); };
        int x0, x1, y0, y1, z0, z1; range(q.a.x, q.b.x, q.c.x, o[0], x0, x1); range(q.a.y, q.b.y, q.c.y, o[1], y0, y1); range(q.a.z, q.b.z, q.c.z, o[2], z0, z1);
        for (int z = z0; z <= z1; ++z) for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) { float& d = best[z * kNN + y * kN + x]; d = std::min(d, distance2({float(o[0] + x), float(o[1] + y), float(o[2] + z)}, q.a, q.b, q.c)); }
    }
    for (int i = 0; i < kN * kNN; ++i) { const float d = std::sqrt(best[i]); out[i] = votes[i] >= 2 ? -d : d; }
}

namespace {
BlockPtr packed(const float* d) {
    auto b = std::make_shared<Block>(); bool air = true, clay = true;
    for (int i = 0; i < kN * kNN; ++i) { const int16_t v = int16_t(std::lrint(std::clamp(d[i], -kBand, kBand) * kScale)); b->v[i] = v; air &= v == 32767; clay &= v == -32767; }
    return air ? nullptr : clay ? full() : BlockPtr(b);
}
}

void Clay::solid(const std::vector<std::vector<V3>>& meshes, Join how, float gap, bool protect, bool masked) { change([&] { for (auto& m : meshes) put(m, how, gap, protect, masked); }); }
void Clay::put(const std::vector<V3>& corners, Join how, float gap, bool protect, bool masked) {
    std::vector<V3> t; t.reserve(corners.size());
    for (V3 p : corners) t.push_back(grid(p));
    const Voxels v(t);
    const float more = std::clamp(gap / step, -2.5f, 2.5f);
    std::vector<Key> keys;
    if (how == Join::Common) for (auto& b : blocks) keys.push_back(b.first);
    else {
        const float m = kBand;
        const I3 a{blockOf(v.lo.x - m), blockOf(v.lo.y - m), blockOf(v.lo.z - m)}, e{blockOf(v.hi.x + m), blockOf(v.hi.y + m), blockOf(v.hi.z + m)};
        if (double(e.x - a.x + 1) * (e.y - a.y + 1) * (e.z - a.z + 1) > 3e5) throw Error("The solid is too large for this resolution. Use a lower resolution.");
        for (int z = a.z; z <= e.z; ++z) for (int y = a.y; y <= e.y; ++y) for (int x = a.x; x <= e.x; ++x) if (how == Join::Add || blocks.count(keyOf(x, y, z))) keys.push_back(keyOf(x, y, z));
    }
    {
        over(keys, [&](Key k) -> std::pair<bool, BlockPtr> {
            float d[kN * kNN]; v.block(k, d);
            const auto it = blocks.find(k); const I3 c = cellOf(k); const Dense safe = masked ? guard(blocks, {{c.x * kN, c.y * kN, c.z * kN}, {kN, kN, kN}}, nullptr) : Dense();
            for (int i = 0; i < kN * kNN; ++i) {
                const float f = it == blocks.end() ? kBand : it->second->v[i] * kBack;
                const float s = std::fabs(d[i]) >= kBand ? d[i] : d[i] - more;
                d[i] = how == Join::Add ? std::min(f, s) : how == Join::Cut ? std::max(f, -s) : std::max(f, s);
                if (!safe.empty()) d[i] = f + (std::clamp(d[i], -kBand, kBand) - f) * (1 - safe[size_t(i)]);
            }
            return {true, packed(d)};
        });
        if (more != 0) repair(keys); else if (masked) repair(besideMask(keys));
        if (protect) for (Key k : keys) {
            const auto b = blocks.find(k); if (b == blocks.end() || b->second == full()) continue;
            float d[kN * kNN]; v.block(k, d); auto s = std::make_shared<Shade>(); if (const auto it = mask.find(k); it != mask.end()) *s = *it->second; else std::fill(std::begin(s->v), std::end(s->v), uint8_t(0));
            for (int i = 0; i < kN * kNN; ++i) if (std::abs(int(b->second->v[i])) < 32767) s->v[i] = std::max(s->v[i], uint8_t(255 * std::clamp((3.5f - (how == Join::Cut ? std::fabs(d[i] - more) : d[i] - more)) / 2, 0.f, 1.f)));
            putShade(k, s);
        }
    }
}

void Clay::cut(V3 point, V3 normal) {
    const V3 o = grid(point), n = normal * (1 / std::max(1e-9f, normal.length()));
    std::vector<Key> keys;
    for (auto& b : blocks) { const I3 c = cellOf(b.first); if ((V3{(c.x + 0.5f) * kN, (c.y + 0.5f) * kN, (c.z + 0.5f) * kN} - o).dot(n) > -(kN * 0.87f + kBand)) keys.push_back(b.first); }
    change([&] { over(keys, [&](Key k) -> std::pair<bool, BlockPtr> {
        const I3 c = cellOf(k); const BlockPtr& b = blocks.find(k)->second; float d[kN * kNN];
        for (int i = 0; i < kN * kNN; ++i) d[i] = std::max(b->v[i] * kBack, (V3{float(c.x * kN + i % kN), float(c.y * kN + i / kN % kN), float(c.z * kN + i / kNN)} - o).dot(n));
        return {true, packed(d)};
    }); });
}

void Clay::repair(const std::vector<Key>& keys) {
    std::unordered_set<Key, KeyHash> all;
    for (Key k : keys) { const I3 c = cellOf(k); for (int z = -1; z <= 1; ++z) for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x) all.insert(keyOf(c.x + x, c.y + y, c.z + z)); }
    std::vector<Key> list;
    for (Key k : all) {                          // A block without a neighbour of a different type cannot be near the surface.
        const auto it = blocks.find(k); if (it != blocks.end() && it->second != full()) { list.push_back(k); continue; }
        const bool in = it != blocks.end(); const I3 c = cellOf(k); bool near = false;
        for (int i = 0; i < 27 && !near; ++i) { const auto n = blocks.find(keyOf(c.x + i % 3 - 1, c.y + i / 3 % 3 - 1, c.z + i / 9 - 1)); near = n == blocks.end() ? in : !in || n->second != full(); }
        if (near) list.push_back(k);
    }
    over(list, [&](Key k) -> std::pair<bool, BlockPtr> {
        const I3 c = cellOf(k); const int m = int(kBand) + 2, w = kN + 2 * m; const Box b{{c.x * kN - m, c.y * kN - m, c.z * kN - m}, {w, w, w}};
        thread_local Dense d; read(blocks, b, d);
        bool in = false, out = false; for (float v : d) (v < 0 ? in : out) = true;
        const bool there = blocks.count(k);
        if (!in) return {there, nullptr};
        if (!out) return {true, full()};
        redistance(b, d);
        float o[kN * kNN];
        for (int z = 0; z < kN; ++z) for (int y = 0; y < kN; ++y) std::memcpy(&o[z * kNN + y * kN], &d[(size_t(z + m) * size_t(w) + size_t(y + m)) * size_t(w) + size_t(m)], kN * sizeof(float));
        return {true, packed(o)};
    });
}

void Clay::smoothAll(int times) {
    std::vector<Key> keys;
    for (auto& b : blocks) if (b.second != full()) keys.push_back(b.first);
    change([&] { for (; times > 0; times -= 3) {
        const int n = std::min(times, 3), m = n + 1, w = kN + 2 * m;
        over(keys, [&](Key k) -> std::pair<bool, BlockPtr> {
            const I3 c = cellOf(k); const Box b{{c.x * kN - m, c.y * kN - m, c.z * kN - m}, {w, w, w}};
            thread_local Dense d, t; read(blocks, b, d); const Dense safe = guard(blocks, b, nullptr), was = safe.empty() ? Dense() : d; soften(b, d, t, n);
            for (size_t i = 0; i < safe.size(); ++i) d[i] = was[i] + (d[i] - was[i]) * (1 - safe[i]);
            float o[kN * kNN];
            for (int z = 0; z < kN; ++z) for (int y = 0; y < kN; ++y) std::memcpy(&o[z * kNN + y * kN], &d[(size_t(z + m) * size_t(w) + size_t(y + m)) * size_t(w) + size_t(m)], kN * sizeof(float));
            return {true, packed(o)};
        });
    } repair(keys); });
}

// --- Resolution and position ---

void Clay::rebuild(float new_step, V3 new_origin, const M3& turn, V3 shift, float scale) {
    // Clay that is larger already can still get a lower resolution.
    size_t edges = 0; for (auto& b : blocks) edges += b.second != full();
    const size_t most = std::max(2 * kMostBlocks, 2 * edges);   // Approximately half of them are only near the surface. They are empty or full.
    const Blocks old = blocks; const Shades shades = mask; const float s0 = step; const V3 o0 = origin;
    const auto forward = [&](V3 g) { return ((turn * (o0 + g * s0)) * scale + shift - new_origin) * (1 / new_step); };
    const auto back = [&](V3 g) { return (turn.back(new_origin + g * new_step - shift) * (1 / scale) - o0) * (1 / s0); };
    V3 lo{1e30f, 1e30f, 1e30f}, hi{-1e30f, -1e30f, -1e30f}; std::unordered_set<Key, KeyHash> near;
    for (auto& [k, b] : old) {
        const I3 c = cellOf(k); V3 l{1e30f, 1e30f, 1e30f}, h{-1e30f, -1e30f, -1e30f};
        for (int i = 0; i < 8; ++i) { const V3 p = forward({float((c.x + (i & 1)) * kN), float((c.y + (i >> 1 & 1)) * kN), float((c.z + (i >> 2)) * kN)}); l = {std::min(l.x, p.x), std::min(l.y, p.y), std::min(l.z, p.z)}; h = {std::max(h.x, p.x), std::max(h.y, p.y), std::max(h.z, p.z)}; }
        lo = {std::min(l.x, lo.x), std::min(l.y, lo.y), std::min(l.z, lo.z)}; hi = {std::max(h.x, hi.x), std::max(h.y, hi.y), std::max(h.z, hi.z)};
        if (b != full()) for (int z = blockOf(l.z - 1); z <= blockOf(h.z + 1); ++z) for (int y = blockOf(l.y - 1); y <= blockOf(h.y + 1); ++y) for (int x = blockOf(l.x - 1); x <= blockOf(h.x + 1); ++x) { near.insert(keyOf(x, y, z)); if (near.size() > most) throw Error("The clay is too large for this resolution. Use a lower resolution."); }
    }
    if (old.empty()) { step = new_step; origin = new_origin; return; }
    const I3 a{blockOf(lo.x), blockOf(lo.y), blockOf(lo.z)}, e{blockOf(hi.x), blockOf(hi.y), blockOf(hi.z)};
    if (double(e.x - a.x + 1) * (e.y - a.y + 1) * (e.z - a.z + 1) > 1e6) throw Error("The clay is too large for this resolution.");
    std::vector<Key> all, edge(near.begin(), near.end());
    for (int z = a.z; z <= e.z; ++z) for (int y = a.y; y <= e.y; ++y) for (int x = a.x; x <= e.x; ++x) if (!near.count(keyOf(x, y, z))) all.push_back(keyOf(x, y, z));
    all.insert(all.end(), edge.begin(), edge.end());
    for (auto& [k, b] : old) put(k, nullptr);
    for (auto& [k, b] : shades) putShade(k, nullptr);
    step = new_step; origin = new_origin; allChanged();
    const float k1 = s0 * scale / new_step;
    over(all, [&](Key k) -> std::pair<bool, BlockPtr> {
        const I3 c = cellOf(k); Reader r(old);
        if (!near.count(k)) return r.line(back({(c.x + 0.5f) * kN, (c.y + 0.5f) * kN, (c.z + 0.5f) * kN})) < 0 ? std::pair<bool, BlockPtr>{true, full()} : std::pair<bool, BlockPtr>{false, nullptr};
        float d[kN * kNN];
        for (int i = 0; i < kN * kNN; ++i) { const float v = r.smooth(back({float(c.x * kN + i % kN), float(c.y * kN + i / kN % kN), float(c.z * kN + i / kNN)})); d[i] = std::fabs(v) >= kBand * 0.99f ? (v < 0 ? -kBand : kBand) : v * k1; }
        return {true, packed(d)};
    });
    repair(edge);
    if (shades.empty()) return;
    for (Key k : edge) {
        const auto b = blocks.find(k); if (b == blocks.end() || b->second == full()) continue;
        const I3 c = cellOf(k); auto s = std::make_shared<Shade>();
        for (int i = 0; i < kN * kNN; ++i) {
            const V3 g = back({float(c.x * kN + i % kN), float(c.y * kN + i / kN % kN), float(c.z * kN + i / kNN)}); const int x = int(std::floor(g.x)), y = int(std::floor(g.y)), z = int(std::floor(g.z)); float sum = 0;
            for (int j = 0; j < 8; ++j) { const int a = x + (j & 1), e = y + (j >> 1 & 1), f = z + (j >> 2); const auto it = shades.find(keyOf(floorDiv(a), floorDiv(e), floorDiv(f))); if (it != shades.end()) sum += float(it->second->v[(f & 15) * kNN + (e & 15) * kN + (a & 15)]) * (j & 1 ? g.x - x : 1 - g.x + x) * (j >> 1 & 1 ? g.y - y : 1 - g.y + y) * (j >> 2 ? g.z - z : 1 - g.z + z); }
            s->v[i] = uint8_t(std::clamp(sum + 0.5f, 0.f, 255.f));
        }
        putShade(k, s);
    }
}
void Clay::resample(float s) { if (!(s > 0)) throw Error("The step must be more than 0."); change([&] { rebuild(s, origin, M3(), V3(), 1); checkWall(hollow); }); }
void Clay::place(const M3& turn, V3 shift, float scale) {
    if (!(scale > 0) || !std::isfinite(scale + shift.x + shift.y + shift.z)) throw Error("The position is not correct.");
    change([&] {
        if (std::fabs(turn.x.x - 1) + std::fabs(turn.y.y - 1) + std::fabs(turn.z.z - 1) < 1e-6f) { origin = origin * scale + shift; step *= scale; allChanged(); }   // Only the grid moves. No detail goes away.
        else rebuild(step * scale, turn * origin * scale + shift, turn, shift, scale);
        for (Hole& h : hollow.holes) { h.at = turn * h.at * scale + shift; h.into = turn * h.into; }   // The wall and the openings keep their size.
        checkWall(hollow);
    });
}
void Clay::checkWall(const Hollow& h) const {
    if (h.wall > 0 && h.wall < 1.999f * step) throw Error("The wall is too thin for the grid of the clay. Use finer clay or a thicker wall.");
    for (const Hole& q : h.holes) if (q.radius < 1.499f * step) throw Error("The opening is too small for the grid of the clay. Use finer clay or a larger opening.");
}
void Clay::setHollow(const Hollow& h) {
    const auto good = [](V3 p) { return std::fabs(p.x) + std::fabs(p.y) + std::fabs(p.z) < 1e9f; };
    if (!(h.wall >= 0 && h.wall < 1e6f) || h.holes.size() > 200) throw Error("The wall is not correct.");
    for (const Hole& q : h.holes) if (!good(q.at) || !(std::fabs(q.into.length() - 1) < 1e-2f) || !(q.radius > 0 && q.radius < 1e6f)) throw Error("The opening is not correct.");
    checkWall(h);
    if (h.wall / step > 120) throw Error("The wall is too thick for this resolution. Use less fine clay.");
    change([&] { hollow = h; if (!(h.wall > 0)) hollow.holes.clear(); });
}

// --- Loose pieces ---

size_t Clay::removeLoose() {
    std::vector<int> parent; std::vector<size_t> count;
    const auto root = [&](int i) { while (parent[size_t(i)] != i) i = parent[size_t(i)] = parent[size_t(parent[size_t(i)])]; return i; };
    const auto add = [&] { parent.push_back(int(parent.size())); count.push_back(0); return int(parent.size()) - 1; };
    const auto join = [&](int a, int b) { a = root(a); b = root(b); if (a != b) { parent[size_t(b)] = a; count[size_t(a)] += count[size_t(b)]; } };
    std::unordered_map<Key, std::vector<int>, KeyHash> labels;   // One label: a full block
    std::vector<int> stack;
    for (auto& [k, b] : blocks) {
        auto& l = labels[k];
        if (b == full()) { l = {add()}; count.back() = kN * kNN; continue; }
        l.assign(kN * kNN, -1);
        for (int i = 0; i < kN * kNN; ++i) if (b->v[i] < 0 && l[size_t(i)] < 0) {
            const int id = add(); stack = {i}; l[size_t(i)] = id;
            while (!stack.empty()) {
                const int j = stack.back(); stack.pop_back(); ++count[size_t(id)];
                const int x = j % kN, y = j / kN % kN, z = j / kNN;
                const auto go = [&](bool can, int n) { if (can && b->v[n] < 0 && l[size_t(n)] < 0) { l[size_t(n)] = id; stack.push_back(n); } };
                go(x > 0, j - 1); go(x < kN - 1, j + 1); go(y > 0, j - kN); go(y < kN - 1, j + kN); go(z > 0, j - kNN); go(z < kN - 1, j + kNN);
            }
        }
    }
    const auto label = [](const std::vector<int>& l, int i) { return l.size() == 1 ? l[0] : l[size_t(i)]; };
    for (auto& [k, l] : labels) {
        const I3 c = cellOf(k); const Key n[3] = {keyOf(c.x + 1, c.y, c.z), keyOf(c.x, c.y + 1, c.z), keyOf(c.x, c.y, c.z + 1)};
        for (int a = 0; a < 3; ++a) if (const auto it = labels.find(n[a]); it != labels.end()) for (int j = 0; j < kN; ++j) for (int i = 0; i < kN; ++i) {
            const int s[3] = {1, kN, kNN}, p = i * s[(a + 1) % 3] + j * s[(a + 2) % 3], q = p + (kN - 1) * s[a], x = label(l, q), y = label(it->second, p);
            if (x >= 0 && y >= 0) join(x, y);
        }
    }
    int best = -1; size_t pieces = 0;
    for (size_t i = 0; i < parent.size(); ++i) if (parent[i] == int(i)) { ++pieces; if (best < 0 || count[i] > count[size_t(best)]) best = int(i); }
    if (pieces < 2) return 0;
    std::vector<Key> keys;
    change([&] {
        for (auto& [k, l] : labels) {
            const BlockPtr b = blocks.find(k)->second; bool gone = false;
            for (int i : l) gone |= i >= 0 && root(i) != best;
            if (!gone) continue;
            keys.push_back(k);
            if (l.size() == 1) { put(k, nullptr); continue; }
            auto n = std::make_shared<Block>(*b);
            for (int i = 0; i < kN * kNN; ++i) if (l[size_t(i)] >= 0 && root(l[size_t(i)]) != best) n->v[i] = 32767;
            put(k, n);
        }
        repair(keys);
    });
    return pieces - 1;
}

bool Clay::bounds(V3& lo, V3& hi) const {
    int l[3] = {1 << 30, 1 << 30, 1 << 30}, h[3] = {-(1 << 30), -(1 << 30), -(1 << 30)};
    for (auto& [k, b] : blocks) {
        const I3 c = cellOf(k); const int o[3] = {c.x * kN, c.y * kN, c.z * kN};
        bool inside = true; for (int a = 0; a < 3; ++a) inside &= o[a] >= l[a] && o[a] + kN - 1 <= h[a];
        if (inside) continue;
        for (int i = 0; i < kN * kNN; ++i) if (b->v[i] < 0) { const int p[3] = {o[0] + i % kN, o[1] + i / kN % kN, o[2] + i / kNN}; for (int a = 0; a < 3; ++a) { l[a] = std::min(l[a], p[a]); h[a] = std::max(h[a], p[a]); } }
    }
    if (h[0] < l[0]) return false;
    lo = origin + V3{l[0] - 0.5f, l[1] - 0.5f, l[2] - 0.5f} * step; hi = origin + V3{h[0] + 0.5f, h[1] + 0.5f, h[2] + 0.5f} * step;
    return true;
}

// --- File data ---
// "OCLY", version, step, origin, number of blocks, number of full blocks, the keys, then the values.
// Version 2 has parts after that: a name of four letters, the number of bytes, and the data. "HOLL": the wall, and 7 numbers for each opening. "MASK": the keys of its blocks, then the values.
// Each value is the difference from the value that its neighbours predict. All low bytes come first, then all high bytes. Thus the data compresses well.

namespace {
constexpr int kDrop = 5;                         // The file keeps 1/256 of a grid step.
template <class T> void push(std::vector<uint8_t>& o, T v) { uint8_t b[sizeof v]; std::memcpy(b, &v, sizeof v); o.insert(o.end(), b, b + sizeof v); }
int predict(const int* v, int x, int y, int z) {
    const auto at = [&](int a, int b, int c) { return a < 0 || b < 0 || c < 0 ? 0 : v[c * kNN + b * kN + a]; };
    if (!y && !z) return at(x - 1, 0, 0);
    if (!z) return at(x - 1, y, 0) + at(x, y - 1, 0) - at(x - 1, y - 1, 0);
    if (!x) return y ? at(0, y - 1, z) + at(0, y, z - 1) - at(0, y - 1, z - 1) : at(0, 0, z - 1);
    if (!y) return at(x - 1, 0, z) + at(x, 0, z - 1) - at(x - 1, 0, z - 1);
    return at(x - 1, y, z) + at(x, y - 1, z) + at(x, y, z - 1) - at(x - 1, y - 1, z) - at(x - 1, y, z - 1) - at(x, y - 1, z - 1) + at(x - 1, y - 1, z - 1);
}
}
std::vector<uint8_t> Clay::save() const {
    std::vector<Key> part, solid;
    for (auto& [k, b] : blocks) (b == full() ? solid : part).push_back(k);
    std::sort(part.begin(), part.end()); std::sort(solid.begin(), solid.end());
    std::vector<uint8_t> o{'O', 'C', 'L', 'Y'};
    push(o, uint32_t(format())); push(o, step); push(o, origin.x); push(o, origin.y); push(o, origin.z); push(o, uint32_t(part.size())); push(o, uint32_t(solid.size()));
    for (Key k : part) push(o, k);
    for (Key k : solid) push(o, k);
    const size_t at = o.size(), n = part.size() * kN * kNN;
    o.resize(at + 2 * n);
    size_t w = at;
    for (Key k : part) {
        const Block& b = *blocks.find(k)->second; int v[kN * kNN];
        for (int i = 0; i < kN * kNN; ++i) v[i] = (b.v[i] + (1 << (kDrop - 1))) >> kDrop;
        for (int i = 0; i < kN * kNN; ++i, ++w) { const int d = v[i] - predict(v, i % kN, i / kN % kN, i / kNN); const uint32_t z = d < 0 ? uint32_t(-d) * 2 - 1 : uint32_t(d) * 2; o[w] = uint8_t(z); o[w + n] = uint8_t(z >> 8); }
    }
    if (hollow.wall > 0) {
        o.insert(o.end(), {'H', 'O', 'L', 'L'}); push(o, uint32_t(4 + hollow.holes.size() * 28)); push(o, hollow.wall);
        for (const Hole& h : hollow.holes) for (float v : {h.at.x, h.at.y, h.at.z, h.into.x, h.into.y, h.into.z, h.radius}) push(o, v);
    }
    if (!mask.empty()) {
        std::vector<Key> k; for (auto& s : mask) k.push_back(s.first);
        std::sort(k.begin(), k.end());
        o.insert(o.end(), {'M', 'A', 'S', 'K'}); push(o, uint32_t(k.size() * (8 + kN * kNN)));
        for (Key q : k) push(o, q);
        for (Key q : k) { const Shade& s = *mask.find(q)->second; o.insert(o.end(), s.v, s.v + kN * kNN); }
    }
    return o;
}
void Clay::load(const uint8_t* p, size_t size) {
    const auto bad = [] { throw Error("The data of the sculpture is damaged."); };
    if (size < 32 || std::memcmp(p, "OCLY", 4)) bad();
    const auto get = [&](size_t at, auto& v) { std::memcpy(&v, p + at, sizeof v); };
    uint32_t version, np, ns; float s; V3 o; get(4, version); get(8, s); get(12, o.x); get(16, o.y); get(20, o.z); get(24, np); get(28, ns);
    if (version < 1 || version > 2) throw Error("A newer version of the app made this sculpture.");
    if (!(s > 1e-6f && s < 1e6f) || !(std::fabs(o.x) + std::fabs(o.y) + std::fabs(o.z) < 1e9f)) bad();
    const size_t n = size_t(np) * kN * kNN;
    if (np > 200000 || ns > 2000000 || size < 32 + (size_t(np) + ns) * 8 + 2 * n || (version == 1 && size != 32 + (size_t(np) + ns) * 8 + 2 * n)) bad();
    Blocks m; size_t at = 32, r = 32 + (size_t(np) + ns) * 8;
    for (uint32_t b = 0; b < np; ++b, at += 8) {
        Key k; get(at, k); int v[kN * kNN]; auto q = std::make_shared<Block>();
        for (int i = 0; i < kN * kNN; ++i, ++r) {
            const int z = p[r] | p[r + n] << 8; v[i] = std::clamp(predict(v, i % kN, i / kN % kN, i / kNN) + (z & 1 ? -(z + 1) / 2 : z / 2), -1024, 1024);
            q->v[i] = int16_t(std::clamp(v[i] * (1 << kDrop), -32767, 32767));
        }
        m[k] = q;
    }
    for (uint32_t b = 0; b < ns; ++b, at += 8) { Key k; get(at, k); m[k] = full(); }
    Hollow hole; Shades shades;
    for (at = 32 + (size_t(np) + ns) * 8 + 2 * n; at < size;) {
        uint32_t bytes; if (size - at < 8) bad(); get(at + 4, bytes); if (size - at - 8 < bytes) bad();
        if (!std::memcmp(p + at, "MASK", 4)) {
            const size_t one = 8 + kN * kNN, all = bytes / one; if (bytes % one) bad();
            for (size_t i = 0; i < all; ++i) { Key k; get(at + 8 + i * 8, k); auto q = std::make_shared<Shade>(); std::memcpy(q->v, p + at + 8 + all * 8 + i * kN * kNN, kN * kNN); if (m.count(k)) shades[k] = q; }
            at += 8 + bytes; continue;
        }
        if (std::memcmp(p + at, "HOLL", 4)) throw Error("A newer version of the app made this sculpture.");
        if (bytes < 4 || (bytes - 4) % 28 || bytes > 4 + 200 * 28) bad();
        get(at + 8, hole.wall); hole.holes.resize((bytes - 4) / 28);
        for (size_t i = 0; i < hole.holes.size(); ++i) { Hole& h = hole.holes[i]; float v[7]; get(at + 12 + i * 28, v); for (float x : v) if (!(std::fabs(x) < 1e9f)) bad(); h = {{v[0], v[1], v[2]}, {v[3], v[4], v[5]}, v[6]}; if (!(std::fabs(h.into.length() - 1) < 1e-2f) || !(h.radius >= 1.4f * s && h.radius < 1e6f)) bad(); }
        if (!(hole.wall >= 1.9f * s && hole.wall <= 130 * s)) bad();
        at += 8 + bytes;
    }
    clear(); step = s; origin = o; blocks = std::move(m); hollow = std::move(hole); mask = std::move(shades); allChanged();
}
}
