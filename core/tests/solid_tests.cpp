// SPDX-License-Identifier: LGPL-2.1-or-later
// Full solids and their faces and edges: shells, fillets, chamfers, moves, divisions and measurements.
#include "core_tests.h"
static void output() {   // Measurements and 3MF export
    Session s; int a = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "20"}})["feature"]; int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "4"}, {"height", "30"}, {"at", {40, 0, 0}}, {"op", "new"}})["feature"];
    int side = faceAt(s, a, {1, 0, 0}, 10), top = faceAt(s, a, {0, 0, 1}, 20), bot = faceAt(s, a, {0, 0, -1}, 0), round = 0, ring = 0;
    for (int i = 1; i <= 3; ++i) { auto f = ok(s, {{"cmd", "face_info"}, {"body", b}, {"face", i}}); if (f["kind"] == "cylinder") { round = i; NEAR(f["radius"], 4, 1e-9); } auto e = ok(s, {{"cmd", "edge_info"}, {"body", b}, {"edge", i}}); if (e["kind"] == "circle") { ring = i; NEAR(e["radius"], 4, 1e-9); } } CHECK(round && ring);
    auto m = ok(s, {{"cmd", "measure_between"}, {"a", {{"body", a}, {"face", side}}}, {"b", {{"body", b}, {"face", round}}}}); NEAR(m["distance"], 26, 1e-6); NEAR(m["angle"], 0, 1e-6); NEAR(m["points"][0][0], 10, 1e-6); NEAR(m["points"][1][0], 36, 1e-6);
    NEAR(m["centers"], 30, 1e-9); NEAR(m["center_points"][1][0], 40, 1e-9);   // From the face to the axis
    {   // Two holes, a hole and an edge, and two holes in different directions
        auto d = [&](const char* k, int i, const char* l, int j) { return ok(s, {{"cmd", "measure_between"}, {"a", {{"body", a}, {k, i}}}, {"b", {{"body", b}, {l, j}}}}); }; int up = 0, along = 0;
        for (int i = 1; i <= 12; ++i) { auto e = ok(s, {{"cmd", "edge_info"}, {"body", a}, {"edge", i}}); const json p = e["middle"]; if (p[0] == 10.0 && p[1] == 0.0 && p[2] == 20.0) along = i; if (p[0] == 10.0 && p[1] == 10.0) up = i; } CHECK(up && along);
        NEAR(d("edge", along, "edge", ring)["centers"], 30, 1e-9); NEAR(d("edge", up, "face", round)["centers"], std::hypot(30, 10), 1e-9); CHECK(!d("face", top, "face", round).contains("centers")); CHECK(!d("face", top, "edge", ring).contains("centers"));
        Session z; const int p = ok(z, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "4"}, {"height", "30"}})["feature"], q = ok(z, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "3"}, {"height", "10"}, {"at", {12, 5, 7}}, {"op", "new"}})["feature"]; z.wait();
        auto of = [&](int k) { for (int i = 1; i <= 3; ++i) if (!faceInfo(z.wait()->bodies.at(k).shape, i).planar) return i; return 0; };
        const json e = ok(z, {{"cmd", "measure_between"}, {"a", {{"body", p}, {"face", of(p)}}}, {"b", {{"body", q}, {"face", of(q)}}}}); NEAR(e["centers"], 13, 1e-9); NEAR(e["distance"], 6, 1e-6); NEAR(e["center_points"][0][2], e["center_points"][1][2], 1e-9);
        ok(z, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", q}, {"rx", "90"}}); noErrors(z); const json c = ok(z, {{"cmd", "measure_between"}, {"a", {{"body", p}, {"face", of(p)}}}, {"b", {{"body", q}, {"face", of(q)}}}}); NEAR(c["centers"], 12, 1e-6);
    }
    m = ok(s, {{"cmd", "measure_between"}, {"a", {{"body", a}, {"face", top}}}, {"b", {{"body", a}, {"face", bot}}}}); NEAR(m["distance"], 20, 1e-9); NEAR(m["angle"], 0, 1e-9);
    m = ok(s, {{"cmd", "measure_between"}, {"a", {{"body", a}, {"face", top}}}, {"b", {{"body", a}, {"face", side}}}}); NEAR(m["distance"], 0, 1e-9); NEAR(m["angle"], 90, 1e-9);
    m = ok(s, {{"cmd", "measure_between"}, {"a", {{"body", a}, {"face", top}}}, {"b", {{"body", b}, {"edge", ring}}}}); NEAR(m["angle"], 0, 1e-6);
    err(s, {{"cmd", "measure_between"}, {"a", {{"body", a}, {"face", 99}}}, {"b", {{"body", a}, {"face", 1}}}}); err(s, {{"cmd", "measure_between"}, {"a", {{"body", a}}}, {"b", {{"body", a}}}}); err(s, {{"cmd", "measure_between"}});
    ok(s, {{"cmd", "feature.add"}, {"type", "sphere"}, {"radius", "6"}, {"at", {10, 10, 20}}, {"body", a}, {"op", "cut"}}); noErrors(s);
    ok(s, {{"cmd", "export_3mf"}, {"path", "t.3mf"}}); err(s, {{"cmd", "export_3mf"}, {"path", "/nope/t.3mf"}});
    for (int id : {a, b}) {   // Each side of a triangle must have one neighbour in the opposite direction.
        TriMesh t = weldedMesh(s.wait()->bodies.at(id).shape, 0.02); std::map<std::pair<int, int>, int> e; double v = 0; int open = 0;
        for (size_t i = 0; i < t.tri.size(); i += 3) { const Vec3 &p = t.pos[t.tri[i]], &q = t.pos[t.tri[i + 1]], &r = t.pos[t.tri[i + 2]]; v += (p.x * (q.y * r.z - q.z * r.y) + p.y * (q.z * r.x - q.x * r.z) + p.z * (q.x * r.y - q.y * r.x)) / 6; for (int k = 0; k < 3; ++k) e[{t.tri[i + k], t.tri[i + (k + 1) % 3]}]++; }
        for (auto& [k, n] : e) if (n != 1 || !e.count({k.second, k.first})) ++open;
        CHECK(open == 0); double w = volume(s.wait()->bodies.at(id).shape); NEAR(v, w, w * 0.01);
    }
}
static void following() {   // A feature must find its faces and edges again, or show an error.
    auto box = [](Session& s, const char* x, const char* y, const char* z, json at, const char* op) { return (int)ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", x}, {"y", y}, {"z", z}, {"at", at}, {"op", op}})["feature"]; };
    {   // A shell keeps its open face when an earlier feature changes the numbers.
        Session s; int b = box(s, "20", "20", "20", {0, 0, 0}, "new"); int h = ok(s, {{"cmd", "feature.add"}, {"type", "shell"}, {"faces", {faceAt(s, b, {0, 0, 1}, 20)}}, {"thickness", "2"}})["feature"]; NEAR(vol(s), 8000 - 16 * 16 * 18, 0.01); noErrors(s);
        CHECK(s.state()["features"][1]["face_count"] == 1);
        int c = box(s, "10", "20", "8", {15, 0, 0}, "add"); ok(s, {{"cmd", "feature.move"}, {"feature", c}, {"before", h}}); noErrors(s); int open = 0; for (int i = 1; i < 40; ++i) { try { auto f = faceInfo(s.wait()->bodies.at(b).shape, i); if (f.planar && f.normal.z > 0.99 && std::fabs(f.origin.z - 20) < 1e-6) { open = i; NEAR(f.area, 400 - 256, 0.01); } } catch (KernelError&) { break; } } CHECK(open);
        ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"z", "30"}}); noErrors(s); open = faceAt(s, b, {0, 0, 1}, 30); CHECK(open); if (open) NEAR(faceInfo(s.wait()->bodies.at(b).shape, open).area, 400 - 256, 0.01);
        err(s, {{"cmd", "feature.add"}, {"type", "shell"}, {"faces", {99}}, {"thickness", "2"}}); err(s, {{"cmd", "feature.add"}, {"type", "shell"}, {"thickness", "2"}}); }
    {   // A sketch follows the face of a box, also from the side.
        Session s; int b = box(s, "20", "20", "20", {0, 0, 0}, "new"); int k = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", faceAt(s, b, {0, 0, 1}, 20)}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}}}, {"radius", "4"}});
        ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "5"}}); NEAR(vol(s), 8000 + PI * 80, 1e-3);
        int k2 = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", faceAt(s, b, {1, 0, 0}, 10)}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}}}, {"radius", "2"}}); ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k2}, {"length", "5"}}); NEAR(vol(s), 8000 + PI * 100, 1e-3);
        ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"z", "35"}}); s.wait(); NEAR(sk(s, k)["origin"][2], 35, 1e-9); NEAR(vol(s), 14000 + PI * 100, 1e-3); noErrors(s);
        ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"x", "50"}}); s.wait(); NEAR(sk(s, k2)["origin"][0], 25, 1e-9); NEAR(vol(s), 35000 + PI * 100, 1e-3); noErrors(s);
        ok(s, {{"cmd", "save"}, {"path", "f.vrcad"}}); { Session z; ok(z, {{"cmd", "load"}, {"path", "f.vrcad"}}); NEAR(vol(z), 35000 + PI * 100, 1e-3); noErrors(z); ok(z, {{"cmd", "feature.edit"}, {"feature", b}, {"z", "10"}}); NEAR(vol(z), 10000 + PI * 100, 1e-3); noErrors(z); }
        ok(s, {{"cmd", "undo"}}); ok(s, {{"cmd", "undo"}}); s.wait(); NEAR(sk(s, k)["origin"][2], 20, 1e-9); NEAR(vol(s), 8000 + PI * 100, 1e-3); noErrors(s); err(s, {{"cmd", "feature.delete"}, {"feature", b}}); }
    {   // A fillet stays on its edge after a size change and then a change of the numbers. If the edge is gone, there is an error.
        Session s; int b = box(s, "20", "20", "20", {0, 0, 0}, "new"); int e = edgeAt(s, b, {10, 0, 20}); CHECK(e); int f = ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"edges", {e}}, {"radius", "2"}})["feature"]; const double cut = (4 - PI) * 20;
        ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"z", "50"}}); NEAR(vol(s), 20000 - cut, 0.01); noErrors(s);
        int c = box(s, "4", "4", "10", {-6, -6, 45}, "cut"); ok(s, {{"cmd", "feature.move"}, {"feature", c}, {"before", f}}); NEAR(vol(s), 20000 - 80 - cut, 0.01); noErrors(s);
        ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"z", "48"}}); NEAR(vol(s), 19200 - 48 - cut, 0.01); noErrors(s); CHECK(!edgeAt(s, b, {10, 0, 48})); }
    {   // The edge is gone, and there is no edge at the same place.
        Session s; int b = box(s, "20", "20", "20", {0, 0, 0}, "new"); int e = edgeAt(s, b, {10, 0, 20}); int f = ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"edges", {e}}, {"radius", "1"}})["feature"];
        s.wait(); int c = box(s, "4", "40", "4", {10, 0, 18}, "cut"); ok(s, {{"cmd", "feature.move"}, {"feature", c}, {"before", f}}); CHECK(s.wait()->errors.count(f)); NEAR(vol(s), 8000 - 2 * 2 * 20, 1e-6);
        ok(s, {{"cmd", "feature.suppress"}, {"feature", c}, {"on", true}}); noErrors(s); NEAR(vol(s), 8000 - (1 - PI / 4) * 20, 0.01); }
    {   // A sketch on the end of a pad that stops at a face (issue 7)
        Session s; int b = box(s, "20", "20", "30", {0, 0, 0}, "new"); int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{30, 0}, {40, 10}}}});
        int p = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"to_body", b}, {"to_face", faceAt(s, b, {0, 0, 1}, 30)}, {"op", "new"}})["feature"]; int t = ok(s, {{"cmd", "sketch.begin"}, {"body", p}, {"face", faceAt(s, p, {0, 0, 1}, 30)}})["sketch"];
        ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"z", "44"}}); s.wait(); NEAR(sk(s, t)["origin"][2], 44, 1e-9); noErrors(s);
        ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"length", "12"}}); s.wait(); NEAR(sk(s, t)["origin"][2], 12, 1e-9); noErrors(s); }
}
static void quick() {   // Two changes without a pause (issue 75)
    Session s; ok(s, {{"cmd", "var.set"}, {"name", "L"}, {"expr", "80"}}); int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "L"}, {"y", "50"}, {"z", "30"}})["feature"];
    ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"edges", {edgeAt(s, b, {40, 25, 15}), edgeAt(s, b, {-40, 25, 15})}}, {"radius", "6"}}); ok(s, {{"cmd", "feature.add"}, {"type", "shell"}, {"faces", {faceAt(s, b, {0, 0, 1}, 30)}}, {"thickness", "2"}}); noErrors(s);
    const double a = vol(s); ok(s, {{"cmd", "var.set"}, {"name", "L"}, {"expr", "100"}}); const double w = vol(s); CHECK(w > a + 100); int wrong = 0;
    for (int i = 0; i < 24; ++i) { ok(s, {{"cmd", "var.set"}, {"name", "L"}, {"expr", "80"}}); s.wait(); ok(s, {{"cmd", "var.set"}, {"name", "L"}, {"expr", "100"}}); std::this_thread::sleep_for(std::chrono::milliseconds(i % 12)); ok(s, {{"cmd", "var.set"}, {"name", "L"}, {"expr", "100+0"}}); wrong += std::fabs(vol(s) - w) > 1e-3; }
    CHECK(wrong == 0);
}
static void changeEdges() {   // Change the edges of a finished fillet, and the faces of a shell
    Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "20"}})["feature"]; s.wait();
    const double one = (1 - PI / 4) * 4 * 20;
    std::vector<int> par;   // The four edges in the Z direction
    for (int e = 1; e <= 12; ++e) { json i = ok(s, {{"cmd", "edge_info"}, {"body", b}, {"edge", e}}); auto p = s.edgePoints(b, e); if (std::fabs(p[2] - p[p.size() - 1]) > 1) par.push_back(e); }
    CHECK(par.size() == 4);
    int f = ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", b}, {"edges", {par[0]}}, {"radius", "2"}})["feature"]; NEAR(vol(s), 8000 - one, 1e-3);
    int h = ok(s, {{"cmd", "feature.add"}, {"type", "shell"}, {"body", b}, {"faces", {faceAt(s, b, {0, 0, 1}, 20)}}, {"thickness", "1"}})["feature"]; const double full = vol(s); noErrors(s);
    json q = ok(s, {{"cmd", "feature.show_before"}, {"feature", f}}); CHECK(q["edges"] == json({par[0]})); CHECK(q["body"] == b && q["lost"] == 0);
    NEAR(vol(s), 8000, 1e-6); CHECK(s.edgePoints(b, 12).size() > 0 && s.edgePoints(b, 13).empty()); CHECK(ok(s, {{"cmd", "face_info"}, {"body", b}, {"face", 1}})["feature"] == b);
    CHECK(!s.exec({{"cmd", "export_stl"}, {"path", "no.stl"}})["ok"].get<bool>()); CHECK(!s.exec({{"cmd", "feature.edit"}, {"feature", h}, {"thickness", "2"}})["ok"].get<bool>());
    ok(s, {{"cmd", "feature.show_before"}, {"feature", 0}}); NEAR(vol(s), full, 1e-6);
    ok(s, {{"cmd", "feature.show_before"}, {"feature", f}}); s.wait(); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"edges", par}}); noErrors(s);
    {   auto r = s.wait(); NEAR(volume(r->steps[1].second.at(b)), 8000 - 4 * one, 1e-3); }                      // The shell stays after the fillet.
    q = ok(s, {{"cmd", "feature.show_before"}, {"feature", f}}); CHECK(q["edges"] == json(par)); ok(s, {{"cmd", "undo"}}); NEAR(vol(s), full, 1e-6);
    ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"edges", {par[1], par[2]}}}); { auto r = s.wait(); NEAR(volume(r->steps[1].second.at(b)), 8000 - 2 * one, 1e-3); } noErrors(s);   // The view is not necessary.
    CHECK(!s.exec({{"cmd", "feature.edit"}, {"feature", f}, {"edges", json::array()}})["ok"].get<bool>());
    // The shell: open the bottom also.
    q = ok(s, {{"cmd", "feature.show_before"}, {"feature", h}}); CHECK(q["faces"].size() == 1); int top = q["faces"][0], bottom = faceAt(s, b, {0, 0, -1}, 0); CHECK(top == faceAt(s, b, {0, 0, 1}, 20));
    ok(s, {{"cmd", "feature.edit"}, {"feature", h}, {"faces", {top, bottom}}}); const double open = vol(s); CHECK(open < full); noErrors(s);
    ok(s, {{"cmd", "save"}, {"path", "ce.vrcad"}}); Session z; ok(z, {{"cmd", "load"}, {"path", "ce.vrcad"}}); NEAR(vol(z), open, 1e-6);
    ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"x", "30"}}); noErrors(s);                                 // The new edges follow a size change.
    q = ok(s, {{"cmd", "feature.show_before"}, {"feature", b}}); CHECK(s.wait()->bodies.empty()); ok(s, {{"cmd", "new"}}); CHECK(s.wait()->bodies.empty()); ok(s, {{"cmd", "undo"}}); CHECK(s.wait()->bodies.size() == 1);
}
static void faceLines() {   // All edges of a face in one step
    Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "30"}, {"y", "20"}, {"z", "10"}})["feature"]; s.wait(); int top = faceAt(s, b, {0, 0, 1}, 10);
    const int k = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", top}})["sketch"]; s.wait();
    const json copy = {{"cmd", "sketch.project"}, {"body", b}, {"face", top}}; json ids = ok(s, copy)["ids"]; CHECK(ids.size() == 4); CHECK(ok(s, copy)["ids"] == ids); CHECK(sk(s, k)["geos"].size() == 4); CHECK(sk(s, k)["dof"] == 0);
    json in = ok(s, {{"cmd", "sketch.offset"}, {"ids", ids}, {"distance", "-2"}})["ids"]; CHECK(in.size() == 4); CHECK(sk(s, k)["closed"] == true);
    ok(s, {{"cmd", "sketch.close"}}); const int p = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"op", "join"}, {"length", "3"}})["feature"]; noErrors(s); NEAR(vol(s), 6000 + 26 * 16 * 3, 1e-6);
    ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"x", "40"}}); noErrors(s); NEAR(vol(s), 8000 + 36 * 16 * 3, 1e-6); (void)p;
    {   // A fillet of an earlier feature adds lines to the copy of the face, and removes them again.
        Session z; const int c = ok(z, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "30"}, {"y", "20"}, {"z", "10"}})["feature"]; z.wait(); const double cut = (4 - M_PI) * 4;
        const int q = ok(z, {{"cmd", "sketch.begin"}, {"body", c}, {"face", faceAt(z, c, {0, 0, 1}, 10)}})["sketch"]; z.wait(); ok(z, {{"cmd", "sketch.project"}, {"body", c}, {"face", faceAt(z, c, {0, 0, 1}, 10)}, {"solid", true}}); ok(z, {{"cmd", "sketch.close"}});
        ok(z, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", q}, {"op", "join"}, {"length", "5"}}); noErrors(z); NEAR(vol(z), 9000, 1e-6);
        ok(z, {{"cmd", "history.marker"}, {"feature", c}}); z.wait(); json sides = json::array(); for (int i = 1; i <= 12; ++i) if (const EdgeSig k = edgeSig(z.wait()->bodies.at(c).shape, i); std::fabs(k.dir.z) > 0.9) sides.push_back(i); CHECK(sides.size() == 4);
        const int r = ok(z, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", c}, {"edges", sides}, {"radius", "2"}})["feature"]; ok(z, {{"cmd", "history.marker"}, {"feature", z.state()["features"].back()["id"]}}); noErrors(z); CHECK(sk(z, q)["geos"].size() == 8); NEAR(vol(z), 15 * (600 - cut), 1e-4);
        ok(z, {{"cmd", "feature.edit"}, {"feature", r}, {"radius", "4"}}); noErrors(z); NEAR(vol(z), 15 * (600 - 4 * cut), 1e-4);
        json j; ok(z, {{"cmd", "save"}, {"path", "face_copy.vrcad"}}); std::ifstream("face_copy.vrcad") >> j; CHECK(j["version"] == 14);
        Session y; ok(y, {{"cmd", "load"}, {"path", "face_copy.vrcad"}}); noErrors(y); NEAR(vol(y), 15 * (600 - 4 * cut), 1e-4);
        ok(y, {{"cmd", "feature.suppress"}, {"feature", r}, {"on", true}}); noErrors(y); CHECK(sk(y, q)["geos"].size() == 4); NEAR(vol(y), 9000, 1e-4);
        ok(y, {{"cmd", "feature.suppress"}, {"feature", r}, {"on", false}}); noErrors(y); NEAR(vol(y), 15 * (600 - 4 * cut), 1e-4);
        ok(y, {{"cmd", "sketch.open"}, {"sketch", q}}); ok(y, {{"cmd", "sketch.delete"}, {"ids", {sk(y, q)["geos"][0]["id"]}}}); ok(y, {{"cmd", "sketch.close"}}); ok(y, {{"cmd", "save"}, {"path", "face_copy.vrcad"}}); std::ifstream("face_copy.vrcad") >> j; CHECK(j["version"] < 14);   // Without one line, the sketch does not follow the face.
    }
    {   // From the side, a flat face is one line. The edges of a round face are two circles at the same position.
        Session z; const int c = ok(z, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "5"}, {"height", "8"}})["feature"]; z.wait(); int side = 0; for (int i = 1; i <= 3; ++i) if (!faceInfo(z.wait()->bodies.at(c).shape, i).planar) side = i;
        CHECK(ok(z, {{"cmd", "edge_group"}, {"body", c}, {"face", side}, {"all", true}})["edges"].size() == 2);
        const int q = ok(z, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; z.wait(); CHECK(ok(z, {{"cmd", "sketch.project"}, {"body", c}, {"face", side}})["ids"].size() == 1); CHECK(sk(z, q)["geos"][0]["type"] == "circle");
        CHECK(z.exec({{"cmd", "sketch.project"}, {"body", c}, {"face", 9}})["ok"] == false);
    }
    {   // An edge at a fillet is not sharp, but it is an edge of the face.
        Session z; const int c = ok(z, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "30"}, {"y", "20"}, {"z", "10"}})["feature"]; z.wait(); const int t = faceAt(z, c, {0, 0, 1}, 10); json rim = ok(z, {{"cmd", "edge_group"}, {"body", c}, {"face", t}})["edges"];
        ok(z, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", c}, {"edges", rim}, {"radius", "2"}}); noErrors(z); const int u = faceAt(z, c, {0, 0, 1}, 10);
        const int q = ok(z, {{"cmd", "sketch.begin"}, {"body", c}, {"face", u}})["sketch"]; z.wait(); CHECK(ok(z, {{"cmd", "sketch.project"}, {"body", c}, {"face", u}})["ids"].size() == 4); CHECK(sk(z, q)["geos"].size() == 4);
    }
}
static void largestSizes() {   // The error of a fillet and a chamfer tells the largest size that works.
    Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "30"}, {"y", "20"}, {"z", "10"}})["feature"]; s.wait();
    const int top = faceAt(s, b, {0, 0, 1}, 10); CHECK(top); json rim = s.exec({{"cmd", "edge_group"}, {"body", b}, {"face", top}})["edges"]; CHECK(rim.size() == 4);
    auto error = [&](int f) { auto r = s.wait(); auto it = r->errors.find(f); return it == r->errors.end() ? std::string() : it->second; };
    for (auto* type : {"fillet", "chamfer"}) {
        const int f = ok(s, {{"cmd", "feature.add"}, {"type", type}, {"body", b}, {"edges", rim}, {"radius", "14"}})["feature"]; const std::string e = error(f), mark = "approximately "; const size_t i = e.find(mark);
        CHECK(i != std::string::npos); if (i == std::string::npos) { std::printf("%s\n", e.c_str()); continue; }
        const double most = std::atof(e.c_str() + i + mark.size()); CHECK(most >= 9 && most <= 10); CHECK(e.find("Use a smaller") == std::string::npos);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"radius", std::to_string(most)}}); CHECK(error(f).empty());
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"radius", "0"}}); CHECK(error(f).find("more than zero") != std::string::npos);
        ok(s, {{"cmd", "feature.delete"}, {"feature", f}});
    }
}
static void directEdits() {   // Remove faces and move faces, also of an imported solid (#234)
    auto error = [](Session& s, int f) { auto r = s.wait(); auto it = r->errors.find(f); return it == r->errors.end() ? std::string() : it->second; };
    auto rounds = [](Session& s, int b, double r) { auto q = s.wait(); json n = json::array(); for (int i = 1; i <= 60; ++i) try { EdgeSig e = faceSig(q->bodies.at(b).shape, i); if (e.kind == 12 && std::fabs(e.radius - r) < 1e-6) n.push_back(i); } catch (const KernelError&) { break; } return n; };
    // A plate of 40 x 30 x 10 with a hole (radius 4) and round vertical edges (radius 3), as a file of a different program
    { Session m; int b = ok(m, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "40"}, {"y", "30"}, {"z", "10"}, {"at", {20, 15, 0}}})["feature"]; m.wait();
      auto r = m.wait(); json up = json::array(); for (int i = 1; i <= 12; ++i) if (std::fabs(edgeSig(r->bodies.at(b).shape, i).dir.z) > 0.9) up.push_back(i); CHECK(up.size() == 4);
      ok(m, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", b}, {"edges", up}, {"radius", "3"}}); ok(m, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"op", "cut"}, {"radius", "4"}, {"height", "10"}, {"at", {20, 15, 0}}}); noErrors(m);
      ok(m, {{"cmd", "export"}, {"path", "direct.brep"}}); }
    const double area = 1200 - (4 - PI) * 9, hole = 16 * PI;
    Session s; int b = ok(s, {{"cmd", "import"}, {"path", "direct.brep"}})["feature"]; NEAR(vol(s), 10 * (area - hole), 1e-3); json round = rounds(s, b, 4), corners = rounds(s, b, 3); CHECK(round.size() == 1); CHECK(corners.size() == 4);
    // Remove the hole, and then the round edges
    int f = ok(s, {{"cmd", "feature.add"}, {"type", "remove_faces"}, {"body", b}, {"faces", round}})["feature"]; noErrors(s); NEAR(vol(s), 10 * area, 1e-3); CHECK(s.state()["features"].back()["name"] == "Remove faces 1");
    ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"faces", corners}}); noErrors(s); NEAR(vol(s), 10 * (1200 - hole), 1e-3);
    CHECK(s.exec({{"cmd", "feature.show_before"}, {"feature", f}})["faces"].size() == 4); s.exec({{"cmd", "feature.show_before"}, {"feature", 0}});
    ok(s, {{"cmd", "undo"}}); noErrors(s); NEAR(vol(s), 10 * area, 1e-3); ok(s, {{"cmd", "undo"}}); NEAR(vol(s), 10 * (area - hole), 1e-3);
    // The solid cannot close without its top. It then stays as it was.
    f = ok(s, {{"cmd", "feature.add"}, {"type", "remove_faces"}, {"body", b}, {"faces", {faceAt(s, b, {0, 0, 1}, 10)}}})["feature"]; CHECK(error(s, f).find("cannot close") != std::string::npos); NEAR(vol(s), 10 * (area - hole), 1e-3); ok(s, {{"cmd", "undo"}});
    // Move the top. The hole and the round edges become longer.
    f = ok(s, {{"cmd", "feature.add"}, {"type", "move_faces"}, {"body", b}, {"faces", {faceAt(s, b, {0, 0, 1}, 10)}}, {"distance", "0"}})["feature"]; noErrors(s); NEAR(vol(s), 10 * (area - hole), 1e-3);
    json h = ok(s, {{"cmd", "feature.handle"}, {"feature", f}}); CHECK(h["field"] == "distance"); NEAR(h["direction"][2], 1, 1e-9); NEAR(h["origin"][2], 10, 1e-6); NEAR(h["value"], 0, 1e-9);
    for (double d : {5.0, -4.0}) { ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"distance", std::to_string(d)}, {"live", true}}); noErrors(s); NEAR(vol(s), (10 + d) * (area - hole), 1e-3); h = ok(s, {{"cmd", "feature.handle"}, {"feature", f}}); NEAR(h["origin"][2], 10 + d, 1e-6); }
    // After that, "Pull a face" finds the distance.
    h = ok(s, {{"cmd", "face.handle"}, {"body", b}, {"face", faceAt(s, b, {0, 0, 1}, 6)}}); CHECK(h["feature"] == f); CHECK(h["field"] == "distance"); NEAR(h["scale"], 1, 1e-3); NEAR(h["value"], -4, 1e-9);
    ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"distance", "-10"}}); CHECK(!error(s, f).empty()); NEAR(vol(s), 10 * (area - hole), 1e-3);   // No material stays.
    // A side with its round edges
    ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"distance", "5"}, {"faces", {faceAt(s, b, {1, 0, 0}, 40)}}}); noErrors(s); NEAR(vol(s), 10 * (area - hole + 150), 1e-3);
    // A new radius for the hole: larger and smaller, and with a variable
    ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"faces", round}, {"radius", "5"}}); noErrors(s); NEAR(vol(s), 10 * (area - 25 * PI), 1e-3); { const json p = s.state()["features"].back(); CHECK(!p.contains("distance") && p["radius"] == "5"); }
    h = ok(s, {{"cmd", "feature.handle"}, {"feature", f}}); CHECK(h["field"] == "radius"); NEAR(h["value"], 5, 1e-9); NEAR(std::hypot(h["origin"][0].get<double>() - 20, h["origin"][1].get<double>() - 15), 5, 1e-6);
    ok(s, {{"cmd", "var.set"}, {"name", "r"}, {"expr", "2"}}); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"radius", "r"}}); noErrors(s); NEAR(vol(s), 10 * (area - 4 * PI), 1e-3);
    ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"distance", "1"}}); noErrors(s); NEAR(vol(s), 10 * (area - 9 * PI), 1e-3);   // Out of the solid: the hole becomes smaller.
    CHECK(!s.exec({{"cmd", "feature.edit"}, {"feature", f}, {"radius", ""}})["ok"].get<bool>()); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"radius", "0"}}); CHECK(!error(s, f).empty()); ok(s, {{"cmd", "undo"}});
    ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"radius", "3"}, {"faces", {faceAt(s, b, {0, 0, 1}, 10)}}}); CHECK(error(s, f) == "Select only cylinders, round holes and balls"); ok(s, {{"cmd", "undo"}});
    ok(s, {{"cmd", "save"}, {"path", "direct.vrcad"}}); { std::ifstream i("direct.vrcad"); CHECK(json::parse(i)["version"] == 6); Session z; ok(z, {{"cmd", "load"}, {"path", "direct.vrcad"}}); noErrors(z); NEAR(vol(z), vol(s), 1e-6); }
    CHECK(!s.exec({{"cmd", "feature.add"}, {"type", "move_faces"}, {"body", b}, {"distance", "5"}})["ok"].get<bool>()); CHECK(!s.exec({{"cmd", "feature.add"}, {"type", "move_faces"}, {"body", b}, {"faces", {1}}})["ok"].get<bool>());
    {   // A solid of the app: the faces follow a change of its size. Faces with an angle stay on their planes.
        Session z; int x = ok(z, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "10"}})["feature"]; z.wait();
        ok(z, {{"cmd", "feature.add"}, {"type", "draft"}, {"body", x}, {"faces", {faceAt(z, x, {1, 0, 0}, 10), faceAt(z, x, {-1, 0, 0}, 10)}}, {"angle", "10"}}); const double t = std::tan(PI / 18); auto want = [&](double l) { return 20 * (20 * l - l * l * t); }; NEAR(vol(z), want(10), 1e-3);
        int g = ok(z, {{"cmd", "feature.add"}, {"type", "move_faces"}, {"body", x}, {"faces", {faceAt(z, x, {0, 0, 1}, 10)}}, {"distance", "5"}})["feature"]; noErrors(z); NEAR(vol(z), want(15), 1e-3);
        ok(z, {{"cmd", "feature.edit"}, {"feature", g}, {"distance", "-5"}}); noErrors(z); NEAR(vol(z), want(5), 1e-3); ok(z, {{"cmd", "feature.edit"}, {"feature", x}, {"z", "20"}}); noErrors(z); NEAR(vol(z), want(15), 1e-3);
    }
    {   // Two sides at the same time, a chamfered hole in a solid with round edges, a round hole from two halves, and a ball
        const TopoDS_Shape box = makeBox(gp_Ax3(gp_Pnt(20, 15, 0), gp_Dir(0, 0, 1)), 40, 30, 10); auto at = [&](const TopoDS_Shape& q, Vec3 n) { int best = 0; double top = -1e9; for (int i = 1;; ++i) try { FaceInfo k = faceInfo(q, i); const double d = k.origin.x * n.x + k.origin.y * n.y + k.origin.z * n.z; if (k.planar && k.normal.x * n.x + k.normal.y * n.y + k.normal.z * n.z > 1 - 1e-9 && d > top) { top = d; best = i; } } catch (const KernelError&) { return best; } };
        auto pin = [](double x, double y, double z, double r, double h2) { return makeCylinder(gp_Ax3(gp_Pnt(x, y, z), gp_Dir(0, 0, 1)), r, h2); }; auto roundFace = [](const TopoDS_Shape& q, int kind, double r) { std::vector<int> n; for (int i = 1;; ++i) try { EdgeSig e = faceSig(q, i); if (e.kind == kind && std::fabs(e.radius - r) < 1e-6) n.push_back(i); } catch (const KernelError&) { return n; } };
        const double v0 = volume(box); NEAR(volume(moveFaces(box, {at(box, {1, 0, 0}), at(box, {0, 1, 0})}, 5)), 45 * 35 * 10, 1e-3); NEAR(volume(moveFaces(box, {1, 2, 3, 4, 5, 6}, 1)), 42 * 32 * 12, 1e-3);
        std::vector<EdgeSig> e; for (int i : sharpEdges(box)) e.push_back(edgeSig(box, i)); const TopoDS_Shape soft = fillet(box, e, 2); const double vs = exactVolume(soft), top = 1200 - 4 * (4 - PI);
        NEAR(exactVolume(moveFaces(soft, {at(soft, {0, 0, 1})}, 5)), vs + 5 * top, 1e-2); NEAR(exactVolume(moveFaces(soft, {at(soft, {0, 0, 1})}, -3)), vs - 3 * top, 1e-2);
        const TopoDS_Shape sunk = boolean(boolean(soft, pin(20, 15, -1, 4, 20), '-'), makeCone(gp_Ax3(gp_Pnt(20, 15, 8), gp_Dir(0, 0, 1)), 4, 6, 2), '-'); auto gone = [&](double r) { const double k = 6 - r; return PI * (r * r * (10 - k) + k * (36 + 6 * r + r * r) / 3); };
        const auto wall = roundFace(sunk, 12, 4); CHECK(wall.size() == 1); for (double r : {5.0, 3.0}) NEAR(exactVolume(roundFaces(sunk, wall, r)), exactVolume(sunk) + gone(4) - gone(r), 1e-2);
        bool refused = false; try { moveFaces(sunk, {at(sunk, {0, 0, 1})}, 2); } catch (const KernelError&) { refused = true; } CHECK(refused);   // No correct method yet. An error is better than an incorrect solid.
        TopoDS_Shape two = boolean(boolean(box, pin(20, 15, -1, 4, 20), '-'), makeBox(gp_Ax3(gp_Pnt(20, 25, -1), gp_Dir(0, 0, 1)), 60, 20, 20), '-'); NEAR(exactVolume(roundFaces(two, roundFace(two, 12, 4), 5)), 6000 - 125 * PI, 1e-2);   // Only a half of a hole
        const TopoDS_Shape dome = boolean(box, makeSphere(gp_Ax3(gp_Pnt(20, 15, 10), gp_Dir(0, 0, 1)), 4), '+'); NEAR(exactVolume(roundFaces(dome, roundFace(dome, 13, 4), 5)), v0 + 250 * PI / 3, 1e-2); NEAR(exactVolume(removeFaces(dome, roundFace(dome, 13, 4))), v0, 1e-3);
    }
    auto howMany = [](const TopoDS_Shape& q, TopAbs_ShapeEnum t) { TopTools_IndexedMapOfShape m; TopExp::MapShapes(q, t, m); return m.Extent(); };
    {   // Many adjacent faces: the foot of a box with holes for magnets, and the edge at its top (#370)
        GridShape g; g.columns = 2; g.magnets = true; const TopoDS_Shape box = makeGrid(gp_Ax3(), g); int foot = 0, top = 0;
        for (int i = 1; i <= howMany(box, TopAbs_FACE); ++i) { const FaceInfo q = faceInfo(box, i); if (q.kind == "plane" && std::fabs(q.origin.z) < 1e-6 && q.origin.x < -20) foot = i; if (q.kind == "plane" && std::fabs(q.origin.z - 25.15) < 1e-6) top = i; }
        CHECK(foot > 0 && top > 0); std::string why; try { removeFaces(box, {foot}); } catch (const KernelError& e) { why = e.text; } CHECK(why.find("cannot close") != std::string::npos);
        const TopoDS_Shape sharp = removeFaces(box, {top}); CHECK(BRepCheck_Analyzer(sharp).IsValid()); NEAR(exactVolume(sharp), 27242.112, 0.01);
    }
}
static void placeSolids() {   // A solid on a different solid: face on face, axis on axis (#230)
    auto refuse = [](Session& s, const json& c, const char* text) { auto r = s.exec(c); CHECK(r["ok"] == false && r["error"].get<std::string>().find(text) != std::string::npos); };
    auto error = [](Session& s, int f, const char* text) { auto r = s.wait(); CHECK(r->errors.count(f) && r->errors.at(f).find(text) != std::string::npos); };
    auto shape = [](Session& s, int b) { return s.wait()->bodies.at(b).shape; };
    auto face = [&](Session& s, int b, gp_Dir n, double at) { auto q = shape(s, b); TopTools_IndexedMapOfShape m; TopExp::MapShapes(q, TopAbs_FACE, m); for (int i = 1; i <= m.Extent(); ++i) if (auto f = faceInfo(q, i); f.planar && gp_Vec(f.normal.x, f.normal.y, f.normal.z).Dot(gp_Vec(n)) > 1 - 1e-9 && std::fabs(gp_Vec(f.origin.x, f.origin.y, f.origin.z).Dot(gp_Vec(n)) - at) < 1e-6) return i; CHECK(false); return 0; };
    auto round = [&](Session& s, int b, double x) { auto q = shape(s, b); TopTools_IndexedMapOfShape m; TopExp::MapShapes(q, TopAbs_FACE, m); for (int i = 1; i <= m.Extent(); ++i) if (auto f = faceInfo(q, i); f.kind == "cylinder" && std::fabs(f.origin.x - x) < 0.1) return i; CHECK(false); return 0; };
    auto box = [](Session& s, int b) { s.wait(); auto m = ok(s, {{"cmd", "measure"}, {"body", b}}); std::array<double, 6> r; for (int i = 0; i < 3; ++i) { r[(size_t)i] = m["min"][(size_t)i]; r[(size_t)i + 3] = m["max"][(size_t)i]; } return r; };
    auto is = [&](Session& s, int b, std::array<double, 6> want) { noErrors(s); auto r = box(s, b); bool good = true; for (size_t i = 0; i < 6; ++i) good &= std::fabs(r[i] - want[i]) < 1e-4; if (!good) std::printf("  %g %g %g - %g %g %g\n", r[0], r[1], r[2], r[3], r[4], r[5]); return good; };
    auto num = [](double x) { char t[40]; std::snprintf(t, sizeof t, "%.12g", x); return std::string(t); }; auto list = [](json a) { return json::array({a}); };
    auto block = [=](Session& s, double x, double y, double z, json at) { return ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", num(x)}, {"y", num(y)}, {"z", num(z)}, {"at", at}, {"op", "new"}})["feature"].get<int>(); };
    auto drill = [=](Session& s, int b, double z, json points, double d) { const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}, {"offset", num(z)}})["sketch"]; for (auto& p : points) ok(s, {{"cmd", "sketch.add"}, {"kind", "point"}, {"points", json::array({p})}}); ok(s, {{"cmd", "sketch.close"}}); ok(s, {{"cmd", "feature.add"}, {"type", "hole"}, {"sketch", k}, {"diameter", num(d)}, {"through", true}, {"body", b}}); noErrors(s); };
    {   // Face on face: the solid turns, touches, and follows the sizes.
        Session s; const int a = block(s, 40, 40, 10, {0, 0, 0}), b = block(s, 4, 6, 20, {100, 0, 0});
        const int f = ok(s, {{"cmd", "feature.add"}, {"type", "place"}, {"body", b}, {"to_body", a}, {"pairs", list({{"face", face(s, b, gp_Dir(1, 0, 0), 102)}, {"to_face", face(s, a, gp_Dir(0, 0, 1), 10)}})}})["feature"];
        CHECK(is(s, b, {-10, -3, 10, 10, 3, 14}) || is(s, b, {-10, -3, 10, 10, 3, 14}));
        ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"z", "15"}}); CHECK(is(s, b, {-10, -3, 15, 10, 3, 19})); ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"x", "8"}}); CHECK(is(s, b, {-10, -3, 15, 10, 3, 23}));
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"distance", "0.5"}, {"x", "2"}, {"y", "-3"}}); CHECK(is(s, b, {-8, -6, 15.5, 12, 0, 23.5}));
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"angle", "90"}, {"x", ""}, {"y", ""}, {"distance", ""}}); CHECK(is(s, b, {-3, -10, 15, 3, 10, 23}));
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"flips", list(true)}, {"angle", ""}}); CHECK(is(s, b, {-10, -3, 7, 10, 3, 15}));   // The two faces now look in the same direction.
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"flips", list(false)}}); CHECK(is(s, b, {-10, -3, 15, 10, 3, 23}));
        ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"at", {100, 50, 7}}}); CHECK(is(s, b, {-10, -3, 15, 10, 3, 23}));   // The first position does not matter.
        // A later feature on the solid goes with it. A new selection uses the solid before this feature.
        const int top = face(s, b, gp_Dir(0, 0, 1), 23), k = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", top}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}, {1, 0}}}}); ok(s, {{"cmd", "sketch.close"}}); ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "5"}, {"body", b}}); CHECK(is(s, b, {-10, -3, 15, 10, 3, 28}));
        ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"z", "10"}}); CHECK(is(s, b, {-10, -3, 10, 10, 3, 23}));
        json j; ok(s, {{"cmd", "save"}, {"path", "place.vrcad"}}); std::ifstream("place.vrcad") >> j; CHECK(j["version"] == 6); { Session q; ok(q, {{"cmd", "load"}, {"path", "place.vrcad"}}); CHECK(is(q, b, {-10, -3, 10, 10, 3, 23})); ok(q, {{"cmd", "feature.edit"}, {"feature", a}, {"z", "12"}}); CHECK(is(q, b, {-10, -3, 12, 10, 3, 25})); }
        for (auto& x : j["features"]) if (x["type"] == "place") { x["p"]["to_sigs"] = json::array(); x["p"]["flips"] = 3; x["p"].erase("now"); } { std::ofstream("place2.vrcad") << j; Session q; auto l = q.exec({{"cmd", "load"}, {"path", "place2.vrcad"}}); CHECK(l["ok"] == false || q.wait()->errors.count(f)); }   // A damaged file does not stop the app.
        auto st = s.state()["features"]; for (auto& x : st) if (x["type"] == "place") { CHECK(x["pair_count"] == 1); CHECK(!x.contains("own_sigs") && !x.contains("to_sigs") && !x.contains("rest")); }
        refuse(s, {{"cmd", "feature.add"}, {"type", "place"}, {"body", b}, {"to_body", b}, {"pairs", list({{"face", 1}, {"to_face", 1}})}}, "different solids"); refuse(s, {{"cmd", "feature.add"}, {"type", "place"}, {"body", b}, {"to_body", a}}, "Select two faces");
        refuse(s, {{"cmd", "feature.edit"}, {"feature", f}, {"flips", json::array({true, false})}}, "one value"); refuse(s, {{"cmd", "feature.delete"}, {"feature", a}}, "use it");
    }
    {   // A plate with two holes on a plate with two holes. The second plate is turned and is at a different place.
        Session s; const int a = block(s, 60, 30, 10, {0, 0, 0}); drill(s, a, 10, {{-20, 0}, {15, 5}}, 5); const int b = block(s, 50, 20, 4, {0, 0, 50}); drill(s, b, 54, {{-20, 0}, {15, 5}}, 5.5); ok(s, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", b}, {"dx", "200"}, {"rx", "20"}, {"ry", "30"}, {"rz", "70"}}); noErrors(s);
        // The holes and the bottom of the turned plate
        auto find = [&](int i, bool hole) { auto q = shape(s, b); TopTools_IndexedMapOfShape m; TopExp::MapShapes(q, TopAbs_FACE, m); std::vector<std::pair<double, int>> v; gp_Trsf t = s.wait()->moves.back().at(b); for (int k = 1; k <= m.Extent(); ++k) { auto f = faceInfo(q, k); gp_Pnt c(f.origin.x, f.origin.y, f.origin.z); c.Transform(t.Inverted()); if (hole ? f.kind == "cylinder" : f.planar && std::fabs(c.Z() - 50) < 1e-6) v.push_back({c.X(), k}); } std::sort(v.begin(), v.end()); CHECK((int)v.size() > i); return v[(size_t)i].second; };
        const int h1 = find(0, true), h2 = find(1, true), low = find(0, false), top = face(s, a, gp_Dir(0, 0, 1), 10), g1 = round(s, a, -20), g2 = round(s, a, 15);
        const json p0 = {{"face", low}, {"to_face", top}}, p1 = {{"face", h1}, {"to_face", g1}}, p2 = {{"face", h2}, {"to_face", g2}};
        for (auto& all : std::vector<json>{json::array({p0, p1, p2}), json::array({p1, p2, p0}), json::array({p1, p0, p2})}) {   // The sequence of the pairs does not matter.
            const int f = ok(s, {{"cmd", "feature.add"}, {"type", "place"}, {"body", b}, {"to_body", a}, {"pairs", all}})["feature"]; const bool up = is(s, b, {-25, -10, 10, 25, 10, 14}); CHECK(up);
            ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"angle", "5"}}); error(s, f, "give the angle"); ok(s, {{"cmd", "undo"}}); ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"z", "12"}}); noErrors(s); CHECK(std::fabs(box(s, b)[2] - 12) < 1e-4); ok(s, {{"cmd", "undo"}}); ok(s, {{"cmd", "undo"}}); s.wait();
        }
        const int f = ok(s, {{"cmd", "feature.add"}, {"type", "place"}, {"body", b}, {"to_body", a}, {"pairs", list(p1)}})["feature"]; noErrors(s); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"angle", "40"}, {"distance", "3"}}); noErrors(s);
        refuse(s, {{"cmd", "feature.edit"}, {"feature", f}, {"pairs", list({{"face", h1}, {"to_face", top}})}}, "two flat faces, or two round"); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"x", "4"}}); error(s, f, "along the face");
    }
    {   // A round edge on a round edge: the centers agree. A box in a corner: three pairs of flat faces.
        Session s; const int a = block(s, 30, 30, 10, {0, 0, 0}); drill(s, a, 10, {{5, 5}}, 8); const int c = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "3"}, {"height", "20"}, {"at", {60, 0, 0}}, {"plane", "YZ"}, {"op", "new"}})["feature"]; noErrors(s);
        auto edge = [&](int b, double r, gp_Pnt at) { auto q = shape(s, b); TopTools_IndexedMapOfShape m; TopExp::MapShapes(q, TopAbs_EDGE, m); for (int i = 1; i <= m.Extent(); ++i) { gp_Ax1 l; BRepAdaptor_Curve k(TopoDS::Edge(m(i))); if (k.GetType() == GeomAbs_Circle && std::fabs(k.Circle().Radius() - r) < 1e-6 && k.Circle().Location().Distance(at) < 1e-6) return i; } CHECK(false); return 0; };
        const int f = ok(s, {{"cmd", "feature.add"}, {"type", "place"}, {"body", c}, {"to_body", a}, {"pairs", list({{"edge", edge(c, 3, gp_Pnt(60, 0, 0))}, {"to_edge", edge(a, 4, gp_Pnt(5, 5, 10))}})}})["feature"]; noErrors(s); auto r = box(s, c); const bool up = r[2] > 9; CHECK(is(s, c, {2, 2, up ? 10.0 : -10.0, 8, 8, up ? 30.0 : 10.0}));
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"flips", list(true)}}); CHECK(is(s, c, {2, 2, up ? -10.0 : 10.0, 8, 8, up ? 10.0 : 30.0}));
        const int b = block(s, 4, 6, 8, {80, 80, 80}); auto pair = [&](gp_Dir n, double x, gp_Dir m, double y) { return json{{"face", face(s, b, n, x)}, {"to_face", face(s, a, m, y)}}; };
        ok(s, {{"cmd", "feature.add"}, {"type", "place"}, {"body", b}, {"to_body", a}, {"pairs", json::array({pair(gp_Dir(0, 0, -1), -80, gp_Dir(0, 0, 1), 10), pair(gp_Dir(1, 0, 0), 82, gp_Dir(1, 0, 0), 15), pair(gp_Dir(0, 1, 0), 83, gp_Dir(0, 1, 0), 15)})}}); CHECK(is(s, b, {11, 9, 10, 15, 15, 18}));
    }
}
static void splitSolids() {   // Divides a solid (#231)
    auto refuse = [](Session& s, const json& c, const char* text) { auto r = s.exec(c); CHECK(r["ok"] == false && r["error"].get<std::string>().find(text) != std::string::npos); };
    auto error = [](Session& s, int f, const char* text) { auto r = s.wait(); CHECK(r->errors.count(f) && r->errors.at(f).find(text) != std::string::npos); };
    auto vol = [](Session& s, int b) { auto r = s.wait(); CHECK(r->errors.empty() && r->bodies.count(b)); if (!r->bodies.count(b)) return 0.0; CHECK(BRepCheck_Analyzer(r->bodies.at(b).shape).IsValid()); return volume(r->bodies.at(b).shape); };
    auto top = [](Session& s, int b, gp_Dir n, double at) { auto q = s.wait()->bodies.at(b).shape; TopTools_IndexedMapOfShape m; TopExp::MapShapes(q, TopAbs_FACE, m); for (int i = 1; i <= m.Extent(); ++i) if (auto f = faceInfo(q, i); f.planar && gp_Vec(f.normal.x, f.normal.y, f.normal.z).Dot(gp_Vec(n)) > 1 - 1e-9 && std::fabs(gp_Vec(f.origin.x, f.origin.y, f.origin.z).Dot(gp_Vec(n)) - at) < 1e-6) return i; CHECK(false); return 0; };
    auto box = [](Session& s) { return ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "30"}, {"z", "10"}, {"op", "new"}})["feature"].get<int>(); };
    auto lines = [](Session& s, const json& p) { for (size_t i = 0; i + 1 < p.size(); ++i) ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", json::array({p[i], p[i + 1]})}}); ok(s, {{"cmd", "sketch.close"}}); };
    {   // A base plane with a distance. The solid keeps its id at the back, and the front is a new solid.
        Session s; const int a = box(s); s.wait(); ok(s, {{"cmd", "solid.set"}, {"body", a}, {"color", "#ff0000"}, {"name", "Case"}}); ok(s, {{"cmd", "var.set"}, {"name", "cut"}, {"expr", "4"}});
        const int f = ok(s, {{"cmd", "feature.add"}, {"type", "split"}, {"body", a}, {"plane", "XY"}, {"distance", "cut"}})["feature"]; NEAR(vol(s, a), 2400, 1e-6); NEAR(vol(s, f), 3600, 1e-6); CHECK(s.wait()->bodies.size() == 2);
        { const json look = s.state()["solids"].value(std::to_string(f), json::object()); CHECK(look.value("color", "") == "#ff0000" && !look.contains("name")); }
        ok(s, {{"cmd", "var.set"}, {"name", "cut"}, {"expr", "7"}}); NEAR(vol(s, f), 1800, 1e-6); auto h = ok(s, {{"cmd", "feature.handle"}, {"feature", f}}); NEAR(h["value"].get<double>(), 7, 1e-9); NEAR(h["origin"][2].get<double>(), 7, 1e-9); NEAR(h["direction"][2].get<double>(), 1, 1e-9); CHECK(h["field"] == "distance");
        // Later features stay on their solid. An old face of the new solid comes from the box.
        const int side = top(s, f, gp_Dir(0, 0, 1), 10), k = ok(s, {{"cmd", "sketch.begin"}, {"body", f}, {"face", side}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}, {2, 0}}}}); ok(s, {{"cmd", "sketch.close"}});
        ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "5"}, {"body", f}}); NEAR(vol(s, f), 1800 + 20 * std::acos(-1.0), 0.01); NEAR(vol(s, a), 4200, 1e-6);
        CHECK(ok(s, {{"cmd", "face_info"}, {"body", f}, {"face", top(s, f, gp_Dir(1, 0, 0), 10)}})["feature"] == a); CHECK(ok(s, {{"cmd", "face_info"}, {"body", f}, {"face", top(s, f, gp_Dir(0, 0, -1), -7)}})["feature"] == f); CHECK(ok(s, {{"cmd", "face_info"}, {"body", a}, {"face", top(s, a, gp_Dir(0, 0, 1), 7)}})["feature"] == f);
        ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"z", "12"}}); NEAR(vol(s, f), 3000 + 20 * std::acos(-1.0), 0.01); ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"z", "10"}});
        json j; ok(s, {{"cmd", "save"}, {"path", "split.vrcad"}}); std::ifstream("split.vrcad") >> j; CHECK(j["version"] == 6); { Session q; ok(q, {{"cmd", "load"}, {"path", "split.vrcad"}}); NEAR(vol(q, a), 4200, 1e-6); NEAR(vol(q, f), 1800 + 20 * std::acos(-1.0), 0.01); }
        refuse(s, {{"cmd", "feature.delete"}, {"feature", f}}, "use it"); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"distance", "10"}}); error(s, f, "does not cut"); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"distance", "-1"}}); error(s, f, "does not cut"); CHECK(s.wait()->bodies.size() == 1);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"distance", "3"}}); NEAR(vol(s, a), 1800, 1e-6);
        refuse(s, {{"cmd", "feature.edit"}, {"feature", f}, {"keep", "left"}}, "Keep"); refuse(s, {{"cmd", "feature.add"}, {"type", "split"}, {"body", a}}, "Select a plane");
    }
    {   // Only one side, a flat face with a distance, and a solid that moved
        Session s; const int a = box(s); const int f = ok(s, {{"cmd", "feature.add"}, {"type", "split"}, {"body", a}, {"plane", "YZ"}, {"distance", "4"}, {"keep", "front"}})["feature"]; NEAR(vol(s, a), 1800, 1e-6); CHECK(s.wait()->bodies.size() == 1);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"keep", "back"}}); NEAR(vol(s, a), 4200, 1e-6); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"keep", "both"}}); NEAR(vol(s, a), 4200, 1e-6); NEAR(vol(s, f), 1800, 1e-6);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"plane_body", a}, {"plane_face", 0}, {"plane", "XZ"}, {"distance", ""}}); NEAR(vol(s, a), 3000, 1e-6); ok(s, {{"cmd", "undo"}}); ok(s, {{"cmd", "undo"}}); ok(s, {{"cmd", "undo"}}); ok(s, {{"cmd", "undo"}}); CHECK(s.wait()->bodies.size() == 1);
        ok(s, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", a}, {"dx", "50"}, {"rx", "30"}}); s.wait(); int up = 0; { auto q = s.wait()->bodies.at(a).shape; for (int i = 1; i <= 6; ++i) if (auto x = faceInfo(q, i); x.normal.z > 0.8) up = i; }
        const int g = ok(s, {{"cmd", "feature.add"}, {"type", "split"}, {"body", a}, {"plane_body", a}, {"plane_face", up}, {"distance", "-2.5"}})["feature"]; NEAR(vol(s, a), 4500, 1e-6); NEAR(vol(s, g), 1500, 1e-6);
        ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"z", "15"}}); NEAR(vol(s, a), 7500, 1e-6); NEAR(vol(s, g), 1500, 1e-6); auto h = ok(s, {{"cmd", "feature.handle"}, {"feature", g}}); NEAR(h["value"].get<double>(), -2.5, 1e-9); CHECK(h["direction"][2] > 0.8);
        // A face of the new solid goes through the split and the movement to the box.
        auto q = s.wait()->bodies.at(g).shape; for (int i = 1; i <= 6; ++i) if (auto x = faceInfo(q, i); x.normal.z > 0.8 || std::fabs(x.normal.x) > 0.9) CHECK(ok(s, {{"cmd", "face_info"}, {"body", g}, {"face", i}})["feature"] == a);
        auto fh = s.exec({{"cmd", "face.handle"}, {"body", g}, {"face", up}}); CHECK(fh["ok"] == true); CHECK(fh["feature"] == a);
        ok(s, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", g}, {"dz", "20"}}); NEAR(vol(s, g), 1500, 1e-6); NEAR(vol(s, a), 7500, 1e-6);
    }
    {   // The lines of a sketch: an open line whose ends are in the solid, a line with an arc, a closed shape, and lines that do not divide it
        Session s; const int a = box(s); int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; const int l = ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{-5, 5}, {5, 5}}}})["ids"][0]; (void)l; ok(s, {{"cmd", "sketch.close"}});
        const int f = ok(s, {{"cmd", "feature.add"}, {"type", "split"}, {"body", a}, {"sketch", k}})["feature"]; NEAR(vol(s, f), 2000, 1e-6); NEAR(vol(s, a), 4000, 1e-6);
        k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}, {"offset", "40"}})["sketch"]; lines(s, {{0, -30}, {0, -10}, {4, -6}, {4, 30}}); refuse(s, {{"cmd", "feature.edit"}, {"feature", f}, {"sketch", k}}, "does not exist");
        ok(s, {{"cmd", "feature.delete"}, {"feature", f}}); const int g = ok(s, {{"cmd", "feature.add"}, {"type", "split"}, {"body", a}, {"sketch", k}})["feature"]; const double left = 5 * 10 + 12 * 4 + 21 * 14; NEAR(vol(s, g), left * 10, 1e-6); NEAR(vol(s, a), 6000 - left * 10, 1e-6);
        k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{-5, 0}, {-3, 0}}}}); ok(s, {{"cmd", "sketch.close"}});
        const int h = ok(s, {{"cmd", "feature.add"}, {"type", "split"}, {"body", g}, {"sketch", k}, {"keep", "both"}})["feature"]; const double pi = std::acos(-1.0); CHECK(std::fabs(vol(s, h) - 40 * pi) < 0.01); CHECK(s.wait()->bodies.size() == 3); refuse(s, {{"cmd", "feature.handle"}, {"feature", h}}, "no handle"); refuse(s, {{"cmd", "feature.edit"}, {"feature", h}, {"distance", "2"}}, "Only a plane");
        for (auto& p : std::vector<json>{{{100, -30}, {100, 30}}, {{0, 0}, {5, 0}, {5, 5}, {2, 5}, {2, -5}}}) {   // A line that misses the solid, and a line that touches itself
            k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; lines(s, p); const int e = ok(s, {{"cmd", "feature.add"}, {"type", "split"}, {"body", a}, {"sketch", k}})["feature"]; auto r = s.wait(); CHECK(r->errors.count(e)); CHECK(r->bodies.size() == 3); ok(s, {{"cmd", "feature.delete"}, {"feature", e}});
        }
    }
}
static void scaleSolids() {   // Changes the size of a solid (#245), and its weight data (#246)
    auto refuse = [](Session& s, const json& c, const char* text) { auto r = s.exec(c); CHECK(r["ok"] == false && r["error"].get<std::string>().find(text) != std::string::npos); };
    auto shape = [](Session& s, int b) { auto r = s.wait(); for (auto& e : r->errors) std::printf("  %s\n", e.second.c_str()); CHECK(r->errors.empty() && r->bodies.count(b)); auto q = r->bodies.at(b).shape; CHECK(BRepCheck_Analyzer(q).IsValid()); return q; };
    auto is = [&](Session& s, int b, std::array<double, 6> w) { Vec3 lo, hi; exactBounds(shape(s, b), lo, hi); const double g[6] = {lo.x, lo.y, lo.z, hi.x, hi.y, hi.z}; bool good = true; for (int i = 0; i < 6; ++i) good &= std::fabs(g[i] - w[i]) < 1e-5; if (!good) std::printf("  box %g %g %g, %g %g %g\n", g[0], g[1], g[2], g[3], g[4], g[5]); return good; };
    auto face = [&](Session& s, int b, gp_Dir n) { auto q = shape(s, b); TopTools_IndexedMapOfShape m; TopExp::MapShapes(q, TopAbs_FACE, m); int best = 0; double far = -1e9; for (int i = 1; i <= m.Extent(); ++i) if (auto f = faceInfo(q, i); f.planar && gp_Vec(f.normal.x, f.normal.y, f.normal.z).Dot(gp_Vec(n)) > 1 - 1e-6) { const double d = gp_Vec(f.origin.x, f.origin.y, f.origin.z).Dot(gp_Vec(n)); if (d > far) { far = d; best = i; } } CHECK(best > 0); return best; };
    auto box = [](Session& s) { return ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "30"}, {"z", "10"}, {"op", "new"}})["feature"].get<int>(); };   // -10..10, -15..15, 0..10
    auto hole = [&](Session& s, int b, gp_Dir n, const char* depth) { const int k = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", face(s, b, n)}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}, {2, 0}}}}); ok(s, {{"cmd", "sketch.close"}}); return ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", depth}, {"body", b}, {"op", "join"}})["feature"].get<int>(); };
    const double pi = std::acos(-1.0);
    {   // One factor, and the three points that stay
        Session s; const int a = box(s); ok(s, {{"cmd", "var.set"}, {"name", "k"}, {"expr", "2"}}); const int f = ok(s, {{"cmd", "feature.add"}, {"type", "scale"}, {"body", a}, {"factor", "k"}})["feature"]; CHECK(is(s, a, {-20, -30, -5, 20, 30, 15})); { Session q; const int b = box(q); ok(q, {{"cmd", "feature.add"}, {"type", "scale"}, {"body", b}, {"factor", "2"}}); q.wait(); auto m = ok(q, {{"cmd", "measure"}, {"body", b}, {"feature", b}}); NEAR(m["max"][0].get<double>() - m["min"][0].get<double>(), 20, 1e-4); err(q, {{"cmd", "measure"}, {"body", b}, {"feature", 99}}); }   // The size before a later feature
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"fixed", "origin"}}); CHECK(is(s, a, {-20, -30, 0, 20, 30, 20})); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"corner", {10, 15, 10}}}); CHECK(is(s, a, {-30, -45, -10, 10, 15, 10}));
        CHECK(!s.state()["features"].back().contains("corner_sig")); ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"z", "12"}}); CHECK(is(s, a, {-30, -45, -12, 10, 15, 12})); ok(s, {{"cmd", "var.set"}, {"name", "k"}, {"expr", "50 / 100"}}); CHECK(is(s, a, {0, 0, 6, 10, 15, 12}));
        json j; ok(s, {{"cmd", "save"}, {"path", "scale.vrcad"}}); std::ifstream("scale.vrcad") >> j; CHECK(j["version"] == 7); { Session q; ok(q, {{"cmd", "load"}, {"path", "scale.vrcad"}}); CHECK(is(q, a, {0, 0, 6, 10, 15, 12})); }
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"x", "2"}}); CHECK(is(s, a, {-30, 0, 6, 10, 15, 12})); ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"z", "10"}}); CHECK(is(s, a, {-30, 0, 5, 10, 15, 10}));
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"factor", "3"}, {"fixed", "origin"}}); CHECK(is(s, a, {-30, -45, 0, 30, 45, 30}));
        refuse(s, {{"cmd", "feature.edit"}, {"feature", f}, {"factor", "0"}}, "0.001"); refuse(s, {{"cmd", "feature.edit"}, {"feature", f}, {"factor", "-1"}}, "0.001"); refuse(s, {{"cmd", "feature.add"}, {"type", "scale"}, {"body", a}}, "missing"); refuse(s, {{"cmd", "feature.edit"}, {"feature", f}, {"fixed", "top"}}, "point that stays"); refuse(s, {{"cmd", "feature.add"}, {"type", "scale"}, {"body", a}, {"factor", "2"}, {"fixed", "corner"}}, "Select a corner");
        CHECK(is(s, a, {-30, -45, 0, 30, 45, 30})); s.exec({{"cmd", "feature.edit"}, {"feature", f}, {"factor", "1"}}); CHECK(is(s, a, {-10, -15, 0, 10, 15, 10}));
    }
    for (const bool same : {true, false}) {   // Later features stay on their faces when a size or the scale changes.
        Session s; const int a = box(s), before = hole(s, a, gp_Dir(1, 0, 0), "4"); json c = {{"cmd", "feature.add"}, {"type", "scale"}, {"body", a}, {"fixed", "origin"}}; if (same) c["factor"] = "2"; else { c["x"] = "2"; c["y"] = "3"; c["z"] = "1.5"; }
        const int f = ok(s, c)["feature"]; const double x = 2, y = same ? 2 : 3, z = same ? 2 : 1.5, vol0 = (6000 + 16 * pi) * x * y * z; NEAR(exactVolume(shape(s, a)), vol0, 1e-3 * vol0); { auto q = shape(s, a); TopTools_IndexedMapOfShape m; TopExp::MapShapes(q, TopAbs_FACE, m); int flat = 0; for (int i = 1; i <= m.Extent(); ++i) flat += faceInfo(q, i).planar; CHECK(flat == 7); }
        const int top = hole(s, a, gp_Dir(0, 0, 1), "5"), side = hole(s, a, gp_Dir(0, 1, 0), "6"); (void)top; (void)side; const double h = 10 * z, w = 15 * y; CHECK(is(s, a, {-20, -w, 0, 28, w + 6, h + 5}));
        ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"z", "20"}}); CHECK(is(s, a, {-20, -w, 0, 28, w + 6, 2 * h + 5})); ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"z", "10"}});
        if (same) c = {{"factor", "4"}}; else c = {{"x", "4"}, {"y", "6"}, {"z", "3"}}; c["cmd"] = "feature.edit"; c["feature"] = f; ok(s, c); CHECK(is(s, a, {-40, -2 * w, 0, 56, 2 * w + 6, 2 * h + 5})); if (same) ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"factor", "0.5"}}); else ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"x", "0.5"}}); CHECK(s.wait()->errors.empty());
        ok(s, {{"cmd", "undo"}}); CHECK(ok(s, {{"cmd", "face_info"}, {"body", a}, {"face", face(s, a, gp_Dir(1, 0, 0))}})["feature"] == before); CHECK(ok(s, {{"cmd", "face_features"}, {"body", a}})["features"][face(s, a, gp_Dir(1, 0, 0)) - 1] == before);
        if (!same) { refuse(s, {{"cmd", "feature.handle"}, {"feature", before}}, "different factors"); refuse(s, {{"cmd", "face.handle"}, {"body", a}, {"face", face(s, a, gp_Dir(-1, 0, 0))}}, "different factors"); } else { auto g = ok(s, {{"cmd", "feature.handle"}, {"feature", before}}); { NEAR(g["scale"].get<double>(), 0.25, 1e-9); NEAR(g["origin"][0].get<double>(), 40, 20); } }
        if (same) { auto g = ok(s, {{"cmd", "face.handle"}, {"body", a}, {"face", face(s, a, gp_Dir(-1, 0, 0))}}); NEAR(g["scale"].get<double>(), 0.5, 1e-6); }
        json j; ok(s, {{"cmd", "save"}, {"path", "scale2.vrcad"}}); Session q; ok(q, {{"cmd", "load"}, {"path", "scale2.vrcad"}}); CHECK(is(q, a, {-40, -2 * w, 0, 56, 2 * w + 6, 2 * h + 5}));
        // A pattern of the feature after the scale, a hole edge that gets a fillet, and a movement after the scale
        ok(s, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", a}, {"dx", "100"}}); CHECK(is(s, a, {60, -2 * w, 0, 156, 2 * w + 6, 2 * h + 5}));
    }
    {   // Round solids become splines, but their size and volume are exact.
        Session s; const int a = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "10"}, {"height", "20"}, {"op", "new"}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "scale"}, {"body", a}, {"x", "2"}, {"fixed", "origin"}}); NEAR(exactVolume(shape(s, a)), 4000 * pi, 1); CHECK(is(s, a, {-20, -10, 0, 20, 10, 20}));
        const int b = ok(s, {{"cmd", "feature.add"}, {"type", "sphere"}, {"radius", "10"}, {"op", "new"}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "scale"}, {"body", b}, {"y", "0.5"}, {"fixed", "origin"}}); NEAR(exactVolume(shape(s, b)), 2000 * pi / 3, 1);
    }
    {   // The material is a part of the look. The file keeps it, and its version does not change.
        Session s; const int a = box(s); s.wait(); ok(s, {{"cmd", "solid.set"}, {"body", a}, {"material", "PLA"}, {"density", 1.24}}); auto m = ok(s, {{"cmd", "measure"}, {"body", a}}); NEAR(m["volume"].get<double>(), 6000, 1e-6); NEAR(m["center"][0].get<double>(), 0, 1e-6); NEAR(m["center"][2].get<double>(), 5, 1e-6);
        ok(s, {{"cmd", "solid.set"}, {"body", a}, {"color", "#ff0000"}}); json look = s.state()["solids"][std::to_string(a)]; CHECK(look["material"] == "PLA" && look["density"] == 1.24 && look["color"] == "#ff0000"); json j; ok(s, {{"cmd", "save"}, {"path", "weight.vrcad"}}); std::ifstream("weight.vrcad") >> j; CHECK(j["version"] < 6);
        { Session q; ok(q, {{"cmd", "load"}, {"path", "weight.vrcad"}}); q.wait(); CHECK(q.state()["solids"][std::to_string(a)]["material"] == "PLA"); } refuse(s, {{"cmd", "solid.set"}, {"body", a}, {"density", -1}}, "density"); refuse(s, {{"cmd", "solid.set"}, {"body", a}, {"density", "7"}}, "density");
        ok(s, {{"cmd", "solid.set"}, {"body", a}, {"material", ""}, {"density", 0}}); look = s.state()["solids"][std::to_string(a)]; CHECK(!look.contains("material") && !look.contains("density")); ok(s, {{"cmd", "undo"}}); CHECK(s.state()["solids"][std::to_string(a)]["density"] == 1.24);
    }
}
static void examineFit() {   // Overlaps and small gaps (#236)
    auto add = [](Session& s, json c, std::array<double, 3> at) { c["cmd"] = "feature.add"; c["op"] = "new"; const int b = ok(s, c)["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", b}, {"dx", std::to_string(at[0])}, {"dy", std::to_string(at[1])}, {"dz", std::to_string(at[2])}}); return b; };
    auto box = [&](Session& s, const char* x, const char* y, const char* z, std::array<double, 3> at) { return add(s, {{"type", "box"}, {"x", x}, {"y", y}, {"z", z}}, at); };
    auto fit = [](Session& s, json c) { CHECK(s.wait()->errors.empty()); c["cmd"] = "fit.start"; ok(s, c); json r; for (int i = 0; i < 6000; ++i) { r = ok(s, {{"cmd", "fit.state"}}); if (!r["running"].get<bool>()) break; std::this_thread::sleep_for(std::chrono::milliseconds(5)); } CHECK(r["running"] == false && r["done"] == r["total"]); return r["pairs"]; };
    auto refuse = [](Session& s, const json& c, const char* text) { auto r = s.exec(c); CHECK(r["ok"] == false && r["error"].get<std::string>().find(text) != std::string::npos); };
    const double pi = std::acos(-1.0);
    {   // An overlap, a touch, a small gap and a large gap. The box is 20 x 20 x 10 on z = 0.
        Session s; const int a = box(s, "20", "20", "10", {0, 0, 0}), b = box(s, "20", "20", "10", {18, 0, 0}), t = box(s, "20", "20", "10", {0, 0, 10}), g = box(s, "20", "20", "10", {0, 20.15, 0}), h = box(s, "5", "5", "5", {100, 0, 0}); (void)h;
        json p = fit(s, json::object()); CHECK(p.size() == 1); CHECK(p[0]["a"] == a && p[0]["b"] == b && p[0]["kind"] == "overlap"); NEAR(p[0]["volume"].get<double>(), 400, 1e-6); NEAR(p[0]["at"][0].get<double>(), 9, 1e-6);
        auto v = s.fitTriangles(0); CHECK(v.size() >= 9 * 12); for (size_t i = 0; i < v.size(); i += 3) CHECK(v[i] > 7.99 && v[i] < 10.01);
        p = fit(s, {{"bodies", {a, t}}}); CHECK(p.empty());   // Solids that only touch are not an overlap.
        p = fit(s, {{"bodies", {a, g}}, {"gap", "0.2"}}); CHECK(p.size() == 1 && p[0]["kind"] == "gap"); NEAR(p[0]["gap"].get<double>(), 0.15, 1e-6); v = s.fitTriangles(0); double area = 0; for (size_t i = 0; i + 8 < v.size(); i += 9) { gp_Vec q(v[i + 3] - v[i], v[i + 4] - v[i + 1], v[i + 5] - v[i + 2]), w(v[i + 6] - v[i], v[i + 7] - v[i + 1], v[i + 8] - v[i + 2]); area += q.Crossed(w).Magnitude() / 2; } NEAR(area, 400, 12);
        CHECK(fit(s, {{"bodies", {a, g}}, {"gap", 0.1}}).empty()); p = fit(s, {{"bodies", {a, t}}, {"gap", 0.2}}); CHECK(p.size() == 1 && p[0]["kind"] == "gap" && p[0]["gap"] == 0);
        ok(s, {{"cmd", "solid.set"}, {"body", b}, {"hidden", true}}); CHECK(fit(s, json::object()).empty()); const json was = s.state(); fit(s, json::object()); CHECK(s.state() == was);   // It does not change the part.
        refuse(s, {{"cmd", "fit.start"}, {"bodies", {a}}}, "two solids"); refuse(s, {{"cmd", "fit.start"}, {"bodies", {a, 999}}}, "does not exist"); refuse(s, {{"cmd", "fit.start"}, {"gap", "-1"}}, "0 to 100"); refuse(s, {{"cmd", "fit.start"}, {"gap", "no_name"}}, "");
    }
    {   // A pin in a hole. The same radius is a touch, a larger pin is an overlap, and a smaller pin has a gap. Then a solid that is fully in a different solid.
        Session s; const int a = box(s, "20", "20", "10", {0, 0, 0}); const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}, {5, 0}}}}); ok(s, {{"cmd", "sketch.close"}});
        ok(s, {{"cmd", "feature.add"}, {"type", "pocket"}, {"sketch", k}, {"through", true}, {"reversed", true}, {"body", a}}); { auto r = s.wait(); if (std::fabs(volume(r->bodies.at(a).shape) - (4000 - 250 * pi)) > 0.01) std::printf("  volume %g\n", volume(r->bodies.at(a).shape)); }
        const int c = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "5"}, {"height", "10"}, {"op", "new"}})["feature"]; CHECK(fit(s, json::object()).empty());
        ok(s, {{"cmd", "feature.edit"}, {"feature", c}, {"radius", "5.05"}}); json p = fit(s, json::object()); CHECK(p.size() == 1); if (p.size() == 1) NEAR(p[0]["volume"].get<double>(), pi * 10 * (5.05 * 5.05 - 25), 1e-3);
        ok(s, {{"cmd", "feature.edit"}, {"feature", c}, {"radius", "4.9"}}); CHECK(fit(s, {{"gap", 0.09}}).empty()); p = fit(s, {{"gap", 0.12}}); CHECK(p.size() == 1); if (p.size() == 1) { NEAR(p[0]["gap"].get<double>(), 0.1, 1e-4); double low = 1e9, high = -1e9; auto v = s.fitTriangles(0); for (size_t i = 2; i < v.size(); i += 3) { low = std::min<double>(low, v[i]); high = std::max<double>(high, v[i]); } CHECK(low < 0.5 && high > 9.5); }
        const int in = add(s, {{"type", "sphere"}, {"radius", "1"}}, {0, 0, 5}); p = fit(s, {{"bodies", {c, in}}}); CHECK(p.size() == 1); if (p.size() == 1) NEAR(p[0]["volume"].get<double>(), 4 * pi / 3, 1e-4);
        ok(s, {{"cmd", "fit.start"}, {"gap", 1}}); ok(s, {{"cmd", "fit.stop"}}); ok(s, {{"cmd", "fit.start"}}); ok(s, {{"cmd", "fit.stop"}, {"clear", true}}); CHECK(ok(s, {{"cmd", "fit.state"}})["pairs"].empty()); ok(s, {{"cmd", "fit.start"}});   // The session can end while the thread operates.
    }
}
static void thinWalls() {   // Walls that are too thin for a 3D printer (#299)
    auto add = [](Session& s, json c) { c["cmd"] = "feature.add"; if (!c.contains("op")) c["op"] = "new"; return ok(s, c)["feature"].get<int>(); };
    auto box = [&](Session& s, const char* x, const char* y, const char* z) { return add(s, {{"type", "box"}, {"x", x}, {"y", y}, {"z", z}}); };
    auto find = [](Session& s, json c) { CHECK(s.wait()->errors.empty()); c["cmd"] = "thin.start"; if (!c.contains("limit")) c["limit"] = "0.8"; ok(s, c); json r; for (int i = 0; i < 12000; ++i) { r = ok(s, {{"cmd", "thin.state"}}); if (!r["running"].get<bool>()) break; std::this_thread::sleep_for(std::chrono::milliseconds(5)); } CHECK(r["running"] == false && r["progress"] == 1 && r["objects"].size() == r["total"]); return r["objects"]; };
    auto area = [](const std::vector<float>& v) { double a = 0; for (size_t i = 0; i + 8 < v.size(); i += 9) { gp_Vec q(v[i + 3] - v[i], v[i + 4] - v[i + 1], v[i + 5] - v[i + 2]), w(v[i + 6] - v[i], v[i + 7] - v[i + 1], v[i + 8] - v[i + 2]); a += q.Crossed(w).Magnitude() / 2; } return a; };
    auto refuse = [](Session& s, const json& c, const char* text) { auto r = s.exec(c); CHECK(r["ok"] == false && r["error"].get<std::string>().find(text) != std::string::npos); };
    const double pi = std::acos(-1.0);
    {   // A plate of 0.5 mm is red on its two large faces. Plates of 0.8 mm and 1 mm are not.
        Session s; refuse(s, {{"cmd", "thin.start"}, {"limit", 0.8}}, "no visible solid");
        const int a = box(s, "40", "30", "0.5"), b = box(s, "40", "30", "1"), c = box(s, "40", "30", "0.8"); json o = find(s, json::object()); CHECK(o.size() == 3);
        CHECK(o[0]["id"] == a && o[0]["kind"] == "thin" && o[0]["solid"] == true); NEAR(o[0]["wall"].get<double>(), 0.5, 1e-5); NEAR(o[0]["area"].get<double>(), 2400, 1e-2); NEAR(area(s.thinTriangles(0)), 2400, 1e-2); CHECK(s.thinTriangles(0).size() <= 9 * 8); NEAR(std::fabs(o[0]["n"][2].get<double>()), 1, 1e-9);
        CHECK(o[1]["id"] == b && o[1]["kind"] == "good" && s.thinTriangles(1).empty()); NEAR(o[1]["wall"].get<double>(), 1, 1e-5); CHECK(o[2]["id"] == c && o[2]["kind"] == "good"); CHECK(s.thinTriangles(9).empty());
        CHECK(find(s, {{"bodies", {b}}}).size() == 1); CHECK(find(s, {{"limit", "1.2"}})[1]["kind"] == "thin"); const json was = s.state(); find(s, json::object()); CHECK(s.state() == was);   // It does not change the part.
        ok(s, {{"cmd", "solid.set"}, {"body", a}, {"hidden", true}}); CHECK(find(s, json::object()).size() == 2);
        refuse(s, {{"cmd", "thin.start"}, {"limit", 0}}, "from 0.01"); refuse(s, {{"cmd", "thin.start"}, {"limit", 1}, {"bodies", {999}}}, "does not exist"); refuse(s, {{"cmd", "thin.start"}, {"limit", 1}, {"bodies", json::array()}}, "no visible solid");
        CHECK(find(s, {{"bodies", json::array()}, {"files", {{{"id", 7}, {"path", "no_such_file.ply"}}}}})[0]["kind"] == "unknown");
        ok(s, {{"cmd", "thin.start"}, {"limit", 1}}); ok(s, {{"cmd", "thin.stop"}}); ok(s, {{"cmd", "thin.start"}, {"limit", 1}}); ok(s, {{"cmd", "thin.stop"}, {"clear", true}}); CHECK(ok(s, {{"cmd", "thin.state"}})["objects"].empty()); ok(s, {{"cmd", "thin.start"}, {"limit", 1}});   // The session can end while the thread operates.
    }
    {   // A solid cone: the sides meet at 90 degrees, and that is a sharp edge. With 15 degrees, the point is too thin to print.
        Session s; add(s, {{"type", "cone"}, {"radius", "10"}, {"radius2", "0"}, {"height", "10"}}); json o = find(s, json::object()); CHECK(o[0]["kind"] != "thin");
        Session q; add(q, {{"type", "cone"}, {"radius", "2"}, {"radius2", "0"}, {"height", "15"}}); o = find(q, json::object()); CHECK(o[0]["kind"] == "thin" && o[0]["at"][2].get<double>() > 13);
    }
    {   // A tube with a wall of 0.8 mm is good, and with 0.7 mm it is thin. A thin floor is thin only below the pocket.
        Session s; const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}, {10, 0}}}}); const json in = ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}, {9.2, 0}}}}); (void)in; ok(s, {{"cmd", "sketch.close"}});
        add(s, {{"type", "pad"}, {"sketch", k}, {"length", "20"}}); json o = find(s, json::object()); CHECK(o[0]["kind"] == "good"); NEAR(o[0]["wall"].get<double>(), 0.8, 0.011); o = find(s, {{"limit", 0.9}}); CHECK(o[0]["kind"] == "thin"); NEAR(o[0]["area"].get<double>(), 2 * pi * 19.2 * 20, 30);
        Session v; const int out = add(v, {{"type", "sphere"}, {"radius", "10"}}); add(v, {{"type", "sphere"}, {"radius", "9.2"}, {"op", "cut"}, {"body", out}}); CHECK(find(v, json::object())[0]["kind"] == "good"); CHECK(find(v, {{"limit", 0.85}})[0]["kind"] == "thin");
        Session q; const int b = box(q, "20", "20", "10"), c = ok(q, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; ok(q, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}, {5, 0}}}}); ok(q, {{"cmd", "sketch.close"}}); ok(q, {{"cmd", "feature.add"}, {"type", "pocket"}, {"sketch", c}, {"length", "9.4"}, {"reversed", true}, {"body", b}});
        o = find(q, json::object()); CHECK(o[0]["kind"] == "thin"); NEAR(o[0]["wall"].get<double>(), 0.6, 1e-5); NEAR(o[0]["area"].get<double>(), 2 * 25 * pi, 8);
    }
    {   // A sculpture with very many triangles: a hollow ball with a wall of 0.5 mm. The colors have fewer triangles, but they are on the full surface.
        const int n = 250; std::vector<float> v; std::vector<int> t; for (int k = 0; k < 2; ++k) { const int o = (int)v.size() / 3; const double r = k ? 29.5 : 30;
            for (int i = 0; i <= n; ++i) for (int j = 0; j < 2 * n; ++j) { const double a = pi * i / n, b = pi * j / n; for (double x : {r * std::sin(a) * std::cos(b), r * std::sin(a) * std::sin(b), r * std::cos(a)}) v.push_back((float)x); }
            for (int i = 0; i < n; ++i) for (int j = 0; j < 2 * n; ++j) { const int p = o + i * 2 * n + j, q = o + i * 2 * n + (j + 1) % (2 * n); int x[6] = {p, p + 2 * n, q + 2 * n, p, q + 2 * n, q}; if (k) { std::swap(x[1], x[2]); std::swap(x[4], x[5]); } t.insert(t.end(), x, x + 6); } }
        { std::ofstream f("ball.ply", std::ios::binary); f << "ply\nformat binary_little_endian 1.0\nelement vertex " << v.size() / 3 << "\nproperty float x\nproperty float y\nproperty float z\nelement face " << t.size() / 3 << "\nproperty list uchar int vertex_indices\nend_header\n"; f.write((const char*)v.data(), (std::streamsize)v.size() * 4); for (size_t i = 0; i < t.size(); i += 3) { f.put(3); f.write((const char*)&t[i], 12); } }
        Session s; json o = find(s, {{"bodies", json::array()}, {"files", {{{"id", 3}, {"path", "ball.ply"}}}}}); const double all = 4 * pi * (900 + 29.5 * 29.5); CHECK(o[0]["kind"] == "thin"); NEAR(o[0]["wall"].get<double>(), 0.5, 1e-3); NEAR(o[0]["area"].get<double>(), all, all * 0.01);
        const auto c = s.thinTriangles(0); CHECK(c.size() / 9 <= 100000 && c.size() / 9 > 20000); NEAR(area(c), all, all * 0.06); std::remove("ball.ply");
    }
    {   // A hole near a side: the wall is thin only on a narrow line. Then the same solid as a file with triangles, also with all triangles in the opposite direction.
        Session s; const int b = box(s, "60", "60", "10"), c = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{26.25, 0}, {29.25, 0}}}}); ok(s, {{"cmd", "sketch.close"}}); ok(s, {{"cmd", "feature.add"}, {"type", "pocket"}, {"sketch", c}, {"through", true}, {"reversed", true}, {"body", b}});
        json o = find(s, json::object()); CHECK(o[0]["kind"] == "thin"); NEAR(o[0]["wall"].get<double>(), 0.75, 0.011); NEAR(o[0]["at"][0].get<double>(), 29.6, 0.45); const double real = o[0]["area"]; CHECK(real > 5 && real < 40);
        ok(s, {{"cmd", "export"}, {"path", "thin.ply"}}); std::ifstream f("thin.ply", std::ios::binary); std::string d((std::istreambuf_iterator<char>(f)), {}); const size_t h = d.find("end_header\n") + 11, faces = std::stoul(d.substr(d.find("element face") + 13)), at = d.size() - 13 * faces; CHECK(at > h); for (size_t i = 0; i < faces; ++i) for (int q = 0; q < 4; ++q) std::swap(d[at + 13 * i + 5 + q], d[at + 13 * i + 9 + q]); std::ofstream("turned.ply", std::ios::binary) << d;
        o = find(s, {{"bodies", json::array()}, {"files", {{{"id", 7}, {"path", "thin.ply"}}, {{"id", 8}, {"path", "turned.ply"}}}}}); CHECK(o.size() == 2); for (auto& q : o) { CHECK(q["kind"] == "thin" && q["solid"] == false); NEAR(q["wall"].get<double>(), 0.75, 0.05); NEAR(q["area"].get<double>(), real, 10); }
    }
}
static void thinShell() {   // The quick volume of this shell is 9% too small. "Measure" must give the correct one.
    Session s; const int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "ellipse"}, {"points", {{0, 0}, {78.1, 0}, {0, 8.9626}}}}); ok(s, {{"cmd", "sketch.close"}});
    const int f = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "5"}})["feature"]; const double full = M_PI * 78.1 * 8.9626 * 5; noErrors(s); CHECK(std::fabs(ok(s, {{"cmd", "measure"}, {"body", f}})["volume"].get<double>() - full) < 1);
    int top = 0; auto r = s.wait(); TopTools_IndexedMapOfShape m; TopExp::MapShapes(r->bodies.at(f).shape, TopAbs_FACE, m); for (int i = 1; i <= m.Extent(); ++i) if (auto q = faceInfo(r->bodies.at(f).shape, i); q.planar && q.normal.z > 0.9) top = i;
    ok(s, {{"cmd", "feature.add"}, {"type", "shell"}, {"body", f}, {"faces", {top}}, {"thickness", "1"}}); noErrors(s);
    double length = 0; const int n = 20000; for (int i = 0; i < n; ++i) { const double a = 2 * M_PI * i / n; length += std::hypot(78.1 * std::sin(a), 8.9626 * std::cos(a)) * 2 * M_PI / n; }
    const double want = full - 4 * (full / 5 - length + M_PI);   // The area inside a wall of 1 mm is A - L + pi.
    CHECK(std::fabs(ok(s, {{"cmd", "measure"}, {"body", f}})["volume"].get<double>() - want) < 0.005 * want);
}
static void curvedShells() {   // Solids with one random curved wall, and some with a hole. Before, many of them gave an error or an incorrect solid, and some stopped the app.
    for (unsigned seed = 1; seed <= 16; ++seed) {
        std::mt19937 r(seed); auto at = [&](double a, double b) { return a + (b - a) * (r() % 10000) / 9999.; };
        const int k = 8 + (int)(r() % 8), lobes = 2 + (int)(r() % 3); const double deep = at(0, 0.75), h = at(8, 20), wall = at(0.5, 3.5), turn = at(0, 6); Handle(TColgp_HArray1OfPnt) p = new TColgp_HArray1OfPnt(1, 2 * k);
        for (int i = 0; i < 2 * k; ++i) { const double a = M_PI * i / k, l = 15 * (1 - deep * (0.5 + 0.5 * std::cos(lobes * a + turn))) * at(0.95, 1.05); p->SetValue(i + 1, gp_Pnt(l * std::cos(a), l * std::sin(a), 0)); }
        GeomAPI_Interpolate g(p, true, 1e-6); g.Perform(); BRepBuilderAPI_MakeFace f(gp_Pln(), BRepBuilderAPI_MakeWire(BRepBuilderAPI_MakeEdge(g.Curve())), true);
        if (r() % 2) f.Add(TopoDS::Wire(BRepBuilderAPI_MakeWire(BRepBuilderAPI_MakeEdge(gp_Circ(gp_Ax2(gp_Pnt(1.5, 0, 0), gp_Dir(0, 0, 1)), at(0.5, 2)))).Wire().Reversed()));
        const TopoDS_Shape solid = extrude(f.Face(), gp_Dir(0, 0, 1), 0, h); std::vector<int> open; TopTools_IndexedMapOfShape m; TopExp::MapShapes(solid, TopAbs_FACE, m); const bool both = r() % 3 == 0;
        for (int i = 1; i <= m.Extent(); ++i) if (const FaceInfo q = faceInfo(solid, i); q.planar && (q.normal.z > 0 || both)) open.push_back(i);
        // The area of all points that have a distance of more than "wall" from the outline, on a grid of 0.35 mm
        const Mesh o = tessellate(f.Face(), 0.002); struct Line { double x, y, u, v; }; std::vector<Line> l; for (auto& e : o.edges) for (size_t i = 0; i + 5 < e.size(); i += 3) l.push_back({e[i], e[i + 1], e[i + 3], e[i + 4]});
        double area = 0; const double d = 0.35;
        for (double x = -18.03; x < 18; x += d) for (double y = -18.03; y < 18; y += d) {
            bool in = false; double best = 1e9;
            for (auto& e : l) { if ((e.y > y) != (e.v > y) && x < e.x + (y - e.y) / (e.v - e.y) * (e.u - e.x)) in = !in; const double a = e.u - e.x, b = e.v - e.y, t = std::clamp(((x - e.x) * a + (y - e.y) * b) / std::max(1e-12, a * a + b * b), 0., 1.); best = std::min(best, std::hypot(x - e.x - a * t, y - e.y - b * t)); }
            if (in && best > wall) area += d * d;
        }
        const double all = exactVolume(solid); const TopoDS_Shape s = prismShell(solid, open, wall); CHECK(!s.IsNull());
        if (!s.IsNull()) { CHECK(BRepCheck_Analyzer(s).IsValid()); CHECK(std::fabs(exactVolume(s) - (all - area * (both ? h : h - wall))) < 0.006 * all + 0.5); }
    }
}
static void longEdge() {   // OpenCASCADE examined a very long edge in steps of 0.0001 mm and did not stop (#365).
    Session s; const int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "slot"}, {"points", {{-20, -40}, {10, 35}}}, {"radius", "10"}}); ok(s, {{"cmd", "sketch.close"}});
    const int b = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "2"}, {"length2", "5"}, {"reversed", true}, {"taper", "-4"}, {"thin", "3.5"}, {"thin_side", "one"}})["feature"]; const double full = vol(s, b);
    const auto start = std::chrono::steady_clock::now(); const int f = ok(s, {{"cmd", "feature.add"}, {"type", "shell"}, {"body", b}, {"faces", {10, 3}}, {"thickness", "1"}})["feature"];
    const auto r = s.wait(); CHECK(std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() < 20); CHECK(r->errors.count(f) || vol(s, b) < full);
}
static void threadedShell() {   // "Shell" on a solid with a thread (#353). Before, each of these gave an error, some after 30 s.
    auto ends = [](const TopoDS_Shape& s, int sign) { TopTools_IndexedMapOfShape m; TopExp::MapShapes(s, TopAbs_FACE, m); int best = 0; double most = -1e9; for (int i = 1; i <= m.Extent(); ++i) if (const FaceInfo q = faceInfo(s, i); q.planar && q.normal.z * sign > 0.9 && q.origin.z * sign > most) { most = q.origin.z * sign; best = i; } return best; };
    for (auto [r, h, pitch, wall, length] : {std::tuple{15., 20., "3", 4., ""}, {15., 20., "3", 1., ""}, {30., 30., "4", 5., ""}, {15., 40., "3", 2., "12"}, {5., 20., "2", 1., ""}}) {
        Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"op", "new"}, {"radius", std::to_string(r)}, {"height", std::to_string(h)}})["feature"]; TopTools_IndexedMapOfShape m; TopExp::MapShapes(s.wait()->bodies.at(b).shape, TopAbs_FACE, m); int side = 0;
        for (int i = 1; i <= m.Extent(); ++i) if (BRepAdaptor_Surface(TopoDS::Face(m(i))).GetType() == GeomAbs_Cylinder) side = i;
        ok(s, {{"cmd", "feature.add"}, {"type", "thread"}, {"body", b}, {"faces", {side}}, {"pitch", pitch}, {"length", length}}); noErrors(s); const TopoDS_Shape full = s.wait()->bodies.at(b).shape; const auto q = threadsOf(full); CHECK(q.size() == 1); if (q.size() != 1) continue;
        const int f = ok(s, {{"cmd", "feature.add"}, {"type", "shell"}, {"body", b}, {"faces", {ends(full, 1)}}, {"thickness", std::to_string(wall)}})["feature"]; noErrors(s); const double in = q[0].groove.root - 0.002 - wall, space = PI * in * in * (h - wall), is = exactVolume(full) - exactVolume(s.wait()->bodies.at(b).shape);
        NEAR(is, space, 0.001 * space); CHECK(BRepCheck_Analyzer(s.wait()->bodies.at(b).shape).IsValid());
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"faces", {ends(full, 1), ends(full, -1)}}}); noErrors(s); NEAR(exactVolume(full) - exactVolume(s.wait()->bodies.at(b).shape), PI * in * in * h, 0.001 * space);   // A tube
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"thickness", std::to_string(r)}}); CHECK(s.wait()->errors.count(f));
    }
    for (const char* type : {"bolt", "nut"}) {
        Session s; json j = {{"cmd", "feature.add"}, {"type", type}, {"op", "new"}, {"diameter", "20"}, {"length", type[0] == 'b' ? "40" : "16"}, {"clearance", "0.2"}}; const int b = ok(s, j)["feature"]; const TopoDS_Shape full = s.wait()->bodies.at(b).shape;
        ok(s, {{"cmd", "feature.add"}, {"type", "shell"}, {"body", b}, {"faces", {ends(full, 1)}}, {"thickness", "1"}}); noErrors(s); const TopoDS_Shape is = s.wait()->bodies.at(b).shape; CHECK(BRepCheck_Analyzer(is).IsValid() && exactVolume(is) < 0.7 * exactVolume(full));
    }
}
static void patternedShell() {   // "Shell" after a pattern or a wrapped shape on a round face (#408). Before, each of these gave an error.
    auto add = [](Session& s, json p) { p["cmd"] = "feature.add"; const int id = ok(s, p)["feature"]; noErrors(s); return id; };
    for (const char* kind : {"grip", "raised", "openings", "wrap"}) {
        Session s; const std::string k = kind; const int b = add(s, {{"type", "cylinder"}, {"op", "new"}, {"radius", "20"}, {"height", "40"}}); const int side = 1;
        if (k == "wrap") { const int n = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", side}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "polygon"}, {"points", {{0, 0}, {6, 1}}}, {"sides", 5}}); ok(s, {{"cmd", "sketch.close"}}); add(s, {{"type", "wrap"}, {"body", b}, {"faces", {side}}, {"sketch", n}, {"height", "1"}, {"op", "cut"}}); }
        else { json p{{"type", "fill"}, {"body", b}, {"faces", {side}}, {"shape", k == "grip" ? "grip" : "honeycomb"}, {"size", "8"}, {"wall", "3"}, {"border", "3"}}; if (k == "openings") p["through"] = true; else p["depth"] = k == "raised" ? "-1" : "1"; add(s, p); }
        const double full = vol(s); const int top = faceAt(s, b, {0, 0, 1}, 40); add(s, {{"type", "shell"}, {"body", b}, {"faces", {top}}, {"thickness", "2"}});
        CHECK(BRepCheck_Analyzer(s.wait()->bodies.at(b).shape).IsValid());
        if (k == "openings") { CHECK(vol(s) < full - 10000); CHECK(vol(s) > 2000); continue; }
        const double r = k == "raised" ? 18 : 17; NEAR(vol(s), full - PI * r * r * (r + 20), full * 1e-3);   // The wall is thicker by the depth of a cut.
    }
}
static void tubeOpenings() {   // Openings in a tube, from the outside and from the inside (#419). From the outside, the openings become narrower.
    for (int inside : {0, 1}) {
        Session s; auto add = [&](json p) { p["cmd"] = "feature.add"; const int id = ok(s, p)["feature"]; noErrors(s); return id; };
        const int b = add({{"type", "cylinder"}, {"op", "new"}, {"radius", "20"}, {"height", "40"}}); add({{"type", "cylinder"}, {"op", "cut"}, {"body", b}, {"radius", "18"}, {"height", "40"}});
        const TopoDS_Shape q = s.wait()->bodies.at(b).shape; int face = 0; for (int i = 1; i <= 4; ++i) if (auto f = faceInfo(q, i); f.kind == "cylinder" && std::fabs(f.area - 2 * PI * (inside ? 18 : 20) * 40) < 1) face = i;
        CHECK(face > 0); const double full = vol(s); add({{"type", "fill"}, {"body", b}, {"faces", {face}}, {"shape", "honeycomb"}, {"size", "7"}, {"wall", "2"}, {"border", "3"}, {"through", true}});
        auto r = s.wait(); const int n = r->now.begin()->second.is_null() ? 0 : [&] { int k = 0; for (auto& [i, x] : r->now) if (x.contains("shapes")) k = x["shapes"]; return k; }();
        const double one = std::sqrt(3.0) / 2 * 49 * 2; CHECK(n > 20); CHECK(BRepCheck_Analyzer(r->bodies.at(b).shape).IsValid()); NEAR(full - vol(s), n * one, 0.2 * n * one);
    }
}
static void removeShape() {   // "Remove faces" on one face removes the full shape, if the solid stays open without this face (#405).
    Session s; auto add = [&](json p) { p["cmd"] = "feature.add"; const int id = ok(s, p)["feature"]; noErrors(s); return id; };
    const int b = add({{"type", "cylinder"}, {"op", "new"}, {"radius", "20"}, {"height", "40"}}); const double plain = vol(s);
    const int f = add({{"type", "fill"}, {"body", b}, {"faces", {1}}, {"shape", "honeycomb"}, {"size", "8"}, {"wall", "3"}, {"border", "3"}, {"depth", "1"}}); int n = 0; const json st = s.state(); for (auto& x : st["features"]) if (x["id"] == f) n = x["shapes"];
    CHECK(n > 20);
    const double one = (plain - vol(s)) / n; const TopoDS_Shape q = s.wait()->bodies.at(b).shape; TopTools_IndexedMapOfShape F; TopExp::MapShapes(q, TopAbs_FACE, F); const int faces = F.Extent();
    bool all = false; int in = 0, can = 0, bottoms = 0; for (int i = 1; i <= faces; ++i) if (auto x = faceInfo(q, i); x.kind == "cylinder" && x.area < 70) { ++bottoms; if (!withoutShapes(q, {i}, &all).IsNull()) { ++can; in = i; CHECK(!all); } }
    std::printf("  %d shapes, %d parts of a bottom, %d of them can go\n", n, bottoms, can); CHECK(can > 0.8 * n); CHECK(withoutShapes(q, {1}, &all).IsNull());
    add({{"type", "remove_faces"}, {"body", b}, {"faces", {in}}}); NEAR(vol(s), plain - (n - 1) * one, 1e-2 * one); CHECK(BRepCheck_Analyzer(s.wait()->bodies.at(b).shape).IsValid()); TopTools_IndexedMapOfShape G; TopExp::MapShapes(s.wait()->bodies.at(b).shape, TopAbs_FACE, G); CHECK(G.Extent() == faces - 7);
    ok(s, {{"cmd", "save"}, {"path", "shape.vrcad"}}); Session t; ok(t, {{"cmd", "load"}, {"path", "shape.vrcad"}}); noErrors(t); NEAR(vol(t, b), vol(s, b), 1e-6); std::remove("shape.vrcad");
    // A hole through a plate
    Session h; const int p = ok(h, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "40"}, {"y", "40"}, {"z", "10"}})["feature"]; ok(h, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "5"}, {"height", "10"}, {"op", "cut"}, {"body", p}}); noErrors(h);
    const TopoDS_Shape plate = h.wait()->bodies.at(p).shape; for (int i = 1; i <= 7; ++i) if (faceInfo(plate, i).kind == "cylinder") { const TopoDS_Shape w = withoutShapes(plate, {i}, &all); CHECK(all); CHECK(!w.IsNull()); if (!w.IsNull()) NEAR(volume(w), 16000, 1e-6); }
}
static void gearShell() {   // A solid with many curved walls that has the same outline at each height (#337). The old method needed 7 s and gave an error.
    for (auto [teeth, bore, wall] : {std::tuple{"12", "0", 1.5}, std::tuple{"8", "0", 1.0}, std::tuple{"16", "8", 2.0}}) {
        Session s; const int g = ok(s, {{"cmd", "feature.add"}, {"type", "gear"}, {"module", "2"}, {"teeth", teeth}, {"height", "10"}, {"bore", bore}, {"op", "new"}})["feature"]; const TopoDS_Shape before = s.wait()->bodies.at(g).shape; const double full = volume(before);
        int top = 0, down = 0; TopTools_IndexedMapOfShape m; TopExp::MapShapes(before, TopAbs_FACE, m); for (int i = 1; i <= m.Extent(); ++i) if (auto q = faceInfo(before, i); q.planar) { if (q.normal.z > 0.9) top = i; if (q.normal.z < -0.9) down = i; }
        // The area of all points that have a distance of more than "wall" from the outline, on a grid of 0.2 mm
        const Mesh o = tessellate(subFace(before, top), 0.002); struct Line { double x, y, u, v; }; std::vector<Line> l; for (auto& e : o.edges) for (size_t i = 0; i + 5 < e.size(); i += 3) l.push_back({e[i], e[i + 1], e[i + 3], e[i + 4]});
        double area = 0; const double d = 0.2; for (double x = -20.03; x < 20; x += d) for (double y = -20.03; y < 20; y += d) { bool in = false; double best = 1e9; for (auto& q : l) { if ((q.y > y) != (q.v > y) && x < q.x + (y - q.y) / (q.v - q.y) * (q.u - q.x)) in = !in; const double a = q.u - q.x, b = q.v - q.y, t = std::clamp(((x - q.x) * a + (y - q.y) * b) / std::max(1e-12, a * a + b * b), 0.0, 1.0); best = std::min(best, std::hypot(x - q.x - a * t, y - q.y - b * t)); } if (in && best > wall) area += d * d; }
        const auto t0 = std::chrono::steady_clock::now(); const int f = ok(s, {{"cmd", "feature.add"}, {"type", "shell"}, {"body", g}, {"faces", {top}}, {"thickness", std::to_string(wall)}})["feature"]; noErrors(s); CHECK(std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() < 20);
        CHECK(std::fabs(vol(s, g) - (full - area * (10 - wall))) < 0.01 * full); CHECK(BRepCheck_Analyzer(s.wait()->bodies.at(g).shape).IsValid());
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"faces", {top, down}}}); noErrors(s); CHECK(std::fabs(vol(s, g) - (full - area * 10)) < 0.01 * full);   // Open at the two ends
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"faces", {top}}, {"thickness", "10"}}); CHECK(s.wait()->errors.count(f));   // Too thick
    }
}
static void openPocket() {   // The open face of a shell is the bottom of a pocket. The hollow space must open there, with the same result each time.
    for (int i = 0; i < 8; ++i) {
        Session s; int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{0, 0}, {26, 36}}}}); int b = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "19.5"}})["feature"];
        int q = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", faceAt(s, b, {0, 0, 1}, 19.5)}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}}}, {"radius", "4.5"}}); ok(s, {{"cmd", "feature.add"}, {"type", "pocket"}, {"sketch", q}, {"length", "6.5"}});
        const double before = vol(s); NEAR(before, 26 * 36 * 19.5 - PI * 20.25 * 6.5, 1e-3); ok(s, {{"cmd", "feature.add"}, {"type", "shell"}, {"body", b}, {"faces", {faceAt(s, b, {0, 0, 1}, 13)}}, {"thickness", "2.6"}});
        noErrors(s); NEAR(vol(s), before - (20.8 * 30.8 * 14.3 - PI * 7.1 * 7.1 * 3.9), 1e-3); int shells = 0; for (TopExp_Explorer e(s.wait()->bodies.at(b).shape, TopAbs_SHELL); e.More(); e.Next()) ++shells; CHECK(shells == 1);
    }
}
static void twoSizeChamfer() {   // A chamfer with two sizes, or with a size and an angle (#242)
    auto box = [](Session& s, const char* z = "10") { return ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", z}, {"op", "new"}})["feature"].get<int>(); };   // -10..10, -10..10, 0..z
    auto cut = [](Session& s, int b, const json& e, json c) { c["cmd"] = "feature.add"; c["type"] = "chamfer"; c["body"] = b; c["edges"] = e; return ok(s, c)["feature"].get<int>(); };
    auto area = [](Session& s, int b, Vec3 n, double h) { noErrors(s); const int f = faceAt(s, b, n, h); CHECK(f); return f ? faceInfo(s.wait()->bodies.at(b).shape, f).area : 0; };
    auto edit = [](Session& s, int f, json c) { c["cmd"] = "feature.edit"; c["feature"] = f; ok(s, c); };
    auto fails = [](Session& s, int f, const char* text) { auto r = s.wait(); CHECK(r->errors.count(f) && r->errors.at(f).find(text) != std::string::npos); };
    const double deg = PI / 180;
    {   // One edge. The first size is on the top face.
        Session s; ok(s, {{"cmd", "var.set"}, {"name", "a"}, {"expr", "2"}}); const int b = box(s), e = edgeAt(s, b, {10, 0, 10}); CHECK(e); const int f = cut(s, b, {e}, {{"radius", "a"}, {"radius2", "3"}});
        NEAR(vol(s), 4000 - 60, 1e-6); NEAR(area(s, b, {0, 0, 1}, 10), 18 * 20, 1e-6); NEAR(area(s, b, {1, 0, 0}, 10), 7 * 20, 1e-6);
        json h = ok(s, {{"cmd", "feature.handle"}, {"feature", f}}), g = ok(s, {{"cmd", "feature.handle"}, {"feature", f}, {"side", 2}}); CHECK(h["field"] == "radius" && g["field"] == "radius2");
        NEAR(h["direction"][0].get<double>(), -1, 1e-9); NEAR(h["value"].get<double>(), 2, 1e-9); NEAR(g["direction"][2].get<double>(), -1, 1e-9); NEAR(g["value"].get<double>(), 3, 1e-9); NEAR(h["origin"][0].get<double>(), 10, 1e-9);
        edit(s, f, {{"flip", true}}); NEAR(area(s, b, {0, 0, 1}, 10), 17 * 20, 1e-6); NEAR(vol(s), 4000 - 60, 1e-6); h = ok(s, {{"cmd", "feature.handle"}, {"feature", f}}); NEAR(h["direction"][2].get<double>(), -1, 1e-9);
        ok(s, {{"cmd", "var.set"}, {"name", "a"}, {"expr", "4"}}); NEAR(area(s, b, {1, 0, 0}, 10), 6 * 20, 1e-6); edit(s, b, {{"z", "14"}}); NEAR(area(s, b, {1, 0, 0}, 10), 10 * 20, 1e-6); NEAR(area(s, b, {0, 0, 1}, 14), 17 * 20, 1e-6);
        ok(s, {{"cmd", "save"}, {"path", "chamfer.vrcad"}}); CHECK(json::parse(fileText("chamfer.vrcad"))["version"] == 7); { Session q; ok(q, {{"cmd", "load"}, {"path", "chamfer.vrcad"}}); NEAR(area(q, b, {0, 0, 1}, 14), 17 * 20, 1e-6); NEAR(vol(q), vol(s), 1e-6); }
        // An angle replaces the second size. An empty text gives one size again.
        edit(s, f, {{"flip", false}, {"angle", "30"}}); json k = s.state()["features"].back(); CHECK(!k.contains("radius2") && !k.contains("flip") && !k.contains("sides")); NEAR(area(s, b, {0, 0, 1}, 14), 16 * 20, 1e-6); NEAR(area(s, b, {1, 0, 0}, 10), (14 - 4 * std::tan(30 * deg)) * 20, 1e-6);
        CHECK(!err(s, {{"cmd", "feature.handle"}, {"feature", f}, {"side", 2}}).empty()); edit(s, f, {{"angle", "90"}}); fails(s, f, "The angle is too large"); edit(s, f, {{"angle", "0"}}); fails(s, f, "The angle must be");
        edit(s, f, {{"radius2", "1"}}); CHECK(!s.state()["features"].back().contains("angle")); NEAR(vol(s), 5600 - 40, 1e-6); edit(s, f, {{"radius2", "0"}}); fails(s, f, "The distance must be"); edit(s, f, {{"radius2", "15"}}); s.wait(); CHECK(s.wait()->errors.count(f));
        edit(s, f, {{"radius2", ""}}); NEAR(vol(s), 5600 - 160, 1e-6); ok(s, {{"cmd", "save"}, {"path", "chamfer.vrcad"}}); CHECK(json::parse(fileText("chamfer.vrcad"))["version"].get<int>() < 7); CHECK(!err(s, {{"cmd", "feature.edit"}, {"feature", f}, {"angle", "nothing + 1"}}).empty());
    }
    {   // The four edges around the top: the same size on the top, also when the user adds the edges in a different order.
        Session s; const int b = box(s); json e; for (Vec3 m : {Vec3{10, 0, 10}, {0, 10, 10}, {-10, 0, 10}, {0, -10, 10}}) e.push_back(edgeAt(s, b, m)); const int f = cut(s, b, e, {{"radius", "1"}, {"radius2", "3"}});
        NEAR(area(s, b, {0, 0, 1}, 10), 18 * 18, 1e-6); for (Vec3 n : {Vec3{1, 0, 0}, {0, 1, 0}, {-1, 0, 0}, {0, -1, 0}}) NEAR(area(s, b, n, 10), 7 * 20, 1e-6);
        ok(s, {{"cmd", "feature.show_before"}, {"feature", f}}); json l; for (Vec3 m : {Vec3{0, -10, 0}, {10, 0, 0}}) l.push_back(edgeAt(s, b, m)); ok(s, {{"cmd", "feature.show_before"}, {"feature", 0}});
        edit(s, f, {{"edges", l}}); NEAR(area(s, b, {0, 0, -1}, 0), 19 * 19, 1e-6); NEAR(area(s, b, {0, 0, 1}, 10), 400, 1e-6);
    }
    {   // The end of a pin: the first size is on the flat face. A turn of the solid does not change this.
        Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "8"}, {"height", "20"}})["feature"]; int e = 0; for (int i = 1; i <= 3; ++i) if (auto q = edgeSig(s.wait()->bodies.at(b).shape, i); q.length > 50 && std::fabs(q.mid.z - 20) < 1e-6) e = i;
        CHECK(e); const int f = cut(s, b, {e}, {{"radius", "1"}, {"angle", "60"}}); NEAR(area(s, b, {0, 0, 1}, 20), PI * 49, 1e-6); const double v = vol(s), h = std::tan(60 * deg); NEAR(v, PI * 64 * (20 - h) + PI * h / 3 * (64 + 56 + 49), 1e-4);
        ok(s, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", b}, {"rx", "180"}}); NEAR(vol(s), v, 1e-4); ok(s, {{"cmd", "feature.move"}, {"feature", f}, {"before", 0}}); NEAR(area(s, b, {0, 0, -1}, 0), PI * 49, 1e-6); NEAR(vol(s), v, 1e-4);
    }
    {   // An inner corner, where the chamfer adds material
        Session s; const int b = box(s); ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "10"}, {"y", "20"}, {"z", "10"}, {"at", {-5, 0, 10}}, {"op", "add"}}); const double v = vol(s); const int e = edgeAt(s, b, {0, 0, 10}); CHECK(e);
        const int f = cut(s, b, {e}, {{"radius", "2"}, {"radius2", "4"}}); NEAR(vol(s), v + 80, 1e-6); NEAR(area(s, b, {0, 0, 1}, 10), 8 * 20, 1e-6); json h = ok(s, {{"cmd", "feature.handle"}, {"feature", f}}); NEAR(h["direction"][0].get<double>(), 1, 1e-9);
        edit(s, f, {{"angle", "45"}}); NEAR(vol(s), v + 40, 1e-6);
    }
    {   // Edges that continue smoothly are one line. All of them get the same size on the top.
        Session s; const int b = box(s); json v; for (Vec3 m : {Vec3{10, 10, 5}, {-10, 10, 5}, {-10, -10, 5}, {10, -10, 5}}) v.push_back(edgeAt(s, b, m)); ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", b}, {"edges", v}, {"radius", "4"}}); noErrors(s);
        auto q = s.wait()->bodies.at(b).shape; json e; for (int i = 1; i <= 40; ++i) try { if (auto k = edgeSig(q, i); std::fabs(k.mid.z - 10) < 1e-6) e.push_back(i); } catch (KernelError&) { break; } CHECK(e.size() == 8);
        cut(s, b, e, {{"radius", "1"}, {"radius2", "2"}}); NEAR(area(s, b, {0, 0, 1}, 10), 18 * 18 - (4 - PI) * 9, 1e-6);
    }
}
static void largeRadius() {   // A fillet or a chamfer that is too large gives an error, not a solid that cuts itself.
    {   // Fillets on two parts of a solid. OpenCASCADE used the data of the incorrect one and stopped the program. See scripts/patches/occt-fillet-no-curve.patch.
        const TopoDS_Shape q = BRepAlgoAPI_Fuse(BRepPrimAPI_MakeBox(gp_Pnt(-20, -20, -10), 40, 40, 20).Shape(), BRepPrimAPI_MakeCone(gp_Ax2(gp_Pnt(0, 0, 0), gp_Dir(1, 0, 0.1)), 12, 5, 40).Shape()).Shape();
        for (auto [r, i, j] : {std::array{1.0, 1.0, 19.0}, std::array{5.0, 10.0, 19.0}}) { bool valid = true; try { valid = BRepCheck_Analyzer(fillet(q, {edgeSig(q, (int)i), edgeSig(q, (int)j)}, r)).IsValid(); } catch (const KernelError&) {} CHECK(valid); }
    }
    auto rims = [](Session& s, double r, double h, const char* type, const char* size) {
        int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", std::to_string(r)}, {"height", std::to_string(h)}})["feature"]; auto& x = s.wait()->bodies.at(b).shape; std::vector<int> e; for (int i = 1; i <= 3; ++i) if (edgeSig(x, i).length > 2 * PI * r - 1e-3) e.push_back(i);
        CHECK(e.size() == 2); ok(s, {{"cmd", "feature.add"}, {"type", type}, {"body", b}, {"edges", e}, {"radius", size}}); return s.wait()->errors.empty() ? vol(s) : -1.0;
    };
    { Session s; NEAR(rims(s, 7, 12.5, "chamfer", "2"), PI * 49 * 8.5 + 2 * PI * 2 / 3 * (49 + 35 + 25), 1e-3); }
    { Session s; NEAR(rims(s, 7, 12.5, "chamfer", "9"), -1, 0); }
    { Session s; NEAR(rims(s, 12, 11.5, "chamfer", "7"), -1, 0); }
    { Session s; NEAR(rims(s, 19.5, 13, "fillet", "10"), -1, 0); }
    // This fillet stopped the program. "scripts/patches/occt-empty-curve.patch" corrects OpenCASCADE.
    Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "40"}, {"y", "40"}, {"z", "13"}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "14.5"}, {"height", "34.5"}, {"at", {5, -17, 5}}, {"op", "add"}});
    const double v = vol(s); int e = edgeAt(s, b, {0, -20, 0}); CHECK(e); ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", b}, {"edges", {e}}, {"radius", "5"}}); auto r = s.wait(); if (r->errors.empty()) CHECK(vol(s) < v); else NEAR(vol(s), v, 1e-6);
    // The same for "occt-empty-shape.patch"
    Session z; int k = ok(z, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; ok(z, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{0, 0}, {16, 34}}}}); int p = ok(z, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "10.5"}})["feature"];
    ok(z, {{"cmd", "feature.add"}, {"type", "polar"}, {"axis", "Z"}, {"count", "3"}, {"source", p}}); for (int x : {5, 22}) ok(z, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"height", "21"}, {"radius", "34/6"}, {"at", {x, x == 5 ? 14 : 10, -3}}, {"op", "cut"}});
    const double w = vol(z); for (int i = 1; i <= 6; ++i) { ok(z, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", p}, {"edges", {i}}, {"radius", "1.75"}}); CHECK(std::fabs(vol(z) - w) < 0.1 * w); ok(z, {{"cmd", "undo"}}); }
}
static void dividedFaceTest() {   // A round face that other features divide into parts
    auto feature = [](Session& s, json c) { c["cmd"] = "feature.add"; const int f = ok(s, c)["feature"]; auto r = s.wait(); for (auto& e : r->errors) std::printf("  %d: %s\n", e.first, e.second.c_str()); CHECK(r->errors.empty()); return f; };
    auto tube = [](Session& s, double radius, double z) { const TopoDS_Shape q = s.wait()->bodies.at(1).shape; TopTools_IndexedMapOfShape m; TopExp::MapShapes(q, TopAbs_FACE, m); for (int i = 1; i <= m.Extent(); ++i) if (const EdgeSig e = faceSig(q, i); e.kind == 12 && std::fabs(e.radius - radius) < 1e-6 && std::fabs(e.mid.z - z) < 4) return i; return 0; };
    auto volumeOf = [](Session& s) { auto r = s.wait(); for (auto& e : r->errors) std::printf("  %d: %s\n", e.first, e.second.c_str()); CHECK(r->errors.empty()); return exactVolume(r->bodies.at(1).shape); };
    auto hide = [](Session& s, int f, bool on) { ok(s, {{"cmd", "feature.suppress"}, {"feature", f}, {"on", on}}); };
    {   // A groove divides the cylinder, and the thread is on the upper part. If the groove is hidden and then shown, the thread is there again. The lower part is larger.
        Session s; feature(s, {{"type", "cylinder"}, {"radius", "10"}, {"height", "20"}, {"op", "new"}}); const int k = profile(s, "XZ", {{"kind", "rect"}, {"points", {{8, 11}, {20, 13}}}}), g = feature(s, {{"type", "groove"}, {"sketch", k}, {"axis", -2}, {"angle", "360"}, {"body", 1}});
        feature(s, {{"type", "thread"}, {"body", 1}, {"faces", {tube(s, 10, 16.5)}}, {"pitch", "1.5"}, {"length", "5"}}); const double v = volumeOf(s); auto threaded = [&] { return tube(s, 10, 5.5) > 0; };   // The lower part stays a cylinder.
        CHECK(threaded()); hide(s, g, true); CHECK(volumeOf(s) > v + 100); hide(s, g, false); NEAR(volumeOf(s), v, 1e-4); CHECK(threaded());
    }
}
static void dividedTubeTest() {   // A thread divides the round face with a wrapped shape. Then all sizes change together
    auto sizes = [](Session& s, const char* r, const char* h) { ok(s, {{"cmd", "group.begin"}}); ok(s, {{"cmd", "var.set"}, {"name", "r"}, {"expr", r}}); ok(s, {{"cmd", "var.set"}, {"name", "h"}, {"expr", h}}); ok(s, {{"cmd", "group.end"}}); };
    auto part = [&](Session& s, const char* rt, const char* ht) {
        sizes(s, rt, ht); const double r = std::atof(rt), h = std::atof(ht); ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "r"}, {"height", "h"}, {"op", "new"}}); auto tube = [&](double z) { const auto q = s.wait(); const TopoDS_Shape b = q->bodies.at(1).shape; TopTools_IndexedMapOfShape f; TopExp::MapShapes(b, TopAbs_FACE, f); int best = 0; double low = 1e9; for (int i = 1; i <= f.Extent(); ++i) if (const FaceInfo k = faceInfo(b, i); k.kind == "cylinder" && std::fabs(BRepAdaptor_Surface(TopoDS::Face(f(i))).Cylinder().Radius() - r) < 1e-6 && std::fabs(k.origin.z - z) < low) { low = std::fabs(k.origin.z - z); best = i; } return best; };
        ok(s, {{"cmd", "feature.add"}, {"type", "thread"}, {"body", 1}, {"faces", {tube(h / 2)}}, {"pitch", "1.5"}, {"length", "h/2"}}); noErrors(s);
        const int k = ok(s, {{"cmd", "sketch.begin"}, {"body", 1}, {"face", tube(h)}, {"at", {0, -r, 10}}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}}}, {"radius", 1.5}}); ok(s, {{"cmd", "sketch.close"}});
        ok(s, {{"cmd", "feature.add"}, {"type", "wrap"}, {"body", 1}, {"sketch", k}, {"height", "0.6"}, {"op", "add"}}); noErrors(s);
    };
    for (auto [r, h] : {std::pair{"12", "20"}, {"11", "31"}, {"8", "26"}}) { Session s, d; part(s, "10", "17"); part(d, r, h); sizes(s, r, h); noErrors(s); NEAR(exactVolume(s.wait()->bodies.at(1).shape), exactVolume(d.wait()->bodies.at(1).shape), 0.05); }
}
static void touchingHoleTest() {   // A hole only touches the bottom of a groove or a pocket. The line there is inside the face of the hole
    for (int kind : {0, 1}) {
        Session s; ok(s, kind ? json{{"cmd", "feature.add"}, {"type", "box"}, {"x", "26"}, {"y", "26"}, {"z", "16"}, {"op", "new"}} : json{{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "13"}, {"height", "16"}, {"op", "new"}});
        const int h = profile(s, "XZ", {{"kind", "circle"}, {"points", {{0, 5}}}, {"radius", 2}}); ok(s, {{"cmd", "feature.add"}, {"type", "pocket"}, {"sketch", h}, {"body", 1}, {"through", true}, {"through2", true}});
        const int k = profile(s, "XZ", {{"kind", "rect"}, {"points", {{kind ? -5 : 6, 7}, {kind ? 5 : 40, kind ? 16 : 8.5}}}}); json c = {{"cmd", "feature.add"}, {"type", kind ? "pocket" : "groove"}, {"sketch", k}, {"body", 1}}; if (kind) c["through"] = c["through2"] = true; else c["axis"] = -2, c["angle"] = "360"; ok(s, c); noErrors(s);
        const TopoDS_Shape q = s.wait()->bodies.at(1).shape; TopTools_IndexedMapOfShape f; TopExp::MapShapes(q, TopAbs_FACE, f);
        for (bool quick : {true, false}) {
            const Mesh m = tessellate(BRepBuilderAPI_Copy(q, true, false).Shape(), 0.02, quick); std::set<int> with(m.triFace.begin(), m.triFace.end()); CHECK((int)with.size() == f.Extent()); double v = 0;
            std::map<std::array<float, 6>, int> sides; auto at = [&](int i) { return std::array<float, 3>{m.pos[3 * (size_t)i], m.pos[3 * (size_t)i + 1], m.pos[3 * (size_t)i + 2]}; };
            for (size_t i = 0; i < m.tri.size(); i += 3) { const auto a = at(m.tri[i]), b = at(m.tri[i + 1]), d = at(m.tri[i + 2]); v += (a[0] * (b[1] * d[2] - b[2] * d[1]) - a[1] * (b[0] * d[2] - b[2] * d[0]) + a[2] * (b[0] * d[1] - b[1] * d[0])) / 6.0; for (auto [x, y] : {std::pair{a, b}, {b, d}, {d, a}}) { ++sides[{x[0], x[1], x[2], y[0], y[1], y[2]}]; --sides[{y[0], y[1], y[2], x[0], x[1], x[2]}]; } }
            int open = 0; for (auto& [x, n] : sides) open += n != 0; CHECK(open == 0); NEAR(v, exactVolume(q), 0.003 * exactVolume(q));
        }
    }
}
static void movedTopTest() {   // All heights change together: the top edge of an inclined round pad stays selected
    Session s; ok(s, {{"cmd", "var.set"}, {"name", "h"}, {"expr", "20"}}); ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "62"}, {"y", "42"}, {"z", "h"}, {"op", "new"}});
    auto pad = [&](double x, double y, double r, const char* taper) { const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}, {"offset", "h"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{x, y}}}, {"radius", r}}); ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "h / 2"}, {"taper", taper}, {"body", 1}}); };
    const int low = profile(s, "XY", {{"kind", "rect"}, {"points", {{-4, -4}, {4, 4}}}}); ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", low}, {"length", "14"}, {"body", 1}});   // It comes out of the plate if h is small
    const int post = profile(s, "XY", {{"kind", "rect"}, {"points", {{-28, -18}, {-22, -12}}}}); ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", post}, {"length", "60"}, {"body", 1}});   // The box of the solid keeps its height
    pad(15, 10, 5, "5"); pad(-15, 10, 5, "5"); pad(15, -10, 6, "5"); noErrors(s);
    const TopoDS_Shape q = s.wait()->bodies.at(1).shape; TopTools_IndexedMapOfShape m; TopExp::MapShapes(q, TopAbs_EDGE, m); int edge = 0; for (int i = 1; i <= m.Extent(); ++i) if (const EdgeSig e = edgeSig(q, i); e.kind == 2 && std::fabs(e.at.z - 30) < 1e-6 && e.at.y < 0) edge = i;
    CHECK(edge); ok(s, {{"cmd", "feature.add"}, {"type", "chamfer"}, {"body", 1}, {"edges", {edge}}, {"radius", "0.5"}}); noErrors(s);
    for (const char* h : {"11", "24", "9"}) { ok(s, {{"cmd", "var.set"}, {"name", "h"}, {"expr", h}}); noErrors(s); CHECK(s.wait()->bodies.count(1)); const double z = 1.5 * std::atof(h); int top = 0; const TopoDS_Shape n = s.wait()->bodies.at(1).shape; TopTools_IndexedMapOfShape w; TopExp::MapShapes(n, TopAbs_EDGE, w); for (int i = 1; i <= w.Extent(); ++i) if (const EdgeSig e = edgeSig(n, i); e.kind == 2 && e.at.y < 0 && std::fabs(e.at.z - (z - 0.5)) < 0.1) top = i; CHECK(top); }
}
static void coneChamferTest() {   // A chamfer at the two ends of a pad and a pocket with inclined sides
    for (bool hole : {false, true}) for (double angle : {-30.0, -5.0, 5.0, 30.0}) for (bool end : {false, true}) for (bool two : {false, true}) {
        Session s; if (hole) ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "40"}, {"y", "40"}, {"z", "4"}, {"op", "new"}}); const int k = profile(s, "XY", {{"kind", "circle"}, {"points", {{0, 0}}}, {"radius", 8}}); json c = {{"cmd", "feature.add"}, {"type", hole ? "pocket" : "pad"}, {"sketch", k}, {"length", "4"}, {"taper", angle}}; if (hole) c["body"] = 1, c["reversed"] = true; else c["op"] = "new";
        const int f = ok(s, c)["feature"], b = hole ? 1 : f; const TopoDS_Shape q = s.wait()->bodies.at(b).shape; TopTools_IndexedMapOfShape m; TopExp::MapShapes(q, TopAbs_EDGE, m); int edge = 0; for (int i = 1; i <= m.Extent(); ++i) if (const EdgeSig e = edgeSig(q, i); e.kind == 2 && std::fabs(e.at.z - (end ? 4 : 0)) < 1e-6) edge = i;
        json d = {{"cmd", "feature.add"}, {"type", "chamfer"}, {"body", b}, {"edges", {edge}}, {"radius", "1"}}; if (two) d["radius2"] = "0.8"; ok(s, d); auto r = s.wait(); for (auto& e : r->errors) std::printf("  %g: %s\n", angle, e.second.c_str()); CHECK(r->errors.empty()); CHECK(BRepCheck_Analyzer(r->bodies.at(b).shape).IsValid());
        // A triangle turns around the axis: 1 mm along the flat face, and 1 or 0.8 mm along the cone.
        const double t = std::tan(angle * PI / 180), R = end ? 8 - 4 * t : 8, l = (two ? 0.8 : 1) / std::sqrt(1 + t * t), flat = R + (hole ? 1 : -1), side = R + (end ? t : -t) * l; NEAR(exactVolume(q) - exactVolume(r->bodies.at(b).shape), PI * l * (R + flat + side) / 3, 1e-3);
    }
}
static void splineVolume() {   // The measured volume of a solid with a spline (issue 166). The solid is not at the origin.
    Session s; int k = ok(s, {{"cmd", "sketch.begin"}, {"offset", "7"}})["sketch"]; json p = {{0, 0}, {3, 9}, {8, 4}, {12, 14}, {17, 3}, {21, 8}, {26, 0}}; int a = ok(s, {{"cmd", "sketch.add"}, {"kind", "spline"}, {"points", p}})["ids"][0]; (void)a;
    ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{26, 0}, {0, 0}}}, {"refs", {{{"geo", a}, {"pos", 2}, {"kind", 1}}, {{"geo", a}, {"pos", 1}, {"kind", 1}}}}});
    Geometry g; g.type = Geo::Spline; for (auto& q : p) g.pts.push_back({q[0], q[1]}); SplineCurve c(g); double area = 0; V2 q = c.at(0); const int n = 20000; for (int i = 1; i <= n; ++i) { V2 w = c.at(c.end() * i / n); area += (w.x - q.x) * (w.y + q.y) / 2; q = w; }
    ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "3"}}); noErrors(s); NEAR(ok(s, {{"cmd", "measure"}})["volume"], 3 * area, 1e-4 * area);
}
static void exactSizes() {   // Issues 107 and 121
    for (auto [t, x, y, z0, z1] : {std::tuple{"cylinder", 10., 10., 0., 10.}, {"sphere", 10., 10., -10., 10.}, {"torus", 13., 13., -3., 3.}, {"cone", 10., 10., 0., 10.}}) {
        Session s; ok(s, {{"cmd", "feature.add"}, {"type", t}, {"radius", "10"}, {"radius2", "3"}, {"height", "10"}}); noErrors(s); json m = ok(s, {{"cmd", "measure"}}); NEAR(m["min"][0], -x, 1e-5); NEAR(m["max"][0], x, 1e-5); NEAR(m["min"][1], -y, 1e-5); NEAR(m["max"][1], y, 1e-5); NEAR(m["min"][2], z0, 1e-5); NEAR(m["max"][2], z1, 1e-5);
    }
    Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "40"}, {"y", "40"}, {"z", "20"}})["feature"]; int k = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", faceAt(s, b, {0, 0, 1}, 20)}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {{0, 0}}}});
    ok(s, {{"cmd", "feature.add"}, {"type", "hole"}, {"sketch", k}, {"diameter", "4"}, {"length", "15"}, {"head_diameter", "10"}, {"countersink", true}}); noErrors(s); NEAR(vol(s), 32000 - PI * 4 * 12 - PI * 3 / 3 * (25 + 10 + 4), 1e-3);
}
// A chamfer of an edge at the end of a thread. Before, OpenCASCADE stopped the program here.
static void threadChamferTest() {
    Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "9.44"}, {"height", "22.2"}, {"op", "new"}})["feature"]; noErrors(s);
    const int k = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", 3}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0.84, 1.56}}}, {"radius", "2.57"}}); ok(s, {{"cmd", "sketch.close"}});
    ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"body", b}, {"sketch", k}, {"length", "5"}, {"op", "add"}, {"thin", "1"}}); noErrors(s);
    ok(s, {{"cmd", "feature.add"}, {"type", "thread"}, {"body", b}, {"faces", {1}}, {"length", "11.5"}, {"pitch", "2.44"}}); noErrors(s); const double v = volume(s.wait()->bodies.at(b).shape);
    TopTools_IndexedMapOfShape m; TopExp::MapShapes(s.wait()->bodies.at(b).shape, TopAbs_EDGE, m);
    for (int e = 7; e <= std::min(10, m.Extent()); ++e) {   // Edge 9 caused the stop. A chamfer can be impossible. But the program must not stop, and the solid must be correct.
        ok(s, {{"cmd", "feature.add"}, {"type", "chamfer"}, {"body", b}, {"edges", {e}}, {"radius", "0.47"}}); auto r = s.wait(); CHECK(r->bodies.count(b)); if (r->errors.empty()) { CHECK(BRepCheck_Analyzer(r->bodies.at(b).shape).IsValid()); CHECK(std::fabs(volume(r->bodies.at(b).shape) - v) < 0.1 * v); }
        ok(s, {{"cmd", "undo"}}); noErrors(s);
    }
}
// Balls and rings with other features
static void measuresTest() {   // Measurements and views that stay in the part
    auto fails = [](Session& s, const json& c, const std::string& error) { const json r = s.exec(c); CHECK(r["ok"] == false && r.value("error", "") == error); if (r.value("error", "") != error) std::printf("  %s\n", r.dump().c_str()); };
    Session s; setVar(s, "w", "40"); const int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"op", "new"}, {"x", "w"}, {"y", "30"}, {"z", "10"}})["feature"]; noErrors(s);
    auto shape = [&](int i) { return s.wait()->bodies.at(i).shape; }; auto faceTo = [&](int i, Vec3 n) { const TopoDS_Shape k = shape(i); for (int f = 1; f < 50; ++f) { const FaceInfo q = faceInfo(k, f); if (q.planar && q.normal.x * n.x + q.normal.y * n.y + q.normal.z * n.z > 0.99) return f; } return 0; };
    auto side = [&](double x) { return json{{"body", b}, {"face", faceTo(b, {x, 0, 0})}}; }; auto state = [&](const std::string& n) { s.wait(); const json all = s.state(); for (auto& m : all["measurements"]) if (m["name"] == n) return m; return json{{"value", -1}}; };
    json r = ok(s, {{"cmd", "measure_between"}, {"a", {{"point", {0, 0, 20}}}}, {"b", {{"body", b}, {"face", faceTo(b, {0, 0, 1})}}}, {"longest", true}}); NEAR(r["distance"], 10, 1e-9); NEAR(r["longest"], std::sqrt(400 + 225 + 100), 1e-6);
    r = ok(s, {{"cmd", "measure_between"}, {"a", {{"point", {5, 0, 0}}}}, {"b", {{"point", {0, 0, 0}}}}, {"c", {{"point", {0, 3, 0}}}}}); NEAR(r["angle"], 90, 1e-9);
    r = ok(s, {{"cmd", "measure.add"}, {"a", side(-1)}, {"b", side(1)}, {"name", "wide"}}); NEAR(r["value"], 40, 1e-9); const int wide = r["id"]; NEAR(state("wide")["value"], 40, 1e-9); CHECK(state("wide")["of"] == "shortest" && state("wide")["points"].size() == 2);
    r = ok(s, {{"cmd", "measure.add"}, {"a", {{"body", b}, {"point", {-20, -15, 0}}}}, {"b", {{"body", b}, {"point", {20, 15, 10}}}}}); CHECK(r["name"] == "distance_1"); NEAR(r["value"], std::sqrt(1600 + 900 + 100), 1e-9);
    ok(s, {{"cmd", "measure.set"}, {"id", r["id"]}, {"of", "y"}}); NEAR(state("distance_1")["value"], 30, 1e-9);
    fails(s, {{"cmd", "measure.add"}, {"a", {{"body", b}, {"point", {-20, -15, 3}}}}, {"b", side(1)}}, "Select a corner, or the middle or the center of an edge"); fails(s, {{"cmd", "measure.add"}, {"a", side(-1)}, {"b", side(1)}, {"name", "w"}}, "This name is in use"); fails(s, {{"cmd", "var.set"}, {"name", "wide"}, {"expr", "3"}}, "This name is in use");
    fails(s, {{"cmd", "var.set"}, {"name", "v"}, {"expr", "wide*2"}}, "wide is a measurement. A sketch or a feature can use it, but a variable cannot");
    // A second solid with a size from the measurement
    const int peg = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"op", "new"}, {"radius", "wide/10"}, {"height", "wide/2"}, {"at", {100, 0, 0}}})["feature"]; noErrors(s); const double pi = std::numbers::pi; NEAR(volume(shape(peg)), pi * 16 * 20, 1e-3);
    setVar(s, "w", "60"); noErrors(s); NEAR(state("wide")["value"], 60, 1e-9); NEAR(volume(shape(peg)), pi * 36 * 30, 1e-3); NEAR(state("distance_1")["value"], 30, 1e-9);
    // A hole in the measured solid does not change the measurement. A later cut of the side does.
    const int hole = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"op", "cut"}, {"body", b}, {"radius", "wide/20"}, {"height", "10"}, {"at", {0, 0, 0}}})["feature"]; noErrors(s); NEAR(volume(shape(b)), 60 * 300 - pi * 90, 1e-3);
    const int cut = ok(s, {{"cmd", "feature.add"}, {"type", "move_faces"}, {"body", b}, {"faces", {faceTo(b, {1, 0, 0})}}, {"distance", "5"}})["feature"]; auto e = s.wait()->errors; CHECK(e.count(cut) && e[cut].find("changes the measurement wide") != std::string::npos); NEAR(volume(shape(b)), 60 * 300 - pi * 90, 1e-3); NEAR(state("wide")["value"], 60, 1e-9);
    ok(s, {{"cmd", "feature.edit"}, {"feature", cut}, {"distance", "wide/10"}}); e = s.wait()->errors; CHECK(e.count(cut) && e[cut].find("also changes it") == std::string::npos); ok(s, {{"cmd", "feature.move"}, {"feature", cut}, {"before", peg}}); e = s.wait()->errors; CHECK(e.count(cut) && e[cut].find("also changes it") != std::string::npos);
    ok(s, {{"cmd", "feature.edit"}, {"feature", cut}, {"distance", "5"}}); noErrors(s); NEAR(state("wide")["value"], 65, 1e-9); NEAR(volume(shape(peg)), pi * 42.25 * 32.5, 1e-3);
    // File, undo, name and delete
    ok(s, {{"cmd", "view.set"}, {"name", "Top"}, {"data", {{"a", 1}}}}); ok(s, {{"cmd", "view.set"}, {"name", "Top"}, {"data", {{"a", 2}}}}); ok(s, {{"cmd", "view.rename"}, {"name", "Top"}, {"to", "Above"}}); fails(s, {{"cmd", "view.delete"}, {"name", "Top"}}, "The view does not exist");
    ok(s, {{"cmd", "save"}, {"path", "measures.vrcad"}}); CHECK(json::parse(fileText("measures.vrcad"))["version"] == 20);
    { Session z; ok(z, {{"cmd", "load"}, {"path", "measures.vrcad"}}); noErrors(z); z.wait(); const json j = z.state(); CHECK(j["measurements"].size() == 2 && j["views"] == json::parse("[{\"name\":\"Above\",\"data\":{\"a\":2}}]")); NEAR(j["measurements"][0]["value"], 65, 1e-9); setVar(z, "w", "35"); noErrors(z); z.wait(); NEAR(z.state()["measurements"][0]["value"], 40, 1e-9); NEAR(volume(z.wait()->bodies.at(peg).shape), pi * 16 * 20, 1e-3); }
    ok(s, {{"cmd", "measure.set"}, {"id", wide}, {"name", "full"}, {"hidden", true}}); noErrors(s); CHECK(state("full")["hidden"] == true); setVar(s, "w", "45"); noErrors(s); NEAR(volume(shape(peg)), pi * 25 * 25, 1e-3);
    fails(s, {{"cmd", "measure.delete"}, {"id", wide}}, "Cylinder 1 uses this variable"); ok(s, {{"cmd", "feature.delete"}, {"feature", peg}}); ok(s, {{"cmd", "feature.delete"}, {"feature", hole}}); ok(s, {{"cmd", "measure.delete"}, {"id", wide}}); s.wait(); CHECK(s.state()["measurements"].size() == 1); ok(s, {{"cmd", "undo"}}); s.wait(); CHECK(s.state()["measurements"].size() == 2);
    // The longest distance
    Session q; const int ball = ok(q, {{"cmd", "feature.add"}, {"type", "sphere"}, {"op", "new"}, {"radius", "5"}})["feature"], tube = ok(q, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"op", "new"}, {"radius", "4"}, {"height", "10"}, {"at", {30, 0, -5}}})["feature"]; noErrors(q);
    int round = 0; for (int i = 1; i < 4 && !round; ++i) if (!faceInfo(q.wait()->bodies.at(tube).shape, i).planar) round = i;
    r = ok(q, {{"cmd", "measure_between"}, {"a", {{"body", ball}, {"face", 1}}}, {"b", {{"body", tube}, {"face", round}}}, {"longest", true}}); NEAR(r["longest"], 5 + std::sqrt(34 * 34 + 25), 1e-6); NEAR(r["distance"], 21, 1e-6);
    r = ok(q, {{"cmd", "measure.add"}, {"a", {{"body", ball}, {"face", 1}}}, {"b", {{"body", tube}, {"face", round}}}, {"of", "longest"}}); NEAR(r["value"], 5 + std::sqrt(34 * 34 + 25), 1e-6);
}
static void twoRadiiTest() {   // A fillet with a radius for each end
    const double k = 1 - std::numbers::pi / 4; auto cut = [&](double a, double b, double l) { const double d = b - a; return k * l * (a * a + a * d + 13.0 / 35 * d * d); };   // The radius is a + d (3 t^2 - 2 t^3).
    Session s; setVar(s, "w", "60"); const int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"op", "new"}, {"x", "w"}, {"y", "30"}, {"z", "20"}})["feature"]; auto shape = [&] { return s.wait()->bodies.at(b).shape; };
    auto at = [&](double x, double y, double z) { TopTools_IndexedMapOfShape m; const TopoDS_Shape q = shape(); TopExp::MapShapes(q, TopAbs_EDGE, m); for (int i = 1; i <= m.Extent(); ++i) { const Vec3 p = edgeSig(q, i).mid; if (std::hypot(p.x - x, p.y - y, p.z - z) < 1e-6) return i; } return 0; };
    const int f = ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", b}, {"edges", {at(0, -15, 20)}}, {"radius", "2"}, {"radius2", "6"}})["feature"]; noErrors(s); CHECK(BRepCheck_Analyzer(shape()).IsValid()); NEAR(36000 - volume(shape()), cut(2, 6, 60), 0.02 * cut(2, 6, 60));
    auto handle = [&](int side) { return ok(s, {{"cmd", "feature.handle"}, {"feature", f}, {"side", side}}); };   // The first radius is at the left end.
    NEAR(handle(1)["origin"][0], -30, 1e-6); NEAR(handle(2)["origin"][0], 30, 1e-6); NEAR(handle(2)["value"], 6, 1e-9); CHECK(handle(2)["field"] == "radius2");
    auto wide = [&](double x) { const TopoDS_Shape q = shape(); for (int i = 1; i <= 8; ++i) { const FaceInfo u = faceInfo(q, i); if (u.planar && u.normal.x * x > 0.9) return 600 - u.area; } return 0.0; };   // The corner that is gone at the end x
    NEAR(wide(-1), k * 4, 0.02); NEAR(wide(1), k * 36, 0.1);
    setVar(s, "w", "80"); noErrors(s); NEAR(48000 - volume(shape()), cut(2, 6, 80), 0.02 * cut(2, 6, 80)); NEAR(wide(1), k * 36, 0.1); setVar(s, "w", "60");
    ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"flip", true}}); noErrors(s); NEAR(wide(-1), k * 36, 0.1); NEAR(wide(1), k * 4, 0.02); NEAR(handle(1)["origin"][0], 30, 1e-6);
    json j; ok(s, {{"cmd", "save"}, {"path", "radii.vrcad"}}); std::ifstream("radii.vrcad") >> j; CHECK(j["version"] == 18); { Session z; ok(z, {{"cmd", "load"}, {"path", "radii.vrcad"}}); noErrors(z); NEAR(volume(z.wait()->bodies.at(b).shape), volume(shape()), 1e-6); }
    ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"radius2", "90"}}); CHECK(s.wait()->errors.count(f) && s.wait()->errors.at(f).find("largest radii") != std::string::npos);
    ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"radius2", ""}}); noErrors(s); NEAR(36000 - volume(shape()), k * 4 * 60, 1e-3); ok(s, {{"cmd", "save"}, {"path", "radii.vrcad"}}); std::ifstream("radii.vrcad") >> j; CHECK(j["version"] < 17);
    ok(s, {{"cmd", "feature.delete"}, {"feature", f}}); ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", b}, {"edges", {at(30, -15, 10), at(30, 15, 10)}}, {"radius", "8"}});   // A chain of three lines and two arcs around the right end
    const int c = ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", b}, {"edges", {at(30, 0, 20)}}, {"radius", "1"}, {"radius2", "3"}})["feature"]; noErrors(s); const double left = 36000 - 2 * k * 64 * 20 - volume(shape()), l = 2 * 52 + 14 + 8 * std::numbers::pi; CHECK(BRepCheck_Analyzer(shape()).IsValid()); NEAR(left, cut(1, 3, l), 0.08 * cut(1, 3, l)); ok(s, {{"cmd", "feature.delete"}, {"feature", c}});
    const int o = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"op", "new"}, {"radius", "10"}, {"height", "20"}, {"at", {"0", "60", "0"}}})["feature"]; auto round = s.wait()->bodies.at(o).shape; int ring = 0; for (int i = 1; i <= 3; ++i) if (edgeSig(round, i).mid.z > 19) ring = i;
    const int g = ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", o}, {"edges", {ring}}, {"radius", "1"}, {"radius2", "3"}})["feature"]; CHECK(s.wait()->errors.count(g) && s.wait()->errors.at(g).find("two ends") != std::string::npos);
}
static void ringTest() {
    for (const char* kind : {"sphere", "torus"}) for (const char* at : {"XY", "XZ", "YZ", "Z"}) {   // A copy at the same place does not change the solid. Before, a ring then had no edges and no triangles.
        Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", kind}, {"radius", "18"}, {"radius2", "3"}, {"op", "new"}})["feature"]; const double v = volume(s.wait()->bodies.at(b).shape);
        json c = {{"cmd", "feature.add"}, {"source", 0}, {"body", b}}; if (at[1]) { c["type"] = "mirror"; c["plane"] = at; } else { c["type"] = "polar"; c["axis"] = at; c["count"] = "3"; c["angle"] = "360"; }
        ok(s, c); noErrors(s); auto r = s.wait(); const auto& q = r->bodies.at(b); NEAR(volume(q.shape), v, 1e-3 * v); CHECK(q.mesh->tri.size() > 300); CHECK(BRepCheck_Analyzer(q.shape).IsValid());
    }
    {   // From the random part 100105 of core_mix, where this fillet stopped the program.
        Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"op", "new"}, {"x", "32.5"}, {"y", "28.2"}, {"z", "13"}})["feature"]; const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XZ"}})["sketch"];
        ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{12.5500001, 2.469999938}, {19.9500001, 6.169999938}}}}); ok(s, {{"cmd", "sketch.close"}}); ok(s, {{"cmd", "feature.add"}, {"type", "groove"}, {"sketch", k}, {"axis", -2}, {"angle", "360"}, {"body", b}}); noErrors(s);
        ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", b}, {"edges", {16, 15, 14}}, {"radius", "1.79"}}); auto r = s.wait(); CHECK(r->bodies.count(b)); CHECK(BRepCheck_Analyzer(r->bodies.at(b).shape).IsValid());
    }
    for (double y : {14.5, 14.501, 14.49, 14.516512563578713}) for (double x : {0.0, 0.3}) for (const char* r : {"5", "7.59"}) {   // A ball with its centre at the side of a cylinder. Before, the cut was often not possible or not valid.
        double v[3]; int i = 0; for (const char* op : {"cut", "add", "intersect"}) {
            Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"op", "new"}, {"radius", "14.5"}, {"height", "16.5"}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "sphere"}, {"op", op}, {"body", b}, {"radius", r}, {"at", {x, y, 9}}});
            noErrors(s); auto q = s.wait(); CHECK(BRepCheck_Analyzer(q->bodies.at(b).shape).IsValid()); v[i++] = exactVolume(q->bodies.at(b).shape);
        }
        const double A = PI * 14.5 * 14.5 * 16.5, R = std::stod(r), B = 4 * PI * R * R * R / 3; NEAR(v[0] + v[2], A, 1e-3 * B); NEAR(v[1] + v[2], A + B, 1e-3 * B); CHECK(v[2] > 0.4 * B && v[2] < 0.5 * B);
    }
    for (json at : {json{15, 0, 0}, json{15, 0, 5}, json{0, 14, 0}, json{0, 0, 15}, json{9, 9, 9}}) {   // Two balls with a small intersection. Before, the seam of one ball caused an incorrect result.
        const double d = std::hypot(at[0].get<double>(), at[1].get<double>(), at[2].get<double>()), R = 12, r = 4, A = 4 * PI * R * R * R / 3, B = 4 * PI * r * r * r / 3; double lens = d < R + r ? PI * std::pow(R + r - d, 2) * (d * d + 2 * d * r - 3 * r * r + 2 * d * R + 6 * r * R - 3 * R * R) / (12 * d) : 0;
        for (const char* op : {"cut", "add"}) { if (lens == 0) continue; Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "sphere"}, {"op", "new"}, {"radius", "12"}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "sphere"}, {"op", op}, {"body", b}, {"radius", "4"}, {"at", at}}); noErrors(s); NEAR(exactVolume(s.wait()->bodies.at(b).shape), op[0] == 'c' ? A - lens : A + B - lens, 1e-2); }
    }
    {   // A different factor for each axis. Before, one face had a border that crossed itself.
        Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"op", "new"}, {"x", "26.5"}, {"y", "23.5"}, {"z", "23"}})["feature"];
        const int t = ok(s, {{"cmd", "feature.add"}, {"type", "torus"}, {"op", "cut"}, {"body", b}, {"radius", "10.5"}, {"radius2", "2.28"}, {"at", {-6.635007994018711, -11.770015988037422, 17.26000799401871}}})["feature"];
        ok(s, {{"cmd", "feature.add"}, {"type", "linear"}, {"body", b}, {"source", t}, {"axis", "Y"}, {"count", "3"}, {"step", "13.1"}}); noErrors(s); const double v = volume(s.wait()->bodies.at(b).shape);
        ok(s, {{"cmd", "feature.add"}, {"type", "scale"}, {"body", b}, {"fixed", "center"}, {"x", "1.1"}, {"y", "1"}, {"z", "0.9"}}); noErrors(s); auto r = s.wait(); CHECK(BRepCheck_Analyzer(r->bodies.at(b).shape).IsValid()); NEAR(volume(r->bodies.at(b).shape), 0.99 * v, 1e-3 * v);
    }
}
// "Shell" on a ball with one or two flat sides, in each direction
static void ballShellTest() {
    const double R = 11.3, t = 1.89; auto cap = [](double r, double h) { h += r; return h <= 0 ? 0 : h >= 2 * r ? 4 * PI * r * r * r / 3 : PI * h * h * (3 * r - h) / 3; };   // The volume below a plane at the height h
    for (const gp_Dir& up : {gp_Dir(0, 0, 1), gp_Dir(0.31, 0.57, 0.76)}) for (const gp_Dir& n : {gp_Dir(0, 0, 1), gp_Dir(1, 0, 0), gp_Dir(0, 1, 0), gp_Dir(1, 0, 1)}) for (double h : {-5.0, 0.0, 5.0, 8.4, 10.0}) for (double low : {20.0, 7.0}) {
        auto side = [&](const gp_Dir& d, double at) { gp_Ax2 a(gp_Pnt(d.XYZ() * at), d); a.Translate((gp_Vec(a.XDirection()) + gp_Vec(a.YDirection())) * -30); return BRepPrimAPI_MakeBox(a, 60, 60, 60).Shape(); };
        TopoDS_Shape q = boolean(BRepPrimAPI_MakeSphere(gp_Ax2(gp_Pnt(0, 0, 0), up), R).Shape(), side(n, h), '-'); if (low < R) q = boolean(q, side(n.Reversed(), low), '-');
        TopTools_IndexedMapOfShape f; TopExp::MapShapes(q, TopAbs_FACE, f); int open = 0; for (int i = 1; i <= f.Extent(); ++i) { const FaceInfo k = faceInfo(q, i); if (k.planar && k.normal.x * n.X() + k.normal.y * n.Y() + k.normal.z * n.Z() > 0.9) open = i; } CHECK(open);
        const TopoDS_Shape r = shell(q, std::vector<int>{open}, t); CHECK(BRepCheck_Analyzer(r).IsValid()); NEAR(exactVolume(r), cap(R, h) - cap(R, -low) - cap(R - t, h) + cap(R - t, -low + t), 0.05);
    }
}
// The sides on which a solid can stand. The bottom of a pocket is not one of them.
static void printSidesTest() {
    Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "30"}, {"y", "20"}, {"z", "10"}, {"op", "new"}})["feature"]; noErrors(s);
    ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"body", b}, {"x", "28"}, {"y", "18"}, {"z", "8"}, {"at", {0, 0, 2}}, {"op", "cut"}}); noErrors(s);
    json r = ok(s, {{"cmd", "print_sides"}, {"body", b}}); CHECK(r["faces"].size() == 6 && r["faces"][0] == r["down"]);   // The bottom is complete. The top is only the edge of the box.
    const TopoDS_Shape k = s.wait()->bodies.at(b).shape; CHECK(faceInfo(k, r["down"]).normal.z < -0.99); CHECK(faceInfo(k, r["faces"][5]).normal.z > 0.99);
    const int c = ok(s, {{"cmd", "feature.add"}, {"type", "sphere"}, {"radius", "5"}, {"op", "new"}})["feature"]; noErrors(s); r = ok(s, {{"cmd", "print_sides"}, {"body", c}}); CHECK(r["faces"].empty() && r["down"] == 0);
    CHECK(s.exec({{"cmd", "print_sides"}, {"body", 99}})["ok"] == false);
}
static void sameEdgesTest() {   // The vertical edges of a box with a pocket: the outer and the inner corners are different.
    Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "40"}, {"y", "30"}, {"z", "10"}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"op", "cut"}, {"x", "20"}, {"y", "10"}, {"z", "10"}}); noErrors(s);
    auto at = [&](double x, double y, double z) { for (int i = 1; i <= 24; ++i) { const Vec3 m = edgeSig(s.wait()->bodies.at(b).shape, i).mid; if (std::hypot(m.x - x, m.y - y, m.z - z) < 1e-6) return i; } return 0; };
    auto same = [&](int e) { return ok(s, {{"cmd", "edge_group"}, {"body", b}, {"edges", {e}}, {"same", true}})["edges"].get<std::vector<int>>(); };
    const int out = at(20, 15, 5), in = at(10, 5, 5); CHECK(out && in); auto q = same(out); CHECK(q.size() == 4); for (double x : {-20, 20}) for (double y : {-15, 15}) CHECK(std::count(q.begin(), q.end(), at(x, y, 5)) == 1);
    q = same(in); CHECK(q.size() == 4); CHECK(std::count(q.begin(), q.end(), out) == 0); CHECK(same(at(0, 15, 10)).size() == 4);
    ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", b}, {"edges", same(out)}, {"radius", "3"}}); noErrors(s); NEAR(vol(s), (40 * 30 - 200 - 9 * (4 - PI)) * 10, 1e-4);
    Session z; const int p = ok(z, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "40"}, {"y", "30"}, {"z", "5"}})["feature"];
    for (double x : {-10, 0, 10}) ok(z, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"op", "cut"}, {"radius", x == 0 ? "2" : "3"}, {"height", "5"}, {"at", {x, 0, 0}}}); noErrors(z);
    int ring = 0; for (int i = 1; i <= 24 && !ring; ++i) if (const ItemInfo k = itemInfo(z.wait()->bodies.at(p).shape, {0, i}); k.kind == "circle" && k.radius == 3) ring = i; CHECK(ring);
    CHECK(ok(z, {{"cmd", "edge_group"}, {"body", p}, {"edges", {ring}}, {"same", true}})["edges"].size() == 4);   // The two ends of two holes
}
static void solidDeleteTest() {   // A solid goes away with its features. The other solids stay.
    Session s; auto add = [&](json c) { c["cmd"] = "feature.add"; return ok(s, c)["feature"].get<int>(); };
    const int a = add({{"type", "box"}, {"op", "new"}, {"x", "10"}, {"y", "10"}, {"z", "10"}}), b = add({{"type", "box"}, {"op", "new"}, {"x", "10"}, {"y", "10"}, {"z", "10"}, {"at", {30, 0, 0}}}); noErrors(s);
    const int f = add({{"type", "fillet"}, {"body", a}, {"edges", {1}}, {"radius", "1"}}), c = add({{"type", "cylinder"}, {"op", "cut"}, {"radius", "2"}, {"height", "10"}, {"at", {0, 0, 0}}}); noErrors(s);
    json q = ok(s, {{"cmd", "solid.delete"}, {"body", a}}); CHECK(q["features"] == json::array({a, f, c}));
    noErrors(s); CHECK(s.wait()->bodies.size() == 1 && s.wait()->bodies.count(b)); ok(s, {{"cmd", "undo"}}); noErrors(s); CHECK(s.wait()->bodies.size() == 2);
    // One side of a split, and then the other side: the history keeps the features.
    const int k = add({{"type", "split"}, {"body", b}, {"plane", "XY"}, {"distance", "4"}}); noErrors(s); const double back = volume(s.wait()->bodies.at(b).shape), front = volume(s.wait()->bodies.at(k).shape);
    q = ok(s, {{"cmd", "solid.delete"}, {"body", k}}); CHECK(q.contains("feature")); noErrors(s); CHECK(s.wait()->bodies.size() == 2 && !s.wait()->bodies.count(k)); NEAR(volume(s.wait()->bodies.at(b).shape), back, 1e-6);
    json j; ok(s, {{"cmd", "save"}, {"path", "gone.vrcad"}}); std::ifstream("gone.vrcad") >> j; CHECK(j["version"] == 16); { Session z; ok(z, {{"cmd", "load"}, {"path", "gone.vrcad"}}); noErrors(z); CHECK(z.wait()->bodies.size() == 2); }
    ok(s, {{"cmd", "undo"}}); ok(s, {{"cmd", "solid.delete"}, {"body", b}}); noErrors(s); CHECK(s.wait()->bodies.size() == 2 && !s.wait()->bodies.count(b)); NEAR(volume(s.wait()->bodies.at(k).shape), front, 1e-6); ok(s, {{"cmd", "undo"}});
    // Loose pins: the holes for them stay.
    { Session z; const int u = ok(z, {{"cmd", "feature.add"}, {"type", "box"}, {"op", "new"}, {"x", "40"}, {"y", "20"}, {"z", "20"}})["feature"]; noErrors(z); const int w = ok(z, {{"cmd", "feature.add"}, {"type", "split"}, {"body", u}, {"plane", "XY"}, {"distance", "10"}})["feature"]; noErrors(z);
      const int p = ok(z, {{"cmd", "feature.add"}, {"type", "pins"}, {"split", w}, {"on", "loose"}, {"pin_size", "3"}})["feature"]; noErrors(z); CHECK(z.wait()->bodies.count(p)); const double v1 = volume(z.wait()->bodies.at(u).shape), v2 = volume(z.wait()->bodies.at(w).shape); CHECK(v1 < 7999);
      ok(z, {{"cmd", "solid.delete"}, {"body", p}}); noErrors(z); CHECK(z.wait()->bodies.size() == 2); NEAR(volume(z.wait()->bodies.at(u).shape), v1, 1e-6); NEAR(volume(z.wait()->bodies.at(w).shape), v2, 1e-6); }
    // The result of a "Join": the second solid does not come back.
    add({{"type", "boolean"}, {"op", "add"}, {"body", a}, {"body2", b}}); noErrors(s); ok(s, {{"cmd", "solid.delete"}, {"body", a}}); noErrors(s); CHECK(s.wait()->bodies.size() == 1 && s.wait()->bodies.count(k));
    CHECK(!s.exec({{"cmd", "solid.delete"}, {"body", 99}})["ok"].get<bool>());
}
static void edgeGroups() {   // Issue 49
    Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "40"}, {"y", "30"}, {"z", "10"}})["feature"]; noErrors(s);
    auto group = [&](json c) { c["cmd"] = "edge_group"; c["body"] = b; return ok(s, c)["edges"].get<std::vector<int>>(); };
    CHECK(group({}).size() == 12); CHECK(group({{"face", faceAt(s, b, {0, 0, 1}, 10)}}).size() == 4); CHECK(group({{"edges", {1}}}).size() == 1);
    // Round vertical edges: the edge of the top is one smooth chain of 8 edges. The ends of the fillet are not sharp.
    std::vector<int> up; for (int i : group({})) if (std::fabs(ok(s, {{"cmd", "edge_info"}, {"body", b}, {"edge", i}})["middle"][2].get<double>() - 5) < 1e-6) up.push_back(i);
    CHECK(up.size() == 4); ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", b}, {"edges", up}, {"radius", "5"}}); noErrors(s);
    CHECK(group({}).size() == 16); auto top = group({{"face", faceAt(s, b, {0, 0, 1}, 10)}}); CHECK(top.size() == 8); CHECK(group({{"edges", {top[2]}}}) == top);
    int k = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", faceAt(s, b, {0, 0, 1}, 10)}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {{0, 0}}}});
    ok(s, {{"cmd", "feature.add"}, {"type", "hole"}, {"sketch", k}, {"diameter", "6"}, {"through", true}}); noErrors(s);
    top = group({{"face", faceAt(s, b, {0, 0, 1}, 10)}}); CHECK(top.size() == 9); CHECK(group({}).size() == 18);   // The hole is an edge of the face. The line in the hole is not sharp.
    const double was = vol(s); ok(s, {{"cmd", "feature.add"}, {"type", "chamfer"}, {"body", b}, {"edges", group({})}, {"radius", "1"}}); noErrors(s); CHECK(vol(s) < was - 100);
    err(s, {{"cmd", "edge_group"}, {"body", b}, {"face", 99}}); err(s, {{"cmd", "edge_group"}, {"body", b}, {"edges", {999}}}); err(s, {{"cmd", "edge_group"}, {"body", 99}});
}
static void moveSolid() {   // Issue 52
    Session s; setVar(s, "w", "5"); auto box = [&](int b) { return ok(s, {{"cmd", "measure"}, {"body", b}}); };
    int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "40"}, {"y", "20"}, {"z", "10"}, {"at", {"w", 0, "w * 2"}}})["feature"]; noErrors(s);
    auto m = box(b); NEAR(m["min"][0], -15, 1e-6); NEAR(m["min"][2], 10, 1e-6);
    ok(s, {{"cmd", "var.rename"}, {"name", "w"}, {"new_name", "q"}}); setVar(s, "q", "0"); noErrors(s); m = box(b); NEAR(m["min"][0], -20, 1e-6); NEAR(m["min"][2], 0, 1e-6); err(s, {{"cmd", "var.delete"}, {"name", "q"}});
    for (json at : {json{"nothing", 0, 0}, json{0, 0}, json(5), json{0, 0, nullptr}}) err(s, {{"cmd", "feature.edit"}, {"feature", b}, {"at", at}});
    // A small boss near one corner, then the movement
    int boss = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "1"}, {"height", "2"}, {"at", {15, 5, 10}}, {"body", b}, {"op", "add"}})["feature"]; noErrors(s);
    int t = ok(s, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", b}, {"dx", "100"}, {"rz", "90"}})["feature"]; noErrors(s);
    m = box(b); NEAR(m["min"][0], 90, 1e-6); NEAR(m["max"][0], 110, 1e-6); NEAR(m["max"][1], 20, 1e-6); NEAR(m["max"][2], 12, 1e-6);
    // The faces belong to the features that made them, and the arrow is at the new place.
    int top = faceAt(s, b, {0, 0, 1}, 10), side = faceAt(s, b, {0, 1, 0}, 20); CHECK(top && side); CHECK(ok(s, {{"cmd", "face_info"}, {"body", b}, {"face", top}})["feature"] == b); CHECK(ok(s, {{"cmd", "face_features"}, {"body", b}})["features"][side - 1] == b);
    json h = ok(s, {{"cmd", "face.handle"}, {"body", b}, {"face", side}}); CHECK(h["feature"] == b); CHECK(h["field"] == "x"); NEAR(h["direction"][1], 1, 1e-9); NEAR(h["origin"][1], 20, 1e-6); NEAR(h["scale"], 2, 1e-3);
    // A fillet and a hole after the movement stay on the same edge and at the same place of the solid.
    int e = edgeAt(s, b, {90, 20, 5}); CHECK(e); ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", b}, {"edges", {e}}, {"radius", "2"}}); noErrors(s);
    int k = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", faceAt(s, b, {0, 0, 1}, 10)}})["sketch"]; noErrors(s);
    json o = sk(s, k)["origin"], x = sk(s, k)["xdir"], n = sk(s, k)["normal"]; Vec3 y{n[1].get<double>() * x[2].get<double>() - n[2].get<double>() * x[1].get<double>(), n[2].get<double>() * x[0].get<double>() - n[0].get<double>() * x[2].get<double>(), 0};
    const double px = 100 - o[0].get<double>(), py = -15 - o[1].get<double>(); const double u = px * x[0].get<double>() + py * x[1].get<double>(), v = px * y.x + py * y.y;   // The point (100, -15) of the model
    ok(s, {{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {{u, v}}}}); int hole = ok(s, {{"cmd", "feature.add"}, {"type", "hole"}, {"sketch", k}, {"diameter", "4"}, {"through", true}})["feature"]; noErrors(s);
    auto at = [&](double hx, double hy, double hz) { auto& sh = s.wait()->bodies.at(b).shape; for (int i = 1; i < 60; ++i) { try { auto q = edgeSig(sh, i); if (q.kind == 2 && std::fabs(q.radius - 2) < 1e-6 && std::hypot(q.at.x - hx, q.at.y - hy, q.at.z - hz) < 1e-5) return true; } catch (KernelError&) { break; } } return false; };
    CHECK(at(100, -15, 10)); CHECK(at(92, 18, 10)); const double was = vol(s, b);
    auto turn = [&](json c) { c["cmd"] = "feature.edit"; c["feature"] = t; ok(s, c); noErrors(s); NEAR(vol(s, b), was, 1e-3); };
    turn({{"rz", "180"}}); CHECK(at(115, 0, 10)); CHECK(at(82, -8, 10)); CHECK(!edgeAt(s, b, {80, -10, 5})); CHECK(edgeAt(s, b, {80, 10, 5}));
    turn({{"rz", "0"}, {"dx", "q + 1"}}); CHECK(at(-14, 0, 10)); CHECK(at(19, 8, 10));
    turn({{"rx", "180"}}); CHECK(at(-14, 0, 2)); CHECK(at(19, -8, 2));   // The centre of the box, with the boss, is at a height of 6.
    turn({{"rx", "90"}, {"dz", "50"}}); CHECK(at(-14, -4, 56)); CHECK(at(19, -4, 64));
    ok(s, {{"cmd", "save"}, {"path", "move.vrcad"}}); { Session z; ok(z, {{"cmd", "load"}, {"path", "move.vrcad"}}); noErrors(z); NEAR(vol(z), was, 1e-3); ok(z, {{"cmd", "feature.edit"}, {"feature", t}, {"rx", "0"}, {"dz", "0"}}); noErrors(z); NEAR(vol(z), was, 1e-3); }
    ok(s, {{"cmd", "undo"}}); noErrors(s); CHECK(at(-14, 0, 2)); ok(s, {{"cmd", "redo"}}); noErrors(s); CHECK(at(-14, -4, 56));
    ok(s, {{"cmd", "feature.suppress"}, {"feature", t}, {"on", true}}); noErrors(s); NEAR(vol(s, b), was, 1e-3); CHECK(at(-15, 0, 10)); CHECK(at(18, 8, 10));
    ok(s, {{"cmd", "feature.suppress"}, {"feature", t}, {"on", false}}); noErrors(s); CHECK(at(-14, -4, 56));
    turn({{"rx", "0"}, {"dz", "0"}, {"dx", "100"}, {"rz", "90"}}); CHECK(at(100, -15, 10));
    // The arrow of the pad and a pattern use the new place too.
    int p = ok(s, {{"cmd", "feature.add"}, {"type", "linear"}, {"source", boss}, {"axis", "X"}, {"count", "2"}, {"step", "5"}})["feature"]; noErrors(s); NEAR(vol(s, b), was + PI * 2, 1e-3);
    m = box(b); NEAR(m["max"][0], 110, 1e-6); ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"step", "-3"}}); noErrors(s); NEAR(vol(s, b), was + PI * 2, 1e-3); (void)hole;
    err(s, {{"cmd", "feature.edit"}, {"feature", t}, {"dx", "nothing"}});
    // The solid can move below a sketch on the end of a pad. The sketch goes with it.
    Session q; k = profile(q, "XY", {{"kind", "rect"}, {"points", {{0, 0}, {20, 10}}}}); b = ok(q, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "5"}})["feature"]; t = ok(q, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", b}, {"dx", "3"}})["feature"]; noErrors(q);
    json ph = ok(q, {{"cmd", "feature.handle"}, {"feature", b}}); NEAR(ph["origin"][0], 13, 1e-6);
    k = ok(q, {{"cmd", "sketch.begin"}, {"body", b}, {"face", faceAt(q, b, {0, 0, 1}, 5)}})["sketch"]; noErrors(q); NEAR(sk(q, k)["origin"][0], 13, 1e-6); ok(q, {{"cmd", "sketch.close"}});
    ok(q, {{"cmd", "feature.edit"}, {"feature", t}, {"dx", "-8"}, {"dz", "7"}}); noErrors(q); NEAR(sk(q, k)["origin"][0], 2, 1e-6); NEAR(sk(q, k)["origin"][2], 12, 1e-6);
    ok(q, {{"cmd", "feature.edit"}, {"feature", b}, {"length", "6"}}); noErrors(q); NEAR(sk(q, k)["origin"][2], 13, 1e-6);
    // A change of a different solid does not calculate the moved solid incorrectly.
    Session c; int one = ok(c, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "10"}, {"y", "10"}, {"z", "10"}, {"op", "new"}})["feature"], two = ok(c, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "10"}, {"z", "10"}, {"at", {50, 0, 0}}, {"op", "new"}})["feature"]; noErrors(c);
    int mv = ok(c, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", two}, {"rz", "90"}})["feature"]; noErrors(c); ok(c, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", two}, {"edges", {edgeAt(c, two, {45, 10, 5})}}, {"radius", "2"}}); noErrors(c); c.state();
    const double part = vol(c, two); auto corners = [&] { CHECK(!edgeAt(c, two, {45, 10, 5})); CHECK(edgeAt(c, two, {55, 10, 5})); NEAR(vol(c, two), part, 1e-6); };
    for (auto* l : {"12", "14"}) { ok(c, {{"cmd", "feature.edit"}, {"feature", one}, {"x", l}}); noErrors(c); c.state(); corners(); }
    ok(c, {{"cmd", "feature.edit"}, {"feature", mv}, {"rz", "180"}}); noErrors(c); CHECK(!edgeAt(c, two, {40, -5, 5})); CHECK(edgeAt(c, two, {60, 5, 5})); NEAR(vol(c, two), part, 1e-6);
}
static void faceCornersTest() {
    Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "60"}, {"y", "40"}, {"z", "5"}, {"op", "new"}})["feature"]; noErrors(s);
    auto top = [&](int body) { for (int f = 1; f < 40; ++f) { const json i = s.exec({{"cmd", "face_info"}, {"body", body}, {"face", f}}); if (i.value("planar", false) && i["normal"][2] > 0.9) return f; } return 0; };
    auto is = [&](int body, size_t n, double most) {
        const json r = ok(s, {{"cmd", "face_corners"}, {"body", body}, {"face", top(body)}}); CHECK(r["corners"].size() == n); NEAR(r["most"], most, 1e-6);
        for (auto& c : r["corners"]) for (int k : {0, 1}) { NEAR(std::hypot(c["in"][k][0].get<double>(), c["in"][k][1].get<double>()), 1, 1e-9); CHECK(c["edges"][k] > 0); }
        return r; };
    json r = is(b, 4, 20);
    for (auto& c : r["corners"]) { NEAR(std::abs(c["at"][0].get<double>()), 30, 1e-6); NEAR(std::abs(c["at"][1].get<double>()), 20, 1e-6);   // The directions go to the center.
        CHECK(c["at"][0].get<double>() * (c["in"][0][0].get<double>() + c["in"][1][0].get<double>()) < 0); CHECK(c["at"][1].get<double>() * (c["in"][0][1].get<double>() + c["in"][1][1].get<double>()) < 0); }
    std::vector<int> up; for (int e = 1; e <= 12; ++e) { const json i = ok(s, {{"cmd", "edge_info"}, {"body", b}, {"edge", e}}); if (std::abs(i["length"].get<double>() - 5) < 1e-6) up.push_back(e); }
    ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", b}, {"edges", up}, {"radius", "6"}}); noErrors(s); is(b, 4, 20);   // The corners stay where the lines cross.
    ok(s, {{"cmd", "new"}}); ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}});   // An L shape: 5 of the 6 corners are outside.
    const double l[][2] = {{0, 0}, {40, 0}, {40, 20}, {20, 20}, {20, 50}, {0, 50}}; for (int i = 0; i < 6; ++i) ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{l[i][0], l[i][1]}, {l[(i + 1) % 6][0], l[(i + 1) % 6][1]}}}});
    const int k = s.state()["active_sketch"]; ok(s, {{"cmd", "sketch.close"}}); const int p = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "5"}, {"op", "new"}})["feature"]; noErrors(s); is(p, 5, 10);
    ok(s, {{"cmd", "new"}}); const int q = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "15"}, {"height", "5"}, {"op", "new"}})["feature"]; noErrors(s);
    r = is(q, 0, 0); CHECK(r["centers"].size() == 1); NEAR(r["round"]["radius"], 15, 1e-9); CHECK(r["round"]["edge"] > 0);
    for (int f = 1; f < 4; ++f) if (ok(s, {{"cmd", "face_info"}, {"body", q}, {"face", f}})["kind"] == "cylinder") CHECK(!s.exec({{"cmd", "face_corners"}, {"body", q}, {"face", f}})["ok"].get<bool>());
}
static void mixedFeatures() {   // Faults that core_mix found (#399, #400, #404). Each text is one command.
    auto run = [&](std::initializer_list<const char*> all) {
        Session s; std::string last; auto use = [&](const json& c) { const json q = s.exec(c); last = q.value("error", std::string()); auto r = s.wait(); const int id = q.value("feature", 0); if (auto e = r->errors.find(id); id && e != r->errors.end()) last = e->second; };
        for (const char* c : all) use(json::parse(c));
        for (auto& [i, b] : s.wait()->bodies) { CHECK(BRepCheck_Analyzer(b.shape).IsValid()); CHECK(exactVolume(b.shape) > 0); }
        return last;
    };
    // A wrapped shape with slanted lines is not a thread.
    CHECK(run({R"({"cmd":"feature.add","type":"cylinder","op":"new","radius":"15","height":"30"})", R"({"cmd":"sketch.begin","body":1,"face":1})", R"({"cmd":"sketch.add","kind":"polygon","points":[[0,0],[5,1]],"sides":5})", R"({"cmd":"sketch.close"})",
        R"({"cmd":"feature.add","type":"wrap","body":1,"faces":[1],"sketch":2,"height":"1","op":"add"})", R"({"cmd":"feature.add","type":"remove_faces","body":1,"faces":[3]})"}).find("thread") == std::string::npos);
    // A draft must not turn the solid inside out.
    CHECK(run({R"({"cmd":"sketch.begin","plane":"XY"})", R"({"cmd":"sketch.add","kind":"polygon","points":[[0,0],[15.94,10.1]],"radius":"8.12","sides":4})", R"({"cmd":"sketch.close"})", R"({"cmd":"feature.add","type":"pad","op":"new","sketch":1,"length":"25","taper":"4.88"})",
        R"({"cmd":"feature.add","type":"box","op":"new","at":[4,0,0],"x":"39.2","y":"36.2","z":"23"})", R"({"cmd":"feature.add","type":"polar","body":2,"source":3,"plane":"YZ","count":"3","angle":"360"})", R"({"cmd":"feature.add","type":"shell","body":2,"faces":[4],"thickness":"2.14"})",
        R"({"cmd":"feature.add","type":"draft","body":2,"faces":[11],"neutral_face":6,"angle":"2.08"})"}).find("draft") != std::string::npos);
    // The gap around a ring on a cylinder uses triangles. Their solid must be valid.
    CHECK(run({R"({"cmd":"feature.add","type":"cylinder","op":"new","radius":"10.6","height":"26.5"})", R"({"cmd":"sketch.begin","body":1,"face":1})", R"({"cmd":"sketch.add","kind":"circle","points":[[-0.68,-0.96]],"radius":"2.69"})", R"({"cmd":"sketch.add","kind":"circle","points":[[-0.68,-0.96]],"radius":"1.34"})", R"({"cmd":"sketch.close"})",
        R"({"cmd":"feature.add","type":"wrap","body":1,"faces":[1],"sketch":2,"height":"1.85","op":"add"})", R"({"cmd":"feature.add","type":"cylinder","op":"new","at":[17,0,0],"radius":"18.8","height":"29.5"})", R"({"cmd":"feature.add","type":"boolean","op":"cut","body":4,"body2":1,"clearance":"0.2"})"}) == "");
}
static void facesAfterTwoChanges() {   // All sizes change, and an early fillet goes away in the same step. The later features must find their face and edge. core_change does this with random parts.
    Session s; ok(s, {{"cmd", "group.begin"}}); for (auto [k, x] : {std::pair{"w", "40"}, {"d", "30"}, {"h", "10"}, {"b", "5"}}) setVar(s, k, x); ok(s, {{"cmd", "group.end"}});
    const int box = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"op", "new"}, {"x", "w"}, {"y", "d"}, {"z", "h"}, {"at", {0, 0, 0}}})["feature"];
    auto edgeAt = [&](auto fits) { const TopoDS_Shape q = s.wait()->bodies.at(box).shape; for (int i = 1; i < 200; ++i) try { if (fits(edgeSig(q, i))) return i; } catch (const KernelError&) {} return 0; };
    const int early = ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", box}, {"edges", {edgeAt([](const EdgeSig& e) { return e.mid.x > 19 && e.mid.y > 14 && std::fabs(e.mid.z - 5) < 1e-6; })}}, {"radius", "4"}})["feature"];
    int face = 0; for (int i = 1; i < 8 && !face; ++i) if (faceInfo(s.wait()->bodies.at(box).shape, i).normal.z > 0.9) face = i;
    const int k = ok(s, {{"cmd", "sketch.begin"}, {"body", box}, {"face", face}})["sketch"]; const int c = ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}}}, {"radius", 5}})["ids"][0];
    ok(s, {{"cmd", "sketch.constrain"}, {"type", "radius"}, {"a", {{"geo", c}, {"pos", 0}}}, {"expr", "b"}}); ok(s, {{"cmd", "sketch.close"}});
    ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"body", box}, {"length", "3"}, {"op", "add"}});
    ok(s, {{"cmd", "feature.add"}, {"type", "chamfer"}, {"body", box}, {"edges", {edgeAt([](const EdgeSig& e) { return std::fabs(e.mid.z - 13) < 1e-6 && e.radius > 4; })}}, {"radius", "1"}}); noErrors(s);
    auto want = [](double w, double d, double h, double b, bool round) { return w * d * h + M_PI * b * b * 3 - M_PI * (b - 1. / 3) - (round ? (4 - M_PI) * 4 * h : 0); }; CHECK(std::fabs(vol(s) - want(40, 30, 10, 5, true)) < 0.01);
    ok(s, {{"cmd", "group.begin"}}); ok(s, {{"cmd", "feature.suppress"}, {"feature", early}, {"on", true}}); for (auto [n, x] : {std::pair{"w", "52"}, {"d", "41"}, {"h", "17"}, {"b", "7"}}) setVar(s, n, x); ok(s, {{"cmd", "group.end"}});
    noErrors(s); CHECK(std::fabs(vol(s) - want(52, 41, 17, 7, false)) < 0.01);
    ok(s, {{"cmd", "feature.suppress"}, {"feature", early}, {"on", false}}); noErrors(s); CHECK(std::fabs(vol(s) - want(52, 41, 17, 7, true)) < 0.01);
    ok(s, {{"cmd", "undo"}}); ok(s, {{"cmd", "undo"}}); noErrors(s); CHECK(std::fabs(vol(s) - want(40, 30, 10, 5, true)) < 0.01);
}

