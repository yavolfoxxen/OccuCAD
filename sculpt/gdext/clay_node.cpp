// SPDX-License-Identifier: LGPL-2.1-or-later
#include "clay_node.h"
#include "../src/combine.h"
#include <chrono>
#include <cstring>
#include <gdextension_interface.h>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/marshalls.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/world3d.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/godot.hpp>
#ifdef __ANDROID__
#include <sys/resource.h>
#endif
using occuclay::Clay;
using occuclay::Join;
using occuclay::Pose;
using occuclay::Stroke;
using occuclay::Tip;
using occuclay::Tool;
using occuclay::V3;
namespace godot {
namespace {
V3 v3(const Variant& v) { const Vector3 p = v; return {float(p.x), float(p.y), float(p.z)}; }
Vector3 g3(V3 p) { return Vector3(p.x, p.y, p.z); }
String text(const std::string& s) { return String::utf8(s.c_str(), int64_t(s.size())); }
Dictionary fail(const String& e) { Dictionary d; d["ok"] = false; d["error"] = e; return d; }
Dictionary good() { Dictionary d; d["ok"] = true; return d; }
occuclay::M3 turnOf(const Basis& b) { const Basis o = b.orthonormalized(); return {v3(o.get_column(0)), v3(o.get_column(1)), v3(o.get_column(2))}; }
Array arrays(const occuclay::Mesh& m) {          // For the display
    PackedVector3Array pos, normal; PackedInt32Array tri; const size_t n = m.pos.size();
    pos.resize(int64_t(n)); normal.resize(int64_t(n)); tri.resize(int64_t(m.tri.size()));
    static_assert(sizeof(Vector3) == sizeof(V3), "The two have three float values.");
    std::memcpy(pos.ptrw(), m.pos.data(), n * sizeof(V3)); std::memcpy(normal.ptrw(), m.normal.data(), n * sizeof(V3));
    int32_t* t = tri.ptrw();                    // Godot has the corners clockwise.
    for (size_t i = 0; i < m.tri.size(); i += 3) { t[i] = int32_t(m.tri[i]); t[i + 1] = int32_t(m.tri[i + 2]); t[i + 2] = int32_t(m.tri[i + 1]); }
    Array a; a.resize(RenderingServer::ARRAY_MAX);
    if (!m.shade.empty()) {                     // The shader makes protected clay dark.
        PackedColorArray c; c.resize(int64_t(n)); Color* q = c.ptrw(); for (size_t i = 0; i < n; ++i) { const float v = 1 - float(m.shade[i]) / 255.f; q[i] = Color(v, v, v); }
        a[RenderingServer::ARRAY_COLOR] = c;
    }
    a[RenderingServer::ARRAY_VERTEX] = pos; a[RenderingServer::ARRAY_NORMAL] = normal; a[RenderingServer::ARRAY_INDEX] = tri;
    return a;
}
// The surface with not more than this number of triangles. 0: all triangles
occuclay::Mesh fewer(Clay& k, int64_t most, Dictionary& d) {
    occuclay::Inside in = k.inside(); occuclay::Mesh& m = in.mesh; const bool hollow = k.hollow.wall > 0, less = most > 0 && int64_t(m.tri.size() / 3) > most;
    if (hollow && less) m = k.mesh();           // A lower resolution has no space for the wall.
    d["closed"] = int64_t(hollow && !less ? in.closed : 0); d["full"] = hollow && less;
    if (most > 0 && int64_t(m.tri.size() / 3) > most) {
        Clay s(1); s.step = k.step; s.origin = k.origin; s.blocks = k.blocks;
        for (int i = 0; i < 8 && int64_t(m.tri.size() / 3) > most; ++i) { s.resample(s.step * std::max(1.1f, std::sqrt(float(m.tri.size() / 3) / float(most)) * 1.03f)); s.forget(); m = s.mesh(); }
    }
    if (m.tri.empty()) throw occuclay::Error("There is no clay.");
    return std::move(m);
}
constexpr int64_t kLargest = 256 << 20;         // Bytes of the data without compression
constexpr int kUpload = 30000;                  // Triangles that go to the graphics processor in one frame, or half of this number for new clay. If there is more, the next frame continues.
}

VrClay::VrClay() : clay_([] { const int n = OS::get_singleton() ? OS::get_singleton()->get_processor_count() : 4; return std::max(1, std::min(n / 2, 3)); }()) {   // Some processors stay free for the display.
    thread_ = std::thread([this] { loop(); });
}
VrClay::~VrClay() {
    { std::lock_guard<std::mutex> l(m_); stop_ = true; clay_.stop = true; }
    wake_.notify_all();
    thread_.join();
    clear_views();
}

// --- The thread of the clay ---

VrClay::Facts VrClay::facts() const {
    Facts f; f.can_undo = clay_.canUndo(); f.can_redo = clay_.canRedo(); f.empty = clay_.empty(); f.drawing = clay_.drawing(); f.step = clay_.step; f.triangles = clay_.triangles(); f.version = version_; f.hollow = clay_.hollow; f.mask = !clay_.mask.empty();
    return f;
}

void VrClay::loop() {
#ifdef __ANDROID__
    setpriority(PRIO_PROCESS, 0, 5);            // The frame rate has priority.
#endif
    std::unique_lock<std::mutex> l(m_);
    for (;;) {
        wake_.wait(l, [this] { return stop_ || look_ || !items_.empty(); });
        if (stop_) return;
        if (look_) {                            // The pointer. Only its last position is necessary.
            const V3 a = from_, d = to_; look_ = false; looking_ = true; l.unlock();
            V3 p, n; const bool hit = clay_.ray(a, d, p, n);
            l.lock(); looking_ = false; hit_ = hit; hit_at_ = p; hit_normal_ = n;
            if (items_.empty()) { idle_.notify_all(); continue; }
        }
        Item it = std::move(items_.front()); items_.pop_front();
        const occuclay::Hollow was = clay_.hollow;
        busy_ = true; running_ = it.name.utf8().get_data(); clay_.progress = 0;
        l.unlock();
        Dictionary r; std::string error; float touch = 1e9f; const auto start = std::chrono::steady_clock::now();
        try {
            if (it.stroke) { for (const Pose& p : it.poses) clay_.move(p); touch = clay_.touch(it.poses.back().at) - it.poses.back().radius; r = good(); }
            else r = it.job(clay_);
        } catch (const std::exception& e) { error = e.what(); if (error.empty()) error = "The command did not work."; }
        if (!error.empty()) r = fail(text(error));
        std::vector<occuclay::Piece> p = clay_.changed();
        r["ms"] = int64_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count());
        if (!p.empty() || !(clay_.hollow == was)) ++version_;
        Facts f = facts();
        if (!f.drawing) f.whole = clay_.bounds(f.lo, f.hi);
        l.lock();
        f.touch = touch;
        if (f.drawing) { f.lo = facts_.lo; f.hi = facts_.hi; f.whole = facts_.whole; }
        facts_ = f;
        for (auto& q : p) pieces_[q.key] = std::move(q);
        if (!it.stroke) results_.push_back({it.name, r});
        clay_.stop = false; busy_ = false; running_.clear();
        if (items_.empty()) idle_.notify_all();
    }
}

