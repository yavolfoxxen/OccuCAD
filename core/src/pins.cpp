// SPDX-License-Identifier: LGPL-2.1-or-later
// Pins between the two sides of a split. The cut face is at Z = 0 of the plane, and the front side is above it.
#include "fit.h"
#include "kernel.h"
#include <BRepAlgoAPI_Common.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRep_Builder.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include "stop.h"
#include <algorithm>
#include <cmath>
#include <memory>
namespace vrcad {
namespace {
constexpr double kSlope = 15 * 3.14159265358979323846 / 180;   // The sides of a dovetail go outward by this angle.
const char* const kOut = "A pin comes out of the solid. Move the pin or make it smaller";
[[noreturn]] void fail(const std::string& s) { throw KernelError{s}; }
int solids(const TopoDS_Shape& s) { int n = 0; for (TopExp_Explorer e(s, TopAbs_SOLID); e.More(); e.Next()) ++n; return n; }
struct Flat {   // The cut face in the axes of the plane
    std::vector<std::array<V2, 2>> lines; V2 lo{1e300, 1e300}, hi{-1e300, -1e300};
    Flat(const TopoDS_Shape& face, const gp_Ax3& a) {
        const Mesh m = tessellate(face, std::max(0.01, diagonal(face) / 2000));
        for (auto& l : m.edges) for (size_t i = 0; i + 5 < l.size(); i += 3) {
            auto at = [&](size_t k) { const gp_Vec v(a.Location(), gp_Pnt(l[k], l[k + 1], l[k + 2])); return V2{v.Dot(a.XDirection()), v.Dot(a.YDirection())}; }; const std::array<V2, 2> q{at(i), at(i + 3)}; lines.push_back(q);
            for (auto& p : q) { lo.x = std::min(lo.x, p.x); lo.y = std::min(lo.y, p.y); hi.x = std::max(hi.x, p.x); hi.y = std::max(hi.y, p.y); }
        }
        if (lines.empty()) fail("The split has no cut face");
    }
    bool in(V2 p) const { bool r = false; for (auto& [a, b] : lines) if ((a.y > p.y) != (b.y > p.y) && p.x < a.x + (b.x - a.x) * (p.y - a.y) / (b.y - a.y)) r = !r; return r; }
    double edge(V2 p) const { double best = 1e300; for (auto& [a, b] : lines) { const double x = b.x - a.x, y = b.y - a.y, l = x * x + y * y, t = l > 0 ? std::clamp(((p.x - a.x) * x + (p.y - a.y) * y) / l, 0.0, 1.0) : 0; best = std::min(best, std::hypot(p.x - a.x - t * x, p.y - a.y - t * y)); } return best; }
};
// Is a point in the solid? The exact test is slow beside a helix. Thus for a solid with free curves, triangles give the answer for a point that is not near the surface.
class Inside {
    static constexpr double kNear = 0.15, kFine = 0.02;   // mm
    BRepClass3d_SolidClassifier exact_; Mesh mesh_;
public:
    explicit Inside(const TopoDS_Shape& s) : exact_(s) {
        TopTools_IndexedMapOfShape e; TopExp::MapShapes(s, TopAbs_EDGE, e); bool free = false;
        for (int i = 1; i <= e.Extent() && !free; ++i) if (const TopoDS_Edge& k = TopoDS::Edge(e(i)); !BRep_Tool::Degenerated(k)) free = BRepAdaptor_Curve(k).GetType() > GeomAbs_Parabola;
        if (!free) return;
        try { mesh_ = tessellate(BRepBuilderAPI_Copy(s, true, false).Shape(), kFine); if (mesh_.bvh.nodes.empty()) buildBvh(mesh_); } catch (const KernelError&) { mesh_ = Mesh(); }   // A copy, because triangles can change the result of a later step
    }
    bool operator()(const gp_Pnt& p) {
        const Vec3 q{p.X(), p.Y(), p.Z()}; if (!mesh_.bvh.nodes.empty() && meshDistance(mesh_, q, kNear) >= kNear) return insideMesh(mesh_, q);
        exact_.Perform(p, 1e-6); return exact_.State() == TopAbs_IN;
    }
};
struct Maker {
    const PinSpec& s; gp_Ax3 a; const TopoDS_Shape &front, &back; Flat flat; double c = std::cos(s.angle), n = std::sin(s.angle), wall = std::max(1.0, s.size / 4);
    mutable std::unique_ptr<Inside> test[2] = {};   // The front and the back
    gp_Pnt at(V2 p, double z) const { return a.Location().Translated(gp_Vec(a.XDirection()) * p.x + gp_Vec(a.YDirection()) * p.y + gp_Vec(a.Direction()) * z); }
    V2 turned(V2 o, double u, double v) const { return {o.x + u * c - v * n, o.y + u * n + v * c}; }   // u: the direction of a dovetail or of the side of a square
    double reach() const { return s.shape == PinSpec::Square ? (s.size / 2 + s.gap) * std::sqrt(2.0) : s.size / 2 + s.gap; }   // The radius around the hole
    double wide(double z, double gap) const { return s.size / 2 + z * std::tan(kSlope) + gap / std::cos(kSlope); }               // Half of a dovetail
    // One pin, or its hole if "gap" is not 0. side: 1 is above the plane, -1 is below it.
    TopoDS_Shape shape(V2 p, int side, double gap) const {
        const double h = s.depth + gap; const gp_Vec up = gp_Vec(a.Direction()) * (side * h);
        if (s.shape == PinSpec::Round) return BRepPrimAPI_MakeCylinder(gp_Ax2(at(p, 0), gp_Dir(up), a.XDirection()), s.size / 2 + gap, h).Shape();
        BRepBuilderAPI_MakePolygon w; gp_Vec along = up;
        if (s.shape == PinSpec::Square) { const double k = s.size / 2 + gap; for (auto [u, v] : {std::pair{-k, -k}, {k, -k}, {k, k}, {-k, k}}) w.Add(at(turned(p, u, v), 0)); }
        else {   // A rail that goes through the full solid
            const double l = std::hypot(flat.hi.x - flat.lo.x, flat.hi.y - flat.lo.y) + diagonal(front) + diagonal(back) + 2, k = wide(0, gap), t = wide(h, gap);
            for (auto [v, z] : {std::pair{-k, 0.0}, {k, 0.0}, {t, side * h}, {-t, side * h}}) w.Add(at(turned(p, -l, v), z));
            along = gp_Vec(at(p, 0), at(turned(p, 1, 0), 0)) * (2 * l);
        }
        w.Close(); return BRepPrimAPI_MakePrism(BRepBuilderAPI_MakeFace(w.Wire(), true).Face(), along).Shape();
    }
    TopoDS_Shape all(const std::vector<V2>& p, int side, double gap) const { TopoDS_Compound k; BRep_Builder b; b.MakeCompound(k); for (auto& q : p) b.Add(k, shape(q, side, gap)); return k; }
    // True if the hole has material around it.
    bool deep(V2 p, int side) const {
        auto& in = test[side > 0 ? 0 : 1]; if (!in) in = std::make_unique<Inside>(side > 0 ? front : back); auto inside = [&](V2 q, double z) { return (*in)(at(q, side * z)); }; const double h = s.depth + s.gap;
        if (s.shape != PinSpec::Dovetail) {
            for (double z : {h * 0.35, h * 0.7, h + 1e-3}) { if (!inside(p, z)) return false; for (int i = 0; i < 8; ++i) { const double t = s.angle + i * std::acos(-1.0) / 4, r = s.shape == PinSpec::Square && i % 2 == 0 ? s.size / 2 + s.gap : reach(); if (!inside({p.x + r * std::cos(t) * 1.001, p.y + r * std::sin(t) * 1.001}, z)) return false; } }
            return true;
        }
        const double l = std::hypot(flat.hi.x - flat.lo.x, flat.hi.y - flat.lo.y), t = wide(h, s.gap) + 1e-3; int need = 0, good = 0;   // The two ends of a dovetail are open. Most of its sides must be in the solid.
        for (int i = 0; i < 60; ++i) { const double u = (i + 0.5) / 30 * l - l; if (!flat.in(turned(p, u, 0))) continue; ++need; good += inside(turned(p, u, t), h + 1e-3) && inside(turned(p, u, -t), h + 1e-3); }
        return need && good * 2 > need;
    }
    bool deep(V2 p) const { return (s.on == PinSpec::Front || deep(p, 1)) && (s.on == PinSpec::Back || deep(p, -1)); }
    std::vector<V2> automatic() const {
        std::vector<V2> out;
        if (s.shape == PinSpec::Dovetail) {
            double u0 = 1e300, u1 = -1e300, v0 = 1e300, v1 = -1e300; for (auto& l : flat.lines) for (auto& p : l) { const double u = p.x * c + p.y * n, v = p.y * c - p.x * n; u0 = std::min(u0, u); u1 = std::max(u1, u); v0 = std::min(v0, v); v1 = std::max(v1, v); }
            auto put = [&](double k) { const V2 p = turned({0, 0}, (u0 + u1) / 2, v0 + (v1 - v0) * k); if ((v1 - v0) * std::min(k, 1 - k) >= wide(s.depth + s.gap, s.gap) + wall && deep(p)) out.push_back(p); };
            if ((v1 - v0) / 2 >= 2 * wide(s.depth + s.gap, s.gap) + wall) { put(0.25); put(0.75); }
            if (out.empty()) put(0.5);
            if (out.empty()) fail("There is no place for a dovetail of this size. Use a smaller size or a different angle");
            return out;
        }
        const double need = reach() + wall; std::vector<V2> may; auto test = [&](V2 p) { if (flat.in(p) && flat.edge(p) >= need * (1 - 1e-6)) may.push_back(p); };
        for (int i = 1; i < 40; ++i) for (int k = 1; k < 40; ++k) test({flat.lo.x + (flat.hi.x - flat.lo.x) * i / 40, flat.lo.y + (flat.hi.y - flat.lo.y) * k / 40});
        const size_t skip = flat.lines.size() / 400 + 1;   // Places along the edges, for a face that is narrow
        for (size_t i = 0; i < flat.lines.size(); i += skip) { const auto& [p, q] = flat.lines[i]; const double l = std::hypot(q.x - p.x, q.y - p.y); if (l < 1e-9) continue; for (double t : {0.1, 0.5, 0.9}) for (int e : {1, -1}) test({p.x + (q.x - p.x) * t - e * (q.y - p.y) / l * need, p.y + (q.y - p.y) * t + e * (q.x - p.x) / l * need}); }
        V2 mid{(flat.lo.x + flat.hi.x) / 2, (flat.lo.y + flat.hi.y) / 2};
        // The next pin is always as far as possible from the other pins.
        while (out.size() < 4 && !may.empty()) {
            size_t best = 0; double far = -1;
            for (size_t i = 0; i < may.size(); ++i) { double d = 1e300; if (out.empty()) d = std::hypot(may[i].x - mid.x, may[i].y - mid.y); else for (auto& q : out) d = std::min(d, std::hypot(may[i].x - q.x, may[i].y - q.y)); if (d > far + 1e-6) { far = d; best = i; } }
            if (!out.empty() && far < (out.size() < 2 ? 2 * reach() + wall : 4 * s.size)) break;
            const V2 p = may[best]; may.erase(may.begin() + (std::ptrdiff_t)best); if (deep(p)) out.push_back(p);
        }
        if (out.size() < 2) fail("There is no place for two pins of this size. Use a smaller size or depth");
        return out;
    }
    void check(const std::vector<V2>& p) const {
        if (p.empty()) fail("Set one pin or more on the cut face");
        for (size_t i = 0; i < p.size(); ++i) {
            if (s.shape != PinSpec::Dovetail && (!flat.in(p[i]) || flat.edge(p[i]) < (s.shape == PinSpec::Round ? reach() : s.size / 2 + s.gap))) fail(kOut);
            for (size_t k = 0; k < i; ++k) { const double x = p[i].x - p[k].x, y = p[i].y - p[k].y; if (s.shape == PinSpec::Dovetail ? std::fabs(y * c - x * n) < 2 * wide(s.depth + s.gap, s.gap) : std::hypot(x, y) < 2 * reach()) fail("Two pins are too near to each other"); }
            if (!deep(p[i])) fail(kOut);
        }
    }
};
}
TopoDS_Shape cutFace(const TopoDS_Shape& solid, const gp_Ax3& a) {
    Vec3 lo, hi; exactBounds(solid, lo, hi); const gp_Pnt m((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, (lo.z + hi.z) / 2); const gp_Vec v(a.Location(), m); const double x = v.Dot(a.XDirection()), y = v.Dot(a.YDirection()), r = diagonal(solid);
    TopTools_ListOfShape one, two; one.Append(BRepBuilderAPI_MakeFace(gp_Pln(a), x - r, x + r, y - r, y + r).Face()); two.Append(solid);
    BRepAlgoAPI_Common k; k.SetArguments(one); k.SetTools(two); k.SetNonDestructive(true); Progress g; k.Build(g.range());
    if (k.HasErrors() || !TopExp_Explorer(k.Shape(), TopAbs_FACE).More()) fail("The split has no cut face");
    return k.Shape();
}
Pinned addPins(const TopoDS_Shape& front, const TopoDS_Shape& back, const TopoDS_Shape& face, const gp_Ax3& a, const PinSpec& s) {
    if (!(s.size >= 0.5 && s.size <= 1000)) fail("The size of a pin must be from 0.5 to 1000 mm");
    if (!(s.depth >= 0.5 && s.depth <= 1000)) fail("The depth of a pin must be from 0.5 to 1000 mm");
    if (!(s.gap >= 0 && s.gap <= 10)) fail("The gap of a pin must be from 0 to 10 mm");
    if (s.shape == PinSpec::Dovetail && s.depth * std::tan(kSlope) <= s.gap / std::cos(kSlope)) fail("The dovetail does not hold with this gap. Use a smaller gap or a larger depth");
    Maker m{s, a, front, back, Flat(face, a)}; Pinned out{front, back, {}, s.automatic ? m.automatic() : s.at}; m.check(out.at);
    std::vector<TopoDS_Shape> loose;
    for (int side : {1, -1}) {
        if (s.on == (side > 0 ? PinSpec::Front : PinSpec::Back)) continue;   // This side has the pins, not the holes.
        const TopoDS_Shape half = side > 0 ? front : back; const TopoDS_Shape holes = m.all(out.at, side, s.gap); TopoDS_Shape pin = m.all(out.at, side, 0);
        if (s.shape == PinSpec::Dovetail) pin = boolean(half, pin, '&');   // The ends of a dovetail have the shape of the solid.
        const TopoDS_Shape cut = boolean(half, holes, '-'); if (solids(cut) != solids(half)) fail(kOut);
        (side > 0 ? out.front : out.back) = cut;
        if (s.on == PinSpec::Loose) { loose.push_back(pin); continue; }
        TopoDS_Shape& own = side > 0 ? out.back : out.front; const int n = solids(own); own = boolean(own, pin, '+'); if (solids(own) != n) fail(kOut);
    }
    if (loose.size() == 2) out.loose = boolean(loose[0], loose[1], '+');
    return out;
}
}
