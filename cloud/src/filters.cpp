// SPDX-License-Identifier: LGPL-2.1-or-later
// Automatic cleaning. The filters only select points. The user looks at the result and then deletes them.
#include "cloud.h"
#include "tree.h"
#include <numeric>
namespace occucloud {
namespace {
// Shows the points one time for each range of the progress bar.
struct Bounds { V3 lo, hi; };
Bounds boundsOf(const std::vector<Block>& blocks) {
    Bounds b{blocks[0].lo, blocks[0].hi};
    for (const Block& k : blocks) {
        b.lo = {std::min(b.lo.x, k.lo.x), std::min(b.lo.y, k.lo.y), std::min(b.lo.z, k.lo.z)};
        b.hi = {std::max(b.hi.x, k.hi.x), std::max(b.hi.y, k.hi.y), std::max(b.hi.z, k.hi.z)};
    }
    return b;
}
// Bounds of living points only. Deleted points must not enlarge the box (issue #152).
Bounds boundsOfLiving(const std::vector<V3>& pos, const std::vector<uint32_t>& ids) {
    if (ids.empty()) return {{0,0,0}, {0,0,0}};
    Bounds b{pos[ids[0]], pos[ids[0]]};
    for (uint32_t i : ids) {
        const V3& p = pos[i];
        b.lo = {std::min(b.lo.x, p.x), std::min(b.lo.y, p.y), std::min(b.lo.z, p.z)};
        b.hi = {std::max(b.hi.x, p.x), std::max(b.hi.y, p.y), std::max(b.hi.z, p.z)};
    }
    return b;
}
// Groups of cubes that touch. The result is the first cube of the group, for each cube.
std::vector<uint32_t> groups(const Grid& g, Task& t) {
    std::vector<uint32_t> root(g.keys.size());
    std::iota(root.begin(), root.end(), 0u);
    auto top = [&](uint32_t i) { while (root[i] != i) i = root[i] = root[root[i]]; return i; };
    for (uint32_t c = 0; c < root.size(); ++c) {
        if (c % 16384 == 0) t.at(float(c) / float(root.size()));
        g.around(c, [&](uint32_t n) {
            if (n > c) return;
            const uint32_t a = top(c), b = top(n);
            if (a != b) root[std::max(a, b)] = std::min(a, b);
        });
    }
    for (uint32_t c = 0; c < root.size(); ++c) root[c] = top(c);
    return root;
}
}

// The usual filter uses the mean and the standard deviation of all distances. Then the bad points change the limit,
// and a clean scan loses 10 percent of its points. The median and the median deviation do not have this problem.
size_t Cloud::markOutliers(int k, double n, Mode m, Task& t) {
    k = std::max(1, std::min(k, 64));
    if (alive_ <= size_t(k)) throw Error("The scan has too few points for this filter.");
    t.range(0.f, 0.3f);
    const Tree& s = tree(t);
    const std::vector<uint32_t>& ids = s.data.ids;
    std::vector<float> mean(ids.size());
    t.range(0.3f, 0.95f);
    parallel(t, ids.size(), [&](size_t a, size_t b) {
        std::vector<uint32_t> near(size_t(k) + 1);
        std::vector<float> d(size_t(k) + 1);
        for (size_t i = a; i < b; ++i) {
            const size_t got = s.nearest(pos[ids[i]], size_t(k) + 1, near.data(), d.data());
            float sum = 0;
            for (size_t j = 1; j < got; ++j) sum += std::sqrt(d[j]);
            mean[i] = sum / float(k);
        }
    });
    std::vector<float> v = mean;
    std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end());
    const float mid = v[v.size() / 2];
    for (float& x : v) x = std::fabs(x - mid);
    std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end());
    const float limit = mid + float(n) * std::max(1.4826f * v[v.size() / 2], 0.05f * mid);
    std::vector<uint8_t> found(size(), 0);
    size_t c = 0;
    for (size_t i = 0; i < ids.size(); ++i) if (mean[i] > limit && !hidden(pos[ids[i]])) { found[ids[i]] = 1; ++c; }
    selectList(found, m);
    t.at(1.f);
    return c;
}

