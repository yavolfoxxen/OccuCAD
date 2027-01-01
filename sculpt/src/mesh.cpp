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
template <class M> void join(Mesh& to, const M& m) {
    const uint32_t o = uint32_t(to.pos.size());
    to.pos.insert(to.pos.end(), m.pos.begin(), m.pos.end()); to.normal.insert(to.normal.end(), m.normal.begin(), m.normal.end());
    if (!m.shade.empty()) to.shade.resize(o, 0);
    to.shade.insert(to.shade.end(), m.shade.begin(), m.shade.end());
    if (!to.shade.empty()) to.shade.resize(to.pos.size(), 0);
    for (uint32_t t : m.tri) to.tri.push_back(t + o);
}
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

// The surface of one block from each second or fourth value of the grid. Only for the display.
void Clay::coarse(Key key, int level, BlockMesh& m) const {
    const int f = 1 << level, n = kN / f;
    const I3 c = cellOf(key); const Block* near[27]; bool in = false, out = false;
    for (int i = 0; i < 27; ++i) { const auto it = blocks.find(keyOf(c.x + i % 3 - 1, c.y + i / 3 % 3 - 1, c.z + i / 9 - 1)); near[i] = it == blocks.end() ? nullptr : it->second.get(); if (!near[i]) out = true; else if (near[i] == full().get()) in = true; else in = out = true; }
    if (!in || !out) return;
    const auto fine = [&](int x, int y, int z) { const Block* b = near[((z >> 4) + 1) * 9 + ((y >> 4) + 1) * 3 + (x >> 4) + 1]; return b ? float(b->v[(z & 15) * kNN + (y & 15) * kN + (x & 15)]) * kBack : kBand; };
    // At the upper sides of a group, one more layer of cells goes into the next group. That group can have a different level.
    const auto last = [&](int b) { return ((b % kGroup) + kGroup) % kGroup == kGroup - 1 ? n + 1 : n; };
    const int nx = last(c.x), ny = last(c.y), nz = last(c.z), w = n + 3;         // Values -1 to n + 1
    float v[(kN / 2 + 3) * (kN / 2 + 3) * (kN / 2 + 3)]; int corner[(kN / 2 + 3) * (kN / 2 + 3) * (kN / 2 + 3)];
    const auto idx = [w](int x, int y, int z) { return ((z + 1) * w + y + 1) * w + x + 1; };
    for (int z = -1; z < n + 2; ++z) for (int y = -1; y < n + 2; ++y) for (int x = -1; x < n + 2; ++x) v[idx(x, y, z)] = fine(x * f, y * f, z * f);
    std::fill(std::begin(corner), std::end(corner), -1);
    const int s[3] = {1, w, w * w};
    for (int z = -1; z < nz; ++z) for (int y = -1; y < ny; ++y) for (int x = -1; x < nx; ++x) {
        const int i = idx(x, y, z); float q[8]; int mask = 0;
        for (int k = 0; k < 8; ++k) { q[k] = v[i + (k & 1) + (k >> 1 & 1) * w + (k >> 2) * w * w]; mask |= (q[k] < 0) << k; }
        if (mask == 0 || mask == 255) continue;
        V3 p; int count = 0;
        for (int a = 0; a < 8; ++a) for (int bit : {1, 2, 4}) {
            const int b = a | bit; if (b == a || (q[a] < 0) == (q[b] < 0)) continue;
            const float t = q[a] / (q[a] - q[b]);
            p = p + V3{float(a & 1) + (bit == 1 ? t : 0), float(a >> 1 & 1) + (bit == 2 ? t : 0), float(a >> 2) + (bit == 4 ? t : 0)}; ++count;
        }
        p = (V3{float(x), float(y), float(z)} + p * (1.f / float(count))) * float(f);
        const int gx = int(std::lround(p.x)), gy = int(std::lround(p.y)), gz = int(std::lround(p.z));   // The direction comes from the full grid, so the light shows more details than the triangles.
        V3 g{fine(gx + 1, gy, gz) - fine(gx - 1, gy, gz), fine(gx, gy + 1, gz) - fine(gx, gy - 1, gz), fine(gx, gy, gz + 1) - fine(gx, gy, gz - 1)};
        if (g.length() < 1e-3f) for (int k = 0; k < 8; ++k) g = g + V3{k & 1 ? q[k] : -q[k], k & 2 ? q[k] : -q[k], k & 4 ? q[k] : -q[k]};
        const float l = g.length();
        corner[i] = int(m.pos.size());
        m.pos.push_back(origin + (V3{float(c.x * kN), float(c.y * kN), float(c.z * kN)} + p) * step);
        m.normal.push_back(l > 1e-6f ? g * (1 / l) : V3{0, 0, 1});
    }
    for (int z = 0; z < nz; ++z) for (int y = 0; y < ny; ++y) for (int x = 0; x < nx; ++x) {
        const int i = idx(x, y, z); const bool a = v[i] < 0;
        for (int k = 0; k < 3; ++k) {
            if ((v[i + s[k]] < 0) == a) continue;
            const int b = s[(k + 1) % 3], d = s[(k + 2) % 3];
            uint32_t q[4] = {uint32_t(corner[i - b - d]), uint32_t(corner[i - d]), uint32_t(corner[i]), uint32_t(corner[i - b])};
            if (!a) std::swap(q[1], q[3]);
            m.tri.insert(m.tri.end(), {q[0], q[1], q[2], q[0], q[2], q[3]});
        }
    }
    if (m.tri.empty()) { m.pos.clear(); m.normal.clear(); }
    shadeOf(key, m);
}

