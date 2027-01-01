// SPDX-License-Identifier: LGPL-2.1-or-later
#include "session.h"
#include "gap.h"
#include "plate.h"
#include <functional>
#include <optional>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRep_Builder.hxx>
#include <OSD_ThreadPool.hxx>
#include <TopExp_Explorer.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS_Compound.hxx>
#include <gp_Trsf.hxx>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <numeric>
#include <set>
#ifdef __linux__
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif
namespace vrcad {
namespace {
constexpr double kPi = 3.14159265358979323846;
[[noreturn]] void bad(const std::string& t) { throw KernelError{t}; }
const char* kGeo[] = {"point", "line", "circle", "arc", "spline", "ellipse"};
const char* kCon[] = {"coincident", "point_on", "horizontal", "vertical", "parallel", "perpendicular", "tangent", "equal",
    "symmetric", "distance", "distance_x", "distance_y", "radius", "diameter", "angle", "lock", "rotated", "shifted"};
Con conFrom(const std::string& s) { for (int i = 0; i < 16; ++i) if (s == kCon[i]) return (Con)i; bad("Unknown constraint: " + s); }
V2 pt(const json& j) {
    if (!j.is_array() || j.size() != 2 || !j[0].is_number() || !j[1].is_number()) bad("A point must have two numbers");
    V2 p{j[0].get<double>(), j[1].get<double>()};
    if (!std::isfinite(p.x) || !std::isfinite(p.y) || std::fabs(p.x) > 1e6 || std::fabs(p.y) > 1e6) bad("The point is out of range");
    return p;
}
json jp(V2 p) { return json::array({p.x, p.y}); }
json jv(const gp_XYZ& p) { return json::array({p.X(), p.Y(), p.Z()}); }
Ref ref(const json& c, const char* k) {
    if (!c.contains(k) || !c[k].is_object()) return {};
    return {c[k].value("geo", 0), c[k].value("pos", 0)};
}
json jr(Ref r) { return {{"geo", r.geo}, {"pos", r.pos}}; }
// Numbers from the interface can be floats, for example 3.0.
int num(const json& c, const char* k, int def = 0) { return c.contains(k) && c[k].is_number() ? (int)std::llround(c[k].get<double>()) : def; }
bool flag(const json& c, const char* k) { return c.contains(k) && c[k].is_boolean() && c[k].get<bool>(); }
std::string text(const json& c, const char* k, const std::string& def = "") {
    if (!c.contains(k)) return def;
    if (c[k].is_string()) return c[k].get<std::string>();
    if (c[k].is_number()) { char b[40]; std::snprintf(b, sizeof b, "%.10g", c[k].get<double>()); return b; }
    return def;
}
std::vector<int> ints(const json& c, const char* k) {
    std::vector<int> r;
    if (c.contains(k) && c[k].is_array()) for (auto& i : c[k]) if (i.is_number()) r.push_back((int)std::llround(i.get<double>()));
    return r;
}
// The largest size or coordinate. OpenCASCADE can calculate without an end, or stop the app, if a number is very large.
constexpr double kLargest = 1e6;
// The accuracy of the triangles that the app shows. A solid that is larger than 5 m gets less accurate triangles. If not, it needs too many.
double value(const json& p, const char* k, const std::map<std::string, double>& v, const char* def = nullptr) {
    std::string t = text(p, k, def ? def : ""); std::string err; double x;
    if (t.empty()) bad(std::string("The value is missing: ") + k);
    if (!evalExpr(t, v, x, err)) bad(err);
    if (!(std::fabs(x) <= kLargest)) bad("The value is too large");
    return x;
}
BoltShape boltOf(const Feature& f, const std::map<std::string, double>& v) {
    const json& p = f.p; BoltShape b = boltSizes(value(p, "diameter", v)); auto set = [&](const char* k, double& x) { if (p.contains(k)) x = value(p, k, v); };
    set("pitch", b.pitch); set("length", b.length); set("width", b.width); set("height", f.type == "nut" ? b.nut : b.head); set("clearance", b.gap);
    if (b.gap < 0) bad("The gap must be zero or more"); const std::string h = text(p, "head", "hexagon"); if (h != "hexagon" && h != "round") bad("Unknown head: " + h);
    b.round = h == "round"; b.chamfer = !p.contains("chamfer") || flag(p, "chamfer"); b.left = flag(p, "left"); return b;
}
GearShape gearOf(const json& p, const std::map<std::string, double>& v) {
    const double n = value(p, "teeth", v); if (std::fabs(n - std::round(n)) > 1e-6) bad("The number of teeth must be a whole number");
    auto size = [&](const char* k, const char* def) { const double x = value(p, k, v, def); if (x < 0) bad("The sizes of a gear must not be negative"); return x; };
    return {value(p, "module", v), (int)std::lround(std::clamp(n, -1e6, 1e6)), value(p, "pressure", v, "20"), value(p, "height", v), size("backlash", "0"), size("bore", "0"), size("rim", "0"), value(p, "angle", v, "0"), flag(p, "internal")};
}
json sig(const EdgeSig& e) {
    auto v = [](Vec3 p) { return json{p.x, p.y, p.z}; };
    return {{"i", e.index}, {"n", e.count}, {"m", v(e.mid)}, {"l", e.length}, {"k", e.kind}, {"o", e.other}, {"d", v(e.dir)}, {"c", v(e.at)}, {"r", e.radius}, {"b", v(e.rel)}};
}
EdgeSig sig(const json& j) {
    auto v = [&](const char* k) { return j.contains(k) ? Vec3{j.at(k).at(0), j.at(k).at(1), j.at(k).at(2)} : Vec3{}; };
    return {j.at("i"), j.at("n"), v("m"), j.at("l"), j.value("k", 0), j.value("o", 0), v("d"), v("c"), v("b"), j.value("r", 0.0)};
}
// The newest data of the references. The core writes it in "now" after each calculation. "p" keeps the selection of the user.
json cornerJson(const Corner& c) { return {{"a", sig(c.a)}, {"b", sig(c.b)}, {"p", {c.p.x, c.p.y, c.p.z}}}; }
Corner corner(const json& j) { auto& p = j.at("p"); return {sig(j.at("a")), sig(j.at("b")), {p.at(0), p.at(1), p.at(2)}}; }
const json& refs(const json& p, const char* k) { return p.contains("now") && p["now"].contains(k) ? p["now"][k] : p.at(k); }
// ---------------------------------------------------------------- Moved solids
// "moves" has the full movement of each solid that a transform moved. "now" keeps the movement at the last calculation in "t".
// Thus a face that a feature uses is found again when the user changes the movement, also after a turn.
json trsfJson(const gp_Trsf& t) { json j = json::array(); for (int i = 1; i <= 3; ++i) for (int k = 1; k <= 4; ++k) j.push_back(t.Value(i, k)); return j; }
gp_Trsf trsf(const json& j) { gp_Trsf t; t.SetValues(j.at(0), j.at(1), j.at(2), j.at(3), j.at(4), j.at(5), j.at(6), j.at(7), j.at(8), j.at(9), j.at(10), j.at(11)); return t; }
gp_Trsf moveOf(const Moves& m, int body) { auto it = m.find(body); return it == m.end() ? gp_Trsf() : it->second; }
gp_Trsf movedBefore(const json& p, int body) { const std::string k = std::to_string(body); return p.contains("now") && p["now"].contains("t") && p["now"]["t"].contains(k) ? trsf(p["now"]["t"][k]) : gp_Trsf(); }
bool sameMove(const gp_Trsf& a, const gp_Trsf& b) { for (int i = 1; i <= 3; ++i) for (int k = 1; k <= 4; ++k) if (std::fabs(a.Value(i, k) - b.Value(i, k)) > 1e-12) return false; return true; }
// The movement of a body after the last calculation of a feature
gp_Trsf movedSince(const json& p, int body, const Moves& m) { const gp_Trsf a = movedBefore(p, body), b = moveOf(m, body); return sameMove(a, b) ? gp_Trsf() : b * a.Inverted(); }
TopoDS_Shape movedShape(const TopoDS_Shape& s, const gp_Trsf& t) { return BRepBuilderAPI_Transform(s, t, true).Shape(); }
Vec3 movedPoint(Vec3 p, const gp_Trsf& t) { gp_Pnt q(p.x, p.y, p.z); q.Transform(t); return {q.X(), q.Y(), q.Z()}; }
Vec3 movedDir(Vec3 p, const gp_Trsf& t) { gp_Vec q(p.x, p.y, p.z); q.Transform(t); q /= std::fabs(t.ScaleFactor()); return {q.X(), q.Y(), q.Z()}; }
EdgeSig movedSig(EdgeSig e, const gp_Trsf& t) { if (t.Form() == gp_Identity) return e; e.mid = movedPoint(e.mid, t); e.at = movedPoint(e.at, t); e.dir = movedDir(e.dir, t); const double k = std::fabs(t.ScaleFactor()); e.length *= e.kind > 10 ? k * k : k; e.radius *= k; return e; }   // The "length" of a face is its area.
Corner movedCorner(Corner c, const gp_Trsf& t) { c.a = movedSig(c.a, t); c.b = movedSig(c.b, t); c.p = movedPoint(c.p, t); return c; }
// The movement for the data of refs(p, k). The user selected the data in "p" on the solid as it is now.
gp_Trsf refMove(const json& p, const char* k, int body, const Moves& m) { return p.contains("now") && p["now"].contains(k) ? movedSince(p, body, m) : gp_Trsf(); }
std::vector<EdgeSig> refSigs(const json& p, const char* k, int body, const Moves& m) { const gp_Trsf t = refMove(p, k, body, m); std::vector<EdgeSig> e; for (auto& x : refs(p, k)) e.push_back(movedSig(sig(x), t)); return e; }
// Finds a face or an edge, and keeps its new data.
int faceOf(const TopoDS_Shape& s, const json& p, const char* k, json& now, int body, const Moves& m, bool face = true) { std::vector<EdgeSig> e{movedSig(sig(refs(p, k)), refMove(p, k, body, m))}; if (!findItems(s, e, face)) return 0; now[k] = sig(e[0]); return e[0].index; }
// The points of a pipe. An item of "way" is a position, a corner of a solid, or the center of a round edge.
static const char* const kLostPoint = " is lost. Move this point";
template<class B> std::vector<Vec3> wayPoints(const json& p, const std::map<std::string, double>& vars, const B& bodies, const Moves& m, json& now) {
    std::vector<Vec3> out; json next = json::array(); bool any = false;
    for (auto& x : refs(p, "way")) {
        const size_t i = out.size(); const std::string name = "Point " + std::to_string(i + 1); json n = x;
        if (x.contains("at")) {
            const json& at = p["way"].at(i).at("at"); double q[3]; std::string e;   // The newest expressions
            for (size_t k = 0; k < 3; ++k) { const json& t = at.at(k); if (!t.is_string()) q[k] = t.get<double>(); else if (!evalExpr(t.get<std::string>(), vars, q[k], e)) bad(e); if (!(std::fabs(q[k]) <= kLargest)) bad("The position is too large"); }
            out.push_back({q[0], q[1], q[2]});
        } else {
            any = true; const int b = num(x, "body"); auto it = bodies.find(b); if (it == bodies.end()) bad(name + kLostPoint); const gp_Trsf t = refMove(p, "way", b, m);
            if (x.contains("corner")) { Corner c = movedCorner(corner(x.at("corner")), t); if (!findCorner(it->second, c)) bad(name + kLostPoint); n["corner"] = cornerJson(c); out.push_back(c.p); }
            else {
                std::vector<EdgeSig> e{movedSig(sig(x.at("edge")), t)}; if (!findItems(it->second, e, false) || e[0].kind != 2) bad(name + kLostPoint);
                n["edge"] = sig(e[0]); out.push_back(e[0].at);
            }
        }
        next.push_back(n);
    }
    if (any) now["way"] = next;
    return out;
}
// A pattern that fills a face or a closed shape of a sketch
FillShape fillOf(const json& p, const std::map<std::string, double>& vars) {
    static const std::map<std::string, int> kinds = {{"honeycomb", FillShape::Honeycomb}, {"round", FillShape::Round}, {"slot", FillShape::Slot}, {"diamond", FillShape::Diamond}};
    FillShape f; auto it = kinds.find(text(p, "shape", "honeycomb")); if (it == kinds.end()) bad("The shape must be honeycomb, round, slot or diamond");
    f.kind = (decltype(f.kind))it->second; f.size = value(p, "size", vars); f.wall = value(p, "wall", vars); f.border = value(p, "border", vars, "0"); f.angle = value(p, "angle", vars, "0"); f.cut = flag(p, "partial");
    if (f.kind == FillShape::Slot) f.length = p.contains("length") ? value(p, "length", vars) : 4 * f.size;
    return f;
}
gp_Ax3 fillPlane(const TopoDS_Shape& body, int face) { const FaceInfo q = faceInfo(body, face); if (!q.planar) bad("Select a flat face"); return gp_Ax3(gp_Pnt(q.origin.x, q.origin.y, q.origin.z), gp_Dir(q.normal.x, q.normal.y, q.normal.z), gp_Dir(q.xdir.x, q.xdir.y, q.xdir.z)); }
TopoDS_Shape wayLine(const json& p, const std::map<std::string, double>& vars, const std::vector<Vec3>& points) { return pipePath(points, value(p, "bend", vars, "0"), flag(p, "smooth")); }
// The path of a sweep or a pattern from the edges of a solid
template<class S> TopoDS_Shape pathOf(const json& p, S& s) {   // S: a step of the calculation
    const int b = num(p, "path_body"); auto it = s.bodies.find(b); if (it == s.bodies.end()) bad("The body of the path does not exist");
    std::vector<EdgeSig> e = refSigs(p, "path_sigs", b, s.moves); if (!findItems(it->second, e, false)) bad("An edge of the path is lost. Select the path again");
    json now = json::array(); std::vector<int> l; for (auto& x : e) { now.push_back(sig(x)); l.push_back(x.index); }
    s.now["path_sigs"] = now; return edgePath(it->second, l);
}
SweepStyle sweepStyle(const json& p, const std::map<std::string, double>& vars) {
    SweepStyle o; o.twist = value(p, "twist", vars, "0"); o.scale = value(p, "scale_end", vars, "1"); const std::string k = text(p, "orientation", "path");
    if (std::fabs(o.twist) > 36000) bad("The twist must be 100 turns or less"); if (!(o.scale >= 0.01 && o.scale <= 100)) bad("The size at the end must be from 0.01 to 100");
    if (k != "path" && k != "fixed" && k != "upright") bad("The shape turns with the path, stays fixed or stays upright");
    o.turn = k == "fixed" ? SweepStyle::Fixed : k == "upright" ? SweepStyle::Upright : SweepStyle::Path; if (o.twist != 0 && k != "path") bad("Only a shape that turns with the path can have a twist"); return o;
}
// The selected areas of a sketch. The point of an area can move when a size changes, so the newest data is in "now".
json areasJson(const std::vector<AreaRef>& v) { json o = json::array(); for (auto& a : v) o.push_back({{"edges", a.edges}, {"at", {a.at.x, a.at.y}}}); return o; }
std::vector<AreaRef> areasOf(const json& p) { std::vector<AreaRef> v; for (auto& a : refs(p, "areas")) v.push_back({a.at("edges").get<std::set<int>>(), {a.at("at").at(0), a.at("at").at(1)}}); return v; }
// The shape that a feature uses: the selected areas of its sketch, or all closed shapes
int thinSide(const json& p) { const std::string t = p.contains("thin_side") ? text(p, "thin_side") : "both"; if (t != "both" && t != "one" && t != "other") bad("The side must be one, other or both"); return t == "one" ? 1 : t == "other" ? -1 : 0; }
TopoDS_Shape profileOf(const json& p, const Sketch& s, const gp_Ax3& a, const std::map<std::string, double>& vars, json* now = nullptr) {
    if (p.contains("thin")) return thinFace(s, a, value(p, "thin", vars), thinSide(p));   // A wall along the lines
    if (!p.contains("areas")) return sketchFace(s, a);
    auto v = areasOf(p); TopoDS_Shape f = sketchFace(s, a, v); if (now) (*now)["areas"] = areasJson(v); return f;
}
// The points that a hole or a pattern uses: points, model points and the centers of circles, but not guide points.
static bool givesPoint(const Geometry& g) { return (g.type == Geo::Point && (!g.construction || g.extBody)) || (g.type == Geo::Circle && !g.construction); }
const std::set<std::string> kPattern = {"mirror", "polar", "linear", "path_pattern", "point_pattern"};
const std::set<std::string> kAreas = {"pad", "pocket", "revolve", "groove", "helix", "sweep", "fill"};
// The fields that contain the id of an earlier feature
const char* const kUses[] = {
    "sketch",
    "path",
    "path_body",
    "sketch2",
    "source",
    "body",
    "body2",
    "split",
    "cap",
    "plane_sketch",
    "to_body",
    "to_body2",
    "face_body",
    "edge_body",
    "corner_body",
    "mid_body",
    "across_body",
    "across_sketch",
    "plane_body",
    "plane_body2",
    "axis_body",
    "follows",
};
// All features that this feature uses. One feature can be in the list two times.
static const Geometry* onlyPoint(const Sketch& s) {   // The point, if the sketch has one point and no curve
    const Geometry* p = nullptr; for (auto& g : s.geos) if (g.type != Geo::Point ? !g.construction : !g.construction || g.extBody) { if (p || g.type != Geo::Point) return nullptr; p = &g; } return p;
}
static std::vector<int> sectionsOf(const json& p) { std::vector<int> out{num(p, "sketch"), num(p, "sketch2")}; if (p.contains("more")) for (int i : ints(p, "more")) out.push_back(i); return out; }   // The sketches of a loft
static std::vector<int> usesOf(const json& p) {
    std::vector<int> out; for (auto* k : kUses) if (int i = num(p, k)) out.push_back(i);
    for (auto* k : {"sources", "more"}) if (p.contains(k)) for (int i : ints(p, k)) out.push_back(i);
    if (p.contains("way")) for (auto& x : p["way"]) if (int i = num(x, "body")) out.push_back(i);
    return out;
}
const std::set<std::string> kSolid = {"fill", "pipe", "pad", "pocket", "revolve", "groove", "sweep", "loft", "helix", "hole", "rib", "box", "cylinder", "sphere", "cone", "torus", "gear", "bolt", "nut", "import", "mesh"};
const std::map<std::string, std::vector<const char*>> kExprs = {
    {"pipe", {"diameter", "wall", "bend"}},
    {"fill", {"size", "wall", "border", "depth", "length", "angle"}},
    {"pad", {"length", "length2", "gap", "gap2", "thin", "taper"}}, {"pocket", {"length", "length2", "gap", "gap2", "thin", "taper"}}, {"rib", {"thickness"}}, {"revolve", {"angle", "angle2"}}, {"groove", {"angle", "angle2"}}, {"box", {"x", "y", "z"}},
    {"cylinder", {"radius", "height"}}, {"sphere", {"radius"}}, {"hole", {"diameter", "length", "head_diameter", "head_depth", "insert_diameter", "nut_width", "nut_depth", "nut_gap", "nut_angle", "nut_offset", "nut_slot"}}, {"cone", {"radius", "radius2", "height"}}, {"torus", {"radius", "radius2"}}, {"sweep", {"twist", "scale_end"}}, {"gear", {"module", "teeth", "pressure", "height", "backlash", "bore", "rim", "angle"}},
    {"boolean", {"clearance"}},
    {"bolt", {"diameter", "length", "pitch", "width", "height", "clearance"}},
    {"nut", {"diameter", "pitch", "width", "height", "clearance"}},
    {"fillet", {"radius"}}, {"chamfer", {"radius", "radius2", "angle"}}, {"shell", {"thickness"}}, {"draft", {"angle"}}, {"move_faces", {"distance", "radius"}}, {"helix", {"pitch", "height", "turns"}}, {"thread", {"pitch", "length", "clearance"}}, {"polar", {"count", "angle"}}, {"linear", {"count", "step"}}, {"path_pattern", {"count", "step"}}, {"transform", {"dx", "dy", "dz", "rx", "ry", "rz"}}, {"copy", {"dx", "dy", "dz", "rx", "ry", "rz"}}, {"place", {"distance", "angle", "x", "y"}}, {"scale", {"factor", "x", "y", "z"}}, {"split", {"distance"}}, {"lid", {"thickness", "distance", "lip", "lip_width", "lip_gap", "snap", "post", "post_depth"}}, {"pins", {"pin_size", "pin_depth", "pin_gap", "pin_angle"}}, {"sketch", {"offset", "angle"}}, {"import", {"scale", "rx", "ry", "rz"}}};
const std::map<std::string, std::string> kNames = {{"nut", "Nut"}, {"bolt", "Bolt"}, {"fill", "Fill"}, {"pipe", "Pipe"}, {"rib", "Rib"}, {"pad", "Pad"}, {"pocket", "Pocket"}, {"revolve", "Revolve"}, {"groove", "Groove"}, {"sweep", "Sweep"},
    {"loft", "Loft"}, {"hole", "Hole"}, {"box", "Box"}, {"cylinder", "Cylinder"}, {"sphere", "Sphere"}, {"cone", "Cone"}, {"torus", "Torus"}, {"gear", "Gear"}, {"boolean", "Boolean"}, {"import", "Import"}, {"mesh", "Mesh"},
    {"fillet", "Fillet"}, {"chamfer", "Chamfer"}, {"shell", "Shell"}, {"draft", "Draft"}, {"remove_faces", "Remove faces"}, {"move_faces", "Move faces"}, {"helix", "Helix"}, {"thread", "Thread"}, {"mirror", "Mirror"}, {"polar", "Polar pattern"}, {"linear", "Linear pattern"}, {"path_pattern", "Path pattern"}, {"point_pattern", "Point pattern"}, {"transform", "Move"}, {"copy", "Copy"}, {"place", "Place"}, {"split", "Split"}, {"lid", "Lid"}, {"pins", "Pins"}, {"scale", "Scale"}, {"sketch", "Sketch"}};
// Calls f for each expression of a feature. The three numbers of "at" can also be expressions.
template<class P, class F> void eachExpr(const std::string& type, P& p, F f) {
    if (auto it = kExprs.find(type); it != kExprs.end()) for (auto* k : it->second) if (p.contains(k)) f(p[k], std::string(k));
    if (p.contains("at") && p["at"].is_array()) for (auto& x : p["at"]) if (x.is_string()) f(x, std::string("at"));
    if (p.contains("way") && p["way"].is_array()) for (auto& q : p["way"]) if (q.contains("at") && q["at"].is_array()) for (auto& x : q["at"]) if (x.is_string()) f(x, std::string("way"));
    if (type == "import" && p.contains("set")) for (auto i = p["set"].begin(); i != p["set"].end(); ++i) f(i.value(), std::string("set"));   // The values of an inserted part
}
// The values that the user changed in an inserted part, with the variables of the open part
static std::map<std::string, double> setOf(const json& p, const std::map<std::string, double>& vars) {
    std::map<std::string, double> o; if (p.contains("set")) for (auto& [k, x] : p["set"].items()) o[k] = value(p["set"], k.c_str(), vars); return o;
}
static void setValues(Feature& f, const json& set) {   // An empty text gives the value of the saved part again.
    if (!f.part) bad("Only an inserted part has its own variables"); if (!set.is_object()) bad("The values must have names");
    json o = f.p.value("set", json::object());
    for (auto& [k, x] : set.items()) {
        if (std::none_of(f.part->doc().vars.begin(), f.part->doc().vars.end(), [&, n = k](auto& v) { return v.name == n; })) bad("The inserted part has no variable " + k);
        const std::string e = text(json{{"x", x}}, "x"); if (e.empty()) o.erase(k); else o[k] = e;
    }
    if (o.empty()) f.p.erase("set"); else f.p["set"] = o;
}
double reach(const TopoDS_Shape& a, const TopoDS_Shape& b) {   // The size of a box around the two solids
    Vec3 l, h, m, n; bounds(a, l, h); bounds(b, m, n); return std::hypot(std::max(h.x, n.x) - std::min(l.x, m.x), std::max(h.y, n.y) - std::min(l.y, m.y), std::max(h.z, n.z) - std::min(l.z, m.z));
}
Vec3 wayOf(const std::string& k) {   // "x", "-x" and so on
    const bool back = k.size() == 2 && k[0] == '-'; const size_t i = k.empty() ? 3 : std::string("xyz").find(k.back()); if (k.size() != (back ? 2u : 1u) || i > 2) bad("The direction must be x, y, z, -x, -y or -z");
    Vec3 v{0, 0, 0}; (i == 0 ? v.x : i == 1 ? v.y : v.z) = back ? -1 : 1; return v;
}
bool toFace(const json& p) { return p.contains("to_sig") || p.contains("to_sig2"); }   // A pad or a pocket that stops at a face
// The lower and the upper end of a pad, along the normal of its sketch
std::pair<double, double> padEnds(const json& p, const std::map<std::string, double>& vars) {
    const double L = value(p, "length", vars), back = p.contains("length2") ? value(p, "length2", vars) : 0;
    if (flag(p, "symmetric")) return {-L / 2, L / 2};
    return flag(p, "reversed") ? std::pair{-L, back} : std::pair{-back, L};
}
// A position with numbers or expressions
gp_Vec position(const json& p, const std::map<std::string, double>& vars) {
    if (!p.contains("at") || !p["at"].is_array() || p["at"].size() != 3) return {};
    double q[3]; std::string e;
    for (int i = 0; i < 3; ++i) { const json& x = p["at"][i]; if (!x.is_string()) q[i] = x.get<double>(); else if (!evalExpr(x.get<std::string>(), vars, q[i], e)) bad(e); if (!(std::fabs(q[i]) <= kLargest)) bad("The position is too large"); }
    return {q[0], q[1], q[2]};
}
// The outline of a text: contours of pieces. A piece is [x, y] for a line, or [control x, control y, x, y] for a curve.
json outlineJson(const Geometry& g) {
    json o = json::array();
    for (auto& k : g.outline) { json l = json::array(); for (auto& q : k) l.push_back(q.curve ? json{q.c.x, q.c.y, q.p.x, q.p.y} : json{q.p.x, q.p.y}); o.push_back(l); }
    return o;
}
std::vector<std::vector<Geometry::Piece>> outlineFrom(const json& j) {
    std::vector<std::vector<Geometry::Piece>> o; size_t n = 0;
    if (!j.is_array() || j.empty()) bad("The text has no letters");
    for (auto& l : j) {
        if (!l.is_array() || l.size() < 2) bad("The outline of the text is not correct");
        if ((n += l.size()) > 20000) bad("The text is too long");
        std::vector<Geometry::Piece> k;
        for (auto& q : l) {
            if (!q.is_array() || (q.size() != 2 && q.size() != 4)) bad("The outline of the text is not correct");
            for (auto& x : q) if (!x.is_number() || !(std::fabs(x.get<double>()) < 1e6)) bad("The outline of the text is not correct");
            Geometry::Piece e; e.curve = q.size() == 4; if (e.curve) e.c = {q[0], q[1]}; e.p = {q[q.size() - 2], q[q.size() - 1]}; k.push_back(e);
        }
        if (k[0].curve || (k.size() == 2 && !k[1].curve)) bad("The outline of the text is not correct");
        o.push_back(k);
    }
    return o;
}
json sketchJson(const Sketch& s) {
    json g = json::array(), c = json::array();
    for (auto& k : s.geos) {
        json o = {{"id", k.id}, {"t", (int)k.type}, {"v", {k.v[0], k.v[1], k.v[2], k.v[3], k.v[4]}}, {"c", k.construction}};
        if (k.extBody) { o["xb"] = k.extBody; if (k.isCorner()) o["xc"] = cornerJson(k.corner); else o["xe"] = sig(k.ext); if (k.cut) o["xk"] = k.cut; }
        if (!k.pts.empty()) { o["p"] = json::array(); for (V2 q : k.pts) o["p"].push_back(jp(q)); }
        for (int e : {0, 1}) if (k.tan[e].x != 0 || k.tan[e].y != 0) o[e ? "te" : "ts"] = jp(k.tan[e]);
        if (!k.pace.empty()) o["w"] = k.pace;
        if (k.ring) o["ring"] = true;
        if (!k.outline.empty()) { o["tx"] = k.text; o["o"] = outlineJson(k); }
        g.push_back(o);
    }
    for (auto& k : s.cons) {
        c.push_back({{"id", k.id}, {"t", (int)k.type}, {"r", {k.a.geo, k.a.pos, k.b.geo, k.b.pos, k.c.geo, k.c.pos}}, {"e", k.expr}, {"v", k.value}});
        if (k.reference) c.back()["ref"] = true;
        if (!k.name.empty()) c.back()["n"] = k.name;
    }
    return {{"geos", g}, {"cons", c}, {"next", s.nextId}};
}
Sketch sketchFrom(const json& j) {
    Sketch s; s.nextId = j.at("next");
    for (auto& o : j.at("geos")) {
        Geometry g; g.id = o.at("id"); int t = o.at("t"); if (t < 0 || t > 5) bad("The file is not correct"); g.type = (Geo)t;
        // The limit is larger than kLargest, because an arc that is almost a line has a very large radius.
        auto check = [](double x) { if (!(std::fabs(x) <= 1e9)) bad("The file is not correct"); };
        for (int i = 0; i < 5; ++i) check(g.v[i] = o.at("v").at(i));
        if (o.contains("xb")) { g.extBody = o["xb"]; if (o.contains("xc")) g.corner = corner(o["xc"]); else g.ext = sig(o.at("xe")); g.cut = o.value("xk", 0) & 3; }
        g.construction = o.at("c"); if (o.contains("p")) for (auto& q : o["p"]) g.pts.push_back(pt(q));
        for (int e : {0, 1}) if (const char* n = e ? "te" : "ts"; o.contains(n)) g.tan[e] = pt(o[n]);
        for (auto& q : g.pts) { check(q.x); check(q.y); }
        for (auto& q : g.tan) { check(q.x); check(q.y); }
        if (o.contains("w")) for (auto& q : o["w"]) { double w = q; if (!(w > 1e-6 && w < 1e6)) bad("The file is not correct"); g.pace.push_back(w); }
        g.ring = g.type == Geo::Spline && o.value("ring", false);
        if (o.contains("o")) { if (g.type != Geo::Line) bad("The file is not correct"); g.text = o.at("tx"); g.outline = outlineFrom(o["o"]); }
        if ((g.type == Geo::Spline && g.pts.size() < 2) || (g.type == Geo::Ellipse && !g.pts.empty() && !g.part())) bad("The file is not correct");
        s.geos.push_back(g);
    }
    for (auto& o : j.at("cons")) {
        Constraint c; c.id = o.at("id"); int t = o.at("t"); if (t < 0 || t > 17) bad("The file is not correct"); c.type = (Con)t; auto& r = o.at("r");
        c.a = {r.at(0), r.at(1)}; c.b = {r.at(2), r.at(3)}; c.c = {r.at(4), r.at(5)}; c.expr = o.at("e"); c.value = o.at("v");
        if (flag(o, "ref")) { c.reference = true; c.expr.clear(); c.name = text(o, "n"); if (!c.name.empty() && !validName(c.name)) bad("The file is not correct"); }
        s.cons.push_back(c);
    }
    return s;
}
gp_Ax3 fromFrame(const json& f) {
    auto v = [&](const char* k) {
        gp_XYZ r; for (int i = 0; i < 3; ++i) { const double d = f.at(k).at(i); if (!(std::fabs(d) <= 1e9)) bad("The file is damaged"); r.SetCoord(i + 1, d); }
        return r;
    };
    return gp_Ax3(gp_Pnt(v("o")), gp_Dir(v("n")), gp_Dir(v("x")));
}
// Changes the words in an expression. Used when a variable gets a new name.
std::string renameIn(const std::string& s, const std::string& a, const std::string& b) {
    std::string r;
    for (size_t i = 0; i < s.size();) {
        if (std::isalpha((unsigned char)s[i]) || s[i] == '_') {
            size_t k = i; while (k < s.size() && (std::isalnum((unsigned char)s[k]) || s[k] == '_')) ++k;
            std::string w = s.substr(i, k - i); size_t q = k; while (q < s.size() && std::isspace((unsigned char)s[q])) ++q;   // "sin (30)" is a function.
            r += w == a && (q >= s.size() || s[q] != '(') ? b : w; i = k;
        } else if (std::isdigit((unsigned char)s[i]) || s[i] == '.') {   // A unit after a number is not a variable.
            while (i < s.size() && (std::isdigit((unsigned char)s[i]) || s[i] == '.')) r += s[i++];
            while (i < s.size() && s[i] == ' ') r += s[i++];
            while (i < s.size() && std::isalpha((unsigned char)s[i])) r += s[i++];
        } else r += s[i++];
    }
    return r;
}
}
Feature* Document::find(int id) { for (auto& f : features) if (f.id == id) return &f; return nullptr; }
const Feature* Document::find(int id) const { for (auto& f : features) if (f.id == id) return &f; return nullptr; }
size_t Document::visible() const { if (marker) for (size_t i = 0; i < features.size(); ++i) if (features[i].id == marker) return i + 1; return features.size(); }
void Document::show(size_t n) { n = std::max<size_t>(n, 1); marker = n < features.size() ? features[n - 1].id : 0; }
void Document::insert(const Feature& f) { const size_t n = visible(); features.insert(features.begin() + (std::ptrdiff_t)n, f); if (marker) show(n + 1); }
// Version 10 (after app 0.11.0): a lid with screws. Version 9 (app 0.11.0): a sculpture with an empty space or a mask (a data format of 2 or more), an inserted part with its features, a combination with a gap or a direction, or the features in kNew9.
static const std::set<std::string> kNew9 = {
    "bolt",
    "nut",
    "lid",
    "pins",
    "pipe",
    "fill",
};
// Version 8 (app 0.10.0): a path of edges, or a sweep with a twist, a different size at its end or a fixed direction. Version 7 (app 0.9.0): a sculpture, a mesh, a part of an ellipse, inclined sides, a loft with more than two sketches or with a point, a solid with a different scale, a pattern at the points of a sketch, a plane between two faces, on a round face or across a line, a chamfer with two sizes or an angle, or a gear. Version 6 (app 0.8.0): a reference dimension, a wall, a rib, a closed smooth spline, a sketch with a changed plane or a copy that follows, a line where a sketch plane cuts a face, a divided solid, removed or moved faces, a solid on a different solid, a pocket for a nut, a hole for an insert, or a feature with a second direction or a distance before a face. Version 5 (app 0.7.0): a copied solid, a pattern that makes a new solid, a feature with only some areas of a sketch, a pattern of more than one feature, or a line pattern in a sketch. Version 4 (app 0.6.0): a hole for a screw, a moved solid, or an axis or a plane from the model. Version 3: a pattern along a path, a draft, a helix, a thread, a shape that goes down, an inclined sketch plane, a copied corner, or a text. Version 2: a feature that selects its solid, an ellipse, or a spline with end directions or with a point on it. An old app cannot read it.
static int fileVersion(const Document& d) {
    for (auto& f : d.features) if (f.type == "lid" && text(f.p, "kind", "edge") == "screws") return 10;
    for (auto& f : d.features) if (f.part && fileVersion(f.part->doc()) > 9) return fileVersion(f.part->doc());
    for (auto& f : d.features) if (kNew9.count(f.type)) return 9;
    for (auto& s : d.sculptures) if (s.format > 1) return 9;
    // Version 9: one line for each type or field
    for (auto& f : d.features) if (f.type == "boolean" && (f.p.contains("clearance") || f.p.contains("exit"))) return 9;
    for (auto& f : d.features) if (f.type == "thread" && f.p.contains("clearance")) return 9;
    for (auto& f : d.features) if (f.part) return 9;
    for (auto& f : d.features) for (auto* k : {"path_sigs", "twist", "scale_end", "orientation"}) if (f.p.contains(k)) return 8;
    if (!d.sculptures.empty()) return 7;   // An older app would remove the sculptures.
    for (auto& f : d.features) { if (f.type == "scale" || f.type == "gear" || f.type == "mesh" || f.type == "point_pattern" || f.p.contains("plane_sig2") || (f.type == "chamfer" && (f.p.contains("radius2") || f.p.contains("angle")))) return 7; if (f.type == "sketch") for (auto* k : {"mid_sig", "round", "across_sig", "across_sketch"}) if (f.p.contains(k)) return 7; if (f.sketch) for (auto& g : f.sketch->geos) if (g.part()) return 7; }
    for (auto& f : d.features) if (f.p.contains("taper") || f.p.contains("more")) return 7;
    for (auto& f : d.features) if (f.type == "loft") for (int i : sectionsOf(f.p)) if (auto* k = d.find(i); k && k->sketch && onlyPoint(*k->sketch)) return 7;
    for (auto& f : d.features) if (f.sketch) for (auto& g : f.sketch->geos) if (g.isSection()) return 6;
    for (auto& f : d.features) if (f.sketch) for (auto* k : {"home", "follows"}) if (f.p.contains(k)) return 6;
    for (auto& f : d.features) if (f.sketch) for (auto& k : f.sketch->cons) if (k.reference) return 6;
    for (auto& f : d.features) if (f.type == "remove_faces" || f.type == "move_faces" || f.type == "place" || f.type == "split" || text(f.p, "fit") == "insert") return 6;
    for (auto& f : d.features) if (f.type == "rib" || f.p.contains("thin")) return 6;
    for (auto& f : d.features) if (f.sketch) for (auto& g : f.sketch->geos) if (g.ring) return 6;
    for (auto& f : d.features) for (auto* k : {"length2", "through2", "to_sig2", "gap", "gap2", "angle2", "nut"}) if (f.p.contains(k)) return 6;
    for (auto& f : d.features) if (f.sketch) for (auto& k : f.sketch->cons) if (k.type == Con::Shifted) return 5;
    for (auto& f : d.features) if (f.type == "copy" || (kPattern.count(f.type) && text(f.p, "op") == "new") || f.p.contains("sources") || f.p.contains("areas")) return 5;
    for (auto& f : d.features) {
        if (f.p.contains("screw") || f.type == "transform" || f.p.contains("plane_sig") || f.p.contains("axis_sig")) return 4;
        if (f.p.contains("at")) for (auto& x : f.p["at"]) if (x.is_string()) return 4;
    }
    for (auto& f : d.features) {
        if (f.type == "path_pattern" || f.type == "draft" || f.type == "helix" || f.type == "thread" || f.type == "import" || flag(f.p, "down")) return 3;
        if (f.sketch) { if (f.p.contains("angle") || f.p.contains("points") || f.p.contains("corners")) return 3; for (auto& g : f.sketch->geos) if (g.isCorner() || g.cut || !g.outline.empty()) return 3; for (auto& k : f.sketch->cons) if (k.type == Con::Rotated || (k.type == Con::Distance && k.a.geo && k.b.geo && k.a.pos == Edge && k.b.pos == Edge && f.sketch->geo(k.a.geo) && f.sketch->geo(k.a.geo)->type != Geo::Point)) return 3; }
    }
    for (auto& f : d.features) if (flag(f.p, "auto_body")) return 2;
    for (auto& f : d.features) if (f.sketch) {
        for (auto& g : f.sketch->geos) if (g.type == Geo::Ellipse || !g.pace.empty() || g.tan[0].x != 0 || g.tan[0].y != 0 || g.tan[1].x != 0 || g.tan[1].y != 0) return 2;
        for (auto& k : f.sketch->cons) if (k.type == Con::PointOnObject) if (auto* g = f.sketch->geo(k.b.geo); g && g->type == Geo::Spline) return 2;
    }
    return 1;
}
static json sizesOf(const Picture& p) { json out = json::array(); for (auto& s : p.sizes) { json o = {{"at", {s.at[0], s.at[1], s.at[2], s.at[3]}}}; if (s.circle) o["circle"] = true; if (s.real > 0) o["real"] = s.real; if (s.use) o["use"] = true; out.push_back(std::move(o)); } return out; }
json documentToJson(const Document& d) {
    json v = json::array(), f = json::array();
    for (auto& x : d.vars) v.push_back({x.name, x.expr});
    for (auto& x : d.features) { json o = {{"id", x.id}, {"type", x.type}, {"name", x.name}, {"off", x.suppressed}, {"p", x.p}}; if (x.sketch) o["sketch"] = sketchJson(*x.sketch); if (x.part) o["part"] = documentToJson(x.part->doc()); else if (x.solid) o["brep"] = x.solid->brep(); if (x.cage) o["mesh"] = cageJson(*x.cage, true); f.push_back(o); }
    json out = {{"format", "vrcad"}, {"version", fileVersion(d)}, {"vars", v}, {"features", f}, {"next", d.nextId}}; if (d.marker) out["marker"] = d.marker;
    if (!d.scan.empty()) out["scan"] = d.scan;
    if (!d.solids.empty()) out["solids"] = d.solids;
    if (!d.plate.empty()) out["plate"] = d.plate;
    if (!d.joints.empty()) out["joints"] = d.joints;
    for (auto& s : d.sculptures) { json o = {{"id", s.id}, {"name", s.name}, {"data", *s.data}}; if (!s.color.empty()) o["color"] = s.color; if (s.hidden) o["hidden"] = true; if (s.format > 1) o["format"] = s.format; if (!s.how.empty()) o["how"] = s.how; if (!s.replaces.empty()) o["replaces"] = s.replaces; out["sculptures"].push_back(std::move(o)); }
    for (auto& p : d.pictures) { json o = {{"sketch", p.sketch}, {"data", *p.data}, {"at", {p.x, p.y, p.w, p.h, p.angle}}, {"strength", p.strength}}; if (p.hidden) o["hidden"] = true; if (p.eye > 0) o["camera"] = {p.eyeX, p.eyeY, p.eye}; if (!p.sizes.empty()) o["sizes"] = sizesOf(p); out["pictures"].push_back(std::move(o)); }
    return out;
}
// The link to a scan. It has only the name of the file, because the folder is different on each device.
json scanLink(const json& j) {
    if (!j.is_object()) bad("The link to the scan is not correct");
    const std::string file = text(j, "file"); if (file.empty()) return json::object();
    if (file.find_first_of("/\\") != std::string::npos || file == "." || file == "..") bad("Give the name of the scan file without a folder");
    json at = {0.0, 0.0, 0.0};
    if (j.contains("origin")) {
        if (!j["origin"].is_array() || j["origin"].size() != 3) bad("The origin of the scan must have three numbers");
        for (int i = 0; i < 3; ++i) { if (!j["origin"][i].is_number() || !std::isfinite(j["origin"][i].get<double>())) bad("The origin of the scan must have three numbers"); at[i] = j["origin"][i].get<double>(); }
    }
    return {{"file", file}, {"unit", text(j, "unit")}, {"origin", at}};
}
// Examines the display data of one solid.
constexpr size_t kMostCopies = 100;   // Copies of one object on the print plate
json solidLook(const json& j) {
    json o = json::object(); if (!j.is_object()) bad("The data of the solid is not correct");
    if (const std::string n = text(j, "name"); !n.empty()) { if (n.size() > 100) bad("The name is too long"); o["name"] = n; }
    if (std::string c = text(j, "color"); !c.empty()) {
        if (c.size() != 7 || c[0] != '#' || c.find_first_not_of("0123456789abcdefABCDEF", 1) != std::string::npos) bad("The color must be a text such as #40a0ff");
        for (auto& x : c) x = (char)std::tolower((unsigned char)x); o["color"] = c;
    }
    if (flag(j, "hidden")) o["hidden"] = true;
    if (const std::string n = text(j, "material"); !n.empty()) { if (n.size() > 100) bad("The name is too long"); o["material"] = n; }
    if (j.contains("density") && !j["density"].is_null()) { if (!j["density"].is_number() || !(j["density"].get<double>() >= 0 && j["density"].get<double>() <= 100)) bad("The density must be from 0 to 100 grams for each cubic centimetre"); if (j["density"].get<double>() > 0) o["density"] = j["density"]; }
    if (j.contains("print")) { sig(j["print"].at("sig")); if (j["print"].contains("t")) trsf(j["print"]["t"]); o["print"] = j["print"]; }
    return o;
}
// The data of a sculpture is a text in the format Base64. Only the library in sculpt/ reads it.
static std::atomic<int> sculptStamp{0};
static std::shared_ptr<const std::string> base64(const json& j, const std::string& what, size_t most) {
    if (!j.is_string()) bad("The data of the " + what + " is not correct");
    const std::string& s = j.get_ref<const std::string&>(); if (s.empty() || s.size() > most) bad("The " + what + " is too large");
    if (s.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/=") != std::string::npos) bad("The data of the " + what + " is not correct");
    return std::make_shared<const std::string>(s);
}
static std::shared_ptr<const std::string> sculptData(const json& j) { return base64(j, "sculpture", 64u << 20); }
static std::shared_ptr<const std::string> pictureData(const json& j) { return base64(j, "picture", 16u << 20); }
// Examines the position and the size of a picture.
static void checkPicture(Picture& p) {
    for (double k : {p.x, p.y, p.w, p.h, p.angle, p.strength}) if (!std::isfinite(k)) bad("The position of the picture is not correct");
    if (std::fabs(p.x) > 1e6 || std::fabs(p.y) > 1e6 || std::max(p.w, p.h) > 1e5) bad("The picture is too large or too far away");
    if (std::min(p.w, p.h) < 0.01) bad("The picture is too small");
    p.angle = std::remainder(p.angle, 360.0); p.strength = std::clamp(p.strength, 0.05, 1.0);
}
static void readSizes(Picture& p, const json& c) {
    if (!c.is_array() || c.size() > 200) bad("The sizes of the picture are not correct");
    std::vector<Picture::Size> out;
    for (auto& q : c) {
        Picture::Size s{{}, false, 0, false}; const auto fine = [&](const json& v, double most) { return v.is_number() && std::fabs(v.get<double>()) <= most; };
        if (!q.is_object() || !q.contains("at") || !q["at"].is_array() || q["at"].size() != 4) bad("The sizes of the picture are not correct");
        for (size_t i = 0; i < 4; ++i) { if (!fine(q["at"][i], 10)) bad("The sizes of the picture are not correct"); s.at[i] = q["at"][i]; }
        if (q.contains("real")) { if (!fine(q["real"], 1e6) || q["real"].get<double>() < 0) bad("The sizes of the picture are not correct"); s.real = q["real"]; }
        s.circle = flag(q, "circle"); s.use = flag(q, "use") && s.real > 0; out.push_back(s);
    }
    p.sizes = std::move(out);
}
static void readCamera(Picture& p, const json& c) {
    if (!c.is_array() || c.size() != 3 || !c[0].is_number() || !c[1].is_number() || !c[2].is_number()) bad("The position of the camera is not correct");
    p.eyeX = c[0]; p.eyeY = c[1]; p.eye = c[2]; if (!(std::fabs(p.eyeX) < 1e3 && std::fabs(p.eyeY) < 1e3 && p.eye >= 0 && p.eye < 1e3)) bad("The position of the camera is not correct");
}
// The plane of the picture goes up by this distance, in the direction of the camera. An object on the higher plane is nearer to the camera, so the photo shows it too large.
// The lines from the camera give the correct size. The point below the camera stays.
static void liftPicture(Picture& p, double up) {
    if (!(p.eye > 0) || up == 0) return;
    const double far = p.eye * p.w, k = (far - up) / far, t = p.angle * M_PI / 180; if (!(k > 0.05)) bad("The plane is too near to the camera of the picture");
    const double x = (p.eyeX * std::cos(t) - p.eyeY * std::sin(t)) * p.w, y = (p.eyeX * std::sin(t) + p.eyeY * std::cos(t)) * p.w;
    p.x += x * (1 - k); p.y += y * (1 - k); p.w *= k; p.h *= k; checkPicture(p);
}
// A joint in the document: id, body, to, kind, on (the solid of the axis), face, sig, t, and optional angle, distance, flip, gear, ratio
static json jointData(const json& j) {
    json o = json::object(); if (!j.is_object()) bad("The data of the joint is not correct");
    for (auto* k : {"id", "body", "to", "on"}) { if (!j.contains(k) || !j[k].is_number_integer()) bad("The data of the joint is not correct"); o[k] = j[k]; }
    const std::string kind = text(j, "kind"); if (kind != "hinge" && kind != "slide" && kind != "cylinder") bad("The joint must be hinge, slide or cylinder"); o["kind"] = kind;
    for (auto* k : {"angle", "distance"}) if (j.contains(k) && !j[k].empty()) {
        const json& l = j[k]; if (!l.is_array() || l.size() != 2) bad("A limit must have two numbers"); for (auto& v : l) if (!v.is_number() || !std::isfinite(v.get<double>()) || std::fabs(v.get<double>()) > 1e5) bad("A limit must have two numbers");
        if (!(l[0].get<double>() <= l[1].get<double>())) bad("The first limit must be smaller than the second limit"); o[k] = l;
    }
    if (flag(j, "flip")) o["flip"] = true;
    if (num(j, "gear")) o["gear"] = num(j, "gear");
    if (j.contains("ratio")) { if (!j["ratio"].is_number() || !(std::fabs(j["ratio"].get<double>()) <= 1e4)) bad("The ratio is not correct"); if (std::fabs(j["ratio"].get<double>()) > 1e-4) o["ratio"] = j["ratio"]; }
    sig(j.at("sig")); trsf(j.at("t")); o["sig"] = j["sig"]; o["t"] = j["t"]; o["face"] = flag(j, "face"); return o;
}
// The places of the objects on the print plate. An empty list: the object is not on the plate.
static json platePlaces(const json& j) {
    json out = json::object(); if (!j.is_object()) bad("The data of the print plate is not correct");
    for (auto& [k, x] : j.items()) {
        if (k.empty() || k.size() > 9 || k.find_first_not_of("0123456789") != std::string::npos || !x.is_array()) bad("The data of the print plate is not correct");
        if (x.size() > kMostCopies) bad("An object can have 100 copies or less");
        for (auto& p : x) { if (!p.is_array() || p.size() != 3) bad("The data of the print plate is not correct"); for (auto& v : p) if (!v.is_number() || !std::isfinite(v.get<double>()) || std::fabs(v.get<double>()) > 1e5) bad("The data of the print plate is not correct"); }
        out[k] = x;
    }
    return out;
}
static int sculptFormat(const json& j) { if (!j.contains("format")) return 1; if (!j["format"].is_number_integer()) bad("The format of the sculpture is not correct"); const auto n = j["format"].get<int64_t>(); if (n < 1 || n > 1000) bad("The format of the sculpture is not correct"); return int(n); }
static void sculptureUse(const json& j, Sculpture& s) {
    if (j.contains("how")) { s.how = text(j, "how"); if (s.how != "" && s.how != "add" && s.how != "cut" && s.how != "common") bad("This function of the sculpture is not known"); }
    if (j.contains("replaces")) { s.replaces = j["replaces"].get<std::vector<int>>(); if (s.replaces.size() > 1000) bad("The sculpture replaces too many solids"); }
}
Document documentFromJson(const json& j, int level) {
    if (level > Inserted::kMostLevels) bad("The part has too many parts in parts");
    if (j.value("format", "") != "vrcad") bad("This is not a VR CAD file");
    if (j.at("version").get<int>() > 10) bad("The file is from a newer version of the app");
    Document d; d.nextId = j.at("next");
    for (auto& v : j.at("vars")) d.vars.push_back({v.at(0), v.at(1)});
    for (auto& o : j.at("features")) {
        Feature f; f.id = o.at("id"); f.type = o.at("type"); f.name = o.at("name"); f.suppressed = o.at("off"); f.p = o.at("p");
        if (!kNames.count(f.type)) bad("Unknown feature: " + f.type);
        if (!f.p.is_object() || (f.p.contains("now") && !f.p["now"].is_object())) bad("The file is damaged");
        if ((f.p.contains("face_sig") || f.p.contains("edge_sig") || f.p.contains("across_sig") || f.p.contains("corners")) && !f.p.contains("frame") && !f.p.contains("start")) bad("The file is damaged");
        for (auto* k : {"frame", "start", "home"}) if (f.p.contains(k)) try { fromFrame(f.p[k]); } catch (...) { bad("The file is damaged"); }
        if (f.type == "sketch") f.sketch = std::make_shared<Sketch>(sketchFrom(o.at("sketch")));
        if (f.type == "import" && o.contains("part")) {
            f.part = Inserted::make(documentFromJson(o["part"], level + 1));
            if (f.p.contains("set")) { if (!f.p["set"].is_object()) bad("The file is damaged"); for (auto& [k, x] : f.p["set"].items()) if (!x.is_string()) bad("The file is damaged"); }
        } else if (f.type == "import") f.solid = std::make_shared<Imported>("", o.at("brep").get<std::string>());
        if (f.type == "mesh") f.cage = cageFrom(o.at("mesh"));
        if (f.p.contains("follows")) if (const Feature* q = d.find(num(f.p, "follows")); !f.sketch || !q || !q->sketch) bad("The file is damaged");
        d.features.push_back(f);
    }
    if (j.contains("scan")) d.scan = scanLink(j["scan"]);
    if (j.contains("sculptures")) for (auto& x : j["sculptures"]) {
        const json look = solidLook(x); Sculpture s{x.at("id").get<int>(), text(look, "name"), text(look, "color"), flag(look, "hidden"), sculptData(x.at("data")), "", {}, sculptFormat(x), ++sculptStamp}; sculptureUse(x, s);
        if (s.id < 1 || s.id >= d.nextId || d.find(s.id) || std::any_of(d.sculptures.begin(), d.sculptures.end(), [&](auto& q) { return q.id == s.id; })) bad("The file is damaged");
        d.sculptures.push_back(std::move(s));
    }
    if (j.contains("pictures")) for (auto& x : j["pictures"]) {
        const json& at = x.at("at"); if (!at.is_array() || at.size() != 5) bad("The file is damaged");
        Picture p{x.at("sketch").get<int>(), pictureData(x.at("data")), at[0].get<double>(), at[1].get<double>(), at[2].get<double>(), at[3].get<double>(), at[4].get<double>(), x.value("strength", 0.6), flag(x, "hidden"), ++sculptStamp}; checkPicture(p); if (x.contains("camera")) readCamera(p, x["camera"]); if (x.contains("sizes")) readSizes(p, x["sizes"]);
        const Feature* f = d.find(p.sketch); if (!f || !f->sketch || std::any_of(d.pictures.begin(), d.pictures.end(), [&](auto& q) { return q.sketch == p.sketch; })) bad("The file is damaged");
        d.pictures.push_back(std::move(p));
    }
    if (j.contains("solids")) for (auto& [k, x] : j["solids"].items()) { if (k.empty() || k.size() > 9 || k.find_first_not_of("0123456789") != std::string::npos) bad("The file is damaged"); if (json o = solidLook(x); !o.empty()) d.solids[k] = o; }
    if (j.contains("joints")) {
        if (!j["joints"].is_array() || j["joints"].size() > 1000) bad("The file is damaged"); std::set<int> seen;
        for (auto& x : j["joints"]) { json o = jointData(x); const int id = o["id"]; if (id < 1 || id >= d.nextId || d.find(id) || !seen.insert(id).second) bad("The file is damaged"); d.joints.push_back(std::move(o)); }
    }
    if (j.contains("plate")) d.plate = platePlaces(j["plate"]);
    d.marker = j.value("marker", 0); d.show(d.visible());
    return d;
}

// ---------------------------------------------------------------- Screw sizes
// Holes for ISO metric screws, in millimetres. docs/research/SCREW_SIZES.md has the sources.
struct Screw { const char* name; double fine, normal, coarse, thread, bore, boreDepth, sink, nut, nutHeight, insert, insertOutside, insertShort, insertLong; };   // An insert length of 0: the table has none.
const Screw kScrews[] = {
    {"M2", 2.2, 2.4, 2.6, 1.6, 4.4, 2.4, 4.5, 4, 1.6, 3.2, 3.6, 0, 3}, {"M2.5", 2.7, 2.9, 3.1, 2.05, 5.5, 2.9, 5.6, 5, 2, 4, 4.6, 0, 4},
    {"M3", 3.2, 3.4, 3.6, 2.5, 6.5, 3.4, 6.5, 5.5, 2.4, 4, 4.6, 3, 5.7}, {"M4", 4.3, 4.5, 4.8, 3.3, 8, 4.4, 9.6, 7, 3.2, 5.6, 6.3, 4, 8.1},
    {"M5", 5.3, 5.5, 5.8, 4.2, 10, 5.4, 10.65, 8, 4.7, 6.4, 7.1, 5.8, 9.5}, {"M6", 6.4, 6.6, 7, 5, 11, 6.4, 12.85, 10, 5.2, 8, 8.7, 6.8, 12.7},
    {"M8", 8.4, 9, 10, 6.8, 15, 8.6, 17.55, 13, 6.8, 9.7, 10.2, 6.8, 12.7}, {"M10", 10.5, 11, 12, 8.5, 18, 10.6, 20.3, 16, 8.4, 12, 12.6, 0, 12.7}};
const char* const kNut[] = {"nut", "nut_width", "nut_depth", "nut_gap", "nut_angle", "nut_offset", "nut_slot"};
struct HoleSize { double d, head, depth; bool cone; };
const Screw& screwOf(const json& p) { for (auto& q : kScrews) if (text(p, "screw") == q.name) return q; bad("Unknown screw size: " + text(p, "screw")); }
// The depth of a hole for a heat-set insert: 1 mm more than the insert
double insertDepth(const json& p) {
    const Screw& s = screwOf(p); const std::string l = p.contains("insert") ? text(p, "insert") : "long"; if (l != "short" && l != "long") bad("Unknown insert: " + l);
    const double x = l == "short" ? s.insertShort : s.insertLong; if (!x) bad(std::string("The table has no short insert for ") + s.name); return x + 1;
}
// The sizes of a hole with the field "screw". A later change of the screw thus changes all of them.
HoleSize screwHole(const json& p) {
    const Screw* s = &screwOf(p);
    const std::string fit = p.contains("fit") ? text(p, "fit") : "normal", head = p.contains("head") ? text(p, "head") : "none"; if (fit == "insert") insertDepth(p);
    HoleSize h{fit == "fine" ? s->fine : fit == "normal" ? s->normal : fit == "coarse" ? s->coarse : fit == "thread" ? s->thread : fit == "insert" ? s->insert : 0, 0, 0, false};
    if (!h.d) bad("Unknown fit: " + fit);
    if (head == "counterbore") { h.head = s->bore; h.depth = s->boreDepth; }
    else if (head == "countersink") { h.head = s->sink; h.cone = true; }   // 90 degrees. The kernel calculates the depth.
    else if (head != "none") bad("Unknown head: " + head);
    return h;
}

// The posts and the holes of a lid with screws. A size that the user did not type comes from the table.
LidScrews lidScrews(const json& p, const std::map<std::string, double>& vars) {
    const Screw& s = screwOf(p); const double size = std::atof(s.name + 1); const std::string fit = text(p, "post_fit", "thread"), head = text(p, "head", "none"); LidScrews q;
    auto up = [](double x) { return std::ceil(x * 10 - 1e-9) / 10; }; const double wall = std::max(1.6, size * 0.4); q.through = s.normal;
    if (fit == "thread") { q.hole = s.thread; q.deep = up(3 * size); q.post = up(q.hole + 2 * wall); }
    else if (fit == "insert") { q.hole = s.insert; q.deep = s.insertLong + 1; q.post = up(s.insertOutside + 2 * wall); }
    else if (fit == "nut") { q.hole = s.normal; q.nutWidth = s.nut + 0.4; q.nutHeight = s.nutHeight + 0.4; q.nutAt = up(std::max(2.0, size * 0.8)); q.deep = up(q.nutAt + q.nutHeight + std::max(3.0, size)); q.post = up(q.nutWidth * 2 / std::sqrt(3.0) + 2 * wall); }
    else bad("The hole of a post must be thread, insert or nut");
    if (head == "counterbore") { q.head = s.bore; q.headDepth = s.boreDepth; } else if (head == "countersink") { q.head = s.sink; q.cone = true; } else if (head != "none") bad("Unknown head: " + head);
    if (p.contains("post_depth")) { q.deep = value(p, "post_depth", vars); if (!(q.deep >= 1 && q.deep <= 1000)) bad("The depth of the hole must be from 1 to 1000 mm"); if (fit == "nut" && q.deep < q.nutAt + q.nutHeight) bad("The depth of the hole is too small for the nut"); }
    if (p.contains("post")) { q.post = value(p, "post", vars); const double least = (fit == "nut" ? q.nutWidth * 2 / std::sqrt(3.0) : fit == "insert" ? s.insertOutside : q.hole) + 0.8; if (!(q.post >= least - 1e-9 && q.post <= 1000)) { char b[90]; std::snprintf(b, sizeof b, "The diameter of the post must be %.4g mm or more for this screw", up(least)); bad(b); } }
    q.automatic = !p.contains("places") || !p["places"].is_array(); if (!q.automatic) for (auto& x : p["places"]) q.at.push_back({x.at(0), x.at(1)});
    return q;
}

// ---------------------------------------------------------------- Evaluator
// Constraints that hold all of a curve
void fixGeo(Sketch& s, const Geometry& g) {
    auto radius = [&] { char b[40]; std::snprintf(b, sizeof b, "%.12g", g.v[2]); s.addConstraint(Con::Radius, {g.id, Edge}, {}, {}, b); };
    if (g.type == Geo::Circle) { s.addConstraint(Con::Lock, {g.id, Center}); radius(); }
    else if (g.type == Geo::Spline) for (size_t i = 0; i < g.pts.size(); ++i) s.addConstraint(Con::Lock, {g.id, Knot + (int)i});
    else if (g.type == Geo::Arc) { s.addConstraint(Con::Lock, {g.id, Start}); s.addConstraint(Con::Lock, {g.id, End}); radius(); }
    else { s.addConstraint(Con::Lock, {g.id, Start}); if (g.type == Geo::Line) s.addConstraint(Con::Lock, {g.id, End}); }
}
// A copy of a sketch for a different plane. Its model edges do not follow the solid, and it has no named sizes.
Sketch freeCopy(const Sketch& s) {
    Sketch n = s; for (auto& k : n.cons) k.name.clear();
    for (auto& o : s.geos) if (o.extBody) {
        Geometry& g = *n.geo(o.id); g.extBody = 0; g.ext = {}; g.corner = {}; if (g.cut) g.pts.clear(); g.cut = 0;
        n.cons.erase(std::remove_if(n.cons.begin(), n.cons.end(), [&](const Constraint& k) { return k.a.geo == g.id && !k.b.geo && !k.reference && (k.type == Con::Lock || k.type == Con::Radius); }), n.cons.end());
        fixGeo(n, Geometry(g));
    }
    return n;
}
// A sketch can get a different plane later. "home" is its first plane. The solid that a feature makes from the sketch then moves with the plane.
// Thus the later features find their faces and edges again, as after a transform.
static bool homeMove(const Document& d, int body, const std::map<int, gp_Ax3>& planes, gp_Trsf& t) {
    static const std::set<std::string> one = {"pad", "revolve", "helix"};   // The other features also use a second sketch.
    const Feature* f = d.find(body); if (!f || !one.count(f->type)) return false;
    const Feature* s = d.find(num(f->p, "sketch")); auto a = planes.find(num(f->p, "sketch")); if (!s || a == planes.end() || !s->p.contains("home")) return false;
    t.SetDisplacement(fromFrame(s->p["home"]), a->second); return true;
}
static bool onlyHome(const Document& d, int body, const Moves& m, const std::map<int, gp_Ax3>& planes) { gp_Trsf t; return m.count(body) && homeMove(d, body, planes, t) && sameMove(t, m.at(body)); }
static json frameJson(const gp_Ax3& a) { return {{"o", jv(a.Location().XYZ())}, {"n", jv(a.Direction().XYZ())}, {"x", jv(a.XDirection().XYZ())}}; }
static gp_Ax3 firstPlane(const Document& d, const Feature& f, const std::map<std::string, double>& vars, const std::map<int, gp_Ax3>& planes, const std::map<int, TopoDS_Shape>& bodies, json& now, const Moves& moves, const std::map<int, std::shared_ptr<const Sketch>>* solved);
// From the plane of a face to the middle between it and a second face, which must be parallel
static const char* const kNotParallel = "The two faces of the middle plane must be flat and parallel";
static gp_Vec halfWay(const gp_Ax3& a, const FaceInfo& q) {
    const gp_Vec n(a.Direction()), m(q.normal.x, q.normal.y, q.normal.z); if (!q.planar || n.Crossed(m).Magnitude() > 1e-6) bad(kNotParallel);
    return n * (n.Dot(gp_Vec(a.Location(), gp_Pnt(q.origin.x, q.origin.y, q.origin.z))) / 2);
}
static gp_Vec toMiddle(const std::map<int, TopoDS_Shape>& bodies, const json& p, const char* k, const char* body, json& now, const Moves& moves, const gp_Ax3& a) {
    const int on = num(p, body); auto b = bodies.find(on); const int i = b == bodies.end() ? 0 : faceOf(b->second, p, k, now, on, moves); if (!i) bad("The second face of the middle plane is lost");
    return halfWay(a, faceInfo(b->second, i));
}
static gp_Ax3 sketchPlane(const Document& d, const Feature& f, const std::map<std::string, double>& vars, const std::map<int, gp_Ax3>& planes, const std::map<int, TopoDS_Shape>& bodies, json& now, const Moves& moves = {}, const std::map<int, std::shared_ptr<const Sketch>>* solved = nullptr) {
    gp_Ax3 a = firstPlane(d, f, vars, planes, bodies, now, moves, solved);
    // The user turned the sketch about its origin, or turned it over.
    if (flag(f.p, "over")) a.Rotate(gp_Ax1(a.Location(), a.YDirection()), kPi);
    if (const int t = num(f.p, "turn")) a.Rotate(gp_Ax1(a.Location(), a.Direction()), t * kPi / 180);
    return a;
}
static gp_Ax3 firstPlane(const Document& d, const Feature& f, const std::map<std::string, double>& vars, const std::map<int, gp_Ax3>& planes, const std::map<int, TopoDS_Shape>& bodies, json& now, const Moves& moves, const std::map<int, std::shared_ptr<const Sketch>>* solved) {
    gp_Ax3 a;
    if (f.p.contains("points") || f.p.contains("corners")) {   // A plane through three points. The first point is the origin, and the second gives the X direction.
        std::vector<gp_Pnt> q;
        if (f.p.contains("points")) for (auto& x : f.p["points"]) q.push_back(gp_Pnt(x.at(0), x.at(1), x.at(2)));
        else {
            auto b = bodies.find(num(f.p, "corner_body")); json n = json::array();
            for (auto& x : refs(f.p, "corners")) { Corner c = movedCorner(corner(x), refMove(f.p, "corners", num(f.p, "corner_body"), moves)); if (b == bodies.end() || !findCorner(b->second, c)) bad("A corner of the sketch plane is lost"); n.push_back(cornerJson(c)); q.push_back(gp_Pnt(c.p.x, c.p.y, c.p.z)); }
            now["corners"] = n;
        }
        if (q.size() != 3) bad("Select three points");
        gp_Vec x(q[0], q[1]), z = x.Crossed(gp_Vec(q[0], q[2])); if (x.Magnitude() < 1e-6 || z.Magnitude() < 1e-6 * x.Magnitude() * std::max(1.0, x.Magnitude())) bad("The three points are on one line");
        a = gp_Ax3(q[0], gp_Dir(z), gp_Dir(x));
        if (f.p.contains("offset")) a.Translate(gp_Vec(a.Direction()) * value(f.p, "offset", vars));
        return a;
    }
    const json old = f.p.contains("now") ? f.p["now"] : json::object();
    const auto from = [&](int body, const char* k) { return old.contains("t0") ? trsf(old["t0"]) : old.contains(k) ? gp_Trsf() : moveOf(moves, body); };   // The movement of the solid when the user made the sketch
    if (f.p.contains("across_sketch")) {   // Across the end of a curve of a sketch. The Y direction is the normal of that sketch.
        const int on = num(f.p, "across_sketch"); auto q = planes.find(on); const Feature* k = d.find(on); std::shared_ptr<const Sketch> s = k ? k->sketch : nullptr;
        if (solved) if (auto w = solved->find(on); w != solved->end()) s = w->second;
        if (q == planes.end() || !s || !s->geo(num(f.p, "across"))) bad("The line of the sketch plane is lost");
        const CurveEnd e = curveEnd(sketchCurve(*s, num(f.p, "across"), q->second), num(f.p, "across_end") == 2);
        a = gp_Ax3(e.at, gp_Dir(e.in), gp_Dir(gp_Vec(q->second.Direction()).Crossed(e.in)));
        if (f.p.contains("offset")) a.Translate(gp_Vec(a.Direction()) * value(f.p, "offset", vars));
        return a;
    }
    if (f.p.contains("across_sig")) {   // Across the end of an edge
        const int on = num(f.p, "across_body"); auto b = bodies.find(on); const int i = b == bodies.end() ? 0 : faceOf(b->second, f.p, "across_sig", now, on, moves, false); if (!i) bad("The edge of the sketch plane is lost");
        const TopoDS_Shape edge = subEdge(b->second, i); CurveEnd e = curveEnd(edge, num(f.p, "across_end") == 2);
        const json& c = refs(f.p, "chord"); const Vec3 to = movedDir({c.at(0), c.at(1), c.at(2)}, refMove(f.p, "chord", on, moves));   // The start and the end of an edge can change. The direction to the other end shows the correct one.
        if (e.chord.Magnitude() > 1e-6 && e.chord.Dot(gp_Vec(to.x, to.y, to.z)) < 0) e = curveEnd(edge, num(f.p, "across_end") != 2);
        now["chord"] = jv(e.chord.XYZ()); a = fromFrame(f.p.at("frame"));
        if (moves.count(on) || old.contains("t0")) { const gp_Trsf t0 = from(on, "across_sig"); a.Transform(moveOf(moves, on) * t0.Inverted()); now["t0"] = trsfJson(t0); }
        gp_Vec x(a.XDirection()); x -= e.in * e.in.Dot(x); a = x.Magnitude() > 1e-6 ? gp_Ax3(e.at, gp_Dir(e.in), gp_Dir(x)) : gp_Ax3(e.at, gp_Dir(e.in));
        if (f.p.contains("offset")) a.Translate(gp_Vec(a.Direction()) * value(f.p, "offset", vars));
        return a;
    }
    const Feature* capPad = f.p.contains("cap") ? d.find(num(f.p, "cap")) : nullptr;
    const int on = num(f.p, "face_body");
    const bool moved = f.p.contains("face_sig") && ((moves.count(on) && !(capPad && onlyHome(d, on, moves, planes))) || old.contains("t0"));   // A transform is before this sketch.
    if (f.p.contains("cap") && !moved && !(capPad && toFace(capPad->p))) {   // The sketch is on the end of a pad. It moves when the length changes.
        const Feature* pad = capPad;
        if (!pad) bad("The face of the sketch is lost");
        auto it = planes.find(num(pad->p, "sketch"));
        if (it == planes.end()) bad("The face of the sketch is lost");
        const auto [bot, top] = padEnds(pad->p, vars);
        bool end = flag(f.p, "cap_end");
        a = fromFrame(f.p.at("frame"));
        now["cap0"] = old.contains("cap0") ? old["cap0"] : frameJson(it->second);   // The plane of the pad when the user made the sketch. The sketch turns with it.
        gp_Trsf turn; turn.SetDisplacement(fromFrame(now["cap0"]), it->second); if (!sameMove(turn, gp_Trsf())) a.Transform(turn);
        gp_Dir n = it->second.Direction();
        double want = gp_Vec(n).Dot(gp_Vec(it->second.Location().XYZ())) + (end ? top : bot), is = gp_Vec(n).Dot(gp_Vec(a.Location().XYZ()));
        a.Translate(gp_Vec(n) * (want - is));
        if (auto b = bodies.find(num(f.p, "face_body")); f.p.contains("face_sig") && b != bodies.end()) faceOf(b->second, f.p, "face_sig", now, on, moves);   // For a later change of the pad
    } else if (f.p.contains("face_sig")) {   // The sketch follows the plane of the face. It does not move along the plane.
        auto b = bodies.find(num(f.p, "face_body")); int i = b == bodies.end() ? 0 : faceOf(b->second, f.p, "face_sig", now, on, moves); if (!i) bad("The face of the sketch is lost");
        a = fromFrame(f.p.at("frame"));
        if (moved) {   // The sketch goes with the solid. "t0" is the movement of the solid when the user made the sketch.
            const gp_Trsf t0 = from(on, "face_sig");
            a.Transform(moveOf(moves, on) * t0.Inverted()); now["t0"] = trsfJson(t0);
        }
        if (flag(f.p, "round")) {   // The plane touches a round face.
            a = tangentPlane(b->second, i, a, value(f.p, "angle", vars, "0"), std::fabs(fromFrame(f.p.at("frame")).Direction().Z()) > 0.7);
            if (f.p.contains("offset")) a.Translate(gp_Vec(a.Direction()) * value(f.p, "offset", vars));
            return a;
        }
        FaceInfo q = faceInfo(b->second, i); if (!q.planar) bad("The face of the sketch is not flat");
        gp_Vec n(q.normal.x, q.normal.y, q.normal.z), x(a.XDirection()); gp_Pnt o = a.Location();
        o.Translate(n * n.Dot(gp_Vec(o, gp_Pnt(q.origin.x, q.origin.y, q.origin.z)))); x -= n * n.Dot(x);
        a = x.Magnitude() > 1e-6 ? gp_Ax3(o, gp_Dir(n), gp_Dir(x)) : gp_Ax3(o, gp_Dir(n));
        if (f.p.contains("mid_sig")) a.Translate(toMiddle(bodies, f.p, "mid_sig", "mid_body", now, moves, a));
    } else if (f.p.contains("frame")) a = fromFrame(f.p["frame"]);
    else a = basePlane(text(f.p, "plane", "XY"));
    if (f.p.contains("angle")) {   // The plane turns around an edge, or around one of its axes.
        gp_Pnt o = a.Location(); gp_Dir d = text(f.p, "axis", "X") == "Y" ? a.YDirection() : a.XDirection();
        if (f.p.contains("edge_sig")) {
            auto b = bodies.find(num(f.p, "edge_body")); int i = b == bodies.end() ? 0 : faceOf(b->second, f.p, "edge_sig", now, num(f.p, "edge_body"), moves, false); if (!i) bad("The edge of the sketch plane is lost");
            EdgeSig e = edgeSig(b->second, i); d = gp_Dir(e.dir.x, e.dir.y, e.dir.z); o = gp_Pnt(e.mid.x, e.mid.y, e.mid.z);
            const gp_Vec n(a.Direction()); if (e.kind != 1 || std::fabs(n.Dot(gp_Vec(d))) > 1e-6) bad("Select a straight edge that is parallel to the plane");
            a.Translate(n * n.Dot(gp_Vec(a.Location(), o)));   // The plane goes through the edge.
            // A positive angle lifts the plane from the material of the face. Without a face, the edge gets the direction of the plane axes.
            gp_Vec in = f.p.contains("face_sig") ? gp_Vec(o, [&] { EdgeSig q = sig(now.contains("face_sig") ? now["face_sig"] : refs(f.p, "face_sig")); return gp_Pnt(q.mid.x, q.mid.y, q.mid.z); }()) : gp_Vec();
            double k = in.Magnitude() > 0 ? n.Crossed(gp_Vec(d)).Dot(in) : gp_Vec(d).Dot(gp_Vec(a.XDirection())); if (std::fabs(k) < 1e-6) k = gp_Vec(d).Dot(gp_Vec(a.YDirection()));
            if (k < 0) d.Reverse();
        }
        a.Rotate(gp_Ax1(o, d), value(f.p, "angle", vars) * kPi / 180);
    }
    if (f.p.contains("offset")) a.Translate(gp_Vec(a.Direction()) * value(f.p, "offset", vars));
    return a;
}
void Evaluator::apply(const Document& d, const Feature& f, const std::map<std::string, double>& vars, Step& s, const std::map<int, gp_Ax3>& planes, const std::map<int, std::shared_ptr<const Sketch>>& solved) {
    const json& p = f.p;
    auto plane = [&](const char* k) -> const gp_Ax3& { auto it = planes.find(num(p, k)); if (it == planes.end()) bad("The sketch does not exist"); return it->second; };
    auto sk = [&](const char* k) -> const Sketch& { auto it = solved.find(num(p, k)); if (it == solved.end()) bad("The sketch does not exist"); return *it->second; };
    auto lastBody = [&] { return s.bodies.empty() ? 0 : s.bodies.rbegin()->first; };
    // Without "body", a feature keeps the solid that it used the first time. A move in the history then does not change it.
    const int kept = !num(p, "body") && p.contains("now") ? num(p["now"], "body") : 0;
    auto bodyOf = [&](const char* k) {
        const bool own = std::string(k) == "body"; int b = num(p, k); if (!b) b = own && kept ? kept : lastBody();
        if (!s.bodies.count(b)) bad("The body does not exist");
        if (own && !num(p, k)) s.now["body"] = b;
        return b;
    };
    auto combine = [&](const TopoDS_Shape& tool, char op, int body) { s.bodies[body] = boolean(s.bodies.at(body), tool, op); };
    // The path of a pipe, for a sweep or a pattern
    auto pipeOf = [&]() -> const TopoDS_Shape* { const Feature* q = d.find(num(p, "path")); if (!q || q->type != "pipe") return nullptr; auto it = s.tools.find(q->id); if (it == s.tools.end() || it->second.line.IsNull()) bad("The pipe of the path does not exist"); return &it->second.line; };
    TopoDS_Shape line;
    if (f.type == "sketch") return;
    if (f.type == "boolean") {
        int a = bodyOf("body"), b = num(p, "body2"); if (!s.bodies.count(b) || a == b) bad("Select two different bodies");
        std::string op = text(p, "op", "add"); TopoDS_Shape tool = s.bodies.at(b);
        if (p.contains("clearance")) tool = withGap(tool, value(p, "clearance", vars));
        if (p.contains("exit")) tool = openWay(tool, wayOf(text(p, "exit")), reach(s.bodies.at(a), tool));
        combine(tool, op == "cut" ? '-' : op == "intersect" ? '&' : '+', a);
        if (!flag(p, "keep")) s.bodies.erase(b);
        return;
    }
    if (f.type == "fillet" || f.type == "chamfer") {
        int b = bodyOf("body"); std::vector<EdgeSig> e = refSigs(p, "edge_sigs", b, s.moves);
        if (!findItems(s.bodies.at(b), e, false)) bad("An edge was not found. Delete this feature and select the edges again");
        json now = json::array(); for (auto& x : e) now.push_back(sig(x));
        double r = value(p, "radius", vars);
        if (f.type == "chamfer" && (p.contains("radius2") || p.contains("angle"))) {   // "sides" has the normal of the first face at each edge.
            ChamferSize z; z.first = r; z.flip = flag(p, "flip"); if (p.contains("angle")) { z.angle = value(p, "angle", vars); if (z.angle == 0) bad("The angle must be from 1 to 179 degrees"); } else z.second = value(p, "radius2", vars);
            std::vector<Vec3> sides; if (p.contains("now") && p["now"].contains("sides")) for (auto& q : p["now"]["sides"]) sides.push_back(movedDir({q.at(0), q.at(1), q.at(2)}, refMove(p, "sides", b, s.moves)));
            s.bodies[b] = chamfer(s.bodies.at(b), e, z, sides); json l = json::array(); for (auto& q : sides) l.push_back({q.x, q.y, q.z}); s.now["sides"] = l;
        } else s.bodies[b] = f.type == "fillet" ? fillet(s.bodies.at(b), e, r) : chamfer(s.bodies.at(b), e, r);
        s.now["edge_sigs"] = now;
        return;
    }
    if (f.type == "shell") { 
        int b = bodyOf("body"); std::vector<int> open; json now = json::array();
        if (p.contains("face_sigs")) {
            std::vector<EdgeSig> e = refSigs(p, "face_sigs", b, s.moves);
            if (!findItems(s.bodies.at(b), e, true)) bad("A face was not found. Select the open faces again");
            for (auto& x : e) { open.push_back(x.index); now.push_back(sig(x)); }
        }
        else open = ints(p, "faces");   // An old file has only the numbers.
        s.bodies[b] = shell(s.bodies.at(b), open, value(p, "thickness", vars)); if (!now.empty()) s.now["face_sigs"] = now; return;
    }
    if (f.type == "thread") {
        int b = bodyOf("body"); json q = json::array(); std::vector<EdgeSig> e = refSigs(p, "face_sigs", b, s.moves);
        if (!findItems(s.bodies.at(b), e, true)) bad("A face was not found. Select the faces again");
        for (auto& x : e) q.push_back(sig(x));
        const double length = p.contains("length") ? value(p, "length", vars) : 0; if (p.contains("length") && !(length > 1e-6)) bad("The length must be more than zero");
        Tool out{{}, '-', b}; TopoDS_Compound c; BRep_Builder bb; bb.MakeCompound(c);
        const TopoDS_Shape old = s.bodies.at(b); const double all = volume(old); double sum = 0; TopoDS_Shape one;
        for (auto& x : e) { out.shapes.emplace_back(); one = cutThread(old, x.index, value(p, "pitch", vars), length, flag(p, "left"), flag(p, "reversed"), value(p, "clearance", vars, "0"), &out.shapes.back()); sum += all - volume(one); bb.Add(c, out.shapes.back()); }
        if (e.size() == 1) s.bodies[b] = one; else { combine(c, '-', b); if (all - volume(s.bodies.at(b)) < 0.5 * sum) bad("The thread did not work. Make a thread for each face"); } s.tools[f.id] = out; s.now["face_sigs"] = q;
        return;
    }
    if (f.type == "remove_faces" || f.type == "move_faces") {
        const int b = bodyOf("body"); std::vector<EdgeSig> e = refSigs(p, "face_sigs", b, s.moves);
        if (!findItems(s.bodies.at(b), e, true)) bad("A face was not found. Select the faces again");
        std::vector<int> n; json now = json::array(); for (auto& x : e) { n.push_back(x.index); now.push_back(sig(x)); }
        const TopoDS_Shape& q = s.bodies.at(b); s.bodies[b] = f.type == "remove_faces" ? removeFaces(q, n) : p.contains("radius") ? roundFaces(q, n, value(p, "radius", vars)) : moveFaces(q, n, value(p, "distance", vars));
        s.now["face_sigs"] = now; return;
    }
    if (f.type == "draft") {
        int b = bodyOf("body"), neutral = 0; std::vector<EdgeSig> e = refSigs(p, "face_sigs", b, s.moves);
        if (!findItems(s.bodies.at(b), e, true)) bad("A face was not found. Select the faces again");
        if (p.contains("neutral_sig")) { neutral = faceOf(s.bodies.at(b), p, "neutral_sig", s.now, b, s.moves); if (!neutral) bad("A face was not found. Select the faces again"); }
        std::vector<int> n; json now = json::array(); for (auto& x : e) { n.push_back(x.index); now.push_back(sig(x)); }
        s.bodies[b] = draft(s.bodies.at(b), n, neutral, value(p, "angle", vars)); s.now["face_sigs"] = now;
        return;
    }
    auto moveBody = [&](int b, const gp_Trsf& t) {
        s.bodies[b] = movedShape(s.bodies.at(b), t); s.moves[b] = t * moveOf(s.moves, b);
        for (auto& [id, k] : s.tools) { if (k.body == b) { for (auto& q : k.shapes) q = movedShape(q, t); if (!k.line.IsNull()) k.line = movedShape(k.line, t); } for (auto& m : k.more) if (m.body == b) for (auto& q : m.shapes) q = movedShape(q, t); }   // A later pattern copies the feature at its new place.
    };
    if (f.type == "place") {   // The faces or the axes of two solids agree. The first solid moves.
        const int b = bodyOf("body"), to = bodyOf("to_body"); if (b == to) bad("Select two different solids");
        std::vector<EdgeSig> own = refSigs(p, "own_sigs", b, s.moves), other = refSigs(p, "to_sigs", to, s.moves); const json &k = p.at("own_faces"), &q = p.at("to_faces"), &flips = p.at("flips");
        std::vector<PlacePair> pairs; json nowOwn = json::array(), nowTo = json::array();
        auto item = [&](int id, EdgeSig& e, bool face) { std::vector<EdgeSig> v{e}; if (!findItems(s.bodies.at(id), v, face)) bad(face ? "A face was not found. Select the faces again" : "An edge was not found. Select the edges again"); e = v[0]; return placeItem(s.bodies.at(id), face ? Item{e.index, 0} : Item{0, e.index}); };
        for (size_t i = 0; i < own.size(); ++i) { PlacePair x; x.own = item(b, own[i], k.at(i)); x.to = item(to, other.at(i), q.at(i)); x.flip = flips.at(i); pairs.push_back(x); }
        const Placed r = placeSolid(pairs, value(p, "distance", vars, "0"), value(p, "angle", vars, "0"), value(p, "x", vars, "0"), value(p, "y", vars, "0"));
        // The run keeps the movement after this feature in "now". Thus the faces of the solid are kept at their new position.
        for (auto& e : own) nowOwn.push_back(sig(movedSig(e, r.move))); for (auto& e : other) nowTo.push_back(sig(e));
        moveBody(b, r.move); s.now["own_sigs"] = nowOwn; s.now["to_sigs"] = nowTo; if (r.rest > 1e-4) s.now["rest"] = r.rest;
        return;
    }
    if (f.type == "split") {   // The front side becomes a new solid, or only one side stays.
        const int b = bodyOf("body"); const TopoDS_Shape solid = s.bodies.at(b); Halves h;
        if (num(p, "sketch")) {
            const Sketch& q = sk("sketch"); const gp_Ax3& a = plane("sketch"); TopoDS_Shape face; try { face = sketchFace(q, a); } catch (const KernelError&) {}
            if (!face.IsNull()) h = splitByShape(solid, face, a);
            else { TopoDS_Shape line; try { line = sketchWire(q, a); } catch (const KernelError&) { bad("The sketch must have closed shapes or one connected line"); } h = splitByLine(solid, line, a); }
        } else {
            gp_Ax3 a;
            if (p.contains("plane_sig")) {
                const int k = bodyOf("plane_body"), i = faceOf(s.bodies.at(k), p, "plane_sig", s.now, k, s.moves); if (!i) bad("The face of the split is lost");
                const FaceInfo q = faceInfo(s.bodies.at(k), i); if (!q.planar) bad("Select a flat face"); a = gp_Ax3(gp_Pnt(q.origin.x, q.origin.y, q.origin.z), gp_Dir(q.normal.x, q.normal.y, q.normal.z));
                if (p.contains("plane_sig2")) a.Translate(toMiddle(s.bodies, p, "plane_sig2", "plane_body2", s.now, s.moves, a));
            } else a = num(p, "plane_sketch") ? plane("plane_sketch") : basePlane(text(p, "plane", "XY"));
            a.Translate(gp_Vec(a.Direction()) * value(p, "distance", vars, "0")); h = splitByPlane(solid, a);
            if (text(p, "keep", "both") == "both") s.cuts[f.id] = {b, a, solid, moveOf(s.moves, b)};
        }
        const std::string keep = text(p, "keep", "both"); s.bodies[b] = keep == "front" ? h.front : h.back;
        if (keep == "both") { s.bodies[f.id] = h.front; s.tools[f.id] = {{h.front}, '+', f.id, {}}; if (auto m = s.moves.find(b); m != s.moves.end()) s.moves[f.id] = gp_Trsf(m->second); }
        return;
    }
    if (f.type == "lid") {   // The lid is a new solid. The box can get a groove, or it is the lower part of the solid.
        const int b = bodyOf("body"), i = faceOf(s.bodies.at(b), p, "plane_sig", s.now, b, s.moves); if (!i) bad("The face of the lid is lost");
        LidSpec q; q.thickness = value(p, "thickness", vars, "2"); q.lip = value(p, "lip", vars, "4"); q.width = value(p, "lip_width", vars, "1.5"); q.gap = value(p, "lip_gap", vars, "0.2");
        if (p.contains("distance") && !((q.depth = value(p, "distance", vars)) > 0)) bad("The distance of the cut must be more than zero");
        if (text(p, "kind", "edge") == "snap" && !((q.ridge = value(p, "snap", vars, "0.4")) > 0)) bad("The size of the snap must be from 0.1 to 5 mm");
        const bool screws = text(p, "kind", "edge") == "screws"; if (screws) { q.screws = lidScrews(p, vars); q.move = moveOf(s.moves, b); }
        Lidded r; auto keep = [&] { if (screws && !r.opening.IsNull()) s.cuts[f.id] = {b, r.plane, extrude(r.opening, r.plane.Direction(), -1, 1), moveOf(s.moves, b)}; };
        try { makeLid(s.bodies.at(b), i, q, r); } catch (const KernelError&) { keep(); throw; } keep();   // The user can also move a screw that gives an error.
        if (screws) { json at = json::array(); for (auto& x : r.at) at.push_back({x.x, x.y}); s.now["places"] = at; } s.bodies[b] = r.box; s.bodies[f.id] = r.lid; s.tools[f.id] = {{r.lid}, '+', f.id, {}}; if (auto m = s.moves.find(b); m != s.moves.end()) s.moves[f.id] = gp_Trsf(m->second);
        return;
    }
    if (f.type == "pins") {   // Pins and holes between the two sides of a split. The sides can move after the split.
        auto cut = s.cuts.find(num(p, "split")); if (cut == s.cuts.end()) bad("Pins need a split that keeps the two sides and has a flat cut");
        const int one = cut->first, two = cut->second.back; if (!s.bodies.count(one) || !s.bodies.count(two)) bad("The two sides of the split must be separate solids. Put the pins before the feature that joins them");
        PinSpec q; const std::string shape = text(p, "shape", "round"), on = text(p, "on", "back"); q.shape = shape == "square" ? PinSpec::Square : shape == "dovetail" ? PinSpec::Dovetail : PinSpec::Round; q.on = on == "front" ? PinSpec::Front : on == "loose" ? PinSpec::Loose : PinSpec::Back;
        q.size = value(p, "pin_size", vars, "5"); q.depth = value(p, "pin_depth", vars, "5"); q.gap = value(p, "pin_gap", vars, "0.1"); q.angle = value(p, "pin_angle", vars, "0") * kPi / 180;
        q.automatic = !p.contains("places") || !p["places"].is_array(); if (!q.automatic) for (auto& x : p["places"]) q.at.push_back({x.at(0), x.at(1)});
        auto since = [&](int b) { const gp_Trsf t = moveOf(s.moves, b); return sameMove(t, cut->second.move) ? gp_Trsf() : t * cut->second.move.Inverted(); }; const gp_Trsf t1 = since(one), t2 = since(two);
        auto put = [&](const TopoDS_Shape& x, const gp_Trsf& t) { return t.Form() == gp_Identity ? x : movedShape(x, t); };
        const Pinned r = addPins(put(s.bodies.at(one), t1.Inverted()), put(s.bodies.at(two), t2.Inverted()), cutFace(cut->second.solid, cut->second.plane), cut->second.plane, q);
        s.bodies[one] = put(r.front, t1); s.bodies[two] = put(r.back, t2); if (!r.loose.IsNull()) { s.bodies[f.id] = put(r.loose, t2); s.tools[f.id] = {{s.bodies[f.id]}, '+', f.id, {}}; if (auto m = s.moves.find(two); m != s.moves.end()) s.moves[f.id] = gp_Trsf(m->second); }
        json at = json::array(); for (auto& x : r.at) at.push_back({x.x, x.y}); s.now["places"] = at; return;
    }
    if (f.type == "scale") {   // One point stays: the centre of the box, the origin or a corner.
        const int b = bodyOf("body"); double k[3]; for (int i = 0; i < 3; ++i) { k[i] = value(p, p.contains("factor") ? "factor" : i == 0 ? "x" : i == 1 ? "y" : "z", vars, "1"); if (!(k[i] >= 1e-3 && k[i] <= 1000)) bad("The scale must be from 0.001 to 1000"); }
        const std::string stay = text(p, "fixed", "center"); gp_Pnt at(0, 0, 0); Corner c;
        if (stay == "center") { Vec3 lo, hi; exactBounds(s.bodies.at(b), lo, hi); at = gp_Pnt((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, (lo.z + hi.z) / 2); }
        if (stay == "corner") { c = movedCorner(corner(refs(p, "corner_sig")), refMove(p, "corner_sig", b, s.moves)); if (!findCorner(s.bodies.at(b), c)) bad("The corner of the scale is lost"); at = gp_Pnt(c.p.x, c.p.y, c.p.z); }
        gp_Trsf t; const bool same = std::fabs(k[0] - k[1]) < 1e-12 && std::fabs(k[0] - k[2]) < 1e-12;
        if (same) { t.SetScale(at, k[0]); if (std::fabs(k[0] - 1) > 1e-12) moveBody(b, t); }
        else {   // This is not a movement. The later features find their faces by the numbers, which stay the same.
            s.bodies[b] = stretch(s.bodies.at(b), k[0], k[1], k[2], at); s.now["stretch"] = {k[0], k[1], k[2], at.X(), at.Y(), at.Z()};
            for (auto& [id, q] : s.tools) { if (q.body == b) { for (auto& x : q.shapes) x = stretch(x, k[0], k[1], k[2], at); if (!q.line.IsNull()) q.line = stretch(q.line, k[0], k[1], k[2], at); } for (auto& m : q.more) if (m.body == b) for (auto& x : m.shapes) x = stretch(x, k[0], k[1], k[2], at); }
        }
        if (stay == "corner") s.now["corner_sig"] = cornerJson(same ? movedCorner(c, t) : c);   // "now" has the movement after this feature.
        return;
    }
    if (f.type == "transform" || f.type == "copy") {   // The solid turns about the centre of its box: X, then Y, then Z. Then it moves.
        const int b = bodyOf("body"); auto turn = [&](const char* k, gp_Dir d) { gp_Trsf t; t.SetRotation(gp_Ax1(gp_Pnt(0, 0, 0), d), value(p, k, vars, "0") * kPi / 180); return t; };
        Vec3 lo, hi; exactBounds(s.bodies.at(b), lo, hi); gp_Trsf to, from; from.SetTranslation(gp_Vec(-(lo.x + hi.x) / 2, -(lo.y + hi.y) / 2, -(lo.z + hi.z) / 2));
        to.SetTranslation(gp_Vec(value(p, "dx", vars, "0") + (lo.x + hi.x) / 2, value(p, "dy", vars, "0") + (lo.y + hi.y) / 2, value(p, "dz", vars, "0") + (lo.z + hi.z) / 2));
        const gp_Trsf t = to * turn("rz", gp_Dir(0, 0, 1)) * turn("ry", gp_Dir(0, 1, 0)) * turn("rx", gp_Dir(1, 0, 0)) * from;
        if (f.type == "copy") { s.bodies[f.id] = movedShape(s.bodies.at(b), t); s.tools[f.id] = {{s.bodies[f.id]}, '+', f.id, {}}; return; }
        moveBody(b, t);
        return;
    }
    if (kPattern.count(f.type)) {
        std::vector<Tool> tools; std::vector<int> src = p.contains("sources") ? ints(p, "sources") : std::vector<int>{};
        if (int i = num(p, "source")) src.push_back(i);
        for (int i : src) if (!s.tools.count(i)) bad("Select a feature that adds or cuts material");
        // The order of the history: a hole cuts the copies of its boss.
        for (auto& q : d.features) if (std::find(src.begin(), src.end(), q.id) != src.end()) {
            auto it = s.tools.find(q.id);
            tools.push_back({it->second.shapes, it->second.op, it->second.body}); tools.insert(tools.end(), it->second.more.begin(), it->second.more.end());
        }
        if (src.empty()) { int b = bodyOf("body"); tools.push_back({{s.bodies.at(b)}, '+', b}); }
        for (auto& k : tools) if (!s.bodies.count(k.body)) bad("The body does not exist");
        std::vector<gp_Trsf> ts;
        if (f.type == "mirror") {
            gp_Ax2 a = (num(p, "plane_sketch") ? plane("plane_sketch") : basePlane(text(p, "plane", "YZ"))).Ax2();
            if (p.contains("plane_sig")) {   // The plane follows a flat face.
                const int b = bodyOf("plane_body"), i = faceOf(s.bodies.at(b), p, "plane_sig", s.now, b, s.moves); if (!i) bad("The face of the mirror is lost");
                const FaceInfo q = faceInfo(s.bodies.at(b), i); if (!q.planar) bad("Select a flat face"); a = gp_Ax2(gp_Pnt(q.origin.x, q.origin.y, q.origin.z), gp_Dir(q.normal.x, q.normal.y, q.normal.z));
                if (p.contains("plane_sig2")) a.Translate(toMiddle(s.bodies, p, "plane_sig2", "plane_body2", s.now, s.moves, gp_Ax3(a)));
            }
            gp_Trsf t; t.SetMirror(a); ts.push_back(t);
        } else if (f.type == "point_pattern") {   // One copy at each point. The first shape is at the point "base".
            const Sketch& k = sk("sketch"); const gp_Ax3& a = plane("sketch"); auto* from = k.geo(num(p, "base")); if (!from || !givesPoint(*from)) bad("The point of the first shape is lost");
            std::vector<V2> at{from->at(Center)};
            for (auto& g : k.geos) if (givesPoint(g)) {
                const V2 q = g.at(Center); if (std::any_of(at.begin(), at.end(), [&](V2 o) { return std::hypot(o.x - q.x, o.y - q.y) < 1e-6; })) continue;   // For example a point at the center of a circle
                at.push_back(q); gp_Trsf t; t.SetTranslation(gp_Vec(a.XDirection()) * (q.x - at[0].x) + gp_Vec(a.YDirection()) * (q.y - at[0].y)); ts.push_back(t);
            }
            if (ts.empty()) bad("The sketch must have two points or more"); if (ts.size() >= 500) bad("The sketch must have 500 points or less");
        } else {
            std::string ax = text(p, "axis", f.type == "polar" ? "Z" : "X");
            gp_Ax1 line(gp_Pnt(0, 0, 0), ax == "Y" ? gp_Dir(0, 1, 0) : ax == "Z" ? gp_Dir(0, 0, 1) : gp_Dir(1, 0, 0));
            if (p.contains("axis_sig")) {   // The axis follows an edge or a round face.
                const int b = bodyOf("axis_body"); const bool face = flag(p, "axis_is_face");
                const Vec3 old = movedSig(sig(refs(p, "axis_sig")), refMove(p, "axis_sig", b, s.moves)).dir;
                const int i = faceOf(s.bodies.at(b), p, "axis_sig", s.now, b, s.moves, face); if (!i) bad(face ? "The face of the axis is lost" : "The edge of the axis is lost");
                if (!axisOf(s.bodies.at(b), face ? Item{i, 0} : Item{0, i}, line)) bad("Select a straight edge, a round edge or a round face");
                if (gp_Vec(old.x, old.y, old.z).Dot(gp_Vec(line.Direction())) < 0) line.Reverse();   // The copies stay on the same side.
            }
            const gp_Dir dir = line.Direction();
            double cv = value(p, "count", vars);
            if (cv < 2 || cv > 500) bad("The count must be from 2 to 500");
            int n = (int)std::lround(cv);
            if (f.type == "path_pattern") {
                TopoDS_Compound from; BRep_Builder k; k.MakeCompound(from); for (auto& m : tools) for (auto& q : m.shapes) k.Add(from, q);
                double step = p.contains("step") ? value(p, "step", vars) : 0; if (p.contains("step") && !(step > 1e-6)) bad("The step must be more than zero");
                const TopoDS_Shape* tube = pipeOf(); const bool edges = p.contains("path_sigs") || tube; const gp_Dir up = edges ? gp_Dir(0, 0, 1) : gp_Dir(plane("path").Direction());
                ts = alongPath(tube ? *tube : edges ? pathOf(p, s) : sketchWire(sk("path"), plane("path")), edges ? nullptr : &up, from, n, step, !flag(p, "keep_direction"), flag(p, "reversed"));
            }
            double total = f.type == "polar" ? value(p, "angle", vars, "360") : 0, step = f.type == "linear" ? value(p, "step", vars) : 0;
            double da = total / (std::fabs(std::fabs(total) - 360) < 1e-9 ? n : n - 1) * kPi / 180;
            if (f.type != "path_pattern") for (int i = 1; i < n; ++i) { gp_Trsf t; if (f.type == "polar") t.SetRotation(line, da * i); else t.SetTranslation(gp_Vec(dir) * (step * i)); ts.push_back(t); }
        }
        std::vector<Tool> made; const bool separate = text(p, "op") == "new"; TopoDS_Shape one;
        for (auto& k : tools) {
            TopoDS_Compound c; BRep_Builder bb; bb.MakeCompound(c); Tool out{{}, k.op, k.body};
            for (auto& t : ts) for (auto& q : k.shapes) { TopoDS_Shape m = BRepBuilderAPI_Transform(q, t, true).Shape(); bb.Add(c, m); out.shapes.push_back(m); }
            if (separate) {
                if (k.op == '+' && out.shapes.size() == 1 && one.IsNull()) one = out.shapes[0];
                else if (k.op == '+') {   // Copies that touch become one solid. Other copies stay separate pieces of this body.
                    TopoDS_Compound rest; bb.MakeCompound(rest); const bool first = one.IsNull(); if (first) one = out.shapes[0];
                    for (size_t i = first; i < out.shapes.size(); ++i) bb.Add(rest, out.shapes[i]);
                    one = boolean(one, rest, '+');
                } else if (one.IsNull()) bad("A new solid needs a feature that adds material"); else one = boolean(one, c, k.op);
            } else { combine(c, k.op, k.body); made.push_back(out); }
        }
        if (separate) { s.bodies[f.id] = one; s.tools[f.id] = {{one}, '+', f.id, {}}; return; }
        Tool all = made.front(); all.more.assign(made.begin() + 1, made.end()); s.tools[f.id] = all;
        return;
    }
    // Solid features
    TopoDS_Shape t; char op = f.type == "pocket" || f.type == "groove" || f.type == "hole" ? '-' : '+';
    std::string o = text(p, "op"); bool fresh = false;
    if (o == "new") fresh = true; else if (o == "cut") op = '-'; else if (o == "intersect") op = '&'; else if (o == "add") op = '+';
    if (f.type == "rib") { op = '+'; fresh = false; if (s.bodies.empty()) bad("A rib needs a solid"); }
    if (f.type == "fill") { op = !flag(p, "through") && value(p, "depth", vars) < 0 ? '+' : '-'; fresh = false; if (s.bodies.empty()) bad("There is no body to cut"); }   // A negative depth makes raised shapes.
    const bool replaces = o == "replace";   // A mesh that takes the place of a solid. checkFeature() permits this only for a mesh.
    if (replaces && s.bodies.empty()) bad("The solid that the mesh replaces is not there");
    if (s.bodies.empty()) { if (op == '+') fresh = true; else bad("There is no body to cut"); }
    // Without "body", the core selects the solid: first the solid of the sketch face, then the solid that the shape touches.
    bool find = false; int body = fresh ? f.id : 0;
    if (!fresh && flag(p, "auto_body")) {
        if (auto* k = d.find(num(p, "sketch"))) for (auto* q : {"face_body", "edge_body", "corner_body", "across_body"}) if (!body && s.bodies.count(num(k->p, q))) body = num(k->p, q);
        if (!body && s.bodies.size() == 1) body = lastBody();
        find = !body;
    } else if (!fresh) body = bodyOf("body");
    auto across = [&](const gp_Pnt& o) {   // A length that goes through the solid, or through all solids that are possible
        double r = 0;
        for (auto& [id, b] : s.bodies) if (find || id == body) { Vec3 lo, hi; bounds(b, lo, hi); r = std::max(r, 2 * diagonal(b) + 1 + o.Distance(gp_Pnt((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, (lo.z + hi.z) / 2))); }
        return r;
    };
    if (f.type == "pad" || f.type == "pocket") {
        const gp_Ax3& a = plane("sketch"); TopoDS_Shape face = profileOf(p, sk("sketch"), a, vars, &s.now); double from = 0, to;
        const double lean = p.contains("taper") ? value(p, "taper", vars) : 0; if (std::fabs(lean) > 80) bad("The angle of the sides must be from -80 to 80 degrees");
        // With inclined sides, a shape that goes through all stops directly after the solid. If not, its sides can touch.
        auto all = [&](double back) { if (lean == 0) return across(a.Location()); double r = 0; for (auto& [id, b] : s.bodies) if (find || id == body) r = std::max(r, reachOf(b, a, back)); if (r < 1e-6) bad("There is no solid on this side of the sketch"); return r; };
        auto make = [&](double from, double to) { return lean == 0 ? extrude(face, a.Direction(), from, to) : taper(face, a, from, to, lean); };
        const bool cut = f.type == "pocket", second = p.contains("length2") || flag(p, "through2") || p.contains("to_sig2");
        // The end at a face gives its solid. The other ends give only their distance along the normal of the sketch.
        auto atFace = [&](const char* body, const char* key, const char* gap, double& h) {
            const int end = bodyOf(body); const TopoDS_Shape& b = s.bodies.at(end); int i = faceOf(b, p, key, s.now, end, s.moves);
            if (!i) bad("The face at the end was not found");
            return extrudeTo(face, a.Direction(), faceInfo(b, i), p.contains(gap) ? value(p, gap, vars) : 0, &h, lean);
        };
        TopoDS_Shape one;
        if (p.contains("to_sig")) one = atFace("to_body", "to_sig", "gap", to);
        else {
            to = flag(p, "through") ? flag(p, "symmetric") ? std::max(all(1), all(-1)) : all(flag(p, "reversed") != cut ? -1 : 1) : value(p, "length", vars);
            if (flag(p, "symmetric")) { from = -to / 2; to = to / 2; if (flag(p, "through")) { from *= 2; to *= 2; } }
            else if (flag(p, "reversed") != cut) to = -to;
        }
        if (second) {
            const double back = p.contains("to_sig") ? (to > 0 ? -1 : 1) : flag(p, "reversed") != cut ? 1 : -1;
            TopoDS_Shape two;
            if (p.contains("to_sig2")) { two = atFace("to_body2", "to_sig2", "gap2", from); if (from * back < 0) bad("The two ends must be on different sides of the sketch"); }
            else from = back * (flag(p, "through2") ? all(back) : value(p, "length2", vars));
            if ((from - to) * back < 1e-6) bad("The two lengths together must be more than zero");
            if (one.IsNull() && two.IsNull()) t = make(from, to);
            else {   // A face can be inclined. Then each direction has its own solid.
                if (one.IsNull() && to * back > -1e-6) bad("The length must be more than zero");
                if (two.IsNull() && from * back < -1e-6) bad("The length must be more than zero");
                if (one.IsNull()) one = make(0, to);
                if (two.IsNull() && std::fabs(from) > 1e-6) two = make(0, from);
                t = two.IsNull() ? one : boolean(one, two, '+');
            }
        } else t = one.IsNull() ? make(from, to) : one;
    } else if (f.type == "rib") {
        auto make = [&](int b) { return rib(s.bodies.at(b), sk("sketch"), plane("sketch"), value(p, "thickness", vars), thinSide(p), flag(p, "reversed")); };
        if (body) t = make(body);
        else {   // Only one solid can have the rib.
            std::string why; int n = 0; for (auto& [id, b] : s.bodies) try { TopoDS_Shape q = make(id); if (id == kept || !n) { t = q; body = id; } n = id == kept ? -1000 : n + 1; } catch (const KernelError& e) { why = e.text; }
            if (!n) bad(why); if (n > 1) bad("The shape touches more than one solid. Select the solid"); find = false;
        }
    } else if (f.type == "hole") {   // One hole at each point of the sketch. Circles give their center.
        const Sketch& k = sk("sketch"); std::vector<V2> at;
        for (auto& g : k.geos) if (givesPoint(g)) at.push_back(g.at(Center));
        const gp_Ax3& a = plane("sketch"); const bool through = flag(p, "through"); const double L = through ? across(a.Location()) : p.contains("length") ? value(p, "length", vars) : insertDepth(p);
        HoleSize h = p.contains("screw") ? screwHole(p) : HoleSize{value(p, "diameter", vars), p.contains("head_diameter") ? value(p, "head_diameter", vars) : 0, p.contains("head_depth") ? value(p, "head_depth", vars) : 0, flag(p, "countersink")};
        if (p.contains("insert_diameter")) h.d = value(p, "insert_diameter", vars);
        NutPocket nut;
        if (p.contains("nut")) {
            const Screw* q = p.contains("screw") ? &screwOf(p) : nullptr; auto size = [&](const char* k, double def) { return p.contains(k) ? value(p, k, vars) : def; };
            nut.width = size("nut_width", q ? q->nut : 0) + 2 * size("nut_gap", 0.2); nut.depth = size("nut_depth", q ? q->nutHeight : 0); nut.angle = size("nut_angle", 0); nut.slot = size("nut_slot", 0);
            const double off = size("nut_offset", 0); if (off < 0) bad("The distance of the nut must not be negative"); const bool first = text(p, "nut") == "start"; nut.outside = !first && through && off < 1e-6;
            for (V2 c : at) {
                double end = L;
                if (!first && through) {   // The hole is longer than the solid. The nut goes where the hole leaves the solid.
                    end = -1; const gp_Pnt o(a.Location().XYZ() + a.XDirection().XYZ() * c.x + a.YDirection().XYZ() * c.y);
                    for (auto& [id, b] : s.bodies) if (find || id == body) end = std::max(end, exitOf(b, o, a.Direction().Reversed()));
                    if (end < 0) bad("The hole does not touch the solid");
                }
                nut.start.push_back(first ? off : end - off - nut.depth);
            }
        }
        t = holes(at, a, h.d, L, h.head, h.depth, h.cone, p.contains("nut") ? &nut : nullptr);
    } else if (f.type == "revolve" || f.type == "groove" || f.type == "helix") {
        const gp_Ax3& a = plane("sketch"); const Sketch& k = sk("sketch"); int ax = p.contains("axis") && p["axis"].is_object() ? num(p["axis"], "geo") : num(p, "axis", kAxisY);
        V2 q{0, 0}, r{1, 0}; if (ax == kAxisY) r = {0, 1};
        else if (ax != kAxisX) { auto* g = k.geo(ax); if (!g || g->type != Geo::Line) bad("Select a line for the axis"); q = g->at(Start); r = {g->v[2] - g->v[0], g->v[3] - g->v[1]}; }
        gp_XYZ X = a.XDirection().XYZ(), Y = a.YDirection().XYZ();
        gp_Ax1 axis(gp_Pnt(a.Location().XYZ() + X * q.x + Y * q.y), gp_Dir(X * r.x + Y * r.y));
        if (f.type == "helix") {
            if (flag(p, "reversed")) axis.Reverse();
            const double pitch = value(p, "pitch", vars), turns = p.contains("turns") ? value(p, "turns", vars) : value(p, "height", vars) / (pitch > 1e-3 ? pitch : 1);
            t = helixSweep(profileOf(p, k, a, vars, &s.now), axis, pitch, turns, flag(p, "left"));
        } else t = revolve(profileOf(p, k, a, vars, &s.now), axis, value(p, "angle", vars, "360") * (flag(p, "reversed") ? -1 : 1), p.contains("angle2") ? value(p, "angle2", vars) : 0);
    } else if (f.type == "sweep") {
        const TopoDS_Shape* tube = pipeOf(); const bool edges = p.contains("path_sigs"); if (!edges && num(p, "sketch") == num(p, "path")) bad("The shape and the path must be two different sketches");   // If not, the calculation can need a very long time.
        t = sweep(profileOf(p, sk("sketch"), plane("sketch"), vars, &s.now), tube ? *tube : edges ? pathOf(p, s) : sketchWire(sk("path"), plane("path")), sweepStyle(p, vars));
    }
    else if (f.type == "pipe") {
        line = wayLine(p, vars, wayPoints(p, vars, s.bodies, s.moves, s.now));
        t = num(p, "sketch") ? pipeShape(line, sketchFace(sk("sketch"), plane("sketch")), plane("sketch")) : pipe(line, value(p, "diameter", vars), value(p, "wall", vars, "0"));
    }
    else if (f.type == "fill") {
        TopoDS_Shape area; gp_Ax3 a;
        if (p.contains("face_sigs")) {
            std::vector<EdgeSig> e = refSigs(p, "face_sigs", body, s.moves); if (!findItems(s.bodies.at(body), e, true)) bad("A face was not found. Select the faces again");
            a = fillPlane(s.bodies.at(body), e[0].index); area = subFace(s.bodies.at(body), e[0].index); s.now["face_sigs"] = json::array({sig(e[0])});
        } else { a = plane("sketch"); area = profileOf(p, sk("sketch"), a, vars, &s.now); }
        int n = 0; const TopoDS_Shape shapes = fillFace(area, a, fillOf(p, vars), &n); s.now["shapes"] = n;
        const double L = flag(p, "through") ? across(a.Location()) : value(p, "depth", vars); if (std::fabs(L) < 1e-3) bad("The depth must not be zero");
        t = extrude(shapes, flag(p, "reversed") ? a.Direction() : a.Direction().Reversed(), 0, L);
    }
    else if (f.type == "loft") {
        std::vector<Section> all; std::set<int> seen;
        for (int i : sectionsOf(p)) {
            auto k = solved.find(i); auto a = planes.find(i); if (k == solved.end() || a == planes.end()) bad("The sketch does not exist"); Section q; q.name = d.find(i)->name;
            if (!seen.insert(i).second) bad("A loft can use each sketch only one time");
            if (const Geometry* g = onlyPoint(*k->second)) { const V2 c = g->at(Center); q.at = gp_Pnt(a->second.Location().XYZ() + a->second.XDirection().XYZ() * c.x + a->second.YDirection().XYZ() * c.y); } else q.face = sketchFace(*k->second, a->second);
            all.push_back(q);
        }
        t = loft(all, flag(p, "smooth"), flag(p, "closed"));
    }
    else {
        gp_Ax3 a = basePlane(text(p, "plane", "XY"));
        a.Translate(position(p, vars));
        if (flag(p, "down") && (f.type == "box" || f.type == "cylinder" || f.type == "cone" || f.type == "gear" || f.type == "bolt" || f.type == "nut")) a = gp_Ax3(a.Location(), a.Direction().Reversed(), a.XDirection());
        if (f.type == "box") t = makeBox(a, value(p, "x", vars), value(p, "y", vars), value(p, "z", vars));
        else if (f.type == "cylinder") t = makeCylinder(a, value(p, "radius", vars), value(p, "height", vars));
        else if (f.type == "gear") t = makeGear(a, gearOf(p, vars));
        else if (f.type == "bolt") t = makeBolt(a, boltOf(f, vars));
        else if (f.type == "nut") t = makeNut(a, boltOf(f, vars));
        else if (f.type == "sphere") t = makeSphere(a, value(p, "radius", vars));
        else if (f.type == "cone") t = makeCone(a, value(p, "radius", vars), value(p, "radius2", vars), value(p, "height", vars));
        else if (f.type == "torus") t = makeTorus(a, value(p, "radius", vars), value(p, "radius2", vars));
        else if (f.type == "mesh") { if (!f.cage) bad("The mesh has no data"); t = cageSolid(*f.cage, num(p, "smooth")); }
        else if (f.type == "import") {
            if (!f.solid && !f.part) bad("The import has no solid");
            const double k = kPi / 180; t = placed(f.part ? f.part->shape(setOf(p, vars)) : f.solid->shape(), value(p, "scale", vars, "1"), value(p, "rx", vars, "0") * k, value(p, "ry", vars, "0") * k, value(p, "rz", vars, "0") * k, a.Location());
        }
        else bad("Unknown feature: " + f.type);
    }
    if (find) {
        std::vector<int> hit; for (auto& [id, b] : s.bodies) if (op == '+' ? touches(b, t) : overlaps(b, t)) hit.push_back(id);
        if (hit.size() == 1) body = hit[0];
        else if (std::count(hit.begin(), hit.end(), kept)) body = kept;
        else if (!hit.empty()) bad("The shape touches more than one solid. Select the solid");
        else if (op == '+') body = lastBody();
        else bad("The shape does not touch a solid");
    }
    if (!fresh && flag(p, "auto_body")) s.now["body"] = body;
    if (fresh || replaces) s.bodies[body] = t;
    else {
        TopoDS_Shape old = s.bodies.at(body); combine(t, op, body);
        if (op == '-' && !removes(old, s.bodies.at(body)) && !overlaps(old, t)) bad("The cut removes no material. Change the direction or the solid");
    }
    s.tools[f.id] = {{t}, op, body, {}, line};
}
std::map<int, TopoDS_Shape> Evaluator::redo(const Document& d, const Feature& f, const std::map<std::string, double>& vars, const std::map<int, TopoDS_Shape>& before, const std::map<int, gp_Ax3>& planes, const Moves& moves) {
    std::map<int, std::shared_ptr<const Sketch>> solved; for (auto& q : d.features) if (q.sketch) solved[q.id] = q.sketch;
    Step s; s.bodies = before; s.moves = moves; Evaluator().apply(d, f, vars, s, planes, solved); return s.bodies;
}
static const Feature* ownerOf(const Document& d, const std::string& n) {   // The sketch that has a reference dimension with this name
    for (auto& f : d.features) if (f.sketch) for (auto& k : f.sketch->cons) if (k.name == n && !n.empty()) return &f;
    return nullptr;
}
static std::string explained(const Document& d, const std::string& error) {
    const std::string unknown = "Unknown variable: "; const size_t i = error.find(unknown); if (i == std::string::npos) return error;
    const std::string n = error.substr(i + unknown.size()); const Feature* f = ownerOf(d, n);
    return f ? "The size " + n + " is a result of " + f->name + ". Only later sketches and features can use it" : error;
}
Result Evaluator::run(const Document& d, const std::atomic<uint64_t>* newest, uint64_t mine, int view) {
    auto t0 = std::chrono::steady_clock::now();
    Result r; r.serial = mine;
    std::map<std::string, double> vars; std::string err; evalVariables(d.vars, vars, err);
    std::map<int, std::shared_ptr<const Sketch>> solved;
    std::map<int, gp_Ax3> planes;
    std::map<int, std::string> sketchKeys;
    auto oldSteps = std::move(steps_); steps_.clear();
    bool same = true; size_t n = 0; Step cur;
    auto resolved = [&](const Feature& f) -> json {   // The key has the calculated values. A changed variable thus changes the key.
        json k = f.p; k.erase("now"); k["#"] = {f.type, f.id, f.suppressed, f.solid ? f.solid->id : f.cage ? f.cage->id : 0}; if (f.part) k["#part"] = f.part->id;
        eachExpr(f.type, k, [&](json& x, const std::string&) { double v; std::string er, t = text(json{{"x", x}}, "x"); x = evalExpr(t, vars, v, er) ? json(v) : json(er); });
        return k;
    };
    auto sketchKey = [&](const Sketch& s) { json g = sketchJson(s)["geos"]; return g.dump(); };
    const size_t visible = d.visible();
    Stop* const outer = stopNow();   // An inserted part: the rules of its feature in the open part
    const auto newer = [&] { return (newest && newest->load() != mine) || (outer && outer->ask()); };
    for (auto& f : d.features) {
        if (newer()) break;                                // A newer document is ready.
        if (r.steps.size() == visible) break;              // The marker is here.
        std::string key, stepErr; json now = json::object();
        try { key = resolved(f).dump(); } catch (const std::exception&) { key = "?" + std::to_string(f.id); stepErr = "The feature data is not correct"; }
        if (f.type == "sketch" && !f.suppressed) {
            solved[f.id] = f.sketch;
            if (const Feature* q = f.p.contains("follows") ? d.find(num(f.p, "follows")) : nullptr) if (auto k = solved.find(q->id); k != solved.end() && k->second != q->sketch) solved[f.id] = std::make_shared<Sketch>(freeCopy(*k->second));   // The first sketch changed in this run.
            try { planes[f.id] = sketchPlane(d, f, vars, planes, cur.bodies, now, cur.moves, &solved); } catch (const KernelError& e) { stepErr = e.text; } catch (...) { stepErr = "The sketch plane is not correct"; }
            bool ext = false; for (auto& g : f.sketch->geos) ext |= g.extBody != 0;
            if (ext && planes.count(f.id)) {   // Projected edges follow the body. "cur" is the state before this sketch.
                Sketch t = *f.sketch; bool change = false; std::vector<EdgeMove> moves;
                try {
                    // The movement of the solid after the last calculation. Without "t", a new sketch has the solid as it is now.
                    auto since = [&](int body) { return f.p.contains("now") && f.p["now"].contains("t") ? movedSince(f.p, body, cur.moves) : gp_Trsf(); };
                    std::map<std::pair<int, int>, std::vector<Geometry>> cuts;   // For each body and face: the lines that no copy uses yet
                    for (auto& g : f.sketch->geos) if (g.isSection()) {
                        auto b = cur.bodies.find(g.extBody); const int n = b == cur.bodies.end() ? 0 : findFace(b->second, movedSig(g.ext, since(g.extBody))); if (!n) { stepErr = "The face of a cut line is lost"; continue; }
                        auto [at, first] = cuts.try_emplace({g.extBody, n}); auto& list = at->second; if (first) list = cutFace(b->second, n, planes[f.id]);
                        // A face can have more than one line. Each copy keeps the nearest one. The two parts of a trimmed line use the same one.
                        const Geometry* best = nullptr; for (auto& k : list) if (farFrom(k, g) < 1e299 && (!best || farFrom(k, g) < farFrom(*best, g))) best = &k;
                        if (!best) { stepErr = "The sketch plane does not cut a face in the same way as before. Delete the cut line and copy it again"; continue; }
                        Geometry k = *best; alignTo(k, g); if (!g.cut) list.erase(list.begin() + (best - list.data())); moves.push_back({g.id, k, faceSig(b->second, n)});
                    }
                    for (auto& g : f.sketch->geos) if (g.extBody && !g.isSection()) {
                        auto b = cur.bodies.find(g.extBody); if (g.isCorner()) { Corner c = movedCorner(g.corner, since(g.extBody)); if (b == cur.bodies.end() || !findCorner(b->second, c)) { stepErr = "A copied corner is lost"; continue; } moves.push_back({g.id, projectCorner(c, planes[f.id]), {}}); continue; }
                        int e = b == cur.bodies.end() ? 0 : findEdge(b->second, movedSig(g.ext, since(g.extBody))); if (!e) { stepErr = "A projected edge is lost"; continue; }
                        moves.push_back({g.id, projectEdge(b->second, e, planes[f.id]), edgeSig(b->second, e)});
                    }
                    { Sketch q = t; for (auto& m : moves) change |= q.updateExternal(m.id, m.now, m.sig); }
                    if (change) { SolveResult q = t.solve(vars, nullptr, {}, nullptr, &moves); if (q.ok) { for (auto& m : moves) t.updateExternal(m.id, m.now, m.sig);   // The solver has a small error. Without this, the next calculation finds a movement again.
                        solved[f.id] = std::make_shared<Sketch>(t); r.moved[f.id] = {f.sketch, solved[f.id]}; } else stepErr = "The sketch cannot follow the projected edge"; }
                } catch (const KernelError&) { stepErr = "A projected edge is lost"; }
            }
            if (auto& now = *solved[f.id]; stepErr.empty() && !f.p.contains("follows")) {   // A named size of an earlier sketch possibly changed in this run.
                bool other = false; double x; std::string e; for (auto& c : now.cons) other |= !c.expr.empty() && evalExpr(c.expr, vars, x, e) && std::fabs(x - c.value) > 1e-9;
                if (other) { Sketch t = now; if (SolveResult q = t.solve(vars); q.ok) { solved[f.id] = std::make_shared<Sketch>(t); r.moved[f.id] = {f.sketch, solved[f.id]}; } else stepErr = q.error; }
            }
            for (auto& c : solved[f.id]->cons) if (!c.name.empty()) vars[c.name] = c.value;
            { auto& k = keys_[f.id]; if (k.first != solved[f.id]) k = {solved[f.id], sketchKey(*solved[f.id])}; key += k.second; }   // The pointer of a sketch is its version.
            if (planes.count(f.id)) { auto& a = planes[f.id]; key += jv(a.Location().XYZ()).dump() + jv(a.Direction().XYZ()).dump() + jv(a.XDirection().XYZ()).dump(); }
        }
        if (!stepErr.empty()) key += "!" + stepErr;   // A step from the cache must have the same error.
        std::map<int, std::string> sketchDeps;
        for (auto* field : {"sketch", "sketch2", "path", "plane_sketch"})
            if (int id = num(f.p, field)) sketchDeps[id] = sketchKeys[id];
        if (f.p.contains("more")) for (int id : ints(f.p, "more")) sketchDeps[id] = sketchKeys[id];
        if (f.type == "sketch") sketchKeys[f.id] = json::array({key, stepErr, now, planes.count(f.id)}).dump();
        bool reused = false;
        if (same && n < oldSteps.size() && oldSteps[n].key == key) { cur = oldSteps[n]; reused = true; }
        else if (n > 0 && n < oldSteps.size() && oldSteps[n].key == key && !f.suppressed &&
                 stepErr.empty() && oldSteps[n].error.empty() && oldSteps[n].inputNow == f.p.value("now", json()) &&
                 oldSteps[n].sketchDeps == sketchDeps) {
            // Only reuse operations whose complete body inputs and outputs are known.
            // Automatic body selection and patterns can read other state.
            const auto& before = oldSteps[n - 1].bodies;
            auto sameBody = [&](int id) {
                auto a = before.find(id); auto b = cur.bodies.find(id);
                return id && a != before.end() && b != cur.bodies.end() && a->second.IsEqual(b->second);
            };
            auto selected = [&](const std::map<int, TopoDS_Shape>& bodies) {
                int id = num(f.p, "body");
                if (!id && f.p.contains("now")) id = num(f.p["now"], "body");
                return id ? id : bodies.empty() ? 0 : bodies.rbegin()->first;
            };
            const int body = selected(cur.bodies), body2 = num(f.p, "body2");
            const bool solidType = kSolid.count(f.type);
            const bool fresh = solidType && text(f.p, "op") == "new" &&
                (!cur.bodies.empty() || (f.type != "pocket" && f.type != "groove" && f.type != "hole"));
            bool toBody = true;
            for (auto [face, on] : {std::pair{"to_sig", "to_body"}, std::pair{"to_sig2", "to_body2"}}) if (f.p.contains(face)) {
                auto selectedTo = [&, on = on](const std::map<int, TopoDS_Shape>& bodies) {
                    int id = num(f.p, on); return id ? id : bodies.empty() ? 0 : bodies.rbegin()->first;
                };
                int id = selectedTo(cur.bodies); toBody = toBody && id == selectedTo(before) && sameBody(id);
            }
            if (f.p.contains("path_sigs")) toBody = toBody && sameBody(num(f.p, "path_body"));
            if (const Feature* q = d.find(num(f.p, "path")); q && q->type == "pipe") toBody = false;   // The path is not one of the solids.
            if (f.p.contains("way")) for (auto& x : f.p["way"]) if (const int i = num(x, "body")) toBody = toBody && sameBody(i);
            const bool solid = solidType && !fresh && !flag(f.p, "auto_body") && body == selected(before) && sameBody(body);
            const bool unary = (f.type == "fillet" || f.type == "chamfer" || f.type == "shell" || f.type == "draft" || f.type == "thread" || f.type == "remove_faces" || f.type == "move_faces") && body == selected(before) && sameBody(body);
            const bool binary = f.type == "boolean" && body == selected(before) && body != body2 && sameBody(body) && sameBody(body2);
            if (((fresh || solid) && toBody) || unary || binary) {
                const int out = fresh ? f.id : body;
                auto result = oldSteps[n].bodies.find(out);
                if (result != oldSteps[n].bodies.end()) {
                    // Copy only this feature's effects, not the old unrelated bodies or tools.
                    cur.bodies[out] = result->second;
                    if (binary && !flag(f.p, "keep")) cur.bodies.erase(body2);
                    if (solidType || f.type == "thread") cur.tools[f.id] = oldSteps[n].tools.at(f.id);
                    cur.key = key; cur.error = oldSteps[n].error; cur.now = oldSteps[n].now; cur.inputNow = oldSteps[n].inputNow; cur.sketchDeps = sketchDeps;
                    reused = true;
                }
            }
        }
        if (reused) ++r.cached;
        else {
            same = false; cur.key = key; cur.error = stepErr; cur.now = now; cur.inputNow = f.p.value("now", json()); cur.sketchDeps = sketchDeps;
            if (!f.suppressed && stepErr.empty()) {
                Step before = cur; Stop stop(newer, limits); StopScope scope(stop);
                try { apply(d, f, vars, cur, planes, solved); }
                catch (const KernelError& e) { auto cuts = std::move(cur.cuts); cur = before; cur.error = e.text; if (f.type == "lid") cur.cuts = std::move(cuts); }
                catch (const std::exception&) { cur = before; cur.error = "The feature data is not correct"; }
                catch (...) { cur = before; cur.error = "The feature did not work"; }
                if (stop.why() != Stop::No) freeMemory();
                // After a stop, the result can look correct and have an error. Thus do not use it.
                if (stop.why() == Stop::Newer) break;
                if (stop.why() != Stop::No) { cur = before; cur.error = stop.why() == Stop::Time ? "This feature needs too much time. Use a simpler shape" : "This feature needs too much memory. Use a simpler shape"; }
            }
        }
        if (gp_Trsf t; cur.error.empty() && !f.suppressed && f.id != 0 && cur.bodies.count(f.id) && homeMove(d, f.id, planes, t)) cur.moves[f.id] = t;
        steps_.push_back(cur);
        if (!cur.error.empty()) {   // If the cause is an earlier feature, tell its name.
            std::string e = cur.error; std::vector<int> uses = usesOf(f.p); if (f.p.contains("now")) uses.push_back(num(f.p["now"], "body"));
            for (int i : uses) if (auto* q = d.find(i)) { if (q->suppressed) { e = f.name + " needs " + q->name + ", but " + q->name + " is hidden. Show " + q->name + " again, or undo"; break; } if (r.errors.count(i)) { e = f.name + " needs " + q->name + ", but " + q->name + " has an error. Correct " + q->name + " first"; break; } }
            r.errors[f.id] = explained(d, e);
        }
        else {
            json k = cur.now; if (!cur.moves.empty() && (f.sketch || !k.empty())) for (auto& [b, t] : cur.moves) k["t"][std::to_string(b)] = trsfJson(t);
            if (!k.empty()) r.now[f.id] = k;
        }
        if (f.type == "scale" && cur.now.contains("stretch")) { auto& q = r.stretched[f.id]; for (size_t i = 0; i < 6; ++i) q[i] = cur.now["stretch"][i]; }
        if ((f.type == "split" || (f.type == "lid" && f.p.contains("distance"))) && cur.error.empty() && cur.bodies.count(f.id)) { const int b = num(f.p, "body"); r.partOf[f.id] = b ? b : num(cur.now, "body"); }
        r.cuts = cur.cuts; r.steps.push_back({f.id, cur.bodies}); r.moves.push_back(cur.moves);
        ++n;
    }
    // The steps after the marker stay correct if no step before them changed. The same is true if a newer document stopped this run.
    if (same && (visible < d.features.size() || newer()))
        steps_.insert(steps_.end(), oldSteps.begin() + std::min(n, oldSteps.size()), oldSteps.end());
    if (!newest || newest->load() == mine) std::erase_if(keys_, [&](auto& k) { return !solved.count(k.first); });   // Deleted sketches.
    r.planes = planes;
    std::map<int, std::pair<TopoDS_Shape, std::shared_ptr<const Mesh>>> keep;
    r.shown = r.steps.size();
    if (view > 0) for (size_t i = 0; i < r.steps.size(); ++i) if (r.steps[i].first == view) r.shown = i;
    static const std::map<int, TopoDS_Shape> none;
    for (auto& [id, s] : r.shown ? r.steps[r.shown - 1].second : none) {
        if (view < 0) { r.bodies[id] = {s, nullptr}; continue; }   // An inserted part needs no triangles.
        if (newest && newest->load() != mine) break;
        auto it = meshes_.find(id);
        std::shared_ptr<const Mesh> m;
        if (it != meshes_.end() && it->second.first.IsSame(s)) m = it->second.second;
        else {
            Stop stop(newer, {1e9, 1e9}); StopScope scope(stop);
            try { m = std::make_shared<Mesh>(tessellate(s, displayAccuracy(diagonal(s)))); }
            catch (const KernelError& e) { r.errors[id] = e.text; m = std::make_shared<Mesh>(); }
            if (stop.why() != Stop::No) break;   // The mesh is not complete, or it is empty. The next run must not use it.
        }
        keep[id] = {s, m}; r.bodies[id] = {s, m};
    }
    if (newest && newest->load() != mine) keep.insert(meshes_.begin(), meshes_.end());   // A newer document stopped this run. The next run needs the other meshes.
    meshes_ = std::move(keep);
    r.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    return r;
}

// The movement of a body in one step. A transform makes no faces, so the search for the feature goes through it.
static gp_Trsf movedAt(const Result& r, size_t n, int body) {
    const gp_Trsf a = n ? moveOf(r.moves[n - 1], body) : gp_Trsf(), b = moveOf(r.moves[n], body); return sameMove(a, b) ? gp_Trsf() : b * a.Inverted();
}
// The id of a body after an earlier step. Before a split, a new solid is a part of the solid that the split divides.
static int partAt(const Result& r, size_t n, int body) { while (!r.steps[n].second.count(body)) { auto p = r.partOf.find(body); if (p == r.partOf.end()) break; body = p->second; } return body; }
// The movement of a body after a feature, until the step that the app shows
static gp_Trsf movedAfter(const Result& r, int feature, int body) {
    for (size_t n = 0; n < r.shown; ++n) if (r.steps[n].first == feature) { const gp_Trsf a = moveOf(r.moves[n], partAt(r, n, body)), b = moveOf(r.moves[r.shown - 1], body); return sameMove(a, b) ? gp_Trsf() : b * a.Inverted(); }
    return {};
}
// The shape before a scale with different factors. An arrow cannot show one distance through such a scale.
static TopoDS_Shape before(const TopoDS_Shape& s, const std::array<double, 6>& k) { return stretch(s, 1 / k[0], 1 / k[1], 1 / k[2], gp_Pnt(k[3], k[4], k[5])); }
static void noStretch(const Result& r, const Document& d, int feature, int body) {
    bool after = false; for (size_t n = 0; n < r.shown; ++n) { const int id = r.steps[n].first; if (id == feature) after = true; else if (after && r.stretched.count(id)) if (auto* f = d.find(id); f && num(f->p, "body") == partAt(r, n, body)) bad(f->name + " has different factors for X, Y and Z. Change the size in the table"); }
}
// Finds the feature that made a face or an edge.
static int madeBy(const Result& r, int body, const Item& i) {
    TopoDS_Shape s = r.bodies.at(body).shape;
    for (size_t n = r.shown; n-- > 0;) {
        auto& [id, now] = r.steps[n]; auto a = now.find(body); if (a == now.end()) return 0;
        if (n == 0) return id;
        if (body == id && r.partOf.count(id)) {   // Before the split, the face was on the full solid.
            body = r.partOf.at(id); auto q = r.steps[n - 1].second.find(body); if (q != r.steps[n - 1].second.end() && hadItem(q->second, s, i)) continue; return id;
        }
        auto& old = r.steps[n - 1].second; auto b = old.find(body);
        if (auto q = r.stretched.find(id); q != r.stretched.end() && b != old.end() && !b->second.IsSame(a->second)) { s = before(s, q->second); continue; }
        if (const gp_Trsf t = movedAt(r, n, body); t.Form() != gp_Identity) { s = movedShape(s, t.Inverted()); continue; }
        if (b != old.end() && (b->second.IsSame(a->second) || hadItem(b->second, s, i))) continue;
        if (b == old.end() || !b->second.IsSame(a->second)) return id;
    }
    return 0;
}

// The same result as madeBy for each face of a body. One search through the history does all faces.
static std::vector<int> facesMadeBy(const Result& r, int body) {
    TopoDS_Shape s = r.bodies.at(body).shape; TopTools_IndexedMapOfShape m; TopExp::MapShapes(s, TopAbs_FACE, m);
    std::vector<int> out(m.Extent(), 0), open(m.Extent()); std::iota(open.begin(), open.end(), 1);
    auto all = [&](int id) { for (int i : open) out[i - 1] = id; open.clear(); };
    for (size_t n = r.steps.size(); n-- > 0 && !open.empty();) {
        auto& [id, now] = r.steps[n]; auto a = now.find(body); if (a == now.end()) break;
        if (n == 0) { all(id); break; }
        const bool part = body == id && r.partOf.count(id); if (part) body = r.partOf.at(id);   // Before the split, the faces were on the full solid.
        auto& old = r.steps[n - 1].second; auto b = old.find(body); if (b == old.end()) { all(id); break; }
        if (auto q = r.stretched.find(id); q != r.stretched.end() && !b->second.IsSame(a->second)) { s = before(s, q->second); continue; }
        if (const gp_Trsf t = movedAt(r, n, body); !part && t.Form() != gp_Identity) { s = movedShape(s, t.Inverted()); continue; }
        if (!part && b->second.IsSame(a->second)) continue;
        const std::vector<bool> had = hadItems(b->second, s, open, true); std::vector<int> rest;
        for (size_t k = 0; k < open.size(); ++k) if (had[k]) rest.push_back(open[k]); else out[open[k] - 1] = id;
        open = std::move(rest);
    }
    return out;
}

// ---------------------------------------------------------------- Session
Session::Session() { worker_ = std::thread([this] { loop(); }); }
Session::~Session() {
    if (writer_.joinable()) { { std::lock_guard<std::mutex> l(writeLock_); writeStop_ = true; } writeCv_.notify_all(); writer_.join(); }   // It completes the last file first.
    { std::lock_guard<std::mutex> l(m_); stop_ = true; ++newest_; } cv_.notify_all(); worker_.join();
}
namespace {
void lowPriority() {   // The other threads use all processors. A low priority keeps the frame rate of the headset.
#ifdef __linux__
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 10);
#endif
}
void writeDocument(const Document& d, const std::string& path) {   // A file that is not complete never replaces the old file.
    const std::string tmp = path + ".tmp";
    { std::ofstream f(tmp, std::ios::binary); f << documentToJson(d).dump(); f.flush(); if (!f) bad("The app cannot write the file"); }
    if (std::rename(tmp.c_str(), path.c_str())) bad("The app cannot write the file");
}
}
void Session::writeLoop() {
    lowPriority(); std::unique_lock<std::mutex> l(writeLock_);
    for (;;) {
        writeCv_.wait(l, [&] { return writeStop_ || writeJob_; });
        if (!writeJob_) return;
        auto job = std::move(*writeJob_); writeJob_.reset(); writing_ = true; l.unlock();
        std::string error; try { writeDocument(job.first, job.second); } catch (const KernelError& e) { error = e.text; } catch (const std::exception&) { error = "The app cannot write the file"; }
        l.lock(); writing_ = false; if (!error.empty()) writeError_ = error;
        writeCv_.notify_all();
    }
}
void Session::writeLater(const std::string& path) {
    std::unique_lock<std::mutex> l(writeLock_);
    writeCv_.wait(l, [&] { return !writeJob_ || writeJob_->second == path; });   // A newer part replaces a part that waits for the same file.
    writeJob_.emplace(doc_, path); if (!writer_.joinable()) writer_ = std::thread([this] { writeLoop(); });
    writeCv_.notify_all();
}
void Session::writeEnd() { std::unique_lock<std::mutex> l(writeLock_); writeCv_.wait(l, [&] { return !writeJob_ && !writing_; }); }
void Session::loop() {
    lowPriority();
    OSD_ThreadPool::DefaultPool();   // OpenCASCADE makes its threads here. They get the priority of this thread.
    Evaluator ev;
    for (;;) {
        std::pair<Document, int> d; uint64_t id;
        {
            std::unique_lock<std::mutex> l(m_);
            cv_.wait(l, [&] { return stop_ || job_; });
            if (stop_) return;
            d = std::move(*job_); job_.reset(); id = newest_;
        }
        ev.limits = limits; auto r = std::make_shared<Result>(ev.run(d.first, &newest_, id, d.second));
        { std::lock_guard<std::mutex> l(m_); if (newest_ == id) result_ = r; }
        done_.notify_all();
    }
}
void Session::absorb() {
    auto r = result(); if (r->serial == absorbed_ || r->serial != newest_) return;
    absorbed_ = r->serial;
    for (auto& [id, m] : r->moved) if (auto* f = doc_.find(id); f && f->sketch == m.first) f->sketch = m.second;
    if (!r->moved.empty()) syncCopies();
    for (auto& [id, n] : r->now) if (auto* f = doc_.find(id)) f->p["now"] = n;
    printFace_.clear();
    for (auto& [k, x] : doc_.solids.items()) if (x.contains("print")) {   // The print side follows the solid.
        const int id = std::stoi(k); auto b = r->bodies.find(id); if (b == r->bodies.end()) continue;
        const gp_Trsf now = r->shown ? moveOf(r->moves[r->shown - 1], id) : gp_Trsf(), old = x["print"].contains("t") ? trsf(x["print"]["t"]) : gp_Trsf();
        std::vector<EdgeSig> e{sig(x["print"]["sig"])}; if (!sameMove(now, old)) e[0] = movedSig(e[0], now * old.Inverted());
        if (!findItems(b->second.shape, e, true) || !faceInfo(b->second.shape, e[0].index).planar) { printFace_[id] = 0; continue; }
        printFace_[id] = e[0].index; x["print"] = {{"sig", sig(e[0])}, {"t", trsfJson(now)}};
    }
    jointAxis_.clear();
    for (auto& x : doc_.joints) {   // The axis follows the solid in the same way.
        const int on = x["on"]; auto b = r->bodies.find(on); if (b == r->bodies.end()) continue;
        const gp_Trsf now = r->shown ? moveOf(r->moves[r->shown - 1], on) : gp_Trsf(), old = trsf(x["t"]); const bool face = x["face"];
        std::vector<EdgeSig> e{sig(x["sig"])}; if (!sameMove(now, old)) e[0] = movedSig(e[0], now * old.Inverted());
        try { if (!findItems(b->second.shape, e, face)) continue; Item i; (face ? i.face : i.edge) = e[0].index; const PlaceItem p = placeItem(b->second.shape, i); jointAxis_[x["id"]] = gp_Ax1(p.at, gp_Dir(p.dir)); } catch (...) { continue; }
        x["sig"] = sig(e[0]); x["t"] = trsfJson(now);
    }
}
// ---------------------------------------------------------------- Inserted parts
static std::atomic<int> partCount{0};
Inserted::Inserted(Document d) : id(++partCount), doc_(std::move(d)) {
    doc_.sculptures.clear(); doc_.pictures.clear(); doc_.scan = json::object(); doc_.solids = json::object(); doc_.plate = json::object(); doc_.joints = json::array();
    for (auto& f : doc_.features) if (f.part) levels_ = std::max(levels_, f.part->levels() + 1);
}
std::shared_ptr<Inserted> Inserted::make(Document d) {
    static std::mutex m; static std::multimap<size_t, std::weak_ptr<Inserted>> all;
    auto p = std::make_shared<Inserted>(std::move(d)); const std::string t = documentToJson(p->doc_).dump(); const size_t h = std::hash<std::string>()(t);
    std::lock_guard<std::mutex> l(m); std::erase_if(all, [](auto& k) { return k.second.expired(); });
    for (auto [i, end] = all.equal_range(h); i != end; ++i) if (auto q = i->second.lock(); q && documentToJson(q->doc_).dump() == t) return q;
    all.emplace(h, p); return p;
}
Document Inserted::with(const std::map<std::string, double>& set) const {
    Document d = doc_; for (auto& v : d.vars) if (auto i = set.find(v.name); i != set.end()) { char b[400]; std::snprintf(b, sizeof b, "%.12f", i->second); v.expr = b; }   // A double has 309 digits or less before the point.
    return d;
}
std::map<std::string, double> Inserted::vars(const std::map<std::string, double>& set) const {
    std::map<std::string, double> v; std::string e; if (!evalVariables(with(set).vars, v, e)) bad(e); return v;
}
TopoDS_Shape Inserted::shape(const std::map<std::string, double>& set) {
    std::lock_guard<std::mutex> l(m_);
    for (auto& k : done_) if (k.first == set) return k.second;
    vars(set); const Document d = with(set); Result r = run_.run(d, nullptr, 0, -1);
    if (Stop* s = stopNow(); s && s->why() != Stop::No) bad("The calculation stopped");
    for (auto& f : d.features) if (auto e = r.errors.find(f.id); e != r.errors.end()) bad("Error in the inserted part, in " + f.name + ": " + e->second);
    std::vector<TopoDS_Shape> v; for (auto& [id, b] : r.bodies) for (TopExp_Explorer e(b.shape, TopAbs_SOLID); e.More(); e.Next()) v.push_back(e.Current());
    if (v.empty()) bad("The saved part has no solid");
    TopoDS_Shape o = v[0]; if (v.size() > 1) { TopoDS_Compound c; BRep_Builder b; b.MakeCompound(c); for (auto& s : v) b.Add(c, s); o = c; }
    done_.push_back({set, o}); if (done_.size() > 8) done_.pop_front(); return o;
}
static std::shared_ptr<Inserted> readPart(const std::string& path) {
    json j = json::parse(readFile(path), nullptr, false); if (j.is_discarded()) bad("The file is damaged");
    std::shared_ptr<Inserted> p; try { p = Inserted::make(documentFromJson(j)); } catch (const KernelError&) { throw; } catch (const std::exception&) { bad("The file is damaged"); }
    if (p->levels() > Inserted::kMostLevels) bad("The saved part has too many parts in parts"); return p;
}
void Session::submit() { { std::lock_guard<std::mutex> l(m_); job_ = {doc_, view_}; ++newest_; changed_ = std::chrono::steady_clock::now(); } cv_.notify_one(); }
std::shared_ptr<const Result> Session::result() { std::lock_guard<std::mutex> l(m_); return result_; }
// Waits only a short time, because the picture of the headset stops during this time.
std::shared_ptr<const Result> Session::waitShort(double seconds) {
    std::unique_lock<std::mutex> l(m_);
    if (!done_.wait_for(l, std::chrono::duration<double>(seconds), [&] { return !job_ && result_->serial == newest_; })) bad("The app calculates the solid. Try again when it is ready");
    return result_;
}
double Session::calculating() {
    std::lock_guard<std::mutex> l(m_); if (!job_ && result_->serial == newest_) return 0;
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - changed_).count();
}
std::shared_ptr<const Result> Session::wait() { std::unique_lock<std::mutex> l(m_); done_.wait(l, [&] { return !job_ && result_->serial == newest_; }); return result_; }
std::map<std::string, double> Session::vars(int before) {
    std::map<std::string, double> v; std::string e; if (!evalVariables(doc_.vars, v, e)) bad(e);
    for (auto& f : doc_.features) { if (f.id == before) break; if (f.sketch && !f.suppressed) for (auto& k : f.sketch->cons) if (!k.name.empty()) v[k.name] = k.value; }
    return v;
}
const Feature* Session::sizeOwner(const std::string& n) const { return ownerOf(doc_, n); }
void Session::resolveSketches() {   // A changed variable can move the geometry of all sketches.
    std::map<std::string, double> v; std::string err; if (!evalVariables(doc_.vars, v, err)) bad(err);
    for (auto& f : doc_.features) if (f.sketch && !f.p.contains("follows")) {
        const struct Names { std::map<std::string, double>& v; const Feature& f; ~Names() { if (!f.suppressed) for (auto& k : f.sketch->cons) if (!k.name.empty()) v[k.name] = k.value; } } names{v, f};   // For the later sketches
        bool other = false; double x; std::string e;   // Without a different value, the geometry stays the same.
        for (auto& c : f.sketch->cons) other |= !c.expr.empty() && (!evalExpr(c.expr, v, x, e) || x != c.value);
        if (!other) continue;
        Sketch s = *f.sketch; SolveResult r = s.solve(v); if (!r.ok) bad(f.name + ": " + r.error);
        f.sketch = std::make_shared<Sketch>(s); keep(f.id, f.sketch, r);
    }
}
const SolveResult& Session::solved(const Feature& f, const std::map<std::string, double>& vars) {
    Solved& q = solve_[f.id];
    if (q.sketch == f.sketch) return q.r;
    for (auto& o : solvedBefore_) if (o.sketch == f.sketch) { std::swap(q, o); if (!o.sketch) o = q; return q.r; }   // After undo or redo.
    Sketch t = *f.sketch; keep(f.id, f.sketch, t.solve(vars));
    return solve_[f.id].r;
}
void Session::keep(int id, std::shared_ptr<const Sketch> s, SolveResult r, bool old) {
    constexpr size_t kOld = 8;
    Solved& q = solve_[id];
    if (old && q.sketch && q.sketch != s) { solvedBefore_.push_back(std::move(q)); if (solvedBefore_.size() > kOld) solvedBefore_.pop_front(); }
    q = {std::move(s), std::move(r)};
}
// The name of an undo step: what the command changed. "was" is the part before the command, and r is its result.
std::string Session::stepName(const std::string& cmd, const json& c, const json& r, const Document& was) const {
    auto str = [&](const char* k) { return c.contains(k) && c[k].is_string() ? c[k].get<std::string>() : std::string(); };
    auto name = [&](const Document& d, int id) { const Feature* f = d.find(id); return f ? f->name : std::string(); };
    static const std::map<std::string, std::string> simple = {{"new", "New part"}, {"load", "Open"}, {"history.marker", "Move the marker"}, {"scan.set", "Scan"}, {"sculpture.delete", "Delete sculpture"}, {"picture.delete", "Delete picture"}, {"picture.fit", "Position of the picture"}, {"solid.show", "Show solids"}, {"joint.delete", "Delete joint"}, {"plate.set", "Print plate"}, {"plate.arrange", "Arrange the print plate"}, {"plate.clear", "Remove the print plate"}, {"import.reload", "Read again"},
        {"sketch.delete", "Delete"}, {"sketch.construction", "Guide line"}, {"sketch.trim", "Trim"}, {"sketch.add_point", "Add a point"}, {"sketch.remove_point", "Remove a point"}, {"sketch.fillet", "Round corner"}, {"sketch.chamfer", "Cut corner"}, {"sketch.mirror", "Mirror"},
        {"sketch.polar", "Round pattern"}, {"sketch.linear", "Line pattern"}, {"sketch.copy", "Copy"}, {"sketch.turn", "Turn"}, {"sketch.extend", "Extend"}, {"sketch.offset", "Offset"}, {"sketch.project", "Model edges"}, {"sketch.drag", "Move"}, {"sketch.unconstrain", "Delete constraint"}, {"sketch.text", "Text"}, {"sketch.release", "Independent copy"}};
    static const std::map<std::string, std::string> shapes = {{"line", "Line"}, {"rect", "Box"}, {"rect_center", "Box"}, {"circle", "Circle"}, {"circle3", "Circle"}, {"ellipse", "Ellipse"},
        {"arc3", "Arc"}, {"arc_center", "Arc"}, {"arc_tangent", "Tangent arc"}, {"spline", "Spline"}, {"polygon", "Polygon"}, {"slot", "Slot"}, {"arc_slot", "Curved slot"}, {"rect3", "Box"}, {"point", "Point"}, {"text", "Text"}};
    static const std::map<std::string, std::string> constraints = {{"coincident", "Same point"}, {"point_on", "Point on line"}, {"horizontal", "Horizontal"}, {"vertical", "Vertical"}, {"parallel", "Parallel"},
        {"perpendicular", "Perpendicular"}, {"tangent", "Tangent"}, {"equal", "Equal"}, {"symmetric", "Symmetric"}, {"lock", "Lock position"}};
    auto of = [](const std::map<std::string, std::string>& m, const std::string& k, const char* other) { auto it = m.find(k); return it == m.end() ? std::string(other) : it->second; };
    if (cmd == "var.set") return str("name") + " = " + str("expr");
    if (cmd == "solid.set") return c.contains("print_face") ? num(c, "print_face") ? "Print side" : "Remove the print side" : c.contains("name") ? "Name of a solid" : c.contains("color") ? "Color of a solid" : c.contains("material") || c.contains("density") ? "Material of a solid" : flag(c, "hidden") ? "Hide a solid" : "Show a solid";
    if (cmd == "joint.set") return c.contains("body") ? "Joint" : c.contains("gear") ? "Gears turn together" : c.contains("angle") || c.contains("distance") ? "Limits of a joint" : "Change a joint";
    if (cmd == "sculpture.set") return c.contains("data") ? "Sculpture" : c.contains("how") ? "Function of a sculpture" : c.contains("name") ? "Name of a sculpture" : c.contains("color") ? "Color of a sculpture" : flag(c, "hidden") ? "Hide a sculpture" : "Show a sculpture";
    if (cmd == "picture.copy") return "Picture on a second plane";
    if (cmd == "picture.set") return c.contains("data") ? "Picture" : c.contains("hidden") ? flag(c, "hidden") ? "Hide the picture" : "Show the picture" : c.contains("sizes") ? c.contains("width") ? "Correct the size of the picture" : "Sizes in the picture" : c.contains("strength") ? "Strength of the picture" : "Position of the picture";
    if (cmd == "var.rename") return "Rename " + str("name");
    if (cmd == "var.delete") return "Delete " + str("name");
    if (cmd == "sketch.add") return of(shapes, str("kind"), "Draw");
    if (cmd == "sketch.set_plane") return "Plane of " + name(was, num(c, "sketch"));
    if (cmd == "sketch.reference") return flag(c, "on") ? "Reference" : "Dimension";
    if (cmd == "sketch.name_size") return "Name " + str("name");
    if (cmd == "sketch.set_value") return "Dimension = " + str("expr");
    if (cmd == "sketch.constrain") return str("expr").empty() ? of(constraints, str("type"), "Constraint") : "Dimension = " + str("expr");
    if (cmd == "sketch.begin" || cmd == "feature.add" || cmd == "import") {
        const std::string made = r.contains("sketch") || r.contains("feature") ? name(doc_, num(r, r.contains("feature") ? "feature" : "sketch")) : ""; return !made.empty() ? made : cmd == "import" ? "Import" : "Feature";
    }
    if (cmd.rfind("feature.", 0) == 0) {
        const std::string n = name(was, num(c, "feature"));
        if (cmd == "feature.rename") return "Rename " + n;
        if (cmd == "feature.delete") return "Delete " + n;
        if (cmd == "feature.suppress") return (flag(c, "on") ? "Hide " : "Show ") + n;
        if (cmd == "feature.move") return "Move " + n;
        if (c.contains("set") && c["set"].is_object() && c["set"].size() == 1) { auto i = c["set"].begin(); const std::string e = text(json{{"x", i.value()}}, "x"); return n + ": " + i.key() + (e.empty() ? " as in the saved part" : " = " + e); }
        std::string key; int count = 0; for (auto& [k, x] : c.items()) if (k != "cmd" && k != "feature" && k != "live") { key = k; ++count; }
        if (count == 1 && !str(key.c_str()).empty() && key != "op" && key != "type") { std::string t = key; std::replace(t.begin(), t.end(), '_', ' '); return n + ": " + t + " = " + str(key.c_str()); }   // For example "Pad 1: length = 20"
        return n;
    }
    return of(simple, cmd, "Change");
}
json Session::exec(const json& c) {
    absorb();
    std::optional<Document> before; const int active = active_;
    auto rollback = [&](const std::string& t) -> json { if (before) doc_ = *before; active_ = active; return {{"ok", false}, {"error", t}}; };
    std::string cmd;
    try {
        if (!c.is_object()) bad("The command is not correct");
        cmd = text(c, "cmd");
        if (cmd == "undo" || cmd == "redo") {
            auto &from = cmd == "undo" ? undo_ : redo_, &to = cmd == "undo" ? redo_ : undo_;
            group_ = dragging_ = false;
            if (from.empty()) bad(cmd == "undo" ? "There is nothing to undo" : "There is nothing to redo");
            to.push_back({doc_, active_, "", from.back().name}); doc_ = from.back().doc; active_ = from.back().active; from.pop_back(); liveKey_.clear(); view_ = 0;
            submit();
            return {{"ok", true}};
        }
        if (cmd == "feature.show_before") {   // It changes only the view. Thus it is not an undo step.
            const int id = num(c, "feature"); json r = json::object();
            if (id) r = inputs(id);
            if (id != view_) { view_ = id; submit(); }
            r["ok"] = true; return r;
        }
        if (view_ && cmd != "new" && cmd != "load") {   // The numbers of faces and edges are for an earlier solid. Thus only the feature itself can change.
            static const std::set<std::string> look = {"eval", "sketch.areas", "sketch.wall", "sketch.preview_plane", "save", "face_info", "face_features", "edge_info", "part_info", "pins.info", "fit.start", "fit.stop", "fit.state", "thin.start", "thin.stop", "thin.state", "measure", "measure_between", "pipe.line", "fill.preview", "screw_sizes", "edge_group", "feature.handle", "face.handle", "group.begin", "group.end", "group.cancel"};
            if (!look.count(cmd) && !(cmd == "feature.edit" && num(c, "feature") == view_) && !(cmd == "sketch.set_plane" && num(c, "sketch") == view_)) { auto* f = doc_.find(view_); bad("The app shows the solid before " + (f ? f->name : std::string("a feature")) + ". Complete that change first"); }
        }
        if (cmd == "group.begin") { if (group_) bad("A group is open"); group_ = true; groupUsed_ = false; groupActive_ = active_; groupView_ = view_; groupName_ = c.contains("name") && c["name"].is_string() ? c["name"].get<std::string>() : ""; return {{"ok", true}}; }
        if (cmd == "group.cancel") {   // Everything is again as it was at group.begin, also Redo.
            if (!group_) bad("No group is open");
            if (groupUsed_) { doc_ = std::move(undo_.back().doc); undo_.pop_back(); redo_ = std::move(groupRedo_); }
            const bool changed = groupUsed_ || view_ != groupView_; active_ = groupActive_; view_ = groupView_;
            group_ = groupUsed_ = dragging_ = false; groupRedo_.clear(); liveKey_.clear(); if (changed) submit();
            return {{"ok", true}};
        }
        if (cmd == "group.end") { const bool moved = dragging_; group_ = dragging_ = false; groupRedo_.clear(); liveKey_.clear(); if (moved) submit(); return {{"ok", true}}; }   // The solids waited for the end of the movement.
        static const std::set<std::string> readOnly = {"eval", "mesh.get", "mesh.read", "plate.objects", "joint.axis", "joint.move", "touch.state", "touch.stop", "sculpture.get", "picture.get", "sketch.areas", "sketch.wall", "sketch.preview_plane", "screw_sizes", "edge_group", "sketch.snap", "sketch.guide", "sketch.extension", "save", "export", "export_stl", "export_step", "export_3mf", "face_info", "face_features", "edge_info", "part_info", "pins.info", "fit.start", "fit.stop", "fit.state", "thin.start", "thin.stop", "thin.state", "measure", "measure_between", "pipe.line", "fill.preview", "feature.handle", "face.handle"};
        if (readOnly.count(cmd)) { json r = dispatch(c); r["ok"] = true; return r; }
        if (cmd == "sketch.open" || cmd == "sketch.close") {   // They change nothing in the part. Thus they are not undo steps, and Redo continues to operate.
            json r = dispatch(c); const bool moved = dragging_; dragging_ = false; liveKey_.clear(); if (moved) submit();
            r["ok"] = true; return r;
        }
        before = doc_;
        json r = dispatch(c); syncCopies();
        // One movement of the hand is one undo step.
        std::string key = flag(c, "live") ? cmd + text(c, "geo") + "/" + text(c, "pos") + (c.contains("refs") ? c["refs"].dump() : "") + "/" + text(c, "feature") + "/" + text(c, "constraint") + "/" + text(c, "name") + "/" + text(c, "sculpture") : "";
        const bool first = group_ ? !groupUsed_ : key.empty() || key != liveKey_;
        std::string name;
        if (group_ && cmd == "feature.add") name = groupName_ = stepName(cmd, c, r, *before);   // The name "Fillet 2" is better than the name of the tool.
        else if (group_ && !groupName_.empty()) name = groupName_;
        else if (first || cmd == nameFrom_) { name = stepName(cmd, c, r, *before); nameFrom_ = cmd; }   // During a movement, the last value counts.
        if (!first && !undo_.empty() && !name.empty()) undo_.back().name = name;
        if (first) { undo_.push_back({std::move(*before), active, key, name}); if (undo_.size() > 200) undo_.erase(undo_.begin()); }
        if (group_ && !groupUsed_) groupRedo_ = std::move(redo_);
        liveKey_ = key; groupUsed_ = true; redo_.clear();
        if (!flag(c, "live")) view_ = 0;   // The change is complete.
        // During a drag the solids wait. The next command, for example sketch.close, updates them.
        dragging_ = cmd == "sketch.drag" && flag(c, "live");
        if (!dragging_) submit();   // Also for a new name: the app saves the part when the result comes.
        r["ok"] = true;
        return r;
    } catch (const KernelError& e) {
        return rollback(before ? explained(doc_, e.text) : e.text);
    }
    catch (const std::exception&) { return rollback("The command data is not correct"); }
    catch (...) { return rollback("The command did not work"); }
}

// The joints. The movement is only for the view, so the interface keeps the angles and the distances.
std::vector<Joint> Session::joints(const json& all) {
    std::vector<Joint> out;
    for (auto& x : all) {
        Joint j; j.id = x["id"]; j.body = x["body"]; j.to = x["to"]; const std::string k = x["kind"]; j.turns = k != "slide"; j.slides = k != "hinge"; j.gear = num(x, "gear"); j.ratio = x.value("ratio", 0.0);
        auto a = jointAxis_.find(j.id); j.good = a != jointAxis_.end(); if (j.good) j.axis = a->second; if (flag(x, "flip")) j.axis.Reverse();
        if (x.contains("angle")) j.angle = std::array<double, 2>{x["angle"][0], x["angle"][1]}; if (x.contains("distance")) j.distance = std::array<double, 2>{x["distance"][0], x["distance"][1]};
        out.push_back(j);
    }
    for (auto& j : out) if (j.gear && j.ratio == 0) for (auto& k : out) if (k.id == j.gear) {   // From the teeth. Two outer gears turn in opposite directions.
        const Feature *f = doc_.find(j.body), *g = doc_.find(k.body); if (!f || !g || f->type != "gear" || g->type != "gear") continue;
        try { const auto v = vars(); const GearShape a = gearOf(f->p, v), b = gearOf(g->p, v); if (b.teeth) j.ratio = (double)a.teeth / b.teeth * (a.internal != b.internal ? 1 : -1) * (j.axis.Direction().Dot(k.axis.Direction()) < 0 ? -1 : 1); } catch (...) {}
    }
    return out;
}
json Session::jointCmd(const std::string& op, const json& c) {
    auto r = result();
    auto itemOf = [&](const json& c, int& on) { Item i; on = num(c, "on"); i.face = num(c, "face"); i.edge = num(c, "edge"); if (!r->bodies.count(on)) bad("The body does not exist"); if (!i.face == !i.edge) bad("Select a face or an edge"); return i; };
    if (op == "axis") { int on; const Item i = itemOf(c, on); const PlaceItem p = placeItem(r->bodies.at(on).shape, i); return {{"at", {p.at.X(), p.at.Y(), p.at.Z()}}, {"dir", {p.dir.X(), p.dir.Y(), p.dir.Z()}}, {"flat", p.flat}}; }
    if (op == "set") {
        const int id = num(c, "joint"); json all = doc_.joints, o = json::object(); size_t at = all.size();
        if (id) { for (size_t i = 0; i < all.size(); ++i) if (all[i]["id"] == id) at = i; if (at == all.size()) bad("The joint does not exist"); o = all[at]; }
        else { o["body"] = num(c, "body"); o["to"] = num(c, "to"); o["id"] = doc_.nextId; }
        if (c.contains("to")) o["to"] = num(c, "to");
        for (auto* k : {"kind", "angle", "distance", "flip", "gear", "ratio"}) if (c.contains(k)) o[k] = c[k];
        if (!id || c.contains("face") || c.contains("edge")) {
            int on; const Item i = itemOf(c, on); const TopoDS_Shape& s = r->bodies.at(on).shape; const PlaceItem p = placeItem(s, i); o["on"] = on; o["face"] = i.face != 0; o["sig"] = sig(i.face ? faceSig(s, i.face) : edgeSig(s, i.edge));
            o["t"] = trsfJson(r->shown ? moveOf(r->moves[r->shown - 1], on) : gp_Trsf()); jointAxis_[o["id"]] = gp_Ax1(p.at, gp_Dir(p.dir));
        }
        const int body = o["body"], to = o["to"]; if (!r->bodies.count(body) || (to && !r->bodies.count(to))) bad("The body does not exist"); if (body == to) bad("Select two different solids");
        o = jointData(o); if (at == all.size()) all.push_back(o); else all[at] = o;
        for (auto i = all.begin(); i != all.end();) if (const int b = (*i)["body"], t = (*i)["to"]; doc_.find(b) && (!t || doc_.find(t))) ++i; else i = all.erase(i);   // Joints of deleted solids. A solid after the marker, or one with an error, can come back.
        for (auto& x : all) if (const int g = num(x, "gear"); g && std::none_of(all.begin(), all.end(), [&](auto& y) { return y["id"] == g; })) { if (x["id"] == o["id"] && c.contains("gear")) bad("Select the joint of the second gear"); x.erase("gear"); }
        const auto now = joints(all); if (const std::string e = wrongJoints(now); !e.empty()) bad(e);
        for (auto& j : now) if (j.id == o["id"] && j.gear && j.ratio == 0) bad("The app knows the ratio of two gears only. Type the ratio");
        doc_.joints = all; if (!id) ++doc_.nextId; return {{"joint", o["id"]}};
    }
    if (op == "delete") {
        const int id = num(c, "joint"); bool found = false;
        for (auto i = doc_.joints.begin(); i != doc_.joints.end();) if ((*i)["id"] == id) { i = doc_.joints.erase(i); found = true; } else { if (num(*i, "gear") == id) { i->erase("gear"); i->erase("ratio"); } ++i; }
        if (!found) bad("The joint does not exist"); return json::object();
    }
    if (op == "move") {   // Gives the positions of the solids. "touch": also find where they go into each other.
        const auto all = joints(doc_.joints); JointValues v; std::vector<Joint> there; for (auto& j : all) if (r->bodies.count(j.body) && (!j.to || r->bodies.count(j.to))) there.push_back(j);
        if (c.contains("values")) for (auto& [k, x] : c["values"].items()) for (auto& j : there) if (std::to_string(j.id) == k) v[j.id] = {x.at(0).get<double>(), x.at(1).get<double>()};
        for (auto& [id, x] : v) if (!std::isfinite(x.angle) || !std::isfinite(x.distance)) bad("The value is not correct");
        auto one = [&](const char* k) { std::optional<double> x; if (c.contains(k)) { x = c[k].get<double>(); if (!std::isfinite(*x) || std::fabs(*x) > 1e6) bad("The value is not correct"); } return x; };
        const auto angle = one("angle"), distance = one("distance"); if (num(c, "joint")) moveJoint(there, v, num(c, "joint"), angle, distance); else for (auto& j : there) if (v.count(j.id)) moveJoint(there, v, j.id, v[j.id].angle, v[j.id].distance);
        const auto poses = jointPoses(there, v); json q = json::object(), w = json::object(); for (auto& [b, t] : poses) q[std::to_string(b)] = trsfJson(t); for (auto& [k, x] : v) w[std::to_string(k)] = {x.angle, x.distance};
        if (flag(c, "touch")) { std::vector<TouchPart> parts; for (auto& [id, b] : r->bodies) if (!doc_.solids.value(std::to_string(id), json::object()).value("hidden", false)) { auto t = poses.find(id); parts.push_back({id, b.mesh, t == poses.end() ? gp_Trsf() : t->second}); } touch_.move(std::move(parts)); }
        return {{"values", w}, {"poses", q}};
    }
    bad("Unknown command: joint." + op);
}
// The print plate. The places are only for the print, and the model does not move.
gp_Trsf Session::printTurn(int id, const TopoDS_Shape& s) const {
    gp_Trsf t; const json k = doc_.solids.value(std::to_string(id), json::object()); if (!k.contains("print")) return t;
    const int face = printFace_.count(id) ? printFace_.at(id) : 0; if (!face) { const std::string n = text(k, "name"); bad("The print side of " + (n.empty() ? "Body" + std::to_string(id) : n) + " is gone. Select it again, or remove it"); }
    const FaceInfo q = faceInfo(s, face); const gp_Vec n(q.normal.x, q.normal.y, q.normal.z), down(0, 0, -1);
    if (n.Angle(down) > 1e-9) t.SetRotation(gp_Ax1(gp_Pnt(0, 0, 0), n.Angle(down) > kPi - 1e-9 ? gp_Dir(1, 0, 0) : gp_Dir(n.Crossed(down))), n.Angle(down));
    return t;
}
// A PLY file from the library in sculpt/
static TriMesh readPly(const std::string& path) {
    TriMesh all;
    for (auto& q : readMesh(readFile(path), "ply")) { const int n = (int)all.pos.size(); all.pos.insert(all.pos.end(), q.pos.begin(), q.pos.end()); for (int i : q.tri) all.tri.push_back(n + i); }
    if (all.tri.empty()) bad("The sculpture is empty");
    return all;
}
static void boxOf(const TriMesh& m, Vec3& lo, Vec3& hi) {
    lo = {1e300, 1e300, 1e300}; hi = {-1e300, -1e300, -1e300};
    for (auto& p : m.pos) { lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)}; hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)}; }
}
static void moveMesh(TriMesh& m, const gp_Trsf& t) { for (auto& p : m.pos) { gp_Pnt q(p.x, p.y, p.z); q.Transform(t); p = {q.X(), q.Y(), q.Z()}; } }
// From the turned object to its place: the center of its box goes to the place, and its bottom to Z = 0.
static gp_Trsf placeOf(Vec3 lo, Vec3 hi, double x, double y, double angle) {
    gp_Trsf a, r, b; a.SetTranslation(gp_Vec(-(lo.x + hi.x) / 2, -(lo.y + hi.y) / 2, -lo.z)); r.SetRotation(gp_Ax1(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1)), angle * kPi / 180); b.SetTranslation(gp_Vec(x, y, 0));
    return b * r * a;
}
json Session::plateCmd(const std::string& op, const json& c) {
    if (op == "objects") {   // The objects of the print on their print sides. "skip" and "meshes" are the same as for "export".
        auto r = waitShort(5); absorb(); plate_.clear();
        const std::vector<int> skip = c.contains("skip") ? c["skip"].get<std::vector<int>>() : std::vector<int>();
        for (auto& [id, b] : r->bodies) if (std::find(skip.begin(), skip.end(), id) == skip.end()) {
            const json k = doc_.solids.value(std::to_string(id), json::object()); PlateObject o; o.id = id; o.name = text(k, "name"); o.color = text(k, "color"); if (o.name.empty()) o.name = "Body" + std::to_string(id);
            gp_Trsf t; try { t = printTurn(id, b.shape); } catch (const KernelError&) { o.gone = true; }
            exactBounds(movedShape(b.shape, t), o.lo, o.hi);
            for (size_t i = 0; i + 2 < b.mesh->pos.size(); i += 3) o.mesh.pos.push_back({b.mesh->pos[i], b.mesh->pos[i + 1], b.mesh->pos[i + 2]});
            o.mesh.tri = b.mesh->tri; moveMesh(o.mesh, t); plate_.push_back(std::move(o));
        }
        if (c.contains("meshes")) for (auto& m : c["meshes"]) {
            PlateObject o; const int body = num(m, "body"); o.id = body ? body : num(m, "id"); o.name = text(m, "name"); o.color = text(m, "color"); o.mesh = readPly(text(m, "path"));
            if (auto it = r->bodies.find(body); it != r->bodies.end()) try { moveMesh(o.mesh, printTurn(body, it->second.shape)); } catch (const KernelError&) { o.gone = true; }
            boxOf(o.mesh, o.lo, o.hi); plate_.push_back(std::move(o));
        }
        json all = json::array();
        for (auto& o : plate_) {
            moveMesh(o.mesh, placeOf(o.lo, o.hi, 0, 0, 0)); std::vector<V2> p; for (auto& q : o.mesh.pos) p.push_back({q.x, q.y}); json line = json::array(); for (V2 q : convexOutline(std::move(p))) line.push_back({q.x, q.y});
            json x = {{"id", o.id}, {"name", o.name}, {"color", o.color}, {"size", {o.hi.x - o.lo.x, o.hi.y - o.lo.y, o.hi.z - o.lo.z}}, {"outline", line}, {"side_gone", o.gone}}; all.push_back(std::move(x));
        }
        return {{"objects", all}};
    }
    if (op == "set") { json p = platePlaces(c.at("objects")); for (auto& [k, x] : p.items()) doc_.plate[k] = x; return json::object(); }   // The other objects keep their places.
    if (op == "clear") { doc_.plate = json::object(); return json::object(); }
    if (op == "arrange") {   // For the objects of the last "plate.objects"
        const double w = c.at("width"), d = c.at("depth"), gap = c.value("gap", 5.0); const bool missing = flag(c, "only_new");
        if (!(w > 0 && w <= 1e5 && d > 0 && d <= 1e5 && gap >= 0 && gap <= 1e4)) bad("The size of the print plate is not correct");
        std::vector<PlateBox> boxes; std::vector<PlateUsed> used; size_t total = 0;
        for (auto& o : plate_) {
            const double x = o.hi.x - o.lo.x, y = o.hi.y - o.lo.y; const std::string k = std::to_string(o.id); const bool there = doc_.plate.contains(k);
            size_t n = there ? doc_.plate[k].size() : 1; if (c.contains("copies") && c["copies"].contains(k)) { const int q = num(c["copies"], k.c_str()); if (q < 0 || q > (int)kMostCopies) bad("An object can have 100 copies or less"); n = q; }
            if ((total += n) > 200) bad("The print plate can have 200 objects or less");
            if (missing && there) for (auto& p : doc_.plate[k]) { const double a = p[2].get<double>() * kPi / 180, u = std::fabs(std::cos(a)), v = std::fabs(std::sin(a)); used.push_back({p[0], p[1], x * u + y * v, x * v + y * u}); }
            else for (size_t i = 0; i < n; ++i) boxes.push_back({o.id, x, y});
        }
        int outside = 0; const auto places = arrangePlate(boxes, used, w, d, gap, outside);
        for (auto& o : plate_) if (const std::string k = std::to_string(o.id); !missing || !doc_.plate.contains(k)) { json q = json::array(); for (size_t i = 0; i < boxes.size(); ++i) if (boxes[i].id == o.id) q.push_back({places[i].x, places[i].y, places[i].angle}); doc_.plate[k] = q; }
        return {{"outside", outside}};
    }
    bad("Unknown command: plate." + op);
}
std::vector<float> Session::plateTriangles(int id) const {
    std::vector<float> out; for (auto& o : plate_) if (o.id == id) for (int i : o.mesh.tri) { const Vec3& p = o.mesh.pos[i]; out.insert(out.end(), {(float)p.x, (float)p.y, (float)p.z}); }
    return out;
}

// A sculpture has no effect on the solids.
json Session::sculptureCmd(const std::string& op, const json& c) {
    const int id = num(c, "sculpture"); auto it = std::find_if(doc_.sculptures.begin(), doc_.sculptures.end(), [&](auto& s) { return s.id == id; });
    if (id && it == doc_.sculptures.end()) bad("The sculpture does not exist");
    if (op == "set") {
        const json look = solidLook(c); Sculpture s; if (id) s = *it;
        if (c.contains("data")) { s.data = sculptData(c["data"]); s.format = sculptFormat(c); s.stamp = ++sculptStamp; } else if (!id) bad("The sculpture has no data");
        if (look.contains("name")) s.name = text(look, "name");
        if (c.contains("color")) s.color = text(look, "color");
        if (c.contains("hidden")) s.hidden = flag(c, "hidden");
        sculptureUse(c, s);
        if (id) { *it = s; return {{"sculpture", id}, {"stamp", s.stamp}}; }
        s.id = doc_.nextId++; if (s.name.empty()) for (int n = 1;; ++n) { s.name = "Sculpture " + std::to_string(n); if (std::none_of(doc_.sculptures.begin(), doc_.sculptures.end(), [&](auto& q) { return q.name == s.name; })) break; }
        doc_.sculptures.push_back(s); return {{"sculpture", s.id}, {"stamp", s.stamp}};
    }
    if (!id) bad("Select a sculpture");
    if (op == "get") return {{"data", *it->data}};
    if (op == "delete") { doc_.sculptures.erase(it); return json::object(); }
    bad("Unknown command");
}
// A picture has no effect on the solids or on the curves. Without "sketch", the command is for the open sketch.
json Session::pictureCmd(const std::string& op, const json& c) {
    const int id = c.contains("sketch") ? num(c, "sketch") : active_; const Feature* f = doc_.find(id); if (!f || !f->sketch) bad("Select a sketch for the picture");
    auto it = std::find_if(doc_.pictures.begin(), doc_.pictures.end(), [&](auto& p) { return p.sketch == id; }); const bool have = it != doc_.pictures.end();
    auto number = [&](const char* k, double& to) { if (c.contains(k)) { if (!c[k].is_number()) bad("The position of the picture is not correct"); to = c[k].get<double>(); } };
    if (op == "set") {
        Picture p; if (have) p = *it; p.sketch = id;
        if (c.contains("data")) { p.data = pictureData(c["data"]); p.stamp = ++sculptStamp; } else if (!have) bad("The sketch has no picture");
        number("x", p.x); number("y", p.y); number("width", p.w); number("height", p.h); number("angle", p.angle); number("strength", p.strength); if (c.contains("hidden")) p.hidden = flag(c, "hidden");
        if (c.contains("camera")) readCamera(p, c["camera"]); else if (c.contains("data")) p.eye = 0; if (c.contains("sizes")) readSizes(p, c["sizes"]); else if (c.contains("data")) p.sizes.clear();
        checkPicture(p); if (have) *it = p; else doc_.pictures.push_back(p); return {{"sketch", id}, {"stamp", p.stamp}};
    }
    if (!have) bad("The sketch has no picture");
    if (op == "get") return {{"data", *it->data}};
    if (op == "delete") { doc_.pictures.erase(it); return json::object(); }
    if (op == "copy") {   // The same picture on a new sketch, on a parallel plane
        if (hidden(id)) bad("The sketch is after the marker in the history. Move the marker first");
        Feature n; n.id = doc_.nextId; n.type = "sketch"; n.sketch = std::make_shared<Sketch>(); int k = 1; for (auto& x : doc_.features) k += x.type == "sketch"; n.name = "Sketch " + std::to_string(k);
        n.p = f->p; for (auto* q : {"follows", "home"}) n.p.erase(q);
        const double up = value(c, "distance", vars(f->id)); const std::string was = text(f->p, "offset"), by = text(c, "distance"), sign = flag(f->p, "over") ? " - " : " + ";   // "over": the front is on the other side.
        n.p["offset"] = (was.empty() ? "0" : "(" + was + ")") + sign + "(" + by + ")"; if (was.empty() && sign == " + ") n.p["offset"] = by; value(n.p, "offset", vars(f->id));
        Picture p = *it; p.sketch = n.id; p.hidden = false; p.sizes.clear(); liftPicture(p, up); ++doc_.nextId; doc_.insert(n); doc_.pictures.push_back(p); return {{"sketch", n.id}, {"scaled", p.eye > 0}};
    }
    if (op == "fit") {   // The user knows two points of the picture: a and b.
        const V2 a = pt(c.at("a")), b = pt(c.at("b")); const double x = b.x - a.x, y = b.y - a.y, now = std::hypot(x, y); if (!(now > 1e-6)) bad("The two points are at the same position");
        Picture p = *it; const std::string how = text(c, "how");
        if (how == "move") { p.x += x; p.y += y; }
        else if (how == "size") { const double k = value(c, "distance", vars()) / now; if (!(k > 0)) bad("The distance must be more than 0"); p.x = a.x + (p.x - a.x) * k; p.y = a.y + (p.y - a.y) * k; p.w *= k; p.h *= k; }
        else if (how == "level") {   // The line from a to b becomes horizontal or vertical.
            const double was = std::atan2(y, x), t = std::round(was / (M_PI / 2)) * (M_PI / 2) - was, u = p.x - a.x, v = p.y - a.y; p.x = a.x + u * std::cos(t) - v * std::sin(t); p.y = a.y + u * std::sin(t) + v * std::cos(t); p.angle += t * 180 / M_PI;
        } else bad("Unknown command");
        checkPicture(p); *it = p; return json::object();
    }
    bad("Unknown command");
}

// The solid before a feature
static const TopoDS_Shape& solidBefore(const Result& r, int feature, int body) {
    auto s = std::find_if(r.steps.begin(), r.steps.end(), [&](auto& q) { return q.first == feature; });
    if (s == r.steps.begin() || s == r.steps.end()) bad("The body does not exist");
    auto& m = std::prev(s)->second; auto b = m.find(body); if (b == m.end()) bad("The body does not exist");
    return b->second;
}
// The numbers of the edges and faces that a feature uses, on the solid before it
json Session::inputs(int id) {
    const Feature* f = doc_.find(id); if (!f) bad("The feature does not exist");
    if (hidden(id)) bad("The feature is after the marker in the history. Move the marker first");
    auto r = result(); int b = num(f->p, "body"), lost = 0; json out = json::object();
    if (std::none_of(r->steps.begin(), r->steps.end(), [&](auto& q) { return q.first == id; })) bad("The solid is not ready. Try again");
    for (auto [k, name] : {std::pair{"edge_sigs", "edges"}, std::pair{"face_sigs", "faces"}}) if (f->p.contains(k)) {
        json n = json::array();
        for (auto& x : refs(f->p, k)) { std::vector<EdgeSig> e{sig(x)}; if (findItems(solidBefore(*r, id, b), e, k[0] == 'f')) n.push_back(e[0].index); else ++lost; }
        out[name] = n; out["body"] = b; out["lost"] = lost;
    }
    if (f->p.contains("path_sigs")) {
        json n = json::array(); const int from = num(f->p, "path_body");
        for (auto& x : refs(f->p, "path_sigs")) { std::vector<EdgeSig> e{sig(x)}; if (findItems(solidBefore(*r, id, from), e, false)) n.push_back(e[0].index); else ++lost; }
        out["path_edges"] = n; out["path_body"] = from; out["lost"] = lost;
    }
    if (f->p.contains("neutral_sig")) out["neutral_face"] = findFace(solidBefore(*r, id, b), sig(refs(f->p, "neutral_sig")));
    return out;
}
// Finds the size that moves a face. It changes each size a little, and measures how far the face moves.
json Session::faceHandle(int body, int face) {
    auto r = result(); auto it = r->bodies.find(body); if (it == r->bodies.end()) bad("The body does not exist");
    const int id = madeBy(*r, body, {face, 0}); const Feature* f = doc_.find(id);
    if (f) noStretch(*r, doc_, id, body);
    // All calculations use the place of the solid when the feature made it. Only the result has the place that the user sees.
    const gp_Trsf later = movedAfter(*r, id, body); const TopoDS_Shape shape = later.Form() == gp_Identity ? it->second.shape : movedShape(it->second.shape, later.Inverted());
    const EdgeSig now = faceSig(shape, face);
    if (!f) bad("The app does not know which feature made this face");
    const bool flat = now.kind == 11, round = now.kind == 12 || now.kind == 13;
    if (f->type == "fillet" || f->type == "chamfer") { json h = dispatch({{"cmd", "feature.handle"}, {"feature", id}}); h["feature"] = id; h["expr"] = text(f->p, "radius"); h["edit"] = {{"cmd", "feature.edit"}, {"feature", id}}; return h; }
    if (!flat && !round) bad("The app can pull only flat faces, cylinders and spheres");
    const auto v = vars(); Vec3 at, dir; facePull(shape, face, at, dir);
    double best = 1e300, scale = 0; json edit; std::string field, expr; double size = 0;
    auto take = [&](double move, double cost, const json& e, const std::string& k, const std::string& t, double x) { if (std::fabs(move) > 0.05 && cost < best - 1e-9) { best = cost; scale = 1 / move; edit = e; field = k; expr = t; size = x; } };
    // The sizes of the feature
    auto step = std::find_if(r->steps.begin(), r->steps.end(), [&](auto& s) { return s.first == id; }); static const std::map<int, TopoDS_Shape> none;
    const auto& before = step == r->steps.begin() ? none : std::prev(step)->second; const Moves moves = step == r->steps.begin() ? Moves() : r->moves[size_t(step - r->steps.begin()) - 1];
    if (step != r->steps.end()) body = partAt(*r, size_t(step - r->steps.begin()), body);
    if (const int here = findFace(step->second.at(body), now); here && kExprs.count(f->type) && f->type != "fill" && f->type != "mirror" && f->type != "polar" && f->type != "linear" && f->type != "path_pattern" && f->type != "point_pattern" && f->type != "thread" && f->type != "bolt" && f->type != "nut" && f->type != "helix" && f->type != "pins") {
        const EdgeSig old = faceSig(step->second.at(body), here);
        for (const char* k : kExprs.at(f->type)) if (f->p.contains(k) && (f->type != "gear" || std::string(k) == "height" || std::string(k) == "bore") && std::string(k) != "angle" && std::string(k) != "angle2" && std::string(k) != "nut_angle" && std::string(k) != "twist" && std::string(k) != "scale_end" && !(std::string(k) == "length" && flag(f->p, "through"))) try {
            const double x = value(f->p, k, v), d = std::max(0.01, std::fabs(x) * 1e-3); Feature g = *f; char b[40]; std::snprintf(b, sizeof b, "%.12g", x + d); g.p[k] = b;
            auto after = Evaluator::redo(doc_, g, v, before, r->planes, moves); auto s = after.find(body); if (s == after.end()) continue;
            const int n = findFace(s->second, old); if (!n) continue;
            const EdgeSig q = faceSig(s->second, n); const Vec3 w{q.at.x - old.at.x, q.at.y - old.at.y, q.at.z - old.at.z};
            if (q.kind == old.kind && (!flat || q.dir.x * old.dir.x + q.dir.y * old.dir.y + q.dir.z * old.dir.z > 1 - 1e-9)) take(flat ? (w.x * old.dir.x + w.y * old.dir.y + w.z * old.dir.z) / d : (q.radius - old.radius) / d, 0, {{"cmd", "feature.edit"}, {"feature", id}}, k, text(f->p, k), x);
        } catch (const KernelError&) {}
    }
    // The dimensions of the sketch. For a pad, a line or a circle makes the face. For a revolve, a line makes it.
    const Feature* k = doc_.find(num(f->p, "sketch")); auto pl = r->planes.find(num(f->p, "sketch"));
    const bool turn = f->type == "revolve" || f->type == "groove";
    if (edit.is_null() && k && k->sketch && pl != r->planes.end() && (turn || f->type == "pad" || f->type == "pocket")) {
        const gp_Ax3& a = pl->second; const Sketch& s = *k->sketch; const gp_Vec X(a.XDirection()), Y(a.YDirection()), Z(a.Direction()), n(now.dir.x, now.dir.y, now.dir.z);
        const gp_Vec c(a.Location(), gp_Pnt(now.at.x, now.at.y, now.at.z)); const V2 at2{c.Dot(X), c.Dot(Y)};
        V2 q{0, 0}, u{0, 1};   // The axis of a revolve
        auto axis = [&](const Sketch& t) { const int ax = f->p.contains("axis") && f->p["axis"].is_object() ? num(f->p["axis"], "geo") : num(f->p, "axis", kAxisY); q = {0, 0}; u = ax == kAxisX ? V2{1, 0} : V2{0, 1}; if (auto* g = t.geo(ax); ax > 0 && g) { q = g->at(Start); u = {g->v[2] - g->v[0], g->v[3] - g->v[1]}; double L = std::hypot(u.x, u.y); u = {u.x / L, u.y / L}; } };
        // The position of one curve in the direction of the pull. It is not a number if the curve does not make this face.
        const V2 n2{n.Dot(X), n.Dot(Y)};
        auto place = [&](const Geometry& g, bool first) -> double {
            const double no = std::nan("");
            if (!turn) {
                if (flat) { if (g.type != Geo::Line || (first && std::fabs(n.Dot(Z)) > 1e-6)) return no; const double p = g.v[0] * n2.x + g.v[1] * n2.y, w = g.v[2] * n2.x + g.v[3] * n2.y; return std::fabs(p - w) < 1e-5 ? p : no; }
                if (g.type != Geo::Circle && g.type != Geo::Arc) return no;
                return !first || std::hypot(g.v[0] - at2.x, g.v[1] - at2.y) < 1e-5 ? g.v[2] : no;
            }
            if (g.type != Geo::Line) return no;
            auto along = [&](double x, double y) { return (x - q.x) * u.x + (y - q.y) * u.y; }; auto off = [&](double x, double y) { return std::fabs((x - q.x) * u.y - (y - q.y) * u.x); };
            const double p = flat ? along(g.v[0], g.v[1]) : off(g.v[0], g.v[1]), w = flat ? along(g.v[2], g.v[3]) : off(g.v[2], g.v[3]);
            return std::fabs(p - w) < 1e-5 ? p : no;
        };
        axis(s); double want = flat ? at2.x * n2.x + at2.y * n2.y : now.radius, sign = 1; if (turn && flat) { want = (at2.x - q.x) * u.x + (at2.y - q.y) * u.y; sign = u.x * n2.x + u.y * n2.y > 0 ? 1 : -1; }
        const Geometry* g = nullptr; for (auto& x : s.geos) if (!g && !x.construction && std::fabs(place(x, true) - want) < 1e-4) g = &x;
        if (g) for (auto& x : s.cons) if (x.type == Con::Distance || x.type == Con::DistanceX || x.type == Con::DistanceY || x.type == Con::Radius || x.type == Con::Diameter) {
            double old; std::string e; if (!evalExpr(x.expr, v, old, e)) continue;
            Sketch t = s; const double d = std::max(0.01, std::fabs(old) * 1e-3); char b[40]; std::snprintf(b, sizeof b, "%.12g", old + d);
            for (auto& y : t.cons) if (y.id == x.id) y.expr = b;
            if (!t.solve(v).ok) continue;
            axis(t); const double p = place(*t.geo(g->id), false); if (std::isnan(p)) continue;
            double cost = 0; for (size_t i = 0; i < s.geos.size(); ++i) for (int j = 0; j < 5; ++j) cost += std::fabs(s.geos[i].v[j] - t.geos[i].v[j]) > d * 1e-3;   // The best dimension moves the smallest number of other curves.
            const bool own = x.a.geo == g->id || x.b.geo == g->id; take(sign * (p - want) / d, cost + (own ? 0 : 0.5), {{"cmd", "sketch.set_value"}, {"sketch", k->id}, {"constraint", x.id}}, "expr", x.expr, old);
        }
        if (edit.is_null() && g) bad("No dimension controls this face. Add a dimension to " + k->name);
    }
    if (edit.is_null()) bad("No size controls this face");
    if (validName(expr) && sizeOwner(expr)) bad("The size " + expr + " of " + sizeOwner(expr)->name + " controls this face");
    if (validName(expr)) { edit = {{"cmd", "var.set"}, {"name", expr}}; field = "expr"; }   // The size is one variable. Then change the variable.
    at = movedPoint(at, later); dir = movedDir(dir, later); scale /= std::fabs(later.ScaleFactor());   // One mm of the size moves the face by the scale of the solid.
    return {{"feature", id}, {"origin", {at.x, at.y, at.z}}, {"direction", {dir.x, dir.y, dir.z}}, {"value", size}, {"expr", expr}, {"scale", scale}, {"edit", edit}, {"field", field}};
}
json Session::dispatch(const json& c) {
    std::string cmd = text(c, "cmd");
    if (cmd.rfind("sketch.", 0) == 0) return sketchCmd(cmd.substr(7), c);
    if (cmd == "feature.handle") {   // The place, the direction and the value of the arrow that changes a feature
        auto r = result(); const Feature* f = doc_.find(num(c, "feature")); if (!f) bad("The feature does not exist"); auto v = vars(); Vec3 o, d; double x;
        auto step = std::find_if(r->steps.begin(), r->steps.end(), [&](auto& s) { return s.first == f->id; });
        if (f->suppressed || step == r->steps.end()) bad("This feature has no handle now");
        const bool second = num(c, "side") == 2; std::string field = f->type == "move_faces" ? f->p.contains("radius") ? "radius" : "distance" : f->type == "fillet" || f->type == "chamfer" ? "radius" : second ? "length2" : "length";
        if (second && f->type == "chamfer") { if (!f->p.contains("radius2")) bad("This feature has no handle for a second direction"); field = "radius2"; }
        else if (second && ((f->type != "pad" && f->type != "pocket") || flag(f->p, "symmetric") || flag(f->p, "through2") || f->p.contains("to_sig2"))) bad("This feature has no handle for a second direction");
        if ((f->type == "pad" || f->type == "pocket") && (second || (f->p.contains("length") && !flag(f->p, "through") && !f->p.contains("to_sig")))) {
            auto a = r->planes.find(num(f->p, "sketch")); if (a == r->planes.end()) bad("This feature has no handle now");
            FaceInfo q = faceInfo(profileOf(f->p, *doc_.find(num(f->p, "sketch"))->sketch, a->second, v), 1); double k = !flag(f->p, "symmetric") && flag(f->p, "reversed") != (f->type == "pocket") ? -1 : 1;
            gp_Dir n = a->second.Direction(); o = q.origin;
            if (second) {   // Without a second length, the value is 0. Thus the user can pull it out of the sketch.
                k = -k; x = f->p.contains("length2") ? value(f->p, "length2", v) : 0;
                if (f->p.contains("to_sig")) { double h = 0; auto at = r->steps.begin() == step ? r->steps.end() : std::prev(step); const int b = num(f->p, "to_body"); json now;
                    if (at != r->steps.end() && at->second.count(b)) if (int i = findFace(at->second.at(b), sig(refs(f->p, "to_sig")))) { extrudeTo(profileOf(f->p, *doc_.find(num(f->p, "sketch"))->sketch, a->second, v), n, faceInfo(at->second.at(b), i), 0, &h); k = h > 0 ? -1 : 1; } }
            } else x = value(f->p, "length", v);
            d = {n.X() * k, n.Y() * k, n.Z() * k};
        } else if ((f->type == "fillet" || f->type == "chamfer") && step != r->steps.begin()) {   // The edge is on the body before this feature.
            auto& b = std::prev(step)->second; auto s = b.find(num(f->p, "body")); int e = s == b.end() ? 0 : findEdge(s->second, sig(refs(f->p, "edge_sigs").at(0))); if (!e) bad("This feature has no handle now");
            o = edgeSig(s->second, e).mid; d = edgeOut(s->second, e); x = value(f->p, field.c_str(), v);
            if (f->p.contains("now") && f->p["now"].contains("sides")) {   // Each size has its arrow on its face.
                const json& n = f->p["now"]["sides"].at(0); auto q = edgeFaces(s->second, e); if (q.size() != 2) bad("This feature has no handle now");
                auto dot = [&](const EdgeFace& a) { return a.normal.x * n.at(0).get<double>() + a.normal.y * n.at(1).get<double>() + a.normal.z * n.at(2).get<double>(); };
                const bool first = dot(q[0]) >= dot(q[1]); d = q[first == (second == flag(f->p, "flip")) ? 0 : 1].into;
            }
        } else if (f->type == "move_faces" && step != r->steps.begin()) {   // The first face, where it is now
            const bool turn = f->p.contains("radius"); const int id = num(f->p, "body"); auto& b = std::prev(step)->second; auto s = b.find(id); const int n = s == b.end() ? 0 : findFace(s->second, sig(refs(f->p, "face_sigs").at(0))); if (!n) bad("This feature has no handle now");
            facePull(s->second, n, o, d); x = value(f->p, turn ? "radius" : "distance", v); const EdgeSig q = faceSig(s->second, n);
            if (!turn) d = faceOut(s->second, n);
            const double go = turn ? x - q.radius : x; if (!r->errors.count(f->id)) o = {o.x + d.x * go, o.y + d.y * go, o.z + d.z * go};
        } else if (f->type == "split" && !f->p.contains("sketch") && step != r->steps.begin()) {   // The arrow pulls the plane.
            auto& b = std::prev(step)->second; int k = num(f->p, "body"); if (!k && f->p.contains("now")) k = num(f->p["now"], "body"); auto s = b.find(k); if (s == b.end()) bad("This feature has no handle now");
            gp_Ax3 a; if (num(f->p, "plane_sketch")) { auto q = r->planes.find(num(f->p, "plane_sketch")); if (q == r->planes.end()) bad("This feature has no handle now"); a = q->second; } else if (!f->p.contains("plane_sig")) a = basePlane(text(f->p, "plane"));
            else { const EdgeSig e = sig(refs(f->p, "plane_sig")); a = gp_Ax3(gp_Pnt(e.mid.x, e.mid.y, e.mid.z), gp_Dir(e.dir.x, e.dir.y, e.dir.z)); if (f->p.contains("plane_sig2")) { const EdgeSig m = sig(refs(f->p, "plane_sig2")); const gp_Vec n(a.Direction()); a.Translate(n * (n.Dot(gp_Vec(a.Location(), gp_Pnt(m.mid.x, m.mid.y, m.mid.z))) / 2)); } }
            x = f->p.contains("distance") ? value(f->p, "distance", v) : 0; field = "distance"; const gp_Vec n(a.Direction()); Vec3 lo, hi; exactBounds(s->second, lo, hi);
            gp_Pnt at((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, (lo.z + hi.z) / 2); at.Translate(n * (x - gp_Vec(a.Location(), at).Dot(n))); o = {at.X(), at.Y(), at.Z()}; d = {n.X(), n.Y(), n.Z()};
        } else if (f->type == "lid" && step != r->steps.begin()) {   // The arrow pulls the cut, or the thickness of the plate.
            const EdgeSig e = sig(refs(f->p, "plane_sig")); auto s = std::prev(step)->second.find(num(f->p, "body")); if (s == std::prev(step)->second.end()) bad("This feature has no handle now");
            const bool cut = f->p.contains("distance"); field = cut ? "distance" : "thickness"; x = value(f->p, field.c_str(), v, "2"); const double k = cut ? -1 : 1; Vec3 lo, hi; exactBounds(s->second, lo, hi);
            const gp_Vec n(e.dir.x, e.dir.y, e.dir.z); gp_Pnt at((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, (lo.z + hi.z) / 2); at.Translate(n * (k * x - gp_Vec(gp_Pnt(e.mid.x, e.mid.y, e.mid.z), at).Dot(n))); o = {at.X(), at.Y(), at.Z()}; d = {n.X() * k, n.Y() * k, n.Z() * k};
        } else bad("This feature has no handle");
        int b = num(f->p, "body"); if (!b && f->p.contains("now")) b = num(f->p["now"], "body"); if (!b) b = f->id;
        noStretch(*r, doc_, f->id, b); const gp_Trsf t = movedAfter(*r, f->id, b); o = movedPoint(o, t); d = movedDir(d, t);
        return {{"origin", {o.x, o.y, o.z}}, {"direction", {d.x, d.y, d.z}}, {"value", x}, {"field", field}, {"scale", 1 / std::fabs(t.ScaleFactor())}};
    }
    if (cmd == "import.reload") {   // Reads the file of an import again. The later features stay.
        auto* f = doc_.find(num(c, "feature")); if (!f || f->type != "import") bad("Select an import");
        const std::string path = text(c, "path"); if (!canImport(extensionOf(path))) bad("The app cannot import this type of file"); if (!std::ifstream(path, std::ios::binary)) bad("The app cannot read the file");
        if (extensionOf(path) == "vrcad") {   // The changed values stay if the names still exist.
            f->part = readPart(path); f->solid = nullptr; if (f->p.contains("set")) { json s = json::object(); for (auto& v : f->part->doc().vars) if (f->p["set"].contains(v.name)) s[v.name] = f->p["set"][v.name]; if (s.empty()) f->p.erase("set"); else f->p["set"] = s; }
        } else { f->solid = std::make_shared<Imported>(path, ""); f->part = nullptr; f->p.erase("set"); }
        f->p["file"] = path.substr(path.find_last_of('/') + 1); return json::object();
    }
    if (cmd == "solid.set") {   // The name, the color, the visibility and the print side of a solid
        auto r = result(); const int id = num(c, "body"); auto it = r->bodies.find(id); if (it == r->bodies.end()) bad("The body does not exist");
        json o = doc_.solids.value(std::to_string(id), json::object());
        for (auto* k : {"name", "color", "hidden", "material", "density"}) if (c.contains(k)) o[k] = c[k];
        if (c.contains("print_face")) {
            o.erase("print"); if (int f = num(c, "print_face")) { if (!faceInfo(it->second.shape, f).planar) bad("Select a flat face"); o["print"] = {{"sig", sig(faceSig(it->second.shape, f))}, {"t", trsfJson(r->shown ? moveOf(r->moves[r->shown - 1], id) : gp_Trsf())}}; }
        }
        o = solidLook(o); if (o.empty()) doc_.solids.erase(std::to_string(id)); else doc_.solids[std::to_string(id)] = o; return json::object();
    }
    if (cmd == "solid.show") {   // Shows all solids, or only one
        auto r = result(); const int only = num(c, "body"); if (only && !r->bodies.count(only)) bad("The body does not exist");
        for (auto& [id, b] : r->bodies) { json o = doc_.solids.value(std::to_string(id), json::object()); o.erase("hidden"); if (only && id != only) o["hidden"] = true; if (o.empty()) doc_.solids.erase(std::to_string(id)); else doc_.solids[std::to_string(id)] = o; }
        return json::object();
    }
    if (cmd.rfind("joint.", 0) == 0) return jointCmd(cmd.substr(6), c);
    if (cmd == "touch.stop") { touch_.clear(); return json::object(); }
    if (cmd == "touch.state") { const TouchResult q = touch_.result(false); json l = json::array(); for (auto& p : q.pairs) l.push_back({p.first, p.second}); return {{"serial", q.serial}, {"running", q.running}, {"pairs", l}}; }
    if (cmd.rfind("plate.", 0) == 0) return plateCmd(cmd.substr(6), c);
    if (cmd.rfind("sculpture.", 0) == 0) return sculptureCmd(cmd.substr(10), c);
    if (cmd.rfind("picture.", 0) == 0) return pictureCmd(cmd.substr(8), c);
    if (cmd == "scan.set") { doc_.scan = scanLink(c); return json::object(); }
    if (cmd == "history.marker") {   // The features after this feature do not have an effect.
        const int id = num(c, "feature"); if (id && !doc_.find(id)) bad("The feature does not exist");
        doc_.marker = id; doc_.show(doc_.visible()); if (hidden(active_)) active_ = 0;
        return json::object();
    }
    if (cmd.rfind("feature.", 0) == 0) return featureCmd(cmd.substr(8), c);
    if (cmd == "new") { doc_ = Document(); active_ = 0; solve_.clear(); solvedBefore_.clear(); return json::object(); }
    if (cmd == "eval") { double v; std::string e; if (!evalExpr(text(c, "expr"), vars(), v, e)) bad(e); return {{"value", v}}; }
    if (cmd == "save") {
        const std::string path = text(c, "path");
        if (!flag(c, "background")) { writeEnd(); writeDocument(doc_, path); return json::object(); }
        std::string before; { std::lock_guard<std::mutex> l(writeLock_); before.swap(writeError_); }
        writeLater(path); return {{"last_error", before}};
    }
    if (cmd == "load") {
        writeEnd();   // The file can be one that the app still writes.
        std::ifstream f(text(c, "path"), std::ios::binary); if (!f) bad("The app cannot read the file");
        json j = json::parse(f, nullptr, false); if (j.is_discarded()) bad("The file is damaged");
        try { doc_ = documentFromJson(j); } catch (const std::exception&) { bad("The file is damaged"); }
        active_ = 0; solve_.clear(); solvedBefore_.clear(); return json::object();
    }
    if (cmd == "export" || cmd == "export_stl" || cmd == "export_step" || cmd == "export_3mf") {
        const std::string path = text(c, "path"), format = cmd == "export" ? extensionOf(path) : cmd.substr(7);
        if (format == "dxf" && num(c, "face")) {   // The outline and the holes of a flat face
            auto r = waitShort(5); auto it = r->bodies.find(num(c, "body")); if (it == r->bodies.end()) bad("The body does not exist");
            writeDxf(faceDrawing(it->second.shape, num(c, "face")), path); return json::object();
        }
        if (format == "dxf") { auto* f = doc_.find(num(c, "sketch", active_)); if (!f || !f->sketch) bad("Select a sketch. A DXF file contains one sketch"); writeDxf(*f->sketch, path); return json::object(); }
        auto r = waitShort(5); Named v; int b = num(c, "body");
        absorb(); Colors colors; bool turn = false; std::vector<int> ids;
        const std::vector<int> skip = c.contains("skip") ? c["skip"].get<std::vector<int>>() : std::vector<int>();   // Solids that are a part of an object in "meshes"
        for (auto& [id, x] : r->bodies) if ((!b || b == id) && std::find(skip.begin(), skip.end(), id) == skip.end()) {
            const json k = doc_.solids.value(std::to_string(id), json::object()); std::string name = text(k, "name"); if (name.empty()) name = "Body" + std::to_string(id);
            v.push_back({name, x.shape}); colors.push_back(text(k, "color")); ids.push_back(id); turn |= k.contains("print");
        }
        const bool forPrint = format == "stl" || format == "3mf" || format == "obj";
        // Sculptures, and solids that are combined with sculptures. The library in sculpt/ writes each object to a PLY file. "body" is the solid in it that gives the print side.
        std::vector<NamedMesh> meshes; std::vector<int> meshIds;
        if (c.contains("meshes") && !c["meshes"].empty()) {
            if (format == "step" || format == "iges" || format == "brep") bad("This type of file cannot contain a sculpture. Use STL, 3MF, OBJ, PLY or GLB");
            for (auto& m : c["meshes"]) {
                TriMesh all = readPly(text(m, "path"));
                if (auto it = r->bodies.find(num(m, "body")); forPrint && it != r->bodies.end() && doc_.solids.value(std::to_string(it->first), json::object()).contains("print")) {
                    moveMesh(all, printTurn(it->first, it->second.shape)); turn = true;
                }
                meshes.push_back({text(m, "name"), text(solidLook(m), "color"), std::move(all)}); meshIds.push_back(num(m, "body") ? num(m, "body") : num(m, "id"));
            }
        }
        if (v.empty() && meshes.empty()) bad("There is no body to export");
        if (flag(c, "plate") && forPrint) {   // The places on the print plate, with all copies. An object without a place goes to the right of the others.
            double right = 0; size_t corners = 0; Named on; Colors onColors; std::vector<NamedMesh> onMeshes; std::vector<Vec3> lo(v.size() + meshes.size()), hi(lo.size());
            for (size_t i = 0; i < v.size(); ++i) { v[i].second = movedShape(v[i].second, printTurn(ids[i], v[i].second)); exactBounds(v[i].second, lo[i], hi[i]); }
            for (size_t i = 0; i < meshes.size(); ++i) boxOf(meshes[i].mesh, lo[v.size() + i], hi[v.size() + i]);
            auto key = [&](size_t i) { return std::to_string(i < v.size() ? ids[i] : meshIds[i - v.size()]); };
            for (size_t i = 0; i < lo.size(); ++i) if (doc_.plate.contains(key(i))) for (auto& p : doc_.plate[key(i)]) right = std::max(right, p[0].get<double>() + std::hypot(hi[i].x - lo[i].x, hi[i].y - lo[i].y) / 2 + 5);
            for (size_t i = 0; i < lo.size(); ++i) {
                json places = doc_.plate.contains(key(i)) ? doc_.plate[key(i)] : json::array({{right + (hi[i].x - lo[i].x) / 2, (hi[i].y - lo[i].y) / 2, 0}}); if (!doc_.plate.contains(key(i))) right += hi[i].x - lo[i].x + 5;
                for (size_t n = 0; n < places.size(); ++n) {
                    const gp_Trsf t = placeOf(lo[i], hi[i], places[n][0], places[n][1], places[n][2]); const std::string more = n ? " (" + std::to_string(n + 1) + ")" : "";
                    if (i < v.size()) { on.push_back({v[i].first + more, movedShape(v[i].second, t)}); onColors.push_back(colors[i]); continue; }
                    NamedMesh m = meshes[i - v.size()]; if ((corners += m.mesh.tri.size()) > 15000000) bad("The file is too large. Use fewer copies of the sculpture");
                    m.name += more; moveMesh(m.mesh, t); onMeshes.push_back(std::move(m));
                }
            }
            if (on.empty() && onMeshes.empty()) bad("The print plate is empty");
            writeSolids(on, format, path, onColors, onMeshes); return json::object();
        }
        if (turn && forPrint) {   // The print side goes to Z = 0. Two solids or more go in a line, because a turned solid can touch a different one.
            double x = 0;
            for (size_t i = 0; i < v.size(); ++i) {
                TopoDS_Shape& s = v[i].second; s = movedShape(s, printTurn(ids[i], s));
                Vec3 lo, hi; exactBounds(s, lo, hi); gp_Trsf t; t.SetTranslation(v.size() + meshes.size() > 1 ? gp_Vec(x - lo.x, -(lo.y + hi.y) / 2, -lo.z) : gp_Vec(0, 0, -lo.z)); s = movedShape(s, t); x += hi.x - lo.x + 5;
            }
        }
        if (turn && forPrint) for (auto& m : meshes) {   // In the same line, after the solids
            double x = 0; for (auto& q : v) { Vec3 lo, hi; exactBounds(q.second, lo, hi); x = std::max(x, hi.x + 5); } for (auto& o : meshes) { if (&o == &m) break; for (auto& p : o.mesh.pos) x = std::max(x, p.x + 5); }
            Vec3 lo{1e300, 1e300, 1e300}, hi{-1e300, -1e300, -1e300}; for (auto& p : m.mesh.pos) { lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)}; hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)}; }
            const bool one = v.size() + meshes.size() == 1; for (auto& p : m.mesh.pos) p = {one ? p.x : p.x - lo.x + x, one ? p.y : p.y - (lo.y + hi.y) / 2, p.z - lo.z};
        }
        writeSolids(v, format, path, colors, meshes); return json::object();
    }
    if (cmd == "import") {
        const std::string path = text(c, "path"), format = extensionOf(path);
        if (format == "dxf" || format == "svg") {   // Curves for the open sketch, or for a new sketch
            json r = json::object(); if (!active_) { json b = c; b["cmd"] = "sketch.begin"; r = dispatch(b); }
            json d = dispatch({{"cmd", "sketch.import"}, {"path", path}, {"shape", flag(c, "shape")}}); r["ids"] = d["ids"]; if (d.contains("skipped")) r["skipped"] = d["skipped"]; r["sketch"] = active_; return r;
        }
        if (!canImport(format)) bad("The app cannot import this type of file");
        if (!std::ifstream(path, std::ios::binary)) bad("The app cannot read the file");
        Feature f; f.type = "import"; if (format == "vrcad") f.part = readPart(path); else f.solid = std::make_shared<Imported>(path, "");   // The worker reads the file of a different program.
        f.id = doc_.nextId++; if (c.contains("set")) setValues(f, c["set"]);
        size_t s = path.find_last_of('/') + 1, e = path.find_last_of('.'); f.name = text(c, "name", path.substr(s, e - s)); if (f.name.empty()) f.name = "Import";
        f.p["op"] = text(c, "op", "new"); f.p["scale"] = text(c, "scale", "1"); for (auto* k : {"rx", "ry", "rz"}) f.p[k] = text(c, k, "0");
        if (c.contains("at")) f.p["at"] = c["at"];
        f.p["file"] = path.substr(s);
        if (num(c, "body")) f.p["body"] = num(c, "body"); else if (f.p["op"] != "new") f.p["auto_body"] = true;
        checkFeature(f); doc_.insert(f); return {{"feature", f.id}, {"name", f.name}};
    }
    if (cmd == "pins.info") {   // The cut face of a split and the places of its pins, for the interface
        auto r = result(); const Feature* f = doc_.find(num(c, "feature")); if (!f) bad("The feature does not exist"); const int k = f->type == "pins" ? num(f->p, "split") : f->id; const bool lid = f->type == "lid";
        auto cut = r->cuts.find(k); if (cut == r->cuts.end()) bad(lid ? "The lid has no screws" : "Pins need a split that keeps the two sides and has a flat cut");
        gp_Ax3 a = cut->second.plane; const TopoDS_Shape face = cutFace(cut->second.solid, a); const gp_Trsf t = movedAfter(*r, k, cut->second.back);
        const Mesh m = tessellate(face, displayAccuracy(diagonal(face))); json tri = json::array(), at = json::array(); auto flat = [&](int i) { const gp_Vec v(a.Location(), gp_Pnt(m.pos[3 * (size_t)i], m.pos[3 * (size_t)i + 1], m.pos[3 * (size_t)i + 2])); tri.push_back(v.Dot(a.XDirection())); tri.push_back(v.Dot(a.YDirection())); }; for (int i : m.tri) flat(i);
        if (f->type == "pins" || lid) { if (f->p.contains("places") && f->p["places"].is_array()) at = f->p["places"]; else if (f->p.contains("now") && f->p["now"].contains("places")) at = f->p["now"]["places"]; }
        a.Transform(t); return {{"split", k}, {"origin", jv(a.Location().XYZ())}, {"x", jv(a.XDirection().XYZ())}, {"y", jv(a.YDirection().XYZ())}, {"normal", jv(a.Direction().XYZ())}, {"face", tri}, {"places", at}};
    }
    if (cmd == "fit.start") {   // Where the solids overlap, and where the gap is too small
        auto r = result(); std::vector<FitPart> parts; std::vector<int> l = ints(c, "bodies"); double gap = 0;
        if (l.empty()) for (auto& [id, b] : r->bodies) if (!doc_.solids.value(std::to_string(id), json::object()).value("hidden", false)) l.push_back(id);
        std::sort(l.begin(), l.end()); l.erase(std::unique(l.begin(), l.end()), l.end()); if (l.size() < 2) bad("Select two solids or more");
        for (int id : l) { auto b = r->bodies.find(id); if (b == r->bodies.end()) bad("The body does not exist"); parts.push_back({id, b->second.shape}); }
        if (c.contains("gap")) { if (c["gap"].is_number()) gap = c["gap"]; else gap = value(c, "gap", vars()); } if (!(gap >= 0 && gap <= 100)) bad("The smallest gap must be from 0 to 100 mm");
        const int n = (int)parts.size(); fit_.start(std::move(parts), gap); return {{"total", n * (n - 1) / 2}};
    }
    if (cmd == "fit.stop") { if (flag(c, "clear")) fit_.clear(); else fit_.stop(); return json::object(); }
    if (cmd == "fit.state") {
        const FitState s = fit_.state(); json l = json::array(); static const char* kinds[] = {"overlap", "gap", "unknown"};
        for (auto& p : s.pairs) l.push_back({{"a", p.a}, {"b", p.b}, {"kind", kinds[p.kind]}, {"volume", p.volume}, {"gap", p.gap}, {"at", {p.at.x, p.at.y, p.at.z}}});
        return {{"running", s.running}, {"done", s.done}, {"total", s.total}, {"pairs", l}};
    }
    if (cmd == "thin.start") {   // The walls that are too thin for a 3D printer
        auto r = result(); std::vector<ThinPart> parts; std::vector<int> l = ints(c, "bodies"); const double limit = value(c, "limit", vars());
        if (!(limit >= 0.01 && limit <= 100)) bad("The smallest wall must be from 0.01 to 100 mm");
        if (!c.contains("bodies")) for (auto& [id, b] : r->bodies) if (!doc_.solids.value(std::to_string(id), json::object()).value("hidden", false)) l.push_back(id);
        std::sort(l.begin(), l.end()); l.erase(std::unique(l.begin(), l.end()), l.end());
        for (int id : l) { auto b = r->bodies.find(id); if (b == r->bodies.end()) bad("The body does not exist"); parts.push_back({id, b->second.shape, ""}); }
        if (c.contains("files")) for (auto& f : c["files"]) { const std::string path = text(f, "path"); if (path.empty()) bad("The file does not exist"); parts.push_back({num(f, "id"), {}, path}); }   // Sculptures
        if (parts.empty()) bad("There is no visible solid and no visible sculpture");
        const int n = (int)parts.size(); thin_.start(std::move(parts), limit); return {{"total", n}};
    }
    if (cmd == "thin.stop") { if (flag(c, "clear")) thin_.clear(); else thin_.stop(); return json::object(); }
    if (cmd == "thin.state") {
        const ThinState s = thin_.state(); json l = json::array(); static const char* kinds[] = {"good", "thin", "none", "unknown"};
        for (auto& o : s.objects) l.push_back({{"id", o.id}, {"solid", o.solid}, {"kind", kinds[o.kind]}, {"wall", o.wall}, {"area", o.area}, {"at", {o.at.x, o.at.y, o.at.z}}, {"n", {o.n.x, o.n.y, o.n.z}}});
        return {{"running", s.running}, {"progress", s.progress}, {"total", s.total}, {"objects", l}};
    }
    if (cmd == "measure") {
        auto r = result(); int b = num(c, "body"); if (!b && !r->bodies.empty()) b = r->bodies.rbegin()->first;
        auto it = r->bodies.find(b); if (it == r->bodies.end()) bad("The body does not exist");
        Vec3 a, z; exactBounds(it->second.shape, a, z);
        Vec3 m; const double v = exactVolume(it->second.shape, &m); return {{"volume", v}, {"center", {m.x, m.y, m.z}}, {"min", {a.x, a.y, a.z}}, {"max", {z.x, z.y, z.z}}};
    }
    if (cmd == "part_info") {   // For the message before an export: the full size, and the number of pieces
        auto r = result(); const int b = num(c, "body"); if (b && !r->bodies.count(b)) bad("The body does not exist");
        int n = 0; Vec3 lo, hi;
        for (auto& [id, s] : r->bodies) if (!b || id == b) for (TopExp_Explorer e(s.shape, TopAbs_SOLID); e.More(); e.Next()) {
            Vec3 a, z; exactBounds(e.Current(), a, z);
            lo = n ? Vec3{std::min(lo.x, a.x), std::min(lo.y, a.y), std::min(lo.z, a.z)} : a; hi = n++ ? Vec3{std::max(hi.x, z.x), std::max(hi.y, z.y), std::max(hi.z, z.z)} : z;
        }
        json o = {{"solids", n}}; if (n) { o["min"] = {lo.x, lo.y, lo.z}; o["max"] = {hi.x, hi.y, hi.z}; } return o;
    }
    if (cmd == "measure_between") {   // The shortest distance and the angle between two faces or edges
        auto r = result(); const TopoDS_Shape* s[2]; Item i[2]; const char* n[] = {"a", "b"};
        for (int k = 0; k < 2; ++k) {
            if (!c.contains(n[k]) || !c[n[k]].is_object()) bad("Select two faces or edges");
            const json& q = c[n[k]]; auto it = r->bodies.find(num(q, "body")); if (it == r->bodies.end()) bad("The body does not exist");
            s[k] = &it->second.shape; i[k] = {num(q, "face"), num(q, "edge")};
        }
        Between m = between(*s[0], i[0], *s[1], i[1]);
        json o = {{"distance", m.distance}, {"points", {{m.a.x, m.a.y, m.a.z}, {m.b.x, m.b.y, m.b.z}}}}; if (m.hasAngle) o["angle"] = m.angle;
        return o;
    }
    if (cmd == "face.handle") return faceHandle(num(c, "body"), num(c, "face"));
    if (cmd == "face_info") {
        auto r = result(); auto it = r->bodies.find(num(c, "body")); if (it == r->bodies.end()) bad("The body does not exist");
        FaceInfo f = faceInfo(it->second.shape, num(c, "face"));
        json radius = itemInfo(it->second.shape, {num(c, "face"), 0}).radius;
        json centers = json::array(); for (auto& q : roundCenters(it->second.shape, num(c, "face"))) centers.push_back({q.x, q.y, q.z});
        return {{"feature", madeBy(*r, it->first, {num(c, "face"), 0})}, {"radius", radius}, {"centers", centers}, {"xdir", {f.xdir.x, f.xdir.y, f.xdir.z}}, {"planar", f.planar}, {"kind", f.kind}, {"area", f.area}, {"origin", {f.origin.x, f.origin.y, f.origin.z}}, {"normal", {f.normal.x, f.normal.y, f.normal.z}}};
    }
    if (cmd == "edge_group") {
        auto r = result(); auto it = r->bodies.find(num(c, "body")); if (it == r->bodies.end()) bad("The body does not exist");
        const std::vector<int> e = ints(c, "edges");
        return {{"edges", e.empty() ? sharpEdges(it->second.shape, num(c, "face")) : smoothChain(it->second.shape, e)}};
    }
    if (cmd == "pipe.line") return pipeLine(c);
    if (cmd == "fill.preview") return fillPreview(c);
    if (cmd == "screw_sizes") {
        json a = json::array(); for (auto& s : kScrews) a.push_back({{"screw", s.name}, {"fine", s.fine}, {"normal", s.normal}, {"coarse", s.coarse}, {"thread", s.thread}, {"counterbore", s.bore}, {"countersink", s.sink}, {"nut", s.nut}, {"nut_depth", s.nutHeight}, {"insert", s.insert}, {"insert_outside", s.insertOutside}, {"insert_short", s.insertShort}, {"insert_long", s.insertLong}});
        return {{"sizes", a}};
    }
    if (cmd == "mesh.read") {   // The user repairs the triangles of a file.
        const std::string path = text(c, "path"); if (!std::ifstream(path, std::ios::binary)) bad("The app cannot read the file");
        const double scale = c.contains("scale") ? value(c, "scale", vars()) : 1, most = num(c, "most", 6000); if (!(scale >= 1e-4 && scale <= 1e4)) bad("The scale must be from 0.0001 to 10000"); if (!(most >= 4 && most <= 20000)) bad("The number of triangles must be from 4 to 20000");
        return readCage(path, scale, (size_t)most);
    }
    if (cmd == "mesh.get") { const Feature* f = doc_.find(num(c, "feature")); if (!f || !f->cage) bad("Select a mesh"); json r = cageJson(*f->cage, false); r["smooth"] = num(f->p, "smooth"); return r; }
    if (cmd == "face_features") {
        auto r = result(); auto it = r->bodies.find(num(c, "body")); if (it == r->bodies.end()) bad("The body does not exist");
        return {{"features", facesMadeBy(*r, it->first)}};
    }
    if (cmd == "edge_info") {
        auto r = result(); auto it = r->bodies.find(num(c, "body")); if (it == r->bodies.end()) bad("The body does not exist");
        EdgeSig e = edgeSig(it->second.shape, num(c, "edge")); ItemInfo i = itemInfo(it->second.shape, {0, num(c, "edge")}); return {{"feature", madeBy(*r, it->first, {0, num(c, "edge")})}, {"kind", i.kind}, {"radius", i.radius}, {"length", e.length}, {"middle", {e.mid.x, e.mid.y, e.mid.z}}};
    }
    if (cmd == "var.set") {
        std::string n = text(c, "name"), e = text(c, "expr"); if (!validName(n)) bad("Use letters, numbers and _ for the name");
        auto it = std::find_if(doc_.vars.begin(), doc_.vars.end(), [&](auto& v) { return v.name == n; });
        if (it == doc_.vars.end() && sizeOwner(n)) bad("This name is in use"); if (it == doc_.vars.end()) doc_.vars.push_back({n, e}); else it->expr = e;
        resolveSketches(); return {{"value", vars().at(n)}};
    }
    if (cmd == "var.rename") {
        std::string a = text(c, "name"), b = text(c, "new_name"); if (!validName(b)) bad("Use letters, numbers and _ for the name");
        bool found = false; for (auto& v : doc_.vars) { if (v.name == b && a != b) bad("This name is in use"); found |= v.name == a; }
        if (!found) bad("Unknown variable: " + a); if (a != b && sizeOwner(b)) bad("This name is in use");
        renameAll(a, b); return json::object();
    }
    if (cmd == "var.delete") {
        std::string n = text(c, "name"); auto it = std::find_if(doc_.vars.begin(), doc_.vars.end(), [&](auto& v) { return v.name == n; });
        if (it == doc_.vars.end()) bad("Unknown variable: " + n);
        doc_.vars.erase(it); mustBeFree(n); return json::object();
    }
    bad("Unknown command: " + cmd);
}

constexpr int kSolidId = 1 << 30;   // The id of the first edge in solidEdges()
const Session::SolidEdges& Session::solidEdges() {
    auto r = result(); SolidEdges& e = solidEdges_;   // Do not wait: the snap operates for each picture on the display.
    auto at = std::find_if(r->steps.begin(), r->steps.end(), [&](auto& k) { return k.first == active_; });
    if (at == r->steps.end() || !r->planes.count(active_)) { if (e.sketch != active_) e = {}; return e; }
    const gp_Ax3& p = r->planes.at(active_);
    auto same = [&] {
        if (e.sketch != active_ || e.bodies.size() != at->second.size() || e.plane.Location().Distance(p.Location()) > 1e-9 || !e.plane.Direction().IsEqual(p.Direction(), 1e-12) || !e.plane.XDirection().IsEqual(p.XDirection(), 1e-12)) return false;
        for (auto& [id, s] : at->second) if (auto it = e.bodies.find(id); it == e.bodies.end() || !it->second.IsSame(s)) return false;
        return true;
    };
    if (same()) return e;
    e = {}; e.sketch = active_; e.plane = p; e.bodies = at->second;
    for (bool on : {true, false}) {   // If no edge is on the plane, use all edges.
        for (auto& [id, s] : e.bodies) for (auto& [n, g] : projectEdges(s, p, on)) { g.id = kSolidId + (int)e.geos.size(); e.geos.push_back(std::move(g)); e.source.push_back({id, n}); }
        if (!e.geos.empty()) break;
    }
    return e;
}
const std::vector<Area>& Session::areasNow(const std::shared_ptr<const Sketch>& s) {   // The interface asks for the areas, then makes a feature from them. Thus calculate them one time.
    if (areas_.first != s) { areas_.second = sketchAreas(*s, basePlane("XY")); areas_.first = s; }
    return areas_.second;
}
// ---------------------------------------------------------------- The plane of a sketch
// Puts the fields for the plane into f.p. "change": f is a finished sketch, and only the solids before it are available.
gp_Ax3 Session::setPlane(Feature& f, const json& c, bool change, bool look) {
    auto r = result(); std::map<int, TopoDS_Shape> b; Moves moves; const char* late = "This plane is from a feature after the sketch. Move the sketch behind that feature in the history first";
    if (change) {
        auto at = std::find_if(r->steps.begin(), r->steps.end(), [&](auto& q) { return q.first == f.id; }); if (at == r->steps.end()) bad("The solid is not ready. Try again");
        if (at != r->steps.begin()) { b = std::prev(at)->second; moves = r->moves[size_t(at - r->steps.begin()) - 1]; }
    } else { for (auto& [i, q] : r->bodies) b[i] = q.shape; if (r->shown) moves = r->moves[r->shown - 1]; }
    // The solid that the user sees, and the solid that the sketch can use. They are different if a feature after the sketch changes the solid.
    auto body = [&](const char* on = "body") -> std::pair<const TopoDS_Shape&, const TopoDS_Shape&> {
        auto it = r->bodies.find(num(c, on)); if (it == r->bodies.end()) bad("The body does not exist"); auto q = b.find(it->first); if (q == b.end()) bad(late); return {it->second.shape, q->second};
    };
    auto item = [&](const char* k, bool face, const char* on = "body") {
        auto [seen, now] = body(on); const int i = num(c, k); if (seen.IsSame(now)) return i;
        EdgeSig e = face ? faceSig(seen, i) : edgeSig(seen, i); e.count = 0; const int n = face ? findFace(now, e) : findEdge(now, e); if (!n) bad(late);
        // The search also accepts an element at a different place. Here it must be on the same plane or the same line.
        gp_Vec d; if (face) { const FaceInfo x = faceInfo(seen, i), y = faceInfo(now, n); const gp_Vec u(x.normal.x, x.normal.y, x.normal.z), w(y.normal.x, y.normal.y, y.normal.z); if (x.kind != y.kind || (u - w).Magnitude() > 1e-6) bad(late);
            if (gp_Ax1 s, t; !x.planar && axisOf(seen, Item{i, 0}, s) && axisOf(now, Item{n, 0}, t) && !s.IsCoaxial(t, 1e-6, 1e-4)) bad(late);
            d = u * u.Dot(gp_Vec(x.origin.x - y.origin.x, x.origin.y - y.origin.y, x.origin.z - y.origin.z)); }
        else { const EdgeSig x = edgeSig(seen, i), y = edgeSig(now, n); const gp_Vec u(x.dir.x, x.dir.y, x.dir.z), w(y.dir.x, y.dir.y, y.dir.z); if (x.kind != y.kind || u.Crossed(w).Magnitude() > 1e-6) bad(late); d = u.Crossed(gp_Vec(x.mid.x - y.mid.x, x.mid.y - y.mid.y, x.mid.z - y.mid.z)); }
        if (d.Magnitude() > 1e-4) bad(late); return n;
    };
    std::optional<gp_Pnt> at; if (c.contains("at")) { auto& q = c["at"]; if (!q.is_array() || q.size() != 3 || !q[0].is_number() || !q[1].is_number() || !q[2].is_number()) bad("The position must have three values"); at = gp_Pnt(q[0], q[1], q[2]); }
    const bool place = !change || c.contains("points") || num(c, "face") || num(c, "across") || c.contains("plane");
    if (place) {
        for (auto* k : {"plane", "offset", "angle", "axis", "points", "corners", "corner_body", "frame", "face_sig", "face_body", "cap", "cap_end", "edge_sig", "edge_body", "mid_sig", "mid_body", "round", "across", "across_end", "across_sig", "across_body", "across_sketch", "chord", "start", "turn", "over"}) f.p.erase(k);
        if (f.p.contains("now")) for (auto* k : {"face_sig", "edge_sig", "mid_sig", "across_sig", "chord", "corners", "t0", "cap0"}) f.p["now"].erase(k);
    }
    if (c.contains("points")) {   // With "body", they are corners of the solid, and the plane follows them.
        if (!c["points"].is_array() || c["points"].size() != 3) bad("Select three points");
        for (auto& q : c["points"]) for (int i : {0, 1, 2}) if (!q.at(i).is_number()) bad("Select three points");
        if (int k = num(c, "body")) {
            auto [seen, now] = body(); f.p["corner_body"] = k; f.p["corners"] = json::array();
            for (auto& q : c["points"]) { Corner x = cornerNear(seen, {q[0], q[1], q[2]}); x.a.count = x.b.count = seen.IsSame(now) ? x.a.count : 0; if (!seen.IsSame(now)) { const Vec3 p = x.p; if (!findCorner(now, x) || std::hypot(p.x - x.p.x, p.y - x.p.y, p.z - x.p.z) > 1e-4) bad(late); } f.p["corners"].push_back(cornerJson(x)); }
        } else f.p["points"] = c["points"];
    } else if (const int id = num(c, "across")) {   // Across the end of an edge or of a curve of a sketch
        TopoDS_Shape edge;
        if (const int on = num(c, "across_sketch")) {
            const Feature* q = nullptr; for (size_t i = 0, m = doc_.visible(); i < m && doc_.features[i].id != f.id; ++i) if (doc_.features[i].id == on) q = &doc_.features[i];
            if (!q || !q->sketch) bad(doc_.find(on) ? late : "The sketch does not exist"); auto k = r->planes.find(on); if (k == r->planes.end()) bad("The solid is not ready. Try again");
            edge = sketchCurve(*q->sketch, id, k->second); f.p["across_sketch"] = on; f.p["across"] = id;
        } else { const int n = item("across", false); edge = subEdge(body().second, n); f.p["across_sig"] = sig(edgeSig(body().second, n)); f.p["across_body"] = num(c, "body"); }
        int end = num(c, "end", 1); if (end != 1 && end != 2) bad("The end must be 1 or 2");
        if (at && !c.contains("end") && at->Distance(curveEnd(edge, true).at) < at->Distance(curveEnd(edge, false).at) - 1e-9) end = 2;
        const CurveEnd e = curveEnd(edge, end == 2); f.p["across_end"] = end;
        if (!num(c, "across_sketch")) {
            f.p["chord"] = jv(e.chord.XYZ()); const bool up = std::fabs(e.in.Z()) > 0.9 * e.in.Magnitude();   // Y goes up. On a horizontal plane, X agrees with the X axis of the model.
            const gp_Vec x = up ? gp_Vec(1, 0, 0) - e.in * e.in.X() : gp_Vec(0, 0, 1).Crossed(e.in); f.p["frame"] = frameJson(gp_Ax3(e.at, gp_Dir(e.in), gp_Dir(x)));
        }
    } else if (num(c, "face") && !num(c, "face2") && !faceInfo(body().second, item("face", true)).planar) {   // On a round face
        const int n = item("face", true); const TopoDS_Shape& shape = body().second; const Vec3 q = at ? Vec3{at->X(), at->Y(), at->Z()} : Vec3{};
        const gp_Ax3 a = roundFrame(shape, n, at ? &q : nullptr); f.p["frame"] = frameJson(a); f.p["round"] = true; f.p["face_sig"] = sig(faceSig(shape, n)); f.p["face_body"] = num(c, "body");
        char t[40] = "0"; if (at) std::snprintf(t, sizeof t, "%.6g", angleOn(a, q)); f.p["angle"] = t;
    } else if (num(c, "face")) {
        const int n = item("face", true), id = num(c, "body"); const TopoDS_Shape& shape = body().second;
        FaceInfo i = faceInfo(shape, n); if (!i.planar) bad("Select a flat face");
        auto a3 = [](Vec3 v) { return json::array({v.x, v.y, v.z}); };
        f.p["frame"] = {{"o", a3(i.origin)}, {"n", a3(i.normal)}, {"x", a3(i.xdir)}};
        f.p["face_sig"] = sig(faceSig(shape, n)); f.p["face_body"] = id;
        if (num(c, "face2")) {   // The middle plane of two faces, also of two solids
            const char* on = num(c, "body2") ? "body2" : "body"; const int m = item("face2", true, on); const TopoDS_Shape& other = body(on).second;
            halfWay(fromFrame(f.p["frame"]), faceInfo(other, m)); f.p["mid_sig"] = sig(faceSig(other, m)); f.p["mid_body"] = num(c, on);
        }
        // If the end of a pad made this face, the sketch follows the pad. The pad must have changed this solid, and the face must be on its shape.
        auto made = [&](const Feature& q, const gp_Ax3& a, double h) {
            static const std::map<int, TopoDS_Shape> none; auto step = std::find_if(r->steps.begin(), r->steps.end(), [&](auto& k) { return k.first == q.id; }); if (step == r->steps.end()) return false;
            auto now = step->second.find(id); if (now == step->second.end()) return false;
            auto& old = step == r->steps.begin() ? none : std::prev(step)->second; if (auto k = old.find(id); k != old.end() && k->second.IsSame(now->second)) return false;
            const Feature* k = doc_.find(num(q.p, "sketch")); if (!k || !k->sketch) return false;
            try { return overProfile(shape, n, profileOf(q.p, *k->sketch, a, vars()), gp_Vec(a.Direction()) * h); } catch (const KernelError&) { return false; }
        };
        auto v = vars();
        for (size_t j = 0, m = f.p.contains("mid_sig") ? 0 : doc_.visible(); j < m; ++j) if (auto& q = doc_.features[j]; q.id == f.id) break; else if (q.type == "pad" && (!moves.count(id) || onlyHome(doc_, id, moves, r->planes)) && !q.suppressed && r->planes.count(num(q.p, "sketch")) && !toFace(q.p)) {
            gp_Ax3 a = r->planes.at(num(q.p, "sketch")); gp_Vec z(a.Direction()), w(i.normal.x, i.normal.y, i.normal.z);
            if (std::fabs(std::fabs(z.Dot(w)) - 1) > 1e-9) continue;
            double h = z.Dot(gp_Vec(a.Location(), gp_Pnt(i.origin.x, i.origin.y, i.origin.z))); const auto [lo, hi] = padEnds(q.p, v);
            if ((std::fabs(h - hi) < 1e-4 || std::fabs(h - lo) < 1e-4) && made(q, a, h)) { f.p["cap"] = q.id; f.p["cap_end"] = std::fabs(h - hi) < 1e-4; }
        }
    } else if (place) {
        std::string p = text(c, "plane", "XY"); if (p != "XY" && p != "XZ" && p != "YZ") bad("Unknown plane: " + p);
        f.p["plane"] = p;
    }
    if (c.contains("offset")) { f.p["offset"] = text(c, "offset"); value(f.p, "offset", vars(f.id)); }
    if (flag(f.p, "round")) { if (c.contains("angle")) { f.p["angle"] = text(c, "angle"); value(f.p, "angle", vars(f.id)); } }   // The place around the axis
    else if (c.contains("angle") && !f.p.contains("points") && !f.p.contains("corners") && !f.p.contains("across_end")) {
        f.p["angle"] = text(c, "angle"); std::string x = text(c, "axis", "X"); if (x != "X" && x != "Y") bad("The axis must be X or Y"); f.p["axis"] = x;
        if (num(c, "edge")) { const int e = item("edge", false); f.p["edge_sig"] = sig(edgeSig(body().second, e)); f.p["edge_body"] = num(c, "body"); f.p.erase("axis"); }
    }
    if (c.contains("turn")) { const double t = c["turn"].is_number() ? c["turn"].get<double>() : 1; if (t != 0 && t != 90 && t != 180 && t != 270) bad("The turn must be 0, 90, 180 or 270"); f.p.erase("turn"); if (t != 0) f.p["turn"] = (int)t; }
    if (c.contains("over")) { f.p.erase("over"); if (flag(c, "over")) f.p["over"] = true; }
    if (change || look || f.p.contains("angle") || f.p.contains("points") || f.p.contains("corners") || f.p.contains("mid_sig") || f.p.contains("across_end")) {   // Test the plane. The interface uses it until the solids are ready.
        json now = json::object(); gp_Ax3 a = sketchPlane(doc_, f, vars(f.id), r->planes, b, now, moves); f.p["start"] = frameJson(a); return a;
    }
    return {};
}
// Keeps the plane that the later features know. Refer to homeMove().
void Session::keepHome(Feature& f) {
    if (f.p.contains("home")) return;
    auto r = result(); auto it = r->planes.find(f.id); json h;
    if (it != r->planes.end()) h = frameJson(it->second);
    else for (auto* k : {"start", "frame"}) if (f.p.contains(k)) h = f.p[k];   // The plane is lost.
    if (!h.is_null()) f.p["home"] = h;
}
void Session::mayChange(const Feature& f) const {
    if (const Feature* q = f.p.contains("follows") ? doc_.find(num(f.p, "follows")) : nullptr) bad(f.name + " follows " + q->name + ". Change " + q->name + ", or make the copy independent");
}
// A copy that follows a sketch gets each change of it.
void Session::syncCopies() {
    for (auto& f : doc_.features) if (f.p.contains("follows")) {
        const Feature* q = doc_.find(num(f.p, "follows")); if (!q || !q->sketch) continue;
        auto& k = copies_[f.id]; if (k.first == q->sketch && k.second == f.sketch) continue;
        Sketch s = freeCopy(*q->sketch); if (sketchJson(s) != sketchJson(*f.sketch)) f.sketch = std::make_shared<Sketch>(std::move(s));
        k = {q->sketch, f.sketch};
    }
}

json Session::sketchCmd(const std::string& op, const json& c) {
    if (op == "wall") {   // The outline of a thin wall, for the display before the user makes the feature
        const Feature* f = doc_.find(num(c, "sketch")); if (!f || !f->sketch) bad("The sketch does not exist");
        json o = json::array(); for (auto& l : outlines(thinFace(*f->sketch, basePlane("XY"), value(c, "thin", vars(f->id)), thinSide(c)))) { json q = json::array(); for (V2 p : l) { q.push_back(p.x); q.push_back(p.y); } o.push_back(q); }
        return {{"lines", o}};
    }
    if (op == "areas") {   // The areas between the curves, with triangles for the display and for the pointer
        auto* f = doc_.find(num(c, "sketch") ? num(c, "sketch") : active_); if (!f || !f->sketch) bad("The sketch does not exist");
        const gp_Ax3 a = basePlane("XY"); const auto& all = areasNow(f->sketch); std::vector<int> on; json o = json::array(); bool lost = false;
        if (int id = num(c, "feature")) { auto* q = doc_.find(id); if (!q) bad("The feature does not exist"); if (q->p.contains("areas") && num(q->p, "sketch") == f->id) { auto v = areasOf(q->p); lost = !findAreas(all, *f->sketch, a, v, on); } }
        for (size_t i = 0; i < all.size(); ++i) {
            Mesh m = tessellate(all[i].face, displayAccuracy(diagonal(all[i].face))); json t = json::array(); for (int k : m.tri) { t.push_back(m.pos[3 * (size_t)k]); t.push_back(m.pos[3 * (size_t)k + 1]); }
            std::set<int> ids; for (int e : all[i].ref.edges) ids.insert(std::abs(e));
            o.push_back({{"at", {all[i].ref.at.x, all[i].ref.at.y}}, {"size", all[i].size}, {"curves", ids}, {"triangles", t}, {"selected", std::count(on.begin(), on.end(), (int)i) > 0}});
        }
        return {{"areas", o}, {"lost", lost}};
    }
    if (op == "preview_plane") {   // The plane that sketch.begin or sketch.set_plane makes, for the display. It changes nothing.
        Feature f; f.id = doc_.nextId; f.type = "sketch"; const int id = num(c, "sketch");
        if (id) { const Feature* q = doc_.find(id); if (!q || !q->sketch) bad("The sketch does not exist"); f = *q; }
        const gp_Ax3 a = setPlane(f, c, id != 0, true); json o = {{"origin", jv(a.Location().XYZ())}, {"normal", jv(a.Direction().XYZ())}, {"xdir", jv(a.XDirection().XYZ())}};
        if (flag(f.p, "round")) o["angle"] = f.p["angle"]; if (f.p.contains("across_end")) o["end"] = f.p["across_end"]; return o;
    }
    if (op == "begin") {
        Feature f; f.id = doc_.nextId++; f.type = "sketch"; f.sketch = std::make_shared<Sketch>();
        int n = 1; for (auto& x : doc_.features) n += x.type == "sketch"; f.name = "Sketch " + std::to_string(n);
        if (int from = num(c, "copy")) {   // A copy of a finished sketch on a different plane
            const Feature* q = doc_.find(from); if (!q || !q->sketch) bad("The sketch does not exist"); if (hidden(from)) bad("The sketch is after the marker in the history. Move the marker first");
            f.sketch = std::make_shared<Sketch>(freeCopy(*q->sketch)); f.name = "Copy of " + q->name; if (flag(c, "follow")) f.p["follows"] = from;
        }
        setPlane(f, c, false);
        const bool copy = num(c, "copy") != 0; doc_.insert(f); if (!copy) active_ = f.id;
        return {{"sketch", f.id}};
    }
    if (op == "open") { auto* f = doc_.find(num(c, "sketch")); if (!f || !f->sketch) bad("The sketch does not exist"); if (hidden(f->id)) bad("The sketch is after the marker in the history. Move the marker first"); mayChange(*f); active_ = f->id; return json::object(); }
    if (op == "set_plane") {   // Puts a finished sketch on a different plane
        Feature* f = doc_.find(num(c, "sketch")); if (!f || !f->sketch) bad("The sketch does not exist"); if (hidden(f->id)) bad("The sketch is after the marker in the history. Move the marker first");
        keepHome(*f); Feature q = *f; setPlane(q, c, true); *f = q; return json::object();
    }
    if (op == "release") { Feature* f = doc_.find(num(c, "sketch")); if (!f || !f->p.contains("follows")) bad("This sketch does not follow a different sketch"); f->p.erase("follows"); return json::object(); }
    if (op == "close") { active_ = 0; return json::object(); }
    Feature* f = doc_.find(op == "set_value" && num(c, "sketch") ? num(c, "sketch") : active_); if (!f || !f->sketch) bad("Open a sketch first");
    mayChange(*f);
    if (op == "snap") {
        V2 anchor; bool has = c.contains("anchor") && c["anchor"].is_array(); if (has) anchor = pt(c["anchor"]);
        // A pulled point must not connect to itself: not to its curve, and not to the curves that already end there.
        std::set<int> without;
        if (const json e = c.value("exclude", json()); e.is_object()) {
            std::set<std::pair<int, int>> same{{num(e, "geo"), num(e, "pos")}};
            for (size_t n = 0; n != same.size();) { n = same.size(); for (auto& k : f->sketch->cons) if ((k.type == Con::Coincident || k.type == Con::Tangent) && k.a.pos != Edge && k.b.pos != Edge) {
                const std::pair<int, int> a{k.a.geo, k.a.pos}, b{k.b.geo, k.b.pos}; if (same.count(a) || same.count(b)) { same.insert(a); same.insert(b); }
            } }
            for (auto& p : same) if (p.first > 0) without.insert(p.first);
        }
        std::vector<const Geometry*> list; for (auto& g : f->sketch->geos) if (!without.count(g.id)) list.push_back(&g);
        const SolidEdges* solid = flag(c, "solid") ? &solidEdges() : nullptr;
        if (solid) {
            std::vector<const Geometry*> copies; for (auto& g : f->sketch->geos) if (g.extBody && !g.isCorner()) copies.push_back(&g);
            for (size_t i = 0; i < solid->geos.size(); ++i) {   // The sketch can already contain a copy of the edge.
                const Geometry& g = solid->geos[i]; auto same = [&](const Geometry* q) { if (q->extBody != solid->source[i].first || q->type != g.type || q->pts.size() != g.pts.size()) return false; for (int k : {Start, End, Center}) if (V2 a = q->at(k), b = g.at(k); std::hypot(a.x - b.x, a.y - b.y) > 1e-6) return false; return true; };
                if (std::none_of(copies.begin(), copies.end(), same)) list.push_back(&g);
            }
        }
        json h = json::array();
        for (auto& x : f->sketch->snap(pt(c.at("point")), c.value("radius", 2.0), num(c, "mask", 511), c.value("grid", 0.0), has ? &anchor : nullptr, &list)) {
            const int n = x.ref.geo - kSolidId, m = x.geo2 - kSolidId;   // Not negative: an edge of a solid
            json r = jr(x.ref); r["kind"] = x.kind; if (x.geo2 && m < 0) r["geo2"] = x.geo2;
            if (n >= 0) { r["geo"] = 0; r["body"] = solid->source[n].first; r["edge"] = solid->source[n].second; }
            if (m >= 0) { r["body2"] = solid->source[m].first; r["edge2"] = solid->source[m].second; }
            h.push_back({{"kind", x.kind}, {"point", jp(x.p)}, {"ref", r}});
            if (n >= 0) { json l = json::array(); for (V2 q : solid->geos[n].polyline()) l.push_back(jp(q)); h.back()["line"] = std::move(l); }
        }
        return {{"hits", h}};
    }
    if (op == "extension") {   // What sketch.extend adds, for the display
        const auto e = f->sketch->extension(num(c, "geo"), pt(c.at("point"))); if (!e.found) return {{"line", json::array()}};
        json l = json::array(); for (V2 q : e.part.polyline()) l.push_back(jp(q));
        return {{"line", l}, {"pos", e.pos}, {"other", e.other}};
    }
    if (op == "guide") {
        auto g = f->sketch->guide(pt(c.at("from")), pt(c.at("to")), c.value("tolerance", 5.0), ints(c, "near"));
        if (!g.found) return {{"type", ""}};
        return {{"type", kCon[(int)g.type]}, {"geo", g.geo}, {"point", jp(g.p)}};
    }
    const auto old = f->sketch; Sketch s = *old; auto v = vars(f->id); json out = json::object();
    const size_t oldRedundant = solved(*f, v).redundant.size();
    Sketch::Wish wish;                // Constraints of a tool that the solver must examine first
    std::optional<SolveResult> now;   // The solver result for "s", if no change came after it.
    // Adds a constraint that the user did not ask for. Removes it if it is not necessary.
    auto soft = [&](Con t, Ref a, Ref b = {}, Ref k = {}) {
        Sketch q = s; q.addConstraint(t, a, b, k); SolveResult r = q.solve(v);
        if (r.ok && r.redundant.size() <= oldRedundant) { s = q; now = r; }
    };
    // A projected edge must not move.
    auto lock = [&](const Geometry& g) { fixGeo(s, g); };
    // Gives the guide line for an edge of a solid. It makes the copy if the sketch does not have it. 0: the edge does not exist.
    auto copyOf = [&](int body, int edge) {
        auto r = result(); auto at = std::find_if(r->steps.begin(), r->steps.end(), [&](auto& k) { return k.first == active_; });
        if (at == r->steps.end() || !r->planes.count(active_)) return 0;
        auto b = at->second.find(body); if (b == at->second.end()) return 0;
        for (auto& g : s.geos) if (g.extBody == body && !g.isCorner() && !g.isSection() && !g.cut && findEdge(b->second, g.ext) == edge) return g.id;
        Geometry g = projectEdge(b->second, edge, r->planes.at(active_)); g.id = s.nextId++; g.construction = true; g.extBody = body; g.ext = edgeSig(b->second, edge);
        s.geos.push_back(g); lock(g); now.reset(); return g.id;
    };
    // Connects the point or the curve "a" to the snap hit "r". "line" is the new line that ends there, or 0.
    auto connect = [&](Ref a, Ref r, int k, int g2, int line) {
        const Geometry* target = r.geo > 0 ? s.geo(r.geo) : nullptr;
        if (a.pos == Edge) { if (r.pos != Edge) soft(Con::PointOnObject, r, a); else if (k == SnapTangent || k == SnapQuadrant) soft(Con::Tangent, r, a); }
        else if (r.pos != Edge) soft(Con::Coincident, a, r);
        else if (k == SnapMid && target && target->type == Geo::Line) soft(Con::Symmetric, {r.geo, Start}, {r.geo, End}, a);
        else if (k == SnapTangent && line) soft(Con::Tangent, a, r);
        else {
            soft(Con::PointOnObject, a, r);
            if (k == SnapPerpendicular && line) soft(Con::Perpendicular, {line, Edge}, r);
            if (g2) soft(Con::PointOnObject, a, {g2, Edge});
        }
    };
    // The same for a snap hit of the interface. If the hit is on an edge of a solid, the sketch gets a copy of the edge.
    auto join = [&](Ref a, const json& q, int line) {
        Ref r{num(q, "geo"), num(q, "pos")}; int g2 = num(q, "geo2"); const Sketch before = s; const auto last = now;
        if (!r.geo && num(q, "body")) r.geo = copyOf(num(q, "body"), num(q, "edge"));
        if (!g2 && num(q, "body2")) g2 = copyOf(num(q, "body2"), num(q, "edge2"));
        if (!r.geo || (r.geo > 0 && !s.geo(r.geo)) || r.geo == a.geo) return;
        const size_t geos = s.geos.size(), cons = s.cons.size(); connect(a, r, num(q, "kind"), g2, line);
        if (s.cons.size() == cons && geos > before.geos.size()) { s = before; now = last; }   // The copy is not necessary.
    };
    if (op == "add") {
        std::string kind = text(c, "kind"); std::vector<V2> P; if (c.contains("points")) for (auto& q : c["points"]) P.push_back(pt(q));
        auto need = [&](size_t n) { if (P.size() < n) bad("More points are necessary"); };
        double radius = c.contains("radius") ? value(c, "radius", v) : 0;
        std::vector<int> ids; std::vector<Ref> at(P.size());  // Location of each input point on the new geometry.
        auto one = [&](int id) { if (!id) bad("The points are too near or on one line"); ids = {id}; };
        if (kind == "point") { need(1); one(s.addPoint(P[0])); at[0] = {ids[0], Start}; }
        else if (kind == "line") { need(2); one(s.addLine(P[0], P[1])); at[0] = {ids[0], Start}; at[1] = {ids[0], End}; }
        else if (kind == "rect" || kind == "rect_center") {
            need(2); V2 a = P[0]; if (kind == "rect_center") a = {2 * P[0].x - P[1].x, 2 * P[0].y - P[1].y};
            ids = s.addRect(a, P[1]); if (ids.empty()) bad("The rectangle is too small");
            at[1] = {ids[1], End};
            if (kind == "rect") at[0] = {ids[0], Start};
            else { int m = s.addPoint(P[0]); ids.push_back(m); s.addConstraint(Con::Symmetric, {ids[0], Start}, {ids[1], End}, {m, Start}); at[0] = {m, Start}; }
        } else if (kind == "circle") {
            need(1); if (P.size() > 1) radius = std::hypot(P[1].x - P[0].x, P[1].y - P[0].y);
            one(s.addCircle(P[0], radius)); at[0] = {ids[0], Center}; if (P.size() > 1) at[1] = {ids[0], Edge};
        } else if (kind == "circle3") { need(3); one(s.addCircle3(P[0], P[1], P[2])); for (int i = 0; i < 3; ++i) at[i] = {ids[0], Edge}; }
        else if (kind == "arc3") {
            need(3); one(s.addArc3(P[0], P[1], P[2])); V2 b = s.geo(ids[0])->at(Start);
            bool fwd = std::hypot(b.x - P[0].x, b.y - P[0].y) < std::hypot(b.x - P[2].x, b.y - P[2].y);
            at[0] = {ids[0], fwd ? Start : End}; at[1] = {ids[0], Edge}; at[2] = {ids[0], fwd ? End : Start};
        } else if (kind == "arc_center") {
            need(3); one(s.addArc(P[0], std::hypot(P[1].x - P[0].x, P[1].y - P[0].y), std::atan2(P[1].y - P[0].y, P[1].x - P[0].x), std::atan2(P[2].y - P[0].y, P[2].x - P[0].x)));
            at[0] = {ids[0], Center}; at[1] = {ids[0], Start}; at[2] = {ids[0], End};
        } else if (kind == "ellipse") {   // The third point is an end of the second axis, or it gives only the size.
            need(2); double dx = P[1].x - P[0].x, dy = P[1].y - P[0].y, n = std::hypot(dx, dy), b = radius, along = 0;
            if (P.size() > 2 && n > 0) { double x = P[2].x - P[0].x, y = P[2].y - P[0].y; b = (dx * y - dy * x) / n; along = (dx * x + dy * y) / n; }
            one(s.addEllipse(P[0], P[1], b)); at[0] = {ids[0], Center}; at[1] = {ids[0], Start}; if (P.size() > 2 && std::fabs(along) < 1e-6) at[2] = {ids[0], End};
        } else if (kind == "text") {   // The points are the start and the end of the base line.
            need(2); auto o = outlineFrom(c.value("outline", json::array())); one(s.addLine(P[0], P[1])); at[0] = {ids[0], Start}; at[1] = {ids[0], End};
            Geometry* g = s.geo(ids[0]); g->construction = true; g->text = text(c, "text"); g->outline = std::move(o);
        } else if (kind == "arc_tangent") {   // Continues the line or arc in refs[0] with a tangent arc to points[1].
            need(2); Ref from{};
            if (c.contains("refs") && c["refs"].is_array() && !c["refs"].empty() && c["refs"][0].is_object()) from = {num(c["refs"][0], "geo"), num(c["refs"][0], "pos")};
            if (!from.geo || !s.geo(from.geo)) bad("The tangent arc needs the end of the last line or arc");
            one(s.addTangentArc(from, P[1])); V2 b = s.geo(ids[0])->at(Start);
            bool fwd = std::hypot(b.x - P[0].x, b.y - P[0].y) < std::hypot(b.x - P[1].x, b.y - P[1].y);
            at[0] = {ids[0], fwd ? Start : End}; at[1] = {ids[0], fwd ? End : Start};
        } else if (kind == "rect3") {
            need(3); ids = s.addRect3(P[0], P[1], P[2]); if (ids.empty()) bad("The rectangle is too small"); at[0] = {ids[0], Start}; at[1] = {ids[0], End};
            const V2 q = s.geo(ids[1])->at(End), e = s.geo(ids[3])->at(Start); auto same = [&](V2 k) { return std::hypot(k.x - P[2].x, k.y - P[2].y) < 1e-6; };
            at[2] = same(q) ? Ref{ids[1], End} : same(e) ? Ref{ids[3], Start} : Ref{ids[2], Edge};
        } else if (kind == "arc_slot") {
            need(3); ids = s.addArcSlot(P[0], P[1], P[2], radius); if (ids.empty()) bad("This size is not possible. Use a smaller width, or a shorter slot"); at[0] = {ids[0], Center}; at[1] = {ids[3], Center}; at[2] = {ids[1], Center};
        } else if (kind == "spline" && P.size() > 3 && std::hypot(P[0].x - P.back().x, P[0].y - P.back().y) < 1e-6) {   // Closed, and smooth at the first point
            one(s.addSpline(P)); Geometry* g = s.geo(ids[0]); if (g->pts.size() > 3) { g->ring = true; g->pts.back() = g->pts[0]; s.addConstraint(Con::Coincident, {ids[0], Start}, {ids[0], End}); }
            if (g->pts.size() == P.size()) for (size_t i = 0; i + 1 < P.size(); ++i) at[i] = {ids[0], i ? Knot + (int)i : Start};
        } else if (kind == "spline") { need(2); one(s.addSpline(P)); if (s.geo(ids[0])->pts.size() == P.size()) for (size_t i = 0; i < P.size(); ++i) at[i] = {ids[0], i == 0 ? Start : i + 1 == P.size() ? End : Knot + (int)i}; }
        else if (kind == "polygon") { need(2); ids = s.addPolygon(P[0], P[1], num(c, "sides", 6)); if (ids.empty()) bad("Use 3 to 64 sides"); at[0] = {ids.back(), Center}; at[1] = {ids[0], Start}; }
        else if (kind == "slot") { need(2); ids = s.addSlot(P[0], P[1], radius); if (ids.empty()) bad("The slot is too small"); at[0] = {ids[3], Center}; at[1] = {ids[1], Center}; }
        else bad("Unknown shape: " + kind);
        if (flag(c, "construction")) for (int i : ids) s.geo(i)->construction = true;
        auto R = c.contains("refs") && c["refs"].is_array() ? c["refs"] : json::array();
        for (size_t i = 0; i < P.size() && i < R.size(); ++i) {
            if (!R[i].is_object() || !at[i].geo) continue;
            if (kind == "arc_tangent" && i == 0) continue;
            join(at[i], R[i], kind == "line" ? ids[0] : 0);
        }
        if (kind == "rect3") {
            const Geometry g = *s.geo(ids[0]); const double x = std::fabs(g.v[2] - g.v[0]), y = std::fabs(g.v[3] - g.v[1]), tol = 1e-6 * (x + y);
            if (y < tol) soft(Con::Horizontal, {ids[0], Edge}); else if (x < tol) soft(Con::Vertical, {ids[0], Edge});
        }
        if (kind == "line" && c.contains("guide") && c["guide"].is_object()) {
            std::string t = text(c["guide"], "type"); int o = num(c["guide"], "geo");
            if ((t == "parallel" || t == "perpendicular") && s.geo(o)) soft(conFrom(t), {ids[0], Edge}, {o, Edge});
        }
        if (kind == "line") {
            const Geometry g = *s.geo(ids[0]); double dx = std::fabs(g.v[2] - g.v[0]), dy = std::fabs(g.v[3] - g.v[1]), tol = 1e-6 * std::max(1.0, dx + dy);
            if (dy < tol) soft(Con::Horizontal, {ids[0], Edge}); else if (dx < tol) soft(Con::Vertical, {ids[0], Edge});
        }
        out["ids"] = ids;
    } else if (op == "delete") { bool any = false; std::vector<int> alone;
        for (int i : ints(c, "ids")) { for (int k : s.copiesOf(i)) alone.push_back(k); any |= s.removeGeo(i); }
        if (!any) bad("Select a curve");
        if (!alone.empty()) s.reconnect(alone, wish);
    }
    else if (op == "text") {
        Geometry* g = s.geo(num(c, "geo")); if (!g || g->outline.empty()) bad("Select a text");
        g->outline = outlineFrom(c.value("outline", json::array())); g->text = text(c, "text");
    }
    else if (op == "import") {
        const std::string path = text(c, "path"); auto d = extensionOf(path) == "svg" ? readSvg(path, s, flag(c, "shape")) : readDxf(path, s); out["ids"] = d.ids; if (d.skipped) out["skipped"] = d.skipped;
    }
    else if (op == "construction") { for (int i : ints(c, "ids")) if (auto* g = s.geo(i); g && g->outline.empty()) g->construction = flag(c, "on"); }
    else if (op == "add_point") { if (const std::string e = s.addKnot(num(c, "geo"), pt(c.at("point"))); !e.empty()) bad(e); }
    else if (op == "remove_point") { if (const std::string e = s.removeKnot(num(c, "geo"), num(c, "pos")); !e.empty()) bad(e); }
    else if (op == "trim") { if (!s.trim(num(c, "geo"), pt(c.at("point")), &wish)) bad("Trim cannot use this curve"); }
    else if (op == "fillet" || op == "chamfer") {
        const bool cut = op == "chamfer"; const char* size = cut ? "distance" : "radius";
        std::vector<int> l = c.contains("a") ? std::vector<int>{num(c, "a"), num(c, "b")} : ints(c, "ids"); std::vector<Ref> p; if (c.contains("points")) for (auto& q : c["points"]) p.push_back({q.at("geo").get<int>(), q.at("pos").get<int>()});
        auto r = s.addCorners(l, p, value(c, size, v), text(c, size), cut); if (r.empty()) bad(cut ? "Select lines or arcs with a common corner. Use a smaller distance" : "Select lines or arcs with a common corner. Use a smaller radius"); out["ids"] = r;
    }
    else if (op == "mirror") { auto r = s.mirror(ints(c, "ids"), ref(c, "axis"), &wish); if (r.empty()) bad("Select curves and a mirror line. A curve that is its own copy gives no new curve"); out["ids"] = r; }
    else if (op == "polar") { auto r = s.polar(ints(c, "ids"), pt(c.at("center")), (int)std::lround(value(c, "count", v)), value(c, "angle", v, "360"), &wish); if (r.empty()) bad("Select curves and use a count of 2 or more"); out["ids"] = r; }
    else if (op == "linear") {
        const V2 d = pt(c.at("step")); const std::string e = text(c, "distance"); const double n = std::hypot(d.x, d.y), k = e.empty() || n < 1e-9 ? 1 : value(c, "distance", v) / n;
        auto r = s.linear(ints(c, "ids"), {d.x * k, d.y * k}, (int)std::lround(value(c, "count", v)), e, &wish); if (r.empty() || k <= 0) bad("Select curves, a distance, and a count of 2 or more"); out["ids"] = r;
    } else if (op == "copy") {   // "base" is a point of the curves, and "ref" is the snap hit for the copy of this point.
        std::map<int, int> made; auto r = s.copy(ints(c, "ids"), pt(c.at("delta")), &made); if (r.empty()) bad("Select curves"); out["ids"] = r;
        const Ref b = ref(c, "base"); if (const json hit = c.value("ref", json()); b.pos != Edge && made.count(b.geo) && hit.is_object()) join({made[b.geo], b.pos}, hit, 0);
    } else if (op == "turn") { if (!s.turn(ints(c, "ids"), pt(c.at("center")), value(c, "angle", v))) bad("Select curves that can move"); }
    else if (op == "extend") { if (!s.extend(num(c, "geo"), pt(c.at("point")))) bad("There is no curve in this direction, or this curve cannot be longer"); }
    else if (op == "offset") { auto r = s.offset(ints(c, "ids"), value(c, "distance", v), text(c, "distance"), &wish); if (r.empty()) bad("The offset does not work with these curves. Use a smaller distance"); out["ids"] = r; }
    else if (op == "project") {
        auto r = result(); if (!r->planes.count(active_)) r = waitShort(2);   // The sketch is new.
        auto it = r->bodies.find(num(c, "body")); if (it == r->bodies.end() || !r->planes.count(active_)) bad("The body does not exist");
        // The calculation of the sketch uses the solid before the sketch. Thus find the edge there.
        auto at = std::find_if(r->steps.begin(), r->steps.end(), [&](auto& k) { return k.first == active_; }); if (at == r->steps.end()) bad("The solid is not ready. Try again");
        const TopoDS_Shape& shape = it->second.shape; auto old = at->second.find(it->first); const Feature* source = doc_.find(it->first);
        if (old == at->second.end()) bad((source ? source->name : std::string("This solid")) + " is after the sketch in the history. Move the sketch to a position after it");
        auto below = [&](int e) {
            if (int i = edgeBelow(old->second, shape, e)) return i;
            const Feature* q = doc_.find(madeBy(*r, it->first, {0, e})); bad((q ? q->name : std::string("A feature")) + " made this edge. It is after the sketch in the history. Move the sketch to a position after it");
        };
        std::vector<int> made;
        if (c.contains("corners")) for (auto& q : c["corners"]) {
            const Corner n = cornerNear(shape, {q.at(0), q.at(1), q.at(2)}), m = cornerNear(old->second, n.p);
            if (std::hypot(n.p.x - m.p.x, n.p.y - m.p.y, n.p.z - m.p.z) > 1e-4) bad("A feature after the sketch made this corner. Move the sketch to a position after that feature");
            Geometry g = projectCorner(m, r->planes.at(active_)); g.id = s.nextId++; g.construction = !flag(c, "solid"); g.extBody = it->first;
            s.geos.push_back(g); made.push_back(g.id); s.addConstraint(Con::Lock, {g.id, Start});
        }
        if (c.contains("edges")) for (int shown : ints(c, "edges")) { const int e = below(shown); Geometry g = projectEdge(old->second, e, r->planes.at(active_)); g.id = s.nextId++; g.construction = !flag(c, "solid"); g.extBody = it->first; g.ext = edgeSig(old->second, e); s.geos.push_back(g); made.push_back(g.id); lock(g); }
        if (flag(c, "cut")) {   // The lines where the sketch plane cuts the solid
            std::vector<int> faces = c.contains("faces") ? ints(c, "faces") : std::vector<int>(); TopTools_IndexedMapOfShape all; TopExp::MapShapes(old->second, TopAbs_FACE, all);
            for (int& i : faces) {
                const EdgeSig k = faceSig(shape, i); if (!hadItem(old->second, shape, {i, 0}) || !(i = findFace(old->second, k))) bad("A feature after the sketch made this face. Move the sketch to a position after that feature"); }
            if (faces.empty()) { faces.resize((size_t)all.Extent()); std::iota(faces.begin(), faces.end(), 1); }
            std::vector<Geometry> lines;   // An edge in the plane is a line of two faces.
            for (int i : faces) for (auto& g : cutFace(old->second, i, r->planes.at(active_))) {
                if (std::any_of(lines.begin(), lines.end(), [&](auto& k) { return farFrom(g, k) < 1e-5; })) continue;
                lines.push_back(g); const Geometry* have = nullptr; for (auto& k : s.geos) if (k.isSection() && k.extBody == it->first && !k.cut && farFrom(g, k) < 1e-5) have = &k; if (have) { made.push_back(have->id); continue; }   // The sketch already has this line.
                g.id = s.nextId++; g.construction = !flag(c, "solid"); g.extBody = it->first; g.ext = faceSig(old->second, i); s.geos.push_back(g); made.push_back(g.id); lock(g);
            }
            if (made.empty()) bad("The sketch plane does not cut the solid");
        }
        if (made.empty()) bad("Select one edge or corner, or more"); out["ids"] = made;
    }
    else if (op == "constrain") {
        Con t = conFrom(text(c, "type")); std::string e = text(c, "expr");
        const bool dim = t >= Con::Distance && t != Con::Lock, reference = dim && flag(c, "reference"); if (reference) e.clear(); else if (dim && e.empty()) bad("Give a value for the dimension");
        if (t == Con::Distance && num(c.value("a", json::object()), "pos") == Edge && num(c.value("b", json::object()), "pos") == Edge)
            if (const Geometry *g = s.geo(ref(c, "a").geo), *h = s.geo(ref(c, "b").geo); g && h && g->type != Geo::Line && h->type != Geo::Line && g->type != Geo::Point && h->type != Geo::Point
                && std::hypot(g->v[0] - h->v[0], g->v[1] - h->v[1]) > 1e-6) bad("This constraint cannot use the selected geometry");
        Ref ra = ref(c, "a"), rb = ref(c, "b");
        if (t == Con::Tangent && ra.pos == Edge && rb.pos == Edge) {   // Two curves with a common end: the end is where they touch.
            const Geometry *g = s.geo(ra.geo), *h = s.geo(rb.geo);
            const bool any = g && h && g->id != h->id && g->type != Geo::Ellipse && h->type != Geo::Ellipse && g->type != Geo::Circle && h->type != Geo::Circle && s.commonEnd(g->id, h->id, ra, rb);
            if (!any && g && h && (g->type == Geo::Spline || h->type == Geo::Spline)) bad("A spline can only be tangent at its end. Connect the two ends first, or select the end point");
        }
        int id = s.addConstraint(t, ra, rb, ref(c, "c"), dim ? e : ""); s.cons.back().reference = reference; SolveResult r = s.solve(v);
        if (const bool known = r.ok ? r.redundant.size() > oldRedundant : !r.conflicting.empty(); known && dim && flag(c, "or_reference")) {   // The sketch controls this size already.
            s = *old; id = s.addConstraint(t, ref(c, "a"), ref(c, "b"), ref(c, "c")); s.cons.back().reference = true; r = s.solve(v); out["reference"] = true;
        }
        if (!r.ok) bad(r.error);
        if (r.redundant.size() > oldRedundant) bad("The sketch already has this constraint");
        now = r;
        out["constraint"] = id;
    } else if (op == "set_value") {
        int id = num(c, "constraint"); auto it = std::find_if(s.cons.begin(), s.cons.end(), [&](auto& k) { return k.id == id; });
        if (it == s.cons.end() || it->expr.empty()) bad("Select a dimension");
        it->expr = text(c, "expr"); if (it->expr.empty()) bad("Give a value for the dimension");
    } else if (op == "reference") {   // Only shows the size, or controls it again.
        int id = num(c, "constraint"); auto it = std::find_if(s.cons.begin(), s.cons.end(), [&](auto& k) { return k.id == id; });
        if (it == s.cons.end() || (it->expr.empty() && !it->reference)) bad("Select a dimension");
        if (const bool on = flag(c, "on"); on != it->reference) {
            it->reference = on; it->expr.clear(); if (!on) { it->name.clear(); it->expr = s.control(*it); }
            SolveResult r = s.solve(v); if (!r.ok) bad(r.error); if (!on && r.redundant.size() > oldRedundant) bad("The sketch already has this constraint"); now = r;
        }
    } else if (op == "name_size") {
        int id = num(c, "constraint"); const std::string n = text(c, "name"); auto it = std::find_if(s.cons.begin(), s.cons.end(), [&](auto& k) { return k.id == id; });
        if (it == s.cons.end() || !it->reference) bad("Select a reference dimension");
        if (const std::string old = it->name; n != old) {
            if (!n.empty() && !validName(n)) bad("Use letters, numbers and _ for the name");
            if (!n.empty() && (sizeOwner(n) || std::any_of(doc_.vars.begin(), doc_.vars.end(), [&](auto& x) { return x.name == n; }))) bad("This name is in use");
            if (!old.empty() && !n.empty()) { renameAll(old, n); return out; }
            it->name = n;
        }
    } else if (op == "unconstrain") { if (!s.removeConstraint(num(c, "constraint"))) bad("The constraint does not exist"); }
    else if (op == "drag") {
        const SolveResult last = flag(c, "live") ? solved(*f, v) : SolveResult{}; const SolveResult* quick = flag(c, "live") ? &last : nullptr;
        SolveResult q;
        if (c.contains("refs")) {   // Points and complete curves move together.
            std::vector<Ref> refs; for (auto& r : c["refs"]) refs.push_back({num(r, "geo"), num(r, "pos")});
            q = s.move(v, refs, pt(c.at("delta")), quick);
        } else {
            Ref r{num(c, "geo"), num(c, "pos")}; if (!s.geo(r.geo)) bad("Select a curve");
            q = s.solve(v, &r, pt(c.at("to")), quick);
            if (const json hit = c.value("ref", json()); q.ok && r.pos != Edge && hit.is_object()) { join(r, hit, 0); if (now) q = *now; }   // The snap hit at the end of the movement
        }
        if (!q.ok) bad(q.error);
        f->sketch = std::make_shared<Sketch>(s); keep(f->id, f->sketch, q, !dragging_); namedSizes(*f, *old); return out;   // Only the version before the drag stays.
    } else bad("Unknown command: sketch." + op);
    SolveResult r = now ? *now : s.addWishes(wish, v); if (!r.ok) bad(r.error);
    f->sketch = std::make_shared<Sketch>(s); keep(f->id, f->sketch, r); namedSizes(*f, *old);
    return out;
}
// After a change of a sketch: a deleted name must be free, and the later sketches use the new values.
void Session::namedSizes(const Feature& f, const Sketch& old) {
    std::map<std::string, double> a, b; for (auto& k : old.cons) if (!k.name.empty()) a[k.name] = k.value; for (auto& k : f.sketch->cons) if (!k.name.empty()) b[k.name] = k.value;
    if (a == b) return;
    for (auto& [n, x] : a) if (!b.count(n)) mustBeFree(n);
    resolveSketches();
}

void Session::renameAll(const std::string& a, const std::string& b) {
    for (auto& v : doc_.vars) { if (v.name == a) v.name = b; v.expr = renameIn(v.expr, a, b); }
    for (auto& f : doc_.features) {
        eachExpr(f.type, f.p, [&](json& x, const std::string&) { x = renameIn(text(json{{"x", x}}, "x"), a, b); });
        if (f.sketch) { Sketch s = *f.sketch; for (auto& k : s.cons) { k.expr = renameIn(k.expr, a, b); if (k.name == a) k.name = b; } f.sketch = std::make_shared<Sketch>(s); }
    }
}
void Session::mustBeFree(const std::string& n) const {
    auto uses = [&](const std::string& e) { return renameIn(e, n, "?") != e; };
    for (auto& v : doc_.vars) if (uses(v.expr)) bad("The variable " + v.name + " uses this variable");
    for (auto& f : doc_.features) {
        json p = f.p; eachExpr(f.type, p, [&](const json& x, const std::string&) { if (uses(text(json{{"x", x}}, "x"))) bad(f.name + " uses this variable"); });
        if (f.sketch) for (auto& k : f.sketch->cons) if (uses(k.expr)) bad(f.name + " uses this variable");
    }
}
static void checkPlaces(const json& l, const char* none, const char* many, const char* wrong) {
    if (!l.is_array() || l.empty()) bad(none); if (l.size() > 100) bad(many);
    for (auto& q : l) if (!q.is_array() || q.size() != 2 || !q[0].is_number() || !q[1].is_number() || !(std::fabs(q[0].get<double>()) < 1e6 && std::fabs(q[1].get<double>()) < 1e6)) bad(wrong);
}
void Session::checkFeature(const Feature& f) {
    auto v = vars(f.id);
    if (auto it = kExprs.find(f.type); it != kExprs.end()) for (auto* k : it->second) if (f.p.contains(k)) value(f.p, k, v);
    if (f.p.contains("at")) { if (!f.p["at"].is_array() || f.p["at"].size() != 3) bad("The position must have three values"); for (auto& x : f.p["at"]) if (!x.is_number() && !x.is_string()) bad("The position must have three values"); position(f.p, v); }
    size_t pos = doc_.visible(); for (size_t i = 0; i < doc_.features.size(); ++i) if (doc_.features[i].id == f.id) pos = i;
    auto before = [&](int id) -> const Feature* { for (size_t i = 0; i < pos; ++i) if (doc_.features[i].id == id) return &doc_.features[i]; return nullptr; };
    if (f.p.contains("more")) { if (f.type != "loft") bad("Only a loft has more than two sketches"); for (int i : ints(f.p, "more")) if (auto* q = before(i); !q || !q->sketch) bad("The sketch does not exist"); }
    for (auto* k : {"sketch", "path", "sketch2"}) if (f.p.contains(k)) { auto* q = before(num(f.p, k)); if (!q || (!q->sketch && !(q->type == "pipe" && k[0] == 'p'))) bad("The sketch does not exist"); }
    if (num(f.p, "source") && !before(num(f.p, "source"))) bad("The source feature does not exist");
    if (f.p.contains("sources")) for (int i : ints(f.p, "sources")) if (!before(i)) bad("The source feature does not exist");
    auto want = [&](std::initializer_list<const char*> ks) { for (auto* k : ks) if (!f.p.contains(k)) bad(std::string("The value is missing: ") + k); };
    if (f.type == "pad" || f.type == "pocket") { want({"sketch"}); if (!flag(f.p, "through") && !f.p.contains("to_sig")) want({"length"}); if (f.type == "pad" && (flag(f.p, "through") || flag(f.p, "through2"))) bad("A pad must have a length"); }
    else for (auto* k : {"length2", "through2", "to_sig2", "gap", "gap2"}) if (f.p.contains(k)) bad("Only a pad or a pocket has a second direction");
    if (f.p.contains("taper")) { if (f.type != "pad" && f.type != "pocket") bad("Only a pad or a pocket has inclined sides"); if (std::fabs(value(f.p, "taper", v)) > 80) bad("The angle of the sides must be from -80 to 80 degrees"); }
    if (f.p.contains("angle2") && f.type != "revolve" && f.type != "groove") bad("Only a revolve has a second angle");
    if (f.type == "mesh") { if (!f.cage) bad("The mesh has no data"); if (f.p.contains("smooth") && (!f.p["smooth"].is_number_integer() || num(f.p, "smooth") < 0 || num(f.p, "smooth") > occumesh::kMostLevels)) bad("The smooth level must be from 0 to 3"); }
    if (text(f.p, "op") == "replace") { if (f.type != "mesh") bad("Only a mesh can replace a solid"); if (!num(f.p, "body")) bad("Select the solid that the mesh replaces"); }
    if (f.type == "import" && f.part) f.part->vars(setOf(f.p, v));
    if (f.type == "rib") want({"sketch", "thickness"});
    if (f.type == "rib" || f.p.contains("thin")) { thinSide(f.p); if (value(f.p, f.type == "rib" ? "thickness" : "thin", v) < 1e-3) bad("The thickness must be more than zero"); }
    if (f.type == "revolve" || f.type == "groove") want({"sketch"});
    if (f.type == "hole") { want({"sketch"}); if (f.p.contains("screw")) screwHole(f.p); else want({"diameter"}); if (!flag(f.p, "through") && text(f.p, "fit") != "insert") want({"length"});
        if (f.p.contains("nut")) { const std::string n = text(f.p, "nut"); if (n != "end" && n != "start") bad("The nut must be at the start or at the end"); if (!f.p.contains("screw")) want({"nut_width", "nut_depth"}); if (n == "start" && (f.p.contains("head_diameter") || (f.p.contains("head") && text(f.p, "head") != "none"))) bad("The start of the hole can have a head or a nut, not both"); }
    }
    if (f.type == "shell" && !f.p.contains("faces") && !f.p.contains("face_sigs")) bad("Select one face or more");
    if (f.type == "draft") { want({"angle"}); if (!f.p.contains("face_sigs")) bad("Select one face or more"); }
    if ((f.type == "remove_faces" || f.type == "move_faces") && !f.p.contains("face_sigs")) bad("Select one face or more");
    if (f.type == "move_faces" && !f.p.contains("radius")) want({"distance"});
    if (f.type == "thread") { want({"pitch"}); if (!f.p.contains("face_sigs")) bad("Select a cylinder or a round hole"); }
    if (f.type == "helix") { want({"sketch", "pitch"}); if (!f.p.contains("turns")) want({"height"}); }
    if (f.type == "sweep") { want({"sketch"}); if (!f.p.contains("path_sigs")) want({"path"}); sweepStyle(f.p, v); }
    if (f.type == "fill") {
        if (!f.p.contains("face_sigs")) want({"sketch"});
        want({"size", "wall"}); if (!flag(f.p, "through")) want({"depth"}); fillOf(f.p, v);
    }
    if (f.type == "pipe") {
        if (!f.p.contains("way") || f.p["way"].size() < 2) bad("A pipe needs two points or more");
        if (!num(f.p, "sketch")) want({"diameter"});
        for (auto& x : f.p["way"]) if (x.contains("at")) position(x, v);
    }
    if (f.type == "loft") { want({"sketch", "sketch2"}); if (flag(f.p, "closed") && !f.p.contains("more")) bad("A closed loft needs three sketches or more"); }
    if (f.type == "split") {
        if (!f.p.contains("sketch") && !f.p.contains("plane") && !f.p.contains("plane_sketch") && !f.p.contains("plane_sig")) bad("Select a plane, a flat face or a sketch");
        if (f.p.contains("plane")) basePlane(text(f.p, "plane")); if (f.p.contains("sketch") && f.p.contains("distance")) bad("Only a plane or a face can have a distance");
        if (f.p.contains("plane_sketch")) { auto* q = before(num(f.p, "plane_sketch")); if (!q || !q->sketch) bad("The sketch does not exist"); }
        if (const std::string k = text(f.p, "keep", "both"); k != "both" && k != "front" && k != "back") bad("Keep the front side, the back side or both");
    }
    if (f.type == "lid") {
        if (!f.p.contains("plane_sig")) bad("Select the flat face around the opening, or the top of a closed solid");
        if (const std::string k = text(f.p, "kind", "edge"); k != "edge" && k != "snap" && k != "screws") bad("The type of the lid must be edge, snap or screws"); else if (k == "screws") { lidScrews(f.p, v); if (f.p.contains("places") && f.p["places"] != "auto") checkPlaces(f.p["places"], "Set one screw or more in the opening", "The maximum is 100 screws", "The place of a screw is not correct"); }
    }
    if (f.type == "pins") {
        auto* k = before(num(f.p, "split")); if (!k || k->type != "split") bad("Select a divided solid");
        if (const std::string q = text(f.p, "shape", "round"); q != "round" && q != "square" && q != "dovetail") bad("The shape of a pin must be round, square or a dovetail");
        if (const std::string q = text(f.p, "on", "back"); q != "back" && q != "front" && q != "loose") bad("The pins must be on the back side, on the front side or loose");
        if (f.p.contains("places") && f.p["places"] != "auto") {
            checkPlaces(f.p["places"], "Set one pin or more on the cut face", "The maximum is 100 pins", "The place of a pin is not correct");
        }
    }
    if (f.type == "scale") {
        if (!f.p.contains("factor") && !f.p.contains("x") && !f.p.contains("y") && !f.p.contains("z")) bad("The value is missing: factor");
        const std::string k = text(f.p, "fixed", "center"); if (k != "center" && k != "origin" && k != "corner") bad("The point that stays must be the centre, the origin or a corner"); if (k == "corner" && !f.p.contains("corner_sig")) bad("Select a corner");
        for (auto* n : {"factor", "x", "y", "z"}) if (f.p.contains(n)) if (const double q = value(f.p, n, v); !(q >= 1e-3 && q <= 1000)) bad("The scale must be from 0.001 to 1000");
    }
    if (f.type == "place" && !f.p.contains("own_sigs")) bad("Select two faces or edges");
    if (f.type == "boolean") { if ((f.p.contains("clearance") || f.p.contains("exit")) && text(f.p, "op", "add") != "cut") bad("Only a cut can have a gap"); if (f.p.contains("exit")) wayOf(text(f.p, "exit")); if (f.p.contains("clearance") && !(value(f.p, "clearance", v) >= 0)) bad("The gap must be zero or more"); }
    if (f.type == "polar") want({"count"});
    if (f.type == "bolt" || f.type == "nut") { want({"diameter"}); if (f.type == "bolt") want({"length"}); boltOf(f, v); }
    if (f.type == "thread" && f.p.contains("clearance") && !(value(f.p, "clearance", v) >= 0)) bad("The gap must be zero or more");
    if (f.type == "gear") { want({"module", "teeth", "height"}); const GearShape g = gearOf(f.p, v); const GearSize q = gearSize(g); if (!g.internal && g.bore > q.root - 0.02 * g.module) bad("The hole is too large for this gear"); }
    if (f.type == "linear") want({"count", "step"});
    if (f.type == "path_pattern") { if (!f.p.contains("path_sigs")) want({"path"}); want({"count"}); }
    if (f.type == "point_pattern") {
        want({"sketch"}); const Sketch& k = *before(num(f.p, "sketch"))->sketch;
        if (!num(f.p, "base")) bad("The sketch must have two points or more");
        if (auto* g = k.geo(num(f.p, "base")); !g || !givesPoint(*g)) bad("Select a point or a circle of the sketch");
    }
    if (kSolid.count(f.type) && f.type != "pad" && f.type != "pocket") if (auto it = kExprs.find(f.type); it != kExprs.end() && f.type != "revolve" && f.type != "groove" && f.type != "hole" && f.type != "helix" && f.type != "gear" && f.type != "bolt" && f.type != "nut" && f.type != "sweep" && f.type != "pipe" && f.type != "fill") for (auto* k : it->second) want({k});
}
// The fields that a command cannot write directly. One name on each line prevents git conflicts.
static const std::set<std::string> kOwn = {
    "cmd",
    "type",
    "feature",
    "live",
    "name",
    "edges",
    "edge_sigs",
    "path_edges",
    "path_body",
    "path_sigs",
    "way",
    "frame",
    "cap",
    "cap_end",
    "to_sig",
    "to_face",
    "to_body",
    "to_sig2",
    "to_face2",
    "to_body2",
    "faces",
    "face_sigs",
    "face_sig",
    "face_body",
    "edge_sig",
    "neutral_face",
    "neutral_sig",
    "edge_body",
    "corners",
    "corner_body",
    "corner",
    "corner_sig",
    "points",
    "start",
    "now",
    "auto_body",
    "areas",
    "plane_face",
    "plane_body",
    "plane_sig",
    "plane_face2",
    "plane_body2",
    "plane_sig2",
    "mid_sig",
    "mid_body",
    "round",
    "across",
    "across_end",
    "across_sig",
    "across_body",
    "across_sketch",
    "chord",
    "axis_face",
    "axis_edge",
    "axis_body",
    "axis_sig",
    "axis_is_face",
    "pairs",
    "own_sigs",
    "to_sigs",
    "own_faces",
    "to_faces",
    "flips",
    "set",
    "part_vars",
    "home",
    "follows",
    "turn",
    "over",
};
// The shapes of a pattern for the display, and their number, before the slow calculation
json Session::fillPreview(const json& c) {
    const auto r = result(); const int id = num(c, "feature"); json p = json::object(); const Feature* f = nullptr;
    if (id) { f = doc_.find(id); if (!f || f->type != "fill") bad("The feature is not a pattern of shapes"); p = f->p; }
    for (auto* k : {"shape", "size", "wall", "border", "length", "angle", "partial"}) if (c.contains(k)) { if (c[k].is_string() && c[k].get<std::string>().empty()) p.erase(k); else p[k] = c[k]; }
    const auto v = vars(id); TopoDS_Shape area; gp_Ax3 a;
    if (!num(c, "sketch") && (num(c, "face") || p.contains("face_sigs"))) {
        const int b = num(c, "body", num(p, "body")); int n = num(c, "face"); auto it = r->bodies.find(b); if (!f && it == r->bodies.end()) bad("The body does not exist"); const TopoDS_Shape s = f ? solidBefore(*r, id, b) : it->second.shape;
        if (!n) { std::vector<EdgeSig> e; for (auto& x : refs(p, "face_sigs")) e.push_back(sig(x)); if (!findItems(s, e, true)) bad("A face was not found. Select the faces again"); n = e.at(0).index; }
        a = fillPlane(s, n); area = subFace(s, n);
    } else {
        const int k = num(c, "sketch", num(p, "sketch")); const Feature* q = doc_.find(k); auto at = r->planes.find(k); if (!q || !q->sketch || at == r->planes.end()) bad("The sketch does not exist"); a = at->second;
        if (c.contains("areas") && c["areas"].is_array() && !c["areas"].empty()) {
            const auto& all = areasNow(q->sketch); std::vector<AreaRef> l; for (auto& x : c["areas"]) { const int i = x.is_array() && x.size() == 2 && x[0].is_number() && x[1].is_number() ? areaAt(all, basePlane("XY"), {x[0], x[1]}) : -1; if (i < 0) bad("There is no closed area at this point"); l.push_back(all[(size_t)i].ref); }
            area = sketchFace(*q->sketch, a, l);
        } else if (k == num(p, "sketch")) area = profileOf(p, *q->sketch, a, v); else area = sketchFace(*q->sketch, a);
    }
    json out = {{"count", 0}, {"lines", json::array()}, {"error", ""}}; int n = 0; std::vector<std::vector<Vec3>> l;
    try { fillFace(area, a, fillOf(p, v), &n, &l); } catch (const KernelError& e) { out["error"] = e.text; return out; }
    out["count"] = n; for (auto& q : l) { json x = json::array(); for (auto& w : q) x.push_back({w.x, w.y, w.z}); out["lines"].push_back(x); }
    return out;
}
// The points of a pipe from a command. "keep" is the number of a point that the pipe has already, from 0.
static json wayFrom(const json& c, const json& p, const std::function<TopoDS_Shape(int)>& solid) {
    if (!c.is_array() || c.size() < 2) bad("A pipe needs two points or more");
    if (c.size() > kMostPipePoints) bad("A pipe can have 200 points or less");
    json out = json::array();
    auto three = [](const json& q) { if (!q.is_array() || q.size() != 3) bad("The position must have three values"); for (auto& x : q) if (!x.is_number() && !x.is_string()) bad("The position must have three values"); };
    for (auto& x : c) {
        if (x.is_array()) { three(x); out.push_back({{"at", x}}); continue; }
        if (!x.is_object()) bad("The position must have three values");
        if (x.contains("keep")) { const int i = num(x, "keep"); if (!p.contains("way") || i < 0 || i >= (int)p["way"].size()) bad("The pipe does not have this point"); const json& own = p["way"][(size_t)i]; out.push_back(own.contains("at") ? own : refs(p, "way")[(size_t)i]); }
        else if (x.contains("corner")) { three(x["corner"]); for (auto& q : x["corner"]) if (!q.is_number()) bad("The corner must have three numbers"); out.push_back({{"corner", cornerJson(cornerNear(solid(num(x, "body")), {x["corner"][0], x["corner"][1], x["corner"][2]}))}, {"body", num(x, "body")}}); }
        else if (x.contains("center")) {   // The round edge that has its center at this position
            three(x["center"]); for (auto& q : x["center"]) if (!q.is_number()) bad("The position must have three values");
            const TopoDS_Shape s = solid(num(x, "body")); TopTools_IndexedMapOfShape m; TopExp::MapShapes(s, TopAbs_EDGE, m); std::vector<int> l; for (int i = 1; i <= m.Extent(); ++i) l.push_back(i);
            const Vec3 c{x["center"][0], x["center"][1], x["center"][2]}; const EdgeSig* best = nullptr; double low = 0.01; const auto all = itemSigs(s, l, false);
            for (auto& e : all) if (const double d = std::hypot(e.at.x - c.x, e.at.y - c.y, e.at.z - c.z); e.kind == 2 && d < low) { low = d; best = &e; }
            if (!best) bad("Select a round edge"); out.push_back({{"edge", sig(*best)}, {"body", num(x, "body")}});
        }
        else if (x.contains("edge")) { const auto e = itemSigs(solid(num(x, "body")), {num(x, "edge")}, false); if (e.empty() || e[0].kind != 2) bad("Select a round edge"); out.push_back({{"edge", sig(e[0])}, {"body", num(x, "body")}}); }
        else { if (!x.contains("at")) bad("The position must have three values"); three(x["at"]); out.push_back({{"at", x["at"]}}); }
    }
    return out;
}
// The line of a pipe, for the display. It uses the points of the command, or those of a feature.
json Session::pipeLine(const json& c) {
    const int id = num(c, "feature"); json p = json::object(); std::map<int, TopoDS_Shape> all; Moves m;
    const bool solids = id || (c.contains("points") && c["points"].is_array() && std::any_of(c["points"].begin(), c["points"].end(), [](auto& x) { return x.is_object() && !x.contains("at"); }));
    const auto r = solids ? result() : nullptr;   // The display uses this command while the hand moves. Without a point on a solid, it does not wait for the calculation.
    if (id) {
        const Feature* f = doc_.find(id); if (!f || f->type != "pipe") bad("The feature is not a pipe");
        p = f->p; auto s = std::find_if(r->steps.begin(), r->steps.end(), [&](auto& q) { return q.first == id; });
        if (s == r->steps.end()) bad("The solid is not ready. Try again");
        if (s != r->steps.begin()) { all = std::prev(s)->second; m = r->moves[size_t(s - r->steps.begin()) - 1]; }
    } else if (r) { for (auto& [i, b] : r->bodies) all[i] = b.shape; if (r->shown) m = r->moves[r->shown - 1]; }
    if (c.contains("points")) { const json w = wayFrom(c["points"], p, [&](int b) -> TopoDS_Shape { auto it = all.find(b); if (it == all.end()) bad("The body does not exist"); return it->second; }); if (p.contains("now")) p["now"].erase("way"); p["way"] = w; }
    for (auto* k : {"bend", "smooth"}) if (c.contains(k)) p[k] = c[k];
    if (!p.contains("way")) bad("A pipe needs two points or more");
    if (p.contains("bend") && text(p, "bend").empty()) p.erase("bend");
    const auto v = vars(id); json now, out = {{"points", json::array()}, {"line", json::array()}, {"error", ""}}; const auto q = wayPoints(p, v, all, m, now); auto three = [](Vec3 x) { return json::array({x.x, x.y, x.z}); };
    for (size_t i = 0; i < q.size(); ++i) { const json& x = p["way"][i]; out["points"].push_back({{"p", three(q[i])}, {"on", x.contains("at") ? "" : x.contains("corner") ? "corner" : "center"}}); }
    try { for (auto& x : pathLine(wayLine(p, v, q))) out["line"].push_back(three(x)); } catch (const KernelError& e) { out["error"] = e.text; out["line"] = json::array(); for (auto& x : q) out["line"].push_back(three(x)); }
    return out;
}
json Session::featureCmd(const std::string& op, const json& c) {
    auto fields = [&](Feature& f) {
        for (auto& [k, x] : c.items()) if (!kOwn.count(k) && !(k == "mesh" && f.type == "mesh")) f.p[k] = x;
        if (f.type == "mesh" && c.contains("mesh")) f.cage = cageFrom(c["mesh"]);
        if (c.contains("set")) setValues(f, c["set"]);
        if (c.contains("sources")) {   // One source uses the older form, which older apps can read.
            std::vector<int> l = ints(c, "sources"); std::sort(l.begin(), l.end()); l.erase(std::unique(l.begin(), l.end()), l.end());
            f.p.erase("sources"); f.p["source"] = l.size() == 1 ? l[0] : 0; if (l.size() > 1) f.p["sources"] = l;
        } else if (c.contains("source")) f.p.erase("sources");
        if (f.type == "thread" && f.p.contains("length") && text(f.p, "length").empty()) f.p.erase("length");   // No length: the full face
        if (f.type == "helix" && c.contains("turns") != c.contains("height")) f.p.erase(c.contains("turns") ? "height" : "turns");
        if (f.type == "path_pattern" && f.p.contains("step") && text(f.p, "step").empty()) f.p.erase("step");   // No step: the copies divide the full path.
        if (f.type == "point_pattern") {   // Without "base", the first shape is at the first point. The core keeps the id, so a new point does not change this.
            if (c.contains("sketch") && !c.contains("base")) f.p.erase("base"); auto* q = doc_.find(num(f.p, "sketch"));
            if (!num(f.p, "base") && q && q->sketch) for (auto& g : q->sketch->geos) if (givesPoint(g)) { f.p["base"] = g.id; break; }
        }
        if (f.type == "gear") for (auto* k : {"pressure", "backlash", "bore", "rim", "angle"}) if (f.p.contains(k) && text(f.p, k).empty()) f.p.erase(k);   // An empty text gives the default value.
        if (f.type == "hole" && c.contains("screw")) {   // The screw gives the sizes, or the sizes replace the screw.
            if (text(c, "screw").empty()) for (auto* k : {"screw", "fit", "head", "insert", "insert_diameter"}) f.p.erase(k);
            else for (auto* k : {"diameter", "head_diameter", "head_depth", "countersink"}) f.p.erase(k);
        } else if (f.type == "hole" && c.contains("diameter")) for (auto* k : {"screw", "fit", "head", "insert", "insert_diameter"}) f.p.erase(k);
        if (f.type == "hole") {   // An empty text removes a value. Then the table gives it.
            for (auto* k : {"nut", "nut_width", "nut_depth", "nut_gap", "nut_angle", "nut_offset", "nut_slot", "insert", "insert_diameter"}) if (f.p.contains(k) && f.p[k].is_string() && text(f.p, k).empty()) f.p.erase(k);
            if (text(f.p, "nut") == "none") f.p.erase("nut");
            if (op == "edit" && (c.contains("screw") || c.contains("diameter")) && !f.p.contains("screw") && !f.p.contains("nut_width")) f.p.erase("nut");
            if (!f.p.contains("nut")) for (auto* k : kNut) f.p.erase(k);
            if (text(f.p, "fit") != "insert") for (auto* k : {"insert", "insert_diameter"}) f.p.erase(k); else if (c.contains("fit") && !c.contains("length") && !flag(c, "through")) for (auto* k : {"length", "through"}) f.p.erase(k);
        }
        if (f.type == "bolt" || f.type == "nut") for (auto* k : {"pitch", "width", "height"}) if (f.p.contains(k) && text(f.p, k).empty()) f.p.erase(k);   // An empty text gives the usual size.
        if (f.type == "boolean" || f.type == "thread" || f.type == "bolt" || f.type == "nut") for (auto* k : {"clearance", "exit"}) if (f.p.contains(k) && f.p[k].is_string() && (text(f.p, k).empty() || text(f.p, k) == "0" || text(f.p, k) == "0 in")) f.p.erase(k);   // No gap: older apps can read it.
        if (f.type == "loft" && c.contains("sketches")) {   // Two sketches use the older form, which older apps can read.
            const std::vector<int> l = ints(c, "sketches"); f.p.erase("sketches"); f.p.erase("more"); if (l.size() < 2) bad("A loft needs two sketches or more"); if (std::set<int>(l.begin(), l.end()).size() != l.size()) bad("A loft can use each sketch only one time");
            f.p["sketch"] = l[0]; f.p["sketch2"] = l[1]; if (l.size() > 2) f.p["more"] = std::vector<int>(l.begin() + 2, l.end()); else if (!c.contains("closed")) f.p.erase("closed");
        }
        if (f.type == "loft") for (auto* k : {"smooth", "closed"}) if (f.p.contains(k) && !flag(f.p, k)) f.p.erase(k);
        if (num(c, "body")) f.p.erase("auto_body");
        for (auto* k : {"sketch", "path", "sketch2", "source", "body", "body2", "plane_sketch", "split"}) if (f.p.contains(k)) f.p[k] = num(f.p, k);
        if (c.contains("areas") || c.contains("sketch")) { f.p.erase("areas"); if (f.p.contains("now")) f.p["now"].erase("areas"); }   // An area is a part of one sketch.
        if (c.contains("areas") && !(c["areas"].is_array() && c["areas"].empty())) {   // Each area is a point in it.
            if (!kAreas.count(f.type)) bad("This feature cannot use one area of a sketch");
            auto* k = doc_.find(num(f.p, "sketch")); if (!k || !k->sketch) bad("The sketch does not exist"); if (!c["areas"].is_array()) bad("Select an area of the sketch");
            const gp_Ax3 a = basePlane("XY"); const auto& all = areasNow(k->sketch); std::set<int> hit;
            for (auto& q : c["areas"]) { int i = q.is_array() && q.size() == 2 && q[0].is_number() && q[1].is_number() ? areaAt(all, a, {q[0], q[1]}) : -1; if (i < 0) bad("There is no closed area at this point"); hit.insert(i); }
            std::vector<AreaRef> v; for (int i : hit) v.push_back(all[(size_t)i].ref); f.p["areas"] = areasJson(v);
        }
        if (c.contains("thin")) {   // "" makes a full shape again.
            if (f.type != "pad" && f.type != "pocket") bad("Only a pad or a pocket can be thin");
            if (text(f.p, "thin").empty()) { f.p.erase("thin"); f.p.erase("thin_side"); } else { f.p.erase("areas"); if (f.p.contains("now")) f.p["now"].erase("areas"); }
        }
        if (c.contains("taper") && text(f.p, "taper").empty()) f.p.erase("taper");   // "" makes straight sides again.
        if (c.contains("length") || flag(c, "through")) { f.p.erase("to_sig"); f.p.erase("to_body"); f.p.erase("gap"); }   // The user selected a different end.
        if (flag(c, "symmetric") || (c.contains("length2") && text(c, "length2").empty())) for (auto* k : {"length2", "through2", "to_sig2", "to_body2", "gap2"}) f.p.erase(k);   // An empty text removes the second direction.
        else if (c.contains("length2") || flag(c, "through2") || num(c, "to_face2")) {
            f.p.erase("symmetric"); f.p.erase("to_sig2"); f.p.erase("to_body2"); if (!num(c, "to_face2")) f.p.erase("gap2");
            if (flag(c, "through2") || num(c, "to_face2")) f.p.erase("length2"); if (!flag(c, "through2")) f.p.erase("through2");
        }
        if (f.p.contains("through2") && !flag(f.p, "through2")) f.p.erase("through2");
        for (auto* k : {"gap", "gap2", "angle2"}) if (f.p.contains(k) && text(f.p, k).empty()) f.p.erase(k);
        for (bool second : {false, true}) if (const int i = num(c, second ? "to_face2" : "to_face")) {
            if (f.type != "pad" && f.type != "pocket") bad("Only a pad or a pocket can stop at a face");
            const char *face = second ? "to_sig2" : "to_sig", *on = second ? "to_body2" : "to_body";
            auto r = result(); int b = num(c, on); if (!b && !r->bodies.empty()) b = r->bodies.rbegin()->first;
            auto it = r->bodies.find(b); if (it == r->bodies.end()) bad("The body does not exist");
            if (!faceInfo(it->second.shape, i).planar) bad("Select a flat face");
            EdgeSig q = faceSig(it->second.shape, i); if (op == "edit") q.count = 0;   // This body already contains the feature. The numbers of the faces can be different.
            if (!second) for (auto* k : {"length", "through", "symmetric", "reversed"}) f.p.erase(k);
            f.p[face] = sig(q); f.p[on] = b; if (f.p.contains("now")) f.p["now"].erase(face);
        }
        if (!f.p.contains("to_sig")) f.p.erase("gap"); if (!f.p.contains("to_sig2")) f.p.erase("gap2");
        // The solid that a pattern reads: at a change, the solid before the pattern.
        auto from = [&](const char* k, int& b) -> TopoDS_Shape {
            auto r = result(); b = num(c, k); if (!b) b = num(f.p, "body"); if (!b && !r->bodies.empty()) b = r->bodies.rbegin()->first;
            if (op == "edit") return solidBefore(*r, f.id, b); auto it = r->bodies.find(b); if (it == r->bodies.end()) bad("The body does not exist"); return it->second.shape;
        };
        auto drop = [&](std::initializer_list<const char*> ks) { for (auto* k : ks) { f.p.erase(k); if (f.p.contains("now")) f.p["now"].erase(k); } };
        if (c.contains("plane") || c.contains("plane_sketch")) { drop({"plane_sig", "plane_body", "plane_sig2", "plane_body2"}); f.p.erase(c.contains("plane") ? "plane_sketch" : "plane"); }
        if (f.type == "split") {   // One thing divides the solid: a plane, a face or a sketch.
            if (c.contains("sketch")) drop({"plane", "plane_sketch", "plane_sig", "plane_body", "plane_sig2", "plane_body2", "distance"}); else if (c.contains("plane") || c.contains("plane_sketch") || num(c, "plane_face")) f.p.erase("sketch");
            if (f.p.contains("distance") && text(f.p, "distance").empty()) f.p.erase("distance"); if (text(f.p, "keep", "both") == "both") f.p.erase("keep");
        }
        if (f.type == "lid") { if (f.p.contains("distance") && text(f.p, "distance").empty()) f.p.erase("distance"); if (text(f.p, "kind", "edge") == "edge") { f.p.erase("kind"); f.p.erase("snap"); }
            for (auto [k, d] : {std::pair{"thickness", "2"}, {"lip", "4"}, {"lip_width", "1.5"}, {"lip_gap", "0.2"}}) if (!f.p.contains(k) || text(f.p, k).empty()) f.p[k] = d;    // The user sees all sizes.
            const std::string kind = text(f.p, "kind", "edge"); if (kind != "snap") f.p.erase("snap"); else if (!f.p.contains("snap") || text(f.p, "snap").empty()) f.p["snap"] = "0.4";
            if (kind != "screws") drop({"screw", "post_fit", "head", "post", "post_depth", "places"});
            else { if (!f.p.contains("screw")) f.p["screw"] = "M3"; for (auto* k : {"post", "post_depth"}) if (f.p.contains(k) && text(f.p, k).empty()) f.p.erase(k); if (text(f.p, "post_fit", "thread") == "thread") f.p.erase("post_fit"); if (text(f.p, "head", "none") == "none") f.p.erase("head"); if (f.p.contains("places") && f.p["places"] == "auto") f.p.erase("places"); }
        }
        if (f.type == "pipe") {
            for (auto* k : {"wall", "bend", "diameter"}) if (f.p.contains(k) && text(f.p, k).empty()) f.p.erase(k);
            if (!flag(f.p, "smooth")) f.p.erase("smooth");
            if (!num(f.p, "sketch")) f.p.erase("sketch");
            if (c.contains("points")) { const json w = wayFrom(c["points"], f.p, [&](int b) -> TopoDS_Shape { auto r = result(); if (op == "edit") return solidBefore(*r, f.id, b); auto it = r->bodies.find(b); if (it == r->bodies.end()) bad("The body does not exist"); return it->second.shape; }); drop({"way"}); f.p["way"] = w; }
        }
        if (f.type == "sweep") { for (auto* k : {"twist", "scale_end"}) if (f.p.contains(k) && text(f.p, k).empty()) f.p.erase(k); if (text(f.p, "orientation", "path") == "path") f.p.erase("orientation"); }
        if (num(c, "path")) drop({"path_sigs", "path_body"});
        else if (c.contains("path_edges")) {   // The path follows the edges of a solid.
            if (f.type != "sweep" && f.type != "path_pattern") bad("Only a sweep or a path pattern can use edges as its path");
            int b; const TopoDS_Shape q = from("path_body", b); const std::vector<int> l = ints(c, "path_edges"); edgePath(q, l);   // An error now is better than an error in the calculation.
            json e = json::array(); for (auto& x : itemSigs(q, l, false)) e.push_back(sig(x)); drop({"path", "path_sigs"}); f.p["path_sigs"] = e; f.p["path_body"] = b;
        }
        if (c.contains("axis")) drop({"axis_sig", "axis_body", "axis_is_face"});
        if (int i = num(c, "plane_face")) {
            if (f.type != "mirror" && f.type != "split" && f.type != "lid") bad("Only a mirror, a split or a lid can use a face as its plane");
            int b; const TopoDS_Shape q = from("plane_body", b); if (!faceInfo(q, i).planar) bad("Select a flat face");
            drop({"plane", "plane_sketch", "plane_sig", "plane_sig2", "plane_body2"}); f.p["plane_sig"] = sig(faceSig(q, i)); f.p["plane_body"] = b;
            if (f.type == "lid") {   // A closed solid needs a cut. The first place is at a quarter of its height.
                f.p["body"] = b; if (!c.contains("distance")) { f.p.erase("distance"); if (!hasOpening(q, i)) { const FaceInfo n = faceInfo(q, i); char t[32]; std::snprintf(t, sizeof t, "%.4g", reachOf(q, gp_Ax3(gp_Pnt(n.origin.x, n.origin.y, n.origin.z), gp_Dir(n.normal.x, n.normal.y, n.normal.z)), -1) / 4); f.p["distance"] = t; } }
            }
            if (int k = num(c, "plane_face2")) {   // The middle plane of two faces
                int b2 = b; const TopoDS_Shape q2 = num(c, "plane_body2") ? from("plane_body2", b2) : q; const FaceInfo x = faceInfo(q, i);
                halfWay(gp_Ax3(gp_Pnt(x.origin.x, x.origin.y, x.origin.z), gp_Dir(x.normal.x, x.normal.y, x.normal.z)), faceInfo(q2, k)); f.p["plane_sig2"] = sig(faceSig(q2, k)); f.p["plane_body2"] = b2;
            }
        }
        if (num(c, "axis_face") || num(c, "axis_edge")) {
            if (f.type != "polar" && f.type != "linear") bad("Only a round pattern or a line pattern can use an edge or a face as its axis");
            const bool face = num(c, "axis_face") != 0; const int i = num(c, face ? "axis_face" : "axis_edge"); int b; const TopoDS_Shape q = from("axis_body", b);
            gp_Ax1 line; if (!axisOf(q, face ? Item{i, 0} : Item{0, i}, line)) bad("Select a straight edge, a round edge or a round face");
            drop({"axis", "axis_sig"}); f.p["axis_sig"] = sig(itemSigs(q, {i}, face)[0]); f.p["axis_is_face"] = face; f.p["axis_body"] = b;
        }
        if (c.contains("faces") && (f.type == "shell" || f.type == "draft" || f.type == "thread" || f.type == "remove_faces" || f.type == "move_faces" || f.type == "fill")) {
            auto r = result(); int b = num(f.p, "body"); if (!b && !r->bodies.empty()) b = r->bodies.rbegin()->first;
            auto it = r->bodies.find(b); if (op != "edit" && it == r->bodies.end()) bad("The body does not exist");
            json e = json::array(); for (auto& q : itemSigs(op == "edit" ? solidBefore(*r, f.id, b) : it->second.shape, ints(c, "faces"), true)) e.push_back(sig(q));
            if (e.empty()) bad("Select one face or more"); if (f.type == "fill" && (e.size() > 1 || e[0].value("k", 0) != 11)) bad("Select one flat face"); f.p["face_sigs"] = e; f.p["body"] = b; f.p.erase("faces"); if (f.p.contains("now")) f.p["now"].erase("face_sigs");
        }
        if (f.type == "fill") {
            f.p.erase("op"); for (auto* k : {"through", "partial", "reversed"}) if (f.p.contains(k) && !flag(f.p, k)) f.p.erase(k);
            for (auto* k : {"length", "angle", "border"}) if (f.p.contains(k) && text(f.p, k).empty()) f.p.erase(k);
            if (c.contains("depth")) f.p.erase("through"); else if (flag(c, "through")) f.p.erase("depth");
            if (c.contains("faces")) { drop({"sketch", "areas", "auto_body", "reversed"}); } else if (num(c, "sketch")) { drop({"face_sigs", "body"}); f.p["auto_body"] = true; if (num(c, "body")) { f.p["body"] = num(c, "body"); f.p.erase("auto_body"); } }
        }
        if (f.type == "move_faces") { if (c.contains("radius")) f.p.erase("distance"); else if (c.contains("distance")) f.p.erase("radius"); }
        if (f.type == "place") {
            for (auto* k : {"distance", "angle", "x", "y"}) if (f.p.contains(k) && text(f.p, k).empty()) f.p.erase(k);
            if (c.contains("to_body")) f.p["to_body"] = num(c, "to_body");
            if (c.contains("pairs")) {   // Each pair is a face or an edge of the solid that moves, and one of the other solid.
                if (!c["pairs"].is_array() || c["pairs"].empty() || c["pairs"].size() > 3) bad("Select one to three pairs of faces or edges");
                auto r = result(); int b = num(f.p, "body"), to = num(f.p, "to_body"); if (!b || !to) bad("Select two solids"); if (b == to) bad("Select two different solids");
                auto shape = [&](int id) -> const TopoDS_Shape& { if (op == "edit") return solidBefore(*r, f.id, id); auto it = r->bodies.find(id); if (it == r->bodies.end()) bad("The body does not exist"); return it->second.shape; };
                json own = json::array(), other = json::array(), k = json::array(), q = json::array(), flips = json::array();
                for (auto& x : c["pairs"]) {
                    if (!x.is_object()) bad("Select two faces or edges"); const bool a = num(x, "face") != 0, e = num(x, "to_face") != 0; const int i = num(x, a ? "face" : "edge"), j = num(x, e ? "to_face" : "to_edge"); if (!i || !j) bad("Select two faces or edges");
                    if (placeItem(shape(b), a ? Item{i, 0} : Item{0, i}).flat != placeItem(shape(to), e ? Item{j, 0} : Item{0, j}).flat) bad("Select two flat faces, or two round faces or edges");
                    own.push_back(sig(itemSigs(shape(b), {i}, a)[0])); other.push_back(sig(itemSigs(shape(to), {j}, e)[0])); k.push_back(a); q.push_back(e); flips.push_back(flag(x, "flip"));
                }
                f.p["own_sigs"] = own; f.p["to_sigs"] = other; f.p["own_faces"] = k; f.p["to_faces"] = q; f.p["flips"] = flips; drop({"rest"}); if (f.p.contains("now")) for (auto* n : {"own_sigs", "to_sigs"}) f.p["now"].erase(n);
            }
            if (c.contains("flips")) {
                if (!c["flips"].is_array() || !f.p.contains("flips") || c["flips"].size() != f.p["flips"].size()) bad("Give one value for each pair"); for (auto& x : c["flips"]) if (!x.is_boolean()) bad("Give one value for each pair"); f.p["flips"] = c["flips"];
            }
        }
        if (f.type == "scale") {   // One factor for all axes, or one for each axis
            if (c.contains("factor")) for (auto* k : {"x", "y", "z"}) f.p.erase(k); else if (c.contains("x") || c.contains("y") || c.contains("z")) { for (auto* k : {"x", "y", "z"}) if (!f.p.contains(k) && f.p.contains("factor")) f.p[k] = f.p["factor"]; f.p.erase("factor"); }
            if (!num(f.p, "body")) { auto r = result(); if (r->bodies.empty()) bad("There is no solid"); f.p["body"] = r->bodies.rbegin()->first; }
            if (c.contains("corner")) {
                if (!c["corner"].is_array() || c["corner"].size() != 3) bad("The corner must have three numbers"); auto r = result(); const int b = num(f.p, "body"); if (op != "edit" && !r->bodies.count(b)) bad("The body does not exist");
                f.p["corner_sig"] = cornerJson(cornerNear(op == "edit" ? solidBefore(*r, f.id, b) : r->bodies.at(b).shape, {c["corner"][0], c["corner"][1], c["corner"][2]})); f.p["fixed"] = "corner"; if (f.p.contains("now")) f.p["now"].erase("corner_sig");
            } else if (text(f.p, "fixed") != "corner") { f.p.erase("corner_sig"); if (f.p.contains("now")) f.p["now"].erase("corner_sig"); }
        }
        if (c.contains("neutral_face") && f.type == "draft") {
            f.p.erase("neutral_sig"); if (f.p.contains("now")) f.p["now"].erase("neutral_sig");
            if (int i = num(c, "neutral_face")) {
                auto r = result(); auto it = r->bodies.find(num(f.p, "body")); if (op != "edit" && it == r->bodies.end()) bad("The body does not exist");
                const TopoDS_Shape& q = op == "edit" ? solidBefore(*r, f.id, num(f.p, "body")) : it->second.shape; if (!faceInfo(q, i).planar) bad("Select a flat face"); f.p["neutral_sig"] = sig(faceSig(q, i));
            }
        }
        if (c.contains("edges") && (f.type == "fillet" || f.type == "chamfer")) {
            auto r = result(); int b = num(f.p, "body"); if (!b && !r->bodies.empty()) b = r->bodies.rbegin()->first;
            auto it = r->bodies.find(b); if (op != "edit" && it == r->bodies.end()) bad("The body does not exist");
            json e = json::array(); for (auto& q : itemSigs(op == "edit" ? solidBefore(*r, f.id, b) : it->second.shape, ints(c, "edges"), false)) e.push_back(sig(q));
            if (e.empty()) bad("Select one edge or more"); f.p["edge_sigs"] = e; f.p["body"] = b; if (f.p.contains("now")) for (auto* k : {"edge_sigs", "sides"}) f.p["now"].erase(k);
        }
        if (f.type == "chamfer") {   // One size, two sizes, or a size and an angle. An empty text removes a value.
            for (auto* k : {"radius2", "angle"}) if (f.p.contains(k) && text(f.p, k).empty()) f.p.erase(k);
            if (f.p.contains("radius2") && f.p.contains("angle")) f.p.erase(c.contains("angle") ? "radius2" : "angle");
            if (!f.p.contains("radius2") && !f.p.contains("angle")) { f.p.erase("flip"); if (f.p.contains("now")) f.p["now"].erase("sides"); } else if (!flag(f.p, "flip")) f.p.erase("flip");
        }
    };
    if (op == "add") {
        Feature f; f.type = text(c, "type"); if (!kNames.count(f.type) || f.type == "sketch" || f.type == "import") bad("Unknown feature: " + f.type);
        f.id = doc_.nextId++; int n = 1; for (auto& x : doc_.features) n += x.type == f.type; f.name = kNames.at(f.type) + " " + std::to_string(n);
        fields(f); if ((f.type == "fillet" || f.type == "chamfer") && !f.p.contains("edge_sigs")) bad("Select one edge or more");
        if (kSolid.count(f.type) && !num(f.p, "body") && text(f.p, "op") != "new") { f.p.erase("body"); f.p["auto_body"] = true; }
        checkFeature(f);
        if (f.type == "split" || f.type == "lid") if (const std::string b = std::to_string(num(f.p, "body")); doc_.solids.contains(b) && doc_.solids[b].contains("color")) doc_.solids[std::to_string(f.id)] = {{"color", doc_.solids[b]["color"]}};   // The two sides have the same color.
        doc_.insert(f); if ((kSolid.count(f.type) || f.type == "split") && num(c, "sketch") == active_) active_ = 0;
        return {{"feature", f.id}};
    }
    Feature* f = doc_.find(num(c, "feature")); if (!f) bad("The feature does not exist");
    if (op == "edit") {
        if (f->sketch && c.contains("angle")) keepHome(*f);
        auto pic = std::find_if(doc_.pictures.begin(), doc_.pictures.end(), [&](auto& p) { return p.sketch == f->id; }); const bool lift = f->sketch && c.contains("offset") && pic != doc_.pictures.end(); const double was = lift ? value(f->p, "offset", vars(f->id), "0") : 0;
        fields(*f); if (lift) liftPicture(*pic, (value(f->p, "offset", vars(f->id), "0") - was) * (flag(f->p, "over") ? -1 : 1));
        if (c.contains("op") && kSolid.count(f->type) && !num(f->p, "body") && text(f->p, "op") != "new") { f->p.erase("body"); f->p["auto_body"] = true; } checkFeature(*f); return json::object(); }
    if (op == "rename") { std::string n = text(c, "name"); if (n.empty()) bad("Give a name"); f->name = n; return json::object(); }
    if (op == "move") {   // Changes the position in the history. "before" is a feature id, or 0 for the end.
        int b = num(c, "before"); Feature m = *f; auto& L = doc_.features; const size_t at = size_t(f - L.data()); size_t shown = doc_.visible(); const bool seenNow = at < shown;
        L.erase(L.begin() + (std::ptrdiff_t)at); shown -= seenNow;
        auto it = b ? std::find_if(L.begin(), L.end(), [&](auto& q) { return q.id == b; }) : L.end();
        if (b && it == L.end()) bad("The feature does not exist");
        const size_t to = size_t(it - L.begin()); L.insert(it, m);
        // At the marker, the feature stays visible or hidden, as before.
        doc_.show(shown + (to < shown || (to == shown && seenNow)));
        std::set<int> seen;
        for (auto& q : L) { for (int i : usesOf(q.p)) if (!seen.count(i)) bad(q.name + " must be after the features that it uses");
            if (q.sketch) for (auto& g : q.sketch->geos) if (g.extBody && !seen.count(g.extBody) && std::any_of(L.begin(), L.end(), [&](auto& k) { return k.id == g.extBody; })) bad(q.name + " uses an edge of " + doc_.find(g.extBody)->name + ". Thus it must be after it");
            seen.insert(q.id); }
        resolveSketches();   // A sketch possibly uses a named size of a different sketch.
        return json::object();
    }
    if (op == "suppress") { f->suppressed = flag(c, "on"); return json::object(); }
    if (op == "delete") {
        std::set<int> gone = {f->id}; std::string users;
        for (auto& q : doc_.features) { bool u = false; for (int i : usesOf(q.p)) u |= gone.count(i) > 0; if (q.sketch) for (auto& g : q.sketch->geos) u |= g.extBody && gone.count(g.extBody); if (u && !gone.count(q.id)) { gone.insert(q.id); users += (users.empty() ? "" : ", ") + q.name; } }
        if (gone.size() > 1 && !flag(c, "with_dependents")) bad("These features use it: " + users);
        size_t shown = 0; for (size_t i = 0, n = doc_.visible(); i < n; ++i) shown += !gone.count(doc_.features[i].id);
        doc_.features.erase(std::remove_if(doc_.features.begin(), doc_.features.end(), [&](auto& q) { return gone.count(q.id) > 0; }), doc_.features.end());
        std::erase_if(doc_.pictures, [&](auto& q) { return gone.count(q.sketch) > 0; });
        doc_.show(shown); if (gone.count(active_)) active_ = 0;
        return json::object();
    }
    bad("Unknown command: feature." + op);
}

json sketchHead(const SketchShown& s) {
    const gp_Ax3& a = s.plane;
    return {{"closed", s.closed}, {"origin", jv(a.Location().XYZ())}, {"xdir", jv(a.XDirection().XYZ())}, {"normal", jv(a.Direction().XYZ())}, {"dof", s.dof}, {"conflicts", s.conflicts}, {"redundant", s.redundant}};
}
json geoState(const Geometry& g, bool free) {
    json l = json::array(), p = json::array(); for (V2 k : g.polyline()) l.push_back(jp(k));
    auto add = [&](int pos) { p.push_back({{"pos", pos}, {"p", jp(g.at(pos))}}); };
    if (g.type == Geo::Point) add(Start); else if (g.type == Geo::Line) { add(Start); add(End); } else if (g.type == Geo::Circle) add(Center);
    else if (g.type == Geo::Arc || g.type == Geo::Ellipse) { if (g.part()) { add(Knot); add(Knot + 1); } add(Start); add(End); add(Center); }
    else for (size_t i = 0; i < g.pts.size(); ++i) add(i == 0 ? Start : i + 1 == g.pts.size() ? End : Knot + (int)i);
    json o = {{"id", g.id}, {"type", kGeo[(int)g.type]}, {"construction", g.construction}, {"free", free}, {"line", l}, {"points", p}};
    if (g.type == Geo::Circle || g.type == Geo::Arc) o["radius"] = g.v[2];
    if (!g.outline.empty()) {   // For display: one polyline for each contour
        json all = json::array();
        for (auto& k : g.outline) {
            json one = json::array(); one.push_back(jp(g.onText(k[0].p)));
            for (size_t i = 1; i < k.size(); ++i) {
                const V2 a = k[i - 1].p, b = k[i].p, m = k[i].c; const int n = k[i].curve ? 5 : 1;
                for (int e = 1; e <= n; ++e) { double t = double(e) / n, u = 1 - t; one.push_back(jp(g.onText(k[i].curve ? V2{u * u * a.x + 2 * u * t * m.x + t * t * b.x, u * u * a.y + 2 * u * t * m.y + t * t * b.y} : b))); }
            }
            one.push_back(one[0]); all.push_back(one);
        }
        o["text"] = g.text; o["outline"] = all;
    }
    return o;
}
// These are the fields that geoState reads. If geoState reads a new field, add it here.
bool sameGeo(const Geometry& a, const Geometry& b) {
    if (a.id != b.id || a.type != b.type || a.construction != b.construction || a.pts.size() != b.pts.size()) return false;
    for (int i = 0; i < 5; ++i) if (a.v[i] != b.v[i]) return false;
    for (size_t i = 0; i < a.pts.size(); ++i) if (a.pts[i].x != b.pts[i].x || a.pts[i].y != b.pts[i].y) return false;
    for (int i = 0; i < 2; ++i) if (a.tan[i].x != b.tan[i].x || a.tan[i].y != b.tan[i].y) return false;
    if (a.text != b.text || a.outline.size() != b.outline.size()) return false;
    auto same = [](const Geometry::Piece& x, const Geometry::Piece& y) { return x.curve == y.curve && x.p.x == y.p.x && x.p.y == y.p.y && x.c.x == y.c.x && x.c.y == y.c.y; };
    for (size_t i = 0; i < a.outline.size(); ++i) if (!std::equal(a.outline[i].begin(), a.outline[i].end(), b.outline[i].begin(), b.outline[i].end(), same)) return false;
    return a.pace == b.pace && a.ring == b.ring;
}
json conState(const Constraint& k) { return {{"id", k.id}, {"type", kCon[(int)k.type]}, {"a", jr(k.a)}, {"b", jr(k.b)}, {"c", jr(k.c)}, {"expr", k.expr}, {"value", k.value}, {"reference", k.reference}, {"name", k.name}}; }
bool sameCon(const Constraint& a, const Constraint& b) {
    auto ref = [](Ref x, Ref y) { return x.geo == y.geo && x.pos == y.pos; };
    return a.id == b.id && a.type == b.type && ref(a.a, b.a) && ref(a.b, b.b) && ref(a.c, b.c) && a.expr == b.expr && a.value == b.value && a.reference == b.reference && a.name == b.name;
}
// True if the sketch has no curves, or if a curve has an end that touches no other curve. Then sketchFace cannot make a shape,
// and the slow test is not necessary. This is the usual condition while the user draws. connect() in kernel.cpp uses the same ends.
static bool openEnd(const Sketch& s) {
    struct Tip { V2 p; int geo; }; std::vector<Tip> ends; bool any = false;
    for (auto& g : s.geos) {
        if (!g.outline.empty()) any = true;   // The letters of a text are always closed.
        if (g.construction || g.type == Geo::Point) continue;
        any = true; if (g.type == Geo::Circle || (g.type == Geo::Ellipse && !g.part()) || (g.type == Geo::Spline && g.pts.empty())) continue;
        V2 p = g.at(g.first()), q = g.at(g.last());
        if (std::hypot(p.x - q.x, p.y - q.y) < 1e-5) continue;
        ends.push_back({p, g.id}); ends.push_back({q, g.id});
    }
    if (!any) return true;
    const double far = 2e-4;   // connect() joins ends that are nearer than 1e-4.
    std::sort(ends.begin(), ends.end(), [](const Tip& a, const Tip& b) { return a.p.x < b.p.x; });
    for (size_t i = 0; i < ends.size(); ++i) {
        bool found = false;
        for (size_t k = i; k-- > 0 && ends[i].p.x - ends[k].p.x <= far && !found;) found = ends[k].geo != ends[i].geo && std::hypot(ends[i].p.x - ends[k].p.x, ends[i].p.y - ends[k].p.y) <= far;
        for (size_t k = i + 1; k < ends.size() && ends[k].p.x - ends[i].p.x <= far && !found; ++k) found = ends[k].geo != ends[i].geo && std::hypot(ends[i].p.x - ends[k].p.x, ends[i].p.y - ends[k].p.y) <= far;
        if (!found) return true;
    }
    return false;
}
// True if the two sketches give the same shape. Then the result of the test for a closed shape is the same.
static bool sameCurves(const Sketch& a, const Sketch& b) {
    if (a.geos.size() != b.geos.size()) return false;
    for (size_t i = 0; i < a.geos.size(); ++i) if (!sameGeo(a.geos[i], b.geos[i])) return false;
    // connect() uses these constraints to select the curve that continues at a point with more than two curves.
    auto joins = [](const Sketch& s) { std::vector<std::array<int, 4>> v; for (auto& k : s.cons) if (k.type == Con::Coincident || k.type == Con::Tangent) v.push_back({k.a.geo, k.a.pos, k.b.geo, k.b.pos}); return v; };
    return joins(a) == joins(b);
}
json Session::state(std::map<int, SketchShown>* sketches) {
    absorb();
    auto r = result(); json vs = json::array(), fs = json::array(), ss = json::object(), bs = json::array();
    std::map<std::string, double> v; std::string e; evalVariables(doc_.vars, v, e);
    for (auto& x : doc_.vars) vs.push_back({{"name", x.name}, {"expr", x.expr}, {"value", v.count(x.name) ? v[x.name] : 0.0}});
    json sizes = json::array(); for (auto& f : doc_.features) if (f.sketch) for (auto& k : f.sketch->cons) if (!k.name.empty()) sizes.push_back({{"name", k.name}, {"value", k.value}, {"sketch", f.id}, {"constraint", k.id}});
    for (auto& [id, b] : r->bodies) bs.push_back(id);
    std::map<int, gp_Ax3> planes; std::map<int, Shown> kept;
    for (auto& f : doc_.features) {
        json o = f.p; for (auto* k : {"edge_sigs", "frame", "face_sig", "now", "start", "edge_sig", "corners", "points", "neutral_sig", "home", "corner_sig"}) o.erase(k); if (o.erase("areas")) o["area_count"] = f.p["areas"].size(); if (o.erase("plane_sig")) o["plane_face"] = true; if (o.erase("plane_sig2")) o["plane_face2"] = true; o.erase("chord"); if (o.erase("mid_sig")) o["plane_kind"] = "middle"; else if (o.erase("round")) o["plane_kind"] = "tangent"; else if (o.erase("across_sig") || o.contains("across_sketch")) o["plane_kind"] = "across"; if (o.erase("axis_sig")) o[flag(o, "axis_is_face") ? "axis_face" : "axis_edge"] = true; o.erase("axis_is_face"); if (f.p.contains("face_sigs")) { o["face_count"] = f.p["face_sigs"].size(); o.erase("face_sigs"); } if (o.erase("own_sigs")) { for (auto* k : {"to_sigs", "own_faces", "to_faces"}) o.erase(k); o["pair_count"] = f.p["own_sigs"].size(); if (f.p.contains("now") && f.p["now"].contains("rest")) o["rest"] = f.p["now"]["rest"]; } if (o.erase("to_sig")) o["to_face"] = true; if (o.erase("to_sig2")) o["to_face2"] = true; if (o.erase("path_sigs")) o["path_count"] = f.p["path_sigs"].size(); if (f.p.contains("edge_sigs")) o["edge_count"] = f.p["edge_sigs"].size();
        if (f.type == "lid" && text(f.p, "kind", "edge") == "screws") try { const LidScrews q = lidScrews(f.p, v); o["usual"] = {{"post", q.post}, {"post_depth", q.deep}}; o["screws"] = q.automatic ? f.p.contains("now") && f.p["now"].contains("places") ? f.p["now"]["places"].size() : 0 : q.at.size(); } catch (const KernelError&) {}   // Also the sizes from the table
        if (f.type == "fill" && f.p.contains("now") && f.p["now"].contains("shapes")) o["shapes"] = f.p["now"]["shapes"];
        if (o.erase("way")) { json l = json::array(); for (auto& x : f.p["way"]) l.push_back(x.contains("at") ? x["at"] : json(x.contains("corner") ? "corner" : "center")); o["points"] = l; }
        o.erase("auto_body"); if (!num(o, "body") && f.p.contains("now") && num(f.p["now"], "body")) o["body"] = f.p["now"]["body"];
        if (f.type == "loft") { o["sketches"] = sectionsOf(f.p); o.erase("more"); }
        o.erase("set"); if (f.part) {   // The variables of an inserted part
            std::map<std::string, double> own; try { own = f.part->vars(setOf(f.p, v)); } catch (const KernelError&) {}
            json l = json::array(); const json set = f.p.value("set", json::object());
            for (auto& x : f.part->doc().vars) { const bool c = set.contains(x.name); l.push_back({{"name", x.name}, {"expr", c ? set[x.name].get<std::string>() : x.expr}, {"value", own.count(x.name) ? own[x.name] : 0.0}, {"changed", c}}); }
            o["part_vars"] = l;
        }
        if (f.cage) { o["mesh_id"] = f.cage->id; o["face_count"] = f.cage->mesh.faces.size(); }   // The interface reads the mesh again if mesh_id is different.
        o["id"] = f.id; o["type"] = f.type; o["name"] = f.name; o["suppressed"] = f.suppressed; o["error"] = r->errors.count(f.id) ? r->errors.at(f.id) : "";
        if (f.type == "gear") try { const GearSize q = gearSize(gearOf(f.p, v)); o["pitch_diameter"] = q.pitch; o["tip_diameter"] = q.tip; o["root_diameter"] = q.root; } catch (const KernelError&) {}   // For the panel: two gears need the distance (pitch 1 + pitch 2) / 2.
        if (f.type == "bolt" || f.type == "nut") try { const BoltShape b = boltOf(f, v); o["usual"] = {{"pitch", b.pitch}, {"width", b.width}, {"height", f.type == "nut" ? b.nut : b.head}}; } catch (const KernelError&) {}   // For the panel: the sizes that the user did not type
        fs.push_back(o);
        if (!f.sketch) continue;
        gp_Ax3 a; json now; const Feature* pad = f.p.contains("cap") ? doc_.find(num(f.p, "cap")) : nullptr;
        bool face = f.p.contains("face_sig") && (!(pad && !toFace(pad->p)) || (f.p.contains("now") && f.p["now"].contains("t0")));   // Only the worker knows the plane of such a sketch.
        static const std::map<int, TopoDS_Shape> none;
        if (face || f.p.contains("edge_sig") || f.p.contains("across_sig") || f.p.contains("corners")) a = planes[f.id] = r->planes.count(f.id) ? r->planes.at(f.id) : fromFrame(f.p.at(f.p.contains("start") ? "start" : "frame"));
        else try { a = sketchPlane(doc_, f, v, planes, none, now); planes[f.id] = a; } catch (...) {}
        Shown& w = kept[f.id] = std::move(shown_[f.id]);
        if (w.tested != f.sketch && !(dragging_ && w.tested)) {
            const bool same = w.tested && sameCurves(*w.tested, *f.sketch); w.tested = f.sketch;
            if (same) {} else if (openEnd(*f.sketch)) w.closed = false;
            else try { sketchFace(*f.sketch, basePlane("XY")); w.closed = true; } catch (const KernelError&) { w.closed = false; }
        }
        const SolveResult& q = solved(f, v); SketchShown x{f.sketch, a, w.closed, q.dof, q.conflicting, q.redundant, q.freeGeos};
        if (sketches) { (*sketches)[f.id] = std::move(x); continue; }   // The caller makes its data only for the curves that changed.
        json all = sketchHead(x), gs = json::array(), cs = json::array();
        for (auto& g : f.sketch->geos) gs.push_back(geoState(g, std::count(x.free.begin(), x.free.end(), g.id) > 0));
        for (auto& k : f.sketch->cons) cs.push_back(conState(k));
        all["geos"] = std::move(gs); all["constraints"] = std::move(cs); ss[std::to_string(f.id)] = std::move(all);
    }
    shown_ = std::move(kept);
    json look = json::object();
    for (auto& [k, x] : doc_.solids.items()) if (const int id = std::stoi(k); r->bodies.count(id)) { json o = x; if (o.erase("print")) o["print_face"] = printFace_.count(id) ? printFace_.at(id) : 0; look[k] = o; }
    json jl = json::array(); if (!doc_.joints.empty()) { const auto all = joints(doc_.joints); for (size_t i = 0; i < all.size(); ++i) if (r->bodies.count(all[i].body) && (!all[i].to || r->bodies.count(all[i].to))) {
        json o = doc_.joints[i]; for (auto* k : {"sig", "t", "face", "on"}) o.erase(k); const gp_Pnt p = all[i].axis.Location(); const gp_Dir v = all[i].axis.Direction(); o["at"] = {p.X(), p.Y(), p.Z()}; o["dir"] = {v.X(), v.Y(), v.Z()}; o["gone"] = !all[i].good; if (all[i].gear) o["ratio"] = all[i].ratio; jl.push_back(std::move(o));
    } }
    json clays = json::array(); for (auto& s : doc_.sculptures) clays.push_back({{"id", s.id}, {"name", s.name}, {"color", s.color}, {"hidden", s.hidden}, {"how", s.how}, {"replaces", s.replaces}, {"stamp", s.stamp}});
    json pictures = json::array(); for (auto& p : doc_.pictures) pictures.push_back({{"sketch", p.sketch}, {"x", p.x}, {"y", p.y}, {"width", p.w}, {"height", p.h}, {"angle", p.angle}, {"strength", p.strength}, {"hidden", p.hidden}, {"stamp", p.stamp}, {"camera", {p.eyeX, p.eyeY, p.eye}}, {"sizes", sizesOf(p)}});
    return {{"can_undo", !undo_.empty()}, {"can_redo", !redo_.empty()}, {"undo_name", undo_.empty() ? "" : undo_.back().name}, {"redo_name", redo_.empty() ? "" : redo_.back().name}, {"sizes", sizes}, {"active_sketch", active_}, {"show_before", view_}, {"marker", doc_.marker}, {"scan", doc_.scan}, {"sculptures", clays}, {"pictures", pictures}, {"solids", look}, {"plate", doc_.plate}, {"joints", jl}, {"variables", vs}, {"features", fs}, {"bodies", bs}, {"sketches", ss}};
}
int Session::pickFace(int body, int t) { auto r = result(); auto it = r->bodies.find(body); return it == r->bodies.end() || t < 0 || t >= (int)it->second.mesh->triFace.size() ? 0 : it->second.mesh->triFace[t]; }
std::vector<float> Session::faceTriangles(int body, int face) {
    std::vector<float> out; auto r = result(); auto it = r->bodies.find(body); if (it == r->bodies.end()) return out;
    auto& m = *it->second.mesh; auto e = std::pair{m.triFace.begin(), m.triFace.end()};
    if (face) e = std::equal_range(m.triFace.begin(), m.triFace.end(), face);   // tessellate() goes through the faces in order.
    const size_t first = 3 * (e.first - m.triFace.begin()), last = 3 * (e.second - m.triFace.begin());
    out.reserve(3 * (last - first));
    for (size_t i = first; i < last; ++i) { const float* p = &m.pos[3 * m.tri[i]]; out.insert(out.end(), p, p + 3); }
    return out;
}
std::vector<float> Session::edgePoints(int body, int edge) {
    auto r = result(); auto it = r->bodies.find(body); if (it == r->bodies.end()) return {};
    auto& m = *it->second.mesh; for (size_t i = 0; i < m.edges.size(); ++i) if (m.edgeIds[i] == edge) return m.edges[i];
    return {};
}
int Session::pickEdge(int body, Vec3 p, double radius) {
    auto r = result(); auto it = r->bodies.find(body); if (it == r->bodies.end()) return 0;
    double best = radius * radius; int id = 0; auto& m = *it->second.mesh;
    for (size_t i = 0; i < m.edges.size(); ++i) for (size_t k = 0; k + 5 < m.edges[i].size(); k += 3) {
        const float* a = &m.edges[i][k]; double dx = a[3] - a[0], dy = a[4] - a[1], dz = a[5] - a[2], l = dx * dx + dy * dy + dz * dz;
        double t = l > 0 ? std::clamp(((p.x - a[0]) * dx + (p.y - a[1]) * dy + (p.z - a[2]) * dz) / l, 0.0, 1.0) : 0;
        double x = a[0] + t * dx - p.x, y = a[1] + t * dy - p.y, z = a[2] + t * dz - p.z, d = x * x + y * y + z * z;
        if (d < best) { best = d; id = m.edgeIds[i]; }
    }
    return id;
}
MeshHit Session::pickRay(int body, Vec3 o, Vec3 d) { auto r = result(); auto it = r->bodies.find(body); return it == r->bodies.end() ? MeshHit() : rayMesh(*it->second.mesh, o, d); }
Session::RayHit Session::pickEdgeRay(int body, Vec3 o, Vec3 dir, double angle) {
    RayHit h; h.angle = angle;
    auto r = result(); auto it = r->bodies.find(body); if (it == r->bodies.end()) return h;
    const gp_XYZ from(o.x, o.y, o.z); gp_XYZ d(dir.x, dir.y, dir.z);
    if (d.Modulus() < 1e-12) return h;
    d.Normalize(); auto& m = *it->second.mesh;
    for (size_t i = 0; i < m.edges.size(); ++i) for (size_t k = 0; k + 5 < m.edges[i].size(); k += 3) {
        const float* f = &m.edges[i][k]; const gp_XYZ a(f[0], f[1], f[2]), e = gp_XYZ(f[3], f[4], f[5]) - a, w = a - from;
        const double b = d * e, c = e * e, det = c - b * b;                 // The length of d is 1.
        double u = det > 1e-12 * c ? std::clamp((b * (d * w) - e * w) / det, 0.0, 1.0) : 0;
        double t = d * (w + e * u);
        if (t < 0) { t = 0; u = c > 0 ? std::clamp(-(e * w) / c, 0.0, 1.0) : 0; }   // The segment is behind the start.
        const gp_XYZ p = a + e * u; const double far = (p - from).Modulus(), q = (p - from - d * t).Modulus() / std::max(far, 1.0);
        if (q < h.angle) { h.angle = q; h.edge = m.edgeIds[i]; h.p = {p.X(), p.Y(), p.Z()}; }
    }
    return h;
}
}
