// SPDX-License-Identifier: LGPL-2.1-or-later
// Tests of the clay with calculated volumes. "clay_tests bench" measures the time of a stroke.
#include "../src/clay.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <map>
#include <random>
using namespace occuclay;
static int checks = 0, failed = 0;
static void check(bool ok, const char* what, double got = 0, double want = 0) { ++checks; if (!ok) { ++failed; std::printf("FAIL %s: %g, not %g\n", what, got, want); } }
static void close(double a, double b, double part, const char* what) { check(std::fabs(a - b) <= part * std::fabs(b), what, a, b); }
static double volume(const Mesh& m) { double v = 0; for (size_t i = 0; i < m.tri.size(); i += 3) { const V3 a = m.pos[m.tri[i]], b = m.pos[m.tri[i + 1]], c = m.pos[m.tri[i + 2]]; v += double(a.dot(b.cross(c))) / 6; } return v; }
static double volume(const Clay& c) { return volume(c.mesh()); }
// Each edge must have the same number of triangles in the two directions. Then the surface is closed.
static bool closed(const Mesh& m) {
    std::map<std::pair<uint32_t, uint32_t>, int> e;
    for (size_t i = 0; i < m.tri.size(); i += 3) for (int k = 0; k < 3; ++k) { const uint32_t a = m.tri[i + k], b = m.tri[i + (k + 1) % 3]; ++e[{a, b}]; --e[{b, a}]; }
    for (auto& x : e) if (x.second) return false;
    return !m.tri.empty();
}
static std::vector<V3> box(V3 lo, V3 hi) {
    const V3 p[8] = {{lo.x, lo.y, lo.z}, {hi.x, lo.y, lo.z}, {hi.x, hi.y, lo.z}, {lo.x, hi.y, lo.z}, {lo.x, lo.y, hi.z}, {hi.x, lo.y, hi.z}, {hi.x, hi.y, hi.z}, {lo.x, hi.y, hi.z}};
    const int f[12][3] = {{0, 2, 1}, {0, 3, 2}, {4, 5, 6}, {4, 6, 7}, {0, 1, 5}, {0, 5, 4}, {1, 2, 6}, {1, 6, 5}, {2, 3, 7}, {2, 7, 6}, {3, 0, 4}, {3, 4, 7}};
    std::vector<V3> o; for (auto& t : f) for (int i : t) o.push_back(p[i]); return o;
}
static double largest(const Clay& c) { const Mesh m = c.mesh(); double r = 0; for (V3 p : m.pos) r = std::max(r, double(p.length())); return r; }
// The difference between the field and the true distance to a ball
static double error(const Clay& c, float r) { double e = 0; for (int i = 0; i < 4000; ++i) { const float a = i * 2.39996f, z = 1 - 2 * (i + 0.5f) / 4000, s = std::sqrt(1 - z * z), q = r + (float(i % 7) - 3) * c.step; const V3 p{s * std::cos(a) * q, s * std::sin(a) * q, z * q}; e = std::max(e, std::fabs(double(c.touch(p)) - (q - r))); } return e; }
static double asymmetry(const Clay& c) { double e = 0; const Mesh m = c.mesh(); for (V3 p : m.pos) e = std::max(e, std::fabs(double(c.touch({-p.x, p.y, p.z})))); return e; }
static void stroke(Clay& c, Stroke s, V3 a, V3 b, float r, float pressure, int n) { c.begin(s); for (int i = 0; i < n; ++i) { Pose p; p.at = a + (b - a) * (n > 1 ? float(i) / float(n - 1) : 0); p.radius = r; p.strength = pressure / 72; c.move(p); } c.end(); }
static const double kPi = 3.14159265358979;

