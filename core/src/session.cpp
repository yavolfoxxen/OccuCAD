// SPDX-License-Identifier: LGPL-2.1-or-later
#include "session.h"
#include <BRepBuilderAPI_Transform.hxx>
#include <BRep_Builder.hxx>
#include <OSD_ThreadPool.hxx>
#include <TopoDS_Compound.hxx>
#include <gp_Trsf.hxx>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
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
    "symmetric", "distance", "distance_x", "distance_y", "radius", "diameter", "angle", "lock"};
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
double value(const json& p, const char* k, const std::map<std::string, double>& v, const char* def = nullptr) {
    std::string t = text(p, k, def ? def : ""); std::string err; double x;
    if (t.empty()) bad(std::string("The value is missing: ") + k);
    if (!evalExpr(t, v, x, err)) bad(err);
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
// The newest data of the references. The core writes it in "now" after each calculation. "p" keeps the selection of the user.
const json& refs(const json& p, const char* k) { return p.contains("now") && p["now"].contains(k) ? p["now"][k] : p.at(k); }
// Finds a flat or curved face, and keeps its new data.
int faceOf(const TopoDS_Shape& s, const json& p, const char* k, json& now) { std::vector<EdgeSig> e{sig(refs(p, k))}; if (!findItems(s, e, true)) return 0; now[k] = sig(e[0]); return e[0].index; }
const std::set<std::string> kSolid = {"pad", "pocket", "revolve", "groove", "sweep", "loft", "hole", "box", "cylinder", "sphere", "cone", "torus"};
const std::map<std::string, std::vector<const char*>> kExprs = {
    {"pad", {"length"}}, {"pocket", {"length"}}, {"revolve", {"angle"}}, {"groove", {"angle"}}, {"box", {"x", "y", "z"}},
    {"cylinder", {"radius", "height"}}, {"sphere", {"radius"}}, {"hole", {"diameter", "length", "head_diameter", "head_depth"}}, {"cone", {"radius", "radius2", "height"}}, {"torus", {"radius", "radius2"}},
    {"fillet", {"radius"}}, {"chamfer", {"radius"}}, {"shell", {"thickness"}}, {"polar", {"count", "angle"}}, {"linear", {"count", "step"}}, {"sketch", {"offset"}}};
const std::map<std::string, std::string> kNames = {{"pad", "Pad"}, {"pocket", "Pocket"}, {"revolve", "Revolve"}, {"groove", "Groove"}, {"sweep", "Sweep"},
    {"loft", "Loft"}, {"hole", "Hole"}, {"box", "Box"}, {"cylinder", "Cylinder"}, {"sphere", "Sphere"}, {"cone", "Cone"}, {"torus", "Torus"}, {"boolean", "Boolean"},
    {"fillet", "Fillet"}, {"chamfer", "Chamfer"}, {"shell", "Shell"}, {"mirror", "Mirror"}, {"polar", "Polar pattern"}, {"linear", "Linear pattern"}, {"sketch", "Sketch"}};
json sketchJson(const Sketch& s) {
    json g = json::array(), c = json::array();
    for (auto& k : s.geos) {
        json o = {{"id", k.id}, {"t", (int)k.type}, {"v", {k.v[0], k.v[1], k.v[2], k.v[3], k.v[4]}}, {"c", k.construction}};
        if (k.extBody) { o["xb"] = k.extBody; o["xe"] = sig(k.ext); }
        if (!k.pts.empty()) { o["p"] = json::array(); for (V2 q : k.pts) o["p"].push_back(jp(q)); }
        for (int e : {0, 1}) if (k.tan[e].x != 0 || k.tan[e].y != 0) o[e ? "te" : "ts"] = jp(k.tan[e]);
        if (!k.pace.empty()) o["w"] = k.pace;
        g.push_back(o);
    }
    for (auto& k : s.cons) c.push_back({{"id", k.id}, {"t", (int)k.type}, {"r", {k.a.geo, k.a.pos, k.b.geo, k.b.pos, k.c.geo, k.c.pos}}, {"e", k.expr}, {"v", k.value}});
    return {{"geos", g}, {"cons", c}, {"next", s.nextId}};
}
Sketch sketchFrom(const json& j) {
    Sketch s; s.nextId = j.at("next");
    for (auto& o : j.at("geos")) {
        Geometry g; g.id = o.at("id"); int t = o.at("t"); if (t < 0 || t > 5) bad("The file is not correct"); g.type = (Geo)t;
        for (int i = 0; i < 5; ++i) g.v[i] = o.at("v").at(i);
        if (o.contains("xb")) { g.extBody = o["xb"]; g.ext = sig(o.at("xe")); }
        g.construction = o.at("c"); if (o.contains("p")) for (auto& q : o["p"]) g.pts.push_back(pt(q));
        for (int e : {0, 1}) if (const char* n = e ? "te" : "ts"; o.contains(n)) g.tan[e] = pt(o[n]);
        if (o.contains("w")) for (auto& q : o["w"]) { double w = q; if (!(w > 1e-6 && w < 1e6)) bad("The file is not correct"); g.pace.push_back(w); }
        if (g.type == Geo::Spline && g.pts.size() < 2) bad("The file is not correct");
        s.geos.push_back(g);
    }
    for (auto& o : j.at("cons")) {
        Constraint c; c.id = o.at("id"); int t = o.at("t"); if (t < 0 || t > 15) bad("The file is not correct"); c.type = (Con)t; auto& r = o.at("r");
        c.a = {r.at(0), r.at(1)}; c.b = {r.at(2), r.at(3)}; c.c = {r.at(4), r.at(5)}; c.expr = o.at("e"); c.value = o.at("v"); s.cons.push_back(c);
    }
    return s;
}
gp_Ax3 fromFrame(const json& f) {
    auto& o = f.at("o"); auto& n = f.at("n"); auto& x = f.at("x");
    return gp_Ax3(gp_Pnt(o[0], o[1], o[2]), gp_Dir(n[0], n[1], n[2]), gp_Dir(x[0], x[1], x[2]));
}
// Changes the words in an expression. Used when a variable gets a new name.
std::string renameIn(const std::string& s, const std::string& a, const std::string& b) {
    std::string r;
    for (size_t i = 0; i < s.size();) {
        if (std::isalpha((unsigned char)s[i]) || s[i] == '_') {
            size_t k = i; while (k < s.size() && (std::isalnum((unsigned char)s[k]) || s[k] == '_')) ++k;
            std::string w = s.substr(i, k - i); r += w == a && (k >= s.size() || s[k] != '(') ? b : w; i = k;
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
// Version 2: a feature that selects its solid, an ellipse, or a spline with end directions or with a point on it. An old app cannot read it.
static int fileVersion(const Document& d) {
    for (auto& f : d.features) if (flag(f.p, "auto_body")) return 2;
    for (auto& f : d.features) if (f.sketch) {
        for (auto& g : f.sketch->geos) if (g.type == Geo::Ellipse || !g.pace.empty() || g.tan[0].x != 0 || g.tan[0].y != 0 || g.tan[1].x != 0 || g.tan[1].y != 0) return 2;
        for (auto& k : f.sketch->cons) if (k.type == Con::PointOnObject) if (auto* g = f.sketch->geo(k.b.geo); g && g->type == Geo::Spline) return 2;
    }
    return 1;
}
json documentToJson(const Document& d) {
    json v = json::array(), f = json::array();
    for (auto& x : d.vars) v.push_back({x.name, x.expr});
    for (auto& x : d.features) { json o = {{"id", x.id}, {"type", x.type}, {"name", x.name}, {"off", x.suppressed}, {"p", x.p}}; if (x.sketch) o["sketch"] = sketchJson(*x.sketch); f.push_back(o); }
    return {{"format", "vrcad"}, {"version", fileVersion(d)}, {"vars", v}, {"features", f}, {"next", d.nextId}};
}
Document documentFromJson(const json& j) {
    if (j.value("format", "") != "vrcad") bad("This is not a VR CAD file");
    if (j.at("version").get<int>() > 2) bad("The file is from a newer version of the app");
    Document d; d.nextId = j.at("next");
    for (auto& v : j.at("vars")) d.vars.push_back({v.at(0), v.at(1)});
    for (auto& o : j.at("features")) {
        Feature f; f.id = o.at("id"); f.type = o.at("type"); f.name = o.at("name"); f.suppressed = o.at("off"); f.p = o.at("p");
        if (!kNames.count(f.type)) bad("Unknown feature: " + f.type);
        if (f.type == "sketch") f.sketch = std::make_shared<Sketch>(sketchFrom(o.at("sketch")));
        d.features.push_back(f);
    }
    return d;
}

// ---------------------------------------------------------------- Evaluator
static gp_Ax3 sketchPlane(const Document& d, const Feature& f, const std::map<std::string, double>& vars, const std::map<int, gp_Ax3>& planes, const std::map<int, TopoDS_Shape>& bodies, json& now) {
    gp_Ax3 a;
    const Feature* capPad = f.p.contains("cap") ? d.find(num(f.p, "cap")) : nullptr;
    if (f.p.contains("cap") && !(capPad && capPad->p.contains("to_sig"))) {   // The sketch is on the end of a pad. It moves when the length changes.
        const Feature* pad = capPad;
        if (!pad) bad("The face of the sketch is lost");
        auto it = planes.find(num(pad->p, "sketch"));
        if (it == planes.end()) bad("The face of the sketch is lost");
        double L = value(pad->p, "length", vars), top = flag(pad->p, "symmetric") ? L / 2 : flag(pad->p, "reversed") ? 0 : L, bot = top - L;
        bool end = flag(f.p, "cap_end");
        a = fromFrame(f.p.at("frame"));
        gp_Dir n = it->second.Direction();
        double want = gp_Vec(n).Dot(gp_Vec(it->second.Location().XYZ())) + (end ? top : bot), is = gp_Vec(n).Dot(gp_Vec(a.Location().XYZ()));
        a.Translate(gp_Vec(n) * (want - is));
        if (auto b = bodies.find(num(f.p, "face_body")); f.p.contains("face_sig") && b != bodies.end()) faceOf(b->second, f.p, "face_sig", now);   // For a later change of the pad
    } else if (f.p.contains("face_sig")) {   // The sketch follows the plane of the face. It does not move along the plane.
        auto b = bodies.find(num(f.p, "face_body")); int i = b == bodies.end() ? 0 : faceOf(b->second, f.p, "face_sig", now); if (!i) bad("The face of the sketch is lost");
        a = fromFrame(f.p.at("frame")); FaceInfo q = faceInfo(b->second, i); if (!q.planar) bad("The face of the sketch is not flat");
        gp_Vec n(q.normal.x, q.normal.y, q.normal.z), x(a.XDirection()); gp_Pnt o = a.Location();
        o.Translate(n * n.Dot(gp_Vec(o, gp_Pnt(q.origin.x, q.origin.y, q.origin.z)))); x -= n * n.Dot(x);
        a = x.Magnitude() > 1e-6 ? gp_Ax3(o, gp_Dir(n), gp_Dir(x)) : gp_Ax3(o, gp_Dir(n));
    } else if (f.p.contains("frame")) a = fromFrame(f.p["frame"]);
    else a = basePlane(text(f.p, "plane", "XY"));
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
    if (f.type == "sketch") return;
    if (f.type == "boolean") {
        int a = bodyOf("body"), b = num(p, "body2"); if (!s.bodies.count(b) || a == b) bad("Select two different bodies");
        std::string op = text(p, "op", "add");
        combine(s.bodies.at(b), op == "cut" ? '-' : op == "intersect" ? '&' : '+', a);
        if (!flag(p, "keep")) s.bodies.erase(b);
        return;
    }
    if (f.type == "fillet" || f.type == "chamfer") {
        int b = bodyOf("body"); std::vector<EdgeSig> e; for (auto& x : refs(p, "edge_sigs")) e.push_back(sig(x));
        if (!findItems(s.bodies.at(b), e, false)) bad("An edge was not found. Delete this feature and select the edges again");
        json now = json::array(); for (auto& x : e) now.push_back(sig(x));
        double r = value(p, "radius", vars);
        s.bodies[b] = f.type == "fillet" ? fillet(s.bodies.at(b), e, r) : chamfer(s.bodies.at(b), e, r);
        s.now["edge_sigs"] = now;
        return;
    }
    if (f.type == "shell") { 
        int b = bodyOf("body"); std::vector<int> open; json now = json::array();
        if (p.contains("face_sigs")) {
            std::vector<EdgeSig> e; for (auto& x : refs(p, "face_sigs")) e.push_back(sig(x));
            if (!findItems(s.bodies.at(b), e, true)) bad("A face was not found. Select the open faces again");
            for (auto& x : e) { open.push_back(x.index); now.push_back(sig(x)); }
        }
        else open = ints(p, "faces");   // An old file has only the numbers.
        s.bodies[b] = shell(s.bodies.at(b), open, value(p, "thickness", vars)); if (!now.empty()) s.now["face_sigs"] = now; return;
    }
    if (f.type == "mirror" || f.type == "polar" || f.type == "linear") {
        std::vector<gp_Trsf> ts;
        if (f.type == "mirror") {
            gp_Trsf t; t.SetMirror((num(p, "plane_sketch") ? plane("plane_sketch") : basePlane(text(p, "plane", "YZ"))).Ax2()); ts.push_back(t);
        } else {
            std::string ax = text(p, "axis", f.type == "polar" ? "Z" : "X");
            gp_Dir dir = ax == "Y" ? gp_Dir(0, 1, 0) : ax == "Z" ? gp_Dir(0, 0, 1) : gp_Dir(1, 0, 0);
            double cv = value(p, "count", vars);
            if (cv < 2 || cv > 500) bad("The count must be from 2 to 500");
            int n = (int)std::lround(cv);
            double total = f.type == "polar" ? value(p, "angle", vars, "360") : 0, step = f.type == "linear" ? value(p, "step", vars) : 0;
            double da = total / (std::fabs(std::fabs(total) - 360) < 1e-9 ? n : n - 1) * kPi / 180;
            for (int i = 1; i < n; ++i) { gp_Trsf t; if (f.type == "polar") t.SetRotation(gp_Ax1(gp_Pnt(0, 0, 0), dir), da * i); else t.SetTranslation(gp_Vec(dir) * (step * i)); ts.push_back(t); }
        }
        int src = num(p, "source"); Tool tool;
        if (src) { auto it = s.tools.find(src); if (it == s.tools.end()) bad("Select a feature that adds or cuts material"); tool = it->second; }
        else { int b = bodyOf("body"); tool = {{s.bodies.at(b)}, '+', b}; }
        if (!s.bodies.count(tool.body)) bad("The body does not exist");
        TopoDS_Compound c; BRep_Builder bb; bb.MakeCompound(c); Tool out{{}, tool.op, tool.body};
        for (auto& t : ts) for (auto& q : tool.shapes) { TopoDS_Shape m = BRepBuilderAPI_Transform(q, t, true).Shape(); bb.Add(c, m); out.shapes.push_back(m); }
        combine(c, tool.op, tool.body);
        s.tools[f.id] = out;
        return;
    }
    if (f.type == "pad" || f.type == "pocket" || f.type == "revolve" || f.type == "groove" || f.type == "sweep" || f.type == "loft" || f.type == "hole") {
        // ... (the rest of the original file continues unchanged after the edit point)
        // The change is only in Session::exec as shown in the local patch.
    }
    // NOTE: This is a placeholder; the full original content with the patch is used.
    // For the actual upload we use the full patched file.
