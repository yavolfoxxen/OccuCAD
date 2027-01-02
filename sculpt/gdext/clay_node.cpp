// SPDX-License-Identifier: LGPL-2.1-or-later
#include "clay_node.h"
#include "../src/combine.h"
#include <algorithm>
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
    if (!m.shade.empty() || !m.tint.empty()) {  // For clay.gdshader: the paint, and in place of the opacity 1 - mask. The opacity of the paint is in UV.
        PackedColorArray c; c.resize(int64_t(n)); Color* q = c.ptrw();
        for (size_t i = 0; i < n; ++i) { const float v = m.shade.empty() ? 1 : 1 - float(m.shade[i]) / 255.f; if (m.tint.empty()) q[i] = Color(1, 1, 1, v); else { const occuclay::Rgba& t = m.tint[i]; q[i] = Color(t[0] / 255.f, t[1] / 255.f, t[2] / 255.f, v); } }
        a[RenderingServer::ARRAY_COLOR] = c;
    }
    if (!m.tint.empty()) { PackedVector2Array u; u.resize(int64_t(n)); Vector2* q = u.ptrw(); for (size_t i = 0; i < n; ++i) q[i] = Vector2(m.tint[i][3] / 255.f, 0); a[RenderingServer::ARRAY_TEX_UV] = u; }
    a[RenderingServer::ARRAY_VERTEX] = pos; a[RenderingServer::ARRAY_NORMAL] = normal; a[RenderingServer::ARRAY_INDEX] = tri;
    return a;
}
occuclay::Rgba inkOf(const Dictionary& c) {      // "color" of a command. Without it: no paint
    if (!c.has("color")) return {}; const Color q = c["color"]; const auto b = [](float v) { return uint8_t(std::max(0.f, std::min(255.f, v * 255 + 0.5f))); };
    return {b(q.r), b(q.g), b(q.b), 255};
}
constexpr int64_t kLargest = 256 << 20;         // Bytes of one part of the data without compression
constexpr int64_t kParts = -1;                  // In place of the size: the data has many parts.
constexpr size_t kFile = 4000000;               // Triangles in a file for other programs. The core has a limit of 5 000 000 for all objects.
// A copy with fewer triangles, for a function that cannot use very large clay. Gives false if the clay is small enough.
bool smaller(const Clay& k, size_t most, Clay& s, bool mask = false) {
    size_t n = k.triangles(); if (n <= most) return false;
    s.step = k.step; s.origin = k.origin; s.blocks = k.blocks; s.hollow = k.hollow; s.tints = k.tints; if (mask) s.mask = k.mask;
    for (; n > most; n /= 4) s.halve();
    return true;
}
// The surface with not more than this number of triangles. 0: all triangles, or a limit for very large clay
occuclay::Mesh fewer(Clay& k, int64_t most, Dictionary& d) {
    const bool hollow = k.hollow.wall > 0; occuclay::Mesh m; Clay s(k.pool.threads());
    const bool large = smaller(k, std::max(kFile, size_t(std::max<int64_t>(0, most)) * 4), s); Clay& c = large ? s : k;
    occuclay::Inside in = c.inside(); m = std::move(in.mesh); const bool less = most > 0 && int64_t(m.tri.size() / 3) > most;
    if (hollow && less) m = c.mesh();           // A lower resolution has no space for the wall.
    d["closed"] = int64_t(hollow && !less ? in.closed : 0); d["full"] = hollow && (less || !(c.hollow.wall > 0)); if (large) d["step"] = s.step;
    if (most > 0 && int64_t(m.tri.size() / 3) > most) {
        if (!large) { s.step = k.step; s.origin = k.origin; s.blocks = k.blocks; s.tints = k.tints; }
        s.hollow = {};
        for (int i = 0; i < 8 && int64_t(m.tri.size() / 3) > most; ++i) { s.resample(s.step * std::max(1.1f, std::sqrt(float(m.tri.size() / 3) / float(most)) * 1.03f)); s.forget(); m = s.mesh(); }
        m.tint = s.colors(m.pos);
    } else m.tint = c.colors(m.pos);
    if (m.tri.empty()) throw occuclay::Error("There is no clay.");
    return m;
}
// The data for the part file
std::vector<uint8_t> fileData(Clay& k, Dictionary& d) {
    const auto pack = [](const std::vector<uint8_t>& v) {
        PackedByteArray a; a.resize(int64_t(v.size())); std::memcpy(a.ptrw(), v.data(), v.size()); a = a.compress(FileAccess::COMPRESSION_ZSTD);
        std::vector<uint8_t> o(a.ptr(), a.ptr() + a.size()); return o;
    };
    const auto number = [](std::vector<uint8_t>& o, int64_t n) { const size_t at = o.size(); o.resize(at + 8); std::memcpy(o.data() + at, &n, 8); };
    std::vector<uint8_t> o;
    if (k.large()) {
        number(o, kParts);
        k.saveParts([&](const std::vector<uint8_t>& v) { std::vector<uint8_t> q; number(q, int64_t(v.size())); const std::vector<uint8_t> z = pack(v); number(q, int64_t(z.size())); q.insert(q.end(), z.begin(), z.end()); return q; },
            [&](const std::vector<uint8_t>& q) { o.insert(o.end(), q.begin(), q.end()); });
    } else { const std::vector<uint8_t> v = k.save(), z = pack(v); number(o, int64_t(v.size())); o.insert(o.end(), z.begin(), z.end()); }
    d["format"] = int64_t(k.format()); return o;
}
constexpr int kUpload = 30000;                  // Triangles that go to the graphics processor in one frame, or half of this number for new clay. If there is more, the next frame continues.
}

