// SPDX-License-Identifier: LGPL-2.1-or-later
// Changes early sizes, sketches and features of a usual part, and moves features. Then it compares the part with the same part that is made directly with these sizes.
// A difference shows that a later feature lost its face or edge, or uses an incorrect one. Each feature selects its face or edge at a calculated point.
// Usage: core_change <first seed> <number of seeds> [features]    TRACE=1 shows the commands. GEARS=1 makes gears, ROUND=1 makes turned parts, BRACKET=1 makes brackets, and SHAPES=1 makes lofts, sweeps and other shapes.
#include "session.h"
#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <array>
#include <cstdio>
#include <functional>
#include <random>
#include <set>
#include <unistd.h>
using namespace vrcad;
using Sizes = std::map<std::string, double>;
enum Kind { Boss, Pocket, Hole, SideHole, CornerEdges, TopEdges, Shell, BossTop, BossFoot, BossHole, PocketCorners, Row, Mirror, Block, BlockEdge, Draft, Kinds,
    OpenTop, Posts, Vents, VentRow, Skirt, Lid,   // Only for a box with a lid
    Copy, Board, Insert, Peg, Hinge, Split, Fasten,   // More than one solid
    Hub, Bore, Key, HubFoot, BoreEdge, Spokes, Second,   // Only for a gear
    Flange, BoltCircle, TopRim, ScrewThread, Grip, Flat, FlatEdge, CrossHole, CrossEdge, Groove, Label, Cup, TopBore,   // Only for a turned part
    InnerFillet, RibLine, Screws, UpScrews, Bar, BarEdge, Slot, Copies, EndCorners, UpCorners, UpEdge, Through, Twin,   // Only for a bracket
    TaperBoss, TaperRim, WallPad, WallRim, LoftTop, SweepUp, PipeUp, PathCopies, Bigger, Gone, MoveTop, MoveSide, ShapeKinds };   // Only for other shapes
