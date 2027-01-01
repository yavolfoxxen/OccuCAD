// SPDX-License-Identifier: LGPL-2.1-or-later
// Tests of the point cloud library with artificial scans.
// Use: cloud_tests                 all tests
//      cloud_tests <file> [...]    read real files and show the times
#include "../src/cloud.h"
#include <map>
#include <Alembic/AbcCoreOgawa/All.h>
#include <Alembic/AbcGeom/All.h>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <lazperf/writers.hpp>
#include <random>
using namespace occucloud;
static int fails = 0, checks = 0;
#define CHECK(c) do { ++checks; if (!(c)) { ++fails; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static bool close(double a, double b, double tol) { return std::fabs(a - b) <= tol; }
template <class F> static std::string fails_with(F f) { try { f(); } catch (const Error& e) { return e.what(); } return ""; }
struct Clock {
    std::chrono::steady_clock::time_point t = std::chrono::steady_clock::now();
    double s() const { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count(); }
};
static std::string dir;

// A part on a table: a box of 100 x 60 x 40 mm, a cylinder with radius 15 on it, the table, bad points and a floating piece.
struct Scene { std::vector<V3> p; std::vector<uint8_t> kind; };   // 0 part, 1 table, 2 bad point, 3 piece
static Scene scene(size_t n, double noise = 0.05) {
    std::mt19937 r(5);
    std::uniform_real_distribution<double> u(0, 1);
    std::normal_distribution<double> g(0, noise);
    Scene s;
    auto add = [&](D3 p, int k) { s.p.push_back(p.f()); s.kind.push_back(uint8_t(k)); };
    for (size_t i = 0; i < n; ++i) {
        const double a = u(r), b = u(r), w = u(r) * 40000;   // The sides have equal density.
        const double x = a * 100 - 50, y = b * 60 - 30;
        if (w < 6000) add({x, y, 40 + g(r)}, 0);
        else if (w < 14000) add({x, w < 10000 ? -30 + g(r) : 30 + g(r), b * 40}, 0);
        else if (w < 18800) add({w < 16400 ? -50 + g(r) : 50 + g(r), y, a * 40}, 0);
        else if (w < 21600) { const double q = a * 6.283185307, l = 15 + g(r); add({l * std::cos(q), l * std::sin(q), 40 + b * 30}, 0); }
        else add({a * 160 - 80, b * 115 - 57.5, g(r)}, 1);
    }
    for (size_t i = 0; i < n / 50; ++i) add({u(r) * 240 - 120, u(r) * 200 - 100, u(r) * 150 + 4}, 2);
    for (size_t i = 0; i < n / 400; ++i) add({110 + u(r) * 4, 80 + u(r) * 4, 100 + g(r)}, 3);
    return s;
}
// The library changes the sequence of the points. The color keeps the kind and the number.
static std::vector<Color> tag(const Scene& s) { std::vector<Color> c; for (uint8_t k : s.kind) c.push_back({k, 1, 2}); return c; }

static void test_filters() {
    const Scene s = scene(200000);
    Task t;
    t.threads = 4;
    Cloud c;
    c.set(s.p, tag(s), t);
    std::printf("spacing %.3f, blocks %zu\n", c.spacing(), c.blocks.size());
    CHECK(close(c.spacing(), std::sqrt(40000.0 / 200000), 0.12));
    auto rate = [&](double& good, double& bad) {
        size_t n[4] = {}, m[4] = {};
        for (size_t i = 0; i < c.size(); ++i) { ++n[c.rgb[i].r]; if (c.state[i] & kSelected) ++m[c.rgb[i].r]; }
        good = double(m[0] + m[1]) / double(n[0] + n[1]);
        bad = double(m[2] + m[3]) / double(n[2] + n[3]);
    };
    double good, bad;
    c.markOutliers(8, 6, Mode::Replace, t);
    rate(good, bad);
    std::printf("outliers: %.4f of the bad points, %.6f of the good points\n", bad, good);
    CHECK(good < 0.001);
    c.markSmallGroups(0, 0, Mode::Replace, t);
    rate(good, bad);
    std::printf("groups:   %.4f of the bad points, %.6f of the good points\n", bad, good);
    CHECK(bad > 0.9); CHECK(good < 0.001);
    CHECK(c.undo()); CHECK(c.undo()); CHECK(c.selected() == 0); CHECK(!c.canUndo());
    CHECK(c.markClean(t) > 0);
    rate(good, bad);
    std::printf("clean:    %.4f of the bad points, %.6f of the good points\n", bad, good);
    CHECK(bad > 0.97); CHECK(good < 0.001);
    const size_t before = c.alive(), sel = c.selected();
    CHECK(c.erase() == sel); CHECK(c.alive() == before - sel); CHECK(c.selected() == 0);
    // A clean scan must stay almost complete. The usual filter removes more than 5 percent here.
    c.markOutliers(8, 6, Mode::Replace, t);
    std::printf("second pass: %zu of %zu\n", c.selected(), c.alive());
    CHECK(double(c.selected()) < 0.003 * double(c.alive()));
    CHECK(c.undo());
    // The table is the largest plane.
    FitResult f;
    c.markPlane(0.3, Mode::Replace, t, &f);
    CHECK(close(std::fabs(f.dir.z), 1, 1e-4)); CHECK(close(f.point.z, 0, 0.02));
    rate(good, bad);
    c.erase();
    size_t table = 0, part = 0;
    for (size_t i = 0; i < c.size(); ++i) if (!(c.state[i] & kDeleted)) { table += c.rgb[i].r == 1; part += c.rgb[i].r == 0; }
    CHECK(table < 100); CHECK(part > 100000);
    // All steps back and forward
    while (c.undo()) {}
    CHECK(c.alive() == s.p.size()); CHECK(c.selected() == 0);
    while (c.redo()) {}
    size_t alive = 0;
    for (uint8_t v : c.state) alive += !(v & kDeleted);
    CHECK(c.alive() == alive); CHECK(alive == table + part + size_t(std::count_if(c.state.begin(), c.state.end(), [](uint8_t v) { return !(v & kDeleted); })) - table - part);
    t.stop = true;
    CHECK(!fails_with([&] { c.markOutliers(8, 6, Mode::Replace, t); }).empty());
}

static void test_select() {
    const Scene s = scene(100000);
    Task t;
    Cloud c;
    c.set(s.p, tag(s), t);
    auto inside = [&](auto f) { size_t n = 0; for (const V3& p : c.pos) n += f(p); return n; };
    const D3 q(20, 10, 40);
    c.sphere(q, q, 8, Mode::Add);
    CHECK(c.selected() == inside([&](const V3& p) { return dist2(p, q.f()) <= 64; }));
    CHECK(c.selected() > 100);
    // A fast movement selects also the points between the two positions.
    c.begin();
    c.sphere({-40, 0, 40}, {40, 0, 40}, 5, Mode::Add);
    c.sphere({40, 0, 40}, {40, 20, 40}, 5, Mode::Add);
    c.end();
    const size_t n = c.selected();
    CHECK(n > 3000);
    c.undo();
    CHECK(c.selected() < n); c.redo(); CHECK(c.selected() == n);
    c.sphere({0, 0, 40}, {0, 0, 40}, 500, Mode::Remove);
    CHECK(c.selected() == 0);
    Affine turn;    // A box with an angle of 30 degrees
    const double a = 0.5235987756;
    turn.m[0] = {std::cos(a), std::sin(a), 0}; turn.m[1] = {-std::sin(a), std::cos(a), 0};
    turn.t = {-10, 0, -40};
    c.box(turn, {20, 10, 5}, Mode::Replace);
    CHECK(c.selected() == inside([&](const V3& p) { const D3 k = turn(p); return std::fabs(k.x) <= 20 && std::fabs(k.y) <= 10 && std::fabs(k.z) <= 5; }));
    CHECK(c.keep() > 0);
    CHECK(c.selected() == 0);
    CHECK(c.alive() == inside([&](const V3& p) { const D3 k = turn(p); return std::fabs(k.x) <= 20 && std::fabs(k.y) <= 10 && std::fabs(k.z) <= 5; }));
    c.undo();
    CHECK(c.alive() == s.p.size());
    c.half({0, 0, 20}, {0, 0, 1}, Mode::Replace);
    CHECK(c.selected() == inside([](const V3& p) { return p.z > 20; }));
    c.invert();
    CHECK(c.selected() == inside([](const V3& p) { return p.z <= 20; }));
    // The cut plane protects the hidden points.
    c.clearSelection();
    c.clip(true, {0, 0, 0}, {1, 0, 0});
    c.sphere({0, 0, 40}, {0, 0, 40}, 1000, Mode::Add);
    CHECK(c.selected() == inside([](const V3& p) { return p.x <= 0; }));
    D3 hit;
    CHECK(c.pick({-30, 0, 300}, {0, 0, -1}, 0.01, hit)); CHECK(close(hit.x, -30, 3)); CHECK(hit.z > 39);
    CHECK(!c.pick({30, 0, 300}, {0, 0, -1}, 0.01, hit));
    c.clip(false);
    c.clearSelection();
    c.grow({112, 82, 100}, 0, Mode::Replace, t);    // The floating piece
    size_t piece = 0, other = 0;
    for (size_t i = 0; i < c.size(); ++i) if (c.state[i] & kSelected) ++(c.rgb[i].r == 3 ? piece : other);
    CHECK(piece == 250); CHECK(other < 10);
    const std::vector<V3> cut = c.slice({0, 0, 55}, {0, 0, 1}, 1, 100000);
    size_t on = 0;
    for (const V3& p : cut) { CHECK(close(p.z, 55, 1e-4)); on += close(std::sqrt(p.x * p.x + p.y * p.y), 15, 0.4); }
    CHECK(on > 100);
    CHECK(c.slice({0, 0, 20}, {0, 0, 1}, 5, 1000).size() <= 1000);
    // A limit for the memory of the undo steps
    c.undo_limit = 100000;
    for (int i = 0; i < 50; ++i) c.invert();
    int back = 0;
    while (c.undo()) ++back;
    CHECK(back > 1 && back < 50);
}

