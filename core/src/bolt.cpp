// SPDX-License-Identifier: LGPL-2.1-or-later
// Bolts and nuts with a thread. This is our own code. docs/research/SCREW_SIZES.md has the source of the sizes.
#include "kernel.h"
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <TopExp.hxx>
#include <algorithm>
#include <cmath>
namespace vrcad {
namespace {
constexpr double kPi = 3.14159265358979323846;
[[noreturn]] void fail(const std::string& m) { throw KernelError(m); }
struct Coarse { double d, pitch; };
const Coarse kCoarse[] = {{1.6, 0.35}, {2, 0.4}, {2.5, 0.45}, {3, 0.5}, {4, 0.7}, {5, 0.8}, {6, 1}, {8, 1.25}, {10, 1.5}, {12, 1.75}, {14, 2}, {16, 2}, {18, 2.5}, {20, 2.5}, {22, 2.5}, {24, 3}, {27, 3}, {30, 3.5}, {36, 4}, {42, 4.5}, {48, 5}, {56, 5.5}, {64, 6}};
struct Sizes { double d, width, head, nut; };   // The width across the flat sides, the height of the head, the height of the nut
const Sizes kSizes[] = {{2, 4, 1.4, 1.6}, {2.5, 5, 1.7, 2}, {3, 5.5, 2, 2.4}, {4, 7, 2.8, 3.2}, {5, 8, 3.5, 4.7}, {6, 10, 4, 5.2}, {8, 13, 5.3, 6.8}, {10, 16, 6.4, 8.4}};
double tenth(double x) { return std::round(x * 10) / 10; }
TopoDS_Shape block(const gp_Ax3& a, double width, double height, bool round) {
    if (round) return makeCylinder(a, width / 2, height);
    BRepBuilderAPI_MakePolygon w; const double r = width / std::sqrt(3);
    for (int i = 0; i < 6; ++i) w.Add(a.Location().Translated(gp_Vec(a.XDirection()) * (r * std::cos(i * kPi / 3)) + gp_Vec(a.YDirection()) * (r * std::sin(i * kPi / 3))));
    w.Close(); return BRepPrimAPI_MakePrism(BRepBuilderAPI_MakeFace(w.Wire()).Face(), gp_Vec(a.Direction()) * height).Shape();
}
gp_Ax3 up(const gp_Ax3& a, double z) { gp_Ax3 b = a; b.Translate(gp_Vec(a.Direction()) * z); return b; }
TopoDS_Shape threaded(const TopoDS_Shape& s, double r, const BoltShape& b) {
    TopTools_IndexedMapOfShape m; TopExp::MapShapes(s, TopAbs_FACE, m);
    for (int i = 1; i <= m.Extent(); ++i) { const EdgeSig e = faceSig(s, i); if (e.kind == 12 && std::fabs(e.radius - r) < 1e-7) return cutThread(s, i, b.pitch, 0, b.left, false, b.gap); }
    fail("The thread has no space. Use a longer part or a smaller pitch");
}
}
double coarsePitch(double d) {
    const Coarse* best = kCoarse; for (auto& q : kCoarse) if (std::fabs(q.d - d) < std::fabs(best->d - d)) best = &q; return best->pitch;
}
BoltShape boltSizes(double d) {
    BoltShape b; b.diameter = d; b.pitch = coarsePitch(d); b.width = std::max(0.1, tenth(1.6 * d)); b.head = std::max(0.1, tenth(0.65 * d)); b.nut = std::max(0.1, tenth(0.85 * d));
    for (auto& q : kSizes) if (std::fabs(q.d - d) < 1e-9) { b.width = q.width; b.head = q.head; b.nut = q.nut; }
    return b;
}
TopoDS_Shape makeBolt(const gp_Ax3& a, const BoltShape& b) {
    const double r = b.diameter / 2, depth = b.pitch * 17.0 / 24 * std::sqrt(3) / 2 + b.gap;
    if (!(r > 1e-3) || !(b.length > 1e-3) || !(b.head > 1e-3) || !(b.pitch > 1e-3)) fail("The sizes must be more than zero");
    if (depth > 0.8 * r) fail("The pitch is too large for this diameter");
    if (b.width < b.diameter + 1e-3) fail("The head must be wider than the thread");
    const double cone = b.chamfer ? depth : 0; if (b.length < cone + b.pitch) fail("The bolt is too short for this pitch");
    TopoDS_Shape rod = makeCylinder(up(a, b.head), r, b.length - cone); if (cone > 0) rod = boolean(rod, makeCone(up(a, b.head + b.length - cone), r, r - cone, cone), '+');
    return threaded(boolean(block(a, b.width, b.head, b.round), rod, '+'), r, b);
}
TopoDS_Shape makeNut(const gp_Ax3& a, const BoltShape& b) {
    const double depth = b.pitch * 5.0 / 8 * std::sqrt(3) / 2, r = b.diameter / 2 - depth, outer = b.diameter / 2 + b.gap;
    if (!(r > 1e-3) || !(b.nut > 1e-3) || !(b.pitch > 1e-3)) fail("The sizes must be more than zero");
    if (depth > 0.4 * b.diameter) fail("The pitch is too large for this diameter");
    if (b.width / 2 < outer + 0.05 * b.diameter) fail("The nut must be wider than the thread");
    const double cone = b.chamfer ? outer - r : 0; if (b.nut < 2 * cone + 0.5 * b.pitch) fail("The nut is too low for this pitch");
    TopoDS_Shape s = boolean(block(a, b.width, b.nut, b.round), makeCylinder(a, r, b.nut), '-');
    if (cone > 0) { s = boolean(s, makeCone(a, r + cone, r, cone), '-'); s = boolean(s, makeCone(up(a, b.nut - cone), r, r + cone, cone), '-'); }
    return threaded(s, r, b);
}
}
