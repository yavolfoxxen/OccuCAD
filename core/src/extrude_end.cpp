// SPDX-License-Identifier: LGPL-2.1-or-later
#include "extrude_end.h"
#include <BOPAlgo_Splitter.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <BRepGProp.hxx>
#include <BRepLib.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepPrimAPI_MakeRevol.hxx>
#include <BRepPrimAPI_MakeSphere.hxx>
#include <BRepPrimAPI_MakeTorus.hxx>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <GProp_GProps.hxx>
#include <Geom_OffsetSurface.hxx>
#include <IntCurvesFace_ShapeIntersector.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <gp_Cone.hxx>
#include <gp_Cylinder.hxx>
#include <gp_Lin.hxx>
#include <gp_Pln.hxx>
#include <gp_Sphere.hxx>
#include <gp_Torus.hxx>
namespace vrcad {
namespace {
[[noreturn]] void fail(const std::string& s) { throw KernelError{s}; }
template<class F> TopoDS_Shape guard(F f) { try { return f(); } catch (const Standard_Failure&) { fail("The shape could not stop at this face. Use a length"); } }
TopoDS_Shape needSolid(const TopoDS_Shape& s) { GProp_GProps g; if (!s.IsNull()) BRepGProp::VolumeProperties(s, g); if (std::fabs(g.Mass()) < 1e-9) fail("There is no space between the sketch and the face"); return s; }
const char* const kOpen = "The face does not close the shape. Use a smaller sketch, a different face or a length";
double diag(const TopoDS_Shape& s) { Bnd_Box b; BRepBndLib::Add(s, b); return b.IsVoid() ? 0 : std::sqrt(b.SquareExtent()); }
double areaOf(const TopoDS_Shape& s) { GProp_GProps g; BRepGProp::SurfaceProperties(s, g); return g.Mass(); }
gp_Pnt middle(const TopoDS_Shape& s) { GProp_GProps g; BRepGProp::SurfaceProperties(s, g); return g.CentreOfMass(); }
gp_Ax3 axes(const TopoDS_Shape& f, const gp_Dir& d) { const gp_Pln p = BRepAdaptor_Surface(TopoDS::Face(TopExp_Explorer(f, TopAbs_FACE).Current())).Plane(); return gp_Ax3(p.Location(), d, p.XAxis().Direction()); }
TopoDS_Shape moved(const TopoDS_Shape& s, const gp_Vec& v) { gp_Trsf t; t.SetTranslation(v); return BRepBuilderAPI_Transform(s, t).Shape(); }
// The distances along a line where it touches the shape
std::vector<double> hits(const TopoDS_Shape& s, const gp_Pnt& p, const gp_Dir& d) {
    IntCurvesFace_ShapeIntersector x; x.Load(s, 1e-6); x.Perform(gp_Lin(p, d), 1e-5, 1e6); std::vector<double> t; if (x.IsDone()) for (int i = 1; i <= x.NbPnt(); ++i) t.push_back(x.WParameter(i)); std::sort(t.begin(), t.end()); return t;
}
std::vector<gp_Pnt> samples(const TopoDS_Shape& f) {
    std::vector<gp_Pnt> out = {middle(f)};
    for (TopExp_Explorer e(f, TopAbs_EDGE); e.More(); e.Next()) { BRepAdaptor_Curve q(TopoDS::Edge(e.Current())); for (int i = 0; i < 16; ++i) out.push_back(q.Value(q.FirstParameter() + (q.LastParameter() - q.FirstParameter()) * i / 16)); }
    return out;
}
// The solids of s that start at the sketch. base: gets the area of the sketch that they cover.
std::vector<TopoDS_Shape> starting(const TopoDS_Shape& s, const gp_Pln& plane, double& base) {
    std::vector<TopoDS_Shape> out; base = 0;
    for (TopExp_Explorer e(s, TopAbs_SOLID); e.More(); e.Next()) {
        double a = 0;
        for (TopExp_Explorer k(e.Current(), TopAbs_FACE); k.More(); k.Next()) { const BRepAdaptor_Surface q(TopoDS::Face(k.Current())); if (q.GetType() == GeomAbs_Plane && q.Plane().Axis().Direction().IsParallel(plane.Axis().Direction(), 1e-6) && plane.Distance(q.Plane().Location()) < 1e-4) a += areaOf(k.Current()); }
        if (a > 1e-7) { out.push_back(e.Current()); base += a; }
    }
    return out;
}
TopoDS_Shape together(const std::vector<TopoDS_Shape>& l) { if (l.size() == 1) return l[0]; BRep_Builder b; TopoDS_Compound c; b.MakeCompound(c); for (auto& x : l) b.Add(c, x); return c; }
TopoDS_Shape prism(const TopoDS_Shape& f, const gp_Ax3& a, double to, double lean) { return lean == 0 ? extrude(f, a.Direction(), 0, to) : taper(f, a, 0, to, lean); }
// Tries a length, and a larger one if the shape does not end. With inclined sides, a shape that is too long is not possible.
TopoDS_Shape longer(double first, double most, double lean, const std::function<TopoDS_Shape(double)>& make) {
    std::vector<double> all; if (lean != 0 && first > 0) for (double k : {1.02, 1.3, 2.0}) if (first * k + 0.05 < most) all.push_back(first * k + 0.05); all.push_back(most);
    for (size_t i = 0;; ++i) try { return make(all[i]); } catch (const KernelError& e) { if (i + 1 == all.size()) { if (i && e.text != kOpen) fail(kOpen); throw; } }
}
// The full solid inside the surface of a round face. Null for a free face.
TopoDS_Shape fullSolid(const BRepAdaptor_Surface& s, double size, double grow) {
    const char* const small = "The distance from the face is too large"; auto ax = [](const gp_Ax3& a) { return gp_Ax2(a.Location(), a.Direction(), a.XDirection()); };
    if (s.GetType() == GeomAbs_Cylinder) { const gp_Cylinder c = s.Cylinder(); const double r = c.Radius() + grow; if (r < 1e-4) fail(small); gp_Ax2 a = ax(c.Position()); a.Translate(gp_Vec(a.Direction()) * -size); return BRepPrimAPI_MakeCylinder(a, r, 2 * size).Solid(); }
    if (s.GetType() == GeomAbs_Sphere) { const gp_Sphere c = s.Sphere(); const double r = c.Radius() + grow; if (r < 1e-4) fail(small); return BRepPrimAPI_MakeSphere(ax(c.Position()), r).Solid(); }
    if (s.GetType() == GeomAbs_Torus) { const gp_Torus c = s.Torus(); const double r = c.MinorRadius() + grow; if (r < 1e-4) fail(small); if (r >= c.MajorRadius()) return {}; return BRepPrimAPI_MakeTorus(ax(c.Position()), c.MajorRadius(), r).Solid(); }
    if (s.GetType() == GeomAbs_Cone) {   // One side of the apex only
        const gp_Cone c = s.Cone(); gp_Vec out(c.Apex(), s.Value((s.FirstUParameter() + s.LastUParameter()) / 2, (s.FirstVParameter() + s.LastVParameter()) / 2)); gp_Dir d = c.Axis().Direction(); if (out.Dot(gp_Vec(d)) < 0) d.Reverse();
        const double h = std::fabs(c.SemiAngle()); const gp_Pnt tip = c.Apex().Translated(gp_Vec(d) * (-grow / std::sin(h))); const gp_Dir x = c.Position().XDirection();
        BRepBuilderAPI_MakePolygon m(tip, tip.Translated(gp_Vec(d) * size), tip.Translated(gp_Vec(d) * size + gp_Vec(x) * (size * std::tan(h))), true); return BRepPrimAPI_MakeRevol(BRepBuilderAPI_MakeFace(m.Wire(), true).Face(), gp_Ax1(tip, d)).Shape();
    }
    return {};
}
}
TopoDS_Shape extrudeToCurved(const TopoDS_Shape& f, const gp_Dir& d, const TopoDS_Shape& to, double gap, int want, double* end, double lean) {
    return guard([&]() -> TopoDS_Shape {
        const gp_Ax3 a = axes(f, d); const gp_Pnt m = middle(f); const TopoDS_Face face = TopoDS::Face(to); const BRepAdaptor_Surface s(face); const double size = diag(f), far = m.Distance(middle(face)) + 2 * diag(face) + size + std::fabs(gap) + 1, big = 4 * far + 4 * size;
        TopoDS_Shape full = fullSolid(s, big, 0);
        // The side: where the line from the middle of the sketch touches the face, then the full surface.
        int side = 0; double h = 0;
        for (const TopoDS_Shape& q : {TopoDS_Shape(face), full}) if (!side && !q.IsNull()) {
            const auto up = hits(q, m, d), down = hits(q, m, d.Reversed()); if (up.empty() && down.empty()) continue;
            side = down.empty() ? 1 : up.empty() ? -1 : want ? want : up[0] <= down[0] ? 1 : -1; h = side > 0 ? up[0] : down[0];
        }
        if (!side) fail("The face must be in front of the sketch, not at its side");
        const gp_Pln plane(a); const double all = areaOf(f); double first = 0;
        auto closed = [&](const TopoDS_Shape& cells, double L) {
            double base = 0; const auto l = starting(cells, plane, base); if (l.empty() || base < all * (1 - 1e-4)) fail("The sketch goes across the surface of this face. Move the sketch away from it");
            for (auto& x : l) if (reachOf(x, a, side) > L - 1e-3) fail(kOpen);
            return needSolid(together(l));
        };
        if (!full.IsNull()) {
            BRepClass3d_SolidClassifier c(full, m.Translated(gp_Vec(d) * (side * std::min(1e-3, h / 2))), 1e-7); const bool inside = c.State() == TopAbs_IN;
            if (gap != 0) { full = fullSolid(s, big, inside ? -gap : gap); if (full.IsNull()) fail("The distance from the face is too large"); const auto q = hits(full, m, gp_Dir(gp_Vec(d) * side)); if (q.empty()) fail("The distance from the face is too large"); h = q[0]; }
            for (auto& p : samples(f)) if (const auto q = hits(full, p, gp_Dir(gp_Vec(d) * side)); !q.empty()) first = std::max(first, q[0]);
            if (end) *end = side * h;
            return longer(first, std::max(far, first * 1.1 + 1), lean, [&](double L) { return closed(boolean(prism(f, a, side * L, lean), full, inside ? '&' : '-'), L); });
        }
        // A free face: the face becomes larger, and divides a long shape.
        double u0, u1, v0, v1; BRepTools::UVBounds(face, u0, u1, v0, v1); Handle(Geom_Surface) g = BRep_Tool::Surface(face); TopoDS_Face cut = BRepBuilderAPI_MakeFace(g, u0, u1, v0, v1, 1e-6).Face();
        try { TopoDS_Face wide; BRepLib::ExtendFace(cut, size, true, true, true, true, wide); if (!wide.IsNull()) cut = wide; } catch (const Standard_Failure&) {}
        if (gap != 0) {
            BRepTools::UVBounds(cut, u0, u1, v0, v1); g = BRep_Tool::Surface(cut); TopoDS_Face best; double near = 1e300;
            for (double k : {gap, -gap}) { const TopoDS_Face q = BRepBuilderAPI_MakeFace(new Geom_OffsetSurface(g, k), u0, u1, v0, v1, 1e-6).Face(); const auto t = hits(q, m, gp_Dir(gp_Vec(d) * side)); if (!t.empty() && (gap > 0 ? t[0] : -t[0]) < near) { near = gap > 0 ? t[0] : -t[0]; best = q; h = t[0]; } }
            if (best.IsNull()) fail("The distance from the face is too large"); cut = best;
        }
        for (auto& p : samples(f)) if (const auto q = hits(cut, p, gp_Dir(gp_Vec(d) * side)); !q.empty()) first = std::max(first, q[0]);
        if (end) *end = side * h;
        return longer(first, std::max(far, first * 1.1 + 1), lean, [&](double L) {
            BOPAlgo_Splitter x; x.AddArgument(prism(f, a, side * L, lean)); x.AddTool(cut); x.SetFuzzyValue(1e-5); x.Perform(); if (x.HasErrors()) fail(kOpen); return closed(x.Shape(), L);
        });
    });
}
TopoDS_Shape extrudeToNext(const TopoDS_Shape& f, const gp_Dir& d, const std::vector<TopoDS_Shape>& solids, int side, bool inside, double gap, double* end, double lean) {
    return guard([&]() -> TopoDS_Shape {
        const gp_Ax3 a = axes(f, d); const gp_Pln plane(a); const gp_Vec way = gp_Vec(d) * side; double far = 0, first = 0; for (auto& s : solids) far = std::max(far, reachOf(s, a, side));
        if (far < 1e-6) fail("There is no solid on this side of the sketch"); far += 1; const auto at = samples(f);
        for (auto& p : at) { double near = 0; for (auto& s : solids) { const auto q = hits(s, p, gp_Dir(way)); if (!q.empty() && (near == 0 || q[0] < near)) near = q[0]; } first = std::max(first, near); if (&p == &at[0] && end) *end = side * near; }
        return longer(first, far, lean, [&](double L) {
            const TopoDS_Shape tool = prism(f, a, side * L, lean); double base = 0; std::vector<TopoDS_Shape> l;
            if (inside) {
                for (auto& s : solids) if (boxesMeet(tool, s)) for (auto& x : starting(boolean(tool, s, '&'), plane, base)) l.push_back(x);
                if (l.empty()) fail("The sketch does not touch the solid. Use a length");
                TopoDS_Shape r = together(l);
                if (gap > 0) { l = starting(boolean(r, moved(r, way * -gap), '&'), plane, base); if (l.empty()) fail("The distance from the face is too large"); r = together(l); }
                if (lean != 0 && L < far && reachOf(r, a, side) > L - 1e-3) fail(kOpen);
                return needSolid(r);
            }
            TopoDS_Shape r = tool;
            for (auto& s : solids) { if (boxesMeet(r, s)) r = boolean(r, s, '-'); if (gap > 0) if (const TopoDS_Shape q = moved(s, way * -gap); boxesMeet(r, q)) r = boolean(r, q, '-'); }
            l = starting(r, plane, base); if (l.empty()) fail("The sketch is inside a solid. Use a length");
            for (auto& x : l) if (reachOf(x, a, side) > L - 1e-3) fail("No face closes the shape. Use a smaller sketch or a length");
            return needSolid(together(l));
        });
    });
}
}
