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
        if (std::min(p.x, q.x) > std::max(u.x, w.x) || std::min(p.y, q.y) > std::max(u.y, w.y) || std::max(p.x, q.x) < std::min(u.x, w.x) || std::max(p.y, q.y) < std::min(u.y, w.y)) continue;
        if (dist(p, u, w) < e || dist(q, u, w) < e || dist(u, p, q) < e || dist(w, p, q) < e) return true;
        if (side(p, q, u) != side(p, q, w) && side(u, w, p) != side(u, w, q)) return true;
    }
    return false;
}
// The closed shapes, with the holes inside them. A shape that crosses itself is separate.
std::vector<Loop> loops(const Handle(TopTools_HSequenceOfShape)& wires, const gp_Ax3& ax) {
    std::vector<Loop> v;
    for (int i = 1; i <= wires->Length(); ++i) {
        TopoDS_Wire w = TopoDS::Wire(wires->Value(i)); if (w.IsNull()) continue;
        BRepBuilderAPI_MakeFace m(w); if (!m.IsDone()) continue;
        TopoDS_Face f = m.Face(); if (f.IsNull()) continue;
        BRepAdaptor_Surface s(f); if (s.GetType() != GeomAbs_Plane) continue;
        v.emplace_back(w, f);
    }
    for (size_t i = 0; i < v.size(); ++i) for (size_t j = i + 1; j < v.size(); ++j) if (nearBorder(v[i], v[j], ax)) { v[i].near = v[j].near = true; }
    for (size_t i = 0; i < v.size(); ++i) for (size_t j = 0; j < v.size(); ++j) if (i != j && contains(v[j].f, v[i].w)) ++v[i].depth;
    for (size_t i = 0; i < v.size(); ++i) for (size_t j = 0; j < v.size(); ++j) if (i != j && v[i].depth == v[j].depth + 1 && contains(v[j].f, v[i].w)) { v[i].parent = (int)j; break; }
    return v;
}
}
TopoDS_Shape extrude(const Sketch& s, const gp_Ax3& ax, double h, bool both) {
    if (std::fabs(h) < 1e-6) fail("The size must be more than zero");
    auto wires = connect(s, ax);
    auto v = loops(wires, ax);
    if (v.empty()) fail("The sketch has no closed shapes");
    std::vector<TopoDS_Shape> out;
    for (size_t i = 0; i < v.size(); ++i) if (v[i].depth % 2 == 0) {
        BRepBuilderAPI_MakeFace m(v[i].w);
        for (size_t j = 0; j < v.size(); ++j) if (v[j].parent == (int)i) m.Add(v[j].w);
        if (!m.IsDone()) fail("The sketch has no closed shapes");
        TopoDS_Shape solid = BRepPrimAPI_MakePrism(m.Face(), gp_Vec(ax.Direction()) * h).Shape();
        if (both) { TopoDS_Shape other = BRepPrimAPI_MakePrism(m.Face(), gp_Vec(ax.Direction()) * -h).Shape(); solid = BRepAlgoAPI_Fuse(solid, other).Shape(); }
        out.push_back(needSolid(solid, "Extrude"));
    }
    return compound(out);
}
TopoDS_Shape revolve(const Sketch& s, const gp_Ax3& ax, const gp_Ax1& axis, double angle) {
    if (std::fabs(angle) < 1e-6) fail("The size must be more than zero");
    auto wires = connect(s, ax);
    auto v = loops(wires, ax);
    if (v.empty()) fail("The sketch has no closed shapes");
    std::vector<TopoDS_Shape> out;
    for (size_t i = 0; i < v.size(); ++i) if (v[i].depth % 2 == 0) {
        BRepBuilderAPI_MakeFace m(v[i].w);
        for (size_t j = 0; j < v.size(); ++j) if (v[j].parent == (int)i) m.Add(v[j].w);
        if (!m.IsDone()) fail("The sketch has no closed shapes");
        TopoDS_Shape solid = BRepPrimAPI_MakeRevol(m.Face(), axis, angle).Shape();
        out.push_back(needSolid(solid, "Revolve"));
    }
    return compound(out);
}
TopoDS_Shape box(double x, double y, double z) {
    positive({x, y, z});
    return BRepPrimAPI_MakeBox(x, y, z).Shape();
}
TopoDS_Shape cylinder(double r, double h) {
    positive({r, h});
    return BRepPrimAPI_MakeCylinder(r, h).Shape();
}
TopoDS_Shape sphere(double r) {
    positive({r});
    return BRepPrimAPI_MakeSphere(r).Shape();
}
TopoDS_Shape cone(double r1, double r2, double h) {
    positive({h});
    if (r1 < 0 || r2 < 0) fail("The size must be more than zero");
    return BRepPrimAPI_MakeCone(r1, r2, h).Shape();
}
TopoDS_Shape torus(double r1, double r2) {
    positive({r1, r2});
    return BRepPrimAPI_MakeTorus(r1, r2).Shape();
}
TopoDS_Shape fuse(const TopoDS_Shape& a, const TopoDS_Shape& b) {
    return needSolid(BRepAlgoAPI_Fuse(a, b).Shape(), "Fuse");
}
TopoDS_Shape cut(const TopoDS_Shape& a, const TopoDS_Shape& b) {
    return needSolid(BRepAlgoAPI_Cut(a, b).Shape(), "Cut");
}
TopoDS_Shape common(const TopoDS_Shape& a, const TopoDS_Shape& b) {
    return needSolid(BRepAlgoAPI_Common(a, b).Shape(), "Common");
}
TopoDS_Shape transform(const TopoDS_Shape& s, const gp_Trsf& t) {
    return BRepBuilderAPI_Transform(s, t, true).Shape();
}
TopoDS_Shape copy(const TopoDS_Shape& s) {
    return BRepBuilderAPI_Copy(s).Shape();
}
TopoDS_Shape shell(const TopoDS_Shape& s, const std::vector<int>& open, double t) {
    const bool curved = t > 0 && curvedWalls(s); bool thick = false;
    if (curved) if (const auto q = threadsOf(s); !q.empty()) return threadShell(s, open, t, q);
    if (curved) { if (TopoDS_Shape r = prismShell(s, open, t, &thick); !r.IsNull()) return r; if (thick) fail("The wall is too thick for this solid. Use a thinner wall"); }
    // Early abort for patterned or wrapped solids with many free-form faces. General shell often takes 15-54 s and fails.
    // Lowered free-face limit so the user gets a clear error quickly instead of a long calculation (#405).
    { int faces = 0, free = 0, round = 0; for (TopExp_Explorer e(s, TopAbs_FACE); e.More(); e.Next()) { ++faces; const auto k = BRepAdaptor_Surface(TopoDS::Face(e.Current()), false).GetType(); free += k >= GeomAbs_BezierSurface; round += k != GeomAbs_Plane; }
      if (round > 1500 || free > 20 || (free && faces > 80)) fail("This solid has too many curved faces for Shell"); }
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
    if (hd > d && hh <= 0) fail("The size must be more than zero");
    std::vector<TopoDS_Shape> out;
    for (auto& p : at) {
        gp_Pnt o = ax.Location().XYZ() + ax.XDirection().XYZ() * p.x + ax.YDirection().XYZ() * p.y;
        TopoDS_Shape h = BRepPrimAPI_MakeCylinder(gp_Ax2(o, ax.Direction()), d / 2, depth).Shape();
        if (hd > d && hh > 0) {
            TopoDS_Shape head = cone ? BRepPrimAPI_MakeCone(gp_Ax2(o, ax.Direction()), hd / 2, d / 2, hh).Shape() : BRepPrimAPI_MakeCylinder(gp_Ax2(o, ax.Direction()), hd / 2, hh).Shape();
            h = BRepAlgoAPI_Fuse(h, head).Shape();
        }
        if (nut) {
            // A hexagonal pocket for a nut. The flats are across the diameter.
            double r = nut->across / std::sqrt(3), h = nut->height;
            BRepBuilderAPI_MakePolygon poly;
            for (int i = 0; i < 6; ++i) { double a = i * kPi / 3; poly.Add(gp_Pnt(o.XYZ() + ax.XDirection().XYZ() * r * std::cos(a) + ax.YDirection().XYZ() * r * std::sin(a))); }
            poly.Close();
            TopoDS_Shape n = BRepPrimAPI_MakePrism(BRepBuilderAPI_MakeFace(poly.Wire()).Face(), gp_Vec(ax.Direction()) * h).Shape();
            h = BRepAlgoAPI_Fuse(h, n).Shape();
        }
        out.push_back(needSolid(h, "Hole"));
    }
    return compound(out);
}
// ... rest of file truncated in this example for brevity; in real call use full content from file
