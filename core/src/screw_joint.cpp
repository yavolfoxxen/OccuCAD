// SPDX-License-Identifier: LGPL-2.1-or-later
#include "screw_joint.h"
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRepPrimAPI_MakeRevol.hxx>
#include <BRep_Builder.hxx>
#include <IntCurvesFace_ShapeIntersector.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS_Compound.hxx>
#include <gp_Lin.hxx>
namespace vrcad {
namespace {
// The usual lengths of screws (ISO 888)
const double kLengths[] = {3, 4, 5, 6, 8, 10, 12, 16, 20, 25, 30, 35, 40, 45, 50, 55, 60, 65, 70, 80, 90, 100, 110, 120, 130, 140, 150, 160, 180, 200};
using Span = std::pair<double, double>;
// The parts of a line that are in the solid, from the point p
std::vector<Span> spans(const TopoDS_Shape& s, const gp_Pnt& p, const gp_Dir& d) {
    IntCurvesFace_ShapeIntersector x; x.Load(s, 1e-6); x.Perform(gp_Lin(p, d), -1e-5, 1e6); std::vector<double> t; if (x.IsDone()) for (int i = 1; i <= x.NbPnt(); ++i) t.push_back(x.WParameter(i));
    std::sort(t.begin(), t.end()); t.erase(std::unique(t.begin(), t.end(), [](double a, double b) { return b - a < 1e-5; }), t.end()); std::vector<Span> out;
    for (size_t i = 0; i + 1 < t.size(); ++i) {
        const gp_Pnt m = p.Translated(gp_Vec(d) * ((t[i] + t[i + 1]) / 2)); bool in = false;
        for (TopExp_Explorer e(s, TopAbs_SOLID); e.More() && !in; e.Next()) in = BRepClass3d_SolidClassifier(e.Current(), m, 1e-7).State() == TopAbs_IN;
        if (!in) continue; if (!out.empty() && std::fabs(out.back().second - t[i]) < 1e-9) out.back().second = t[i + 1]; else out.push_back({t[i], t[i + 1]});
    }
    return out;
}
TopoDS_Shape turned(const gp_Ax2& a, const std::vector<V2>& profile) {   // The points are (distance from the axis, distance along the axis)
    BRepBuilderAPI_MakePolygon m; for (auto& q : profile) m.Add(a.Location().Translated(gp_Vec(a.XDirection()) * q.x + gp_Vec(a.Direction()) * q.y)); m.Close();
    return BRepPrimAPI_MakeRevol(BRepBuilderAPI_MakeFace(m.Wire(), true).Face(), a.Axis()).Shape();
}
}
ScrewJoint screwJoint(const json& p, const std::map<std::string, double>& vars) {
    ScrewJoint q; q.screw = &screwOf(p); q.size = std::atof(q.screw->name + 1); const std::string fit = text(p, "fit", "normal"), end = text(p, "end", "thread");
    if (fit != "fine" && fit != "normal" && fit != "coarse") bad("The fit must be fine, normal or coarse"); q.hole = screwHole(p); if (q.hole.cone) q.hole.depth = (q.hole.head - q.hole.d) / 2;
    if (end == "thread") { q.d = q.screw->thread; q.deep = 3 * q.size; } else if (end == "insert") { q.end = ScrewJoint::Insert; q.d = value(p, "insert_diameter", vars, text(json{{"x", q.screw->insert}}, "x").c_str()); q.deep = insertDepth(p); } else if (end == "nut") { q.end = ScrewJoint::Nut; q.d = q.hole.d; } else bad("The end must be thread, insert or nut");
    if (p.contains("depth")) { if (q.end == ScrewJoint::Nut) bad("A nut needs no depth"); q.deep = value(p, "depth", vars); } if (!(q.d > 0 && q.d <= 100) || !(q.deep >= 1 && q.deep <= 1000)) bad("The depth of the hole must be from 1 to 1000 mm");
    q.gap = value(p, "nut_gap", vars, "0.2"); q.angle = value(p, "nut_angle", vars, "0"); if (!(q.gap >= 0 && q.gap <= 10)) bad("The gap of the nut must be from 0 to 10 mm");
    if (p.contains("length")) { q.length = value(p, "length", vars); if (!(q.length >= 1 && q.length <= 1000)) bad("The length of the screw must be from 1 to 1000 mm"); }
    return q;
}
ScrewHoles screwHoles(const ScrewJoint& q, const gp_Ax3& a, const std::vector<V2>& at, const std::map<int, TopoDS_Shape>& bodies, int first, int last, bool model) {
    if (at.empty()) bad("The sketch has no points for the screws"); if (at.size() > 200) bad("The sketch must have 200 points or less");
    const gp_Dir down = a.Direction().Reversed(); auto pointOf = [&](const V2& c) { return gp_Pnt(a.Location().XYZ() + a.XDirection().XYZ() * c.x + a.YDirection().XYZ() * c.y); };
    std::vector<std::map<int, std::vector<Span>>> hit(at.size()); for (size_t i = 0; i < at.size(); ++i) for (auto& [id, s] : bodies) if (auto l = spans(s, pointOf(at[i]), down); !l.empty()) hit[i][id] = l;
    auto nearest = [&](int without, double from) { int b = 0; double t = 1e300; for (auto& [id, l] : hit[0]) if (id != without && l[0].first < t - 1e-9 && l[0].first >= from - 1e-5) { t = l[0].first; b = id; } return b; };
    ScrewHoles r; r.first = first && bodies.count(first) ? first : nearest(0, -1); if (!r.first || !hit[0].count(r.first)) bad("The screw does not touch the solid");
    r.last = last ? last : nearest(r.first, hit[0][r.first][0].first); if (!r.last) bad("There is no second solid behind this face"); if (r.last == r.first) bad("Select two different solids"); if (!bodies.count(r.last)) bad("The last solid of the screws is not there");
    const Screw& k = *q.screw; const double bearing = q.hole.cone ? 0 : q.hole.depth, nut = k.nutHeight; double longest = 1e300, least = 0; std::map<int, std::vector<TopoDS_Shape>> cut; std::vector<double> ends;
    for (size_t i = 0; i < at.size(); ++i) {
        auto l = hit[i].find(r.last); if (l == hit[i].end()) bad(at.size() > 1 ? "One of the screws does not touch the last solid" : "The screw does not touch the last solid");
        const double in = l->second[0].first, out = l->second[0].second, room = out - in; if (in < bearing + 1e-6) bad("There is no solid between the head of the screw and the last solid");
        bool flush = false; std::set<int> through; for (auto& [id, v] : hit[i]) if (id != r.last && v[0].first < in - 1e-5) { through.insert(id); for (auto& x : v) flush |= std::fabs(x.second - in) < 1e-3; }
        if (!through.count(r.first)) bad(at.size() > 1 ? "One of the screws does not touch the first solid" : "The screw does not touch the first solid");
        bool deeper = false; for (int id : through) for (auto& x : hit[i][id]) deeper |= x.first < in - 1e-5 && x.second > in + 1e-3;
        const TopoDS_Shape pass = holes({at[i]}, a, q.hole.d, in + (flush && !deeper ? 0.5 : 0), q.hole.head, q.hole.depth, q.hole.cone); for (int id : through) cut[id].push_back(pass);
        if (q.end == ScrewJoint::Nut) {
            NutPocket n; n.width = k.nut + 2 * q.gap; n.depth = nut; n.angle = q.angle; n.outside = true; n.start.push_back(out - nut); r.thin |= room < nut + 1; if (room < nut + 0.2) bad("The last solid is too thin for the nut");
            cut[r.last].push_back(holes({at[i]}, a, q.d, out + nut, 0, 0, false, &n)); least = std::max(least, out - bearing); ends.push_back(out - nut); continue;
        }
        const bool open = room < q.deep + 1;   // A bottom of less than 1 mm is too thin.
        cut[r.last].push_back(holes({at[i]}, a, q.d, in + (open ? room + 1 : q.deep), 0, 0, false)); r.thin |= room < (q.end == ScrewJoint::Insert ? q.deep - 1 : 1.5 * q.size);
        longest = std::min(longest, in - bearing + (open ? std::min(room, q.deep) : q.deep - 0.5)); least = std::max(least, in - bearing + std::min(q.size, room));
    }
    r.length = q.length; if (!r.length) { if (q.end == ScrewJoint::Nut) { for (double x : kLengths) if (x >= least - 1e-6) { r.length = x; break; } } else for (double x : kLengths) if (x <= longest + 1e-6 && x >= least - 1e-6) r.length = x; }
    for (auto& [id, l] : cut) { BRep_Builder b; TopoDS_Compound c; b.MakeCompound(c); for (auto& x : l) b.Add(c, x); r.cuts.push_back({id, l.size() == 1 ? l[0] : TopoDS_Shape(c)}); }
    std::stable_partition(r.cuts.begin(), r.cuts.end(), [&](auto& x) { return x.first == r.first; });
    if (!model) return r; const double length = r.length ? r.length : std::max(1.0, std::floor(longest));   // No usual length fits: the longest screw that fits
    BRep_Builder b; TopoDS_Compound c; b.MakeCompound(c); const double w = q.size / 2, head = k.head / 2;
    for (size_t i = 0; i < at.size(); ++i) {
        const gp_Ax2 x(pointOf(at[i]), down, a.XDirection()); const double e = bearing + length;
        if (q.hole.cone) { const double h = q.hole.head / 2 - 0.1; if (e <= h - w) bad("The screw is too short"); b.Add(c, turned(x, {{0, 0}, {h, 0}, {w, h - w}, {w, e}, {0, e}})); }
        else b.Add(c, turned(x, {{0, bearing - q.size}, {head, bearing - q.size}, {head, bearing}, {w, bearing}, {w, e}, {0, e}}));
        if (q.end == ScrewJoint::Nut) {
            BRepBuilderAPI_MakePolygon m; const gp_Pnt o = x.Location().Translated(gp_Vec(down) * ends[i]); for (int j = 0; j < 6; ++j) { const double t = j * kPi / 3 + q.angle * kPi / 180, s = k.nut / std::sqrt(3.0); m.Add(o.Translated(gp_Vec(a.XDirection()) * (s * std::cos(t)) + gp_Vec(a.YDirection()) * (s * std::sin(t)))); } m.Close();
            b.Add(c, boolean(BRepPrimAPI_MakePrism(BRepBuilderAPI_MakeFace(m.Wire(), true).Face(), gp_Vec(down) * nut).Shape(), BRepPrimAPI_MakeCylinder(gp_Ax2(o.Translated(gp_Vec(down) * -1), down), w + 0.05, nut + 2).Solid(), '-'));
        }
    }
    r.model = c; return r;
}
}