static void test_clip_movement() {
    Task t;
    std::vector<V3> p;
    std::vector<Color> colors;
    for (int x = 0; x < 12; ++x) for (int y = 0; y < 12; ++y) {
        p.push_back({float(x), float(y), 10.f});
        colors.push_back({uint8_t(x <= 5 ? 1 : 2), 0, 0});
    }
    const auto selected_visible = [](const Cloud& c) {
        size_t expected = 0;
        for (size_t i = 0; i < c.size(); ++i) {
            if (c.state[i] & kDeleted) continue;
            const bool visible = c.rgb[i].r == 1;
            if (visible) ++expected;
            if (((c.state[i] & kSelected) != 0) != visible) return false;
        }
        return c.selected() == expected;
    };
    const auto select_all = [](Cloud& c) {
        c.box(Affine(), {100000, 100000, 100000}, Mode::Replace);
    };
    for (int kind = 0; kind < 4; ++kind) {
        Cloud c;
        c.set(p, colors, t);
        c.info.unit = "mm";
        c.clip(true, {5.5, 0, 0}, {1, 0, 0});
        if (kind == 0) {
            Affine a;
            a.m[0] = {0, -2, 0}; a.m[1] = {2, 0, 0}; a.m[2] = {0, 0, 2};
            a.t = {100, -50, 20};
            c.transform(a);
        } else if (kind == 1) c.setUnit("cm");
        else if (kind == 2) c.level(t);
        else {
            // Reflection with a change of size.
            Affine a;
            a.m[0] = {-0.5, 0, 0}; a.m[1] = {0, 0.5, 0}; a.m[2] = {0, 0, 0.5};
            c.transform(a);
        }
        select_all(c);
        CHECK(selected_visible(c));
        CHECK(c.undo());                                      // Undo the selection.
        CHECK(c.undo());                                      // Undo the movement.
        D3 hit;
        CHECK(c.pick({2, 2, 110}, {0, 0, -1}, 0.001, hit));
        CHECK(!c.pick({8, 2, 110}, {0, 0, -1}, 0.001, hit));
        CHECK(c.redo());                                      // Redo the movement.
        select_all(c);
        CHECK(selected_visible(c));
        CHECK(c.erase() == 72);
        CHECK(c.alive() == 72);
        for (size_t i = 0; i < c.size(); ++i)
            if (c.rgb[i].r == 2) CHECK(!(c.state[i] & kDeleted));
    }
    // Set a new cut plane after the movement. Undo moves this plane back with the scan.
    Cloud c;
    c.set(p, colors, t);
    Affine a;
    a.t = {100, 0, 0};
    c.transform(a);
    c.clip(true, {105.5, 0, 0}, {1, 0, 0});
    CHECK(c.undo());
    select_all(c);
    CHECK(selected_visible(c));
    c.clip(false);
    c.transform(a);
    CHECK(c.undo());
    c.box(Affine(), {100000, 100000, 100000}, Mode::Replace);
    CHECK(c.selected() == c.alive());
}

static void test_fit() {
    const Scene s = scene(200000, 0.03);
    Task t;
    t.threads = 4;
    Cloud c;
    c.set(s.p, tag(s), t);
    Affine none;
    none.t = {0, 0, -58};
    c.box(none, {20, 20, 10}, Mode::Replace);
    FitResult f = c.fit("cylinder", 0.2, t);
    std::printf("cylinder: radius %.4f, axis %.4f %.4f %.5f, at %.3f %.3f, rms %.3f, %zu of %zu\n", f.radius, f.dir.x, f.dir.y, f.dir.z, f.point.x, f.point.y, f.rms, f.used, f.given);
    CHECK(close(f.radius, 15, 0.01)); CHECK(std::fabs(f.dir.z) > 0.99999); CHECK(close(f.point.x, 0, 0.02)); CHECK(close(f.point.y, 0, 0.02)); CHECK(close(f.length, 20, 1.5));
    none.t = {0, 0, -40};
    c.box(none, {48, 28, 0.5}, Mode::Replace);
    f = c.fit("plane", 0.2, t);
    CHECK(close(f.point.z, 40, 0.01)); CHECK(std::fabs(f.dir.z) > 0.99999);
    // A sphere, only a part of it, with 20 percent bad points
    std::mt19937 r(3);
    std::normal_distribution<double> g(0, 1);
    std::vector<V3> p;
    while (p.size() < 5000) { const D3 d = unit(D3(g(r), g(r), g(r))); if (d.z > 0.3) p.push_back((D3(100, 200, 300) + d * (25 + 0.02 * g(r))).f()); }
    for (int i = 0; i < 1000; ++i) p.push_back((D3(100, 200, 320) + D3(g(r), g(r), g(r)) * 10).f());
    c.set(p, {}, t);
    f = c.fit("sphere", 0.1, t);
    CHECK(close(f.radius, 25, 0.02)); CHECK(length(f.point - D3(100, 200, 300)) < 0.03);
    CHECK(!fails_with([&] { c.fit("cone", 0.1, t); }).empty());
    // Level: turn a scene, then find the table again.
    Scene q = scene(100000);
    Affine turn;
    const double a = 0.7;
    turn.m[1] = {0, std::cos(a), -std::sin(a)}; turn.m[2] = {0, std::sin(a), std::cos(a)}; turn.t = {5, 6, 7};
    for (V3& v : q.p) v = turn(v).f();
    c.set(q.p, tag(q), t);
    const std::vector<V3> old = c.pos;
    c.level(t);
    double most = 0, low = 1e9;
    for (size_t i = 0; i < c.size(); ++i) if (c.rgb[i].r == 1) most = std::max(most, std::fabs(double(c.pos[i].z)));
    for (size_t i = 0; i < c.size(); ++i) if (c.rgb[i].r == 0) low = std::min(low, double(c.pos[i].z));
    CHECK(most < 0.4); CHECK(low > -0.4);
    c.undo();
    double diff = 0;
    for (size_t i = 0; i < old.size(); ++i) diff = std::max(diff, double(std::sqrt(dist2(old[i], c.pos[i]))));
    CHECK(diff < 1e-3);
    c.redo(); c.undo();
    Affine wrong;
    wrong.m[0] = {2, 0, 0};
    CHECK(!fails_with([&] { c.transform(wrong); }).empty());
    Affine big;
    for (int i = 0; i < 3; ++i) big.m[i] = big.m[i] * 10;
    const double sp = c.spacing();
    c.transform(big);
    CHECK(close(c.spacing(), sp * 10, 1e-6 * sp)); c.undo(); CHECK(close(c.spacing(), sp, 1e-6 * sp));
    test_clip_movement();
}

static void test_change() {
    const Scene s = scene(100000, 0.2);
    Task t;
    t.threads = 4;
    Cloud c;
    c.set(s.p, tag(s), t);
    auto rough = [&] {     // Mean distance from the top of the box
        double e = 0;
        size_t n = 0;
        for (const V3& p : c.pos) if (std::fabs(p.x) < 45 && std::fabs(p.y) < 25 && p.x * p.x + p.y * p.y > 400 && close(p.z, 40, 1)) { e += std::fabs(p.z - 40); ++n; }
        return e / double(n);
    };
    const double before = rough();
    const std::vector<V3> old = c.pos;
    c.smooth(3, t);
    std::printf("smooth: %.3f to %.3f mm\n", before, rough());
    CHECK(rough() < before * 0.5);
    const double after = rough();
    c.undo(); CHECK(std::memcmp(old.data(), c.pos.data(), old.size() * sizeof(V3)) == 0);
    c.redo(); CHECK(close(rough(), after, 1e-9));
    c.undo();
    const size_t n = c.downsample(2, t);
    CHECK(n > 0); CHECK(c.alive() < 40000);
    c.undo(); CHECK(c.alive() == s.p.size());
    for (const Block& b : c.blocks) for (uint32_t i = b.first; i < b.first + b.count; ++i)
        if (c.pos[i].x < b.lo.x || c.pos[i].x > b.hi.x || c.pos[i].z < b.lo.z || c.pos[i].z > b.hi.z) { CHECK(false); return; }
}

