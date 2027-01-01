// SPDX-License-Identifier: LGPL-2.1-or-later
// Tests of the photo library. The tests calculate photos of known scenes, and compare the measurements with the scene.
// Use: photo_tests [name of a test]. photo_tests read <file.ppm> shows what the library finds in a picture. photo_tests bench measures the time.
// photo_tests sweep 0 50 tries 50 random rulers.
#include "../src/photo.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <random>
#include <string>
#include <thread>
using namespace occuphoto;
static int failed = 0, checks = 0;
static void check(bool ok, const std::string& what) { ++checks; if (!ok) { ++failed; printf("FAILURE: %s\n", what.c_str()); } }
static std::string num(double v) { char b[40]; snprintf(b, sizeof b, "%.4g", v); return b; }
static void near(double v, double want, double tol, const std::string& what) { check(std::fabs(v - want) <= tol, what + ": " + num(v) + ", not " + num(want)); }
using Scene = std::function<double(P2)>;   // The brightness of a position on the plane in mm. Y points down.

// A camera at "at" above the plane looks at "look". turn: around its own axis
struct Shot { int w = 1600, h = 1200; double focal = 1300; std::array<double, 3> at{150, 100, 400}; P2 look{150, 100}; double turn = 0, blur = 0.7, noise = 2; };
static Matrix matrixOf(const Shot& s) {
    using V = std::array<double, 3>; const auto dot3 = [](V a, V b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
    const auto norm = [&](V a) { const double l = std::sqrt(dot3(a, a)); return V{a[0] / l, a[1] / l, a[2] / l}; }; const auto x3 = [](V a, V b) { return V{a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; };
    const V c{s.at[0], s.at[1], -s.at[2]}, z = norm({s.look.x - c[0], s.look.y - c[1], -c[2]}), y0{-std::sin(s.turn), std::cos(s.turn), 0}; const V x = norm(x3(y0, z)), y = x3(z, x);
    Matrix m; const V r[3] = {x, y, z}; double e[3][3]; for (int i = 0; i < 3; ++i) { e[i][0] = r[i][0]; e[i][1] = r[i][1]; e[i][2] = -dot3(r[i], c); }
    for (size_t j = 0; j < 3; ++j) { m.m[j] = s.focal * e[0][j] + s.w * 0.5 * e[2][j]; m.m[3 + j] = s.focal * e[1][j] + s.h * 0.5 * e[2][j]; m.m[6 + j] = e[2][j]; }
    return m;
}
static Photo take(const Scene& f, const Matrix& m, const Shot& s, unsigned seed = 1) {
    const Matrix back = inverse(m); Gray g{s.w, s.h, std::vector<float>(size_t(s.w) * size_t(s.h))}; 
    std::vector<std::thread> team; const int many = 4;
    for (int t = 0; t < many; ++t) team.emplace_back([&, t] { for (int y = t; y < s.h; y += many) for (int x = 0; x < s.w; ++x) {
        double v = 0, lo = 1e9, hi = -1e9; int n = 3;
        for (;; n = 6) { v = 0; for (int j = 0; j < n; ++j) for (int i = 0; i < n; ++i) { const double q = f(back({x + (i + 0.5) / n, y + (j + 0.5) / n})); v += q; lo = std::min(lo, q); hi = std::max(hi, q); } if (n == 6 || hi - lo < 8) break; }   // More rays at an edge
        g.v[size_t(y) * size_t(s.w) + size_t(x)] = float(v / (n * n));
    } });
    for (auto& t : team) t.join();
    if (s.blur > 0) g = blur(g, s.blur);
    Photo p{s.w, s.h, std::vector<uint8_t>(g.v.size() * 4, 255)}; std::mt19937 r(seed); std::normal_distribution<double> d(0, std::max(s.noise, 1e-9));
    for (size_t i = 0; i < g.v.size(); ++i) { const uint8_t v = uint8_t(std::clamp(double(g.v[i]) + d(r) + 0.5, 0.0, 255.0)); for (size_t k = 0; k < 3; ++k) p.rgba[i * 4 + k] = v; }
    return p;
}
// A ruler with its marks at the upper side. o: the first mark. turn: radians. Gives -1 outside of the ruler.
struct RulerScene { P2 o; double turn = 0; double step = 1; int count = 150; bool inch = false; double thick = 0.18, body = 220, mark = 30, wide = 25; };
static double rulerAt(const RulerScene& r, P2 p) {
    const P2 d{std::cos(r.turn), std::sin(r.turn)}, q = p - r.o; const double x = dot(q, d), y = cross(d, q); if (x < -5 || y < 0 || y > r.wide || x > r.step * r.count + 5) return -1;
    const int n = int(std::lround(x / r.step)); if (n < 0 || n > r.count) return r.body;
    double l; if (r.inch) l = n % 16 == 0 ? 10 : n % 8 == 0 ? 8 : n % 4 == 0 ? 6.5 : n % 2 == 0 ? 5 : 3.5; else l = n % 10 == 0 ? 7 : n % 5 == 0 ? 5.2 : 3.5;
    if (y < l && std::fabs(x - n * r.step) < r.thick * 0.5) return r.mark;
    const int big = r.inch ? 16 : 10, near = int(std::lround(x / (r.step * big))); const double u = x - near * r.step * big;   // A block in place of the number
    if (std::fabs(u) < 1.6 && y > l + (n % big ? 4.5 : 1.0) && y < 12 && y > 8.2 && (int(y * 2) + int((u + 9) * 1.5)) % 3) return r.mark;
    return r.body;
}
static Scene withRuler(const RulerScene& r, Scene under) { return [=](P2 p) { const double v = rulerAt(r, p); return v >= 0 ? v : under(p); }; }

static void testRuler() {
    const Scene wood = [](P2 p) { return 120 + 12 * std::sin(p.y * 0.8 + 2 * std::sin(p.x * 0.02)) + 5 * std::sin(p.y * 3.1); };
    struct Case { const char* name; RulerScene r; Shot s; double step; };
    std::vector<Case> cases;
    { Case c{"mm, straight above", {{80, 60}, 0}, {}, 1}; cases.push_back(c); }
    { Case c{"mm, turned", {{90, 30}, 0.7}, {}, 1}; cases.push_back(c); }
    { Case c{"mm, turned 100 degrees", {{170, 20}, 1.8}, {}, 1}; c.r.count = 130; cases.push_back(c); }
    { Case c{"inch", {{80, 60}, -0.2, 25.4 / 16, 96, true}, {}, 25.4 / 16}; cases.push_back(c); }
    { Case c{"light marks on a dark ruler", {{80, 60}, 0.1}, {}, 1}; c.r.body = 40; c.r.mark = 210; cases.push_back(c); }
    { Case c{"from an angle", {{80, 90}, 0.15}, {}, 1}; c.s.at = {230, 300, 330}; cases.push_back(c); }
    { Case c{"from an angle along the ruler", {{80, 90}, 0.0}, {}, 1}; c.s.at = {330, 110, 330}; cases.push_back(c); }
    { Case c{"far away", {{50, 60}, 0.3, 1, 200}, {}, 1}; c.s.at = {150, 100, 400}; c.s.focal = 1900; c.s.w = 2048; c.s.h = 1536; cases.push_back(c); }
    { Case c{"near", {{130, 90}, 0.3, 1, 40}, {}, 1}; c.s.at = {150, 100, 90}; cases.push_back(c); }
    { Case c{"noise", {{80, 60}, 0.05}, {}, 1}; c.s.noise = 12; cases.push_back(c); }
    { Case c{"not sharp", {{80, 60}, 0.05}, {}, 1}; c.s.blur = 1.3; c.s.at[2] = 330; cases.push_back(c); }
    unsigned seed = 1; if (const char* k = getenv("CASE")) cases = {cases[size_t(atoi(k))]};
    for (const Case& c : cases) {
        const Matrix m = matrixOf(c.s); const auto r = rulers(gray(take(withRuler(c.r, wood), m, c.s, seed++))); const std::string n = std::string("ruler, ") + c.name;
        check(!r.empty(), n + ": found"); if (r.empty()) continue;
        const Matrix back = inverse(m); const P2 a = back(r[0].a), b = back(r[0].b); const double mm = length(b - a);
        near(mm / (r[0].count * c.r.step), 1, 0.003, n + ": length of " + std::to_string(r[0].count) + " spaces"); near(r[0].step, c.step, 1e-6, n + ": step (sure " + num(r[0].sure) + ")");
        check(r[0].count > c.r.count * 0.6, n + ": only " + std::to_string(r[0].count) + " spaces of " + std::to_string(c.r.count)); check(r[0].sure > 0.4, n + ": sure " + num(r[0].sure));
    }
    // No ruler
    const Scene plain = [&](P2 p) { return length(p - P2{150, 100}) < 40 ? 230 : wood(p); }; Shot s; for (const auto& r : rulers(gray(take(plain, matrixOf(s), s)))) check(r.sure < 0.3, "no ruler in the picture: sure " + num(r.sure));
}
static const Curve* like(const std::vector<Curve>& c, Curve::Type t, P2 at, double tol) { const Curve* b = nullptr; double l = tol; for (auto& k : c) if (k.type == t) { const double d = length((t == Curve::Circle ? k.center : k.middle()) - at); if (d < l) { l = d; b = &k; } } return b; }
static void testEdges() {
    // A plate with round corners (radius 15), a hole (radius 12), and a triangle
    const double r = 15; const P2 lo{70, 50}, hi{230, 150};
    const Scene f = [=](P2 p) {
        const P2 q{std::max({lo.x + r - p.x, p.x - hi.x + r, 0.0}), std::max({lo.y + r - p.y, p.y - hi.y + r, 0.0})}; bool in = length(q) < r && p.x > lo.x && p.x < hi.x && p.y > lo.y && p.y < hi.y;
        if (length(p - P2{110, 100}) < 12) in = false;
        if (p.x > 160 && p.y < 120 && p.y > 80 && p.x - 160 < (p.y - 80)) in = false;
        return in ? 200.0 : 60.0; };
    for (double noise : {1.0, 8.0}) {
        Shot s; s.noise = noise; const Matrix m = matrixOf(s); const double k = s.focal / s.at[2]; const auto c = edges(gray(take(f, m, s))); const std::string n = "edges with noise " + num(noise) + ", ";
        check(c.size() == 12, n + "number of curves: " + std::to_string(c.size()));
        const Curve* hole = like(c, Curve::Circle, m({110, 100}), 2); check(hole, n + "hole"); if (hole) { near(hole->radius, 12 * k, 0.15, n + "radius"); near(length(hole->center - m({110, 100})), 0, 0.1, n + "centre"); }
        for (P2 q : {P2{85, 65}, P2{215, 65}, P2{215, 135}, P2{85, 135}}) { const P2 at = q + unit({q.x < 150 ? -1.0 : 1.0, q.y < 100 ? -1.0 : 1.0}) * r; const Curve* a = like(c, Curve::Arc, m(at), 6); check(a, n + "round corner"); if (a) { near(a->radius, r * k, 1.5, n + "radius of the corner"); near(a->sweep(), 1.5708, 0.15, n + "angle of the corner"); } }
        for (P2 q : {P2{160, 80}, P2{160, 120}, P2{200, 120}}) { const auto h = snaps(c, m(q) + P2{2, 1}, 8); check(!h.empty() && h[0].kind == Snap::End, n + "corner of the triangle"); if (!h.empty()) near(length(h[0].p - m(q)), 0, 0.4, n + "position of the corner"); }
        const Curve* side = like(c, Curve::Line, m({180, 120}), 3); check(side && outline(c, int(side - c.data())).size() == 3, n + "the triangle is one outline"); if (hole) check(outline(c, int(hole - c.data())).size() == 1, n + "the hole is one outline");
        const Curve* top = like(c, Curve::Line, m({150, 50}), 8); check(top, n + "upper side"); if (top) { near(top->size(), 130 * k, 6, n + "length of the side"); if (top) check(outline(c, int(top - c.data())).size() == 8, n + "the plate is one outline"); near(top->a.y, m({150, 50}).y, 0.1, n + "height of the side"); }
    }
    Shot s; s.noise = 6; check(edges(gray(take([](P2) { return 120.0; }, matrixOf(s), s))).empty(), "noise has no edges");
    // The ends of an arc
    Curve a; a.type = Curve::Arc; a.center = {0, 0}; a.radius = 10; a.a = {10, 0}; a.b = {0, 10}; near(a.sweep(), 1.5708, 1e-4, "angle of an arc"); near(a.nearest({20, 20}).x, 7.0711, 1e-3, "nearest place on an arc"); near(a.nearest({9, -5}).x, 10, 1e-9, "nearest end of an arc");
}
// A ruler with half millimetres at one side and millimetres at the other side. It gives the perspective. A disk of 20 mm is next to it.
static void testFrame() {
    const double turn = 0.17; const P2 o{95, 110}, d{std::cos(turn), std::sin(turn)}, n = side(d), disk{150, 75}; RulerScene a{o, turn, 1, 100}, b{o + d * 100 + n * 25, turn + M_PI, 1, 100};
    const Scene scene = [=](P2 p) { if (length(p - disk) < 10) return 60.0; const double v = rulerAt(dot(p - o, n) < 12.5 ? a : b, p); return v >= 0 ? v : 130 + 10 * std::sin(p.y * 0.8); };
    int i = 0;
    for (const Shot& s : {Shot{1600, 1200, 1300, {150, 100, 200}, {150, 100}}, Shot{1600, 1200, 1300, {150, 160, 200}, {150, 100}}, Shot{1600, 1200, 1300, {200, 60, 200}, {150, 100}}, Shot{1200, 1600, 1300, {130, 150, 210}, {150, 100}, 1.4}}) for (bool known : {true, false}) {
        const std::string t = "two rows " + std::to_string(++i) + (known ? ", " : " without the focal length, "); const Matrix m = matrixOf(s); const Photo p = take(scene, m, s, unsigned(i)); const auto all = rulers(gray(p)); const Frame f = frameOf(all, s.w, s.h, known ? s.focal : 0);
        check(f.found, t + "found"); if (!f.found) continue;
        const double real = std::atan(length(P2{s.at[0], s.at[1]} - s.look) / s.at[2]); check(cross(f.corners[2] - f.corners[0], f.corners[3] - f.corners[1]) > 0 && f.corners[1].x > f.corners[0].x, t + "not a mirror image, and not upside down"); near(f.tilt, real, known ? 0.03 : 0.08, t + "tilt");
        const Flat g = flatten(p, f.corners, f.size, known ? s.focal : 0); const double k = g.width / g.photo.w; const Curve* c = nullptr; const auto e = edges(gray(g.photo)); for (auto& q : e) if (q.type == Curve::Circle && std::fabs(q.radius * k - 10) < 1 && (!c || q.radius > c->radius)) c = &q;
        check(c, t + "disk"); if (c) near(c->radius * k * 2, 20, 0.1, t + "diameter of the disk");
    }
    const Photo p = take(withRuler(a, [](P2) { return 130.0; }), matrixOf({}), {}); check(!frameOf(rulers(gray(p)), p.w, p.h).found, "one row gives no frame");
}
static void testSheet() {
    // An A4 sheet on a dark table, a plate on it, and a part that hides some of one side
    const P2 o{40, 30}; const auto scene = [=](double tall) -> Scene { return [=](P2 p) { const P2 q = p - o; if (length(q - P2{148, 105}) < 40) return 90.0; if (q.y > 195 && q.y < 222 && q.x > 100 && q.x < 140) return 75.0; return q.x > 0 && q.y > 0 && q.x < 297 && q.y < tall ? 225.0 : 50.0; }; };
    int i = 0;
    for (const Shot& s : {Shot{1600, 1200, 1300, {190, 135, 420}, {190, 135}}, Shot{1600, 1200, 1300, {190, 420, 420}, {190, 145}}, Shot{2048, 1536, 1500, {420, 330, 330}, {185, 140}, 0.3}, Shot{1200, 1600, 1300, {100, 400, 480}, {190, 140}, 1.4}}) {
        const std::string n = "sheet " + std::to_string(++i) + ", "; const Matrix m = matrixOf(s); const Photo p = take(scene(210), m, s); const auto c = edges(gray(p)); const auto all = sheets(c, s.w, s.h); check(!all.empty(), n + "found"); if (all.empty()) continue;
        const std::array<P2, 4> want{m(o), m(o + P2{297, 0}), m(o + P2{297, 210}), m(o + P2{0, 210})}; double worst = 0; size_t turn = 0; double least = 1e9;
        for (size_t k = 0; k < 4; ++k) { double e = 0; for (size_t j = 0; j < 4; ++j) e = std::max(e, length(all[0][j] - want[(j + k) % 4])); if (e < least) { least = e; turn = k; } } worst = least; near(worst, 0, 1, n + "corners");
        const bool lie = lies(all[0], 297.0 / 210, s.w, s.h); check(lie == (turn % 2 == 0), n + "direction of the sheet"); if (worst > 3) continue;
        auto rough = all[0]; for (P2& q : rough) q = q + P2{5, -4}; const auto fine = refine(rough, c, 12); for (size_t j = 0; j < 4; ++j) near(length(fine[j] - all[0][j]), 0, 1, n + "exact corner");
        const P2 size = turn % 2 == 0 ? P2{297, 210} : P2{210, 297};
        for (double focal : {0.0, s.focal}) {
            const Flat f = flatten(p, all[0], size, focal); const auto e = edges(gray(f.photo)); const double k = f.width / f.photo.w; near(f.height / f.photo.h, k, 1e-9, n + "square pixels"); const Curve* disk = nullptr; for (auto& q : e) if (q.type == Curve::Circle && (!disk || q.radius > disk->radius)) disk = &q;
            check(disk, n + "disk"); if (disk) { near(disk->radius * k, 40, 0.15, n + "radius in mm"); const P2 at{f.left + disk->center.x * k, f.top + disk->center.y * k}; near(std::min(length(at - P2{148, 105}), std::min(length(at - P2{149, 105}), std::min(length(at - P2{105, 148}), length(at - P2{105, 149})))), 0, 0.5, n + "centre in mm"); }
            if (focal > 0 || i > 1) { check(f.camera.known, n + "camera"); near(f.camera.distance, s.at[2], s.at[2] * (focal > 0 ? 0.01 : 0.05), n + "distance of the camera"); if (turn == 0 && focal > 0) { near(f.camera.x, s.at[0] - o.x, 4, n + "x of the camera"); near(f.camera.y, s.at[1] - o.y, 4, n + "y of the camera"); } }
        }
    }
    bool no = false; try { flatten(Photo{100, 100, std::vector<uint8_t>(40000)}, {P2{0, 0}, P2{50, 0}, P2{20, 0}, P2{0, 50}}, {10, 10}); } catch (const Error&) { no = true; } check(no, "incorrect corners give an error");
}
// A rough frame around a part. The scene gives a color, and the sizes are in mm.
static Photo takeColors(const std::function<std::array<double, 3>(P2)>& f, const Matrix& m, const Shot& s, unsigned seed) {
    Photo p; for (size_t c = 0; c < 3; ++c) { Photo q = take([&](P2 x) { return f(x)[c]; }, m, s, seed + unsigned(c)); if (!c) p = q; else for (size_t i = c; i < q.rgba.size(); i += 4) p.rgba[i] = q.rgba[i]; } return p;
}
static void testPart() {
    using C = std::array<double, 3>; Shot s; s.w = 900; s.h = 700; s.focal = 1800; s.at = {0, 0, 150}; s.look = {0, 0}; const Matrix m = matrixOf(s), back = inverse(m);
    const auto wood = [](P2 p) { const double v = 12 * std::sin(p.y * 3 + 2 * std::sin(p.x * 0.3)) + 8 * std::sin(p.y * 11 + p.x * 0.5); return C{190 + v, 140 + v, 70 + v * 0.7}; };
    const double turn = 0.12; const P2 d{std::cos(turn), std::sin(turn)}, e{-d.y, d.x};
    const auto count = [](const Part& q, Curve::Type t) { return std::count_if(q.outline.begin(), q.outline.end(), [&](auto& k) { return k.type == t; }); };
    const auto closed = [](const Part& q) { for (size_t i = 0; i < q.outline.size(); ++i) { const Curve &a = q.outline[i], &b = q.outline[(i + 1) % q.outline.size()]; if (std::min({length(a.a - b.a), length(a.a - b.b), length(a.b - b.a), length(a.b - b.b)}) > 1e-6) return false; } return !q.outline.empty(); };
    // A board of 32 x 22 mm with round corners. It has three small holes with a ring, and a large hole. A dark cylinder hides half of the large hole. A shadow is on one side.
    for (unsigned seed = 1; seed <= 4; ++seed) {
        const double w = 16, h = 11, r = 3; const P2 at{double(seed) - 2, 1};
        const auto board = [&](P2 x, double big) { const double u = std::fabs(dot(x - at, d)), v = std::fabs(dot(x - at, e)); return std::hypot(std::max(u - w + r, 0.0), std::max(v - h + r, 0.0)) < r + big && u < w + big && v < h + big; };
        const auto color = [&](P2 x) { const P2 q{dot(x - at, d), dot(x - at, e)}; C k = wood(x); if (!board(x, 0)) { if (board(x - P2{0.7, 0.9}, 0)) for (double& v : k) v *= 0.55; return k; }
            if (length(q - P2{-3, 0}) < 6.5) return C{40, 40, 42}; for (double y : {-5.0, 0.0, 5.0}) { const double l = length(q - P2{13, y}); if (l < 0.6) return C{60, 45, 30}; if (l < 0.85) return C{235, 205, 120}; }
            const double l = length(q - P2{-11, 5}); if (l < 2) return k; if (l < 2.4) return C{235, 205, 120}; return C{170, 40, 130}; };
        const P2 mid = m(at); const Part q = partOf(takeColors(color, m, s, seed), mid - P2{245 + 8.0 * seed, 185}, mid + P2{240, 180 + 8.0 * seed}); const std::string n = "board " + std::to_string(seed);
        check(closed(q), n + " is closed"); check(count(q, Curve::Line) == 4 && count(q, Curve::Arc) == 4, n + ": " + std::to_string(count(q, Curve::Line)) + " lines, " + std::to_string(count(q, Curve::Arc)) + " arcs");
        double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9; for (auto& k : q.outline) for (P2 x : {k.a, k.b}) { const P2 u = back(x) - at; x0 = std::min(x0, dot(u, d)); x1 = std::max(x1, dot(u, d)); y0 = std::min(y0, dot(u, e)); y1 = std::max(y1, dot(u, e)); }
        near(x1 - x0, 2 * w, 0.25, n + " length"); near(y1 - y0, 2 * h, 0.25, n + " width"); for (auto& k : q.outline) if (k.type == Curve::Arc) near(k.radius / 12, r, 0.6, n + " corner");
        check(q.circles.size() == 5, n + " has 4 holes and the cylinder: " + std::to_string(q.circles.size())); const auto hole = [&](P2 o, double rad) { const P2 x = m(at + d * o.x + e * o.y); const Curve* b = nullptr; for (auto& k : q.circles) if (length(k.center - x) < 6) b = &k; check(b, n + " hole"); if (b) near(b->radius / 12, rad, 0.06, n + " radius of a hole"); };
        hole({-11, 5}, 2); for (double y : {-5.0, 0.0, 5.0}) hole({13, y}, 0.6);
    }
    // A grey part with six corners on a light table, and a round part
    { const auto color = [&](P2 x) { const bool in = (x.x > -12 && x.x < 14 && x.y > -9 && x.y < 0) || (x.x > -12 && x.x < 0 && x.y >= 0 && x.y < 10); return in ? C{90, 92, 95} : C{220, 220, 215}; };
      const Part q = partOf(takeColors(color, m, s, 9), m(P2{-15, -12}), m(P2{17, 13})); check(closed(q) && q.outline.size() == 6 && count(q, Curve::Line) == 6, "L shape: " + std::to_string(q.outline.size()) + " curves"); for (P2 c : {P2{-12, -9}, P2{14, -9}, P2{14, 0}, P2{0, 0}, P2{0, 10}, P2{-12, 10}}) { double l = 1e9; for (auto& k : q.outline) l = std::min({l, length(k.a - m(c)), length(k.b - m(c))}); check(l < 2, "corner of the L shape: " + num(l)); } }
    { const auto color = [&](P2 x) { const double l = length(x - P2{2, 1}); return l < 4 || l > 10 ? wood(x) : C{60, 110, 160}; }; const Part q = partOf(takeColors(color, m, s, 12), m(P2{-11, -11}), m(P2{15, 14})); check(q.outline.size() == 1 && q.outline[0].type == Curve::Circle, "a washer is a circle"); if (q.outline.size() == 1) near(q.outline[0].radius / 12, 10, 0.08, "radius of the washer"); check(q.circles.size() == 1, "one hole: " + std::to_string(q.circles.size())); if (!q.circles.empty()) near(q.circles[0].radius / 12, 4, 0.06, "hole of the washer"); }
    { const Photo flat{200, 200, std::vector<uint8_t>(160000, 128)}; for (const P2 b : {P2{150, 150}, P2{12, 12}, P2{500, 500}}) { try { const Part q = partOf(flat, {10, 10}, b); check(q.outline.size() < 20, "an empty picture"); } catch (const Error&) { check(true, ""); } } }
}
static void testFile() {
    for (bool small : {true, false}) {
        std::vector<uint8_t> t; const auto two = [&](uint32_t v) { if (small) { t.push_back(uint8_t(v)); t.push_back(uint8_t(v >> 8)); } else { t.push_back(uint8_t(v >> 8)); t.push_back(uint8_t(v)); } }; const auto four = [&](uint32_t v) { if (small) { two(v & 0xFFFF); two(v >> 16); } else { two(v >> 16); two(v & 0xFFFF); } };
        t.push_back(small ? 'I' : 'M'); t.push_back(t[0]); two(42); four(8); two(2); two(0x112); two(3); four(1); two(6); two(0); two(0x8769); two(4); four(1); four(38); four(0); two(1); two(0xA405); two(3); four(1); two(26); two(0); four(0);
        std::vector<uint8_t> f{0xFF, 0xD8, 0xFF, 0xE1, 0, uint8_t(t.size() + 8), 'E', 'x', 'i', 'f', 0, 0}; f.insert(f.end(), t.begin(), t.end()); f.insert(f.end(), {0xFF, 0xDA, 0, 2});
        near(focalOf(f.data(), f.size()), 26, 0, "focal length of a file"); near(directionOf(f.data(), f.size()), 6, 0, "direction of a file"); for (size_t n = 0; n < f.size() - 8; ++n) { const std::vector<uint8_t> cut(f.begin(), f.begin() + long(n)); focalOf(cut.data(), cut.size()); }
        std::mt19937 r(3); for (int i = 0; i < 20000; ++i) { auto g = f; for (int k = 0; k < 3; ++k) g[12 + r() % t.size()] = uint8_t(r()); focalOf(g.data(), g.size()); }
    }
}
static void bench() {
    const Scene f = withRuler({{50, 30}, 0.1, 1, 200}, [](P2 p) { return std::fmod(std::floor(p.x / 20) + std::floor(p.y / 20), 2.0) ? 190.0 : 80.0; }); Shot s; s.w = 2048; s.h = 1536; s.focal = 1900; const Photo p = take(f, matrixOf(s), s);
    const auto time = [](const char* n, auto g) { const auto t = std::chrono::steady_clock::now(); g(); printf("%s: %.0f ms\n", n, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count()); };
    Gray g; std::vector<Curve> c; time("gray", [&] { g = gray(p); }); time("edges", [&] { c = edges(g); }); printf("%zu curves\n", c.size()); time("rulers", [&] { rulers(g); }); time("sheets", [&] { sheets(c, p.w, p.h); }); time("flatten", [&] { flatten(p, {P2{300, 300}, P2{1700, 250}, P2{1800, 1200}, P2{200, 1300}}, {297, 210}); }); time("1000 snaps", [&] { for (int i = 0; i < 1000; ++i) snaps(c, {i * 2.0, i * 1.0}, 20); });
}
// Random rulers. It shows how frequently the library finds the correct step, a different step, or nothing.
static void sweep(unsigned from, unsigned to) {
    int good = 0, unsure = 0, wrong = 0, none = 0;
    for (unsigned seed = from; seed < to; ++seed) {
        std::mt19937 g(seed); const auto any = [&](double a, double b) { return std::uniform_real_distribution<double>(a, b)(g); };
        RulerScene r; r.inch = g() % 3 == 0; r.step = r.inch ? 25.4 / 16 : 1; r.count = r.inch ? 64 : 100; r.turn = any(0, 6.283); r.thick = any(0.12, 0.3); r.body = any(150, 240); r.mark = any(10, 90); r.wide = any(18, 35); if (g() % 5 == 0) std::swap(r.body, r.mark);
        Shot s; s.w = 1200; s.h = 900; s.blur = any(0.4, 1.1); s.noise = any(1, 8); const double high = any(130, 230), a = any(0, 6.283), tilt = any(0, 0.6); s.look = {150, 100}; s.at = {150 + high * std::tan(tilt) * std::cos(a), 100 + high * std::tan(tilt) * std::sin(a), high}; s.focal = 1000; s.turn = any(0, 6.283);
        const P2 d{std::cos(r.turn), std::sin(r.turn)}; r.o = P2{150, 100} - d * (r.step * r.count / 2) + P2{any(-15, 15), any(-15, 15)}; const double dark = any(20, 200), wave = any(0, 25);
        const Matrix m = matrixOf(s), back = inverse(m); const auto f = rulers(gray(take(withRuler(r, [=](P2 p) { return dark + wave * std::sin(p.y * 0.7 + 2 * std::sin(p.x * 0.03)); }), m, s, seed)));
        const double mm = f.empty() ? 0 : length(back(f[0].b) - back(f[0].a)) / f[0].count; const bool ok = !f.empty() && std::fabs(mm / r.step - 1) < 0.005 && std::fabs(f[0].step / r.step - 1) < 1e-6;
        const char* how = f.empty() ? (++none, "nothing") : ok ? (++good, "correct") : f[0].sure < 0.5 ? (++unsure, "not sure") : (++wrong, "INCORRECT");
        printf("%u %s: true %.3f, measured %.3f, step %.3f, sure %.2f, count %d of %d, %.2f pixels, tilt %.2f, turn %.2f, blur %.2f, noise %.1f\n", seed, how, r.step, mm, f.empty() ? 0 : f[0].step, f.empty() ? 0 : f[0].sure, f.empty() ? 0 : f[0].count, r.count, s.focal / high * r.step, tilt, r.turn, s.blur, s.noise);
    }
    printf("total: correct %d, not sure %d, incorrect %d, nothing %d\n", good, unsure, wrong, none);
}
static int read(const char* path, const char* to) {   // to: a file for the view from above, or null
    std::ifstream f(path, std::ios::binary); std::string k; int w, h, m; f >> k >> w >> h >> m; f.get(); if (k != "P6") return 1; std::vector<uint8_t> d(size_t(w) * size_t(h) * 3); f.read(reinterpret_cast<char*>(d.data()), long(d.size()));
    Photo p{w, h, std::vector<uint8_t>(size_t(w) * size_t(h) * 4, 255)}; for (size_t i = 0; i < d.size(); ++i) p.rgba[i / 3 * 4 + i % 3] = d[i]; const Gray g = gray(p); const auto c = edges(g);
    for (auto& q : c) printf("curve %d %.2f %.2f %.2f %.2f %.2f %.2f %.2f\n", int(q.type), q.a.x, q.a.y, q.b.x, q.b.y, q.center.x, q.center.y, q.radius);
    { const Frame q = frameOf(rulers(g), w, h); printf("frame %d, %.3f x %.3f mm, tilt %.3f, error %.2f, corners %.1f %.1f, %.1f %.1f, %.1f %.1f, %.1f %.1f\n", q.found, q.size.x, q.size.y, q.tilt, q.wrong, q.corners[0].x, q.corners[0].y, q.corners[1].x, q.corners[1].y, q.corners[2].x, q.corners[2].y, q.corners[3].x, q.corners[3].y);
        if (q.found && to) { const Flat f = flatten(p, q.corners, q.size); std::ofstream o(to, std::ios::binary); o << "P6 " << f.photo.w << " " << f.photo.h << " 255\n"; for (size_t i = 0; i < f.photo.rgba.size(); i += 4) o.write(reinterpret_cast<const char*>(&f.photo.rgba[i]), 3); printf("view from above: %.4f mm for each pixel, camera %.0f mm\n", f.width / f.photo.w, f.camera.distance); } }
    for (auto& r : rulers(g)) printf("ruler %.1f %.1f %.1f %.1f count %d step %.4f sure %.2f stretch %.3f pixels %.3f\n", r.a.x, r.a.y, r.b.x, r.b.y, r.count, r.step, r.sure, r.stretch, r.pixels);
    for (auto& s : sheets(c, w, h)) printf("sheet %.1f %.1f %.1f %.1f %.1f %.1f %.1f %.1f\n", s[0].x, s[0].y, s[1].x, s[1].y, s[2].x, s[2].y, s[3].x, s[3].y);
    return 0;
}
int main(int n, char** a) {
    if (n > 2 && !strcmp(a[1], "read")) return read(a[2], n > 3 ? a[3] : nullptr);
    if (n > 3 && !strcmp(a[1], "sweep")) { sweep(unsigned(atoi(a[2])), unsigned(atoi(a[3]))); return 0; }
    if (n > 1 && !strcmp(a[1], "bench")) { bench(); return 0; }
    for (auto& [name, f] : std::initializer_list<std::pair<const char*, void (*)()>>{{"ruler", testRuler}, {"frame", testFrame}, {"edges", testEdges}, {"sheet", testSheet}, {"part", testPart}, {"file", testFile}}) if (n < 2 || !strcmp(a[1], name)) f();
    printf("photo_tests: %d checks, %d failures\n", checks, failed); return failed ? 1 : 0;
}