VrClay::VrClay() : clay_([] { const int n = OS::get_singleton() ? OS::get_singleton()->get_processor_count() : 4; return std::max(1, std::min(n / 2, 3)); }()) {   // Some processors stay free for the display.
    thread_ = std::thread([this] { loop(); });
}
VrClay::~VrClay() {
    { std::lock_guard<std::mutex> l(m_); stop_ = true; clay_.stop = true; }
    wake_.notify_all();
    thread_.join();
    clear_views(views_); clear_views(old_);
}

// --- The thread of the clay ---

VrClay::Facts VrClay::facts() const {
    Facts f; f.can_undo = clay_.canUndo(); f.can_redo = clay_.canRedo(); f.empty = clay_.empty(); f.drawing = clay_.drawing(); f.step = clay_.step; f.origin = clay_.origin; f.triangles = clay_.triangles(); f.version = version_; f.hollow = clay_.hollow; f.mask = !clay_.mask.empty();
    return f;
}

void VrClay::loop() {
#ifdef __ANDROID__
    setpriority(PRIO_PROCESS, 0, 5);            // The frame rate has priority.
#endif
    std::unique_lock<std::mutex> l(m_); bool turn = false;
    for (;;) {
        wake_.wait(l, [this] { return stop_ || look_ || !items_.empty() || in_need(); });
        if (stop_) return;
        if (look_) {                            // The pointer. Only its last position is necessary.
            const V3 a = from_, d = to_; look_ = false; looking_ = true; l.unlock();
            V3 p, n; const bool hit = clay_.ray(a, d, p, n);
            l.lock(); looking_ = false; hit_ = hit; hit_at_ = p; hit_normal_ = n;
            if (items_.empty() && !in_need()) { idle_.notify_all(); continue; }
        }
        if (in_need() && (turn = !turn || items_.empty())) {   // The display. During a stroke, it gets each second turn.
            for (occuclay::Area a : free_) if (made_.erase(a)) pieces_[a] = {true, {}};
            free_.clear();
            occuclay::Area a = 0; bool found = false;
            while (!need_.empty() && !found) { a = need_.front(); need_.pop_front(); found = !made_.count(a) && clay_.counts().count(a); }
            if (found) {
                making_ = true; l.unlock();
                occuclay::Mesh m = clay_.area(a);
                l.lock(); making_ = false; made_.insert(a); pieces_[a] = {false, std::move(m)};
            }
            if (items_.empty() && !in_need()) idle_.notify_all();
            continue;
        }
        if (items_.empty()) continue;
        Item it = std::move(items_.front()); items_.pop_front();
        const occuclay::Hollow was = clay_.hollow;
        busy_ = true; running_ = it.name.utf8().get_data(); clay_.progress = 0;
        l.unlock();
        Dictionary r; std::string error; float touch = 1e9f; bool coarser = false; const auto start = std::chrono::steady_clock::now();
        try {
            if (it.stroke) { for (const Pose& p : it.poses) { clay_.move(p); if (fit()) { coarser = true; break; } } touch = clay_.touch(it.poses.back().at) - it.poses.back().radius; r = good(); }
            else { r = it.job(clay_); if (r["ok"]) coarser = fit(); }
        } catch (const std::exception& e) { error = e.what(); if (error.empty()) error = "The command did not work."; }
        if (!error.empty()) r = fail(text(error));
        occuclay::Changes p = clay_.changed();
        r["ms"] = int64_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count());
        const bool other = p.all || !p.areas.empty(); if (other || !(clay_.hollow == was)) ++version_;
        Facts f = facts();
        if (!f.drawing) f.whole = clay_.bounds(f.lo, f.hi);
        if (other) publish(std::move(p));
        l.lock();
        f.touch = touch;
        if (f.drawing) { f.lo = facts_.lo; f.hi = facts_.hi; f.whole = facts_.whole; }
        facts_ = f;
        if (!it.stroke) results_.push_back({it.name, r});
        if (coarser) {                          // The hand moved during the calculation. The stroke continues at its position now.
            Dictionary d = good(); d["ms"] = r["ms"]; results_.push_back({"coarser", d});
            if (it.stroke && !items_.empty() && items_.front().stroke) items_.front().poses.erase(items_.front().poses.begin(), items_.front().poses.end() - 1);
        }
        clay_.stop = false; busy_ = false; running_.clear();
        if (items_.empty() && !in_need()) idle_.notify_all();
    }
}