static void test_hidden() {
    Task t;
    t.threads = 2;
    std::vector<V3> points;
    for (int x = 0; x <= 20; ++x)
        for (int y = 0; y <= 10; ++y)
            points.push_back({float(x), float(y), float(((x + y) % 2) ? 0.2 : -0.2)});
    auto same = [](const V3& a, const V3& b) { return a.x == b.x && a.y == b.y && a.z == b.z; };
    auto hid = [](const V3& p) { return p.x > 10; };       // Points on the cut plane stay visible.
    // 0: delete, 1: keep, 2: downsample, 3: smooth.
    // Selections: 0 all points, 1 only hidden points, 2 no points, 3 visible points and hidden points.
    for (int op = 0; op < 4; ++op) for (int selection = 0; selection < 4; ++selection) {
        Cloud c;
        c.set(points, std::vector<Color>(points.size()), t);
        c.half({18.5, 0, 0}, {1, 0, 0}, Mode::Replace);
        c.erase();
        c.clearSelection();
        if (selection == 0) c.half({-1, 0, 0}, {1, 0, 0}, Mode::Add);
        if (selection == 1) c.half({12.5, 0, 0}, {1, 0, 0}, Mode::Add);
        if (selection == 3) {
            c.half({4.5, 0, 0}, {-1, 0, 0}, Mode::Add);
            c.half({12.5, 0, 0}, {1, 0, 0}, Mode::Add);
        }
        c.clip(true, {10, 0, 0}, {1, 0, 0});
        const std::vector<uint8_t> before = c.state;
        const std::vector<V3> old = c.pos;
        const size_t alive = c.alive();
        size_t result = 0;
        std::string error;
        try {
            if (op == 0) result = c.erase();
            if (op == 1) result = c.keep();
            if (op == 2) result = c.downsample(5, t);
            if (op == 3) c.smooth(3, t);
        } catch (const Error& e) { error = e.what(); }
        size_t hidden_changes = 0, visible_changes = 0, deleted = 0;
        for (size_t i = 0; i < c.size(); ++i) {
            const bool changed = c.state[i] != before[i] || !same(c.pos[i], old[i]);
            if (hid(old[i])) hidden_changes += changed;
            else visible_changes += changed;
            deleted += !(before[i] & kDeleted) && (c.state[i] & kDeleted);
        }
        CHECK(hidden_changes == 0);
        CHECK(c.alive() == alive - deleted);
        if (op < 3) CHECK(result == deleted);
        if (op == 1 && (selection == 1 || selection == 2)) {
            CHECK(!error.empty());
            CHECK(c.state == before);
        } else CHECK(error.empty());
        bool expected = true;
        if (op == 0) expected = selection == 0 || selection == 3;
        if (op == 1) expected = selection == 0 || selection == 3;
        if (op == 3) expected = selection != 1;
        if (expected) CHECK(visible_changes > 0);
        else CHECK(visible_changes == 0);
        if (op == 0 || op == 1) for (size_t i = 0; i < c.size(); ++i) {
            if (hid(old[i]) || (before[i] & kDeleted)) continue;
            const bool remove = expected && (op == 0 ? before[i] == kSelected : before[i] == 0);
            CHECK(((c.state[i] & kDeleted) != 0) == remove);
        }
        const std::vector<uint8_t> after = c.state;
        const std::vector<V3> moved = c.pos;
        if (visible_changes > 0) {
            CHECK(c.undo());
            CHECK(c.state == before);
            bool restored = true;
            for (size_t i = 0; i < c.size(); ++i) restored &= same(c.pos[i], old[i]);
            CHECK(restored);
            CHECK(c.redo());
            CHECK(c.state == after);
            bool repeated = true;
            for (size_t i = 0; i < c.size(); ++i) repeated &= same(c.pos[i], moved[i]);
            CHECK(repeated);
        }
    }
    // All points are hidden: no command changes them.
    {
        Cloud c;
        c.set(points, std::vector<Color>(points.size()), t);
        c.half({-1, 0, 0}, {1, 0, 0}, Mode::Add);
        c.clip(true, {-1, 0, 0}, {1, 0, 0});
        const std::vector<uint8_t> before = c.state;
        const double spacing = c.spacing();
        CHECK(c.erase() == 0);
        CHECK(!fails_with([&] { c.keep(); }).empty());
        CHECK(c.downsample(5, t) == 0);
        c.smooth(3, t);
        CHECK(c.state == before);
        CHECK(c.spacing() == spacing);
        // Without the cut plane, the same points can change again.
        c.clip(false);
        CHECK(c.downsample(5, t) > 0);
    }
}

static void write(const std::string& name, const std::string& text) { std::ofstream(dir + name, std::ios::binary) << text; }

