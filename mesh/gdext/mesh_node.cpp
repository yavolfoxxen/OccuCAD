// SPDX-License-Identifier: LGPL-2.1-or-later
#include "mesh_node.h"
#include <algorithm>
#include <array>
#include <limits>
#include <godot_cpp/core/class_db.hpp>
using occumesh::Affine; using occumesh::Edge; using occumesh::Element; using occumesh::Error; using occumesh::Face; using occumesh::Form; using occumesh::Hit; using occumesh::Kind; using occumesh::Mover; using occumesh::Selection; using occumesh::Topology; using occumesh::V;
using namespace occumesh;
namespace godot {
namespace {
V v(const Vector3& p) { return {p.x, p.y, p.z}; }
Vector3 g(const V& p) { return Vector3((real_t)p.x, (real_t)p.y, (real_t)p.z); }
String text(const std::string& s) { return String::utf8(s.c_str(), (int64_t)s.size()); }
Affine affine(const Transform3D& t) { Affine a; for (int i = 0; i < 3; ++i) a.row[i] = {t.basis.rows[i].x, t.basis.rows[i].y, t.basis.rows[i].z}; a.t = v(t.origin); return a; }
Dictionary data(const occumesh::Mesh& m) {   // 64-bit positions, because a Vector3 has only 32 bits
    Dictionary d; Array p; PackedInt32Array s, c, e; for (auto& q : m.points) { Array a; a.push_back(q.x); a.push_back(q.y); a.push_back(q.z); p.push_back(a); }
    for (auto& f : m.faces) { s.push_back((int)f.size()); for (int i : f) c.push_back(i); } for (auto& k : m.sharp) { e.push_back(k.first); e.push_back(k.second); }
    d["points"] = p; d["sizes"] = s; d["corners"] = c; if (!e.is_empty()) d["sharp"] = e; return d;
}
occumesh::Mesh meshOf(const Dictionary& d) {
    occumesh::Mesh m; const char* wrong = "The data of the mesh is not correct"; const Array p = d.get("points", Array()), s = d.get("sizes", Array()), c = d.get("corners", Array()), e = d.get("sharp", Array());
    for (int64_t i = 0; i < p.size(); ++i) { if (p[i].get_type() == Variant::VECTOR3) m.points.push_back(v(p[i])); else { const Array a = p[i]; if (a.size() != 3) throw occumesh::Error(wrong); m.points.push_back({(double)a[0], (double)a[1], (double)a[2]}); } }
    auto index = [&](int64_t i) { if (i < 0 || i >= (int64_t)m.points.size()) throw occumesh::Error(wrong); return (int)i; }; int64_t at = 0;
    for (int64_t i = 0; i < s.size(); ++i) { const int64_t n = s[i]; if (n < 3 || n > c.size() - at) throw occumesh::Error(wrong); Face f; for (int64_t k = 0; k < n; ++k) f.push_back(index(c[at++])); m.faces.push_back(f); }
    for (int64_t i = 0; i + 1 < e.size(); i += 2) m.sharp.insert(edgeOf(index(e[i]), index(e[i + 1])));
    return m;
}
Kind kindOf(const String& k) { if (k == "point") return Kind::Point; if (k == "edge") return Kind::Edge; if (k == "face") return Kind::Face; throw occumesh::Error("The type must be point, edge or face"); }
const char* nameOf(Kind k) { return k == Kind::Point ? "point" : k == Kind::Edge ? "edge" : "face"; }
Ref<ArrayMesh> surface(godot::Mesh::PrimitiveType type, const PackedVector3Array& p, const PackedVector3Array& n, const PackedColorArray& c, const PackedVector2Array& uv = {}, const PackedInt32Array& index = {}) {
    Ref<ArrayMesh> out; out.instantiate(); if (p.is_empty()) return out;
    Array a; a.resize(godot::Mesh::ARRAY_MAX); a[godot::Mesh::ARRAY_VERTEX] = p; if (!n.is_empty()) a[godot::Mesh::ARRAY_NORMAL] = n; a[godot::Mesh::ARRAY_COLOR] = c; if (!uv.is_empty()) a[godot::Mesh::ARRAY_TEX_UV] = uv; if (!index.is_empty()) a[godot::Mesh::ARRAY_INDEX] = index;
    out->add_surface_from_arrays(type, a); return out;
}
}
void VrMesh::_bind_methods() {
    ClassDB::bind_method(D_METHOD("exec", "cmd"), &VrMesh::exec);
    ClassDB::bind_method(D_METHOD("get_state"), &VrMesh::get_state);
    ADD_SIGNAL(MethodInfo("command_started", PropertyInfo(Variant::STRING, "name")));
    ADD_SIGNAL(MethodInfo("command_failed", PropertyInfo(Variant::STRING, "name"), PropertyInfo(Variant::STRING, "error")));
    ClassDB::bind_method(D_METHOD("faces_mesh", "smooth", "usual", "selected"), &VrMesh::faces_mesh);
    ClassDB::bind_method(D_METHOD("lines_mesh", "usual", "selected", "open", "sharp"), &VrMesh::lines_mesh);
    ClassDB::bind_method(D_METHOD("points_mesh", "usual", "selected"), &VrMesh::points_mesh);
}
std::vector<char> VrMesh::hiddenPoints() const {
    std::vector<char> used(mesh_.points.size()), seen(mesh_.points.size()); for (size_t f = 0; f < mesh_.faces.size(); ++f) for (int i : mesh_.faces[f]) { used[(size_t)i] = 1; if (!hidden_[f]) seen[(size_t)i] = 1; }
    for (size_t i = 0; i < used.size(); ++i) used[i] = used[i] && !seen[i]; return used;
}
void VrMesh::showOnly() {
    if (hidden_.empty()) return; std::erase_if(sel_.faces, [&](int f) { return hidden_[(size_t)f] != 0; });
    if (!sel_.points.empty()) { const auto h = hiddenPoints(); std::erase_if(sel_.points, [&](int i) { return h[(size_t)i] != 0; }); }
    if (!sel_.edges.empty()) { std::set<Edge> seen; for (size_t f = 0; f < mesh_.faces.size(); ++f) if (!hidden_[f]) { auto& c = mesh_.faces[f]; for (size_t i = 0; i < c.size(); ++i) seen.insert(edgeOf(c[i], c[(i + 1) % c.size()])); } std::erase_if(sel_.edges, [&](const Edge& e) { return !seen.count(e); }); }
}
void VrMesh::carry(const occumesh::Mesh& was) {
    if (hidden_.empty() || was.faces == mesh_.faces) return; using Key = std::vector<std::array<double, 3>>;   // A hidden face that the tool did not change has the same corners.
    auto key = [](const occumesh::Mesh& m, size_t f) { Key k; for (int i : m.faces[f]) { const V& p = m.points[(size_t)i]; k.push_back({p.x, p.y, p.z}); } std::sort(k.begin(), k.end()); return k; };
    std::set<Key> old; for (size_t f = 0; f < was.faces.size(); ++f) if (hidden_[f]) old.insert(key(was, f));
    hidden_.assign(mesh_.faces.size(), 0); bool any = false; for (size_t f = 0; f < mesh_.faces.size(); ++f) if (old.count(key(mesh_, f))) { hidden_[f] = 1; any = true; } if (!any) hidden_.clear();
}
Dictionary VrMesh::exec(const Dictionary& c) {
    const Selection was = sel_; const String cmd = c.get("cmd", "");
    // For the log. These commands come in each frame, or they only read the mesh, so they have no signal.
    if (cmd != "pick" && cmd != "selection" && cmd != "get" && cmd != "move.to" && cmd != "loop.lines" && cmd != "bevel.most" && cmd != "circle.radius" && cmd != "select.sphere") emit_signal("command_started", cmd);
    try { Dictionary r = run(cmd, c); if (cmd != "pick" && cmd != "move.to") showOnly(); r["ok"] = true; return r; }
    catch (const std::exception& e) { sel_ = was; Dictionary d; d["ok"] = false; d["error"] = text(e.what()); emit_signal("command_failed", cmd, d["error"]); return d; }
}
Edge VrMesh::edge(const Dictionary& c) const {
    const Vector2i e = c.get("edge", Vector2i(-1, -1)); if (e.x < 0 || e.y < 0 || e.x == e.y || std::max(e.x, e.y) >= (int)mesh_.points.size()) throw occumesh::Error("Point to an edge");
    return edgeOf(e.x, e.y);
}
Dictionary VrMesh::run(const String& cmd, const Dictionary& c) {
    const auto num = [&](const char* k, double d) { const double x = c.get(k, d); if (!std::isfinite(x)) throw occumesh::Error("The value is not correct"); return x; };
    const int axis = (int)num("mirror", -1); if (axis < -1 || axis > 2) throw occumesh::Error("The mirror plane is not correct");
    Dictionary r;
    // Selection and movement. These commands do not change the mesh permanently.
    if (cmd == "get") return data(mesh_);
    if (cmd == "keep") { kept_ = mesh_; keptSel_ = sel_; keptHidden_ = hidden_; return r; }                                       // For the preview of a tool
    if (cmd == "back") { mover_.reset(); mesh_ = kept_; sel_ = keptSel_; hidden_ = keptHidden_; checked_ = false; return r; }
    if (cmd == "kind") { const Kind was = sel_.kind; sel_ = converted(mesh_, sel_, kindOf(c.get("kind", "face"))); if (sel_.kind != was) picks_.clear(); return r; }
    if (cmd == "pick") {
        occumesh::Mesh part; std::vector<int> number;   // The pointer goes through hidden faces.
        if (!hidden_.empty()) { part.points = mesh_.points; const auto p = hiddenPoints(); for (size_t i = 0; i < p.size(); ++i) if (p[i]) part.points[i].x = std::numeric_limits<double>::quiet_NaN(); for (size_t f = 0; f < mesh_.faces.size(); ++f) if (!hidden_[f]) { part.faces.push_back(mesh_.faces[f]); number.push_back((int)f); } }
        Hit h = pick(hidden_.empty() ? mesh_ : part, kindOf(c.get("kind", nameOf(sel_.kind))), v(c.get("from", Vector3())), v(c.get("direction", Vector3(0, 0, -1))), num("angle", 0.03)); if (!h) return r; if (!hidden_.empty() && h.kind == Kind::Face) h.item = number[(size_t)h.item];
        r["item"] = h.item; r["edge"] = Vector2i(h.edge.first, h.edge.second); r["at"] = g(h.at); r["distance"] = h.distance; PackedVector3Array p;
        if (h.kind == Kind::Point) p.push_back(g(mesh_.points[(size_t)h.item]));
        else if (h.kind == Kind::Edge) { const V a = mesh_.points[(size_t)h.edge.first], b = mesh_.points[(size_t)h.edge.second] - a; p.push_back(g(a)); p.push_back(g(a + b)); r["position"] = std::clamp(dot(h.at - a, b) / std::max(dot(b, b), 1e-30), 0.0, 1.0); }
        else { for (int i : mesh_.faces[(size_t)h.item]) p.push_back(g(mesh_.points[(size_t)i])); r["normal"] = g(mesh_.normal((size_t)h.item)); }
        r["points"] = p; r["selected"] = h.kind != sel_.kind ? false : h.kind == Kind::Point ? sel_.points.count(h.item) > 0 : h.kind == Kind::Edge ? sel_.edges.count(h.edge) > 0 : sel_.faces.count(h.item) > 0; return r;
    }
    if (cmd == "select") {   // mode: "toggle", "add", "remove" or "replace"
        const String mode = c.get("mode", "toggle"); if (mode == "replace") sel_.clear();
        auto put = [&](auto& s, auto i) { if (mode == "remove" || (mode == "toggle" && s.count(i))) s.erase(i); else s.insert(i); };
        if (sel_.kind == Kind::Edge) { const Edge e = edge(c); if (!Topology(mesh_).edges.count(e)) throw occumesh::Error("Point to an edge"); put(sel_.edges, e); if (sel_.edges.count(e)) picks_.push_back({-1, e}); }
        else { const int i = (int)num("item", -1); if (i < 0 || i >= (int)(sel_.kind == Kind::Point ? mesh_.points.size() : mesh_.faces.size())) throw occumesh::Error("Point to the mesh"); put(sel_.kind == Kind::Point ? sel_.points : sel_.faces, i); if ((sel_.kind == Kind::Point ? sel_.points : sel_.faces).count(i)) picks_.push_back({i}); }
        if (picks_.size() > 2) picks_.erase(picks_.begin());
        r["count"] = (int64_t)sel_.size(); return r;
    }
    if (cmd == "select.sphere") { selectSphere(mesh_, sel_, v(c.get("center", Vector3())), num("radius", 1), c.get("mode", "add") != Variant("remove")); r["count"] = (int64_t)sel_.size(); return r; }
    if (cmd == "select.clear") { sel_.clear(); return r; }
    if (cmd == "select.all") { selectAll(mesh_, sel_); return r; }
    if (cmd == "select.invert") { selectInvert(mesh_, sel_); return r; }
    if (cmd == "select.grow") { selectGrow(mesh_, sel_); return r; }
    if (cmd == "select.shrink") { selectShrink(mesh_, sel_); return r; }
    if (cmd == "select.linked") { selectLinked(mesh_, sel_); return r; }
    if (cmd == "select.open") { selectOpen(mesh_, sel_); r["count"] = (int64_t)sel_.size(); return r; }
    if (cmd == "select.loop") {
        if (!c.has("from")) { selectLoop(mesh_, sel_); return r; }
        Element at; if (sel_.kind == Kind::Edge) { at.edge = edge(c); if (!Topology(mesh_).edges.count(at.edge)) throw occumesh::Error("Point to an edge"); } else { at.item = (int)num("item", -1); if (at.item < 0 || at.item >= (int)(sel_.kind == Kind::Point ? mesh_.points.size() : mesh_.faces.size())) throw occumesh::Error("Point to the mesh"); }
        const Selection l = loopAt(mesh_, sel_.kind, at, v(c.get("from", Vector3())), v(c.get("direction", Vector3(0, 0, -1)))); const bool add = c.get("mode", "add") != Variant("remove");
        auto put = [&](auto& s, auto& o) { for (auto& i : o) if (add) s.insert(i); else s.erase(i); }; put(sel_.points, l.points); put(sel_.edges, l.edges); put(sel_.faces, l.faces); return r;
    }
    if (cmd == "select.flat") { selectFlat(mesh_, sel_, num("angle", 5)); return r; }
    if (cmd == "select.corners") { selectCorners(mesh_, sel_, num("angle", 30)); return r; }
    if (cmd == "hide") {   // The faces that use a selected element. others: all faces that are not selected
        std::vector<char> h = hidden_; h.resize(mesh_.faces.size()); const bool others = c.get("others", false); if (sel_.empty()) throw occumesh::Error("Select one element or more"); size_t left = 0;
        for (size_t f = 0; f < mesh_.faces.size(); ++f) { auto& k = mesh_.faces[f]; bool in = sel_.faces.count((int)f) > 0; for (size_t i = 0; i < k.size(); ++i) in |= sel_.points.count(k[i]) || sel_.edges.count(edgeOf(k[i], k[(i + 1) % k.size()])); if (in != others) h[f] = 1; left += !h[f]; }
        if (!left) throw occumesh::Error("One face or more must stay visible"); hidden_ = h; if (!others) sel_.clear(); return r;
    }
    if (cmd == "show") { r["count"] = (int64_t)std::count(hidden_.begin(), hidden_.end(), 1); hidden_.clear(); return r; }
    if (cmd == "select.similar") { selectSimilar(mesh_, sel_, num("part", 0.05)); return r; }
    if (cmd == "select.second") { selectSecond(mesh_, sel_, picks_.empty() ? Element{} : picks_.back()); return r; }
    if (cmd == "select.border") { selectBorder(mesh_, sel_); return r; }
    if (cmd == "select.path") {   // Between the last two elements that the user selected, or between the only two
        std::vector<Element> p; for (auto& e : picks_) if (sel_.kind == Kind::Point ? sel_.points.count(e.item) : sel_.kind == Kind::Face ? sel_.faces.count(e.item) : sel_.edges.count(e.edge)) p.push_back(e);
        if (p.size() < 2 && sel_.size() == 2) { p.clear(); for (int i : sel_.kind == Kind::Point ? sel_.points : sel_.faces) p.push_back({i}); if (sel_.kind == Kind::Edge) { p.clear(); for (auto& e : sel_.edges) p.push_back({-1, e}); } }
        if (p.size() < 2) throw occumesh::Error("Select two elements"); selectPath(mesh_, sel_, p[0], p[1]); return r;
    }
    if (cmd == "select.ring") { if (sel_.kind != Kind::Edge) throw occumesh::Error("Select an edge first"); selectRing(mesh_, sel_); return r; }
    if (cmd == "selection") {   // The middle, the direction and the box of the selection
        const auto p = pointsOf(mesh_, sel_); if (p.empty()) return r; V m, n, lo = mesh_.points[(size_t)*p.begin()], hi = lo; for (int i : p) { const V q = mesh_.points[(size_t)i]; m += q; for (int a = 0; a < 3; ++a) { lo[a] = std::min(lo[a], q[a]); hi[a] = std::max(hi[a], q[a]); } }
        const auto d = pointNormals(mesh_, sel_); for (int i : p) n += unit(d[(size_t)i]); const auto f = converted(mesh_, sel_, Kind::Face).faces; if (!f.empty()) { n = {}; for (int i : f) n += mesh_.normal((size_t)i); }
        r["middle"] = g(m * (1.0 / (double)p.size())); r["normal"] = g(unit(n)); r["box"] = AABB(g(lo), g(hi - lo));
        if (sel_.kind == Kind::Edge && sel_.size() == 1) r["length"] = length(mesh_.points[(size_t)sel_.edges.begin()->first] - mesh_.points[(size_t)sel_.edges.begin()->second]);
        if (sel_.kind == Kind::Point) { PackedInt32Array l; for (int i : sel_.points) l.push_back(i); r["items"] = l; }
        if (sel_.kind == Kind::Edge) r["sharp"] = std::all_of(sel_.edges.begin(), sel_.edges.end(), [&](const Edge& e) { return mesh_.sharp.count(e) > 0; }); return r;
    }
    if (cmd == "loop.lines") { Array all; for (auto& l : loopCutLines(mesh_, edge(c), (int)num("cuts", 1), num("position", 0.5))) { PackedVector3Array p; for (auto& q : l) p.push_back(g(q)); all.push_back(p); } r["lines"] = all; return r; }
    if (cmd == "circle.radius") { r["value"] = circleRadius(mesh_, sel_); return r; }
    if (cmd == "bevel.most") { r["value"] = largestBevel(mesh_, sel_); return r; }
    if (cmd == "move.begin") {
        if (sel_.empty()) throw occumesh::Error("Select one element or more"); if (mover_) throw occumesh::Error("A movement operates now"); before_ = mesh_; mover_ = std::make_unique<Mover>(mesh_, sel_, num("radius", 0), axis, v(c.get("grab", Vector3())));
        along_ = pointNormals(mesh_, sel_); if (num("radius", 0) > 0) { Selection all; all.kind = Kind::Face; const auto n = pointNormals(mesh_, all); const auto p = pointsOf(mesh_, sel_); for (size_t i = 0; i < n.size(); ++i) if (!p.count((int)i)) along_[i] = n[i]; }
        if (!hidden_.empty()) { const auto h = hiddenPoints(); for (auto& [i, k] : mover_->points) if (h[(size_t)i]) k = 0; }   // A soft movement keeps the hidden points.
        checked_ = false; return r;
    }
    if (cmd == "move.to") { if (!mover_) throw occumesh::Error("There is no movement"); mesh_.points = before_.points; if (c.has("distance")) mover_->slide(mesh_, along_, num("distance", 0)); else mover_->apply(mesh_, affine(c.get("transform", Transform3D()))); for (auto& p : mesh_.points) if (!(std::fabs(p.x) + std::fabs(p.y) + std::fabs(p.z) < 1e6)) { mesh_ = before_; throw occumesh::Error("The position is too large"); } checked_ = false; return r; }
    if (cmd == "move.end") { mover_.reset(); return r; }
    if (cmd == "move.cancel") { if (mover_) mesh_ = before_; mover_.reset(); checked_ = false; return r; }
    // All other commands change the mesh. They operate on a copy, so an error changes nothing.
    mover_.reset(); occumesh::Mesh m = mesh_; Selection s = sel_; if (axis >= 0 && cmd != "spin" && cmd != "fill.grid") selectMirror(m, s, axis);
    if (cmd == "set") { const occumesh::Mesh n = meshOf(c.get("mesh", Dictionary())); const bool same = n.points.size() == m.points.size() && n.faces == m.faces; m = n; if (!same) { const Kind k = s.kind; s = {}; s.kind = k; } }
    else if (cmd == "shape") {
        const String k = c.get("shape", "box"); const double a = num("size", 20), b = num("height", a); const int n = (int)num("parts", 0); occumesh::Mesh q;
        if (k == "box") q = box({a, num("depth", a), b}, std::max(1, n)); else if (k == "cylinder") q = cylinder(a / 2, b, n ? n : 12); else if (k == "cone") q = cone(a / 2, b, n ? n : 12); else if (k == "ball") q = ball(a / 2, n ? n : 4); else if (k == "torus") q = torus(a / 2 - a / 8, a / 8, n ? n : 16, 8); else if (k == "sheet") q = sheet(a, num("depth", a), std::max(1, n)); else throw occumesh::Error("Unknown shape");
        const V at = v(c.get("at", Vector3())); for (auto& p : q.points) p += at; if (!c.get("join", false)) { m = {}; s = {}; } joinMesh(m, s, q);
    } else if (cmd == "triangles") {
        const PackedVector3Array t = c.get("triangles", PackedVector3Array()); std::vector<V> p; double size = 1; for (int64_t i = 0; i < t.size(); ++i) { p.push_back(v(t[i])); size = std::max({size, std::fabs(p.back().x), std::fabs(p.back().y), std::fabs(p.back().z)}); }
        m = fromTriangles(p, num("weld", std::max(1e-4, size * 2e-6))); s = {}; if (m.faces.empty()) throw occumesh::Error("There are no triangles"); const size_t most = (size_t)std::max(0.0, num("most", 0)); const String join = c.get("join", "flat");
        if (join == "flat") joinFlat(m, 0.5); if (most && m.triangles() > most) reduce(m, most); if (join == "quads" || join == "flat") joinQuads(m, 30);
    }
    else if (cmd == "extrude") extrude(m, s, num("distance", 0), c.get("each", false));
    else if (cmd == "inset") inset(m, s, num("distance", 1), c.get("each", false));
    else if (cmd == "bevel") bevel(m, s, num("distance", 1), (int)num("steps", 1));
    else if (cmd == "spin") spin(m, s, v(c.get("point", Vector3())), v(c.get("axis", Vector3(0, 0, 1))), num("angle", 360), (int)num("steps", 24), num("rise", 0));
    else if (cmd == "thicken") thicken(m, s, num("distance", 1));
    else if (cmd == "wire.frame") wireFrame(m, s, num("distance", 1));
    else if (cmd == "fill.grid") gridFill(m, s);
    else if (cmd == "rip") rip(m, s);
    else if (cmd == "separate") r["mesh"] = data(separate(m, s));
    else if (cmd == "deform") {
        const String k = c.get("form", ""); const Form f = k == "bend" ? Form::Bend : k == "twist" ? Form::Twist : k == "taper" ? Form::Taper : k == "lean" ? Form::Lean : k == "ball" ? Form::Ball : throw occumesh::Error("Unknown form");
        deform(m, s, f, std::clamp((int)num("axis", 2), 0, 2), c.get("other", false), num("value", 0));
    }
    else if (cmd == "loop") {
        const Edge e = edge(c); const int cuts = (int)num("cuts", 1); double p = num("position", 0.5); Selection o; o.kind = Kind::Edge; o.edges = {e}; if (axis >= 0) selectMirror(m, o, axis);
        const V first = m.points[(size_t)e.first]; const size_t old = m.points.size(); loopCut(m, s, e, cuts, p);
        for (auto& k : o.edges) if (k != e && k.second < (int)old && Topology(m).edges.count(k)) { V q = first; q[axis] = -q[axis]; Selection x; loopCut(m, x, k, cuts, length(m.points[(size_t)k.first] - q) < length(m.points[(size_t)k.second] - q) ? p : 1 - p); s.edges.insert(x.edges.begin(), x.edges.end()); break; }
    }
    else if (cmd == "slide") r["value"] = slide(m, s, v(c.get("grab", Vector3())), v(c.get("to", Vector3())), num("part", -1), axis);
    else if (cmd == "knife") { const Edge e = c.has("edge") ? edge(c) : Edge{-1, -1}; const int i = (int)num("item", -1); if (i < 0 && e.first < 0) throw occumesh::Error("Point to an edge"); r["point"] = knife(m, s, (int)num("from", -1), i, e, num("position", 0.5), axis); r["changed"] = m.faces != mesh_.faces; }
    else if (cmd == "circle") circle(m, s, num("radius", 1));
    else if (cmd == "poke") poke(m, s);
    else if (cmd == "split.triangles") splitTriangles(m, s);
    else if (cmd == "connect") occumesh::connect(m, s);
    else if (cmd == "divide") divide(m, s);
    else if (cmd == "cut") planeCut(m, s, v(c.get("point", Vector3())), v(c.get("normal", Vector3(0, 0, 1))));
    else if (cmd == "delete") occumesh::remove(m, s);
    else if (cmd == "dissolve") dissolve(m, s);
    else if (cmd == "merge") merge(m, s);
    else if (cmd == "weld") r["count"] = weld(m, s, num("distance", 0.01));
    else if (cmd == "fill") occumesh::fill(m, s, v(c.get("view", Vector3(0, 0, 1))));
    else if (cmd == "close") r["count"] = closeHoles(m, s);
    else if (cmd == "bridge") bridge(m, s);
    else if (cmd == "flip") flip(m, s);
    else if (cmd == "outward") outward(m);
    else if (cmd == "flatten") flatten(m, s);
    else if (cmd == "relax") relax(m, s, num("strength", 0.5));
    else if (cmd == "duplicate") duplicate(m, s);
    else if (cmd == "symmetry") symmetrize(m, s, std::clamp((int)num("axis", 0), 0, 2), c.get("positive", true));
    else if (cmd == "sharp") setSharp(m, s, c.get("on", true));
    else if (cmd == "add.point") { if (c.has("edge")) cutEdge(m, s, edge(c), num("position", 0.5)); else addPoint(m, s, v(c.get("at", Vector3()))); }
    else if (cmd == "join.flat") { joinFlat(m, num("angle", 0.5)); const Kind k = s.kind; s = {}; s.kind = k; }
    else if (cmd == "join.quads") { joinQuads(m, num("angle", 30)); const Kind k = s.kind; s = {}; s.kind = k; }
    else if (cmd == "reduce") { reduce(m, (size_t)std::max(4.0, num("most", 1000))); const Kind k = s.kind; s = {}; s.kind = k; }
    else if (cmd == "smooth") { const int n = (int)num("levels", 1); if (m.triangles() * 6 > 40000) throw occumesh::Error("The mesh would have too many faces"); m = smoothed(m, std::clamp(n, 1, 2)); const Kind k = s.kind; s = {}; s.kind = k; }
    else throw occumesh::Error("Unknown command");
    if (m.points.size() > 100000) throw occumesh::Error("The mesh would have too many points");
    if (m.faces != mesh_.faces) picks_.clear();
    std::swap(mesh_, m); carry(m); sel_ = std::move(s); checked_ = false; return r;
}
Dictionary VrMesh::get_state() {
    if (!checked_) { check_ = occumesh::check(mesh_); crossing_ = !mover_ && crossing(mesh_); checked_ = !mover_; }
    Dictionary d; d["kind"] = nameOf(sel_.kind); d["selected"] = (int64_t)sel_.size(); d["points"] = (int64_t)mesh_.points.size(); d["faces"] = (int64_t)mesh_.faces.size(); d["triangles"] = (int64_t)mesh_.triangles(); d["moving"] = mover_ != nullptr;
    d["open"] = check_.open; d["crowded"] = check_.crowded; d["turned"] = check_.turned; d["loose"] = check_.loose; d["crossing"] = crossing_; d["closed"] = check_.closed() && !mesh_.faces.empty(); d["sharp"] = (int64_t)mesh_.sharp.size(); d["hidden"] = (int64_t)std::count(hidden_.begin(), hidden_.end(), 1);
    if (!mesh_.points.empty()) { V lo = mesh_.points[0], hi = lo; for (auto& p : mesh_.points) for (int a = 0; a < 3; ++a) { lo[a] = std::min(lo[a], p[a]); hi[a] = std::max(hi[a], p[a]); } d["box"] = AABB(g(lo), g(hi - lo)); }
    return d;
}
Ref<ArrayMesh> VrMesh::faces_mesh(int smooth, const Color& usual, const Color& selected) {
    PackedVector3Array p, n; PackedColorArray c; smooth = std::clamp(smooth, 0, kMostLevels); const occumesh::Mesh s = smooth ? smoothed(mesh_, smooth) : occumesh::Mesh(); const occumesh::Mesh& m = smooth ? s : mesh_; std::vector<int> of; const auto t = triangulate(m, &of);
    std::vector<int> from; if (smooth) { for (size_t f = 0; f < mesh_.faces.size(); ++f) from.insert(from.end(), mesh_.faces[f].size() << (2 * (smooth - 1)), (int)f); }
    auto hides = [&](size_t i) { return !hidden_.empty() && hidden_[(size_t)(smooth ? from[(size_t)of[i]] : of[i])]; }; size_t count = 0; for (size_t i = 0; i < t.size(); ++i) count += !hides(i);
    p.resize((int64_t)count * 3); n.resize(p.size()); c.resize(p.size()); Vector3 *pp = p.ptrw(), *np = n.ptrw(); Color* cp = c.ptrw(); std::vector<V> pn; if (smooth) pn = pointNormals(m, {});
    // A smooth level divides a face with n corners into n faces, and each of these into 4. The sequence stays.
    for (size_t i = 0; i < t.size(); ++i) {
        if (hides(i)) continue;
        const V a = m.points[(size_t)t[i][0]], b = m.points[(size_t)t[i][1]], d = m.points[(size_t)t[i][2]]; const V q = unit(cross(b - a, d - a)); const Vector3 flat = g(q); const int f = smooth ? from[(size_t)of[i]] : of[i]; const Color k = sel_.kind == Kind::Face && sel_.faces.count(f) ? selected : usual;
        const int order[3] = {t[i][0], t[i][2], t[i][1]};   // Godot uses clockwise front faces.
        for (int j = 0; j < 3; ++j) { *pp++ = g(m.points[(size_t)order[j]]); const V u = smooth ? unit(pn[(size_t)order[j]]) : q; *np++ = smooth && dot(u, q) > 0.8 ? g(u) : flat; *cp++ = k; }
    }
    return surface(godot::Mesh::PRIMITIVE_TRIANGLES, p, n, c);
}
Ref<ArrayMesh> VrMesh::lines_mesh(const Color& usual, const Color& selected, const Color& open, const Color& sharp) {
    // Four corners for each line. app/mesh/lines.gdshader gives the line its width. The normal is the direction, and UV tells the side.
    PackedVector3Array p, n; PackedColorArray c; PackedVector2Array uv; PackedInt32Array index;
    auto quad = [&](const V& a, const V& b, const Vector3& d, const Color& q) { const int k = (int)p.size(); for (int i = 0; i < 4; ++i) { p.push_back(g(i < 2 ? a : b)); n.push_back(d); c.push_back(q); uv.push_back(Vector2(i % 2 ? 1 : -1, i < 2 ? -1 : 1)); } for (int i : {0, 1, 2, 2, 1, 3}) index.push_back(k + i); };
    std::vector<std::pair<Edge, char>> all; for (size_t k = 0; k < mesh_.faces.size(); ++k) { auto& f = mesh_.faces[k]; for (size_t i = 0; i < f.size(); ++i) all.push_back({edgeOf(f[i], f[(i + 1) % f.size()]), hidden_.empty() ? (char)0 : hidden_[k]}); }
    std::sort(all.begin(), all.end());
    for (size_t i = 0; i < all.size();) { size_t k = i; while (k < all.size() && all[k].first == all[i].first) ++k; if (all[i].second) { i = k; continue; } const Edge e = all[i].first; const Color q = sel_.kind == Kind::Edge && sel_.edges.count(e) ? selected : k - i != 2 ? open : mesh_.sharp.count(e) ? sharp : usual; i = k; const V a = mesh_.points[(size_t)e.first], b = mesh_.points[(size_t)e.second]; quad(a, b, g(unit(b - a)), q); }
    return surface(godot::Mesh::PRIMITIVE_TRIANGLES, p, n, c, uv, index);
}
Ref<ArrayMesh> VrMesh::points_mesh(const Color& usual, const Color& selected) {
    PackedVector3Array p, n; PackedColorArray c; PackedVector2Array uv; PackedInt32Array index; std::vector<char> used(mesh_.points.size()); for (auto& f : mesh_.faces) for (int i : f) used[(size_t)i] = 1; std::vector<char> gone; if (!hidden_.empty()) gone = hiddenPoints();
    for (size_t i = 0; i < mesh_.points.size(); ++i) if (!gone.empty() && gone[i]) continue; else if (sel_.kind == Kind::Point || !used[i]) {
        const int k = (int)p.size(); for (int j = 0; j < 4; ++j) { p.push_back(g(mesh_.points[i])); n.push_back(Vector3(0, 0, 1)); c.push_back(sel_.kind == Kind::Point && sel_.points.count((int)i) ? selected : usual); uv.push_back(Vector2(j % 2 ? 1 : -1, j < 2 ? -1 : 1)); }
        for (int j : {0, 1, 2, 2, 1, 3}) index.push_back(k + j);
    }
    return surface(godot::Mesh::PRIMITIVE_TRIANGLES, p, n, c, uv, index);
}
}
