// SPDX-License-Identifier: LGPL-2.1-or-later
// Construction planes, axes, points and solids.
#include "core_tests.h"
static bool isAt(const json& p, std::vector<double> o, std::vector<double> n, int line) {   // Parallel in the same direction, and the position agrees
    bool ok = p.value("ok", true) && p.contains("origin"); if (ok) for (int i : {0, 1, 2}) ok = ok && std::fabs(double(p["origin"][i]) - o[i]) < 1e-5 && (n.empty() || std::fabs(double(p["normal"][i]) - n[i]) < 1e-6);
    ++checks; if (!ok) { ++failed; std::printf("  FAIL line %d: %s, expected %s %s\n", line, p.dump().c_str(), json(o).dump().c_str(), json(n).dump().c_str()); } return ok;
}
#define AT(p, ...) isAt(p, __VA_ARGS__, __LINE__)
static json datumOf(Session& s, int id) { s.wait(); const json all = s.state(); for (auto& f : all["features"]) if (f["id"] == id) return f; return json::object(); }
static int roundFace(Session& s, int b, double r) { auto q = s.wait(); const auto& k = q->bodies.at(b).shape; for (int i = 1; i < 30; ++i) try { if (faceInfo(k, i).kind == "cylinder" && std::fabs(faceSig(k, i).radius - r) < 1e-6) return i; } catch (...) { break; } return 0; }
static int datum(Session& s, json c) { c["cmd"] = "feature.add"; c["type"] = "datum"; const int id = ok(s, c).value("feature", 0); s.wait(); return id; }
static void datumRules() {   // The result of each selection
    Session s; const double q = std::sqrt(0.5);
    const int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "40"}, {"y", "30"}, {"z", "20"}, {"at", {20, 15, 0}}})["feature"];
    const int c = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"op", "new"}, {"radius", "10"}, {"height", "20"}, {"at", {100, 0, 0}}})["feature"]; const int e = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"op", "new"}, {"radius", "5"}, {"height", "20"}, {"at", {130, 0, 0}}})["feature"];
    const int ball = ok(s, {{"cmd", "feature.add"}, {"type", "sphere"}, {"op", "new"}, {"radius", "8"}, {"at", {0, 100, 0}}})["feature"];
    const int sk1 = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}, {"offset", "50"}})["sketch"]; const int arc = ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{200, 0}}}, {"radius", "6"}})["ids"][0], ln = ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{200, 50}, {220, 50}}}})["ids"][0]; ok(s, {{"cmd", "sketch.close"}}); noErrors(s);
    const json top = {{"body", b}, {"face", faceAt(s, b, {0, 0, 1}, 20)}}, right = {{"body", b}, {"face", faceAt(s, b, {1, 0, 0}, 40)}}, left = {{"body", b}, {"face", faceAt(s, b, {-1, 0, 0}, 0)}}, front = {{"body", b}, {"face", faceAt(s, b, {0, -1, 0}, 0)}};
    const json up = {{"body", b}, {"edge", edgeAt(s, b, {40, 15, 20})}}, post = {{"body", b}, {"edge", edgeAt(s, b, {0, 0, 10})}}, low = {{"body", b}, {"edge", edgeAt(s, b, {20, 0, 0})}}, tube = {{"body", c}, {"face", roundFace(s, c, 10)}}, tube2 = {{"body", e}, {"face", roundFace(s, e, 5)}}, round = {{"body", ball}, {"face", 1}};
    auto corner = [&](double x, double y, double z) { return json{{"body", b}, {"corner", {x, y, z}}}; };
    auto see = [&](const char* kind, json from, json more = json::object()) { json k = {{"cmd", "datum.preview"}, {"kind", kind}, {"from", from}}; k.update(more); return s.exec(k); };
    auto all = [&](const char* kind, json from) { std::vector<json> l; const int n = see(kind, from).value("solutions", 0); for (int i = 0; i < n; ++i) l.push_back(see(kind, from, {{"solution", i}})); return l; };
    auto has = [&](const std::vector<json>& l, std::vector<double> n, double d) { for (auto& p : l) { double a = 0, k = 0; for (int i : {0, 1, 2}) { a += double(p["normal"][i]) * n[i]; k += double(p["origin"][i]) * n[i]; } if (std::fabs(std::fabs(a) - 1) < 1e-6 && std::fabs(k - d) < 1e-5) return true; } return false; };   // A plane n * p = d is in the list
    const std::string before = s.state().dump();
    // Planes
    AT(see("plane", {top}), {20, 15, 20}, {0, 0, 1}); AT(see("plane", {top}, {{"offset", "5"}}), {20, 15, 25}, {0, 0, 1}); AT(see("plane", {top}, {{"offset", "5"}, {"reversed", true}}), {20, 15, 15}, {0, 0, -1}); AT(see("plane", {{{"plane", "YZ"}}}, {{"offset", "7"}}), {7, 0, 0}, {1, 0, 0});
    AT(see("plane", {top, corner(0, 0, 0)}), {0, 0, 0}, {0, 0, 1});   // Parallel, through a corner
    AT(see("plane", {right, left}), {20, 15, 10}, {1, 0, 0}); AT(see("plane", {left, right}, {{"along", "0.25"}}), {10, 15, 10}, {-1, 0, 0});   // Between two faces
    { auto l = all("plane", {top, right}); CHECK(l.size() == 2 && has(l, {q, 0, -q}, 20 * q) && has(l, {q, 0, q}, 60 * q)); }   // Half of the angle
    AT(see("plane", {top, up}, {{"angle", "90"}}), {40, 15, 20}, {1, 0, 0}); { json p = see("plane", {top, up}, {{"angle", "30"}}); CHECK(std::fabs(std::fabs(double(p["normal"][2])) - std::cos(PI / 6)) < 1e-9 && std::fabs(double(p["normal"][1])) < 1e-9); }
    CHECK(has(all("plane", {corner(0, 0, 0), corner(40, 0, 0), corner(0, 30, 20)}), {0, 20 / std::sqrt(1300.0), -30 / std::sqrt(1300.0)}, 0));
    AT(see("plane", {corner(0, 0, 0), corner(40, 0, 0)}), {20, 0, 0}, {1, 0, 0});   // In the middle of two points, across their line
    AT(see("plane", {post}), {0, 0, 10}, {0, 0, 1}); AT(see("plane", {post}, {{"along", "0"}}), {0, 0, double(see("plane", {post}, {{"along", "0"}})["origin"][2])}, {0, 0, 1}); CHECK(std::fabs(std::fabs(double(see("plane", {post}, {{"along", "0"}})["origin"][2]) - 10) - 10) < 1e-6);
    CHECK(has(all("plane", {post, corner(40, 30, 20)}), {0.6, -0.8, 0}, 0)); CHECK(has(all("plane", {post, corner(40, 30, 20)}), {0, 0, 1}, 20));   // Through the two, and across the edge
    { auto l = all("plane", {post, {{"body", b}, {"edge", edgeAt(s, b, {40, 30, 10})}}}); CHECK(has(l, {0.6, -0.8, 0}, 0) && has(l, {0.8, 0.6, 0}, 25)); }   // Two parallel edges: through them, and between them
    CHECK(has(all("plane", {post, low}), {0, 1, 0}, 0) && has(all("plane", {post, low}), {q, 0, q}, 0));   // Two edges that meet
    // Tangent planes
    { auto l = all("plane", {tube, top}); CHECK(l.empty()); l = all("plane", {tube, front}); CHECK(l.size() == 3 && has(l, {0, 1, 0}, 10) && has(l, {0, 1, 0}, -10) && has(l, {0, 1, 0}, 0)); }   // Parallel to a face
    { auto l = all("plane", {tube, {{"body", b}, {"edge", edgeAt(s, b, {40, 0, 10})}}}); const double n = -10.0 / 60, t = std::sqrt(1 - n * n); CHECK(has(l, {n, t, 0}, 40 * n) && has(l, {n, -t, 0}, 40 * n) && has(l, {0, 1, 0}, 0)); }   // From an edge
    { auto l = all("plane", {tube, tube2}); int touch = 0; for (auto& p : l) { const double x = p["normal"][0], y = p["normal"][1], d = double(p["origin"][0]) * x + double(p["origin"][1]) * y; if (std::fabs(std::fabs(100 * x - d) - 10) < 1e-6 && std::fabs(std::fabs(130 * x - d) - 5) < 1e-6) ++touch; } CHECK(touch == 4); }   // The four planes that touch two cylinders
    { auto l = all("plane", {round, top}); CHECK(has(l, {0, 0, 1}, 8) && has(l, {0, 0, 1}, -8)); }
    // A curve
    { const json k = {{"sketch", sk1}, {"geo", arc}}; AT(see("plane", {k}), {200, 0, 50}, {0, 0, 1}); json p = see("plane", {k}, {{"along", "0.25"}}); NEAR(std::hypot(double(p["origin"][0]) - 200, double(p["origin"][1])), 6, 1e-6); NEAR(double(p["normal"][2]), 0, 1e-9); AT(see("axis", {k}), {200, 0, 50}, {0, 0, 1}); AT(see("point", {k}), {200, 0, 50}, {}); AT(see("plane", {{{"sketch", sk1}, {"geo", ln}}}), {210, 50, 50}, {1, 0, 0}); AT(see("plane", {{{"sketch", sk1}}}), {0, 0, 50}, {0, 0, 1}); AT(see("point", {{{"sketch", sk1}, {"geo", ln}, {"pos", 2}}}), {220, 50, 50}, {}); }
    // Axes
    AT(see("axis", {tube}), {100, 0, double(see("axis", {tube})["origin"][2])}, {0, 0, double(see("axis", {tube})["normal"][2])}); AT(see("axis", {corner(0, 0, 0), corner(40, 0, 0)}), {20, 0, 0}, {1, 0, 0}); AT(see("axis", {tube, tube2}), {115, 0, double(see("axis", {tube, tube2})["origin"][2])}, {0, 0, double(see("axis", {tube, tube2})["normal"][2])});
    { json p = see("axis", {top, right}); NEAR(double(p["origin"][0]), 40, 1e-6); NEAR(double(p["origin"][2]), 20, 1e-6); NEAR(std::fabs(double(p["normal"][1])), 1, 1e-9); } AT(see("axis", {top, corner(0, 0, 0)}), {0, 0, 0}, {0, 0, 1});
    { json p = see("axis", {low, top}); NEAR(double(p["origin"][2]), 20, 1e-6); NEAR(std::fabs(double(p["normal"][0])), 1, 1e-9); } CHECK(all("axis", {post, low}).size() == 3);
    // Points
    AT(see("point", {corner(40, 30, 20)}), {40, 30, 20}, {}); AT(see("point", {up}), {40, 15, 20}, {}); AT(see("point", {up}, {{"move", {"1", "2", "3"}}}), {41, 17, 23}, {}); AT(see("point", {top}), {20, 15, 20}, {}); AT(see("point", {corner(0, 0, 0), corner(40, 30, 20)}, {{"along", "0.1"}}), {4, 3, 2}, {});
    AT(see("point", {top, right, front}), {40, 0, 20}, {}); AT(see("point", {post, top}), {0, 0, 20}, {}); AT(see("point", {{{"axis", "X"}}, right}), {40, 0, 0}, {}); AT(see("point", {post, low}), {0, 0, 0}, {}); AT(see("point", {corner(0, 0, 0), corner(40, 0, 0), corner(0, 30, 0)}), {20, 15, 0}, {}); AT(see("point", {corner(0, 0, 0), top}), {0, 0, 20}, {}); AT(see("point", {round}), {0, 100, 0}, {}); CHECK(all("point", {{{"axis", "X"}}, tube}).size() == 3); AT(see("point", {json::array({1, 2, 3})}), {1, 2, 3}, {});
    CHECK(s.state().dump() == before);   // A preview changes nothing.
    // Errors
    auto no = [&](const char* kind, json from, json more = json::object()) { json r = see(kind, from, more); return r["ok"].get<bool>() ? std::string("ok") : r["error"].get<std::string>(); };
    CHECK(no("plane", json::array()) == "Select something for the construction object"); CHECK(no("point", {{{"axis", "X"}}, top}) == "The line is parallel to the plane"); CHECK(no("axis", {right, left}) == "The two planes are parallel"); CHECK(no("plane", {corner(0, 0, 0), corner(20, 0, 0)}) != "ok"); CHECK(no("line", {top}) == "The type must be plane, axis or point"); CHECK(no("plane", {corner(0, 0, 0), {{"axis", "X"}}, top, right, left}).find("This selection gives no plane") == 0);
    CHECK(no("plane", {top}, {{"along", "2"}}) == "The position along the line must be from 0 to 1"); CHECK(no("axis", {tube}, {{"offset", "3"}}) == "Only a construction plane has a distance"); CHECK(no("plane", {top}, {{"colour", 1}}) == "A construction object has no field colour"); CHECK(no("plane", {{{"datum", 99}}}) == "The construction object does not exist"); CHECK(no("plane", {{{"datum", b}}}) == "The construction object does not exist");
    CHECK(no("plane", {{{"body", b}, {"corner", {1, 1, 1}}}}) != "ok");
}
static void datumUses() {   // The objects follow the sizes, and other features use them
    Session s; ok(s, {{"cmd", "var.set"}, {"name", "h"}, {"expr", "20"}}); const int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "40"}, {"y", "30"}, {"z", "h"}, {"at", {20, 15, 0}}})["feature"]; s.wait();
    const int p = datum(s, {{"kind", "plane"}, {"from", {{{"body", b}, {"face", faceAt(s, b, {0, 0, 1}, 20)}}}}, {"offset", "h/2"}}); CHECK(datumOf(s, p)["name"] == "Construction plane 1"); AT(datumOf(s, p), {20, 15, 30}, {0, 0, 1}); NEAR(vol(s), 24000, 1e-6); CHECK(s.wait()->bodies.size() == 1);
    const int x = datum(s, {{"kind", "axis"}, {"from", {{{"body", b}, {"edge", edgeAt(s, b, {40, 30, 10})}}}}}), t = datum(s, {{"kind", "point"}, {"from", {{{"body", b}, {"corner", {0, 0, 20}}}}}}), m = datum(s, {{"kind", "plane"}, {"from", {{{"datum", p}}, {{"datum", t}}}}}); AT(datumOf(s, m), {0, 0, 20}, {0, 0, 1}); CHECK(datumOf(s, x)["name"] == "Construction axis 1" && datumOf(s, m)["name"] == "Construction plane 2");
    // A sketch on the plane, and a pad back to the solid
    const int k = ok(s, {{"cmd", "sketch.begin"}, {"datum", p}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{-5, -5}, {5, 5}}}}); ok(s, {{"cmd", "sketch.close"}}); noErrors(s); AT(json{{"origin", sk(s, k)["origin"]}, {"normal", sk(s, k)["normal"]}}, {20, 15, 30}, {0, 0, 1});
    const int pad = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"op", "new"}, {"to_datum", m}})["feature"]; noErrors(s); NEAR(vol(s, pad), 1000, 1e-6);
    ok(s, {{"cmd", "var.set"}, {"name", "h"}, {"expr", "40"}}); noErrors(s); AT(datumOf(s, p), {20, 15, 60}, {0, 0, 1}); AT(datumOf(s, t), {0, 0, 40}, {}); NEAR(vol(s, pad), 2000, 1e-6); ok(s, {{"cmd", "undo"}}); noErrors(s); NEAR(vol(s, pad), 1000, 1e-6);
    // The arrow and the sizes
    { json h = ok(s, {{"cmd", "feature.handle"}, {"feature", p}}); CHECK(h["field"] == "offset"); NEAR(h["value"], 10, 1e-9); NEAR(h["origin"][2], 30, 1e-9); NEAR(h["direction"][2], 1, 1e-9); } ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"offset", "15"}}); noErrors(s); NEAR(vol(s, pad), 1500, 1e-6); ok(s, {{"cmd", "undo"}});
    // Mirror, split, patterns, revolve and a pipe
    const int side = datum(s, {{"kind", "plane"}, {"from", {{{"body", b}, {"face", faceAt(s, b, {1, 0, 0}, 40)}}}}, {"offset", "10"}});
    { ok(s, {{"cmd", "feature.add"}, {"type", "mirror"}, {"body", b}, {"plane_sketch", side}, {"op", "new"}}); noErrors(s); Vec3 lo, hi; exactBounds(s.wait()->bodies.rbegin()->second.shape, lo, hi); NEAR(lo.x, 60, 1e-6); NEAR(hi.x, 100, 1e-6); ok(s, {{"cmd", "undo"}}); }
    { const int z = datum(s, {{"kind", "plane"}, {"from", {{{"plane", "XY"}}}}, {"offset", "5"}}); ok(s, {{"cmd", "feature.add"}, {"type", "split"}, {"body", b}, {"plane_sketch", z}, {"keep", "back"}}); noErrors(s); NEAR(vol(s, b), 6000, 1e-6); ok(s, {{"cmd", "undo"}}); }
    { ok(s, {{"cmd", "feature.add"}, {"type", "polar"}, {"body", b}, {"axis_datum", x}, {"count", "2"}, {"angle", "360"}, {"op", "new"}}); noErrors(s); Vec3 lo, hi; exactBounds(s.wait()->bodies.rbegin()->second.shape, lo, hi); NEAR(lo.x, 40, 1e-6); NEAR(hi.y, 60, 1e-6); ok(s, {{"cmd", "undo"}}); }
    { ok(s, {{"cmd", "feature.add"}, {"type", "linear"}, {"body", b}, {"axis_datum", x}, {"count", "2"}, {"step", "50"}, {"op", "new"}}); noErrors(s); Vec3 lo, hi; exactBounds(s.wait()->bodies.rbegin()->second.shape, lo, hi); NEAR(std::max(std::fabs(lo.z), std::fabs(hi.z)), 70 - 20 * (lo.z < 0), 1e-6); ok(s, {{"cmd", "undo"}}); }
    { const int y = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XZ"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{110, 0}, {112, 3}}}}); ok(s, {{"cmd", "sketch.close"}}); const int a = datum(s, {{"kind", "axis"}, {"from", {{100, 0, 0}, {100, 0, 9}}}});
      const int r = ok(s, {{"cmd", "feature.add"}, {"type", "revolve"}, {"sketch", y}, {"axis_datum", a}, {"angle", "360"}, {"op", "new"}})["feature"]; noErrors(s); NEAR(vol(s, r), PI * (144 - 100) * 3, 1e-5); json e = s.exec({{"cmd", "feature.edit"}, {"feature", r}, {"axis_datum", x}}); if (e["ok"].get<bool>()) { auto q = s.wait(); CHECK(q->errors.count(r) == 1); } for (int i = 0; i < 4; ++i) ok(s, {{"cmd", "undo"}}); s.wait(); }
    { const int w = ok(s, {{"cmd", "feature.add"}, {"type", "pipe"}, {"op", "new"}, {"diameter", "2"}, {"points", {{{"datum", t}}, {0, 0, 120}}}})["feature"]; noErrors(s); NEAR(vol(s, w), PI * 100, 1e-5); CHECK(datumOf(s, w)["points"][0] == "construction point"); ok(s, {{"cmd", "undo"}}); }
    // Files, deletion and hidden objects
    ok(s, {{"cmd", "save"}, {"path", "datum.vrcad"}}); { std::ifstream in("datum.vrcad"); CHECK(json::parse(in)["version"] == 17); Session z; ok(z, {{"cmd", "load"}, {"path", "datum.vrcad"}}); noErrors(z); AT(datumOf(z, p), {20, 15, 30}, {0, 0, 1}); NEAR(vol(z, pad), 1000, 1e-6); ok(z, {{"cmd", "var.set"}, {"name", "h"}, {"expr", "30"}}); noErrors(z); AT(datumOf(z, p), {20, 15, 45}, {0, 0, 1}); }
    CHECK(!s.exec({{"cmd", "feature.delete"}, {"feature", p}})["ok"].get<bool>()); ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"hidden", true}}); noErrors(s); CHECK(datumOf(s, p)["hidden"] == true); NEAR(vol(s, pad), 1000, 1e-6);
    ok(s, {{"cmd", "feature.suppress"}, {"feature", p}, {"on", true}}); { auto r = s.wait(); CHECK(r->errors.count(pad) || r->errors.count(k)); } ok(s, {{"cmd", "undo"}}); noErrors(s);
    // New elements for the same object
    ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"from", {{{"plane", "XY"}}}}, {"offset", "45"}}); noErrors(s); AT(datumOf(s, p), {0, 0, 45}, {0, 0, 1}); CHECK(!s.exec({{"cmd", "feature.edit"}, {"feature", p}, {"from", {{{"datum", m}}}}})["ok"].get<bool>());   // m is later
}
static void frameTest() {   // A construction solid: no export, and no feature selects it
    Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "10"}, {"y", "10"}, {"z", "10"}})["feature"]; const int c = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"op", "new"}, {"x", "20"}, {"y", "20"}, {"z", "20"}, {"at", {50, 0, 0}}})["feature"]; s.wait();
    ok(s, {{"cmd", "solid.set"}, {"body", c}, {"frame", true}}); noErrors(s); CHECK(s.state()["solids"][std::to_string(c)]["frame"] == true);
    const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{-2, -2}, {2, 2}}}}); ok(s, {{"cmd", "sketch.close"}}); ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "15"}, {"op", "add"}}); noErrors(s); NEAR(vol(s, b), 1080, 1e-6); NEAR(vol(s, c), 8000, 1e-6);
    { json q = ok(s, {{"cmd", "export_stl"}, {"path", "frame.stl"}}); std::ifstream in("frame.stl", std::ios::binary); in.seekg(80); uint32_t n = 0; in.read((char*)&n, 4); float far = 0; for (uint32_t i = 0; i < n; ++i) { float t[12]; uint16_t a; in.read((char*)t, 48); in.read((char*)&a, 2); for (int j : {3, 6, 9}) far = std::max(far, t[j]); } CHECK(n > 0 && far < 10); }
    // A face of it stays available
    const int f = ok(s, {{"cmd", "sketch.begin"}, {"body", c}, {"face", faceAt(s, c, {0, 0, 1}, 20)}})["sketch"]; ok(s, {{"cmd", "sketch.close"}}); noErrors(s); CHECK(std::fabs(double(sk(s, f)["origin"][2]) - 20) < 1e-9);
    ok(s, {{"cmd", "save"}, {"path", "frame.vrcad"}}); { Session z; ok(z, {{"cmd", "load"}, {"path", "frame.vrcad"}}); noErrors(z); CHECK(z.state()["solids"][std::to_string(c)]["frame"] == true); NEAR(vol(z, b), 1080, 1e-6); std::ifstream in("frame.vrcad"); CHECK(json::parse(in)["version"] == 17); }
    ok(s, {{"cmd", "solid.set"}, {"body", c}, {"frame", false}}); noErrors(s); CHECK(!s.state()["solids"].contains(std::to_string(c))); NEAR(vol(s, b), 1080, 1e-6); NEAR(vol(s, c), 8000, 1e-6); ok(s, {{"cmd", "undo"}}); CHECK(s.state()["solids"][std::to_string(c)]["frame"] == true);
    // The last solid changes to a construction solid: its own features stay in it.
    Session t; const int a = ok(t, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "10"}, {"y", "10"}, {"z", "10"}})["feature"]; const int d = ok(t, {{"cmd", "feature.add"}, {"type", "box"}, {"op", "new"}, {"x", "20"}, {"y", "20"}, {"z", "20"}, {"at", {50, 0, 0}}})["feature"]; ok(t, {{"cmd", "feature.add"}, {"type", "box"}, {"op", "add"}, {"x", "5"}, {"y", "5"}, {"z", "30"}, {"at", {50, 0, 0}}}); noErrors(t); NEAR(vol(t, d), 8250, 1e-6);
    ok(t, {{"cmd", "solid.set"}, {"body", d}, {"frame", true}}); noErrors(t); NEAR(vol(t, d), 8250, 1e-6); NEAR(vol(t, a), 1000, 1e-6);
}
static void datumSketch() {   // Construction objects as guide lines and guide points in a sketch
    Session s; ok(s, {{"cmd", "var.set"}, {"name", "h"}, {"expr", "20"}});
    const int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "40"}, {"y", "30"}, {"z", "h"}, {"at", {20, 15, 0}}})["feature"]; s.wait();
    const int top = datum(s, {{"kind", "plane"}, {"from", {{{"body", b}, {"face", faceAt(s, b, {0, 0, 1}, 20)}}}}, {"offset", "5"}}), side = datum(s, {{"kind", "plane"}, {"from", {{{"plane", "XZ"}}}}});
    const int up = datum(s, {{"kind", "axis"}, {"from", {{{"axis", "Z"}}}}, {"move", {"7", "3", "0"}}}), along = datum(s, {{"kind", "axis"}, {"from", {{{"axis", "Y"}}}}, {"move", {"12", "0", "h"}}}), p = datum(s, {{"kind", "point"}, {"from", {{{"body", b}, {"corner", {40, 30, 20}}}}}, {"move", {"0", "0", "4"}}}); noErrors(s);   // The list has only the first one of two equal lines or points.
    const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "YZ"}})["sketch"]; s.wait(); const int late = [&] { const int i = ok(s, {{"cmd", "feature.add"}, {"type", "datum"}, {"kind", "axis"}, {"from", {{{"axis", "X"}}}}})["feature"]; s.wait(); return i; }();
    std::map<int, json> l; for (auto& q : json(ok(s, {{"cmd", "sketch.model"}})["lines"])) if (q.contains("datum")) l[q["body"]] = q;
    CHECK(l.size() == 5 && !l.count(late)); if (l.size() != 5) return;
    for (int i : {top, side, up, along}) CHECK(l[i]["type"] == "line" && l[i]["points"].empty()); CHECK(l[p]["type"] == "point" && l[p]["points"].size() == 1);
    // The sketch plane YZ has the directions Y and Z. Each line must have the two coordinates of its object.
    auto flat = [&](int i, int axis, double v) { for (auto& q : l[i]["line"]) NEAR(q[axis], v, 1e-9); }; flat(top, 1, 25); flat(side, 0, 0); flat(up, 0, 3); flat(along, 1, 20); NEAR(l[p]["points"][0]["p"][0], 30, 1e-9); NEAR(l[p]["points"][0]["p"][1], 24, 1e-9);
    ok(s, {{"cmd", "feature.edit"}, {"feature", side}, {"hidden", true}}); s.wait(); for (auto& q : json(ok(s, {{"cmd", "sketch.model"}})["lines"])) CHECK(q["body"] != side);   // Hidden: not available for the selection
    auto use = [&](int i) { return int(ok(s, {{"cmd", "sketch.use"}, {"body", i}, {"edge", 0}})["ref"]["geo"]); }; const int g = use(top), h = use(p); CHECK(use(top) == g && g != h); err(s, {{"cmd", "sketch.use"}, {"body", late}, {"edge", 0}});
    // The snap: on the line, but not at its ends or its middle
    bool on = false, other = false; auto hits = [&](V2 q) { on = other = false; for (auto& x : json(ok(s, {{"cmd", "sketch.snap"}, {"point", {q.x, q.y}}, {"radius", 1}, {"all", true}})["hits"])) if (x["ref"].value("body", 0) == along) (x["ref"]["pos"] == 0 && x["kind"] != int(SnapMid) ? on : other) = true; };
    { const json a = l[along]["line"]; for (double t : {0.1, 0.25, 0.9, 0.995}) { const double x = double(a.front()[0]) * (1 - t) + double(a.back()[0]) * t; hits({x, 20.3}); CHECK(on && !other); } }
    // A circle on the point, and a line that stays on the plane, follow the solid
    const int c = ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{60, 40}}}, {"radius", "2"}})["ids"][0]; ok(s, {{"cmd", "sketch.constrain"}, {"type", "coincident"}, {"a", {{"geo", c}, {"pos", 3}}}, {"b", {{"geo", h}, {"pos", 1}}}});
    const int d = ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{-30, 40}}}, {"radius", "3"}})["ids"][0]; ok(s, {{"cmd", "sketch.constrain"}, {"type", "tangent"}, {"a", {{"geo", g}}}, {"b", {{"geo", d}}}}); ok(s, {{"cmd", "sketch.close"}}); noErrors(s);
    auto height = [&](Session& z, int id) { const json q = sk(z, k); for (auto& x : q["geos"]) if (x["id"] == id) for (auto& y : x["points"]) if (y["pos"] == 3) return double(y["p"][1]); return 1e9; };
    auto size = [&](Session& z) { const json q = sk(z, k); for (auto& x : q["geos"]) if (x["id"] == d) return double(x["radius"]); return 0.0; };
    NEAR(height(s, c), 24, 1e-6); NEAR(std::fabs(height(s, d) - 25), size(s), 1e-6);
    ok(s, {{"cmd", "var.set"}, {"name", "h"}, {"expr", "32"}}); s.wait(); noErrors(s); NEAR(height(s, c), 36, 1e-6); NEAR(std::fabs(height(s, d) - 37), size(s), 1e-6);
    ok(s, {{"cmd", "save"}, {"path", "guide.vrcad"}}); { std::ifstream in("guide.vrcad"); CHECK(json::parse(in)["version"] == 18); Session z; ok(z, {{"cmd", "load"}, {"path", "guide.vrcad"}}); noErrors(z); ok(z, {{"cmd", "var.set"}, {"name", "h"}, {"expr", "10"}}); z.wait(); noErrors(z); NEAR(height(z, c), 14, 1e-6); NEAR(std::fabs(height(z, d) - 15), size(z), 1e-6); }
    err(s, {{"cmd", "feature.delete"}, {"feature", top}}); err(s, {{"cmd", "feature.move"}, {"feature", p}, {"before", 0}});   // The sketch uses them
    ok(s, {{"cmd", "feature.suppress"}, {"feature", top}, {"on", true}}); s.wait(); CHECK(!datumOf(s, k).value("error", "").empty()); ok(s, {{"cmd", "feature.suppress"}, {"feature", top}, {"on", false}}); noErrors(s);
}

extern const std::vector<Test> datumTests;
const std::vector<Test> datumTests = {   // One line for each test. This prevents git conflicts.
    {"construction rules", datumRules},
    {"construction uses", datumUses},
    {"construction solids", frameTest},
    {"construction in a sketch", datumSketch},
};