struct Op { Kind kind; int cell, option, on; bool round; };   // on: the number of the feature that this one uses, or -1
struct Skip { std::string why; };
static std::string partFile;   // A small plate with its own sizes
static std::string text(double v) { char b[40]; std::snprintf(b, 40, "%.6g", v); return b; }
struct Inner { int sketch = 0; json at; double radius = 0, far = 0; };   // A circle inside the outline of a sketch, and the distance to a place beside the outline. Not at the center: the later features select their face there
struct Builder {
    Session& s; Sizes v; bool middle; int gear = 0; bool round = false, bracket = false;   // middle: the sizes grow to all sides. If not, they grow from a corner.
    int body = 0, sketch = 0, kept = 0, extra = -1; bool beside = false; std::map<int, Inner> inners; std::vector<int> id, last;   // extra: the place in `last` of the feature whose sketch also gets a circle
    std::function<json(double, double, double)> to;
    json run(const json& c) { if (getenv("TRACE")) std::printf("  %s\n", c.dump().substr(0, 300).c_str()); json q = s.exec(c); if (q["ok"] != true) throw Skip{q.value("error", "")}; return q; }
    double x(int i) { return (middle ? i - 0.5 : i) * v["len"]; }
    double y(int i) { return (middle ? i - 0.5 : i) * v["wid"]; }
    std::array<double, 2> center(int c) { return {(c % 3 - 1) * 11.0 + (middle ? 0 : 20), (c / 3 - 0.5) * 12.0 + (middle ? 0 : 15)}; }
    template <class Use> int nearest(TopAbs_ShapeEnum kind, gp_Pnt p, double far, Use use) {
        auto z = s.wait(); auto b = z->bodies.find(body); if (b == z->bodies.end()) throw Skip{"no solid"};
        TopTools_IndexedMapOfShape m; TopExp::MapShapes(b->second.shape, kind, m); const auto at = BRepBuilderAPI_MakeVertex(p).Vertex(); int best = 0; double large = -1;
        for (int i = 1; i <= m.Extent(); ++i) if (use(b->second.shape, m(i), i)) { Bnd_Box near, one; BRepBndLib::Add(m(i), near, false); one.Set(p); if (near.Distance(one) > far + 1e-6) continue;   // The exact distance is slow.
            BRepExtrema_DistShapeShape d(at, m(i)); if (!d.IsDone() || d.Value() > far + 1e-6) continue;
            const double size = kind == TopAbs_FACE ? faceInfo(b->second.shape, i).area : 0; if (d.Value() < far - 1e-6 || size > large) { far = std::min(far, d.Value()); large = size; best = i; } }   // A cut can divide a face into two parts with the same distance. Then the larger one counts.
        if (!best) throw Skip{"no item"}; return best;
    }
    int edge(gp_Pnt p) { return nearest(TopAbs_EDGE, p, 1e-3, [](auto&, auto& e, int) { return !BRep_Tool::Degenerated(TopoDS::Edge(e)); }); }
    int face(gp_Pnt p, gp_Dir n) {
        auto area = [&](const TopoDS_Shape& solid, const TopoDS_Shape& k, int i) { if (BRepAdaptor_Surface(TopoDS::Face(k), false).GetType() != GeomAbs_Plane) return 0.0; FaceInfo f; try { f = faceInfo(solid, i); } catch (const KernelError&) { return 0.0; }
            return f.planar && gp_Vec(f.normal.x, f.normal.y, f.normal.z).Dot(gp_Vec(n)) > 0.999999 && std::fabs(gp_Vec(gp_Pnt(f.origin.x, f.origin.y, f.origin.z), p).Dot(gp_Vec(n))) < 1e-5 ? f.area : 0.0; };
        double all = 0; nearest(TopAbs_FACE, p, 1e300, [&](auto& solid, auto& k, int i) { const double a = area(solid, k, i); all = std::max(all, a); return a > 0; });
        return nearest(TopAbs_FACE, p, 1e300, [&](auto& solid, auto& k, int i) { return area(solid, k, i) > 0.01 * all; });   // A space for a solid can leave a very small island of the face. With other sizes, the island can be the nearest piece, but a person does not select it.
    }
    int tube(gp_Pnt p, double radius) { return nearest(TopAbs_FACE, p, 1e300, [&](auto&, auto& k, int) { const BRepAdaptor_Surface a(TopoDS::Face(k), false); return a.GetType() == GeomAbs_Cylinder && std::fabs(a.Cylinder().Radius() - radius) < 1e-6; }); }
    void side() { last.back() = sketch = run({{"cmd", "sketch.begin"}, {"plane", "XZ"}})["sketch"]; aim(); }
    void flatAt(const char* z) { last.back() = sketch = run({{"cmd", "sketch.begin"}, {"plane", "XY"}, {"offset", z}})["sketch"]; aim(); }
    void aim() { const gp_Ax3 a = s.wait()->planes.at(sketch); to = [a](double x, double y, double z) { gp_Vec d(a.Location(), gp_Pnt(x, y, z)); return json{d.Dot(gp_Vec(a.XDirection())), d.Dot(gp_Vec(a.YDirection()))}; }; }
    void open(gp_Pnt p, gp_Dir n) {
        sketch = run({{"cmd", "sketch.begin"}, {"body", body}, {"face", face(p, n)}})["sketch"]; last.back() = sketch; const gp_Ax3 a = s.wait()->planes.at(sketch);
        to = [a](double x, double y, double z) { gp_Vec d(a.Location(), gp_Pnt(x, y, z)); return json{d.Dot(gp_Vec(a.XDirection())), d.Dot(gp_Vec(a.YDirection()))}; };
    }
    void circle(const json& at, const std::string& radius, double now, const std::string& right = "") {   // right: the distance from the middle of the part along X. The origin of a new sketch is at the middle of its face, and a hole moves this middle.
        const int g = run({{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {at}}, {"radius", now}})["ids"][0]; const json mid = {{"geo", g}, {"pos", 3}}; if (right.empty()) run({{"cmd", "sketch.constrain"}, {"type", "lock"}, {"a", mid}});
        else { const double o = to(0, 0, 0)[0]; run({{"cmd", "sketch.constrain"}, {"type", "distance_x"}, {"a", {{"geo", -1}, {"pos", 1}}}, {"b", mid}, {"expr", std::fabs(o) < 1e-6 ? right : right + "+" + text(o)}}); run({{"cmd", "sketch.constrain"}, {"type", "point_on"}, {"a", mid}, {"b", {{"geo", -1}, {"pos", 0}}}}); }
        run({{"cmd", "sketch.constrain"}, {"type", "radius"}, {"a", {{"geo", g}, {"pos", 0}}}, {"expr", radius}}); close(at, 0.3 * now, 1.8 * now);
    }
    void rect(const json& a, const json& b) { run({{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {a, b}}}); close({((double)a[0] + (double)b[0]) / 2, ((double)a[1] + (double)b[1]) / 2}, 0.2 * std::min(std::fabs((double)a[0] - (double)b[0]), std::fabs((double)a[1] - (double)b[1])), 0.8 * std::fabs((double)a[0] - (double)b[0])); }
    void inner(const Inner& i) { run({{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {json{(double)i.at[0] + (beside ? i.far : 1.5 * i.radius), i.at[1]}}}, {"radius", i.radius}}); }
    void close(const json& at, double radius, double far) { const int k = (int)last.size() - 1; inners[k] = {sketch, at, radius, far}; if (k == extra) inner(inners[k]); run({{"cmd", "sketch.close"}}); }
    int add(json c) { c["cmd"] = "feature.add"; if (body) c["body"] = body; const int k = run(c)["feature"]; last.back() = k; auto z = s.wait(); if (!z->errors.empty()) throw Skip{z->errors.begin()->second}; return k; }
    void base() {
        last.push_back(0);
        if (bracket) { body = add({{"type", "box"}, {"x", "len"}, {"y", "wid"}, {"z", "th"}, {"at", {"len/2", 0, 0}}, {"op", "new"}}); add({{"type", "box"}, {"x", "th"}, {"y", "wid"}, {"z", "hgt"}, {"at", {"th/2", 0, 0}}, {"op", "add"}}); return; }   // The bottom corner does not move.
        if (round) { body = add({{"type", "cylinder"}, {"radius", "rad"}, {"height", "hgt"}, {"op", "new"}}); return; } if (!gear) { plate(); const double h = v["hgt"] / 2; kept = run({{"cmd", "measure.add"}, {"a", {{"body", body}, {"face", face({x(0), y(0) + 1, h}, {-1, 0, 0})}}}, {"b", {{"body", body}, {"face", face({x(1), y(0) + 1, h}, {1, 0, 0})}}}})["id"]; return; }
        json c = {{"type", "gear"}, {"module", "mod"}, {"teeth", "teeth"}, {"height", "hgt"}, {"angle", "ang"}, {"at", {"0", "0", "0"}}, {"op", "new"}}; if (gear == 2 || gear == 3) { c["helix"] = "slant"; c["herringbone"] = gear == 3; } if (gear == 4) c["bevel"] = "teeth2"; body = add(c);
    }
    void plate() { body = add({{"type", "box"}, {"x", "len"}, {"y", "wid"}, {"z", "hgt"}, {"at", {middle ? "0" : "len/2", middle ? "0" : "wid/2", 0}}, {"op", "new"}}); }
    void make(const std::vector<Op>& ops, size_t n) {
        const Op& o = ops[n]; last.push_back(0); const double H = v["hgt"], r = v["bd"] / 2, K = v["kd"], h = v["bh"], T = v["th"]; const auto c = center(o.on >= 0 ? ops[(size_t)o.on].cell : o.cell); const int side = o.option & 1; const double out = side ? 1 : -1;
        auto on = [&](double z) { return gp_Pnt(c[0] + r * std::cos(0.7), c[1] + r * std::sin(0.7), z); };
        auto some = [&](auto at) { json e = json::array(); for (int i = 0; i < 4; ++i) if ((o.option + 1) >> i & 1) e.push_back(edge(at(i))); return e; };
        auto cut = [&](const char* length) { return add({{"type", "pocket"}, {"sketch", sketch}, {"length", length}}); };
        auto block = [&] { return add({{"type", "pad"}, {"sketch", sketch}, {"length", "bh"}, {"op", "add"}}); };
        auto bevel = [&](const json& e, const char* size) { return add({{"type", o.round ? "fillet" : "chamfer"}, {"edges", e}, {"radius", size}}); };
        auto mid = [](double z) { return gp_Pnt(0, 0, z); }; int f = 0; const gp_Pnt top(c[0], c[1], H); const gp_Dir up(0, 0, 1);
        switch (o.kind) {
            case Boss: open(top, up); circle(to(c[0], c[1], H), "bd/2", r); f = block(); if (o.option & 8) run({{"cmd", "feature.edit"}, {"feature", f}, {"begin", "-bh/4"}, {"length", "bh*1.25"}}); break;   // It starts in the solid
            case Pocket: open(top, up); rect(to(c[0] - 4, c[1] - 3, H), to(c[0] + 4, c[1] + 3, H)); f = cut("kd"); break;
            case Hole: open(top, up); circle(to(c[0], c[1], H), "bd/4", r / 2); f = side ? add({{"type", "pocket"}, {"sketch", sketch}, {o.option & 4 ? "to_next" : "through", true}}) : cut("kd"); break;
            case SideHole: open({x(side), c[1], H / 2}, {out, 0, 0}); circle(to(x(side), c[1], 4), "bd/4", r / 2); f = cut("kd"); break;
            case CornerEdges: f = bevel(some([&](int i) { return gp_Pnt(x(i & 1), y(i >> 1), H / 2); }), "fr"); if (o.round && o.option & 8) run({{"cmd", "feature.edit"}, {"feature", f}, {"radius2", "fr/2"}}); break;   // Two radii
            case TopEdges: f = bevel(some([&](int i) { return i < 2 ? gp_Pnt(c[0], y(i), H) : gp_Pnt(x(i - 2), c[1], H); }), "fr/2"); break;
            case Shell: f = add({{"type", "shell"}, {"faces", {face({c[0], c[1], 0}, {0, 0, -1})}}, {"thickness", "1.5"}}); break;
            case BossTop: f = bevel({edge(on(H + h))}, "fr/3"); break;
            case BossFoot: f = bevel({edge(on(H))}, "fr/3"); break;
            case BossHole: open({c[0], c[1], H + h}, up); circle(to(c[0], c[1], H + h), "bd/5", r / 2.5); f = cut(side ? "bh+1" : "bh/2"); break;
            case PocketCorners: f = add({{"type", "fillet"}, {"edges", some([&](int i) { return gp_Pnt(c[0] + (i & 1 ? 4 : -4), c[1] + (i & 2 ? 3 : -3), H - K / 2); })}, {"radius", "fr/2"}, {"radius2", o.option & 8 ? "fr/4" : ""}}); break;
            case Row: f = add({{"type", "linear"}, {"source", id[(size_t)o.on]}, {"axis", side ? "X" : "Y"}, {"count", "2"}, {"step", side ? "11" : "12"}}); if (o.option & 2) run({{"cmd", "feature.edit"}, {"feature", f}, {"count2", "2"}, {"step2", o.option & 4 ? "3.5" : "-3.5"}, {"skip", o.round ? json{{1, 1}} : json::array()}}); break;   // Two directions
            case Mirror: f = add({{"type", "mirror"}, {"source", id[(size_t)o.on]}, {"plane_body", body}, {"plane_face", face({x(0), c[1], H / 2}, {-1, 0, 0})}, {"plane_face2", face({x(1), c[1], H / 2}, {1, 0, 0})}}); break;
            case Block: open({c[0], y(side), H / 2}, {0, out, 0}); rect(to(c[0] - 3, y(side), 2), to(c[0] + 3, y(side), 6)); f = block(); break;
            case BlockEdge: f = bevel({edge({c[0], y(side) + out * h, 6})}, "fr/3"); break;
            case Draft: f = add({{"type", "draft"}, {"faces", {face({x(side), c[1], H / 2}, {out, 0, 0})}}, {"angle", "3"}, {"neutral_face", 0}}); break;
            case OpenTop: f = add({{"type", "shell"}, {"faces", {face({c[0], c[1], H}, up)}}, {"thickness", "wall"}}); break;
            case Posts: open({c[0], c[1], v["wall"]}, up); for (double k : {-7.0, 7.0}) run({{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {to(c[0] + k, c[1], v["wall"])}}}); run({{"cmd", "sketch.close"}});
                f = add({{"type", "screw_post"}, {"sketch", sketch}, {"height", "hgt/2"}, {"screw", o.round ? "M3" : "M2.5"}, {"foot", side ? "1" : ""}, {"op", "add"}}); break;
            case Vents: f = add({{"type", "fill"}, {"faces", {face({x(side), c[1], H / 2}, {out, 0, 0})}}, {"shape", o.round ? "round" : "honeycomb"}, {"size", "6"}, {"wall", "2"}, {"border", "4"}, {"depth", "wall"}}); break;
            case VentRow: open({c[0], y(side), H / 2}, {0, out, 0}); circle(to(c[0] - 8, y(side), 6), "fr/2", v["fr"] / 2); f = cut("wall"); last.push_back(0); f = add({{"type", "linear"}, {"source", f}, {"axis", "X"}, {"count", "cnt"}, {"step", "4"}}); last.erase(last.end() - 2); break;   // At 6 mm, because the sketch stays at its position. At H / 3, a larger box could then have the hole behind a clip.
            case Skirt: open({c[0], c[1], 0}, {0, 0, -1}); run({{"cmd", "sketch.construction"}, {"on", false}, {"ids", run({{"cmd", "sketch.project"}, {"body", body}, {"face", face({c[0], c[1], 0}, {0, 0, -1})}})["ids"]}}); run({{"cmd", "sketch.close"}}); f = block(); break;
            case Lid: { const char* kinds[] = {"edge", "snap", "screws", "clips"}; f = add({{"type", "lid"}, {"plane_body", body}, {"plane_face", face({x(0), c[1], H}, up)}, {"kind", kinds[o.option % 4]}}); break; }
            case Copy: { const int main = body, k = add({{"type", "copy"}, {"dy", "wid+20"}}); last.push_back(0); body = k; const json e = {edge({x(side), y(0) + v["wid"] + 20, H / 2})}; f = bevel(e, "fr"); body = main; last.erase(last.end() - 2); break; }
            case Board: case Insert: {   // A solid on the top face. Then the main solid gets a space for it, or the two solids become one.
                const int main = body; body = 0; const std::array<std::string, 3> far = {"0", "300", "0"}; last.push_back(0); int k = 0;
                if (o.kind == Board) k = add({{"type", "box"}, {"x", "len/4"}, {"y", "kd+6"}, {"z", "bh"}, {"at", far}, {"op", "new"}});
                else { k = run({{"cmd", "import"}, {"path", partFile}, {"at", {0, 300, 0}}, {"set", {{"a", "bd+6"}, {"b", "kd+6"}}}})["feature"]; last.back() = k; }
                body = k; const int under = face({0, 300, 0}, {0, 0, -1}); body = main; last.push_back(0); json c = {{"cmd", "feature.add"}, {"type", "place"}, {"body", k}, {"to_body", main}, {"pairs", {{{"face", under}, {"to_face", face(top, up)}}}}, {"x", o.option & 2 ? "8" : "-8"}, {"y", "fr"}, {"distance", "-1"}};
                last.back() = run(c)["feature"]; if (auto z = s.wait(); !z->errors.empty()) throw Skip{z->errors.begin()->second}; last.push_back(0);
                f = side ? add({{"type", "boolean"}, {"op", "cut"}, {"body2", k}, {"keep", true}, {"clearance", "0.3"}, {"exit", "z"}}) : add({{"type", "boolean"}, {"op", "add"}, {"body2", k}}); last.erase(last.end() - 4, last.end() - 1); break; }
            case Peg: case Hinge: {   // A pin in a hole, and possibly a joint at the edge of the hole
                const double q = v["bd"] / 4; const gp_Pnt at(c[0] + q * std::cos(0.7), c[1] + q * std::sin(0.7), H); const int main = body; body = 0; last.push_back(0);
                const int k = add({{"type", "cylinder"}, {"radius", "bd/4-0.2"}, {"height", "bh+2"}, {"at", {"0", "300", "0"}}, {"op", "new"}}); body = k; const double p = q - 0.2; const int low = edge({p * std::cos(0.7), 300 + p * std::sin(0.7), 0}); body = main; last.push_back(0);
                f = run({{"cmd", "feature.add"}, {"type", "place"}, {"body", k}, {"to_body", main}, {"pairs", {{{"edge", low}, {"to_edge", edge(at)}}}}, {"distance", "-1"}})["feature"]; last.back() = f; if (auto z = s.wait(); !z->errors.empty()) throw Skip{z->errors.begin()->second};
                last.erase(last.end() - 3, last.end() - 1); if (o.kind == Hinge) run({{"cmd", "joint.set"}, {"kind", "hinge"}, {"body", k}, {"to", main}, {"on", main}, {"edge", edge(at)}}); break; }
            case Split: { const int k = add({{"type", "split"}, {"plane_body", body}, {"plane_face", face({x(0), c[1], H / 2}, {-1, 0, 0})}, {"plane_face2", face({x(1), c[1], H / 2}, {1, 0, 0})}}); last.push_back(0); f = add({{"type", "pins"}, {"split", k}, {"places", "auto"}, {"pin_size", "3"}, {"pin_depth", "3"}}); last.erase(last.end() - 2); break; }
            case Fasten: {   // A cover below the part, with screws from below
                const int main = body; body = 0; last.push_back(0); const int k = add({{"type", "box"}, {"x", "len"}, {"y", "wid"}, {"z", "bh+2"}, {"at", {middle ? "0" : "len/2", middle ? "0" : "wid/2", "-bh-2"}}, {"op", "new"}}); last.push_back(0); body = k; open({c[0], c[1], -h - 2}, {0, 0, -1});
                for (double d : {0.0, 22.0}) if (!d || o.cell % 3 == 0) run({{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {to(c[0] + d, c[1], -h - 2)}}}); run({{"cmd", "sketch.close"}}); last.push_back(0);
                f = add({{"type", "screws"}, {"sketch", sketch}, {"screw", o.round ? "M2" : "M2.5"}, {"end", std::array<const char*, 3>{"thread", "insert", "nut"}[(size_t)o.option % 3]}, {"head", o.option & 4 ? "counterbore" : o.option & 8 ? "countersink" : "none"}, {"model", side == 1}}); body = main; last.erase(last.end() - 4, last.end() - 1); break; }
            case Hub: open(mid(H), up); circle(to(0, 0, H), "hub/2", v["hub"] / 2); f = block(); break;
            case Bore: { const double z = H + (o.on >= 0 ? h : 0); open(mid(z), up); circle(to(0, 0, z), "bd/2", r); f = add({{"type", "pocket"}, {"sketch", sketch}, {"through", true}}); break; }
            case Key: { const double z = H + (o.cell ? h : 0); open(mid(z), up); rect(to(-1, 0, z), to(1, 4.5, z)); f = cut("bh"); break; }
            case HubFoot: f = bevel({edge({v["hub"] / 2 * std::cos(0.7), v["hub"] / 2 * std::sin(0.7), H})}, "fr/3"); break;
            case BoreEdge: f = bevel({edge({r * std::cos(-0.7), r * std::sin(-0.7), 0})}, "fr/2"); break;
            case Spokes: { open(mid(H), up); const double q = v["hub"] / 2 + 2; circle(to(q, 0, H), "fr", v["fr"]); f = add({{"type", "pocket"}, {"sketch", sketch}, {"through", true}}); last.push_back(0); f = add({{"type", "polar"}, {"source", f}, {"axis", "Z"}, {"count", "cnt"}, {"angle", "360"}}); last.erase(last.end() - 2); break; }
            case Second: {   // A gear that fits, with a chamfer at one end of its hole
                const int main = body; body = 0; json q = {{"type", "gear"}, {"op", "new"}, {"mate", main}, {"around", "ang*3"}, {"bore", "4"}}; if (gear != 4) q["teeth"] = "teeth2"; const int k = add(q); last.push_back(0); body = k; const double a = v["ang"] * 3 * 0.017453292519943295; const gp_Vec n = gear == 4 ? gp_Vec(-std::cos(a), -std::sin(a), 0) : gp_Vec(0, 0, 1); int best = 0; double far = -1e300;
                auto z = s.wait(); const auto it = z->bodies.find(k); if (it == z->bodies.end()) throw Skip{"no gear"}; TopTools_IndexedMapOfShape m; TopExp::MapShapes(it->second.shape, TopAbs_EDGE, m);
                for (int i = 1; i <= m.Extent(); ++i) { const BRepAdaptor_Curve l(TopoDS::Edge(m(i))); if (l.GetType() != GeomAbs_Circle || std::fabs(l.Circle().Radius() - 2) > 1e-6) continue; const double at = gp_Vec(gp_Pnt(0, 0, 0), l.Circle().Location()).Dot(n); if (at > far) { far = at; best = i; } }
                if (!best) throw Skip{"no edge"}; f = bevel({best}, "fr/4"); body = main; last.erase(last.end() - 2); break; }
            case Flange: open(mid(0), {0, 0, -1}); circle(to(0, 0, 0), "rad+7", v["rad"] + 7); f = add({{"type", "pad"}, {"sketch", sketch}, {"length", "kd"}, {"op", "add"}}); break;
            case BoltCircle: { open({v["rad"] + 3, 0, 0}, up); circle(to(v["rad"] + 3.5, 0, 0), "fr", v["fr"], "rad+3.5"); f = cut("kd"); last.push_back(0); f = add({{"type", "polar"}, {"source", f}, {"axis_body", body}, {"axis_face", tube({0, v["rad"], H / 2}, v["rad"])}, {"count", "cnt+1"}, {"angle", "360"}}); last.erase(last.end() - 2); break; }
            case TopRim: f = bevel({edge({v["rad"] * std::cos(-0.7), v["rad"] * std::sin(-0.7), H})}, "fr/2"); break;
            case ScrewThread: f = add({{"type", "thread"}, {"faces", {tube({0, -v["rad"], H}, v["rad"])}}, {"pitch", "1.5"}, {"length", "hgt/2"}}); break;
            case Grip: f = add({{"type", "fill"}, {"faces", {tube({0, -v["rad"], H / 2}, v["rad"])}}, {"shape", o.round ? "grip" : "round"}, {"size", "4"}, {"wall", "2"}, {"border", "2"}, {"depth", "0.6"}}); break;
            case Flat: open(mid(H), up); rect(to(-40, 6, H), to(40, 40, H)); f = cut("hgt/3"); break;
            case FlatEdge: f = add({{"type", "fillet"}, {"edges", {edge({0, 6, H - H / 3})}}, {"radius", "fr/2"}}); break;
            case CrossHole: this->side(); circle(to(0, 0, 5), "fr", v["fr"]); f = add({{"type", "pocket"}, {"sketch", sketch}, {"through", true}, {"through2", true}}); break;
            case CrossEdge: f = bevel({edge({0, out * v["rad"], 5 + v["fr"]})}, "fr/4"); break;
            case Groove: this->side(); rect(to(6, 0, 7), to(40, 0, 8.5)); f = add({{"type", "groove"}, {"sketch", sketch}, {"axis", -2}, {"angle", "360"}}); break;
            case Label: { const int on = tube({0, -v["rad"], H / 2}, v["rad"]); sketch = run({{"cmd", "sketch.begin"}, {"body", body}, {"face", on}, {"at", {0, -v["rad"], 10}}})["sketch"]; last.back() = sketch; circle({0, 0}, "fr", v["fr"]); f = add({{"type", "wrap"}, {"sketch", sketch}, {"height", "0.6"}, {"op", side ? "add" : "cut"}}); break; }
            case Cup: f = add({{"type", "shell"}, {"faces", {face(mid(H), up)}}, {"thickness", "wall"}}); break;
            case TopBore: open(mid(H), up); circle(to(0, 0, H), "bd/2", r); f = side ? add({{"type", "pocket"}, {"sketch", sketch}, {"through", true}}) : cut("hgt-2"); break;
            case InnerFillet: f = add({{"type", "fillet"}, {"edges", {edge({T, 0, T})}}, {"radius", "fr"}}); break;
            case RibLine: this->side(); run({{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {to(1, 0, 24), to(24, 0, 1)}}}); run({{"cmd", "sketch.close"}}); f = add({{"type", "rib"}, {"sketch", sketch}, {"thickness", "wall"}}); break;
            case Screws: case UpScrews: { const bool low = o.kind == Screws; if (low) open({v["len"] / 2, 0, T}, up); else open({T, 0, H / 2}, {1, 0, 0}); for (double k : {-7.0, 7.0}) run({{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {low ? to(17, k, T) : to(T, k, 26)}}}); run({{"cmd", "sketch.close"}});
                f = add({{"type", "hole"}, {"sketch", sketch}, {"screw", low ? "M3" : "M2.5"}, {"through", true}, {"head", o.round ? "countersink" : side ? "counterbore" : "none"}}); break; }
            case Bar: open({T, 0, H / 2}, {1, 0, 0}); circle(to(T, 7, 16), "fr", v["fr"]); f = add({{"type", "pad"}, {"sketch", sketch}, {"to_body", body}, {"to_face", face({v["len"], 0, T / 2}, {1, 0, 0})}, {"op", "add"}}); break;
            case BarEdge: f = bevel({edge({v["len"], 7 + v["fr"] * std::cos(0.7), 16 + v["fr"] * std::sin(0.7)})}, "fr/4"); break;
            case Slot: open({v["len"] / 2, 0, T}, up); rect(to(27, -4, T), to(30, 4, T)); f = add({{"type", "pocket"}, {"sketch", sketch}, {"through", true}}); break;
            case Copies: { open({v["len"] / 2, 0, T}, up); circle(to(12, -12, T), "fr", v["fr"]); const int k = add({{"type", "pad"}, {"sketch", sketch}, {"length", "bh"}, {"op", "add"}}); last.push_back(0); open({v["len"] / 2, 0, T}, up); for (double q : {12.0, 21.0, 30.0}) run({{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {to(q, -12, T)}}}); run({{"cmd", "sketch.close"}});
                f = add({{"type", "point_pattern"}, {"source", k}, {"sketch", sketch}}); last.erase(last.end() - 2); break; }
            case EndCorners: f = bevel({edge({v["len"], -v["wid"] / 2, T / 2}), edge({v["len"], v["wid"] / 2, T / 2})}, "fr*1.5"); break;
            case UpCorners: f = bevel({edge({T / 2, -v["wid"] / 2, H}), edge({T / 2, v["wid"] / 2, H})}, "fr*1.5"); break;
            case UpEdge: f = bevel({edge({0, 0, H})}, "fr/2"); break;
            case Through: this->side(); circle(to(2.4, 0, 31), "fr/2", v["fr"] / 2); f = add({{"type", "pocket"}, {"sketch", sketch}, {"through", true}, {"through2", true}}); break;
            case Twin: f = add({{"type", "mirror"}, {"source", 0}, {"plane_body", body}, {"plane_face", side ? face({v["len"], 0, T / 2}, {1, 0, 0}) : face({0, 0, 12}, {-1, 0, 0})}}); break;
            case TaperBoss: open(top, up); circle(to(c[0], c[1], H), "bd/2", r); f = add({{"type", "pad"}, {"sketch", sketch}, {"length", "bh"}, {"taper", side ? "5" : "-5"}, {"op", "add"}}); break;
            case TaperRim: { const double q = r - out * h * std::tan(5 * 0.017453292519943295); f = bevel({edge({c[0] + q * std::cos(0.7), c[1] + q * std::sin(0.7), H + h})}, "fr/4"); break; }
            case WallPad: open(top, up); run({{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {to(c[0] - 4, c[1], H), to(c[0] + 4, c[1], H)}}}); run({{"cmd", "sketch.close"}}); f = add({{"type", "pad"}, {"sketch", sketch}, {"length", "bh"}, {"thin", "wall"}, {"op", "add"}}); break;
            case WallRim: f = bevel({edge({c[0], c[1] + out * v["wall"] / 2, H + h})}, "wall/4"); break;
            case LoftTop: { open(top, up); circle(to(c[0], c[1], H), "bd/2", r); const int low = sketch; last.push_back(0); flatAt("hgt+bh"); if (o.round) circle(to(c[0], c[1], H + h), "bd/3", r / 1.5); else rect(to(c[0] - 2, c[1] - 2, H + h), to(c[0] + 2, c[1] + 2, H + h)); f = add({{"type", "loft"}, {"sketches", {low, sketch}}, {"op", "add"}}); last.erase(last.end() - 2); break; }
            case SweepUp: { flatAt("5"); circle(to(c[0], c[1], 5), "fr", v["fr"]); const int shape = sketch; last.push_back(0); last.back() = sketch = run({{"cmd", "sketch.begin"}, {"plane", "XZ"}, {"offset", text(-c[1])}})["sketch"]; aim();
                for (auto [a, e] : {std::pair{gp_Pnt(c[0], c[1], 5), gp_Pnt(c[0], c[1], 24)}, {gp_Pnt(c[0], c[1], 24), gp_Pnt(c[0] + 7, c[1], 24)}}) run({{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {to(a.X(), a.Y(), a.Z()), to(e.X(), e.Y(), e.Z())}}}); run({{"cmd", "sketch.close"}}); f = add({{"type", "sweep"}, {"sketch", shape}, {"path", sketch}, {"op", "add"}}); last.erase(last.end() - 2); break; }
            case PipeUp: f = add({{"type", "pipe"}, {"diameter", "fr*2"}, {"bend", "fr*1.5"}, {"op", "add"}, {"points", {{c[0], c[1], "hgt-2"}, {c[0], c[1], "hgt+bh+6"}, {c[0] + 7, c[1], "hgt+bh+6"}}}}); break;
            case PathCopies: { open(top, up); circle(to(c[0], c[1], H), "fr", v["fr"]); const int k = cut("kd"); last.push_back(0); open(top, up); run({{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {to(c[0], c[1], H), to(c[0] + 22, c[1], H)}}}); run({{"cmd", "sketch.close"}}); f = add({{"type", "path_pattern"}, {"source", k}, {"path", sketch}, {"count", "cnt+1"}}); last.erase(last.end() - 2); break; }
            case Bigger: f = add({{"type", "move_faces"}, {"faces", {tube({c[0] + r / 2, c[1], H}, r / 2)}}, {"radius", "bd/4+0.5"}}); break;
            case Gone: f = add({{"type", "remove_faces"}, {"faces", {tube({c[0] + r / 2, c[1], H}, r / 2)}}}); break;
            case MoveTop: f = add({{"type", "move_faces"}, {"faces", {face({x(0), y(0), H}, up)}}, {"distance", side ? "fr" : "-fr"}}); break;
            case MoveSide: f = add({{"type", "move_faces"}, {"faces", {face({x(1), y(0), 0}, {1, 0, 0})}}, {"distance", o.round ? "fr" : "-fr"}}); break;
            case Kinds: case ShapeKinds: break;
        }
        id[n] = f;
    }
};
// A box with a lid
static std::vector<Op> boxOps(const std::function<int(int)>& R, size_t many) {
    std::vector<Op> ops; auto put = [&](Kind k) { ops.push_back({k, 1 + 3 * R(2), R(15), -1, R(2) > 0}); }; auto has = [&](Kind k, int side) { return std::any_of(ops.begin(), ops.end(), [&](auto& o) { return o.kind == k && (side < 0 || (o.option & 1) == side); }); };
    if (R(3)) put(CornerEdges); if (R(4) == 0) put(Skirt); put(OpenTop);
    for (int t = 0; t < 40 && ops.size() + 1 < many; ++t) {
        const Kind l[] = {Posts, Vents, VentRow, SideHole, Block, Skirt}; const Kind k = l[R(6)]; put(k); const Op o = ops.back(); ops.pop_back();
        if (has(k, k == Posts || k == Skirt ? -1 : o.option & 1) || ((k == SideHole || k == Vents) && has(k == Vents ? SideHole : Vents, o.option & 1)) || (k == VentRow && has(Block, o.option & 1)) || (k == Block && has(VentRow, o.option & 1))) continue;
        ops.push_back(o);
    }
    put(Lid); return ops;
}
// A gear with a hub, a hole and a second gear
static std::vector<Op> gearOps(const std::function<int(int)>& R) {
    std::vector<Op> ops; auto put = [&](Kind k, int cell, int on) { ops.push_back({k, cell, R(15), on, R(2) > 0}); return (int)ops.size() - 1; }; const int hub = R(4) ? put(Hub, 0, -1) : -1; if (R(2)) put(Spokes, 0, -1);
    if (R(3) == 0) put(Second, 0, -1); if (hub >= 0 && R(2)) put(HubFoot, 0, hub); const int bore = R(4) ? put(Bore, 0, hub) : -1; if (bore >= 0 && R(2)) put(Key, hub >= 0, hub >= 0 ? hub : bore); if (bore >= 0 && R(2)) put(BoreEdge, 0, bore); return ops;
}
// A turned part
static std::vector<Op> roundOps(const std::function<int(int)>& R, size_t many) {
    std::vector<Op> ops; auto find = [&](Kind k) { for (size_t i = 0; i < ops.size(); ++i) if (ops[i].kind == k) return (int)i; return -1; };
    for (int t = 0; t < 80 && ops.size() < many; ++t) {
        Op o{(Kind)(Flange + R(TopBore - Flange + 1)), 0, R(15), -1, R(2) > 0}; if (find(o.kind) >= 0) continue; auto after = [&](Kind k) { o.on = find(k); return o.on >= 0; };
        if ((o.kind == BoltCircle && !after(Flange)) || (o.kind == FlatEdge && !after(Flat)) || (o.kind == CrossEdge && !after(CrossHole))) continue;
        if ((o.kind == Cup && find(TopBore) >= 0) || (o.kind == TopBore && find(Cup) >= 0) || (o.kind == ScrewThread && (find(Grip) >= 0 || R(2))) || (o.kind == Grip && find(ScrewThread) >= 0)) continue;
        ops.push_back(o);
    }
    return ops;
}
// A bracket from two plates
static std::vector<Op> bracketOps(const std::function<int(int)>& R, size_t many) {
    std::vector<Op> ops; auto find = [&](Kind k) { for (size_t i = 0; i < ops.size(); ++i) if (ops[i].kind == k) return (int)i; return -1; };
    for (int t = 0; t < 80 && ops.size() < many; ++t) {
        Op o{(Kind)(InnerFillet + R(Twin - InnerFillet)), 0, R(15), -1, R(2) > 0}; if (find(o.kind) >= 0) continue;
        if (o.kind == BarEdge) { o.on = find(Bar); if (o.on < 0) continue; }
        if (o.kind == InnerFillet && find(RibLine) >= 0) continue;   // The rib divides this edge.
        ops.push_back(o);
    }
    if (R(3) == 0) ops.push_back({Twin, 0, R(15), -1, false}); return ops;
}
// A plate with other shapes
static std::vector<Op> shapeOps(const std::function<int(int)>& R, size_t many) {
    std::vector<Op> ops; std::set<int> cells; std::set<std::pair<int, int>> used; auto one = [&](Kind k) { std::vector<int> l; for (size_t i = 0; i < ops.size(); ++i) if (ops[i].kind == k) l.push_back((int)i); return l.empty() ? -1 : l[(size_t)R((int)l.size())]; };
    for (int t = 0; t < 200 && ops.size() < many; ++t) {
        Op o{(Kind)(TaperBoss + R(MoveTop - TaperBoss + 3)), R(6), R(15), -1, R(2) > 0}; if (o.kind == MoveTop) o.kind = Hole; else if (o.kind == MoveSide) o.kind = CornerEdges; else if (o.kind == ShapeKinds) o.kind = SideHole;
        if (o.kind == TaperRim || o.kind == WallRim || o.kind == Bigger || o.kind == Gone) { o.on = one(o.kind == TaperRim ? TaperBoss : o.kind == WallRim ? WallPad : Hole); if (o.on < 0 || !used.insert({o.kind == WallRim || o.kind == TaperRim ? 1 : 2, o.on}).second) continue; if (o.kind == TaperRim) o.option = ops[(size_t)o.on].option; }
        else if (o.kind == CornerEdges || o.kind == SideHole) { if (!used.insert({o.kind * 2 + (o.option & 1), 0}).second || (o.kind == CornerEdges && one(CornerEdges) >= 0)) continue; }
        else if (o.kind == PathCopies) { o.cell = o.cell / 3 * 3; if (cells.count(o.cell) || cells.count(o.cell + 1) || cells.count(o.cell + 2)) continue; for (int i : {0, 1, 2}) cells.insert(o.cell + i); }
        else if (!cells.insert(o.cell).second) continue;
        ops.push_back(o);
    }
    if (R(3) == 0) ops.push_back({MoveTop, 0, R(15), -1, false}); if (R(3) == 0) ops.push_back({MoveSide, 0, R(15), -1, R(2) > 0}); return ops;
}
// Adds features with more than one solid at random positions.
static void addSolids(std::vector<Op>& ops, const std::function<int(int)>& R) {
    for (int t = 1 + R(3); t > 0; --t) {
        const Kind l[] = {Copy, Board, Insert, Peg, Hinge, Split, Fasten}; Op o{l[R(7)], R(6), R(15), -1, R(2) > 0}; size_t at = ops.size() - (size_t)R((int)std::min<size_t>(ops.size(), 5));
        if (std::any_of(ops.begin(), ops.end(), [&](auto& q) { return q.kind == o.kind || (q.kind >= Peg && q.kind <= Hinge && o.kind >= Peg && o.kind <= Hinge); })) continue;
        if (o.kind == Split) at = ops.size();
        if (o.kind == Peg || o.kind == Hinge) { for (size_t i = 0; i < ops.size(); ++i) if (ops[i].kind == Hole) o.on = (int)i; if (o.on < 0) continue; at = std::max(at, (size_t)o.on + 1); }
        for (auto& q : ops) if (q.on >= (int)at) ++q.on;
        ops.insert(ops.begin() + (std::ptrdiff_t)at, o);
    }
}
// A list of features that fit together
static std::vector<Op> randomOps(const std::function<int(int)>& R, size_t many) {
    std::vector<Op> ops; std::set<int> cells; std::set<std::pair<int, int>> used;
    auto one = [&](Kind k) { std::vector<int> l; for (size_t i = 0; i < ops.size(); ++i) if (ops[i].kind == k) l.push_back((int)i); return l.empty() ? -1 : l[(size_t)R((int)l.size())]; };
    auto has = [&](Kind k) { return std::any_of(ops.begin(), ops.end(), [&](auto& o) { return o.kind == k; }); };
    for (int t = 0; t < 300 && ops.size() < many; ++t) {
        Op o{(Kind)R(Kinds), R(6), R(15), -1, R(2) > 0}; const int side = o.option & 1;
        switch (o.kind) {
            case Pocket: if (has(Shell)) continue; [[fallthrough]];   // A pocket through a thin wall has two edges at each corner. Then a test does not know the correct one.
            case Boss: case Hole: if (!cells.insert(o.cell).second) continue; break;
            case Block: o.cell %= 3; [[fallthrough]];
            case SideHole: if (!used.insert({o.kind * 2 + side, o.cell}).second) continue; break;
            case CornerEdges: case TopEdges: if (has(o.kind)) continue; break;
            case Shell: if (has(Shell) || has(Pocket) || R(3)) continue; break;
            case Draft: if (R(3) || !used.insert({o.kind * 2 + side, 0}).second) continue; break;
            case Row: case Mirror: {
                o.on = one((Kind)R(3)); if (o.on < 0 || R(2)) continue; const int c = ops[(size_t)o.on].cell; if (o.kind == Row && (side ? c % 3 == 2 : c > 2)) continue;
                if (!cells.insert(o.kind == Mirror ? 2 - c % 3 + c / 3 * 3 : side ? c + 1 : c + 3).second) continue; break; }
            default: o.on = one(o.kind == PocketCorners ? Pocket : o.kind == BlockEdge ? Block : Boss); if (o.on < 0 || !used.insert({o.kind * 2, o.on}).second) continue; if (o.kind == BlockEdge) o.option = ops[(size_t)o.on].option;
        }
        ops.push_back(o);
    }
    return ops;
}
static void setSizes(Session& s, const Sizes& v) { s.exec({{"cmd", "group.begin"}}); if (getenv("TRACE")) { std::printf("  sizes"); for (auto& [k, x] : v) std::printf(" %s=%s", k.c_str(), text(x).c_str()); std::printf("\n"); } for (auto& [k, x] : v) s.exec({{"cmd", "var.set"}, {"name", k}, {"expr", text(x)}}); s.exec({{"cmd", "group.end"}}); }
struct State { double volume = 0; std::string errors; double place = 0; };   // place: the sum of the centers of the solids and the joints, each with its volume. It is exact to approximately 0.01 mm
static State state(Session& s) { State r; auto z = s.wait(); for (auto& [i, e] : z->errors) r.errors += std::to_string(i) + ": " + e + "; "; for (auto& [i, b] : z->bodies) { Vec3 c; const double v = exactVolume(b.shape, &c); r.volume += v; r.place += v * (c.x + 2 * c.y + 3 * c.z); }
    const json j = s.state(); if (j.contains("joints")) for (auto& k : j["joints"]) { const json& p = k.at("at"); r.place += r.volume * (p[0].get<double>() + 2 * p[1].get<double>() + 3 * p[2].get<double>()); }
    if (j.contains("measurements")) for (auto& k : j["measurements"]) { if (k.contains("error")) r.errors += "measurement: " + k["error"].get<std::string>() + "; "; else r.place += r.volume * k["value"].get<double>(); }
    return r; }
