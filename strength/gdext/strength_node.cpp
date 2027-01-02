// SPDX-License-Identifier: LGPL-2.1-or-later
#include "strength_node.h"
#include <algorithm>
#include <cmath>
#include <gdextension_interface.h>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/godot.hpp>
#ifdef __ANDROID__
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif
using occustrength::Triangles;
using occustrength::V3;
namespace godot {
namespace {
constexpr int kGrids[] = {4000, 32000, 250000};
constexpr double kEnough = 0.02;             // If a finer grid changes the result by less than this, the calculation is complete.
void lowPriority() {                         // The picture uses the processor first.
#ifdef __ANDROID__
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 10);
#endif
}
Triangles triangles(const Variant& v) {
    const PackedVector3Array a = v; Triangles l((size_t)a.size() / 3); const Vector3* p = a.ptr();
    for (size_t i = 0; i < l.size() * 3; ++i) l[i / 3][i % 3] = {p[i].x, p[i].y, p[i].z};
    return l;
}
Vector3 g3(const V3& p) { return Vector3((real_t)p[0], (real_t)p[1], (real_t)p[2]); }
// The stress that pulls the layers of a printed part apart. up: the direction through the layers
double pull(const std::array<float, 6>& s, const V3& n) { return n[0] * n[0] * s[0] + n[1] * n[1] * s[1] + n[2] * n[2] * s[2] + 2 * (n[0] * n[1] * s[3] + n[1] * n[2] * s[4] + n[2] * n[0] * s[5]); }
}
VrStrength::~VrStrength() { stop(); }
void VrStrength::stop() { stop_ = true; if (thread_.joinable()) thread_.join(); stop_ = false; running_ = false; }

void VrStrength::work(occustrength::Input in, int cells, int64_t most, V3 up, int threads) {
    lowPriority(); occustrength::Options o; o.threads = threads; o.prepare = lowPriority; o.stop = &stop_; o.progress = &progress_;
    try {
        occustrength::Calculation q(std::move(in)); occustrength::Result old;
        for (int want : kGrids) {
            if (want > cells) break;
            if (old.cells) {
                // The memory and the time increase with the number of cells. If the memory is not sufficient, this grid is less fine.
                want = (int)std::min<double>(want, double(old.cells) * double(most) / double(std::max<size_t>(1, old.bytes))); if (want < old.cells * 1.5) break;
                std::lock_guard l(m_); next_ = old.seconds * want / old.cells; ++grid_;
            }
            o.cells = want; occustrength::Result r = q.run(o);
            const int64_t n = (int64_t)r.surface.size() * 3; PackedVector3Array at; PackedFloat32Array move; PackedVector2Array layer; at.resize(n); move.resize(n * 4); layer.resize(n);
            Vector3* a = at.ptrw(); float* m = move.ptrw(); Vector2* y = layer.ptrw(); double top = 0; V3 topAt{};
            for (size_t i = 0; i < r.surface.size(); ++i) for (int c : {0, 2, 1}) {   // Godot has the corners clockwise.
                const auto& p = r.surface[i][c]; const double v = std::max(0.0, pull(p.stress, up)); *a++ = g3(p.at); for (double d : p.move) *m++ = (float)d; *m++ = (float)occustrength::mises(p.stress); *y++ = Vector2((real_t)v, 0); if (v > top) { top = v; topAt = p.at; }
            }
            Array all; all.resize(RenderingServer::ARRAY_MAX); all[RenderingServer::ARRAY_VERTEX] = at; all[RenderingServer::ARRAY_CUSTOM0] = move; all[RenderingServer::ARRAY_TEX_UV] = layer;
            Dictionary d; d["move"] = r.move; d["move_at"] = g3(r.move_at); d["stress"] = r.stress; d["stress_at"] = g3(r.stress_at); d["layer"] = top; d["layer_at"] = g3(topAt);
            d["cells"] = r.cells; d["size"] = r.size; d["wall"] = r.wall; d["at_fixed"] = r.at_fixed; d["seconds"] = r.seconds; d["bytes"] = (int64_t)r.bytes; d["steps"] = r.steps;
            double change = -1; if (old.cells) { change = std::max(std::abs(r.move - old.move) / std::max(r.move, 1e-30), std::abs(r.stress - old.stress) / std::max(r.stress, 1e-30)); } d["change"] = change;
            { std::lock_guard l(m_); result_ = d; arrays_ = all; }
            old = std::move(r); old.surface.clear();
            if (change >= 0 && change < kEnough && old.wall >= 3) break;
        }
    } catch (const occustrength::Stopped&) {
    } catch (const std::bad_alloc&) { std::lock_guard l(m_); error_ = "There is not sufficient memory";
    } catch (const std::exception& e) { std::lock_guard l(m_); error_ = String::utf8(e.what()); }
    running_ = false;
}

