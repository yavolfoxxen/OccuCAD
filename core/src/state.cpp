// SPDX-License-Identifier: LGPL-2.1-or-later
// The state for the interface, and the search for the place where the user points.
#include "session_util.h"
#include "measures.h"
#include "datum.h"
#include <numbers>
namespace vrcad {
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
    if (g.extBody) o["model"] = true;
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
json conState(const Constraint& k) { return {{"id", k.id}, {"type", kCon[(int)k.type]}, {"a", jr(k.a)}, {"b", jr(k.b)}, {"c", jr(k.c)}, {"expr", k.expr}, {"value", k.value}, {"reference", k.reference}, {"weak", k.weak}, {"name", k.name}}; }
bool sameCon(const Constraint& a, const Constraint& b) {
    auto ref = [](Ref x, Ref y) { return x.geo == y.geo && x.pos == y.pos; };
    return a.id == b.id && a.type == b.type && ref(a.a, b.a) && ref(a.b, b.b) && ref(a.c, b.c) && a.expr == b.expr && a.value == b.value && a.reference == b.reference && a.weak == b.weak && a.name == b.name;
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
    std::map<std::string, double> v; std::string e; evalVariables(doc_.vars, v, e); addMeasures(doc_, v);
    for (auto& x : doc_.vars) vs.push_back({{"name", x.name}, {"expr", x.expr}, {"value", v.count(x.name) ? v[x.name] : 0.0}});
    json sizes = json::array(); for (auto& f : doc_.features) if (f.sketch) for (auto& k : f.sketch->cons) if (!k.name.empty()) sizes.push_back({{"name", k.name}, {"value", k.value}, {"sketch", f.id}, {"constraint", k.id}});
    for (auto& [id, b] : r->bodies) bs.push_back(id);
    std::map<int, gp_Ax3> planes; std::map<int, Shown> kept;
    for (auto& f : doc_.features) {
        json o = f.p; for (auto* k : {"to_round", "edge_sigs", "frame", "face_sig", "now", "start", "edge_sig", "corners", "points", "neutral_sig", "home", "corner_sig"}) o.erase(k); if (o.erase("areas")) o["area_count"] = f.p["areas"].size(); if (o.erase("plane_sig")) o["plane_face"] = true; if (o.erase("plane_sig2")) o["plane_face2"] = true; o.erase("chord"); if (o.erase("mid_sig")) o["plane_kind"] = "middle"; else if (o.erase("round")) o["plane_kind"] = "tangent"; else if (o.erase("across_sig") || o.contains("across_sketch")) o["plane_kind"] = "across"; if (o.erase("axis_sig")) o[flag(o, "axis_is_face") ? "axis_face" : "axis_edge"] = true; o.erase("axis_is_face"); if (o.erase("axis2_sig")) o[flag(o, "axis2_is_face") ? "axis2_face" : "axis2_edge"] = true; o.erase("axis2_is_face"); if (f.p.contains("face_sigs")) { o["face_count"] = f.p["face_sigs"].size(); o.erase("face_sigs"); } if (o.erase("own_sigs")) { for (auto* k : {"to_sigs", "own_faces", "to_faces"}) o.erase(k); o["pair_count"] = f.p["own_sigs"].size(); if (f.p.contains("now") && f.p["now"].contains("rest")) o["rest"] = f.p["now"]["rest"]; } if (o.erase("begin_sig") || o.contains("begin_datum")) o["begin_face"] = true; if (o.erase("to_sig") || o.contains("to_datum")) o["to_face"] = true; if (o.erase("to_sig2") || o.contains("to_datum2")) o["to_face2"] = true; if (o.erase("path_sigs")) o["path_count"] = f.p["path_sigs"].size(); if (f.p.contains("edge_sigs")) o["edge_count"] = f.p["edge_sigs"].size();
        if (f.type == "lid" && text(f.p, "kind", "edge") == "screws") try { const LidScrews q = lidScrews(f.p, v); o["usual"] = {{"post", q.post}, {"post_depth", q.deep}}; o["screws"] = q.automatic ? f.p.contains("now") && f.p["now"].contains("places") ? f.p["now"]["places"].size() : 0 : q.at.size(); } catch (const KernelError&) {}   // Also the sizes from the table
        if (f.type == "screw_post") try { const PostShape q = postShape(f.p, v); o["usual"] = {{"post", q.screw.post}, {"post_depth", q.screw.deep}}; } catch (const KernelError&) {}
        if (f.type == "screws") { const json n = f.p.value("now", json::object()); o["usual"] = json::object(); for (auto* k : {"body", "last", "length", "thin", "solids"}) if (n.contains(k)) o["usual"][k] = n[k]; }
        if (f.type == "hinge" && f.p.contains("now") && f.p["now"].contains("parts")) o["parts"] = f.p["now"]["parts"];
        if (f.type == "fill" && f.p.contains("now") && f.p["now"].contains("shapes")) o["shapes"] = f.p["now"]["shapes"];
        if (o.erase("way")) { json l = json::array(); for (auto& x : f.p["way"]) l.push_back(x.contains("at") ? x["at"] : json(x.contains("corner") ? "corner" : x.contains("datum") ? "construction point" : "center")); o["points"] = l; }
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
        if (f.type == "lid" && text(f.p, "kind", "edge") == "clips") {   // bend: in %
            const json n = f.p.value("now", json::object()); o["clips"] = f.p.contains("places") && f.p["places"].is_array() ? f.p["places"].size() : n.contains("places") ? n["places"].size() : 0;
            if (n.contains("bend")) o["bend"] = n["bend"]; if (n.contains("clip_length")) o["usual"] = {{"clip_length", n["clip_length"]}};
        }
        if (f.type == "grid_box") try { const GridShape g = gridOf(f.p, v); const GridSize q = gridSize(g); o["outside"] = {q.x, q.y, q.z}; o["usual"] = {{"grid", g.grid}, {"unit", g.unit}, {"wall", g.wall}, {"floor", g.floor}, {"magnet_diameter", g.magnet}, {"magnet_depth", g.magnetDepth}}; } catch (const KernelError&) {}   // For the panel
        if (f.type == "gear") try { const GearPlace g = gearPlace(doc_, f, v); const GearSize q = gearSize(g.shape); if (num(f.p, "mate")) { o["usual"] = {{"module", g.shape.module}, {"pressure", g.shape.pressure}, {"height", g.shape.height}, {"backlash", g.shape.backlash}, {"helix", g.shape.helix}, {"teeth", g.shape.teeth}, {"bevel", g.shape.bevel}}; o["distance"] = g.distance; } if (g.shape.rack) o["length"] = std::numbers::pi * q.pitch; else { o["pitch_diameter"] = q.pitch; o["tip_diameter"] = q.tip; o["root_diameter"] = q.root; } } catch (const KernelError&) {}   // For the panel: two gears need the distance (pitch 1 + pitch 2) / 2.
        if (f.type == "bolt" || f.type == "nut") try { const BoltShape b = boltOf(f, v); o["usual"] = {{"pitch", b.pitch}, {"width", b.width}, {"height", f.type == "nut" ? b.nut : b.head}}; } catch (const KernelError&) {}   // For the panel: the sizes that the user did not type
        if (f.type == "datum") {   // The position, for the display and for the other tools
            o["from_count"] = f.p["from"].size(); o.erase("from"); json own = json::array(); for (auto& x : f.p["from"]) own.push_back(x.contains("at") ? "position" : x.contains("corner") ? "corner" : x.contains("edge") ? "edge" : x.contains("face") ? "face" : x.contains("datum") ? "construction" : x.contains("sketch") ? "sketch" : x.contains("axis") ? "axis" : "plane"); o["from"] = own;
            if (auto q = r->planes.find(f.id); q != r->planes.end()) { const gp_Ax3& a = q->second; o["origin"] = jv(a.Location().XYZ()); o["normal"] = jv(a.Direction().XYZ()); o["xdir"] = jv(a.XDirection().XYZ()); if (auto s = r->datums.find(f.id); s != r->datums.end()) { o["size"] = s->second.size; o["solutions"] = s->second.solutions; } }
        }
        fs.push_back(o);
        if (!f.sketch) continue;
        gp_Ax3 a; json now; const Feature* pad = f.p.contains("cap") ? doc_.find(num(f.p, "cap")) : nullptr;
        bool face = f.p.contains("face_sig") && (!(pad && !toFace(pad->p)) || (f.p.contains("now") && f.p["now"].contains("t0")));   // Only the worker knows the plane of such a sketch.
        static const std::map<int, TopoDS_Shape> none;
        if (face || f.p.contains("edge_sig") || f.p.contains("across_sig") || f.p.contains("corners") || f.p.contains("datum")) a = planes[f.id] = r->planes.count(f.id) ? r->planes.at(f.id) : fromFrame(f.p.at(f.p.contains("start") ? "start" : "frame"));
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
    json ms = json::array(); for (auto& m : doc_.measures) {
        json o = json::object(); auto q = r->measures.find(num(m, "id")); if (q != r->measures.end()) { o = q->second.second->data; if (const std::string& e = q->second.second->error; !e.empty()) o["error"] = e; else o["value"] = q->second.second->value; }
        o["id"] = m["id"]; o["name"] = m["name"]; o["of"] = m["of"]; o["hidden"] = flag(m, "hidden"); if (!o.contains("value")) o["value"] = m.value("v", 0.0); json on = json::array(); for (auto* k : {"a", "b", "c"}) if (m.contains(k) && num(m[k], "body")) on.push_back(m[k]["body"]); o["bodies"] = on; ms.push_back(o);
    }
    json clays = json::array(); for (auto& s : doc_.sculptures) clays.push_back({{"id", s.id}, {"name", s.name}, {"color", s.color}, {"hidden", s.hidden}, {"how", s.how}, {"replaces", s.replaces}, {"stamp", s.stamp}});
    json pictures = json::array(); for (auto& p : doc_.pictures) pictures.push_back({{"sketch", p.sketch}, {"x", p.x}, {"y", p.y}, {"width", p.w}, {"height", p.h}, {"angle", p.angle}, {"strength", p.strength}, {"hidden", p.hidden}, {"stamp", p.stamp}, {"camera", {p.eyeX, p.eyeY, p.eye}}, {"sizes", sizesOf(p)}});
    return {{"can_undo", !undo_.empty()}, {"can_redo", !redo_.empty()}, {"undo_name", undo_.empty() ? "" : undo_.back().name}, {"redo_name", redo_.empty() ? "" : redo_.back().name}, {"sizes", sizes}, {"active_sketch", active_}, {"show_before", view_}, {"marker", doc_.marker}, {"scan", doc_.scan}, {"sculptures", clays}, {"pictures", pictures}, {"solids", look}, {"plate", doc_.plate}, {"joints", jl}, {"measurements", ms}, {"views", doc_.views}, {"variables", vs}, {"features", fs}, {"bodies", bs}, {"sketches", ss}};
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
