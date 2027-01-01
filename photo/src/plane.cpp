// SPDX-License-Identifier: LGPL-2.1-or-later
// The perspective of a photo: a sheet of a known size gives the view from above and the position of the camera. Our own code.
#include "photo.h"
#include <algorithm>
namespace occuphoto {
P2 Matrix::operator()(P2 p) const { const double d = depth(p); return {(m[0] * p.x + m[1] * p.y + m[2]) / d, (m[3] * p.x + m[4] * p.y + m[5]) / d}; }
Matrix inverse(const Matrix& a) {
    const auto& m = a.m; Matrix r;
    r.m = {m[4] * m[8] - m[5] * m[7], m[2] * m[7] - m[1] * m[8], m[1] * m[5] - m[2] * m[4], m[5] * m[6] - m[3] * m[8], m[0] * m[8] - m[2] * m[6], m[2] * m[3] - m[0] * m[5], m[3] * m[7] - m[4] * m[6], m[1] * m[6] - m[0] * m[7], m[0] * m[4] - m[1] * m[3]};
    const double d = m[0] * r.m[0] + m[1] * r.m[3] + m[2] * r.m[6]; if (!(std::fabs(d) > 1e-300)) throw Error("The corners are not a rectangle");
    for (double& k : r.m) k /= d;
    return r;
}
static bool convex(const std::array<P2, 4>& c) {
    double s = 0; for (size_t i = 0; i < 4; ++i) { const P2 a = c[(i + 1) % 4] - c[i], b = c[(i + 2) % 4] - c[(i + 1) % 4]; const double k = cross(a, b); if (std::fabs(k) < 1e-3 * length(a) * length(b) || k * s < 0) return false; s = k; }
    return true;
}
static double area(const std::array<P2, 4>& c) { return 0.5 * cross(c[2] - c[0], c[3] - c[1]); }
Matrix fromFour(const std::array<P2, 4>& from, const std::array<P2, 4>& to) {
    if (!convex(from) || !convex(to)) throw Error("The corners are not a rectangle");
    // From the unit square to four points (P. Heckbert, 1989)
    const auto square = [](const std::array<P2, 4>& q) {
        const P2 s = q[0] - q[1] + q[2] - q[3], a = q[1] - q[2], b = q[3] - q[2]; const double d = cross(a, b), g = cross(s, b) / d, h = cross(a, s) / d;
        Matrix r; r.m = {q[1].x - q[0].x + g * q[1].x, q[3].x - q[0].x + h * q[3].x, q[0].x, q[1].y - q[0].y + g * q[1].y, q[3].y - q[0].y + h * q[3].y, q[0].y, g, h, 1}; return r;
    };
    const Matrix a = square(to), b = inverse(square(from)); Matrix r;
    for (size_t i = 0; i < 3; ++i) for (size_t j = 0; j < 3; ++j) { r.m[i * 3 + j] = 0; for (size_t k = 0; k < 3; ++k) r.m[i * 3 + j] += a.m[i * 3 + k] * b.m[k * 3 + j]; }
    const double k = r.depth((from[0] + from[2]) * 0.5); for (double& q : r.m) q /= k;   // Positive in front of the camera
    return r;
}

std::vector<std::array<P2, 4>> sheets(const std::vector<Curve>& c, int w, int h) {
    // Parts of the same long line. An object on the sheet can hide some of its side.
    struct Side { P2 o, d; std::vector<std::array<double, 2>> parts; double sum = 0; };
    std::vector<Side> s; const double big = std::max(w, h);
    for (const Curve& k : c) {             // The longest one is first.
        if (k.type != Curve::Line || k.size() < big * 0.02) continue;
        const P2 d = unit(k.b - k.a); Side* to = nullptr;
        for (Side& q : s) if (dot(q.d, d) > 0.9994 && std::fabs(cross(q.d, k.a - q.o)) < 3 && std::fabs(cross(q.d, k.b - q.o)) < 3) { to = &q; break; }
        if (!to) { s.push_back({k.a, d, {}, 0}); to = &s.back(); }
        to->parts.push_back({dot(k.a - to->o, to->d), dot(k.b - to->o, to->d)}); to->sum += k.size();
    }
    std::sort(s.begin(), s.end(), [](auto& a, auto& b) { return a.sum > b.sum; }); if (s.size() > 28) s.resize(28);
    const auto meet = [&](const Side& a, const Side& b, P2& p) { const double k = cross(a.d, b.d); if (std::fabs(k) < 0.3) return false; p = a.o + a.d * (cross(b.o - a.o, b.d) / k); return p.x > -0.02 * w && p.y > -0.02 * h && p.x < 1.02 * w && p.y < 1.02 * h; };
    const auto covered = [](const Side& q, P2 a, P2 b) { const double x = dot(a - q.o, q.d), y = dot(b - q.o, q.d), lo = std::min(x, y), hi = std::max(x, y); double sum = 0; for (auto& p : q.parts) sum += std::max(0.0, std::min(hi, p[1]) - std::max(lo, p[0])); return std::min(1.0, sum / std::max(1.0, hi - lo)); };
    struct Found { double score; std::array<P2, 4> q; }; std::vector<Found> out;
    // The bright side of a line is always on its same side. Thus the four sides of a sheet go around in one direction.
    for (size_t i = 0; i < s.size(); ++i) for (size_t k = i + 1; k < s.size(); ++k) {
        if (dot(s[i].d, s[k].d) > -0.6) continue;
        for (size_t j = 0; j < s.size(); ++j) { if (std::fabs(cross(s[i].d, s[j].d)) < 0.3) continue; for (size_t l = 0; l < s.size(); ++l) {
            if (cross(s[i].d, s[l].d) * (cross(s[i].d, s[j].d) < 0 ? -1 : 1) > -0.3 || dot(s[j].d, s[l].d) > -0.6) continue;
            std::array<P2, 4> q; if (!meet(s[l], s[i], q[0]) || !meet(s[i], s[j], q[1]) || !meet(s[j], s[k], q[2]) || !meet(s[k], s[l], q[3]) || !convex(q)) continue;
            const double size = area(q); if (std::fabs(size) < 0.01 * w * h) continue;
            const double v[4] = {covered(s[i], q[0], q[1]), covered(s[j], q[1], q[2]), covered(s[k], q[2], q[3]), covered(s[l], q[3], q[0])}, least = std::min({v[0], v[1], v[2], v[3]}); if (least < 0.45) continue;
            // From side 0 to side 2 in the direction of the lines. The other direction shows that the lines do not go around.
            if (dot(q[1] - q[0], s[i].d) < 0 || dot(q[2] - q[1], s[j].d) < 0) continue;
            if (size < 0) std::reverse(q.begin(), q.end());
            out.push_back({(v[0] + v[1] + v[2] + v[3]) * least * std::sqrt(std::fabs(size)), q});
        } }
    }
    std::sort(out.begin(), out.end(), [](auto& a, auto& b) { return a.score > b.score; });
    std::vector<std::array<P2, 4>> r;
    for (Found& f : out) {
        size_t top = 0; for (size_t i = 1; i < 4; ++i) if (f.q[i].x + f.q[i].y < f.q[top].x + f.q[top].y) top = i;
        std::rotate(f.q.begin(), f.q.begin() + long(top), f.q.end());   // The corner at the top left is first.
        const bool old = std::any_of(r.begin(), r.end(), [&](auto& q) { for (size_t i = 0; i < 4; ++i) if (length(q[i] - f.q[i]) > 0.02 * big) return false; return true; });
        if (!old) r.push_back(f.q);
        if (r.size() == 5) break;
    }
    return r;
}
std::array<P2, 4> refine(const std::array<P2, 4>& q, const std::vector<Curve>& c, double radius) {
    std::array<P2, 2> line[4]; bool have[4] = {};
    for (size_t i = 0; i < 4; ++i) {       // The longest edge that is near to the full side
        const P2 a = q[i], d = unit(q[(i + 1) % 4] - a); const double l = length(q[(i + 1) % 4] - a); double most = l * 0.15;
        for (const Curve& k : c) { if (k.type != Curve::Line) continue; const double s = dot(k.a - a, d), t = dot(k.b - a, d), in = std::min(l, std::max(s, t)) - std::max(0.0, std::min(s, t));
            if (in > most && std::fabs(cross(d, k.a - a)) < radius && std::fabs(cross(d, k.b - a)) < radius) { most = in; line[i] = {k.a, k.b}; have[i] = true; } }
    }
    std::array<P2, 4> r = q;
    for (size_t i = 0; i < 4; ++i) { const size_t j = (i + 3) % 4; if (!have[i] || !have[j]) continue;
        const P2 d = line[i][1] - line[i][0], e = line[j][1] - line[j][0]; const double k = cross(d, e); if (std::fabs(k) < 0.2 * length(d) * length(e)) continue;
        const P2 p = line[i][0] + d * (cross(line[j][0] - line[i][0], e) / k); if (length(p - q[i]) < radius * 2) r[i] = p; }
    return r;
}

static std::array<double, 9> centered(const Matrix& a, int w, int h) { auto m = a.m; for (size_t i = 0; i < 3; ++i) { m[i] -= m[6 + i] * w * 0.5; m[3 + i] -= m[6 + i] * h * 0.5; } return m; }
Camera camera(const Matrix& plane, int w, int h, double focal) {
    const auto m = centered(plane, w, h); Camera c; double f = focal;
    if (!(f > 0)) {                        // The two axes of the plane are perpendicular, and they have the same scale.
        const double a = m[0] * m[1] + m[3] * m[4], b = m[6] * m[7], a2 = m[0] * m[0] + m[3] * m[3] - m[1] * m[1] - m[4] * m[4], b2 = m[6] * m[6] - m[7] * m[7];
        const double q = -(a * b + a2 * b2) / std::max(a * a + a2 * a2, 1e-300); const double d = std::hypot(w, h); if (!(q > 0)) return c;
        f = 1 / std::sqrt(q); if (f < 0.4 * d || f > 4 * d) return c;
    }
    std::array<double, 3> x{m[0] / f, m[3] / f, m[6]}, y{m[1] / f, m[4] / f, m[7]}, t{m[2] / f, m[5] / f, m[8]};
    const double k = 2 / (std::sqrt(x[0] * x[0] + x[1] * x[1] + x[2] * x[2]) + std::sqrt(y[0] * y[0] + y[1] * y[1] + y[2] * y[2])) * (t[2] < 0 ? -1 : 1);
    for (auto* v : {&x, &y, &t}) for (double& n : *v) n *= k;
    const std::array<double, 3> z{x[1] * y[2] - x[2] * y[1], x[2] * y[0] - x[0] * y[2], x[0] * y[1] - x[1] * y[0]};
    c.x = -(x[0] * t[0] + x[1] * t[1] + x[2] * t[2]); c.y = -(y[0] * t[0] + y[1] * t[1] + y[2] * t[2]); c.distance = std::fabs(z[0] * t[0] + z[1] * t[1] + z[2] * t[2]);
    c.focal = f; c.known = std::isfinite(c.x + c.y + c.distance) && c.distance > 0; return c;
}
static std::array<P2, 4> sheet(P2 s) { return {P2{0, 0}, P2{s.x, 0}, P2{s.x, s.y}, P2{0, s.y}}; }
bool lies(const std::array<P2, 4>& q, double ratio, int w, int h, double focal) {
    const double f = focal > 0 ? focal : focalPixels(27, w, h);   // 27 mm is usual for a telephone.
    const auto wrong = [&](P2 s) {         // How much the axes are not perpendicular, or have different scales
        const auto m = centered(fromFour(sheet(s), q), w, h); const double a = (m[0] * m[0] + m[3] * m[3]) / (f * f) + m[6] * m[6], b = (m[1] * m[1] + m[4] * m[4]) / (f * f) + m[7] * m[7], c = (m[0] * m[1] + m[3] * m[4]) / (f * f) + m[6] * m[7];
        return std::fabs(std::log(a / b)) + std::fabs(c) / std::sqrt(a * b);
    };
    ratio = std::max(ratio, 1 / ratio); return wrong({ratio, 1}) <= wrong({1, ratio});
}
// The perspective from many marks. The position of a mark along the ruler (the direction d) is exact. Its position across the ruler is less exact, because a shadow can hide the end of the mark.
// wrong: the middle error along the ruler in pixels, or -1
static Matrix fromMany(const std::vector<std::array<P2, 2>>& v, P2 d, double& wrong) {
    wrong = -1; P2 c[2]; double size[2] = {}; const double n = double(v.size()); Matrix r; if (v.size() < 8) return r;
    for (int k : {0, 1}) { for (auto& q : v) c[k] = c[k] + q[size_t(k)] * (1 / n); for (auto& q : v) size[k] += length(q[size_t(k)] - c[k]) / n; if (!(size[k] > 0)) return r; }
    double m[8][9] = {};
    for (auto& q : v) { const P2 a = (q[0] - c[0]) * (1 / size[0]), b = (q[1] - c[1]) * (1 / size[1]);
        double e[2][9] = {{a.x, a.y, 1, 0, 0, 0, -a.x * b.x, -a.y * b.x, b.x}, {0, 0, 0, a.x, a.y, 1, -a.x * b.y, -a.y * b.y, b.y}}; for (int i = 0; i < 9; ++i) { const double x = e[0][i], y = e[1][i]; e[0][i] = x * d.x + y * d.y; e[1][i] = 0.1 * (y * d.x - x * d.y); }
        for (auto& l : e) for (int i = 0; i < 8; ++i) for (int j = 0; j < 9; ++j) m[i][j] += l[i] * l[j]; }
    for (int i = 0; i < 8; ++i) { int k = i; for (int j = i + 1; j < 8; ++j) if (std::fabs(m[j][i]) > std::fabs(m[k][i])) k = j; if (std::fabs(m[k][i]) < 1e-12) return r; std::swap(m[i], m[k]); for (int j = 0; j < 8; ++j) if (j != i) { const double f = m[j][i] / m[i][i]; for (int l = i; l < 9; ++l) m[j][l] -= f * m[i][l]; } }
    double h[9]; for (int i = 0; i < 8; ++i) h[i] = m[i][8] / m[i][i]; h[8] = 1;
    for (int i = 0; i < 3; ++i) { h[i] = h[i] * size[1] + h[6 + i] * c[1].x; h[3 + i] = h[3 + i] * size[1] + h[6 + i] * c[1].y; }
    for (size_t i = 0; i < 3; ++i) { const double a = h[i * 3] / size[0], b = h[i * 3 + 1] / size[0]; r.m[i * 3] = a; r.m[i * 3 + 1] = b; r.m[i * 3 + 2] = h[i * 3 + 2] - a * c[0].x - b * c[0].y; }
    wrong = 0; for (auto& q : v) wrong += std::pow(dot(r(q[0]) - q[1], d), 2) / n; wrong = std::sqrt(wrong); return r;
}
Frame frameOf(const std::vector<Ruler>& all, int w, int h, double focal) {
    const double f = focal > 0 ? focal : focalPixels(27, w, h); Frame out;
    const auto turned = [](Ruler r) { std::swap(r.a, r.b); std::swap(r.ta, r.tb); for (auto& q : r.places) q.n = r.count - q.n; r.bend = 1 / (1 + r.bend) - 1; r.zero = ((r.count - r.zero) % r.period + r.period) % r.period; return r; };
    for (size_t i = 0; i < all.size(); ++i) for (size_t j = 0; j < all.size(); ++j) {
        const Ruler& r = all[i]; Ruler s = all[j]; if (i == j || r.step <= 0 || r.sure < 0.5 || s.step <= 0) continue;
        if (dot(r.b - r.a, s.b - s.a) < 0) s = turned(s);
        // Two rows of one ruler: almost parallel, the same scale, and the marks go in opposite directions
        if (dot(unit(r.b - r.a), unit(s.b - s.a)) < 0.98 || std::fabs(std::log(r.pixels / r.step * s.step / s.pixels)) > 0.25) continue;
        const P2 mid = r.at(r.count * 0.5), to = s.at(s.number(mid)) - mid; if (dot(to, r.ta) <= 0 || dot(to, s.ta) >= 0) continue;
        const double wide = length(to) / r.pixels * r.step; if (wide < 8 || wide > 80) continue;
        // The marks are perpendicular to the ruler. Thus their direction tells which place of the other row is opposite.
        std::vector<double> more; const auto across = [](const Ruler& a, const Ruler& b, double n) {
            const P2 p = a.at(n), d = b.b - b.a, t = a.ta + (a.tb - a.ta) * (n / a.count); return b.number(p + t * (cross(b.a - p, d) / cross(t, d))); };
        for (int k = 0; k <= 8; ++k) { const double n = r.count * k / 8.0, m = s.count * k / 8.0; more.push_back(across(r, s, n) * s.step - n * r.step); more.push_back(m * s.step - across(s, r, m) * r.step); }
        std::sort(more.begin(), more.end()); double off = (more[8] + more[9]) / 2;
        // The long marks of two rows with millimetres are opposite. This is more exact.
        const double ten = r.step * r.period, same = s.step * s.period;
        if (std::fabs(ten - same) < 1e-9) { const double base = s.zero * s.step - r.zero * r.step, near = base + ten * std::round((off - base) / ten); if (std::fabs(near - off) < 0.2 * ten) off = near; else continue; }
        const double x0 = std::max(0.0, -off), x1 = std::min(r.count * r.step, s.count * s.step - off); if (x1 - x0 < std::max(10.0, wide * 0.5)) continue;
        // All marks together give one plane. The perspective along the ruler comes from the better row, and the other row must agree with it.
        // A reflection or a shadow can move many marks there, for example to the gaps. So we look for the largest group that agrees.
        std::vector<std::array<P2, 2>> v; for (auto& k : r.places) v.push_back({P2{k.n * r.step, 0}, k.p});
        const P2 d = unit(s.b - s.a); const double length1 = r.count * r.step, bend = r.bend / length1 * s.pixels / s.step * r.step / r.pixels; std::vector<std::array<double, 2>> u;
        for (auto& k : s.places) { const double x = k.n * s.step - off; u.push_back({x / (1 + bend * x), dot(k.p - s.a, d)}); }
        size_t most = 0; double a0 = 0, b0 = 0; const double tol = 0.08 * s.pixels;
        for (size_t k = 0; k < u.size(); ++k) for (size_t l = k + u.size() / 4 + 1; l < u.size(); ++l) { const double e = (u[l][1] - u[k][1]) / (u[l][0] - u[k][0]), c = u[k][1] - e * u[k][0]; size_t n = 0; for (auto& t : u) n += std::fabs(c + e * t[0] - t[1]) < tol; if (n > most) { most = n; a0 = c; b0 = e; } }
        if (most < 8 || most * 5 < u.size() * 2) continue;
        for (size_t k = 0; k < u.size(); ++k) if (std::fabs(a0 + b0 * u[k][0] - u[k][1]) < tol) v.push_back({P2{s.places[k].n * s.step - off, wide}, s.places[k].p});
        double wrong; const Matrix plane = fromMany(v, d, wrong); if (wrong < 0 || wrong > std::max(1.0, 0.06 * r.pixels / r.step) || (out.found && wrong >= out.wrong)) continue;
        std::array<P2, 4> q{plane(P2{x0, 0}), plane(P2{x1, 0}), plane(P2{x1, wide}), plane(P2{x0, wide})}; if (!convex(q)) continue;
        // The distance between the rows is not known. The two directions of the plane must have the same scale.
        const auto m = centered(fromFour(sheet({x1 - x0, 1}), q), w, h); const double a = std::sqrt((m[0] * m[0] + m[3] * m[3]) / (f * f) + m[6] * m[6]), b = std::sqrt((m[1] * m[1] + m[4] * m[4]) / (f * f) + m[7] * m[7]);
        const double cosine = ((m[0] * m[1] + m[3] * m[4]) / (f * f) + m[6] * m[7]) / (a * b); if (std::fabs(cosine) > 0.05 || std::fabs(std::log(b / a / wide)) > 0.35) continue;
        const double c[3] = {(m[3] * m[7] - m[6] * m[4]) / f, (m[6] * m[1] - m[0] * m[7]) / f, (m[0] * m[4] - m[3] * m[1]) / (f * f)};
        out.found = true; out.wrong = wrong; P2 size{x1 - x0, b / a};
        if (area(q) < 0) std::reverse(q.begin(), q.end());   // Clockwise on the picture, or the view from above is a mirror image
        size_t top = 0; for (size_t k = 1; k < 4; ++k) if (unit(q[(k + 1) % 4] - q[k]).x > unit(q[(top + 1) % 4] - q[top]).x) top = k;   // The picture does not turn more than necessary.
        std::rotate(q.begin(), q.begin() + long(top), q.end()); if (top % 2) std::swap(size.x, size.y);
        out.corners = q; out.size = size; out.row = int(i); out.other = int(j); out.tilt = std::acos(std::min(1.0, std::fabs(c[2]) / std::sqrt(c[0] * c[0] + c[1] * c[1] + c[2] * c[2])));
    }
    return out;
}
Flat flatten(const Photo& p, const std::array<P2, 4>& q, P2 size, double focal, int most, const Stop* stop) {
    if (p.w < 16 || p.h < 16 || p.rgba.size() != size_t(p.w) * size_t(p.h) * 4) throw Error("The picture is too small");
    if (!(size.x > 0) || !(size.y > 0) || !(size.x < 1e6) || !(size.y < 1e6)) throw Error("The size of the sheet is not correct");
    const Matrix to = fromFour(sheet(size), q), from = inverse(to); Flat r; r.camera = camera(to, p.w, p.h, focal);
    // The size of one pixel on the plane. Far from the camera it is large, and the picture is not useful there.
    const auto pixel = [&](P2 a) { return std::max(length(from({a.x + 1, a.y}) - from(a)), length(from({a.x, a.y + 1}) - from(a))); };
    const P2 mid = to(size * 0.5); const double sign = from.depth(mid), mm = pixel(mid); double x0 = 0, y0 = 0, x1 = size.x, y1 = size.y;
    const double far = 3 * std::max(size.x, size.y);   // From the sheet
    for (int i = 0; i <= 48; ++i) for (int j = 0; j <= 48; ++j) {
        const P2 a{p.w * i / 48.0, p.h * j / 48.0}; if (from.depth(a) * sign <= 0 || pixel(a) > 4 * mm) continue;
        const P2 b = from(a); if (b.x < -far || b.y < -far || b.x > size.x + far || b.y > size.y + far) continue;
        x0 = std::min(x0, b.x); y0 = std::min(y0, b.y); x1 = std::max(x1, b.x); y1 = std::max(y1, b.y);
    }
    const double least = std::min(length(q[1] - q[0]) / size.x, length(q[2] - q[1]) / size.y), one = std::max(1 / std::max(least, pixel(mid) > 0 ? 1 / pixel(mid) : 0), std::max(x1 - x0, y1 - y0) / most);
    r.photo.w = std::clamp(int(std::ceil((x1 - x0) / one - 1e-9)), 16, most); r.photo.h = std::clamp(int(std::ceil((y1 - y0) / one - 1e-9)), 16, most); r.left = x0; r.top = y0; r.width = r.photo.w * one; r.height = r.photo.h * one;
    r.photo.rgba.assign(size_t(r.photo.w) * size_t(r.photo.h) * 4, 0);
    const auto& m = to.m;
    for (int j = 0; j < r.photo.h; ++j) {
        if (stop && *stop) throw Stopped();
        const double y = y0 + (j + 0.5) * one; uint8_t* out = &r.photo.rgba[size_t(j) * size_t(r.photo.w) * 4];
        for (int i = 0; i < r.photo.w; ++i, out += 4) {
            const double x = x0 + (i + 0.5) * one, d = m[6] * x + m[7] * y + m[8]; if (d <= 0) continue;
            const double u = (m[0] * x + m[1] * y + m[2]) / d - 0.5, v = (m[3] * x + m[4] * y + m[5]) / d - 0.5;
            if (!(u >= 0 && v >= 0 && u < p.w - 1 && v < p.h - 1)) continue;   // Transparent
            const int a = int(u), b = int(v), s = int((u - a) * 256), t = int((v - b) * 256); const uint8_t* c = &p.rgba[(size_t(b) * size_t(p.w) + size_t(a)) * 4]; const uint8_t* e = c + size_t(p.w) * 4;
            for (int k = 0; k < 4; ++k) out[k] = uint8_t(((c[k] * (256 - s) + c[k + 4] * s) * (256 - t) + (e[k] * (256 - s) + e[k + 4] * s) * t + 32768) >> 16);
        }
    }
    return r;
}
}