static void test_files() {
    Task t;
    t.threads = 2;
    LoadOptions mm;
    mm.unit = "mm";
    const Scene s = scene(20000);
    Cloud a;
    a.set(s.p, tag(s), t);
    a.half({0, 0, 60}, {0, 0, 1}, Mode::Replace);
    a.erase();
    for (const char* e : {"ply", "pcd", "xyz"}) {
        const std::string f = dir + "round." + e;
        a.save(f, t);
        Cloud b;
        const LoadInfo i = b.load(f, mm, t);
        CHECK(b.size() == a.alive()); CHECK(b.has_color); CHECK(i.step == 1); CHECK(i.in_file == a.alive());
        double sa = 0, sb = 0, ca = 0, cb = 0;
        for (size_t k = 0; k < a.size(); ++k) if (!(a.state[k] & kDeleted)) { sa += a.pos[k].x + 2 * a.pos[k].y + 3 * a.pos[k].z; ca += a.rgb[k].r * 100 + a.rgb[k].b; }
        for (size_t k = 0; k < b.size(); ++k) { sb += b.pos[k].x + 2 * b.pos[k].y + 3 * b.pos[k].z; cb += b.rgb[k].r * 100 + b.rgb[k].b; }
        CHECK(close(sa, sb, 1)); CHECK(ca == cb);
    }
    auto load = [&](const std::string& n, const std::string& text, Cloud& c, const LoadOptions& o = {}) { write(n, text); return c.load(dir + n, o, t); };
    Cloud c;
    LoadInfo i = load("a.ply", "ply\nformat ascii 1.0\nelement camera 1\nproperty float q\nelement vertex 3\nproperty float x\nproperty float y\nproperty float z\nproperty float nx\nproperty uchar red\nproperty uchar green\nproperty uchar blue\nelement face 1\nproperty list uchar int vertex_indices\nend_header\n5\n0 0 0 1 255 0 7\n1 0 0 1 0 255 7\n0 1 0 1 0 0 255\n3 0 1 2\n", c);
    CHECK(c.size() == 3); CHECK(i.unit == "m"); CHECK(!i.unit_known); CHECK(c.rgb[0].b == 7 || c.rgb[1].b == 7 || c.rgb[2].b == 7);
    D3 lo, hi;
    c.bounds(lo, hi);
    CHECK(close(hi.x, 1000, 1e-3));
    c.setUnit("in");
    c.bounds(lo, hi);
    CHECK(close(hi.x, 25.4, 1e-4)); CHECK(c.info.unit == "in"); CHECK(c.undo()); CHECK(c.info.unit != "in"); CHECK(c.redo()); CHECK(c.info.unit == "in");
    c.save(dir + "inch.xyz", t);     // The numbers in the file do not change.
    { std::ifstream f(dir + "inch.xyz"); double x, y, z, m = 0; int r, g, b; while (f >> x >> y >> z >> r >> g >> b) m = std::max(m, x); CHECK(close(m, 1, 1e-6)); }
    const std::string ply_header = "ply\nformat ascii 1.0\n";
    const std::string ply_points = "element vertex 3\nproperty float x\nproperty float y\nproperty float z\nend_header\n0 0 0\n1 0 0\n0 1 0\n";
    struct UnitCase { const char* name; const char* unit; double size; };
    for (const UnitCase& u : {UnitCase{"mm", "mm", 1}, {"millimeter", "mm", 1}, {"millimetres", "mm", 1},
                              {"cm", "cm", 10}, {"centimeter", "cm", 10}, {"centimetres", "cm", 10},
                              {"m", "m", 1000}, {"meter", "m", 1000}, {"metres", "m", 1000},
                              {"in", "in", 25.4}, {"inch", "in", 25.4}, {"inches", "in", 25.4},
                              {"ft", "ft", 304.8}, {"foot", "ft", 304.8}, {"feet", "ft", 304.8},
                              {"usft", "usft", 1200000.0 / 3937.0}, {"us_survey_foot", "usft", 1200000.0 / 3937.0},
                              {"MILLIMETER", "mm", 1}}) {
        i = load("unit.ply", ply_header + "comment unit " + u.name + "\n" + ply_points, c);
        c.bounds(lo, hi);
        CHECK(i.unit_known); CHECK(i.unit == u.unit); CHECK(close(hi.x - lo.x, u.size, 1e-3));
    }
    i = load("unit.ply", ply_header + "comment unit unknown\n" + ply_points, c);
    c.bounds(lo, hi);
    CHECK(!i.unit_known); CHECK(i.unit == "m"); CHECK(close(hi.x - lo.x, 1000, 1e-3));
    i = load("unit.ply", ply_header + "comment unit mm\ncomment unit unknown\n" + ply_points, c);
    CHECK(i.unit_known); CHECK(i.unit == "mm");
    i = load("unit.ply", ply_header + "comment unit unknown\nobj_info unit inch\n" + ply_points, c);
    CHECK(i.unit_known); CHECK(i.unit == "in");
    i = load("unit.ply", ply_header + "comment unit unknown\n" + ply_points, c, mm);
    CHECK(i.unit_known); CHECK(i.unit == "mm");
    load("n.xyz", "# header\nx,y,z\n1,2,3\n4,5,6\n7,8,9\n", c, mm);
    CHECK(c.size() == 3); CHECK(!c.has_color);
    // The color of text files with an intensity from 0 to 255 (#151). The correct color is 250 10 20.
    const auto color = [&](const std::string& name, const std::string& header, const std::string& after) {
        std::string s = header;
        for (int k = 0; k < 50; ++k) s += std::to_string(k) + " 0 0 " + after + "\n";
        load(name, s, c, mm);
        CHECK(c.size() == 50);
        return c.has_color && c.rgb[0].r == 250 && c.rgb[0].g == 10 && c.rgb[0].b == 20;
    };
    CHECK(color("a.xyz", "", "250 10 20"));
    CHECK(color("a.pts", "50\n", "250 10 20"));
    CHECK(color("a.pts", "50\n", "40 250 10 20"));
    CHECK(color("a.pts", "50\n", "-40 250 10 20"));
    CHECK(color("a.xyz", "", "250 10 20 40"));
    CHECK(color("a.txt", "//X Y Z R G B Intensity\n", "250 10 20 40"));
    CHECK(color("a.txt", "//X Y Z Intensity R G B\n", "40 250 10 20"));
    CHECK(color("a.csv", "x,y,z,scalar_intensity,red,green,blue\n", "40 250 10 20"));
    CHECK(color("a.pts", "//X Y Z R G B Intensity\n", "250 10 20 40"));
    CHECK(color("a.xyz", "", "0 0 1 250 10 20"));
    CHECK(color("a.txt", "X Y Z Nx Ny Nz R G B\n", "0 0 1 250 10 20"));
    i = load("p.pts", "2\n1 2 3 -500 10 20 30\n4 5 6 -400 40 50 60\n", c, mm);
    CHECK(c.size() == 2); CHECK(c.has_color); CHECK(c.rgb[0].b + c.rgb[1].b == 90);
    load("normal.xyz", "0 0 0 0 0 1\n1 0 0 0 0 1\n0 1 0 1 0 0\n", c, mm);
    CHECK(!c.has_color);
    load("float.xyz", "0 0 0 0.5 0.25 1\n1 0 0 0.5 0.25 0.1\n0 1 0 0.1 0.2 0\n", c, mm);
    CHECK(c.has_color);
    i = load("nan.pcd", "# .PCD v.7\nVERSION .7\nFIELDS x y z rgb\nSIZE 4 4 4 4\nTYPE F F F F\nCOUNT 1 1 1 1\nWIDTH 3\nHEIGHT 1\nVIEWPOINT 0 0 0 1 0 0 0\nPOINTS 3\nDATA ascii\n0 0 1 4210752\nnan nan nan 4210752\n1 2 3 4210752\n", c, mm);
    CHECK(c.size() == 2); CHECK(c.has_color); CHECK(c.rgb[0].r == 128 && c.rgb[0].g == 128 && c.rgb[0].b == 128);
    // COLMAP
    i = load("points3D.txt", "# 3D point list with one line of data per point:\n#   POINT3D_ID, X, Y, Z, R, G, B, ERROR, TRACK[] as (IMAGE_ID, POINT2D_IDX)\n# Number of points: 2, mean track length: 3\n63390 1.5 0.25 0.5 115 121 122 1.33927 16 6542 15 7345\n63376 2.0 0.1 -0.5 102 209 250 1.73449 16 6519\n", c);
    CHECK(i.format == "COLMAP"); CHECK(c.size() == 2); CHECK(close(std::max(c.pos[0].x, c.pos[1].x), 2000, 1e-3)); CHECK(c.rgb[0].r + c.rgb[1].r == 217);
    std::string b;
    auto put = [&](auto v) { b.append(reinterpret_cast<const char*>(&v), sizeof v); };
    put(uint64_t(2));
    for (int k = 0; k < 2; ++k) { put(uint64_t(k)); put(1.0 + k); put(2.0); put(3.0); put(uint8_t(10)); put(uint8_t(20)); put(uint8_t(30)); put(0.5); put(uint64_t(k + 1)); for (int j = 0; j <= k; ++j) { put(uint32_t(1)); put(uint32_t(2)); } }
    i = load("points3D.bin", b, c, mm);
    CHECK(c.size() == 2); CHECK(c.rgb[0].g == 20); CHECK(close(c.pos[0].x + c.pos[1].x, 3, 1e-6));
    CHECK(!fails_with([&] { load("points3D.bin", b.substr(0, 90), c); }).empty());
    CHECK(c.size() == 2);   // An error does not remove the last scan.
    // Meshroom: USD text and SfMData
    i = load("dense.usda", "#usda 1.0\n(\n    upAxis = \"Y\"\n)\ndef Xform \"root\"\n{\n    int[] av:ids = [1, 2, 3]\n    def Points \"Landmarks\"\n    {\n        point3f[] points = [(1, 2, 3), (-4.5, 5e-1, 6), (7, 8, 9)]\n        color3f[] primvars:displayColor = [(1, 0, 0), (0, 1, 0), (0, 0, 1)] (\n            interpolation = \"vertex\"\n        )\n        float[] widths = [1, 1, 1]\n    }\n}\n", c, mm);
    CHECK(i.format == "USD"); CHECK(c.size() == 3); CHECK(c.has_color);
    for (size_t k = 0; k < 3; ++k) if (close(c.pos[k].x, -4.5, 1e-6)) CHECK(c.rgb[k].g == 255 && c.rgb[k].r == 0 && close(c.pos[k].y, 0.5, 1e-6));
    CHECK(!fails_with([&] { load("dense.usdc", "PXR-USDC", c); }).empty());
    i = load("sfm.sfm", "{\"version\":[\"1\",\"2\",\"7\"],\"views\":[{\"X\":[\"9\",\"9\",\"9\"]}],\"structure\":[{\"landmarkId\":\"3\",\"color\":[\"10\",\"20\",\"30\"],\"X\":[\"1.5\",\"2\",\"3\"],\"observations\":[{\"observationId\":\"1\",\"x\":[\"5\",\"6\"]}]},{\"landmarkId\":\"4\",\"color\":[\"1\",\"2\",\"3\"],\"X\":[\"-1.5\",\"2\",\"3\"]}],\"poses\":[]}", c, mm);
    CHECK(i.format == "SfMData"); CHECK(c.size() == 2); CHECK(c.rgb[0].r + c.rgb[1].r == 11);
    {
        namespace G = Alembic::AbcGeom;
        Alembic::Abc::OArchive ar(Alembic::AbcCoreOgawa::WriteArchive(), dir + "dense.abc");
        G::OXform x(ar.getTop(), "mvgRoot");
        G::XformSample xs;
        xs.setTranslation({10, 0, 0});
        x.getSchema().set(xs);
        G::OPoints o(x, "particleShape1");
        std::vector<Imath::V3f> p{{1, 2, 3}, {4, 5, 6}};
        std::vector<uint64_t> id{0, 1};
        std::vector<Imath::C3f> col{{1, 0, 0}, {0, 1, 0}};
        o.getSchema().set(G::OPointsSchema::Sample(G::V3fArraySample(p), Alembic::Abc::UInt64ArraySample(id)));
        G::OC3fGeomParam(o.getSchema().getArbGeomParams(), "color", false, G::kVertexScope, 1).set(G::OC3fGeomParam::Sample(Alembic::Abc::C3fArraySample(col), G::kVertexScope));
    }
    i = c.load(dir + "dense.abc", mm, t);
    CHECK(i.format == "Alembic"); CHECK(c.size() == 2); CHECK(close(c.pos[0].x + c.pos[1].x, 25, 1e-5)); CHECK(c.rgb[0].r + c.rgb[1].r == 255);
    CHECK(!fails_with([&] { load("bad.abc", "abc", c); }).empty());
    // LAZ, the same as a USGS file: LAS 1.4, format 6, large map coordinates in feet, noise classes
    {
        lazperf::writer::named_file::config cfg(lazperf::vector3(0.01, 0.01, 0.01), lazperf::vector3(1500000, 600000, 0), 50000);
        cfg.pdrf = 6; cfg.minor_version = 4;
        lazperf::writer::named_file w(dir + "usgs.laz", cfg);
        for (int k = 0; k < 120000; ++k) {
            char p[30] = {};
            const int32_t v[3] = {(k % 400) * 100, (k / 400) * 100, k == 5 ? 90000 : 100 + k % 7};
            std::memcpy(p, v, 12);
            p[14] = 0x11; p[16] = char(k == 5 ? 18 : k % 2 ? 2 : 1);
            w.writePoint(p);
        }
        w.close();
    }
    i = c.load(dir + "usgs.laz", {}, t);
    CHECK(i.format == "LAZ"); CHECK(c.size() == 120000); CHECK(i.unit == "m");
    CHECK(c.selected() == 1);    // The noise point is already selected.
    CHECK(c.classCounts()[2] == 59999);
    CHECK(length(c.origin) > 1e9);
    c.classes({2}, Mode::Replace);
    CHECK(c.selected() == 59999);
    c.erase();
    c.save(dir + "usgs.ply", t);
    Cloud d;
    d.load(dir + "usgs.ply", {}, t);
    CHECK(d.size() == 60001); CHECK(d.classCounts()[1] == 60000);
    D3 l1, h1, l2, h2;
    c.bounds(l1, h1); d.bounds(l2, h2);
    CHECK(length(l1 + c.origin - l2 - d.origin) < 0.5);     // Map coordinates stay accurate: 0.5 mm in 1.6 million metres
    // Units from the map text: WKT 1, WKT 2 (the ellipsoid is in metres, the coordinates are in feet), and different units for the height
    const char* foot = "\"US survey foot\",0.304800609601219]";
    const std::string old = "PROJCS[\"a\",GEOGCS[\"b\",UNIT[\"degree\",0.0174532925199433]],UNIT[" + std::string(foot) + "]";
    const std::string base = "PROJCRS[\"a\",BASEGEOGCRS[\"b\",ELLIPSOID[\"c\",6378137,298.2,LENGTHUNIT[\"metre\",1]]],CS[Cartesian,2],AXIS[\"x\",east,LENGTHUNIT[" + std::string(foot) + "]]";
    const std::string both = "COMPOUNDCRS[\"d\"," + base + ",VERTCRS[\"e\",CS[vertical,1],AXIS[\"up\",up,LENGTHUNIT[\"metre\",1]]]]";
    for (const std::string& map : {old, base, both}) {
        std::string f(375 + 54, '\0');        // LAS 1.4 header and one VLR, without compression
        auto put = [&](size_t at, auto v) { std::memcpy(&f[at], &v, sizeof v); };
        std::memcpy(&f[0], "LASF", 4);
        f[24] = 1; f[25] = 4;
        put(94, uint16_t(375)); put(96, uint32_t(429 + map.size())); put(100, uint32_t(1));
        f[104] = 6; put(105, uint16_t(30)); put(247, uint64_t(2));
        for (size_t k = 0; k < 3; ++k) put(131 + 8 * k, 0.01);
        put(179, 10.0); put(211, 1.0);        // Largest x and z
        std::memcpy(&f[375 + 2], "LASF_Projection", 15);
        put(375 + 18, uint16_t(2112)); put(375 + 20, uint16_t(map.size()));
        f += map;
        for (int32_t k = 0; k < 2; ++k) { std::string p(30, '\0'); const int32_t v[3] = {k * 1000, 0, k * 100}; std::memcpy(&p[0], v, 12); p[14] = 0x11; f += p; }
        { std::ofstream o(dir + "map.las", std::ios::binary); o << f; }
        i = c.load(dir + "map.las", {}, t);
        CHECK(i.unit == "usft"); CHECK(i.unit_known);
        c.bounds(l1, h1);
        CHECK(close(h1.x - l1.x, 3048.006, 0.01)); CHECK(close(h1.z - l1.z, map == both ? 1000 : 304.8006, 0.01));
    }
    // A file with the same points in a different sequence, and the origin of the first file: the points do not move.
    load("map1.xyz", "500000.25 4000000.5 100\n500010 4000020 130\n500100 4000050 90\n", c);
    load("map2.xyz", "500100 4000050 90\n500010 4000020 130\n500000.25 4000000.5 100\n", d);
    CHECK(length(c.origin - d.origin) > 1);
    LoadOptions same;
    same.has_origin = true; same.origin = c.origin; same.unit = c.info.unit;
    d.load(dir + "map2.xyz", same, t);
    c.bounds(l1, h1); d.bounds(l2, h2);
    CHECK(d.origin.x == c.origin.x && d.origin.y == c.origin.y && d.origin.z == c.origin.z);
    CHECK(length(l1 - l2) < 0.02); CHECK(length(h1 - h2) < 0.02);
    same.origin = {};                                          // Zero is also an origin.
    d.load(dir + "map2.xyz", same, t);
    CHECK(length(d.origin) == 0);
    LoadOptions few;
    few.max_points = 10000;
    i = c.load(dir + "usgs.laz", few, t);
    CHECK(c.size() <= 10000 && c.size() > 9000); CHECK(i.step == 12); CHECK(i.in_file == 120000);
    i = c.load(dir + "round.xyz", few, t);
    CHECK(c.size() <= 10000 && c.size() > 4000); CHECK(i.step > 1);
    // Damaged files must give an error, not a crash.
    std::ifstream z(dir + "usgs.laz", std::ios::binary), y(dir + "round.ply", std::ios::binary);
    const std::string laz((std::istreambuf_iterator<char>(z)), {}), ply((std::istreambuf_iterator<char>(y)), {});
    for (size_t k : {size_t(0), size_t(3), size_t(100), size_t(227), size_t(400), laz.size() / 2, laz.size() - 5}) CHECK(!fails_with([&] { load("cut.laz", laz.substr(0, k), c); }).empty());
    for (size_t k : {size_t(0), size_t(3), size_t(100), ply.size() / 2, ply.size() - 1}) CHECK(!fails_with([&] { load("cut.ply", ply.substr(0, k), c); }).empty());
    CHECK(!fails_with([&] { load("huge.ply", "ply\nformat binary_little_endian 1.0\nelement vertex 99999999999\nproperty float x\nproperty float y\nproperty float z\nend_header\n", c); }).empty());
    CHECK(!fails_with([&] { load("text.xyz", "hello\nworld\n", c); }).empty());
    CHECK(!fails_with([&] { load("count.pcd", "VERSION 0.7\nFIELDS x y z a\nSIZE 4 4 4 4\nTYPE F F F F\nCOUNT 1 1 0 0\nWIDTH 2\nHEIGHT 1\nPOINTS 2\nDATA ascii\n1 2\n3 4\n", c); }).empty());
    CHECK(!fails_with([&] { load("far.xyz", "1e30 0 0\n2e30 1 1\n", c); }).empty());      // Numbers that are too large
    // Random changes in small LAZ files. Some files open, and the others give an error.
    for (const int format : {1, 7}) {
        lazperf::writer::named_file::config cfg(lazperf::vector3(0.01, 0.01, 0.01), lazperf::vector3(0, 0, 0), 300);
        cfg.pdrf = format; cfg.minor_version = format > 5 ? 4 : 2;
        {
            lazperf::writer::named_file w(dir + "small.laz", cfg);
            for (int k = 0; k < 900; ++k) { char p[36] = {}; const int32_t v[3] = {k % 30 * 100 + k * 37 % 11, k / 30 * 100, k * 53 % 97}; std::memcpy(p, v, 12); p[14] = 0x11; p[20] = char(k * 31); p[23] = char(k * 17); w.writePoint(p); }
            w.close();
        }
        std::ifstream in(dir + "small.laz", std::ios::binary);
        const std::string whole((std::istreambuf_iterator<char>(in)), {});
        uint32_t r = 7;
        size_t opened = 0;
        for (int k = 0; k < 400; ++k) {
            std::string part = whole;
            for (int j = 0; j < 3; ++j) { r = r * 1664525u + 1013904223u; part[(r >> 4) % part.size()] = char(r >> 24); }
            opened += fails_with([&] { load("random.laz", part, c); }).empty();
        }
        CHECK(opened > 0 && opened < 400);
    }
    CHECK(!fails_with([&] { c.load(dir + "missing.ply", {}, t); }).empty());
    CHECK(!fails_with([&] { c.load(dir + "missing.laz", {}, t); }).empty());
}

