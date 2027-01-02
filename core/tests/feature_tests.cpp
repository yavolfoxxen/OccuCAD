// SPDX-License-Identifier: LGPL-2.1-or-later
// Features that make or change a shape: pad, pocket, revolve, loft, sweep, walls, patterns, planes and wrapped shapes.
#include "core_tests.h"
static void parts() {
    Session s; ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "40"}});
    int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"];
    auto ids = ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{0, 0}, {37, 18}}}, {"refs", {{{"geo", -1}, {"pos", 1}, {"kind", 1}}, nullptr}}})["ids"];
    ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", {{"geo", ids[0]}, {"pos", 0}}}, {"expr", "w"}});
    ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", {{"geo", ids[1]}, {"pos", 0}}}, {"expr", "w/2"}});
    CHECK(sk(s, k)["dof"] == 0);
    int pad = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "10"}})["feature"];
    NEAR(vol(s), 8000, 1e-6); noErrors(s);
    int top = faceAt(s, pad, {0, 0, 1}, 10); CHECK(top);
    int k2 = ok(s, {{"cmd", "sketch.begin"}, {"body", pad}, {"face", top}})["sketch"];
    NEAR(sk(s, k2)["origin"][2], 10, 1e-9);
    ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}}}, {"radius", "4"}});
    int hole = ok(s, {{"cmd", "feature.add"}, {"type", "pocket"}, {"sketch", k2}, {"through", true}})["feature"];
    NEAR(vol(s), 8000 - PI * 16 * 10, 1e-3); noErrors(s);
    ok(s, {{"cmd", "feature.edit"}, {"feature", pad}, {"length", "25"}}); NEAR(sk(s, k2)["origin"][2], 25, 1e-9); NEAR(vol(s), 20000 - PI * 16 * 25, 1e-3);
    ok(s, {{"cmd", "feature.edit"}, {"feature", hole}, {"through", false}, {"length", "5"}}); NEAR(vol(s), 20000 - PI * 16 * 5, 1e-3);
    ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "60"}}); NEAR(vol(s), 60 * 30 * 25 - PI * 16 * 5, 1e-3);
    ok(s, {{"cmd", "undo"}}); NEAR(vol(s), 20000 - PI * 16 * 5, 1e-3); ok(s, {{"cmd", "redo"}}); NEAR(vol(s), 45000 - PI * 80, 1e-3);
    ok(s, {{"cmd", "var.rename"}, {"name", "w"}, {"new_name", "width"}}); NEAR(vol(s), 45000 - PI * 80, 1e-3); CHECK(s.state()["sketches"][std::to_string(k)]["constraints"].dump().find("width/2") != std::string::npos);
    err(s, {{"cmd", "var.delete"}, {"name", "width"}}); CHECK(s.state()["variables"].size() == 1); err(s, {{"cmd", "feature.delete"}, {"feature", pad}});
    err(s, {{"cmd", "feature.edit"}, {"feature", pad}, {"length", "nope"}}); NEAR(vol(s), 45000 - PI * 80, 1e-3);
    ok(s, {{"cmd", "save"}, {"path", "t.vrcad"}}); Session b; ok(b, {{"cmd", "load"}, {"path", "t.vrcad"}}); NEAR(vol(b), 45000 - PI * 80, 1e-3);
    ok(s, {{"cmd", "export_stl"}, {"path", "t.stl"}});
#ifdef VRCAD_STEP
    ok(s, {{"cmd", "export_step"}, {"path", "t.step"}}); { std::FILE* f = std::fopen("t.step", "rb"); CHECK(f); if (f) { char b[14] = {}; CHECK(std::fread(b, 1, 13, f) == 13); CHECK(std::string(b) == "ISO-10303-21;"); std::fclose(f); } }
