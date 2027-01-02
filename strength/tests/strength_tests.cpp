// SPDX-License-Identifier: LGPL-2.1-or-later
// Compares the calculation with formulas. Use: strength_tests | strength_tests bench
#include "strength.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <numbers>
using namespace occustrength;
static int faults = 0;
static void check(bool ok, const char* what, double a, double b) { if (!ok) ++faults; printf("%s  %s: %.5g (formula %.5g, %+.1f %%)\n", ok ? "ok   " : "FAULT", what, a, b, (a / b - 1) * 100); }
static void near(const char* what, double a, double b, double part) { check(std::abs(a - b) <= part * std::abs(b), what, a, b); }
struct Shape {   // The faces have numbers.
    Triangles triangles; std::vector<int> face, fixed; std::vector<std::pair<int, V3>> loads; double stiffness = 2000, poisson = 0.35;
    Triangles of(int f) const { Triangles l; for (size_t i = 0; i < face.size(); ++i) if (face[i] == f) l.push_back(triangles[i]); return l; }
    operator Input() const { Input q; q.triangles = triangles; q.stiffness = stiffness; q.poisson = poisson; for (int f : fixed) for (auto& t : of(f)) q.fixed.push_back(t); for (auto& [f, n] : loads) q.loads.push_back({of(f), n}); return q; }
    void tri(V3 a, V3 b, V3 c, int f) { triangles.push_back({a, b, c}); face.push_back(f); }
    void quad(V3 a, V3 b, V3 c, V3 d, int f) { tri(a, b, c, f); tri(a, c, d, f); }
    // Faces 1 to 6: -X, +X, -Y, +Y, -Z, +Z
    void box(V3 a, V3 b) {
        auto p = [&](int i) { return V3{i & 1 ? b[0] : a[0], i & 2 ? b[1] : a[1], i & 4 ? b[2] : a[2]}; };
        quad(p(0), p(4), p(6), p(2), 1); quad(p(1), p(3), p(7), p(5), 2); quad(p(0), p(1), p(5), p(4), 3); quad(p(2), p(6), p(7), p(3), 4); quad(p(0), p(2), p(3), p(1), 5); quad(p(4), p(5), p(7), p(6), 6);
    }
    template <class F> void change(F f) { for (auto& t : triangles) for (auto& p : t) p = f(p); }
};
// An extrusion between an outer and an inner closed line with the same number of points. Ends: 1 (bottom) and 2 (top), sides: from 10 (outer) and 9 (inner)
template <class A, class B> static void ring(Shape& s, int n, double z0, double z1, A outer, B inner, bool open = true) {
    auto at = [](V3 p, double z) { p[2] = z; return p; };
    for (int i = 0; i < n; ++i) {
        const V3 a = outer(i), b = outer(i + 1), c = inner(i), d = inner(i + 1);
        s.quad(at(a, z0), at(b, z0), at(b, z1), at(a, z1), 10 + i * 8 / n);
        if (open) { s.quad(at(c, z0), at(c, z1), at(d, z1), at(d, z0), 9); s.quad(at(c, z0), at(d, z0), at(b, z0), at(a, z0), 1); s.quad(at(c, z1), at(a, z1), at(b, z1), at(d, z1), 2); }
        else { s.tri(at(c, z0), at(b, z0), at(a, z0), 1); s.tri(at(c, z1), at(a, z1), at(b, z1), 2); }
    }
}
static Options use(int cells, int threads = 4) { Options o; o.cells = cells; o.threads = threads; return o; }
static void line(const Result& r) { printf("       %d cells of %.3g mm, %d steps, %.2f s, %.0f MB, walls of %.1f cells\n", r.cells, r.size, r.steps, r.seconds, r.bytes / 1e6, r.wall); }
static constexpr double pi = std::numbers::pi;