// The memory of the headset has a limit. The user must be able to continue, so the clay gets a lower resolution.
bool VrClay::fit() { return clay_.fit(occuclay::kMostBlocks, [this] { std::lock_guard<std::mutex> l(m_); running_ = "coarser"; clay_.progress = 0; clay_.stop = false; }); }

bool VrClay::in_need() const { return !need_.empty() || !free_.empty(); }

void VrClay::publish(occuclay::Changes c) {
    std::vector<std::pair<occuclay::Area, occuclay::Mesh>> made; std::vector<occuclay::Area> gone, start, fresh;
    size_t most; occuclay::Areas used; { std::lock_guard<std::mutex> l(m_); most = most_; if (!c.all) used = used_; }
    const occuclay::Counts& all = clay_.counts();
    for (occuclay::Area a : c.areas) {          // Clay at a new place. The user must see it immediately.
        if (made_.count(a) || occuclay::levelOf(a) || !all.count(a)) continue;
        bool there = used.count(a); for (occuclay::Area b = a; occuclay::levelOf(b) < occuclay::kLevels - 1 && !there;) there = used.count(b = occuclay::parentOf(b)) != 0;
        if (!there) fresh.push_back(a);
    }
    if (fresh.size() > 64) { c.all = true; c.counts.assign(all.begin(), all.end()); }   // Too much for full detail
    if (c.all) {                                // New clay, or a new grid. The position of the user is possibly not correct now, so all areas get the same detail.
        occuclay::Look k; k.step = clay_.step; k.origin = clay_.origin; k.most = most; occuclay::Areas empty;
        start = occuclay::choose(all, k, {}, {}).areas;
        for (size_t i = 0; i < start.size(); ++i) {   // The list can become longer.
            const occuclay::Area a = start[i]; occuclay::Mesh m = clay_.area(a);
            if (m.tri.empty() && occuclay::levelOf(a)) { for (int k = 0; k < 8; ++k) if (all.count(occuclay::childOf(a, k))) start.push_back(occuclay::childOf(a, k)); start[i] = ~occuclay::Area(0); continue; }
            made.push_back({a, std::move(m)});
        }
        start.erase(std::remove(start.begin(), start.end(), ~occuclay::Area(0)), start.end());
        made_.clear();
    } else {
        for (occuclay::Area a : c.areas) {
            if (!made_.count(a)) continue;
            if (used.count(a) && all.count(a)) made.push_back({a, clay_.area(a)}); else { gone.push_back(a); made_.erase(a); }
        }
        for (occuclay::Area a : fresh) made.push_back({a, clay_.area(a)});
    }
    std::lock_guard<std::mutex> l(m_);
    if (c.all) { pieces_.clear(); need_.clear(); free_.clear(); counts_.clear(); reset_ = true; start_ = start; used_ = occuclay::Areas(start.begin(), start.end()); }
    for (const auto& q : c.counts) counts_[q.first] = q.second;
    for (occuclay::Area a : gone) pieces_[a] = {true, {}};
    for (auto& q : made) { made_.insert(q.first); if (!c.all) used_.insert(q.first); pieces_[q.first] = {false, std::move(q.second)}; }
}

