// SPDX-License-Identifier: LGPL-2.1-or-later
// The solid of a bevel gear. This file makes each face directly, because booleans with so many narrow faces are slow (80 teeth: 6 s).
// A point of the outline is on the back cone: its distance R from the tip of this cone, and its angle around the axis. The small end is the same outline with a smaller scale.
#include "bevel.h"
#include "kernel.h"
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepLib.hxx>
#include <BRep_Builder.hxx>
#include <Geom2dAPI_Interpolate.hxx>
#include <Geom2d_BSplineCurve.hxx>
#include <Geom2d_Line.hxx>
#include <GeomAPI_Interpolate.hxx>
#include <Geom_BSplineCurve.hxx>
#include <Geom_BSplineSurface.hxx>
#include <Geom_Circle.hxx>
#include <Geom_ConicalSurface.hxx>
#include <Geom_CylindricalSurface.hxx>
#include <Geom_Line.hxx>
#include <Geom_Plane.hxx>
#include <TColStd_Array1OfInteger.hxx>
#include <TColStd_Array1OfReal.hxx>
#include <TColStd_HArray1OfReal.hxx>
#include <TColgp_Array1OfPnt2d.hxx>
#include <TColgp_Array2OfPnt.hxx>
#include <TColgp_HArray1OfPnt.hxx>
#include <TColgp_HArray1OfPnt2d.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shell.hxx>
#include <TopoDS_Solid.hxx>
#include <TopoDS_Vertex.hxx>
#include <TopoDS_Wire.hxx>
#include <array>
#include <cmath>
#include <numbers>
namespace vrcad {
TopoDS_Shape bevelSolid(const gp_Ax3& at, const std::vector<std::vector<ConePoint>>& outline, const BevelSize& s, double small, double low, double in, double hole) {
    constexpr double kTol = 1e-7, kFull = 2 * std::numbers::pi; const double c = std::cos(s.cone), n = std::sin(s.cone), first = outline[0].front().angle; const size_t count = outline.size();
    gp_Ax3 ax = at; ax.Rotate(at.Axis(), first); const gp_XYZ O = ax.Location().XYZ(), X = ax.XDirection().XYZ(), Y = ax.YDirection().XYZ(), Z = ax.Direction().XYZ(); const double scale[2] = {1, small}, flat[2] = {low, in};   // From here, each angle starts at the first corner. There, each round face has its seam.
    auto high = [&](double R, double k) { return s.apex - k * (s.side / c - R * n); }; auto at3 = [&](double R, double a, double k) { return gp_Pnt(O + (X * std::cos(a) + Y * std::sin(a)) * (R * c * k) + Z * high(R, k)); }; auto raised = [&](double z) { return ax.Translated(gp_Vec(Z * z)); };
    const BRep_Builder b; TopoDS_Shell shell; b.MakeShell(shell); auto line = [](double u, double v, double du, double dv) { return new Geom2d_Line(gp_Pnt2d(u, v), gp_Dir2d(du, dv)); };
    auto edge = [&](const Handle(Geom_Curve)& k, const TopoDS_Vertex& p, const TopoDS_Vertex& q, double from, double to) { TopoDS_Edge e; b.MakeEdge(e, k, kTol); b.Add(e, p.Oriented(TopAbs_FORWARD)); b.Add(e, q.Oriented(TopAbs_REVERSED)); b.Range(e, from, to); return e; };
    auto put = [&](TopoDS_Face f, std::initializer_list<std::vector<TopoDS_Shape>> wires, bool turned) { for (auto& all : wires) { TopoDS_Wire w; b.MakeWire(w); for (auto& e : all) b.Add(w, e); w.Closed(true); b.Add(f, w); } if (turned) f.Reverse(); b.Add(shell, f); };
    auto fwd = [](const TopoDS_Shape& e) { return e.Oriented(TopAbs_FORWARD); }; auto rev = [](const TopoDS_Shape& e) { return e.Oriented(TopAbs_REVERSED); };
    std::array<std::vector<TopoDS_Vertex>, 2> corner; std::array<std::vector<TopoDS_Edge>, 2> end; std::array<TopoDS_Face, 2> cone, disc; std::array<TopoDS_Edge, 2> ring, seam, inner; std::array<TopoDS_Vertex, 2> start;
    for (int i : {0, 1}) { b.MakeFace(cone[i], new Geom_ConicalSurface(raised(s.apex - scale[i] * s.side / c), std::numbers::pi / 2 - s.cone, 0), kTol); for (auto& l : outline) corner[i].push_back(BRepBuilderAPI_MakeVertex(at3(l.front().radius, l.front().angle - first, scale[i]))); }
    std::vector<TopoDS_Edge> rise; std::vector<double> length; for (size_t j = 0; j < count; ++j) { const gp_Pnt p = at3(outline[j].front().radius, outline[j].front().angle - first, 1), q = at3(outline[j].front().radius, outline[j].front().angle - first, small); length.push_back(p.Distance(q)); rise.push_back(edge(new Geom_Line(p, gp_Dir(gp_Vec(p, q))), corner[0][j], corner[1][j], 0, length[j])); }
    for (size_t j = 0; j < count; ++j) {
        const auto& l = outline[j]; const size_t next = (j + 1) % count; const double a0 = l.front().angle - first, a1 = l.back().angle - first, R = l.front().radius; TopoDS_Face f;
        if (l.size() == 2) {   // An arc around the axis, on a cone to the common tip
            const double z = high(R, 1); b.MakeFace(f, new Geom_ConicalSurface(raised(z), -std::atan(R * c / (s.apex - z)), R * c), kTol);
            for (int i : {0, 1}) { const TopoDS_Edge e = edge(new Geom_Circle(raised(high(R, scale[i])).Ax2(), R * c * scale[i]), corner[i][j], corner[i][next], a0, a1); b.UpdateEdge(e, line(0, R * scale[i], 1, 0), cone[i], kTol); b.UpdateEdge(e, line(0, i ? length[j] : 0, 1, 0), f, kTol); end[i].push_back(e); }
            b.UpdateEdge(rise[j], line(a0, 0, 0, 1), f, kTol); b.UpdateEdge(rise[next], line(a1, 0, 0, 1), f, kTol);
        } else {
            const int m = (int)l.size(); Handle(TColgp_HArray1OfPnt) p = new TColgp_HArray1OfPnt(1, m); for (int i = 0; i < m; ++i) p->SetValue(i + 1, at3(l[(size_t)i].radius, l[(size_t)i].angle - first, 1));
            Handle(TColStd_HArray1OfReal) t = new TColStd_HArray1OfReal(1, m); t->SetValue(1, 0); for (int i = 2; i <= m; ++i) t->SetValue(i, t->Value(i - 1) + p->Value(i).Distance(p->Value(i - 1)));
            GeomAPI_Interpolate q(p, t, false, 1e-9); q.Perform(); if (!q.IsDone()) throw KernelError{"A gear with these values is not possible"}; const Handle(Geom_BSplineCurve) big = q.Curve(); const double to = t->Value(m); gp_Trsf less; less.SetScale(raised(s.apex).Location(), small); const Handle(Geom_BSplineCurve) little = Handle(Geom_BSplineCurve)::DownCast(big->Transformed(less));
            TColgp_Array2OfPnt poles(1, big->NbPoles(), 1, 2); for (int i = 1; i <= big->NbPoles(); ++i) { poles(i, 1) = big->Pole(i); poles(i, 2) = little->Pole(i); }
            TColStd_Array1OfReal ku(1, big->NbKnots()), kv(1, 2); TColStd_Array1OfInteger mu(1, big->NbKnots()), mv(1, 2); big->Knots(ku); big->Multiplicities(mu); kv(1) = 0; kv(2) = 1; mv(1) = mv(2) = 2; b.MakeFace(f, new Geom_BSplineSurface(poles, ku, kv, mu, mv, big->Degree(), 1), kTol);
            for (int i : {0, 1}) {
                Handle(TColgp_HArray1OfPnt2d) w = new TColgp_HArray1OfPnt2d(1, m); for (int k = 0; k < m; ++k) w->SetValue(k + 1, gp_Pnt2d(l[(size_t)k].angle - first, l[(size_t)k].radius * scale[i]));
                Geom2dAPI_Interpolate x(w, t, false, 1e-12); x.Perform(); if (!x.IsDone()) throw KernelError{"A gear with these values is not possible"}; const TopoDS_Edge e = edge(i ? little : big, corner[i][j], corner[i][next], 0, to); b.UpdateEdge(e, x.Curve(), cone[i], kTol); b.UpdateEdge(e, line(0, i, 1, 0), f, kTol); end[i].push_back(e);
            }
            auto side = [&](double u, double len) { TColgp_Array1OfPnt2d g(1, 2); g(1) = gp_Pnt2d(u, 0); g(2) = gp_Pnt2d(u, 1); TColStd_Array1OfReal k(1, 2); k(1) = 0; k(2) = len; return new Geom2d_BSplineCurve(g, k, mv, 1); }; b.UpdateEdge(rise[j], side(0, length[j]), f, kTol); b.UpdateEdge(rise[next], side(to, length[next]), f, kTol);
        }
        put(f, {{fwd(end[0][j]), fwd(rise[next]), rev(end[1][j]), rev(rise[j])}}, false);
    }
    TopoDS_Face bore; if (hole > 0) b.MakeFace(bore, new Geom_CylindricalSurface(ax, hole), kTol); TopoDS_Vertex mouth[2];
    for (int i : {0, 1}) {   // The two ends: the cone between the teeth and a circle, and a flat face in this circle
        const double k = scale[i], R = flat[i], z = high(R, k); start[i] = BRepBuilderAPI_MakeVertex(at3(R, 0, k)); ring[i] = edge(new Geom_Circle(raised(z).Ax2(), R * c * k), start[i], start[i], 0, kFull); b.UpdateEdge(ring[i], line(0, R * k, 1, 0), cone[i], kTol);
        const double up = (outline[0].front().radius - R) * k; seam[i] = edge(new Geom_Line(at3(R, 0, k), gp_Dir(gp_Vec(at3(0, 0, k), at3(R, 0, k)))), start[i], corner[i][0], 0, up); b.UpdateEdge(seam[i], line(kFull, R * k, 0, 1), line(0, R * k, 0, 1), cone[i], kTol); b.Continuity(seam[i], cone[i], cone[i], GeomAbs_CN);
        std::vector<TopoDS_Shape> w{fwd(ring[i]), fwd(seam[i])}; for (size_t j = count; j-- > 0;) w.push_back(rev(end[i][j])); w.push_back(rev(seam[i])); put(cone[i], {w}, i == 1);
        b.MakeFace(disc[i], new Geom_Plane(raised(z)), kTol); if (!(hole > 0)) { put(disc[i], {{fwd(ring[i])}}, i == 0); continue; }
        mouth[i] = BRepBuilderAPI_MakeVertex(gp_Pnt(O + X * hole + Z * z)); inner[i] = edge(new Geom_Circle(raised(z).Ax2(), hole), mouth[i], mouth[i], 0, kFull); b.UpdateEdge(inner[i], line(0, z, 1, 0), bore, kTol); put(disc[i], {{fwd(ring[i])}, {rev(inner[i])}}, i == 0);
    }
    if (hole > 0) { const double z0 = high(low, 1), z1 = high(in, small); const TopoDS_Edge e = edge(new Geom_Line(gp_Pnt(O + X * hole + Z * z0), gp_Dir(Z)), mouth[0], mouth[1], 0, z1 - z0); b.UpdateEdge(e, line(kFull, z0, 0, 1), line(0, z0, 0, 1), bore, kTol); b.Continuity(e, bore, bore, GeomAbs_CN); put(bore, {{fwd(inner[0]), fwd(e), rev(inner[1]), rev(e)}}, true); }
    shell.Closed(true); TopoDS_Solid solid; b.MakeSolid(solid); b.Add(solid, shell); BRepLib::SameParameter(solid, kTol, true); BRepLib::UpdateTolerances(solid); BRepLib::EncodeRegularity(solid); return solid;
}
}
