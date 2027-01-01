// SPDX-License-Identifier: LGPL-2.1-or-later
// Makes useful parts from random features and compares each volume with a formula. The formulas do not use OpenCASCADE.
// Between the features, it changes variables, uses undo, moves the marker, saves, opens and exports the part, and stops calculations.
// Usage: core_parts <first seed> <number of seeds> [steps]    TRACE=1 shows the commands and the times. KEEP=1 saves each part in /tmp.
#include "session.h"
#include <BRepCheck_Analyzer.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <sys/resource.h>
#include <unistd.h>
#include <cstdio>
#include <fstream>
#include <random>
#include <thread>
using namespace vrcad;
static const double PI = std::acos(-1.0);
using Vars = std::map<std::string, double>;
using Fn = std::function<double(const Vars&)>;
struct Size {   // k * variable + c
    double k = 0, c = 0; std::string v;
    double at(const Vars& m) const { return (v.empty() ? 0 : k * m.at(v)) + c; }
    std::string text() const { char b[80]; if (v.empty()) std::snprintf(b, 80, "%g", c); else std::snprintf(b, 80, "%g*%s+%g", k, v.c_str(), c); return b; }
};
struct Part { int id = 0, parent = 0; std::string kind; int cell = 0; Fn delta; Size r, h; bool round = false, straight = false, changed = false; };
struct Family { int body = 0; std::vector<int> bodies; Fn base; std::vector<Part> items; Fn factor; std::vector<int> free; double x0 = 0; bool plate = false; int moved = 0, last = 0, source = -1; };   // moved: the first feature that changes the full solid. source: the family that this one copies
struct Model { Vars v; std::vector<Family> all; std::map<int, std::string> clay; };   // clay: the data of each sculpture
static double plain(const Model& m, const Family& f) { double s = f.source < 0 ? f.base(m.v) : f.base(m.v) * plain(m, m.all[(size_t)f.source]); for (auto& i : f.items) s += i.delta(m.v); return s; }   // For a copy, "base" is the factor of the source at that time.
static double total(const Model& m, const Family& f) { return plain(m, f) * f.factor(m.v); }
static double integral(const std::function<double(double)>& f, double h) { const int n = 200; double s = f(0) + f(h); for (int i = 1; i < n; ++i) s += f(h * i / n) * (i % 2 ? 4 : 2); return s * h / n / 3; }
// The number of triangle sides that have no neighbor. A 3D printer program needs 0.
static int openSides(const TriMesh& m) { std::map<std::pair<int, int>, int> q; for (size_t i = 0; i + 2 < m.tri.size(); i += 3) for (size_t k = 0; k < 3; ++k) { const int u = m.tri[i + k], v = m.tri[i + (k + 1) % 3]; q[{std::min(u, v), std::max(u, v)}] += u < v ? 1 : -1; } int c = 0; for (auto& [e, k] : q) c += k != 0; return c; }
int main(int n, char** a) {
    const int first = n > 1 ? atoi(a[1]) : 1, count = n > 2 ? atoi(a[2]) : 10, steps = n > 3 ? atoi(a[3]) : 60; int bad = 0; long done = 0, checks = 0; double worst = 0; std::map<std::string, int> used, refused; std::map<std::string, double> slow;
    std::map<int, double> gearArea; auto gear = [&](int teeth) { auto& q = gearArea[teeth]; if (!q) { Session s; s.exec({{"cmd", "feature.add"}, {"type", "gear"}, {"module", "1"}, {"teeth", std::to_string(teeth)}, {"height", "1"}, {"op", "new"}}); q = volume(s.wait()->bodies.begin()->second.shape); } return q; };
    for (int seed = first; seed < first + count; ++seed) {
        std::mt19937 r(seed); auto R = [&](int m) { return (int)(r() % (unsigned)m); }; auto U = [&](double p, double q) { return p + (q - p) * R(1001) / 1000; };
        const std::string file = "/tmp/parts" + std::to_string(getpid()); Session s; Model m; std::vector<Model> undo; int step = 0; bool broken = false; std::string doing;
        auto fault = [&](const std::string& t) { if (!broken) s.exec({{"cmd", "save"}, {"path", "/tmp/part_fault" + std::to_string(seed) + ".vrcad"}}); broken = true; ++bad; std::printf("FAULT seed %d step %d (%s): %s\n", seed, step, doing.c_str(), t.c_str()); std::fflush(stdout); };
        auto run = [&](const json& c) { if (getenv("TRACE")) { std::printf("%d %s\n", step, c.dump().substr(0, 300).c_str()); std::fflush(stdout); } json q = s.exec(c); ++done; if (q["ok"] != true) fault(c.dump().substr(0, 300) + " -> " + q.value("error", "")); return q; };
        auto begin = [&] { undo.push_back(m); run({{"cmd", "group.begin"}}); }; auto end = [&] { run({{"cmd", "group.end"}}); };
        auto setVar = [&](const std::string& k, double x) { m.v[k] = x; char b[40]; std::snprintf(b, 40, "%g", x); m.v[k] = atof(b); run({{"cmd", "var.set"}, {"name", k}, {"expr", b}}); };
        const std::map<std::string, std::pair<double, double>> range = {{"t", {10, 24}}, {"a", {2, 4}}, {"h", {4, 9}}, {"g", {1, 12}}, {"f", {0.5, 2}}, {"l", {155, 200}}};
        begin(); for (auto& [k, q] : range) setVar(k, U(q.first, q.second)); end();
        auto size = [&](double low, double high) -> Size {   // Each value of the variable gives a size in these limits.
            const char* k[] = {"a", "h", "f"}; if (R(4) == 0) return {0, std::round(U(low, high) * 100) / 100, ""}; const std::string v = k[R(3)]; auto [p, q] = range.at(v); const double f = std::floor((high - low) / (q - p) * U(0.3, 1) * 1000) / 1000; return {f, std::ceil((low - f * p) * 1000) / 1000, v}; };
        auto check = [&](Session& q, const char* where, bool full = true) {
            auto z = q.wait(); ++checks; for (auto& [id, e] : z->errors) { fault(std::string(where) + ": feature " + std::to_string(id) + ": " + e); return; }
            size_t c = 0; for (auto& f : m.all) {
                double w = 0, w2 = 0, mesh = 0; const double v = total(m, f); for (int b : f.bodies) { auto it = z->bodies.find(b); ++c; if (it == z->bodies.end()) { fault(std::string(where) + ": body " + std::to_string(b) + " is not there"); return; }
                    w += exactVolume(it->second.shape); w2 += volume(it->second.shape); if (full && !BRepCheck_Analyzer(it->second.shape).IsValid()) fault(std::string(where) + ": body " + std::to_string(b) + " is not valid");
                    auto& P = it->second.mesh->pos; if (full) { TriMesh w3; for (size_t j = 0; j + 2 < P.size(); j += 3) w3.pos.push_back({P[j], P[j + 1], P[j + 2]}); w3.tri.assign(it->second.mesh->tri.begin(), it->second.mesh->tri.end());
                        if (int o = openSides(weld(w3))) fault(std::string(where) + ": the mesh of body " + std::to_string(b) + " has " + std::to_string(o) + " open sides"); if (!R(6)) if (int o = openSides(weldedMesh(it->second.shape, 0.02))) fault(std::string(where) + ": the export mesh of body " + std::to_string(b) + " has " + std::to_string(o) + " open sides"); } auto& T = it->second.mesh->tri; auto at = [&](size_t j) { return gp_XYZ(P[3 * (size_t)T[j]], P[3 * (size_t)T[j] + 1], P[3 * (size_t)T[j] + 2]); }; for (size_t j = 0; j + 2 < T.size(); j += 3) mesh += at(j).Dot(at(j + 1).Crossed(at(j + 2))) / 6; }
                if (std::min(std::fabs(w - v), std::fabs(w2 - v)) > 5e-6 * v + 1e-3) { fault(std::string(where) + ": body " + std::to_string(f.body) + " volume " + std::to_string(w) + ", formula " + std::to_string(v)); return; }
                if (std::fabs(mesh - v) > 0.01 * v) { fault(std::string(where) + ": body " + std::to_string(f.body) + " mesh " + std::to_string(mesh) + ", formula " + std::to_string(v)); return; } }
            json st = q.state(); if (st["sculptures"].size() != m.clay.size()) fault(std::string(where) + ": number of sculptures"); for (auto& [id, data] : m.clay) if (json g = q.exec({{"cmd", "sculpture.get"}, {"sculpture", id}}); g["ok"] != true || g["data"] != data) fault(std::string(where) + ": sculpture " + std::to_string(id) + " is different");
            if (c != z->bodies.size()) fault(std::string(where) + ": number of bodies " + std::to_string(z->bodies.size()) + ", not " + std::to_string(c)); };
        auto topFace = [&](Family& f) { auto z = s.wait(); auto it = z->bodies.find(f.body); if (it == z->bodies.end()) return 0; for (int i = 1; i <= 400; ++i) try { auto q = faceInfo(it->second.shape, i); if (q.planar && q.normal.z > 0.999 && std::fabs(q.origin.z - m.v["t"]) < 1e-6) return i; } catch (const KernelError&) { break; } return 0; };
        // A sketch on the top of the plate: on the face, or on a plane at the height "t". It gives the position of a cell on the sketch.
        auto sketchOn = [&](Family& f, const std::string& more, bool canFace, std::function<json(double, double)>& to) { json c = {{"cmd", "sketch.begin"}}; const int face = canFace && R(2) ? topFace(f) : 0; if (face) { c["body"] = f.body; c["face"] = face; } else { c["plane"] = "XY"; c["offset"] = "t" + more; }
            const int k = run(c).value("sketch", 0); auto z = s.wait(); auto p = z->planes.find(k); const gp_Ax3 x = p == z->planes.end() ? gp_Ax3() : p->second; if (p == z->planes.end()) fault("no plane"); to = [x, &m](double u, double w) { gp_Vec d(x.Location(), gp_Pnt(u, w, x.Location().Z())); return json{d.Dot(gp_Vec(x.XDirection())), d.Dot(gp_Vec(x.YDirection()))}; }; return k; };
        auto center = [&](const Family& f, int cell) { return std::pair<double, double>{f.x0 + 15 + 30 * (cell % 5), 15 + 30 * (cell / 5)}; };
        auto rect = [&](const std::function<json(double, double)>& to, double x, double y, double w, double h) { return run({{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {to(x - w / 2, y - h / 2), to(x + w / 2, y + h / 2)}}}); };
        int on = 0;
        auto addFeature = [&](json c) { c["cmd"] = "feature.add"; if (!c.contains("body") && on) c["body"] = on;   // The solids can touch after a movement, so the core cannot always select the correct one.
            return run(c).value("feature", 0); };
        auto newPlate = [&] {
            Family f; f.x0 = 400.0 * (double)m.all.size(); f.plate = true; f.factor = [](const Vars&) { return 1.0; }; for (int i = 0; i < 20; ++i) f.free.push_back(i); std::shuffle(f.free.begin(), f.free.end(), r);
            const int k = run({{"cmd", "sketch.begin"}, {"plane", "XY"}}).value("sketch", 0); json q = run({{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{f.x0, 0}, {f.x0 + m.v["l"], 120}}}}); const int line = q["ids"][0];
            run({{"cmd", "sketch.constrain"}, {"type", "lock"}, {"a", {{"geo", line}, {"pos", 1}}}}); run({{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", {{"geo", line}, {"pos", 0}}}, {"expr", "l"}}); run({{"cmd", "sketch.close"}});
            f.body = f.last = addFeature({{"type", "pad"}, {"sketch", k}, {"length", "t"}, {"op", "new"}}); f.bodies = {f.body}; f.base = [](const Vars& v) { return v.at("l") * 120 * v.at("t"); }; m.all.push_back(f); };
        begin(); doing = "plate"; newPlate(); end(); check(s, "start");
        for (step = 0; step < steps && !broken; ++step) {
            const auto t0 = std::chrono::steady_clock::now(); Family& f = m.all[(size_t)R((int)m.all.size())]; const int k = R(34); doing.clear(); on = 0;
            auto take = [&] { const int c = f.free.back(); f.free.pop_back(); return c; }; std::function<json(double, double)> to;
            const bool open = f.plate && !f.free.empty(); const Size taper = R(2) ? Size{R(3) ? 1.0 : -1.0, 0, "g"} : Size{0, 0, ""};
            auto before = [&] { if (!f.moved) return; json st = s.state(); int last = 0; for (auto& q : st["features"]) { if (q["id"] == f.moved) break; last = q["id"]; } run({{"cmd", "history.marker"}, {"feature", last}}); s.wait(); };   // The new feature goes before the features that move the solid.
            auto after = [&] { if (f.moved) run({{"cmd", "history.marker"}, {"feature", 0}}); };
            if (k < 16 && open) {
                begin(); before(); on = f.body; Part i; i.cell = take(); auto [x, y] = center(f, i.cell); const double tanK = taper.k;
                auto lean = [tanK](const Vars& v) { return tanK * std::tan(v.at("g") * PI / 180); };
                if (k < 2) { doing = i.kind = "hole"; const int q = sketchOn(f, "", true, to); run({{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {to(x, y)}}}); run({{"cmd", "sketch.close"}}); i.r = size(2, 18); i.id = addFeature({{"type", "hole"}, {"sketch", q}, {"diameter", i.r.text()}, {"through", true}}); auto d = i.r; i.delta = [d](const Vars& v) { return -PI * d.at(v) * d.at(v) / 4 * v.at("t"); }; }
                else if (k < 9) {   // A pad or a pocket: a circle or a box, straight or inclined
                    const bool cut = R(3) == 0; i.round = R(2); i.straight = !taper.k; i.kind = doing = std::string(cut ? "pocket" : "pad") + (i.round ? " circle" : " box") + (i.straight ? "" : " inclined"); const int q = sketchOn(f, "", true, to); i.h = size(2, 8); i.r = size(3.5, 7); const double w = std::round(U(8, 14)), h = std::round(U(8, 14));
                    if (i.round) { json g = run({{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {to(x, y)}}, {"radius", i.r.at(m.v)}}); const int c = g["ids"][0]; run({{"cmd", "sketch.constrain"}, {"type", "lock"}, {"a", {{"geo", c}, {"pos", 3}}}}); run({{"cmd", "sketch.constrain"}, {"type", "radius"}, {"a", {{"geo", c}, {"pos", 0}}}, {"expr", i.r.text()}}); } else rect(to, x, y, w, h);
                    run({{"cmd", "sketch.close"}}); json c = {{"type", cut ? "pocket" : "pad"}, {"sketch", q}, {"length", i.h.text()}, {"op", cut ? "cut" : "add"}}; if (!i.straight) c["taper"] = taper.text(); i.id = addFeature(c);
                    const Size H = i.h, B = i.r; const bool round = i.round; i.delta = [=](const Vars& v) { const double g = lean(v), z = H.at(v), b = B.at(v); return (cut ? -1 : 1) * integral([&](double u) { return round ? PI * std::pow(b - u * g, 2) : (w - 2 * u * g) * (h - 2 * u * g); }, z); }; if (cut) i.changed = true;
                }
                else if (k < 12) {   // A loft through two or three boxes, or to a point
                    doing = i.kind = "loft"; const int c = 2 + R(2); std::vector<std::array<double, 3>> l; json ids = json::array(); double z = 0; for (int j = 0; j < c; ++j) { const bool tip = j && j + 1 == c && !R(3); l.push_back({tip ? 0 : std::round(U(5, 20)), tip ? 0 : std::round(U(5, 20)), z}); const int q = sketchOn(f, j ? "+" + std::to_string((int)z) + (m.all.size() > 1 ? "" : "*1") : "", false, to); if (tip) run({{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {to(x, y)}}}); else rect(to, x, y, l.back()[0], l.back()[1]); run({{"cmd", "sketch.close"}}); ids.push_back(q); z += 3 + R(8); }
                    i.id = addFeature({{"type", "loft"}, {"sketches", ids}, {"op", "add"}}); double sum = 0; for (size_t j = 0; j + 1 < l.size(); ++j) { auto &p = l[j], &q = l[j + 1]; sum += integral([&](double u) { const double e = u / (q[2] - p[2]); return (p[0] + (q[0] - p[0]) * e) * (p[1] + (q[1] - p[1]) * e); }, q[2] - p[2]); } i.delta = [sum](const Vars&) { return sum; }; i.changed = true; }
                else if (k == 12 && f.source < 0) {   // A space for a second solid: a cylinder with a gap, open at the top
                    doing = i.kind = "space"; i.r = size(1, 4); i.h = size(2, 8); const double g = R(4) * 0.1; json c = {{"type", "cylinder"}, {"radius", i.r.text()}, {"height", i.h.text()}, {"at", {x, y, "t-(" + i.h.text() + ")"}}, {"op", "new"}}; const int b = addFeature(c);
                    i.id = addFeature({{"type", "boolean"}, {"op", "cut"}, {"body", f.body}, {"body2", b}, {"clearance", std::to_string(g)}, {"exit", "z"}}); const Size H = i.h, B = i.r; i.delta = [=](const Vars& v) { const double q = B.at(v) + g; return -PI * q * q * (H.at(v) + g); }; i.changed = true; }
                else if (k < 14) { doing = i.kind = "gear"; const int teeth = 8 + R(11); i.h = size(2, 9); i.id = addFeature({{"type", "gear"}, {"module", "1"}, {"teeth", std::to_string(teeth)}, {"height", i.h.text()}, {"at", {x, y, "t"}}, {"op", "add"}}); const double A = gear(teeth); const Size H = i.h; i.delta = [=](const Vars& v) { return A * H.at(v); }; i.changed = true; }
                else if (k == 14 && f.source < 0) {   // A pipe that stands on the plate
                    doing = i.kind = "pipe"; i.h = size(3, 9); i.r = size(1, 3); const std::string h = i.h.text(), q = i.r.text(); json c = {{"type", "pipe"}, {"points", {{x, y, "t-1"}, {x, y, "t+" + h}}}, {"diameter", "2*(" + q + ")"}, {"op", "add"}}; if (f.body) c["body"] = f.body;
                    i.id = addFeature(c); const Size H = i.h, B = i.r; i.delta = [=](const Vars& v) { return PI * B.at(v) * B.at(v) * H.at(v); }; i.changed = true;
                }
                else { doing = i.kind = "wall"; const int q = sketchOn(f, "", true, to); const bool vertical = R(2); run({{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {to(x - (vertical ? 0 : 9), y - (vertical ? 9 : 0)), to(x + (vertical ? 0 : 9), y + (vertical ? 9 : 0))}}}); run({{"cmd", "sketch.close"}}); i.h = size(2, 9); i.r = size(1, 5); const char* side[] = {"both", "one", "other"}; i.id = addFeature({{"type", "pad"}, {"sketch", q}, {"length", i.h.text()}, {"thin", i.r.text()}, {"thin_side", side[R(3)]}, {"op", "add"}}); const Size H = i.h, B = i.r; i.delta = [=](const Vars& v) { return 18 * H.at(v) * B.at(v); }; i.changed = true; }
                after(); end(); f.items.push_back(i);
            } else if (k < 19 && f.plate && !f.items.empty()) {   // Changes one pad: chamfer, fillet, moved face. Or removes a hole. Or copies a feature to more cells.
                Part& p = f.items[(size_t)R((int)f.items.size())]; if (p.kind.empty() || p.parent) continue; begin(); before(); on = f.body; auto z = s.wait(); const TopoDS_Shape shape = z->bodies.count(f.body) ? z->bodies.at(f.body).shape : TopoDS_Shape(); auto [x, y] = center(f, p.cell); const double top = m.v["t"] + p.h.at(m.v); Part i; i.parent = p.id; const Size H = p.h, B = p.r; TopTools_IndexedMapOfShape em, fm; TopExp::MapShapes(shape, TopAbs_EDGE, em); TopExp::MapShapes(shape, TopAbs_FACE, fm);
                auto edge = [&] { for (int j = 1; j <= em.Extent(); ++j) { auto q = edgeSig(shape, j); if (std::fabs(q.mid.z - top) < 1e-6 && std::fabs(std::hypot(q.mid.x - x, q.mid.y - y) - B.at(m.v)) < 1e-6) return j; } return 0; };
                const int mode = R(4); if (p.round && p.straight && !p.changed && mode < 3) {
                    if (mode < 2) { const int e = edge(); if (!e) fault("edge not found"); const Size q = size(0.3, 1.5), w = size(0.3, 1.8); if (mode) { doing = "fillet"; i.id = addFeature({{"type", "fillet"}, {"body", f.body}, {"edges", {e}}, {"radius", q.text()}}); i.delta = [=](const Vars& v) { const double c = q.at(v), b = B.at(v); return -(PI * b * b * c - integral([&](double u) { const double an = u, z2 = c * std::cos(an); return PI * std::pow(b - c + c * std::cos(an), 2) * z2; }, PI / 2)); }; }
                        else { doing = "chamfer with two sizes"; i.id = addFeature({{"type", "chamfer"}, {"body", f.body}, {"edges", {e}}, {"radius", q.text()}, {"radius2", w.text()}}); i.delta = [=](const Vars& v) { const double c = q.at(v), d = w.at(v), b = B.at(v), o = b - c; return -PI * d * (b * b - (b * b + b * o + o * o) / 3); }; } }
                    else { doing = "move faces"; int face = 0; for (int j = 1; j <= fm.Extent(); ++j) { auto q = faceSig(shape, j); try { if (faceInfo(shape, j).planar && std::fabs(q.mid.z - top) < 1e-6 && std::hypot(q.mid.x - x, q.mid.y - y) < 1e-6) face = j; } catch (const KernelError&) {} } if (!face) fault("face not found"); const Size q = size(-1.5, 5); i.id = addFeature({{"type", "move_faces"}, {"body", f.body}, {"faces", {face}}, {"distance", q.text()}}); i.delta = [=](const Vars& v) { return PI * std::pow(B.at(v), 2) * q.at(v); }; }
                    p.changed = true; after(); end(); f.items.push_back(i);
                } else if (p.kind == "hole" && mode == 0 && !p.changed) { doing = "remove faces"; int face = 0; for (int j = 1; j <= fm.Extent(); ++j) { bool planar = true; try { planar = faceInfo(shape, j).planar; } catch (const KernelError&) { planar = false; } if (planar) continue; Vec3 o, d; try { facePull(shape, j, o, d); } catch (const KernelError&) { continue; } if (std::fabs(std::hypot(o.x - x, o.y - y) - B.at(m.v) / 2) < 1e-6 && std::fabs(o.z - m.v["t"] / 2) < 1e-6) face = j; } if (!face) fault("hole not found"); i.id = addFeature({{"type", "remove_faces"}, {"body", f.body}, {"faces", {face}}}); auto w = p.delta; i.delta = [w](const Vars& v) { return -w(v); }; p.changed = true; after(); end(); f.items.push_back(i); }
                else if (f.free.size() > 2 && p.kind != "space" && !(p.kind == "hole" && p.changed)) {   // The copies have the initial shape of the feature.
                    doing = "point pattern of " + p.kind; const int c = 1 + R(2); const int q = sketchOn(f, "", false, to); run({{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {to(x, y)}}}); for (int j = 0; j < c; ++j) { auto [u, w] = center(f, take()); run({{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {to(u, w)}}}); } run({{"cmd", "sketch.close"}});
                    i.id = addFeature({{"type", "point_pattern"}, {"source", p.id}, {"sketch", q}, {"op", "add"}}); auto w = p.delta; i.delta = [w, c](const Vars& v) { return c * w(v); }; after(); end(); f.items.push_back(i); }
                else { undo.pop_back(); run({{"cmd", "group.cancel"}}); continue; }
            } else if (k == 19 && m.all.size() < 3) { doing = "new plate"; begin(); newPlate(); end(); }
            else if (k == 20 && m.all.size() < 4) {   // A box with a shell
                doing = "box and shell"; begin(); Family q; q.x0 = 400.0 * (double)m.all.size(); const Size w = size(1, 2.5); q.body = addFeature({{"type", "box"}, {"x", "10*a"}, {"y", "30"}, {"z", "t"}, {"at", {q.x0, 0, 0}}, {"op", "new"}}); m.all.push_back(q); Family& e = m.all.back(); const int face = topFace(e); if (!face) fault("top not found"); addFeature({{"type", "shell"}, {"body", q.body}, {"faces", {face}}, {"thickness", w.text()}}); end();
                e.bodies = {q.body}; e.factor = [](const Vars&) { return 1.0; }; e.base = [w](const Vars& v) { const double c = w.at(v), x = 10 * v.at("a"), z = v.at("t"); return x * 30 * z - (x - 2 * c) * (30 - 2 * c) * (z - c); }; }
            else if (k == 21) {   // Moves, turns or scales the solids of one family
                const int b = f.bodies[(size_t)R((int)f.bodies.size())], w = R(3); if (w == 0 && f.bodies.size() > 1) continue; begin(); int id = 0; if (w == 0) { doing = "scale"; if (R(2)) { id = addFeature({{"type", "scale"}, {"body", b}, {"factor", "f"}, {"fixed", R(2) ? "origin" : "center"}}); auto o = f.factor; f.factor = [o](const Vars& v) { return o(v) * std::pow(v.at("f"), 3); }; } else { doing = "scale xyz"; id = addFeature({{"type", "scale"}, {"body", b}, {"x", "1.5"}, {"z", "f"}}); auto o = f.factor; f.factor = [o](const Vars& v) { return o(v) * 1.5 * v.at("f"); }; } }
                else { doing = "transform"; id = addFeature({{"type", "transform"}, {"body", b}, {"dx", "l"}, {"dz", "-7*h"}, {"rx", std::to_string(R(4) * 30)}, {"rz", "5*g"}}); } if (!f.moved) f.moved = id; end(); }
            else if (k == 22 && f.plate && f.bodies.size() < 3 && (!f.moved || f.bodies.size() > 1)) {   // Not after a movement: the plane does not go with the solid.
                doing = "split"; auto z = s.wait(); const int b = f.body; if (!z->bodies.count(b)) continue; Vec3 c; exactVolume(z->bodies.at(b).shape, &c); begin(); char t[40]; std::snprintf(t, 40, "%.4f", c.x + 0.37); const int id = addFeature({{"type", "split"}, {"body", b}, {"plane", "YZ"}, {"distance", t}}); if (!f.moved) f.moved = id; f.bodies.push_back(id); end(); }
            else if (k == 23 && m.all.size() < 5) { doing = "copy"; begin(); Family q; const int b = f.bodies[0]; if (f.bodies.size() > 1) { end(); undo.pop_back(); continue; } q.source = (int)(&f - m.all.data()); q.base = f.factor; q.body = addFeature({{"type", "copy"}, {"body", b}, {"dy", "500"}, {"ry", "10*g"}}); q.bodies = {q.body}; q.factor = [](const Vars&) { return 1.0; }; if (!f.moved) f.moved = q.body; m.all.push_back(q); end(); }
            else if (k < 27) { doing = "variable"; undo.push_back(m); auto it = range.begin(); std::advance(it, R((int)range.size())); setVar(it->first, U(it->second.first, it->second.second)); }
            else if (k == 27) { doing = "undo and redo"; const int c = std::min<int>(1 + R(6), (int)undo.size() - 2); std::vector<Model> redo; const Model now = m; for (int j = 0; j < c; ++j) { run({{"cmd", "undo"}}); redo.push_back(m); m = undo.back(); undo.pop_back(); if (!R(3)) check(s, "after undo", false); if (broken) break; } if (broken) break; check(s, "after undo"); if (R(2) && !broken) { for (int j = 0; j < c; ++j) { undo.push_back(m); m = redo.back(); redo.pop_back(); run({{"cmd", "redo"}}); } } }
            else if (k == 28) {   // Many changes without a wait: each one stops the calculation before it.
                doing = "stopped calculations"; for (int j = 3 + R(6); j; --j) { if (R(4)) { undo.push_back(m); auto it = range.begin(); std::advance(it, R((int)range.size())); setVar(it->first, U(it->second.first, it->second.second)); } else if (undo.size() > 3) { run({{"cmd", "undo"}}); m = undo.back(); undo.pop_back(); } std::this_thread::sleep_for(std::chrono::microseconds(R(3) ? R(60000) : 0)); } }
            else if (k == 29 && f.items.size() > 1) { doing = "change a length"; Part& p = f.items[(size_t)R((int)f.items.size())]; if (p.kind.empty() || p.changed || p.kind == "hole") continue; bool child = false; for (auto& q : f.items) child = child || q.parent == p.id; if (child) continue; undo.push_back(m); Part& w = p; (void)w; run({{"cmd", "feature.suppress"}, {"feature", p.id}, {"on", true}}); auto d = p.delta; p.delta = [](const Vars&) { return 0.0; }; p.changed = true; p.kind.clear(); }
            else if (k > 31) {   // A saved part with its own sizes. Its names are the same as the names in this part, with different values.
                if (m.all.size() > 5) continue; doing = "inserted part"; const std::string name = file + "i.vrcad";
                { Session o; auto add = [&](json c) { if (json q = o.exec(c); q["ok"] != true) fault("inserted part: " + q.dump()); }; for (auto [n, e] : {std::pair{"l", "40"}, std::pair{"h", "l / 4"}, std::pair{"t", "3"}}) add({{"cmd", "var.set"}, {"name", n}, {"expr", e}});
                  add({{"cmd", "feature.add"}, {"type", "box"}, {"x", "l"}, {"y", "30"}, {"z", "h + t"}}); add({{"cmd", "feature.add"}, {"type", "cylinder"}, {"op", "cut"}, {"radius", "h / 2"}, {"height", "h + t"}, {"at", {"l / 8", "0", "0"}}}); add({{"cmd", "save"}, {"path", name}}); }
                begin(); Family q; q.x0 = 400.0 * (double)m.all.size(); const Size l = size(20, 50), z = size(2, 9); const bool both = R(2); json c = {{"cmd", "import"}, {"path", name}, {"at", {q.x0, 0, 0}}, {"set", {{"l", l.text()}}}}; q.body = run(c).value("feature", 0); if (both) run({{"cmd", "feature.edit"}, {"feature", q.body}, {"set", {{"t", z.text()}}}}); end();
                q.bodies = {q.body}; q.factor = [](const Vars&) { return 1.0; }; q.base = [=](const Vars& v) { const double x = l.at(v), h = x / 4; return (x * 30 - PI * h * h / 4) * (h + (both ? z.at(v) : 3)); }; m.all.push_back(q); }
            else if (k == 30 && m.all.size() < 5) {   // A box in two pieces with pins
                doing = "pins"; begin(); Family q; q.x0 = 400.0 * (double)m.all.size(); q.body = addFeature({{"type", "box"}, {"x", "10*a+10"}, {"y", "60"}, {"z", "t+10"}, {"at", {q.x0, 0, 0}}, {"op", "new"}}); char at[40]; std::snprintf(at, 40, "%g", q.x0 + 0.5);
                const int cut = addFeature({{"type", "split"}, {"body", q.body}, {"plane", "YZ"}, {"distance", at}}); const int shape = R(3); const double g = R(4) * 0.1; const char* on[] = {"back", "front", "loose"}; const int side = shape == 2 ? R(2) : R(3);
                json c = {{"type", "pins"}, {"split", cut}, {"shape", shape == 0 ? "round" : "square"}, {"on", on[side]}, {"pin_size", "a"}, {"pin_depth", "h"}, {"pin_gap", std::to_string(g)}, {"places", {{-15, 8}, {15, 8}}}}; const int pins = addFeature(c); end();
                const int n = 2; s.wait(); if (json z = s.exec({{"cmd", "pins.info"}, {"feature", pins}}); z["places"].size() != 2) fault("places of the pins: " + z.dump().substr(0, 300));
                q.bodies = {q.body, cut}; if (side == 2) q.bodies.push_back(pins); q.factor = [](const Vars&) { return 1.0; }; m.all.push_back(q); const bool round = shape == 0;
                m.all.back().base = [=](const Vars& v) { const double d = v.at("a"), h = v.at("h"), w = d + 2 * g, k = round ? PI / 4 : 1; return (10 * d + 10) * 60 * (v.at("t") + 10) + n * k * (side == 2 ? 2 * d * d * h - 2 * w * w * (h + g) : d * d * h - w * w * (h + g)); };
            }
            else if (k == 31 && m.all.size() < 5) {   // A bolt or a nut. The first volume is the formula, because its sizes do not use the variables.
                doing = "bolt"; begin(); Family q; q.x0 = 400.0 * (double)m.all.size(); const bool nut = R(2); q.body = addFeature({{"type", nut ? "nut" : "bolt"}, {"diameter", R(2) ? "6" : "8"}, {"length", "10"}, {"clearance", std::to_string(R(3) * 0.05)}, {"left", R(2) > 0}, {"head", R(2) ? "round" : "hexagon"}, {"at", {q.x0, 0, 0}}, {"op", "new"}}); end();
                q.bodies = {q.body}; q.factor = [](const Vars&) { return 1.0; }; auto z = s.wait(); const double v = z->bodies.count(q.body) ? exactVolume(z->bodies.at(q.body).shape) : 0; q.base = [v](const Vars&) { return v; }; m.all.push_back(q);
            }
            else if (k > 29) { doing = "sculpture"; undo.push_back(m); std::string data; for (int j = 4 * (1 + R(2000)); j; --j) data += (char)('A' + R(26)); json c = {{"cmd", "sculpture.set"}, {"data", data}, {"name", "Clay"}};
                if (!m.clay.empty() && R(2)) { const int id = m.clay.begin()->first; if (R(3)) { c["sculpture"] = id; m.clay[id] = data; run(c); } else { m.clay.erase(id); run({{"cmd", "sculpture.delete"}, {"sculpture", id}}); } } else m.clay[run(c).value("sculpture", 0)] = data; }
            else continue;
            if (broken) break;
            s.wait(); const double ready = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); worst = std::max(worst, ready); slow[doing] = std::max(slow[doing], ready); if (getenv("TRACE")) std::printf("%d %s: %.0f ms\n", step, doing.c_str(), ready);
            check(s, "present part"); ++used[doing]; if (getenv("TRACE")) std::printf("%d check: %.0f ms\n", step, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() - ready);
            if (!broken && !R(8)) { doing += ", save"; run({{"cmd", "save"}, {"path", file + ".vrcad"}}); Session q; if (q.exec({{"cmd", "load"}, {"path", file + ".vrcad"}})["ok"] != true) fault("does not open"); else check(q, "after open"); }
            if (!broken && !R(12)) { doing += ", export"; double v = 0; for (auto& e : m.all) v += total(m, e); const char* kinds[] = {"stl", "3mf", "step", "obj", "brep"}; const std::string x = kinds[R(5)], p = file + "." + x; json c = {{"cmd", "export"}, {"path", p}}; if (x != "step" && x != "brep" && R(2)) {   // A sculpture goes into the file as triangles. This one is a cube of 10 mm.
                    std::ofstream o(file + ".ply"); o << "ply\nformat ascii 1.0\nelement vertex 8\nproperty float x\nproperty float y\nproperty float z\nelement face 12\nproperty list uchar int vertex_indices\nend_header\n"; for (int j = 0; j < 8; ++j) o << -5000 + 10 * (j & 1) << ' ' << 10 * (j >> 1 & 1) << ' ' << 10 * (j >> 2) << '\n';
                    for (const char* q : {"0 2 1", "1 2 3", "4 5 6", "5 7 6", "0 1 4", "1 5 4", "2 6 3", "3 6 7", "0 4 2", "2 4 6", "1 3 5", "3 7 5"}) o << "3 " << q << '\n'; o.close(); c["meshes"] = {{{"path", file + ".ply"}, {"name", "Clay"}, {"color", "#aa8866"}}}; v += 1000; doing += " with a sculpture"; }
                run(c); Session q; if (json e = q.exec({{"cmd", "import"}, {"path", p}}); e["ok"] != true) fault(x + " import: " + e.dump()); else { auto z = q.wait(); double w = 0; for (auto& [j, b] : z->bodies) w += exactVolume(b.shape); bool large = false; for (auto& [j, e] : z->errors) { if (e.find("The maximum is") != std::string::npos) large = true; else fault(x + " import: " + e); } const bool exact = x == "step" || x == "brep"; if (!large && !broken && std::fabs(w - v) > (exact ? 1e-5 : 0.01) * v) fault(x + " volume " + std::to_string(w) + ", formula " + std::to_string(v)); } }
        }
        if (getenv("KEEP")) s.exec({{"cmd", "save"}, {"path", "/tmp/part_keep" + std::to_string(seed) + ".vrcad"}});
        if (!broken) { doing = "undo all"; while (s.exec({{"cmd", "undo"}})["ok"] == true) {} s.wait(); if (!s.state()["features"].empty()) fault("undo did not remove all features"); }
        for (const char* x : {"i.vrcad", ".vrcad", ".stl", ".3mf", ".step", ".obj", ".brep", ".ply"}) std::remove((file + x).c_str());
    }
    rusage u{}; getrusage(RUSAGE_SELF, &u); std::printf("%ld commands, %ld checks, %d faults, slowest step %.0f ms, largest memory %ld MB\n", done, checks, bad, worst, u.ru_maxrss / 1024);
    if (getenv("USED")) for (auto& [k, c] : used) std::printf("%5d %6.0f ms %s\n", c, slow[k], k.c_str());
    return bad ? 1 : 0;
}
