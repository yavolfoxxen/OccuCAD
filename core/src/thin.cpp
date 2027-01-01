// SPDX-License-Identifier: LGPL-2.1-or-later
#include "thin.h"
#include "formats.h"
#include <BRepBuilderAPI_Copy.hxx>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#ifdef __linux__
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif
namespace vrcad {
namespace {
constexpr double kAngle = 30;             // Degrees between the two faces. At a larger angle, the place is a sharp edge and not a wall.
constexpr size_t kMost = 100000;          // triangles for the colors of one object
constexpr size_t kRaw = 2000000;          // triangles before "fewer" makes them larger
constexpr double kPieces = 150000;        // The large triangles of one object become approximately this number of pieces.
constexpr size_t kMore = 600000;          // Most rays for the small pieces at the limit of a thin area
struct P { double x, y, z; };
P operator-(P a, P b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
P operator+(P a, P b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
P operator*(P a, double k) { return {a.x * k, a.y * k, a.z * k}; }
double dot(P a, P b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
P cross(P a, P b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
double length(P a) { return std::sqrt(dot(a, a)); }
P corner(const Mesh& m, int tri, int k) { const float* f = &m.pos[3 * (size_t)m.tri[3 * (size_t)tri + k]]; return {f[0], f[1], f[2]}; }
struct Exit { double t = INFINITY, across = -1; };   // across: the cosine of the angle between the ray and the direction out of the object
// The first place where the ray goes out of the object. It ignores a triangle where the ray goes in, and all that is farther than "most".
Exit leave(const Mesh& m, P o, P d, double most) {
    Exit h; h.t = most; const Bvh& b = m.bvh; const double oo[3] = {o.x, o.y, o.z}, dd[3] = {d.x, d.y, d.z}; bool found = false;
    auto box = [&](const Bvh::Node& n, double& at) {
        double t0 = -1e-3, t1 = h.t;
        for (int a = 0; a < 3; ++a) {
            const double lo = n.lo[a] - 1e-4, hi = n.hi[a] + 1e-4; if (std::fabs(dd[a]) < 1e-300) { if (oo[a] < lo || oo[a] > hi) return false; continue; }
            double x = (lo - oo[a]) / dd[a], y = (hi - oo[a]) / dd[a]; if (x > y) std::swap(x, y); t0 = std::max(t0, x); t1 = std::min(t1, y); if (t0 > t1) return false;
        }
        at = t0; return true;
    };
    std::pair<int, double> stack[128]; int top = 0; double t = 0; if (b.nodes.empty() || !box(b.nodes[0], t)) { h.t = INFINITY; return h; } stack[top++] = {0, t};
    while (top) {
        const auto [i, from] = stack[--top]; if (from > h.t) continue; const Bvh::Node& n = b.nodes[(size_t)i];
        if (!n.count) {
            if (top + 2 > 128) continue;
            double x = 0, y = 0; const bool l = box(b.nodes[(size_t)i + 1], x), r = box(b.nodes[(size_t)n.right], y);   // The nearer child is first.
            if (l && r) { if (x < y) { stack[top++] = {n.right, y}; stack[top++] = {i + 1, x}; } else { stack[top++] = {i + 1, x}; stack[top++] = {n.right, y}; } }
            else if (l) stack[top++] = {i + 1, x}; else if (r) stack[top++] = {n.right, y};
            continue;
        }
        for (int k = n.first; k < n.first + n.count; ++k) {
            const int q = b.order[(size_t)k]; const P p = corner(m, q, 0), e = corner(m, q, 1) - p, f = corner(m, q, 2) - p, w = cross(e, f);
            const double det = dot(w, d); if (!(det > 0)) continue;   // The ray goes in here, or is parallel.
            const P s = o - p, g = cross(s, d); const double u = -dot(f, g) / det, v = dot(e, g) / det; if (u < -1e-9 || v < -1e-9 || u + v > 1 + 1e-9) continue;
            const double at = -dot(w, s) / det; if (at < -1e-4 || at > h.t) continue;
            h.t = at; h.across = det / length(w); found = true;
        }
    }
    h.t = found ? std::max(h.t, 0.0) : INFINITY; return h;
}
struct Search {   // Sends a ray from each piece of the faces to the opposite side.
    const Mesh& m; double limit, fine; ThinObject& out; const std::atomic<bool>& stop; double lift = 0, least = 0, best = INFINITY; P n{}; size_t more = 0;
    // True if the full piece is thin. It is then in out.tri.
    bool part(P a, P b, P c, int depth) {
        if (stop) return false;
        const double x = length(b - a), y = length(c - b), z = length(a - c), side = std::max({x, y, z}); if (depth > 40) return false;
        auto halves = [&] {
            const size_t was = out.tri.size(); bool one, two;   // The longest side gets a new corner.
            if (side == x) { const P q = (a + b) * 0.5; one = part(a, q, c, depth + 1); two = part(q, b, c, depth + 1); }
            else if (side == y) { const P q = (b + c) * 0.5; one = part(a, b, q, depth + 1); two = part(a, q, c, depth + 1); }
            else { const P q = (c + a) * 0.5; one = part(a, b, q, depth + 1); two = part(q, b, c, depth + 1); }
            if (!one || !two) return false;
            out.tri.resize(was); add(a, b, c); return true;   // One triangle is sufficient for a thin area of all pieces.
        };
        if (side > fine) return halves();
        const P q = (a + b + c) * (1.0 / 3); const double most = std::max(limit, std::min(best, 1e6)) + side; const Exit e = leave(m, q, n * -1.0, most);
        if (!(e.t < most) || e.across < least) return false;
        // On an inclined opposite side, the wall is different at the corners of the piece. Near the limit, or near the smallest wall, smaller pieces are necessary.
        const double r = std::max({length(a - q), length(b - q), length(c - q)}) * std::sqrt(std::max(0.0, 1 / (e.across * e.across) - 1)), low = e.t - r, step = std::max(limit / 8, e.t / 50);
        if (side > step && r > step / 20 && more < kMore && ((low < limit && e.t + r > limit) || low < best)) { if (e.t < best) note(e.t, q); more += 2; return halves(); }
        if (e.t < best) note(e.t, q);
        if (e.t >= limit) return false;
        out.area += length(cross(b - a, c - a)) / 2; add(a, b, c); return out.tri.size() / 9 < kRaw;
    }
    void note(double t, P q) { best = t; out.at = {q.x, q.y, q.z}; out.n = {n.x, n.y, n.z}; }
    void add(P a, P b, P c) { if (out.tri.size() / 9 < kRaw) for (const P& k : {a, b, c}) { out.tri.push_back((float)(k.x + n.x * lift)); out.tri.push_back((float)(k.y + n.y * lift)); out.tri.push_back((float)(k.z + n.z * lift)); } }   // lift: the colors must be in front of the triangles of the display.
};
// A sculpture can have very many small triangles. All corners in one cell of a grid become one corner, and triangles without an area go away.
// The two sides of a wall can be in the same cell. Thus the key also has the main direction of the triangle.
void fewer(std::vector<float>& tri, double area) {
    for (double cell = std::sqrt(2 * area / kMost); tri.size() / 9 > kMost; cell *= 1.3) {
        std::unordered_map<uint64_t, std::array<float, 3>> first; size_t to = 0;
        for (size_t i = 0; i + 8 < tri.size(); i += 9) {
            const float* f = &tri[i]; const P a{f[0], f[1], f[2]}, w = cross(P{f[3], f[4], f[5]} - a, P{f[6], f[7], f[8]} - a); const double d[3] = {w.x, w.y, w.z};
            int main = 0; for (int k = 1; k < 3; ++k) if (std::fabs(d[k]) > std::fabs(d[main])) main = k;
            float q[9]; for (int c = 0; c < 3; ++c) {
                uint64_t key = (uint64_t)(2 * main + (d[main] < 0)); for (int k = 0; k < 3; ++k) key = key << 20 | ((uint64_t)(int64_t)std::floor(f[3 * c + k] / cell) & 0xfffff);
                const auto& v = first.try_emplace(key, std::array<float, 3>{f[3 * c], f[3 * c + 1], f[3 * c + 2]}).first->second; std::copy(v.begin(), v.end(), q + 3 * c);
            }
            if (std::equal(q, q + 3, q + 3) || std::equal(q, q + 3, q + 6) || std::equal(q + 3, q + 6, q + 6)) continue;
            std::copy(q, q + 9, tri.begin() + (std::ptrdiff_t)to); to += 9;
        }
        tri.resize(to);
    }
}
Mesh meshOf(const ThinPart& p, double limit) {
    if (p.path.empty()) { const TopoDS_Shape s = BRepBuilderAPI_Copy(p.shape, true, false).Shape(); Mesh m = tessellate(s, std::max(limit / 100, 1e-3)); if (m.bvh.nodes.empty()) buildBvh(m); return m; }
    Mesh m; double volume = 0;
    for (auto& t : readMesh(readFile(p.path), "ply")) { const int o = (int)m.pos.size() / 3; for (auto& q : t.pos) for (double k : {q.x, q.y, q.z}) m.pos.push_back((float)k); for (int i : t.tri) m.tri.push_back(o + i); }
    for (int t = 0; t < (int)m.tri.size() / 3; ++t) volume += dot(corner(m, t, 0), cross(corner(m, t, 1), corner(m, t, 2)));
    if (volume < 0) for (size_t i = 0; i + 2 < m.tri.size(); i += 3) std::swap(m.tri[i + 1], m.tri[i + 2]);   // All triangles had the opposite direction.
    buildBvh(m); return m;
}
}
void ThinCheck::work(Job& j, std::vector<ThinPart> in, double limit) {
#ifdef __linux__
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 10);   // The other threads use this processor first.
#endif
    double done = 0;
    for (auto& p : in) {
        if (j.stop) break;
        ThinObject o; o.id = p.id; o.solid = p.path.empty();
        try {
            const Mesh m = meshOf(p, limit); const int n = (int)m.tri.size() / 3; if (j.stop) break;
            // The size of the pieces: small for a small object. A very large object gets larger pieces, so that the time has a limit.
            double area = 0; for (int t = 0; t < n; ++t) { const P a = corner(m, t, 0); area += length(cross(corner(m, t, 1) - a, corner(m, t, 2) - a)) / 2; }
            const double fine = std::max(limit / 2, std::sqrt(3 * area / kPieces)), error = limit / 50 + 1e-4;   // The triangles of a curved face have this error.
            Search s{m, limit - error, fine, o, j.stop}; s.least = std::cos(kAngle * std::acos(-1.0) / 180); s.lift = o.solid ? displayAccuracy(diagonal(p.shape)) : 0.02;
            for (int t = 0; t < n && !j.stop; ++t) {
                if (t % 256 == 0) j.progress = (done + (double)t / n) / (double)in.size();
                const P a = corner(m, t, 0), b = corner(m, t, 1), c = corner(m, t, 2), w = cross(b - a, c - a); const double l = length(w); if (!(l > 1e-12)) continue;
                s.n = w * (1 / l); s.part(a, b, c, 0);
            }
            fewer(o.tri, o.area); if (s.best < INFINITY) { o.wall = s.best; o.kind = s.best < s.limit ? ThinObject::Thin : ThinObject::Good; }
        } catch (...) { o.kind = ThinObject::Unknown; o.tri.clear(); o.area = 0; }
        if (j.stop && o.kind != ThinObject::Thin) break;   // A part of the object has no result. A thin wall is a result.
        j.progress = ++done / (double)in.size(); std::lock_guard<std::mutex> l(j.m); j.s.objects.push_back(std::move(o));
    }
    std::lock_guard<std::mutex> l(j.m); j.s.running = false;
}
void ThinCheck::start(std::vector<ThinPart> parts, double limit) {
    clear(); job_ = std::make_unique<Job>(); job_->s.running = true; job_->s.total = (int)parts.size();
    job_->run = std::thread([j = job_.get(), p = std::move(parts), limit]() mutable { work(*j, std::move(p), limit); });
}
void ThinCheck::stop() { if (job_) job_->stop = true; }
void ThinCheck::clear() {
    if (job_) { job_->stop = true; old_.push_back(std::move(job_)); }
    old_.erase(std::remove_if(old_.begin(), old_.end(), [](auto& j) { { std::lock_guard<std::mutex> l(j->m); if (j->s.running) return false; } j->run.join(); return true; }), old_.end());
}
ThinCheck::~ThinCheck() { clear(); for (auto& j : old_) j->run.join(); }
ThinState ThinCheck::state() const {
    ThinState r; if (!job_) return r; std::lock_guard<std::mutex> l(job_->m);
    r.running = job_->s.running; r.progress = job_->progress; r.total = job_->s.total;
    for (auto& o : job_->s.objects) { ThinObject q; q.id = o.id; q.solid = o.solid; q.kind = o.kind; q.wall = o.wall; q.area = o.area; q.at = o.at; q.n = o.n; r.objects.push_back(q); } return r;
}
std::vector<float> ThinCheck::triangles(int i) const { if (!job_) return {}; std::lock_guard<std::mutex> l(job_->m); return i >= 0 && i < (int)job_->s.objects.size() ? job_->s.objects[(size_t)i].tri : std::vector<float>(); }
}
