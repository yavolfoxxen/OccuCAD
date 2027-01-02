// SPDX-License-Identifier: LGPL-2.1-or-later
// A rack: a straight bar with teeth. Its pitch line is the X axis, and its teeth point to Y. Its spaces have the shape of the rack (ISO 53) that cuts our gears (gear.cpp).
#include "kernel.h"
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <GC_MakeArcOfCircle.hxx>
#include <Geom_TrimmedCurve.hxx>
#include <Standard_Failure.hxx>
#include <gp_Pln.hxx>
#include <algorithm>
#include <cmath>
#include <numbers>
namespace vrcad {
TopoDS_Shape makeRack(const gp_Ax3& ax, const GearShape& g) {
    gearSize(g); if (!(g.height > 1e-6)) throw KernelError{"The height must be more than zero"};
    const double rad = std::numbers::pi / 180, slant = std::cos(g.helix * rad), m = g.module, step = std::numbers::pi * m / slant, tan = std::tan(g.pressure * rad) / slant, a = std::atan(tan), wide = step / 4 + g.backlash / slant / 2, deep = 1.25 * m, low = -deep - (g.rim > 0 ? g.rim : 2.5 * m);
    const double rho = std::min(0.38 * m, (wide - deep * tan) / (1 / std::cos(a) - tan)); if (!(rho > 0.01 * m)) throw KernelError{"The backlash or the pressure angle is too large for this gear"};
    if (!(step / 2 - wide - m * tan > 1e-3 * m)) throw KernelError{"The teeth have no width at the tip. Decrease the backlash or the pressure angle"};
    const double d = deep - rho, xc = std::max(0.0, wide - d * tan - rho / std::cos(a)), length = step * g.teeth, sx = -std::tan(g.helix * rad), from = -length / 2, to = length / 2;
    const bool plain = g.helix == 0 && g.shift == 0; const double rise = std::fabs(sx) * g.height / (g.twice ? 2 : 1);   // How far the teeth go along the bar
    const int extra = plain ? 0 : (int)std::ceil((rise + std::fabs(g.shift)) / step) + 1, n = g.teeth + 2 * extra; const double start = from + g.shift - extra * step;
    gp_Ax3 f = ax; f.Rotate(ax.Axis(), g.angle * rad); auto P = [&](double x, double y) { return gp_Pnt(f.Location().XYZ() + f.XDirection().XYZ() * x + f.YDirection().XYZ() * y); };
    try {
        BRepBuilderAPI_MakeWire w; gp_Pnt last = P(start, low), first = last; auto line = [&](const gp_Pnt& p) { if (last.Distance(p) > 1e-7) { w.Add(BRepBuilderAPI_MakeEdge(last, p)); last = p; } };
        auto arc = [&](double cx, double x0, double y0, double x1, double y1) { const double c = cx, e = -deep + rho, mx = (x0 + x1) / 2 - c, my = (y0 + y1) / 2 - e, l = std::hypot(mx, my); const gp_Pnt q = P(x1, y1); w.Add(BRepBuilderAPI_MakeEdge(GC_MakeArcOfCircle(last, P(c + rho * mx / l, e + rho * my / l), q).Value())); last = q; };
        // Each step starts and ends in the middle of a space.
        for (int i = 0; i < n; ++i) {
            const double x = start + i * step, y = x + step, cs = rho * std::cos(a), sn = rho * std::sin(a), up = -deep + rho - sn;
            line(P(x, -deep)); line(P(x + xc, -deep)); arc(x + xc, x + xc, -deep, x + xc + cs, up); line(P(x + wide + m * tan, m)); line(P(y - wide - m * tan, m)); line(P(y - xc - cs, up)); arc(y - xc, y - xc - cs, up, y - xc, -deep); line(P(y, -deep));
        }
        line(P(start + n * step, low)); w.Add(BRepBuilderAPI_MakeEdge(last, first)); const TopoDS_Face side = BRepBuilderAPI_MakeFace(gp_Pln(f), w.Wire()).Face();
        const gp_Vec z(f.Direction()), x(f.XDirection()); if (plain) return BRepPrimAPI_MakePrism(side, z * g.height).Shape();
        TopoDS_Shape bar;
        if (g.twice) { const gp_Vec half = z * (g.height / 2) + x * (sx * g.height / 2); gp_Trsf up; up.SetTranslation(z * (g.height / 2) + x * (sx * g.height / 2)); const TopoDS_Shape one = BRepPrimAPI_MakePrism(side, half).Shape(); bar = boolean(one, BRepPrimAPI_MakePrism(side.Moved(TopLoc_Location(up)), z * (g.height / 2) - x * (sx * g.height / 2)).Shape(), '+'); }
        else bar = BRepPrimAPI_MakePrism(side, z * g.height + x * (sx * g.height)).Shape();
        return boolean(bar, BRepPrimAPI_MakeBox(gp_Ax2(P(from, low - m), f.Direction(), f.XDirection()), length, m * 3 - low, g.height).Shape(), '&');
    } catch (const Standard_Failure&) { throw KernelError{"A gear with these values is not possible"}; }
}
}
