// SPDX-License-Identifier: LGPL-2.1-or-later
// Patterns in space for the texture brush. A position always has the same height, so two strokes have no seam between them.
#include "pattern.h"
#include <algorithm>
namespace occuclay {
namespace {
uint32_t number(int x, int y, int z) { uint32_t h = uint32_t(x) * 0x8da6b343u ^ uint32_t(y) * 0xd8163841u ^ uint32_t(z) * 0xcb1ab31fu; h ^= h >> 15; h *= 0x2c1b3c6du; h ^= h >> 12; h *= 0x297a2d39u; return h ^ h >> 15; }
float part(uint32_t h) { return float(h & 1023) * (1 / 1023.f); }
// Random values at the corners of cubes, with a smooth curve between them
float noise(V3 p) {
    const int x = int(std::floor(p.x)), y = int(std::floor(p.y)), z = int(std::floor(p.z));
    const auto soft = [](float t) { return t * t * (3 - 2 * t); }; const float u = soft(p.x - float(x)), v = soft(p.y - float(y)), w = soft(p.z - float(z));
    const auto row = [&](int j, int k) { return part(number(x, y + j, z + k)) * (1 - u) + part(number(x + 1, y + j, z + k)) * u; };
    return (row(0, 0) * (1 - v) + row(1, 0) * v) * (1 - w) + (row(0, 1) * (1 - v) + row(1, 1) * v) * w;
}
// The distances to the nearest two of many random points. Each cube has one.
void cells(V3 p, float& a, float& b) {
    const int x = int(std::floor(p.x)), y = int(std::floor(p.y)), z = int(std::floor(p.z)); a = b = 1e9f;
    for (int i = 0; i < 27; ++i) {
        const int cx = x + i % 3 - 1, cy = y + i / 3 % 3 - 1, cz = z + i / 9 - 1; const uint32_t h = number(cx, cy, cz);
        const V3 v = V3{float(cx) + 0.15f + 0.7f * part(h), float(cy) + 0.15f + 0.7f * part(h >> 10), float(cz) + 0.15f + 0.7f * part(h >> 20)} - p; const float d = v.dot(v);
        if (d < a) { b = a; a = d; } else b = std::min(b, d);
    }
    a = std::sqrt(a); b = std::sqrt(b);
}
}
float patternAt(Pattern kind, V3 p) {
    float a, b;
    switch (kind) {
        case Pattern::Even: return 1;
        case Pattern::Bumps: return std::clamp((noise(p * 1.6f) - 0.25f) * 2, 0.f, 1.f);
        case Pattern::Scales: cells(p, a, b); return std::clamp(1.15f - 1.5f * a * a, 0.f, 1.f) * std::clamp((b - a) * 5, 0.f, 1.f);
        case Pattern::Cracks: cells(p, a, b); return std::clamp((b - a) * 6, 0.f, 1.f);
        case Pattern::Stone: return std::clamp(0.55f * noise(p) + 0.3f * noise(p * 2.1f + V3{7, 3, 5}) + 0.15f * noise(p * 4.3f + V3{1, 8, 2}), 0.f, 1.f);
    }
    return 1;
}
}
