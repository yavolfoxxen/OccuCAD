// SPDX-License-Identifier: LGPL-2.1-or-later
// Calculates the solids from the features of the document.
#include "keep_data.h"
#include "track.h"
#include <BRepBndLib.hxx>
#include "datum.h"
#include "extrude_end.h"
#include "measures.h"
#include "screw_joint.h"
#include <optional>
#include "session_util.h"
namespace vrcad {
GridShape gridOf(const json& p, const std::map<std::string, double>& v) {
    auto whole = [&](const char* k, const char* def) { const double n = value(p, k, v, def); if (!(std::fabs(n - std::round(n)) <= 1e-6 && std::fabs(n) < 1e6)) bad("The number of cells, units and spaces must be a whole number"); return (int)std::lround(n); };
    GridShape g; g.plate = text(p, "kind", "box") == "plate"; g.flat = flag(p, "flat"); g.magnets = flag(p, "magnets"); g.columns = whole("columns", "1"); g.rows = whole("rows", "1"); g.units = whole("units", "3"); g.spacesX = whole("spaces_x", "1"); g.spacesY = whole("spaces_y", "1");
    g.grid = value(p, "grid", v, "42"); g.unit = value(p, "unit", v, "7"); g.wall = value(p, "wall", v, "1.2"); g.magnet = value(p, "magnet_diameter", v, "6.5"); g.magnetDepth = value(p, "magnet_depth", v, "2.4");
    g.floor = p.contains("floor") ? value(p, "floor", v) : !g.plate ? 2.25 : g.magnets ? g.magnetDepth + 0.8 : 0; return g;
}
FillShape fillOf(const json& p, const std::map<std::string, double>& vars) {
    static const std::map<std::string, int> kinds = {{"honeycomb", FillShape::Honeycomb}, {"round", FillShape::Round}, {"slot", FillShape::Slot}, {"diamond", FillShape::Diamond}, {"grip", FillShape::Grip}};
    FillShape f; auto it = kinds.find(text(p, "shape", "honeycomb")); if (it == kinds.end()) bad("The shape must be honeycomb, round, slot, diamond or grip");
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
int thinSide(const json& p) { const std::string t = p.contains("thin_side") ? text(p, "thin_side") : "both"; if (t != "both" && t != "one" && t != "other") bad("The side must be one, other or both"); return t == "one" ? 1 : t == "other" ? -1 : 0; }
TopoDS_Shape profileOf(const json& p, const Sketch& s, const gp_Ax3& a, const std::map<std::string, double>& vars, json* now) {
    if (p.contains("thin")) return thinFace(s, a, value(p, "thin", vars), thinSide(p));   // A wall along the lines
    if (!p.contains("areas")) return sketchFace(s, a);
    auto v = areasOf(p); TopoDS_Shape f = sketchFace(s, a, v); if (now) (*now)["areas"] = areasJson(v); return f;
}
bool givesPoint(const Geometry& g) { return (g.type == Geo::Point && (!g.construction || g.extBody)) || (g.type == Geo::Circle && !g.construction); }
// The fields that contain the id of an earlier feature
static const char* const kUses[] = {
    "sketch",
    "path",
    "path_body",
    "sketch2",
    "mate",
    "source",
    "body",
    "body2",
    "split",
    "cap",
    "plane_sketch",
    "to_body",
    "to_body2",
    "begin_body",
    "face_body",
    "edge_body",
    "corner_body",
    "mid_body",
    "across_body",
    "across_sketch",
    "plane_body",
    "plane_body2",
    "axis_body",
    "axis2_body",
    "last",
    "follows",
    "datum",
    "axis_datum",
    "axis2_datum",
    "to_datum",
    "to_datum2",
    "begin_datum",
};
const Geometry* onlyPoint(const Sketch& s) {   // The point, if the sketch has one point and no curve
    const Geometry* p = nullptr; for (auto& g : s.geos) if (g.type != Geo::Point ? !g.construction : !g.construction || g.extBody) { if (p || g.type != Geo::Point) return nullptr; p = &g; } return p;
}
std::vector<int> sectionsOf(const json& p) { std::vector<int> out{num(p, "sketch"), num(p, "sketch2")}; if (p.contains("more")) for (int i : ints(p, "more")) out.push_back(i); return out; }   // The sketches of a loft
std::vector<int> usesOf(const json& p) {
    std::vector<int> out; for (auto* k : kUses) if (int i = num(p, k)) out.push_back(i);
    for (auto* k : {"sources", "more"}) if (p.contains(k)) for (int i : ints(p, k)) out.push_back(i);
    for (auto* l : {"way", "from"}) if (p.contains(l) && p[l].is_array()) for (auto& x : p[l]) for (auto* k : {"body", "datum", "sketch"}) if (int i = num(x, k)) out.push_back(i);
    return out;
}
static double reach(const TopoDS_Shape& a, const TopoDS_Shape& b) {   // The size of a box around the two solids
    Vec3 l, h, m, n; bounds(a, l, h); bounds(b, m, n); return std::hypot(std::max(h.x, n.x) - std::min(l.x, m.x), std::max(h.y, n.y) - std::min(l.y, m.y), std::max(h.z, n.z) - std::min(l.z, m.z));
}
Vec3 wayOf(const std::string& k) {   // "x", "-x" and so on
    const bool back = k.size() == 2 && k[0] == '-'; const size_t i = k.empty() ? 3 : std::string("xyz").find(k.back()); if (k.size() != (back ? 2u : 1u) || i > 2) bad("The direction must be x, y, z, -x, -y or -z");
    Vec3 v{0, 0, 0}; (i == 0 ? v.x : i == 1 ? v.y : v.z) = back ? -1 : 1; return v;
}
bool toFace(const json& p) { return p.contains("to_sig") || p.contains("to_sig2") || p.contains("to_datum") || p.contains("to_datum2") || p.contains("to_next") || p.contains("begin") || p.contains("begin_sig") || p.contains("begin_datum"); }   // A pad or a pocket with an end that only the solids give
std::pair<double, double> padEnds(const json& p, const std::map<std::string, double>& vars) {
    const double L = value(p, "length", vars), back = p.contains("length2") ? value(p, "length2", vars) : 0;
    if (flag(p, "symmetric")) return {-L / 2, L / 2};
    return flag(p, "reversed") ? std::pair{-L, back} : std::pair{-back, L};
}
gp_Vec position(const json& p, const std::map<std::string, double>& vars) {
    if (!p.contains("at") || !p["at"].is_array() || p["at"].size() != 3) return {};
    double q[3]; std::string e;
    for (int i = 0; i < 3; ++i) { const json& x = p["at"][i]; if (!x.is_string()) q[i] = x.get<double>(); else if (!evalExpr(x.get<std::string>(), vars, q[i], e)) bad(e); if (!(std::fabs(q[i]) <= kLargest)) bad("The position is too large"); }
    return {q[0], q[1], q[2]};
}
gp_Ax3 fromFrame(const json& f) {
    auto v = [&](const char* k) {
        gp_XYZ r; for (int i = 0; i < 3; ++i) { const double d = f.at(k).at(i); if (!(std::fabs(d) <= 1e9)) bad("The file is damaged"); r.SetCoord(i + 1, d); }
        return r;
    };
    return gp_Ax3(gp_Pnt(v("o")), gp_Dir(v("n")), gp_Dir(v("x")));
}
// A sketch can get a different plane later. "home" is its first plane. The solid that a feature makes from the sketch then moves with the plane.
// Thus the later features find their faces and edges again, as after a transform.
static bool homeMove(const Document& d, int body, const std::map<int, gp_Ax3>& planes, gp_Trsf& t) {
    static const std::set<std::string> one = {"pad", "revolve", "helix"};   // The other features also use a second sketch.
    const Feature* f = d.find(body); if (!f || !one.count(f->type)) return false;
    const Feature* s = d.find(num(f->p, "sketch")); auto a = planes.find(num(f->p, "sketch")); if (!s || a == planes.end() || !s->p.contains("home")) return false;
    t.SetDisplacement(fromFrame(s->p["home"]), a->second); return true;
}
bool onlyHome(const Document& d, int body, const Moves& m, const std::map<int, gp_Ax3>& planes) { gp_Trsf t; return m.count(body) && homeMove(d, body, planes, t) && sameMove(t, m.at(body)); }
json frameJson(const gp_Ax3& a) { return {{"o", jv(a.Location().XYZ())}, {"n", jv(a.Direction().XYZ())}, {"x", jv(a.XDirection().XYZ())}}; }
static gp_Ax3 firstPlane(const Document& d, const Feature& f, const std::map<std::string, double>& vars, const std::map<int, gp_Ax3>& planes, const std::map<int, TopoDS_Shape>& bodies, json& now, const Moves& moves, const std::map<int, std::shared_ptr<const Sketch>>* solved);
// From the plane of a face to the middle between it and a second face, which must be parallel
static const char* const kNotParallel = "The two faces of the middle plane must be flat and parallel";
gp_Vec halfWay(const gp_Ax3& a, const FaceInfo& q) {
    const gp_Vec n(a.Direction()), m(q.normal.x, q.normal.y, q.normal.z); if (!q.planar || n.Crossed(m).Magnitude() > 1e-6) bad(kNotParallel);
    return n * (n.Dot(gp_Vec(a.Location(), gp_Pnt(q.origin.x, q.origin.y, q.origin.z))) / 2);
}
static gp_Vec toMiddle(const std::map<int, TopoDS_Shape>& bodies, const json& p, const char* k, const char* body, json& now, const Moves& moves, const gp_Ax3& a) {
    const int on = num(p, body); auto b = bodies.find(on); const int i = b == bodies.end() ? 0 : faceOf(b->second, p, k, now, on, moves); if (!i) bad("The second face of the middle plane is lost");
    return halfWay(a, faceInfo(b->second, i));
}
gp_Ax3 sketchPlane(const Document& d, const Feature& f, const std::map<std::string, double>& vars, const std::map<int, gp_Ax3>& planes, const std::map<int, TopoDS_Shape>& bodies, json& now, const Moves& moves, const std::map<int, std::shared_ptr<const Sketch>>* solved) {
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
        auto b = bodies.find(num(f.p, "face_body")); int i = b == bodies.end() ? 0 : faceOf(b->second, f.p, "face_sig", now, on, moves); if (!i && b != bodies.end() && flag(f.p, "round")) i = sameTube(b->second, f.p, "face_sig", now, on, moves, true); if (!i) bad("The face of the sketch is lost");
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
    } else if (const int id = num(f.p, "datum")) {   // On a construction plane
        auto k = planes.find(id); if (k == planes.end() || !isDatum(d, id, 0)) bad("The construction plane does not exist"); a = k->second;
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
// The solid before the last patterns and wrapped shapes on it, or nothing. deep: the largest depth of their cuts
TopoDS_Shape Evaluator::beforePattern(const Document& d, int body, const std::map<std::string, double>& vars, double& deep) const {
    TopoDS_Shape out; if (steps_.size() > d.features.size() || steps_.empty()) return out;
    auto at = [&](size_t i) { auto k = steps_[i].bodies.find(body); return k == steps_[i].bodies.end() ? TopoDS_Shape() : k->second; };
    auto shallow = [&](const Feature& f) {   // True for a pattern or a wrapped shape. It also finds the depth.
        if (f.type == "wrap") { if (text(f.p, "op") == "cut") deep = std::max(deep, value(f.p, "height", vars)); return true; }
        if (f.type == "fill") { if (!flag(f.p, "through")) deep = std::max(deep, value(f.p, "depth", vars)); return true; }
        return false;
    };
    for (size_t i = steps_.size() - 1; i > 0; --i) {
        const TopoDS_Shape now = at(i), old = at(i - 1); if (old.IsNull()) break; if (now.IsEqual(old)) continue;
        const Feature& f = d.features[i]; bool all = shallow(f);
        if (f.type == "linear" || f.type == "polar" || f.type == "mirror") {   // A pattern of these features
            std::vector<int> from = f.p.contains("sources") ? ints(f.p, "sources") : std::vector<int>{}; if (const int k = num(f.p, "source")) from.push_back(k);
            all = !from.empty(); for (int k : from) { const Feature* q = d.find(k); all = all && q && shallow(*q); }
        }
        if (!all) break; out = old;
    }
    return out;
}
void Evaluator::apply(const Document& d, const Feature& f, const std::map<std::string, double>& vars, Step& s, const std::map<int, gp_Ax3>& planes, const std::map<int, std::shared_ptr<const Sketch>>& solved) {
    const json& p = f.p;
    auto plane = [&](const char* k) -> const gp_Ax3& { auto it = planes.find(num(p, k)); if (it == planes.end()) bad("The sketch does not exist"); return it->second; };
    auto datum = [&](const char* k, int kind) -> const gp_Ax3& { auto it = planes.find(num(p, k)); if (it == planes.end() || !isDatum(d, it->first, kind)) bad("The construction object does not exist"); return it->second; };
    auto sk = [&](const char* k) -> const Sketch& { auto it = solved.find(num(p, k)); if (it == solved.end()) bad("The sketch does not exist"); return *it->second; };
    auto lastBody = [&] { return lastSolid(d, s.bodies); };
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
    if (f.type == "sketch" || f.type == "datum") return;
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
        } else if (f.type == "fillet" && p.contains("radius2")) {   // "sides" has the direction from the first radius to the second one at each edge.
            const double q = value(p, "radius2", vars); const TopoDS_Shape solid = s.bodies.at(b);
            std::vector<Vec3> sides; if (p.contains("now") && p["now"].contains("sides")) for (auto& x : p["now"]["sides"]) sides.push_back(movedDir({x.at(0), x.at(1), x.at(2)}, refMove(p, "sides", b, s.moves)));
            auto make = [&](double x) { return fillet(solid, e, x, q * x / r, flag(p, "flip"), sides); };
            try { s.bodies[b] = make(r); }
            catch (const KernelError& t) {
                if (r <= 0 || q <= 0 || t.text.find(". Use a smaller") == std::string::npos) throw; const double most = largestSize(r, 1.5, make); if (most <= 0) throw;
                char w[110]; std::snprintf(w, sizeof w, ". The largest radii that work are approximately %g mm and %g mm", most, q * most / r); bad(t.text.substr(0, t.text.find(". Use a smaller")) + w);
            }
            json l = json::array(); for (auto& x : sides) l.push_back({x.x, x.y, x.z}); s.now["sides"] = l;
        } else {
            const TopoDS_Shape solid = s.bodies.at(b); auto make = [&](double x) { return f.type == "fillet" ? fillet(solid, e, x) : chamfer(solid, e, x); };
            try { s.bodies[b] = make(r); }
            catch (const KernelError& q) {   // Tell the largest size, so that the user does not search for it.
                if (r <= 0) throw; const double most = largestSize(r, 1.5, make); if (most <= 0) throw;
                char t[80]; std::snprintf(t, sizeof t, ". The largest size that works is approximately %g mm", most); bad(q.text.substr(0, q.text.find(". Use a smaller")) + t);
            }
        }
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
        double deep = 0; const TopoDS_Shape plain = beforePattern(d, b, vars, deep);
        s.bodies[b] = plain.IsNull() ? shell(s.bodies.at(b), open, value(p, "thickness", vars)) : patternShell(s.bodies.at(b), plain, open, value(p, "thickness", vars), deep); if (!now.empty()) s.now["face_sigs"] = now; return;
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
        const bool screws = text(p, "kind", "edge") == "screws"; const bool clips = text(p, "kind", "edge") == "clips"; if (screws) q.screws = lidScrews(p, vars); if (clips) q.clips = lidClips(p, vars); if (screws || clips) q.move = moveOf(s.moves, b);
        Lidded r; auto keep = [&] { if ((screws || clips) && !r.opening.IsNull()) s.cuts[f.id] = {b, r.plane, extrude(r.opening, r.plane.Direction(), -1, 1), moveOf(s.moves, b)}; };
        try { makeLid(s.bodies.at(b), i, q, r); } catch (const KernelError&) { keep(); throw; } keep();   // The user can also move a screw or a clip that gives an error.
        if (clips) { s.now["clip_length"] = r.length; s.now["bend"] = r.bend; }
        if (screws || clips) { json at = json::array(); for (auto& x : r.at) at.push_back({x.x, x.y}); s.now["places"] = at; } s.bodies[b] = r.box; s.bodies[f.id] = r.lid; s.tools[f.id] = {{r.lid}, '+', f.id, {}}; if (auto m = s.moves.find(b); m != s.moves.end()) s.moves[f.id] = gp_Trsf(m->second);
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
    if (f.type == "hinge") {
        const int a = bodyOf("body"), b = num(p, "body2"); if (!s.bodies.count(b) || a == b) bad("Select an edge where the two solids touch");
        std::vector<EdgeSig> e = refSigs(p, "edge_sigs", a, s.moves); if (!findItems(s.bodies.at(a), e, false)) bad("The edge of the hinge is lost. Select the edge again"); s.now["edge_sigs"] = json::array({sig(e.at(0))});
        HingeSpec q; q.diameter = value(p, "diameter", vars, "6"); q.gap = value(p, "clearance", vars, "0.3"); q.border = value(p, "border", vars, "0"); q.space = !flag(p, "touch");
        if (p.contains("count")) { const double n = value(p, "count", vars); if (!(n >= 2 && n <= 100)) bad("The number of parts must be from 2 to 100"); q.parts = (int)std::lround(n); }
        int n = 0; TopoDS_Shape x = s.bodies.at(a), y = s.bodies.at(b); makeHinge(x, e.at(0).index, y, q, &n); s.bodies[a] = x; s.bodies[b] = y; s.now["parts"] = n; return;
    }
    if (f.type == "screws") {
        std::vector<V2> at; gp_Ax3 a = plane("sketch"); const bool back = flag(p, "reversed"); if (back) a = gp_Ax3(a.Location(), a.Direction().Reversed(), a.XDirection());
        for (auto& g : sk("sketch").geos) if (givesPoint(g)) { const V2 q = g.at(Center), c{q.x, back ? -q.y : q.y}; if (std::none_of(at.begin(), at.end(), [&](V2 o) { return std::hypot(o.x - c.x, o.y - c.y) < 1e-6; })) at.push_back(c); }
        int first = num(p, "body"), last = num(p, "last"); const json old = p.value("now", json::object()); std::map<int, TopoDS_Shape> on;   // Without these fields, the feature keeps the solids that it used the first time.
        if (!first) first = num(old, "body"); if (!first) if (auto* k = d.find(num(p, "sketch"))) first = num(k->p, "face_body"); if (!last) last = num(old, "last"); if (num(p, "body") && !s.bodies.count(first)) bad("The body does not exist");
        for (auto& [id, b] : s.bodies) if (!isFrame(d, id) || id == first || id == last) on[id] = b;
        const ScrewHoles r = screwHoles(screwJoint(p, vars), a, at, on, first, last, flag(p, "model")); s.now["body"] = r.first; s.now["last"] = r.last; if (r.length) s.now["length"] = r.length; if (r.thin) s.now["thin"] = true;
        std::vector<Tool> all; for (auto& [id, c] : r.cuts) { combine(c, '-', id); all.push_back({{c}, '-', id, {}}); } s.now["solids"] = r.cuts.size();
        Tool t = all[0]; t.more.assign(all.begin() + 1, all.end()); s.tools[f.id] = t; if (!r.model.IsNull()) s.bodies[f.id] = r.model; return;
    }
    if (f.type == "remove") { s.bodies.erase(bodyOf("body")); return; }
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
        std::vector<RowPlace> ts; auto put = [&](const gp_Trsf& t) { ts.push_back({(int)ts.size() + 1, 0, t}); };
        if (f.type == "mirror") {
            gp_Ax2 a = (num(p, "plane_sketch") ? plane("plane_sketch") : basePlane(text(p, "plane", "YZ"))).Ax2();
            if (p.contains("plane_sig")) {   // The plane follows a flat face.
                const int b = bodyOf("plane_body"), i = faceOf(s.bodies.at(b), p, "plane_sig", s.now, b, s.moves); if (!i) bad("The face of the mirror is lost");
                const FaceInfo q = faceInfo(s.bodies.at(b), i); if (!q.planar) bad("Select a flat face"); a = gp_Ax2(gp_Pnt(q.origin.x, q.origin.y, q.origin.z), gp_Dir(q.normal.x, q.normal.y, q.normal.z));
                if (p.contains("plane_sig2")) a.Translate(toMiddle(s.bodies, p, "plane_sig2", "plane_body2", s.now, s.moves, gp_Ax3(a)));
            }
            gp_Trsf t; t.SetMirror(a); put(t);
        } else if (f.type == "point_pattern") {   // One copy at each point. The first shape is at the point "base".
            const Sketch& k = sk("sketch"); const gp_Ax3& a = plane("sketch"); auto* from = k.geo(num(p, "base")); if (!from || !givesPoint(*from)) bad("The point of the first shape is lost");
            std::vector<V2> at{from->at(Center)};
            for (auto& g : k.geos) if (givesPoint(g)) {
                const V2 q = g.at(Center); if (std::any_of(at.begin(), at.end(), [&](V2 o) { return std::hypot(o.x - q.x, o.y - q.y) < 1e-6; })) continue;   // For example a point at the center of a circle
                at.push_back(q); gp_Trsf t; t.SetTranslation(gp_Vec(a.XDirection()) * (q.x - at[0].x) + gp_Vec(a.YDirection()) * (q.y - at[0].y)); put(t);
            }
            if (ts.empty()) bad("The sketch must have two points or more"); if (ts.size() >= 500) bad("The sketch must have 500 points or less");
        } else {
            auto lineOf = [&](const std::string& k) {   // k: "axis" or "axis2"
                const std::string ax = text(p, k.c_str(), f.type == "polar" ? "Z" : "X"), at = k + "_sig", on = k + "_body";
                gp_Ax1 line(gp_Pnt(0, 0, 0), ax == "Y" ? gp_Dir(0, 1, 0) : ax == "Z" ? gp_Dir(0, 0, 1) : gp_Dir(1, 0, 0)); if (const std::string q = k + "_datum"; num(p, q.c_str())) return datum(q.c_str(), 1).Axis(); if (!p.contains(at)) return line;
                const int b = bodyOf(on.c_str()); const bool face = flag(p, (k + "_is_face").c_str());   // The axis follows an edge or a round face.
                const Vec3 old = movedSig(sig(refs(p, at.c_str())), refMove(p, at.c_str(), b, s.moves)).dir;
                int i = faceOf(s.bodies.at(b), p, at.c_str(), s.now, b, s.moves, face); if (!i && face) i = sameTube(s.bodies.at(b), p, at.c_str(), s.now, b, s.moves, false); if (!i) bad(face ? "The face of the axis is lost" : "The edge of the axis is lost");
                if (!axisOf(s.bodies.at(b), face ? Item{i, 0} : Item{0, i}, line)) bad("Select a straight edge, a round edge or a round face");
                if (gp_Vec(old.x, old.y, old.z).Dot(gp_Vec(line.Direction())) < 0) line.Reverse();   // The copies stay on the same side.
                return line;
            };
            const gp_Ax1 line = lineOf("axis");
            const gp_Dir dir = line.Direction();
            double cv = value(p, "count", vars);
            if (cv < 2 || cv > 500) bad("The count must be from 2 to 500");
            int n = (int)std::lround(cv);
            if (f.type == "path_pattern") {
                TopoDS_Compound from; BRep_Builder k; k.MakeCompound(from); for (auto& m : tools) for (auto& q : m.shapes) k.Add(from, q);
                double step = p.contains("step") ? value(p, "step", vars) : 0; if (p.contains("step") && !(step > 1e-6)) bad("The step must be more than zero");
                const TopoDS_Shape* tube = pipeOf(); const bool edges = p.contains("path_sigs") || tube; const gp_Dir up = edges ? gp_Dir(0, 0, 1) : gp_Dir(plane("path").Direction());
                for (auto& t : alongPath(tube ? *tube : edges ? pathOf(p, s) : sketchWire(sk("path"), plane("path")), edges ? nullptr : &up, from, n, step, !flag(p, "keep_direction"), flag(p, "reversed"))) put(t);
            }
            if (f.type == "polar") {
                const double total = value(p, "angle", vars, "360"), da = total / (std::fabs(std::fabs(total) - 360) < 1e-9 ? n : n - 1) * kPi / 180;
                for (int i = 1; i < n; ++i) { gp_Trsf t; t.SetRotation(line, da * i); put(t); }
            }
            if (f.type == "linear") {
                CopyRow a{dir, n, value(p, "step", vars), flag(p, "both"), flag(p, "full")}, b{dir};
                if (p.contains("count2")) {
                    const double c = value(p, "count2", vars); if (c < 2 || n * std::lround(c) > 500) bad("The count must be from 2 to 500 for the two directions together");
                    b = {p.contains("axis2") || p.contains("axis2_sig") || p.contains("axis2_datum") ? lineOf("axis2").Direction() : rightAngle(dir), (int)std::lround(c), value(p, "step2", vars), flag(p, "both2"), flag(p, "full")};
                    if (dir.IsParallel(b.dir, 1e-3)) bad("The two directions are parallel. Select a different second direction");
                }
                ts = rowPlaces(a, b);
            }
        }
        {   // The user can leave out copies. Their numbers stay the same if the count changes.
            std::set<std::pair<int, int>> out; if (p.contains("skip")) for (auto& q : p["skip"]) out.emplace(q.at(0).get<int>(), q.at(1).get<int>());
            Bnd_Box all; for (auto& k : tools) { Bnd_Box one, on; for (auto& q : k.shapes) BRepBndLib::Add(q, one, false); BRepBndLib::Add(s.bodies.at(k.body), on, false); if (k.op == '-' && !one.IsOut(on)) { double u[6], v[6]; one.Get(u[0], u[1], u[2], u[3], u[4], u[5]); on.Get(v[0], v[1], v[2], v[3], v[4], v[5]); one.SetVoid(); one.Update(std::max(u[0], v[0]), std::max(u[1], v[1]), std::max(u[2], v[2]), std::min(u[3], v[3]), std::min(u[4], v[4]), std::min(u[5], v[5])); } all.Add(one); }   // A cut through all is much longer than the solid.
            gp_Pnt mid; if (!all.IsVoid()) { const gp_Pnt a = all.CornerMin(), b = all.CornerMax(); mid = gp_Pnt((a.XYZ() + b.XYZ()) / 2); }
            auto& places = s.copies[f.id]; for (auto& q : ts) places.push_back({q.i, q.j, mid.Transformed(q.t), out.count({q.i, q.j}) > 0, text(p, "op") == "new" ? f.id : tools[0].body});
            std::erase_if(ts, [&](auto& q) { return out.count({q.i, q.j}) > 0; }); if (ts.empty()) bad("All copies are left out. Keep one copy or more");
        }
        std::vector<Tool> made; const bool separate = text(p, "op") == "new"; TopoDS_Shape one;
        for (auto& k : tools) {
            TopoDS_Compound c; BRep_Builder bb; bb.MakeCompound(c); Tool out{{}, k.op, k.body};
            for (auto& t : ts) for (auto& q : k.shapes) { TopoDS_Shape m = BRepBuilderAPI_Transform(q, t.t, true).Shape(); bb.Add(c, m); out.shapes.push_back(m); }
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
    TopoDS_Shape t, after; std::function<void(TopoDS_Shape&, TopoDS_Shape&)> wider; bool apart = false; char op = f.type == "pocket" || f.type == "groove" || f.type == "hole" ? '-' : '+';
    std::string o = text(p, "op"); bool fresh = false;
    if (o == "new") fresh = true; else if (o == "cut") op = '-'; else if (o == "intersect") op = '&'; else if (o == "add") op = '+';
    if (f.type == "rib") { op = '+'; fresh = false; if (s.bodies.empty()) bad("A rib needs a solid"); }
    if (f.type == "fill") { op = !flag(p, "through") && value(p, "depth", vars) < 0 ? '+' : '-'; fresh = false; if (s.bodies.empty()) bad("There is no body to cut"); }   // A negative depth makes raised shapes.
    const bool replaces = o == "replace";   // A mesh that takes the place of a solid. checkFeature() permits this only for a mesh.
    if (replaces && s.bodies.empty()) bad("The solid that the mesh replaces is not there");
    const bool none = std::all_of(s.bodies.begin(), s.bodies.end(), [&](auto& b) { return isFrame(d, b.first); });   // A construction solid changes only if the user selects it.
    if (none && !num(p, "body")) { if (op == '+') fresh = true; else bad("There is no body to cut"); }
    // Without "body", the core selects the solid: first the solid of the sketch face, then the solid that the shape touches.
    bool find = false; int body = fresh ? f.id : 0;
    if (!fresh && flag(p, "auto_body")) {
        if (auto* k = d.find(num(p, "sketch"))) for (auto* q : {"face_body", "edge_body", "corner_body", "across_body"}) if (!body && s.bodies.count(num(k->p, q)) && !isFrame(d, num(k->p, q))) body = num(k->p, q);
        if (!body && std::count_if(s.bodies.begin(), s.bodies.end(), [&](auto& b) { return !isFrame(d, b.first); }) == 1) body = lastBody();
        find = !body;
    } else if (!fresh) body = bodyOf("body");
    auto across = [&](const gp_Pnt& o) {   // A length that goes through the solid, or through all solids that are possible
        double r = 0;
        for (auto& [id, b] : s.bodies) if (find ? !isFrame(d, id) : id == body) { Vec3 lo, hi; bounds(b, lo, hi); r = std::max(r, 2 * diagonal(b) + 1 + o.Distance(gp_Pnt((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, (lo.z + hi.z) / 2))); }
        return r;
    };
    if (f.type == "pad" || f.type == "pocket") {
        gp_Ax3 a = plane("sketch"); TopoDS_Shape face = profileOf(p, sk("sketch"), a, vars, &s.now); double from = 0, to = 0;
        const double lean = p.contains("taper") ? value(p, "taper", vars) : 0; if (std::fabs(lean) > 80) bad("The angle of the sides must be from -80 to 80 degrees");
        // With inclined sides, a shape that goes through all stops directly after the solid. If not, its sides can touch.
        auto all = [&](double back) { if (lean == 0) return across(a.Location()); double r = 0; for (auto& [id, b] : s.bodies) if (find ? !isFrame(d, id) : id == body) r = std::max(r, reachOf(b, a, back)); if (r < 1e-6) bad("There is no solid on this side of the sketch"); return r; };
        auto make = [&](double from, double to) { return lean == 0 ? extrude(face, a.Direction(), from, to) : taper(face, a, from, to, lean); };
        const bool cut = f.type == "pocket", second = p.contains("length2") || flag(p, "through2") || p.contains("to_sig2") || p.contains("to_datum2");
        // The end at a face gives its solid. The other ends give only their distance along the normal of the sketch.
        auto atFace = [&](const char* body, const char* key, const char* gap, double& h) {
            const char* const on = body[7] ? "to_datum2" : "to_datum"; if (p.contains(on)) return extrudeTo(face, a.Direction(), datumFace(datum(on, 0)), p.contains(gap) ? value(p, gap, vars) : 0, &h, lean);
            const int end = bodyOf(body); const TopoDS_Shape& b = s.bodies.at(end); int i = faceOf(b, p, key, s.now, end, s.moves);
            if (!i) bad("The face at the end was not found");
            const FaceInfo q = faceInfo(b, i); const double off = p.contains(gap) ? value(p, gap, vars) : 0; if (q.planar) return extrudeTo(face, a.Direction(), q, off, &h, lean);
            return extrudeToCurved(face, a.Direction(), subFace(b, i), off, body[7] ? (to > 0 ? -1 : 1) : flag(p, "reversed") ? (cut ? 1 : -1) : 0, &h, lean);
        };
        const int way = flag(p, "reversed") != cut ? -1 : 1; TopoDS_Shape one;
        if (p.contains("begin") || p.contains("begin_sig") || p.contains("begin_datum")) {   // The start is not at the sketch. The full shape moves there.
            double by = 0;
            if (p.contains("begin")) { by = value(p, "begin", vars); double h = way; if (by && (p.contains("to_sig") || p.contains("to_datum"))) atFace("to_body", "to_sig", "gap", h); if (h < 0) by = -by; }
            else {
                FaceInfo q; if (p.contains("begin_datum")) q = datumFace(datum("begin_datum", 0)); else { const int on = bodyOf("begin_body"), i = faceOf(s.bodies.at(on), p, "begin_sig", s.now, on, s.moves); if (!i) bad("The face at the start was not found"); q = faceInfo(s.bodies.at(on), i); }
                const gp_Vec n(a.Direction()); if (std::fabs(std::fabs(n.Dot(gp_Vec(q.normal.x, q.normal.y, q.normal.z))) - 1) > 1e-7) bad("The start must be parallel to the sketch"); by = gp_Vec(a.Location(), gp_Pnt(q.origin.x, q.origin.y, q.origin.z)).Dot(n);
            }
            gp_Trsf t; t.SetTranslation(gp_Vec(a.Direction()) * by); face = BRepBuilderAPI_Transform(face, t).Shape(); a.Transform(t); s.now["begin_at"] = by;
        }
        if (p.contains("to_sig") || p.contains("to_datum")) one = atFace("to_body", "to_sig", "gap", to);
        else if (flag(p, "to_next")) {   // A pad stops at each solid. A pocket stops where its solid ends.
            std::vector<TopoDS_Shape> all; for (auto& [id, b] : s.bodies) if (cut && !find ? id == body : !isFrame(d, id)) all.push_back(b);
            one = extrudeToNext(face, a.Direction(), all, way, cut, p.contains("gap") ? value(p, "gap", vars) : 0, &to, lean); if (to == 0) to = way;
        }
        else {
            to = flag(p, "through") ? flag(p, "symmetric") ? std::max(all(1), all(-1)) : all(flag(p, "reversed") != cut ? -1 : 1) : value(p, "length", vars);
            if (flag(p, "symmetric")) { from = -to / 2; to = to / 2; if (flag(p, "through")) { from *= 2; to *= 2; } }
            else if (flag(p, "reversed") != cut) to = -to;
        }
        if (second) {
            const double back = p.contains("to_sig") || p.contains("to_datum") || flag(p, "to_next") ? (to > 0 ? -1 : 1) : flag(p, "reversed") != cut ? 1 : -1;
            TopoDS_Shape two;
            if (p.contains("to_sig2") || p.contains("to_datum2")) { two = atFace("to_body2", "to_sig2", "gap2", from); if (from * back < 0) bad("The two ends must be on different sides of the sketch"); }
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
    } else if (f.type == "screw_post") {   // One post at each point of the sketch
        std::vector<V2> at; gp_Ax3 a = plane("sketch"); const bool back = flag(p, "reversed"); if (back) a = gp_Ax3(a.Location(), a.Direction().Reversed(), a.XDirection());
        for (auto& g : sk("sketch").geos) if (givesPoint(g)) { const V2 q = g.at(Center), c{q.x, back ? -q.y : q.y}; if (std::none_of(at.begin(), at.end(), [&](V2 o) { return std::hypot(o.x - c.x, o.y - c.y) < 1e-6; })) at.push_back(c); }
        const PostShape q = postShape(p, vars); screwPosts(at, a, q, t, after);
        wider = [=](TopoDS_Shape& t, TopoDS_Shape& after) { PostShape k = q; k.screw.post += 0.1; screwPosts(at, a, k, t, after); };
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
        if (num(p, "axis_datum")) {
            axis = datum("axis_datum", 1).Axis(); const gp_Vec n(a.Direction());
            if (std::fabs(n.Dot(gp_Vec(axis.Direction()))) > 1e-6 || std::fabs(n.Dot(gp_Vec(a.Location(), axis.Location()))) > 1e-4) bad("The construction axis must be in the plane of the sketch");
        }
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
        line = wayLine(p, vars, wayPoints(p, vars, s.bodies, s.moves, s.now, planes));
        t = num(p, "sketch") ? pipeShape(line, sketchFace(sk("sketch"), plane("sketch")), plane("sketch")) : pipe(line, value(p, "diameter", vars), value(p, "wall", vars, "0"));
    }
    else if (f.type == "fill") {
        TopoDS_Shape area; gp_Ax3 a;
        if (p.contains("face_sigs")) {
            std::vector<EdgeSig> e = refSigs(p, "face_sigs", body, s.moves); if (!findItems(s.bodies.at(body), e, true)) bad("A face was not found. Select the faces again");
            s.now["face_sigs"] = json::array({sig(e[0])});
            if (const FaceInfo on = faceInfo(s.bodies.at(body), e[0].index); !on.planar) {   // A round face
                apart = op == '-' && on.kind == "cylinder";
                const bool through = flag(p, "through"); const double L = through ? 0 : value(p, "depth", vars); if (!through && std::fabs(L) < 1e-3) bad("The depth must not be zero");
                int n = 0; t = fillRound(s.bodies.at(body), e[0].index, fillOf(p, vars), std::fabs(L), op == '-', &n); s.now["shapes"] = n;
            } else { a = fillPlane(s.bodies.at(body), e[0].index); area = subFace(s.bodies.at(body), e[0].index); }
        } else { a = plane("sketch"); area = profileOf(p, sk("sketch"), a, vars, &s.now); }
        if (t.IsNull()) {
        apart = op == '-'; int n = 0; const FillShape one = fillOf(p, vars); const TopoDS_Shape shapes = fillFace(area, a, one, &n); s.now["shapes"] = n;
        const double L = flag(p, "through") ? across(a.Location()) : value(p, "depth", vars); if (std::fabs(L) < 1e-3) bad("The depth must not be zero");
        const double to = flag(p, "reversed") ? L : -L;
        t = one.kind == FillShape::Grip && !flag(p, "through") ? narrow(shapes, a, to, gripEnd(one, L)) : extrude(shapes, flag(p, "reversed") ? a.Direction() : a.Direction().Reversed(), 0, L);
        }
    }
    else if (f.type == "wrap") {
        std::vector<EdgeSig> e = refSigs(p, "face_sigs", body, s.moves); if (e.empty()) bad("The round face was not found. Select the face again");
        if (!findItems(s.bodies.at(body), e, true)) { e[0] = sameTube(s.bodies.at(body), e[0], true); if (!e[0].index) bad("The round face was not found. Select the face again"); }   // A thread or a groove can divide the face
        s.now["face_sigs"] = json::array({sig(e[0])}); const gp_Ax3 a = plane("sketch");
        t = wrap(profileOf(p, sk("sketch"), a, vars, &s.now), a, s.bodies.at(body), e[0].index, value(p, "height", vars), op == '-');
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
        else if (f.type == "grid_box") t = makeGrid(a, gridOf(p, vars));
        else if (f.type == "gear") { const GearPlace g = gearPlace(d, f, vars, s.moves); t = g.shape.rack ? makeRack(g.ax, g.shape) : makeGear(g.ax, g.shape); }
        else if (f.type == "bolt") t = makeBolt(a, boltOf(f, vars));
        else if (f.type == "nut") t = makeNut(a, boltOf(f, vars));
        else if (f.type == "sphere") t = makeSphere(a, value(p, "radius", vars));
        else if (f.type == "cone") t = makeCone(a, value(p, "radius", vars), value(p, "radius2", vars), value(p, "height", vars));
        else if (f.type == "torus") t = makeTorus(a, value(p, "radius", vars), value(p, "radius2", vars));
        else if (f.type == "mesh") { if (!f.cage) bad("The mesh has no data"); t = cageSolid(*f.cage, num(p, "smooth")); }
        else if (f.type == "import") {
            if (!f.solid && !f.part) bad("The import has no solid");
            const double k = kPi / 180; t = placed(f.part ? f.part->shape(setOf(p, vars)) : ownEdges(f.solid->shape()), value(p, "scale", vars, "1"), value(p, "rx", vars, "0") * k, value(p, "ry", vars, "0") * k, value(p, "rz", vars, "0") * k, a.Location());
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
        TopoDS_Shape old = s.bodies.at(body); s.bodies[body] = boolean(old, t, op, apart);
        if (wider && lineContact(s.bodies.at(body)) && !lineContact(old)) { wider(t, after); s.bodies[body] = boolean(old, t, op, apart); }   // A post that only touches a wall goes into it by 0.05 mm.
        if (op == '-' && !removes(old, s.bodies.at(body)) && !overlaps(old, t)) bad("The cut removes no material. Change the direction or the solid");
    }
    if (!after.IsNull()) s.bodies[body] = boolean(s.bodies[body], after, '-');   // The holes also go through a wall that is in a post.
    s.tools[f.id] = {{t}, op, body, {}, line}; if (!after.IsNull()) s.tools[f.id].more = {{{after}, '-', body}};
}
std::map<int, TopoDS_Shape> Evaluator::redo(const Document& d, const Feature& f, const std::map<std::string, double>& vars, const std::map<int, TopoDS_Shape>& before, const std::map<int, gp_Ax3>& planes, const Moves& moves) {
    std::map<int, std::shared_ptr<const Sketch>> solved; for (auto& q : d.features) if (q.sketch) solved[q.id] = q.sketch;
    Step s; s.bodies = before; s.moves = moves; Evaluator().apply(d, f, vars, s, planes, solved); return s.bodies;
}
const Feature* ownerOf(const Document& d, const std::string& n) {   // The sketch that has a reference dimension with this name
    for (auto& f : d.features) if (f.sketch) for (auto& k : f.sketch->cons) if (k.name == n && !n.empty()) return &f;
    return nullptr;
}
std::string explained(const Document& d, const std::string& error) {
    const std::string unknown = "Unknown variable: "; const size_t i = error.find(unknown); if (i == std::string::npos) return error;
    const std::string n = error.substr(i + unknown.size()); const Feature* f = ownerOf(d, n); if (measureOf(d, n)) return n + " is a measurement. A sketch or a feature can use it, but a variable cannot";
    return f ? "The size " + n + " is a result of " + f->name + ". Only later sketches and features can use it" : error;
}
// The old solids at the position that they have now
std::vector<Track::Past> Evaluator::movedPast(const std::vector<Past>& all, const Moves& moved) {
    std::vector<Track::Past> l; for (auto& x : all) { l.push_back({{}, x.links}); for (auto& [b, shape] : x.bodies) { const gp_Trsf a = moveOf(x.moves, b), z = moveOf(moved, b); if (sameMove(a, z)) l.back().bodies[b] = shape; else if (const gp_Trsf t = z * a.Inverted(); std::fabs(t.ScaleFactor() - 1) < 1e-9) l.back().bodies[b] = shape.Moved(TopLoc_Location(t)); } }
    return l;
}
std::shared_ptr<const Measured> Evaluator::measured(const json& m, int place, const std::map<int, TopoDS_Shape>& solids, const Moves& moved) {
    Kept& k = kept_[{num(m, "id"), place}]; k.used = true; json from = m; for (auto* i : {"v", "hidden", "name"}) from.erase(i);
    std::map<int, TopoDS_Shape> on; for (auto* e : {"a", "b", "c"}) if (m.contains(e)) if (auto b = solids.find(num(m[e], "body")); b != solids.end()) on[b->first] = b->second;
    if (k.r && k.from == from && std::equal(on.begin(), on.end(), k.on.begin(), k.on.end(), [](auto& x, auto& y) { return x.first == y.first && x.second.IsEqual(y.second); })) return k.r;
    const Track track(movedPast(k.past, moved)); auto r = std::make_shared<const Measured>(measureKept(m, on, moved));
    if (r->error.empty()) { k.past.insert(k.past.begin(), {on, moved, track.links()}); if (k.past.size() > kPast) k.past.pop_back(); }
    k.from = from; k.on = on; k.r = r; return r;
}
// A feature that uses the name of a measurement
static bool usesName(const Feature& f, const std::string& n) {
    bool any = false; auto in = [&](const std::string& e) { any |= e.find(n) != std::string::npos && renameIn(e, n, "?") != e; };
    json p = f.p; eachExpr(f.type, p, [&](json& x, const std::string&) { if (!x.is_number()) in(text(json{{"x", x}}, "x")); }); if (f.sketch) for (auto& c : f.sketch->cons) in(c.expr); return any;
}
Result Evaluator::run(const Document& d, const std::atomic<uint64_t>* newest, uint64_t mine, int view) {
    auto t0 = std::chrono::steady_clock::now();
    Result r; r.serial = mine;
    std::map<std::string, double> vars; std::string err; evalVariables(d.vars, vars, err);
    std::map<int, std::shared_ptr<const Sketch>> solved;
    std::map<int, gp_Ax3> planes;
    std::map<int, std::string> sketchKeys;
    auto oldSteps = std::move(steps_); steps_.clear();
    bool same = true; size_t n = 0; Step cur; struct Use { const json* m; double value; std::string by; int id; }; std::map<int, Use> inUse;
    auto resolved = [&](const Feature& f) -> json {   // The key has the calculated values. A changed variable thus changes the key.
        json k = f.p; k.erase("now"); if (f.type == "datum") k.erase("hidden"); if (kSolid.count(f.type)) if (json q = frames(d); !q.empty()) k["#frames"] = q; k["#"] = {f.type, f.id, f.suppressed, f.solid ? f.solid->id : f.cage ? f.cage->id : 0}; if (f.part) k["#part"] = f.part->id;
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
        const auto solids = cur.bodies; const Moves moved = cur.moves; std::optional<Track> track;
        if (auto q = past_.find(f.id); compare && q != past_.end()) {   // The old solids go to the new position, because the data of a face does this also.
            track.emplace(movedPast(q->second, moved));
        } else track.emplace(std::vector<Track::Past>{});   // An inserted part must not use the solids of the open part.
        // A measurement is a value of the solids before the feature. Later, its value must stay the same. Thus there can be no loop.
        const Step was = d.measures.empty() ? Step{} : cur;
        if (!f.suppressed) for (auto& m : d.measures) if (const std::string name = m["name"]; usesName(f, name)) {
            auto q = measured(m, f.id, cur.bodies, cur.moves); if (!q->error.empty()) { stepErr = "The measurement " + name + " has no value at this place in the history: " + q->error; vars.erase(name); continue; }
            vars[name] = q->value; inUse.try_emplace(num(m, "id"), Use{&m, q->value, f.name, f.id});
        }
        try { key = resolved(f).dump(); } catch (const std::exception&) { key = "?" + std::to_string(f.id); stepErr = "The feature data is not correct"; }
        if (f.type == "gear" && num(f.p, "mate")) try { const GearPlace g = gearPlace(d, f, vars, cur.moves); key += jv(g.ax.Location().XYZ()).dump() + jv(g.ax.Direction().XYZ()).dump() + jv(g.ax.XDirection().XYZ()).dump() + json{g.shape.module, g.shape.pressure, g.shape.height, g.shape.backlash, g.shape.angle, g.shape.helix, g.shape.twice, g.shape.shift, g.shape.teeth, g.shape.bevel, g.shape.shaft, g.shape.worm}.dump(); } catch (const KernelError&) { key += "?"; }   // The first gear is not in the key.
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
                    const int follow = t.faces.empty() ? 0 : followFaces(t, cur.bodies, planes[f.id], since); change = follow == 2;
                    std::map<std::pair<int, int>, std::vector<Geometry>> cuts;   // For each body and face: the lines that no copy uses yet
                    for (auto& g : t.geos) if (g.isSection()) {
                        auto b = cur.bodies.find(g.extBody); const int n = b == cur.bodies.end() ? 0 : findFace(b->second, movedSig(g.ext, since(g.extBody))); if (!n) { stepErr = "The face of a cut line is lost"; continue; }
                        auto [at, first] = cuts.try_emplace({g.extBody, n}); auto& list = at->second; if (first) list = cutFace(b->second, n, planes[f.id]);
                        // A face can have more than one line. Each copy keeps the nearest one. The two parts of a trimmed line use the same one.
                        const Geometry* best = nullptr; for (auto& k : list) if (farFrom(k, g) < 1e299 && (!best || farFrom(k, g) < farFrom(*best, g))) best = &k;
                        if (!best) { stepErr = "The sketch plane does not cut a face in the same way as before. Delete the cut line and copy it again"; continue; }
                        Geometry k = *best; alignTo(k, g); if (!g.cut) list.erase(list.begin() + (best - list.data())); moves.push_back({g.id, k, faceSig(b->second, n)});
                    }
                    for (auto& g : t.geos) if (g.extBody && !g.isSection()) {
                        if (const Feature* q = d.find(g.extBody); q && q->type == "datum") {
                            auto a = planes.find(q->id); if (a == planes.end()) { stepErr = "The construction object is lost"; continue; }
                            auto k = datumGuide(q->p, a->second, r.datums[q->id].size, planes[f.id]); if (!k || k->type != g.type) { stepErr = "The construction object has no line on the sketch plane now"; continue; }
                            moves.push_back({g.id, *k, {}}); continue;
                        }
                        auto b = cur.bodies.find(g.extBody); if (g.isCorner()) { Corner c = movedCorner(g.corner, since(g.extBody)); if (b == cur.bodies.end() || !findCorner(b->second, c)) { stepErr = "A copied corner is lost"; continue; } moves.push_back({g.id, projectCorner(c, planes[f.id]), {}}); continue; }
                        int e = b == cur.bodies.end() ? 0 : findEdge(b->second, movedSig(g.ext, since(g.extBody))); if (!e) { stepErr = "A projected edge is lost"; continue; }
                        moves.push_back({g.id, projectEdge(b->second, e, planes[f.id]), edgeSig(b->second, e)});
                    }
                    { Sketch q = t; for (auto& m : moves) change |= q.updateExternal(m.id, m.now, m.sig); }
                    if (change) { SolveResult q = t.solve(vars, nullptr, {}, nullptr, &moves); if (q.ok) { for (auto& m : moves) t.updateExternal(m.id, m.now, m.sig);   // The solver has a small error. Without this, the next calculation finds a movement again.
                        solved[f.id] = std::make_shared<Sketch>(t); r.moved[f.id] = {f.sketch, solved[f.id]}; } else stepErr = "The sketch cannot follow the projected edge"; }
                    else if (follow) { solved[f.id] = std::make_shared<Sketch>(t); r.moved[f.id] = {f.sketch, solved[f.id]}; }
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
        if (f.type == "datum" && !f.suppressed && stepErr.empty()) {
            try { const Datum q = datumPlace(d, f, vars, planes, cur.bodies, now, cur.moves, &solved); planes[f.id] = q.ax; r.datums[f.id] = {q.size, q.solutions}; } catch (const KernelError& e) { stepErr = e.text; } catch (...) { stepErr = "The construction object is not correct"; }
            if (planes.count(f.id)) { auto& a = planes[f.id]; key += jv(a.Location().XYZ()).dump() + jv(a.Direction().XYZ()).dump() + jv(a.XDirection().XYZ()).dump(); }
        }
        if (!stepErr.empty()) key += "!" + stepErr;   // A step from the cache must have the same error.
        std::map<int, std::string> sketchDeps;
        for (auto* field : {"sketch", "sketch2", "path", "plane_sketch"})
            if (int id = num(f.p, field)) sketchDeps[id] = sketchKeys[id];
        if (f.p.contains("more")) for (int id : ints(f.p, "more")) sketchDeps[id] = sketchKeys[id];
        for (int i : usesOf(f.p)) if (isDatum(d, i)) sketchDeps[i] = sketchKeys[i];
        if (f.type == "sketch" || f.type == "datum") sketchKeys[f.id] = json::array({key, stepErr, now, planes.count(f.id)}).dump();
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
            for (auto [face, on] : {std::pair{"to_sig", "to_body"}, std::pair{"to_sig2", "to_body2"}, std::pair{"begin_sig", "begin_body"}}) if (f.p.contains(face)) {
                auto selectedTo = [&, on = on](const std::map<int, TopoDS_Shape>& bodies) {
                    int id = num(f.p, on); return id ? id : bodies.empty() ? 0 : bodies.rbegin()->first;
                };
                int id = selectedTo(cur.bodies); toBody = toBody && id == selectedTo(before) && sameBody(id);
            }
            if (f.p.contains("to_next")) toBody = false;   // It reads all solids.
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
                Step before = cur; Stop stop(newer, limits); StopScope scope(stop); const auto t1 = std::chrono::steady_clock::now();
                KeepData keep(before.bodies);
                try { apply(d, f, vars, cur, planes, solved); }
                catch (const KernelError& e) { auto cuts = std::move(cur.cuts); auto copies = std::move(cur.copies); cur = before; cur.error = e.text; cur.copies = std::move(copies); if (f.type == "lid") cur.cuts = std::move(cuts); }
                catch (const std::exception&) { cur = before; cur.error = "The feature data is not correct"; }
                catch (...) { cur = before; cur.error = "The feature did not work"; }
                if (const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count(); ms > r.slowestMs) { r.slowestMs = ms; r.slowest = f.id; }
                keep.restore([&](const std::function<void(TopoDS_Shape&)>& own) {
                    for (auto& [id, b] : cur.bodies) if (auto o = before.bodies.find(id); o == before.bodies.end() || !o->second.IsSame(b)) own(b);
                    if (auto t = cur.tools.find(f.id); t != cur.tools.end() && !before.tools.count(f.id)) { for (auto& q : t->second.shapes) own(q); for (auto& m : t->second.more) for (auto& q : m.shapes) own(q); }
                });
                if (stop.why() != Stop::No) freeMemory();
                // After a stop, the result can look correct and have an error. Thus do not use it.
                if (stop.why() == Stop::Newer) break;
                if (stop.why() != Stop::No) { cur = before; cur.error = stop.why() == Stop::Time ? "This feature needs too much time. Use a simpler shape" : "This feature needs too much memory. Use a simpler shape"; }
            }
        }
        if (!same && cur.error.empty() && !f.suppressed) for (auto& [id, u] : inUse) {
            auto q = measured(*u.m, -f.id, cur.bodies, cur.moves); if (!q->error.empty() || std::fabs(q->value - u.value) <= 1e-6 * std::max(1.0, std::fabs(u.value))) continue;
            const std::string name = (*u.m)["name"]; cur.bodies = was.bodies; cur.tools = was.tools; cur.moves = was.moves; cur.cuts = was.cuts; cur.copies = was.copies;
            cur.error = u.id == f.id ? "This feature uses the measurement " + name + " and also changes it" : "This feature changes the measurement " + name + ", but " + u.by + " uses it. Move this feature before " + u.by; break;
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
            bool refers = !cur.now.empty(); if (f.sketch) for (auto& g : f.sketch->geos) refers |= g.extBody != 0;
            if (refers && !f.suppressed) { auto& q = past_[f.id]; if (q.empty() || !std::equal(q[0].bodies.begin(), q[0].bodies.end(), solids.begin(), solids.end(), [](auto& a, auto& b) { return a.first == b.first && a.second.IsEqual(b.second); })) { q.insert(q.begin(), {solids, moved, track->links()}); if (q.size() > kPast) q.pop_back(); } }
        }
        if (f.type == "scale" && cur.now.contains("stretch")) { auto& q = r.stretched[f.id]; for (size_t i = 0; i < 6; ++i) q[i] = cur.now["stretch"][i]; }
        if ((f.type == "split" || (f.type == "lid" && f.p.contains("distance"))) && cur.error.empty() && cur.bodies.count(f.id)) { const int b = num(f.p, "body"); r.partOf[f.id] = b ? b : num(cur.now, "body"); }
        r.cuts = cur.cuts; r.copies = cur.copies; r.steps.push_back({f.id, cur.bodies}); r.moves.push_back(cur.moves);
        ++n;
    }
    // The steps after the marker stay correct if no step before them changed. The same is true if a newer document stopped this run.
    if (same && (visible < d.features.size() || newer()))
        steps_.insert(steps_.end(), oldSteps.begin() + std::min(n, oldSteps.size()), oldSteps.end());
    if (!newest || newest->load() == mine) { std::erase_if(keys_, [&](auto& k) { return !solved.count(k.first); }); std::erase_if(past_, [&](auto& k) { return !d.find(k.first); }); }   // Deleted sketches.
    r.planes = planes;
    std::map<int, std::pair<TopoDS_Shape, std::shared_ptr<const Mesh>>> keep;
    r.shown = r.steps.size();
    if (view > 0) for (size_t i = 0; i < r.steps.size(); ++i) if (r.steps[i].first == view) r.shown = i;
    static const std::map<int, TopoDS_Shape> none;
    if (view >= 0 && !newer()) {   // The joints and the print sides use the same comparison as the features.
        const auto& solids = r.shown ? r.steps[r.shown - 1].second : none; const Moves moved = r.shown ? r.moves[r.shown - 1] : Moves{}; std::set<int> there; r.early = visible < d.features.size() || r.shown < r.steps.size();
        auto find = [&](std::map<int, Result::Follow>& to, int id, int key, int on, const json& from, bool face) {
            there.insert(key); const auto b = solids.find(on); if (b == solids.end()) return; const gp_Trsf now = moveOf(moved, on), old = from.contains("t") ? trsf(from["t"]) : gp_Trsf(); Result::Follow k{from, 0, {}};
            std::vector<EdgeSig> e{sig(from.at("sig"))}; if (!sameMove(now, old)) e[0] = movedSig(e[0], now * old.Inverted());
            auto& past = ends_[key]; const Track track(movedPast(past, moved));
            try { if (findItems(b->second, e, face)) { k.item = e[0].index; k.now = e[0]; } } catch (...) {} to[id] = k;
            if (k.item && (past.empty() || !r.early) && (past.empty() || !past[0].bodies.count(on) || !past[0].bodies.at(on).IsEqual(b->second))) { past.insert(past.begin(), {{{on, b->second}}, moved, track.links()}); if (past.size() > kPast) past.pop_back(); }
        };
        for (auto& x : d.joints) find(r.joints, x["id"], x["id"], x["on"], x, x["face"]);
        for (auto& [k, x] : d.solids.items()) if (x.contains("print")) find(r.prints, std::stoi(k), -std::stoi(k), std::stoi(k), x["print"], true);
        std::erase_if(ends_, [&](auto& k) { return !there.count(k.first); });
        for (auto& m : d.measures) r.measures[num(m, "id")] = {m, measured(m, 0, solids, moved)};
        std::erase_if(kept_, [](auto& k) { return !std::exchange(k.second.used, false); });
    }
    for (auto& [id, s] : r.shown ? r.steps[r.shown - 1].second : none) {
        if (view < 0) { r.bodies[id] = {s, nullptr}; continue; }   // An inserted part needs no triangles.
        if (newest && newest->load() != mine) break;
        auto it = meshes_.find(id);
        std::shared_ptr<const Mesh> m;
        if (it != meshes_.end() && it->second.first.IsSame(s)) m = it->second.second;
        else {
            Stop stop(newer, {1e9, 1e9}); StopScope scope(stop); const auto t2 = std::chrono::steady_clock::now();
            try { m = std::make_shared<Mesh>(tessellate(s, displayAccuracy(diagonal(s)))); }
            catch (const KernelError& e) { r.errors[id] = e.text; m = std::make_shared<Mesh>(); }
            r.meshMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t2).count();
            if (stop.why() != Stop::No) break;   // The mesh is not complete, or it is empty. The next run must not use it.
        }
        keep[id] = {s, m}; r.bodies[id] = {s, m};
    }
    if (newest && newest->load() != mine) keep.insert(meshes_.begin(), meshes_.end());   // A newer document stopped this run. The next run needs the other meshes.
    meshes_ = std::move(keep);
    if (view >= 0 && !(newest && newest->load() != mine)) {   // An older result than the newest is not used.
        for (auto& x : r.steps) for (auto& b : x.second) b.second = copies_.of(b.second);
        for (auto& b : r.bodies) b.second.shape = copies_.of(b.second.shape);
        for (auto& c : r.cuts) c.second.solid = copies_.of(c.second.solid);
        copies_.done();
    }
    r.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    return r;
}
}
