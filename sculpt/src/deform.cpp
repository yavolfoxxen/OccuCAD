// SPDX-License-Identifier: LGPL-2.1-or-later
// Functions that move large parts of the clay: pose, bend, twist, taper, stretch. Also: divide, and a shell from the mask.
#include "box.h"
#include "change.h"
#include "reader.h"
#include <algorithm>
#include <cstring>
#include <map>
namespace occuclay {
namespace {
constexpr size_t kMostPose = 3000000;            // Triangles. With more, the calculation needs too much memory and time.
int blockOf(float v) { return int(std::floor(v / kN)); }
// A part of a movement, as on a screw: a turn around an axis, and a movement along it. Thus a joint does not become thin.
struct Screw {
    V3 axis, centre, along; float angle = 0;
    Screw(const M3& t, V3 shift) {
        V3 v{t.y.z - t.z.y, t.z.x - t.x.z, t.x.y - t.y.x}; const float s = v.length() / 2, c = (t.x.x + t.y.y + t.z.z - 1) / 2; angle = std::atan2(s, c);
        if (s < 1e-3f && c < 0) {                // Half a turn
            const float x = std::sqrt(std::max(0.f, (t.x.x + 1) / 2)), y = std::sqrt(std::max(0.f, (t.y.y + 1) / 2)), z = std::sqrt(std::max(0.f, (t.z.z + 1) / 2));
            v = x >= y && x >= z ? V3{x, t.x.y / (2 * x), t.x.z / (2 * x)} : y >= z ? V3{t.x.y / (2 * y), y, t.y.z / (2 * y)} : V3{t.x.z / (2 * z), t.y.z / (2 * z), z};
        }
        if (angle < 0.01f) { angle = 0; along = shift; return; }
        axis = v * (1 / v.length()); along = axis * shift.dot(axis); const V3 flat = shift - along;
        centre = (flat + axis.cross(flat) * (1 / std::tan(angle / 2))) * 0.5f;
    }
    V3 operator()(V3 p, float part) const {
        if (angle == 0) return p + along * part;
        const V3 q = p - centre; const float a = angle * part, s = std::sin(a), c = std::cos(a);
        return centre + q * c + axis.cross(q) * s + axis * (axis.dot(q) * (1 - c)) + along * part;
    }
};
}

float Clay::shadeAt(V3 g) const {
    const int x = int(std::floor(g.x)), y = int(std::floor(g.y)), z = int(std::floor(g.z)); float sum = 0;
    for (int j = 0; j < 8; ++j) {
        const int a = x + (j & 1), b = y + (j >> 1 & 1), c = z + (j >> 2); const auto it = mask.find(keyOf(floorDiv(a), floorDiv(b), floorDiv(c))); if (it == mask.end()) continue;
        sum += float(it->second->v[(c & 15) * kNN + (b & 15) * kN + (a & 15)]) * (j & 1 ? g.x - float(x) : 1 - g.x + float(x)) * (j >> 1 & 1 ? g.y - float(y) : 1 - g.y + float(y)) * (j >> 2 ? g.z - float(z) : 1 - g.z + float(z));
    }
    return std::min(1.f, sum / 255.f);
}

Mesh Clay::freePart() const {
    Mesh m = mesh(), o; std::vector<char> free(m.pos.size()); std::vector<uint32_t> number(m.pos.size(), ~0u);
    for (size_t i = 0; i < free.size(); ++i) free[i] = shadeAt(grid(m.pos[i])) < 0.5f;
    for (size_t i = 0; i < m.tri.size(); i += 3) {
        if (!free[m.tri[i]] || !free[m.tri[i + 1]] || !free[m.tri[i + 2]]) continue;
        for (size_t k = i; k < i + 3; ++k) { uint32_t& n = number[m.tri[k]]; if (n == ~0u) { n = uint32_t(o.pos.size()); o.pos.push_back(m.pos[m.tri[k]]); o.normal.push_back(m.normal[m.tri[k]]); } o.tri.push_back(n); }
    }
    return o;
}

// The triangles of the surface move, and the grid gets new distances near all triangles that moved.
void Clay::pose(const M3& turn, V3 shift) {
    if (!std::isfinite(shift.x + shift.y + shift.z + turn.x.x + turn.y.y + turn.z.z)) throw Error("The position is not correct.");
    if (mask.empty()) throw Error("Paint a mask on the clay that must stay.");
    change([&] {
        const Mesh m = mesh(); if (m.tri.size() / 3 > kMostPose) throw Error("The clay is too fine for this function. Select \"Less fine clay\".");
        const Screw move(turn, shift); std::vector<V3> now(m.pos.size()); std::vector<char> moves(m.pos.size()); bool any = false;
        V3 lo{1e30f, 1e30f, 1e30f}, hi{-1e30f, -1e30f, -1e30f};
        for (size_t i = 0; i < now.size(); ++i) {
            const V3 was = grid(m.pos[i]); const float w = 1 - shadeAt(was); now[i] = was; if (w < 0.004f) continue;
            now[i] = grid(move(m.pos[i], w)); moves[i] = 1; any = true;
            for (V3 p : {was, now[i]}) { lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)}; hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)}; }
        }
        if (!any) throw Error("The mask protects all of the clay.");
        std::vector<V3> corners; corners.reserve(m.tri.size()); for (uint32_t t : m.tri) corners.push_back(now[t]);
        const Voxels v(corners, true); progress = 0.3f; if (stop) throw Error("The user stopped the command.");
        std::unordered_set<Key, KeyHash> near;   // The blocks near a triangle that moved. The others keep their values if they are still correct.
        for (size_t i = 0; i < m.tri.size(); i += 3) if (moves[m.tri[i]] || moves[m.tri[i + 1]] || moves[m.tri[i + 2]]) for (bool old : {true, false}) {
            V3 a{1e30f, 1e30f, 1e30f}, b{-1e30f, -1e30f, -1e30f};
            for (size_t k = i; k < i + 3; ++k) { const V3 p = old ? grid(m.pos[m.tri[k]]) : now[m.tri[k]]; a = {std::min(a.x, p.x), std::min(a.y, p.y), std::min(a.z, p.z)}; b = {std::max(b.x, p.x), std::max(b.y, p.y), std::max(b.z, p.z)}; }
            for (int z = blockOf(a.z - kBand); z <= blockOf(b.z + kBand); ++z) for (int y = blockOf(a.y - kBand); y <= blockOf(b.y + kBand); ++y) for (int x = blockOf(a.x - kBand); x <= blockOf(b.x + kBand); ++x) near.insert(keyOf(x, y, z));
        }
        const I3 a{blockOf(lo.x - kBand), blockOf(lo.y - kBand), blockOf(lo.z - kBand)}, e{blockOf(hi.x + kBand), blockOf(hi.y + kBand), blockOf(hi.z + kBand)};
        if (double(e.x - a.x + 1) * (e.y - a.y + 1) * (e.z - a.z + 1) > 1e6) throw Error("The clay is too fine for this function. Select \"Less fine clay\".");
        std::vector<Key> keys; for (int z = a.z; z <= e.z; ++z) for (int y = a.y; y <= e.y; ++y) for (int x = a.x; x <= e.x; ++x) keys.push_back(keyOf(x, y, z));
        const Blocks old = blocks; const Tints colors = tints; std::vector<Key> edge(near.begin(), near.end());
        over(keys, [&](Key k) -> std::pair<bool, BlockPtr> {
            float d[kN * kNN]; v.block(k, d); const auto it = old.find(k); const bool there = it != old.end();
            if (!near.count(k)) {
                bool same = true; for (int i = 0; i < kN * kNN && same; ++i) same = std::fabs(d[i] - (there ? it->second->v[i] * kBack : kBand)) < 0.5f;
                if (same) return {false, nullptr};
            } else if (there && mask.count(k)) { // Protected clay beside the clay that moves keeps its exact values.
                const Shade& s = *mask.find(k)->second; for (int i = 0; i < kN * kNN; ++i) if (const float f = it->second->v[i] * kBack; s.v[i] == 255 && std::fabs(d[i] - f) < 0.7f) d[i] = f;
            }
            BlockPtr b = packed(d); const bool made = b != nullptr; return {there || made, std::move(b)};
        });
        repair(edge);                            // Where two parts of the surface overlap, the distances to the hidden triangles are not correct.
        if (!colors.empty()) {                   // Each corner of the surface brings its color to the grid points around its new position.
            std::unordered_map<Key, std::vector<float>, KeyHash> sum; for (Key k : edge) { const auto b = blocks.find(k); if (b != blocks.end() && b->second != full()) sum[k].assign(5 * kTint * kTint * kTint, 0); }
            Ink ink(old, colors); float c[4];
            for (size_t i = 0; i < now.size(); ++i) {
                if (!ink.line(grid(m.pos[i]), c)) continue;
                const V3 g = now[i] * 0.5f; const int x = int(std::floor(g.x)), y = int(std::floor(g.y)), z = int(std::floor(g.z));
                for (int j = 0; j < 8; ++j) {
                    const int a = x + (j & 1), b = y + (j >> 1 & 1), d = z + (j >> 2); const auto to = sum.find(keyOf(a >> 3, b >> 3, d >> 3)); if (to == sum.end()) continue;
                    const float w = (j & 1 ? g.x - float(x) : 1 - g.x + float(x)) * (j & 2 ? g.y - float(y) : 1 - g.y + float(y)) * (j & 4 ? g.z - float(z) : 1 - g.z + float(z)); float* q = &to->second[size_t(((d & 7) * kTint + (b & 7)) * kTint + (a & 7)) * 5];
                    for (int k = 0; k < 4; ++k) q[k] += w * c[k];
                    q[4] += w;
                }
            }
            settle(edge, 3, [&] { return [&, was = Ink(old, colors)](I3 p, float* o) mutable {
                const auto q = sum.find(keyOf(floorDiv(p.x), floorDiv(p.y), floorDiv(p.z))); if (q == sum.end()) return was.get(p.x, p.y, p.z, o);
                const float* s = &q->second[size_t((((p.z & 15) >> 1) * kTint + ((p.y & 15) >> 1)) * kTint + ((p.x & 15) >> 1)) * 5]; if (s[4] < 0.05f) return false;
                for (int k = 0; k < 4; ++k) o[k] = s[k] / s[4];
                return true;
            }; });
        }
        moved_.clear();
        for (Hole& h : hollow.holes) { const float w = 1 - shadeAt(grid(h.at)); const V3 to = move(h.at + h.into, w); h.at = move(h.at, w); h.into = to - h.at; }
    });
}