void thin(Mesh& m, size_t most) {
    if (m.tri.size() / 3 <= most || most == 0) return;
    double area = 0; V3 lo = m.pos[m.tri[0]];
    for (size_t i = 0; i < m.tri.size(); i += 3) { const V3 a = m.pos[m.tri[i]]; area += (m.pos[m.tri[i + 1]] - a).cross(m.pos[m.tri[i + 2]] - a).length() * 0.5; }
    for (V3 p : m.pos) lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
    float cell = std::max(1e-4f, float(std::sqrt(area * 1.4 / double(most))));
    Mesh o;
    for (int turn = 0; turn < 12; ++turn, cell *= 1.25f) {
        o = Mesh(); std::unordered_map<Key, uint32_t, KeyHash> cells; std::vector<uint32_t> number(m.pos.size()), count;
        for (size_t i = 0; i < m.pos.size(); ++i) {
            const V3 g = (m.pos[i] - lo) * (1 / cell); const auto r = cells.emplace(keyOf(int(g.x), int(g.y), int(g.z)), uint32_t(o.pos.size()));
            if (r.second) { o.pos.push_back({}); o.normal.push_back({}); count.push_back(0); }
            const uint32_t n = number[i] = r.first->second; o.pos[n] = o.pos[n] + (m.pos[i] - lo); ++count[n];
            if (i < m.normal.size()) o.normal[n] = o.normal[n] + m.normal[i];
        }
        for (size_t i = 0; i < o.pos.size(); ++i) { o.pos[i] = lo + o.pos[i] * (1.f / float(count[i])); const float l = o.normal[i].length(); o.normal[i] = l > 1e-6f ? o.normal[i] * (1 / l) : V3{0, 0, 1}; }
        for (size_t i = 0; i < m.tri.size(); i += 3) { const uint32_t a = number[m.tri[i]], b = number[m.tri[i + 1]], c = number[m.tri[i + 2]]; if (a != b && b != c && a != c) o.tri.insert(o.tri.end(), {a, b, c}); }
        if (o.tri.size() / 3 <= most) break;
    }
    if (!o.tri.empty()) m = std::move(o);
}

size_t chooseLevels(std::vector<Group>& groups, V3 eye, V3 forward, float step, size_t most) {
    constexpr float kPixel = 0.001f;             // Approximately the angle of one pixel in the headset, in radians. A smaller step is not visible.
    struct Seen { float far; Group* group; };
    std::vector<Seen> seen; size_t all = 0;
    for (Group& g : groups) {
        const V3 to = (g.lo + g.hi) * 0.5f - eye; const float r = (g.hi - g.lo).length() * 0.5f, d = to.length(), far = std::max(0.f, d - r);
        if (d > r && to.dot(forward) < d * std::cos(std::min(3.1f, 1.1f + std::asin(r / d)))) continue;   // Not in the view: the level stays. 1.1 is more than half of the field of view.
        g.level = 0;
        while (g.level < kLevels - 1 && g.triangles[g.level + 1] && step * float(1 << g.level) < far * kPixel) ++g.level;
        all += g.triangles[g.level]; seen.push_back({d, &g});
    }
    std::sort(seen.begin(), seen.end(), [](const Seen& a, const Seen& b) { return a.far > b.far; });
    for (int l = 1; l < kLevels; ++l) for (const Seen& s : seen) {
        if (all <= most) return all;
        Group& g = *s.group; if (g.level >= l || !g.triangles[l]) continue;   // A very small piece of clay has no triangles at a higher level.
        all = all - g.triangles[g.level] + g.triangles[l]; g.level = l;
    }
    return all;
}

