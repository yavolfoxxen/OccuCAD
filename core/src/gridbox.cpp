// SPDX-License-Identifier: LGPL-2.1-or-later
// A storage box on a grid, and the plate that holds it. The sizes come from Gridfinity (MIT License, Zachary Freedman and Voidstar Lab LLC). We copied no code.
#include "kernel.h"
#include <algorithm>
#include <cmath>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepBuilderAPI_MakeSolid.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepBuilderAPI_Sewing.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepLib.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepPrimAPI_MakeRevol.hxx>
#include <BRep_Builder.hxx>
#include <Standard_Failure.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <gp_Ax3.hxx>
#include <gp_Circ.hxx>

namespace vrcad {
namespace {
[[noreturn]] void fail(const char* text) { throw KernelError{text}; }
constexpr double kPi = 3.14159265358979323846;
constexpr double kPlay = 0.25;       // A box is smaller than its cells by this distance on each side.
constexpr double kCorner = 3.75;     // Radius of the corners of a box
constexpr double kFoot = 4.75;       // Height of a foot
constexpr double kLip = 4.15;        // Height of the edge at the top. The sharp end is removed.
constexpr double kTop = 0.25;        // Width of this end
struct Step { double in, z; };       // in: the distance from the outline, to the inside
using Steps = std::vector<Step>;
// A solid with a round rectangle at each height. All its faces are planes, cylinders and cones.
TopoDS_Shape stack(double x, double y, double r, const Steps& all) {
    Steps s; for (auto& q : all) if (s.empty() || std::hypot(q.in - s.back().in, q.z - s.back().z) > 1e-6) s.push_back(q);
    BRepBuilderAPI_Sewing sew(1e-5); const double cx = x - r, cy = y - r; const gp_Pnt at[4] = {{cx, cy, 0}, {-cx, cy, 0}, {-cx, -cy, 0}, {cx, -cy, 0}};
    auto on = [&](int k, double turn, const Step& q) { const double w = (k + turn) * kPi / 2; return gp_Pnt(at[k].X() + (r - q.in) * std::cos(w), at[k].Y() + (r - q.in) * std::sin(w), q.z); };
    for (size_t i = 0; i + 1 < s.size(); ++i) for (int k = 0; k < 4; ++k) {
        sew.Add(BRepPrimAPI_MakeRevol(BRepBuilderAPI_MakeEdge(on(k, 0, s[i]), on(k, 0, s[i + 1])).Edge(), gp_Ax1(at[k], gp_Dir(0, 0, 1)), kPi / 2).Shape());
        const int n = (k + 1) % 4; BRepBuilderAPI_MakePolygon p; for (auto& q : {on(k, 1, s[i]), on(n, 0, s[i]), on(n, 0, s[i + 1]), on(k, 1, s[i + 1])}) p.Add(q); p.Close(); sew.Add(BRepBuilderAPI_MakeFace(p.Wire(), true).Face());
    }
    for (auto* q : {&s.front(), &s.back()}) {
        BRepBuilderAPI_MakeWire w; for (int k = 0; k < 4; ++k) {
            w.Add(BRepBuilderAPI_MakeEdge(gp_Circ(gp_Ax2(gp_Pnt(at[k].X(), at[k].Y(), q->z), gp_Dir(0, 0, 1)), r - q->in), on(k, 0, *q), on(k, 1, *q)).Edge());
            w.Add(BRepBuilderAPI_MakeEdge(on(k, 1, *q), on((k + 1) % 4, 0, *q)).Edge());
        }
        sew.Add(BRepBuilderAPI_MakeFace(w.Wire(), true).Face());
    }
    sew.Perform(); TopExp_Explorer e(sew.SewedShape(), TopAbs_SHELL); if (!e.More()) fail("The grid box did not work. Use other sizes");
    TopoDS_Solid out = BRepBuilderAPI_MakeSolid(TopoDS::Shell(e.Current())).Solid(); BRepLib::OrientClosedSolid(out); return out;
}
TopoDS_Shape moved(const TopoDS_Shape& s, double x, double y) { gp_Trsf t; t.SetTranslation(gp_Vec(x, y, 0)); return BRepBuilderAPI_Transform(s, t, true).Shape(); }
}
GridSize gridSize(const GridShape& g) {
    if (g.columns < 1 || g.rows < 1 || g.columns * g.rows > 100) fail("A grid box must have 1 to 100 cells");
    if (!(g.grid >= 20 && g.grid <= 200)) fail("The size of a cell must be from 20 to 200 mm");
    if (g.magnets && !(g.magnet >= 1 && g.magnet <= 9 && g.magnetDepth >= 0.2 && g.magnetDepth <= 4)) fail("A magnet must have a diameter from 1 to 9 mm and a depth from 0.2 to 4 mm");
    GridSize s; const double side = g.plate ? 0 : 2 * kPlay; s.x = g.columns * g.grid - side; s.y = g.rows * g.grid - side;
    if (g.plate) { if (!(g.floor >= 0 && g.floor <= 50)) fail("The floor of a plate must be from 0 to 50 mm"); if (g.magnets && g.floor < g.magnetDepth + 0.4) fail("The floor is too thin for the magnets"); s.z = g.floor + 4.4; return s; }
    if (!(g.wall >= 0.4 && g.wall <= 2.6)) fail("The wall must be from 0.4 to 2.6 mm");
    if (!(g.floor >= 0.4 && g.floor <= 50)) fail("The floor must be from 0.4 to 50 mm");
    if (g.spacesX < 1 || g.spacesY < 1 || g.spacesX > 50 || g.spacesY > 50) fail("The number of spaces must be from 1 to 50");
    if ((s.x - (g.spacesX + 1) * g.wall) / g.spacesX < 3 || (s.y - (g.spacesY + 1) * g.wall) / g.spacesY < 3) fail("The spaces are too small. Use fewer spaces");
    const double high = g.units * g.unit; if (!(high <= 1000)) fail("The box is too high"); if (!(high >= kFoot + g.floor + (g.flat ? 1 : 5))) fail("The box is too low. Use more units"); s.z = high + (g.flat ? 0 : kLip); return s;
}
TopoDS_Shape makeGrid(const gp_Ax3& ax, const GridShape& g) {
    try {
        const GridSize size = gridSize(g); const double x = size.x / 2, y = size.y / 2, cell = g.grid / 2; TopoDS_Shape out; BRep_Builder k;
        auto cells = [&](const TopoDS_Shape& one) { TopoDS_Compound c; k.MakeCompound(c); for (int i = 0; i < g.columns; ++i) for (int j = 0; j < g.rows; ++j) for (TopExp_Explorer e(one, TopAbs_SOLID); e.More(); e.Next()) k.Add(c, moved(e.Current(), (2 * i + 1 - g.columns) * cell, (2 * j + 1 - g.rows) * cell)); return c; };
        auto magnets = [&](double z) { TopoDS_Compound c; k.MakeCompound(c); const double d = cell - 8; for (int i : {-1, 1}) for (int j : {-1, 1}) k.Add(c, BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(i * d, j * d, z), gp_Dir(0, 0, 1)), g.magnet / 2, g.magnetDepth).Shape()); return c; };
        if (g.plate) {
            const double f = g.floor, over = 0.25;   // The opening starts below the plate and stops above it, so that no faces agree.
            out = stack(x, y, kCorner + kPlay, {{0, 0}, {0, size.z}});
            const Steps low = f > 0 ? Steps{{2.85, f}} : Steps{{2.85, -1}, {2.85, 0}}; Steps s = low; for (const Step& q : {Step{2.15, f + 0.7}, {2.15, f + 2.5}, {over, size.z}, {over, size.z + 1}}) s.push_back(q);
            out = boolean(out, cells(stack(cell, cell, kCorner + kPlay, s)), '-');
            if (g.magnets) out = boolean(out, cells(magnets(f - g.magnetDepth)), '-');
        } else {
            const double high = g.units * g.unit, w = g.wall, half = cell - kPlay, bottom = kFoot + g.floor, ease = std::min(1.0, (kCorner - w) / 2);
            const TopoDS_Shape foot = stack(half, half, kCorner, {{2.95, 0}, {2.15, 0.8}, {2.15, 2.6}, {0, kFoot}});
            Steps in{{w + ease, bottom}, {w, bottom + ease}};
            if (g.flat) { in.push_back({w, high}); in.push_back({w, high + 1}); }
            else for (const Step& q : {Step{w, high - 1.2 - (2.6 - w)}, {2.6, high - 1.2}, {2.6, high}, {1.9, high + 0.7}, {1.9, high + 2.5}, {kTop, high + kLip}, {kTop, high + kLip + 1}}) in.push_back(q);
            out = boolean(stack(x, y, kCorner, {{0, kFoot}, {0, size.z}}), stack(x, y, kCorner, in), '-');
            TopoDS_Compound walls; k.MakeCompound(walls); const double end = w / 2, from = bottom - g.floor / 2; bool any = false;   // The walls start in the floor and stop in the outer walls.
            auto wall = [&](double at, bool along) { const gp_Pnt a = along ? gp_Pnt(at - w / 2, end - y, from) : gp_Pnt(end - x, at - w / 2, from), b = along ? gp_Pnt(at + w / 2, y - end, high) : gp_Pnt(x - end, at + w / 2, high); k.Add(walls, BRepPrimAPI_MakeBox(a, b).Shape()); any = true; };
            for (int i = 1; i < g.spacesX; ++i) wall(-x + w / 2 + (2 * x - w) * i / g.spacesX, true);
            for (int i = 1; i < g.spacesY; ++i) wall(-y + w / 2 + (2 * y - w) * i / g.spacesY, false);
            if (any) out = boolean(out, walls, '+');
            out = boolean(out, cells(foot), '+');
            if (g.magnets) out = boolean(out, cells(magnets(0)), '-');
        }
        gp_Trsf t; t.SetTransformation(ax, gp_Ax3()); return BRepBuilderAPI_Transform(out, t, true).Shape();
    } catch (const Standard_Failure&) { fail("The grid box did not work. Use other sizes"); }
}
}