// One area of a large file: the preview has some points, and the area has all of them.
static void test_area() {
    Task t;
    t.threads = 4;
    constexpr int kSide = 700;                     // 490 000 points on a map, one each 0.5 m, in rows
    const auto height = [](int x, int y) { return 100 + (x * 7 + y * 3) % 50; };
    for (const bool packed : {true, false}) {
        const std::string f = dir + (packed ? "area.laz" : "area.las");
        std::string raw(375, '\0');                // LAS 1.4 header, without compression
        const auto put = [&](size_t at, auto v) { std::memcpy(&raw[at], &v, sizeof v); };
        std::memcpy(&raw[0], "LASF", 4);
        raw[24] = 1; raw[25] = 4; raw[104] = 6;
        put(94, uint16_t(375)); put(96, uint32_t(375)); put(105, uint16_t(30)); put(247, uint64_t(kSide * kSide));
        for (size_t k = 0; k < 3; ++k) put(131 + 8 * k, 0.01);
        put(155, 500000.0); put(163, 4000000.0);
        put(179, 500349.5); put(187, 500000.0); put(195, 4000349.5); put(203, 4000000.0); put(211, 1.49); put(219, 1.0);
        lazperf::writer::named_file::config cfg(lazperf::vector3(0.01, 0.01, 0.01), lazperf::vector3(500000, 4000000, 0), 50000);
        cfg.pdrf = 6; cfg.minor_version = 4;
        lazperf::writer::named_file w(dir + "area.laz", cfg);
        for (int k = 0; k < kSide * kSide; ++k) {
            char p[30] = {};
            const int32_t v[3] = {(k % kSide) * 50, (k / kSide) * 50, height(k % kSide, k / kSide)};
            std::memcpy(p, v, 12);
            p[14] = 0x11; p[16] = char(k % 2 ? 2 : 1);
            if (packed) w.writePoint(p); else raw.append(p, 30);
        }
        w.close();
        if (!packed) std::ofstream(f, std::ios::binary) << raw;
        LoadOptions few;
        few.max_points = 10000;
        // The box: 20 m to 40 m in x, 100 m to 110 m in y. It contains 40 x 20 points.
        const auto box = [&](Cloud& c, double z, size_t most = 5000000) {
            const D3 a = D3(500019.9, 4000099.9, 0) * 1000 - c.origin, b = D3(500039.6, 4000109.6, 0) * 1000 - c.origin;
            return c.loadArea(f, D3(a.x, a.y, z), D3(b.x, b.y, z + 1), most, t);
        };
        Cloud c;
        LoadInfo i = c.load(f, few, t);
        CHECK(i.step == 49); CHECK(!i.area);
        i = box(c, 0);                             // The height of the box has no effect.
        CHECK(i.area); CHECK(i.step == 1); CHECK(i.in_file == size_t(kSide * kSide)); CHECK(c.size() == 800);
        CHECK(c.classCounts()[2] == 400);
        bool good = true;
        double far = 0;
        for (const V3& p : c.pos) {
            const D3 m = (c.origin + D3(p)) * 0.001 - D3(500000, 4000000, 0);
            const int x = int(std::lround(m.x * 2)), y = int(std::lround(m.y * 2));
            good = good && x >= 40 && x < 80 && y >= 200 && y < 220 && close(m.x, x * 0.5, 1e-4) && close(m.y, y * 0.5, 1e-4) && close(m.z, height(x, y) * 0.01, 1e-4);
            far = std::max(far, length(D3(p)));
        }
        CHECK(good); CHECK(far < 20000);           // The origin is in the area.
        box(c, -1e7);                              // An area in the area, without a new preview
        CHECK(c.size() == 800);
        // Too many points: one of 2, 4, 8 and so on. The result does not change with the number of threads.
        c.load(f, few, t);
        const auto all = [&](int threads) {
            t.threads = threads;
            D3 lo, hi;
            c.load(f, few, t);
            c.bounds(lo, hi);
            const LoadInfo r = c.loadArea(f, lo - D3(1e5, 1e5, 0), hi + D3(1e5, 1e5, 0), 20000, t);
            t.threads = 4;
            CHECK(r.step == 32); CHECK(c.size() == (size_t(kSide * kSide) + 31) / 32);
        };
        all(1); all(4);
        // An empty area gives an error, and the scan stays.
        const size_t was = c.size();
        CHECK(!fails_with([&] { c.loadArea(f, D3(1e7, 1e7, 0), D3(1e7 + 10, 1e7 + 10, 10), 1000000, t); }).empty());
        CHECK(c.size() == was);
        // After a turn, a new size and a different unit, the area stays where the user sees it.
        c.load(f, few, t);
        c.setUnit("ft");
        const D3 mid = (D3(500030, 4000105, 1) * 304.8) - c.origin;
        Affine turn;
        turn.m[0] = D3(0, -2, 0); turn.m[1] = D3(2, 0, 0); turn.m[2] = D3(0, 0, 2); turn.t = D3(5, 6, 7);
        c.transform(turn);
        const D3 at = turn(mid);
        c.loadArea(f, at - D3(3000, 6000, 0), at + D3(3000, 6000, 0), 5000000, t);
        D3 lo, hi;
        c.bounds(lo, hi);
        CHECK(c.info.unit == "ft"); CHECK(length(c.origin) == 0);
        CHECK(c.size() >= 38 * 18 && c.size() <= 42 * 22);
        CHECK(std::fabs((lo.x + hi.x) / 2 - at.x) < 400); CHECK(std::fabs((lo.y + hi.y) / 2 - at.y) < 400);
        // Undo of a movement also brings the position in the file back.
        c.load(f, few, t);
        c.transform(turn);
        c.undo();
        box(c, 0);
        CHECK(c.size() == 800);
    }
    // Other files: the box also limits the height.
    Cloud a;
    a.load(dir + "round.ply", {}, t);
    a.half({0, 0, 20}, {0, 0, 1}, Mode::Replace);
    a.half({10, 0, 0}, {1, 0, 0}, Mode::Remove);
    const size_t want = a.selected();
    D3 lo, hi;
    a.bounds(lo, hi);
    for (const char* e : {"ply", "xyz", "pcd"}) {
        Cloud b;
        LoadOptions few;
        few.unit = "mm"; few.max_points = 2000;
        CHECK(b.load(dir + "round." + e, few, t).step > 1);
        const LoadInfo i = b.loadArea(dir + "round." + e, D3(lo.x - 1, lo.y - 1, 20), D3(10, hi.y + 1, hi.z + 1), 5000000, t);
        CHECK(i.area); CHECK(i.step == 1);
        CHECK(want > 100); CHECK(b.size() + 2 >= want && b.size() <= want + 2);
        if (b.has_color) CHECK(b.rgb.size() == b.size());
    }
}

