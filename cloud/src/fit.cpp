// SPDX-License-Identifier: LGPL-2.1-or-later
// Finds planes, cylinders and spheres in points, and cuts sections.
// Method: try many shapes through random points and keep the one with the most points near it. Then make it exact.
#include "cloud.h"
#include "tree.h"
#include <random>
namespace occucloud {
// Eigenvectors of a symmetric 3 x 3 matrix with Jacobi rotations.
void Moments::axes(D3 axis[3], double value[3], bool central) const {
    const D3 c = central ? mean() : D3();
    double a[3][3] = {{xx / n - c.x * c.x, xy / n - c.x * c.y, xz / n - c.x * c.z}, {0, yy / n - c.y * c.y, yz / n - c.y * c.z}, {0, 0, zz / n - c.z * c.z}};
    a[1][0] = a[0][1]; a[2][0] = a[0][2]; a[2][1] = a[1][2];
    double v[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    for (int round = 0; round < 12; ++round) {
        const double off = a[0][1] * a[0][1] + a[0][2] * a[0][2] + a[1][2] * a[1][2];
        if (off <= 1e-24 * (a[0][0] * a[0][0] + a[1][1] * a[1][1] + a[2][2] * a[2][2])) break;
        for (int p = 0; p < 2; ++p) for (int q = p + 1; q < 3; ++q) {
            if (a[p][q] == 0) continue;
            const double th = (a[q][q] - a[p][p]) / (2 * a[p][q]), t = (th >= 0 ? 1 : -1) / (std::fabs(th) + std::sqrt(th * th + 1));
            const double co = 1 / std::sqrt(t * t + 1), s = t * co;
            for (int k = 0; k < 3; ++k) { const double x = a[k][p], y = a[k][q]; a[k][p] = co * x - s * y; a[k][q] = s * x + co * y; }
            for (int k = 0; k < 3; ++k) { const double x = a[p][k], y = a[q][k]; a[p][k] = co * x - s * y; a[q][k] = s * x + co * y; }
            for (int k = 0; k < 3; ++k) { const double x = v[k][p], y = v[k][q]; v[k][p] = co * x - s * y; v[k][q] = s * x + co * y; }
        }
    }
    int o[3] = {0, 1, 2};
    std::sort(o, o + 3, [&](int i, int j) { return a[i][i] < a[j][j]; });
    for (int i = 0; i < 3; ++i) { value[i] = a[o[i]][o[i]]; axis[i] = unit(D3(v[0][o[i]], v[1][o[i]], v[2][o[i]])); }
}

namespace {
using Rand = std::mt19937;
size_t pickOne(Rand& r, size_t n) { return size_t(r() % n); }

// Solves a * x = b. The matrix is small and symmetric. Gives false if there is no one solution.
bool solve(double* a, double* b, int n) {
    for (int c = 0; c < n; ++c) {
        int p = c;
        for (int r = c + 1; r < n; ++r) if (std::fabs(a[r * n + c]) > std::fabs(a[p * n + c])) p = r;
        if (std::fabs(a[p * n + c]) < 1e-14) return false;
        for (int k = 0; k < n; ++k) std::swap(a[c * n + k], a[p * n + k]);
        std::swap(b[c], b[p]);
        for (int r = c + 1; r < n; ++r) {
            const double f = a[r * n + c] / a[c * n + c];
            for (int k = c; k < n; ++k) a[r * n + k] -= f * a[c * n + k];
            b[r] -= f * b[c];
        }
    }
    for (int r = n - 1; r >= 0; --r) {
        for (int k = r + 1; k < n; ++k) b[r] -= a[r * n + k] * b[k];
        b[r] /= a[r * n + r];
    }
    return true;
}

double away(const FitResult& f, D3 p) {   // Distance from the surface, with a sign
    const D3 q = p - f.point;
    if (f.shape == "plane") return dot(q, f.dir);
    if (f.shape == "sphere") return length(q) - f.radius;
    return length(q - f.dir * dot(q, f.dir)) - f.radius;
}

// Circle through three points on a plane
bool circle(double ax, double ay, double bx, double by, double cx, double cy, double& x, double& y, double& r) {
    const double ux = bx - ax, uy = by - ay, vx = cx - ax, vy = cy - ay, d = 2 * (ux * vy - uy * vx);
    const double uu = ux * ux + uy * uy, vv = vx * vx + vy * vy;
    if (std::fabs(d) < 1e-9 * (uu + vv)) return false;
    const double px = (vy * uu - uy * vv) / d, py = (ux * vv - vx * uu) / d;
    x = ax + px; y = ay + py; r = std::sqrt(px * px + py * py);
    return true;
}

// Least squares for a cylinder or a sphere (Gauss-Newton).
void refine(FitResult& f, const std::vector<D3>& pts, const std::vector<uint32_t>& use) {
    const bool cyl = f.shape == "cylinder";
    const int n = cyl ? 5 : 4;
    for (int round = 0; round < 15; ++round) {
        double a[25] = {}, b[5] = {};
        D3 u, v;
        if (cyl) frame(f.dir, u, v);
        for (uint32_t i : use) {
            const D3 q = pts[i] - f.point;
            const double h = cyl ? dot(q, f.dir) : 0;
            const D3 s = cyl ? q - f.dir * h : q;
            const double l = length(s);
            if (l < 1e-9) continue;
            const D3 w = s * (1 / l);
            double j[5];
            if (cyl) { j[0] = -dot(w, u); j[1] = -dot(w, v); j[2] = h * j[0]; j[3] = h * j[1]; j[4] = -1; }
            else { j[0] = -w.x; j[1] = -w.y; j[2] = -w.z; j[3] = -1; }
            const double e = l - f.radius;
            for (int r = 0; r < n; ++r) { b[r] -= j[r] * e; for (int c = 0; c < n; ++c) a[r * n + c] += j[r] * j[c]; }
        }
        for (int r = 0; r < n; ++r) a[r * n + r] *= 1 + 1e-9;
        if (!solve(a, b, n)) return;
        const double last = f.radius;
        if (cyl) { f.point = f.point + u * b[0] + v * b[1]; f.dir = unit(f.dir + u * b[2] + v * b[3]); f.radius += b[4]; }
        else { f.point = f.point + D3(b[0], b[1], b[2]); f.radius += b[3]; }
        if (std::fabs(f.radius - last) < 1e-9 * std::fabs(last) && round > 2) return;
    }
}
}

FitResult Cloud::fit(const std::string& shape, double tol, Task& t) const {
    std::vector<uint32_t> ids;
    for (uint32_t i : chosen()) if (!hidden(pos[i])) ids.push_back(i);
    return fitList(ids, shape, tol, t, nullptr, nullptr);
}

FitResult Cloud::fitAt(const std::string& shape, D3 seed, double tol, Task& t) const {
    if (tol <= 0) tol = spacing_ * 0.5;
    const Tree& all = tree(t);
    std::vector<uint32_t> near(std::min<size_t>(all.data.ids.size(), 20000));
    std::vector<float> d(near.size());
    near.resize(all.nearest(seed.f(), near.size(), near.data(), d.data()));
    size_t n = 0;
    for (uint32_t k : near) if (const uint32_t i = all.data.ids[k]; !hidden(pos[i])) near[n++] = i;
    near.resize(n);
    if (n < 10) throw Error("There are not sufficient points here.");
    seed = pos[near[0]];
    // The direction of the surface at the seed. At a corner, there is no such direction.
    Moments m;
    for (size_t i = 0; i < std::min<size_t>(n, 16); ++i) m.add(D3(pos[near[i]]) - seed);
    D3 a[3];
    double v[3];
    m.axes(a, v);
    const bool smooth = v[0] < 0.1 * v[1];
    std::vector<uint32_t> open;
    for (uint32_t i : all.data.ids) if (!hidden(pos[i])) open.push_back(i);
    FitResult best;
    double score = 0;
    // The size of the surface is not known: start with a small area, then use larger areas.
    for (size_t k : {120, 400, 1500, 5000, 20000}) {
        if (best.used && k / 4 > n) break;
        FitResult f;
        try {
            f = fitList({near.begin(), near.begin() + ptrdiff_t(std::min(k, n))}, shape, tol, t, &seed, nullptr);
            for (int round = 0; round < 3; ++round) {   // Add the points that agree and touch.
                std::vector<uint32_t> on;
                for (uint32_t i : open) if (std::fabs(away(f, pos[i])) <= tol * 1.5) on.push_back(i);
                size_t first = 0;
                double least = 1e300;
                for (size_t i = 0; i < on.size(); ++i) if (const double q = length(D3(pos[on[i]]) - seed); q < least) { least = q; first = i; }
                if (least > spacing_ * 4) throw Error("");
                const Grid g(pos, on, spacing_ * 2, t);
                std::vector<uint8_t> in(g.keys.size());
                std::vector<uint32_t> todo = {g.cell[first]}, list;
                in[g.cell[first]] = 1;
                while (!todo.empty()) { const uint32_t c = todo.back(); todo.pop_back(); g.around(c, [&](uint32_t o) { if (!in[o]) { in[o] = 1; todo.push_back(o); } }); }
                for (size_t i = 0; i < on.size(); ++i) if (in[g.cell[i]]) list.push_back(on[i]);
                f = fitList(list, shape, tol, t, &seed, &f);
            }
        } catch (const Stopped&) { throw; } catch (const Error&) { continue; }
        D3 side = f.dir;
        if (shape != "plane") { const D3 q = seed - f.point; side = shape == "sphere" ? q : q - f.dir * dot(q, f.dir); }
        if (std::fabs(away(f, seed)) > tol * 2 || (smooth && std::fabs(dot(unit(side), a[0])) < 0.8)) continue;
        // Many points and a small error. For example, a cylinder between the two sides of a plate also touches many points, but its error is large.
        const double q = double(f.used) / (f.rms * f.rms + tol * tol * 0.04);
        if (q > score) { score = q; best = f; }
    }
    if (!best.used) throw Error(shape == "plane" ? "There is no flat surface here." : "There is no " + shape + " here. Point to a different place.");
    return best;
}

// seed: the surface must contain this point. start: the shape is known, and only its size and position change.
FitResult Cloud::fitList(const std::vector<uint32_t>& ids, const std::string& shape, double tol, Task& t, const D3* seed, const FitResult* start) const {
    if (shape != "plane" && shape != "cylinder" && shape != "sphere") throw Error("Use plane, cylinder or sphere.");
    FitResult best;
    best.shape = shape;
    best.given = ids.size();
    if (ids.size() < 10) throw Error("Select more points on the surface.");
    if (tol <= 0) tol = spacing_ * 0.5;
    Rand rnd(11);
    // A part of the points is sufficient for the search.
    std::vector<uint32_t> part = ids;
    constexpr size_t kPart = 60000;
    if (part.size() > kPart) {
        for (size_t i = 0; i < kPart; ++i) std::swap(part[i], part[i + pickOne(rnd, part.size() - i)]);
        part.resize(kPart);
    }
    constexpr size_t kNear = 12;   // The first points of the list are near the seed. Each try uses one of them.
    if (seed && !start) for (size_t i = kNear; i < part.size(); ++i) std::swap(part[i], part[i + pickOne(rnd, part.size() - i)]);
    D3 mid;
    for (uint32_t i : part) mid = mid + D3(pos[i]) * (1.0 / double(part.size()));
    std::vector<D3> pts;
    for (uint32_t i : part) pts.push_back(D3(pos[i]) - mid);   // Numbers near zero are more accurate.
    // A cylinder needs the direction of the surface. With it, two points are sufficient.
    std::vector<D3> dir;
    const size_t test = std::min<size_t>(pts.size(), 4000);
    if (shape == "cylinder" && !start) {
        const Tree s(pos, part, 1);
        dir.resize(test);
        for (size_t i = 0; i < test; ++i) {
            uint32_t near[16];
            float d[16];
            const size_t got = s.nearest(pos[part[i]], 16, near, d);
            Moments m;
            for (size_t j = 0; j < got; ++j) m.add(pts[near[j]] - pts[i]);
            double v[3];
            D3 a[3];
            m.axes(a, v);
            dir[i] = a[0];
        }
    }
    size_t most = 0;
    double size2 = 0;
    for (const D3& p : pts) size2 = std::max(size2, dot(p, p));
    const int tries = shape == "sphere" ? 1500 : 800;
    if (start) { best.point = start->point - mid; best.dir = start->dir; best.radius = start->radius; }
    else for (int k = 0; k < tries; ++k) {
        if (k % 32 == 0) t.at(0.9f * float(k) / float(tries));
        FitResult f;
        f.shape = shape;
        const size_t i0 = pickOne(rnd, seed ? std::min(test, kNear) : test), i1 = pickOne(rnd, test), i2 = pickOne(rnd, test), i3 = pickOne(rnd, test);
        const D3 a = pts[i0], b = pts[i1], c = pts[i2];
        if (shape == "plane") {
            const D3 n = cross(b - a, c - a);
            if (length(n) < 1e-9 * size2) continue;
            f.point = a;
            f.dir = unit(n);
        } else if (shape == "cylinder") {
            const D3 n = cross(dir[i0], dir[i1]);
            if (length(n) < 0.15) continue;
            f.dir = unit(n);
            D3 u, v;
            frame(f.dir, u, v);
            double x, y;
            if (!circle(dot(a, u), dot(a, v), dot(b, u), dot(b, v), dot(c, u), dot(c, v), x, y, f.radius)) continue;
            f.point = u * x + v * y;
        } else {
            const D3 p[3] = {b - a, c - a, pts[i3] - a};
            double m[9], r[3];
            for (int i = 0; i < 3; ++i) { m[i * 3] = 2 * p[i].x; m[i * 3 + 1] = 2 * p[i].y; m[i * 3 + 2] = 2 * p[i].z; r[i] = dot(p[i], p[i]); }
            if (!solve(m, r, 3)) continue;
            f.point = a + D3(r[0], r[1], r[2]);
            f.radius = length(D3(r[0], r[1], r[2]));
        }
        if (f.radius * f.radius > 400 * size2) continue;   // This is almost a plane.
        if (seed && std::fabs(away(f, *seed - mid)) > tol * 2) continue;
        size_t n = 0;
        for (size_t i = 0; i < test; ++i) {
            if (std::fabs(away(f, pts[i])) > tol) continue;
            if (shape == "cylinder") {     // The direction of the surface must agree also.
                const D3 q = pts[i] - f.point, w = q - f.dir * dot(q, f.dir);
                if (std::fabs(dot(unit(w), dir[i])) < 0.8) continue;
            }
            ++n;
        }
        if (n > most) { most = n; f.given = best.given; best = f; }
    }
    if (!start && (most < 10 || most * 20 < test)) throw Error("No " + shape + " agrees with these points.");
    std::vector<uint32_t> use;
    double limit = tol * 1.5;
    for (int round = 0; round < 6; ++round) {
        use.clear();
        for (uint32_t i = 0; i < pts.size(); ++i) if (std::fabs(away(best, pts[i])) <= limit) use.push_back(i);
        if (use.size() < 6) break;
        if (shape == "plane") {
            Moments m;
            for (uint32_t i : use) m.add(pts[i]);
            D3 a[3];
            double v[3];
            m.axes(a, v);
            best.point = m.mean();
            best.dir = a[0];
        } else refine(best, pts, use);
        std::vector<double> e;
        for (uint32_t i : use) e.push_back(std::fabs(away(best, pts[i])));
        std::nth_element(e.begin(), e.begin() + e.size() / 2, e.end());
        limit = std::min(tol * 1.5, std::max(3 * 1.4826 * e[e.size() / 2], tol * 0.02));   // Do not use the tail.
    }
    if (shape != "plane" && best.radius * best.radius > 400 * size2) throw Error("These points are almost flat. Use a plane.");
    if (use.size() < 6 || !(best.radius >= 0) || !std::isfinite(best.point.x + best.dir.x + best.radius)) throw Error("No " + shape + " agrees with these points.");
    if (seed && start && shape != "plane") {   // The user points to a flat surface: a very large cylinder or sphere also agrees with it.
        Moments m;
        for (uint32_t i : use) m.add(pts[i]);
        D3 a[3];
        double v[3];
        m.axes(a, v);
        if (std::sqrt(std::max(0.0, v[0])) < tol * 1.2) throw Error("These points are almost flat. Use a plane.");
    }
    double sum = 0, lo = 1e300, hi = -1e300;
    for (uint32_t i : use) {
        const double e = away(best, pts[i]), h = dot(pts[i] - best.point, best.dir);
        sum += e * e; lo = std::min(lo, h); hi = std::max(hi, h);
    }
    best.rms = std::sqrt(sum / double(use.size()));
    best.point = best.point + mid;
    if (shape == "cylinder") { best.point = best.point + best.dir * ((lo + hi) / 2); best.length = hi - lo; }
    for (uint32_t i : ids) if (std::fabs(away(best, pos[i])) <= tol) ++best.used;
    t.at(1.f);
    return best;
}

double Cloud::sideOf(const FitResult& f) const {
    double side = 0;
    for (size_t i = 0; i < size(); ++i) if (!(state[i] & kDeleted)) {
        const double d = dot(D3(pos[i]) - f.point, f.dir);
        if (std::fabs(d) > 2 * spacing_) side += d > 0 ? 1 : -1;
    }
    return side;
}

FitResult Cloud::level(Task& t, const D3* at) {
    FitResult f = at ? fitAt("plane", *at, 0, t) : fit("plane", spacing_, t);
    if (sideOf(f) < 0) f.dir = f.dir * -1;    // The part is on the side with more points. This side goes up.
    // The X axis of the scan keeps its direction, if this is possible.
    const D3 n = f.dir;
    D3 x = D3(1, 0, 0) - n * n.x;
    if (length(x) < 0.2) x = D3(0, 1, 0) - n * n.y;
    x = unit(x);
    Affine a;
    a.m[0] = x; a.m[1] = cross(n, x); a.m[2] = n;
    a.t = D3(dot(a.m[0], f.point), dot(a.m[1], f.point), dot(a.m[2], f.point)) * -1;
    transform(a);
    return f;
}

FitResult Cloud::front(Task& t, const D3* at) {
    FitResult f = at ? fitAt("plane", *at, 0, t) : fit("plane", spacing_, t);
    if (sideOf(f) > 0) f.dir = f.dir * -1;    // The direction points away from the part.
    const double k = std::hypot(f.dir.x, f.dir.y);
    if (k < 0.5) throw Error("This surface is horizontal. Select points on a vertical surface.");
    const double c = -f.dir.y / k, s = -f.dir.x / k;       // This turn moves the direction to (0, -1).
    Affine a;
    a.m[0] = {c, -s, 0}; a.m[1] = {s, c, 0}; a.m[2] = {0, 0, 1};
    transform(a);
    return f;
}

std::vector<V3> Cloud::slice(D3 p, D3 n, double thick, size_t most) const {
    n = unit(n);
    std::vector<V3> out;
    size_t step = 1, seen = 0;
    for (const Block& b : blocks) {
        const D3 c = (D3(b.lo) + D3(b.hi)) * 0.5, e = (D3(b.hi) - D3(b.lo)) * 0.5;
        if (std::fabs(dot(c - p, n)) > thick / 2 + std::fabs(n.x) * e.x + std::fabs(n.y) * e.y + std::fabs(n.z) * e.z) continue;
        for (uint32_t i = b.first; i < b.first + b.count; ++i) {
            if (state[i] & kDeleted) continue;
            const double d = dot(D3(pos[i]) - p, n);
            if (std::fabs(d) > thick / 2 || seen++ % step) continue;
            if (out.size() >= most) {   // Keep each second point.
                for (size_t k = 0; k * 2 < out.size(); ++k) out[k] = out[k * 2];
                out.resize((out.size() + 1) / 2);
                step *= 2;
            }
            out.push_back((D3(pos[i]) - n * d).f());
        }
    }
    return out;
}

bool Cloud::pick(D3 from, D3 dir, double angle, D3& hit) const {
    dir = unit(dir);
    const double k = std::tan(angle);
    double best = 1e300;
    for (const Block& b : blocks) {
        const D3 c = (D3(b.lo) + D3(b.hi)) * 0.5 - from;
        const double r = length(D3(b.hi) - D3(b.lo)) * 0.5, h = dot(c, dir), off = length(c - dir * h);
        if (h + r < 0 || off > r + (h + r) * k) continue;
        for (uint32_t i = b.first; i < b.first + b.count; ++i) {
            if (state[i] & kDeleted || hidden(pos[i])) continue;
            const D3 q = D3(pos[i]) - from;
            const double z = dot(q, dir), o = length(q - dir * z);
            if (z <= 0 || o > z * k) continue;
            const double score = z + o * 2 / std::max(k, 1e-6) * 0.05;   // The nearest point, and near the ray
            if (score < best) { best = score; hit = pos[i]; }
        }
    }
    return best < 1e300;
}
}
