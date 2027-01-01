// SPDX-License-Identifier: LGPL-2.1-or-later
#include "touch.h"
#include "fit.h"
#include <algorithm>
#include <cmath>
#ifdef __linux__
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif
namespace vrcad {
namespace {
constexpr double kDeep = 0.05;      // mm
constexpr size_t kMost = 20000;     // triangles for one step
Vec3 mid(Vec3 a, Vec3 b) { return {(a.x + b.x) / 2, (a.y + b.y) / 2, (a.z + b.z) / 2}; }
double far(Vec3 a, Vec3 b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }
bool inside(const Mesh& m, Vec3 p) {   // Two of three directions decide, because a ray can hit an edge.
    const auto& b = m.bvh.nodes[0]; if (p.x < b.lo[0] || p.x > b.hi[0] || p.y < b.lo[1] || p.y > b.hi[1] || p.z < b.lo[2] || p.z > b.hi[2]) return false;
    static const Vec3 dirs[3] = {{0.5377, 0.2213, 0.8136}, {-0.3119, 0.9012, 0.3011}, {0.2007, -0.6513, -0.7318}}; int yes = 0;
    for (int i = 0; i < 3; ++i) { const MeshHit h = rayMesh(m, p, dirs[i]); yes += h.tri >= 0 && h.n.x * dirs[i].x + h.n.y * dirs[i].y + h.n.z * dirs[i].z > 0; if (i == 1 && yes != 1) break; }
    return yes >= 2;
}
struct Cut {   // The parts of triangles that are in "in"
    const Mesh& in; double fine; gp_Trsf back; std::vector<float>& out; const std::atomic<bool>& stop; bool any = false;
    bool deep(Vec3 p) const { return meshDistance(in, p, kDeep) >= kDeep && inside(in, p); }
    void keep(Vec3 a, Vec3 b, Vec3 c) { any = true; for (Vec3 p : {a, b, c}) { gp_Pnt q(p.x, p.y, p.z); q.Transform(back); out.push_back((float)q.X()); out.push_back((float)q.Y()); out.push_back((float)q.Z()); } }
    void part(Vec3 a, Vec3 b, Vec3 c, int depth) {
        if (stop || out.size() / 9 >= kMost) return;
        const Vec3 m{(a.x + b.x + c.x) / 3, (a.y + b.y + c.y) / 3, (a.z + b.z + c.z) / 3}; const double r = std::max({far(a, m), far(b, m), far(c, m)});
        if (meshDistance(in, m, r + kDeep) >= r + kDeep) { if (inside(in, m)) keep(a, b, c); return; }   // The surface is not near: the full triangle is on one side.
        if (r <= fine || depth > 12) { if (deep(m) || deep(a) || deep(b) || deep(c)) keep(a, b, c); return; }
        const Vec3 x = mid(a, b), y = mid(b, c), z = mid(c, a); part(a, x, z, depth + 1); part(x, b, y, depth + 1); part(z, y, c, depth + 1); part(x, y, z, depth + 1);
    }
};
double sizeOf(const Mesh& m) { const auto& b = m.bvh.nodes[0]; return std::hypot(b.hi[0] - b.lo[0], b.hi[1] - b.lo[1], b.hi[2] - b.lo[2]); }
}
void touchOf(const TouchPart& a, const TouchPart& b, TouchResult& out, const std::atomic<bool>& stop) {
    if (a.mesh->bvh.nodes.empty() || b.mesh->bvh.nodes.empty()) return;
    const double fine = std::max(0.1, std::min(sizeOf(*a.mesh), sizeOf(*b.mesh)) / 30); bool any = false;
    for (int k = 0; k < 2; ++k) {
        const TouchPart &p = k ? b : a, &q = k ? a : b; const gp_Trsf t = q.pose.Inverted() * p.pose; Cut c{*q.mesh, fine, q.pose, out.tri, stop}; const auto& box = q.mesh->bvh.nodes[0];
        std::vector<Vec3> v(p.mesh->pos.size() / 3); for (size_t i = 0; i < v.size(); ++i) { gp_Pnt x(p.mesh->pos[3 * i], p.mesh->pos[3 * i + 1], p.mesh->pos[3 * i + 2]); x.Transform(t); v[i] = {x.X(), x.Y(), x.Z()}; }
        for (size_t i = 0; i + 2 < p.mesh->tri.size() && !stop; i += 3) {
            const Vec3 x = v[p.mesh->tri[i]], y = v[p.mesh->tri[i + 1]], z = v[p.mesh->tri[i + 2]];
            if (std::min({x.x, y.x, z.x}) > box.hi[0] || std::max({x.x, y.x, z.x}) < box.lo[0] || std::min({x.y, y.y, z.y}) > box.hi[1] || std::max({x.y, y.y, z.y}) < box.lo[1] || std::min({x.z, y.z, z.z}) > box.hi[2] || std::max({x.z, y.z, z.z}) < box.lo[2]) continue;
            c.part(x, y, z, 0);
        }
        any |= c.any;
    }
    if (any) out.pairs.push_back({a.body, b.body});
}
static bool samePose(const gp_Trsf& a, const gp_Trsf& b) { for (int i = 1; i <= 3; ++i) for (int k = 1; k <= 4; ++k) if (std::fabs(a.Value(i, k) - b.Value(i, k)) > 1e-6) return false; return true; }
void TouchCheck::loop() {
#ifdef __linux__
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 10);   // The picture uses the processor first.
#endif
    for (;;) {
        std::vector<TouchPart> p; { std::unique_lock<std::mutex> l(m_); cv_.wait(l, [&] { return end_ || next_; }); if (end_) return; p = std::move(*next_); next_.reset(); stop_ = false; }
        TouchResult r; try { for (size_t a = 0; a < p.size(); ++a) for (size_t b = a + 1; b < p.size() && !stop_; ++b) if (!samePose(p[a].pose, p[b].pose)) touchOf(p[a], p[b], r, stop_); } catch (...) {}   // Solids that move together do not touch more than before.
        std::lock_guard<std::mutex> l(m_); if (stop_) { r.pairs.clear(); r.tri.clear(); } r.serial = r_.serial + 1; r.running = next_.has_value(); r_ = std::move(r);
    }
}
void TouchCheck::move(std::vector<TouchPart> parts) {
    std::lock_guard<std::mutex> l(m_); next_ = std::move(parts); r_.running = true; if (!run_.joinable()) run_ = std::thread([this] { loop(); }); cv_.notify_all();
}
void TouchCheck::clear() { std::lock_guard<std::mutex> l(m_); next_.reset(); stop_ = true; r_.pairs.clear(); r_.tri.clear(); r_.running = false; ++r_.serial; }
TouchCheck::~TouchCheck() { { std::lock_guard<std::mutex> l(m_); end_ = true; stop_ = true; } cv_.notify_all(); if (run_.joinable()) run_.join(); }
TouchResult TouchCheck::result(bool triangles) const { std::lock_guard<std::mutex> l(m_); if (triangles) return r_; TouchResult q; q.serial = r_.serial; q.running = r_.running; q.pairs = r_.pairs; return q; }
}
