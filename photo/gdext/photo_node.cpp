// SPDX-License-Identifier: LGPL-2.1-or-later
#include "photo_node.h"
#include <cstring>
#include <gdextension_interface.h>
#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/godot.hpp>
#ifdef __ANDROID__
#include <sys/resource.h>
#endif
using occuphoto::Curve;
using occuphoto::P2;
namespace godot {
namespace {
Vector2 v2(P2 p) { return Vector2(float(p.x), float(p.y)); }
P2 p2(Vector2 p) { return {p.x, p.y}; }
Dictionary answer(bool ok, const String& error = "") { Dictionary d; d["ok"] = ok; if (!ok) d["error"] = error; return d; }
PackedVector2Array points(const std::array<P2, 4>& q) { PackedVector2Array a; for (P2 p : q) a.push_back(v2(p)); return a; }
}
VrPhoto::VrPhoto() : thread_([this] { loop(); }) {}
VrPhoto::~VrPhoto() {
    { std::lock_guard<std::mutex> l(m_); quit_ = true; stop_ = true; }
    wake_.notify_all(); thread_.join();
}
void VrPhoto::loop() {
#ifdef __ANDROID__
    setpriority(PRIO_PROCESS, 0, 10);                   // The frame rate has priority.
#endif
    std::unique_lock<std::mutex> l(m_);
    for (;;) {
        wake_.wait(l, [this] { return quit_ || !items_.empty(); }); if (quit_) return;
        Item it = std::move(items_.front()); items_.pop_front(); busy_ = true; stop_ = false; l.unlock();
        Done d; d.name = it.name; d.photo = it.photo; d.result = answer(true);
        try { it.job(d); } catch (const std::exception& e) { d.result = answer(false, String::utf8(e.what())); d.edges.reset(); }
        l.lock(); done_.push_back(std::move(d)); busy_ = false; if (items_.empty()) idle_.notify_all();
    }
}
Dictionary VrPhoto::add(const String& name, Job job) {
    { std::lock_guard<std::mutex> l(m_); items_.push_back({name, std::move(job), number_}); }
    wake_.notify_one(); return answer(true);
}
Dictionary VrPhoto::exec(const Dictionary& c) {
    const String cmd = c.get("cmd", "");
    if (cmd == "open") {
        const Ref<Image> i = c.get("image", Variant()); if (i.is_null() || i->is_empty()) return answer(false, "The app cannot read this picture");
        const Ref<Image> k = i->duplicate(); if (k->is_compressed()) k->decompress(); k->clear_mipmaps(); k->convert(Image::FORMAT_RGBA8); const PackedByteArray b = k->get_data();
        auto p = std::make_shared<occuphoto::Photo>(); p->w = k->get_width(); p->h = k->get_height(); p->rgba.assign(b.ptr(), b.ptr() + b.size());
        { std::lock_guard<std::mutex> l(m_); items_.clear(); stop_ = true; ++number_; } edges_.reset();
        return add(cmd, [this, p](Done&) { found_.reset(); photo_ = std::move(*p); gray_ = occuphoto::gray(photo_); });
    }
    if (cmd == "close") { { std::lock_guard<std::mutex> l(m_); items_.clear(); stop_ = true; ++number_; } edges_.reset(); return add(cmd, [this](Done&) { photo_ = {}; gray_ = {}; found_.reset(); }); }
    const auto ready = [this] { if (gray_.w == 0) throw occuphoto::Error("There is no picture"); };
    const auto usual = [this] { if (!found_) found_ = std::make_shared<const std::vector<Curve>>(occuphoto::edges(gray_, {}, &stop_)); return found_; };
    if (cmd == "edges") {
        occuphoto::EdgeOptions o; o.detail = c.get("detail", 0.5); o.smallest = c.get("smallest", 0.0); o.most = size_t(std::max<int64_t>(1, c.get("most", 2000)));
        return add(cmd, [this, o, ready](Done& d) { ready(); d.edges = std::make_shared<const std::vector<Curve>>(occuphoto::edges(gray_, o, &stop_)); d.result["count"] = int64_t(d.edges->size()); });
    }
    if (cmd == "ruler") { const double focal = c.get("focal", 0.0); return add(cmd, [this, ready, focal](Done& d) {
        ready(); Array a; const auto all = occuphoto::rulers(gray_, &stop_); for (const auto& r : all) { Dictionary q; q["a"] = v2(r.a); q["b"] = v2(r.b); q["count"] = r.count; q["step"] = r.step; q["sure"] = r.sure; q["stretch"] = r.stretch; a.push_back(q); } d.result["rulers"] = a;
        const auto f = occuphoto::frameOf(all, gray_.w, gray_.h, focal); Dictionary q; if (f.found) { q["corners"] = points(f.corners); q["size"] = Vector2(float(f.size.x), float(f.size.y)); q["tilt"] = f.tilt; q["row"] = f.row; q["other"] = f.other; } d.result["frame"] = q; }); }
    if (cmd == "part") { const P2 a = p2(c.get("a", Vector2())), b = p2(c.get("b", Vector2())); return add(cmd, [this, ready, a, b](Done& d) {
        ready(); occuphoto::Part part; try { part = occuphoto::partOf(photo_, a, b, &stop_); } catch (const occuphoto::Stopped&) { throw; } catch (const occuphoto::Error&) {}   // No part: the lists are empty.
        PackedVector2Array ends, mid; PackedVector3Array round; const auto& l = part.outline; const auto circle = [&](const Curve& k) { round.push_back(Vector3(float(k.center.x), float(k.center.y), float(k.radius))); };
        if (l.size() == 1) circle(l[0]);
        else if (!l.empty()) { const auto near = [&](P2 p) { return std::min(length(p - l[1].a), length(p - l[1].b)); }; P2 at = near(l[0].a) < near(l[0].b) ? l[0].b : l[0].a;   // The start of the first curve is not on the second one.
            for (const Curve& k : l) { ends.push_back(v2(at)); mid.push_back(v2(k.middle())); at = length(at - k.a) < length(at - k.b) ? k.b : k.a; } }
        for (const Curve& k : part.circles) circle(k);
        d.result["corners"] = ends; d.result["middles"] = mid; d.result["circles"] = round; }); }
    if (cmd == "sheet") return add(cmd, [this, ready, usual](Done& d) { ready(); Array a; for (const auto& q : occuphoto::sheets(*usual(), gray_.w, gray_.h)) a.push_back(points(q)); d.result["sheets"] = a; });
    if (cmd == "flatten") {
        const PackedVector2Array q = c.get("corners", PackedVector2Array()); if (q.size() != 4) return answer(false, "The sheet must have four corners");
        const double a = c.get("long", 0.0), b = c.get("short", 0.0), focal = c.get("focal", 0.0), exact = c.get("exact", 0.0); const int most = c.get("most", 2048);
        return add(cmd, [=, this](Done& d) {
            ready(); std::array<P2, 4> k; for (int i = 0; i < 4; ++i) k[size_t(i)] = p2(q[i]);
            if (cross(k[2] - k[0], k[3] - k[1]) < 0) std::swap(k[1], k[3]);   // Clockwise on the picture
            if (exact > 0) k = occuphoto::refine(k, *usual(), exact);
            if (!(a > 0) || !(b > 0)) throw occuphoto::Error("The size of the sheet is not correct");
            const bool lie = occuphoto::lies(k, a / b, gray_.w, gray_.h, focal); const double l = std::max(a, b), s = std::min(a, b);
            occuphoto::Flat f = occuphoto::flatten(photo_, k, lie ? P2{l, s} : P2{s, l}, focal, most, &stop_);
            PackedByteArray bytes; bytes.resize(int64_t(f.photo.rgba.size())); std::memcpy(bytes.ptrw(), f.photo.rgba.data(), f.photo.rgba.size());
            d.result["image"] = Image::create_from_data(f.photo.w, f.photo.h, false, Image::FORMAT_RGBA8, bytes); d.result["corners"] = points(k);
            d.result["rect"] = Rect2(float(f.left), float(f.top), float(f.width), float(f.height)); d.result["sheet"] = lie ? Vector2(float(l), float(s)) : Vector2(float(s), float(l));
            d.result["camera"] = f.camera.known ? Vector3(float(f.camera.x), float(f.camera.y), float(f.camera.distance)) : Vector3();
        });
    }
    return answer(false, "Unknown command");
}
Array VrPhoto::poll() {
    std::deque<Done> now; { std::lock_guard<std::mutex> l(m_); now.swap(done_); }
    Array a; for (Done& d : now) { if (d.photo != number_) continue; if (d.edges) edges_ = d.edges; Array r; r.push_back(d.name); r.push_back(d.result); a.push_back(r); } return a;
}
void VrPhoto::wait() { std::unique_lock<std::mutex> l(m_); idle_.wait(l, [this] { return items_.empty() && !busy_; }); }
bool VrPhoto::is_busy() { std::lock_guard<std::mutex> l(m_); return busy_ || !items_.empty(); }
Array VrPhoto::snaps(Vector2 at, double radius) const {
    Array a; if (!edges_) return a;
    for (const auto& s : occuphoto::snaps(*edges_, p2(at), radius)) { Dictionary d; d["kind"] = int(s.kind); d["p"] = v2(s.p); d["curve"] = s.curve; a.push_back(d); } return a;
}
Dictionary VrPhoto::curve(int n) const {
    Dictionary d; if (n < 0 || n >= count()) return d; const Curve& c = (*edges_)[size_t(n)];
    d["type"] = c.type == Curve::Line ? "line" : c.type == Curve::Arc ? "arc" : "circle"; d["a"] = v2(c.a); d["b"] = v2(c.b); if (c.type != Curve::Line) { d["center"] = v2(c.center); d["radius"] = c.radius; d["sweep"] = c.sweep(); } return d;
}
PackedInt32Array VrPhoto::outline(int n) const { PackedInt32Array a; if (edges_) for (int i : occuphoto::outline(*edges_, n)) a.push_back(i); return a; }
int VrPhoto::direction(const PackedByteArray& f) const { return occuphoto::directionOf(f.ptr(), size_t(f.size())); }
double VrPhoto::focal(const PackedByteArray& f) const { return occuphoto::focalOf(f.ptr(), size_t(f.size())); }
void VrPhoto::_bind_methods() {
    ClassDB::bind_method(D_METHOD("exec", "command"), &VrPhoto::exec);
    ClassDB::bind_method(D_METHOD("poll"), &VrPhoto::poll);
    ClassDB::bind_method(D_METHOD("wait"), &VrPhoto::wait);
    ClassDB::bind_method(D_METHOD("is_busy"), &VrPhoto::is_busy);
    ClassDB::bind_method(D_METHOD("snaps", "at", "radius"), &VrPhoto::snaps);
    ClassDB::bind_method(D_METHOD("curve", "number"), &VrPhoto::curve);
    ClassDB::bind_method(D_METHOD("outline", "number"), &VrPhoto::outline);
    ClassDB::bind_method(D_METHOD("count"), &VrPhoto::count);
    ClassDB::bind_method(D_METHOD("focal", "file"), &VrPhoto::focal);
    ClassDB::bind_method(D_METHOD("direction", "file"), &VrPhoto::direction);
}
}

extern "C" GDExtensionBool GDE_EXPORT occuphoto_init(GDExtensionInterfaceGetProcAddress get, GDExtensionClassLibraryPtr lib, GDExtensionInitialization* init) {
    godot::GDExtensionBinding::InitObject o(get, lib, init);
    o.register_initializer([](godot::ModuleInitializationLevel l) { if (l == godot::MODULE_INITIALIZATION_LEVEL_SCENE) GDREGISTER_CLASS(godot::VrPhoto); });
    o.register_terminator([](godot::ModuleInitializationLevel) {});
    o.set_minimum_library_initialization_level(godot::MODULE_INITIALIZATION_LEVEL_SCENE);
    return o.init();
}
