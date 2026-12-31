// SPDX-License-Identifier: LGPL-2.1-or-later
#include "session.h"
#include <random>
#include <cmath>
#include <cstdio>
#include <functional>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <BRep_Tool.hxx>
#include <TopoDS.hxx>
using namespace vrcad;
static int failed = 0, checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { ++failed; std::printf("  FAIL %s:%d %s\n", __FILE__, __LINE__, #x); } } while (0)
#define NEAR(a, b, t) do { ++checks; double _a = (a), _b = (b); if (!(std::fabs(_a - _b) <= (t))) { ++failed; std::printf("  FAIL %s:%d %s = %.8g, expected %.8g\n", __FILE__, __LINE__, #a, _a, _b); } } while (0)
constexpr double PI = 3.14159265358979323846;
static json ok(Session& s, json c) { json r = s.exec(c); ++checks; if (!r["ok"].get<bool>()) { ++failed; std::printf("  FAIL %s -> %s\n", c.dump().c_str(), r.dump().c_str()); } return r; }
static std::string err(Session& s, json c) { json r = s.exec(c); ++checks; if (r["ok"].get<bool>()) { ++failed; std::printf("  FAIL expected an error: %s\n", c.dump().c_str()); return ""; } return r["error"]; }
static double vol(Session& s, int b = 0) { auto r = s.wait(); if (r->bodies.empty()) return 0; auto it = b ? r->bodies.find(b) : std::prev(r->bodies.end()); return it == r->bodies.end() ? -1 : volume(it->second.shape); }
static void noErrors(Session& s) { auto r = s.wait(); for (auto& [i, e] : r->errors) { ++failed; std::printf("  FAIL feature %d: %s\n", i, e.c_str()); } ++checks; }
static json sk(Session& s, int id) { return s.state()["sketches"][std::to_string(id)]; }
static int faceAt(Session& s, int body, Vec3 n, double h) {
    auto r = s.wait(); auto& b = r->bodies.at(body);
    for (int i = 1; i < 200; ++i) { try { FaceInfo f = faceInfo(b.shape, i); if (f.planar && std::fabs(f.normal.x * n.x + f.normal.y * n.y + f.normal.z * n.z - 1) < 1e-6 && std::fabs(f.origin.x * n.x + f.origin.y * n.y + f.origin.z * n.z - h) < 1e-6) return i; } catch (KernelError&) { break; } }
    return 0;
}
static void expressions() {
    std::map<std::string, double> v{{"w", 10}}, o; double x; std::string e;
    CHECK(evalExpr("w/2 + 3 mm", v, x, e)); NEAR(x, 8, 1e-12);
    CHECK(evalExpr("-2^2 + 1 in", v, x, e)); NEAR(x, 21.4, 1e-12);
    CHECK(evalExpr("2*(1+3)*sin(30)", v, x, e)); NEAR(x, 4, 1e-12);
    CHECK(!evalExpr("", v, x, e)); CHECK(!evalExpr("1/0", v, x, e)); CHECK(!evalExpr("q", v, x, e)); CHECK(!evalExpr("1..2", v, x, e)); CHECK(!evalExpr("(1", v, x, e)); CHECK(!evalExpr("3 4", v, x, e));
    CHECK(!evalExpr(std::string(100000, '('), v, x, e)); CHECK(!evalExpr(std::string(100000, '-'), v, x, e));
    CHECK(evalVariables({{"a", "b*2"}, {"b", "3"}}, o, e)); NEAR(o["a"], 6, 1e-12);
    CHECK(!evalVariables({{"a", "b"}, {"b", "a"}}, o, e)); CHECK(!validName("1a")); CHECK(validName("a_1"));
}
static void solver() {
    Sketch s; auto r = s.addRect({0, 0}, {21, 9});
    s.addConstraint(Con::Coincident, {r[0], Start}, {kAxisX, Start});
    s.addConstraint(Con::Distance, {r[0], Edge}, {}, {}, "w"); s.addConstraint(Con::Distance, {r[1], Edge}, {}, {}, "w/2");
    auto q = s.solve({{"w", 40}}); CHECK(q.ok); CHECK(q.dof == 0); CHECK(q.redundant.empty());
    NEAR(s.geo(r[1])->v[2], 40, 1e-6); NEAR(s.geo(r[1])->v[3], 20, 1e-6);
    s.addConstraint(Con::Distance, {r[2], Edge}, {}, {}, "7"); Sketch before = s; q = s.solve({{"w", 40}}); CHECK(!q.ok); NEAR(s.geo(r[1])->v[2], before.geo(r[1])->v[2], 0);
    Sketch t; int c = t.addCircle({0, 0}, 5), l = t.addLine({-10, 7}, {10, 6}); t.addConstraint(Con::Tangent, {l, Edge}, {c, Edge}); t.addConstraint(Con::Radius, {c, Edge}, {}, {}, "5");
    q = t.solve({}); CHECK(q.ok); auto g = *t.geo(l); double d = std::fabs((g.v[2] - g.v[0]) * (t.geo(c)->v[1] - g.v[1]) - (g.v[3] - g.v[1]) * (t.geo(c)->v[0] - g.v[0])) / std::hypot(g.v[2] - g.v[0], g.v[3] - g.v[1]); NEAR(d, 5, 1e-6);
    Sketch m; int a = m.addLine({1, 1}, {4, 2}); auto mm = m.mirror({a}, {kAxisY, Edge}); m.addConstraint(Con::Distance, {a, Edge}, {}, {}, "8"); CHECK(m.solve({}).ok);
    NEAR(m.geo(mm[0])->v[0], -m.geo(a)->v[0], 1e-6); NEAR(m.geo(mm[0])->v[3], m.geo(a)->v[3], 1e-6);
    Sketch f; auto fr = f.addRect({0, 0}, {20, 10}); int arc = f.addFillet(fr[0], fr[1], 3); CHECK(arc); q = f.solve({}); CHECK(q.ok); CHECK(q.redundant.empty()); NEAR(f.geo(arc)->v[2], 3, 1e-6);
    Sketch h; auto hx = h.addPolygon({0, 0}, {10, 0}, 6); q = h.solve({}); CHECK(q.ok); NEAR(q.dof, 4, 0); CHECK(q.redundant.empty());
    Sketch sl; auto si = sl.addSlot({0, 0}, {20, 5}, 4); q = sl.solve({}); CHECK(q.ok); CHECK(q.redundant.empty()); NEAR(q.dof, 5, 0); (void)si;
    Sketch ar; int a3 = ar.addArc3({0, 0}, {5, 5}, {10, 0}); CHECK(a3); NEAR(ar.geo(a3)->v[2], 5, 1e-9); NEAR(ar.geo(a3)->at(Center).x, 5, 1e-9); CHECK(ar.addArc3({0, 0}, {1, 1}, {2, 2}) == 0);
    Sketch an; int l1 = an.addLine({0, 0}, {10, 0}), l2 = an.addLine({0, 0}, {5, 8}); an.addConstraint(Con::Coincident, {l1, Start}, {l2, Start}); an.addConstraint(Con::Horizontal, {l1, Edge}); an.addConstraint(Con::Angle, {l1, Edge}, {l2, Edge}, {}, "30");
    CHECK(an.solve({}).ok); auto z = *an.geo(l2); NEAR(std::atan2(z.v[3] - z.v[1], z.v[2] - z.v[0]) * 180 / PI, 30, 1e-6);
}
static void trimming() {
    Sketch s; int l = s.addLine({-10, 0}, {10, 0}); int c = s.addCircle({0, 0}, 5);
    CHECK(s.trim(l, {0, 0})); auto q = s.solve({}); CHECK(q.ok); NEAR(s.geo(l)->v[2], -5, 1e-6); CHECK(s.geos.size() == 3);
    CHECK(s.trim(c, {0, 5})); q = s.solve({}); CHECK(q.ok); bool arc = false; for (auto& g : s.geos) if (g.type == Geo::Arc) { arc = true; NEAR(std::sin((g.v[3] + g.v[4]) / 2), -1, 1e-6); } CHECK(arc);
    Sketch t; int a = t.addLine({0, 0}, {10, 0}); t.addLine({4, -3}, {4, 3}); CHECK(t.trim(a, {8, 0})); NEAR(t.geo(a)->v[2], 4, 1e-9); CHECK(t.solve({}).ok);
    int b = t.addLine({50, 50}, {60, 50}); CHECK(t.trim(b, {55, 50})); CHECK(!t.geo(b));
}
static void snapping() {
    Sketch s; int l = s.addLine({10, 10}, {30, 10}), c = s.addCircle({50, 10}, 8);
    auto h = s.snap({10.4, 10.3}, 2, 511, 1); CHECK(h.size() && h[0].kind == SnapPoint && h[0].ref.geo == l && h[0].ref.pos == Start);
    h = s.snap({20.3, 10.2}, 2, 511, 1); CHECK(h.size() && h[0].kind == SnapMid);
    h = s.snap({50.3, 10.2}, 2, 511, 1); CHECK(h.size() && h[0].kind == SnapCenter && h[0].ref.geo == c);
    V2 an{50, 40}; double t = std::acos(8.0 / 30); V2 want{50 + 8 * std::cos(PI / 2 - t), 10 + 8 * std::sin(PI / 2 - t)};
    h = s.snap({want.x + 0.3, want.y}, 2, SnapTangent, 0, &an); CHECK(h.size() == 1); if (h.size()) { NEAR(h[0].p.x, want.x, 1e-9); NEAR(h[0].p.y, want.y, 1e-9); }
    V2 p0{17, 30}; h = s.snap({17.5, 10}, 2, SnapPerpendicular, 0, &p0); CHECK(h.size() == 1); if (h.size()) NEAR(h[0].p.x, 17, 1e-9);
    s.addLine({15, 0}, {15, 20}); h = s.snap({15.2, 10.2}, 1, SnapIntersection, 0); CHECK(h.size() == 1 && h[0].geo2);
    CHECK(s.snap({200, 200}, 1, 255, 0).empty());
}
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
    ok(s, {{"cmd", "save"}, {"path", "/tmp/t.vrcad"}}); Session b; ok(b, {{"cmd", "load"}, {"path", "/tmp/t.vrcad"}}); NEAR(vol(b), 45000 - PI * 80, 1e-3);
    ok(s, {{"cmd", "export_stl"}, {"path", "/tmp/t.stl"}});
#ifdef VRCAD_STEP
    ok(s, {{"cmd", "export_step"}, {"path", "/tmp/t.step"}}); { std::FILE* f = std::fopen("/tmp/t.step", "rb"); CHECK(f); if (f) { char b[14] = {}; CHECK(std::fread(b, 1, 13, f) == 13); CHECK(std::string(b) == "ISO-10303-21;"); std::fclose(f); } }
#endif
    ok(s, {{"cmd", "feature.delete"}, {"feature", pad}, {"with_dependents", true}}); CHECK(s.wait()->bodies.empty());
}
static int profile(Session& s, const char* plane, json add) { int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", plane}})["sketch"]; add["cmd"] = "sketch.add"; ok(s, add); return k; }
static void solids() {
    {   Session s; int k = profile(s, "XZ", {{"kind", "circle"}, {"points", {{20, 0}, {25, 0}}}}); ok(s, {{"cmd", "feature.add"}, {"type", "revolve"}, {"sketch", k}, {"axis", -2}, {"angle", "360"}}); NEAR(vol(s), 2 * PI * PI * 20 * 25, 0.01); noErrors(s); }
    {   Session s; int k = profile(s, "XY", {{"kind", "circle"}, {"points", {{0, 0}, {3, 0}}}}); ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}, {2, 0}}}});
        int p = profile(s, "XZ", {{"kind", "line"}, {"points", {{0, 0}, {0, 30}}}}); ok(s, {{"cmd", "sketch.add"}, {"kind", "arc_center"}, {"points", {{20, 30}, {20, 50}, {0, 30}}}});
        ok(s, {{"cmd", "feature.add"}, {"type", "sweep"}, {"sketch", k}, {"path", p}}); NEAR(vol(s), PI * 5 * (30 + PI * 10), 0.5); noErrors(s); }
    {   Session s; int k = profile(s, "XY", {{"kind", "rect"}, {"points", {{-1, -1}, {1, 1}}}}); int p = profile(s, "XZ", {{"kind", "spline"}, {"points", {{0, 0}, {5, 20}, {0, 40}, {10, 60}}}}); ok(s, {{"cmd", "feature.add"}, {"type", "sweep"}, {"sketch", k}, {"path", p}}); double v = vol(s); if (!(v > 180 && v < 260)) std::printf("  v=%g\n", v); CHECK(v > 180 && v < 260); noErrors(s); }
    {   Session s; int k = profile(s, "XY", {{"kind", "rect"}, {"points", {{-1, -1}, {1, 1}}}}); int p = profile(s, "XZ", {{"kind", "line"}, {"points", {{0, 0}, {0, 20}}}}); ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{0, 20}, {20, 20}}}}); ok(s, {{"cmd", "feature.add"}, {"type", "sweep"}, {"sketch", k}, {"path", p}}); NEAR(vol(s), 160, 1); noErrors(s); }
    {   Session s; int a = profile(s, "XY", {{"kind", "circle"}, {"points", {{0, 0}, {5, 0}}}}); int b = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}, {"offset", "10"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}, {10, 0}}}}); ok(s, {{"cmd", "feature.add"}, {"type", "loft"}, {"sketch", a}, {"sketch2", b}}); NEAR(vol(s), PI * 10 / 3 * (25 + 50 + 100), 1); noErrors(s); }
    {   Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "20"}})["feature"]; NEAR(vol(s), 8000, 1e-6);
        int c = ok(s, {{"cmd", "feature.add"}, {"type", "sphere"}, {"radius", "5"}, {"at", {0, 0, 20}}, {"op", "new"}})["feature"]; CHECK(s.wait()->bodies.size() == 2);
        ok(s, {{"cmd", "feature.add"}, {"type", "boolean"}, {"op", "cut"}, {"body", b}, {"body2", c}}); NEAR(vol(s), 8000 - 2.0 / 3 * PI * 125, 0.01); CHECK(s.wait()->bodies.size() == 1); noErrors(s);
        int e = 0; for (int i = 1; i <= 12; ++i) { auto g = edgeSig(s.wait()->bodies.at(b).shape, i); if (std::fabs(g.mid.z) < 1e-6 && std::fabs(g.length - 20) < 1e-6) e = i; } CHECK(e);
        int f = ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"edges", {e}}, {"radius", "2"}})["feature"]; NEAR(vol(s), 8000 - 2.0 / 3 * PI * 125 - (4 - PI) * 20, 0.01); noErrors(s);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"radius", "500"}}); CHECK(s.wait()->errors.count(f)); CHECK(!s.wait()->bodies.empty());
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"radius", "1"}}); noErrors(s);
        ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"x", "30"}}); noErrors(s); CHECK(vol(s) > 11000); }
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
    ok(s, {{"cmd", "save"}, {"path", "/tmp/u.vrcad"}}); { Session z; ok(z, {{"cmd", "load"}, {"path", "/tmp/u.vrcad"}}); NEAR(volume(z.wait()->bodies.at(p).shape), 5000, 1e-6); }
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
static void output() {   // Measurements and 3MF export
    Session s; int a = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "20"}})["feature"]; int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "4"}, {"height", "30"}, {"at", {40, 0, 0}}, {"op", "new"}})["feature"];
    int side = faceAt(s, a, {1, 0, 0}, 10), top = faceAt(s, a, {0, 0, 1}, 20), bot = faceAt(s, a, {0, 0, -1}, 0), round = 0, ring = 0;
    for (int i = 1; i <= 3; ++i) { auto f = ok(s, {{"cmd", "face_info"}, {"body", b}, {"face", i}}); if (f["kind"] == "cylinder") { round = i; NEAR(f["radius"], 4, 1e-9); } auto e = ok(s, {{"cmd", "edge_info"}, {"body", b}, {"edge", i}}); if (e["kind"] == "circle") { ring = i; NEAR(e["radius"], 4, 1e-9); } } CHECK(round && ring);
    auto m = ok(s, {{"cmd", "measure_between"}, {"a", {{"body", a}, {"face", side}}}, {"b", {{"body", b}, {"face", round}}}}); NEAR(m["distance"], 26, 1e-6); NEAR(m["angle"], 0, 1e-6); NEAR(m["points"][0][0], 10, 1e-6); NEAR(m["points"][1][0], 36, 1e-6);
    m = ok(s, {{"cmd", "measure_between"}, {"a", {{"body", a}, {"face", top}}}, {"b", {{"body", a}, {"face", bot}}}}); NEAR(m["distance"], 20, 1e-9); NEAR(m["angle"], 0, 1e-9);
    m = ok(s, {{"cmd", "measure_between"}, {"a", {{"body", a}, {"face", top}}}, {"b", {{"body", a}, {"face", side}}}}); NEAR(m["distance"], 0, 1e-9); NEAR(m["angle"], 90, 1e-9);
    m = ok(s, {{"cmd", "measure_between"}, {"a", {{"body", a}, {"face", top}}}, {"b", {{"body", b}, {"edge", ring}}}}); NEAR(m["angle"], 0, 1e-6);
    err(s, {{"cmd", "measure_between"}, {"a", {{"body", a}, {"face", 99}}}, {"b", {{"body", a}, {"face", 1}}}}); err(s, {{"cmd", "measure_between"}, {"a", {{"body", a}}}, {"b", {{"body", a}}}}); err(s, {{"cmd", "measure_between"}});
    ok(s, {{"cmd", "feature.add"}, {"type", "sphere"}, {"radius", "6"}, {"at", {10, 10, 20}}, {"body", a}, {"op", "cut"}}); noErrors(s);
    ok(s, {{"cmd", "export_3mf"}, {"path", "/tmp/t.3mf"}}); err(s, {{"cmd", "export_3mf"}, {"path", "/nope/t.3mf"}});
    for (int id : {a, b}) {   // Each side of a triangle must have one neighbour in the opposite direction.
        TriMesh t = weldedMesh(s.wait()->bodies.at(id).shape, 0.02); std::map<std::pair<int, int>, int> e; double v = 0; int open = 0;
        for (size_t i = 0; i < t.tri.size(); i += 3) { const Vec3 &p = t.pos[t.tri[i]], &q = t.pos[t.tri[i + 1]], &r = t.pos[t.tri[i + 2]]; v += (p.x * (q.y * r.z - q.z * r.y) + p.y * (q.z * r.x - q.x * r.z) + p.z * (q.x * r.y - q.y * r.x)) / 6; for (int k = 0; k < 3; ++k) e[{t.tri[i + k], t.tri[i + (k + 1) % 3]}]++; }
        for (auto& [k, n] : e) if (n != 1 || !e.count({k.second, k.first})) ++open;
        CHECK(open == 0); double w = volume(s.wait()->bodies.at(id).shape); NEAR(v, w, w * 0.01);
    }
}
static int edgeAt(Session& s, int body, Vec3 m) { auto& b = s.wait()->bodies.at(body); for (int i = 1; i < 200; ++i) { try { auto e = edgeSig(b.shape, i); if (std::hypot(e.mid.x - m.x, e.mid.y - m.y, e.mid.z - m.z) < 1e-6) return i; } catch (KernelError&) { break; } } return 0; }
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
        ok(s, {{"cmd", "save"}, {"path", "/tmp/f.vrcad"}}); { Session z; ok(z, {{"cmd", "load"}, {"path", "/tmp/f.vrcad"}}); NEAR(vol(z), 35000 + PI * 100, 1e-3); noErrors(z); ok(z, {{"cmd", "feature.edit"}, {"feature", b}, {"z", "10"}}); NEAR(vol(z), 10000 + PI * 100, 1e-3); noErrors(z); }
        ok(s, {{"cmd", "undo"}}); ok(s, {{"cmd", "undo"}}); s.wait(); NEAR(sk(s, k)["origin"][2], 20, 1e-9); NEAR(vol(s), 8000 + PI * 100, 1e-3); noErrors(s); err(s, {{"cmd", "feature.delete"}, {"feature", b}}); }
    {   // A fillet stays on its edge after a size change and then a change of the numbers. If the edge is gone, there is an error.
        Session s; int b = box(s, "20", "20", "20", {0, 0, 0}, "new"); int e = edgeAt(s, b, {10, 0, 20}); CHECK(e); int f = ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"edges", {e}}, {"radius", "2"}})["feature"]; const double cut = (4 - PI) * 20;
        ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"z", "50"}}); NEAR(vol(s), 20000 - cut, 0.01); noErrors(s);
        int c = box(s, "4", "4", "10", {-6, -6, 45}, "cut"); ok(s, {{"cmd", "feature.move"}, {"feature", c}, {"before", f}}); NEAR(vol(s), 20000 - 80 - cut, 0.01); noErrors(s);
        ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"z", "48"}}); NEAR(vol(s), 19200 - 48 - cut, 0.01); noErrors(s); CHECK(!edgeAt(s, b, {10, 0, 48})); }
    {   // The edge is gone, and there is no edge at the same place.
        Session s; int b = box(s, "20", "20", "20", {0, 0, 0}, "new"); int e = edgeAt(s, b, {10, 0, 20}); int f = ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"edges", {e}}, {"radius", "1"}})["feature"];
        int c = box(s, "4", "40", "4", {10, 0, 18}, "cut"); ok(s, {{"cmd", "feature.move"}, {"feature", c}, {"before", f}}); CHECK(s.wait()->errors.count(f)); NEAR(vol(s), 8000 - 2 * 2 * 20, 1e-6);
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
}
static void refs() {   // Snap results make constraints.
    Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"];
    int c = ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{50, 10}, {58, 10}}}})["ids"][0];
    auto h = ok(s, {{"cmd", "sketch.snap"}, {"point", {58, 14}}, {"radius", 6}, {"mask", 32}, {"grid", 0}, {"anchor", {50, 40}}})["hits"]; CHECK(h.size() == 1);
    int l = ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{50, 40}, h[0]["point"]}}, {"refs", {nullptr, h[0]["ref"]}}})["ids"][0];
    auto st = sk(s, k); CHECK(st["constraints"].size() == 1 && st["constraints"][0]["type"] == "tangent"); CHECK(st["redundant"].empty());
    ok(s, {{"cmd", "sketch.constrain"}, {"type", "radius"}, {"a", {{"geo", c}, {"pos", 0}}}, {"expr", "12"}});
    ok(s, {{"cmd", "sketch.drag"}, {"geo", l}, {"pos", 1}, {"to", {80, 60}}, {"live", true}}); ok(s, {{"cmd", "sketch.drag"}, {"geo", l}, {"pos", 1}, {"to", {90, 60}}, {"live", true}});
    st = sk(s, k); double x1 = st["geos"][1]["points"][0]["p"][0], y1 = st["geos"][1]["points"][0]["p"][1], x2 = st["geos"][1]["points"][1]["p"][0], y2 = st["geos"][1]["points"][1]["p"][1], cx = st["geos"][0]["points"][0]["p"][0], cy = st["geos"][0]["points"][0]["p"][1];
    NEAR(std::hypot(x2 - cx, y2 - cy), 12, 1e-5); NEAR((x2 - x1) * (x2 - cx) + (y2 - y1) * (y2 - cy), 0, 1e-3); NEAR(x1, 90, 1e-3);
    ok(s, {{"cmd", "undo"}}); st = sk(s, k); NEAR(st["geos"][1]["points"][0]["p"][0], 50, 5); CHECK(st["constraints"].size() == 2);
    CHECK(err(s, {{"cmd", "sketch.constrain"}, {"type", "radius"}, {"a", {{"geo", c}, {"pos", 0}}}, {"expr", "13"}}).size() > 0);
    // Bad input must not stop the app.
    for (auto& b : {json(nullptr), json{{"cmd", 5}}, json{{"cmd", "sketch.add"}}, json{{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{0, 0}}}}, json{{"cmd", "sketch.add"}, {"kind", "line"}, {"points", "x"}}, json{{"cmd", "feature.add"}, {"type", "pad"}}, json{{"cmd", "feature.add"}, {"type", "fillet"}, {"edges", {99}}, {"radius", "1"}}, json{{"cmd", "load"}, {"path", "/nope"}}, json{{"cmd", "sketch.fillet"}, {"a", 1}, {"b", 1}, {"radius", "1"}}}) err(s, b);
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
static void groups() {   // The solver divides a sketch into groups. The result must be the same as for one group.
    std::mt19937 r(7); auto n = [&](int k) { return (int)(r() % k); }; int solved = 0, conflicts = 0, worse = 0;
    for (int t = 0; t < 300; ++t) {
        Sketch s; std::vector<int> id;
        for (int i = 0; i < 12; ++i) { V2 a{n(100) + 0.5, n(100) + 0.25}, b{a.x + 5 + n(20), a.y + n(30)};
            switch (n(6)) { case 0: id.push_back(s.addPoint(a)); break; case 1: id.push_back(s.addCircle(a, 1 + n(9))); break; case 2: id.push_back(s.addArc(a, 2 + n(9), 0.3, 2)); break; case 3: for (int q : s.addRect(a, {b.x, b.y + 3})) id.push_back(q); break; default: id.push_back(s.addLine(a, b)); } }
        auto line = [&] { for (;;) if (int q = id[n(id.size())]; s.geo(q)->type == Geo::Line) return q; };
        id.push_back(s.addLine({1, 2}, {9, 5}));
        for (int i = n(9); i > 0; --i) switch (n(7)) {
            case 0: s.addConstraint(Con::Horizontal, {line(), Edge}); break; case 1: s.addConstraint(Con::Vertical, {line(), Edge}); break;
            case 2: s.addConstraint(Con::Distance, {line(), Edge}, {}, {}, std::to_string(5 + n(20))); break; case 3: s.addConstraint(Con::Coincident, {line(), End}, {line(), Start}); break;
            case 4: s.addConstraint(Con::Coincident, {line(), Start}, {-1, Start}); break; case 5: s.addConstraint(Con::Parallel, {line(), Edge}, {line(), Edge}); break; default: s.addConstraint(Con::Lock, {line(), Start}); }
        Sketch a = s, b = s; Ref d{line(), End}; bool drag = n(2); V2 to{(double)n(99), (double)n(99)};
        SolveResult x = a.solve({}, drag ? &d : nullptr, to), y = b.solveGroup({}, drag ? &d : nullptr, to);
        for (auto* v : {&x, &y}) { std::sort(v->conflicting.begin(), v->conflicting.end()); std::sort(v->redundant.begin(), v->redundant.end()); }
        worse += !x.ok && y.ok; if (!x.ok || !y.ok) { conflicts++; continue; }
        solved++; CHECK(x.dof == y.dof); CHECK(x.redundant.size() == y.redundant.size()); CHECK(x.freeGeos == y.freeGeos);
        for (size_t i = 0; i < a.geos.size(); ++i) CHECK(a.geos[i].id == b.geos[i].id);   // An open sketch has many correct solutions, thus the positions can be different.
        for (size_t i = 0; i < a.cons.size(); ++i) CHECK(a.cons[i].id == b.cons[i].id && a.cons[i].value == b.cons[i].value);
    }
    std::printf("  %d solved, %d not solved\n", solved, conflicts); CHECK(solved > 100); CHECK(worse < 4);   // The solver does not always find the same solution, also with one group.
}
static void cache() {   // state() keeps the data of sketches that did not change. The data must stay correct.
    Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"], last = 0;
    double p[4][2] = {{0, 0}, {20, 0}, {0, 20}, {0, 0}};
    for (int i = 0; i < 3; ++i) last = ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{p[i][0], p[i][1]}, {p[i + 1][0], p[i + 1][1]}}}})["ids"][0];
    auto drag = [&](double x) { ok(s, {{"cmd", "sketch.drag"}, {"geo", last}, {"pos", 2}, {"to", {x, 5}}, {"live", true}}); };
    auto end = [&] { return sk(s, k)["geos"][2]["points"][1]["p"][0].get<double>(); };
    CHECK(sk(s, k)["closed"] == true);
    drag(5); NEAR(end(), 5, 1e-6); drag(6); NEAR(end(), 6, 1e-6);
    ok(s, {{"cmd", "undo"}}); CHECK(sk(s, k)["closed"] == true); NEAR(end(), 0, 1e-6);
    ok(s, {{"cmd", "redo"}}); CHECK(sk(s, k)["closed"] == false); NEAR(end(), 6, 1e-6);
    ok(s, {{"cmd", "undo"}}); sk(s, k); drag(7); sk(s, k); ok(s, {{"cmd", "sketch.close"}}); CHECK(sk(s, k)["closed"] == false);
    ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "9"}});
    ok(s, {{"cmd", "sketch.open"}, {"sketch", k}}); ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", {{"geo", last}, {"pos", 0}}}, {"expr", "w"}});
    auto len = [&] { auto q = sk(s, k)["geos"][2]["points"]; return std::hypot(q[0]["p"][0].get<double>() - q[1]["p"][0].get<double>(), q[0]["p"][1].get<double>() - q[1]["p"][1].get<double>()); };
    NEAR(len(), 9, 1e-6); ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "11"}}); NEAR(len(), 11, 1e-6); ok(s, {{"cmd", "undo"}}); NEAR(len(), 9, 1e-6);
    std::map<int, std::shared_ptr<const json>> a, b; s.state(&a); s.state(&b); CHECK(a.size() == 1 && a[k] == b[k]); CHECK(*a[k] == sk(s, k));
}
static void speed() {
    Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; (void)k; int last = 0;
    for (int i = 0; i < 8; ++i) last = ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{i * 30, 0}, {i * 30 + 20, 10}}}})["ids"][0];
    auto t = std::chrono::steady_clock::now(); int n = 50; for (int i = 0; i < n; ++i) ok(s, {{"cmd", "sketch.drag"}, {"geo", last}, {"pos", 1}, {"to", {210 + i * 0.1, 1}}, {"live", true}});
    std::printf("  drag with 32 lines: %.2f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count() / n);
    t = std::chrono::steady_clock::now(); for (int i = 0; i < 20; ++i) s.state(); std::printf("  state: %.2f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count() / 20);
}
static void edgeChains() {   // #49: all edges of a face (with holes), the smooth chain from an edge, all edges of a solid.
    auto edgesOf = [](Session& s, json c) { c["cmd"] = "edge_group"; auto r = ok(s, c); std::vector<int> v; for (auto& x : r["edges"]) v.push_back(x.get<int>()); return v; };
    auto faceCount = [](Session& s, int b) { int n = 0; for (TopExp_Explorer e(s.wait()->bodies.at(b).shape, TopAbs_FACE); e.More(); e.Next()) ++n; return n; };
    auto vertical = [](Session& s, int b) {   // Straight edges along Z.
        auto shape = s.wait()->bodies.at(b).shape; TopTools_IndexedMapOfShape m; TopExp::MapShapes(shape, TopAbs_EDGE, m); std::vector<int> v;
        for (int i = 1; i <= m.Extent(); ++i) { auto q = edgeSig(shape, i); if (q.kind == 1 && std::fabs(q.dir.z) > 0.99) v.push_back(i); }
        return v;
    };
    auto topEdge = [](Session& s, int b) {   // A straight edge of the top face, along X.
        auto shape = s.wait()->bodies.at(b).shape; TopTools_IndexedMapOfShape m; TopExp::MapShapes(shape, TopAbs_EDGE, m);
        for (int i = 1; i <= m.Extent(); ++i) { auto q = edgeSig(shape, i); if (q.kind == 1 && std::fabs(q.dir.x) > 0.99 && std::fabs(q.mid.z - 10) < 1e-6) return i; }
        return 0;
    };
    // 1. Box: 12 edges, a face has 4, a chain stops at the sharp corners. Fillet and chamfer of a face.
    {
        Session s; ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "20"}});
        int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "w"}, {"y", "10"}, {"z", "10"}})["feature"]; noErrors(s);
        CHECK(edgesOf(s, {{"mode", "all"}, {"body", b}}).size() == 12);
        int top = faceAt(s, b, {0, 0, 1}, 10);
        auto fe = edgesOf(s, {{"mode", "face"}, {"body", b}, {"face", top}}); CHECK(fe.size() == 4);
        CHECK(edgesOf(s, {{"mode", "tangent"}, {"body", b}, {"edges", {fe[0]}}}).size() == 1);
        err(s, {{"cmd", "edge_group"}, {"mode", "face"}, {"body", b}, {"face", 99}});
        err(s, {{"cmd", "edge_group"}, {"mode", "tangent"}, {"body", b}, {"edges", json::array()}});
        err(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", b}, {"faces", {99}}, {"radius", "2"}});
        int ff = ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", b}, {"faces", {top}}, {"radius", "2"}})["feature"]; noErrors(s);
        NEAR(vol(s, b), 1951.563410, 1e-4); CHECK(faceCount(s, b) == 10);
        // The face reference follows a change of the size: the same as the 4 edges of the new top.
        ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "30"}}); noErrors(s);
        double wide = vol(s, b); CHECK(wide > 2900 && wide < 3000);
        ok(s, {{"cmd", "save"}, {"path", "/tmp/edge_chains.vrcad"}});
        { Session z; ok(z, {{"cmd", "load"}, {"path", "/tmp/edge_chains.vrcad"}}); noErrors(z); NEAR(vol(z, b), wide, 1e-6); }
        ok(s, {{"cmd", "undo"}}); noErrors(s); NEAR(vol(s, b), 1951.563410, 1e-4);
        ok(s, {{"cmd", "undo"}}); noErrors(s); NEAR(vol(s, b), 2000, 1e-6);   // The fillet is gone.
        ok(s, {{"cmd", "redo"}}); noErrors(s); NEAR(vol(s, b), 1951.563410, 1e-4);
        (void)ff;
        // Chamfer of a face.
        Session c; int cb = ok(c, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "10"}, {"z", "10"}})["feature"];
        int ct = faceAt(c, cb, {0, 0, 1}, 10);
        ok(c, {{"cmd", "feature.add"}, {"type", "chamfer"}, {"body", cb}, {"faces", {ct}}, {"radius", "2"}}); noErrors(c);
        CHECK(vol(c, cb) < 2000 && faceCount(c, cb) == 10);
        Session d; int db = ok(d, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "10"}, {"z", "10"}})["feature"];
        int dt = faceAt(d, db, {0, 0, 1}, 10); auto de = edgesOf(d, {{"mode", "face"}, {"body", db}, {"face", dt}});
        ok(d, {{"cmd", "feature.add"}, {"type", "chamfer"}, {"body", db}, {"edges", de}, {"radius", "2"}}); noErrors(d);
        NEAR(vol(c, cb), vol(d, db), 1e-6);
    }
    // 2. A face with a hole: the edges of the hole are in the group.
    {
        Session s;
        int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "10"}})["feature"]; noErrors(s);
        int top = faceAt(s, b, {0, 0, 1}, 10);
        int sk = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", top}})["sketch"]; s.wait();
        ok(s, {{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {{0, 0}}}});
        ok(s, {{"cmd", "feature.add"}, {"type", "hole"}, {"sketch", sk}, {"diameter", "6"}, {"through", true}}); noErrors(s);
        top = faceAt(s, b, {0, 0, 1}, 10);
        auto fe = edgesOf(s, {{"mode", "face"}, {"body", b}, {"face", top}});
        CHECK(fe.size() >= 5 && fe.size() <= 6);   // 4 outer edges and the circle of the hole (1 or 2 edges).
        double before = vol(s, b);
        ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", b}, {"faces", {top}}, {"radius", "1"}}); noErrors(s);
        CHECK(vol(s, b) < before);
    }
    // 3. Smooth chain through fillets: round the 4 vertical edges, then the top outline is one smooth chain of 8 edges.
    {
        Session s; ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "20"}});
        int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "w"}, {"y", "10"}, {"z", "10"}})["feature"]; noErrors(s);
        auto vs = vertical(s, b); CHECK(vs.size() == 4);
        ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", b}, {"edges", vs}, {"radius", "2"}}); noErrors(s);
        int e = topEdge(s, b); CHECK(e > 0);
        auto chain = edgesOf(s, {{"mode", "tangent"}, {"body", b}, {"edges", {e}}});
        CHECK(chain.size() == 8);
        double before = vol(s, b); int faces = faceCount(s, b);
        ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", b}, {"edges", chain}, {"radius", "1"}}); noErrors(s);
        CHECK(vol(s, b) < before); CHECK(faceCount(s, b) == faces + 8);
        // Parametric change keeps the result valid.
        ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "30"}}); noErrors(s);
        CHECK(faceCount(s, b) == faces + 8);
        // Only 2 vertical edges rounded: the chain stops at the sharp corners.
        Session t; int tb = ok(t, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "10"}, {"z", "10"}})["feature"]; noErrors(t);
        auto tv = vertical(t, tb); CHECK(tv.size() == 4);
        auto shape = t.wait()->bodies.at(tb).shape; std::vector<int> two;
        for (int i : tv) if (std::fabs(edgeSig(shape, i).mid.y + 5) < 1e-6) two.push_back(i);   // The two corners of the side y = -5.
        CHECK(two.size() == 2);
        ok(t, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", tb}, {"edges", two}, {"radius", "2"}}); noErrors(t);
        int te = 0; shape = t.wait()->bodies.at(tb).shape; TopTools_IndexedMapOfShape m; TopExp::MapShapes(shape, TopAbs_EDGE, m);
        for (int i = 1; i <= m.Extent(); ++i) { auto q = edgeSig(shape, i); if (q.kind == 1 && std::fabs(q.dir.x) > 0.99 && std::fabs(q.mid.z - 10) < 1e-6 && std::fabs(q.mid.y + 5) < 1e-6) { te = i; break; } }
        CHECK(te > 0);
        auto c2 = edgesOf(t, {{"mode", "tangent"}, {"body", tb}, {"edges", {te}}});
        CHECK(c2.size() == 5);   // The line, 2 arcs and 2 lines, then the sharp corners stop the chain.
        double tb0 = vol(t, tb);
        ok(t, {{"cmd", "feature.add"}, {"type", "chamfer"}, {"body", tb}, {"edges", c2}, {"radius", "1"}}); noErrors(t);
        CHECK(vol(t, tb) < tb0 && faceCount(t, tb) == 8 + 5);
    }
}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);   // Show all lines if a test stops the program.
    std::pair<const char*, void (*)()> t[] = {{"expressions", expressions}, {"solver", solver}, {"trimming", trimming}, {"snapping", snapping}, {"parts", parts}, {"solids", solids}, {"up to a face", upTo}, {"output", output}, {"following", following}, {"quick", quick}, {"handles", handles}, {"refs", refs}, {"editing", editing}, {"groups", groups}, {"cache", cache}, {"speed", speed}, {"edge chains", edgeChains}};
    for (auto& [n, f] : t) { std::printf("%s\n", n); auto a = std::chrono::steady_clock::now(); f(); std::printf("  %.0f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count()); std::fflush(stdout); }
    std::printf("%d checks, %d failures\n", checks, failed); return failed ? 1 : 0;
}
