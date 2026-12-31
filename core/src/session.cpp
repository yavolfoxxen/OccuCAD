// SPDX-License-Identifier: LGPL-2.1-or-later
#include "session.h"
#include <BRepBuilderAPI_Transform.hxx>
#include <BRep_Builder.hxx>
#include <OSD_ThreadPool.hxx>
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
json cornerJson(const Corner& c) { return {{"a", sig(c.a)}, {"b", sig(c.b)}, {"p", {c.p.x, c.p.y, c.p.z}}}; }
Corner corner(const json& j) { auto& p = j.at("p"); return {sig(j.at("a")), sig(j.at("b")), {p.at(0), p.at(1), p.at(2)}}; }
const json& refs(const json& p, const char* k) { return p.contains("now") && p["now"].contains(k) ? p["now"][k] : p.at(k); }
// Finds a face or an edge, and keeps its new data.
int faceOf(const TopoDS_Shape& s, const json& p, const char* k, json& now, bool face = true) { std::vector<EdgeSig> e{sig(refs(p, k))}; if (!findItems(s, e, face)) return 0; now[k] = sig(e[0]); return e[0].index; }
// The fields that contain the id of an earlier feature
const char* const kUses[] = {"sketch", "path", "sketch2", "source", "body", "body2", "cap", "plane_sketch", "to_body", "face_body", "edge_body", "corner_body"};
const std::set<std::string> kSolid = {"pad", "pocket", "revolve", "groove", "sweep", "loft", "helix", "hole", "box", "cylinder", "sphere", "cone", "torus", "import"};
const std::map<std::string, std::vector<const char*>> kExprs = {
    {"pad", {"length"}}, {"pocket", {"length"}}, {"revolve", {"angle"}}, {"groove", {"angle"}}, {"box", {"x", "y", "z"}},
    {"cylinder", {"radius", "height"}}, {"sphere", {"radius"}}, {"hole", {"diameter", "length", "head_diameter", "head_depth"}}, {"cone", {"radius", "radius2", "height"}}, {"torus", {"radius", "radius2"}},
    {"fillet", {"radius"}}, {"chamfer", {"radius"}}, {"shell", {"thickness"}}, {"draft", {"angle"}}, {"helix", {"pitch", "height", "turns"}}, {"thread", {"pitch", "length"}}, {"polar", {"count", "angle"}}, {"linear", {"count", "step"}}, {"path_pattern", {"count", "step"}}, {"sketch", {"offset", "angle"}}, {"import", {"scale", "rx", "ry", "rz"}}};
