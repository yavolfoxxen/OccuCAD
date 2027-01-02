// SPDX-License-Identifier: LGPL-2.1-or-later
#include "measures.h"
#include "session_util.h"
#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepTools.hxx>
#include <BRepTopAdaptor_FClass2d.hxx>
#include <BRep_Tool.hxx>
#include <Standard_Failure.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <functional>
namespace vrcad {
namespace {
json jp3(const gp_Pnt& p) { return {p.X(), p.Y(), p.Z()}; }
json jp3(const Vec3& p) { return {p.x, p.y, p.z}; }
gp_Pnt point3(const json& j) {
    if (!j.is_array() || j.size() != 3) bad("A point must have three numbers");
    for (auto& x : j) if (!x.is_number() || !std::isfinite(x.get<double>()) || std::fabs(x.get<double>()) > 1e6) bad("A point must have three numbers");
    return gp_Pnt(j[0], j[1], j[2]);
}
// The points of an edge or a face, for a search of the point that is farthest from a second point
class Cloud {
public:
    explicit Cloud(const TopoDS_Shape& s) {
        for (TopExp_Explorer e(s, TopAbs_VERTEX); e.More(); e.Next()) at_.push_back({BRep_Tool::Pnt(TopoDS::Vertex(e.Current())), -1, -1, 0, 0});
        for (TopExp_Explorer e(s, TopAbs_EDGE); e.More(); e.Next()) {
            const TopoDS_Edge& k = TopoDS::Edge(e.Current()); if (BRep_Tool::Degenerated(k)) continue;
            BRepAdaptor_Curve c(k); if (c.GetType() == GeomAbs_Line) continue;
            curves_.push_back(c); const double a = c.FirstParameter(), z = c.LastParameter(); for (int i = 0; i <= 32; ++i) { const double u = a + (z - a) * i / 32; at_.push_back({c.Value(u), (int)curves_.size() - 1, -1, u, 0}); }
        }
        for (TopExp_Explorer e(s, TopAbs_FACE); e.More(); e.Next()) {
            const TopoDS_Face& k = TopoDS::Face(e.Current()); BRepAdaptor_Surface f(k); if (f.GetType() == GeomAbs_Plane || f.GetType() == GeomAbs_Cylinder || f.GetType() == GeomAbs_Cone) continue;   // Their farthest points are on the edges.
            Patch p{f, std::make_shared<BRepTopAdaptor_FClass2d>(k, 1e-7), 0, 0, 0, 0}; BRepTools::UVBounds(k, p.u0, p.u1, p.v0, p.v1); patches_.push_back(p);
            for (int i = 0; i <= 24; ++i) for (int j = 0; j <= 24; ++j) { const double u = p.u0 + (p.u1 - p.u0) * i / 24, v = p.v0 + (p.v1 - p.v0) * j / 24; if (p.has(u, v)) at_.push_back({p.f.Value(u, v), -1, (int)patches_.size() - 1, u, v}); }
        }
        if (at_.empty()) bad("The app cannot measure these items");
    }
    gp_Pnt along(const gp_XYZ& d) const { size_t b = 0; double x = -1e300; for (size_t i = 0; i < at_.size(); ++i) if (const double y = at_[i].p.XYZ().Dot(d); y > x) { x = y; b = i; } return at_[b].p; }
    // The farthest point from q. The search starts at the best known point and becomes finer.
    gp_Pnt from(const gp_Pnt& q) const {
        At b = at_[0]; double far = -1; for (auto& x : at_) if (const double d = x.p.SquareDistance(q); d > far) { far = d; b = x; }
        auto use = [&](const gp_Pnt& p, double u, double v) { const double d = p.SquareDistance(q); if (d <= far) return false; far = d; b.p = p; b.u = u; b.v = v; return true; };
        if (b.curve >= 0) { auto& c = curves_[(size_t)b.curve]; const double a = c.FirstParameter(), z = c.LastParameter(); for (double h = (z - a) / 32; h > 1e-11 * (1 + std::fabs(z - a));) { const double u = b.u; bool any = false; for (double w : {u - h, u + h}) if (w >= a && w <= z) any |= use(c.Value(w), w, 0); if (!any) h /= 2; } }
        if (b.patch >= 0) { auto& p = patches_[(size_t)b.patch]; double h = (p.u1 - p.u0) / 24, k = (p.v1 - p.v0) / 24; for (int n = 0; n < 200 && (h > 1e-9 || k > 1e-9); ++n) { const double u = b.u, v = b.v; bool any = false; for (int i = -1; i < 2; ++i) for (int j = -1; j < 2; ++j) if ((i || j) && p.has(u + i * h, v + j * k)) any |= use(p.f.Value(u + i * h, v + j * k), u + i * h, v + j * k); if (!any) { h /= 2; k /= 2; } } }
        return b.p;
    }
private:
    struct At { gp_Pnt p; int curve, patch; double u, v; };
    struct Patch { BRepAdaptor_Surface f; std::shared_ptr<BRepTopAdaptor_FClass2d> in; double u0, u1, v0, v1; bool has(double u, double v) const { return u >= u0 - 1e-12 && u <= u1 + 1e-12 && v >= v0 - 1e-12 && v <= v1 + 1e-12 && in->Perform(gp_Pnt2d(u, v)) != TopAbs_OUT; } };
    std::vector<At> at_; std::vector<BRepAdaptor_Curve> curves_; std::vector<Patch> patches_;
};
struct Side { TopoDS_Shape shape; const TopoDS_Shape* solid = nullptr; Item item; gp_Pnt p; bool point = false; };
Side at(const gp_Pnt& p) { Side s; s.point = true; s.p = p; s.shape = BRepBuilderAPI_MakeVertex(p).Shape(); return s; }
gp_Pnt ofEdge(const TopoDS_Shape& s, int edge, const std::string& where) {
    if (where == "middle") { const Vec3 m = edgeSig(s, edge).mid; return gp_Pnt(m.x, m.y, m.z); }
    BRepAdaptor_Curve c(TopoDS::Edge(subEdge(s, edge))); if (c.GetType() == GeomAbs_Circle) return c.Circle().Location();
    if (c.GetType() == GeomAbs_Ellipse) return c.Ellipse().Location();
    bad("This edge has no center");
}
Side ofItem(const TopoDS_Shape& s, int face, int edge, const std::string& where) {
    if (!where.empty()) return at(ofEdge(s, edge, where));
    Side o; o.solid = &s; o.item = {face, edge}; o.shape = face ? subFace(s, face) : subEdge(s, edge); return o;
}
json all(const std::vector<Side>& s, bool longest) {
    if (s.size() == 3) {   // The angle at the second point
        for (auto& x : s) if (!x.point) bad("An angle between three ends needs three points");
        const gp_Vec a(s[1].p, s[0].p), b(s[1].p, s[2].p); if (a.Magnitude() < 1e-6 || b.Magnitude() < 1e-6) bad("Two points are at the same position");
        return {{"angle", a.Angle(b) * 180 / kPi}, {"points", {jp3(s[0].p), jp3(s[1].p), jp3(s[2].p)}}};
    }
    Between m;
    if (s[0].solid && s[1].solid) m = between(*s[0].solid, s[0].item, *s[1].solid, s[1].item);
    else {
        BRepExtrema_DistShapeShape d(s[0].shape, s[1].shape); if (!d.IsDone() || !d.NbSolution()) bad("The app cannot measure these items");
        const gp_Pnt p = d.PointOnShape1(1), q = d.PointOnShape2(1); m.distance = d.Value(); m.a = {p.X(), p.Y(), p.Z()}; m.b = {q.X(), q.Y(), q.Z()};
        const Side& k = s[0].solid ? s[0] : s[1]; gp_Ax1 line;   // From a point to the axis of a round face
        if (k.solid && k.item.face && axisOf(*k.solid, k.item, line)) {
            const gp_Pnt c = s[0].solid ? s[1].p : s[0].p, n = line.Location().Translated(gp_Vec(line.Direction()) * gp_Vec(line.Location(), c).Dot(gp_Vec(line.Direction())));
            if (const double r = n.Distance(c); r > 1e-6) { m.centers = r; const gp_Pnt &f = s[0].solid ? n : c, &g = s[0].solid ? c : n; m.c = {f.X(), f.Y(), f.Z()}; m.d = {g.X(), g.Y(), g.Z()}; }
        }
    }
    json o = {{"distance", m.distance}, {"points", {jp3(m.a), jp3(m.b)}}}; if (m.hasAngle) o["angle"] = m.angle;
    if (m.centers > 0) { o["centers"] = m.centers; o["center_points"] = {jp3(m.c), jp3(m.d)}; }
    if (longest) { gp_Pnt p, q; o["longest"] = farthest(s[0].shape, s[1].shape, p, q); o["longest_points"] = {jp3(p), jp3(q)}; }
    return o;
}
double valueOf(const json& o, const std::string& of) {
    if (of == "shortest" && o.contains("distance")) return o["distance"];
    if (of == "x" || of == "y" || of == "z") { const json& p = o.contains("center_points") ? o["center_points"] : o["points"]; if (p.size() != 2) bad("This measurement has only an angle"); const size_t i = (size_t)(of[0] - 'x'); return std::fabs(p[0][i].get<double>() - p[1][i].get<double>()); }
    if (!o.contains(of)) bad(of == "angle" ? "These ends have no angle" : of == "centers" ? "These ends have no centers" : "This measurement has only an angle");
    return o[of];
}
const std::vector<const char*> kEnds = {"a", "b", "c"};
}
double farthest(const TopoDS_Shape& x, const TopoDS_Shape& y, gp_Pnt& p, gp_Pnt& q) {
    try {
        // The farthest points are at the ends of the two items in two opposite directions.
        const Cloud a(x), b(y); double best = -1; const int n = 300;
        for (int i = 0; i < n; ++i) {
            const double z = 1 - (2 * i + 1.0) / n, r = std::sqrt(1 - z * z), w = i * 2.399963229728653; const gp_XYZ d(r * std::cos(w), r * std::sin(w), z);
            const gp_Pnt s = a.along(d), t = b.along(d * -1); if (const double k = s.Distance(t); k > best) { best = k; p = s; q = t; }
        }
        for (int i = 0; i < 60; ++i) { p = a.from(q); q = b.from(p); const double k = p.Distance(q); if (k < best + 1e-10 && i > 1) { best = std::max(best, k); break; } best = k; }
        return p.Distance(q);
    } catch (const Standard_Failure&) { bad("The app cannot measure these items"); }
}
json measureNow(const json& c, const std::map<int, BodyResult>& bodies, bool longest) {
    std::vector<Side> s;
    for (auto* k : kEnds) {
        if (!c.contains(k) && s.size() == 2) break; if (!c.contains(k) || !c[k].is_object()) bad("Select two faces, edges or points"); const json& q = c[k];
        if (q.contains("point")) { s.push_back(at(point3(q["point"]))); continue; }
        auto it = bodies.find(num(q, "body")); if (it == bodies.end()) bad("The body does not exist"); const int face = num(q, "face"), edge = num(q, "edge"); if (!face == !edge) bad("Select two faces, edges or points");
        const std::string where = text(q, "at"); if (!where.empty() && (!edge || (where != "middle" && where != "center"))) bad("The place must be the middle or the center of an edge"); s.push_back(ofItem(it->second.shape, face, edge, where));
    }
    return all(s, longest);
}
json measureItem(const json& c, const std::map<int, BodyResult>& bodies, const Moves& moves) {
    if (!c.is_object()) bad("Select two faces, edges or points"); const int b = num(c, "body");
    if (!b) { if (!c.contains("point")) bad("Select two faces, edges or points"); return {{"point", jp3(point3(c["point"]))}}; }
    auto it = bodies.find(b); if (it == bodies.end()) bad("The body does not exist"); const TopoDS_Shape& s = it->second.shape; json o = {{"body", b}, {"t", trsfJson(moveOf(moves, b))}};
    const int face = num(c, "face"), edge = num(c, "edge"); std::string where = text(c, "at"); Vec3 p; bool corner = false;
    if (c.contains("point")) {   // A point that the pointer found: a corner, or the middle or the center of an edge
        const gp_Pnt q = point3(c["point"]); const Corner k = cornerNear(s, {q.X(), q.Y(), q.Z()}); p = k.p;
        if (gp_Pnt(p.x, p.y, p.z).Distance(q) < 1e-3) corner = true;
        else {
            int n = 0; for (TopExp_Explorer e(s, TopAbs_EDGE); e.More(); e.Next()) ++n;
            for (int i = 1; i <= n && !o.contains("at"); ++i) { TopoDS_Shape e; try { e = subEdge(s, i); } catch (...) { break; } for (auto* w : {"center", "middle"}) try { if (ofEdge(s, i, w).Distance(q) < 1e-3) { o["at"] = w; o["edge"] = sig(edgeSig(s, i)); break; } } catch (const KernelError&) {} }
            if (!o.contains("at")) bad("Select a corner, or the middle or the center of an edge"); return o;
        }
    } else if (where == "start" || where == "end") {
        if (!edge) bad("Select an edge"); const gp_Pnt q = curveEnd(subEdge(s, edge), where == "end").at; p = {q.X(), q.Y(), q.Z()}; corner = true;
    }
    if (corner) { o["corner"] = cornerJson(cornerNear(s, p)); return o; }
    if (!face == !edge) bad("Select a face or an edge");
    if (!where.empty()) { if (!edge || (where != "middle" && where != "center")) bad("The place must be start, end, middle or center of an edge"); ofEdge(s, edge, where); o["at"] = where; }
    o[face ? "face" : "edge"] = sig(face ? faceSig(s, face) : edgeSig(s, edge)); return o;
}
Measured measureKept(const json& m, const std::map<int, TopoDS_Shape>& bodies, const Moves& moves) {
    Measured r; r.items = json::object();
    try {
        std::vector<Side> s;
        for (auto* k : kEnds) if (m.contains(k)) {
            json x = m[k]; if (x.contains("point")) { s.push_back(at(point3(x["point"]))); r.items[k] = x; continue; }
            const int b = num(x, "body"); auto it = bodies.find(b); if (it == bodies.end()) bad("The solid of this measurement is not there"); const gp_Trsf now = moveOf(moves, b), old = trsf(x.at("t")), t = sameMove(now, old) ? gp_Trsf() : now * old.Inverted();
            if (x.contains("corner")) { Corner c = movedCorner(corner(x["corner"]), t); if (!findCorner(it->second, c)) bad("The corner of this measurement is lost"); x["corner"] = cornerJson(c); s.push_back(at(gp_Pnt(c.p.x, c.p.y, c.p.z))); }
            else {
                const bool face = x.contains("face"); const char* of = face ? "face" : "edge"; std::vector<EdgeSig> e{movedSig(sig(x.at(of)), t)};
                if (!findItems(it->second, e, face)) { const EdgeSig q = face ? sameTube(it->second, e[0], false) : EdgeSig(); if (!q.index) bad(std::string("The ") + of + " of this measurement is lost"); e[0] = q; }
                x[of] = sig(e[0]); s.push_back(ofItem(it->second, face ? e[0].index : 0, face ? 0 : e[0].index, text(x, "at")));
            }
            x["t"] = trsfJson(now); r.items[k] = x;
        }
        const std::string of = text(m, "of"); r.data = all(s, of == "longest"); r.value = valueOf(r.data, of);
    } catch (const KernelError& e) { r.error = e.text; } catch (...) { r.error = "The app cannot measure these items"; }
    return r;
}
json measureData(const json& m) {
    json o = json::object(); if (!m.is_object()) bad("The data of the measurement is not correct");
    o["id"] = num(m, "id"); o["name"] = text(m, "name"); if (!validName(o["name"])) bad("Use letters, numbers and _ for the name");
    const std::string of = text(m, "of"); if (std::find(std::begin(kMeasures), std::end(kMeasures), of) == std::end(kMeasures)) bad("The type of the measurement is not correct"); o["of"] = of;
    if (flag(m, "hidden")) o["hidden"] = true; if (m.contains("v") && m["v"].is_number()) o["v"] = m["v"];
    for (auto* k : kEnds) if (m.contains(k)) {
        const json& x = m[k]; if (x.contains("point")) { o[k] = {{"point", jp3(point3(x["point"]))}}; continue; }
        json n = {{"body", num(x, "body")}, {"t", x.at("t")}}; trsf(x.at("t"));
        if (x.contains("corner")) { corner(x["corner"]); n["corner"] = x["corner"]; }
        else { const char* i = x.contains("face") ? "face" : "edge"; sig(x.at(i)); n[i] = x[i]; if (const std::string w = text(x, "at"); !w.empty()) { if (n.contains("face") || (w != "middle" && w != "center")) bad("The data of the measurement is not correct"); n["at"] = w; } }
        o[k] = n;
    } else if (*k != 'c') bad("The data of the measurement is not correct");
    return o;
}
const json* measureOf(const Document& d, const std::string& n) { for (auto& m : d.measures) if (m["name"] == n) return &m; return nullptr; }
void addMeasures(const Document& d, std::map<std::string, double>& vars) { for (auto& m : d.measures) if (m.contains("v")) vars[m["name"]] = m["v"]; }
json viewData(const json& v) {
    json o = {{"name", text(v, "name")}, {"data", v.value("data", json::object())}}; const std::string n = o["name"];
    if (n.empty() || n.size() > 100) bad("Type a name for the view"); if (o["data"].dump().size() > 20000) bad("The data of the view is too large"); return o;
}
// ---------------------------------------------------------------- The commands "measure.*" and "view.*"
json Session::measureCmd(const std::string& op, const json& c) {
    auto r = result(); json& l = doc_.measures; auto find = [&] { for (size_t i = 0; i < l.size(); ++i) if (l[i]["id"] == num(c, "id")) return i; bad("The measurement does not exist"); };
    auto free = [&](const std::string& n) { if (!validName(n)) bad("Use letters, numbers and _ for the name"); if (measureOf(doc_, n) || sizeOwner(n) || std::any_of(doc_.vars.begin(), doc_.vars.end(), [&](auto& v) { return v.name == n; })) bad("This name is in use"); };
    auto measured = [&](json& m) { std::map<int, TopoDS_Shape> b; for (auto& [id, x] : r->bodies) b[id] = x.shape; const Measured q = measureKept(m, b, r->shown ? r->moves[r->shown - 1] : Moves{}); if (!q.error.empty()) bad(q.error); m["v"] = q.value; return q; };
    if (op == "add") {
        if (l.size() >= 500) bad("A part can have 500 measurements"); const Moves moves = r->shown ? r->moves[r->shown - 1] : Moves{}; json m = {{"id", doc_.nextId}};
        for (auto* k : kEnds) if (c.contains(k)) m[k] = measureItem(c[k], r->bodies, moves); else if (*k != 'c') bad("Select two faces, edges or points");
        std::string of = text(c, "of");
        if (of.empty()) {   // The same value that the interface shows first
            m["of"] = m.contains("c") ? "angle" : "shortest"; const Measured q = measured(m); of = m["of"]; if (q.data.contains("centers")) of = "centers"; else if (q.value < 1e-6 && q.data.contains("angle")) of = "angle";
        }
        m["of"] = of; std::string n = text(c, "name"); if (n.empty()) { const std::string base = of == "angle" ? "angle_" : "distance_"; for (int i = 1;; ++i) { n = base + std::to_string(i); if (!measureOf(doc_, n) && !sizeOwner(n) && std::none_of(doc_.vars.begin(), doc_.vars.end(), [&](auto& v) { return v.name == n; })) break; } }
        free(n); m["name"] = n; m = measureData(m); measured(m); l.push_back(m); ++doc_.nextId; return {{"id", m["id"]}, {"name", n}, {"value", m["v"]}};
    }
    json& m = l[find()];
    if (op == "delete") { const std::string n = m["name"]; l.erase(l.begin() + (std::ptrdiff_t)find()); mustBeFree(n); return json::object(); }
    if (op != "set") bad("Unknown command: measure." + op);
    if (c.contains("hidden")) { if (flag(c, "hidden")) m["hidden"] = true; else m.erase("hidden"); }
    if (c.contains("of")) { m["of"] = text(c, "of"); m = measureData(m); measured(m); }
    if (c.contains("name")) if (const std::string a = m["name"], n = text(c, "name"); a != n) { free(n); m["name"] = n; renameAll(a, n); }
    return json::object();
}
json Session::viewCmd(const std::string& op, const json& c) {
    json& l = doc_.views; const std::string n = text(c, "name"); size_t i = 0; while (i < l.size() && l[i]["name"] != n) ++i;
    if (op == "set") { const json v = viewData(c); if (i < l.size()) l[i] = v; else { if (l.size() >= 100) bad("A part can have 100 views"); l.push_back(v); } return json::object(); }
    if (i == l.size()) bad("The view does not exist");
    if (op == "delete") { l.erase(l.begin() + (std::ptrdiff_t)i); return json::object(); }
    if (op != "rename") bad("Unknown command: view." + op);
    json v = l[i]; v["name"] = text(c, "to"); v = viewData(v); for (size_t k = 0; k < l.size(); ++k) if (k != i && l[k]["name"] == v["name"]) bad("This name is in use"); l[i] = v; return json::object();
}
}
