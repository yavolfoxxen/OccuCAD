// SPDX-License-Identifier: LGPL-2.1-or-later
#include "kernel.h"
#include "spline.h"
#include <BOPAlgo_ArgumentAnalyzer.hxx>
#include <BRepIntCurveSurface_Inter.hxx>
#include <ElCLib.hxx>
#include <Geom2dAPI_InterCurveCurve.hxx>
#include <Geom2dConvert_ApproxCurve.hxx>
#include <Geom2d_BSplineCurve.hxx>
#include <Geom2d_Circle.hxx>
#include <Geom2d_OffsetCurve.hxx>
#include <GeomAPI.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepBndLib.hxx>
#include <BRepLib.hxx>
#include <Geom_CylindricalSurface.hxx>
#include <Geom2d_TrimmedCurve.hxx>
#include <Geom2d_Line.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <IntCurvesFace_ShapeIntersector.hxx>
#include <gp_Lin.hxx>
#include <BRepBuilderAPI_FindPlane.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <GeomAdaptor_Curve.hxx>
#include <Law_Linear.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepAlgoAPI_Section.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <unordered_map>
#include <BRepTools_ReShape.hxx>
#include <BRep_CurveRepresentation.hxx>
#include <BRep_ListOfCurveRepresentation.hxx>
#include <BRep_TEdge.hxx>
#include <BRepClass_FaceClassifier.hxx>
#include <BRepFilletAPI_MakeChamfer.hxx>
#include <BRepFilletAPI_MakeFillet.hxx>
#include <BRepGProp.hxx>
#include <BRepGProp_Domain.hxx>
#include <BRepGProp_Face.hxx>
#include <BRepGProp_Vinert.hxx>
#include <TColStd_Array1OfReal.hxx>
#include <math.hxx>
#include <math_Vector.hxx>
#include <BRepGProp_VinertGK.hxx>
#include <BRepLib.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepTools.hxx>
#include <BRepTools_WireExplorer.hxx>
#include <BRep_Builder.hxx>
#include <ElSLib.hxx>
#include <GCPnts_TangentialDeflection.hxx>
#include <TopTools_MapOfShape.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Iterator.hxx>
#include <array>
#include <atomic>
#include <mapbox/earcut.hpp>
#include <IMeshTools_Parameters.hxx>
#include <BRepOffsetAPI_MakePipeShell.hxx>
#include <BRepOffsetAPI_DraftAngle.hxx>
#include <BRepOffsetAPI_MakeThickSolid.hxx>
#include <BRepOffsetAPI_ThruSections.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCone.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRepPrimAPI_MakeRevol.hxx>
#include <BRepPrimAPI_MakeSphere.hxx>
#include <BRepPrimAPI_MakeTorus.hxx>
#include <BRepTools.hxx>
#include <BRepTools_WireExplorer.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <Geom_Plane.hxx>
#include <GCPnts_AbscissaPoint.hxx>
#include <Geom_TrimmedCurve.hxx>
#include <GeomAPI_ProjectPointOnCurve.hxx>
#include <GProp_GProps.hxx>
#include <GeomAPI_Interpolate.hxx>
#include <TColStd_HArray1OfReal.hxx>
#include <GeomLib_IsPlanarSurface.hxx>
#include <Geom_BSplineCurve.hxx>
#include <Geom_BezierCurve.hxx>
#include <Poly_PolygonOnTriangulation.hxx>
#include <Poly_Triangulation.hxx>
#include <ShapeAnalysis_FreeBounds.hxx>
#include <ShapeFix_Shape.hxx>
#include <ShapeUpgrade_UnifySameDomain.hxx>
#include <Standard_Failure.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <TColgp_Array1OfPnt.hxx>
#include <TColgp_HArray1OfPnt.hxx>
#include <gp_Elips.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_HSequenceOfShape.hxx>
#include <Geom2d_Curve.hxx>
#include <map>
#include <numeric>
#include <set>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <BOPAlgo_BuilderFace.hxx>
#include <BOPTools_AlgoTools.hxx>
#include <BOPTools_AlgoTools3D.hxx>
#include <IntTools_Context.hxx>
#include <BRepAlgoAPI_BuilderAlgo.hxx>
#include <set>
#include <map>
#include <GCPnts_QuasiUniformDeflection.hxx>
#include <fstream>
#include <iterator>
#include <TopTools_IndexedMapOfOrientedShape.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#ifdef VRCAD_STEP
#include <Interface_Static.hxx>
#include <STEPControl_Writer.hxx>
#endif
#include "stop.h"
namespace vrcad {
namespace {
constexpr double kPi = 3.14159265358979323846;
[[noreturn]] void fail(const std::string& t) { throw KernelError{t}; }
template<class F> auto guard(const char* what, F f) -> decltype(f()) {
    if (auto* s = stopNow(); s && s->ask()) fail("The app stopped this calculation");   // The evaluator replaces this text.
    try { return f(); }
    catch (const Standard_Failure&) { fail(std::string(what) + " did not work"); }
}
Vec3 v3(const gp_XYZ& p) { return {p.X(), p.Y(), p.Z()}; }
bool hasSolid(const TopoDS_Shape& s) { return TopExp_Explorer(s, TopAbs_SOLID).More(); }
TopoDS_Shape needSolid(const TopoDS_Shape& s, const char* what) {
    // A solid without volume can stop the fillet code of OpenCASCADE.
    if (s.IsNull() || !hasSolid(s) || std::fabs(volume(s)) < 1e-9) fail(std::string(what) + " gave no solid");
    return s;
}
// "single" gets each curve with its id, and the function then does not connect them.
Handle(TopTools_HSequenceOfShape) connect(const Sketch& s, const gp_Ax3& ax, std::vector<std::pair<int, TopoDS_Shape>>* single = nullptr) {
    auto P = [&](V2 p) { return gp_Pnt(ax.Location().XYZ() + ax.XDirection().XYZ() * p.x + ax.YDirection().XYZ() * p.y); };
    Handle(TopTools_HSequenceOfShape) wires = new TopTools_HSequenceOfShape;
    // The two ends of each open curve. pair is the end that continues the line there.
    struct Tip { V2 p; int pair = -1; };
    std::vector<TopoDS_Edge> open; std::vector<int> ids; std::vector<Tip> ends; bool any = false;
    for (auto& g : s.geos) {
        for (auto& k : g.outline) {   // The letters of a text
            std::vector<TopoDS_Vertex> at; for (auto& q : k) at.push_back(BRepBuilderAPI_MakeVertex(P(g.onText(q.p))));
            BRepBuilderAPI_MakeWire w; const size_t n = k.size(); const double size = std::hypot(g.v[2] - g.v[0], g.v[3] - g.v[1]);
            const bool shut = std::hypot(k[0].p.x - k[n - 1].p.x, k[0].p.y - k[n - 1].p.y) * size < 1e-6;
            for (size_t i = 1; i <= n; ++i) {
                if (i == n && shut) break;
                auto& a = k[i - 1]; auto& b = k[i % n]; const TopoDS_Vertex& e = i % n == 0 || (i == n - 1 && shut) ? at[0] : at[i];
                if (std::hypot(a.p.x - b.p.x, a.p.y - b.p.y) * size < 1e-6) { if (i < n) at[i] = at[i - 1]; continue; }
                BRepBuilderAPI_MakeEdge m;
                if (i < n && b.curve) { TColgp_Array1OfPnt c(1, 3); c(1) = P(g.onText(a.p)); c(2) = P(g.onText(b.c)); c(3) = P(g.onText(b.p)); m = BRepBuilderAPI_MakeEdge(new Geom_BezierCurve(c), at[i - 1], e); }
                else m = BRepBuilderAPI_MakeEdge(at[i - 1], e);
                if (!m.IsDone()) fail("The text is too small");
                w.Add(m.Edge());
            }
            if (!w.IsDone()) fail("The text is too small");
            any = true; if (single) single->push_back({g.id, w.Wire()}); else wires->Append(w.Wire());
        }
        if (g.construction || g.type == Geo::Point) continue;
        auto check = [](V2 p) { if (!(std::fabs(p.x) <= 2e6 && std::fabs(p.y) <= 2e6)) fail("The sketch is too large"); };   // The center of an arc can be far away.
        if (g.type == Geo::Spline) for (V2 p : g.pts) check(p); else if (g.type == Geo::Circle) { check(g.at(Center)); check({g.v[2], 0}); } else { check(g.at(Start)); check(g.at(End)); for (V2 p : g.pts) check(p); }
        BRepBuilderAPI_MakeEdge m;
        if (g.type == Geo::Line) m = BRepBuilderAPI_MakeEdge(P(g.at(Start)), P(g.at(End)));
        else if (g.type == Geo::Spline) {
            SplineCurve c(g); if (!c.ok()) fail("The spline is not correct");
            auto D = [&](V2 d) { return gp_Vec(ax.XDirection().XYZ() * d.x + ax.YDirection().XYZ() * d.y); };
            if (g.pts.size() == 2 && std::hypot(c.m[0].x - c.m[1].x, c.m[0].y - c.m[1].y) < 1e-12) m = BRepBuilderAPI_MakeEdge(P(g.pts[0]), P(g.pts[1]));
            else {
                bool closed = std::hypot(g.pts.front().x - g.pts.back().x, g.pts.front().y - g.pts.back().y) < 1e-5;
                int n = (int)g.pts.size();
                Handle(TColgp_HArray1OfPnt) h = new TColgp_HArray1OfPnt(1, n);
                for (int i = 0; i < n; ++i) h->SetValue(i + 1, closed && i == n - 1 ? P(g.pts[0]) : P(g.pts[i]));
                Handle(TColStd_HArray1OfReal) t = new TColStd_HArray1OfReal(1, n); for (int i = 0; i < n; ++i) t->SetValue(i + 1, c.t[i]);
                GeomAPI_Interpolate in(h, t, false, 1e-7); in.Load(D(c.m[0]), D(c.m.back()), false); in.Perform();
                if (!in.IsDone()) fail("The spline is not correct");
                m = BRepBuilderAPI_MakeEdge(in.Curve());
            }
        } else if (g.type == Geo::Ellipse) {   // OpenCASCADE wants the long axis first.
            V2 o = g.at(Center), a = g.at(Start), b = g.at(End); if (std::hypot(b.x - o.x, b.y - o.y) > std::hypot(a.x - o.x, a.y - o.y)) std::swap(a, b);
            double r = std::hypot(a.x - o.x, a.y - o.y), q = std::hypot(b.x - o.x, b.y - o.y); if (q < 1e-7) fail("A sketch curve is not correct");
            const gp_Elips e(gp_Ax2(P(o), ax.Direction(), gp_Dir(gp_Vec(P(o), P(a)))), r, q);
            if (!g.part()) m = BRepBuilderAPI_MakeEdge(e);
            else { const double u = ElCLib::Parameter(e, P(g.pts[0])), w = ElCLib::Parameter(e, P(g.pts[1])); m = g.v[4] > 0 ? BRepBuilderAPI_MakeEdge(e, u, w) : BRepBuilderAPI_MakeEdge(e, w, u); }
        } else {
            gp_Circ c(gp_Ax2(P(g.at(Center)), ax.Direction(), ax.XDirection()), g.v[2]);
            m = g.type == Geo::Circle ? BRepBuilderAPI_MakeEdge(c) : BRepBuilderAPI_MakeEdge(c, g.v[3], g.v[4]);
        }
        if (!m.IsDone()) fail("A sketch curve is not correct");
        any = true; if (single) { single->push_back({g.id, m.Edge()}); continue; }
        V2 p = g.at(g.first()), q = g.at(g.last());
        if (g.type == Geo::Circle || (g.type == Geo::Ellipse && !g.part()) || std::hypot(p.x - q.x, p.y - q.y) < 1e-5) { wires->Append(BRepBuilderAPI_MakeWire(m.Edge()).Wire()); continue; }
        open.push_back(m.Edge()); ids.push_back(g.id); ends.push_back({p}); ends.push_back({q});
    }
    if (!any) fail("The sketch has no curves");
    // More than two curves can end at one point, for example at the common corner of two boxes. Then the constraints
    // tell which curves continue. Without this, the closed shapes are not correct.
    auto endOf = [&](Ref r) {
        for (size_t i = 0; i < ids.size(); ++i) if (ids[i] == r.geo) { const Geometry& g = *s.geo(r.geo); int n = (int)g.pts.size(); if (g.part()) return r.pos == Knot ? (int)(2 * i) : r.pos == Knot + 1 ? (int)(2 * i + 1) : -1; return r.pos == Start || r.pos == Knot ? (int)(2 * i) : r.pos == End || (n && r.pos == Knot + n - 1) ? (int)(2 * i + 1) : -1; }
        return -1;
    };
    // Two equal curves, for example of two equal boxes, must not make a closed shape together.
    auto middle = [&](int e) { BRepAdaptor_Curve c(open[(size_t)e]); return c.Value((c.FirstParameter() + c.LastParameter()) / 2); };
    auto twins = [&](int a, int b) { auto near = [&](int x, int y) { return std::hypot(ends[x].p.x - ends[y].p.x, ends[x].p.y - ends[y].p.y) < 1e-4; }; return near(a, b) && near(a ^ 1, b ^ 1) && middle(a / 2).Distance(middle(b / 2)) < 1e-4; };
    auto link = [&](int a, int b) {
        if (a < 0 || b < 0 || a / 2 == b / 2 || ends[a].pair >= 0 || ends[b].pair >= 0 || std::hypot(ends[a].p.x - ends[b].p.x, ends[a].p.y - ends[b].p.y) > 1e-4 || twins(a, b)) return;
        ends[a].pair = b; ends[b].pair = a;
    };
    for (auto& k : s.cons) if (k.type == Con::Coincident || (k.type == Con::Tangent && k.a.pos != Edge && k.b.pos != Edge)) link(endOf(k.a), endOf(k.b));
    for (size_t a = 0; a < ends.size(); ++a) for (size_t b = a + 1; b < ends.size() && ends[a].pair < 0; ++b) link((int)a, (int)b);
    std::vector<bool> done(open.size());
    for (size_t i = 0; i < open.size(); ++i) {
        if (done[i]) continue;
        Handle(TopTools_HSequenceOfShape) chain = new TopTools_HSequenceOfShape, out = new TopTools_HSequenceOfShape;
        std::vector<size_t> todo{i}; done[i] = true;
        while (!todo.empty()) { size_t e = todo.back(); todo.pop_back(); chain->Append(open[e]); for (int k : {0, 1}) if (int n = ends[2 * e + k].pair; n >= 0 && !done[n / 2]) { done[n / 2] = true; todo.push_back(n / 2); } }
        ShapeAnalysis_FreeBounds::ConnectEdgesToWires(chain, 1e-4, false, out);
        for (int k = 1; k <= out->Length(); ++k) wires->Append(out->Value(k));
    }
    return wires;
}
double area(const TopoDS_Shape& f) { GProp_GProps g; BRepGProp::SurfaceProperties(f, g); return std::fabs(g.Mass()); }
bool contains(const TopoDS_Face& f, const TopoDS_Wire& w) {
    // One point can be on the border. Three points on different edges give a safe result.
    int in = 0, out = 0;
    for (TopExp_Explorer e(w, TopAbs_EDGE); e.More() && in + out < 5; e.Next()) {
        BRepAdaptor_Curve c(TopoDS::Edge(e.Current()));
        for (double t : {0.37, 0.71}) {
            BRepClass_FaceClassifier k(f, c.Value(c.FirstParameter() + t * (c.LastParameter() - c.FirstParameter())), 1e-6);
            if (k.State() == TopAbs_IN) ++in; else if (k.State() == TopAbs_OUT) ++out;
        }
    }
    return in > out;
}
TopoDS_Shape compound(const std::vector<TopoDS_Shape>& v) {
    if (v.size() == 1) return v[0];
    TopoDS_Compound c; BRep_Builder b; b.MakeCompound(c);
    for (auto& s : v) b.Add(c, s);
    return c;
}
std::vector<TopoDS_Edge> findEdges(const TopoDS_Shape& s, const std::vector<EdgeSig>& sig) {
    TopTools_IndexedMapOfShape m; TopExp::MapShapes(s, TopAbs_EDGE, m);
    std::vector<TopoDS_Edge> out; auto now = sig; if (!findItems(s, now, false)) fail("An edge was not found. Delete this feature and select the edges again");
    for (auto& e : now) {
        TopoDS_Edge t = TopoDS::Edge(m(e.index));
        if (std::none_of(out.begin(), out.end(), [&](auto& o) { return o.IsSame(t); })) out.push_back(t);
    }
    if (out.empty()) fail("Select one edge or more");
    return out;
}
}
gp_Ax3 basePlane(const std::string& n) {
    if (n == "XZ") return gp_Ax3(gp_Pnt(0, 0, 0), gp_Dir(0, -1, 0), gp_Dir(1, 0, 0));
    if (n == "YZ") return gp_Ax3(gp_Pnt(0, 0, 0), gp_Dir(1, 0, 0), gp_Dir(0, 1, 0));
    return gp_Ax3(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1), gp_Dir(1, 0, 0));
}
namespace {
struct Loop {
    TopoDS_Wire w; TopoDS_Face f; double a; Bnd_Box box; std::vector<gp_Pnt> p; double gap = 0; int depth = 0, parent = -1;
    bool simple, near = false;   // simple: the line does not cross itself. near: it possibly touches a different loop.
    Loop(const TopoDS_Wire& wire, const TopoDS_Face& face, bool ok = false) : w(wire), f(face), a(area(face)), simple(ok) {
        for (TopExp_Explorer e(w, TopAbs_EDGE); e.More(); e.Next()) BRepLib::BuildPCurveForEdgeOnPlane(TopoDS::Edge(e.Current()), f);
        BRepBndLib::Add(w, box);
    }
    // Pairs of points on the border. gap is the largest distance between a curve and its straight pieces.
    void sample() {
        if (!p.empty()) return;
        for (TopExp_Explorer e(w, TopAbs_EDGE); e.More(); e.Next()) {
            BRepAdaptor_Curve c(TopoDS::Edge(e.Current())); const double t0 = c.FirstParameter(), t1 = c.LastParameter();
            const int n = c.GetType() == GeomAbs_Line ? 1 : c.GetType() == GeomAbs_BSplineCurve ? 8 * std::max(3, c.NbKnots()) : 32;
            gp_Pnt a = c.Value(t0);
            for (int i = 1; i <= n; ++i) {
                gp_Pnt b = c.Value(t0 + (t1 - t0) * i / n), m = c.Value(t0 + (t1 - t0) * (i - 0.5) / n);
                gap = std::max(gap, 1.5 * m.Distance(gp_Pnt((a.XYZ() + b.XYZ()) / 2))); p.push_back(a); p.push_back(b); a = b;
            }
        }
    }
};
// True if the borders of two closed shapes possibly touch. This is a fast test. It can also be true for borders that are very near.
bool nearBorder(Loop& a, Loop& b, const gp_Ax3& ax) {
    a.sample(); b.sample(); const double e = a.gap + b.gap + 1e-5;
    auto flat = [&](const gp_Pnt& p) { gp_Vec v(ax.Location(), p); return V2{v.Dot(gp_Vec(ax.XDirection())), v.Dot(gp_Vec(ax.YDirection()))}; };
    Bnd_Box box = b.box; box.Enlarge(e); std::vector<std::pair<V2, V2>> P, Q;
    for (size_t i = 0; i < a.p.size(); i += 2) { Bnd_Box k; k.Add(a.p[i]); k.Add(a.p[i + 1]); if (!box.IsOut(k)) P.push_back({flat(a.p[i]), flat(a.p[i + 1])}); }
    if (P.empty()) return false;
    for (size_t i = 0; i < b.p.size(); i += 2) Q.push_back({flat(b.p[i]), flat(b.p[i + 1])});
    auto dist = [](V2 p, V2 u, V2 w) { double x = w.x - u.x, y = w.y - u.y, L = x * x + y * y, t = L > 0 ? std::clamp(((p.x - u.x) * x + (p.y - u.y) * y) / L, 0.0, 1.0) : 0; return std::hypot(u.x + t * x - p.x, u.y + t * y - p.y); };
    auto side = [](V2 a, V2 b, V2 p) { return (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x) > 0; };
    for (auto& [p, q] : P) for (auto& [u, w] : Q) {
        if (std::min(p.x, q.x) > std::max(u.x, w.x) + e || std::max(p.x, q.x) < std::min(u.x, w.x) - e || std::min(p.y, q.y) > std::max(u.y, w.y) + e || std::max(p.y, q.y) < std::min(u.y, w.y) - e) continue;
        if (std::min({dist(p, u, w), dist(q, u, w), dist(u, p, q), dist(w, p, q)}) < e || (side(p, q, u) != side(p, q, w) && side(u, w, p) != side(u, w, q))) return true;
    }
    return false;
}
// True if a closed line of lines and arcs does not cross or touch itself. False: this is not known, and BRepCheck_Analyzer must do the test.
// This test calculates the common points of each two edges. It is much faster than BRepCheck_Analyzer.
bool isSimple(const TopoDS_Wire& w, const gp_Ax3& ax) {
    constexpr double E = 2e-5;   // A distance that is less than this is not clear.
    struct Part { bool arc; V2 a, b, c, lo, hi; double r = 0, from = 0, sweep = 0; };
    auto flat = [&](const gp_Pnt& p) { gp_Vec v(ax.Location(), p); return V2{v.Dot(gp_Vec(ax.XDirection())), v.Dot(gp_Vec(ax.YDirection()))}; };
    auto len = [](V2 a, V2 b) { return std::hypot(a.x - b.x, a.y - b.y); };
    std::vector<Part> P;
    for (TopExp_Explorer e(w, TopAbs_EDGE); e.More(); e.Next()) {
        BRepAdaptor_Curve c(TopoDS::Edge(e.Current())); const double t0 = c.FirstParameter(), t1 = c.LastParameter(); const auto type = c.GetType();
        const bool full = (type == GeomAbs_Circle || type == GeomAbs_Ellipse) && t1 - t0 > 2 * M_PI - 1e-9;
        if (full) return w.NbChildren() == 1;
        if (type != GeomAbs_Line && type != GeomAbs_Circle) return false;
        Part p{type == GeomAbs_Circle, flat(c.Value(t0)), flat(c.Value(t1)), {}, {}, {}};
        if (len(p.a, p.b) < 5 * E) return false;
        p.lo = {std::min(p.a.x, p.b.x), std::min(p.a.y, p.b.y)}; p.hi = {std::max(p.a.x, p.b.x), std::max(p.a.y, p.b.y)};
        if (p.arc) {
            const gp_Circ k = c.Circle(); p.c = flat(k.Location()); p.r = k.Radius(); p.sweep = t1 - t0;
            V2 s = k.Axis().Direction().Dot(ax.Direction()) > 0 ? p.a : p.b; p.from = std::atan2(s.y - p.c.y, s.x - p.c.x);
            p.lo = {p.c.x - p.r, p.c.y - p.r}; p.hi = {p.c.x + p.r, p.c.y + p.r};
        }
        P.push_back(p);
    }
    // Each end touches one other end.
    for (size_t i = 0; i < P.size(); ++i) for (V2 q : {P[i].a, P[i].b}) {
        int n = 0; for (size_t j = 0; j < P.size(); ++j) if (j != i) n += (len(q, P[j].a) < E) + (len(q, P[j].b) < E);
        if (n != 1) return false;
    }
    auto on = [&](const Part& p, V2 q) {   // q is on the full line or circle. Is it on the part between the ends?
        if (len(q, p.a) < E || len(q, p.b) < E) return true;
        if (!p.arc) return (q.x - p.a.x) * (p.b.x - p.a.x) + (q.y - p.a.y) * (p.b.y - p.a.y) > 0 && (q.x - p.b.x) * (p.a.x - p.b.x) + (q.y - p.b.y) * (p.a.y - p.b.y) > 0;
        double t = std::fmod(std::atan2(q.y - p.c.y, q.x - p.c.x) - p.from, 2 * M_PI); return (t < 0 ? t + 2 * M_PI : t) < p.sweep;
    };
    auto off = [&](const Part& l, V2 q) { return ((l.b.x - l.a.x) * (q.y - l.a.y) - (l.b.y - l.a.y) * (q.x - l.a.x)) / len(l.a, l.b); };
    for (size_t i = 0; i < P.size(); ++i) for (size_t j = 0; j < i; ++j) {
        const Part &p = P[i].arc ? P[j] : P[i], &q = P[i].arc ? P[i] : P[j];   // If only one is an arc, this is q.
        if (p.lo.x > q.hi.x + E || q.lo.x > p.hi.x + E || p.lo.y > q.hi.y + E || q.lo.y > p.hi.y + E) continue;
        auto joint = [&](V2 x, const Part& o) { return len(x, o.a) < E || len(x, o.b) < E; };
        if (!q.arc) {   // Two lines. All of one line, or all but the common end, is on one side of the other line.
            auto side = [&](const Part& l, const Part& o) {
                const double a = off(l, o.a), b = off(l, o.b); const bool ja = joint(o.a, l), jb = joint(o.b, l);
                return ja || jb ? !(ja && jb) && std::fabs(ja ? b : a) > E : std::min(std::fabs(a), std::fabs(b)) > E && (a > 0) == (b > 0);
            };
            if (!side(p, q) && !side(q, p)) return false;
            continue;
        }
        V2 m, d; double h2;   // The common points of the full line and the full circle, or of the two full circles: m + d * h and m - d * h
        double near;          // The distance from the position where they touch in one point
        if (!p.arc) {
            const double L = len(p.a, p.b), D = off(p, q.c); d = {(p.b.x - p.a.x) / L, (p.b.y - p.a.y) / L}; m = {q.c.x + d.y * D, q.c.y - d.x * D};
            near = std::fabs(D) - q.r; h2 = q.r * q.r - D * D;
        } else {
            const double D = len(p.c, q.c); if (D < E) { if (std::fabs(p.r - q.r) > E) continue; return false; }
            const double x = (D * D + p.r * p.r - q.r * q.r) / (2 * D); V2 n{(q.c.x - p.c.x) / D, (q.c.y - p.c.y) / D}; d = {-n.y, n.x}; m = {p.c.x + n.x * x, p.c.y + n.y * x};
            near = std::max(D - p.r - q.r, std::fabs(p.r - q.r) - D); h2 = p.r * p.r - x * x;
        }
        if (near > E) continue;
        if (near > 1e-6) return false;
        const double h = near > -1e-6 ? 0 : std::sqrt(std::max(0.0, h2));
        for (double s : {-h, h}) { V2 x{m.x + d.x * s, m.y + d.y * s}; if (on(p, x) && on(q, x) && !(joint(x, p) && joint(x, q))) return false; }
    }
    return !P.empty();
}
// Two times the area in a closed line, divided by its length. If this is almost 0, the line goes back on itself or makes a figure 8.
// For such a line, BRepTopAdaptor_FClass2d can read outside its list of points and stop the app. Thus this test must be before BRepBuilderAPI_MakeFace.
double thickness(const TopoDS_Wire& w, const gp_Ax3& ax) {
    static const double X[] = {-0.8611363115940526, -0.3399810435848563, 0.3399810435848563, 0.8611363115940526}, W[] = {0.3478548451374538, 0.6521451548625461, 0.6521451548625461, 0.3478548451374538};
    double area = 0, length = 0; gp_XYZ o; bool first = true;
    for (TopExp_Explorer e(w, TopAbs_EDGE); e.More(); e.Next()) {
        BRepAdaptor_Curve c(TopoDS::Edge(e.Current())); const int n = c.NbIntervals(GeomAbs_C2), cut = c.GetType() == GeomAbs_Line ? 1 : 4; TColStd_Array1OfReal t(1, n + 1); c.Intervals(t, GeomAbs_C2);
        if (first) { o = c.Value(t(1)).XYZ(); first = false; }
        const double k = e.Current().Orientation() == TopAbs_REVERSED ? -1 : 1;
        for (int i = 1; i <= n; ++i) for (int j = 0; j < cut; ++j) {
            const double h = (t(i + 1) - t(i)) / cut / 2, m = t(i) + h * (2 * j + 1);
            for (int g = 0; g < 4; ++g) { gp_Pnt p; gp_Vec d; c.D1(m + h * X[g], p, d); area += k * h * W[g] * ((p.XYZ() - o) ^ d.XYZ()).Dot(ax.Direction().XYZ()); length += h * W[g] * d.Magnitude(); }
        }
    }
    return length > 0 ? std::fabs(area) / length : 0;
}
TopoDS_Shape flat(const TopoDS_Shape& a, const TopoDS_Shape& b, char op) {   // A boolean operation for two flat shapes
    BRepAlgoAPI_Fuse f; BRepAlgoAPI_Common c; BRepAlgoAPI_Cut d; BRepAlgoAPI_BooleanOperation* o = op == '&' ? (BRepAlgoAPI_BooleanOperation*)&c : op == '-' ? (BRepAlgoAPI_BooleanOperation*)&d : &f;
    TopTools_ListOfShape x, y; x.Append(a); y.Append(b); o->SetArguments(x); o->SetTools(y); o->SetNonDestructive(true); o->SetFuzzyValue(1e-6); Progress g; o->Build(g.range());
    if (o->HasErrors()) fail("The closed shapes overlap. Trim them");
    return o->Shape();
}
}
TopoDS_Shape sketchFace(const Sketch& s, const gp_Ax3& ax) {
    return guard("The sketch profile", [&]() -> TopoDS_Shape {
        auto wires = connect(s, ax);
        // All faces have the same plane, and each edge keeps its 2D curve on that plane. If not, OpenCASCADE calculates that curve again for each test.
        Handle(Geom_Plane) plane = new Geom_Plane(ax);
        std::vector<Loop> loops; int open = 0;
        for (int i = 1; i <= wires->Length(); ++i) {
            TopoDS_Wire w = TopoDS::Wire(wires->Value(i));
            TopoDS_Vertex a, b; TopExp::Vertices(w, a, b);
            if (a.IsNull() || !a.IsSame(b)) { ++open; continue; }
            const bool simple = isSimple(w, ax);
            if (thickness(w, ax) < 1e-5) fail("The sketch curves cross each other or have no area between them");
            BRepBuilderAPI_MakeFace m(plane, w, true);
            if (!m.IsDone()) { ++open; continue; }
            loops.push_back({w, m.Face(), simple});
        }
        if (loops.empty()) fail("The sketch has no closed shape");
        if (open) fail("The sketch has an open end");
        // Shapes that overlap become one shape. The search starts again after each change, because the new shape can overlap a third one.
        int joins = 0;
        for (bool again = true; again;) {
            again = false; std::sort(loops.begin(), loops.end(), [](auto& a, auto& b) { return a.a > b.a; });
            for (auto& l : loops) { l.depth = 0; l.parent = -1; }
            for (size_t i = 0; i < loops.size() && !again; ++i) for (size_t j = 0; j < i; ++j) {
                Loop &a = loops[j], &b = loops[i]; if (a.box.IsOut(b.box)) continue;
                bool in;
                if (nearBorder(a, b, ax)) {
                    a.near = b.near = true;
                    for (auto* l : {&a, &b}) if (!BRepCheck_Analyzer(l->f).IsValid()) fail("The sketch curves cross each other");
                    const double c = area(flat(a.f, b.f, '&')); in = c > (1 - 1e-6) * b.a;
                    if (in && a.a - b.a < 1e-6 * a.a) { loops.erase(loops.begin() + (std::ptrdiff_t)i); again = true; break; }   // The same shape two times is one shape.
                    if (!in) {   // Shapes with a common area or a common edge become one shape. Shapes with only a common point stay.
                        TopoDS_Shape u = flat(a.f, b.f, '+'); ShapeUpgrade_UnifySameDomain k(u, true, true, false); k.Build(); u = k.Shape();
                        int faces = 0; for (TopExp_Explorer e(u, TopAbs_FACE); e.More(); e.Next()) ++faces;
                        if (faces != 1) { if (c > 1e-6 * b.a) fail("The closed shapes overlap. Trim them"); continue; }
                        if (++joins > 500) fail("The sketch has too many shapes that overlap");
                        std::vector<Loop> made;
                        for (TopExp_Explorer e(u, TopAbs_WIRE); e.More(); e.Next()) { BRepBuilderAPI_MakeFace m(plane, TopoDS::Wire(e.Current()), true); if (!m.IsDone()) fail("The closed shapes overlap. Trim them"); made.push_back({TopoDS::Wire(e.Current()), m.Face()}); }
                        loops.erase(loops.begin() + i); loops.erase(loops.begin() + j); loops.insert(loops.end(), made.begin(), made.end());
                        again = true; break;
                    }
                } else in = contains(a.f, b.w);
                if (in) { b.depth++; b.parent = (int)j; }
            }
        }
        std::vector<TopoDS_Shape> faces;
        for (size_t i = 0; i < loops.size(); ++i) {
            if (loops[i].depth % 2) continue;
            BRepBuilderAPI_MakeFace m(loops[i].f); bool clear = loops[i].simple && !loops[i].near;
            for (size_t j = i + 1; j < loops.size(); ++j) if (loops[j].depth == loops[i].depth + 1 && loops[j].parent == (int)i) {
                TopoDS_Wire h = BRepTools::OuterWire(loops[j].f);
                m.Add(TopoDS::Wire(h.Reversed())); clear = clear && loops[j].simple && !loops[j].near;
            }
            TopoDS_Face f = m.Face();
            if (clear || BRepCheck_Analyzer(f).IsValid()) { faces.push_back(f); continue; }
            // A hole possibly touches the border. Then the cut gives the correct shapes.
            if (!BRepCheck_Analyzer(loops[i].f).IsValid()) fail("The sketch curves cross each other");
            TopoDS_Shape r = loops[i].f;
            for (size_t j = i + 1; j < loops.size(); ++j) if (loops[j].depth == loops[i].depth + 1 && loops[j].parent == (int)i) {
                if (!BRepCheck_Analyzer(loops[j].f).IsValid()) fail("The sketch curves cross each other");
                r = flat(r, loops[j].f, '-');
            }
            int n = 0; for (TopExp_Explorer e(r, TopAbs_FACE); e.More(); e.Next(), ++n) faces.push_back(e.Current());
            if (!n || !BRepCheck_Analyzer(r).IsValid()) fail("The sketch curves cross each other");
        }
        return compound(faces);
    });
}
static std::vector<Area> areasWith(const Sketch& s, const gp_Ax3& ax, double fuzzy, bool& valid) {
    return guard("The sketch profile", [&] {
        std::vector<std::pair<int, TopoDS_Shape>> curves; connect(s, ax, &curves); std::vector<Area> out;
        // Divide the curves at each point where they meet. "of" tells which curves gave each part, and if the part has the opposite direction.
        BRepAlgoAPI_BuilderAlgo cut; TopTools_ListOfShape args; std::vector<std::pair<int, TopoDS_Edge>> all; TopTools_MapOfShape seen; BRep_Builder b;
        for (auto& [id, c] : curves) for (TopExp_Explorer e(c, TopAbs_EDGE); e.More(); e.Next()) {
            if (!seen.Add(e.Current())) continue;
            for (TopExp_Explorer v(e.Current(), TopAbs_VERTEX); v.More(); v.Next()) b.UpdateVertex(TopoDS::Vertex(v.Current()), 5e-5);   // Ends that are nearer than 1e-4 are one point, as in connect().
            args.Append(e.Current()); all.push_back({id, TopoDS::Edge(e.Current())});
        }
        TopTools_IndexedMapOfShape parts; std::map<int, std::set<int>> of; Handle(IntTools_Context) ctx = new IntTools_Context;
        auto part = [&](int id, const TopoDS_Edge& from, const TopoDS_Shape& to) { of[parts.Add(to.Oriented(TopAbs_FORWARD))].insert(BOPTools_AlgoTools::IsSplitToReverse(TopoDS::Edge(to.Oriented(TopAbs_FORWARD)), TopoDS::Edge(from.Oriented(TopAbs_FORWARD)), ctx) ? -id : id); };
        if (all.size() == 1) parts.Add(all[0].second.Oriented(TopAbs_FORWARD)), of[1] = {all[0].first};
        else {
            cut.SetArguments(args); cut.SetNonDestructive(true); cut.SetFuzzyValue(fuzzy); Progress g; cut.Build(g.range()); if (cut.HasErrors()) fail("The sketch curves are not correct");
            for (auto& [id, e] : all) { auto& m = cut.Modified(e); if (!m.IsEmpty()) for (auto& q : m) part(id, e, q); else if (!cut.IsDeleted(e)) part(id, e, e); }
        }
        TopoDS_Face base = BRepBuilderAPI_MakeFace(new Geom_Plane(ax), 1e-7); TopTools_ListOfShape two;
        for (int i = 1; i <= parts.Extent(); ++i) { BRepLib::BuildPCurveForEdgeOnPlane(TopoDS::Edge(parts(i)), base); two.Append(parts(i)); two.Append(parts(i).Oriented(TopAbs_REVERSED)); }
        BOPAlgo_BuilderFace build; build.SetFace(base); build.SetShapes(two); build.SetAvoidInternalShapes(true); build.Perform();   // Without this, a line with an open end goes into the area, and the solid is then not valid.
        if (build.HasErrors()) fail("The sketch curves are not correct");
        for (auto& f : build.Areas()) {
            Area a; a.face = f; a.size = area(f); if (a.size < 1e-8) continue;
            if (!BRepCheck_Analyzer(f).IsValid()) { valid = false; continue; }
            for (TopExp_Explorer e(BRepTools::OuterWire(TopoDS::Face(f)), TopAbs_EDGE); e.More(); e.Next()) if (int i = parts.FindIndex(e.Current().Oriented(TopAbs_FORWARD))) for (int id : of[i]) a.ref.edges.insert(e.Current().Orientation() == TopAbs_REVERSED ? -id : id);
            gp_Pnt p; gp_Pnt2d q; if (BOPTools_AlgoTools3D::PointInFace(TopoDS::Face(f), p, q, ctx)) continue;
            gp_Vec d(ax.Location(), p); a.ref.at = {d.Dot(gp_Vec(ax.XDirection())), d.Dot(gp_Vec(ax.YDirection()))}; BRepBndLib::Add(f, a.box); a.box.Enlarge(1e-4); out.push_back(a);
        }
        return out;
    });
}
std::vector<Area> sketchAreas(const Sketch& s, const gp_Ax3& ax) {
    // Rarely, two curves meet at a very small angle, and the search takes the incorrect one. A different tolerance can help. If not, this area is not available.
    std::vector<Area> best; for (double fuzzy : {1e-6, 1e-5, 1e-7}) { bool valid = true; auto v = areasWith(s, ax, fuzzy, valid); if (valid) return v; if (v.size() > best.size()) best = std::move(v); } return best;
}
int areaAt(const std::vector<Area>& all, const gp_Ax3& ax, V2 p) {
    gp_Pnt q(ax.Location().XYZ() + ax.XDirection().XYZ() * p.x + ax.YDirection().XYZ() * p.y);
    for (size_t i = 0; i < all.size(); ++i) if (!all[i].box.IsOut(q) && BRepClass_FaceClassifier(TopoDS::Face(all[i].face), q, 1e-6).State() == TopAbs_IN) return (int)i;
    return -1;
}
bool findAreas(const std::vector<Area>& all, const Sketch& s, const gp_Ax3& ax, std::vector<AreaRef>& refs, std::vector<int>& found) {
    found.assign(refs.size(), -1); std::vector<bool> used(all.size());
    for (size_t k = 0; k < refs.size(); ++k) {
        auto& r = refs[k]; const int in = areaAt(all, ax, r.at); double best = 0; int& hit = found[k];
        // The same curves on the same sides: this is the area. If there is more than one, the nearest one is correct.
        for (size_t i = 0; i < all.size(); ++i) if (!used[i] && all[i].ref.edges == r.edges) {
            const double d = (int)i == in ? 0 : std::hypot(all[i].ref.at.x - r.at.x, all[i].ref.at.y - r.at.y);
            if (hit < 0 || d < best) { hit = (int)i; best = d; }
        }
        // The user possibly added or removed a curve at the border, for example a round corner. All old curves that exist must be at the border now.
        if (hit < 0 && in >= 0 && !used[(size_t)in]) {
            auto& now = all[(size_t)in].ref.edges; int same = 0, gone = 0;
            for (int e : r.edges) if (now.count(e)) ++same; else if (s.geo(std::abs(e))) ++gone;
            if (!gone && 2 * same >= (int)std::max(now.size(), r.edges.size())) hit = in;
        }
        if (hit < 0) return false;
        used[(size_t)hit] = true;
    }
    for (size_t k = 0; k < refs.size(); ++k) refs[k] = all[(size_t)found[k]].ref;
    return true;
}
TopoDS_Shape sketchFace(const Sketch& s, const gp_Ax3& ax, std::vector<AreaRef>& refs) {
    auto all = sketchAreas(s, ax); std::vector<int> found;
    if (refs.empty() || !findAreas(all, s, ax, refs, found)) fail("A selected area of the sketch is not there now. Select the areas again");
    std::vector<TopoDS_Shape> f; for (int i : found) f.push_back(all[(size_t)i].face);
    if (f.size() == 1) return f[0];
    return guard("The sketch profile", [&]() -> TopoDS_Shape {
        // Areas with a common line become one shape: a line with a selected area on each side goes away. The other lines are the border.
        // UnifySameDomain with faces does the same, but some of its faces are not valid.
        TopTools_IndexedMapOfShape line; std::map<int, std::pair<int, int>> sides;
        for (auto& q : f) for (TopExp_Explorer e(q.Oriented(TopAbs_FORWARD), TopAbs_EDGE); e.More(); e.Next()) { auto& n = sides[line.Add(e.Current().Oriented(TopAbs_FORWARD))]; ++(e.Current().Orientation() == TopAbs_REVERSED ? n.second : n.first); }
        TopoDS_Face base = BRepBuilderAPI_MakeFace(new Geom_Plane(ax), 1e-7); TopTools_ListOfShape border;
        for (auto& [i, n] : sides) if (n.first != n.second) border.Append(line(i).Oriented(n.first ? TopAbs_FORWARD : TopAbs_REVERSED));
        BOPAlgo_BuilderFace build; build.SetFace(base); build.SetShapes(border); build.SetAvoidInternalShapes(true); build.Perform();
        TopoDS_Shape all = compound(f); if (build.HasErrors() || build.Areas().IsEmpty()) return all;
        double want = 0, sum = 0; for (auto& q : f) want += area(q);
        std::vector<TopoDS_Shape> one; for (auto& q : build.Areas()) { one.push_back(q); sum += area(q); }
        TopoDS_Shape r = compound(one); if (std::fabs(sum - want) > 1e-6 * (1 + want) || !BRepCheck_Analyzer(r).IsValid()) return all;
        ShapeUpgrade_UnifySameDomain u(r, true, false, false); u.Build(); return BRepCheck_Analyzer(u.Shape()).IsValid() ? u.Shape() : r;   // The parts of one line become one line again.
    });
}
TopoDS_Shape sketchCurve(const Sketch& s, int id, const gp_Ax3& ax) {
    return guard("The line", [&]() -> TopoDS_Shape {
        const Geometry* g = s.geo(id); if (!g || g->type == Geo::Point || !g->text.empty()) fail("Select a line or a curve of the sketch");
        Sketch one; one.geos = {*g}; one.geos[0].construction = false; std::vector<std::pair<int, TopoDS_Shape>> c; connect(one, ax, &c); if (c.empty()) fail("Select a line or a curve of the sketch");
        return c[0].second;
    });
}
TopoDS_Shape sketchWire(const Sketch& s, const gp_Ax3& ax) {
    return guard("The path", [&]() -> TopoDS_Shape {
        auto w = connect(s, ax);
        if (w->Length() != 1) fail("The path must be one connected line");
        return w->Value(1);
    });
}
// ---------------------------------------------------------------- Walls and ribs
// A wall from a line with a thickness. The calculation is on the plane of the sketch. "d" is a signed distance: positive is to the left of the line.
namespace {
struct Piece { Handle(Geom2d_Curve) c; double a = 0, b = 0; gp_Pnt2d at(double t) const { return c->Value(t); } gp_Vec2d dir(double t) const { gp_Pnt2d p; gp_Vec2d v; c->D1(t, p, v); if (v.Magnitude() < 1e-12) fail("A sketch curve is not correct"); return v.Normalized(); } };
constexpr const char* kWide = "The thickness is too large for this shape. Decrease it";
Piece straight(gp_Pnt2d p, gp_Pnt2d q) { return {new Geom2d_Line(p, gp_Dir2d(gp_Vec2d(p, q))), 0, p.Distance(q)}; }
std::vector<Piece> piecesOf(const TopoDS_Wire& w, const gp_Ax3& ax) {
    std::vector<Piece> out; const gp_Pln plane(ax); int edges = 0; for (TopExp_Explorer e(w, TopAbs_EDGE); e.More(); e.Next()) ++edges;
    for (BRepTools_WireExplorer e(w); e.More(); e.Next()) {
        TopLoc_Location l; double a, b; Handle(Geom_Curve) c = BRep_Tool::Curve(e.Current(), a, b); if (c.IsNull()) fail("A sketch curve is not correct");
        while (c->IsKind(STANDARD_TYPE(Geom_TrimmedCurve))) c = Handle(Geom_TrimmedCurve)::DownCast(c)->BasisCurve();
        Handle(Geom2d_Curve) k = GeomAPI::To2d(c, plane); if (k.IsNull()) fail("A sketch curve is not correct");
        if (e.Current().Orientation() == TopAbs_REVERSED) { const double x = k->ReversedParameter(b), y = k->ReversedParameter(a); k = k->Reversed(); a = x; b = y; }
        out.push_back({k, a, b});
    }
    if (out.empty() || (int)out.size() != edges) fail("The line must not have branches or cross itself");
    return out;
}
Piece shifted(const Piece& p, double d) {
    if (auto l = Handle(Geom2d_Line)::DownCast(p.c); !l.IsNull()) { const gp_Vec2d v(l->Direction()); return {new Geom2d_Line(l->Location().Translated(gp_Vec2d(-v.Y(), v.X()) * d), l->Direction()), p.a, p.b}; }
    auto bend = [&](double t) { gp_Pnt2d q; gp_Vec2d u, v; p.c->D2(t, q, u, v); const double m = u.Magnitude(); return m < 1e-12 ? 0 : u.Crossed(v) / (m * m * m); };   // Positive: the line turns to the left.
    if (auto k = Handle(Geom2d_Circle)::DownCast(p.c); !k.IsNull()) { const double r = k->Radius() * (1 - d * bend(p.a)); if (r < 1e-3) fail("The thickness is too large for an arc. Decrease it, or increase the radius"); gp_Circ2d c = k->Circ2d(); c.SetRadius(r); return {new Geom2d_Circle(c), p.a, p.b}; }
    for (int i = 0; i <= 200; ++i) if (d * bend(p.a + (p.b - p.a) * i / 200) > 0.999) fail("The thickness is too large for a curve. Decrease it");
    Handle(Geom2d_Curve) base = p.c; if (auto s = Handle(Geom2d_BSplineCurve)::DownCast(base); !s.IsNull() && s->Continuity() < GeomAbs_C1) fail("A sketch curve is not correct");
    Geom2dConvert_ApproxCurve q(new Geom2d_TrimmedCurve(new Geom2d_OffsetCurve(base, -d), p.a, p.b), 1e-5, GeomAbs_C1, 400, 9); if (!q.HasResult() || q.MaxError() > 1e-3) fail("The wall of a curve is not correct");
    return {q.Curve(), q.Curve()->FirstParameter(), q.Curve()->LastParameter()};
}
// The line at the distance d. Corners stay sharp.
std::vector<Piece> besideLine(std::vector<Piece> in, double d, bool closed) {
    if (std::fabs(d) < 1e-9) return in;
    if (closed && in.size() == 1 && std::fabs(in[0].dir(in[0].a).Angle(in[0].dir(in[0].b))) > 1e-6) { Piece a = in[0], b = a; a.b = b.a = (a.a + a.b) / 2; in = {a, b}; }
    const size_t n = in.size(); std::vector<Piece> s; for (auto& p : in) s.push_back(shifted(p, d));
    std::vector<std::vector<Piece>> after(n);   // New lines at an outer corner
    for (size_t i = 0; i + (closed ? 0 : 1) < n; ++i) {
        const size_t j = (i + 1) % n; Piece &p = s[i], &q = s[j]; const gp_Pnt2d e = p.at(p.b), f = q.at(q.a); if (e.Distance(f) < 2e-5) continue;
        const gp_Vec2d u = in[i].dir(in[i].b), w = in[j].dir(in[j].a); const double turn = std::atan2(u.Crossed(w), u.Dot(w));
        if (turn * d < 0) {   // Outer corner
            const double reach = std::fabs(d) * std::min(std::tan(std::fabs(turn) / 2), 4.0); const gp_Pnt2d x = e.Translated(u * reach), y = f.Translated(w * -reach);
            if (Handle(Geom2d_Line)::DownCast(p.c).IsNull()) after[i].push_back(straight(e, x)); else p.b += reach;
            if (x.Distance(y) > 2e-5) after[i].push_back(straight(x, y));
            if (Handle(Geom2d_Line)::DownCast(q.c).IsNull()) after[i].push_back(straight(y, f)); else q.a -= reach;
            continue;
        }
        if (p.b - p.a < 1e-7 || q.b - q.a < 1e-7) fail(kWide);
        Handle(Geom2d_TrimmedCurve) g = new Geom2d_TrimmedCurve(p.c, p.a, p.b), h = new Geom2d_TrimmedCurve(q.c, q.a, q.b); Geom2dAPI_InterCurveCurve x(g, h, 1e-7); double best = -1e300, a = 0, b = 0;
        for (int k = 1; k <= x.NbPoints(); ++k) {   // The intersection that is nearest to the corner
            double t = x.Intersector().Point(k).ParamOnFirst(), v = x.Intersector().Point(k).ParamOnSecond(); if (g->BasisCurve()->IsPeriodic()) t = ElCLib::InPeriod(t, p.a - 1e-7, p.a - 1e-7 + g->BasisCurve()->Period()); if (h->BasisCurve()->IsPeriodic()) v = ElCLib::InPeriod(v, q.a - 1e-7, q.a - 1e-7 + h->BasisCurve()->Period());
            if (t > best) { best = t; a = t; b = v; }
        }
        if (best < -1e299 || a <= p.a + 1e-7 || b >= q.b - 1e-7) fail(kWide);
        p.b = a; q.a = b;
    }
    std::vector<Piece> out; for (size_t i = 0; i < n; ++i) { out.push_back(s[i]); for (auto& k : after[i]) out.push_back(k); } return out;
}
TopoDS_Face faceOf(const std::vector<Piece>& l, const gp_Ax3& ax) {   // l is a closed line.
    const gp_Pln plane(ax); Handle(Geom_Plane) flat = new Geom_Plane(ax); BRepBuilderAPI_MakeWire w; std::vector<TopoDS_Vertex> v; BRep_Builder build; const size_t n = l.size();
    for (size_t i = 0; i < n; ++i) { const gp_Pnt2d p = l[i].at(l[i].a), q = l[(i + n - 1) % n].at(l[(i + n - 1) % n].b); v.push_back(BRepBuilderAPI_MakeVertex(ElSLib::Value((p.X() + q.X()) / 2, (p.Y() + q.Y()) / 2, plane))); if (const double gap = p.Distance(q); gap > 1e-7) build.UpdateVertex(v.back(), gap); if (p.Distance(q) > 1e-4) fail(kWide); }
    for (size_t i = 0; i < n; ++i) { BRepBuilderAPI_MakeEdge e(GeomAPI::To3d(l[i].c, plane), v[i], v[(i + 1) % n], l[i].a, l[i].b); if (!e.IsDone()) fail(kWide); w.Add(e.Edge()); if (!w.IsDone()) fail(kWide); }
    BRepBuilderAPI_MakeFace f(flat, w.Wire(), true); if (!f.IsDone()) fail(kWide);
    if (!isSimple(w.Wire(), ax) && !BRepCheck_Analyzer(f.Face()).IsValid()) fail("The wall crosses itself. Decrease the thickness or change the line");
    return f.Face();
}
bool isClosed(const TopoDS_Wire& w) { TopoDS_Vertex a, b; TopExp::Vertices(w, a, b); return !a.IsNull() && a.IsSame(b); }
}
TopoDS_Shape thinFace(const Sketch& s, const gp_Ax3& ax, double t, int side) {
    if (!(t > 1e-3)) fail("The thickness must be more than zero");
    const double left = side > 0 ? t : side < 0 ? 0 : t / 2, right = left - t;
    return guard("The wall", [&]() -> TopoDS_Shape {
        auto wires = connect(s, ax); if (wires->IsEmpty()) fail("The sketch has no lines"); TopoDS_Shape all; TopTools_ListOfShape more;
        for (int i = 1; i <= wires->Length(); ++i) {
            const TopoDS_Wire w = TopoDS::Wire(wires->Value(i)); const auto line = piecesOf(w, ax); TopoDS_Shape one;
            if (isClosed(w)) {
                const TopoDS_Face a = faceOf(besideLine(line, left, true), ax), b = faceOf(besideLine(line, right, true), ax); const bool out = area(a) > area(b);
                BRepAlgoAPI_Cut c(out ? a : b, out ? b : a); if (!c.IsDone()) fail(kWide); one = c.Shape();
                if (std::fabs(std::fabs(area(a) - area(b)) - area(one)) > 1e-4 * (1 + area(one))) fail("The wall crosses itself. Decrease the thickness or change the line");
            } else {
                auto a = besideLine(line, right, false), b = besideLine(line, left, false); std::vector<Piece> l = a; l.push_back(straight(a.back().at(a.back().b), b.back().at(b.back().b)));
                for (auto k = b.rbegin(); k != b.rend(); ++k) l.push_back({k->c->Reversed(), k->c->ReversedParameter(k->b), k->c->ReversedParameter(k->a)});
                l.push_back(straight(b.front().at(b.front().a), a.front().at(a.front().a))); one = faceOf(l, ax);
            }
            if (all.IsNull()) all = one; else more.Append(one);
        }
        if (!more.IsEmpty()) {   // One operation for all walls. One operation for each wall is much slower.
            BRepAlgoAPI_Fuse f; TopTools_ListOfShape first; first.Append(all); f.SetArguments(first); f.SetTools(more); f.SetRunParallel(true); Progress g; f.Build(g.range()); if (!f.IsDone() || f.HasErrors()) fail("The walls do not join correctly"); all = f.Shape();
        }
        if (wires->Length() > 1) { ShapeUpgrade_UnifySameDomain u(all, true, true, false); u.Build(); if (BRepCheck_Analyzer(u.Shape()).IsValid()) all = u.Shape(); }
        return all;
    });
}
std::vector<std::vector<V2>> outlines(const TopoDS_Shape& face) {
    std::vector<std::vector<V2>> out; TopTools_IndexedMapOfShape e; TopExp::MapShapes(face, TopAbs_EDGE, e);
    for (int i = 1; i <= e.Extent(); ++i) { BRepAdaptor_Curve c(TopoDS::Edge(e(i))); GCPnts_TangentialDeflection p(c, 0.15, 0.05); std::vector<V2> l; for (int k = 1; k <= p.NbPoints(); ++k) l.push_back({p.Value(k).X(), p.Value(k).Y()}); out.push_back(l); }
    return out;
}
TopoDS_Shape rib(const TopoDS_Shape& body, const Sketch& s, const gp_Ax3& ax, double t, int side, bool other) {
    if (!(t > 1e-3)) fail("The thickness must be more than zero");
    return guard("The rib", [&]() -> TopoDS_Shape {
        auto wires = connect(s, ax); if (wires->Length() != 1) fail("A rib needs one line without branches"); const TopoDS_Wire w = TopoDS::Wire(wires->Value(1)); if (isClosed(w)) fail("A rib needs a line with two free ends");
        auto line = piecesOf(w, ax); const gp_Pln plane(ax); const gp_Vec n(ax.Direction()); auto P = [&](gp_Pnt2d p) { return ElSLib::Value(p.X(), p.Y(), plane); }; auto V = [&](gp_Vec2d v) { return gp_Vec(ax.XDirection()) * v.X() + gp_Vec(ax.YDirection()) * v.Y(); };
        const double low = side > 0 ? 0 : side < 0 ? -t : -t / 2; const gp_Vec mid = n * (low + t / 2);
        std::vector<gp_Pnt2d> seen; for (auto& p : line) for (double k : {0.1, 0.3, 0.5, 0.7, 0.9}) seen.push_back(p.at(p.a + (p.b - p.a) * k));
        const gp_Pnt2d A = line.front().at(line.front().a), B = line.back().at(line.back().b); if (A.Distance(B) < 1e-3) fail("A rib needs a line with two free ends");
        Bnd_Box box; BRepBndLib::Add(body, box); box.Add(P(A)); box.Add(P(B)); const double L = 2 * std::sqrt(box.SquareExtent()) + 10 * t;
        // The line continues to the solid at its two ends.
        auto reach = [&](gp_Pnt2d p, gp_Vec2d d) {
            const gp_Pnt q = P(p).Translated(mid); BRepClass3d_SolidClassifier in(body, q, 1e-6); if (in.State() == TopAbs_IN) return 0.0;
            BRepIntCurveSurface_Inter x; double best = 1e300; for (x.Init(body, gp_Lin(q, gp_Dir(V(d))), 1e-6); x.More(); x.Next()) if (x.W() > -1e-5) best = std::min(best, x.W()); return best > L ? 0.0 : std::max(best, 0.0) + t;
        };
        if (const double e = reach(A, -line.front().dir(line.front().a)); e > 0) line.insert(line.begin(), straight(A.Translated(line.front().dir(line.front().a) * -e), A));
        if (const double e = reach(B, line.back().dir(line.back().b)); e > 0) line.push_back(straight(B, B.Translated(line.back().dir(line.back().b) * e)));
        const gp_Pnt2d a = line.front().at(line.front().a), b = line.back().at(line.back().b); const gp_Vec2d chord = gp_Vec2d(a, b).Normalized(), across(-chord.Y(), chord.X());
        std::vector<std::pair<double, TopoDS_Shape>> found; std::string why;
        for (int k : {1, -1}) try {
            const gp_Vec2d d = across * k; auto l = line; l.push_back(straight(b, b.Translated(d * L))); l.push_back(straight(b.Translated(d * L), a.Translated(d * L))); l.push_back(straight(a.Translated(d * L), a));
            gp_Trsf move; move.SetTranslation(n * low); BRepPrimAPI_MakePrism prism(faceOf(l, ax).Moved(TopLoc_Location(move)), n * t); BRepAlgoAPI_Cut cut(prism.Shape(), body); if (!cut.IsDone()) continue;
            std::vector<TopoDS_Shape> keep; bool free = false; double size = 0;
            for (TopExp_Explorer e(cut.Shape(), TopAbs_SOLID); e.More(); e.Next()) {
                BRepClass3d_SolidClassifier in(e.Current()); bool on = false; for (auto& p : seen) { if (on) break; in.Perform(P(p.Translated(d * std::min(1e-2, t / 10))).Translated(mid), 1e-6); on = in.State() == TopAbs_IN; } if (!on) continue;
                for (TopExp_Explorer v(e.Current(), TopAbs_VERTEX); v.More(); v.Next()) free |= gp_Vec(P(a), BRep_Tool::Pnt(TopoDS::Vertex(v.Current()))).Dot(V(d)) > L - 1e-3;
                keep.push_back(e.Current()); size += volume(e.Current());
            }
            if (!keep.empty() && !free) found.push_back({size, keep.size() == 1 ? keep[0] : TopoDS_Shape(compound(keep))});
        } catch (const KernelError& e) { why = e.text; }
        std::sort(found.begin(), found.end(), [](auto& x, auto& y) { return x.first < y.first; });
        if (found.empty()) fail(why.empty() ? "The rib does not stop at the solid. Change the line" : why); if (other && found.size() < 2) fail("The rib does not stop at the solid in this direction");
        return found[other ? 1 : 0].second;
    });
}
// Turns v by the smallest rotation that moves the direction a to the direction b.
static gp_Vec turned(const gp_Vec& v, const gp_Vec& a, const gp_Vec& b) {
    const gp_Vec x = a.Crossed(b); const double c = a.Dot(b); if (c < -1 + 1e-9) return v;
    return v * c + x.Crossed(v) + x * (x.Dot(v) / (1 + c));
}
std::vector<gp_Trsf> alongPath(const TopoDS_Shape& path, const gp_Dir* normal, const TopoDS_Shape& from, int n, double step, bool turn, bool reversed) {
    if (step < 0) fail("The step must not be negative");
    std::vector<gp_Trsf> out;
    guard("The path", [&]() -> TopoDS_Shape {
        struct Part { BRepAdaptor_Curve c; double from, length; bool back; };
        std::vector<Part> parts; double L = 0; const TopoDS_Wire w = TopoDS::Wire(path);
        for (BRepTools_WireExplorer e(w); e.More(); e.Next()) { BRepAdaptor_Curve c(e.Current()); double l = GCPnts_AbscissaPoint::Length(c, 1e-7); parts.push_back({c, L, l, e.Current().Orientation() == TopAbs_REVERSED}); L += l; }
        int edges = 0; for (TopExp_Explorer e(w, TopAbs_EDGE); e.More(); e.Next()) ++edges;
        if (parts.empty() || (int)parts.size() != edges || L < 1e-6) fail("The path must be one connected line");
        // The point and the direction at a distance from the start. At a corner, it is the direction after the corner.
        auto at = [&](double s) {
            size_t i = 0; while (i + 1 < parts.size() && s > parts[i + 1].from - 1e-6) ++i;
            auto& p = parts[i]; double d = std::clamp(s - p.from, 0.0, p.length), a = p.c.FirstParameter(), b = p.c.LastParameter();
            double t = d < 1e-9 ? (p.back ? b : a) : d > p.length - 1e-9 ? (p.back ? a : b) : GCPnts_AbscissaPoint(1e-7, p.c, p.back ? -d : d, p.back ? b : a).Parameter();
            gp_Pnt q; gp_Vec v; p.c.D1(t, q, v); if (p.back) v.Reverse();
            if (v.Magnitude() < 1e-9) fail("The path has no direction at one point");
            return std::pair{q, v};
        };
        Vec3 lo, hi; exactBounds(from, lo, hi); const gp_Pnt m((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, (lo.z + hi.z) / 2);   // bounds() uses the triangles of the display, and a solid does not always have them.
        const bool closed = at(0).first.Distance(at(L).first) < 1e-4;
        double start = 0; bool back = reversed;
        if (closed) {
            double low = 1e300, x0, x1;
            for (auto& p : parts) {
                Handle(Geom_Curve) c = new Geom_TrimmedCurve(Handle(Geom_Curve)::DownCast(BRep_Tool::Curve(p.c.Edge(), x0, x1)), p.c.FirstParameter(), p.c.LastParameter());
                auto take = [&](double t, double d) { if (d < low - 1e-9) { low = d; double l = GCPnts_AbscissaPoint::Length(p.c, p.c.FirstParameter(), t, 1e-7); start = p.from + (p.back ? p.length - l : l); } };
                for (double t : {p.c.FirstParameter(), p.c.LastParameter()}) take(t, p.c.Value(t).Distance(m));
                GeomAPI_ProjectPointOnCurve q(m, c); if (q.NbPoints()) take(q.LowerDistanceParameter(), q.LowerDistance());
            }
        } else { if (at(L).first.Distance(m) < at(0).first.Distance(m) - 1e-9) back = !back; start = back ? L : 0; }
        if (step == 0) step = closed ? L / n : L / (n - 1);
        else if (step * (closed ? n : n - 1) > L + 1e-6) fail("The path is too short for this count and step");
        // Without a normal: the direction to the side turns only as much as the path does.
        std::vector<std::pair<double, gp_Vec>> sides; std::vector<gp_Vec> dirs;
        if (!normal) {
            for (auto& p : parts) { const int m = p.c.GetType() == GeomAbs_Line ? 1 : 200; for (int i = 0; i <= m; ++i) {
                const double s = p.from + p.length * (i == 0 ? 1e-5 : i == m ? 1 - 1e-5 : (double)i / m); const gp_Vec t = at(s).second.Normalized();
                sides.push_back({s, sides.empty() ? gp_Vec(gp_Ax2(gp_Pnt(), gp_Dir(t)).XDirection()) : turned(sides.back().second, dirs.back(), t)}); dirs.push_back(t);
            } }
        }
        auto side = [&](double s, const gp_Vec& v) {
            size_t i = std::lower_bound(sides.begin(), sides.end(), s, [](auto& a, double b) { return a.first < b; }) - sides.begin(); if (i == sides.size() || (i && s < sides[i].first - 1e-6 && s > sides[i - 1].first)) --i;
            return gp_Dir(turned(sides[i].second, dirs[i], v.Normalized()));
        };
        auto frame = [&](int i) {
            double s = start + (back ? -step : step) * i;
            if (closed) { s = std::fmod(s, L); if (s < 0) s += L; if (s > L - 1e-6) s = 0; }
            s = std::clamp(s, 0.0, L); auto [p, v] = at(s); return gp_Ax3(p, normal ? *normal : side(s, v), gp_Dir(v));
        };
        const gp_Ax3 a = frame(0);
        for (int i = 1; i < n; ++i) { const gp_Ax3 b = frame(i); gp_Trsf t; if (turn) t.SetDisplacement(a, b); else t.SetTranslation(a.Location(), b.Location()); out.push_back(t); }
        return path;
    });
    return out;
}
TopoDS_Shape extrude(const TopoDS_Shape& f, const gp_Dir& d, double a, double b) {
    if (std::fabs(b - a) < 1e-6) fail("The length must not be zero");
    return guard("Extrude", [&] {
        gp_Trsf t; t.SetTranslation(gp_Vec(d) * a);
        BRepPrimAPI_MakePrism p(BRepBuilderAPI_Transform(f, t).Shape(), gp_Vec(d) * (b - a));
        return needSolid(p.Shape(), "Extrude");
    });
}
static gp_Ax3 axesOf(const TopoDS_Shape& f, const gp_Dir& d) {   // Axes in the plane of the profile
    const gp_Pln p = BRepAdaptor_Surface(TopoDS::Face(TopExp_Explorer(f, TopAbs_FACE).Current())).Plane(); return gp_Ax3(p.Location(), d, p.XAxis().Direction());
}
double reachOf(const TopoDS_Shape& s, const gp_Ax3& a, double side) {
    Vec3 lo, hi; exactBounds(s, lo, hi); double r = 0; const gp_Vec d = gp_Vec(a.Direction()) * side;
    for (int i = 0; i < 8; ++i) r = std::max(r, gp_Vec(a.Location(), gp_Pnt(i & 1 ? hi.x : lo.x, i & 2 ? hi.y : lo.y, i & 4 ? hi.z : lo.z)).Dot(d));
    return r > 0 ? r * (1 + 1e-6) + 0.01 : 0;
}
TopoDS_Shape extrudeTo(const TopoDS_Shape& f, const gp_Dir& d, const FaceInfo& t, double gap, double* end, double lean) {
    if (!t.planar) fail("Select a flat face");
    gp_Dir n(t.normal.x, t.normal.y, t.normal.z); gp_Pnt o(t.origin.x, t.origin.y, t.origin.z);
    double c = n.Dot(d); if (std::fabs(c) < 0.02) fail("The face must be in front of the sketch, not at its side");
    return guard("Extrude", [&] {
        GProp_GProps g; BRepGProp::SurfaceProperties(f, g); gp_Pnt m = g.CentreOfMass();
        double h = gp_Vec(m, o).Dot(gp_Vec(n)) / c;                     // Distance from the middle of the sketch to the plane
        if (std::fabs(h) < 1e-6) fail("The sketch is on the selected face");
        if (gap != 0) { const double g = h - (h * c > 0 ? gap : -gap) / c; if (g * h <= 1e-9) fail("The distance from the face is too large"); h = g; }
        if (end) *end = h;
        if (std::fabs(std::fabs(c) - 1) < 1e-9) return lean == 0 ? extrude(f, d, 0, h) : taper(f, axesOf(f, d), 0, h, lean);
        // The face is inclined. Make a solid that is too long. Then keep the part before the plane.
        double size = diagonal(f), over = size / std::fabs(c) + 1, w = 4 * (size + over);
        TopoDS_Shape tool;
        if (lean == 0) tool = extrude(f, d, 0, h + (h > 0 ? over : -over));
        else {   // Stop directly after the plane, because the sides can touch. A negative angle makes the shape larger than the sketch.
            const gp_Vec v = gp_Vec(n) - gp_Vec(d) * c; const gp_Dir u = v.Crossed(gp_Vec(d)).Magnitude() > 0 ? gp_Dir(v) : axesOf(f, d).XDirection(); double lo = 1e300, hi = -1e300;
            for (TopExp_Explorer e(f, TopAbs_EDGE); e.More(); e.Next()) { Bnd_Box b; BRepAdaptor_Curve q(TopoDS::Edge(e.Current())); for (int i = 0; i <= 32; ++i) { const double w = gp_Vec(m, q.Value(q.FirstParameter() + (q.LastParameter() - q.FirstParameter()) * i / 32)).Dot(gp_Vec(u)); lo = std::min(lo, w); hi = std::max(hi, w); } }
            const double slope = v.Magnitude() / std::fabs(c), grow = lean < 0 ? std::tan(-lean * kPi / 180) * slope : 0; if (grow >= 0.99) fail("With this angle, the sides do not stop at the face");
            const double wide = std::max(hi, -lo) * slope * 1.01 + 0.01, need = (std::fabs(h) + wide) / (1 - grow); tool = taper(f, axesOf(f, d), 0, h > 0 ? need : -need, lean); w = 4 * (size + need * (1 + std::fabs(std::tan(lean * kPi / 180))));
        }
        gp_Dir far = (c > 0) == (h > 0) ? n : n.Reversed();
        gp_Pnt hit = m.Translated(gp_Vec(d) * h);
        TopoDS_Shape slab = BRepPrimAPI_MakePrism(BRepBuilderAPI_MakeFace(gp_Pln(hit, far), -w, w, -w, w).Face(), gp_Vec(far) * w).Shape();
        return needSolid(boolean(tool, slab, '-'), "Extrude");
    });
}
TopoDS_Shape revolve(const TopoDS_Shape& f0, const gp_Ax1& ax, double deg, double back) {
    TopoDS_Shape f = f0;
    if (back != 0) {
        const double sum = std::fabs(deg) + back; if (sum > 360 + 1e-9) fail("The two angles must not be more than 360 degrees");
        if (sum < 1e-6) fail("The angle must not be zero");
        gp_Trsf r; r.SetRotation(ax, (deg < 0 ? back : -back) * kPi / 180); f = BRepBuilderAPI_Transform(f0, r).Shape(); deg = deg < 0 ? -sum : sum;
    }
    if (std::fabs(deg) < 1e-6) fail("The angle must not be zero");
    return guard("Revolve", [&] {
        // A profile on two sides of the axis makes a solid that cuts itself.
        gp_Dir n = BRepAdaptor_Surface(TopoDS::Face(TopExp_Explorer(f, TopAbs_FACE).Current())).Plane().Axis().Direction();
        gp_Vec side = gp_Vec(n).Crossed(gp_Vec(ax.Direction())); double lo = 0, hi = 0;
        for (TopExp_Explorer e(f, TopAbs_EDGE); e.More(); e.Next()) {
            BRepAdaptor_Curve c(TopoDS::Edge(e.Current()));
            for (int i = 0; i <= 8; ++i) { double k = gp_Vec(ax.Location(), c.Value(c.FirstParameter() + i / 8.0 * (c.LastParameter() - c.FirstParameter()))).Dot(side); lo = std::min(lo, k); hi = std::max(hi, k); }
        }
        if (lo < -1e-4 && hi > 1e-4) fail("The sketch must be on one side of the axis");
        bool full = std::fabs(deg) >= 360 - 1e-9;
        TopoDS_Shape r = full ? BRepPrimAPI_MakeRevol(f, ax).Shape() : BRepPrimAPI_MakeRevol(f, ax, deg * kPi / 180).Shape();
        return needSolid(r, "Revolve");
    });
}
namespace {
constexpr double kMaxTurns = 100;
// A helix that starts at the X direction of "at". Each turn is one edge, because OpenCASCADE cannot use one long edge.
TopoDS_Wire helixWire(const gp_Ax3& at, double r, double pitch, double turns) {
    Handle(Geom_CylindricalSurface) s = new Geom_CylindricalSurface(at, r); BRepBuilderAPI_MakeWire w;
    const int n = std::max(1, (int)std::ceil(turns - 1e-9)); const double L = std::hypot(2 * kPi, pitch) * turns;
    for (int i = 0; i < n; ++i) w.Add(BRepBuilderAPI_MakeEdge(new Geom2d_TrimmedCurve(new Geom2d_Line(gp_Pnt2d(0, 0), gp_Dir2d(2 * kPi, pitch)), L * i / n, L * (i + 1) / n), s).Edge());
    TopoDS_Wire q = w.Wire(); BRepLib::BuildCurves3d(q); return q;
}
TopoDS_Shape alongHelix(const TopoDS_Wire& helix, const gp_Dir& axis, const TopoDS_Wire& profile) {
    BRepOffsetAPI_MakePipeShell p(helix); p.SetMode(axis); p.Add(profile); p.Build();
    if (!p.IsDone() || !p.MakeSolid()) fail("The helix does not work with this shape");
    TopoDS_Shape s = p.Shape(); if (volume(s) < 0) s.Reverse();
    return s;
}
}
void facePull(const TopoDS_Shape& s, int face, Vec3& at, Vec3& dir) {
    TopTools_IndexedMapOfShape m; TopExp::MapShapes(s, TopAbs_FACE, m); if (face < 1 || face > m.Extent()) fail("The face does not exist");
    const TopoDS_Face f = TopoDS::Face(m(face)); BRepAdaptor_Surface a(f); double u0, u1, v0, v1; BRepTools::UVBounds(f, u0, u1, v0, v1);
    gp_Pnt p; gp_Vec du, dv; a.D1((u0 + u1) / 2, (v0 + v1) / 2, p, du, dv); gp_Vec n = du.Crossed(dv);
    if (a.GetType() == GeomAbs_Plane) { FaceInfo q = faceInfo(s, face); GProp_GProps g; BRepGProp::SurfaceProperties(f, g); p = g.CentreOfMass(); n = gp_Vec(q.normal.x, q.normal.y, q.normal.z); }
    else if (a.GetType() == GeomAbs_Cylinder) { gp_Vec z(a.Cylinder().Axis().Direction()), r(a.Cylinder().Location(), p); n = r - z * r.Dot(z); }
    else if (a.GetType() == GeomAbs_Sphere) n = gp_Vec(a.Sphere().Location(), p);
    if (n.Magnitude() < 1e-9) fail("The app cannot pull this face");
    n.Normalize(); at = {p.X(), p.Y(), p.Z()}; dir = {n.X(), n.Y(), n.Z()};
}
TopoDS_Shape helixSweep(const TopoDS_Shape& face, const gp_Ax1& ax, double pitch, double turns, bool left) {
    if (!(pitch > 1e-3)) fail("The pitch must be more than zero");
    if (!(turns > 1e-3) || turns > kMaxTurns) fail("The helix must have 100 turns or less");
    return guard("Helix", [&] {
        std::vector<TopoDS_Shape> parts; const gp_Vec z(ax.Direction());
        for (TopExp_Explorer fe(face, TopAbs_FACE); fe.More(); fe.Next()) {
            const TopoDS_Face f = TopoDS::Face(fe.Current()); GProp_GProps g; BRepGProp::SurfaceProperties(f, g);
            gp_Vec c(ax.Location(), g.CentreOfMass()), out = c - z * c.Dot(z); const double r = out.Magnitude(); if (r < 1e-4) fail("The shape must be on one side of the axis");
            double lo = 1e300, hi = -1e300;
            for (TopExp_Explorer e(f, TopAbs_EDGE); e.More(); e.Next()) {
                BRepAdaptor_Curve q(TopoDS::Edge(e.Current()));
                for (int i = 0; i <= 16; ++i) { gp_Vec v(ax.Location(), q.Value(q.FirstParameter() + i / 16.0 * (q.LastParameter() - q.FirstParameter()))); if (v.Dot(out) / r < -1e-4) fail("The shape must be on one side of the axis"); lo = std::min(lo, v.Dot(z)); hi = std::max(hi, v.Dot(z)); }
            }
            if (turns > 1 && hi - lo > pitch * (1 - 1e-6)) fail("The turns touch each other. Use a larger pitch or a smaller shape");
            const gp_Pnt at = ax.Location().Translated(z * c.Dot(z)); gp_Ax3 a(at, ax.Direction(), gp_Dir(out)); if (left) a.YReverse();
            const TopoDS_Wire path = helixWire(a, r, pitch, turns), outer = BRepTools::OuterWire(f); TopoDS_Shape s = alongHelix(path, ax.Direction(), outer);
            for (TopExp_Explorer we(f, TopAbs_WIRE); we.More(); we.Next()) if (!we.Current().IsSame(outer)) s = boolean(s, alongHelix(path, ax.Direction(), TopoDS::Wire(we.Current())), '-');
            parts.push_back(s);
        }
        return needSolid(compound(parts), "Helix");
    });
}
// shift: the sweep starts a part of a turn later, on the same helix. inside: the part of the tool that is beside the cylinder.
static TopoDS_Shape threadTool(const TopoDS_Shape& s, int face, double pitch, double length, bool left, bool other, double gap, double shift, double& inside) {
    if (!(pitch > 1e-3)) fail("The pitch must be more than zero");
    if (!(gap >= 0)) fail("The gap must be zero or more");
    TopTools_IndexedMapOfShape m; TopExp::MapShapes(s, TopAbs_FACE, m); if (face < 1 || face > m.Extent()) fail("The face does not exist");
    return guard("Thread", [&] {
        const TopoDS_Face f = TopoDS::Face(m(face)); BRepAdaptor_Surface a(f); if (a.GetType() != GeomAbs_Cylinder) fail("Select a cylinder or a round hole");
        const gp_Cylinder c = a.Cylinder(); const double r = c.Radius(); double u0, u1, v0, v1; BRepTools::UVBounds(f, u0, u1, v0, v1);
        if (u1 - u0 < 2 * kPi - 1e-3) fail("The thread needs a full cylinder or a full round hole");
        const bool outer = c.Position().Direct() == (f.Orientation() != TopAbs_REVERSED);
        // ISO 60 degrees. The top of the thread is flat: 1/8 of the pitch for an outer thread, 1/4 for an inner thread.
        const double depth = (outer ? 17.0 / 24 : 5.0 / 8) * pitch * std::sqrt(3) / 2, wide = pitch * (outer ? 7.0 / 8 : 3.0 / 4), slope = std::tan(kPi / 6);
        // With a gap, each surface of the thread moves into the material by the gap. t is the distance from the cylinder into the material. The groove is wider then, so the top of the thread can become lower than the gap.
        auto halfAt = [&](double t) { return wide / 2 + gap / std::cos(kPi / 6) - t * slope; };
        const double bottom = depth + gap, top_ = gap > 0 ? std::max(gap, (halfAt(0) - 0.47 * pitch) / slope) : 0, start = gap > 0 ? top_ - 0.04 * pitch : -0.1 * pitch;
        if (gap > 0 && bottom - top_ < 0.1 * pitch) fail("The gap is too large for this pitch");
        if (outer && bottom > 0.8 * r) fail("The pitch is too large for this cylinder");
        const gp_Vec z(c.Position().Direction()); const gp_Pnt o = c.Location(); const double run = 1.1 * pitch, all = v1 - v0;
        // An end is open if there is no material beside the cylinder beyond it. The groove continues there, for example through a chamfer.
        BRepClass3d_SolidClassifier in(s); const double side = r + (outer ? 0.05 : -0.05) * pitch;
        auto open = [&](double v, double dir) {
            for (double d : {0.05, 0.4, 0.8, 1.2, 1.55}) for (int i = 0; i < 6; ++i) { const double u = i * kPi / 3 + 0.1; in.Perform(o.Translated(z * (v + dir * d * pitch) + gp_Vec(c.Position().XDirection()) * (side * std::cos(u)) + gp_Vec(c.Position().YDirection()) * (side * std::sin(u))), 1e-6); if (in.State() == TopAbs_IN) return false; }
            return true;
        };
        const bool o0 = open(v0, -1), o1 = open(v1, 1);
        // Start at an open end. If the two ends are the same, start at the upper end.
        bool top = o0 != o1 ? o1 : (std::fabs(z.Z()) > 1e-6 ? z.Z() > 0 : std::fabs(z.Y()) > 1e-6 ? z.Y() > 0 : z.X() > 0); if (other) top = !top;
        const bool full = length <= 0 || length >= all - 1e-6; const double half = halfAt(start);
        double lo = v0, hi = v1; if (!full) (top ? lo : hi) = top ? v1 - length : v0 + length;
        const double from = lo - (o0 && (full || !top) ? run : 0), to = hi + (o1 && (full || top) ? run : 0);   // The part of the cylinder that gets a different diameter for the gap
        lo += o0 && (full || !top) ? -run : half; hi += o1 && (full || top) ? run : -half;
        if (hi - lo < 1e-3) fail("The cylinder is too short for this pitch");
        const double first = lo; if (lo < v0) lo += shift * pitch; if (hi > v1) hi -= shift * pitch / 2;
        inside = std::min(1.0, (std::min(hi, v1) - std::max(lo, v0)) / (hi - lo));
        const double turns = (hi - lo) / pitch; if (turns > kMaxTurns) fail("The thread must have 100 turns or less. Use a larger pitch or a shorter length");
        const double in_ = outer ? -1 : 1, r0 = r + in_ * start, r1 = r + in_ * bottom, h0 = halfAt(start), h1 = halfAt(bottom);
        gp_Ax3 at(o.Translated(z * lo), gp_Dir(z), c.Position().XDirection()); at.Rotate(gp_Ax1(o, gp_Dir(z)), (left ? -2 : 2) * kPi * (lo - first) / pitch); if (left) at.YReverse();
        auto P = [&](double x, double y) { return at.Location().Translated(gp_Vec(at.XDirection()) * x + z * y); };
        BRepBuilderAPI_MakePolygon w; for (auto& q : {P(r0, -h0), P(r1, -h1), P(r1, h1), P(r0, h0)}) w.Add(q); w.Close();
        const TopoDS_Shape groove = alongHelix(helixWire(at, r, pitch, turns), gp_Dir(z), w.Wire()); if (!(gap > 0)) return groove;
        const gp_Ax2 base(o.Translated(z * from), gp_Dir(z), c.Position().XDirection()); auto rod = [&](double q) { return BRepPrimAPI_MakeCylinder(base, q, to - from).Shape(); };
        const double a0 = r - in_ * 0.05 * pitch, a1 = r + in_ * top_; return boolean(boolean(rod(std::max(a0, a1)), rod(std::min(a0, a1)), '-'), groove, '+');
    });
}
// Rarely, OpenCASCADE gives no error and the cut does nothing. Then a different start on the same helix usually works.
TopoDS_Shape cutThread(const TopoDS_Shape& s, int face, double pitch, double length, bool left, bool other, double gap, TopoDS_Shape* tool) {
    const double before = volume(s); double best = 0; TopoDS_Shape out; std::string error;
    for (double shift : {0.0, 0.17, 0.31, 0.43, 0.07, 0.53}) {
        double inside = 1; const TopoDS_Shape t = threadTool(s, face, pitch, length, left, other, gap, shift, inside);
        try {
            const TopoDS_Shape r = boolean(s, t, '-'); const double v = before - volume(r), all = volume(t) * inside;
            const bool same = best > 1e-6 && std::fabs(v - best) < 1e-5 * best;   // Two starts give the same result. Thus it is correct, and the cylinder has only a small part of its surface, for example because of a texture.
            if (v > best && v < 1.1 * all + 1e-6) { best = v; out = r; if (tool) *tool = t; }
            if (best > 0.4 * all || same) break;
        } catch (const KernelError& e) { if (auto* q = stopNow(); q && q->ask()) throw; error = e.text; }
    }
    if (best < 1e-6) fail(error.empty() ? "The thread did not work. Change the pitch or a size by a small quantity" : error);
    return out;
}
// OpenCASCADE gives no error if the inner side of a curve is tighter than the profile. The solid then folds into itself.
// The path is flat. T is its direction, and M is the direction to its side in the plane of the path.
static bool foldsAlong(const TopoDS_Face& face, const TopoDS_Wire& path) {
    struct Part { gp_Vec in, out; double length = 0; std::vector<std::array<gp_Vec, 3>> at; };   // At each sample: the point, the direction and the curvature vector
    std::vector<Part> parts; gp_Vec N(0, 0, 0);
    auto normal = [&](const gp_Vec& a, const gp_Vec& b) { gp_Vec n = a.Crossed(b); if (N.Magnitude() < 0.5 && n.Magnitude() > 1e-6 * b.Magnitude() && n.Magnitude() > 1e-12) N = n.Normalized(); };
    for (BRepTools_WireExplorer e(path); e.More(); e.Next()) {
        BRepAdaptor_Curve c(e.Current()); const bool line = c.GetType() == GeomAbs_Line, back = e.Current().Orientation() == TopAbs_REVERSED;
        const int n = line ? 1 : 100; const double u0 = c.FirstParameter(), u1 = c.LastParameter(); Part q;
        for (int i = 0; i <= n; ++i) {
            gp_Pnt p; gp_Vec d, k; c.D2(back ? u1 + (u0 - u1) * i / n : u0 + (u1 - u0) * i / n, p, d, k);
            const double v = d.Magnitude(); if (v < 1e-9) continue;
            const gp_Vec T = d / v; k = line ? gp_Vec(0, 0, 0) : (k - T * k.Dot(T)) / (v * v); normal(T, k); q.at.push_back({gp_Vec(p.XYZ()), back ? -T : T, k});
        }
        if (q.at.empty()) return false;
        q.in = q.at.front()[1]; q.out = q.at.back()[1]; if (line) q.length = (q.at.back()[0] - q.at.front()[0]).Magnitude();
        if (!parts.empty()) normal(parts.back().out, q.in);
        parts.push_back(q);
    }
    if (parts.empty() || N.Magnitude() < 0.5) return false;   // A straight path
    // The profile keeps its position relative to the nearest point of the path.
    gp_Vec P; bool found = false; auto nearTo = [&](const TopoDS_Shape& q) { BRepExtrema_DistShapeShape near(q, path); found = near.IsDone() && near.NbSolution(); if (found) P = gp_Vec(near.PointOnShape2(1).XYZ()); };
    try { nearTo(face); } catch (const Standard_Failure&) {   // For example, a side of the shape is parallel to the axis of an arc, and touches the arc.
        GProp_GProps g; BRepGProp::SurfaceProperties(face, g); nearTo(BRepBuilderAPI_MakeVertex(g.CentreOfMass()));
    }
    if (!found) return false; gp_Vec T = parts[0].in; double low = 1e300;
    for (auto& q : parts) for (size_t i = 0; i < q.at.size(); ++i) {
        double d = (q.at[i][0] - P).Magnitude();
        if (q.length && i + 1 < q.at.size()) d = std::fabs((P - q.at[i][0]).Dot(q.in) - std::clamp((P - q.at[i][0]).Dot(q.in), 0.0, q.length)) + (P - q.at[i][0]).Crossed(q.in).Magnitude();
        if (d < low - 1e-9) { low = d; T = q.at[i][1]; }
    }
    const gp_Vec M = N.Crossed(T); gp_Vec n(BRepAdaptor_Surface(face).Plane().Axis().Direction()); if (n.Dot(T) < 0) n.Reverse();
    if (n.Dot(T) < 0.01) return false;   // The profile is almost parallel to the path.
    std::vector<std::array<double, 2>> shape;   // The position of each profile point along T and along M
    for (TopExp_Explorer e(BRepTools::OuterWire(face), TopAbs_EDGE); e.More(); e.Next()) {
        BRepAdaptor_Curve c(TopoDS::Edge(e.Current())); const int m = c.GetType() == GeomAbs_Line ? 1 : 48;
        for (int i = 0; i <= m; ++i) { gp_Vec v = gp_Vec(c.Value(c.FirstParameter() + (c.LastParameter() - c.FirstParameter()) * i / m).XYZ()) - P; shape.push_back({v.Dot(T), v.Dot(M)}); }
    }
    auto miter = [&](const gp_Vec& a, const gp_Vec& b) { return std::tan(std::atan2(a.Crossed(b).Dot(N), a.Dot(b)) / 2); };   // The change of the length at a corner, for a distance of 1
    const bool closed = (parts.front().at.front()[0] - parts.back().at.back()[0]).Magnitude() < 1e-4;
    for (size_t i = 0; i < parts.size(); ++i) {
        auto& q = parts[i];
        for (auto& a : q.at) { const double k = a[2].Dot(N.Crossed(a[1])); for (auto& [t, m] : shape) if ((1 - k * m) * n.Dot(T) + t * k * n.Dot(M) < -1e-6) return true; }
        if (!q.length) continue;
        double cut = 0; if (i || closed) cut += miter(parts[i ? i - 1 : parts.size() - 1].out, q.in);
        if (i + 1 < parts.size() || closed) cut += miter(q.out, parts[(i + 1) % parts.size()].in);
        for (auto& [t, m] : shape) if (q.length - m * cut < -1e-6) return true;
    }
    return false;
}
// The curves of a path in their sequence. Each curve goes in the direction of the path.
static std::vector<Handle(Geom_Curve)> curvesOf(const TopoDS_Wire& w) {
    std::vector<Handle(Geom_Curve)> out;
    for (BRepTools_WireExplorer e(w); e.More(); e.Next()) {
        double a, b; Handle(Geom_Curve) c = BRep_Tool::Curve(e.Current(), a, b); if (c.IsNull()) continue;
        c = new Geom_TrimmedCurve(c, a, b); if (e.Current().Orientation() == TopAbs_REVERSED) c = c->Reversed(); out.push_back(c);
    }
    return out;
}
static TopoDS_Wire wireOf(const std::vector<Handle(Geom_Curve)>& l) {
    auto first = [](auto& c) { return c->Value(c->FirstParameter()); }; auto last = [](auto& c) { return c->Value(c->LastParameter()); };
    std::vector<TopoDS_Vertex> v; for (auto& c : l) v.push_back(BRepBuilderAPI_MakeVertex(first(c)));
    TopoDS_Vertex end = last(l.back()).Distance(first(l.front())) < 1e-4 ? v[0] : TopoDS_Vertex(BRepBuilderAPI_MakeVertex(last(l.back())));
    BRep_Builder b; TopoDS_Wire w; b.MakeWire(w);
    for (size_t i = 0; i < l.size(); ++i) {
        const TopoDS_Vertex& to = i + 1 < l.size() ? v[i + 1] : end; b.UpdateVertex(to, std::max(1e-7, 1.01 * BRep_Tool::Pnt(to).Distance(last(l[i]))));
        BRepBuilderAPI_MakeEdge e(l[i], v[i], to, l[i]->FirstParameter(), l[i]->LastParameter()); if (!e.IsDone()) fail("The path is not correct"); b.Add(w, e.Edge());
    }
    w.Closed(end.IsSame(v[0])); return w;
}
TopoDS_Shape edgePath(const TopoDS_Shape& solid, const std::vector<int>& edges) {
    return guard("The path", [&]() -> TopoDS_Shape {
        TopTools_IndexedMapOfShape m; TopExp::MapShapes(solid, TopAbs_EDGE, m); std::vector<Handle(Geom_Curve)> rest, l;
        for (int i : std::set<int>(edges.begin(), edges.end())) {
            if (i < 1 || i > m.Extent()) fail("The edge does not exist"); double a, b; Handle(Geom_Curve) c = BRep_Tool::Curve(TopoDS::Edge(m(i)), a, b);
            if (c.IsNull()) fail("This edge cannot be a path"); rest.push_back(new Geom_TrimmedCurve(c, a, b));
        }
        if (rest.empty()) fail("Select one edge or more");
        auto first = [](auto& c) { return c->Value(c->FirstParameter()); }; auto last = [](auto& c) { return c->Value(c->LastParameter()); };
        std::vector<gp_Pnt> ends; for (auto& c : rest) for (auto& p : {first(c), last(c)}) ends.push_back(p);
        for (auto& p : ends) if (std::count_if(ends.begin(), ends.end(), [&](auto& q) { return q.Distance(p) < 1e-4; }) > 2) fail("The path must be one line without branches");
        l.push_back(rest[0]); rest.erase(rest.begin());
        for (bool more = true; more && !rest.empty();) {
            more = false;
            for (size_t i = 0; i < rest.size() && !more; ++i) for (bool back : {false, true}) {
                Handle(Geom_Curve) c = back ? rest[i]->Reversed() : rest[i];
                if (first(c).Distance(last(l.back())) < 1e-4) l.push_back(c); else if (last(c).Distance(first(l.front())) < 1e-4) l.insert(l.begin(), c); else continue;
                rest.erase(rest.begin() + (long)i); more = true; break;
            }
        }
        if (!rest.empty()) fail("The path must be one connected line");
        return wireOf(l);
    });
}
// The movement of the shape along a path: a position and three directions at each sample. A new part starts at each corner.
struct Rail {
    struct Sample { gp_Vec p, t, x, y, z; double size, k; };   // t: the direction of the path. z: the direction that is normal to the shape, if the shape was normal to the path. k: 0 to 1 along the path.
    std::vector<std::vector<Sample>> parts; double length = 0; bool closed = false, smooth = true;
};
constexpr const char* kUp = "The path must not go up or down vertically for this direction of the shape";
static Rail railOf(const std::vector<Handle(Geom_Curve)>& l, const SweepStyle& style) {
    Rail r; std::vector<double> at; double L = 0;
    for (auto& c : l) {
        GeomAdaptor_Curve g(c); const double u0 = c->FirstParameter(), u1 = c->LastParameter(), len = GCPnts_AbscissaPoint::Length(g, 1e-7); const int n = g.GetType() == GeomAbs_Line && style.plain() ? 1 : 100;
        std::vector<Rail::Sample> v; for (int i = 0; i <= n; ++i) { gp_Pnt p; gp_Vec d; c->D1(u0 + (u1 - u0) * i / n, p, d); if (d.Magnitude() < 1e-9) continue; Rail::Sample s{gp_Vec(p.XYZ()), d.Normalized(), {}, {}, {}, (L + len * i / n), 0}; v.push_back(s); }
        if (v.empty()) fail("The path has no direction at one point");
        if (!r.parts.empty() && r.parts.back().back().t.Angle(v.front().t) > 1e-3) r.smooth = false; r.parts.push_back(v); L += len;
    }
    r.length = L; auto &a = r.parts.front().front(), &b = r.parts.back().back(); r.closed = (a.p - b.p).Magnitude() < 1e-4; if (r.closed && a.t.Angle(b.t) > 1e-3) r.smooth = false;
    const gp_Ax2 first(gp_Pnt(), gp_Dir(a.t)); gp_Vec x(first.XDirection()), t = a.t; const gp_Vec up(0, 0, 1);
    for (auto& v : r.parts) for (auto& s : v) {
        x = turned(x, t, s.t); t = s.t; const double k = s.k = s.size / L; s.size = 1 + (style.scale - 1) * k;
        if (style.turn == SweepStyle::Fixed) { s.z = a.t; s.x = gp_Vec(first.XDirection()); }
        else if (style.turn == SweepStyle::Upright) { s.x = up.Crossed(s.t); if (s.x.Magnitude() < 0.02) fail(kUp); s.x.Normalize(); s.z = s.x.Crossed(up); if (&s != &v.front() && s.z.Dot((&s)[-1].z) < 0) fail(kUp); }
        else { s.z = s.t; s.x = x.Rotated(gp_Ax1(gp_Pnt(), gp_Dir(s.t)), style.twist * M_PI / 180 * k); }
        s.y = s.z.Crossed(s.x);
    }
    if (r.closed && r.smooth && style.turn == SweepStyle::Path && r.parts.front().front().z.Magnitude() > 0.5) {   // On a path that is not flat, the side has a different direction after one turn. Divide this angle along the path.
        const gp_Vec x1 = turned(r.parts.back().back().x.Rotated(gp_Ax1(gp_Pnt(), gp_Dir(t)), -style.twist * M_PI / 180), t, a.t); const double rest = std::atan2(x1.Crossed(a.x).Dot(a.t), x1.Dot(a.x));
        for (auto& v : r.parts) for (auto& s : v) { s.x = s.x.Rotated(gp_Ax1(gp_Pnt(), gp_Dir(s.t)), rest * s.k); s.y = s.z.Crossed(s.x); }
    }
    return r;
}
// The sample that is nearest to the middle of a shape
static const Rail::Sample& nearest(const Rail& r, const TopoDS_Shape& shape) {
    GProp_GProps g; BRepGProp::LinearProperties(shape, g); const gp_Vec mid(g.CentreOfMass().XYZ());
    const Rail::Sample* n = nullptr; for (auto& v : r.parts) for (auto& s : v) if (!n || (s.p - mid).Magnitude() < (n->p - mid).Magnitude() - 1e-9) n = &s;
    return *n;
}
// The same check as foldsAlong, for each path and each movement. The shape must always move to its front side.
static bool foldsOn(const TopoDS_Face& face, const Rail& r) {
    std::vector<gp_Vec> shape; for (TopExp_Explorer e(BRepTools::OuterWire(face), TopAbs_EDGE); e.More(); e.Next()) {
        BRepAdaptor_Curve c(TopoDS::Edge(e.Current())); const int m = c.GetType() == GeomAbs_Line ? 1 : 24; for (int i = 0; i <= m; ++i) shape.push_back(gp_Vec(c.Value(c.FirstParameter() + (c.LastParameter() - c.FirstParameter()) * i / m).XYZ()));
    }
    const Rail::Sample* near = &nearest(r, BRepTools::OuterWire(face));
    auto local = [&](const gp_Vec& v) { return gp_Vec(v.Dot(near->x), v.Dot(near->y), v.Dot(near->z)); }; auto world = [](const Rail::Sample& s, const gp_Vec& v) { return s.x * v.X() + s.y * v.Y() + s.z * v.Z(); };
    gp_Vec n = local(gp_Vec(BRepAdaptor_Surface(face).Plane().Axis().Direction())); if (world(*near, n).Dot(near->t) < 0) n.Reverse(); for (auto& q : shape) q = local(q - near->p) / near->size;
    for (size_t i = 0; i < r.parts.size(); ++i) {
        auto& v = r.parts[i];
        for (size_t k = 0; k + 1 < v.size(); ++k) { auto &a = v[k], &b = v[k + 1]; const gp_Vec m = world(a, n) + world(b, n); for (auto& q : shape) if ((b.p + world(b, q) * b.size - a.p - world(a, q) * a.size).Dot(m) < 1e-9 * (b.p - a.p).Magnitude()) return true; }
        // At a corner, the shape stops at the plane in the middle of the two directions.
        const auto *before = i ? &r.parts[i - 1].back() : r.closed ? &r.parts.back().back() : nullptr, *after = i + 1 < r.parts.size() ? &r.parts[i + 1].front() : r.closed ? &r.parts.front().front() : nullptr;
        auto cut = [&](const Rail::Sample& s, const gp_Vec& other, const gp_Vec& q) { const gp_Vec m = s.t + other; const double c = s.t.Dot(m); return c < 1e-6 ? 0.0 : -world(s, q).Dot(m) * s.size / c; };
        double len = 0; for (size_t k = 0; k + 1 < v.size(); ++k) len += (v[k + 1].p - v[k].p).Magnitude();
        for (auto& q : shape) if (len + (after ? cut(v.back(), after->t, q) : 0) - (before ? cut(v.front(), before->t, q) : 0) < 1e-9) return true;
    }
    return false;
}
// OpenCASCADE turns the shape to a second line. This line turns around the path.
static TopoDS_Wire twistLine(const Rail& r, double radius, size_t from, size_t to) {
    std::vector<gp_Pnt> q; const double step = std::max(1.0, r.length) * 1e-6;
    for (size_t i = from; i < to; ++i) for (auto& s : r.parts[i]) { const gp_Pnt p((s.p + s.x * radius).XYZ()); if (q.empty() || q.back().Distance(p) > step) q.push_back(p); }
    Handle(TColgp_HArray1OfPnt) h = new TColgp_HArray1OfPnt(1, (int)q.size()); for (size_t i = 0; i < q.size(); ++i) h->SetValue((int)i + 1, q[i]);
    GeomAPI_Interpolate c(h, false, 1e-7); c.Perform(); if (!c.IsDone()) fail("The twist did not work"); return BRepBuilderAPI_MakeWire(BRepBuilderAPI_MakeEdge(c.Curve())).Wire();
}
TopoDS_Shape sweep(const TopoDS_Shape& face, const TopoDS_Shape& path, const SweepStyle& style) {
    return guard("Sweep", [&]() -> TopoDS_Shape {
        std::vector<TopoDS_Shape> parts; std::vector<Handle(Geom_Curve)> line = curvesOf(TopoDS::Wire(path)); if (line.empty()) fail("The path must be one connected line");
        auto flat = [&] { return BRepBuilderAPI_FindPlane(path, 1e-5).Found() || line.size() == 1; };   // One straight line has no plane.
        const bool plain = style.plain() && flat(); Rail rail; TopoDS_Wire way = TopoDS::Wire(path);
        if (!plain) {
            rail = railOf(line, style);
            if (rail.closed && style.scale != 1) fail("A closed path cannot have a different size at its end");
            if (rail.closed && std::fabs(std::remainder(style.twist, 360)) > 1e-6) fail("The twist of a closed path must be a full turn, for example 360");
            if (rail.closed && style.turn == SweepStyle::Fixed) fail("On a closed path, the shape must turn with the path");
            if (style.twist != 0 && !rail.smooth) fail("A path with a corner cannot have a twist. Make the corner round");
            if (style.scale != 1 && !rail.smooth && style.turn != SweepStyle::Fixed) fail("A path with a corner cannot have a different size at its end. Make the corner round");
            if (!rail.closed) {   // The start is near the shape.
                const TopoDS_Shape a = BRepBuilderAPI_MakeVertex(gp_Pnt(rail.parts.front().front().p.XYZ())), b = BRepBuilderAPI_MakeVertex(gp_Pnt(rail.parts.back().back().p.XYZ()));
                if (BRepExtrema_DistShapeShape(face, b).Value() < BRepExtrema_DistShapeShape(face, a).Value() - 1e-6) { std::reverse(line.begin(), line.end()); for (auto& c : line) c = c->Reversed(); rail = railOf(line, style); }
            }
            if (rail.closed && rail.smooth) {   // The path starts at the shape. Thus the shape has its correct position on each half. See "loop".
                GProp_GProps g; BRepGProp::SurfaceProperties(face, g); const gp_Pnt mid = g.CentreOfMass(); size_t at = 0; double low = 1e300, u = 0;
                for (size_t i = 0; i < line.size(); ++i) {
                    auto take = [&](double t) { if (const double d = line[i]->Value(t).Distance(mid); d < low - 1e-9) { low = d; at = i; u = t; } };
                    take(line[i]->FirstParameter()); GeomAPI_ProjectPointOnCurve q(mid, line[i]); if (q.NbPoints()) take(q.LowerDistanceParameter());
                }
                const Handle(Geom_Curve) c = line[at]; const double a = c->FirstParameter(), b = c->LastParameter(); const gp_Pnt p = c->Value(u);
                std::rotate(line.begin(), line.begin() + (long)at, line.end());
                if (p.Distance(c->Value(a)) > 1e-3 && p.Distance(c->Value(b)) > 1e-3) { line[0] = new Geom_TrimmedCurve(c, u, b); line.push_back(new Geom_TrimmedCurve(c, a, u)); }
                else if (p.Distance(c->Value(a)) > 1e-3) std::rotate(line.begin(), line.begin() + 1, line.end());
                else if (line.size() == 1) line = {new Geom_TrimmedCurve(c, a, (a + b) / 2), new Geom_TrimmedCurve(c, (a + b) / 2, b)};
                rail = railOf(line, style);
            }
            way = wireOf(line);
        }
        // OpenCASCADE cannot close such a path. Thus the two halves are separate, and a fuse connects them.
        const bool loop = !plain && rail.closed && rail.smooth && style.turn == SweepStyle::Path && (style.twist != 0 || !flat());
        const char* const bad = style.turn == SweepStyle::Upright && !rail.smooth ? "Sweep did not work. Make the corners of the path round" : !plain && rail.closed && !rail.smooth ? "The shape does not meet itself on this closed path. Use only a part of the path" : "Sweep did not work. Use a smaller profile or a smoother path";
        for (TopExp_Explorer fe(face, TopAbs_FACE); fe.More(); fe.Next()) {
            TopoDS_Face f = TopoDS::Face(fe.Current());
            if (plain ? foldsAlong(f, way) : foldsOn(f, rail)) fail(style.turn == SweepStyle::Fixed ? "The path moves to the side of the shape. Let the shape turn with the path" : "The path turns too tightly for this shape. Use a larger radius or a smaller shape");
            TopoDS_Wire outer = BRepTools::OuterWire(f);
            auto piece = [&](const TopoDS_Wire& w, const TopoDS_Wire& way, size_t from, size_t to) {
                BRepOffsetAPI_MakePipeShell p(way);
                if (style.twist != 0 || loop) p.SetMode(twistLine(rail, std::min(1.0, rail.length / 20), from, to), false, BRepFill_NoContact);
                else if (style.turn == SweepStyle::Fixed) p.SetMode(gp_Ax2(gp_Pnt(), gp_Dir(0, 0, 1)));
                else if (style.turn == SweepStyle::Upright) p.SetMode(gp_Dir(0, 0, 1));
                else p.SetMode(false);
                p.SetTransitionMode(BRepBuilderAPI_RightCorner);
                if (style.scale != 1) { Handle(Law_Linear) law = new Law_Linear(); law->Set(0, 1, 1, style.scale); p.SetLaw(w, law); } else p.Add(w);
                p.Build();
                if (!p.IsDone() || !p.MakeSolid()) fail(bad);
                TopoDS_Shape s = p.Shape();
                if (volume(s) < 0) s.Reverse();
                if (!BRepCheck_Analyzer(s).IsValid()) fail(bad);   // For example, a shell with an opening
                return s;
            };
            auto pipe = [&](const TopoDS_Wire& w) {
                if (!loop) return piece(w, way, 0, rail.parts.size());
                const size_t half = line.size() / 2; std::vector<TopoDS_Shape> s;
                for (auto [from, to] : {std::pair{size_t(0), half}, std::pair{half, line.size()}}) {
                    const Rail::Sample &a = rail.parts[0].front(), &b = rail.parts[from].front(); gp_Trsf t; t.SetDisplacement(gp_Ax3(gp_Pnt(a.p.XYZ()), gp_Dir(a.z), gp_Dir(a.x)), gp_Ax3(gp_Pnt(b.p.XYZ()), gp_Dir(b.z), gp_Dir(b.x)));
                    s.push_back(piece(TopoDS::Wire(BRepBuilderAPI_Transform(w, t, true).Shape()), wireOf({line.begin() + (long)from, line.begin() + (long)to}), from, to));
                }
                return boolean(s[0], s[1], '+');
            };
            TopoDS_Shape s = pipe(outer);
            for (TopExp_Explorer we(f, TopAbs_WIRE); we.More(); we.Next())
                if (!we.Current().IsSame(outer)) s = boolean(s, pipe(TopoDS::Wire(we.Current())), '-');
            parts.push_back(s);
        }
        return needSolid(compound(parts), "Sweep");
    });
}
TopoDS_Shape loft(const std::vector<Section>& all, bool smooth, bool closed) {
    auto centre = [](const TopoDS_Shape& f) { GProp_GProps g; BRepGProp::SurfaceProperties(f, g); return g.CentreOfMass(); };
    // Gives each item of the next sketch the nearest item of the sketch before it.
    auto pairs = [](const std::vector<gp_Pnt>& p, const std::vector<gp_Pnt>& q) {
        std::vector<int> to(p.size(), -1); std::vector<bool> used(q.size());
        for (size_t n = 0; n < p.size(); ++n) {
            double low = 1e300; size_t x = 0, y = 0;
            for (size_t i = 0; i < p.size(); ++i) if (to[i] < 0) for (size_t j = 0; j < q.size(); ++j) if (!used[j]) if (double d = p[i].Distance(q[j]); d < low) { low = d; x = i; y = j; }
            to[x] = (int)y; used[y] = true;
        }
        return to;
    };
    const size_t n = all.size(); if (n < 2) fail("A loft needs two sketches or more"); if (closed && n < 3) fail("A closed loft needs three sketches or more");
    for (size_t i = 0; i < n; ++i) if (all[i].face.IsNull() && (closed || (i && i + 1 < n))) fail(all[i].name + " has only one point. " + (closed ? "A closed loft cannot end at a point" : "Only the first or the last sketch of a loft can have only one point"));
    if (n == 2 && all[0].face.IsNull() && all[1].face.IsNull()) fail("A loft needs a sketch with a closed shape");
    return guard("Loft", [&] {
        auto one = [&](const std::vector<TopoDS_Wire>& w) {   // An empty wire is a point.
            std::vector<gp_Pnt> at; for (auto& q : all) at.push_back(q.at);
            TopoDS_Shape s = throughWires(w, at, smooth, closed); if (volume(s) < 0) s.Reverse();
            s = needSolid(s, "Loft"); if (n == 2) return s;
            if (!BRepCheck_Analyzer(s).IsValid() || volume(s) <= 0 || crossesItself(s)) fail("The loft does not work with these sketches. Examine their sequence");
            return s;
        };
        struct Part { TopoDS_Wire outer; std::vector<TopoDS_Wire> holes; std::vector<gp_Pnt> at; };
        std::vector<std::vector<Part>> P(n); std::vector<std::vector<gp_Pnt>> c(n); size_t base = n;   // base: the first sketch that is not a point
        for (size_t k = 0; k < n; ++k) {
            if (all[k].face.IsNull()) continue; if (base == n) base = k;
            for (TopExp_Explorer e(all[k].face, TopAbs_FACE); e.More(); e.Next()) {
                TopoDS_Face f = TopoDS::Face(e.Current()); Part q; q.outer = BRepTools::OuterWire(f);
                c[k].push_back(centre(BRepBuilderAPI_MakeFace(BRep_Tool::Surface(f), q.outer, true).Face()));
                for (TopExp_Explorer w(f, TopAbs_WIRE); w.More(); w.Next()) if (!w.Current().IsSame(q.outer)) {
                    TopoDS_Wire h = TopoDS::Wire(w.Current()); h.Reverse(); q.holes.push_back(h); q.at.push_back(centre(BRepBuilderAPI_MakeFace(BRep_Tool::Surface(f), h, true).Face()));
                }
                P[k].push_back(q);
            }
        }
        auto number = [](size_t n, const char* word) { return std::to_string(n) + " " + word + (n == 1 ? "" : "s"); };
        for (size_t k = 0; k < n; ++k) {
            if (all[k].face.IsNull()) { if (P[base].size() != 1 || !P[base][0].holes.empty()) fail("A loft to the point of " + all[k].name + " needs one closed shape without holes in the other sketches"); continue; }
            if (P[k].size() != P[base].size()) fail(all[k].name + " has " + number(P[k].size(), "closed shape") + ", but " + all[base].name + " has " + std::to_string(P[base].size()) + ". All sketches of a loft must have the same number");
        }
        std::vector<TopoDS_Shape> parts;
        std::vector<int> at(P[base].size()); std::vector<std::vector<int>> path(at.size(), std::vector<int>(n, 0)); std::iota(at.begin(), at.end(), 0);
        for (size_t k = base; k < n && !all[k].face.IsNull(); ++k) {
            if (k > base) { const auto to = pairs(c[k - 1], c[k]); for (int& i : at) i = to[(size_t)i]; }
            for (size_t i = 0; i < at.size(); ++i) path[i][k] = at[i];
        }
        for (auto& way : path) {
            const Part& first = P[base][(size_t)way[base]]; std::vector<TopoDS_Wire> w(n); std::vector<std::vector<TopoDS_Wire>> holes(first.holes.size(), std::vector<TopoDS_Wire>(n)); std::vector<int> now(holes.size()); std::iota(now.begin(), now.end(), 0);
            for (size_t k = 0; k < n; ++k) {
                if (all[k].face.IsNull()) continue; const Part& u = P[k][(size_t)way[k]]; w[k] = u.outer;
                if (u.holes.size() != first.holes.size()) fail("A shape in " + all[k].name + " has " + number(u.holes.size(), "hole") + ", but in " + all[base].name + " it has " + std::to_string(first.holes.size()) + ". The number must be the same");
                if (k > base) { const auto to = pairs(P[k - 1][(size_t)way[k - 1]].at, u.at); for (int& i : now) i = to[(size_t)i]; }
                for (size_t h = 0; h < holes.size(); ++h) holes[h][k] = u.holes[(size_t)now[h]];
            }
            TopoDS_Shape s = one(w); for (auto& h : holes) s = boolean(s, one(h), '-'); parts.push_back(s);
        }
        TopoDS_Shape r = parts[0]; for (size_t i = 1; i < parts.size(); ++i) r = overlaps(r, parts[i]) ? boolean(r, parts[i], '+') : compound({r, parts[i]});
        return r;
    });
}
bool boxesMeet(const TopoDS_Shape& a, const TopoDS_Shape& b) {
    Vec3 l, h, m, k; bounds(a, l, h); bounds(b, m, k); const double e = 1e-4;
    return l.x < k.x + e && m.x < h.x + e && l.y < k.y + e && m.y < h.y + e && l.z < k.z + e && m.z < h.z + e;
}
bool overlaps(const TopoDS_Shape& a, const TopoDS_Shape& b) {
    if (!boxesMeet(a, b)) return false;
    if (threadsCross(a, b) == 2) return true;
    try { return volume(boolean(a, b, '&')) > 1e-7 * volume(b); } catch (const KernelError&) { return false; }
}
// For a small solid with simple faces, the start of the threads needs more time than the threads save.
static bool manyFaces(const TopoDS_Shape& a, const TopoDS_Shape& b) {
    int n = 0;
    for (auto* s : {&a, &b}) for (TopExp_Explorer f(*s, TopAbs_FACE); f.More(); f.Next())
        if (++n > 60 || BRepAdaptor_Surface(TopoDS::Face(f.Current()), false).GetType() > GeomAbs_Torus) return true;   // The types after the torus are splines and other free surfaces.
    return false;
}
// Each pair of solids that touch needs memory until the end of the full operation: 6 MB for two boxes with round edges. Thus a pattern of 100
// copies that touch needed 660 MB. This joins such solids in groups first, and frees the memory after each group. Smaller groups are slower.
static void joinNear(TopTools_ListOfShape& tools) {
    constexpr size_t kGroup = 32;
    if ((size_t)tools.Extent() > kGroup) {
        std::vector<TopoDS_Shape> v; std::vector<Bnd_Box> box; for (auto& t : tools) { v.push_back(t); box.emplace_back(); BRepBndLib::Add(t, box.back(), false); }
        TopTools_ListOfShape next; std::vector<bool> used(v.size());
        for (size_t i = 0; i < v.size(); ++i) if (!used[i]) {
            std::vector<size_t> g{i}; used[i] = true;
            for (size_t k = 0; k < g.size() && g.size() < kGroup; ++k) for (size_t j = i + 1; j < v.size() && g.size() < kGroup; ++j) if (!used[j] && !box[g[k]].IsOut(box[j])) { used[j] = true; g.push_back(j); }
            if (g.size() == 1) { next.Append(v[i]); continue; }
            BRepAlgoAPI_Fuse f; TopTools_ListOfShape x, y; x.Append(v[i]); for (size_t k = 1; k < g.size(); ++k) y.Append(v[g[k]]);
            f.SetArguments(x); f.SetTools(y); f.SetRunParallel(true); f.SetNonDestructive(true); f.SetFuzzyValue(1e-5); Progress q; f.Build(q.range()); std::vector<TopoDS_Shape> made;
            if (!f.HasErrors()) for (TopExp_Explorer e(f.Shape(), TopAbs_SOLID); e.More(); e.Next()) made.push_back(e.Current());
            if (made.empty() || made.size() >= g.size()) for (size_t k : g) next.Append(v[k]); else for (auto& m : made) next.Append(m);
        }
        tools = next;
    }
}
// Rarely, a boolean with faces at the same place leaves single faces or closed shells without a volume inside the solid. Each edge of a closed solid is two times in its faces.
static TopoDS_Shape withoutLoose(TopoDS_Shape r) {
    for (int n = 0;; ++n) {
        BRepTools_ReShape out; bool found = false;
        for (TopExp_Explorer k(r, TopAbs_SOLID); k.More(); k.Next()) {
            std::unordered_map<const TopoDS_TShape*, std::pair<int, TopoDS_Shape>> sides;   // For each edge: how many faces, and the last one
            for (TopExp_Explorer f(k.Current(), TopAbs_FACE); f.More(); f.Next()) for (TopExp_Explorer e(f.Current(), TopAbs_EDGE); e.More(); e.Next())
                if (const auto o = e.Current().Orientation(); (o == TopAbs_FORWARD || o == TopAbs_REVERSED) && !BRep_Tool::Degenerated(TopoDS::Edge(e.Current()))) { auto& q = sides[e.Current().TShape().get()]; ++q.first; q.second = f.Current(); }
            for (auto& [e, q] : sides) if (q.first == 1) { out.Remove(q.second); found = true; }
            TopTools_IndexedMapOfShape shells; TopExp::MapShapes(k.Current(), TopAbs_SHELL, shells);
            for (int i = 1; i <= shells.Extent() && shells.Extent() > 1; ++i) { GProp_GProps v, q; BRepGProp::VolumeProperties(shells(i), v); BRepGProp::SurfaceProperties(shells(i), q); if (std::fabs(v.Mass()) < 1e-4 * q.Mass()) { out.Remove(shells(i)); found = true; } }
        }
        if (!found) { if (n && (!hasSolid(r) || !BRepCheck_Analyzer(r).IsValid())) fail("Boolean did not work"); return r; }
        if (n > 5) fail("Boolean did not work");
        r = out.Apply(r);
    }
}
// If the parts of a full ring become one face again, UnifySameDomain gives a face without edges. Such a face is valid, but it gets no triangles. This gives it its two closed edges again.
static TopoDS_Shape withBorders(const TopoDS_Shape& r) {
    BRepTools_ReShape out; bool found = false;
    for (TopExp_Explorer e(r, TopAbs_FACE); e.More(); e.Next()) if (e.Current().NbChildren() == 0) {
        const TopoDS_Face old = TopoDS::Face(e.Current()); BRepBuilderAPI_MakeFace f(BRep_Tool::Surface(old), 1e-7); if (!f.IsDone()) continue;
        out.Replace(old, f.Face().Oriented(old.Orientation())); found = true;
    }
    return found ? out.Apply(r) : r;
}
// If a pole of a ball is on a curved side of the other solid, OpenCASCADE does not find the full intersection. Then this gives the same ball with a different axis.
// Other balls stay as they are. If all balls had this axis, "Shell" would give some incorrect solids.
static bool fullBall(const TopoDS_Shape& s, gp_Sphere& q) {
    TopTools_IndexedMapOfShape f; TopExp::MapShapes(s, TopAbs_FACE, f); if (f.Extent() != 1) return false;
    const BRepAdaptor_Surface a(TopoDS::Face(f(1)), false); if (a.GetType() != GeomAbs_Sphere) return false;
    q = a.Sphere(); const double r = q.Radius(), all = 4 * kPi * r * r * r / 3; return std::fabs(volume(s) - all) < 1e-6 * all;
}
static TopoDS_Shape turnedBall(const TopoDS_Shape& s, const TopoDS_Shape& other) {
    gp_Sphere q, o; if (!fullBall(s, q)) return s; const double r = q.Radius();
    // Two balls: the axis goes through the two centers. If not, the seam of a ball can go through a small intersection, and the result is incorrect.
    if (fullBall(other, o) && q.Location().Distance(o.Location()) > 1e-3) return BRepPrimAPI_MakeSphere(gp_Ax2(q.Location(), gp_Dir(gp_Vec(q.Location(), o.Location()))), r).Solid();
    const gp_Ax3 p = q.Position(); bool near = false; Bnd_Box box;
    for (double k : {-r, r}) {
        const gp_Pnt at = q.Location().Translated(gp_Vec(p.Direction()) * k); const TopoDS_Shape pole = BRepBuilderAPI_MakeVertex(at).Shape();
        for (TopExp_Explorer e(other, TopAbs_FACE); e.More() && !near; e.Next()) {
            if (BRepAdaptor_Surface(TopoDS::Face(e.Current()), false).GetType() == GeomAbs_Plane) continue;
            box.SetVoid(); BRepBndLib::Add(e.Current(), box, false); box.Enlarge(0.1); if (box.IsOut(at)) continue;
            BRepExtrema_DistShapeShape d(pole, e.Current()); near = d.IsDone() && d.Value() < 0.1;
        }
    }
    if (!near) return s;
    const gp_Vec z = 0.31 * gp_Vec(p.XDirection()) + 0.57 * gp_Vec(p.YDirection()) + 0.76 * gp_Vec(p.Direction());
    return BRepPrimAPI_MakeSphere(gp_Ax2(q.Location(), gp_Dir(z)), r).Solid();
}
// The seams of copied rings have the same direction. If a seam goes through an intersection with a different ring, the result can be incorrect.
// This gives the rings of the two solids.
static std::vector<gp_Torus> ringsOf(const TopoDS_Shape& a, const TopoDS_Shape& b) {
    std::vector<gp_Torus> all;
    for (auto* s : {&a, &b}) for (TopExp_Explorer e(*s, TopAbs_FACE); e.More() && all.size() < 200; e.Next()) {
        const BRepAdaptor_Surface k(TopoDS::Face(e.Current()), false); if (k.GetType() != GeomAbs_Torus) continue;
        const gp_Torus q = k.Torus(); if (std::none_of(all.begin(), all.end(), [&](auto& x) { return x.Location().Distance(q.Location()) < 1e-6 && std::fabs(x.MajorRadius() - q.MajorRadius()) < 1e-6; })) all.push_back(q);
    }
    return all;
}
// Turns a full ring around its axis, until its seam is as far as possible from the other rings.
static TopoDS_Shape turnedRing(const TopoDS_Shape& s, const std::vector<gp_Torus>& all) {
    if (all.size() < 2) return s;
    TopTools_IndexedMapOfShape f; TopExp::MapShapes(s, TopAbs_FACE, f); if (f.Extent() != 1) return s;
    const BRepAdaptor_Surface a(TopoDS::Face(f(1)), false); if (a.GetType() != GeomAbs_Torus) return s;
    const gp_Torus q = a.Torus(); const double R = q.MajorRadius(), r = q.MinorRadius(), v = 2 * kPi * kPi * R * r * r; if (std::fabs(volume(s) - v) > 1e-6 * v) return s;
    double best = -1, angle = 0; gp_Ax2 x = q.Position().Ax2();
    for (int i = 0; i < 48; ++i) {
        const double w = i * kPi / 24; const gp_Pnt p = x.Location().Translated((gp_Vec(x.XDirection()) * std::cos(w) + gp_Vec(x.YDirection()) * std::sin(w)) * R); double near = 1e300;
        for (auto& k : all) if (k.Location().Distance(q.Location()) > 1e-6) { const gp_Vec d(k.Location(), p); const double h = d.Dot(gp_Vec(k.Axis().Direction())); near = std::min(near, std::hypot(std::sqrt(std::max(0.0, d.SquareMagnitude() - h * h)) - k.MajorRadius(), h) - k.MinorRadius()); }
        if (i == 0 && near > 1.1 * r) return s;   // The seam does not touch a different ring.
        if (near < 1e299 && near > best + 1e-6) { best = near; angle = w; }
    }
    if (best < 0 || angle == 0) return s;
    x.Rotate(x.Axis(), angle); return BRepPrimAPI_MakeTorus(x, R, r).Solid();
}
TopoDS_Shape boolean(const TopoDS_Shape& a, const TopoDS_Shape& b, char op, bool apart) {
    return guard("Boolean", [&]() -> TopoDS_Shape {
        TopTools_ListOfShape args, tools; const std::vector<gp_Torus> rings = ringsOf(a, b); args.Append(turnedRing(turnedBall(a, b), rings));
        if (apart && op != '+') tools.Append(b);   // One object: OpenCASCADE does not calculate the intersections between its solids.
        else { for (TopExp_Explorer e(b, TopAbs_SOLID); e.More(); e.Next()) tools.Append(turnedRing(turnedBall(e.Current(), a), rings)); if (op != '&') joinNear(tools); }
        const int threads = threadsCross(a, b); if (threads == 2) fail("Two threads with a different pitch or direction are at the same place");
        BRepAlgoAPI_BooleanOperation* o;
        BRepAlgoAPI_Fuse f; BRepAlgoAPI_Cut c; BRepAlgoAPI_Common m;
        o = op == '+' ? (BRepAlgoAPI_BooleanOperation*)&f : op == '-' ? (BRepAlgoAPI_BooleanOperation*)&c : &m;
        o->SetArguments(args); o->SetTools(tools); o->SetRunParallel(manyFaces(a, b)); o->SetNonDestructive(true); o->SetFuzzyValue(1e-5);
        Progress g; o->Build(g.range());
        if (o->HasErrors()) fail("Boolean did not work");
        if (auto* s = stopNow(); s && s->ask()) fail("The app stopped this calculation");
        // Rarely, UnifySameDomain changes an edge of the solid that it reads, and does not change it back. The steps before this one use the same edges.
        // Then the result gets its own copy, and the edges get their initial data again.
        struct Edge { Handle(BRep_TEdge) edge; BRep_ListOfCurveRepresentation data; };
        std::vector<Edge> edges; TopTools_IndexedMapOfShape map, old; TopExp::MapShapes(o->Shape(), TopAbs_EDGE, map);
        for (int i = 1; i <= map.Extent(); ++i) { Edge k; k.edge = Handle(BRep_TEdge)::DownCast(map(i).TShape()); for (auto& c : k.edge->Curves()) k.data.Append(c->Copy()); edges.push_back(k); }
        ShapeUpgrade_UnifySameDomain u(o->Shape(), true, true, false); TopoDS_Shape r;
        try { u.Build(); r = u.Shape(); } catch (const Standard_Failure&) { for (auto& k : edges) k.edge->ChangeCurves() = k.data; r = o->Shape(); }   // The divided faces stay.
        auto lost = [](const Edge& k) {
            for (auto& c : k.data) if (c->IsCurveOnSurface()) {
                bool found = false; for (auto& n : k.edge->Curves()) found |= n->IsCurveOnSurface(c->Surface(), c->Location()) && n->PCurve() == c->PCurve() && n->IsCurveOnClosedSurface() == c->IsCurveOnClosedSurface() && (!c->IsCurveOnClosedSurface() || n->PCurve2() == c->PCurve2());
                if (!found) return true;
            }
            return false;
        };
        if (std::any_of(edges.begin(), edges.end(), lost)) { r = BRepBuilderAPI_Copy(r).Shape(); for (auto& k : edges) k.edge->ChangeCurves() = k.data; }
        // Some faces are not valid after UnifySameDomain. Then the divided faces stay. Only the new faces need the examination.
        TopExp::MapShapes(o->Shape(), TopAbs_FACE, old);
        for (TopExp_Explorer e(r, TopAbs_FACE); e.More(); e.Next()) if (!old.Contains(e.Current()) && !BRepCheck_Analyzer(e.Current()).IsValid()) { r = o->Shape(); break; }
        r = withBorders(r);
        // Threads of the same pitch can have the same surfaces, but not the same borders. Then OpenCASCADE gives an incorrect solid.
        if (threads && ((op != '-' && !hasSolid(r)) || !BRepCheck_Analyzer(r).IsValid())) fail("The threads of the two solids do not fit together");
        if (!hasSolid(r)) fail(op == '-' ? "The cut removes the full body" : "The bodies do not touch");
        // Rarely, a cut through a thread gives faces without a volume. OpenCASCADE reports no error.
        // Rarely, the result is inside out, or a part of it is lost. Then its volume is not possible. volume() has an error of 1 % for spline walls.
        const double v = volume(r), va = volume(a), vb = volume(b), more = 0.02 * (va + vb);
        if (std::fabs(v) < 1e-9 || v < (op == '+' ? va : op == '-' ? va - vb : 0) - more || v > (op == '+' ? va + vb : op == '-' ? va : std::min(va, vb)) + more) fail("Boolean did not work");
        return withoutLoose(r);
    });
}
// Some algorithms make all faces of the result again. A face is not new if an old face has the same surface and the same border.
static std::vector<bool> newFaces(const TopTools_IndexedMapOfShape& old, const TopTools_IndexedMapOfShape& faces) {
    std::vector<bool> r((size_t)faces.Extent() + 1, false); std::map<const Geom_Surface*, std::vector<int>> on; TopLoc_Location l;
    for (int i = 1; i <= old.Extent(); ++i) on[BRep_Tool::Surface(TopoDS::Face(old(i)), l).get()].push_back(i);
    auto border = [](const TopoDS_Shape& f) {   // Three points of each edge
        std::vector<gp_Pnt> p; TopTools_IndexedMapOfShape e; TopExp::MapShapes(f, TopAbs_EDGE, e);
        for (int i = 1; i <= e.Extent(); ++i) { const TopoDS_Edge& x = TopoDS::Edge(e(i)); if (BRep_Tool::Degenerated(x)) continue; BRepAdaptor_Curve c(x); for (double k : {0.0, 0.5, 1.0}) p.push_back(c.Value(c.FirstParameter() + k * (c.LastParameter() - c.FirstParameter()))); }
        return p; };
    for (int i = 1; i <= faces.Extent(); ++i) if (!old.Contains(faces(i))) {
        r[(size_t)i] = true; auto it = on.find(BRep_Tool::Surface(TopoDS::Face(faces(i)), l).get()); if (it == on.end()) continue;
        const std::vector<gp_Pnt> p = border(faces(i));
        for (int j : it->second) {
            const std::vector<gp_Pnt> q = border(old(j)); if (p.size() != q.size() || p.empty()) continue;
            if (std::all_of(p.begin(), p.end(), [&](auto& x) { return std::any_of(q.begin(), q.end(), [&](auto& y) { return x.SquareDistance(y) < 1e-10; }); })) { r[(size_t)i] = false; break; }
        }
    }
    return r;
}
// If the size is too large, OpenCASCADE can give a solid that cuts itself, without an error. The search for this is slow.
// Thus do it only for a new face and the faces that its box touches, if they are not its neighbors.
TopoDS_Shape needClean(const TopoDS_Shape& before, const TopoDS_Shape& r, const char* text) {
    if (!BRepCheck_Analyzer(r).IsValid() || volume(r) <= 0) fail(text);
    TopTools_IndexedMapOfShape old, faces; TopExp::MapShapes(before, TopAbs_FACE, old); TopExp::MapShapes(r, TopAbs_FACE, faces);
    const int n = faces.Extent(); const std::vector<bool> fresh = newFaces(old, faces); std::vector<Bnd_Box> box(n + 1), exact(n + 1); std::vector<TopTools_IndexedMapOfShape> corner(n + 1);
    for (int i = 1; i <= n; ++i) { BRepBndLib::Add(faces(i), box[i], false); TopExp::MapShapes(faces(i), TopAbs_VERTEX, corner[i]); }
    auto neighbors = [&](int i, int j) { for (int k = 1; k <= corner[i].Extent(); ++k) if (corner[j].Contains(corner[i](k))) return true; return false; };
    auto tight = [&](int i) -> const Bnd_Box& { if (exact[i].IsVoid()) BRepBndLib::AddOptimal(faces(i), exact[i], false, false); return exact[i]; };   // Slow, thus only if necessary
    TopTools_IndexedMapOfShape some;
    for (int i = 1; i <= n; ++i) if (fresh[(size_t)i]) for (int j = 1; j <= n; ++j) if (i != j && !box[i].IsOut(box[j]) && !neighbors(i, j) && !tight(i).IsOut(tight(j))) { some.Add(faces(i)); some.Add(faces(j)); }
    if (some.IsEmpty()) return r;
    BRep_Builder b; TopoDS_Compound c; b.MakeCompound(c); for (int i = 1; i <= some.Extent(); ++i) b.Add(c, some(i));
    BOPAlgo_ArgumentAnalyzer a; a.SetShape1(c); a.SetRunParallel(true); a.ArgumentTypeMode() = false; a.SelfInterMode() = true; a.SmallEdgeMode() = false; a.StopOnFirstFaulty() = true; Progress g; a.Perform(g.range());
    if (a.HasFaulty()) fail(text);
    return r;
}
TopoDS_Shape fillet(const TopoDS_Shape& s, const std::vector<EdgeSig>& e, double r) {
    if (r <= 0) fail("The radius must be more than zero");
    return guard("Fillet", [&] {
        BRepFilletAPI_MakeFillet f(s);
        for (auto& k : findEdges(s, e)) f.Add(r, k);
        Progress g; f.Build(g.range());
        if (!f.IsDone()) fail("Fillet did not work. Use a smaller radius");
        return needClean(s, needSolid(f.Shape(), "Fillet"), "The radius is too large for this solid. Use a smaller radius");
    });
}
TopoDS_Shape fillet(const TopoDS_Shape& s, const std::vector<EdgeSig>& e, double first, double last, bool flip, std::vector<Vec3>& along) {
    if (first <= 0 || last <= 0) fail("The radius must be more than zero");
    return guard("Fillet", [&] {
        BRepFilletAPI_MakeFillet f(s); addTwoRadii(f, s, e, first, last, flip, along); Progress g; f.Build(g.range());
        if (!f.IsDone()) fail("Fillet did not work. Use a smaller radius");
        return needClean(s, needSolid(f.Shape(), "Fillet"), "The radius is too large for this solid. Use a smaller radius");
    });
}
// Makes a chamfer. If it is not possible, the circles at the cones turn, and OpenCASCADE gets a second chance. Thus no correct part changes.
template <class Make> static TopoDS_Shape withTurnedRims(const TopoDS_Shape& s, Make make) {
    try { return make(s); } catch (const KernelError&) { const TopoDS_Shape t = turnedRims(s); if (t.IsNull()) throw; try { return make(t); } catch (const KernelError&) {} throw; }
}
static TopoDS_Shape chamferOnce(const TopoDS_Shape& s, const std::vector<EdgeSig>& e, double d) {
    if (d <= 0) fail("The distance must be more than zero");
    return guard("Chamfer", [&] {
        BRepFilletAPI_MakeChamfer f(s);
        for (auto& k : findEdges(s, e)) f.Add(d, k);
        Progress g; f.Build(g.range());
        if (!f.IsDone()) fail("Chamfer did not work. Use a smaller distance");
        return needClean(s, needSolid(f.Shape(), "Chamfer"), "The distance is too large for this solid. Use a smaller distance");
    });
}
TopoDS_Shape chamfer(const TopoDS_Shape& s, const std::vector<EdgeSig>& e, double d) { return withTurnedRims(s, [&](const TopoDS_Shape& t) { return chamferOnce(t, e, d); }); }
static TopoDS_Shape chamferOnce(const TopoDS_Shape& s, const std::vector<EdgeSig>& e, const ChamferSize& z, std::vector<Vec3>& sides) {
    if (z.first <= 0 || (z.angle == 0 && z.second <= 0)) fail("The distance must be more than zero");
    if (z.angle && (z.angle < 1 || z.angle > 179)) fail("The angle must be from 1 to 179 degrees");
    return guard("Chamfer", [&] {
        constexpr const char* kTwo = "A chamfer with two sizes needs an edge between two faces";
        std::vector<std::vector<EdgeFace>> all; for (auto& k : e) { all.push_back(edgeFaces(s, k.index)); if (all.back().size() != 2) fail(kTwo); }
        if (sides.size() != e.size()) {   // First the face that most of the edges share, then a flat face, then the direction. Thus the edges around one face get the same size on it.
            sides.clear();
            for (auto& k : all) {
                auto uses = [&](const EdgeFace& f) { int n = 0; for (auto& q : all) for (auto& x : q) n += x.face.IsSame(f.face); return n; };
                auto flat = [](const EdgeFace& f) { return BRepAdaptor_Surface(TopoDS::Face(f.face)).GetType() == GeomAbs_Plane; };
                const int a = uses(k[0]), b = uses(k[1]); bool first = a > b;
                if (a == b) { const Vec3 &m = k[0].normal, &n = k[1].normal; const double d[3] = {m.z - n.z, m.y - n.y, m.x - n.x}; if (flat(k[0]) != flat(k[1])) first = flat(k[0]); else for (double x : d) if (std::fabs(x) > 1e-6) { first = x > 0; break; } }
                sides.push_back(k[first ? 0 : 1].normal);
            }
        }
        BRepFilletAPI_MakeChamfer f(s); TopTools_IndexedMapOfShape m; TopExp::MapShapes(s, TopAbs_EDGE, m);
        for (size_t i = 0; i < e.size(); ++i) {
            auto dot = [&](const EdgeFace& q) { return q.normal.x * sides[i].x + q.normal.y * sides[i].y + q.normal.z * sides[i].z; };
            const size_t j = dot(all[i][0]) >= dot(all[i][1]) ? 0 : 1; sides[i] = all[i][j].normal; const EdgeFace &on = all[i][z.flip ? 1 - j : j], &other = all[i][z.flip ? j : 1 - j];
            const TopoDS_Edge edge = TopoDS::Edge(m(e[i].index)); if (f.Contour(edge)) continue;   // It continues smoothly from an edge before it.
            if (!z.angle) { f.Add(z.first, z.second, edge, TopoDS::Face(on.face)); continue; }
            // The cut must reach the other face. The limit is the angle between the two normals.
            const double limit = gp_Vec(on.normal.x, on.normal.y, on.normal.z).Angle(gp_Vec(other.normal.x, other.normal.y, other.normal.z)) * 180 / 3.14159265358979323846;
            if (z.angle > limit - 0.5) fail("The angle is too large for this edge. Use a smaller angle");
            f.AddDA(z.first, z.angle * 3.14159265358979323846 / 180, edge, TopoDS::Face(on.face));
        }
        f.Build();
        if (!f.IsDone()) fail("Chamfer did not work. Use smaller sizes");
        return needClean(s, needSolid(f.Shape(), "Chamfer"), "The sizes are too large for this solid. Use smaller sizes");
    });
}
TopoDS_Shape chamfer(const TopoDS_Shape& s, const std::vector<EdgeSig>& e, const ChamferSize& z, std::vector<Vec3>& sides) { return withTurnedRims(s, [&](const TopoDS_Shape& t) { return chamferOnce(t, e, z, sides); }); }
TopoDS_Shape draft(const TopoDS_Shape& solid, const std::vector<int>& faces, int neutral, double degrees) {
    if (std::fabs(degrees) < 0.01 || std::fabs(degrees) > 60) fail("The angle must be from 0.01 to 60 degrees");
    return guard("Draft", [&] {
        // OpenCASCADE uses the display mesh of the solid here, and the new edges are then not exact (0.001 mm). Thus use a copy without the mesh.
        const TopoDS_Shape s = BRepBuilderAPI_Copy(solid, true, false).Shape();
        Vec3 lo, hi; bounds(s, lo, hi); gp_Pln plane(gp_Pnt(0, 0, lo.z), gp_Dir(0, 0, 1));
        TopTools_IndexedMapOfShape m; TopExp::MapShapes(s, TopAbs_FACE, m);
        if (neutral) {
            FaceInfo q = faceInfo(s, neutral); if (!q.planar) fail("The face that does not change must be flat");
            plane = gp_Pln(gp_Pnt(q.origin.x, q.origin.y, q.origin.z), gp_Dir(-q.normal.x, -q.normal.y, -q.normal.z));   // To the inside of the solid
        }
        const gp_Dir up = plane.Axis().Direction();
        BRepOffsetAPI_DraftAngle d(s);
        for (int i : faces) {
            if (i < 1 || i > m.Extent()) fail("The face does not exist");
            if (i == neutral) fail("Select a different face as the face that does not change");
            const TopoDS_Face f = TopoDS::Face(m(i)); BRepAdaptor_Surface a(f); const auto t = a.GetType();
            if (t != GeomAbs_Plane && t != GeomAbs_Cylinder && t != GeomAbs_Cone) fail("A draft works only with flat faces, cylinders and cones");
            if (t == GeomAbs_Plane && std::fabs(a.Plane().Axis().Direction().Dot(up)) > 1 - 1e-6) fail("This face is parallel to the face that does not change");
            d.Add(f, up, degrees * kPi / 180, plane);
            if (!d.AddDone()) fail("The app cannot tilt this face. Add the draft before the fillets");
        }
        d.Build(); if (!d.IsDone()) fail("The draft does not work with this angle. Use a smaller angle");
        TopoDS_Shape r = needSolid(d.Shape(), "Draft");
        // A tilted face cannot move a point by more than the size of the solid times the tangent of the angle. Rarely, OpenCASCADE gives a solid that is inside out or much too large.
        bounds(s, lo, hi); double area = 0; for (int i : faces) area += faceInfo(s, i).area;
        const double size = std::sqrt((hi.x - lo.x) * (hi.x - lo.x) + (hi.y - lo.y) * (hi.y - lo.y) + (hi.z - lo.z) * (hi.z - lo.z)), v = volume(r);
        if (!BRepCheck_Analyzer(r).IsValid() || v <= 0 || std::fabs(v - volume(s)) > 4 * area * size * std::tan(std::fabs(degrees) * kPi / 180) + 1) fail("The draft does not work with this angle. Use a smaller angle");
        return r;
    });
}
static TopoDS_Shape generalShell(const TopoDS_Shape& s, const std::vector<int>& open, double t) {
    if (t <= 0) fail("The wall must be more than zero");
    return guard("Shell", [&] {
        TopTools_IndexedMapOfShape m; TopExp::MapShapes(s, TopAbs_FACE, m);
        TopTools_ListOfShape l;
        for (int i : open) if (i >= 1 && i <= m.Extent()) l.Append(m(i));
        if (l.IsEmpty()) fail("Select a face to open");
        BRepOffsetAPI_MakeThickSolid k; Progress g; k.MakeThickSolidByJoin(s, l, -t, 1e-4, BRepOffset_Skin, false, false, GeomAbs_Arc, false, g.range());
        if (!k.IsDone()) fail("Shell did not work. Use a thinner wall");
        TopoDS_Shape r = needSolid(k.Shape(), "Shell");
        // If the open face is at the bottom of a pocket, OpenCASCADE gives the hollow space as a separate shell: the face stays closed,
        // and sometimes the direction of this shell is incorrect. Then cut the hollow space from the solid.
        std::vector<TopoDS_Shape> body, hollow; bool closed = false;
        for (TopExp_Explorer e(r, TopAbs_SHELL); e.More(); e.Next()) {
            bool own = false, made = false; for (TopExp_Explorer f(e.Current(), TopAbs_FACE); f.More(); f.Next()) (m.Contains(f.Current()) ? own : made) = true;
            TopoDS_Solid h; BRep_Builder().MakeSolid(h); BRep_Builder().Add(h, e.Current());
            const bool space = !own || (!made && volume(h) < 0);   // The solid could have a closed space before.
            BRepLib::OrientClosedSolid(h); (space ? hollow : body).push_back(h); closed |= !own;
        }
        if (closed && !body.empty()) r = boolean(body.size() == 1 ? body[0] : compound(body), compound(hollow), '-');
        // If the wall is too thick, OpenCASCADE gives an incorrect solid without an error. Thus measure the wall: each new
        // inner face must have the correct distance from the faces that stay.
        TopTools_IndexedMapOfShape inner; std::vector<TopoDS_Shape> stay;
        for (int i = 1; i <= m.Extent(); ++i) {
            if (l.Contains(m(i))) continue;
            stay.push_back(m(i)); for (TopTools_ListOfShape n = k.Generated(m(i)); !n.IsEmpty(); n.RemoveFirst()) TopExp::MapShapes(n.First(), TopAbs_FACE, inner);
        }
        const char* thick = "The wall is too thick for this solid. Use a thinner wall";
        if (inner.IsEmpty() || !BRepCheck_Analyzer(r).IsValid() || volume(r) > volume(s) * (1 - 1e-9)) fail(thick);
        std::vector<TopoDS_Shape> in; for (int i = 1; i <= inner.Extent(); ++i) in.push_back(inner(i));
        BRepExtrema_DistShapeShape d(compound(in), compound(stay)); if (!d.IsDone() || d.Value() < t * 0.999) fail(thick);
        return r;
    });
}
TopoDS_Shape shell(const TopoDS_Shape& s, const std::vector<int>& open, double t) {
    const bool curved = t > 0 && curvedWalls(s); bool thick = false;
    if (curved) if (const auto q = threadsOf(s); !q.empty()) return threadShell(s, open, t, q);
    if (curved) { if (TopoDS_Shape r = prismShell(s, open, t, &thick); !r.IsNull()) return r; if (thick) fail("The wall is too thick for this solid. Use a thinner wall"); }
    if (TopoDS_Shape r = ballShell(s, open, t, thick); !r.IsNull()) return r; if (thick) fail("The wall is too thick for this solid. Use a thinner wall");
    // For such a solid, the general function calculates for up to 40 s. It gave an error for 36 of 36 random solids.
    // With more than 1500 round faces, it needs more than the 120 s that a feature can use.
    { int faces = 0, free = 0, round = 0; for (TopExp_Explorer e(s, TopAbs_FACE); e.More(); e.Next()) { ++faces; const auto k = BRepAdaptor_Surface(TopoDS::Face(e.Current()), false).GetType(); free += k >= GeomAbs_BezierSurface; round += k != GeomAbs_Plane; }
      if (round > 1500 || free > 40 || (free && faces > 150)) fail("This solid has too many curved faces for Shell"); }
    try { return generalShell(s, open, t); } catch (const KernelError&) { if (curved || t <= 0) throw; if (auto* q = stopNow(); q && q->ask()) throw; if (TopoDS_Shape r = prismShell(s, open, t); !r.IsNull()) return r; throw; }
}
static void positive(std::initializer_list<double> v) { for (double x : v) if (!(x > 1e-6)) fail("The size must be more than zero"); }
double exitOf(const TopoDS_Shape& s, const gp_Pnt& p, const gp_Dir& d) {
    return guard("Hole", [&] {
        IntCurvesFace_ShapeIntersector x; x.Load(s, 1e-6); x.Perform(gp_Lin(p, d), -1e-6, 1e6); double end = -1;
        if (x.IsDone()) for (int i = 1; i <= x.NbPnt(); ++i) end = std::max(end, x.WParameter(i));
        return end;
    });
}
TopoDS_Shape holes(const std::vector<V2>& at, const gp_Ax3& ax, double d, double depth, double hd, double hh, bool cone, const NutPocket* nut) {
    if (at.empty()) fail("The sketch has no points for the holes");
    if (d <= 0 || depth <= 0) fail("The size must be more than zero");
    if (hd > d && hh <= 0 && cone) hh = (hd - d) / 2;   // A countersink of 90 degrees
    if (hd > 0 && (hd <= d || hh <= 0)) fail("The head must be larger than the hole");
    if (nut) {
        if (nut->width <= d) fail("The nut must be larger than the hole");
        if (nut->depth <= 0 || nut->slot < 0) fail("The size of the nut must be more than zero");
        for (double z : nut->start) if (z < -1e-6) fail("The nut does not fit in the length of the hole");
    }
    return guard("Hole", [&]() -> TopoDS_Shape {
        std::vector<TopoDS_Shape> v;
        for (const V2& p : at) {
            gp_Pnt o(ax.Location().XYZ() + ax.XDirection().XYZ() * p.x + ax.YDirection().XYZ() * p.y); gp_Ax2 a(o, ax.Direction().Reversed(), ax.XDirection());
            TopoDS_Shape s = BRepPrimAPI_MakeCylinder(a, d / 2, depth).Solid();
            if (hd > 0) s = boolean(s, cone ? BRepPrimAPI_MakeCone(a, hd / 2, d / 2, hh).Solid() : BRepPrimAPI_MakeCylinder(a, hd / 2, hh).Solid(), '+');
            if (nut) {
                const double z = nut->start[&p - at.data()], h = nut->outside ? std::max(depth - z, nut->depth) : nut->depth, w = nut->width / 2, k = nut->angle * kPi / 180;
                auto add = [&](const std::vector<V2>& q) {   // The points are along the corner direction and at right angles to it.
                    BRepBuilderAPI_MakePolygon m; const gp_Pnt c = o.Translated(gp_Vec(a.Direction()) * z);
                    for (V2 e : q) { const double x = e.x * std::cos(k) - e.y * std::sin(k), y = e.x * std::sin(k) + e.y * std::cos(k); m.Add(c.Translated(gp_Vec(ax.XDirection()) * x + gp_Vec(ax.YDirection()) * y)); }
                    m.Close(); s = boolean(s, BRepPrimAPI_MakePrism(BRepBuilderAPI_MakeFace(m.Wire(), true).Face(), gp_Vec(a.Direction()) * h).Shape(), '+');
                };
                const double r = 2 * w / std::sqrt(3.0), x = std::max(nut->slot, 0.0);
                if (x > r) add({{x, -w}, {x, w}, {-r / 2, w}, {-r, 0}, {-r / 2, -w}});   // The slot has the width of the nut. Thus the nut cannot turn.
                else add({{r, 0}, {r / 2, w}, {-r / 2, w}, {-r, 0}, {-r / 2, -w}, {r / 2, -w}});
            }
            v.push_back(s);
        }
        return compound(v);
    });
}
TopoDS_Shape makeBox(const gp_Ax3& p, double x, double y, double z) { positive({x, y, z}); return guard("Box", [&]() -> TopoDS_Shape { gp_Ax2 a = p.Ax2(); a.Translate(gp_Vec(p.XDirection()) * (-x / 2) + gp_Vec(p.YDirection()) * (-y / 2)); return BRepPrimAPI_MakeBox(a, x, y, z).Solid(); }); }
TopoDS_Shape makeCylinder(const gp_Ax3& p, double r, double h) { positive({r, h}); return guard("Cylinder", [&]() -> TopoDS_Shape { return BRepPrimAPI_MakeCylinder(p.Ax2(), r, h).Solid(); }); }
TopoDS_Shape makeSphere(const gp_Ax3& p, double r) { positive({r}); return guard("Sphere", [&]() -> TopoDS_Shape { return BRepPrimAPI_MakeSphere(p.Ax2(), r).Solid(); }); }
TopoDS_Shape makeCone(const gp_Ax3& p, double a, double b, double h) {
    positive({h}); if (a < 0 || b < 0 || std::fabs(a - b) < 1e-6) fail("The two radii must be different");
    return guard("Cone", [&]() -> TopoDS_Shape { return BRepPrimAPI_MakeCone(p.Ax2(), a, b, h).Solid(); });
}
TopoDS_Shape makeTorus(const gp_Ax3& p, double a, double b) { positive({a, b}); if (b >= a) fail("The tube is too thick"); return guard("Torus", [&]() -> TopoDS_Shape { return BRepPrimAPI_MakeTorus(p.Ax2(), a, b).Solid(); }); }
void bounds(const TopoDS_Shape& s, Vec3& lo, Vec3& hi) {
    Bnd_Box b; BRepBndLib::Add(s, b);
    if (b.IsVoid()) { lo = hi = {}; return; }
    b.Get(lo.x, lo.y, lo.z, hi.x, hi.y, hi.z);
}
void exactBounds(const TopoDS_Shape& s, Vec3& lo, Vec3& hi) {
    // The exact box of a face is slow. Thus calculate it only for a face that can go out of the box of the other parts.
    Bnd_Box all; std::vector<std::pair<TopoDS_Shape, Bnd_Box>> v;
    auto far = [](const Bnd_Box& b) { double x0, y0, z0, x1, y1, z1; b.Get(x0, y0, z0, x1, y1, z1); return std::hypot(x1 - x0, y1 - y0, z1 - z0); };
    TopTools_IndexedMapOfShape corners, faces; TopExp::MapShapes(s, TopAbs_VERTEX, corners); TopExp::MapShapes(s, TopAbs_FACE, faces);
    for (int i = 1; i <= corners.Extent(); ++i) all.Add(BRep_Tool::Pnt(TopoDS::Vertex(corners(i))));
    for (int i = 1; i <= faces.Extent(); ++i) { Bnd_Box b; BRepBndLib::Add(faces(i), b, false); if (!b.IsVoid()) v.push_back({faces(i), b}); }
    if (v.empty()) return bounds(s, lo, hi);
    std::sort(v.begin(), v.end(), [&](auto& a, auto& b) { return far(a.second) > far(b.second); });
    for (auto& [f, b] : v) {
        if (!all.IsVoid()) {
            double a[6], k[6]; all.Get(a[0], a[1], a[2], a[3], a[4], a[5]); b.Get(k[0], k[1], k[2], k[3], k[4], k[5]); bool in = true;
            for (int i = 0; i < 3; ++i) in = in && k[i] >= a[i] - 1e-6 && k[i + 3] <= a[i + 3] + 1e-6;
            if (in) continue;
        }
        BRepBndLib::AddOptimal(f, all, false, false);
    }
    all.SetGap(0); all.Get(lo.x, lo.y, lo.z, hi.x, hi.y, hi.z);
}
double diagonal(const TopoDS_Shape& s) { Vec3 a, b; bounds(s, a, b); return std::hypot(b.x - a.x, b.y - a.y, b.z - a.z); }
double volume(const TopoDS_Shape& s) { GProp_GProps g; BRepGProp::VolumeProperties(s, g); return g.Mass(); }
bool removes(const TopoDS_Shape& before, const TopoDS_Shape& after) {
    Vec3 lo, hi; bounds(before, lo, hi); const double box = (hi.x - lo.x) * (hi.y - lo.y) * (hi.z - lo.z);
    const gp_Pnt at((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, (lo.z + hi.z) / 2);   // Each face gives the volume between it and this point. Equal faces give no difference.
    TopTools_IndexedMapOfOrientedShape a, b;
    for (TopExp_Explorer f(before, TopAbs_FACE); f.More(); f.Next()) a.Add(f.Current());
    for (TopExp_Explorer f(after, TopAbs_FACE); f.More(); f.Next()) b.Add(f.Current());
    auto sum = [&](const auto& m, const auto& other) {   // BRepGProp::VolumeProperties does not use "at" for one face. It uses a point near the face, and a flat face then gives 0.
        double v = 0; for (int i = 1; i <= m.Extent(); ++i) if (!other.Contains(m(i))) { const TopoDS_Face f = TopoDS::Face(m(i)); BRepGProp_Face q; q.Load(f); BRepGProp_Vinert g; g.SetLocation(at); if (f.NbChildren() == 0) g.Perform(q); else { BRepGProp_Domain d; d.Init(f); g.Perform(q, d); } v += g.Mass(); }
        return v;
    };
    return sum(a, b) - sum(b, a) > 1e-5 * box;
}
// The area vector of a flat face, from its edges. It points out of the solid. BRepGProp_VinertGK needed more than 60 s for the end of a thread.
static gp_Vec flatArea(const TopoDS_Face& f) {
    math_Vector x(1, 8), w(1, 8); math::GaussPoints(8, x); math::GaussWeights(8, w); gp_Vec sum(0, 0, 0); gp_Pnt o; bool first = true;
    for (TopExp_Explorer e(f, TopAbs_EDGE); e.More(); e.Next()) {
        const TopoDS_Edge d = TopoDS::Edge(e.Current()); if (BRep_Tool::Degenerated(d) || (d.Orientation() != TopAbs_FORWARD && d.Orientation() != TopAbs_REVERSED)) continue;
        BRepAdaptor_Curve c(d); TColStd_Array1OfReal t(1, c.NbIntervals(GeomAbs_CN) + 1); c.Intervals(t, GeomAbs_CN); if (first) { o = c.Value(c.FirstParameter()); first = false; }
        const int parts = c.GetType() == GeomAbs_Line ? 1 : 4; gp_Vec one(0, 0, 0);
        for (int i = 1; i < t.Length(); ++i) for (int k = 0; k < parts; ++k) {
            const double half = (t(i + 1) - t(i)) / parts / 2, mid = t(i) + (2 * k + 1) * half;
            for (int g = 1; g <= 8; ++g) { gp_Pnt q; gp_Vec v; c.D1(mid + half * x(g), q, v); one += gp_Vec(o, q).Crossed(v) * (w(g) * half / 2); }
        }
        sum += d.Orientation() == TopAbs_FORWARD ? one : -one;
    }
    return sum;
}
double exactVolume(const TopoDS_Shape& s, Vec3* center) {
    GProp_GProps all; BRepGProp::VolumeProperties(s, all); const double v = all.Mass(); double sum = 0; bool any = false; if (center) { const gp_Pnt c = all.CentreOfMass(); *center = {c.X(), c.Y(), c.Z()}; } Vec3 lo, hi; bounds(s, lo, hi);
    const gp_Pnt at((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, (lo.z + hi.z) / 2);   // Each face gives the volume between it and this point.
    try {
        for (TopExp_Explorer f(s, TopAbs_FACE); f.More(); f.Next()) {
            const TopoDS_Face face = TopoDS::Face(f.Current()); bool slow = false; if (face.Orientation() != TopAbs_FORWARD && face.Orientation() != TopAbs_REVERSED) continue;
            // "volume" is not exact for faces with spline edges. B-spline surfaces (springs, threads) are exact, and the slower function needs much time for them.
            const BRepAdaptor_Surface kind(face, false); if (kind.GetType() == GeomAbs_BSplineSurface) slow = kind.IsURational() || kind.IsVRational();   // A round face with a different scale for each axis
            else
                for (TopExp_Explorer x(face, TopAbs_EDGE); x.More() && !slow; x.Next()) { const TopoDS_Edge e = TopoDS::Edge(x.Current()); slow = !BRep_Tool::Degenerated(e) && BRepAdaptor_Curve(e).GetType() >= GeomAbs_BezierCurve; }
            if (slow && kind.GetType() == GeomAbs_Plane) { any = true; sum += flatArea(face).Dot(gp_Vec(at, kind.Plane().Location())) / 3; continue; }
            BRepGProp_Face q(slow); q.Load(face); BRepGProp_Domain d; const bool whole = face.NbChildren() == 0; if (!whole) d.Init(face);
            if (slow) { any = true; BRepGProp_VinertGK g; g.SetLocation(at); if ((whole ? g.Perform(q, 1e-6) : g.Perform(q, d, 1e-6)) < 0) return v; sum += g.Mass(); }
            else { BRepGProp_Vinert g; g.SetLocation(at); if (whole) g.Perform(q); else g.Perform(q, d); sum += g.Mass(); }
        }
    } catch (const Standard_Failure&) { return v; }
    if (!any || std::fabs(sum - v) < 1e-3 * std::fabs(v)) return any ? sum : v;
    try {   // The two results are different, and each of them can be incorrect. Then the triangles tell which one is correct.
        const Mesh m = tessellate(BRepBuilderAPI_Copy(s, true, false).Shape(), std::max(1e-3, diagonal(s) * 1e-4)); double w = 0;
        auto p = [&](int i) { return gp_Vec(m.pos[3 * (size_t)i] - at.X(), m.pos[3 * (size_t)i + 1] - at.Y(), m.pos[3 * (size_t)i + 2] - at.Z()); };
        for (size_t i = 0; i + 2 < m.tri.size(); i += 3) w += p(m.tri[i]).Dot(p(m.tri[i + 1]).Crossed(p(m.tri[i + 2]))) / 6;
        return std::fabs(sum - w) < std::fabs(v - w) ? sum : v;
    } catch (const KernelError&) { return v; } catch (const Standard_Failure&) { return v; }
}
namespace {
// The edges of each wire of a flat face, in sequence. The first wire is the outer one. False: the face is not flat, or a wire is not usual.
bool flatRings(const TopoDS_Face& f, std::vector<std::vector<TopoDS_Edge>>& rings) {
    if (BRepAdaptor_Surface(f, false).GetType() != GeomAbs_Plane) return false;
    const TopoDS_Wire outer = BRepTools::OuterWire(f); if (outer.IsNull()) return false;
    TopTools_MapOfShape seen;
    auto add = [&](const TopoDS_Wire& w) {
        int n = 0;
        for (TopoDS_Iterator it(w); it.More(); it.Next(), ++n) {
            const TopoDS_Shape& e = it.Value(); if (e.ShapeType() != TopAbs_EDGE || (e.Orientation() != TopAbs_FORWARD && e.Orientation() != TopAbs_REVERSED)) return false;
            if (BRep_Tool::Degenerated(TopoDS::Edge(e)) || !seen.Add(e)) return false;   // An edge that the face uses two times is a cut in the face.
        }
        std::vector<TopoDS_Edge> ring; for (BRepTools_WireExplorer x(w, f); x.More(); x.Next()) ring.push_back(x.Current());
        if (ring.empty() || (int)ring.size() != n) return false;
        rings.push_back(std::move(ring)); return true;
    };
    if (!add(outer)) return false;
    for (TopoDS_Iterator it(f); it.More(); it.Next()) {
        if (it.Value().ShapeType() != TopAbs_WIRE) return false;
        if (!it.Value().IsSame(outer) && !add(TopoDS::Wire(it.Value()))) return false;
    }
    return true;
}
// Triangles for a polygon with holes, from the "ear" method (earcut.hpp). All points stay corners of triangles: the method
// ignores a point on a straight line between its neighbours, thus this function divides the triangle at that line.
// The result is empty if the triangles do not fill the polygon.
std::vector<uint32_t> flatTriangles(const std::vector<std::vector<std::array<double, 2>>>& rings) {
    std::vector<uint32_t> t = mapbox::earcut<uint32_t>(rings);
    std::vector<std::array<double, 2>> p; for (auto& r : rings) p.insert(p.end(), r.begin(), r.end());
    std::vector<char> used(p.size(), 0); for (uint32_t i : t) used[i] = 1;
    size_t base = 0;
    for (auto& r : rings) {
        const size_t n = r.size(); size_t first = n;
        for (size_t i = 0; i < n; ++i) if (used[base + i]) { first = i; break; }
        if (first == n) return {};
        for (size_t i = 0; i < n;) {   // From one used point to the next used point.
            const size_t a = (first + i) % n; size_t len = 1; while (!used[base + (a + len) % n]) ++len;
            if (len > 1) {
                const uint32_t A = (uint32_t)(base + a), B = (uint32_t)(base + (a + len) % n); size_t at = t.size(); bool forward = true; uint32_t C = 0;
                for (size_t k = 0; k < t.size() && at == t.size(); k += 3) for (int e = 0; e < 3; ++e) {
                    const uint32_t u = t[k + e], v = t[k + (e + 1) % 3];
                    if ((u == A && v == B) || (u == B && v == A)) { at = k; forward = u == A; C = t[k + (e + 2) % 3]; break; }
                }
                if (at == t.size()) return {};
                for (size_t k = 0; k < len; ++k) {
                    uint32_t u = (uint32_t)(base + (a + k) % n), v = (uint32_t)(base + (a + k + 1) % n); if (!forward) std::swap(u, v);
                    if (k == 0) { t[at] = u; t[at + 1] = v; t[at + 2] = C; } else t.insert(t.end(), {u, v, C});
                }
            }
            i += len;
        }
        base += n;
    }
    auto area = [](const std::vector<std::array<double, 2>>& r) { double s = 0; for (size_t i = 0; i < r.size(); ++i) { auto& a = r[i]; auto& b = r[(i + 1) % r.size()]; s += a[0] * b[1] - b[0] * a[1]; } return std::fabs(s) / 2; };
    double want = area(rings[0]), got = 0; for (size_t i = 1; i < rings.size(); ++i) want -= area(rings[i]);
    for (size_t k = 0; k < t.size(); k += 3) got += std::fabs((p[t[k + 1]][0] - p[t[k]][0]) * (p[t[k + 2]][1] - p[t[k]][1]) - (p[t[k + 2]][0] - p[t[k]][0]) * (p[t[k + 1]][1] - p[t[k]][1])) / 2;
    if (!(want > 0) || std::fabs(got - want) > 1e-6 * area(rings[0])) return {};
    // Each line of the border must have one triangle, and each line inside must have two. If not, a point on a straight line has no triangle, and the solid is open there.
    std::vector<std::pair<uint32_t, uint32_t>> out, in;
    auto turn = [&](size_t k) { return (p[t[k + 1]][0] - p[t[k]][0]) * (p[t[k + 2]][1] - p[t[k]][1]) - (p[t[k + 2]][0] - p[t[k]][0]) * (p[t[k + 1]][1] - p[t[k]][1]) > 0; };
    for (size_t k = 0; k < t.size(); k += 3) for (size_t e = 0; e < 3; ++e) { const uint32_t u = t[k + e], v = t[k + (e + 1) % 3]; if (turn(k)) out.push_back({u, v}); else out.push_back({v, u}); }
    std::sort(out.begin(), out.end()); if (std::adjacent_find(out.begin(), out.end()) != out.end()) return {};
    for (auto [u, v] : out) if (!std::binary_search(out.begin(), out.end(), std::pair{v, u})) in.push_back({std::min(u, v), std::max(u, v)});
    std::vector<std::pair<uint32_t, uint32_t>> border; uint32_t first = 0;
    for (auto& r : rings) { const uint32_t n = (uint32_t)r.size(); for (uint32_t i = 0; i < n; ++i) { const uint32_t u = first + i, v = first + (i + 1) % n; border.push_back({std::min(u, v), std::max(u, v)}); } first += n; }
    std::sort(in.begin(), in.end()); std::sort(border.begin(), border.end()); if (in != border) return {};
    return t;
}
}
static std::atomic<int> slowMeshes{0};
int slowMeshCount() { return slowMeshes; }
TopoDS_Shape ownEdges(const TopoDS_Shape& s) { return BRepBuilderAPI_Copy(s, false, false).Shape(); }
// The same face without the lines inside it. Such a line stays where a hole only touches a plane. OpenCASCADE makes no triangles for some of these faces.
// The two faces on the other side of the line close the surface there. Gives a null face if there is no such line.
static TopoDS_Face withoutInnerLines(const TopoDS_Face& f) {
    auto inner = [](const TopoDS_Shape& e) { return e.Orientation() == TopAbs_INTERNAL || e.Orientation() == TopAbs_EXTERNAL; };
    bool any = false; for (TopExp_Explorer e(f, TopAbs_EDGE); e.More() && !any; e.Next()) any = inner(e.Current());
    if (!any) return {};
    BRep_Builder bb; TopoDS_Face r = TopoDS::Face(f.EmptyCopied());
    for (TopoDS_Iterator w(f); w.More(); w.Next()) {
        if (w.Value().ShapeType() != TopAbs_WIRE) { bb.Add(r, w.Value()); continue; }
        TopoDS_Shape wire = w.Value().EmptyCopied(); int n = 0;
        for (TopoDS_Iterator e(w.Value()); e.More(); e.Next()) if (!inner(e.Value())) { bb.Add(wire, e.Value()); ++n; }
        if (n) { wire.Closed(w.Value().Closed()); bb.Add(r, wire); }
    }
    bb.NaturalRestriction(r, BRep_Tool::NaturalRestriction(f)); TopLoc_Location l; if (const Handle(Poly_Triangulation) t = BRep_Tool::Triangulation(f, l); !t.IsNull()) bb.UpdateFace(r, t);
    return r;
}
Mesh tessellate(const TopoDS_Shape& s, double defl, bool quickFlat) {
    return guard("Display", [&] {
        // Do not use the Delabella method. It is fast on a PC, but it stopped the app on ARM64 (docs/DESIGN.md).
        // After a stop, a face can have triangles that do not agree with its edges. The next mesh of this solid used them and had open sides.
        struct Remove { const TopoDS_Shape& s; ~Remove() { if (Stop* q = stopNow(); q && q->why() != Stop::No) BRepTools::Clean(s); } } remove{s};
        // An export of a solid that is larger than 2 m gets less accurate triangles. If not, the calculation can need many minutes.
        defl = std::max(defl, diagonal(s) * 1e-5);
        IMeshTools_Parameters par; par.Deflection = defl; par.Angle = 0.35; par.InParallel = true;
        TopTools_IndexedMapOfShape faces; TopExp::MapShapes(s, TopAbs_FACE, faces);
        TopTools_IndexedDataMapOfShapeListOfShape edges; TopExp::MapShapesAndAncestors(s, TopAbs_EDGE, TopAbs_FACE, edges);
        std::vector<TopoDS_Face> plain(1); bool inside = false; for (int i = 1; i <= faces.Extent(); ++i) { plain.push_back(withoutInnerLines(TopoDS::Face(faces(i)))); inside |= !plain.back().IsNull(); }
        // quick: flat faces get their triangles from flatTriangles. OpenCASCADE needs most of its time for flat faces with many holes.
        auto build = [&](bool quick, Mesh& m) {
            std::vector<std::vector<std::vector<TopoDS_Edge>>> rings(faces.Extent() + 1);
            Progress g;
            if (quick) {
                BRep_Builder bb; TopoDS_Compound rest; bb.MakeCompound(rest); bool any = false;
                for (int i = 1; i <= faces.Extent(); ++i) if (!flatRings(TopoDS::Face(faces(i)), rings[i])) { rings[i].clear(); bb.Add(rest, plain[(size_t)i].IsNull() ? faces(i) : plain[(size_t)i]); any = true; }
                if (any) BRepMesh_IncrementalMesh mesh(rest, par, g.range());
            } else {
                BRepTools::Clean(s); TopoDS_Shape all = s;
                if (inside) { BRep_Builder bb; TopoDS_Compound c; bb.MakeCompound(c); for (int i = 1; i <= faces.Extent(); ++i) { if (!plain[(size_t)i].IsNull()) BRepTools::Clean(plain[(size_t)i]); bb.Add(c, plain[(size_t)i].IsNull() ? faces(i) : plain[(size_t)i]); } all = c; }
                BRepMesh_IncrementalMesh mesh(all, par, g.range());
            }   // The triangles of the quick method have no data for the edges, so OpenCASCADE cannot use them.
            for (int i = 1; i <= faces.Extent(); ++i) if (!plain[(size_t)i].IsNull() && rings[i].empty()) { TopLoc_Location l; if (const Handle(Poly_Triangulation) t = BRep_Tool::Triangulation(plain[(size_t)i], l); !t.IsNull()) BRep_Builder().UpdateFace(TopoDS::Face(faces(i)), t); }
            // The points of an edge, from the triangles of a face that OpenCASCADE made. Thus the faces have no gap between them.
            std::map<int, std::vector<gp_Pnt>> lines;
            auto line = [&](const TopoDS_Edge& e) -> const std::vector<gp_Pnt>& {
                const int i = edges.FindIndex(e); auto [it, fresh] = lines.try_emplace(i); std::vector<gp_Pnt>& l = it->second; if (!fresh || i == 0) return l;
                for (TopTools_ListIteratorOfListOfShape a(edges(i)); a.More() && l.empty(); a.Next()) {
                    if (!rings[(size_t)faces.FindIndex(a.Value())].empty()) continue;   // This flat face can still have the triangles of an earlier mesh with a different accuracy.
                    TopLoc_Location loc; Handle(Poly_Triangulation) t = BRep_Tool::Triangulation(TopoDS::Face(a.Value()), loc); if (t.IsNull()) continue;
                    Handle(Poly_PolygonOnTriangulation) p = BRep_Tool::PolygonOnTriangulation(e, t, loc); if (p.IsNull()) continue;
                    for (int k = 1; k <= p->NbNodes(); ++k) l.push_back(t->Node(p->Node(k)).Transformed(loc.Transformation()));
                }
                if (l.empty() && quick) {   // An edge between two flat faces.
                    BRepAdaptor_Curve c(e);
                    if (c.GetType() == GeomAbs_Line) l = {c.Value(c.FirstParameter()), c.Value(c.LastParameter())};
                    else { GCPnts_TangentialDeflection d(c, par.Angle, defl); for (int k = 1; k <= d.NbPoints(); ++k) l.push_back(d.Value(k)); }
                    // OpenCASCADE uses the points of the vertices too. The end of the curve can be a little different, and then a small gap stays open.
                    if (const TopoDS_Vertex p = TopExp::FirstVertex(e), q = TopExp::LastVertex(e); !p.IsNull() && !q.IsNull()) { l.front() = BRep_Tool::Pnt(p); l.back() = BRep_Tool::Pnt(q); }
                }
                return l;
            };
            for (int i = 1; i <= faces.Extent(); ++i) {
                TopoDS_Face f = TopoDS::Face(faces(i)); const bool rev = f.Orientation() == TopAbs_REVERSED; const int base = (int)m.pos.size() / 3;
                if (!rings[i].empty()) {
                    const gp_Pln pln = BRepAdaptor_Surface(f, false).Plane(); gp_Dir n = pln.XAxis().Direction().Crossed(pln.YAxis().Direction()); if (rev) n.Reverse();
                    std::vector<std::vector<std::array<double, 2>>> uv; std::vector<gp_Pnt> at;
                    for (auto& ring : rings[i]) {
                        auto& r = uv.emplace_back(); const size_t start = at.size();
                        for (auto& e : ring) {
                            std::vector<gp_Pnt> l = line(e); if (l.size() < 2) return false; if (e.Orientation() == TopAbs_REVERSED) std::reverse(l.begin(), l.end());
                            if (at.size() > start && at.back().Distance(l[0]) > 1e-3 + 10 * BRep_Tool::Tolerance(e)) return false;   // The edges must make a chain.
                            if (at.size() > start) at.pop_back();
                            at.insert(at.end(), l.begin(), l.end());
                        }
                        if (at.size() - start < 4 || at.back().Distance(at[start]) > 1e-3 + 10 * BRep_Tool::Tolerance(ring.back())) return false;
                        at.pop_back();
                        for (size_t k = start; k < at.size(); ++k) { double u, v; ElSLib::Parameters(pln, at[k], u, v); r.push_back({u, v}); }
                    }
                    const std::vector<uint32_t> t = flatTriangles(uv); if (t.empty()) return false;
                    std::vector<std::array<double, 2>> p; for (auto& r : uv) p.insert(p.end(), r.begin(), r.end());
                    for (auto& q : at) { for (double v : {q.X(), q.Y(), q.Z()}) m.pos.push_back((float)v); for (double v : {n.X(), n.Y(), n.Z()}) m.nrm.push_back((float)v); }
                    // The face also keeps the triangles, as after the method of OpenCASCADE. Other functions use them, for example for the box around a shape.
                    Handle(Poly_Triangulation) keep = new Poly_Triangulation((int)at.size(), (int)t.size() / 3, false); const gp_Trsf local = f.Location().Transformation().Inverted();
                    for (size_t k = 0; k < at.size(); ++k) keep->SetNode((int)k + 1, at[k].Transformed(local));
                    for (size_t k = 0; k < t.size(); k += 3) {
                        uint32_t a = t[k], b = t[k + 1], c = t[k + 2];
                        const bool left = (p[b][0] - p[a][0]) * (p[c][1] - p[a][1]) - (p[c][0] - p[a][0]) * (p[b][1] - p[a][1]) > 0;
                        keep->SetTriangle((int)k / 3 + 1, left ? Poly_Triangle(a + 1, b + 1, c + 1) : Poly_Triangle(a + 1, c + 1, b + 1));
                        if (left == rev) std::swap(b, c);
                        for (uint32_t v : {a, b, c}) m.tri.push_back(base + (int)v);
                        m.triFace.push_back(i);
                    }
                    BRep_Builder().UpdateFace(f, keep);
                    continue;
                }
                TopLoc_Location loc; Handle(Poly_Triangulation) t = BRep_Tool::Triangulation(f, loc);
                if (t.IsNull()) continue;
                if (!t->HasNormals()) t->ComputeNormals();   // Two threads can share finished triangles, so they must not change.
                gp_Trsf tr = loc.Transformation();
                for (int k = 1; k <= t->NbNodes(); ++k) {
                    gp_Pnt p = t->Node(k).Transformed(tr); gp_Dir n = t->Normal(k).Transformed(tr); if (rev) n.Reverse();
                    for (double v : {p.X(), p.Y(), p.Z()}) m.pos.push_back((float)v);
                    for (double v : {n.X(), n.Y(), n.Z()}) m.nrm.push_back((float)v);
                }
                for (int k = 1; k <= t->NbTriangles(); ++k) {
                    int a, b, c; t->Triangle(k).Get(a, b, c); if (rev) std::swap(b, c);
                    for (int v : {a, b, c}) m.tri.push_back(base + v - 1);
                    m.triFace.push_back(i);
                }
            }
            for (int i = 1; i <= edges.Extent(); ++i) {
                TopoDS_Edge e = TopoDS::Edge(edges.FindKey(i));
                if (BRep_Tool::Degenerated(e) || edges(i).IsEmpty()) continue;
                if (BRep_Tool::IsClosed(e, TopoDS::Face(edges(i).First()))) continue;  // The seam of a cylinder is not a real edge.
                const std::vector<gp_Pnt>& q = line(e); if (q.size() < 2) continue;
                std::vector<float> l; for (auto& k : q) for (double v : {k.X(), k.Y(), k.Z()}) l.push_back((float)v);
                m.edges.push_back(std::move(l)); m.edgeIds.push_back(i);
            }
            return true;
        };
        Mesh m;
        if (!quickFlat || !build(true, m)) { m = Mesh(); build(false, m); ++slowMeshes; }   // The quick method found a face that it cannot do.
        buildBvh(m);
        return m;
    });
}
static FaceInfo infoOf(const TopoDS_Face& f) {
    return guard("Face", [&] {
        FaceInfo r; BRepAdaptor_Surface a(f);
        std::tie(r.area, r.origin) = areaAndMiddle(f);
        switch (a.GetType()) { case GeomAbs_Plane: r.kind = "plane"; break; case GeomAbs_Cylinder: r.kind = "cylinder"; break; case GeomAbs_Sphere: r.kind = "sphere"; break; case GeomAbs_Cone: r.kind = "cone"; break; default: r.kind = "surface"; }
        if (a.GetType() == GeomAbs_Plane) {
            r.planar = true; gp_Ax3 p = a.Plane().Position(); gp_Dir n = p.Direct() ? p.Direction() : p.Direction().Reversed();
            if (f.Orientation() == TopAbs_REVERSED) n.Reverse();
            // Point the sketch X direction to world X if possible. This makes the sketch easy to read.
            gp_Dir x = std::fabs(n.X()) > 0.9 ? gp_Dir(0, 1, 0) : gp_Dir(1, 0, 0);
            gp_Vec xv = gp_Vec(x) - gp_Vec(n) * gp_Vec(x).Dot(gp_Vec(n));
            r.normal = v3(n.XYZ()); r.xdir = v3(gp_Dir(xv).XYZ());
        }
        return r;
    });
}
FaceInfo faceInfo(const TopoDS_Shape& s, int i) {
    TopTools_IndexedMapOfShape m; TopExp::MapShapes(s, TopAbs_FACE, m);
    if (i < 1 || i > m.Extent()) fail("The face does not exist");
    return infoOf(TopoDS::Face(m(i)));
}
static TopoDS_Shape subShape(const TopoDS_Shape& s, TopAbs_ShapeEnum kind, int i, const char* text) { TopTools_IndexedMapOfShape m; TopExp::MapShapes(s, kind, m); if (i < 1 || i > m.Extent()) fail(text); return m(i); }
TopoDS_Shape subFace(const TopoDS_Shape& s, int i) { return subShape(s, TopAbs_FACE, i, "The face does not exist"); }
TopoDS_Shape subEdge(const TopoDS_Shape& s, int i) { return subShape(s, TopAbs_EDGE, i, "The edge does not exist"); }
// The normal of a face at the middle of one of its edges
static gp_Vec normalAt(const TopoDS_Edge& e, const TopoDS_Face& f) {
    double a, b; Handle(Geom2d_Curve) c = BRep_Tool::CurveOnSurface(e, f, a, b); if (c.IsNull()) return {};
    const gp_Pnt2d q = c->Value((a + b) / 2); gp_Pnt p; gp_Vec u, v; BRepAdaptor_Surface(f).D1(q.X(), q.Y(), p, u, v);
    gp_Vec n = u.Crossed(v); return n.Magnitude() < 1e-12 ? gp_Vec() : n.Normalized();
}
std::vector<int> sharpEdges(const TopoDS_Shape& s, int face) {
    TopTools_IndexedMapOfShape faces, edges; TopExp::MapShapes(s, TopAbs_FACE, faces); TopExp::MapShapes(s, TopAbs_EDGE, edges);
    if (face < 0 || face > faces.Extent()) fail("The face does not exist");
    TopTools_IndexedDataMapOfShapeListOfShape near; TopExp::MapShapesAndAncestors(s, TopAbs_EDGE, TopAbs_FACE, near);
    TopTools_IndexedMapOfShape use; TopExp::MapShapes(face ? faces(face) : s, TopAbs_EDGE, use);
    return guard("Edges", [&] {
        std::vector<int> out;
        for (int i = 1; i <= use.Extent(); ++i) {
            const TopoDS_Edge& e = TopoDS::Edge(use(i)); if (BRep_Tool::Degenerated(e)) continue;
            const TopTools_ListOfShape& f = near.FindFromKey(e);
            if (f.Extent() != 2 || f.First().IsSame(f.Last())) continue;   // For example, the line where a cylinder closes
            const gp_Vec a = normalAt(e, TopoDS::Face(f.First())), b = normalAt(e, TopoDS::Face(f.Last()));
            if (a.Magnitude() > 0 && b.Magnitude() > 0 && a.Crossed(b).Magnitude() < 1e-3) continue;   // For example, the end of a fillet
            out.push_back(edges.FindIndex(e));
        }
        std::sort(out.begin(), out.end()); return out;
    });
}
std::vector<int> smoothChain(const TopoDS_Shape& s, const std::vector<int>& start) {
    TopTools_IndexedMapOfShape edges; TopExp::MapShapes(s, TopAbs_EDGE, edges); std::set<int> out;
    for (int i : start) { if (i < 1 || i > edges.Extent()) fail("The edge does not exist"); out.insert(i); }
    return guard("Edges", [&] {
        struct End { int edge; gp_Vec dir; };   // The direction goes from the corner into the edge.
        std::map<int, std::vector<End>> at; TopTools_IndexedMapOfShape corners;
        std::vector<int> all = sharpEdges(s); all.insert(all.end(), out.begin(), out.end()); std::sort(all.begin(), all.end()); all.erase(std::unique(all.begin(), all.end()), all.end());
        for (int i : all) {
            BRepAdaptor_Curve c(TopoDS::Edge(edges(i))); TopoDS_Vertex v[2]; TopExp::Vertices(TopoDS::Edge(edges(i)), v[0], v[1]);
            for (int k = 0; k < 2; ++k) if (!v[k].IsNull()) {
                gp_Pnt p; gp_Vec d; c.D1(k ? c.LastParameter() : c.FirstParameter(), p, d); if (d.Magnitude() < 1e-12) continue;
                at[corners.Add(v[k])].push_back({i, k ? -d.Normalized() : d.Normalized()});
            }
        }
        for (bool more = true; more;) {
            more = false;
            for (auto& [corner, ends] : at) for (auto& a : ends) if (out.count(a.edge)) for (auto& b : ends)
                if (!out.count(b.edge) && a.dir.Dot(b.dir) < -0.9994) { out.insert(b.edge); more = true; }   // 2 degrees
        }
        return std::vector<int>(out.begin(), out.end());
    });
}
std::vector<Vec3> roundCenters(const TopoDS_Shape& s, int i) {
    TopTools_IndexedMapOfShape m; TopExp::MapShapes(s, TopAbs_FACE, m);
    if (i < 1 || i > m.Extent()) fail("The face does not exist");
    return guard("Face", [&] {
        std::vector<Vec3> out; BRepAdaptor_Surface a(TopoDS::Face(m(i))); if (a.GetType() != GeomAbs_Plane) return out;
        for (TopExp_Explorer e(m(i), TopAbs_EDGE); e.More(); e.Next()) {
            if (BRep_Tool::Degenerated(TopoDS::Edge(e.Current()))) continue;
            BRepAdaptor_Curve c(TopoDS::Edge(e.Current())); if (c.GetType() != GeomAbs_Circle) continue;
            const Vec3 q = v3(c.Circle().Location().XYZ());
            if (std::none_of(out.begin(), out.end(), [&](const Vec3& o) { return std::hypot(o.x - q.x, o.y - q.y, o.z - q.z) < 1e-6; })) out.push_back(q);
        }
        return out;
    });
}
static Geometry projectOne(const TopoDS_Edge& edge, const gp_Ax3& ax) {
    return guard("Project", [&] {
        BRepAdaptor_Curve c(edge); double a = c.FirstParameter(), b = c.LastParameter();
        auto P = [&](const gp_Pnt& q) { gp_Vec v(ax.Location(), q); return V2{v.Dot(gp_Vec(ax.XDirection())), v.Dot(gp_Vec(ax.YDirection()))}; };
        Geometry g; V2 p = P(c.Value(a)), q = P(c.Value(b));
        if (c.GetType() == GeomAbs_Line) {
            g.type = std::hypot(p.x - q.x, p.y - q.y) < 1e-6 ? Geo::Point : Geo::Line; g.v[0] = p.x; g.v[1] = p.y; g.v[2] = q.x; g.v[3] = q.y;
            return g;
        }
        if (c.GetType() == GeomAbs_Circle && std::fabs(gp_Vec(c.Circle().Axis().Direction()).Dot(gp_Vec(ax.Direction()))) > 1 - 1e-9) {
            V2 o = P(c.Circle().Location()); g.v[0] = o.x; g.v[1] = o.y; g.v[2] = c.Circle().Radius();
            if (b - a > 2 * kPi - 1e-9) { g.type = Geo::Circle; return g; }
            bool same = gp_Vec(c.Circle().Axis().Direction()).Dot(gp_Vec(ax.Direction())) > 0; if (!same) std::swap(p, q);
            g.type = Geo::Arc; g.v[3] = std::atan2(p.y - o.y, p.x - o.x); g.v[4] = g.v[3] + (b - a); return g;
        }
        g.type = Geo::Spline; for (int k = 0; k <= 12; ++k) g.pts.push_back(P(c.Value(a + (b - a) * k / 12)));
        double L = 0; for (int k = 0; k < 12; ++k) L += std::hypot(g.pts[k + 1].x - g.pts[k].x, g.pts[k + 1].y - g.pts[k].y);
        if (L < 1e-6) fail("The edge is only a point on this plane");
        if (std::hypot(g.pts.front().x - g.pts.back().x, g.pts.front().y - g.pts.back().y) < L * 0.01 && c.GetType() == GeomAbs_Circle) {   // A circle from the side is a line.
            double far = 0; V2 e = p; for (auto k : g.pts) if (std::hypot(k.x - p.x, k.y - p.y) > far) { far = std::hypot(k.x - p.x, k.y - p.y); e = k; }
            if (std::fabs(L - 2 * far) < L * 0.02) { g.type = Geo::Line; g.pts.clear(); g.v[0] = p.x; g.v[1] = p.y; g.v[2] = e.x; g.v[3] = e.y; }
        }
        return g;
    });
}
Geometry projectEdge(const TopoDS_Shape& s, int i, const gp_Ax3& ax) {
    TopTools_IndexedMapOfShape m; TopExp::MapShapes(s, TopAbs_EDGE, m);
    if (i < 1 || i > m.Extent()) fail("The edge does not exist");
    return projectOne(TopoDS::Edge(m(i)), ax);
}
std::vector<Geometry> cutFace(const TopoDS_Shape& s, int i, const gp_Ax3& ax) {
    TopTools_IndexedMapOfShape m; TopExp::MapShapes(s, TopAbs_FACE, m); if (i < 1 || i > m.Extent()) fail("The face does not exist");
    std::vector<Geometry> out; const gp_Pln plane(ax);
    BRepAdaptor_Surface a(TopoDS::Face(m(i))); if (a.GetType() == GeomAbs_Plane && a.Plane().Axis().IsParallel(plane.Axis(), 1e-9)) return out;
    Bnd_Box box; BRepBndLib::Add(m(i), box); if (box.IsVoid() || box.IsOut(plane)) return out;
    return guard("The cut", [&] {
        BRepAlgoAPI_Section c(m(i), plane, false); c.Approximation(true); c.ComputePCurveOn1(false); c.Build(); if (!c.IsDone()) return out;
        for (TopExp_Explorer e(c.Shape(), TopAbs_EDGE); e.More(); e.Next()) {
            const TopoDS_Edge k = TopoDS::Edge(e.Current()); if (BRep_Tool::Degenerated(k)) continue;
            GProp_GProps q; BRepGProp::LinearProperties(k, q); if (q.Mass() < 1e-4) continue;
            Geometry g = projectOne(k, ax); if (g.type != Geo::Point) out.push_back(g);
        }
        return out;
    });
}
void alignTo(Geometry& g, const Geometry& old) {
    if (g.type != old.type || (g.type != Geo::Line && g.type != Geo::Spline)) return;
    const V2 a = g.at(Start), b = g.at(End); V2 c = old.at(Start), d = old.at(End); if (old.cut && old.pts.size() == 2) { c = old.pts[0]; d = old.pts[1]; }
    auto to = [](V2 p, V2 q) { return std::hypot(p.x - q.x, p.y - q.y); }; if (to(a, c) + to(b, d) <= to(a, d) + to(b, c)) return;
    if (g.type == Geo::Line) { g.v[0] = b.x; g.v[1] = b.y; g.v[2] = a.x; g.v[3] = a.y; } else std::reverse(g.pts.begin(), g.pts.end());
}
double farFrom(const Geometry& a, const Geometry& b) {
    if (a.type != b.type && !(b.cut && a.type == Geo::Circle && b.type == Geo::Arc)) return 1e300;
    auto to = [](V2 p, V2 q) { return std::hypot(p.x - q.x, p.y - q.y); };
    if (a.type == Geo::Circle || b.cut) if (a.type != Geo::Line && a.type != Geo::Spline) return to(a.at(Center), b.at(Center)) + std::fabs(a.v[2] - b.v[2]);
    V2 c = b.at(Start), d = b.at(End); if (b.cut && b.pts.size() == 2) { c = b.pts[0]; d = b.pts[1]; }
    double r = std::min(to(a.at(Start), c) + to(a.at(End), d), to(a.at(Start), d) + to(a.at(End), c));
    if (a.type == Geo::Arc) r += to(a.at(Center), b.at(Center)); if (a.type == Geo::Spline && a.pts.size() == b.pts.size() && !a.pts.empty()) r += to(a.pts[a.pts.size() / 2], b.pts[b.pts.size() / 2]);
    return r;
}
std::vector<std::pair<int, Geometry>> projectEdges(const TopoDS_Shape& s, const gp_Ax3& ax, bool onPlane) {
    TopTools_IndexedMapOfShape m; TopExp::MapShapes(s, TopAbs_EDGE, m); TopTools_IndexedDataMapOfShapeListOfShape near; TopExp::MapShapesAndAncestors(s, TopAbs_EDGE, TopAbs_FACE, near);
    std::vector<std::pair<int, Geometry>> out;
    for (int i = 1; i <= m.Extent(); ++i) {
        const TopoDS_Edge& e = TopoDS::Edge(m(i)); if (BRep_Tool::Degenerated(e)) continue;
        if (const TopTools_ListOfShape& f = near.FindFromKey(e); !onPlane && f.Extent() == 2 && f.First().IsSame(f.Last())) continue;   // The line where a cylinder closes is not an edge for the user.
        try {
            if (onPlane) {
                BRepAdaptor_Curve c(e); const double a = c.FirstParameter(), b = c.LastParameter(); bool on = true;
                for (int k = 0; k <= 4 && on; ++k) on = std::fabs(gp_Vec(ax.Location(), c.Value(a + (b - a) * k / 4)).Dot(gp_Vec(ax.Direction()))) < 1e-4;
                if (!on) continue;
            }
            out.push_back({i, projectOne(e, ax)});
        } catch (const std::exception&) {} catch (const Standard_Failure&) {}   // This edge is only a point on the plane.
    }
    return out;
}
Sketch faceDrawing(const TopoDS_Shape& s, int face) {
    const FaceInfo q = faceInfo(s, face); if (!q.planar) fail("Select a flat face");
    return guard("The drawing of the face", [&] {
        const gp_Ax3 ax(gp_Pnt(q.origin.x, q.origin.y, q.origin.z), gp_Dir(q.normal.x, q.normal.y, q.normal.z), gp_Dir(q.xdir.x, q.xdir.y, q.xdir.z)); TopTools_IndexedMapOfShape f, all, own; TopExp::MapShapes(s, TopAbs_FACE, f); TopExp::MapShapes(s, TopAbs_EDGE, all); TopExp::MapShapes(f(face), TopAbs_EDGE, own); Sketch k;
        for (int i = 1; i <= own.Extent(); ++i) {
            const TopoDS_Edge e = TopoDS::Edge(own(i)); if (BRep_Tool::Degenerated(e)) continue;
            Geometry g = projectEdge(s, all.FindIndex(e), ax);
            if (g.type == Geo::Spline) {   // The points are so near that the straight pieces between them are less than 0.005 mm from the curve.
                BRepAdaptor_Curve c(e); GCPnts_QuasiUniformDeflection d(c, 0.005); if (!d.IsDone()) fail("A curve of the face is not correct");
                g.outline.clear(); std::vector<V2> p; for (int n = 1; n <= d.NbPoints(); ++n) { gp_Vec v(ax.Location(), d.Value(n)); p.push_back({v.Dot(gp_Vec(ax.XDirection())), v.Dot(gp_Vec(ax.YDirection()))}); }
                for (size_t n = 1; n < p.size(); ++n) k.addLine(p[n - 1], p[n]);
                continue;
            }
            g.id = k.nextId++; k.geos.push_back(g);
        }
        return k;
    });
}
#ifdef VRCAD_STEP
// Adds the colors to a STEP file. The full color module of OpenCASCADE needs its viewer libraries, which are large.
static bool colorStep(const std::string& path, const std::vector<std::string>& perSolid) {
    std::ifstream in(path, std::ios::binary); std::string d((std::istreambuf_iterator<char>(in)), {}); in.close();
    std::vector<long> solids; long last = 0, context = 0; size_t end = d.rfind("ENDSEC;"); if (end == std::string::npos) return false;
    for (size_t at = d.find("\n#"); at != std::string::npos; at = d.find("\n#", at + 1)) {
        const long n = std::strtol(d.c_str() + at + 2, nullptr, 10); last = std::max(last, n); size_t q = d.find('=', at); if (q == std::string::npos) break; q = d.find_first_not_of(" \r\n", q + 1); if (q == std::string::npos) break;
        if (d.compare(q, 19, "MANIFOLD_SOLID_BREP") == 0 || d.compare(q, 16, "BREP_WITH_VOIDS(") == 0) solids.push_back(n);
        if (!context && d[q] == '(' && d.find("GEOMETRIC_REPRESENTATION_CONTEXT", q) < d.find(';', q)) context = n;
    }
    if (solids.size() != perSolid.size() || !context) return true;   // The file is correct without colors.
    std::string o, items; char b[600];
    for (size_t i = 0; i < solids.size(); ++i) if (!perSolid[i].empty()) {
        double c[3]; for (size_t k = 0; k < 3; ++k) c[k] = std::stoi(perSolid[i].substr(1 + 2 * k, 2), nullptr, 16) / 255.0;
        const long n = last + 1; last += 8;
        std::snprintf(b, sizeof b, "#%ld=COLOUR_RGB('',%.6f,%.6f,%.6f);\n#%ld=FILL_AREA_STYLE_COLOUR('',#%ld);\n#%ld=FILL_AREA_STYLE('',(#%ld));\n#%ld=SURFACE_STYLE_FILL_AREA(#%ld);\n#%ld=SURFACE_SIDE_STYLE('',(#%ld));\n#%ld=SURFACE_STYLE_USAGE(.BOTH.,#%ld);\n#%ld=PRESENTATION_STYLE_ASSIGNMENT((#%ld));\n#%ld=STYLED_ITEM('color',(#%ld),#%ld);\n",
            n, c[0], c[1], c[2], n + 1, n, n + 2, n + 1, n + 3, n + 2, n + 4, n + 3, n + 5, n + 4, n + 6, n + 5, n + 7, n + 6, solids[i]);
        o += b; items += (items.empty() ? "#" : ",#") + std::to_string(n + 7);
    }
    o += "#" + std::to_string(last + 1) + "=MECHANICAL_DESIGN_GEOMETRIC_PRESENTATION_REPRESENTATION('',(" + items + "),#" + std::to_string(context) + ");\n";
    d.insert(end, o); std::ofstream f(path, std::ios::binary); f.write(d.data(), (std::streamsize)d.size()); f.flush(); return (bool)f;
}
#endif
bool writeStep(const std::vector<std::pair<std::string, TopoDS_Shape>>& v, const std::string& path, const std::vector<std::string>& colors) {
#ifdef VRCAD_STEP
    return guard("STEP export", [&] {
        STEPControl_Writer w; Interface_Static::SetCVal("write.step.unit", "MM"); std::vector<std::string> solid; bool any = false;
        for (size_t i = 0; i < v.size(); ++i) {
            std::string name; for (char c : v[i].first) name += (unsigned char)c < 32 || (unsigned char)c > 126 || c == '\'' || c == '\\' ? '_' : c;
            Interface_Static::SetCVal("write.step.product.name", name.c_str());
            if (w.Transfer(v[i].second, STEPControl_AsIs) != IFSelect_RetDone) return false;
            const std::string c = i < colors.size() ? colors[i] : ""; any |= !c.empty(); for (TopExp_Explorer e(v[i].second, TopAbs_SOLID); e.More(); e.Next()) solid.push_back(c);
        }
        return w.Write(path.c_str()) == IFSelect_RetDone && (!any || colorStep(path, solid));
    });
#else
    (void)v; (void)path; (void)colors; fail("This build has no STEP export");
#endif
}
}
