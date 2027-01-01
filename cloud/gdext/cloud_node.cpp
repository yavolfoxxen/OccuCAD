// SPDX-License-Identifier: LGPL-2.1-or-later
#include "cloud_node.h"
#include <gdextension_interface.h>
#include <godot_cpp/classes/camera3d.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/classes/world3d.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/godot.hpp>
#include <cstring>
using occucloud::Affine;
using occucloud::Cloud;
using occucloud::D3;
using occucloud::FitResult;
using occucloud::Mode;
using occucloud::Task;
using occucloud::V3;
namespace godot {
namespace {
D3 d3(const Variant& v) { const Vector3 p = v; return {p.x, p.y, p.z}; }
Vector3 v3(D3 p) { return Vector3(real_t(p.x), real_t(p.y), real_t(p.z)); }
String text(const std::string& s) { return String::utf8(s.c_str(), int64_t(s.size())); }
Dictionary fail(const String& e) { Dictionary d; d["ok"] = false; d["error"] = e; return d; }
Dictionary good() { Dictionary d; d["ok"] = true; return d; }
Dictionary found(size_t n) { Dictionary d = good(); d["count"] = int64_t(n); return d; }
Dictionary loaded(const occucloud::LoadInfo& i, const Cloud& k) {
    Dictionary d = found(k.size());
    d["format"] = text(i.format); d["unit"] = text(i.unit); d["unit_known"] = i.unit_known; d["in_file"] = int64_t(i.in_file); d["step"] = int64_t(i.step); d["note"] = text(i.note); d["area"] = i.area;
    return d;
}
Affine affine(const Transform3D& t) {
    Affine a;
    for (int i = 0; i < 3; ++i) a.m[i] = {t.basis.rows[i].x, t.basis.rows[i].y, t.basis.rows[i].z};
    a.t = {t.origin.x, t.origin.y, t.origin.z};
    return a;
}
Dictionary fitted(const FitResult& f) {
    Dictionary d = good();
    d["shape"] = text(f.shape); d["point"] = v3(f.point); d["direction"] = v3(f.dir); d["radius"] = f.radius; d["length"] = f.length;
    d["rms"] = f.rms; d["used"] = int64_t(f.used); d["given"] = int64_t(f.given);
    return d;
}
Mode modeOf(const Dictionary& c, const char* usual) {
    const String m = c.get("mode", usual);
    if (m == "add") return Mode::Add;
    if (m == "remove") return Mode::Remove;
    if (m == "replace") return Mode::Replace;
    throw occucloud::Error("The mode must be add, remove or replace.");
}
}

VrCloud::VrCloud() {
    // Some processors stay free for the display.
    const int n = OS::get_singleton() ? OS::get_singleton()->get_processor_count() : 4;
    task_.threads = std::max(1, std::min(n / 2, 4));
}
VrCloud::~VrCloud() {
    task_.stop = true;
    if (worker_.joinable()) worker_.join();
    clear_display();
    if (RenderingServer* rs = RenderingServer::get_singleton()) for (RID& m : materials_) rs->free_rid(m);
}

// --- Commands ---

Dictionary VrCloud::start(const String& name, Job job) {
    busy_ = true;
    done_ = false;
    job_name_ = name;
    task_.stop = false;
    task_.range(0.f, 1.f);
    told_ = -1;
    worker_ = std::thread([this, job] {
        error_.clear();
        try { result_ = job(cloud_, task_); }
        catch (const std::exception& e) { error_ = e.what(); if (error_.empty()) error_ = "The command did not work."; }
        done_ = true;
    });
    Dictionary d = good();
    d["started"] = true;
    return d;
}

void VrCloud::finish() {
    worker_.join();
    busy_ = false;
    const Dictionary r = error_.empty() ? result_ : fail(text(error_));
    result_ = Dictionary();
    if (job_name_ == "load" && error_.empty()) restart_display();
    changed_ = true;
    if (!r["ok"]) emit_signal("command_failed", job_name_, r["error"]);
    emit_signal("finished", job_name_, r);
}

Dictionary VrCloud::exec(const Dictionary& c) {
    const String cmd = c.get("cmd", "");        // For the log. These commands come in each frame, or they only read the scan, so they have no signal.
    if (cmd != "pick" && cmd != "clip" && cmd != "bounds") emit_signal("command_started", cmd);
    const Dictionary r = run(c);
    if (!r["ok"]) emit_signal("command_failed", cmd, r["error"]);
    return r;
}

Dictionary VrCloud::run(const Dictionary& c) {
    const String cmd = c.get("cmd", "");
    if (cmd == "cancel") { if (busy_) task_.stop = true; return good(); }
    if (busy_) return fail("Wait until the last command is complete, or cancel it.");
    if (cmd != "load" && cmd != "test.make" && cloud_.size() == 0) return fail("Open a scan first.");
    const auto num = [&](const char* k, double v) { return double(c.get(k, v)); };
    try {
        // Slow commands. They operate on a second thread.
        if (cmd == "load") {
            const String p = c.get("path", "");
            const std::string path = p.utf8().get_data();
            occucloud::LoadOptions o;
            o.unit = String(c.get("unit", "auto")).utf8().get_data();
            o.max_points = size_t(std::max(1000.0, num("max_points", 5000000)));
            if (c.has("origin")) {
                const Array a = c["origin"];
                if (a.size() != 3) return fail("The origin must have three numbers.");
                o.origin = {double(a[0]), double(a[1]), double(a[2])};
                if (!std::isfinite(o.origin.x + o.origin.y + o.origin.z)) return fail("The origin must have three numbers.");
                o.has_origin = true;
            }
            return start(cmd, [this, path, p, o](Cloud& k, Task& t) {
                const Dictionary d = loaded(k.load(path, o, t), k);
                path_ = p;
                return d;
            });
        }
        if (cmd == "load.area") {      // The result comes as the result of "load".
            const String p = c.get("path", path_);
            if (p.is_empty() || cloud_.info.format.empty()) return fail("Open a file first.");
            const std::string path = p.utf8().get_data();
            const AABB b = AABB(c.get("box", AABB())).abs();
            const size_t most = size_t(std::max(1000.0, num("max_points", 5000000)));
            return start("load", [this, path, p, b, most](Cloud& k, Task& t) {
                const Dictionary d = loaded(k.loadArea(path, d3(b.position), d3(b.get_end()), most, t), k);
                path_ = p;
                return d;
            });
        }
        if (cmd == "test.make") {      // An artificial scan for tests of the display
            const int n = int(num("count", 100000));
            return start("load", [n](Cloud& k, Task& t) {
                std::vector<V3> p(static_cast<size_t>(std::max(1000, n)));
                std::vector<occucloud::Color> q(p.size());
                uint32_t r = 1;
                const auto next = [&r] { r = r * 1664525u + 1013904223u; return float(r >> 8) / 16777216.f; };
                for (size_t i = 0; i < p.size(); ++i) {    // A wave on a ball: all blocks have points and a different direction.
                    const float z = next() * 2 - 1, a = next() * 6.2831853f, s = std::sqrt(1 - z * z), l = 100 + 6 * std::sin(a * 6) * std::sin(z * 9);
                    p[i] = {l * s * std::cos(a), l * s * std::sin(a), l * z};
                    const float b = 0.55f + 0.45f * std::sin(a * 6) * std::sin(z * 9);
                    q[i] = {uint8_t(90 + 160 * b), uint8_t(120 + 90 * b), uint8_t(220 - 120 * b)};
                }
                k.set(std::move(p), std::move(q), t);
                return found(k.size());
            });
        }
        if (cmd == "save") {
            const std::string path = String(c.get("path", "")).utf8().get_data();
            return start(cmd, [path](Cloud& k, Task& t) { k.save(path, t); return found(k.alive()); });
        }
        const auto slow = [&](auto f) { return start(cmd, [f](Cloud& k, Task& t) { return found(f(k, t)); }); };
        if (cmd == "mark.outliers") { const int k = int(num("k", 8)); const double n = num("n", 6); const Mode m = modeOf(c, "replace"); return slow([=](Cloud& a, Task& t) { return a.markOutliers(k, n, m, t); }); }
        if (cmd == "mark.small_groups") { const double q = num("cell", 0); const size_t n = size_t(std::max(0.0, num("min_points", 0))); const Mode m = modeOf(c, "replace"); return slow([=](Cloud& a, Task& t) { return a.markSmallGroups(q, n, m, t); }); }
        if (cmd == "mark.clean") return slow([](Cloud& a, Task& t) { return a.markClean(t); });
        if (cmd == "mark.plane") {
            const double q = num("tolerance", 0); const Mode m = modeOf(c, "replace");
            return start(cmd, [=](Cloud& a, Task& t) { FitResult f; const size_t n = a.markPlane(q, m, t, &f); Dictionary d = fitted(f); d["count"] = int64_t(n); return d; });
        }
        if (cmd == "downsample") { const double q = num("cell", 0); return slow([=](Cloud& a, Task& t) { return a.downsample(q, t); }); }
        if (cmd == "smooth") { const double q = num("radius", 0); return slow([=](Cloud& a, Task& t) { a.smooth(q, t); return a.alive(); }); }
        if (cmd == "select.grow") { const D3 p = d3(c.get("point", Vector3())); const double q = num("distance", 0); const Mode m = modeOf(c, "add"); return slow([=](Cloud& a, Task& t) { a.grow(p, q, m, t); return a.selected(); }); }
        if (cmd == "compare") {        // Godot has the corners of a triangle in the opposite sequence.
            const PackedVector3Array f = c.get("faces", PackedVector3Array());
            const double range = num("range", 0);
            const int most = int(num("threads", 0));
            return start(cmd, [f, range, most](Cloud& a, Task& t) {
                struct Few { Task& t; int was; ~Few() { t.threads = was; } } few{t, t.threads};
                if (most > 0) t.threads = std::min(most, t.threads);
                std::vector<V3> p(size_t(f.size()));
                for (int64_t i = 0; i < f.size(); ++i) { const int64_t j = i % 3 == 1 ? i + 1 : i % 3 == 2 ? i - 1 : i; const Vector3 v = f[std::min(j, int64_t(f.size()) - 1)]; p[size_t(i)] = {float(v.x), float(v.y), float(v.z)}; }
                const occucloud::Comparison r = a.compare(p, t, range);
                Dictionary d = found(r.count);
                d["outside"] = r.outside; d["inside"] = r.inside; d["outside_at"] = v3(r.outside_at); d["inside_at"] = v3(r.inside_at);
                d["usual"] = r.usual; d["mean"] = r.mean; d["range"] = r.range;
                return d;
            });
        }
        if (cmd == "level") { const bool at = c.has("point"); const D3 p = d3(c.get("point", Vector3())); return start(cmd, [=](Cloud& a, Task& t) { return fitted(a.level(t, at ? &p : nullptr)); }); }
        if (cmd == "front") { const bool at = c.has("point"); const D3 p = d3(c.get("point", Vector3())); return start(cmd, [=](Cloud& a, Task& t) { return fitted(a.front(t, at ? &p : nullptr)); }); }
        if (cmd == "fit") { const std::string s = String(c.get("shape", "plane")).utf8().get_data(); const double q = num("tolerance", 0); const bool at = c.has("point"); const D3 p = d3(c.get("point", Vector3())); return start(cmd, [=](Cloud& a, Task& t) { return fitted(at ? a.fitAt(s, p, q, t) : a.fit(s, q, t)); }); }

        if (cmd == "surface") {
            occucloud::SurfaceOptions o;
            o.detail = int(num("detail", 128)); o.flat = c.get("flat", false);
            return start(cmd, [this, o](Cloud& a, Task& t) {
                const occucloud::Skin f = a.surface(o, t);
                const std::vector<V3> n = f.normals();
                PackedVector3Array p, q, faces; PackedColorArray k; PackedInt32Array i;
                p.resize(int64_t(f.pos.size())); q.resize(p.size()); k.resize(p.size()); i.resize(int64_t(f.tri.size())); faces.resize(i.size());
                Vector3 *pw = p.ptrw(), *qw = q.ptrw(), *fw = faces.ptrw(); Color* kw = k.ptrw(); int32_t* iw = i.ptrw();
                for (size_t j = 0; j < f.pos.size(); ++j) { pw[j] = v3(f.pos[j]); qw[j] = v3(n[j]); kw[j] = f.away[j] > f.limit ? Color(1.0f, 0.48f, 0.1f) : Color(0.72f, 0.76f, 0.8f); }
                for (size_t j = 0; j < f.tri.size(); ++j) { fw[j] = pw[f.tri[j]]; iw[j] = int32_t(f.tri[j - j % 3 + (3 - j % 3) % 3]); }   // Godot has the opposite sequence.
                faces_ = faces;
                Dictionary d = found(f.tri.size() / 3);
                d["points"] = p; d["normals"] = q; d["colors"] = k; d["indices"] = i;
                d["step"] = f.step; d["area"] = f.area; d["empty"] = f.empty; d["volume"] = f.volume; d["pieces"] = int64_t(f.pieces);
                return d;
            });
        }

        // Fast commands
        if (cmd == "surface.faces") {
            Dictionary d = found(size_t(faces_.size() / 3));
            d["faces"] = faces_;
            return d;
        }
        if (cmd == "surface.clear") { faces_ = PackedVector3Array(); return good(); }
        if (cmd == "fit.flat") {
            const PackedVector2Array a = c.get("points", PackedVector2Array());
            std::vector<V3> p(static_cast<size_t>(a.size()));
            const Vector2* r = a.ptr();
            for (size_t i = 0; i < p.size(); ++i) p[i] = {float(r[i].x), float(r[i].y), 0};
            const Vector2 at = c.get("at", Vector2());
            occucloud::FlatFit f;
            if (!occucloud::fitFlat(p, at.x, at.y, num("reach", cloud_.spacing() * 5), String(c.get("shape", "line")).utf8().get_data(), cloud_.spacing(), f)) return fail("There is no such shape here.");
            const auto flat = [](const D3& q) { return Vector2(real_t(q.x), real_t(q.y)); };
            Dictionary d = good();
            d["shape"] = text(f.shape); d["a"] = flat(f.a); d["b"] = flat(f.b); d["center"] = flat(f.center); d["radius"] = f.radius;
            d["start"] = f.start; d["span"] = f.span; d["rms"] = f.rms; d["used"] = int64_t(f.used);
            return d;
        }
        changed_ = true;
        if (cmd == "group.begin") { cloud_.begin(); return good(); }
        if (cmd == "group.end") { cloud_.end(); return good(); }
        if (cmd == "compare.range") { cloud_.compareRange(num("range", 0)); return good(); }
        if (cmd == "compare.off") { cloud_.compareOff(); return good(); }
        if (cmd == "undo") return cloud_.undo() ? good() : fail("There is no step to undo.");
        if (cmd == "redo") return cloud_.redo() ? good() : fail("There is no step to do again.");
        if (cmd == "select.sphere") {
            const D3 a = d3(c.get("center", Vector3())), b = c.has("to") ? d3(c["to"]) : a;
            cloud_.sphere(a, b, num("radius", 1), modeOf(c, "add"));
            return found(cloud_.selected());
        }
        if (cmd == "select.box") {
            const Transform3D t = c.get("transform", Transform3D());
            cloud_.box(affine(t.affine_inverse()), d3(Vector3(c.get("size", Vector3(1, 1, 1))) * 0.5), modeOf(c, "replace"));
            return found(cloud_.selected());
        }
        if (cmd == "select.half") { cloud_.half(d3(c.get("point", Vector3())), d3(c.get("normal", Vector3(0, 0, 1))), modeOf(c, "replace")); return found(cloud_.selected()); }
        if (cmd == "select.class") {
            const Array a = c.get("classes", Array());
            std::vector<int> l;
            for (int64_t i = 0; i < a.size(); ++i) l.push_back(int(a[i]));
            cloud_.classes(l, modeOf(c, "replace"));
            return found(cloud_.selected());
        }
        if (cmd == "select.invert") { cloud_.invert(); return found(cloud_.selected()); }
        if (cmd == "select.clear") { cloud_.clearSelection(); return good(); }
        if (cmd == "delete") { const size_t n = cloud_.erase(); return n ? found(n) : fail("Select the points to delete."); }
        if (cmd == "keep") return found(cloud_.keep());
        if (cmd == "transform") { cloud_.transform(affine(c.get("transform", Transform3D()))); return good(); }
        if (cmd == "unit") { cloud_.setUnit(String(c.get("unit", "mm")).utf8().get_data()); return good(); }
        if (cmd == "clip") {
            const bool on = c.get("on", true);
            const Vector3 point = c.get("point", Vector3());
            const Vector3 normal = Vector3(c.get("normal", Vector3(0, 0, 1))).normalized();
            cloud_.clip(on, d3(point), d3(normal));
            uniforms();
            return good();
        }
        changed_ = false;
        if (cmd == "slice") {
            const std::vector<V3> p = cloud_.slice(d3(c.get("point", Vector3())), d3(c.get("normal", Vector3(0, 0, 1))), num("thickness", cloud_.spacing() * 2), size_t(std::max(10.0, num("max_points", 20000))));
            PackedVector3Array o;
            o.resize(int64_t(p.size()));
            Vector3* w = o.ptrw();
            for (size_t i = 0; i < p.size(); ++i) w[i] = v3(p[i]);
            Dictionary d = found(p.size());
            d["points"] = o;
            return d;
        }
        if (cmd == "pick") {
            D3 hit;
            if (!cloud_.pick(d3(c.get("from", Vector3())), d3(c.get("direction", Vector3(0, 0, -1))), num("angle", 0.02), hit)) return fail("There is no point here.");
            Dictionary d = good();
            d["point"] = v3(hit);
            return d;
        }
        if (cmd == "bounds") {
            D3 lo, hi;
            cloud_.bounds(lo, hi, bool(c.get("selected", false)));
            Dictionary d = good();
            d["box"] = AABB(v3(lo), v3(hi - lo));
            return d;
        }
        if (cmd == "classes") {
            Dictionary d = good(), k;
            for (const auto& p : cloud_.classCounts()) k[p.first] = int64_t(p.second);
            d["classes"] = k;
            return d;
        }
    } catch (const std::exception& e) { return fail(text(e.what())); }
    return fail("This command is not known: " + cmd);
}

Dictionary VrCloud::get_state() const {
    Dictionary d;
    d["busy"] = busy_;
    d["command"] = busy_ ? job_name_ : String();
    d["progress"] = busy_ ? double(task_.progress) : 1.0;
    if (busy_) return d;      // The second thread changes the other data now.
    d["path"] = path_;
    d["points"] = int64_t(cloud_.size()); d["alive"] = int64_t(cloud_.alive()); d["selected"] = int64_t(cloud_.selected());
    d["can_undo"] = cloud_.canUndo(); d["can_redo"] = cloud_.canRedo();
    d["spacing"] = cloud_.spacing(); d["color"] = cloud_.has_color; d["has_classes"] = !cloud_.cls.empty(); d["clip"] = cloud_.clipped(); d["clip_point"] = v3(cloud_.clipPoint()); d["clip_normal"] = v3(cloud_.clipNormal());
    d["format"] = text(cloud_.info.format); d["unit"] = text(cloud_.info.unit); d["unit_known"] = cloud_.info.unit_known;
    d["in_file"] = int64_t(cloud_.info.in_file); d["step"] = int64_t(cloud_.info.step); d["area"] = cloud_.info.area; d["note"] = text(cloud_.info.note);
    d["compared"] = cloud_.compared(); d["range"] = cloud_.compareRange();
    Array o;                  // An Array keeps 64-bit numbers. A Vector3 does not.
    o.push_back(cloud_.origin.x); o.push_back(cloud_.origin.y); o.push_back(cloud_.origin.z);
    d["origin"] = o;
    return d;
}

PackedStringArray VrCloud::get_extensions() const {
    PackedStringArray a;
    for (const std::string& s : Cloud::extensions()) a.push_back(text(s));
    return a;
}

// --- Display ---
// Each block has some meshes. Mesh 0 is a thin copy of the block. Each next mesh doubles the number of points.

void VrCloud::clear_view(View& v) {
    RenderingServer* rs = RenderingServer::get_singleton();
    if (rs) for (Level& l : v.levels) { rs->free_rid(l.instance); rs->free_rid(l.mesh); }
    v = View();
}
void VrCloud::clear_display() { for (View& v : views_) clear_view(v); views_.clear(); next_ = 0; drawn_ = 0; }

void VrCloud::restart_display() {
    clear_display();
    views_.resize(cloud_.blocks.size());
    built_alive_ = std::max<size_t>(1, cloud_.alive());
    first_part_ = std::min(1.0, double(budget_) / double(built_alive_));
    uniforms();
}

PackedByteArray VrCloud::colors(const View& v, const Level& l) const {
    PackedByteArray a;
    a.resize(int64_t(l.count) * 4);
    uint8_t* w = a.ptrw();
    for (uint32_t i = 0; i < l.count; ++i, w += 4) {
        const uint32_t k = v.shown[l.first + i];
        const occucloud::Color c = cloud_.shown(k);
        const uint8_t s = cloud_.state[k];
        w[0] = c.r; w[1] = c.g; w[2] = c.b;
        w[3] = s & occucloud::kDeleted ? 0 : s & occucloud::kSelected ? 128 : 255;
    }
    return a;
}

void VrCloud::build_view(size_t b) {
    RenderingServer* rs = RenderingServer::get_singleton();
    View& v = views_[b];
    clear_view(v);
    const occucloud::Block& k = cloud_.blocks[b];
    cloud_.dirty[b] = 0;
    for (uint32_t i = k.first; i < k.first + k.count; ++i) if (!(cloud_.state[i] & occucloud::kDeleted)) v.shown.push_back(i);
    if (v.shown.empty()) return;
    const V3 lo = k.lo, size{std::max(k.hi.x - k.lo.x, 1e-6f), std::max(k.hi.y - k.lo.y, 1e-6f), std::max(k.hi.z - k.lo.z, 1e-6f)};
    v.box = AABB(Vector3(lo.x, lo.y, lo.z), Vector3(size.x, size.y, size.z));
    const uint32_t n = uint32_t(v.shown.size());
    double part = first_part_;
    for (uint32_t at = 0; at < n; part *= 2) {
        Level l;
        l.first = at;
        const uint32_t end = part >= 0.99 ? n : std::min(n, std::max(at + 1, uint32_t(part * n)));
        l.count = end - at;
        at = end;
        PackedByteArray p;     // 16 bits for each coordinate, relative to the box of the block
        p.resize(int64_t(l.count) * 8);
        uint8_t* w = p.ptrw();
        for (uint32_t i = 0; i < l.count; ++i, w += 8) {
            const V3& q = cloud_.pos[v.shown[l.first + i]];
            const uint16_t c[4] = {uint16_t((q.x - lo.x) / size.x * 65535.f + 0.5f), uint16_t((q.y - lo.y) / size.y * 65535.f + 0.5f), uint16_t((q.z - lo.z) / size.z * 65535.f + 0.5f), 0};
            std::memcpy(w, c, 8);
        }
        Dictionary s;
        s["primitive"] = RenderingServer::PRIMITIVE_POINTS;
        s["format"] = int64_t(RenderingServer::ARRAY_FORMAT_VERTEX) | int64_t(RenderingServer::ARRAY_FORMAT_COLOR) | int64_t(RenderingServer::ARRAY_FLAG_COMPRESS_ATTRIBUTES) |
            int64_t(RenderingServer::ARRAY_FLAG_USE_DYNAMIC_UPDATE) | int64_t(RenderingServer::ARRAY_FLAG_FORMAT_CURRENT_VERSION);
        s["vertex_data"] = p;
        s["attribute_data"] = colors(v, l);
        s["vertex_count"] = int64_t(l.count);
        s["aabb"] = v.box;
        l.mesh = rs->mesh_create();
        rs->mesh_add_surface(l.mesh, s);
        l.instance = rs->instance_create();
        rs->instance_set_base(l.instance, l.mesh);
        rs->instance_geometry_set_cast_shadows_setting(l.instance, RenderingServer::SHADOW_CASTING_SETTING_OFF);
        rs->instance_set_visible(l.instance, false);
        v.levels.push_back(l);
    }
}

// Sends the changed colors to the graphics processor. Hidden levels wait until they are visible.
void VrCloud::flush() {
    RenderingServer* rs = RenderingServer::get_singleton();
    if (cloud_.alive() * 2 < built_alive_ && first_part_ < 1) { restart_display(); return; }   // There is now space for more detail.
    if (double(cloud_.alive()) * first_part_ > 1.2 * double(budget_)) { restart_display(); return; }   // Undo brought back too many points.
    for (size_t b = 0; b < next_ && b < views_.size(); ++b) {
        View& v = views_[b];
        if (cloud_.dirty[b] & occucloud::kShapeChanged) { build_view(b); continue; }
        if (cloud_.dirty[b]) {
            cloud_.dirty[b] = 0;
            for (Level& l : v.levels) l.stale = true;
            // Undo can show points that are not in the meshes. Many deleted points in the meshes use time.
            const occucloud::Block& k = cloud_.blocks[b];
            size_t alive = 0, in = 0;
            for (uint32_t i = k.first; i < k.first + k.count; ++i) alive += !(cloud_.state[i] & occucloud::kDeleted);
            for (uint32_t i : v.shown) in += !(cloud_.state[i] & occucloud::kDeleted);
            if (alive != in || in * 3 < v.shown.size() * 2) { build_view(b); continue; }
        }
        for (Level& l : v.levels) if (l.stale && l.on) { rs->mesh_surface_update_attribute_region(l.mesh, 0, 0, colors(v, l)); l.stale = false; }
    }
}

// Selects the levels for this frame: first a thin copy of all visible blocks, then more detail for the nearest blocks.
void VrCloud::choose() {
    RenderingServer* rs = RenderingServer::get_singleton();
    Camera3D* cam = get_viewport() ? get_viewport()->get_camera_3d() : nullptr;
    const Transform3D to = get_global_transform();
    const double k = to.basis.get_column(0).length();
    const bool on = is_visible_in_tree();
    const RID scenario = get_world_3d().is_valid() ? get_world_3d()->get_scenario() : RID();
    struct Item { float d; uint32_t b; };
    std::vector<Item> list;
    std::vector<int> want(views_.size(), -1);
    size_t sum = 0;
    for (size_t b = 0; b < views_.size(); ++b) {
        View& v = views_[b];
        if (!on || v.levels.empty()) continue;
        const Vector3 c = to.xform(v.box.get_center());
        const double r = v.box.size.length() * 0.5 * k;
        double d = 0;
        if (cam) {
            const Vector3 q = c - cam->get_global_position();
            d = q.length();
            // A cone of 65 degrees to each side contains the two eyes of the headset.
            const Vector3 f = -cam->get_global_transform().basis.get_column(2).normalized();
            if (d > r && std::acos(CLAMP(double(q.dot(f)) / d, -1.0, 1.0)) - std::asin(std::min(1.0, r / d)) > 1.134) continue;
        }
        want[b] = 0;
        sum += v.levels[0].count;
        list.push_back({float(std::max(0.0, d - r)), uint32_t(b)});
    }
    std::sort(list.begin(), list.end(), [](const Item& a, const Item& b) { return a.d < b.d; });
    for (int l = 1; l < int(materials_.size()); ++l)
        for (const Item& i : list) {
            const View& v = views_[i.b];
            if (l >= int(v.levels.size()) || want[i.b] != l - 1) continue;
            // A visible level can use a little more than the limit. This prevents a change in each frame.
            if (sum + v.levels[size_t(l)].count > budget_ + (v.now >= l ? budget_ / 10 : 0)) continue;
            sum += v.levels[size_t(l)].count;
            want[i.b] = l;
        }
    drawn_ = sum;
    for (size_t b = 0; b < views_.size(); ++b) {
        View& v = views_[b];
        for (int l = 0; l < int(v.levels.size()); ++l) {
            Level& q = v.levels[size_t(l)];
            const bool show = l <= want[b];
            // The second thread can change the colors now. Then the old colors stay until the command is complete.
            if (show && q.stale && !busy_) { rs->mesh_surface_update_attribute_region(q.mesh, 0, 0, colors(v, q)); q.stale = false; }
            if (show != q.on) { rs->instance_set_scenario(q.instance, show ? scenario : RID()); rs->instance_set_visible(q.instance, show); q.on = show; }
            if (show) {
                rs->instance_set_transform(q.instance, to);
                if (v.now != want[b] || v.now < 0) rs->instance_geometry_set_material_override(q.instance, materials_[size_t(std::min<int>(want[b], int(materials_.size()) - 1))]);
            }
        }
        v.now = want[b];
    }
}

void VrCloud::uniforms() {
    RenderingServer* rs = RenderingServer::get_singleton();
    if (!rs || shader_.is_null()) return;
    size_t n = 1;
    for (double p = first_part_; p < 0.99; p *= 2) ++n;
    while (materials_.size() < n) {
        const RID m = rs->material_create();
        rs->material_set_shader(m, shader_->get_rid());
        materials_.push_back(m);
    }
    while (materials_.size() > n) { rs->free_rid(materials_.back()); materials_.pop_back(); }
    for (size_t i = 0; i < n; ++i) {
        const double part = std::min(1.0, first_part_ * std::pow(2.0, double(i)));
        // Random points have gaps. Thus a point is larger than the distance between points.
        rs->material_set_param(materials_[i], "point_mm", cloud_.spacing() / std::sqrt(part) * scale_ * 1.4);
        const Array keys = params_.keys();
        for (int64_t k = 0; k < keys.size(); ++k) rs->material_set_param(materials_[i], keys[k], params_[keys[k]]);
        rs->material_set_param(materials_[i], "brush", Vector4(brush_.x, brush_.y, brush_.z, real_t(brush_r_)));
        rs->material_set_param(materials_[i], "brush_color", brush_color_);
        const D3 n = cloud_.clipNormal();
        rs->material_set_param(materials_[i], "cut", cloud_.clipped() ? Vector4(real_t(n.x), real_t(n.y), real_t(n.z), real_t(dot(n, cloud_.clipPoint()))) : Vector4(0, 0, 0, 1));
    }
}

void VrCloud::set_shader(const Ref<Shader>& s) {
    shader_ = s;
    if (RenderingServer* rs = RenderingServer::get_singleton()) for (RID& m : materials_) rs->free_rid(m);
    materials_.clear();
    uniforms();
}
void VrCloud::set_budget(int n) { budget_ = size_t(std::max(1000, n)); if (!busy_ && cloud_.size()) restart_display(); }
void VrCloud::set_point_scale(double k) { scale_ = std::max(0.05, k); if (!busy_) uniforms(); }
void VrCloud::set_param(const StringName& name, const Variant& value) { params_[name] = value; if (!busy_) uniforms(); }
void VrCloud::set_brush(const Vector3& c, double r, const Color& col) {
    if (c == brush_ && r == brush_r_ && col == brush_color_) return;
    brush_ = c; brush_r_ = r; brush_color_ = col;
    RenderingServer* rs = RenderingServer::get_singleton();
    for (const RID& m : materials_) { rs->material_set_param(m, "brush", Vector4(c.x, c.y, c.z, real_t(r))); rs->material_set_param(m, "brush_color", col); }
}

void VrCloud::poll() {
    if (busy_ && done_) finish();
    if (busy_) {
        const float p = task_.progress;
        if (std::fabs(p - told_) >= 0.01f) { told_ = p; emit_signal("progress", double(p)); }
        choose();               // The meshes stay. Only the position and the levels change.
        return;
    }
    if (changed_) { changed_ = false; uniforms(); emit_signal("changed"); }
    if (cloud_.size() == 0 || shader_.is_null()) return;
    // Build some blocks in each frame, so that the display does not stop.
    for (size_t n = 0; next_ < views_.size() && n < 150000; ++next_) { build_view(next_); n += cloud_.blocks[next_].count; }
    flush();
    choose();
}

void VrCloud::_notification(int what) {
    if (Engine::get_singleton()->is_editor_hint()) return;
    if (what == NOTIFICATION_READY) set_process_internal(true);
    else if (what == NOTIFICATION_INTERNAL_PROCESS) poll();
}

void VrCloud::_bind_methods() {
    ClassDB::bind_method(D_METHOD("exec", "cmd"), &VrCloud::exec);
    ClassDB::bind_method(D_METHOD("get_state"), &VrCloud::get_state);
    ClassDB::bind_method(D_METHOD("get_extensions"), &VrCloud::get_extensions);
    ClassDB::bind_method(D_METHOD("set_shader", "shader"), &VrCloud::set_shader);
    ClassDB::bind_method(D_METHOD("get_shader"), &VrCloud::get_shader);
    ClassDB::bind_method(D_METHOD("set_budget", "points"), &VrCloud::set_budget);
    ClassDB::bind_method(D_METHOD("get_budget"), &VrCloud::get_budget);
    ClassDB::bind_method(D_METHOD("set_point_scale", "scale"), &VrCloud::set_point_scale);
    ClassDB::bind_method(D_METHOD("get_point_scale"), &VrCloud::get_point_scale);
    ClassDB::bind_method(D_METHOD("set_param", "name", "value"), &VrCloud::set_param);
    ClassDB::bind_method(D_METHOD("set_brush", "center", "radius", "color"), &VrCloud::set_brush);
    ClassDB::bind_method(D_METHOD("get_drawn"), &VrCloud::get_drawn);
    ClassDB::bind_method(D_METHOD("is_display_ready"), &VrCloud::is_display_ready);
    ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "shader", PROPERTY_HINT_RESOURCE_TYPE, "Shader"), "set_shader", "get_shader");
    ADD_PROPERTY(PropertyInfo(Variant::INT, "budget"), "set_budget", "get_budget");
    ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "point_scale"), "set_point_scale", "get_point_scale");
    ADD_SIGNAL(MethodInfo("command_started", PropertyInfo(Variant::STRING, "name")));
    ADD_SIGNAL(MethodInfo("command_failed", PropertyInfo(Variant::STRING, "name"), PropertyInfo(Variant::STRING, "error")));
    ADD_SIGNAL(MethodInfo("progress", PropertyInfo(Variant::FLOAT, "value")));
    ADD_SIGNAL(MethodInfo("finished", PropertyInfo(Variant::STRING, "command"), PropertyInfo(Variant::DICTIONARY, "result")));
    ADD_SIGNAL(MethodInfo("changed"));
}
}
extern "C" GDExtensionBool GDE_EXPORT occucloud_init(GDExtensionInterfaceGetProcAddress get, GDExtensionClassLibraryPtr lib, GDExtensionInitialization* init) {
    godot::GDExtensionBinding::InitObject o(get, lib, init);
    o.register_initializer([](godot::ModuleInitializationLevel l) { if (l == godot::MODULE_INITIALIZATION_LEVEL_SCENE) GDREGISTER_CLASS(godot::VrCloud); });
    o.register_terminator([](godot::ModuleInitializationLevel) {});
    o.set_minimum_library_initialization_level(godot::MODULE_INITIALIZATION_LEVEL_SCENE);
    return o.init();
}