Dictionary VrClay::add(const String& name, Job job) {
    { std::lock_guard<std::mutex> l(m_); items_.push_back({name, std::move(job)}); }
    wake_.notify_one();
    return good();
}

void VrClay::wait() {
    { std::unique_lock<std::mutex> l(m_); idle_.wait(l, [this] { return items_.empty() && !busy_ && !look_ && !looking_; }); }
    poll();
}

// --- Commands ---

Dictionary VrClay::exec(const Dictionary& c) {
    const String cmd = c.get("cmd", "");        // For the log. These two come in each frame, so they have no signal.
    if (cmd != "point" && cmd != "stroke.move") emit_signal("command_started", cmd);
    const Dictionary r = run(c);
    if (!r["ok"]) emit_signal("command_failed", cmd, r["error"]);
    return r;
}

Dictionary VrClay::run(const Dictionary& c) {
    const String cmd = c.get("cmd", "");
    const auto num = [&](const char* k, double v) { return float(double(c.get(k, v))); };
    if (cmd == "stroke.move") {                 // It comes in each frame, so it has no result.
        Pose p; const Transform3D t = c.get("pose", Transform3D());
        p.at = v3(t.origin); p.turn = turnOf(t.basis); p.radius = num("radius", 1); p.strength = num("strength", 0);
        if (!std::isfinite(p.at.x + p.at.y + p.at.z + p.radius + p.strength) || p.radius <= 0) return fail("The position is not correct.");
        { std::lock_guard<std::mutex> l(m_);
          if (!items_.empty() && items_.back().stroke) {
              // The processor is too slow for each position. Join the last two, so that the clay does not come later and later.
              auto& q = items_.back().poses;
              if (q.size() >= 3) { p.strength += q.back().strength; q.back() = p; } else q.push_back(p);
          } else { Item i; i.name = cmd; i.stroke = true; i.poses = {p}; items_.push_back(std::move(i)); } }
        wake_.notify_one();
        return good();
    }
    if (cmd == "stroke.begin") {
        static const char* names[] = {"clay", "smooth", "inflate", "move", "flatten", "crease", "pinch", "twist", "mask"};
        static const char* tips[] = {"ball", "cube", "cylinder"};
        Stroke s; const String t = c.get("tool", "clay"), p = c.get("tip", "ball"); bool known = false;
        for (int i = 0; i < 9; ++i) if (t == names[i]) { s.tool = Tool(i); known = true; }
        if (!known) return fail("The tool is not known: " + t);
        for (int i = 0; i < 3; ++i) if (p == tips[i]) s.tip = Tip(i);
        s.reverse = c.get("reverse", false); s.mirror = c.get("mirror", false); s.mirror_x = num("mirror_x", 0);
        return add(cmd, [s](Clay& k) { k.begin(s); return good(); });
    }
    if (cmd == "stroke.end") return add(cmd, [](Clay& k) { k.end(); return good(); });
    if (cmd == "cancel") { std::lock_guard<std::mutex> l(m_); if (busy_ && running_ != "stroke.move") clay_.stop = true; return good(); }
    if (cmd == "undo") return add(cmd, [](Clay& k) { return k.undo() ? good() : fail("There is no step to undo."); });
    if (cmd == "redo") return add(cmd, [](Clay& k) { return k.redo() ? good() : fail("There is no step to do again."); });
    if (cmd == "clear") {                       // New clay with this step
        const float s = num("step", 1);
        if (!(s > 0)) return fail("The step must be more than 0.");
        return add(cmd, [s](Clay& k) { k.clear(); k.step = s; k.origin = V3(); return good(); });
    }
    if (cmd == "ball") { const V3 p = v3(c.get("center", Vector3())); const float r = num("radius", 10); return add(cmd, [p, r](Clay& k) { if (!(r > 0) || r / k.step > 400) throw occuclay::Error("The ball is too large for this resolution."); k.ball(p, r); return good(); }); }
    if (cmd == "solid") {                       // Godot has the corners of a triangle in the opposite sequence. Here, the sequence has no effect.
        const PackedVector3Array f = c.get("faces", PackedVector3Array()); const String how = c.get("how", "add"); const float gap = num("gap", 0), mx = num("mirror_x", 0); const bool mirror = c.get("mirror", false), protect = c.get("protect", false), masked = c.get("masked", false);
        if (f.size() < 12) return fail("The solid has no surface.");
        return add(cmd, [=](Clay& k) {
            std::vector<V3> p(static_cast<size_t>(f.size())); const Vector3* q = f.ptr();
            for (size_t i = 0; i < p.size(); ++i) p[i] = {float(q[i].x), float(q[i].y), float(q[i].z)};
            std::vector<std::vector<V3>> all{p}; if (mirror) { for (V3& o : p) o.x = 2 * mx - o.x; all.push_back(std::move(p)); }
            k.solid(all, how == "cut" ? Join::Cut : how == "common" ? Join::Common : Join::Add, gap, protect, masked);
            return good();
        });
    }
    if (cmd == "cut") { const V3 p = v3(c.get("point", Vector3())), n = v3(c.get("normal", Vector3(0, 0, 1))); return add(cmd, [p, n](Clay& k) { k.cut(p, n); return good(); }); }
    if (cmd == "smooth") { const int n = std::max(1, std::min(20, int(num("times", 2)))); return add(cmd, [n](Clay& k) { k.smoothAll(n); return good(); }); }
    if (cmd == "resolution") { const float s = num("step", 1); return add(cmd, [s](Clay& k) { k.resample(s); return good(); }); }
    if (cmd == "place") {
        const Transform3D t = c.get("transform", Transform3D()); const float s = float(t.basis.get_scale().x); const occuclay::M3 b = turnOf(t.basis); const V3 o = v3(t.origin);
        return add(cmd, [=](Clay& k) { k.place(b, o, s); return good(); });
    }
    if (cmd == "point") {                       // It comes in each frame, so it has no result. get_state() has the position.
        const V3 a = v3(c.get("from", Vector3())), b = v3(c.get("direction", Vector3()));
        if (!std::isfinite(a.x + a.y + a.z + b.x + b.y + b.z)) return fail("The position is not correct.");
        { std::lock_guard<std::mutex> l(m_); from_ = a; to_ = b; look_ = true; }
        wake_.notify_one();
        return good();
    }
    if (cmd == "mask.invert") return add(cmd, [](Clay& k) { k.invertMask(); return good(); });
    if (cmd == "mask.clear") return add(cmd, [](Clay& k) { k.clearMask(); return good(); });
    if (cmd == "mask.grow") { const int n = std::max(1, std::min(32, int(num("steps", 3)))); return add(cmd, [n](Clay& k) { k.growMask(n); return good(); }); }
    if (cmd == "hollow") { const float w = num("wall", 0); return add(cmd, [w](Clay& k) { occuclay::Hollow h = k.hollow; h.wall = w; k.setHollow(h); return good(); }); }
    if (cmd == "hole") {
        const occuclay::Hole q{v3(c.get("point", Vector3())), v3(Vector3(c.get("direction", Vector3(0, 0, -1))).normalized()), num("radius", 1)};
        return add(cmd, [q](Clay& k) { occuclay::Hollow h = k.hollow; if (!(h.wall > 0)) throw occuclay::Error("Make the sculpture hollow first."); h.holes.push_back(q); k.setHollow(h); return good(); });
    }
    if (cmd == "hole.remove") { const int n = int(num("number", -1)); return add(cmd, [n](Clay& k) { occuclay::Hollow h = k.hollow; if (n < 0 || size_t(n) >= h.holes.size()) throw occuclay::Error("The opening does not exist."); h.holes.erase(h.holes.begin() + n); k.setHollow(h); return good(); }); }
    if (cmd == "inside") { const size_t most = size_t(std::max(0.f, num("most", 0))); return add(cmd, [this, most](Clay& k) {
        occuclay::Inside i = k.inside(); occuclay::thin(i.mesh, most); Dictionary d = good();
        d["closed"] = int64_t(i.closed); d["unused"] = int64_t(i.unused); d["space"] = i.empty; d["version"] = int64_t(version_);
        if (!i.mesh.tri.empty()) d["mesh"] = arrays(i.mesh);
        return d;
    }); }
    if (cmd == "loose") return add(cmd, [](Clay& k) { const size_t n = k.removeLoose(); Dictionary d = good(); d["count"] = int64_t(n); return d; });
    if (cmd == "load") {                        // The text from "data"
        const String s = c.get("data", "");
        return add(cmd, [s](Clay& k) {
            const PackedByteArray a = Marshalls::get_singleton()->base64_to_raw(s);
            if (a.size() < 9) throw occuclay::Error("The data of the sculpture is damaged.");
            const int64_t n = a.decode_s64(0);
            if (n < 32 || n > kLargest) throw occuclay::Error("The data of the sculpture is damaged.");
            const PackedByteArray d = a.slice(8).decompress(n, FileAccess::COMPRESSION_ZSTD);
            if (d.size() != n) throw occuclay::Error("The data of the sculpture is damaged.");
            k.load(d.ptr(), size_t(n));
            return good();
        });
    }
    if (cmd == "data") {                        // The result has the text for the part file.
        return add(cmd, [this](Clay& k) {
            const std::vector<uint8_t> v = k.save();
            if (int64_t(v.size()) > kLargest) throw occuclay::Error("The sculpture is too large for a file. Use a lower resolution.");
            PackedByteArray a; a.resize(int64_t(v.size())); std::memcpy(a.ptrw(), v.data(), v.size());
            PackedByteArray o; o.resize(8); o.encode_s64(0, int64_t(v.size())); o.append_array(a.compress(FileAccess::COMPRESSION_ZSTD));
            Dictionary d = good(); d["format"] = int64_t(k.format()); d["data"] = Marshalls::get_singleton()->raw_to_base64(o); d["version"] = int64_t(version_);
            return d;
        });
    }
    if (cmd == "write") {                       // A PLY file with all triangles. most: a lower resolution, if there are too many triangles
        const std::string path = String(c.get("path", "")).utf8().get_data(); const int64_t most = int64_t(num("most", 0));
        return add(cmd, [path, most](Clay& k) {
            Dictionary d = good(); const occuclay::Mesh m = fewer(k, most, d);
            occuclay::writePly(m, path);
            d["triangles"] = int64_t(m.tri.size() / 3);
            return d;
        });
    }
    if (cmd == "mesh") {                        // The common format of the mesh tools: each point one time, and the corners counterclockwise from outside
        const int64_t most = int64_t(num("most", 0));
        return add(cmd, [most](Clay& k) {
            Dictionary d = good(); const occuclay::Mesh m = fewer(k, most, d); PackedVector3Array p; PackedInt32Array n, c;
            p.resize(int64_t(m.pos.size())); std::memcpy(p.ptrw(), m.pos.data(), m.pos.size() * sizeof(V3));
            n.resize(int64_t(m.tri.size() / 3)); n.fill(3); c.resize(int64_t(m.tri.size())); std::memcpy(c.ptrw(), m.tri.data(), m.tri.size() * 4);
            d["points"] = p; d["sizes"] = n; d["corners"] = c; return d;
        });
    }
    if (cmd == "combine") {                     // The final combination. parts: {id, path (PLY), solid, how}. The clay of this node has no effect on it.
        std::vector<occuclay::Part> parts; std::vector<std::string> paths; const Array l = c.get("parts", Array()); const String folder = c.get("folder", ""); const bool shown = c.get("show", false); const size_t most = size_t(std::max(0.f, num("most", 0)));
        for (int64_t i = 0; i < l.size(); ++i) {
            const Dictionary q = l[i]; const String how = q.get("how", ""); occuclay::Part p; p.id = int(q.get("id", 0)); p.solid = q.get("solid", true); p.separate = how == ""; p.how = how == "cut" ? Join::Cut : how == "common" ? Join::Common : Join::Add;
            parts.push_back(std::move(p)); paths.push_back(String(q.get("path", "")).utf8().get_data());
        }
        const std::string to = folder.utf8().get_data();
        return add(cmd, [parts, paths, to, shown, most](Clay& k) {
            std::vector<occuclay::Part> p = parts;
            for (size_t i = 0; i < p.size(); ++i) p[i].mesh = occuclay::readPly(paths[i]);
            occuclay::Combination r = occuclay::combine(p, k.stop, k.progress);
            Array objects; int n = 0;
            size_t all = 0; for (const occuclay::Object& o : r.objects) { if (o.changed) all += o.mesh.tri.size() / 3; else for (const auto& q : p) if (q.id == o.parts[0]) all += q.mesh.tri.size() / 3; }
            for (occuclay::Object& o : r.objects) {
                Dictionary d; Array ids; for (int i : o.parts) ids.push_back(i);
                d["parts"] = ids; d["changed"] = o.changed;
                if (!o.changed) for (const auto& q : p) if (q.id == o.parts[0]) o.mesh = q.mesh;
                d["triangles"] = int64_t(o.mesh.tri.size() / 3);
                if (o.changed && !to.empty()) { const std::string path = to + "/occucad_object_" + std::to_string(n++) + ".ply"; occuclay::writePly(o.mesh, path); d["path"] = text(path); }
                if (shown) { if (all > most) occuclay::thin(o.mesh, size_t(double(most) * double(o.mesh.tri.size() / 3) / double(all))); occuclay::sharpNormals(o.mesh, 35); d["mesh"] = arrays(o.mesh); }
                objects.push_back(d);
            }
            Array unused; for (int i : r.unused) unused.push_back(i);
            Dictionary d = good(); d["objects"] = objects; d["unused"] = unused; return d;
        });
    }
    return fail("This command is not known: " + cmd);
}

