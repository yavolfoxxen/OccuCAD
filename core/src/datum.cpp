// SPDX-License-Identifier: LGPL-2.1-or-later
// Construction planes, axes and points. They are features without a solid. Other features and sketches use their position. Refer to "Construction objects" in docs/INTERFACE.md.
#include "datum.h"
#include "session_util.h"
#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRep_Tool.hxx>
#include <ElCLib.hxx>
#include <GCPnts_AbscissaPoint.hxx>
#include <GeomAPI_IntCS.hxx>
#include <GeomAPI_ProjectPointOnCurve.hxx>
#include <GeomAPI_ProjectPointOnSurf.hxx>
#include <Geom_Line.hxx>
#include <Geom_Plane.hxx>
#include <Geom_TrimmedCurve.hxx>
#include <Standard_Failure.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <gp_Lin.hxx>
#include <math_Jacobi.hxx>
#include <math_Matrix.hxx>
namespace vrcad {
namespace {
constexpr double kNear = 1e-4, kFlat = 1e-6;
// What one item of "from" gives.
struct Prim {
    enum Kind { Point, Line, Plane, Curve, Surface } kind = Point;
    gp_Pnt p; gp_Dir d, x; double size = 0;   // size: the length of an edge, or the size of a face
    double r = 0;               // Of a circle, a cylinder or a ball
    TopoDS_Edge edge; bool back = false;      // back: the edge has the opposite direction now
    TopoDS_Face face;
    bool tube = false;          // A cylinder. Its axis is the line.
    bool ring() const { return !edge.IsNull() && r > 0; }   // A round edge. Its axis is the line.
    bool onLine(const gp_Pnt& q) const { return gp_Lin(p, d).Distance(q) < kNear; }
    gp_Pnt nearest(const gp_Pnt& q) const { const gp_Lin l(p, d); return ElCLib::Value(ElCLib::Parameter(l, q), l); }
};
gp_Pnt pnt(Vec3 v) { return gp_Pnt(v.x, v.y, v.z); }
gp_Dir beside(const gp_Dir& z, gp_Vec x = gp_Vec(0, 0, 0)) {   // The part of x that is perpendicular to z, or a usual direction if there is none
    const gp_Vec n(z); x -= n * n.Dot(x);
    if (x.Magnitude() < 1e-6) { x = std::fabs(n.Z()) > 0.9 ? gp_Vec(1, 0, 0) : gp_Vec(0, 0, 1).Crossed(n); x -= n * n.Dot(x); }
    return gp_Dir(x);
}
gp_Ax3 frame(const gp_Pnt& p, const gp_Dir& z, gp_Vec x = gp_Vec(0, 0, 0)) { return gp_Ax3(p, z, beside(z, x)); }
std::array<double, 3> three(const json& at, const std::map<std::string, double>& vars) {
    std::array<double, 3> q; std::string e; if (!at.is_array() || at.size() != 3) bad("The position must have three values");
    for (size_t i = 0; i < 3; ++i) { const json& t = at[i]; if (t.is_number()) q[i] = t.get<double>(); else if (!t.is_string()) bad("The position must have three values"); else if (!evalExpr(t.get<std::string>(), vars, q[i], e)) bad(e); if (!(std::fabs(q[i]) <= kLargest)) bad("The position is too large"); }
    return q;
}
struct On { gp_Pnt p; gp_Vec d; double far = 1e300; };   // A position on a curve or a surface. d: the tangent of the curve, or the normal of the surface
On onCurve(const Prim& q, double along) {   // along: 0 is the start, 1 is the end
    BRepAdaptor_Curve c(q.edge); const double f = c.FirstParameter(), l = c.LastParameter(), all = GCPnts_AbscissaPoint::Length(c, f, l); if (q.back) along = 1 - along;
    GCPnts_AbscissaPoint a(c, all * along, f); if (!a.IsDone()) bad("This position on the line is not possible");
    On r; c.D1(a.Parameter(), r.p, r.d); if (r.d.Magnitude() < 1e-9) bad("The line has no direction at this position"); r.d.Normalize(); if (q.back) r.d.Reverse(); return r;
}
On onCurve(const Prim& q, const gp_Pnt& p) {
    double f, l; const Handle(Geom_Curve) c = BRep_Tool::Curve(q.edge, f, l); if (c.IsNull()) bad("This position on the line is not possible");
    On r; double at = f; for (double t : {f, l}) if (const double d = c->Value(t).Distance(p); d < r.far) { r.far = d; at = t; }
    GeomAPI_ProjectPointOnCurve k(p, c, f, l); if (k.NbPoints() && k.LowerDistance() < r.far) { r.far = k.LowerDistance(); at = k.LowerDistanceParameter(); }
    c->D1(at, r.p, r.d); if (r.d.Magnitude() < 1e-9) bad("The line has no direction at this position"); r.d.Normalize(); if (q.back) r.d.Reverse(); return r;
}
On onFace(const Prim& q, const gp_Pnt& p) {
    GeomAPI_ProjectPointOnSurf k(p, BRep_Tool::Surface(q.face)); if (!k.NbPoints()) bad("The face has no position near this point");
    double u, v; k.LowerDistanceParameters(u, v); BRepAdaptor_Surface a(q.face, false); On r; gp_Vec du, dv; a.D1(u, v, r.p, du, dv); r.far = k.LowerDistance(); r.d = du.Crossed(dv);
    if (r.d.Magnitude() < 1e-12) bad("The face has no direction at this position"); r.d.Normalize(); if (q.face.Orientation() == TopAbs_REVERSED) r.d.Reverse(); return r;
}
constexpr size_t kMostFrom = 20;
const char* const kNo[] = {
    "This selection gives no plane. Select for example a flat face, a line and a point, two lines, two faces, or three points",
    "This selection gives no axis. Select for example an edge, a round face, two points, two flat faces, or a face and a point",
    "This selection gives no point. Select for example a corner, an edge, a round face, two points, or a line and a face"};
// The line where two planes meet. Its position is the nearest one to the origin of the first plane.
bool meet(const Prim& a, const Prim& b, gp_Pnt& p, gp_Vec& d) {
    const gp_Vec n(a.d), m(b.d); d = n.Crossed(m); if (d.Magnitude() < kFlat) return false; d.Normalize();
    const gp_Vec in = d.Crossed(n); p = a.p.Translated(in * (gp_Vec(a.p, b.p).Dot(m) / in.Dot(m))); return true;
}
// The two nearest positions of two lines that are not parallel
std::pair<gp_Pnt, gp_Pnt> nearest(const Prim& a, const Prim& b) {
    const gp_Vec u(a.d), v(b.d), w(a.p, b.p), n = u.Crossed(v); const double k = n.SquareMagnitude(); return {a.p.Translated(u * (w.Crossed(v).Dot(n) / k)), b.p.Translated(v * (w.Crossed(u).Dot(n) / k))};
}
bool parallel(const Prim& a, const Prim& b) { return gp_Vec(a.d).Crossed(gp_Vec(b.d)).Magnitude() < kFlat; }
// One selection can have more than one result. All of them are in the list, and the field "solution" selects one.
struct Finder {
    std::vector<Prim> P, L, F, C, S; int kind; double along, angle; bool hasAlong, hasAngle; double size = 0; std::vector<gp_Ax3> out;
    void add(const gp_Ax3& a) { out.push_back(a); }
    bool is(size_t p, size_t l, size_t f, size_t c = 0, size_t s = 0) const { return P.size() == p && L.size() == l && F.size() == f && C.size() == c && S.size() == s; }
    gp_Pnt between(const gp_Pnt& a, const gp_Pnt& b) const { return a.Translated(gp_Vec(a, b) * along); }
    // The planes that touch a cylinder and go through q (a point, or a line that is parallel to the axis)
    void touching(const Prim& c, const gp_Pnt& q) {
        const gp_Pnt o = c.nearest(q); const gp_Vec w(o, q); const double D = w.Magnitude(); if (D < c.r - kNear || D < kNear) return;
        const double a = D < c.r + kNear ? 0 : std::acos(c.r / D); for (double t : {a, -a}) { gp_Vec n = w / D; n.Rotate(gp_Ax1(o, c.d), t); add(frame(o.Translated(n * c.r), gp_Dir(n), c.d)); if (a == 0) break; }
    }
    void across(const On& o, const gp_Vec& x = gp_Vec(0, 0, 0)) { add(frame(o.p, gp_Dir(o.d), x)); }
    void plane() {
        if (hasAngle && !is(0, 1, 1)) bad("The angle needs a flat face or a plane, and a line that is parallel to it");
        if (is(0, 0, 1)) { size = F[0].size; add(frame(F[0].p, F[0].d, F[0].x)); }
        else if (is(1, 0, 1)) { size = F[0].size; add(frame(P[0].p, F[0].d, F[0].x)); }   // Parallel, through the point
        else if (is(0, 0, 2)) {   // Between two planes. Two inclined planes: half of the angle
            size = F[0].size; gp_Pnt o; gp_Vec d; if (!meet(F[0], F[1], o, d)) { const gp_Vec n(F[0].d); add(frame(F[0].p.Translated(n * (n.Dot(gp_Vec(F[0].p, F[1].p)) * along)), F[0].d, F[0].x)); }
            else for (double k : {-1.0, 1.0}) add(frame(o, gp_Dir(gp_Vec(F[0].d) + gp_Vec(F[1].d) * k), d));
        } else if (is(0, 1, 1)) {
            const Prim &f = F[0], &l = L[0]; const gp_Vec n(f.d), d(l.d); const double lean = n.Dot(d); size = l.size;
            if (std::fabs(lean) < kFlat) {
                if (l.tube && !hasAngle) for (double k : {1.0, -1.0}) add(frame(l.p.Translated(n * (k * l.r)), gp_Dir(n * k), d));   // It touches the round face.
                gp_Ax3 a = frame(l.p, f.d, d); a.Rotate(gp_Ax1(l.p, l.d), angle * kPi / 180); add(a);
            } else if (hasAngle) bad("The angle needs a flat face or a plane, and a line that is parallel to it");
            else if (std::fabs(lean) < 1 - kFlat) add(frame(l.p, gp_Dir(d.Crossed(n)), d));   // Through the line, perpendicular to the face
        } else if (is(0, 1, 0)) {   // Across a straight edge, or the plane of a circle
            const Prim& l = L[0]; size = l.ring() ? 2 * l.r : l.size; if (!l.edge.IsNull() && (!l.ring() || hasAlong)) across(onCurve(l, along), l.ring() ? gp_Vec(l.d) : gp_Vec(0, 0, 0)); else add(frame(l.p, l.d, l.x));
        } else if (is(0, 0, 0, 1)) { size = C[0].size; across(onCurve(C[0], along)); }
        else if (is(1, 0, 0, 1)) { size = C[0].size; across(onCurve(C[0], P[0].p)); }
        else if (is(1, 0, 0, 0, 1)) { const On o = onFace(S[0], P[0].p); size = S[0].size; across(o); }
        else if (is(1, 1, 0)) {
            const Prim& l = L[0]; const gp_Pnt& p = P[0].p; size = l.size;
            if (l.ring()) if (const On o = onCurve(l, p); o.far < kNear) across(o, l.d);
            const bool side = !l.face.IsNull() && onFace(l, p).far < kNear; if (side) { if (l.tube) touching(l, p); else across(onFace(l, p), l.d); }   // The point is on the round face.
            if (!l.onLine(p)) add(frame(l.nearest(p), gp_Dir(gp_Vec(l.d).Crossed(gp_Vec(l.nearest(p), p))), l.d));
            if (l.tube && !side) touching(l, p);
            add(frame(p, l.d, l.x));   // Across the line
        } else if (is(0, 2, 0)) {
            const Prim &a = L[0], &b = L[1]; const gp_Vec u(a.d), v(b.d); size = std::max(a.size, b.size);
            if (parallel(a, b)) {
                const gp_Pnt q = b.nearest(a.p); const gp_Vec w(a.p, q); const double D = w.Magnitude();
                for (int i : {0, 1}) if (const Prim &t = L[(size_t)i], &o = L[(size_t)(1 - i)]; t.tube && !o.tube && std::fabs(D - t.r) < kNear) touching(t, o.p);   // The edge is on the round face.
                if (D > kNear) { add(frame(a.p, gp_Dir(u.Crossed(w)), u)); add(frame(a.p.Translated(w * along), gp_Dir(w), u)); }   // Through the two lines, and between them
                for (int i : {0, 1}) if (const Prim &t = L[(size_t)i], &o = L[(size_t)(1 - i)]; t.tube && !o.tube && D > t.r + kNear) touching(t, o.p);
                if (a.tube && b.tube) for (double s : {1.0, -1.0}) if (const double k = (a.r - s * b.r) / (D > kNear ? D : 1e-9); std::fabs(k) < 1) for (double t : {1.0, -1.0}) {   // It touches the two round faces.
                    gp_Vec n = w / D; n.Rotate(gp_Ax1(a.p, a.d), t * std::acos(k)); add(frame(a.p.Translated(n * a.r), gp_Dir(n), u)); }
            } else {
                const auto [p, q] = nearest(a, b); const gp_Dir n(u.Crossed(v)); if (p.Distance(q) < kNear) { add(frame(p, n, u)); for (double k : {-1.0, 1.0}) add(frame(p, gp_Dir(u + v * k), n)); }
                else add(frame(between(p, q), n, u));   // Parallel to two lines that do not meet, between them
            }
        } else if (is(2, 0, 0)) { const gp_Vec v(P[0].p, P[1].p); if (v.Magnitude() < kNear) bad("The two points are at the same position"); size = v.Magnitude(); add(frame(between(P[0].p, P[1].p), gp_Dir(v))); }
        else if (is(2, 0, 1)) { const gp_Vec v(P[0].p, P[1].p), n = v.Crossed(gp_Vec(F[0].d)); if (n.Magnitude() > kNear * 1e-2) { size = v.Magnitude(); add(frame(P[0].p, gp_Dir(n), v)); } }   // Through two points, perpendicular to the face
        else if (is(1, 0, 2)) { gp_Pnt o; gp_Vec d; if (!meet(F[0], F[1], o, d)) bad("The two planes are parallel"); add(frame(P[0].p, gp_Dir(d), F[0].d)); }
        else if (P.size() >= 3 && P.size() == P.size() + L.size() + F.size() + C.size() + S.size()) {
            const gp_Vec x(P[0].p, P[1].p); gp_Vec z = x.Crossed(gp_Vec(P[0].p, P[2].p)); for (auto& q : P) size = std::max(size, 2 * P[0].p.Distance(q.p)); gp_Pnt o = P[0].p;
            if (P.size() > 3) {   // The plane with the smallest distances from the points
                gp_XYZ c(0, 0, 0); for (auto& q : P) c += q.p.XYZ(); c /= (double)P.size(); math_Matrix m(1, 3, 1, 3, 0.0); for (auto& q : P) { const gp_XYZ v = q.p.XYZ() - c; for (int i = 1; i <= 3; ++i) for (int j = 1; j <= 3; ++j) m(i, j) += v.Coord(i) * v.Coord(j); }
                math_Jacobi J(m); if (!J.IsDone()) return; std::array<int, 3> s{1, 2, 3}; std::sort(s.begin(), s.end(), [&](int i, int j) { return J.Value(i) < J.Value(j); }); if (J.Value(s[1]) < 1e-10 * std::max(1.0, J.Value(s[2]))) bad("The points are on one line");
                math_Vector v(1, 3); J.Vector(s[0], v); gp_Vec n(v(1), v(2), v(3)); if (n.Dot(z) < 0) n.Reverse(); z = n; o = gp_Pnt(c);
            } else if (x.Magnitude() < kNear || z.Magnitude() < 1e-6 * x.Magnitude() * std::max(1.0, x.Magnitude())) bad("The three points are on one line");
            add(frame(o, gp_Dir(z), x));
        }
    }
    void line(const gp_Pnt& p, const gp_Vec& d) { if (d.Magnitude() > 1e-9) add(frame(p, gp_Dir(d))); }
    void axis() {
        for (auto* l : {&L, &F, &C, &S}) for (auto& q : *l) size = std::max(size, q.size);
        if (is(0, 1, 0)) { if (L[0].ring() && hasAlong) { const On o = onCurve(L[0], along); line(o.p, o.d); } else line(L[0].p, L[0].d); }
        else if (is(0, 0, 0, 1)) { const On o = onCurve(C[0], along); line(o.p, o.d); }   // The tangent
        else if (is(1, 0, 0, 1)) { const On o = onCurve(C[0], P[0].p); line(o.p, o.d); }
        else if (is(1, 0, 0, 0, 1)) { const On o = onFace(S[0], P[0].p); line(o.p, o.d); }
        else if (is(0, 0, 1)) line(F[0].p, F[0].d);
        else if (is(1, 0, 1)) line(P[0].p, F[0].d);
        else if (is(1, 1, 0)) {
            const Prim& l = L[0]; const gp_Pnt& p = P[0].p; if (l.ring()) if (const On o = onCurve(l, p); o.far < kNear) line(o.p, o.d);
            if (!l.face.IsNull()) if (const On o = onFace(l, p); o.far < kNear) line(o.p, o.d);
            line(p, l.d); if (!l.onLine(p)) line(p, gp_Vec(p, l.nearest(p)));   // Parallel, and perpendicular
        } else if (is(0, 1, 1)) { const gp_Vec n(F[0].d), d(L[0].d); const gp_Vec v = d - n * n.Dot(d); if (v.Magnitude() > kFlat) line(L[0].p.Translated(n * n.Dot(gp_Vec(L[0].p, F[0].p))), v); }   // The line on the plane
        else if (is(0, 0, 2)) { gp_Pnt o; gp_Vec d; if (!meet(F[0], F[1], o, d)) bad("The two planes are parallel"); line(o, d); }
        else if (is(0, 2, 0)) {
            const Prim &a = L[0], &b = L[1]; const gp_Vec u(a.d), v(b.d);
            if (parallel(a, b)) line(between(a.p, b.nearest(a.p)), u);
            else if (const auto [p, q] = nearest(a, b); p.Distance(q) < kNear) { line(p, u + v); line(p, u - v); line(p, u.Crossed(v)); }
            else line(between(p, q), gp_Vec(p, q));   // The shortest line between them
        } else if (is(2, 0, 0)) { const gp_Vec v(P[0].p, P[1].p); size = v.Magnitude(); if (size < kNear) bad("The two points are at the same position"); line(P[0].p.Translated(v / 2), v); }
    }
    void at(const gp_Pnt& p) { add(gp_Ax3(p, gp_Dir(0, 0, 1), gp_Dir(1, 0, 0))); }
    void cross(const Handle(Geom_Curve)& c, const Handle(Geom_Surface)& s) { GeomAPI_IntCS k(c, s); if (!k.IsDone() || !k.NbPoints()) bad("The line and the face do not meet"); for (int i = 1; i <= k.NbPoints(); ++i) at(k.Point(i)); }
    void point() {
        const size_t all = P.size() + L.size() + F.size() + C.size() + S.size();
        if (is(1, 0, 0)) at(P[0].p); else if (is(0, 0, 1)) at(F[0].p);
        else if (is(0, 1, 0)) at(L[0].edge.IsNull() || (L[0].ring() && !hasAlong) ? L[0].p : onCurve(L[0], along).p);
        else if (is(0, 0, 0, 1)) at(onCurve(C[0], along).p);
        else if (is(2, 0, 0)) at(between(P[0].p, P[1].p));
        else if (is(3, 0, 0)) {   // The center of the circle through the three points
            const gp_Vec a(P[0].p, P[1].p), b(P[0].p, P[2].p), n = a.Crossed(b); const double k = 2 * n.SquareMagnitude(); if (n.Magnitude() < 1e-6 * std::max(1.0, a.Magnitude() * b.Magnitude())) bad("The three points are on one line");
            at(P[0].p.Translated((n.Crossed(a) * b.SquareMagnitude() + b.Crossed(n) * a.SquareMagnitude()) / k));
        } else if (P.size() == 1 && all == 2) {   // The nearest position
            const gp_Pnt& p = P[0].p; if (!F.empty()) { const gp_Vec n(F[0].d); at(p.Translated(n * n.Dot(gp_Vec(p, F[0].p)))); } else if (!C.empty()) at(onCurve(C[0], p).p); else if (!S.empty()) at(onFace(S[0], p).p);
            else { if (!L[0].face.IsNull()) at(onFace(L[0], p).p); else if (L[0].ring()) at(onCurve(L[0], p).p); at(L[0].nearest(p)); }
        } else if (is(0, 2, 0) && !L[0].ring() && !L[1].ring()) {
            if (L[1].tube && !L[0].tube && !parallel(L[0], L[1])) { if (const auto [p, q] = nearest(L[0], L[1]); p.Distance(q) < kNear) at(p); cross(new Geom_Line(L[0].p, L[0].d), BRep_Tool::Surface(L[1].face)); return; }
            if (parallel(L[0], L[1])) bad("The two lines are parallel"); const auto [p, q] = nearest(L[0], L[1]); if (p.Distance(q) > kNear) bad("The two lines do not meet"); at(p);
        } else if (is(0, 0, 3)) { gp_Pnt o; gp_Vec d; double k = 0; if (!meet(F[0], F[1], o, d) || std::fabs(k = d.Dot(gp_Vec(F[2].d))) < kFlat) bad("The planes do not meet in one point"); at(o.Translated(d * (gp_Vec(o, F[2].p).Dot(gp_Vec(F[2].d)) / k))); }
        else if (all == 2 && L.size() + C.size() == 1) {   // A line through a face
            const Prim& l = L.empty() ? C[0] : L[0]; double f, e; const bool curve = l.kind == Prim::Curve || l.ring();
            if (!F.empty() && !curve && std::fabs(gp_Vec(l.d).Dot(gp_Vec(F[0].d))) < kFlat) bad("The line is parallel to the plane");
            const Handle(Geom_Curve) c = curve ? Handle(Geom_Curve)(new Geom_TrimmedCurve(BRep_Tool::Curve(l.edge, f, e), f, e)) : Handle(Geom_Curve)(new Geom_Line(l.p, l.d));
            cross(c, F.empty() ? BRep_Tool::Surface(S[0].face) : Handle(Geom_Surface)(new Geom_Plane(F[0].p, F[0].d)));
        }
    }
};
void ofEdge(Prim& q, const TopoDS_Edge& e, const EdgeSig& k) {
    q.edge = e; q.size = k.length; if (k.kind == 1 || k.kind == 2) { q.kind = Prim::Line; BRepAdaptor_Curve c(e); q.d = k.kind == 1 ? c.Line().Direction() : c.Circle().Axis().Direction(); q.p = k.kind == 1 ? pnt(k.mid) : c.Circle().Location(); q.r = k.kind == 1 ? 0 : c.Circle().Radius(); q.x = beside(q.d); }
    else q.kind = Prim::Curve;
}
Prim ofGeometry(const Sketch& s, int geo, int pos, const gp_Ax3& a) {
    auto at = [&](V2 q) { return a.Location().Translated(gp_Vec(a.XDirection()) * q.x + gp_Vec(a.YDirection()) * q.y); };
    Prim r; r.x = a.XDirection(); r.d = a.Direction();
    if (!geo) { r.kind = Prim::Plane; r.p = a.Location(); return r; }
    if (geo == kAxisX || geo == kAxisY) { r.p = a.Location(); if (pos == Edge) { r.kind = Prim::Line; r.d = geo == kAxisX ? a.XDirection() : a.YDirection(); } return r; }
    const Geometry* g = s.geo(geo); if (!g) bad("The line of the construction object is lost");
    if (pos != Edge || g->type == Geo::Point) { r.p = at(g->at(g->type == Geo::Point ? (int)Start : pos)); return r; }
    const TopoDS_Shape e = sketchCurve(s, geo, a); ofEdge(r, TopoDS::Edge(e), edgeSig(e, 1)); return r;
}
}
int datumKind(const json& p) { const std::string k = text(p, "kind"); for (int i = 0; i < 3; ++i) if (k == kDatum[i]) return i; bad("The type must be plane, axis or point"); }
std::string datumName(const Document& d, const json& p) { const int k = datumKind(p); int n = 1; for (auto& f : d.features) n += f.type == "datum" && datumKind(f.p) == k; return std::string("Construction ") + kDatum[k] + " " + std::to_string(n); }
bool isDatum(const Document& d, int id, int kind) { const Feature* q = d.find(id); return q && q->type == "datum" && (kind < 0 || text(q->p, "kind") == kDatum[kind]); }
Datum datumPlace(const Document& d, const Feature& f, const std::map<std::string, double>& vars, const Planes& planes, const std::map<int, TopoDS_Shape>& bodies, json& now, const Moves& moves, const std::map<int, std::shared_ptr<const Sketch>>* solved) {
    const json& p = f.p; const int kind = datumKind(p); std::vector<Prim> l; json next = json::array(); bool any = false;
    auto planeAt = [&](int id, const char* lost) -> const gp_Ax3& { auto i = planes.find(id); if (i == planes.end()) bad(lost); return i->second; };
    for (auto& x : refs(p, "from")) {
        Prim q; json n = x;
        if (x.contains("at")) { const auto at = three(p["from"].at(l.size()).at("at"), vars); q.p = gp_Pnt(at[0], at[1], at[2]); }   // The newest expressions
        else if (const int id = num(x, "datum")) {
            const gp_Ax3& a = planeAt(id, "The construction object is lost"); const Feature* k = d.find(id); if (!k || k->type != "datum") bad("The construction object is lost"); const int of = datumKind(k->p);
            q.kind = of == 0 ? Prim::Plane : of == 1 ? Prim::Line : Prim::Point; q.p = a.Location(); q.d = a.Direction(); q.x = a.XDirection();
        } else if (x.contains("plane")) { const gp_Ax3 a = basePlane(text(x, "plane")); q = {Prim::Plane, a.Location(), a.Direction(), a.XDirection()}; }
        else if (x.contains("axis")) { const std::string k = text(x, "axis"); if (k != "X" && k != "Y" && k != "Z") bad("The axis must be X, Y or Z"); q.kind = Prim::Line; q.d = k == "X" ? gp_Dir(1, 0, 0) : k == "Y" ? gp_Dir(0, 1, 0) : gp_Dir(0, 0, 1); q.x = k == "X" ? gp_Dir(0, 1, 0) : gp_Dir(1, 0, 0); }
        else if (const int on = num(x, "sketch")) {
            const gp_Ax3& a = planeAt(on, "The sketch of the construction object is lost"); const Feature* k = d.find(on); std::shared_ptr<const Sketch> s = k ? k->sketch : nullptr;
            if (solved) if (auto w = solved->find(on); w != solved->end()) s = w->second;
            if (!s) bad("The sketch of the construction object is lost"); q = ofGeometry(*s, num(x, "geo"), num(x, "pos"), a);
        } else {
            any = true; const int b = num(x, "body"); auto it = bodies.find(b); if (it == bodies.end()) bad("The body does not exist"); const TopoDS_Shape& s = it->second; const gp_Trsf t = refMove(p, "from", b, moves);
            if (x.contains("corner")) { Corner c = movedCorner(corner(x["corner"]), t); if (!findCorner(s, c)) bad("The corner of the construction object is lost"); n["corner"] = cornerJson(c); q.p = pnt(c.p); }
            else {
                const bool face = x.contains("face"); std::vector<EdgeSig> e{movedSig(sig(x.at(face ? "face" : "edge")), t)}; const Vec3 old = e[0].dir;
                if (!findItems(s, e, face)) { const EdgeSig k = face ? sameTube(s, e[0], false) : EdgeSig(); if (!k.index) bad(face ? "The face of the construction object is lost" : "The edge of the construction object is lost"); e[0] = k; }
                n[face ? "face" : "edge"] = sig(e[0]); q.size = face ? 2 * e[0].radius : e[0].length; gp_Ax1 line; FaceInfo i; if (face) i = faceInfo(s, e[0].index);
                if (face && i.planar) {   // The origin and the X direction move only as much as necessary. Thus a sketch on the plane stays at its place.
                    const gp_Vec z(i.normal.x, i.normal.y, i.normal.z); const Vec3 o = movedPoint({x["o"].at(0), x["o"].at(1), x["o"].at(2)}, t), u = movedDir({x["x"].at(0), x["x"].at(1), x["x"].at(2)}, t); const gp_Pnt at = pnt(o);
                    q.kind = Prim::Plane; q.d = gp_Dir(z); q.p = at.Translated(z * z.Dot(gp_Vec(at, pnt(i.origin)))); q.x = beside(q.d, gp_Vec(u.x, u.y, u.z)); n["o"] = jv(q.p.XYZ()); n["x"] = jv(q.x.XYZ());
                } else if (face) {
                    q.face = TopoDS::Face(subFace(s, e[0].index)); if (e[0].kind == 13) { q.p = pnt(e[0].at); q.r = e[0].radius; }   // The center of a ball
                    else if (axisOf(s, Item{e[0].index, 0}, line)) { q.kind = Prim::Line; q.d = line.Direction(); if (gp_Vec(old.x, old.y, old.z).Dot(gp_Vec(q.d)) < 0) q.d.Reverse(); q.tube = e[0].kind == 12; if (q.tube) q.r = e[0].radius; q.p = gp_Pnt(line.Location()); q.p = q.nearest(pnt(i.origin)); q.x = beside(q.d); }
                    else q.kind = Prim::Surface;
                } else {
                    ofEdge(q, TopoDS::Edge(subEdge(s, e[0].index)), e[0]); const gp_Vec was(old.x, old.y, old.z);   // The start and the end of an edge can change.
                    BRepAdaptor_Curve c(q.edge); gp_Vec is(c.Value(c.FirstParameter()), c.Value(c.LastParameter()));
                    if (x.contains("c")) { const Vec3 k = movedDir({x["c"].at(0), x["c"].at(1), x["c"].at(2)}, t); q.back = is.Dot(gp_Vec(k.x, k.y, k.z)) < 0; } else q.back = false;
                    if (q.kind == Prim::Line && (e[0].kind == 1 ? q.back : was.Dot(gp_Vec(q.d)) < 0)) q.d.Reverse(); if (q.back) is.Reverse(); n["c"] = jv(is.XYZ());
                }
            }
        }
        l.push_back(q); next.push_back(n);
    }
    if (any) now["from"] = next;
    Datum r; Finder k; k.kind = kind; k.hasAngle = p.contains("angle"); k.hasAlong = p.contains("along"); k.angle = value(p, "angle", vars, "0"); k.along = value(p, "along", vars, "0.5");
    if (!(k.along >= 0 && k.along <= 1)) bad("The position along the line must be from 0 to 1"); if (k.hasAngle && kind) bad("Only a construction plane has an angle");
    for (auto& q : l) (q.kind == Prim::Point ? q.face.IsNull() || kind == 2 ? k.P : k.S : q.kind == Prim::Line ? k.L : q.kind == Prim::Plane ? k.F : q.kind == Prim::Curve ? k.C : k.S).push_back(q);
    if (kind == 0) if (auto* q = k.S.size() == 1 && k.S[0].kind == Prim::Point ? &k.S[0] : nullptr; q && l.size() == 1) { k.S.clear(); k.add(frame(q->p, gp_Dir(0, 0, 1))); } else if (q && k.is(0, 0, 1, 0, 1)) { const gp_Vec n(k.F[0].d); k.size = 2 * q->r; for (double w : {1.0, -1.0}) k.add(frame(q->p.Translated(n * (w * q->r)), gp_Dir(n * w), k.F[0].x)); k.add(frame(q->p, k.F[0].d, k.F[0].x)); }   // A ball and a plane
    try { if (k.out.empty()) kind == 0 ? k.plane() : kind == 1 ? k.axis() : k.point(); } catch (const Standard_Failure&) { bad(kNo[kind]); }
    if (k.out.empty()) bad(kNo[kind]);
    r.solutions = (int)k.out.size(); r.ax = k.out[(size_t)(((num(p, "solution") % r.solutions) + r.solutions) % r.solutions)]; r.size = k.size;
    if (flag(p, "reversed") && kind < 2) r.ax = gp_Ax3(r.ax.Location(), r.ax.Direction().Reversed(), r.ax.XDirection());
    if (p.contains("offset")) { if (kind) bad("Only a construction plane has a distance"); r.ax.Translate(gp_Vec(r.ax.Direction()) * value(p, "offset", vars)); }
    if (p.contains("move")) { const auto m = three(p["move"], vars); r.ax.Translate(gp_Vec(m[0], m[1], m[2])); }
    return r;
}
json datumFrom(const json& c, const json& p, const Document& d, size_t pos, const std::function<TopoDS_Shape(int)>& solid) {
    if (!c.is_array() || c.empty()) bad("Select something for the construction object"); if (c.size() > kMostFrom) bad("Select 20 items or less");
    json out = json::array(); auto before = [&](int id) -> const Feature* { for (size_t i = 0; i < pos; ++i) if (d.features[i].id == id) return &d.features[i]; return nullptr; };
    for (auto& x : c) {
        if (x.is_array()) { out.push_back({{"at", x}}); continue; }
        if (!x.is_object()) bad("Select something for the construction object");
        if (x.contains("keep")) { const int i = num(x, "keep"); if (!p.contains("from") || i < 0 || i >= (int)p["from"].size()) bad("The construction object does not have this item"); const json& own = p["from"][(size_t)i]; out.push_back(own.contains("at") ? own : refs(p, "from")[(size_t)i]); continue; }
        if (x.contains("at")) { out.push_back({{"at", x["at"]}}); continue; }
        if (x.contains("plane")) { const std::string k = text(x, "plane"); basePlane(k); if (k != "XY" && k != "XZ" && k != "YZ") bad("Unknown plane: " + k); out.push_back({{"plane", k}}); continue; }
        if (x.contains("axis")) { out.push_back({{"axis", text(x, "axis")}}); continue; }
        if (const int id = num(x, "datum")) { const Feature* q = before(id); if (!q || q->type != "datum") bad("The construction object does not exist"); out.push_back({{"datum", id}}); continue; }
        if (const int id = num(x, "sketch")) { const Feature* q = before(id); if (!q || !q->sketch) bad("The sketch does not exist"); json k = {{"sketch", id}}; if (num(x, "geo")) k["geo"] = num(x, "geo"); if (num(x, "pos")) k["pos"] = num(x, "pos"); out.push_back(k); continue; }
        const int b = num(x, "body"); if (!b) bad("Select something for the construction object"); const TopoDS_Shape s = solid(b); json k = {{"body", b}};
        if (x.contains("corner")) { const json& q = x["corner"]; if (!q.is_array() || q.size() != 3 || !q[0].is_number() || !q[1].is_number() || !q[2].is_number()) bad("The corner must have three numbers"); k["corner"] = cornerJson(cornerNear(s, {q[0], q[1], q[2]})); }
        else if (const int i = num(x, "face")) { k["face"] = sig(faceSig(s, i)); if (const FaceInfo q = faceInfo(s, i); q.planar) { k["o"] = {q.origin.x, q.origin.y, q.origin.z}; k["x"] = {q.xdir.x, q.xdir.y, q.xdir.z}; } }
        else if (const int i = num(x, "edge")) k["edge"] = sig(edgeSig(s, i)); else bad("Select a face, an edge or a corner");
        out.push_back(k);
    }
    return out;
}
void datumCheck(const json& p) {   // Of a file or a command
    datumKind(p); const json& l = p.at("from"); if (!l.is_array() || l.empty() || l.size() > kMostFrom) bad("The construction object is not correct");
    for (auto& x : l) { if (!x.is_object()) bad("The construction object is not correct"); if (x.contains("body") && !x.contains("corner") && !x.contains("edge") && !x.contains("face")) bad("The construction object is not correct"); if (x.contains("face") && sig(x["face"]).kind == 11 && (!x.contains("o") || !x.contains("x"))) bad("The construction object is not correct"); }
}
std::optional<Geometry> datumGuide(const json& p, const gp_Ax3& a, double size, const gp_Ax3& sketch) {
    const gp_Vec n(a.Direction()), up(sketch.Direction()), x(sketch.XDirection()), y(sketch.YDirection());
    gp_Pnt o = a.Location(); gp_Vec d = n; Geometry g; g.type = Geo::Point; const int kind = datumKind(p);
    if (kind == 0) {
        d = n.Crossed(up); if (d.Magnitude() < kFlat) return {};
        const gp_Vec w = d.Normalized().Crossed(n); o.Translate(w * (gp_Vec(o, sketch.Location()).Dot(up) / w.Dot(up)));   // In the plane, to the nearest position on the sketch plane
    }
    const gp_Vec at(sketch.Location(), o); const double u = at.Dot(x), v = at.Dot(y); if (std::hypot(u, v) > 1e6) return {};
    g.v[0] = g.v[2] = u; g.v[1] = g.v[3] = v; if (kind == 2) return g;
    double s = d.Dot(x), t = d.Dot(y); const double l = std::hypot(s, t), half = std::max(size, 100.0) / 2; if (l < kFlat) return g;   // An axis across the sketch is a point.
    s *= half / l; t *= half / l; g.type = Geo::Line; g.v[0] = u - s; g.v[1] = v - t; g.v[2] = u + s; g.v[3] = v + t; return g;
}
FaceInfo datumFace(const gp_Ax3& a) {
    FaceInfo i; i.planar = true; i.kind = "plane"; const gp_Pnt o = a.Location(); const gp_Dir n = a.Direction(), x = a.XDirection(); i.origin = {o.X(), o.Y(), o.Z()}; i.normal = {n.X(), n.Y(), n.Z()}; i.xdir = {x.X(), x.Y(), x.Z()}; return i;
}
bool isFrame(const Document& d, int body) { auto i = d.solids.find(std::to_string(body)); return i != d.solids.end() && flag(*i, "frame"); }
json frames(const Document& d) { json o = json::array(); for (auto& [k, x] : d.solids.items()) if (flag(x, "frame")) o.push_back(k); return o; }
}
