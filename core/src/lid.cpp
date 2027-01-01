// SPDX-License-Identifier: LGPL-2.1-or-later
// A lid for a box. The rim is the flat face around the opening, at Z = 0 of the plane "a", and the lid is above it.
// The edge of the lid goes into the opening. Each outline comes from the opening: taper() moves it exactly, also with round corners.
#include "kernel.h"
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepTools.hxx>
#include <gp_Pln.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <algorithm>
#include <cmath>
namespace vrcad {
namespace {
[[noreturn]] void fail(const std::string& s) { throw KernelError{s}; }
int solids(const TopoDS_Shape& s) { int n = 0; for (TopExp_Explorer e(s, TopAbs_SOLID); e.More(); e.Next()) ++n; return n; }
gp_Ax3 frameOf(const FaceInfo& q, double z) { gp_Ax3 a(gp_Pnt(q.origin.x, q.origin.y, q.origin.z), gp_Dir(q.normal.x, q.normal.y, q.normal.z)); a.Translate(gp_Vec(a.Direction()) * z); return a; }
std::vector<TopoDS_Wire> openings(const TopoDS_Shape& face) {
    const TopoDS_Face f = TopoDS::Face(face); const TopoDS_Wire o = BRepTools::OuterWire(f); std::vector<TopoDS_Wire> out;
    for (TopExp_Explorer e(f, TopAbs_WIRE); e.More(); e.Next()) if (!e.Current().IsSame(o)) out.push_back(TopoDS::Wire(e.Current()));
    return out;
}
TopoDS_Shape filled(const TopoDS_Wire& w, const gp_Ax3& a) {   // The full area in an outline
    BRepBuilderAPI_MakeFace m(gp_Pln(a), w); if (!m.IsDone()) fail("The opening has no closed outline");
    TopoDS_Face f = m.Face(); if (volume(extrude(f, a.Direction(), 0, 1)) > 0 && !BRepTools::OuterWire(f).IsNull()) return f;
    fail("The opening has no closed outline");
}
std::vector<int> flatAt(const TopoDS_Shape& s, const gp_Ax3& a) {   // The faces of a solid that are on the plane
    std::vector<int> out; TopTools_IndexedMapOfShape m; TopExp::MapShapes(s, TopAbs_FACE, m);
    for (int i = 1; i <= m.Extent(); ++i) { const FaceInfo q = faceInfo(s, i); if (q.planar && std::fabs(q.normal.x * a.Direction().X() + q.normal.y * a.Direction().Y() + q.normal.z * a.Direction().Z()) > 1 - 1e-9 && std::fabs(gp_Vec(a.Location(), gp_Pnt(q.origin.x, q.origin.y, q.origin.z)).Dot(a.Direction())) < 1e-5) out.push_back(i); }
    return out;
}
// The outline moved by "d" to the outside (or to the inside, if negative), as a face on the plane
TopoDS_Shape moved(const TopoDS_Shape& f, const gp_Ax3& a, double d) {
    if (std::fabs(d) < 1e-9) return f;
    const double h = std::fabs(d); const TopoDS_Shape t = taper(f, a, 0, h, d < 0 ? 45 : -45); gp_Ax3 top = a; top.Translate(gp_Vec(a.Direction()) * h);
    const std::vector<int> i = flatAt(t, top); if (i.size() != 1) fail("The outline of the opening is too small");
    gp_Trsf down; down.SetTranslation(gp_Vec(a.Direction()) * -h); return subFace(t, i[0]).Moved(TopLoc_Location(down)).Oriented(TopAbs_FORWARD);
}
TopoDS_Shape ring(const TopoDS_Shape& outer, const TopoDS_Shape& inner, const gp_Ax3& a) {   // The area between two outlines
    auto wire = [](const TopoDS_Shape& f) { return BRepTools::OuterWire(TopoDS::Face(f)); };
    BRepBuilderAPI_MakeFace m(TopoDS::Face(filled(wire(outer), a)), TopoDS::Wire(wire(filled(wire(inner), a)).Reversed())); return m.Face();
}
bool within(const TopoDS_Shape& s, const TopoDS_Shape& outline, const gp_Vec& up) {   // True if the walls of a prism are in the solid
    BRepClass3d_SolidClassifier in(s); const Mesh m = tessellate(outline, std::max(0.01, diagonal(outline) / 200));
    for (auto& l : m.edges) for (size_t i = 0; i + 2 < l.size(); i += 3) for (double k : {0.5, 1.0}) { in.Perform(gp_Pnt(l[i], l[i + 1], l[i + 2]).Translated(up * k), 1e-6); if (in.State() != TopAbs_IN) return false; }
    return true;
}
// True if something of the box is below the outline of the edge, for example a post or the bottom. It looks down from the opening every 0.3 mm.
// A boolean would be exact, but needs some seconds if the box has curved walls that are parallel to the edge.
bool hits(const Mesh& box, const TopoDS_Shape& edge, const gp_Ax3& a, double lip) {
    const TopoDS_Shape in = moved(edge, a, -0.01); const Mesh m = tessellate(in, 0.01); const gp_Dir up = a.Direction();
    for (auto& l : m.edges) for (size_t i = 0; i + 5 < l.size(); i += 3) {
        const gp_Pnt p(l[i], l[i + 1], l[i + 2]), q(l[i + 3], l[i + 4], l[i + 5]); const int n = std::clamp((int)std::ceil(p.Distance(q) / 0.3), 1, 20000);
        for (int k = 0; k < n; ++k) { const gp_Pnt x = p.Translated(gp_Vec(p, q) * ((k + 0.5) / n)); const MeshHit h = rayMesh(box, {x.X(), x.Y(), x.Z()}, {-up.X(), -up.Y(), -up.Z()}); if (h.tri >= 0 && h.t < lip - 1e-3) return true; }
    }
    return false;
}
double wallAt(const TopoDS_Wire& w, const TopoDS_Shape& rim) {   // The smallest wall around an opening
    double best = 1e300; for (TopExp_Explorer e(rim, TopAbs_WIRE); e.More(); e.Next()) if (!e.Current().IsSame(w)) { BRepExtrema_DistShapeShape d(w, e.Current()); if (d.IsDone()) best = std::min(best, d.Value()); }
    return best;
}
}
bool hasOpening(const TopoDS_Shape& s, int face) { return !openings(subFace(s, face)).empty(); }
Lidded makeLid(const TopoDS_Shape& s, int face, const LidSpec& q) {
    if (!(q.thickness >= 0.2 && q.thickness <= 1000)) fail("The thickness must be from 0.2 to 1000 mm");
    if (!(q.lip >= 0.5 && q.lip <= 1000)) fail("The height of the edge must be from 0.5 to 1000 mm");
    if (!(q.width >= 0.2 && q.width <= 1000)) fail("The width of the edge must be from 0.2 to 1000 mm");
    if (!(q.gap >= 0 && q.gap <= 10)) fail("The gap must be from 0 to 10 mm");
    if (q.ridge != 0 && !(q.ridge >= 0.1 && q.ridge <= 5)) fail("The size of the snap must be from 0.1 to 5 mm");
    const FaceInfo top = faceInfo(s, face); if (!top.planar) fail("Select a flat face");
    const gp_Ax3 a = frameOf(top, -q.depth); const gp_Dir up = a.Direction(); Lidded out; TopoDS_Shape inside; std::vector<TopoDS_Shape> rims;   // inside: the limit for the parts of the edge in the lid
    try {
        if (q.depth <= 0) {   // The lid is a plate on the rim.
            const TopoDS_Shape rim = subFace(s, face); if (openings(rim).empty()) fail("This face has no opening. Use a distance for the cut");
            rims = {rim}; out.box = s; out.lid = extrude(filled(BRepTools::OuterWire(TopoDS::Face(rim)), a), up, 0, q.thickness);
        } else {   // The top part of the solid becomes the lid.
            Halves h = splitByPlane(s, a); auto rim = [&](const TopoDS_Shape& x) { std::vector<TopoDS_Shape> v; for (int i : flatAt(x, a)) v.push_back(subFace(x, i)); return v; }; rims = rim(h.back);
            if (std::all_of(rims.begin(), rims.end(), [](auto& f) { return openings(f).empty(); })) {   // The solid is not hollow.
                inside = h.front; h.front = shell(h.front, flatAt(h.front, a), q.thickness); h.back = shell(h.back, flatAt(h.back, a), q.thickness); rims = rim(h.back);
            }
            out.box = h.back; out.lid = h.front;
        }
        Mesh box = tessellate(out.box, std::max(0.005, std::min(0.05, q.gap / 4))); if (box.bvh.nodes.empty()) buildBvh(box);
        const int boxes = solids(out.box); int edges = 0; const double out1 = q.ridge + q.gap, half = q.ridge + 2 * q.gap;   // The groove
        if (q.ridge > 0 && q.lip < out1 + half + 0.4) fail("The edge is too low for the snap. Use a higher edge");
        std::string why = "There is no opening for the edge of the lid";
        for (auto& rim : rims) for (auto& w : openings(rim)) {
            const TopoDS_Shape hole = filled(w, a); TopoDS_Shape outer, inner;
            try { outer = moved(hole, a, -q.gap); inner = moved(outer, a, -q.width); } catch (const KernelError&) { why = "The opening is too small for the edge. Use a smaller width"; continue; }   // For example the hole of a screw
            ++edges; const double wall = wallAt(w, rim); TopoDS_Shape edge = extrude(ring(outer, inner, a), up, -q.lip, 0);
            if (q.ridge > 0) {
                if (wall < out1 + 0.4) fail("The wall is too thin for the snap. Use a smaller snap or a thicker wall");
                gp_Ax3 m = a; m.Translate(gp_Vec(up) * (out1 - q.lip)); const gp_Trsf t = [&] { gp_Trsf x; x.SetTranslation(gp_Vec(up) * (out1 - q.lip)); return x; }(); const TopLoc_Location at(t);
                edge = boolean(edge, boolean(taper(moved(hole, a, q.ridge).Moved(at), m, -out1, out1, 45), extrude(inner, up, -q.lip - half, 0), '-'), '+');
                out.box = boolean(out.box, taper(moved(hole, a, out1).Moved(at), m, -half, half, 45), '-');
            }
            if (hits(box, outer, a, q.lip) || hits(box, inner, a, q.lip)) fail("The edge of the lid hits the box. Use a lower edge or a larger gap");
            if (q.depth > 0) {   // A shelf in the lid holds the edge, because the lid is hollow too.
                const TopoDS_Shape wide = moved(hole, a, std::min(wall / 2, q.width)); TopoDS_Shape shelf = extrude(ring(wide, inner, a), up, 0, q.width);
                if (!inside.IsNull() && !within(inside, wide, gp_Vec(up) * q.width)) shelf = boolean(shelf, inside, '&');
                edge = boolean(edge, shelf, '+'); 
            }
            out.lid = boolean(out.lid, edge, '+'); 
        }
        if (!edges) fail(why);
        if (solids(out.lid) != 1 || solids(out.box) != boxes) fail("The edge of the lid does not fit this box. Change the sizes of the edge");
        return out;
    } catch (const Standard_Failure&) { fail("The app could not make this lid. Change the sizes"); }
}
}