Dictionary VrClay::get_state() {
    std::lock_guard<std::mutex> l(m_);
    Dictionary d; const Facts& f = facts_;
    bool slow = false; for (const Item& i : items_) slow |= !i.stroke;
    d["busy"] = busy_ || !items_.empty(); d["waiting"] = slow; d["command"] = text(running_); d["progress"] = double(clay_.progress);
    d["can_undo"] = f.can_undo; d["can_redo"] = f.can_redo; d["empty"] = f.empty; d["step"] = f.step; d["triangles"] = int64_t(f.triangles); d["touch"] = f.touch; d["version"] = int64_t(f.version);
    Array holes; for (const occuclay::Hole& h : f.hollow.holes) { Dictionary q; q["point"] = g3(h.at); q["direction"] = g3(h.into); q["radius"] = h.radius; holes.push_back(q); }
    d["mask"] = f.mask; d["wall"] = f.hollow.wall; d["holes"] = holes; d["hit"] = hit_; d["point"] = g3(hit_at_); d["normal"] = g3(hit_normal_);
    d["box"] = f.whole ? AABB(g3(f.lo), g3(f.hi - f.lo)) : AABB();
    return d;
}

// --- Display ---

void VrClay::clear_views() {
    RenderingServer* rs = RenderingServer::get_singleton();
    if (rs) for (auto& v : views_) remove(v.second);
    views_.clear();
}