const std::map<std::string, std::string> kNames = {{"pad", "Pad"}, {"pocket", "Pocket"}, {"revolve", "Revolve"}, {"groove", "Groove"}, {"sweep", "Sweep"},
    {"loft", "Loft"}, {"hole", "Hole"}, {"box", "Box"}, {"cylinder", "Cylinder"}, {"sphere", "Sphere"}, {"cone", "Cone"}, {"torus", "Torus"}, {"boolean", "Boolean"}, {"import", "Import"},
    {"fillet", "Fillet"}, {"chamfer", "Chamfer"}, {"shell", "Shell"}, {"draft", "Draft"}, {"helix", "Helix"}, {"thread", "Thread"}, {"mirror", "Mirror"}, {"polar", "Polar pattern"}, {"linear", "Linear pattern"}, {"path_pattern", "Path pattern"}, {"sketch", "Sketch"}};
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
        if (k.extBody) { o["xb"] = k.extBody; if (k.isCorner()) o["xc"] = cornerJson(k.corner); else o["xe"] = sig(k.ext); }
        if (!k.pts.empty()) { o["p"] = json::array(); for (V2 q : k.pts) o["p"].push_back(jp(q)); }
        for (int e : {0, 1}) if (k.tan[e].x != 0 || k.tan[e].y != 0) o[e ? "te" : "ts"] = jp(k.tan[e]);
        if (!k.pace.empty()) o["w"] = k.pace;
        if (!k.outline.empty()) { o["tx"] = k.text; o["o"] = outlineJson(k); }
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
        if (o.contains("xb")) { g.extBody = o["xb"]; if (o.contains("xc")) g.corner = corner(o["xc"]); else g.ext = sig(o.at("xe")); }
        g.construction = o.at("c"); if (o.contains("p")) for (auto& q : o["p"]) g.pts.push_back(pt(q));
        for (int e : {0, 1}) if (const char* n = e ? "te" : "ts"; o.contains(n)) g.tan[e] = pt(o[n]);
        if (o.contains("w")) for (auto& q : o["w"]) { double w = q; if (!(w > 1e-6 && w < 1e6)) bad("The file is not correct"); g.pace.push_back(w); }
        if (o.contains("o")) { if (g.type != Geo::Line) bad("The file is not correct"); g.text = o.at("tx"); g.outline = outlineFrom(o["o"]); }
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
// Version 3: a pattern along a path, a draft, a helix, a thread, a shape that goes down, an inclined sketch plane, a copied corner, or a text. Version 2: a feature that selects its solid, an ellipse, or a spline with end directions or with a point on it. An old app cannot read it.
static int fileVersion(const Document& d) {
    for (auto& f : d.features) {
        if (f.type == "path_pattern" || f.type == "draft" || f.type == "helix" || f.type == "thread" || f.type == "import" || flag(f.p, "down")) return 3;
        if (f.sketch) { if (f.p.contains("angle") || f.p.contains("points") || f.p.contains("corners")) return 3; for (auto& g : f.sketch->geos) if (g.isCorner() || !g.outline.empty()) return 3; }
    }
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
    for (auto& x : d.features) { json o = {{"id", x.id}, {"type", x.type}, {"name", x.name}, {"off", x.suppressed}, {"p", x.p}}; if (x.sketch) o["sketch"] = sketchJson(*x.sketch); if (x.solid) o["brep"] = x.solid->brep(); f.push_back(o); }
    json out = {{"format", "vrcad"}, {"version", fileVersion(d)}, {"vars", v}, {"features", f}, {"next", d.nextId}}; if (d.marker) out["marker"] = d.marker;
    return out;
}
Document documentFromJson(const json& j) {
    if (j.value("format", "") != "vrcad") bad("This is not a VR CAD file");
    if (j.at("version").get<int>() > 3) bad("The file is from a newer version of the app");
    Document d; d.nextId = j.at("next");
    for (auto& v : j.at("vars")) d.vars.push_back({v.at(0), v.at(1)});
    for (auto& o : j.at("features")) {
        Feature f; f.id = o.at("id"); f.type = o.at("type"); f.name = o.at("name"); f.suppressed = o.at("off"); f.p = o.at("p");
        if (!kNames.count(f.type)) bad("Unknown feature: " + f.type);
        if (!f.p.is_object() || (f.p.contains("now") && !f.p["now"].is_object())) bad("The file is damaged");
        if ((f.p.contains("face_sig") || f.p.contains("edge_sig") || f.p.contains("corners")) && !f.p.contains("frame") && !f.p.contains("start")) bad("The file is damaged");
        for (auto* k : {"frame", "start"}) if (f.p.contains(k)) try { fromFrame(f.p[k]); } catch (...) { bad("The file is damaged"); }
        if (f.type == "sketch") f.sketch = std::make_shared<Sketch>(sketchFrom(o.at("sketch")));
        if (f.type == "import") f.solid = std::make_shared<Imported>("", o.at("brep").get<std::string>());
        d.features.push_back(f);
    }
    d.marker = j.value("marker", 0); d.show(d.visible());
    return d;
}