static void show(const std::string& path) {
    Task t;
    t.threads = 4;
    Cloud c;
    Clock k;
    const LoadInfo i = c.load(path, {}, t);
    const double load = k.s();
    D3 lo, hi;
    c.bounds(lo, hi);
    std::printf("%s\n  %s, unit %s (%s), %zu points in the file, %zu in memory, load %.2f s\n  size %.1f x %.1f x %.1f m, spacing %.0f mm, %zu blocks, color %d, selected %zu\n", path.c_str(), i.format.c_str(), i.unit.c_str(),
        i.unit_known ? "known" : "not known", i.in_file, c.size(), load, (hi.x - lo.x) / 1000, (hi.y - lo.y) / 1000, (hi.z - lo.z) / 1000, c.spacing(), c.blocks.size(), c.has_color, c.selected());
    for (const auto& q : c.classCounts()) std::printf("  class %d: %zu\n", q.first, q.second);
    k = {};
    const size_t n = c.markClean(t);
    std::printf("  clean: %zu points (%.2f %%), %.2f s\n", n, 100.0 * double(n) / double(c.alive()), k.s());
}

// Faults from the code review: the distance after Undo (#147) and a point that is very far away (#152)
static void test_review() {
    Task t;
    std::vector<V3> p;
    for (int i = 0; i < 60; ++i) for (int j = 0; j < 60; ++j) p.push_back({float(i), float(j), 0});
    for (int i = 0; i < 20; ++i) for (int j = 0; j < 20; ++j) p.push_back({float(100 + i), float(j), 0});
    Cloud c;
    c.set(p, {}, t);
    const double s = c.spacing();
    auto group = [&] { c.grow({0, 0, 0}, 0, Mode::Replace, t); return c.selected(); };
    CHECK(group() == 3600);
    c.clearSelection();
    CHECK(c.downsample(30, t) > 3900); CHECK(c.spacing() == 30);
    CHECK(c.undo()); CHECK(c.alive() == 4000); CHECK(c.spacing() == s); CHECK(c.redo()); CHECK(c.spacing() == 30); CHECK(c.undo()); CHECK(c.spacing() == s);
    CHECK(group() == 3600);
    c.clearSelection(); c.begin(); c.setUnit("cm"); CHECK(close(c.spacing(), 10 * s, 0.001)); c.downsample(400, t); c.end();   // A change of the size and fewer points in one step
    CHECK(c.spacing() == 400); CHECK(c.undo()); CHECK(c.spacing() == s); CHECK(c.redo()); CHECK(c.spacing() == 400);
    // Clean also selects some points at the border of this exact grid. A far point must not change that.
    Cloud flat;
    flat.set(std::vector<V3>(p.begin(), p.begin() + 3600), {}, t);
    const size_t border = flat.markClean(t);
    CHECK(border < 300);
    for (int far : {1, 5}) {
        std::vector<V3> q(p.begin(), p.begin() + 3600);
        for (int i = 0; i < far; ++i) q.push_back({5000000.f * float(i + 1), 0, i % 2 ? -7000000.f : 0});
        Cloud f;
        f.set(q, {}, t);
        CHECK(f.blocks.size() == 2 && f.blocks[0].count == 3600 && f.blocks[0].hi.x < 100);   // The display of the near points stays accurate.
        CHECK(close(f.spacing(), s, 0.5));
        CHECK(f.markClean(t) == border + size_t(far));
        for (size_t i = 0; i < f.size(); ++i) if (f.pos[i].x > 1e6f) CHECK(f.state[i] & kSelected);
        f.grow({0, 0, 0}, 0, Mode::Replace, t); CHECK(f.selected() == 3600);
        f.clearSelection(); CHECK(f.downsample(3, t) == 3600 - 400); CHECK(f.alive() == size_t(400 + far));   // All far points stay.
        CHECK(f.undo()); f.half({1000000, 0, 0}, {1, 0, 0}, Mode::Replace); CHECK(f.selected() == size_t(far)); f.erase(); CHECK(f.alive() == 3600);
        CHECK(f.markClean(t) == border);
        bool refused = false;
        try { f.downsample(1e-6, t); } catch (const Error&) { refused = true; }
        CHECK(refused);
    }
    Cloud few;
    few.set({{0, 0, 0}, {1, 0, 0}, {2, 0, 0}, {5000000, 0, 0}}, {}, t);
    few.grow({0, 0, 0}, 2, Mode::Replace, t); CHECK(few.selected() == 3);
}

// Distances to a cube with 20 mm sides. The correct value comes from a formula.
static std::vector<V3> cube(float r, int n) {   // n x n squares on each side
    std::vector<V3> out;
    for (int side = 0; side < 6; ++side) for (int i = 0; i < n; ++i) for (int j = 0; j < n; ++j) {
        const auto at = [&](int a, int b) { const float u = -r + 2 * r * float(a) / float(n), v = -r + 2 * r * float(b) / float(n), w = side % 2 ? r : -r; const float x = side % 2 ? u : v, y = side % 2 ? v : u; return side / 2 == 0 ? V3{w, x, y} : side / 2 == 1 ? V3{y, w, x} : V3{x, y, w}; };
        for (const V3& p : {at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j), at(i + 1, j + 1), at(i, j + 1)}) out.push_back(p);
    }
    return out;
}
static void test_compare() {
    Task t; t.threads = 4;
    std::mt19937 r(3);
    std::uniform_real_distribution<float> u(-16, 16);
    std::vector<V3> p;
    for (int i = 0; i < 20000; ++i) p.push_back({u(r), u(r), u(r)});
    for (float k : {10.f, 10.5f, 9.5f}) { p.push_back({k, k, k}); p.push_back({k, k, 0}); p.push_back({k, 0, 0}); }   // Corners, edges and faces
    const auto exact = [](const V3& q) {
        const double x = std::fabs(q.x) - 10, y = std::fabs(q.y) - 10, z = std::fabs(q.z) - 10, a = std::max(x, 0.0), b = std::max(y, 0.0), c = std::max(z, 0.0);
        return std::sqrt(a * a + b * b + c * c) + std::min(0.0, std::max({x, y, z}));
    };
    const auto color = [](double d) { Cloud e; Task k; e.set({{float(10 + d), 0, 0}, {0, 0, 0}}, {}, k); e.compare(cube(10, 1), k); e.compareRange(1); return e.shown(e.pos[0].x > 5 ? 0 : 1); };
    for (int n : {1, 9}) {
        Cloud c;
        c.set(p, {}, t);
        const Comparison m = c.compare(cube(10, n), t);
        double hi = -99, lo = 99, sum = 0;
        for (const V3& q : c.pos) { const double d = exact(q); hi = std::max(hi, d); lo = std::min(lo, d); sum += d; }
        CHECK(m.count == p.size()); CHECK(close(m.outside, hi, 1e-4)); CHECK(close(m.inside, lo, 1e-4)); CHECK(close(m.mean, sum / double(p.size()), 1e-3));
        CHECK(close(exact(m.outside_at.f()), hi, 1e-4)); CHECK(close(exact(m.inside_at.f()), lo, 1e-4)); CHECK(m.range == 5 || m.range == 10);
        c.compareRange(4);
        int bad = 0;   // The color tells the side and the size of each distance.
        for (size_t i = 0; i < c.size(); ++i) { const double d = exact(c.pos[i]); const Color s = c.shown(i); if (d > 0.1 && !(s.r > 60 && s.r > s.b - 21)) ++bad; if (d < -0.1 && !(s.b > 80 && s.r <= 60)) ++bad; }
        CHECK(bad == 0);
        c.half({0, 0, 0}, {1, 0, 0}, Mode::Replace); c.erase(); CHECK(c.compared()); CHECK(c.undo()); CHECK(c.compared());
        c.setUnit("cm"); CHECK(!c.compared()); CHECK(c.shown(0).r == c.rgb[0].r);   // The points moved.
        c.compare(cube(10, n), t); c.smooth(3, t); CHECK(!c.compared());
        c.compareOff();
        bool refused = false;
        try { c.compareRange(1); } catch (const Error&) { refused = true; }
        CHECK(refused); refused = false;
        try { c.compare({{0, 0, 0}, {1, 0, 0}, {2, 0, 0}}, t); } catch (const Error&) { refused = true; }   // No area
        CHECK(refused);
    }
    CHECK(color(0).g == 200 && color(0).r == 60); CHECK(color(3).r == 235); CHECK(color(-3).b == 255);
}

