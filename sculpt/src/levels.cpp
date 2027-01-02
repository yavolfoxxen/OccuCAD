// SPDX-License-Identifier: LGPL-2.1-or-later
// The tree of areas for the display, and the selection of their levels.
#include "clay.h"
#include "reader.h"
#include <algorithm>
#include <queue>
namespace occuclay {
namespace {
template <class M> void join(Mesh& to, const M& m) {
    const uint32_t o = uint32_t(to.pos.size());
    to.pos.insert(to.pos.end(), m.pos.begin(), m.pos.end()); to.normal.insert(to.normal.end(), m.normal.begin(), m.normal.end());
    if (!m.shade.empty()) to.shade.resize(o, 0);
    to.shade.insert(to.shade.end(), m.shade.begin(), m.shade.end());
    if (!to.shade.empty()) to.shade.resize(to.pos.size(), 0);
    if (!m.tint.empty()) to.tint.resize(o);
    to.tint.insert(to.tint.end(), m.tint.begin(), m.tint.end());
    if (!to.tint.empty()) to.tint.resize(to.pos.size());
    for (uint32_t t : m.tri) to.tri.push_back(t + o);
}
size_t trianglesOf(Area a, uint32_t n) { return std::max<size_t>(1, n >> 2 * levelOf(a)); }   // Each level has approximately 1/4 of the triangles.
Areas above(const std::vector<Area>& l) { Areas o; for (Area a : l) while (levelOf(a) < kLevels - 1 && o.insert(a = parentOf(a)).second) {} return o; }
float square(float a) { return a * a; }
int fdiv(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }
}

// --- Selection ---

bool visible(Area a, const Look& l) {
    const float size = l.step * float((kN * kGroup) << levelOf(a)), r = size * 0.866f; const I3 p = placeOf(a);
    const V3 to = l.origin + V3{float(p.x) + 0.5f, float(p.y) + 0.5f, float(p.z) + 0.5f} * size - l.eye; const float d = to.length();
    return d <= r || to.dot(l.forward) >= d * std::cos(std::min(3.1f, 1.1f + std::asin(r / d)));   // 1.1 is more than half of the field of view.
}

Choice choose(const Counts& all, const Look& l, const Areas& was, const Areas& empty) {
    constexpr float kPixel = 0.001f;             // Approximately the angle of one pixel in the headset, in radians. A smaller step is not visible.
    struct Item { float error; bool seen; Area a; uint32_t n; bool operator<(const Item& b) const { return error < b.error || (error == b.error && a < b.a); } };
    const Areas split = above(std::vector<Area>(was.begin(), was.end())); const bool equal = l.forward == V3();
    const auto item = [&](Area a, uint32_t n) {
        const float cell = l.step * float(1 << levelOf(a)), size = cell * kN * kGroup; const I3 p = placeOf(a);
        const V3 lo = l.origin + V3{float(p.x), float(p.y), float(p.z)} * size, e = l.eye - lo;
        if (equal) return Item{cell, true, a, n};
        const V3 off{std::max({-e.x, 0.f, e.x - size}), std::max({-e.y, 0.f, e.y - size}), std::max({-e.z, 0.f, e.z - size})};
        const bool seen = visible(a, l);
        return Item{cell / std::max(off.length(), cell) * (seen ? 1.f : 0.3f) * (split.count(a) ? 1.3f : 1.f), seen, a, n};
    };
    std::priority_queue<Item> open; std::vector<Item> done; size_t seen = 0, total = 0;
    for (const auto& [a, n] : all) if (levelOf(a) == kLevels - 1) { const Item i = item(a, n); open.push(i); total += trianglesOf(a, n); if (i.seen) seen += trianglesOf(a, n); }
    while (!open.empty()) {
        const Item i = open.top(); open.pop();
        const bool must = empty.count(i.a) != 0;
        if (levelOf(i.a) == 0 || (!must && !equal && i.error < kPixel)) { done.push_back(i); continue; }
        Item part[8]; int n = 0; size_t s = seen - (i.seen ? trianglesOf(i.a, i.n) : 0), t = total - trianglesOf(i.a, i.n);
        for (int k = 0; k < 8; ++k) { const auto it = all.find(childOf(i.a, k)); if (it == all.end()) continue; part[n] = item(it->first, it->second); const size_t q = trianglesOf(it->first, it->second); t += q; if (part[n].seen) s += q; ++n; }
        // The areas behind the user get fewer triangles. Their memory has a limit too.
        if (!must && ((s > l.most && s > seen) || t > 2 * l.most)) { done.push_back(i); continue; }
        seen = s; total = t; for (int k = 0; k < n; ++k) open.push(part[k]);
    }
    std::sort(done.begin(), done.end(), [](const Item& a, const Item& b) { return b < a; });
    Choice o; o.seen = seen; o.areas.reserve(done.size()); for (const Item& i : done) o.areas.push_back(i.a);
    return o;
}

std::vector<Area> cover(const Counts& all, const std::vector<Area>& want, const std::function<bool(Area)>& ready, bool& missing) {
    const Areas split = above(want), leaf(want.begin(), want.end()); std::vector<Area> out;
    // The parts of an area that replace it
    const std::function<bool(Area)> parts = [&](Area a) {
        if (levelOf(a) == 0) return false;
        for (int i = 0; i < 8; ++i) { const Area b = childOf(a, i); if (!all.count(b)) continue; if (ready(b)) out.push_back(b); else if (!parts(b)) return false; }
        return true;
    };
    const std::function<bool(Area)> place = [&](Area a) {
        const size_t n = out.size(); bool good = true;
        if (leaf.count(a)) { if (ready(a)) { out.push_back(a); return true; } if (parts(a)) return true; out.resize(n); return false; }
        if (split.count(a)) { for (int i = 0; i < 8; ++i) if (const Area b = childOf(a, i); all.count(b)) good &= place(b); } else good = false;   // New clay: the next selection has it.
        if (!good && ready(a)) { out.resize(n); out.push_back(a); return true; }
        return good;
    };
    missing = false;
    for (const auto& c : all) if (levelOf(c.first) == kLevels - 1) missing |= !place(c.first);
    return out;
}

// --- The triangles of the areas ---

Changes Clay::changed() {
    Changes o;
    if (all_dirty_) {
        all_dirty_ = false; o.all = true; groups_.clear(); counts_.clear(); cache_.clear(); far_.clear(); far_dirty_.clear(); dirty_.clear(); triangles_ = surface_ = 0;
        for (const auto& [k, b] : blocks) {
            const I3 c = cellOf(k); far_dirty_.insert(keyOf(c.x >> 2, c.y >> 2, c.z >> 2));
            if (b == full()) { for (int i = 0; i < 3; ++i) { const Key n = keyOf(c.x - (i == 0), c.y - (i == 1), c.z - (i == 2)); if (!blocks.count(n)) dirty_.insert(n); } continue; }
            ++surface_; dirty_.insert(k);
            for (int i = 0; i < 3; ++i) dirty_.insert(keyOf(c.x - (i == 0), c.y - (i == 1), c.z - (i == 2)));
            for (int i = 0; i < 8; ++i) far_dirty_.insert(keyOf((c.x + (i & 1 ? 1 : -1)) >> 2, (c.y + (i & 2 ? 1 : -1)) >> 2, (c.z + (i & 4 ? 1 : -1)) >> 2));
        }
    }
    if (dirty_.empty()) return o;
    const std::vector<Key> keys(dirty_.begin(), dirty_.end()); dirty_.clear();
    std::vector<uint16_t> edges(keys.size());
    pool.run(int(keys.size() + 63) / 64, [&](int part) {
        for (size_t n = size_t(part) * 64; n < std::min(keys.size(), size_t(part + 1) * 64); ++n) {
            const I3 c = cellOf(keys[n]); const Block* b[4];
            for (int i = 0; i < 4; ++i) { const auto it = blocks.find(keyOf(c.x + (i == 1), c.y + (i == 2), c.z + (i == 3))); b[i] = it == blocks.end() ? nullptr : it->second.get(); }
            if (b[0] == b[1] && b[0] == b[2] && b[0] == b[3] && (!b[0] || b[0] == full().get())) continue;
            static const Block air = [] { Block a; std::fill(std::begin(a.v), std::end(a.v), int16_t(32767)); return a; }();
            for (const Block*& q : b) if (!q) q = &air;
            const int16_t* v = b[0]->v; int sum = 0;
            for (int z = 0; z < kN; ++z) for (int y = 0; y < kN; ++y) {
                const int16_t *r = &v[z * kNN + y * kN], *u = y < kN - 1 ? r + kN : &b[2]->v[z * kNN], *w = z < kN - 1 ? r + kNN : &b[3]->v[y * kN];
                for (int x = 0; x < kN - 1; ++x) sum += (r[x] ^ r[x + 1]) < 0;
                sum += (r[kN - 1] ^ b[1]->v[z * kNN + y * kN]) < 0;
                for (int x = 0; x < kN; ++x) sum += ((r[x] ^ u[x]) < 0) + ((r[x] ^ w[x]) < 0);
            }
            edges[n] = uint16_t(sum);
        }
    });
    std::unordered_map<Key, uint32_t, KeyHash> was;
    for (size_t i = 0; i < keys.size(); ++i) {
        const I3 c = cellOf(keys[i]); const Key g = keyOf(c.x >> 2, c.y >> 2, c.z >> 2); auto it = groups_.find(g);
        if (it == groups_.end()) { if (!edges[i]) continue; it = groups_.emplace(g, Group()).first; }
        Group& q = it->second; was.emplace(g, q.sum); const int n = (c.z & 3) * 16 + (c.y & 3) * 4 + (c.x & 3);
        q.sum += edges[i]; q.sum -= q.edges[n]; q.edges[n] = edges[i]; q.has = edges[i] ? q.has | uint64_t(1) << n : q.has & ~(uint64_t(1) << n);
    }
    Areas new_counts;
    for (const auto& [k, before] : was) {
        const auto it = groups_.find(k); const uint32_t now = it->second.sum; const I3 c = cellOf(k); if (!now) groups_.erase(it);
        if (now == before) continue;
        triangles_ += size_t(now) * 2; triangles_ -= size_t(before) * 2;
        for (Area a = areaOf(0, c.x, c.y, c.z);; a = parentOf(a)) { uint32_t& n = counts_[a]; n += now * 2; n -= before * 2; new_counts.insert(a); if (levelOf(a) == kLevels - 1) break; }
    }
    for (Area a : new_counts) { const auto it = counts_.find(a); const uint32_t n = it->second; if (!n) counts_.erase(it); if (!o.all) o.counts.push_back({a, n}); }
    if (o.all) { o.counts.assign(counts_.begin(), counts_.end()); return o; }
    for (Key k : keys) {
        cache_.erase(k); const I3 c = cellOf(k);
        for (int i = 0; i < 8; ++i) far_dirty_.insert(keyOf((c.x + (i & 1 ? 1 : -1)) >> 2, (c.y + (i & 2 ? 1 : -1)) >> 2, (c.z + (i & 4 ? 1 : -1)) >> 2));
        o.areas.insert(areaOf(0, c.x >> 2, c.y >> 2, c.z >> 2));
        for (int l = 1; l < kLevels; ++l) {      // All areas that read this block
            const int size = (kN * kGroup) << l, m = (2 << l) + (l > 2 ? 4 * 4 + 4 : 1); const auto from = [&](int p) { return fdiv(p * kN - m - 1, size); }; const auto to = [&](int p) { return fdiv(p * kN + kN - 1 + m, size); };
            for (int z = from(c.z); z <= to(c.z); ++z) for (int y = from(c.y); y <= to(c.y); ++y) for (int x = from(c.x); x <= to(c.x); ++x) o.areas.insert(areaOf(l, x, y, z));
        }
    }
    return o;
}

// The block with each second or fourth value of the grid. The new distances are in the new steps.
BlockPtr Clay::shrink(const Blocks& from, Key k, int f) const {
    const int m = f > 2 ? 3 : 2, w = kN + 2 * m, sy = w, sz = w * w; const I3 c = cellOf(k), lo{(c.x * kN - m) * f, (c.y * kN - m) * f, (c.z * kN - m) * f};
    const I3 a{lo.x >> 4, lo.y >> 4, lo.z >> 4}, n{((lo.x + (w - 1) * f) >> 4) - a.x + 1, ((lo.y + (w - 1) * f) >> 4) - a.y + 1, ((lo.z + (w - 1) * f) >> 4) - a.z + 1};
    const Block* near[7 * 7 * 7]; bool air = true, clay = true;     // Usually, all of the blocks here are full, or there is no block.
    for (int z = 0, i = 0; z < n.z; ++z) for (int y = 0; y < n.y; ++y) for (int x = 0; x < n.x; ++x, ++i) { const auto it = from.find(keyOf(a.x + x, a.y + y, a.z + z)); near[i] = it == from.end() ? nullptr : it->second.get(); air &= !near[i]; clay &= near[i] == full().get(); }
    if (air || clay) return clay ? full() : nullptr;
    thread_local Dense d, t; thread_local std::vector<int> open; d.resize(size_t(w * sz)); open.clear();
    const float scale = kBack / float(f); bool any = false;
    for (int z = 0, i = 0; z < w; ++z) for (int y = 0; y < w; ++y) {
        const int gz = lo.z + z * f, gy = lo.y + y * f; const Block* const* row = &near[(((gz >> 4) - a.z) * n.y + (gy >> 4) - a.y) * n.x]; const int at = (gz & 15) * kNN + (gy & 15) * kN;
        for (int x = 0; x < w; ++x, ++i) {
            const int gx = lo.x + x * f; const Block* b = row[(gx >> 4) - a.x]; const int v = b ? b->v[at + (gx & 15)] : 32767;
            if (std::abs(v) < 32767) { d[size_t(i)] = float(v) * scale; any = true; }
            else { d[size_t(i)] = v < 0 ? -kBand : kBand; if (x && y && z && x < w - 1 && y < w - 1 && z < w - 1) open.push_back(i); }
        }
    }
    if (!any && std::all_of(d.begin(), d.end(), [&](float v) { return v == d[0]; })) return d[0] < 0 ? full() : nullptr;
    t = d;                                       // The old grid does not have the larger distances. They come from the nearest values.
    for (int round = 0; round < m + 1; ++round) {
        for (const int i : open) {
            const auto side = [&](int s) { return std::min(std::fabs(d[size_t(i - s)]), std::fabs(d[size_t(i + s)])); };
            float p = side(1), q = side(sy), r = side(sz); if (p > q) std::swap(p, q); if (q > r) std::swap(q, r); if (p > q) std::swap(p, q);
            if (p > kBand - 0.3f) continue;      // Most values are far from the surface.
            float v = p + 1;
            if (v > q) { v = 0.5f * (p + q + std::sqrt(std::max(0.f, 2 - square(p - q)))); if (v > r) { const float s = p + q + r; v = (s + std::sqrt(std::max(0.f, s * s - 3 * (p * p + q * q + r * r - 1)))) / 3; } }
            v = std::clamp(v, kBand / float(f), kBand); t[size_t(i)] = d[size_t(i)] < 0 ? -v : v;
        }
        for (const int i : open) d[size_t(i)] = t[size_t(i)];
    }
    float o[kN * kNN];
    for (int z = 0; z < kN; ++z) for (int y = 0; y < kN; ++y) std::copy_n(&d[size_t((z + m) * sz + (y + m) * sy + m)], kN, &o[z * kNN + y * kN]);
    return packed(o);
}
void Clay::updateFar(const std::vector<Key>& keys) {
    std::vector<BlockPtr> made(keys.size());
    pool.run(int(keys.size()), [&](int i) { made[size_t(i)] = shrink(blocks, keys[size_t(i)], 4); });
    for (size_t i = 0; i < keys.size(); ++i) { far_dirty_.erase(keys[i]); if (made[i]) far_[keys[i]] = std::move(made[i]); else far_.erase(keys[i]); }
}

Mesh Clay::area(Area a) {
    const int l = levelOf(a); const I3 p = placeOf(a); const bool away = l > 2; const int side = away ? 1 << l : kGroup << l;   // In blocks of the clay, or in blocks with each fourth value
    const I3 lo{p.x * side, p.y * side, p.z * side}, hi{lo.x + side, lo.y + side, lo.z + side};
    std::vector<Key> keys;
    // The last blocks also make the layer of cells in the next area. Thus a block there is also necessary.
    const auto add = [&](int x, int y, int z) { if (x <= hi.x && y <= hi.y && z <= hi.z && (l || (x < hi.x && y < hi.y && z < hi.z))) keys.push_back(keyOf(std::min(x, hi.x - 1), std::min(y, hi.y - 1), std::min(z, hi.z - 1))); };
    const int n = 1 << l, more = l > 0;
    for (int z = 0; z < n + more; ++z) for (int y = 0; y < n + more; ++y) for (int x = 0; x < n + more; ++x) {
        const I3 g{p.x * n + x, p.y * n + y, p.z * n + z}; const auto it = groups_.find(keyOf(g.x, g.y, g.z)); if (it == groups_.end()) continue;
        if (away) { add(g.x, g.y, g.z); continue; }
        for (int i = 0; i < kGroup * kGroup * kGroup; ++i) if (it->second.has >> i & 1) add(g.x * kGroup + i % kGroup, g.y * kGroup + i / kGroup % kGroup, g.z * kGroup + i / (kGroup * kGroup));
    }
    std::sort(keys.begin(), keys.end()); keys.erase(std::unique(keys.begin(), keys.end()), keys.end());
    if (away && !far_dirty_.empty()) {
        std::vector<Key> old; for (Key k : far_dirty_) { const I3 c = cellOf(k); if (c.x >= lo.x - 1 && c.y >= lo.y - 1 && c.z >= lo.z - 1 && c.x <= hi.x && c.y <= hi.y && c.z <= hi.z) old.push_back(k); }
        updateFar(old);
    }
    std::vector<BlockMesh> made(keys.size()); std::vector<const BlockMesh*> parts(keys.size());
    if (cache_.size() > 4000) cache_.clear();
    if (!l) for (size_t i = 0; i < keys.size(); ++i) if (const auto it = cache_.find(keys[i]); it != cache_.end()) parts[i] = &it->second;
    pool.run(int(keys.size()), [&](int i) {
        if (parts[size_t(i)]) return;
        BlockMesh& m = made[size_t(i)]; const Key k = keys[size_t(i)];
        if (!l) meshBlock(blocks, k, m); else if (away) coarse(far_, step * 4, side, k, l - 2, m); else coarse(blocks, step, side, k, l, m);
        shadeOf(m); m.tint = colors(m.pos);
    });
    Mesh to; size_t np = 0, nt = 0;
    for (size_t i = 0; i < keys.size(); ++i) { if (!parts[i]) parts[i] = &made[i]; np += parts[i]->pos.size(); nt += parts[i]->tri.size(); }
    to.pos.reserve(np); to.normal.reserve(np); to.tri.reserve(nt);
    for (const BlockMesh* m : parts) join(to, *m);
    if (!l && drawing_) for (size_t i = 0; i < keys.size(); ++i) if (parts[i] == &made[i]) cache_[keys[i]] = std::move(made[i]);
    return to;
}

// The mask at the corners of the surface
void Clay::shadeOf(BlockMesh& m) const {
    if (mask.empty() || m.pos.empty()) return;
    Key last = ~Key(0); const Shade* s = nullptr;
    const auto get = [&](int x, int y, int z) {
        const Key k = keyOf(floorDiv(x), floorDiv(y), floorDiv(z)); if (k != last) { last = k; const auto it = mask.find(k); s = it == mask.end() ? nullptr : it->second.get(); }
        return s ? float(s->v[(z & 15) * kNN + (y & 15) * kN + (x & 15)]) : 0.f;
    };
    bool any = false;
    for (V3 p : m.pos) {
        const V3 g = grid(p); const int x = int(std::floor(g.x)), y = int(std::floor(g.y)), z = int(std::floor(g.z));
        const float u = g.x - x, v = g.y - y, w = g.z - z; const auto row = [&](int j, int k) { return get(x, j, k) * (1 - u) + get(x + 1, j, k) * u; };
        m.shade.push_back(uint8_t(std::clamp((row(y, z) * (1 - v) + row(y + 1, z) * v) * (1 - w) + (row(y, z + 1) * (1 - v) + row(y + 1, z + 1) * v) * w, 0.f, 255.f))); any |= m.shade.back() != 0;
    }
    if (!any) m.shade.clear();
}
}
