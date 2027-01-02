// SPDX-License-Identifier: LGPL-2.1-or-later
// The commands "sketch.*".
#include "session_util.h"
#include "datum.h"
#include "edge_dims.h"
#include "along.h"
#include "sketch_touch.h"
#include "measures.h"
namespace vrcad {
// ---------------------------------------------------------------- Evaluator
// Constraints that hold all of a curve
void fixGeo(Sketch& s, const Geometry& g) {
    auto radius = [&] { char b[40]; std::snprintf(b, sizeof b, "%.12g", g.v[2]); s.addConstraint(Con::Radius, {g.id, Edge}, {}, {}, b); };
    if (g.type == Geo::Circle) { s.addConstraint(Con::Lock, {g.id, Center}); radius(); }
    else if (g.type == Geo::Spline) for (size_t i = 0; i < g.pts.size(); ++i) s.addConstraint(Con::Lock, {g.id, Knot + (int)i});
    else if (g.type == Geo::Arc) { s.addConstraint(Con::Lock, {g.id, Start}); s.addConstraint(Con::Lock, {g.id, End}); radius(); }
    else { s.addConstraint(Con::Lock, {g.id, Start}); if (g.type == Geo::Line) s.addConstraint(Con::Lock, {g.id, End}); }
}
Sketch freeCopy(const Sketch& s) {
    Sketch n = s; n.faces.clear(); for (auto& k : n.cons) k.name.clear();
    for (auto& o : s.geos) if (o.extBody) {
        Geometry& g = *n.geo(o.id); g.extBody = 0; g.ext = {}; g.corner = {}; if (g.cut) g.pts.clear(); g.cut = 0;
        n.cons.erase(std::remove_if(n.cons.begin(), n.cons.end(), [&](const Constraint& k) { return k.a.geo == g.id && !k.b.geo && !k.reference && (k.type == Con::Lock || k.type == Con::Radius); }), n.cons.end());
        fixGeo(n, Geometry(g));
    }
    return n;
}
constexpr int kSolidId = 1 << 30;   // The id of the first edge in solidEdges()
const Session::SolidEdges& Session::solidEdges(bool all) {
    auto r = result(); SolidEdges& e = solidEdges_;   // Do not wait: the snap operates for each picture on the display.
    auto clear = [&] { const int n = e.version + 1; e = {}; e.version = n; e.sketch = active_; e.all = all; };
    auto at = std::find_if(r->steps.begin(), r->steps.end(), [&](auto& k) { return k.first == active_; });
    if (at == r->steps.end() || !r->planes.count(active_)) { if (e.sketch != active_ || e.all != all) clear(); return e; }
    const gp_Ax3& p = r->planes.at(active_);
    std::map<int, TopoDS_Shape> shown; for (auto& [id, s] : at->second) if (!doc_.solids.value(std::to_string(id), json::object()).value("hidden", false)) shown[id] = s;
    std::vector<std::pair<int, Geometry>> built;   // The visible construction objects before the sketch
    for (auto& f : doc_.features) { if (f.id == active_) break; if (f.type == "datum" && !f.suppressed && !flag(f.p, "hidden")) if (auto g = guideOf(f.id)) built.push_back({f.id, *g}); }
    auto same = [&] {
        if (built.size() != e.built.size() || !std::equal(built.begin(), built.end(), e.built.begin(), [](auto& a, auto& b) { return a.first == b.first && a.second.type == b.second.type && std::equal(a.second.v, a.second.v + 4, b.second.v, [](double x, double y) { return std::fabs(x - y) < 1e-9; }); })) return false;
        if (e.sketch != active_ || e.all != all || e.bodies.size() != shown.size() || e.plane.Location().Distance(p.Location()) > 1e-9 || !e.plane.Direction().IsEqual(p.Direction(), 1e-12) || !e.plane.XDirection().IsEqual(p.XDirection(), 1e-12)) return false;
        for (auto& [id, s] : shown) if (auto it = e.bodies.find(id); it == e.bodies.end() || !it->second.IsSame(s)) return false;
        return true;
    };
    if (same()) return e;
    clear(); e.plane = p; e.bodies = std::move(shown);
    for (bool on : {true, false}) {   // If no edge is on the plane, use all edges.
        if (on && all) continue;
        for (auto& [id, s] : e.bodies) for (auto& [n, g] : projectEdges(s, p, on)) { g.id = kSolidId + (int)e.geos.size(); e.geos.push_back(std::move(g)); e.source.push_back({id, n}); }
        if (!e.geos.empty()) break;
    }
    for (auto& [id, k] : built) { Geometry g = k; g.id = kSolidId + (int)e.geos.size(); e.geos.push_back(g); e.source.push_back({id, 0}); }
    e.built = std::move(built); return e;
}
std::optional<Geometry> Session::guideOf(int id) {
    auto r = result(); auto a = r->planes.find(id), on = r->planes.find(active_); const Feature* f = doc_.find(id); if (!f || a == r->planes.end() || on == r->planes.end()) return {};
    auto s = r->datums.find(id); return datumGuide(f->p, a->second, s == r->datums.end() ? 0 : s->second.size, on->second);
}
const std::vector<Area>& Session::areasNow(const std::shared_ptr<const Sketch>& s) {   // The interface asks for the areas, then makes a feature from them. Thus calculate them one time.
    if (areas_.first != s) { areas_.second = sketchAreas(*s, basePlane("XY")); areas_.first = s; }
    return areas_.second;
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
        const bool all = flag(c, "all"); const SolidEdges* solid = all || flag(c, "solid") ? &solidEdges(all) : nullptr;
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
            if (n >= 0 && !solid->source[n].second && solid->geos[n].type == Geo::Line && (x.ref.pos != Edge || x.kind == SnapMid)) continue;   // The ends and the middle of a construction line have no function.
            json r = jr(x.ref); r["kind"] = x.kind; if (x.geo2 && m < 0) r["geo2"] = x.geo2;
            if (n >= 0) { r["geo"] = 0; r["body"] = solid->source[n].first; r["edge"] = solid->source[n].second; }
            if (m >= 0) { r["body2"] = solid->source[m].first; r["edge2"] = solid->source[m].second; }
            h.push_back({{"kind", x.kind}, {"point", jp(x.p)}, {"ref", r}});
            if (n >= 0) { json l = json::array(); for (V2 q : solid->geos[n].polyline()) l.push_back(jp(q)); h.back()["line"] = std::move(l); }
        }
        return {{"hits", h}};
    }
    if (op == "model") return modelLines(c);
    if (op == "extension") {   // What sketch.extend adds, for the display
        const auto e = f->sketch->extension(num(c, "geo"), pt(c.at("point"))); if (!e.found) return {{"line", json::array()}};
        json l = json::array(); for (V2 q : e.part.polyline()) l.push_back(jp(q));
        return {{"line", l}, {"pos", e.pos}, {"other", e.other}};
    }
    if (op == "middle") {   // Where the shapes are, and where the middle of the face below them is. Without a face, it is the origin.
        V2 from, to; if (!shapesMiddle(*f->sketch, ints(c, "ids"), from)) bad("Select curves");
        auto r = result(); auto step = std::find_if(r->steps.begin(), r->steps.end(), [&](auto& k) { return k.first == active_; }); double d = 1e300; bool face = false;
        if (step != r->steps.end() && r->planes.count(active_)) for (auto& [id, body] : step->second) face |= faceMiddle(body, r->planes.at(active_), from, to, d);
        return {{"from", {from.x, from.y}}, {"to", {to.x, to.y}}, {"face", face}};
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
    // The old constraints that do not agree with the new one. The interface shows them.
    auto against = [&](const SolveResult& r) { std::vector<int> l; for (int i : r.conflicting) if (std::any_of(old->cons.begin(), old->cons.end(), [&](auto& k) { return k.id == i; })) l.push_back(i); return l; };
    auto refuse = [&](const SolveResult& r) { against_ = against(r); bad(r.error); };
    // A projected edge must not move.
    auto lock = [&](const Geometry& g) { fixGeo(s, g); };
    // Gives the guide line for an edge of a solid. It makes the copy if the sketch does not have it. 0: the edge does not exist.
    auto copyOf = [&](int body, int edge) {
        if (isDatum(doc_, body)) {
            for (auto& f : doc_.features) { if (f.id == active_) return 0; if (f.id == body) break; }
            for (auto& g : s.geos) if (g.extBody == body && !g.cut) return g.id;
            auto k = guideOf(body); if (!k) return 0;
            k->id = s.nextId++; k->construction = true; k->extBody = body; s.geos.push_back(*k); lock(*k); now.reset(); return k->id;
        }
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
    else if (op == "split") { int made = 0; s.releaseAlong(num(c, "geo")); if (const std::string e = s.split(num(c, "geo"), pt(c.at("point")), made); !e.empty()) bad(e); out["ids"] = {num(c, "geo"), made}; }
    else if (op == "trim") { s.releaseAlong(num(c, "geo")); if (!s.trim(num(c, "geo"), pt(c.at("point")), &wish)) bad("Trim cannot use this curve"); }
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
    else if (op == "scale") {   // "factor", or the new distance from the center to the point "from"
        const V2 o = pt(c.at("center")); double f;
        if (c.contains("from")) { const V2 p = pt(c["from"]); const double d = std::hypot(p.x - o.x, p.y - o.y); if (d < 1e-6) bad("The points are too near or on one line"); f = value(c, "distance", v) / d; } else f = value(c, "factor", v);
        if (!(f > 0)) bad("The sizes must be more than zero");
        if (!s.scale(c.contains("ids") ? ints(c, "ids") : std::vector<int>{}, o, f)) bad("Select curves that can move");
    }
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
        if (c.contains("face")) {   // All edges of the face. From the side, two edges can be one line, and an edge can be a point.
            std::vector<Geometry> lines;
            for (int shown : faceEdges(shape, num(c, "face"))) {
                const int e = below(shown); Geometry g = projectEdge(old->second, e, r->planes.at(active_));
                if (g.type == Geo::Point || std::any_of(lines.begin(), lines.end(), [&](auto& k) { return farFrom(g, k) < 1e-5; })) continue;
                lines.push_back(g); auto have = std::find_if(s.geos.begin(), s.geos.end(), [&](auto& k) { return k.extBody == it->first && !k.isCorner() && !k.isSection() && !k.cut && findEdge(old->second, k.ext) == e; });
                if (have != s.geos.end()) { made.push_back(have->id); continue; }   // The sketch already has this line.
                g.id = s.nextId++; g.construction = !flag(c, "solid"); g.extBody = it->first; g.ext = edgeSig(old->second, e); s.geos.push_back(g); made.push_back(g.id); lock(g);
            }
            const EdgeSig k = faceSig(shape, num(c, "face")); const int n = hadItem(old->second, shape, {num(c, "face"), 0}) ? findFace(old->second, k) : 0;
            if (FaceCopy all{it->first, {}, made}; n && faceLines(old->second, n, r->planes.at(active_)).size() == made.size()) {   // The sketch follows the face.
                all.face = faceSig(old->second, n); s.faces.erase(std::remove_if(s.faces.begin(), s.faces.end(), [&](auto& q) { return q.ids == made || !faceCopyOk(s, q); }), s.faces.end());
                if (faceCopyOk(s, all)) s.faces.push_back(all);
            }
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
    else if (op == "use") {   // An element of sketch.model becomes a guide line or a guide point that follows the solid.
        const int id = copyOf(num(c, "body"), num(c, "edge")), pos = num(c, "pos"); if (!id) bad("The solid changed. Select the line again");
        Ref r{id, pos}; const Geometry g = *s.geo(id);
        if (pos && g.type == Geo::Point) r.pos = Start;
        else if (pos == Center && g.type == Geo::Line) {   // The middle of a line is a point that the constraint holds.
            r = {0, Start};
            for (auto& k : s.cons) if (k.type == Con::Symmetric && k.a.geo == id && k.b.geo == id) if (const Geometry* q = s.geo(k.c.geo); q && q->type == Geo::Point) r.geo = q->id;
            if (!r.geo) { r.geo = s.addPoint(g.at(Center)); s.geo(r.geo)->construction = true; s.addConstraint(Con::Symmetric, {id, Start}, {id, End}, r); }
        }
        else if (pos && (pos == Center ? g.type != Geo::Circle && g.type != Geo::Arc : (pos != Start && pos != End) || g.type == Geo::Circle)) bad("Select a line or a point of the solid");
        out["ref"] = {{"geo", r.geo}, {"pos", r.pos}};
    }
    else if (op == "constrain") {
        Con t = conFrom(text(c, "type")); std::string e = text(c, "expr");
        const bool dim = isDimension(t), reference = dim && flag(c, "reference"); if (reference) e.clear(); else if (dim && e.empty()) bad("Give a value for the dimension");
        if (t == Con::Distance && num(c.value("a", json::object()), "pos") == Edge && num(c.value("b", json::object()), "pos") == Edge)
            if (const Geometry *g = s.geo(ref(c, "a").geo), *h = s.geo(ref(c, "b").geo); g && h && g->type != Geo::Line && h->type != Geo::Line && g->type != Geo::Point && h->type != Geo::Point
                && std::hypot(g->v[0] - h->v[0], g->v[1] - h->v[1]) > 1e-6) bad("This constraint cannot use the selected geometry");
        Ref ra = ref(c, "a"), rb = ref(c, "b");
        if (t >= Con::Gap && dim) { auto line = [&](Ref r) { const Geometry* g = s.geo(r.geo); return r.pos == Edge && (r.geo < 0 || (g && g->type == Geo::Line)); }; auto single = [&](Ref r) { const Geometry* g = s.geo(r.geo); return r.pos != Edge || (g && g->type == Geo::Point); }; if (rb.geo && (line(ra) || (single(rb) && !line(rb)))) std::swap(ra, rb); }   // The line or the circle is the second one.
        if (ra.geo && ra.geo == rb.geo && ra.pos == rb.pos) bad("This constraint cannot use the selected geometry");   // The same element two times
        if (t == Con::Tangent && ra.pos == Edge && rb.pos == Edge) {   // Two curves with a common end: the end is where they touch.
            const Geometry *g = s.geo(ra.geo), *h = s.geo(rb.geo);
            const bool any = g && h && g->id != h->id && g->type != Geo::Ellipse && h->type != Geo::Ellipse && g->type != Geo::Circle && h->type != Geo::Circle && s.commonEnd(g->id, h->id, ra, rb);
            if (!any && g && h && (g->type == Geo::Spline || h->type == Geo::Spline)) bad("A spline can only be tangent at its end. Connect the two ends first, or select the end point");
        }
        int id = s.addConstraint(t, ra, rb, ref(c, "c"), dim ? e : ""); s.cons.back().reference = reference; SolveResult r = s.solve(v);
        if (!reference && (!r.ok || r.redundant.size() > oldRedundant)) {   // A size that the app made goes away.
            Sketch q = *old; if (const auto gone = q.dropWeak({s.cons.back()}, v); !gone.empty()) { const int n = q.addConstraint(t, ra, rb, ref(c, "c"), dim ? e : ""); if (const SolveResult z = q.solve(v); z.ok && z.redundant.size() <= oldRedundant) { s = q; id = n; r = z; out["removed"] = gone; } }
        }
        if (const bool known = r.ok ? r.redundant.size() > oldRedundant : !r.conflicting.empty(); known && dim && flag(c, "or_reference")) {   // The sketch controls this size already.
            if (const auto l = against(r); !l.empty()) out["with"] = l;
            s = *old; id = s.addConstraint(t, ra, rb, ref(c, "c")); s.cons.back().reference = true; r = s.solve(v); out["reference"] = true;
        }
        if (!r.ok) refuse(r);
        if (r.redundant.size() > oldRedundant) bad("The sketch already has this constraint");
        now = r;
        out["constraint"] = id;
    } else if (op == "complete") {
        std::set<int> ids; if (c.contains("ids")) for (auto& i : c["ids"]) ids.insert(i.get<int>());
        struct Limit { Limit() { Sketch::mostEquations = 2000; } ~Limit() { Sketch::mostEquations = 0; } } limit;
        const auto q = s.complete(v, ids, c.value("constraints", true), c.value("sizes", true)); if (!q.result.ok) refuse(q.result);
        if (q.constraints.empty() && q.sizes.empty()) bad(q.result.dof ? "The app finds no more constraints or sizes" : "The sketch is complete");
        out["constraints"] = q.constraints; out["sizes"] = q.sizes; out["dof"] = q.result.dof; now = q.result;
    } else if (op == "set_value") {
        int id = num(c, "constraint"); auto it = std::find_if(s.cons.begin(), s.cons.end(), [&](auto& k) { return k.id == id; });
        if (it == s.cons.end() || it->expr.empty()) bad("Select a dimension");
        it->expr = text(c, "expr"); it->weak = false; if (it->expr.empty()) bad("Give a value for the dimension");
    } else if (op == "touch" || op == "touching") {   // "touching" only gives the solutions.
        const std::string kind = text(c, "kind", "circle"); const auto curves = ints(c, "curves"); std::vector<V2> near; for (auto& q : c.at("points")) near.push_back(pt(q));
        if (kind != "line" && kind != "circle" && kind != "arc") bad("Unknown kind: " + kind);
        const auto all = touching(s, kind, curves, near, text(c, "radius").empty() ? 0 : value(c, "radius", v)); if (all.empty()) bad(kind == "line" ? "No line touches these curves" : curves.size() == 2 ? "No circle with this radius touches these curves" : "No circle touches these curves");
        if (op == "touching") { json l = json::array(); for (auto& t : all) { json line = json::array(), at = json::array(); for (V2 q : shapeOf(t, kind).polyline()) line.push_back(jp(q)); for (V2 q : t.at) at.push_back(jp(q)); l.push_back({{"line", line}, {"at", at}, {"radius", t.r}}); } out["solutions"] = l; return out; }
        const int i = num(c, "pick"); if (i < 0 || i >= (int)all.size()) bad("This solution does not exist");
        out["ids"] = {addTouch(s, all[(size_t)i], kind, curves, text(c, "radius"))};
    } else if (op == "middle_line" || op == "cross_line" || op == "divide" || op == "show") {   // "show" only gives the new geometry.
        const bool show = op == "show"; const std::string kind = show ? text(c, "op") : op; json lines = json::array(), points = json::array();
        if (kind == "middle_line") {
            const auto l = ints(c, "curves"); if (l.size() != 2) bad("Select two lines"); const auto all = middleLines(s, l[0], l[1]); if (all.empty()) bad("Select two lines that are not on one line");
            const int i = num(c, "pick"); if (i < 0 || i >= (int)all.size()) bad("This solution does not exist"); for (auto& q : all) lines.push_back({jp(q.a), jp(q.b)}); if (!show) out["ids"] = {addMiddleLine(s, l[0], l[1], all[(size_t)i])};
        } else if (kind == "cross_line") {
            const int geo = num(c, "geo"); Ref from; if (c.contains("ref") && c["ref"].is_object()) from = {num(c["ref"], "geo"), num(c["ref"], "pos")}; V2 a = from.geo > 0 && s.geo(from.geo) ? s.geo(from.geo)->at(from.pos) : from.geo < 0 ? V2{0, 0} : pt(c.at("from")), b, d;
            if (!crossPoint(s, a, geo, c.contains("near") ? pt(c["near"]) : a, b, d)) bad("No line from this point is perpendicular to the curve");
            if (flag(c, "on")) { a = b; if (!crossPoint(s, a, geo, a, b, d)) bad("No line from this point is perpendicular to the curve"); a = b; }   // The place on the curve is the start.
            const bool on = std::hypot(a.x - b.x, a.y - b.y) < 1e-6; if (on) { const V2 to = pt(c.at("to")); const double t = (to.x - a.x) * d.x + (to.y - a.y) * d.y; b = {a.x + t * d.x, a.y + t * d.y}; if (std::fabs(t) < 1e-3) { if (!show) bad("The line has no length"); b = a; } }
            lines.push_back({jp(a), jp(b)}); out["on"] = on; if (!show) out["ids"] = {addCrossLine(s, geo, from, a, b, on, wish)};
        } else if (kind == "divide") {
            const int geo = num(c, "geo"), n = (int)std::lround(value(c, "count", v)); const Geometry* g = s.geo(geo); if (!g || g->type == Geo::Point) bad("Select a line or a curve"); if (n < 1 || n > 100) bad("Use 1 to 100 points");
            for (V2 q : along(*g, dividing(*g, n, flag(c, "ends")))) points.push_back(jp(q)); if (points.size() != (size_t)n) bad("Select a line or a curve"); if (!show) out["ids"] = addDivision(s, geo, n, flag(c, "ends"), wish);
        } else bad("Unknown command: sketch." + kind);
        if (show) { out["lines"] = lines; out["points"] = points; return out; }
    } else if (op == "constrain_all") {
        std::vector<Ref> refs; for (auto& r : c.at("refs")) refs.push_back({num(r, "geo"), num(r, "pos")});
        const auto all = s.forAll(text(c, "type"), refs); if (all.empty()) bad("This constraint cannot use the selected geometry");
        Sketch q = s; std::erase_if(q.cons, [](auto& k) { return k.weak; }); auto good = q.independentOf(all, v, 1e-6); if (good.empty()) bad("The sketch already has this constraint");
        q = s; if (const auto gone = q.dropWeak(good, v); !gone.empty()) { s = q; out["removed"] = gone; }
        const int first = s.nextId; const SolveResult r = s.addWishes(good, v); if (!r.ok) refuse(r);
        json made = json::array(); for (auto& k : s.cons) if (k.id >= first) made.push_back(k.id); if (made.empty()) bad("This constraint does not agree with the other constraints");
        out["constraints"] = made; out["left"] = (int)good.size() - (int)made.size(); now = r;
    } else if (op == "free") {   // The sizes that hold these elements become references during a pull.
        std::vector<Ref> refs; for (auto& r : c.at("refs")) refs.push_back({num(r, "geo"), num(r, "pos")});
        const auto ids = s.holds(refs, v, flag(c, "formulas"), flag(c, "only_weak")); out["constraints"] = ids; if (ids.empty()) return out;
        for (auto& k : s.cons) if (std::count(ids.begin(), ids.end(), k.id)) { k.reference = true; k.expr.clear(); }
    } else if (op == "hold") {
        std::set<int> ids; for (auto& i : c.at("constraints")) ids.insert(i.get<int>());
        const SolveResult r = s.holdAgain(ids, v, c.value("step", 0.0)); if (!r.ok) refuse(r); now = r;
    } else if (op == "set_values") {   // All new values in one solve. "factor" changes the full sketch first.
        if (c.contains("factor")) { const double k = value(c, "factor", v); if (!(k > 0)) bad("The sizes must be more than zero"); if (!s.scale({}, {0, 0}, k)) bad("Select curves that can move"); }
        for (auto& x : c.at("values")) {
            const int id = num(x, "constraint"); auto it = std::find_if(s.cons.begin(), s.cons.end(), [&](auto& k) { return k.id == id; });
            if (it == s.cons.end() || it->expr.empty()) bad("Select a dimension");
            it->expr = text(x, "expr"); it->weak = false; if (it->expr.empty()) bad("Give a value for the dimension");
        }
    } else if (op == "reference") {   // Only shows the size, or controls it again.
        int id = num(c, "constraint"); auto it = std::find_if(s.cons.begin(), s.cons.end(), [&](auto& k) { return k.id == id; });
        if (it == s.cons.end() || (it->expr.empty() && !it->reference)) bad("Select a dimension");
        if (const bool on = flag(c, "on"); on != it->reference) {
            it->reference = on; it->weak = false; it->expr.clear(); if (!on) { it->name.clear(); it->expr = s.control(*it); }
            SolveResult r = s.solve(v); if (!r.ok) refuse(r); if (!on && r.redundant.size() > oldRedundant) bad("The sketch already has this constraint"); now = r;
        }
    } else if (op == "name_size") {
        int id = num(c, "constraint"); const std::string n = text(c, "name"); auto it = std::find_if(s.cons.begin(), s.cons.end(), [&](auto& k) { return k.id == id; });
        if (it == s.cons.end() || !it->reference) bad("Select a reference dimension");
        if (const std::string old = it->name; n != old) {
            if (!n.empty() && !validName(n)) bad("Use letters, numbers and _ for the name");
            if (!n.empty() && (sizeOwner(n) || measureOf(doc_, n) || std::any_of(doc_.vars.begin(), doc_.vars.end(), [&](auto& x) { return x.name == n; }))) bad("This name is in use");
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
    // These commands can connect hundreds of curves in one step. 2000 equations need some seconds on a PC, and 4000 need minutes.
    struct Limit { explicit Limit(bool on) { Sketch::mostEquations = on ? 2000 : 0; } ~Limit() { Sketch::mostEquations = 0; } } limit(op == "offset" || op == "mirror" || op == "polar" || op == "linear");
    SolveResult r = now ? *now : s.addWishes(wish, v); if (!r.ok) refuse(r);
    // The examination is for the position before the change. In a special position, for example two parallel lines, a constraint can seem redundant.
    if (!r.redundant.empty()) { Sketch t = s; if (SolveResult q = t.solve(v); q.ok) { s = std::move(t); r = std::move(q); } }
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
}