void Clay::deform(Deform how, int axis, float amount) {
    V3 lo, hi; if (!bounds(lo, hi)) throw Error("There is no clay.");
    if (!std::isfinite(amount) || axis < 0 || axis > 2) throw Error("The value is not correct.");
    // The position in the direction of the axis is z here. x and y are the other two.
    const auto in = [axis](V3 p) { return axis == 0 ? V3{p.y, p.z, p.x} : axis == 1 ? V3{p.z, p.x, p.y} : p; }; const auto out = [axis](V3 p) { return axis == 0 ? V3{p.z, p.x, p.y} : axis == 1 ? V3{p.y, p.z, p.x} : p; };
    const V3 mid = (lo + hi) * 0.5f, half = in(hi - lo) * 0.5f; const float length = std::max(1e-6f, 2 * half.z), angle = amount * 3.14159265f / 180;
    if ((how == Deform::Taper || how == Deform::Stretch) && !(amount >= 0.1f && amount <= 10)) throw Error("The factor must be from 0.1 to 10.");
    if (how == Deform::Twist && std::fabs(angle) * std::max(half.x, half.y) > 4 * length) throw Error("The angle is too large for this clay.");
    const float round = how == Deform::Bend ? length / (std::fabs(angle) > 1e-4f ? angle : 1e-4f) : 0;
    if (how == Deform::Bend && (std::fabs(amount) > 350 || std::fabs(round) < half.x * 1.05f)) throw Error("The angle is too large for this clay. Its inner side would fold.");
    const auto wide = [&](float z) { return how == Deform::Taper ? 1 + (amount - 1) * std::clamp((z + half.z) / length, -0.05f, 1.05f) : 1.f; };
    const auto turned = [](V3 p, float a) { const float s = std::sin(a), c = std::cos(a); return V3{c * p.x - s * p.y, s * p.x + c * p.y, p.z}; };
    const auto there = [&](V3 p) {
        V3 q = in(p - mid);
        switch (how) {
            case Deform::Twist: q = turned(q, angle * q.z / length); break;
            case Deform::Taper: { const float k = wide(q.z); q.x *= k; q.y *= k; break; }
            case Deform::Stretch: q.z *= amount; break;
            case Deform::Bend: { const float a = q.z / round, r = round - q.x; q.x = round - r * std::cos(a); q.z = r * std::sin(a); break; }
        }
        return mid + out(q);
    };
    const auto back = [&](V3 p) {
        V3 q = in(p - mid);
        switch (how) {
            case Deform::Twist: q = turned(q, -angle * q.z / length); break;
            case Deform::Taper: { const float k = wide(q.z); q.x /= k; q.y /= k; break; }
            case Deform::Stretch: q.z /= amount; break;
            case Deform::Bend: { const float s = round < 0 ? -1.f : 1.f, a = std::atan2(q.z * s, (round - q.x) * s), r = std::hypot(round - q.x, q.z); q.x = round - r * s; q.z = a * round; break; }
        }
        return mid + out(q);
    };
    const auto old = [&](V3 g) { return grid(back(origin + g * step)); };
    change([&] {
        const Blocks was = blocks; const Shades shades = mask; const Tints colors = tints; std::unordered_set<Key, KeyHash> near; V3 l{1e30f, 1e30f, 1e30f}, h{-1e30f, -1e30f, -1e30f}; size_t edges = 0;
        for (auto& b : was) edges += b.second != full();
        for (auto& [k, b] : was) if (b != full()) {
            const I3 c = cellOf(k); V3 a{1e30f, 1e30f, 1e30f}, e{-1e30f, -1e30f, -1e30f};
            for (int i = 0; i < 27; ++i) { const V3 p = grid(there(origin + V3{(c.x + float(i % 3) / 2) * kN, (c.y + float(i / 3 % 3) / 2) * kN, (c.z + float(i / 9) / 2) * kN} * step)); a = {std::min(a.x, p.x), std::min(a.y, p.y), std::min(a.z, p.z)}; e = {std::max(e.x, p.x), std::max(e.y, p.y), std::max(e.z, p.z)}; }
            l = {std::min(l.x, a.x), std::min(l.y, a.y), std::min(l.z, a.z)}; h = {std::max(h.x, e.x), std::max(h.y, e.y), std::max(h.z, e.z)};
            for (int z = blockOf(a.z - 3); z <= blockOf(e.z + 3); ++z) for (int y = blockOf(a.y - 3); y <= blockOf(e.y + 3); ++y) for (int x = blockOf(a.x - 3); x <= blockOf(e.x + 3); ++x) near.insert(keyOf(x, y, z));
            if (near.size() > std::max(3 * kMostBlocks, 3 * edges)) throw Error("The clay is too large for this resolution. Select \"Less fine clay\".");
        }
        const I3 a{blockOf(l.x), blockOf(l.y), blockOf(l.z)}, e{blockOf(h.x), blockOf(h.y), blockOf(h.z)};
        if (double(e.x - a.x + 1) * (e.y - a.y + 1) * (e.z - a.z + 1) > 2e6) throw Error("The clay is too large for this resolution. Select \"Less fine clay\".");
        std::vector<Key> edge(near.begin(), near.end()), all = edge; for (int z = a.z; z <= e.z; ++z) for (int y = a.y; y <= e.y; ++y) for (int x = a.x; x <= e.x; ++x) if (!near.count(keyOf(x, y, z))) all.push_back(keyOf(x, y, z));
        for (auto& [k, b] : was) put(k, nullptr);
        for (auto& [k, b] : shades) putShade(k, nullptr);
        for (auto& [k, b] : colors) putTint(k, nullptr);
        over(all, [&](Key k) -> std::pair<bool, BlockPtr> {
            const I3 c = cellOf(k); Reader r(was);
            if (!near.count(k)) return r.line(old({(c.x + 0.5f) * kN, (c.y + 0.5f) * kN, (c.z + 0.5f) * kN})) < 0 ? std::pair<bool, BlockPtr>{true, full()} : std::pair<bool, BlockPtr>{false, nullptr};
            constexpr int w = kN + 2, ww = w * w; thread_local Dense v; v.resize(size_t(w * ww)); float d[kN * kNN];
            for (int i = 0; i < w * ww; ++i) v[size_t(i)] = r.smooth(old({float(c.x * kN + i % w - 1), float(c.y * kN + i / w % w - 1), float(c.z * kN + i / ww - 1)}));
            for (int z = 0, i = 0; z < kN; ++z) for (int y = 0; y < kN; ++y) for (int x = 0; x < kN; ++x, ++i) {   // The change of the values for one step gives the correct distance.
                const float* q = &v[size_t((z + 1) * ww + (y + 1) * w + x + 1)]; d[i] = *q; if (std::fabs(*q) > 3) { d[i] = *q < 0 ? -kBand : kBand; continue; }
                const float g = 0.5f * std::sqrt(square(q[1] - q[-1]) + square(q[w] - q[-w]) + square(q[ww] - q[-ww])); d[i] = *q / std::max(0.1f, g);
            }
            return {true, packed(d)};
        });
        repair(edge); carry(shades, edge, old); carry(was, colors, edge, old);
        for (Hole& o : hollow.holes) { const V3 to = there(o.at + o.into); o.at = there(o.at); o.into = to - o.at; o.into = o.into * (1 / std::max(1e-6f, o.into.length())); }
    });
}

