// SPDX-License-Identifier: LGPL-2.1-or-later
// This file makes each face directly. A general sweep of OpenCASCADE needs more time, and its faces are only near the correct shape.
// The turn is a curve q(z) in the plane of complex numbers. A point p of the outline goes to q(z) * p. Thus the poles of a face are the products of the poles of q and of the line.
#include "twist.h"
#include "kernel.h"
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepLib.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <Geom2d_BSplineCurve.hxx>
#include <Geom2d_Line.hxx>
#include <GeomConvert.hxx>
#include <Geom_BSplineCurve.hxx>
#include <Geom_BSplineSurface.hxx>
#include <Geom_Circle.hxx>
#include <Geom_CylindricalSurface.hxx>
#include <Geom_Plane.hxx>
#include <Geom_TrimmedCurve.hxx>
#include <TColStd_Array1OfInteger.hxx>
#include <TColStd_Array1OfReal.hxx>
#include <TColStd_Array2OfReal.hxx>
#include <TColgp_Array1OfPnt.hxx>
#include <TColgp_Array1OfPnt2d.hxx>
#include <TColgp_Array2OfPnt.hxx>
#include <TopExp.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shell.hxx>
#include <TopoDS_Solid.hxx>
#include <TopoDS_Vertex.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Circ.hxx>
#include <cmath>
#include <complex>
namespace vrcad {
namespace {
using C = std::complex<double>;
constexpr double kTol = 1e-7, kStep = 0.13;   // One piece of q turns 0.13 radians or less. Its error is less than 1e-9 of the radius.
struct Turn { std::vector<C> q; std::vector<double> z, knots; std::vector<int> times; };   // Degree 5, in z
Turn turnOf(const Level& a, const Level& b) {
    Turn o; const int n = std::max(1, (int)std::ceil(std::fabs(b.turn - a.turn) / kStep)); const double dz = (b.z - a.z) / n, w = (b.turn - a.turn) / n; const C i(0, 1);
    for (int k = 0; k < n; ++k) {   // The place, the speed and the curvature are correct at both ends of each piece.
        const C s = std::polar(1.0, a.turn + w * k), e = std::polar(1.0, a.turn + w * (k + 1)), ds = i * w * s, de = i * w * e, d2s = -w * w * s, d2e = -w * w * e;
        const C p[6] = {s, s + ds / 5.0, s + 2.0 * ds / 5.0 + d2s / 20.0, e - 2.0 * de / 5.0 + d2e / 20.0, e - de / 5.0, e};
        if (k) { o.q.pop_back(); o.z.pop_back(); }   // The pieces have one common pole.
        for (int j = 0; j < 6; ++j) { o.q.push_back(p[j]); o.z.push_back(a.z + dz * (k + j / 5.0)); } o.knots.push_back(a.z + dz * k); o.times.push_back(k ? 5 : 6);
    }
    o.knots.push_back(b.z); o.times.push_back(6); return o;
}
}
TopoDS_Shape twistedSolid(const gp_Ax3& ax, const std::vector<TopoDS_Edge>& outline, const std::vector<Level>& levels, double circle, bool ring) {
    const BRep_Builder b; const size_t n = outline.size(); const gp_XYZ O = ax.Location().XYZ(), X = ax.XDirection().XYZ(), Y = ax.YDirection().XYZ(), Z = ax.Direction().XYZ();
    auto flat = [&](const gp_Pnt& p) { const gp_XYZ d = p.XYZ() - O; return C(d * X, d * Y); };
    auto point = [&](C c, double z) { return gp_Pnt(O + X * c.real() + Y * c.imag() + Z * z); };
    struct Side { Handle(Geom_BSplineCurve) line; double radius = 0, from = 0, to = 0; C start; }; std::vector<Side> sides;
    for (auto& e : outline) {
        Side s; const Handle(Geom_Curve) c = BRep_Tool::Curve(e, s.from, s.to); s.start = flat(c->Value(s.from));
        if (Handle(Geom_Circle) k = Handle(Geom_Circle)::DownCast(c); !k.IsNull() && k->Location().Distance(ax.Location()) < kTol) s.radius = k->Radius(); else s.line = GeomConvert::CurveToBSplineCurve(new Geom_TrimmedCurve(c, s.from, s.to)); sides.push_back(s);
        if (!s.line.IsNull() && (std::fabs(s.line->FirstParameter() - s.from) > 1e-12 || std::fabs(s.line->LastParameter() - s.to) > 1e-12)) throw KernelError{"A gear with these values is not possible"};
    }
    // The edges of the outline at each level. Each edge has the parameter of the first level.
    std::vector<std::vector<TopoDS_Edge>> flats{outline}; std::vector<std::vector<TopoDS_Vertex>> corners(1);
    for (auto& e : outline) corners[0].push_back(TopExp::FirstVertex(e));
    for (size_t l = 1; l < levels.size(); ++l) {
        std::vector<TopoDS_Vertex> v; std::vector<TopoDS_Edge> e; const C q = std::polar(1.0, levels[l].turn); gp_Trsf t, up; t.SetRotation(ax.Axis(), levels[l].turn); up.SetTranslation(gp_Vec(Z * levels[l].z)); t.PreMultiply(up);
        for (auto& s : sides) v.push_back(BRepBuilderAPI_MakeVertex(point(q * s.start, levels[l].z)));
        for (size_t i = 0; i < n; ++i) { TopoDS_Edge k; const Handle(Geom_Curve) c = sides[i].radius > 0 ? Handle(Geom_Curve)(new Geom_Circle(ax.Ax2(), sides[i].radius)) : Handle(Geom_Curve)(sides[i].line); b.MakeEdge(k, Handle(Geom_Curve)::DownCast(c->Transformed(t)), kTol); b.Add(k, v[i].Oriented(TopAbs_FORWARD)); b.Add(k, v[(i + 1) % n].Oriented(TopAbs_REVERSED)); b.Range(k, sides[i].from, sides[i].to); e.push_back(k); }
        corners.push_back(v); flats.push_back(e);
    }
    TopoDS_Shell shell; b.MakeShell(shell); auto put = [&](TopoDS_Face f, bool turned) { if (turned) f.Reverse(); b.Add(shell, f); };
    auto line = [](double u, double v, double du, double dv) { return new Geom2d_Line(gp_Pnt2d(u, v), gp_Dir2d(du, dv)); };
    for (size_t l = 0; l + 1 < levels.size(); ++l) {
        const Turn t = turnOf(levels[l], levels[l + 1]); const int nv = (int)t.q.size(), nk = (int)t.knots.size(); const double z0 = levels[l].z, z1 = levels[l + 1].z, a0 = levels[l].turn, a1 = levels[l + 1].turn;
        TColStd_Array1OfReal kv(1, nk); TColStd_Array1OfInteger mv(1, nk); for (int i = 0; i < nk; ++i) { kv(i + 1) = t.knots[(size_t)i]; mv(i + 1) = t.times[(size_t)i]; }
        std::vector<TopoDS_Edge> rise;   // The line that goes up from each corner
        for (size_t i = 0; i < n; ++i) { TColgp_Array1OfPnt p(1, nv); for (int j = 0; j < nv; ++j) p(j + 1) = point(t.q[(size_t)j] * sides[i].start, t.z[(size_t)j]); TopoDS_Edge k; b.MakeEdge(k, new Geom_BSplineCurve(p, kv, mv, 5), kTol); b.Add(k, corners[l][i].Oriented(TopAbs_FORWARD)); b.Add(k, corners[l + 1][i].Oriented(TopAbs_REVERSED)); b.Range(k, z0, z1); rise.push_back(k); }
        for (size_t i = 0; i < n; ++i) {
            const Side& s = sides[i]; const TopoDS_Edge &low = flats[l][i], &high = flats[l + 1][i], &left = rise[i], &right = rise[(i + 1) % n]; TopoDS_Face f;
            if (s.radius > 0) {   // A cylinder. Its first parameter is the angle around the axis.
                b.MakeFace(f, new Geom_CylindricalSurface(ax, s.radius), kTol);
                auto slope = [&](double u) { TColgp_Array1OfPnt2d p(1, 2); p(1) = gp_Pnt2d(u + a0, z0); p(2) = gp_Pnt2d(u + a1, z1); TColStd_Array1OfReal k(1, 2); k(1) = z0; k(2) = z1; TColStd_Array1OfInteger m(1, 2); m(1) = m(2) = 2; return new Geom2d_BSplineCurve(p, k, m, 1); };
                b.UpdateEdge(low, line(a0, z0, 1, 0), f, kTol); b.UpdateEdge(high, line(a1, z1, 1, 0), f, kTol); b.UpdateEdge(left, slope(s.from), f, kTol); b.UpdateEdge(right, slope(s.to), f, kTol);
            } else {
                const int nu = s.line->NbPoles(); TColgp_Array2OfPnt p(1, nu, 1, nv); TColStd_Array2OfReal w(1, nu, 1, nv);
                for (int a = 1; a <= nu; ++a) { const C c = flat(s.line->Pole(a)); for (int j = 1; j <= nv; ++j) { p(a, j) = point(t.q[(size_t)j - 1] * c, t.z[(size_t)j - 1]); w(a, j) = s.line->Weight(a); } }
                TColStd_Array1OfReal ku(1, s.line->NbKnots()); TColStd_Array1OfInteger mu(1, s.line->NbKnots()); s.line->Knots(ku); s.line->Multiplicities(mu);
                b.MakeFace(f, s.line->IsRational() ? new Geom_BSplineSurface(p, w, ku, kv, mu, mv, s.line->Degree(), 5) : new Geom_BSplineSurface(p, ku, kv, mu, mv, s.line->Degree(), 5), kTol);
                b.UpdateEdge(low, line(0, z0, 1, 0), f, kTol); b.UpdateEdge(high, line(0, z1, 1, 0), f, kTol); b.UpdateEdge(left, line(s.from, 0, 0, 1), f, kTol); b.UpdateEdge(right, line(s.to, 0, 0, 1), f, kTol);
            }
            TopoDS_Wire w; b.MakeWire(w); b.Add(w, low.Oriented(TopAbs_FORWARD)); b.Add(w, right.Oriented(TopAbs_FORWARD)); b.Add(w, high.Oriented(TopAbs_REVERSED)); b.Add(w, left.Oriented(TopAbs_REVERSED)); w.Closed(true); b.Add(f, w); put(f, ring);
        }
    }
    const double top = levels.back().z; TopoDS_Edge round[2]; const gp_Ax3 upper = ax.Translated(gp_Vec(Z * top));
    if (circle > 0) {
        TopoDS_Face f; b.MakeFace(f, new Geom_CylindricalSurface(ax, circle), kTol); TopoDS_Vertex v[2]; const double full = 2 * M_PI;
        for (int i = 0; i < 2; ++i) { v[i] = BRepBuilderAPI_MakeVertex(point(circle, i ? top : 0)); round[i] = BRepBuilderAPI_MakeEdge(gp_Circ((i ? upper : ax).Ax2(), circle), v[i], v[i]); b.UpdateEdge(round[i], line(0, i ? top : 0, 1, 0), f, kTol); }
        const TopoDS_Edge seam = BRepBuilderAPI_MakeEdge(v[0], v[1]); b.UpdateEdge(seam, line(full, 0, 0, 1), line(0, 0, 0, 1), f, kTol); b.Continuity(seam, f, f, GeomAbs_CN);
        TopoDS_Wire w; b.MakeWire(w); b.Add(w, round[0].Oriented(TopAbs_FORWARD)); b.Add(w, seam.Oriented(TopAbs_FORWARD)); b.Add(w, round[1].Oriented(TopAbs_REVERSED)); b.Add(w, seam.Oriented(TopAbs_REVERSED)); w.Closed(true); b.Add(f, w); put(f, !ring);
    }
    for (int i = 0; i < 2; ++i) {
        TopoDS_Face f; b.MakeFace(f, new Geom_Plane(i ? upper : ax), kTol); TopoDS_Wire w; b.MakeWire(w); for (auto& e : i ? flats.back() : flats[0]) b.Add(w, e.Oriented(TopAbs_FORWARD)); w.Closed(true);
        TopoDS_Wire k; if (circle > 0) { b.MakeWire(k); b.Add(k, round[i].Oriented(TopAbs_FORWARD)); k.Closed(true); } if (ring) std::swap(w, k);
        b.Add(f, w); if (!k.IsNull()) b.Add(f, k.Reversed()); put(f, i == 0);
    }
    shell.Closed(true); TopoDS_Solid solid; b.MakeSolid(solid); b.Add(solid, shell); BRepLib::EncodeRegularity(solid); return solid;
}
}
