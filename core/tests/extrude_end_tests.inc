// SPDX-License-Identifier: LGPL-2.1-or-later
// A pad or a pocket that stops at a curved face or at the next face, and a start that is not at the sketch. core_tests.cpp includes this file.
static int curvedFace(Session& s, int b, const char* kind) { const auto q = s.wait(); const auto& k = q->bodies.at(b).shape; for (int i = 1; i < 60; ++i) try { if (faceInfo(k, i).kind == kind) return i; } catch (...) { break; } return 0; }
// The volume between a sketch at the height 0 and the height z(x, y), for a circle or a rectangle around (x0, y0)
static double under(double x0, double y0, double a, double b, bool round, const std::function<double(double, double)>& z) {
    double v = 0; const int n = 600; for (int i = 0; i < n; ++i) for (int j = 0; j < n; ++j) {
        const double p = (i + 0.5) / n, q = (j + 0.5) / n; if (round) { const double r = a * p, t = 2 * std::numbers::pi * q; v += z(x0 + r * std::cos(t), y0 + r * std::sin(t)) * r * a * 2 * std::numbers::pi; } else v += z(x0 + a * (p - 0.5), y0 + b * (q - 0.5)) * a * b;
    } return v / n / n;
}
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
