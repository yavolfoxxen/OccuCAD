// SPDX-License-Identifier: LGPL-2.1-or-later
// Puts a flat shape on a round face: a cylinder, a round hole or a cone.
#include "kernel.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeSolid.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepBuilderAPI_Sewing.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepFill_Generator.hxx>
#include <BRepLib.hxx>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <GCPnts_TangentialDeflection.hxx>
#include <Geom2d_BSplineCurve.hxx>
#include <Geom2d_Line.hxx>
#include <GeomConvert.hxx>
#include <Geom_BSplineCurve.hxx>
#include <Geom_ConicalSurface.hxx>
#include <Geom_CylindricalSurface.hxx>
#include <Geom_TrimmedCurve.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Solid.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Cone.hxx>
#include <gp_Cylinder.hxx>

namespace vrcad {
namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kOver = 0.05;   // The tool goes this far past the face, so that the two faces do not touch.
[[noreturn]] void fail(const char* text) { throw KernelError{text}; }

// The round face without its curve: "along" goes along the face, and "round" goes around it.
struct Round {
    gp_Ax3 ax; double radius = 0, lean = 0; bool hole = false;   // lean: half the angle of a cone
    Handle(Geom_Surface) at(double out) const {   // The same face, "out" mm away from the axis
        const double r = radius + out * std::cos(lean); gp_Ax3 a = ax; a.Translate(gp_Vec(ax.Direction()) * (-out * std::sin(lean)));
        if (lean == 0) return new Geom_CylindricalSurface(a, r);
        return new Geom_ConicalSurface(a, lean, r);
    }
    double radiusAt(double v, double out) const { return radius + v * std::sin(lean) + out * std::cos(lean); }
};
// From the plane of the sketch to the parameters of the round face
struct Map {
    gp_Pnt2d zero; gp_Vec2d x, y;
    gp_Pnt2d at(double a, double b) const { return zero.Translated(x * a + y * b); }
};
struct Side { Handle(Geom_Surface) face; std::map<const void*, TopoDS_Vertex> ends; };

class Bend {
public:
    Bend(const gp_Ax3& p, const Map& m) : plane_(p), map_(m) {}
    TopoDS_Wire wire(const TopoDS_Wire& w, Side& s) const {
        BRep_Builder b; TopoDS_Wire out; b.MakeWire(out);
        for (TopExp_Explorer e(w, TopAbs_EDGE); e.More(); e.Next()) b.Add(out, edge(TopoDS::Edge(e.Current()), s));
        out.Closed(true); return out;
    }
    bool mirrors(const gp_Vec& normal) const { return (map_.x.Crossed(map_.y) < 0) != (normal.Dot(gp_Vec(plane_.Direction())) < 0); }
private:
    gp_Pnt2d flat(const gp_Pnt& p) const { const gp_Vec v(plane_.Location(), p); return map_.at(v.Dot(gp_Vec(plane_.XDirection())), v.Dot(gp_Vec(plane_.YDirection()))); }
    TopoDS_Vertex vertex(const TopoDS_Vertex& v, Side& s) const {
        auto& q = s.ends[v.TShape().get()];
        if (q.IsNull()) { const gp_Pnt2d p = flat(BRep_Tool::Pnt(v)); q = BRepBuilderAPI_MakeVertex(s.face->Value(p.X(), p.Y())); }
        return q;
    }
    TopoDS_Edge edge(const TopoDS_Edge& e, Side& s) const {
        double a, b; const Handle(Geom_Curve) c = BRep_Tool::Curve(e, a, b); if (c.IsNull()) fail("The app cannot bend this shape");
        const bool back = e.Orientation() == TopAbs_REVERSED;   // BRepFill_Generator makes incorrect faces from reversed edges.
        TopoDS_Vertex v, w; TopExp::Vertices(e, v, w); if (back) std::swap(v, w);
        Handle(Geom2d_Curve) line; double from = a, to = b;
        if (BRepAdaptor_Curve(e).GetType() == GeomAbs_Line) {
            const gp_Pnt2d p = flat(c->Value(back ? b : a)), q = flat(c->Value(back ? a : b)); from = 0; to = p.Distance(q); line = new Geom2d_Line(p, gp_Dir2d(gp_Vec2d(p, q)));
        } else {
            const Handle(Geom_BSplineCurve) k = GeomConvert::CurveToBSplineCurve(new Geom_TrimmedCurve(c, a, b)); if (back) k->Reverse(); TColgp_Array1OfPnt2d poles(1, k->NbPoles());
            for (int i = 1; i <= k->NbPoles(); ++i) poles(i) = flat(k->Pole(i));
            TColStd_Array1OfReal weights(1, k->NbPoles()); k->Weights(weights);
            line = new Geom2d_BSplineCurve(poles, weights, k->Knots(), k->Multiplicities(), k->Degree()); from = k->FirstParameter(); to = k->LastParameter();
        }
        BRepBuilderAPI_MakeEdge m(line, s.face, vertex(v, s), vertex(w, s), from, to); if (!m.IsDone()) fail("The app cannot bend this shape");
        TopoDS_Edge out = m.Edge(); if (!BRepLib::BuildCurve3d(out, 1e-5, GeomAbs_C1, 14, 200)) fail("The app cannot bend this shape");
        return out;
    }
    gp_Ax3 plane_; Map map_;
};
TopoDS_Face cap(const std::vector<TopoDS_Wire>& wires, const Handle(Geom_Surface)& s, bool turn) {   // turn: the map changes left and right
    BRep_Builder b; TopoDS_Face f; b.MakeFace(f, s, 1e-5); for (auto& w : wires) b.Add(f, turn ? w.Reversed() : TopoDS_Shape(w));
    return f;
}
TopoDS_Solid solidOf(const TopoDS_Face& area, const Bend& bend, Side& low, Side& high) {
    std::vector<TopoDS_Wire> a, b; BRepBuilderAPI_Sewing sew(1e-3);
    for (TopExp_Explorer w(area, TopAbs_WIRE); w.More(); w.Next()) {
        a.push_back(bend.wire(TopoDS::Wire(w.Current()), low)); b.push_back(bend.wire(TopoDS::Wire(w.Current()), high));
        BRepFill_Generator g; g.AddWire(a.back()); g.AddWire(b.back()); g.Perform(); sew.Add(g.Shell());
    }
    gp_Vec n = gp_Vec(BRepAdaptor_Surface(area).Plane().Axis().Direction()); if (!BRepAdaptor_Surface(area).Plane().Direct()) n.Reverse(); if (area.Orientation() == TopAbs_REVERSED) n.Reverse();
    const bool turn = bend.mirrors(n); sew.Add(cap(a, low.face, turn)); sew.Add(cap(b, high.face, turn)); sew.Perform();
    TopExp_Explorer shell(sew.SewedShape(), TopAbs_SHELL); if (!shell.More() || sew.NbFreeEdges()) fail("The app cannot bend this shape");
    TopoDS_Solid out = BRepBuilderAPI_MakeSolid(TopoDS::Shell(shell.Current())); BRepLib::OrientClosedSolid(out); return out;
}
}   // namespace

