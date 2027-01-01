// SPDX-License-Identifier: LGPL-2.1-or-later
// The brightness of a photo, and the data of its file.
#include "photo.h"
#include <algorithm>
namespace occuphoto {
Gray gray(const Photo& p) {
    if (p.w < 16 || p.h < 16 || p.rgba.size() != size_t(p.w) * size_t(p.h) * 4) throw Error("The picture is too small");
    Gray g{p.w, p.h, std::vector<float>(size_t(p.w) * size_t(p.h))};
    for (size_t i = 0; i < g.v.size(); ++i) {   // A transparent pixel is white.
        const uint8_t* c = &p.rgba[i * 4]; const float a = float(c[3]) / 255.f;
        g.v[i] = (0.299f * float(c[0]) + 0.587f * float(c[1]) + 0.114f * float(c[2])) * a + 255.f * (1 - a);
    }
    return g;
}
float Gray::sample(P2 p) const {
    const double x = std::clamp(p.x - 0.5, 0.0, w - 1.0), y = std::clamp(p.y - 0.5, 0.0, h - 1.0);
    const int i = std::min(int(x), w - 2), j = std::min(int(y), h - 2); const float s = float(x - i), t = float(y - j);
    const float* q = &v[size_t(j) * size_t(w) + size_t(i)];
    return (q[0] * (1 - s) + q[1] * s) * (1 - t) + (q[w] * (1 - s) + q[w + 1] * s) * t;
}
Gray blur(const Gray& g, double sigma) {
    const int r = std::max(1, int(std::ceil(sigma * 3))); std::vector<float> k(size_t(2 * r + 1)); float sum = 0;
    for (int i = -r; i <= r; ++i) sum += k[size_t(i + r)] = float(std::exp(-i * i / (2 * sigma * sigma)));
    for (float& q : k) q /= sum;
    Gray t{g.w, g.h, std::vector<float>(g.v.size())}, o = t;
    for (int y = 0; y < g.h; ++y) {
        const float* in = &g.v[size_t(y) * size_t(g.w)]; float* out = &t.v[size_t(y) * size_t(g.w)];
        for (int x = 0; x < g.w; ++x) {
            float s = 0;
            if (x >= r && x < g.w - r) for (int i = -r; i <= r; ++i) s += k[size_t(i + r)] * in[x + i];
            else for (int i = -r; i <= r; ++i) s += k[size_t(i + r)] * in[std::clamp(x + i, 0, g.w - 1)];
            out[x] = s;
        }
    }
    for (int y = 0; y < g.h; ++y) {         // One line after the other, so the processor reads the memory in sequence.
        float* out = &o.v[size_t(y) * size_t(g.w)];
        for (int i = -r; i <= r; ++i) { const float f = k[size_t(i + r)]; const float* in = &t.v[size_t(std::clamp(y + i, 0, g.h - 1)) * size_t(g.w)]; for (int x = 0; x < g.w; ++x) out[x] += f * in[x]; }
    }
    return o;
}
Gray half(const Gray& g) {
    Gray o{g.w / 2, g.h / 2, {}}; o.v.resize(size_t(o.w) * size_t(o.h));
    for (int y = 0; y < o.h; ++y) for (int x = 0; x < o.w; ++x) o.v[size_t(y) * size_t(o.w) + size_t(x)] = (g.at(2 * x, 2 * y) + g.at(2 * x + 1, 2 * y) + g.at(2 * x, 2 * y + 1) + g.at(2 * x + 1, 2 * y + 1)) * 0.25f;
    return o;
}
// The file is a list of parts. The part 0xE1 with "Exif" has a small TIFF file.
struct Facts { uint32_t focal = 0, direction = 0; };
static Facts factsOf(const uint8_t* f, size_t n) {
    if (n < 4 || f[0] != 0xFF || f[1] != 0xD8) return {};
    for (size_t i = 2; i + 4 <= n && f[i] == 0xFF;) {
        const uint8_t kind = f[i + 1]; const size_t len = size_t(f[i + 2]) << 8 | f[i + 3];
        if (kind == 0xDA || len < 2 || i + 2 + len > n) return {};
        const uint8_t* t = f + i + 10;
        if (kind == 0xE1 && len >= 16 && std::equal(f + i + 4, f + i + 10, "Exif\0")) {
            const size_t m = len - 8; const bool small = t[0] == 'I';   // The sequence of the bytes in a number
            const auto two = [&](size_t a) -> uint32_t { if (a + 2 > m) return 0; return small ? t[a] | t[a + 1] << 8 : t[a] << 8 | t[a + 1]; };
            const auto four = [&](size_t a) -> uint32_t { return small ? two(a) | two(a + 2) << 16 : two(a) << 16 | two(a + 2); };
            const auto find = [&](size_t dir, uint32_t tag) -> size_t {
                for (uint32_t k = 0, c = two(dir); k < c; ++k) { const size_t e = dir + 2 + size_t(k) * 12; if (e + 12 > m) return 0; if (two(e) == tag) return e; }
                return 0;
            };
            const size_t sub = find(four(4), 0x8769), e = sub ? find(four(sub + 8), 0xA405) : 0, d = find(four(4), 0x112);
            return {e ? two(e + 8) : 0, d ? two(d + 8) : 0};
        }
        i += 2 + len;
    }
    return {};
}
double focalOf(const uint8_t* f, size_t n) { const uint32_t mm = factsOf(f, n).focal; return mm >= 5 && mm <= 2000 ? mm : 0; }
int directionOf(const uint8_t* f, size_t n) { const uint32_t d = factsOf(f, n).direction; return d >= 1 && d <= 8 ? int(d) : 1; }
}