static void beam(const char* name, double turn, double l, double w, double t, int cells, double part, double partStress) {
    Shape s; s.box({0, -w / 2, -t / 2}, {l, w / 2, t / 2}); const double c = std::cos(turn), k = std::sin(turn); auto f = [&](V3 p) { return V3{p[0] * c - p[2] * k, p[1], p[0] * k + p[2] * c}; }; s.change(f);
    s.fixed = {1}; const double F = 10; s.loads = {{2, f({0, 0, -F})}}; s.poisson = 0.3; const double I = w * t * t * t / 12, G = s.stiffness / 2.6;
    Calculation q(s); const Result r = q.run(use(cells)); printf("%s\n", name); line(r);
    near("movement of the end", r.move, F * l * l * l / (3 * s.stiffness * I) + F * l / (G * w * t * 5 / 6), part);
    double top = 0; for (auto& x : r.surface) for (auto& p : x) { const double along = p.at[0] * c + p.at[2] * k; if (std::abs(along - l / 2) < l * 0.03) top = std::max(top, mises(p.stress) * l / 2 / (l - along)); }
    near("stress at the middle", top, F * l / 2 * t / 2 / I, partStress);
}
static Shape plateWithHole(double a, double R, double t) {   // A square plate with a hole. Sides 10 to 17, two for each side, from the corner at -45 degrees
    Shape s; const int n = 96; ring(s, n, 0, t, [&](int i) { const double f = 2 * pi * (i % n) / n - pi / 4, x = std::cos(f), y = std::sin(f), k = a / std::max(std::abs(x), std::abs(y)); return V3{x * k, y * k, 0}; }, [&](int i) { const double f = 2 * pi * (i % n) / n - pi / 4; return V3{std::cos(f) * R, std::sin(f) * R, 0}; }); return s;
}
int main(int argc, char** argv) {
    if (argc > 1 && !strcmp(argv[1], "bench")) {
        const int th = argc > 2 ? atoi(argv[2]) : 2;
        auto go = [&](const char* name, Shape s) { printf("%s\n", name); Calculation q(s); for (int c : {4000, 32000, 250000}) { Options o = use(c, th); const Result r = q.run(o); line(r); printf("       movement %.5g mm, stress %.4g MPa\n", r.move, r.stress); } };
        { Shape s; s.box({0, 0, 0}, {60, 40, 20}); s.fixed = {1}; s.loads = {{2, {0, 0, -100}}}; go("Block", s); }
        { Shape s; s.box({0, 0, 0}, {100, 80, 3}); s.change([](V3 p) { const double c = std::cos(0.4), k = std::sin(0.4); return V3{p[0] * c - p[2] * k, p[1], p[0] * k + p[2] * c}; }); s.fixed = {1}; s.loads = {{2, {0, 0, -10}}}; go("Inclined plate", s); }
        { Shape s = plateWithHole(40, 10, 5); s.fixed = {14, 15}; s.loads = {{10, {50, 0, 0}}, {11, {50, 0, 0}}}; go("Plate with a hole", s); }
        { Shape s; ring(s, 96, 0, 80, [](int i) { const double f = 2 * pi * (i % 96) / 96; return V3{std::cos(f) * 20, std::sin(f) * 20, 0}; }, [](int i) { const double f = 2 * pi * (i % 96) / 96; return V3{std::cos(f) * 18, std::sin(f) * 18, 0}; }); s.fixed = {1}; s.loads = {{2, {50, 0, 0}}}; go("Tube", s); }
        return 0;
    }
    { Shape s; s.box({0, 0, 0}, {10, 20, 50}); s.poisson = 0; s.fixed = {5}; s.loads = {{6, {0, 0, 400}}}; Calculation q(s); const Result r = q.run(use(1000)); printf("Bar that is pulled\n"); line(r); near("movement", r.move, 400.0 * 50 / (200 * 2000), 0.005); near("stress", r.stress, 2, 0.005); }
    beam("Beam", 0, 100, 10, 10, 4000, 0.02, 0.03);
    beam("Thin beam, 2 cells thick", 0, 100, 10, 2, 2000, 0.03, 0.05);
    beam("Inclined beam", 0.5, 100, 10, 10, 8000, 0.04, 0.06);
    beam("Inclined thin beam", 0.35, 100, 20, 3, 30000, 0.05, 0.08);
    beam("Very long beam", 0.1, 400, 4, 4, 30000, 0.06, 0.1);
    { Shape s; const int n = 96; ring(s, n, 0, 80, [&](int i) { const double f = 2 * pi * (i % n) / n; return V3{std::cos(f) * 20, std::sin(f) * 20, 0}; }, [&](int i) { const double f = 2 * pi * (i % n) / n; return V3{std::cos(f) * 17, std::sin(f) * 17, 0}; });
      s.poisson = 0.3; s.fixed = {1}; s.loads = {{2, {50, 0, 0}}}; Calculation q(s); const Result r = q.run(use(40000)); printf("Tube that bends\n"); line(r); const double I = pi / 4 * (std::pow(20, 4) - std::pow(17, 4)), A = pi * (400 - 289), G = 2000 / 2.6; double sum = 0; int m = 0; for (auto& t : r.surface) for (auto& p : t) if (p.at[2] > 79.99) { sum += p.move[0]; ++m; } near("movement of the end", sum / m, 50 * std::pow(80, 3) / (3 * 2000 * I) + 50 * 80 / (G * A * 0.53), 0.04); }
    { Shape s = plateWithHole(50, 5, 4); s.fixed = {14, 15}; s.loads = {{10, {200, 0, 0}}, {11, {200, 0, 0}}}; s.poisson = 0.3; Calculation q(s); Result r;
      // Infinite plate: factor 3. This plate has d / W = 0.1: 3 - 3.14 x 0.1 + 3.667 x 0.01 - 1.527 x 0.001 = 2.72 of the stress in the smaller section.
      for (int c : {30000, 250000}) { r = q.run(use(c)); double top = 0; for (auto& t : r.surface) for (auto& p : t) if (std::hypot(p.at[0], p.at[1]) < 8) top = std::max(top, mises(p.stress)); printf("Plate with a hole\n"); line(r); near("stress at the hole", top, 2.72 * 400 / (90 * 4), c < 100000 ? 0.2 : 0.1); } }
    { Shape s; s.box({0, 0, 0}, {10, 20, 30}); s.fixed = {5}; s.loads = {{6, {30, 20, -50}}}; Calculation a(s); const Result r = a.run(use(4000)); Shape t = s; auto turn = [](V3 p) { return V3{p[1], p[2], p[0]}; }; t.change(turn); t.loads = {{6, turn({30, 20, -50})}}; Calculation b(t); const Result q = b.run(use(4000)); printf("The same part with other axes\n"); near("movement", r.move, q.move, 1e-3); near("stress", r.stress, q.stress, 1e-3); }
    for (int k = 0; k < 4; ++k) { Shape s; s.box({0, 0, 0}, {1, 1, 1}); if (k != 0) s.fixed = {1}; if (k != 1) s.loads = {{2, {1, 0, 0}}}; if (k == 2) s.triangles.clear(), s.face.clear(); if (k == 3) s.poisson = 0.5; bool found = false; try { Calculation q(s); q.run(use(100)); } catch (const Error&) { found = true; } check(found, "an error for incorrect data", found, 1); }
    printf(faults ? "%d FAULTS\n" : "All tests are correct.\n", faults); return faults != 0;
}
