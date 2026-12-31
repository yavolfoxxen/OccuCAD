// SPDX-License-Identifier: LGPL-2.1-or-later
// Sketch planes on a round face and across a line. Refer to "Sketch planes" in docs/INTERFACE.md.
#include "kernel.h"
#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <ElSLib.hxx>
#include <Standard_Failure.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <cmath>
namespace vrcad {
namespace {
[[noreturn]] void fail(const char* t) { throw KernelError{t}; }
constexpr const char* kRound = "Select a cylinder, a round hole or a cone";
}
gp_Ax3 roundFrame(const TopoDS_Shape& s, int face, const Vec3* at) {
    gp_Ax1 line; const std::string kind = faceInfo(s, face).kind; if ((kind != "cylinder" && kind != "cone") || !axisOf(s, Item{face, 0}, line)) fail(kRound);
    // The direction does not depend on the program that made the face: its largest part is positive.
    const gp_XYZ d = line.Direction().XYZ(); double big = 0; for (int i = 3; i >= 1; --i) if (std::fabs(d.Coord(i)) > std::fabs(big) + 1e-9) big = d.Coord(i); if (big < 0) line.Reverse();
    const gp_Vec n(line.Direction()); const Vec3 c = at ? *at : faceInfo(s, face).origin; const gp_Pnt o = line.Location().Translated(n * n.Dot(gp_Vec(line.Location(), gp_Pnt(c.x, c.y, c.z))));
    gp_Vec x(1, 0, 0); if (std::fabs(n.X()) > 0.9) x = gp_Vec(0, 1, 0);
    return gp_Ax3(o, line.Direction(), gp_Dir(x - n * n.Dot(x)));
}
double angleOn(const gp_Ax3& frame, Vec3 at) {
    const gp_Vec v(frame.Location(), gp_Pnt(at.x, at.y, at.z)); const double x = v.Dot(gp_Vec(frame.XDirection())), y = v.Dot(gp_Vec(frame.YDirection()));
    return std::hypot(x, y) < 1e-9 ? 0 : std::atan2(y, x) * 180 / 3.14159265358979323846;
}
gp_Ax3 tangentPlane(const TopoDS_Shape& s, int face, const gp_Ax3& frame, double angle, bool upright) {
    try {
        const TopoDS_Face f = TopoDS::Face(subFace(s, face)); BRepAdaptor_Surface a(f); gp_Ax1 line; if ((a.GetType() != GeomAbs_Cylinder && a.GetType() != GeomAbs_Cone) || !axisOf(s, Item{face, 0}, line)) fail(kRound);
        if (gp_Vec(line.Direction()).Dot(gp_Vec(frame.Direction())) < 0) line.Reverse();
        const gp_Vec n(line.Direction()); const gp_Pnt o = line.Location().Translated(n * n.Dot(gp_Vec(line.Location(), frame.Location())));
        gp_Vec x(frame.XDirection()); x -= n * n.Dot(x); if (x.Magnitude() < 1e-6) fail("The direction of the sketch plane is lost");
        x.Normalize(); x.Rotate(gp_Ax1(o, line.Direction()), angle * 3.14159265358979323846 / 180);
        // The point of the side at this height
        double r; if (a.GetType() == GeomAbs_Cylinder) r = a.Cylinder().Radius();
        else { const gp_Cone c = a.Cone(); r = c.RefRadius() + gp_Vec(c.Location(), o).Dot(gp_Vec(c.Axis().Direction())) * std::tan(c.SemiAngle()); }
        if (r < 1e-6) fail("The cone has no side at this height");
        const gp_Pnt p = o.Translated(x * r); double u, v; if (a.GetType() == GeomAbs_Cylinder) ElSLib::Parameters(a.Cylinder(), p, u, v); else ElSLib::Parameters(a.Cone(), p, u, v);
        gp_Pnt q; gp_Vec du, dv; a.D1(u, v, q, du, dv); gp_Vec z = du.Crossed(dv); if (f.Orientation() == TopAbs_REVERSED) z.Reverse(); z.Normalize();
        // On a vertical face, the Y direction goes up. On a horizontal face, the X direction goes along the face.
        gp_Vec along = n - z * z.Dot(n); along.Normalize(); return gp_Ax3(p, gp_Dir(z), gp_Dir(upright ? along.Crossed(z) : along));
    } catch (const Standard_Failure&) { fail("The plane on the round face is not possible"); }
}
CurveEnd curveEnd(const TopoDS_Shape& edge, bool last) {
    try {
        BRepAdaptor_Curve c(TopoDS::Edge(edge)); if (edge.Orientation() == TopAbs_REVERSED) last = !last;
        const double a = c.FirstParameter(), b = c.LastParameter(), at = last ? b : a, to = last ? a : b; gp_Pnt p; gp_Vec d; c.D1(at, p, d); if (d.Magnitude() < 1e-9) fail("The line has no direction at its end");
        if (last) d.Reverse(); return {p, d.Normalized(), gp_Vec(p, c.Value(to))};
    } catch (const Standard_Failure&) { fail("The line has no direction at its end"); }
}
}
