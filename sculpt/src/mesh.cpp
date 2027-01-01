// SPDX-License-Identifier: LGPL-2.1-or-later
// The triangles of the surface, with the method "surface nets": one corner in each grid cell that the surface goes through.
#include "clay.h"
#include "reader.h"
#include <algorithm>
#include <array>
namespace occuclay {
namespace {
constexpr int kGroup = 4;                        // Blocks on each side of a group. Each group is one draw call.
constexpr int kPad = 2, kW = kN + 2 * kPad;      // A block with two more values on each side
int groupOf(int b) { return b >= 0 ? b / kGroup : -((-b + kGroup - 1) / kGroup); }
}
void Clay::meshBlock(const Blocks& from, Key key, BlockMesh& m) const {
    m.pos.clear(); m.normal.clear(); m.tri.clear(); m.cell.clear(); m.shade.clear();
    const I3 c = cellOf(key);
    const Block* near[27]; bool in = false, out = false;
    for (int i = 0; i < 27; ++i) { const auto it = from.find(keyOf(c.x + i % 3 - 1, c.y + i / 3 % 3 - 1, c.z + i / 9 - 1)); near[i] = it == from.end() ? nullptr : it->second.get(); if (!near[i]) out = true; else if (near[i] == full().get()) in = true; else in = out = true; }
    if (!in || !out) return;
    float v[kW * kW * kW];
    for (int z = 0; z < kW; ++z) for (int y = 0; y < kW; ++y) {
        const int gz = z - kPad, gy = y - kPad, by = (gz < 0 ? 0 : gz < kN ? 1 : 2) * 9 + (gy < 0 ? 0 : gy < kN ? 1 : 2) * 3, row = (gz & 15) * kNN + (gy & 15) * kN;
        float* o = &v[(z * kW + y) * kW];
        const Block *a = near[by], *b = near[by + 1], *d = near[by + 2];
        for (int x = 0; x < kPad; ++x) o[x] = a ? a->v[row + kN - kPad + x] * kBack : kBand;
        for (int x = 0; x < kN; ++x) o[x + kPad] = b ? b->v[row + x] * kBack : kBand;
        for (int x = 0; x < kPad; ++x) o[x + kPad + kN] = d ? d->v[row + x] * kBack : kBand;
    }
    const auto idx = [](int x, int y, int z) { return ((z + kPad) * kW + y + kPad) * kW + x + kPad; };
    const int s[3] = {1, kW, kW * kW};
    int corner[kW * kW * kW]; std::fill(std::begin(corner), std::end(corner), -1);
    // Corners in the cells -1 to 15. The neighbour makes the same corners from the same values.
    for (int z = -1; z < kN; ++z) for (int y = -1; y < kN; ++y) for (int x = -1; x < kN; ++x) {
        const int i = idx(x, y, z);
        float q[8]; int mask = 0;
        for (int k = 0; k < 8; ++k) { q[k] = v[i + (k & 1) + (k >> 1 & 1) * kW + (k >> 2) * kW * kW]; mask |= (q[k] < 0) << k; }
        if (mask == 0 || mask == 255) continue;
        V3 p; int n = 0;
        static const int edge[12][2] = {{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3}, {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
        for (auto& e : edge) if ((q[e[0]] < 0) != (q[e[1]] < 0)) {
            const float t = q[e[0]] / (q[e[0]] - q[e[1]]);
            const V3 a{float(e[0] & 1), float(e[0] >> 1 & 1), float(e[0] >> 2)}, b{float(e[1] & 1), float(e[1] >> 1 & 1), float(e[1] >> 2)};
            p = p + a + (b - a) * t; ++n;
        }
        p = p * (1.f / float(n));
        V3 g;                                    // Direction of the field: the mean of the 8 corners, by their distance
        for (int k = 0; k < 8; ++k) {
            const int j = i + (k & 1) + (k >> 1 & 1) * kW + (k >> 2) * kW * kW;
            const float w = (k & 1 ? p.x : 1 - p.x) * (k >> 1 & 1 ? p.y : 1 - p.y) * (k >> 2 ? p.z : 1 - p.z);
            g = g + V3{v[j + 1] - v[j - 1], v[j + s[1]] - v[j - s[1]], v[j + s[2]] - v[j - s[2]]} * w;
        }
        const float l = g.length();
        corner[i] = int(m.pos.size());
        m.cell.push_back(uint16_t(((z + 1) * 17 + y + 1) * 17 + x + 1));
        m.pos.push_back(origin + V3{float(c.x * kN + x) + p.x, float(c.y * kN + y) + p.y, float(c.z * kN + z) + p.z} * step);
        m.normal.push_back(l > 1e-6f ? g * (1 / l) : V3{0, 0, 1});
    }
    if (m.pos.empty()) return;
    for (int z = 0; z < kN; ++z) for (int y = 0; y < kN; ++y) for (int x = 0; x < kN; ++x) {
        const int i = idx(x, y, z); const bool a = v[i] < 0;
        for (int k = 0; k < 3; ++k) {
            if ((v[i + s[k]] < 0) == a) continue;
            const int b = s[(k + 1) % 3], d = s[(k + 2) % 3];
            uint32_t q[4] = {uint32_t(corner[i - b - d]), uint32_t(corner[i - d]), uint32_t(corner[i]), uint32_t(corner[i - b])};
            if (!a) std::swap(q[1], q[3]);
            // The short diagonal gives a smoother surface.
            const V3 e = m.pos[q[0]] - m.pos[q[2]], f = m.pos[q[1]] - m.pos[q[3]];
            if (e.dot(e) <= f.dot(f)) m.tri.insert(m.tri.end(), {q[0], q[1], q[2], q[0], q[2], q[3]}); else m.tri.insert(m.tri.end(), {q[1], q[2], q[3], q[1], q[3], q[0]});
        }
    }
    if (m.tri.empty()) { m.pos.clear(); m.normal.clear(); m.cell.clear(); }
    shadeOf(key, m);
}

// The mask at the corners of the surface
void Clay::shadeOf(Key key, BlockMesh& m) const {
    if (mask.empty() || m.pos.empty()) return;
    const I3 c = cellOf(key); const Shade* near[27]; bool any = false;
    for (int i = 0; i < 27; ++i) { const auto it = mask.find(keyOf(c.x + i % 3 - 1, c.y + i / 3 % 3 - 1, c.z + i / 9 - 1)); near[i] = it == mask.end() ? nullptr : it->second.get(); any |= near[i] != nullptr; }
    if (!any) return;
    const auto get = [&](int x, int y, int z) { const Shade* s = near[((z >> 4) + 1) * 9 + ((y >> 4) + 1) * 3 + (x >> 4) + 1]; return s ? float(s->v[(z & 15) * kNN + (y & 15) * kN + (x & 15)]) : 0.f; };
    for (V3 p : m.pos) {
        const V3 g = grid(p) - V3{float(c.x * kN), float(c.y * kN), float(c.z * kN)}; const int x = std::clamp(int(std::floor(g.x)), -1, kN - 1), y = std::clamp(int(std::floor(g.y)), -1, kN - 1), z = std::clamp(int(std::floor(g.z)), -1, kN - 1);
        const float u = g.x - x, v = g.y - y, w = g.z - z; const auto row = [&](int j, int k) { return get(x, j, k) * (1 - u) + get(x + 1, j, k) * u; };
        m.shade.push_back(uint8_t(std::clamp((row(y, z) * (1 - v) + row(y + 1, z) * v) * (1 - w) + (row(y, z + 1) * (1 - v) + row(y + 1, z + 1) * v) * w, 0.f, 255.f)));
    }
}

void Clay::allChanged() { for (auto& b : blocks) { const I3 c = cellOf(b.first); for (int i = 0; i < 27; ++i) dirty_.insert(keyOf(c.x + i % 3 - 1, c.y + i / 3 % 3 - 1, c.z + i / 9 - 1)); } for (auto& m : meshes_) dirty_.insert(m.first); }

std::vector<Piece> Clay::changed() {
    std::vector<Key> keys(dirty_.begin(), dirty_.end()); dirty_.clear();
    std::vector<BlockMesh> made(keys.size());
    pool.run(int(keys.size()), [&](int i) { meshBlock(blocks, keys[size_t(i)], made[size_t(i)]); });
    std::unordered_set<Key, KeyHash> groups;
    for (size_t i = 0; i < keys.size(); ++i) {
        const auto it = meshes_.find(keys[i]);
        if (made[i].tri.empty()) { if (it == meshes_.end()) continue; triangles_ -= it->second.tri.size() / 3; meshes_.erase(it); }
        else { BlockMesh& m = meshes_[keys[i]]; triangles_ += made[i].tri.size() / 3; triangles_ -= m.tri.size() / 3; m = std::move(made[i]); }
        const I3 c = cellOf(keys[i]); groups.insert(keyOf(groupOf(c.x), groupOf(c.y), groupOf(c.z)));
    }
    std::vector<Piece> out(groups.size()); const std::vector<Key> g(groups.begin(), groups.end());
    pool.run(int(g.size()), [&](int n) {
        Piece& p = out[size_t(n)]; p.key = g[size_t(n)]; const I3 c = cellOf(p.key);
        std::vector<const BlockMesh*> parts; size_t a = 0, b = 0;
        for (int i = 0; i < kGroup * kGroup * kGroup; ++i) { const auto it = meshes_.find(keyOf(c.x * kGroup + i % kGroup, c.y * kGroup + i / kGroup % kGroup, c.z * kGroup + i / (kGroup * kGroup))); if (it != meshes_.end()) { parts.push_back(&it->second); a += it->second.pos.size(); b += it->second.tri.size(); } }
        p.mesh.pos.reserve(a); p.mesh.normal.reserve(a); p.mesh.tri.reserve(b);
        for (const BlockMesh* m : parts) { const uint32_t o = uint32_t(p.mesh.pos.size()); p.mesh.pos.insert(p.mesh.pos.end(), m->pos.begin(), m->pos.end()); p.mesh.normal.insert(p.mesh.normal.end(), m->normal.begin(), m->normal.end()); if (!m->shade.empty()) { p.mesh.shade.resize(o, 0); p.mesh.shade.insert(p.mesh.shade.end(), m->shade.begin(), m->shade.end()); } else if (!p.mesh.shade.empty()) p.mesh.shade.resize(p.mesh.pos.size(), 0); for (uint32_t t : m->tri) p.mesh.tri.push_back(t + o); }
    });
    return out;
}

// The blocks have copies of the corners at their sides. Each corner belongs to one cell, so the cell finds the copies.
Mesh Clay::mesh() const { return mesh(blocks); }
Mesh Clay::mesh(const Blocks& from) const {
    std::unordered_set<Key, KeyHash> keys;
    for (auto& b : from) { const I3 c = cellOf(b.first); for (int i = 0; i < 27; ++i) keys.insert(keyOf(c.x + i % 3 - 1, c.y + i / 3 % 3 - 1, c.z + i / 9 - 1)); }
    std::vector<Key> list(keys.begin(), keys.end()); std::sort(list.begin(), list.end());
    Mesh out; std::unordered_map<Key, uint32_t, KeyHash> cells; BlockMesh m; std::vector<uint32_t> number;
    for (Key k : list) {
        meshBlock(from, k, m); const I3 c = cellOf(k); number.clear();
        for (size_t i = 0; i < m.pos.size(); ++i) {
            const int q = m.cell[i]; const auto r = cells.emplace(keyOf(c.x * kN + q % 17 - 1, c.y * kN + q / 17 % 17 - 1, c.z * kN + q / 289 - 1), uint32_t(out.pos.size()));
            if (r.second) { out.pos.push_back(m.pos[i]); out.normal.push_back(m.normal[i]); }
            number.push_back(r.first->second);
        }
        for (uint32_t t : m.tri) out.tri.push_back(number[t]);
    }
    return out;
}
}
