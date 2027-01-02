// SPDX-License-Identifier: LGPL-2.1-or-later
#include "vrcad_node.h"
#include "../mesh/gdext/mesh_node.h"
#include <algorithm>
#include <gdextension_interface.h>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/godot.hpp>
using vrcad::json;
namespace godot {
static json toJson(const Variant& v, int depth = 0) {
    if (depth > 16) return nullptr;
    switch (v.get_type()) {
        case Variant::BOOL: return (bool)v;
        case Variant::INT: return (int64_t)v;
        case Variant::FLOAT: return (double)v;
        case Variant::STRING: case Variant::STRING_NAME: return std::string(String(v).utf8().get_data());
        case Variant::VECTOR2: { Vector2 p = v; return {p.x, p.y}; }
        case Variant::VECTOR3: { Vector3 p = v; return {p.x, p.y, p.z}; }
        case Variant::DICTIONARY: { Dictionary d = v; json o = json::object(); Array k = d.keys(); for (int i = 0; i < k.size(); ++i) o[String(k[i]).utf8().get_data()] = toJson(d[k[i]], depth + 1); return o; }
        case Variant::NIL: return nullptr;
        default: {
            if (v.get_type() < Variant::ARRAY) return nullptr;
            Array a = v; json o = json::array(); for (int i = 0; i < a.size(); ++i) o.push_back(toJson(a[i], depth + 1)); return o;
        }
    }
}
static Variant toVariant(const json& j) {
    switch (j.type()) {
        case json::value_t::boolean: return j.get<bool>();
        case json::value_t::number_integer: case json::value_t::number_unsigned: return j.get<int64_t>();
        case json::value_t::number_float: return j.get<double>();
        case json::value_t::string: return String::utf8(j.get_ref<const std::string&>().c_str());
        case json::value_t::array: { Array a; for (auto& x : j) a.push_back(toVariant(x)); return a; }
        case json::value_t::object: { Dictionary d; for (auto& [k, x] : j.items()) d[String::utf8(k.c_str())] = toVariant(x); return d; }
        default: return Variant();
    }
}
void VrCad::_bind_methods() {
    ClassDB::bind_method(D_METHOD("exec", "cmd"), &VrCad::exec);
    ClassDB::bind_method(D_METHOD("get_state"), &VrCad::get_state);
    ClassDB::bind_method(D_METHOD("body_mesh", "body"), &VrCad::body_mesh);
    ClassDB::bind_method(D_METHOD("body_edges", "body"), &VrCad::body_edges);
    ClassDB::bind_method(D_METHOD("bodies_edges", "bodies"), &VrCad::bodies_edges);
    ClassDB::bind_method(D_METHOD("edge_points", "body", "edge"), &VrCad::edge_points);
    ClassDB::bind_method(D_METHOD("pick_face", "body", "triangle"), &VrCad::pick_face);
    ClassDB::bind_method(D_METHOD("pick_edge", "body", "point", "radius"), &VrCad::pick_edge);
    ClassDB::bind_method(D_METHOD("support_faces", "body", "print_face", "limit"), &VrCad::support_faces);
    ClassDB::bind_method(D_METHOD("pick_ray", "body", "from", "dir"), &VrCad::pick_ray);
    ClassDB::bind_method(D_METHOD("pick_edge_ray", "body", "from", "dir", "angle"), &VrCad::pick_edge_ray);
    ClassDB::bind_method(D_METHOD("calculating"), &VrCad::calculating);
    ClassDB::bind_method(D_METHOD("save_status"), &VrCad::save_status);
    ClassDB::bind_method(D_METHOD("fit_triangles", "pair"), &VrCad::fit_triangles);
    ClassDB::bind_method(D_METHOD("touch_triangles"), &VrCad::touch_triangles);
    ClassDB::bind_method(D_METHOD("plate_mesh", "object"), &VrCad::plate_mesh);
    ClassDB::bind_method(D_METHOD("thin_triangles", "object"), &VrCad::thin_triangles);
    ClassDB::bind_method(D_METHOD("face_triangles", "body", "face"), &VrCad::face_triangles);
    ADD_SIGNAL(MethodInfo("state_changed", PropertyInfo(Variant::DICTIONARY, "state")));
    ADD_SIGNAL(MethodInfo("model_changed", PropertyInfo(Variant::DICTIONARY, "result")));
    ADD_SIGNAL(MethodInfo("command_started", PropertyInfo(Variant::STRING, "name")));
    ADD_SIGNAL(MethodInfo("command_failed", PropertyInfo(Variant::STRING, "name"), PropertyInfo(Variant::STRING, "error")));
}
Dictionary VrCad::exec(const Dictionary& cmd) {
    json c = toJson(cmd); const std::string n = c.contains("cmd") && c["cmd"].is_string() ? c["cmd"].get<std::string>() : "";
    emit_signal("command_started", String::utf8(n.c_str()));
    json r = session_->exec(c);
    if (!r["ok"].get<bool>()) emit_signal("command_failed", String::utf8(n.c_str()), String::utf8(r.value("error", "").c_str()));
    else {
        if (n != "eval" && n != "mesh.get" && n != "sketch.snap" && n != "sketch.guide" && n != "save" && n.rfind("export", 0) != 0 && n != "measure" && n != "measure_between" && n.rfind("fit.", 0) != 0 && n.rfind("thin.", 0) != 0 && n != "face_info" && n != "face_features" && n != "edge_info" && n != "feature.handle" && n != "face.handle" && n != "group.begin" && n != "group.end") dirty_ = stale_ = true;
    }
    return toVariant(r);
}
// A sketch for the interface. The lines are packed arrays, because an Array for each point takes much time.
static Variant geoVariant(const json& g) {   // The line of a curve is an array of Vector2, because the interface reads it in each frame.
    Dictionary o;
    for (auto& [n, y] : g.items()) {
        if (n == "outline") {   // The letters of a text
            Array all;
            for (auto& k : y) { PackedVector2Array l; for (auto& q : k) l.push_back(Vector2(q[0].get<real_t>(), q[1].get<real_t>())); all.push_back(l); }
            o["outline"] = all; continue;
        }
        if (n != "line") { o[String::utf8(n.c_str())] = toVariant(y); continue; }
        PackedVector2Array l; l.resize((int64_t)y.size()); Vector2* p = l.ptrw();
        for (size_t i = 0; i < y.size(); ++i) p[i] = Vector2(y[i][0].get<real_t>(), y[i][1].get<real_t>());
        o["line"] = l;
    }
    return o;
}
static bool sameSketch(const vrcad::SketchShown& a, const vrcad::SketchShown& b) {
    auto eq = [](const gp_XYZ& x, const gp_XYZ& y) { return x.IsEqual(y, 0); };
    return a.sketch == b.sketch && a.closed == b.closed && a.dof == b.dof && a.conflicts == b.conflicts && a.redundant == b.redundant && a.free == b.free
        && eq(a.plane.Location().XYZ(), b.plane.Location().XYZ()) && eq(a.plane.Direction().XYZ(), b.plane.Direction().XYZ()) && eq(a.plane.XDirection().XYZ(), b.plane.XDirection().XYZ());
}
// old is the last data of this sketch. A curve that did not change keeps its dictionary, thus a drag makes new data only for the curves that move.
static Dictionary sketchVariant(const vrcad::SketchShown& s, const std::pair<vrcad::SketchShown, Dictionary>* old) {
    Dictionary d = toVariant(vrcad::sketchHead(s)); Array geos, cons, none;
    const Array was = old ? Array(old->second.get("geos", none)) : none; const auto* og = old ? &old->first.sketch->geos : nullptr;
    auto set = [](const std::vector<int>& v) { auto k = v; std::sort(k.begin(), k.end()); return k; };
    const std::vector<int> free = set(s.free), wasFree = old ? set(old->first.free) : free;
    auto in = [](const std::vector<int>& v, int id) { return std::binary_search(v.begin(), v.end(), id); };
    const auto& g = s.sketch->geos;
    for (size_t n = 0; n < g.size(); ++n) {
        const bool f = in(free, g[n].id);
        if (og && n < og->size() && (int64_t)n < was.size() && vrcad::sameGeo((*og)[n], g[n]) && in(wasFree, g[n].id) == f) geos.push_back(was[(int64_t)n]);
        else geos.push_back(geoVariant(vrcad::geoState(g[n], f)));
    }
    const auto& c = s.sketch->cons; bool same = old && old->first.sketch->cons.size() == c.size();
    for (size_t n = 0; same && n < c.size(); ++n) same = vrcad::sameCon(old->first.sketch->cons[n], c[n]);
    if (same) cons = old->second.get("constraints", none); else for (auto& k : c) cons.push_back(toVariant(vrcad::conState(k)));
    d["geos"] = geos; d["constraints"] = cons;
    return d;
}
Dictionary VrCad::get_state() {
    const uint64_t serial = session_->result()->serial;
    if (!stale_ && serial == state_serial_) return state_;
    stale_ = false; state_serial_ = serial;
    std::map<int, vrcad::SketchShown> now; Dictionary d = toVariant(session_->state(&now)), all;
    std::map<int, std::pair<vrcad::SketchShown, Dictionary>> kept;
    for (auto& [id, s] : now) {
        auto old = sketches_.find(id);
        if (old != sketches_.end() && sameSketch(old->second.first, s)) kept[id] = old->second;
        else kept[id] = {s, sketchVariant(s, old == sketches_.end() ? nullptr : &old->second)};
        all[String::num_int64(id)] = kept[id].second;
    }
    sketches_ = std::move(kept); d["sketches"] = all; state_ = d;
    return state_;
}
void VrCad::_process(double) {
    auto r = session_->result();
    if (r->serial != shown_) {
        shown_ = r->serial; dirty_ = true;
        Array bodies, changed; Dictionary errors, out; std::map<int, std::shared_ptr<const vrcad::Mesh>> now;
        for (auto& [id, b] : r->bodies) { bodies.push_back(id); now[id] = b.mesh; if (!known_.count(id) || known_[id] != b.mesh) changed.push_back(id); }
        known_ = now;
        for (auto& [id, e] : r->errors) errors[id] = String::utf8(e.c_str());
        out["bodies"] = bodies; out["changed"] = changed; out["errors"] = errors; out["ms"] = r->ms;
        out["mesh_ms"] = r->meshMs; out["slowest"] = r->slowest; out["slowest_ms"] = r->slowestMs; out["features"] = (int)r->steps.size(); out["calculated"] = (int)r->steps.size() - r->cached;
        emit_signal("model_changed", out);
    }
    if (dirty_) { dirty_ = false; emit_signal("state_changed", get_state()); }
}
Ref<ArrayMesh> VrCad::body_mesh(int body) {
    Ref<ArrayMesh> out; out.instantiate();
    auto r = session_->result(); auto it = r->bodies.find(body);
    if (it == r->bodies.end() || it->second.mesh->tri.empty()) return out;
    auto& m = *it->second.mesh; int n = (int)m.pos.size() / 3;
    PackedVector3Array p, q; PackedInt32Array t; p.resize(n); q.resize(n); t.resize((int)m.tri.size());
    Vector3 *pp = p.ptrw(), *qp = q.ptrw(); int32_t* tp = t.ptrw();
    for (int i = 0; i < n; ++i) { pp[i] = Vector3(m.pos[3 * i], m.pos[3 * i + 1], m.pos[3 * i + 2]); qp[i] = Vector3(m.nrm[3 * i], m.nrm[3 * i + 1], m.nrm[3 * i + 2]); }
    for (size_t i = 0; i + 2 < m.tri.size(); i += 3) { tp[i] = m.tri[i]; tp[i + 1] = m.tri[i + 2]; tp[i + 2] = m.tri[i + 1]; }  // Godot uses clockwise front faces.
    Array a; a.resize(Mesh::ARRAY_MAX); a[Mesh::ARRAY_VERTEX] = p; a[Mesh::ARRAY_NORMAL] = q; a[Mesh::ARRAY_INDEX] = t;
    out->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, a);
    return out;
}
Ref<ArrayMesh> VrCad::body_edges(int body) { PackedInt32Array one; one.push_back(body); return bodies_edges(one); }
Ref<ArrayMesh> VrCad::bodies_edges(const PackedInt32Array& bodies) {
    Ref<ArrayMesh> out; out.instantiate();
    auto r = session_->result(); size_t n = 0;
    auto each = [&](auto f) { for (int k = 0; k < bodies.size(); ++k) { auto it = r->bodies.find(bodies[k]); if (it != r->bodies.end()) for (auto& e : it->second.mesh->edges) f(e); } };
    each([&](auto& e) { if (e.size() >= 6) n += (e.size() / 3 - 1) * 2; });
    if (n == 0) return out;
    PackedVector3Array p; p.resize((int64_t)n); Vector3* q = p.ptrw();
    each([&](auto& e) { for (size_t i = 0; i + 5 < e.size(); i += 3) { *q++ = Vector3(e[i], e[i + 1], e[i + 2]); *q++ = Vector3(e[i + 3], e[i + 4], e[i + 5]); } });
    Array a; a.resize(Mesh::ARRAY_MAX); a[Mesh::ARRAY_VERTEX] = p;
    out->add_surface_from_arrays(Mesh::PRIMITIVE_LINES, a);
    return out;
}
static PackedVector3Array points(const std::vector<float>& v) {
    PackedVector3Array p; p.resize((int64_t)v.size() / 3); Vector3* q = p.ptrw();
    for (size_t i = 0; i + 2 < v.size(); i += 3) q[i / 3] = Vector3(v[i], v[i + 1], v[i + 2]);
    return p;
}
PackedVector3Array VrCad::edge_points(int body, int edge) { return points(session_->edgePoints(body, edge)); }
double VrCad::calculating() { return session_->calculating(); }
PackedVector3Array VrCad::fit_triangles(int pair) { return points(session_->fitTriangles(pair)); }
// An object of "plate.objects" with flat triangles. The center of its box is at X = Y = 0, and its bottom at Z = 0.
Ref<ArrayMesh> VrCad::plate_mesh(int object) {
    Ref<ArrayMesh> out; out.instantiate(); PackedVector3Array p = points(session_->plateTriangles(object)), q; if (p.size() < 3) return out;
    q.resize(p.size()); Vector3 *a = p.ptrw(), *n = q.ptrw();
    for (int64_t i = 0; i + 2 < p.size(); i += 3) { n[i] = n[i + 1] = n[i + 2] = (a[i + 1] - a[i]).cross(a[i + 2] - a[i]).normalized(); std::swap(a[i + 1], a[i + 2]); }   // Godot uses clockwise front faces.
    Array m; m.resize(Mesh::ARRAY_MAX); m[Mesh::ARRAY_VERTEX] = p; m[Mesh::ARRAY_NORMAL] = q; out->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, m); return out;
}
PackedVector3Array VrCad::touch_triangles() { return points(session_->touchTriangles()); }
PackedVector3Array VrCad::thin_triangles(int object) { return points(session_->thinTriangles(object)); }
PackedVector3Array VrCad::face_triangles(int body, int face) { return points(session_->faceTriangles(body, face)); }
// The triangles that hang in the air on a 3D printer. The print face is at the bottom. "limit" is the angle between a face and the printer, in degrees.
Dictionary VrCad::support_faces(int body, int face, double limit) {
    Dictionary r; PackedVector3Array out; double area = 0; r["area"] = 0.0; r["triangles"] = out;
    PackedVector3Array bed = points(session_->faceTriangles(body, face)), all = points(session_->faceTriangles(body, 0)); Vector3 down;
    if (face <= 0 || bed.size() < 3) return r;
    for (int64_t i = 0; i + 2 < bed.size(); i += 3) down += (bed[i + 1] - bed[i]).cross(bed[i + 2] - bed[i]);
    if (down.length() == 0) return r;
    down.normalize(); const double most = std::cos(std::max(limit - 1, 0.0) * 3.14159265358979323846 / 180);   // The triangles of a round face are up to 1 degree flatter than the face.
    const Vector3 *p = all.ptr();
    for (int64_t i = 0; i + 2 < all.size(); i += 3) {
        Vector3 n = (p[i + 1] - p[i]).cross(p[i + 2] - p[i]); const double a = n.length(); if (a == 0) continue;
        n /= a; if (n.dot(down) < most) continue;
        double high = 0; for (int k = 0; k < 3; ++k) high = std::max(high, (double)(bed[0] - p[i + k]).dot(down));
        if (high < 0.01) continue;   // This triangle is on the printer.
        area += a / 2; for (int k = 0; k < 3; ++k) out.push_back(p[i + k] + n * 0.02);   // In front of the face, so that the color is visible.
    }
    r["area"] = area; r["triangles"] = out; return r;
}
Dictionary VrCad::save_status() { return toVariant(session_->saveStatus()); }
Dictionary VrCad::pick_ray(int body, const Vector3& o, const Vector3& d) {
    auto h = session_->pickRay(body, {o.x, o.y, o.z}, {d.x, d.y, d.z}); Dictionary r; if (h.tri < 0) return r;
    r["position"] = Vector3(h.p.x, h.p.y, h.p.z); r["normal"] = Vector3(h.n.x, h.n.y, h.n.z); r["triangle"] = h.tri; r["face"] = session_->pickFace(body, h.tri);
    return r;
}
Dictionary VrCad::pick_edge_ray(int body, const Vector3& o, const Vector3& d, double angle) {
    auto h = session_->pickEdgeRay(body, {o.x, o.y, o.z}, {d.x, d.y, d.z}, angle);
    Dictionary r; r["edge"] = h.edge; r["point"] = Vector3(h.p.x, h.p.y, h.p.z); r["angle"] = h.angle;
    return r;
}
}
extern "C" GDExtensionBool GDE_EXPORT vrcad_init(GDExtensionInterfaceGetProcAddress get, GDExtensionClassLibraryPtr lib, GDExtensionInitialization* init) {
    godot::GDExtensionBinding::InitObject o(get, lib, init);
    o.register_initializer([](godot::ModuleInitializationLevel l) { if (l == godot::MODULE_INITIALIZATION_LEVEL_SCENE) { GDREGISTER_CLASS(godot::VrCad); GDREGISTER_CLASS(godot::VrMesh); } });
    o.register_terminator([](godot::ModuleInitializationLevel) {});
    o.set_minimum_library_initialization_level(godot::MODULE_INITIALIZATION_LEVEL_SCENE);
    return o.init();
}