Dictionary VrStrength::exec(const Dictionary& c) {
    const String cmd = c.get("cmd", ""); Dictionary r; r["ok"] = true;
    if (cmd == "start") {
        stop(); { std::lock_guard l(m_); result_ = Dictionary(); arrays_ = Array(); error_ = ""; next_ = 0; grid_ = 0; } progress_ = 0;
        occustrength::Input in; in.triangles = triangles(c.get("triangles", PackedVector3Array())); in.fixed = triangles(c.get("fixed", PackedVector3Array()));
        in.stiffness = c.get("stiffness", 2000.0); in.poisson = c.get("poisson", 0.35);
        const Array loads = c.get("loads", Array()); for (int64_t i = 0; i < loads.size(); ++i) { const Dictionary l = loads[i]; const Vector3 f = l.get("force", Vector3()); in.loads.push_back({triangles(l.get("triangles", PackedVector3Array())), {f.x, f.y, f.z}}); }
        double volume = 0; for (auto& t : in.triangles) volume += t[0][0] * (t[1][1] * t[2][2] - t[1][2] * t[2][1]) + t[0][1] * (t[1][2] * t[2][0] - t[1][0] * t[2][2]) + t[0][2] * (t[1][0] * t[2][1] - t[1][1] * t[2][0]);
        if (volume < 0) for (auto& t : in.triangles) std::swap(t[1], t[2]);
        const Vector3 up = Vector3(c.get("layers", Vector3())).normalized(); const int n = OS::get_singleton() ? OS::get_singleton()->get_processor_count() : 4, threads = (int)c.get("threads", std::clamp(n / 2, 1, 3));   // Some processors stay free for the display.
        running_ = true; thread_ = std::thread([this, in = std::move(in), cells = (int)c.get("cells", 32000), most = (int64_t)c.get("memory", (int64_t)400000000), up = V3{up.x, up.y, up.z}, threads]() mutable { work(std::move(in), std::max(cells, kGrids[0]), most, up, threads); });
    } else if (cmd == "stop") stop_ = true;
    else if (cmd == "clear") { stop(); std::lock_guard l(m_); result_ = Dictionary(); arrays_ = Array(); error_ = ""; }
    else if (cmd == "state") {
        r["running"] = (bool)running_; r["progress"] = (float)progress_; std::lock_guard l(m_); r["result"] = result_; r["grid"] = grid_; r["next_seconds"] = next_; r["failure"] = error_;
    } else { r["ok"] = false; r["error"] = "Unknown command"; }
    return r;
}
Ref<ArrayMesh> VrStrength::mesh() {
    Array a; { std::lock_guard l(m_); a = arrays_; } Ref<ArrayMesh> m; m.instantiate();
    if (!a.is_empty()) m->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, a, TypedArray<Array>(), Dictionary(), BitField<Mesh::ArrayFormat>((int64_t)Mesh::ARRAY_CUSTOM_RGBA_FLOAT << Mesh::ARRAY_FORMAT_CUSTOM0_SHIFT));
    return m;
}
void VrStrength::_bind_methods() { ClassDB::bind_method(D_METHOD("exec", "cmd"), &VrStrength::exec); ClassDB::bind_method(D_METHOD("mesh"), &VrStrength::mesh); }
}
extern "C" GDExtensionBool GDE_EXPORT occustrength_init(GDExtensionInterfaceGetProcAddress get, GDExtensionClassLibraryPtr lib, GDExtensionInitialization* init) {
    godot::GDExtensionBinding::InitObject o(get, lib, init);
    o.register_initializer([](godot::ModuleInitializationLevel l) { if (l == godot::MODULE_INITIALIZATION_LEVEL_SCENE) GDREGISTER_CLASS(godot::VrStrength); });
    o.register_terminator([](godot::ModuleInitializationLevel) {});
    o.set_minimum_library_initialization_level(godot::MODULE_INITIALIZATION_LEVEL_SCENE);
    return o.init();
}
