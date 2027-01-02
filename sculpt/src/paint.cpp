// SPDX-License-Identifier: LGPL-2.1-or-later
// The colors of the surface. The user paints them. They follow the surface when it changes.
#include "box.h"
#include "paint.h"
#include <array>
#include <cstring>
namespace occuclay {
void Clay::putTint(Key k, TintPtr s) {
    if (s) { const uint8_t* p = s->v[0]; if (std::all_of(p, p + sizeof s->v, [](uint8_t v) { return v == 0; })) s = nullptr; }
    const auto it = tints.find(k); const TintPtr old = it == tints.end() ? nullptr : it->second;
    if (old == s || (old && s && !std::memcmp(old->v, s->v, sizeof s->v))) return;
    const I3 c = cellOf(k); for (int i = 0; i < 27; ++i) dirty_.insert(keyOf(c.x + i % 3 - 1, c.y + i / 3 % 3 - 1, c.z + i / 9 - 1));
    if (!packs_.empty()) unsaved_.insert(keyOf(c.x >> 4, c.y >> 4, c.z >> 4));
    if (stepping_) now_.tints.emplace(k, old);   // Only the first value stays.
    if (drawing_) tint_base_.emplace(k, old);
    if (s) tints[k] = std::move(s); else tints.erase(it);
}

// The colors after a change of the surface. flow: the new surface gets the color beside it. If not, it has no color.
void Clay::follow(bool flow) {
    if (moved_.empty()) return;
    if (tints.empty()) { moved_.clear(); return; }
    std::vector<Key> keys;
    for (auto& e : moved_) { const I3 c = cellOf(e.first); for (int i = 0; i < 27; ++i) if (tints.count(keyOf(c.x + i % 3 - 1, c.y + i / 3 % 3 - 1, c.z + i / 9 - 1))) { keys.push_back(e.first); break; } }
    settle(keys, flow ? 3 : 0, [&] { return [ink = Ink(moved_, tints, &blocks)](I3 p, float* c) mutable { return ink.get(p.x, p.y, p.z, c); }; });
    moved_.clear();
}

// New clay from "shape" gets the color "ink". start: the values before. The result is never harder at its border, because it uses the colors before the stroke.
void Clay::tintShape(const Box& b, const Dense& start, const Dense& shape, const Dense& safe, bool add) {
    if (tints.empty() && !stroke_.ink[3]) { moved_.clear(); return; }
    std::vector<Key> keys; const I3 e = b.hi();
    for (int z = floorDiv(b.lo.z); z <= floorDiv(e.z - 1); ++z) for (int y = floorDiv(b.lo.y); y <= floorDiv(e.y - 1); ++y) for (int x = floorDiv(b.lo.x); x <= floorDiv(e.x - 1); ++x) if (blocks.count(keyOf(x, y, z)) || tints.count(keyOf(x, y, z))) keys.push_back(keyOf(x, y, z));
    settle(keys, 0, [&] { return [&, was = Ink(base_, tint_base_, &blocks, &tints), now = Ink(moved_, tints, &blocks)](I3 p, float* c) mutable {
        const int x = p.x - b.lo.x, y = p.y - b.lo.y, z = p.z - b.lo.z; if (x < 0 || y < 0 || z < 0 || x >= b.n.x || y >= b.n.y || z >= b.n.z) return now.get(p.x, p.y, p.z, c);
        if (!was.get(p.x, p.y, p.z, c)) std::fill(c, c + 4, 0.f);
        if (!add) return true;
        const size_t i = (size_t(z) * size_t(b.n.y) + size_t(y)) * size_t(b.n.x) + size_t(x); mix(c, stroke_.ink, std::clamp(0.5f + (start[i] - shape[i]) / 2, 0.f, 1.f) * (safe.empty() ? 1 : 1 - safe[i])); return true;
    }; });
    moved_.clear();
}

// After a change of the grid, or of the full shape. back() gives the old position.
void Clay::carry(const Blocks& old, const Tints& colors, const std::vector<Key>& edge, const std::function<V3(V3)>& back) {
    if (!colors.empty()) settle(edge, 3, [&] { return [&, ink = Ink(old, colors)](I3 p, float* c) mutable { return ink.line(back({float(p.x), float(p.y), float(p.z)}), c); }; });
    moved_.clear();
}

std::vector<Key> Clay::blocksIn(V3 lo, V3 hi) const {   // With a surface. Grid steps
    std::vector<Key> keys; const auto block = [](float v) { return floorDiv(int(std::floor(v))); }; const I3 a{block(lo.x), block(lo.y), block(lo.z)}, e{block(hi.x), block(hi.y), block(hi.z)};
    for (auto& b : blocks) { const I3 c = cellOf(b.first); if (b.second != full() && c.x >= a.x && c.y >= a.y && c.z >= a.z && c.x <= e.x && c.y <= e.y && c.z <= e.z) keys.push_back(b.first); }
    return keys;
}

// The brush "Paint". cover_ has the largest effect of the brush at each position, so the color does not become stronger while the hand stays.
void Clay::color(const Pose& from, const Pose& to) {
    for (const Copy& copy : copies_) {
        const Pose p = at(copy, from), q = at(copy, to); const V3 way = q.at - p.at; const float l = way.dot(way), r = std::max(p.radius, q.radius); if (std::sqrt(l) > 8000) continue;   // A jump of the position
        const V3 lo{std::min(p.at.x, q.at.x) - r, std::min(p.at.y, q.at.y) - r, std::min(p.at.z, q.at.z) - r}, hi{std::max(p.at.x, q.at.x) + r, std::max(p.at.y, q.at.y) + r, std::max(p.at.z, q.at.z) + r};
        const std::vector<Key> keys = blocksIn(lo, hi); std::vector<Cover*> cover; for (Key k : keys) { const auto i = cover_.emplace(k, Cover{}); cover.push_back(&i.first->second); }
        pool.run(int(keys.size()), [&](int n) {
            const I3 c = cellOf(keys[size_t(n)]); Cover& s = *cover[size_t(n)];
            for (int i = 0; i < kTint * kTint * kTint; ++i) {
                const V3 v = V3{float(c.x * kN + 2 * (i % kTint)), float(c.y * kN + 2 * (i / kTint % kTint)), float(c.z * kN + 2 * (i / (kTint * kTint)))} - p.at; const float t = l > 0 ? std::clamp(v.dot(way) / l, 0.f, 1.f) : 1;
                const float far = (v - way * t).length() / (p.radius + (q.radius - p.radius) * t); if (far >= 1) continue;
                const float w = std::min(1.f, (1 - far) / 0.3f); s[size_t(i)] = std::max(s[size_t(i)], uint8_t(255 * w * w * (3 - 2 * w) + 0.5f));
            }
        });
        const Rgba ink = stroke_.reverse ? Rgba{} : stroke_.ink;
        settle(keys, 0, [&] { return [&, was = Ink(blocks, tint_base_, nullptr, &tints)](I3 g, float* c) mutable {
            if (!was.get(g.x, g.y, g.z, c)) return false;
            const auto i = cover_.find(keyOf(floorDiv(g.x), floorDiv(g.y), floorDiv(g.z))); float w = i == cover_.end() ? 0 : float(i->second[size_t(((g.z & 15) >> 1) * kTint * kTint + ((g.y & 15) >> 1) * kTint + ((g.x & 15) >> 1))]) / 255.f;
            if (w > 0 && !mask.empty()) w *= 1 - shadeAt({float(g.x), float(g.y), float(g.z)});
            if (w > 0) mix(c, ink, w);
            return true;
        }; });
    }
}

// The brush "Soften colors"
void Clay::blendColors(const Pose& p, float amount) {
    if (tints.empty()) return;
    const float r = p.radius, s = std::min(1.f, amount * 20); const int far = std::clamp(int(r / 8), 1, 4) * 2;
    for (const Pose& q : all(p)) settle(blocksIn(q.at - V3{r, r, r}, q.at + V3{r, r, r}), 0, [&] { return [&, q, ink = Ink(blocks, tints)](I3 g, float* c) mutable {
        if (!ink.get(g.x, g.y, g.z, c)) return false;
        const V3 at{float(g.x), float(g.y), float(g.z)}, v = at - q.at; float w = std::min(1.f, 2 * fall(v.dot(v) / (r * r))) * s; if (w <= 0) return true;
        if (!mask.empty()) w *= 1 - shadeAt(at);
        float sum[4] = {c[0], c[1], c[2], c[3]}, e[4]; int n = 1;
        for (int a = 0; a < 27; ++a) if (a != 13 && ink.get(g.x + (a % 3 - 1) * far, g.y + (a / 3 % 3 - 1) * far, g.z + (a / 9 - 1) * far, e)) { ++n; for (int i = 0; i < 4; ++i) sum[i] += e[i]; }
        for (int i = 0; i < 4; ++i) { const float d = (sum[i] / float(n) - c[i]) * w; c[i] += std::fabs(d) < 0.5f && std::fabs(sum[i] / float(n) - c[i]) > 1 ? (d < 0 ? -0.5f : 0.5f) : d; }   // A very small change must not go away when the value becomes a whole number.
        return true;
    }; });
}

void Clay::paintAll(const Rgba& to) {
    if (drawing_) end();
    startStep();
    std::vector<Key> keys; for (auto& b : blocks) if (b.second != full()) keys.push_back(b.first);
    settle(keys, 0, [&] { return [&, ink = Ink(blocks, tints)](I3 g, float* c) mutable { if (!ink.get(g.x, g.y, g.z, c)) return false; mix(c, to, mask.empty() ? 1 : 1 - shadeAt({float(g.x), float(g.y), float(g.z)})); return true; }; });
    endStep();
}

Rgba Clay::colorAt(V3 p) const {
    float c[4]; Ink ink(blocks, tints); if (tints.empty() || !ink.line(grid(p), c)) return {};
    return plain(c);
}
Rgba plain(const float c[4]) {
    Rgba o{}; const float a = c[3] / 255.f; if (a < 0.002f) return o;
    for (size_t i = 0; i < 3; ++i) o[i] = uint8_t(std::clamp(c[i] / a + 0.5f, 0.f, 255.f));
    o[3] = uint8_t(std::min(255.f, c[3] + 0.5f)); return o;
}
std::vector<Rgba> Clay::colors(const std::vector<V3>& at) const {
    std::vector<Rgba> o; if (tints.empty() || at.empty()) return o;
    o.resize(at.size()); Ink ink(blocks, tints); bool any = false; float c[4];
    for (size_t i = 0; i < at.size(); ++i) if (ink.line(grid(at[i]), c)) { o[i] = plain(c); any |= o[i][3] != 0; }
    if (!any) o.clear();
    return o;
}
}
