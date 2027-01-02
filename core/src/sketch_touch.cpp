// SPDX-License-Identifier: LGPL-2.1-or-later
// Lines, circles and arcs that touch two or three curves. OpenCASCADE gives all solutions.
#include "sketch.h"
#include "sketch_touch.h"
#include <GccAna_Circ2d2TanRad.hxx>
#include <GccAna_Circ2d3Tan.hxx>
#include <GccAna_Lin2d2Tan.hxx>
#include <GccEnt.hxx>
#include <GccEnt_QualifiedCirc.hxx>
#include <GccEnt_QualifiedLin.hxx>
#include <Standard_Failure.hxx>
#include <gp_Circ2d.hxx>
#include <gp_Lin2d.hxx>
#include <algorithm>
#include <cmath>
#include <numbers>
namespace vrcad {
namespace {
constexpr double kTol = 1e-7, kPi = std::numbers::pi;
struct Item { int id; bool round; gp_Circ2d c; gp_Lin2d l; size_t place; };
GccEnt_QualifiedCirc qc(const Item& i) { return GccEnt::Unqualified(i.c); }
GccEnt_QualifiedLin ql(const Item& i) { return GccEnt::Unqualified(i.l); }
}
std::vector<Touch> touching(const Sketch& s, const std::string& kind, const std::vector<int>& curves, const std::vector<V2>& near, double radius) {
    std::vector<Item> q; std::vector<Touch> out; if (near.size() != curves.size()) return out;
    for (size_t i = 0; i < curves.size(); ++i) {
        Item t{curves[i], false, {}, {}, i}; if (std::count(curves.begin(), curves.end(), t.id) > 1) return out;
        if (t.id == kAxisX || t.id == kAxisY) t.l = gp_Lin2d({0, 0}, t.id == kAxisX ? gp_Dir2d(1, 0) : gp_Dir2d(0, 1));
        else {
            const Geometry* g = s.geo(t.id); if (!g) return out;
            if (g->type == Geo::Line) { if (std::hypot(g->v[2] - g->v[0], g->v[3] - g->v[1]) < 1e-6) return out; t.l = gp_Lin2d({g->v[0], g->v[1]}, gp_Dir2d(g->v[2] - g->v[0], g->v[3] - g->v[1])); }
            else if (g->type == Geo::Circle || g->type == Geo::Arc) { t.round = true; t.c = gp_Circ2d(gp_Ax2d({g->v[0], g->v[1]}, {1, 0}), g->v[2]); }
            else return out;
        }
        q.push_back(t);
    }
    std::stable_sort(q.begin(), q.end(), [](auto& a, auto& b) { return a.round > b.round; });   // OpenCASCADE wants the circles first.
    const size_t n = q.size(), rounds = (size_t)std::count_if(q.begin(), q.end(), [](auto& i) { return i.round; });
    auto keep = [&](Touch t, const gp_Pnt2d* p) {
        t.at.resize(n); for (size_t i = 0; i < n; ++i) { t.at[q[i].place] = {p[i].X(), p[i].Y()}; }
        for (size_t i = 0; i < n; ++i) { t.score += std::hypot(t.at[i].x - near[i].x, t.at[i].y - near[i].y); if (!std::isfinite(t.at[i].x + t.at[i].y)) return; }
        for (auto& o : out) { bool same = o.r == t.r || std::fabs(o.r - t.r) < 1e-6; for (size_t i = 0; i < n; ++i) same = same && std::hypot(o.at[i].x - t.at[i].x, o.at[i].y - t.at[i].y) < 1e-6; if (same) return; }
        out.push_back(t);
    };
    try {
        double a, b; gp_Pnt2d p[3];
        if (kind == "line") {
            if (n != 2 || rounds != 2) return out;
            const GccAna_Lin2d2Tan k(qc(q[0]), qc(q[1]), kTol); if (!k.IsDone()) return out;
            for (int i = 1; i <= k.NbSolutions(); ++i) { k.Tangency1(i, a, b, p[0]); k.Tangency2(i, a, b, p[1]); if (p[0].Distance(p[1]) > 1e-6) keep({}, p); }
        } else if (n == 2) {
            if (!(radius > 1e-6)) return out;
            const GccAna_Circ2d2TanRad k = rounds == 2 ? GccAna_Circ2d2TanRad(qc(q[0]), qc(q[1]), radius, kTol) : rounds ? GccAna_Circ2d2TanRad(qc(q[0]), ql(q[1]), radius, kTol) : GccAna_Circ2d2TanRad(ql(q[0]), ql(q[1]), radius, kTol);
            if (!k.IsDone()) return out;
            for (int i = 1; i <= k.NbSolutions(); ++i) {
                if (k.IsTheSame1(i) || k.IsTheSame2(i)) continue;
                k.Tangency1(i, a, b, p[0]); k.Tangency2(i, a, b, p[1]); const gp_Circ2d c = k.ThisSolution(i); Touch t; t.c = {c.Location().X(), c.Location().Y()}; t.r = c.Radius(); keep(t, p);
            }
        } else if (n == 3) {
            const GccAna_Circ2d3Tan k = rounds == 3 ? GccAna_Circ2d3Tan(qc(q[0]), qc(q[1]), qc(q[2]), kTol) : rounds == 2 ? GccAna_Circ2d3Tan(qc(q[0]), qc(q[1]), ql(q[2]), kTol) : rounds ? GccAna_Circ2d3Tan(qc(q[0]), ql(q[1]), ql(q[2]), kTol) : GccAna_Circ2d3Tan(ql(q[0]), ql(q[1]), ql(q[2]), kTol);
            if (!k.IsDone()) return out;
            for (int i = 1; i <= k.NbSolutions(); ++i) {
                if (k.IsTheSame1(i) || k.IsTheSame2(i) || k.IsTheSame3(i)) continue;
                k.Tangency1(i, a, b, p[0]); k.Tangency2(i, a, b, p[1]); k.Tangency3(i, a, b, p[2]); const gp_Circ2d c = k.ThisSolution(i); Touch t; t.c = {c.Location().X(), c.Location().Y()}; t.r = c.Radius(); if (t.r > 1e-6 && t.r < 1e5) keep(t, p);
            }
        }
    } catch (const Standard_Failure&) {}
    if (kind == "arc") {   // The small part and the large part between the two curves
        std::vector<Touch> all;
        for (auto& t : out) {
            auto angle = [&](V2 p) { return std::atan2(p.y - t.c.y, p.x - t.c.x); }; const double a = angle(t.at[0]), b = angle(t.at[1]); double w = std::fmod(b - a + 4 * kPi, 2 * kPi); if (w < 1e-6 || w > 2 * kPi - 1e-6) continue;
            Touch u = t, z = t; u.a0 = a; u.a1 = a + w; u.first = 0; z.a0 = b; z.a1 = b + 2 * kPi - w; z.first = 1; (w <= kPi ? z : u).score += 1e-3; all.push_back(u); all.push_back(z);
        }
        out = all;
    }
    std::stable_sort(out.begin(), out.end(), [](auto& a, auto& b) { return a.score < b.score; });
    return out;
}
Geometry shapeOf(const Touch& t, const std::string& kind) {
    Geometry g; if (kind == "line") { g.type = Geo::Line; g.v[0] = t.at[0].x; g.v[1] = t.at[0].y; g.v[2] = t.at[1].x; g.v[3] = t.at[1].y; return g; }
    g.type = kind == "arc" ? Geo::Arc : Geo::Circle; g.v[0] = t.c.x; g.v[1] = t.c.y; g.v[2] = t.r; g.v[3] = t.a0; g.v[4] = t.a1; return g;
}
int addTouch(Sketch& s, const Touch& t, const std::string& kind, const std::vector<int>& curves, const std::string& radius) {
    Geometry g = shapeOf(t, kind); g.id = s.nextId++; s.geos.push_back(g);
    for (size_t i = 0; i < curves.size(); ++i) s.addConstraint(Con::Tangent, {g.id, kind == "circle" ? Edge : kind == "arc" ? ((int)i == t.first ? Start : End) : i ? End : Start}, {curves[i], Edge});
    if (curves.size() == 2 && !radius.empty()) s.addConstraint(Con::Radius, {g.id, Edge}, {}, {}, radius);
    return g.id;
}
}
