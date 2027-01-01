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
#include <cmath>
#include "stop.h"
#include <map>
namespace vrcad {
namespace {
constexpr double kPi = 3.14159265358979323846;
[[noreturn]] void fail(const std::string& t) { throw KernelError{t}; }
const char* const kOpen = "The app cannot close the solid without these faces. Select all faces of the hole, the round edge or the text";
const char* const kNoMove = "The faces cannot move by this distance. Use a smaller distance, or also select the adjacent faces";
const char* const kNoRadius = "This face cannot have this radius";
const char* const kThread = "Delete the thread in the history. Remove faces is slow on the faces of a thread";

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
// Faces from a thread are helical (usually BSpline or other non-elementary surfaces). Defeaturing them can take minutes.
bool isThreadFace(const TopoDS_Face& f) {
    BRepAdaptor_Surface a(f); const auto t = a.GetType();
    return t != GeomAbs_Plane && t != GeomAbs_Cylinder && t != GeomAbs_Sphere && t != GeomAbs_Cone && t != GeomAbs_Torus && t != GeomAbs_SurfaceOfExtrusion && t != GeomAbs_SurfaceOfRevolution;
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
TopoDS_Shape removeFaces(const TopoDS_Shape& s, const std::vector<int>& faces) {
    if (faces.empty()) fail("Select one face or more");
    try {
        const Solid m(s); for (int i : faces) m.face(i);
        const std::set<int> on = withHalves(m, {faces.begin(), faces.end()}); if ((int)on.size() >= m.faces.Extent()) fail(kOpen);
        // Refuse faces from a thread (or other free-form surfaces). Defeaturing them can take minutes (#332).
        for (int i : on) if (isThreadFace(m.face(i))) fail(kThread);
        BRepAlgoAPI_Defeaturing d; d.SetShape(s); for (int i : on) d.AddFaceToRemove(m.faces(i)); d.SetRunParallel(true); Progress g; d.Build(g.range());
        if (!d.IsDone() || d.HasErrors() || d.HasWarning(STANDARD_TYPE(BOPAlgo_AlertUnableToRemoveTheFeature)) || d.HasWarning(STANDARD_TYPE(BOPAlgo_AlertRemoveFeaturesFailed))) fail(kOpen);
        return checked(s, d.Shape(), kOpen);
    } catch (const Standard_Failure&) { fail(kOpen); }
}
}