extern const std::vector<Test> solidTests;
const std::vector<Test> solidTests = {   // One line for each test. This prevents git conflicts.
    {"output", output},
    {"following", following},
    {"quick", quick},
    {"change edges", changeEdges},
    {"direct edits", directEdits},
    {"largest sizes", largestSizes},
    {"face lines", faceLines},
    {"same edges", sameEdgesTest},
    {"print sides", printSidesTest},
    {"chamfer at a thread", threadChamferTest},
    {"rings", ringTest},
    {"two radii", twoRadiiTest},
    {"ball shell", ballShellTest},
    {"measurements", measuresTest},
    {"delete a solid", solidDeleteTest},
    {"thin shell", thinShell},
    {"gear shell", gearShell},
    {"curved shells", curvedShells},
    {"threaded shell", threadedShell},
    {"long edge", longEdge},
    {"place solids", placeSolids},
    {"split solids", splitSolids},
    {"scale solids", scaleSolids},
    {"examine fit", examineFit},
    {"thin walls", thinWalls},
    {"chamfer with two sizes", twoSizeChamfer},
    {"divided round faces", dividedFaceTest},
    {"chamfers at cones", coneChamferTest},
    {"top edge after a new height", movedTopTest},
    {"hole that touches a groove", touchingHoleTest},
    {"round face with a thread", dividedTubeTest},
    {"corners of a face", faceCornersTest},
    {"large radius", largeRadius},
    {"open pocket", openPocket},
    {"spline volume", splineVolume},
    {"exact sizes", exactSizes},
    {"edge groups", edgeGroups},
    {"move solid", moveSolid},
    {"mixed features", mixedFeatures},
    {"faces after two changes", facesAfterTwoChanges},
    {"patterned shell", patternedShell},
    {"tube openings", tubeOpenings},
    {"remove a shape", removeShape},
};
