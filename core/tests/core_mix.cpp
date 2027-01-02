// SPDX-License-Identifier: LGPL-2.1-or-later
// Puts random features on useful solids: a wrapped shape, a pattern, a hinge, a grid box, a draft, booleans and patterns together.
// After each feature it examines each solid and the direction of the change of the volume, and then undo, redo, variables and files.
// Seeds from 100000 also use balls, rings, gears, bolts, turned solids, line patterns and more edges. Seeds from 200000 also use lofts, sweeps, pipes, springs, ribs and patterns along a path or at points. The smaller seeds always give the same parts as before.
// Usage: core_mix <first seed> <number of seeds> [steps]    TRACE=1 shows the commands. USED=1 shows the errors of the features.
// After a fault, the part is in /tmp/mix_fault<seed>.vrcad.
#include "session.h"
#include <array>
#include <BRepCheck_Analyzer.hxx>
#include <Bnd_Box.hxx>
#include <BRepBndLib.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <unistd.h>
#include <chrono>
#include <cstdio>
#include <random>
using namespace vrcad;
int main(int n, char** a) {
    const int first = n > 1 ? atoi(a[1]) : 1, count = n > 2 ? atoi(a[2]) : 10, steps = n > 3 ? atoi(a[3]) : 14; int bad = 0; long done = 0; double worst = 0; std::map<std::string, std::map<std::string, int>> used;
    for (int seed = first; seed < first + count; ++seed) {
        std::mt19937 r((unsigned)seed); auto R = [&](int m) { return (int)(r() % (unsigned)m); }; auto U = [&](double p, double q) { return p + (q - p) * R(101) / 100; }; auto T = [](double v) { char b[40]; std::snprintf(b, 40, "%.3g", v); return std::string(b); };
        const bool more = seed >= 100000, paths = seed >= 200000; Session s; int step = 0; bool broken = false; json last; const std::string file = "/tmp/mix" + std::to_string(getpid()) + ".vrcad";
        auto fault = [&](const std::string& t) { if (!bad++ || !broken) s.exec({{"cmd", "save"}, {"path", "/tmp/mix_fault" + std::to_string(seed) + ".vrcad"}}); broken = true; std::printf("FAULT seed %d step %d: %s | %s\n", seed, step, t.c_str(), last.dump().substr(0, 500).c_str()); std::fflush(stdout); };
        auto run = [&](const json& c) { if (getenv("TRACE")) { std::printf("%d/%d %s\n", seed, step, c.dump().substr(0, 400).c_str()); std::fflush(stdout); } return s.exec(c); };
        std::vector<std::pair<TopoDS_Shape, double>> known;   // The exact volume of a gear or a bolt is slow. A solid that did not change keeps its volume.
        auto size = [&](const TopoDS_Shape& q) { for (auto& [x, v] : known) if (x.IsEqual(q)) return v; known.emplace_back(q, exactVolume(q)); return known.back().second; };
        auto bounds = [](const TopoDS_Shape& q) { Bnd_Box x; BRepBndLib::Add(q, x); std::array<double, 6> v{}; x.Get(v[0], v[1], v[2], v[3], v[4], v[5]); return v; };
        auto sizes = [&] { std::map<int, double> v; auto q = s.wait(); for (auto& [id, b] : q->bodies) v[id] = size(b.shape); return v; };
        auto near = [](const std::map<int, double>& x, const std::map<int, double>& y) { if (x.size() != y.size()) return false; for (auto& [i, v] : x) { auto k = y.find(i); if (k == y.end() || std::fabs(k->second - v) > 1e-4 * (1 + std::fabs(v))) return false; } return true; };
        auto list = [](const std::map<int, double>& x) { std::string t; for (auto& [i, v] : x) t += std::to_string(i) + "=" + std::to_string(v) + " "; return t; };
        run({{"cmd", "var.set"}, {"name", "w"}, {"expr", "1"}});
        auto base = [&](double x) {   // A useful solid
            json c; if (paths && R(2)) { const int m = R(4); auto sketch = [&](const char* plane, const json& offset, const std::vector<json>& l) { json q = {{"cmd", "sketch.begin"}, {"plane", plane}}; if (!offset.is_null()) q["offset"] = offset; const int k = run(q).value("sketch", 0); for (json i : l) { i["cmd"] = "sketch.add"; run(i); } run({{"cmd", "sketch.close"}}); return k; };
                auto outline = [&](double w) -> json { const int z = R(3); if (z == 0) return {{"kind", "circle"}, {"points", {{x, 0}}}, {"radius", T(w)}}; if (z == 1) return {{"kind", "rect"}, {"points", {{x - w, -w}, {x + w, w}}}}; return {{"kind", "polygon"}, {"points", {{x, 0}, {x + w, 0.3 * w}}}, {"sides", 3 + R(5)}}; };
                if (m == 0) { const int a = sketch("XY", nullptr, {outline(U(6, 16))}), b = sketch("XY", T(U(10, 30)), {outline(U(4, 14))}); c = {{"type", "loft"}, {"sketch", a}, {"sketch2", b}}; }
                else if (m == 1) { const int a = sketch("XY", nullptr, {outline(U(2, 7))}); std::vector<json> l; const double h = U(15, 30); if (R(2)) l = {{{"kind", "spline"}, {"points", {{x, 0}, {x + U(-4, 8), h / 2}, {x + U(0, 12), h}}}}}; else l = {{{"kind", "line"}, {"points", {{x, 0}, {x, h}}}}, {{"kind", "line"}, {"points", {{x, h}, {x + h, h + U(0, 10)}}}}}; c = {{"type", "sweep"}, {"sketch", a}, {"path", sketch("XZ", nullptr, l)}}; }
                else if (m == 2) { json p = {{x, 0, 5}}; for (int i = 2 + R(3); i > 0; --i) { json q = p.back(); q[(size_t)R(3)] = q[(size_t)R(3)].get<double>() + (R(2) ? 1 : -1) * U(10, 25); if (q != p.back()) p.push_back(q); } c = {{"type", "pipe"}, {"points", p}, {"diameter", T(U(3, 9))}}; if (R(2)) c["bend"] = T(U(3, 6)); if (R(3) == 0) c["wall"] = "1"; }
                else { const double w = U(8, 16), q = U(1, 2.5); c = {{"type", "helix"}, {"sketch", sketch("XZ", nullptr, {{{"kind", "circle"}, {"points", {{w, 0}}}, {"radius", T(q)}}})}, {"axis", -2}, {"pitch", T(q * U(2.3, 4))}, {"turns", T(U(1, 4))}}; }
                c["cmd"] = "feature.add"; c["op"] = "new"; return c; }
            if (more && R(2)) { const int m = R(5);
                if (m == 0) c = {{"type", "sphere"}, {"radius", T(U(8, 18))}};
                else if (m == 1) c = {{"type", "torus"}, {"radius", T(U(12, 22))}, {"radius2", T(U(3, 9))}};
                else if (m == 2) { c = {{"type", "gear"}, {"module", T(U(1, 2.5))}, {"teeth", T(10 + R(16))}, {"height", T(U(4, 12))}}; if (R(2)) c["bore"] = T(U(3, 6)); }
                else if (m == 3) c = {{"type", "bolt"}, {"diameter", std::array<const char*, 3>{"6", "8", "10"}[(size_t)R(3)]}, {"length", T(U(10, 25))}};
                else {   // A turned solid
                    const int sk = run({{"cmd", "sketch.begin"}, {"plane", "XZ"}}).value("sketch", 0); const double w = U(8, 20), h = U(8, 25), i = R(2) ? 0 : U(1, 5); json pts = {{i, 0}, {w, 0}, {w, h / 3}, {w * 0.7, h / 2}, {w * 0.7, h}, {i, h}, {i, 0}};
                    for (size_t j = 0; j + 1 < pts.size(); ++j) run({{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {pts[j], pts[j + 1]}}}); run({{"cmd", "sketch.close"}}); c = {{"type", "revolve"}, {"sketch", sk}, {"axis", -2}, {"angle", R(3) ? "360" : T(U(60, 300))}};
                }
                c["cmd"] = "feature.add"; c["op"] = "new"; if (m < 4) c["at"] = {x, 0, 0}; return c; }
            const int k = R(6);
            if (k == 0) c = {{"type", "box"}, {"x", T(U(25, 50))}, {"y", T(U(20, 45))}, {"z", T(U(10, 30))}};
            else if (k < 3) c = {{"type", "cylinder"}, {"radius", T(U(8, 20))}, {"height", T(U(15, 40))}};
            else if (k == 3) c = {{"type", "cone"}, {"radius", T(U(12, 20))}, {"radius2", T(U(6, 11))}, {"height", T(U(15, 35))}};
            else if (k == 4) c = {{"type", "grid_box"}, {"columns", T(1 + R(2))}, {"rows", "1"}, {"units", T(2 + R(3))}, {"spaces_x", T(1 + R(3))}, {"magnets", R(2) > 0}, {"kind", R(4) ? "box" : "plate"}};
            else {
                const int sk = run({{"cmd", "sketch.begin"}, {"plane", "XY"}}).value("sketch", 0); const char* z[] = {"rect_center", "slot", "polygon", "circle"}; const char* q = z[R(4)]; json l = {{"cmd", "sketch.add"}, {"kind", q}, {"points", {{x, 0}, {x + U(10, 16), std::string(q) == "slot" ? 0 : U(8, 14)}}}, {"radius", T(U(5, 9))}, {"sides", 3 + R(5)}}; run(l); run({{"cmd", "sketch.close"}});
                c = {{"type", "pad"}, {"sketch", sk}, {"length", T(U(10, 30))}}; if (R(2)) c["taper"] = T(U(-8, 15));
            }
            c["cmd"] = "feature.add"; c["op"] = "new"; if (k < 5) c["at"] = {x, 0, 0}; return c;
        };
        for (step = 0; step < steps; ++step) {
            auto before = s.wait(); const auto v0 = sizes(); const auto e0 = before->errors; std::vector<int> bodies; for (auto& [id, b] : before->bodies) bodies.push_back(id);
            json c; int sign = 0, touched = 0;   // sign: 1 adds material, -1 removes it
            if (bodies.empty() || (bodies.size() < 3 && R(5) == 0)) c = base(bodies.empty() || R(2) ? 0 : U(-25, 25));
            else {
                const int b = bodies[(size_t)R((int)bodies.size())]; const TopoDS_Shape q = before->bodies.at(b).shape; TopTools_IndexedMapOfShape F, E; TopExp::MapShapes(q, TopAbs_FACE, F); TopExp::MapShapes(q, TopAbs_EDGE, E); touched = b;
                std::vector<int> flat, round; for (int i = 1; i <= F.Extent() && i < 400; ++i) { const FaceInfo f = faceInfo(q, i); if (f.area < 30) continue; if (f.kind == "plane") flat.push_back(i); else if (f.kind == "cylinder" || f.kind == "cone") round.push_back(i); }
                auto any = [&](const std::vector<int>& l) { return l[(size_t)R((int)l.size())]; }; const int k = paths && R(5) == 0 ? 31 + R(3) : more && R(3) == 0 ? 25 + R(6) : R(25);
                auto draw = [&](int face, double size) {   // A sketch with a small shape or a text on a face
                    json g = {{"cmd", "sketch.begin"}, {"body", b}, {"face", face}}; if (R(2)) g["angle"] = T(R(360)); const int sk = run(g).value("sketch", 0); if (!sk) return 0; const double x = U(-2, 2), y = U(-2, 2);
                    const int m = R(5); if (m == 0) run({{"cmd", "sketch.add"}, {"kind", "text"}, {"points", {{x, y}}}, {"text", R(2) ? "B8" : "OK"}, {"height", T(size)}, {"radius", T(size)}}); else if (m == 1) run({{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{x, y}}}, {"radius", T(size / 2)}}); else if (m == 2) run({{"cmd", "sketch.add"}, {"kind", "polygon"}, {"points", {{x, y}, {x + size / 2, y}}}, {"sides", 3 + R(5)}});
                    else if (m == 3) { run({{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{x, y}}}, {"radius", T(size / 2)}}); run({{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{x, y}}}, {"radius", T(size / 4)}}); } else run({{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{x - size / 2, y - size / 3}, {x + size / 2, y + size / 3}}}});
                    run({{"cmd", "sketch.close"}}); return sk; };
                if (k < 3 && !round.empty()) { const int f = any(round); const int sk = draw(f, U(3, 10)); sign = R(2) ? 1 : -1; c = {{"type", "wrap"}, {"sketch", sk}, {"body", b}, {"faces", {f}}, {"height", R(4) ? T(U(0.4, 2.5)) : "w"}, {"op", sign > 0 ? "add" : "cut"}}; }
                else if (k < 6) { const bool on = !round.empty() && R(3); if (!on && flat.empty()) continue; const char* o[] = {"honeycomb", "round", "slot", "diamond", "grip"}; c = {{"type", "fill"}, {"body", b}, {"faces", {on ? any(round) : any(flat)}}, {"shape", o[R(5)]}, {"size", T(U(4, 9))}, {"wall", T(U(1, 3))}, {"border", T(U(0.5, 3))}}; if (R(3) == 0) c["through"] = true; else { const double d = U(0.4, 2); sign = R(3) ? -1 : 1; c["depth"] = T(sign < 0 ? d : -d); } if (R(3) == 0) c["partial"] = true; if (R(3) == 0) c["angle"] = T(R(90)); if (!sign) sign = -1; }
                else if (k == 6) { c = {{"type", "split"}, {"body", b}, {"plane", "XY"}, {"distance", T(U(3, 12))}}; }
                else if (k == 7) { if (flat.empty()) continue; c = {{"type", "draft"}, {"body", b}, {"faces", {any(R(2) && !round.empty() ? round : flat)}}, {"angle", T(U(-8, 8))}, {"neutral_face", R(2) ? any(flat) : 0}}; }
                else if (k == 8 && bodies.size() > 1) { int d = bodies[(size_t)R((int)bodies.size())]; if (d == b) continue; const bool cut = R(2); sign = cut ? -1 : 0; c = {{"type", "boolean"}, {"op", cut ? "cut" : "add"}, {"body", b}, {"body2", d}}; if (cut && R(2)) c["clearance"] = "0.2"; }
                else if (k < 11) {   // A hinge: a straight edge that touches a different solid
                    std::map<int, TopoDS_Shape> others; for (auto& [id, x] : before->bodies) if (id != b) others[id] = x.shape;
                    std::vector<int> e; for (int i = 1; i <= E.Extent() && i < 300 && !others.empty(); ++i) { EdgeSig g; try { g = edgeSig(q, i); } catch (const KernelError&) { continue; } if (std::fabs(2 * g.radius - g.length) < 1e-9 && g.length > 8 && hingeMate(q, i, others)) e.push_back(i); } if (e.empty()) continue;
                    c = {{"type", "hinge"}, {"body", b}, {"edges", {any(e)}}, {"diameter", T(U(3, 7))}}; if (R(3) == 0) c["clearance"] = "0.2"; if (R(3) == 0) c["touch"] = true; if (R(4) == 0) c["border"] = "2"; }
                else if (k == 11) { c = {{"type", R(2) ? "fillet" : "chamfer"}, {"body", b}, {"edges", {1 + R(E.Extent())}}, {"radius", T(U(0.3, 2))}}; }
                else if (k == 12 && !flat.empty()) { c = {{"type", "shell"}, {"body", b}, {"faces", {any(flat)}}, {"thickness", T(U(1, 2.5))}}; sign = -1; }
                else if (k == 13) { c = {{"type", R(2) ? "mirror" : "polar"}, {"source", 0}, {"body", b}, {"plane", R(2) ? "YZ" : "XZ"}, {"count", "3"}, {"angle", "360"}}; if (const json st = s.state(); !st["features"].empty() && R(3)) c["source"] = st["features"].back()["id"]; }
                else if (k == 14) { c = {{"type", "remove_faces"}, {"body", b}, {"faces", {1 + R(F.Extent())}}}; }
                else if (k == 15 && !flat.empty()) { c = {{"type", "lid"}, {"body", b}, {"plane_body", b}, {"plane_face", any(flat)}, {"kind", std::array<const char*, 3>{"edge", "snap", "clips"}[(size_t)R(3)]}, {"distance", "5"}}; if (R(4) == 0) { c["kind"] = "screws"; c["post_fit"] = std::array<const char*, 3>{"thread", "insert", "nut"}[(size_t)R(3)]; c["thickness"] = "3"; } if (c["kind"] == "clips" && R(2)) c["clip_hidden"] = true; if (R(2)) c.erase("distance"); }   // Without "distance", a face with an opening gets a plate.
                else if (k < 18 && !flat.empty()) {   // Holes at each corner of a face, or one in the middle
                    const int f = any(flat); const FaceCorners q2 = faceCorners(q, f); const int sk = run({{"cmd", "sketch.begin"}, {"body", b}, {"face", f}}).value("sketch", 0); if (!sk) continue; const double d = U(2, 6); int n = 0;
                    for (auto& x : q2.corners) if (n < 8 && d < q2.most) { const double j = d / (1 + x.inA.x * x.inB.x + x.inA.y * x.inB.y); run({{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {{x.at.x + (x.inA.x + x.inB.x) * j, x.at.y + (x.inA.y + x.inB.y) * j}}}}); ++n; }
                    if (!n) run({{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {{0, 0}}}}); run({{"cmd", "sketch.close"}}); sign = -1; c = {{"type", "hole"}, {"sketch", sk}, {"body", b}, {"length", T(U(2, 15))}}; if (R(3) == 0) { c.erase("length"); c["through"] = true; }
                    const int m = R(5); if (m == 0) c["diameter"] = T(U(1, 5)); else { c["screw"] = std::array<const char*, 3>{"M2", "M3", "M4"}[(size_t)R(3)]; if (m == 2) c["fit"] = "thread"; else if (m == 3) { c["fit"] = "insert"; c.erase("length"); c.erase("through"); } else if (m == 4) c["nut"] = R(2) ? "start" : "end"; }
                }
                else if (k == 24 && !flat.empty()) {   // Posts for screws, also at a wall
                    const int f = any(flat), sk = run({{"cmd", "sketch.begin"}, {"body", b}, {"face", f}}).value("sketch", 0); if (!sk) continue; for (int j = R(4); j >= 0; --j) run({{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {{U(-15, 15), U(-15, 15)}}}}); run({{"cmd", "sketch.close"}});
                    c = {{"type", "screw_post"}, {"sketch", sk}, {"body", b}, {"height", T(U(8, 20))}, {"screw", std::array<const char*, 3>{"M2", "M3", "M4"}[(size_t)R(3)]}, {"post_fit", std::array<const char*, 3>{"thread", "insert", "nut"}[(size_t)R(3)]}}; if (R(3) == 0) c["foot"] = T(U(0.5, 3)); if (R(5) == 0) c["post_depth"] = "15"; if (R(6) == 0) c["reversed"] = true;
                }
                else if (k == 18 && !round.empty()) { c = {{"type", "thread"}, {"body", b}, {"faces", {any(round)}}, {"pitch", T(U(1, 3))}}; if (R(2)) c["length"] = T(U(4, 12)); if (R(2)) c["clearance"] = "0.2"; if (R(3) == 0) c["left"] = true; sign = -1; }
                else if (k == 19 && (!flat.empty() || !round.empty())) { const bool on = !round.empty() && (flat.empty() || R(3) == 0); const int f = on ? any(round) : any(flat); c = {{"type", "move_faces"}, {"body", b}, {"faces", {f}}}; if (on && faceInfo(q, f).kind == "cylinder" && R(2)) c["radius"] = T(faceSig(q, f).radius + U(-1, 1)); else { const double d = U(-2, 2); c["distance"] = T(d); sign = d < -0.01 ? -1 : d > 0.01 ? 1 : 0; } }
                else if (k == 20 && !flat.empty()) { const int sk = draw(any(flat), U(3, 9)); if (!sk) continue; sign = R(2) ? 1 : -1; c = {{"type", sign > 0 ? "pad" : "pocket"}, {"sketch", sk}, {"body", b}, {"length", R(4) ? T(U(1, 8)) : "4 * w"}}; if (R(3) == 0) c["taper"] = T(U(-10, 20)); if (sign > 0) c["op"] = "add"; }
                else if (k == 21) {   // Pins for the last split
                    int at = 0; const json st = s.state(); for (auto& x : st["features"]) if (x["type"] == "split") at = x["id"]; if (!at) continue; touched = 0;
                    c = {{"type", "pins"}, {"split", at}, {"shape", std::array<const char*, 3>{"round", "square", "dovetail"}[(size_t)R(3)]}, {"on", std::array<const char*, 3>{"back", "front", "loose"}[(size_t)R(3)]}, {"pin_size", T(U(2, 5))}};
                }
                else if (k == 22) { if (R(3)) c = {{"type", "transform"}, {"body", b}, {"dx", T(U(-10, 10))}, {"rz", T(R(90))}, {"rx", R(2) ? "90" : "0"}}; else { c = {{"type", "scale"}, {"body", b}, {"fixed", "center"}}; if (R(2)) c["factor"] = T(U(0.8, 1.3)); else { c["x"] = "1.1"; c["y"] = "1"; c["z"] = "0.9"; } } }
                else if (k == 23 && !flat.empty()) { const int f = any(flat); const int sk = run({{"cmd", "sketch.begin"}, {"body", b}, {"face", f}}).value("sketch", 0); if (!sk) continue; run({{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{U(-3, 3), U(-3, 3)}}}, {"radius", T(U(2, 5))}}); run({{"cmd", "sketch.close"}}); c = {{"type", R(2) ? "pad" : "pocket"}, {"sketch", sk}, {"body", b}, {"thin", "1"}, {"length", "5"}}; sign = c["type"] == "pad" ? 1 : -1; if (sign > 0) c["op"] = "add"; }
                else if (k == 25 || k == 26) {   // A simple solid on a different solid
                    const int m = R(5); const std::array<double, 6> z = bounds(q); auto in = [&](int i) { return z[(size_t)i] + (z[(size_t)i + 3] - z[(size_t)i]) * R(5) / 4; }; sign = R(2) ? 1 : -1;
                    if (m == 0) c = {{"type", "sphere"}, {"radius", T(U(3, 12))}}; else if (m == 1) c = {{"type", "torus"}, {"radius", T(U(6, 15))}, {"radius2", T(U(1, 5))}}; else if (m == 2) c = {{"type", "cylinder"}, {"radius", T(U(2, 10))}, {"height", T(U(5, 25))}};
                    else if (m == 3) c = {{"type", "cone"}, {"radius", T(U(4, 12))}, {"radius2", R(2) ? "0" : "2"}, {"height", T(U(5, 20))}}; else c = {{"type", "box"}, {"x", T(U(4, 20))}, {"y", T(U(4, 20))}, {"z", T(U(4, 20))}};
                    c["at"] = {in(0), in(1), in(2)}; c["body"] = b; c["op"] = sign > 0 ? "add" : "cut";
                }
                else if (k == 27) { c = {{"type", "linear"}, {"source", 0}, {"body", b}, {"axis", std::array<const char*, 3>{"X", "Y", "Z"}[(size_t)R(3)]}, {"count", T(2 + R(3))}, {"step", T(U(4, 20))}}; if (const json st = s.state(); !st["features"].empty() && R(4)) c["source"] = st["features"].back()["id"]; }
                else if (k == 28) {   // Turn a shape around the vertical axis, to add or to remove material
                    const std::array<double, 6> z = bounds(q); const double w = z[3], h = U(z[2], z[5]), g = U(1, 4); const int sk = run({{"cmd", "sketch.begin"}, {"plane", "XZ"}}).value("sketch", 0); if (w < 2) continue;
                    run({{"cmd", "sketch.add"}, {"kind", R(2) ? "rect" : "circle"}, {"points", {{w - g, h}, {w + g, h + g}}}}); run({{"cmd", "sketch.close"}}); sign = R(2) ? 1 : -1; c = {{"type", sign > 0 ? "revolve" : "groove"}, {"sketch", sk}, {"axis", -2}, {"angle", R(2) ? "360" : "120"}, {"body", b}}; if (sign > 0) c["op"] = "add";
                }
                else if (k == 29) { json e = json::array(); const int at = 1 + R(E.Extent()); for (int i = R(4); i >= 0; --i) if (at + i <= E.Extent()) e.push_back(at + i); c = {{"type", R(3) ? "fillet" : "chamfer"}, {"body", b}, {"edges", e}, {"radius", T(U(0.3, 3))}}; }
                else if (k == 30 && !flat.empty()) { json f = {any(flat)}; if (const int g = any(flat); g != f[0]) f.push_back(g); c = {{"type", "shell"}, {"body", b}, {"faces", f}, {"thickness", T(U(0.8, 3))}}; sign = -1; }
                else if (k == 31 || k == 32) {   // Copies of the last feature along a path, or at points
                    const json st = s.state(); if (st["features"].empty()) continue; const int from = st["features"].back()["id"]; const int sk = run({{"cmd", "sketch.begin"}, {"plane", "XY"}}).value("sketch", 0); if (!sk) continue;
                    if (k == 31) { run({{"cmd", "sketch.add"}, {"kind", R(2) ? "line" : "arc3"}, {"points", {{0, 0}, {U(10, 25), U(-10, 10)}, {U(-5, 5), U(15, 30)}}}}); } else for (int j = 2 + R(3); j > 0; --j) run({{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {{U(-20, 20), U(-20, 20)}}}});
                    run({{"cmd", "sketch.close"}}); c = {{"type", k == 31 ? "path_pattern" : "point_pattern"}, {"body", b}, {"source", R(3) ? from : 0}, {k == 31 ? "path" : "sketch", sk}}; if (k == 31) c["count"] = T(2 + R(4));
                }
                else if (k == 33) { const int sk = run({{"cmd", "sketch.begin"}, {"plane", "XZ"}}).value("sketch", 0); const std::array<double, 6> z = bounds(q); run({{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{z[3] + U(0, 8), z[2] + 1}, {(z[0] + z[3]) / 2, z[5] + U(0, 8)}}}}); run({{"cmd", "sketch.close"}}); c = {{"type", "rib"}, {"body", b}, {"sketch", sk}, {"thickness", T(U(1, 4))}}; sign = 1; }
                else continue;
                c["cmd"] = "feature.add";
            }
            last = c; const auto t = std::chrono::steady_clock::now(); const json q = run(c); auto now = s.wait(); const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(); ++done; const std::string type = c["type"];
            if (ms > 5000) std::printf("slow: seed %d step %d %.0f ms %s\n", seed, step, ms, c.dump().substr(0, 400).c_str()); worst = std::max(worst, ms);
            if (q["ok"] != true) { ++used[type][q.value("error", "")]; continue; } const int id = q.value("feature", 0);
            if (auto e = now->errors.find(id); e != now->errors.end()) { ++used[type]["F: " + e->second]; if (getenv("TRACE")) std::printf("  %s\n", e->second.c_str()); if (now->errors.size() > e0.size() + 1) fault("an error in a different feature"); run({{"cmd", "feature.delete"}, {"feature", id}}); if (!near(v0, sizes())) fault("different after the delete of a feature with an error"); continue; }
            ++used[type]["ok"];
            for (auto& [i, b] : now->bodies) {
                if (!BRepCheck_Analyzer(b.shape).IsValid()) fault("body " + std::to_string(i) + " is not valid"); const double v = size(b.shape); if (!(v > 0)) fault("body " + std::to_string(i) + " has no volume");
                double m = 0; auto& P = b.mesh->pos; auto at = [&](int j, int x) { return (double)P[3 * (size_t)j + (size_t)x]; };
                for (size_t j = 0; j + 2 < b.mesh->tri.size(); j += 3) { const int x = b.mesh->tri[j], y = b.mesh->tri[j + 1], z = b.mesh->tri[j + 2]; m += (at(x, 0) * (at(y, 1) * at(z, 2) - at(y, 2) * at(z, 1)) - at(x, 1) * (at(y, 0) * at(z, 2) - at(y, 2) * at(z, 0)) + at(x, 2) * (at(y, 0) * at(z, 1) - at(y, 1) * at(z, 0))) / 6; }
                GProp_GProps g; BRepGProp::SurfaceProperties(b.shape, g);   // A thin solid or a spring can have a larger difference.
                if (std::fabs(m - v) > std::max((paths ? 0.05 : 0.03) * v + 0.5, 0.02 * g.Mass())) fault("body " + std::to_string(i) + ": the triangles have the volume " + std::to_string(m) + ", and the solid " + std::to_string(v));
                if (i == touched && sign) if (auto o = v0.find(i); o != v0.end() && (v - o->second) * sign < -1e-4 * v) fault("the volume changed in the incorrect direction: " + std::to_string(o->second) + " " + std::to_string(v));
                for (auto& [j, o] : v0) if (j == i && sign && j != touched && std::fabs(o - v) > 1e-4 * (1 + o)) fault("a different solid changed");
            }
            const auto v1 = sizes();
            if (R(3) == 0) { const int m = 1 + R(3); int k = 0; for (int j = 0; j < m; ++j) k += run({{"cmd", "undo"}})["ok"] == true; if (R(2)) s.wait(); for (int j = 0; j < k; ++j) run({{"cmd", "redo"}}); if (const auto w = sizes(); !near(v1, w)) fault("different after undo and redo: " + list(v1) + "| " + list(w)); }
            if (R(4) == 0) { run({{"cmd", "save"}, {"path", file}}); Session o; if (o.exec({{"cmd", "load"}, {"path", file}})["ok"] != true) fault("the app cannot open the file"); else { std::map<int, double> w; auto p = o.wait(); for (auto& [i, b] : p->bodies) w[i] = size(b.shape); if (!near(v1, w)) fault("different after save and open: " + list(v1) + "| " + list(w)); } std::remove(file.c_str()); }
            if (R(4) == 0) { run({{"cmd", "var.set"}, {"name", "w"}, {"expr", "1.3"}}); s.wait(); run({{"cmd", "var.set"}, {"name", "w"}, {"expr", "1"}}); if (const auto w = sizes(); !near(v1, w)) fault("different after a change of a variable and back: " + list(v1) + "| " + list(w)); }
        }
        // Each solid can go away. The other solids do not change, and there is no new error. Undo brings all back.
        const auto all = sizes(); const auto errors = s.wait()->errors;
        for (auto& [b, v] : all) {
            last = {{"cmd", "solid.delete"}, {"body", b}}; const json q = run(last); if (q["ok"] != true) { fault("the solid does not go away: " + q.dump()); continue; }
            auto now = s.wait(); if (now->bodies.count(b)) fault("the solid is still there");
            for (auto& [i, e] : now->errors) if (!errors.count(i)) fault("a new error: " + e);
            auto rest = all; rest.erase(b); if (const auto w = sizes(); !near(rest, w)) fault("a different solid changed: " + list(rest) + "| " + list(w));
            run({{"cmd", "undo"}}); if (const auto w = sizes(); !near(all, w)) fault("different after the delete and undo: " + list(all) + "| " + list(w));
        }
    }
    std::printf("%ld features, %d faults, slowest %.0f ms\n", done, bad, worst);
    if (getenv("USED")) for (auto& [t, e] : used) for (auto& [m, c] : e) std::printf("%5d %s: %s\n", c, t.c_str(), m.c_str());
    return bad > 0;
}
