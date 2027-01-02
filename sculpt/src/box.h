// SPDX-License-Identifier: LGPL-2.1-or-later
// Boxes of the grid around the brush, for the strokes.
#pragma once
#include "clay.h"
#include <algorithm>
namespace occuclay {
inline float square(float x) { return x * x; }
// The effect of a brush: 1 at its centre, 0 at its radius. q is the square of (distance / radius).
inline float fall(float q) { return q >= 1 ? 0 : square(1 - q); }
inline Box around(V3 lo, V3 hi, float more) {
    Box b;
    b.lo = {int(std::floor(lo.x - more)), int(std::floor(lo.y - more)), int(std::floor(lo.z - more))};
    b.n = {int(std::ceil(hi.x + more)) + 1 - b.lo.x, int(std::ceil(hi.y + more)) + 1 - b.lo.y, int(std::ceil(hi.z + more)) + 1 - b.lo.z};
    return b;
}
inline Box grown(const Box& b, int m) { return {{b.lo.x - m, b.lo.y - m, b.lo.z - m}, {b.n.x + 2 * m, b.n.y + 2 * m, b.n.z + 2 * m}}; }
// f(number of the value, its position) for each value of the box
template <class F> void points(Pool& pool, const Box& b, const F& f) {
    pool.run(b.n.z, [&](int z) { size_t i = size_t(z) * size_t(b.n.x) * size_t(b.n.y); for (int y = 0; y < b.n.y; ++y) for (int x = 0; x < b.n.x; ++x, ++i) f(i, V3{float(b.lo.x + x), float(b.lo.y + y), float(b.lo.z + z)}); });
}
// Makes the values correct distances again. The surface does not move, and the outer layer of the box does not change.
void correct(const Box& b, Dense& d, Pool* pool);
// Passes of 1-2-1, for each axis. The outer layer does not change.
void blur(const Box& b, Dense& d, Dense& t, int times, Pool* pool);
}
