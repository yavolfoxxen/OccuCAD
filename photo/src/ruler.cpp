// SPDX-License-Identifier: LGPL-2.1-or-later
// Finds the marks of a ruler: many short parallel lines with the same distance. Our own code.
// 1. Small windows of the picture look for a pattern that repeats. 2. From the best window, the search goes from mark to mark in the two directions.
// 3. The lengths of the marks tell the unit: each tenth mark is long on a millimetre ruler, and each sixteenth on an inch ruler.
#include "photo.h"
#include <algorithm>
namespace occuphoto {
namespace {
struct Seed { double score; P2 p, u; double step; int level; };   // u: from mark to mark

// The brightness along a line, as the middle of 2 * wide + 1 lines
void profile(const Gray& g, P2 p, P2 u, int half, int wide, double one, std::vector<float>& out) {   // one: the distance between two values
    out.assign(size_t(2 * half + 1), 0); const P2 v = side(u);
    for (int i = -half; i <= half; ++i) { float s = 0; for (int k = -wide; k <= wide; ++k) s += g.sample(p + u * (i * one) + v * k); out[size_t(i + half)] = s / float(2 * wide + 1); }
}
// The distance after which the pattern repeats, and how well it does (0 to 1)
double repeats(std::vector<float>& a, double& step) {
    const size_t n = a.size(); std::vector<float> s(n + 1, 0); for (size_t i = 0; i < n; ++i) s[i + 1] = s[i] + a[i];
    std::vector<float> b(n); for (size_t i = 0; i < n; ++i) { const size_t lo = i > 9 ? i - 9 : 0, hi = std::min(n, i + 10); b[i] = a[i] - (s[hi] - s[lo]) / float(hi - lo); }   // Without the slow changes
    double e = 0; for (float q : b) e += q * q; if (e / double(n) < 4) return 0;
    std::array<double, 24> r{};
    for (size_t l = 2; l < r.size(); ++l) { double x = 0, y = 0, z = 0; for (size_t i = 0; i + l < n; ++i) { x += b[i] * b[i + l]; y += b[i] * b[i]; z += b[i + l] * b[i + l]; } r[l] = x / std::sqrt(std::max(y * z, 1e-9)); }
    for (size_t l = 3; l < 17; ++l) if (r[l] > 0.5 && r[l] > r[l - 1] && r[l] >= r[l + 1]) {   // The first top is the distance. Between two marks the pattern must be different.
        double low = 1; for (size_t k = 2; k < l; ++k) low = std::min(low, r[k]);
        if (low > 0.25) continue;
        step = double(l) + 0.5 * (r[l - 1] - r[l + 1]) / (r[l - 1] - 2 * r[l] + r[l + 1]); return r[l] * std::min(1.0, std::sqrt(e / double(n)) / 12);
    }
    return 0;
}
void look(const Gray& g, int level, std::vector<Seed>& out, const Stop* stop) {
    const int cell = 10, half = 36; std::vector<float> a;
    for (int y = cell; y + cell < g.h; y += cell) {
        if (stop && *stop) throw Stopped();
        for (int x = cell; x + cell < g.w; x += cell) {
            double xx = 0, xy = 0, yy = 0;  // The direction with the largest changes in this cell
            for (int j = -7; j <= 7; ++j) for (int i = -7; i <= 7; ++i) { const double dx = g.at(x + i + 1, y + j) - g.at(x + i - 1, y + j), dy = g.at(x + i, y + j + 1) - g.at(x + i, y + j - 1); xx += dx * dx; xy += dx * dy; yy += dy * dy; }
            if (xx + yy < 225 * 60) continue;
            const double t = 0.5 * std::atan2(2 * xy, xx - yy), flat = std::hypot(xx - yy, 2 * xy) / (xx + yy);
            for (int k = 0; k < 2; ++k) {   // At the side of a ruler, its long edge is stronger than the marks.
                if (k ? flat > 0.97 : flat < 0.3) continue;
                const P2 u{std::cos(t + k * 1.5707963), std::sin(t + k * 1.5707963)}, p{x + 0.5, y + 0.5}; if (!g.inside(p + u * 20) || !g.inside(p - u * 20)) continue;
                for (double one : {0.5, 1.0}) {   // Half pixels are only necessary for the smallest marks.
                    if (one < 1 && level) continue;
                    profile(g, p, u, half, 2, one, a); double step = 0; const double s = repeats(a, step); if (s > 0.35 && step * one >= 2.4) { out.push_back({s, p, u, step * one, level}); break; }
                }
            }
        }
    }
}
struct Mark { int n; P2 p; double length = 0; };
struct Row { std::vector<Mark> m; P2 t; double step = 0; int sign = -1; };    // t: along a mark. sign: -1 for dark marks

// How dark a short part of a line along t is, compared with the two sides at a third of the step
double contrast(const Gray& g, P2 p, P2 t, P2 u, double step, int sign, double reach) {
    const int k = std::max(1, int(reach)); double c = 0, o = 0; for (int i = -k; i <= k; ++i) { const P2 q = p + t * (reach * i / k); c += g.sample(q); o += g.sample(q + u * (step * 0.42)) + g.sample(q - u * (step * 0.42)); }
    return sign * (c - o / 2) / (2 * k + 1);
}
P2 centre(const Gray& g, P2 p, P2 t, P2 u, double step, int sign, double range, double reach, double& best) {   // The exact middle of a mark near p
    best = -1e9; double at = 0; const double d = std::min(0.5, step / 12); std::vector<double> v; const int n = int(std::ceil(range / d));
    for (int i = -n; i <= n; ++i) { v.push_back(contrast(g, p + u * (i * d), t, u, step, sign, reach)); if (v.back() > best) { best = v.back(); at = i; } }
    const size_t k = size_t(int(at) + n); if (k > 0 && k + 1 < v.size()) { const double q = v[k - 1] - 2 * v[k] + v[k + 1]; if (q < 0) at += std::clamp(0.5 * (v[k - 1] - v[k + 1]) / q, -0.5, 0.5); }
    return p + u * (at * d);
}
// Goes from mark to mark. row: the direction of the row
Row walk(const Gray& g, P2 start, P2 u, P2 t, double step, int sign, double reach) {
    Row r; r.t = t; r.sign = sign; double c0; const P2 n = unit(side(t) * (dot(side(t), u) < 0 ? -1.0 : 1.0)); const double along = 1 / std::max(0.3, dot(n, u));
    start = centre(g, start, t, u, step, sign, step * 0.5, reach, c0); if (c0 < 5) return r;
    r.m.push_back({0, start});
    for (int way : {1, -1}) {
        P2 p = start; double s = step, c = c0; int miss = 0, k = 0;
        while (k < 3000) {
            ++k; const P2 q = p + u * (way * s * (miss + 1)); if (!g.inside(q) || !g.inside(q + u * (way * s * 0.5))) break;
            double b; const P2 f = centre(g, q, t, u, s, sign, s * 0.3, reach, b);
            if (b < std::max(4.0, c * 0.3)) { if (++miss > 2) break; continue; }
            s += 0.25 * (dot(f - p, u) * way / (miss + 1) - s); c += 0.2 * (b - c); miss = 0; p = f; r.m.push_back({way * k, f}); if (s < 2.2) break;
        }
    }
    (void)along; std::sort(r.m.begin(), r.m.end(), [](auto& a, auto& b) { return a.n < b.n; }); r.step = step; return r;
}
// How far a mark goes from p in the direction t
double extent(const Gray& g, P2 p, P2 t, P2 u, double step, int sign, double most) {
    double c = 0; for (int i = -1; i <= 1; ++i) c += contrast(g, p + t * i, t, u, step, sign, 0.5) / 3;
    double l = 0; int bad = 0; for (double s = 1; s < most; s += 0.5) { if (!g.inside(p + t * s)) break; if (contrast(g, p + t * s, t, u, step, sign, 0.5) > 0.45 * c) { l = s; bad = 0; } else if (++bad > 3) break; }
    return l;
}
bool straight(const std::vector<P2>& p, P2& o, P2& d, double& spread, double& most) {   // A line through most of the points. spread: of half of them. most: of 85 %
    std::vector<P2> q = p;
    for (int pass = 0; pass < 5; ++pass) {
        if (q.size() < 6) return false;
        double x = 0, y = 0, xx = 0, xy = 0, yy = 0; for (P2 a : q) { x += a.x; y += a.y; } o = {x / double(q.size()), y / double(q.size())};
        for (P2 a : q) { const P2 b = a - o; xx += b.x * b.x; xy += b.x * b.y; yy += b.y * b.y; } const double t = 0.5 * std::atan2(2 * xy, xx - yy); d = {std::cos(t), std::sin(t)};
        std::vector<double> e; for (P2 a : p) e.push_back(std::fabs(cross(d, a - o))); std::vector<double> f = e; std::nth_element(f.begin(), f.begin() + long(f.size() / 2), f.end()); spread = f[f.size() / 2]; const size_t k = f.size() * 85 / 100; std::nth_element(f.begin(), f.begin() + long(k), f.end()); most = f[k];
        q.clear(); for (size_t i = 0; i < p.size(); ++i) if (e[i] <= std::max(1.0, 2.5 * spread)) q.push_back(p[i]);
    }
    return true;
}
// s = (a n + b) / (c n + 1): the positions of marks with the same distance in a perspective
struct Scale { double a = 1, b = 0, c = 0; double at(double n) const { return (a * n + b) / (c * n + 1); } };
bool fit(const std::vector<std::array<double, 2>>& v, Scale& s) {
    double m[3][4] = {};
    for (auto& q : v) { const double r[4] = {q[0], 1, -q[0] * q[1], q[1]}; for (int i = 0; i < 3; ++i) for (int j = 0; j < 4; ++j) m[i][j] += r[i] * r[j]; }
    for (int i = 0; i < 3; ++i) { int k = i; for (int j = i + 1; j < 3; ++j) if (std::fabs(m[j][i]) > std::fabs(m[k][i])) k = j; if (std::fabs(m[k][i]) < 1e-12) return false; std::swap(m[i], m[k]); for (int j = 0; j < 3; ++j) if (j != i) { const double f = m[j][i] / m[i][i]; for (int l = i; l < 4; ++l) m[j][l] -= f * m[i][l]; } }
    s = {m[0][3] / m[0][0], m[1][3] / m[1][1], m[2][3] / m[2][2]}; return std::isfinite(s.a + s.b + s.c);
}
// The marks that are longer repeat with a known sequence.
struct Kind { double step; int period; std::array<double, 32> size; };
std::vector<Kind> kinds() {
    std::vector<Kind> k; const auto make = [&](double step, int period, auto f) { Kind q{step, period, {}}; for (int i = 0; i < period; ++i) q.size[size_t(i)] = f(i); k.push_back(q); };
    make(5, 2, [](int i) { return i ? 0.0 : 1.0; });                                              // Only the marks of 5 and 10 mm are visible. Half inches look the same.
    make(1, 10, [](int i) { return i == 0 ? 1.0 : i == 5 ? 0.55 : 0.0; });                       // mm
    make(0.5, 20, [](int i) { return i == 0 ? 1.0 : i == 10 ? 0.75 : i % 2 == 0 ? 0.35 : 0.0; });  // Half mm
    for (int n : {8, 16, 32}) make(25.4 / n, n, [n](int i) { if (i == 0) return 1.0; double s = 0.75; for (int p = n / 2; p > 1; p /= 2, s -= n == 32 ? 0.19 : n == 16 ? 0.25 : 0.37) if (i % p == 0) return s; return 0.0; });   // Parts of an inch
    return k;
}
// 1: all marks with the same place in the period have the same length. 0: the period tells nothing. mean: the length for each place
double explains(const std::vector<Mark>& m, const std::vector<double>& l, int period, std::array<double, 32>& mean) {
    std::array<double, 32> n{}; mean = {}; double all = 0, rest = 0, sum = 0; for (double q : l) all += q / double(l.size());
    const auto place = [&](size_t i) { return size_t((m[i].n % period + period) % period); };
    for (size_t i = 0; i < l.size(); ++i) { mean[place(i)] += l[i]; ++n[place(i)]; } int used = 0; for (size_t k = 0; k < 32; ++k) if (n[k] > 0) { mean[k] /= n[k]; ++used; }
    for (size_t i = 0; i < l.size(); ++i) { rest += std::pow(l[i] - mean[place(i)], 2); sum += std::pow(l[i] - all, 2); }
    const double free = double(l.size()) - used; return used < period || free < period * 0.25 ? 0 : 1 - (rest / free) / std::max(sum / double(l.size() - 1), 1e-9);
}
void unitOf(const std::vector<Mark>& m, Ruler& r) {
    // The difference from the usual length of the marks near this one, so that the perspective has no effect
    std::vector<double> l; for (size_t i = 0; i < m.size(); ++i) {
        std::vector<double> t; for (size_t k = i > 10 ? i - 10 : 0; k < std::min(m.size(), i + 11); ++k) t.push_back(m[k].length); std::sort(t.begin(), t.end()); l.push_back(std::clamp(m[i].length / std::max(1.0, t[t.size() / 4]) - 1, -0.3, 2.5)); }
    double best = 0, second = 0, most = 1; int before = 0;
    for (const Kind& k : kinds()) {
        std::array<double, 32> mean; const double e = explains(m, l, k.period, mean); if (e < 0.4) continue;
        double top = -1; int place = 0; const double n = k.period;
        for (int phase = 0; phase < k.period; ++phase) {   // How well the lengths agree with the sequence, from -1 to 1
            double x = 0, y = 0, xx = 0, yy = 0, xy = 0; for (int i = 0; i < k.period; ++i) { const double a = k.size[size_t(i)], b = mean[size_t((i + phase) % k.period)]; x += a; y += b; xx += a * a; yy += b * b; xy += a * b; }
            const double e1 = (n * xy - x * y) / std::sqrt(std::max((n * xx - x * x) * (n * yy - y * y), 1e-9)); if (e1 > top) { top = e1; place = phase; }
        }
        if (top < 0.8) continue;
        const double v = e * top;              // A longer period always explains a little more.
        if (best == 0 || 1 - v < 0.85 * (1 - best)) { second = k.period % std::max(1, before) ? best : 0; best = v; r.step = k.step; before = k.period; r.zero = place; r.period = k.period; most = 1; }
        else if (k.period == 16 && before == 8 && v > best) { best = v; r.step = k.step; before = 16; r.zero = place; r.period = 16; most = 0.45; }   // Sixteenths are more usual than eighths, but the user must examine this.
    }
    r.sure = best > 0 ? std::clamp((best - 0.4) / 0.45, 0.0, 1.0) * std::clamp((best - second) / 0.05, 0.3, 1.0) : 0; r.sure *= 0.7 + 0.3 * std::pow(best, 4);   // Also the gaps between the marks make a row, but their lengths agree less.
    r.sure = std::min(r.sure, r.step == 5 ? 0.4 : before == 8 ? 0.45 : most);   // Eighths and sixteenths of an inch look almost the same.
}
// The marks are not exactly perpendicular to the row, and the perspective changes their direction along the row.
struct Lean { double a = 0, b = 0, n0 = 0; P2 t; P2 at(double n) const { const double k = a + b * (n - n0); return {t.x * std::cos(k) - t.y * std::sin(k), t.x * std::sin(k) + t.y * std::cos(k)}; } };
Lean lean(const Gray& g, const std::vector<Mark>& m, P2 t, P2 u, double step, int sign, double from, double to) {
    Lean r; r.t = t; const size_t half = m.size() / 2; double a[2] = {}, n[2] = {};
    for (size_t part = 0; part < 2; ++part) {
        const size_t i0 = part ? half : 0, i1 = part ? m.size() : half; double best = -1e18;
        for (size_t i = i0; i < i1; ++i) n[part] += m[i].n / double(i1 - i0);
        for (double k = -0.14; k <= 0.1401; k += 0.01) { const P2 d{t.x * std::cos(k) - t.y * std::sin(k), t.x * std::sin(k) + t.y * std::cos(k)}; double s = 0; const size_t jump = std::max<size_t>(1, (i1 - i0) / 24);
            for (size_t i = i0; i < i1; i += jump) for (double q = from; q <= to; q += std::max(1.0, (to - from) / 8)) s += contrast(g, m[i].p + d * q, d, u, step, sign, 0.5);
            if (s > best) { best = s; a[part] = k; } }
    }
    r.a = (a[0] + a[1]) / 2; r.n0 = (n[0] + n[1]) / 2; r.b = (a[1] - a[0]) / std::max(1.0, n[1] - n[0]); return r;
}
bool measure(const Gray& g, const Seed& s, int sign, Ruler& out, std::vector<Mark>& marks) {
    const P2 t = side(s.u); Row r = walk(g, s.p, s.u, t, s.step, sign, 1.5); if (r.m.size() < 10) return false;
    // All marks start at one straight line. It gives the exact direction of the row.
    P2 o, d; double spread = 0, wide = 0; bool have = false; double way = 1; Lean e0 = lean(g, r.m, t, s.u, s.step, sign, -1.2 * s.step, 1.2 * s.step);
    for (double w : {1.0, -1.0}) {
        std::vector<P2> e; for (auto& q : r.m) { const P2 v = e0.at(q.n) * w; e.push_back(q.p + v * extent(g, q.p, v, s.u, s.step, sign, s.step * 14)); }
        P2 a, b; double c, f; if (straight(e, a, b, c, f) && (!have || f < wide)) { o = a; d = b; spread = c; wide = f; way = -w; have = true; }
    }
    if (!have || spread > std::max(1.5, 0.25 * s.step) || std::fabs(dot(d, s.u)) < 0.7) return false;
    if (dot(d, s.u) < 0) d = d * -1;
    const P2 in = e0.at(r.m[r.m.size() / 2].n) * way; const double k = cross(d, in); if (std::fabs(k) < 0.5) return false;
    std::vector<double> lens; for (auto& q : r.m) lens.push_back(std::fabs(cross(d, q.p - o) / k) + extent(g, q.p, e0.at(q.n) * way, s.u, s.step, sign, s.step * 14));
    std::sort(lens.begin(), lens.end()); const double low = std::max(2.0, lens[lens.size() / 5] * 0.5);
    // Again, parallel to this line and in the lower half of the shortest marks
    const P2 mid = r.m[r.m.size() / 2].p, foot = mid - in * (cross(d, mid - o) / k);
    r = walk(g, foot + in * low, d, in, s.step / std::max(0.5, dot(d, s.u)), sign, std::max(0.5, low * 0.5)); if (r.m.size() < 10) return false;
    // The positions on the line, and only the marks that agree
    std::vector<std::array<double, 2>> v; for (auto& q : r.m) v.push_back({double(q.n), dot(q.p - in * low - o, d)});
    const double n0 = v[v.size() / 2][0], s0 = v[v.size() / 2][1], step = s.step; for (auto& q : v) { q[0] = (q[0] - n0) / 10; q[1] = (q[1] - s0) / step / 10; }
    Scale z; std::vector<std::array<double, 2>> u = v; std::vector<char> ok(v.size(), 1);
    for (int pass = 0; pass < 6; ++pass) { if (u.size() < 10 || !fit(u, z)) return false; u.clear(); for (size_t i = 0; i < v.size(); ++i) { ok[i] = std::fabs(z.at(v[i][0]) - v[i][1]) * 10 < (pass < 2 ? 0.3 : 0.14); if (ok[i]) u.push_back(v[i]); } }
    if (u.size() < 10 || double(u.size()) < 0.75 * double(v.size())) return false;
    e0 = lean(g, r.m, in, d, step, sign, 0, low); e0 = lean(g, r.m, in, d, step, sign, 0, low * 2);
    marks.clear(); for (size_t i = 0; i < r.m.size(); ++i) if (ok[i]) { Mark q = r.m[i]; q.length = low + extent(g, q.p, e0.at(q.n), d, step, sign, step * 14); marks.push_back(q); }
    // If there is also a mark in the middle between two marks, the step is two times too large.
    double c0 = 0, c1 = 0; for (size_t i = 0; i + 1 < marks.size(); ++i) { const P2 e = marks[i + 1].p - marks[i].p; if (marks[i + 1].n != marks[i].n + 1) continue; const double l = length(e) / 2, k = std::max(0.5, low * 0.5); c0 += contrast(g, marks[i].p, e0.at(marks[i].n), d, l, sign, k); c1 += contrast(g, marks[i].p + e * 0.5, e0.at(marks[i].n), d, l, sign, k); }
    if (c1 > 0.35 * c0) return false;
    const int first = marks.front().n, last = marks.back().n; if (double(marks.size()) < 0.7 * (last - first + 1)) return false;
    const auto at = [&](double n) { return o + d * (s0 + z.at((n - n0) / 10) * step * 10) + in * low; };
    out = {}; out.a = at(first); out.b = at(last); out.count = last - first; out.pixels = length(out.b - out.a) / out.count;
    const double x = length(at(first + 1) - out.a), y = length(out.b - at(last - 1)); out.stretch = std::max(x, y) / std::max(1e-6, std::min(x, y));
    out.bend = (z.c * (last - n0) / 10 + 1) / (z.c * (first - n0) / 10 + 1) - 1; for (auto& q : marks) out.places.push_back({q.n - first, q.p}); out.ta = e0.at(first); out.tb = e0.at(last);
    unitOf(marks, out); out.zero = ((out.zero - first) % out.period + out.period) % out.period; return true;
}
}

std::vector<Ruler> rulers(const Gray& src, const Stop* stop) {
    struct Found { double score; Ruler r; }; std::vector<Found> found; Gray g = src; double scale = 1;
    for (int level = 0; level < 4 && std::min(g.w, g.h) >= 60; ++level, scale *= 2) {
        if (level) g = half(g);
        std::vector<Seed> s; look(g, level, s, stop); std::sort(s.begin(), s.end(), [](auto& a, auto& b) { return a.score > b.score; });
        std::vector<Ruler> here; int tries = 0;
        for (const Seed& q : s) {
            if (stop && *stop) throw Stopped();
            // Not on a ruler that we have already
            const bool old = std::any_of(here.begin(), here.end(), [&](auto& r) { const P2 d = unit(r.b - r.a); const double x = dot(q.p - r.a, d); return x > -20 && x < length(r.b - r.a) + 20 && std::fabs(r.pixels / q.step - 1) < 0.2 && std::fabs(cross(d, q.p - r.a)) < r.pixels * 9; });
            if (old) continue;
            if (++tries > 60) break;
            Ruler best; double top = 0; std::vector<Mark> m;
            for (int part = 1; part <= 5; ++part) for (int sign : {-1, 1}) {   // Possibly the pattern of the longer marks was stronger.
                Seed t = q; t.step /= part; if (t.step < 2.4) break;
                Ruler r; if (measure(g, t, sign, r, m) && r.count * (0.15 + r.sure) > top) { top = r.count * (0.15 + r.sure); best = r; } }
            if (top <= 0) continue;
            here.push_back(best); best.a = best.a * scale; best.b = best.b * scale; best.pixels *= scale; for (auto& q : best.places) q.p = q.p * scale; found.push_back({top, best});
        }
    }
    std::sort(found.begin(), found.end(), [](auto& a, auto& b) { return a.score > b.score; });
    std::vector<Ruler> out;
    for (auto& f : found) {                // The same row in a different size of the picture
        const P2 d = unit(f.r.b - f.r.a), c = (f.r.a + f.r.b) * 0.5;
        if (std::any_of(out.begin(), out.end(), [&](auto& r) { const P2 e = unit(r.b - r.a); const double x = dot(c - r.a, e); return std::fabs(dot(d, e)) > 0.98 && x > 0 && x < length(r.b - r.a) && std::fabs(cross(e, c - r.a)) < 14 * r.pixels; }) && f.r.sure < 0.5) continue;
        if (std::none_of(out.begin(), out.end(), [&](auto& r) { return length(r.a - f.r.a) + length(r.b - f.r.b) < 6 * r.pixels || length(r.a - f.r.b) + length(r.b - f.r.a) < 6 * r.pixels; })) out.push_back(f.r);
        if (out.size() == 4) break;
    }
    return out;
}
}
