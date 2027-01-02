// SPDX-License-Identifier: LGPL-2.1-or-later
// Functions that read and write JSON values, references to faces and edges, and movements. See session_util.h.
#include "session_util.h"
#include <BRepAdaptor_Surface.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <gp_Lin.hxx>
namespace vrcad {
[[noreturn]] void bad(const std::string& t) { throw KernelError{t}; }
Con conFrom(const std::string& s) { for (int i = 0; i < (int)std::size(kCon); ++i) if (i != 16 && i != 17 && s == kCon[i]) return (Con)i; bad("Unknown constraint: " + s); }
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
int num(const json& c, const char* k, int def) { return c.contains(k) && c[k].is_number() ? (int)std::llround(c[k].get<double>()) : def; }
bool flag(const json& c, const char* k) { return c.contains(k) && c[k].is_boolean() && c[k].get<bool>(); }
std::string text(const json& c, const char* k, const std::string& def) {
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
double value(const json& p, const char* k, const std::map<std::string, double>& v, const char* def) {
    std::string t = text(p, k, def ? def : ""); std::string err; double x;
    if (t.empty()) bad(std::string("The value is missing: ") + k);
    if (!evalExpr(t, v, x, err)) bad(err);
    if (!(std::fabs(x) <= kLargest)) bad("The value is too large");
    return x;
}
json sig(const EdgeSig& e) {
    auto v = [](Vec3 p) { return json{p.x, p.y, p.z}; };
    return {{"i", e.index}, {"n", e.count}, {"m", v(e.mid)}, {"l", e.length}, {"k", e.kind}, {"o", e.other}, {"d", v(e.dir)}, {"c", v(e.at)}, {"r", e.radius}, {"b", v(e.rel)}};
}
EdgeSig sig(const json& j) {
    auto v = [&](const char* k) { return j.contains(k) ? Vec3{j.at(k).at(0), j.at(k).at(1), j.at(k).at(2)} : Vec3{}; };
    return {j.at("i"), j.at("n"), v("m"), j.at("l"), j.value("k", 0), j.value("o", 0), v("d"), v("c"), v("b"), j.value("r", 0.0)};
}
json cornerJson(const Corner& c) { return {{"a", sig(c.a)}, {"b", sig(c.b)}, {"p", {c.p.x, c.p.y, c.p.z}}}; }
Corner corner(const json& j) { auto& p = j.at("p"); return {sig(j.at("a")), sig(j.at("b")), {p.at(0), p.at(1), p.at(2)}}; }
const json& refs(const json& p, const char* k) { return p.contains("now") && p["now"].contains(k) ? p["now"][k] : p.at(k); }
json trsfJson(const gp_Trsf& t) { json j = json::array(); for (int i = 1; i <= 3; ++i) for (int k = 1; k <= 4; ++k) j.push_back(t.Value(i, k)); return j; }
gp_Trsf trsf(const json& j) { gp_Trsf t; t.SetValues(j.at(0), j.at(1), j.at(2), j.at(3), j.at(4), j.at(5), j.at(6), j.at(7), j.at(8), j.at(9), j.at(10), j.at(11)); return t; }
gp_Trsf moveOf(const Moves& m, int body) { auto it = m.find(body); return it == m.end() ? gp_Trsf() : it->second; }
static gp_Trsf movedBefore(const json& p, int body) { const std::string k = std::to_string(body); return p.contains("now") && p["now"].contains("t") && p["now"]["t"].contains(k) ? trsf(p["now"]["t"][k]) : gp_Trsf(); }
bool sameMove(const gp_Trsf& a, const gp_Trsf& b) { for (int i = 1; i <= 3; ++i) for (int k = 1; k <= 4; ++k) if (std::fabs(a.Value(i, k) - b.Value(i, k)) > 1e-12) return false; return true; }
gp_Trsf movedSince(const json& p, int body, const Moves& m) { const gp_Trsf a = movedBefore(p, body), b = moveOf(m, body); return sameMove(a, b) ? gp_Trsf() : b * a.Inverted(); }
TopoDS_Shape movedShape(const TopoDS_Shape& s, const gp_Trsf& t) { return BRepBuilderAPI_Transform(s, t, true).Shape(); }
Vec3 movedPoint(Vec3 p, const gp_Trsf& t) { gp_Pnt q(p.x, p.y, p.z); q.Transform(t); return {q.X(), q.Y(), q.Z()}; }
Vec3 movedDir(Vec3 p, const gp_Trsf& t) { gp_Vec q(p.x, p.y, p.z); q.Transform(t); q /= std::fabs(t.ScaleFactor()); return {q.X(), q.Y(), q.Z()}; }
EdgeSig movedSig(EdgeSig e, const gp_Trsf& t) { if (t.Form() == gp_Identity) return e; e.mid = movedPoint(e.mid, t); e.at = movedPoint(e.at, t); e.dir = movedDir(e.dir, t); const double k = std::fabs(t.ScaleFactor()); e.length *= e.kind > 10 ? k * k : k; e.radius *= k; return e; }   // The "length" of a face is its area.
Corner movedCorner(Corner c, const gp_Trsf& t) { c.a = movedSig(c.a, t); c.b = movedSig(c.b, t); c.p = movedPoint(c.p, t); return c; }
gp_Trsf refMove(const json& p, const char* k, int body, const Moves& m) { return p.contains("now") && p["now"].contains(k) ? movedSince(p, body, m) : gp_Trsf(); }
std::vector<EdgeSig> refSigs(const json& p, const char* k, int body, const Moves& m) { const gp_Trsf t = refMove(p, k, body, m); std::vector<EdgeSig> e; for (auto& x : refs(p, k)) e.push_back(movedSig(sig(x), t)); return e; }
int faceOf(const TopoDS_Shape& s, const json& p, const char* k, json& now, int body, const Moves& m, bool face) { std::vector<EdgeSig> e{movedSig(sig(refs(p, k)), refMove(p, k, body, m))}; if (!findItems(s, e, face)) return 0; now[k] = sig(e[0]); return e[0].index; }
EdgeSig sameTube(const TopoDS_Shape& s, const EdgeSig& e, bool sameRadius) {
    constexpr int kCylinder = 12; if (e.kind != kCylinder) return {};   // EdgeSig::kind
    TopTools_IndexedMapOfShape f; TopExp::MapShapes(s, TopAbs_FACE, f); EdgeSig best; double low = 1e300; const gp_Lin axis(gp_Pnt(e.at.x, e.at.y, e.at.z), gp_Dir(e.dir.x, e.dir.y, e.dir.z));
    const double known = Track::tube(s, e), radius = known > 0 ? known : e.radius;   // All sizes can change together
    for (int i = 1; i <= f.Extent(); ++i) {
        if (BRepAdaptor_Surface(TopoDS::Face(f(i)), false).GetType() != GeomAbs_Cylinder) continue;
        const EdgeSig q = faceSig(s, i); if (std::fabs(q.dir.x * e.dir.x + q.dir.y * e.dir.y + q.dir.z * e.dir.z) < 1 - 1e-8 || axis.Distance(gp_Pnt(q.at.x, q.at.y, q.at.z)) > 1e-4) continue;
        const double d = std::fabs(q.radius - radius); if ((!sameRadius || d < 1e-4) && (d < low - 1e-6 || (d < low + 1e-6 && q.length > best.length))) { low = std::min(low, d); best = q; }   // The largest face with the nearest radius
    }
    return best;
}
int sameTube(const TopoDS_Shape& s, const json& p, const char* k, json& now, int body, const Moves& m, bool sameRadius) {
    const EdgeSig q = sameTube(s, movedSig(sig(refs(p, k)), refMove(p, k, body, m)), sameRadius); if (q.index) now[k] = sig(q); return q.index;
}
}
