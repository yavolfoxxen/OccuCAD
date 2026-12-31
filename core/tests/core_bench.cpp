// SPDX-License-Identifier: LGPL-2.1-or-later
// Measures the time of the slow operations of the core. Compare the numbers before and after a change on the same PC.
// Usage: core_bench
#include "session.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <functional>
using namespace vrcad;
static json ok(Session& s, const json& c) {
    json r = s.exec(c);
    if (!r["ok"].get<bool>()) { std::printf("ERROR %s -> %s\n", c.dump().substr(0, 200).c_str(), r.dump().c_str()); std::exit(1); }
    return r;
}
// Prints the median time of n runs.
static void run(const char* name, int n, const std::function<void(int)>& f) {
    std::vector<double> t;
    for (int i = 0; i < n; ++i) {
        auto a = std::chrono::steady_clock::now(); f(i);
        t.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count());
    }
    std::sort(t.begin(), t.end());
    std::printf("%-46s %9.3f ms   (longest %.3f)\n", name, t[t.size() / 2], t.back());
}
// A sketch with n rectangles and n circles. Each one has its own position and size.
static int sketch(Session& s, int n, const char* plane = "XY") {
    int id = ok(s, {{"cmd", "sketch.begin"}, {"plane", plane}})["sketch"];
    for (int i = 0; i < n; ++i) {
        double x = 30.0 * (i % 5), y = 30.0 * (i / 5);
        auto r = ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{x, y}, {x + 20, y + 20}}}})["ids"];
        ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", {{"geo", r[0]}, {"pos", 0}}}, {"expr", "20"}});
        ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{x + 10, y + 10}, {x + 14, y + 10}}}});
    }
    return id;
}
int main() {
    {
        Session s; for (int i = 0; i < 9; ++i) { sketch(s, 5); ok(s, {{"cmd", "sketch.close"}}); }
        int id = sketch(s, 10); s.wait();
        auto g = s.state()["sketches"][std::to_string(id)]["geos"]; int line = g[0]["id"], circle = g[4]["id"];
        std::printf("10 sketches. The open sketch has %d curves.\n", (int)g.size());
        run("state", 50, [&](int) { std::map<int, std::shared_ptr<const json>> m; s.state(&m); });
        run("state after a drag", 50, [&](int i) { ok(s, {{"cmd", "sketch.drag"}, {"live", true}, {"geo", circle}, {"pos", 3}, {"to", {10 + 0.01 * i, 10}}}); std::map<int, std::shared_ptr<const json>> m; s.state(&m); });
        run("sketch.drag", 50, [&](int i) { ok(s, {{"cmd", "sketch.drag"}, {"live", true}, {"geo", line}, {"pos", 1}, {"to", {0.01 * i, 0}}}); });
        run("sketch.snap", 200, [&](int i) { ok(s, {{"cmd", "sketch.snap"}, {"point", {40 + 0.1 * i, 40}}, {"radius", 3}, {"mask", 511}, {"grid", 1}, {"anchor", {0, 0}}}); });
        run("sketch.add of a line with two snaps", 20, [&](int i) {
            ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{0, 0}, {30.0 * (i % 5), 30}}}, {"refs", {{{"geo", -1}, {"pos", 1}}, {{"geo", g[25]["id"]}, {"pos", 1}}}}});
            ok(s, {{"cmd", "undo"}});
        });
        run("sketch.constrain", 20, [&](int) {
            ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", {{"geo", g[1]["id"]}, {"pos", 0}}}, {"expr", "21"}}); ok(s, {{"cmd", "undo"}});
        });
        run("var.set", 10, [&](int i) { ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", std::to_string(i)}}); });
    }
    {
        Session s; int id = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"];
        ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{0, 0}, {120, 120}}}});
        for (int i = 0; i < 100; ++i) ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{7 + 11.7 * (i % 10), 7 + 11.7 * (i / 10)}, {10 + 11.7 * (i % 10), 7 + 11.7 * (i / 10)}}}});
        int pad = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", id}, {"length", "10"}})["feature"];
        auto r = s.wait(); int edges = (int)r->bodies.begin()->second.mesh->edges.size();
        std::printf("Plate with 100 holes: %d edges, %d triangles.\n", edges, (int)r->bodies.begin()->second.mesh->triFace.size());
        run("pad, new length", 5, [&](int i) { ok(s, {{"cmd", "feature.edit"}, {"feature", pad}, {"length", std::to_string(11 + i)}}); s.wait(); });
        json top = json::array(); for (int e : s.wait()->bodies.begin()->second.mesh->edgeIds) if ((int)top.size() < 100) top.push_back(e);
        auto shape = s.wait()->bodies.begin()->second.shape;
        run("edgeSig, 100 edges", 5, [&](int) { for (int e : top) edgeSig(shape, e); });
        EdgeSig q = edgeSig(shape, top[50]); q.count = 0;
        run("findEdge after a change of the model", 5, [&](int) { findEdge(shape, q); });
        run("pickEdge", 200, [&](int i) { s.pickEdge(pad, {0.5 * i, 7, 15}, 2); });
        run("fillet of 4 edges", 3, [&](int) {
            json e = json::array(); auto b = s.wait(); auto& m = *b->bodies.begin()->second.mesh;
            for (size_t k = 0; k < m.edges.size(); ++k) if (m.edges[k].size() == 6 && std::abs(m.edges[k][2] - m.edges[k][5]) > 5) e.push_back(m.edgeIds[k]);
            ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"edges", e}, {"radius", "1"}}); s.wait(); ok(s, {{"cmd", "undo"}}); s.wait();
        });
    }
    {
        Session s; ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "100"}, {"y", "100"}, {"z", "10"}});
        for (int i = 0; i < 20; ++i) ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "4"}, {"height", "20"}, {"at", {-40 + 20.0 * (i % 5), -40 + 20.0 * (i / 5), 0}}, {"op", i % 2 ? "cut" : "add"}});
        s.wait(); int last = s.state()["features"].back()["id"];
        std::printf("Box with 20 cylinders.\n");
        run("change of the last feature", 5, [&](int i) { ok(s, {{"cmd", "feature.edit"}, {"feature", last}, {"radius", std::to_string(3 + 0.1 * i)}}); s.wait(); });
        run("change of the first feature", 3, [&](int i) { ok(s, {{"cmd", "feature.edit"}, {"feature", 1}, {"z", std::to_string(11 + i)}}); s.wait(); });
        run("feature.rename (no solid changes)", 20, [&](int i) { ok(s, {{"cmd", "feature.rename"}, {"feature", last}, {"name", "a" + std::to_string(i)}}); });
    }
}