size_t Cloud::markSmallGroups(double cell, size_t least, Mode m, Task& t) {
    const std::vector<uint32_t> ids = living();
    if (ids.empty()) return 0;
    Bounds b = boundsOfLiving(pos, ids);
    if (cell <= 0) cell = spacing_ * 2.5;
    // If the living points still span too far for the cube size, select the far points as bad (#152).
    const double most = std::max({double(b.hi.x) - b.lo.x, double(b.hi.y) - b.lo.y, double(b.hi.z) - b.lo.z});
    if (most / cell > 2000000.0) {
        // Use median as center so one far point does not move it.
        std::vector<float> xs, ys, zs;
        xs.reserve(ids.size()); ys.reserve(ids.size()); zs.reserve(ids.size());
        for (uint32_t i : ids) { xs.push_back(pos[i].x); ys.push_back(pos[i].y); zs.push_back(pos[i].z); }
        auto mid = [](std::vector<float>& v) { std::nth_element(v.begin(), v.begin() + v.size()/2, v.end()); return v[v.size()/2]; };
        const V3 center{mid(xs), mid(ys), mid(zs)};
        const double limit = 10000.0; // 10 m: far enough to be an outlier for typical scans
        std::vector<uint8_t> found(size(), 0);
        size_t n = 0;
        for (uint32_t i : ids) if (length(D3(pos[i]) - D3(center)) > limit && !hidden(pos[i])) { found[i] = 1; ++n; }
        selectList(found, m);
        t.at(1.f);
        return n;
    }
    t.range(0.f, 0.5f);
    const Grid g(pos, ids, b.lo, b.hi, cell, t);
    t.range(0.5f, 0.95f);
    const std::vector<uint32_t> root = groups(g, t);
    std::vector<size_t> count(root.size(), 0);
    for (uint32_t c : g.cell) ++count[root[c]];
    // Without a value from the user: a group is small if it has less than 1 percent of the points of the largest group.
    if (least == 0) least = std::max<size_t>(20, *std::max_element(count.begin(), count.end()) / 100);
    if (*std::max_element(count.begin(), count.end()) < least) throw Error("All groups are small. Use a smaller number of points or a larger distance.");
    std::vector<uint8_t> found(size(), 0);
    size_t n = 0;
    for (size_t i = 0; i < ids.size(); ++i) if (count[root[g.cell[i]]] < least && !hidden(pos[ids[i]])) { found[ids[i]] = 1; ++n; }
    selectList(found, m);
    t.at(1.f);
    return n;
}

void Cloud::grow(D3 seed, double distance, Mode m, Task& t) {
    const std::vector<uint32_t> ids = living();
    if (ids.empty()) return;
    const Bounds b = boundsOfLiving(pos, ids);
    if (distance <= 0) distance = spacing_ * 2.5;
    t.range(0.f, 0.5f);
    const Grid g(pos, ids, b.lo, b.hi, distance, t);
    size_t start = ids.size();
    double best = 1e300;
    for (size_t i = 0; i < ids.size(); ++i) {
        const double d = length(D3(pos[ids[i]]) - seed);
        if (d < best && !hidden(pos[ids[i]])) { best = d; start = i; }
    }
    if (start == ids.size()) return;
    // Hidden points do not connect two groups.
    std::vector<uint8_t> open(g.keys.size(), clip_ ? 0 : 1), in(g.keys.size(), 0);
    if (clip_) for (size_t i = 0; i < ids.size(); ++i) if (!hidden(pos[ids[i]])) open[g.cell[i]] = 1;
    std::vector<uint32_t> todo{g.cell[start]};
    in[todo[0]] = 1;
    size_t done = 0;
    t.range(0.5f, 0.95f);
    while (!todo.empty()) {
        const uint32_t c = todo.back();
        todo.pop_back();
        if (++done % 16384 == 0) t.at(float(done) / float(g.keys.size()));
        g.around(c, [&](uint32_t n) { if (!in[n] && open[n]) { in[n] = 1; todo.push_back(n); } });
    }
    std::vector<uint8_t> found(size(), 0);
    for (size_t i = 0; i < ids.size(); ++i) if (in[g.cell[i]]) found[ids[i]] = 1;
    selectList(found, m);
    t.at(1.f);
}

size_t Cloud::markPlane(double tolerance, Mode m, Task& t, FitResult* plane) {
    if (tolerance <= 0) tolerance = spacing_;
    const FitResult f = fit("plane", tolerance, t);
    // After the exact fit, use all points that are near the plane, not only the selected points.
    std::vector<uint8_t> found(size(), 0);
    size_t n = 0;
    for (size_t i = 0; i < size(); ++i)
        if (!(state[i] & kDeleted) && !hidden(pos[i]) && std::fabs(dot(D3(pos[i]) - f.point, f.dir)) <= tolerance) { found[i] = 1; ++n; }
    selectList(found, m);
    if (plane) *plane = f;
    t.at(1.f);
    return n;
}

size_t Cloud::markClean(Task& t) {
    begin();
    try {
        // Points of small groups are also far from their neighbours. Thus the two filters find some points together.
        markSmallGroups(0, 0, Mode::Replace, t);
        t.range(0.f, 1.f);
        markOutliers(8, 6, Mode::Add, t);
    } catch (...) { end(); throw; }
    end();
    return selected_;
}

