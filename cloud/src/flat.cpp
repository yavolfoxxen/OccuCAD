// SPDX-License-Identifier: LGPL-2.1-or-later
// Finds a line, a circle or an arc in the points near a sketch plane, at the position of the pointer.
// 1. Many candidates go through one point near the pointer and random other points (RANSAC).
// 2. The best candidate has the longest row of points without a gap.
// 3. A least-squares calculation with the points of this row gives the accurate shape.
#include "cloud.h"
#include <algorithm>
#include <cmath>
#include <numeric>
#include <random>
namespace occucloud {
namespace {
constexpr double kPi = 3.14159265358979323846;
struct P2 { double x = 0, y = 0; };

// A line: c is a point and (dx, dy) the direction. A circle: c is the center and r the radius.
struct Curve {
    bool round = false;
    P2 c, d{1, 0};
    double r = 0;
    double off(P2 p) const { return round ? std::hypot(p.x - c.x, p.y - c.y) - r : (p.y - c.y) * d.x - (p.x - c.x) * d.y; }
    // Position along the curve: a length on the line, or an angle.
    double along(P2 p) const { return round ? std::atan2(p.y - c.y, p.x - c.x) : (p.x - c.x) * d.x + (p.y - c.y) * d.y; }
};

bool solve3(double m[3][4]) {
    for (int i = 0; i < 3; ++i) {
        int k = i;
        for (int j = i + 1; j < 3; ++j) if (std::fabs(m[j][i]) > std::fabs(m[k][i])) k = j;
        if (std::fabs(m[k][i]) < 1e-12) return false;
        std::swap(m[i], m[k]);
        for (int j = 0; j < 3; ++j) if (j != i) {
            const double f = m[j][i] / m[i][i];
            for (int l = i; l < 4; ++l) m[j][l] -= f * m[i][l];
        }
    }
    for (int i = 0; i < 3; ++i) m[i][3] /= m[i][i];
    return true;
}

bool circleOf(P2 a, P2 b, P2 c, Curve& o) {
    const double bx = b.x - a.x, by = b.y - a.y, cx = c.x - a.x, cy = c.y - a.y, k = 2 * (bx * cy - by * cx), l = bx * bx + by * by, m = cx * cx + cy * cy;
    if (std::fabs(k) < 1e-9 * (l + m)) return false;
    const double x = (cy * l - by * m) / k, y = (bx * m - cx * l) / k;
    o.round = true; o.c = {a.x + x, a.y + y}; o.r = std::hypot(x, y);
    return true;
}

bool refine(Curve& o, const std::vector<P2>& p, const std::vector<uint32_t>& use) {
    P2 mid;
    for (uint32_t i : use) { mid.x += p[i].x; mid.y += p[i].y; }
    mid.x /= double(use.size()); mid.y /= double(use.size());
    if (!o.round) {
        double xx = 0, xy = 0, yy = 0;
        for (uint32_t i : use) { const double x = p[i].x - mid.x, y = p[i].y - mid.y; xx += x * x; xy += x * y; yy += y * y; }
        const double a = 0.5 * std::atan2(2 * xy, xx - yy);
        P2 d{std::cos(a), std::sin(a)};
        if (d.x * o.d.x + d.y * o.d.y < 0) d = {-d.x, -d.y};
        o.c = mid; o.d = d;
        return true;
    }
    for (int round = 0; round < 6; ++round) {      // Gauss-Newton with the distance to the circle
        double m[3][4] = {};
        for (uint32_t i : use) {
            const double x = p[i].x - o.c.x, y = p[i].y - o.c.y, h = std::max(1e-9, std::hypot(x, y)), j[3] = {-x / h, -y / h, -1}, e = o.r - h;
            for (int a = 0; a < 3; ++a) { for (int b = 0; b < 3; ++b) m[a][b] += j[a] * j[b]; m[a][3] += j[a] * e; }
        }
        if (!solve3(m)) return false;
        o.c.x += m[0][3]; o.c.y += m[1][3]; o.r += m[2][3];
        if (!(o.r > 0) || !std::isfinite(o.c.x + o.c.y + o.r)) return false;
        if (std::fabs(m[0][3]) + std::fabs(m[1][3]) + std::fabs(m[2][3]) < 1e-9 * o.r) break;
    }
    return true;
}

// The row of points around `from` that has no large gap.
struct Run { double lo = 0, hi = 0; size_t count = 0; bool full = false; };
Run runOf(const Curve& o, std::vector<double>& u, double from, double least, double wide) {
    Run r;
    if (u.empty()) return r;
    if (o.round) for (double& v : u) v = std::remainder(v - from, 2 * kPi);
    else for (double& v : u) v -= from;
    std::sort(u.begin(), u.end());
    const double k = o.round ? o.r : 1;
    std::vector<double> gaps;
    for (size_t i = 1; i < u.size(); ++i) gaps.push_back(u[i] - u[i - 1]);
    double gap = std::max(least, wide * o.r) / k;
    if (!gaps.empty()) { std::nth_element(gaps.begin(), gaps.begin() + ptrdiff_t(gaps.size() / 2), gaps.end()); gap = std::max(gap, 20 * gaps[gaps.size() / 2]); }
    const size_t start = size_t(std::lower_bound(u.begin(), u.end(), 0.0) - u.begin());
    size_t a = start, b = start;                   // The row is [a, b).
    double last = 0;
    while (b < u.size() && u[b] - last <= gap) last = u[b++];
    last = 0;
    while (a > 0 && last - u[a - 1] <= gap) last = u[--a];
    if (a == b) return r;
    r.count = b - a; r.lo = u[a]; r.hi = u[b - 1];
    if (o.round) {   // The row can go across the end of the angle range.
        const bool ring = u.front() + 2 * kPi - u.back() <= gap;
        if (ring && a == 0 && b == u.size()) r.full = true;
        else if (ring && b == u.size()) { size_t c = 0; double at = u.back() - 2 * kPi; while (c < a && u[c] - at <= gap) at = u[c++]; r.count += c; r.hi = at + 2 * kPi; }
        else if (ring && a == 0) { size_t c = u.size(); double at = u.front() + 2 * kPi; while (c > b && at - u[c - 1] <= gap) at = u[--c]; r.count += u.size() - c; r.lo = at - 2 * kPi; }
    }
    r.lo += from; r.hi += from;
    return r;
}
}

bool fitFlat(const std::vector<V3>& points, double x, double y, double reach, const std::string& shape, double spacing, FlatFit& out) {
    const bool round = shape != "line", ring = shape == "circle";
    const size_t n = points.size();
    if (n < 6 || !(spacing > 0)) return false;
    std::vector<P2> p(n);
    std::vector<std::pair<float, uint32_t>> order(n);
    for (size_t i = 0; i < n; ++i) { p[i] = {points[i].x, points[i].y}; order[i] = {float(std::hypot(p[i].x - x, p[i].y - y)), uint32_t(i)}; }
    std::sort(order.begin(), order.end());
    const size_t seeds = size_t(std::lower_bound(order.begin(), order.end(), std::make_pair(float(reach), uint32_t(0))) - order.begin());
    if (!seeds) return false;
    const size_t step = n / 1000 + 1;
    std::vector<float> px, py;                     // A thinner copy, in one row for each axis: the compiler can calculate many points at the same time.
    for (size_t i = 0; i < n; i += step) { px.push_back(float(p[i].x - x)); py.push_back(float(p[i].y - y)); }
    const double tol = spacing, size = std::max(1e-6, double(order.back().first));
    const double wide = ring ? 0.7 : 0;            // A circle can have large gaps, for example at a slot.
    const auto good = [&](const Curve& o, const Run& r) {
        if (!round) return r.count >= 4;
        if (r.count < 6 || o.r > 20 * size) return false;
        const double a = r.full ? 2 * kPi : r.hi - r.lo;
        return (!ring || a > 1.0) && o.r * (1 - std::cos(std::min(a, 2 * kPi) / 2)) > 3 * tol;   // An almost straight row is not an arc.
    };
    std::minstd_rand rnd(11);
    const auto pick = [&](size_t most) { return p[order[size_t(rnd()) % most].second]; };
    std::vector<double> u;
    struct Try { Curve o; P2 seed; double score = 0; };
    std::vector<Try> tries;                        // The best candidates. The accurate calculation selects one of them.
    std::vector<uint8_t> in(px.size());
    for (int k = 0; k < 250; ++k) {
        const P2 a = pick(std::min<size_t>(seeds, 40));
        // Points near the pointer find small shapes. Points from the full sketch find large ones.
        const size_t most = std::min(n, size_t(8 * std::pow(double(n) / 8, double(rnd() % 1000) / 999.0)) + 1);
        const P2 b = pick(most);
        Curve o;
        if (round) { if (!circleOf(a, b, pick(most), o)) continue; }
        else {
            const double l = std::hypot(b.x - a.x, b.y - a.y);
            if (l < spacing) continue;
            o.c = a; o.d = {(b.x - a.x) / l, (b.y - a.y) / l};
        }
        if (round && o.r > 20 * size) continue;
        u.clear();
        const float cx = float(o.c.x - x), cy = float(o.c.y - y);
        unsigned count = 0;
        if (round) {
            const float lo = float(std::max(0.0, o.r - tol)), hi = float(o.r + tol), l2 = lo * lo, h2 = hi * hi;
            for (size_t i = 0; i < px.size(); ++i) { const float a1 = px[i] - cx, b1 = py[i] - cy, q = a1 * a1 + b1 * b1; in[i] = uint8_t((q >= l2) & (q <= h2)); count += in[i]; }
        } else {
            const float dx = float(o.d.x), dy = float(o.d.y), w = float(tol);
            for (size_t i = 0; i < px.size(); ++i) { const float q = (py[i] - cy) * dx - (px[i] - cx) * dy; in[i] = uint8_t((q >= -w) & (q <= w)); count += in[i]; }
        }
        const double score = tries.size() < 6 ? 0 : tries.back().score;
        if (double(count) <= score) continue;
        double near = 0;                           // Points in the middle of the band have a larger value than points at its edge.
        for (size_t i = 0; i < px.size(); ++i) if (in[i]) { const P2& q = p[i * step]; const double f = o.off(q) / tol; near += std::max(0.0, 1 - f * f); u.push_back(o.along(q)); }
        const Run r = runOf(o, u, o.along(a), 5 * spacing * double(step), wide);
        const double value = near * double(r.count) / double(count);
        if (!(value > score) || !good(o, r)) continue;
        tries.push_back({o, a, value});
        for (size_t i = tries.size() - 1; i > 0 && tries[i].score > tries[i - 1].score; --i) std::swap(tries[i], tries[i - 1]);
        if (tries.size() > 6) tries.pop_back();
    }
    double limit = 0;
    Curve best;
    Run r;
    std::vector<uint32_t> use;
    std::vector<double> e;
    std::vector<P2> band;                          // The points around the candidate
    // Moves the shape to its points. Gives false if this is not possible.
    const auto polish = [&](P2 seed) {
        band.clear();
        for (const P2& q : p) if (std::fabs(best.off(q)) <= 4 * tol) band.push_back(q);
        limit = tol * 1.5;
        for (int turn = 0; turn < 5; ++turn) {
            const bool last = turn == 4;
            u.clear();
            for (const P2& q : band) if (std::fabs(best.off(q)) <= limit) u.push_back(best.along(q));
            r = runOf(best, u, best.along(seed), 5 * spacing, wide);
            // The ends of an arc can already belong to the next line. Do not use them to calculate the arc.
            const double trim = round && !last ? 0.1 * (r.hi - r.lo) : 0;
            use.clear();
            for (uint32_t i = 0; i < band.size(); ++i) {
                if (std::fabs(best.off(band[i])) > limit) continue;
                if (!r.full) {
                    const double v = best.along(band[i]), w = round ? r.lo + std::fmod(std::fmod(v - r.lo, 2 * kPi) + 2 * kPi, 2 * kPi) : v;
                    if (w < r.lo + trim - 1e-9 || w > r.hi - trim + 1e-9) continue;
                }
                use.push_back(i);
            }
            if (use.size() < (round ? 6u : 4u)) return false;
            if (last) break;                       // The row now belongs to the last shape.
            if (!refine(best, band, use)) return false;
            e.clear();
            for (uint32_t i : use) e.push_back(std::fabs(best.off(band[i])));
            std::nth_element(e.begin(), e.begin() + ptrdiff_t(e.size() / 2), e.end());
            limit = std::min(tol * 1.5, std::max(3 * 1.4826 * e[e.size() / 2], tol * 0.05));
        }
        if (!good(best, r)) return false;
        // The shape must have more points than the area on its two sides. If not, it goes only through bad points.
        const size_t parts = std::min<size_t>(24, std::max<size_t>(1, use.size() / 4));
        std::vector<int> on(parts, 0), side(parts, 0);
        const double from = r.full ? 0 : r.lo, length = std::max(1e-9, r.full ? 2 * kPi : r.hi - r.lo), far = std::min(3 * limit, 4 * tol);
        for (const P2& q : band) {
            const double d = std::fabs(best.off(q));
            if (d > far) continue;
            const double v = best.along(q) - from, w = round ? std::fmod(std::fmod(v, 2 * kPi) + 2 * kPi, 2 * kPi) : v;
            if (w < 0 || w > length) continue;
            ++(d <= limit ? on : side)[std::min(parts - 1, size_t(w / length * double(parts)))];
        }
        size_t full = 0;                           // The two sides together are wider than the band.
        for (size_t i = 0; i < parts; ++i) full += on[i] > side[i];
        return full * 10 >= parts * 6;
    };
    size_t most = 0;
    for (const Try& k : tries) {
        best = k.o;
        if (!polish(k.seed) || use.size() <= most) continue;
        most = use.size();
        double sum = 0;
        for (uint32_t i : use) { const double d = best.off(band[i]); sum += d * d; }
        out = FlatFit();
        out.shape = shape; out.rms = std::sqrt(sum / double(use.size())); out.used = use.size();
        const auto at = [&](double v) { return round ? D3(best.c.x + best.r * std::cos(v), best.c.y + best.r * std::sin(v), 0) : D3(best.c.x + best.d.x * v, best.c.y + best.d.y * v, 0); };
        if (r.full) { r.lo = 0; r.hi = 2 * kPi; }
        out.a = at(r.lo); out.b = at(r.hi);
        if (round) { out.center = {best.c.x, best.c.y, 0}; out.radius = best.r; out.start = r.lo; out.span = std::min(r.hi - r.lo, 2 * kPi); }
    }
    return most > 0;
}
}