// The mask at the corners of the surface
void Clay::shadeOf(Key key, BlockMesh& m) const {
    if (mask.empty() || m.pos.empty()) return;
    const I3 c = cellOf(key); const Shade* near[27]; bool any = false;
    for (int i = 0; i < 27; ++i) { const auto it = mask.find(keyOf(c.x + i % 3 - 1, c.y + i / 3 % 3 - 1, c.z + i / 9 - 1)); near[i] = it == mask.end() ? nullptr : it->second.get(); any |= near[i] != nullptr; }
    if (!any) return;
    const auto get = [&](int x, int y, int z) { const Shade* s = near[((z >> 4) + 1) * 9 + ((y >> 4) + 1) * 3 + (x >> 4) + 1]; return s ? float(s->v[(z & 15) * kNN + (y & 15) * kN + (x & 15)]) : 0.f; };
    for (V3 p : m.pos) {
        const V3 g = grid(p) - V3{float(c.x * kN), float(c.y * kN), float(c.z * kN)}; const int x = std::clamp(int(std::floor(g.x)), -kN, 2 * kN - 2), y = std::clamp(int(std::floor(g.y)), -kN, 2 * kN - 2), z = std::clamp(int(std::floor(g.z)), -kN, 2 * kN - 2);
        const float u = g.x - x, v = g.y - y, w = g.z - z; const auto row = [&](int j, int k) { return get(x, j, k) * (1 - u) + get(x + 1, j, k) * u; };
        m.shade.push_back(uint8_t(std::clamp((row(y, z) * (1 - v) + row(y + 1, z) * v) * (1 - w) + (row(y, z + 1) * (1 - v) + row(y + 1, z + 1) * v) * w, 0.f, 255.f)));
    }
}

void Clay::allChanged() { for (auto& b : blocks) { const I3 c = cellOf(b.first); for (int i = 0; i < 27; ++i) dirty_.insert(keyOf(c.x + i % 3 - 1, c.y + i / 3 % 3 - 1, c.z + i / 9 - 1)); } for (auto& m : meshes_) dirty_.insert(m.first); }

std::vector<Piece> Clay::changed() {
    std::vector<Key> keys(dirty_.begin(), dirty_.end()); dirty_.clear();
    std::vector<Levels> made(keys.size());
    pool.run(int(keys.size()), [&](int i) { Levels& m = made[size_t(i)]; meshBlock(blocks, keys[size_t(i)], m.m[0]); for (int l = 1; l < kLevels; ++l) coarse(keys[size_t(i)], l, m.m[l]); });
    std::unordered_set<Key, KeyHash> groups;
    for (size_t i = 0; i < keys.size(); ++i) {
        const auto it = meshes_.find(keys[i]); const auto& m = made[i].m;
        if (std::all_of(std::begin(m), std::end(m), [](const BlockMesh& q) { return q.tri.empty(); })) { if (it == meshes_.end()) continue; triangles_ -= it->second.m[0].tri.size() / 3; meshes_.erase(it); }
        else { Levels& q = meshes_[keys[i]]; triangles_ += m[0].tri.size() / 3; triangles_ -= q.m[0].tri.size() / 3; q = std::move(made[i]); }
        const I3 c = cellOf(keys[i]); groups.insert(keyOf(groupOf(c.x), groupOf(c.y), groupOf(c.z)));
    }
    std::vector<Piece> out(groups.size()); const std::vector<Key> g(groups.begin(), groups.end());
    pool.run(int(g.size()), [&](int n) {
        Piece& p = out[size_t(n)]; p.key = g[size_t(n)]; const I3 c = cellOf(p.key);
        std::vector<const Levels*> parts;
        for (int i = 0; i < kGroup * kGroup * kGroup; ++i) { const auto it = meshes_.find(keyOf(c.x * kGroup + i % kGroup, c.y * kGroup + i / kGroup % kGroup, c.z * kGroup + i / (kGroup * kGroup))); if (it != meshes_.end()) parts.push_back(&it->second); }
        for (int l = 0; l < kLevels; ++l) {
            Mesh& to = l ? p.less[l - 1] : p.mesh; size_t a = 0, b = 0;
            for (const Levels* q : parts) { a += q->m[l].pos.size(); b += q->m[l].tri.size(); }
            to.pos.reserve(a); to.normal.reserve(a); to.tri.reserve(b);
            for (const Levels* q : parts) join(to, q->m[l]);
        }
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