void VrClay::remove(View& v) {
    RenderingServer* rs = RenderingServer::get_singleton();
    rs->free_rid(v.instance);
    for (RID m : v.mesh) rs->free_rid(m);
}

void VrClay::show(const occuclay::Piece& p) {
    RenderingServer* rs = RenderingServer::get_singleton();
    const auto it = views_.find(p.key);
    if (p.mesh.tri.empty()) { if (it != views_.end()) { remove(it->second); views_.erase(it); } return; }
    View v;
    if (it != views_.end()) { v = it->second; for (RID m : v.mesh) rs->mesh_clear(m); }
    else {
        for (RID& m : v.mesh) m = rs->mesh_create();
        v.instance = rs->instance_create();
        rs->instance_set_base(v.instance, v.mesh[0]);
        rs->instance_geometry_set_cast_shadows_setting(v.instance, RenderingServer::SHADOW_CASTING_SETTING_OFF);
        if (is_inside_tree()) { rs->instance_set_scenario(v.instance, get_world_3d()->get_scenario()); rs->instance_set_transform(v.instance, get_global_transform()); }
        rs->instance_set_visible(v.instance, is_visible_in_tree());
        if (material_.is_valid()) rs->instance_geometry_set_material_override(v.instance, material_->get_rid());
    }
    for (int l = 0; l < occuclay::kLevels; ++l) {
        const occuclay::Mesh& m = l ? p.less[l - 1] : p.mesh;
        v.triangles[l] = m.tri.size() / 3;
        if (!m.tri.empty()) rs->mesh_add_surface_from_arrays(v.mesh[l], RenderingServer::PRIMITIVE_TRIANGLES, arrays(m));
    }
    if (!v.triangles[v.level]) { v.level = 0; rs->instance_set_base(v.instance, v.mesh[0]); }
    v.lo = v.hi = p.mesh.pos[0];
    for (V3 q : p.mesh.pos) { v.lo = {std::min(v.lo.x, q.x), std::min(v.lo.y, q.y), std::min(v.lo.z, q.z)}; v.hi = {std::max(v.hi.x, q.x), std::max(v.hi.y, q.y), std::max(v.hi.z, q.z)}; }
    views_[p.key] = v;
}

