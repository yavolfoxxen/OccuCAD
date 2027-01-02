// SPDX-License-Identifier: LGPL-2.1-or-later
// The mask protects an area of the surface. The user paints it, and the brushes then do not change this area.
#include "clay.h"
#include "reader.h"
#include <algorithm>
#include <cstring>
namespace occuclay {
namespace {
constexpr int kCell = 4;                         // Grid steps of a cell in guard()
const ShadePtr& covered() { static const ShadePtr p = [] { auto s = std::make_shared<Shade>(); std::memset(s->v, 255, sizeof s->v); return s; }(); return p; }
}

void Clay::putShade(Key k, ShadePtr s) {
    if (s && std::all_of(std::begin(s->v), std::end(s->v), [](uint8_t v) { return v == 0; })) s = nullptr;
    const auto it = mask.find(k); const ShadePtr old = it == mask.end() ? nullptr : it->second;
    if (old == s || (old && s && !std::memcmp(old->v, s->v, sizeof s->v))) return;
    const I3 c = cellOf(k); for (int i = 0; i < 27; ++i) dirty_.insert(keyOf(c.x + i % 3 - 1, c.y + i / 3 % 3 - 1, c.z + i / 9 - 1));
    if (!packs_.empty()) unsaved_.insert(keyOf(c.x >> 4, c.y >> 4, c.z >> 4));
    if (stepping_) now_.shades.emplace(k, old);  // Only the first value stays.
    if (s) mask[k] = std::move(s); else mask.erase(it);
}

std::vector<Key> Clay::besideMask(const std::vector<Key>& keys) const {
    std::vector<Key> o; if (mask.empty()) return o;
    for (Key k : keys) { const I3 c = cellOf(k); for (int i = 0; i < 27; ++i) if (mask.count(keyOf(c.x + i % 3 - 1, c.y + i / 3 % 3 - 1, c.z + i / 9 - 1))) { o.push_back(k); break; } }
    return o;
}

// The brush with the function "Mask". It has full protection to 0.7 of its radius, and then a soft border.
void Clay::paint(const Pose& a, const Pose& b) {
    const auto side = [&](const Pose& p, const Pose& q) {
        const V3 way = q.at - p.at; const float l = way.dot(way), r = std::max(p.radius, q.radius);
        const auto low = [&](float x, float y) { return floorDiv(int(std::floor(std::min(x, y) - r))); }; const auto high = [&](float x, float y) { return floorDiv(int(std::ceil(std::max(x, y) + r))); };
        if (std::sqrt(l) > 8000) return;         // A jump of the position
        std::vector<Key> keys;
        for (auto& e : blocks) { const I3 c = cellOf(e.first); if (e.second != full() && c.x >= low(p.at.x, q.at.x) && c.x <= high(p.at.x, q.at.x) && c.y >= low(p.at.y, q.at.y) && c.y <= high(p.at.y, q.at.y) && c.z >= low(p.at.z, q.at.z) && c.z <= high(p.at.z, q.at.z)) keys.push_back(e.first); }
        std::vector<ShadePtr> made(keys.size());
        pool.run(int(keys.size()), [&](int i) {
            const I3 c = cellOf(keys[size_t(i)]); const auto it = mask.find(keys[size_t(i)]); auto s = std::make_shared<Shade>(); bool changed = false;
            if (it != mask.end()) *s = *it->second; else std::memset(s->v, 0, sizeof s->v);
            for (int j = 0; j < kN * kNN; ++j) {
                const V3 v = V3{float(c.x * kN + j % kN), float(c.y * kN + j / kN % kN), float(c.z * kN + j / kNN)} - p.at; const float t = l > 0 ? std::clamp(v.dot(way) / l, 0.f, 1.f) : 1;
                const float far = (v - way * t).length() / (p.radius + (q.radius - p.radius) * t); if (far >= 1) continue;
                const float w = std::min(1.f, (1 - far) / 0.3f), e = w * w * (3 - 2 * w); const uint8_t n = uint8_t(255 * (stroke_.reverse ? 1 - e : e) + 0.5f), u = stroke_.reverse ? std::min(s->v[j], n) : std::max(s->v[j], n);
                changed |= u != s->v[j]; s->v[j] = u;
            }
            if (changed) made[size_t(i)] = s;
        });
        for (size_t i = 0; i < keys.size(); ++i) if (made[i]) putShade(keys[i], made[i]);
    };
    for (const Copy& c : copies_) side(at(c, a), at(c, b));
}

// The mask is only near the surface. A large brush also changes values that are far from it. There, the protection is the same as
// at the nearest surface. This uses cells of 4 steps, because a soft border does not need more.
Dense Clay::guard(const Blocks& from, const Box& b, Pool* p) const {
    if (mask.empty()) return {};
    const int pad = 2 * kCell; const I3 n{(b.n.x + 2 * pad + kCell - 1) / kCell, (b.n.y + 2 * pad + kCell - 1) / kCell, (b.n.z + 2 * pad + kCell - 1) / kCell};
    const Box all{{b.lo.x - pad, b.lo.y - pad, b.lo.z - pad}, {n.x * kCell, n.y * kCell, n.z * kCell}}; const I3 e = all.hi();
    Dense m; bool any = false;
    for (int z = floorDiv(all.lo.z); z <= floorDiv(e.z - 1); ++z) for (int y = floorDiv(all.lo.y); y <= floorDiv(e.y - 1); ++y) for (int x = floorDiv(all.lo.x); x <= floorDiv(e.x - 1); ++x) {
        const auto it = mask.find(keyOf(x, y, z)); if (it == mask.end()) continue;
        if (!any) { m.assign(all.size(), 0); any = true; }
        for (int k = std::max(all.lo.z, z * kN); k < std::min(e.z, (z + 1) * kN); ++k) for (int j = std::max(all.lo.y, y * kN); j < std::min(e.y, (y + 1) * kN); ++j) for (int i = std::max(all.lo.x, x * kN); i < std::min(e.x, (x + 1) * kN); ++i)
            m[(size_t(k - all.lo.z) * size_t(all.n.y) + size_t(j - all.lo.y)) * size_t(all.n.x) + size_t(i - all.lo.x)] = float(it->second->v[(k & 15) * kNN + (j & 15) * kN + (i & 15)]) * (1 / 255.f);
    }
    if (!any) return {};
    Dense f; read(from, all, f);
    const int cells = n.x * n.y * n.z; std::vector<float> sum(size_t(cells), 0), count(size_t(cells), 0); std::vector<int> source(size_t(cells), -1);
    for (int z = 0, i = 0; z < all.n.z; ++z) for (int y = 0; y < all.n.y; ++y) { const int row = (z / kCell * n.y + y / kCell) * n.x; for (int x = 0; x < all.n.x; ++x, ++i) if (std::fabs(f[size_t(i)]) < 1) { const size_t c = size_t(row + x / kCell); sum[c] += m[size_t(i)]; count[c] += 1; } }
    for (int i = 0; i < cells; ++i) if (count[size_t(i)] > 0) { sum[size_t(i)] /= count[size_t(i)]; source[size_t(i)] = i; }
    // The nearest cell with a surface: one round forward and one round back through all cells
    const auto distance = [&](int a, int c) { const int x = a % n.x - c % n.x, y = a / n.x % n.y - c / n.x % n.y, z = a / (n.x * n.y) - c / (n.x * n.y); return x * x + y * y + z * z; };
    for (int way : {1, -1}) for (int q = 0; q < cells; ++q) {
        const int i = way > 0 ? q : cells - 1 - q, x = i % n.x, y = i / n.x % n.y, z = i / (n.x * n.y); int& s = source[size_t(i)]; int best = s < 0 ? 1 << 30 : distance(i, s); if (best == 0) continue;
        for (int k = 0; k < 13; ++k) {           // Half of the 26 cells around this one
            const int a = k < 9 ? x + (k % 3 - 1) : k < 12 ? x + (k - 10) : x - way, d = k < 9 ? y + (k / 3 - 1) : k < 12 ? y - way : y, g = k < 9 ? z - way : z;
            if (a < 0 || d < 0 || g < 0 || a >= n.x || d >= n.y || g >= n.z) continue;
            const int o = source[size_t((g * n.y + d) * n.x + a)]; if (o < 0) continue;
            if (const int far = distance(i, o); far < best) { best = far; s = o; }
        }
    }
    std::vector<float> near(size_t(cells), 0); for (int i = 0; i < cells; ++i) if (source[size_t(i)] >= 0) near[size_t(i)] = sum[size_t(source[size_t(i)])];
    Dense out(b.size());
    const auto slice = [&](int z) {
        const auto split = [](int a, int& i, float& t) { const float g = (float(a + pad) - 1.5f) / kCell; i = int(std::floor(g)); t = g - float(i); };   // pad makes sure that there are cells on all sides.
        int k; float w; split(z, k, w); size_t i = size_t(z) * size_t(b.n.x) * size_t(b.n.y);
        for (int y = 0; y < b.n.y; ++y) { int j; float v; split(y, j, v); for (int x = 0; x < b.n.x; ++x, ++i) {
            int h; float u; split(x, h, u); const float* q = &near[size_t((k * n.y + j) * n.x + h)]; const int sy = n.x, sz = n.x * n.y;
            const auto row = [&](const float* r) { return r[0] * (1 - u) + r[1] * u; };
            const float far = (row(q) * (1 - v) + row(q + sy) * v) * (1 - w) + (row(q + sz) * (1 - v) + row(q + sz + sy) * v) * w;
            out[i] = std::min(1.f, std::max(far, m[(size_t(z + pad) * size_t(all.n.y) + size_t(y + pad)) * size_t(all.n.x) + size_t(x + pad)]));
        } }
    };
    if (p) p->run(b.n.z, slice); else for (int z = 0; z < b.n.z; ++z) slice(z);
    return out;
}

void Clay::clearMask() { if (drawing_) end(); startStep(); for (auto& [k, s] : Shades(mask)) putShade(k, nullptr); endStep(); }
void Clay::invertMask() {
    if (drawing_) end();
    startStep();
    for (auto& [k, s] : Shades(mask)) if (const auto b = blocks.find(k); b == blocks.end() || b->second == full()) putShade(k, nullptr);
    for (auto& b : blocks) if (b.second != full()) {
        const auto it = mask.find(b.first); if (it == mask.end()) { putShade(b.first, covered()); continue; }
        auto s = std::make_shared<Shade>(); for (int i = 0; i < kN * kNN; ++i) s->v[i] = uint8_t(255 - it->second->v[i]); putShade(b.first, s);
    }
    endStep();
}
void Clay::growMask(int steps) { spread(std::abs(std::clamp(steps, -32, 32)), steps > 0 ? 1 : -1); }
void Clay::softMask(int steps) { spread(std::clamp(steps, 1, 32), 0); }
// way: 1 gives each value the largest one beside it, -1 the smallest one, and 0 the mean value.
void Clay::spread(int steps, int way) {
    if (drawing_) end();
    startStep();
    std::vector<Key> keys; for (auto& b : blocks) if (b.second != full()) keys.push_back(b.first);
    for (int n = 0; n < steps; ++n) {
        std::vector<std::pair<bool, ShadePtr>> made(keys.size());
        pool.run(int(keys.size()), [&](int i) {
            const I3 c = cellOf(keys[size_t(i)]); const Shade* near[7]; bool there[7]; static const int by[7][3] = {{0, 0, 0}, {-1, 0, 0}, {1, 0, 0}, {0, -1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1}}; bool any = false;
            for (int k = 0; k < 7; ++k) {       // Only blocks with a surface have a mask. The others have no value, and that is not "free".
                const Key q = keyOf(c.x + by[k][0], c.y + by[k][1], c.z + by[k][2]); const auto it = mask.find(q); near[k] = it == mask.end() ? nullptr : it->second.get(); any |= near[k] != nullptr;
                const auto b = blocks.find(q); there[k] = b != blocks.end() && b->second != full();
            }
            if (!any) return;
            auto s = std::make_shared<Shade>();
            for (int j = 0; j < kN * kNN; ++j) {
                const int p[3] = {j % kN, j / kN % kN, j / kNN}, stride[3] = {1, kN, kNN}; const int own = near[0] ? near[0]->v[j] : 0; int v = own, sum = 2 * own, count = 2;
                const auto add = [&](int k, int o) { if (!there[k]) return; const int a = near[k] ? near[k]->v[o] : 0; v = way > 0 ? std::max(v, a) : std::min(v, a); sum += a; ++count; };
                for (int a = 0; a < 3; ++a) { if (p[a] > 0) add(0, j - stride[a]); else add(1 + 2 * a, j + (kN - 1) * stride[a]); if (p[a] < kN - 1) add(0, j + stride[a]); else add(2 + 2 * a, j - (kN - 1) * stride[a]); }
                s->v[j] = uint8_t(way ? v : (sum + count / 2) / count);
            }
            made[size_t(i)] = {true, s};
        });
        for (size_t i = 0; i < keys.size(); ++i) if (made[i].first) putShade(keys[i], made[i].second);
    }
    endStep();
}
}
