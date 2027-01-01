// SPDX-License-Identifier: LGPL-2.1-or-later
// Sends random commands to the core. It finds crashes, slow commands and incorrect undo steps.
// Usage: core_fuzz <first seed> <number of seeds>
#include "session.h"
#include <BRepCheck_Analyzer.hxx>
#include <unistd.h>
#include <cstdio>
#include <cstdlib>
#include <chrono>
#include <random>
#include <thread>
using namespace vrcad;
int main(int n, char** a) {
    int first = n > 1 ? atoi(a[1]) : 1, count = n > 2 ? atoi(a[2]) : 20, bad = 0; double worst = 0; long stops = 0, done = 0, okay = 0; std::map<std::string, int> errors;
    for (int seed = first; seed < first + count; ++seed) {
        std::mt19937 r(seed); Session s; auto R = [&](int m) { return (int)(r() % m); }; auto X = [&] { return R(81) - 40.0 + (R(3) ? 0 : R(1000) / 1000.0); };
        std::vector<json> log;
        for (int i = 0; i < 60; ++i) {
            json st = s.state(); std::vector<int> sk, fe, bo, ge, co; for (auto& f : st["features"]) (f["type"] == "sketch" ? sk : fe).push_back(f["id"]); for (auto& b : st["bodies"]) bo.push_back(b);
            int act = st["active_sketch"]; if (act) { for (auto& g : st["sketches"][std::to_string(act)]["geos"]) ge.push_back(g["id"]); for (auto& k : st["sketches"][std::to_string(act)]["constraints"]) co.push_back(k["id"]); }
            auto pick = [&](std::vector<int>& v) { return v.empty() ? 0 : v[R((int)v.size())]; };
            auto ref = [&] { int g = R(6) ? pick(ge) : -1 - R(2); return json{{"geo", g}, {"pos", R(4)}}; };
            auto ex = [&] { const char* e[] = {"5", "10", "w", "w/2+1", "3.5", "0", "-4", "90", "2", "p*2"}; return std::string(e[R(10)]); };
            json c; int k = act ? R(20) : 20 + R(20);
            const char* kinds[] = {"point", "line", "line", "line", "rect", "rect_center", "circle", "circle3", "arc3", "arc_center", "spline", "polygon", "slot", "ellipse", "text", "rect3", "arc_slot"};
            const char* cons[] = {"coincident", "point_on", "horizontal", "vertical", "parallel", "perpendicular", "tangent", "equal", "symmetric", "distance", "distance_x", "distance_y", "radius", "diameter", "angle", "lock"};
            if (k < 7) { json p = json::array(), q = json::array(); int m = 2 + R(3); for (int j = 0; j < m; ++j) { double x = X(), y = X(); json h = s.exec({{"cmd", "sketch.snap"}, {"point", {x, y}}, {"radius", 4}, {"grid", 5}, {"solid", R(2) == 0}}); if (h["ok"] == true && !h["hits"].empty()) { p.push_back(h["hits"][0]["point"]); q.push_back(h["hits"][0]["ref"]); } else { p.push_back({x, y}); q.push_back(nullptr); } } if (m > 3 && R(3) == 0) p.back() = p[0]; c = {{"cmd", "sketch.add"}, {"kind", kinds[R(17)]}, {"points", p}, {"refs", q}, {"radius", ex()}, {"sides", R(9)}, {"text", "D"}, {"outline", {{{0, 0}, {1, 0}, {1, 0.5}, {0, 0.5}}, {{0.25, 0.125}, {0.75, 0.125}, {0.5, 0.6, 0.25, 0.375}}}}}; }
            else if (k < 11) c = {{"cmd", "sketch.constrain"}, {"type", cons[R(16)]}, {"a", ref()}, {"b", R(3) ? ref() : json(nullptr)}, {"c", ref()}, {"expr", ex()}};
            else if (k == 11 && R(3) == 0) { if (R(2)) c = {{"cmd", "sketch.add_point"}, {"geo", pick(ge)}, {"point", {X(), X()}}}; else c = {{"cmd", "sketch.remove_point"}, {"geo", pick(ge)}, {"pos", R(2) ? 1 + R(2) : 10 + R(4)}}; }   // Issue 244
            else if (k == 11) c = {{"cmd", "sketch.trim"}, {"geo", pick(ge)}, {"point", {X(), X()}}};
            else if (k == 12 && R(2)) {   // Issue 200
                json some = json::array(); for (int j = R(3); j >= 0; --j) some.push_back(pick(ge));
                const int m = R(4); if (m == 0) { c = {{"cmd", "sketch.extension"}, {"geo", pick(ge)}, {"point", {X(), X()}}}; s.exec(c); c["cmd"] = "sketch.extend"; }
                else if (m == 1) c = {{"cmd", "sketch.linear"}, {"ids", some}, {"step", {X(), R(2) ? 0.0 : X()}}, {"count", 2 + R(3)}, {"distance", R(2) ? ex() : ""}};
                else if (m == 2) c = {{"cmd", "sketch.copy"}, {"ids", some}, {"delta", {X(), X()}}, {"base", ref()}, {"ref", ref()}};
                else c = {{"cmd", "sketch.turn"}, {"ids", some}, {"center", {X(), X()}}, {"angle", ex()}};
            }
            else if (k == 17 && R(2)) { if (R(2)) c = {{"cmd", "sketch.reference"}, {"constraint", pick(co)}, {"on", R(3) > 0}}; else c = {{"cmd", "sketch.name_size"}, {"constraint", pick(co)}, {"name", R(3) ? std::string(1, char('p' + R(3))) : ""}}; }   // Issue 229
            else if (k == 12 && R(2)) { const char* d = R(2) ? "fillet" : "chamfer"; c = {{"cmd", std::string("sketch.") + d}, {"radius", ex()}, {"distance", ex()}, {"ids", ge}}; if (R(2)) { c.erase("ids"); c["points"] = {ref(), ref()}; } }   // Issue 221
            else if (k == 12) c = {{"cmd", "sketch.fillet"}, {"a", pick(ge)}, {"b", pick(ge)}, {"radius", ex()}};
            else if (k == 13) c = {{"cmd", R(2) ? "sketch.mirror" : "sketch.polar"}, {"ids", {pick(ge)}}, {"axis", ref()}, {"center", {0, 0}}, {"count", 4}, {"angle", 360}};
            else if (k == 14 && R(2)) { c = {{"cmd", "sketch.drag"}, {"geo", pick(ge)}, {"pos", R(4)}, {"to", {X(), X()}}, {"live", R(2) == 0}}; if (R(2)) c["ref"] = ref(); }
            else if (k == 14) { json r = json::array(); for (int j = R(4); j >= 0; --j) r.push_back(ref()); c = {{"cmd", "sketch.drag"}, {"refs", r}, {"delta", {X() / 4, X() / 4}}, {"live", R(2) == 0}}; }
            else if (k == 15) c = {{"cmd", "sketch.offset"}, {"ids", ge}, {"distance", ex()}};
            else if (k == 16) c = {{"cmd", "sketch.delete"}, {"ids", {pick(ge)}}};
            else if (k == 17) c = {{"cmd", "sketch.unconstrain"}, {"constraint", pick(co)}};
            else if (k == 18 && !bo.empty()) { c = {{"cmd", "sketch.project"}, {"body", pick(bo)}, {"edges", {1 + R(12)}}}; if (R(2)) c["corners"] = {{X(), X(), X()}}; if (!R(3)) { c = {{"cmd", "sketch.project"}, {"body", pick(bo)}, {"cut", true}, {"solid", !R(2)}}; if (R(2)) c["faces"] = {1 + R(8)}; } }
            else if (k < 20) c = {{"cmd", "sketch.close"}};
            else if (k < 23) { c = {{"cmd", "sketch.begin"}, {"plane", R(2) ? "XY" : "XZ"}}; if (!bo.empty() && R(2)) { c["body"] = pick(bo); c["face"] = 1 + R(8); } if (!R(3)) { c["angle"] = ex(); if (R(2)) c["edge"] = 1 + R(12); } else if (!R(5)) c["points"] = {{X(), X(), X()}, {X(), X(), X()}, {X(), X(), X()}}; if (!R(3)) { if (R(2)) c["face2"] = 1 + R(8); else { c["across"] = 1 + R(12); if (!sk.empty() && R(2)) c["across_sketch"] = pick(sk); } if (R(2)) c["at"] = {X(), X(), X()}; }
                if (!sk.empty() && !R(3)) { if (R(2)) { c["copy"] = pick(sk); c["follow"] = R(2) > 0; } else { c["cmd"] = R(8) ? "sketch.set_plane" : "sketch.release"; c["sketch"] = pick(sk); if (!R(3)) c["turn"] = 90 * R(4); if (!R(3)) c["over"] = R(2) > 0; if (R(3)) c.erase("plane"); } } }
            else if (k < 27) { const char* t[] = {"pad", "pad", "pocket", "revolve", "sweep", "loft", "helix"}; c = {{"cmd", "feature.add"}, {"type", t[R(7)]}, {"pitch", ex()}, {"turns", "2.5"}, {"sketch", pick(sk)}, {"path", pick(sk)}, {"sketch2", pick(sk)}, {"length", ex()}, {"angle", R(2) ? "360" : "90"}, {"axis", -1 - R(2)}, {"reversed", !R(3)}, {"symmetric", !R(4)}}; if (!bo.empty() && !R(3)) { c.erase("length"); c["to_body"] = pick(bo); c["to_face"] = 1 + R(8); } 
                if (!R(3)) { const char* side[] = {"both", "one", "other"}; const bool rib = !R(3); c["type"] = rib ? "rib" : R(3) ? "pad" : "pocket"; c[rib ? "thickness" : "thin"] = R(3) ? "1.5" : ex(); c["thin_side"] = side[R(3)]; if (R(4)) c.erase("areas"); }
                if (c["type"] == "loft" && R(3)) { json l = json::array(); for (int j = 1 + R(4); j >= 0; --j) l.push_back(pick(sk)); c["sketches"] = l; c["smooth"] = R(2) > 0; c["closed"] = !R(3); }
                if (!R(3)) { const char* lean[] = {"2", "-2", "10", "-10", "30", "-45"}; c["taper"] = R(5) ? lean[R(6)] : ex(); if (R(2)) c["type"] = R(3) ? "pad" : "pocket"; if (!R(3)) c["length2"] = ex(); if (c["type"] == "pocket" && R(2)) c["through"] = true; } }
            else if (k == 27 && !R(4)) c = {{"cmd", "feature.add"}, {"type", "gear"}, {"module", R(3) ? "2" : ex()}, {"teeth", R(2) ? "12" : ex()}, {"height", ex()}, {"bore", R(2) ? "0" : ex()}, {"internal", !R(3)}, {"op", R(2) ? "new" : "add"}};
            else if (k == 27 && !R(4)) c = {{"cmd", "feature.add"}, {"type", R(2) ? "bolt" : "nut"}, {"diameter", R(3) ? "8" : ex()}, {"length", "12"}, {"clearance", R(3) ? "0.1" : ex()}, {"head", R(2) ? "round" : "hexagon"}, {"chamfer", R(2) > 0}, {"left", !R(2)}, {"op", R(2) ? "new" : "add"}};
            else if (k == 27) c = {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "w"}, {"z", "12"}, {"at", {X(), X(), 0}}, {"op", R(2) ? "new" : "add"}};
            else if (k == 28) { c = {{"cmd", "feature.add"}, {"type", R(2) ? "fillet" : "chamfer"}, {"body", pick(bo)}, {"edges", {1 + R(12)}}, {"radius", ex()}}; if (c["type"] == "chamfer" && R(2)) { c[R(2) ? "radius2" : "angle"] = ex(); c["flip"] = R(2) == 1; } }
            else if (k == 29) { const char* t[] = {"mirror", "polar", "path_pattern", "point_pattern"}; c = {{"cmd", "feature.add"}, {"type", t[R(4)]}, {"sketch", pick(sk)}, {"source", R(2) ? pick(fe) : 0}, {"path", pick(sk)}, {"reversed", !R(3)}, {"keep_direction", !R(3)}, {"count", "3"}, {"angle", "360"}, {"plane", "YZ"}}; }
            else if (k == 30) c = {{"cmd", "feature.add"}, {"type", "boolean"}, {"op", R(2) ? "cut" : "add"}, {"body", pick(bo)}, {"body2", pick(bo)}}, [&] { const char* w[] = {"x", "y", "z", "-x", "-y", "-z"}; if (c["op"] == "cut" && R(2)) c["clearance"] = R(3) ? "0.2" : ex(); if (c["op"] == "cut" && !R(3)) c["exit"] = w[R(6)]; }();
            else if (k == 31) c = {{"cmd", "feature.add"}, {"type", R(5) < 2 ? R(2) ? "remove_faces" : "move_faces" : R(3) ? R(2) ? "shell" : "draft" : "thread"}, {"distance", ex()}, {"pitch", "2"}, {"left", !R(2)}, {"body", pick(bo)}, {"faces", {1 + R(6)}}, {"thickness", "1"}, {"angle", ex()}, {"neutral_face", R(6)}};
            else if (k == 32) c = {{"cmd", "var.set"}, {"name", "w"}, {"expr", std::to_string(5 + R(30))}};
            else if (k == 33) { c = {{"cmd", "feature.edit"}, {"feature", pick(fe)}, {"length", ex()}, {"radius", ex()}}; if (!bo.empty() && !R(3)) c = {{"cmd", "feature.edit"}, {"feature", pick(fe)}, {"to_body", pick(bo)}, {"to_face", 1 + R(8)}}; }
            else if (k == 38) { const int f = pick(fe); s.exec({{"cmd", "feature.show_before"}, {"feature", f}}); if (R(2)) s.wait(); c = {{"cmd", "feature.edit"}, {"feature", f}, {R(3) ? "edges" : "faces", {1 + R(12), 1 + R(12)}}}; }
            else if (k == 39) c = {{"cmd", "history.marker"}, {"feature", R(2) ? pick(fe) : 0}};
            else if (k == 34) c = {{"cmd", "sketch.open"}, {"sketch", pick(sk)}};
            else if (k == 35) c = {{"cmd", "feature.add"}, {"type", "hole"}, {"sketch", pick(sk)}, {"diameter", ex()}, {"length", "8"}, {"through", !R(2)}};
            else if (k == 36) c = {{"cmd", "feature.move"}, {"feature", R(2) ? pick(fe) : pick(sk)}, {"before", R(2) ? pick(fe) : 0}};
            else c = {{"cmd", "feature.delete"}, {"feature", pick(fe)}, {"with_dependents", true}};
            if ((k >= 23 && k < 27) || (k == 33 && R(2))) if (R(2)) {   // Some areas of the sketch
                int sketch = 0; if (k < 27) sketch = c.value("sketch", 0); else for (auto& f : st["features"]) if (f["id"] == c["feature"]) sketch = f.value("sketch", 0);
                json a = s.exec({{"cmd", "sketch.areas"}, {"sketch", sketch}, {"feature", k < 27 ? 0 : c["feature"].get<int>()}}), v = json::array();
                if (a["ok"] == true) for (auto& q : a["areas"]) if (R(2)) v.push_back(q["at"]);
                if (!v.empty()) c["areas"] = v;
            }
            if (k == 29 && R(2)) c["op"] = "new";
            if (k == 30 && R(2)) c = {{"cmd", "feature.add"}, {"type", "copy"}, {"body", pick(bo)}, {"dx", ex()}, {"dz", ex()}, {"ry", ex()}};
            if (k >= 23 && k < 26 && R(2)) { for (auto* n : {"length2", "angle2", "gap", "gap2"}) if (R(2)) c[n] = ex(); if (!bo.empty() && !R(4)) { c["to_body2"] = pick(bo); c["to_face2"] = 1 + R(8); } }
            if (k == 35 && R(2)) { c["screw"] = R(2) ? "M3" : "M5"; if (R(2)) c["fit"] = R(2) ? "insert" : "fine"; if (R(2)) { c["nut"] = R(2) ? "end" : "start"; if (R(2)) c["nut_slot"] = ex(); if (R(2)) c["nut_offset"] = ex(); } c.erase("diameter"); }
            if (k == 28 && !R(3)) {   // Divides a solid
                c = {{"cmd", "feature.add"}, {"type", "split"}, {"body", pick(bo)}, {"keep", R(3) ? "both" : "front"}}; const int m = R(4);
                if (m == 0) c["sketch"] = pick(sk); else { c["distance"] = ex(); if (m == 1) { c["plane_body"] = pick(bo); c["plane_face"] = 1 + R(8); } else if (m == 2) c["plane_sketch"] = pick(sk); else c["plane"] = R(2) ? "XY" : "YZ"; }
            }
            if (k == 30 && !R(3)) { c = {{"cmd", "feature.add"}, {"type", "scale"}, {"body", pick(bo)}}; const char* at[] = {"center", "origin", "corner"}; const char* size[] = {"2", "0.5", "w/10", "1.5", "0", "-1"}; c["fixed"] = at[R(3)]; c["corner"] = {X(), X(), X()}; if (R(3)) c["factor"] = size[R(6)]; else { c["x"] = size[R(6)]; c["z"] = size[R(4)]; } }
            if (k == 27 && !bo.empty() && R(2)) {   // A solid on a solid
                json l = json::array(); for (int j = R(3); j >= 0; --j) l.push_back({{R(3) ? "face" : "edge", 1 + R(9)}, {R(3) ? "to_face" : "to_edge", 1 + R(9)}, {"flip", !R(3)}});
                c = {{"cmd", "feature.add"}, {"type", "place"}, {"body", pick(bo)}, {"to_body", pick(bo)}, {"pairs", l}}; for (auto* n : {"distance", "angle", "x"}) if (!R(3)) c[n] = ex();
            }
            if (!bo.empty() && !R(6)) { json q = {{"cmd", "solid.set"}, {"body", pick(bo)}, {"color", R(2) ? "#ff0000" : ""}, {"hidden", !R(2)}}; if (R(2)) q["print_face"] = R(9); s.exec(q); s.wait(); if (!R(3)) s.exec({{"cmd", "export"}, {"path", "/tmp/fuzz" + std::to_string(getpid()) + (R(2) ? ".obj" : ".stl")}}); if (R(2)) s.exec({{"cmd", "export"}, {"path", "/tmp/fuzz" + std::to_string(getpid()) + ".dxf"}, {"body", pick(bo)}, {"face", 1 + R(9)}}); }
            if (!R(8)) s.exec({{"cmd", "part_info"}, {"body", R(2) ? pick(bo) : 0}});
            if (bo.size() && !R(4)) s.exec({{"cmd", "measure_between"}, {"a", {{"body", pick(bo)}, {R(2) ? "face" : "edge", 1 + R(9)}}}, {"b", {{"body", pick(bo)}, {R(2) ? "face" : "edge", 1 + R(9)}}}});
            if (bo.size() && !R(4)) { json h = s.exec({{"cmd", "face.handle"}, {"body", pick(bo)}, {"face", 1 + R(9)}}); if (h["ok"] == true && !R(3)) { json e = h["edit"]; e[h["field"].get<std::string>()] = std::to_string(h["value"].get<double>() + h["scale"].get<double>() * X() / 10); s.exec(e); s.wait(); } }
            if (fe.size() && !R(4)) { s.exec({{"cmd", "feature.handle"}, {"feature", pick(fe)}}); s.exec({{"cmd", R(2) ? "face_info" : "edge_info"}, {"body", pick(bo)}, {"face", 1 + R(9)}, {"edge", 1 + R(9)}}); }
            {   // Pins, joints, the print plate, thin walls and the fit. Their own numbers keep the older seeds the same.
                std::mt19937 z(seed * 1000 + i + 500); auto Z = [&](int m) { return (int)(z() % m); }; auto one = [&](const std::vector<int>& v) { return v.empty() ? 0 : v[(size_t)Z((int)v.size())]; };
                std::vector<int> splits, pins, lids; for (auto& f : st["features"]) { if (f["type"] == "lid") lids.push_back(f["id"]); if (f["type"] == "split") splits.push_back(f["id"]); if (f["type"] == "pins") pins.push_back(f["id"]); }
                auto screwed = [&](json& q) {
                    const char *z3[] = {"M2", "M3", "M5"}, *in[] = {"thread", "insert", "nut"}, *top[] = {"none", "counterbore", "countersink"};
                    q["screw"] = z3[Z(3)]; q["post_fit"] = in[Z(3)]; q["head"] = top[Z(3)]; if (!Z(4)) q["post"] = ex(); if (!Z(4)) q["post_depth"] = ex();
                    json at = json::array(); for (int j = Z(4); j >= 0; --j) at.push_back({X() / 4, X() / 4}); if (Z(3)) q["places"] = "auto"; else q["places"] = at;
                };
                if (k == 38) {}   // The app shows an earlier solid now, so the command must stay.
                else if (!splits.empty() && !Z(3)) { const char *shape[] = {"round", "square", "dovetail"}, *on[] = {"back", "front", "loose"}; c = {{"cmd", "feature.add"}, {"type", "pins"}, {"split", one(splits)}, {"shape", shape[Z(3)]}, {"on", on[Z(3)]}, {"pin_size", Z(3) ? "2" : ex()}, {"pin_depth", Z(3) ? "2" : ex()}, {"pin_gap", Z(3) ? "0.1" : ex()}, {"places", Z(2) ? json("auto") : json{{X() / 4, X() / 4}, {X() / 4, X() / 4}}}}; k = 30; }
                else if (c.contains("sketch") && !Z(20)) { const char *fit[] = {"thread", "insert", "nut"}, *m[] = {"M2", "M3", "M8"}; c = {{"cmd", "feature.add"}, {"type", "screw_post"}, {"sketch", c["sketch"]}, {"height", Z(3) ? "12" : ex()}, {"post_fit", fit[Z(3)]}, {"screw", m[Z(3)]}}; if (!Z(3)) c["foot"] = ex(); if (!Z(3)) c["post"] = ex(); if (!Z(4)) c["post_depth"] = ex(); if (!Z(4)) c["nut_angle"] = ex(); k = 33; }
                else if (!Z(25)) { c = {{"cmd", "feature.add"}, {"type", "grid_box"}, {"columns", std::to_string(1 + Z(3))}, {"rows", Z(3) ? "1" : ex()}, {"units", Z(3) ? "3" : ex()}, {"spaces_x", Z(3) ? "2" : ex()}, {"at", {X(), X(), X()}}, {"op", Z(2) ? "new" : "add"}}; if (!Z(3)) c["kind"] = "plate"; for (auto* q : {"flat", "magnets"}) if (!Z(3)) c[q] = true; if (!Z(4)) c["wall"] = ex(); if (!Z(4)) c["floor"] = ex(); k = 33; }
                else if (bo.size() > 1 && !Z(6)) { c = {{"cmd", "feature.add"}, {"type", "hinge"}, {"body", one(bo)}, {"edges", {1 + Z(16)}}, {"diameter", Z(3) ? "3" : ex()}, {"clearance", Z(3) ? "0.2" : ex()}}; if (!Z(3)) c["count"] = ex(); if (!Z(3)) c["border"] = ex(); if (!Z(3)) c["touch"] = true; k = 33; }
                else if (!pins.empty() && !Z(4)) { c = {{"cmd", "feature.edit"}, {"feature", one(pins)}, {"pin_size", ex()}, {"places", "auto"}}; k = 33; }
                else if (!bo.empty() && !Z(15)) { const int b = one(bo); const char* o[] = {"none", "edge", "snap", "screws", "screws"}; c = {{"cmd", "feature.add"}, {"type", "lid"}, {"body", b}, {"plane_body", b}, {"plane_face", 1 + Z(8)}, {"kind", o[Z(5)]}, {"thickness", Z(3) ? "1.5" : ex()}, {"lip", Z(3) ? "3" : ex()}, {"lip_gap", Z(3) ? "0.2" : ex()}}; if (!Z(3)) c["distance"] = ex(); k = 33;
                    if (c["kind"] == "screws") screwed(c); }
                else if (!lids.empty() && !Z(3)) { c = {{"cmd", "feature.edit"}, {"feature", one(lids)}}; screwed(c); if (!Z(4)) c["kind"] = Z(2) ? "screws" : "edge"; s.exec({{"cmd", "pins.info"}, {"feature", c["feature"]}}); k = 33; }
                if (!bo.empty() && !Z(4)) {
                    s.exec({{"cmd", "joint.set"}, {"body", one(bo)}, {"to", one(bo)}, {"on", one(bo)}, {Z(2) ? "face" : "edge", 1 + Z(12)}, {"kind", Z(2) ? "hinge" : Z(2) ? "slide" : "cylinder"}}); json v = json::object(); int j = 0;
                    if (const json now = s.state(); now.contains("joints")) for (auto& q : now["joints"]) { j = q["id"]; v[std::to_string(j)] = {Z(360), Z(40) - 20}; }
                    if (j) s.exec({{"cmd", "joint.move"}, {"values", v}, {"joint", j}, {"angle", Z(360)}, {"touch", Z(2) > 0}}); if (j && !Z(5)) s.exec({{"cmd", "joint.delete"}, {"joint", j}});
                }
                if (!bo.empty() && !Z(6)) { s.exec({{"cmd", "plate.objects"}}); s.exec({{"cmd", "plate.arrange"}, {"width", 50 + Z(200)}, {"depth", 180}, {"gap", Z(10)}, {"copies", {{std::to_string(one(bo)), Z(8)}}}}); if (!Z(3)) s.exec({{"cmd", "plate.clear"}}); }
                if (!bo.empty() && !Z(6)) { s.exec({{"cmd", "thin.start"}, {"limit", 0.1 * (1 + Z(30))}}); if (Z(2)) s.exec({{"cmd", "thin.state"}}); if (Z(2)) s.exec({{"cmd", "thin.stop"}}); }
                if (!bo.empty() && !Z(8)) { s.exec({{"cmd", "fit.start"}, {"gap", "0.3"}}); if (Z(2)) s.exec({{"cmd", "fit.state"}}); }
            }
            if (std::mt19937 z(seed * 1000 + i + 700); !sk.empty() && z() % 3 == 0) {   // Pictures on the sketches. Their own numbers keep the older seeds the same.
                auto Z = [&](int m) { return (int)(z() % m); }; auto F = [&] { return Z(10) ? Z(2001) / 100.0 - 10 : Z(2) ? 0.0 : 1e7; }; json q = {{"sketch", sk[(size_t)Z((int)sk.size())]}};
                for (int n = Z(4); n >= 0; --n) {
                    json h = q; const int m = Z(6);
                    if (m == 0) { h["cmd"] = "picture.set"; h["data"] = "QUJDREVG"; h["width"] = 50 + Z(200); h["height"] = 40 + Z(100); if (Z(2)) h["camera"] = {F() / 10, F() / 10, Z(30) / 10.0}; }
                    else if (m == 1) { h["cmd"] = "picture.set"; for (auto* w : {"x", "y", "width", "height", "angle", "strength"}) if (!Z(3)) h[w] = F(); if (!Z(3)) h["hidden"] = Z(2) > 0; if (!Z(3)) h["sizes"] = {{{"at", {F(), F(), F(), F()}}, {"circle", Z(2) > 0}, {"real", F()}, {"use", Z(2) > 0}}}; }
                    else if (m == 2) { h["cmd"] = "picture.copy"; h["distance"] = ex(); }
                    else if (m == 3) { const char* w[] = {"move", "size", "level"}; h["cmd"] = "picture.fit"; h["how"] = w[Z(3)]; h["a"] = {F(), F()}; h["b"] = {F(), F()}; h["distance"] = ex(); }
                    else h["cmd"] = m == 4 && !Z(4) ? "picture.delete" : "picture.get";
                    const auto text = [&] { s.wait(); json v = s.state(); return v["features"].dump() + v.value("pictures", json()).dump() + v["variables"].dump(); }; const std::string was = text(); const json a = s.exec(h);
                    if (getenv("TRACE")) std::printf("%d/%d %s %s\n", seed, i, h.dump().c_str(), a["ok"] == true ? "" : a.value("error", "").c_str());
                    const bool write = h["cmd"] != "picture.get"; if (a["ok"] == false) errors[a["error"]]++; if ((a["ok"] == false || !write) && was != text()) { ++bad; std::printf("changed by an error: seed %d step %d %s\n", seed, i, h.dump().c_str()); }
                    if (a["ok"] == true && write && was != text()) { const std::string now = text(); s.exec({{"cmd", "group.end"}}); s.exec({{"cmd", "undo"}}); if (text() != was) { ++bad; std::printf("incorrect undo: seed %d step %d %s\n", seed, i, h.dump().c_str()); } s.exec({{"cmd", "redo"}}); if (text() != now) { ++bad; std::printf("incorrect redo: seed %d step %d %s\n", seed, i, h.dump().c_str()); } }
                }
            }
            if (const std::string t = c.value("type", ""); t == "sweep" || t == "path_pattern") {   // A path of edges, and the options of a sweep. Its own numbers keep the older seeds the same.
                std::mt19937 z(seed * 1000 + i); auto Z = [&](int m) { return (int)(z() % m); };
                if (!bo.empty() && Z(2)) { c.erase("path"); const int b = bo[(size_t)Z((int)bo.size())]; json e = {1 + Z(16)}; if (Z(2)) { json g = s.exec({{"cmd", "edge_group"}, {"body", b}, {"edges", e}}); if (g["ok"] == true) e = g["edges"]; } if (!Z(3)) e.push_back(1 + Z(16)); c["path_body"] = b; c["path_edges"] = e; }
                if (t == "sweep" && !Z(3)) {   // A pipe in place of the sweep
                    json w = json::array(); for (int k = 2 + Z(4); k > 0; --k) { const int b = bo.empty() ? 0 : bo[(size_t)Z((int)bo.size())]; if (b && !Z(4)) w.push_back({{"edge", 1 + Z(12)}, {"body", b}}); else if (b && !Z(3)) w.push_back({{"corner", {Z(40) - 20, Z(40) - 20, Z(40) - 20}}, {"body", b}}); else w.push_back({Z(60) - 30, Z(60) - 30, Z(60) - 30}); }
                    const json op = c.value("op", json()), sk = c.value("sketch", json()); c = {{"cmd", "feature.add"}, {"type", "pipe"}, {"points", w}, {"diameter", std::to_string(1 + Z(5))}}; if (!op.is_null()) c["op"] = op; if (!Z(3)) c["bend"] = std::to_string(1 + Z(8)); if (!Z(3)) c["smooth"] = true; if (!Z(3)) c["wall"] = "0.4"; if (!Z(4) && !sk.is_null()) c["sketch"] = sk;
                } else if (t == "sweep" && !Z(3)) {   // A pattern that fills a face or a sketch
                    const char* o[] = {"honeycomb", "round", "slot", "diamond", "grip"}; const json sk = c.value("sketch", json()); c = {{"cmd", "feature.add"}, {"type", "fill"}, {"shape", o[Z(5)]}, {"size", std::to_string(3 + Z(8))}, {"wall", std::to_string(1 + Z(3))}, {"border", std::to_string(Z(5))}};
                    if (!bo.empty() && Z(3)) { c["body"] = bo[(size_t)Z((int)bo.size())]; c["faces"] = {1 + Z(8)}; } else c["sketch"] = sk; if (Z(2)) c["through"] = true; else c["depth"] = std::to_string(Z(12) - 4); if (Z(2)) c["partial"] = true; if (!Z(3)) c["angle"] = std::to_string(15 * Z(8));
                } else if (t == "sweep" && !Z(3) && !bo.empty()) {   // A sketch on a round face
                    c = {{"cmd", "feature.add"}, {"type", "wrap"}, {"sketch", c.value("sketch", json())}, {"body", bo[(size_t)Z((int)bo.size())]}, {"faces", {1 + Z(8)}}, {"height", std::to_string(0.5 * (1 + Z(8)))}}; if (Z(2)) c["op"] = "cut";
                } else if (t == "sweep") { const char* o[] = {"path", "fixed", "upright"}; if (!Z(3)) c["orientation"] = o[Z(3)]; if (!Z(3)) c["twist"] = std::to_string(30 * (Z(30) - 15)); if (!Z(3)) c["scale_end"] = std::to_string(0.25 * (1 + Z(12))); }
            }
            log.push_back(c); if (getenv("TRACE")) { std::printf("%d/%d %s\n", seed, i, c.dump().c_str()); std::fflush(stdout); }
            s.wait();   // Some values in the state come from the solids.
            std::string before = s.state()["features"].dump() + s.state()["variables"].dump() + s.state()["sketches"].dump();
            if (getenv("STOP")) {   // How long does Undo wait for a slow command?
                const json r = s.exec(c); const auto now = [] { return std::chrono::steady_clock::now(); }; const auto t = now(); while (now() - t < std::chrono::milliseconds(300) && s.calculating() > 0) std::this_thread::sleep_for(std::chrono::milliseconds(5));
                if (r["ok"] == true && s.calculating() > 0) { const auto u = now(); s.exec({{"cmd", "undo"}}); s.wait(); const double ms = std::chrono::duration<double, std::milli>(now() - u).count(); worst = std::max(worst, ms); ++stops; if (ms > 500) std::printf("stop: seed %d step %d %.0f ms %s\n", seed, i, ms, c.dump().substr(0, 300).c_str()); }
                ++done; continue;
            }
            auto t = std::chrono::steady_clock::now(); json q = s.exec(c); auto res = s.wait(); double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
            if (getenv("TRACE")) { std::printf("%d %d %s %s bodies:", i, k, q["ok"].dump().c_str(), (c.dump().substr(0, 260) + " " + q.value("error", "")).c_str()); for (auto& [id, b] : res->bodies) std::printf(" %d=%.6g", id, volume(b.shape)); std::printf("\n"); }
            ++done; okay += q["ok"] == true; if (q["ok"] == false) errors[q["error"]]++; for (auto& [id, e] : res->errors) errors["F: " + e]++;
            if (k == 38) s.exec({{"cmd", "feature.show_before"}, {"feature", 0}});
            if (ms > worst) { worst = ms; if (ms > 1500) std::printf("slow: seed %d step %d %.0f ms %s\n", seed, i, ms, c.dump().c_str()); }
            if (q["ok"] == false && before != s.state()["features"].dump() + s.state()["variables"].dump() + s.state()["sketches"].dump()) { json z = s.state(); if (before.size() != (z["features"].dump() + z["variables"].dump() + z["sketches"].dump()).size()) { ++bad; std::printf("changed by an error: seed %d step %d %s\n", seed, i, c.dump().c_str()); } }
            auto fault = [&](const std::string& what) { if (!bad++) s.exec({{"cmd", "save"}, {"path", "/tmp/fault" + std::to_string(seed) + ".vrcad"}});   // The part at the first fault
                std::printf("%s: seed %d step %d %s\n", what.c_str(), seed, i, c.dump().substr(0, 400).c_str()); };
            if (getenv("DEEP") && k != 38 && !(q["ok"] == false)) {   // Slow: examines each solid, and compares it with a new calculation of the saved part and with undo and redo
                for (auto& [id, b] : res->bodies) {
                    const double v = volume(b.shape); if (!BRepCheck_Analyzer(b.shape).IsValid()) fault("not valid: body " + std::to_string(id)); if (!(v > 0)) fault("no volume: body " + std::to_string(id));
                    double m = 0; auto& P = b.mesh->pos; auto at = [&](int n, int x) { return (double)P[3 * (size_t)n + (size_t)x]; };
                    for (size_t j = 0; j + 2 < b.mesh->tri.size(); j += 3) { int a0 = b.mesh->tri[j], a1 = b.mesh->tri[j + 1], a2 = b.mesh->tri[j + 2]; m += (at(a0, 0) * (at(a1, 1) * at(a2, 2) - at(a1, 2) * at(a2, 1)) - at(a0, 1) * (at(a1, 0) * at(a2, 2) - at(a1, 2) * at(a2, 0)) + at(a0, 2) * (at(a1, 0) * at(a2, 1) - at(a1, 1) * at(a2, 0))) / 6; }
                    if (std::fabs(m - v) > 0.05 * v + 0.5 && std::fabs(m - exactVolume(b.shape)) > 0.05 * v + 0.5) fault("mesh volume " + std::to_string(m) + " solid " + std::to_string(v) + " body " + std::to_string(id));
                }
                auto same = [&](const Result& x, const Result& y) {
                    if (x.errors != y.errors) { for (auto* z : {&x, &y}) { std::printf("  errors:"); for (auto& [n, e] : z->errors) std::printf(" %d %s;", n, e.c_str()); std::printf("\n"); } return std::string("errors"); }
                    if (x.bodies.size() != y.bodies.size()) return std::string("number of bodies");
                    for (auto& [n, b] : x.bodies) { auto it = y.bodies.find(n); if (it == y.bodies.end()) return std::string("body id"); const double v = volume(b.shape), w = volume(it->second.shape); if (std::fabs(v - w) > 1e-3 * (1 + std::fabs(v))) return "volume of " + std::to_string(n) + ": " + std::to_string(v) + " " + std::to_string(w); }
                    return std::string();
                };
                if (!R(3)) { s.exec({{"cmd", "group.end"}}); auto now = s.wait(); s.state(); std::string path = "/tmp/deep" + std::to_string(first) + ".vrcad"; s.exec({{"cmd", "save"}, {"path", path}}); Session n; if (n.exec({{"cmd", "load"}, {"path", path}})["ok"] != true) fault("load failed"); else if (auto e = same(*now, *n.wait()); !e.empty()) fault("different after load, " + e); }
                if (!R(3)) { s.exec({{"cmd", "group.end"}}); auto now = s.wait(); int n = 1 + R(3), m = 0; for (int j = 0; j < n; ++j) m += s.exec({{"cmd", "undo"}})["ok"] == true; if (R(2)) s.wait(); for (int j = 0; j < m; ++j) s.exec({{"cmd", "redo"}}); if (auto e = same(*now, *s.wait()); !e.empty()) fault("different after redo, " + e); }
            }
            for (auto& [id, b] : res->bodies) if (b.mesh->tri.empty()) { ++bad; std::printf("empty mesh: seed %d step %d %s\n", seed, i, c.dump().c_str()); }
        }
        s.exec({{"cmd", "group.end"}});   // The solids wait during a drag. This is the end of the drag.
        // Save, load, and undo all steps.
        std::string path = "/tmp/fuzz" + std::to_string(first) + ".vrcad"; s.exec({{"cmd", "save"}, {"path", path}}); Session b; if (b.exec({{"cmd", "load"}, {"path", path}})["ok"] != true) { ++bad; std::printf("load failed: seed %d\n", seed); }
        if (getenv("DEEP")) for (const char* f : {"step", "brep", "iges", "stl", "3mf", "obj"}) for (auto& [id, x] : b.wait()->bodies) {   // Each solid in each file format, and then its import
            const std::string file = "/tmp/deep" + std::to_string(first) + "." + f; auto say = [&](const std::string& what) { ++bad; std::printf("%s: seed %d body %d: %s\n", f, seed, id, what.c_str()); };
            auto t = std::chrono::steady_clock::now(); json e = b.exec({{"cmd", "export"}, {"path", file}, {"body", id}}); if (e["ok"] != true) { if (e.dump().find("print side") == std::string::npos) say("export: " + e.dump()); continue; }
            Session n; e = n.exec({{"cmd", "import"}, {"path", file}}); if (e["ok"] != true) { if (e.dump().find("The maximum is") == std::string::npos) say("import: " + e.dump()); continue; }
            auto r = n.wait(); double v = volume(x.shape), w = 0; for (auto& [j, y] : r->bodies) w += volume(y.shape); bool large = false; for (auto& [j, y] : r->errors) if (y.find("The maximum is") != std::string::npos) large = true; else say(y); if (large) continue;
            const bool mesh = f[0] != 'b' && std::string(f) != "step" && std::string(f) != "iges"; if (r->errors.empty() && std::fabs(v - w) > (mesh ? 0.03 : 1e-3) * v + 0.1) say("volume " + std::to_string(v) + " file " + std::to_string(w));
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(); if (ms > 5000) std::printf("slow file %s: seed %d body %d %.0f ms\n", f, seed, id, ms);
        }
        double va = 0, vb = 0; for (auto& [i, x] : s.wait()->bodies) va += volume(x.shape); for (auto& [i, x] : b.wait()->bodies) vb += volume(x.shape);
        if (std::fabs(va - vb) > 1e-4 * (1 + std::fabs(va))) { ++bad; std::printf("different after load: seed %d %g %g\n", seed, va, vb); for (auto* r : {&s, &b}) { std::printf(" errors:"); for (auto& [i, e] : r->wait()->errors) std::printf(" %d %s;", i, e.c_str()); std::printf("\n"); } }
        while (s.exec({{"cmd", "undo"}})["ok"] == true) {} if (!s.state()["features"].empty()) { ++bad; std::printf("undo failed: seed %d\n", seed); }
    }
    if (stops) std::printf("%ld times Undo stopped a command\n", stops);
    std::printf("%ld commands, %ld correct, %d faults, slowest %.0f ms\n", done, okay, bad, worst);
    if (getenv("ERRORS")) for (auto& [e, c] : errors) std::printf("%5d %s\n", c, e.c_str());
    return bad ? 1 : 0;
}