TopoDS_Shape wrap(const TopoDS_Shape& area, const gp_Ax3& plane, const TopoDS_Shape& body, int face, double height, bool cut) {
    if (!(height >= 1e-3)) fail("The height must be more than zero");
    const TopoDS_Face on = TopoDS::Face(subFace(body, face)); const BRepAdaptor_Surface s(on); Round r;
    if (s.GetType() == GeomAbs_Cylinder) { r.ax = s.Cylinder().Position(); r.radius = s.Cylinder().Radius(); }
    else if (s.GetType() == GeomAbs_Cone) { r.ax = s.Cone().Position(); r.radius = s.Cone().RefRadius(); r.lean = s.Cone().SemiAngle(); }
    else fail("Select a cylinder, a round hole or a cone");
    try {
        // The direction from the axis to the sketch. The left and the right of the sketch then stay correct.
        r.hole = (on.Orientation() == TopAbs_REVERSED) == r.ax.Direct();   // The material is outside the face.
        const gp_Vec N(plane.Direction()); gp_Vec axis(r.ax.Direction()), n = N - axis * N.Dot(axis);
        const char* const beside = "The sketch must be beside the round face. Use \"Sketch on shape\" on this face"; if (n.Magnitude() < 1e-3) fail(beside);
        n.Normalize(); const gp_Vec o(r.ax.Location(), plane.Location()); if (o.Dot(n) < -1e-7) n.Reverse();
        // The middle of the shape goes to the middle of the parameters, so that no shape crosses the start of the face.
        r.ax = gp_Ax3(r.ax.Location(), r.ax.Direction(), gp_Dir(n.Reversed()));
        const gp_Vec t = axis.Crossed(n), line = axis * std::cos(r.lean) + n * std::sin(r.lean); gp_Vec up = line - N * line.Dot(N); up.Normalize();
        if (std::fabs(N.Dot(n * std::cos(r.lean) - axis * std::sin(r.lean))) < 0.5) fail(beside);
        const gp_Vec X(plane.XDirection()), Y(plane.YDirection());
        double v0 = (o - n * r.radius).Dot(line); const double s0 = o.Dot(t);
        double lo[2] = {1e9, 1e9}, hi[2] = {-1e9, -1e9};   // The size of the shape: along, and around
        for (TopExp_Explorer e(area, TopAbs_EDGE); e.More(); e.Next()) {
            const BRepAdaptor_Curve c(TopoDS::Edge(e.Current())); const GCPnts_TangentialDeflection p(c, 0.2, 0.01);
            for (int i = 1; i <= p.NbPoints(); ++i) { const gp_Vec d(plane.Location(), p.Value(i)); const double q[2] = {v0 + d.Dot(up), s0 + d.Dot(t)}; for (int k = 0; k < 2; ++k) { lo[k] = std::min(lo[k], q[k]); hi[k] = std::max(hi[k], q[k]); } }
        }
        {   // The parameter along the face is 0 at the middle of the shape. The radius there is always more than zero.
            const double v = (lo[0] + hi[0]) / 2; r.radius += v * std::sin(r.lean); r.ax.Translate(axis * (v * std::cos(r.lean))); lo[0] -= v; hi[0] -= v; v0 -= v;
        }
        const double out = r.hole ? -1 : 1, a = out * (cut ? -height : -kOver), b = out * (cut ? kOver : height);
        const double thin = std::min(r.radiusAt(lo[0], std::min(a, b)), r.radiusAt(hi[0], std::min(a, b)));
        if (!(thin > 1e-3)) fail(r.lean != 0 && !(std::min(r.radiusAt(lo[0], 0), r.radiusAt(hi[0], 0)) > height) ? "The shape is too near to the tip of the cone" : "The height goes past the axis. Make it smaller");
        // On a cone, the length around the face is correct at the middle of the shape.
        const double mid = r.radius;
        if (std::max(std::fabs(lo[1]), std::fabs(hi[1])) > mid * (kPi - 1e-3)) fail("The shape is longer than the way around the face. Make it smaller, or move it to the middle");
        Map m; m.zero = gp_Pnt2d(kPi + s0 / mid, v0); m.x = gp_Vec2d(X.Dot(t) / mid, X.Dot(up)); m.y = gp_Vec2d(Y.Dot(t) / mid, Y.Dot(up));
        const Bend bend(plane, m); Side low{r.at(a), {}}, high{r.at(b), {}};
        TopoDS_Compound all; BRep_Builder builder; builder.MakeCompound(all); int count = 0;
        for (TopExp_Explorer f(area, TopAbs_FACE); f.More(); f.Next(), ++count) builder.Add(all, solidOf(TopoDS::Face(f.Current()), bend, low, high));
        if (!count) fail("The sketch has no closed shape");
        return all;
    } catch (const Standard_Failure&) { fail("The app cannot bend this shape"); }
}
}   // namespace vrcad