// A box of 60 x 40 x 20 mm with a turn around Z: after front(), its front surface points to -Y.
static void test_front() {
    std::mt19937 r(8);
    std::uniform_real_distribution<double> u(0, 1);
    std::normal_distribution<double> g(0, 0.05);
    Task t;
    t.threads = 4;
    for (double angle : {27.0, -100.0, 179.0, 0.3}) {
        const double k = angle * 3.14159265358979 / 180, cs = std::cos(k), sn = std::sin(k);
        std::vector<V3> p;
        std::vector<Color> col;
        const auto add = [&](double x, double y, double z, uint8_t side) { p.push_back(D3(cs * x - sn * y + 300, sn * x + cs * y - 80, z).f()); col.push_back({side, 0, 0}); };
        for (int i = 0; i < 8000; ++i) { add(60 * u(r), g(r), 20 * u(r), 1); add(60 * u(r), 40 + g(r), 20 * u(r), 2); }
        for (int i = 0; i < 5000; ++i) { add(g(r), 40 * u(r), 20 * u(r), 3); add(60 + g(r), 40 * u(r), 20 * u(r), 4); }
        for (int i = 0; i < 24000; ++i) add(60 * u(r), 40 * u(r), 20 + g(r), 5);
        Cloud c;
        c.set(p, col, t);
        CHECK(!fails_with([&] { c.front(t); }).empty());       // The largest surface is horizontal.
        // Select the middle of side 1.
        Affine in;
        in.m[0] = {cs, sn, 0}; in.m[1] = {-sn, cs, 0};
        in.t = D3(dot(in.m[0], D3(300, -80, 0)) + 30, dot(in.m[1], D3(300, -80, 0)), 10) * -1;
        c.box(in, {25, 1, 8}, Mode::Replace);
        D3 lo, hi;
        c.bounds(lo, hi, true);
        CHECK(c.selected() > 3000); CHECK(hi.z - lo.z < 17);
        c.front(t);
        double ax = 0, ay = 0, bx = 0, by = 0, an = 0, bn = 0, front = 0, back = 0, fn = 0, kn = 0;
        for (size_t i = 0; i < c.size(); ++i) {
            const V3 q = c.pos[i];
            if (c.rgb[i].r == 3) { ax += q.x; ay += q.y; ++an; }
            if (c.rgb[i].r == 4) { bx += q.x; by += q.y; ++bn; }
            if (c.rgb[i].r == 1) { front += q.y; ++fn; }
            if (c.rgb[i].r == 2) { back += q.y; ++kn; }
        }
        // The line between the centers of the two short sides is parallel to X.
        CHECK(std::fabs(std::atan2(by / bn - ay / an, bx / bn - ax / an)) < 0.5 * 3.14159265358979 / 180);
        CHECK(front / fn < back / kn); CHECK(close(back / kn - front / fn, 40, 0.1));
        CHECK(c.undo()); CHECK(close(c.pos[0].x, p[0].x, 1000)); CHECK(c.selected() > 3000);
    }
}

static void test_flat() {
    std::mt19937 r(5);
    std::uniform_real_distribution<double> u(0, 1);
    std::normal_distribution<double> g(0, 0.05);
    // A plate of 80 x 50 mm with a corner radius of 12, a hole of 9.98 mm and bad points
    std::vector<V3> p;
    const auto add = [&](double x, double y) { p.push_back({float(x + g(r)), float(y + g(r)), 0}); };
    const double pi = 3.14159265358979;
    for (int i = 0; i < 800; ++i) add(80 * u(r), 0);
    for (int i = 0; i < 500; ++i) add(0, 50 * u(r));
    for (int i = 0; i < 680; ++i) add(68 * u(r), 50);
    for (int i = 0; i < 380; ++i) add(80, 38 * u(r));
    for (int i = 0; i < 190; ++i) { const double a = u(r) * pi / 2; add(68 + 12 * std::cos(a), 38 + 12 * std::sin(a)); }
    for (int i = 0; i < 310; ++i) { const double a = u(r) * 2 * pi; add(25 + 4.99 * std::cos(a), 20 + 4.99 * std::sin(a)); }
    for (int i = 0; i < 300; ++i) p.push_back({float(80 * u(r)), float(50 * u(r)), 0});
    FlatFit f;
    CHECK(fitFlat(p, 40, 0.8, 2, "line", 0.2, f));
    std::printf("line: %.3f %.3f to %.3f %.3f, rms %.3f, %zu points\n", f.a.x, f.a.y, f.b.x, f.b.y, f.rms, f.used);
    CHECK(close(std::fabs(f.b.x - f.a.x), 80, 0.5)); CHECK(close(f.a.y, 0, 0.02)); CHECK(close(f.b.y, 0, 0.02));
    CHECK(fitFlat(p, 25, 25.5, 2, "circle", 0.2, f));
    std::printf("circle: %.3f at %.3f %.3f, rms %.3f, %zu points\n", f.radius, f.center.x, f.center.y, f.rms, f.used);
    CHECK(close(f.radius, 4.99, 0.02)); CHECK(close(f.center.x, 25, 0.02)); CHECK(close(f.center.y, 20, 0.02)); CHECK(close(f.span, 2 * pi, 1e-9));
    CHECK(fitFlat(p, 68 + 12.5 * std::cos(0.8), 38 + 12.5 * std::sin(0.8), 2, "arc", 0.2, f));
    std::printf("arc: %.3f at %.3f %.3f, %.1f to %.1f degrees, rms %.3f, %zu points\n", f.radius, f.center.x, f.center.y, f.start * 180 / pi, (f.start + f.span) * 180 / pi, f.rms, f.used);
    CHECK(close(f.radius, 12, 0.15)); CHECK(close(f.center.x, 68, 0.15)); CHECK(close(f.center.y, 38, 0.15)); CHECK(close(std::remainder(f.start, 2 * pi), 0, 0.25)); CHECK(close(f.span, pi / 2, 0.45));
    CHECK(close(length(f.a - f.center), f.radius, 1e-6)); CHECK(close(length(f.b - f.center), f.radius, 1e-6));
    CHECK(!fitFlat(p, 40, 0.5, 2, "circle", 0.2, f));       // A straight side is not a circle.
    CHECK(!fitFlat(p, 200, 200, 2, "line", 0.2, f));       // No points here
    CHECK(!fitFlat({}, 0, 0, 2, "line", 0.2, f));
    // An arc that goes across 180 degrees
    p.clear();
    for (int i = 0; i < 500; ++i) { const double a = pi * (0.75 + 0.6 * u(r)); add(10 * std::cos(a), 10 * std::sin(a)); }
    CHECK(fitFlat(p, -10, 0, 2, "arc", 0.2, f));
    CHECK(close(f.radius, 10, 0.06)); CHECK(close(f.span, pi * 0.6, 0.05)); CHECK(close(f.a.x, 10 * std::cos(pi * 0.75), 0.2)); CHECK(close(f.b.y, 10 * std::sin(pi * 1.35), 0.2));
    // Time for the usual maximum number of points
    while (p.size() < 6000) p.push_back({float(80 * u(r)), float(50 * u(r)), 0});
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < 20; ++i) fitFlat(p, -10, 0, 2, "arc", 0.2, f);
    std::printf("time: %.2f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() / 20);
}

// The user points to one place of a surface, without a selection.
static void test_fit_at() {
    std::mt19937 r(9);
    std::uniform_real_distribution<double> u(0, 1);
    std::normal_distribution<double> g(0, 0.05);
    // A plate of 80 x 50 x 6 mm with holes of 8 and 12 mm, half a ball of 20 mm on it, and bad points
    const double pi = 3.14159265358979;
    struct Hole { double x, y, r; } hole[2] = {{20, 25, 4}, {60, 25, 6}};
    std::vector<V3> p;
    const auto add = [&](double x, double y, double z) { p.push_back(D3(x + g(r), y + g(r), z + g(r)).f()); };
    const auto rest = [&](double x, double y, bool top) { for (const Hole& h : hole) if (std::hypot(x - h.x, y - h.y) < h.r) return false; return !top || std::hypot(x - 40, y - 12) > 10; };
    for (int i = 0; i < 24000; ++i) { const double x = 80 * u(r), y = 50 * u(r); if (rest(x, y, i % 2)) add(x, y, i % 2 ? 6 : 0); }
    for (int i = 0; i < 4700; ++i) { const double l = 260 * u(r), z = 6 * u(r); l < 80 ? add(l, 0, z) : l < 160 ? add(l - 80, 50, z) : l < 210 ? add(0, l - 160, z) : add(80, l - 210, z); }
    for (const Hole& h : hole) for (int i = 0; i < h.r * 113; ++i) { const double a = 2 * pi * u(r); add(h.x + h.r * std::cos(a), h.y + h.r * std::sin(a), 6 * u(r)); }
    for (int i = 0; i < 1900; ++i) { const double a = 2 * pi * u(r), z = u(r), k = std::sqrt(1 - z * z); add(40 + 10 * k * std::cos(a), 12 + 10 * k * std::sin(a), 6 + 10 * z); }
    for (int i = 0; i < 300; ++i) add(90 * u(r) - 5, 60 * u(r) - 5, 30 * u(r) - 5);
    Cloud c;
    Task t;
    c.set(p, {}, t);
    for (const Hole& h : hole) for (const double a : {0.3, 2.0, 4.0}) {
        const Clock k;
        const FitResult f = c.fitAt("cylinder", {h.x + h.r * std::cos(a), h.y + h.r * std::sin(a), 3}, 0, t);
        std::printf("hole: radius %.3f at %.2f %.2f, axis z %.4f, length %.2f, rms %.3f, %zu points, %.2f s\n", f.radius, f.point.x, f.point.y, f.dir.z, f.length, f.rms, f.used, k.s());
        CHECK(close(f.radius, h.r, 0.05)); CHECK(close(f.point.x, h.x, 0.1)); CHECK(close(f.point.y, h.y, 0.1)); CHECK(std::fabs(f.dir.z) > 0.998); CHECK(close(f.length, 6, 0.6));
    }
    FitResult f = c.fitAt("sphere", {40, 12, 16}, 0, t);
    std::printf("ball: radius %.3f at %.2f %.2f %.2f, %zu points\n", f.radius, f.point.x, f.point.y, f.point.z, f.used);
    CHECK(close(f.radius, 10, 0.05)); CHECK(close(f.point.z, 6, 0.1));
    f = c.fitAt("plane", {10, 40, 6}, 0, t); CHECK(std::fabs(f.dir.z) > 0.9999); CHECK(close(f.point.z, 6, 0.05)); CHECK(f.used > 9000 && f.used < 13500);
    f = c.fitAt("plane", {30, 0, 3}, 0, t); CHECK(std::fabs(f.dir.y) > 0.999); CHECK(close(f.point.y, 0, 0.05));
    CHECK(!fails_with([&] { c.fitAt("cylinder", {10, 40, 6}, 0, t); }).empty());      // A flat place is not a cylinder.
    CHECK(!fails_with([&] { c.fitAt("sphere", {10, 40, 6}, 0, t); }).empty());
    CHECK(c.selected() == 0 && !c.canUndo());
    t.stop = true; CHECK(fails_with([&] { c.fitAt("cylinder", {24, 25, 3}, 0, t); }).find("stopped") != std::string::npos);
}

