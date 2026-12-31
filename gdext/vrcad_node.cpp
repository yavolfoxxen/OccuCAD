// SPDX-License-Identifier: LGPL-2.1-or-later
#include "vrcad_node.h"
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
    ClassDB::bind_method(D_METHOD("edge_points", "body", "edge"), &VrCad::edge_points);
    ClassDB::bind_method(D_METHOD("pick_face", "body", "triangle"), &VrCad::pick_face);
    ClassDB::bind_method(D_METHOD("pick_edge", "body", "point", "radius"), &VrCad::pick_edge);
    ClassDB::bind_method(D_METHOD("pick_ray", "body", "from", "dir"), &VrCad::pick_ray);
    ClassDB::bind_method(D_METHOD("pick_edge_ray", "body", "from", "dir", "angle"), &VrCad::pick_edge_ray);
    ClassDB::bind_method(D_METHOD("face_triangles", "body", "face"), &VrCad::face_triangles);
    ADD_SIGNAL(MethodInfo("state_changed", PropertyInfo(Variant::DICTIONARY, "state")));
    ADD_SIGNAL(MethodInfo("model_changed", PropertyInfo(Variant::DICTIONARY, "result")));
}
Dictionary VrCad::exec(const Dictionary& cmd) {
    json c = toJson(cmd), r = session_->exec(c);
    if (r["ok"].get<bool>()) {
        std::string n = c.value("cmd", "");
        if (n != "eval" && n != "sketch.snap" && n != "sketch.guide" && n != "save" && n.rfind("export", 0) != 0 && n.rfind("measure", 0) != 0 && n != "face_info" && n != "edge_info" && n != "feature.handle" && n != "face.handle" && n.rfind("group", 0) != 0) dirty_ = stale_ = true;
    }
    return toVariant(r);
}
// A sketch for the interface. The lines are packed arrays, because an Array for each point takes much time.
// old and before are the last data of this sketch. A curve that did not change keeps its dictionary.
static Dictionary sketchVariant(const json& s, const json* old, const Dictionary& before) {
    Dictionary d; const json none = json::array(); const json& was = old ? old->at("geos") : none; const Array kept = before.get("geos", Array());
    for (auto& [k, x] : s.items()) {
        if (k != "geos") { d[String::utf8(k.c_str())] = toVariant(x); continue; }
        Array geos;
        for (size_t n = 0; n < x.size(); ++n) {
            auto& g = x[n]; if (n < was.size() && was[n] == g) { geos.push_back(kept[(int64_t)n]); continue; }
            Dictionary o;
            for (auto& [n, y] : g.items()) {
                if (n != "line") { o[String::utf8(n.c_str())] = toVariant(y); continue; }
                PackedVector2Array l; l.resize((int64_t)y.size()); Vector2* p = l.ptrw();
                for (size_t i = 0; i < y.size(); ++i) p[i] = Vector2(y[i][0].get<real_t>(), y[i][1].get<real_t>());
                o["line"] = l;
            }
            geos.push_back(o);
        }
        d["geos"] = geos;
    }
    return d;
}
Dictionary VrCad::get_state() {
    const uint64_t serial = session_->result()->serial;
    if (!stale_ && serial == state_serial_) return state_;
    stale_ = false; state_serial_ = serial;
    std::map<int, std::shared_ptr<const json>> now; Dictionary d = toVariant(session_->state(&now)), all;
    std::map<int, std::pair<std::shared_ptr<const json>, Dictionary>> kept;
    for (auto& [id, s] : now) {
        auto old = sketches_.find(id);
        auto& k = kept[id]; if (old == sketches_.end()) k = {s, sketchVariant(*s, nullptr, Dictionary())}; else if (old->second.first == s) k = old->second; else k = {s, sketchVariant(*s, old->second.first.get(), old->second.second)};
        all[String::num_int64(id)] = k.second;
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
Ref<ArrayMesh> VrCad::body_edges(int body) {
    Ref<ArrayMesh> out; out.instantiate();
    auto r = session_->result(); auto it = r->bodies.find(body); if (it == r->bodies.end()) return out;
    PackedVector3Array p;
    for (auto& e : it->second.mesh->edges) for (size_t i = 0; i + 5 < e.size(); i += 3) { p.push_back(Vector3(e[i], e[i + 1], e[i + 2])); p.push_back(Vector3(e[i + 3], e[i + 4], e[i + 5])); }
    if (p.is_empty()) return out;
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
PackedVector3Array VrCad::face_triangles(int body, int face) { return points(session_->faceTriangles(body, face)); }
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
    o.register_initializer([](godot::ModuleInitializationLevel l) { if (l == godot::MODULE_INITIALIZATION_LEVEL_SCENE) GDREGISTER_CLASS(godot::VrCad); });
    o.register_terminator([](godot::ModuleInitializationLevel) {});
    o.set_minimum_library_initialization_level(godot::MODULE_INITIALIZATION_LEVEL_SCENE);
    return o.init();
}
