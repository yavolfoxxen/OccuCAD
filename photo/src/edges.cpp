// SPDX-License-Identifier: LGPL-2.1-or-later
// Finds the edges of a photo and makes lines, arcs and circles. Our own code. The methods are known: J. Canny (1986) for the edges, F. Devernay (1995) for
// positions between the pixels, and fits with the smallest sum of squares.
#include "photo.h"
#include <algorithm>
#include <numeric>
namespace occuphoto {
namespace {
constexpr double kPi = 3.14159265358979323846, kTol = 0.9;   // The largest distance in pixels from a point of the edge to its curve
double turn(double a) { a = std::fmod(a, 2 * kPi); return a < 0 ? a + 2 * kPi : a; }
double angle(P2 c, P2 p) { return std::atan2(p.y - c.y, p.x - c.x); }

struct Dot { P2 p, g; float m; };          // The position, the direction of the gradient, and its strength
struct Chain { std::vector<P2> p; bool closed = false; };

std::vector<Chain> chains(const Gray& src, double detail, double smallest, const Stop* stop) {
    const double sigma = 1.2; const Gray g = blur(src, sigma); const int w = g.w, h = g.h;
    std::vector<float> m(g.v.size()); std::vector<float> some;
    const auto grad = [&](int x, int y) { return P2{(g.at(x + 1, y) - g.at(x - 1, y)) * 0.5, (g.at(x, y + 1) - g.at(x, y - 1)) * 0.5}; };
    for (int y = 1; y < h - 1; ++y) for (int x = 1; x < w - 1; ++x) { const P2 d = grad(x, y); m[size_t(y) * size_t(w) + size_t(x)] = float(std::sqrt(d.x * d.x + d.y * d.y)); }
    if (stop && *stop) throw Stopped();
    for (size_t i = 0; i < m.size(); i += 17) some.push_back(m[i]);
    std::nth_element(some.begin(), some.begin() + long(some.size() / 2), some.end());
    const double noise = some[some.size() / 2] / 1.177;   // The middle value of noise
    const double step = 70 * std::pow(0.1, std::clamp(detail, 0.0, 1.0));       // A step of the brightness from 70 to 7
    const float high = float(std::max(step / (sigma * 2.5066), 5 * noise)), low = float(std::max(double(high) * 0.35, 3 * noise));
    std::vector<int> id(m.size(), -1); std::vector<Dot> dots; std::vector<std::array<int, 2>> cell;
    for (int y = 2; y < h - 2; ++y) for (int x = 2; x < w - 2; ++x) {
        const size_t i = size_t(y) * size_t(w) + size_t(x); const float b = m[i]; if (b < low) continue;
        const P2 d = grad(x, y); const bool flat = std::fabs(d.x) >= std::fabs(d.y); const size_t s = flat ? 1 : size_t(w); const float a = m[i - s], c = m[i + s];
        if (!(a < b && b >= c)) continue;
        const double q = double(a) - 2.0 * b + c, off = q < 0 ? std::clamp(0.5 * (a - c) / q, -0.5, 0.5) : 0;
        id[i] = int(dots.size()); dots.push_back({{x + 0.5 + (flat ? off : 0), y + 0.5 + (flat ? 0 : off)}, d * (1 / double(b)), b}); cell.push_back({x, y});
    }
    if (stop && *stop) throw Stopped();
    // Each point has one next point and one point before it. The bright side is always on the same side of the chain.
    std::vector<int> next(dots.size(), -1), before(dots.size(), -1);
    const auto best = [&](size_t e, double way) {
        int found = -1; double least = 1e9; const auto [cx, cy] = cell[e]; const P2 t = side(dots[e].g) * way;
        for (int j = -2; j <= 2; ++j) for (int k = -2; k <= 2; ++k) {
            const int n = id[size_t(cy + j) * size_t(w) + size_t(cx + k)]; if (n < 0 || n == int(e)) continue;
            const P2 d = dots[size_t(n)].p - dots[e].p; const double l = length(d), along = dot(d, t);
            if (dot(dots[e].g, dots[size_t(n)].g) < 0.5 || along < 0.5 * l) continue;
            const double cost = l + 1.5 * std::fabs(cross(d, t)) / std::max(l, 1e-6) ; if (cost < least) { least = cost; found = n; }
        }
        return found;
    };
    for (size_t e = 0; e < dots.size(); ++e) {
        const int f = best(e, 1); if (f < 0) continue;
        const int was = before[size_t(f)]; const double l = length(dots[size_t(f)].p - dots[e].p);
        if (was >= 0) { if (length(dots[size_t(f)].p - dots[size_t(was)].p) <= l) continue; next[size_t(was)] = -1; }
        next[e] = f; before[size_t(f)] = int(e);
    }
    std::vector<Chain> out; std::vector<char> used(dots.size(), 0);
    const auto follow = [&](size_t start, bool closed) {
        Chain c; c.closed = closed; bool strong = false; double len = 0;
        for (int e = int(start); e >= 0 && !used[size_t(e)]; e = next[size_t(e)]) { used[size_t(e)] = 1; strong = strong || dots[size_t(e)].m >= high; if (!c.p.empty()) len += length(dots[size_t(e)].p - c.p.back()); c.p.push_back(dots[size_t(e)].p); }
        if (strong && len >= smallest && c.p.size() >= 6) out.push_back(std::move(c));
    };
    for (size_t e = 0; e < dots.size(); ++e) if (before[e] < 0) follow(e, false);
    for (size_t e = 0; e < dots.size(); ++e) if (!used[e]) follow(e, true);
    return out;
}

// The sums of a chain, so that a fit of each part needs the same short time.
struct Sums {
    P2 o; std::vector<std::array<double, 9>> s;   // x, y, xx, xy, yy, z = xx + yy, xz, yz, zz
    explicit Sums(const std::vector<P2>& p) : o(p[p.size() / 2]), s(p.size() + 1) {
        for (size_t i = 0; i < p.size(); ++i) { const double x = p[i].x - o.x, y = p[i].y - o.y, z = x * x + y * y; const std::array<double, 9> a{x, y, x * x, x * y, y * y, z, x * z, y * z, z * z}; for (size_t k = 0; k < 9; ++k) s[i + 1][k] = s[i][k] + a[k]; }
    }
    std::array<double, 9> of(size_t i, size_t j) const { std::array<double, 9> r; const double n = double(j - i); for (size_t k = 0; k < 9; ++k) r[k] = (s[j][k] - s[i][k]) / n; return r; }
};
struct Fit { bool line = true; P2 c, d; double r = 0, rms = 1e9; double off(P2 p) const { return line ? std::fabs(cross(d, p - c)) : std::fabs(length(p - c) - r); } };
Fit lineOf(const Sums& s, size_t i, size_t j) {
    const auto a = s.of(i, j); const double xx = a[2] - a[0] * a[0], xy = a[3] - a[0] * a[1], yy = a[4] - a[1] * a[1], t = 0.5 * std::atan2(2 * xy, xx - yy);
    Fit f; f.c = s.o + P2{a[0], a[1]}; f.d = {std::cos(t), std::sin(t)};
    f.rms = std::sqrt(std::max(0.0, xx * f.d.y * f.d.y - 2 * xy * f.d.x * f.d.y + yy * f.d.x * f.d.x)); return f;
}
Fit arcOf(const Sums& s, size_t i, size_t j) {   // The smallest sum of (distance^2 - r^2)^2, divided by the gradient (Pratt, 1987, for an arc: Newton steps)
    Fit f; f.line = false; const auto a = s.of(i, j); const double mx = a[0], my = a[1];
    // Sums around the middle
    const double xx = a[2] - mx * mx, xy = a[3] - mx * my, yy = a[4] - my * my, z = xx + yy, m2 = mx * mx + my * my;
    const double xz = a[6] - 2 * mx * a[2] - 2 * my * a[3] + m2 * mx - mx * (a[5] - 2 * (mx * mx + my * my) + m2);
    const double yz = a[7] - 2 * mx * a[3] - 2 * my * a[4] + m2 * my - my * (a[5] - 2 * (mx * mx + my * my) + m2);
    const double qq = a[8] + 4 * mx * mx * a[2] + 4 * my * my * a[4] + m2 * m2 - 4 * mx * a[6] - 4 * my * a[7] + 2 * m2 * a[5] + 8 * mx * my * a[3] - 4 * m2 * mx * mx - 4 * m2 * my * my;
    const double cov = xx * yy - xy * xy, a2 = 4 * cov - 3 * z * z - qq, a1 = qq * z + 4 * cov * z - xz * xz - yz * yz - z * z * z;
    const double a0 = xz * xz * yy + yz * yz * xx - qq * cov - 2 * xz * yz * xy + z * z * cov;
    double x = 0, y = a0;
    for (int k = 0; k < 30; ++k) { const double dy = a1 + x * (2 * a2 + 16 * x * x), n = x - y / dy; if (n == x || !std::isfinite(n)) break; const double v = a0 + n * (a1 + n * (a2 + 4 * n * n)); if (std::fabs(v) >= std::fabs(y)) break; x = n; y = v; }
    const double det = x * x - x * z + cov; if (!(std::fabs(det) > 1e-9)) return f;
    const P2 c{(xz * (yy - x) - yz * xy) / det / 2, (yz * (xx - x) - xz * xy) / det / 2};
    f.c = s.o + P2{mx + c.x, my + c.y}; f.r = std::sqrt(c.x * c.x + c.y * c.y + z + 2 * x); if (!std::isfinite(f.r) || !(f.r > 0.5)) { f.rms = 1e9; return f; }
    // (d^2 - r^2) / 2r is almost d - r.
    const double k = c.x * c.x + c.y * c.y - f.r * f.r;
    const double e = qq + 4 * (c.x * c.x * xx + 2 * c.x * c.y * xy + c.y * c.y * yy) + k * k - 4 * (c.x * xz + c.y * yz) + 2 * k * z;
    f.rms = std::sqrt(std::max(0.0, e)) / (2 * f.r); return f;
}
struct Part { size_t i, j; Fit f; };
bool good(const Fit& f, const std::vector<P2>& p, size_t i, size_t j) {
    if (f.rms > 0.45) return false;
    size_t bad = 0; for (size_t k = i; k < j; ++k) if (f.off(p[k]) > kTol) { if (f.off(p[k]) > 2 * kTol || ++bad > 1 + (j - i) / 50) return false; }
    return true;
}
template <class F> size_t longest(const std::vector<P2>& p, size_t i, size_t least, F fit) {   // The end of the longest part from i that one curve can describe
    const size_t n = p.size(); size_t ok = i, step = least; if (i + least > n) return i;
    const auto test = [&](size_t j) { return good(fit(i, j), p, i, j); };
    if (!test(i + least)) return i;
    ok = i + least;
    for (;; step *= 2) { const size_t j = std::min(n, i + step * 2); if (j == ok) return ok; if (test(j)) { ok = j; continue; }
        size_t bad = j; while (bad - ok > 1) { const size_t k = (ok + bad) / 2; (test(k) ? ok : bad) = k; } return ok; }
}
std::vector<Part> divide(const std::vector<P2>& p, const Sums& s) {
    std::vector<Part> out; size_t i = 0;
    while (i + 5 <= p.size()) {
        const auto lf = [&](size_t a, size_t b) { return lineOf(s, a, b); }; const auto af = [&](size_t a, size_t b) { return arcOf(s, a, b); };
        const size_t l = longest(p, i, 5, lf), a = longest(p, i, 8, af);
        if (l == i && a == i) { ++i; continue; }
        const bool arc = a > i && double(a - i) > 1.35 * double(l - i) + 3; const size_t j = arc ? a : l;
        out.push_back({i, j, arc ? arcOf(s, i, j) : lineOf(s, i, j)}); i = j;
    }
    // Put each limit between two parts at the best place. The first search always goes too far.
    const auto fit = [&](bool line, size_t a, size_t b) { return line ? lineOf(s, a, b) : arcOf(s, a, b); };
    for (int pass = 0; pass < 2; ++pass) for (size_t k = 0; k + 1 < out.size(); ++k) {
        Part &a = out[k], &b = out[k + 1]; if (b.i != a.j) continue;
        const size_t lo = std::max(a.i + (a.f.line ? 4 : 7), a.j > 40 ? a.j - 40 : 0), hi = std::min(b.j - (b.f.line ? 4 : 7), a.j + 40); size_t at = a.j; double least = 1e18;
        for (size_t c = lo; c <= hi && lo < hi; ++c) { const Fit f = fit(a.f.line, a.i, c), g = fit(b.f.line, c, b.j); const double e = f.rms * f.rms * double(c - a.i) + g.rms * g.rms * double(b.j - c); if (e < least) { least = e; at = c; } }
        if (at != a.j) { a.j = b.i = at; a.f = fit(a.f.line, a.i, a.j); b.f = fit(b.f.line, b.i, b.j); }
    }
    // One curve is better than two.
    for (size_t k = 0; k + 1 < out.size();) {
        Part &a = out[k], &b = out[k + 1]; bool one = false;
        if (b.i == a.j) for (bool line : {true, false}) { const Fit f = fit(line, a.i, b.j); if (!one && good(f, p, a.i, b.j)) { a.j = b.j; a.f = f; one = true; } }
        if (one) { out.erase(out.begin() + long(k) + 1); if (k) --k; } else ++k;
    }
    // The blur makes a corner round, so the last points before a corner are not correct.
    for (Part& q : out) { const size_t cut = std::min<size_t>(3, (q.j - q.i) / 6); if (cut) { const Fit f = fit(q.f.line, q.i + cut, q.j - cut); if (f.rms < 1e8) q.f = f; } }
    return out;
}
P2 on(const Fit& f, P2 p) { return f.line ? f.c + f.d * dot(p - f.c, f.d) : f.c + unit(p - f.c) * f.r; }
Curve curveOf(const Part& q, const std::vector<P2>& p) {
    Curve c; c.a = on(q.f, p[q.i]); c.b = on(q.f, p[q.j - 1]); if (q.f.line) return c;
    c.type = Curve::Arc; c.center = q.f.c; c.radius = q.f.r; double sum = 0;
    for (size_t k = q.i; k + 1 < q.j; ++k) sum += std::remainder(angle(c.center, p[k + 1]) - angle(c.center, p[k]), 2 * kPi);
    if (std::fabs(sum) > 2 * kPi * 0.94) { c.type = Curve::Circle; c.a = c.b = c.center + P2{c.radius, 0}; return c; }
    if (sum < 0) std::swap(c.a, c.b);
    return c;
}
P2* endsOf(Curve& c, int i) { return i ? &c.b : &c.a; }

// Joins parts of the same line or of the same circle with a small space between them.
void join(std::vector<Curve>& c, double gap) {
    std::sort(c.begin(), c.end(), [](auto& a, auto& b) { return a.size() > b.size(); });
    for (size_t i = 0; i < c.size(); ++i) for (size_t j = i + 1; j < c.size();) {
        Curve &a = c[i], &b = c[j]; bool one = false;
        if (a.type == Curve::Line && b.type == Curve::Line) {
            const P2 d = unit(a.b - a.a), e = unit(b.b - b.a); const double la = length(a.b - a.a), s = dot(b.a - a.a, d), t = dot(b.b - a.a, d), space = std::max(std::min(s, t) - la, -std::max(s, t));
            if (dot(d, e) > 0.995 && space < std::min(gap, std::min(la, b.size()) * 0.5) && space > -3 && std::fabs(cross(d, b.a - a.a)) < 1.2 && std::fabs(cross(d, b.b - a.a)) < 1.2) { if (t > la) a.b = b.b; else a.a = b.a; one = true; }
        } else if (a.type != Curve::Line && b.type != Curve::Line && length(a.center - b.center) + std::fabs(a.radius - b.radius) < std::max(1.5, std::min(4.0, a.radius * 0.03))) {
            if (a.type == Curve::Circle) one = true;
            else if (b.type == Curve::Arc) {
                const double ga = turn(angle(a.center, b.a) - angle(a.center, a.b)) * a.radius, gb = turn(angle(a.center, a.a) - angle(a.center, b.b)) * a.radius, near = std::max(gap, a.radius * 0.15);
                const double whole = 2 * kPi * a.radius;
                const bool after = ga < near || ga > whole - 4, ahead = gb < near || gb > whole - 4;
                if (after || ahead) {
                    const double k = b.size() / (a.size() + b.size()); a.center = a.center * (1 - k) + b.center * k; a.radius = a.radius * (1 - k) + b.radius * k;
                    if (after) a.b = b.b;
                    if (ahead) a.a = b.a;
                    if (after && ahead) a.type = Curve::Circle;
                    a.a = a.center + unit(a.a - a.center) * a.radius; a.b = a.center + unit(a.b - a.center) * a.radius; one = true;
                }
            }
        }
        if (one) { c.erase(c.begin() + long(j)); j = i + 1; } else ++j;
    }
    for (Curve& k : c) if (k.type == Curve::Arc && k.sweep() > 2 * kPi * 0.9) { k.type = Curve::Circle; k.a = k.b = k.center + P2{k.radius, 0}; }
}
// Two curves with ends that are near to each other get the same end: the point where they cross.
bool meet(const Curve& a, const Curve& b, P2 near, double reach, P2& out) {
    const auto take = [&](P2 p) { if (length(p - near) > reach) return false; out = p; return true; };
    if (a.type == Curve::Line && b.type == Curve::Line) {
        const P2 d = a.b - a.a, e = b.b - b.a; const double k = cross(d, e); if (std::fabs(k) < 0.1 * length(d) * length(e)) return false;
        return take(a.a + d * (cross(b.a - a.a, e) / k));
    }
    if (b.type == Curve::Line) return meet(b, a, near, reach, out);
    P2 x[2];
    if (a.type == Curve::Line) {
        const P2 d = unit(a.b - a.a), f = a.a + d * dot(b.center - a.a, d); const double h = length(f - b.center);
        if (h >= b.radius) return h < b.radius + 1.5 && take(b.center + unit(f - b.center) * b.radius);
        const double s = std::sqrt(b.radius * b.radius - h * h); x[0] = f + d * s; x[1] = f - d * s;
        if (s < reach) return take(f);    // The line almost touches the circle.
    } else {
        const P2 d = b.center - a.center; const double l = length(d); if (l < 1e-6) return false;
        const double s = (l * l + a.radius * a.radius - b.radius * b.radius) / (2 * l), q = a.radius * a.radius - s * s; const P2 f = a.center + unit(d) * s;
        if (q <= reach * reach) return q > -4 * a.radius && take(a.center + unit(near - a.center) * a.radius);
        const P2 n = side(unit(d)) * std::sqrt(q); x[0] = f + n; x[1] = f - n;
    }
    return take(length(x[0] - near) < length(x[1] - near) ? x[0] : x[1]);
}
void corners(std::vector<Curve>& c, double reach) {
    struct End { size_t curve; int end; }; struct Pair { double l; End a, b; };
    std::vector<End> e; for (size_t i = 0; i < c.size(); ++i) if (c[i].type != Curve::Circle) for (int k : {0, 1}) e.push_back({i, k});
    const auto at = [&](const End& q) { return q.end ? c[q.curve].b : c[q.curve].a; };
    std::sort(e.begin(), e.end(), [&](auto& a, auto& b) { return at(a).x < at(b).x; });
    std::vector<Pair> pairs;
    for (size_t i = 0; i < e.size(); ++i) for (size_t j = i + 1; j < e.size() && at(e[j]).x - at(e[i]).x <= reach; ++j) if (e[i].curve != e[j].curve) { const double l = length(at(e[i]) - at(e[j])); if (l <= reach) pairs.push_back({l, e[i], e[j]}); }
    std::sort(pairs.begin(), pairs.end(), [](auto& a, auto& b) { return a.l < b.l; });
    std::vector<std::array<char, 2>> done(c.size(), {0, 0});
    for (const Pair& q : pairs) {
        char &x = done[q.a.curve][size_t(q.a.end)], &y = done[q.b.curve][size_t(q.b.end)]; if (x || y) continue;
        Curve &a = c[q.a.curve], &b = c[q.b.curve]; P2 p; const P2 mid = (at(q.a) + at(q.b)) * 0.5;
        if (length(a.b - a.a) < reach || length(b.b - b.a) < reach || !meet(a, b, mid, reach, p)) continue;
        *endsOf(a, q.a.end) = p; *endsOf(b, q.b.end) = p; x = y = 1;
    }
}
}

double Curve::sweep() const { return type == Circle ? 2 * kPi : type == Line ? 0 : turn(angle(center, b) - angle(center, a)); }
double Curve::size() const { return type == Line ? length(b - a) : sweep() * radius; }
P2 Curve::middle() const { if (type == Line) return (a + b) * 0.5; const double t = angle(center, a) + sweep() / 2; return center + P2{std::cos(t), std::sin(t)} * radius; }
P2 Curve::nearest(P2 p) const {
    if (type == Line) { const P2 d = b - a; const double l = dot(d, d); return l > 0 ? a + d * std::clamp(dot(p - a, d) / l, 0.0, 1.0) : a; }
    if (type == Circle || turn(angle(center, p) - angle(center, a)) <= sweep()) return center + unit(p - center) * radius;
    return length(p - a) < length(p - b) ? a : b;
}

std::vector<Curve> edges(const Gray& g, const EdgeOptions& o, const Stop* stop) {
    const double small = o.smallest > 0 ? o.smallest : std::max(12.0, std::max(g.w, g.h) * 0.01);
    std::vector<Curve> out;
    for (Chain& c : chains(g, o.detail, small, stop)) {
        if (stop && *stop) throw Stopped();
        if (c.closed && c.p.size() > 20) {   // A full circle, or a shape. The chain of a shape starts at a corner.
            const Sums s(c.p); const Fit f = arcOf(s, 0, c.p.size());
            if (good(f, c.p, 0, c.p.size())) { Curve k; k.type = Curve::Circle; k.center = f.c; k.radius = f.r; k.a = k.b = f.c + P2{f.r, 0}; out.push_back(k); continue; }
            size_t at = 0; double most = -1; const size_t n = c.p.size(), k = std::min<size_t>(8, n / 4);
            for (size_t i = 0; i < n; ++i) { const double v = 1 - dot(unit(c.p[i] - c.p[(i + n - k) % n]), unit(c.p[(i + k) % n] - c.p[i])); if (v > most) { most = v; at = i; } }
            std::rotate(c.p.begin(), c.p.begin() + long(at), c.p.end());
            // Without a corner, this is possibly the middle of a curve. The end of the longest part is a better start.
            size_t end = 0, longest = 0; for (const Part& q : divide(c.p, Sums(c.p))) if (q.j - q.i > longest) { longest = q.j - q.i; end = q.j; }
            std::rotate(c.p.begin(), c.p.begin() + long(end % n), c.p.end()); c.p.push_back(c.p.front());
        }
        const Sums s(c.p);
        for (const Part& q : divide(c.p, s)) { const Curve k = curveOf(q, c.p); if (k.size() >= 5) out.push_back(k); }
    }
    if (out.size() > o.most * 3) { std::sort(out.begin(), out.end(), [](auto& a, auto& b) { return a.size() > b.size(); }); out.resize(o.most * 3); }
    join(out, std::max(8.0, small * 0.5));
    if (stop && *stop) throw Stopped();
    corners(out, 7);
    std::erase_if(out, [&](const Curve& c) { return c.size() < std::min(small, 12.0); });
    std::sort(out.begin(), out.end(), [](auto& a, auto& b) { return a.size() > b.size(); });
    if (out.size() > o.most) out.resize(o.most);
    return out;
}

std::vector<int> outline(const std::vector<Curve>& c, int first) {
    std::vector<int> out; if (first < 0 || size_t(first) >= c.size()) return out;
    std::vector<char> have(c.size(), 0); have[size_t(first)] = 1; out.push_back(first);
    for (size_t k = 0; k < out.size(); ++k) { const Curve a = c[size_t(out[k])]; if (a.type == Curve::Circle) continue;
        for (size_t i = 0; i < c.size(); ++i) if (!have[i] && c[i].type != Curve::Circle) for (P2 p : {a.a, a.b}) for (P2 q : {c[i].a, c[i].b}) if (!have[i] && length(p - q) < 0.01) { have[i] = 1; out.push_back(int(i)); } }
    return out;
}

std::vector<Snap> snaps(const std::vector<Curve>& c, P2 p, double radius) {
    std::vector<Snap> out;
    const auto add = [&](Snap::Kind k, P2 q, size_t i) { if (length(q - p) <= radius && !std::any_of(out.begin(), out.end(), [&](auto& s) { return length(s.p - q) < 0.01; })) out.push_back({k, q, int(i)}); };
    double least = radius; int on = -1;
    for (size_t i = 0; i < c.size(); ++i) {
        const Curve& k = c[i];
        if (k.type != Curve::Circle) { add(Snap::End, k.a, i); add(Snap::End, k.b, i); add(Snap::Middle, k.middle(), i); }
        if (k.type != Curve::Line) add(Snap::Center, k.center, i);
        const double d = k.distance(p); if (d <= least) { least = d; on = int(i); }
    }
    std::stable_sort(out.begin(), out.end(), [&](auto& a, auto& b) { const double k = a.kind == Snap::Middle ? 1.5 : 1, l = b.kind == Snap::Middle ? 1.5 : 1; return length(a.p - p) * k < length(b.p - p) * l; });
    if (on >= 0) out.push_back({Snap::On, c[size_t(on)].nearest(p), on});
    return out;
}
}