int64_t VrClay::look(const Vector3& eye, const Vector3& forward, int64_t most) {
    if (!is_visible_in_tree() || views_.empty()) return 0;
    const Transform3D t = get_global_transform().affine_inverse(); const Vector3 f = t.basis.xform(forward);
    if (!eye.is_finite() || !f.is_finite() || f.is_zero_approx()) return 0;
    float step; { std::lock_guard<std::mutex> l(m_); step = facts_.step; }
    std::vector<occuclay::Group> g; std::vector<View*> v; g.reserve(views_.size()); v.reserve(views_.size());
    for (auto& q : views_) { occuclay::Group a{q.second.lo, q.second.hi, {}, q.second.level}; std::copy(std::begin(q.second.triangles), std::end(q.second.triangles), a.triangles); g.push_back(a); v.push_back(&q.second); }
    const size_t all = occuclay::chooseLevels(g, v3(t.xform(eye)), v3(f.normalized()), step, size_t(std::max<int64_t>(0, most)));
    for (size_t i = 0; i < g.size(); ++i) if (g[i].level != v[i]->level) { v[i]->level = g[i].level; RenderingServer::get_singleton()->instance_set_base(v[i]->instance, v[i]->mesh[g[i].level]); }
    return int64_t(all);
}

void VrClay::set_material(const Ref<Material>& m) {
    material_ = m;
    RenderingServer* rs = RenderingServer::get_singleton();
    for (auto& v : views_) rs->instance_geometry_set_material_override(v.second.instance, m.is_valid() ? m->get_rid() : RID());
}

