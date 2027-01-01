// SPDX-License-Identifier: LGPL-2.1-or-later
// The solid through a sequence of closed outlines.
// OpenCASCADE makes the open lofts. This file gives it outlines that start at corresponding corners, because its own search fails if the planes have a large angle.
// A closed and smooth loft has its own surface: OpenCASCADE makes a bend where the last section meets the first one.
#include "kernel.h"
#include "stop.h"
#include <BRepAdaptor_Curve.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeSolid.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepBuilderAPI_Sewing.hxx>
#include <BRepFill_CompatibleWires.hxx>
#include <BRepLib.hxx>
#include <BRepOffsetAPI_ThruSections.hxx>
#include <BRepTools_WireExplorer.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <GCPnts_AbscissaPoint.hxx>
#include <GeomConvert.hxx>
#include <GeomFill_Profiler.hxx>
#include <Geom_BSplineCurve.hxx>
#include <Geom_BSplineSurface.hxx>
#include <Geom_TrimmedCurve.hxx>
#include <Standard_Failure.hxx>
#include <TColStd_Array1OfInteger.hxx>
#include <TColStd_Array1OfReal.hxx>
#include <TColStd_Array2OfReal.hxx>
#include <TColgp_Array2OfPnt.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_SequenceOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Shell.hxx>
#include <TopoDS_Solid.hxx>
#include <gp_Quaternion.hxx>
#include <algorithm>
#include <array>
#include <cmath>
#include <map>

