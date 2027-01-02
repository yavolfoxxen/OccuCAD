// SPDX-License-Identifier: LGPL-2.1-or-later
// The field, the undo steps and the strokes.
#include "box.h"
#include "paint.h"
#include <algorithm>
#include <array>
#include <cstring>
namespace occuclay {
namespace {
int16_t pack(float v) { return int16_t(std::lrint(std::clamp(v, -kBand, kBand) * kScale)); }
// Union of two shapes with a round transition of size k
float blend(float a, float b, float k) {
    if (k <= 0 || std::min(a, b) >= kBand) return std::min(a, b);   // Far from the two shapes, the air stays air and needs no block.
    const float h = std::max(k - std::fabs(a - b), 0.f);
    return std::min(a, b) - h * h / (4 * k);
}
// The same for a box of values
struct Sample {
    const Dense& d; Box b; int sy, sz;
    Sample(const Dense& dense, const Box& box) : d(dense), b(box), sy(box.n.x), sz(box.n.x * box.n.y) {}
    float operator()(V3 g) const {
        const float X = std::clamp(g.x - b.lo.x, 1.f, float(b.n.x - 3)), Y = std::clamp(g.y - b.lo.y, 1.f, float(b.n.y - 3)), Z = std::clamp(g.z - b.lo.z, 1.f, float(b.n.z - 3));
        const int x = int(X), y = int(Y), z = int(Z);
        const float u = X - x, v = Y - y, w = Z - z;
        const float* p = &d[size_t(z) * sz + size_t(y) * sy + x];
        const auto row = [&](const float* q) { return q[0] * (1 - u) + q[1] * u; };
        const float s = (row(p) * (1 - v) + row(p + sy) * v) * (1 - w) + (row(p + sz) * (1 - v) + row(p + sz + sy) * v) * w;
        if (std::fabs(s) > 2) return s;
        float a[4], b4[4], c[4], sum = 0;
        weight(u, a); weight(v, b4); weight(w, c);
        for (int k = 0; k < 4; ++k) for (int j = 0; j < 4; ++j) {
            const float* q = p + (k - 1) * sz + (j - 1) * sy - 1;
            sum += (a[0] * q[0] + a[1] * q[1] + a[2] * q[2] + a[3] * q[3]) * b4[j] * c[k];
        }
        return sum;
    }
};
}
void correct(const Box& b, Dense& d, Pool* pool) {
    const int nx = b.n.x, ny = b.n.y, nz = b.n.z, sy = nx, sz = nx * ny;
    thread_local Dense u, w;
    thread_local std::vector<uint8_t> fixed;
    u.resize(d.size()); w.resize(d.size()); fixed.assign(d.size(), 1);
    Dense &U = u, &W = w; std::vector<uint8_t>& F = fixed;                   // The other threads have their own thread_local data.
    const auto slices = [&](const auto& f) { if (pool) pool->run(nz - 2, [&](int i) { f(i + 1); }); else for (int z = 1; z < nz - 1; ++z) f(z); };
    for (size_t i = 0; i < d.size(); ++i) U[i] = std::fabs(d[i]);
    slices([&](int z) {
        for (int y = 1; y < ny - 1; ++y) {
            size_t i = size_t(z) * sz + size_t(y) * sy + 1;
            for (int x = 1; x < nx - 1; ++x, ++i) {
                const float c = d[i], l = d[i - 1], r = d[i + 1], f = d[i - sy], k = d[i + sy], o = d[i - sz], t = d[i + sz];
                const bool in = c < 0;
                if ((l < 0) == in && (r < 0) == in && (f < 0) == in && (k < 0) == in && (o < 0) == in && (t < 0) == in) { F[i] = 0; U[i] = kBand; continue; }
                const float centre = 0.5f * std::sqrt(square(r - l) + square(k - f) + square(t - o));
                const float side = 0.5f * std::sqrt(square(std::max(std::fabs(r - c), std::fabs(c - l))) + square(std::max(std::fabs(k - c), std::fabs(c - f))) + square(std::max(std::fabs(t - c), std::fabs(c - o))));
                const float g = std::max({centre, side, 1e-3f});
                if (g < 0.7f || g > 1.4f) U[i] = std::min(std::fabs(c) / g, 1.2f);
            }
        }
    });
    W = U;
    for (int round = 0; round < int(kBand) + 1; ++round) {
        slices([&](int z) {
            for (int y = 1; y < ny - 1; ++y) {
                size_t i = size_t(z) * sz + size_t(y) * sy + 1;
                for (int x = 1; x < nx - 1; ++x, ++i) {
                    if (F[i]) continue;
                    float p = std::min(U[i - 1], U[i + 1]), q = std::min(U[i - sy], U[i + sy]), r = std::min(U[i - sz], U[i + sz]);
                    if (p > q) std::swap(p, q);
                    if (q > r) std::swap(q, r);
                    if (p > q) std::swap(p, q);
                    if (p >= kBand - 0.5f) { W[i] = U[i]; continue; }
                    float v = p + 1;
                    if (v > q) {
                        v = 0.5f * (p + q + std::sqrt(std::max(0.f, 2 - square(p - q))));
                        if (v > r) { const float s = p + q + r; v = (s + std::sqrt(std::max(0.f, s * s - 3 * (p * p + q * q + r * r - 1)))) / 3; }
                    }
                    W[i] = std::min(kBand, v);
                }
            }
        });
        std::swap(U, W);
    }
    slices([&](int z) { for (int y = 1; y < ny - 1; ++y) { size_t i = size_t(z) * sz + size_t(y) * sy + 1; for (int x = 1; x < nx - 1; ++x, ++i) d[i] = d[i] < 0 ? -U[i] : U[i]; } });
}
void blur(const Box& b, Dense& d, Dense& t, int times, Pool* pool) {
    const int nx = b.n.x, ny = b.n.y, nz = b.n.z, sy = nx, sz = nx * ny;
    t = d;
    const auto slices = [&](const auto& f) { if (pool) pool->run(nz - 2, [&](int i) { f(i + 1); }); else for (int z = 1; z < nz - 1; ++z) f(z); };
    for (int n = 0; n < times; ++n) for (int axis = 0; axis < 3; ++axis) {
        const int s = axis == 0 ? 1 : axis == 1 ? sy : sz;
        slices([&](int z) { for (int y = 1; y < ny - 1; ++y) { const float* p = &d[size_t(z) * sz + size_t(y) * sy]; float* q = &t[size_t(z) * sz + size_t(y) * sy]; for (int x = 1; x < nx - 1; ++x) q[x] = 0.5f * p[x] + 0.25f * (p[x - s] + p[x + s]); } });
        std::swap(d, t);
    }
}
namespace {
bool same(const Block& a, const Block& b) { return !std::memcmp(a.v, b.v, sizeof a.v); }
}

const BlockPtr& full() {
    static const BlockPtr p = [] { auto b = std::make_shared<Block>(); std::fill(std::begin(b->v), std::end(b->v), int16_t(-32767)); return b; }();
    return p;
}

void Clay::redistance(const Box& b, Dense& d) { correct(b, d, nullptr); }
void Clay::soften(const Box& b, Dense& d, Dense& t, int times) { blur(b, d, t, times, nullptr); }

// --- Data ---

void Clay::read(const Blocks& from, const Box& b, Dense& out) const {
    out.assign(b.size(), kBand);
    const I3 e = b.hi();
    for (int bz = floorDiv(b.lo.z); bz <= floorDiv(e.z - 1); ++bz) for (int by = floorDiv(b.lo.y); by <= floorDiv(e.y - 1); ++by) for (int bx = floorDiv(b.lo.x); bx <= floorDiv(e.x - 1); ++bx) {
        const Block* q0 = nullptr; const Key k = keyOf(bx, by, bz);
        if (const auto it = from.find(k); it != from.end()) q0 = it->second.get();
        else if (&from == &base_) { const auto now = blocks.find(k); if (now != blocks.end()) q0 = now->second.get(); }   // base_ has only the blocks that changed.
        if (!q0) continue;
        const int x0 = std::max(b.lo.x, bx * kN), x1 = std::min(e.x, (bx + 1) * kN);
        for (int z = std::max(b.lo.z, bz * kN); z < std::min(e.z, (bz + 1) * kN); ++z) for (int y = std::max(b.lo.y, by * kN); y < std::min(e.y, (by + 1) * kN); ++y) {
            const int16_t* p = &q0->v[(z & 15) * kNN + (y & 15) * kN + (x0 & 15)];
            float* q = &out[(size_t(z - b.lo.z) * size_t(b.n.y) + size_t(y - b.lo.y)) * size_t(b.n.x) + size_t(x0 - b.lo.x)];
            for (int x = 0; x < x1 - x0; ++x) q[x] = p[x] * kBack;
        }
    }
}

namespace {
// Makes the blocks for a box of values. put() gets only the blocks that changed.
template <class F> void encode(Pool& pool, const Blocks& old, const Box& all, const Dense& d, int margin, const F& put) {
    const Box b = grown(all, -margin);
    const I3 e = b.hi(), a{floorDiv(b.lo.x), floorDiv(b.lo.y), floorDiv(b.lo.z)}, c{floorDiv(e.x - 1) + 1 - a.x, floorDiv(e.y - 1) + 1 - a.y, floorDiv(e.z - 1) + 1 - a.z};
    if (b.n.x <= 0 || b.n.y <= 0 || b.n.z <= 0) return;
    std::vector<std::pair<bool, BlockPtr>> made(size_t(c.x) * size_t(c.y) * size_t(c.z));
    pool.run(int(made.size()), [&](int i) {
        const int bx = a.x + i % c.x, by = a.y + i / c.x % c.y, bz = a.z + i / (c.x * c.y);
        const auto it = old.find(keyOf(bx, by, bz));
        Block n;
        if (it != old.end()) n = *it->second; else std::fill(std::begin(n.v), std::end(n.v), int16_t(32767));
        const int x0 = std::max(b.lo.x, bx * kN), x1 = std::min(e.x, (bx + 1) * kN);
        for (int z = std::max(b.lo.z, bz * kN); z < std::min(e.z, (bz + 1) * kN); ++z) for (int y = std::max(b.lo.y, by * kN); y < std::min(e.y, (by + 1) * kN); ++y) {
            int16_t* p = &n.v[(z & 15) * kNN + (y & 15) * kN + (x0 & 15)];
            const float* q = &d[(size_t(z - all.lo.z) * size_t(all.n.y) + size_t(y - all.lo.y)) * size_t(all.n.x) + size_t(x0 - all.lo.x)];
            for (int x = 0; x < x1 - x0; ++x) p[x] = pack(q[x]);
        }
        if (it != old.end() && same(n, *it->second)) return;
        bool air = true, clay = true;
        for (int16_t v : n.v) { air &= v == 32767; clay &= v == -32767; }
        if (air && it == old.end()) return;
        made[size_t(i)] = {true, air ? nullptr : clay ? full() : std::make_shared<Block>(n)};
    });
    for (size_t i = 0; i < made.size(); ++i) if (made[i].first) put(keyOf(a.x + int(i) % c.x, a.y + int(i) / c.x % c.y, a.z + int(i) / (c.x * c.y)), std::move(made[i].second));
}
}

void Clay::write(const Box& b, const Dense& d, int margin) { encode(pool, blocks, b, d, margin, [this](Key k, BlockPtr p) { put(k, std::move(p)); }); }

void Clay::put(Key k, BlockPtr b) {
    const auto it = blocks.find(k);
    BlockPtr old = it == blocks.end() ? nullptr : it->second;
    if (old == b) return;
    // The surface of a block needs two values from its neighbours. Thus a change near a side also changes the neighbour.
    int lo[3] = {kN, kN, kN}, hi[3] = {-1, -1, -1};
    for (int i = 0; i < kN * kNN; ++i) if ((old ? old->v[i] : 32767) != (b ? b->v[i] : 32767)) {
        const int p[3] = {i % kN, i / kN % kN, i / kNN};
        for (int a = 0; a < 3; ++a) { lo[a] = std::min(lo[a], p[a]); hi[a] = std::max(hi[a], p[a]); }
    }
    const I3 c = cellOf(k);
    for (int z = lo[2] < 2 ? -1 : 0; z <= (hi[2] > 13); ++z) for (int y = lo[1] < 2 ? -1 : 0; y <= (hi[1] > 13); ++y) for (int x = lo[0] < 2 ? -1 : 0; x <= (hi[0] > 13); ++x) dirty_.insert(keyOf(c.x + x, c.y + y, c.z + z));
    if (stepping_) now_.old.emplace(k, old);     // Only the first value stays.
    if (drawing_) base_.emplace(k, old);
    if (!tints.empty() || stroke_.ink[3] || ink[3]) moved_.emplace(k, old);
    if (!packs_.empty()) { const I3 c = cellOf(k); unsaved_.insert(keyOf(c.x >> 4, c.y >> 4, c.z >> 4)); }
    surface_ += b && b != full(); surface_ -= old && old != full();
    if (b) blocks[k] = std::move(b); else if (it != blocks.end()) blocks.erase(it);
}

void Clay::allChanged() {
    all_dirty_ = true; packs_.clear(); surface_ = 0;
    for (const auto& [k, b] : blocks) surface_ += b != full();
}

void Clay::clear() { blocks.clear(); mask.clear(); tints.clear(); moved_.clear(); cover_.clear(); hollow = {}; undo_.clear(); redo_.clear(); drawing_ = stepping_ = false; allChanged(); }

void Clay::ball(V3 centre, float radius) {
    const V3 c = grid(centre); const float r = radius / step;
    const Box all = around(c, c, r + kBand);
    for (int bz = floorDiv(all.lo.z); bz <= floorDiv(all.hi().z); ++bz) {       // One layer of blocks after the other, because a large box needs much memory.
        Box b = all; b.lo.z = bz * kN; b.n.z = kN;
        Dense d; read(blocks, b, d);
        pool.run(b.n.z, [&](int z) { size_t i = size_t(z) * size_t(b.n.x) * size_t(b.n.y); for (int y = 0; y < b.n.y; ++y) for (int x = 0; x < b.n.x; ++x, ++i) d[i] = std::min(d[i], (V3{float(b.lo.x + x), float(b.lo.y + y), float(b.lo.z + z)} - c).length() - r); });
        write(b, d);
    }
    moved_.clear();
}

float Clay::at(V3 g) const { return Reader(blocks).line(g); }

// --- Undo ---

void Clay::startStep() { now_ = {{}, step, origin, hollow, {}, {}}; stepping_ = true; }
void Clay::endStep() {
    // After a cut through all of the clay, blocks without clay can stay. Then the sculpture must be empty. The first block with clay stops the search.
    if (!blocks.empty() && !now_.old.empty() && std::none_of(blocks.begin(), blocks.end(), [](const auto& b) { return b.second == full() || std::any_of(std::begin(b.second->v), std::end(b.second->v), [](int16_t v) { return v < 0; }); })) for (auto& [k, b] : Blocks(blocks)) put(k, nullptr);
    if (!now_.old.empty()) for (auto& [k, s] : Shades(mask)) if (!blocks.count(k)) putShade(k, nullptr);   // A mask without clay. The file does not keep it.
    if (!now_.old.empty()) for (auto& [k, s] : Tints(tints)) if (!blocks.count(k)) putTint(k, nullptr);
    moved_.clear();
    stepping_ = false;
    for (auto it = now_.old.begin(); it != now_.old.end();) { const auto b = blocks.find(it->first); if ((b == blocks.end() ? nullptr : b->second) == it->second) it = now_.old.erase(it); else ++it; }
    for (auto it = now_.shades.begin(); it != now_.shades.end();) { const auto b = mask.find(it->first); if ((b == mask.end() ? nullptr : b->second) == it->second) it = now_.shades.erase(it); else ++it; }
    for (auto it = now_.tints.begin(); it != now_.tints.end();) { const auto b = tints.find(it->first); if ((b == tints.end() ? nullptr : b->second) == it->second) it = now_.tints.erase(it); else ++it; }
    if (now_.old.empty() && now_.shades.empty() && now_.tints.empty() && now_.step == step && now_.origin == origin && now_.hollow == hollow) return;
    undo_.push_back(std::move(now_));
    redo_.clear();
    const auto size = [](const Step& s) { return s.old.size() + s.shades.size() / 2 + s.tints.size() / 4; };
    size_t n = 0, keep = 0;                      // Approximately 160 MB for the old blocks
    while (keep < undo_.size() && keep < 100 && (keep == 0 || n + size(undo_[undo_.size() - 1 - keep]) < 20000)) n += size(undo_[undo_.size() - 1 - keep++]);
    undo_.erase(undo_.begin(), undo_.end() - ptrdiff_t(keep));
}
bool Clay::swapStep(std::vector<Step>& from, std::vector<Step>& to) {
    if (drawing_) end();
    if (from.empty()) return false;
    Step s = std::move(from.back()); from.pop_back();
    startStep();
    const bool moved = s.step != step || s.origin.x != origin.x || s.origin.y != origin.y || s.origin.z != origin.z;
    for (auto& [k, b] : s.old) put(k, b);
    for (auto& [k, b] : s.shades) putShade(k, b);
    for (auto& [k, b] : s.tints) putTint(k, b);
    moved_.clear();
    step = s.step; origin = s.origin; hollow = s.hollow;
    if (moved) allChanged();
    stepping_ = false;
    to.push_back(std::move(now_));
    return true;
}
bool Clay::undo() { return swapStep(undo_, redo_); }
bool Clay::redo() { return swapStep(redo_, undo_); }

// --- Strokes ---

Pose Clay::toGrid(const Pose& p) const { Pose q = p; q.at = grid(p.at); q.radius = std::clamp(p.radius / step, 1.5f, 72.f); return q; }
V3 Clay::way(const Copy& k, V3 v) const { if (k.flip) v.x = -v.x; return {k.c * v.x - k.s * v.y, k.s * v.x + k.c * v.y, v.z}; }
V3 Clay::spot(const Copy& k, V3 g) const {
    const V3 m{(stroke_.axis_x - origin.x) / step, (stroke_.axis_y - origin.y) / step, 0};
    if (k.flip) g.x = 2 * (stroke_.mirror_x - origin.x) / step - g.x;
    return m + way({false, k.c, k.s}, g - m);
}
V3 Clay::unspot(const Copy& k, V3 g) const {
    const V3 m{(stroke_.axis_x - origin.x) / step, (stroke_.axis_y - origin.y) / step, 0};
    g = m + way({false, k.c, -k.s}, g - m);
    if (k.flip) g.x = 2 * (stroke_.mirror_x - origin.x) / step - g.x;
    return g;
}
Pose Clay::at(const Copy& k, const Pose& p) const {
    Pose q = p; q.at = spot(k, p.at); const Copy turn{false, k.c, k.s};
    // A turn stays a turn if one more axis changes its sign. The tips are symmetric, so this gives the same shape.
    if (k.flip) q.turn = {{p.turn.x.x, -p.turn.x.y, -p.turn.x.z}, {-p.turn.y.x, p.turn.y.y, p.turn.y.z}, {-p.turn.z.x, p.turn.z.y, p.turn.z.z}};
    q.turn = {way(turn, q.turn.x), way(turn, q.turn.y), way(turn, q.turn.z)};
    return q;
}
std::vector<Pose> Clay::all(const Pose& p) const { std::vector<Pose> c; for (const Copy& k : copies_) c.push_back(at(k, p)); return c; }

// The boxes around the places of the brush. Boxes that touch become one box, so that the result is symmetric. With many places, one box
// for all of them can be too large. Then the places change the clay one after the other.
std::vector<Clay::Places> Clay::groups(const std::vector<Pose>& c, float more) const {
    std::vector<Places> l; for (size_t i = 0; i < c.size(); ++i) l.push_back({around(c[i].at, c[i].at, more), {int(i)}});
    for (size_t i = 0; i < l.size(); ++i) for (size_t j = i + 1; j < l.size(); ++j) {
        const Box &a = l[i].box, &b = l[j].box; const I3 p = a.hi(), q = b.hi();
        if (p.x < b.lo.x || q.x < a.lo.x || p.y < b.lo.y || q.y < a.lo.y || p.z < b.lo.z || q.z < a.lo.z) continue;
        const I3 o{std::min(a.lo.x, b.lo.x), std::min(a.lo.y, b.lo.y), std::min(a.lo.z, b.lo.z)}, e{std::max(p.x, q.x), std::max(p.y, q.y), std::max(p.z, q.z)};
        const Box one{o, {e.x - o.x, e.y - o.y, e.z - o.z}};
        if (c.size() > 2 && one.size() > std::max(size_t(300000), 2 * (a.size() + b.size()))) continue;
        l[i].box = one; l[i].who.insert(l[i].who.end(), l[j].who.begin(), l[j].who.end()); l.erase(l.begin() + ptrdiff_t(j)); j = i;   // Examine all others again.
    }
    return l;
}
void Clay::each(const std::vector<Pose>& c, int margin, const std::function<void(const Box&, Dense&)>& change) {
    for (Places& g : groups(c, c[0].radius + float(margin))) {
        who_ = std::move(g.who); Dense d; read(blocks, g.box, d); const Dense safe = guard(blocks, g.box, &pool), was = safe.empty() ? Dense() : d;
        change(g.box, d);
        for (size_t k = 0; k < safe.size(); ++k) d[k] = was[k] + (d[k] - was[k]) * (1 - safe[k]);
        write(g.box, d, 1);
    }
}

void Clay::begin(const Stroke& s) {
    if (drawing_) end();
    stroke_ = s; first_ = true; has_plane_ = false; saved_ = 0; drawing_ = true;
    base_.clear(); tint_base_.clear(); tool_.clear(); tool_surface_ = 0; copies_.clear();
    const int n = std::clamp(s.around, 1, 32);
    for (int i = 0; i < n; ++i) { const double a = 2 * 3.14159265358979 * i / n; for (int f = 0; f < (s.mirror ? 2 : 1); ++f) copies_.push_back({f == 1, float(std::cos(a)), float(std::sin(a))}); }
    startStep();
}
void Clay::end() {
    if (!drawing_) return;
    drawing_ = false; cover_.clear();
    if (stroke_.tool != Tool::Mask && stroke_.tool != Tool::Paint && stroke_.tool != Tool::Blend && ((stroke_.tool != Tool::Clay && stroke_.tool != Tool::Move) || !mask.empty())) {
        // Clay adds no error, because it uses the start of the stroke. Only the soft border of a mask has an error. The other tools change the distances a little each time.
        std::vector<Key> k;
        for (auto& b : now_.old) k.push_back(b.first);
        repair(stroke_.tool == Tool::Clay || stroke_.tool == Tool::Move ? besideMask(k) : k); follow(true);
    }
    base_.clear(); tint_base_.clear(); tool_.clear(); tool_surface_ = 0;
    endStep();
}

void Clay::move(const Pose& pose) {
    if (!drawing_) return;
    const Pose p = toGrid(pose);
    if (first_) { last_ = p; }
    if (stroke_.tool == Tool::Clay) {
        // A long movement has some parts, because one box for all of it needs much memory. After a jump of the position, the stroke starts again.
        const Pose a = last_; const float way = (p.at - a.at).length(); const int n = way < 8000 ? std::max(1, int(std::ceil(way / std::max(48.f, p.radius)))) : 0;
        for (int i = 1; i < n; ++i) { Pose q = p; const float t = float(i) / float(n); q.at = a.at + (p.at - a.at) * t; q.radius = a.radius + (p.radius - a.radius) * t; stamp(last_, q); last_ = q; }
        stamp(n ? last_ : p, p); last_ = p; first_ = false;
        if (tool_surface_ > kMostTool) { base_.clear(); tint_base_.clear(); tool_.clear(); tool_surface_ = 0; }   // The shape of a long stroke needs as much memory as the clay. The next part of it is a new shape in the same step.
        return;
    }
    if (stroke_.tool == Tool::Mask) { paint(last_, p); last_ = p; first_ = false; return; }
    if (stroke_.tool == Tool::Paint) { color(last_, p); last_ = p; first_ = false; return; }
    if (stroke_.tool == Tool::Move) { if (!first_) drag(p); first_ = false; return; }
    const float way = (p.at - last_.at).length();
    if (stroke_.tool == Tool::Nudge) {          // Each change makes the surface a little smoother, so a very small movement waits for the next one.
        if (!first_ && way < std::min(0.5f, p.radius * 0.1f)) return;
        push_ = (p.at - last_.at) * (1.f / float(std::clamp(int(std::ceil(way / std::max(1.f, p.radius * 0.35f))), 1, 8)));
    }
    // A fast movement of the hand must not leave holes.
    const int n = std::clamp(int(std::ceil(way / std::max(1.f, p.radius * 0.35f))), 1, 8);
    for (int i = 1; i <= n; ++i) {
        Pose q = p; const float t = float(i) / float(n);
        q.at = last_.at + (p.at - last_.at) * t;
        if (stroke_.tool == Tool::Blend) { blendColors(q, p.strength / float(n)); continue; }
        if (stroke_.tool >= Tool::Build || (stroke_.tool == Tool::Smooth && stroke_.reverse)) surface(q, p.strength / float(n)); else dab(q, p.strength / float(n));
        follow(true);
    }
    last_ = p; first_ = false;
}

// The full stroke is one shape. The result is always "clay at the start, together with this shape".
// Thus it does not grow while the hand stays at one position.
void Clay::stamp(const Pose& a, const Pose& b) {
    const bool ball = stroke_.tip == Tip::Ball;
    const float r = std::max(a.radius, b.radius), k = ball ? std::min(kBand * 0.9f, b.radius * 0.35f) : 0;
    const auto shape = [&](const Pose& p, const Pose& q) {
        const V3 lo{std::min(p.at.x, q.at.x), std::min(p.at.y, q.at.y), std::min(p.at.z, q.at.z)}, hi{std::max(p.at.x, q.at.x), std::max(p.at.y, q.at.y), std::max(p.at.z, q.at.z)};
        const Box box = around(lo, hi, (ball ? r : r * 1.42f) + kBand);
        Dense d; read(tool_, box, d);
        const V3 way = q.at - p.at; const float l = way.dot(way);
        const int n = ball ? 1 : std::clamp(int(std::ceil(std::sqrt(l) / std::max(0.7f, r * 0.12f))), 1, 24);
        pool.run(box.n.z, [&](int z) {
            size_t i = size_t(z) * size_t(box.n.x) * size_t(box.n.y);
            for (int y = 0; y < box.n.y; ++y) for (int x = 0; x < box.n.x; ++x, ++i) {
                const V3 c = V3{float(box.lo.x + x), float(box.lo.y + y), float(box.lo.z + z)} - p.at;
                if (ball) { const float t = l > 0 ? std::clamp(c.dot(way) / l, 0.f, 1.f) : 1; d[i] = std::min(d[i], (c - way * t).length() - (p.radius + (q.radius - p.radius) * t)); continue; }
                for (int j = 1; j <= n; ++j) {
                    const float t = float(j) / float(n), h = (p.radius + (q.radius - p.radius) * t) * 0.8f;
                    const V3 m = q.turn.back(c - way * t);
                    float e;
                    if (stroke_.tip == Tip::Cube) {
                        const V3 w{std::fabs(m.x) - h, std::fabs(m.y) - h, std::fabs(m.z) - h};
                        e = V3{std::max(w.x, 0.f), std::max(w.y, 0.f), std::max(w.z, 0.f)}.length() + std::min(0.f, std::max({w.x, w.y, w.z}));
                    } else {                                // The axis is Z.
                        const float u = std::hypot(m.x, m.y) - h, v = std::fabs(m.z) - h;
                        e = std::hypot(std::max(u, 0.f), std::max(v, 0.f)) + std::min(0.f, std::max(u, v));
                    }
                    d[i] = std::min(d[i], e);
                }
            }
        });
        keepShape(box, d);
        return box;
    };
    follow(true);
    std::vector<Box> boxes; for (const Copy& c : copies_) boxes.push_back(shape(at(c, a), at(c, b)));
    for (const Box& box : boxes) {
        Dense f, s; read(base_, box, f); read(tool_, box, s); const Dense safe = guard(base_, box, &pool);
        Dense start = tints.empty() && !stroke_.ink[3] ? Dense() : f;
        pool.run(box.n.z, [&](int z) {
            const size_t m = size_t(box.n.x) * size_t(box.n.y);
            for (size_t i = size_t(z) * m; i < size_t(z + 1) * m; ++i) { const float o = stroke_.reverse ? -blend(-f[i], s[i], k) : blend(f[i], s[i], k); f[i] = safe.empty() ? o : std::clamp(f[i], -kBand, kBand) + (std::clamp(o, -kBand, kBand) - f[i]) * (1 - safe[i]); }
        });
        write(box, f); tintShape(box, start, s, safe, !stroke_.reverse);
    }
}

void Clay::keepShape(const Box& b, const Dense& d) {
    encode(pool, tool_, b, d, 0, [&](Key key, BlockPtr v) { const auto was = tool_.find(key); tool_surface_ -= was != tool_.end() && was->second != full(); tool_surface_ += v && v != full(); if (v) tool_[key] = std::move(v); else tool_.erase(key); });
}

bool Clay::normalAt(V3 c, float r, V3& point, V3& normal) const {
    const Box b = around(c, c, r + 1);
    Dense d; read(blocks, b, d);
    const int sy = b.n.x, sz = b.n.x * b.n.y;
    V3 p, n; float sum = 0;
    for (int z = 1; z < b.n.z - 1; ++z) for (int y = 1; y < b.n.y - 1; ++y) for (int x = 1; x < b.n.x - 1; ++x) {
        const size_t i = size_t(z) * sz + size_t(y) * sy + x;
        if (std::fabs(d[i]) >= 1) continue;
        const V3 g{float(b.lo.x + x), float(b.lo.y + y), float(b.lo.z + z)}, v = g - c;
        const float w = fall(v.dot(v) / (r * r)) * (1 - std::fabs(d[i]));
        if (w <= 0) continue;
        const V3 s{(d[i + 1] - d[i - 1]) * 0.5f, (d[i + sy] - d[i - sy]) * 0.5f, (d[i + sz] - d[i - sz]) * 0.5f};
        n = n + s * w; p = p + (g - s * d[i]) * w; sum += w;
    }
    const float l = n.length();
    if (sum < 1e-3f || l < 0.05f * sum) return false;
    point = p * (1 / sum); normal = n * (1 / l);
    return true;
}

// back() gives the old position of each point.
void Clay::warp(const Box& b, const Blocks& base, const std::function<V3(V3)>& back, int margin) {
    follow(true); const Box in = grown(b, 2);
    Dense d, o(b.size()); read(base, in, d);
    const Sample s(d, in); const Dense safe = guard(base, b, &pool);
    pool.run(b.n.z, [&](int z) {
        size_t i = size_t(z) * size_t(b.n.x) * size_t(b.n.y);
        for (int y = 0; y < b.n.y; ++y) for (int x = 0; x < b.n.x; ++x, ++i) {
            const V3 g{float(b.lo.x + x), float(b.lo.y + y), float(b.lo.z + z)}, v = safe.empty() ? back(g) : safe[i] >= 1 ? V3() : back(g) * (1 - safe[i]);
            o[i] = v.x == 0 && v.y == 0 && v.z == 0 ? d[(size_t(z + 2) * size_t(in.n.y) + size_t(y + 2)) * size_t(in.n.x) + size_t(x + 2)] : s(g + v);
        }
    });
    correct(b, o, &pool);
    write(b, o, margin);
    if (tints.empty()) { moved_.clear(); return; }
    // The color moves in the same way as the surface.
    const bool stroke = &base == &base_; const Box c = grown(b, -margin); const I3 e = c.hi(); std::vector<Key> keys;   // All blocks: on a plane, only the color moves.
    for (int z = floorDiv(c.lo.z); z <= floorDiv(e.z - 1); ++z) for (int y = floorDiv(c.lo.y); y <= floorDiv(e.y - 1); ++y) for (int x = floorDiv(c.lo.x); x <= floorDiv(e.x - 1); ++x) if (const Key k = keyOf(x, y, z); blocks.count(k) || tints.count(k)) keys.push_back(k);
    settle(keys, 3, [&] { return [&, old = stroke ? Ink(base_, tint_base_, &blocks, &tints) : Ink(moved_, tints, &blocks), now = Ink(moved_, tints, &blocks)](I3 p, float* q) mutable {
        if (p.x < c.lo.x || p.y < c.lo.y || p.z < c.lo.z || p.x >= e.x || p.y >= e.y || p.z >= e.z) return now.get(p.x, p.y, p.z, q);
        const V3 g{float(p.x), float(p.y), float(p.z)}; const float k = safe.empty() ? 1 : 1 - safe[(size_t(p.z - b.lo.z) * size_t(b.n.y) + size_t(p.y - b.lo.y)) * size_t(b.n.x) + size_t(p.x - b.lo.x)];
        return k <= 0 ? old.get(p.x, p.y, p.z, q) : old.line(g + back(g) * k, q);
    }; });
    moved_.clear();
}

// The tools that work while the hand holds the trigger
void Clay::dab(const Pose& p, float amount) {
    const float r = p.radius;
    const std::vector<Pose> c = all(p);
    const float sign = stroke_.reverse ? -1.f : 1.f;
    const auto weightAt = [&](V3 g) { float w = 0; for (int j : who_) { const V3 v = g - c[size_t(j)].at; w = std::max(w, fall(v.dot(v) / (r * r))); } return w; };
    if (stroke_.tool == Tool::Smooth) {
        const float s = std::min(1.f, amount * 24);
        const int times = std::clamp(int(r / 6), 1, 4);
        each(c, times + 2, [&](const Box& b, Dense& d) {
            Dense o = d, t; blur(b, d, t, times, &pool);
            points(pool, b, [&](size_t i, V3 g) { d[i] = o[i] + (d[i] - o[i]) * std::min(1.f, weightAt(g) * 1.5f) * s; });
        });
        return;
    }
    if (stroke_.tool == Tool::Flatten) {
        if (!has_plane_) {                      // The first contact gives the plane for the full stroke.
            V3 at0, n0; if (!normalAt(p.at, r, at0, n0)) return;
            has_plane_ = true;
            plane_.assign(copies_.size(), at0); plane_normal_.assign(copies_.size(), n0);
            for (size_t j = 0; j < copies_.size(); ++j) { plane_[j] = spot(copies_[j], at0); plane_normal_[j] = way(copies_[j], n0); }
        }
        const float s = std::min(1.f, amount * 16);
        each(c, 2, [&](const Box& b, Dense& d) {
            points(pool, b, [&](size_t i, V3 g) {
                float sum = 0;
                for (int j : who_) {
                    const size_t k = size_t(j); const V3 v = g - c[k].at; const float w = std::min(1.f, 2 * fall(v.dot(v) / (r * r))) * s;
                    if (w <= 0) continue;
                    const float h = std::clamp((g - plane_[k]).dot(plane_normal_[k]), -kBand, kBand);
                    // It removes all clay above the plane. Below the plane, it fills only small holes near the surface.
                    sum += h > d[i] ? (h - d[i]) * w : (h - d[i]) * w * 0.5f * std::max(0.f, 1 - d[i] / 3);
                }
                d[i] += sum;
            });
        });
        return;
    }
    saved_ += amount;
    const auto inflate = [&](float most, bool narrow) {
        each(c, int(kBand) + 2, [&](const Box& b, Dense& d) {
            points(pool, b, [&](size_t i, V3 g) { float w = weightAt(g); if (narrow) w = w * w * w; d[i] = std::clamp(d[i] - most * w, -kBand, kBand); });
            correct(b, d, &pool);
        });
    };
    const auto pull = [&](const auto& back) {
        for (Places& g : groups(c, r + 1)) { who_ = std::move(g.who); warp(g.box, blocks, back); }
    };
    if (stroke_.tool == Tool::Inflate) {
        const float speed = 1.1f * r;           // Grid steps for each second
        for (int i = 0; i < 6 && saved_ * speed >= 0.5f; ++i) { const float a = std::min(1.2f, saved_ * speed); inflate(a * sign, false); saved_ -= a / speed; }
        return;
    }
    if (stroke_.tool == Tool::Twist) {
        const float speed = 2.2f, least = std::min(0.12f, 1.2f / r);
        for (int i = 0; i < 6 && saved_ * speed >= least; ++i) {
            const float a = std::min(0.16f, saved_ * speed); saved_ -= a / speed;
            const auto back = [&](V3 g) {
                V3 sum;
                for (int i : who_) {
                    const size_t j = size_t(i); const V3 v = g - c[j].at; const float w = fall(v.dot(v) / (r * r));
                    if (w <= 0) continue;
                    const float t = -a * w * sign * (copies_[j].flip ? -1.f : 1.f); const V3 k = way(copies_[j], p.turn.z);   // The other side turns in the opposite direction.
                    sum = sum + k.cross(v) * std::sin(t) + (k * k.dot(v) - v) * (1 - std::cos(t));
                }
                return sum;
            };
            pull(back);
        }
        return;
    }
    // Pinch and Crease pull the clay to the centre, along the surface. Crease also presses a line into it.
    const bool crease = stroke_.tool == Tool::Crease;
    const float speed = crease ? 2.f : 2.6f, least = std::min(0.1f, 1.6f / r);
    for (int i = 0; i < 6 && saved_ * speed >= least; ++i) {
        const float a = std::min(0.14f, saved_ * speed); saved_ -= a / speed;
        V3 at, n;
        if (!normalAt(p.at, r, at, n)) return;
        const float part = crease ? a : a * sign;
        const auto back = [&](V3 g) {
            V3 sum;
            for (int i : who_) {
                const size_t j = size_t(i); const V3 v = g - c[j].at; const float w = fall(v.dot(v) / (r * r));
                if (w <= 0) continue;
                const V3 m = way(copies_[j], n);
                sum = sum + (v - m * v.dot(m)) * (part * w);
            }
            return sum;
        };
        pull(back);
        if (crease) inflate(-std::min(1.2f, a * r * 0.45f) * sign, true);
    }
}

// Move: the brush holds the clay, and the clay follows the hand. Each large movement has some smaller steps,
// because one large step can fold the clay.
void Clay::drag(const Pose& p) {
    Pose q = p; q.radius = last_.radius;
    const float way = (q.at - last_.at).length(), r = last_.radius;
    const V3 a = last_.turn.x, b = q.turn.x, c = last_.turn.z, d = q.turn.z;
    const float turn = std::max((a - b).length(), (c - d).length());
    if (way < 0.02f && turn < 0.002f) return;
    const int n = std::clamp(int(std::ceil(std::max(way / (r * 0.3f), turn / 0.3f))), 1, 12);
    if (n == 1) { applyDrag(last_, q); if (way > r * 0.15f || turn > 0.15f) { base_.clear(); tint_base_.clear(); last_ = q; } return; }
    const Pose start = last_;
    for (int i = 1; i <= n; ++i) {
        Pose m = q; const float t = float(i) / float(n);
        m.at = start.at + (q.at - start.at) * t;
        if (i < n) {                            // An approximate turn between the two
            V3 x = start.turn.x + (q.turn.x - start.turn.x) * t, z = start.turn.z + (q.turn.z - start.turn.z) * t;
            if (z.length() < 0.1f || x.length() < 0.1f) { x = q.turn.x; z = q.turn.z; }
            z = z * (1 / z.length()); x = x - z * x.dot(z); x = x * (1 / std::max(1e-6f, x.length()));
            m.turn = {x, z.cross(x), z};
        }
        applyDrag(last_, m);
        base_.clear(); tint_base_.clear(); last_ = m;
    }
}

void Clay::applyDrag(const Pose& from, const Pose& p) {
    const float r = from.radius;
    struct Side { V3 at, to; M3 a, b; };
    std::vector<Side> s; const std::vector<Pose> c = all(from);
    for (size_t j = 0; j < c.size(); ++j) { const Pose t = at(copies_[j], p); s.push_back({c[j].at, t.at, c[j].turn, t.turn}); }
    std::vector<Side> near = s;                 // The places that have an effect in the box
    const auto shift = [&](V3 g) {              // The movement of the point that was at g
        V3 sum;
        for (const Side& k : near) {
            const V3 v = g - k.at; const float q = v.dot(v) / (r * r);
            if (q >= 1) continue;
            const float w = std::min(1.f, 1.35f * fall(q * 0.9f + 0.1f * q * q));
            sum = sum + (k.to + k.b * k.a.back(v) - g) * w;
        }
        return sum;
    };
    const auto back = [&](V3 g) {
        V3 v = shift(g) * -1.f;
        if (v.x == 0 && v.y == 0 && v.z == 0) return v;
        for (int i = 0; i < 4; ++i) v = shift(g + v) * -1.f;
        return v;
    };
    if (c.size() <= 2) { for (const Places& g : groups(c, r + 1)) warp(g.box, base_, back); return; }
    // All places start with the same clay, so boxes that overlap give the same values. Only the values near the side of a box are not exact.
    for (const Pose& q : c) { near.clear(); for (const Side& k : s) if ((k.at - q.at).length() < r * 2.8f + 4 * kBand) near.push_back(k); warp(around(q.at, q.at, r + 1 + kBand + 2), base_, back, int(kBand) + 3); }
}
}