void VrClay::poll() {
    std::vector<occuclay::Piece> now; std::deque<std::pair<String, Dictionary>> done;
    {
        std::lock_guard<std::mutex> l(m_);
        size_t n = 0;
        for (auto it = pieces_.begin(); it != pieces_.end() && n < kUpload * 3;) { n += it->second.mesh.tri.size() * (views_.count(it->first) ? 1 : 2); now.push_back(std::move(it->second)); it = pieces_.erase(it); }
        done.swap(results_);
    }
    for (const auto& p : now) show(p);
    for (const auto& r : done) {
        if (!r.second["ok"]) emit_signal("command_failed", r.first, r.second["error"]);
        emit_signal("finished", r.first, r.second);
    }
}

void VrClay::_notification(int what) {
    RenderingServer* rs = RenderingServer::get_singleton();
    switch (what) {
        case NOTIFICATION_ENTER_TREE: set_notify_transform(true); set_process_internal(true); for (auto& v : views_) rs->instance_set_scenario(v.second.instance, get_world_3d()->get_scenario()); break;
        case NOTIFICATION_EXIT_TREE: for (auto& v : views_) rs->instance_set_scenario(v.second.instance, RID()); break;
        case NOTIFICATION_TRANSFORM_CHANGED: for (auto& v : views_) rs->instance_set_transform(v.second.instance, get_global_transform()); break;
        case NOTIFICATION_VISIBILITY_CHANGED: for (auto& v : views_) rs->instance_set_visible(v.second.instance, is_visible_in_tree()); break;
        case NOTIFICATION_INTERNAL_PROCESS: poll(); break;
        default: break;
    }
}

