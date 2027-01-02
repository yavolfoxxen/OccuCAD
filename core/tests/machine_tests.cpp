// SPDX-License-Identifier: LGPL-2.1-or-later
// Parts of machines and boxes: gears, threads, screws, lids, hinges, joints and grid boxes.
#include "core_tests.h"
static Lines outlineAt0(const TopoDS_Shape& s) {
    Lines o; TopTools_IndexedMapOfShape m; TopExp::MapShapes(s, TopAbs_EDGE, m); auto T = [](const gp_Pnt& p) { return V2{p.X() * std::cos(0.1234) - p.Y() * std::sin(0.1234), p.X() * std::sin(0.1234) + p.Y() * std::cos(0.1234)}; };
    for (int i = 1; i <= m.Extent(); ++i) {
        BRepAdaptor_Curve c(TopoDS::Edge(m(i))); const double a = c.FirstParameter(), b = c.LastParameter(); if (std::fabs(c.Value(a).Z()) + std::fabs(c.Value((a + b) / 2).Z()) + std::fabs(c.Value(b).Z()) > 1e-6) continue;
        for (int k = 0; k < 16; ++k) o.push_back({T(c.Value(a + (b - a) * k / 16)), T(c.Value(a + (b - a) * (k + 1) / 16))});
    }
    return o;
}
// How far the points of a go into b, in mm. Negative: the distance between them.
static double deepest(const Lines& a, const Lines& b) {
    double w = -1e9;
    for (auto& s : a) {
        const V2 p = s[0]; bool in = false; double d = 1e9;
        for (auto& [u, v] : b) {
            if ((u.y > p.y) != (v.y > p.y) && p.x < (v.x - u.x) * (p.y - u.y) / (v.y - u.y) + u.x) in = !in;
            const double x = v.x - u.x, y = v.y - u.y, l = x * x + y * y, t = l > 0 ? std::clamp(((p.x - u.x) * x + (p.y - u.y) * y) / l, 0.0, 1.0) : 0; d = std::min(d, std::hypot(u.x + t * x - p.x, u.y + t * y - p.y));
        }
        w = std::max(w, in ? d : -d);
    }
    return w;
}
static void gears() {   // Gears turn together without an overlap (#248)
    struct Pair { int a, b; double pressure; bool internal; double backlash; };
    for (auto [a, b, pressure, internal, backlash] : {Pair{20, 40, 20, false, 0}, {6, 30, 20, false, 0}, {12, 17, 20, false, 0.2}, {10, 60, 14.5, false, 0}, {9, 20, 25, false, 0}, {17, 40, 20, true, 0}, {12, 24, 20, true, 0.2}, {20, 28, 20, true, 0}}) {
        const double m = 2, away = m * (internal ? b - a : a + b) / 2;
        for (int i = 0; i < 2; ++i) {
            GearShape x; x.module = m; x.teeth = a; x.pressure = pressure; x.height = 1; x.backlash = backlash; GearShape y = x; y.teeth = b; y.internal = internal; const double turn = 360.0 / a * (i + 0.3) / 2;
            y.angle = internal ? 180.0 / b + turn * a / b : 180 + 180.0 / b - turn * a / b;
            auto first = [&](double extra) { x.angle = turn + extra; return outlineAt0(makeGear(gp_Ax3(gp_Pnt(internal ? away : 0, 0, 0), gp_Dir(0, 0, 1), gp_Dir(1, 0, 0)), x)); };
            const Lines B = outlineAt0(makeGear(gp_Ax3(gp_Pnt(internal ? 0 : away, 0, 0), gp_Dir(0, 0, 1), gp_Dir(1, 0, 0)), y)), A = first(0); const double deep = std::max(deepest(A, B), deepest(B, A));
            // Without backlash, the teeth touch. A gear with an undercut can lose the contact for a short time. If each tooth is 0.2 mm thinner, there are 0.2 mm on each side of a tooth.
            if (backlash == 0) CHECK(deep < 1.5e-3 && deep > (std::min(a, b) < 12 ? -0.02 : -1.5e-3)); else NEAR(-deep, 0.2 * std::cos(pressure * PI / 180), 2e-3);
            for (double e : {-0.5, 0.5}) if (backlash == 0) { const Lines C = first(e); CHECK(std::max(deepest(C, B), deepest(B, C)) > 0.02); }
        }
    }
    for (int n : {6, 11, 18, 100}) for (double p : {14.5, 20.0, 30.0}) for (bool in : {false, true}) {
        GearShape g; g.teeth = n; g.pressure = p; g.internal = in; TopoDS_Shape s; try { s = makeGear(gp_Ax3(), g); } catch (const KernelError& e) { CHECK(in && (n < 12 || p > 25) && e.text.rfind("The teeth of this internal gear are too narrow", 0) == 0); continue; }
        CHECK(BRepCheck_Analyzer(s).IsValid()); const double v = volume(s) / 5, r = n / 2.0; if (in) CHECK(v > PI * (std::pow(r + 3.75, 2) - std::pow(r + 1.25, 2)) && v < PI * (std::pow(r + 3.75, 2) - std::pow(r - 0.6, 2))); else CHECK(v > PI * std::pow(r - 1.25, 2) && v < PI * std::pow(r + 1, 2));
    }
    Session s; ok(s, {{"cmd", "var.set"}, {"name", "n"}, {"expr", "12"}}); json c = {{"cmd", "feature.add"}, {"type", "gear"}, {"module", "1.5"}, {"teeth", "n"}, {"height", "6"}, {"bore", "5"}};
    int f = ok(s, c)["feature"]; noErrors(s); auto one = [&](const char* k) { return s.state()["features"].back()[k].get<double>(); }; NEAR(one("pitch_diameter"), 18, 1e-9); NEAR(one("tip_diameter"), 21, 1e-9); NEAR(one("root_diameter"), 14.25, 1e-9); const double v = vol(s);
    ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"bore", ""}}); NEAR(vol(s) - v, 6 * PI * 6.25, 1e-6); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"backlash", "0.2"}}); CHECK(vol(s) < v + 6 * PI * 6.25 - 10);
    ok(s, {{"cmd", "var.set"}, {"name", "n"}, {"expr", "24"}}); noErrors(s); NEAR(one("pitch_diameter"), 36, 1e-9); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"internal", true}, {"rim", "4"}}); noErrors(s); NEAR(one("root_diameter"), 39.75, 1e-9);
    ok(s, {{"cmd", "save"}, {"path", "gear.vrcad"}}); { Session z; ok(z, {{"cmd", "load"}, {"path", "gear.vrcad"}}); noErrors(z); NEAR(vol(z), vol(s), 1e-6); std::ifstream in("gear.vrcad"); CHECK(json::parse(in)["version"] == 7); }
    auto bad = [&](const char* k, const char* x) { json q = c; q[k] = x; json r = s.exec(q); return r["ok"].get<bool>() ? std::string("ok") : r["error"].get<std::string>(); };
    CHECK(bad("teeth", "12.5") == "The number of teeth must be a whole number"); CHECK(bad("teeth", "4") == "The number of teeth must be from 6 to 400"); CHECK(bad("module", "0") == "The module must be 0.05 mm or more"); CHECK(bad("pressure", "50") == "The pressure angle must be from 10 to 35 degrees");
    CHECK(bad("backlash", "2") == "The backlash must be from zero to one module"); CHECK(bad("bore", "40") == "The hole is too large for this gear"); CHECK(bad("height", "") == "The value is missing: height");
}
static void gearMates() {   // A second gear on the circle around the first one
    auto add = [](Session& s, json c) { c["cmd"] = "feature.add"; c["type"] = "gear"; c["op"] = "new"; return ok(s, c)["feature"].get<int>(); }; auto edit = [](Session& s, int f, const char* k, const char* x) { ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {k, x}}); noErrors(s); };
    auto fits = [&](Session& s, int a, int b, double height) {   // The teeth touch, and do not go into each other. After a small turn, they do.
        auto r = s.wait(); const json h = ok(s, {{"cmd", "feature.handle"}, {"feature", b}}), n = h["axis"], o = h["center"], at = h["origin"]; const gp_Dir up(n[0], n[1], n[2]); const gp_Pnt low = gp_Pnt(o[0], o[1], o[2]).Translated(gp_Vec(up) * -height), mid = gp_Pnt(at[0], at[1], at[2]).Translated(gp_Vec(up) * -height);
        gp_Trsf flat; flat.SetTransformation(gp_Ax3(low, up)); auto lines = [&](int i, double turn) { gp_Trsf t; t.SetRotation(gp_Ax1(mid, up), turn * PI / 180); return outlineAt0(r->bodies.at(i).shape.Moved(TopLoc_Location(flat * t))); };
        const Lines A = lines(a, 0); auto deep = [&](double turn) { const Lines B = lines(b, turn); return std::max(deepest(A, B), deepest(B, A)); }; const double d = deep(0); CHECK(d < 1.5e-3 && d > -0.03); for (double e : {-0.5, 0.5}) CHECK(deep(e) > 0.02); };
    for (auto [x, y, in, ring] : {std::tuple{"12", "20", false, false}, {"13", "9", false, false}, {"40", "17", true, false}, {"15", "32", false, true}}) for (const char* angle : {"0", "37", "90", "-123.4"}) {
        Session s; const int a = add(s, {{"module", "2"}, {"teeth", x}, {"height", "5"}, {"internal", in}, {"angle", "11"}, {"at", {3, -4, 1}}}), b = add(s, {{"mate", a}, {"teeth", y}, {"internal", ring}, {"around", angle}}); noErrors(s); fits(s, a, b, 5);
    }
    Session s; ok(s, {{"cmd", "var.set"}, {"name", "n"}, {"expr", "12"}}); const int a = add(s, {{"module", "1"}, {"teeth", "n"}, {"height", "6"}, {"pressure", "25"}, {"backlash", "0.1"}}), b = add(s, {{"mate", a}, {"teeth", "18"}, {"around", "50"}}), c = add(s, {{"mate", b}, {"teeth", "10"}, {"around", "-20"}, {"height", "4"}}); noErrors(s);
    auto state = [&](int f) { const json all = s.state(); json q; for (auto& x : all["features"]) if (x["id"] == f) q = x; return q; }; NEAR(state(b)["distance"], 15, 1e-9); CHECK(state(b)["usual"]["pressure"] == 25.0 && state(b)["usual"]["backlash"] == 0.1 && !state(b).contains("module")); CHECK(s.wait()->bodies.size() == 3);
    edit(s, b, "around", "130"); ok(s, {{"cmd", "var.set"}, {"name", "n"}, {"expr", "15"}}); noErrors(s); edit(s, a, "module", "1.5"); edit(s, a, "angle", "7"); ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"at", {10, 0, 0}}}); noErrors(s); NEAR(state(b)["distance"], 24.75, 1e-9);
    for (auto [u, w] : {std::pair{a, b}, {b, c}}) { auto r = s.wait(); Vec3 p, q; exactVolume(r->bodies.at(u).shape, &p); exactVolume(r->bodies.at(w).shape, &q); NEAR(std::hypot(p.x - q.x, p.y - q.y), u == a ? 24.75 : 21, 1e-3); }
    const json h = ok(s, {{"cmd", "feature.handle"}, {"feature", b}}); CHECK(h["field"] == "around"); NEAR(h["value"], 130, 1e-9); NEAR(h["center"][0], 10, 1e-9); NEAR(h["axis"][2], 1, 1e-9); NEAR(h["scale"], 180 / PI / 24.75, 1e-9); NEAR(h["direction"][0], -std::sin(130 * PI / 180), 1e-9);
    err(s, {{"cmd", "feature.edit"}, {"feature", b}, {"module", "3"}}); err(s, {{"cmd", "feature.add"}, {"type", "gear"}, {"op", "new"}, {"mate", 999}, {"teeth", "20"}}); err(s, {{"cmd", "feature.add"}, {"type", "gear"}, {"op", "new"}, {"mate", a}}); err(s, {{"cmd", "feature.add"}, {"type", "gear"}, {"op", "new"}, {"mate", a}, {"teeth", "20"}, {"internal", true}});
    json j; ok(s, {{"cmd", "save"}, {"path", "mates.vrcad"}}); std::ifstream("mates.vrcad") >> j; CHECK(j["version"] == 15); { Session z; ok(z, {{"cmd", "load"}, {"path", "mates.vrcad"}}); noErrors(z); NEAR(vol(z), vol(s), 1e-6); }
    {   // The next gear follows a gear that the user turned.
        Session z; const int u = add(z, {{"module", "2"}, {"teeth", "14"}, {"height", "5"}}); ok(z, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", u}, {"dx", "7"}, {"rx", "90"}, {"rz", "20"}}); const int w = add(z, {{"mate", u}, {"teeth", "21"}, {"around", "64"}}); noErrors(z); fits(z, u, w, 5);
    }
}
static void slantedGears() {   // Helical and herringbone teeth
    auto add = [](Session& s, json c) { c["cmd"] = "feature.add"; c["type"] = "gear"; c["op"] = "new"; return ok(s, c)["feature"].get<int>(); };
    for (auto [teeth, slant, in, twice] : {std::tuple{"20", "20", false, false}, {"9", "-35", false, false}, {"13", "30", false, true}, {"34", "15", true, false}, {"40", "-30", true, true}, {"60", "45", false, false}}) {
        Session s; json c = {{"module", "2"}, {"teeth", teeth}, {"height", "12"}, {"helix", slant}, {"herringbone", twice}, {"internal", in}, {"at", {3, -4, 1}}}; if (!in) c["bore"] = "5"; const int f = add(s, c); noErrors(s);
        const TopoDS_Shape a = s.wait()->bodies.at(f).shape; CHECK(BRepCheck_Analyzer(a).IsValid()); double area = 0; for (TopExp_Explorer e(a, TopAbs_FACE); e.More(); e.Next()) { BRepAdaptor_Surface q(TopoDS::Face(e.Current())); if (q.GetType() != GeomAbs_Plane) continue; GProp_GProps g; BRepGProp::SurfaceProperties(e.Current(), g, 1e-7); area += g.Mass() / 2; }
        NEAR(exactVolume(a) / (area * 12), 1, 1e-5);   // The area is the same at each height.
        const double z = std::atof(teeth), b = std::atof(slant) * PI / 180; json q = s.state()["features"][0]; NEAR(q["pitch_diameter"], 2 * z / std::cos(b), 1e-9);
        // A cut in the middle of the height shows the turn of the teeth.
        ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "300"}, {"y", "300"}, {"z", "50"}, {"at", {3, -4, 1 + 7}}, {"op", "cut"}, {"body", f}}); noErrors(s); const TopoDS_Shape low = s.wait()->bodies.at(f).shape; CHECK(BRepCheck_Analyzer(low).IsValid()); NEAR(exactVolume(low) / (area * 7), 1, 1e-5);
        const double turn = std::tan(b) / (z / std::cos(b)) * (twice ? 5 : 7); auto at = [&](const TopoDS_Shape& k, double h, double w) { gp_Trsf t; t.SetTranslation(gp_Vec(-3, 4, -1 - h)); gp_Trsf r; r.SetRotation(gp::OZ(), -w); Lines o = outlineAt0(k.Moved(TopLoc_Location(r * t))); std::erase_if(o, [](auto& q) { return std::hypot(q[0].x, q[0].y) < 2.6; }); return o; };   // Without the hole in the middle
        const Lines A = at(a, 0, 0), B = at(low, 7, turn), D = at(low, 7, turn + 0.02); auto both = [&](const Lines& u, const Lines& v) { return std::max(deepest(u, v), deepest(v, u)); }; CHECK(!A.empty() && std::fabs(both(A, B)) < 2e-3); CHECK(both(A, D) > 0.05);
        Session y; c.erase("helix"); c.erase("herringbone"); add(y, c); noErrors(y); if (std::string(slant) == "20") { json j; ok(s, {{"cmd", "save"}, {"path", "slant.vrcad"}}); std::ifstream("slant.vrcad") >> j; CHECK(j["version"] == 15); ok(y, {{"cmd", "save"}, {"path", "straight.vrcad"}}); std::ifstream("straight.vrcad") >> j; CHECK(j["version"] < 14); }
    }
    // Two gears fit at the bottom and at the top. An outer pair has opposite slants. A ring has the same slant as the gear inside.
    for (auto [x, y, in, ring, twice] : {std::tuple{"12", "20", false, false, false}, {"40", "17", true, false, false}, {"15", "32", false, true, true}, {"11", "18", false, false, true}}) {
        Session s; ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "25"}}); const int a = add(s, {{"module", "2"}, {"teeth", x}, {"height", "9"}, {"helix", "w"}, {"herringbone", twice}, {"internal", in}}), b = add(s, {{"mate", a}, {"teeth", y}, {"internal", ring}, {"around", "37"}});
        for (const char* w : {"25", "-10"}) {
            ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", w}}); noErrors(s); auto r = s.wait(); const json u = s.state()["features"][1]; CHECK(u["usual"]["helix"].get<double>() == std::atof(w) * (in || ring ? 1 : -1)); const gp_Vec to(gp_Pnt(0, 0, 0), gp_Pnt(u["distance"].get<double>() * std::cos(37 * PI / 180), u["distance"].get<double>() * std::sin(37 * PI / 180), 0));
            for (double h : {0.0, 9.0}) {
                auto line = [&](int i, double turn) { gp_Trsf t, k; t.SetTranslation(gp_Vec(0, 0, -h)); if (i == b) k.SetRotation(gp_Ax1(gp_Pnt(0, 0, 0).Translated(to), gp_Dir(0, 0, 1)), turn * PI / 180); return outlineAt0(r->bodies.at(i).shape.Moved(TopLoc_Location(k * t))); }; const Lines A = line(a, 0);
                auto deep = [&](double turn) { const Lines B = line(b, turn); return std::max(deepest(A, B), deepest(B, A)); }; CHECK(deep(0) < 1.5e-3 && deep(0) > -0.03); CHECK(deep(-0.5) > 0.02 && deep(0.5) > 0.02);
            }
        }
        err(s, {{"cmd", "feature.edit"}, {"feature", b}, {"helix", "10"}}); if (twice) err(s, {{"cmd", "feature.edit"}, {"feature", b}, {"height", "5"}});
    }
}
static void racks() {   // A straight bar with teeth, alone and beside a gear
    auto add = [](Session& s, json c) { c["cmd"] = "feature.add"; c["type"] = "gear"; c["op"] = "new"; return ok(s, c)["feature"].get<int>(); };
    for (auto [teeth, slant, twice] : {std::tuple{"8", "0", false}, {"7", "20", false}, {"10", "-30", true}}) {   // The spaces and the teeth have the same area at the pitch line, without the roots.
        Session s; const int f = add(s, {{"module", "2"}, {"teeth", teeth}, {"height", "10"}, {"rack", true}, {"rim", "4"}, {"helix", slant}, {"herringbone", twice}, {"at", {5, 6, 7}}}); noErrors(s); const TopoDS_Shape a = s.wait()->bodies.at(f).shape; CHECK(BRepCheck_Analyzer(a).IsValid());
        const double n = std::atof(teeth), b = std::atof(slant) * PI / 180, step = 2 * PI / std::cos(b), tan = std::tan(20 * PI / 180) / std::cos(b), al = std::atan(tan), rho = 0.76; Vec3 lo, hi; exactBounds(a, lo, hi); NEAR(hi.x - lo.x, n * step, 1e-5); NEAR(lo.x + hi.x, 10, 1e-5); NEAR(lo.y, 6 - 6.5, 1e-5); NEAR(hi.y, 8, 1e-5); NEAR(hi.z - lo.z, 10, 1e-5);
        // The area of one corner: a quadrilateral without a part of the circle
        const double turn = PI / 2 - al, corner = rho * rho * (std::tan(turn / 2) - turn / 2), space = 2 * (2.5 * (step / 4 - 2.5 * tan / 2) + 2 * (step / 4 + 2 * tan / 2)) - 2 * corner; NEAR(exactVolume(a), n * 10 * (step * 8.5 - space), 2e-2); NEAR(s.state()["features"][0]["length"], n * step, 1e-9);
    }
    for (auto [teeth, bar, slant, twice] : {std::tuple{"20", "9", "0", false}, {"13", "10", "25", false}, {"8", "12", "-20", true}}) for (const char* angle : {"0", "77.7", "-90"}) {
        Session s; const int a = add(s, {{"module", "2"}, {"teeth", teeth}, {"height", "6"}, {"angle", "5"}, {"helix", slant}, {"herringbone", twice}, {"at", {1, 2, 3}}}), b = add(s, {{"mate", a}, {"teeth", bar}, {"rack", true}, {"around", angle}}); noErrors(s); auto r = s.wait(); CHECK(BRepCheck_Analyzer(r->bodies.at(b).shape).IsValid());
        for (double h : {0.0, 6.0}) {
            auto line = [&](int i, double turn) { gp_Trsf t, k; t.SetTranslation(gp_Vec(-1, -2, -3 - h)); k.SetRotation(gp::OZ(), turn * PI / 180); return outlineAt0(r->bodies.at(i).shape.Moved(TopLoc_Location(k * t))); }; const Lines B = line(b, 0);
            auto deep = [&](double turn) { const Lines A = line(a, turn); return std::max(deepest(A, B), deepest(B, A)); }; CHECK(deep(0) < 1.5e-3 && deep(0) > -0.03); CHECK(deep(-0.5) > 0.02 && deep(0.5) > 0.02);
        }
        if (std::string(angle) == "0") { err(s, {{"cmd", "feature.add"}, {"type", "gear"}, {"op", "new"}, {"mate", b}, {"teeth", "20"}}); err(s, {{"cmd", "feature.edit"}, {"feature", b}, {"internal", true}}); }
    }
}
static void bevelGears() {   // Two axes that cross. The teeth go to the point where they cross.
    auto add = [](Session& s, json c) { c["cmd"] = "feature.add"; c["type"] = "gear"; c["op"] = "new"; return ok(s, c)["feature"].get<int>(); };
    for (auto [x, y, shaft, angle] : {std::tuple{"20", "20", "90", "0"}, {"12", "30", "90", "77.7"}, {"30", "12", "90", "-90"}, {"15", "22", "60", "10"}, {"14", "18", "110", "200"}}) {
        Session s; const int a = add(s, {{"module", "2"}, {"teeth", x}, {"height", "6"}, {"bevel", y}, {"shaft", shaft}, {"bore", "4"}, {"backlash", "0.1"}, {"angle", "5"}, {"at", {1, 2, 3}}}), b = add(s, {{"mate", a}, {"around", angle}}); noErrors(s); auto r = s.wait(); const json q = s.state()["features"];
        for (int i : {a, b}) { const TopoDS_Shape& k = r->bodies.at(i).shape; CHECK(BRepCheck_Analyzer(k).IsValid()); int solids = 0; for (TopExp_Explorer e(k, TopAbs_SOLID); e.More(); e.Next()) ++solids; CHECK(solids == 1); CHECK(exactVolume(k) > 100); }
        CHECK(q[1]["usual"]["teeth"] == std::atoi(y)); NEAR(q[1]["pitch_diameter"], 2 * std::atof(y), 1e-9); Vec3 lo, hi; exactBounds(r->bodies.at(a).shape, lo, hi); NEAR(lo.z, 3, 1e-5); CHECK(hi.x - lo.x < q[0]["tip_diameter"].get<double>() + 1e-3 && hi.x - lo.x > q[0]["tip_diameter"].get<double>() * 0.97);
        // A half of the gap is 0.05 mm at the pitch circle. After a larger turn to each side, the teeth go into each other.
        const json h = ok(s, {{"cmd", "feature.handle"}, {"feature", b}}); CHECK(h["field"] == "around"); auto both = [&](double turn) { gp_Trsf t; t.SetRotation(gp_Ax1(gp_Pnt(1, 2, 3), gp_Dir(0, 0, 1)), turn / std::atof(x)); try { return exactVolume(boolean(r->bodies.at(a).shape.Moved(TopLoc_Location(t)), r->bodies.at(b).shape, '&')); } catch (const KernelError&) { return 0.0; } };   // No common volume is an error.
        CHECK(both(0) < 1e-4); CHECK(both(-0.14) > 1e-3 && both(0.14) > 1e-3);
        if (std::string(x) == "20") { err(s, {{"cmd", "feature.edit"}, {"feature", b}, {"teeth", "30"}}); err(s, {{"cmd", "feature.edit"}, {"feature", a}, {"bore", "30"}}); err(s, {{"cmd", "feature.edit"}, {"feature", a}, {"helix", "20"}}); ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"bevel", "25"}}); noErrors(s); CHECK(s.state()["features"][1]["usual"]["teeth"] == 25); }
    }
}
static void wormGears() {   // A worm turns a gear. Their axes are perpendicular.
    auto add = [](Session& s, json c) { c["cmd"] = "feature.add"; c["type"] = "gear"; c["op"] = "new"; return ok(s, c)["feature"].get<int>(); };
    for (auto [teeth, slant, starts, angle, bar] : {std::tuple{"24", "6", "1", "0", "30"}, {"20", "-12", "2", "77.7", ""}, {"17", "20", "3", "-140", "21"}}) {
        Session s; json c = {{"module", "2"}, {"teeth", teeth}, {"height", "8"}, {"helix", slant}, {"backlash", "0.1"}, {"angle", "5"}, {"at", {1, 2, 3}}}, w = {{"worm", true}, {"teeth", starts}, {"around", angle}}; const int a = add(s, c); w["mate"] = a; if (*bar) w["height"] = bar; const int b = add(s, w); noErrors(s); auto r = s.wait(); const json q = s.state()["features"];
        const double lead = std::fabs(std::atof(slant)) * PI / 180, h = *bar ? std::atof(bar) : 32, r1 = std::atof(teeth) / std::cos(lead), r2 = std::atof(starts) / std::sin(lead); NEAR(q[1]["distance"], r1 + r2, 1e-9); NEAR(q[1]["pitch_diameter"], 2 * r2, 1e-9);
        const TopoDS_Shape& k = r->bodies.at(b).shape; CHECK(BRepCheck_Analyzer(k).IsValid()); double area = 0; for (TopExp_Explorer e(k, TopAbs_FACE); e.More(); e.Next()) { BRepAdaptor_Surface f(TopoDS::Face(e.Current())); if (f.GetType() != GeomAbs_Plane) continue; GProp_GProps g; BRepGProp::SurfaceProperties(e.Current(), g, 1e-7); area += g.Mass() / 2; } NEAR(exactVolume(k) / (area * h), 1, 1e-4);
        auto both = [&](double move) { gp_Trsf t; t.SetRotation(gp_Ax1(gp_Pnt(1, 2, 3), gp_Dir(0, 0, 1)), move / r1); try { return exactVolume(boolean(r->bodies.at(a).shape.Moved(TopLoc_Location(t)), k, '&')); } catch (const KernelError&) { return 0.0; } };
        CHECK(both(0) < 1e-4); CHECK(both(-0.14) > 1e-4 && both(0.14) > 1e-4);
        err(s, {{"cmd", "feature.add"}, {"type", "gear"}, {"op", "new"}, {"mate", b}, {"teeth", "20"}}); err(s, {{"cmd", "feature.add"}, {"type", "gear"}, {"op", "new"}, {"worm", true}, {"module", "2"}, {"teeth", "1"}, {"height", "20"}});
    }
}
static void gearJoints() {   // Two gears with perpendicular axes turn together. Their teeth do not go into each other.
    for (auto [first, second] : std::vector<std::pair<json, json>>{{{{"teeth", "14"}, {"bevel", "19"}, {"height", "5"}}, {{"bore", "4"}}}, {{{"teeth", "18"}, {"helix", "9"}, {"height", "6"}}, {{"worm", true}, {"teeth", "2"}, {"height", "20"}, {"bore", "4"}}}, {{{"teeth", "18"}, {"helix", "-9"}, {"height", "6"}}, {{"worm", true}, {"teeth", "2"}, {"height", "20"}, {"bore", "4"}}}}) for (bool flip : {false, true}) {
        Session s; json c = {{"cmd", "feature.add"}, {"type", "gear"}, {"op", "new"}, {"module", "2"}, {"backlash", "0.15"}, {"bore", "5"}}; c.update(first); const int a = ok(s, c)["feature"]; c = {{"cmd", "feature.add"}, {"type", "gear"}, {"op", "new"}, {"mate", a}, {"around", "30"}}; c.update(second); const int b = ok(s, c)["feature"]; noErrors(s); auto r = s.wait();
        auto hinge = [&](int i, bool over) { int f = 0, n = 0; for (TopExp_Explorer e(r->bodies.at(i).shape, TopAbs_FACE); e.More(); e.Next()) { BRepAdaptor_Surface q(TopoDS::Face(e.Current())); ++n; if (q.GetType() == GeomAbs_Cylinder && q.Cylinder().Radius() < 2.6) { TopTools_IndexedMapOfShape m; TopExp::MapShapes(r->bodies.at(i).shape, TopAbs_FACE, m); f = m.FindIndex(e.Current()); } } return ok(s, {{"cmd", "joint.set"}, {"body", i}, {"to", 0}, {"on", i}, {"face", f}, {"kind", "hinge"}, {"flip", over}})["joint"].get<int>(); };
        const int x = hinge(a, flip), y = hinge(b, false); ok(s, {{"cmd", "joint.set"}, {"joint", x}, {"gear", y}}); const json all = s.state()["joints"]; const double ratio = all[0]["ratio"]; NEAR(std::fabs(ratio), std::atof(first["teeth"].get<std::string>().c_str()) / (second.contains("teeth") ? 2 : 19), 1e-9);
        auto turned = [&](int i, const json& j, double by) { gp_Trsf t; t.SetRotation(gp_Ax1(gp_Pnt(j["at"][0], j["at"][1], j["at"][2]), gp_Dir(j["dir"][0], j["dir"][1], j["dir"][2])), by * PI / 180); return r->bodies.at(i).shape.Moved(TopLoc_Location(t)); };
        for (double by : {7.0}) { double v = 0; try { v = exactVolume(boolean(turned(a, all[0], by), turned(b, all[1], by * ratio), '&')); } catch (const KernelError&) {} CHECK(v < 1e-4); try { v = exactVolume(boolean(turned(a, all[0], by), turned(b, all[1], -by * ratio), '&')); } catch (const KernelError&) {} CHECK(v > 1e-3); }
    }
}
static void rackJoints() {   // A rack moves along a line when its gear turns.
    {   // One command makes the joints for each type of gear.
        Session s; auto add = [&](json c) { c["cmd"] = "feature.add"; c["type"] = "gear"; c["op"] = "new"; return ok(s, c)["feature"].get<int>(); }; const int a = add({{"module", "2"}, {"teeth", "15"}, {"height", "5"}, {"helix", "8"}}), b = add({{"mate", a}, {"teeth", "20"}}), c = add({{"mate", a}, {"teeth", "9"}, {"rack", true}, {"around", "90"}}), d = add({{"mate", a}, {"teeth", "1"}, {"worm", true}, {"around", "180"}});
        const int e = add({{"module", "2"}, {"teeth", "15"}, {"height", "5"}, {"bevel", "20"}, {"at", {100, 0, 0}}}), f = add({{"mate", e}}); ok(s, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", f}, {"rx", "30"}, {"dx", "5"}}); noErrors(s); for (int k : {b, c, d, f}) ok(s, {{"cmd", "joint.teeth"}, {"feature", k}});
        const json all = s.state()["joints"]; CHECK(all.size() == 6); int linked = 0; for (auto& j : all) { linked += j.contains("gear"); CHECK(j["kind"] == (j["body"] == c ? "slide" : "hinge")); if (j.contains("gear")) NEAR(std::fabs(j["ratio"].get<double>()), j["body"] == b ? 20. / 15 : j["body"] == d ? 1. / 15 : j["body"] == f ? 20. / 15 : 360 / (PI * 30 / std::cos(8 * PI / 180)), 1e-9); } CHECK(linked == 4);
        err(s, {{"cmd", "joint.teeth"}, {"feature", a}}); ok(s, {{"cmd", "undo"}}); CHECK(s.state()["joints"].size() == 4); ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"teeth", "17"}}); noErrors(s); for (auto& j : s.state()["joints"]) CHECK(!j.value("gone", false));
    }
    for (const char* slant : {"0", "20"}) for (bool first : {false, true}) for (bool flip : {false, true}) {
        Session s; const int a = ok(s, {{"cmd", "feature.add"}, {"type", "gear"}, {"op", "new"}, {"module", "2"}, {"teeth", "15"}, {"height", "5"}, {"bore", "5"}, {"backlash", "0.15"}, {"helix", slant}})["feature"], b = ok(s, {{"cmd", "feature.add"}, {"type", "gear"}, {"op", "new"}, {"mate", a}, {"around", "30"}, {"rack", true}, {"teeth", "12"}})["feature"]; noErrors(s); auto r = s.wait();
        auto joint = [&](int i, GeomAbs_SurfaceType type, const char* kind, auto good) { TopTools_IndexedMapOfShape m; TopExp::MapShapes(r->bodies.at(i).shape, TopAbs_FACE, m); int f = 0; for (int n = 1; n <= m.Extent(); ++n) { BRepAdaptor_Surface q(TopoDS::Face(m(n))); if (q.GetType() == type && good(q)) f = n; } return ok(s, {{"cmd", "joint.set"}, {"body", i}, {"to", 0}, {"on", i}, {"face", f}, {"kind", kind}, {"flip", flip}})["joint"].get<int>(); };
        const gp_Dir bar(-0.5, std::sqrt(0.75), 0); const int x = joint(a, GeomAbs_Cylinder, "hinge", [](auto& q) { return q.Cylinder().Radius() < 2.6; }), y = joint(b, GeomAbs_Plane, "slide", [&](auto& q) { return q.Plane().Axis().Direction().IsParallel(bar, 1e-6); });
        ok(s, {{"cmd", "joint.set"}, {"joint", first ? y : x}, {"gear", first ? x : y}}); const double round = PI * 30 / std::cos(std::atof(slant) * PI / 180);
        json n = ok(s, {{"cmd", "joint.move"}, {"joint", x}, {"angle", 90}}); NEAR(std::fabs(n["values"][std::to_string(y)][1].get<double>()), round / 4, 1e-9); CHECK(n["values"][std::to_string(y)][0] == 0.0);
        auto at = [&](int i, const json& t) { return r->bodies.at(i).shape.Moved(TopLoc_Location([&] { gp_Trsf q; if (!t.is_null()) q.SetValues(t[0], t[1], t[2], t[3], t[4], t[5], t[6], t[7], t[8], t[9], t[10], t[11]); return q; }())); }; auto both = [&](const json& p) { try { return exactVolume(boolean(at(a, p.value(std::to_string(a), json())), at(b, p.value(std::to_string(b), json())), '&')); } catch (const KernelError&) { return 0.0; } }; CHECK(both(n["poses"]) < 1e-4);
        n = ok(s, {{"cmd", "joint.move"}, {"joint", y}, {"distance", round / 8}}); NEAR(std::fabs(n["values"][std::to_string(x)][0].get<double>()), 45, 1e-9); CHECK(both(n["poses"]) < 1e-4);
        ok(s, {{"cmd", "joint.set"}, {"joint", y}, {"distance", {-10, 10}}}); n = ok(s, {{"cmd", "joint.move"}, {"joint", x}, {"angle", 300}}); NEAR(std::fabs(n["values"][std::to_string(y)][1].get<double>()), 10, 1e-9); NEAR(std::fabs(n["values"][std::to_string(x)][0].get<double>()), 3600 / round, 1e-9);
    }
}
static void helixes() {   // A helix and a thread
    auto error = [](Session& s, int f) { auto r = s.wait(); auto it = r->errors.find(f); return it == r->errors.end() ? std::string() : it->second; };
    auto round = [](Session& s, int b, double r) { auto q = s.wait(); for (int i = 1; i <= 20; ++i) try { EdgeSig e = faceSig(q->bodies.at(b).shape, i); if (e.kind == 12 && std::fabs(e.radius - r) < 1e-6) return i; } catch (const KernelError&) { break; } return 0; };
    const double wide = std::sqrt(3) / 2, tilt = std::tan(PI / 6);
    // The volume of the groove for each turn: the area between the surface and the bottom, and the way of its center
    auto groove = [&](double r, double p, bool outer) { double d = (outer ? 17.0 / 24 : 5.0 / 8) * p * wide, a = p * (outer ? 7.0 / 8 : 3.0 / 4), b = a - 2 * d * tilt, c = d * (a + 2 * b) / (3 * (a + b)); return (a + b) / 2 * d * 2 * PI * (outer ? r - c : r + c); };
    {   // A spring
        Session s; int k = profile(s, "XZ", {{"kind", "circle"}, {"points", {{10, 0}}}, {"radius", "1"}});
        int f = ok(s, {{"cmd", "feature.add"}, {"type", "helix"}, {"sketch", k}, {"axis", -2}, {"pitch", "5"}, {"turns", "4"}})["feature"]; NEAR(vol(s), PI * 2 * PI * 10 * 4, 0.05); noErrors(s);
        const double right = vol(s); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"left", true}}); NEAR(vol(s), right, 0.05); noErrors(s);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"height", "10"}}); NEAR(vol(s), right / 2, 0.05); Vec3 lo, hi; bounds(s.wait()->bodies.begin()->second.shape, lo, hi); NEAR(hi.z - lo.z, 12, 0.3);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"pitch", "1.5"}}); CHECK(error(s, f) == "The turns touch each other. Use a larger pitch or a smaller shape");
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"pitch", "0"}}); CHECK(!error(s, f).empty()); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"pitch", "3"}, {"turns", "500"}}); CHECK(!error(s, f).empty());
    }
    {   // An outer thread. A chamfer at the end, and a head at the other end.
        Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "4"}, {"height", "10"}})["feature"];
        int t = ok(s, {{"cmd", "feature.add"}, {"type", "thread"}, {"body", b}, {"faces", {round(s, b, 4)}}, {"pitch", "1.25"}})["feature"]; NEAR(vol(s), 160 * PI - 8 * groove(4, 1.25, true), 0.3); noErrors(s);
        ok(s, {{"cmd", "feature.edit"}, {"feature", t}, {"left", true}}); NEAR(vol(s), 160 * PI - 8 * groove(4, 1.25, true), 0.3); noErrors(s);
        ok(s, {{"cmd", "feature.edit"}, {"feature", t}, {"length", "5"}}); { Vec3 lo, hi; bounds(s.wait()->bodies.at(b).shape, lo, hi); NEAR(hi.z, 10, 0.05); } const double half = vol(s); CHECK(half > 160 * PI - 4.2 * groove(4, 1.25, true) && half < 160 * PI - 3.4 * groove(4, 1.25, true)); noErrors(s);
        ok(s, {{"cmd", "feature.edit"}, {"feature", t}, {"reversed", true}}); NEAR(vol(s), half, 0.3); ok(s, {{"cmd", "feature.edit"}, {"feature", t}, {"length", ""}}); noErrors(s);
        ok(s, {{"cmd", "save"}, {"path", "th.vrcad"}}); { Session z; ok(z, {{"cmd", "load"}, {"path", "th.vrcad"}}); NEAR(vol(z), vol(s), 1e-6); noErrors(z); }
        ok(s, {{"cmd", "feature.edit"}, {"feature", t}, {"pitch", "9"}}); CHECK(error(s, t) == "The pitch is too large for this cylinder"); ok(s, {{"cmd", "feature.edit"}, {"feature", t}, {"pitch", "0.05"}}); CHECK(!error(s, t).empty());
    }
    {   // "Remove faces" on one face of a thread removes the full thread. A face beside the thread gives an error immediately.
        struct Case { const char *length, *gap; double left; };   // left: the volume after it. 0: the rod below the groove is thinner than before.
        for (auto& q : std::vector<Case>{{"", "0", 160 * PI}, {"5", "0", 160 * PI}, {"", "0.15", 0}}) {
            Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "4"}, {"height", "10"}})["feature"];
            ok(s, {{"cmd", "feature.add"}, {"type", "thread"}, {"body", b}, {"faces", {round(s, b, 4)}}, {"pitch", "1.25"}, {"length", q.length}, {"clearance", q.gap}}); noErrors(s); const double v = vol(s);
            TopTools_IndexedMapOfShape m; TopExp::MapShapes(s.wait()->bodies.at(b).shape, TopAbs_FACE, m); int side = 0, flat = 0;
            for (int i = 1; i <= m.Extent(); ++i) { const int k = faceSig(s.wait()->bodies.at(b).shape, i).kind; if (k == 14) side = i; if (k == 11) flat = i; }
            const auto t = std::chrono::steady_clock::now(); ok(s, {{"cmd", "feature.add"}, {"type", "remove_faces"}, {"body", b}, {"faces", {side}}}); noErrors(s);
            if (q.left > 0) NEAR(vol(s), q.left, 1e-3); else CHECK(vol(s) > v + 50);
            ok(s, {{"cmd", "undo"}}); s.wait(); const int f = ok(s, {{"cmd", "feature.add"}, {"type", "remove_faces"}, {"body", b}, {"faces", {flat}}})["feature"]; CHECK(error(s, f).find("touches a thread") != std::string::npos); NEAR(vol(s), v, 1e-3);
            CHECK(std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count() < 30);
        }
    }
    {   // A bolt: the thread does not cut the head.
        Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "8"}, {"height", "5"}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "4"}, {"height", "10"}, {"at", {0, 0, 5}}}); const double all = vol(s); NEAR(all, 480 * PI, 1e-3);
        ok(s, {{"cmd", "feature.add"}, {"type", "thread"}, {"body", b}, {"faces", {round(s, b, 4)}}, {"pitch", "1.25"}}); noErrors(s); const double v = vol(s); CHECK(v < all - 7 * groove(4, 1.25, true) && v > all - 8 * groove(4, 1.25, true)); CHECK(round(s, b, 8) != 0);
        auto r = s.wait(); double head = 0; { TopoDS_Shape cut = boolean(r->bodies.at(b).shape, makeBox(basePlane("XY"), 40, 40, 5), '&'); head = volume(cut); } NEAR(head, 320 * PI, 1e-4);
    }
    {   // An inner thread, through a plate. The hole gets larger.
        Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "10"}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "3.4"}, {"height", "10"}, {"op", "cut"}}); const double all = vol(s);
        int t = ok(s, {{"cmd", "feature.add"}, {"type", "thread"}, {"body", b}, {"faces", {round(s, b, 3.4)}}, {"pitch", "1.25"}})["feature"]; NEAR(vol(s), all - 8 * groove(3.4, 1.25, false), 0.3); noErrors(s);
        CHECK(!s.exec({{"cmd", "feature.add"}, {"type", "thread"}, {"body", b}, {"pitch", "1"}})["ok"].get<bool>());
        ok(s, {{"cmd", "feature.edit"}, {"feature", t}, {"faces", {faceAt(s, b, {0, 0, 1}, 10)}}}); CHECK(error(s, t) == "Select a cylinder or a round hole");
    }
}
static void nutsAndInserts() {   // Pockets for nuts, slots, and holes for heat-set inserts (#235)
    auto refuse = [](Session& s, const json& c, const char* text) { auto r = s.exec(c); CHECK(r["ok"] == false && r["error"].get<std::string>().find(text) != std::string::npos); };
    auto error = [](Session& s, int f, const char* text) { auto r = s.wait(); CHECK(r->errors.count(f) && r->errors.at(f).find(text) != std::string::npos); };
    auto plate = [](Session& s, json points) { const int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "40"}, {"y", "40"}, {"z", "10"}})["feature"]; const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}, {"offset", "10"}})["sketch"]; for (auto& p : points) ok(s, {{"cmd", "sketch.add"}, {"kind", "point"}, {"points", json::array({p})}}); ok(s, {{"cmd", "sketch.close"}}); return std::pair{b, k}; };
    auto hexagon = [](double w) { return std::sqrt(3.0) / 2 * w * w; }; auto disk = [](double d) { return M_PI * d * d / 4; };
    auto inside = [](Session& s, int b, double x, double y, double z) { BRepClass3d_SolidClassifier c(s.wait()->bodies.at(b).shape, gp_Pnt(x, y, z), 1e-6); return c.State() == TopAbs_IN; };
    auto last = [](Session& s) { return s.state()["features"].back(); };
    {
        Session s; auto [b, k] = plate(s, {{0, 0}, {12, 0}}); const int f = ok(s, {{"cmd", "feature.add"}, {"type", "hole"}, {"sketch", k}, {"screw", "M3"}, {"through", true}, {"nut", "end"}})["feature"]; noErrors(s);
        CHECK(about(vol(s, b), 16000 - 2 * (disk(3.4) * 7.6 + hexagon(5.9) * 2.4))); CHECK(!inside(s, b, 2.8, 0, 1)); CHECK(inside(s, b, 2.8, 0, 3)); CHECK(inside(s, b, 0, 3.2, 1));   // A corner is in the direction X.
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"nut_angle", "90"}}); CHECK(!inside(s, b, 0, 3.2, 1)); CHECK(inside(s, b, 3.2, 0, 1));
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"screw", "M4"}, {"nut_gap", "0"}}); noErrors(s); CHECK(about(vol(s, b), 16000 - 2 * (disk(4.5) * 6.8 + hexagon(7) * 3.2)));
        ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"z", "6"}}); noErrors(s); ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"z", "10"}});
        // The pocket is inside the plate, and a slot goes to the side Y.
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"nut_offset", "2"}, {"nut_slot", "20"}}); noErrors(s); CHECK(inside(s, b, 0, 3.8, 1) && !inside(s, b, 0, 19, 3) && !inside(s, b, 0, 3.8, 5) && inside(s, b, 0, 3.8, 5.3)); CHECK(!inside(s, b, 3.4, 15, 3) && inside(s, b, 3.6, 15, 3));
        const double r = 7 / std::sqrt(3.0); CHECK(about(vol(s, b), 16000 - 2 * (disk(4.5) * 6.8 + (20 * 7 + hexagon(7) / 2) * 3.2))); CHECK(r > 4);
        { ok(s, {{"cmd", "save"}, {"path", "nut.vrcad"}}); json j; std::ifstream("nut.vrcad") >> j; CHECK(j["version"] == 6); Session q; ok(q, {{"cmd", "load"}, {"path", "nut.vrcad"}}); noErrors(q); CHECK(about(vol(q, b), vol(s, b))); }
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"nut_offset", "9"}}); error(s, f, "does not fit");
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"nut_slot", ""}, {"nut_offset", ""}, {"nut", "start"}}); noErrors(s); CHECK(!inside(s, b, 0, 3.8, 9)); CHECK(inside(s, b, 0, 3.8, 1));
        refuse(s, {{"cmd", "feature.edit"}, {"feature", f}, {"head", "counterbore"}}, "not both");
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"nut", ""}}); noErrors(s); CHECK(about(vol(s, b), 16000 - 2 * disk(4.5) * 10)); for (const json all = last(s); auto& [n, x] : all.items()) CHECK(n.rfind("nut", 0) != 0);
        refuse(s, {{"cmd", "feature.edit"}, {"feature", f}, {"nut", "middle"}}, "start or at the end");
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"nut", "end"}, {"nut_width", "4"}, {"nut_gap", "0"}}); error(s, f, "larger than the hole");
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"nut_width", "9"}, {"nut_depth", "4"}, {"diameter", "5"}, {"length", "8"}, {"through", false}}); noErrors(s); CHECK(about(vol(s, b), 16000 - 2 * (disk(5) * 4 + hexagon(9) * 4)));
    }
    {   // Heat-set inserts
        Session s; auto [b, k] = plate(s, {{0, 0}}); refuse(s, {{"cmd", "feature.add"}, {"type", "hole"}, {"sketch", k}, {"diameter", "3"}, {"through", true}, {"nut", "end"}}, "missing");
        const int f = ok(s, {{"cmd", "feature.add"}, {"type", "hole"}, {"sketch", k}, {"screw", "M3"}, {"fit", "insert"}})["feature"]; noErrors(s); CHECK(about(vol(s, b), 16000 - disk(4) * 6.7));
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"insert", "short"}}); noErrors(s); CHECK(about(vol(s, b), 16000 - disk(4) * 4));
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"insert_diameter", "4.4"}, {"length", "5"}}); noErrors(s); CHECK(about(vol(s, b), 16000 - disk(4.4) * 5));
        refuse(s, {{"cmd", "feature.edit"}, {"feature", f}, {"screw", "M2"}}, "no short insert"); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"screw", "M5"}, {"insert", "long"}, {"insert_diameter", ""}, {"through", true}}); noErrors(s); CHECK(about(vol(s, b), 16000 - disk(6.4) * 10));
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"fit", "normal"}}); noErrors(s); CHECK(about(vol(s, b), 16000 - disk(5.5) * 10)); CHECK(!last(s).contains("insert"));
        auto z = ok(s, {{"cmd", "screw_sizes"}})["sizes"]; for (auto& q : z) { CHECK(q["nut"].get<double>() > q["coarse"].get<double>()); CHECK(q["insert_outside"].get<double>() > q["insert"].get<double>()); CHECK(q["insert_long"].get<double>() > q["insert_short"].get<double>()); }
    }
}
static void splitPins() {   // Pins between the two sides of a split (#301)
    {   // A rod with a thread. The test of the places needed 28 s beside the helix.
        Session s; const int a = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "11.4"}, {"height", "24.8"}, {"op", "new"}})["feature"]; s.wait(); ok(s, {{"cmd", "feature.add"}, {"type", "thread"}, {"body", a}, {"faces", {1}}, {"pitch", "2.34"}, {"clearance", "0.2"}, {"left", true}}); noErrors(s);
        const int k = ok(s, {{"cmd", "feature.add"}, {"type", "split"}, {"body", a}, {"plane", "XY"}, {"distance", "9.48"}})["feature"]; noErrors(s); auto all = [&] { double v = 0; for (auto& [id, b] : s.wait()->bodies) v += exactVolume(b.shape); return v; }; const double whole = all();
        const auto t = std::chrono::steady_clock::now(); ok(s, {{"cmd", "feature.add"}, {"type", "pins"}, {"split", k}, {"on", "back"}, {"pin_size", "3.59"}, {"pin_depth", "4"}, {"pin_gap", "0"}}); noErrors(s);
        CHECK(std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count() < 12); NEAR(all(), whole, 1e-4 * whole);   // The pins fill their holes.
    }
    {   // A solid with very many round faces gives its error immediately.
        std::vector<V2> at; for (int i = 0; i < 40; ++i) for (int k = 0; k < 40; ++k) at.push_back({i * 10.0 - 195, k * 10.0 - 195}); const TopoDS_Shape q = makeBox(gp_Ax3(), 400, 400, 20), c = boolean(q, holes(at, gp_Ax3(gp_Pnt(0, 0, 20), gp_Dir(0, 0, 1)), 3, 30, 0, 0, false), '-');
        const auto t = std::chrono::steady_clock::now(); std::string e; try { shell(c, {1}, 1); } catch (const KernelError& x) { e = x.text; } CHECK(e.find("too many curved") != std::string::npos); CHECK(std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count() < 12);
    }
    auto refuse = [](Session& s, const json& c, const char* text) { auto r = s.exec(c); CHECK(r["ok"] == false && r["error"].get<std::string>().find(text) != std::string::npos); };
    auto error = [](Session& s, int f, const char* text) { auto r = s.wait(); if (!r->errors.count(f) || r->errors.at(f).find(text) == std::string::npos) std::printf("  \"%s\", but: %s\n", text, r->errors.count(f) ? r->errors.at(f).c_str() : "no error"); CHECK(r->errors.count(f) && r->errors.at(f).find(text) != std::string::npos); };
    auto vol = [](Session& s, int b) { auto r = s.wait(); for (auto& [id, e] : r->errors) std::printf("  %d: %s\n", id, e.c_str()); CHECK(r->errors.empty() && r->bodies.count(b)); if (!r->bodies.count(b)) return 0.0; CHECK(BRepCheck_Analyzer(r->bodies.at(b).shape).IsValid()); return exactVolume(r->bodies.at(b).shape); };
    auto box = [](Session& s, const char* x, const char* y, const char* z) { return ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", x}, {"y", y}, {"z", z}, {"op", "new"}})["feature"].get<int>(); };
    auto gap = [](Session& s, int a, int b) { ok(s, {{"cmd", "fit.start"}, {"bodies", {a, b}}}); json r; for (int i = 0; i < 6000; ++i) { r = ok(s, {{"cmd", "fit.state"}}); if (!r["running"].get<bool>()) break; std::this_thread::sleep_for(std::chrono::milliseconds(5)); } return r["pairs"].empty(); };   // True if the solids do not overlap
    const double pi = std::acos(-1.0);
    {   // Round pins on the back side. All sizes are expressions.
        Session s; const int a = box(s, "40", "20", "20"), f = ok(s, {{"cmd", "feature.add"}, {"type", "split"}, {"body", a}, {"plane", "XY"}, {"distance", "10"}})["feature"]; ok(s, {{"cmd", "var.set"}, {"name", "pin"}, {"expr", "4"}});
        const int p = ok(s, {{"cmd", "feature.add"}, {"type", "pins"}, {"split", f}, {"places", {{-10, 0}, {10, 2}}}, {"pin_size", "pin"}, {"pin_depth", "pin + 2"}, {"pin_gap", "0.1"}})["feature"];
        NEAR(vol(s, a), 8000 + 2 * pi * 4 * 6, 1e-3); NEAR(vol(s, f), 8000 - 2 * pi * 2.1 * 2.1 * 6.1, 1e-3); CHECK(s.wait()->bodies.size() == 2); CHECK(gap(s, a, f));
        json i = ok(s, {{"cmd", "pins.info"}, {"feature", p}}); CHECK(i["split"] == f && i["places"].size() == 2 && i["origin"][2] == 10 && i["normal"][2] == 1); double area = 0; for (size_t k = 0; k + 5 < i["face"].size(); k += 6) { double q[6]; for (size_t n = 0; n < 6; ++n) q[n] = i["face"][k + n]; area += std::fabs((q[2] - q[0]) * (q[5] - q[1]) - (q[4] - q[0]) * (q[3] - q[1])) / 2; } NEAR(area, 800, 1e-3);
        ok(s, {{"cmd", "var.set"}, {"name", "pin"}, {"expr", "6"}}); NEAR(vol(s, a), 8000 + 2 * pi * 9 * 8, 1e-3);
        ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"on", "front"}}); NEAR(vol(s, f), 8000 + 2 * pi * 9 * 8, 1e-3); NEAR(vol(s, a), 8000 - 2 * pi * 3.1 * 3.1 * 8.1, 1e-3);
        ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"on", "loose"}, {"places", {{0, 0}}}}); NEAR(vol(s, p), pi * 9 * 16, 1e-3); NEAR(vol(s, f), 8000 - pi * 3.1 * 3.1 * 8.1, 1e-3); NEAR(vol(s, a), 8000 - pi * 3.1 * 3.1 * 8.1, 1e-3); CHECK(s.wait()->bodies.size() == 3); CHECK(gap(s, a, p) && gap(s, f, p));
        json j; ok(s, {{"cmd", "save"}, {"path", "pins.vrcad"}}); std::ifstream("pins.vrcad") >> j; CHECK(j["version"] == 9); { Session q; ok(q, {{"cmd", "load"}, {"path", "pins.vrcad"}}); NEAR(vol(q, p), pi * 9 * 16, 1e-3); }
        // A square pin. Then pins that come out of the solid, that are too near, or too deep.
        ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"on", "back"}, {"shape", "square"}, {"pin_angle", "30"}}); NEAR(vol(s, a), 8000 + 36 * 8, 1e-3); NEAR(vol(s, f), 8000 - 6.2 * 6.2 * 8.1, 1e-3);
        for (json at : {json{{18, 0}}, json{{30, 0}}, json{{0, 0}, {5, 0}}}) { ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"places", at}}); error(s, p, at.size() == 2 ? "too near" : "comes out"); CHECK(s.wait()->bodies.size() == 2); }
        ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"places", {{0, 0}}}, {"pin_depth", "9.95"}}); error(s, p, "comes out"); ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"pin_depth", "5"}});
        refuse(s, {{"cmd", "feature.edit"}, {"feature", p}, {"shape", "star"}}, "round, square"); refuse(s, {{"cmd", "feature.edit"}, {"feature", p}, {"on", "left"}}, "must be on"); refuse(s, {{"cmd", "feature.edit"}, {"feature", p}, {"places", json::array()}}, "one pin or more"); refuse(s, {{"cmd", "feature.edit"}, {"feature", p}, {"places", {{1}}}}, "place of a pin"); refuse(s, {{"cmd", "feature.add"}, {"type", "pins"}, {"split", a}}, "divided solid");
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"keep", "front"}}); error(s, p, "keeps the two sides"); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"keep", "both"}}); refuse(s, {{"cmd", "feature.delete"}, {"feature", f}}, "use it"); ok(s, {{"cmd", "feature.delete"}, {"feature", p}}); NEAR(vol(s, a), 8000, 1e-6);
    }
    {   // The pins move with the two sides, also if the sides moved before the pins.
        Session s; const int a = box(s, "40", "20", "20"), f = ok(s, {{"cmd", "feature.add"}, {"type", "split"}, {"body", a}, {"plane", "XY"}, {"distance", "10"}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", f}, {"dx", "70"}, {"ry", "180"}}); ok(s, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", a}, {"dz", "5"}});
        const int p = ok(s, {{"cmd", "feature.add"}, {"type", "pins"}, {"split", f}, {"places", {{-10, 3}}}})["feature"]; NEAR(vol(s, a), 8000 + pi * 6.25 * 5, 1e-3); NEAR(vol(s, f), 8000 - pi * 2.6 * 2.6 * 5.1, 1e-3); Vec3 lo, hi; exactBounds(s.wait()->bodies.at(a).shape, lo, hi); NEAR(hi.z, 20, 1e-4); exactBounds(s.wait()->bodies.at(f).shape, lo, hi); NEAR(hi.z - lo.z, 10, 1e-4);
        NEAR(ok(s, {{"cmd", "pins.info"}, {"feature", p}})["origin"][2].get<double>(), 15, 1e-9);
    }
    {   // Automatic places: inside the cut face with a wall around them. A wide part, a hollow part, and a part that is too small.
        Session s; const int a = box(s, "60", "40", "30"), f = ok(s, {{"cmd", "feature.add"}, {"type", "split"}, {"body", a}, {"plane", "YZ"}})["feature"], p = ok(s, {{"cmd", "feature.add"}, {"type", "pins"}, {"split", f}, {"places", "auto"}})["feature"]; vol(s, a);
        json at = ok(s, {{"cmd", "pins.info"}, {"feature", p}})["places"]; CHECK(at.size() >= 2 && at.size() <= 4); NEAR(vol(s, a), 36000 + (double)at.size() * pi * 6.25 * 5, 1e-3); ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"y", "14"}}); vol(s, a); CHECK(ok(s, {{"cmd", "pins.info"}, {"feature", p}})["places"] != at);
        ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"y", "7"}}); error(s, p, "no place"); ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"y", "40"}}); vol(s, a);
        Session q; const int b = ok(q, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "30"}, {"height", "40"}, {"op", "new"}})["feature"]; ok(q, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "24"}, {"height", "40"}, {"op", "cut"}, {"body", b}}); const int g = ok(q, {{"cmd", "feature.add"}, {"type", "split"}, {"body", b}, {"plane", "XY"}, {"distance", "20"}})["feature"], k = ok(q, {{"cmd", "feature.add"}, {"type", "pins"}, {"split", g}, {"places", "auto"}, {"pin_size", "3"}})["feature"];
        vol(q, b); at = ok(q, {{"cmd", "pins.info"}, {"feature", k}})["places"]; CHECK(at.size() == 4); for (auto& x : at) NEAR(std::hypot(x[0].get<double>(), x[1].get<double>()), 27, 0.5);
    }
    {   // A dovetail goes through the full solid. The wide end is in the other side, so the two sides can only slide.
        Session s; const int a = box(s, "40", "20", "20"), f = ok(s, {{"cmd", "feature.add"}, {"type", "split"}, {"body", a}, {"plane", "XY"}, {"distance", "10"}})["feature"], p = ok(s, {{"cmd", "feature.add"}, {"type", "pins"}, {"split", f}, {"shape", "dovetail"}, {"places", {{0, 0}}}, {"pin_size", "6"}})["feature"];
        const double t = std::tan(pi / 12), g = 0.1 / std::cos(pi / 12); NEAR(vol(s, a), 8000 + 40 * 5 * (6 + 5 * t), 1e-3); NEAR(vol(s, f), 8000 - 40 * 5.1 * (6 + 2 * g + 5.1 * t), 1e-3); CHECK(gap(s, a, f));
        ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"on", "loose"}, {"pin_angle", "90"}}); NEAR(vol(s, p), 2 * 20 * 5 * (6 + 5 * t), 1e-3); NEAR(vol(s, a), vol(s, f), 1e-3); CHECK(gap(s, a, p));
        ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"places", "auto"}}); vol(s, p); CHECK(ok(s, {{"cmd", "pins.info"}, {"feature", p}})["places"].size() == 2);
        ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"places", {{18, 0}}}}); error(s, p, "comes out"); ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"places", {{0, 0}}}, {"pin_gap", "2"}}); error(s, p, "does not hold"); ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"pin_gap", "0.1"}, {"pin_depth", "10"}}); error(s, p, "comes out");
    }
    {   // A split with the line of a sketch has no flat cut.
        Session s; const int a = box(s, "20", "20", "10"), k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{-5, 0}, {5, 0}}}}); ok(s, {{"cmd", "sketch.close"}}); const int f = ok(s, {{"cmd", "feature.add"}, {"type", "split"}, {"body", a}, {"sketch", k}})["feature"]; const int p = ok(s, {{"cmd", "feature.add"}, {"type", "pins"}, {"split", f}})["feature"]; error(s, p, "flat cut");
    }
}
static void nearThreads() {   // The search for the solid that touches a new feature needed minutes for two threads that are near each other, but do not touch.
    Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "4"}, {"height", "12"}})["feature"];
    auto round = [](Session& s, int b, double r) { auto q = s.wait(); for (int i = 1; i <= 20; ++i) try { EdgeSig e = faceSig(q->bodies.at(b).shape, i); if (e.kind == 12 && std::fabs(e.radius - r) < 1e-6) return i; } catch (const KernelError&) { break; } return 0; };
    ok(s, {{"cmd", "feature.add"}, {"type", "thread"}, {"body", b}, {"faces", {round(s, b, 4)}}, {"pitch", "1.25"}}); noErrors(s); const TopoDS_Shape one = s.wait()->bodies.at(b).shape;
    for (auto [x, y, z, yes] : {std::tuple{5.9, 5.9, 3.0, false}, {5.4, 5.4, 3.0, true}, {1.0, 1.0, 12.0, true}, {1.0, 1.0, 12.1, false}, {0.0, 0.0, 0.0, true}}) {
        gp_Trsf t; t.SetTranslation({x, y, z}); const auto start = std::chrono::steady_clock::now(); CHECK(touches(one, one.Moved(t)) == yes); CHECK(touches(one.Moved(t), one) == yes);
        CHECK(std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() < 20);
    }
}
static void crossedThreads() {   // A join of a right-hand and a left-hand thread at the same place gives an error quickly (#358). Before, it needed more than a minute.
    for (const char* type : {"bolt", "nut"}) {
        Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", type}, {"op", "new"}, {"diameter", "20"}, {"length", type[0] == 'b' ? "40" : "16"}, {"clearance", "0.2"}})["feature"];
        const auto start = std::chrono::steady_clock::now(); const int m = ok(s, {{"cmd", "feature.add"}, {"type", "mirror"}, {"body", b}, {"plane", "XZ"}})["feature"]; CHECK(s.wait()->errors.count(m)); CHECK(std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() < 10);
        ok(s, {{"cmd", "feature.edit"}, {"feature", m}, {"plane", "XY"}}); noErrors(s);   // The two threads touch only at the ends, or they are not at the same place.
    }
    // Two bolts with the same pitch: one turn higher, not a full turn higher, and turned. The result is a good solid, or an error.
    TopoDS_Shape a; { Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "bolt"}, {"op", "new"}, {"diameter", "8"}, {"length", "12"}})["feature"]; a = s.wait()->bodies.at(b).shape; }
    for (auto [up, turn, op] : {std::tuple{1.25, 0., '+'}, {3., 0., '-'}, {0., 90., '+'}, {0., 0., '+'}}) {
        gp_Trsf m, t; m.SetTranslation(gp_Vec(0, 0, up)); t.SetRotation(gp::OZ(), turn * PI / 180); std::string e; TopoDS_Shape r;
        try { r = boolean(a, a.Moved(m * t), op); } catch (const KernelError& q) { e = q.text; }
        CHECK(e.empty() ? BRepCheck_Analyzer(r).IsValid() : e == "The threads of the two solids do not fit together");
    }
}
// Replaces each value of a file with an incorrect value. The app must refuse the file, or open it and continue (issue 71).
// "Subtract" with a gap around the second solid
static void gaps() {
    auto refuse = [](Session& s, json c, const char* text) { json r = s.exec(c); CHECK(r["ok"] == false && r["error"].get<std::string>().find(text) != std::string::npos); };
    auto pairs = [](Session& s) { ok(s, {{"cmd", "fit.start"}, {"gap", 5}}); json r; for (int i = 0; i < 6000; ++i) { r = ok(s, {{"cmd", "fit.state"}}); if (!r["running"].get<bool>()) break; std::this_thread::sleep_for(std::chrono::milliseconds(5)); } return r["pairs"]; };
    auto two = [](Session& s, json tool) { const int a = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "40"}, {"y", "40"}, {"z", "20"}})["feature"]; tool["cmd"] = "feature.add"; tool["op"] = "new"; return std::pair<int, int>(a, ok(s, tool)["feature"]); };
    const double P = std::acos(-1.0);
    {   // A box in a box: the gap is the same on all sides, and the history can change it.
        Session s; auto [a, b] = two(s, {{"type", "box"}, {"x", "10"}, {"y", "10"}, {"z", "10"}, {"at", {0, 0, 5}}}); ok(s, {{"cmd", "var.set"}, {"name", "g"}, {"expr", "0.2"}});
        const int c = ok(s, {{"cmd", "feature.add"}, {"type", "boolean"}, {"op", "cut"}, {"body", a}, {"body2", b}, {"keep", true}, {"clearance", "g"}})["feature"]; noErrors(s); NEAR(vol(s, a), 32000 - 10.4 * 10.4 * 10.4, 1e-6); NEAR(vol(s, b), 1000, 1e-9);
        json q = pairs(s); CHECK(q.size() == 1 && q[0]["kind"] == "gap"); NEAR(q[0]["gap"].get<double>(), 0.2, 1e-6);
        ok(s, {{"cmd", "var.set"}, {"name", "g"}, {"expr", "0.5"}}); NEAR(vol(s, a), 32000 - 1331, 1e-6);
        ok(s, {{"cmd", "feature.edit"}, {"feature", c}, {"exit", "z"}}); noErrors(s); NEAR(vol(s, a), 32000 - 121 * 15.5, 1e-6); ok(s, {{"cmd", "feature.edit"}, {"feature", c}, {"exit", "-x"}}); NEAR(vol(s, a), 32000 - 121 * 25.5, 1e-6);
        ok(s, {{"cmd", "save"}, {"path", "gap.vrcad"}}); { std::ifstream f("gap.vrcad"); CHECK(json::parse(f)["version"] == 9); } Session z; ok(z, {{"cmd", "load"}, {"path", "gap.vrcad"}}); noErrors(z); NEAR(vol(z, a), 32000 - 121 * 25.5, 1e-6);
        ok(s, {{"cmd", "feature.edit"}, {"feature", c}, {"exit", ""}, {"clearance", "0"}}); NEAR(vol(s, a), 31000, 1e-6); ok(s, {{"cmd", "save"}, {"path", "gap.vrcad"}}); { std::ifstream f("gap.vrcad"); CHECK(json::parse(f)["version"].get<int>() < 7); }
        refuse(s, {{"cmd", "feature.edit"}, {"feature", c}, {"clearance", "-1"}}, "zero or more"); refuse(s, {{"cmd", "feature.edit"}, {"feature", c}, {"exit", "up"}}, "direction"); refuse(s, {{"cmd", "feature.edit"}, {"feature", c}, {"clearance", "1"}, {"op", "add"}}, "Only a cut");
    }
    {   // A cylinder in a hole, and a ball: the round sides let the direction out.
        Session s; auto [a, b] = two(s, {{"type", "cylinder"}, {"radius", "5"}, {"height", "30"}, {"at", {0, 0, -5}}}); ok(s, {{"cmd", "feature.add"}, {"type", "boolean"}, {"op", "cut"}, {"body", a}, {"body2", b}, {"keep", true}, {"clearance", "0.15"}}); noErrors(s); NEAR(vol(s, a), 32000 - P * 5.15 * 5.15 * 20, 1e-6);
        json q = pairs(s); CHECK(q.size() == 1 && q[0]["kind"] == "gap"); NEAR(q[0]["gap"].get<double>(), 0.15, 1e-6);
        Session t; auto [d, e] = two(t, {{"type", "sphere"}, {"radius", "6"}, {"at", {0, 0, 10}}}); ok(t, {{"cmd", "feature.add"}, {"type", "boolean"}, {"op", "cut"}, {"body", d}, {"body2", e}, {"clearance", "0.5"}, {"exit", "x"}}); noErrors(t); CHECK(t.wait()->bodies.size() == 1);
        NEAR(vol(t, d), 32000 - 2 * P / 3 * std::pow(6.5, 3) - P * 6.5 * 6.5 * 20, 1e-3);
    }
    {   // A mesh with many faces has a result with flat triangles.
        Session s; json pts = json::array(), sizes = json::array(), corners = json::array(); const int n = 40, m = 16; pts.push_back({0, 0, 2}); for (int i = 1; i < m; ++i) for (int k = 0; k < n; ++k) { const double u = P * i / m, v = 2 * P * k / n; pts.push_back({8 * std::sin(u) * std::cos(v), 8 * std::sin(u) * std::sin(v), 10 - 8 * std::cos(u)}); } pts.push_back({0, 0, 18});
        auto at = [&](int i, int k) { return i == 0 ? 0 : i == m ? (m - 1) * n + 1 : 1 + (i - 1) * n + k % n; };
        for (int i = 0; i < m; ++i) for (int k = 0; k < n; ++k) { json f = i == 0 ? json{at(0, 0), at(1, k + 1), at(1, k)} : i == m - 1 ? json{at(i, k), at(i, k + 1), at(m, 0)} : json{at(i, k), at(i, k + 1), at(i + 1, k + 1), at(i + 1, k)}; sizes.push_back(f.size()); for (auto& x : f) corners.push_back(x); }
        auto [a, b] = two(s, {{"type", "mesh"}, {"mesh", {{"points", pts}, {"sizes", sizes}, {"corners", corners}}}}); noErrors(s); const double v = vol(s, b); ok(s, {{"cmd", "feature.add"}, {"type", "boolean"}, {"op", "cut"}, {"body", a}, {"body2", b}, {"keep", true}, {"clearance", "0.5"}}); noErrors(s);
        CHECK(32000 - vol(s, a) > v + 4 * P * 64 * 0.49 && 32000 - vol(s, a) < v + 4 * P * 64 * 0.6); json q = pairs(s); CHECK(q.size() == 1 && q[0]["kind"] == "gap" && q[0]["gap"].get<double>() > 0.499 && q[0]["gap"].get<double>() < 0.53);
        const int id = s.state()["features"].back()["id"]; ok(s, {{"cmd", "feature.edit"}, {"feature", id}, {"exit", "z"}}); noErrors(s); CHECK(std::fabs(32000 - vol(s, a) - (2 * P / 3 * 614.125 + P * 72.25 * 10)) < 60);
    }
}
static void bolts() {   // A thread with a gap, a bolt and a nut
    auto error = [](Session& s, int f) { auto r = s.wait(); auto it = r->errors.find(f); return it == r->errors.end() ? std::string() : it->second; };
    auto fit = [](Session& s, double gap) { s.wait(); ok(s, {{"cmd", "fit.start"}, {"gap", gap}}); json r; for (int i = 0; i < 12000; ++i) { r = ok(s, {{"cmd", "fit.state"}}); if (!r["running"].get<bool>()) break; std::this_thread::sleep_for(std::chrono::milliseconds(5)); } return r["pairs"]; };
    const double w = std::sqrt(3) / 2;
    struct Case { const char *d, *g; double pitch, head, nut; bool left; };
    for (const Case& c : {Case{"6", "0.2", 1, 4, 5.2, true}, Case{"12", "0.3", 1.75, 7.8, 10.2, false}, Case{"3", "0.1", 0.5, 2, 2.4, false}}) {
        Session s; const double P = c.pitch, d = atof(c.d), g = atof(c.g) / 2; const std::string half = std::string(c.g) + "/2";
        const int b = ok(s, {{"cmd", "feature.add"}, {"type", "bolt"}, {"op", "new"}, {"diameter", c.d}, {"length", std::to_string(2.6 * c.nut)}, {"clearance", half}, {"left", c.left}})["feature"]; noErrors(s);
        // The position of the nut on the thread: its thread is in the middle of the groove of the bolt.
        const double tilt = std::tan(PI / 6), a = 7 * P / 16 + g / std::cos(PI / 6), t = g > 0 ? std::max(g, (a - 0.47 * P) / tilt) - 0.04 * P : 0, low = c.head + a - (g > 0 ? t : 0) * tilt, cone = P * 5 / 8 * w + g, z = low + std::round(0.8 * c.nut / P) * P - cone + 0.6 * P;
        const int n = ok(s, {{"cmd", "feature.add"}, {"type", "nut"}, {"op", "new"}, {"diameter", c.d}, {"clearance", half}, {"left", c.left}, {"at", {0, 0, z}}})["feature"]; noErrors(s);
        { auto r = s.wait(); for (int i : {b, n}) { CHECK(BRepCheck_Analyzer(r->bodies.at(i).shape).IsValid()); Vec3 l, h; bounds(r->bodies.at(i).shape, l, h); NEAR(h.z - l.z, i == b ? c.head + 2.6 * c.nut : c.nut, 0.2); } }
        json q = fit(s, 2 * g + 0.05); CHECK(q.size() == 1 && q[0]["kind"] == "gap"); if (q.size()) NEAR(q[0]["gap"].get<double>(), 2 * g, 0.01);
        if (g > 0) { ok(s, {{"cmd", "feature.edit"}, {"feature", n}, {"at", {0, 0, z + P / 2}}}); q = fit(s, 0); CHECK(q.size() == 1 && q[0]["kind"] == "overlap"); }   // Not in its correct position
        (void)d;
    }
    {   // Options, history, errors, files
        Session s; ok(s, {{"cmd", "var.set"}, {"name", "g"}, {"expr", "0.1"}}); const int b = ok(s, {{"cmd", "feature.add"}, {"type", "bolt"}, {"op", "new"}, {"diameter", "8"}, {"length", "20"}, {"clearance", "g"}})["feature"]; const double v = vol(s); noErrors(s);
        CHECK(s.state()["features"][0]["usual"] == json({{"pitch", 1.25}, {"width", 13.0}, {"height", 5.3}}));
        ok(s, {{"cmd", "var.set"}, {"name", "g"}, {"expr", "0.2"}}); CHECK(vol(s) < v - 20); noErrors(s); ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"clearance", "0"}}); const double plain = vol(s); CHECK(plain > v + 20);
        ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"head", "round"}}); NEAR(vol(s) - plain, 5.3 * 169 * (PI / 4 - w), 1e-3); ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"chamfer", false}}); NEAR(vol(s) - plain, 5.3 * 169 * (PI / 4 - w) + 2.4, 0.5); noErrors(s);
        ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"width", "20"}, {"height", "3"}, {"pitch", "1"}}); noErrors(s); Vec3 l, h; bounds(s.wait()->bodies.at(b).shape, l, h); NEAR(h.z, 23, 0.05); NEAR(h.x, 10, 0.05);
        ok(s, {{"cmd", "save"}, {"path", "bolt.vrcad"}}); { std::ifstream in("bolt.vrcad", std::ios::binary); Session z; ok(z, {{"cmd", "load"}, {"path", "bolt.vrcad"}}); NEAR(vol(z), vol(s), 1e-6); }
        ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"pitch", "6"}}); CHECK(error(s, b) == "The pitch is too large for this diameter"); ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"pitch", ""}, {"clearance", "0.9"}}); CHECK(error(s, b) == "The gap is too large for this pitch");
        ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"clearance", "0"}, {"width", "7"}}); CHECK(error(s, b) == "The head must be wider than the thread"); CHECK(s.exec({{"cmd", "feature.edit"}, {"feature", b}, {"clearance", "-1"}})["ok"] == false); CHECK(s.exec({{"cmd", "feature.edit"}, {"feature", b}, {"head", "star"}})["ok"] == false);
    }
    {   // "Thread" on a cylinder and in a hole
        Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "4"}, {"height", "20"}})["feature"]; s.wait(); int face = 0; for (int i = 1; i <= 3; ++i) if (faceSig(s.wait()->bodies.at(b).shape, i).kind == 12) face = i;
        const int t = ok(s, {{"cmd", "feature.add"}, {"type", "thread"}, {"body", b}, {"faces", {face}}, {"pitch", "1.25"}, {"length", "10"}})["feature"]; const double v = vol(s);
        ok(s, {{"cmd", "feature.edit"}, {"feature", t}, {"clearance", "0.1"}}); noErrors(s); const double area = 2 * PI * 4 * 10; CHECK(vol(s) < v - 0.1 * area && vol(s) > v - 0.22 * area);   // The sides of the thread make the surface larger than the cylinder.
        ok(s, {{"cmd", "feature.edit"}, {"feature", t}, {"clearance", "0"}}); NEAR(vol(s), v, 1e-6); noErrors(s);
    }
}
static void lidScrewsTest() {   // A lid with screws (#321)
    auto good = [](Session& s, int b) { auto r = s.wait(); for (auto& e : r->errors) std::printf("  %d: %s\n", e.first, e.second.c_str()); CHECK(r->errors.empty() && r->bodies.count(b)); if (!r->bodies.count(b)) return 0.0; CHECK(BRepCheck_Analyzer(r->bodies.at(b).shape).IsValid()); return volume(r->bodies.at(b).shape); };
    auto error = [](Session& s, int f, const char* text) { auto r = s.wait(); const std::string e = r->errors.count(f) ? r->errors.at(f) : "no error"; if (e.find(text) == std::string::npos) std::printf("  %s: %s\n", text, e.c_str()); CHECK(e.find(text) != std::string::npos); };
    auto top = [](Session& s, int b) { auto q = s.wait()->bodies.at(b).shape; TopTools_IndexedMapOfShape m; TopExp::MapShapes(q, TopAbs_FACE, m); int out = 0; double best = -1e300; for (int i = 1; i <= m.Extent(); ++i) if (auto f = faceInfo(q, i); f.planar && f.normal.z > 0.99 && f.origin.z > best) best = f.origin.z, out = i; return out; };
    auto in = [](Session& s, int b, double x, double y, double z) { BRepClass3d_SolidClassifier c(s.wait()->bodies.at(b).shape); c.Perform(gp_Pnt(x, y, z), 1e-7); return c.State() == TopAbs_IN; };
    auto edit = [](Session& s, int f, json c) { c["cmd"] = "feature.edit"; c["feature"] = f; ok(s, c); }; auto feature = [](Session& s, int f) { const json st = s.state(); for (auto& x : st["features"]) if (x["id"] == f) return json(x); return json(); };
    const double open = 60 * 40 * 20 - 56 * 36 * 18;
    for (const char* fit : {"thread", "insert", "nut"}) {   // An open box of 60 x 40 x 20 mm with a wall of 2 mm
        Session s; ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "60"}}); const int a = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "w"}, {"y", "40"}, {"z", "20"}, {"op", "new"}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "shell"}, {"body", a}, {"faces", {top(s, a)}}, {"thickness", "2"}});
        const int f = ok(s, {{"cmd", "feature.add"}, {"type", "lid"}, {"body", a}, {"plane_body", a}, {"plane_face", top(s, a)}, {"kind", "screws"}, {"screw", "M3"}, {"post_fit", fit}})["feature"]; CHECK(good(s, a) > open && good(s, f) > 3000);
        const json now = feature(s, f); CHECK(now["screws"] == 4); const double post = now["usual"]["post"], deep = now["usual"]["post_depth"]; const json info = ok(s, {{"cmd", "pins.info"}, {"feature", f}}); CHECK(info["places"].size() == 4 && info["normal"][2].get<double>() > 0.999); NEAR(info["origin"][2].get<double>(), 20, 1e-6);
        for (auto& p : info["places"]) {   // A post with a hole in each corner, and a hole of 3.4 mm in the lid
            const double x = p[0], y = p[1], r = post / 2 - 0.1; NEAR(std::fabs(x), 28 - 0.4 * post, 0.02); NEAR(std::fabs(y), 18 - 0.4 * post, 0.02); const double ix = x > 0 ? -1 : 1;
            CHECK(!in(s, a, x, y, 19.9) && !in(s, a, x, y, 20 - deep + 0.1) && in(s, a, x, y, 20 - deep - 0.1)); CHECK(in(s, a, x + ix * r, y, 19.9) && in(s, a, x + ix * r, y, 2.5)); CHECK(!in(s, f, x, y, 21) && !in(s, f, x + 1.6, y, 21) && in(s, f, x + 1.8, y, 21)); CHECK(!in(s, f, x + ix * (post / 2 + 0.1), y, 19));
        }
        { auto r = s.wait(); CHECK(!overlaps(r->bodies.at(a).shape, r->bodies.at(f).shape)); }
        ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "80"}}); good(s, a); { const json q = ok(s, {{"cmd", "pins.info"}, {"feature", f}}); NEAR(std::fabs(q["places"][0][0].get<double>()), 38 - 0.4 * post, 0.02); }   // The posts stay in the corners.
        if (std::string(fit) == "nut") { const json q = ok(s, {{"cmd", "pins.info"}, {"feature", f}})["places"][0]; const double x = q[0], y = q[1], l = std::hypot(x, y); CHECK(!in(s, a, x - x / l * (post / 2 - 0.2), y - y / l * (post / 2 - 0.2), 20 - 3.5) && in(s, a, x - x / l * (post / 2 - 0.2), y - y / l * (post / 2 - 0.2), 20 - 1)); continue; }
        if (std::string(fit) == "insert") continue;
        // The user moves, adds and removes the posts. The places stay after a change of the box, and move with it.
        edit(s, f, {{"places", {{10.0, 0.0}, {-20.0, 5.0}}}}); good(s, a); CHECK(feature(s, f)["screws"] == 2 && !in(s, f, 10, 0, 21) && in(s, a, 12, 0, 10)); ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "70"}}); good(s, f); CHECK(!in(s, f, 10, 0, 21));
        for (auto [x, y, t] : {std::tuple{33.5, 0.0, "not in the opening"}, {10.5, 0.0, "too near to each other"}}) { edit(s, f, {{"places", {{10.0, 0.0}, {x, y}}}}); error(s, f, t); CHECK(ok(s, {{"cmd", "pins.info"}, {"feature", f}})["face"].size() > 0); }
        const double touch = 33 - post / 2; edit(s, f, {{"places", {{touch, 0.0}, {-touch, 0.0}}}}); good(s, a); good(s, f);   // A post that only touches the wall
        edit(s, f, {{"places", "auto"}, {"head", "counterbore"}}); error(s, f, "too thin for the head"); edit(s, f, {{"thickness", "5"}}); good(s, f); { const json p = ok(s, {{"cmd", "pins.info"}, {"feature", f}})["places"][0]; CHECK(!in(s, f, p[0].get<double>() + 3, p[1], 24) && in(s, f, p[0].get<double>() + 3, p[1], 21)); }
        edit(s, f, {{"thickness", "2"}, {"head", "countersink"}}); good(s, f); { const json p = ok(s, {{"cmd", "pins.info"}, {"feature", f}})["places"][0]; CHECK(!in(s, f, p[0].get<double>() + 3, p[1], 21.9) && in(s, f, p[0].get<double>() + 3, p[1], 21)); }
        edit(s, f, {{"post", "10"}, {"post_depth", "w / 10"}}); good(s, a); CHECK(feature(s, f)["usual"]["post"] == 10.0 && feature(s, f)["usual"]["post_depth"] == 7.0); CHECK(s.exec({{"cmd", "feature.edit"}, {"feature", f}, {"post", "3"}})["ok"] == false); CHECK(s.exec({{"cmd", "feature.edit"}, {"feature", f}, {"screw", "M7"}})["ok"] == false); CHECK(s.exec({{"cmd", "feature.edit"}, {"feature", f}, {"places", json::array()}})["ok"] == false);
        edit(s, f, {{"post_depth", "19"}}); error(s, f, "too low"); edit(s, f, {{"post_depth", ""}, {"post", ""}, {"screw", "M4"}}); error(s, f, "too thin for the head"); edit(s, f, {{"thickness", "3"}}); good(s, a); good(s, f); CHECK(feature(s, f)["usual"]["post_depth"] == 12.0);
        json j; ok(s, {{"cmd", "save"}, {"path", "screws.vrcad"}}); std::ifstream("screws.vrcad") >> j; CHECK(j["version"] == 10); { Session q; ok(q, {{"cmd", "load"}, {"path", "screws.vrcad"}}); NEAR(good(q, a), good(s, a), 1e-3); NEAR(good(q, f), good(s, f), 1e-3); } std::remove("screws.vrcad");
        ok(s, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", a}, {"dx", "100"}}); good(s, a); NEAR(ok(s, {{"cmd", "pins.info"}, {"feature", f}})["origin"][0].get<double>(), 100, 1e-6); ok(s, {{"cmd", "undo"}});
        edit(s, f, {{"kind", "edge"}}); NEAR(good(s, a), 70 * 40 * 20 - 66 * 36 * 18, 1e-6); CHECK(!feature(s, f).contains("screw") && !feature(s, f).contains("usual"));
    }
    {   // A closed solid, cut at 8 mm: the lid is hollow and also gets posts
        Session s; const int a = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "60"}, {"y", "40"}, {"z", "30"}, {"op", "new"}})["feature"];
        ok(s, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", a}, {"dx", "50"}, {"rz", "30"}}); const int f = ok(s, {{"cmd", "feature.add"}, {"type", "lid"}, {"body", a}, {"plane_body", a}, {"plane_face", top(s, a)}, {"kind", "screws"}, {"distance", "8"}})["feature"];
        for (const char* h : {"none", "countersink", "counterbore"}) { edit(s, f, {{"head", h}}); good(s, a); good(s, f); }
        const json i = ok(s, {{"cmd", "pins.info"}, {"feature", f}}); CHECK(i["places"].size() == 4); for (auto& p : i["places"]) { NEAR(std::fabs(p[0].get<double>()), 28 - 0.4 * 5.7, 0.02); gp_Pnt q(i["origin"][0], i["origin"][1], i["origin"][2]); auto v = [&](const char* k) { return gp_Vec(i[k][0], i[k][1], i[k][2]); }; q.Translate(v("x") * p[0].get<double>() + v("y") * p[1].get<double>()); CHECK(!in(s, f, q.X(), q.Y(), 23) && !in(s, f, q.X(), q.Y(), 29.9)); gp_Pnt e = q.Translated(v("x") * 2.4); CHECK(in(s, f, e.X(), e.Y(), 23) && !in(s, f, e.X(), e.Y(), 25)); }
        { auto r = s.wait(); CHECK(!overlaps(r->bodies.at(a).shape, r->bodies.at(f).shape)); }
    }
    {   // A round box
        Session s; const int a = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "30"}, {"height", "25"}, {"op", "new"}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "shell"}, {"body", a}, {"faces", {top(s, a)}}, {"thickness", "2"}});
        const int f = ok(s, {{"cmd", "feature.add"}, {"type", "lid"}, {"body", a}, {"plane_body", a}, {"plane_face", top(s, a)}, {"kind", "screws"}, {"post_fit", "insert"}})["feature"]; good(s, a); good(s, f); CHECK(feature(s, f)["screws"] == 4);
    }
}
static void screwPostTest() {   // Posts for screws (#440)
    const double pi = std::acos(-1.0); auto good = [](Session& s, int b) { auto r = s.wait(); for (auto& e : r->errors) std::printf("  %d: %s\n", e.first, e.second.c_str()); CHECK(r->errors.empty() && r->bodies.count(b)); if (!r->bodies.count(b)) return 0.0; CHECK(BRepCheck_Analyzer(r->bodies.at(b).shape).IsValid()); return exactVolume(r->bodies.at(b).shape); };
    auto error = [](Session& s, int f, const char* text) { auto r = s.wait(); const std::string e = r->errors.count(f) ? r->errors.at(f) : "no error"; if (e.find(text) == std::string::npos) std::printf("  %s: %s\n", text, e.c_str()); CHECK(e.find(text) != std::string::npos); };
    auto edit = [](Session& s, int f, json c) { c["cmd"] = "feature.edit"; c["feature"] = f; return s.exec(c); }; auto feature = [](Session& s, int f) { s.wait(); const json st = s.state(); for (auto& x : st["features"]) if (x["id"] == f) return json(x); return json(); };
    auto in = [](Session& s, int b, double x, double y, double z) { BRepClass3d_SolidClassifier c(s.wait()->bodies.at(b).shape); c.Perform(gp_Pnt(x, y, z), 1e-7); return c.State() == TopAbs_IN; };
    auto face = [](Session& s, int b, Vec3 n) { auto q = s.wait()->bodies.at(b).shape; TopTools_IndexedMapOfShape m; TopExp::MapShapes(q, TopAbs_FACE, m); int out = 0; double best = -1e300; for (int i = 1; i <= m.Extent(); ++i) if (auto f = faceInfo(q, i); f.planar) { const double a = f.normal.x * n.x + f.normal.y * n.y + f.normal.z * n.z, h = f.origin.x * n.x + f.origin.y * n.y + f.origin.z * n.z; if (a > 0.99 && h > best) { best = h; out = i; } } return out; };
    auto points = [&](Session& s, int b, Vec3 n, std::vector<V2> at) { const int k = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", face(s, b, n)}})["sketch"]; for (V2 p : at) ok(s, {{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {{p.x, p.y}}}}); ok(s, {{"cmd", "sketch.close"}}); return k; };
    auto cyl = [&](double d, double h) { return pi * d * d / 4 * h; };
    {   // A plate of 60 x 40 x 3 mm with four posts
        Session s; const int a = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "60"}, {"y", "40"}, {"z", "3"}, {"op", "new"}})["feature"]; const double plate = good(s, a);
        const int k = points(s, a, {0, 0, 1}, {{-25, -15}, {25, -15}, {25, 15}, {-25, 15}}), f = ok(s, {{"cmd", "feature.add"}, {"type", "screw_post"}, {"sketch", k}, {"height", "8"}})["feature"];
        json q = feature(s, f); CHECK(q["screw"] == "M3" && q["body"] == a); double post = q["usual"]["post"], hole = 2.5; CHECK(q["usual"]["post_depth"] == 8.0);   // 3 * 3 mm is more than the post.
        NEAR(good(s, a), plate + 4 * (cyl(post, 8) - cyl(hole, 8)), 1e-6); CHECK(s.wait()->bodies.size() == 1);
        edit(s, f, {{"height", "20"}}); NEAR(good(s, a), plate + 4 * (cyl(post, 20) - cyl(hole, 9)), 1e-6); CHECK(!in(s, a, 25, 15, 3 + 11.1) && in(s, a, 25, 15, 3 + 10.9));
        edit(s, f, {{"foot", "2"}}); const double r = post / 2, cone = pi * 2 / 3 * (r * r + r * (r + 2) + (r + 2) * (r + 2)); NEAR(good(s, a), plate + 4 * (cyl(post, 18) + cone - cyl(hole, 9)), 1e-6); CHECK(in(s, a, 25 - r - 1.8, 15, 3.1) && !in(s, a, 25 - r - 1.8, 15, 3.3));
        edit(s, f, {{"foot", "20"}}); good(s, a); edit(s, f, {{"foot", "0"}}); CHECK(!feature(s, f).contains("foot"));
        edit(s, f, {{"post_depth", "22"}}); NEAR(good(s, a), plate + 4 * (cyl(post, 20) - cyl(hole, 22)), 1e-6); edit(s, f, {{"post_depth", ""}});   // The hole goes into the plate.
        edit(s, f, {{"post_fit", "insert"}, {"screw", "M3"}}); q = feature(s, f); good(s, a); CHECK(q["usual"]["post"].get<double>() > post); const double deep = q["usual"]["post_depth"]; CHECK(deep > 5);
        edit(s, f, {{"height", std::to_string(deep - 0.5)}}); CHECK(feature(s, f)["usual"]["post_depth"].get<double>() < deep); good(s, a); CHECK(!edit(s, f, {{"height", "2"}})["ok"]);   // A low post gets a short insert.
        edit(s, f, {{"post_fit", "nut"}, {"height", "10"}}); good(s, a);   // Each slot is open to the middle of the plate.
        const double x = 25, y = 15, l = std::hypot(x, y), t = (feature(s, f)["usual"]["post"].get<double>() / 2 - 0.3) / l; CHECK(!in(s, a, x - x * t, y - y * t, 13 - 2.4 - 1) && in(s, a, x + x * t, y + y * t, 13 - 2.4 - 1)); edit(s, f, {{"nut_angle", "180"}}); good(s, a); CHECK(in(s, a, x - x * t, y - y * t, 13 - 2.4 - 1) && !in(s, a, x + x * t, y + y * t, 13 - 2.4 - 1));
        edit(s, f, {{"post_fit", "thread"}, {"nut_angle", ""}, {"height", "8"}}); NEAR(good(s, a), plate + 4 * (cyl(post, 8) - cyl(hole, 8)), 1e-6);
        for (json c : {json{{"height", "0"}}, json{{"height", "2"}}, json{{"foot", "-1"}}, json{{"foot", "9"}}, json{{"screw", "M7"}}, json{{"post_fit", "glue"}}, json{{"post", "2"}}, json{{"op", "cut"}}}) CHECK(!edit(s, f, c)["ok"]); good(s, a);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"post", "60"}}); error(s, f, "too near"); ok(s, {{"cmd", "undo"}});
        json j; ok(s, {{"cmd", "save"}, {"path", "posts.vrcad"}}); std::ifstream("posts.vrcad") >> j; CHECK(j["version"] == 13); { Session z; ok(z, {{"cmd", "load"}, {"path", "posts.vrcad"}}); NEAR(good(z, a), good(s, a), 1e-6); }
        // A mirror copies the posts and their holes.
        ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"x", "180"}}); good(s, a); const double wide = good(s, a); ok(s, {{"cmd", "feature.add"}, {"type", "linear"}, {"source", f}, {"axis", "X"}, {"count", "2"}, {"step", "60"}}); NEAR(good(s, a), wide + 4 * (cyl(post, 8) - cyl(hole, 8)), 1e-6);
    }
    {   // Inside a box, near its walls: the hole stays open, also in the wall. A post that only touches a wall gives a correct solid.
        for (double d : {0.5, 1.5, 3.1, 3.0, 2.5}) { Session s; const int a = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "60"}, {"y", "40"}, {"z", "30"}, {"op", "new"}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "shell"}, {"body", a}, {"faces", {face(s, a, {0, 0, 1})}}, {"thickness", "2"}}); good(s, a);
            auto q = s.wait()->bodies.at(a).shape; int floor = 0; for (int i = 1; i < 12 && !floor; ++i) if (auto f = faceInfo(q, i); f.planar && f.normal.z > 0.99 && f.origin.z < 20) floor = i; const int k = ok(s, {{"cmd", "sketch.begin"}, {"body", a}, {"face", floor}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {{28 - d, 0}}}}); ok(s, {{"cmd", "sketch.close"}});
            const int f = ok(s, {{"cmd", "feature.add"}, {"type", "screw_post"}, {"sketch", k}, {"height", "10"}, {"post", "6.2"}})["feature"]; good(s, a); for (double x : {-1.0, 0.0, 1.0}) CHECK(!in(s, a, 28 - d + x, 0, 11)); CHECK(feature(s, f)["error"] == "");
            TopTools_IndexedDataMapOfShapeListOfShape e; TopExp::MapShapesAndAncestors(s.wait()->bodies.at(a).shape, TopAbs_EDGE, TopAbs_FACE, e); for (int i = 1; i <= e.Extent(); ++i) CHECK(e(i).Extent() <= 2); }
    }
    {   // Without a solid, the posts are a new one. The sketch on a base plane, and the other side of it
        Session s; const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {{5, 7}}}}); ok(s, {{"cmd", "sketch.close"}});
        const int f = ok(s, {{"cmd", "feature.add"}, {"type", "screw_post"}, {"sketch", k}, {"height", "12"}, {"screw", "M4"}})["feature"]; const double v = good(s, f); CHECK(in(s, f, 5 + 2.5, 7, 6)); edit(s, f, {{"reversed", true}}); NEAR(good(s, f), v, 1e-6); CHECK(in(s, f, 5 + 2.5, 7, -6));
    }
}
static void lidClipsTest() {   // A lid with clips (#429)
    auto good = [](Session& s, int b) { auto r = s.wait(); for (auto& e : r->errors) std::printf("  %d: %s\n", e.first, e.second.c_str()); CHECK(r->errors.empty() && r->bodies.count(b)); if (!r->bodies.count(b)) return 0.0; CHECK(BRepCheck_Analyzer(r->bodies.at(b).shape).IsValid()); return exactVolume(r->bodies.at(b).shape); };
    auto error = [](Session& s, int f, const char* text) { auto r = s.wait(); const std::string e = r->errors.count(f) ? r->errors.at(f) : "no error"; if (e.find(text) == std::string::npos) std::printf("  %s: %s\n", text, e.c_str()); CHECK(e.find(text) != std::string::npos); };
    auto up = [](Session& s, int b, Vec3 n) { auto q = s.wait()->bodies.at(b).shape; TopTools_IndexedMapOfShape m; TopExp::MapShapes(q, TopAbs_FACE, m); int out = 0; double best = -1e300; for (int i = 1; i <= m.Extent(); ++i) if (auto f = faceInfo(q, i); f.planar && f.normal.x * n.x + f.normal.y * n.y + f.normal.z * n.z > 0.9999) if (const double h = f.origin.x * n.x + f.origin.y * n.y + f.origin.z * n.z; h > best) best = h, out = i; return out; };
    auto in = [](Session& s, int b, double x, double y, double z) { BRepClass3d_SolidClassifier c(s.wait()->bodies.at(b).shape); c.Perform(gp_Pnt(x, y, z), 1e-7); return c.State() == TopAbs_IN; };
    auto edit = [](Session& s, int f, json c) { c["cmd"] = "feature.edit"; c["feature"] = f; ok(s, c); }; auto feature = [](Session& s, int f) { s.wait(); const json st = s.state(); for (auto& x : st["features"]) if (x["id"] == f) return json(x); return json(); };
    // The closed lid touches nothing. A lid that goes up by 0.05 mm is free, because the hooks have a play of half the gap. At 0.5 mm, the hooks hold it.
    auto holds = [](Session& s, int box, int lid, gp_Dir n) { auto r = s.wait(); const TopoDS_Shape a = r->bodies.at(box).shape, b = r->bodies.at(lid).shape; auto at = [&](double d) { gp_Trsf t; t.SetTranslation(gp_Vec(n) * d); return overlaps(a, BRepBuilderAPI_Transform(b, t, true).Shape()); }; CHECK(!overlaps(a, b)); CHECK(!at(0.05)); CHECK(at(0.5)); };
    auto boxOf = [&](Session& s, const char* x, const char* y, const char* z, const char* wall) { const int a = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", x}, {"y", y}, {"z", z}, {"op", "new"}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "shell"}, {"body", a}, {"faces", {up(s, a, {0, 0, 1})}}, {"thickness", wall}}); return a; };
    auto lid = [&](Session& s, int a, Vec3 n, json more = json::object()) { json c = {{"cmd", "feature.add"}, {"type", "lid"}, {"body", a}, {"plane_body", a}, {"plane_face", up(s, a, n)}, {"kind", "clips"}}; c.update(more); return (int)ok(s, c)["feature"]; };
    {   // 60 x 40 x 30 mm, wall 2 mm
        Session s; ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "60"}}); const int a = boxOf(s, "w", "40", "30", "2"); const double open = good(s, a); const int f = lid(s, a, {0, 0, 1}); json q = feature(s, f); CHECK(q["clips"] == 2 && q["usual"]["clip_length"] == 12.0);
        // Hook 0.6 + 0.2, lead-in 1.2, flat part 0.4. The arm bends over 12 - 2.4 mm.
        NEAR(q["bend"].get<double>(), 150 * 1.5 * 0.6 / (9.6 * 9.6), 1e-9); const double tall = 9.6 + 0.1 - (12 - 1.2 * 0.25 + 0.2); NEAR(good(s, a), open - 2 * 8.4 * 2 * -tall, 1e-6);
        const double edge = (55.6 * 35.6 - 52.6 * 32.6) * 4 - 2 * 10 * 1.5 * 4, arm = 1.5 * 12 + 0.8 * (1.2 / 2 + 0.4 + 0.8 / 2); NEAR(good(s, f), 60 * 40 * 2 + edge + 2 * 8 * arm, 1e-6); holds(s, a, f, {0, 0, 1});
        const json i = ok(s, {{"cmd", "pins.info"}, {"feature", f}}); CHECK(i["places"].size() == 2); for (auto& p : i["places"]) { NEAR(p[0].get<double>(), 0, 1e-6); NEAR(std::fabs(p[1].get<double>()), 18, 1e-6); }
        edit(s, f, {{"clip_hidden", true}}); CHECK(in(s, a, 0, 19.5, 20 - 0.5) && !in(s, a, 0, 18.5, 20 - 0.5)); good(s, a); holds(s, a, f, {0, 0, 1}); edit(s, f, {{"clip_hook", "1.5"}}); error(s, f, "too thin for a hidden"); edit(s, f, {{"clip_hidden", false}, {"clip_hook", "0.6"}}); CHECK(!in(s, a, 0, 19.5, 20 - 0.5)); CHECK(!feature(s, f).contains("clip_hidden"));
        ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "170"}}); good(s, a); CHECK(feature(s, f)["clips"] == 6); holds(s, a, f, {0, 0, 1}); ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "60"}});
        edit(s, f, {{"places", {{25.0, 3.0}, {-25.0, 3.0}, {1.0, 15.0}}}}); good(s, f); holds(s, a, f, {0, 0, 1}); { const json p = ok(s, {{"cmd", "pins.info"}, {"feature", f}})["places"]; CHECK(p.size() == 3 && feature(s, f)["clips"] == 3); NEAR(p[0][0].get<double>(), 28, 1e-6); NEAR(p[0][1].get<double>(), 3, 1e-6); NEAR(p[2][1].get<double>(), 18, 1e-6); }   // Each clip goes to the nearest wall.
        edit(s, f, {{"places", {{0.0, 18.0}, {4.0, 18.0}}}}); error(s, f, "Two clips"); CHECK(ok(s, {{"cmd", "pins.info"}, {"feature", f}})["places"][1][0] == 4.0); edit(s, f, {{"places", "auto"}}); good(s, f);
        edit(s, f, {{"clip_length", "29"}}); error(s, f, "too low"); edit(s, f, {{"clip_length", "4"}}); error(s, f, "too short"); edit(s, f, {{"clip_length", ""}}); edit(s, f, {{"clip_hook", "2.5"}}); error(s, f, "too thin for the hook"); edit(s, f, {{"clip_hook", "0.6"}, {"lip_gap", "0"}}); good(s, f); { auto r = s.wait(); CHECK(!overlaps(r->bodies.at(a).shape, r->bodies.at(f).shape)); } edit(s, f, {{"lip_gap", "0.2"}});
        for (const char* k : {"clip_width", "clip_length", "clip_thickness"}) CHECK(s.exec({{"cmd", "feature.edit"}, {"feature", f}, {k, "0"}})["ok"] == false); CHECK(s.exec({{"cmd", "feature.edit"}, {"feature", f}, {"places", json::array()}})["ok"] == false);
        json j; ok(s, {{"cmd", "save"}, {"path", "clips.vrcad"}}); std::ifstream("clips.vrcad") >> j; CHECK(j["version"] == 12); { Session z; ok(z, {{"cmd", "load"}, {"path", "clips.vrcad"}}); NEAR(good(z, a), good(s, a), 1e-6); NEAR(good(z, f), good(s, f), 1e-6); } std::remove("clips.vrcad");
        edit(s, f, {{"places", {{0.0, 18.0}}}}); edit(s, f, {{"kind", "screws"}}); good(s, f); q = feature(s, f); CHECK(q["screws"] == 4 && !q.contains("clip_width") && !q.contains("bend")); edit(s, f, {{"kind", "clips"}}); CHECK(feature(s, f)["clips"] == 2 && !feature(s, f).contains("screw")); edit(s, f, {{"kind", "edge"}}); NEAR(good(s, a), open, 1e-6); CHECK(!feature(s, f).contains("clip_width") && !feature(s, f).contains("places"));
    }
    {   // A closed solid that is turned. The lid is hollow too.
        Session s; const int a = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "60"}, {"y", "40"}, {"z", "40"}, {"op", "new"}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", a}, {"dx", "50"}, {"rx", "30"}, {"rz", "20"}}); const double k = PI / 180; const gp_Vec n = gp_Vec(0, -std::sin(30 * k), std::cos(30 * k)).Rotated(gp_Ax1(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1)), 20 * k);
        const int f = lid(s, a, {n.X(), n.Y(), n.Z()}, {{"distance", "10"}}); good(s, a); good(s, f); CHECK(feature(s, f)["clips"] == 2); holds(s, a, f, gp_Dir(n)); ok(s, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", a}, {"dx", "30"}}); good(s, a);
    }
    {   // Five sides: no opposite walls, thus one clip at each wall
        Session s; const int k = profile(s, "XY", {{"kind", "polygon"}, {"points", {{0, 0}, {25, 0}}}, {"sides", 5}}); const int a = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "25"}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "shell"}, {"body", a}, {"faces", {up(s, a, {0, 0, 1})}}, {"thickness", "2"}});
        const int f = lid(s, a, {0, 0, 1}); good(s, a); good(s, f); CHECK(feature(s, f)["clips"] == 5); holds(s, a, f, {0, 0, 1});
    }
    {   // A hole in the wall: the two clips at this place move. The hole is 12 mm wide, so a clip of 8 mm with 1 mm beside it goes 11.2 to 12.2 mm from the middle.
        Session s; const int a = boxOf(s, "60", "40", "30", "2"); ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"op", "cut"}, {"body", a}, {"x", "12"}, {"y", "6"}, {"z", "5"}, {"at", {0, -19, 18}}}); good(s, a); const int f = lid(s, a, {0, 0, 1}); good(s, f); good(s, a); holds(s, a, f, {0, 0, 1}); CHECK(feature(s, f)["clips"] == 2 && feature(s, f)["usual"]["clip_length"] == 12.0);
        for (auto& p : ok(s, {{"cmd", "pins.info"}, {"feature", f}})["places"]) { const double x = std::fabs(p[0].get<double>()); CHECK(x > 11.1 && x < 12.3); }
        edit(s, f, {{"places", {{0.0, -18.0}}}}); error(s, f, "not flat"); edit(s, f, {{"places", "auto"}}); good(s, f);   // A place from the user does not move.
    }
    {   // A slot along the full wall: the clips become shorter.
        Session s; const int a = boxOf(s, "60", "40", "30", "2"); ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"op", "cut"}, {"body", a}, {"x", "50"}, {"y", "6"}, {"z", "5"}, {"at", {0, -19, 17}}}); good(s, a); const int f = lid(s, a, {0, 0, 1}); good(s, f); good(s, a); holds(s, a, f, {0, 0, 1});
        const double l = feature(s, f)["usual"]["clip_length"].get<double>(); CHECK(l > 5 && l < 8); edit(s, f, {{"clip_length", "12"}}); error(s, f, "not flat");
    }
    {   // No straight wall, a low box, and a post that is in the way of an arm
        Session s; const int a = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "20"}, {"height", "30"}, {"op", "new"}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "shell"}, {"body", a}, {"faces", {up(s, a, {0, 0, 1})}}, {"thickness", "2"}}); error(s, lid(s, a, {0, 0, 1}), "straight wall");
        Session t; const int b = boxOf(t, "60", "40", "10", "2"), g = lid(t, b, {0, 0, 1}); good(t, g); NEAR(feature(t, g)["usual"]["clip_length"].get<double>(), 7.7, 0.01); CHECK(feature(t, g)["bend"].get<double>() > 4); edit(t, b, {{"z", "6"}}); error(t, g, "too low");
        Session u; const int c = boxOf(u, "60", "40", "30", "2"); ok(u, {{"cmd", "feature.add"}, {"type", "box"}, {"op", "add"}, {"body", c}, {"x", "4"}, {"y", "4"}, {"z", "26"}, {"at", {0, 16.5, 0}}}); good(u, c); const int h = lid(u, c, {0, 0, 1}, {{"clip_length", "10"}}); good(u, h); good(u, c); holds(u, c, h, {0, 0, 1}); edit(u, h, {{"places", {{0.0, 18.0}}}}); error(u, h, "hits the box");
    }
}
static void lidTest() {   // A lid for a box (#303)
    auto vol = [](Session& s, int b) { auto r = s.wait(); for (auto& e : r->errors) std::printf("  %d: %s\n", e.first, e.second.c_str()); CHECK(r->errors.empty() && r->bodies.count(b)); if (!r->bodies.count(b)) return 0.0; CHECK(BRepCheck_Analyzer(r->bodies.at(b).shape).IsValid()); return volume(r->bodies.at(b).shape); };
    auto error = [](Session& s, int f, const char* text) { auto r = s.wait(); const std::string e = r->errors.count(f) ? r->errors.at(f) : "no error"; if (e.find(text) == std::string::npos) std::printf("  %s: %s\n", text, e.c_str()); CHECK(e.find(text) != std::string::npos); };
    auto top = [](Session& s, int b) { auto q = s.wait()->bodies.at(b).shape; TopTools_IndexedMapOfShape m; TopExp::MapShapes(q, TopAbs_FACE, m); int out = 0; double best = -1e300; for (int i = 1; i <= m.Extent(); ++i) if (auto f = faceInfo(q, i); f.planar && f.normal.z > 0.99 && f.origin.z > best) best = f.origin.z, out = i; return out; };
    auto box = [](Session& s, const char* x) { return ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", x}, {"y", "40"}, {"z", "20"}, {"op", "new"}})["feature"].get<int>(); };
    auto lid = [&](Session& s, int b, json more) { more.update({{"cmd", "feature.add"}, {"type", "lid"}, {"body", b}, {"plane_body", b}, {"plane_face", top(s, b)}}); return ok(s, more)["feature"].get<int>(); };
    const double open = 60 * 40 * 20 - 56 * 36 * 18, edge = (55.6 * 35.6 - 52.6 * 32.6) * 4;
    {   // An open box: a plate with an edge. All sizes are formulas, and the lid follows the box.
        Session s; ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "60"}}); ok(s, {{"cmd", "var.set"}, {"name", "gap"}, {"expr", "0.2"}}); const int a = box(s, "w"); s.wait(); ok(s, {{"cmd", "solid.set"}, {"body", a}, {"color", "#ff0000"}});
        ok(s, {{"cmd", "feature.add"}, {"type", "shell"}, {"body", a}, {"faces", {top(s, a)}}, {"thickness", "2"}}); NEAR(vol(s, a), open, 1e-6);
        const int f = lid(s, a, {{"lip_gap", "gap"}}); NEAR(vol(s, a), open, 1e-6); NEAR(vol(s, f), 4800 + edge, 1e-6); CHECK(s.state()["solids"][std::to_string(f)]["color"] == "#ff0000");
        Vec3 lo, hi; exactBounds(s.wait()->bodies.at(f).shape, lo, hi); NEAR(lo.z, 16, 1e-5); NEAR(hi.z, 22, 1e-5);
        auto h = ok(s, {{"cmd", "feature.handle"}, {"feature", f}}); CHECK(h["field"] == "thickness"); NEAR(h["value"].get<double>(), 2, 1e-9); NEAR(h["origin"][2].get<double>(), 22, 1e-6); NEAR(h["direction"][2].get<double>(), 1, 1e-9);
        ok(s, {{"cmd", "var.set"}, {"name", "gap"}, {"expr", "0.3"}}); NEAR(vol(s, f), 4800 + (55.4 * 35.4 - 52.4 * 32.4) * 4, 1e-6); ok(s, {{"cmd", "var.set"}, {"name", "gap"}, {"expr", "0.2"}});
        ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "80"}}); NEAR(vol(s, f), 80 * 40 * 2 + (75.6 * 35.6 - 72.6 * 32.6) * 4, 1e-6); ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "60"}});
        // The snap: a ridge on the edge and a groove in the wall. Each has the same distance from the other everywhere.
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"kind", "snap"}}); const double groove = 2 * (184 * 0.18 + 4 * 0.072), ridge = 2 * (182.4 * 0.18 + 4 * 0.072);
        NEAR(vol(s, a), open - groove, 1e-3); NEAR(vol(s, f), 4800 + edge + ridge, 1e-3);
        { auto r = s.wait(); gp_Trsf up; up.SetTranslation(gp_Vec(0, 0, 1)); CHECK(!overlaps(r->bodies.at(a).shape, r->bodies.at(f).shape)); CHECK(overlaps(r->bodies.at(a).shape, r->bodies.at(f).shape.Moved(TopLoc_Location(up)))); }   // The ridge holds the lid.
        json j; ok(s, {{"cmd", "save"}, {"path", "lid.vrcad"}}); std::ifstream("lid.vrcad") >> j; CHECK(j["version"] == 9); { Session q; ok(q, {{"cmd", "load"}, {"path", "lid.vrcad"}}); NEAR(vol(q, a), open - groove, 1e-3); NEAR(vol(q, f), 4800 + edge + ridge, 1e-3); }
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"snap", "1.7"}, {"lip", "10"}}); error(s, f, "too thin"); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"snap", "0.4"}, {"lip", "1"}}); error(s, f, "too low"); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"kind", "edge"}, {"lip", "4"}}); NEAR(vol(s, a), open, 1e-6);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"lip", "19"}}); error(s, f, "hits the box"); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"lip", "4"}, {"lip_width", "30"}}); error(s, f, "too small"); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"lip_width", "1.5"}});
        CHECK(s.exec({{"cmd", "feature.edit"}, {"feature", f}, {"kind", "glue"}})["ok"] == false); CHECK(s.exec({{"cmd", "feature.add"}, {"type", "lid"}, {"body", a}})["ok"] == false); NEAR(vol(s, f), 4800 + edge, 1e-6);
        ok(s, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", f}, {"dz", "30"}}); NEAR(vol(s, f), 4800 + edge, 1e-6); NEAR(vol(s, a), open, 1e-6);
    }
    {   // A closed solid: a cut at a quarter of the height, and then the two parts become hollow. A shelf holds the edge.
        Session s; const int a = box(s, "60"), f = lid(s, a, json::object()); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"distance", "5"}});
        const double shelf = (56 * 36 - 52.6 * 32.6) * 1.5; NEAR(vol(s, a), 60 * 40 * 15 - 56 * 36 * 13, 1e-6); NEAR(vol(s, f), 60 * 40 * 5 - 56 * 36 * 3 + edge + shelf, 1e-6);
        auto h = ok(s, {{"cmd", "feature.handle"}, {"feature", f}}); CHECK(h["field"] == "distance"); NEAR(h["value"].get<double>(), 5, 1e-9); NEAR(h["origin"][2].get<double>(), 15, 1e-6); NEAR(h["direction"][2].get<double>(), -1, 1e-9);
        CHECK(ok(s, {{"cmd", "face_info"}, {"body", f}, {"face", top(s, f)}})["feature"] == a);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"kind", "snap"}}); vol(s, a); vol(s, f); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"distance", "25"}}); error(s, f, "does not cut"); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"distance", "1"}}); CHECK(s.wait()->errors.count(f));
    }
    {   // A solid that is hollow already keeps its walls. Then an outline with an ellipse.
        Session s; const int a = box(s, "60"); ok(s, {{"cmd", "feature.add"}, {"type", "shell"}, {"body", a}, {"faces", {top(s, a)}}, {"thickness", "3"}}); s.wait(); int down = 0; { auto q = s.wait()->bodies.at(a).shape; TopTools_IndexedMapOfShape m; TopExp::MapShapes(q, TopAbs_FACE, m); for (int i = 1; i <= m.Extent(); ++i) if (auto f = faceInfo(q, i); f.planar && f.normal.z < -0.99) down = i; }
        const int f = ok(s, {{"cmd", "feature.add"}, {"type", "lid"}, {"body", a}, {"plane_body", a}, {"plane_face", down}})["feature"]; ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"distance", "7"}});
        NEAR(vol(s, a), (60 * 40 - 54 * 34) * 13, 1e-6); NEAR(vol(s, f), 60 * 40 * 7 - 54 * 34 * 4 + (53.6 * 33.6 - 50.6 * 30.6) * 4 + (54 * 34 - 50.6 * 30.6) * 1.5, 1e-6);
        { const json st = s.state(); for (auto& x : st["features"]) if (x["id"] == f) CHECK(x["lip"] == "4" && x["lip_gap"] == "0.2" && x["thickness"] == "2" && !x.contains("snap")); }
        for (const char* kind : {"snap"}) {   // Slow: some seconds
            Session t; const int k = ok(t, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; ok(t, {{"cmd", "sketch.add"}, {"kind", "ellipse"}, {"points", {{0, 0}, {30, 0}, {0, 18}}}}); ok(t, {{"cmd", "sketch.close"}}); const int b = ok(t, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "20"}, {"op", "new"}})["feature"]; t.wait();
            const int g = lid(t, b, {{"kind", kind}, {"distance", "6"}}); const double all = vol(t, b) + vol(t, g); CHECK(all > 6000 && all < 18000);
        }
    }
    for (const char* kind : {"edge", "snap"}) {   // Round vertical edges and a round top, and then a cylinder
        Session s; const int a = box(s, "60"); std::vector<int> e; { auto q = s.wait()->bodies.at(a).shape; for (int i = 1; i <= 12; ++i) if (std::fabs(edgeSig(q, i).dir.z) > 0.9) e.push_back(i); } CHECK(e.size() == 4);
        ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", a}, {"edges", e}, {"radius", "6"}}); s.wait(); const int f = lid(s, a, {{"distance", "8"}, {"kind", kind}});
        const double pi = std::acos(-1.0), c = 4 - pi; auto area = [&](double d) { return (60 + 2 * d) * (40 + 2 * d) - c * (6 + d) * (6 + d); }; const double lip = (area(-2.2) - area(-3.7)) * 4, shelf = (area(-2) - area(-3.7)) * 1.5;
        if (std::string(kind) == "edge") { NEAR(vol(s, a), area(0) * 12 - area(-2) * 10, 1e-3); NEAR(vol(s, f), area(0) * 8 - area(-2) * 6 + lip + shelf, 1e-3); } else { CHECK(vol(s, a) < area(0) * 12 - area(-2) * 10 - 30); CHECK(vol(s, f) > area(0) * 8 - area(-2) * 6 + lip + shelf + 30); }
        Session t; const int b = ok(t, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "20"}, {"height", "30"}, {"op", "new"}})["feature"]; ok(t, {{"cmd", "feature.add"}, {"type", "shell"}, {"body", b}, {"faces", {top(t, b)}}, {"thickness", "2"}}); t.wait(); const int g = lid(t, b, {{"kind", kind}});
        if (std::string(kind) == "edge") NEAR(vol(t, g), pi * (400 * 2 + (17.8 * 17.8 - 16.3 * 16.3) * 4), 1e-3); else vol(t, g);
    }
}
static void jointsTest() {   // Solids that move on a hinge or a slide. The model does not change.
    Session s; auto add = [&](json c) { c["cmd"] = "feature.add"; c["op"] = "new"; return ok(s, c)["feature"].get<int>(); };
    auto face = [&](int b, auto test) { for (int f = 1; f <= 20; ++f) { json i = s.exec({{"cmd", "face_info"}, {"body", b}, {"face", f}}); if (i["ok"] == true && test(i)) return f; } return 0; };
    auto top = [](const json& i) { return i["planar"] == true && i["normal"][2].get<double>() > 0.9; }; auto round = [](const json& i) { return i["planar"] == false; };
    const int base = add({{"type", "box"}, {"x", "40"}, {"y", "40"}, {"z", "10"}, {"at", {0, 0, 0}}}), pin = add({{"type", "cylinder"}, {"radius", "5"}, {"height", "20"}, {"at", {0, 0, 10}}}), wall = add({{"type", "box"}, {"x", "4"}, {"y", "4"}, {"z", "10"}, {"at", {30, 0, 10}}}), arm = add({{"type", "box"}, {"x", "30"}, {"y", "4"}, {"z", "4"}, {"at", {0, 20, 15}}}); noErrors(s);
    const int side = face(pin, round); CHECK(side > 0); json x = ok(s, {{"cmd", "joint.axis"}, {"on", pin}, {"face", side}}); CHECK(about(std::fabs(x["dir"][2].get<double>()), 1) && about(x["at"][0], 0));
    const int j = ok(s, {{"cmd", "joint.set"}, {"kind", "hinge"}, {"body", arm}, {"to", pin}, {"on", pin}, {"face", side}, {"angle", {-200, 110}}})["joint"]; CHECK(s.state()["undo_name"] == "Joint" && s.state()["joints"].size() == 1 && s.state()["joints"][0]["gone"] == false); const double d = s.state()["joints"][0]["dir"][2];
    const std::string J = std::to_string(j), A = std::to_string(arm); json m = ok(s, {{"cmd", "joint.move"}, {"joint", j}, {"angle", 90 * d}}); CHECK(about(m["values"][J][0], 90 * d)); auto t = m["poses"][A]; CHECK(about(t[0], 0) && about(t[1], -1) && about(t[4], 1));   // 90 degrees about Z
    m = ok(s, {{"cmd", "joint.move"}, {"joint", j}, {"angle", 500}}); CHECK(about(m["values"][J][0], 110)); m = ok(s, {{"cmd", "joint.move"}, {"joint", j}, {"angle", 0}}); CHECK(m["poses"].empty());
    // A solid on the moving solid goes with it, and a closed chain is not possible.
    const int lid = add({{"type", "box"}, {"x", "4"}, {"y", "4"}, {"z", "4"}, {"at", {0, 20, 19}}}); noErrors(s); const int k = ok(s, {{"cmd", "joint.set"}, {"kind", "slide"}, {"body", lid}, {"to", arm}, {"on", arm}, {"face", face(arm, top)}, {"distance", {0, 8}}})["joint"]; const std::string K = std::to_string(k), L = std::to_string(lid);
    m = ok(s, {{"cmd", "joint.move"}, {"joint", k}, {"distance", 20}, {"values", {{J, {90 * d, 0}}}}}); CHECK(about(m["values"][K][1], 8)); t = m["poses"][L]; CHECK(about(t[0], 0) && about(t[1], -1) && about(t[11], 8));
    err(s, {{"cmd", "joint.set"}, {"kind", "hinge"}, {"body", pin}, {"to", lid}, {"on", pin}, {"face", side}}); err(s, {{"cmd", "joint.set"}, {"kind", "hinge"}, {"body", arm}, {"to", base}, {"on", pin}, {"face", side}}); err(s, {{"cmd", "joint.set"}, {"kind", "hinge"}, {"body", base}, {"to", base}, {"on", pin}, {"face", side}});
    err(s, {{"cmd", "joint.set"}, {"joint", j}, {"angle", {10, 20}}}); err(s, {{"cmd", "joint.set"}, {"joint", j}, {"kind", "ball"}}); err(s, {{"cmd", "joint.set"}, {"joint", 999}, {"kind", "hinge"}}); err(s, {{"cmd", "joint.set"}, {"joint", j}, {"gear", k}}); CHECK(s.state()["joints"].size() == 2);
    // The red parts. The arm goes into the wall at X = 30 only after it turns.
    auto touch = [&](json c) { c["cmd"] = "joint.move"; c["touch"] = true; const int was = ok(s, {{"cmd", "touch.state"}})["serial"]; ok(s, c); json q; for (int i = 0; i < 2000; ++i) { q = ok(s, {{"cmd", "touch.state"}}); if (q["serial"] != was && q["running"] == false) break; std::this_thread::sleep_for(std::chrono::milliseconds(2)); } return q; };
    ok(s, {{"cmd", "joint.delete"}, {"joint", k}}); CHECK(touch({{"joint", j}, {"angle", 0}})["pairs"].empty()); CHECK(touch({{"joint", j}, {"angle", 45 * d}})["pairs"].empty());
    ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "50"}}); ok(s, {{"cmd", "feature.edit"}, {"feature", arm}, {"x", "w"}}); noErrors(s); CHECK(s.state()["joints"][0]["gone"] == false); CHECK(touch({{"joint", j}, {"angle", -90 * d}})["pairs"].empty()); CHECK(touch({{"joint", j}, {"angle", -39 * d}})["pairs"] == json({{wall, arm}}));
    { auto near = s.touchTriangles(); CHECK(!near.empty()); std::printf("  red: %d triangles\n", (int)near.size() / 9); for (size_t i = 0; i < near.size(); i += 3) CHECK(near[i] > 27.4 && near[i] < 32.6 && near[i + 2] > 14.4 && near[i + 2] < 19.6); } ok(s, {{"cmd", "touch.stop"}}); CHECK(s.touchTriangles().empty());
    {   // Two boxes with a known overlap, and a pin in its hole
        Mesh b = tessellate(BRepPrimAPI_MakeBox(gp_Pnt(0, 0, 0), 10., 10., 10.).Shape(), 0.1); auto p = std::make_shared<const Mesh>(b); std::atomic<bool> stop{false}; gp_Trsf u; u.SetTranslation(gp_Vec(8, 0.5, 0.5)); TouchResult r; touchOf({1, p, {}}, {2, p, u}, r, stop); CHECK(r.pairs.size() == 1); float lo = 1e9, hi = -1e9; for (size_t i = 0; i < r.tri.size(); i += 3) { lo = std::min(lo, r.tri[i]); hi = std::max(hi, r.tri[i]); } CHECK(lo > 7.1 && lo < 8.01 && hi > 9.99 && hi < 10.9);
        for (double x : {10., 9.97, 12.}) { TouchResult e; u.SetTranslation(gp_Vec(x, 0, 0)); touchOf({1, p, {}}, {2, p, u}, e, stop); CHECK(e.pairs.empty()); }
        auto small = std::make_shared<const Mesh>(tessellate(BRepPrimAPI_MakeBox(gp_Pnt(4, 4, 4), 2., 2., 2.).Shape(), 0.1)); TouchResult in; touchOf({1, p, {}}, {2, small, {}}, in, stop); CHECK(in.pairs.size() == 1);
        const TopoDS_Shape hole = BRepAlgoAPI_Cut(BRepPrimAPI_MakeBox(gp_Pnt(-10, -10, 0), 20., 20., 10.).Shape(), BRepPrimAPI_MakeCylinder(5, 10).Shape()).Shape(); auto h = std::make_shared<const Mesh>(tessellate(hole, 0.05)), c = std::make_shared<const Mesh>(tessellate(BRepPrimAPI_MakeCylinder(5, 10).Shape(), 0.05));
        for (double a : {0.1, 0.35, 1.3}) { TouchResult e; u = gp_Trsf(); u.SetRotation(gp_Ax1(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1)), a); touchOf({1, h, {}}, {2, c, u}, e, stop); CHECK(e.pairs.empty()); }
    }
    // The file, Undo, and the axis after a change
    ok(s, {{"cmd", "save"}, {"path", "joint.vrcad"}}); { Session z; ok(z, {{"cmd", "load"}, {"path", "joint.vrcad"}}); z.wait(); CHECK(z.state()["joints"] == s.state()["joints"]); }
    { const json f = json::parse(fileText("joint.vrcad")); for (int i = 0; i < 5; ++i) { json e = f; if (i == 0) e["joints"] = 3; if (i == 1) e["joints"][0]["kind"] = "x"; if (i == 2) e["joints"][0].erase("sig"); if (i == 3) e["joints"][0]["id"] = base; if (i == 4) e["joints"][0]["angle"] = {5}; std::ofstream("joint.vrcad") << e.dump(); Session z; err(z, {{"cmd", "load"}, {"path", "joint.vrcad"}}); } } std::remove("joint.vrcad");
    ok(s, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", pin}, {"dx", "7"}}); noErrors(s); CHECK(about(s.state()["joints"][0]["at"][0], 7)); ok(s, {{"cmd", "undo"}}); s.wait(); CHECK(about(s.state()["joints"][0]["at"][0], 0)); ok(s, {{"cmd", "joint.delete"}, {"joint", j}}); CHECK(s.state()["joints"].empty()); ok(s, {{"cmd", "undo"}}); CHECK(s.state()["joints"].size() == 1); err(s, {{"cmd", "joint.delete"}, {"joint", 999}});
    {   // A new joint must not remove the joints of solids that are not there at this time
        Session q; auto box = [&](double x) { return ok(q, {{"cmd", "feature.add"}, {"type", "box"}, {"op", "new"}, {"x", "10"}, {"y", "10"}, {"z", "10"}, {"at", {x, 0, 0}}})["feature"].get<int>(); }; const int a = box(0), b = box(50), c = box(100); noErrors(q);
        auto slide = [&](int body) { ok(q, {{"cmd", "joint.set"}, {"kind", "slide"}, {"body", body}, {"on", body}, {"face", 1}}); }; slide(c); ok(q, {{"cmd", "history.marker"}, {"feature", a}}); q.wait(); CHECK(q.state()["joints"].empty()); slide(a); ok(q, {{"cmd", "history.marker"}, {"feature", 0}}); q.wait(); CHECK(q.state()["joints"].size() == 2);
        { const json l = q.state()["joints"]; json j; auto version = [&] { ok(q, {{"cmd", "save"}, {"path", "slides.vrcad"}}); std::ifstream("slides.vrcad") >> j; return j["version"].get<int>(); }; CHECK(version() < 15); ok(q, {{"cmd", "joint.set"}, {"joint", l[0]["id"]}, {"gear", l[1]["id"]}, {"ratio", 2}}); CHECK(version() == 15); }   // An old app cannot connect slides.
        ok(q, {{"cmd", "feature.suppress"}, {"feature", c}, {"on", true}}); q.wait(); slide(b); ok(q, {{"cmd", "feature.suppress"}, {"feature", c}, {"on", false}}); q.wait(); CHECK(q.state()["joints"].size() == 3);
        ok(q, {{"cmd", "feature.delete"}, {"feature", c}}); q.wait(); ok(q, {{"cmd", "joint.delete"}, {"joint", q.state()["joints"][0]["id"]}}); slide(a); CHECK(q.state()["joints"].size() == 2);
    }
    {   // Two gears with 20 and 40 teeth
        Session g; auto gear = [&](const char* n, double x) { return ok(g, {{"cmd", "feature.add"}, {"type", "gear"}, {"module", "1"}, {"teeth", n}, {"height", "5"}, {"bore", "4"}, {"op", "new"}, {"at", {x, 0, 0}}})["feature"].get<int>(); }; const int a = gear("20", 0), b = gear("40", 30); noErrors(g);
        auto hinge = [&](int body) { for (int f = 1; f < 400; ++f) { json i = g.exec({{"cmd", "face_info"}, {"body", body}, {"face", f}}); if (i["ok"] != true) break; if (i["planar"] == true && i["normal"][2].get<double>() > 0.9) return ok(g, {{"cmd", "joint.set"}, {"kind", "hinge"}, {"body", body}, {"on", body}, {"face", f}})["joint"].get<int>(); } return 0; };
        const int p = hinge(a), w = hinge(b); CHECK(p && w); ok(g, {{"cmd", "joint.set"}, {"joint", p}, {"gear", w}}); auto v = [&](json c) { c["cmd"] = "joint.move"; return ok(g, c)["values"]; }; json n = v({{"joint", p}, {"angle", 90}}); CHECK(about(n[std::to_string(w)][0], -45)); n = v({{"joint", w}, {"angle", 10}}); CHECK(about(n[std::to_string(p)][0], -20));
        ok(g, {{"cmd", "joint.set"}, {"joint", w}, {"angle", {-30, 30}}}); n = v({{"joint", p}, {"angle", 90}}); CHECK(about(n[std::to_string(p)][0], 60)); err(g, {{"cmd", "joint.set"}, {"joint", w}, {"gear", p}}); ok(g, {{"cmd", "feature.edit"}, {"feature", a}, {"teeth", "10"}}); noErrors(g); n = v({{"joint", p}, {"angle", 40}}); CHECK(about(n[std::to_string(w)][0], -10)); ok(g, {{"cmd", "joint.delete"}, {"joint", w}}); CHECK(!g.state()["joints"][0].contains("gear"));
    }
}
static void screws() {   // Issue 13
    Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "40"}, {"y", "40"}, {"z", "10"}})["feature"], top = faceAt(s, b, {0, 0, 1}, 10);
    int k = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", top}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {{5, 0}}}});
    auto cut = [](double d, double h) { return PI * d * d / 4 * h; };
    auto sizes = ok(s, {{"cmd", "screw_sizes"}})["sizes"]; CHECK(sizes.size() == 8); double last = 0;
    for (auto& q : sizes) { CHECK(q["thread"] < q["fine"] && q["fine"] < q["normal"] && q["normal"] < q["coarse"] && q["coarse"] < q["counterbore"] && q["coarse"] < q["countersink"] && q["thread"] > last); last = q["thread"]; }
    int h = ok(s, {{"cmd", "feature.add"}, {"type", "hole"}, {"sketch", k}, {"screw", "M3"}, {"through", true}})["feature"]; noErrors(s); NEAR(vol(s), 16000 - cut(3.4, 10), 1e-3);
    auto edit = [&](json c) { c["cmd"] = "feature.edit"; c["feature"] = h; ok(s, c); noErrors(s); return 16000 - vol(s); };
    NEAR(edit({{"fit", "fine"}}), cut(3.2, 10), 1e-3); NEAR(edit({{"fit", "coarse"}}), cut(3.6, 10), 1e-3); NEAR(edit({{"fit", "thread"}}), cut(2.5, 10), 1e-3);
    NEAR(edit({{"screw", "M6"}, {"fit", "normal"}}), cut(6.6, 10), 1e-3); ok(s, {{"cmd", "undo"}}); NEAR(16000 - vol(s), cut(2.5, 10), 1e-3); ok(s, {{"cmd", "redo"}});
    NEAR(edit({{"screw", "M3"}, {"head", "counterbore"}}), cut(3.4, 6.6) + cut(6.5, 3.4), 1e-3);
    NEAR(edit({{"head", "countersink"}}), cut(3.4, 10 - 1.55) + PI * 1.55 / 3 * (3.25 * 3.25 + 3.25 * 1.7 + 1.7 * 1.7), 1e-3);
    ok(s, {{"cmd", "save"}, {"path", "screw.vrcad"}}); { Session z; ok(z, {{"cmd", "load"}, {"path", "screw.vrcad"}}); noErrors(z); NEAR(vol(z), vol(s), 1e-3); }
    for (json c : {json{{"screw", "M7"}}, json{{"fit", "wide"}}, json{{"head", "round"}}, json{{"screw", ""}}}) { c["cmd"] = "feature.edit"; c["feature"] = h; err(s, c); }
    NEAR(edit({{"diameter", "5"}}), cut(5, 10), 1e-3); NEAR(edit({{"screw", "M4"}}), cut(4.5, 10), 1e-3); NEAR(edit({{"screw", ""}, {"diameter", "5"}}), cut(5, 10), 1e-3); NEAR(edit({{"head_diameter", "9"}, {"head_depth", "2"}}), cut(5, 8) + cut(9, 2), 1e-3);
    NEAR(edit({{"screw", "M5"}}), cut(5.5, 10), 1e-3);   // The screw replaces the sizes of the head too.
}
// A box with round screw posts and a different factor for each axis. Before, 8 of these 12 scales gave a solid that was not valid.
static void scalePostsTest() {
    Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "grid_box"}, {"kind", "box"}, {"columns", "1"}, {"rows", "1"}, {"spaces_x", "2"}, {"units", "4"}, {"magnets", false}, {"op", "new"}})["feature"];
    noErrors(s);
    const int k = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", 40}})["sketch"]; for (auto [x, y] : {std::pair{7.2, -12.6}, {4.5, 5.4}, {-3.6, 11.7}, {-6.9, 0.6}}) ok(s, {{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {{x, y}}}});
    ok(s, {{"cmd", "sketch.close"}}); ok(s, {{"cmd", "feature.add"}, {"type", "screw_post"}, {"body", b}, {"sketch", k}, {"height", "14.2"}, {"post_fit", "insert"}, {"screw", "M2"}}); noErrors(s);
    const TopoDS_Shape was = s.wait()->bodies.at(b).shape; const double v = exactVolume(was);
    for (double x : {1.1, 0.9, 1.3, 2.0}) for (double z : {0.9, 1.2, 0.7}) { const TopoDS_Shape q = stretch(was, x, 1, z, gp_Pnt(0, 0, 0)); CHECK(BRepCheck_Analyzer(q).IsValid()); NEAR(exactVolume(q) / (v * x * z), 1, 1e-4); }
}
static void screwsTest() {   // Screws that connect two or three solids
    Session s; setVar(s, "t", "10"); const double pi = std::numbers::pi; auto box = [&](const json& z, const json& at) { return ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"op", "new"}, {"x", "60"}, {"y", "40"}, {"z", z}, {"at", {0, 0, at}}})["feature"].get<int>(); };
    const int top = box("t", 0), low = box("20", -20); noErrors(s); auto lost = [&](int b, double v) { return v - volume(s.wait()->bodies.at(b).shape); }; auto cyl = [&](double d, double h) { return pi * d * d / 4 * h; };
    int face = 0; for (int f = 1; f < 7; ++f) if (faceInfo(s.wait()->bodies.at(top).shape, f).normal.z > 0.9) face = f;
    const int k = ok(s, {{"cmd", "sketch.begin"}, {"body", top}, {"face", face}})["sketch"]; for (double x : {-20.0, 20.0}) ok(s, {{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {{x, 0}}}}); ok(s, {{"cmd", "sketch.close"}});
    const int f = ok(s, {{"cmd", "feature.add"}, {"type", "screws"}, {"sketch", k}, {"screw", "M4"}})["feature"]; noErrors(s); auto edit = [&](json c) { c["cmd"] = "feature.edit"; c["feature"] = f; ok(s, c); };
    auto usual = [&] { s.wait(); const json all = s.state(); for (auto& x : all["features"]) if (x["id"] == f) return x["usual"]; return json(); };
    NEAR(lost(top, 24000), 2 * cyl(4.5, 10), 1e-4); NEAR(lost(low, 48000), 2 * cyl(3.3, 12), 1e-4); CHECK(usual()["last"] == low && usual()["body"] == top && usual()["length"] == 20 && !usual().contains("thin"));
    edit({{"head", "counterbore"}}); noErrors(s); NEAR(lost(top, 24000), 2 * (cyl(4.5, 5.6) + cyl(8, 4.4)), 1e-4); CHECK(usual()["length"] == 16);
    setVar(s, "t", "14"); noErrors(s); NEAR(lost(top, 33600), 2 * (cyl(4.5, 9.6) + cyl(8, 4.4)), 1e-4); NEAR(lost(low, 48000), 2 * cyl(3.3, 12), 1e-4); CHECK(usual()["length"] == 20);
    edit({{"end", "insert"}}); noErrors(s); NEAR(lost(low, 48000), 2 * cyl(5.6, 9.1), 1e-4); edit({{"depth", "7"}}); noErrors(s); NEAR(lost(low, 48000), 2 * cyl(5.6, 7), 1e-4);
    edit({{"end", "nut"}, {"head", "none"}}); noErrors(s); const double hex = std::sqrt(3.0) / 2 * 7.4 * 7.4; NEAR(lost(low, 48000), 2 * (cyl(4.5, 16.8) + hex * 3.2), 1e-3); CHECK(usual()["length"] == 35);
    // The screws as a construction solid
    edit({{"model", true}}); noErrors(s); CHECK(s.wait()->bodies.count(f) && BRepCheck_Analyzer(s.wait()->bodies.at(f).shape).IsValid()); CHECK(s.state()["solids"][std::to_string(f)]["frame"] == true); { Vec3 a, z; exactBounds(s.wait()->bodies.at(f).shape, a, z); NEAR(z.z, 18, 1e-6); NEAR(a.z, -21, 1e-6); }
    { Vec3 a, z; edit({{"head", "countersink"}, {"end", "thread"}}); noErrors(s); exactBounds(s.wait()->bodies.at(f).shape, a, z); NEAR(z.z, 14, 1e-6); NEAR(a.z, 14 - 25, 1e-6); }
    ok(s, {{"cmd", "save"}, {"path", "screws.vrcad"}}); CHECK(json::parse(fileText("screws.vrcad"))["version"] == 20); { Session z; ok(z, {{"cmd", "load"}, {"path", "screws.vrcad"}}); noErrors(z); CHECK(z.wait()->bodies.size() == 3); }
    edit({{"model", false}, {"head", "none"}}); noErrors(s); CHECK(!s.wait()->bodies.count(f));
    // A pattern copies the holes of the two solids.
    const int m = ok(s, {{"cmd", "feature.add"}, {"type", "linear"}, {"source", f}, {"axis", "Y"}, {"count", "2"}, {"step", "12"}})["feature"]; noErrors(s); NEAR(lost(top, 33600), 4 * cyl(4.5, 14), 1e-4); NEAR(lost(low, 48000), 4 * cyl(3.3, 12), 1e-4); ok(s, {{"cmd", "feature.delete"}, {"feature", m}});
    // Three solids
    const int under = box("4", -24); ok(s, {{"cmd", "feature.move"}, {"feature", under}, {"before", k}}); noErrors(s); CHECK(usual()["last"] == low); edit({{"last", under}}); noErrors(s); NEAR(lost(low, 48000), 2 * cyl(4.5, 20), 1e-4); NEAR(lost(under, 9600), 2 * cyl(3.3, 4), 1e-4); CHECK(usual()["thin"] == true && usual()["solids"] == 3);
    edit({{"last", 0}}); noErrors(s); CHECK(usual()["last"] == low); ok(s, {{"cmd", "feature.edit"}, {"feature", low}, {"x", "30"}}); auto e = s.wait()->errors; CHECK(e[f] == "One of the screws does not touch the last solid"); ok(s, {{"cmd", "undo"}}); noErrors(s);
    const json bad = s.exec({{"cmd", "feature.edit"}, {"feature", f}, {"end", "glue"}}); CHECK(bad["ok"] == false && bad["error"] == "The end must be thread, insert or nut");
}
// The volume of a screw thread with flat ends, each of them cut by the thread. Before, one end needed more than 60 s.
static void threadVolumeTest() {
    Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "19.6"}, {"height", "19"}, {"op", "new"}})["feature"]; noErrors(s);
    int wall = 0; { const TopoDS_Shape k = s.wait()->bodies.at(b).shape; TopTools_IndexedMapOfShape m; TopExp::MapShapes(k, TopAbs_FACE, m); for (int i = 1; i <= m.Extent(); ++i) if (BRepAdaptor_Surface(TopoDS::Face(m(i))).GetType() == GeomAbs_Cylinder) wall = i; }
    ok(s, {{"cmd", "feature.add"}, {"type", "thread"}, {"body", b}, {"faces", {wall}}, {"pitch", "2.72"}, {"clearance", "0.2"}}); noErrors(s); const TopoDS_Shape k = s.wait()->bodies.at(b).shape;
    const auto t = std::chrono::steady_clock::now(); const double v = ok(s, {{"cmd", "measure"}, {"body", b}})["volume"]; CHECK(std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count() < 5);
    const Mesh m = tessellate(k, 0.005); double w = 0; auto p = [&](int i) { return gp_Vec(m.pos[3 * (size_t)i], m.pos[3 * (size_t)i + 1], m.pos[3 * (size_t)i + 2]); };
    for (size_t i = 0; i + 2 < m.tri.size(); i += 3) w += p(m.tri[i]).Dot(p(m.tri[i + 1]).Crossed(p(m.tri[i + 2]))) / 6; NEAR(v / w, 1, 1e-3);
    const double pi = std::acos(-1.0); Session e; const int q = ok(e, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"];   // An elliptical plate with an elliptical hole
    ok(e, {{"cmd", "sketch.add"}, {"kind", "ellipse"}, {"points", {{0, 0}, {20, 0}, {0, 10}}}}); ok(e, {{"cmd", "sketch.add"}, {"kind", "ellipse"}, {"points", {{2, 1}, {7, 1}, {2, 3}}}}); ok(e, {{"cmd", "sketch.close"}});
    const int f = ok(e, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", q}, {"length", "10"}, {"op", "new"}})["feature"]; noErrors(e); NEAR(exactVolume(e.wait()->bodies.at(f).shape) / (pi * 1900), 1, 1e-7);
}
static void hinges() {
    auto edge = [](Session& s, int b, double y, double z) { const TopoDS_Shape q = s.wait()->bodies.at(b).shape; TopTools_IndexedMapOfShape m; TopExp::MapShapes(q, TopAbs_EDGE, m); for (int i = 1; i <= m.Extent(); ++i) { const EdgeSig e = edgeSig(q, i); if (std::fabs(e.mid.y - y) < 1e-6 && std::fabs(e.mid.z - z) < 1e-6 && std::fabs(e.dir.x) > 0.99) return i; } return 0; };
    auto overlap = [](const TopoDS_Shape& a, const TopoDS_Shape& b, const gp_Trsf& t) { BRepAlgoAPI_Common c(a, BRepBuilderAPI_Transform(b, t, true).Shape()); GProp_GProps g; BRepGProp::VolumeProperties(c.Shape(), g); return g.Mass(); };
    auto error = [](Session& s, int f) { auto r = s.wait(); auto i = r->errors.find(f); return i == r->errors.end() ? std::string() : i->second; };
    auto state = [](Session& s, int f) { s.wait(); const json st = s.state(); for (auto& x : st["features"]) if (x["id"] == f) return x; return json(); };
    // kind 0: a box and its lid, 1: a box with a split, 2: two flat plates
    for (int kind = 0; kind < 3; ++kind) {
        Session s; const double high = kind == 2 ? 4 : 20; const int a = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "60"}, {"y", "40"}, {"z", std::to_string(high)}})["feature"]; noErrors(s);
        int top = 0; { const auto& q = s.wait()->bodies.at(a).shape; for (int i = 1; i <= 6; ++i) if (faceInfo(q, i).normal.z > 0.9) top = i; }
        const int b = ok(s, kind == 0 ? json{{"cmd", "feature.add"}, {"type", "lid"}, {"plane_body", a}, {"plane_face", top}, {"distance", "5"}} : json{{"cmd", "feature.add"}, {"type", "split"}, {"body", a}, {"plane", kind == 1 ? "XY" : "XZ"}, {"distance", kind == 1 ? "6" : "0"}})["feature"]; noErrors(s);
        const double y = kind == 2 ? 0 : 20, z = kind == 0 ? 15 : kind == 1 ? 6 : 4; const int e = edge(s, a, y, z); CHECK(e > 0);
        const int h = ok(s, {{"cmd", "feature.add"}, {"type", "hinge"}, {"body", a}, {"edges", {e}}, {"diameter", "5"}})["feature"]; noErrors(s); const json st = state(s, h); CHECK(st["body2"] == b && st["parts"] == 7 && st["clearance"] == "0.3");
        auto turns = [&](double gap) {
            auto r = s.wait(); const TopoDS_Shape A = r->bodies.at(a).shape, B = r->bodies.at(b).shape; CHECK(BRepCheck_Analyzer(A).IsValid() && BRepCheck_Analyzer(B).IsValid());
            double best = 1e9; for (int way : {1, -1}) { double sum = 0; for (double w : {0., 2., 30., 90., 140., 179.}) { gp_Trsf t; t.SetRotation(gp_Ax1(gp_Pnt(0, y, z), gp_Dir(1, 0, 0)), way * w * PI / 180); sum += overlap(A, B, t); } best = std::min(best, sum); } CHECK(best < 1e-6);
            for (const gp_Vec& v : {gp_Vec(1, 0, 0), gp_Vec(-1, 0, 0), gp_Vec(0, 0.7, 0.7), gp_Vec(0, 0.7, -0.7)}) { gp_Trsf t; t.SetTranslation(v * (gap * 2)); CHECK(overlap(A, B, t) > 0.1); }   // The cones hold the two solids.
        };
        turns(0.3);
        auto edit = [&](json c) { c["cmd"] = "feature.edit"; c["feature"] = h; ok(s, c); };
        edit({{"count", "4"}, {"border", "5"}, {"clearance", "0.2"}, {"diameter", "6"}}); noErrors(s); CHECK(state(s, h)["parts"] == 4); turns(0.2);
        const double v = vol(s, a) + vol(s, b); edit({{"touch", true}}); noErrors(s); CHECK(vol(s, a) + vol(s, b) > v + 10);
        ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"x", "80"}}); noErrors(s); edit({{"count", ""}, {"border", ""}, {"touch", false}}); noErrors(s); CHECK(state(s, h)["parts"] == 7);
        edit({{"count", "50"}}); CHECK(error(s, h) == "The edge is too short for this hinge. Use fewer parts or a smaller diameter"); edit({{"count", ""}, {"clearance", "2"}}); CHECK(error(s, h) == "The gap must be from 0.05 mm to a sixth of the diameter"); edit({{"clearance", ""}}); noErrors(s);
        ok(s, {{"cmd", "save"}, {"path", "hinge.vrcad"}}); std::ifstream in("hinge.vrcad"); CHECK(json::parse(in)["version"] == 11); Session t; ok(t, {{"cmd", "load"}, {"path", "hinge.vrcad"}}); noErrors(t); NEAR(vol(t, b), vol(s, b), 1e-3); std::remove("hinge.vrcad");
        ok(s, {{"cmd", "feature.delete"}, {"feature", h}}); noErrors(s); int free = 0; { const auto& q = s.wait()->bodies.at(b).shape; TopTools_IndexedMapOfShape m; TopExp::MapShapes(q, TopAbs_EDGE, m); for (int i = 1; i <= m.Extent(); ++i) { const EdgeSig g = edgeSig(q, i); if (std::fabs(g.dir.x) > 0.99 && std::fabs(g.mid.y + 20) < 1e-6 && std::fabs(g.mid.z - (kind == 2 ? 4 : 20)) < 1e-6) free = i; } }
        if (free) CHECK(s.exec({{"cmd", "feature.add"}, {"type", "hinge"}, {"body", b}, {"edges", {free}}})["error"] == "Select an edge where the two solids touch");
        CHECK(!s.exec({{"cmd", "feature.add"}, {"type", "hinge"}, {"body", a}})["ok"].get<bool>());
    }
    {   // The hinge has no space to turn in a corner.
        Session s; const int a = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "60"}, {"y", "40"}, {"z", "20"}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "60"}, {"y", "20"}, {"z", "10"}, {"at", {0, 10, 10}}, {"body", a}, {"op", "cut"}}); const int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "60"}, {"y", "20"}, {"z", "10"}, {"at", {0, 10, 10}}, {"op", "new"}})["feature"]; noErrors(s);
        const int e = edge(s, b, 0, 10); CHECK(e > 0); const int h = ok(s, {{"cmd", "feature.add"}, {"type", "hinge"}, {"body", b}, {"edges", {e}}})["feature"]; CHECK(error(s, h) == "The hinge has no free space to turn. Select an outer edge");
    }
}
static void gridBoxes() {
    {   // "Lid" on this "Grid box" stopped the app. See scripts/patches/occt-missing-section-edge.patch.
        Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "grid_box"}, {"at", {-29.0, 3.0, -3.0}}, {"auto_body", true}, {"columns", "3"}, {"floor", "3.5"}, {"magnets", true}, {"op", "add"}, {"rows", "1"}, {"spaces_x", "2"}, {"units", "3"}})["feature"]; noErrors(s);
        const double v = vol(s, b);
        const int l = ok(s, {{"cmd", "feature.add"}, {"type", "lid"}, {"body", b}, {"distance", "5"}, {"kind", "edge"}, {"lip", "3"}, {"lip_gap", "0.2"}, {"plane_body", b}, {"plane_face", 5}, {"thickness", "1.5"}})["feature"];
        const auto r = s.wait(); CHECK(r->errors.count(l) == 1); CHECK(r->bodies.size() == 1); NEAR(vol(s, b), v, 1e-6);
        if (r->bodies.count(b)) CHECK(BRepCheck_Analyzer(r->bodies.at(b).shape).IsValid());
        ok(s, {{"cmd", "undo"}}); noErrors(s); NEAR(vol(s, b), v, 1e-6);
    }
    auto add = [](Session& s, json c) { c["cmd"] = "feature.add"; c["type"] = "grid_box"; c["op"] = "new"; return ok(s, c)["feature"].get<int>(); };
    auto exact = [](Session& s, int b) { GProp_GProps g; BRepGProp::VolumeProperties(s.wait()->bodies.at(b).shape, g, 1e-7); return g.Mass(); };
    auto overlap = [](const TopoDS_Shape& a, const TopoDS_Shape& b, double x, double y, double z) { gp_Trsf t; t.SetTranslation(gp_Vec(x, y, z)); BRepAlgoAPI_Common c(a, BRepBuilderAPI_Transform(b, t, true).Shape()); GProp_GProps g; BRepGProp::VolumeProperties(c.Shape(), g); return g.Mass(); };
    auto error = [](Session& s, json c) { c["cmd"] = "feature.add"; c["type"] = "grid_box"; c["op"] = "new"; return s.exec(c)["error"].get<std::string>(); };
    // The area of a round rectangle with half sizes x and y, and the volume between two heights with sides of 45 degrees
    auto area = [](double x, double y, double r, double in) { r -= in; return 4 * (x - in) * (y - in) - (4 - PI) * r * r; };
    auto part = [&](double x, double y, double r, double a, double b, double h) { return h * (area(x, y, r, a) + 4 * area(x, y, r, (a + b) / 2) + area(x, y, r, b)) / 6; };
    Session s; const int b = add(s, {{"columns", "3"}, {"rows", "2"}, {"units", "6"}}); noErrors(s); auto shape = [&](int k) { return s.wait()->bodies.at(k).shape; }; CHECK(BRepCheck_Analyzer(shape(b)).IsValid());
    const double foot = part(20.75, 20.75, 3.75, 2.95, 2.15, 0.8) + part(20.75, 20.75, 3.75, 2.15, 2.15, 1.8) + part(20.75, 20.75, 3.75, 2.15, 0, 2.15), X = 62.75, Y = 41.75, e = 1;
    const double space = part(X, Y, 3.75, 1.2 + e, 1.2, e) + part(X, Y, 3.75, 1.2, 1.2, 42 - 1.2 - 1.4 - 7 - e) + part(X, Y, 3.75, 1.2, 2.6, 1.4) + part(X, Y, 3.75, 2.6, 2.6, 1.2) + part(X, Y, 3.75, 2.6, 1.9, 0.7) + part(X, Y, 3.75, 1.9, 1.9, 1.8) + part(X, Y, 3.75, 1.9, 0.25, 1.65);
    const double V = 6 * foot + part(X, Y, 3.75, 0, 0, 46.15 - 4.75) - space; NEAR(exact(s, b), V, 1e-2);
    auto edit = [&](int f, json c) { c["cmd"] = "feature.edit"; c["feature"] = f; ok(s, c); noErrors(s); CHECK(BRepCheck_Analyzer(shape(f)).IsValid()); };
    edit(b, {{"magnets", true}}); NEAR(exact(s, b), V - 24 * PI * 3.25 * 3.25 * 2.4, 1e-2); edit(b, {{"magnet_diameter", "6"}}); NEAR(exact(s, b), V - 24 * PI * 9 * 2.4, 1e-2); edit(b, {{"magnets", false}, {"spaces_x", "3"}, {"spaces_y", "2"}}); CHECK(exact(s, b) > V + 2 * 1.2 * 78 * 34 && [&] { int n = 0; for (TopExp_Explorer q(shape(b), TopAbs_SOLID); q.More(); q.Next()) ++n; return n; }() == 1);
    const int p = add(s, {{"kind", "plate"}, {"columns", "3"}, {"rows", "2"}}); noErrors(s); CHECK(BRepCheck_Analyzer(shape(p)).IsValid());
    NEAR(exact(s, p), 126 * 84 * 4.4 - (4 - PI) * 16 * 4.4 - 6 * (part(21, 21, 4, 2.85, 2.15, 0.7) + part(21, 21, 4, 2.15, 2.15, 1.8) + part(21, 21, 4, 2.15, 0.25, 1.9)), 1e-2);
    CHECK(overlap(shape(p), shape(b), 0, 0, 0) < 1e-6); CHECK(overlap(shape(p), shape(b), 0.3, 0, 0) > 1); CHECK(overlap(shape(p), shape(b), 0, 0, -0.5) > 1);   // The box fits in the plate, and cannot move.
    CHECK(overlap(shape(b), shape(b), 0, 0, 42) < 1e-6); CHECK(overlap(shape(b), shape(b), 0.3, 0, 42) > 1); CHECK(overlap(shape(b), shape(b), 0, 0, 41.5) > 1);   // One box fits on the other.
    edit(p, {{"magnets", true}}); { Vec3 l, h; exactBounds(shape(p), l, h); NEAR(h.z - l.z, 7.6, 1e-6); } CHECK(overlap(shape(p), shape(b), 0, 0, 3.2) < 1e-6);
    edit(b, {{"flat", true}}); { Vec3 l, h; exactBounds(shape(b), l, h); NEAR(h.z, 42, 1e-6); NEAR(h.x - l.x, 125.5, 1e-6); }
    ok(s, {{"cmd", "var.set"}, {"name", "n"}, {"expr", "2"}}); edit(b, {{"columns", "n"}, {"flat", false}, {"spaces_x", ""}, {"spaces_y", ""}, {"grid", "21*n"}}); ok(s, {{"cmd", "var.set"}, {"name", "n"}, {"expr", "1"}}); { Vec3 l, h; exactBounds(shape(b), l, h); NEAR(h.x - l.x, 20.5, 1e-6); } ok(s, {{"cmd", "undo"}}); noErrors(s);
    CHECK(error(s, {{"columns", "0"}}) == "A grid box must have 1 to 100 cells"); CHECK(error(s, {{"columns", "1.5"}}) == "The number of cells, units and spaces must be a whole number"); CHECK(error(s, {{"units", "1"}}) == "The box is too low. Use more units"); CHECK(error(s, {{"wall", "3"}}) == "The wall must be from 0.4 to 2.6 mm");
    CHECK(error(s, {{"spaces_x", "20"}}) == "The spaces are too small. Use fewer spaces"); CHECK(error(s, {{"kind", "plate"}, {"magnets", true}, {"floor", "1"}}) == "The floor is too thin for the magnets"); CHECK(error(s, {{"kind", "bowl"}}) == "The type must be box or plate");
    ok(s, {{"cmd", "save"}, {"path", "gridbox.vrcad"}}); std::ifstream in("gridbox.vrcad"); CHECK(json::parse(in)["version"] == 11); Session t; ok(t, {{"cmd", "load"}, {"path", "gridbox.vrcad"}}); noErrors(t); NEAR(exact(t, p), exact(s, p), 1e-3); std::remove("gridbox.vrcad");
}

extern const std::vector<Test> machineTests;
const std::vector<Test> machineTests = {   // One line for each test. This prevents git conflicts.
    {"thread volume", threadVolumeTest},
    {"scale of screw posts", scalePostsTest},
    {"screw connection", screwsTest},
    {"gears", gears},
    {"gear mates", gearMates},
    {"slanted gears", slantedGears},
    {"racks", racks},
    {"bevel gears", bevelGears},
    {"worm gears", wormGears},
    {"gear joints", gearJoints},
    {"rack joints", rackJoints},
    {"helixes", helixes},
    {"crossed threads", crossedThreads},
    {"near threads", nearThreads},
    {"split pins", splitPins},
    {"nuts and inserts", nutsAndInserts},
    {"gaps", gaps},
    {"bolts", bolts},
    {"joints", jointsTest},
    {"lid", lidTest},
    {"lid with screws", lidScrewsTest},
    {"lid with clips", lidClipsTest},
    {"screw posts", screwPostTest},
    {"printed hinges", hinges},
    {"grid boxes", gridBoxes},
    {"screws", screws},
};