static void shapes() {
    Clay c(4); c.step = 1; c.ball({}, 30);
    Mesh m = c.mesh(); check(closed(m), "ball closed"); close(volume(m), 4. / 3 * kPi * 27000, 0.005, "ball volume");
    for (size_t i = 0; i < m.pos.size(); i += 50) check(m.normal[i].dot(m.pos[i] * (1 / m.pos[i].length())) > 0.995f, "ball normal", m.normal[i].dot(m.pos[i]) / m.pos[i].length(), 1);
    std::vector<Piece> p = c.changed(); double v = 0; for (auto& q : p) v += volume(q.mesh); close(v, volume(m), 1e-4, "pieces"); check(c.changed().empty(), "no change");
    c.solid(box({0, -50, -50}, {50, 50, 50}), Join::Cut); close(volume(c), 2. / 3 * kPi * 27000, 0.01, "half ball"); check(closed(c.mesh()), "half ball closed");
    check(c.undo(), "undo"); close(volume(c), 4. / 3 * kPi * 27000, 0.005, "undo volume");
    v = 0; std::map<Key, double> g; for (auto& q : p) g[q.key] = volume(q.mesh); for (auto& q : c.changed()) g[q.key] = volume(q.mesh); for (auto& q : g) v += q.second; close(v, volume(c), 1e-4, "pieces after undo");
    check(c.redo(), "redo"); close(volume(c), 2. / 3 * kPi * 27000, 0.01, "redo volume"); check(!c.redo(), "no redo"); c.undo();
    c.cut({0, 0, 10}, {0, 0, 1}); const double h = 40; close(volume(c), kPi * h * h * (30 - h / 3), 0.01, "cut plane"); c.undo();
    c.solid(box({-10, -10, -10}, {10, 10, 60}), Join::Common); check(closed(c.mesh()), "common closed"); V3 lo, hi; c.bounds(lo, hi); close(hi.x - lo.x, 20, 0.06, "common size"); c.undo();
    Clay b(4); b.step = 0.5f; b.solid(box({0.13f, 0.2f, 0.3f}, {20.13f, 10.2f, 30.3f}), Join::Add); close(volume(b), 6000, 0.01, "box"); check(closed(b.mesh()), "box closed");
    b.undo(); b.solid(box({0, 0, 0}, {20, 10, 30}), Join::Add); close(volume(b), 6000, 0.01, "box on the grid"); check(closed(b.mesh()), "box on the grid closed");
    b.solid(box({5, -1, 5}, {10, 11, 10}), Join::Cut, 0.5f); close(volume(b), 6000 - 36 * 10, 0.02, "cut with a gap"); 
    bool stopped = false; const double was = volume(b); b.stop = true; try { b.solid(box({-5, -5, -5}, {40, 40, 40}), Join::Add); } catch (const Error&) { stopped = true; } b.stop = false; check(stopped, "stop"); close(volume(b), was, 1e-9, "stop keeps the clay");
}
static void position() {
    Clay c(4); c.step = 1; c.ball({}, 30); c.ball({30, 0, 0}, 12); const double v = volume(c);
    c.resample(0.6f); close(volume(c), v, 0.005, "finer"); close(c.step, 0.6, 1e-6, "finer step"); c.undo(); close(volume(c), v, 1e-6, "finer undo");
    c.resample(1.8f); close(volume(c), v, 0.02, "less fine"); check(closed(c.mesh()), "less fine closed"); c.undo();
    c.place(M3(), {5, 0, 0}, 2); close(volume(c), v * 8, 1e-3, "size"); V3 lo, hi; c.bounds(lo, hi); close(lo.x, -55, 0.03, "size and position"); c.undo(); c.bounds(lo, hi); close(lo.x, -30, 0.03, "size undo");
    const float s = std::sqrt(0.5f); c.place({{s, s, 0}, {-s, s, 0}, {0, 0, 1}}, {0, 0, 10}, 1); close(volume(c), v, 0.005, "turn"); check(std::fabs(c.touch(V3{42 * s, 42 * s, 10})) < 0.3, "turn position", c.touch(V3{42 * s, 42 * s, 10}));
    Clay e(2); e.step = 1; e.ball({}, 20); e.ball({40, 0, 0}, 6); e.ball({0, 40, 0}, 5); check(e.removeLoose() == 2, "loose pieces"); close(volume(e), 4. / 3 * kPi * 8000, 0.01, "loose volume"); check(e.removeLoose() == 0, "no loose pieces"); e.undo(); close(volume(e), 4. / 3 * kPi * (8000 + 216 + 125), 0.015, "loose undo");
}
static void strokes() {
    Clay c(4); c.step = 1; c.ball({}, 40); const double v = volume(c); Stroke s;
    stroke(c, s, {80, 0, 0}, {120, 0, 0}, 8, 1, 10); close(volume(c) - v, kPi * 64 * 40 + 4. / 3 * kPi * 512, 0.01, "line of clay"); check(closed(c.mesh()), "clay closed"); c.undo();
    s.reverse = true; stroke(c, s, {80, 0, 0}, {-80, 0, 0}, 8, 1, 10); check(closed(c.mesh()), "hole closed"); close(v - volume(c), kPi * 64 * 80, 0.06, "hole"); c.undo(); s.reverse = false;
    stroke(c, s, {42, 0, 0}, {42, 0, 0}, 8, 1, 1); const double one = volume(c); c.undo(); stroke(c, s, {42, 0, 0}, {42, 0, 0}, 8, 1, 60); close(volume(c), one, 1e-4, "no growth at one position"); c.undo();
    s.tip = Tip::Cube; stroke(c, s, {80, 0, 0}, {80, 0, 0}, 10, 1, 1); close(volume(c) - v, 16 * 16 * 16, 0.05, "cube"); c.undo(); s.tip = Tip::Cylinder; stroke(c, s, {80, 0, 0}, {80, 0, 0}, 10, 1, 1); close(volume(c) - v, kPi * 64 * 16, 0.05, "cylinder"); c.undo(); s.tip = Tip::Ball;
    s.tool = Tool::Inflate; stroke(c, s, {40, 0, 0}, {40, 0, 0}, 15, 1, 30); double r = largest(c); check(r > 43 && r < 52, "inflate", r, 46); check(closed(c.mesh()), "inflate closed"); c.undo();
    s.reverse = true; stroke(c, s, {40, 0, 0}, {40, 0, 0}, 15, 1, 30); check(volume(c) < v * 0.999, "deflate"); c.undo(); s.reverse = false;
    c.ball({40, 0, 0}, 8); c.forget(); const double bump = volume(c); r = largest(c); s.tool = Tool::Smooth; stroke(c, s, {42, 0, 0}, {42, 0, 0}, 16, 1, 40); check(largest(c) < r - 2, "smooth", largest(c), r - 3); check(volume(c) < bump, "smooth volume"); c.undo();
    s.tool = Tool::Flatten; stroke(c, s, {47, 0, 0}, {47, 0, 0}, 12, 1, 60); check(largest(c) < r - 0.5, "flatten", largest(c), r - 1); check(closed(c.mesh()), "flatten closed"); c.clear(); c.ball({}, 40);
    s.tool = Tool::Move; stroke(c, s, {40, 0, 0}, {75, 0, 0}, 18, 1, 40); r = largest(c); check(r > 66 && r < 78, "move", r, 73); check(closed(c.mesh()), "move closed"); { const double q = volume(c); check(c.removeLoose() == 0, "move keeps one piece"); close(volume(c), q, 1e-9, "move one piece"); } c.undo(); close(volume(c), v, 1e-4, "move undo");
    stroke(c, s, {40, 0, 0}, {75, 0, 0}, 18, 1, 2); check(largest(c) > 60, "fast move", largest(c), 73); check(closed(c.mesh()), "fast move closed"); c.undo();
    for (Tool t : {Tool::Pinch, Tool::Crease, Tool::Twist}) for (bool back : {false, true}) { s.tool = t; s.reverse = back; stroke(c, s, {40, -15, 0}, {40, 15, 0}, 12, 1, 60); check(closed(c.mesh()), "pinch closed"); close(volume(c), v, 0.05, "pinch volume"); if (t == Tool::Crease) check(back ? largest(c) > 41 : c.touch({39.5f, 0, 0}) > 0.4f, "crease", largest(c), c.touch({39.5f, 0, 0})); c.undo(); }
    s.reverse = false; s.mirror = true;
    for (Tool t : {Tool::Clay, Tool::Smooth, Tool::Inflate, Tool::Move, Tool::Flatten, Tool::Crease, Tool::Pinch, Tool::Twist}) { s.tool = t; stroke(c, s, {30, 28, 0}, {4, 41, 5}, 10, 1, 40); check(asymmetry(c) < 0.12, "mirror", asymmetry(c), int(t)); check(closed(c.mesh()), "mirror closed"); c.undo(); }
}
static void distances() {
    Clay c(4); c.step = 1; c.ball({}, 40); check(error(c, 40) < 0.05, "distance of a ball", error(c, 40));
    Stroke s; s.tool = Tool::Inflate; for (int i = 0; i < 60; ++i) { const float a = i * 2.39996f, z = 1 - 2 * (i + 0.5f) / 60, q = std::sqrt(1 - z * z); const V3 p{40 * q * std::cos(a), 40 * q * std::sin(a), 40 * z}; stroke(c, s, p, p, 20, 1, 4); }
    for (auto& b : c.blocks) { const I3 k = cellOf(b.first); for (int i = 0; i < 4096; i += 37) { const float f = b.second->v[i] / kScale; const int j = i % 16 < 15 ? i + 1 : i - 1; if (std::fabs(f) < 3 && std::fabs(b.second->v[j] / kScale - f) > 1.3f) { check(false, "steep field", b.second->v[j] / kScale - f, k.x); return; } } }
}
static void files() {
    Clay c(4); c.step = 0.7f; c.origin = {1, 2, 3}; c.ball({}, 25); Stroke s; stroke(c, s, {20, 0, 0}, {40, 10, 0}, 6, 1, 5); const std::vector<uint8_t> d = c.save();
    Clay e(4); e.load(d.data(), d.size()); close(volume(e), volume(c), 1e-4, "file"); check(closed(e.mesh()), "file closed"); check(e.save() == d, "file again"); check(!e.canUndo(), "file undo");
    std::mt19937 r(1); int bad = 0;
    for (int i = 0; i < 200; ++i) { std::vector<uint8_t> x = d; if (i % 3 == 0) x.resize(r() % x.size()); else for (int k = 0; k < 4; ++k) x[i % 3 == 1 ? r() % 64 : r() % x.size()] = uint8_t(r()); Clay f(1); try { f.load(x.data(), x.size()); f.changed(); } catch (const Error&) { ++bad; } }
    check(bad > 60, "damaged files", bad);
}
static void bench() {
    using T = std::chrono::steady_clock; const auto ms = [](T::time_point a) { return std::chrono::duration<double, std::milli>(T::now() - a).count(); };
    for (int threads : {1, 3}) for (float step : {0.8f, 0.5f}) {
        Clay c(threads); c.step = step; auto t = T::now(); c.ball({}, 50); const double make = ms(t); t = T::now(); c.changed(); std::printf("%d threads, step %.1f: ball %.0f ms, surface %.0f ms, %zu triangles, %zu blocks\n", threads, step, make, ms(t), c.triangles(), c.blocks.size());
        for (float r : {8.f, 16.f}) {
            const char* names[] = {"Clay", "Smooth", "Inflate", "Move", "Flatten", "Crease", "Pinch", "Twist"};
            std::printf("  brush %2.0f steps:", double(r / step));
            for (int k = 0; k < 8; ++k) {
                Stroke s; s.tool = Tool(k); c.begin(s); std::vector<double> all; double mesh = 0;
                for (int i = 0; i < 36; ++i) { Pose p; const float a = i * 0.02f; p.at = {51 * std::cos(a), 51 * std::sin(a), 0}; p.radius = r; p.strength = 1.f / 72; t = T::now(); c.move(p); const auto u = T::now(); c.changed(); mesh += ms(u); all.push_back(ms(t)); }
                t = T::now(); c.end(); const double e = ms(t); c.undo(); c.changed(); double sum = 0; for (double x : all) sum += x; std::printf(" %s %.1f (surface %.1f, max %.1f, end %.0f)", names[k], sum / 36, mesh / 36, *std::max_element(all.begin(), all.end()), e);
            }
            std::printf("\n");
        }
        t = T::now(); const size_t n = c.save().size(); std::printf("  save %.0f ms, %.1f MB", ms(t), n / 1e6); t = T::now(); c.resample(step * 0.7f); std::printf(", finer %.0f ms\n", ms(t));
    }
}
int main(int n, char** a) {
    if (n > 1 && !std::strcmp(a[1], "bench")) { bench(); return 0; }
    shapes(); position(); strokes(); distances(); files();
    std::printf("%d checks, %d faults\n", checks, failed);
    return failed != 0;
}
