// SPDX-License-Identifier: LGPL-2.1-or-later
// A space with a gap around a solid, so that a printed part can go in.
#include "gap.h"
#include "formats.h"
#include "mesh.h"
#include "stop.h"
#include <BRepAdaptor_Surface.hxx>
#include <BRepAlgoAPI_Splitter.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeSolid.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepClass_FaceClassifier.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepLProp_SLProps.hxx>
#include <BRepOffset_MakeOffset.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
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
namespace vrcad {
namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr int kManyFaces = 400;   // With more flat faces, the movement of the points is much quicker than the offset of OpenCASCADE.
// With more faces than this, or more free curved faces, the offset of OpenCASCADE is slow and almost always fails.
constexpr int kManyRound = 150, kManyFree = 12;
[[noreturn]] void fail(const std::string& t) { throw KernelError{t}; }
const char* const kNoGap = "The app cannot make this gap around the second solid. Use a smaller gap";
gp_Vec normalAt(const TopoDS_Face& f, double u, double v) {
    BRepAdaptor_Surface a(f); BRepLProp_SLProps p(a, u, v, 1, 1e-9); if (!p.IsNormalDefined()) return {};
    return f.Orientation() == TopAbs_REVERSED ? -gp_Vec(p.Normal()) : gp_Vec(p.Normal());
}
bool flatOnly(const TopTools_IndexedMapOfShape& faces) { for (int i = 1; i <= faces.Extent(); ++i) if (BRepAdaptor_Surface(TopoDS::Face(faces(i))).GetType() != GeomAbs_Plane) return false; return true; }
int freeFaces(const TopTools_IndexedMapOfShape& faces) { int n = 0; for (int i = 1; i <= faces.Extent(); ++i) n += BRepAdaptor_Surface(TopoDS::Face(faces(i)), false).GetType() >= GeomAbs_BezierSurface; return n; }   // Not a plane, a cylinder, a cone, a ball or a ring
// True if two faces continue smoothly somewhere. Then the offset with sharp corners can be incorrect.
bool smoothEdges(const TopoDS_Shape& s) {
    TopTools_IndexedDataMapOfShapeListOfShape at; TopExp::MapShapesAndAncestors(s, TopAbs_EDGE, TopAbs_FACE, at);
    for (int i = 1; i <= at.Extent(); ++i) {
        const TopoDS_Edge e = TopoDS::Edge(at.FindKey(i)); if (at(i).Extent() != 2 || BRep_Tool::Degenerated(e)) continue;
        gp_Vec n[2]; int k = 0;
        for (auto& x : at(i)) { double a, b; Handle(Geom2d_Curve) c = BRep_Tool::CurveOnSurface(e, TopoDS::Face(x), a, b); if (c.IsNull()) break; const gp_Pnt2d q = c->Value(a + (b - a) * 0.37); n[k++] = normalAt(TopoDS::Face(x), q.X(), q.Y()); }
        if (k == 2 && !at(i).First().IsSame(at(i).Last()) && n[0].Magnitude() > 0.5 && n[1].Magnitude() > 0.5 && n[0].Angle(n[1]) < 1e-2) return true;
    }
    return false;
}
TopoDS_Shape exact(const TopoDS_Shape& s, double gap, GeomAbs_JoinType join) {
    BRepOffset_MakeOffset o; o.Initialize(s, gap, 1e-4, BRepOffset_Skin, false, false, join); Progress g; o.MakeOffsetShape(g.range());
    if (!o.IsDone()) fail(kNoGap);
    TopoDS_Shape q = o.Shape(); if (q.IsNull()) fail(kNoGap);
    if (!TopExp_Explorer(q, TopAbs_SOLID).More()) { TopExp_Explorer e(q, TopAbs_SHELL); if (!e.More()) fail(kNoGap); BRepBuilderAPI_MakeSolid m(TopoDS::Shell(e.Current())); if (!m.IsDone()) fail(kNoGap); q = m.Solid(); }   // A solid with flat faces only
    const TopoDS_Shape r = needClean(s, q, kNoGap);
    // OpenCASCADE can give an incorrect solid without an error. Thus measure the gap.
    TopoDS_Compound a, b; BRep_Builder bb; bb.MakeCompound(a); bb.MakeCompound(b);
    for (TopExp_Explorer e(s, TopAbs_FACE); e.More(); e.Next()) bb.Add(a, e.Current());
    for (TopExp_Explorer e(r, TopAbs_FACE); e.More(); e.Next()) bb.Add(b, e.Current());
    BRepExtrema_DistShapeShape d(a, b); if (!d.IsDone() || std::fabs(d.Value() - gap) > 1e-3 * gap + 1e-5 || volume(r) <= volume(s)) fail(kNoGap);
    return r;
}
occumesh::Mesh triangles(const TopoDS_Shape& s, double deflection) {
    const TriMesh t = weldedMesh(s, deflection); occumesh::Mesh m;
    for (auto& p : t.pos) m.points.push_back({p.x, p.y, p.z});
    for (size_t i = 0; i + 2 < t.tri.size(); i += 3) m.faces.push_back({t.tri[i], t.tri[i + 1], t.tri[i + 2]});
    return m;
}
TopoDS_Shape solidOf(const occumesh::Mesh& m, const char* text) {
    if (!occumesh::check(m).closed() || occumesh::crossing(m)) fail(text);
    TriMesh t; for (auto& p : m.points) t.pos.push_back({p.x, p.y, p.z}); for (auto& f : occumesh::triangulate(m)) t.tri.insert(t.tri.end(), f.begin(), f.end());
    return meshSolid(t);
}
// Each point of the triangles moves out, so that each triangle moves by the gap or a little more.
TopoDS_Shape coarse(const TopoDS_Shape& s, double gap, bool flat) {
    const double off = flat ? 0 : std::min(0.1 * gap, 0.05); occumesh::Mesh m = triangles(s, flat ? 0.1 : off);
    if (m.faces.size() > 20000) fail("The second solid has too many faces for a gap. Use a solid with fewer faces");
    const auto n = occumesh::pointNormals(m, {}); for (size_t i = 0; i < m.points.size(); ++i) m.points[i] += n[i] * (gap + off);
    return solidOf(m, kNoGap);
}
// The sides of round faces, where the direction only touches them. The planes divide the faces there.
std::vector<gp_Pln> sides(const TopTools_IndexedMapOfShape& faces, const gp_Dir& d) {
    std::vector<gp_Pln> out;
    auto add = [&](const gp_Pnt& p, const gp_Vec& n) { if (n.Magnitude() < 1e-9) return; const gp_Pln q(p, gp_Dir(n)); for (auto& o : out) if (o.Axis().Direction().IsParallel(q.Axis().Direction(), 1e-9) && o.Distance(p) < 1e-7) return; out.push_back(q); };
    for (int i = 1; i <= faces.Extent(); ++i) {
        BRepAdaptor_Surface a(TopoDS::Face(faces(i))); const gp_Vec v(d);
        if (a.GetType() == GeomAbs_Cylinder) { const gp_Vec z(a.Cylinder().Axis().Direction()); add(a.Cylinder().Location(), v - z * v.Dot(z)); }
        else if (a.GetType() == GeomAbs_Sphere) add(a.Sphere().Location(), v);
        else if (a.GetType() == GeomAbs_Torus) { if (a.Torus().Axis().Direction().IsParallel(d, 1e-9)) add(a.Torus().Location(), v); }
        else if (a.GetType() == GeomAbs_Cone) {   // The direction out of the cone is cos(a) * r - sin(a) * z. It is at a right angle to the direction on two lines.
            const gp_Cone c = a.Cone(); const gp_Vec z(c.Axis().Direction()), x(c.Position().XDirection()), y(c.Position().YDirection());
            const double p = v.Dot(x), q = v.Dot(y), h = std::hypot(p, q), k = std::tan(c.SemiAngle()) * v.Dot(z); if (h < 1e-9 || std::fabs(k) >= h) continue;
            for (double sign : {1.0, -1.0}) { const double t = std::atan2(q, p) + sign * std::acos(k / h); add(c.Location(), z.Crossed(x * std::cos(t) + y * std::sin(t))); }
        }
    }
    return out;
}
// 1: the face looks in the direction. -1: it does not. 0: one part does.
int looks(const TopoDS_Face& f, const gp_Dir& d) {
    double a, b, c, e; BRepTools::UVBounds(f, a, b, c, e); bool up = false, down = false;
    for (int i = 0; i < 8; ++i) for (int k = 0; k < 8; ++k) {
        const double u = a + (b - a) * (i + 0.5) / 8, v = c + (e - c) * (k + 0.5) / 8; const double x = normalAt(f, u, v).Dot(gp_Vec(d)); if (std::fabs(x) < 1e-6) continue;
        if (x > 0 ? up : down) continue;
        if (BRepClass_FaceClassifier(f, gp_Pnt2d(u, v), 1e-7).State() == TopAbs_IN) (x > 0 ? up : down) = true;
    }
    return up && down ? 0 : up ? 1 : -1;
}
TopoDS_Shape exactWay(const TopoDS_Shape& s, const gp_Dir& d, double length) {
    TopTools_IndexedMapOfShape faces; TopExp::MapShapes(s, TopAbs_FACE, faces); const double L = 4 * diagonal(s); TopoDS_Shape cut = s;
    if (const auto planes = sides(faces, d); !planes.empty()) {
        if (planes.size() > 40) fail(kNoWay); TopTools_ListOfShape args, tools; args.Append(s);
        Vec3 lo, hi; bounds(s, lo, hi); const gp_Pnt c((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, (lo.z + hi.z) / 2);
        for (auto p : planes) { const gp_Vec n(p.Axis().Direction()); p.SetLocation(c.Translated(n * gp_Vec(c, p.Location()).Dot(n))); tools.Append(BRepBuilderAPI_MakeFace(p, -L, L, -L, L).Face()); }
        BRepAlgoAPI_Splitter q; q.SetArguments(args); q.SetTools(tools); q.SetNonDestructive(true); q.SetFuzzyValue(1e-6); Progress g; q.Build(g.range()); if (!q.IsDone() || q.HasErrors()) fail(kNoWay); cut = q.Shape();
    }
    // The splitter also makes faces in the solid. Only the faces that belong to one piece are on the outside.
    TopTools_IndexedDataMapOfShapeListOfShape of; TopExp::MapShapesAndAncestors(cut, TopAbs_FACE, TopAbs_SOLID, of); TopoDS_Compound all; BRep_Builder bb; bb.MakeCompound(all); bool any = false; double most = 0, sum = 0;
    for (TopExp_Explorer e(cut, TopAbs_FACE); e.More(); e.Next()) {
        if (of.FindFromKey(e.Current()).Extent() != 1) continue;
        const int k = looks(TopoDS::Face(e.Current()), d); if (k == 0) fail(kNoWay); if (k < 0) continue;
        const TopoDS_Shape q = BRepPrimAPI_MakePrism(e.Current(), gp_Vec(d) * length, true).Shape(); const double v = std::fabs(volume(q)); most = std::max(most, v); sum += v; bb.Add(all, q); any = true;
    }
    if (!any) fail(kNoWay);
    const TopoDS_Shape r = boolean(s, all, '+'); const double grow = volume(r) - volume(s);   // The prisms can overlap each other, but not the solid at the largest one.
    if (!BRepCheck_Analyzer(r).IsValid() || grow < 0.5 * most || grow > 1.001 * sum) fail(kNoWay);
    return r;
}
// For triangles: the faces that look away from the direction, straight sides at their border, and a flat end.
TopoDS_Shape coarseWay(const TopoDS_Shape& s, const gp_Dir& d, double length) {
    const occumesh::Mesh m = triangles(s, 0.02); const occumesh::V v{d.X(), d.Y(), d.Z()}; occumesh::Mesh out; std::vector<int> low(m.points.size(), -1); double end = -1e300;
    for (auto& p : m.points) end = std::max(end, dot(p, v)); end += length;
    auto at = [&](int i) { int& k = low[(size_t)i]; if (k < 0) { k = (int)out.points.size(); const auto p = m.points[(size_t)i]; out.points.push_back(p); out.points.push_back(p + v * (end - dot(p, v))); } return k; };
    std::set<occumesh::Edge> border; std::vector<std::array<int, 3>> back;
    for (size_t i = 0; i < m.faces.size(); ++i) if (dot(m.normal(i), v) < -1e-7) back.push_back({m.faces[i][0], m.faces[i][1], m.faces[i][2]});
    if (back.empty()) fail(kNoWay);
    for (auto& f : back) for (int k = 0; k < 3; ++k) { const occumesh::Edge e{f[(size_t)k], f[(size_t)(k + 1) % 3]}; if (!border.erase({e.second, e.first})) border.insert(e); }
    // Two of these faces behind each other are not possible here.
    const gp_Ax2 ax(gp_Pnt(), d); const gp_Vec x(ax.XDirection()), y(ax.YDirection()); struct T { V2 p[3]; double x0, x1, y0, y1; }; std::vector<T> flat;
    for (auto& f : back) { T t; for (int k = 0; k < 3; ++k) { const auto q = m.points[(size_t)f[(size_t)k]]; t.p[k] = {q.x * x.X() + q.y * x.Y() + q.z * x.Z(), q.x * y.X() + q.y * y.Y() + q.z * y.Z()}; }
        t.x0 = std::min({t.p[0].x, t.p[1].x, t.p[2].x}); t.x1 = std::max({t.p[0].x, t.p[1].x, t.p[2].x}); t.y0 = std::min({t.p[0].y, t.p[1].y, t.p[2].y}); t.y1 = std::max({t.p[0].y, t.p[1].y, t.p[2].y}); flat.push_back(t); }
    std::sort(flat.begin(), flat.end(), [](auto& a, auto& b) { return a.x0 < b.x0; });
    auto apart = [](const T& a, const T& b) {   // True if one side of "a" has the full triangle "b" on its other side
        const double area = (a.p[1].x - a.p[0].x) * (a.p[2].y - a.p[0].y) - (a.p[1].y - a.p[0].y) * (a.p[2].x - a.p[0].x), sign = area < 0 ? -1 : 1;
        for (int k = 0; k < 3; ++k) { const V2 p = a.p[k], q = a.p[(k + 1) % 3]; const double l = std::hypot(q.x - p.x, q.y - p.y); if (l < 1e-9) return true; bool all = true; for (auto& r : b.p) all &= sign * ((q.x - p.x) * (r.y - p.y) - (q.y - p.y) * (r.x - p.x)) / l < 1e-5; if (all) return true; }
        return false;
    };
    for (size_t i = 0; i < flat.size(); ++i) for (size_t k = i + 1; k < flat.size() && flat[k].x0 < flat[i].x1; ++k) if (flat[k].y0 < flat[i].y1 && flat[i].y0 < flat[k].y1 && !apart(flat[i], flat[k]) && !apart(flat[k], flat[i])) fail(kNoWay);
    for (auto& f : back) { const int a = at(f[0]), b = at(f[1]), c = at(f[2]); out.faces.push_back({a, b, c}); out.faces.push_back({a + 1, c + 1, b + 1}); }
    for (auto& [a, b] : border) { const int p = at(a), q = at(b); out.faces.push_back({q, p, p + 1}); out.faces.push_back({q, p + 1, q + 1}); }
    return solidOf(out, kNoWay);
}
}
const char* const kNoWay = "The space cannot continue in this direction, because parts of the second solid are behind each other. Select a different direction";
TopoDS_Shape withGap(const TopoDS_Shape& s, double gap, bool triangles) {
    if (!(gap >= 0)) fail("The gap must be zero or more"); if (gap < 1e-7) return s;
    TopTools_IndexedMapOfShape faces; TopExp::MapShapes(s, TopAbs_FACE, faces); const bool flat = flatOnly(faces);
    if (!triangles && (flat ? faces.Extent() <= kManyFaces : faces.Extent() <= kManyRound && freeFaces(faces) <= kManyFree)) {
        const bool smooth = smoothEdges(s);
        for (auto join : {smooth ? GeomAbs_Arc : GeomAbs_Intersection, smooth ? GeomAbs_Intersection : GeomAbs_Arc}) {
            try { return exact(s, gap, join); } catch (const KernelError&) {} catch (const Standard_Failure&) {}
            if (auto* q = stopNow(); q && q->ask()) fail("The app stopped this calculation");
        }
    }
    try { return coarse(s, gap, flat); } catch (const Standard_Failure&) { fail(kNoGap); }
}
TopoDS_Shape openWay(const TopoDS_Shape& s, const Vec3& direction, double length, bool triangles) {
    const gp_Dir d(direction.x, direction.y, direction.z); TopTools_IndexedMapOfShape faces; TopExp::MapShapes(s, TopAbs_FACE, faces);
    if (!triangles && faces.Extent() <= 150) {
        try { return exactWay(s, d, length); } catch (const KernelError&) {} catch (const Standard_Failure&) {}
        if (auto* q = stopNow(); q && q->ask()) fail("The app stopped this calculation");
    }
    try { return coarseWay(s, d, length); } catch (const Standard_Failure&) { fail(kNoWay); }
}
}
