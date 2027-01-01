// SPDX-License-Identifier: LGPL-2.1-or-later
#include "fit.h"
#include <BRepAdaptor_Surface.hxx>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <Message_ProgressIndicator.hxx>
#include <Message_ProgressRange.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopoDS.hxx>
#include <algorithm>
#include <cmath>
#ifdef __linux__
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif
namespace vrcad {
namespace {
constexpr double kThin = 2e-4;          // mm. A thinner overlap comes from the tolerances of two faces that only touch.
constexpr size_t kMost = 60000;         // triangles for one pair
struct Break : Message_ProgressIndicator {   // Lets the user stop a long calculation of OpenCASCADE.
    const std::atomic<bool>& stop; explicit Break(const std::atomic<bool>& s) : stop(s) {}
    Standard_Boolean UserBreak() override { return stop; }
    void Show(const Message_ProgressScope&, const Standard_Boolean) override {}
};
struct P { double x, y, z; };
P operator-(P a, P b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
P operator+(P a, P b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
P operator*(P a, double k) { return {a.x * k, a.y * k, a.z * k}; }
double dot(P a, P b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
P corner(const Mesh& m, int tri, int k) { const float* f = &m.pos[3 * (size_t)m.tri[3 * (size_t)tri + k]]; return {f[0], f[1], f[2]}; }
// The point of a triangle that is nearest to p (Ericson, "Real-Time Collision Detection", 5.1.5)
P nearest(P p, P a, P b, P c) {
    const P ab = b - a, ac = c - a, ap = p - a; const double d1 = dot(ab, ap), d2 = dot(ac, ap); if (d1 <= 0 && d2 <= 0) return a;
    const P bp = p - b; const double d3 = dot(ab, bp), d4 = dot(ac, bp); if (d3 >= 0 && d4 <= d3) return b;
    const double vc = d1 * d4 - d3 * d2; if (vc <= 0 && d1 >= 0 && d3 <= 0) return a + ab * (d1 / (d1 - d3));
    const P cp = p - c; const double d5 = dot(ab, cp), d6 = dot(ac, cp); if (d6 >= 0 && d5 <= d6) return c;
    const double vb = d5 * d2 - d1 * d6; if (vb <= 0 && d2 >= 0 && d6 <= 0) return a + ac * (d2 / (d2 - d6));
    const double va = d3 * d6 - d5 * d4; if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) return b + (c - b) * ((d4 - d3) / ((d4 - d3) + (d5 - d6)));
    const double k = va + vb + vc; if (std::fabs(k) < 1e-300) return a; return a + ab * (vb / k) + ac * (vc / k);
}
// The distance from p to the mesh, and the point on the mesh. The result is "limit" if the mesh is not nearer than that.
double distance(const Mesh& m, P p, double limit, P* at = nullptr) {
    const Bvh& b = m.bvh; if (b.nodes.empty()) return limit; double best = limit * limit;
    auto far = [&](int i) { const auto& n = b.nodes[i]; const double q[3] = {p.x, p.y, p.z}; double d = 0; for (int a = 0; a < 3; ++a) { const double k = std::max({(double)n.lo[a] - q[a], q[a] - (double)n.hi[a], 0.0}); d += k * k; } return d; };
    int stack[128], top = 0; stack[top++] = 0;
    while (top) {
        const int i = stack[--top]; const auto& n = b.nodes[i]; if (far(i) >= best) continue;
        if (!n.count) { if (top + 2 > 128) continue; int x = i + 1, y = n.right; if (far(x) < far(y)) std::swap(x, y); stack[top++] = x; stack[top++] = y; continue; }   // The nearer child is first.
        for (int k = n.first; k < n.first + n.count; ++k) { const int t = b.order[k]; const P q = nearest(p, corner(m, t, 0), corner(m, t, 1), corner(m, t, 2)), v = p - q; const double d = dot(v, v); if (d < best) { best = d; if (at) *at = q; } }
    }
    return std::sqrt(best);
}
struct Near {   // The parts of the faces of "from" that are nearer than "gap" to "to". Large triangles are divided.
    const Mesh &from, &to; double gap, fine; const std::atomic<bool>& stop; std::vector<float>& out; size_t most; double best = 1e300; P a{}, b{};
    void part(P x, P y, P z, int depth) {
        if (stop || out.size() / 9 >= most) return;
        const P c = (x + y + z) * (1.0 / 3); const double r = std::sqrt(std::max({dot(x - c, x - c), dot(y - c, y - c), dot(z - c, z - c)})); P q{};
        const double d = distance(to, c, std::min(gap + r, best + r) + 1e-9, &q); if (d >= gap + r) return;
        if (d < best) { best = d; a = c; b = q; }
        if (d + r <= gap || r <= fine || depth > 12) { if (d < gap) for (const P& k : {x, y, z}) { out.push_back((float)k.x); out.push_back((float)k.y); out.push_back((float)k.z); } return; }
        const P xy = (x + y) * 0.5, yz = (y + z) * 0.5, zx = (z + x) * 0.5; part(x, xy, zx, depth + 1); part(xy, y, yz, depth + 1); part(zx, yz, z, depth + 1); part(xy, yz, zx, depth + 1);
    }
    void run() { for (int t = 0; t < (int)from.tri.size() / 3 && !stop; ++t) part(corner(from, t, 0), corner(from, t, 1), corner(from, t, 2), 0); }
};
struct Part { int body; TopoDS_Shape shape; Vec3 lo, hi; std::unique_ptr<Mesh> mesh; int faces = 0; bool simple = true; };
double size(const Part& p) { return std::sqrt(std::pow(p.hi.x - p.lo.x, 2) + std::pow(p.hi.y - p.lo.y, 2) + std::pow(p.hi.z - p.lo.z, 2)); }
bool boxesNear(const Part& a, const Part& b, double g) { return a.lo.x < b.hi.x + g && b.lo.x < a.hi.x + g && a.lo.y < b.hi.y + g && b.lo.y < a.hi.y + g && a.lo.z < b.hi.z + g && b.lo.z < a.hi.z + g; }
const Mesh& meshOf(Part& p, double gap) {   // A fine mesh, because the gap is small. The mesh of the display is too rough.
    if (!p.mesh) { p.mesh = std::make_unique<Mesh>(tessellate(p.shape, std::max({gap / 10, size(p) * 2e-5, 1e-3}))); if (p.mesh->bvh.nodes.empty()) buildBvh(*p.mesh); }
    return *p.mesh;
}
// Finds the overlap. Gives true if there is one.
bool overlap(const Part& a, const Part& b, FitPair& out, const std::atomic<bool>& stop) {
    TopTools_ListOfShape x, y; x.Append(a.shape); y.Append(b.shape); BRepAlgoAPI_Common k; k.SetArguments(x); k.SetTools(y); k.SetNonDestructive(true); k.SetRunParallel(false);
    Handle(Break) br = new Break(stop); k.Build(br->Start()); if (stop) return false;
    if (!k.IsDone() || k.HasErrors() || k.Shape().IsNull()) { out.kind = FitPair::Unknown; return true; }
    TopTools_IndexedMapOfShape solids; TopExp::MapShapes(k.Shape(), TopAbs_SOLID, solids); if (!solids.Extent()) return false;
    GProp_GProps area; BRepGProp::SurfaceProperties(k.Shape(), area); Vec3 c; const double v = std::fabs(exactVolume(k.Shape(), &c)); if (!(area.Mass() > 0) || 2 * v / area.Mass() < kThin) return false;
    out.kind = FitPair::Overlap; out.volume = v; out.at = c;
    Vec3 lo, hi; exactBounds(k.Shape(), lo, hi); const double d = std::sqrt(std::pow(hi.x - lo.x, 2) + std::pow(hi.y - lo.y, 2) + std::pow(hi.z - lo.z, 2));
    const Mesh m = tessellate(k.Shape(), std::max(d * 2e-3, 1e-3)); out.tri.reserve(m.tri.size() * 3); for (int i : m.tri) for (int q = 0; q < 3; ++q) out.tri.push_back(m.pos[3 * (size_t)i + q]);
    return true;
}
bool tooNear(Part& a, Part& b, double gap, FitPair& out, const std::atomic<bool>& stop) {
    const Mesh &m = meshOf(a, gap), &n = meshOf(b, gap); if (stop) return false; const double fine = std::max(gap, std::min(size(a), size(b)) / 80);
    Near x{m, n, gap, fine, stop, out.tri, kMost / 2}; x.run(); Near y{n, m, gap, fine, stop, out.tri, kMost}; y.run(); if (stop) return false;
    const Near& z = x.best <= y.best ? x : y; double best = z.best; P p = (z.a + z.b) * 0.5; if (best >= gap * 1.5) return false;
    // The meshes are not exact. The exact calculation is slow for many faces and for splines.
    if (a.simple && b.simple && (double)a.faces * b.faces <= 4000) {
        Handle(Break) br = new Break(stop); BRepExtrema_DistShapeShape d(a.shape, b.shape, Extrema_ExtFlag_MIN, Extrema_ExtAlgo_Grad, br->Start()); if (stop) return false;
        if (d.IsDone() && d.NbSolution()) { best = d.Value(); const gp_Pnt q = d.PointOnShape1(1), r = d.PointOnShape2(1); p = {(q.X() + r.X()) / 2, (q.Y() + r.Y()) / 2, (q.Z() + r.Z()) / 2}; }
    }
    if (best >= gap - 1e-6) return false;
    out.kind = FitPair::Gap; out.gap = best < 1e-6 ? 0 : best; out.at = {p.x, p.y, p.z}; return true;
}
}
bool insideMesh(const Mesh& m, Vec3 p) {   // Two of three directions decide, because a ray can hit an edge.
    const auto& b = m.bvh.nodes[0]; if (p.x < b.lo[0] || p.x > b.hi[0] || p.y < b.lo[1] || p.y > b.hi[1] || p.z < b.lo[2] || p.z > b.hi[2]) return false;
    static const Vec3 dirs[3] = {{0.5377, 0.2213, 0.8136}, {-0.3119, 0.9012, 0.3011}, {0.2007, -0.6513, -0.7318}}; int yes = 0;
    for (int i = 0; i < 3; ++i) { const MeshHit h = rayMesh(m, p, dirs[i]); yes += h.tri >= 0 && h.n.x * dirs[i].x + h.n.y * dirs[i].y + h.n.z * dirs[i].z > 0; if (i == 1 && yes != 1) break; }
    return yes >= 2;
}
double meshDistance(const Mesh& m, Vec3 p, double limit) { return distance(m, {p.x, p.y, p.z}, limit); }
void FitCheck::work(Job& j, std::vector<FitPart> in, double gap) {
#ifdef __linux__
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 10);   // The other threads use this processor first.
#endif
    std::vector<Part> parts;
    for (auto& q : in) { if (j.stop) break; Part p; p.body = q.body; try { p.shape = BRepBuilderAPI_Copy(q.shape, true, false).Shape(); exactBounds(p.shape, p.lo, p.hi); } catch (const Standard_Failure&) { p.shape = q.shape; }
        TopTools_IndexedMapOfShape f; TopExp::MapShapes(p.shape, TopAbs_FACE, f); p.faces = f.Extent(); for (int i = 1; i <= p.faces && p.simple; ++i) p.simple = BRepAdaptor_Surface(TopoDS::Face(f(i)), false).GetType() <= GeomAbs_Torus; parts.push_back(std::move(p)); }
    for (size_t a = 0; a < parts.size(); ++a) for (size_t b = a + 1; b < parts.size(); ++b) {
        if (j.stop) break;
        FitPair p; p.a = parts[a].body; p.b = parts[b].body; bool found = false;
        try {
            if (boxesNear(parts[a], parts[b], 0)) found = overlap(parts[a], parts[b], p, j.stop);
            if (!found && gap > 0 && boxesNear(parts[a], parts[b], gap)) found = tooNear(parts[a], parts[b], gap, p, j.stop);
        } catch (...) { p.kind = FitPair::Unknown; p.tri.clear(); found = true; }
        if (j.stop) break;
        std::lock_guard<std::mutex> l(j.m); ++j.s.done; if (found) j.s.pairs.push_back(std::move(p));
    }
    std::lock_guard<std::mutex> l(j.m); j.s.running = false;
}
void FitCheck::start(std::vector<FitPart> parts, double gap) {
    clear(); job_ = std::make_unique<Job>(); const int n = (int)parts.size(); job_->s.running = true; job_->s.total = n * (n - 1) / 2;
    job_->run = std::thread([j = job_.get(), p = std::move(parts), gap]() mutable { work(*j, std::move(p), gap); });
}
void FitCheck::stop() { if (job_) job_->stop = true; }
void FitCheck::clear() {
    if (job_) { job_->stop = true; old_.push_back(std::move(job_)); }
    old_.erase(std::remove_if(old_.begin(), old_.end(), [](auto& j) { { std::lock_guard<std::mutex> l(j->m); if (j->s.running) return false; } j->run.join(); return true; }), old_.end());
}
FitCheck::~FitCheck() { clear(); for (auto& j : old_) j->run.join(); }
FitState FitCheck::state(bool triangles) const {
    FitState r; if (!job_) return r; std::lock_guard<std::mutex> l(job_->m); if (triangles) return job_->s;
    r.running = job_->s.running; r.done = job_->s.done; r.total = job_->s.total; for (auto& p : job_->s.pairs) { FitPair q; q.a = p.a; q.b = p.b; q.kind = p.kind; q.volume = p.volume; q.gap = p.gap; q.at = p.at; r.pairs.push_back(q); } return r;
}
std::vector<float> FitCheck::triangles(int i) const { if (!job_) return {}; std::lock_guard<std::mutex> l(job_->m); return i >= 0 && i < (int)job_->s.pairs.size() ? job_->s.pairs[(size_t)i].tri : std::vector<float>(); }
}
