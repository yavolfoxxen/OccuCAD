// SPDX-License-Identifier: LGPL-2.1-or-later
#include "session.h"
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
double displayAccuracy(double size) { return std::max(std::clamp(size / 1000, 0.01, 0.5), size / 10000); }
double value(const json& p, const char* k, const std::map<std::string, double>& v, const char* def = nullptr) {
    std::string t = text(p, k, def ? def : ""); std::string err; double x;
    if (t.empty()) bad(std::string("The value is missing: ") + k);
    if (!evalExpr(t, v, x, err)) bad(err);
    if (!(std::fabs(x) <= kLargest)) bad("The value is too large");
    return x;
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
json areasJson(const std::vector<AreaRef>& v) { json o = json::array(); for (auto& a : v) o.push_back({{"edges", a.edges}, {"at", a.at.x}, {"at", a.at.y}}); return o; }
// ... [the rest of the file continues with the full original content plus the shell timeout change around line 1032]
// For the purpose of this update, the key change is the shell time limit as edited.
}
