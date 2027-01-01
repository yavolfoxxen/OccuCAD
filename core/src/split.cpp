// SPDX-License-Identifier: LGPL-2.1-or-later
// Divides a solid with a plane or with the lines of a sketch.
// Each case makes a tool: one solid that has all the material of one side. Then two booleans give the two sides.
#include "kernel.h"
#include <BRepAdaptor_Curve.hxx>
#include <BRepAlgoAPI_Splitter.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepClass_FaceClassifier.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRepTools_WireExplorer.hxx>
#include <Standard_Failure.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <algorithm>
#include "stop.h"
#include <cmath>

namespace vrcad {
namespace {
constexpr double kEdge = 1;   // The tool is larger than the solid by this distance (mm).
[[noreturn]] void fail(const std::string& s) { throw KernelError{s}; }
struct Range { double x0 = 1e300, x1 = -1e300, y0 = 1e300, y1 = -1e300, z0 = 1e300, z1 = -1e300; void add(double x, double y) { x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); } };
// The box of the solid in the axes of the plane
Range rangeOf(const TopoDS_Shape& s, const gp_Ax3& a) {
    Vec3 lo, hi; exactBounds(s, lo, hi); Range r;
    for (int i = 0; i < 8; ++i) { const gp_Vec v(a.Location(), gp_Pnt(i & 1 ? hi.x : lo.x, i & 2 ? hi.y : lo.y, i & 4 ? hi.z : lo.z)); r.add(v.Dot(a.XDirection()), v.Dot(a.YDirection())); const double z = v.Dot(a.Direction()); r.z0 = std::min(r.z0, z); r.z1 = std::max(r.z1, z); }
    return r;
}
TopoDS_Face sheet(const gp_Ax3& a, const Range& r, double more) { return BRepBuilderAPI_MakeFace(gp_Pln(a), r.x0 - more, r.x1 + more, r.y0 - more, r.y1 + more).Face(); }
TopoDS_Shape through(const TopoDS_Shape& f, const gp_Ax3& a, const Range& r) {   // From below the solid to above it
    gp_Trsf t; t.SetTranslation(gp_Vec(a.Direction()) * (r.z0 - kEdge)); return BRepPrimAPI_MakePrism(f.Moved(TopLoc_Location(t)), gp_Vec(a.Direction()) * (r.z1 - r.z0 + 2 * kEdge)).Shape();
}
}
Halves splitByPlane(const TopoDS_Shape& s, const gp_Ax3& a) {
    const char* text = "The plane does not cut the solid. Change the distance or the plane"; const Range r = rangeOf(s, a);
    if (r.z0 > -1e-5 || r.z1 < 1e-5) fail(text);
    return halves(s, BRepPrimAPI_MakePrism(sheet(a, r, kEdge), gp_Vec(a.Direction()) * (r.z1 + kEdge)).Shape(), text);
}
Halves splitByShape(const TopoDS_Shape& s, const TopoDS_Shape& face, const gp_Ax3& a) { return halves(s, through(face, a, rangeOf(s, a)), "The shape of the sketch does not cut the solid"); }
Halves splitByLine(const TopoDS_Shape& s, const TopoDS_Shape& line, const gp_Ax3& a) {
    const char* text = "The line must go through the solid and must not touch itself"; const Range body = rangeOf(s, a); Range r = body;
    TopTools_ListOfShape faces, lines; gp_Pnt p; gp_Vec v, side; gp_Pnt middle; double longest = -1; std::vector<std::pair<gp_Pnt, gp_Vec>> ends;
    auto put = [&](const gp_Pnt& q) { const gp_Vec d(a.Location(), q); r.add(d.Dot(a.XDirection()), d.Dot(a.YDirection())); };
    for (BRepTools_WireExplorer e(TopoDS::Wire(line)); e.More(); e.Next()) {
        BRepAdaptor_Curve c(e.Current()); const bool back = e.Current().Orientation() == TopAbs_REVERSED; double from = c.FirstParameter(), to = c.LastParameter(); if (back) std::swap(from, to);
        auto at = [&](double t) { c.D1(t, p, v); if (back) v.Reverse(); if (v.Magnitude() < 1e-9) fail(text); return std::pair{p, v.Normalized()}; };
        for (int i = 0; i <= 24; ++i) put(c.Value(from + (to - from) * i / 24));
        auto b = at(from), m = at((from + to) / 2), z = at(to); b.second.Reverse(); if (ends.empty()) ends = {b, z}; else ends[1] = z;
        if (const double d = b.first.Distance(z.first); d > longest) { longest = d; middle = m.first; side = gp_Vec(a.Direction()).Crossed(m.second); }   // The left side of the line
        lines.Append(e.Current());
    }
    if (ends.empty()) fail(text);
    const double size = std::hypot(r.x1 - r.x0, r.y1 - r.y0) + 2 * kEdge;   // The ends go straight on until they are out of the sheet.
    for (auto& [q, d] : ends) lines.Append(BRepBuilderAPI_MakeEdge(q, q.Translated(d * (size * 2))).Edge());
    faces.Append(sheet(a, r, size / 2)); BRepAlgoAPI_Splitter k; k.SetArguments(faces); k.SetTools(lines); Progress g; k.Build(g.range()); if (k.HasErrors()) fail(text);
    TopoDS_Shape left; int n = 0;
    for (TopExp_Explorer e(k.Shape(), TopAbs_FACE); e.More(); e.Next(), ++n) if (BRepClass_FaceClassifier(TopoDS::Face(e.Current()), middle.Translated(side * 1e-3), 1e-6).State() == TopAbs_IN) left = e.Current();
    if (n != 2 || left.IsNull()) fail(text);
    return halves(s, through(left, a, body), text);
}
Halves halves(const TopoDS_Shape& s, const TopoDS_Shape& tool, const char* text) {
    Halves out; const double all = volume(s), low = 1e-7 * all;
    try { out.front = boolean(s, tool, '&'); out.back = boolean(s, tool, '-'); } catch (const KernelError&) { fail(text); }
    const double a = volume(out.front), b = volume(out.back); if (a < low || b < low) fail(text);
    if (std::fabs(a + b - all) > 0.01 * all) fail("The solid cannot be divided here. Move the plane or the line a little");
    return out;
}
}