void VrClay::_bind_methods() {
    ClassDB::bind_method(D_METHOD("exec", "command"), &VrClay::exec);
    ClassDB::bind_method(D_METHOD("get_state"), &VrClay::get_state);
    ClassDB::bind_method(D_METHOD("look", "eye", "forward", "most"), &VrClay::look);
    ClassDB::bind_method(D_METHOD("wait"), &VrClay::wait);
    ClassDB::bind_method(D_METHOD("set_material", "material"), &VrClay::set_material);
    ClassDB::bind_method(D_METHOD("get_material"), &VrClay::get_material);
    ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "material", PROPERTY_HINT_RESOURCE_TYPE, "Material"), "set_material", "get_material");
    ADD_SIGNAL(MethodInfo("command_started", PropertyInfo(Variant::STRING, "name")));
    ADD_SIGNAL(MethodInfo("command_failed", PropertyInfo(Variant::STRING, "name"), PropertyInfo(Variant::STRING, "error")));
    ADD_SIGNAL(MethodInfo("finished", PropertyInfo(Variant::STRING, "command"), PropertyInfo(Variant::DICTIONARY, "result")));
}
}

extern "C" GDExtensionBool GDE_EXPORT occuclay_init(GDExtensionInterfaceGetProcAddress get, GDExtensionClassLibraryPtr lib, GDExtensionInitialization* init) {
    godot::GDExtensionBinding::InitObject o(get, lib, init);
    o.register_initializer([](godot::ModuleInitializationLevel l) { if (l == godot::MODULE_INITIALIZATION_LEVEL_SCENE) GDREGISTER_CLASS(godot::VrClay); });
    o.register_terminator([](godot::ModuleInitializationLevel) {});
    o.set_minimum_library_initialization_level(godot::MODULE_INITIALIZATION_LEVEL_SCENE);
    return o.init();
}
