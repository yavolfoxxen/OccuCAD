// SPDX-License-Identifier: LGPL-2.1-or-later
// The empty space in the clay, for prints with resin. The grid keeps distances only up to kBand steps from the surface.
// Thus this file calculates the distance to the corners of the surface. These are approximately one step apart. At the depth of
// the wall, which is two steps or more, the error is small.
#include "clay.h"
#include "reader.h"
#include <algorithm>
#include <numeric>
namespace occuclay {
namespace {
constexpr float kHalf = 13.0f;                   // From the centre of a block to its last value: 7.5 * sqrt(3)
constexpr int kPart = 4;                         // Values on each side of a part of a block. All values of a part use the same list of corners.
constexpr float kHalfPart = 2.6f;                // 1.5 * sqrt(3)
float square(V3 v) { return v.dot(v); }
struct Near { I3 by; float least; };             // A block, and its least distance from the centre of this block
std::vector<Near> around(float reach) {
    std::vector<Near> o; const int r = int(std::ceil((reach + 1) / kN)) + 1;
    for (int z = -r; z <= r; ++z) for (int y = -r; y <= r; ++y) for (int x = -r; x <= r; ++x) {
        const auto gap = [](int b) { return std::max(0.f, std::fabs(float(b * kN)) - kN * 0.5f - 1); };   // A block has corners of the surface one step before its first value.
        const float d = V3{gap(x), gap(y), gap(z)}.length(); if (d <= reach) o.push_back({{x, y, z}, d});
    }
    std::sort(o.begin(), o.end(), [](const Near& a, const Near& b) { return a.least < b.least; });
    return o;
}
}

Blocks Clay::emptied() {
    const float w = hollow.wall / step, reach = w + kBand + kHalf;
    std::unordered_set<Key, KeyHash> some;
    for (auto& b : blocks) { const I3 c = cellOf(b.first); if (b.second != full()) for (int i = 0; i < 27; ++i) some.insert(keyOf(c.x + i % 3 - 1, c.y + i / 3 % 3 - 1, c.z + i / 9 - 1)); }
    std::vector<Key> keys(some.begin(), some.end()); std::vector<std::vector<V3>> made(keys.size());
    pool.run(int(keys.size()), [&](int i) { BlockMesh m; meshBlock(blocks, keys[size_t(i)], m); for (V3 p : m.pos) made[size_t(i)].push_back(grid(p)); });
    // For a thick wall, fewer corners are sufficient: one in each cell of "apart" steps.
    const float apart = std::max(1.f, std::floor(std::sqrt(w / 4))), mean = apart * apart / 6;   // The mean square of the distance from a point of the surface to its nearest corner
    std::unordered_map<Key, std::vector<V3>, KeyHash> surface;
    for (size_t i = 0; i < keys.size(); ++i) if (!made[i].empty()) {
        if (apart < 2) { surface[keys[i]] = std::move(made[i]); continue; }
        std::unordered_map<Key, std::pair<float, V3>, KeyHash> best;
        for (V3 p : made[i]) { const V3 a = p * (1 / apart), c{std::floor(a.x), std::floor(a.y), std::floor(a.z)}; const float q = square(a - c - V3{0.5f, 0.5f, 0.5f}); auto r = best.try_emplace(keyOf(int(c.x), int(c.y), int(c.z)), q, p); if (!r.second && q < r.first->second.first) r.first->second = {q, p}; }
        std::vector<V3>& to = surface[keys[i]]; for (auto& b : best) to.push_back(b.second.second);
    }
    const std::vector<Near> near = around(reach);
    keys.clear(); for (auto& b : blocks) keys.push_back(b.first);
    std::vector<BlockPtr> out(keys.size());
    const auto one = [&](Key key) -> BlockPtr {
        const I3 c = cellOf(key); const BlockPtr& was = blocks.find(key)->second;
        const V3 o{float(c.x * kN), float(c.y * kN), float(c.z * kN)}, mid = o + V3{7.5f, 7.5f, 7.5f};
        float best = reach;
        for (const Near& n : near) { if (n.least >= best) break; const auto it = surface.find(keyOf(c.x + n.by.x, c.y + n.by.y, c.z + n.by.z)); if (it == surface.end()) continue; float b = best * best; for (V3 p : it->second) b = std::min(b, square(p - mid)); best = std::sqrt(b); }
        if (best >= reach) return nullptr;       // All of it is deeper than the wall.
        if (best + kHalf < w - kBand) return was;
        thread_local std::vector<V3> list, few; list.clear(); const float more = best + 2 * kHalf;
        for (const Near& n : near) { if (n.least > more) break; const auto it = surface.find(keyOf(c.x + n.by.x, c.y + n.by.y, c.z + n.by.z)); if (it != surface.end()) for (V3 p : it->second) if (square(p - mid) <= more * more) list.push_back(p); }
        auto b = std::make_shared<Block>(*was); bool air = true, clay = true;
        for (int z0 = 0; z0 < kN; z0 += kPart) for (int y0 = 0; y0 < kN; y0 += kPart) for (int x0 = 0; x0 < kN; x0 += kPart) {
            const V3 m = o + V3{x0 + 1.5f, y0 + 1.5f, z0 + 1.5f}; float q = 1e30f; for (V3 p : list) q = std::min(q, square(p - m));
            const float far = std::sqrt(q);
            if (far + kHalfPart < w - kBand) continue;
            if (far - kHalfPart > w + kBand + apart) { for (int z = z0; z < z0 + kPart; ++z) for (int y = y0; y < y0 + kPart; ++y) for (int x = x0; x < x0 + kPart; ++x) b->v[z * kNN + y * kN + x] = 32767; continue; }
            const float limit = far + 2 * kHalfPart; few.clear(); for (V3 p : list) if (square(p - m) <= limit * limit) few.push_back(p);
            for (int z = z0; z < z0 + kPart; ++z) for (int y = y0; y < y0 + kPart; ++y) for (int x = x0; x < x0 + kPart; ++x) {
                int16_t& v = b->v[z * kNN + y * kN + x]; if (v >= 0) continue;
                const V3 g = o + V3{float(x), float(y), float(z)}; float d = 1e30f; for (V3 p : few) d = std::min(d, square(p - g));
                v = std::max(v, int16_t(std::lrint(std::clamp(std::sqrt(std::max(0.f, d - mean)) - w, -kBand, kBand) * kScale)));
            }
        }
        for (int16_t v : b->v) { air &= v == 32767; clay &= v == -32767; }
        return air ? nullptr : clay ? full() : BlockPtr(b);
    };
    const size_t piece = 128;                    // The user can stop between two pieces.
    for (size_t a = 0; a < keys.size(); a += piece) {
        const size_t n = std::min(piece, keys.size() - a);
        pool.run(int(n), [&](int i) { out[a + size_t(i)] = one(keys[a + size_t(i)]); });
        progress = float(a + n) / float(keys.size());
        if (stop) throw Error("The user stopped the command.");
    }
    Blocks r; for (size_t i = 0; i < keys.size(); ++i) if (out[i]) r[keys[i]] = std::move(out[i]);
    return r;
}

// Removes a cylinder from the air to the empty space. It does not go to the wall on the other side.
bool Clay::open(Blocks& b, const Hole& h) const {
    const V3 at = grid(h.at), n = h.into * (1 / h.into.length()); const float r = h.radius / step, w = hollow.wall / step;
    const V3 u0 = n.cross(std::fabs(n.x) < 0.7f ? V3{1, 0, 0} : V3{0, 1, 0}), u = u0 * (1 / u0.length()), v = n.cross(u);
    Reader now(b), was(blocks); const float far = 4 * w + 2 * r + 12;
    const auto space = [&](V3 g) { return now.line(g) > 0 && was.line(g) < -1; };   // In the empty space, not in the air around the clay
    // Lines through the opening: its centre first, then two circles
    float middle = -1, end = 0, last = 1e9f, out = 0;
    for (int i = 0; i < 17; ++i) {
        const float a = float(i % 8) * 0.785398f, q = i == 0 ? 0 : i <= 8 ? r * 0.5f : r;
        const V3 o = at + (u * std::cos(a) + v * std::sin(a)) * q;
        float in = 0; while (in < far && !space(o + n * in)) in += 0.5f;
        if (in < far) {
            float to = in; while (to < in + far && space(o + n * to)) to += 0.5f;
            if (i == 0) middle = in;
            end = std::max(end, in); last = std::min(last, to);
        } else if (i == 0) return false;
        float up = 0, air = 0;                   // The user can add clay above an opening. Go out until there is air for two steps.
        for (float t = 0; t < far && air < 2; t += 0.5f) { if (was.line(o - n * t) < 0) { up = t; air = 0; } else air += 0.5f; }
        out = std::max(out, up);
    }
    end = std::max(middle + 1, std::min(end + 1, last - 1)); out += 1.5f;
    const V3 p = at - n * out, q = at + n * end; const float m = r + kBand;
    const auto low = [&](float a, float c) { return floorDiv(int(std::floor(std::min(a, c) - m))); }; const auto high = [&](float a, float c) { return floorDiv(int(std::ceil(std::max(a, c) + m))); };
    for (int z = low(p.z, q.z); z <= high(p.z, q.z); ++z) for (int y = low(p.y, q.y); y <= high(p.y, q.y); ++y) for (int x = low(p.x, q.x); x <= high(p.x, q.x); ++x) {
        const auto it = b.find(keyOf(x, y, z)); if (it == b.end()) continue;
        auto made = std::make_shared<Block>(*it->second); bool air = true, changed = false;
        for (int i = 0; i < kN * kNN; ++i) {
            const V3 g = V3{float(x * kN + i % kN), float(y * kN + i / kN % kN), float(z * kN + i / kNN)} - at; const float t = g.dot(n), side = (g - n * t).length() - r;
            const float s = -std::max({side, -out - t, t - end}); const int16_t c = int16_t(std::lrint(std::clamp(s, -kBand, kBand) * kScale));
            if (c > made->v[i]) { made->v[i] = c; changed = true; }
            air &= made->v[i] == 32767;
        }
        if (air) b.erase(it); else if (changed) it->second = made;
    }
    return true;
}

Inside Clay::inside() {
    Inside r; if (drawing_) end();
    if (!(hollow.wall > 0)) { r.mesh = mesh(); return r; }
    checkWall(hollow);
    Blocks b = emptied();
    for (const Hole& h : hollow.holes) if (!open(b, h)) ++r.unused;
    r.mesh = mesh(b); Mesh& m = r.mesh;
    // The pieces of the surface. A piece with a negative volume is the surface of a closed empty space.
    std::vector<uint32_t> up(m.pos.size()); std::iota(up.begin(), up.end(), 0u);
    const auto root = [&](uint32_t i) { while (up[i] != i) i = up[i] = up[up[i]]; return i; };
    for (size_t i = 0; i < m.tri.size(); i += 3) { up[root(m.tri[i])] = root(m.tri[i + 1]); up[root(m.tri[i + 1])] = root(m.tri[i + 2]); }
    std::vector<double> volume(m.pos.size(), 0);
    for (size_t i = 0; i < m.tri.size(); i += 3) { const V3 o = m.pos[root(m.tri[i])], p = m.pos[m.tri[i]] - o, q = m.pos[m.tri[i + 1]] - o, s = m.pos[m.tri[i + 2]] - o; volume[root(m.tri[i])] += double(p.dot(q.cross(s))) / 6; }
    // A very small empty space is not useful. Without its triangles, the clay is full there.
    const double least = 64 * std::pow(double(step), 3); bool small = false;
    for (size_t i = 0; i < volume.size(); ++i) if (volume[i] < 0) { if (volume[i] > -least) small = true; else ++r.closed; }
    if (small) {
        Mesh k; std::vector<uint32_t> number(m.pos.size(), ~0u);
        for (size_t i = 0; i < m.pos.size(); ++i) if (const double v = volume[root(uint32_t(i))]; !(v < 0 && v > -least)) { number[i] = uint32_t(k.pos.size()); k.pos.push_back(m.pos[i]); k.normal.push_back(m.normal[i]); }
        for (uint32_t t : m.tri) if (number[t] != ~0u) k.tri.push_back(number[t]);
        m = std::move(k);
    }
    r.empty = r.closed > 0 || r.unused < hollow.holes.size();
    return r;
}

bool Clay::ray(V3 from, V3 direction, V3& point, V3& normal) const {
    const float l = direction.length(); if (!(l > 0) || blocks.empty()) return false;
    const V3 d = direction * (1 / l), o = grid(from); Reader r(blocks);
    float t = 0, last = 0; int turn = 0;
    if (r.line(o) < 0) return false;             // The start is in the clay.
    for (; t < 6000 && ++turn < 8000; last = t, t += std::max(0.3f, r.line(o + d * t) * 0.9f)) if (r.line(o + d * t) < 0) {
        for (int i = 0; i < 12; ++i) { const float m = (last + t) * 0.5f; (r.line(o + d * m) < 0 ? t : last) = m; }
        const V3 g = o + d * t; const auto v = [&](float x, float y, float z) { return r.line(g + V3{x, y, z}) - r.line(g - V3{x, y, z}); };
        const V3 n{v(1, 0, 0), v(0, 1, 0), v(0, 0, 1)}; const float k = n.length(); if (k < 1e-4f) return false;
        point = origin + g * step; normal = n * (1 / k); return true;
    }
    return false;
}
}
