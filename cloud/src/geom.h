// SPDX-License-Identifier: LGPL-2.1-or-later
// Small vectors and matrices.
#pragma once
#include <array>
#include <cmath>
#include <cstdint>
namespace occucloud {
struct V3 {
    float x = 0, y = 0, z = 0;
    float operator[](int i) const { return i == 0 ? x : i == 1 ? y : z; }
};
struct D3 {
    double x = 0, y = 0, z = 0;
    D3() = default;
    D3(double a, double b, double c) : x(a), y(b), z(c) {}
    D3(const V3& v) : x(v.x), y(v.y), z(v.z) {}
    V3 f() const { return {float(x), float(y), float(z)}; }
};
inline D3 operator+(D3 a, D3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline D3 operator-(D3 a, D3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline D3 operator*(D3 a, double k) { return {a.x * k, a.y * k, a.z * k}; }
inline double dot(D3 a, D3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline D3 cross(D3 a, D3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline double length(D3 a) { return std::sqrt(dot(a, a)); }
inline D3 unit(D3 a) { const double l = length(a); return l > 0 ? a * (1 / l) : D3(0, 0, 1); }
inline float dist2(const V3& a, const V3& b) { const float x = a.x - b.x, y = a.y - b.y, z = a.z - b.z; return x * x + y * y + z * z; }
// Two directions that are perpendicular to n and to each other. a x b = n.
inline void frame(D3 n, D3& a, D3& b) {
    a = unit(cross(std::fabs(n.z) < 0.9 ? D3(0, 0, 1) : D3(1, 0, 0), n));
    b = cross(n, a);
}
// p -> m * p + t. m contains rows.
struct Affine {
    D3 m[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}, t;
    D3 operator()(D3 p) const { return D3(dot(m[0], p), dot(m[1], p), dot(m[2], p)) + t; }
};
// The opposite movement: for equal scale k, the inverse matrix is the transposed matrix divided by k squared.
inline Affine inverse(const Affine& a) {
    const double k = 1 / dot(a.m[0], a.m[0]);
    Affine o;
    o.m[0] = D3(a.m[0].x, a.m[1].x, a.m[2].x) * k;
    o.m[1] = D3(a.m[0].y, a.m[1].y, a.m[2].y) * k;
    o.m[2] = D3(a.m[0].z, a.m[1].z, a.m[2].z) * k;
    o.t = D3(dot(o.m[0], a.t), dot(o.m[1], a.t), dot(o.m[2], a.t)) * -1;
    return o;
}
// First b, then a.
inline Affine operator*(const Affine& a, const Affine& b) {
    Affine o;
    for (int i = 0; i < 3; ++i) o.m[i] = b.m[0] * a.m[i].x + b.m[1] * a.m[i].y + b.m[2] * a.m[i].z;
    o.t = a(b.t);
    return o;
}
// Mean and spread of a group of points.
struct Moments {
    double n = 0, xx = 0, xy = 0, xz = 0, yy = 0, yz = 0, zz = 0;
    D3 sum;
    void add(D3 p, double w = 1) {
        n += w; sum = sum + p * w;
        xx += w * p.x * p.x; xy += w * p.x * p.y; xz += w * p.x * p.z; yy += w * p.y * p.y; yz += w * p.y * p.z; zz += w * p.z * p.z;
    }
    void add(const Moments& o) { n += o.n; sum = sum + o.sum; xx += o.xx; xy += o.xy; xz += o.xz; yy += o.yy; yz += o.yz; zz += o.zz; }
    D3 mean() const { return sum * (1 / n); }
    // Directions in order of the spread: the smallest first. For a flat group, axis[0] is the normal.
    void axes(D3 axis[3], double value[3], bool central = true) const;
};
}