// A closed surface, also where the scan has no points
static void test_surface() {
    std::mt19937 r(5);
    std::uniform_real_distribution<double> u(0, 1);
    std::normal_distribution<double> g(0, 0.05);
    const double pi = 3.14159265358979;
    // Each edge must have exactly two triangles, with opposite directions.
    const auto closed = [](const Skin& s) {
        std::map<std::pair<uint32_t, uint32_t>, int> e;
        for (size_t i = 0; i < s.tri.size(); i += 3) for (size_t k = 0; k < 3; ++k) ++e[{s.tri[i + k], s.tri[i + (k + 1) % 3]}];
        for (const auto& q : e) { const auto o = e.find({q.first.second, q.first.first}); if (q.second != 1 || o == e.end() || o->second != 1) return false; }
        return !e.empty();
    };
    const auto ball = [&](size_t n, double cut) {
        std::vector<V3> p;
        while (p.size() < n) { const double z = 2 * u(r) - 1, a = 2 * pi * u(r), k = std::sqrt(1 - z * z); if (z > cut) p.push_back(D3(40 * k * std::cos(a) + g(r) + 7, 40 * k * std::sin(a) + g(r), 40 * z + g(r)).f()); }
        return p;
    };
    Cloud c; Task t; t.threads = 2;
    SurfaceOptions o;
    const double full = 4 * pi / 3 * 64000;
    c.set(ball(60000, -2), {}, t);
    Clock k;
    Skin s = c.surface(o, t);
    std::printf("surface: %zu triangles, step %.2f, volume %.4f, empty %.3f, %.2f s, %zu MB\n", s.tri.size() / 3, s.step, s.volume / full, s.empty / s.area, k.s(), s.memory >> 20);
    CHECK(closed(s)); CHECK(close(s.volume / full, 1, 0.01)); CHECK(s.pieces == 1); CHECK(s.empty == 0); CHECK(close(s.area, 4 * pi * 1600, 200));
    CHECK(s.away.size() == s.pos.size() && s.normals().size() == s.pos.size());
    double worst = 0;
    for (const V3& p : s.pos) worst = std::max(worst, std::fabs(length(D3(p) - D3(7, 0, 0)) - 40));
    CHECK(worst < 0.3);
    // A ball that stood on a table: the bottom has no points. The app shows this area.
    c.set(ball(60000, -0.6), {}, t);
    s = c.surface(o, t);
    { float z = 0; for (const V3& p : s.pos) if (std::hypot(p.x - 7, p.y) < 3) z = std::min(z, p.z); std::printf("hole: volume %.0f, middle at %.2f\n", s.volume, z); CHECK(z < -22); }
    CHECK(closed(s)); CHECK(s.pieces == 1); CHECK(s.empty / s.area > 0.08 && s.empty / s.area < 0.25);
    for (size_t i = 0; i < s.pos.size(); ++i) if (s.away[i] > s.limit) CHECK(s.pos[i].z < -20);
    o.flat = true;
    const Skin f = c.surface(o, t);
    float low = 0; for (const V3& p : f.pos) low = std::min(low, p.z);
    std::printf("flat: volume %.0f, bottom %.2f\n", f.volume, low);
    CHECK(closed(f)); CHECK(close(low, -24, 0.4)); CHECK(s.volume > f.volume && s.volume < full); for (const V3& p : f.pos) CHECK(p.z < low + 0.01 || p.z > low + 0.2 || std::hypot(p.x - 7, p.y) > 30);   // No dent in the bottom CHECK(close(f.volume, pi * 64 * 64 * (120 - 64) / 3, 1500));
    o.flat = false;
    // A box with thin walls that is open at the top: the inside must stay empty.
    std::vector<V3> p;
    const auto wall = [&](double x0, double x1, double y0, double y1, double z0, double z1) {
        const D3 d(x1 - x0, y1 - y0, z1 - z0);
        for (int i = 0; i < int((d.x * d.y + d.y * d.z + d.x * d.z) * 6); ++i) p.push_back(D3(x0 + d.x * u(r), y0 + d.y * u(r), z0 + d.z * u(r)).f());
    };
    wall(0, 60, 0, 40, 0, 0); wall(3, 57, 3, 37, 3, 3);
    for (const double x : {0.0, 60.0}) wall(x, x, 0, 40, 0, 30);
    for (const double y : {0.0, 40.0}) wall(0, 60, y, y, 0, 30);
    for (const double x : {3.0, 57.0}) wall(x, x, 3, 37, 3, 30);
    for (const double y : {3.0, 37.0}) wall(3, 57, y, y, 3, 30);
    wall(0, 3, 0, 40, 30, 30); wall(57, 60, 0, 40, 30, 30); wall(3, 57, 0, 3, 30, 30); wall(3, 57, 37, 40, 30, 30);
    c.set(p, {}, t);
    s = c.surface(o, t);
    const double box = 60 * 40 * 30 - 54 * 34 * 27;
    std::printf("open box: volume %.3f, %zu pieces, empty %.3f\n", s.volume / box, s.pieces, s.empty / s.area);
    CHECK(closed(s)); CHECK(s.pieces == 1); CHECK(close(s.volume / box, 1, 0.05));
    // A cup with few points: from the bottom, only a small part of the directions goes out of the cup.
    for (const int n : {15000, 30000}) {
        p.clear();
        const auto disc = [&](double r0, double r1, double z) { const double q = std::sqrt(r0 * r0 + (r1 * r1 - r0 * r0) * u(r)), a = 2 * pi * u(r); p.push_back(D3(q * std::cos(a), q * std::sin(a), z).f()); };
        const auto tube = [&](double q, double z0, double z1) { const double a = 2 * pi * u(r); p.push_back(D3(q * std::cos(a), q * std::sin(a), z0 + (z1 - z0) * u(r)).f()); };
        const double part[5] = {900, 676, 224, 4200, 3380}, all = 9380;   // The areas, divided by pi: under, floor, rim, outside, inside
        for (int i = 0; i < n; ++i) { double k = u(r) * all; int j = 0; while (j < 4 && k > part[j]) k -= part[j++]; j == 0 ? disc(0, 30, 0) : j == 1 ? disc(0, 26, 5) : j == 2 ? disc(26, 30, 70) : j == 3 ? tube(30, 0, 70) : tube(26, 5, 70); }
        c.set(p, {}, t); s = c.surface(o, t);
        const double cup = pi * (900 * 70 - 676 * 65);
        std::printf("cup with %d points: volume %.3f\n", n, s.volume / cup);
        CHECK(closed(s)); CHECK(s.pieces == 1); CHECK(close(s.volume / cup, 1, 0.04));
    }
    // Few points, a small area of the memory, an open sheet, and errors
    c.set(ball(500, -2), {}, t); s = c.surface(o, t); CHECK(closed(s)); CHECK(close(s.volume / full, 1, 0.08)); CHECK(s.step > 2);
    c.set(ball(200000, -2), {}, t); o.detail = 512; s = c.surface(o, t); CHECK(s.memory <= 200u << 20); CHECK(closed(s)); CHECK(close(s.volume / full, 1, 0.01));
    o.detail = 64; p.clear();
    for (int i = 0; i < 20000; ++i) { const double x = 80 * u(r), y = 80 * u(r); p.push_back(D3(x, y, 4 * std::sin(x / 10)).f()); }
    c.set(p, {}, t); s = c.surface(o, t); CHECK(closed(s)); CHECK(s.volume > 0);
    c.set(ball(50, -2), {}, t); CHECK(!fails_with([&] { c.surface(o, t); }).empty());
    c.set(std::vector<V3>(500, V3{1, 2, 3}), {}, t); CHECK(!fails_with([&] { c.surface(o, t); }).empty());
    c.set(ball(5000, -2), {}, t); t.stop = true; CHECK(fails_with([&] { c.surface(o, t); }).find("stopped") != std::string::npos);
}

int main(int n, char** a) {
    if (n > 1) {
        for (int i = 1; i < n; ++i) try { show(a[i]); } catch (const Error& e) { std::printf("%s\n  ERROR: %s\n", a[i], e.what()); }
        return 0;
    }
    char d[] = "/tmp/cloud_testsXXXXXX";
    if (!mkdtemp(d)) return 1;
    dir = std::string(d) + "/";
    try { test_filters(); test_select(); test_fit(); test_change(); test_hidden(); test_files(); test_area(); test_review(); test_compare(); test_front(); test_flat(); test_fit_at(); test_surface(); }
    catch (const std::exception& e) { std::printf("FAIL: %s\n", e.what()); ++fails; }
    std::printf("%d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