size_t Cloud::downsample(double cell, Task& t) {
    if (!(cell > 0)) throw Error("The distance must be more than 0.");
    const std::vector<uint32_t> ids = living();
    if (ids.empty()) return 0;
    const Bounds b = boundsOfLiving(pos, ids);
    t.range(0.f, 0.6f);
    const Grid g(pos, ids, b.lo, b.hi, cell, t);
    std::vector<Moments> mid(g.keys.size());
    for (size_t i = 0; i < ids.size(); ++i) mid[g.cell[i]].add(D3(pos[ids[i]]));
    std::vector<uint32_t> best(g.keys.size(), UINT32_MAX);
    std::vector<float> d(g.keys.size(), 1e30f);
    for (size_t i = 0; i < ids.size(); ++i) {   // Keep the real point that is nearest to the middle.
        const uint32_t c = g.cell[i];
        const float k = dist2(pos[ids[i]], mid[c].mean().f());
        if (k < d[c]) { d[c] = k; best[c] = ids[i]; }
    }
    t.range(0.6f, 1.f);
    t.at(0.5f);
    std::vector<uint32_t> out;
    begin();
    clearSelection();
    for (size_t i = 0; i < ids.size(); ++i) if (best[g.cell[i]] != ids[i]) out.push_back(ids[i]);
    const size_t n = out.size();
    change(std::move(out), kDeleted);
    end();
    spacing_ = std::max(spacing_, cell);
    t.at(1.f);
    return n;
}

// Moves each point to the plane through its near points. The weight goes down with the distance.
void Cloud::smooth(double radius, Task& t) {
    if (radius <= 0) radius = spacing_ * 3;
    t.range(0.f, 0.3f);
    const Tree& s = tree(t);
    const std::vector<uint32_t> ids = chosen();
    const std::vector<uint32_t>& all = s.data.ids;
    std::vector<V3> to(ids.size());
    t.range(0.3f, 0.95f);
    constexpr size_t K = 48;
    parallel(t, ids.size(), [&](size_t a, size_t b) {
        uint32_t near[K];
        float d[K];
        for (size_t i = a; i < b; ++i) {
            const V3 p = pos[ids[i]];
            to[i] = p;
            const size_t got = s.nearest(p, K, near, d);
            Moments m;
            const double r2 = radius * radius;
            for (size_t j = 0; j < got && d[j] < r2; ++j) {
                const double w = 1 - d[j] / r2;
                m.add(D3(pos[all[near[j]]]) - D3(p), w * w);   // Relative to the point, for accuracy.
            }
            if (m.n < 2) continue;
            D3 axis[3];
            double v[3];
            m.axes(axis, v);
            to[i] = (D3(p) + axis[0] * dot(m.mean(), axis[0])).f();
        }
    });
    begin();
    open_.moved = ids;
    open_.old_pos = to;
    Step k;
    k.moved = std::move(open_.moved);
    k.old_pos = std::move(open_.old_pos);
    swapStep(k);
    open_.moved = std::move(k.moved);
    open_.old_pos = std::move(k.old_pos);
    end();
    t.at(1.f);
}

// A scan without colors is not clear on the display. This gives each cube a gray value from the direction of its surface.
void Cloud::shade(Task& t) {
    std::vector<uint32_t> ids(size());
    std::iota(ids.begin(), ids.end(), 0u);
    const Bounds b = boundsOf(blocks);
    const double most = std::max({double(b.hi.x) - b.lo.x, double(b.hi.y) - b.lo.y, double(b.hi.z) - b.lo.z, 1e-6});
    Task quiet;   // The progress bar belongs to the load.
    const Grid g(pos, ids, b.lo, b.hi, std::max(spacing_ * 2, most / 1000000.0), quiet);
    std::vector<Moments> m(g.keys.size());
    const D3 zero(b.lo);
    for (size_t i = 0; i < ids.size(); ++i) m[g.cell[i]].add(D3(pos[i]) - zero);
    std::vector<Color> c(g.keys.size());
    parallel(t, m.size(), [&](size_t a, size_t e) {
        for (size_t i = a; i < e; ++i) {
            Moments s = m[i];
            g.around(uint32_t(i), [&](uint32_t n) { s.add(m[n]); });
            D3 axis[3];
            double v[3];
            s.axes(axis, v);
            const D3 n = s.n >= 3 ? axis[0] : D3(0, 0, 1);
            // Three opposite lights. Each main direction has its own brightness. The sign of the direction is not known.
            const double l = 0.35 + 0.6 * n.z * n.z + 0.32 * n.y * n.y + 0.12 * n.x * n.x;
            const double high = (zero.z + s.mean().z - b.lo.z) / std::max(1e-6, double(b.hi.z) - b.lo.z);
            const double q = std::min(1.0, l) * 235;
            c[i] = {uint8_t(q * (0.80 + 0.20 * high)), uint8_t(q * 0.93), uint8_t(q * (1.0 - 0.18 * high))};
        }
    }, 1024);
    for (size_t i = 0; i < ids.size(); ++i) rgb[i] = c[g.cell[i]];
    for (uint8_t& d : dirty) d |= kStateChanged;
}
}
