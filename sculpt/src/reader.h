// SPDX-License-Identifier: LGPL-2.1-or-later
// Reads values between the grid points.
#pragma once
#include "clay.h"
#include <algorithm>
namespace occuclay {
constexpr float kBack = 1.f / kScale;
constexpr int kNN = kN * kN;
inline int floorDiv(int a) { return a >> 4; }    // Position in the grid to the number of the block
inline void weight(float t, float w[4]) {                        // Catmull-Rom
    const float a = t * t, b = a * t;
    w[0] = 0.5f * (-b + 2 * a - t); w[1] = 0.5f * (3 * b - 5 * a + 2); w[2] = 0.5f * (-3 * b + 4 * a + t); w[3] = 0.5f * (b - a);
}
// Reads single values. It keeps the last block, because the next value is usually in the same block.
struct Reader {
    const Blocks& m; Key last = ~Key(0); const Block* b = nullptr;
    explicit Reader(const Blocks& blocks) : m(blocks) {}
    float get(int x, int y, int z) {
        const Key k = keyOf(floorDiv(x), floorDiv(y), floorDiv(z));
        if (k != last) { last = k; const auto it = m.find(k); b = it == m.end() ? nullptr : it->second.get(); }
        return b ? b->v[(z & 15) * kNN + (y & 15) * kN + (x & 15)] * kBack : kBand;
    }
    float line(V3 g) {
        const int x = int(std::floor(g.x)), y = int(std::floor(g.y)), z = int(std::floor(g.z));
        const float u = g.x - x, v = g.y - y, w = g.z - z;
        const auto row = [&](int j, int k) { return get(x, j, k) * (1 - u) + get(x + 1, j, k) * u; };
        return (row(y, z) * (1 - v) + row(y + 1, z) * v) * (1 - w) + (row(y, z + 1) * (1 - v) + row(y + 1, z + 1) * v) * w;
    }
    float smooth(V3 g) {                                   // A cubic curve near the surface keeps the details.
        const float s = line(g);
        if (std::fabs(s) > 2) return s;
        const int x = int(std::floor(g.x)), y = int(std::floor(g.y)), z = int(std::floor(g.z));
        float a[4], b4[4], c[4], sum = 0;
        weight(g.x - x, a); weight(g.y - y, b4); weight(g.z - z, c);
        for (int k = 0; k < 4; ++k) for (int j = 0; j < 4; ++j) {
            float r = 0;
            for (int i = 0; i < 4; ++i) r += a[i] * get(x + i - 1, y + j - 1, z + k - 1);
            sum += r * b4[j] * c[k];
        }
        return sum;
    }
};
inline BlockPtr packed(const float* d) {
    auto b = std::make_shared<Block>(); bool air = true, clay = true;
    for (int i = 0; i < kN * kNN; ++i) { const int16_t v = int16_t(std::lrint(std::clamp(d[i], -kBand, kBand) * kScale)); b->v[i] = v; air &= v == 32767; clay &= v == -32767; }
    return air ? nullptr : clay ? full() : BlockPtr(b);
}
}