#endif
    ok(s, {{"cmd", "feature.delete"}, {"feature", pad}, {"with_dependents", true}}); CHECK(s.wait()->bodies.empty());
}
static void solids() {
    {   Session s; int k = profile(s, "XZ", {{"kind", "circle"}, {"points", {{20, 0}, {25, 0}}}}); ok(s, {{"cmd", "feature.add"}, {"type", "revolve"}, {"sketch", k}, {"axis", -2}, {"angle", "360"}}); NEAR(vol(s), 2 * PI * PI * 20 * 25, 0.01); noErrors(s); }
    {   Session s; int k = profile(s, "XY", {{"kind", "circle"}, {"points", {{0, 0}, {3, 0}}}}); ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}, {2, 0}}}});
        int p = profile(s, "XZ", {{"kind", "line"}, {"points", {{0, 0}, {0, 30}}}}); ok(s, {{"cmd", "sketch.add"}, {"kind", "arc_center"}, {"points", {{20, 30}, {20, 50}, {0, 30}}}});
        ok(s, {{"cmd", "feature.add"}, {"type", "sweep"}, {"sketch", k}, {"path", p}}); NEAR(vol(s), PI * 5 * (30 + PI * 10), 0.5); noErrors(s); }
    {   Session s; int k = profile(s, "XY", {{"kind", "rect"}, {"points", {{-1, -1}, {1, 1}}}}); int p = profile(s, "XZ", {{"kind", "spline"}, {"points", {{0, 0}, {5, 20}, {0, 40}, {10, 60}}}}); ok(s, {{"cmd", "feature.add"}, {"type", "sweep"}, {"sketch", k}, {"path", p}}); double v = vol(s); if (!(v > 180 && v < 260)) std::printf("  v=%g\n", v); CHECK(v > 180 && v < 260); noErrors(s); }
    {   Session s; int k = profile(s, "XY", {{"kind", "rect"}, {"points", {{-1, -1}, {1, 1}}}}); int p = profile(s, "XZ", {{"kind", "line"}, {"points", {{0, 0}, {0, 20}}}}); ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{0, 20}, {20, 20}}}}); ok(s, {{"cmd", "feature.add"}, {"type", "sweep"}, {"sketch", k}, {"path", p}}); NEAR(vol(s), 160, 1); noErrors(s); }
    {   Session s; int k = profile(s, "XY", {{"kind", "rect"}, {"points", {{-1, -1}, {1, 1}}}}); s.exec({{"cmd", "feature.add"}, {"type", "sweep"}, {"sketch", k}, {"path", k}}); CHECK(!s.wait()->errors.empty()); }   // One sketch cannot be the shape and the path.
    {   Session s; int a = profile(s, "XY", {{"kind", "circle"}, {"points", {{0, 0}, {5, 0}}}}); int b = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}, {"offset", "10"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}, {10, 0}}}}); ok(s, {{"cmd", "feature.add"}, {"type", "loft"}, {"sketch", a}, {"sketch2", b}}); NEAR(vol(s), PI * 10 / 3 * (25 + 50 + 100), 1); noErrors(s); }
    {   Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "20"}})["feature"]; NEAR(vol(s), 8000, 1e-6);
        int c = ok(s, {{"cmd", "feature.add"}, {"type", "sphere"}, {"radius", "5"}, {"at", {0, 0, 20}}, {"op", "new"}})["feature"]; CHECK(s.wait()->bodies.size() == 2);
        ok(s, {{"cmd", "feature.add"}, {"type", "boolean"}, {"op", "cut"}, {"body", b}, {"body2", c}}); NEAR(vol(s), 8000 - 2.0 / 3 * PI * 125, 0.01); CHECK(s.wait()->bodies.size() == 1); noErrors(s);
        int e = 0; for (int i = 1; i <= 12; ++i) { auto g = edgeSig(s.wait()->bodies.at(b).shape, i); if (std::fabs(g.mid.z) < 1e-6 && std::fabs(g.length - 20) < 1e-6) e = i; } CHECK(e);
        int f = ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"edges", {e}}, {"radius", "2"}})["feature"]; NEAR(vol(s), 8000 - 2.0 / 3 * PI * 125 - (4 - PI) * 20, 0.01); noErrors(s);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"radius", "500"}}); CHECK(s.wait()->errors.count(f)); CHECK(!s.wait()->bodies.empty());
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"radius", "1"}}); noErrors(s);
        ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"x", "30"}}); noErrors(s); CHECK(vol(s) > 11000); }
    {   // A cone got a length of 10 km, and this calculation then needed 271 s. The result can be an error.
        Session s; ok(s, {{"cmd", "feature.add"}, {"type", "cone"}, {"radius", "10.16"}, {"radius2", "6.5"}, {"height", "13.645"}}); ok(s, {{"cmd", "feature.add"}, {"type", "sphere"}, {"radius", "19.772"}, {"op", "add"}, {"body", 1}, {"at", {-13.35, 6.69, -8.5}}});
        ok(s, {{"cmd", "feature.add"}, {"type", "cone"}, {"radius", "19.58"}, {"radius2", "8.52"}, {"height", "30.445"}, {"op", "add"}, {"body", 1}, {"at", {-7.59, 11.79, -9.19}}}); noErrors(s);
        const auto t = std::chrono::steady_clock::now(); ok(s, {{"cmd", "feature.add"}, {"type", "shell"}, {"body", 1}, {"faces", {4}}, {"thickness", "3"}}); s.wait(); CHECK(std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count() < 20); }
    {   Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "20"}})["feature"]; int t = faceAt(s, b, {0, 0, 1}, 20); ok(s, {{"cmd", "feature.add"}, {"type", "shell"}, {"faces", {t}}, {"thickness", "2"}}); NEAR(vol(s), 8000 - 16 * 16 * 18, 0.01); noErrors(s); }
    {   Session s; ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "30"}, {"height", "5"}}); int k = profile(s, "XY", {{"kind", "circle"}, {"points", {{20, 0}, {23, 0}}}}); int p = ok(s, {{"cmd", "feature.add"}, {"type", "pocket"}, {"sketch", k}, {"length", "5"}, {"reversed", true}})["feature"]; noErrors(s); NEAR(vol(s), PI * 5 * (900 - 9), 0.01);
        int q = ok(s, {{"cmd", "feature.add"}, {"type", "polar"}, {"source", p}, {"count", "6"}, {"angle", "360"}})["feature"]; NEAR(vol(s), PI * 5 * (900 - 54), 0.01); noErrors(s); ok(s, {{"cmd", "feature.edit"}, {"feature", q}, {"count", "8"}}); NEAR(vol(s), PI * 5 * (900 - 72), 0.01); CHECK(s.wait()->cached >= 3); }
    {   Session s; int a = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "10"}, {"y", "10"}, {"z", "10"}, {"at", {5, 0, 0}}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "mirror"}, {"source", 0}, {"plane", "YZ"}}); NEAR(vol(s), 2000, 1e-6); ok(s, {{"cmd", "feature.add"}, {"type", "linear"}, {"source", a}, {"axis", "Y"}, {"count", "3"}, {"step", "20"}}); NEAR(vol(s), 4000, 1e-6); noErrors(s); }
    {   Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{0, 0}, {10, 0}}}}); int p = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "5"}})["feature"]; auto r = s.wait(); CHECK(r->errors.count(p)); std::printf("  open sketch: %s\n", r->errors.count(p) ? r->errors.at(p).c_str() : "-"); }
    {   Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; for (double r : {30., 20., 10.}) ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}}}, {"radius", r}}); ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "1"}, {"symmetric", true}}); NEAR(vol(s), PI * (900 - 400 + 100), 0.01); noErrors(s); }
}
static void upTo() {   // Pad and pocket up to a face.
    Session s; ok(s, {{"cmd", "var.set"}, {"name", "h"}, {"expr", "30"}});
    int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "h"}})["feature"];
    int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{20, 0}, {30, 10}}}});
    int p = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"to_body", b}, {"to_face", faceAt(s, b, {0, 0, 1}, 30)}, {"op", "new"}})["feature"];
    auto v = [&](int id) { return volume(s.wait()->bodies.at(id).shape); };
    NEAR(v(p), 3000, 1e-6); noErrors(s); CHECK(s.state()["features"][2]["to_face"] == true); CHECK(!s.state()["features"][2].contains("to_sig"));
    ok(s, {{"cmd", "var.set"}, {"name", "h"}, {"expr", "50"}}); NEAR(v(p), 5000, 1e-6); noErrors(s);
    ok(s, {{"cmd", "save"}, {"path", "u.vrcad"}}); { Session z; ok(z, {{"cmd", "load"}, {"path", "u.vrcad"}}); NEAR(volume(z.wait()->bodies.at(p).shape), 5000, 1e-6); }
    ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"length", "7"}}); NEAR(v(p), 700, 1e-6); CHECK(!s.state()["features"][2].contains("to_face"));
    ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"to_body", b}, {"to_face", faceAt(s, b, {0, 0, 1}, 50)}}); NEAR(v(p), 5000, 1e-6); noErrors(s);
    err(s, {{"cmd", "feature.delete"}, {"feature", b}}); err(s, {{"cmd", "feature.move"}, {"feature", p}, {"before", b}});
    CHECK(err(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"to_body", b}, {"to_face", 99}}).size() > 0);
    int side = faceAt(s, b, {1, 0, 0}, 10); CHECK(side); ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"to_body", b}, {"to_face", side}}); CHECK(s.wait()->errors.count(p));
    {   // An inclined face cuts the end of a pad.
        Session z; int w = ok(z, {{"cmd", "sketch.begin"}, {"plane", "XZ"}})["sketch"]; double P[4][2] = {{0, 0}, {40, 0}, {40, 10}, {0, 30}};
        for (int i = 0; i < 4; ++i) ok(z, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{P[i][0], P[i][1]}, {P[(i + 1) % 4][0], P[(i + 1) % 4][1]}}}});
        int wedge = ok(z, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", w}, {"length", "20"}, {"symmetric", true}})["feature"]; NEAR(vol(z), 16000, 1e-6); noErrors(z);
        int top = 0; for (int i = 1; i <= 6; ++i) { auto f = faceInfo(z.wait()->bodies.at(wedge).shape, i); if (f.normal.z > 0.5 && f.normal.z < 0.99) top = i; } CHECK(top);
        int q = ok(z, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; ok(z, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{20, 40}}}, {"radius", "5"}});
        int r = ok(z, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", q}, {"to_body", wedge}, {"to_face", top}, {"op", "new"}})["feature"]; noErrors(z); NEAR(volume(z.wait()->bodies.at(r).shape), PI * 25 * 20, 1e-3);
        int q2 = ok(z, {{"cmd", "sketch.begin"}, {"plane", "XY"}, {"offset", "50"}})["sketch"]; ok(z, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{20, 80}}}, {"radius", "5"}});   // The plane is below the sketch.
        int r2 = ok(z, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", q2}, {"to_body", wedge}, {"to_face", top}, {"op", "new"}})["feature"]; noErrors(z); NEAR(volume(z.wait()->bodies.at(r2).shape), PI * 25 * 30, 1e-3); }
    {   Session z; int a = ok(z, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "20"}})["feature"]; int o = ok(z, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "5"}, {"at", {40, 0, 0}}, {"op", "new"}})["feature"];
        int q = ok(z, {{"cmd", "sketch.begin"}, {"body", a}, {"face", faceAt(z, a, {0, 0, 1}, 20)}})["sketch"]; ok(z, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}}}, {"radius", "3"}});
        int c = ok(z, {{"cmd", "feature.add"}, {"type", "pocket"}, {"sketch", q}, {"body", a}, {"to_body", o}, {"to_face", faceAt(z, o, {0, 0, 1}, 5)}})["feature"]; noErrors(z); NEAR(volume(z.wait()->bodies.at(a).shape), 8000 - PI * 9 * 15, 1e-3);
        ok(z, {{"cmd", "feature.edit"}, {"feature", c}, {"through", true}}); noErrors(z); NEAR(volume(z.wait()->bodies.at(a).shape), 8000 - PI * 9 * 20, 1e-3); }
}
static void selectSolid() {   // A feature without "body" must use the solid of its sketch.
    auto box = [](Session& s, double x, double z, const char* op) { return (int)ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "10"}, {"at", {x, 0, z}}, {"op", op}})["feature"]; };
    auto circle = [](Session& s, json begin, double x, const char* r) { begin["cmd"] = "sketch.begin"; int k = ok(s, begin)["sketch"]; s.wait(); ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{x, 0}}}, {"radius", r}}); return k; };
    auto feature = [](Session& s, int id) { json r; const json z = s.state(); for (auto& f : z["features"]) if (f["id"] == id) r = f; return r; };
    {   // The solid of the face, not the last solid
        Session s; int a = box(s, 0, 0, "new"), b = box(s, 50, 0, "new"); int k = circle(s, {{"body", a}, {"face", faceAt(s, a, {0, 0, 1}, 10)}}, 0, "3");
        int p = ok(s, {{"cmd", "feature.add"}, {"type", "pocket"}, {"sketch", k}, {"length", "4"}})["feature"]; NEAR(vol(s, a), 4000 - PI * 36, 1e-3); NEAR(vol(s, b), 4000, 1e-6); noErrors(s); CHECK(feature(s, p)["body"] == a); CHECK(!feature(s, p).contains("auto_body"));
        ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"reversed", true}}); CHECK(s.wait()->errors.count(p)); NEAR(vol(s, a), 4000, 1e-6);
    }
    {   // A move in the history does not change the solid of a feature.
        Session s; int a = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "10"}, {"y", "10"}, {"z", "10"}})["feature"];
        int c = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "2"}, {"height", "50"}, {"at", {0, 0, -10}}, {"op", "cut"}})["feature"]; NEAR(vol(s, a), 1000 - 40 * PI, 1e-3); CHECK(feature(s, c)["body"] == a);
        int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "5"}, {"y", "5"}, {"z", "5"}, {"at", {50, 0, 0}}, {"op", "new"}})["feature"]; s.wait();
        ok(s, {{"cmd", "feature.move"}, {"feature", b}, {"before", c}}); NEAR(vol(s, a), 1000 - 40 * PI, 1e-3); NEAR(vol(s, b), 125, 1e-6); noErrors(s);
    }
    {   // A base plane: the solid that the shape touches
        Session s; int a = box(s, 0, 0, "new"), b = box(s, 50, 0, "new"), c = box(s, 0, 30, "new"); int k = circle(s, {{"plane", "XY"}, {"offset", "10"}}, 0, "3");
        int p = ok(s, {{"cmd", "feature.add"}, {"type", "pocket"}, {"sketch", k}, {"length", "4"}})["feature"]; NEAR(vol(s, a), 4000 - PI * 36, 1e-3); noErrors(s);
        ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"through", true}, {"symmetric", true}}); NEAR(vol(s, a), 4000 - PI * 90, 1e-3); NEAR(vol(s, c), 4000, 1e-6); noErrors(s);   // Now the shape touches two solids. The first selection stays.
        int q = ok(s, {{"cmd", "feature.add"}, {"type", "pocket"}, {"sketch", k}, {"through", true}, {"symmetric", true}})["feature"]; (void)q; NEAR(vol(s, c), 4000 - PI * 90, 1e-3);   // There is no more material in the first solid.
        int k2 = circle(s, {{"plane", "XY"}}, 6, "2"); int h = ok(s, {{"cmd", "feature.add"}, {"type", "pocket"}, {"sketch", k2}, {"through", true}, {"symmetric", true}})["feature"]; auto r = s.wait(); CHECK(r->errors.count(h) && r->errors.at(h).find("more than one") != std::string::npos);
        ok(s, {{"cmd", "feature.edit"}, {"feature", h}, {"body", c}}); noErrors(s); NEAR(vol(s, c), 4000 - PI * 130, 1e-3);
        int k3 = circle(s, {{"plane", "XY"}, {"offset", "10"}}, 50, "3"); ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k3}, {"length", "5"}}); NEAR(vol(s, b), 4000 + PI * 45, 1e-3); noErrors(s);
        int far = circle(s, {{"plane", "XY"}}, 200, "3"); int m = ok(s, {{"cmd", "feature.add"}, {"type", "hole"}, {"sketch", far}, {"diameter", "4"}, {"through", true}})["feature"]; CHECK(s.wait()->errors.count(m));
        ok(s, {{"cmd", "feature.delete"}, {"feature", m}}); ok(s, {{"cmd", "save"}, {"path", "sel.vrcad"}}); Session z; ok(z, {{"cmd", "load"}, {"path", "sel.vrcad"}}); for (int i : {a, b, c}) NEAR(vol(z, i), vol(s, i), 1e-6); noErrors(z);
    }
}
static void along() {   // A pattern along a path
    auto path = [](Session& s, std::vector<json> add, const char* plane = "XY") { int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", plane}})["sketch"]; for (auto& a : add) { a["cmd"] = "sketch.add"; ok(s, a); } return k; };
    auto line = [](std::vector<std::vector<double>> p) { return json{{"kind", "line"}, {"points", p}}; };
    auto box = [](Session& s, double x, double y, double lx = 2, double ly = 1) { return (int)ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", lx}, {"y", ly}, {"z", "1"}, {"at", {x + lx / 2, y + ly / 2, 0}}})["feature"]; };
    auto inside = [](Session& s, double x, double y) { auto r = s.wait(); for (auto& [i, b] : r->bodies) { BRepClass3d_SolidClassifier c; for (TopExp_Explorer e(b.shape, TopAbs_SOLID); e.More(); e.Next()) { c.Load(e.Current()); c.Perform(gp_Pnt(x, y, 0.5), 1e-6); if (c.State() == TopAbs_IN) return true; } } return false; };
    auto add = [](Session& s, int src, int k, json more) { json c = {{"cmd", "feature.add"}, {"type", "path_pattern"}, {"source", src}, {"path", k}}; c.update(more); return (int)ok(s, c)["feature"]; };
    auto error = [](Session& s, int f) { auto r = s.wait(); auto it = r->errors.find(f); return it == r->errors.end() ? std::string() : it->second; };
    {   // A line. The copies divide the full path, or they use the step.
        Session s; int b = box(s, 0, 0), k = path(s, {line({{0, 0}, {40, 0}})}); int f = add(s, b, k, {{"count", "5"}});
        NEAR(vol(s), 10, 1e-6); noErrors(s); for (double x : {1.0, 11.0, 21.0, 31.0, 41.0}) CHECK(inside(s, x, 0.3)); CHECK(!inside(s, 6, 0.3));
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"step", "5"}}); NEAR(vol(s), 10, 1e-6); CHECK(inside(s, 6, 0.3) && inside(s, 21, 0.3) && !inside(s, 26, 0.3));
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"step", "11"}}); CHECK(error(s, f) == "The path is too short for this count and step");
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"step", ""}}); noErrors(s); CHECK(inside(s, 41, 0.3));
        ok(s, {{"cmd", "save"}, {"path", "along.vrcad"}}); Session z; ok(z, {{"cmd", "load"}, {"path", "along.vrcad"}}); NEAR(vol(z), 10, 1e-6); noErrors(z);
        CHECK(!s.exec({{"cmd", "feature.delete"}, {"feature", k}})["ok"].get<bool>());   // The pattern uses the path.
    }
    for (bool far : {false, true}) {   // A corner: the copies turn, or they keep their direction. The path can have the opposite direction.
        Session s; int b = box(s, 0, 0, 2, 0.5), k = path(s, far ? std::vector<json>{line({{20, 20}, {20, 0}}), line({{20, 0}, {0, 0}})} : std::vector<json>{line({{0, 0}, {20, 0}}), line({{20, 0}, {20, 20}})});
        int f = add(s, b, k, {{"count", "4"}, {"step", "12"}}); NEAR(vol(s), 4, 1e-6); noErrors(s);
        CHECK(inside(s, 13.5, 0.2) && inside(s, 19.8, 5.5) && inside(s, 19.8, 17.5)); CHECK(!inside(s, 21.5, 4.2));
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"keep_direction", true}}); NEAR(vol(s), 4, 1e-6); CHECK(inside(s, 21.5, 4.2) && !inside(s, 19.8, 5.5));
    }
    {   // A circle is the same as a round pattern, for a start at each angle.
        for (double a : {0.0, 1.0, 2.5, 4.0}) {
            Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "1"}, {"height", "1"}, {"at", {20 * std::cos(a), 20 * std::sin(a), 0}}})["feature"], k = path(s, {{{"kind", "circle"}, {"points", {{0, 0}}}, {"radius", "20"}}});
            int f = add(s, b, k, {{"count", "7"}}); NEAR(vol(s), 7 * PI, 1e-3); noErrors(s);
            for (int i = 0; i < 7; ++i) CHECK(inside(s, 20 * std::cos(a + i * 2 * PI / 7), 20 * std::sin(a + i * 2 * PI / 7)));
            ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"count", "3"}, {"step", "5"}}); CHECK(inside(s, 20 * std::cos(a + 0.5), 20 * std::sin(a + 0.5))); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"reversed", true}}); CHECK(inside(s, 20 * std::cos(a - 0.5), 20 * std::sin(a - 0.5)));
        }
    }
    {   // A rectangle: one copy in each corner, and holes in a plate
        Session s; int p = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "60"}, {"y", "60"}, {"z", "1"}, {"at", {20, 20, 0}}})["feature"];
        int h = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "2"}, {"height", "1"}, {"at", {0, 0, 0}}, {"op", "cut"}, {"body", p}})["feature"], k = path(s, {{{"kind", "rect"}, {"points", {{0, 0}, {40, 40}}}}});
        add(s, h, k, {{"count", "4"}}); NEAR(vol(s), 3600 - 16 * PI, 1e-3); noErrors(s); for (double x : {0.0, 40.0}) for (double y : {0.0, 40.0}) CHECK(!inside(s, x, y));
    }
    {   // A spline: all copies are on the curve, with equal distances along it.
        Session s; int b = box(s, 0, 0, 1, 0.5), k = path(s, {{{"kind", "spline"}, {"points", {{0, 0}, {20, 15}, {40, -5}, {60, 10}}}}}); int f = add(s, b, k, {{"count", "8"}}); NEAR(vol(s), 4, 1e-4); noErrors(s);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"reversed", true}}); NEAR(vol(s), 4, 1e-4); noErrors(s);
        int two = path(s, {line({{0, 0}, {5, 0}}), line({{10, 0}, {20, 0}})}); ok(s, {{"cmd", "feature.move"}, {"feature", two}, {"before", f}});
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"path", two}}); CHECK(error(s, f) == "The path must be one connected line");
    }
    {   // The start on a closed path must not use the triangles of the display. They are not there after a load (#314).
        Session s; const int q = path(s, {{{"kind", "circle"}, {"points", {{-36.75, -79.75}}}, {"radius", "31.87"}}}); ok(s, {{"cmd", "sketch.close"}});
        ok(s, {{"cmd", "feature.add"}, {"type", "revolve"}, {"sketch", q}, {"axis", -2}, {"angle", "360"}}); ok(s, {{"cmd", "feature.add"}, {"type", "polar"}, {"source", 0}, {"count", "3"}, {"angle", "360"}, {"axis", "Z"}}); noErrors(s); int k = path(s, {{{"kind", "circle"}, {"points", {{-36.75, -79.75}}}, {"radius", "31.87"}}}); ok(s, {{"cmd", "sketch.close"}});
        int f = add(s, 0, k, {{"count", "3"}, {"op", "new"}, {"keep_direction", true}}); noErrors(s); ok(s, {{"cmd", "save"}, {"path", "along.vrcad"}}); Session z; ok(z, {{"cmd", "load"}, {"path", "along.vrcad"}}); noErrors(z);
        Vec3 c, d; exactVolume(s.wait()->bodies.at(f).shape, &c); exactVolume(z.wait()->bodies.at(f).shape, &d); NEAR(c.x, d.x, 1e-9); NEAR(c.y, d.y, 1e-9);
    }
}
static void cornersAndPlanes() {   // Copied corners, and sketch planes at an angle or through three points
    auto error = [](Session& s, int f) { auto r = s.wait(); auto it = r->errors.find(f); return it == r->errors.end() ? std::string() : it->second; };
    auto axes = [](Session& s, int k) { s.wait(); const json z = sk(s, k); return std::array<Vec3, 3>{Vec3{z["origin"][0], z["origin"][1], z["origin"][2]}, Vec3{z["xdir"][0], z["xdir"][1], z["xdir"][2]}, Vec3{z["normal"][0], z["normal"][1], z["normal"][2]}}; };
    auto is = [](Vec3 a, double x, double y, double z) { NEAR(a.x, x, 1e-9); NEAR(a.y, y, 1e-9); NEAR(a.z, z, 1e-9); };
    auto edgeAt = [](Session& s, int b, Vec3 m) { for (int e = 1; e <= 40; ++e) { json r = s.exec({{"cmd", "edge_info"}, {"body", b}, {"edge", e}}); if (r["ok"] != true) break; Vec3 q = edgeSig(s.wait()->bodies.at(b).shape, e).mid; if (std::hypot(q.x - m.x, q.y - m.y, q.z - m.z) < 1e-6) return e; } return 0; };
    const double h = std::sqrt(0.5);
    {   // A corner follows the solid. A circle on it makes a pad there.
        Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "10"}})["feature"]; s.wait();
        int k = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", faceAt(s, b, {0, 0, 1}, 10)}})["sketch"]; s.wait();
        json ids = ok(s, {{"cmd", "sketch.project"}, {"body", b}, {"corners", {{9.8, 9.9, 10}, {-10, 10, 0}}}})["ids"]; CHECK(ids.size() == 2);
        auto p = [&](int i) { const json z = sk(s, k); const json q = z["geos"][i]["points"][0]["p"]; auto a = axes(s, k); double u = q[0], v = q[1]; Vec3 y = {a[2].y * a[1].z - a[2].z * a[1].y, a[2].z * a[1].x - a[2].x * a[1].z, a[2].x * a[1].y - a[2].y * a[1].x}; return Vec3{a[0].x + u * a[1].x + v * y.x, a[0].y + u * a[1].y + v * y.y, a[0].z + u * a[1].z + v * y.z}; };
        is(p(0), 10, 10, 10); is(p(1), -10, 10, 10);
        ok(s, {{"cmd", "sketch.close"}}); ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"x", "40"}, {"y", "30"}}); s.wait(); s.state(); noErrors(s); is(p(0), 20, 15, 10); is(p(1), -20, 15, 10);
        ok(s, {{"cmd", "save"}, {"path", "co.vrcad"}}); { Session z; ok(z, {{"cmd", "load"}, {"path", "co.vrcad"}}); ok(z, {{"cmd", "feature.edit"}, {"feature", b}, {"x", "60"}}); noErrors(z); const json q = z.state()["features"]; CHECK(q.size() == 2); }
        int f = ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", b}, {"edges", {edgeAt(s, b, {20, 15, 5})}}, {"radius", "2"}})["feature"]; noErrors(s); ok(s, {{"cmd", "feature.move"}, {"feature", f}, {"before", k}}); CHECK(error(s, k) == "A copied corner is lost");
        CHECK(!s.exec({{"cmd", "feature.delete"}, {"feature", b}})["ok"].get<bool>());
    }
    {   // A sphere and a cylinder have no corners that the user sees.
        Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "5"}, {"height", "5"}})["feature"]; s.wait(); ok(s, {{"cmd", "sketch.begin"}}); s.wait();
        CHECK(s.exec({{"cmd", "sketch.project"}, {"body", b}, {"corners", {{5, 0, 0}}}})["error"] == "This solid has no corner");
    }
    {   // An angle around an axis of a base plane. A variable gives the angle.
        Session s; ok(s, {{"cmd", "var.set"}, {"name", "tilt"}, {"expr", "45"}}); int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}, {"angle", "tilt"}})["sketch"]; auto a = axes(s, k); is(a[1], 1, 0, 0); is(a[2], 0, -h, h);
        ok(s, {{"cmd", "var.set"}, {"name", "tilt"}, {"expr", "90"}}); a = axes(s, k); is(a[2], 0, -1, 0); ok(s, {{"cmd", "feature.edit"}, {"feature", k}, {"axis", "Y"}, {"offset", "5"}}); a = axes(s, k); is(a[2], 1, 0, 0); is(a[0], 5, 0, 0);
        CHECK(!s.exec({{"cmd", "sketch.begin"}, {"angle", "tilt +"}})["ok"].get<bool>());
    }
    {   // An angle around each top edge of a box. A positive angle lifts the plane from the material.
        for (Vec3 m : {Vec3{10, 0, 10}, Vec3{-10, 0, 10}, Vec3{0, 10, 10}, Vec3{0, -10, 10}}) {
            Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "10"}})["feature"]; s.wait();
            int k = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", faceAt(s, b, {0, 0, 1}, 10)}, {"edge", edgeAt(s, b, m)}, {"angle", "45"}})["sketch"]; auto a = axes(s, k); noErrors(s);
            is(a[2], h * m.x / 10, h * m.y / 10, h);                                                              // The normal turns to the outside.
            NEAR((a[0].x - m.x) * a[2].x + (a[0].y - m.y) * a[2].y + (a[0].z - m.z) * a[2].z, 0, 1e-9);           // The plane contains the edge.
            ok(s, {{"cmd", "sketch.close"}}); ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"x", "50"}, {"y", "50"}, {"z", "30"}}); a = axes(s, k); noErrors(s); is(a[2], h * m.x / 10, h * m.y / 10, h);
            NEAR((a[0].x - 2.5 * m.x) * a[2].x + (a[0].y - 2.5 * m.y) * a[2].y + (a[0].z - 30) * a[2].z, 0, 1e-9);
        }
        Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "10"}})["feature"]; s.wait();
        CHECK(!s.exec({{"cmd", "sketch.begin"}, {"body", b}, {"plane", "XY"}, {"edge", edgeAt(s, b, {10, 10, 5})}, {"angle", "45"}})["ok"].get<bool>());   // The edge is not parallel to the plane.
        int k = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"plane", "XY"}, {"edge", edgeAt(s, b, {10, 0, 10})}, {"angle", "0"}})["sketch"]; NEAR(axes(s, k)[0].z, 10, 1e-9);
    }
    {   // Three points in space, and three corners that the plane follows. Then cut the corner of the box.
        Session s; int k = ok(s, {{"cmd", "sketch.begin"}, {"points", {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}}})["sketch"]; auto a = axes(s, k); is(a[0], 1, 0, 0); is(a[2], std::sqrt(1.0 / 3), std::sqrt(1.0 / 3), std::sqrt(1.0 / 3));
        CHECK(!s.exec({{"cmd", "sketch.begin"}, {"points", {{0, 0, 0}, {1, 1, 1}, {2, 2, 2}}}})["ok"].get<bool>()); CHECK(!s.exec({{"cmd", "sketch.begin"}, {"points", {{0, 0, 0}, {1, 1, 1}}}})["ok"].get<bool>());
        Session z; int b = ok(z, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "20"}})["feature"]; z.wait();
        int q = ok(z, {{"cmd", "sketch.begin"}, {"body", b}, {"points", {{10, -10, 20}, {-10, 10, 20}, {10, 10, 0}}}})["sketch"]; noErrors(z);
        ok(z, {{"cmd", "sketch.project"}, {"body", b}, {"corners", {{10, -10, 20}, {-10, 10, 20}, {10, 10, 0}}}}); z.state();
        for (int i = 0; i < 3; ++i) { const json g = sk(z, q)["geos"]; ok(z, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {g[i]["points"][0]["p"], g[(i + 1) % 3]["points"][0]["p"]}}, {"refs", {{{"geo", g[i]["id"]}, {"pos", 1}}, {{"geo", g[(i + 1) % 3]["id"]}, {"pos", 1}}}}}); }
        CHECK(sk(z, q)["closed"] == true); a = axes(z, q); const bool out = a[2].z > 0;
        ok(z, {{"cmd", "feature.add"}, {"type", "pocket"}, {"sketch", q}, {"through", true}, {"reversed", out}}); noErrors(z); NEAR(vol(z), 8000 - 8000.0 / 6, 1e-2);
        ok(z, {{"cmd", "feature.edit"}, {"feature", b}, {"x", "30"}}); noErrors(z); NEAR(vol(z), 12000 - 12000.0 / 6, 1e-2);
        ok(z, {{"cmd", "save"}, {"path", "pl.vrcad"}}); Session y; ok(y, {{"cmd", "load"}, {"path", "pl.vrcad"}}); noErrors(y); NEAR(vol(y), 10000, 1e-2);
    }
}
static void drafts() {   // Tilted faces
    auto error = [](Session& s, int f) { auto r = s.wait(); auto it = r->errors.find(f); return it == r->errors.end() ? std::string() : it->second; };
    const double t = 10 * std::tan(5 * PI / 180), up = 10 * (400 + (20 - 2 * t) * (20 - 2 * t) + 20 * (20 - 2 * t)) / 3;   // A truncated pyramid
    auto sides = [](Session& s, int b, double h) { return json{faceAt(s, b, {1, 0, 0}, h), faceAt(s, b, {-1, 0, 0}, h), faceAt(s, b, {0, 1, 0}, h), faceAt(s, b, {0, -1, 0}, h)}; };
    Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "10"}})["feature"]; s.wait();
    int f = ok(s, {{"cmd", "feature.add"}, {"type", "draft"}, {"body", b}, {"faces", sides(s, b, 10)}, {"angle", "5"}})["feature"]; NEAR(vol(s), up, 1e-3); noErrors(s);
    ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"angle", "-5"}}); CHECK(vol(s) > 4000); noErrors(s); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"angle", "5"}});
    json q = ok(s, {{"cmd", "feature.show_before"}, {"feature", f}}); CHECK(q["faces"].size() == 4); int top = faceAt(s, b, {0, 0, 1}, 10), bottom = faceAt(s, b, {0, 0, -1}, 0);
    ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"neutral_face", top}}); NEAR(vol(s), up, 1e-3); noErrors(s); { Vec3 lo, hi; bounds(s.wait()->bodies.at(b).shape, lo, hi); auto r = s.wait(); FaceInfo i = faceInfo(r->bodies.at(b).shape, faceAt(s, b, {0, 0, 1}, 10)); (void)i; }
    q = ok(s, {{"cmd", "feature.show_before"}, {"feature", f}}); CHECK(q["neutral_face"] == top); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"faces", {bottom}}}); CHECK(error(s, f) == "This face is parallel to the face that does not change"); NEAR(vol(s), 4000, 1e-6);
    ok(s, {{"cmd", "undo"}}); ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"z", "20"}}); noErrors(s); const double u = 2 * t; NEAR(vol(s), 20 * (400 + (20 - 2 * u) * (20 - 2 * u) + 20 * (20 - 2 * u)) / 3, 1e-2);   // The draft follows a size change.
    ok(s, {{"cmd", "save"}, {"path", "dr.vrcad"}}); { Session z; ok(z, {{"cmd", "load"}, {"path", "dr.vrcad"}}); NEAR(vol(z), vol(s), 1e-6); noErrors(z); }
    for (const char* a : {"0", "75", "45"}) { ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"angle", a}}); CHECK(!error(s, f).empty()); NEAR(vol(s), 8000, 1e-3); }   // At 45 degrees, the faces meet before the end.
    CHECK(!s.exec({{"cmd", "feature.add"}, {"type", "draft"}, {"body", b}, {"angle", "5"}})["ok"].get<bool>());
    {   // A cylinder becomes a cone. A hole becomes narrower to the inside of the solid, because the draft removes the core of a mold.
        Session z; int c = ok(z, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "10"}, {"height", "10"}})["feature"]; z.wait(); int side = 0; for (int i = 1; i <= 3; ++i) if (!faceInfo(z.wait()->bodies.at(c).shape, i).planar) side = i;
        ok(z, {{"cmd", "feature.add"}, {"type", "draft"}, {"body", c}, {"faces", {side}}, {"angle", "5"}}); noErrors(z); NEAR(vol(z), PI * 10 * (100 + (10 - t) * (10 - t) + 10 * (10 - t)) / 3, 1e-2);
    }
}
static void newPlanes() {   // The middle plane, the plane on a round face, and the plane across a line (#241)
    auto error = [](Session& s, int f) { auto r = s.wait(); auto it = r->errors.find(f); return it == r->errors.end() ? std::string() : it->second; };
    auto is = [](const json& p, std::vector<double> o, std::vector<double> n, std::vector<double> x) { bool ok = true; for (int i : {0, 1, 2}) ok = ok && std::fabs(double(p["origin"][i]) - o[i]) < 1e-5 && std::fabs(double(p["normal"][i]) - n[i]) < 1e-6 && std::fabs(double(p["xdir"][i]) - x[i]) < 1e-6; if (!ok) std::printf("  plane %s\n", p.dump().c_str()); return ok; };
    auto now = [](Session& s, int k) { auto a = s.wait()->planes.at(k); auto v = [](const gp_XYZ& p) { return json{p.X(), p.Y(), p.Z()}; }; return json{{"origin", v(a.Location().XYZ())}, {"normal", v(a.Direction().XYZ())}, {"xdir", v(a.XDirection().XYZ())}}; };
    auto done = [](Session& s, json c) { c["cmd"] = "sketch.begin"; int k = ok(s, c)["sketch"]; ok(s, {{"cmd", "sketch.close"}}); s.wait(); return k; };
    auto see = [](Session& s, json c) { c["cmd"] = "sketch.preview_plane"; const std::string a = s.state().dump(); json r = ok(s, c); CHECK(s.state().dump() == a); return r; };
    auto bad = [](Session& s, json c) { c["cmd"] = "sketch.begin"; json r = s.exec(c); return r["ok"].get<bool>() ? std::string("ok") : r["error"].get<std::string>(); };
    const double q = std::sqrt(0.5);
    {   // The middle plane, a mirror and a split at it
        Session s; ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "40"}}); int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "w"}, {"y", "20"}, {"z", "10"}, {"at", {"w/2", 10, 0}}})["feature"]; s.wait();
        const int l = faceAt(s, b, {-1, 0, 0}, 0), h = faceAt(s, b, {1, 0, 0}, 40), t = faceAt(s, b, {0, 0, 1}, 10); json c = {{"body", b}, {"face", l}, {"face2", h}};
        CHECK(is(see(s, c), {20, 10, 5}, {-1, 0, 0}, {0, 1, 0})); int k = done(s, c); noErrors(s); CHECK(is(now(s, k), {20, 10, 5}, {-1, 0, 0}, {0, 1, 0}));
        CHECK(bad(s, {{"body", b}, {"face", l}, {"face2", t}}) == "The two faces of the middle plane must be flat and parallel");
        int pin = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "4"}, {"y", "4"}, {"z", "5"}, {"at", {5, 10, 10}}, {"op", "add"}, {"body", b}})["feature"]; s.wait();
        int m = ok(s, {{"cmd", "feature.add"}, {"type", "mirror"}, {"source", pin}, {"plane_body", b}, {"plane_face", faceAt(s, b, {-1, 0, 0}, 0)}, {"plane_face2", faceAt(s, b, {1, 0, 0}, 40)}})["feature"]; noErrors(s); NEAR(vol(s), 8160, 1e-6);
        ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "60"}}); noErrors(s); CHECK(is(now(s, k), {30, 10, 5}, {-1, 0, 0}, {0, 1, 0})); NEAR(vol(s), 12160, 1e-6);
        ok(s, {{"cmd", "feature.edit"}, {"feature", k}, {"offset", "5"}}); CHECK(is(now(s, k), {25, 10, 5}, {-1, 0, 0}, {0, 1, 0}));
        ok(s, {{"cmd", "save"}, {"path", "planes.vrcad"}}); { Session z; ok(z, {{"cmd", "load"}, {"path", "planes.vrcad"}}); noErrors(z); CHECK(is(now(z, k), {25, 10, 5}, {-1, 0, 0}, {0, 1, 0})); std::ifstream in("planes.vrcad"); CHECK(json::parse(in)["version"] == 7); }
        ok(s, {{"cmd", "feature.edit"}, {"feature", m}, {"plane", "YZ"}}); CHECK(s.state()["features"].back().contains("plane_face2") == false); ok(s, {{"cmd", "undo"}});
        ok(s, {{"cmd", "feature.add"}, {"type", "split"}, {"body", b}, {"plane_body", b}, {"plane_face", faceAt(s, b, {-1, 0, 0}, 0)}, {"plane_face2", faceAt(s, b, {1, 0, 0}, 60)}}); noErrors(s); { auto r = s.wait(); CHECK(r->bodies.size() == 2); for (auto& [i, y] : r->bodies) NEAR(volume(y.shape), 6080, 1e-6); }
    }
    {   // On a cylinder: outside, and in a hole. The plane follows the radius and a movement.
        Session s; ok(s, {{"cmd", "var.set"}, {"name", "r"}, {"expr", "10"}}); int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "r"}, {"height", "30"}, {"at", {5, 0, 0}}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"op", "cut"}, {"body", b}, {"radius", "3"}, {"height", "30"}, {"at", {5, 0, 0}}}); s.wait();
        auto side = [&](double r) { auto q = s.wait(); for (int i = 1; i < 9; ++i) { const EdgeSig e = faceSig(q->bodies.at(b).shape, i); if (faceInfo(q->bodies.at(b).shape, i).kind == "cylinder" && std::fabs(e.radius - r) < 1e-6) return i; } return 0; };
        const int f = side(10), hole = side(3); CHECK(f && hole); CHECK(is(see(s, {{"body", b}, {"face", f}}), {15, 0, 15}, {1, 0, 0}, {0, 1, 0}));
        json v = see(s, {{"body", b}, {"face", f}, {"at", {5, 10, 7}}}); CHECK(is(v, {5, 10, 7}, {0, 1, 0}, {-1, 0, 0})); CHECK(v["angle"] == "90"); CHECK(is(see(s, {{"body", b}, {"face", hole}, {"angle", "90"}}), {5, 3, 15}, {0, -1, 0}, {1, 0, 0}));
        int k = done(s, {{"body", b}, {"face", f}, {"at", {5, 10, 7}}, {"angle", "45"}}); CHECK(is(now(s, k), {5 + 10 * q, 10 * q, 7}, {q, q, 0}, {-q, q, 0}));
        ok(s, {{"cmd", "var.set"}, {"name", "r"}, {"expr", "12"}}); CHECK(is(now(s, k), {5 + 12 * q, 12 * q, 7}, {q, q, 0}, {-q, q, 0})); ok(s, {{"cmd", "feature.edit"}, {"feature", k}, {"angle", "180"}}); CHECK(is(now(s, k), {-7, 0, 7}, {-1, 0, 0}, {0, -1, 0}));
        // A hole across the cylinder, from this plane
        ok(s, {{"cmd", "sketch.open"}, {"sketch", k}}); ok(s, {{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {{0, 0}}}}); ok(s, {{"cmd", "sketch.close"}}); const double before = vol(s); ok(s, {{"cmd", "feature.add"}, {"type", "hole"}, {"sketch", k}, {"diameter", "2"}, {"length", "5"}}); noErrors(s); CHECK(before - vol(s) > 14 && before - vol(s) < 16);
        CHECK(is(see(s, {{"sketch", k}, {"plane", "XY"}}), {0, 0, 0}, {0, 0, 1}, {1, 0, 0}));
        // A moved and turned solid: the plane goes with it.
        int c = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"op", "new"}, {"radius", "4"}, {"height", "10"}, {"at", {100, 0, 0}}})["feature"]; int t = ok(s, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", c}, {"dx", "0"}})["feature"]; s.wait();
        int g = 0; for (int i = 1; i < 4; ++i) if (faceInfo(s.wait()->bodies.at(c).shape, i).kind == "cylinder") g = i; int w = done(s, {{"body", c}, {"face", g}}); CHECK(is(now(s, w), {104, 0, 5}, {1, 0, 0}, {0, 1, 0}));
        ok(s, {{"cmd", "feature.edit"}, {"feature", t}, {"rx", "90"}, {"dy", "7"}}); noErrors(s); CHECK(is(now(s, w), {104, 7, 5}, {1, 0, 0}, {0, 0, 1}));
        ok(s, {{"cmd", "feature.edit"}, {"feature", t}, {"rx", "0"}, {"rz", "90"}, {"dy", "0"}}); noErrors(s); CHECK(is(now(s, w), {100, 4, 5}, {0, 1, 0}, {-1, 0, 0}));
    }
    {   // On a cone, and on a cylinder that lies down
        Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "cone"}, {"radius", "10"}, {"radius2", "0"}, {"height", "10"}})["feature"]; s.wait(); int f = 0; for (int i = 1; i < 3; ++i) if (faceInfo(s.wait()->bodies.at(b).shape, i).kind == "cone") f = i;
        CHECK(is(see(s, {{"body", b}, {"face", f}, {"at", {5, 0, 5}}}), {5, 0, 5}, {q, 0, q}, {0, 1, 0})); CHECK(bad(s, {{"body", b}, {"face", f}, {"at", {0, 0, 10}}}) == "The cone has no side at this height");
        Session t; b = ok(t, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"plane", "YZ"}, {"radius", "5"}, {"height", "20"}})["feature"]; t.wait(); f = 0; for (int i = 1; i < 4; ++i) if (faceInfo(t.wait()->bodies.at(b).shape, i).kind == "cylinder") f = i;
        CHECK(is(see(t, {{"body", b}, {"face", f}, {"at", {10, 0, 5}}}), {10, 0, 5}, {0, 0, 1}, {1, 0, 0}));
        Session u; b = ok(u, {{"cmd", "feature.add"}, {"type", "sphere"}, {"radius", "5"}})["feature"]; u.wait(); CHECK(bad(u, {{"body", b}, {"face", 1}}) == "Select a cylinder, a round hole or a cone");
    }
    {   // Across an edge of a solid, and across a curve of a sketch
        Session s; ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "40"}}); int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "w"}, {"y", "20"}, {"z", "10"}, {"at", {"w/2", 10, 0}}})["feature"]; auto r = s.wait(); int e = 0;
        for (int i = 1; i <= 12; ++i) { const EdgeSig x = edgeSig(r->bodies.at(b).shape, i); if (std::fabs(x.mid.x - 20) + std::fabs(x.mid.y) + std::fabs(x.mid.z - 10) < 1e-6) e = i; } CHECK(e);
        json v = see(s, {{"body", b}, {"across", e}, {"at", {35, 0, 10}}}); CHECK(is(v, {40, 0, 10}, {-1, 0, 0}, {0, -1, 0})); int end = v["end"]; CHECK(is(see(s, {{"body", b}, {"across", e}, {"end", 3 - end}}), {0, 0, 10}, {1, 0, 0}, {0, 1, 0}));
        int k = done(s, {{"body", b}, {"across", e}, {"end", end}}); ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "90"}}); noErrors(s); CHECK(is(now(s, k), {90, 0, 10}, {-1, 0, 0}, {0, -1, 0})); CHECK(bad(s, {{"body", b}, {"across", 99}}) != "ok"); CHECK(bad(s, {{"body", b}, {"across", e}, {"end", 3}}) == "The end must be 1 or 2");
        int p = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XZ"}})["sketch"]; int l = ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{0, 0}, {0, 30}}}})["ids"][0]; int o = ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{50, 0}}}, {"radius", "5"}})["ids"][0]; int n = ok(s, {{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {{5, 5}}}})["ids"][0]; ok(s, {{"cmd", "sketch.close"}}); s.wait();
        const json z = now(s, p); int g = done(s, {{"across_sketch", p}, {"across", l}, {"at", {0, 0, 29}}}); json y = now(s, g); CHECK(is(y, {0, 0, 30}, {0, 0, -1}, {double(y["xdir"][0]), 0, 0})); CHECK(std::fabs(double(y["xdir"][0])) > 0.99);
        CHECK(std::fabs(double(see(s, {{"across_sketch", p}, {"across", o}})["normal"][2])) > 0.99); CHECK(bad(s, {{"across_sketch", p}, {"across", n}}) == "Select a line or a curve of the sketch"); CHECK(!s.exec({{"cmd", "feature.delete"}, {"feature", p}})["ok"].get<bool>());
        // A sweep from this plane, along the line
        ok(s, {{"cmd", "sketch.open"}, {"sketch", p}}); ok(s, {{"cmd", "sketch.delete"}, {"ids", {o, n}}}); ok(s, {{"cmd", "sketch.close"}}); ok(s, {{"cmd", "sketch.open"}, {"sketch", g}}); ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}}}, {"radius", "2"}}); ok(s, {{"cmd", "sketch.close"}});
        ok(s, {{"cmd", "feature.add"}, {"type", "sweep"}, {"op", "new"}, {"sketch", g}, {"path", p}}); noErrors(s); NEAR(vol(s), 120 * PI, 1e-2);
        // The other end. The line is gone: an error, and a different plane corrects it.
        ok(s, {{"cmd", "sketch.set_plane"}, {"sketch", g}, {"across_sketch", p}, {"across", l}, {"end", 1}}); noErrors(s); CHECK(is(now(s, g), {0, 0, 0}, {0, 0, 1}, {-double(y["xdir"][0]), 0, 0}));
        CHECK(s.exec({{"cmd", "sketch.set_plane"}, {"sketch", p}, {"across_sketch", g}, {"across", 1}})["error"] == "This plane is from a feature after the sketch. Move the sketch behind that feature in the history first");
        ok(s, {{"cmd", "sketch.open"}, {"sketch", p}}); ok(s, {{"cmd", "sketch.delete"}, {"ids", {l}}}); ok(s, {{"cmd", "sketch.close"}}); CHECK(error(s, g) == "The line of the sketch plane is lost"); ok(s, {{"cmd", "sketch.set_plane"}, {"sketch", g}, {"plane", "XY"}}); CHECK(error(s, g).empty());
    }
}
static void pointPattern() {   // One copy at each point of a sketch (#243)
    auto error = [](Session& s, int f) { auto r = s.wait(); auto it = r->errors.find(f); return it == r->errors.end() ? std::string() : it->second; };
    auto inside = [](Session& s, double x, double y, double z) { auto r = s.wait(); for (auto& [i, b] : r->bodies) for (TopExp_Explorer e(b.shape, TopAbs_SOLID); e.More(); e.Next()) { BRepClass3d_SolidClassifier c(e.Current(), gp_Pnt(x, y, z), 1e-6); if (c.State() == TopAbs_IN) return true; } return false; };
    Session s; int p = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "100"}, {"y", "60"}, {"z", "5"}, {"at", {50, 30, 0}}})["feature"];
    int boss = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "4"}, {"height", "10"}, {"at", {10, 10, 5}}, {"op", "add"}, {"body", p}})["feature"];
    int pin = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "1"}, {"height", "15"}, {"at", {10, 10, 0}}, {"op", "cut"}, {"body", p}})["feature"];
    int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; json ids = json::array();
    auto point = [&](double x, double y) { json q = ok(s, {{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {{x, y}}}})["ids"]; ids.push_back(q[0]); };
    point(30, 40); point(10, 10); ids.push_back(ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{70, 20}}}, {"radius", "3"}})["ids"][0]);
    ok(s, {{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {{90, 50}}}, {"construction", true}}); ok(s, {{"cmd", "sketch.close"}});
    const double one = PI * 16 * 10 - PI * 15;   // A boss with a hole through the boss and the plate
    json c = {{"cmd", "feature.add"}, {"type", "point_pattern"}, {"sources", {boss, pin}}, {"sketch", k}};
    json b = c; b["base"] = 999; CHECK(s.exec(b)["error"] == "Select a point or a circle of the sketch"); b = c; b.erase("sketch"); CHECK(!s.exec(b)["ok"].get<bool>());
    b = c; b["base"] = ids[1]; int f = ok(s, b)["feature"]; noErrors(s); NEAR(vol(s), 30000 + 3 * one, 1e-2); CHECK(s.state()["features"].back()["name"] == "Point pattern 1");
    for (auto [x, y] : {std::pair{10., 10.}, {30., 40.}, {70., 20.}}) CHECK(inside(s, x + 3, y, 12) && !inside(s, x, y, 3) && !inside(s, x, y, 12)); CHECK(!inside(s, 90, 50, 8));   // A guide point gives no copy
    // More points give more copies. The base stays. A point at the center of the circle does not count two times.
    ok(s, {{"cmd", "sketch.open"}, {"sketch", k}}); point(50, 50); point(70, 20); ok(s, {{"cmd", "sketch.close"}}); noErrors(s); NEAR(vol(s), 30000 + 4 * one, 1e-2);
    ok(s, {{"cmd", "save"}, {"path", "points.vrcad"}}); { Session z; ok(z, {{"cmd", "load"}, {"path", "points.vrcad"}}); noErrors(z); NEAR(vol(z), 30000 + 4 * one, 1e-2); std::ifstream in("points.vrcad"); CHECK(json::parse(in)["version"] == 7); }
    CHECK(!s.exec({{"cmd", "feature.delete"}, {"feature", k}})["ok"].get<bool>());   // The pattern uses the sketch.
    // A new solid
    ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"op", "new"}}); noErrors(s); CHECK(s.wait()->bodies.size() == 2); NEAR(vol(s), 3 * PI * 15 * 10, 1e-2); ok(s, {{"cmd", "undo"}});
    // Without the base, there is an error, and not a different position. A different base corrects it.
    ok(s, {{"cmd", "sketch.open"}, {"sketch", k}}); ok(s, {{"cmd", "sketch.delete"}, {"ids", {ids[1]}}}); ok(s, {{"cmd", "sketch.close"}}); CHECK(error(s, f) == "The point of the first shape is lost");
    ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"base", ids[0]}}); noErrors(s); CHECK(inside(s, 13, 10, 12) && inside(s, 33, 20, 12) && inside(s, 53, -10, 12) && !inside(s, 33, 40, 12));
    {   // On an inclined plane, and one point only. The default base is the first point.
        Session t; int q = ok(t, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "2"}, {"y", "2"}, {"z", "2"}, {"at", {0, 0, 0}}})["feature"]; int m = ok(t, {{"cmd", "sketch.begin"}, {"plane", "XZ"}})["sketch"];
        ok(t, {{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {{0, 0}}}}); ok(t, {{"cmd", "sketch.close"}}); int g = ok(t, {{"cmd", "feature.add"}, {"type", "point_pattern"}, {"source", q}, {"sketch", m}})["feature"]; CHECK(error(t, g) == "The sketch must have two points or more");
        ok(t, {{"cmd", "sketch.open"}, {"sketch", m}}); ok(t, {{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {{0, 20}}}}); ok(t, {{"cmd", "sketch.close"}}); noErrors(t); NEAR(vol(t), 16, 1e-6); CHECK(inside(t, 0, 0, 21));
        ok(t, {{"cmd", "feature.edit"}, {"feature", g}, {"source", 0}}); noErrors(t); NEAR(vol(t), 16, 1e-6);   // The full solid
    }
}
// Many tools that touch each other: the core joins them in groups (#249).
static void manyTools() {
    TopoDS_Compound row, holes; BRep_Builder b; b.MakeCompound(row); b.MakeCompound(holes);
    for (int i = 0; i < 70; ++i) b.Add(row, BRepPrimAPI_MakeBox(gp_Pnt(6 * i, 0, 0), 8, 10, 5).Shape());   // Each box goes 2 mm into the next one
    for (int i = 0; i < 40; ++i) b.Add(holes, BRepPrimAPI_MakeBox(gp_Pnt(3 * i, 2, -1), 4, 2, 10).Shape());
    const double one = 69 * 6 + 8; const TopoDS_Shape base = BRepPrimAPI_MakeBox(gp_Pnt(0, 0, -5), one, 10, 5).Shape();
    const TopoDS_Shape sum = boolean(base, row, '+'), cut = boolean(base, holes, '-');
    CHECK(std::fabs(volume(sum) - one * 10 * 10) < 1e-3); CHECK(BRepCheck_Analyzer(sum).IsValid());
    CHECK(std::fabs(volume(cut) - (one * 10 * 5 - (39 * 3 + 4) * 2 * 1)) < 1e-3);
}
static void pulls() {   // Pull a face. The correct size changes, and the face moves by the same distance.
    auto pull = [](Session& s, int b, int face, double by) {
        auto r = s.wait(); const EdgeSig old = faceSig(r->bodies.at(b).shape, face); json h = ok(s, {{"cmd", "face.handle"}, {"body", b}, {"face", face}}); if (h["ok"] != true) return h;
        json c = h["edit"]; c[h["field"].get<std::string>()] = std::to_string(h["value"].get<double>() + h["scale"].get<double>() * by); ok(s, c); noErrors(s); r = s.wait(); bool found = false;
        for (int i = 1; i <= 60 && !found; ++i) try {
            const EdgeSig q = faceSig(r->bodies.at(b).shape, i); if (q.kind != old.kind) continue;
            if (q.kind == 11) found = q.dir.x * old.dir.x + q.dir.y * old.dir.y + q.dir.z * old.dir.z > 1 - 1e-9 && std::fabs((q.at.x - old.at.x) * old.dir.x + (q.at.y - old.at.y) * old.dir.y + (q.at.z - old.at.z) * old.dir.z - by) < 1e-4;
            else found = std::fabs(q.radius - old.radius - by) < 1e-4;
        } catch (const KernelError&) { break; }
        if (!found) std::printf("  the face did not move correctly: %s\n", h.dump().c_str());
        CHECK(found); return h;
    };
    auto all = [&](Session& s, int b, int least) { int n = 0; for (int i = 1; i <= 60; ++i) { auto r = s.wait(); try { faceSig(r->bodies.at(b).shape, i); } catch (const KernelError&) { break; } const json z = s.exec({{"cmd", "face.handle"}, {"body", b}, {"face", i}}); if (z["ok"] == true) { pull(s, b, i, 1.5); ++n; ok(s, {{"cmd", "undo"}}); } } if (n < least) std::printf("  %d faces\n", n); CHECK(n >= least); };
    { Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "30"}, {"z", "10"}})["feature"]; all(s, b, 5); }                      // The bottom of a box does not move.
    { Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "5"}, {"height", "10"}})["feature"]; all(s, b, 2); }
    { Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "sphere"}, {"radius", "5"}})["feature"]; all(s, b, 1); }
    {   // A plate with a hole. A dimension controls the length, a variable controls the width, and a different dimension controls the hole.
        Session s; ok(s, {{"cmd", "var.set"}, {"name", "wide"}, {"expr", "30"}}); int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"];
        json q = ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{0, 0}, {50, 30}}}, {"refs", {{{"geo", -1}, {"pos", 1}}, nullptr}}}); const json g = sk(s, k)["geos"]; CHECK(g.size() == 4); (void)q;
        int low = 0, side = 0; for (auto& x : g) { auto a = x["points"][0]["p"], b = x["points"][1]["p"]; if (std::fabs(a[1].get<double>()) + std::fabs(b[1].get<double>()) < 1e-6) low = x["id"]; if (std::fabs(a[0].get<double>()) + std::fabs(b[0].get<double>()) < 1e-6) side = x["id"]; }
        ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", {{"geo", low}, {"pos", 0}}}, {"expr", "50"}}); ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", {{"geo", side}, {"pos", 0}}}, {"expr", "wide"}});
        int c = ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{25, 15}}}, {"radius", "4"}})["ids"][0]; ok(s, {{"cmd", "sketch.constrain"}, {"type", "radius"}, {"a", {{"geo", c}, {"pos", 0}}}, {"expr", "4"}});
        int b = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "8"}})["feature"]; noErrors(s);
        all(s, b, 4);
        json h = pull(s, b, faceAt(s, b, {0, 0, 1}, 8), 2); CHECK(h["field"] == "length" && h["feature"] == b); NEAR(h["scale"], 1, 1e-6);
        h = pull(s, b, faceAt(s, b, {1, 0, 0}, 50), 5); CHECK(h["edit"]["cmd"] == "sketch.set_value"); CHECK(h["value"] == 50); { const json z = s.state(); CHECK(z["active_sketch"] == 0); }
        h = pull(s, b, faceAt(s, b, {0, 1, 0}, 30), 5); CHECK(h["edit"] == json({{"cmd", "var.set"}, {"name", "wide"}})); { const json z = s.state(); NEAR(z["variables"][0]["value"], 35, 1e-9); }
        ok(s, {{"cmd", "undo"}}); { const json z = s.state(); NEAR(z["variables"][0]["value"], 30, 1e-9); }
    }
    {   // A sketch without dimensions
        Session s; int k = profile(s, "XY", {{"kind", "rect"}, {"points", {{0, 0}, {20, 20}}}}); int b = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "5"}})["feature"]; s.wait();
        const json e = s.exec({{"cmd", "face.handle"}, {"body", b}, {"face", faceAt(s, b, {1, 0, 0}, 20)}}); CHECK(e["ok"] == false && e["error"] == "No dimension controls this face. Add a dimension to Sketch 1"); all(s, b, 1);
    }
    {   // A revolve: a dimension controls the radius, and a different one controls the height.
        Session s; int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XZ"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{0, 0}, {10, 20}}}, {"refs", {{{"geo", -1}, {"pos", 1}}, nullptr}}}); const json g = sk(s, k)["geos"];
        int low = 0, side = 0; for (auto& x : g) { auto a = x["points"][0]["p"], b = x["points"][1]["p"]; if (std::fabs(a[1].get<double>()) + std::fabs(b[1].get<double>()) < 1e-6) low = x["id"]; if (std::fabs(a[0].get<double>()) + std::fabs(b[0].get<double>()) < 1e-6) side = x["id"]; }
        for (auto [i, e] : {std::pair{low, "10"}, std::pair{side, "20"}}) ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", {{"geo", i}, {"pos", 0}}}, {"expr", e}});
        int b = ok(s, {{"cmd", "feature.add"}, {"type", "revolve"}, {"sketch", k}, {"axis", -2}})["feature"]; NEAR(vol(s), 2000 * PI, 1e-2); all(s, b, 2);
    }
    // A closed spline that goes back on itself has no area. OpenCASCADE stopped the app for some of them (#138).
    for (json p : {json{{5, -20}, {-35, -10}, {-34.999996, -10}, {-35, -10}, {5, -20}}, json{{5, -20}, {-35, -10}, {-34.99, -10}, {-35, -10}, {5, -20}}}) {
        Session s; ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}}); ok(s, {{"cmd", "sketch.add"}, {"kind", "spline"}, {"points", p}});
        CHECK(s.state()["sketches"]["1"]["closed"] == false); ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", 1}, {"length", "5"}}); CHECK(!s.wait()->errors.empty());
    }
    for (double e : {1e-7, 4e-6, 1e-4, 1e-2}) {   // The same, but the points come from a file and not from addSpline.
        Sketch s; s.addSpline({{0, 0}, {1, 1}}); s.geos.back().pts = {{5, -20}, {-35, -10}, {-35 + e, -10}, {-35, -10}, {5, -20}};
        bool refused = false; try { sketchFace(s, basePlane("XY")); } catch (const KernelError&) { refused = true; } CHECK(refused);
    }
    // The fast test for lines and arcs gives the same result as BRepCheck_Analyzer (#139).
    auto closed = [](const Sketch& s) { try { sketchFace(s, basePlane("XY")); return true; } catch (const KernelError&) { return false; } };
    auto poly = [](std::vector<V2> p) { Sketch s; for (size_t i = 0; i < p.size(); ++i) s.addLine(p[i], p[(i + 1) % p.size()]); return s; };
    CHECK(closed(poly({{0, 0}, {10, 0}, {10, 10}, {0, 10}}))); CHECK(!closed(poly({{0, 0}, {10, 10}, {10, 0}, {0, 12}})));
    CHECK(!closed(poly({{0, 0}, {10, 0}, {0, 1e-5}}))); CHECK(!closed(poly({{0, 0}, {10, 0}, {10, 5}, {5, -1}, {0, 5}})));
    for (double y : {4.0, -4.0, -11.0}) {   // The middle of an arc between two sides of a rectangle. At -11 the arc crosses the lower side.
        Sketch s; s.addLine({0, 10}, {0, 0}); s.addLine({0, 0}, {20, 0}); s.addLine({20, 0}, {20, 10}); s.addArc3({20, 10}, {10, 10 + y}, {0, 10}); CHECK(closed(s) == (y > -10));
    }
    {   // A slot: each arc is tangent to the two lines.
        Sketch s; s.addLine({0, 0}, {20, 0}); s.addArc3({20, 0}, {25, 5}, {20, 10}); s.addLine({20, 10}, {0, 10}); s.addArc3({0, 10}, {-5, 5}, {0, 0}); s.addCircle({0, 5}, 2); CHECK(closed(s));
    }
    {   // A cut that goes down from the top face gets deeper with the height (#124).
        Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "40"}, {"y", "40"}, {"z", "20"}})["feature"];
        for (auto [c, one] : {std::pair{json{{"type", "box"}, {"x", "4"}, {"y", "6"}, {"z", "5"}}, 24.0}, std::pair{json{{"type", "cylinder"}, {"radius", "2"}, {"height", "5"}}, 4 * PI}, std::pair{json{{"type", "cone"}, {"radius", "3"}, {"radius2", "0"}, {"height", "5"}}, 3 * PI}}) {
            json q = c; q["cmd"] = "feature.add"; q["op"] = "cut"; q["body"] = b; q["at"] = {0, 0, 20}; q["down"] = true; int f = ok(s, q)["feature"]; noErrors(s); NEAR(vol(s), 32000 - 5 * one, 1e-2);
            ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {c["type"] == "box" ? "z" : "height", "8"}}); NEAR(vol(s), 32000 - 8 * one, 1e-2);
            if (c["type"] == "box") { const int i = faceAt(s, b, {0, 0, 1}, 12); CHECK(i); pull(s, b, i, -3); NEAR(vol(s), 32000 - 11 * one, 1e-2); }
            ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"down", false}}); CHECK(!s.wait()->errors.empty()); ok(s, {{"cmd", "feature.delete"}, {"feature", f}});
        }
    }
    {   // A fillet gives its radius. A hole and a shell also have a size.
        Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "30"}, {"y", "30"}, {"z", "10"}})["feature"]; s.wait(); int k = profile(s, "XY", {{"kind", "point"}, {"points", {{0, 0}}}});
        ok(s, {{"cmd", "feature.add"}, {"type", "hole"}, {"sketch", k}, {"diameter", "6"}, {"through", true}, {"reversed", true}}); if (s.wait()->errors.empty()) { all(s, b, 6); }
        CHECK(!s.exec({{"cmd", "face.handle"}, {"body", b}, {"face", 99}})["ok"].get<bool>());
    }
}
static void handles() {   // The arrow of a feature, and the feature of a face
    Session s; int k = profile(s, "XY", {{"kind", "rect"}, {"points", {{0, 0}, {20, 20}}}}); int p = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "10"}})["feature"]; s.wait();
    auto h = ok(s, {{"cmd", "feature.handle"}, {"feature", p}}); NEAR(h["origin"][0], 10, 1e-9); NEAR(h["origin"][2], 0, 1e-9); NEAR(h["direction"][2], 1, 1e-9); NEAR(h["value"], 10, 1e-9); CHECK(h["field"] == "length");
    int f = ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"edges", {edgeAt(s, p, {20, 10, 10})}}, {"radius", "2"}})["feature"]; s.wait(); h = ok(s, {{"cmd", "feature.handle"}, {"feature", f}}); NEAR(h["origin"][0], 20, 1e-9); NEAR(h["origin"][2], 10, 1e-9); NEAR(h["direction"][0], std::sqrt(0.5), 1e-6); NEAR(h["direction"][2], std::sqrt(0.5), 1e-6); NEAR(h["value"], 2, 1e-9); CHECK(h["field"] == "radius");
    int q = ok(s, {{"cmd", "sketch.begin"}, {"body", p}, {"face", faceAt(s, p, {0, 0, 1}, 10)}})["sketch"]; s.wait(); ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}}}, {"radius", "3"}}); int c = ok(s, {{"cmd", "feature.add"}, {"type", "pocket"}, {"sketch", q}, {"length", "4"}})["feature"]; noErrors(s); h = ok(s, {{"cmd", "feature.handle"}, {"feature", c}}); NEAR(h["direction"][2], -1, 1e-9); NEAR(h["origin"][2], 10, 1e-9);
    int top = faceAt(s, p, {0, 0, 1}, 10), bot = faceAt(s, p, {0, 0, 1}, 6), found = 0; CHECK(ok(s, {{"cmd", "face_info"}, {"body", p}, {"face", top}})["feature"] == p); CHECK(ok(s, {{"cmd", "face_info"}, {"body", p}, {"face", bot}})["feature"] == c);
    for (int i = 1; i <= 9; ++i) { json q2 = s.exec({{"cmd", "face_info"}, {"body", p}, {"face", i}}); if (q2["ok"] == true && q2["kind"] == "cylinder") { ++found; CHECK(q2["feature"] == (std::fabs(q2["radius"].get<double>() - 2) < 1e-6 ? f : c)); } } CHECK(found == 2);
    CHECK(ok(s, {{"cmd", "edge_info"}, {"body", p}, {"edge", edgeAt(s, p, {0, 10, 10})}})["feature"] == p);
    ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"length", "11"}, {"live", true}}); ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"length", "12"}, {"live", true}}); s.wait(); noErrors(s); CHECK(faceAt(s, p, {0, 0, 1}, 12)); ok(s, {{"cmd", "undo"}}); s.wait(); CHECK(faceAt(s, p, {0, 0, 1}, 10));
    err(s, {{"cmd", "feature.handle"}, {"feature", q}}); ok(s, {{"cmd", "feature.edit"}, {"feature", c}, {"through", true}}); s.wait(); err(s, {{"cmd", "feature.handle"}, {"feature", c}}); err(s, {{"cmd", "feature.handle"}, {"feature", 999}});
    auto all = ok(s, {{"cmd", "face_features"}, {"body", p}})["features"]; CHECK(all.size() >= 7); std::set<int> kinds;   // One command gives the same features as face_info for each face.
    for (size_t i = 0; i < all.size(); ++i) { CHECK(all[i] == ok(s, {{"cmd", "face_info"}, {"body", p}, {"face", (int)i + 1}})["feature"]); kinds.insert(all[i].get<int>()); }
    CHECK(kinds.size() >= 3); err(s, {{"cmd", "face_features"}, {"body", 99}});
}
static void editing() {
    Sketch s; auto r = s.addRect({0, 0}, {20, 10}); auto o = s.offset(r, 2); CHECK(o.size() == 4); double w = 0; for (int i : o) { auto g = *s.geo(i); w = std::max(w, std::hypot(g.v[2] - g.v[0], g.v[3] - g.v[1])); } NEAR(w, 24, 1e-9); auto q = s.solve({}); CHECK(q.ok); CHECK(q.redundant.empty());
    CHECK(!s.offset(r, -3).empty()); CHECK(s.offset(r, -6).empty());
    Sketch t; auto sl = t.addSlot({0, 0}, {20, 0}, 5); auto k = t.offset(sl, -1); CHECK(k.size() == 4); CHECK(t.solve({}).ok); double a = 0; for (int i : k) if (t.geo(i)->type == Geo::Arc) a = t.geo(i)->v[2]; NEAR(a, 4, 1e-6);
    Sketch f; int l = f.addLine({0, 0}, {10, 0}); q = f.solve({}); CHECK(q.freeGeos.size() == 1); f.addConstraint(Con::Lock, {l, Start}); f.addConstraint(Con::Lock, {l, End}); int c = f.addCircle({5, 5}, 1); q = f.solve({}); CHECK(q.freeGeos == std::vector<int>{c}); NEAR(q.dof, 3, 0);
    auto g = f.guide({0, 0}, {10, 0.4}, 5, {}); CHECK(g.found && g.type == Con::Horizontal); NEAR(g.p.y, 0, 1e-9); int d = f.addLine({0, 0}, {10, 7}); g = f.guide({3, 3}, {13, 10.1}, 5, {d}); CHECK(g.found && g.type == Con::Parallel && g.geo == d); CHECK(!f.guide({0, 0}, {10, 5}, 5, {}).found);
    Session b; int box = ok(b, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "10"}, {"height", "10"}})["feature"]; int top = faceAt(b, box, {0, 0, 1}, 10); int sk2 = ok(b, {{"cmd", "sketch.begin"}, {"body", box}, {"face", top}})["sketch"]; b.wait();
    int e = 0; for (int i = 1; i <= 3; ++i) { auto x = edgeSig(b.wait()->bodies.at(box).shape, i); if (std::fabs(x.mid.z - 10) < 1e-6 && x.length > 60) e = i; } CHECK(e); ok(b, {{"cmd", "sketch.project"}, {"body", box}, {"edges", {e}}}); auto st = sk(b, sk2); CHECK(st["geos"][0]["type"] == "circle"); NEAR(st["geos"][0]["radius"], 10, 1e-9); CHECK(st["dof"] == 0); CHECK(st["closed"] == false); CHECK(st["geos"][0]["free"] == false);
    ok(b, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}}}, {"radius", "3"}}); int p = ok(b, {{"cmd", "feature.add"}, {"type", "pocket"}, {"sketch", sk2}, {"length", "4"}})["feature"]; NEAR(vol(b), PI * (1000 - 36), 1e-3); err(b, {{"cmd", "feature.move"}, {"feature", p}, {"before", sk2}});
    ok(b, {{"cmd", "feature.edit"}, {"feature", box}, {"radius", "15"}}); b.wait(); st = sk(b, sk2); NEAR(st["geos"][0]["radius"], 15, 1e-9); ok(b, {{"cmd", "undo"}}); b.wait(); NEAR(sk(b, sk2)["geos"][0]["radius"], 10, 1e-9); NEAR(vol(b), PI * (1000 - 36), 1e-3); noErrors(b);
    {   // A line follows a projected edge.
        Session z; int x = ok(z, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "20"}})["feature"]; int q2 = ok(z, {{"cmd", "sketch.begin"}, {"body", x}, {"face", faceAt(z, x, {0, 0, 1}, 20)}})["sketch"]; z.wait(); int ed = 0; for (int i = 1; i <= 12; ++i) { auto y = edgeSig(z.wait()->bodies.at(x).shape, i); if (std::fabs(y.mid.z - 20) < 1e-6 && std::fabs(y.mid.x - 10) < 1e-6) ed = i; }
        int pe = ok(z, {{"cmd", "sketch.project"}, {"body", x}, {"edges", {ed}}})["ids"][0]; int ln = ok(z, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{10, 10}, {0, 0}}}, {"refs", {{{"geo", pe}, {"pos", std::fabs(sk(z, q2)["geos"][0]["points"][0]["p"][1].get<double>() - 10) < 1e-6 ? 1 : 2}}, nullptr}}})["ids"][0]; (void)ln;
        ok(z, {{"cmd", "feature.edit"}, {"feature", x}, {"x", "40"}}); z.wait(); NEAR(sk(z, q2)["geos"][1]["points"][0]["p"][0], 20, 1e-6); noErrors(z);
    }
    {   Session z; ok(z, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "40"}, {"y", "40"}, {"z", "10"}}); int q2 = ok(z, {{"cmd", "sketch.begin"}, {"offset", "10"}})["sketch"]; for (int i : {-10, 10}) ok(z, {{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {{i, 0}}}});
        int h = ok(z, {{"cmd", "feature.add"}, {"type", "hole"}, {"sketch", q2}, {"diameter", "4"}, {"through", true}, {"head_diameter", "8"}, {"head_depth", "3"}})["feature"]; NEAR(vol(z), 16000 - 2 * PI * (4 * 7 + 16 * 3), 1e-3); ok(z, {{"cmd", "feature.edit"}, {"feature", h}, {"countersink", true}}); NEAR(vol(z), 16000 - 2 * PI * (4 * 7 + (16 + 8 + 4.0)), 1e-3); noErrors(z); }
    ok(b, {{"cmd", "group.begin"}}); ok(b, {{"cmd", "var.set"}, {"name", "a"}, {"expr", "1"}}); ok(b, {{"cmd", "var.set"}, {"name", "b"}, {"expr", "2"}}); ok(b, {{"cmd", "group.end"}}); ok(b, {{"cmd", "undo"}}); CHECK(b.state()["variables"].empty()); CHECK(b.state()["features"].size() == 3);
}
static void twoDirections() {   // A pad, a pocket and a revolve with a second size (#228)
    auto rect = [](Session& s, double x, double y, double w, double h, json at = {{"plane", "XY"}}) { at["cmd"] = "sketch.begin"; const int k = ok(s, at)["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{x, y}, {x + w, y + h}}}}); ok(s, {{"cmd", "sketch.close"}}); return k; };
    auto zs = [](Session& s, int b) { s.wait(); auto m = ok(s, {{"cmd", "measure"}, {"body", b}}); return std::array<double, 2>{m["min"][2], m["max"][2]}; };
    auto size = [&](Session& s, int b, double lo, double hi) { auto z = zs(s, b); noErrors(s); return std::fabs(z[0] - lo) < 1e-3 && std::fabs(z[1] - hi) < 1e-3; };
    auto version = [](Session& s) { ok(s, {{"cmd", "save"}, {"path", "two.vrcad"}}); json j; std::ifstream("two.vrcad") >> j; return j["version"].get<int>(); };
    auto refuse = [](Session& s, const json& c, const char* text) { auto r = s.exec(c); CHECK(r["ok"] == false && r["error"].get<std::string>().find(text) != std::string::npos); };
    auto error = [](Session& s, int f, const char* text) { auto r = s.wait(); CHECK(r->errors.count(f) && r->errors.at(f).find(text) != std::string::npos); };
    auto face = [](Session& s, int b, double z) { auto r = s.wait(); auto& q = r->bodies.at(b).shape; TopTools_IndexedMapOfShape m; TopExp::MapShapes(q, TopAbs_FACE, m); for (int i = 1; i <= m.Extent(); ++i) if (auto f = faceInfo(q, i); f.planar && std::fabs(std::fabs(f.normal.z) - 1) < 1e-9 && std::fabs(f.origin.z - z) < 1e-6) return i; CHECK(false); return 0; };
    {
        Session s; ok(s, {{"cmd", "var.set"}, {"name", "low"}, {"expr", "4"}}); const int k = rect(s, 0, 0, 10, 10);
        const int f = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "6"}})["feature"]; CHECK(version(s) < 5); CHECK(size(s, f, 0, 6));
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"length2", "low"}}); CHECK(size(s, f, -4, 6)); CHECK(about(vol(s, f), 1000)); CHECK(version(s) == 6);
        ok(s, {{"cmd", "var.set"}, {"name", "low"}, {"expr", "5"}}); CHECK(size(s, f, -5, 6));
        auto h = ok(s, {{"cmd", "feature.handle"}, {"feature", f}}); CHECK(h["direction"][2] == 1.0 && h["value"] == 6.0 && h["field"] == "length");
        h = ok(s, {{"cmd", "feature.handle"}, {"feature", f}, {"side", 2}}); CHECK(h["direction"][2] == -1.0 && h["value"] == 5.0 && h["field"] == "length2");
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"reversed", true}}); CHECK(size(s, f, -6, 5)); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"reversed", false}});
        // A sketch on each end follows its size.
        const int low = rect(s, 2, 2, 2, 2, {{"body", f}, {"face", face(s, f, -5)}}), top = rect(s, 2, 2, 2, 2, {{"body", f}, {"face", face(s, f, 6)}});
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"length", "8"}, {"length2", "3"}}); noErrors(s); auto r = s.wait(); CHECK(std::fabs(r->planes.at(low).Location().Z() + 3) < 1e-6); CHECK(std::fabs(r->planes.at(top).Location().Z() - 8) < 1e-6);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"length2", ""}}); CHECK(size(s, f, 0, 8)); CHECK(ok(s, {{"cmd", "feature.handle"}, {"feature", f}, {"side", 2}})["value"] == 0.0);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"symmetric", true}}); CHECK(size(s, f, -4, 4)); refuse(s, {{"cmd", "feature.handle"}, {"feature", f}, {"side", 2}}, "second direction");
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"length2", "1"}}); CHECK(size(s, f, -1, 8));
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"length2", "-3"}}); CHECK(size(s, f, 3, 8));   // A distance from the sketch
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"length2", "-8"}}); error(s, f, "together");
        refuse(s, {{"cmd", "feature.edit"}, {"feature", f}, {"through2", true}}, "must have a length");
    }
    {   // Pockets, and ends at faces with a distance
        Session s; const int a = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "20"}})["feature"]; const int k = rect(s, -5, -5, 10, 10, {{"plane", "XY"}, {"offset", "8"}});
        const int p = ok(s, {{"cmd", "feature.add"}, {"type", "pocket"}, {"sketch", k}, {"length", "3"}, {"length2", "2"}})["feature"]; noErrors(s); CHECK(about(vol(s, a), 8000 - 500));
        ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"through2", true}}); noErrors(s); CHECK(about(vol(s, a), 8000 - 1500));
        ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"through", true}}); noErrors(s); CHECK(about(vol(s, a), 6000));
        ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"length2", "2"}}); noErrors(s); CHECK(about(vol(s, a), 7000)); CHECK(!s.state()["features"][2].contains("through2"));
        ok(s, {{"cmd", "feature.delete"}, {"feature", p}});
        const int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "5"}, {"at", {0, 0, 40}}, {"op", "new"}})["feature"]; const int m = rect(s, 5, 5, 10, 10, {{"plane", "XY"}, {"offset", "30"}});
        const int f = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", m}, {"to_body", b}, {"to_face", face(s, b, 40)}, {"gap", "0.2"}, {"to_body2", a}, {"to_face2", face(s, a, 20)}, {"gap2", "0.5"}, {"op", "new"}})["feature"]; CHECK(size(s, f, 20.5, 39.8)); CHECK(s.state()["features"].back()["to_face2"] == true);
        ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"z", "22"}}); CHECK(size(s, f, 22.5, 39.8));
        { ok(s, {{"cmd", "save"}, {"path", "two.vrcad"}}); Session q; ok(q, {{"cmd", "load"}, {"path", "two.vrcad"}}); CHECK(size(q, f, 22.5, 39.8)); }
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"gap", "-1"}}); CHECK(size(s, f, 22.5, 41)); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"gap", "11"}}); error(s, f, "too large");
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"length", "4"}}); CHECK(size(s, f, 22.5, 34)); CHECK(!s.state()["features"].back().contains("gap"));
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"to_body", b}, {"to_face", face(s, b, 40)}, {"length2", "1"}}); CHECK(size(s, f, 29, 40)); auto h = ok(s, {{"cmd", "feature.handle"}, {"feature", f}, {"side", 2}}); CHECK(h["direction"][2] == -1.0 && h["value"] == 1.0);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"to_body2", b}, {"to_face2", face(s, b, 45)}}); error(s, f, "different sides");
        refuse(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "1"}, {"y", "1"}, {"z", "1"}, {"length2", "3"}}, "second direction");
    }
    {   // An inclined face at one end
        Session s; const int k0 = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XZ"}})["sketch"]; for (auto& l : std::vector<std::array<double, 4>>{{-20, 20, 20, 30}, {20, 30, 20, 40}, {20, 40, -20, 40}, {-20, 40, -20, 20}}) ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{l[0], l[1]}, {l[2], l[3]}}}}); ok(s, {{"cmd", "sketch.close"}});
        const int w = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k0}, {"length", "40"}, {"symmetric", true}})["feature"]; noErrors(s); auto r = s.wait(); TopTools_IndexedMapOfShape m; TopExp::MapShapes(r->bodies.at(w).shape, TopAbs_FACE, m); int i = 0; for (int q = 1; q <= m.Extent(); ++q) if (faceInfo(r->bodies.at(w).shape, q).normal.z < -0.5) i = q;
        const int k = rect(s, -5, -5, 10, 10); const int f = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"to_body", w}, {"to_face", i}, {"length2", "3"}, {"op", "new"}})["feature"]; noErrors(s); CHECK(about(vol(s, f), 100 * 28)); CHECK(std::fabs(zs(s, f)[0] + 3) < 1e-3);
        TopTools_IndexedMapOfShape n; TopExp::MapShapes(s.wait()->bodies.at(f).shape, TopAbs_FACE, n); CHECK(n.Extent() == 6);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"gap", "1"}}); noErrors(s); CHECK(about(vol(s, f), 100 * (28 - std::sqrt(1 + 1.0 / 16))));
    }
    {   // Revolve
        Session s; const int k = rect(s, 5, 0, 5, 10); const int f = ok(s, {{"cmd", "feature.add"}, {"type", "revolve"}, {"sketch", k}, {"angle", "60"}, {"angle2", "30"}})["feature"]; noErrors(s); CHECK(about(vol(s, f), M_PI * 750 / 4));
        s.wait(); auto m = ok(s, {{"cmd", "measure"}, {"body", f}}); const double a = m["min"][2], b = m["max"][2]; CHECK(std::fabs(std::max(-a, b) - 10 * std::sin(M_PI / 3)) < 1e-3 && std::fabs(std::min(-a, b) - 5) < 1e-3);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"reversed", true}}); s.wait(); auto q = ok(s, {{"cmd", "measure"}, {"body", f}}); CHECK(std::fabs(q["min"][2].get<double>() + b) < 1e-3 && std::fabs(q["max"][2].get<double>() + a) < 1e-3);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"angle", "330"}}); noErrors(s); CHECK(about(vol(s, f), M_PI * 750)); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"angle", "331"}}); error(s, f, "360");
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"angle2", ""}, {"angle", "90"}}); noErrors(s); CHECK(about(vol(s, f), M_PI * 750 / 4)); CHECK(version(s) < 5);
    }
}
static void newSolids() {   // A mirror or a pattern that makes a new solid
    Session s; const int a = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "10"}, {"y", "10"}, {"z", "10"}, {"at", {20, 0, 0}}})["feature"]; const int h = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "2"}, {"height", "10"}, {"at", {20, 0, 0}}, {"op", "cut"}})["feature"];
    const double v = 1000 - 40 * M_PI; const int m = ok(s, {{"cmd", "feature.add"}, {"type", "mirror"}, {"source", 0}, {"plane", "YZ"}, {"op", "new"}})["feature"]; noErrors(s); CHECK(about(vol(s, a), v) && about(vol(s, m), v));
    const int l = ok(s, {{"cmd", "feature.add"}, {"type", "linear"}, {"body", a}, {"source", 0}, {"axis", "Y"}, {"count", "4"}, {"step", "20"}, {"op", "new"}})["feature"]; noErrors(s); CHECK(about(vol(s, l), 3 * v)); CHECK(ok(s, {{"cmd", "part_info"}, {"body", l}})["solids"] == 3);
    const int t = ok(s, {{"cmd", "feature.add"}, {"type", "linear"}, {"sources", {a, h}}, {"axis", "Z"}, {"count", "3"}, {"step", "10"}, {"op", "new"}})["feature"]; noErrors(s); CHECK(about(vol(s, t), 2 * v)); CHECK(ok(s, {{"cmd", "part_info"}, {"body", t}})["solids"] == 1);   // The copies touch.
    ok(s, {{"cmd", "feature.add"}, {"type", "boolean"}, {"op", "add"}, {"body", a}, {"body2", t}}); noErrors(s); CHECK(about(vol(s, a), 3 * v)); CHECK(!s.wait()->bodies.count(t));
    const int w = ok(s, {{"cmd", "feature.add"}, {"type", "mirror"}, {"source", h}, {"plane", "YZ"}, {"op", "new"}})["feature"]; CHECK(s.wait()->errors.count(w)); ok(s, {{"cmd", "undo"}});
    ok(s, {{"cmd", "feature.edit"}, {"feature", m}, {"op", "add"}}); CHECK(!s.wait()->bodies.count(m)); noErrors(s);
}
static void tightSweeps() {   // A path that turns too tightly for the profile gives an error, not a solid that cuts itself.
    auto run = [](json profile, std::vector<json> path) {
        Session s; int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; profile["cmd"] = "sketch.add"; ok(s, profile);
        int p = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XZ"}})["sketch"]; json last;
        for (auto& c : path) { c["cmd"] = "sketch.add"; if (!last.is_null()) c["refs"] = {{{"geo", last}, {"pos", 2}, {"kind", 1}}, nullptr}; last = ok(s, c)["ids"][0]; }
        ok(s, {{"cmd", "feature.add"}, {"type", "sweep"}, {"sketch", k}, {"path", p}}); auto r = s.wait(); return r->errors.empty() ? vol(s) : -1.0;
    };
    auto circle = [](double r) { return json{{"kind", "circle"}, {"points", {{0, 0}}}, {"radius", std::to_string(r)}}; };
    auto rect = [](double a, double b) { return json{{"kind", "rect"}, {"points", {{a, -1}, {b, 1}}}}; };
    auto line = [](double a, double b, double c, double d) { return json{{"kind", "line"}, {"points", {{a, b}, {c, d}}}}; };
    const double h = 3 * std::sqrt(0.5); const json arc = {{"kind", "arc3"}, {"points", {{0, 0}, {3 - h, h}, {3, 3}}}};
    NEAR(run(circle(2.9), {arc}), PI * 2.9 * 2.9 * 3 * PI / 2, 1e-3); NEAR(run(circle(6), {arc}), -1, 0);
    NEAR(run(rect(-9, 1), {arc}), 20 * 7 * PI / 2, 1e-3); NEAR(run(rect(-1, 9), {arc}), -1, 0);   // Only the inner side has a limit.
    NEAR(run(circle(5), {line(0, 0, 0, 20), line(0, 20, 12, 20), line(12, 20, 12, 0)}), PI * 25 * 52, 1e-3); NEAR(run(circle(5), {line(0, 0, 0, 20), line(0, 20, 6, 20), line(6, 20, 6, 0)}), -1, 0);
}
static void pictures() {   // A picture below the lines of a sketch
    Session s; err(s, {{"cmd", "picture.set"}, {"data", "QUJD"}}); const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"], o = k; err(s, {{"cmd", "picture.set"}, {"width", 50}}); err(s, {{"cmd", "picture.get"}}); CHECK(s.state()["pictures"].empty());
    auto p = [&](Session& t) { return t.state()["pictures"][0]; };
    ok(s, {{"cmd", "picture.set"}, {"data", "QUJD"}, {"width", 100}, {"height", 50}}); json q = p(s); CHECK(q["sketch"] == o && q["width"] == 100 && q["hidden"] == false && !q.contains("data")); CHECK(ok(s, {{"cmd", "picture.get"}})["data"] == "QUJD");
    // 20 mm in the picture are 50 mm. The first point stays.
    ok(s, {{"cmd", "var.set"}, {"name", "d"}, {"expr", "25"}}); ok(s, {{"cmd", "picture.fit"}, {"how", "size"}, {"a", {10, 10}}, {"b", {10, 30}}, {"distance", "d*2"}}); q = p(s); NEAR(q["width"].get<double>(), 250, 1e-9); NEAR(q["height"].get<double>(), 125, 1e-9); NEAR(q["x"].get<double>(), -15, 1e-9); NEAR(q["y"].get<double>(), -15, 1e-9);
    ok(s, {{"cmd", "picture.fit"}, {"how", "move"}, {"a", {10, 10}}, {"b", {0, 0}}}); q = p(s); NEAR(q["x"].get<double>(), -25, 1e-9); NEAR(q["y"].get<double>(), -25, 1e-9);
    ok(s, {{"cmd", "picture.fit"}, {"how", "level"}, {"a", {0, 0}}, {"b", {10, 1}}}); q = p(s); NEAR(q["angle"].get<double>(), -std::atan(0.1) * 180 / PI, 1e-9); NEAR(std::hypot(q["x"].get<double>(), q["y"].get<double>()), std::hypot(25, 25), 1e-9); ok(s, {{"cmd", "undo"}}); CHECK(p(s)["angle"] == 0);
    ok(s, {{"cmd", "picture.fit"}, {"how", "level"}, {"a", {0, 0}}, {"b", {1, -10}}}); NEAR(p(s)["angle"].get<double>(), -std::atan(0.1) * 180 / PI, 1e-9);
    const json stamp = p(s)["stamp"]; ok(s, {{"cmd", "picture.set"}, {"strength", 0.3}, {"hidden", true}}); CHECK(p(s)["stamp"] == stamp && p(s)["hidden"] == true);
    for (json c : {json{{"data", ""}}, json{{"data", "a b"}}, json{{"width", 0}}, json{{"width", 1e9}}, json{{"x", "1"}}, json{{"sketch", 99}}}) { c["cmd"] = "picture.set"; err(s, c); } err(s, {{"cmd", "picture.fit"}, {"how", "size"}, {"a", {1, 1}}, {"b", {1, 1}}, {"distance", "5"}}); err(s, {{"cmd", "picture.fit"}, {"how", "size"}, {"a", {1, 1}}, {"b", {1, 2}}, {"distance", "-5"}}); err(s, {{"cmd", "picture.fit"}, {"how", "x"}, {"a", {1, 1}}, {"b", {1, 2}}});
    const json want = p(s); ok(s, {{"cmd", "save"}, {"path", "pic.vrcad"}}); Session z; ok(z, {{"cmd", "load"}, {"path", "pic.vrcad"}}); json got = p(z); got["stamp"] = want["stamp"]; CHECK(got == want); CHECK(ok(z, {{"cmd", "picture.get"}, {"sketch", k}})["data"] == "QUJD");
    json d; { std::ifstream f("pic.vrcad"); d = json::parse(f); } for (int i = 0; i < 5; ++i) { json e = d; auto& x = e["pictures"]; if (i == 0) x[0]["sketch"] = 77; if (i == 1) x[0]["at"] = {1, 2}; if (i == 2) x[0]["data"] = "?"; if (i == 3) x.push_back(x[0]); if (i == 4) x[0]["at"][2] = -5; { std::ofstream f("pic.vrcad"); f << e; } Session y; err(y, {{"cmd", "load"}, {"path", "pic.vrcad"}}); } std::remove("pic.vrcad");
    ok(s, {{"cmd", "sketch.close"}}); ok(s, {{"cmd", "feature.delete"}, {"feature", k}}); CHECK(s.state()["pictures"].empty()); ok(s, {{"cmd", "undo"}}); CHECK(s.state()["pictures"].size() == 1); ok(s, {{"cmd", "picture.delete"}, {"sketch", k}}); CHECK(s.state()["pictures"].empty());
}
static void lofts() {   // Issue 239
    auto circle = [](double x, double y, double r) { return json{{"kind", "circle"}, {"points", {{x, y}, {x + r, y}}}}; }; auto rect = [](double x, double y, double w, double h) { return json{{"kind", "rect"}, {"points", {{x, y}, {x + w, y + h}}}}; }; auto point = [](double x, double y) { return json{{"kind", "point"}, {"points", {{x, y}}}}; };
    auto sketch = [](Session& s, const char* z, std::vector<json> l) { int k = ok(s, {{"cmd", "sketch.begin"}, {"offset", z}})["sketch"]; for (auto c : l) { c["cmd"] = "sketch.add"; ok(s, c); } ok(s, {{"cmd", "sketch.close"}}); return k; };
    auto loft = [](Session& s, std::vector<int> l, json more = json::object()) { json c = {{"cmd", "feature.add"}, {"type", "loft"}, {"sketches", l}, {"op", "new"}}; c.update(more); return ok(s, c)["feature"].get<int>(); }; auto edit = [](int f, json c) { c["cmd"] = "feature.edit"; c["feature"] = f; return c; };
    auto why = [](Session& s, int f) { auto r = s.wait(); auto it = r->errors.find(f); return it == r->errors.end() ? std::string() : it->second; }; auto of = [](Session& s, int f) { const json all = s.state()["features"]; for (auto& q : all) if (q["id"] == f) return q; return json(); };
    auto cone = [](double a, double b, double h) { return PI * h / 3 * (a * a + a * b + b * b); }; auto faces = [](Session& s, int f) { int n = 0; for (TopExp_Explorer e(s.wait()->bodies.at(f).shape, TopAbs_FACE); e.More(); e.Next()) ++n; return n; };
    {   // Three sections, a point at an end, and changes of the sequence
        Session s; const int a = sketch(s, "0", {circle(0, 0, 10)}), b = sketch(s, "10", {circle(0, 0, 15)}), c = sketch(s, "20", {circle(0, 0, 8)}), p = sketch(s, "30", {point(0, 0)}), f = loft(s, {a, b, c}); noErrors(s);
        NEAR(vol(s, f), cone(10, 15, 10) + cone(15, 8, 10), 1e-3); CHECK(of(s, f)["sketches"] == json::array({a, b, c})); CHECK(!of(s, f).contains("more")); ok(s, edit(f, {{"smooth", true}})); noErrors(s); CHECK(vol(s, f) > cone(10, 15, 10) + cone(15, 8, 10)); CHECK(faces(s, f) == 3);
        ok(s, edit(f, {{"smooth", false}, {"sketches", {a, b, c, p}}})); noErrors(s); NEAR(vol(s, f), cone(10, 15, 10) + cone(15, 8, 10) + cone(8, 0, 10), 1e-3); ok(s, edit(f, {{"smooth", true}})); noErrors(s); ok(s, {{"cmd", "undo"}});
        ok(s, edit(f, {{"sketches", {a, p}}})); noErrors(s); NEAR(vol(s, f), cone(10, 0, 30), 1e-3); CHECK(!of(s, f).contains("closed")); ok(s, edit(f, {{"sketches", {p, c, a}}})); noErrors(s); NEAR(vol(s, f), cone(8, 0, 10) + cone(8, 10, 20), 1e-3);
        ok(s, edit(f, {{"sketches", {a, p, c}}})); CHECK(why(s, f) == "Sketch 4 has only one point. Only the first or the last sketch of a loft can have only one point"); ok(s, edit(f, {{"sketches", {a, c, p}}, {"closed", true}})); CHECK(why(s, f) == "Sketch 4 has only one point. A closed loft cannot end at a point");
        CHECK(err(s, edit(f, {{"sketches", {a, b, a}}})) == "A loft can use each sketch only one time"); CHECK(err(s, edit(f, {{"sketches", {a}}})) == "A loft needs two sketches or more"); CHECK(err(s, edit(f, {{"sketches", {a, b}}, {"closed", true}})) == "A closed loft needs three sketches or more"); CHECK(err(s, edit(f, {{"sketches", {a, b, 99}}})) == "The sketch does not exist");
        ok(s, edit(f, {{"sketches", {a, b, c}}, {"closed", false}})); noErrors(s); ok(s, {{"cmd", "save"}, {"path", "loft.vrcad"}}); { std::ifstream q("loft.vrcad"); CHECK(json::parse(q)["version"] == 7); } Session o; ok(o, {{"cmd", "load"}, {"path", "loft.vrcad"}}); noErrors(o); NEAR(vol(o, f), vol(s, f), 1e-9);
        CHECK(err(s, {{"cmd", "feature.delete"}, {"feature", c}}).find("Loft 1") != std::string::npos); CHECK(!s.exec({{"cmd", "feature.move"}, {"feature", c}, {"before", 0}})["ok"].get<bool>() || why(s, f).empty());
        ok(s, edit(f, {{"sketches", {a, c, b}}})); CHECK(why(s, f) == "The loft does not work with these sketches. Examine their sequence"); ok(s, {{"cmd", "undo"}}); noErrors(s);
        // A change of the third sketch changes the loft. Two sketches keep the older file.
        ok(s, {{"cmd", "sketch.set_plane"}, {"sketch", c}, {"plane", "XY"}, {"offset", "30"}}); noErrors(s); NEAR(vol(s, f), cone(10, 15, 10) + cone(15, 8, 20), 1e-3); ok(s, edit(f, {{"sketches", {a, b}}})); noErrors(s); NEAR(vol(s, f), cone(10, 15, 10), 1e-3); Session x; const int u = sketch(x, "0", {circle(0, 0, 5)}), v = sketch(x, "9", {circle(0, 0, 5)}); loft(x, {u, v}); ok(x, {{"cmd", "save"}, {"path", "loft.vrcad"}}); { std::ifstream q("loft.vrcad"); CHECK(json::parse(q)["version"] < 6); }
    }
    {   // Holes and more than one shape. The error gives the name of the sketch.
        Session s; const int a = sketch(s, "0", {rect(-10, -10, 20, 20), circle(0, 0, 4), circle(40, 0, 5)}), b = sketch(s, "10", {circle(40, 0, 5), rect(-15, -15, 30, 30), circle(0, 0, 4)}), c = sketch(s, "20", {rect(-10, -10, 20, 20), circle(40, 0, 5), circle(0, 0, 4)}), d = sketch(s, "30", {rect(-10, -10, 20, 20), circle(0, 0, 4)}), e = sketch(s, "40", {rect(-10, -10, 20, 20), circle(40, 0, 5)}), p = sketch(s, "50", {point(0, 0)});
        const int f = loft(s, {a, b, c}); noErrors(s); NEAR(vol(s, f), 2 * 10 / 3.0 * (400 + 600 + 900) + 20 * PI * (25 - 16), 1e-2); ok(s, edit(f, {{"sketches", {a, b, d}}})); CHECK(why(s, f) == "Sketch 4 has 1 closed shape, but Sketch 1 has 2. All sketches of a loft must have the same number");
        ok(s, edit(f, {{"sketches", {a, b, e}}})); CHECK(why(s, f) == "A shape in Sketch 5 has 0 holes, but in Sketch 1 it has 1. The number must be the same"); ok(s, edit(f, {{"sketches", {a, p}}})); CHECK(why(s, f) == "A loft to the point of Sketch 6 needs one closed shape without holes in the other sketches");
    }
    {   // From a square to a circle and back, also with a square that starts at a different corner
        Session s; const int a = sketch(s, "0", {rect(-10, -10, 20, 20)}), b = sketch(s, "20", {circle(0, 0, 10)}), c = sketch(s, "40", {{{"kind", "polygon"}, {"sides", 4}, {"points", {{0, 0}, {0, 10 * std::sqrt(2.0)}}}}}), f = loft(s, {a, b, c}); noErrors(s); CHECK(vol(s, f) > 40 * 100 * PI && vol(s, f) < 40 * 400); ok(s, edit(f, {{"smooth", true}})); noErrors(s);
    }
    for (int n : {3, 4, 6}) for (int kind : {0, 1, 2}) {   // A closed loft around the Z axis. Smooth: no bend at the first section.
        Session s; std::vector<int> l; for (int i = 0; i < n; ++i) { const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XZ"}, {"angle", std::to_string(360.0 * i / n)}, {"axis", "Y"}})["sketch"]; json c = kind == 1 || (kind == 2 && i % 2) ? rect(35, -5, 10, 10) : circle(40, 0, 5); c["cmd"] = "sketch.add"; ok(s, c); ok(s, {{"cmd", "sketch.close"}}); l.push_back(k); }
        const int f = loft(s, l, {{"closed", true}}); noErrors(s); const double A = kind ? 100 : 25 * PI, straight = n * 40 * std::sin(PI / n) * 2 * A * std::cos(PI / n); if (kind == 1) NEAR(vol(s, f), straight, 1e-2 * straight);
        ok(s, edit(f, {{"smooth", true}})); noErrors(s); const double v = vol(s, f); if (kind < 2) NEAR(v, 80 * PI * A, (n == 3 ? 0.15 : 0.08) * 80 * PI * A); Vec3 lo, hi; exactBounds(s.wait()->bodies.at(f).shape, lo, hi); CHECK(hi.x > 44.9 && lo.x < -30);
        if (kind == 1) CHECK(faces(s, f) == 4);
        for (TopExp_Explorer e(s.wait()->bodies.at(f).shape, TopAbs_FACE); kind < 2 && e.More(); e.Next()) { BRepAdaptor_Surface q(TopoDS::Face(e.Current())); auto normal = [&](double u, double w) { gp_Pnt p; gp_Vec x, y; q.D1(u, w, p, x, y); return x.Crossed(y); }; const double u = q.FirstUParameter() + 0.3 * (q.LastUParameter() - q.FirstUParameter()); CHECK(normal(u, q.FirstVParameter()).Angle(normal(u, q.LastVParameter())) < 1e-4); }
        ok(s, {{"cmd", "export"}, {"path", "ring.3mf"}, {"body", f}}); ok(s, {{"cmd", "export"}, {"path", "ring.step"}, {"body", f}}); Session o; ok(o, {{"cmd", "import"}, {"path", "ring.step"}}); NEAR(vol(o), v, 1e-4 * v);
    }
}
static void inclinedSides() {   // Issue 238
    auto add = [](Session& s, std::vector<json> l) { int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; for (auto c : l) { c["cmd"] = "sketch.add"; ok(s, c); } ok(s, {{"cmd", "sketch.close"}}); return k; };
    auto pad = [](Session& s, int k, const char* len, const char* deg, json more = json::object()) { json c = {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", len}, {"taper", deg}, {"op", "new"}}; c.update(more); return ok(s, c)["feature"].get<int>(); };
    auto edit = [](int f, json c) { c["cmd"] = "feature.edit"; c["feature"] = f; return c; };
    auto why = [](Session& s, int f) { auto r = s.wait(); auto it = r->errors.find(f); return it == r->errors.end() ? std::string() : it->second; };
    auto rect = [](double x, double y, double w, double h) { return json{{"kind", "rect"}, {"points", {{x, y}, {x + w, y + h}}}}; }; auto circle = [](double x, double y, double r) { return json{{"kind", "circle"}, {"points", {{x, y}, {x + r, y}}}}; };
    // The area at the distance d is A - P d + K d2. K is the sum of tan(half angle) for sharp corners and of the half angle for arcs.
    auto want = [](double A, double P, double K, double L, double deg) { const double t = std::tan(deg * PI / 180); return A * L - P * t * L * L / 2 + K * t * t * L * L * L / 3; };
    auto saved = [](Session& s) { ok(s, {{"cmd", "save"}, {"path", "lean.vrcad"}}); std::ifstream f("lean.vrcad"); return json::parse(f); };
    {   // A box with a hole: the hole becomes larger when the box becomes smaller.
        Session s; int k = add(s, {rect(0, 0, 40, 30), circle(20, 15, 5)}); setVar(s, "a", "10"); const int f = pad(s, k, "12", "a"); noErrors(s);
        auto box = [&](double L, double deg) { return want(1200, 140, 4, L, deg) - want(25 * PI, -10 * PI, PI, L, deg); };
        NEAR(vol(s, f), box(12, 10), 1e-5); CHECK(s.wait()->bodies.at(f).shape.ShapeType() == TopAbs_SOLID); int n = 0; for (TopExp_Explorer e(s.wait()->bodies.at(f).shape, TopAbs_FACE); e.More(); e.Next()) ++n; CHECK(n == 7);
        setVar(s, "a", "-5"); noErrors(s); NEAR(vol(s, f), box(12, -5), 1e-5); Vec3 lo, hi; exactBounds(s.wait()->bodies.at(f).shape, lo, hi); NEAR(lo.x, -12 * std::tan(5 * PI / 180), 1e-6); NEAR(hi.z, 12, 1e-9);
        ok(s, edit(f, {{"reversed", true}})); noErrors(s); NEAR(vol(s, f), box(12, -5), 1e-5); exactBounds(s.wait()->bodies.at(f).shape, lo, hi); NEAR(lo.z, -12, 1e-9); ok(s, {{"cmd", "undo"}});
        setVar(s, "a", "8"); ok(s, edit(f, {{"length2", "7"}})); noErrors(s); NEAR(vol(s, f), box(12, 8) + box(7, 8), 1e-5); ok(s, edit(f, {{"length2", "-4"}})); noErrors(s); NEAR(vol(s, f), box(12, 8) - box(4, 8), 1e-5);
        ok(s, edit(f, {{"length2", ""}, {"symmetric", true}})); noErrors(s); NEAR(vol(s, f), 2 * box(6, 8), 1e-5); ok(s, edit(f, {{"symmetric", false}}));
        setVar(s, "a", "0"); noErrors(s); NEAR(vol(s, f), 12 * (1200 - 25 * PI), 1e-5); setVar(s, "a", "8"); ok(s, edit(f, {{"taper", ""}})); noErrors(s); NEAR(vol(s, f), 12 * (1200 - 25 * PI), 1e-5); CHECK(!saved(s)["features"].dump().contains("taper")); ok(s, {{"cmd", "undo"}});
        CHECK(saved(s)["version"] == 7); Session o; ok(o, {{"cmd", "load"}, {"path", "lean.vrcad"}}); noErrors(o); NEAR(vol(o, f), box(12, 8), 1e-5);
        CHECK(err(s, edit(f, {{"taper", "81"}})) == "The angle of the sides must be from -80 to 80 degrees"); CHECK(err(s, {{"cmd", "feature.add"}, {"type", "revolve"}, {"sketch", k}, {"taper", "5"}}) == "Only a pad or a pocket has inclined sides");
        // The hole touches the sides of the box. The largest length in the message is correct.
        ok(s, edit(f, {{"taper", "45"}})); const std::string e = why(s, f); CHECK(e == "The inclined sides touch each other. With this angle, the length can be at most 4.99 mm"); ok(s, edit(f, {{"length", "4.99"}})); noErrors(s); NEAR(vol(s, f), box(4.99, 45), 1e-4);
    }
    {   // Cones, and round corners that end in a point before the end of the pad
        Session s; int f = pad(s, add(s, {circle(3, 4, 10)}), "20", "20"); noErrors(s); NEAR(vol(s, f), want(100 * PI, 20 * PI, PI, 20, 20), 1e-5); ok(s, edit(f, {{"length", "30"}})); CHECK(why(s, f) == "The inclined sides touch each other. With this angle, the length can be at most 27.47 mm");
        Session r; int k = ok(r, {{"cmd", "sketch.begin"}})["sketch"]; json c = rect(0, 0, 40, 30); c["cmd"] = "sketch.add"; ok(r, c); ok(r, {{"cmd", "sketch.fillet"}, {"radius", "2"}, {"points", {{{"geo", 1}, {"pos", 1}}, {{"geo", 1}, {"pos", 2}}, {{"geo", 3}, {"pos", 1}}, {{"geo", 3}, {"pos", 2}}}}}); ok(r, {{"cmd", "sketch.close"}});
        const double A = 1200 - (4 - PI) * 4, P = 140 - 16 + 4 * PI, t = std::tan(PI / 9); auto part = [&](double L) { const double h = std::min(L, 2 / t); return want(A, P, PI, h, 20) + (L > h ? want(1200, 140, 4, L, 20) - want(1200, 140, 4, h, 20) : 0); };
        f = pad(r, k, "4", "20"); noErrors(r); NEAR(vol(r, f), part(4), 1e-5); ok(r, edit(f, {{"length", "15"}})); noErrors(r); NEAR(vol(r, f), part(15), 1e-5); auto count = [&] { int n = 0; for (TopExp_Explorer e(r.wait()->bodies.at(f).shape, TopAbs_FACE); e.More(); e.Next()) ++n; return n; }; CHECK(count() == 10);
        ok(r, edit(f, {{"length", "5"}, {"length2", "9"}})); noErrors(r); NEAR(vol(r, f), part(5) + part(9), 1e-5);
    }
    {   // A spline, an ellipse and letters: the volume follows from the area and the length of the outline.
        for (int kind : {0, 1}) {
            Session s; json c = kind ? json{{"kind", "ellipse"}, {"points", {{0, 0}, {20, 0}, {0, 12}}}} : json{{"kind", "spline"}, {"closed", true}, {"points", {{0, 0}, {25, -5}, {30, 15}, {8, 22}, {0, 0}}}}; const int k = add(s, {c}), f = pad(s, k, "3", "0"); noErrors(s); const double A = vol(s, f) / 3;
            ok(s, edit(f, {{"taper", "6"}})); noErrors(s); const double in = vol(s, f); ok(s, edit(f, {{"taper", "-6"}})); noErrors(s); const double out = vol(s, f); CHECK(in < 3 * A && out > 3 * A); if (kind) NEAR(in + out, 2 * want(A, 0, PI, 3, 6), 1);
        }
        // An 8 with quadratic curves and two holes. Its waist has sharp inner corners between two arcs: a cone fills them.
        auto ring = [](double x, double y, double r, bool back) { json o = json::array(); o.push_back({x + r, y}); for (int i = 1; i <= 8; ++i) { const double w = (back ? -1 : 1) * PI / 4, a = w * (i - 0.5), b = w * i, q = r / std::cos(PI / 8); o.push_back({x + q * std::cos(a), y + q * std::sin(a), x + r * std::cos(b), y + r * std::sin(b)}); } return o; };
        json out = json::array(); const double q = 1 / std::cos(PI / 8); out.push_back({0.5 + 0.3 * std::cos(PI / 4), 0.3 + 0.3 * std::sin(PI / 4)});
        auto turn = [&](double y, double from, int n) { for (int i = 1; i <= n; ++i) { const double a = from + PI / 4 * (i - 0.5), b = from + PI / 4 * i; out.push_back({0.5 + 0.3 * q * std::cos(a), y + 0.3 * q * std::sin(a), 0.5 + 0.3 * std::cos(b), y + 0.3 * std::sin(b)}); } };
        turn(0.3 + 0.3 * std::sqrt(2.0), -PI / 4, 6); turn(0.3, 3 * PI / 4, 6);
        Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "text"}, {"text", "8"}, {"points", {{0, 0}, {10, 0}}}, {"outline", {out, ring(0.5, 0.3, 0.15, true), ring(0.5, 0.3 + 0.3 * std::sqrt(2.0), 0.15, true)}}}); ok(s, {{"cmd", "sketch.close"}});
        const int f = pad(s, k, "2", "10"); noErrors(s); const double v = vol(s, f); CHECK(v > 20 && v < 80); ok(s, edit(f, {{"taper", "-10"}})); noErrors(s); CHECK(vol(s, f) > v); ok(s, edit(f, {{"taper", "30"}})); CHECK(why(s, f).starts_with("The inclined sides touch each other."));
    }
    {   // A pocket through a solid, and ends at faces
        Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "60"}, {"y", "60"}, {"z", "10"}, {"at", {-30, -30, 0}}})["feature"]; int k = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", faceAt(s, b, {0, 0, 1}, 10)}})["sketch"]; json c = rect(-5, -5, 10, 10); c["cmd"] = "sketch.add"; ok(s, c); ok(s, {{"cmd", "sketch.close"}});
        const int p = ok(s, {{"cmd", "feature.add"}, {"type", "pocket"}, {"sketch", k}, {"through", true}, {"taper", "20"}})["feature"]; noErrors(s); NEAR(vol(s, b), 36000 - want(100, 40, 4, 10, 20), 1e-4);   // A tool that is much longer than the solid is not possible here.
        ok(s, edit(p, {{"length", "4"}, {"taper", "-30"}, {"through", false}})); noErrors(s); NEAR(vol(s, b), 36000 - want(100, 40, 4, 4, -30), 1e-4); ok(s, {{"cmd", "feature.handle"}, {"feature", p}});
        // Up to a parallel face, and up to an inclined face
        Session o; int g = ok(o, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "80"}, {"y", "80"}, {"z", "10"}, {"at", {-40, -40, 20}}})["feature"]; k = add(o, {rect(-5, -5, 10, 10)}); json to = {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"op", "new"}, {"to_body", g}, {"to_face", faceAt(o, g, {0, 0, -1}, -20)}, {"taper", "5"}}; const int f = ok(o, to)["feature"]; noErrors(o); NEAR(vol(o, f), want(100, 40, 4, 20, 5), 1e-5);
        Session q; g = ok(q, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "80"}, {"y", "80"}, {"z", "10"}, {"at", {-40, -40, 20}}})["feature"]; const int m = ok(q, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", g}, {"dx", "0"}, {"dy", "0"}, {"dz", "0"}, {"rx", "0"}, {"ry", "20"}, {"rz", "0"}})["feature"]; (void)m; k = add(q, {rect(-5, -5, 10, 10)}); q.wait();
        int face = 0; for (int i = 1; i <= 6; ++i) { auto x = faceInfo(q.wait()->bodies.at(g).shape, i); if (x.normal.z < -0.8) face = i; }
        const int h = ok(q, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"op", "new"}, {"to_body", g}, {"to_face", face}})["feature"]; noErrors(q); const double full = vol(q, h); ok(q, edit(h, {{"taper", "5"}})); noErrors(q); const double small = vol(q, h); ok(q, edit(h, {{"taper", "-5"}})); noErrors(q); CHECK(small < full && vol(q, h) > full && small > 0.5 * full);
        // An outside check: the middle of the two is almost the straight pad.
        NEAR((small + vol(q, h)) / 2, full, 0.05 * full);
    }
    {   // An area of a sketch, and a wall
        Session s; int k = add(s, {{{"kind", "line"}, {"points", {{0, 0}, {30, 0}}}}}); const int f = pad(s, k, "10", "3", {{"thin", "4"}}); noErrors(s); NEAR(vol(s, f), want(120, 68, 4, 10, 3), 1e-5); ok(s, edit(f, {{"taper", "15"}})); CHECK(why(s, f) == "The inclined sides touch each other. With this angle, the length can be at most 7.46 mm");
        Session a; k = add(a, {rect(0, 0, 20, 20), rect(10, 10, 20, 20)}); const int g = pad(a, k, "5", "10", {{"areas", {{15, 15}}}}); noErrors(a); NEAR(vol(a, g), want(100, 40, 4, 5, 10), 1e-5);
    }
}
static void walls() {   // Issue 233
    auto line = [](json p) { return json{{"kind", "line"}, {"points", p}}; };
    auto thin = [](Session& s, std::vector<json> l, const char* t, const char* side = "both") { int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; for (auto c : l) { c["cmd"] = "sketch.add"; ok(s, c); } ok(s, {{"cmd", "sketch.close"}}); return ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "10"}, {"op", "new"}, {"thin", t}, {"thin_side", side}})["feature"].get<int>(); };
    auto edit = [](Session& s, int f, json c) { c["cmd"] = "feature.edit"; c["feature"] = f; return c; (void)s; };
    auto why = [](Session& s, int f) { auto r = s.wait(); auto it = r->errors.find(f); return it == r->errors.end() ? std::string() : it->second; };
    {   // An L with a sharp corner
        Session s; int f = thin(s, {line({{0, 0}, {30, 0}}), line({{30, 0}, {30, 20}})}, "2"); noErrors(s); NEAR(vol(s, f), 1000, 1e-6); Vec3 a, b; exactBounds(s.wait()->bodies.at(f).shape, a, b); NEAR(a.y, -1, 1e-6); NEAR(b.x, 31, 1e-6);
        ok(s, edit(s, f, {{"thin_side", "one"}})); noErrors(s); NEAR(vol(s, f), 960, 1e-6); ok(s, edit(s, f, {{"thin_side", "other"}})); noErrors(s); NEAR(vol(s, f), 1040, 1e-6);
        setVar(s, "t", "3"); ok(s, edit(s, f, {{"thin", "t"}})); noErrors(s); NEAR(vol(s, f), 10 * (50 * 3 + 9), 1e-6); setVar(s, "t", "1"); noErrors(s); NEAR(vol(s, f), 510, 1e-6); CHECK(err(s, edit(s, f, {{"thin", "0"}})) == "The thickness must be more than zero"); CHECK(err(s, edit(s, f, {{"thin_side", "left"}})) == "The side must be one, other or both");
        ok(s, edit(s, f, {{"thin", "25"}, {"thin_side", "one"}})); CHECK(s.wait()->errors.count(f)); ok(s, {{"cmd", "undo"}}); noErrors(s); ok(s, edit(s, f, {{"thin", ""}})); CHECK(why(s, f) != ""); ok(s, {{"cmd", "undo"}});
        ok(s, {{"cmd", "save"}, {"path", "wall.vrcad"}}); json j; std::ifstream("wall.vrcad") >> j; CHECK(j["version"] == 6); Session t; ok(t, {{"cmd", "load"}, {"path", "wall.vrcad"}}); noErrors(t); NEAR(vol(t, f), 510, 1e-6);
    }
    {   // An acute corner, a T, a cross, a straight line, and closed shapes
        Session s; int f = thin(s, {line({{0, 0}, {40, 0}}), line({{40, 0}, {10, 30}})}, "2", "one"); noErrors(s); const double len = 40 + std::hypot(30, 30), m = std::tan(3 * PI / 8); NEAR(vol(s, f), 10 * (2 * len - 4 * m), 1e-5); ok(s, edit(s, f, {{"thin_side", "other"}})); noErrors(s); NEAR(vol(s, f), 10 * (2 * len + 4 * m), 1e-5);
        Session q; f = thin(q, {line({{0, 0}, {40, 0}}), line({{20, 0}, {20, 30}})}, "2"); noErrors(q); NEAR(vol(q, f), 10 * (80 + 58), 1e-5); Session x; f = thin(x, {line({{-20, 0}, {20, 0}}), line({{0, -20}, {0, 20}})}, "2"); noErrors(x); NEAR(vol(x, f), 10 * (160 - 4), 1e-5);
        Session o; f = thin(o, {line({{0, 0}, {15, 0}})}, "2"); noErrors(o); NEAR(vol(o, f), 300, 1e-6); Session r; f = thin(r, {{{"kind", "rect"}, {"points", {{0, 0}, {30, 20}}}}}, "2"); noErrors(r); NEAR(vol(r, f), 2000, 1e-5); for (auto* side : {"one", "other"}) { ok(r, edit(r, f, {{"thin_side", side}})); noErrors(r); const double v = vol(r, f); CHECK(std::fabs(v - 1840) < 1e-4 || std::fabs(v - 2160) < 1e-4); }
        Session c; f = thin(c, {{{"kind", "circle"}, {"points", {{0, 0}, {10, 0}}}}}, "2"); noErrors(c); NEAR(vol(c, f), 10 * PI * (121 - 81), 1e-5); double sum = 0; for (auto* side : {"one", "other"}) { ok(c, edit(c, f, {{"thin_side", side}})); noErrors(c); sum += vol(c, f); } NEAR(sum, 10 * PI * (144 - 64), 1e-4); std::string e; for (auto* side : {"one", "other"}) { ok(c, edit(c, f, {{"thin", "12"}, {"thin_side", side}})); auto w = c.wait(); if (w->errors.count(f)) e = w->errors.at(f); } CHECK(e.find("too large for an arc") != std::string::npos);
    }
    {   // Curves: a line with a tangent arc, an arc with corners, a spline, an ellipse
        Session s; int f = thin(s, {line({{0, 0}, {20, 0}}), {{"kind", "arc3"}, {"points", {{20, 0}, {20 + 10 * std::sin(PI / 4), 10 - 10 * std::cos(PI / 4)}, {30, 10}}}}, line({{30, 10}, {30, 40}})}, "3"); noErrors(s); NEAR(vol(s, f), 30 * (50 + 5 * PI), 1e-3); for (auto* side : {"one", "other"}) { ok(s, edit(s, f, {{"thin_side", side}})); noErrors(s); NEAR(vol(s, f), 10 * (150 + PI / 4 * std::fabs(100 - std::pow(side[1] == 'n' ? 7 : 13, 2))), 1e-3); }
        ok(s, edit(s, f, {{"thin", "11"}, {"thin_side", "one"}})); CHECK(why(s, f).find("too large for an arc") != std::string::npos);
        Session a; f = thin(a, {{{"kind", "arc3"}, {"points", {{-10, 0}, {0, 10}, {10, 0}}}}, line({{10, 0}, {-10, 0}})}, "2"); noErrors(a); { const double R = 11, x = std::sqrt(120), out = 11 * 11 * (PI / 2) + 2 * (0.5 * (x + 11) * 1), in = 81 * std::acos(1 / 9.0) - std::sqrt(80); CHECK(vol(a, f) > 10 * (out - in) * 0.9 && vol(a, f) < 10 * (out - in) * 1.1); (void)R; }
        Session p; f = thin(p, {{{"kind", "spline"}, {"points", {{0, 0}, {15, 8}, {30, 0}, {45, 6}}}}}, "2"); noErrors(p); { auto g = p.state()["features"]; (void)g; CHECK(vol(p, f) > 900 && vol(p, f) < 1200); const double both = vol(p, f); ok(p, edit(p, f, {{"thin_side", "one"}})); noErrors(p); const double one = vol(p, f); ok(p, edit(p, f, {{"thin_side", "other"}})); noErrors(p); NEAR(one + vol(p, f), 2 * both, 2 * both * 1e-3); }
        Session l; f = thin(l, {{{"kind", "ellipse"}, {"points", {{0, 0}, {20, 0}, {0, 10}}}}}, "2"); noErrors(l); { const double h = 100.0 / 900, per = PI * 30 * (1 + 3 * h / (10 + std::sqrt(4 - 3 * h))); NEAR(exactVolume(l.wait()->bodies.at(f).shape), 20 * per, 0.2); }
        Session z; f = thin(z, {line({{0, 0}, {30, 0}}), line({{30, 0}, {30, 5}}), line({{30, 5}, {0, 5}})}, "8"); CHECK(z.wait()->errors.count(f));
    }
    {   // A grid of 20 walls with 100 crossings
        std::vector<json> l; for (int i = 0; i < 10; ++i) { l.push_back(line({{0, 5 + 10 * i}, {100, 5 + 10 * i}})); l.push_back(line({{5 + 10 * i, 0}, {5 + 10 * i, 100}})); }
        Session s; int f = thin(s, l, "1"); auto t0 = std::chrono::steady_clock::now(); noErrors(s); NEAR(vol(s, f), 10 * (2000 - 100), 1e-4); std::printf("  grid: %.0f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    }
    {   // A groove, and a wall on a plate
        Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "40"}, {"y", "30"}, {"z", "10"}, {"op", "new"}})["feature"]; s.wait(); int k = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", faceAt(s, b, {0, 0, 1}, 10)}})["sketch"]; json c = line({{-10, 0}, {10, 0}}); c["cmd"] = "sketch.add"; ok(s, c); ok(s, {{"cmd", "sketch.close"}});
        int p = ok(s, {{"cmd", "feature.add"}, {"type", "pocket"}, {"sketch", k}, {"length", "4"}, {"thin", "3"}})["feature"]; noErrors(s); NEAR(vol(s, b), 12000 - 240, 1e-5); ok(s, edit(s, p, {{"through", true}})); noErrors(s); NEAR(vol(s, b), 12000 - 600, 1e-5); auto h = ok(s, {{"cmd", "undo"}}); (void)h; s.wait(); ok(s, {{"cmd", "feature.handle"}, {"feature", p}});
        ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "5"}, {"thin", "1"}, {"op", "add"}}); s.wait();
    }
    {   // A rib between a plate and a wall. The line does not touch them.
        Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "40"}, {"y", "30"}, {"z", "5"}, {"op", "new"}, {"at", {20, 15, 0}}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "5"}, {"y", "30"}, {"z", "40"}, {"op", "add"}, {"at", {2.5, 15, 0}}, {"body", b}}); s.wait(); const double V = vol(s, b); NEAR(V, 6000 + 5 * 30 * 35, 1e-6);
        int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XZ"}, {"offset", "-15"}})["sketch"]; json c = line({{25, 10}, {10, 25}}); c["cmd"] = "sketch.add"; ok(s, c); ok(s, {{"cmd", "sketch.close"}}); s.wait(); const double n = s.wait()->planes.at(k).Direction().Y(); if (n * s.wait()->planes.at(k).Location().Y() < 0) {}
        CHECK(std::fabs(s.wait()->planes.at(k).Location().Y() - 15) < 1e-9); int f = ok(s, {{"cmd", "feature.add"}, {"type", "rib"}, {"sketch", k}, {"thickness", "4"}})["feature"]; noErrors(s); NEAR(vol(s, b), V + 4 * 0.5 * 25 * 25, 1e-4);
        ok(s, edit(s, f, {{"thickness", "6"}, {"thin_side", "one"}})); noErrors(s); NEAR(vol(s, b), V + 6 * 312.5, 1e-4); Vec3 lo, hi; exactBounds(s.wait()->bodies.at(b).shape, lo, hi); NEAR(hi.x, 40, 1e-5); ok(s, edit(s, f, {{"reversed", true}})); CHECK(why(s, f) == "The rib does not stop at the solid in this direction"); ok(s, {{"cmd", "undo"}});
        ok(s, {{"cmd", "feature.add"}, {"type", "linear"}, {"source", f}, {"axis", "Y"}, {"count", "2"}, {"step", "7"}}); noErrors(s); NEAR(vol(s, b), V + 12 * 312.5, 1e-3);
        Session e; k = profile(e, "XY", line({{0, 0}, {10, 0}})); err(e, {{"cmd", "feature.add"}, {"type", "rib"}, {"sketch", k}}); f = ok(e, {{"cmd", "feature.add"}, {"type", "rib"}, {"sketch", k}, {"thickness", "2"}})["feature"]; CHECK(why(e, f) == "A rib needs a solid");
    }
}
static void planeOfSketch() {   // Issue 232
    auto box = [](Session& s, int b, Vec3 lo, Vec3 hi) { Vec3 p, q; exactBounds(s.wait()->bodies.at(b).shape, p, q); NEAR(p.x, lo.x, 1e-4); NEAR(p.y, lo.y, 1e-4); NEAR(p.z, lo.z, 1e-4); NEAR(q.x, hi.x, 1e-4); NEAR(q.y, hi.y, 1e-4); NEAR(q.z, hi.z, 1e-4); };
    auto rect = [](double a, double b, double c, double d) { return json{{"kind", "rect"}, {"points", {{a, b}, {c, d}}}}; };
    auto plane = [](int k, json c) { c["cmd"] = "sketch.set_plane"; c["sketch"] = k; return c; };
    {   // All later features go with the sketch, also a rounded edge, a sketch on the end of the pad and a sketch on its side.
        Session s; int k = profile(s, "XY", rect(0, 0, 30, 20)); int b = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "10"}})["feature"]; s.wait();
        ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", b}, {"edges", {edgeAt(s, b, {0, 0, 5})}}, {"radius", "2"}}); s.wait();
        auto on = [&](Vec3 n, double h, json shape, const char* L) { int q = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", faceAt(s, b, n, h)}})["sketch"]; shape["cmd"] = "sketch.add"; ok(s, shape); ok(s, {{"cmd", "sketch.close"}}); s.wait(); int f = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", q}, {"length", L}, {"op", "add"}})["feature"]; noErrors(s); return std::pair{q, f}; };
        auto top = on({0, 0, 1}, 10, {{"kind", "circle"}, {"points", {{0, 0}, {3, 0}}}}, "5"); on({0, 0, 1}, 15, {{"kind", "circle"}, {"points", {{0, 0}, {2, 0}}}}, "1"); on({1, 0, 0}, 30, {{"kind", "circle"}, {"points", {{0, 0}, {2, 0}}}}, "4"); s.state();
        const double V = vol(s, b); box(s, b, {0, 0, 0}, {34, 20, 16}); auto same = [&] { noErrors(s); NEAR(vol(s, b), V, 1e-3); };
        ok(s, plane(k, {{"plane", "XZ"}, {"offset", "7"}})); same(); CHECK(s.state()["undo_name"] == "Plane of Sketch 1"); { Vec3 p, q; exactBounds(s.wait()->bodies.at(b).shape, p, q); NEAR(q.y - p.y, 16, 1e-4); NEAR(q.z - p.z, 20, 1e-4); NEAR(q.x, 34, 1e-4); }
        ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"length", "14"}}); noErrors(s); NEAR(vol(s, b), V + 4 * (600 - (4 - PI)), 1e-2); { Vec3 p, q; exactBounds(s.wait()->bodies.at(b).shape, p, q); NEAR(q.y - p.y, 20, 1e-4); } ok(s, {{"cmd", "undo"}}); same();
        ok(s, plane(k, {{"plane", "XY"}, {"turn", 90}})); same(); box(s, b, {-20, 0, 0}, {0, 34, 16}); ok(s, plane(k, {{"over", true}, {"turn", 0}})); same(); box(s, b, {-34, 0, -16}, {0, 20, 0}); CHECK(err(s, plane(k, {{"turn", 45}})) == "The turn must be 0, 90, 180 or 270");
        ok(s, plane(k, {{"plane", "XY"}, {"angle", "90"}, {"axis", "X"}})); same(); box(s, b, {0, -16, 0}, {34, 0, 20});
        // New features on the moved solid, and then a different plane again.
        int side = on({0, -1, 0}, 16, {{"kind", "circle"}, {"points", {{0, 0}, {1, 0}}}}, "1").first; (void)side; const double W = vol(s, b);
        ok(s, {{"cmd", "feature.edit"}, {"feature", top.second}, {"length", "6"}}); noErrors(s); NEAR(vol(s, b), W + 9 * PI, 1e-3); ok(s, plane(k, {{"plane", "YZ"}})); noErrors(s); NEAR(vol(s, b), W + 9 * PI, 1e-3); box(s, b, {0, 0, 0}, {18, 34, 20});
        ok(s, {{"cmd", "save"}, {"path", "plane.vrcad"}}); json file; std::ifstream("plane.vrcad") >> file; CHECK(file["version"] == 6); Session t; ok(t, {{"cmd", "load"}, {"path", "plane.vrcad"}}); noErrors(t); box(t, b, {0, 0, 0}, {18, 34, 20});
        // A plane that the sketch itself makes, or that comes later
        const std::string late = "This plane is from a feature after the sketch. Move the sketch behind that feature in the history first";
        CHECK(err(s, plane(k, {{"body", b}, {"face", faceAt(s, b, {1, 0, 0}, 18)}})) == late); CHECK(err(s, plane(top.first, {{"body", b}, {"face", faceAt(s, b, {1, 0, 0}, 18)}})) == late);
        // The sketch on the top goes to the opposite side. The user sees the solid before the sketch.
        ok(s, {{"cmd", "feature.show_before"}, {"feature", top.first}}); s.wait(); ok(s, plane(top.first, {{"body", b}, {"face", faceAt(s, b, {-1, 0, 0}, 0)}})); CHECK(s.state()["show_before"] == 0); auto r = s.wait(); NEAR(r->planes.at(top.first).Direction().X(), -1, 1e-9); CHECK(!r->errors.count(top.second));
    }
    {   // The face is lost.
        Session s; int k = profile(s, "XY", rect(0, 0, 30, 20)); int b = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "10"}})["feature"]; int k2 = profile(s, "XY", rect(40, 0, 50, 10)); int b2 = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k2}, {"length", "12"}, {"op", "new"}})["feature"]; s.wait();
        int q = ok(s, {{"cmd", "sketch.begin"}, {"body", b2}, {"face", faceAt(s, b2, {1, 0, 0}, 50)}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{0, 0}, {2, 3}}}}); ok(s, {{"cmd", "sketch.close"}}); s.wait(); int p = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", q}, {"length", "4"}, {"op", "new"}})["feature"]; noErrors(s);
        ok(s, {{"cmd", "feature.suppress"}, {"feature", b2}, {"on", true}}); CHECK(s.wait()->errors.count(q)); ok(s, plane(q, {{"body", b}, {"face", faceAt(s, b, {0, 0, 1}, 10)}})); auto r = s.wait(); CHECK(!r->errors.count(q)); CHECK(!r->errors.count(p)); NEAR(vol(s, p), 24, 1e-6);
        ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"length", "11"}}); r = s.wait(); NEAR(r->planes.at(q).Location().Z(), 11, 1e-9);
    }
    {   // Copies
        Session s; setVar(s, "w", "10"); int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; json l = ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{0, 0}, {10, 20}}}})["ids"]; ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", item(l[0])}, {"expr", "w"}});
        int d = ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", item(l[1])}, {"expr", "20"}})["constraint"], m = ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", item(l[2])}, {"reference", true}, {"expr", ""}})["constraint"]; ok(s, {{"cmd", "sketch.name_size"}, {"constraint", m}, {"name", "wide"}}); ok(s, {{"cmd", "sketch.close"}});
        int a = ok(s, {{"cmd", "sketch.begin"}, {"copy", k}, {"plane", "XY"}, {"offset", "30"}})["sketch"], f = ok(s, {{"cmd", "sketch.begin"}, {"copy", k}, {"follow", true}, {"plane", "XY"}, {"offset", "30"}})["sketch"]; CHECK(s.state()["active_sketch"] == 0); CHECK(s.state()["sizes"].size() == 1);
        int loft = ok(s, {{"cmd", "feature.add"}, {"type", "loft"}, {"sketch", k}, {"sketch2", f}})["feature"]; noErrors(s); NEAR(vol(s, loft), 6000, 1e-3); auto high = [&](int i) { const json p = pointOf(s, i, l[0], 1), q = pointOf(s, i, l[1], 2); return std::fabs(p[0].get<double>() - q[0].get<double>()) * 1000 + std::fabs(p[1].get<double>() - q[1].get<double>()); };
        ok(s, {{"cmd", "sketch.set_value"}, {"sketch", k}, {"constraint", d}, {"expr", "25"}}); NEAR(high(f), 10025, 1e-6); NEAR(high(a), 10020, 1e-6); noErrors(s); NEAR(vol(s, loft), 7500, 1e-3); setVar(s, "w", "12"); noErrors(s); NEAR(high(f), 12025, 1e-6); NEAR(high(a), 12020, 1e-6); NEAR(vol(s, loft), 9000, 1e-3);
        ok(s, {{"cmd", "undo"}}); NEAR(high(f), 10025, 1e-6); noErrors(s); NEAR(vol(s, loft), 7500, 1e-3); const std::string no = "Copy of Sketch 1 follows Sketch 1. Change Sketch 1, or make the copy independent"; CHECK(err(s, {{"cmd", "sketch.open"}, {"sketch", f}}) == no); CHECK(err(s, {{"cmd", "sketch.set_value"}, {"sketch", f}, {"constraint", d}, {"expr", "9"}}) == no);
        CHECK(err(s, {{"cmd", "feature.delete"}, {"feature", k}}).find("Copy of Sketch 1") != std::string::npos); ok(s, {{"cmd", "sketch.set_plane"}, {"sketch", f}, {"plane", "XY"}, {"offset", "10"}}); noErrors(s); NEAR(vol(s, loft), 2500, 1e-3); CHECK(err(s, {{"cmd", "sketch.release"}, {"sketch", a}}) == "This sketch does not follow a different sketch");
        ok(s, {{"cmd", "save"}, {"path", "plane.vrcad"}}); Session t; ok(t, {{"cmd", "load"}, {"path", "plane.vrcad"}}); noErrors(t); ok(t, {{"cmd", "sketch.set_value"}, {"sketch", k}, {"constraint", d}, {"expr", "30"}}); noErrors(t); NEAR(vol(t, loft), 3000, 1e-3); json bad; std::ifstream("plane.vrcad") >> bad; for (auto& x : bad["features"]) if (x["p"].contains("follows")) x["p"]["follows"] = 999; std::ofstream("plane.vrcad") << bad; err(t, {{"cmd", "load"}, {"path", "plane.vrcad"}});
        ok(s, {{"cmd", "sketch.release"}, {"sketch", f}}); ok(s, {{"cmd", "sketch.open"}, {"sketch", f}}); ok(s, {{"cmd", "sketch.set_value"}, {"constraint", d}, {"expr", "15"}}); NEAR(high(f), 10015, 1e-6); NEAR(high(k), 10025, 1e-6);
    }
    {   // The model edges in a copy do not follow the solid. The first sketch continues to follow it.
        Session s; int k = profile(s, "XY", rect(0, 0, 30, 20)); int b = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "10"}})["feature"]; s.wait(); int q = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", faceAt(s, b, {0, 0, 1}, 10)}})["sketch"]; s.wait();
        int g = ok(s, {{"cmd", "sketch.project"}, {"body", b}, {"edges", {edgeAt(s, b, {30, 10, 10})}}})["ids"][0]; ok(s, {{"cmd", "sketch.close"}}); s.wait(); int a = ok(s, {{"cmd", "sketch.begin"}, {"copy", q}, {"plane", "XZ"}})["sketch"]; noErrors(s); json x = pointOf(s, q, g, 1), y = pointOf(s, a, g, 1); NEAR(x[0].get<double>(), y[0].get<double>(), 1e-9); NEAR(x[1].get<double>(), y[1].get<double>(), 1e-9); CHECK(sk(s, a)["dof"] == 0);
    }
}
static void ownPad() {   // Issue 109: a sketch on a face follows only the pad that made the face.
    auto z = [](Session& s, int k) { s.wait(); return sk(s, k)["origin"][2].get<double>(); };
    auto pad = [](Session& s, double x, const char* op) { int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{x, 0}}}, {"radius", "5"}}); return ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "h"}, {"op", op}})["feature"].get<int>(); };
    for (double x : {50., 0.}) for (const char* op : {"new", "add"}) {
        Session s; setVar(s, "h", "10"); int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "10"}})["feature"]; int p = pad(s, x, op); if (x == 0 && op[0] == 'a') continue;
        int k = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", faceAt(s, b, {0, 0, 1}, 10)}})["sketch"]; setVar(s, "h", "25"); if (op[0] == 'n') { NEAR(z(s, k), 10, 1e-9); ok(s, {{"cmd", "feature.delete"}, {"feature", p}}); NEAR(z(s, k), 10, 1e-9); }
    }
    Session s; setVar(s, "h", "10"); int p = pad(s, 0, "new"); int q = ok(s, {{"cmd", "sketch.begin"}, {"body", p}, {"face", faceAt(s, p, {0, 0, 1}, 10)}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}}}, {"radius", "2"}});
    ok(s, {{"cmd", "feature.add"}, {"type", "pocket"}, {"sketch", q}, {"length", "3"}, {"body", p}}); int k = ok(s, {{"cmd", "sketch.begin"}, {"body", p}, {"face", faceAt(s, p, {0, 0, 1}, 10)}})["sketch"];   // The pocket changed the face, but the pad made it.
    for (const char* h : {"25", "4", "60"}) { setVar(s, "h", h); noErrors(s); NEAR(z(s, q), std::atof(h), 1e-9); NEAR(z(s, k), std::atof(h), 1e-9); }
}
static void laterEdges() {   // Issue 115
    Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; ok(s, {{"cmd", "sketch.close"}}); int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "10"}})["feature"];
    ok(s, {{"cmd", "sketch.open"}, {"sketch", k}}); int e = edgeAt(s, b, {10, 0, 10}); CHECK(e); CHECK(err(s, {{"cmd", "sketch.project"}, {"body", b}, {"edges", {e}}}).find("after the sketch") != std::string::npos); CHECK(!err(s, {{"cmd", "sketch.project"}, {"body", b}, {"corners", {{10, 10, 10}}}}).empty());
    int q = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; ok(s, {{"cmd", "sketch.close"}}); int f = ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", b}, {"edges", {edgeAt(s, b, {10, 10, 5})}}, {"radius", "4"}})["feature"]; ok(s, {{"cmd", "sketch.open"}, {"sketch", q}});
    ok(s, {{"cmd", "sketch.project"}, {"body", b}, {"edges", {edgeAt(s, b, {10, -2, 10})}}}); noErrors(s);   // The fillet made this edge shorter. The sketch uses the full edge.
    const double x = 6 + 4 * std::sqrt(0.5); int r = edgeAt(s, b, {x, x, 10}); CHECK(r); CHECK(err(s, {{"cmd", "sketch.project"}, {"body", b}, {"edges", {r}}}).find("Fillet") != std::string::npos);
    CHECK(!err(s, {{"cmd", "feature.move"}, {"feature", q}, {"before", b}}).empty()); ok(s, {{"cmd", "feature.move"}, {"feature", q}, {"before", 0}}); ok(s, {{"cmd", "sketch.project"}, {"body", b}, {"edges", {edgeAt(s, b, {x, x, 10})}}}); noErrors(s); (void)f;
}
static void rowsTest() {   // A line pattern with two directions, two sides, the full length, and copies that the user leaves out
    Session s; setVar(s, "n", "4"); const int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"op", "new"}, {"x", "100"}, {"y", "60"}, {"z", "5"}})["feature"];
    const int h = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"op", "cut"}, {"body", b}, {"radius", "2"}, {"height", "5"}, {"at", {-40, -20, 0}}})["feature"]; noErrors(s); const double hole = std::numbers::pi * 20; const int axis = ok(s, {{"cmd", "feature.add"}, {"type", "datum"}, {"kind", "axis"}, {"from", {{{"axis", "Z"}}}}})["feature"];
    auto holes = [&] { return (30000 - volume(s.wait()->bodies.at(b).shape)) / hole; }; auto at = [&](int f, int i, int j) { const json l = ok(s, {{"cmd", "feature.copies"}, {"feature", f}}); for (auto& q : l["copies"]) if (q["index"][0] == i && q["index"][1] == j) return q; return json{{"at", {0, 0, 0}}, {"off", false}}; };
    const int f = ok(s, {{"cmd", "feature.add"}, {"type", "linear"}, {"source", h}, {"axis", "X"}, {"count", "n"}, {"step", "20"}, {"count2", "3"}, {"step2", "15"}})["feature"]; noErrors(s); NEAR(holes(), 12, 1e-6); auto edit = [&](json c) { c["cmd"] = "feature.edit"; c["feature"] = f; return s.exec(c); };
    NEAR(at(f, 3, 2)["at"][0], 20, 1e-6); NEAR(at(f, 3, 2)["at"][1], 10, 1e-6); NEAR(at(f, 3, 2)["at"][2], 2.5, 0.1);   // Without "axis2", the second direction is Y.
    edit({{"axis2_datum", axis}}); noErrors(s); NEAR(at(f, 3, 2)["at"][1], -20, 1e-6); NEAR(at(f, 3, 2)["at"][2], 32.5, 0.1); edit({{"axis2", ""}}); noErrors(s); NEAR(holes(), 12, 1e-6);   // A construction axis
    edit({{"skip", {{1, 1}, {3, 2}}}}); noErrors(s); NEAR(holes(), 10, 1e-6); CHECK(at(f, 1, 1)["off"] == true && at(f, 2, 1)["off"] == false); setVar(s, "n", "5"); noErrors(s); NEAR(holes(), 13, 1e-6); setVar(s, "n", "3"); NEAR(holes(), 8, 1e-6); setVar(s, "n", "4");
    json j; ok(s, {{"cmd", "save"}, {"path", "rows.vrcad"}}); std::ifstream("rows.vrcad") >> j; CHECK(j["version"] == 18); { Session z; ok(z, {{"cmd", "load"}, {"path", "rows.vrcad"}}); noErrors(z); NEAR(volume(z.wait()->bodies.at(b).shape), volume(s.wait()->bodies.at(b).shape), 1e-6); }
    edit({{"skip", json::array()}, {"full", true}, {"step", "60"}, {"step2", "30"}}); noErrors(s); NEAR(holes(), 12, 1e-6); NEAR(at(f, 3, 2)["at"][0], 20, 1e-6); NEAR(at(f, 3, 2)["at"][1], 10, 1e-6);
    edit({{"full", false}, {"step", "20"}, {"step2", "15"}, {"axis2", "Z"}}); CHECK(s.wait()->errors.empty()); edit({{"axis2", "X"}}); CHECK(s.wait()->errors.count(f)); edit({{"axis2", ""}}); noErrors(s); NEAR(holes(), 12, 1e-6);
    edit({{"count2", ""}}); noErrors(s); NEAR(holes(), 4, 1e-6); ok(s, {{"cmd", "save"}, {"path", "rows.vrcad"}}); std::ifstream("rows.vrcad") >> j; CHECK(j["version"] == 17);
    CHECK(edit({{"skip", {1, 2}}})["ok"] != true); edit({{"skip", {{1, 0}, {2, 0}, {3, 0}}}}); CHECK(s.wait()->errors.count(f)); CHECK(at(f, 2, 0)["off"] == true); edit({{"skip", json::array()}}); noErrors(s); ok(s, {{"cmd", "feature.delete"}, {"feature", f}});
    ok(s, {{"cmd", "feature.edit"}, {"feature", h}, {"at", {0, 0, 0}}}); const int g = ok(s, {{"cmd", "feature.add"}, {"type", "linear"}, {"source", h}, {"axis", "X"}, {"count", "5"}, {"step", "10"}, {"both", true}, {"count2", "4"}, {"step2", "10"}, {"both2", true}})["feature"]; noErrors(s); NEAR(holes(), 20, 1e-6);   // An even number has one more copy on the first side.
    NEAR(at(g, -2, -1)["at"][0], -20, 1e-6); NEAR(at(g, -2, -1)["at"][1], -10, 1e-6); NEAR(at(g, 2, 2)["at"][1], 20, 1e-6); ok(s, {{"cmd", "feature.delete"}, {"feature", g}});
    TopTools_IndexedMapOfShape m; const TopoDS_Shape q = s.wait()->bodies.at(b).shape; TopExp::MapShapes(q, TopAbs_EDGE, m); int side = 0; for (int i = 1; i <= m.Extent(); ++i) { const EdgeSig e = edgeSig(q, i); if (e.kind == 1 && std::fabs(e.dir.y) > 0.9) side = i; }   // The second direction follows an edge.
    const int k = ok(s, {{"cmd", "feature.add"}, {"type", "linear"}, {"source", h}, {"axis", "X"}, {"count", "2"}, {"step", "10"}, {"count2", "2"}, {"step2", "10"}, {"axis2_body", b}, {"axis2_edge", side}})["feature"]; noErrors(s); NEAR(holes(), 4, 1e-6); NEAR(std::fabs((double)at(k, 1, 1)["at"][1]), 10, 1e-6);
    const int p = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"op", "cut"}, {"body", b}, {"radius", "1"}, {"height", "5"}, {"at", {20, 20, 0}}})["feature"]; const double before = volume(s.wait()->bodies.at(b).shape);
    ok(s, {{"cmd", "feature.add"}, {"type", "polar"}, {"source", p}, {"axis", "Z"}, {"count", "4"}, {"angle", "360"}, {"skip", {{2, 0}}}}); noErrors(s); NEAR(before - volume(s.wait()->bodies.at(b).shape), 2 * hole / 4, 1e-6);
}
// Rings that overlap in one plane. The height of the joined solid at each point gives the volume.
static void ringPatternTest() {
    std::mt19937 g(5); const double R = 17, r = 3, h = 0.2;
    for (int k = 0; k < 8; ++k) {
        std::vector<gp_Pnt> c{gp_Pnt(0, 0, 0)}; for (int i = 0; i < 1 + k % 3; ++i) { const double x = (double)(g() % 250) / 10, y = (double)(g() % 250) / 10; c.push_back(gp_Pnt(x, y, 0)); } double want = 0;
        for (double x = -30; x < 45; x += h) for (double y = -30; y < 45; y += h) { double z = 0; for (auto& q : c) { const double d = std::hypot(x - q.X(), y - q.Y()) - R; if (std::fabs(d) < r) z = std::max(z, std::sqrt(r * r - d * d)); } want += 2 * z * h * h; }
        auto ring = [&](const gp_Pnt& p) { return BRepPrimAPI_MakeTorus(gp_Ax2(p, gp_Dir(0, 0, 1)), R, r).Shape(); }; TopoDS_Compound more; BRep_Builder b; b.MakeCompound(more); for (size_t i = 1; i < c.size(); ++i) b.Add(more, ring(c[i]));
        const TopoDS_Shape q = boolean(ring(c[0]), more, '+'); CHECK(BRepCheck_Analyzer(q).IsValid()); NEAR(volume(q), want, 0.005 * want);
    }
}
static void roundCentres() {   // Issue 44: the centres on a face
    Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "40"}, {"y", "40"}, {"z", "10"}})["feature"], top = faceAt(s, b, {0, 0, 1}, 10);
    auto info = ok(s, {{"cmd", "face_info"}, {"body", b}, {"face", top}}); CHECK(info["centers"].empty()); NEAR(info["origin"][2], 10, 1e-9); NEAR(info["xdir"][0], 1, 1e-9);
    int k = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", top}})["sketch"]; for (double x : {-8., 8.}) ok(s, {{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {{x, 3}}}});
    ok(s, {{"cmd", "feature.add"}, {"type", "hole"}, {"sketch", k}, {"diameter", "4"}, {"through", true}}); noErrors(s);
    auto c = ok(s, {{"cmd", "face_info"}, {"body", b}, {"face", faceAt(s, b, {0, 0, 1}, 10)}})["centers"]; CHECK(c.size() == 2);
    for (auto& q : c) { NEAR(std::fabs(q[0].get<double>()), 8, 1e-6); NEAR(q[1], 3, 1e-6); NEAR(q[2], 10, 1e-6); }
    for (int i = 1; i <= 8; ++i) { auto f = ok(s, {{"cmd", "face_info"}, {"body", b}, {"face", i}}); if (f["kind"] == "cylinder") CHECK(f["centers"].empty()); }
}
static void patternSources() {   // Issue 192: one pattern copies a boss and its hole.
    Session s; auto box = [&](const char* x, const char* z, json at, const char* op) { return (int)ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", x}, {"y", x}, {"z", z}, {"at", at}, {"op", op}})["feature"]; };
    const int plate = box("60", "5", {0, 0, 0}, "new"), boss = box("10", "10", {-20, 0, 0}, "add"), hole = box("4", "20", {-20, 0, -5}, "cut"); noErrors(s);
    const double was = vol(s), one = 100 * 5 - 16 * 10; NEAR(was, 60 * 60 * 5 + one, 1e-6);
    const int p = ok(s, {{"cmd", "feature.add"}, {"type", "linear"}, {"sources", {hole, boss, hole}}, {"axis", "X"}, {"count", "3"}, {"step", "20"}})["feature"]; noErrors(s); NEAR(vol(s), was + 2 * one, 1e-6);
    // The order in the history is important, not the order of the selection. A pattern of this pattern copies both.
    const int m = ok(s, {{"cmd", "feature.add"}, {"type", "linear"}, {"source", p}, {"axis", "Y"}, {"count", "2"}, {"step", "15"}})["feature"]; noErrors(s); NEAR(vol(s), was + 4 * one, 1e-6);
    ok(s, {{"cmd", "save"}, {"path", "sources.vrcad"}}); { Session z; ok(z, {{"cmd", "load"}, {"path", "sources.vrcad"}}); noErrors(z); NEAR(vol(z), vol(s), 1e-6); }
    ok(s, {{"cmd", "feature.edit"}, {"feature", boss}, {"z", "15"}}); noErrors(s); NEAR(vol(s), 60 * 60 * 5 + 5 * (100 * 10 - 16 * 15), 1e-6);
    ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"source", boss}}); noErrors(s); NEAR(vol(s), 60 * 60 * 5 + 5 * 100 * 10 - 16 * 15, 1e-6); ok(s, {{"cmd", "undo"}}); noErrors(s);
    // One source uses the older form. The features stay after their sources.
    ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"sources", json::array({hole})}}); noErrors(s); ok(s, {{"cmd", "undo"}}); noErrors(s);
    err(s, {{"cmd", "feature.move"}, {"feature", p}, {"before", boss}}); err(s, {{"cmd", "feature.delete"}, {"feature", hole}}); err(s, {{"cmd", "feature.edit"}, {"feature", p}, {"sources", {boss, m}}}); err(s, {{"cmd", "feature.add"}, {"type", "mirror"}, {"sources", {boss, 99}}});
    ok(s, {{"cmd", "feature.suppress"}, {"feature", hole}, {"on", true}}); s.wait(); json e = s.state(); bool told = false; for (auto& f : e["features"]) if (f["id"] == p) told = f.value("error", std::string()).find("hidden") != std::string::npos; CHECK(told); (void)plate;
}
static void patternRefs() {   // Issue 53
    Session s; setVar(s, "c", "30"); auto m = [&](int b) { return ok(s, {{"cmd", "measure"}, {"body", b}}); };
    int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "20"}, {"height", "5"}, {"at", {"c", 0, 0}}})["feature"]; noErrors(s);
    int h = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "2"}, {"height", "9"}, {"at", {"c + 14", 0, 0}}, {"op", "add"}, {"body", b}})["feature"]; noErrors(s);
    int round = 0; for (int i = 1; i <= 8 && !round; ++i) { auto f = ok(s, {{"cmd", "face_info"}, {"body", b}, {"face", i}}); if (f["radius"] == 20) round = i; }
    const double plate = PI * 400 * 5, boss = PI * 4 * 4; int p = ok(s, {{"cmd", "feature.add"}, {"type", "polar"}, {"source", h}, {"count", "6"}, {"axis_body", b}, {"axis_face", round}})["feature"]; noErrors(s); NEAR(vol(s, b), plate + 6 * boss, 1e-3);
    setVar(s, "c", "-50"); noErrors(s); NEAR(vol(s, b), plate + 6 * boss, 1e-3); NEAR(m(b)["min"][0], -70, 1e-6);   // The axis follows the plate.
    CHECK(edgeAt(s, b, {-64 - 2, 0, 9}) || edgeAt(s, b, {-64 + 2, 0, 9}));
    // The state tells the interface what the axis is, and the user can select the main axis again.
    auto shown = [&](int id) { json z = s.state(); for (auto& f : z["features"]) if (f["id"] == id) return f; return json(); }; CHECK(shown(p)["axis_face"] == true); CHECK(!shown(p).contains("axis_sig"));
    ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"axis", "Z"}}); s.wait(); CHECK(!shown(p).contains("axis_face")); CHECK(std::fabs(m(b)["max"][0].get<double>()) > 30); ok(s, {{"cmd", "undo"}}); noErrors(s); NEAR(vol(s, b), plate + 6 * boss, 1e-3);
    int flat = faceAt(s, b, {0, 0, 1}, 5); CHECK(flat); err(s, {{"cmd", "feature.add"}, {"type", "polar"}, {"source", h}, {"count", "3"}, {"axis_body", b}, {"axis_face", flat}}); err(s, {{"cmd", "feature.add"}, {"type", "mirror"}, {"body", b}, {"plane_body", b}, {"plane_face", round}});
    err(s, {{"cmd", "feature.edit"}, {"feature", p}, {"plane_face", flat}});
    ok(s, {{"cmd", "save"}, {"path", "refs.vrcad"}}); { Session z; ok(z, {{"cmd", "load"}, {"path", "refs.vrcad"}}); noErrors(z); NEAR(vol(z), vol(s), 1e-3); }
    // A line pattern along an edge, and a mirror at a face
    Session q; int a = ok(q, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "40"}, {"y", "40"}, {"z", "5"}})["feature"]; noErrors(q);
    int t = ok(q, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", a}, {"rz", "30"}})["feature"]; noErrors(q); const double C = std::cos(PI / 6), S = 0.5;
    int e = edgeAt(q, a, {20 * S, -20 * C, 5}); CHECK(e); int d = ok(q, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "1"}, {"height", "9"}, {"at", {0, 0, 0}}, {"op", "add"}, {"body", a}})["feature"]; noErrors(q); e = edgeAt(q, a, {20 * S, -20 * C, 5});
    int l = ok(q, {{"cmd", "feature.add"}, {"type", "linear"}, {"source", d}, {"count", "2"}, {"step", "10"}, {"axis_body", a}, {"axis_edge", e}})["feature"]; noErrors(q); NEAR(vol(q, a), 8000 + 2 * PI * 4, 1e-3);
    auto far = [&](double x, double y) { for (int i : {1, -1}) for (int j : {1, -1}) for (int g : {1, -1}) if (edgeAt(q, a, {x * i + g, y * i, 9})) return j != 0; return false; };
    CHECK(far(10 * C, 10 * S)); ok(q, {{"cmd", "feature.edit"}, {"feature", t}, {"rz", "0"}}); noErrors(q); CHECK(far(10, 0)); (void)l;   // The direction follows the edge.
    int side = faceAt(q, a, {1, 0, 0}, 20); CHECK(side); int r = ok(q, {{"cmd", "feature.add"}, {"type", "mirror"}, {"body", a}, {"plane_body", a}, {"plane_face", side}})["feature"]; noErrors(q); NEAR(vol(q, a), 2 * (8000 + 2 * PI * 4), 1e-3);
    ok(q, {{"cmd", "feature.edit"}, {"feature", a}, {"x", "60"}}); noErrors(q); NEAR(vol(q, a), 2 * (12000 + 2 * PI * 4), 1e-3); auto z = ok(q, {{"cmd", "measure"}, {"body", a}}); NEAR(z["max"][0], 90, 1e-6);
    ok(q, {{"cmd", "feature.edit"}, {"feature", r}, {"plane", "YZ"}}); noErrors(q); z = ok(q, {{"cmd", "measure"}, {"body", a}}); NEAR(z["max"][0], 30, 1e-6);
}
static void draftBesideSurface() {   // An edge that is parallel to the new surface stopped the program in OpenCASCADE. See scripts/patches/occt-parallel-draft.patch.
    Session s; const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"];
    ok(s, {{"cmd", "sketch.add"}, {"kind", "text"}, {"points", {{-13.558, 0}, {10, -35}}}, {"text", "D"}, {"outline", {{{0, 0}, {1, 0}, {1, 0.5}, {0, 0.5}}, {{0.25, 0.125}, {0.75, 0.125}, {0.5, 0.6, 0.25, 0.375}}}}}); ok(s, {{"cmd", "sketch.close"}});
    const int b = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "-4"}})["feature"];
    ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "12"}, {"z", "12"}, {"at", {-1, -19, 0}}, {"op", "add"}}); noErrors(s); const double v = vol(s);
    for (int face = 1; face <= 8; ++face) { s.exec({{"cmd", "feature.add"}, {"type", "draft"}, {"body", b}, {"faces", {face}}, {"angle", "3.5"}}); s.wait(); ok(s, {{"cmd", "undo"}}); }
    noErrors(s); NEAR(vol(s), v, 1e-6);
}
static void edgePaths() {   // Issue 240: edges as a path, twist, size at the end, direction of the shape
    auto edge = [](Session& s, int body, Vec3 m) { auto& q = s.wait()->bodies.at(body).shape; for (int i = 1; i < 400; ++i) try { const EdgeSig e = edgeSig(q, i); if (std::hypot(e.mid.x - m.x, e.mid.y - m.y, e.mid.z - m.z) < 1e-3) return i; } catch (const KernelError&) { break; } ++failed; std::printf("  FAIL no edge\n"); return 0; };
    auto box = [](Session& s, json size) { json c = {{"cmd", "feature.add"}, {"type", "box"}}; c.update(size); return (int)ok(s, c)["feature"]; };
    auto valid = [](Session& s, int b) { CHECK(BRepCheck_Analyzer(s.wait()->bodies.at(b).shape).IsValid()); };
    auto error = [](Session& s, int f) { auto r = s.wait(); return r->errors.count(f) ? r->errors.at(f) : std::string(); };
    const auto rim = [](double x, double y) { return PI / 4 * (2 * x + 2 * y) - 8.0 / 3; };   // A quarter of a circle along four edges, with mitred corners
    {   // A groove along the upper edges. It follows the solid.
        Session s; const int b = box(s, {{"x", "60"}, {"y", "40"}, {"z", "10"}, {"at", {30, 20, 0}}}); Vec3 lo, hi; exactBounds(s.wait()->bodies.at(b).shape, lo, hi); const double x = lo.x, y = lo.y, z = hi.z;
        const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "YZ"}, {"offset", std::to_string(x)}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{y, z}, {y + 1, z}}}}); ok(s, {{"cmd", "sketch.close"}});
        const json l = {edge(s, b, {x + 60, y + 20, z}), edge(s, b, {x + 30, y, z}), edge(s, b, {x, y + 20, z}), edge(s, b, {x + 30, y + 40, z})};
        const int up = edge(s, b, {x, y, 5});
        const int f = ok(s, {{"cmd", "feature.add"}, {"type", "sweep"}, {"op", "cut"}, {"sketch", k}, {"path_body", b}, {"path_edges", l}})["feature"]; noErrors(s); NEAR(vol(s, b), 24000 - rim(60, 40), 1e-3); valid(s, b);
        json st = s.state(); CHECK(st["features"].back()["path_count"] == 4 && st["features"].back()["path_body"] == b && !st["features"].back().contains("path_sigs"));
        json in = ok(s, {{"cmd", "feature.show_before"}, {"feature", f}}); CHECK(in["path_edges"].size() == 4 && in["lost"] == 0); ok(s, {{"cmd", "feature.show_before"}, {"feature", 0}});
        ok(s, {{"cmd", "save"}, {"path", "ep.vrcad"}}); { std::ifstream i("ep.vrcad"); CHECK(json::parse(i)["version"] == 8); } Session q; ok(q, {{"cmd", "load"}, {"path", "ep.vrcad"}}); noErrors(q); NEAR(vol(q, b), vol(s, b), 1e-6);
        ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"y", "50"}, {"at", {30, 25, 0}}}); noErrors(s); NEAR(vol(s, b), 30000 - rim(60, 50), 1e-3);
        ok(s, {{"cmd", "undo"}}); NEAR(vol(s, b), 24000 - rim(60, 40), 1e-3);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"path_edges", {l[1]}}}); noErrors(s); NEAR(vol(s, b), 24000 - PI / 4 * 60, 1e-3); CHECK(s.state()["features"].back()["path_count"] == 1);
        CHECK(err(s, {{"cmd", "feature.edit"}, {"feature", f}, {"path_edges", {l[1], l[3]}}}) == "The path must be one connected line");
        CHECK(err(s, {{"cmd", "feature.edit"}, {"feature", f}, {"path_edges", {l[1], l[2], up}}}) == "The path must be one line without branches");
        CHECK(!err(s, {{"cmd", "feature.edit"}, {"feature", f}, {"path_edges", {9999}}}).empty()); CHECK(!err(s, {{"cmd", "feature.edit"}, {"feature", f}, {"twist", "1e9"}}).empty()); CHECK(!err(s, {{"cmd", "feature.edit"}, {"feature", f}, {"scale_end", "0"}}).empty());
        CHECK(!err(s, {{"cmd", "feature.edit"}, {"feature", f}, {"orientation", "back"}}).empty()); CHECK(!err(s, {{"cmd", "feature.edit"}, {"feature", b}, {"path_edges", {1}}}).empty());
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"path_edges", l}, {"scale_end", "2"}}); CHECK(error(s, f) == "A closed path cannot have a different size at its end");
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"path_edges", {l[0], l[1]}}, {"scale_end", ""}, {"twist", "90"}}); CHECK(error(s, f).find("corner") != std::string::npos);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"path_edges", {l[0], l[1]}}, {"twist", ""}}); noErrors(s); CHECK(!s.state()["features"].back().contains("twist"));
    }
    {   // One vertical edge: twist and size. The start is near the shape, thus at the top here.
        Session s; const int b = box(s, {{"x", "10"}, {"y", "10"}, {"z", "50"}}); Vec3 lo, hi; exactBounds(s.wait()->bodies.at(b).shape, lo, hi);
        for (double z : {lo.z, hi.z}) {
            const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}, {"offset", std::to_string(z)}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{lo.x - 3, lo.y - 2}, {lo.x + 3, lo.y + 2}}}}); ok(s, {{"cmd", "sketch.close"}});
            const int f = ok(s, {{"cmd", "feature.add"}, {"type", "sweep"}, {"op", "new"}, {"sketch", k}, {"path_body", b}, {"path_edges", {edge(s, b, {lo.x, lo.y, (lo.z + hi.z) / 2})}}, {"twist", "90"}})["feature"]; noErrors(s); NEAR(vol(s, f), 1200, 0.05); valid(s, f);
            Vec3 a, c; exactBounds(s.wait()->bodies.at(f).shape, a, c); CHECK(c.y - a.y > 6 - 1e-3 && c.x - a.x < 7.3);
            ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"twist", ""}, {"scale_end", "0.5"}}); noErrors(s); NEAR(vol(s, f), 700, 1e-3);
            auto& q = s.wait()->bodies.at(f).shape; double far = 0; for (TopExp_Explorer v(q, TopAbs_VERTEX); v.More(); v.Next()) { const gp_Pnt p = BRep_Tool::Pnt(TopoDS::Vertex(v.Current())); if (std::fabs(p.Z() - z) < 1e-6) far = std::max(far, std::fabs(p.X() - lo.x)); } NEAR(far, 3, 1e-6);   // The full size is at the sketch.
            ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"twist", "720"}, {"scale_end", "2"}}); noErrors(s); NEAR(vol(s, f), 2800, 0.1); valid(s, f);
        }
    }
    {   // A sketch as the path, with the same options
        Session s; const int k = profile(s, "XY", {{"kind", "rect"}, {"points", {{-1, -1}, {1, 1}}}}), p = profile(s, "XZ", {{"kind", "spline"}, {"points", {{0, 0}, {5, 20}, {0, 40}, {10, 60}}}});
        const int f = ok(s, {{"cmd", "feature.add"}, {"type", "sweep"}, {"sketch", k}, {"path", p}, {"orientation", "fixed"}})["feature"]; noErrors(s); NEAR(vol(s, f), 240, 1e-3); const double turn = [&] { ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"orientation", "path"}}); noErrors(s); return vol(s, f); }(); CHECK(turn > 180 && turn < 260);
        CHECK(!s.state()["features"].back().contains("orientation"));
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"twist", "360"}}); noErrors(s); NEAR(vol(s, f), turn, 0.5); valid(s, f);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"twist", ""}, {"orientation", "upright"}}); CHECK(!error(s, f).empty());   // The path goes up.
    }
    {   // The side of the shape is parallel to the axis of the arc, and touches the arc. OpenCASCADE gave an exception for the distance.
        Session s; const int k = profile(s, "XY", {{"kind", "rect"}, {"points", {{-1, -1}, {0, 1}}}}), p = profile(s, "XZ", {{"kind", "arc_center"}, {"points", {{10, 0}, {0, 0}, {10, 10}}}});
        const int f = ok(s, {{"cmd", "feature.add"}, {"type", "sweep"}, {"sketch", k}, {"path", p}})["feature"]; CHECK(error(s, f).empty()); CHECK(vol(s, f) > 10);
    }
    {   // An edge that is not flat: the line between two cylinders. A bead along it, and copies of a pin.
        Session s; const int a = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "20"}, {"height", "80"}})["feature"];
        const int k = profile(s, "YZ", {{"kind", "circle"}, {"points", {{0, 40}, {12, 40}}}}); ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "50"}}); noErrors(s); const double v = vol(s, a);
        int e = 0; json all; { auto& q = s.wait()->bodies.at(a).shape; for (int i = 1; i < 100; ++i) try { const EdgeSig g = edgeSig(q, i); if (g.kind > 1 && g.kind < 10 && g.mid.x < 25 && std::fabs(g.mid.z - 40) < 13) e = i; } catch (const KernelError&) { break; } } all = ok(s, {{"cmd", "edge_group"}, {"body", a}, {"edges", {e}}})["edges"];
        json c = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}, {"offset", "40"}}); ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{16, 12}, {17.5, 12}}}}); ok(s, {{"cmd", "sketch.close"}});
        const int f = ok(s, {{"cmd", "feature.add"}, {"type", "sweep"}, {"op", "new"}, {"sketch", c["sketch"]}, {"path_body", a}, {"path_edges", all}})["feature"]; noErrors(s); valid(s, f); double len = 0; for (int i : all) len += edgeSig(s.wait()->bodies.at(a).shape, i).length; NEAR(vol(s, f), PI * 2.25 * len, 2);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"twist", "360"}}); noErrors(s); valid(s, f); NEAR(vol(s, f), PI * 2.25 * len, 2);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"twist", "100"}}); CHECK(error(s, f).find("full turn") != std::string::npos); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"twist", ""}}); noErrors(s);
        const int d = ok(s, {{"cmd", "feature.add"}, {"type", "sphere"}, {"radius", "1"}, {"op", "new"}, {"at", {16, 12, 40}}})["feature"];
        const int n = ok(s, {{"cmd", "feature.add"}, {"type", "path_pattern"}, {"body", d}, {"count", "8"}, {"path_body", a}, {"path_edges", all}})["feature"]; noErrors(s); NEAR(vol(s, d), 8 * PI * 4 / 3, 1e-3); CHECK(error(s, n).empty()); NEAR(vol(s, a), v, 1e-6);
    }
}
static void fills() {
    auto error = [](Session& s, int f) { auto r = s.wait(); auto i = r->errors.find(f); return i == r->errors.end() ? std::string() : i->second; };
    auto valid = [](Session& s, int b) { auto r = s.wait(); auto i = r->bodies.find(b); CHECK(i != r->bodies.end() && BRepCheck_Analyzer(i->second.shape).IsValid()); };
    auto top = [](Session& s, int b) { auto r = s.wait(); const auto& q = r->bodies.at(b).shape; TopTools_IndexedMapOfShape m; TopExp::MapShapes(q, TopAbs_FACE, m); int n = 0; double z = -1e9; for (int i = 1; i <= m.Extent(); ++i) { const FaceInfo f = faceInfo(q, i); if (f.planar && f.normal.z > 0.99 && f.origin.z > z) { z = f.origin.z; n = i; } } return n; };
    auto shapes = [](Session& s, int f) { s.wait(); const json st = s.state(); for (auto& x : st["features"]) if (x["id"] == f) return x.value("shapes", 0); return -1; };
    auto plate = [](Session& s, const char* x, const char* y) { const int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", x}, {"y", y}, {"z", "4"}})["feature"]; s.wait(); return b; };
    const double hex = std::sqrt(3.0) / 2;
    {   // Each shape, through all. The volume gives the number of shapes.
        Session s; const int b = plate(s, "100", "60"), n = top(s, b); const json base = {{"cmd", "feature.add"}, {"type", "fill"}, {"faces", {n}}, {"body", b}, {"size", "8"}, {"wall", "2"}, {"border", "5"}, {"through", true}};
        json pre = ok(s, {{"cmd", "fill.preview"}, {"face", n}, {"body", b}, {"size", "8"}, {"wall", "2"}, {"border", "5"}}); CHECK(pre["error"] == "" && pre["count"] > 30 && pre["lines"].size() == pre["count"] && pre["lines"][0].size() == 7);
        const TopoDS_Shape old = s.wait()->bodies.at(b).shape; const int f = ok(s, base)["feature"]; noErrors(s); valid(s, b);
        CHECK(removes(old, s.wait()->bodies.at(b).shape)); CHECK(!removes(old, old)); CHECK(!removes(s.wait()->bodies.at(b).shape, old));   // If this is incorrect, each cut needs a second boolean.
        const int k = shapes(s, f); CHECK(k == pre["count"]); NEAR(vol(s, b), 24000 - k * 64 * hex * 4, 1e-2);
        auto edit = [&](json c) { c["cmd"] = "feature.edit"; c["feature"] = f; ok(s, c); };
        edit({{"shape", "round"}}); noErrors(s); valid(s, b); CHECK(shapes(s, f) >= k); NEAR(vol(s, b), 24000 - shapes(s, f) * PI * 16 * 4, 1e-1);
        edit({{"shape", "slot"}, {"length", "20"}}); noErrors(s); valid(s, b); CHECK(shapes(s, f) > 10); NEAR(vol(s, b), 24000 - shapes(s, f) * (PI * 16 + 12 * 8) * 4, 1e-1);
        edit({{"shape", "diamond"}}); noErrors(s); valid(s, b); CHECK(shapes(s, f) > 20); NEAR(vol(s, b), 24000 - shapes(s, f) * 64 * 4, 1e-2);
        edit({{"angle", "30"}, {"depth", "1.5"}}); noErrors(s); valid(s, b); NEAR(vol(s, b), 24000 - shapes(s, f) * 64 * 1.5, 1e-2);
        edit({{"angle", ""}, {"shape", "honeycomb"}, {"depth", "-1"}}); noErrors(s); valid(s, b); CHECK(shapes(s, f) == k); NEAR(vol(s, b), 24000 + k * 64 * hex, 1e-2);   // Raised shapes
        edit({{"depth", "0"}}); CHECK(error(s, f) == "The depth must not be zero"); edit({{"depth", "1"}, {"border", "40"}}); CHECK(error(s, f) == "No shape fits in this face. Use a smaller size or a smaller border");
        edit({{"border", "0"}, {"wall", "0"}}); CHECK(error(s, f) == "The wall between the shapes must be more than zero"); edit({{"wall", "0.1"}, {"size", "0.3"}}); CHECK(error(s, f) == "The pattern has too many shapes. Use a larger size");
        edit({{"wall", "2"}, {"size", "8"}, {"border", "-1"}}); CHECK(error(s, f) == "The border must not be negative"); edit({{"border", "1"}, {"shape", "slot"}, {"length", "7"}}); CHECK(error(s, f) == "The length of a slot must be more than its width");
        CHECK(!err(s, {{"cmd", "feature.edit"}, {"feature", f}, {"shape", "star"}}).empty()); CHECK(!err(s, {{"cmd", "feature.edit"}, {"feature", f}, {"faces", {1, 2}}}).empty()); CHECK(!err(s, {{"cmd", "feature.add"}, {"type", "fill"}, {"size", "8"}, {"wall", "2"}, {"depth", "1"}}).empty());
    }
    {   // Shapes that the border cuts: the full area in the border is open, without the walls.
        Session s; const int b = plate(s, "100", "60"), n = top(s, b); const int f = ok(s, {{"cmd", "feature.add"}, {"type", "fill"}, {"faces", {n}}, {"body", b}, {"size", "8"}, {"wall", "2"}, {"border", "5"}, {"through", true}, {"partial", true}})["feature"]; noErrors(s); valid(s, b);
        const double open = 90 * 50 * 0.64; NEAR((24000 - vol(s, b)) / 4, open, 0.05 * open);
        auto r = s.wait(); Vec3 lo, hi; exactBounds(r->bodies.at(b).shape, lo, hi); int out = 0; TopTools_IndexedMapOfShape m; TopExp::MapShapes(r->bodies.at(b).shape, TopAbs_VERTEX, m);
        for (int i = 1; i <= m.Extent(); ++i) { const gp_Pnt p = BRep_Tool::Pnt(TopoDS::Vertex(m(i))); const double d = std::min({p.X() - lo.x, hi.x - p.X(), p.Y() - lo.y, hi.y - p.Y()}); out += d > 1e-3 && d < 4.999; } CHECK(out == 0);
        const json pre = ok(s, {{"cmd", "fill.preview"}, {"feature", f}}); CHECK(pre["count"] == shapes(s, f)); CHECK(ok(s, {{"cmd", "fill.preview"}, {"feature", f}, {"partial", false}})["count"] < pre["count"]);
    }
    {   // The pattern goes around a hole of the face, and follows the sizes. Undo and the file
        Session s; setVar(s, "w", "100"); const int b = plate(s, "w", "60"); ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "12"}, {"height", "20"}, {"at", {50, 30, -5}}, {"op", "cut"}}); s.wait(); Vec3 lo, hi; exactBounds(s.wait()->bodies.at(b).shape, lo, hi); const double v = vol(s, b);
        const int f = ok(s, {{"cmd", "feature.add"}, {"type", "fill"}, {"shape", "round"}, {"faces", {top(s, b)}}, {"body", b}, {"size", "5"}, {"wall", "1"}, {"border", "3"}, {"through", true}})["feature"]; noErrors(s); valid(s, b); const int k = shapes(s, f); CHECK(k > 60); NEAR(vol(s, b), v - k * PI * 6.25 * 4, 0.1);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"partial", true}}); noErrors(s); valid(s, b); CHECK(shapes(s, f) > k); const double cut = vol(s, b); ok(s, {{"cmd", "undo"}}); noErrors(s); CHECK(shapes(s, f) == k);
        CHECK(cut < vol(s, b)); setVar(s, "w", "160"); noErrors(s); valid(s, b); CHECK(shapes(s, f) > 1.4 * k); CHECK(s.state()["features"].back()["face_count"] == 1);
        ok(s, {{"cmd", "save"}, {"path", "fill.vrcad"}}); std::ifstream in("fill.vrcad"); CHECK(json::parse(in)["version"] == 9); Session t; ok(t, {{"cmd", "load"}, {"path", "fill.vrcad"}}); noErrors(t); NEAR(vol(t, b), vol(s, b), 1e-3);
        ok(s, {{"cmd", "feature.show_before"}, {"feature", f}}); CHECK(ok(s, {{"cmd", "feature.show_before"}, {"feature", f}})["faces"].size() == 1); ok(s, {{"cmd", "feature.show_before"}, {"feature", 0}});
    }
    {   // One area of a sketch, and a later change from the sketch to a face
        Session s; const int b = plate(s, "100", "60"); const int k = ok(s, {{"cmd", "sketch.begin"}, {"face", top(s, b)}, {"body", b}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}}}, {"radius", "20"}}); ok(s, {{"cmd", "sketch.close"}}); s.wait();
        const int f = ok(s, {{"cmd", "feature.add"}, {"type", "fill"}, {"sketch", k}, {"areas", {{0, 0}}}, {"size", "4"}, {"wall", "1"}, {"depth", "2"}})["feature"]; noErrors(s); valid(s, b); const int n = shapes(s, f); CHECK(n > 25 && n < 60); NEAR(vol(s, b), 24000 - n * 16 * hex * 2, 1e-2);
        CHECK(ok(s, {{"cmd", "fill.preview"}, {"sketch", k}, {"areas", {{0, 0}}}, {"size", "4"}, {"wall", "1"}})["count"] == n);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"partial", true}, {"border", "1"}, {"depth", "-2"}}); noErrors(s); valid(s, b); NEAR((vol(s, b) - 24000) / 2, PI * 19 * 19 * 0.64, 40);
        ok(s, {{"cmd", "feature.show_before"}, {"feature", f}}); s.wait(); const int face = top(s, b); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"faces", {face}}, {"body", b}}); noErrors(s); CHECK(shapes(s, f) > 100); ok(s, {{"cmd", "feature.show_before"}, {"feature", 0}});
    }
    {   // 300 shapes and more, and a pattern of the pattern
        Session s; const int b = plate(s, "200", "100"); auto t0 = std::chrono::steady_clock::now(); const int f = ok(s, {{"cmd", "feature.add"}, {"type", "fill"}, {"faces", {top(s, b)}}, {"body", b}, {"size", "6"}, {"wall", "1.5"}, {"border", "3"}, {"through", true}})["feature"]; noErrors(s);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); std::printf("  %d shapes: %.0f ms\n", shapes(s, f), ms); CHECK(shapes(s, f) >= 300); valid(s, b); CHECK(ms < 20000);
    }
}
static void wraps() {
    auto size = [](Session& s, int b) { auto r = s.wait(); GProp_GProps g; BRepGProp::VolumeProperties(r->bodies.at(b).shape, g, 1e-7); return g.Mass(); };   // volume() is not sufficiently exact for these faces.
    auto error = [](Session& s, int f) { auto r = s.wait(); auto i = r->errors.find(f); return i == r->errors.end() ? std::string() : i->second; };
    auto valid = [](Session& s, int b) { auto r = s.wait(); auto i = r->bodies.find(b); CHECK(i != r->bodies.end() && BRepCheck_Analyzer(i->second.shape).IsValid() && !crossesItself(i->second.shape)); };
    auto round = [](Session& s, int b, double radius = 0) { auto r = s.wait(); const auto& q = r->bodies.at(b).shape; TopTools_IndexedMapOfShape m; TopExp::MapShapes(q, TopAbs_FACE, m); for (int i = 1; i <= m.Extent(); ++i) { const EdgeSig e = faceSig(q, i); const std::string k = faceInfo(q, i).kind; if ((k == "cylinder" || k == "cone") && (radius == 0 || std::fabs(e.radius - radius) < 1e-6)) return i; } return 0; };
    auto sketch = [&](Session& s, int b, int face, const char* angle) { return ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", face}, {"angle", angle}})["sketch"].get<int>(); };
    auto box = [](Session& s, double x, double y, double w, double h) { ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{x, y}, {x + w, y + h}}}}); };
    auto add = [](Session& s, int k, int b, int face, const char* h, json more = json::object()) { json c = {{"cmd", "feature.add"}, {"type", "wrap"}, {"sketch", k}, {"body", b}, {"faces", {face}}, {"height", h}}; c.update(more); return c; };
    auto ring = [](double area, double r, double a, double b) { return area / r * std::fabs(b * b - a * a) / 2; };   // The volume of a shape with this area on a cylinder
    {   // A box and a circle on a cylinder: raised and cut. The sizes follow the variable.
        Session s; setVar(s, "r", "20"); const int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "r"}, {"height", "40"}})["feature"]; const double V = PI * 400 * 40; int face = round(s, b);
        const int k = sketch(s, b, face, "170"); box(s, -12, -5, 10, 6); ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{9, 2}}}, {"radius", "4"}}); ok(s, {{"cmd", "sketch.close"}}); s.wait(); const double A = 60 + PI * 16;
        const int f = ok(s, add(s, k, b, face, "1.5"))["feature"]; noErrors(s); valid(s, b); NEAR(size(s, b), V + ring(A, 20, 20, 21.5), 1e-2);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"op", "cut"}}); noErrors(s); valid(s, b); NEAR(size(s, b), V - ring(A, 20, 18.5, 20), 1e-2);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"areas", {{9, 2}}}}); noErrors(s); valid(s, b); NEAR(size(s, b), V - ring(PI * 16, 20, 18.5, 20), 1e-2);
        setVar(s, "r", "30"); noErrors(s); valid(s, b); NEAR(size(s, b), PI * 900 * 40 - ring(PI * 16, 30, 28.5, 30), 1e-2);
        CHECK(s.state()["features"].back()["face_count"] == 1); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"height", "31"}}); CHECK(error(s, f) == "The height goes past the axis. Make it smaller"); ok(s, {{"cmd", "undo"}}); noErrors(s);
        ok(s, {{"cmd", "save"}, {"path", "wrap.vrcad"}}); std::ifstream in("wrap.vrcad"); CHECK(json::parse(in)["version"] == 11); Session t; ok(t, {{"cmd", "load"}, {"path", "wrap.vrcad"}}); noErrors(t); NEAR(size(t, b), size(s, b), 1e-3);
        {   // An inserted part with "Wrap" also needs the new version.
            Session u; ok(u, {{"cmd", "import"}, {"path", "wrap.vrcad"}}); noErrors(u); ok(u, {{"cmd", "save"}, {"path", "wrap2.vrcad"}}); std::ifstream two("wrap2.vrcad"); CHECK(json::parse(two)["version"] == 11); std::remove("wrap2.vrcad");
        }
        std::remove("wrap.vrcad");
        ok(s, {{"cmd", "feature.add"}, {"type", "polar"}, {"axis", "Z"}, {"sources", {f}}, {"count", "5"}, {"angle", "360"}}); noErrors(s); valid(s, b); NEAR(size(s, b), PI * 900 * 40 - 5 * ring(PI * 16, 30, 28.5, 30), 1e-2);
        CHECK(!err(s, add(s, k, b, round(s, b), "0")).empty()); CHECK(!err(s, add(s, k, b, round(s, b), "1", {{"op", "new"}})).empty()); const int flat = profile(s, "XZ", {{"kind", "circle"}, {"points", {{0, 0}}}, {"radius", "2"}}); ok(s, {{"cmd", "sketch.close"}}); s.wait(); CHECK(err(s, {{"cmd", "feature.add"}, {"type", "wrap"}, {"sketch", flat}, {"height", "1"}}) == "Select a cylinder, a round hole or a cone");
    }
    {   // In a hole, and near the full way around
        Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "20"}, {"height", "30"}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "15"}, {"height", "30"}, {"op", "cut"}, {"body", b}}); noErrors(s); const double V = PI * 175 * 30;
        const int in = round(s, b, 15), k = sketch(s, b, in, "40"); box(s, -46, -4, 92, 8); ok(s, {{"cmd", "sketch.close"}}); s.wait(); const int f = ok(s, add(s, k, b, in, "2"))["feature"]; noErrors(s); valid(s, b); NEAR(size(s, b), V + ring(92 * 8, 15, 13, 15), 1e-2);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"op", "cut"}}); noErrors(s); valid(s, b); NEAR(size(s, b), V - ring(92 * 8, 15, 15, 17), 1e-2);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"height", "6"}}); noErrors(s); valid(s, b); NEAR(size(s, b), V - ring(92 * 8, 15, 15, 20), 1e-2);   // Through the wall
        ok(s, {{"cmd", "undo"}}); const int k2 = sketch(s, b, round(s, b, 20), "0"); box(s, -64, 0, 128, 3); ok(s, {{"cmd", "sketch.close"}}); s.wait(); const int g = ok(s, add(s, k2, b, round(s, b, 20), "1"))["feature"]; CHECK(error(s, g).find("longer than the way around") != std::string::npos);
    }
    for (bool clock : {true, false}) for (bool inside : {true, false}) {   // Inclined lines in the two directions. An incorrect sequence of the edges gave a solid that was not valid.
        Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "20"}, {"height", "30"}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "12"}, {"height", "30"}, {"op", "cut"}, {"body", b}}); noErrors(s); const double V = PI * 256 * 30, R = inside ? 12 : 20;
        const int k = sketch(s, b, round(s, b, R), "200"); const std::vector<V2> q = clock ? std::vector<V2>{{-7, -5}, {1, 8}, {9, -2}} : std::vector<V2>{{-7, -5}, {9, -2}, {1, 8}}; for (int i = 0; i < 3; ++i) { const V2 x = q[(size_t)i], y = q[(size_t)(i + 1) % 3]; ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{x.x, x.y}, {y.x, y.y}}}}); } ok(s, {{"cmd", "sketch.close"}}); s.wait();
        ok(s, add(s, k, b, round(s, b, R), "1")); noErrors(s); valid(s, b); NEAR(size(s, b), V + ring(92, R, R, inside ? R - 1 : R + 1), 1e-2);
    }
    for (bool up : {true, false}) {   // On a cone, the sides are at 90 degrees to the face.
        Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "cone"}, {"radius", up ? "20" : "10"}, {"radius2", up ? "10" : "20"}, {"height", "40"}})["feature"]; const double V = size(s, b), a = std::atan(0.25); const int face = round(s, b), k = sketch(s, b, face, "75"); box(s, -8, -6, 16, 12); ok(s, {{"cmd", "sketch.close"}}); s.wait();
        const int f = ok(s, {{"cmd", "feature.add"}, {"type", "wrap"}, {"sketch", k}, {"height", "1"}})["feature"]; noErrors(s); valid(s, b); NEAR(size(s, b) - V, 16 / 15.0 * 12 * (15 + 0.5 * std::cos(a)), 0.5); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"op", "cut"}}); noErrors(s); valid(s, b); NEAR(V - size(s, b), 16 / 15.0 * 12 * (15 - 0.5 * std::cos(a)), 0.5);
    }
    {   // Letters with holes and curves: the sketch is on a plane beside the cylinder.
        Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "15"}, {"height", "30"}, {"at", {0, 0, -15}}})["feature"]; s.wait(); const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XZ"}, {"offset", "25"}})["sketch"];
        const json o = {{{0, 0}, {0, 1}, {0.4, 1}, {0.9, 1, 0.9, 0.5}, {0.9, 0, 0.4, 0}}, {{0.2, 0.2}, {0.4, 0.2}, {0.7, 0.2, 0.7, 0.5}, {0.7, 0.8, 0.4, 0.8}, {0.2, 0.8}}};
        for (int i = 0; i < 6; ++i) ok(s, {{"cmd", "sketch.add"}, {"kind", "text"}, {"text", "D"}, {"outline", o}, {"points", {{i * 9 - 27, -4}, {i * 9 - 19, -4}}}}); ok(s, {{"cmd", "sketch.close"}}); s.wait(); const double V = size(s, b);
        auto t0 = std::chrono::steady_clock::now(); ok(s, add(s, k, b, round(s, b), "1")); noErrors(s); const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); valid(s, b);
        Session p; const int q = ok(p, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; for (int i = 0; i < 6; ++i) ok(p, {{"cmd", "sketch.add"}, {"kind", "text"}, {"text", "D"}, {"outline", o}, {"points", {{i * 9 - 27, -4}, {i * 9 - 19, -4}}}}); const double area = solid(p, q);
        NEAR(size(s, b) - V, ring(area, 15, 15, 16), 1e-2); std::printf("  6 letters: %.0f ms\n", ms); CHECK(ms < 20000);
    }
}
static void roundFills() {
    auto error = [](Session& s, int f) { auto r = s.wait(); auto i = r->errors.find(f); return i == r->errors.end() ? std::string() : i->second; };
    auto valid = [](Session& s, int b) { auto r = s.wait(); auto i = r->bodies.find(b); CHECK(i != r->bodies.end() && BRepCheck_Analyzer(i->second.shape).IsValid()); };
    auto round = [](Session& s, int b, double radius = 0) { auto r = s.wait(); const auto& q = r->bodies.at(b).shape; TopTools_IndexedMapOfShape m; TopExp::MapShapes(q, TopAbs_FACE, m); for (int i = 1; i <= m.Extent(); ++i) { const std::string k = faceInfo(q, i).kind; if (k == "cone" || (k == "cylinder" && (radius == 0 || std::fabs(faceSig(q, i).radius - radius) < 1e-6))) return i; } return 0; };
    auto shapes = [](Session& s, int f) { s.wait(); const json st = s.state(); for (auto& x : st["features"]) if (x["id"] == f) return x.value("shapes", 0); return -1; };
    auto tube = [](Session& s) { const int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "20"}, {"height", "40"}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "17"}, {"height", "40"}, {"op", "cut"}, {"body", b}}); noErrors(s); return b; };
    // The positions of the openings on a circle around the tube: the number of parts of material, and the longest and the shortest opening
    auto around = [](Session& s, int b, double z) { const TopoDS_Shape q = s.wait()->bodies.at(b).shape; BRepClass3d_SolidClassifier c(q); std::vector<int> in; const int n = 1440; for (int i = 0; i < n; ++i) { const double a = 2 * PI * i / n; c.Perform(gp_Pnt(18.5 * std::cos(a), 18.5 * std::sin(a), z), 1e-6); in.push_back(c.State() == TopAbs_IN); } std::array<int, 3> out{0, 0, n}; int first = 0; while (first < n && !(in[(size_t)first] && !in[(size_t)((first + 1) % n)])) ++first; for (int i = 1, run = 0; i <= n; ++i) { if (!in[(size_t)((first + i) % n)]) ++run; else if (run) { ++out[0]; out[1] = std::max(out[1], run); out[2] = std::min(out[2], run); run = 0; } } return out; };
    {   // A tube. The pattern has no visible start: all openings on a circle have the same size.
        Session s; const int b = tube(s), n = round(s, b, 20); const double V = PI * 111 * 40; const json base = {{"cmd", "feature.add"}, {"type", "fill"}, {"faces", {n}}, {"body", b}, {"size", "6"}, {"wall", "1.5"}, {"border", "3"}, {"through", true}};
        const json pre = ok(s, {{"cmd", "fill.preview"}, {"face", n}, {"body", b}, {"size", "6"}, {"wall", "1.5"}, {"border", "3"}}); CHECK(pre["error"] == "" && pre["count"] > 40 && pre["lines"].size() == pre["count"]);
        bool near = true; for (auto& l : pre["lines"]) for (auto& p : l) near = near && std::fabs(std::hypot(p[0].get<double>(), p[1].get<double>()) - 20.02) < 1e-3; CHECK(near);
        const int f = ok(s, base)["feature"]; noErrors(s); valid(s, b); const int k = shapes(s, f); CHECK(k == pre["count"]); const auto a = around(s, b, 20); CHECK(a[0] == 16); CHECK(a[1] - a[2] <= 1); CHECK(V - vol(s, b) > k * 36 * std::sqrt(3.0) / 2 * 3 * 0.8 && V - vol(s, b) < k * 36 * std::sqrt(3.0) / 2 * 3);
        auto edit = [&](json c) { c["cmd"] = "feature.edit"; c["feature"] = f; auto t0 = std::chrono::steady_clock::now(); ok(s, c); s.wait(); if (getenv("TIME")) std::printf("  %s %.0f ms\n", c.dump().c_str(), std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count()); };
        edit({{"angle", "20"}}); noErrors(s); valid(s, b); std::printf("  %d and %d shapes\n", k, shapes(s, f)); CHECK(shapes(s, f) > 0.4 * k);
        edit({{"angle", ""}, {"shape", "round"}, {"depth", "1"}}); noErrors(s); valid(s, b); NEAR(V - vol(s, b), shapes(s, f) * PI * 9 * (1 - 0.0125), 0.1 * (V - vol(s, b)));
        edit({{"shape", "diamond"}, {"partial", true}, {"depth", "-1"}}); noErrors(s); valid(s, b); CHECK(vol(s, b) > V + 500);
        edit({{"shape", "grip"}, {"partial", false}, {"size", "4"}, {"wall", "0.5"}}); noErrors(s); valid(s, b); { const double q = shapes(s, f) * 16 * (1 + 0.5 + 0.25) / 3; NEAR(vol(s, b) - V, q, 0.06 * q); }
        edit({{"shape", "slot"}, {"length", "20"}, {"size", "4"}, {"wall", "2"}}); noErrors(s); valid(s, b);
        edit({{"depth", "25"}}); CHECK(error(s, f) == "The height goes past the axis. Make it smaller"); edit({{"depth", "1"}, {"border", "25"}}); CHECK(error(s, f) == "No shape fits in this face. Use a smaller size or a smaller border"); ok(s, {{"cmd", "undo"}}); ok(s, {{"cmd", "undo"}}); noErrors(s);
        ok(s, {{"cmd", "save"}, {"path", "roundfill.vrcad"}}); std::ifstream in("roundfill.vrcad"); CHECK(json::parse(in)["version"] == 11); Session t; ok(t, {{"cmd", "load"}, {"path", "roundfill.vrcad"}}); noErrors(t); NEAR(vol(t, b), vol(s, b), 1e-2); std::remove("roundfill.vrcad");
    }
    {   // The inner face, and a cone
        Session s; const int b = tube(s); const double V = vol(s, b); const int f = ok(s, {{"cmd", "feature.add"}, {"type", "fill"}, {"faces", {round(s, b, 17)}}, {"body", b}, {"size", "6"}, {"wall", "2"}, {"border", "3"}, {"through", true}})["feature"]; noErrors(s); valid(s, b); NEAR(V - vol(s, b), shapes(s, f) * 36 * std::sqrt(3.0) / 2 * 3, 0.03 * (V - vol(s, b)));
        Session c; const int q = ok(c, {{"cmd", "feature.add"}, {"type", "cone"}, {"radius", "20"}, {"radius2", "12"}, {"height", "40"}})["feature"]; const double W = vol(c, q); ok(c, {{"cmd", "feature.add"}, {"type", "fill"}, {"shape", "grip"}, {"faces", {round(c, q)}}, {"body", q}, {"size", "4"}, {"wall", "0.5"}, {"border", "3"}, {"depth", "-1"}}); noErrors(c); valid(c, q); CHECK(vol(c, q) > W + 300);
    }
    {   // "Grip" on a flat face: raised and cut
        Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "40"}, {"y", "30"}, {"z", "5"}})["feature"]; auto r = s.wait(); int n = 0; for (int i = 1; i <= 6; ++i) if (faceInfo(r->bodies.at(b).shape, i).normal.z > 0.9) n = i;
        const int f = ok(s, {{"cmd", "feature.add"}, {"type", "fill"}, {"shape", "grip"}, {"faces", {n}}, {"body", b}, {"size", "4"}, {"wall", "1"}, {"border", "1"}, {"depth", "-1"}})["feature"]; noErrors(s); valid(s, b); const double q = shapes(s, f) * 16 * (1 + 0.5 + 0.25) / 3; NEAR(vol(s, b), 6000 + q, 1e-3);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"depth", "1"}}); noErrors(s); valid(s, b); NEAR(vol(s, b), 6000 - q, 1e-3);
    }
}
static void pipes() {
    auto error = [](Session& s, int f) { auto r = s.wait(); auto i = r->errors.find(f); return i == r->errors.end() ? std::string() : i->second; };
    auto valid = [](Session& s, int b) { auto r = s.wait(); auto i = r->bodies.find(b); CHECK(i != r->bodies.end() && BRepCheck_Analyzer(i->second.shape).IsValid() && !crossesItself(i->second.shape)); };
    auto pipe = [](Session& s, json points, json more = json::object()) { json c = {{"cmd", "feature.add"}, {"type", "pipe"}, {"op", "new"}, {"points", points}, {"diameter", "4"}}; c.update(more); return ok(s, c)["feature"].get<int>(); };
    const double A = PI * 4, L90 = PI / 2 * 5;   // The area, and the length of an arc of 90 degrees with the radius 5
    {   // Three directions, with round corners, sharp corners and a wall
        Session s; const json p = {{0, 0, 0}, {30, 0, 0}, {30, 30, 0}, {30, 30, 30}}; const int f = pipe(s, p, {{"bend", "5"}}); noErrors(s); valid(s, f); NEAR(vol(s, f), A * (90 - 4 * 5 + 2 * L90), 1e-2);
        { int n = 0; auto r = s.wait(); TopTools_IndexedMapOfShape m; TopExp::MapShapes(r->bodies.at(f).shape, TopAbs_FACE, m); for (int i = 1; i <= m.Extent(); ++i) if (faceSig(r->bodies.at(f).shape, i).kind == 12) n = i; json h = ok(s, {{"cmd", "face.handle"}, {"body", f}, {"face", n}}); CHECK(h["field"] == "diameter"); }   // A pull on the side changes the diameter.
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"wall", "0.5"}}); noErrors(s); valid(s, f); NEAR(vol(s, f), PI * (4 - 2.25) * (70 + 2 * L90), 1e-2);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"wall", ""}, {"bend", ""}}); noErrors(s); valid(s, f); NEAR(vol(s, f), A * 90, 1e-2);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"smooth", true}}); noErrors(s); valid(s, f); CHECK(vol(s, f) > A * 75 && vol(s, f) < A * 130);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"smooth", false}, {"bend", "20"}}); CHECK(error(s, f) == "The radius at point 3 is too large for the parts next to it. Use a smaller radius or move the point" || error(s, f) == "The radius at point 2 is too large for the parts next to it. Use a smaller radius or move the point");
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"bend", "1.5"}}); CHECK(error(s, f) == "The radius of the corners must be more than half of the diameter");
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"bend", "5"}, {"wall", "2"}}); CHECK(error(s, f) == "The wall must be less than half of the diameter");
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"wall", ""}, {"points", {{0, 0, 0}, {30, 0, 0}, {30, 20, 0}, {30, 20, 8}}}}); CHECK(error(s, f) == "The radius at point 3 is too large for the parts next to it. Use a smaller radius or move the point" || error(s, f).empty());
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"points", {{0, 0, 0}, {30, 0, 0}, {30, 12, 0}, {30, 12, 4}}}}); CHECK(error(s, f) == "The radius at point 3 is too large for the parts next to it. Use a smaller radius or move the point");
    }
    {   // Errors of the points
        Session s; CHECK(err(s, {{"cmd", "feature.add"}, {"type", "pipe"}, {"diameter", "2"}, {"points", {{0, 0, 0}}}}) == "A pipe needs two points or more"); CHECK(!err(s, {{"cmd", "feature.add"}, {"type", "pipe"}, {"diameter", "2"}}).empty());
        CHECK(!err(s, {{"cmd", "feature.add"}, {"type", "pipe"}, {"points", {{0, 0, 0}, {1, 0, 0}}}}).empty()); CHECK(err(s, {{"cmd", "feature.add"}, {"type", "pipe"}, {"diameter", "2"}, {"points", {{0, 0, 0}, {1, 0}}}}) == "The position must have three values");
        CHECK(!err(s, {{"cmd", "feature.add"}, {"type", "pipe"}, {"diameter", "2"}, {"points", {{0, 0, 0}, {"no_name", 0, 0}}}}).empty());
        int f = pipe(s, {{0, 0, 0}, {10, 0, 0}, {10, 0, 0}}); CHECK(error(s, f) == "Points 2 and 3 are at the same position. Remove one of them"); ok(s, {{"cmd", "undo"}});
        f = pipe(s, {{0, 0, 0}, {20, 0, 0}, {5, 0, 0}}); CHECK(error(s, f) == "The path turns back at point 2. Move this point"); ok(s, {{"cmd", "undo"}});
        f = pipe(s, {{0, 0, 0}, {40, 0, 0}, {40, 20, 0}, {20, 20, 0}, {20, -20, 0}}, {{"bend", "3"}}); CHECK(error(s, f) == "The pipe touches itself. Move a point or use a smaller diameter");
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"points", {{0, 0, 0}, {40, 0, 0}, {40, 20, 0}, {20, 20, 5}, {20, -20, 5}}}}); noErrors(s); valid(s, f); ok(s, {{"cmd", "undo"}}); ok(s, {{"cmd", "undo"}});
        f = pipe(s, {{0, 0, 0}, {30, 0, 0}, {30, 5, 0}, {0, 5, 0}}, {{"bend", "2.4"}}); noErrors(s); valid(s, f); ok(s, {{"cmd", "undo"}});   // A narrow U
        f = pipe(s, {{0, 0, 0}, {30, 0, 0}, {30, 3, 0}, {0, 3, 0}}, {{"bend", ""}}); CHECK(!error(s, f).empty()); ok(s, {{"cmd", "undo"}});
        f = pipe(s, {{0, 0, 0}, {10, 0, 0}, {30, 0, 0}}, {{"bend", "50"}}); noErrors(s); NEAR(vol(s, f), A * 30, 1e-3); { auto r = s.wait(); TopTools_IndexedMapOfShape m; TopExp::MapShapes(r->bodies.at(f).shape, TopAbs_FACE, m); CHECK(m.Extent() == 3); }   // A point on a straight line makes no edge.
    }
    {   // Points on a solid follow it. Expressions, a cut, the file and the undo steps
        Session s; ok(s, {{"cmd", "var.set"}, {"name", "h"}, {"expr", "20"}}); const int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "40"}, {"y", "40"}, {"z", "h"}})["feature"]; s.wait(); Vec3 lo, hi; bounds(s.wait()->bodies.at(b).shape, lo, hi);
        const int f = pipe(s, {{{"corner", {hi.x, hi.y, hi.z}}, {"body", b}}, {hi.x, hi.y, "h + 30"}, {hi.x + 30, hi.y, "h + 30"}}, {{"bend", "6"}}); noErrors(s); const double v = vol(s, f); NEAR(v, A * (60 - 12 + PI * 3), 1e-2);
        json q = ok(s, {{"cmd", "pipe.line"}, {"feature", f}}); CHECK(q["points"].size() == 3 && q["points"][0]["on"] == "corner" && q["error"] == ""); NEAR(q["points"][0]["p"][2].get<double>(), hi.z, 1e-6); CHECK(q["line"].size() > 4);
        ok(s, {{"cmd", "var.set"}, {"name", "h"}, {"expr", "35"}}); noErrors(s); NEAR(vol(s, f), v, 1e-2); q = ok(s, {{"cmd", "pipe.line"}, {"feature", f}}); NEAR(q["points"][0]["p"][2].get<double>(), hi.z + 15, 1e-6); NEAR(q["points"][1]["p"][2].get<double>(), 65, 1e-6);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"points", {{{"keep", 0}}, {{"keep", 1}}, {hi.x, hi.y + 10, 80}, {{"keep", 2}}}}}); noErrors(s); auto st = s.state()["features"].back(); CHECK(st["points"].size() == 4 && st["points"][0] == "corner" && st["points"][1][2] == "h + 30" && !st.contains("way"));
        ok(s, {{"cmd", "var.set"}, {"name", "h"}, {"expr", "20"}}); noErrors(s); q = ok(s, {{"cmd", "pipe.line"}, {"feature", f}}); NEAR(q["points"][0]["p"][2].get<double>(), hi.z, 1e-6);
        CHECK(!err(s, {{"cmd", "feature.edit"}, {"feature", f}, {"points", {{{"keep", 9}}, {0, 0, 0}}}}).empty()); CHECK(!err(s, {{"cmd", "var.delete"}, {"name", "h"}}).empty()); ok(s, {{"cmd", "var.rename"}, {"name", "h"}, {"new_name", "high"}});
        CHECK(s.state()["features"].back()["points"][1][2] == "high + 30"); CHECK(!err(s, {{"cmd", "feature.move"}, {"feature", f}, {"before", b}}).empty());
        const std::string file = "pipe.vrcad"; ok(s, {{"cmd", "save"}, {"path", file}}); std::ifstream in(file); CHECK(json::parse(in)["version"] == 9); Session t; ok(t, {{"cmd", "load"}, {"path", file}}); noErrors(t); NEAR(vol(t, f), vol(s, f), 1e-6);
        // The solid moves before the pipe. The point moves with it.
        ok(t, {{"cmd", "history.marker"}, {"feature", b}}); ok(t, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", b}, {"dx", "-7"}, {"rz", "90"}}); ok(t, {{"cmd", "history.marker"}, {"feature", 0}}); noErrors(t);
        ok(t, {{"cmd", "feature.edit"}, {"feature", b}, {"y", "40"}}); noErrors(t);
    }
    {   // A channel from the center of a hole, and a sweep and a pattern along the pipe
        Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "60"}, {"y", "60"}, {"z", "30"}})["feature"]; Vec3 lo, hi; bounds(s.wait()->bodies.at(b).shape, lo, hi); const double full = vol(s, b); const double x = (lo.x + hi.x) / 2, y = (lo.y + hi.y) / 2;
        const int f = pipe(s, {{x, y, hi.z + 5}, {x, y, hi.z - 15}, {hi.x + 5, y, hi.z - 15}}, {{"op", "cut"}, {"body", b}, {"bend", "5"}}); noErrors(s); valid(s, b); NEAR(vol(s, b), full - A * (15 + 30 - 10 + L90), 1e-2);
        int rim = 0; auto r = s.wait(); TopTools_IndexedMapOfShape m; TopExp::MapShapes(r->bodies.at(b).shape, TopAbs_EDGE, m); for (int i = 1; i <= m.Extent(); ++i) if (auto e = edgeSig(r->bodies.at(b).shape, i); e.kind == 2 && std::fabs(e.at.z - hi.z) < 1e-4) rim = i; CHECK(rim > 0);
        const int g = pipe(s, {{{"edge", rim}, {"body", b}}, {x, y, hi.z + 20}}); noErrors(s); NEAR(vol(s, g), A * 20, 1e-3);
        ok(s, {{"cmd", "feature.edit"}, {"feature", g}, {"points", {{{"center", {x, y, hi.z}}, {"body", b}}, {x, y, hi.z + 20}}}}); noErrors(s); CHECK(s.state()["features"].back()["points"][0] == "center"); CHECK(err(s, {{"cmd", "feature.edit"}, {"feature", g}, {"points", {{{"center", {x + 9, y, hi.z}}, {"body", b}}, {x, y, hi.z + 20}}}}) == "Select a round edge");
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"points", {{x + 5, y, hi.z + 5}, {x + 5, y, hi.z - 15}, {hi.x + 5, y, hi.z - 15}}}}); noErrors(s); CHECK(vol(s, g) > A * 20 + 1);   // The start moved 5 mm with the hole.
        CHECK(err(s, {{"cmd", "feature.add"}, {"type", "pipe"}, {"diameter", "2"}, {"points", {{{"edge", 1}, {"body", g + 50}}, {0, 0, 0}}}}) == "The body does not exist");
        const int p = pipe(s, {{100, 0, 0}, {140, 0, 0}, {140, 40, 0}, {140, 40, 40}}, {{"bend", "10"}}); const double L = 120 - 40 + PI * 10; NEAR(vol(s, p), A * L, 1e-1);
        const int k = profile(s, "YZ", {{"kind", "circle"}, {"points", {{0, 0}}}, {"radius", "3"}}); ok(s, {{"cmd", "feature.edit"}, {"feature", k}, {"offset", "100"}}); const int w = ok(s, {{"cmd", "feature.add"}, {"type", "sweep"}, {"op", "new"}, {"sketch", k}, {"path", p}})["feature"]; noErrors(s); NEAR(vol(s, w), PI * 9 * L, 1e-1);
        const int c = ok(s, {{"cmd", "feature.add"}, {"type", "sphere"}, {"op", "new"}, {"radius", "1"}, {"at", {100, 0, 0}}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "path_pattern"}, {"body", c}, {"path", p}, {"count", "5"}}); noErrors(s); NEAR(vol(s, c), 5 * 4 * PI / 3, 1e-2);
        ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"points", {{100, 0, 0}, {160, 0, 0}, {160, 40, 0}, {160, 40, 40}}}}); noErrors(s); NEAR(vol(s, w), PI * 9 * (L + 20), 1e-1);   // The sweep follows the pipe.
        CHECK(!err(s, {{"cmd", "feature.add"}, {"type", "sweep"}, {"sketch", k}, {"path", b}}).empty());
    }
    {   // The section is a sketch. Its origin goes to the start of the path, and Y goes up.
        Session s; const int k = profile(s, "XY", {{"kind", "rect"}, {"points", {{-3, -1}, {3, 1}}}}); const int f = pipe(s, {{50, 0, 0}, {50, 40, 0}, {80, 40, 0}}, {{"sketch", k}, {"bend", "8"}}); noErrors(s); valid(s, f); NEAR(vol(s, f), 12 * (70 - 16 + PI * 4), 1e-2);
        Vec3 lo, hi; exactBounds(s.wait()->bodies.at(f).shape, lo, hi); NEAR(hi.z, 1, 1e-2); NEAR(lo.z, -1, 1e-2);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"sketch", 0}}); noErrors(s); NEAR(vol(s, f), A * (54 + PI * 4), 1e-2);
    }
    {   // A long smooth cable with many points
        Session s; json p = json::array(); for (int i = 0; i < 40; ++i) p.push_back({20 * std::cos(i * 0.5), 20 * std::sin(i * 0.5), i * 2.0}); auto a = std::chrono::steady_clock::now(); const int f = pipe(s, p, {{"smooth", true}, {"wall", "0.5"}}); noErrors(s); valid(s, f);
        NEAR(vol(s, f), PI * 1.75 * std::hypot(20 * 19.5, 78), 8); std::printf("  40 points: %.0f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count());
    }
}
static int curvedFace(Session& s, int b, const char* kind) { const auto q = s.wait(); const auto& k = q->bodies.at(b).shape; for (int i = 1; i < 60; ++i) try { if (faceInfo(k, i).kind == kind) return i; } catch (...) { break; } return 0; }
static void extrudeEndTest() {
    auto add = [](Session& s, json c) { c["cmd"] = "feature.add"; if (!c.contains("op")) c["op"] = "new"; const int k = ok(s, c).value("feature", 0); s.wait(); return k; };
    auto circle = [](Session& s, json plane, double x, double y, double r) { plane["cmd"] = "sketch.begin"; const int k = ok(s, plane).value("sketch", 0); ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{x, y}}}, {"radius", r}}); ok(s, {{"cmd", "sketch.close"}}); return k; };
    auto rect = [](Session& s, json plane, double x, double y, double a, double b) { plane["cmd"] = "sketch.begin"; const int k = ok(s, plane).value("sketch", 0); ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{x - a / 2, y - b / 2}, {x + a / 2, y + b / 2}}}}); ok(s, {{"cmd", "sketch.close"}}); return k; };
    auto good = [](Session& s, int b) { noErrors(s); const auto r = s.wait(); CHECK(r->bodies.count(b) && BRepCheck_Analyzer(r->bodies.at(b).shape).IsValid()); return vol(s, b); };
    auto edit = [](Session& s, int f, json c) { c["cmd"] = "feature.edit"; c["feature"] = f; ok(s, c); s.wait(); };
    auto field = [](Session& s, int f) { s.wait(); const json q = s.state(); for (auto& x : q["features"]) if (x["id"] == f) return json(x); return json::object(); };
    const json XY = {{"plane", "XY"}};
    {   // A ball: near side, gap, size, file
        Session s; setVar(s, "r", "10"); const int ball = add(s, {{"type", "sphere"}, {"radius", "r"}, {"at", {0, 0, 30}}}), k = circle(s, XY, 2, 1, 4);
        auto want = [&](double r) { return under(2, 1, 4, 0, true, [=](double x, double y) { return 30 - std::sqrt(r * r - x * x - y * y); }); };
        const int f = add(s, {{"type", "pad"}, {"sketch", k}, {"to_face", curvedFace(s, ball, "sphere")}, {"to_body", ball}}); NEAR(good(s, f), want(10), 0.02); CHECK(field(s, f)["to_face"] == true && !field(s, f).contains("to_round"));
        edit(s, f, {{"gap", "0.5"}}); NEAR(good(s, f), want(10.5), 0.02); edit(s, f, {{"gap", "-0.5"}}); NEAR(good(s, f), want(9.5), 0.02); edit(s, f, {{"gap", ""}}); setVar(s, "r", "13"); NEAR(good(s, f), want(13), 0.02);
        edit(s, f, {{"taper", "5"}}); { const double v = good(s, f); CHECK(v < want(13) * 0.95 && v > want(13) * 0.4); } edit(s, f, {{"taper", "-5"}}); { const double v = good(s, f); CHECK(v > want(13) * 1.05 && v < want(13) * 2.5); } edit(s, f, {{"taper", ""}});
        ok(s, {{"cmd", "save"}, {"path", "ends.vrcad"}}); CHECK(json::parse(fileText("ends.vrcad"))["version"] == 22); { Session z; ok(z, {{"cmd", "load"}, {"path", "ends.vrcad"}}); NEAR(good(z, f), want(13), 0.02); }
        setVar(s, "r", "3"); CHECK(s.wait()->errors.count(f) && s.wait()->errors.at(f).find("does not close") != std::string::npos); setVar(s, "r", "10"); NEAR(good(s, f), want(10), 0.02);
        edit(s, f, {{"length", "5"}}); NEAR(good(s, f), 80 * std::numbers::pi, 1e-6); ok(s, {{"cmd", "save"}, {"path", "ends.vrcad"}}); CHECK(json::parse(fileText("ends.vrcad"))["version"] < 18);
    }
    {   // A tube: a spoke from the outside and from the inside, on the two sides of the sketch. The result joins the tube.
        Session s; const int c = add(s, {{"type", "cylinder"}, {"radius", "10"}, {"height", "20"}}), k = rect(s, {{"plane", "YZ"}, {"offset", "30"}}, 1, 8, 6, 4); const int face = curvedFace(s, c, "cylinder");
        auto want = [&](double r, double side) { return 4 * under(1, 0, 6, 1, false, [=](double y, double) { return 30 - side * std::sqrt(r * r - y * y); }); };
        const int f = add(s, {{"type", "pad"}, {"sketch", k}, {"to_face", face}, {"to_body", c}}); NEAR(good(s, f), want(10, 1), 0.02);
        ok(s, {{"cmd", "undo"}}); add(s, {{"type", "pad"}, {"sketch", k}, {"to_face", face}, {"to_body", c}, {"op", "add"}}); NEAR(good(s, c), 2000 * std::numbers::pi + want(10, 1), 0.02); ok(s, {{"cmd", "undo"}});
        const int in = rect(s, {{"plane", "YZ"}}, 1, 8, 6, 4); const int g = add(s, {{"type", "pad"}, {"sketch", in}, {"to_face", face}, {"to_body", c}}); auto half = [&](double r) { return 4 * under(1, 0, 6, 1, false, [=](double y, double) { return std::sqrt(r * r - y * y); }); };
        NEAR(good(s, g), half(10), 0.02); { Vec3 lo, hi; exactBounds(s.wait()->bodies.at(g).shape, lo, hi); CHECK(lo.x > -1e-3 && hi.x > 9); } edit(s, g, {{"gap", "1"}}); NEAR(good(s, g), half(9), 0.02);
        const int b = add(s, {{"type", "pad"}, {"sketch", in}, {"to_face", face}, {"to_body", c}, {"reversed", true}}); NEAR(good(s, b), half(10), 0.02); { Vec3 lo, hi; exactBounds(s.wait()->bodies.at(b).shape, lo, hi); CHECK(lo.x < -9 && hi.x < 1e-3); }
        edit(s, b, {{"to_face2", face}, {"to_body2", c}}); NEAR(good(s, b), 2 * half(10), 0.04);   // From wall to wall
        const int wide = rect(s, {{"plane", "YZ"}, {"offset", "30"}}, 0, 8, 24, 4); json q = s.exec({{"cmd", "feature.add"}, {"type", "pad"}, {"op", "new"}, {"sketch", wide}, {"to_face", face}, {"to_body", c}}); const int w = q.value("feature", 0); s.wait(); CHECK(s.wait()->errors.count(w) && s.wait()->errors.at(w).find("does not close") != std::string::npos);
    }
    {   // A cone, a ring and a free face
        Session s; const int c = add(s, {{"type", "cone"}, {"radius", "20"}, {"radius2", "10"}, {"height", "20"}}), k = circle(s, {{"plane", "XY"}, {"offset", "60"}}, 14, 2, 1.5);   // The side of the cone has 20 - z/2.
        const int f = add(s, {{"type", "pad"}, {"sketch", k}, {"to_face", curvedFace(s, c, "cone")}, {"to_body", c}}); auto want = [&](double gap) { return under(14, 2, 1.5, 0, true, [=](double x, double y) { return 60 - 2 * (20 - std::hypot(x, y)) - gap * std::sqrt(5.0); }); }; NEAR(good(s, f), want(0), 0.01); edit(s, f, {{"gap", "0.4"}}); NEAR(good(s, f), want(0.4), 0.01);
        const int t = add(s, {{"type", "torus"}, {"radius", "20"}, {"radius2", "5"}, {"at", {100, 0, 0}}}), h = circle(s, {{"plane", "XY"}, {"offset", "60"}}, 120, 0, 3); const int g = add(s, {{"type", "pad"}, {"sketch", h}, {"to_face", curvedFace(s, t, "surface")}, {"to_body", t}});
        NEAR(good(s, g), under(20, 0, 3, 0, true, [](double x, double y) { const double d = std::hypot(x, y) - 20; return 60 - std::sqrt(25 - d * d); }), 0.01);
        const int p = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XZ"}, {"offset", "200"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "spline"}, {"points", {{-20, 10}, {-8, 14}, {6, 8}, {20, 12}}}}); for (auto l : std::vector<std::vector<std::vector<double>>>{{{20, 12}, {20, 0}}, {{20, 0}, {-20, 0}}, {{-20, 0}, {-20, 10}}}) ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", l}}); ok(s, {{"cmd", "sketch.close"}});
        const int wave = add(s, {{"type", "pad"}, {"sketch", p}, {"length", "30"}}); noErrors(s); Vec3 lo, hi; exactBounds(s.wait()->bodies.at(wave).shape, lo, hi); const double y = (lo.y + hi.y) / 2; int free = 0; for (int i = 1; i <= 6; ++i) { const FaceInfo q = faceInfo(s.wait()->bodies.at(wave).shape, i); if (!q.planar) free = i; } CHECK(free > 0);
        const int n = circle(s, {{"plane", "XY"}, {"offset", "40"}}, 2, y, 5), m = add(s, {{"type", "pad"}, {"sketch", n}, {"to_face", free}, {"to_body", wave}}), full = add(s, {{"type", "pad"}, {"sketch", n}, {"length", "40"}, {"reversed", true}}); noErrors(s);
        const TopoDS_Shape both = boolean(s.wait()->bodies.at(full).shape, s.wait()->bodies.at(wave).shape, '-'); NEAR(good(s, m), volume(both), 0.01); const double v = vol(s, m); edit(s, m, {{"gap", "0.5"}}); { const double less = good(s, m); CHECK(less < v - 0.45 * 25 * std::numbers::pi && less > v - 0.6 * 25 * std::numbers::pi); }
    }
    {   // The next face: a pad from a wall to a tube and to a second wall. A small post in the way does not stop the shape.
        Session s; setVar(s, "d", "50"); const int a = add(s, {{"type", "box"}, {"x", "4"}, {"y", "40"}, {"z", "40"}, {"at", {-2, 0, 0}}}), b = add(s, {{"type", "box"}, {"x", "4"}, {"y", "40"}, {"z", "40"}, {"at", {"d+2", 0, 0}}}); const int start = faceAt(s, a, {1, 0, 0}, 0);
        const int k = ok(s, {{"cmd", "sketch.begin"}, {"body", a}, {"face", start}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}}}, {"radius", 5}}); ok(s, {{"cmd", "sketch.close"}}); const double area = 25 * std::numbers::pi;
        const int f = add(s, {{"type", "pad"}, {"sketch", k}, {"to_next", true}}); NEAR(good(s, f), 50 * area, 1e-3); CHECK(field(s, f)["to_next"] == true); edit(s, f, {{"gap", "2"}}); NEAR(good(s, f), 48 * area, 1e-3); edit(s, f, {{"gap", ""}}); setVar(s, "d", "60"); NEAR(good(s, f), 60 * area, 1e-3); setVar(s, "d", "50"); ok(s, {{"cmd", "feature.delete"}, {"feature", f}});
        const int tube = add(s, {{"type", "cylinder"}, {"radius", "8"}, {"height", "40"}, {"at", {25, 0, 0}}}), g = add(s, {{"type", "pad"}, {"sketch", k}, {"to_next", true}}); double y0 = 0; { Vec3 lo, hi; exactBounds(s.wait()->bodies.at(g).shape, lo, hi); y0 = (lo.y + hi.y) / 2; }
        NEAR(good(s, g), under(0, y0, 5, 0, true, [](double, double y) { return 25 - std::sqrt(64 - y * y); }), 0.05); ok(s, {{"cmd", "feature.edit"}, {"feature", tube}, {"radius", "1"}}); const double rest = good(s, g); CHECK(rest < 50 * area - 20 && rest > 50 * area - 40);
        edit(s, g, {{"op", "add"}, {"body", a}}); NEAR(good(s, a), 6400 + rest, 0.01); edit(s, g, {{"reversed", true}}); CHECK(s.wait()->errors.count(g) == 1); edit(s, g, {{"reversed", false}, {"length", "7"}}); NEAR(good(s, a), 6400 + 7 * area, 1e-3); CHECK(!field(s, g).contains("to_next"));
    }
    {   // A pocket up to the next face goes only through the wall. Its start can be below the surface.
        Session s; setVar(s, "wall", "3"); const int b = add(s, {{"type", "box"}, {"x", "40"}, {"y", "40"}, {"z", "30"}}); ok(s, {{"cmd", "feature.add"}, {"type", "shell"}, {"body", b}, {"faces", {faceAt(s, b, {0, -1, 0}, 20)}}, {"thickness", "wall"}}); const double v = good(s, b), area = 16 * std::numbers::pi;
        const int k = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", faceAt(s, b, {0, 0, 1}, 30)}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}}}, {"radius", 4}}); ok(s, {{"cmd", "sketch.close"}});
        const int f = add(s, {{"type", "pocket"}, {"sketch", k}, {"to_next", true}, {"body", b}, {"op", "cut"}}); NEAR(good(s, b), v - 3 * area, 1e-3); edit(s, f, {{"gap", "1"}}); NEAR(good(s, b), v - 2 * area, 1e-3); edit(s, f, {{"gap", ""}, {"body", 0}}); NEAR(good(s, b), v - 3 * area, 1e-3); setVar(s, "wall", "5"); { const double now = good(s, b); edit(s, f, {{"through", true}}); NEAR(now - good(s, b), 5 * area, 1e-3); }
        edit(s, f, {{"through", false}, {"length", "1"}, {"begin", "2"}}); { const double w = good(s, b); edit(s, f, {{"begin", ""}}); NEAR(w, vol(s, b), 1e-3); CHECK(!field(s, f).contains("begin")); }
    }
    {   // The start: a distance, a face and a construction plane. The arrow starts there.
        Session s; setVar(s, "up", "8"); const int d = ok(s, {{"cmd", "feature.add"}, {"type", "datum"}, {"kind", "plane"}, {"from", {{{"plane", "XY"}}}}, {"offset", "25"}})["feature"]; const int b = add(s, {{"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "up"}, {"at", {50, 0, 0}}}), k = circle(s, XY, 0, 0, 5); const double area = 25 * std::numbers::pi;
        const int f = add(s, {{"type", "pad"}, {"sketch", k}, {"length", "10"}, {"begin", "up/2"}}); auto span = [&](double lo, double hi) { Vec3 l, h; exactBounds(s.wait()->bodies.at(f).shape, l, h); NEAR(good(s, f), area * (hi - lo), 1e-3); NEAR(l.z, lo, 1e-3); NEAR(h.z, hi, 1e-3); };
        span(4, 14); NEAR(ok(s, {{"cmd", "feature.handle"}, {"feature", f}})["origin"][2], 4, 1e-6); edit(s, f, {{"reversed", true}}); span(-14, -4); edit(s, f, {{"reversed", false}, {"begin", "-3"}}); span(-3, 7);
        edit(s, f, {{"begin_face", faceAt(s, b, {0, 0, 1}, 8)}, {"begin_body", b}}); span(8, 18); CHECK(field(s, f)["begin_face"] == true && !field(s, f).contains("begin")); setVar(s, "up", "12"); span(12, 22); NEAR(ok(s, {{"cmd", "feature.handle"}, {"feature", f}})["origin"][2], 12, 1e-6);
        edit(s, f, {{"to_datum", d}}); span(12, 25); ok(s, {{"cmd", "save"}, {"path", "ends.vrcad"}}); CHECK(json::parse(fileText("ends.vrcad"))["version"] == 22); { Session z; ok(z, {{"cmd", "load"}, {"path", "ends.vrcad"}}); noErrors(z); NEAR(vol(z, f), 13 * area, 1e-3); }
        edit(s, f, {{"length2", "2"}, {"length", "3"}}); span(-2, 3); CHECK(!field(s, f).contains("begin_face")); edit(s, f, {{"begin", "1"}}); span(1, 4); CHECK(err(s, {{"cmd", "feature.edit"}, {"feature", f}, {"begin", "1+"}}) != "");
        // A sketch on the end of this pad follows its start.
        const int top = ok(s, {{"cmd", "sketch.begin"}, {"body", f}, {"face", faceAt(s, f, {0, 0, 1}, 4)}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}}}, {"radius", 2}}); ok(s, {{"cmd", "sketch.close"}}); add(s, {{"type", "pad"}, {"sketch", top}, {"length", "5"}, {"op", "add"}, {"body", f}}); edit(s, f, {{"begin", "6"}}); { noErrors(s); Vec3 l, h; exactBounds(s.wait()->bodies.at(f).shape, l, h); NEAR(h.z, 14, 1e-3); NEAR(l.z, 6, 1e-3); }
    }
}