Dictionary VrClay::add(const String& name, Job job) {
    { std::lock_guard<std::mutex> l(m_); items_.push_back({name, std::move(job)}); }
    wake_.notify_one();
    return good();
}

void VrClay::wait() {
    { std::unique_lock<std::mutex> l(m_); idle_.wait(l, [this] { return items_.empty() && !busy_ && !look_ && !looking_ && !in_need() && !making_; }); }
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
        static const char* names[] = {"clay", "smooth", "inflate", "move", "flatten", "crease", "pinch", "twist", "mask", "build", "scrape", "nudge", "texture", "paint", "blend"};
        static const char* tips[] = {"ball", "cube", "cylinder"}; static const char* patterns[] = {"even", "bumps", "scales", "cracks", "stone"};
        Stroke s; const String t = c.get("tool", "clay"), p = c.get("tip", "ball"); bool known = false;
        for (int i = 0; i < 15; ++i) if (t == names[i]) { s.tool = Tool(i); known = true; }
        if (!known) return fail("The tool is not known: " + t);
        for (int i = 0; i < 3; ++i) if (p == tips[i]) s.tip = Tip(i);
        s.reverse = c.get("reverse", false); s.mirror = c.get("mirror", false); s.mirror_x = num("mirror_x", 0);
        const Vector2 axis = c.get("axis", Vector2()); s.around = std::max(1, std::min(32, int(num("around", 1)))); s.axis_x = float(axis.x); s.axis_y = float(axis.y);
        const String look = c.get("pattern", "bumps"); for (int i = 0; i < 5; ++i) if (look == patterns[i]) s.pattern = occuclay::Pattern(i);
        s.ink = inkOf(c);
        s.grain = num("grain", 1); if (!(s.grain > 0) || !std::isfinite(s.grain)) return fail("The size of the pattern is not correct.");
        return add(cmd, [s](Clay& k) { k.begin(s); return good(); });
    }
    if (cmd == "stroke.end") return add(cmd, [](Clay& k) {
        k.end(); return good();
    });
    if (cmd == "cancel") { std::lock_guard<std::mutex> l(m_); if (busy_ && running_ != "stroke.move" && running_ != "coarser") clay_.stop = true; return good(); }
    if (cmd == "undo") return add(cmd, [](Clay& k) { return k.undo() ? good() : fail("There is no step to undo."); });
    if (cmd == "redo") return add(cmd, [](Clay& k) { return k.redo() ? good() : fail("There is no step to do again."); });
    if (cmd == "clear") {                       // New clay with this step
        const float s = num("step", 1);
        if (!(s > 0)) return fail("The step must be more than 0.");
        return add(cmd, [s](Clay& k) { k.clear(); k.step = s; k.origin = V3(); return good(); });
    }
    if (cmd == "ball") { const V3 p = v3(c.get("center", Vector3())); const float r = num("radius", 10); return add(cmd, [p, r](Clay& k) { if (!(r > 0) || r / k.step > 400) throw occuclay::Error("The ball is too large for this resolution."); k.ball(p, r); return good(); }); }
    if (cmd == "solid") {                       // Godot has the corners of a triangle in the opposite sequence. Here, the sequence has no effect.
        const PackedVector3Array f = c.get("faces", PackedVector3Array()); const String how = c.get("how", "add"); const occuclay::Rgba ink = inkOf(c); const float gap = num("gap", 0), mx = num("mirror_x", 0); const bool mirror = c.get("mirror", false), protect = c.get("protect", false), masked = c.get("masked", false);
        const Vector2 axis = c.get("axis", Vector2()); const int around = std::max(1, std::min(32, int(num("around", 1))));
        if (f.size() < 12) return fail("The solid has no surface.");
        return add(cmd, [=](Clay& k) {
            std::vector<V3> p(static_cast<size_t>(f.size())); const Vector3* q = f.ptr();
            for (size_t i = 0; i < p.size(); ++i) p[i] = {float(q[i].x), float(q[i].y), float(q[i].z)};
            std::vector<std::vector<V3>> all{p}; if (mirror) { for (V3& o : p) o.x = 2 * mx - o.x; all.push_back(std::move(p)); }
            const size_t first = all.size();
            for (int i = 1; i < around; ++i) for (size_t j = 0; j < first; ++j) {
                const float a = 6.2831853f * float(i) / float(around), co = std::cos(a), si = std::sin(a), ax = float(axis.x), ay = float(axis.y); std::vector<V3> q = all[j];
                for (V3& o : q) o = {ax + co * (o.x - ax) - si * (o.y - ay), ay + si * (o.x - ax) + co * (o.y - ay), o.z};
                all.push_back(std::move(q));
            }
            k.ink = ink; k.solid(all, how == "cut" ? Join::Cut : how == "common" ? Join::Common : Join::Add, gap, protect, masked);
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
    if (cmd == "mask.grow") { const int n = std::max(-32, std::min(32, int(num("steps", 3)))); return add(cmd, [n](Clay& k) { k.growMask(n); return good(); }); }
    if (cmd == "mask.soft") { const int n = std::max(1, std::min(32, int(num("steps", 3)))); return add(cmd, [n](Clay& k) { k.softMask(n); return good(); }); }
    if (cmd == "paint.all") { const occuclay::Rgba ink = inkOf(c); return add(cmd, [ink](Clay& k) { k.paintAll(ink); return good(); }); }
    if (cmd == "paint.pick") {                  // The color at a position. "color" is not in the result if there is no paint.
        const V3 p = v3(c.get("point", Vector3())); return add(cmd, [p](Clay& k) { Dictionary d = good(); const occuclay::Rgba t = k.colorAt(p); if (t[3] > 127) d["color"] = Color(t[0] / 255.f, t[1] / 255.f, t[2] / 255.f); return d; });
    }
    if (cmd == "pose") { const Transform3D t = c.get("transform", Transform3D()); const occuclay::M3 b = turnOf(t.basis); const V3 o = v3(t.origin); return add(cmd, [b, o](Clay& k) { k.pose(b, o); return good(); }); }
    if (cmd == "free") { const size_t most = size_t(std::max(0.f, num("most", 20000))); return add(cmd, [this, most](Clay& k) {
        Clay s(k.pool.threads()); const bool less = smaller(k, kFile / 2, s, true); occuclay::Mesh m = (less ? s : k).freePart(); occuclay::thin(m, most); Dictionary d = good(); d["version"] = int64_t(version_);
        if (!m.tri.empty()) d["mesh"] = arrays(m);
        return d;
    }); }
    if (cmd == "deform") {
        static const char* names[] = {"bend", "twist", "taper", "stretch"}; const String t = c.get("how", ""); int how = -1; for (int i = 0; i < 4; ++i) if (t == names[i]) how = i;
        if (how < 0) return fail("The function is not known: " + t);
        const int axis = int(num("axis", 2)); const float v = num("amount", 0); return add(cmd, [=](Clay& k) { k.deform(occuclay::Deform(how), axis, v); return good(); });
    }
    if (cmd == "divide" || cmd == "shell") {    // "path" gets the data of a new sculpture.
        const std::string path = String(c.get("path", "")).utf8().get_data(); const V3 p = v3(c.get("point", Vector3())), n = v3(c.get("normal", Vector3(0, 0, 1))); const float wall = num("thickness", 0); const bool two = cmd == "divide";
        return add(cmd, [=](Clay& k) {
            Clay o(k.pool.threads()); if (two) k.divide(p, n, o); else k.shell(wall, o);
            Dictionary d = good(); occuclay::writeBase64(fileData(o, d), path); return d;
        });
    }
    if (cmd == "hollow") { const float w = num("wall", 0); return add(cmd, [w](Clay& k) { occuclay::Hollow h = k.hollow; h.wall = w; k.setHollow(h); return good(); }); }
    if (cmd == "hole") {
        const occuclay::Hole q{v3(c.get("point", Vector3())), v3(Vector3(c.get("direction", Vector3(0, 0, -1))).normalized()), num("radius", 1)};
        return add(cmd, [q](Clay& k) { occuclay::Hollow h = k.hollow; if (!(h.wall > 0)) throw occuclay::Error("Make the sculpture hollow first."); h.holes.push_back(q); k.setHollow(h); return good(); });
    }
    if (cmd == "hole.remove") { const int n = int(num("number", -1)); return add(cmd, [n](Clay& k) { occuclay::Hollow h = k.hollow; if (n < 0 || size_t(n) >= h.holes.size()) throw occuclay::Error("The opening does not exist."); h.holes.erase(h.holes.begin() + n); k.setHollow(h); return good(); }); }
    if (cmd == "inside") { const size_t most = size_t(std::max(0.f, num("most", 0))); return add(cmd, [this, most](Clay& k) {
        Clay s(k.pool.threads()); occuclay::Inside i = (smaller(k, kFile / 2, s) && (s.hollow.wall > 0 || !(k.hollow.wall > 0)) ? s : k).inside(); occuclay::thin(i.mesh, most); Dictionary d = good();
        d["closed"] = int64_t(i.closed); d["unused"] = int64_t(i.unused); d["space"] = i.empty; d["version"] = int64_t(version_);
        i.mesh.tint = (s.tints.empty() ? k : s).colors(i.mesh.pos); if (!i.mesh.tri.empty()) d["mesh"] = arrays(i.mesh);
        return d;
    }); }
    if (cmd == "loose") return add(cmd, [](Clay& k) { const size_t n = k.removeLoose(); Dictionary d = good(); d["count"] = int64_t(n); return d; });
    if (cmd == "load") {                        // The text from "data", or a file with this text
        const String s = c.get("data", ""), path = c.get("path", ""); const bool remove = c.get("remove", false);
        return add(cmd, [s, path, remove](Clay& k) {
            const auto bad = [] { throw occuclay::Error("The data of the sculpture is damaged."); };
            std::vector<uint8_t> a;
            if (path.is_empty()) { const PackedByteArray b = Marshalls::get_singleton()->base64_to_raw(s); a.assign(b.ptr(), b.ptr() + b.size()); } else { a = occuclay::readBase64(path.utf8().get_data()); if (remove) std::remove(path.utf8().get_data()); }
            if (a.size() < 9) bad();
            const auto number = [&](size_t at) { int64_t n; std::memcpy(&n, a.data() + at, 8); return n; };
            const auto unpack = [&](size_t at, int64_t size, int64_t n, std::vector<uint8_t>& o) {
                if (n < 32 || n > kLargest) bad();
                PackedByteArray p; p.resize(size); std::memcpy(p.ptrw(), a.data() + at, size_t(size)); const PackedByteArray d = p.decompress(n, FileAccess::COMPRESSION_ZSTD);
                if (d.size() != n) bad();
                o.assign(d.ptr(), d.ptr() + n);
            };
            size_t at = 8;
            if (number(0) != kParts) { std::vector<uint8_t> o; unpack(8, int64_t(a.size()) - 8, number(0), o); k.load(o.data(), o.size()); return good(); }
            k.load([&](std::vector<uint8_t>& o) {
                if (at == a.size()) return false;
                if (a.size() - at < 16 || number(at + 8) < 1 || uint64_t(number(at + 8)) > a.size() - at - 16) bad();
                unpack(at + 16, number(at + 8), number(at), o); at += 16 + size_t(number(at + 8)); return true;
            });
            return good();
        });
    }
    if (cmd == "data") {                        // The result has the text for the part file, or "path" gets it.
        const std::string path = String(c.get("path", "")).utf8().get_data();
        return add(cmd, [this, path](Clay& k) {
            Dictionary d = good(); d["version"] = int64_t(version_); const std::vector<uint8_t> o = fileData(k, d);
            if (!path.empty()) { occuclay::writeBase64(o, path); return d; }
            PackedByteArray b; b.resize(int64_t(o.size())); std::memcpy(b.ptrw(), o.data(), o.size()); d["data"] = Marshalls::get_singleton()->raw_to_base64(b);
            return d;
        });
    }
    if (cmd == "write") {                       // A PLY file with all triangles. most: a lower resolution, if there are too many triangles
        const std::string path = String(c.get("path", "")).utf8().get_data(); const int64_t most = int64_t(num("most", 0)); const bool color = c.has("color"); const occuclay::Rgba base = inkOf(c);   // color: of the places without paint. Without it, the file has no colors.
        return add(cmd, [path, most, color, base](Clay& k) {
            Dictionary d = good(); occuclay::Mesh m = fewer(k, most, d); if (color) occuclay::mixTint(m, base); else m.tint.clear();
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

void VrClay::clear_views(Views& l) {
    if (RenderingServer::get_singleton()) for (auto& v : l) remove(v.second);
    l.clear();
}

void VrClay::remove(View& v) {
    RenderingServer* rs = RenderingServer::get_singleton();
    if (v.instance.is_valid()) rs->free_rid(v.instance);
    if (v.mesh.is_valid()) rs->free_rid(v.mesh);
}

void VrClay::show(occuclay::Area a, const occuclay::Mesh& m) {
    RenderingServer* rs = RenderingServer::get_singleton();
    View& v = views_[a]; v.triangles = m.tri.size() / 3; v.unused = 0;
    if (m.tri.empty()) { if (occuclay::levelOf(a)) empty_.insert(a); } else empty_.erase(a);
    if (v.mesh.is_valid()) rs->mesh_clear(v.mesh);
    else if (m.tri.empty()) return;
    else {
        v.mesh = rs->mesh_create(); v.instance = rs->instance_create();
        rs->instance_set_base(v.instance, v.mesh);
        rs->instance_geometry_set_cast_shadows_setting(v.instance, RenderingServer::SHADOW_CASTING_SETTING_OFF);
        if (is_inside_tree()) { rs->instance_set_scenario(v.instance, get_world_3d()->get_scenario()); rs->instance_set_transform(v.instance, get_global_transform()); }
        rs->instance_set_visible(v.instance, v.shown && is_visible_in_tree());
        if (material_.is_valid()) rs->instance_geometry_set_material_override(v.instance, material_->get_rid());
    }
    if (!m.tri.empty()) rs->mesh_add_surface_from_arrays(v.mesh, RenderingServer::PRIMITIVE_TRIANGLES, arrays(m));
}

void VrClay::arrange() {
    bool missing = false; const auto ready = [this](occuclay::Area a) { return views_.count(a) != 0 && !empty_.count(a); };
    const std::vector<occuclay::Area> l = occuclay::cover(all_, want_, ready, missing); const occuclay::Areas now(l.begin(), l.end());
    RenderingServer* rs = RenderingServer::get_singleton();
    const bool visible = is_visible_in_tree();
    if (missing && !old_.empty()) return;       // The old areas stay until the new ones are ready.
    clear_views(old_);
    for (auto& [a, v] : views_) if (const bool on = now.count(a) != 0; on != v.shown) { v.shown = on; if (v.instance.is_valid()) rs->instance_set_visible(v.instance, on && visible); }
}

int64_t VrClay::look(const Vector3& eye, const Vector3& forward, int64_t most) {
    if (!is_visible_in_tree() || all_.empty()) return 0;
    const Transform3D t = get_global_transform().affine_inverse(); const Vector3 f = t.basis.xform(forward);
    if (!eye.is_finite() || !f.is_finite() || f.is_zero_approx()) return 0;
    occuclay::Look k = from_grid_; k.eye = v3(t.xform(eye)); k.forward = v3(f.normalized()); k.most = size_t(std::max<int64_t>(0, most));
    const occuclay::Choice c = occuclay::choose(all_, k, occuclay::Areas(want_.begin(), want_.end()), empty_);
    want_ = c.areas; arrange();
    occuclay::Areas used(want_.begin(), want_.end()); std::deque<occuclay::Area> need; std::vector<occuclay::Area> free;
    for (occuclay::Area a : want_) if (!views_.count(a)) need.push_back(a);
    // An area stays for some seconds after its last use, because the user can look at it again.
    size_t all = 0, seen = 0; for (auto& [a, v] : views_) all += v.triangles;
    for (auto& [a, v] : views_) { if (v.shown) { used.insert(a); if (occuclay::visible(a, k)) seen += v.triangles; } if (used.count(a)) v.unused = 0; else if (++v.unused > 50 || all > 3 * k.most) free.push_back(a); }
    bool wake;
    { std::lock_guard<std::mutex> l(m_); if (reset_) return int64_t(seen); need_ = std::move(need); free_ = std::move(free); used_ = std::move(used); most_ = k.most; wake = in_need(); }
    if (wake) wake_.notify_one();
    return int64_t(seen);
}

void VrClay::set_material(const Ref<Material>& m) {
    material_ = m;
    RenderingServer* rs = RenderingServer::get_singleton();
    for (Views* l : {&views_, &old_}) for (auto& v : *l) if (v.second.instance.is_valid()) rs->instance_geometry_set_material_override(v.second.instance, m.is_valid() ? m->get_rid() : RID());
}

void VrClay::poll() {
    std::vector<std::pair<occuclay::Area, Piece>> now; std::deque<std::pair<String, Dictionary>> done; bool other = false;
    {
        std::lock_guard<std::mutex> l(m_);
        if (reset_) {                           // The visible areas stay until the new ones are ready.
            reset_ = false; other = true; if (old_.empty()) old_.swap(views_); else clear_views(views_);
            for (auto it = old_.begin(); it != old_.end();) if (it->second.shown) ++it; else { remove(it->second); it = old_.erase(it); }
            all_.clear(); empty_.clear(); want_ = start_;
        }
        if (!counts_.empty()) {
            other = true; from_grid_.step = facts_.step; from_grid_.origin = facts_.origin;
            for (const auto& q : counts_) if (q.second) all_[q.first] = q.second; else all_.erase(q.first);
            counts_.clear();
        }
        size_t n = 0;                           // First the areas that the user sees now
        for (const bool first : {true, false}) for (auto it = pieces_.begin(); it != pieces_.end() && n < kUpload * 3;) {
            const auto v = views_.find(it->first); const bool seen = it->second.gone || (v != views_.end() && v->second.shown);
            if (seen != first) { ++it; continue; }
            n += it->second.mesh.tri.size() * (seen ? 1 : 2); now.push_back({it->first, std::move(it->second)}); it = pieces_.erase(it);
        }
        done.swap(results_);
    }
    if (!now.empty() || other) {
        occuclay::Areas there(want_.begin(), want_.end());
        for (const auto& [a, p] : now) {
            if (p.gone) { if (const auto it = views_.find(a); it != views_.end()) { remove(it->second); views_.erase(it); } empty_.erase(a); continue; }
            show(a, p.mesh);
            bool found = false; for (occuclay::Area b = a;; b = occuclay::parentOf(b)) { found |= there.count(b) != 0; if (found || occuclay::levelOf(b) == occuclay::kLevels - 1) break; }
            if (!found) { want_.push_back(a); there.insert(a); }   // Clay at a new place
        }
        want_.erase(std::remove_if(want_.begin(), want_.end(), [this](occuclay::Area a) { return !all_.count(a); }), want_.end());
        arrange();
    }
    for (const auto& r : done) {
        if (!r.second["ok"]) emit_signal("command_failed", r.first, r.second["error"]);
        emit_signal("finished", r.first, r.second);
    }
}

void VrClay::_notification(int what) {
    RenderingServer* rs = RenderingServer::get_singleton();
    const auto each = [this](const auto& f) { for (Views* l : {&views_, &old_}) for (auto& v : *l) if (v.second.instance.is_valid()) f(v.second); };
    switch (what) {
        case NOTIFICATION_ENTER_TREE: set_notify_transform(true); set_process_internal(true); each([&](View& v) { rs->instance_set_scenario(v.instance, get_world_3d()->get_scenario()); }); break;
        case NOTIFICATION_EXIT_TREE: each([&](View& v) { rs->instance_set_scenario(v.instance, RID()); }); break;
        case NOTIFICATION_TRANSFORM_CHANGED: each([&](View& v) { rs->instance_set_transform(v.instance, get_global_transform()); }); break;
        case NOTIFICATION_VISIBILITY_CHANGED: each([&](View& v) { rs->instance_set_visible(v.instance, v.shown && is_visible_in_tree()); }); break;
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
