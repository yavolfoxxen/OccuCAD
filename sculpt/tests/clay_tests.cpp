// SPDX-License-Identifier: LGPL-2.1-or-later
// Tests of the clay with calculated volumes. "clay_tests bench" measures the time of a stroke.
#include "../src/combine.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <functional>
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
// The areas of one level
static std::map<Area, Mesh> areas(Clay& c, int level = 0) { c.changed(); std::map<Area, Mesh> o; for (auto& q : c.counts()) if (levelOf(q.first) == level) o[q.first] = c.area(q.first); return o; }
static double volume(const std::map<Area, Mesh>& l) { double v = 0; for (auto& q : l) v += volume(q.second); return v; }

static void shapes() {
    Clay c(4); c.step = 1; c.ball({}, 30);
    Mesh m = c.mesh(); check(closed(m), "ball closed"); close(volume(m), 4. / 3 * kPi * 27000, 0.005, "ball volume");
    for (size_t i = 0; i < m.pos.size(); i += 50) check(m.normal[i].dot(m.pos[i] * (1 / m.pos[i].length())) > 0.995f, "ball normal", m.normal[i].dot(m.pos[i]) / m.pos[i].length(), 1);
    close(volume(areas(c)), volume(m), 1e-4, "areas"); check(c.triangles() == m.tri.size() / 3, "number of triangles", double(c.triangles()), double(m.tri.size() / 3)); { const Changes n = c.changed(); check(!n.all && n.counts.empty() && n.areas.empty(), "no change"); }
    c.solid(box({0, -50, -50}, {50, 50, 50}), Join::Cut); close(volume(c), 2. / 3 * kPi * 27000, 0.01, "half ball"); check(closed(c.mesh()), "half ball closed");
    check(c.undo(), "undo"); close(volume(c), 4. / 3 * kPi * 27000, 0.005, "undo volume");
    close(volume(areas(c)), volume(c), 1e-4, "areas after undo"); check(c.triangles() == m.tri.size() / 3, "triangles after undo");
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
static void limits() {
    // A fast hand gives a long movement. It must give the same clay as a slow hand.
    Clay c(2), d(2); Stroke s; stroke(c, s, {0, 0, 0}, {300, 200, 100}, 8, 1, 2); stroke(d, s, {0, 0, 0}, {300, 200, 100}, 8, 1, 60); close(volume(c), volume(d), 0.002, "long movement"); check(closed(c.mesh()), "long movement closed"); check(c.blocks.size() < 600, "the air near a stroke needs no blocks", double(c.blocks.size())); check(c.undo() && c.empty(), "a long movement is one step");
    s.mirror = true; stroke(c, s, {40, 0, 0}, {400, 90, 0}, 8, 1, 2); check(asymmetry(c) < 0.12, "long movement, mirror", asymmetry(c)); c.clear(); s.mirror = false;
    stroke(c, s, {0, 0, 0}, {90000, 0, 0}, 8, 1, 2); V3 lo, hi; check(c.bounds(lo, hi) && volume(c) < 3 * 4. / 3 * kPi * 512, "a jump makes no line", volume(c)); c.clear();
    // Too many blocks: an error, and the clay stays as it was.
    c.ball({}, 40); const double v = volume(c); for (int i = 0; i < 2; ++i) { bool ok = false; try { if (i) c.resample(0.02f); else c.solid(box({-900, -900, -900}, {900, 900, 900}), Join::Add); } catch (const Error&) { ok = true; } check(ok, "too large"); close(volume(c), v, 1e-9, "the clay stays"); check(c.step == 1 && !c.canUndo(), "no step"); }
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
    // Large clay: parts, and a later call makes only the parts that changed.
    Clay g(4); g.step = 0.5f; g.origin = {1, 2, 3}; for (int i = 0; i < 3; ++i) g.ball({float(i) * 300 - 300, 0, 0}, 130); g.changed(); check(g.large() && g.format() == 3, "large clay", double(g.surfaceBlocks()));
    std::vector<std::vector<uint8_t>> p; int made = 0; size_t bytes = 0; const auto same = [](const std::vector<uint8_t>& a) { return a; };
    const auto save = [&] { p.clear(); made = 0; bytes = 0; g.saveParts([&](const std::vector<uint8_t>& a) { ++made; return same(a); }, [&](const std::vector<uint8_t>& a) { p.push_back(a); bytes += a.size(); }); };
    const auto open = [&](Clay& h) { size_t i = 0; h.load([&](std::vector<uint8_t>& a) { if (i == p.size()) return false; a = p[i++]; return true; }); h.changed(); };
    const auto near = [&](const Clay& h) { double w = h.blocks.size() == g.blocks.size() ? 0 : 1; for (auto& b : g.blocks) { const auto q = h.blocks.find(b.first); if (q == h.blocks.end()) return 1.; for (int i = 0; i < 4096; i += 7) w = std::max(w, std::fabs(double(b.second->v[i]) - q->second->v[i]) / kScale); } return w; };
    save(); check(made == int(p.size()) && made > 20, "parts", made); { Clay h(4); open(h); check(near(h) < 0.02 && h.step == g.step && h.origin == g.origin && h.triangles() > g.triangles() * 0.99, "large file", near(h)); }
    Stroke paint; paint.tool = Tool::Mask; stroke(g, paint, {0, 0, 130}, {0, 0, 130}, 10, 1, 1); stroke(g, s, {0, 0, 130}, {0, 0, 140}, 10, 1, 3); g.cut({380, 0, 0}, {1, 0, 0}); g.setHollow({2, {}}); g.changed(); save(); check(made > 1 && made < int(p.size()) / 2, "only the changed parts", made, double(p.size()));
    { Clay h(4); open(h); check(near(h) < 0.02 && h.hollow == g.hollow && h.mask.size() == g.mask.size(), "large file after changes", near(h)); } g.undo(); g.undo(); g.changed(); save(); { Clay h(4); open(h); check(near(h) < 0.02, "large file after undo", near(h)); }
    g.place(M3(), {1, 0, 0}, 1); g.changed(); save(); check(made == int(p.size()), "a new position changes all parts"); p[1][10] ^= 1; { Clay h(1); bool error = false; try { open(h); } catch (const Error&) { error = true; } check(error, "parts that do not agree"); }
}
static Mesh boxMesh(V3 lo, V3 hi) { Mesh m; m.pos = box(lo, hi); for (size_t i = 0; i < m.pos.size(); ++i) m.tri.push_back(uint32_t(i)); return m; }   // Each triangle has its own corners, as at the common edges of the faces of a solid.
static void hollows() {
    Clay c(4); c.step = 1; c.origin = {0.3f, 0.1f, 0.2f}; c.ball({}, 30); const double v = volume(c), one = 4. / 3 * kPi; const auto bad = [](const auto& f) { try { f(); } catch (const Error&) { return true; } return false; };
    for (float w : {2.f, 3.3f, 7.f, 15.f}) { c.setHollow({w, {}}); const Inside i = c.inside(); close(volume(i.mesh), one * (27000 - std::pow(30 - w, 3)), 0.012, "hollow ball"); check(closed(i.mesh), "hollow ball closed"); check(i.closed == 1 && i.empty, "one closed space", double(i.closed), 1); double least = 1e9, most = 0; for (V3 p : i.mesh.pos) if (p.length() < 29) { least = std::min(least, 30 - double(p.length())); most = std::max(most, 30 - double(p.length())); } check(least > w - 0.15 && most < w + 0.15, "the wall of a ball", least, most); }
    close(volume(c), v, 1e-9, "the grid keeps the full clay"); c.setHollow({35, {}}); { const Inside i = c.inside(); check(!i.empty && !i.closed, "no empty space"); close(volume(i.mesh), v, 1e-9, "thick wall"); }
    check(bad([&] { c.setHollow({1.5f, {}}); }) && c.hollow.wall == 35, "thin wall"); check(bad([&] { c.setHollow({3, {{{0, 0, 30}, {0, 0, -1}, 1}}}); }), "small opening"); check(bad([&] { c.setHollow({NAN, {}}); }), "incorrect wall");
    // Openings. Each one goes only through the near wall.
    V3 at, n; check(c.ray({0, 0, 90}, {0, 0, -1}, at, n) && std::fabs(at.z - 30) < 0.1f && n.z > 0.99f, "line to the surface", at.z, 30); check(!c.ray({0, 50, 90}, {0, 0, -1}, at, n), "line beside the clay");
    c.setHollow({3, {{at, {0, 0, -1}, 4}}}); c.ray({0, 0, 90}, {0, 0, -1}, at, n); Hollow h{3, {{at, n * -1, 4}}}; c.setHollow(h); Inside i = c.inside(); check(i.closed == 0 && i.unused == 0 && i.empty, "one opening", double(i.closed)); check(closed(i.mesh), "opening closed"); close(volume(i.mesh), one * (27000 - 27 * 27 * 27) - kPi * 16 * 3, 0.015, "volume of the opening");
    { float low = 0; int near = 0; for (V3 p : i.mesh.pos) { low = std::min(low, p.z); if (std::hypot(p.x, p.y) < 3.5f && p.z > 20) ++near; } check(low < -29.8f && near == 0, "only the near wall is open", near); int far = 0; for (V3 p : i.mesh.pos) far += std::hypot(p.x, p.y) < 3 && p.z < 0; check(far > 20, "the far wall is there", far); }
    for (V3 d : {V3{1, 0, 0}, V3{0.6f, 0, 0.8f}, V3{-0.48f, 0.64f, 0.6f}}) { c.setHollow({5, {{d * 30, d * -1, 3}}}); check(c.inside().closed == 0, "opening in a different direction"); }
    c.setHollow(h); h.holes.push_back({{200, 0, 0}, {-1, 0, 0}, 4}); c.setHollow(h); check(c.inside().unused == 1, "opening beside the clay"); c.undo(); check(c.hollow.holes.size() == 1, "undo of an opening"); c.redo(); check(c.hollow.holes.size() == 2, "redo of an opening"); c.undo();
    Stroke s; stroke(c, s, {0, 0, 32}, {0, 0, 32}, 9, 1, 2); i = c.inside(); check(i.closed == 0 && closed(i.mesh), "clay above the opening", double(i.closed)); c.undo();
    // The file, the position and the resolution
    std::vector<uint8_t> d = c.save(); Clay e(4); e.load(d.data(), d.size()); check(e.hollow == c.hollow && e.save() == d && d[4] == 2, "file of a hollow sculpture"); { Clay f(1); f.ball({}, 5); check(f.save()[4] == 1, "the file of full clay does not change"); }
    std::mt19937 r(3); int wrong = 0; for (int k = 0; k < 120; ++k) { std::vector<uint8_t> x = d; if (k % 3 == 0) x.resize(x.size() - 1 - r() % 44); else x[x.size() - 1 - r() % 44] = uint8_t(r()); Clay f(1); try { f.load(x.data(), x.size()); } catch (const Error&) { ++wrong; } } check(wrong > 50, "damaged openings", wrong); { std::vector<uint8_t> x = d; x[4] = 4; check(bad([&] { e.load(x.data(), x.size()); }) && e.hollow == c.hollow, "newer file"); }
    e.place({{0, 1, 0}, {-1, 0, 0}, {0, 0, 1}}, {5, 0, 0}, 1.4f); check(e.hollow.wall == 3 && std::fabs(e.hollow.holes[0].at.z - 42) < 0.2f, "opening after a movement"); check(e.inside().closed == 0, "open after a movement"); check(bad([&] { e.place(M3(), {}, 3); }) && e.hollow.wall == 3, "the wall is too thin for a large size"); close(e.step, 1.4, 1e-5, "the size stays"); e.undo(); check(e.hollow == c.hollow, "undo of a movement");
    e.resample(0.6f); i = e.inside(); close(volume(i.mesh), one * (27000 - 27 * 27 * 27) - kPi * 16 * 3, 0.01, "finer hollow"); check(bad([&] { e.resample(2); }), "the wall is too thin for less fine clay");
    c.setHollow({}); check(c.hollow.holes.empty(), "full again"); close(volume(c.inside().mesh), v, 1e-9, "full volume");
    // Organic clay: each corner of the empty space has the distance of the wall from the surface.
    std::mt19937 g(5); std::uniform_real_distribution<float> u(-1, 1); for (int k = 0; k < 24; ++k) { s.tool = Tool(k % 8); s.reverse = k % 5 == 0; const V3 a{u(g) * 26, u(g) * 26, u(g) * 26}; stroke(c, s, a, a + V3{u(g), u(g), u(g)} * 12, 5 + std::fabs(u(g)) * 8, 1, 12); }
    for (float w : {2.5f, 6.f}) { c.setHollow({w, {}}); i = c.inside(); check(closed(i.mesh) && i.empty, "organic hollow"); const Mesh m = c.mesh(); std::unordered_set<Key, KeyHash> outer; for (V3 p : m.pos) outer.insert(keyOf(int(std::floor(p.x * 200)), int(std::floor(p.y * 200)), int(std::floor(p.z * 200)))); double least = 1e9, most = 0; size_t k = 0; for (V3 p : i.mesh.pos) if (!outer.count(keyOf(int(std::floor(p.x * 200)), int(std::floor(p.y * 200)), int(std::floor(p.z * 200)))) && ++k % 7 == 0) { float q = 1e9f; for (V3 o : m.pos) q = std::min(q, (o - p).dot(o - p)); least = std::min(least, double(std::sqrt(q))); most = std::max(most, double(std::sqrt(q))); } check(k > 500 && least > w - 0.3 && most < w + 0.3, "organic wall", least, most); }
    c.stop = true; check(bad([&] { c.inside(); }), "stop"); c.stop = false;
    // The final combination contains the empty space.
    std::atomic<bool> stop{false}; std::atomic<float> progress{0}; Clay b(4); b.step = 0.5f; b.ball({0, 0, 40}, 12); b.setHollow({2, {}}); const Combination q = combine({{1, true, Join::Add, false, boxMesh({-20, -20, 0}, {20, 20, 30})}, {2, false, Join::Add, false, b.inside().mesh}}, stop, progress); check(q.objects.size() == 1 && closed(q.objects[0].mesh), "join a hollow sculpture");
    const double lid = kPi * 4 * (12 - 2. / 3); check(volume(q.objects[0].mesh) < 48000 + one * 1728 - lid - 0.8 * one * 1000, "the empty space stays in the final part", volume(q.objects[0].mesh));
}
static size_t moved(const Mesh& was, const Clay& c, V3 dir, float cosine, float limit) { size_t n = 0; for (V3 p : was.pos) if (p.dot(dir) > cosine * p.length() && std::fabs(c.touch(p)) > limit) ++n; return n; }   // Points of the old surface, in a cone, that are not on the new surface
static void masks() {
    Clay c(4); c.step = 1; c.ball({}, 40); const Mesh was = c.mesh(); const double v = volume(c); const V3 x{1, 0, 0}; Stroke paint; paint.tool = Tool::Mask; c.changed();
    stroke(c, paint, {40, 0, 0}, {40, 0, 0}, 20, 1, 1); check(!c.mask.empty() && volume(c) == v, "the mask does not change the clay"); { size_t dark = 0, all = 0; for (auto& [a, m] : areas(c)) { all += m.pos.size(); check(m.shade.empty() || m.shade.size() == m.pos.size(), "one value for each corner"); for (size_t i = 0; i < m.shade.size(); ++i) { const float far = (m.pos[i] - x * 40).length(); if (m.shade[i] > 250) { ++dark; check(far < 16, "protected corner", far); } else if (far < 13) check(false, "free corner", far); } } check(dark > 300 && all > dark, "dark corners", double(dark)); }
    for (int k = 0; k < 8; ++k) for (bool back : {false, true}) for (bool mirror : {false, true}) {   // A large brush beside the protected area, and above it
        Stroke s; s.tool = Tool(k); s.reverse = back; s.mirror = mirror; stroke(c, s, {43, -6, 0}, {38, 24, 0}, 22, 1, 30);
        const size_t n = moved(was, c, x, 0.955f, 0.12f); check(n == 0, "the brush obeys the mask", double(n), k); check(closed(c.mesh()), "mask closed", k); if (k == 0) check(std::fabs(volume(c) - v) > 300, "the brush operates beside the mask", volume(c), v);
        if (k == 0 && !back) check(c.touch({60, 0, 0}) > 3.9f && c.touch({52, 0, 0}) > 3.9f, "no clay above the protected area", c.touch({52, 0, 0})); c.undo();
    }
    c.smoothAll(12); check(moved(was, c, x, 0.955f, 0.05f) == 0 && moved(was, c, {-1, 0, 0}, 0.9f, 0.05f) > 100, "smooth all obeys the mask"); c.undo();
    c.solid(box({30, -5, -5}, {60, 5, 5}), Join::Add, 0, false, true); check(moved(was, c, x, 0.98f, 0.1f) == 0, "a stamp obeys the mask"); c.undo(); { const double was2 = volume(c); c.solid({box({-8, 30, -5}, {4, 50, 5}), box({-4, 30, -5}, {8, 50, 5})}, Join::Add, 0, false, true); check(c.touch({0, 45, 0}) < -3, "two stamps that overlap"); c.undo(); close(volume(c), was2, 1e-9, "two stamps are one step"); } c.solid(box({30, -5, -5}, {60, 5, 5}), Join::Add); check(c.touch({50, 0, 0}) < 0, "a solid does not obey it"); c.undo();
    // The border is soft: no step in the surface
    { Stroke s; s.tool = Tool::Inflate; stroke(c, s, {40, 14, 0}, {40, 14, 0}, 30, 1, 12); double most = 0; float last = 0; for (int i = 0; i < 90; ++i) { const float a = i * 0.0125f; V3 p, n; if (!c.ray(V3{std::cos(a), std::sin(a), 0} * 90, V3{-std::cos(a), -std::sin(a), 0}, p, n)) continue; if (i) most = std::max(most, std::fabs(double(p.length()) - last)); last = p.length(); } check(most < 1.2, "soft border", most); c.undo(); }
    // Invert, clear, grow: each is one step
    const auto at = [&](V3 p) { const V3 g = c.grid(p); const int a = int(std::lround(g.x)), b = int(std::lround(g.y)), e = int(std::lround(g.z)); const auto i = c.mask.find(keyOf(a >> 4, b >> 4, e >> 4)); return i == c.mask.end() ? 0 : int(i->second->v[(e & 15) * 256 + (b & 15) * 16 + (a & 15)]); };
    check(at({40, 0, 0}) == 255 && at({0, 40, 0}) == 0, "mask"); c.invertMask(); check(at({40, 0, 0}) == 0 && at({0, 40, 0}) == 255, "invert"); c.undo(); check(at({40, 0, 0}) == 255 && at({0, 40, 0}) == 0, "undo of invert"); c.redo(); check(at({0, 40, 0}) == 255, "redo of invert"); c.undo();
    const V3 edge{35.5f, 18.5f, 0}; const int before = at(edge); c.growMask(6); check(before < 60 && at(edge) > 200, "grow", before, at(edge)); c.undo(); check(at(edge) == before, "undo of grow"); c.clearMask(); check(c.mask.empty(), "clear"); c.undo(); check(!c.mask.empty(), "undo of clear");
    paint.reverse = true; stroke(c, paint, {40, 0, 0}, {40, 0, 0}, 60, 1, 1); check(at({40, 0, 0}) == 0, "remove the mask with the brush"); c.undo(); paint.reverse = false;
    // File, resolution, position
    const std::vector<uint8_t> d = c.save(); check(d[4] == 2, "format of a file with a mask"); Clay e(4); e.load(d.data(), d.size()); check(e.save() == d && e.mask.size() == c.mask.size(), "file with a mask"); std::mt19937 r(1); for (int i = 0; i < 40; ++i) { std::vector<uint8_t> q = d; q.resize(q.size() - 1 - r() % 9000); bool ok = false; try { e.load(q.data(), q.size()); } catch (const Error&) { ok = true; } check(ok, "damaged mask"); }
    for (int i = 0; i < 2; ++i) { if (i) c.place({{0, 1, 0}, {-1, 0, 0}, {0, 0, 1}}, {5, 0, 0}, 1); else c.resample(0.7f); const V3 p = i ? V3{5, 40, 0} : V3{40, 0, 0}, q = i ? V3{-35, 0, 0} : V3{0, 40, 0}; check(at(p) > 240 && at(q) == 0, "the mask moves with the clay", at(p), at(q)); c.undo(); check(at({40, 0, 0}) == 255, "undo of a movement"); }
    // A solid that protects its area
    c.clearMask(); c.solid(box({35, -6, -6}, {55, 6, 6}), Join::Add, 0, true); check(at({55, 0, 0}) == 255 && at({0, 40, 0}) == 0, "the solid has a mask"); const Mesh with = c.mesh(); Stroke s; s.tool = Tool::Smooth; stroke(c, s, {54, 0, 0}, {54, 0, 0}, 16, 1, 30); size_t n = 0; for (V3 p : with.pos) n += p.x > 42 && std::fabs(c.touch(p)) > 0.1f; check(n == 0, "the solid stays exact", double(n)); c.undo(); c.undo(); check(c.mask.empty() && std::fabs(volume(c) - v) < 1e-6 * v, "the solid and its mask are one step");
    {   // A cut through all of the clay: the mask goes too, and the sculpture is empty.
        Clay f(2); f.step = 1; f.ball({0, 0, 0}, 12); stroke(f, paint, {12, 0, 0}, {12, 0, 0}, 8, 1, 1); f.cut({-9, 0, 0}, {1, 0, 0}); for (auto& m : f.mask) check(f.blocks.count(m.first) > 0, "a mask without clay"); const auto d2 = f.save(); Clay g(1); g.load(d2.data(), d2.size()); check(g.save() == d2, "the file has the same data");
        f.cut({-11.7f, 0, 0}, {1, 0, 0}); f.cut({-12.5f, 0, 0}, {1, 0, 0}); check(f.empty() && f.mask.empty(), "no clay after the cut", double(f.blocks.size())); while (f.mask.empty() && f.undo()) {} check(!f.empty() && !f.mask.empty(), "undo of the cuts");
    }
}
// The fewer triangles of the display: each level is near the surface, and there is no opening between groups with different levels.
// Counts the directions from the centre that go through no triangle
static int openings(const std::vector<V3>& t, V3 o, int lines) {
    int open = 0; for (int i = 0; i < lines; ++i) {
        const float a = float(i) * 2.39996f, z = 1 - 2 * (float(i) + 0.5f) / float(lines), s = std::sqrt(1 - z * z); const V3 d{s * std::cos(a), s * std::sin(a), z}; bool hit = false;
        for (size_t k = 0; k < t.size() && !hit; k += 3) { const V3 e = t[k + 1] - t[k], f = t[k + 2] - t[k], h = d.cross(f); const float q = e.dot(h); if (std::fabs(q) < 1e-9f) continue; const V3 b = o - t[k]; const float u = b.dot(h) / q; const V3 w = b.cross(e); const float v = d.dot(w) / q; hit = u >= -1e-5f && v >= -1e-5f && u + v <= 1.00001f && f.dot(w) / q > 0; }
        open += !hit;
    }
    return open;
}
static void levels() {
    Clay c(4); c.step = 1; c.origin = {0.4f, 0.2f, 0.7f}; c.ball({3, 2, 1}, 130); c.ball({120, 40, 0}, 40); c.changed(); size_t n[kLevels] = {}; const V3 o{3, 2, 1};
    for (int l = 0; l < kLevels; ++l) for (auto& [a, m] : areas(c, l)) {
        n[l] += m.tri.size() / 3; check(m.normal.size() == m.pos.size(), "directions");
        for (V3 p : m.pos) { const float d = std::min((p - o).length() - 130, (p - V3{120, 40, 0}).length() - 40); if (std::fabs(d) > 0.3f * float(1 << l) && (p - o).length() > 115 && std::fabs((p - V3{120, 40, 0}).length() - 40) > 8 * float(1 << l)) { check(false, "a level is near the surface", d, l); break; } }
        for (size_t i = 0; i < m.tri.size(); i += 3) { const V3 p = m.pos[m.tri[i]], e = (m.pos[m.tri[i + 1]] - p).cross(m.pos[m.tri[i + 2]] - p); if (e.length() > 1e-3f && e.dot(m.normal[m.tri[i]]) < 0 && l < 4) { check(false, "the front side", l); break; } }
    }
    check(n[0] == c.triangles(), "level 0", double(n[0]), double(c.triangles()));
    for (int l = 1; l < kLevels; ++l) check(n[l] > n[l - 1] / 5 && n[l] < n[l - 1] / 2.5, "fewer triangles at each level", double(n[l]), double(n[l - 1]) / 4);
    // All selections show the full surface, also where the levels are different.
    std::mt19937 r(7);
    for (int turn = 0; turn < 3; ++turn) {
        std::vector<V3> t; const std::function<void(Area)> take = [&](Area a) { if (levelOf(a) && r() % 3) { for (int i = 0; i < 8; ++i) if (c.counts().count(childOf(a, i))) take(childOf(a, i)); return; } const Mesh m = c.area(a); for (uint32_t i : m.tri) t.push_back(m.pos[i]); };
        for (auto& q : Counts(c.counts())) if (levelOf(q.first) == kLevels - 1) take(q.first);
        const int open = openings(t, o, 300); check(open == 0, "no opening between different levels", open);
    }
    { Mesh m = c.mesh(); const double v = volume(m); const size_t was = m.tri.size(); thin(m, 10000000); check(m.tri.size() == was, "a small mesh does not change"); thin(m, 5000); check(m.tri.size() / 3 <= 5000 && m.tri.size() / 3 > 1500 && m.normal.size() == m.pos.size(), "fewer triangles", double(m.tri.size() / 3), 5000); close(volume(m), v, 0.02, "volume with fewer triangles"); }
    // The selection of the levels
    const auto sum = [&](const std::vector<Area>& l) { size_t s = 0; for (Area a : l) s += c.counts().at(a) >> 2 * levelOf(a); return s; };
    const auto whole = [&](const std::vector<Area>& l) { uint64_t s = 0; for (Area a : l) s += c.counts().at(a); return s == c.triangles(); };   // Each part of the surface is in one area.
    Look k; k.origin = c.origin; k.step = 1; k.eye = {3, 2, 400}; k.forward = {0, 0, -1}; k.most = 10000000;
    Choice q = choose(c.counts(), k, {}, {}); check(whole(q.areas) && sum(q.areas) == c.triangles(), "a large limit gives all triangles"); check(q.seen == c.triangles(), "all of it is in the view");
    for (size_t most : {100000, 30000, 8000}) { k.most = most; q = choose(c.counts(), k, {}, {}); check(whole(q.areas) && q.seen <= most && q.seen > most / 6, "the limit", double(q.seen), double(most)); int near = 9, away = 0; for (Area a : q.areas) { const float z = (float(placeOf(a).z) + 0.5f) * float(64 << levelOf(a)); if (z > 0) near = std::min(near, levelOf(a)); else away = std::max(away, levelOf(a)); } check(near < away, "near areas have more detail", near, away); }
    const Areas was(q.areas.begin(), q.areas.end()); k.eye.z += 1; check(choose(c.counts(), k, was, {}).areas.size() >= q.areas.size(), "a small movement keeps the detail");
    k.most = 10000000; k.eye.z = 5000; q = choose(c.counts(), k, {}, {}); check(whole(q.areas) && q.seen < c.triangles() / 8, "clay that is far away needs fewer triangles", double(q.seen));
    k.forward = {0, 0, 1}; check(choose(c.counts(), k, {}, {}).seen == 0, "behind the user"); k.forward = {}; k.most = 30000; q = choose(c.counts(), k, {}, {}); check(whole(q.areas) && q.seen <= 30000, "without a position of the user", double(q.seen));
    { const Area a = q.areas[0]; q = choose(c.counts(), k, {}, {a}); check(whole(q.areas) && std::find(q.areas.begin(), q.areas.end(), a) == q.areas.end(), "an area without triangles at its level"); }
    // While areas are not ready, others show the same place.
    Areas ready; const auto is = [&](Area a) { return ready.count(a) != 0; }; bool missing = false; check(cover(c.counts(), q.areas, is, missing).empty() && missing, "nothing is ready");
    for (auto& e : c.counts()) if (levelOf(e.first) == 4) ready.insert(e.first);
    std::vector<Area> shown = cover(c.counts(), q.areas, is, missing); check(!missing && whole(shown) && shown.size() == ready.size(), "the lowest detail first");
    for (size_t i = 0; i < q.areas.size(); ++i) { ready.insert(q.areas[i]); if (i % 5 == 0) { shown = cover(c.counts(), q.areas, is, missing); check(!missing && whole(shown), "always the full surface"); } }
    shown = cover(c.counts(), q.areas, is, missing); check(Areas(shown.begin(), shown.end()) == Areas(q.areas.begin(), q.areas.end()), "then the selected areas");
    ready.clear(); for (auto& e : c.counts()) if (levelOf(e.first) == 0) ready.insert(e.first); shown = cover(c.counts(), q.areas, is, missing); check(!missing && whole(shown), "parts replace an area that is not ready");
    // After a change, only the named areas are different.
    std::vector<std::map<Area, Mesh>> before; for (int l = 0; l < kLevels; ++l) before.push_back(areas(c, l)); const auto same = [](const Mesh& a, const Mesh& b) { return a.pos == b.pos && a.tri == b.tri; };
    const auto compare = [&](const char* what) { const Changes d = c.changed(); check(!d.all && !d.areas.empty(), what); bool good = true; for (int l = 0; l < kLevels; ++l) for (auto& q : Counts(c.counts())) if (levelOf(q.first) == l) { Mesh m = c.area(q.first); auto it = before[size_t(l)].find(q.first); if (!d.areas.count(q.first)) good &= it != before[size_t(l)].end() && same(m, it->second); before[size_t(l)][q.first] = std::move(m); } check(good, what); for (auto& [a, number] : d.counts) check((c.counts().count(a) ? c.counts().at(a) : 0) == number, "new numbers"); };
    Stroke s; c.begin(s); for (int i = 0; i < 4; ++i) { Pose p; p.at = {float(i) * 9, 2, 131}; p.radius = 12; p.strength = 1; c.move(p); compare("areas of a stroke"); } c.end();
    Clay e(4); e.step = c.step; e.origin = c.origin; e.blocks = c.blocks; bool good = true; for (int l = 0; l < kLevels; ++l) { const auto m = areas(e, l); good &= m.size() == size_t(std::count_if(c.counts().begin(), c.counts().end(), [&](auto& q) { return levelOf(q.first) == l; })); for (auto& [a, x] : m) good &= same(x, before[size_t(l)][a]); } check(good, "the same as new areas"); check(e.surfaceBlocks() == c.surfaceBlocks(), "blocks at the surface");
    // Less detail for clay that is too large for the memory
    const double v = volume(c); Stroke paint; paint.tool = Tool::Mask; stroke(c, paint, {3, 2, 130}, {3, 2, 130}, 30, 1, 1); c.changed(); c.resample(2); c.changed(); close(volume(c), v, 0.003, "two times the step"); c.undo(); c.changed(); close(volume(c), v, 1e-6, "undo of two times the step"); c.halve(); c.changed(); close(volume(c), v, 0.003, "each second value"); check(closed(c.mesh()), "each second value closed"); check(c.step == 2 && !c.canUndo() && !c.mask.empty(), "the grid and the mask"); close(double(c.triangles()), double(n[0]) / 4, 0.03, "a quarter of the triangles");
    { double w = 0; for (int i = 0; i < 2000; ++i) { const float a = float(i) * 2.39996f, z = 1 - 2 * (float(i) + 0.5f) / 2000, h = std::sqrt(1 - z * z), q = float(i % 7 - 3) * 1.9f; const V3 p{o.x + h * std::cos(a) * (130 + q), o.y + h * std::sin(a) * (130 + q), o.z + z * (130 + q)}; if (p.x < 70 && (p - V3{15, 2, 131}).length() > 50) w = std::max(w, std::fabs(double(c.touch(p)) - q)); } check(w < 0.35, "distances after that", w, 0); }
}
// The brushes that follow the surface, and the places around an axis
static double rough(const Clay& c, V3 dir, float cosine) { double lo = 1e9, hi = 0; for (V3 p : c.mesh().pos) if (p.dot(dir) > cosine * p.length()) { lo = std::min(lo, double(p.length())); hi = std::max(hi, double(p.length())); } return hi - lo; }
static void brushes() {
    Clay c(4); c.step = 1; c.ball({}, 40); const double v = volume(c); Stroke s; const V3 x{1, 0, 0}; c.changed();
    s.tool = Tool::Build; stroke(c, s, {40, 0, 0}, {40, 0, 0}, 14, 1, 30); const double r1 = largest(c); check(r1 > 41.5 && r1 < 47, "build up", r1, 43); for (int i = 0; i < 6; ++i) stroke(c, s, {float(r1) + 1, -12, 0}, {float(r1) + 1, 12, 0}, 14, 1, 30); check(largest(c) > r1 + 0.8, "a second layer", largest(c), r1); check(closed(c.mesh()), "build up closed"); c.clear(); c.ball({}, 40);
    s.reverse = true; stroke(c, s, {40, 0, 0}, {40, 0, 0}, 14, 1, 30); check(c.touch({38.5f, 0, 0}) > 0.5f && closed(c.mesh()), "carve", c.touch({38.5f, 0, 0})); c.undo(); s.reverse = false;
    c.ball({40, 0, 0}, 5); c.forget(); const double bump = volume(c), top = largest(c); s.tool = Tool::Scrape; stroke(c, s, {42, 0, 0}, {42, 0, 0}, 12, 1, 60); check(largest(c) < top - 3 && volume(c) < bump && closed(c.mesh()), "scrape", largest(c), 41); { double most = 0; const Mesh m = c.mesh(); for (V3 p : m.pos) most = std::max(most, std::fabs(double(p.x))); check(most > 37, "scrape stops at the plane", most, 39); } c.clear(); c.ball({}, 40);
    { Stroke hole; hole.reverse = true; stroke(c, hole, {41, 0, 0}, {41, 0, 0}, 5, 1, 1); c.forget(); const double less = volume(c); s.reverse = true; stroke(c, s, {40, 0, 0}, {40, 0, 0}, 14, 1, 90); check(volume(c) > less + 0.4 * (v - less) && largest(c) < 41.5 && closed(c.mesh()), "fill", volume(c) - less, v - less); stroke(c, s, {40, 0, 0}, {40, 0, 0}, 14, 1, 200); check(largest(c) < 42, "fill does not grow", largest(c), 40); } c.clear(); c.ball({}, 40); s.reverse = false;
    { c.ball({40, 0, 0}, 6); c.smoothAll(6); c.forget(); const double was = largest(c); s.tool = Tool::Smooth; s.reverse = true; stroke(c, s, {42, 0, 0}, {42, 0, 0}, 16, 1, 30); check(largest(c) > was + 0.5, "sharpen", largest(c), was); stroke(c, s, {42, 0, 0}, {42, 0, 0}, 16, 1, 600); check(largest(c) < was + 7 && closed(c.mesh()), "sharpen has a limit", largest(c), was); { const double q = volume(c); check(c.removeLoose() == 0, "sharpen keeps one piece", volume(c), q); } c.clear(); c.ball({}, 40); s.reverse = false; }
    { c.ball({40, 0, 0}, 6); c.forget(); const double all = volume(c); const auto middle = [&] { double y = 0, n = 0; const Mesh m = c.mesh(); for (V3 p : m.pos) if (p.x > 42) { y += p.y; ++n; } return n > 0 ? y / n : 0; }; s.tool = Tool::Nudge; stroke(c, s, {42, -10, 0}, {42, 14, 0}, 12, 1, 40); check(middle() > 2, "nudge", middle(), 5); close(volume(c), all, 0.01, "nudge volume"); check(closed(c.mesh()), "nudge closed"); c.clear(); c.ball({}, 40); }
    s.tool = Tool::Texture; s.grain = 8;
    for (int i = 0; i < 5; ++i) for (bool back : {false, true}) {
        s.pattern = Pattern(i); s.reverse = back; stroke(c, s, {40, 0, 0}, {40, 0, 0}, 20, 1, 100); const double one = volume(c), high = largest(c), e = rough(c, x, 0.97f); check(closed(c.mesh()), "texture closed", i); check(back ? one < v : one > v, "texture", one, v); check(back || (high > 41 && high < 40 + 8 * 0.35 + 0.5), "height of the texture", high, 42.8); check(i ? e > 1 : e < 0.5, "the pattern", e, i); c.undo();
        stroke(c, s, {40, 0, 0}, {40, 0, 0}, 20, 1, 300); close(volume(c), one, 0.002, "the texture has a limit"); c.undo();
    }
    s.reverse = false;
    // The places around an axis
    const auto turned = [](V3 p, int i, int n, V3 m) { const float a = 6.2831853f * float(i) / float(n); p = p - m; return V3{std::cos(a) * p.x - std::sin(a) * p.y, std::sin(a) * p.x + std::cos(a) * p.y, p.z} + m; };
    const V3 m{3, 2, 0}; c.clear(); c.ball(m, 40); c.forget(); const double w = volume(c);
    for (int k = 0; k < 13; ++k) for (int n : {3, 8}) for (bool mirror : {false, true}) {
        if (Tool(k) == Tool::Mask) continue;
        Stroke a; a.tool = Tool(k); a.around = n; a.axis_x = m.x; a.axis_y = m.y; a.mirror = mirror; a.mirror_x = m.x; a.grain = 8; stroke(c, a, m + V3{38, 2, 8}, m + V3{38, 11, 12}, 9, 1, 30);
        double worst = 0; const Mesh q = c.mesh(); for (size_t i = 0; i < q.pos.size(); i += 7) { worst = std::max(worst, std::fabs(double(c.touch(turned(q.pos[i], 1, n, m))))); if (mirror) worst = std::max(worst, std::fabs(double(c.touch({2 * m.x - q.pos[i].x, q.pos[i].y, q.pos[i].z})))); }
        check(worst < 0.35, "around an axis", worst, k); check(closed(q), "around an axis closed", k); check(k == 1 || k == 7 || k == 9 || k == 10 || std::fabs(volume(c) - w) > 0.5, "each tool changes the clay", volume(c), k); c.undo();
    }
    { Stroke a; a.around = 6; a.axis_x = m.x; a.axis_y = m.y; stroke(c, a, m + V3{70, 0, 0}, m + V3{70, 0, 0}, 6, 1, 1); close(volume(c) - w, 6 * 4. / 3 * kPi * 216, 0.04, "six balls"); c.undo(); a.tool = Tool::Mask; stroke(c, a, m + V3{40, 0, 0}, m + V3{40, 0, 0}, 8, 1, 1); c.invertMask(); c.clearMask(); }
    {   // Many places near the axis, and a large brush: the time
        Stroke a; a.around = 16; a.axis_x = m.x; a.axis_y = m.y; for (Tool t : {Tool::Build, Tool::Move, Tool::Inflate}) { a.tool = t; const auto at = std::chrono::steady_clock::now(); stroke(c, a, m + V3{38, 2, 8}, m + V3{38, 11, 12}, 20, 1, 20); std::printf("16 places, tool %d: %.0f ms for a movement\n", int(t), std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - at).count() / 20); c.undo(); }
    }
}
static double parts(Clay& c) { const double n = double(c.removeLoose()); if (n > 0) c.undo(); return n + 1; }
static void large() {
    const V3 z{0, 0, 1}; Clay c(4); c.step = 1; c.solid(box({-10, -10, -40}, {10, 10, 40}), Join::Add); c.forget(); const double v = volume(c); V3 lo, hi; const auto wide = [&] { c.bounds(lo, hi); return hi - lo; };
    for (int axis = 0; axis < 3; ++axis) {
        Clay q(4); q.step = 1; const V3 h = axis == 0 ? V3{40, 10, 10} : axis == 1 ? V3{10, 40, 10} : V3{10, 10, 40}; q.solid(box(h * -1.f, h), Join::Add); const auto size = [&] { q.bounds(lo, hi); return hi - lo; }; const auto along = [&](V3 p) { return axis == 0 ? p.x : axis == 1 ? p.y : p.z; };
        q.deform(Deform::Stretch, axis, 1.5f); close(volume(q), v * 1.5, 0.01, "stretch"); close(along(size()), 120, 0.02, "stretch length"); check(closed(q.mesh()), "stretch closed"); q.undo(); close(volume(q), v, 1e-6, "one step");
        q.deform(Deform::Stretch, axis, 0.3f); close(volume(q), v * 0.3, 0.03, "a shorter body"); q.undo();
        q.deform(Deform::Taper, axis, 0.5f); close(volume(q), v * (1 + 0.5 + 0.25) / 3, 0.015, "taper"); check(closed(q.mesh()), "taper closed"); q.undo();
        q.deform(Deform::Twist, axis, 90); close(volume(q), v, 0.015, "twist all"); check(closed(q.mesh()), "twist all closed"); close(along(size()), 80, 0.02, "twist all length"); q.undo();
        for (float a : {90.f, -90.f, 300.f}) { q.deform(Deform::Bend, axis, a); close(volume(q), v, 0.02, "bend"); check(closed(q.mesh()) && parts(q) == 1, "bend closed"); q.undo(); }
        bool bad = false; try { q.deform(Deform::Bend, axis, 350); q.deform(Deform::Bend, axis, 340); } catch (const Error&) { bad = true; } check(bad, "too much bending"); while (q.canUndo()) q.undo();
    }
    c.deform(Deform::Bend, 2, 90); const V3 bent = wide(); check(bent.z > 84 && bent.z < 88 && hi.x > 20, "the size after the bending", hi.z - lo.z, hi.x); { double e = 0; for (int i = 0; i < 300; ++i) { const float a = (float(i) / 299 - 0.5f) * 1.2f, r = 80 / 1.5708f; for (int k = -3; k <= 3; ++k) { const V3 p{r - (r + 10 + k) * std::cos(a), 0, (r + 10 + k) * std::sin(a)}; e = std::max(e, std::fabs(double(c.touch(p)) - k)); } } check(e < 0.5, "distances after the bending", e); } c.undo();
    // The mask and the openings go with the clay.
    Stroke paint; paint.tool = Tool::Mask; stroke(c, paint, {0, 0, -40}, {0, 0, -12}, 30, 1, 8); const double dark = double(c.mask.size()); c.deform(Deform::Stretch, 2, 1.5f); check(c.mask.size() > dark, "the mask after stretch", double(c.mask.size()), dark); c.undo();
    // Pose: the lower part has the mask.
    const auto fixed = [&](const Mesh& m) { double e = 0; for (V3 p : m.pos) if (p.z < -12) e = std::max(e, std::fabs(double(c.touch(p)))); return e; }; const Mesh was = c.mesh(); const double exact = fixed(was);
    check(c.freePart().tri.size() > 1000 && c.freePart().tri.size() < was.tri.size() * 0.7, "the free part", double(c.freePart().tri.size()), double(was.tri.size()));
    c.pose(M3(), {0, 0, 25}); check(fixed(was) < exact + 0.02, "the protected part stays", fixed(was)); close(wide().z, 105, 0.02, "pose: pull"); check(closed(c.mesh()) && parts(c) == 1, "pose closed"); close(c.touch({0, 0, 62}), -3, 0.2, "the distance below the new top"); c.undo();
    const float s = std::sqrt(0.5f); const M3 tilt{{s, 0, -s}, {0, 1, 0}, {s, 0, s}}; c.pose(tilt, {}); check(hi.x - lo.x > 0 && wide().x > 35, "pose: turn", hi.x - lo.x); check(fixed(was) < exact + 0.02, "the protected part stays after a turn", fixed(was)); check(closed(c.mesh()) && parts(c) == 1, "pose: turn closed"); close(volume(c), v, 0.06, "pose: turn volume"); c.undo(); close(volume(c), v, 1e-6, "pose is one step");
    c.pose(M3(), {0, 0, -25}); check(closed(c.mesh()) && parts(c) == 1, "parts that overlap"); check(c.touch({0, 0, -5}) < -3 && volume(c) < v * 0.9, "no empty space where parts overlap", c.touch({0, 0, -5}), volume(c)); c.undo();
    { const M3 half{{-1, 0, 0}, {0, 1, 0}, {0, 0, -1}}; c.pose(half, {0, 0, 50}); check(closed(c.mesh()), "half a turn"); c.undo(); }
    c.clearMask(); { bool bad = false; try { c.pose(M3(), {0, 0, 5}); } catch (const Error&) { bad = true; } check(bad, "pose without a mask"); }
    // Divide
    Clay o(4); c.forget(); c.divide({0, 0, 10}, {0, 0, 1}, o); close(volume(c), v * 5 / 8, 0.01, "divide: first part"); close(volume(c) + volume(o), v, 0.005, "divide: two parts"); check(closed(o.mesh()) && o.triangles() > 0, "divide closed"); o.bounds(lo, hi); close(lo.z, 10, 0.05, "divide: position"); c.undo(); close(volume(c), v, 1e-6, "divide is one step"); { bool bad = false; try { c.divide({0, 0, 90}, {0, 0, 1}, o); } catch (const Error&) { bad = true; } check(bad && !c.canUndo(), "divide without a contact"); }
    // Shell
    Clay b(4); b.step = 0.5f; b.ball({}, 20); stroke(b, paint, {0, 0, 20}, {0, 0, 20}, 15, 1, 1); b.shell(2, o); check(closed(o.mesh()) && parts(o) == 1, "shell closed"); { const double cap = volume(o); o.bounds(lo, hi); close(hi.z, 22, 0.015, "height of the shell"); close(hi.x - lo.x, 2 * 13.5, 0.15, "width of the shell"); check(cap > 900 && cap < 1900, "shell volume", cap, 1300); check(o.touch({0, 0, 20.5f}) < -0.3f && o.touch({0, 0, 19.5f}) > 0.3f, "the shell is on the surface", o.touch({0, 0, 19.5f})); } { bool bad = false; try { b.shell(0.5f, o); } catch (const Error&) { bad = true; } check(bad, "shell too thin"); }
    // The mask: smaller, softer
    const auto at = [&](V3 p) { const V3 g = b.grid(p); const int x = int(std::lround(g.x)), y = int(std::lround(g.y)), e = int(std::lround(g.z)); const auto i = b.mask.find(keyOf(x >> 4, y >> 4, e >> 4)); return i == b.mask.end() ? 0 : int(i->second->v[(e & 15) * 256 + (y & 15) * 16 + (x & 15)]); };
    const auto on = [](float a) { return V3{20 * std::sin(a), 0, 20 * std::cos(a)}; }; const auto width = [&] { int n = 0; for (float a = 0; a < 1.5f; a += 0.01f) n += at(on(a)) > 128; return n; }; const auto soft = [&] { int n = 0; for (float a = 0; a < 1.5f; a += 0.01f) n += at(on(a)) > 20 && at(on(a)) < 235; return n; };
    const int w = width(), e = soft(); b.growMask(-4); check(width() < w - 6 && at({0, 0, 20}) == 255, "smaller mask", width(), w); b.undo(); b.growMask(4); b.growMask(-4); check(std::abs(width() - w) < 5, "larger, then smaller", width(), w); b.undo(); b.undo(); b.softMask(30); check(soft() > e * 1.3 && std::abs(width() - w) < 12, "softer mask", soft(), e); b.undo(); check(width() == w, "undo of the mask");
}
// The limit of the memory acts during a stroke, and the stroke continues.
static void memory() {
    Clay c(4); c.step = 1; c.ball({}, 60); c.changed(); const size_t most = c.surfaceBlocks() + 40; int calls = 0; bool coarser = false; Stroke s; c.begin(s); size_t top = 0;
    for (int i = 0; i < 40; ++i) { Pose p; p.at = {60 + float(i) * 8, 0, 0}; p.radius = 20; c.move(p); top = std::max(top, c.surfaceBlocks()); if (c.fit(most, [&] { ++calls; })) { coarser = true; check(c.drawing() && c.step == 2 && !c.canUndo(), "the stroke continues"); } }
    c.end(); c.changed(); check(coarser && calls == 1 && top < most + 60, "the limit acts during the stroke", double(top), double(most)); check(c.canUndo(), "undo after the change"); check(closed(c.mesh()), "closed after the change"); V3 lo, hi; c.bounds(lo, hi); close(hi.x, 392, 0.02, "the full length of the stroke"); check(!c.fit(1000000, [&] { ++calls; }) && calls == 1, "no change below the limit");
    // The same stroke at once, or with a new shape in its middle, gives almost the same clay and one step.
    Clay a(4); a.step = 0.25f; a.ball({}, 20); a.changed(); const size_t before = a.surfaceBlocks(); const double v = volume(a); a.begin(s); for (int i = 0; i < 400; ++i) { Pose p; p.at = {float(i % 20) * 15, float(i / 20) * 15, 0}; p.radius = 8; a.move(p); } a.end(); a.changed(); check(a.surfaceBlocks() > before + kMostTool, "a long stroke", double(a.surfaceBlocks()));
    check(closed(a.mesh()), "a long stroke closed"); a.undo(); a.changed(); close(volume(a), v, 1e-6, "one step for a long stroke");
}
// The same work as for the display: new triangles for the areas with all details
static void surface(Clay& c) { const Changes d = c.changed(); if (d.all) { for (auto& q : Counts(c.counts())) if (!levelOf(q.first)) c.area(q.first); } else for (Area a : d.areas) if (!levelOf(a) && c.counts().count(a)) c.area(a); }
static void bench() {
    { Clay c(1); c.step = 0.5f; c.ball({}, 50); Stroke s; s.tool = Tool::Mask; stroke(c, s, {50, 0, 0}, {50, 0, 0}, 12, 1, 1); for (Tool k : {Tool::Mask, Tool::Clay, Tool::Inflate, Tool::Move}) { s.tool = k; c.begin(s); double sum = 0; for (int i = 0; i < 36; ++i) { Pose p; const float a = i * 0.02f; p.at = {51 * std::cos(a), 51 * std::sin(a), 0}; p.radius = 8; p.strength = 1.f / 72; const auto t = std::chrono::steady_clock::now(); c.move(p); surface(c); sum += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(); } c.end(); c.undo(); surface(c); std::printf("with a mask, brush 16 steps, tool %d: %.1f ms\n", int(k), sum / 36); } }
    for (float step : {0.8f, 0.4f}) for (float w : {2.f, 8.f}) { Clay c(1); c.step = step; c.ball({}, 50); c.setHollow({w, {}}); const auto t = std::chrono::steady_clock::now(); const Inside i = c.inside(); std::printf("hollow, step %.1f, wall %.0f: %.0f ms, %zu triangles\n", step, w, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(), i.mesh.tri.size() / 3); }
    { Clay c(1); c.step = 0.4f; c.ball({0, 0, 20}, 40); std::atomic<bool> stop{false}; std::atomic<float> q{0}; const Mesh m = c.mesh(); Clay d(1); d.step = 0.1f; d.solid(box({-20, -20, 0}, {20, 20, 20}), Join::Add);
      const auto t = std::chrono::steady_clock::now(); combine({{1, true, Join::Add, false, d.mesh()}, {2, false, Join::Cut, false, m}}, stop, q); std::printf("combine %zu and %zu triangles: %.0f ms\n", d.triangles(), m.tri.size() / 3, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count()); }
    using T = std::chrono::steady_clock; const auto ms = [](T::time_point a) { return std::chrono::duration<double, std::milli>(T::now() - a).count(); };
    for (int threads : {1, 3}) for (float step : {0.8f, 0.5f}) {
        Clay c(threads); c.step = step; auto t = T::now(); c.ball({}, 50); const double make = ms(t); t = T::now(); surface(c); std::printf("%d threads, step %.1f: ball %.0f ms, surface %.0f ms, %zu triangles, %zu blocks\n", threads, step, make, ms(t), c.triangles(), c.blocks.size());
        for (float r : {8.f, 16.f}) {
            const char* names[] = {"Clay", "Smooth", "Inflate", "Move", "Flatten", "Crease", "Pinch", "Twist"};
            std::printf("  brush %2.0f steps:", double(r / step));
            for (int k = 0; k < 8; ++k) {
                Stroke s; s.tool = Tool(k); c.begin(s); std::vector<double> all; double mesh = 0;
                for (int i = 0; i < 36; ++i) { Pose p; const float a = i * 0.02f; p.at = {51 * std::cos(a), 51 * std::sin(a), 0}; p.radius = r; p.strength = 1.f / 72; t = T::now(); c.move(p); const auto u = T::now(); surface(c); mesh += ms(u); all.push_back(ms(t)); }
                t = T::now(); c.end(); const double e = ms(t); c.undo(); surface(c); double sum = 0; for (double x : all) sum += x; std::printf(" %s %.1f (surface %.1f, max %.1f, end %.0f)", names[k], sum / 36, mesh / 36, *std::max_element(all.begin(), all.end()), e);
            }
            std::printf("\n");
        }
        t = T::now(); const size_t n = c.save().size(); std::printf("  save %.0f ms, %.1f MB", ms(t), n / 1e6); t = T::now(); c.resample(step * 0.7f); std::printf(", finer %.0f ms\n", ms(t));
    }
}
static void paints() {
    const Rgba red{220, 30, 40, 255}, blue{20, 60, 230, 255};
    const auto is = [](const Clay& c, V3 p, const Rgba& want, const char* what) { const Rgba g = c.colorAt(p); const int e = want[3] ? std::abs(g[0] - want[0]) + std::abs(g[1] - want[1]) + std::abs(g[2] - want[2]) + std::abs(g[3] - want[3]) : g[3]; check(e < 14, what, e); };
    const auto at = [](const Clay& c, V3 to) { V3 p, n; return c.ray(to * 3, to * (-1 / to.length()), p, n) ? p : V3{1e6f, 0, 0}; };   // The surface in this direction
    Clay c(3); c.step = 1; c.ball({}, 40); check(c.format() == 1, "no paint: the old format"); const std::vector<uint8_t> was = c.save(); const double v = volume(c);
    Stroke s; s.tool = Tool::Paint; s.ink = red; stroke(c, s, {40, 0, 0}, {40, 0, 0}, 14, 1, 30);
    is(c, {40, 0, 0}, red, "paint"); is(c, {0, 40, 0}, {}, "no paint beside it"); is(c, {-40, 0, 0}, {}, "no paint on the other side"); close(volume(c), v, 1e-9, "paint does not change the surface"); check(c.format() == 4, "format with paint");
    bool shown = false; for (auto& q : areas(c)) for (const Rgba& t : q.second.tint) shown |= t[3] > 250 && t[0] > 210; check(shown, "the display has the paint"); shown = false; for (auto& q : areas(c, 2)) for (const Rgba& t : q.second.tint) shown |= t[3] > 250 && t[0] > 210; check(shown, "a coarse level has the paint");
    { const std::vector<uint8_t> d = c.save(); Clay e(2); e.load(d.data(), d.size()); is(e, {40, 0, 0}, red, "paint in the file"); check(e.tints.size() == c.tints.size(), "the file has all paint");
      c.undo(); check(c.tints.empty() && c.save() == was, "undo of paint"); c.redo(); is(c, {40, 0, 0}, red, "redo of paint");
      std::vector<std::vector<uint8_t>> parts; c.saveParts([](const auto& q) { return q; }, [&](const auto& q) { parts.push_back(q); }); size_t i = 0; e.load([&](std::vector<uint8_t>& o) { if (i == parts.size()) return false; o = parts[i++]; return true; }); is(e, {40, 0, 0}, red, "paint in the parts of a file"); }
    s.reverse = true; stroke(c, s, {40, 0, 0}, {40, 0, 0}, 20, 1, 3); check(c.tints.empty(), "remove paint"); c.undo(); s.reverse = false;
    // The paint follows the surface
    for (Tool t : {Tool::Inflate, Tool::Build, Tool::Smooth, Tool::Flatten, Tool::Crease, Tool::Pinch, Tool::Scrape, Tool::Texture}) for (bool back : {false, true}) { Stroke q; q.tool = t; q.reverse = back; q.grain = 5; stroke(c, q, {40, 0, 0}, {40, 0, 0}, 9, 1, 60); is(c, at(c, {40, 0, 0}), red, "paint after a brush"); is(c, {0, 40, 0}, {}, "no new paint"); c.undo(); }
    { Stroke q; q.tool = Tool::Move; stroke(c, q, {40, 0, 0}, {75, 0, 0}, 18, 1, 40); is(c, at(c, {70, 0, 0}), red, "paint after a move"); c.undo(); q.tool = Tool::Nudge; stroke(c, q, {40, 0, 0}, {37, 15, 0}, 10, 1, 40); check(c.colorAt(at(c, {37, 15, 0}))[3] > 100, "nudge takes the paint with it", c.colorAt(at(c, {37, 15, 0}))[3]); c.undo(); }
    // New clay
    { Stroke q; q.ink = blue; stroke(c, q, {42, 0, 0}, {80, 0, 0}, 8, 1, 20); is(c, {70, 8, 0}, blue, "new clay with a color"); is(c, {39.2f, 0, 12}, c.colorAt({39.2f, 0, -12}), "the old paint stays"); c.undo(); q.ink = {}; stroke(c, q, {42, 0, 0}, {80, 0, 0}, 8, 1, 20); is(c, {70, 8, 0}, {}, "new clay without a color"); c.undo();
      q.reverse = true; stroke(c, q, {44, 0, 0}, {30, 0, 0}, 8, 1, 20); is(c, {22, 0, 0}, {}, "a deep cut has no paint"); c.undo(); c.ink = blue; c.solid(box({30, -5, -5}, {60, 5, 5}), Join::Add); is(c, {60, 0, 0}, blue, "a solid with a color"); is(c, {0, 40, 0}, {}, "only the solid has the color"); c.undo(); c.ink = {}; c.solid(box({30, -5, -5}, {60, 5, 5}), Join::Cut); is(c, {30, 0, 0}, {}, "the wall of a cut"); c.undo(); }
    // The full clay
    c.resample(0.6f); is(c, {40, 0, 0}, red, "finer clay"); is(c, {0, 40, 0}, {}, "finer clay without paint"); c.undo(); c.resample(2); is(c, {40, 0, 0}, red, "less fine clay"); c.undo();
    c.place({{0, 1, 0}, {-1, 0, 0}, {0, 0, 1}}, {5, 0, 0}, 1); is(c, {5, 40, 0}, red, "turn"); c.undo(); c.deform(Deform::Stretch, 0, 1.5f); is(c, at(c, {60, 0, 0}), red, "stretch"); c.undo(); c.smoothAll(6); is(c, at(c, {40, 0, 0}), red, "smooth all"); c.undo();
    { Stroke m; m.tool = Tool::Mask; stroke(c, m, {-40, 0, 0}, {-40, 0, 0}, 40, 1, 2); c.pose({}, {30, 0, 0}); is(c, at(c, {70, 0, 0}), red, "pose"); c.undo(); c.paintAll(blue); is(c, {40, 0, 0}, blue, "paint all"); is(c, {0, 40, 0}, blue, "paint all, side"); is(c, {-40, 0, 0}, {}, "the mask protects its color"); c.undo(); c.clearMask(); }
    { Clay o(2); c.divide({20, 0, 0}, {1, 0, 0}, o); is(o, {40, 0, 0}, red, "the other part keeps its paint"); is(o, {20, 0, 0}, {}, "the plane has no paint"); c.undo(); }
    c.paintAll(blue); stroke(c, s, {40, 0, 0}, {40, 0, 0}, 14, 1, 3); { Stroke q; q.tool = Tool::Blend; const V3 edge = at(c, {37.5f, 11.2f, 0}); stroke(c, q, edge, edge, 10, 1, 200); const Rgba g = c.colorAt(edge); check(g[0] > 45 && g[2] > 70 && g[3] > 240, "soften colors", g[0], g[2]); }
    { Clay m(2); m.step = 1; m.ball({}, 40); Stroke q; q.tool = Tool::Paint; q.ink = red; q.mirror = true; q.around = 3; stroke(m, q, {38, 8, 0}, {38, 8, 0}, 8, 1, 2); is(m, at(m, {-38, 8, 0}), red, "paint with a mirror"); is(m, at(m, {-19 - 6.928f, 32.909f - 4, 0}), red, "paint around an axis"); }
    // The final combination
    std::atomic<bool> stop{false}; std::atomic<float> progress{0}; Clay k(2); k.step = 0.5f; k.ball({0, 0, 20}, 12); k.paintAll(red); Mesh m = k.mesh(); m.tint = k.colors(m.pos); mixTint(m, blue);
    for (Join how : {Join::Add, Join::Cut, Join::Common}) {
        Combination r = combine({{1, true, Join::Add, false, boxMesh({-20, -20, 0}, {20, 20, 20})}, {2, true, Join::Add, false, boxMesh({50, 0, 0}, {60, 10, 10})}, {7, false, how, false, m}}, stop, progress); const Mesh& o = r.objects[0].mesh; check(closed(o), "combination with paint closed");
        check(o.tint.empty() == (how == Join::Cut), "a cut has the color of the solid"); if (o.tint.empty()) continue;
        bool good = true; for (size_t t = 0; t < o.bare.size(); ++t) { const V3 p = (o.pos[o.tri[3 * t]] + o.pos[o.tri[3 * t + 1]] + o.pos[o.tri[3 * t + 2]]) * (1.f / 3); const bool clay = std::fabs((p - V3{0, 0, 20}).length() - 12) < 0.3f && std::fabs(p.z - 20) > 0.01f; good &= clay == !o.bare[t] && (!clay || (o.tint[o.tri[3 * t]][0] > 210 && o.tint[o.tri[3 * t]][3] == 255)); } check(good, "only the clay has paint");
        writePly(o, "/tmp/clay_paint.ply"); const Mesh q = readPly("/tmp/clay_paint.ply"); check(q.bare == o.bare && q.tint.size() == o.tint.size() && q.tint[q.tri[0]][0] == o.tint[q.tri[0]][0], "colors in the file"); std::remove("/tmp/clay_paint.ply");
    }
}
static void combinations() {
    std::atomic<bool> stop{false}; std::atomic<float> progress{0};
    Clay c(4); c.step = 0.5f; c.ball({0, 0, 20}, 12); const double ball = 4. / 3 * kPi * 1728, half = ball / 2, cube = 40 * 40 * 20;
    const Part solid{1, true, Join::Add, false, boxMesh({-20, -20, 0}, {20, 20, 20})}, away{2, true, Join::Add, false, boxMesh({50, 0, 0}, {60, 10, 10})};
    const auto run = [&](Join how, bool separate) { return combine({solid, away, {7, false, how, separate, c.mesh()}}, stop, progress); };
    Combination r = run(Join::Add, false); check(r.objects.size() == 2 && r.unused.empty(), "join objects", double(r.objects.size()), 2);
    const Mesh& j = r.objects[0].mesh; check(closed(j), "join closed"); close(volume(j), cube + half, 0.002, "join volume"); check(r.objects[0].changed && r.objects[0].parts == std::vector<int>({1, 7}) && !r.objects[1].changed, "join parts");
    int corners = 0; for (V3 p : j.pos) corners += std::fabs(p.x) == 20 && std::fabs(p.y) == 20 && (p.z == 0 || p.z == 20); check(corners == 8, "the corners of the solid are exact", corners, 8);
    r = run(Join::Cut, false); close(volume(r.objects[0].mesh), cube - half, 0.002, "cut volume"); check(closed(r.objects[0].mesh), "cut closed"); check(!r.objects[1].changed, "cut only the solid that it touches");
    r = run(Join::Common, false); close(volume(r.objects[0].mesh), half, 0.005, "common volume");
    float top = -1e9f; for (V3 p : r.objects[0].mesh.pos) top = std::max(top, p.z); check(top == 20, "the face of the solid is exact", top, 20);
    r = run(Join::Add, true); check(r.objects.size() == 3 && !r.objects[2].changed, "separate");
    Part far{7, false, Join::Cut, false, boxMesh({0, 0, 90}, {5, 5, 95})}; r = combine({solid, far}, stop, progress); check(r.unused == std::vector<int>{7} && r.objects.size() == 1 && !r.objects[0].changed, "clay that touches no solid");
    r = combine({solid, {8, true, Join::Add, false, boxMesh({30, -5, 5}, {40, 5, 15})}, {9, false, Join::Add, false, boxMesh({10, -2, 8}, {35, 2, 12})}}, stop, progress); check(r.objects.size() == 1 && r.objects[0].parts == std::vector<int>({1, 8, 9}), "clay joins two solids"); close(volume(r.objects[0].mesh), cube + 1000 + 10 * 4 * 4, 1e-4, "volume of two solids");
    Mesh open = solid.mesh; open.tri.resize(open.tri.size() - 3); bool bad = false; try { combine({{1, true, Join::Add, false, open}, far}, stop, progress); } catch (const Error&) { bad = true; } check(bad, "open solid");
    stop = true; bad = false; try { run(Join::Add, false); } catch (const Error&) { bad = true; } stop = false; check(bad, "stop the combination");
    // Clay with a complicated surface
    std::mt19937 g(5); std::uniform_real_distribution<float> u(-1, 1); Stroke s;
    for (int i = 0; i < 40; ++i) { s.tool = Tool(i % 8); s.reverse = i % 3 == 0; const V3 a{u(g) * 14, u(g) * 14, 20 + u(g) * 14}; stroke(c, s, a, a + V3{u(g), u(g), u(g)} * 8, 2 + std::fabs(u(g)) * 4, 1, 12); }
    c.cut({0, 0, 24}, {0, 0, 1}); const double v = volume(c); r = run(Join::Cut, false); const double less = volume(r.objects[0].mesh); r = run(Join::Common, false); const double in = volume(r.objects[0].mesh); r = run(Join::Add, false);
    close(less + in, cube, 1e-4, "cut and common"); close(volume(r.objects[0].mesh), cube + v - in, 1e-4, "join and common"); check(closed(r.objects[0].mesh), "complicated join closed");
    writePly(r.objects[0].mesh, "/tmp/clay_test.ply"); const Mesh back = readPly("/tmp/clay_test.ply"); close(volume(back), volume(r.objects[0].mesh), 1e-6, "file with triangles"); std::remove("/tmp/clay_test.ply");
    Mesh n = boxMesh({0, 0, 0}, {1, 1, 1}); sharpNormals(n, 40); check(std::fabs(std::fabs(n.normal[0].z) - 1) < 1e-6, "sharp normals");
}
int main(int n, char** a) {
    if (n > 1 && !std::strcmp(a[1], "bench")) { bench(); return 0; }
    if (n > 1 && !std::strcmp(a[1], "paint")) { paints(); std::printf("%d checks, %d faults\n", checks, failed); return failed != 0; }
    shapes(); position(); strokes(); limits(); distances(); files(); hollows(); masks(); levels(); brushes(); large(); memory(); paints(); combinations();
    std::printf("%d checks, %d faults\n", checks, failed);
    return failed != 0;
}
