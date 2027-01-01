// SPDX-License-Identifier: LGPL-2.1-or-later
// Separates a part from its background with the colors, inside a rough frame. Our own code. The methods are known: two models of the colors that improve each other
// (C. Rother and others, "GrabCut", 2004), and the shortest border between two areas as a convex problem (A. Chambolle and T. Pock, 2011).
#include "photo.h"
#include <algorithm>
#include <numeric>
namespace occuphoto {
namespace {
struct Color { float l, a, b; };           // The brightness, red to green, and yellow to blue, 0 to 1
struct Field { int w = 0, h = 0; std::vector<Color> c; const Color& at(int x, int y) const { return c[size_t(y) * size_t(w) + size_t(x)]; } };
Color colorOf(double r, double g, double b) { return {float((r + g + b) / 765), float((r - g) / 255 * 0.5 + 0.5), float((r + g - 2 * b) / 510 * 0.5 + 0.5)}; }

// How frequently a color occurs
struct Model {
    static constexpr int N = 20; std::vector<float> v = std::vector<float>(N * N * N, 0); double sum = 0;
    static std::array<int, 3> cell(const Color& c) { const auto k = [](float x) { return std::clamp(int(x * N), 0, N - 1); }; return {k(c.l), k((c.a - 0.5f) * 1.8f + 0.5f), k((c.b - 0.5f) * 1.8f + 0.5f)}; }
    static size_t index(const Color& c) { const auto k = cell(c); return size_t((k[0] * N + k[1]) * N + k[2]); }
    void add(const Color& c, float n = 1) { v[index(c)] += n; sum += n; }
    void close() {                         // Similar colors help each other.
        for (int axis = 0; axis < 3; ++axis) { const int s = axis == 0 ? N * N : axis == 1 ? N : 1; std::vector<float> o = v;
            for (int i = 0; i < N * N * N; ++i) { const int k = i / s % N; o[size_t(i)] = 0.5f * v[size_t(i)] + 0.25f * ((k > 0 ? v[size_t(i - s)] : v[size_t(i)]) + (k < N - 1 ? v[size_t(i + s)] : v[size_t(i)])); } v = o; }
        for (float& x : v) x = float((x + 0.02) / (sum + 0.02 * N * N * N));
    }
    float of(const Color& c) const { return v[index(c)]; }
};
Color darker(const Color& c, float k) { return {c.l * k, 0.5f + (c.a - 0.5f) * k, 0.5f + (c.b - 0.5f) * k}; }   // The same surface in a shadow
// Groups of similar colors. Gives the number of the group for each pixel.
std::vector<char> groups(const Field& f, int count) {
    std::vector<std::array<double, 3>> c; const auto of = [](const Color& q) { return std::array<double, 3>{q.l, q.a * 2.0, q.b * 2.0}; }; const auto off = [](const std::array<double, 3>& a, const std::array<double, 3>& b) { double s = 0; for (size_t i = 0; i < 3; ++i) s += (a[i] - b[i]) * (a[i] - b[i]); return s; };
    c.push_back(of(f.c[f.c.size() / 2])); std::vector<char> id(f.c.size(), 0);
    while (int(c.size()) < count) { double most = -1; size_t at = 0; for (size_t i = 0; i < f.c.size(); i += 37) { double l = 1e9; for (auto& q : c) l = std::min(l, off(q, of(f.c[i]))); if (l > most) { most = l; at = i; } } c.push_back(of(f.c[at])); }
    for (int pass = 0; pass < 8; ++pass) {
        std::vector<std::array<double, 4>> s(c.size(), {0, 0, 0, 0});
        for (size_t i = 0; i < f.c.size(); ++i) { const auto q = of(f.c[i]); double l = 1e9; for (size_t k = 0; k < c.size(); ++k) { const double e = off(q, c[k]); if (e < l) { l = e; id[i] = char(k); } } auto& t = s[size_t(id[i])]; for (size_t k = 0; k < 3; ++k) t[k] += q[k]; t[3] += 1; }
        for (size_t k = 0; k < c.size(); ++k) if (s[k][3] > 0) for (size_t j = 0; j < 3; ++j) c[k][j] = s[k][j] / s[k][3];
    }
    return id;
}
// u = 1 on the part. cost: positive if the background is better. g: the price of the border between two pixels
void separate(int w, int h, const std::vector<float>& cost, const std::vector<float>& g, std::vector<float>& u, int passes, const Stop* stop) {
    std::vector<float> px(u.size(), 0), py(u.size(), 0), bar = u; const float t = 0.35f;
    for (int k = 0; k < passes; ++k) {
        if (stop && *stop) throw Stopped();
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) { const size_t i = size_t(y) * size_t(w) + size_t(x);
            px[i] = std::clamp(px[i] + t * (x + 1 < w ? bar[i + 1] - bar[i] : 0), -g[i], g[i]); py[i] = std::clamp(py[i] + t * (y + 1 < h ? bar[i + size_t(w)] - bar[i] : 0), -g[i], g[i]); }
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) { const size_t i = size_t(y) * size_t(w) + size_t(x);
            const float div = px[i] - (x ? px[i - 1] : 0) + py[i] - (y ? py[i - size_t(w)] : 0), n = std::clamp(u[i] + t * (div - cost[i]), 0.f, 1.f); bar[i] = 2 * n - u[i]; u[i] = n; }
    }
}
// The pixels that are connected to each other. Gives the number of each area, and the sizes
std::vector<int> areas(const std::vector<char>& m, int w, int h, std::vector<int>& size) {
    std::vector<int> id(m.size(), -1), stack; size.clear();
    for (size_t s = 0; s < m.size(); ++s) { if (!m[s] || id[s] >= 0) continue; const int n = int(size.size()); size.push_back(0); stack.push_back(int(s)); id[s] = n;
        while (!stack.empty()) { const int i = stack.back(); stack.pop_back(); ++size[size_t(n)]; const int x = i % w, y = i / w; for (auto [a, b] : {std::pair{x - 1, y}, {x + 1, y}, {x, y - 1}, {x, y + 1}}) if (a >= 0 && b >= 0 && a < w && b < h) { const size_t j = size_t(b * w + a); if (m[j] && id[j] < 0) { id[j] = n; stack.push_back(int(j)); } } } }
    return id;
}
void fill(std::vector<char>& m, int w, int h) {   // Only the area that goes to the border is outside.
    std::vector<char> o(m.size()); for (size_t i = 0; i < m.size(); ++i) o[i] = !m[i]; std::vector<int> n; const auto id = areas(o, w, h, n); std::vector<char> out(n.size(), 0);
    for (int x = 0; x < w; ++x) for (int y : {0, h - 1}) if (id[size_t(y * w + x)] >= 0) out[size_t(id[size_t(y * w + x)])] = 1;
    for (int y = 0; y < h; ++y) for (int x : {0, w - 1}) if (id[size_t(y * w + x)] >= 0) out[size_t(id[size_t(y * w + x)])] = 1;
    for (size_t i = 0; i < m.size(); ++i) m[i] = m[i] || !out[size_t(id[i])];
}
// Makes the area larger (way = 1) or smaller (way = 0) by this distance.
std::vector<char> grow(const std::vector<char>& m, int w, int h, double by, char way) {
    std::vector<char> o = m; const int r = int(std::ceil(by));
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) { if (m[size_t(y * w + x)] != way) continue;
        if (x && y && x + 1 < w && y + 1 < h && m[size_t(y * w + x - 1)] == way && m[size_t(y * w + x + 1)] == way && m[size_t((y - 1) * w + x)] == way && m[size_t((y + 1) * w + x)] == way) continue;   // Only the border has an effect.
        for (int j = std::max(0, y - r); j <= std::min(h - 1, y + r); ++j) for (int i = std::max(0, x - r); i <= std::min(w - 1, x + r); ++i) if ((i - x) * (i - x) + (j - y) * (j - y) <= by * by) o[size_t(j * w + i)] = way; }
    return o;
}
void largest(std::vector<char>& m, int w, int h) { std::vector<int> n; const auto id = areas(m, w, h, n); if (n.empty()) return; const int top = int(std::max_element(n.begin(), n.end()) - n.begin()); for (size_t i = 0; i < m.size(); ++i) m[i] = id[i] == top; }
// The line around the area with the value 0.5, between the pixels
std::vector<P2> around(const std::vector<float>& u, int w, int h) {
    const auto at = [&](int x, int y) { return x < 0 || y < 0 || x >= w || y >= h ? 0.f : u[size_t(y * w + x)]; }; std::vector<P2> best; std::vector<char> seen(size_t((w + 1) * (h + 1) * 4), 0);
    for (int sy = -1; sy < h; ++sy) for (int sx = -1; sx < w; ++sx) {   // Start between a pixel outside and the pixel to its right inside. The area is on the right side of the walk.
        if (!(at(sx, sy) < 0.5f && at(sx + 1, sy) >= 0.5f) || seen[size_t((sy + 1) * (w + 1) + sx + 1) * 4]) continue;
        std::vector<P2> l; int x = sx + 1, y = sy, d = 0;   // (x, y): the pixel inside. d: the side of it that is at the border: 0 left, 1 up, 2 right, 3 down
        static const int dx[4] = {-1, 0, 1, 0}, dy[4] = {0, -1, 0, 1};
        for (size_t k = 0; k < u.size() * 4; ++k) {
            const float in = at(x, y), ex = at(x + dx[d], y + dy[d]), f = std::clamp((in - 0.5f) / std::max(in - ex, 1e-6f), 0.f, 1.f); l.push_back({x + 0.5 + dx[d] * f, y + 0.5 + dy[d] * f}); if (d == 0) { char& s = seen[size_t((y + 1) * (w + 1) + x) * 4]; if (s) break; s = 1; }
            const int e = (d + 1) % 4, ax = x + dx[e], ay = y + dy[e];   // Clockwise on the picture
            if (at(ax, ay) < 0.5f) d = e; else if (at(ax + dx[d], ay + dy[d]) < 0.5f) { x = ax; y = ay; } else { x = ax + dx[d]; y = ay + dy[d]; d = (d + 3) % 4; }
            if (x == sx + 1 && y == sy && d == 0) break;
        }
        if (l.size() > best.size()) best = std::move(l);
    }
    return best;
}
// Moves each point of a closed line to the strongest change of the color near it. Neighbours move by almost the same distance, so a strong line next to the part does not pull one point away.
void sharpen(const Photo& p, std::vector<P2>& l, double reach) {
    std::vector<P2> q; { double all = 0; for (size_t i = 0; i < l.size(); ++i) all += length(l[(i + 1) % l.size()] - l[i]); const size_t n = std::clamp<size_t>(size_t(all / 2), 24, 900); double at = 0, next = 0; for (size_t i = 0; i < l.size() && q.size() < n; ++i) { const P2 a = l[i], d = l[(i + 1) % l.size()] - a; const double s = length(d); while (next <= at + s && q.size() < n && s > 0) { q.push_back(a + d * ((next - at) / s)); next += all / double(n); } at += s; } }
    const int n = int(q.size()); if (n < 12) return;
    std::vector<P2> mid(q.size()); for (int i = 0; i < n; ++i) { P2 m; for (int k = -3; k <= 3; ++k) m = m + q[size_t((i + k + n) % n)] * (1 / 7.0); mid[size_t(i)] = m; }
    const auto color = [&](P2 at) { std::array<double, 3> c{}; const double x = std::clamp(at.x - 0.5, 0.0, p.w - 1.001), y = std::clamp(at.y - 0.5, 0.0, p.h - 1.001); const int i = int(x), j = int(y); const double s = x - i, t = y - j;
        for (size_t k = 0; k < 3; ++k) { const auto v = [&](int a, int b) { return double(p.rgba[(size_t(b) * size_t(p.w) + size_t(a)) * 4 + k]); }; c[k] = (v(i, j) * (1 - s) + v(i + 1, j) * s) * (1 - t) + (v(i, j + 1) * (1 - s) + v(i + 1, j + 1) * s) * t; } return c; };
    const int m = std::max(2, int(std::lround(reach * 2))), wide = 2 * m + 1; const double step = reach / m; std::vector<double> v(q.size() * size_t(wide)); std::vector<P2> dir(q.size());
    for (int i = 0; i < n; ++i) { const P2 t = unit(mid[size_t((i + 3) % n)] - mid[size_t((i + n - 3) % n)]), u = side(t); dir[size_t(i)] = u; double top = 1;
        for (int k = 0; k < wide; ++k) { const P2 at = mid[size_t(i)] + u * ((k - m) * step); double e = 0; std::array<double, 3> a{}, b{}; for (double along : {-2.0, 0.0, 2.0}) for (double off : {0.8, 1.6}) { const auto x = color(at + u * off + t * along), y = color(at - u * off + t * along); for (size_t c = 0; c < 3; ++c) { a[c] += x[c]; b[c] += y[c]; } } for (size_t c = 0; c < 3; ++c) e += (a[c] - b[c]) * (a[c] - b[c]); e = std::sqrt(e); v[size_t(i * wide + k)] = e; top = std::max(top, e); }
        for (int k = 0; k < wide; ++k) v[size_t(i * wide + k)] = v[size_t(i * wide + k)] / (top + 60) - 0.25 * std::pow(double(k - m) / m, 2); }
    // The best sequence of distances. Two times around, so that the end agrees with the start.
    std::vector<double> sum(size_t(wide), 0); std::vector<char> from(size_t(2 * n * wide), 0);
    for (int i = 0; i < 2 * n; ++i) { std::vector<double> now(sum.size()); for (int k = 0; k < wide; ++k) { double best = -1e18; for (int j = std::max(0, k - 2); j <= std::min(wide - 1, k + 2); ++j) { const double e = sum[size_t(j)] - 0.25 * (k - j) * (k - j); if (e > best) { best = e; from[size_t(i * wide + k)] = char(j); } } now[size_t(k)] = best + v[size_t(i % n * wide + k)]; } sum = now; }
    int k = int(std::max_element(sum.begin(), sum.end()) - sum.begin()); l.resize(size_t(n));
    for (int i = 2 * n - 1; i >= n / 2; --i) { if (i < n + n / 2) { const int c = i % n; double off = k; if (k > 0 && k + 1 < wide) { const double a = v[size_t(c * wide + k - 1)], b = v[size_t(c * wide + k)], e = v[size_t(c * wide + k + 1)], w = a - 2 * b + e; if (w < 0) off += std::clamp(0.5 * (a - e) / w, -0.5, 0.5); } l[size_t(c)] = mid[size_t(c)] + dir[size_t(c)] * ((off - m) * step); } k = from[size_t(i * wide + k)]; }
}
// Circles in an area. Each strong change of the color votes for the centres that agree with its direction. Also a circle with a hidden part is found.
std::vector<Curve> circlesIn(const Photo& p, const std::vector<P2>& line, const Stop* stop) {
    double x0 = 1e9, y0 = 1e9, x1 = 0, y1 = 0; for (P2 q : line) { x0 = std::min(x0, q.x); y0 = std::min(y0, q.y); x1 = std::max(x1, q.x); y1 = std::max(y1, q.y); }
    const int ox = std::max(0, int(x0) - 3), oy = std::max(0, int(y0) - 3), w = std::min(p.w, int(x1) + 4) - ox, h = std::min(p.h, int(y1) + 4) - oy; if (w < 16 || h < 16) return {};
    // The strongest of the three colors gives the direction.
    std::vector<P2> g(size_t(w) * size_t(h)); std::vector<double> some; Gray ch[3]; for (size_t c = 0; c < 3; ++c) { ch[c] = {w, h, std::vector<float>(g.size())}; for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) ch[c].v[size_t(y * w + x)] = p.rgba[(size_t(oy + y) * size_t(p.w) + size_t(ox + x)) * 4 + c]; ch[c] = blur(ch[c], 1); }
    for (int y = 1; y < h - 1; ++y) for (int x = 1; x < w - 1; ++x) { P2 best; for (auto& c : ch) { const P2 d{(c.at(x + 1, y) - c.at(x - 1, y)) * 0.5, (c.at(x, y + 1) - c.at(x, y - 1)) * 0.5}; if (dot(d, d) > dot(best, best)) best = d; } g[size_t(y * w + x)] = best; some.push_back(length(best)); }
    std::nth_element(some.begin(), some.begin() + long(some.size() * 7 / 10), some.end()); const double low = std::max(4.0, some[some.size() * 7 / 10]);
    struct Point { P2 p, d; }; std::vector<Point> e;   // Only the top of each change
    for (int y = 2; y < h - 2; ++y) for (int x = 2; x < w - 2; ++x) { const P2 d = g[size_t(y * w + x)]; const double m = length(d); if (m < low) continue; const P2 u = d * (1 / m); const auto at = [&](double k) { const int i = int(std::lround(x + u.x * k)), j = int(std::lround(y + u.y * k)); return length(g[size_t(j * w + i)]); };
        const double a = at(-1), b = at(1); if (a > m || b >= m) continue; const double q = a - 2 * m + b, off = q < 0 ? std::clamp(0.5 * (a - b) / q, -0.5, 0.5) : 0; e.push_back({P2{x + 0.5, y + 0.5} + u * off, u}); }
    struct Found { double share; P2 c; double r; }; std::vector<Found> all; std::vector<float> vote(g.size());
    const double most = 0.45 * std::min(w, h);
    for (double r = 3.5; r < most; r *= 1.06) for (double way : {1.0, -1.0}) {
        if (stop && *stop) throw Stopped();
        std::fill(vote.begin(), vote.end(), 0.f);
        for (auto& q : e) { const P2 c = q.p + q.d * (way * r); const int i = int(c.x), j = int(c.y); if (i >= 1 && j >= 1 && i < w - 1 && j < h - 1) for (int b = -1; b <= 1; ++b) for (int a = -1; a <= 1; ++a) vote[size_t((j + b) * w + i + a)] += 1; }
        const float need = float(0.35 * 2 * M_PI * r);
        for (int y = 1; y < h - 1; ++y) for (int x = 1; x < w - 1; ++x) { const float v = vote[size_t(y * w + x)]; if (v < need) continue; bool top = true; for (int b = -1; b <= 1 && top; ++b) for (int a = -1; a <= 1; ++a) if (vote[size_t((y + b) * w + x + a)] > v) { top = false; break; } if (!top) continue;
            // The exact circle: the smallest error of the points near it, some times
            P2 c{x + 0.5, y + 0.5}; double rad = r; bool ok = true; double share = 0;
            for (int pass = 0; pass < 6 && ok; ++pass) { const double tol = pass < 2 ? std::max(1.5, 0.08 * rad) : std::max(0.7, 0.02 * rad); double m[3][4] = {}; std::array<char, 48> part{}; int n = 0;
                const double far = rad + tol + 1; auto to = std::lower_bound(e.begin(), e.end(), c.y - far, [](const Point& q, double y) { return q.p.y < y - 1; });
                for (; to != e.end() && to->p.y < c.y + far + 1; ++to) { const Point& q = *to; if (std::fabs(q.p.x - c.x) > far) continue; const P2 d = q.p - c; const double l = length(d); if (std::fabs(l - rad) > tol || l < 1 || dot(d, q.d) * way > -0.85 * l) continue; ++n; part[size_t((std::atan2(d.y, d.x) + M_PI) / (2 * M_PI) * 47.999)] = 1; const double v[4] = {d.x / l, d.y / l, 1, l - rad}; for (int i = 0; i < 3; ++i) for (int j = 0; j < 4; ++j) m[i][j] += v[i] * v[j]; }
                if (n < 8) { ok = false; break; }
                for (int i = 0; i < 3; ++i) { m[i][i] += 1e-3 * n; for (int j = 0; j < 3; ++j) if (j != i) { const double f = m[j][i] / m[i][i]; for (int k = i; k < 4; ++k) m[j][k] -= f * m[i][k]; } }
                c = c + P2{m[0][3] / m[0][0], m[1][3] / m[1][1]}; rad += m[2][3] / m[2][2]; share = double(std::accumulate(part.begin(), part.end(), 0)) / 48; ok = std::isfinite(c.x + c.y + rad) && rad > 2.5 && rad < most * 1.1 && c.x > 0 && c.y > 0 && c.x < w && c.y < h; }
            if (ok && share > std::clamp(0.9 - 0.0175 * rad, 0.5, 0.75)) all.push_back({share, c, rad}); }
    }
    // One circle for each place. A ring around a hole has the same centre, and the hole is the inner circle.
    std::sort(all.begin(), all.end(), [](auto& a, auto& b) { return a.share > b.share; }); std::vector<Found> one; for (auto& q : all) if (std::none_of(one.begin(), one.end(), [&](auto& o) { return length(o.c - q.c) + std::fabs(o.r - q.r) < std::max(1.5, 0.08 * q.r); })) one.push_back(q);
    std::sort(one.begin(), one.end(), [](auto& a, auto& b) { return a.r < b.r; }); all.clear(); for (auto& q : one) if (std::none_of(all.begin(), all.end(), [&](auto& o) { return length(o.c - q.c) < 0.3 * o.r && q.r < 1.5 * o.r; })) all.push_back(q);
    std::vector<Curve> out; for (auto& q : all) { const P2 c = q.c + P2{double(ox), double(oy)}; bool in = false; for (size_t i = 0, j = line.size() - 1; i < line.size(); j = i++) if ((line[i].y > c.y) != (line[j].y > c.y) && c.x < (line[j].x - line[i].x) * (c.y - line[i].y) / (line[j].y - line[i].y) + line[i].x) in = !in; if (!in) continue; Curve k; k.type = Curve::Circle; k.center = c; k.radius = q.r; k.a = k.b = c + P2{q.r, 0}; out.push_back(k); }
    std::sort(out.begin(), out.end(), [](auto& a, auto& b) { return a.radius > b.radius; }); return out;
}
}
Part partOf(const Photo& p, P2 a, P2 b, const Stop* stop) {
    if (a.x > b.x) std::swap(a.x, b.x);
    if (a.y > b.y) std::swap(a.y, b.y);
    a = {std::max(a.x, 0.0), std::max(a.y, 0.0)}; b = {std::min(b.x, double(p.w)), std::min(b.y, double(p.h))}; if (b.x - a.x < 16 || b.y - a.y < 16) throw Error("The frame is too small");
    // The area around the frame shows the background.
    const double rim = 0.2 * std::max(b.x - a.x, b.y - a.y); const int x0 = int(std::max(0.0, a.x - rim)), y0 = int(std::max(0.0, a.y - rim)), x1 = int(std::min(double(p.w), b.x + rim)), y1 = int(std::min(double(p.h), b.y + rim));
    const int k = std::max(1, int(std::ceil(std::max(x1 - x0, y1 - y0) / 300.0))), w = (x1 - x0) / k, h = (y1 - y0) / k; Field f{w, h, std::vector<Color>(size_t(w) * size_t(h))}; std::vector<char> clear(size_t(w) * size_t(h), 0);
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) { double s[4] = {}; for (int j = 0; j < k; ++j) for (int i = 0; i < k; ++i) { const uint8_t* q = &p.rgba[(size_t(y0 + y * k + j) * size_t(p.w) + size_t(x0 + x * k + i)) * 4]; for (int c = 0; c < 4; ++c) s[c] += q[c]; } const double n = k * k; f.c[size_t(y * w + x)] = colorOf(s[0] / n, s[1] / n, s[2] / n); clear[size_t(y * w + x)] = s[3] < n * 128; }
    const auto framed = [&](int x, int y) { const double u = x0 + (x + 0.5) * k, v = y0 + (y + 0.5) * k; return u > a.x && v > a.y && u < b.x && v < b.y; };
    // The price of a border is low at a change of the color.
    std::vector<float> g(f.c.size(), 1); double mean = 0; const auto change = [&](int x, int y) { const Color &c = f.at(x, y), &r = f.at(std::min(x + 1, w - 1), y), &d = f.at(x, std::min(y + 1, h - 1)); const auto q = [](const Color& s, const Color& t) { return (s.l - t.l) * (s.l - t.l) + 4 * (s.a - t.a) * (s.a - t.a) + 4 * (s.b - t.b) * (s.b - t.b); }; return q(c, r) + q(c, d); };
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) mean += change(x, y) / double(w * h);
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) g[size_t(y * w + x)] = float(0.15 + 2.2 * std::exp(-change(x, y) / std::max(2 * mean, 1e-9)));
    std::vector<float> u(f.c.size(), 0), cost(f.c.size()); for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) { const double c = std::hypot((x0 + (x + 0.5) * k - (a.x + b.x) / 2) / (b.x - a.x), (y0 + (y + 0.5) * k - (a.y + b.y) / 2) / (b.y - a.y)) * 2; u[size_t(y * w + x)] = c < 0.75 && !clear[size_t(y * w + x)]; }   // First, the part is probably in the middle.
    // A surface of the part can have the color of the background. It is only background if it goes to the frame.
    std::vector<char> inside(u.size(), 0); { const auto group = groups(f, 8); const double k1 = k; for (char c = 0; c < 8; ++c) { std::vector<char> q(u.size()); for (size_t i = 0; i < q.size(); ++i) q[i] = group[i] == c; std::vector<int> n; const auto id = areas(q, w, h, n); std::vector<char> out(n.size(), 0);
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) { const size_t i = size_t(y * w + x); if (q[i] && !framed(x, y)) out[size_t(id[i])] = 1; } for (size_t i = 0; i < q.size(); ++i) if (q[i] && !out[size_t(id[i])] && n[size_t(id[i])] > 0.004 * (b.x - a.x) * (b.y - a.y) / (k1 * k1)) inside[i] = 1; } }
    for (int pass = 0; pass < 6; ++pass) {
        Model in, out; for (size_t i = 0; i < u.size(); ++i) if (!clear[i]) { if (u[i] >= 0.5f) in.add(f.c[i]); else { out.add(f.c[i]); for (float q : {0.25f, 0.4f, 0.6f}) out.add(darker(f.c[i], q), 0.1f); } } if (in.sum < 30) throw Error("The app did not find a part in this frame");
        in.close(); out.close();
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) { const size_t i = size_t(y * w + x); cost[i] = !framed(x, y) || clear[i] ? 20.f : std::clamp(std::log(out.of(f.c[i]) / in.of(f.c[i])), -4.f, 4.f); if (inside[i]) cost[i] = std::min(cost[i], 0.f); }
        separate(w, h, cost, g, u, pass == 5 ? 300 : 120, stop);
    }
    // The largest area, without its holes
    std::vector<char> m(u.size()); for (size_t i = 0; i < u.size(); ++i) m[i] = u[i] >= 0.5f;
    // A hole near the side can have a thin opening. Close it, and fill all holes.
    const double reach = 0.02 * std::sqrt(double(std::count(m.begin(), m.end(), 1))) + 1; auto shut = grow(m, w, h, reach, 1); fill(shut, w, h); shut = grow(shut, w, h, reach, 0);
    { std::vector<char> more(m.size()); for (size_t i = 0; i < m.size(); ++i) more[i] = shut[i] && !m[i]; std::vector<int> n; const auto id = areas(more, w, h, n); for (size_t i = 0; i < m.size(); ++i) if (id[i] >= 0 && n[size_t(id[i])] > 2 * reach * reach) m[i] = 1; } fill(m, w, h);
    // Cut thin connections to other objects.
    auto core = grow(m, w, h, 2 * reach, 0); largest(core, w, h); core = grow(core, w, h, 3 * reach, 1); for (size_t i = 0; i < m.size(); ++i) m[i] = m[i] && core[i]; largest(m, w, h);
    for (size_t i = 0; i < u.size(); ++i) u[i] = m[i] ? std::max(u[i], 0.5f) : std::min(u[i], 0.499f);
    Part r; for (P2 q : around(u, w, h)) r.line.push_back({x0 + q.x * k, y0 + q.y * k}); if (r.line.size() < 12) throw Error("The app did not find a part in this frame");
    const double size = std::sqrt(double(std::count(m.begin(), m.end(), 1))) * k; sharpen(p, r.line, std::max(2.5 * k, 0.018 * size));
    r.outline = shapeOf(r.line, std::max(0.6, 0.005 * size)); r.circles = circlesIn(p, r.line, stop);
    return r;
}
}
