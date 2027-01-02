// SPDX-License-Identifier: LGPL-2.1-or-later
// Reads the colors of the clay. Only the values near the surface have a color.
#pragma once
#include "reader.h"
#include <array>
#include <cstring>
namespace occuclay {
constexpr float kNear = 3.5f;                    // A color is correct if the surface is nearer than this number of grid steps.
// If the first maps do not have a block, the second maps give it.
struct Ink {
    const Blocks &m, *m2; const Tints &t, *t2; Key last = ~Key(0); const Block* b = nullptr; const Tint* c = nullptr;
    Ink(const Blocks& blocks, const Tints& tints, const Blocks* more = nullptr, const Tints* more_tints = nullptr) : m(blocks), m2(more), t(tints), t2(more_tints) {}
    // The color at a grid point with three even numbers. It gives false if the surface is not near.
    bool get(int x, int y, int z, float o[4]) {
        const Key k = keyOf(floorDiv(x), floorDiv(y), floorDiv(z));
        if (k != last) {
            last = k; b = nullptr; c = nullptr;
            if (const auto i = m.find(k); i != m.end()) b = i->second.get(); else if (m2) if (const auto j = m2->find(k); j != m2->end()) b = j->second.get();
            if (const auto i = t.find(k); i != t.end()) c = i->second.get(); else if (t2) if (const auto j = t2->find(k); j != t2->end()) c = j->second.get();
        }
        if (!b || std::abs(int(b->v[(z & 15) * kNN + (y & 15) * kN + (x & 15)])) * kBack >= kNear) return false;
        const uint8_t* q = c ? c->v[((z & 15) >> 1) * kTint * kTint + ((y & 15) >> 1) * kTint + ((x & 15) >> 1)] : nullptr;
        for (int i = 0; i < 4; ++i) o[i] = q ? float(q[i]) : 0.f;
        return true;
    }
    bool line(V3 g, float o[4]) {                // Between these points
        const int x = int(std::floor(g.x / 2)), y = int(std::floor(g.y / 2)), z = int(std::floor(g.z / 2)); const float u = g.x / 2 - float(x), v = g.y / 2 - float(y), w = g.z / 2 - float(z); float sum = 0, e[4];
        for (int i = 0; i < 4; ++i) o[i] = 0;
        for (int j = 0; j < 8; ++j) {
            const float k = (j & 1 ? u : 1 - u) * (j & 2 ? v : 1 - v) * (j & 4 ? w : 1 - w); if (k <= 0 || !get(2 * (x + (j & 1)), 2 * (y + (j >> 1 & 1)), 2 * (z + (j >> 2)), e)) continue;
            sum += k; for (int i = 0; i < 4; ++i) o[i] += k * e[i];
        }
        if (sum < 0.01f) return false;
        for (int i = 0; i < 4; ++i) o[i] /= sum;
        return true;
    }
};
inline void mix(float c[4], const Rgba& to, float w) { const float a = float(to[3]) / 255.f; for (int i = 0; i < 4; ++i) c[i] += (float(to[size_t(i)]) * (i < 3 ? a : 1) - c[i]) * w; }

// Gives new colors to the blocks. make() gives a function for one thread: color(position, value) is false if it does not know the color. Such a
// position gets the color of the positions beside it. "rounds" is the largest distance, in steps of 2.
template <class F> void Clay::settle(const std::vector<Key>& keys, int rounds, const F& make) {
    std::vector<TintPtr> made(keys.size());
    pool.run(int(keys.size()), [&](int n) {
        const Key k = keys[size_t(n)]; const auto it = blocks.find(k); if (it == blocks.end() || it->second == full()) return;
        const Block& b = *it->second; const I3 c = cellOf(k); auto color = make(); auto o = std::make_shared<Tint>(); std::memset(o->v, 0, sizeof o->v);
        const auto at = [&](int x, int y, int z) { return I3{c.x * kN + 2 * x, c.y * kN + 2 * y, c.z * kN + 2 * z}; };
        const auto store = [&](int i, const float* v) { for (int j = 0; j < 4; ++j) o->v[i][j] = uint8_t(std::clamp(v[j] + 0.5f, 0.f, 255.f)); };
        std::vector<int> open;
        for (int i = 0; i < kTint * kTint * kTint; ++i) {
            const int x = i % kTint, y = i / kTint % kTint, z = i / (kTint * kTint); if (std::abs(int(b.v[2 * z * kNN + 2 * y * kN + 2 * x])) * kBack >= kNear) continue;
            float v[4]; if (color(at(x, y, z), v)) store(i, v); else open.push_back(i);
        }
        if (!open.empty() && rounds > 0) {
            const int w = kTint + 2 * rounds, step[3] = {1, w, w * w}; std::vector<std::array<float, 4>> v(size_t(w * w * w)); std::vector<int> round(v.size(), 1 << 20);
            for (int z = 0, i = 0; z < w; ++z) for (int y = 0; y < w; ++y) for (int x = 0; x < w; ++x, ++i) if (color(at(x - rounds, y - rounds, z - rounds), v[size_t(i)].data())) round[size_t(i)] = 0;
            for (int r = 1; r <= rounds; ++r) for (int z = 1; z < w - 1; ++z) for (int y = 1; y < w - 1; ++y) for (int x = 1; x < w - 1; ++x) {
                const int i = (z * w + y) * w + x; if (round[size_t(i)] < r) continue;
                float sum[4] = {}; int count = 0; for (int s : step) for (int j : {i - s, i + s}) if (round[size_t(j)] < r) { ++count; for (int q = 0; q < 4; ++q) sum[q] += v[size_t(j)][size_t(q)]; }
                if (count) { round[size_t(i)] = r; for (int q = 0; q < 4; ++q) v[size_t(i)][size_t(q)] = sum[q] / float(count); }
            }
            for (int i : open) { const size_t j = size_t(((i / (kTint * kTint) + rounds) * w + i / kTint % kTint + rounds) * w + i % kTint + rounds); if (round[j] <= rounds) store(i, v[j].data()); }
        }
        made[size_t(n)] = std::move(o);
    });
    for (size_t i = 0; i < keys.size(); ++i) putTint(keys[i], std::move(made[i]));
}
}