void Clay::divide(V3 point, V3 normal, Clay& other) {
    const V3 n = normal * (1 / std::max(1e-9f, normal.length())); V3 lo, hi; if (!bounds(lo, hi)) throw Error("There is no clay.");
    other.clear(); other.step = step; other.origin = origin; other.blocks = blocks; other.mask = mask; other.tints = tints; other.hollow = hollow;
    const auto keep = [&](Hollow& h, float side) { h.holes.erase(std::remove_if(h.holes.begin(), h.holes.end(), [&](const Hole& q) { return (q.at - point).dot(n) * side < 0; }), h.holes.end()); };
    keep(other.hollow, 1); other.cut(point, n * -1.f); other.forget(); other.allChanged(); other.changed();
    const auto none = [](const Clay& c) { V3 a, b; return !c.bounds(a, b); }; if (none(other)) throw Error("The plane does not cut the clay.");
    {   Clay rest(pool.threads()); rest.step = step; rest.origin = origin; rest.blocks = blocks; rest.cut(point, n); if (none(rest)) throw Error("The plane does not cut the clay."); }
    change([&] { keep(hollow, -1); cutAt(point, n); });
}

void Clay::shell(float thickness, Clay& other) const {
    if (mask.empty()) throw Error("Paint a mask on the clay first.");
    if (!(thickness >= 2 * step)) throw Error("The shell is too thin for the grid of the clay. Use finer clay or a thicker shell.");
    const Mesh m = mesh(); if (m.tri.size() / 3 > kMostPose) throw Error("The clay is too fine for this function. Select \"Less fine clay\".");
    std::vector<float> shade(m.pos.size()); for (size_t i = 0; i < shade.size(); ++i) shade[i] = shadeAt(grid(m.pos[i]));
    std::vector<uint32_t> tri; for (size_t i = 0; i < m.tri.size(); i += 3) if (shade[m.tri[i]] + shade[m.tri[i + 1]] + shade[m.tri[i + 2]] > 1.5f) tri.insert(tri.end(), {m.tri[i], m.tri[i + 1], m.tri[i + 2]});
    if (tri.empty()) throw Error("Paint a mask on the clay first.");
    std::unordered_map<Key, int, KeyHash> edges; const auto name = [](uint32_t a, uint32_t b) { return Key(a) << 32 | b; };
    for (size_t i = 0; i < tri.size(); i += 3) for (int k = 0; k < 3; ++k) ++edges[name(tri[i + size_t(k)], tri[i + size_t((k + 1) % 3)])];
    std::vector<std::pair<uint32_t, uint32_t>> border; for (auto& q : edges) { const uint32_t a = uint32_t(q.first >> 32), b = uint32_t(q.first); if (!edges.count(name(b, a))) border.push_back({a, b}); }
    std::sort(border.begin(), border.end());
    std::vector<V3> in = m.pos; for (int round = 0; round < 6; ++round) {   // The border goes along the triangles. This makes it smooth.
        std::map<uint32_t, std::pair<V3, float>> sum; for (auto& [a, b] : border) { auto &p = sum[a], &q = sum[b]; p.first = p.first + in[b]; p.second += 1; q.first = q.first + in[a]; q.second += 1; }
        for (auto& [i, s] : sum) in[i] = in[i] * 0.5f + s.first * (0.5f / s.second);
    }
    std::vector<V3> corners; corners.reserve(tri.size() * 2 + border.size() * 6); const auto top = [&](uint32_t i) { return in[i] + m.normal[i] * thickness; };
    for (size_t i = 0; i < tri.size(); i += 3) { for (size_t k = 0; k < 3; ++k) corners.push_back(top(tri[i + k])); for (size_t k : {0, 2, 1}) corners.push_back(in[tri[i + k]]); }
    for (auto& [a, b] : border) { const V3 p = in[a], q = in[b], r = top(b), s = top(a); corners.insert(corners.end(), {p, q, r, p, r, s}); }
    other.clear(); other.step = step; other.origin = origin; other.put(corners, Join::Add, 0, false, false, true); { std::vector<Key> k; for (auto& b : other.blocks) k.push_back(b.first); other.repair(k); } other.allChanged(); other.changed();
}
}
