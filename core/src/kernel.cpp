// SPDX-License-Identifier: LGPL-2.1-or-later
#include "kernel.h"
#include "spline.h"
#include <BOPAlgo_ArgumentAnalyzer.hxx>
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
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepClass_FaceClassifier.hxx>
#include <BRepFilletAPI_MakeChamfer.hxx>
#include <BRepFilletAPI_MakeFillet.hxx>
#include <BRepGProp.hxx>
#include <BRepLib.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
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
#include <Poly_PolygonOnTriangulation.hxx>
#include <Poly_Triangulation.hxx>
#include <ShapeAnalysis_FreeBounds.hxx>
#include <ShapeFix_Shape.hxx>
#include <ShapeUpgrade_UnifySameDomain.hxx>
#include <Standard_Failure.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <TColgp_HArray1OfPnt.hxx>
#include <gp_Elips.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_HSequenceOfShape.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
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
namespace vrcad {
namespace {
constexpr double kPi = 3.14159265358979323846;
[[noreturn]] void fail(const std::string& t) { throw KernelError{t}; }
template<class F> auto guard(const char* what, F f) -> decltype(f()) {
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
Handle(TopTools_HSequenceOfShape) connect(const Sketch& s, const gp_Ax3& ax) {
    auto P = [&](V2 p) { return gp_Pnt(ax.Location().XYZ() + ax.XDirection().XYZ() * p.x + ax.YDirection().XYZ() * p.y); };
    Handle(TopTools_HSequenceOfShape) wires = new TopTools_HSequenceOfShape;
    // The two ends of each open curve. pair is the end that continues the line there.
    struct Tip { V2 p; int pair = -1; };
    std::vector<TopoDS_Edge> open; std::vector<int> ids; std::vector<Tip> ends; bool any = false;
    for (auto& g : s.geos) {
        if (g.construction || g.type == Geo::Point) continue;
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
            m = BRepBuilderAPI_MakeEdge(gp_Elips(gp_Ax2(P(o), ax.Direction(), gp_Dir(gp_Vec(P(o), P(a)))), r, q));
        } else {
            gp_Circ c(gp_Ax2(P(g.at(Center)), ax.Direction(), ax.XDirection()), g.v[2]);
            m = g.type == Geo::Circle ? BRepBuilderAPI_MakeEdge(c) : BRepBuilderAPI_MakeEdge(c, g.v[3], g.v[4]);
        }
        if (!m.IsDone()) fail("A sketch curve is not correct");
        any = true; V2 p = g.type == Geo::Spline ? g.pts.front() : g.at(Start), q = g.type == Geo::Spline ? g.pts.back() : g.at(End);
        if (g.type == Geo::Circle || g.type == Geo::Ellipse || std::hypot(p.x - q.x, p.y - q.y) < 1e-5) { wires->Append(BRepBuilderAPI_MakeWire(m.Edge()).Wire()); continue; }
        open.push_back(m.Edge()); ids.push_back(g.id); ends.push_back({p}); ends.push_back({q});
    }
    if (!any) fail("The sketch has no curves");
    // More than two curves can end at one point, for example at the common corner of two boxes. Then the constraints
    // tell which curves continue. Without this, the closed shapes are not correct.
    auto endOf = [&](Ref r) {
        for (size_t i = 0; i < ids.size(); ++i) if (ids[i] == r.geo) { int n = (int)s.geo(r.geo)->pts.size(); return r.pos == Start || r.pos == Knot ? (int)(2 * i) : r.pos == End || (n && r.pos == Knot + n - 1) ? (int)(2 * i + 1) : -1; }
        return -1;
    };
    auto link = [&](int a, int b) {
        if (a < 0 || b < 0 || a / 2 == b / 2 || ends[a].pair >= 0 || ends[b].pair >= 0 || std::hypot(ends[a].p.x - ends[b].p.x, ends[a].p.y - ends[b].p.y) > 1e-4) return;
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
    Loop(const TopoDS_Wire& wire, const TopoDS_Face& face) : w(wire), f(face), a(area(face)) {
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
TopoDS_Shape flat(const TopoDS_Shape& a, const TopoDS_Shape& b, char op) {   // A boolean operation for two flat shapes
    BRepAlgoAPI_Fuse f; BRepAlgoAPI_Common c; BRepAlgoAPI_Cut d; BRepAlgoAPI_BooleanOperation* o = op == '&' ? (BRepAlgoAPI_BooleanOperation*)&c : op == '-' ? (BRepAlgoAPI_BooleanOperation*)&d : &f;
    TopTools_ListOfShape x, y; x.Append(a); y.Append(b); o->SetArguments(x); o->SetTools(y); o->SetNonDestructive(true); o->SetFuzzyValue(1e-6); o->Build();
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
            // A line that crosses itself can have a total area of zero, for example the shape of an 8. OpenCASCADE stops the app if it examines such a face.
            BRepBuilderAPI_MakeFace flat(plane, w, false); GProp_GProps length; BRepGProp::LinearProperties(w, length);
            if (flat.IsDone() && area(flat.Face()) < 1e-5 * length.Mass()) fail("The sketch curves cross each other");
            BRepBuilderAPI_MakeFace m(plane, w, true);
            if (!m.IsDone()) { ++open; continue; }
            loops.push_back({w, m.Face()});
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
                    for (auto* l : {&a, &b}) if (!BRepCheck_Analyzer(l->f).IsValid()) fail("The sketch curves cross each other");
                    const double c = area(flat(a.f, b.f, '&')); in = c > (1 - 1e-6) * b.a;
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
            BRepBuilderAPI_MakeFace m(loops[i].f);
            for (size_t j = i + 1; j < loops.size(); ++j) if (loops[j].depth == loops[i].depth + 1 && loops[j].parent == (int)i) {
                TopoDS_Wire h = BRepTools::OuterWire(loops[j].f);
                m.Add(TopoDS::Wire(h.Reversed()));
            }
            TopoDS_Face f = m.Face();
            if (BRepCheck_Analyzer(f).IsValid()) { faces.push_back(f); continue; }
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
TopoDS_Shape sketchWire(const Sketch& s, const gp_Ax3& ax) {
    return guard("The path", [&]() -> TopoDS_Shape {
        auto w = connect(s, ax);
        if (w->Length() != 1) fail("The path must be one connected line");
        return w->Value(1);
    });
}
std::vector<gp_Trsf> alongPath(const TopoDS_Shape& path, const gp_Dir& normal, const