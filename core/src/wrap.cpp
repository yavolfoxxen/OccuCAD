// SPDX-License-Identifier: LGPL-2.1-or-later
// Puts a flat shape, or a pattern of shapes, on a round face: a cylinder, a round hole or a cone.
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
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakeRevol.hxx>
#include <BRepTools_WireExplorer.hxx>
#include <GProp_GProps.hxx>
#include <Geom2dAdaptor_Curve.hxx>
#include <Geom2dConvert.hxx>
#include <Geom2d_TrimmedCurve.hxx>
#include <ShapeFix_Face.hxx>
#include <ShapeUpgrade_UnifySameDomain.hxx>
#include <gp_Pln.hxx>
#include <BRepBuilderAPI_Sewing.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepFill.hxx>
#include <BRepFill_Generator.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <gp_Circ.hxx>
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
// One end of the solid. Its shape can be smaller: each point goes to "centre" by the factor "size".
struct Side { Handle(Geom_Surface) face; std::map<const void*, TopoDS_Vertex> ends; gp_Pnt2d centre; double size = 1; };

class Bend {
public:
    gp_Pnt2d flat(const gp_Pnt& p) const { const gp_Vec v(plane_.Location(), p); return map_.at(v.Dot(gp_Vec(plane_.XDirection())), v.Dot(gp_Vec(plane_.YDirection()))); }
    Bend(const gp_Ax3& p, const Map& m) : plane_(p), map_(m) {}
    TopoDS_Wire wire(const TopoDS_Wire& w, Side& s) const {
        BRep_Builder b; TopoDS_Wire out; b.MakeWire(out);
        for (TopExp_Explorer e(w, TopAbs_EDGE); e.More(); e.Next()) b.Add(out, edge(TopoDS::Edge(e.Current()), s));
        out.Closed(true); return out;
    }
    bool mirrors(const gp_Vec& normal) const { return (map_.x.Crossed(map_.y) < 0) != (normal.Dot(gp_Vec(plane_.Direction())) < 0); }
private:
    gp_Pnt2d flat(const gp_Pnt& p, const Side& s) const { const gp_Pnt2d q = flat(p); return s.size == 1 ? q : s.centre.Translated(gp_Vec2d(s.centre, q) * s.size); }
    TopoDS_Vertex vertex(const TopoDS_Vertex& v, Side& s) const {
        auto& q = s.ends[v.TShape().get()];
        if (q.IsNull()) { const gp_Pnt2d p = flat(BRep_Tool::Pnt(v), s); q = BRepBuilderAPI_MakeVertex(s.face->Value(p.X(), p.Y())); }
        return q;
    }
    TopoDS_Edge edge(const TopoDS_Edge& e, Side& s) const {
        double a, b; const Handle(Geom_Curve) c = BRep_Tool::Curve(e, a, b); if (c.IsNull()) fail("The app cannot bend this shape");
        const bool back = e.Orientation() == TopAbs_REVERSED;   // BRepFill_Generator makes incorrect faces from reversed edges.
        TopoDS_Vertex v, w; TopExp::Vertices(e, v, w); if (back) std::swap(v, w);
        Handle(Geom2d_Curve) line; double from = a, to = b;
        if (BRepAdaptor_Curve(e).GetType() == GeomAbs_Line) {
            const gp_Pnt2d p = flat(c->Value(back ? b : a), s), q = flat(c->Value(back ? a : b), s); from = 0; to = p.Distance(q); line = new Geom2d_Line(p, gp_Dir2d(gp_Vec2d(p, q)));
        } else {
            const Handle(Geom_BSplineCurve) k = GeomConvert::CurveToBSplineCurve(new Geom_TrimmedCurve(c, a, b)); if (back) k->Reverse(); TColgp_Array1OfPnt2d poles(1, k->NbPoles());
            for (int i = 1; i <= k->NbPoles(); ++i) poles(i) = flat(k->Pole(i), s);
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
Round roundOf(const TopoDS_Face& on) {
    const BRepAdaptor_Surface s(on); Round r;
    if (s.GetType() == GeomAbs_Cylinder) { r.ax = s.Cylinder().Position(); r.radius = s.Cylinder().Radius(); }
    else if (s.GetType() == GeomAbs_Cone) { r.ax = s.Cone().Position(); r.radius = s.Cone().RefRadius(); r.lean = s.Cone().SemiAngle(); }
    else fail("Select a cylinder, a round hole or a cone");
    r.hole = (on.Orientation() == TopAbs_REVERSED) == r.ax.Direct(); return r;   // In a hole, the material is outside the face.
}
// An error if a shape from "lo" to "hi" comes to the axis. "low" is its lowest distance from the face.
void reach(const Round& r, double lo, double hi, double low) {
    if (std::min(r.radiusAt(lo, low), r.radiusAt(hi, low)) > 1e-3) return;
    fail(r.lean != 0 && !(std::min(r.radiusAt(lo, 0), r.radiusAt(hi, 0)) > std::fabs(low)) ? "The shape is too near to the tip of the cone" : "The height goes past the axis. Make it smaller");
}
gp_Pnt2d middleOf(const TopoDS_Shape& f, const gp_Ax3& p) {
    GProp_GProps g; BRepGProp::SurfaceProperties(f, g); const gp_Vec v(p.Location(), g.CentreOfMass()); return gp_Pnt2d(v.Dot(gp_Vec(p.XDirection())), v.Dot(gp_Vec(p.YDirection())));
}
// The round face as a flat face on "plane": the length around the face along X, and the length along the face along Y. "mid" is the radius where the length around is exact.
TopoDS_Shape flatFace(const TopoDS_Face& on, double u, double v, double mid, const gp_Ax3& plane) {
    const TopoDS_Face f = TopoDS::Face(on.Oriented(TopAbs_FORWARD)); const TopoDS_Wire outer = BRepTools::OuterWire(f);
    auto flat = [&](const gp_Pnt2d& p) { return gp_Pnt(plane.Location().XYZ() + plane.XDirection().XYZ() * ((p.X() - u) * mid) + plane.YDirection().XYZ() * (p.Y() - v)); };
    auto wire = [&](const TopoDS_Wire& w) {
        BRepBuilderAPI_MakeWire m;
        for (BRepTools_WireExplorer e(w, f); e.More(); e.Next()) {
            double a, b; const TopoDS_Edge q = e.Current(); const Handle(Geom2d_Curve) c = BRep_Tool::CurveOnSurface(q, f, a, b); if (c.IsNull()) fail("The pattern does not work on this face");
            if (Geom2dAdaptor_Curve(c, a, b).GetType() == GeomAbs_Line) { m.Add(BRepBuilderAPI_MakeEdge(flat(c->Value(a)), flat(c->Value(b))).Edge()); continue; }
            const Handle(Geom2d_BSplineCurve) k = Geom2dConvert::CurveToBSplineCurve(new Geom2d_TrimmedCurve(c, a, b)); TColgp_Array1OfPnt poles(1, k->NbPoles()); TColStd_Array1OfReal weights(1, k->NbPoles()); k->Weights(weights);
            for (int i = 1; i <= k->NbPoles(); ++i) poles(i) = flat(k->Pole(i));
            m.Add(BRepBuilderAPI_MakeEdge(new Geom_BSplineCurve(poles, weights, k->Knots(), k->Multiplicities(), k->Degree())).Edge());
        }
        if (!m.IsDone()) fail("The pattern does not work on this face"); return m.Wire();
    };
    BRepBuilderAPI_MakeFace m(gp_Pln(plane), wire(outer));
    for (TopExp_Explorer w(f, TopAbs_WIRE); w.More(); w.Next()) if (!w.Current().IsSame(outer)) m.Add(wire(TopoDS::Wire(w.Current())));
    ShapeFix_Face fix(m.Face()); fix.FixOrientation(); return fix.Face();
}
// The flat shape on the plane "one", and its copy with a different size on the plane "two". Their sides are planes and cones, which are quick in a boolean.
TopoDS_Shape straightSolid(const TopoDS_Face& area, const gp_Ax3& from, const gp_Ax3& one, double first, const gp_Ax3& two, double second) {
    auto at = [&](const gp_Ax3& to, double size) {
        gp_Trsf place, scale; place.SetDisplacement(from, to); scale.SetScale(from.Location(), size); return BRepBuilderAPI_Transform(area, place * scale, true);
    };
    BRepBuilderAPI_Transform a = at(one, first), b = at(two, second); const gp_Vec way(one.Location(), two.Location());
    if (std::fabs(first - second) < 1e-9) return BRepPrimAPI_MakePrism(a.Shape(), way).Shape();
    BRepBuilderAPI_Sewing sew(1e-4); sew.Add(a.Shape()); sew.Add(b.Shape());
    for (TopExp_Explorer e(area, TopAbs_EDGE); e.More(); e.Next()) {
        const TopoDS_Edge p = TopoDS::Edge(a.ModifiedShape(e.Current())), q = TopoDS::Edge(b.ModifiedShape(e.Current())); const BRepAdaptor_Curve c(p), d(q); const double c0 = c.FirstParameter(), c1 = c.LastParameter();
        if (c.GetType() == GeomAbs_Line) { BRepBuilderAPI_MakePolygon w(c.Value(c0), c.Value(c1), d.Value(d.LastParameter()), d.Value(d.FirstParameter()), true); sew.Add(BRepBuilderAPI_MakeFace(w.Wire(), true).Face()); }
        else if (c.GetType() == GeomAbs_Circle && gp_Vec(c.Circle().Location(), d.Circle().Location()).Crossed(way).Magnitude() < 1e-7 * way.SquareMagnitude()) {   // Only an arc around the middle of the shape gives a cone.
            const gp_Circ k = c.Circle(); const double h = gp_Vec(k.Location(), d.Circle().Location()).Dot(gp_Vec(k.Axis().Direction())), grow = d.Circle().Radius() - k.Radius(), lean = std::atan(grow / h);
            sew.Add(BRepBuilderAPI_MakeFace(gp_Cone(gp_Ax3(k.Position()), lean, k.Radius()), c0, c1, std::min(0.0, h / std::cos(lean)), std::max(0.0, h / std::cos(lean))).Face());
        } else sew.Add(BRepFill::Face(p, q));
    }
    sew.Perform(); TopExp_Explorer shell(sew.SewedShape(), TopAbs_SHELL); if (!shell.More() || sew.NbFreeEdges()) fail("The app cannot bend this shape");
    TopoDS_Solid out = BRepBuilderAPI_MakeSolid(TopoDS::Shell(shell.Current())); BRepLib::OrientClosedSolid(out); return out;
}
// All points from "low" to "high" mm away from the face. "half" is the half of the length along the face.
TopoDS_Shape layer(const Round& r, double half, double low, double high) {
    const gp_Vec z(r.ax.Direction()), x(r.ax.XDirection()); BRepBuilderAPI_MakePolygon p;
    auto add = [&](double v, double out) { p.Add(gp_Pnt(r.ax.Location().XYZ() + x.XYZ() * r.radiusAt(v, out) + z.XYZ() * (v * std::cos(r.lean) - out * std::sin(r.lean)))); };
    add(-half, low); add(half, low); add(half, high); add(-half, high); p.Close();
    return BRepPrimAPI_MakeRevol(BRepBuilderAPI_MakeFace(p.Wire(), true).Face(), r.ax.Axis()).Shape();
}
}   // namespace

double gripEnd(const FillShape& f, double height) { return std::max(0.2, 1 - 2 * std::fabs(height) / f.size); }   // Sides at 45 degrees do not need support on a 3D printer.
TopoDS_Shape narrow(const TopoDS_Shape& area, const gp_Ax3& plane, double height, double end) {
    try {
        TopoDS_Compound all; BRep_Builder b; b.MakeCompound(all);
        for (TopExp_Explorer f(area, TopAbs_FACE); f.More(); f.Next()) {
            const gp_Pnt2d c = middleOf(f.Current(), plane); gp_Ax3 one = plane, two; one.Translate(gp_Vec(plane.XDirection()) * c.X() + gp_Vec(plane.YDirection()) * c.Y()); two = one; two.Translate(gp_Vec(plane.Direction()) * height);
            b.Add(all, straightSolid(TopoDS::Face(f.Current()), one, one, 1, two, end));
        }
        return all;
    } catch (const Standard_Failure&) { fail("The pattern does not work on this face"); }
}
// The largest distance of the solid from the middle of the face, on the axis. A longer cut makes the boolean slow.
double farthest(const TopoDS_Shape& body, const Round& r) {
    Vec3 lo, hi; bounds(body, lo, hi); double far = 0;
    for (double x : {lo.x, hi.x}) for (double y : {lo.y, hi.y}) for (double z : {lo.z, hi.z}) far = std::max(far, r.ax.Location().Distance(gp_Pnt(x, y, z)));
    return far;
}
TopoDS_Shape fillRound(const TopoDS_Shape& body, int face, const FillShape& shape, double height, bool cut, int* count, std::vector<std::vector<Vec3>>* lines, bool solids) {
    const TopoDS_Face on = TopoDS::Face(subFace(body, face)); Round r = roundOf(on); FillShape f = shape;
    if (!(f.size >= 0.01) || !(f.wall >= 0.01)) fail(f.size >= 0.01 ? "The wall between the shapes must be more than zero" : "The size of the shapes must be more than zero");
    try {
        double u0, u1, v0, v1; BRepTools::UVBounds(on, u0, u1, v0, v1); const double u = (u0 + u1) / 2; bool full = false;
        for (TopExp_Explorer e(on, TopAbs_EDGE); e.More(); e.Next()) full = full || BRep_Tool::IsClosed(TopoDS::Edge(e.Current()), on);   // The face goes fully around.
        const gp_Vec axis(r.ax.Direction()), n = gp_Vec(r.ax.XDirection()) * std::cos(u) + gp_Vec(r.ax.YDirection()) * std::sin(u), t = gp_Vec(r.ax.YDirection()) * std::cos(u) - gp_Vec(r.ax.XDirection()) * std::sin(u);
        const double v = (v0 + v1) / 2; r.radius += v * std::sin(r.lean); r.ax.Translate(axis * (v * std::cos(r.lean))); const double mid = r.radius, L = 2 * kPi * mid, half = (v1 - v0) / 2;
        const gp_Vec line = axis * std::cos(r.lean) + n * std::sin(r.lean); gp_Ax3 plane(gp_Pnt(r.ax.Location().XYZ() + n.XYZ() * mid), gp_Dir(t.Crossed(line)), gp_Dir(t));
        TopoDS_Shape area = flatFace(on, u, v, mid, plane);
        if (full) {
            // The pattern must fit to itself after one turn. Find the two steps of the pattern that go nearly once around. Then turn the pattern a little, and make the walls a little thicker.
            const V2 d = fillStep(f); const double g = f.angle * kPi / 180; double best = 1e99, turn = 0; if (L / d.x > 3000) fail("The pattern has too many shapes. Use a larger size");
            const int most = (int)(L / d.y) + 2; if (most > 20000) fail("The pattern has too many shapes. Use a larger size");
            for (int j = -most; j <= most; ++j) for (int s : {-1, 1}) {   // For each row, the two places in the row that are as far as the turn
                const double y = j * d.y, rest = L * L * (1 + 1e-9) - y * y; if (rest < 0) continue;
                const double shift = j % 2 ? 0.5 : 0, i = s > 0 ? std::floor(std::sqrt(rest) / d.x - shift) : std::ceil(-std::sqrt(rest) / d.x - shift), x = (i + shift) * d.x, far = std::hypot(x, y); if (far < L / 2) continue;
                const double angle = std::remainder(std::atan2(y, x) + g, 2 * kPi), cost = (L - far) / L + 3 * std::fabs(angle); if (cost < best - 1e-12) { best = cost; f.spread = L / far; turn = angle; }
            }
            if (best > 1e9) fail("No shape fits in this face. Use a smaller size or a smaller border");
            f.angle -= turn * 180 / kPi;
            // A part of the face before and after it. The shapes at the two ends are then complete.
            const double more = 2 * (std::max(d.x, d.y) * f.spread + f.border) + f.size; TopTools_ListOfShape one, two; TopoDS_Shape all = area;
            for (int s : {-1, 1}) { gp_Trsf m; m.SetTranslation(t * (s * L)); const TopoDS_Shape copy = BRepBuilderAPI_Transform(area, m, true).Shape(); all = BRepAlgoAPI_Fuse(all, copy).Shape(); }
            ShapeUpgrade_UnifySameDomain join(all, true, true, false); join.Build(); const double w = std::min(L / 2 + more, 1.5 * L);
            auto P = [&](double x, double y) { return gp_Pnt(plane.Location().XYZ() + plane.XDirection().XYZ() * x + plane.YDirection().XYZ() * y); };
            BRepBuilderAPI_MakePolygon box(P(-w, -half - 1), P(w, -half - 1), P(w, half + 1), P(-w, half + 1), true);
            area = BRepAlgoAPI_Common(join.Shape(), BRepBuilderAPI_MakeFace(gp_Pln(plane), box.Wire()).Face()).Shape();
        }
        const TopoDS_Shape shapes = fillFace(area, plane, f); const double way = r.hole ? -1 : 1, depth = height > 0 ? height : r.hole ? farthest(body, r) + 1 : 0.95 * std::min(r.radiusAt(-half, 0), r.radiusAt(half, 0)) / std::cos(r.lean);
        const double a = way * (cut ? -depth : -kOver), b = way * (cut ? kOver : depth), end = f.kind == FillShape::Grip && height > 0 ? gripEnd(f, height) : 1;
        if (height > 0 || solids) reach(r, -half, half, std::min(a, b));
        // A bent side is a free surface, and a boolean with many of them is slow. A small shape is thus straight, and "layer" gives its exact depth. To the axis, it becomes smaller, so that the walls do not.
        const double wide = f.kind == FillShape::Slot ? f.length / 2 : f.size / std::sqrt(2.0), sag = wide * wide / (2 * mid); const bool straight = wide < 0.35 * std::min(r.radiusAt(-half, 0), r.radiusAt(half, 0)), grip = end != 1;
        const double near = (cut ? 1 : -1) * way * (kOver + sag), deep = (cut ? -1 : 1) * way * (depth + (height > 0 && !grip ? sag + kOver : 0));
        const double start = grip ? 1 + std::min((1 - end) * std::fabs(near) / depth, 0.6 * f.wall / f.size) : 1;   // The size is correct at the face. The start is in the material, or in front of it.
        const bool inward = r.hole != cut && std::fabs(deep) * (f.kind == FillShape::Slot ? f.length : f.size) / std::min(r.radiusAt(-half, 0), r.radiusAt(half, 0)) > 0.3 * f.wall;   // For a small depth, the change is too small.
        TopoDS_Compound all; BRep_Builder builder; builder.MakeCompound(all); int total = 0;
        for (TopExp_Explorer e(shapes, TopAbs_FACE); e.More(); e.Next()) {
            const TopoDS_Face q = TopoDS::Face(e.Current()); const gp_Pnt2d c = middleOf(q, plane); if (full && (c.X() < -L / 2 - 1e-4 || c.X() >= L / 2 - 1e-4)) continue; ++total;
            Round own = r; const double g = c.X() / mid; own.ax = gp_Ax3(r.ax.Location(), r.ax.Direction(), gp_Dir(n * -std::cos(g) - t * std::sin(g)));   // The shape is at the middle of the parameters.
            const double side = r.ax.Direct() ? 1 : -1; Map m{{kPi - side * g, 0}, {side / mid, 0}, {0, 1}}; const Bend bend(plane, m);
            if (lines) {
                const Handle(Geom_Surface) face = own.at(way * 0.02); std::vector<Vec3> l;   // In front of the face, so that the user sees the lines
                for (BRepTools_WireExplorer w(BRepTools::OuterWire(q), q); w.More(); w.Next()) {
                    BRepAdaptor_Curve k(w.Current()); GCPnts_TangentialDeflection p(k, 0.5, 0.2); const bool back = w.Current().Orientation() == TopAbs_REVERSED; const int N = std::max(p.NbPoints(), 3);
                    for (int i = l.empty() ? 0 : 1; i < N; ++i) { const double x = (double)(back ? N - 1 - i : i) / (N - 1); const gp_Pnt2d z = bend.flat(k.Value(k.FirstParameter() + x * (k.LastParameter() - k.FirstParameter()))); const gp_Pnt o = face->Value(z.X(), z.Y()); l.push_back({o.X(), o.Y(), o.Z()}); }
                }
                lines->push_back(l);
            }
            if (!solids) continue;
            if (straight) {
                const double v = c.Y(), k = r.radiusAt(v, 0) / mid, R = r.radiusAt(v, 0); const gp_Vec N = n * std::cos(g) + t * std::sin(g), T = t * std::cos(g) - n * std::sin(g), up = axis * std::cos(r.lean) + N * std::sin(r.lean), out = N * std::cos(r.lean) - axis * std::sin(r.lean);
                const gp_Ax3 base(gp_Pnt(r.ax.Location().XYZ() + N.XYZ() * R + axis.XYZ() * (v * std::cos(r.lean))), gp_Dir(T.Crossed(up)), gp_Dir(T));
                gp_Ax3 one = base, two = base; one.Translate(out * near); two.Translate(out * deep); const double to = (grip ? end : 1) * (inward ? std::max(0.05, 1 - std::fabs(deep) * std::cos(r.lean) / R) : 1);
                gp_Ax3 from = plane; from.SetLocation(gp_Pnt(plane.Location().XYZ() + plane.XDirection().XYZ() * c.X() + plane.YDirection().XYZ() * c.Y())); builder.Add(all, straightSolid(q, from, one, k * start, two, k * to)); continue;
            }
            Side low{own.at(a), {}, bend.flat(gp_Pnt(plane.Location().XYZ() + plane.XDirection().XYZ() * c.X() + plane.YDirection().XYZ() * c.Y())), cut ? end : 1}, high{own.at(b), {}, low.centre, cut ? 1 : end};
            builder.Add(all, solidOf(q, bend, low, high));
        }
        if (!total) fail("No shape fits in this face. Use a smaller size or a smaller border");
        if (count) *count = total;
        if (solids && straight && height > 0 && !grip) return boolean(layer(r, half, std::min(a, b), std::max(a, b)), all, '&', r.lean == 0);
        return all;
    } catch (const Standard_Failure&) { fail("The pattern does not work on this face"); }
}

TopoDS_Shape wrap(const TopoDS_Shape& area, const gp_Ax3& plane, const TopoDS_Shape& body, int face, double height, bool cut) {
    if (!(height >= 1e-3)) fail("The height must be more than zero");
    const TopoDS_Face on = TopoDS::Face(subFace(body, face)); Round r = roundOf(on);
    try {
        // The direction from the axis to the sketch. The left and the right of the sketch then stay correct.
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
        reach(r, lo[0], hi[0], std::min(a, b));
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