namespace vrcad {
namespace {
constexpr double kPi = 3.14159265358979323846;
[[noreturn]] void fail(const std::string& s) { throw KernelError{s}; }
struct Ring { std::vector<TopoDS_Edge> edges; std::vector<gp_Pnt> at; gp_Pnt middle; gp_Vec normal; };   // at: the start of each edge
Ring ringOf(const TopoDS_Wire& w) {
    Ring r; std::vector<gp_Pnt> all;
    for (BRepTools_WireExplorer e(w); e.More(); e.Next()) {
        BRepAdaptor_Curve c(e.Current()); const bool back = e.Orientation() == TopAbs_REVERSED; const double p = back ? c.LastParameter() : c.FirstParameter(), q = back ? c.FirstParameter() : c.LastParameter();
        r.edges.push_back(e.Current()); r.at.push_back(c.Value(p)); for (int i = 0; i < 16; ++i) all.push_back(c.Value(p + (q - p) * i / 16));
    }
    if (all.empty()) fail("The loft does not work with these sketches");
    gp_XYZ m(0, 0, 0); for (auto& p : all) m += p.XYZ(); r.middle = m / (double)all.size();
    for (size_t i = 0; i < all.size(); ++i) r.normal += gp_Vec(r.middle, all[i]).Crossed(gp_Vec(r.middle, all[(i + 1) % all.size()]));
    if (r.normal.Magnitude() > 0) r.normal.Normalize(); return r;
}
void turnOver(Ring& r) {
    std::vector<gp_Pnt> at; std::reverse(r.edges.begin(), r.edges.end()); const size_t n = r.at.size(); for (size_t i = 0; i < n; ++i) at.push_back(r.at[(2 * n - i) % n]);
    for (auto& e : r.edges) e.Reverse(); r.at = at; r.normal.Reverse();
}
bool turnAll(std::vector<Ring>& all, bool closed) {   // Gives all outlines the same direction around the path.
    const size_t n = all.size();
    for (size_t i = 0; i < n; ++i) {
        const gp_Pnt &a = all[i ? i - 1 : closed ? n - 1 : 0].middle, &b = all[i + 1 < n ? i + 1 : closed ? 0 : i].middle; const gp_Vec go(a, b);
        if (go.Magnitude() < 1e-9 || std::fabs(go.Normalized().Dot(all[i].normal)) < 1e-3) return false; if (go.Dot(all[i].normal) < 0) turnOver(all[i]);
    }
    return true;
}
// Starts each outline at the corner that corresponds to the first corner of the outline before it.
bool lineUp(std::vector<Ring>& all, bool closed) {
    const size_t n = all.size(), m = all[0].edges.size(); for (auto& r : all) if (r.edges.size() != m) return false; if (m < 2) return false;
    if (!turnAll(all, closed)) return false;
    for (size_t i = 1; i < n; ++i) {
        const Ring& a = all[i - 1]; Ring& b = all[i]; if (a.normal.Dot(b.normal) < -0.999) return false; const gp_Quaternion q(a.normal, b.normal); double low = 1e300; size_t best = 0;
        for (size_t k = 0; k < m; ++k) { double d = 0; for (size_t j = 0; j < m; ++j) d += gp_Vec(q.Multiply(gp_Vec(a.middle, a.at[j]))).Subtracted(gp_Vec(b.middle, b.at[(j + k) % m])).SquareMagnitude(); if (d < low - 1e-9) low = d, best = k; }
        std::rotate(b.edges.begin(), b.edges.begin() + (std::ptrdiff_t)best, b.edges.end()); std::rotate(b.at.begin(), b.at.begin() + (std::ptrdiff_t)best, b.at.end());
    }
    return true;
}
// Divides the outlines, so that each has the same number of edges. The fractions of the length of the outline tell where.
void divide(std::vector<Ring>& all) {
    const size_t n = all.size(); size_t base = 0; for (size_t i = 1; i < n; ++i) if (all[i].edges.size() > all[base].edges.size()) base = i;
    auto length = [](const TopoDS_Edge& e) { BRepAdaptor_Curve c(e); return GCPnts_AbscissaPoint::Length(c); };
    auto cut = [&](const TopoDS_Edge& e, const std::vector<double>& at) {   // at: distances from the start in the direction of the edge
        BRepAdaptor_Curve c(e); const bool back = e.Orientation() == TopAbs_REVERSED; double f, l; Handle(Geom_Curve) g = BRep_Tool::Curve(e, f, l); if (g.IsNull()) fail("The loft does not work with these sketches"); std::vector<TopoDS_Edge> out; double from = back ? l : f;
        for (size_t i = 0; i <= at.size(); ++i) { const double to = i == at.size() ? (back ? f : l) : GCPnts_AbscissaPoint(c, back ? -at[i] : at[i], back ? l : f).Parameter(); TopoDS_Edge q = BRepBuilderAPI_MakeEdge(g, std::min(from, to), std::max(from, to)); if (back) q.Reverse(); out.push_back(q); from = to; }
        return out;
    };
    auto starts = [](Ring& r) { r.at.clear(); for (auto& e : r.edges) { BRepAdaptor_Curve c(e); r.at.push_back(c.Value(e.Orientation() == TopAbs_REVERSED ? c.LastParameter() : c.FirstParameter())); } };
    auto start = [&](const Ring& a, Ring& b) {   // Moves the start of b to the point that corresponds to the start of a.
        const gp_Vec v = gp_Quaternion(a.normal, b.normal).Multiply(gp_Vec(a.middle, a.at[0]).Normalized());
        if (b.edges.size() > 1) { size_t k = 0; double top = -2; for (size_t i = 0; i < b.at.size(); ++i) if (const double d = gp_Vec(b.middle, b.at[i]).Normalized().Dot(v); d > top + 1e-9) top = d, k = i; std::rotate(b.edges.begin(), b.edges.begin() + (std::ptrdiff_t)k, b.edges.end()); std::rotate(b.at.begin(), b.at.begin() + (std::ptrdiff_t)k, b.at.end()); return; }
        const double L = length(b.edges[0]); double best = 0, top = -2; BRepAdaptor_Curve c(b.edges[0]); const bool back = b.edges[0].Orientation() == TopAbs_REVERSED;
        for (int i = 0; i < 360; ++i) { const double s = L * i / 360, u = GCPnts_AbscissaPoint(c, back ? -s : s, back ? c.LastParameter() : c.FirstParameter()).Parameter(), d = gp_Vec(b.middle, c.Value(u)).Normalized().Dot(v); if (d > top + 1e-12) top = d, best = s; }
        double f, l; const Handle(Geom_Curve) g = BRep_Tool::Curve(b.edges[0], f, l);
        if (best > 0 && !g.IsNull() && g->IsPeriodic()) { const double u = GCPnts_AbscissaPoint(c, back ? -best : best, back ? l : f).Parameter(); b.edges = {BRepBuilderAPI_MakeEdge(g, u, u + g->Period())}; if (back) b.edges[0].Reverse(); starts(b); }
        else if (best > 0) { auto two = cut(b.edges[0], {best}); b.edges = {two[1], two[0]}; starts(b); }
    };
    for (size_t i = base + 1; i < n; ++i) start(all[i - 1], all[i]); for (size_t i = base; i-- > 0;) start(all[i + 1], all[i]);
    std::vector<double> marks;
    for (auto& r : all) { double sum = 0, now = 0; std::vector<double> l; for (auto& e : r.edges) l.push_back(length(e)), sum += l.back(); for (double x : l) { if (now > 0) marks.push_back(now / sum); now += x; } }
    std::sort(marks.begin(), marks.end()); marks.erase(std::unique(marks.begin(), marks.end(), [](double a, double b) { return b - a < 1e-3; }), marks.end());
    for (auto& r : all) {
        double sum = 0, now = 0; for (auto& e : r.edges) sum += length(e); std::vector<TopoDS_Edge> out;
        for (auto& e : r.edges) { const double l = length(e); std::vector<double> at; for (double m : marks) if (const double x = m * sum - now; x > 2e-3 * sum && x < l - 2e-3 * sum) at.push_back(x); for (auto& q : cut(e, at)) out.push_back(q); now += l; }
        r.edges = out; starts(r);
    }
    for (auto& r : all) if (r.edges.size() != all[0].edges.size()) fail("The loft does not work with these sketches. Use the same number of lines and arcs in each sketch");
}
TopoDS_Wire wireOf(const Ring& r) {
    BRepBuilderAPI_MakeWire w; for (auto& e : r.edges) { w.Add(e); if (!w.IsDone()) fail("The loft does not work with these sketches"); } return w.Wire();   // The edges of a divided outline get common corners here.
}
// The points of a closed cubic curve through the points "p" at the parameters "t" (one more than the points). The result has a continuous curvature.
std::vector<std::array<double, 4>> closedCurve(const std::vector<std::array<double, 4>>& p, const std::vector<double>& t) {
    // The slopes s: a closed system of equations. h[i] is the distance from the point i to the next one.
    const size_t n = p.size(); std::vector<double> h(n); for (size_t i = 0; i < n; ++i) h[i] = t[i + 1] - t[i];
    std::vector<std::vector<double>> M(n, std::vector<double>(n + 4, 0));
    for (size_t i = 0; i < n; ++i) {
        const size_t a = (i + n - 1) % n, b = (i + 1) % n; M[i][a] += h[i]; M[i][i] += 2 * (h[a] + h[i]); M[i][b] += h[a];
        for (int k = 0; k < 4; ++k) M[i][n + (size_t)k] = 3 * (h[i] * (p[i][(size_t)k] - p[a][(size_t)k]) / h[a] + h[a] * (p[b][(size_t)k] - p[i][(size_t)k]) / h[i]);
    }
    for (size_t c = 0; c < n; ++c) { size_t x = c; for (size_t r = c; r < n; ++r) if (std::fabs(M[r][c]) > std::fabs(M[x][c])) x = r; std::swap(M[c], M[x]); for (size_t r = 0; r < n; ++r) if (r != c) { const double f = M[r][c] / M[c][c]; for (size_t k = c; k < n + 4; ++k) M[r][k] -= f * M[c][k]; } }
    std::vector<std::array<double, 4>> out;   // For each part: the point and its two control points
    for (size_t i = 0; i < n; ++i) { const size_t b = (i + 1) % n; std::array<double, 4> x, y; for (size_t k = 0; k < 4; ++k) { x[k] = p[i][k] + M[i][n + k] / M[i][i] * h[i] / 3; y[k] = p[b][k] - M[b][n + k] / M[b][b] * h[i] / 3; } out.push_back(p[i]); out.push_back(x); out.push_back(y); }
    out.push_back(p[0]); return out;
}
TopoDS_Shape smoothRing(const std::vector<Ring>& all) {
    const size_t n = all.size(), m = all[0].edges.size(); std::vector<double> t{0}; for (size_t i = 0; i < n; ++i) t.push_back(t.back() + std::max(1e-6, all[i].middle.Distance(all[(i + 1) % n].middle)));
    BRepBuilderAPI_Sewing sew(1e-5); TopoDS_Shape only;
    for (size_t e = 0; e < m; ++e) {
        GeomFill_Profiler g;   // Gives the curves of one side the same degree and the same knots.
        for (size_t i = 0; i < n; ++i) {
            double f, l; Handle(Geom_Curve) c = BRep_Tool::Curve(all[i].edges[e], f, l); if (c.IsNull()) fail("The loft does not work with these sketches"); Handle(Geom_BSplineCurve) b = GeomConvert::CurveToBSplineCurve(new Geom_TrimmedCurve(c, f, l));
            if (b->IsPeriodic()) b->SetNotPeriodic(); if (all[i].edges[e].Orientation() == TopAbs_REVERSED) b->Reverse(); g.AddCurve(b);
        }
        g.Perform(1e-7); const int deg = g.Degree(), np = g.NbPoles(), nk = g.NbKnots();
        TColStd_Array1OfReal ks(1, nk); TColStd_Array1OfInteger ms(1, nk); g.KnotsAndMults(ks, ms);
        const int rows = (int)(3 * n + 1); TColgp_Array2OfPnt P(1, np, 1, rows); TColStd_Array2OfReal W(1, np, 1, rows);
        std::vector<TColgp_Array1OfPnt> ps(n, TColgp_Array1OfPnt(1, np)); std::vector<TColStd_Array1OfReal> ws(n, TColStd_Array1OfReal(1, np)); for (size_t i = 0; i < n; ++i) g.Poles((int)i + 1, ps[i]), g.Weights((int)i + 1, ws[i]);
        for (int j = 1; j <= np; ++j) {
            std::vector<std::array<double, 4>> q; for (size_t i = 0; i < n; ++i) { const double w = ws[i](j); q.push_back({ps[i](j).X() * w, ps[i](j).Y() * w, ps[i](j).Z() * w, w}); }
            const auto r = closedCurve(q, t); for (int k = 0; k < rows; ++k) { const auto& v = r[(size_t)k]; if (v[3] < 1e-6) fail("The loft does not work with these sketches"); W(j, k + 1) = v[3]; P(j, k + 1) = gp_Pnt(v[0] / v[3], v[1] / v[3], v[2] / v[3]); }
        }
        TColStd_Array1OfReal kv(1, (int)n + 1); TColStd_Array1OfInteger mv(1, (int)n + 1); for (int i = 1; i <= (int)n + 1; ++i) kv(i) = t[(size_t)i - 1], mv(i) = i == 1 || i == (int)n + 1 ? 4 : 3;
        Handle(Geom_BSplineSurface) s = new Geom_BSplineSurface(P, W, ks, kv, ms, mv, deg, 3); for (int i = 2; i <= (int)n; ++i) s->RemoveVKnot(i, 1, 1e-6);   // Without double knots, the surface stays one face.
        const TopoDS_Face face = BRepBuilderAPI_MakeFace(s, 1e-6).Face(); only = face; sew.Add(face);
    }
    TopoDS_Shell shell; BRep_Builder b;
    if (m == 1) { b.MakeShell(shell); b.Add(shell, only); shell.Closed(true); }
    else { sew.Perform(); TopExp_Explorer x(sew.SewedShape(), TopAbs_SHELL); if (!x.More() || sew.NbFreeEdges()) fail("The loft does not work with these sketches"); shell = TopoDS::Shell(x.Current()); shell.Closed(true); }
    TopoDS_Solid s = BRepBuilderAPI_MakeSolid(shell).Solid(); BRepLib::OrientClosedSolid(s); return s;
}
}

// True if parts of the surface that are not adjacent go through each other, for example if the sections have an incorrect sequence.
// The check with OpenCASCADE can need 15 s for surfaces like these. The triangles need some milliseconds.
bool crossesItself(const TopoDS_Shape& s) {
    const Mesh m = tessellate(s, std::clamp(diagonal(s) / 1000, 0.01, 10.0)); const size_t n = m.tri.size() / 3; if (!n) return false;
    struct Tri { gp_Pnt p[3]; int id[3]; double lo[3], hi[3]; }; std::vector<Tri> all(n); std::map<std::array<long long, 3>, int> ids; Vec3 lo, hi; bounds(s, lo, hi); const double gap = 1e-3 * std::hypot(hi.x - lo.x, hi.y - lo.y, hi.z - lo.z);
    for (size_t i = 0; i < n; ++i) {
        Tri& q = all[i]; for (int k = 0; k < 3; ++k) { const size_t v = 3 * (size_t)m.tri[3 * i + (size_t)k]; q.p[k] = gp_Pnt(m.pos[v], m.pos[v + 1], m.pos[v + 2]); std::array<long long, 3> key; for (int a = 0; a < 3; ++a) key[(size_t)a] = std::llround(q.p[k].Coord(a + 1) * 1e3); q.id[k] = ids.emplace(key, (int)ids.size()).first->second; }
        for (int a = 0; a < 3; ++a) { q.lo[a] = std::min({q.p[0].Coord(a + 1), q.p[1].Coord(a + 1), q.p[2].Coord(a + 1)}); q.hi[a] = std::max({q.p[0].Coord(a + 1), q.p[1].Coord(a + 1), q.p[2].Coord(a + 1)}); }
    }
    const int axis = hi.x - lo.x >= hi.y - lo.y && hi.x - lo.x >= hi.z - lo.z ? 0 : hi.y - lo.y >= hi.z - lo.z ? 1 : 2; std::sort(all.begin(), all.end(), [&](auto& a, auto& b) { return a.lo[axis] < b.lo[axis]; });
    std::map<std::pair<int, const Tri*>, std::pair<double, double>> on;   // For a corner that is on a triangle: how far its neighbors are below and above this triangle
    auto through = [&](const Tri& a, const Tri& b) {   // An edge of a goes through b, and its two ends are not near the plane of b.
        const gp_Vec u(b.p[0], b.p[1]), v(b.p[0], b.p[2]); gp_Vec w = u.Crossed(v); const double l = w.Magnitude(); if (l < 1e-12) return false; w /= l; double d[3]; for (int k = 0; k < 3; ++k) d[k] = gp_Vec(b.p[0], a.p[k]).Dot(w);
        for (int k = 0; k < 3; ++k) {
            const double x = d[k], y = d[(k + 1) % 3]; if (x * y >= 0 || std::min(std::fabs(x), std::fabs(y)) < gap) continue; const gp_Vec e(b.p[0], a.p[k].Translated(gp_Vec(a.p[k], a.p[(k + 1) % 3]) * (x / (x - y))));
            const double p = e.Crossed(v).Dot(w) / l, q = u.Crossed(e).Dot(w) / l; if (p > 1e-6 && q > 1e-6 && p + q < 1 - 1e-6) return true;
        }
        for (int k = 0; k < 3; ++k) if (std::fabs(d[k]) < gap) {
            const gp_Vec e(b.p[0], a.p[k]); const double p = e.Crossed(v).Dot(w) / l, q = u.Crossed(e).Dot(w) / l; if (p < -1e-6 || q < -1e-6 || p + q > 1 + 1e-6) continue;
            auto& r = on.try_emplace({a.id[k], &b}, 0.0, 0.0).first->second; for (double x : d) r.first = std::min(r.first, x), r.second = std::max(r.second, x); if (r.first < -gap && r.second > gap) return true;
        }
        return false;
    };
    for (size_t i = 0; i < n; ++i) for (size_t j = i + 1; j < n && all[j].lo[axis] <= all[i].hi[axis]; ++j) {
        const Tri &a = all[i], &b = all[j]; bool away = false; for (int k = 0; k < 3; ++k) away |= a.lo[k] > b.hi[k] || b.lo[k] > a.hi[k]; if (away) continue;
        bool common = false; for (int x : a.id) for (int y : b.id) common |= x == y; if (!common && (through(a, b) || through(b, a))) return true;
    }
    return false;
}

TopoDS_Shape throughWires(const std::vector<TopoDS_Wire>& w, const std::vector<gp_Pnt>& at, bool smooth, bool closed) {
    const size_t n = w.size(); std::vector<Ring> rings; std::vector<TopoDS_Wire> use; for (auto& x : w) if (!x.IsNull()) rings.push_back(ringOf(x)), use.push_back(x);
    const bool own = n > 2 && rings.size() > 1 && lineUp(rings, closed);
    bool divided = false; if (own) for (size_t i = 0; i < rings.size(); ++i) use[i] = wireOf(rings[i]);
    else if (n > 2 && std::any_of(rings.begin(), rings.end(), [&](auto& r) { return r.edges.size() != rings[0].edges.size(); })) {
        if (!turnAll(rings, closed)) fail("The loft does not work with these sketches. Examine their sequence"); divide(rings); divided = true; for (size_t i = 0; i < use.size(); ++i) use[i] = wireOf(rings[i]);
    } else if (closed) {   // OpenCASCADE finds the corresponding start points of circles.
        TopTools_SequenceOfShape l; for (auto& x : use) l.Append(x); l.Append(use[0]); BRepFill_CompatibleWires c(l); c.Perform(); if (!c.IsDone() || c.Shape().Length() != (int)use.size() + 1) fail("The loft does not work with these sketches");
        for (size_t i = 0; i < use.size(); ++i) use[i] = TopoDS::Wire(c.Shape()((int)i + 1)), rings[i] = ringOf(use[i]);
    }
    if (smooth && closed) return smoothRing(rings);
    BRepOffsetAPI_ThruSections t(true, !smooth || n == 2, 1e-6); size_t k = 0;
    for (size_t i = 0; i < n; ++i) if (w[i].IsNull()) t.AddVertex(BRepBuilderAPI_MakeVertex(at[i]).Vertex()); else t.AddWire(use[k++]);
    if (closed) t.AddWire(use[0]);
    t.CheckCompatibility(!own && !closed && !divided); Progress g; t.Build(g.range()); if (!t.IsDone()) fail("The loft does not work with these sketches"); return t.Shape();
}
}
