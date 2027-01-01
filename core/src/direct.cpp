// SPDX-License-Identifier: LGPL-2.1-or-later
// Changes of a solid without its history: remove faces, move faces, and change the radius of round faces.
#include "kernel.h"
#include <BOPAlgo_Alerts.hxx>
#include <BOPAlgo_MakerVolume.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepAlgoAPI_Defeaturing.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeSolid.hxx>
#include <BRepLProp_SLProps.hxx>
#include <BRepOffset_MakeOffset.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <ElSLib.hxx>
#include <Geom2d_Curve.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <algorithm>
#include <numbers>
#include <cmath>
#include "stop.h"
#include <map>
namespace vrcad {
namespace {
constexpr double kPi = 3.14159265358979323846;
[[noreturn]] void fail(const std::string& t) { throw KernelError{t}; }
const char* const kOpen = "The app cannot close the solid without these faces. Select all faces of the hole, the round edge or the text";
const char* const kThread = "This face touches a thread. Remove the thread first";
const char* const kNoMove = "The faces cannot move by this distance. Use a smaller distance, or also select the adjacent faces";
const char* const kNoRadius = "This face cannot have this radius";

struct Solid {   // The faces of a solid, and the faces at each edge
    TopTools_IndexedMapOfShape faces; TopTools_IndexedDataMapOfShapeListOfShape at;
    explicit Solid(const TopoDS_Shape& s) { TopExp::MapShapes(s, TopAbs_FACE, faces); TopExp::MapShapesAndAncestors(s, TopAbs_EDGE, TopAbs_FACE, at); }
    TopoDS_Face face(int i) const { if (i < 1 || i > faces.Extent()) fail("The face does not exist"); return TopoDS::Face(faces(i)); }
    template<class F> void around(int i, F f) const {   // Calls f(edge, number of the other face). It ignores the seam of a round face.
        for (TopExp_Explorer e(faces(i), TopAbs_EDGE); e.More(); e.Next()) for (auto& q : at.FindFromKey(e.Current())) if (int k = faces.FindIndex(q); k != i) f(TopoDS::Edge(e.Current()), k);
    }
};
gp_Vec outside(const TopoDS_Face& f, double u, double v) {   // The direction out of the solid
    BRepAdaptor_Surface a(f); BRepLProp_SLProps p(a, u, v, 1, 1e-9); if (!p.IsNormalDefined()) return {};
    gp_Vec n(p.Normal()); return f.Orientation() == TopAbs_REVERSED ? -n : n;
}
gp_Vec outsideAt(const TopoDS_Edge& e, const TopoDS_Face& f) {
    double a, b; Handle(Geom2d_Curve) c = BRep_Tool::CurveOnSurface(e, f, a, b); if (c.IsNull()) return {};
    const gp_Pnt2d q = c->Value(a + (b - a) * 0.37); return outside(f, q.X(), q.Y());
}
gp_Vec middle(const TopoDS_Face& f) { double a, b, c, d; BRepTools::UVBounds(f, a, b, c, d); return outside(f, (a + b) / 2, (c + d) / 2); }
bool alongAxis(const gp_Dir& a, const gp_Vec& v) { return a.IsParallel(gp_Dir(v), 1e-7); }
bool sameRound(const TopoDS_Face& a, const TopoDS_Face& b) {   // Two parts of one cylinder or one ball. Many programs write a round hole as two halves.
    BRepAdaptor_Surface p(a), q(b); if (p.GetType() != q.GetType()) return false;
    if (p.GetType() == GeomAbs_Cylinder) return std::fabs(p.Cylinder().Radius() - q.Cylinder().Radius()) < 1e-6 && p.Cylinder().Axis().Direction().IsParallel(q.Cylinder().Axis().Direction(), 1e-7) && gp_Lin(p.Cylinder().Axis()).Distance(q.Cylinder().Location()) < 1e-6;
    if (p.GetType() == GeomAbs_Sphere) return std::fabs(p.Sphere().Radius() - q.Sphere().Radius()) < 1e-6 && p.Sphere().Location().Distance(q.Sphere().Location()) < 1e-6;
    return false;
}
bool sameSurface(const TopoDS_Face& a, const TopoDS_Face& b) {
    BRepAdaptor_Surface p(a), q(b); if (p.GetType() != GeomAbs_Plane || q.GetType() != GeomAbs_Plane) return sameRound(a, b);
    return p.Plane().Axis().Direction().IsParallel(q.Plane().Axis().Direction(), 1e-7) && p.Plane().Distance(q.Plane().Location()) < 1e-6;
}
std::set<int> withHalves(const Solid& s, std::set<int> on) {
    std::vector<int> todo(on.begin(), on.end());
    while (!todo.empty()) { const int i = todo.back(); todo.pop_back(); s.around(i, [&](const TopoDS_Edge&, int k) { if (!on.count(k) && sameRound(s.face(i), s.face(k))) { on.insert(k); todo.push_back(k); } }); }
    return on;
}
bool isHole(const TopoDS_Face& f) {   // The material is outside a round face.
    BRepAdaptor_Surface a(f); double u0, u1, v0, v1; BRepTools::UVBounds(f, u0, u1, v0, v1); const gp_Pnt p = a.Value((u0 + u1) / 2, (v0 + v1) / 2);
    if (a.GetType() == GeomAbs_Sphere) return gp_Vec(a.Sphere().Location(), p).Dot(middle(f)) < 0;
    const gp_Vec z(a.Cylinder().Axis().Direction()), r(a.Cylinder().Location(), p); return (r - z * r.Dot(z)).Dot(middle(f)) < 0;
}
// The pitch divided by 2 pi, if the face turns around the axis as a screw does. 0 if it does not. kRound if it is a cylinder around the axis, which fits each pitch.
// A screw movement keeps such a face in its place. Thus the normal is perpendicular to the movement at each point.
constexpr double kRound = 1e9;
double screwOf(const TopoDS_Face& f, const gp_Ax1& axis) {
    BRepAdaptor_Surface a(f); if (const auto t = a.GetType(); t != GeomAbs_BSplineSurface && t != GeomAbs_BezierSurface && t != GeomAbs_OtherSurface) return 0;
    double u0, u1, v0, v1; BRepTools::UVBounds(f, u0, u1, v0, v1); const gp_Vec z(axis.Direction()); struct At { double turn, rise; }; std::vector<At> all; double tt = 0, rr = 0;
    for (int i = 0; i < 25; ++i) {
        const double u = u0 + (u1 - u0) * (i % 5 + 0.5) / 5, v = v0 + (v1 - v0) * (i / 5 + 0.5) / 5; const gp_Vec n = outside(f, u, v), r(axis.Location(), a.Value(u, v)); if (n.Magnitude() < 0.5) continue;
        const At q{n.Dot(z.Crossed(r)), n.Dot(z)}; all.push_back(q); tt += q.turn * q.rise; rr += q.rise * q.rise;
    }
    double size = 0, rise = 0; for (auto& q : all) { size = std::max(size, std::fabs(q.turn)); rise = std::max(rise, std::fabs(q.rise)); }
    if (all.size() < 15) return 0;
    if (rise < 0.01 && size < 0.01 * gp_Lin(axis).Distance(a.Value((u0 + u1) / 2, (v0 + v1) / 2))) return kRound;
    const double h = -tt / rr;
    if (std::fabs(h) < 1e-4 || size < 1e-6) return 0;
    for (auto& q : all) if (std::fabs(q.turn + h * q.rise) > 0.03 * std::fabs(h)) return 0;
    return h;
}
// The angle that a face covers around the axis, in radians.
double turnOf(const TopoDS_Face& f, const gp_Ax1& axis) {
    BRepAdaptor_Surface a(f); double u0, u1, v0, v1, most = 0; BRepTools::UVBounds(f, u0, u1, v0, v1); const gp_Ax2 x(axis.Location(), axis.Direction());
    for (bool alongU : {true, false}) {
        double sum = 0; gp_Vec before; const int n = 400;   // One face of a thread can have many turns.
        for (int i = 0; i <= n; ++i) { const double t = (double)i / n; const gp_Vec r(x.Location(), a.Value(alongU ? u0 + (u1 - u0) * t : (u0 + u1) / 2, alongU ? (v0 + v1) / 2 : v0 + (v1 - v0) * t)), q(r.Dot(gp_Vec(x.XDirection())), r.Dot(gp_Vec(x.YDirection())), 0); if (i && q.Magnitude() > 1e-9 && before.Magnitude() > 1e-9) sum += before.AngleWithRef(q, gp_Vec(0, 0, 1)); before = q; }
        most = std::max(most, std::fabs(sum));
    }
    return most;
}
struct Screw { std::set<int> faces, tops; bool touches = false; double pitch = 0; };   // tops: the cylinders that stay. touches: the thread is adjacent, but the selection has no face of it.
// All faces of the thread that contains one of the faces `on`: the sides, the bottom and the flat ends of the groove.
// seen: the cylinders of the earlier searches that have no thread. Without it, a search for each cylinder of a part with many wrapped shapes is slow.
Screw threadAt(const Solid& s, const std::set<int>& on, std::set<int>* seen = nullptr) {
    std::set<int> own; if (!seen) seen = &own;
    auto type = [&](int i) { return BRepAdaptor_Surface(s.face(i), false).GetType(); };
    std::set<int> near = on; for (int n = 0; n < 2; ++n) for (int i : std::set<int>(near)) s.around(i, [&](const TopoDS_Edge&, int k) { near.insert(k); });
    for (int first : near) {
        if (seen->count(first) || type(first) != GeomAbs_Cylinder) continue;
        const gp_Cylinder c = BRepAdaptor_Surface(s.face(first)).Cylinder(); std::set<int> sides, rounds; double pitch = 0; std::map<int, double> known;
        auto sameAxis = [&](int k) { if (type(k) != GeomAbs_Cylinder) return false; const gp_Cylinder q = BRepAdaptor_Surface(s.face(k), false).Cylinder(); return q.Axis().Direction().IsParallel(c.Axis().Direction(), 1e-6) && gp_Lin(c.Axis()).Distance(q.Location()) < 1e-5; };
        auto screw = [&](int k) { auto i = known.find(k); return i != known.end() ? i->second : known[k] = screwOf(s.face(k), c.Axis()); };
        auto search = [&](bool all) {   // all: each screw surface, until one is a thread. This gives the pitch. Then only the sides with this pitch.
            sides.clear(); rounds = {first}; std::vector<int> todo{first};
            for (size_t n = 0; n < todo.size() && !(all && pitch != 0); ++n) s.around(todo[n], [&](const TopoDS_Edge&, int k) {
                if (sides.count(k) || rounds.count(k) || (all && pitch != 0)) return;
                if (sameAxis(k)) { rounds.insert(k); todo.push_back(k); return; }
                const double h = screw(k); if (h == 0 || (!all && h != kRound && std::fabs(h - pitch) > 0.05 * std::fabs(pitch))) return;
                // A line that "Wrap" or "Fill with pattern" puts on a cylinder also gives a screw surface, but only a short one.
                if (all && h != kRound && turnOf(s.face(k), c.Axis()) > std::numbers::pi / 3) pitch = h;
                sides.insert(k); todo.push_back(k);
            });
        };
        search(true); if (pitch == 0) { seen->insert(rounds.begin(), rounds.end()); continue; }
        search(false);
        // The top of the thread stays. It is the outer radius on a bolt, and the inner radius in a hole.
        const bool hole = isHole(s.face(first)); auto radius = [&](int k) { return BRepAdaptor_Surface(s.face(k)).Cylinder().Radius(); };
        std::set<int> beside; for (int k : rounds) s.around(k, [&](const TopoDS_Edge&, int j) { if (sides.count(j)) beside.insert(k); });
        double top = radius(*beside.begin()); for (int k : beside) top = hole ? std::min(top, radius(k)) : std::max(top, radius(k));
        Screw r; r.pitch = pitch; r.faces = sides; for (int k : beside) if (std::fabs(radius(k) - top) > 1e-5) r.faces.insert(k); else r.tops.insert(k);
        for (int k : sides) s.around(k, [&](const TopoDS_Edge&, int j) {   // The flat end of a groove that stops in the solid
            if (r.faces.count(j) || type(j) != GeomAbs_Plane || std::fabs(middle(s.face(j)).Dot(gp_Vec(c.Axis().Direction()))) > 0.7) return;
            bool all = true; s.around(j, [&](const TopoDS_Edge&, int q) { if (!sides.count(q) && !rounds.count(q)) all = false; }); if (all) r.faces.insert(j);
        });
        for (int i : on) if (r.faces.count(i) || r.tops.count(i)) return r;
        for (int i : on) s.around(i, [&](const TopoDS_Edge&, int k) { if (sides.count(k) || beside.count(k)) r.touches = true; });
        if (r.touches) { r.faces.clear(); return r; }
    }
    return {};
}
TopoDS_Shape checked(const TopoDS_Shape& s, const TopoDS_Shape& r, const char* text) {
    if (r.IsNull()) fail(text);
    TopoDS_Shape q = r;
    if (!TopExp_Explorer(r, TopAbs_SOLID).More()) {   // The offset of OpenCASCADE gives a shell for a solid with flat faces only.
        TopExp_Explorer e(r, TopAbs_SHELL); if (!e.More()) fail(text);
        BRepBuilderAPI_MakeSolid m(TopoDS::Shell(e.Current())); if (!m.IsDone()) fail(text); q = m.Solid();
    }
    return needClean(s, q, text);
}
// Flat faces that move in one direction. The faces at their edges must be parallel to it, or continue smoothly and then move too.
// The movement then adds or removes exactly the space that the faces go through. It gives false if this method cannot do it.
bool slide(const TopoDS_Shape& s, const Solid& m, std::set<int> on, const gp_Vec& v, bool in, TopoDS_Shape& out) {
    std::vector<int> todo(on.begin(), on.end()); bool ok = true; const gp_Dir d(v);
    while (!todo.empty() && ok) {
        const int i = todo.back(); todo.pop_back(); const TopoDS_Face f = m.face(i);
        double a, b, c, e; BRepTools::UVBounds(f, a, b, c, e);
        for (int j = 0; j < 25 && ok; ++j) { const gp_Vec n = outside(f, a + (b - a) * (j % 5 + 0.1) / 4.2, c + (e - c) * (j / 5 + 0.1) / 4.2); if (n.Magnitude() > 0.5 && n.Dot(gp_Vec(d)) < -1e-6) ok = false; }
        m.around(i, [&](const TopoDS_Edge& edge, int k) {
            if (on.count(k)) return;
            const TopoDS_Face g = m.face(k); BRepAdaptor_Surface q(g); const auto t = q.GetType();
            if (t == GeomAbs_Plane ? std::fabs(q.Plane().Axis().Direction().Dot(d)) < 1e-7 : t == GeomAbs_Cylinder ? alongAxis(q.Cylinder().Axis().Direction(), v) : t == GeomAbs_SurfaceOfExtrusion && alongAxis(q.Direction(), v)) return;
            const gp_Vec x = outsideAt(edge, f), y = outsideAt(edge, g);
            if (x.Magnitude() < 0.5 || y.Magnitude() < 0.5 || x.Angle(y) > 1e-3) ok = false; else { on.insert(k); todo.push_back(k); }
        });
    }
    if (!ok) return false;
    BRep_Builder bb; TopoDS_Compound all; bb.MakeCompound(all);
    for (int i : on) bb.Add(all, BRepPrimAPI_MakePrism(BRepBuilderAPI_Copy(m.face(i)).Shape(), in ? -v : v).Shape());
    out = boolean(s, all, in ? '-' : '+'); return true;
}
// A full cylinder between two flat ends. The new radius adds or removes a ring.
bool ring(const TopoDS_Shape& s, const Solid& m, const std::set<int>& on, double radius, TopoDS_Shape& out) {
    BRepAdaptor_Surface a(m.face(*on.begin())); if (a.GetType() != GeomAbs_Cylinder) return false;
    const gp_Cylinder c = a.Cylinder(); const gp_Ax1 ax = c.Axis(); double lo = 1e300, hi = -1e300; bool ok = true; double angle = 0;
    auto height = [&](const gp_Pnt& p) { return gp_Vec(ax.Location(), p).Dot(gp_Vec(ax.Direction())); };
    for (int i : on) m.around(i, [&](const TopoDS_Edge& e, int k) {
        if (on.count(k)) return;
        BRepAdaptor_Curve q(e); if (q.GetType() != GeomAbs_Circle || !alongAxis(q.Circle().Axis().Direction(), gp_Vec(ax.Direction()))) { ok = false; return; }
        if (BRepAdaptor_Surface(m.face(k)).GetType() != GeomAbs_Plane) { ok = false; return; }
        const double h = height(q.Circle().Location()); lo = std::min(lo, h); hi = std::max(hi, h); angle += std::fabs(q.LastParameter() - q.FirstParameter());
    });
    if (!ok || !(hi - lo > 1e-6) || std::fabs(angle - 4 * kPi) > 1e-4) return false;
    const bool hole = isHole(m.face(*on.begin()));
    const gp_Ax2 base(ax.Location().Translated(gp_Vec(ax.Direction()) * lo), ax.Direction()); const double r = c.Radius();
    const TopoDS_Shape big = BRepPrimAPI_MakeCylinder(base, std::max(r, radius), hi - lo).Shape(), small = BRepPrimAPI_MakeCylinder(base, std::min(r, radius), hi - lo).Shape();
    out = boolean(s, boolean(big, small, '-'), (radius > r) == hole ? '-' : '+'); return true;
}
// The full surface of a face, much larger than the solid. Its result is empty for a free surface.
TopoDS_Face wide(const BRepAdaptor_Surface& a, const gp_Pnt& c, double L) {
    if (a.GetType() == GeomAbs_Plane) { gp_Pln p = a.Plane(); double u, v; ElSLib::Parameters(p, c, u, v); return BRepBuilderAPI_MakeFace(p, u - L, u + L, v - L, v + L); }
    if (a.GetType() == GeomAbs_Cylinder) { gp_Cylinder q = a.Cylinder(); double u, v; ElSLib::Parameters(q, c, u, v); return BRepBuilderAPI_MakeFace(q, 0, 2 * kPi, v - L, v + L); }
    if (a.GetType() == GeomAbs_Cone) { gp_Cone q = a.Cone(); const double k = std::sin(q.SemiAngle()), top = -q.RefRadius() / k, e = 1e-3; return k > 0 ? BRepBuilderAPI_MakeFace(q, 0, 2 * kPi, top + e, top + 2 * L) : BRepBuilderAPI_MakeFace(q, 0, 2 * kPi, top - 2 * L, top - e); }
    if (a.GetType() == GeomAbs_Sphere) return BRepBuilderAPI_MakeFace(a.Sphere());
    return {};
}
// One surface (one face, or the parts of a round face) moves. The adjacent surfaces become longer. Together with the old face and the new
// surface, they enclose the space to add or to remove. It gives false if a different edge of the solid divides this space.
bool enclose(const TopoDS_Shape& s, const Solid& m, const std::set<int>& on, const TopoDS_Shape& target, bool add, double L, const gp_Pnt& c, TopoDS_Shape& out) {
    TopTools_ListOfShape args, old; std::vector<TopoDS_Face> used; bool ok = true;
    for (int i : on) { const TopoDS_Shape f = m.face(i); old.Append(f); args.Append(f); }
    args.Append(target);
    for (int i : on) m.around(i, [&](const TopoDS_Edge& e, int k) {
        if (on.count(k) || !ok) return;
        const TopoDS_Face f = m.face(i), g = m.face(k); const gp_Vec x = outsideAt(e, f), y = outsideAt(e, g);
        if (x.Magnitude() < 0.5 || y.Magnitude() < 0.5 || x.Angle(y) < 1e-3) { ok = false; return; }
        for (auto& u : used) if (u.IsSame(g) || sameSurface(u, g)) return;
        const TopoDS_Face w = wide(BRepAdaptor_Surface(g), c, L); if (w.IsNull()) { ok = false; return; }
        used.push_back(g); args.Append(w);
    });
    if (!ok) return false;
    BOPAlgo_MakerVolume v; v.SetArguments(args); v.SetIntersect(true); v.SetNonDestructive(true); v.SetFuzzyValue(1e-6); Progress g; v.Perform(g.range()); if (v.HasErrors()) return false;
    auto images = [&](const TopoDS_Shape& f) { TopTools_IndexedMapOfShape q; for (auto& x : v.Modified(f)) q.Add(x); if (q.IsEmpty()) q.Add(f); return q; };
    const TopTools_IndexedMapOfShape goal = images(target); TopTools_IndexedMapOfShape from;
    for (auto& f : old) { auto q = images(f); if (q.Extent() != 1) return false; from.Add(q(1)); }
    TopoDS_Shape space; int n = 0;
    for (TopExp_Explorer e(v.Shape(), TopAbs_SOLID); e.More(); e.Next()) {
        TopTools_IndexedMapOfShape q; TopExp::MapShapes(e.Current(), TopAbs_FACE, q); int a = 0; bool b = false;
        for (int i = 1; i <= q.Extent(); ++i) { a += from.Contains(q(i)); b |= goal.Contains(q(i)); }
        if (a == from.Extent() && b) { space = e.Current(); ++n; }
    }
    if (n != 1) return false;
    out = boolean(s, space, add ? '+' : '-'); return true;
}
// The offset of OpenCASCADE for the full solid. If two faces continue smoothly somewhere, it can give an incorrect solid without an error.
TopoDS_Shape offset(const TopoDS_Shape& s, const Solid& m, const std::map<int, double>& by, const char* text) {
    for (auto& x : by) if (std::fabs(x.second) > 0.5 * diagonal(s)) fail(text);   // Almost never a correct solid, and OpenCASCADE can need many seconds to find that.
    for (int i = 1; i <= m.faces.Extent(); ++i) m.around(i, [&](const TopoDS_Edge& e, int k) { const gp_Vec x = outsideAt(e, m.face(i)), y = outsideAt(e, m.face(k)); if (x.Magnitude() < 0.5 || y.Magnitude() < 0.5 || x.Angle(y) < 1e-3) fail(text); });
    BRepOffset_MakeOffset o; o.Initialize(s, 0, 1e-4, BRepOffset_Skin, false, false, GeomAbs_Intersection);
    for (auto& [i, d] : by) o.SetOffsetOnFace(m.face(i), d);
    o.MakeOffsetShape(); if (!o.IsDone()) fail(text);
    const TopoDS_Shape r = checked(s, o.Shape(), text); const double grow = volume(r) - volume(s);
    if ((by.begin()->second > 0) != (grow > 0) && std::all_of(by.begin(), by.end(), [&](auto& x) { return (x.second > 0) == (by.begin()->second > 0); })) fail(text);
    return r;
}
// distance: how far each face moves out of the solid. radius: the new radius of round faces, or 0.
TopoDS_Shape change(const TopoDS_Shape& s, const std::vector<int>& faces, double distance, double radius, const char* text) {
    const Solid first(s); for (int i : faces) first.face(i);
    const std::set<int> all = withHalves(first, {faces.begin(), faces.end()}); std::map<int, double> by;
    auto roundOf = [](const TopoDS_Face& f) { BRepAdaptor_Surface a(f); return a.GetType() == GeomAbs_Cylinder ? a.Cylinder().Radius() : a.GetType() == GeomAbs_Sphere ? a.Sphere().Radius() : 0.0; };
    for (int i : all) {
        const TopoDS_Face f = first.face(i); const double r = roundOf(f); double d = distance;
        if (radius > 0) { if (!(r > 0)) fail("Select only cylinders, round holes and balls"); d = isHole(f) ? r - radius : radius - r; }
        else if (r > 0 && !((isHole(f) ? r - d : r + d) > 1e-6)) fail(text);
        if (std::fabs(d) > 1e-9) by[i] = d;
    }
    if (by.empty()) return s;
    Vec3 lo, hi; bounds(s, lo, hi); const gp_Pnt c((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, (lo.z + hi.z) / 2); const double L = 2 * diagonal(s) + 2 * std::fabs(distance) + 2 * radius;
    try {
        TopoDS_Shape now = s; std::vector<EdgeSig> left; { std::vector<int> n; for (auto& [i, d] : by) n.push_back(i); left = itemSigs(s, n, true); }
        while (!left.empty()) {
            if (!findItems(now, left, true)) throw KernelError{text};
            const Solid m(now); const int i = left[0].index; const TopoDS_Face f = m.face(i); BRepAdaptor_Surface a(f); std::set<int> on{i}; TopoDS_Shape next; bool ok = false;
            if (const double r = roundOf(f); r > 0) {
                on = withHalves(m, on); const bool hole = isHole(f); const double to = radius > 0 ? radius : hole ? r - distance : r + distance;
                ok = ring(now, m, on, to, next);
                if (!ok) {
                    TopoDS_Face goal; if (a.GetType() == GeomAbs_Sphere) { gp_Sphere q = a.Sphere(); q.SetRadius(to); goal = BRepBuilderAPI_MakeFace(q); } else { gp_Cylinder q = a.Cylinder(); q.SetRadius(to); goal = wide(BRepAdaptor_Surface(BRepBuilderAPI_MakeFace(q, 0, 1, 0, 1).Face()), c, L); }
                    ok = enclose(now, m, on, goal, (to > r) != hole, L, c, next);
                }
            } else if (a.GetType() == GeomAbs_Plane) {
                const gp_Vec n = middle(f);
                for (auto& e : left) if (BRepAdaptor_Surface(m.face(e.index)).GetType() == GeomAbs_Plane && middle(m.face(e.index)).Dot(n) > 1 - 1e-10) on.insert(e.index);
                ok = slide(now, m, on, n * std::fabs(distance), distance < 0, next);
                if (!ok) { on = {i}; gp_Pln p = a.Plane(); p.Translate(n * distance); ok = enclose(now, m, on, wide(BRepAdaptor_Surface(BRepBuilderAPI_MakeFace(p, 0, 1, 0, 1).Face()), c, L), distance > 0, L, c, next); }
            }
            if (!ok) throw KernelError{text};
            now = next; std::erase_if(left, [&](auto& e) { return on.count(e.index) > 0; });
        }
        return checked(s, now, text);
    } catch (const KernelError&) {} catch (const Standard_Failure&) {}
    return offset(s, first, by, text);
}
}
Vec3 faceOut(const TopoDS_Shape& s, int face) { const gp_Vec n = middle(Solid(s).face(face)); return {n.X(), n.Y(), n.Z()}; }
TopoDS_Shape moveFaces(const TopoDS_Shape& s, const std::vector<int>& faces, double distance) {
    if (faces.empty()) fail("Select one face or more");
    try { return change(s, faces, distance, 0, kNoMove); } catch (const Standard_Failure&) { fail(kNoMove); }
}
TopoDS_Shape roundFaces(const TopoDS_Shape& s, const std::vector<int>& faces, double radius) {
    if (faces.empty()) fail("Select one face or more");
    if (!(radius > 1e-6)) fail("The radius must be more than zero");
    try { return change(s, faces, 0, radius, kNoRadius); } catch (const Standard_Failure&) { fail(kNoRadius); }
}
std::vector<ThreadRing> threadsOf(const TopoDS_Shape& s) {
    const Solid m(s); std::set<int> done, seen; std::vector<ThreadRing> out;
    for (int i = 1; i <= m.faces.Extent(); ++i) {
        if (done.count(i) || seen.count(i)) continue;
        const BRepAdaptor_Surface a(m.face(i), false); if (a.GetType() != GeomAbs_Cylinder) continue;
        bool side = false; m.around(i, [&](const TopoDS_Edge&, int k) { if (!side && !done.count(k)) { const double h = screwOf(m.face(k), a.Cylinder().Axis()); side = h != 0 && h != kRound; } });
        if (!side) continue;   // threadAt() is slow for a solid with many round faces.
        const Screw q = threadAt(m, {i}, &seen); if (q.faces.empty()) continue;
        done.insert(q.faces.begin(), q.faces.end()); done.insert(q.tops.begin(), q.tops.end());
        const TopoDS_Face top = m.face(*q.tops.begin()); const gp_Cylinder c = BRepAdaptor_Surface(top, false).Cylinder(); ThreadRing r; r.axis = c.Axis(); r.pitch = q.pitch; r.hole = isHole(top); r.top = r.groove.root = r.full.root = c.Radius();
        auto add = [&](int k, ThreadRing::Part& to) {
            for (TopExp_Explorer e(m.faces(k), TopAbs_EDGE); e.More(); e.Next()) {
                const TopoDS_Edge edge = TopoDS::Edge(e.Current()); if (BRep_Tool::Degenerated(edge)) continue;
                const BRepAdaptor_Curve l(edge);
                for (int j = 0; j <= 16; ++j) {
                    const gp_Pnt p = l.Value(l.FirstParameter() + (l.LastParameter() - l.FirstParameter()) * j / 16); const double d = gp_Lin(r.axis).Distance(p), h = gp_Vec(r.axis.Location(), p).Dot(gp_Vec(r.axis.Direction()));
                    to.root = r.hole ? std::max(to.root, d) : std::min(to.root, d); to.from = std::min(to.from, h); to.to = std::max(to.to, h);
                }
            }
        };
        for (int k : q.faces) { add(k, r.groove); add(k, r.full); }
        std::set<int> all = q.faces; all.insert(q.tops.begin(), q.tops.end()); for (int k : q.tops) add(k, r.full);
        for (int k : std::set<int>(all)) m.around(k, [&](const TopoDS_Edge&, int j) {
            const BRepAdaptor_Surface b(m.face(j), false); if (all.count(j) || b.GetType() != GeomAbs_Cone || !b.Cone().Axis().Direction().IsParallel(r.axis.Direction(), 1e-6) || gp_Lin(r.axis).Distance(b.Cone().Location()) > 1e-5) return;
            all.insert(j); add(j, r.full);
        });
        out.push_back(r);
    }
    return out;
}
// Each side of one thread crosses all turns of the other thread. OpenCASCADE then calculates for more than a minute (#358).
int threadsCross(const TopoDS_Shape& a, const TopoDS_Shape& b) {
    int found = 0;
    auto curved = [](const TopoDS_Shape& s) { for (TopExp_Explorer e(s, TopAbs_FACE); e.More(); e.Next()) if (const auto t = BRepAdaptor_Surface(TopoDS::Face(e.Current()), false).GetType(); t == GeomAbs_BSplineSurface || t == GeomAbs_BezierSurface || t == GeomAbs_OtherSurface) return true; return false; };
    if (!curved(a) || !curved(b)) return 0;
    const auto p = threadsOf(a); if (p.empty()) return 0;
    const auto q = threadsOf(b);
    for (auto& x : p) for (auto& y : q) {
        const gp_Dir d = x.axis.Direction(); if (!d.IsParallel(y.axis.Direction(), 1e-4) || gp_Lin(x.axis).Distance(y.axis.Location()) > 0.01) continue;
        if (std::max(x.top, x.groove.root) < std::min(y.top, y.groove.root) || std::max(y.top, y.groove.root) < std::min(x.top, x.groove.root)) continue;
        const double at = gp_Vec(x.axis.Location(), y.axis.Location()).Dot(gp_Vec(d)), way = d.Dot(y.axis.Direction()) > 0 ? 1 : -1, m = at + way * y.groove.from, n = at + way * y.groove.to;
        if (std::min(m, n) < x.groove.to - 0.01 && std::max(m, n) > x.groove.from + 0.01) {
            if (std::fabs(x.pitch - y.pitch) > 0.05 * std::max(std::fabs(x.pitch), std::fabs(y.pitch))) return 2;
            found = 1;
        }
    }
    return found;
}
TopoDS_Shape removeFaces(const TopoDS_Shape& solid, const std::vector<int>& faces) {
    if (faces.empty()) fail("Select one face or more");
    try {
        // OpenCASCADE uses the display mesh of the solid here. Without this copy, the result can be different after the app opens the part again.
        const TopoDS_Shape s = BRepBuilderAPI_Copy(solid, true, false).Shape();
        const Solid m(s); for (int i : faces) m.face(i);
        std::set<int> on = withHalves(m, {faces.begin(), faces.end()});
        // OpenCASCADE cannot extend one side of a thread. It calculates for minutes and then gives an error. All sides together are quick.
        if (const Screw q = threadAt(m, on); q.touches) fail(kThread); else { for (int i : q.tops) on.erase(i); on.insert(q.faces.begin(), q.faces.end()); }
        if ((int)on.size() >= m.faces.Extent()) fail(kOpen);
        // A full shape needs no calculation. OpenCASCADE needs up to minutes to extend a free curved side of a pattern or a letter, and the result is not useful. Then the full shape goes too.
        bool all = false, free = false; const TopoDS_Shape whole = withoutShapes(s, on, &all); auto bent = [&](int i) { return BRepAdaptor_Surface(m.face(i), false).GetType() >= GeomAbs_BezierSurface; };
        std::set<int> beside; for (int i : on) { free |= bent(i); m.around(i, [&](const TopoDS_Edge&, int k) { if (!on.count(k) && bent(k)) beside.insert(k); }); } free |= beside.size() > 2;
        if (!whole.IsNull() && (all || free)) return whole;
        BRepAlgoAPI_Defeaturing d; d.SetShape(s); for (int i : on) d.AddFaceToRemove(m.faces(i)); d.SetRunParallel(true); Progress g; d.Build(g.range());
        const bool done = !(!d.IsDone() || d.HasErrors() || d.HasWarning(STANDARD_TYPE(BOPAlgo_AlertUnableToRemoveTheFeature)) || d.HasWarning(STANDARD_TYPE(BOPAlgo_AlertRemoveFeaturesFailed)));
        if (auto* q = stopNow(); whole.IsNull() || (q && q->ask())) { if (!done) fail(kOpen); return checked(s, d.Shape(), kOpen); }
        if (done) try { return checked(s, d.Shape(), kOpen); } catch (const KernelError&) {}
        return whole;   // Without one face, the solid stays open. Thus the full shape goes.
    } catch (const Standard_Failure&) { fail(kOpen); }
}
}
