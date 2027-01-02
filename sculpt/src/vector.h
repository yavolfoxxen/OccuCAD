// SPDX-License-Identifier: LGPL-2.1-or-later
// Positions, and the keys of the blocks.
#pragma once
#include <cmath>
#include <cstddef>
#include <cstdint>
namespace occuclay {
struct V3 {
    float x = 0, y = 0, z = 0;
    V3 operator+(V3 b) const { return {x + b.x, y + b.y, z + b.z}; }
    V3 operator-(V3 b) const { return {x - b.x, y - b.y, z - b.z}; }
    V3 operator*(float k) const { return {x * k, y * k, z * k}; }
    float dot(V3 b) const { return x * b.x + y * b.y + z * b.z; }
    V3 cross(V3 b) const { return {y * b.z - z * b.y, z * b.x - x * b.z, x * b.y - y * b.x}; }
    float length() const { return std::sqrt(dot(*this)); }
    bool operator==(V3 b) const { return x == b.x && y == b.y && z == b.z; }
};
struct I3 { int x = 0, y = 0, z = 0; };
using Key = uint64_t;
inline Key keyOf(int x, int y, int z) { return Key(uint32_t(x + (1 << 20)) & 0x1fffff) | Key(uint32_t(y + (1 << 20)) & 0x1fffff) << 21 | Key(uint32_t(z + (1 << 20)) & 0x1fffff) << 42; }
inline I3 cellOf(Key k) { return {int(k & 0x1fffff) - (1 << 20), int(k >> 21 & 0x1fffff) - (1 << 20), int(k >> 42 & 0x1fffff) - (1 << 20)}; }
struct KeyHash { size_t operator()(Key k) const { k ^= k >> 31; k *= 0x9e3779b97f4a7c15ull; return size_t(k ^ k >> 29); } };
}