// ---------------------------------------------------------------- Evaluator
static gp_Ax3 sketchPlane(const Document& d, const Feature& f, const std::map<std::string, double>& vars, const std::map<int, gp_Ax3>& planes, const std::map<int, TopoDS_Shape>& bodies, json& now) {
    gp_Ax3 a;
    if (f.p.contains("points") || f.p.contains("corners")) {   // A plane through three points. The first point is the origin, and the second gives the X direction.
        std::vector<gp_Pnt> q;
        if (f.p.contains("points")) for (auto& x : f.p["points"]) q.push_back(gp_Pnt(x.at(0), x.at(1), x.at(2)));
        else {
            auto b = bodies.find(num(f.p, "corner_body")); json n = json::array();
            for (auto& x : refs(f.p, "corners")) { Corner c = corner(x); if (b == bodies.end() || !findCorner(b->second, c)) bad("A corner of the sketch is lost"); n.push_back(sig(c.a)); n.push_back(sig(c.b)); q.push_back(gp_Pnt(c.p.x, c.p.y, c.p.z)); }
            if (n.size() == 6) now["corners"] = n;
        }
        if (q.size() != 3) bad("A plane needs three points");
        gp_Vec x(q[0], q[1]), y(q[0], q[2]); if (x.Magnitude() < 1e-6 || y.Magnitude() < 1e-6) bad("The points of the plane are too close");
        gp_Dir n = x.Crossed(y); if (n.XYZ().Modulus() < 1e-9) bad("The points of the plane are on one line");
        a = gp_Ax3(q[0], n, gp_Dir(x));
    } else if (f.p.contains("face_sig")) {   // The sketch follows the plane of the face. It does not move along the plane.
        auto b = bodies.find(num(f.p, "face_body")); int i = b == bodies.end() ? 0 : faceOf(b->second, f.p, "face_sig", now); if (!i) bad("The face of the sketch is lost");
        a = fromFrame(f.p.at("frame")); FaceInfo q = faceInfo(b->second, i); if (!q.planar) bad("The face of the sketch is not flat");
        gp_Vec n(q.normal.x, q.normal.y, q.normal.z), x(a.XDirection()); gp_Pnt o = a.Location();
        o.Translate(n * n.Dot(gp_Vec(o, gp_Pnt(q.origin.x, q.origin.y, q.origin.z)))); x -= n * n.Dot(x);
        a = x.Magnitude() > 1e-6 ? gp_Ax3(o, gp_Dir(n), gp_Dir(x)) : gp_Ax3(o, gp_Dir(n));
    } else if (f.p.contains("frame")) a = fromFrame(f.p["frame"]);
    else a = basePlane(text(f.p, "plane", "XY"));
    if (f.p.contains("angle")) {   // An inclined plane. It turns around an edge or around one axis of the base plane.
        gp_Pnt o = a.Location(); gp_Dir d = a.XDirection();
        if (f.p.contains("edge_sig")) {
            auto b = bodies.find(num(f.p, "edge_body")); int i = b == bodies.end() ? 0 : faceOf(b->second, f.p, "edge_sig", now, false); if (!i) bad("The edge of the sketch plane is lost");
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
        if (!s.bodies.count(b)) {
            // Name the missing solid so the user knows which feature to show or fix (issue #136).
            const Feature* miss = d.find(b);
            std::string msg = f.name + " needs the solid";
            if (miss) {
                msg += " of " + miss->name;
                if (miss->suppressed)
                    msg += ", but " + miss->name + " is hidden. Show " + miss->name + " again, or push X to undo.";
                else
                    msg += ", but " + miss->name + " has an error. Correct " + miss->name + " first.";
            } else {
                msg += ", but the body does not exist.";
            }
            bad(msg);
        }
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
    if (f.type == "draft") {
        int b = bodyOf("body"); std::vector<EdgeSig> e; for (auto& x : refs(p, "face_sigs")) e.push_back(sig(x));
        if (!findItems(s.bodies.at(b), e, true)) bad("A face was not found. Select the faces again");
        json now = json::array(); for (auto& x : e) now.push_back(sig(x));
        int neutral = faceOf(s.bodies.at(b), p, "neutral_sig", now);
        if (!neutral) bad("The neutral face was not found. Select it again");
        s.bodies[b] = draft(s.bodies.at(b), e, neutral, value(p, "angle", vars)); s.now["face_sigs"] = now;
        return;
    }
    if (f.type == "thread") {
        int b = bodyOf("body"); std::vector<EdgeSig> e; for (auto& x : refs(p, "face_sigs")) e.push_back(sig(x));
        if (!findItems(s.bodies.at(b), e, true) || e.size() != 1) bad("Select one cylindrical face");
        json now = json::array(); for (auto& x : e) now.push_back(sig(x));
        s.bodies[b] = thread(s.bodies.at(b), e[0].index, value(p, "pitch", vars), p.contains("length") ? value(p, "length", vars) : 0); s.now["face_sigs"] = now;
        return;
    }
    if (f.type == "mirror" || f.type == "polar" || f.type == "linear" || f.type == "path_pattern") {
        std::vector<gp_Trsf> ts;
        if (f.type == "mirror") {
            gp_Trsf t; t.SetMirror((num(p, "plane_sketch") ? plane("plane_sketch") : basePlane(text(p, "plane", "YZ"))).Ax2()); ts.push_back(t);
        } else if (f.type == "path_pattern") {
            const Sketch& path = sk("path"); int n = (int)std::lround(value(p, "count", vars)); if (n < 2) bad("Use a count of 2 or more");
            double step = p.contains("step") ? value(p, "step", vars) : 0; if (step < 0) bad("The step is negative");
            ts = pathPattern(path, plane("path"), n, step);
        } else {
            int n = (int)std::lround(value(p, "count", vars)); if (n < 2) bad("Use a count of 2 or more");
            if (f.type == "polar") {
                gp_Ax1 ax = num(p, "plane_sketch") ? plane("plane_sketch").Axis() : baseAxis(text(p, "axis", "Z"));
                double a = value(p, "angle", vars, "360") * kPi / 180 / (flag(p, "full") ? n : n - 1);
                for (int i = 1; i < n; ++i) { gp_Trsf t; t.SetRotation(ax, a * i); ts.push_back(t); }
            } else {
                gp_Vec d = num(p, "plane_sketch") ? gp_Vec(plane("plane_sketch").XDirection()) : baseDir(text(p, "axis", "X"));
                d *= value(p, "step", vars);
                for (int i = 1; i < n; ++i) { gp_Trsf t; t.SetTranslation(d * i); ts.push_back(t); }
            }
        }
        int b = bodyOf("body"); TopoDS_Shape base = s.bodies.at(b);
        for (auto& t : ts) s.bodies[b] = boolean(s.bodies.at(b), BRepBuilderAPI_Transform(base, t, true).Shape(), '+');
        return;
    }
    if (f.type == "helix") {
        const Sketch& sk = sk("sketch"); const gp_Ax3& a = plane("sketch");
        double pitch = value(p, "pitch", vars), turns = p.contains("turns") ? value(p, "turns", vars) : value(p, "height", vars) / pitch;
        if (pitch <= 0 || turns <= 0) bad("The pitch and the turns must be positive");
        TopoDS_Shape face = sketchFace(sk, a); if (face.IsNull()) bad("The sketch is not closed");
        int b = bodyOf("body"); s.bodies[b] = helix(face, a.Axis(), pitch, turns, flag(p, "left"));
        return;
    }
    // A solid from a sketch, or a primitive.
    TopoDS_Shape t; char op = text(p, "op", "new")[0]; if (op != '+' && op != '-' && op != '&') op = '+';
    bool fresh = op == '+' && !num(p, "body") && !flag(p, "auto_body") && text(p, "op", "new") == "new";
    int body = fresh ? f.id : bodyOf("body");
    if (kSolid.count(f.type) && f.type != "box" && f.type != "cylinder" && f.type != "sphere" && f.type != "cone" && f.type != "torus" && f.type != "import") {
        const Sketch& sk = sk("sketch"); const gp_Ax3& a = plane("sketch");
        TopoDS_Shape face = sketchFace(sk, a); if (face.IsNull()) bad("The sketch is not closed");
        if (f.type == "pad" || f.type == "pocket") {
            double from = 0, to;
            if (p.contains("to_sig")) {
                auto b = bodies.find(num(p, "to_body")); int i = b == bodies.end() ? 0 : faceOf(b->second, p, "to_sig", s.now); if (!i) bad("The end face was not found");
                FaceInfo q = faceInfo(b->second, i); if (!q.planar) bad("The end face is not flat");
                to = extrudeTo(face, a.Direction(), q);
            } else {
                if (flag(p, "through")) to = across(a.Location());
                else to = value(p, "length", vars);
                if (flag(p, "symmetric")) { from = -to / 2; to /= 2; }
                else if (flag(p, "reversed")) { from = -to; to = 0; }
            }
            t = extrude(face, a.Direction(), from, to);
        } else if (f.type == "revolve" || f.type == "groove") {
            gp_Ax1 ax = num(p, "axis_sketch") ? plane("axis_sketch").Axis() : baseAxis(text(p, "axis", "Z"));
            t = revolve(face, ax, value(p, "angle", vars) * kPi / 180);
        } else if (f.type == "sweep") {
            const Sketch& path = sk("path");
            t = sweep(face, path, plane("path"));
        } else if (f.type == "loft") {
            const Sketch& sk2 = sk("sketch2"); const gp_Ax3& a2 = plane("sketch2");
            TopoDS_Shape face2 = sketchFace(sk2, a2); if (face2.IsNull()) bad("The second sketch is not closed");
            t = loft(face, face2);
        } else if (f.type == "hole") {
            double d = value(p, "diameter", vars), L = value(p, "length", vars);
            if (p.contains("head_diameter")) t = hole(a, d, L, value(p, "head_diameter", vars), value(p, "head_depth", vars));
            else t = makeCylinder(a, d / 2, L);
        }
        else bad("Unknown feature: " + f.type);
    } else {
        gp_Ax3 a = basePlane(text(p, "plane", "XY"));
        if (p.contains("at") && p["at"].is_array() && p["at"].size() == 3) a.Translate(gp_Vec(p["at"][0].get<double>(), p["at"][1].get<double>(), p["at"][2].get<double>()));
        if (flag(p, "down") && (f.type == "box" || f.type == "cylinder" || f.type == "cone")) a = gp_Ax3(a.Location(), a.Direction().Reversed(), a.XDirection());
        if (f.type == "box") t = makeBox(a, value(p, "x", vars), value(p, "y", vars), value(p, "z", vars));
        else if (f.type == "cylinder") t = makeCylinder(a, value(p, "radius", vars), value(p, "height", vars));
        else if (f.type == "sphere") t = makeSphere(a, value(p, "radius", vars));
        else if (f.type == "cone") t = makeCone(a, value(p, "radius", vars), value(p, "radius2", vars), value(p, "height", vars));
        else if (f.type == "torus") t = makeTorus(a, value(p, "radius", vars), value(p, "radius2", vars));
        else if (f.type == "import") {
            if (!f.solid) bad("The import has no solid");
            const double k = kPi / 180; t = placed(f.solid->shape(), value(p, "scale", vars, "1"), value(p, "rx", vars, "0") * k, value(p, "ry", vars, "0") * k, value(p, "rz", vars, "0") * k, a.Location());
        }
        else bad("Unknown feature: " + f.type);
    }
    if (flag(p, "auto_body")) {
        std::vector<int> hit; for (auto& [id, b] : s.bodies) if (op == '+' ? touches(b, t) : overlaps(b, t)) hit.push_back(id);
        if (hit.size() == 1) body = hit[0];
        else if (std::count(hit.begin(), hit.end(), kept)) body = kept;
        else if (!hit.empty()) bad("The shape touches more than one solid. Select the solid");
        else if (op == '+') body = lastBody();
        else bad("The shape does not touch a solid");
    }
    if (!fresh && flag(p, "auto_body")) s.now["body"] = body;
    if (fresh) s.bodies[body] = t;
    else {
        TopoDS_Shape old = s.bodies.at(body); combine(t, op, body);
        double v = volume(old); if (op == '-' && v - volume(s.bodies.at(body)) < 1e-5 * v && !overlaps(old, t)) bad("The cut removes no material. Change the direction or the solid");
    }
    s.tools[f.id] = {{t}, op, body};
}
std::map<int, TopoDS_Shape> Evaluator::redo(const Document& d, const Feature& f, const std::map<std::string, double>& vars, const std::map<int, TopoDS_Shape>& before, const std::map<int, gp_Ax3>& planes) {
    std::map<int, std::shared_ptr<const Sketch>> solved; for (auto& q : d.features) if (q.sketch) solved[q.id] = q.sketch;
    Step s; s.bodies = before; Evaluator().apply(d, f, vars, s, planes, solved); return s.bodies;
}
Result Evaluator::run(const Document& d, const std::atomic<uint64_t>* newest, uint64_t mine, int view) {
    auto t0 = std::chrono::steady_clock::now();
    Result r; r.serial = mine;
    std::map<std::string, double> vars; std::string err; evalVariables(d.vars, vars, err);
    std::map<int, std::shared_ptr<const Sketch>> solved;
    std::map<int, gp_Ax3> planes;
    bool same = true; size_t n = 0; Step cur;
    auto resolved = [&](const Feature& f) -> json {   // The key has the calculated values. A changed variable thus changes the key.
        json k = f.p; k.erase("now"); k["#"] = {f.type, f.id, f.suppressed, f.solid ? f.solid->id : 0};
        if (auto it = kExprs.find(f.type); it != kExprs.end()) for (auto* e : it->second) if (k.contains(e)) { double v; std::string er; k[e] = evalExpr(text(k, e), vars, v, er) ? json(v) : json(er); }
        return k;
    };
    auto sketchKey = [&](const Sketch& s) { json g = sketchJson(s)["geos"]; return g.dump(); };
    const size_t visible = d.visible();
    for (auto& f : d.features) {
        if (newest && newest->load() != mine) break;       // A newer document is ready.
        if (r.steps.size() == visible) break;              // The marker is here.
        std::string key, stepErr; json now = json::object();
        try { key = resolved(f).dump(); } catch (const std::exception&) { key = "?" + std::to_string(f.id); stepErr = "The feature data is not correct"; }
        if (f.type == "sketch" && !f.suppressed) {
            solved[f.id] = f.sketch;
            try { planes[f.id] = sketchPlane(d, f, vars, planes, cur.bodies, now); } catch (const KernelError& e) { stepErr = e.text; } catch (...) { stepErr = "The sketch plane is not correct"; }
            bool ext = false; for (auto& g : f.sketch->geos) ext |= g.extBody != 0;
            if (ext && planes.count(f.id)) {   // Projected edges follow the body. "cur" is the state before this sketch.
                Sketch t = *f.sketch; bool change = false;
                try {
                    for (auto& g : f.sketch->geos) if (g.extBody) {
                        auto b = cur.bodies.find(g.extBody); if (g.isCorner()) { Corner c = g.corner; if (b == cur.bodies.end() || !findCorner(b->second, c)) { stepErr = "A copied corner is lost"; continue; } change |= t.updateExternal(g.id, projectCorner(c, planes[f.id]), {}); continue; }
                        int e = b == cur.bodies.end() ? 0 : findEdge(b->second, g.ext); if (!e) { stepErr = "A projected edge is lost"; continue; }
                        change |= t.updateExternal(g.id, projectEdge(b->second, e, planes[f.id]), edgeSig(b->second, e));
                    }
                    if (change) { SolveResult q = t.solve(vars); if (q.ok) { solved[f.id] = std::make_shared<Sketch>(t); r.moved[f.id] = {f.sketch, solved[f.id]}; } else stepErr = "The sketch cannot follow the projected edge"; }
                } catch (const KernelError&) { stepErr = "A projected edge is lost"; }
            }
            { auto& k = keys_[f.id]; if (k.first != solved[f.id]) k = {solved[f.id], sketchKey(*solved[f.id])}; key += k.second; }   // The pointer of a sketch is its version.
            if (planes.count(f.id)) { auto& a = planes[f.id]; key += jv(a.Location().XYZ()).dump() + jv(a.Direction().XYZ()).dump() + jv(a.XDirection().XYZ()).dump(); }
        }
        if (same && n < steps_.size() && steps_[n].key == key) { cur = steps_[n]; ++r.cached; }
        else {
            if (same) steps_.resize(n);   // The later results used the old state. If a new document stops this run, the next run must not accept them.
            same = false; cur.key = key; cur.error = stepErr; cur.now = now;
            if (!f.suppressed && stepErr.empty()) {
                Step before = cur;
                try { apply(d, f, vars, cur, planes, solved); }
                catch (const KernelError& e) { cur = before; cur.error = e.text; }
                catch (const std::exception&) { cur = before; cur.error = "The feature data is not correct"; }
                catch (...) { cur = before; cur.error = "The feature did not work"; }
            }
            if (n < steps_.size()) steps_[n] = cur; else steps_.push_back(cur);
        }
        if (!cur.error.empty()) {   // If the cause is an earlier feature, tell its name.
            std::string e = cur.error; std::vector<int> uses; for (auto* k : kUses) if (int i = num(f.p, k)) uses.push_back(i); if (f.p.contains("now")) uses.push_back(num(f.p["now"], "body"));
            for (int i : uses) if (auto* q = d.find(i)) { if (q->suppressed) { e = f.name + " needs " + q->name + ", but " + q->name + " is hidden. Show " + q->name + " again, or undo"; break; } if (r.errors.count(i)) { e = f.name + " needs " + q->name + ", but " + q->name + " has an error. Correct " + q->name + " first"; break; } }
            r.errors[f.id] = e;
        }
        else if (!cur.now.empty()) r.now[f.id] = cur.now;
        r.steps.push_back({f.id, cur.bodies});
        ++n;
    }
    // The steps after the marker stay correct if no step before them changed.
    if (n < steps_.size() && !(same && visible < d.features.size()) && (!newest || newest->load() == mine)) steps_.resize(n);
    if (!newest || newest->load() == mine) std::erase_if(keys_, [&](auto& k) { return !solved.count(k.first); });   // Deleted sketches.
    r.planes = planes;
    std::map<int, std::pair<TopoDS_Shape, std::shared_ptr<const Mesh>>> keep;
    r.shown = r.steps.size();
    if (view) for (size_t i = 0; i < r.steps.size(); ++i) if (r.steps[i].first == view) r.shown = i;
    static const std::map<int, TopoDS_Shape> none;
    for (auto& [id, s] : r.shown ? r.steps[r.shown - 1].second : none) {
        if (newest && newest->load() != mine) break;
        auto it = meshes_.find(id);
        std::shared_ptr<const Mesh> m;
        if (it != meshes_.end() && it->second.first.IsSame(s)) m = it->second.second;
        else {
            try { m = std::make_shared<Mesh>(tessellate(s, std::clamp(diagonal(s) / 1000, 0.01, 0.5))); }
            catch (const KernelError& e) { r.errors[id] = e.text; m = std::make_shared<Mesh>(); }
        }
        keep[id] = {s, m}; r.bodies[id] = {s, m};
    }
    meshes_ = keep;
    r.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    return r;
}

// Finds the feature that made a face or an edge.
static int madeBy(const Result& r, int body, const Item& i) {
    const TopoDS_Shape& s = r.bodies.at(body).shape;
    for (auto it = r.steps.rbegin(); it != r.steps.rend(); ++it) {
        auto b = it->second.find(body); if (b == it->second.end()) continue;
        if (i.face && !findFace(b->second, faceSig(s, i.face))) return it->first;
        if (i.edge && !findEdge(b->second, edgeSig(s, i.edge))) return it->first;
    }
    return 0;
}
json Session::inputs(int feature) {
    auto r = result(); auto f = doc_.find(feature); if (!f) bad("The feature does not exist");
    json out = json::object();
    if (std::none_of(r->steps.begin(), r->steps.end(), [&](auto& q) { return q.first == feature; })) bad("The solid is not ready. Try again");
    for (auto [k, name] : {std::pair{"edge_sigs", "edges"}, std::pair{"face_sigs", "faces"}}) if (f->p.contains(k)) {
        json n = json::array(); int lost = 0; int b = num(f->p, "body"); if (!b && !r->bodies.empty()) b = r->bodies.rbegin()->first;
        for (auto& x : refs(f->p, k)) { std::vector<EdgeSig> e{sig(x)}; if (findItems(solidBefore(*r, feature, b), e, k[0] == 'f')) n.push_back(e[0].index); else ++lost; }
        out[name] = n; out["body"] = b; out["lost"] = lost;
    }
    if (f->p.contains("neutral_sig")) out["neutral_face"] = findFace(solidBefore(*r, feature, num(f->p, "body")), sig(refs(f->p, "neutral_sig")));
    return out;
}
// Finds the size that moves a face. It changes each size a little, and measures how far the face moves.
json Session::faceHandle(int body, int face) {
    auto r = result(); auto it = r->bodies.find(body); if (it == r->bodies.end()) bad("The body does not exist");
    const EdgeSig now = faceSig(it->second.shape, face); const int id = madeBy(*r, body, {face, 0}); const Feature* f = doc_.find(id);
    if (!f) bad("The app does not know which feature made this face");
    const bool flat = now.kind == 11, round = now.kind == 12 || now.kind == 13;
    if (f->type == "fillet" || f->type == "chamfer") { json h = dispatch({{"cmd", "feature.handle"}, {"feature", id}}); h["feature"] = id; h["scale"] = 1; h["expr"] = text(f->p, "radius"); h["edit"] = {{"cmd", "feature.edit"}, {"feature", id}}; return h; }
    if (!flat && !round) bad("The app can pull only flat faces, cylinders and spheres");
    const auto v = vars(); Vec3 at, dir; facePull(it->second.shape, face, at, dir);
    double best = 1e300, scale = 0; json edit; std::string field, expr; double size = 0;
    auto take = [&](double move, double cost, const json& e, const std::string& k, const std::string& t, double x) { if (std::fabs(move) > 0.05 && cost < best - 1e-9) { best = cost; scale = 1 / move; edit = e; field = k; expr = t; size = x; } };
    // The sizes of the feature
    auto step = std::find_if(r->steps.begin(), r->steps.end(), [&](auto& s) { return s.first == id; }); static const std::map<int, TopoDS_Shape> none;
    const auto& before = step == r->steps.begin() ? none : std::prev(step)->second;
    if (const int here = findFace(step->second.at(body), now); here && kExprs.count(f->type) && f->type != "mirror" && f->type != "polar" && f->type != "linear" && f->type != "path_pattern" && f->type != "thread" && f->type != "helix") {
        for (auto* k : kExprs.at(f->type)) if (f->p.contains(k)) {
            double x = value(f->p, k, v); json p = f->p; p[k] = text(f->p, k) + " + 0.1";
            try {
                auto after = Evaluator::redo(doc_, *f, v, before, r->planes);
                int n = findFace(after.at(body), now); if (!n) continue;
                Vec3 a2, d2; facePull(after.at(body), n, a2, d2);
                take(dot(sub(a2, at), dir), 0, {{"cmd", "feature.edit"}, {"feature", id}}, k, text(f->p, k), x);
            } catch (const KernelError&) {}
        }
    }
    // The sizes of the sketch
    if (f->type == "pad" || f->type == "pocket" || f->type == "revolve" || f->type == "groove" || f->type == "sweep" || f->type == "loft" || f->type == "hole") {
        int sk = num(f->p, "sketch"); auto* sf = doc_.find(sk); if (sf && sf->sketch) {
            for (auto& c : sf->sketch->cons) if (c.type == Con::Distance || c.type == Con::DistanceX || c.type == Con::DistanceY || c.type == Con::Radius || c.type == Con::Diameter) {
                double x = c.value; Sketch s = *sf->sketch; for (auto& q : s.cons) if (q.id == c.id) q.expr = c.expr + " + 0.1";
                try {
                    SolveResult q = s.solve(v); if (!q.ok) continue;
                    Feature tmp = *f; tmp.sketch = std::make_shared<Sketch>(s);
                    auto after = Evaluator::redo(doc_, tmp, v, before, r->planes);
                    int n = findFace(after.at(body), now); if (!n) continue;
                    Vec3 a2, d2; facePull(after.at(body), n, a2, d2);
                    take(dot(sub(a2, at), dir), 1, {{"cmd", "sketch.edit"}, {"sketch", sk}, {"constraint", c.id}}, "expr", c.expr, x);
                } catch (const KernelError&) {}
            }
        }
    }
    if (field.empty()) bad("The app cannot pull this face. Change a size in the history");
    json h; h["feature"] = id; h["scale"] = scale; h["expr"] = expr; h["edit"] = edit; h["field"] = field; h["size"] = size;
    return h;
}

// ---------------------------------------------------------------- Session
Session::Session() {
    worker_ = std::thread([this] { loop(); });
}
Session::~Session() {
    { std::lock_guard g(m_); stop_ = true; } cv_.notify_one();
    if (worker_.joinable()) worker_.join();
}
void Session::loop() {
#ifdef __linux__
    syscall(SYS_setpriority, PRIO_PROCESS, 0, 10);   // The calculation is less important than the frames.
#endif
    OSD_ThreadPool::DefaultPool()->Init(1);   // OpenCASCADE uses one thread. The app has only one calculation at a time.
    while (true) {
        Document d; int view;
        { std::unique_lock g(m_); cv_.wait(g, [&] { return stop_ || job_; }); if (stop_) return; d = job_->first; view = job_->second; job_.reset(); }
        auto r = std::make_shared<Result>(Evaluator().run(d, &newest_, newest_.load(), view));
        { std::lock_guard g(m_); if (newest_.load() == r->serial) result_ = r; done_.notify_all(); }
    }
}
void Session::submit() {
    { std::lock_guard g(m_); job_ = {doc_, view_}; newest_ = ++absorbed_; } cv_.notify_one();
}
void Session::absorb() {
    std::shared_ptr<const Result> r; { std::lock_guard g(m_); r = result_; }
    if (r->serial <= absorbed_) return;
    for (auto& [id, m] : r->moved) if (auto* f = doc_.find(id)) f->sketch = m.second;
    absorbed_ = r->serial;
}
std::shared_ptr<const Result> Session::result() { absorb(); std::lock_guard g(m_); return result_; }
std::shared_ptr<const Result> Session::wait() {
    std::unique_lock g(m_); done_.wait(g, [&] { return !job_ && result_->serial == newest_.load(); }); return result_;
}
int Session::pickFace(int body, int triangle) {
    auto r = result(); auto it = r->bodies.find(body); if (it == r->bodies.end()) return 0;
    return pickFace(it->second.mesh->faces, triangle);
}
std::vector<float> Session::faceTriangles(int body, int face) {
    auto r = result(); auto it = r->bodies.find(body); if (it == r->bodies.end()) return {};
    return faceTriangles(it->second.mesh->faces, face);
}
std::vector<float> Session::edgePoints(int body, int edge) {
    auto r = result(); auto it = r->bodies.find(body); if (it == r->bodies.end()) return {};
    return edgePoints(it->second.mesh->edges, edge);
}
int Session::pickEdge(int body, Vec3 p, double radius) {
    auto r = result(); auto it = r->bodies.find(body); if (it == r->bodies.end()) return 0;
    return pickEdge(it->second.mesh->edges, p, radius);
}
Session::RayHit Session::pickEdgeRay(int body, Vec3 from, Vec3 dir, double angle) {
    auto r = result(); auto it = r->bodies.find(body); if (it == r->bodies.end()) return {};
    const auto& m = it->second.mesh->edges; RayHit h; h.angle = angle;
    gp_Pnt p; gp_Vec d(dir.x, dir.y, dir.z); if (d.Magnitude() < 1e-9) return {}; d.Normalize();
    for (size_t i = 0; i < m.edgeIds.size(); ++i) {
        gp_Pnt a(m.points[i * 6], m.points[i * 6 + 1], m.points[i * 6 + 2]), b(m.points[i * 6 + 3], m.points[i * 6 + 4], m.points[i * 6 + 5]);
        double t = std::clamp(gp_Vec(a, gp_Pnt(from.x, from.y, from.z)).Dot(gp_Vec(a, b)) / std::max(gp_Vec(a, b).SquareModulus(), 1e-12), 0.0, 1.0);
        p = a.Translated(gp_Vec(a, b) * t);
        double far = (p - from).Modulus(), q = (p - from - d * t).Modulus() / std::max(far, 1.0);
        if (q < h.angle) { h.angle = q; h.edge = m.edgeIds[i]; h.p = {p.X(), p.Y(), p.Z()}; }
    }
    return h;
}
