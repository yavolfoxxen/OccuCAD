// SPDX-License-Identifier: LGPL-2.1-or-later
// A lid for a box. The rim is the flat face around the opening, at Z = 0 of the plane "a", and the lid is above it.
// The edge of the lid goes into the opening. Each outline comes from the opening: taper() moves it exactly, also with round corners.
#include "kernel.h"
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepTools.hxx>
#include <gp_Pln.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Face.hxx>
#include <BRep_Builder.hxx>
#include <array>
#include <algorithm>
#include <cmath>
namespace vrcad {
namespace {
[[noreturn]] void fail(const std::string& s) { throw KernelError{s}; }
int solids(const TopoDS_Shape& s) { int n = 0; for (TopExp_Explorer e(s, TopAbs_SOLID); e.More(); e.Next()) ++n; return n; }
// The origin is the point of the plane that is nearest to the origin of the part, and X goes along an axis of the part. Thus the places of the screws stay if the face changes.
gp_Ax3 frameOf(const FaceInfo& q, double z) {
    const gp_Dir n(q.normal.x, q.normal.y, q.normal.z); const gp_Vec v(n); const gp_Pnt o = gp_Pnt(0, 0, 0).Translated(v * (gp_Vec(q.origin.x, q.origin.y, q.origin.z).Dot(v) + z));
    return gp_Ax3(o, n, std::fabs(n.X()) > 0.9 ? gp_Dir(0, 1, 0) : gp_Dir(1, 0, 0));
}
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
gp_Pnt on(const gp_Ax3& a, V2 p, double z) { return a.Location().Translated(gp_Vec(a.XDirection()) * p.x + gp_Vec(a.YDirection()) * p.y + gp_Vec(a.Direction()) * z); }
TopoDS_Shape together(const std::vector<TopoDS_Shape>& l) { TopoDS_Compound c; BRep_Builder b; b.MakeCompound(c); for (auto& x : l) b.Add(c, x); return c; }
struct Outline {   // The lines around a flat area, in the axes of the plane
    std::vector<std::array<V2, 2>> lines;
    Outline(const TopoDS_Shape& f, const gp_Ax3& a) {
        const Mesh m = tessellate(f, std::max(0.005, diagonal(f) / 5000)); auto at = [&](const std::vector<float>& l, size_t k) { const gp_Vec v(a.Location(), gp_Pnt(l[k], l[k + 1], l[k + 2])); return V2{v.Dot(a.XDirection()), v.Dot(a.YDirection())}; };
        for (auto& l : m.edges) for (size_t i = 0; i + 5 < l.size(); i += 3) lines.push_back({at(l, i), at(l, i + 3)});
    }
    bool in(V2 p) const { bool r = false; for (auto& [a, b] : lines) if ((a.y > p.y) != (b.y > p.y) && p.x < a.x + (b.x - a.x) * (p.y - a.y) / (b.y - a.y)) r = !r; return r; }
    double edge(V2 p) const { double best = 1e300; for (auto& [a, b] : lines) { const double x = b.x - a.x, y = b.y - a.y, l = x * x + y * y, t = l > 0 ? std::clamp(((p.x - a.x) * x + (p.y - a.y) * y) / l, 0.0, 1.0) : 0; best = std::min(best, std::hypot(p.x - a.x - t * x, p.y - a.y - t * y)); } return best; }
    // The points that are the farthest in the direction of the corners of the smallest rectangle around the outline: the corners of a box, or four points of a circle
    std::vector<V2> corners() const {
        double best = 1e300, c = 1, n = 0; std::array<double, 4> r{}; const size_t skip = lines.size() / 300 + 1;
        auto box = [&](double c, double n) { std::array<double, 4> q{1e300, -1e300, 1e300, -1e300}; for (auto& l : lines) { const V2 p = l[0]; const double u = p.x * c + p.y * n, v = p.y * c - p.x * n; q = {std::min(q[0], u), std::max(q[1], u), std::min(q[2], v), std::max(q[3], v)}; } return q; };
        auto test = [&](double x, double y) { const auto q = box(x, y); const double k = (q[1] - q[0]) * (q[3] - q[2]); if (k < best * (1 - 1e-6)) { best = k; c = x; n = y; r = q; } };
        test(1, 0); for (size_t i = 0; i < lines.size(); i += skip) { const double x = lines[i][1].x - lines[i][0].x, y = lines[i][1].y - lines[i][0].y, l = std::hypot(x, y); if (l > 1e-6) test(x / l, y / l); }
        std::vector<V2> out; const double w = std::max(r[1] - r[0], 1e-9), h = std::max(r[3] - r[2], 1e-9);
        for (auto [s, t] : {std::pair{-1, -1}, {1, -1}, {1, 1}, {-1, 1}}) {
            double far = -1e300; V2 p{0, 0}; for (auto& l : lines) { const V2 q = l[0]; const double u = q.x * c + q.y * n, v = q.y * c - q.x * n, k = s * (u - (r[0] + r[1]) / 2) / w + t * (v - (r[2] + r[3]) / 2) / h; if (k > far + 1e-9) { far = k; p = q; } }
            out.push_back(p);
        }
        return out;
    }
};
// The length of a post from the plane to the bottom of the box (side -1), or to the top of the lid (side 1). Without a bottom, it is "least".
double postLength(const Mesh& m, const gp_Ax3& a, V2 p, double r, int side, double least) {
    double out = 0; const gp_Vec d = gp_Vec(a.Direction()) * side;
    for (int k = 0; k <= 16; ++k) {
        const double t = k * std::acos(-1.0) / 8, q = k ? r * 0.98 : 0; const gp_Pnt o = on(a, {p.x + q * std::cos(t), p.y + q * std::sin(t)}, side * 1e-3);
        const MeshHit h = rayMesh(m, {o.X(), o.Y(), o.Z()}, {d.X(), d.Y(), d.Z()}); if (h.tri >= 0 && h.n.x * d.X() + h.n.y * d.Y() + h.n.z * d.Z() < 0) out = std::max(out, h.t + 1e-3);   // The ray comes from the empty space.
    }
    return out > 0 ? out : least;
}
TopoDS_Shape pillar(const gp_Ax3& a, V2 p, double r, double from, double to) { return BRepPrimAPI_MakeCylinder(gp_Ax2(on(a, p, from), a.Direction(), a.XDirection()), r, to - from).Shape(); }
const char* const kFar = "A screw is too near to the outside. Move the post or use a smaller screw";
// The places of the posts. outer: the outline of the box on the plane. hole: the openings
std::vector<V2> screwPlaces(const LidScrews& q, const std::vector<TopoDS_Shape>& holes, const std::vector<TopoDS_Shape>& outer, const gp_Ax3& a) {
    std::vector<Outline> in, out; for (auto& f : holes) in.emplace_back(f, a); for (auto& f : outer) out.emplace_back(f, a);
    const double r = std::max(q.post, q.head) / 2; std::vector<V2> at = q.at;
    if (q.automatic) {   // Near the corners of the largest opening. The posts go into the wall a little, so that they are stable.
        at.clear(); size_t big = 0; double most = -1; for (size_t i = 0; i < holes.size(); ++i) if (const double v = volume(extrude(holes[i], a.Direction(), 0, 1)); v > most) { most = v; big = i; }
        double wall = 1e300; for (auto& l : in[big].lines) for (auto& o : out) if (o.in(l[0])) wall = std::min(wall, o.edge(l[0]));
        const double c = std::max(0.4 * q.post, r + 0.3 - wall);   // A large head needs more distance to the outside.
        try { for (V2 p : Outline(moved(holes.at(big), a, -c), a).corners()) if (std::all_of(at.begin(), at.end(), [&](V2 x) { return std::hypot(x.x - p.x, x.y - p.y) > 2 * r + 1; })) at.push_back(p); } catch (const KernelError&) {}
        if (at.size() < 2) fail("There is no space for two posts of this size. Use a smaller screw");
    }
    if (at.empty()) fail("Set one screw or more in the opening");
    for (size_t i = 0; i < at.size(); ++i) {
        if (std::none_of(in.begin(), in.end(), [&](auto& o) { return o.in(at[i]); })) fail("A screw is not in the opening. Move the post");
        for (auto& o : out) if (o.in(at[i]) && o.edge(at[i]) < r + 0.2) fail(kFar);
        for (size_t k = 0; k < i; ++k) if (std::hypot(at[i].x - at[k].x, at[i].y - at[k].y) < 2 * r + 0.2) fail("Two screws are too near to each other");
    }
    return at;
}
// The cylinders with this radius. If a cylinder only touches a wall, it gets a slightly larger radius, because the result would not be a correct solid.
double touchFree(double r, V2 p, const std::vector<Outline>& l) { for (auto& o : l) if (std::fabs(o.edge(p) - r) < 0.02) return r + 0.05; return r; }
void addScrews(Lidded& out, const LidSpec& s, const std::vector<TopoDS_Shape>& holes, const gp_Ax3& a) {
    const LidScrews& q = s.screws; const gp_Dir up = a.Direction(); const double big = diagonal(out.box) + diagonal(out.lid) + 10; std::vector<Outline> walls; for (auto& h : holes) walls.emplace_back(h, a);
    Mesh box = tessellate(out.box, 0.02), lid = tessellate(out.lid, 0.02); if (box.bvh.nodes.empty()) buildBvh(box); if (lid.bvh.nodes.empty()) buildBvh(lid);
    std::vector<TopoDS_Shape> posts, columns, cut, above; const double least = std::max(q.deep, q.nutWidth > 0 ? q.nutAt + q.nutHeight : 0) + 2;
    const double column = std::max(q.post, q.head > 0 ? q.head + 3 : 0) / 2; gp_Ax3 down = a;
    for (V2 p : out.at) {
        const double r = touchFree(q.post / 2, p, walls), length = postLength(box, a, p, r, -1, least); if (length < q.deep + 0.4 && q.deep > 0) fail("The box is too low for this screw. Use a smaller depth of the hole");
        posts.push_back(pillar(a, p, r, -length, 0));
        NutPocket nut; if (q.nutWidth > 0) {   // The slot is open to the middle of the box.
            V2 m{0, 0}; double n = 0; for (auto& w : walls) if (w.in(p)) for (auto& l : w.lines) { const double k = std::hypot(l[1].x - l[0].x, l[1].y - l[0].y); m.x += (l[0].x + l[1].x) / 2 * k; m.y += (l[0].y + l[1].y) / 2 * k; n += k; }
            nut.width = q.nutWidth; nut.depth = q.nutHeight; nut.start = {q.nutAt}; nut.angle = n > 0 ? std::atan2(m.y / n - p.y, m.x / n - p.x) * 180 / std::acos(-1.0) : 0; nut.slot = q.post / 2 + 1;
        }
        cut.push_back(vrcad::holes({p}, down, q.hole, q.deep, 0, 0, false, q.nutWidth > 0 ? &nut : nullptr));
        const gp_Pnt o = on(a, p, big); const MeshHit h = rayMesh(lid, {o.X(), o.Y(), o.Z()}, {-up.X(), -up.Y(), -up.Z()}); if (h.tri < 0 || big - h.t < 0.1) fail("The lid has no surface above a screw"); const double top = big - h.t;
        if (s.depth > 0) { const double c = touchFree(column, p, walls); columns.push_back(pillar(a, p, c, 0, postLength(lid, a, p, c, 1, top / 2))); }   // The lid is hollow, so it also needs a post.
        const double seat = q.head > 0 && !q.cone && s.depth > 0 ? std::max(q.headDepth, top - std::max(s.thickness, 2.0)) : q.headDepth;   // A usual screw then has the correct length.
        if (q.head > 0 && top - (q.cone ? (q.head - q.through) / 2 : seat) < 0.4) fail("The lid is too thin for the head of the screw. Use a thicker lid or a different head");
        above.push_back(pillar(a, p, q.through / 2, -s.lip - 1, top + 1));
        if (q.head > 0) { gp_Ax3 t = a; t.Translate(gp_Vec(up) * top); above.push_back(vrcad::holes({p}, t, q.through, top, q.head, seat, q.cone)); if (!q.cone) above.push_back(pillar(a, p, q.head / 2, top - 0.01, top + 1)); }
    }
    const int boxes = solids(out.box); for (auto& x : posts) out.box = boolean(out.box, x, '+');
    if (solids(out.box) != boxes) fail("A post does not touch the box. Move it to a wall");
    out.box = boolean(out.box, together(cut), '-'); for (auto& x : columns) out.lid = boolean(out.lid, x, '+'); for (auto& x : above) out.lid = boolean(out.lid, x, '-');
}
double wallAt(const TopoDS_Wire& w, const TopoDS_Shape& rim) {   // The smallest wall around an opening
    double best = 1e300; for (TopExp_Explorer e(rim, TopAbs_WIRE); e.More(); e.Next()) if (!e.Current().IsSame(w)) { BRepExtrema_DistShapeShape d(w, e.Current()); if (d.IsDone()) best = std::min(best, d.Value()); }
    return best;
}
}
bool hasOpening(const TopoDS_Shape& s, int face) { return !openings(subFace(s, face)).empty(); }
void makeLid(const TopoDS_Shape& s, int face, const LidSpec& q, Lidded& out) {
    if (!(q.thickness >= 0.2 && q.thickness <= 1000)) fail("The thickness must be from 0.2 to 1000 mm");
    if (!(q.lip >= 0.5 && q.lip <= 1000)) fail("The height of the edge must be from 0.5 to 1000 mm");
    if (!(q.width >= 0.2 && q.width <= 1000)) fail("The width of the edge must be from 0.2 to 1000 mm");
    if (!(q.gap >= 0 && q.gap <= 10)) fail("The gap must be from 0 to 10 mm");
    if (q.ridge != 0 && !(q.ridge >= 0.1 && q.ridge <= 5)) fail("The size of the snap must be from 0.1 to 5 mm");
    const FaceInfo top = faceInfo(s, face); if (!top.planar) fail("Select a flat face");
    const gp_Ax3 a = [&] { FaceInfo t = top; const gp_Trsf back = q.move.Inverted(); gp_Pnt o(t.origin.x, t.origin.y, t.origin.z); gp_Vec n(t.normal.x, t.normal.y, t.normal.z); o.Transform(back); n.Transform(back); t.origin = {o.X(), o.Y(), o.Z()}; t.normal = {n.X(), n.Y(), n.Z()}; return frameOf(t, -q.depth).Transformed(q.move); }(); const gp_Dir up = a.Direction(); TopoDS_Shape inside; std::vector<TopoDS_Shape> rims;   // inside: the limit for the parts of the edge in the lid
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
        std::vector<TopoDS_Shape> holes, outer; for (auto& rim : rims) { bool any = false; for (auto& w : openings(rim)) { holes.push_back(filled(w, a)); any = true; } if (any) outer.push_back(filled(BRepTools::OuterWire(TopoDS::Face(rim)), a)); }
        out.plane = a; out.opening = together(holes); const bool screws = q.screws.deep > 0; if (screws) out.at = screwPlaces(q.screws, holes, outer, a);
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
            if (screws) for (V2 p : out.at) edge = boolean(edge, pillar(a, p, q.screws.post / 2 + std::max(q.gap, 0.05), -q.lip - 1, 0), '-');   // The edge stops at each post.
            if (q.depth > 0) {   // A shelf in the lid holds the edge, because the lid is hollow too.
                const TopoDS_Shape wide = moved(hole, a, std::min(wall / 2, q.width)); TopoDS_Shape shelf = extrude(ring(wide, inner, a), up, 0, q.width);
                if (!inside.IsNull() && !within(inside, wide, gp_Vec(up) * q.width)) shelf = boolean(shelf, inside, '&');
                edge = boolean(edge, shelf, '+'); 
            }
            out.lid = boolean(out.lid, edge, '+'); 
        }
        if (!edges) fail(why);
        if (screws) addScrews(out, q, holes, a);
        if (solids(out.lid) != 1 || solids(out.box) != boxes) fail("The edge of the lid does not fit this box. Change the sizes of the edge");
    } catch (const Standard_Failure&) { fail("The app could not make this lid. Change the sizes"); }
}
}
