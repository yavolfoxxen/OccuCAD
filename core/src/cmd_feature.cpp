// SPDX-License-Identifier: LGPL-2.1-or-later
// The commands "feature.*", the checks of a feature, and the previews.
#include "session_util.h"
#include "screw_joint.h"
#include "datum.h"
#include "edge_dims.h"
namespace vrcad {
// The movement of a body in one step. A transform makes no faces, so the search for the feature goes through it.
static gp_Trsf movedAt(const Result& r, size_t n, int body) {
    const gp_Trsf a = n ? moveOf(r.moves[n - 1], body) : gp_Trsf(), b = moveOf(r.moves[n], body); return sameMove(a, b) ? gp_Trsf() : b * a.Inverted();
}
// The id of a body after an earlier step. Before a split, a new solid is a part of the solid that the split divides.
static int partAt(const Result& r, size_t n, int body) { while (!r.steps[n].second.count(body)) { auto p = r.partOf.find(body); if (p == r.partOf.end()) break; body = p->second; } return body; }
gp_Trsf movedAfter(const Result& r, int feature, int body) {
    for (size_t n = 0; n < r.shown; ++n) if (r.steps[n].first == feature) { const gp_Trsf a = moveOf(r.moves[n], partAt(r, n, body)), b = moveOf(r.moves[r.shown - 1], body); return sameMove(a, b) ? gp_Trsf() : b * a.Inverted(); }
    return {};
}
// The shape before a scale with different factors. An arrow cannot show one distance through such a scale.
static TopoDS_Shape before(const TopoDS_Shape& s, const std::array<double, 6>& k) { return stretch(s, 1 / k[0], 1 / k[1], 1 / k[2], gp_Pnt(k[3], k[4], k[5])); }
void noStretch(const Result& r, const Document& d, int feature, int body) {
    bool after = false; for (size_t n = 0; n < r.shown; ++n) { const int id = r.steps[n].first; if (id == feature) after = true; else if (after && r.stretched.count(id)) if (auto* f = d.find(id); f && num(f->p, "body") == partAt(r, n, body)) bad(f->name + " has different factors for X, Y and Z. Change the size in the table"); }
}
int madeBy(const Result& r, int body, const Item& i) {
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
std::vector<int> facesMadeBy(const Result& r, int body) {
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
    if (const int here = findFace(step->second.at(body), now); here && kExprs.count(f->type) && f->type != "fill" && f->type != "mirror" && f->type != "polar" && f->type != "linear" && f->type != "path_pattern" && f->type != "point_pattern" && f->type != "thread" && f->type != "bolt" && f->type != "nut" && f->type != "helix" && f->type != "pins" && f->type != "grid_box" && f->type != "screw_post") {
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
        if (g) for (auto& x : s.cons) if (isLength(x.type)) {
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
    const bool place = !change || c.contains("points") || num(c, "face") || num(c, "across") || c.contains("plane") || num(c, "datum");
    if (place) {
        for (auto* k : {"plane", "offset", "angle", "axis", "points", "corners", "corner_body", "frame", "face_sig", "face_body", "cap", "cap_end", "edge_sig", "edge_body", "mid_sig", "mid_body", "round", "across", "across_end", "across_sig", "across_body", "across_sketch", "chord", "start", "turn", "over", "datum"}) f.p.erase(k);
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
    } else if (const int id = num(c, "datum")) {   // On a construction plane
        const Feature* q = nullptr; for (size_t i = 0, m = doc_.visible(); i < m && doc_.features[i].id != f.id; ++i) if (doc_.features[i].id == id) q = &doc_.features[i];
        if (!q || !isDatum(doc_, id, 0)) bad(isDatum(doc_, id, 0) ? late : "Select a construction plane"); f.p["datum"] = id;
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
    if (change || look || f.p.contains("angle") || f.p.contains("points") || f.p.contains("corners") || f.p.contains("mid_sig") || f.p.contains("across_end") || f.p.contains("datum")) {   // Test the plane. The interface uses it until the solids are ready.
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
    for (auto [k, kind] : {std::pair{"to_datum", 0}, {"to_datum2", 0}, {"axis_datum", 1}, {"axis2_datum", 1}}) if (f.p.contains(k)) { const int id = num(f.p, k); if (!before(id) || !isDatum(doc_, id, kind)) bad(kind ? "Select a construction axis" : "Select a construction plane"); }
    if (num(f.p, "plane_sketch")) { auto* q = before(num(f.p, "plane_sketch")); if (!q || (!q->sketch && !isDatum(doc_, q->id, 0))) bad("Select a sketch or a construction plane"); }
    if (f.p.contains("axis_datum") && f.type != "polar" && f.type != "linear" && f.type != "revolve" && f.type != "groove" && f.type != "helix") bad("This feature cannot use a construction axis");
    if (f.p.contains("axis2_datum") && f.type != "linear") bad("Only a line pattern has a second direction");
    if (num(f.p, "source") && !before(num(f.p, "source"))) bad("The source feature does not exist");
    if (f.p.contains("sources")) for (int i : ints(f.p, "sources")) if (!before(i)) bad("The source feature does not exist");
    auto want = [&](std::initializer_list<const char*> ks) { for (auto* k : ks) if (!f.p.contains(k)) bad(std::string("The value is missing: ") + k); };
    if (f.type == "pad" || f.type == "pocket") { want({"sketch"}); if (!flag(f.p, "through") && !f.p.contains("to_sig") && !f.p.contains("to_datum") && !flag(f.p, "to_next")) want({"length"}); if (f.type == "pad" && (flag(f.p, "through") || flag(f.p, "through2"))) bad("A pad must have a length"); }
    else for (auto* k : {"length2", "through2", "to_sig2", "to_datum", "to_datum2", "gap", "gap2", "to_next", "begin", "begin_sig", "begin_datum"}) if (f.p.contains(k)) bad("Only a pad or a pocket has a second direction or a different end");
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
    if (f.type == "wrap") {
        want({"sketch", "height"}); if (!f.p.contains("face_sigs")) bad("Select a cylinder, a round hole or a cone"); if (!(value(f.p, "height", v) >= 1e-3)) bad("The height must be more than zero");
        if (const std::string o = text(f.p, "op", "add"); o != "add" && o != "cut") bad("Add the shape or cut it");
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
        if (const std::string k = text(f.p, "keep", "both"); k != "both" && k != "front" && k != "back") bad("Keep the front side, the back side or both");
    }
    if (f.type == "lid") {
        if (!f.p.contains("plane_sig")) bad("Select the flat face around the opening, or the top of a closed solid");
        if (const std::string k = text(f.p, "kind", "edge"); k != "edge" && k != "snap" && k != "screws" && k != "clips") bad("The type of the lid must be edge, snap, screws or clips"); else if (k == "screws") { lidScrews(f.p, v); if (f.p.contains("places") && f.p["places"] != "auto") checkPlaces(f.p["places"], "Set one screw or more in the opening", "The maximum is 100 screws", "The place of a screw is not correct"); } else if (k == "clips") { if (f.p.contains("places") && f.p["places"] != "auto") checkPlaces(f.p["places"], "Set one clip or more", "The maximum is 100 clips", "The place of a clip is not correct"); lidClips(f.p, v); }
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
    if (f.type == "screw_post") { want({"sketch", "height"}); if (const std::string o = text(f.p, "op", "add"); o != "add" && o != "new") bad("A post adds material"); postShape(f.p, v); }
    if (f.type == "screws") { want({"sketch"}); screwJoint(f.p, v); }
    if (f.type == "grid_box") { if (const std::string k = text(f.p, "kind", "box"); k != "box" && k != "plate") bad("The type must be box or plate"); gridSize(gridOf(f.p, v)); }
    if (f.type == "gear") {
        if (num(f.p, "mate")) { const Feature* q = before(num(f.p, "mate")); if (!q || q->type != "gear") bad("Select a gear that is before this one in the history"); if (!gearPlace(doc_, *q, v).shape.bevel) want({"teeth"}); } else want({"module", "teeth", "height"});
        const GearShape g = gearPlace(doc_, f, v).shape; const GearSize q = gearSize(g); if (!g.internal && !g.rack && !g.bevel && g.bore > q.root - 0.02 * g.module) bad("The hole is too large for this gear"); }
    if (f.type == "linear") { want({"count", "step"}); if (f.p.contains("count2")) want({"count2", "step2"}); }
    if (f.type == "path_pattern") { if (!f.p.contains("path_sigs")) want({"path"}); want({"count"}); }
    if (f.type == "point_pattern") {
        want({"sketch"}); const Sketch& k = *before(num(f.p, "sketch"))->sketch;
        if (!num(f.p, "base")) bad("The sketch must have two points or more");
        if (auto* g = k.geo(num(f.p, "base")); !g || !givesPoint(*g)) bad("Select a point or a circle of the sketch");
    }
    if (kSolid.count(f.type) && f.type != "pad" && f.type != "pocket") if (auto it = kExprs.find(f.type); it != kExprs.end() && f.type != "revolve" && f.type != "groove" && f.type != "hole" && f.type != "helix" && f.type != "gear" && f.type != "bolt" && f.type != "nut" && f.type != "sweep" && f.type != "pipe" && f.type != "fill" && f.type != "wrap" && f.type != "grid_box" && f.type != "screw_post") for (auto* k : it->second) want({k});
}
// The fields that a command cannot write directly. One name on each line prevents git conflicts.
static const std::set<std::string> kOwn = {   // One line for each item. This prevents git conflicts.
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
    "begin_sig",
    "to_round",
    "begin_face",
    "begin_body",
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
    "axis2_face",
    "axis2_edge",
    "axis2_body",
    "axis2_sig",
    "axis2_is_face",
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
    "from",
    "turn",
    "over",
};
// The shapes of a pattern for the display, and their number, before the slow calculation
json Session::fillPreview(const json& c) {
    const auto r = result(); const int id = num(c, "feature"); json p = json::object(); const Feature* f = nullptr;
    if (id) { f = doc_.find(id); if (!f || f->type != "fill") bad("The feature is not a pattern of shapes"); p = f->p; }
    for (auto* k : {"shape", "size", "wall", "border", "length", "angle", "partial"}) if (c.contains(k)) { if (c[k].is_string() && c[k].get<std::string>().empty()) p.erase(k); else p[k] = c[k]; }
    const auto v = vars(id); TopoDS_Shape area, round; int at = 0; gp_Ax3 a;
    if (!num(c, "sketch") && (num(c, "face") || p.contains("face_sigs"))) {
        const int b = num(c, "body", num(p, "body")); int n = num(c, "face"); auto it = r->bodies.find(b); if (!f && it == r->bodies.end()) bad("The body does not exist"); const TopoDS_Shape s = f ? solidBefore(*r, id, b) : it->second.shape;
        if (!n) { std::vector<EdgeSig> e; for (auto& x : refs(p, "face_sigs")) e.push_back(sig(x)); if (!findItems(s, e, true)) bad("A face was not found. Select the faces again"); n = e.at(0).index; }
        if (!faceInfo(s, n).planar) { round = s; at = n; } else { a = fillPlane(s, n); area = subFace(s, n); }
    } else {
        const int k = num(c, "sketch", num(p, "sketch")); const Feature* q = doc_.find(k); auto at = r->planes.find(k); if (!q || !q->sketch || at == r->planes.end()) bad("The sketch does not exist"); a = at->second;
        if (c.contains("areas") && c["areas"].is_array() && !c["areas"].empty()) {
            const auto& all = areasNow(q->sketch); std::vector<AreaRef> l; for (auto& x : c["areas"]) { const int i = x.is_array() && x.size() == 2 && x[0].is_number() && x[1].is_number() ? areaAt(all, basePlane("XY"), {x[0], x[1]}) : -1; if (i < 0) bad("There is no closed area at this point"); l.push_back(all[(size_t)i].ref); }
            area = sketchFace(*q->sketch, a, l);
        } else if (k == num(p, "sketch")) area = profileOf(p, *q->sketch, a, v); else area = sketchFace(*q->sketch, a);
    }
    json out = {{"count", 0}, {"lines", json::array()}, {"error", ""}}; int n = 0; std::vector<std::vector<Vec3>> l;
    try { if (at) fillRound(round, at, fillOf(p, v), 0, true, &n, &l, false); else fillFace(area, a, fillOf(p, v), &n, &l); } catch (const KernelError& e) { out["error"] = e.text; return out; }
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
        if (x.is_object() && num(x, "datum")) { out.push_back({{"datum", num(x, "datum")}}); continue; }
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
    const auto v = vars(id); json now, out = {{"points", json::array()}, {"line", json::array()}, {"error", ""}}; const auto q = wayPoints(p, v, all, m, now, r->planes); auto three = [](Vec3 x) { return json::array({x.x, x.y, x.z}); };
    for (size_t i = 0; i < q.size(); ++i) { const json& x = p["way"][i]; out["points"].push_back({{"p", three(q[i])}, {"on", x.contains("at") ? "" : x.contains("datum") ? "datum" : x.contains("corner") ? "corner" : "center"}}); }
    try { for (auto& x : pathLine(wayLine(p, v, q))) out["line"].push_back(three(x)); } catch (const KernelError& e) { out["error"] = e.text; out["line"] = json::array(); for (auto& x : q) out["line"].push_back(three(x)); }
    return out;
}
json Session::featureCmd(const std::string& op, const json& c) {
    auto fields = [&](Feature& f) {
        if (f.type == "datum") { datumFields(f, c, op == "edit"); return; }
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
        if (f.type == "screw_post") {   // An empty text gives the usual size.
            if (!f.p.contains("screw")) f.p["screw"] = "M3"; if (text(f.p, "post_fit", "thread") == "thread") f.p.erase("post_fit"); if (!flag(f.p, "reversed")) f.p.erase("reversed");
            for (auto* k : {"post", "post_depth", "foot", "nut_angle"}) if (f.p.contains(k) && (text(f.p, k).empty() || ((k[0] == 'f' || k[0] == 'n') && text(f.p, k) == "0"))) f.p.erase(k);
        }
        if (f.type == "screws") {   // An empty text gives the usual size.
            if (!f.p.contains("screw")) f.p["screw"] = "M3"; for (auto [k, x] : {std::pair{"fit", "normal"}, {"head", "none"}, {"end", "thread"}, {"insert", "long"}}) if (text(f.p, k, x) == x) f.p.erase(k);
            for (auto* k : kExprs.at("screws")) if (f.p.contains(k) && text(f.p, k).empty()) f.p.erase(k); for (auto* k : {"reversed", "model"}) if (!flag(f.p, k)) f.p.erase(k); for (auto* k : {"body", "last"}) if (!num(f.p, k)) f.p.erase(k);
            if (text(f.p, "end") == "nut") f.p.erase("depth"); if (c.contains("body") || c.contains("last") || c.contains("sketch") || c.contains("reversed")) f.p.erase("now");
            if (flag(c, "model")) doc_.solids[std::to_string(f.id)]["frame"] = true;   // The screws are not in an export. The user can change this.
        }
        if (f.type == "grid_box") {   // An empty text gives the usual size.
            for (auto* k : kExprs.at("grid_box")) if (f.p.contains(k) && text(f.p, k).empty()) f.p.erase(k);
            if (text(f.p, "kind", "box") == "box") f.p.erase("kind"); for (auto* k : {"flat", "magnets"}) if (!flag(f.p, k)) f.p.erase(k);
        }
        if (f.type == "gear") {   // An empty text gives the default value.
            for (auto* k : {"pressure", "backlash", "bore", "rim", "angle", "helix", "bevel", "shaft", "around"}) if (f.p.contains(k) && text(f.p, k).empty()) f.p.erase(k);
            if (num(f.p, "mate")) { for (auto* k : {"module", "pressure", "angle", "helix", "herringbone", "bevel", "shaft", "plane", "at", "down"}) { if (c.contains(k)) bad("This gear gets its module, its pressure angle, the slant of its teeth and its position from the first gear"); f.p.erase(k); } if (text(f.p, "height").empty()) f.p.erase("height"); }
        }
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
        for (auto* k : {"sketch", "path", "sketch2", "source", "body", "body2", "plane_sketch", "split", "mate", "to_datum", "to_datum2", "axis_datum", "axis2_datum", "last"}) if (f.p.contains(k)) f.p[k] = num(f.p, k);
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
        if (c.contains("length") || flag(c, "through") || num(c, "to_face") || num(c, "to_datum") || !flag(f.p, "to_next")) f.p.erase("to_next"); else if (flag(c, "to_next")) for (auto* k : {"length", "through", "symmetric", "to_sig", "to_body", "to_datum"}) f.p.erase(k);
        for (auto* k : {"begin", "begin_sig", "begin_datum"}) {   // The start of the shape: a distance, a face or a construction plane. A shape with two directions starts at the sketch.
            const bool face = k[5] == '_' && k[6] == 's'; if (!c.contains(face ? "begin_face" : k)) continue;
            if (face ? num(c, "begin_face") != 0 : k[5] == '_' ? num(c, k) != 0 : !text(c, k).empty()) { for (auto* q : {"begin", "begin_sig", "begin_body", "begin_datum"}) if (std::string(q) != k) f.p.erase(q); for (auto* q : {"symmetric", "length2", "through2", "to_sig2", "to_body2", "to_datum2", "gap2"}) f.p.erase(q); }
            else for (auto* q : {"begin", "begin_sig", "begin_body", "begin_datum"}) f.p.erase(q);   // An empty text or 0: the start is at the sketch again.
        }
        if (flag(c, "symmetric") || (c.contains("length2") && !text(c, "length2").empty()) || flag(c, "through2") || num(c, "to_face2") || num(c, "to_datum2")) for (auto* q : {"begin", "begin_sig", "begin_body", "begin_datum"}) f.p.erase(q);
        if (const int i = num(c, "begin_face")) {
            auto r = result(); int b = num(c, "begin_body"); if (!b && !r->bodies.empty()) b = lastSolid(doc_, r->bodies); auto it = r->bodies.find(b); if (it == r->bodies.end()) bad("The body does not exist");
            if (!faceInfo(it->second.shape, i).planar) bad("Select a flat face"); EdgeSig q = faceSig(it->second.shape, i); if (op == "edit") q.count = 0; f.p["begin_sig"] = sig(q); f.p["begin_body"] = b; if (f.p.contains("now")) f.p["now"].erase("begin_sig");
        }
        if (num(c, "to_datum")) for (auto* k : {"length", "through", "symmetric", "reversed", "to_sig", "to_body"}) f.p.erase(k); else if (num(c, "to_face") || c.contains("length") || flag(c, "through")) f.p.erase("to_datum");
        if (num(c, "to_datum2")) for (auto* k : {"length2", "through2", "symmetric", "to_sig2", "to_body2"}) f.p.erase(k); else if (num(c, "to_face2") || c.contains("length2") || flag(c, "through2") || flag(c, "symmetric")) f.p.erase("to_datum2");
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
            auto r = result(); int b = num(c, on); if (!b && !r->bodies.empty()) b = lastSolid(doc_, r->bodies);
            auto it = r->bodies.find(b); if (it == r->bodies.end()) bad("The body does not exist");
            EdgeSig q = faceSig(it->second.shape, i); if (op == "edit") q.count = 0;   // This body already contains the feature. The numbers of the faces can be different.
            if (!second) for (auto* k : {"length", "through", "symmetric", "reversed"}) if (k[0] != 'r' || !flag(c, k)) f.p.erase(k);
            if (!faceInfo(it->second.shape, i).planar) f.p["to_round"] = true;   // An old app cannot calculate this end.
            f.p[face] = sig(q); f.p[on] = b; if (f.p.contains("now")) f.p["now"].erase(face);
        }
        if (!f.p.contains("to_sig") && !f.p.contains("to_datum") && !f.p.contains("to_next")) f.p.erase("gap"); if (!f.p.contains("to_sig2") && !f.p.contains("to_datum2")) f.p.erase("gap2");
        if (!f.p.contains("to_sig") && !f.p.contains("to_sig2")) f.p.erase("to_round");
        // The solid that a pattern reads: at a change, the solid before the pattern.
        auto from = [&](const char* k, int& b) -> TopoDS_Shape {
            auto r = result(); b = num(c, k); if (!b) b = num(f.p, "body"); if (!b && !r->bodies.empty()) b = lastSolid(doc_, r->bodies);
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
            static const std::pair<const char*, const char*> clip[] = {{"clip_width", "8"}, {"clip_thickness", "1.5"}, {"clip_hook", "0.6"}};
            if (f.p.contains("places") && (f.p["places"] == "auto" || (c.contains("kind") && !c.contains("places")))) drop({"places"});   // A clip is at a wall, and a screw is at a corner.
            if (kind == "clips") { for (auto [k, d] : clip) if (!f.p.contains(k) || text(f.p, k).empty()) f.p[k] = d; if (f.p.contains("clip_length") && text(f.p, "clip_length").empty()) f.p.erase("clip_length"); if (!flag(f.p, "clip_hidden")) f.p.erase("clip_hidden"); }
            else drop({"clip_width", "clip_length", "clip_thickness", "clip_hook", "clip_hidden", "bend"});
            if (kind != "screws") { drop({"screw", "post_fit", "head", "post", "post_depth"}); if (kind != "clips") drop({"places"}); }
            else { if (!f.p.contains("screw")) f.p["screw"] = "M3"; for (auto* k : {"post", "post_depth"}) if (f.p.contains(k) && text(f.p, k).empty()) f.p.erase(k); if (text(f.p, "post_fit", "thread") == "thread") f.p.erase("post_fit"); if (text(f.p, "head", "none") == "none") f.p.erase("head"); }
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
        if (c.contains("axis")) drop({"axis_sig", "axis_body", "axis_is_face", "axis_datum"}); if (num(c, "axis_datum")) drop({"axis", "axis_sig", "axis_body", "axis_is_face"});
        if (c.contains("axis2")) drop({"axis2_sig", "axis2_body", "axis2_is_face", "axis2_datum"}); if (num(c, "axis2_datum")) drop({"axis2", "axis2_sig", "axis2_body", "axis2_is_face"});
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
        for (const std::string k : {"axis", "axis2"}) if (num(c, (k + "_face").c_str()) || num(c, (k + "_edge").c_str())) {
            if (f.type != "linear" && (f.type != "polar" || k == "axis2")) bad("Only a round pattern or a line pattern can use an edge or a face as its axis");
            const bool face = num(c, (k + "_face").c_str()) != 0; const int i = num(c, (k + (face ? "_face" : "_edge")).c_str()); int b; const TopoDS_Shape q = from((k + "_body").c_str(), b);
            gp_Ax1 line; if (!axisOf(q, face ? Item{i, 0} : Item{0, i}, line)) bad("Select a straight edge, a round edge or a round face");
            drop({k.c_str(), (k + "_sig").c_str(), (k + "_datum").c_str()}); f.p[k + "_sig"] = sig(itemSigs(q, {i}, face)[0]); f.p[k + "_is_face"] = face; f.p[k + "_body"] = b;
        }
        if (f.type == "linear") {   // An empty "count2" removes the second direction.
            if (f.p.contains("count2") && text(f.p, "count2").empty()) f.p.erase("count2");
            if (!f.p.contains("count2")) drop({"count2", "step2", "both2", "axis2", "axis2_sig", "axis2_body", "axis2_is_face", "axis2_datum"}); else if (!f.p.contains("step2") || text(f.p, "step2").empty()) f.p["step2"] = f.p.value("step", json("10"));
            if (text(f.p, "axis2").empty()) f.p.erase("axis2");   // Then the second direction is at a right angle.
            for (auto* k : {"full", "both", "both2"}) if (!flag(f.p, k)) f.p.erase(k);
        }
        if (c.contains("skip")) {   // The numbers of the copies that the user leaves out
            if (f.type != "linear" && f.type != "polar" && f.type != "path_pattern") bad("Only a line, round or path pattern can leave out copies");
            std::set<std::pair<int, int>> l; if (!c["skip"].is_array() || c["skip"].size() > 500) bad("Select the copies to leave out");
            for (auto& q : c["skip"]) { if (!q.is_array() || q.size() != 2 || !q[0].is_number() || !q[1].is_number()) bad("Select the copies to leave out"); l.emplace(q[0].get<int>(), q[1].get<int>()); }
            f.p.erase("skip"); if (!l.empty()) f.p["skip"] = l;
        }
        if (c.contains("faces") && (f.type == "shell" || f.type == "draft" || f.type == "thread" || f.type == "remove_faces" || f.type == "move_faces" || f.type == "fill" || f.type == "wrap")) {
            auto r = result(); int b = num(f.p, "body"); if (!b && !r->bodies.empty()) b = lastSolid(doc_, r->bodies);
            auto it = r->bodies.find(b); if (op != "edit" && it == r->bodies.end()) bad("The body does not exist");
            const TopoDS_Shape& on = op == "edit" ? solidBefore(*r, f.id, b) : it->second.shape; json e = json::array(); for (auto& q : itemSigs(on, ints(c, "faces"), true)) e.push_back(sig(q));
            if (e.empty()) bad("Select one face or more"); if (f.type == "fill") if (const std::string k = e.size() > 1 ? "" : faceInfo(on, ints(c, "faces")[0]).kind; k != "plane" && k != "cylinder" && k != "cone") bad("Select one flat face, cylinder, round hole or cone"); if (f.type == "wrap") if (const std::string k = e.size() > 1 ? "" : faceInfo(on, ints(c, "faces")[0]).kind; k != "cylinder" && k != "cone") bad("Select one cylinder, round hole or cone"); f.p["face_sigs"] = e; f.p["body"] = b; f.p.erase("faces"); if (f.p.contains("now")) f.p["now"].erase("face_sigs");
        }
        if (f.type == "fill") {
            f.p.erase("op"); for (auto* k : {"through", "partial", "reversed"}) if (f.p.contains(k) && !flag(f.p, k)) f.p.erase(k);
            for (auto* k : {"length", "angle", "border"}) if (f.p.contains(k) && text(f.p, k).empty()) f.p.erase(k);
            if (c.contains("depth")) f.p.erase("through"); else if (flag(c, "through")) f.p.erase("depth");
            if (c.contains("faces")) { drop({"sketch", "areas", "auto_body", "reversed"}); } else if (num(c, "sketch")) { drop({"face_sigs", "body"}); f.p["auto_body"] = true; if (num(c, "body")) { f.p["body"] = num(c, "body"); f.p.erase("auto_body"); } }
        }
        if (const Feature* k = f.type == "wrap" && !f.p.contains("face_sigs") ? doc_.find(num(f.p, "sketch")) : nullptr; k && flag(k->p, "round")) {   // The face that the sketch touches
            auto r = result(); const int b = num(k->p, "face_body"); json now; auto it = r->bodies.find(b); if (it == r->bodies.end()) bad("The body does not exist");
            const int i = faceOf(it->second.shape, k->p, "face_sig", now, b, r->shown ? r->moves[r->shown - 1] : Moves()); if (!i) bad("The round face was not found. Select the face again");
            f.p["face_sigs"] = json::array({sig(faceSig(it->second.shape, i))}); f.p["body"] = b;
        }
        if (f.type == "wrap") { f.p.erase("auto_body"); if (text(f.p, "op", "add") == "add") f.p.erase("op"); }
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
            if (!num(f.p, "body")) { auto r = result(); if (r->bodies.empty()) bad("There is no solid"); f.p["body"] = lastSolid(doc_, r->bodies); }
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
        if (c.contains("edges") && (f.type == "fillet" || f.type == "chamfer" || f.type == "hinge")) {
            auto r = result(); int b = num(f.p, "body"); if (!b && !r->bodies.empty()) b = lastSolid(doc_, r->bodies);
            auto it = r->bodies.find(b); if (op != "edit" && it == r->bodies.end()) bad("The body does not exist");
            json e = json::array(); for (auto& q : itemSigs(op == "edit" ? solidBefore(*r, f.id, b) : it->second.shape, ints(c, "edges"), false)) e.push_back(sig(q));
            if (e.empty()) bad("Select one edge or more"); f.p["edge_sigs"] = e; f.p["body"] = b; if (f.p.contains("now")) for (auto* k : {"edge_sigs", "sides"}) f.p["now"].erase(k);
            if (f.type == "hinge") {   // The core finds the second solid.
                if (e.size() > 1) bad("Select one straight edge"); std::map<int, TopoDS_Shape> all; for (auto& [id, x] : r->bodies) if (id != b) all[id] = op == "edit" ? solidBefore(*r, f.id, id) : x.shape;
                if (const int mate = hingeMate(op == "edit" ? solidBefore(*r, f.id, b) : it->second.shape, e[0].at("i"), all)) f.p["body2"] = mate; else bad("Select an edge where the two solids touch");
            }
        }
        if (f.type == "hinge") { for (auto [k, d] : {std::pair{"diameter", "6"}, {"clearance", "0.3"}}) if (!f.p.contains(k) || text(f.p, k).empty()) f.p[k] = d; for (auto* k : {"border", "count"}) if (f.p.contains(k) && text(f.p, k).empty()) f.p.erase(k); if (!flag(f.p, "touch")) f.p.erase("touch"); }
        if (f.type == "fillet") f.p.erase("angle");
        if (f.type == "fillet" || f.type == "chamfer") {   // One size, two sizes, or a size and an angle. An empty text removes a value.
            for (auto* k : {"radius2", "angle"}) if (f.p.contains(k) && text(f.p, k).empty()) f.p.erase(k);
            if (f.p.contains("radius2") && f.p.contains("angle")) f.p.erase(c.contains("angle") ? "radius2" : "angle");
            if (!f.p.contains("radius2") && !f.p.contains("angle")) { f.p.erase("flip"); if (f.p.contains("now")) f.p["now"].erase("sides"); } else if (!flag(f.p, "flip")) f.p.erase("flip");
        }
    };
    if (op == "add") {
        Feature f; f.type = text(c, "type"); if (!kNames.count(f.type) || f.type == "sketch" || f.type == "import") bad("Unknown feature: " + f.type);
        f.id = doc_.nextId++; int n = 1; for (auto& x : doc_.features) n += x.type == f.type; f.name = kNames.at(f.type) + " " + std::to_string(n); if (f.type == "datum") f.name = datumName(doc_, c);
        fields(f); if ((f.type == "fillet" || f.type == "chamfer" || f.type == "hinge") && !f.p.contains("edge_sigs")) bad("Select one edge or more");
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
        const std::set<int> gone = withUsers(doc_, f->id, false); std::string users;
        for (auto& q : doc_.features) if (gone.count(q.id) && q.id != f->id) users += (users.empty() ? "" : ", ") + q.name;
        if (gone.size() > 1 && !flag(c, "with_dependents")) bad("These features use it: " + users);
        dropFeatures(gone); return json::object();
    }
    bad("Unknown command: feature." + op);
}
}
