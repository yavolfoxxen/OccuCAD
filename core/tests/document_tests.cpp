// SPDX-License-Identifier: LGPL-2.1-or-later
// The document: sizes, variables, undo, the history, kept results and the second thread.
#include "core_tests.h"
static void expressions() {
    std::map<std::string, double> v{{"w", 10}}, o; double x; std::string e;
    CHECK(evalExpr("w/2 + 3 mm", v, x, e)); NEAR(x, 8, 1e-12);
    CHECK(evalExpr("-2^2 + 1 in", v, x, e)); NEAR(x, 21.4, 1e-12);
    CHECK(evalExpr("2 in", v, x, e)); NEAR(x, 50.8, 1e-12);
    CHECK(evalExpr("-2.5 in", v, x, e)); NEAR(x, -63.5, 1e-12);
    CHECK(evalExpr("(1/2) * 1 in", v, x, e)); NEAR(x, 12.7, 1e-12);   // The interface writes this for a calculation in inches.
    CHECK(evalExpr("2*(1+3)*sin(30)", v, x, e)); NEAR(x, 4, 1e-12);
    for (auto [t, y] : std::vector<std::pair<const char*, double>>{{"floor(4.7)", 4}, {"floor(-4.2)", -5}, {"floor((0.1+0.2)*10)", 3}, {"ceil (4.2)", 5}, {"round(4.5)", 5}, {"round(-4.5)", -5}, {"max(w / 4, 5, 3)", 5}, {"min(w, 1 in)", 10}, {"2*max(1,2)+1", 5}}) { CHECK(evalExpr(t, v, x, e)); NEAR(x, y, 1e-12); }
    CHECK(!evalExpr("max(3)", v, x, e)); CHECK(!evalExpr("floor(3, 4)", v, x, e)); CHECK(!evalExpr("max(3,)", v, x, e)); CHECK(validName("max")); CHECK(newFunction("2 * max (1, 2)")); CHECK(!newFunction("max + floor2(1)"));
    {   // A variable with the name of a function, the version of the file, and the number of copies
        Session s; ok(s, {{"cmd", "var.set"}, {"name", "max"}, {"expr", "47"}}); ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "max"}, {"y", "5"}, {"z", "5"}}); s.wait();
        ok(s, {{"cmd", "save"}, {"path", "func.vrcad"}}); json j; std::ifstream("func.vrcad") >> j; CHECK(j["version"] < 14);
        ok(s, {{"cmd", "var.set"}, {"name", "n"}, {"expr", "max(floor(max / 10), 2)"}}); ok(s, {{"cmd", "save"}, {"path", "func.vrcad"}}); std::ifstream("func.vrcad") >> j; CHECK(j["version"] == 15);
        ok(s, {{"cmd", "var.rename"}, {"name", "max"}, {"new_name", "wide"}}); for (auto& q : s.state()["variables"]) if (q["name"] == "n") { CHECK(q["expr"] == "max(floor(wide / 10), 2)"); NEAR(q["value"], 4, 1e-9); }
    }
    CHECK(!evalExpr("", v, x, e)); CHECK(!evalExpr("1/0", v, x, e)); CHECK(!evalExpr("q", v, x, e)); CHECK(!evalExpr("1..2", v, x, e)); CHECK(!evalExpr("(1", v, x, e)); CHECK(!evalExpr("3 4", v, x, e));
    CHECK(!evalExpr(std::string(100000, '('), v, x, e)); CHECK(!evalExpr(std::string(100000, '-'), v, x, e));
    CHECK(evalVariables({{"a", "b*2"}, {"b", "3"}}, o, e)); NEAR(o["a"], 6, 1e-12);
    CHECK(!evalVariables({{"a", "b"}, {"b", "a"}}, o, e)); CHECK(!validName("1a")); CHECK(validName("a_1"));
}
static void marker() {   // A marker in the history
    Session s; auto box = [&](double x, double size) { return (int)ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", size}, {"y", size}, {"z", size}, {"at", {x, 0, 0}}})["feature"]; };
    auto mark = [&](int f) { ok(s, {{"cmd", "history.marker"}, {"feature", f}}); }; auto at = [&] { const json z = s.state(); return z["marker"].get<int>(); };
    auto order = [&] { const json z = s.state(); std::vector<int> v; for (auto& f : z["features"]) v.push_back(f["id"]); return v; };
    int a = box(0, 10), b = box(100, 20), c = box(200, 30); NEAR(vol(s), 36000, 1e-3); CHECK(at() == 0);
    mark(a); NEAR(vol(s), 1000, 1e-6); CHECK(at() == a); mark(0); NEAR(vol(s), 36000, 1e-3); CHECK(s.wait()->cached == 3);   // The steps after the marker stay in memory.
    mark(a); ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"x", "20"}}); NEAR(vol(s), 2000, 1e-6); mark(0); NEAR(vol(s), 37000, 1e-3); ok(s, {{"cmd", "undo"}}); ok(s, {{"cmd", "undo"}}); NEAR(vol(s), 1000, 1e-6); CHECK(at() == a);
    int d = box(300, 10); CHECK(at() == d); NEAR(vol(s), 2000, 1e-6); CHECK((order() == std::vector<int>{a, d, b, c}));      // A new feature goes to the marker.
    int k = profile(s, "XY", {{"kind", "circle"}, {"points", {{0, 0}}}, {"radius", "2"}}); CHECK(at() == k);
    CHECK(!s.exec({{"cmd", "feature.add"}, {"type", "mirror"}, {"source", b}})["ok"].get<bool>());                             // A feature after the marker
    int h = ok(s, {{"cmd", "feature.add"}, {"type", "pocket"}, {"sketch", k}, {"through", true}, {"reversed", true}})["feature"]; noErrors(s); NEAR(vol(s), 2000 - 40 * PI, 1e-3);
    mark(a); CHECK(!s.exec({{"cmd", "sketch.open"}, {"sketch", k}})["ok"].get<bool>()); CHECK(!s.exec({{"cmd", "feature.show_before"}, {"feature", h}})["ok"].get<bool>());
    mark(k); ok(s, {{"cmd", "sketch.open"}, {"sketch", k}}); mark(a); { const json z = s.state(); CHECK(z["active_sketch"] == 0); }
    ok(s, {{"cmd", "save"}, {"path", "marker.vrcad"}}); { Session z; ok(z, {{"cmd", "load"}, {"path", "marker.vrcad"}}); NEAR(vol(z), 1000, 1e-6); ok(z, {{"cmd", "history.marker"}, {"feature", 0}}); NEAR(vol(z), 37000 - 40 * PI, 1e-3); }
    ok(s, {{"cmd", "export_stl"}, {"path", "marker.stl"}}); CHECK(std::filesystem::file_size("marker.stl") == 84 + 12 * 50);   // Only the visible box
    // Move and delete. The set of visible features stays the same, except the feature that moves.
    mark(d); ok(s, {{"cmd", "feature.move"}, {"feature", d}, {"before", a}}); CHECK(at() == a); NEAR(vol(s), 2000, 1e-6);
    ok(s, {{"cmd", "feature.move"}, {"feature", d}, {"before", 0}}); CHECK(at() == a); NEAR(vol(s), 1000, 1e-6); ok(s, {{"cmd", "feature.move"}, {"feature", d}, {"before", a}}); CHECK(at() == a); NEAR(vol(s), 2000, 1e-6);
    ok(s, {{"cmd", "feature.move"}, {"feature", d}, {"before", k}}); CHECK(at() == d); NEAR(vol(s), 2000, 1e-6);
    ok(s, {{"cmd", "feature.delete"}, {"feature", d}}); CHECK(at() == a); mark(c); CHECK(at() == 0); mark(a); ok(s, {{"cmd", "new"}}); CHECK(at() == 0); CHECK(s.wait()->bodies.empty());
}
static void stops() {   // A new command, a time limit and a memory limit stop a slow feature (#257)
    auto fill = [](Session& s) {   // Long cylinders that all cross each other. Together they need many seconds.
        ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "10"}, {"y", "10"}, {"z", "10"}, {"op", "new"}}); s.wait();
        ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "3"}, {"height", "100"}, {"at", {0, 0, 0}}, {"op", "new"}}); s.wait();
        ok(s, {{"cmd", "feature.add"}, {"type", "polar"}, {"source", 2}, {"axis", "X"}, {"count", "150"}, {"angle", "360"}});
    };
    auto now = [] { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); };
    {
        Session s; fill(s); const double t0 = now(); while (s.calculating() > 0 && now() - t0 < 0.5) std::this_thread::sleep_for(std::chrono::milliseconds(10));
        CHECK(s.calculating() > 0.4);
        { const double t = now(); json e = s.exec({{"cmd", "export"}, {"path", "stop.step"}}); CHECK(now() - t < 6); if (e["ok"] == false) CHECK(e["error"].get<std::string>().find("Try again") != std::string::npos); }   // An export does not stop the picture for a long time.
        const double t = now(); ok(s, {{"cmd", "undo"}}); auto r = s.wait();
        std::printf("  stop after %.2f s\n", now() - t); CHECK(now() - t < 3); CHECK(r->errors.empty()); CHECK(r->bodies.size() == 2); CHECK(s.calculating() == 0);
    }
    {   // A stop during the calculation of the triangles must not leave a solid without triangles.
        Session s; ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "10"}, {"y", "10"}, {"z", "10"}, {"op", "new"}}); int empty = 0;
        for (int i = 0; i < 300; ++i) {
            ok(s, {{"cmd", "feature.edit"}, {"feature", 1}, {"x", std::to_string(10 + i % 7)}}); std::this_thread::sleep_for(std::chrono::microseconds(20 * (i % 60)));
            ok(s, {{"cmd", "var.set"}, {"name", "a"}, {"expr", std::to_string(i)}}); for (auto& [id, b] : s.wait()->bodies) empty += b.mesh->tri.empty();
        }
        CHECK(empty == 0);
    }
    double few;   // The time for two copies. The emulator needs more time than a PC.
    { Session s; fill(s); ok(s, {{"cmd", "feature.edit"}, {"feature", 3}, {"count", "2"}}); s.wait(); const double t = now(); ok(s, {{"cmd", "feature.edit"}, {"feature", 3}, {"count", "3"}}); s.wait(); few = now() - t; }
    for (bool memory : {false, true}) {
        Session s; if (memory) { s.limits.megabytes = 20; s.limits.seconds = 2000; } else s.limits.seconds = few * 3 + 0.3;
        fill(s); const double t = now(), had = memoryUsed(); auto r = s.wait(); std::printf("  %s limit: %.2f s, %.0f MB, %s\n", memory ? "memory" : "time", now() - t, memoryUsed() - had, r->errors.count(3) ? r->errors.at(3).c_str() : "no error"); CHECK(now() - t < 8 + 60 * few); CHECK(r->bodies.size() == 2);   // The solids from before the feature stay.
        CHECK(r->errors.count(3) && r->errors.at(3).find(memory ? "too much memory" : "too much time") != std::string::npos);
        ok(s, {{"cmd", "feature.edit"}, {"feature", 3}, {"count", "2"}}); r = s.wait(); if (!memory) CHECK(r->errors.empty());   // A simpler feature operates again.
    }
}
static void reports() {   // Bugs from the code review: #116, #118, #119, #120, #122, #123, #135, #136
    std::map<std::string, double> v{{"w", 10}}; std::string e; double x = 0;
    for (auto [t, y] : std::vector<std::pair<const char*, double>>{{"1/2 in", 12.7}, {"3/8 in", 9.525}, {"3/8in", 9.525}, {"1 1/2 in", 38.1}, {"-1/2 in", -12.7}, {"2*1/2 in", 25.4}, {"1 in + 1/2 in", 38.1}, {"w/2", 5}, {"10/2", 5}, {"25.4 mm/1 in", 1}, {"1/2 cm", 5}, {"(1/2)*1 in", 12.7}, {"1/2 + 1 in", 25.9}, {"12/w", 1.2}, {"100/(1/2 in)", 100 / 12.7}, {"1 3/4 in*2", 88.9}, {"w/2 in", 10 / 50.8}}) { CHECK(evalExpr(t, v, x, e)); if (std::fabs(x - y) > 1e-9) std::printf("  %s\n", t); NEAR(x, y, 1e-9); }
    for (const char* t : {"1 1/2", "1/0 in", "1.5 1/2 in", "1/2 foot"}) CHECK(!evalExpr(t, v, x, e));
    for (const char* n : {"sin", "cos", "tan", "sqrt", "abs", "pi"}) CHECK(!validName(n)); CHECK(validName("sinus"));
    auto box = [](Session& s, double at, json more = json::object()) { json c = {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "10"}, {"at", {at, 0, 0}}}; c.update(more); return (int)ok(s, c)["feature"]; };
    auto error = [](Session& s, int f) { auto r = s.wait(); auto it = r->errors.find(f); return it == r->errors.end() ? std::string() : it->second; };
    {   // Redo operates after sketch.open and sketch.close. The solid is correct after a pull.
        Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; int c = ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}}}, {"radius", "10"}, {"refs", {{{"geo", -1}, {"pos", 1}}}}})["ids"][0]; ok(s, {{"cmd", "sketch.close"}});
        ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "10"}}); NEAR(vol(s), 1000 * PI, 1e-2);
        ok(s, {{"cmd", "undo"}}); ok(s, {{"cmd", "sketch.open"}, {"sketch", k}}); ok(s, {{"cmd", "sketch.close"}}); ok(s, {{"cmd", "redo"}}); NEAR(vol(s), 1000 * PI, 1e-2);
        ok(s, {{"cmd", "sketch.open"}, {"sketch", k}}); ok(s, {{"cmd", "group.begin"}}); for (double r : {12.0, 16.0, 20.0}) ok(s, {{"cmd", "sketch.drag"}, {"geo", c}, {"pos", 0}, {"to", {r, 0}}, {"live", true}}); ok(s, {{"cmd", "group.end"}}); NEAR(vol(s), 4000 * PI, 1e-2);
        for (double r : {12.0, 15.0}) ok(s, {{"cmd", "sketch.drag"}, {"geo", c}, {"pos", 0}, {"to", {r, 0}}, {"live", true}}); ok(s, {{"cmd", "sketch.close"}}); NEAR(vol(s), 2250 * PI, 1e-2);
        const auto old = s.wait()->serial; ok(s, {{"cmd", "feature.rename"}, {"feature", k}, {"name", "Base"}}); CHECK(s.wait()->serial > old);   // The app saves the part after a new result.
    }
    {   // The operation can change later.
        Session s; int a = box(s, 0); int b = box(s, 100, {{"op", "new"}}); int k = profile(s, "XY", {{"kind", "circle"}, {"points", {{0, 0}}}, {"radius", "3"}}); int f = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "30"}, {"op", "new"}})["feature"]; CHECK(s.wait()->bodies.size() == 3);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"op", "cut"}}); noErrors(s); NEAR(vol(s, a), 4000 - 90 * PI, 1e-2); NEAR(vol(s, b), 4000, 1e-6);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"op", "add"}}); noErrors(s); NEAR(vol(s, a), 4000 + 180 * PI, 1e-2); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"op", "new"}}); CHECK(s.wait()->bodies.size() == 3);
        int c = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "3"}, {"height", "10"}, {"at", {5, 5, 0}}, {"op", "new"}})["feature"]; ok(s, {{"cmd", "feature.delete"}, {"feature", f}});
        ok(s, {{"cmd", "feature.edit"}, {"feature", c}, {"op", "cut"}}); noErrors(s); NEAR(vol(s, a), 4000 - 90 * PI, 1e-2); NEAR(vol(s, b), 4000, 1e-6);
        int d = box(s, 0, {{"x", "4"}, {"y", "4"}, {"z", "20"}}); noErrors(s); CHECK(vol(s, a) > 4000 - 90 * PI + 100); NEAR(vol(s, b), 4000, 1e-6); (void)d;
    }
    {   // The solid of the corners is the solid that changes.
        Session s; int a = box(s, 0); int b = box(s, 100, {{"op", "new"}}); s.wait(); int k = ok(s, {{"cmd", "sketch.begin"}, {"body", a}, {"points", {{-10, -10, 10}, {10, -10, 10}, {-10, 10, 10}}}})["sketch"];
        ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{10, 10}}}, {"radius", "3"}}); ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "5"}}); noErrors(s); NEAR(vol(s, a), 4000 + 45 * PI, 1e-2); NEAR(vol(s, b), 4000, 1e-6);
    }
    // The same shape two times, and one time in a hole
    auto pad = [&](std::vector<json> add) { Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; for (auto& a : add) { a["cmd"] = "sketch.add"; ok(s, a); } CHECK(sk(s, k)["closed"] == true); ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "10"}}); double q = vol(s); noErrors(s); return q; };
    const json r = {{"kind", "rect"}, {"points", {{-20, -20}, {20, 20}}}}, c = {{"kind", "circle"}, {"points", {{0, 0}}}, {"radius", "5"}}; auto l = [](double a, double b, double c, double d) { return json{{"kind", "line"}, {"points", {{a, b}, {c, d}}}}; };
    NEAR(pad({r, r}), 16000, 1e-6); NEAR(pad({r, r, r}), 16000, 1e-6); NEAR(pad({c, c}), 250 * PI, 1e-2); NEAR(pad({r, c, c}), 16000 - 250 * PI, 1e-2);
    NEAR(pad({l(0, 0, 10, 0), l(10, 0, 0, 0), l(10, 0, 0, 10), l(0, 10, 10, 0), l(0, 10, 0, 0), l(0, 0, 0, 10)}), 500, 1e-6);   // Each line two times
    {   // The message gives the name of the hidden feature.
        Session s; int b = box(s, 0); s.wait(); int f = ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", b}, {"edges", {1}}, {"radius", "1"}})["feature"]; noErrors(s); ok(s, {{"cmd", "feature.suppress"}, {"feature", b}, {"on", true}});
        CHECK(error(s, f) == "Fillet 1 needs Box 1, but Box 1 is hidden. Show Box 1 again, or undo"); ok(s, {{"cmd", "feature.suppress"}, {"feature", b}, {"on", false}}); noErrors(s);
        ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"x", "-1"}}); CHECK(error(s, f) == "Fillet 1 needs Box 1, but Box 1 has an error. Correct Box 1 first");
    }
}
static void ownSolids() {   // A new calculation must not change the solids of an older result, because the main thread reads them at the same time (#342).
    auto data = [](const Result& r) { std::vector<const void*> out; auto add = [&](const TopoDS_Shape& s) { TopTools_IndexedMapOfShape m; TopExp::MapShapes(s, m); for (int i = 1; i <= m.Extent(); ++i) { if (m(i).ShapeType() == TopAbs_EDGE) for (auto& c : Handle(BRep_TEdge)::DownCast(m(i).TShape())->Curves()) out.push_back(c.get()); if (m(i).ShapeType() == TopAbs_FACE) out.push_back(Handle(BRep_TFace)::DownCast(m(i).TShape())->ActiveTriangulation().get()); } };
        for (auto& x : r.steps) for (auto& b : x.second) add(b.second); for (auto& b : r.bodies) add(b.second.shape); return out; };
    Session s; ok(s, {{"cmd", "var.set"}, {"name", "d"}, {"expr", "6"}}); const int a = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "60"}, {"y", "40"}, {"z", "20"}})["feature"];
    s.wait(); ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", a}, {"edges", {1}}, {"radius", "d / 3"}}); noErrors(s);
    for (int i = 0; i < 4; ++i) ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"op", i % 2 ? "add" : "cut"}, {"body", a}, {"radius", "d / 2"}, {"height", "25"}, {"at", {10 * i - 15, 5, 0}}});
    noErrors(s);
    for (const char* d : {"7", "5", "8", "6"}) {
        const auto old = s.wait(); const auto before = data(*old); const double v = volume(old->bodies.at(a).shape); ok(s, {{"cmd", "var.set"}, {"name", "d"}, {"expr", d}}); const auto now = s.wait(); noErrors(s);
        CHECK(now != old && data(*old) == before && volume(old->bodies.at(a).shape) == v); CHECK(BRepCheck_Analyzer(now->bodies.at(a).shape).IsValid()); CHECK(now->bodies.at(a).shape.IsEqual(now->steps.back().second.at(a)));
    }
    Session q; ok(q, {{"cmd", "load"}, {"path", (ok(s, {{"cmd", "save"}, {"path", "own.vrcad"}}), "own.vrcad")}}); NEAR(volume(q.wait()->bodies.at(a).shape), volume(s.wait()->bodies.at(a).shape), 1e-6);
}
static void featureCache() {   // Issue 141: keep independent results after an earlier change.
    Document d;
    auto box = [&](int id, double x, int size) {
        Feature f; f.id = id; f.name = "Box"; f.type = "box";
        f.p = {{"op", "new"}, {"x", size}, {"y", size}, {"z", size}, {"at", {x, 0, 0}}}; d.features.push_back(f);
    };
    auto boolean = [&](int id, int a, int b, bool keep) {
        Feature f; f.id = id; f.name = "Boolean"; f.type = "boolean";
        f.p = {{"op", "cut"}, {"body", a}, {"body2", b}, {"keep", keep}}; d.features.push_back(f);
    };
    box(1, 0, 10); box(2, 100, 10); box(3, 105, 5); boolean(4, 2, 3, false);
    box(5, 200, 10); box(6, 205, 5); boolean(7, 5, 6, true);
    boolean(8, 1, 2, true);
    Evaluator e; auto first = e.run(d); CHECK(first.errors.empty()); CHECK(first.cached == 0);
    d.features[0].p["x"] = 20;
    auto changed = e.run(d); CHECK(changed.errors.empty()); CHECK(changed.cached == 6); CHECK(changed.slowest && changed.slowestMs > 0 && changed.slowestMs + changed.meshMs <= changed.ms);
    CHECK(changed.steps[3].second.at(2).IsEqual(first.steps[3].second.at(2)));
    CHECK(changed.steps[6].second.at(5).IsEqual(first.steps[6].second.at(5)));
    CHECK(!changed.steps[7].second.at(1).IsEqual(first.steps[7].second.at(1)));
    CHECK(!changed.bodies.count(3)); CHECK(changed.bodies.count(6));
    NEAR(volume(changed.bodies.at(1).shape), 2000, 1e-6);
    auto fresh = Evaluator().run(d); CHECK(fresh.errors == changed.errors);
    for (auto& [id, b] : fresh.bodies) NEAR(volume(changed.bodies.at(id).shape), volume(b.shape), 1e-6);
    d.features[1].p["x"] = 12;
    auto dependent = e.run(d); CHECK(dependent.errors.empty()); CHECK(dependent.cached == 5);
    CHECK(!dependent.steps[3].second.at(2).IsEqual(changed.steps[3].second.at(2)));
    fresh = Evaluator().run(d); for (auto& [id, b] : fresh.bodies) NEAR(volume(dependent.bodies.at(id).shape), volume(b.shape), 1e-6);
    d.features[2].suppressed = true;
    auto missing = e.run(d); CHECK(missing.errors.count(4)); CHECK(!missing.bodies.count(3));
    d.features[2].suppressed = false;
    auto restored = e.run(d); CHECK(restored.errors.empty()); CHECK(!restored.bodies.count(3));
    d.marker = 2; e.run(d); d.marker = 0; auto all = e.run(d); CHECK(all.cached == 8);
    std::atomic<uint64_t> newest{2}; e.run(d, &newest, 1);
    auto afterStop = e.run(d); CHECK(afterStop.errors.empty()); CHECK(afterStop.cached == 8);   // Nothing changed before the stop.
    for (auto& [id, b] : afterStop.bodies) CHECK(b.mesh == all.bodies.at(id).mesh);   // The same triangles: the interface keeps the selection.

    d.features.clear();
    box(1, 0, 10); box(2, 20, 10); box(3, 40, 10);
    boolean(4, 0, 1, true);
    Evaluator select; auto before = select.run(d); CHECK(before.errors.empty());
    d.features[2].suppressed = true;
    auto after = select.run(d); CHECK(after.errors.empty());
    CHECK(!after.bodies.count(3)); CHECK(after.bodies.count(2));
    fresh = Evaluator().run(d); CHECK(fresh.errors == after.errors);
    for (auto& [id, b] : fresh.bodies) NEAR(volume(after.bodies.at(id).shape), volume(b.shape), 1e-6);

    d.features.clear(); box(1, 0, 10); box(2, 100, 10);
    Feature cut; cut.id = 3; cut.name = "Cut"; cut.type = "cylinder";
    cut.p = {{"op", "cut"}, {"body", 2}, {"radius", 1}, {"height", 10}, {"at", {102, 2, 0}}}; d.features.push_back(cut);
    Feature pattern; pattern.id = 4; pattern.name = "Pattern"; pattern.type = "linear";
    pattern.p = {{"source", 3}, {"count", 2}, {"step", 5}}; d.features.push_back(pattern);
    Evaluator tools; before = tools.run(d); CHECK(before.errors.empty());
    d.features[0].p["x"] = 20;
    after = tools.run(d); CHECK(after.errors.empty()); CHECK(after.cached == 2);
    NEAR(volume(after.bodies.at(2).shape), volume(before.bodies.at(2).shape), 1e-6);
    fresh = Evaluator().run(d); NEAR(volume(after.bodies.at(2).shape), volume(fresh.bodies.at(2).shape), 1e-6);

    d.features.clear(); box(1, 0, 10);
    Feature sketch; sketch.id = 2; sketch.name = "Sketch"; sketch.type = "sketch";
    Sketch circle; circle.addCircle({100, 0}, 5); sketch.sketch = std::make_shared<Sketch>(circle); d.features.push_back(sketch);
    Feature pad; pad.id = 3; pad.name = "Pad"; pad.type = "pad";
    pad.p = {{"op", "new"}, {"sketch", 2}, {"length", 10}}; d.features.push_back(pad);
    Evaluator sketches; before = sketches.run(d); CHECK(before.errors.empty());
    d.features[0].p["x"] = 20;
    after = sketches.run(d); CHECK(after.errors.empty()); CHECK(after.cached == 1);
    CHECK(after.bodies.at(3).shape.IsEqual(before.bodies.at(3).shape));
    Sketch changedCircle; changedCircle.addCircle({100, 0}, 4);
    d.features[1].sketch = std::make_shared<Sketch>(changedCircle);
    auto newPad = sketches.run(d); CHECK(newPad.errors.empty());
    CHECK(!newPad.bodies.at(3).shape.IsEqual(after.bodies.at(3).shape));
    NEAR(volume(newPad.bodies.at(3).shape), 160 * PI, 1e-4);
}
static void speed() {
    Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; (void)k; int last = 0;
    for (int i = 0; i < 8; ++i) last = ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{i * 30, 0}, {i * 30 + 20, 10}}}})["ids"][0];
    auto t = std::chrono::steady_clock::now(); int n = 50; for (int i = 0; i < n; ++i) ok(s, {{"cmd", "sketch.drag"}, {"geo", last}, {"pos", 1}, {"to", {210 + i * 0.1, 1}}, {"live", true}});
    std::printf("  drag with 32 lines: %.2f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count() / n);
    t = std::chrono::steady_clock::now(); for (int i = 0; i < 20; ++i) s.state(); std::printf("  state: %.2f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count() / 20);
}
// "save" with "background" does not stop the picture, and the file is always complete (#157).
static void background() {
    const std::string path = "background.vrcad", mesh = "background.stl"; Session s; auto now = [] { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); };
    { std::ofstream f(mesh); f << "solid a\n"; const int n = 70, m = 70;   // A ball with approximately 9,700 triangles
        auto p = [&](int i, int j) { double u = PI * i / n, v = 2 * PI * j / m; char b[90]; std::snprintf(b, sizeof b, "vertex %.6f %.6f %.6f\n", i % n ? 20 * std::sin(u) * std::cos(v) : 0.0, i % n && j % m ? 20 * std::sin(u) * std::sin(v) : 0.0, 20 * std::cos(u)); return std::string(b); };
        auto tri = [&](std::string a, std::string b, std::string c) { f << "facet normal 0 0 0\nouter loop\n" << a << b << c << "endloop\nendfacet\n"; };
        for (int i = 0; i < n; ++i) for (int j = 0; j < m; ++j) { if (i) tri(p(i, j), p(i + 1, j), p(i, j + 1)); if (i + 1 < n) tri(p(i, j + 1), p(i + 1, j), p(i + 1, j + 1)); }
        f << "endsolid a\n"; }
    ok(s, {{"cmd", "import"}, {"path", mesh}}); noErrors(s); const double v = vol(s); double t = now(); ok(s, {{"cmd", "save"}, {"path", path}}); const double direct = now() - t; double worst = 0;
    for (int i = 0; i < 5; ++i) { ok(s, {{"cmd", "var.set"}, {"name", "n"}, {"expr", std::to_string(i)}}); t = now(); json r = ok(s, {{"cmd", "save"}, {"path", path}, {"background", true}}); worst = std::max(worst, now() - t); CHECK(r["last_error"] == ""); }
    std::printf("  save %.1f ms, with background %.2f ms\n", direct, worst); CHECK(worst < direct / 2);
    ok(s, {{"cmd", "load"}, {"path", path}}); CHECK(s.state()["variables"][0]["expr"] == "4"); NEAR(vol(s), v, 1e-6);   // "load" waits for the newest part.
    ok(s, {{"cmd", "var.set"}, {"name", "n"}, {"expr", "7"}}); ok(s, {{"cmd", "save"}, {"path", path}, {"background", true}}); ok(s, {{"cmd", "var.set"}, {"name", "n"}, {"expr", "8"}}); ok(s, {{"cmd", "save"}, {"path", path}});
    { Session z; ok(z, {{"cmd", "load"}, {"path", path}}); CHECK(z.state()["variables"][0]["expr"] == "8"); ok(z, {{"cmd", "var.set"}, {"name", "n"}, {"expr", "9"}}); ok(z, {{"cmd", "save"}, {"path", path}, {"background", true}}); }   // The end of the app completes the file.
    ok(s, {{"cmd", "load"}, {"path", path}}); CHECK(s.state()["variables"][0]["expr"] == "9");
    ok(s, {{"cmd", "save"}, {"path", "/no_folder/a.vrcad"}, {"background", true}}); err(s, {{"cmd", "save"}, {"path", "/no_folder/a.vrcad"}}); CHECK(ok(s, {{"cmd", "save"}, {"path", path}, {"background", true}})["last_error"] == "The app cannot write the file"); CHECK(ok(s, {{"cmd", "save"}, {"path", path}, {"background", true}})["last_error"] == "");
    ok(s, {{"cmd", "save"}, {"path", path}}); std::remove(path.c_str()); std::remove(mesh.c_str());
}
// A feature that does not work must not change the solids of the steps before it. Here a chamfer fails, and the app then calculates the joined gear again.
static void keepDataTest() {
    Session s; std::istringstream all(R"(
{"cmd":"var.set","expr":"1","name":"w"}
{"at":[0.0,0,0],"cmd":"feature.add","height":"25.2","op":"new","radius":"8.72","type":"cylinder"}
{"body":1,"cmd":"sketch.begin","face":1}
{"body":1,"cmd":"feature.add","faces":[1],"height":"2.02","op":"cut","sketch":2,"type":"wrap"}
{"cmd":"var.set","expr":"1.3","name":"w"}
{"cmd":"var.set","expr":"1","name":"w"}
{"angle":"228","body":1,"cmd":"sketch.begin","face":1}
{"cmd":"sketch.add","kind":"rect","points":[[-3.0399999999999996,-1.8799999999999994],[5.84,4.039999999999999]]}
{"cmd":"sketch.close"}
{"body":1,"cmd":"feature.add","faces":[1],"height":"1.2","op":"cut","sketch":4,"type":"wrap"}
{"at":[0.0,0,0],"bore":"4.95","cmd":"feature.add","height":"6.88","module":"2.27","op":"new","teeth":"23","type":"gear"}
{"angle":"54","body":6,"border":"1.55","cmd":"feature.add","faces":[139],"partial":true,"shape":"honeycomb","size":"6.4","through":true,"type":"fill","wall":"1.5"}
{"cmd":"undo"}
{"cmd":"redo"}
{"cmd":"sketch.begin","plane":"XZ"}
{"cmd":"sketch.add","kind":"line","points":[[3.36,0],[11.36,0]]}
{"cmd":"sketch.add","kind":"line","points":[[11.36,0],[11.36,5.953333333333333]]}
{"cmd":"sketch.add","kind":"line","points":[[11.36,5.953333333333333],[7.951999999999999,8.93]]}
{"cmd":"sketch.add","kind":"line","points":[[7.951999999999999,8.93],[7.951999999999999,17.86]]}
{"cmd":"sketch.add","kind":"line","points":[[7.951999999999999,17.86],[3.36,17.86]]}
{"cmd":"sketch.add","kind":"line","points":[[3.36,17.86],[3.36,0]]}
{"cmd":"sketch.close"}
{"angle":"360","axis":-2,"cmd":"feature.add","op":"new","sketch":8,"type":"revolve"}
{"cmd":"feature.delete","feature":12}
{"body":1,"body2":6,"cmd":"feature.add","op":"add","type":"boolean"}
{"body":9,"cmd":"feature.add","faces":[10,4],"thickness":"1.94","type":"shell"}
{"cmd":"feature.delete","feature":14}
{"body":1,"cmd":"feature.add","edges":[515],"radius":"1.57","type":"chamfer"}
{"cmd":"undo"}
{"body":9,"cmd":"solid.delete"}
)"); std::string line; while (std::getline(all, line)) if (!line.empty()) { s.exec(json::parse(line)); s.wait(); }   // From the random part 100400. Some commands give an error.
    auto r = s.wait(); CHECK(r->bodies.count(1)); if (!r->bodies.count(1)) return; const TopoDS_Shape& q = r->bodies.at(1).shape; CHECK(BRepCheck_Analyzer(q).IsValid()); CHECK(volume(q) > 15000);
}
// "All sizes": new values for some sizes in one solve, also with a factor for the full sketch
static void setValuesTest() {
    Session s; const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{10, 5}, {60, 35}}}}); ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{20, 20}, {23, 20}}}});
    ok(s, {{"cmd", "sketch.complete"}}); auto find = [&](double v) { const json q = sk(s, k); for (auto& c : q["constraints"]) if (c["expr"] != "" && std::fabs(c["value"].get<double>() - v) < 1e-6) return c["id"].get<int>(); return 0; };
    auto value = [&](int id) { const json q = sk(s, k); for (auto& c : q["constraints"]) if (c["id"] == id) return c["value"].get<double>(); return -1.0; };
    const int w = find(50), h = find(30), d = find(6); CHECK(w && h && d);
    ok(s, {{"cmd", "sketch.set_values"}, {"values", {{{"constraint", w}, {"expr", "500"}}, {{"constraint", h}, {"expr", "3"}}, {{"constraint", d}, {"expr", "1"}}}}}); NEAR(value(w), 500, 1e-6); NEAR(value(h), 3, 1e-6); NEAR(value(d), 1, 1e-6); CHECK(sk(s, k)["dof"] == 0);
    ok(s, {{"cmd", "undo"}}); NEAR(value(w), 50, 1e-6); NEAR(value(d), 6, 1e-6);   // One step
    ok(s, {{"cmd", "sketch.set_values"}, {"factor", 2}, {"values", {{{"constraint", h}, {"expr", "70"}}}}}); NEAR(value(w), 100, 1e-6); NEAR(value(h), 70, 1e-6); NEAR(value(d), 12, 1e-6);
    err(s, {{"cmd", "sketch.set_values"}, {"values", {{{"constraint", w}, {"expr", "80"}}, {{"constraint", h}, {"expr", "-4"}}}}}); NEAR(value(w), 100, 1e-6);
    err(s, {{"cmd", "sketch.set_values"}, {"values", {{{"constraint", 9999}, {"expr", "80"}}}}});
}
static void deleteVariable() {   // Each size gets the value of a deleted variable.
    Session s; setVar(s, "w", "10 + 5"); setVar(s, "h", "w * 2"); const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; const int l = ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}, {7, 0}}}})["ids"][0];
    ok(s, {{"cmd", "sketch.constrain"}, {"type", "radius"}, {"a", item(l)}, {"expr", "w / 3"}}); ok(s, {{"cmd", "sketch.close"}}); const int p = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"op", "new"}, {"length", "w"}})["feature"]; noErrors(s);
    const double was = vol(s, p); NEAR(was, PI * 25 * 15, 1e-6); CHECK(!err(s, {{"cmd", "var.delete"}, {"name", "w"}}).empty());
    ok(s, {{"cmd", "var.delete"}, {"name", "w"}, {"keep_value", true}}); noErrors(s); NEAR(vol(s, p), was, 1e-9); CHECK(s.state()["variables"].size() == 1); CHECK(s.state()["variables"][0]["expr"] == "(10 + 5) * 2"); NEAR(s.state()["variables"][0]["value"], 30, 1e-12);
    for (auto& f : s.state()["features"]) if (f["id"] == p) CHECK(f["length"] == "10 + 5");
    ok(s, {{"cmd", "undo"}}); CHECK(s.state()["variables"].size() == 2); setVar(s, "w", "30"); noErrors(s); NEAR(vol(s, p), PI * 100 * 30, 1e-6);
}
static void undoNames() {   // The state tells what the next Undo and the next Redo change.
    Session s; auto un = [&] { return s.state()["undo_name"].get<std::string>(); }; auto rn = [&] { return s.state()["redo_name"].get<std::string>(); };
    auto is = [&](const std::string& now, const char* want) { CHECK(now == want); if (now != want) std::printf("  \"%s\", expected \"%s\"\n", now.c_str(), want); };
    is(un(), ""); is(rn(), "");
    const int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; is(un(), "Sketch 1");
    ok(s, {{"cmd", "group.begin"}, {"name", "Slot"}}); const int r = ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{0, 0}, {40, 20}}}})["ids"][0]; ok(s, {{"cmd", "group.end"}}); is(un(), "Slot");
    ok(s, {{"cmd", "group.begin"}}); ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{5, 5}, {7, 5}}}}); ok(s, {{"cmd", "sketch.constrain"}, {"type", "lock"}, {"a", {{"geo", r}, {"pos", 1}}}}); ok(s, {{"cmd", "group.end"}}); is(un(), "Circle");
    ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", {{"geo", r}, {"pos", 0}}}, {"expr", "40"}}); is(un(), "Dimension = 40");
    ok(s, {{"cmd", "var.set"}, {"name", "width"}, {"expr", "40"}}); is(un(), "width = 40");
    const int p = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "10"}})["feature"]; is(un(), "Pad 1");
    // The last value of a movement counts, with a group and without it.
    for (const char* l : {"12", "14", "20"}) ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"length", l}, {"live", true}}); is(un(), "Pad 1: length = 20");
    ok(s, {{"cmd", "group.begin"}}); for (const char* l : {"21", "22"}) ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"length", l}, {"live", true}}); ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"length", "23"}}); ok(s, {{"cmd", "group.end"}}); is(un(), "Pad 1: length = 23");
    ok(s, {{"cmd", "undo"}}); is(rn(), "Pad 1: length = 23"); is(un(), "Pad 1: length = 20");
    ok(s, {{"cmd", "undo"}}); ok(s, {{"cmd", "undo"}}); is(rn(), "Pad 1"); is(un(), "width = 40"); ok(s, {{"cmd", "redo"}}); is(un(), "Pad 1"); is(rn(), "Pad 1: length = 20");
    // A new feature gives the name, not the tool. A cancelled group changes nothing.
    ok(s, {{"cmd", "group.begin"}, {"name", "Box"}}); ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "5"}, {"y", "5"}, {"z", "5"}, {"at", {0, 0, 0}}, {"op", "new"}}); is(un(), "Box 1"); ok(s, {{"cmd", "group.cancel"}}); is(un(), "Pad 1"); is(rn(), "Pad 1: length = 20");
    ok(s, {{"cmd", "feature.rename"}, {"feature", p}, {"name", "Base"}}); is(un(), "Rename Pad 1"); is(rn(), "");
    ok(s, {{"cmd", "feature.suppress"}, {"feature", p}, {"on", true}}); is(un(), "Hide Base");
    ok(s, {{"cmd", "feature.delete"}, {"feature", p}}); is(un(), "Delete Base"); ok(s, {{"cmd", "undo"}}); is(rn(), "Delete Base");
    err(s, {{"cmd", "feature.delete"}, {"feature", 999}}); is(un(), "Hide Base"); ok(s, {{"cmd", "new"}}); is(un(), "New part");
}
// The evaluator reuses a feature after an earlier change. The result must be the same as that of a new session, also for a solid that a transform moved.
static void reuseMoved() {
    Session s; const std::string path = "reuse_moved.vrcad"; auto box = [&](const char* x) { return (int)ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"op", "new"}, {"x", x}, {"y", "10"}, {"z", "10"}})["feature"]; };
    const int a = box("20"), b = box("30"); const int t = ok(s, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", b}, {"dx", "50"}, {"rz", "30"}})["feature"]; noErrors(s);
    ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", b}, {"edges", {1}}, {"radius", "2"}}); ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", a}, {"edges", {1}}, {"radius", "1"}}); noErrors(s);
    auto same = [&] {
        noErrors(s); ok(s, {{"cmd", "save"}, {"path", path}}); Session z; ok(z, {{"cmd", "load"}, {"path", path}}); noErrors(z); auto x = s.wait(), y = z.wait(); CHECK(x->bodies.size() == y->bodies.size());
        for (auto& [id, q] : x->bodies) { auto w = y->bodies.find(id); if (w == y->bodies.end()) { CHECK(false); continue; } NEAR(volume(q.shape), volume(w->second.shape), 1e-6); Vec3 l, h, m, n; exactBounds(q.shape, l, h); exactBounds(w->second.shape, m, n); NEAR(l.x, m.x, 1e-6); NEAR(h.y, n.y, 1e-6); }
    };
    same(); ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"x", "25"}}); same(); ok(s, {{"cmd", "feature.edit"}, {"feature", t}, {"rz", "75"}}); same();
    ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"x", "22"}}); same(); ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"x", "35"}}); same(); ok(s, {{"cmd", "undo"}}); same(); std::remove(path.c_str());
}
static void renameKeepsNumbers() {
    Session s;
    ok(s, {{"cmd", "var.set"}, {"name", "m"}, {"expr", "3"}});
    const int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"op", "new"}, {"x", 123.456789123456}, {"y", "m + 0.01 m"}, {"z", 10}, {"at", {0.00001, "m + 0", 0}}})["feature"];
    ok(s, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", b}, {"dx", -1.23456789012345}, {"dy", 0.0002}, {"rz", 0}});
    noErrors(s);
    auto read = [&] {
        ok(s, {{"cmd", "save"}, {"path", "rename.vrcad"}});
        std::ifstream f("rename.vrcad");
        return json::parse(f)["features"];
    };
    const json before = read();
    const double v = vol(s);
    ok(s, {{"cmd", "var.rename"}, {"name", "m"}, {"new_name", "width"}});
    noErrors(s);
    const json after = read();
    CHECK(after.size() == 2 && before.size() == 2);
    if (after.size() == 2 && before.size() == 2) {
        for (auto* k : {"x", "z"}) {
            CHECK(after[0]["p"][k].is_number());
            CHECK(after[0]["p"][k] == before[0]["p"][k]);
        }
        CHECK(after[0]["p"]["y"] == "width + 0.01 m");
        CHECK(after[0]["p"]["at"] == json::array({0.00001, "width + 0", 0}));
        for (auto* k : {"dx", "dy", "rz"}) {
            CHECK(after[1]["p"][k].is_number());
            CHECK(after[1]["p"][k] == before[1]["p"][k]);
        }
    }
    NEAR(vol(s), v, 1e-9);
    ok(s, {{"cmd", "undo"}}); CHECK(read() == before); noErrors(s);
    ok(s, {{"cmd", "redo"}}); CHECK(read() == after); noErrors(s);
    Session q; ok(q, {{"cmd", "load"}, {"path", "rename.vrcad"}});
    ok(q, {{"cmd", "save"}, {"path", "rename2.vrcad"}});
    std::ifstream f("rename2.vrcad"); CHECK(json::parse(f)["features"] == after);
    ok(q, {{"cmd", "var.set"}, {"name", "width"}, {"expr", "4"}}); noErrors(q);
    Session ref;
    ok(ref, {{"cmd", "feature.add"}, {"type", "box"}, {"op", "new"}, {"x", 123.456789123456}, {"y", "14"}, {"z", 10}});
    noErrors(ref); NEAR(vol(q), vol(ref), 1e-8);
}

extern const std::vector<Test> documentTests;
const std::vector<Test> documentTests = {   // One line for each test. This prevents git conflicts.
    {"expressions", expressions},
    {"rename keeps numbers", renameKeepsNumbers},
    {"marker", marker},
    {"delete a variable", deleteVariable},
    {"keep data", keepDataTest},
    {"all sizes", setValuesTest},
    {"stop", stops},
    {"reports", reports},
    {"feature cache", featureCache},
    {"own solids", ownSolids},
    {"undo names", undoNames},
    {"background", background},
    {"reuse moved", reuseMoved},
    {"speed", speed},
};