extern const std::vector<Test> featureTests;
const std::vector<Test> featureTests = {   // One line for each test. This prevents git conflicts.
    {"parts", parts},
    {"solids", solids},
    {"up to a face", upTo},
    {"along a path", along},
    {"corners and planes", cornersAndPlanes},
    {"drafts", drafts},
    {"rows", rowsTest},
    {"ring pattern", ringPatternTest},
    {"ends of a pad", extrudeEndTest},
    {"point pattern", pointPattern},
    {"many tools", manyTools},
    {"new planes", newPlanes},
    {"edge paths", edgePaths},
    {"pulls", pulls},
    {"handles", handles},
    {"editing", editing},
    {"two directions", twoDirections},
    {"new solids", newSolids},
    {"draft beside a surface", draftBesideSurface},
    {"select a solid", selectSolid},
    {"pictures", pictures},
    {"tight sweeps", tightSweeps},
    {"wrap", wraps},
    {"fill of round faces", roundFills},
    {"pipes", pipes},
    {"fills", fills},
    {"plane of a sketch", planeOfSketch},
    {"walls and ribs", walls},
    {"inclined sides", inclinedSides},
    {"loft sections", lofts},
    {"own pad", ownPad},
    {"later edges", laterEdges},
    {"round centres", roundCentres},
    {"pattern references", patternRefs},
    {"pattern sources", patternSources},
};
