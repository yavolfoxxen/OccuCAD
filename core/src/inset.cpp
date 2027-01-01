// SPDX-License-Identifier: LGPL-2.1-or-later
// Makes a flat area smaller: each point of the new outline has the same distance from the old one. An outer corner of the old outline gives an arc.
// Method: move each edge, cut the moved edges where they cross, and keep the parts that are not too near to the old outline.
// BRepOffsetAPI_MakeOffset of OpenCASCADE does the same, but it can stop the app, and it refuses or damages many spline outlines.
#include "kernel.h"
#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepTools.hxx>
#include <BRepTools_WireExplorer.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <GCPnts_TangentialDeflection.hxx>
#include <GeomConvert_ApproxCurve.hxx>
#include <Geom_BSplineCurve.hxx>
#include <Geom_Circle.hxx>
#include <Geom_Line.hxx>
#include <Geom_OffsetCurve.hxx>
#include <Geom_TrimmedCurve.hxx>
#include <Standard_Failure.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Vertex.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Circ.hxx>
#include <gp_Pln.hxx>
#include <algorithm>
#include <cmath>
#include <map>
#include "stop.h"
namespace vrcad {
namespace {
constexpr double kPi = 3.14159265358979323846, kNear = 3e-5;   // kNear: two points at this distance are one point
const char* const kNoBorder = "The border is not possible for this face";
V2 operator+(V2 a, V2 b) { return {a.x + b.x, a.y + b.y}; }
V2 operator-(V2 a, V2 b) { return {a.x - b.x, a.y - b.y}; }
V2 operator*(V2 a, double k) { return {a.x * k, a.y * k}; }
double dot(V2 a, V2 b) { return a.x * b.x + a.y * b.y; }
double cross(V2 a, V2 b) { return a.x * b.y - a.y * b.x; }
double size(V2 a) { return std::hypot(a.x, a.y); }
V2 left(V2 a) { return {-a.y, a.x}; }

// One edge of the old outline. The area is on the left side of the way from "from" to "to".
struct Side {
    TopoDS_Edge edge; BRepAdaptor_Curve curve; double from = 0, to = 0, way = 1;
    std::vector<double> at; std::vector<V2> line;   // Points with an error of less than 0.001 mm
};
// turns: the places where the moved edge goes back, because the old edge has the radius t there
// A moved edge, or the arc around an outer corner (side -1)
struct Moved { int side = -1; V2 center; double from = 0, to = 0; std::vector<double> at, turns; std::vector<V2> line; };
struct Part { int moved; double from, to; V2 a, b; int start = -1, end = -1; double length = 0; };

struct Work {
    gp_Ax3 ax; double t; std::vector<Side> sides; std::vector<Moved> moved;
    V2 flat(const gp_Pnt& p) const { const gp_Vec v(ax.Location(), p); return {v.Dot(ax.XDirection()), v.Dot(ax.YDirection())}; }
    V2 flat(const gp_Vec& v) const { return {v.Dot(ax.XDirection()), v.Dot(ax.YDirection())}; }
    gp_Pnt space(V2 p) const { return ax.Location().Translated(gp_Vec(ax.XDirection()) * p.x + gp_Vec(ax.YDirection()) * p.y); }
    V2 along(const Side& s, double u) const {   // The direction of the way
        gp_Pnt p; gp_Vec d; s.curve.D1(u, p, d); V2 v = flat(d);
        if (size(v) < 1e-9) { const double e = (s.to - s.from) * 1e-4, w = std::fabs(u - s.to) < std::fabs(u - s.from) ? u - e : u + e; return (flat(s.curve.Value(w)) - flat(s.curve.Value(u))) * ((w - u) * s.way > 0 ? 1 : -1) * (1 / std::max(1e-12, size(flat(s.curve.Value(w)) - flat(s.curve.Value(u))))); }
        return v * (s.way / size(v));
    }
    V2 point(const Moved& m, double u, V2* d = nullptr) const {
        if (m.side < 0) { const V2 n{std::cos(u), std::sin(u)}; if (d) *d = left(n) * t; return m.center + n * t; }
        const Side& s = sides[(size_t)m.side]; if (!d) return flat(s.curve.Value(u)) + left(along(s, u)) * t;
        gp_Pnt p; gp_Vec a, b; s.curve.D2(u, p, a, b); const V2 v = flat(a), w = flat(b); const double k = std::max(1e-12, size(v)); *d = v * (1 - t * s.way * cross(v, w) / (k * k * k)); return flat(p) + left(v * (s.way / k)) * t;
    }
    void findTurns(Moved& m) const {
        const Side& s = sides[(size_t)m.side]; auto speed = [&](double u) { gp_Pnt p; gp_Vec a, b; s.curve.D2(u, p, a, b); const V2 v = flat(a); const double k = std::max(1e-12, size(v)); return 1 - t * s.way * cross(v, flat(b)) / (k * k * k); };
        std::vector<double> out{m.at[0]}; double last = m.at[0], f = speed(last);
        for (size_t i = 0; i + 1 < m.at.size(); ++i) for (int k = 1; k <= 4; ++k) {
            const double u = m.at[i] + (m.at[i + 1] - m.at[i]) * k / 4, g = speed(u);
            if ((f < 0) != (g < 0)) {
                double a = last, b = u; for (int j = 0; j < 60; ++j) { const double c = (a + b) / 2; ((speed(c) < 0) == (f < 0) ? a : b) = c; }
                m.turns.push_back(a); for (int j = 1; j <= 10; ++j) out.push_back(last + (a - last) * (1 - std::pow(0.5, j))); out.push_back(a); for (int j = 10; j >= 1; --j) out.push_back(a + (u - a) * std::pow(0.5, j)); out.push_back(u);
            } else if (k == 4 || !m.turns.empty() || std::fabs(g) < 0.5) out.push_back(u);
            last = u; f = g;
        }
        m.at = std::move(out);
    }
    // The distance from the old outline. It is exact only near t.
    double distance(V2 p) const {
        double best = 1e300;
        for (auto& s : sides) {
            double near = 1e300; size_t at = 0; double part = 0;
            for (size_t i = 0; i + 1 < s.line.size(); ++i) { const V2 d = s.line[i + 1] - s.line[i], q = p - s.line[i]; const double n = dot(d, d), u = n > 0 ? std::clamp(dot(q, d) / n, 0.0, 1.0) : 0, l = size(q - d * u); if (l < near) { near = l; at = i; part = u; } }
            if (near < t - 0.01 || near > t + 0.01) { best = std::min(best, near); continue; }
            double u = s.at[at] + (s.at[at + 1] - s.at[at]) * part; const double lo = std::min(s.from, s.to), hi = std::max(s.from, s.to);
            for (int k = 0; k < 8; ++k) { gp_Pnt q; gp_Vec a, b; s.curve.D2(u, q, a, b); const V2 r = flat(q) - p, v = flat(a); const double g = dot(r, v), h = dot(v, v) + dot(r, flat(b)); if (!(h > 1e-12)) break; const double n = std::clamp(u - g / h, lo, hi); const bool done = std::fabs(n - u) < 1e-12 * (1 + std::fabs(u)); u = n; if (done) break; }
            best = std::min(best, std::min(size(flat(s.curve.Value(u)) - p), near + 1e-3));
        }
        return best;
    }
};
void addWire(Work& w, const TopoDS_Wire& wire, const TopoDS_Face& f, bool outer) {
    std::vector<Side> l;
    for (BRepTools_WireExplorer e(wire, f); e.More(); e.Next()) {
        if (BRep_Tool::Degenerated(e.Current())) continue;
        Side s; s.edge = e.Current(); s.curve.Initialize(s.edge); s.from = s.curve.FirstParameter(); s.to = s.curve.LastParameter(); if (s.edge.Orientation() == TopAbs_REVERSED) { std::swap(s.from, s.to); s.way = -1; }
        if (s.curve.GetType() == GeomAbs_Line) s.at = {s.curve.FirstParameter(), s.curve.LastParameter()};
        else { GCPnts_TangentialDeflection p(s.curve, 0.05, 5e-4, 9); for (int i = 1; i <= p.NbPoints(); ++i) s.at.push_back(p.Parameter(i)); }
        if (s.way < 0) std::reverse(s.at.begin(), s.at.end());
        for (double u : s.at) s.line.push_back(w.flat(s.curve.Value(u)));
        double n = 0; for (size_t i = 0; i + 1 < s.line.size(); ++i) n += size(s.line[i + 1] - s.line[i]);
        if (n > 1e-6) l.push_back(std::move(s));
    }
    if (l.empty()) return;
    double area = 0; for (auto& s : l) for (size_t i = 0; i + 1 < s.line.size(); ++i) area += cross(s.line[i], s.line[i + 1]);
    if ((area > 0) != outer) { std::reverse(l.begin(), l.end()); for (auto& s : l) { std::swap(s.from, s.to); s.way = -s.way; std::reverse(s.at.begin(), s.at.end()); std::reverse(s.line.begin(), s.line.end()); } }
    const size_t first = w.sides.size(); for (auto& s : l) w.sides.push_back(std::move(s));
    for (size_t i = first; i < w.sides.size(); ++i) {
        const Side& s = w.sides[i]; Moved m; m.side = (int)i; m.from = s.from; m.to = s.to; m.at = s.at; if (s.curve.GetType() != GeomAbs_Line && s.curve.GetType() != GeomAbs_Circle) w.findTurns(m); for (double u : m.at) m.line.push_back(w.point(m, u)); w.moved.push_back(m);
        const Side& n = w.sides[i + 1 < w.sides.size() ? i + 1 : first]; if (size(n.line.front() - s.line.back()) > 0.01) throw KernelError{kNoBorder};
        const V2 a = w.along(s, s.to), b = w.along(n, n.from); const double turn = std::atan2(cross(a, b), dot(a, b));
        if (turn * w.t < -1e-5 || turn < -3) {   // An outer corner of the old outline. Its arc turns to the right.
            Moved c; c.center = s.line.back(); c.from = std::atan2(a.y, a.x) + kPi / 2; c.to = c.from + turn; const int k = std::max(3, (int)std::ceil(-turn / 0.05)); for (int j = 0; j <= k; ++j) { c.at.push_back(c.from + turn * j / k); c.line.push_back(w.point(c, c.at.back())); } w.moved.push_back(c);
        }
    }
}
// The places where the moved edges cross
std::vector<std::vector<double>> crossings(const Work& w) {
    struct Seg { double x0, x1, y0, y1; int m, i; }; std::vector<Seg> l; std::vector<std::vector<double>> cut(w.moved.size());
    for (size_t m = 0; m < w.moved.size(); ++m) for (size_t i = 0; i + 1 < w.moved[m].line.size(); ++i) { const V2 a = w.moved[m].line[i], b = w.moved[m].line[i + 1]; l.push_back({std::min(a.x, b.x) - 1e-3, std::max(a.x, b.x) + 1e-3, std::min(a.y, b.y) - 1e-3, std::max(a.y, b.y) + 1e-3, (int)m, (int)i}); }
    std::sort(l.begin(), l.end(), [](auto& a, auto& b) { return a.x0 < b.x0; }); size_t steps = 0;
    for (size_t p = 0; p < l.size(); ++p) {
        if ((p & 63) == 0) if (auto* s = stopNow(); s && s->ask()) throw KernelError{"The app stopped this calculation"};
        for (size_t q = p + 1; q < l.size() && l[q].x0 <= l[p].x1; ++q) {
            const Seg &a = l[p], &b = l[q]; if (a.y0 > b.y1 || b.y0 > a.y1 || (a.m == b.m && std::abs(a.i - b.i) < 2)) continue;
            if (++steps > 20000000) throw KernelError{kNoBorder};
            const Moved &m = w.moved[(size_t)a.m], &n = w.moved[(size_t)b.m]; const size_t i = (size_t)a.i, j = (size_t)b.i; const V2 d = m.line[i + 1] - m.line[i], e = n.line[j + 1] - n.line[j], r = n.line[j] - m.line[i];
            const double k = cross(d, e); if (std::fabs(k) < 1e-14) continue;
            const double x = cross(r, e) / k, y = cross(r, d) / k; const double ld = size(d), le = size(e), slip = 1e-3 * ld * le / std::fabs(k), sx = 0.3 + slip / std::max(ld, 1e-9), sy = 0.3 + slip / std::max(le, 1e-9); if (x < -sx || x > 1 + sx || y < -sy || y > 1 + sy) continue;   // The curves can cross beside the short lines, mostly at a small angle.
            double u = m.at[i] + (m.at[i + 1] - m.at[i]) * std::clamp(x, -0.5, 1.5), v = n.at[j] + (n.at[j + 1] - n.at[j]) * std::clamp(y, -0.5, 1.5); const double du = std::fabs(m.at[i + 1] - m.at[i]), dv = std::fabs(n.at[j + 1] - n.at[j]), u0 = u, v0 = v; bool ok = false;
            auto in = [](const Moved& z, double c) { return std::clamp(c, std::min(z.from, z.to), std::max(z.from, z.to)); };
            for (int s = 0; s < 25 && !ok; ++s) { u = in(m, u); v = in(n, v); V2 f, g; const V2 h = w.point(n, v, &g) - w.point(m, u, &f); const double c = cross(f, g); ok = size(h) < 1e-9; if (ok || std::fabs(c) < 1e-14) break; u += cross(h, g) / c; v += cross(h, f) / c; if (std::fabs(u - u0) > 2 * du || std::fabs(v - v0) > 2 * dv) break; }
            if (!ok && (x < 0 || x > 1 || y < 0 || y > 1)) continue;
            if (!ok) { u = in(m, u0); v = in(n, v0); if (size(w.point(m, u) - w.point(n, v)) > kNear) continue; }
            if (a.m == b.m && std::fabs(u - v) < 0.5 * std::min(du, dv)) continue;   // The same point, not a crossing.
            cut[(size_t)a.m].push_back(u); cut[(size_t)b.m].push_back(v);
        }
    }
    return cut;
}
std::vector<Part> goodParts(const Work& w) {
    const auto cut = crossings(w); std::vector<Part> out;
    for (size_t m = 0; m < w.moved.size(); ++m) {
        const Moved& q = w.moved[m]; const double way = q.to > q.from ? 1 : -1; std::vector<double> u = cut[m]; u.insert(u.end(), q.turns.begin(), q.turns.end()); u.push_back(q.from); u.push_back(q.to); std::sort(u.begin(), u.end(), [&](double a, double b) { return a * way < b * way; });
        for (size_t i = 0; i + 1 < u.size(); ++i) {
            if (auto* s = stopNow(); s && s->ask()) throw KernelError{"The app stopped this calculation"};
            Part p{(int)m, u[i], u[i + 1], w.point(q, u[i]), w.point(q, u[i + 1])}; V2 last = p.a; bool good = true;
            for (int k = 1; k <= 16; ++k) { const V2 z = k < 16 ? w.point(q, p.from + (p.to - p.from) * k / 16) : p.b; p.length += size(z - last); last = z; }
            if (p.length < 1e-7) continue;
            for (int k = 1; k < 16 && good; k += 2) good = w.distance(w.point(q, p.from + (p.to - p.from) * k / 16)) > w.t - 1e-5;
            if (good) out.push_back(p);
        }
    }
    return out;
}
// Connects the parts to closed lines.
std::vector<std::vector<Part>> loopsOf(const Work& w, std::vector<Part> l, std::vector<V2>& nodes) {
    auto node = [&](V2 p) { for (size_t i = 0; i < nodes.size(); ++i) if (size(nodes[i] - p) < kNear) return (int)i; nodes.push_back(p); return (int)nodes.size() - 1; };
    for (auto& p : l) { p.start = node(p.a); p.end = node(p.b); }
    std::erase_if(l, [](const Part& p) { return p.start == p.end && p.length < 0.01; });
    for (bool more = true; more;) {   // A very short rest at a crossing has an end that is not connected.
        std::vector<int> in(nodes.size(), 0), out(nodes.size(), 0); for (auto& p : l) { ++out[(size_t)p.start]; ++in[(size_t)p.end]; }
        int worst = -1; for (size_t i = 0; i < l.size(); ++i) if ((out[(size_t)l[i].end] < in[(size_t)l[i].end] || in[(size_t)l[i].start] < out[(size_t)l[i].start]) && l[i].length < 0.03 && (worst < 0 || l[i].length < l[(size_t)worst].length)) worst = (int)i;
        more = worst >= 0; if (more) l.erase(l.begin() + worst); else for (size_t i = 0; i < nodes.size(); ++i) if (in[i] != out[i]) throw KernelError{kNoBorder};
    }
    std::vector<std::vector<Part>> all; std::vector<bool> used(l.size(), false);
    for (size_t s = 0; s < l.size(); ++s) {
        if (used[s]) continue;
        std::vector<Part> r; size_t i = s;
        do {
            used[i] = true; r.push_back(l[i]); const Moved& m = w.moved[(size_t)l[i].moved]; const V2 d = l[i].b - w.point(m, l[i].to - (l[i].to - l[i].from) * 1e-3); int next = -1; double most = -1e300;
            if (l[i].end == l[s].start && std::none_of(l.begin(), l.end(), [&](const Part& p) { return &p != &l[s] && p.start == l[i].end && !used[(size_t)(&p - l.data())]; })) break;
            for (size_t k = 0; k < l.size(); ++k) if (l[k].start == l[i].end && (!used[k] || k == s)) { const V2 e = w.point(w.moved[(size_t)l[k].moved], l[k].from + (l[k].to - l[k].from) * 1e-3) - l[k].a; const double a = std::atan2(cross(d, e), dot(d, e)); if (a > most) { most = a; next = (int)k; } }   // The area is on the left side.
            if (next < 0) throw KernelError{kNoBorder};
            i = (size_t)next;
        } while (i != s);
        std::vector<Part> one; for (auto& p : r) if (!one.empty() && one.back().moved == p.moved && std::fabs(one.back().to - p.from) < 1e-12 * (1 + std::fabs(p.from))) { one.back().to = p.to; one.back().b = p.b; one.back().end = p.end; one.back().length += p.length; } else one.push_back(p);
        if (one.size() > 1 && one.front().moved == one.back().moved && std::fabs(one.back().to - one.front().from) < 1e-12 * (1 + std::fabs(one.front().from))) { one.front().from = one.back().from; one.front().a = one.back().a; one.front().start = one.back().start; one.pop_back(); }
        all.push_back(one);
    }
    return all;
}
TopoDS_Edge edgeOf(const Work& w, const Part& p, const std::vector<TopoDS_Vertex>& v) {
    const Moved& m = w.moved[(size_t)p.moved]; const gp_Dir z = w.ax.XDirection().Crossed(w.ax.YDirection()); Handle(Geom_Curve) c; double a = 0, b = 1;
    auto circle = [&](V2 o, double r, V2 from, V2 to, bool ccw) {   // The edge goes from "from" to "to".
        const V2 d = from - o; c = new Geom_Circle(gp_Circ(gp_Ax2(w.space(o), ccw ? z : z.Reversed(), gp_Dir(w.space(d).XYZ() - w.ax.Location().XYZ())), r)); a = 0; b = std::atan2((ccw ? 1 : -1) * cross(d, to - o), dot(d, to - o)); if (b < 1e-9) b += 2 * kPi; };
    if (m.side < 0) circle(m.center, w.t, p.a, p.b, false);
    else {
        const Side& s = w.sides[(size_t)m.side]; const auto type = s.curve.GetType();
        if (type == GeomAbs_Line) { const V2 d = p.b - p.a; c = new Geom_Line(w.space(p.a), gp_Dir(w.space(d).XYZ() - w.ax.Location().XYZ())); b = size(d); }
        else if (type == GeomAbs_Circle) {
            const V2 o = w.flat(s.curve.Circle().Location()); const V2 x = w.point(m, p.from), y = w.point(m, p.from + (p.to - p.from) * 1e-3); const double r = size(x - o); if (r < 1e-6) throw KernelError{kNoBorder}; circle(o, r, p.a, p.b, cross(x - o, y - o) > 0);
            if (std::fabs(p.to - p.from) < 1 && b > 6) b -= 2 * kPi;
            if (!(b > 1e-9)) throw KernelError{kNoBorder};
        } else {   // A spline with an error of less than 0.00001 mm
            double f, e; Handle(Geom_Curve) old = BRep_Tool::Curve(s.edge, f, e); if (old.IsNull()) throw KernelError{kNoBorder};
            const gp_Dir up = s.way > 0 ? z : z.Reversed(); const double lo = std::min(p.from, p.to), hi = std::max(p.from, p.to);
            // The offset of OpenCASCADE goes along (tangent x direction), which is the right side.
            Handle(Geom_Curve) o = new Geom_OffsetCurve(new Geom_TrimmedCurve(old, lo, hi), -w.t, up); GeomConvert_ApproxCurve x(new Geom_TrimmedCurve(o, lo, hi), 1e-5, GeomAbs_C1, 200, 8); if (!x.HasResult()) throw KernelError{kNoBorder};
            c = x.Curve(); a = c->FirstParameter(); b = c->LastParameter(); if (s.way < 0) { c = c->Reversed(); a = c->FirstParameter(); b = c->LastParameter(); }
        }
    }
    const TopoDS_Vertex &i = v[(size_t)p.start], &j = v[(size_t)p.end]; BRep_Builder k; const double e0 = c->Value(a).Distance(BRep_Tool::Pnt(i)), e1 = c->Value(b).Distance(BRep_Tool::Pnt(j)); if (std::max(e0, e1) > 2e-3) throw KernelError{kNoBorder};
    k.UpdateVertex(i, 1e-7 + e0); k.UpdateVertex(j, 1e-7 + e1); TopoDS_Edge out; k.MakeEdge(out, c, std::max(1e-7, 1e-5 * (c->IsKind(STANDARD_TYPE(Geom_BSplineCurve))))); k.Add(out, i.Oriented(TopAbs_FORWARD)); k.Add(out, j.Oriented(TopAbs_REVERSED)); k.Range(out, a, b); return out;
}
void insetFace(const TopoDS_Face& face, double t, TopoDS_Compound& out) {
    const TopoDS_Face f = TopoDS::Face(face.Oriented(TopAbs_FORWARD)); BRepAdaptor_Surface plane(f); if (plane.GetType() != GeomAbs_Plane) throw KernelError{kNoBorder};
    const gp_Ax3 p = plane.Plane().Position(); Work w; w.ax = gp_Ax3(p.Location(), p.Direction(), p.XDirection()); w.t = t; const TopoDS_Wire outer = BRepTools::OuterWire(f);
    for (TopExp_Explorer e(f, TopAbs_WIRE); e.More(); e.Next()) addWire(w, TopoDS::Wire(e.Current()), f, e.Current().IsSame(outer));
    std::vector<V2> nodes; const auto loops = loopsOf(w, goodParts(w), nodes); std::vector<TopoDS_Vertex> v; for (V2 q : nodes) { TopoDS_Vertex x; BRep_Builder().MakeVertex(x, w.space(q), 1e-7); v.push_back(x); }
    struct Loop { TopoDS_Wire wire; std::vector<V2> line; double area = 0; }; std::vector<Loop> l;
    for (auto& r : loops) {
        Loop q; for (auto& x : r) { const Moved& m = w.moved[(size_t)x.moved]; const int n = m.side >= 0 && w.sides[(size_t)m.side].curve.GetType() == GeomAbs_Line ? 1 : 64; for (int k = 0; k < n; ++k) q.line.push_back(w.point(m, x.from + (x.to - x.from) * k / n)); }
        for (size_t i = 0; i < q.line.size(); ++i) q.area += cross(q.line[i], q.line[(i + 1) % q.line.size()]) / 2;
        if (std::fabs(q.area) < 1e-4) continue;
        BRep_Builder().MakeWire(q.wire); for (auto& x : r) BRep_Builder().Add(q.wire, edgeOf(w, x, v)); q.wire.Closed(true); l.push_back(q);
    }
    auto inside = [](const std::vector<V2>& s, V2 a) { bool in = false; for (size_t i = 0, j = s.size() - 1; i < s.size(); j = i++) if ((s[i].y > a.y) != (s[j].y > a.y) && a.x < (s[j].x - s[i].x) * (a.y - s[i].y) / (s[j].y - s[i].y) + s[i].x) in = !in; return in; };
    const gp_Pln base(w.ax); size_t holes = 0;
    for (auto& o : l) if (o.area > 0) {
        BRepBuilderAPI_MakeFace m(base, o.wire, true); if (!m.IsDone()) throw KernelError{kNoBorder};
        for (auto& h : l) if (h.area < 0 && inside(o.line, h.line[0]) && std::none_of(l.begin(), l.end(), [&](const Loop& x) { return x.area > 0 && x.area < o.area && inside(x.line, h.line[0]); })) { m.Add(h.wire); ++holes; }
        BRep_Builder().Add(out, m.Face());
    }
    if (holes != (size_t)std::count_if(l.begin(), l.end(), [](const Loop& x) { return x.area < 0; })) throw KernelError{kNoBorder};
}
}
TopoDS_Shape smallerArea(const TopoDS_Shape& area, double border) {
    if (border < 1e-6) return area;
    TopoDS_Compound out; BRep_Builder().MakeCompound(out);
    try { for (TopExp_Explorer e(area, TopAbs_FACE); e.More(); e.Next()) insetFace(TopoDS::Face(e.Current()), border, out); } catch (const Standard_Failure&) { throw KernelError{kNoBorder}; }
    return out;
}
}