// Makes the part. It gives the number of the feature that is not possible, or -1. "without" is a feature to leave out.
static int makePart(Builder& b, const std::vector<Op>& ops, int without = -1) {
    setSizes(b.s, b.v); b.id.assign(ops.size(), 0); size_t n = 0;
    try { b.base(); for (; n < ops.size(); ++n) if ((int)n != without) b.make(ops, n); else b.last.push_back(0); } catch (const Skip& k) { if (getenv("TRACE")) std::printf("  not possible: %s\n", k.why.c_str()); return (int)n; }
    return -1;
}
int main(int n, char** a) {
    const int first = n > 1 ? atoi(a[1]) : 1, count = n > 2 ? atoi(a[2]) : 10, many = n > 3 ? atoi(a[3]) : 14; { partFile = "/tmp/change_part" + std::to_string(getpid()) + ".vrcad"; Session s; setSizes(s, {{"a", 14}, {"b", 10}}); const int p = s.exec({{"cmd", "feature.add"}, {"type", "box"}, {"x", "a"}, {"y", "b"}, {"z", "3"}, {"op", "new"}})["feature"]; s.exec({{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "b/5"}, {"height", "5"}, {"body", p}, {"op", "cut"}}); s.wait(); s.exec({{"cmd", "save"}, {"path", partFile}}); }
    int faults = 0, changes = 0, skipped = 0; const std::string file = "/tmp/change" + std::to_string(getpid()) + ".vrcad";
    for (int seed = first; seed < first + count; ++seed) {
        std::mt19937 r((unsigned)seed); auto R = [&](int m) { return (int)(r() % (unsigned)m); };
        const int gear = getenv("GEARS") ? 1 + R(4) : 0; const bool round = getenv("ROUND"), bracket = getenv("BRACKET"), shapes = getenv("SHAPES"), box = R(3) == 0 && !round && !bracket && !shapes;
        auto pick = [&] { Sizes v; v["len"] = 42 + R(20); v["wid"] = 32 + R(14); v["hgt"] = 9 + R(10); v["bd"] = 5 + R(8) * 0.5; v["bh"] = 2 + R(10) * 0.5; v["kd"] = 2 + R(9) * 0.5; v["fr"] = 1 + R(5) * 0.25; v["wall"] = 1.6 + R(5) * 0.3; v["cnt"] = 2 + R(3); if (box) v["hgt"] += 12; if (gear) { v["teeth"] = 20 + R(16); v["teeth2"] = 20 + R(16); v["mod"] = 1.5 + R(4) * 0.25; v["ang"] = R(40); v["slant"] = R(50) - 25; v["hub"] = v["bd"] + 6; v["hgt"] = 4 + R(6); } if (bracket) { v["len"] = 36 + R(20); v["hgt"] = 36 + R(20); v["th"] = 4.5 + R(7) * 0.5; } if (round) { v["rad"] = 9 + R(13) * 0.5; v["hgt"] = 14 + R(12); } return v; };
        const Sizes A = pick(); const bool middle = R(2); std::vector<Op> ops = gear ? gearOps(R) : round ? roundOps(R, (size_t)many) : bracket ? bracketOps(R, (size_t)many) : shapes ? shapeOps(R, (size_t)many) : box ? boxOps(R, (size_t)many) : randomOps(R, (size_t)many); if (!gear && !round && !bracket && !shapes && R(2)) addSolids(ops, R); if (getenv("FASTEN") && std::none_of(ops.begin(), ops.end(), [](auto& o) { return o.kind == Fasten; })) ops.push_back({Fasten, R(6), R(15), -1, R(2) > 0});   // FASTEN=1: a screw connection in each part
        for (;;) {   // Remove the features that are not possible with the first sizes, and the features that use them.
            Session s; Builder b{s, A, middle, gear, round, bracket}; const int bad = makePart(b, ops); if (bad < 0) break; std::vector<Op> l; std::vector<int> now(ops.size(), -1);
            for (size_t i = 0; i < ops.size(); ++i) { Op o = ops[i]; if ((int)i == bad || (o.on >= 0 && now[(size_t)o.on] < 0)) continue; if (o.on >= 0) o.on = now[(size_t)o.on]; now[i] = (int)l.size(); l.push_back(o); } ops = l;
        }
        if (ops.size() < 2) continue;
        Session s; Builder b{s, A, middle, gear, round, bracket}; makePart(b, ops); const State start = state(s);
        std::string list = "Features:"; for (size_t i = 0; i < ops.size(); ++i) list += " " + std::to_string(b.id[i]) + "/" + std::to_string(ops[i].kind);   // The number of the feature and its Kind
        auto compare = [&](const std::string& what, const State& got, const State& want) { ++changes; if (got.errors.empty() && std::fabs(got.volume - want.volume) < 1e-5 * want.volume && std::fabs(got.place - want.place) < 0.03 * want.volume) return true; ++faults; std::fflush(stdout); std::printf("FAULT seed %d, %s: volume %.4f, not %.4f, place %.4f, not %.4f. %s%s\n", seed, what.c_str(), got.volume, want.volume, got.place / want.volume, want.place / want.volume, got.errors.substr(0, 300).c_str(), list.c_str()); std::fflush(stdout); return false; };
        auto alone = [&](int k) { return !(ops[(size_t)k].kind == OpenTop && ops.back().kind >= Lid) && ops[(size_t)k].kind != VentRow && ops[(size_t)k].kind != Spokes && ops[(size_t)k].kind != Second && ops[(size_t)k].kind != BoltCircle && ops[(size_t)k].kind != PathCopies && ops[(size_t)k].kind != Copies && (ops[(size_t)k].kind < Copy || ops[(size_t)k].kind > Fasten) && std::none_of(ops.begin(), ops.end(), [&](auto& o) { return o.on == k; }); };
        // A new lid on a closed solid cuts the solid, and a finished lid gives an error. Thus the opening of the box stays.
        {   // The file of the part gives the same part
            Session o; s.exec({{"cmd", "save"}, {"path", file}}); o.exec({{"cmd", "load"}, {"path", file}}); if (!compare("opened file", state(o), start)) continue;
        }
        bool good = true;   // After a fault, the part is different. Then the next comparisons show nothing new.
        for (int t = 0; t < 4 && good; ++t) {   // Other sizes, and the first sizes again
            const Sizes P = pick(); Sizes B = t == 3 ? P : A; std::string what = "sizes"; if (t < 3) for (int i = R(2); i >= 0; --i) { auto k = P.begin(); std::advance(k, R((int)P.size())); B[k->first] = k->second; what += " " + k->first + "=" + text(k->second); }
            Session f; Builder g{f, B, middle, gear, round, bracket}; if (makePart(g, ops) >= 0) { ++skipped; continue; }
            setSizes(s, B); good = compare(what, state(s), state(f)); setSizes(s, A); good = good && compare(what + " and back", state(s), start);
        }
        for (int t = 0; t < 3 && good; ++t) {   // Hide a feature. Then make a part without it, and add it later.
            const int k = R((int)ops.size()); if (!alone(k)) continue; const std::string name = "feature " + std::to_string(b.id[(size_t)k]); Session f; Builder g{f, A, middle, gear, round, bracket}; if (makePart(g, ops, k) >= 0) { ++skipped; continue; }
            s.exec({{"cmd", "feature.suppress"}, {"feature", b.id[(size_t)k]}, {"on", true}}); good = compare(name + " hidden", state(s), state(f)); s.exec({{"cmd", "feature.suppress"}, {"feature", b.id[(size_t)k]}, {"on", false}}); good = good && compare(name + " shown again", state(s), start);
            if (ops[(size_t)k].kind == Groove && good) continue;   // It divides the face of a thread. No person can know the correct half.
            int before = 0; for (int i = 0; i <= k; ++i) if (g.last[(size_t)i]) before = g.last[(size_t)i]; f.exec({{"cmd", "history.marker"}, {"feature", before}}); f.wait();
            try { g.make(ops, (size_t)k); } catch (const Skip&) { ++skipped; continue; } f.exec({{"cmd", "history.marker"}, {"feature", 0}}); compare(name + " added later", state(f), start);
        }
        for (int t = 0; t < 3 && good && !b.inners.empty(); ++t) {   // Add a circle to an early sketch
            auto i = b.inners.begin(); std::advance(i, R((int)b.inners.size())); Session f; Builder g{f, A, middle, gear, round, bracket}; g.extra = i->first; b.beside = g.beside = R(2);
            if (!b.beside && std::any_of(ops.begin(), ops.end(), [](auto& o) { return o.kind >= Copy && o.kind <= Split; })) continue;   // These select the nearest flat face, and a post inside a pocket can be nearer than the face around it.
            if (makePart(g, ops) >= 0) { ++skipped; continue; }
            b.run({{"cmd", "sketch.open"}, {"sketch", i->second.sketch}}); b.inner(i->second); b.run({{"cmd", "sketch.close"}}); const std::string name = std::string("circle ") + (b.beside ? "beside the outline" : "inside the outline") + " of sketch " + std::to_string(i->second.sketch);
            good = compare(name, state(s), state(f)); s.exec({{"cmd", "undo"}}); good = good && compare(name + ", undo", state(s), start);
        }
        for (int t = 0; t < 3 && good; ++t) {   // Move a feature to the end
            const int k = R((int)ops.size()); if (!alone(k) || k + 1 == (int)ops.size()) continue;
            if (const Kind q = ops[(size_t)k].kind; (q == ScrewThread || q == Grip || q == Label) && std::any_of(ops.begin() + k, ops.end(), [](auto& o) { return o.kind == Groove; })) continue;   // The groove divides the round face. No person can know the correct half.
            std::vector<Op> l = ops; l.erase(l.begin() + k); for (auto& o : l) if (o.on > k) --o.on; l.push_back(ops[(size_t)k]); if (l.back().on > k) --l.back().on;
            Session f; Builder g{f, A, middle, gear, round, bracket}; if (makePart(g, l) >= 0) { ++skipped; continue; }
            int from = b.body; for (int i = 0; i <= k; ++i) from = std::max(from, b.last[(size_t)i]); const int to = std::max(from, b.last[(size_t)k + 1]);
            s.exec({{"cmd", "group.begin"}}); for (int i = to, before = 0; i > from; before = i--) if (i == b.kept) continue; else if (const json q = s.exec({{"cmd", "feature.move"}, {"feature", i}, {"before", before}}); q["ok"] != true) std::printf("MOVE %s\n", q.dump().substr(0, 200).c_str()); s.exec({{"cmd", "group.end"}});
            const std::string name = "features " + std::to_string(from + 1) + " to " + std::to_string(to) + " at the end"; good = compare(name, state(s), state(f)); s.exec({{"cmd", "undo"}}); good = good && compare(name + ", undo", state(s), start);
        }
        for (int t = 0; t < 3 && good; ++t) {   // Two changes together, also in an opened file
            const int k = R((int)ops.size()); if (!alone(k)) continue; const Sizes B = pick(); Session f; Builder g{f, B, middle, gear, round, bracket}; if (makePart(g, ops, k) >= 0) { ++skipped; continue; }
            Session o; Session& q = t ? s : o; if (!t) { s.exec({{"cmd", "save"}, {"path", file}}); o.exec({{"cmd", "load"}, {"path", file}}); o.wait(); }
            q.exec({{"cmd", "group.begin"}}); q.exec({{"cmd", "feature.suppress"}, {"feature", b.id[(size_t)k]}, {"on", true}}); setSizes(q, B); q.exec({{"cmd", "group.end"}});
            if (round) if (const State now = state(q); now.errors.find(" is lost") != std::string::npos || now.errors.find("was not found") != std::string::npos) { ++skipped; q.exec({{"cmd", "undo"}}); continue; }   // All sizes and the faces of a thread changed together. An error is then correct, but not an incorrect part.
            good = compare(std::string(t ? "" : "opened file, ") + "all sizes, and feature " + std::to_string(b.id[(size_t)k]) + " hidden", state(q), state(f)); q.exec({{"cmd", "undo"}}); good = good && compare("undo", state(q), start);
        }
    }
    unlink(file.c_str()); unlink(partFile.c_str()); std::printf("%d changes, %d not possible, %d faults\n", changes, skipped, faults); return faults != 0;
}
