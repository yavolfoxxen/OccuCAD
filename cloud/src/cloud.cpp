// SPDX-License-Identifier: LGPL-2.1-or-later
// Blocks, selection and undo.
#include "cloud.h"
#include "tree.h"
#include <cfloat>
#include <numeric>
#include <random>
namespace occucloud {
namespace {
constexpr size_t kBlock = 16384, kMostBlocks = 160;
float boxDist2(const Block& b, const V3& p) {
    const float x = std::max({b.lo.x - p.x, 0.f, p.x - b.hi.x}), y = std::max({b.lo.y - p.y, 0.f, p.y - b.hi.y}), z = std::max({b.lo.z - p.z, 0.f, p.z - b.hi.z});
    return x * x + y * y + z * z;
}
}
Cloud::Cloud() = default;
Cloud::~Cloud() = default;

void Cloud::set(std::vector<V3> p, std::vector<Color> c, Task& t) {
    pos = std::move(p);
    has_color = !c.empty();
    rgb = std::move(c);
    cls.clear();
    origin = {};
    info = {};
    info.in_file = pos.size();
    build(nullptr, t);
}

// Moves the points that are very far from the others to the end of the list. Gives the number of the other points.
// The display keeps each position as a part of the size of its block. Thus a far point must not share a block with the scan.
static size_t farToEnd(const std::vector<V3>& pos, std::vector<uint32_t>& id) {
    const size_t n = pos.size(), step = n / 100000 + 1;
    double mid[3], size = 0;
    std::vector<float> v;
    for (int d = 0; d < 3; ++d) {   // The range of 98 percent of the points
        v.clear();
        for (size_t i = 0; i < n; i += step) v.push_back(pos[i][d]);
        const auto a = v.begin() + ptrdiff_t(v.size() / 100), b = v.end() - 1 - ptrdiff_t(v.size() / 100);
        std::nth_element(v.begin(), a, v.end());
        const double lo = *a;
        std::nth_element(v.begin(), b, v.end());
        mid[d] = (lo + *b) / 2;
        size = std::max(size, *b - lo);
    }
    return size_t(std::stable_partition(id.begin(), id.end(), [&](uint32_t i) {
        for (int d = 0; d < 3; ++d) if (std::abs(pos[i][d] - mid[d]) > 4 * size) return false;
        return true;
    }) - id.begin());
}

// Divides the points at the middle of the longest side until each block is small. In a block, the sequence is random:
// then the first part of a block is a thinner copy of it. The display uses this for blocks that are far away.
void Cloud::build(std::vector<uint8_t>* raw, Task& t) {
    if (pos.empty()) throw Error("The file has no points.");
    const size_t n = pos.size(), limit = std::max(kBlock, n / kMostBlocks);
    std::vector<uint32_t> id(n);
    std::iota(id.begin(), id.end(), 0u);
    blocks.clear();
    struct Part { size_t a, b; };
    const size_t near = farToEnd(pos, id);
    std::vector<Part> todo;
    if (near < n) todo.push_back({near, n});
    if (near) todo.push_back({0, near});
    std::minstd_rand rnd(7);
    size_t done = 0;
    while (!todo.empty()) {
        const Part s = todo.back();
        todo.pop_back();
        V3 lo{FLT_MAX, FLT_MAX, FLT_MAX}, hi{-FLT_MAX, -FLT_MAX, -FLT_MAX};
        for (size_t i = s.a; i < s.b; ++i) {
            const V3& p = pos[id[i]];
            lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
            hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
        }
        if (s.b - s.a <= limit) {
            std::shuffle(id.begin() + s.a, id.begin() + s.b, rnd);
            blocks.push_back({uint32_t(s.a), uint32_t(s.b - s.a), lo, hi});
            done += s.b - s.a;
            t.at(0.8f * float(done) / float(n));
            continue;
        }
        const float x = hi.x - lo.x, y = hi.y - lo.y, z = hi.z - lo.z;
        const int d = x >= y && x >= z ? 0 : y >= z ? 1 : 2;
        const size_t m = (s.a + s.b) / 2;
        std::nth_element(id.begin() + s.a, id.begin() + m, id.begin() + s.b, [&](uint32_t a, uint32_t b) { return pos[a][d] < pos[b][d]; });
        todo.push_back({m, s.b});
        todo.push_back({s.a, m});
    }
    auto sort = [&](auto& v) {
        if (v.empty()) return;
        std::remove_reference_t<decltype(v)> o(n);
        for (size_t i = 0; i < n; ++i) o[i] = v[id[i]];
        v.swap(o);
    };
    sort(pos); sort(rgb); sort(cls);
    if (raw && !raw->empty()) { sort(*raw); state = std::move(*raw); } else state.assign(n, 0);
    alive_ = n;
    selected_ = size_t(std::count(state.begin(), state.end(), uint8_t(kSelected)));
    dirty.assign(blocks.size(), kShapeChanged);
    steps_.clear(); at_ = 0; depth_ = 0; open_ = {}; clip_ = false;
    tree_.reset(); away_.clear();
    estimateSpacing();
    t.at(0.85f);
    if (!has_color) { rgb.assign(n, {}); shade(t); }
    t.at(1.f);
}

// On a flat surface, the distance to neighbour k is approximately s * sqrt(k / pi). s is the distance between points.
void Cloud::estimateSpacing() {
    std::vector<float> r;
    const size_t step = std::max<size_t>(1, blocks.size() / 12);
    for (size_t b = 0; b < blocks.size(); b += step) {
        const Block& k = blocks[b];
        std::vector<float> d(k.count);
        for (uint32_t q = 0; q < std::min(k.count, 24u); ++q) {
            for (uint32_t i = 0; i < k.count; ++i) d[i] = dist2(pos[k.first + i], pos[k.first + q]);
            const size_t m = std::min<size_t>(8, d.size() - 1);
            std::nth_element(d.begin(), d.begin() + m, d.end());
            if (m) r.push_back(std::sqrt(d[m]) * std::sqrt(3.14159265f / float(m)));
        }
    }
    if (r.empty()) { spacing_ = 1; return; }
    std::nth_element(r.begin(), r.begin() + r.size() / 2, r.end());
    spacing_ = r[r.size() / 2];
    if (!(spacing_ > 0)) {   // Many points are at the same position.
        D3 lo, hi;
        bounds(lo, hi);
        spacing_ = std::max(1e-3, length(hi - lo) / std::sqrt(double(size())));
    }
}

void Cloud::bounds(D3& lo, D3& hi, bool chosen) const {
    lo = {DBL_MAX, DBL_MAX, DBL_MAX}; hi = {-DBL_MAX, -DBL_MAX, -DBL_MAX};
    for (size_t i = 0; i < pos.size(); ++i) {
        if (state[i] & kDeleted || (chosen && state[i] != kSelected)) continue;
        const V3& p = pos[i];
        lo = {std::min(lo.x, double(p.x)), std::min(lo.y, double(p.y)), std::min(lo.z, double(p.z))};
        hi = {std::max(hi.x, double(p.x)), std::max(hi.y, double(p.y)), std::max(hi.z, double(p.z))};
    }
    if (lo.x > hi.x) lo = hi = {};
}

std::map<int, size_t> Cloud::classCounts() const {
    std::map<int, size_t> out;
    for (size_t i = 0; i < cls.size(); ++i) if (!(state[i] & kDeleted)) ++out[cls[i]];
    return out;
}

std::vector<uint32_t> Cloud::living() const {
    std::vector<uint32_t> out;
    out.reserve(alive_);
    for (size_t i = 0; i < state.size(); ++i) if (!(state[i] & kDeleted)) out.push_back(uint32_t(i));
    return out;
}

std::vector<uint32_t> Cloud::chosen() const {
    std::vector<uint32_t> out;
    if (!selected_) return living();
    out.reserve(selected_);
    for (size_t i = 0; i < state.size(); ++i) if (state[i] == kSelected) out.push_back(uint32_t(i));
    return out;
}

const Tree& Cloud::tree(Task& t) const {
    if (!tree_) tree_ = std::make_unique<Tree>(pos, living(), t.threads);
    return *tree_;
}

// --- Selection ---

bool Cloud::hidden(const V3& p) const { return clip_ && dot(D3(p) - clip_p_, clip_n_) > 0; }
void Cloud::clip(bool on, D3 p, D3 n) { clip_ = on; clip_p_ = p; clip_n_ = unit(n); }

template <class Test, class Near> void Cloud::select(Mode m, Near near, Test test) {
    std::vector<uint32_t> flip;
    for (const Block& b : blocks) {
        const bool in = near(b);
        if (!in && m != Mode::Replace) continue;
        for (uint32_t i = b.first; i < b.first + b.count; ++i) {
            if (state[i] & kDeleted) continue;
            const bool now = state[i] & kSelected;
            if (m != Mode::Replace && now == (m == Mode::Add)) continue;
            const bool hit = in && test(i) && !hidden(pos[i]);
            if (m == Mode::Replace ? hit != now : hit) flip.push_back(i);
        }
    }
    change(std::move(flip), kSelected);
}

void Cloud::sphere(D3 a, D3 b, double r, Mode m) {
    const V3 s = a.f();
    const D3 way = b - a;
    const float vx = float(way.x), vy = float(way.y), vz = float(way.z), l2 = vx * vx + vy * vy + vz * vz, r2 = float(r * r);
    const V3 mid = ((a + b) * 0.5).f();
    const float all = float(r + length(way) * 0.5);
    select(m, [&](const Block& k) { return boxDist2(k, mid) <= all * all; }, [&](uint32_t i) {
        const V3& p = pos[i];
        const float x = p.x - s.x, y = p.y - s.y, z = p.z - s.z;
        const float k = l2 > 0 ? std::min(1.f, std::max(0.f, (x * vx + y * vy + z * vz) / l2)) : 0.f;
        const float dx = x - vx * k, dy = y - vy * k, dz = z - vz * k;
        return dx * dx + dy * dy + dz * dz <= r2;
    });
}

void Cloud::box(const Affine& q, D3 h, Mode m) {
    select(m, [&](const Block& b) {
        // The block is outside if its centre is farther than its size on one axis of the box.
        const D3 c = q((D3(b.lo) + D3(b.hi)) * 0.5), e = (D3(b.hi) - D3(b.lo)) * 0.5;
        const double v[3] = {c.x, c.y, c.z}, l[3] = {h.x, h.y, h.z};
        for (int i = 0; i < 3; ++i)
            if (std::fabs(v[i]) > l[i] + std::fabs(q.m[i].x) * e.x + std::fabs(q.m[i].y) * e.y + std::fabs(q.m[i].z) * e.z) return false;
        return true;
    }, [&](uint32_t i) { const D3 p = q(pos[i]); return std::fabs(p.x) <= h.x && std::fabs(p.y) <= h.y && std::fabs(p.z) <= h.z; });
}

void Cloud::half(D3 p, D3 n, Mode m) {
    select(m, [](const Block&) { return true; }, [&](uint32_t i) { return dot(D3(pos[i]) - p, n) > 0; });
}

void Cloud::classes(const std::vector<int>& list, Mode m) {
    if (cls.empty()) throw Error("This scan has no classes.");
    bool want[256] = {};
    for (int c : list) if (c >= 0 && c < 256) want[c] = true;
    select(m, [](const Block&) { return true; }, [&](uint32_t i) { return want[cls[i]]; });
}

void Cloud::selectList(const std::vector<uint8_t>& found, Mode m) {
    select(m, [](const Block&) { return true; }, [&](uint32_t i) { return found[i] != 0; });
}

void Cloud::invert() {
    std::vector<uint32_t> l;
    for (size_t i = 0; i < state.size(); ++i) if (!(state[i] & kDeleted) && !hidden(pos[i])) l.push_back(uint32_t(i));
    change(std::move(l), kSelected);
}

void Cloud::clearSelection() {
    std::vector<uint32_t> l;
    for (size_t i = 0; i < state.size(); ++i) if (state[i] & kSelected) l.push_back(uint32_t(i));
    change(std::move(l), kSelected);
}

void Cloud::removeHidden(std::vector<uint32_t>& l) const {
    if (!clip_) return;
    l.erase(std::remove_if(l.begin(), l.end(), [&](uint32_t i) { return hidden(pos[i]); }), l.end());
}

void Cloud::clearEditedSelection() {
    std::vector<uint32_t> l;
    for (size_t i = 0; i < state.size(); ++i) if (state[i] & kSelected) l.push_back(uint32_t(i));
    removeHidden(l);
    change(std::move(l), kSelected);
}

size_t Cloud::erase() {
    std::vector<uint32_t> l = selected_ ? chosen() : std::vector<uint32_t>();
    removeHidden(l);
    const size_t n = l.size();
    if (n && n == alive_) throw Error("All points are selected. The scan must keep some points.");
    change(std::move(l), kSelected | kDeleted);
    return n;
}

size_t Cloud::keep() {
    if (!selected_) throw Error("Select the points to keep.");
    if (clip_) {
        bool visible = false;
        for (size_t i = 0; i < state.size(); ++i)
            if (state[i] == kSelected && !hidden(pos[i])) { visible = true; break; }
        if (!visible) throw Error("Select the points to keep.");
    }
    std::vector<uint32_t> l;
    for (size_t i = 0; i < state.size(); ++i)
        if (!state[i] && !hidden(pos[i])) l.push_back(uint32_t(i));
    const size_t n = l.size();
    begin();
    change(std::move(l), kDeleted);
    clearEditedSelection();
    end();
    return n;
}

// --- Undo ---

size_t Cloud::Step::bytes() const {
    size_t n = sizeof(Step) + moved.size() * 4 + old_pos.size() * sizeof(V3);
    for (const Flip& f : flips) n += f.data.size() * 4;
    return n;
}

void Cloud::apply(const std::vector<uint32_t>& list, uint8_t bits) {
    size_t b = 0;
    for (uint32_t i : list) {
        const uint8_t was = state[i], now = was ^ bits;
        state[i] = now;
        alive_ += size_t((was & kDeleted) != 0) - size_t((now & kDeleted) != 0);
        selected_ += size_t(now == kSelected) - size_t(was == kSelected);
        // The lists go up, so the block is usually the same as before.
        if (i < blocks[b].first || i >= blocks[b].first + blocks[b].count)
            b = size_t(std::upper_bound(blocks.begin(), blocks.end(), i, [](uint32_t v, const Block& k) { return v < k.first; }) - blocks.begin()) - 1;
        dirty[b] |= kStateChanged;
    }
    if (bits & kDeleted) tree_.reset();
}

void Cloud::change(std::vector<uint32_t> list, uint8_t bits) {
    if (list.empty()) return;
    apply(list, bits);
    Flip f{bits, false, list.size(), {}};
    if (list.size() > size() / 32) {   // One bit for each point is smaller than a list.
        f.dense = true;
        f.data.assign((size() + 31) / 32, 0);
        for (uint32_t i : list) f.data[i >> 5] |= 1u << (i & 31);
    } else {
        f.data = std::move(list);
        f.data.shrink_to_fit();
    }
    begin();
    open_.flips.push_back(std::move(f));
    end();
}

void Cloud::begin() { if (depth_++ == 0) open_.old_spacing = spacing_; }
void Cloud::end() {
    if (depth_ == 0 || --depth_ > 0) return;
    if (open_.flips.empty() && open_.moved.empty() && !open_.turned) return;
    push(std::move(open_));
    open_ = {};
}

void Cloud::push(Step s) {
    steps_.resize(at_);
    steps_.push_back(std::move(s));
    size_t sum = 0;
    for (const Step& k : steps_) sum += k.bytes();
    while (sum > undo_limit && steps_.size() > 1) { sum -= steps_.front().bytes(); steps_.pop_front(); }
    at_ = steps_.size();
}

// Undo and redo are the same operation for each part of a step.
void Cloud::swapStep(Step& s) {
    const double spacing = spacing_;
    std::vector<uint32_t> l;
    for (auto f = s.flips.rbegin(); f != s.flips.rend(); ++f) {
        if (!f->dense) { apply(f->data, f->bits); continue; }
        l.clear();
        for (size_t w = 0; w < f->data.size(); ++w)
            for (uint32_t v = f->data[w]; v; v &= v - 1) l.push_back(uint32_t(w * 32 + size_t(__builtin_ctz(v))));
        apply(l, f->bits);
    }
    if (!s.moved.empty()) {
        for (size_t i = 0; i < s.moved.size(); ++i) std::swap(pos[s.moved[i]], s.old_pos[i]);
        compareOff();
        for (size_t b = 0; b < blocks.size(); ++b) boxes(b);
        tree_.reset();
    }
    if (s.turned) {
        const Affine a = s.back;
        std::swap(origin, s.old_origin);
        std::swap(info.unit, s.old_unit);
        // The opposite movement: for equal scale k, the inverse matrix is the transposed matrix divided by k squared.
        const double k = 1 / dot(a.m[0], a.m[0]);
        Affine o;
        o.m[0] = D3(a.m[0].x, a.m[1].x, a.m[2].x) * k;
        o.m[1] = D3(a.m[0].y, a.m[1].y, a.m[2].y) * k;
        o.m[2] = D3(a.m[0].z, a.m[1].z, a.m[2].z) * k;
        o.t = D3(dot(o.m[0], a.t), dot(o.m[1], a.t), dot(o.m[2], a.t)) * -1;
        s.back = o;
        place(a);
    }
    if (s.old_spacing > 0) { spacing_ = s.old_spacing; s.old_spacing = spacing; }
}

bool Cloud::undo() {
    if (depth_ || !canUndo()) return false;
    swapStep(steps_[--at_]);
    return true;
}
bool Cloud::redo() {
    if (depth_ || !canRedo()) return false;
    Step& s = steps_[at_++];
    std::reverse(s.flips.begin(), s.flips.end());
    swapStep(s);
    std::reverse(s.flips.begin(), s.flips.end());
    return true;
}

// --- Movement ---

void Cloud::boxes(size_t b) {
    Block& k = blocks[b];
    k.lo = {FLT_MAX, FLT_MAX, FLT_MAX}; k.hi = {-FLT_MAX, -FLT_MAX, -FLT_MAX};
    for (uint32_t i = k.first; i < k.first + k.count; ++i) {
        const V3& p = pos[i];
        k.lo = {std::min(k.lo.x, p.x), std::min(k.lo.y, p.y), std::min(k.lo.z, p.z)};
        k.hi = {std::max(k.hi.x, p.x), std::max(k.hi.y, p.y), std::max(k.hi.z, p.z)};
    }
    dirty[b] |= kShapeChanged;
}

void Cloud::place(const Affine& a) {
    for (V3& p : pos) p = a(p).f();
    for (size_t b = 0; b < blocks.size(); ++b) boxes(b);
    spacing_ *= length(a.m[0]);
    compareOff();
    if (clip_) {
        // The cut plane moves with the scan. The same points stay hidden.
        clip_p_ = a(clip_p_);
        clip_n_ = unit(D3(dot(a.m[0], clip_n_), dot(a.m[1], clip_n_), dot(a.m[2], clip_n_)));
    }
    tree_.reset();
}

void Cloud::transform(const Affine& a) {
    const double k = length(a.m[0]);
    if (!(k > 1e-9 && k < 1e9) || std::fabs(length(a.m[1]) / k - 1) > 1e-3 || std::fabs(length(a.m[2]) / k - 1) > 1e-3 ||
        std::fabs(dot(a.m[0], a.m[1])) > 1e-3 * k * k || std::fabs(dot(a.m[0], a.m[2])) > 1e-3 * k * k || std::fabs(dot(a.m[1], a.m[2])) > 1e-3 * k * k)
        throw Error("The scan can only move, turn and change its size equally.");
    if (open_.turned || !open_.moved.empty()) throw Error("Only one movement is possible in one step.");
    begin();
    open_.turned = true;
    open_.back = a;
    open_.old_origin = origin;
    open_.old_unit = info.unit;
    Step s;                       // swapStep() moves the points and gives the opposite movement.
    s.turned = true; s.back = a; s.old_origin = origin; s.old_unit = info.unit;
    swapStep(s);
    origin = {};                  // After a movement, the map coordinates have no meaning.
    open_.back = s.back;
    end();
}
}
