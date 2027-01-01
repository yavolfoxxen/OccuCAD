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
