// SPDX-License-Identifier: LGPL-2.1-or-later
// Finds a face or an edge again after the model changed. docs/DESIGN.md explains the method.
#include "kernel.h"
#include "track.h"
#include <algorithm>
#include <array>
#include <TopExp_Explorer.hxx>
#include <TopoDS_Vertex.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepBndLib.hxx>
#include <BOPTools_AlgoTools3D.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <IntTools_Context.hxx>
#include <BRepGProp.hxx>
#include <BRep_Tool.hxx>
#include <Geom2d_Curve.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopTools_ListOfShape.hxx>
#include <Bnd_Box.hxx>
#include <GCPnts_AbscissaPoint.hxx>
#include <GProp_GProps.hxx>
#include <OSD_Parallel.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <cmath>
#include <map>
#include <memory>
#include <optional>
#include <unordered_map>
namespace vrcad {
// A change keeps most faces of a solid. Thus each thread keeps the area and the middle of its faces: they need much time for a curved face.
namespace {
using Measured = std::pair<double, Vec3>;
Measured measure(const TopoDS_Face& f) { GProp_GProps g; BRepGProp::SurfaceProperties(f, g); const gp_Pnt p = g.CentreOfMass(); return {g.Mass(), {p.X(), p.Y(), p.Z()}}; }
struct Measures {
    std::unordered_map<TopoDS_Shape, Measured> now, before;   // The older half goes away when the newer half is full.
    const Measured* find(const TopoDS_Face& f) {
        if (auto i = now.find(f); i != now.end()) return &i->second;
        if (auto i = before.find(f); i != before.end()) { const Measured m = i->second; return &put(f, m); }
        return nullptr;
    }
    const Measured& put(const TopoDS_Face& f, const Measured& m) { if (now.size() >= 2000) { before = std::move(now); now.clear(); } return now.emplace(f, m).first->second; }
};
thread_local Measures measures;
}
std::pair<double, Vec3> areaAndMiddle(const TopoDS_Face& f) { const Measured* m = measures.find(f); return m ? *m : measures.put(f, measure(f)); }
void measureFaces(const TopoDS_Shape& s) {
    TopTools_IndexedMapOfShape all; TopExp::MapShapes(s, TopAbs_FACE, all); std::vector<TopoDS_Face> l; for (int i = 1; i <= all.Extent(); ++i) if (const TopoDS_Face f = TopoDS::Face(all(i)); !measures.find(f)) l.push_back(f);
    if (l.size() < 8) return;
    std::vector<std::optional<Measured>> r(l.size()); OSD_Parallel::For(0, (int)l.size(), [&](int i) { try { r[(size_t)i] = measure(l[(size_t)i]); } catch (const Standard_Failure&) {} });
    for (size_t i = 0; i < l.size(); ++i) if (r[i]) measures.put(l[i], *r[i]);
}
namespace {
constexpr double kNear = 1e-4;
enum Kind { Old = 0, Line, Circle, Curve, Plane = 11, Cylinder, Sphere, Surface };
double dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 sub(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
double len(Vec3 a) { return std::sqrt(dot(a, a)); }
Vec3 v3(const gp_XYZ& p) { return {p.X(), p.Y(), p.Z()}; }
struct Body {
    TopTools_IndexedMapOfShape faces, edges; Vec3 lo, size; bool face; mutable std::map<int, EdgeSig> known;
    Body(const TopoDS_Shape& s, bool f) : face(f) {
        TopExp::MapShapes(s, TopAbs_FACE, faces); TopExp::MapShapes(s, TopAbs_EDGE, edges);
        Bnd_Box b; BRepBndLib::Add(s, b, false); b.SetGap(0); if (b.IsVoid()) return;
        Vec3 hi; b.Get(lo.x, lo.y, lo.z, hi.x, hi.y, hi.z); size = sub(hi, lo);
    }
    int count() const { return face ? faces.Extent() : edges.Extent(); }
    bool skip(int i) const { return !face && BRep_Tool::Degenerated(TopoDS::Edge(edges(i))); }
    const EdgeSig& at(int i) const { auto& k = known[i]; if (!k.index) k = read(i); return k; }   // Reads each item one time.
    EdgeSig read(int i) const {
        EdgeSig r; r.index = i; r.count = count(); r.other = face ? edges.Extent() : faces.Extent();
        if (face) {
            TopoDS_Face f = TopoDS::Face(faces(i)); BRepAdaptor_Surface a(f); const auto [size, mid] = areaAndMiddle(f);
            r.length = size; r.at = r.mid = mid; r.kind = Surface;
            if (a.GetType() == GeomAbs_Plane) {
                gp_Ax3 p = a.Plane().Position(); gp_Dir n = p.Direct() ? p.Direction() : p.Direction().Reversed(); if (f.Orientation() == TopAbs_REVERSED) n.Reverse();
                r.kind = Plane; r.dir = v3(n.XYZ()); Bnd_Box b; BRepBndLib::Add(f, b, false); r.radius = std::sqrt(b.SquareExtent()) / 2;
            } else if (a.GetType() == GeomAbs_Cylinder) { r.kind = Cylinder; r.dir = v3(a.Cylinder().Axis().Direction().XYZ()); r.at = v3(a.Cylinder().Location().XYZ()); r.radius = a.Cylinder().Radius(); }
            else if (a.GetType() == GeomAbs_Sphere) { r.kind = Sphere; r.at = v3(a.Sphere().Location().XYZ()); r.radius = a.Sphere().Radius(); }
        } else {
            BRepAdaptor_Curve c(TopoDS::Edge(edges(i))); r.kind = Curve;
            r.at = r.mid = v3(c.Value((c.FirstParameter() + c.LastParameter()) / 2).XYZ()); r.length = GCPnts_AbscissaPoint::Length(c);
            if (c.GetType() == GeomAbs_Line) { r.kind = Line; r.dir = v3(c.Line().Direction().XYZ()); r.radius = r.length / 2; }
            else if (c.GetType() == GeomAbs_Circle) { r.kind = Circle; r.dir = v3(c.Circle().Axis().Direction().XYZ()); r.at = v3(c.Circle().Location().XYZ()); r.radius = c.Circle().Radius(); }
        }
        auto part = [](double v, double l, double s) { return s > 1e-6 ? (v - l) / s : 0; };
        r.rel = {part(r.mid.x, lo.x, size.x), part(r.mid.y, lo.y, size.y), part(r.mid.z, lo.z, size.z)};
        return r;
    }
};
double turn(const EdgeSig& a, const EdgeSig& b) { double d = dot(a.dir, b.dir); return a.kind == Plane ? d : std::fabs(d); }   // Only the normal of a face has a sign.
bool hasDir(const EdgeSig& a) { return a.kind == Line || a.kind == Circle || a.kind == Plane || a.kind == Cylinder; }
bool alike(const EdgeSig& a, const EdgeSig& b, double min) { return a.kind == b.kind && (!hasDir(a) || turn(a, b) > min); }
// True if the two items are parts of the same line, circle, plane or cylinder, and they are near each other.
bool sameGeometry(const EdgeSig& a, const EdgeSig& b) {
    if (!alike(a, b, 1 - 1e-8)) return false;
    Vec3 d = sub(b.at, a.at); double k = dot(d, a.dir); Vec3 side = {d.x - k * a.dir.x, d.y - k * a.dir.y, d.z - k * a.dir.z};
    switch (a.kind) {
        case Line: return len(side) < kNear && std::fabs(k) <= a.radius + b.radius + kNear;
        case Plane: return std::fabs(k) < kNear && len(side) <= a.radius + b.radius + kNear;
        case Circle: case Sphere: return len(d) < kNear && std::fabs(a.radius - b.radius) < kNear;
        case Cylinder: return len(side) < kNear && std::fabs(a.radius - b.radius) < kNear;
        default: return len(d) < kNear;
    }
}
// True if the two items are at the same place relative to the size of the body. Example: the top edge of a pad with a new length.
bool samePlace(const EdgeSig& a, const EdgeSig& b) {
    if (!alike(a, b, 1 - 1e-8)) return false;
    Vec3 d = sub(b.rel, a.rel); if (a.kind == Plane) return std::fabs(dot(d, a.dir)) < kNear && std::fabs(a.dir.x) + std::fabs(a.dir.y) + std::fabs(a.dir.z) < 1 + 1e-6;
    return len(d) < kNear;
}
bool identical(const EdgeSig& a, const EdgeSig& b) { return sameGeometry(a, b) && len(sub(a.mid, b.mid)) < kNear && std::fabs(a.length - b.length) < 1e-3 * (1 + a.length); }
int find(const Body& b, const EdgeSig& e) {
    const bool face = b.face; int n = b.count(); bool same = e.count == n && (!e.other || e.other == (face ? b.edges : b.faces).Extent()) && e.index >= 1 && e.index <= n;
    auto far = [&](const EdgeSig& k) { return len(sub(k.mid, e.mid)); };
    if (e.kind == Old) {   // From a file that has only the number, the middle and the length
        if (same) return e.index;
        int best = 0; double bd = 1e300;
        for (int i = 1; i <= n; ++i) if (!b.skip(i)) { EdgeSig k = b.at(i); double d = far(k) + 0.5 * std::fabs(k.length - e.length); if (d < bd) { bd = d; best = i; } }
        return best;
    }
    // If the numbers of faces and edges did not change, a size changed. The item then keeps its number.
    bool byNumber = false;
    if (same && !b.skip(e.index)) { EdgeSig k = b.at(e.index); if (identical(k, e)) return e.index; byNumber = alike(k, e, 0.5); if (byNumber && samePlace(k, e)) return e.index; }
    int geo = 0, place = 0; double gd = 1e300, pd = 1e300;
    for (int i = 1; i <= n; ++i) {
        if (b.skip(i)) continue;
        EdgeSig k = b.at(i); if (identical(k, e)) return i;
        double d = far(k); if (sameGeometry(e, k) && d < gd) { gd = d; geo = i; }
        double p = len(sub(k.rel, e.rel)); if (samePlace(e, k) && p < pd) { pd = p; place = i; }
    }
    return byNumber ? e.index : geo ? geo : place;
}
// The last bodies of this thread, for faces and for edges. Many calls for one body then read its faces and edges only one time.
std::shared_ptr<const Body> bodyOf(const TopoDS_Shape& s, bool face) {
    struct Kept { TopoDS_Shape of; std::shared_ptr<const Body> body; }; thread_local std::array<std::vector<Kept>, 2> kept; auto& l = kept[face];
    auto i = std::find_if(l.begin(), l.end(), [&](auto& k) { return k.of.IsEqual(s); });
    if (i == l.end()) { if (l.size() > 2) l.pop_back(); l.insert(l.begin(), {s, std::make_shared<const Body>(s, face)}); } else std::rotate(l.begin(), i, i + 1);
    return l[0].body;
}
}
EdgeSig edgeSig(const TopoDS_Shape& s, int i) { return itemSigs(s, {i}, false)[0]; }
EdgeSig faceSig(const TopoDS_Shape& s, int i) { return itemSigs(s, {i}, true)[0]; }
bool findItems(const TopoDS_Shape& s, std::vector<EdgeSig>& e, bool face) {
    try {
        const auto kept = bodyOf(s, face); const Body& b = *kept; std::vector<EdgeSig> r;
        for (auto& k : e) { const bool same = k.index >= 1 && k.index <= b.count() && k.count == b.count() && !b.skip(k.index) && identical(b.at(k.index), k); int i = same ? k.index : Track::find(s, k, face); if (!i && (i = find(b, k))) Track::find(s, k, face, i); if (!i) return false; r.push_back(b.at(i)); }
        e = r; return true;
    } catch (const Standard_Failure&) { return false; }
}
int findEdge(const TopoDS_Shape& s, const EdgeSig& e) { std::vector<EdgeSig> v{e}; return findItems(s, v, false) ? v[0].index : 0; }
int findFace(const TopoDS_Shape& s, const EdgeSig& e) { std::vector<EdgeSig> v{e}; return findItems(s, v, true) ? v[0].index : 0; }
std::vector<EdgeSig> itemSigs(const TopoDS_Shape& s, const std::vector<int>& items, bool face) {
    try {
        const auto kept = bodyOf(s, face); const Body& b = *kept; std::vector<EdgeSig> r;
        for (int i : items) { if (i < 1 || i > b.count() || b.skip(i)) throw KernelError{face ? "The face does not exist" : "The edge does not exist"}; r.push_back(b.at(i)); }
        return r;
    } catch (const Standard_Failure&) { throw KernelError{"The app cannot use this item"}; }
}
bool hadItem(const TopoDS_Shape& old, const TopoDS_Shape& s, const Item& i) {
    try {
        Body a(old, i.face), b(s, i.face); int n = i.face ? i.face : i.edge; if (n < 1 || n > b.count()) throw KernelError{"The item does not exist"};
        if ((i.face ? a.faces : a.edges).Contains((i.face ? b.faces : b.edges)(n))) return true;
        EdgeSig e = b.at(n); for (int k = 1; k <= a.count(); ++k) if (!a.skip(k) && sameGeometry(a.at(k), e)) return true;
    } catch (const Standard_Failure&) {}
    return false;
}
// The ends of an edge. A closed edge, for example a circle, has no ends. The seam of a cylinder is not an edge that the user sees.
static std::vector<TopoDS_Vertex> ends(const TopoDS_Shape& s, const TopoDS_Edge& e) {
    if (BRep_Tool::Degenerated(e)) return {};
    for (TopExp_Explorer f(s, TopAbs_FACE); f.More(); f.Next()) if (BRep_Tool::IsClosed(e, TopoDS::Face(f.Current()))) return {};
    TopoDS_Vertex a, b; TopExp::Vertices(e, a, b); if (a.IsNull() || b.IsNull() || a.IsSame(b)) return {};
    return {a, b};
}
int edgeBelow(const TopoDS_Shape& s, const TopoDS_Shape& later, int edge) {
    try {
        Body a(s, false), b(later, false); if (edge < 1 || edge > b.count()) throw KernelError{"The edge does not exist"};
        if (int i = a.edges.FindIndex(b.edges(edge))) return i;
        const EdgeSig e = b.at(edge); const TopoDS_Shape middle = BRepBuilderAPI_MakeVertex(gp_Pnt(e.mid.x, e.mid.y, e.mid.z));
        for (int i = 1; i <= a.count(); ++i) if (!a.skip(i)) {
            const EdgeSig k = a.at(i); if (k.kind != e.kind || (k.kind != Curve && !sameGeometry(k, e))) continue;
            BRepExtrema_DistShapeShape d(middle, a.edges(i)); if (d.IsDone() && d.NbSolution() && d.Value() < 1e-5) return i;
        }
    } catch (const Standard_Failure&) {}
    return 0;
}
bool overProfile(const TopoDS_Shape& s, int face, const TopoDS_Shape& profile, const gp_Vec& move) {
    try {
        Body b(s, true); if (face < 1 || face > b.count()) return false;
        gp_Pnt p; gp_Pnt2d q; if (BOPTools_AlgoTools3D::PointInFace(TopoDS::Face(b.faces(face)), p, q, new IntTools_Context) != 0) return false;
        BRepExtrema_DistShapeShape d(BRepBuilderAPI_MakeVertex(p.Translated(-move)).Shape(), profile); return d.IsDone() && d.NbSolution() && d.Value() < 1e-5;
    } catch (const Standard_Failure&) { return false; }
}
Corner cornerNear(const TopoDS_Shape& s, Vec3 p) {
    try {
        TopTools_IndexedMapOfShape edges; TopExp::MapShapes(s, TopAbs_EDGE, edges);
        TopTools_IndexedDataMapOfShapeListOfShape m; TopExp::MapShapesAndAncestors(s, TopAbs_VERTEX, TopAbs_EDGE, m);
        std::vector<std::pair<double, int>> near; for (int i = 1; i <= m.Extent(); ++i) near.push_back({len(sub(v3(BRep_Tool::Pnt(TopoDS::Vertex(m.FindKey(i))).XYZ()), p)), i});
        std::sort(near.begin(), near.end());
        for (auto& [d, i] : near) {
            std::vector<int> n;
            for (TopTools_ListOfShape l = m(i); !l.IsEmpty(); l.RemoveFirst()) if (!ends(s, TopoDS::Edge(l.First())).empty()) if (int k = edges.FindIndex(l.First()); std::find(n.begin(), n.end(), k) == n.end()) n.push_back(k);
            if (n.size() < 2) continue;
            std::sort(n.begin(), n.end()); auto e = itemSigs(s, {n[0], n[1]}, false);
            return {e[0], e[1], v3(BRep_Tool::Pnt(TopoDS::Vertex(m.FindKey(i))).XYZ())};
        }
    } catch (const Standard_Failure&) {}
    throw KernelError{"This solid has no corner"};
}
bool findCorner(const TopoDS_Shape& s, Corner& c) {
    std::vector<EdgeSig> e{c.a, c.b}; if (!findItems(s, e, false)) return false;
    try {
        TopTools_IndexedMapOfShape edges; TopExp::MapShapes(s, TopAbs_EDGE, edges);
        double low = 1e300; Vec3 at;   // Two edges can have two common ends, for example a half circle and its line.
        for (auto& u : ends(s, TopoDS::Edge(edges(e[0].index)))) for (auto& w : ends(s, TopoDS::Edge(edges(e[1].index)))) if (u.IsSame(w)) { Vec3 q = v3(BRep_Tool::Pnt(u).XYZ()); if (double d = len(sub(q, c.p)); d < low) { low = d; at = q; } }
        if (low == 1e300) return false;
        c = {e[0], e[1], at}; return true;
    } catch (const Standard_Failure&) { return false; }
}
Geometry projectCorner(const Corner& c, const gp_Ax3& ax) {
    gp_Vec v(ax.Location(), gp_Pnt(c.p.x, c.p.y, c.p.z)); Geometry g; g.type = Geo::Point; g.corner = c;
    g.v[0] = v.Dot(gp_Vec(ax.XDirection())); g.v[1] = v.Dot(gp_Vec(ax.YDirection())); g.v[2] = g.v[0]; g.v[3] = g.v[1]; return g;
}
// The same test as hadItem for many items of one kind. It reads the two bodies only one time.
std::vector<bool> hadItems(const TopoDS_Shape& old, const TopoDS_Shape& s, const std::vector<int>& items, bool face) {
    std::vector<bool> r(items.size(), false);
    try {
        Body a(old, face); const auto kept = bodyOf(s, face); const Body& b = *kept;
        for (size_t q = 0; q < items.size(); ++q) try {
            int n = items[q]; if (n < 1 || n > b.count()) continue;
            if ((face ? a.faces : a.edges).Contains((face ? b.faces : b.edges)(n))) { r[q] = true; continue; }
            const EdgeSig& e = b.at(n); for (int k = 1; k <= a.count() && !r[q]; ++k) r[q] = !a.skip(k) && sameGeometry(a.at(k), e);
        } catch (const Standard_Failure&) {}
    } catch (const Standard_Failure&) {}
    return r;
}
std::vector<EdgeFace> edgeFaces(const TopoDS_Shape& s, int edge) {
    std::vector<EdgeFace> out;
    try {
        Body b(s, false); if (edge < 1 || edge > b.count()) throw KernelError{"The edge does not exist"};
        TopTools_IndexedDataMapOfShapeListOfShape m; TopExp::MapShapesAndAncestors(s, TopAbs_EDGE, TopAbs_FACE, m); TopoDS_Edge e = TopoDS::Edge(b.edges(edge));
        for (auto& x : m.FindFromKey(e)) {
            if (std::any_of(out.begin(), out.end(), [&](auto& o) { return o.face.IsSame(x); })) continue;
            TopoDS_Face f = TopoDS::Face(x); double t0, t1; Handle(Geom2d_Curve) c = BRep_Tool::CurveOnSurface(e, f, t0, t1); if (c.IsNull()) continue;
            gp_Pnt2d uv; gp_Vec2d w; c->D1((t0 + t1) / 2, uv, w); gp_Pnt p; gp_Vec u, v; BRepAdaptor_Surface(f).D1(uv.X(), uv.Y(), p, u, v); gp_Vec n = u.Crossed(v); if (n.Magnitude() < 1e-12) continue;
            n.Normalize(); if (f.Orientation() == TopAbs_REVERSED) n.Reverse();
            // The face is on the left of its edges, if you look against the normal.
            gp_Vec along = u * w.X() + v * w.Y(); for (TopExp_Explorer q(f, TopAbs_EDGE); q.More(); q.Next()) if (q.Current().IsSame(e)) { if (q.Current().Orientation() == TopAbs_REVERSED) along.Reverse(); break; }
            gp_Vec into = n.Crossed(along); if (into.Magnitude() > 1e-12) into.Normalize(); out.push_back({f, v3(n.XYZ()), v3(into.XYZ())});
        }
    } catch (const Standard_Failure&) {}
    return out;
}
Vec3 edgeOut(const TopoDS_Shape& s, int edge) {   // The mean of the normals of the two faces
    gp_Vec sum; for (auto& f : edgeFaces(s, edge)) sum += gp_Vec(f.normal.x, f.normal.y, f.normal.z);
    return sum.Magnitude() > 1e-6 ? v3(sum.Normalized().XYZ()) : Vec3{0, 0, 1};
}
}
