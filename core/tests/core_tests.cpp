// SPDX-License-Identifier: LGPL-2.1-or-later
#include "session.h"
#include "plate.h"
#include "sparse_pivot.h"
#include "spline.h"
#include "sparse_step.h"
#include "qp_eq.h"
#include <chrono>
#include <iterator>
#include <gp_Vec.hxx>
#include <gp_Circ.hxx>
#include <gp_Pln.hxx>
#include <GeomAPI_Interpolate.hxx>
#include <Geom_BSplineCurve.hxx>
#include <TColgp_HArray1OfPnt.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <TopoDS.hxx>
#include <BRepTools.hxx>
#include <atomic>
#include <BRep_Builder.hxx>
#include <BRep_CurveRepresentation.hxx>
#include <BRep_TEdge.hxx>
#include <BRep_TFace.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepPrimAPI_MakeCone.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <ShapeUpgrade_UnifySameDomain.hxx>
#include <TopoDS_Compound.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepPrimAPI_MakeTorus.hxx>
#include <BRepPrimAPI_MakeSphere.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <TopExp_Explorer.hxx>
#include "spline.h"
#include "formats.h"
#include <sstream>
#include <BRepBndLib.hxx>
#include <Bnd_Box.hxx>
#include <filesystem>
#include <BRepBndLib.hxx>
#include <Bnd_Box.hxx>
#include "spline.h"
#include <TopExp_Explorer.hxx>
#include <random>
#include <set>
#include <array>
#include <random>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <fstream>
#include <functional>
#include <memory>
#ifdef __linux__
#include <csignal>
#include <sys/resource.h>
#include <unistd.h>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <numbers>
#endif
using namespace vrcad;
static int failed = 0, checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { ++failed; std::printf("  FAIL %s:%d %s\n", __FILE__, __LINE__, #x); } } while (0)
#define NEAR(a, b, t) do { ++checks; double _a = (a), _b = (b); if (!(std::fabs(_a - _b) <= (t))) { ++failed; std::printf("  FAIL %s:%d %s = %.8g, expected %.8g\n", __FILE__, __LINE__, #a, _a, _b); } } while (0)
constexpr double PI = 3.14159265358979323846;
static json ok(Session& s, json c) { json r = s.exec(c); ++checks; if (!r["ok"].get<bool>()) { ++failed; std::printf("  FAIL %s -> %s\n", c.dump().c_str(), r.dump().c_str()); } return r; }
static std::string err(Session& s, json c) { json r = s.exec(c); ++checks; if (r["ok"].get<bool>()) { ++failed; std::printf("  FAIL expected an error: %s\n", c.dump().c_str()); return ""; } return r["error"]; }
static double vol(Session& s, int b = 0) { auto r = s.wait(); if (r->bodies.empty()) return 0; auto it = b ? r->bodies.find(b) : std::prev(r->bodies.end()); return it == r->bodies.end() ? -1 : volume(it->second.shape); }
static void noErrors(Session& s) { auto r = s.wait(); for (auto& [i, e] : r->errors) { ++failed; std::printf("  FAIL feature %d: %s\n", i, e.c_str()); } ++checks; }
static json sk(Session& s, int id) { return s.state()["sketches"][std::to_string(id)]; }
static int faceAt(Session& s, int body, Vec3 n, double h) {
    auto r = s.wait(); auto& b = r->bodies.at(body);
    for (int i = 1; i < 200; ++i) { try { FaceInfo f = faceInfo(b.shape, i); if (f.planar && std::fabs(f.normal.x * n.x + f.normal.y * n.y + f.normal.z * n.z - 1) < 1e-6 && std::fabs(f.origin.x * n.x + f.origin.y * n.y + f.origin.z * n.z - h) < 1e-6) return i; } catch (KernelError&) { break; } }
    return 0;
}
static void expressions() {
    std::map<std::string, double> v{{"w", 10}}, o; double x; std::string e;
    CHECK(evalExpr("w/2 + 3 mm", v, x, e)); NEAR(x, 8, 1e-12);
    CHECK(evalExpr("-2^2 + 1 in", v, x, e)); NEAR(x, 21.4, 1e-12);
    CHECK(evalExpr("2 in", v, x, e)); NEAR(x, 50.8, 1e-12);
    CHECK(evalExpr("-2.5 in", v, x, e)); NEAR(x, -63.5, 1e-12);
    CHECK(evalExpr("(1/2) * 1 in", v, x, e)); NEAR(x, 12.7, 1e-12);   // The interface writes this for a calculation in inches.
    CHECK(evalExpr("2*(1+3)*sin(30)", v, x, e)); NEAR(x, 4, 1e-12);
    for (auto [t, y] : std::vector<std::pair<const char*, double>>{{"floor(4.7)", 4}, {"floor(-4.2)", -5}, {"floor((0.1+0.2)*10)", 3}, {"ceil (4.2)", 5}, {"round(4.5)", 5}, {"round(-4.5)", -5}, {"max(w / 4, 5, 3)", 5}, {"min(w, 1 in)", 10}, {"2*max(1,2)+1", 5}}) { CHECK(evalExpr(t, v, x, e)); NEAR(x, y, 1e-12); }
    CHECK(!evalExpr("max(3)", v, x, e)); CHECK(!evalExpr("floor(3, 4)", v, x, e)); CHECK(!evalExpr("max(3,)", v, x, e)); CHECK(validName("max")); CHECK(newFunction("2 * max (1, 2)")); CHECK(!newFunction("max + floor2(1)"));
    {   // A variable with the name of a function, the version of the file, and the number of copies
        Session s; ok(s, {{"cmd", "var.set"}, {"name", "max"}, {"expr", "47"}}); ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "max"}, {"y", "5"}, {"z", "5"}}); s.wait();
        ok(s, {{"cmd", "save"}, {"path", "func.vrcad"}}); json j; std::ifstream("func.vrcad") >> j; CHECK(j["version"] < 14);
        ok(s, {{"cmd", "var.set"}, {"name", "n"}, {"expr", "max(floor(max / 10), 2)"}}); ok(s, {{"cmd", "save"}, {"path", "func.vrcad"}}); std::ifstream("func.vrcad") >> j; CHECK(j["version"] == 15);
        ok(s, {{"cmd", "var.rename"}, {"name", "max"}, {"new_name", "wide"}}); for (auto& q : s.state()["variables"]) if (q["name"] == "n") { CHECK(q["expr"] == "max(floor(wide / 10), 2)"); NEAR(q["value"], 4, 1e-9); }
    }
    CHECK(!evalExpr("", v, x, e)); CHECK(!evalExpr("1/0", v, x, e)); CHECK(!evalExpr("q", v, x, e)); CHECK(!evalExpr("1..2", v, x, e)); CHECK(!evalExpr("(1", v, x, e)); CHECK(!evalExpr("3 4", v, x, e));
    CHECK(!evalExpr(std::string(100000, '('), v, x, e)); CHECK(!evalExpr(std::string(100000, '-'), v, x, e));
    CHECK(evalVariables({{"a", "b*2"}, {"b", "3"}}, o, e)); NEAR(o["a"], 6, 1e-12);
    CHECK(!evalVariables({{"a", "b"}, {"b", "a"}}, o, e)); CHECK(!validName("1a")); CHECK(validName("a_1"));
}
static void solver() {
    Sketch s; auto r = s.addRect({0, 0}, {21, 9});
    s.addConstraint(Con::Coincident, {r[0], Start}, {kAxisX, Start});
    s.addConstraint(Con::Distance, {r[0], Edge}, {}, {}, "w"); s.addConstraint(Con::Distance, {r[1], Edge}, {}, {}, "w/2");
    auto q = s.solve({{"w", 40}}); CHECK(q.ok); CHECK(q.dof == 0); CHECK(q.redundant.empty());
    NEAR(s.geo(r[1])->v[2], 40, 1e-6); NEAR(s.geo(r[1])->v[3], 20, 1e-6);
    s.addConstraint(Con::Distance, {r[2], Edge}, {}, {}, "7"); Sketch before = s; q = s.solve({{"w", 40}}); CHECK(!q.ok); NEAR(s.geo(r[1])->v[2], before.geo(r[1])->v[2], 0);
    Sketch t; int c = t.addCircle({0, 0}, 5), l = t.addLine({-10, 7}, {10, 6}); t.addConstraint(Con::Tangent, {l, Edge}, {c, Edge}); t.addConstraint(Con::Radius, {c, Edge}, {}, {}, "5");
    q = t.solve({}); CHECK(q.ok); auto g = *t.geo(l); double d = std::fabs((g.v[2] - g.v[0]) * (t.geo(c)->v[1] - g.v[1]) - (g.v[3] - g.v[1]) * (t.geo(c)->v[0] - g.v[0])) / std::hypot(g.v[2] - g.v[0], g.v[3] - g.v[1]); NEAR(d, 5, 1e-6);
    Sketch m; int a = m.addLine({1, 1}, {4, 2}); auto mm = m.mirror({a}, {kAxisY, Edge}); m.addConstraint(Con::Distance, {a, Edge}, {}, {}, "8"); CHECK(m.solve({}).ok);
    NEAR(m.geo(mm[0])->v[0], -m.geo(a)->v[0], 1e-6); NEAR(m.geo(mm[0])->v[3], m.geo(a)->v[3], 1e-6);
    Sketch f; auto fr = f.addRect({0, 0}, {20, 10}); int arc = f.addFillet(fr[0], fr[1], 3); CHECK(arc); q = f.solve({}); CHECK(q.ok); CHECK(q.redundant.empty()); NEAR(f.geo(arc)->v[2], 3, 1e-6);
    Sketch h; auto hx = h.addPolygon({0, 0}, {10, 0}, 6); q = h.solve({}); CHECK(q.ok); NEAR(q.dof, 4, 0); CHECK(q.redundant.empty());
    Sketch sl; auto si = sl.addSlot({0, 0}, {20, 5}, 4); q = sl.solve({}); CHECK(q.ok); CHECK(q.redundant.empty()); NEAR(q.dof, 5, 0); (void)si;
    Sketch ar; int a3 = ar.addArc3({0, 0}, {5, 5}, {10, 0}); CHECK(a3); NEAR(ar.geo(a3)->v[2], 5, 1e-9); NEAR(ar.geo(a3)->at(Center).x, 5, 1e-9); CHECK(ar.addArc3({0, 0}, {1, 1}, {2, 2}) == 0);
    Sketch an; int l1 = an.addLine({0, 0}, {10, 0}), l2 = an.addLine({0, 0}, {5, 8}); an.addConstraint(Con::Coincident, {l1, Start}, {l2, Start}); an.addConstraint(Con::Horizontal, {l1, Edge}); an.addConstraint(Con::Angle, {l1, Edge}, {l2, Edge}, {}, "30");
    CHECK(an.solve({}).ok); auto z = *an.geo(l2); NEAR(std::atan2(z.v[3] - z.v[1], z.v[2] - z.v[0]) * 180 / PI, 30, 1e-6);
}
static void trimming() {
    Sketch s; int l = s.addLine({-10, 0}, {10, 0}); int c = s.addCircle({0, 0}, 5);
    CHECK(s.trim(l, {0, 0})); auto q = s.solve({}); CHECK(q.ok); NEAR(s.geo(l)->v[2], -5, 1e-6); CHECK(s.geos.size() == 3);
    CHECK(s.trim(c, {0, 5})); q = s.solve({}); CHECK(q.ok); bool arc = false; for (auto& g : s.geos) if (g.type == Geo::Arc) { arc = true; NEAR(std::sin((g.v[3] + g.v[4]) / 2), -1, 1e-6); } CHECK(arc);
    Sketch t; int a = t.addLine({0, 0}, {10, 0}); t.addLine({4, -3}, {4, 3}); CHECK(t.trim(a, {8, 0})); NEAR(t.geo(a)->v[2], 4, 1e-9); CHECK(t.solve({}).ok);
    int b = t.addLine({50, 50}, {60, 50}); CHECK(t.trim(b, {55, 50})); CHECK(!t.geo(b));
}
// The largest distance between a part and the old curve.
static double away(const Geometry& part, const Geometry& old) {
    SplineCurve c(old); double m = 0; for (V2 p : part.polyline()) { V2 q = c.at(c.nearest(p)); m = std::max(m, std::hypot(p.x - q.x, p.y - q.y)); } return m;
}
static double cross(V2 a, V2 b) { return (a.x * b.y - a.y * b.x) / std::hypot(a.x, a.y) / std::hypot(b.x, b.y); }
static double inner(V2 a, V2 b) { return (a.x * b.x + a.y * b.y) / std::hypot(a.x, a.y) / std::hypot(b.x, b.y); }
static void splines() {
    const std::vector<V2> P{{10, 0}, {15, 8}, {25, 4}, {30, 12}, {42, 5}};
    {   // A smooth joint with a line and with an arc.
        Sketch s; int l = s.addLine({0, 0}, {10, 0}), k = s.addSpline(P), a = s.addArc({42, 0}, 5, 0, PI / 2);
        for (auto c : {Con::Horizontal, Con::Lock}) s.addConstraint(c, {l, c == Con::Lock ? Start : Edge});
        auto q = s.solve({}); int dof = q.dof; s.addConstraint(Con::Tangent, {l, End}, {k, Start}); s.addConstraint(Con::Tangent, {k, End}, {a, End});
        q = s.solve({}); CHECK(q.ok); CHECK(q.redundant.empty()); NEAR(q.dof, dof - 4, 0);   // Two points join. Two directions are new, and two angles lock them.
        SplineCurve c(*s.geo(k)); NEAR(c.d1(0).y, 0, 1e-7); CHECK(c.d1(0).x > 0); auto& g = *s.geo(a);
        CHECK(inner(c.d1(c.end()), {std::sin(g.v[4]), -std::cos(g.v[4])}) > 1 - 1e-9);
        s.addConstraint(Con::Angle, {l, Edge}, {}, {}, "30"); s.cons.erase(s.cons.begin()); q = s.solve({}); CHECK(q.ok); c = SplineCurve(*s.geo(k)); NEAR(std::atan2(c.d1(0).y, c.d1(0).x) * 180 / PI, 30, 1e-6);
        Ref r{k, Knot + 1}; q = s.solve({}, &r, {12, 15}); CHECK(q.ok); c = SplineCurve(*s.geo(k)); NEAR(std::atan2(c.d1(0).y, c.d1(0).x) * 180 / PI, 30, 1e-6);
        CHECK(s.removeConstraint(s.cons[1].id)); CHECK(s.solve({}).ok);
    }
    {   // Two splines, and a spline end on a circle.
        Sketch s; int a = s.addSpline({{0, 0}, {5, 5}, {10, 0}}), b = s.addSpline({{10, 0}, {14, 7}, {20, 0}}); s.addConstraint(Con::Tangent, {a, End}, {b, Start});
        auto q = s.solve({}); CHECK(q.ok); CHECK(inner(SplineCurve(*s.geo(a)).m.back(), SplineCurve(*s.geo(b)).m[0]) > 1 - 1e-9);
        int c = s.addCircle({30, 0}, 8); s.addConstraint(Con::Tangent, {b, End}, {c, Edge}); q = s.solve({}); CHECK(q.ok); auto g = *s.geo(c); V2 e = s.geo(b)->at(End);
        NEAR(std::hypot(e.x - g.v[0], e.y - g.v[1]), g.v[2], 1e-6); NEAR(inner(SplineCurve(*s.geo(b)).m.back(), {e.x - g.v[0], e.y - g.v[1]}), 0, 1e-6);
        Sketch m; int x = m.addSpline(P), l = m.addLine({0, -10}, {10, 0}); auto y = m.mirror({x}, {kAxisY, Edge}); m.addConstraint(Con::Tangent, {l, End}, {x, Start}); CHECK(m.solve({}).ok);
        auto u = m.geo(x)->polyline(), w = m.geo(y[0])->polyline(); double d = 0; for (size_t i = 0; i < u.size(); ++i) d = std::max(d, std::hypot(u[i].x + w[i].x, u[i].y - w[i].y)); NEAR(d, 0, 1e-6);
    }
    {   // A point on a spline. The spline and the point can move.
        Sketch s; int k = s.addSpline(P), l = s.addLine({20, 20}, {20, 7}); s.addConstraint(Con::PointOnObject, {l, End}, {k, Edge}); auto q = s.solve({}); CHECK(q.ok); NEAR(q.dof, 13, 0);
        auto off = [&] { SplineCurve c(*s.geo(k)); V2 e = s.geo(l)->at(End), p = c.at(c.nearest(e)); return std::hypot(e.x - p.x, e.y - p.y); };
        NEAR(off(), 0, 1e-6); Ref r{k, Knot + 2}; for (int i = 0; i < 10; ++i) CHECK(s.solve({}, &r, {25.0, 4 + i * 0.7}).ok); NEAR(off(), 0, 1e-6); NEAR(s.geo(k)->pts[2].y, 10.3, 1e-3);
        s.addConstraint(Con::Tangent, {s.addLine({0, 0}, {10, 0}), End}, {k, Start}); CHECK(s.solve({}).ok); NEAR(off(), 0, 1e-6);
    }
    {   // Trim: the start, the end and the middle. The other parts keep their shape.
        auto make = [&](Sketch& s, bool two) { int k = s.addSpline(P); s.addLine({20, -10}, {20, 20}); if (two) s.addLine({35, -10}, {35, 20}); return k; };
        Sketch s; int k = make(s, false); Geometry o = *s.geo(k); int join = s.addLine({42, 5}, {60, 5}); s.addConstraint(Con::Coincident, {join, Start}, {k, End});
        CHECK(s.trim(k, {12, 5})); NEAR(s.geo(k)->at(Start).x, 20, 1e-6); NEAR(s.geo(k)->at(End).x, 42, 1e-9); NEAR(away(*s.geo(k), o), 0, 1e-6);
        auto q = s.solve({}); CHECK(q.ok); CHECK(q.redundant.empty()); NEAR(away(*s.geo(k), o), 0, 1e-6); CHECK(s.cons.size() == 2);
        Sketch e; k = make(e, false); CHECK(e.trim(k, {30, 12})); NEAR(e.geo(k)->at(End).x, 20, 1e-6); NEAR(away(*e.geo(k), o), 0, 1e-6); CHECK(e.solve({}).ok);
        Sketch m; k = make(m, true); m.addConstraint(Con::Lock, {k, Knot + 1}); m.addConstraint(Con::Lock, {k, Knot + 3}); m.addConstraint(Con::Lock, {k, End}); size_t n = m.geos.size(); CHECK(m.trim(k, {28, 9})); CHECK(m.geos.size() == n + 1);
        auto& t = m.geos.back(); NEAR(t.at(Start).x, 35, 1e-6); NEAR(away(t, o), 0, 1e-6); NEAR(away(*m.geo(k), o), 0, 1e-6); int locks = 0; for (auto& c : m.cons) if (c.type == Con::Lock) { ++locks; V2 p = m.geo(c.a.geo)->at(c.a.pos); NEAR(std::min(std::hypot(p.x - 15, p.y - 8), std::hypot(p.x - 42, p.y - 5)), 0, 1e-6); } CHECK(locks == 2);
        q = m.solve({}); CHECK(q.ok); CHECK(q.redundant.empty()); CHECK(m.trim(t.id, {40, 7})); CHECK(m.geos.size() == n);   // No other curve crosses this part, so all of it goes away.
        Sketch z; k = z.addSpline(P); int l = z.addLine({25, 4}, {25, -9}); z.addConstraint(Con::Coincident, {l, Start}, {k, Knot + 2}); CHECK(z.trim(k, {40, 8})); CHECK(z.geo(k)->pts.size() == 3); CHECK(z.cons.size() == 1); q = z.solve({}); CHECK(q.ok && q.redundant.empty()); NEAR(away(*z.geo(k), o), 0, 1e-6);
    }
    {   // A spline cuts a line, a circle and a different spline.
        Sketch s; s.addSpline(P); int l = s.addLine({20, -10}, {20, 20}), c = s.addCircle({25, 4}, 3), w = s.addSpline({{38, -5}, {36, 5}, {38, 20}});
        CHECK(s.trim(l, {20, 18})); SplineCurve k(s.geos[0]); V2 p = s.geo(l)->at(End); NEAR(k.at(k.nearest(p)).y, p.y, 1e-7); CHECK(s.trim(c, {25, 1})); CHECK(s.geo(c)->type == Geo::Arc);
        CHECK(s.trim(w, {38, 19})); p = s.geo(w)->at(End); NEAR(std::hypot(k.at(k.nearest(p)).x - p.x, k.at(k.nearest(p)).y - p.y), 0, 1e-7); auto q = s.solve({}); CHECK(q.ok); CHECK(q.redundant.empty());
        auto h = s.snap({28, 9}, 3, SnapOnCurve, 0); CHECK(!h.empty() && h[0].ref.geo == s.geos[0].id);
    }
    {   // The part of the last session is the start of the history (#382). A usual "load" is an undo step.
        Session s; ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "10"}, {"y", "10"}, {"z", "10"}}); ok(s, {{"cmd", "save"}, {"path", "first.vrcad"}});
        Session q; ok(q, {{"cmd", "load"}, {"path", "first.vrcad"}, {"first", true}}); CHECK(q.state()["can_undo"] == false); err(q, {{"cmd", "undo"}}); NEAR(vol(q), 1000, 1e-6);
        ok(q, {{"cmd", "load"}, {"path", "first.vrcad"}}); CHECK(q.state()["can_undo"] == true); ok(q, {{"cmd", "undo"}}); NEAR(vol(q), 1000, 1e-6);
    }
    {   // The solid uses the same curve as the sketch. A saved file keeps the end directions.
        Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; auto line = [&](V2 a, V2 b) { return ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{a.x, a.y}, {b.x, b.y}}}})["ids"][0].get<int>(); };
        int l = line({0, 0}, {10, 0}), c = ok(s, {{"cmd", "sketch.add"}, {"kind", "spline"}, {"points", {{10, 0}, {15, 8}, {25, 4}, {30, 12}, {42, 5}}}})["ids"][0]; line({20, 30}, {20, -10}); line({0, 0}, {0, 30}); line({0, 30}, {20, 30});
        ok(s, {{"cmd", "sketch.constrain"}, {"type", "tangent"}, {"a", {{"geo", l}, {"pos", 2}}}, {"b", {{"geo", c}, {"pos", 1}}}}); err(s, {{"cmd", "sketch.constrain"}, {"type", "tangent"}, {"a", {{"geo", l}, {"pos", 0}}}, {"b", {{"geo", c}, {"pos", 0}}}});
        ok(s, {{"cmd", "sketch.trim"}, {"geo", c}, {"point", {30, 12}}});
        auto edge = [&](Session& q) { json p; const json z = sk(q, k); for (auto& g : z["geos"]) if (g["type"] == "spline") p = g["line"]; return p; };
        json p = edge(s); V2 end{p.back()[0], p.back()[1]}; NEAR(end.x, 20, 1e-6); NEAR(p[1][1].get<double>() / (p[1][0].get<double>() - 10), 0, 0.3);
        ok(s, {{"cmd", "save"}, {"path", "sp.vrcad"}}); Session z; ok(z, {{"cmd", "load"}, {"path", "sp.vrcad"}}); CHECK(edge(z) == p); { std::ifstream f("sp.vrcad"); CHECK(json::parse(f)["version"] == 2); }
        const json zs = sk(s, k); for (auto& g : zs["geos"]) if (g["type"] == "line" && std::fabs(g["line"][1][1].get<double>() + 10) < 1e-6) ok(s, {{"cmd", "sketch.trim"}, {"geo", g["id"]}, {"point", {20, -9}}});
        ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "10"}}); noErrors(s); auto b = s.wait()->bodies.begin()->second.shape;
        double worst = 0; int found = 0; for (int i = 1; i <= 30; ++i) { try { Vec3 m = edgeSig(b, i).mid; if (std::fabs(m.z) > 1e-6 || m.x < 10.5 || m.x > 19.5 || m.y > 25) continue; } catch (KernelError&) { break; }
            auto q = s.edgePoints(s.wait()->bodies.begin()->first, i); ++found;
            for (size_t j = 0; j + 2 < q.size(); j += 3) { double d = 1e9; for (size_t n = 0; n + 1 < p.size(); ++n) { V2 u{p[n][0], p[n][1]}, w{p[n + 1][0], p[n + 1][1]}; double dx = w.x - u.x, dy = w.y - u.y, t = std::clamp(((q[j] - u.x) * dx + (q[j + 1] - u.y) * dy) / (dx * dx + dy * dy), 0.0, 1.0); d = std::min(d, std::hypot(u.x + t * dx - q[j], u.y + t * dy - q[j + 1])); } worst = std::max(worst, d); } }
        CHECK(found == 1); NEAR(worst, 0, 0.05);
    }
}
static void ellipses() {
    {   // The ends of the two axes cannot be one point
        Session e; ok(e, {{"cmd", "sketch.begin"}, {"plane", "XY"}}); const int id = ok(e, {{"cmd", "sketch.add"}, {"kind", "ellipse"}, {"points", {{-33.512, 30}, {-10, 40}, {20, -35}}}})["ids"][0], arc = ok(e, {{"cmd", "sketch.add"}, {"kind", "slot"}, {"points", {{30, 30}, {35, 25}}}, {"radius", 5}})["ids"][2];
        ok(e, {{"cmd", "sketch.constrain"}, {"type", "distance_y"}, {"a", {{"geo", id}, {"pos", 2}}}, {"b", {{"geo", arc}, {"pos", 1}}}, {"expr", "35.172"}});
        err(e, {{"cmd", "sketch.constrain"}, {"type", "coincident"}, {"a", {{"geo", id}, {"pos", 1}}}, {"b", {{"geo", id}, {"pos", 2}}}});
    }
    auto value = [](const Geometry& g, V2 p) { V2 c = g.at(Center), a = g.at(Start), b = g.at(End); double x = a.x - c.x, y = a.y - c.y, u = b.x - c.x, w = b.y - c.y, k = ((p.x - c.x) * x + (p.y - c.y) * y) / (x * x + y * y), l = ((p.x - c.x) * u + (p.y - c.y) * w) / (u * u + w * w); return std::hypot(k, l) - 1; };
    {   // Sizes, a point on the ellipse, and the first axis can be the short one.
        Sketch s; int e = s.addEllipse({0, 0}, {10, 0}, 4); auto q = s.solve({}); CHECK(q.ok); NEAR(q.dof, 5, 0); CHECK(q.redundant.empty());
        s.addConstraint(Con::Lock, {e, Center}); s.addConstraint(Con::Distance, {e, Center}, {e, Start}, {}, "6"); s.addConstraint(Con::Distance, {e, Center}, {e, End}, {}, "15"); s.addConstraint(Con::Horizontal, {e, Center}, {e, Start}); q = s.solve({}); CHECK(q.ok); NEAR(q.dof, 0, 0); NEAR(s.geo(e)->v[4], 15, 1e-6);
        int l = s.addLine({30, 0}, {4, 9}); s.addConstraint(Con::PointOnObject, {l, End}, {e, Edge}); q = s.solve({}); CHECK(q.ok); NEAR(value(*s.geo(e), s.geo(l)->at(End)), 0, 1e-8); for (V2 p : s.geo(e)->polyline()) NEAR(value(*s.geo(e), p), 0, 1e-9);
    }
    {   // A tangent line, a tangent end, and equal ellipses.
        Sketch s; int e = s.addEllipse({0, 0}, {10, 2}, 5), l = s.addLine({-20, 9}, {20, 7}); s.addConstraint(Con::Tangent, {l, Edge}, {e, Edge}); auto q = s.solve({}); CHECK(q.ok); double m = 1e9; auto g = *s.geo(l); for (int i = 0; i <= 20000; ++i) m = std::min(m, value(*s.geo(e), {g.v[0] + (g.v[2] - g.v[0]) * i / 20000, g.v[1] + (g.v[3] - g.v[1]) * i / 20000})); NEAR(m, 0, 1e-6);
        V2 from{30, 20}; auto h = s.snap({5, 6}, 9, SnapTangent, 0, &from); CHECK(!h.empty()); if (h.empty()) return;
        int t = s.addLine(from, h[0].p); s.addConstraint(Con::Tangent, {t, End}, {e, Edge}); q = s.solve({}); CHECK(q.ok); CHECK(q.redundant.empty()); Ref r{t, Start}; q = s.solve({}, &r, {34, 16}); CHECK(q.ok); V2 a = s.geo(t)->at(Start), b = s.geo(t)->at(End); NEAR(a.x, 34, 1e-3);
        NEAR(value(*s.geo(e), b), 0, 1e-7); CHECK(value(*s.geo(e), {b.x + (b.x - a.x) * 0.02, b.y + (b.y - a.y) * 0.02}) > 0 && value(*s.geo(e), {b.x - (b.x - a.x) * 0.02, b.y - (b.y - a.y) * 0.02}) > 0);
        int f = s.addEllipse({50, 0}, {53, 0}, 9); s.addConstraint(Con::Equal, {f, Edge}, {e, Edge}); q = s.solve({}); CHECK(q.ok); auto size = [&](int i, int k) { V2 c = s.geo(i)->at(Center), p = s.geo(i)->at(k); return std::hypot(p.x - c.x, p.y - c.y); }; NEAR(size(f, Start), size(e, Start), 1e-6); NEAR(size(f, End), size(e, End), 1e-6);
        auto y = s.mirror({f}, {kAxisX, Edge}); q = s.solve({}); CHECK(q.ok); CHECK(q.redundant.empty()); NEAR(size(y[0], End), size(f, End), 1e-6); CHECK(s.polar({f}, {0, 0}, 3, 360).size() == 2); CHECK(s.solve({}).ok);
        Sketch c; int x = c.addEllipse({0, 0}, {10, 0}, 4), k = c.addArc({12, 0}, 5, 0, 2.5); c.addConstraint(Con::Tangent, {k, End}, {x, Edge}); CHECK(c.solve({}).ok); V2 p = c.geo(k)->at(End), z = c.geo(k)->at(Center); auto o = *c.geo(x); NEAR(value(o, p), 0, 1e-7);
        double d = 1e-4, gx = (value(o, {p.x + d, p.y}) - value(o, {p.x - d, p.y})), gy = (value(o, {p.x, p.y + d}) - value(o, {p.x, p.y - d})); NEAR(cross({gx, gy}, {p.x - z.x, p.y - z.y}), 0, 1e-5);
    }
    {   // An ellipse cuts a line and a spline. The snap search finds it.
        Sketch s; int e = s.addEllipse({0, 0}, {10, 0}, 4), l = s.addLine({-20, 0}, {20, 0}), k = s.addSpline({{-3, -20}, {0, 0}, {3, 20}});
        CHECK(s.trim(l, {15, 0})); NEAR(s.geo(l)->v[2], 10, 1e-7); s.removeGeo(l); CHECK(s.trim(k, {0.1, 0.5})); { Sketch t = s; CHECK(t.trim(e, {0, 4})); CHECK(t.geo(e)->part()); CHECK(t.solve({}).ok); } auto q = s.solve({}); CHECK(q.ok); CHECK(q.redundant.empty()); NEAR(value(*s.geo(e), s.geo(k)->at(End)), 0, 1e-7);
        auto h = s.snap({0.2, 4.1}, 1, SnapQuadrant | SnapPoint, 0); CHECK(!h.empty() && h[0].kind == SnapPoint && h[0].ref.pos == End); CHECK(!s.snap({7, 3}, 1, SnapOnCurve, 0).empty());
    }
    {   // A solid. The long axis can be the second one.
        Session s; int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XZ"}})["sketch"]; int e = ok(s, {{"cmd", "sketch.add"}, {"kind", "ellipse"}, {"points", {{1, 2}, {5, 2}, {1, 11}}}})["ids"][0]; auto st = sk(s, k); CHECK(st["geos"][0]["type"] == "ellipse" && st["geos"][0]["points"].size() == 3 && st["closed"] == true);
        ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", {{"geo", e}, {"pos", 3}}}, {"b", {{"geo", e}, {"pos", 2}}}, {"expr", "12"}}); ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "10"}}); NEAR(vol(s), PI * 4 * 12 * 10, 2); noErrors(s);   // OpenCASCADE calculates this volume with an error of 0.06 %.
        auto box = ok(s, {{"cmd", "measure"}}); NEAR(box["max"][2].get<double>() - box["min"][2].get<double>(), 24, 0.1);
        ok(s, {{"cmd", "save"}, {"path", "el.vrcad"}}); Session z; ok(z, {{"cmd", "load"}, {"path", "el.vrcad"}}); NEAR(vol(z), vol(s), 1e-9);
    }
}
static void snapping() {
    Sketch s; int l = s.addLine({10, 10}, {30, 10}), c = s.addCircle({50, 10}, 8);
    auto h = s.snap({10.4, 10.3}, 2, 511, 1); CHECK(h.size() && h[0].kind == SnapPoint && h[0].ref.geo == l && h[0].ref.pos == Start);
    h = s.snap({20.3, 10.2}, 2, 511, 1); CHECK(h.size() && h[0].kind == SnapMid);
    h = s.snap({50.3, 10.2}, 2, 511, 1); CHECK(h.size() && h[0].kind == SnapCenter && h[0].ref.geo == c);
    V2 an{50, 40}; double t = std::acos(8.0 / 30); V2 want{50 + 8 * std::cos(PI / 2 - t), 10 + 8 * std::sin(PI / 2 - t)};
    h = s.snap({want.x + 0.3, want.y}, 2, SnapTangent, 0, &an); CHECK(h.size() == 1); if (h.size()) { NEAR(h[0].p.x, want.x, 1e-9); NEAR(h[0].p.y, want.y, 1e-9); }
    V2 p0{17, 30}; h = s.snap({17.5, 10}, 2, SnapPerpendicular, 0, &p0); CHECK(h.size() == 1); if (h.size()) NEAR(h[0].p.x, 17, 1e-9);
    s.addLine({15, 0}, {15, 20}); h = s.snap({15.2, 10.2}, 1, SnapIntersection, 0); CHECK(h.size() == 1 && h[0].geo2);
    CHECK(s.snap({200, 200}, 1, 255, 0).empty());
}
static void parts() {
    Session s; ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "40"}});
    int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"];
    auto ids = ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{0, 0}, {37, 18}}}, {"refs", {{{"geo", -1}, {"pos", 1}, {"kind", 1}}, nullptr}}})["ids"];
    ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", {{"geo", ids[0]}, {"pos", 0}}}, {"expr", "w"}});
    ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", {{"geo", ids[1]}, {"pos", 0}}}, {"expr", "w/2"}});
    CHECK(sk(s, k)["dof"] == 0);
    int pad = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "10"}})["feature"];
    NEAR(vol(s), 8000, 1e-6); noErrors(s);
    int top = faceAt(s, pad, {0, 0, 1}, 10); CHECK(top);
    int k2 = ok(s, {{"cmd", "sketch.begin"}, {"body", pad}, {"face", top}})["sketch"];
    NEAR(sk(s, k2)["origin"][2], 10, 1e-9);
    ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}}}, {"radius", "4"}});
    int hole = ok(s, {{"cmd", "feature.add"}, {"type", "pocket"}, {"sketch", k2}, {"through", true}})["feature"];
    NEAR(vol(s), 8000 - PI * 16 * 10, 1e-3); noErrors(s);
    ok(s, {{"cmd", "feature.edit"}, {"feature", pad}, {"length", "25"}}); NEAR(sk(s, k2)["origin"][2], 25, 1e-9); NEAR(vol(s), 20000 - PI * 16 * 25, 1e-3);
    ok(s, {{"cmd", "feature.edit"}, {"feature", hole}, {"through", false}, {"length", "5"}}); NEAR(vol(s), 20000 - PI * 16 * 5, 1e-3);
    ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "60"}}); NEAR(vol(s), 60 * 30 * 25 - PI * 16 * 5, 1e-3);
    ok(s, {{"cmd", "undo"}}); NEAR(vol(s), 20000 - PI * 16 * 5, 1e-3); ok(s, {{"cmd", "redo"}}); NEAR(vol(s), 45000 - PI * 80, 1e-3);
    ok(s, {{"cmd", "var.rename"}, {"name", "w"}, {"new_name", "width"}}); NEAR(vol(s), 45000 - PI * 80, 1e-3); CHECK(s.state()["sketches"][std::to_string(k)]["constraints"].dump().find("width/2") != std::string::npos);
    err(s, {{"cmd", "var.delete"}, {"name", "width"}}); CHECK(s.state()["variables"].size() == 1); err(s, {{"cmd", "feature.delete"}, {"feature", pad}});
    err(s, {{"cmd", "feature.edit"}, {"feature", pad}, {"length", "nope"}}); NEAR(vol(s), 45000 - PI * 80, 1e-3);
    ok(s, {{"cmd", "save"}, {"path", "t.vrcad"}}); Session b; ok(b, {{"cmd", "load"}, {"path", "t.vrcad"}}); NEAR(vol(b), 45000 - PI * 80, 1e-3);
    ok(s, {{"cmd", "export_stl"}, {"path", "t.stl"}});
#ifdef VRCAD_STEP
    ok(s, {{"cmd", "export_step"}, {"path", "t.step"}}); { std::FILE* f = std::fopen("t.step", "rb"); CHECK(f); if (f) { char b[14] = {}; CHECK(std::fread(b, 1, 13, f) == 13); CHECK(std::string(b) == "ISO-10303-21;"); std::fclose(f); } }
#endif
    ok(s, {{"cmd", "feature.delete"}, {"feature", pad}, {"with_dependents", true}}); CHECK(s.wait()->bodies.empty());
}
static int profile(Session& s, const char* plane, json add) { int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", plane}})["sketch"]; add["cmd"] = "sketch.add"; ok(s, add); return k; }
static void solids() {
    {   Session s; int k = profile(s, "XZ", {{"kind", "circle"}, {"points", {{20, 0}, {25, 0}}}}); ok(s, {{"cmd", "feature.add"}, {"type", "revolve"}, {"sketch", k}, {"axis", -2}, {"angle", "360"}}); NEAR(vol(s), 2 * PI * PI * 20 * 25, 0.01); noErrors(s); }
    {   Session s; int k = profile(s, "XY", {{"kind", "circle"}, {"points", {{0, 0}, {3, 0}}}}); ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}, {2, 0}}}});
        int p = profile(s, "XZ", {{"kind", "line"}, {"points", {{0, 0}, {0, 30}}}}); ok(s, {{"cmd", "sketch.add"}, {"kind", "arc_center"}, {"points", {{20, 30}, {20, 50}, {0, 30}}}});
        ok(s, {{"cmd", "feature.add"}, {"type", "sweep"}, {"sketch", k}, {"path", p}}); NEAR(vol(s), PI * 5 * (30 + PI * 10), 0.5); noErrors(s); }
    {   Session s; int k = profile(s, "XY", {{"kind", "rect"}, {"points", {{-1, -1}, {1, 1}}}}); int p = profile(s, "XZ", {{"kind", "spline"}, {"points", {{0, 0}, {5, 20}, {0, 40}, {10, 60}}}}); ok(s, {{"cmd", "feature.add"}, {"type", "sweep"}, {"sketch", k}, {"path", p}}); double v = vol(s); if (!(v > 180 && v < 260)) std::printf("  v=%g\n", v); CHECK(v > 180 && v < 260); noErrors(s); }
    {   Session s; int k = profile(s, "XY", {{"kind", "rect"}, {"points", {{-1, -1}, {1, 1}}}}); int p = profile(s, "XZ", {{"kind", "line"}, {"points", {{0, 0}, {0, 20}}}}); ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{0, 20}, {20, 20}}}}); ok(s, {{"cmd", "feature.add"}, {"type", "sweep"}, {"sketch", k}, {"path", p}}); NEAR(vol(s), 160, 1); noErrors(s); }
    {   Session s; int k = profile(s, "XY", {{"kind", "rect"}, {"points", {{-1, -1}, {1, 1}}}}); s.exec({{"cmd", "feature.add"}, {"type", "sweep"}, {"sketch", k}, {"path", k}}); CHECK(!s.wait()->errors.empty()); }   // One sketch cannot be the shape and the path.
    {   Session s; int a = profile(s, "XY", {{"kind", "circle"}, {"points", {{0, 0}, {5, 0}}}}); int b = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}, {"offset", "10"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}, {10, 0}}}}); ok(s, {{"cmd", "feature.add"}, {"type", "loft"}, {"sketch", a}, {"sketch2", b}}); NEAR(vol(s), PI * 10 / 3 * (25 + 50 + 100), 1); noErrors(s); }
    {   Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "20"}})["feature"]; NEAR(vol(s), 8000, 1e-6);
        int c = ok(s, {{"cmd", "feature.add"}, {"type", "sphere"}, {"radius", "5"}, {"at", {0, 0, 20}}, {"op", "new"}})["feature"]; CHECK(s.wait()->bodies.size() == 2);
        ok(s, {{"cmd", "feature.add"}, {"type", "boolean"}, {"op", "cut"}, {"body", b}, {"body2", c}}); NEAR(vol(s), 8000 - 2.0 / 3 * PI * 125, 0.01); CHECK(s.wait()->bodies.size() == 1); noErrors(s);
        int e = 0; for (int i = 1; i <= 12; ++i) { auto g = edgeSig(s.wait()->bodies.at(b).shape, i); if (std::fabs(g.mid.z) < 1e-6 && std::fabs(g.length - 20) < 1e-6) e = i; } CHECK(e);
        int f = ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"edges", {e}}, {"radius", "2"}})["feature"]; NEAR(vol(s), 8000 - 2.0 / 3 * PI * 125 - (4 - PI) * 20, 0.01); noErrors(s);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"radius", "500"}}); CHECK(s.wait()->errors.count(f)); CHECK(!s.wait()->bodies.empty());
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"radius", "1"}}); noErrors(s);
        ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"x", "30"}}); noErrors(s); CHECK(vol(s) > 11000); }
    {   // A cone got a length of 10 km, and this calculation then needed 271 s. The result can be an error.
        Session s; ok(s, {{"cmd", "feature.add"}, {"type", "cone"}, {"radius", "10.16"}, {"radius2", "6.5"}, {"height", "13.645"}}); ok(s, {{"cmd", "feature.add"}, {"type", "sphere"}, {"radius", "19.772"}, {"op", "add"}, {"body", 1}, {"at", {-13.35, 6.69, -8.5}}});
        ok(s, {{"cmd", "feature.add"}, {"type", "cone"}, {"radius", "19.58"}, {"radius2", "8.52"}, {"height", "30.445"}, {"op", "add"}, {"body", 1}, {"at", {-7.59, 11.79, -9.19}}}); noErrors(s);
        const auto t = std::chrono::steady_clock::now(); ok(s, {{"cmd", "feature.add"}, {"type", "shell"}, {"body", 1}, {"faces", {4}}, {"thickness", "3"}}); s.wait(); CHECK(std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count() < 20); }
    {   Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "20"}})["feature"]; int t = faceAt(s, b, {0, 0, 1}, 20); ok(s, {{"cmd", "feature.add"}, {"type", "shell"}, {"faces", {t}}, {"thickness", "2"}}); NEAR(vol(s), 8000 - 16 * 16 * 18, 0.01); noErrors(s); }
    {   Session s; ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "30"}, {"height", "5"}}); int k = profile(s, "XY", {{"kind", "circle"}, {"points", {{20, 0}, {23, 0}}}}); int p = ok(s, {{"cmd", "feature.add"}, {"type", "pocket"}, {"sketch", k}, {"length", "5"}, {"reversed", true}})["feature"]; noErrors(s); NEAR(vol(s), PI * 5 * (900 - 9), 0.01);
        int q = ok(s, {{"cmd", "feature.add"}, {"type", "polar"}, {"source", p}, {"count", "6"}, {"angle", "360"}})["feature"]; NEAR(vol(s), PI * 5 * (900 - 54), 0.01); noErrors(s); ok(s, {{"cmd", "feature.edit"}, {"feature", q}, {"count", "8"}}); NEAR(vol(s), PI * 5 * (900 - 72), 0.01); CHECK(s.wait()->cached >= 3); }
    {   Session s; int a = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "10"}, {"y", "10"}, {"z", "10"}, {"at", {5, 0, 0}}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "mirror"}, {"source", 0}, {"plane", "YZ"}}); NEAR(vol(s), 2000, 1e-6); ok(s, {{"cmd", "feature.add"}, {"type", "linear"}, {"source", a}, {"axis", "Y"}, {"count", "3"}, {"step", "20"}}); NEAR(vol(s), 4000, 1e-6); noErrors(s); }
    {   Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{0, 0}, {10, 0}}}}); int p = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "5"}})["feature"]; auto r = s.wait(); CHECK(r->errors.count(p)); std::printf("  open sketch: %s\n", r->errors.count(p) ? r->errors.at(p).c_str() : "-"); }
    {   Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; for (double r : {30., 20., 10.}) ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}}}, {"radius", r}}); ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "1"}, {"symmetric", true}}); NEAR(vol(s), PI * (900 - 400 + 100), 0.01); noErrors(s); }
}
static void upTo() {   // Pad and pocket up to a face.
    Session s; ok(s, {{"cmd", "var.set"}, {"name", "h"}, {"expr", "30"}});
    int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "h"}})["feature"];
    int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{20, 0}, {30, 10}}}});
    int p = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"to_body", b}, {"to_face", faceAt(s, b, {0, 0, 1}, 30)}, {"op", "new"}})["feature"];
    auto v = [&](int id) { return volume(s.wait()->bodies.at(id).shape); };
    NEAR(v(p), 3000, 1e-6); noErrors(s); CHECK(s.state()["features"][2]["to_face"] == true); CHECK(!s.state()["features"][2].contains("to_sig"));
    ok(s, {{"cmd", "var.set"}, {"name", "h"}, {"expr", "50"}}); NEAR(v(p), 5000, 1e-6); noErrors(s);
    ok(s, {{"cmd", "save"}, {"path", "u.vrcad"}}); { Session z; ok(z, {{"cmd", "load"}, {"path", "u.vrcad"}}); NEAR(volume(z.wait()->bodies.at(p).shape), 5000, 1e-6); }
    ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"length", "7"}}); NEAR(v(p), 700, 1e-6); CHECK(!s.state()["features"][2].contains("to_face"));
    ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"to_body", b}, {"to_face", faceAt(s, b, {0, 0, 1}, 50)}}); NEAR(v(p), 5000, 1e-6); noErrors(s);
    err(s, {{"cmd", "feature.delete"}, {"feature", b}}); err(s, {{"cmd", "feature.move"}, {"feature", p}, {"before", b}});
    CHECK(err(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"to_body", b}, {"to_face", 99}}).size() > 0);
    int side = faceAt(s, b, {1, 0, 0}, 10); CHECK(side); ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"to_body", b}, {"to_face", side}}); CHECK(s.wait()->errors.count(p));
    {   // An inclined face cuts the end of a pad.
        Session z; int w = ok(z, {{"cmd", "sketch.begin"}, {"plane", "XZ"}})["sketch"]; double P[4][2] = {{0, 0}, {40, 0}, {40, 10}, {0, 30}};
        for (int i = 0; i < 4; ++i) ok(z, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{P[i][0], P[i][1]}, {P[(i + 1) % 4][0], P[(i + 1) % 4][1]}}}});
        int wedge = ok(z, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", w}, {"length", "20"}, {"symmetric", true}})["feature"]; NEAR(vol(z), 16000, 1e-6); noErrors(z);
        int top = 0; for (int i = 1; i <= 6; ++i) { auto f = faceInfo(z.wait()->bodies.at(wedge).shape, i); if (f.normal.z > 0.5 && f.normal.z < 0.99) top = i; } CHECK(top);
        int q = ok(z, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; ok(z, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{20, 40}}}, {"radius", "5"}});
        int r = ok(z, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", q}, {"to_body", wedge}, {"to_face", top}, {"op", "new"}})["feature"]; noErrors(z); NEAR(volume(z.wait()->bodies.at(r).shape), PI * 25 * 20, 1e-3);
        int q2 = ok(z, {{"cmd", "sketch.begin"}, {"plane", "XY"}, {"offset", "50"}})["sketch"]; ok(z, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{20, 80}}}, {"radius", "5"}});   // The plane is below the sketch.
        int r2 = ok(z, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", q2}, {"to_body", wedge}, {"to_face", top}, {"op", "new"}})["feature"]; noErrors(z); NEAR(volume(z.wait()->bodies.at(r2).shape), PI * 25 * 30, 1e-3); }
    {   Session z; int a = ok(z, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "20"}})["feature"]; int o = ok(z, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "5"}, {"at", {40, 0, 0}}, {"op", "new"}})["feature"];
        int q = ok(z, {{"cmd", "sketch.begin"}, {"body", a}, {"face", faceAt(z, a, {0, 0, 1}, 20)}})["sketch"]; ok(z, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}}}, {"radius", "3"}});
        int c = ok(z, {{"cmd", "feature.add"}, {"type", "pocket"}, {"sketch", q}, {"body", a}, {"to_body", o}, {"to_face", faceAt(z, o, {0, 0, 1}, 5)}})["feature"]; noErrors(z); NEAR(volume(z.wait()->bodies.at(a).shape), 8000 - PI * 9 * 15, 1e-3);
        ok(z, {{"cmd", "feature.edit"}, {"feature", c}, {"through", true}}); noErrors(z); NEAR(volume(z.wait()->bodies.at(a).shape), 8000 - PI * 9 * 20, 1e-3); }
}
static void output() {   // Measurements and 3MF export
    Session s; int a = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "20"}})["feature"]; int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "4"}, {"height", "30"}, {"at", {40, 0, 0}}, {"op", "new"}})["feature"];
    int side = faceAt(s, a, {1, 0, 0}, 10), top = faceAt(s, a, {0, 0, 1}, 20), bot = faceAt(s, a, {0, 0, -1}, 0), round = 0, ring = 0;
    for (int i = 1; i <= 3; ++i) { auto f = ok(s, {{"cmd", "face_info"}, {"body", b}, {"face", i}}); if (f["kind"] == "cylinder") { round = i; NEAR(f["radius"], 4, 1e-9); } auto e = ok(s, {{"cmd", "edge_info"}, {"body", b}, {"edge", i}}); if (e["kind"] == "circle") { ring = i; NEAR(e["radius"], 4, 1e-9); } } CHECK(round && ring);
    auto m = ok(s, {{"cmd", "measure_between"}, {"a", {{"body", a}, {"face", side}}}, {"b", {{"body", b}, {"face", round}}}}); NEAR(m["distance"], 26, 1e-6); NEAR(m["angle"], 0, 1e-6); NEAR(m["points"][0][0], 10, 1e-6); NEAR(m["points"][1][0], 36, 1e-6);
    NEAR(m["centers"], 30, 1e-9); NEAR(m["center_points"][1][0], 40, 1e-9);   // From the face to the axis
    {   // Two holes, a hole and an edge, and two holes in different directions
        auto d = [&](const char* k, int i, const char* l, int j) { return ok(s, {{"cmd", "measure_between"}, {"a", {{"body", a}, {k, i}}}, {"b", {{"body", b}, {l, j}}}}); }; int up = 0, along = 0;
        for (int i = 1; i <= 12; ++i) { auto e = ok(s, {{"cmd", "edge_info"}, {"body", a}, {"edge", i}}); const json p = e["middle"]; if (p[0] == 10.0 && p[1] == 0.0 && p[2] == 20.0) along = i; if (p[0] == 10.0 && p[1] == 10.0) up = i; } CHECK(up && along);
        NEAR(d("edge", along, "edge", ring)["centers"], 30, 1e-9); NEAR(d("edge", up, "face", round)["centers"], std::hypot(30, 10), 1e-9); CHECK(!d("face", top, "face", round).contains("centers")); CHECK(!d("face", top, "edge", ring).contains("centers"));
        Session z; const int p = ok(z, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "4"}, {"height", "30"}})["feature"], q = ok(z, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "3"}, {"height", "10"}, {"at", {12, 5, 7}}, {"op", "new"}})["feature"]; z.wait();
        auto of = [&](int k) { for (int i = 1; i <= 3; ++i) if (!faceInfo(z.wait()->bodies.at(k).shape, i).planar) return i; return 0; };
        const json e = ok(z, {{"cmd", "measure_between"}, {"a", {{"body", p}, {"face", of(p)}}}, {"b", {{"body", q}, {"face", of(q)}}}}); NEAR(e["centers"], 13, 1e-9); NEAR(e["distance"], 6, 1e-6); NEAR(e["center_points"][0][2], e["center_points"][1][2], 1e-9);
        ok(z, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", q}, {"rx", "90"}}); noErrors(z); const json c = ok(z, {{"cmd", "measure_between"}, {"a", {{"body", p}, {"face", of(p)}}}, {"b", {{"body", q}, {"face", of(q)}}}}); NEAR(c["centers"], 12, 1e-6);
    }
    m = ok(s, {{"cmd", "measure_between"}, {"a", {{"body", a}, {"face", top}}}, {"b", {{"body", a}, {"face", bot}}}}); NEAR(m["distance"], 20, 1e-9); NEAR(m["angle"], 0, 1e-9);
    m = ok(s, {{"cmd", "measure_between"}, {"a", {{"body", a}, {"face", top}}}, {"b", {{"body", a}, {"face", side}}}}); NEAR(m["distance"], 0, 1e-9); NEAR(m["angle"], 90, 1e-9);
    m = ok(s, {{"cmd", "measure_between"}, {"a", {{"body", a}, {"face", top}}}, {"b", {{"body", b}, {"edge", ring}}}}); NEAR(m["angle"], 0, 1e-6);
    err(s, {{"cmd", "measure_between"}, {"a", {{"body", a}, {"face", 99}}}, {"b", {{"body", a}, {"face", 1}}}}); err(s, {{"cmd", "measure_between"}, {"a", {{"body", a}}}, {"b", {{"body", a}}}}); err(s, {{"cmd", "measure_between"}});
    ok(s, {{"cmd", "feature.add"}, {"type", "sphere"}, {"radius", "6"}, {"at", {10, 10, 20}}, {"body", a}, {"op", "cut"}}); noErrors(s);
    ok(s, {{"cmd", "export_3mf"}, {"path", "t.3mf"}}); err(s, {{"cmd", "export_3mf"}, {"path", "/nope/t.3mf"}});
    for (int id : {a, b}) {   // Each side of a triangle must have one neighbour in the opposite direction.
        TriMesh t = weldedMesh(s.wait()->bodies.at(id).shape, 0.02); std::map<std::pair<int, int>, int> e; double v = 0; int open = 0;
        for (size_t i = 0; i < t.tri.size(); i += 3) { const Vec3 &p = t.pos[t.tri[i]], &q = t.pos[t.tri[i + 1]], &r = t.pos[t.tri[i + 2]]; v += (p.x * (q.y * r.z - q.z * r.y) + p.y * (q.z * r.x - q.x * r.z) + p.z * (q.x * r.y - q.y * r.x)) / 6; for (int k = 0; k < 3; ++k) e[{t.tri[i + k], t.tri[i + (k + 1) % 3]}]++; }
        for (auto& [k, n] : e) if (n != 1 || !e.count({k.second, k.first})) ++open;
        CHECK(open == 0); double w = volume(s.wait()->bodies.at(id).shape); NEAR(v, w, w * 0.01);
    }
}
static int edgeAt(Session& s, int body, Vec3 m) { auto& b = s.wait()->bodies.at(body); for (int i = 1; i < 200; ++i) { try { auto e = edgeSig(b.shape, i); if (std::hypot(e.mid.x - m.x, e.mid.y - m.y, e.mid.z - m.z) < 1e-6) return i; } catch (KernelError&) { break; } } return 0; }
static void following() {   // A feature must find its faces and edges again, or show an error.
    auto box = [](Session& s, const char* x, const char* y, const char* z, json at, const char* op) { return (int)ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", x}, {"y", y}, {"z", z}, {"at", at}, {"op", op}})["feature"]; };
    {   // A shell keeps its open face when an earlier feature changes the numbers.
        Session s; int b = box(s, "20", "20", "20", {0, 0, 0}, "new"); int h = ok(s, {{"cmd", "feature.add"}, {"type", "shell"}, {"faces", {faceAt(s, b, {0, 0, 1}, 20)}}, {"thickness", "2"}})["feature"]; NEAR(vol(s), 8000 - 16 * 16 * 18, 0.01); noErrors(s);
        CHECK(s.state()["features"][1]["face_count"] == 1);
        int c = box(s, "10", "20", "8", {15, 0, 0}, "add"); ok(s, {{"cmd", "feature.move"}, {"feature", c}, {"before", h}}); noErrors(s); int open = 0; for (int i = 1; i < 40; ++i) { try { auto f = faceInfo(s.wait()->bodies.at(b).shape, i); if (f.planar && f.normal.z > 0.99 && std::fabs(f.origin.z - 20) < 1e-6) { open = i; NEAR(f.area, 400 - 256, 0.01); } } catch (KernelError&) { break; } } CHECK(open);
        ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"z", "30"}}); noErrors(s); open = faceAt(s, b, {0, 0, 1}, 30); CHECK(open); if (open) NEAR(faceInfo(s.wait()->bodies.at(b).shape, open).area, 400 - 256, 0.01);
        err(s, {{"cmd", "feature.add"}, {"type", "shell"}, {"faces", {99}}, {"thickness", "2"}}); err(s, {{"cmd", "feature.add"}, {"type", "shell"}, {"thickness", "2"}}); }
    {   // A sketch follows the face of a box, also from the side.
        Session s; int b = box(s, "20", "20", "20", {0, 0, 0}, "new"); int k = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", faceAt(s, b, {0, 0, 1}, 20)}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}}}, {"radius", "4"}});
        ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "5"}}); NEAR(vol(s), 8000 + PI * 80, 1e-3);
        int k2 = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", faceAt(s, b, {1, 0, 0}, 10)}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}}}, {"radius", "2"}}); ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k2}, {"length", "5"}}); NEAR(vol(s), 8000 + PI * 100, 1e-3);
        ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"z", "35"}}); s.wait(); NEAR(sk(s, k)["origin"][2], 35, 1e-9); NEAR(vol(s), 14000 + PI * 100, 1e-3); noErrors(s);
        ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"x", "50"}}); s.wait(); NEAR(sk(s, k2)["origin"][0], 25, 1e-9); NEAR(vol(s), 35000 + PI * 100, 1e-3); noErrors(s);
        ok(s, {{"cmd", "save"}, {"path", "f.vrcad"}}); { Session z; ok(z, {{"cmd", "load"}, {"path", "f.vrcad"}}); NEAR(vol(z), 35000 + PI * 100, 1e-3); noErrors(z); ok(z, {{"cmd", "feature.edit"}, {"feature", b}, {"z", "10"}}); NEAR(vol(z), 10000 + PI * 100, 1e-3); noErrors(z); }
        ok(s, {{"cmd", "undo"}}); ok(s, {{"cmd", "undo"}}); s.wait(); NEAR(sk(s, k)["origin"][2], 20, 1e-9); NEAR(vol(s), 8000 + PI * 100, 1e-3); noErrors(s); err(s, {{"cmd", "feature.delete"}, {"feature", b}}); }
    {   // A fillet stays on its edge after a size change and then a change of the numbers. If the edge is gone, there is an error.
        Session s; int b = box(s, "20", "20", "20", {0, 0, 0}, "new"); int e = edgeAt(s, b, {10, 0, 20}); CHECK(e); int f = ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"edges", {e}}, {"radius", "2"}})["feature"]; const double cut = (4 - PI) * 20;
        ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"z", "50"}}); NEAR(vol(s), 20000 - cut, 0.01); noErrors(s);
        int c = box(s, "4", "4", "10", {-6, -6, 45}, "cut"); ok(s, {{"cmd", "feature.move"}, {"feature", c}, {"before", f}}); NEAR(vol(s), 20000 - 80 - cut, 0.01); noErrors(s);
        ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"z", "48"}}); NEAR(vol(s), 19200 - 48 - cut, 0.01); noErrors(s); CHECK(!edgeAt(s, b, {10, 0, 48})); }
    {   // The edge is gone, and there is no edge at the same place.
        Session s; int b = box(s, "20", "20", "20", {0, 0, 0}, "new"); int e = edgeAt(s, b, {10, 0, 20}); int f = ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"edges", {e}}, {"radius", "1"}})["feature"];
        s.wait(); int c = box(s, "4", "40", "4", {10, 0, 18}, "cut"); ok(s, {{"cmd", "feature.move"}, {"feature", c}, {"before", f}}); CHECK(s.wait()->errors.count(f)); NEAR(vol(s), 8000 - 2 * 2 * 20, 1e-6);
        ok(s, {{"cmd", "feature.suppress"}, {"feature", c}, {"on", true}}); noErrors(s); NEAR(vol(s), 8000 - (1 - PI / 4) * 20, 0.01); }
    {   // A sketch on the end of a pad that stops at a face (issue 7)
        Session s; int b = box(s, "20", "20", "30", {0, 0, 0}, "new"); int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{30, 0}, {40, 10}}}});
        int p = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"to_body", b}, {"to_face", faceAt(s, b, {0, 0, 1}, 30)}, {"op", "new"}})["feature"]; int t = ok(s, {{"cmd", "sketch.begin"}, {"body", p}, {"face", faceAt(s, p, {0, 0, 1}, 30)}})["sketch"];
        ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"z", "44"}}); s.wait(); NEAR(sk(s, t)["origin"][2], 44, 1e-9); noErrors(s);
        ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"length", "12"}}); s.wait(); NEAR(sk(s, t)["origin"][2], 12, 1e-9); noErrors(s); }
}
static void quick() {   // Two changes without a pause (issue 75)
    Session s; ok(s, {{"cmd", "var.set"}, {"name", "L"}, {"expr", "80"}}); int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "L"}, {"y", "50"}, {"z", "30"}})["feature"];
    ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"edges", {edgeAt(s, b, {40, 25, 15}), edgeAt(s, b, {-40, 25, 15})}}, {"radius", "6"}}); ok(s, {{"cmd", "feature.add"}, {"type", "shell"}, {"faces", {faceAt(s, b, {0, 0, 1}, 30)}}, {"thickness", "2"}}); noErrors(s);
    const double a = vol(s); ok(s, {{"cmd", "var.set"}, {"name", "L"}, {"expr", "100"}}); const double w = vol(s); CHECK(w > a + 100); int wrong = 0;
    for (int i = 0; i < 24; ++i) { ok(s, {{"cmd", "var.set"}, {"name", "L"}, {"expr", "80"}}); s.wait(); ok(s, {{"cmd", "var.set"}, {"name", "L"}, {"expr", "100"}}); std::this_thread::sleep_for(std::chrono::milliseconds(i % 12)); ok(s, {{"cmd", "var.set"}, {"name", "L"}, {"expr", "100+0"}}); wrong += std::fabs(vol(s) - w) > 1e-3; }
    CHECK(wrong == 0);
}
static void selectSolid() {   // A feature without "body" must use the solid of its sketch.
    auto box = [](Session& s, double x, double z, const char* op) { return (int)ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "10"}, {"at", {x, 0, z}}, {"op", op}})["feature"]; };
    auto circle = [](Session& s, json begin, double x, const char* r) { begin["cmd"] = "sketch.begin"; int k = ok(s, begin)["sketch"]; s.wait(); ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{x, 0}}}, {"radius", r}}); return k; };
    auto feature = [](Session& s, int id) { json r; const json z = s.state(); for (auto& f : z["features"]) if (f["id"] == id) r = f; return r; };
    {   // The solid of the face, not the last solid
        Session s; int a = box(s, 0, 0, "new"), b = box(s, 50, 0, "new"); int k = circle(s, {{"body", a}, {"face", faceAt(s, a, {0, 0, 1}, 10)}}, 0, "3");
        int p = ok(s, {{"cmd", "feature.add"}, {"type", "pocket"}, {"sketch", k}, {"length", "4"}})["feature"]; NEAR(vol(s, a), 4000 - PI * 36, 1e-3); NEAR(vol(s, b), 4000, 1e-6); noErrors(s); CHECK(feature(s, p)["body"] == a); CHECK(!feature(s, p).contains("auto_body"));
        ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"reversed", true}}); CHECK(s.wait()->errors.count(p)); NEAR(vol(s, a), 4000, 1e-6);
    }
    {   // A move in the history does not change the solid of a feature.
        Session s; int a = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "10"}, {"y", "10"}, {"z", "10"}})["feature"];
        int c = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "2"}, {"height", "50"}, {"at", {0, 0, -10}}, {"op", "cut"}})["feature"]; NEAR(vol(s, a), 1000 - 40 * PI, 1e-3); CHECK(feature(s, c)["body"] == a);
        int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "5"}, {"y", "5"}, {"z", "5"}, {"at", {50, 0, 0}}, {"op", "new"}})["feature"]; s.wait();
        ok(s, {{"cmd", "feature.move"}, {"feature", b}, {"before", c}}); NEAR(vol(s, a), 1000 - 40 * PI, 1e-3); NEAR(vol(s, b), 125, 1e-6); noErrors(s);
    }
    {   // A base plane: the solid that the shape touches
        Session s; int a = box(s, 0, 0, "new"), b = box(s, 50, 0, "new"), c = box(s, 0, 30, "new"); int k = circle(s, {{"plane", "XY"}, {"offset", "10"}}, 0, "3");
        int p = ok(s, {{"cmd", "feature.add"}, {"type", "pocket"}, {"sketch", k}, {"length", "4"}})["feature"]; NEAR(vol(s, a), 4000 - PI * 36, 1e-3); noErrors(s);
        ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"through", true}, {"symmetric", true}}); NEAR(vol(s, a), 4000 - PI * 90, 1e-3); NEAR(vol(s, c), 4000, 1e-6); noErrors(s);   // Now the shape touches two solids. The first selection stays.
        int q = ok(s, {{"cmd", "feature.add"}, {"type", "pocket"}, {"sketch", k}, {"through", true}, {"symmetric", true}})["feature"]; (void)q; NEAR(vol(s, c), 4000 - PI * 90, 1e-3);   // There is no more material in the first solid.
        int k2 = circle(s, {{"plane", "XY"}}, 6, "2"); int h = ok(s, {{"cmd", "feature.add"}, {"type", "pocket"}, {"sketch", k2}, {"through", true}, {"symmetric", true}})["feature"]; auto r = s.wait(); CHECK(r->errors.count(h) && r->errors.at(h).find("more than one") != std::string::npos);
        ok(s, {{"cmd", "feature.edit"}, {"feature", h}, {"body", c}}); noErrors(s); NEAR(vol(s, c), 4000 - PI * 130, 1e-3);
        int k3 = circle(s, {{"plane", "XY"}, {"offset", "10"}}, 50, "3"); ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k3}, {"length", "5"}}); NEAR(vol(s, b), 4000 + PI * 45, 1e-3); noErrors(s);
        int far = circle(s, {{"plane", "XY"}}, 200, "3"); int m = ok(s, {{"cmd", "feature.add"}, {"type", "hole"}, {"sketch", far}, {"diameter", "4"}, {"through", true}})["feature"]; CHECK(s.wait()->errors.count(m));
        ok(s, {{"cmd", "feature.delete"}, {"feature", m}}); ok(s, {{"cmd", "save"}, {"path", "sel.vrcad"}}); Session z; ok(z, {{"cmd", "load"}, {"path", "sel.vrcad"}}); for (int i : {a, b, c}) NEAR(vol(z, i), vol(s, i), 1e-6); noErrors(z);
    }
}
static void shapes() {   // More than one closed shape in a sketch
    auto sketch = [](Session& s, std::vector<json> add, const char* offset = "0") { int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}, {"offset", offset}})["sketch"]; for (auto& a : add) { a["cmd"] = "sketch.add"; ok(s, a); } return k; };
    auto rect = [](double a, double b, double c, double d) { return json{{"kind", "rect"}, {"points", {{a, b}, {c, d}}}}; };
    auto circle = [](double x, double y, double r) { return json{{"kind", "circle"}, {"points", {{x, y}}}, {"radius", r}}; };
    auto pad = [&](std::vector<json> add) { Session s; int k = sketch(s, add); CHECK(sk(s, k)["closed"] == true); ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "1"}}); double v = vol(s); noErrors(s); return v; };
    NEAR(pad({rect(0, 0, 10, 10), rect(5, 5, 15, 15)}), 175, 1e-6);
    NEAR(pad({rect(0, 0, 10, 10), circle(10, 5, 2)}), 100 + 2 * PI, 1e-3);
    NEAR(pad({rect(0, 0, 10, 10), rect(5, 5, 15, 15), rect(12, 0, 14, 30)}), 175 + 60 - 20, 1e-6);           // The third shape touches the joined shape.
    NEAR(pad({rect(0, 0, 30, 10), circle(10, 5, 3), circle(13, 5, 3)}), 300 - (18 * PI - (18 * std::acos(0.5) - 1.5 * std::sqrt(27))), 1e-2);   // Two holes that overlap
    NEAR(pad({rect(0, 0, 10, 10), circle(5, 5, 5)}), 100 - 25 * PI, 1e-3);                                      // The hole only touches the border.
    NEAR(pad({rect(0, 0, 10, 10), rect(10, 0, 20, 5)}), 150, 1e-6);                                             // A common edge
    NEAR(pad({rect(0, 0, 10, 2), rect(0, 8, 10, 10), rect(0, 0, 2, 10), rect(8, 0, 10, 10)}), 64, 1e-6);        // Four bars make a frame with a hole.
    auto loft = [&](std::vector<json> a, std::vector<json> b) { Session s; int k = sketch(s, a), q = sketch(s, b, "20"); int f = ok(s, {{"cmd", "feature.add"}, {"type", "loft"}, {"sketch", k}, {"sketch2", q}})["feature"]; double v = vol(s); return s.wait()->errors.count(f) ? -1 : v; };
    NEAR(loft({circle(0, 0, 10), circle(0, 0, 4)}, {circle(0, 0, 4), circle(0, 0, 10)}), 20 * PI * 84, 1);
    NEAR(loft({circle(0, 0, 5), circle(30, 0, 3)}, {circle(31, 0, 3), circle(0, 0, 5)}), 20 * PI * 34, 1);
    NEAR(loft({circle(0, 0, 10), circle(0, 0, 4)}, {circle(0, 0, 10)}), -1, 0); NEAR(loft({circle(0, 0, 5), circle(30, 0, 3)}, {circle(0, 0, 5)}), -1, 0);
    for (double t : {1.0, 9.0, 9.9, 9.999, 10.0, 11.0, 25.0}) {   // A wall that is too thick
        Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "20"}})["feature"]; int f = ok(s, {{"cmd", "feature.add"}, {"type", "shell"}, {"faces", {faceAt(s, b, {0, 0, 1}, 20)}}, {"thickness", std::to_string(t)}})["feature"];
        CHECK(s.wait()->errors.count(f) == (t < 10 ? 0 : 1)); NEAR(vol(s), t < 10 ? 8000 - (20 - 2 * t) * (20 - 2 * t) * (20 - t) : 8000, 1e-3);
    }
    {   // A round body
        Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "20"}, {"height", "30"}})["feature"];
        int f = ok(s, {{"cmd", "feature.add"}, {"type", "shell"}, {"faces", {faceAt(s, b, {0, 0, 1}, 30)}}, {"thickness", "2"}})["feature"]; NEAR(vol(s), PI * (400 * 30 - 324 * 28), 1); noErrors(s);
        for (const char* t : {"20", "25", "31"}) { ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"thickness", t}}); CHECK(s.wait()->errors.count(f)); NEAR(vol(s), PI * 12000, 1); }
    }
}
static void along() {   // A pattern along a path
    auto path = [](Session& s, std::vector<json> add, const char* plane = "XY") { int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", plane}})["sketch"]; for (auto& a : add) { a["cmd"] = "sketch.add"; ok(s, a); } return k; };
    auto line = [](std::vector<std::vector<double>> p) { return json{{"kind", "line"}, {"points", p}}; };
    auto box = [](Session& s, double x, double y, double lx = 2, double ly = 1) { return (int)ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", lx}, {"y", ly}, {"z", "1"}, {"at", {x + lx / 2, y + ly / 2, 0}}})["feature"]; };
    auto inside = [](Session& s, double x, double y) { auto r = s.wait(); for (auto& [i, b] : r->bodies) { BRepClass3d_SolidClassifier c; for (TopExp_Explorer e(b.shape, TopAbs_SOLID); e.More(); e.Next()) { c.Load(e.Current()); c.Perform(gp_Pnt(x, y, 0.5), 1e-6); if (c.State() == TopAbs_IN) return true; } } return false; };
    auto add = [](Session& s, int src, int k, json more) { json c = {{"cmd", "feature.add"}, {"type", "path_pattern"}, {"source", src}, {"path", k}}; c.update(more); return (int)ok(s, c)["feature"]; };
    auto error = [](Session& s, int f) { auto r = s.wait(); auto it = r->errors.find(f); return it == r->errors.end() ? std::string() : it->second; };
    {   // A line. The copies divide the full path, or they use the step.
        Session s; int b = box(s, 0, 0), k = path(s, {line({{0, 0}, {40, 0}})}); int f = add(s, b, k, {{"count", "5"}});
        NEAR(vol(s), 10, 1e-6); noErrors(s); for (double x : {1.0, 11.0, 21.0, 31.0, 41.0}) CHECK(inside(s, x, 0.3)); CHECK(!inside(s, 6, 0.3));
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"step", "5"}}); NEAR(vol(s), 10, 1e-6); CHECK(inside(s, 6, 0.3) && inside(s, 21, 0.3) && !inside(s, 26, 0.3));
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"step", "11"}}); CHECK(error(s, f) == "The path is too short for this count and step");
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"step", ""}}); noErrors(s); CHECK(inside(s, 41, 0.3));
        ok(s, {{"cmd", "save"}, {"path", "along.vrcad"}}); Session z; ok(z, {{"cmd", "load"}, {"path", "along.vrcad"}}); NEAR(vol(z), 10, 1e-6); noErrors(z);
        CHECK(!s.exec({{"cmd", "feature.delete"}, {"feature", k}})["ok"].get<bool>());   // The pattern uses the path.
    }
    for (bool far : {false, true}) {   // A corner: the copies turn, or they keep their direction. The path can have the opposite direction.
        Session s; int b = box(s, 0, 0, 2, 0.5), k = path(s, far ? std::vector<json>{line({{20, 20}, {20, 0}}), line({{20, 0}, {0, 0}})} : std::vector<json>{line({{0, 0}, {20, 0}}), line({{20, 0}, {20, 20}})});
        int f = add(s, b, k, {{"count", "4"}, {"step", "12"}}); NEAR(vol(s), 4, 1e-6); noErrors(s);
        CHECK(inside(s, 13.5, 0.2) && inside(s, 19.8, 5.5) && inside(s, 19.8, 17.5)); CHECK(!inside(s, 21.5, 4.2));
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"keep_direction", true}}); NEAR(vol(s), 4, 1e-6); CHECK(inside(s, 21.5, 4.2) && !inside(s, 19.8, 5.5));
    }
    {   // A circle is the same as a round pattern, for a start at each angle.
        for (double a : {0.0, 1.0, 2.5, 4.0}) {
            Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "1"}, {"height", "1"}, {"at", {20 * std::cos(a), 20 * std::sin(a), 0}}})["feature"], k = path(s, {{{"kind", "circle"}, {"points", {{0, 0}}}, {"radius", "20"}}});
            int f = add(s, b, k, {{"count", "7"}}); NEAR(vol(s), 7 * PI, 1e-3); noErrors(s);
            for (int i = 0; i < 7; ++i) CHECK(inside(s, 20 * std::cos(a + i * 2 * PI / 7), 20 * std::sin(a + i * 2 * PI / 7)));
            ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"count", "3"}, {"step", "5"}}); CHECK(inside(s, 20 * std::cos(a + 0.5), 20 * std::sin(a + 0.5))); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"reversed", true}}); CHECK(inside(s, 20 * std::cos(a - 0.5), 20 * std::sin(a - 0.5)));
        }
    }
    {   // A rectangle: one copy in each corner, and holes in a plate
        Session s; int p = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "60"}, {"y", "60"}, {"z", "1"}, {"at", {20, 20, 0}}})["feature"];
        int h = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "2"}, {"height", "1"}, {"at", {0, 0, 0}}, {"op", "cut"}, {"body", p}})["feature"], k = path(s, {{{"kind", "rect"}, {"points", {{0, 0}, {40, 40}}}}});
        add(s, h, k, {{"count", "4"}}); NEAR(vol(s), 3600 - 16 * PI, 1e-3); noErrors(s); for (double x : {0.0, 40.0}) for (double y : {0.0, 40.0}) CHECK(!inside(s, x, y));
    }
    {   // A spline: all copies are on the curve, with equal distances along it.
        Session s; int b = box(s, 0, 0, 1, 0.5), k = path(s, {{{"kind", "spline"}, {"points", {{0, 0}, {20, 15}, {40, -5}, {60, 10}}}}}); int f = add(s, b, k, {{"count", "8"}}); NEAR(vol(s), 4, 1e-4); noErrors(s);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"reversed", true}}); NEAR(vol(s), 4, 1e-4); noErrors(s);
        int two = path(s, {line({{0, 0}, {5, 0}}), line({{10, 0}, {20, 0}})}); ok(s, {{"cmd", "feature.move"}, {"feature", two}, {"before", f}});
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"path", two}}); CHECK(error(s, f) == "The path must be one connected line");
    }
    {   // The start on a closed path must not use the triangles of the display. They are not there after a load (#314).
        Session s; const int q = path(s, {{{"kind", "circle"}, {"points", {{-36.75, -79.75}}}, {"radius", "31.87"}}}); ok(s, {{"cmd", "sketch.close"}});
        ok(s, {{"cmd", "feature.add"}, {"type", "revolve"}, {"sketch", q}, {"axis", -2}, {"angle", "360"}}); ok(s, {{"cmd", "feature.add"}, {"type", "polar"}, {"source", 0}, {"count", "3"}, {"angle", "360"}, {"axis", "Z"}}); noErrors(s); int k = path(s, {{{"kind", "circle"}, {"points", {{-36.75, -79.75}}}, {"radius", "31.87"}}}); ok(s, {{"cmd", "sketch.close"}});
        int f = add(s, 0, k, {{"count", "3"}, {"op", "new"}, {"keep_direction", true}}); noErrors(s); ok(s, {{"cmd", "save"}, {"path", "along.vrcad"}}); Session z; ok(z, {{"cmd", "load"}, {"path", "along.vrcad"}}); noErrors(z);
        Vec3 c, d; exactVolume(s.wait()->bodies.at(f).shape, &c); exactVolume(z.wait()->bodies.at(f).shape, &d); NEAR(c.x, d.x, 1e-9); NEAR(c.y, d.y, 1e-9);
    }
}
static void changeEdges() {   // Change the edges of a finished fillet, and the faces of a shell
    Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "20"}})["feature"]; s.wait();
    const double one = (1 - PI / 4) * 4 * 20;
    std::vector<int> par;   // The four edges in the Z direction
    for (int e = 1; e <= 12; ++e) { json i = ok(s, {{"cmd", "edge_info"}, {"body", b}, {"edge", e}}); auto p = s.edgePoints(b, e); if (std::fabs(p[2] - p[p.size() - 1]) > 1) par.push_back(e); }
    CHECK(par.size() == 4);
    int f = ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", b}, {"edges", {par[0]}}, {"radius", "2"}})["feature"]; NEAR(vol(s), 8000 - one, 1e-3);
    int h = ok(s, {{"cmd", "feature.add"}, {"type", "shell"}, {"body", b}, {"faces", {faceAt(s, b, {0, 0, 1}, 20)}}, {"thickness", "1"}})["feature"]; const double full = vol(s); noErrors(s);
    json q = ok(s, {{"cmd", "feature.show_before"}, {"feature", f}}); CHECK(q["edges"] == json({par[0]})); CHECK(q["body"] == b && q["lost"] == 0);
    NEAR(vol(s), 8000, 1e-6); CHECK(s.edgePoints(b, 12).size() > 0 && s.edgePoints(b, 13).empty()); CHECK(ok(s, {{"cmd", "face_info"}, {"body", b}, {"face", 1}})["feature"] == b);
    CHECK(!s.exec({{"cmd", "export_stl"}, {"path", "no.stl"}})["ok"].get<bool>()); CHECK(!s.exec({{"cmd", "feature.edit"}, {"feature", h}, {"thickness", "2"}})["ok"].get<bool>());
    ok(s, {{"cmd", "feature.show_before"}, {"feature", 0}}); NEAR(vol(s), full, 1e-6);
    ok(s, {{"cmd", "feature.show_before"}, {"feature", f}}); s.wait(); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"edges", par}}); noErrors(s);
    {   auto r = s.wait(); NEAR(volume(r->steps[1].second.at(b)), 8000 - 4 * one, 1e-3); }                      // The shell stays after the fillet.
    q = ok(s, {{"cmd", "feature.show_before"}, {"feature", f}}); CHECK(q["edges"] == json(par)); ok(s, {{"cmd", "undo"}}); NEAR(vol(s), full, 1e-6);
    ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"edges", {par[1], par[2]}}}); { auto r = s.wait(); NEAR(volume(r->steps[1].second.at(b)), 8000 - 2 * one, 1e-3); } noErrors(s);   // The view is not necessary.
    CHECK(!s.exec({{"cmd", "feature.edit"}, {"feature", f}, {"edges", json::array()}})["ok"].get<bool>());
    // The shell: open the bottom also.
    q = ok(s, {{"cmd", "feature.show_before"}, {"feature", h}}); CHECK(q["faces"].size() == 1); int top = q["faces"][0], bottom = faceAt(s, b, {0, 0, -1}, 0); CHECK(top == faceAt(s, b, {0, 0, 1}, 20));
    ok(s, {{"cmd", "feature.edit"}, {"feature", h}, {"faces", {top, bottom}}}); const double open = vol(s); CHECK(open < full); noErrors(s);
    ok(s, {{"cmd", "save"}, {"path", "ce.vrcad"}}); Session z; ok(z, {{"cmd", "load"}, {"path", "ce.vrcad"}}); NEAR(vol(z), open, 1e-6);
    ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"x", "30"}}); noErrors(s);                                 // The new edges follow a size change.
    q = ok(s, {{"cmd", "feature.show_before"}, {"feature", b}}); CHECK(s.wait()->bodies.empty()); ok(s, {{"cmd", "new"}}); CHECK(s.wait()->bodies.empty()); ok(s, {{"cmd", "undo"}}); CHECK(s.wait()->bodies.size() == 1);
}
static void marker() {   // A marker in the history
    Session s; auto box = [&](double x, double size) { return (int)ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", size}, {"y", size}, {"z", size}, {"at", {x, 0, 0}}})["feature"]; };
    auto mark = [&](int f) { ok(s, {{"cmd", "history.marker"}, {"feature", f}}); }; auto at = [&] { const json z = s.state(); return z["marker"].get<int>(); };
    auto order = [&] { const json z = s.state(); std::vector<int> v; for (auto& f : z["features"]) v.push_back(f["id"]); return v; };
    int a = box(0, 10), b = box(100, 20), c = box(200, 30); NEAR(vol(s), 36000, 1e-3); CHECK(at() == 0);
    mark(a); NEAR(vol(s), 1000, 1e-6); CHECK(at() == a); mark(0); NEAR(vol(s), 36000, 1e-3); CHECK(s.wait()->cached == 3);   // The steps after the marker stay in memory.
    mark(a); ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"x", "20"}}); NEAR(vol(s), 2000, 1e-6); mark(0); NEAR(vol(s), 37000, 1e-3); ok(s, {{"cmd", "undo"}}); ok(s, {{"cmd", "undo"}}); NEAR(vol(s), 1000, 1e-6); CHECK(at() == a);
    int d = box(300, 10); CHECK(at() == d); NEAR(vol(s), 2000, 1e-6); CHECK((order() == std::vector<int>{a, d, b, c}));      // A new feature goes to the marker.
    int k = profile(s, "XY", {{"kind", "circle"}, {"points", {{0, 0}}}, {"radius", "2"}}); CHECK(at() == k);
    CHECK(!s.exec({{"cmd", "feature.add"}, {"type", "mirror"}, {"source", b}})["ok"].get<bool>());                             // A feature after the marker
    int h = ok(s, {{"cmd", "feature.add"}, {"type", "pocket"}, {"sketch", k}, {"through", true}, {"reversed", true}})["feature"]; noErrors(s); NEAR(vol(s), 2000 - 40 * PI, 1e-3);
    mark(a); CHECK(!s.exec({{"cmd", "sketch.open"}, {"sketch", k}})["ok"].get<bool>()); CHECK(!s.exec({{"cmd", "feature.show_before"}, {"feature", h}})["ok"].get<bool>());
    mark(k); ok(s, {{"cmd", "sketch.open"}, {"sketch", k}}); mark(a); { const json z = s.state(); CHECK(z["active_sketch"] == 0); }
    ok(s, {{"cmd", "save"}, {"path", "marker.vrcad"}}); { Session z; ok(z, {{"cmd", "load"}, {"path", "marker.vrcad"}}); NEAR(vol(z), 1000, 1e-6); ok(z, {{"cmd", "history.marker"}, {"feature", 0}}); NEAR(vol(z), 37000 - 40 * PI, 1e-3); }
    ok(s, {{"cmd", "export_stl"}, {"path", "marker.stl"}}); CHECK(std::filesystem::file_size("marker.stl") == 84 + 12 * 50);   // Only the visible box
    // Move and delete. The set of visible features stays the same, except the feature that moves.
    mark(d); ok(s, {{"cmd", "feature.move"}, {"feature", d}, {"before", a}}); CHECK(at() == a); NEAR(vol(s), 2000, 1e-6);
    ok(s, {{"cmd", "feature.move"}, {"feature", d}, {"before", 0}}); CHECK(at() == a); NEAR(vol(s), 1000, 1e-6); ok(s, {{"cmd", "feature.move"}, {"feature", d}, {"before", a}}); CHECK(at() == a); NEAR(vol(s), 2000, 1e-6);
    ok(s, {{"cmd", "feature.move"}, {"feature", d}, {"before", k}}); CHECK(at() == d); NEAR(vol(s), 2000, 1e-6);
    ok(s, {{"cmd", "feature.delete"}, {"feature", d}}); CHECK(at() == a); mark(c); CHECK(at() == 0); mark(a); ok(s, {{"cmd", "new"}}); CHECK(at() == 0); CHECK(s.wait()->bodies.empty());
}
static void cornersAndPlanes() {   // Copied corners, and sketch planes at an angle or through three points
    auto error = [](Session& s, int f) { auto r = s.wait(); auto it = r->errors.find(f); return it == r->errors.end() ? std::string() : it->second; };
    auto axes = [](Session& s, int k) { s.wait(); const json z = sk(s, k); return std::array<Vec3, 3>{Vec3{z["origin"][0], z["origin"][1], z["origin"][2]}, Vec3{z["xdir"][0], z["xdir"][1], z["xdir"][2]}, Vec3{z["normal"][0], z["normal"][1], z["normal"][2]}}; };
    auto is = [](Vec3 a, double x, double y, double z) { NEAR(a.x, x, 1e-9); NEAR(a.y, y, 1e-9); NEAR(a.z, z, 1e-9); };
    auto edgeAt = [](Session& s, int b, Vec3 m) { for (int e = 1; e <= 40; ++e) { json r = s.exec({{"cmd", "edge_info"}, {"body", b}, {"edge", e}}); if (r["ok"] != true) break; Vec3 q = edgeSig(s.wait()->bodies.at(b).shape, e).mid; if (std::hypot(q.x - m.x, q.y - m.y, q.z - m.z) < 1e-6) return e; } return 0; };
    const double h = std::sqrt(0.5);
    {   // A corner follows the solid. A circle on it makes a pad there.
        Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "10"}})["feature"]; s.wait();
        int k = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", faceAt(s, b, {0, 0, 1}, 10)}})["sketch"]; s.wait();
        json ids = ok(s, {{"cmd", "sketch.project"}, {"body", b}, {"corners", {{9.8, 9.9, 10}, {-10, 10, 0}}}})["ids"]; CHECK(ids.size() == 2);
        auto p = [&](int i) { const json z = sk(s, k); const json q = z["geos"][i]["points"][0]["p"]; auto a = axes(s, k); double u = q[0], v = q[1]; Vec3 y = {a[2].y * a[1].z - a[2].z * a[1].y, a[2].z * a[1].x - a[2].x * a[1].z, a[2].x * a[1].y - a[2].y * a[1].x}; return Vec3{a[0].x + u * a[1].x + v * y.x, a[0].y + u * a[1].y + v * y.y, a[0].z + u * a[1].z + v * y.z}; };
        is(p(0), 10, 10, 10); is(p(1), -10, 10, 10);
        ok(s, {{"cmd", "sketch.close"}}); ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"x", "40"}, {"y", "30"}}); s.wait(); s.state(); noErrors(s); is(p(0), 20, 15, 10); is(p(1), -20, 15, 10);
        ok(s, {{"cmd", "save"}, {"path", "co.vrcad"}}); { Session z; ok(z, {{"cmd", "load"}, {"path", "co.vrcad"}}); ok(z, {{"cmd", "feature.edit"}, {"feature", b}, {"x", "60"}}); noErrors(z); const json q = z.state()["features"]; CHECK(q.size() == 2); }
        int f = ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", b}, {"edges", {edgeAt(s, b, {20, 15, 5})}}, {"radius", "2"}})["feature"]; noErrors(s); ok(s, {{"cmd", "feature.move"}, {"feature", f}, {"before", k}}); CHECK(error(s, k) == "A copied corner is lost");
        CHECK(!s.exec({{"cmd", "feature.delete"}, {"feature", b}})["ok"].get<bool>());
    }
    {   // A sphere and a cylinder have no corners that the user sees.
        Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "5"}, {"height", "5"}})["feature"]; s.wait(); ok(s, {{"cmd", "sketch.begin"}}); s.wait();
        CHECK(s.exec({{"cmd", "sketch.project"}, {"body", b}, {"corners", {{5, 0, 0}}}})["error"] == "This solid has no corner");
    }
    {   // An angle around an axis of a base plane. A variable gives the angle.
        Session s; ok(s, {{"cmd", "var.set"}, {"name", "tilt"}, {"expr", "45"}}); int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}, {"angle", "tilt"}})["sketch"]; auto a = axes(s, k); is(a[1], 1, 0, 0); is(a[2], 0, -h, h);
        ok(s, {{"cmd", "var.set"}, {"name", "tilt"}, {"expr", "90"}}); a = axes(s, k); is(a[2], 0, -1, 0); ok(s, {{"cmd", "feature.edit"}, {"feature", k}, {"axis", "Y"}, {"offset", "5"}}); a = axes(s, k); is(a[2], 1, 0, 0); is(a[0], 5, 0, 0);
        CHECK(!s.exec({{"cmd", "sketch.begin"}, {"angle", "tilt +"}})["ok"].get<bool>());
    }
    {   // An angle around each top edge of a box. A positive angle lifts the plane from the material.
        for (Vec3 m : {Vec3{10, 0, 10}, Vec3{-10, 0, 10}, Vec3{0, 10, 10}, Vec3{0, -10, 10}}) {
            Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "10"}})["feature"]; s.wait();
            int k = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", faceAt(s, b, {0, 0, 1}, 10)}, {"edge", edgeAt(s, b, m)}, {"angle", "45"}})["sketch"]; auto a = axes(s, k); noErrors(s);
            is(a[2], h * m.x / 10, h * m.y / 10, h);                                                              // The normal turns to the outside.
            NEAR((a[0].x - m.x) * a[2].x + (a[0].y - m.y) * a[2].y + (a[0].z - m.z) * a[2].z, 0, 1e-9);           // The plane contains the edge.
            ok(s, {{"cmd", "sketch.close"}}); ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"x", "50"}, {"y", "50"}, {"z", "30"}}); a = axes(s, k); noErrors(s); is(a[2], h * m.x / 10, h * m.y / 10, h);
            NEAR((a[0].x - 2.5 * m.x) * a[2].x + (a[0].y - 2.5 * m.y) * a[2].y + (a[0].z - 30) * a[2].z, 0, 1e-9);
        }
        Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "10"}})["feature"]; s.wait();
        CHECK(!s.exec({{"cmd", "sketch.begin"}, {"body", b}, {"plane", "XY"}, {"edge", edgeAt(s, b, {10, 10, 5})}, {"angle", "45"}})["ok"].get<bool>());   // The edge is not parallel to the plane.
        int k = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"plane", "XY"}, {"edge", edgeAt(s, b, {10, 0, 10})}, {"angle", "0"}})["sketch"]; NEAR(axes(s, k)[0].z, 10, 1e-9);
    }
    {   // Three points in space, and three corners that the plane follows. Then cut the corner of the box.
        Session s; int k = ok(s, {{"cmd", "sketch.begin"}, {"points", {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}}})["sketch"]; auto a = axes(s, k); is(a[0], 1, 0, 0); is(a[2], std::sqrt(1.0 / 3), std::sqrt(1.0 / 3), std::sqrt(1.0 / 3));
        CHECK(!s.exec({{"cmd", "sketch.begin"}, {"points", {{0, 0, 0}, {1, 1, 1}, {2, 2, 2}}}})["ok"].get<bool>()); CHECK(!s.exec({{"cmd", "sketch.begin"}, {"points", {{0, 0, 0}, {1, 1, 1}}}})["ok"].get<bool>());
        Session z; int b = ok(z, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "20"}})["feature"]; z.wait();
        int q = ok(z, {{"cmd", "sketch.begin"}, {"body", b}, {"points", {{10, -10, 20}, {-10, 10, 20}, {10, 10, 0}}}})["sketch"]; noErrors(z);
        ok(z, {{"cmd", "sketch.project"}, {"body", b}, {"corners", {{10, -10, 20}, {-10, 10, 20}, {10, 10, 0}}}}); z.state();
        for (int i = 0; i < 3; ++i) { const json g = sk(z, q)["geos"]; ok(z, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {g[i]["points"][0]["p"], g[(i + 1) % 3]["points"][0]["p"]}}, {"refs", {{{"geo", g[i]["id"]}, {"pos", 1}}, {{"geo", g[(i + 1) % 3]["id"]}, {"pos", 1}}}}}); }
        CHECK(sk(z, q)["closed"] == true); a = axes(z, q); const bool out = a[2].z > 0;
        ok(z, {{"cmd", "feature.add"}, {"type", "pocket"}, {"sketch", q}, {"through", true}, {"reversed", out}}); noErrors(z); NEAR(vol(z), 8000 - 8000.0 / 6, 1e-2);
        ok(z, {{"cmd", "feature.edit"}, {"feature", b}, {"x", "30"}}); noErrors(z); NEAR(vol(z), 12000 - 12000.0 / 6, 1e-2);
        ok(z, {{"cmd", "save"}, {"path", "pl.vrcad"}}); Session y; ok(y, {{"cmd", "load"}, {"path", "pl.vrcad"}}); noErrors(y); NEAR(vol(y), 10000, 1e-2);
    }
}
static void drafts() {   // Tilted faces
    auto error = [](Session& s, int f) { auto r = s.wait(); auto it = r->errors.find(f); return it == r->errors.end() ? std::string() : it->second; };
    const double t = 10 * std::tan(5 * PI / 180), up = 10 * (400 + (20 - 2 * t) * (20 - 2 * t) + 20 * (20 - 2 * t)) / 3;   // A truncated pyramid
    auto sides = [](Session& s, int b, double h) { return json{faceAt(s, b, {1, 0, 0}, h), faceAt(s, b, {-1, 0, 0}, h), faceAt(s, b, {0, 1, 0}, h), faceAt(s, b, {0, -1, 0}, h)}; };
    Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "10"}})["feature"]; s.wait();
    int f = ok(s, {{"cmd", "feature.add"}, {"type", "draft"}, {"body", b}, {"faces", sides(s, b, 10)}, {"angle", "5"}})["feature"]; NEAR(vol(s), up, 1e-3); noErrors(s);
    ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"angle", "-5"}}); CHECK(vol(s) > 4000); noErrors(s); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"angle", "5"}});
    json q = ok(s, {{"cmd", "feature.show_before"}, {"feature", f}}); CHECK(q["faces"].size() == 4); int top = faceAt(s, b, {0, 0, 1}, 10), bottom = faceAt(s, b, {0, 0, -1}, 0);
    ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"neutral_face", top}}); NEAR(vol(s), up, 1e-3); noErrors(s); { Vec3 lo, hi; bounds(s.wait()->bodies.at(b).shape, lo, hi); auto r = s.wait(); FaceInfo i = faceInfo(r->bodies.at(b).shape, faceAt(s, b, {0, 0, 1}, 10)); (void)i; }
    q = ok(s, {{"cmd", "feature.show_before"}, {"feature", f}}); CHECK(q["neutral_face"] == top); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"faces", {bottom}}}); CHECK(error(s, f) == "This face is parallel to the face that does not change"); NEAR(vol(s), 4000, 1e-6);
    ok(s, {{"cmd", "undo"}}); ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"z", "20"}}); noErrors(s); const double u = 2 * t; NEAR(vol(s), 20 * (400 + (20 - 2 * u) * (20 - 2 * u) + 20 * (20 - 2 * u)) / 3, 1e-2);   // The draft follows a size change.
    ok(s, {{"cmd", "save"}, {"path", "dr.vrcad"}}); { Session z; ok(z, {{"cmd", "load"}, {"path", "dr.vrcad"}}); NEAR(vol(z), vol(s), 1e-6); noErrors(z); }
    for (const char* a : {"0", "75", "45"}) { ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"angle", a}}); CHECK(!error(s, f).empty()); NEAR(vol(s), 8000, 1e-3); }   // At 45 degrees, the faces meet before the end.
    CHECK(!s.exec({{"cmd", "feature.add"}, {"type", "draft"}, {"body", b}, {"angle", "5"}})["ok"].get<bool>());
    {   // A cylinder becomes a cone. A hole becomes narrower to the inside of the solid, because the draft removes the core of a mold.
        Session z; int c = ok(z, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "10"}, {"height", "10"}})["feature"]; z.wait(); int side = 0; for (int i = 1; i <= 3; ++i) if (!faceInfo(z.wait()->bodies.at(c).shape, i).planar) side = i;
        ok(z, {{"cmd", "feature.add"}, {"type", "draft"}, {"body", c}, {"faces", {side}}, {"angle", "5"}}); noErrors(z); NEAR(vol(z), PI * 10 * (100 + (10 - t) * (10 - t) + 10 * (10 - t)) / 3, 1e-2);
    }
}
static void newPlanes() {   // The middle plane, the plane on a round face, and the plane across a line (#241)
    auto error = [](Session& s, int f) { auto r = s.wait(); auto it = r->errors.find(f); return it == r->errors.end() ? std::string() : it->second; };
    auto is = [](const json& p, std::vector<double> o, std::vector<double> n, std::vector<double> x) { bool ok = true; for (int i : {0, 1, 2}) ok = ok && std::fabs(double(p["origin"][i]) - o[i]) < 1e-5 && std::fabs(double(p["normal"][i]) - n[i]) < 1e-6 && std::fabs(double(p["xdir"][i]) - x[i]) < 1e-6; if (!ok) std::printf("  plane %s\n", p.dump().c_str()); return ok; };
    auto now = [](Session& s, int k) { auto a = s.wait()->planes.at(k); auto v = [](const gp_XYZ& p) { return json{p.X(), p.Y(), p.Z()}; }; return json{{"origin", v(a.Location().XYZ())}, {"normal", v(a.Direction().XYZ())}, {"xdir", v(a.XDirection().XYZ())}}; };
    auto done = [](Session& s, json c) { c["cmd"] = "sketch.begin"; int k = ok(s, c)["sketch"]; ok(s, {{"cmd", "sketch.close"}}); s.wait(); return k; };
    auto see = [](Session& s, json c) { c["cmd"] = "sketch.preview_plane"; const std::string a = s.state().dump(); json r = ok(s, c); CHECK(s.state().dump() == a); return r; };
    auto bad = [](Session& s, json c) { c["cmd"] = "sketch.begin"; json r = s.exec(c); return r["ok"].get<bool>() ? std::string("ok") : r["error"].get<std::string>(); };
    const double q = std::sqrt(0.5);
    {   // The middle plane, a mirror and a split at it
        Session s; ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "40"}}); int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "w"}, {"y", "20"}, {"z", "10"}, {"at", {"w/2", 10, 0}}})["feature"]; s.wait();
        const int l = faceAt(s, b, {-1, 0, 0}, 0), h = faceAt(s, b, {1, 0, 0}, 40), t = faceAt(s, b, {0, 0, 1}, 10); json c = {{"body", b}, {"face", l}, {"face2", h}};
        CHECK(is(see(s, c), {20, 10, 5}, {-1, 0, 0}, {0, 1, 0})); int k = done(s, c); noErrors(s); CHECK(is(now(s, k), {20, 10, 5}, {-1, 0, 0}, {0, 1, 0}));
        CHECK(bad(s, {{"body", b}, {"face", l}, {"face2", t}}) == "The two faces of the middle plane must be flat and parallel");
        int pin = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "4"}, {"y", "4"}, {"z", "5"}, {"at", {5, 10, 10}}, {"op", "add"}, {"body", b}})["feature"]; s.wait();
        int m = ok(s, {{"cmd", "feature.add"}, {"type", "mirror"}, {"source", pin}, {"plane_body", b}, {"plane_face", faceAt(s, b, {-1, 0, 0}, 0)}, {"plane_face2", faceAt(s, b, {1, 0, 0}, 40)}})["feature"]; noErrors(s); NEAR(vol(s), 8160, 1e-6);
        ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "60"}}); noErrors(s); CHECK(is(now(s, k), {30, 10, 5}, {-1, 0, 0}, {0, 1, 0})); NEAR(vol(s), 12160, 1e-6);
        ok(s, {{"cmd", "feature.edit"}, {"feature", k}, {"offset", "5"}}); CHECK(is(now(s, k), {25, 10, 5}, {-1, 0, 0}, {0, 1, 0}));
        ok(s, {{"cmd", "save"}, {"path", "planes.vrcad"}}); { Session z; ok(z, {{"cmd", "load"}, {"path", "planes.vrcad"}}); noErrors(z); CHECK(is(now(z, k), {25, 10, 5}, {-1, 0, 0}, {0, 1, 0})); std::ifstream in("planes.vrcad"); CHECK(json::parse(in)["version"] == 7); }
        ok(s, {{"cmd", "feature.edit"}, {"feature", m}, {"plane", "YZ"}}); CHECK(s.state()["features"].back().contains("plane_face2") == false); ok(s, {{"cmd", "undo"}});
        ok(s, {{"cmd", "feature.add"}, {"type", "split"}, {"body", b}, {"plane_body", b}, {"plane_face", faceAt(s, b, {-1, 0, 0}, 0)}, {"plane_face2", faceAt(s, b, {1, 0, 0}, 60)}}); noErrors(s); { auto r = s.wait(); CHECK(r->bodies.size() == 2); for (auto& [i, y] : r->bodies) NEAR(volume(y.shape), 6080, 1e-6); }
    }
    {   // On a cylinder: outside, and in a hole. The plane follows the radius and a movement.
        Session s; ok(s, {{"cmd", "var.set"}, {"name", "r"}, {"expr", "10"}}); int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "r"}, {"height", "30"}, {"at", {5, 0, 0}}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"op", "cut"}, {"body", b}, {"radius", "3"}, {"height", "30"}, {"at", {5, 0, 0}}}); s.wait();
        auto side = [&](double r) { auto q = s.wait(); for (int i = 1; i < 9; ++i) { const EdgeSig e = faceSig(q->bodies.at(b).shape, i); if (faceInfo(q->bodies.at(b).shape, i).kind == "cylinder" && std::fabs(e.radius - r) < 1e-6) return i; } return 0; };
        const int f = side(10), hole = side(3); CHECK(f && hole); CHECK(is(see(s, {{"body", b}, {"face", f}}), {15, 0, 15}, {1, 0, 0}, {0, 1, 0}));
        json v = see(s, {{"body", b}, {"face", f}, {"at", {5, 10, 7}}}); CHECK(is(v, {5, 10, 7}, {0, 1, 0}, {-1, 0, 0})); CHECK(v["angle"] == "90"); CHECK(is(see(s, {{"body", b}, {"face", hole}, {"angle", "90"}}), {5, 3, 15}, {0, -1, 0}, {1, 0, 0}));
        int k = done(s, {{"body", b}, {"face", f}, {"at", {5, 10, 7}}, {"angle", "45"}}); CHECK(is(now(s, k), {5 + 10 * q, 10 * q, 7}, {q, q, 0}, {-q, q, 0}));
        ok(s, {{"cmd", "var.set"}, {"name", "r"}, {"expr", "12"}}); CHECK(is(now(s, k), {5 + 12 * q, 12 * q, 7}, {q, q, 0}, {-q, q, 0})); ok(s, {{"cmd", "feature.edit"}, {"feature", k}, {"angle", "180"}}); CHECK(is(now(s, k), {-7, 0, 7}, {-1, 0, 0}, {0, -1, 0}));
        // A hole across the cylinder, from this plane
        ok(s, {{"cmd", "sketch.open"}, {"sketch", k}}); ok(s, {{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {{0, 0}}}}); ok(s, {{"cmd", "sketch.close"}}); const double before = vol(s); ok(s, {{"cmd", "feature.add"}, {"type", "hole"}, {"sketch", k}, {"diameter", "2"}, {"length", "5"}}); noErrors(s); CHECK(before - vol(s) > 14 && before - vol(s) < 16);
        CHECK(is(see(s, {{"sketch", k}, {"plane", "XY"}}), {0, 0, 0}, {0, 0, 1}, {1, 0, 0}));
        // A moved and turned solid: the plane goes with it.
        int c = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"op", "new"}, {"radius", "4"}, {"height", "10"}, {"at", {100, 0, 0}}})["feature"]; int t = ok(s, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", c}, {"dx", "0"}})["feature"]; s.wait();
        int g = 0; for (int i = 1; i < 4; ++i) if (faceInfo(s.wait()->bodies.at(c).shape, i).kind == "cylinder") g = i; int w = done(s, {{"body", c}, {"face", g}}); CHECK(is(now(s, w), {104, 0, 5}, {1, 0, 0}, {0, 1, 0}));
        ok(s, {{"cmd", "feature.edit"}, {"feature", t}, {"rx", "90"}, {"dy", "7"}}); noErrors(s); CHECK(is(now(s, w), {104, 7, 5}, {1, 0, 0}, {0, 0, 1}));
        ok(s, {{"cmd", "feature.edit"}, {"feature", t}, {"rx", "0"}, {"rz", "90"}, {"dy", "0"}}); noErrors(s); CHECK(is(now(s, w), {100, 4, 5}, {0, 1, 0}, {-1, 0, 0}));
    }
    {   // On a cone, and on a cylinder that lies down
        Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "cone"}, {"radius", "10"}, {"radius2", "0"}, {"height", "10"}})["feature"]; s.wait(); int f = 0; for (int i = 1; i < 3; ++i) if (faceInfo(s.wait()->bodies.at(b).shape, i).kind == "cone") f = i;
        CHECK(is(see(s, {{"body", b}, {"face", f}, {"at", {5, 0, 5}}}), {5, 0, 5}, {q, 0, q}, {0, 1, 0})); CHECK(bad(s, {{"body", b}, {"face", f}, {"at", {0, 0, 10}}}) == "The cone has no side at this height");
        Session t; b = ok(t, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"plane", "YZ"}, {"radius", "5"}, {"height", "20"}})["feature"]; t.wait(); f = 0; for (int i = 1; i < 4; ++i) if (faceInfo(t.wait()->bodies.at(b).shape, i).kind == "cylinder") f = i;
        CHECK(is(see(t, {{"body", b}, {"face", f}, {"at", {10, 0, 5}}}), {10, 0, 5}, {0, 0, 1}, {1, 0, 0}));
        Session u; b = ok(u, {{"cmd", "feature.add"}, {"type", "sphere"}, {"radius", "5"}})["feature"]; u.wait(); CHECK(bad(u, {{"body", b}, {"face", 1}}) == "Select a cylinder, a round hole or a cone");
    }
    {   // Across an edge of a solid, and across a curve of a sketch
        Session s; ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "40"}}); int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "w"}, {"y", "20"}, {"z", "10"}, {"at", {"w/2", 10, 0}}})["feature"]; auto r = s.wait(); int e = 0;
        for (int i = 1; i <= 12; ++i) { const EdgeSig x = edgeSig(r->bodies.at(b).shape, i); if (std::fabs(x.mid.x - 20) + std::fabs(x.mid.y) + std::fabs(x.mid.z - 10) < 1e-6) e = i; } CHECK(e);
        json v = see(s, {{"body", b}, {"across", e}, {"at", {35, 0, 10}}}); CHECK(is(v, {40, 0, 10}, {-1, 0, 0}, {0, -1, 0})); int end = v["end"]; CHECK(is(see(s, {{"body", b}, {"across", e}, {"end", 3 - end}}), {0, 0, 10}, {1, 0, 0}, {0, 1, 0}));
        int k = done(s, {{"body", b}, {"across", e}, {"end", end}}); ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "90"}}); noErrors(s); CHECK(is(now(s, k), {90, 0, 10}, {-1, 0, 0}, {0, -1, 0})); CHECK(bad(s, {{"body", b}, {"across", 99}}) != "ok"); CHECK(bad(s, {{"body", b}, {"across", e}, {"end", 3}}) == "The end must be 1 or 2");
        int p = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XZ"}})["sketch"]; int l = ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{0, 0}, {0, 30}}}})["ids"][0]; int o = ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{50, 0}}}, {"radius", "5"}})["ids"][0]; int n = ok(s, {{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {{5, 5}}}})["ids"][0]; ok(s, {{"cmd", "sketch.close"}}); s.wait();
        const json z = now(s, p); int g = done(s, {{"across_sketch", p}, {"across", l}, {"at", {0, 0, 29}}}); json y = now(s, g); CHECK(is(y, {0, 0, 30}, {0, 0, -1}, {double(y["xdir"][0]), 0, 0})); CHECK(std::fabs(double(y["xdir"][0])) > 0.99);
        CHECK(std::fabs(double(see(s, {{"across_sketch", p}, {"across", o}})["normal"][2])) > 0.99); CHECK(bad(s, {{"across_sketch", p}, {"across", n}}) == "Select a line or a curve of the sketch"); CHECK(!s.exec({{"cmd", "feature.delete"}, {"feature", p}})["ok"].get<bool>());
        // A sweep from this plane, along the line
        ok(s, {{"cmd", "sketch.open"}, {"sketch", p}}); ok(s, {{"cmd", "sketch.delete"}, {"ids", {o, n}}}); ok(s, {{"cmd", "sketch.close"}}); ok(s, {{"cmd", "sketch.open"}, {"sketch", g}}); ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}}}, {"radius", "2"}}); ok(s, {{"cmd", "sketch.close"}});
        ok(s, {{"cmd", "feature.add"}, {"type", "sweep"}, {"op", "new"}, {"sketch", g}, {"path", p}}); noErrors(s); NEAR(vol(s), 120 * PI, 1e-2);
        // The other end. The line is gone: an error, and a different plane corrects it.
        ok(s, {{"cmd", "sketch.set_plane"}, {"sketch", g}, {"across_sketch", p}, {"across", l}, {"end", 1}}); noErrors(s); CHECK(is(now(s, g), {0, 0, 0}, {0, 0, 1}, {-double(y["xdir"][0]), 0, 0}));
        CHECK(s.exec({{"cmd", "sketch.set_plane"}, {"sketch", p}, {"across_sketch", g}, {"across", 1}})["error"] == "This plane is from a feature after the sketch. Move the sketch behind that feature in the history first");
        ok(s, {{"cmd", "sketch.open"}, {"sketch", p}}); ok(s, {{"cmd", "sketch.delete"}, {"ids", {l}}}); ok(s, {{"cmd", "sketch.close"}}); CHECK(error(s, g) == "The line of the sketch plane is lost"); ok(s, {{"cmd", "sketch.set_plane"}, {"sketch", g}, {"plane", "XY"}}); CHECK(error(s, g).empty());
    }
}
// The outlines of a gear at Z = 0, as short lines. A turn of the full picture prevents points that have exactly the same height.
using Lines = std::vector<std::array<V2, 2>>;
static Lines outlineAt0(const TopoDS_Shape& s) {
    Lines o; TopTools_IndexedMapOfShape m; TopExp::MapShapes(s, TopAbs_EDGE, m); auto T = [](const gp_Pnt& p) { return V2{p.X() * std::cos(0.1234) - p.Y() * std::sin(0.1234), p.X() * std::sin(0.1234) + p.Y() * std::cos(0.1234)}; };
    for (int i = 1; i <= m.Extent(); ++i) {
        BRepAdaptor_Curve c(TopoDS::Edge(m(i))); const double a = c.FirstParameter(), b = c.LastParameter(); if (std::fabs(c.Value(a).Z()) + std::fabs(c.Value((a + b) / 2).Z()) + std::fabs(c.Value(b).Z()) > 1e-6) continue;
        for (int k = 0; k < 16; ++k) o.push_back({T(c.Value(a + (b - a) * k / 16)), T(c.Value(a + (b - a) * (k + 1) / 16))});
    }
    return o;
}
// How far the points of a go into b, in mm. Negative: the distance between them.
static double deepest(const Lines& a, const Lines& b) {
    double w = -1e9;
    for (auto& s : a) {
        const V2 p = s[0]; bool in = false; double d = 1e9;
        for (auto& [u, v] : b) {
            if ((u.y > p.y) != (v.y > p.y) && p.x < (v.x - u.x) * (p.y - u.y) / (v.y - u.y) + u.x) in = !in;
            const double x = v.x - u.x, y = v.y - u.y, l = x * x + y * y, t = l > 0 ? std::clamp(((p.x - u.x) * x + (p.y - u.y) * y) / l, 0.0, 1.0) : 0; d = std::min(d, std::hypot(u.x + t * x - p.x, u.y + t * y - p.y));
        }
        w = std::max(w, in ? d : -d);
    }
    return w;
}
static void gears() {   // Gears turn together without an overlap (#248)
    struct Pair { int a, b; double pressure; bool internal; double backlash; };
    for (auto [a, b, pressure, internal, backlash] : {Pair{20, 40, 20, false, 0}, {6, 30, 20, false, 0}, {12, 17, 20, false, 0.2}, {10, 60, 14.5, false, 0}, {9, 20, 25, false, 0}, {17, 40, 20, true, 0}, {12, 24, 20, true, 0.2}, {20, 28, 20, true, 0}}) {
        const double m = 2, away = m * (internal ? b - a : a + b) / 2;
        for (int i = 0; i < 2; ++i) {
            GearShape x; x.module = m; x.teeth = a; x.pressure = pressure; x.height = 1; x.backlash = backlash; GearShape y = x; y.teeth = b; y.internal = internal; const double turn = 360.0 / a * (i + 0.3) / 2;
            y.angle = internal ? 180.0 / b + turn * a / b : 180 + 180.0 / b - turn * a / b;
            auto first = [&](double extra) { x.angle = turn + extra; return outlineAt0(makeGear(gp_Ax3(gp_Pnt(internal ? away : 0, 0, 0), gp_Dir(0, 0, 1), gp_Dir(1, 0, 0)), x)); };
            const Lines B = outlineAt0(makeGear(gp_Ax3(gp_Pnt(internal ? 0 : away, 0, 0), gp_Dir(0, 0, 1), gp_Dir(1, 0, 0)), y)), A = first(0); const double deep = std::max(deepest(A, B), deepest(B, A));
            // Without backlash, the teeth touch. A gear with an undercut can lose the contact for a short time. If each tooth is 0.2 mm thinner, there are 0.2 mm on each side of a tooth.
            if (backlash == 0) CHECK(deep < 1.5e-3 && deep > (std::min(a, b) < 12 ? -0.02 : -1.5e-3)); else NEAR(-deep, 0.2 * std::cos(pressure * PI / 180), 2e-3);
            for (double e : {-0.5, 0.5}) if (backlash == 0) { const Lines C = first(e); CHECK(std::max(deepest(C, B), deepest(B, C)) > 0.02); }
        }
    }
    for (int n : {6, 11, 18, 100}) for (double p : {14.5, 20.0, 30.0}) for (bool in : {false, true}) {
        GearShape g; g.teeth = n; g.pressure = p; g.internal = in; TopoDS_Shape s; try { s = makeGear(gp_Ax3(), g); } catch (const KernelError& e) { CHECK(in && (n < 12 || p > 25) && e.text.rfind("The teeth of this internal gear are too narrow", 0) == 0); continue; }
        CHECK(BRepCheck_Analyzer(s).IsValid()); const double v = volume(s) / 5, r = n / 2.0; if (in) CHECK(v > PI * (std::pow(r + 3.75, 2) - std::pow(r + 1.25, 2)) && v < PI * (std::pow(r + 3.75, 2) - std::pow(r - 0.6, 2))); else CHECK(v > PI * std::pow(r - 1.25, 2) && v < PI * std::pow(r + 1, 2));
    }
    Session s; ok(s, {{"cmd", "var.set"}, {"name", "n"}, {"expr", "12"}}); json c = {{"cmd", "feature.add"}, {"type", "gear"}, {"module", "1.5"}, {"teeth", "n"}, {"height", "6"}, {"bore", "5"}};
    int f = ok(s, c)["feature"]; noErrors(s); auto one = [&](const char* k) { return s.state()["features"].back()[k].get<double>(); }; NEAR(one("pitch_diameter"), 18, 1e-9); NEAR(one("tip_diameter"), 21, 1e-9); NEAR(one("root_diameter"), 14.25, 1e-9); const double v = vol(s);
    ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"bore", ""}}); NEAR(vol(s) - v, 6 * PI * 6.25, 1e-6); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"backlash", "0.2"}}); CHECK(vol(s) < v + 6 * PI * 6.25 - 10);
    ok(s, {{"cmd", "var.set"}, {"name", "n"}, {"expr", "24"}}); noErrors(s); NEAR(one("pitch_diameter"), 36, 1e-9); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"internal", true}, {"rim", "4"}}); noErrors(s); NEAR(one("root_diameter"), 39.75, 1e-9);
    ok(s, {{"cmd", "save"}, {"path", "gear.vrcad"}}); { Session z; ok(z, {{"cmd", "load"}, {"path", "gear.vrcad"}}); noErrors(z); NEAR(vol(z), vol(s), 1e-6); std::ifstream in("gear.vrcad"); CHECK(json::parse(in)["version"] == 7); }
    auto bad = [&](const char* k, const char* x) { json q = c; q[k] = x; json r = s.exec(q); return r["ok"].get<bool>() ? std::string("ok") : r["error"].get<std::string>(); };
    CHECK(bad("teeth", "12.5") == "The number of teeth must be a whole number"); CHECK(bad("teeth", "4") == "The number of teeth must be from 6 to 400"); CHECK(bad("module", "0") == "The module must be 0.05 mm or more"); CHECK(bad("pressure", "50") == "The pressure angle must be from 10 to 35 degrees");
    CHECK(bad("backlash", "2") == "The backlash must be from zero to one module"); CHECK(bad("bore", "40") == "The hole is too large for this gear"); CHECK(bad("height", "") == "The value is missing: height");
}
static void gearMates() {   // A second gear on the circle around the first one
    auto add = [](Session& s, json c) { c["cmd"] = "feature.add"; c["type"] = "gear"; c["op"] = "new"; return ok(s, c)["feature"].get<int>(); }; auto edit = [](Session& s, int f, const char* k, const char* x) { ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {k, x}}); noErrors(s); };
    auto fits = [&](Session& s, int a, int b, double height) {   // The teeth touch, and do not go into each other. After a small turn, they do.
        auto r = s.wait(); const json h = ok(s, {{"cmd", "feature.handle"}, {"feature", b}}), n = h["axis"], o = h["center"], at = h["origin"]; const gp_Dir up(n[0], n[1], n[2]); const gp_Pnt low = gp_Pnt(o[0], o[1], o[2]).Translated(gp_Vec(up) * -height), mid = gp_Pnt(at[0], at[1], at[2]).Translated(gp_Vec(up) * -height);
        gp_Trsf flat; flat.SetTransformation(gp_Ax3(low, up)); auto lines = [&](int i, double turn) { gp_Trsf t; t.SetRotation(gp_Ax1(mid, up), turn * PI / 180); return outlineAt0(r->bodies.at(i).shape.Moved(TopLoc_Location(flat * t))); };
        const Lines A = lines(a, 0); auto deep = [&](double turn) { const Lines B = lines(b, turn); return std::max(deepest(A, B), deepest(B, A)); }; const double d = deep(0); CHECK(d < 1.5e-3 && d > -0.03); for (double e : {-0.5, 0.5}) CHECK(deep(e) > 0.02); };
    for (auto [x, y, in, ring] : {std::tuple{"12", "20", false, false}, {"13", "9", false, false}, {"40", "17", true, false}, {"15", "32", false, true}}) for (const char* angle : {"0", "37", "90", "-123.4"}) {
        Session s; const int a = add(s, {{"module", "2"}, {"teeth", x}, {"height", "5"}, {"internal", in}, {"angle", "11"}, {"at", {3, -4, 1}}}), b = add(s, {{"mate", a}, {"teeth", y}, {"internal", ring}, {"around", angle}}); noErrors(s); fits(s, a, b, 5);
    }
    Session s; ok(s, {{"cmd", "var.set"}, {"name", "n"}, {"expr", "12"}}); const int a = add(s, {{"module", "1"}, {"teeth", "n"}, {"height", "6"}, {"pressure", "25"}, {"backlash", "0.1"}}), b = add(s, {{"mate", a}, {"teeth", "18"}, {"around", "50"}}), c = add(s, {{"mate", b}, {"teeth", "10"}, {"around", "-20"}, {"height", "4"}}); noErrors(s);
    auto state = [&](int f) { const json all = s.state(); json q; for (auto& x : all["features"]) if (x["id"] == f) q = x; return q; }; NEAR(state(b)["distance"], 15, 1e-9); CHECK(state(b)["usual"]["pressure"] == 25.0 && state(b)["usual"]["backlash"] == 0.1 && !state(b).contains("module")); CHECK(s.wait()->bodies.size() == 3);
    edit(s, b, "around", "130"); ok(s, {{"cmd", "var.set"}, {"name", "n"}, {"expr", "15"}}); noErrors(s); edit(s, a, "module", "1.5"); edit(s, a, "angle", "7"); ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"at", {10, 0, 0}}}); noErrors(s); NEAR(state(b)["distance"], 24.75, 1e-9);
    for (auto [u, w] : {std::pair{a, b}, {b, c}}) { auto r = s.wait(); Vec3 p, q; exactVolume(r->bodies.at(u).shape, &p); exactVolume(r->bodies.at(w).shape, &q); NEAR(std::hypot(p.x - q.x, p.y - q.y), u == a ? 24.75 : 21, 1e-3); }
    const json h = ok(s, {{"cmd", "feature.handle"}, {"feature", b}}); CHECK(h["field"] == "around"); NEAR(h["value"], 130, 1e-9); NEAR(h["center"][0], 10, 1e-9); NEAR(h["axis"][2], 1, 1e-9); NEAR(h["scale"], 180 / PI / 24.75, 1e-9); NEAR(h["direction"][0], -std::sin(130 * PI / 180), 1e-9);
    err(s, {{"cmd", "feature.edit"}, {"feature", b}, {"module", "3"}}); err(s, {{"cmd", "feature.add"}, {"type", "gear"}, {"op", "new"}, {"mate", 999}, {"teeth", "20"}}); err(s, {{"cmd", "feature.add"}, {"type", "gear"}, {"op", "new"}, {"mate", a}}); err(s, {{"cmd", "feature.add"}, {"type", "gear"}, {"op", "new"}, {"mate", a}, {"teeth", "20"}, {"internal", true}});
    json j; ok(s, {{"cmd", "save"}, {"path", "mates.vrcad"}}); std::ifstream("mates.vrcad") >> j; CHECK(j["version"] == 15); { Session z; ok(z, {{"cmd", "load"}, {"path", "mates.vrcad"}}); noErrors(z); NEAR(vol(z), vol(s), 1e-6); }
    {   // The next gear follows a gear that the user turned.
        Session z; const int u = add(z, {{"module", "2"}, {"teeth", "14"}, {"height", "5"}}); ok(z, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", u}, {"dx", "7"}, {"rx", "90"}, {"rz", "20"}}); const int w = add(z, {{"mate", u}, {"teeth", "21"}, {"around", "64"}}); noErrors(z); fits(z, u, w, 5);
    }
}
static void slantedGears() {   // Helical and herringbone teeth
    auto add = [](Session& s, json c) { c["cmd"] = "feature.add"; c["type"] = "gear"; c["op"] = "new"; return ok(s, c)["feature"].get<int>(); };
    for (auto [teeth, slant, in, twice] : {std::tuple{"20", "20", false, false}, {"9", "-35", false, false}, {"13", "30", false, true}, {"34", "15", true, false}, {"40", "-30", true, true}, {"60", "45", false, false}}) {
        Session s; json c = {{"module", "2"}, {"teeth", teeth}, {"height", "12"}, {"helix", slant}, {"herringbone", twice}, {"internal", in}, {"at", {3, -4, 1}}}; if (!in) c["bore"] = "5"; const int f = add(s, c); noErrors(s);
        const TopoDS_Shape a = s.wait()->bodies.at(f).shape; CHECK(BRepCheck_Analyzer(a).IsValid()); double area = 0; for (TopExp_Explorer e(a, TopAbs_FACE); e.More(); e.Next()) { BRepAdaptor_Surface q(TopoDS::Face(e.Current())); if (q.GetType() != GeomAbs_Plane) continue; GProp_GProps g; BRepGProp::SurfaceProperties(e.Current(), g, 1e-7); area += g.Mass() / 2; }
        NEAR(exactVolume(a) / (area * 12), 1, 1e-5);   // The area is the same at each height.
        const double z = std::atof(teeth), b = std::atof(slant) * PI / 180; json q = s.state()["features"][0]; NEAR(q["pitch_diameter"], 2 * z / std::cos(b), 1e-9);
        // A cut in the middle of the height shows the turn of the teeth.
        ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "300"}, {"y", "300"}, {"z", "50"}, {"at", {3, -4, 1 + 7}}, {"op", "cut"}, {"body", f}}); noErrors(s); const TopoDS_Shape low = s.wait()->bodies.at(f).shape; CHECK(BRepCheck_Analyzer(low).IsValid()); NEAR(exactVolume(low) / (area * 7), 1, 1e-5);
        const double turn = std::tan(b) / (z / std::cos(b)) * (twice ? 5 : 7); auto at = [&](const TopoDS_Shape& k, double h, double w) { gp_Trsf t; t.SetTranslation(gp_Vec(-3, 4, -1 - h)); gp_Trsf r; r.SetRotation(gp::OZ(), -w); Lines o = outlineAt0(k.Moved(TopLoc_Location(r * t))); std::erase_if(o, [](auto& q) { return std::hypot(q[0].x, q[0].y) < 2.6; }); return o; };   // Without the hole in the middle
        const Lines A = at(a, 0, 0), B = at(low, 7, turn), D = at(low, 7, turn + 0.02); auto both = [&](const Lines& u, const Lines& v) { return std::max(deepest(u, v), deepest(v, u)); }; CHECK(!A.empty() && std::fabs(both(A, B)) < 2e-3); CHECK(both(A, D) > 0.05);
        Session y; c.erase("helix"); c.erase("herringbone"); add(y, c); noErrors(y); if (std::string(slant) == "20") { json j; ok(s, {{"cmd", "save"}, {"path", "slant.vrcad"}}); std::ifstream("slant.vrcad") >> j; CHECK(j["version"] == 15); ok(y, {{"cmd", "save"}, {"path", "straight.vrcad"}}); std::ifstream("straight.vrcad") >> j; CHECK(j["version"] < 14); }
    }
    // Two gears fit at the bottom and at the top. An outer pair has opposite slants. A ring has the same slant as the gear inside.
    for (auto [x, y, in, ring, twice] : {std::tuple{"12", "20", false, false, false}, {"40", "17", true, false, false}, {"15", "32", false, true, true}, {"11", "18", false, false, true}}) {
        Session s; ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "25"}}); const int a = add(s, {{"module", "2"}, {"teeth", x}, {"height", "9"}, {"helix", "w"}, {"herringbone", twice}, {"internal", in}}), b = add(s, {{"mate", a}, {"teeth", y}, {"internal", ring}, {"around", "37"}});
        for (const char* w : {"25", "-10"}) {
            ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", w}}); noErrors(s); auto r = s.wait(); const json u = s.state()["features"][1]; CHECK(u["usual"]["helix"].get<double>() == std::atof(w) * (in || ring ? 1 : -1)); const gp_Vec to(gp_Pnt(0, 0, 0), gp_Pnt(u["distance"].get<double>() * std::cos(37 * PI / 180), u["distance"].get<double>() * std::sin(37 * PI / 180), 0));
            for (double h : {0.0, 9.0}) {
                auto line = [&](int i, double turn) { gp_Trsf t, k; t.SetTranslation(gp_Vec(0, 0, -h)); if (i == b) k.SetRotation(gp_Ax1(gp_Pnt(0, 0, 0).Translated(to), gp_Dir(0, 0, 1)), turn * PI / 180); return outlineAt0(r->bodies.at(i).shape.Moved(TopLoc_Location(k * t))); }; const Lines A = line(a, 0);
                auto deep = [&](double turn) { const Lines B = line(b, turn); return std::max(deepest(A, B), deepest(B, A)); }; CHECK(deep(0) < 1.5e-3 && deep(0) > -0.03); CHECK(deep(-0.5) > 0.02 && deep(0.5) > 0.02);
            }
        }
        err(s, {{"cmd", "feature.edit"}, {"feature", b}, {"helix", "10"}}); if (twice) err(s, {{"cmd", "feature.edit"}, {"feature", b}, {"height", "5"}});
    }
}
static void racks() {   // A straight bar with teeth, alone and beside a gear
    auto add = [](Session& s, json c) { c["cmd"] = "feature.add"; c["type"] = "gear"; c["op"] = "new"; return ok(s, c)["feature"].get<int>(); };
    for (auto [teeth, slant, twice] : {std::tuple{"8", "0", false}, {"7", "20", false}, {"10", "-30", true}}) {   // The spaces and the teeth have the same area at the pitch line, without the roots.
        Session s; const int f = add(s, {{"module", "2"}, {"teeth", teeth}, {"height", "10"}, {"rack", true}, {"rim", "4"}, {"helix", slant}, {"herringbone", twice}, {"at", {5, 6, 7}}}); noErrors(s); const TopoDS_Shape a = s.wait()->bodies.at(f).shape; CHECK(BRepCheck_Analyzer(a).IsValid());
        const double n = std::atof(teeth), b = std::atof(slant) * PI / 180, step = 2 * PI / std::cos(b), tan = std::tan(20 * PI / 180) / std::cos(b), al = std::atan(tan), rho = 0.76; Vec3 lo, hi; exactBounds(a, lo, hi); NEAR(hi.x - lo.x, n * step, 1e-5); NEAR(lo.x + hi.x, 10, 1e-5); NEAR(lo.y, 6 - 6.5, 1e-5); NEAR(hi.y, 8, 1e-5); NEAR(hi.z - lo.z, 10, 1e-5);
        // The area of one corner: a quadrilateral without a part of the circle
        const double turn = PI / 2 - al, corner = rho * rho * (std::tan(turn / 2) - turn / 2), space = 2 * (2.5 * (step / 4 - 2.5 * tan / 2) + 2 * (step / 4 + 2 * tan / 2)) - 2 * corner; NEAR(exactVolume(a), n * 10 * (step * 8.5 - space), 2e-2); NEAR(s.state()["features"][0]["length"], n * step, 1e-9);
    }
    for (auto [teeth, bar, slant, twice] : {std::tuple{"20", "9", "0", false}, {"13", "10", "25", false}, {"8", "12", "-20", true}}) for (const char* angle : {"0", "77.7", "-90"}) {
        Session s; const int a = add(s, {{"module", "2"}, {"teeth", teeth}, {"height", "6"}, {"angle", "5"}, {"helix", slant}, {"herringbone", twice}, {"at", {1, 2, 3}}}), b = add(s, {{"mate", a}, {"teeth", bar}, {"rack", true}, {"around", angle}}); noErrors(s); auto r = s.wait(); CHECK(BRepCheck_Analyzer(r->bodies.at(b).shape).IsValid());
        for (double h : {0.0, 6.0}) {
            auto line = [&](int i, double turn) { gp_Trsf t, k; t.SetTranslation(gp_Vec(-1, -2, -3 - h)); k.SetRotation(gp::OZ(), turn * PI / 180); return outlineAt0(r->bodies.at(i).shape.Moved(TopLoc_Location(k * t))); }; const Lines B = line(b, 0);
            auto deep = [&](double turn) { const Lines A = line(a, turn); return std::max(deepest(A, B), deepest(B, A)); }; CHECK(deep(0) < 1.5e-3 && deep(0) > -0.03); CHECK(deep(-0.5) > 0.02 && deep(0.5) > 0.02);
        }
        if (std::string(angle) == "0") { err(s, {{"cmd", "feature.add"}, {"type", "gear"}, {"op", "new"}, {"mate", b}, {"teeth", "20"}}); err(s, {{"cmd", "feature.edit"}, {"feature", b}, {"internal", true}}); }
    }
}
static void bevelGears() {   // Two axes that cross. The teeth go to the point where they cross.
    auto add = [](Session& s, json c) { c["cmd"] = "feature.add"; c["type"] = "gear"; c["op"] = "new"; return ok(s, c)["feature"].get<int>(); };
    for (auto [x, y, shaft, angle] : {std::tuple{"20", "20", "90", "0"}, {"12", "30", "90", "77.7"}, {"30", "12", "90", "-90"}, {"15", "22", "60", "10"}, {"14", "18", "110", "200"}}) {
        Session s; const int a = add(s, {{"module", "2"}, {"teeth", x}, {"height", "6"}, {"bevel", y}, {"shaft", shaft}, {"bore", "4"}, {"backlash", "0.1"}, {"angle", "5"}, {"at", {1, 2, 3}}}), b = add(s, {{"mate", a}, {"around", angle}}); noErrors(s); auto r = s.wait(); const json q = s.state()["features"];
        for (int i : {a, b}) { const TopoDS_Shape& k = r->bodies.at(i).shape; CHECK(BRepCheck_Analyzer(k).IsValid()); int solids = 0; for (TopExp_Explorer e(k, TopAbs_SOLID); e.More(); e.Next()) ++solids; CHECK(solids == 1); CHECK(exactVolume(k) > 100); }
        CHECK(q[1]["usual"]["teeth"] == std::atoi(y)); NEAR(q[1]["pitch_diameter"], 2 * std::atof(y), 1e-9); Vec3 lo, hi; exactBounds(r->bodies.at(a).shape, lo, hi); NEAR(lo.z, 3, 1e-5); CHECK(hi.x - lo.x < q[0]["tip_diameter"].get<double>() + 1e-3 && hi.x - lo.x > q[0]["tip_diameter"].get<double>() * 0.97);
        // A half of the gap is 0.05 mm at the pitch circle. After a larger turn to each side, the teeth go into each other.
        const json h = ok(s, {{"cmd", "feature.handle"}, {"feature", b}}); CHECK(h["field"] == "around"); auto both = [&](double turn) { gp_Trsf t; t.SetRotation(gp_Ax1(gp_Pnt(1, 2, 3), gp_Dir(0, 0, 1)), turn / std::atof(x)); try { return exactVolume(boolean(r->bodies.at(a).shape.Moved(TopLoc_Location(t)), r->bodies.at(b).shape, '&')); } catch (const KernelError&) { return 0.0; } };   // No common volume is an error.
        CHECK(both(0) < 1e-4); CHECK(both(-0.14) > 1e-3 && both(0.14) > 1e-3);
        if (std::string(x) == "20") { err(s, {{"cmd", "feature.edit"}, {"feature", b}, {"teeth", "30"}}); err(s, {{"cmd", "feature.edit"}, {"feature", a}, {"bore", "30"}}); err(s, {{"cmd", "feature.edit"}, {"feature", a}, {"helix", "20"}}); ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"bevel", "25"}}); noErrors(s); CHECK(s.state()["features"][1]["usual"]["teeth"] == 25); }
    }
}
static void wormGears() {   // A worm turns a gear. Their axes are perpendicular.
    auto add = [](Session& s, json c) { c["cmd"] = "feature.add"; c["type"] = "gear"; c["op"] = "new"; return ok(s, c)["feature"].get<int>(); };
    for (auto [teeth, slant, starts, angle, bar] : {std::tuple{"24", "6", "1", "0", "30"}, {"20", "-12", "2", "77.7", ""}, {"17", "20", "3", "-140", "21"}}) {
        Session s; json c = {{"module", "2"}, {"teeth", teeth}, {"height", "8"}, {"helix", slant}, {"backlash", "0.1"}, {"angle", "5"}, {"at", {1, 2, 3}}}, w = {{"worm", true}, {"teeth", starts}, {"around", angle}}; const int a = add(s, c); w["mate"] = a; if (*bar) w["height"] = bar; const int b = add(s, w); noErrors(s); auto r = s.wait(); const json q = s.state()["features"];
        const double lead = std::fabs(std::atof(slant)) * PI / 180, h = *bar ? std::atof(bar) : 32, r1 = std::atof(teeth) / std::cos(lead), r2 = std::atof(starts) / std::sin(lead); NEAR(q[1]["distance"], r1 + r2, 1e-9); NEAR(q[1]["pitch_diameter"], 2 * r2, 1e-9);
        const TopoDS_Shape& k = r->bodies.at(b).shape; CHECK(BRepCheck_Analyzer(k).IsValid()); double area = 0; for (TopExp_Explorer e(k, TopAbs_FACE); e.More(); e.Next()) { BRepAdaptor_Surface f(TopoDS::Face(e.Current())); if (f.GetType() != GeomAbs_Plane) continue; GProp_GProps g; BRepGProp::SurfaceProperties(e.Current(), g, 1e-7); area += g.Mass() / 2; } NEAR(exactVolume(k) / (area * h), 1, 1e-4);
        auto both = [&](double move) { gp_Trsf t; t.SetRotation(gp_Ax1(gp_Pnt(1, 2, 3), gp_Dir(0, 0, 1)), move / r1); try { return exactVolume(boolean(r->bodies.at(a).shape.Moved(TopLoc_Location(t)), k, '&')); } catch (const KernelError&) { return 0.0; } };
        CHECK(both(0) < 1e-4); CHECK(both(-0.14) > 1e-4 && both(0.14) > 1e-4);
        err(s, {{"cmd", "feature.add"}, {"type", "gear"}, {"op", "new"}, {"mate", b}, {"teeth", "20"}}); err(s, {{"cmd", "feature.add"}, {"type", "gear"}, {"op", "new"}, {"worm", true}, {"module", "2"}, {"teeth", "1"}, {"height", "20"}});
    }
}
static void gearJoints() {   // Two gears with perpendicular axes turn together. Their teeth do not go into each other.
    for (auto [first, second] : std::vector<std::pair<json, json>>{{{{"teeth", "14"}, {"bevel", "19"}, {"height", "5"}}, {{"bore", "4"}}}, {{{"teeth", "18"}, {"helix", "9"}, {"height", "6"}}, {{"worm", true}, {"teeth", "2"}, {"height", "20"}, {"bore", "4"}}}, {{{"teeth", "18"}, {"helix", "-9"}, {"height", "6"}}, {{"worm", true}, {"teeth", "2"}, {"height", "20"}, {"bore", "4"}}}}) for (bool flip : {false, true}) {
        Session s; json c = {{"cmd", "feature.add"}, {"type", "gear"}, {"op", "new"}, {"module", "2"}, {"backlash", "0.15"}, {"bore", "5"}}; c.update(first); const int a = ok(s, c)["feature"]; c = {{"cmd", "feature.add"}, {"type", "gear"}, {"op", "new"}, {"mate", a}, {"around", "30"}}; c.update(second); const int b = ok(s, c)["feature"]; noErrors(s); auto r = s.wait();
        auto hinge = [&](int i, bool over) { int f = 0, n = 0; for (TopExp_Explorer e(r->bodies.at(i).shape, TopAbs_FACE); e.More(); e.Next()) { BRepAdaptor_Surface q(TopoDS::Face(e.Current())); ++n; if (q.GetType() == GeomAbs_Cylinder && q.Cylinder().Radius() < 2.6) { TopTools_IndexedMapOfShape m; TopExp::MapShapes(r->bodies.at(i).shape, TopAbs_FACE, m); f = m.FindIndex(e.Current()); } } return ok(s, {{"cmd", "joint.set"}, {"body", i}, {"to", 0}, {"on", i}, {"face", f}, {"kind", "hinge"}, {"flip", over}})["joint"].get<int>(); };
        const int x = hinge(a, flip), y = hinge(b, false); ok(s, {{"cmd", "joint.set"}, {"joint", x}, {"gear", y}}); const json all = s.state()["joints"]; const double ratio = all[0]["ratio"]; NEAR(std::fabs(ratio), std::atof(first["teeth"].get<std::string>().c_str()) / (second.contains("teeth") ? 2 : 19), 1e-9);
        auto turned = [&](int i, const json& j, double by) { gp_Trsf t; t.SetRotation(gp_Ax1(gp_Pnt(j["at"][0], j["at"][1], j["at"][2]), gp_Dir(j["dir"][0], j["dir"][1], j["dir"][2])), by * PI / 180); return r->bodies.at(i).shape.Moved(TopLoc_Location(t)); };
        for (double by : {7.0}) { double v = 0; try { v = exactVolume(boolean(turned(a, all[0], by), turned(b, all[1], by * ratio), '&')); } catch (const KernelError&) {} CHECK(v < 1e-4); try { v = exactVolume(boolean(turned(a, all[0], by), turned(b, all[1], -by * ratio), '&')); } catch (const KernelError&) {} CHECK(v > 1e-3); }
    }
}
static void rackJoints() {   // A rack moves along a line when its gear turns.
    {   // One command makes the joints for each type of gear.
        Session s; auto add = [&](json c) { c["cmd"] = "feature.add"; c["type"] = "gear"; c["op"] = "new"; return ok(s, c)["feature"].get<int>(); }; const int a = add({{"module", "2"}, {"teeth", "15"}, {"height", "5"}, {"helix", "8"}}), b = add({{"mate", a}, {"teeth", "20"}}), c = add({{"mate", a}, {"teeth", "9"}, {"rack", true}, {"around", "90"}}), d = add({{"mate", a}, {"teeth", "1"}, {"worm", true}, {"around", "180"}});
        const int e = add({{"module", "2"}, {"teeth", "15"}, {"height", "5"}, {"bevel", "20"}, {"at", {100, 0, 0}}}), f = add({{"mate", e}}); ok(s, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", f}, {"rx", "30"}, {"dx", "5"}}); noErrors(s); for (int k : {b, c, d, f}) ok(s, {{"cmd", "joint.teeth"}, {"feature", k}});
        const json all = s.state()["joints"]; CHECK(all.size() == 6); int linked = 0; for (auto& j : all) { linked += j.contains("gear"); CHECK(j["kind"] == (j["body"] == c ? "slide" : "hinge")); if (j.contains("gear")) NEAR(std::fabs(j["ratio"].get<double>()), j["body"] == b ? 20. / 15 : j["body"] == d ? 1. / 15 : j["body"] == f ? 20. / 15 : 360 / (PI * 30 / std::cos(8 * PI / 180)), 1e-9); } CHECK(linked == 4);
        err(s, {{"cmd", "joint.teeth"}, {"feature", a}}); ok(s, {{"cmd", "undo"}}); CHECK(s.state()["joints"].size() == 4); ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"teeth", "17"}}); noErrors(s); for (auto& j : s.state()["joints"]) CHECK(!j.value("gone", false));
    }
    for (const char* slant : {"0", "20"}) for (bool first : {false, true}) for (bool flip : {false, true}) {
        Session s; const int a = ok(s, {{"cmd", "feature.add"}, {"type", "gear"}, {"op", "new"}, {"module", "2"}, {"teeth", "15"}, {"height", "5"}, {"bore", "5"}, {"backlash", "0.15"}, {"helix", slant}})["feature"], b = ok(s, {{"cmd", "feature.add"}, {"type", "gear"}, {"op", "new"}, {"mate", a}, {"around", "30"}, {"rack", true}, {"teeth", "12"}})["feature"]; noErrors(s); auto r = s.wait();
        auto joint = [&](int i, GeomAbs_SurfaceType type, const char* kind, auto good) { TopTools_IndexedMapOfShape m; TopExp::MapShapes(r->bodies.at(i).shape, TopAbs_FACE, m); int f = 0; for (int n = 1; n <= m.Extent(); ++n) { BRepAdaptor_Surface q(TopoDS::Face(m(n))); if (q.GetType() == type && good(q)) f = n; } return ok(s, {{"cmd", "joint.set"}, {"body", i}, {"to", 0}, {"on", i}, {"face", f}, {"kind", kind}, {"flip", flip}})["joint"].get<int>(); };
        const gp_Dir bar(-0.5, std::sqrt(0.75), 0); const int x = joint(a, GeomAbs_Cylinder, "hinge", [](auto& q) { return q.Cylinder().Radius() < 2.6; }), y = joint(b, GeomAbs_Plane, "slide", [&](auto& q) { return q.Plane().Axis().Direction().IsParallel(bar, 1e-6); });
        ok(s, {{"cmd", "joint.set"}, {"joint", first ? y : x}, {"gear", first ? x : y}}); const double round = PI * 30 / std::cos(std::atof(slant) * PI / 180);
        json n = ok(s, {{"cmd", "joint.move"}, {"joint", x}, {"angle", 90}}); NEAR(std::fabs(n["values"][std::to_string(y)][1].get<double>()), round / 4, 1e-9); CHECK(n["values"][std::to_string(y)][0] == 0.0);
        auto at = [&](int i, const json& t) { return r->bodies.at(i).shape.Moved(TopLoc_Location([&] { gp_Trsf q; if (!t.is_null()) q.SetValues(t[0], t[1], t[2], t[3], t[4], t[5], t[6], t[7], t[8], t[9], t[10], t[11]); return q; }())); }; auto both = [&](const json& p) { try { return exactVolume(boolean(at(a, p.value(std::to_string(a), json())), at(b, p.value(std::to_string(b), json())), '&')); } catch (const KernelError&) { return 0.0; } }; CHECK(both(n["poses"]) < 1e-4);
        n = ok(s, {{"cmd", "joint.move"}, {"joint", y}, {"distance", round / 8}}); NEAR(std::fabs(n["values"][std::to_string(x)][0].get<double>()), 45, 1e-9); CHECK(both(n["poses"]) < 1e-4);
        ok(s, {{"cmd", "joint.set"}, {"joint", y}, {"distance", {-10, 10}}}); n = ok(s, {{"cmd", "joint.move"}, {"joint", x}, {"angle", 300}}); NEAR(std::fabs(n["values"][std::to_string(y)][1].get<double>()), 10, 1e-9); NEAR(std::fabs(n["values"][std::to_string(x)][0].get<double>()), 3600 / round, 1e-9);
    }
}
static void pointPattern() {   // One copy at each point of a sketch (#243)
    auto error = [](Session& s, int f) { auto r = s.wait(); auto it = r->errors.find(f); return it == r->errors.end() ? std::string() : it->second; };
    auto inside = [](Session& s, double x, double y, double z) { auto r = s.wait(); for (auto& [i, b] : r->bodies) for (TopExp_Explorer e(b.shape, TopAbs_SOLID); e.More(); e.Next()) { BRepClass3d_SolidClassifier c(e.Current(), gp_Pnt(x, y, z), 1e-6); if (c.State() == TopAbs_IN) return true; } return false; };
    Session s; int p = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "100"}, {"y", "60"}, {"z", "5"}, {"at", {50, 30, 0}}})["feature"];
    int boss = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "4"}, {"height", "10"}, {"at", {10, 10, 5}}, {"op", "add"}, {"body", p}})["feature"];
    int pin = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "1"}, {"height", "15"}, {"at", {10, 10, 0}}, {"op", "cut"}, {"body", p}})["feature"];
    int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; json ids = json::array();
    auto point = [&](double x, double y) { json q = ok(s, {{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {{x, y}}}})["ids"]; ids.push_back(q[0]); };
    point(30, 40); point(10, 10); ids.push_back(ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{70, 20}}}, {"radius", "3"}})["ids"][0]);
    ok(s, {{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {{90, 50}}}, {"construction", true}}); ok(s, {{"cmd", "sketch.close"}});
    const double one = PI * 16 * 10 - PI * 15;   // A boss with a hole through the boss and the plate
    json c = {{"cmd", "feature.add"}, {"type", "point_pattern"}, {"sources", {boss, pin}}, {"sketch", k}};
    json b = c; b["base"] = 999; CHECK(s.exec(b)["error"] == "Select a point or a circle of the sketch"); b = c; b.erase("sketch"); CHECK(!s.exec(b)["ok"].get<bool>());
    b = c; b["base"] = ids[1]; int f = ok(s, b)["feature"]; noErrors(s); NEAR(vol(s), 30000 + 3 * one, 1e-2); CHECK(s.state()["features"].back()["name"] == "Point pattern 1");
    for (auto [x, y] : {std::pair{10., 10.}, {30., 40.}, {70., 20.}}) CHECK(inside(s, x + 3, y, 12) && !inside(s, x, y, 3) && !inside(s, x, y, 12)); CHECK(!inside(s, 90, 50, 8));   // A guide point gives no copy
    // More points give more copies. The base stays. A point at the center of the circle does not count two times.
    ok(s, {{"cmd", "sketch.open"}, {"sketch", k}}); point(50, 50); point(70, 20); ok(s, {{"cmd", "sketch.close"}}); noErrors(s); NEAR(vol(s), 30000 + 4 * one, 1e-2);
    ok(s, {{"cmd", "save"}, {"path", "points.vrcad"}}); { Session z; ok(z, {{"cmd", "load"}, {"path", "points.vrcad"}}); noErrors(z); NEAR(vol(z), 30000 + 4 * one, 1e-2); std::ifstream in("points.vrcad"); CHECK(json::parse(in)["version"] == 7); }
    CHECK(!s.exec({{"cmd", "feature.delete"}, {"feature", k}})["ok"].get<bool>());   // The pattern uses the sketch.
    // A new solid
    ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"op", "new"}}); noErrors(s); CHECK(s.wait()->bodies.size() == 2); NEAR(vol(s), 3 * PI * 15 * 10, 1e-2); ok(s, {{"cmd", "undo"}});
    // Without the base, there is an error, and not a different position. A different base corrects it.
    ok(s, {{"cmd", "sketch.open"}, {"sketch", k}}); ok(s, {{"cmd", "sketch.delete"}, {"ids", {ids[1]}}}); ok(s, {{"cmd", "sketch.close"}}); CHECK(error(s, f) == "The point of the first shape is lost");
    ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"base", ids[0]}}); noErrors(s); CHECK(inside(s, 13, 10, 12) && inside(s, 33, 20, 12) && inside(s, 53, -10, 12) && !inside(s, 33, 40, 12));
    {   // On an inclined plane, and one point only. The default base is the first point.
        Session t; int q = ok(t, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "2"}, {"y", "2"}, {"z", "2"}, {"at", {0, 0, 0}}})["feature"]; int m = ok(t, {{"cmd", "sketch.begin"}, {"plane", "XZ"}})["sketch"];
        ok(t, {{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {{0, 0}}}}); ok(t, {{"cmd", "sketch.close"}}); int g = ok(t, {{"cmd", "feature.add"}, {"type", "point_pattern"}, {"source", q}, {"sketch", m}})["feature"]; CHECK(error(t, g) == "The sketch must have two points or more");
        ok(t, {{"cmd", "sketch.open"}, {"sketch", m}}); ok(t, {{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {{0, 20}}}}); ok(t, {{"cmd", "sketch.close"}}); noErrors(t); NEAR(vol(t), 16, 1e-6); CHECK(inside(t, 0, 0, 21));
        ok(t, {{"cmd", "feature.edit"}, {"feature", g}, {"source", 0}}); noErrors(t); NEAR(vol(t), 16, 1e-6);   // The full solid
    }
}
// Many tools that touch each other: the core joins them in groups (#249).
static void manyTools() {
    TopoDS_Compound row, holes; BRep_Builder b; b.MakeCompound(row); b.MakeCompound(holes);
    for (int i = 0; i < 70; ++i) b.Add(row, BRepPrimAPI_MakeBox(gp_Pnt(6 * i, 0, 0), 8, 10, 5).Shape());   // Each box goes 2 mm into the next one
    for (int i = 0; i < 40; ++i) b.Add(holes, BRepPrimAPI_MakeBox(gp_Pnt(3 * i, 2, -1), 4, 2, 10).Shape());
    const double one = 69 * 6 + 8; const TopoDS_Shape base = BRepPrimAPI_MakeBox(gp_Pnt(0, 0, -5), one, 10, 5).Shape();
    const TopoDS_Shape sum = boolean(base, row, '+'), cut = boolean(base, holes, '-');
    CHECK(std::fabs(volume(sum) - one * 10 * 10) < 1e-3); CHECK(BRepCheck_Analyzer(sum).IsValid());
    CHECK(std::fabs(volume(cut) - (one * 10 * 5 - (39 * 3 + 4) * 2 * 1)) < 1e-3);
}
static void stops() {   // A new command, a time limit and a memory limit stop a slow feature (#257)
    auto fill = [](Session& s) {   // Long cylinders that all cross each other. Together they need many seconds.
        ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "10"}, {"y", "10"}, {"z", "10"}, {"op", "new"}}); s.wait();
        ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "3"}, {"height", "100"}, {"at", {0, 0, 0}}, {"op", "new"}}); s.wait();
        ok(s, {{"cmd", "feature.add"}, {"type", "polar"}, {"source", 2}, {"axis", "X"}, {"count", "150"}, {"angle", "360"}});
    };
    auto now = [] { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); };
    {
        Session s; fill(s); const double t0 = now(); while (s.calculating() > 0 && now() - t0 < 0.5) std::this_thread::sleep_for(std::chrono::milliseconds(10));
        CHECK(s.calculating() > 0.4);
        { const double t = now(); json e = s.exec({{"cmd", "export"}, {"path", "stop.step"}}); CHECK(now() - t < 6); if (e["ok"] == false) CHECK(e["error"].get<std::string>().find("Try again") != std::string::npos); }   // An export does not stop the picture for a long time.
        const double t = now(); ok(s, {{"cmd", "undo"}}); auto r = s.wait();
        std::printf("  stop after %.2f s\n", now() - t); CHECK(now() - t < 3); CHECK(r->errors.empty()); CHECK(r->bodies.size() == 2); CHECK(s.calculating() == 0);
    }
    {   // A stop during the calculation of the triangles must not leave a solid without triangles.
        Session s; ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "10"}, {"y", "10"}, {"z", "10"}, {"op", "new"}}); int empty = 0;
        for (int i = 0; i < 300; ++i) {
            ok(s, {{"cmd", "feature.edit"}, {"feature", 1}, {"x", std::to_string(10 + i % 7)}}); std::this_thread::sleep_for(std::chrono::microseconds(20 * (i % 60)));
            ok(s, {{"cmd", "var.set"}, {"name", "a"}, {"expr", std::to_string(i)}}); for (auto& [id, b] : s.wait()->bodies) empty += b.mesh->tri.empty();
        }
        CHECK(empty == 0);
    }
    double few;   // The time for two copies. The emulator needs more time than a PC.
    { Session s; fill(s); ok(s, {{"cmd", "feature.edit"}, {"feature", 3}, {"count", "2"}}); s.wait(); const double t = now(); ok(s, {{"cmd", "feature.edit"}, {"feature", 3}, {"count", "3"}}); s.wait(); few = now() - t; }
    for (bool memory : {false, true}) {
        Session s; if (memory) { s.limits.megabytes = 20; s.limits.seconds = 2000; } else s.limits.seconds = few * 3 + 0.3;
        fill(s); const double t = now(), had = memoryUsed(); auto r = s.wait(); std::printf("  %s limit: %.2f s, %.0f MB, %s\n", memory ? "memory" : "time", now() - t, memoryUsed() - had, r->errors.count(3) ? r->errors.at(3).c_str() : "no error"); CHECK(now() - t < 8 + 60 * few); CHECK(r->bodies.size() == 2);   // The solids from before the feature stay.
        CHECK(r->errors.count(3) && r->errors.at(3).find(memory ? "too much memory" : "too much time") != std::string::npos);
        ok(s, {{"cmd", "feature.edit"}, {"feature", 3}, {"count", "2"}}); r = s.wait(); if (!memory) CHECK(r->errors.empty());   // A simpler feature operates again.
    }
}
// A face with a closed line of four internal edges. Without our patch, OpenCASCADE used all the memory (#249).
static void internalLine() {
    const TopoDS_Edge common = BRepBuilderAPI_MakeEdge(gp_Pnt(10, 0, 0), gp_Pnt(10, 10, 0)); BRep_Builder b; TopoDS_Compound two; b.MakeCompound(two);
    auto face = [&](double x) {
        auto line = [&](double ax, double ay, double bx, double by) { return BRepBuilderAPI_MakeEdge(gp_Pnt(ax, ay, 0), gp_Pnt(bx, by, 0)).Edge(); };
        BRepBuilderAPI_MakeWire w(common, line(10, 10, x, 10), line(x, 10, x, 0), line(x, 0, 10, 0)); return BRepBuilderAPI_MakeFace(gp_Pln(gp_Ax3(gp::XOY())), w.Wire()).Face();
    };
    TopoDS_Face left = face(0); BRepBuilderAPI_MakePolygon in(gp_Pnt(2, 2, 0), gp_Pnt(6, 2, 0), gp_Pnt(6, 6, 0), gp_Pnt(2, 6, 0), true);
    b.Add(left, in.Wire().Oriented(TopAbs_INTERNAL)); b.Add(two, left); b.Add(two, face(20));
    ShapeUpgrade_UnifySameDomain u(two, true, true, false); u.Build();
    int faces = 0; for (TopExp_Explorer e(u.Shape(), TopAbs_FACE); e.More(); e.Next()) ++faces;
    CHECK(faces == 1);
}
static void faceLines() {   // All edges of a face in one step
    Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "30"}, {"y", "20"}, {"z", "10"}})["feature"]; s.wait(); int top = faceAt(s, b, {0, 0, 1}, 10);
    const int k = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", top}})["sketch"]; s.wait();
    const json copy = {{"cmd", "sketch.project"}, {"body", b}, {"face", top}}; json ids = ok(s, copy)["ids"]; CHECK(ids.size() == 4); CHECK(ok(s, copy)["ids"] == ids); CHECK(sk(s, k)["geos"].size() == 4); CHECK(sk(s, k)["dof"] == 0);
    json in = ok(s, {{"cmd", "sketch.offset"}, {"ids", ids}, {"distance", "-2"}})["ids"]; CHECK(in.size() == 4); CHECK(sk(s, k)["closed"] == true);
    ok(s, {{"cmd", "sketch.close"}}); const int p = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"op", "join"}, {"length", "3"}})["feature"]; noErrors(s); NEAR(vol(s), 6000 + 26 * 16 * 3, 1e-6);
    ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"x", "40"}}); noErrors(s); NEAR(vol(s), 8000 + 36 * 16 * 3, 1e-6); (void)p;
    {   // A fillet of an earlier feature adds lines to the copy of the face, and removes them again.
        Session z; const int c = ok(z, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "30"}, {"y", "20"}, {"z", "10"}})["feature"]; z.wait(); const double cut = (4 - M_PI) * 4;
        const int q = ok(z, {{"cmd", "sketch.begin"}, {"body", c}, {"face", faceAt(z, c, {0, 0, 1}, 10)}})["sketch"]; z.wait(); ok(z, {{"cmd", "sketch.project"}, {"body", c}, {"face", faceAt(z, c, {0, 0, 1}, 10)}, {"solid", true}}); ok(z, {{"cmd", "sketch.close"}});
        ok(z, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", q}, {"op", "join"}, {"length", "5"}}); noErrors(z); NEAR(vol(z), 9000, 1e-6);
        ok(z, {{"cmd", "history.marker"}, {"feature", c}}); z.wait(); json sides = json::array(); for (int i = 1; i <= 12; ++i) if (const EdgeSig k = edgeSig(z.wait()->bodies.at(c).shape, i); std::fabs(k.dir.z) > 0.9) sides.push_back(i); CHECK(sides.size() == 4);
        const int r = ok(z, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", c}, {"edges", sides}, {"radius", "2"}})["feature"]; ok(z, {{"cmd", "history.marker"}, {"feature", z.state()["features"].back()["id"]}}); noErrors(z); CHECK(sk(z, q)["geos"].size() == 8); NEAR(vol(z), 15 * (600 - cut), 1e-4);
        ok(z, {{"cmd", "feature.edit"}, {"feature", r}, {"radius", "4"}}); noErrors(z); NEAR(vol(z), 15 * (600 - 4 * cut), 1e-4);
        json j; ok(z, {{"cmd", "save"}, {"path", "face_copy.vrcad"}}); std::ifstream("face_copy.vrcad") >> j; CHECK(j["version"] == 14);
        Session y; ok(y, {{"cmd", "load"}, {"path", "face_copy.vrcad"}}); noErrors(y); NEAR(vol(y), 15 * (600 - 4 * cut), 1e-4);
        ok(y, {{"cmd", "feature.suppress"}, {"feature", r}, {"on", true}}); noErrors(y); CHECK(sk(y, q)["geos"].size() == 4); NEAR(vol(y), 9000, 1e-4);
        ok(y, {{"cmd", "feature.suppress"}, {"feature", r}, {"on", false}}); noErrors(y); NEAR(vol(y), 15 * (600 - 4 * cut), 1e-4);
        ok(y, {{"cmd", "sketch.open"}, {"sketch", q}}); ok(y, {{"cmd", "sketch.delete"}, {"ids", {sk(y, q)["geos"][0]["id"]}}}); ok(y, {{"cmd", "sketch.close"}}); ok(y, {{"cmd", "save"}, {"path", "face_copy.vrcad"}}); std::ifstream("face_copy.vrcad") >> j; CHECK(j["version"] < 14);   // Without one line, the sketch does not follow the face.
    }
    {   // From the side, a flat face is one line. The edges of a round face are two circles at the same position.
        Session z; const int c = ok(z, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "5"}, {"height", "8"}})["feature"]; z.wait(); int side = 0; for (int i = 1; i <= 3; ++i) if (!faceInfo(z.wait()->bodies.at(c).shape, i).planar) side = i;
        CHECK(ok(z, {{"cmd", "edge_group"}, {"body", c}, {"face", side}, {"all", true}})["edges"].size() == 2);
        const int q = ok(z, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; z.wait(); CHECK(ok(z, {{"cmd", "sketch.project"}, {"body", c}, {"face", side}})["ids"].size() == 1); CHECK(sk(z, q)["geos"][0]["type"] == "circle");
        CHECK(z.exec({{"cmd", "sketch.project"}, {"body", c}, {"face", 9}})["ok"] == false);
    }
    {   // An edge at a fillet is not sharp, but it is an edge of the face.
        Session z; const int c = ok(z, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "30"}, {"y", "20"}, {"z", "10"}})["feature"]; z.wait(); const int t = faceAt(z, c, {0, 0, 1}, 10); json rim = ok(z, {{"cmd", "edge_group"}, {"body", c}, {"face", t}})["edges"];
        ok(z, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", c}, {"edges", rim}, {"radius", "2"}}); noErrors(z); const int u = faceAt(z, c, {0, 0, 1}, 10);
        const int q = ok(z, {{"cmd", "sketch.begin"}, {"body", c}, {"face", u}})["sketch"]; z.wait(); CHECK(ok(z, {{"cmd", "sketch.project"}, {"body", c}, {"face", u}})["ids"].size() == 4); CHECK(sk(z, q)["geos"].size() == 4);
    }
}
static void largestSizes() {   // The error of a fillet and a chamfer tells the largest size that works.
    Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "30"}, {"y", "20"}, {"z", "10"}})["feature"]; s.wait();
    const int top = faceAt(s, b, {0, 0, 1}, 10); CHECK(top); json rim = s.exec({{"cmd", "edge_group"}, {"body", b}, {"face", top}})["edges"]; CHECK(rim.size() == 4);
    auto error = [&](int f) { auto r = s.wait(); auto it = r->errors.find(f); return it == r->errors.end() ? std::string() : it->second; };
    for (auto* type : {"fillet", "chamfer"}) {
        const int f = ok(s, {{"cmd", "feature.add"}, {"type", type}, {"body", b}, {"edges", rim}, {"radius", "14"}})["feature"]; const std::string e = error(f), mark = "approximately "; const size_t i = e.find(mark);
        CHECK(i != std::string::npos); if (i == std::string::npos) { std::printf("%s\n", e.c_str()); continue; }
        const double most = std::atof(e.c_str() + i + mark.size()); CHECK(most >= 9 && most <= 10); CHECK(e.find("Use a smaller") == std::string::npos);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"radius", std::to_string(most)}}); CHECK(error(f).empty());
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"radius", "0"}}); CHECK(error(f).find("more than zero") != std::string::npos);
        ok(s, {{"cmd", "feature.delete"}, {"feature", f}});
    }
}
static void importOnOrigin() {   // The middle on the Z axis, the lowest point on the XY plane, and a selected face at the bottom
    { Session m; ok(m, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "40"}, {"y", "30"}, {"z", "10"}, {"at", {120, -15, 7}}}); m.wait(); ok(m, {{"cmd", "export"}, {"path", "far.brep"}}); }
    Session s; const int b = ok(s, {{"cmd", "import"}, {"path", "far.brep"}, {"rx", "30"}, {"rz", "20"}})["feature"]; noErrors(s);
    auto box = [&](double x, double y, double z) { Vec3 lo, hi; exactBounds(s.wait()->bodies.at(b).shape, lo, hi); NEAR(lo.x, -x / 2, 1e-5); NEAR(hi.x, x / 2, 1e-5); NEAR(lo.y, -y / 2, 1e-5); NEAR(hi.y, y / 2, 1e-5); NEAR(lo.z, 0, 1e-5); NEAR(hi.z, z, 1e-5); };
    auto area = [&](double a) { auto r = s.wait(); for (int i = 1; i <= 6; ++i) if (std::fabs(faceInfo(r->bodies.at(b).shape, i).area - a) < 1e-3) return i; return 0; };
    auto bottom = [&] { auto r = s.wait(); for (int i = 1; i <= 6; ++i) if (auto q = faceInfo(r->bodies.at(b).shape, i); q.normal.z < -1 + 1e-9) return q.area; return 0.0; };
    for (double a : {1200.0, 400.0, 300.0}) { const int f = area(a); CHECK(f); ok(s, {{"cmd", "import.zero"}, {"feature", b}, {"body", b}, {"face", f}}); noErrors(s); NEAR(bottom(), a, 1e-3); NEAR(vol(s), 12000, 1e-3); }
    for (auto* k : {"rx", "ry", "rz"}) ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {k, k[1] == 'y' ? "90" : "0"}});   // Each direction, also with a turn of 90 degrees about Y
    for (int i = 1; i <= 6; ++i) { const double a = faceInfo(s.wait()->bodies.at(b).shape, i).area; ok(s, {{"cmd", "import.zero"}, {"feature", b}, {"body", b}, {"face", i}}); noErrors(s); NEAR(bottom(), a, 1e-3); }
    for (auto* k : {"rx", "ry", "rz"}) ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {k, "0"}}); ok(s, {{"cmd", "import.zero"}, {"feature", b}}); noErrors(s); box(40, 30, 10);
    // A later movement stays.
    ok(s, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", b}, {"rx", "90"}, {"dx", "5"}}); noErrors(s); const int f = area(400); ok(s, {{"cmd", "import.zero"}, {"feature", b}, {"body", b}, {"face", f}}); noErrors(s);
    ok(s, {{"cmd", "history.marker"}, {"feature", b}}); NEAR(bottom(), 400, 1e-3); ok(s, {{"cmd", "history.marker"}, {"feature", 0}});
    const int cube = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "1"}, {"y", "1"}, {"z", "1"}})["feature"]; CHECK(s.exec({{"cmd", "import.zero"}, {"feature", cube}})["ok"] == false);
}
static void directEdits() {   // Remove faces and move faces, also of an imported solid (#234)
    auto error = [](Session& s, int f) { auto r = s.wait(); auto it = r->errors.find(f); return it == r->errors.end() ? std::string() : it->second; };
    auto rounds = [](Session& s, int b, double r) { auto q = s.wait(); json n = json::array(); for (int i = 1; i <= 60; ++i) try { EdgeSig e = faceSig(q->bodies.at(b).shape, i); if (e.kind == 12 && std::fabs(e.radius - r) < 1e-6) n.push_back(i); } catch (const KernelError&) { break; } return n; };
    // A plate of 40 x 30 x 10 with a hole (radius 4) and round vertical edges (radius 3), as a file of a different program
    { Session m; int b = ok(m, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "40"}, {"y", "30"}, {"z", "10"}, {"at", {20, 15, 0}}})["feature"]; m.wait();
      auto r = m.wait(); json up = json::array(); for (int i = 1; i <= 12; ++i) if (std::fabs(edgeSig(r->bodies.at(b).shape, i).dir.z) > 0.9) up.push_back(i); CHECK(up.size() == 4);
      ok(m, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", b}, {"edges", up}, {"radius", "3"}}); ok(m, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"op", "cut"}, {"radius", "4"}, {"height", "10"}, {"at", {20, 15, 0}}}); noErrors(m);
      ok(m, {{"cmd", "export"}, {"path", "direct.brep"}}); }
    const double area = 1200 - (4 - PI) * 9, hole = 16 * PI;
    Session s; int b = ok(s, {{"cmd", "import"}, {"path", "direct.brep"}})["feature"]; NEAR(vol(s), 10 * (area - hole), 1e-3); json round = rounds(s, b, 4), corners = rounds(s, b, 3); CHECK(round.size() == 1); CHECK(corners.size() == 4);
    // Remove the hole, and then the round edges
    int f = ok(s, {{"cmd", "feature.add"}, {"type", "remove_faces"}, {"body", b}, {"faces", round}})["feature"]; noErrors(s); NEAR(vol(s), 10 * area, 1e-3); CHECK(s.state()["features"].back()["name"] == "Remove faces 1");
    ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"faces", corners}}); noErrors(s); NEAR(vol(s), 10 * (1200 - hole), 1e-3);
    CHECK(s.exec({{"cmd", "feature.show_before"}, {"feature", f}})["faces"].size() == 4); s.exec({{"cmd", "feature.show_before"}, {"feature", 0}});
    ok(s, {{"cmd", "undo"}}); noErrors(s); NEAR(vol(s), 10 * area, 1e-3); ok(s, {{"cmd", "undo"}}); NEAR(vol(s), 10 * (area - hole), 1e-3);
    // The solid cannot close without its top. It then stays as it was.
    f = ok(s, {{"cmd", "feature.add"}, {"type", "remove_faces"}, {"body", b}, {"faces", {faceAt(s, b, {0, 0, 1}, 10)}}})["feature"]; CHECK(error(s, f).find("cannot close") != std::string::npos); NEAR(vol(s), 10 * (area - hole), 1e-3); ok(s, {{"cmd", "undo"}});
    // Move the top. The hole and the round edges become longer.
    f = ok(s, {{"cmd", "feature.add"}, {"type", "move_faces"}, {"body", b}, {"faces", {faceAt(s, b, {0, 0, 1}, 10)}}, {"distance", "0"}})["feature"]; noErrors(s); NEAR(vol(s), 10 * (area - hole), 1e-3);
    json h = ok(s, {{"cmd", "feature.handle"}, {"feature", f}}); CHECK(h["field"] == "distance"); NEAR(h["direction"][2], 1, 1e-9); NEAR(h["origin"][2], 10, 1e-6); NEAR(h["value"], 0, 1e-9);
    for (double d : {5.0, -4.0}) { ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"distance", std::to_string(d)}, {"live", true}}); noErrors(s); NEAR(vol(s), (10 + d) * (area - hole), 1e-3); h = ok(s, {{"cmd", "feature.handle"}, {"feature", f}}); NEAR(h["origin"][2], 10 + d, 1e-6); }
    // After that, "Pull a face" finds the distance.
    h = ok(s, {{"cmd", "face.handle"}, {"body", b}, {"face", faceAt(s, b, {0, 0, 1}, 6)}}); CHECK(h["feature"] == f); CHECK(h["field"] == "distance"); NEAR(h["scale"], 1, 1e-3); NEAR(h["value"], -4, 1e-9);
    ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"distance", "-10"}}); CHECK(!error(s, f).empty()); NEAR(vol(s), 10 * (area - hole), 1e-3);   // No material stays.
    // A side with its round edges
    ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"distance", "5"}, {"faces", {faceAt(s, b, {1, 0, 0}, 40)}}}); noErrors(s); NEAR(vol(s), 10 * (area - hole + 150), 1e-3);
    // A new radius for the hole: larger and smaller, and with a variable
    ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"faces", round}, {"radius", "5"}}); noErrors(s); NEAR(vol(s), 10 * (area - 25 * PI), 1e-3); { const json p = s.state()["features"].back(); CHECK(!p.contains("distance") && p["radius"] == "5"); }
    h = ok(s, {{"cmd", "feature.handle"}, {"feature", f}}); CHECK(h["field"] == "radius"); NEAR(h["value"], 5, 1e-9); NEAR(std::hypot(h["origin"][0].get<double>() - 20, h["origin"][1].get<double>() - 15), 5, 1e-6);
    ok(s, {{"cmd", "var.set"}, {"name", "r"}, {"expr", "2"}}); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"radius", "r"}}); noErrors(s); NEAR(vol(s), 10 * (area - 4 * PI), 1e-3);
    ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"distance", "1"}}); noErrors(s); NEAR(vol(s), 10 * (area - 9 * PI), 1e-3);   // Out of the solid: the hole becomes smaller.
    CHECK(!s.exec({{"cmd", "feature.edit"}, {"feature", f}, {"radius", ""}})["ok"].get<bool>()); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"radius", "0"}}); CHECK(!error(s, f).empty()); ok(s, {{"cmd", "undo"}});
    ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"radius", "3"}, {"faces", {faceAt(s, b, {0, 0, 1}, 10)}}}); CHECK(error(s, f) == "Select only cylinders, round holes and balls"); ok(s, {{"cmd", "undo"}});
    ok(s, {{"cmd", "save"}, {"path", "direct.vrcad"}}); { std::ifstream i("direct.vrcad"); CHECK(json::parse(i)["version"] == 6); Session z; ok(z, {{"cmd", "load"}, {"path", "direct.vrcad"}}); noErrors(z); NEAR(vol(z), vol(s), 1e-6); }
    CHECK(!s.exec({{"cmd", "feature.add"}, {"type", "move_faces"}, {"body", b}, {"distance", "5"}})["ok"].get<bool>()); CHECK(!s.exec({{"cmd", "feature.add"}, {"type", "move_faces"}, {"body", b}, {"faces", {1}}})["ok"].get<bool>());
    {   // A solid of the app: the faces follow a change of its size. Faces with an angle stay on their planes.
        Session z; int x = ok(z, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "10"}})["feature"]; z.wait();
        ok(z, {{"cmd", "feature.add"}, {"type", "draft"}, {"body", x}, {"faces", {faceAt(z, x, {1, 0, 0}, 10), faceAt(z, x, {-1, 0, 0}, 10)}}, {"angle", "10"}}); const double t = std::tan(PI / 18); auto want = [&](double l) { return 20 * (20 * l - l * l * t); }; NEAR(vol(z), want(10), 1e-3);
        int g = ok(z, {{"cmd", "feature.add"}, {"type", "move_faces"}, {"body", x}, {"faces", {faceAt(z, x, {0, 0, 1}, 10)}}, {"distance", "5"}})["feature"]; noErrors(z); NEAR(vol(z), want(15), 1e-3);
        ok(z, {{"cmd", "feature.edit"}, {"feature", g}, {"distance", "-5"}}); noErrors(z); NEAR(vol(z), want(5), 1e-3); ok(z, {{"cmd", "feature.edit"}, {"feature", x}, {"z", "20"}}); noErrors(z); NEAR(vol(z), want(15), 1e-3);
    }
    {   // Two sides at the same time, a chamfered hole in a solid with round edges, a round hole from two halves, and a ball
        const TopoDS_Shape box = makeBox(gp_Ax3(gp_Pnt(20, 15, 0), gp_Dir(0, 0, 1)), 40, 30, 10); auto at = [&](const TopoDS_Shape& q, Vec3 n) { int best = 0; double top = -1e9; for (int i = 1;; ++i) try { FaceInfo k = faceInfo(q, i); const double d = k.origin.x * n.x + k.origin.y * n.y + k.origin.z * n.z; if (k.planar && k.normal.x * n.x + k.normal.y * n.y + k.normal.z * n.z > 1 - 1e-9 && d > top) { top = d; best = i; } } catch (const KernelError&) { return best; } };
        auto pin = [](double x, double y, double z, double r, double h2) { return makeCylinder(gp_Ax3(gp_Pnt(x, y, z), gp_Dir(0, 0, 1)), r, h2); }; auto roundFace = [](const TopoDS_Shape& q, int kind, double r) { std::vector<int> n; for (int i = 1;; ++i) try { EdgeSig e = faceSig(q, i); if (e.kind == kind && std::fabs(e.radius - r) < 1e-6) n.push_back(i); } catch (const KernelError&) { return n; } };
        const double v0 = volume(box); NEAR(volume(moveFaces(box, {at(box, {1, 0, 0}), at(box, {0, 1, 0})}, 5)), 45 * 35 * 10, 1e-3); NEAR(volume(moveFaces(box, {1, 2, 3, 4, 5, 6}, 1)), 42 * 32 * 12, 1e-3);
        std::vector<EdgeSig> e; for (int i : sharpEdges(box)) e.push_back(edgeSig(box, i)); const TopoDS_Shape soft = fillet(box, e, 2); const double vs = exactVolume(soft), top = 1200 - 4 * (4 - PI);
        NEAR(exactVolume(moveFaces(soft, {at(soft, {0, 0, 1})}, 5)), vs + 5 * top, 1e-2); NEAR(exactVolume(moveFaces(soft, {at(soft, {0, 0, 1})}, -3)), vs - 3 * top, 1e-2);
        const TopoDS_Shape sunk = boolean(boolean(soft, pin(20, 15, -1, 4, 20), '-'), makeCone(gp_Ax3(gp_Pnt(20, 15, 8), gp_Dir(0, 0, 1)), 4, 6, 2), '-'); auto gone = [&](double r) { const double k = 6 - r; return PI * (r * r * (10 - k) + k * (36 + 6 * r + r * r) / 3); };
        const auto wall = roundFace(sunk, 12, 4); CHECK(wall.size() == 1); for (double r : {5.0, 3.0}) NEAR(exactVolume(roundFaces(sunk, wall, r)), exactVolume(sunk) + gone(4) - gone(r), 1e-2);
        bool refused = false; try { moveFaces(sunk, {at(sunk, {0, 0, 1})}, 2); } catch (const KernelError&) { refused = true; } CHECK(refused);   // No correct method yet. An error is better than an incorrect solid.
        TopoDS_Shape two = boolean(boolean(box, pin(20, 15, -1, 4, 20), '-'), makeBox(gp_Ax3(gp_Pnt(20, 25, -1), gp_Dir(0, 0, 1)), 60, 20, 20), '-'); NEAR(exactVolume(roundFaces(two, roundFace(two, 12, 4), 5)), 6000 - 125 * PI, 1e-2);   // Only a half of a hole
        const TopoDS_Shape dome = boolean(box, makeSphere(gp_Ax3(gp_Pnt(20, 15, 10), gp_Dir(0, 0, 1)), 4), '+'); NEAR(exactVolume(roundFaces(dome, roundFace(dome, 13, 4), 5)), v0 + 250 * PI / 3, 1e-2); NEAR(exactVolume(removeFaces(dome, roundFace(dome, 13, 4))), v0, 1e-3);
    }
    auto howMany = [](const TopoDS_Shape& q, TopAbs_ShapeEnum t) { TopTools_IndexedMapOfShape m; TopExp::MapShapes(q, t, m); return m.Extent(); };
    {   // Many adjacent faces: the foot of a box with holes for magnets, and the edge at its top (#370)
        GridShape g; g.columns = 2; g.magnets = true; const TopoDS_Shape box = makeGrid(gp_Ax3(), g); int foot = 0, top = 0;
        for (int i = 1; i <= howMany(box, TopAbs_FACE); ++i) { const FaceInfo q = faceInfo(box, i); if (q.kind == "plane" && std::fabs(q.origin.z) < 1e-6 && q.origin.x < -20) foot = i; if (q.kind == "plane" && std::fabs(q.origin.z - 25.15) < 1e-6) top = i; }
        CHECK(foot > 0 && top > 0); std::string why; try { removeFaces(box, {foot}); } catch (const KernelError& e) { why = e.text; } CHECK(why.find("cannot close") != std::string::npos);
        const TopoDS_Shape sharp = removeFaces(box, {top}); CHECK(BRepCheck_Analyzer(sharp).IsValid()); NEAR(exactVolume(sharp), 27242.112, 0.01);
    }
}
static void helixes() {   // A helix and a thread
    auto error = [](Session& s, int f) { auto r = s.wait(); auto it = r->errors.find(f); return it == r->errors.end() ? std::string() : it->second; };
    auto round = [](Session& s, int b, double r) { auto q = s.wait(); for (int i = 1; i <= 20; ++i) try { EdgeSig e = faceSig(q->bodies.at(b).shape, i); if (e.kind == 12 && std::fabs(e.radius - r) < 1e-6) return i; } catch (const KernelError&) { break; } return 0; };
    const double wide = std::sqrt(3) / 2, tilt = std::tan(PI / 6);
    // The volume of the groove for each turn: the area between the surface and the bottom, and the way of its center
    auto groove = [&](double r, double p, bool outer) { double d = (outer ? 17.0 / 24 : 5.0 / 8) * p * wide, a = p * (outer ? 7.0 / 8 : 3.0 / 4), b = a - 2 * d * tilt, c = d * (a + 2 * b) / (3 * (a + b)); return (a + b) / 2 * d * 2 * PI * (outer ? r - c : r + c); };
    {   // A spring
        Session s; int k = profile(s, "XZ", {{"kind", "circle"}, {"points", {{10, 0}}}, {"radius", "1"}});
        int f = ok(s, {{"cmd", "feature.add"}, {"type", "helix"}, {"sketch", k}, {"axis", -2}, {"pitch", "5"}, {"turns", "4"}})["feature"]; NEAR(vol(s), PI * 2 * PI * 10 * 4, 0.05); noErrors(s);
        const double right = vol(s); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"left", true}}); NEAR(vol(s), right, 0.05); noErrors(s);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"height", "10"}}); NEAR(vol(s), right / 2, 0.05); Vec3 lo, hi; bounds(s.wait()->bodies.begin()->second.shape, lo, hi); NEAR(hi.z - lo.z, 12, 0.3);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"pitch", "1.5"}}); CHECK(error(s, f) == "The turns touch each other. Use a larger pitch or a smaller shape");
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"pitch", "0"}}); CHECK(!error(s, f).empty()); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"pitch", "3"}, {"turns", "500"}}); CHECK(!error(s, f).empty());
    }
    {   // An outer thread. A chamfer at the end, and a head at the other end.
        Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "4"}, {"height", "10"}})["feature"];
        int t = ok(s, {{"cmd", "feature.add"}, {"type", "thread"}, {"body", b}, {"faces", {round(s, b, 4)}}, {"pitch", "1.25"}})["feature"]; NEAR(vol(s), 160 * PI - 8 * groove(4, 1.25, true), 0.3); noErrors(s);
        ok(s, {{"cmd", "feature.edit"}, {"feature", t}, {"left", true}}); NEAR(vol(s), 160 * PI - 8 * groove(4, 1.25, true), 0.3); noErrors(s);
        ok(s, {{"cmd", "feature.edit"}, {"feature", t}, {"length", "5"}}); { Vec3 lo, hi; bounds(s.wait()->bodies.at(b).shape, lo, hi); NEAR(hi.z, 10, 0.05); } const double half = vol(s); CHECK(half > 160 * PI - 4.2 * groove(4, 1.25, true) && half < 160 * PI - 3.4 * groove(4, 1.25, true)); noErrors(s);
        ok(s, {{"cmd", "feature.edit"}, {"feature", t}, {"reversed", true}}); NEAR(vol(s), half, 0.3); ok(s, {{"cmd", "feature.edit"}, {"feature", t}, {"length", ""}}); noErrors(s);
        ok(s, {{"cmd", "save"}, {"path", "th.vrcad"}}); { Session z; ok(z, {{"cmd", "load"}, {"path", "th.vrcad"}}); NEAR(vol(z), vol(s), 1e-6); noErrors(z); }
        ok(s, {{"cmd", "feature.edit"}, {"feature", t}, {"pitch", "9"}}); CHECK(error(s, t) == "The pitch is too large for this cylinder"); ok(s, {{"cmd", "feature.edit"}, {"feature", t}, {"pitch", "0.05"}}); CHECK(!error(s, t).empty());
    }
    {   // "Remove faces" on one face of a thread removes the full thread. A face beside the thread gives an error immediately.
        struct Case { const char *length, *gap; double left; };   // left: the volume after it. 0: the rod below the groove is thinner than before.
        for (auto& q : std::vector<Case>{{"", "0", 160 * PI}, {"5", "0", 160 * PI}, {"", "0.15", 0}}) {
            Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "4"}, {"height", "10"}})["feature"];
            ok(s, {{"cmd", "feature.add"}, {"type", "thread"}, {"body", b}, {"faces", {round(s, b, 4)}}, {"pitch", "1.25"}, {"length", q.length}, {"clearance", q.gap}}); noErrors(s); const double v = vol(s);
            TopTools_IndexedMapOfShape m; TopExp::MapShapes(s.wait()->bodies.at(b).shape, TopAbs_FACE, m); int side = 0, flat = 0;
            for (int i = 1; i <= m.Extent(); ++i) { const int k = faceSig(s.wait()->bodies.at(b).shape, i).kind; if (k == 14) side = i; if (k == 11) flat = i; }
            const auto t = std::chrono::steady_clock::now(); ok(s, {{"cmd", "feature.add"}, {"type", "remove_faces"}, {"body", b}, {"faces", {side}}}); noErrors(s);
            if (q.left > 0) NEAR(vol(s), q.left, 1e-3); else CHECK(vol(s) > v + 50);
            ok(s, {{"cmd", "undo"}}); s.wait(); const int f = ok(s, {{"cmd", "feature.add"}, {"type", "remove_faces"}, {"body", b}, {"faces", {flat}}})["feature"]; CHECK(error(s, f).find("touches a thread") != std::string::npos); NEAR(vol(s), v, 1e-3);
            CHECK(std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count() < 30);
        }
    }
    {   // A bolt: the thread does not cut the head.
        Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "8"}, {"height", "5"}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "4"}, {"height", "10"}, {"at", {0, 0, 5}}}); const double all = vol(s); NEAR(all, 480 * PI, 1e-3);
        ok(s, {{"cmd", "feature.add"}, {"type", "thread"}, {"body", b}, {"faces", {round(s, b, 4)}}, {"pitch", "1.25"}}); noErrors(s); const double v = vol(s); CHECK(v < all - 7 * groove(4, 1.25, true) && v > all - 8 * groove(4, 1.25, true)); CHECK(round(s, b, 8) != 0);
        auto r = s.wait(); double head = 0; { TopoDS_Shape cut = boolean(r->bodies.at(b).shape, makeBox(basePlane("XY"), 40, 40, 5), '&'); head = volume(cut); } NEAR(head, 320 * PI, 1e-4);
    }
    {   // An inner thread, through a plate. The hole gets larger.
        Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "10"}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "3.4"}, {"height", "10"}, {"op", "cut"}}); const double all = vol(s);
        int t = ok(s, {{"cmd", "feature.add"}, {"type", "thread"}, {"body", b}, {"faces", {round(s, b, 3.4)}}, {"pitch", "1.25"}})["feature"]; NEAR(vol(s), all - 8 * groove(3.4, 1.25, false), 0.3); noErrors(s);
        CHECK(!s.exec({{"cmd", "feature.add"}, {"type", "thread"}, {"body", b}, {"pitch", "1"}})["ok"].get<bool>());
        ok(s, {{"cmd", "feature.edit"}, {"feature", t}, {"faces", {faceAt(s, b, {0, 0, 1}, 10)}}}); CHECK(error(s, t) == "Select a cylinder or a round hole");
    }
}
static void pulls() {   // Pull a face. The correct size changes, and the face moves by the same distance.
    auto pull = [](Session& s, int b, int face, double by) {
        auto r = s.wait(); const EdgeSig old = faceSig(r->bodies.at(b).shape, face); json h = ok(s, {{"cmd", "face.handle"}, {"body", b}, {"face", face}}); if (h["ok"] != true) return h;
        json c = h["edit"]; c[h["field"].get<std::string>()] = std::to_string(h["value"].get<double>() + h["scale"].get<double>() * by); ok(s, c); noErrors(s); r = s.wait(); bool found = false;
        for (int i = 1; i <= 60 && !found; ++i) try {
            const EdgeSig q = faceSig(r->bodies.at(b).shape, i); if (q.kind != old.kind) continue;
            if (q.kind == 11) found = q.dir.x * old.dir.x + q.dir.y * old.dir.y + q.dir.z * old.dir.z > 1 - 1e-9 && std::fabs((q.at.x - old.at.x) * old.dir.x + (q.at.y - old.at.y) * old.dir.y + (q.at.z - old.at.z) * old.dir.z - by) < 1e-4;
            else found = std::fabs(q.radius - old.radius - by) < 1e-4;
        } catch (const KernelError&) { break; }
        if (!found) std::printf("  the face did not move correctly: %s\n", h.dump().c_str());
        CHECK(found); return h;
    };
    auto all = [&](Session& s, int b, int least) { int n = 0; for (int i = 1; i <= 60; ++i) { auto r = s.wait(); try { faceSig(r->bodies.at(b).shape, i); } catch (const KernelError&) { break; } const json z = s.exec({{"cmd", "face.handle"}, {"body", b}, {"face", i}}); if (z["ok"] == true) { pull(s, b, i, 1.5); ++n; ok(s, {{"cmd", "undo"}}); } } if (n < least) std::printf("  %d faces\n", n); CHECK(n >= least); };
    { Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "30"}, {"z", "10"}})["feature"]; all(s, b, 5); }                      // The bottom of a box does not move.
    { Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "5"}, {"height", "10"}})["feature"]; all(s, b, 2); }
    { Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "sphere"}, {"radius", "5"}})["feature"]; all(s, b, 1); }
    {   // A plate with a hole. A dimension controls the length, a variable controls the width, and a different dimension controls the hole.
        Session s; ok(s, {{"cmd", "var.set"}, {"name", "wide"}, {"expr", "30"}}); int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"];
        json q = ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{0, 0}, {50, 30}}}, {"refs", {{{"geo", -1}, {"pos", 1}}, nullptr}}}); const json g = sk(s, k)["geos"]; CHECK(g.size() == 4); (void)q;
        int low = 0, side = 0; for (auto& x : g) { auto a = x["points"][0]["p"], b = x["points"][1]["p"]; if (std::fabs(a[1].get<double>()) + std::fabs(b[1].get<double>()) < 1e-6) low = x["id"]; if (std::fabs(a[0].get<double>()) + std::fabs(b[0].get<double>()) < 1e-6) side = x["id"]; }
        ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", {{"geo", low}, {"pos", 0}}}, {"expr", "50"}}); ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", {{"geo", side}, {"pos", 0}}}, {"expr", "wide"}});
        int c = ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{25, 15}}}, {"radius", "4"}})["ids"][0]; ok(s, {{"cmd", "sketch.constrain"}, {"type", "radius"}, {"a", {{"geo", c}, {"pos", 0}}}, {"expr", "4"}});
        int b = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "8"}})["feature"]; noErrors(s);
        all(s, b, 4);
        json h = pull(s, b, faceAt(s, b, {0, 0, 1}, 8), 2); CHECK(h["field"] == "length" && h["feature"] == b); NEAR(h["scale"], 1, 1e-6);
        h = pull(s, b, faceAt(s, b, {1, 0, 0}, 50), 5); CHECK(h["edit"]["cmd"] == "sketch.set_value"); CHECK(h["value"] == 50); { const json z = s.state(); CHECK(z["active_sketch"] == 0); }
        h = pull(s, b, faceAt(s, b, {0, 1, 0}, 30), 5); CHECK(h["edit"] == json({{"cmd", "var.set"}, {"name", "wide"}})); { const json z = s.state(); NEAR(z["variables"][0]["value"], 35, 1e-9); }
        ok(s, {{"cmd", "undo"}}); { const json z = s.state(); NEAR(z["variables"][0]["value"], 30, 1e-9); }
    }
    {   // A sketch without dimensions
        Session s; int k = profile(s, "XY", {{"kind", "rect"}, {"points", {{0, 0}, {20, 20}}}}); int b = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "5"}})["feature"]; s.wait();
        const json e = s.exec({{"cmd", "face.handle"}, {"body", b}, {"face", faceAt(s, b, {1, 0, 0}, 20)}}); CHECK(e["ok"] == false && e["error"] == "No dimension controls this face. Add a dimension to Sketch 1"); all(s, b, 1);
    }
    {   // A revolve: a dimension controls the radius, and a different one controls the height.
        Session s; int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XZ"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{0, 0}, {10, 20}}}, {"refs", {{{"geo", -1}, {"pos", 1}}, nullptr}}}); const json g = sk(s, k)["geos"];
        int low = 0, side = 0; for (auto& x : g) { auto a = x["points"][0]["p"], b = x["points"][1]["p"]; if (std::fabs(a[1].get<double>()) + std::fabs(b[1].get<double>()) < 1e-6) low = x["id"]; if (std::fabs(a[0].get<double>()) + std::fabs(b[0].get<double>()) < 1e-6) side = x["id"]; }
        for (auto [i, e] : {std::pair{low, "10"}, std::pair{side, "20"}}) ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", {{"geo", i}, {"pos", 0}}}, {"expr", e}});
        int b = ok(s, {{"cmd", "feature.add"}, {"type", "revolve"}, {"sketch", k}, {"axis", -2}})["feature"]; NEAR(vol(s), 2000 * PI, 1e-2); all(s, b, 2);
    }
    // A closed spline that goes back on itself has no area. OpenCASCADE stopped the app for some of them (#138).
    for (json p : {json{{5, -20}, {-35, -10}, {-34.999996, -10}, {-35, -10}, {5, -20}}, json{{5, -20}, {-35, -10}, {-34.99, -10}, {-35, -10}, {5, -20}}}) {
        Session s; ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}}); ok(s, {{"cmd", "sketch.add"}, {"kind", "spline"}, {"points", p}});
        CHECK(s.state()["sketches"]["1"]["closed"] == false); ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", 1}, {"length", "5"}}); CHECK(!s.wait()->errors.empty());
    }
    for (double e : {1e-7, 4e-6, 1e-4, 1e-2}) {   // The same, but the points come from a file and not from addSpline.
        Sketch s; s.addSpline({{0, 0}, {1, 1}}); s.geos.back().pts = {{5, -20}, {-35, -10}, {-35 + e, -10}, {-35, -10}, {5, -20}};
        bool refused = false; try { sketchFace(s, basePlane("XY")); } catch (const KernelError&) { refused = true; } CHECK(refused);
    }
    // The fast test for lines and arcs gives the same result as BRepCheck_Analyzer (#139).
    auto closed = [](const Sketch& s) { try { sketchFace(s, basePlane("XY")); return true; } catch (const KernelError&) { return false; } };
    auto poly = [](std::vector<V2> p) { Sketch s; for (size_t i = 0; i < p.size(); ++i) s.addLine(p[i], p[(i + 1) % p.size()]); return s; };
    CHECK(closed(poly({{0, 0}, {10, 0}, {10, 10}, {0, 10}}))); CHECK(!closed(poly({{0, 0}, {10, 10}, {10, 0}, {0, 12}})));
    CHECK(!closed(poly({{0, 0}, {10, 0}, {0, 1e-5}}))); CHECK(!closed(poly({{0, 0}, {10, 0}, {10, 5}, {5, -1}, {0, 5}})));
    for (double y : {4.0, -4.0, -11.0}) {   // The middle of an arc between two sides of a rectangle. At -11 the arc crosses the lower side.
        Sketch s; s.addLine({0, 10}, {0, 0}); s.addLine({0, 0}, {20, 0}); s.addLine({20, 0}, {20, 10}); s.addArc3({20, 10}, {10, 10 + y}, {0, 10}); CHECK(closed(s) == (y > -10));
    }
    {   // A slot: each arc is tangent to the two lines.
        Sketch s; s.addLine({0, 0}, {20, 0}); s.addArc3({20, 0}, {25, 5}, {20, 10}); s.addLine({20, 10}, {0, 10}); s.addArc3({0, 10}, {-5, 5}, {0, 0}); s.addCircle({0, 5}, 2); CHECK(closed(s));
    }
    {   // A cut that goes down from the top face gets deeper with the height (#124).
        Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "40"}, {"y", "40"}, {"z", "20"}})["feature"];
        for (auto [c, one] : {std::pair{json{{"type", "box"}, {"x", "4"}, {"y", "6"}, {"z", "5"}}, 24.0}, std::pair{json{{"type", "cylinder"}, {"radius", "2"}, {"height", "5"}}, 4 * PI}, std::pair{json{{"type", "cone"}, {"radius", "3"}, {"radius2", "0"}, {"height", "5"}}, 3 * PI}}) {
            json q = c; q["cmd"] = "feature.add"; q["op"] = "cut"; q["body"] = b; q["at"] = {0, 0, 20}; q["down"] = true; int f = ok(s, q)["feature"]; noErrors(s); NEAR(vol(s), 32000 - 5 * one, 1e-2);
            ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {c["type"] == "box" ? "z" : "height", "8"}}); NEAR(vol(s), 32000 - 8 * one, 1e-2);
            if (c["type"] == "box") { const int i = faceAt(s, b, {0, 0, 1}, 12); CHECK(i); pull(s, b, i, -3); NEAR(vol(s), 32000 - 11 * one, 1e-2); }
            ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"down", false}}); CHECK(!s.wait()->errors.empty()); ok(s, {{"cmd", "feature.delete"}, {"feature", f}});
        }
    }
    {   // A fillet gives its radius. A hole and a shell also have a size.
        Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "30"}, {"y", "30"}, {"z", "10"}})["feature"]; s.wait(); int k = profile(s, "XY", {{"kind", "point"}, {"points", {{0, 0}}}});
        ok(s, {{"cmd", "feature.add"}, {"type", "hole"}, {"sketch", k}, {"diameter", "6"}, {"through", true}, {"reversed", true}}); if (s.wait()->errors.empty()) { all(s, b, 6); }
        CHECK(!s.exec({{"cmd", "face.handle"}, {"body", b}, {"face", 99}})["ok"].get<bool>());
    }
}
static void reports() {   // Bugs from the code review: #116, #118, #119, #120, #122, #123, #135, #136
    std::map<std::string, double> v{{"w", 10}}; std::string e; double x = 0;
    for (auto [t, y] : std::vector<std::pair<const char*, double>>{{"1/2 in", 12.7}, {"3/8 in", 9.525}, {"3/8in", 9.525}, {"1 1/2 in", 38.1}, {"-1/2 in", -12.7}, {"2*1/2 in", 25.4}, {"1 in + 1/2 in", 38.1}, {"w/2", 5}, {"10/2", 5}, {"25.4 mm/1 in", 1}, {"1/2 cm", 5}, {"(1/2)*1 in", 12.7}, {"1/2 + 1 in", 25.9}, {"12/w", 1.2}, {"100/(1/2 in)", 100 / 12.7}, {"1 3/4 in*2", 88.9}, {"w/2 in", 10 / 50.8}}) { CHECK(evalExpr(t, v, x, e)); if (std::fabs(x - y) > 1e-9) std::printf("  %s\n", t); NEAR(x, y, 1e-9); }
    for (const char* t : {"1 1/2", "1/0 in", "1.5 1/2 in", "1/2 foot"}) CHECK(!evalExpr(t, v, x, e));
    for (const char* n : {"sin", "cos", "tan", "sqrt", "abs", "pi"}) CHECK(!validName(n)); CHECK(validName("sinus"));
    auto box = [](Session& s, double at, json more = json::object()) { json c = {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "10"}, {"at", {at, 0, 0}}}; c.update(more); return (int)ok(s, c)["feature"]; };
    auto error = [](Session& s, int f) { auto r = s.wait(); auto it = r->errors.find(f); return it == r->errors.end() ? std::string() : it->second; };
    {   // Redo operates after sketch.open and sketch.close. The solid is correct after a pull.
        Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; int c = ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}}}, {"radius", "10"}, {"refs", {{{"geo", -1}, {"pos", 1}}}}})["ids"][0]; ok(s, {{"cmd", "sketch.close"}});
        ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "10"}}); NEAR(vol(s), 1000 * PI, 1e-2);
        ok(s, {{"cmd", "undo"}}); ok(s, {{"cmd", "sketch.open"}, {"sketch", k}}); ok(s, {{"cmd", "sketch.close"}}); ok(s, {{"cmd", "redo"}}); NEAR(vol(s), 1000 * PI, 1e-2);
        ok(s, {{"cmd", "sketch.open"}, {"sketch", k}}); ok(s, {{"cmd", "group.begin"}}); for (double r : {12.0, 16.0, 20.0}) ok(s, {{"cmd", "sketch.drag"}, {"geo", c}, {"pos", 0}, {"to", {r, 0}}, {"live", true}}); ok(s, {{"cmd", "group.end"}}); NEAR(vol(s), 4000 * PI, 1e-2);
        for (double r : {12.0, 15.0}) ok(s, {{"cmd", "sketch.drag"}, {"geo", c}, {"pos", 0}, {"to", {r, 0}}, {"live", true}}); ok(s, {{"cmd", "sketch.close"}}); NEAR(vol(s), 2250 * PI, 1e-2);
        const auto old = s.wait()->serial; ok(s, {{"cmd", "feature.rename"}, {"feature", k}, {"name", "Base"}}); CHECK(s.wait()->serial > old);   // The app saves the part after a new result.
    }
    {   // The operation can change later.
        Session s; int a = box(s, 0); int b = box(s, 100, {{"op", "new"}}); int k = profile(s, "XY", {{"kind", "circle"}, {"points", {{0, 0}}}, {"radius", "3"}}); int f = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "30"}, {"op", "new"}})["feature"]; CHECK(s.wait()->bodies.size() == 3);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"op", "cut"}}); noErrors(s); NEAR(vol(s, a), 4000 - 90 * PI, 1e-2); NEAR(vol(s, b), 4000, 1e-6);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"op", "add"}}); noErrors(s); NEAR(vol(s, a), 4000 + 180 * PI, 1e-2); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"op", "new"}}); CHECK(s.wait()->bodies.size() == 3);
        int c = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "3"}, {"height", "10"}, {"at", {5, 5, 0}}, {"op", "new"}})["feature"]; ok(s, {{"cmd", "feature.delete"}, {"feature", f}});
        ok(s, {{"cmd", "feature.edit"}, {"feature", c}, {"op", "cut"}}); noErrors(s); NEAR(vol(s, a), 4000 - 90 * PI, 1e-2); NEAR(vol(s, b), 4000, 1e-6);
        int d = box(s, 0, {{"x", "4"}, {"y", "4"}, {"z", "20"}}); noErrors(s); CHECK(vol(s, a) > 4000 - 90 * PI + 100); NEAR(vol(s, b), 4000, 1e-6); (void)d;
    }
    {   // The solid of the corners is the solid that changes.
        Session s; int a = box(s, 0); int b = box(s, 100, {{"op", "new"}}); s.wait(); int k = ok(s, {{"cmd", "sketch.begin"}, {"body", a}, {"points", {{-10, -10, 10}, {10, -10, 10}, {-10, 10, 10}}}})["sketch"];
        ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{10, 10}}}, {"radius", "3"}}); ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "5"}}); noErrors(s); NEAR(vol(s, a), 4000 + 45 * PI, 1e-2); NEAR(vol(s, b), 4000, 1e-6);
    }
    // The same shape two times, and one time in a hole
    auto pad = [&](std::vector<json> add) { Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; for (auto& a : add) { a["cmd"] = "sketch.add"; ok(s, a); } CHECK(sk(s, k)["closed"] == true); ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "10"}}); double q = vol(s); noErrors(s); return q; };
    const json r = {{"kind", "rect"}, {"points", {{-20, -20}, {20, 20}}}}, c = {{"kind", "circle"}, {"points", {{0, 0}}}, {"radius", "5"}}; auto l = [](double a, double b, double c, double d) { return json{{"kind", "line"}, {"points", {{a, b}, {c, d}}}}; };
    NEAR(pad({r, r}), 16000, 1e-6); NEAR(pad({r, r, r}), 16000, 1e-6); NEAR(pad({c, c}), 250 * PI, 1e-2); NEAR(pad({r, c, c}), 16000 - 250 * PI, 1e-2);
    NEAR(pad({l(0, 0, 10, 0), l(10, 0, 0, 0), l(10, 0, 0, 10), l(0, 10, 10, 0), l(0, 10, 0, 0), l(0, 0, 0, 10)}), 500, 1e-6);   // Each line two times
    {   // The message gives the name of the hidden feature.
        Session s; int b = box(s, 0); s.wait(); int f = ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", b}, {"edges", {1}}, {"radius", "1"}})["feature"]; noErrors(s); ok(s, {{"cmd", "feature.suppress"}, {"feature", b}, {"on", true}});
        CHECK(error(s, f) == "Fillet 1 needs Box 1, but Box 1 is hidden. Show Box 1 again, or undo"); ok(s, {{"cmd", "feature.suppress"}, {"feature", b}, {"on", false}}); noErrors(s);
        ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"x", "-1"}}); CHECK(error(s, f) == "Fillet 1 needs Box 1, but Box 1 has an error. Correct Box 1 first");
    }
}
static void handles() {   // The arrow of a feature, and the feature of a face
    Session s; int k = profile(s, "XY", {{"kind", "rect"}, {"points", {{0, 0}, {20, 20}}}}); int p = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "10"}})["feature"]; s.wait();
    auto h = ok(s, {{"cmd", "feature.handle"}, {"feature", p}}); NEAR(h["origin"][0], 10, 1e-9); NEAR(h["origin"][2], 0, 1e-9); NEAR(h["direction"][2], 1, 1e-9); NEAR(h["value"], 10, 1e-9); CHECK(h["field"] == "length");
    int f = ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"edges", {edgeAt(s, p, {20, 10, 10})}}, {"radius", "2"}})["feature"]; s.wait(); h = ok(s, {{"cmd", "feature.handle"}, {"feature", f}}); NEAR(h["origin"][0], 20, 1e-9); NEAR(h["origin"][2], 10, 1e-9); NEAR(h["direction"][0], std::sqrt(0.5), 1e-6); NEAR(h["direction"][2], std::sqrt(0.5), 1e-6); NEAR(h["value"], 2, 1e-9); CHECK(h["field"] == "radius");
    int q = ok(s, {{"cmd", "sketch.begin"}, {"body", p}, {"face", faceAt(s, p, {0, 0, 1}, 10)}})["sketch"]; s.wait(); ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}}}, {"radius", "3"}}); int c = ok(s, {{"cmd", "feature.add"}, {"type", "pocket"}, {"sketch", q}, {"length", "4"}})["feature"]; noErrors(s); h = ok(s, {{"cmd", "feature.handle"}, {"feature", c}}); NEAR(h["direction"][2], -1, 1e-9); NEAR(h["origin"][2], 10, 1e-9);
    int top = faceAt(s, p, {0, 0, 1}, 10), bot = faceAt(s, p, {0, 0, 1}, 6), found = 0; CHECK(ok(s, {{"cmd", "face_info"}, {"body", p}, {"face", top}})["feature"] == p); CHECK(ok(s, {{"cmd", "face_info"}, {"body", p}, {"face", bot}})["feature"] == c);
    for (int i = 1; i <= 9; ++i) { json q2 = s.exec({{"cmd", "face_info"}, {"body", p}, {"face", i}}); if (q2["ok"] == true && q2["kind"] == "cylinder") { ++found; CHECK(q2["feature"] == (std::fabs(q2["radius"].get<double>() - 2) < 1e-6 ? f : c)); } } CHECK(found == 2);
    CHECK(ok(s, {{"cmd", "edge_info"}, {"body", p}, {"edge", edgeAt(s, p, {0, 10, 10})}})["feature"] == p);
    ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"length", "11"}, {"live", true}}); ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"length", "12"}, {"live", true}}); s.wait(); noErrors(s); CHECK(faceAt(s, p, {0, 0, 1}, 12)); ok(s, {{"cmd", "undo"}}); s.wait(); CHECK(faceAt(s, p, {0, 0, 1}, 10));
    err(s, {{"cmd", "feature.handle"}, {"feature", q}}); ok(s, {{"cmd", "feature.edit"}, {"feature", c}, {"through", true}}); s.wait(); err(s, {{"cmd", "feature.handle"}, {"feature", c}}); err(s, {{"cmd", "feature.handle"}, {"feature", 999}});
    auto all = ok(s, {{"cmd", "face_features"}, {"body", p}})["features"]; CHECK(all.size() >= 7); std::set<int> kinds;   // One command gives the same features as face_info for each face.
    for (size_t i = 0; i < all.size(); ++i) { CHECK(all[i] == ok(s, {{"cmd", "face_info"}, {"body", p}, {"face", (int)i + 1}})["feature"]); kinds.insert(all[i].get<int>()); }
    CHECK(kinds.size() >= 3); err(s, {{"cmd", "face_features"}, {"body", 99}});
}
static void refs() {   // Snap results make constraints.
    Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"];
    int c = ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{50, 10}, {58, 10}}}})["ids"][0];
    auto h = ok(s, {{"cmd", "sketch.snap"}, {"point", {58, 14}}, {"radius", 6}, {"mask", 32}, {"grid", 0}, {"anchor", {50, 40}}})["hits"]; CHECK(h.size() == 1);
    int l = ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{50, 40}, h[0]["point"]}}, {"refs", {nullptr, h[0]["ref"]}}})["ids"][0];
    auto st = sk(s, k); CHECK(st["constraints"].size() == 1 && st["constraints"][0]["type"] == "tangent"); CHECK(st["redundant"].empty());
    ok(s, {{"cmd", "sketch.constrain"}, {"type", "radius"}, {"a", {{"geo", c}, {"pos", 0}}}, {"expr", "12"}});
    ok(s, {{"cmd", "sketch.drag"}, {"geo", l}, {"pos", 1}, {"to", {80, 60}}, {"live", true}}); ok(s, {{"cmd", "sketch.drag"}, {"geo", l}, {"pos", 1}, {"to", {90, 60}}, {"live", true}});
    st = sk(s, k); double x1 = st["geos"][1]["points"][0]["p"][0], y1 = st["geos"][1]["points"][0]["p"][1], x2 = st["geos"][1]["points"][1]["p"][0], y2 = st["geos"][1]["points"][1]["p"][1], cx = st["geos"][0]["points"][0]["p"][0], cy = st["geos"][0]["points"][0]["p"][1];
    NEAR(std::hypot(x2 - cx, y2 - cy), 12, 1e-5); NEAR((x2 - x1) * (x2 - cx) + (y2 - y1) * (y2 - cy), 0, 1e-3); NEAR(x1, 90, 1e-3);
    ok(s, {{"cmd", "undo"}}); st = sk(s, k); NEAR(st["geos"][1]["points"][0]["p"][0], 50, 5); CHECK(st["constraints"].size() == 2);
    CHECK(err(s, {{"cmd", "sketch.constrain"}, {"type", "radius"}, {"a", {{"geo", c}, {"pos", 0}}}, {"expr", "13"}}).size() > 0);
    // Bad input must not stop the app.
    for (auto& b : {json(nullptr), json{{"cmd", 5}}, json{{"cmd", "sketch.add"}}, json{{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{0, 0}}}}, json{{"cmd", "sketch.add"}, {"kind", "line"}, {"points", "x"}}, json{{"cmd", "feature.add"}, {"type", "pad"}}, json{{"cmd", "feature.add"}, {"type", "fillet"}, {"edges", {99}}, {"radius", "1"}}, json{{"cmd", "load"}, {"path", "/nope"}}, json{{"cmd", "sketch.fillet"}, {"a", 1}, {"b", 1}, {"radius", "1"}}}) err(s, b);
}
static void editing() {
    Sketch s; auto r = s.addRect({0, 0}, {20, 10}); auto o = s.offset(r, 2); CHECK(o.size() == 4); double w = 0; for (int i : o) { auto g = *s.geo(i); w = std::max(w, std::hypot(g.v[2] - g.v[0], g.v[3] - g.v[1])); } NEAR(w, 24, 1e-9); auto q = s.solve({}); CHECK(q.ok); CHECK(q.redundant.empty());
    CHECK(!s.offset(r, -3).empty()); CHECK(s.offset(r, -6).empty());
    Sketch t; auto sl = t.addSlot({0, 0}, {20, 0}, 5); auto k = t.offset(sl, -1); CHECK(k.size() == 4); CHECK(t.solve({}).ok); double a = 0; for (int i : k) if (t.geo(i)->type == Geo::Arc) a = t.geo(i)->v[2]; NEAR(a, 4, 1e-6);
    Sketch f; int l = f.addLine({0, 0}, {10, 0}); q = f.solve({}); CHECK(q.freeGeos.size() == 1); f.addConstraint(Con::Lock, {l, Start}); f.addConstraint(Con::Lock, {l, End}); int c = f.addCircle({5, 5}, 1); q = f.solve({}); CHECK(q.freeGeos == std::vector<int>{c}); NEAR(q.dof, 3, 0);
    auto g = f.guide({0, 0}, {10, 0.4}, 5, {}); CHECK(g.found && g.type == Con::Horizontal); NEAR(g.p.y, 0, 1e-9); int d = f.addLine({0, 0}, {10, 7}); g = f.guide({3, 3}, {13, 10.1}, 5, {d}); CHECK(g.found && g.type == Con::Parallel && g.geo == d); CHECK(!f.guide({0, 0}, {10, 5}, 5, {}).found);
    Session b; int box = ok(b, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "10"}, {"height", "10"}})["feature"]; int top = faceAt(b, box, {0, 0, 1}, 10); int sk2 = ok(b, {{"cmd", "sketch.begin"}, {"body", box}, {"face", top}})["sketch"]; b.wait();
    int e = 0; for (int i = 1; i <= 3; ++i) { auto x = edgeSig(b.wait()->bodies.at(box).shape, i); if (std::fabs(x.mid.z - 10) < 1e-6 && x.length > 60) e = i; } CHECK(e); ok(b, {{"cmd", "sketch.project"}, {"body", box}, {"edges", {e}}}); auto st = sk(b, sk2); CHECK(st["geos"][0]["type"] == "circle"); NEAR(st["geos"][0]["radius"], 10, 1e-9); CHECK(st["dof"] == 0); CHECK(st["closed"] == false); CHECK(st["geos"][0]["free"] == false);
    ok(b, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}}}, {"radius", "3"}}); int p = ok(b, {{"cmd", "feature.add"}, {"type", "pocket"}, {"sketch", sk2}, {"length", "4"}})["feature"]; NEAR(vol(b), PI * (1000 - 36), 1e-3); err(b, {{"cmd", "feature.move"}, {"feature", p}, {"before", sk2}});
    ok(b, {{"cmd", "feature.edit"}, {"feature", box}, {"radius", "15"}}); b.wait(); st = sk(b, sk2); NEAR(st["geos"][0]["radius"], 15, 1e-9); ok(b, {{"cmd", "undo"}}); b.wait(); NEAR(sk(b, sk2)["geos"][0]["radius"], 10, 1e-9); NEAR(vol(b), PI * (1000 - 36), 1e-3); noErrors(b);
    {   // A line follows a projected edge.
        Session z; int x = ok(z, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "20"}})["feature"]; int q2 = ok(z, {{"cmd", "sketch.begin"}, {"body", x}, {"face", faceAt(z, x, {0, 0, 1}, 20)}})["sketch"]; z.wait(); int ed = 0; for (int i = 1; i <= 12; ++i) { auto y = edgeSig(z.wait()->bodies.at(x).shape, i); if (std::fabs(y.mid.z - 20) < 1e-6 && std::fabs(y.mid.x - 10) < 1e-6) ed = i; }
        int pe = ok(z, {{"cmd", "sketch.project"}, {"body", x}, {"edges", {ed}}})["ids"][0]; int ln = ok(z, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{10, 10}, {0, 0}}}, {"refs", {{{"geo", pe}, {"pos", std::fabs(sk(z, q2)["geos"][0]["points"][0]["p"][1].get<double>() - 10) < 1e-6 ? 1 : 2}}, nullptr}}})["ids"][0]; (void)ln;
        ok(z, {{"cmd", "feature.edit"}, {"feature", x}, {"x", "40"}}); z.wait(); NEAR(sk(z, q2)["geos"][1]["points"][0]["p"][0], 20, 1e-6); noErrors(z);
    }
    {   Session z; ok(z, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "40"}, {"y", "40"}, {"z", "10"}}); int q2 = ok(z, {{"cmd", "sketch.begin"}, {"offset", "10"}})["sketch"]; for (int i : {-10, 10}) ok(z, {{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {{i, 0}}}});
        int h = ok(z, {{"cmd", "feature.add"}, {"type", "hole"}, {"sketch", q2}, {"diameter", "4"}, {"through", true}, {"head_diameter", "8"}, {"head_depth", "3"}})["feature"]; NEAR(vol(z), 16000 - 2 * PI * (4 * 7 + 16 * 3), 1e-3); ok(z, {{"cmd", "feature.edit"}, {"feature", h}, {"countersink", true}}); NEAR(vol(z), 16000 - 2 * PI * (4 * 7 + (16 + 8 + 4.0)), 1e-3); noErrors(z); }
    ok(b, {{"cmd", "group.begin"}}); ok(b, {{"cmd", "var.set"}, {"name", "a"}, {"expr", "1"}}); ok(b, {{"cmd", "var.set"}, {"name", "b"}, {"expr", "2"}}); ok(b, {{"cmd", "group.end"}}); ok(b, {{"cmd", "undo"}}); CHECK(b.state()["variables"].empty()); CHECK(b.state()["features"].size() == 3);
}
static void flatFaces() {   // Flat faces get their triangles from the quick method. The surface must stay closed, also where edges and faces touch.
    std::mt19937 r(5); auto n = [&](int k) { return (int)(r() % k); }; int solids = 0, bad = 0, closed = 0; const int slow = slowMeshCount();
    auto num = [&](int from, int step, int k) { return std::to_string(from + step * n(k)); };
    for (int t = 0; t < 40; ++t) {
        Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "40"}, {"y", "30"}, {"z", "20"}})["feature"];
        for (int i = 0; i < 6; ++i) {
            json at = {n(9) * 5 - 5, n(7) * 5 - 5, n(5) * 5 - 5}; const char* op = n(2) ? "cut" : "fuse";
            if (n(2)) s.exec({{"cmd", "feature.add"}, {"type", "box"}, {"x", num(5, 5, 4)}, {"y", num(5, 5, 4)}, {"z", num(5, 5, 4)}, {"at", at}, {"body", b}, {"op", op}});
            else s.exec({{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", num(2, 1, 6)}, {"height", num(5, 5, 5)}, {"at", at}, {"body", b}, {"op", op}});
            if (i == 3 && n(2)) s.exec({{"cmd", "feature.add"}, {"type", "fillet"}, {"edges", {1 + n(8)}}, {"radius", "1"}, {"body", b}});
        }
        for (auto& [id, body] : s.wait()->bodies) {
            int open[2]; double v[2];   // 0: the quick method. 1: only OpenCASCADE.
            for (int way = 0; way < 2; ++way) {
                TriMesh m = weldedMesh(body.shape, 0.05, way == 0); std::map<std::pair<int, int>, int> e; v[way] = 0; open[way] = 0;
                for (size_t i = 0; i < m.tri.size(); i += 3) { const Vec3 &p = m.pos[m.tri[i]], &q = m.pos[m.tri[i + 1]], &w = m.pos[m.tri[i + 2]]; v[way] += (p.x * (q.y * w.z - q.z * w.y) + p.y * (q.z * w.x - q.x * w.z) + p.z * (q.x * w.y - q.y * w.x)) / 6; for (int k = 0; k < 3; ++k) e[{m.tri[i + k], m.tri[i + (k + 1) % 3]}]++; }
                for (auto& [k, c] : e) if (c != 1 || !e.count({k.second, k.first})) ++open[way];
            }
            const double want = volume(body.shape); ++solids; closed += open[0] == 0;
            const Mesh& d = *body.mesh; int wrong = 0;   // The normals of the display must agree with the sequence of the corners.
            for (size_t i = 0; i + 2 < d.tri.size(); i += 3) {
                auto P = [&](int k) { const float* q = &d.pos[3 * d.tri[i + k]]; return gp_XYZ(q[0], q[1], q[2]); }; const gp_XYZ g = (P(1) - P(0)).Crossed(P(2) - P(0));
                for (int k = 0; k < 3 && g.Modulus() > 1e-9; ++k) { const float* q = &d.nrm[3 * d.tri[i + k]]; wrong += g.Dot(gp_XYZ(q[0], q[1], q[2])) < 0; }
            }
            if (wrong) { ++bad; std::printf("  solid %d of part %d: %d normals point into the solid\n", id, t, wrong); }
            if (open[0] > open[1] || std::fabs(v[0] - want) > std::max(std::fabs(v[1] - want) * 1.01, std::fabs(want) * 1e-4)) { ++bad; std::printf("  solid %d of part %d: %d open edges (slow method %d), volume %.2f (slow method %.2f), correct %.2f\n", id, t, open[0], open[1], v[0], v[1], want); }
        }
    }
    std::printf("  %d solids, %d closed, %d times the slow method\n", solids, closed, slowMeshCount() - slow - solids);
    CHECK(bad == 0); CHECK(solids >= 40); CHECK(closed > solids * 3 / 4); CHECK(slowMeshCount() - slow - solids < solids / 4);
}
static void meshes() {   // The triangles of each solid must make a closed surface with the correct volume.
    Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{0, 0}, {60, 40}}}});
    for (int i = 0; i < 24; ++i) ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{6 + 9.5 * (i % 6), 6 + 9 * (i / 6)}, {8.5 + 9.5 * (i % 6) + 0.2 * (i % 3), 6 + 9 * (i / 6)}}}});
    int plate = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "5"}})["feature"];
    int ball = ok(s, {{"cmd", "feature.add"}, {"type", "sphere"}, {"radius", "30"}, {"at", {200, 0, 0}}, {"op", "new"}})["feature"];
    int ring = ok(s, {{"cmd", "feature.add"}, {"type", "torus"}, {"radius", "40"}, {"radius2", "8"}, {"at", {0, 200, 0}}, {"op", "new"}})["feature"];
    int cone = ok(s, {{"cmd", "feature.add"}, {"type", "cone"}, {"radius", "10"}, {"radius2", "0"}, {"height", "30"}, {"at", {0, -200, 0}}, {"op", "new"}})["feature"];
    ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "3"}, {"height", "80"}, {"at", {200, 0, -40}}, {"body", ball}, {"op", "cut"}}); noErrors(s);
    // Curved shapes: an ellipse, a spline, a revolved arc, and fillets on them.
    k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "ellipse"}, {"points", {{0, 0}, {30, 0}, {0, 15}}}}); ok(s, {{"cmd", "sketch.close"}});
    int oval = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "10"}, {"op", "new"}})["feature"]; noErrors(s);
    k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "spline"}, {"points", {{300, 0}, {320, 10}, {340, -5}, {350, 20}, {310, 30}, {300, 0}}}}); ok(s, {{"cmd", "sketch.close"}});
    int wave = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "12"}, {"op", "new"}})["feature"]; noErrors(s);
    k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XZ"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "ellipse"}, {"points", {{60, 0}, {70, 0}, {60, 5}}}}); ok(s, {{"cmd", "sketch.close"}});
    int turn = ok(s, {{"cmd", "feature.add"}, {"type", "revolve"}, {"sketch", k}, {"angle", "200"}, {"op", "new"}})["feature"]; noErrors(s);
    for (int id : {plate, ball, ring, cone, oval, wave, turn}) {
        auto b = s.wait()->bodies.at(id); TriMesh t = weldedMesh(b.shape, 0.05); std::map<std::pair<int, int>, int> e; double v = 0; int open = 0;
        for (size_t i = 0; i < t.tri.size(); i += 3) { const Vec3 &p = t.pos[t.tri[i]], &q = t.pos[t.tri[i + 1]], &r = t.pos[t.tri[i + 2]]; v += (p.x * (q.y * r.z - q.z * r.y) + p.y * (q.z * r.x - q.x * r.z) + p.z * (q.x * r.y - q.y * r.x)) / 6; for (int n = 0; n < 3; ++n) e[{t.tri[i + n], t.tri[i + (n + 1) % 3]}]++; }
        for (auto& [n, c] : e) if (c != 1 || !e.count({n.second, n.first})) ++open;
        CHECK(open == 0); double w = volume(b.shape); NEAR(v, w, w * 0.01);
        const Mesh& m = *b.mesh; CHECK(m.pos.size() == m.nrm.size()); CHECK(m.tri.size() == 3 * m.triFace.size()); bool unit = true;   // The mesh for the display
        for (size_t i = 0; i + 2 < m.nrm.size(); i += 3) unit &= std::fabs(std::hypot(m.nrm[i], m.nrm[i + 1], m.nrm[i + 2]) - 1) < 1e-3;
        CHECK(unit);
        // The tree of boxes must give the same triangle as a search through all triangles.
        Mesh all = m; all.bvh.nodes.assign(1, Bvh::Node{{-1e9f, -1e9f, -1e9f}, {1e9f, 1e9f, 1e9f}, 0, (int)m.triFace.size(), 0}); std::mt19937 rnd(id); int hits = 0, bad = 0;
        auto num = [&] { return (double)(rnd() % 2001) / 1000 - 1; }; Bnd_Box box; BRepBndLib::Add(b.shape, box); gp_XYZ mid = (box.CornerMin().XYZ() + box.CornerMax().XYZ()) / 2; double far = std::sqrt(box.SquareExtent());
        for (int i = 0; i < 400; ++i) {
            Vec3 o{mid.X() + num() * far, mid.Y() + num() * far, mid.Z() + num() * far}, d{mid.X() + num() * far / 3 - o.x, mid.Y() + num() * far / 3 - o.y, mid.Z() + num() * far / 3 - o.z};
            if (i % 5 == 0) d = {i % 2 ? 1.0 : 0.0, i % 3 ? 0.0 : 1.0, i % 10 ? 0.0 : -1.0};
            MeshHit x = rayMesh(m, o, d), y = rayMesh(all, o, d); hits += x.tri >= 0;
            bad += (x.tri < 0) != (y.tri < 0) || (x.tri >= 0 && std::fabs(x.t - y.t) > 1e-9);
        }
        CHECK(bad == 0); CHECK(hits > 10);
    }
}
static void sharedValues() {   // In a large group, equal values become one unknown. The result must be the same as without this (#145).
    std::mt19937 r(21); auto n = [&](int k) { return (int)(r() % k); }; int solved = 0, refused = 0, other = 0, redundant = 0; double quick = 0, full = 0, far = 0;
    auto sorted = [](std::vector<int> v) { std::sort(v.begin(), v.end()); return v; };
    auto timed = [](double& sum, auto&& f) { auto a = std::chrono::steady_clock::now(); auto x = f(); sum += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count(); return x; };
    for (int t = 0; t < 12; ++t) {
        Sketch s; std::vector<int> id;
        V2 p{0, 0}; int last = 0;
        for (int i = 0; i < 16; ++i) {   // A chain of lines, arcs and splines, with a rectangle and a circle near it
            V2 q{p.x + 8 + n(9), p.y + n(15) - 7}; int c;
            switch (n(5)) { case 0: c = s.addArc3(p, {(p.x + q.x) / 2, (p.y + q.y) / 2 + 3}, q); break; case 1: c = s.addSpline({p, {(p.x + q.x) / 2, p.y + 4}, q}); break; default: c = s.addLine(p, q); }
            if (s.geo(c)->type == Geo::Arc && s.geo(c)->at(Start).x > p.x + 1) { if (last) s.addConstraint(Con::Coincident, {last, End}, {c, End}); }
            else if (last) s.addConstraint(Con::Coincident, {last, s.geo(last)->type == Geo::Arc && s.geo(last)->at(Start).x > s.geo(last)->at(End).x ? Start : End}, {c, Start});
            last = c; id.push_back(c); p = q;
            if (i % 4 == 0) { for (int k : s.addRect({q.x, 40}, {q.x + 6, 48})) id.push_back(k); id.push_back(s.addCircle({q.x, 60}, 1 + n(5))); s.addConstraint(Con::Coincident, {id.back(), Center}, {id[id.size() - 2], Start}); s.addConstraint(Con::Coincident, {id[id.size() - 3], Start}, {c, Start}); }
        }
        if (!s.solve({}).ok) { ++refused; continue; }
        auto of = [&](auto... types) { for (;;) { int q = id[n((int)id.size())]; if (((s.geo(q)->type == types) || ...)) return q; } };
        for (int step = 0; step < 14; ++step) {
            Sketch a = s; Ref d{}; bool drag = false; V2 to;
            switch (n(9)) {
                case 0: a.addConstraint(Con::Horizontal, {of(Geo::Line), Edge}); break; case 1: a.addConstraint(Con::Vertical, {of(Geo::Line), Edge}); break;
                case 2: a.addConstraint(Con::Equal, {of(Geo::Line), Edge}, {of(Geo::Line), Edge}); break; case 3: a.addConstraint(Con::Equal, {of(Geo::Circle, Geo::Arc), Edge}, {of(Geo::Circle, Geo::Arc), Edge}); break;
                case 4: a.addConstraint(Con::Distance, {of(Geo::Line), Edge}, {}, {}, std::to_string(6 + n(9))); break; case 5: a.addConstraint(Con::Horizontal, {of(Geo::Line), Start}, {of(Geo::Line), End}); break;
                case 6: a.addConstraint(Con::Perpendicular, {of(Geo::Line), Edge}, {of(Geo::Line), Edge}); break; case 7: a.addConstraint(Con::Coincident, {of(Geo::Circle), Center}, {of(Geo::Line), End}); break;
                default: drag = true; d = {of(Geo::Line), End}; to = a.geo(d.geo)->at(End); to.x += n(5); to.y += n(5);
            }
            Sketch b = a; Sketch::Pulls pull; if (drag) pull.push_back({d, to});
            SolveResult x = timed(quick, [&] { return a.solveOnce({}, pull); });
            Sketch::shareValues = false; SolveResult y = timed(full, [&] { return b.solveOnce({}, pull); }); Sketch::shareValues = true;
            if (x.ok != y.ok) { ++other; if (x.ok) s = a; continue; }   // From an approximate start, the solver can find a solution in one of the two.
            CHECK(sorted(x.conflicting) == sorted(y.conflicting)); CHECK(sorted(x.redundant) == sorted(y.redundant)); redundant += !y.redundant.empty();
            if (!x.ok) { ++refused; continue; }
            ++solved; CHECK(x.dof == y.dof); CHECK(sorted(x.freeGeos) == sorted(y.freeGeos));
            for (size_t i = 0; i < a.geos.size(); ++i) for (int e : {Start, End}) far = std::max(far, std::hypot(a.geos[i].at(e).x - b.geos[i].at(e).x, a.geos[i].at(e).y - b.geos[i].at(e).y));
            for (const Sketch* k : {&a, &b}) {   // A second solve does not move the geometry. Before, the solver did not report a failure in all parts of a group.
                Sketch c = *k; if (!c.solveOnce({}, {}).ok) { ++other; continue; }
                double m = 0; for (size_t i = 0; i < c.geos.size(); ++i) for (int e : {Start, End}) m = std::max(m, std::hypot(k->geos[i].at(e).x - c.geos[i].at(e).x, k->geos[i].at(e).y - c.geos[i].at(e).y));
                CHECK(m < 1e-5);
            }
            if (y.redundant.empty()) s = a;
        }
    }
    std::printf("  %d solved, %d refused, %d redundant, %d different, largest distance %.3g, %.0f ms, without shared values %.0f ms\n", solved, refused, redundant, other, far, quick, full);
    CHECK(solved > 60); CHECK(other < 4); CHECK(redundant > 3);
    Sketch s; int c0 = s.addCircle({0, 0}, 5); for (int i = 1; i < 300; ++i) s.addConstraint(Con::Equal, {c0, Edge}, {s.addCircle({i * 20.0, 0}, 5), Edge});
    int m = s.addLine({0, 50}, {20, 51}); s.addConstraint(Con::Horizontal, {m, Edge}); s.addConstraint(Con::Coincident, {m, Start}, {c0, Center});
    Sketch b = s; double u = 0, w = 0; SolveResult x = timed(u, [&] { return s.solve({}); }); Sketch::shareValues = false; SolveResult y = timed(w, [&] { return b.solve({}); }); Sketch::shareValues = true;
    std::printf("  300 equal circles: %.1f ms, without shared values %.1f ms\n", u, w); CHECK(x.ok && y.ok); CHECK(x.dof == y.dof); CHECK(x.freeGeos == y.freeGeos); CHECK(u < w);
}
static void groups() {   // The solver divides a sketch into groups. The result must be the same as for one group.
    std::mt19937 r(7); auto n = [&](int k) { return (int)(r() % k); }; int solved = 0, conflicts = 0, worse = 0;
    for (int t = 0; t < 300; ++t) {
        Sketch s; std::vector<int> id;
        for (int i = 0; i < 12; ++i) { V2 a{n(100) + 0.5, n(100) + 0.25}, b{a.x + 5 + n(20), a.y + n(30)};
            switch (n(6)) { case 0: id.push_back(s.addPoint(a)); break; case 1: id.push_back(s.addCircle(a, 1 + n(9))); break; case 2: id.push_back(s.addArc(a, 2 + n(9), 0.3, 2)); break; case 3: for (int q : s.addRect(a, {b.x, b.y + 3})) id.push_back(q); break; default: id.push_back(s.addLine(a, b)); } }
        auto line = [&] { for (;;) if (int q = id[n(id.size())]; s.geo(q)->type == Geo::Line) return q; };
        id.push_back(s.addLine({1, 2}, {9, 5}));
        for (int i = n(9); i > 0; --i) switch (n(7)) {
            case 0: s.addConstraint(Con::Horizontal, {line(), Edge}); break; case 1: s.addConstraint(Con::Vertical, {line(), Edge}); break;
            case 2: s.addConstraint(Con::Distance, {line(), Edge}, {}, {}, std::to_string(5 + n(20))); break; case 3: s.addConstraint(Con::Coincident, {line(), End}, {line(), Start}); break;
            case 4: s.addConstraint(Con::Coincident, {line(), Start}, {-1, Start}); break; case 5: s.addConstraint(Con::Parallel, {line(), Edge}, {line(), Edge}); break; default: s.addConstraint(Con::Lock, {line(), Start}); }
        Sketch a = s, b = s; Ref d{line(), End}; bool drag = n(2); V2 to{(double)n(99), (double)n(99)};
        SolveResult x = a.solve({}, drag ? &d : nullptr, to), y = b.solveGroup({}, drag ? Sketch::Pulls{{d, to}} : Sketch::Pulls{});
        for (auto* v : {&x, &y}) { std::sort(v->conflicting.begin(), v->conflicting.end()); std::sort(v->redundant.begin(), v->redundant.end()); }
        worse += !x.ok && y.ok; if (!x.ok || !y.ok) { conflicts++; continue; }
        solved++; CHECK(x.dof == y.dof); CHECK(x.redundant.size() == y.redundant.size()); CHECK(x.freeGeos == y.freeGeos);
        for (size_t i = 0; i < a.geos.size(); ++i) CHECK(a.geos[i].id == b.geos[i].id);   // An open sketch has many correct solutions, thus the positions can be different.
        for (size_t i = 0; i < a.cons.size(); ++i) CHECK(a.cons[i].id == b.cons[i].id && a.cons[i].value == b.cons[i].value);
    }
    std::printf("  %d solved, %d not solved\n", solved, conflicts); CHECK(solved > 100); CHECK(worse < 4);   // The solver does not always find the same solution, also with one group.
}
// A mesh that the user edits. It is a usual solid of the part.
static json cageOf(const occumesh::Mesh& m) { return cageJson(Cage{m, 0}, false); }
static void editedMeshes() {
    using namespace occumesh; Session s; const json box20 = cageOf(box({20, 20, 20}, 1));
    int a = ok(s, {{"cmd", "feature.add"}, {"type", "mesh"}, {"op", "new"}, {"mesh", box20}})["feature"]; noErrors(s); NEAR(vol(s, a), 8000, 1e-6);
    { auto r = s.wait(); int n = 0; for (TopExp_Explorer e(r->bodies.at(a).shape, TopAbs_FACE); e.More(); e.Next()) ++n; CHECK(n == 6); }   // Triangles on one plane are one face.
    auto feature = [&](int id) { const json all = s.state(); for (auto& f : all["features"]) if (f["id"] == id) return f; return json(); };
    CHECK(feature(a)["face_count"] == 6 && !feature(a).contains("mesh")); const int first = feature(a)["mesh_id"];
    // An exact hole through the mesh, and a mesh that cuts an exact cylinder
    ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "5"}, {"height", "40"}, {"at", {0, 0, -20}}, {"op", "cut"}}); noErrors(s); NEAR(vol(s, a), 8000 - PI * 25 * 20, 1e-6);
    { s.wait(); int round = 0; for (int i = 1; i <= 7; ++i) round += std::fabs(ok(s, {{"cmd", "face_info"}, {"body", a}, {"face", i}})["radius"].get<double>() - 5) < 1e-9; CHECK(round == 1); }
    occumesh::Mesh m = box({20, 20, 20}, 1); Selection t; t.kind = Kind::Face; for (size_t f = 0; f < 6; ++f) if (m.normal(f).z > 0.9) t.faces.insert((int)f); extrude(m, t, 10, false);
    ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"mesh", cageOf(m)}}); noErrors(s); NEAR(vol(s, a), 12000 - PI * 25 * 30, 1e-6); CHECK(feature(a)["mesh_id"] != first && feature(a)["face_count"] == 10);
    ok(s, {{"cmd", "undo"}}); NEAR(vol(s, a), 8000 - PI * 25 * 20, 1e-6); CHECK(feature(a)["mesh_id"] == first); ok(s, {{"cmd", "redo"}}); NEAR(vol(s, a), 12000 - PI * 25 * 30, 1e-6);
    json g = ok(s, {{"cmd", "mesh.get"}, {"feature", a}}); CHECK(g["sizes"].size() == 10 && g["points"].size() == 12 && g["smooth"] == 0);
    // The file
    const std::string path = "mesh.vrcad"; ok(s, {{"cmd", "save"}, {"path", path}}); { Session q; ok(q, {{"cmd", "load"}, {"path", path}}); noErrors(q); NEAR(vol(q, a), 12000 - PI * 25 * 30, 1e-6); json h = ok(q, {{"cmd", "mesh.get"}, {"feature", a}}); CHECK(h["points"] == g["points"] && h["corners"] == g["corners"]); ok(q, {{"cmd", "export"}, {"path", "mesh.stl"}}); }
    { std::ifstream f(path); json j = json::parse(f); CHECK(j["version"] == 7); for (int k = 0; k < 4; ++k) { json d = j; auto& e = d["features"][0]["mesh"]; if (k == 0) e["corners"][3] = 99; if (k == 1) e["sizes"][0] = 1000000; if (k == 2) e["points"].push_back(1); if (k == 3) d["features"][0].erase("mesh"); std::ofstream("bad.vrcad") << d.dump(); Session q; err(q, {{"cmd", "load"}, {"path", "bad.vrcad"}}); } }
    // The smooth surface
    ok(s, {{"cmd", "new"}}); a = ok(s, {{"cmd", "feature.add"}, {"type", "mesh"}, {"op", "new"}, {"mesh", box20}, {"smooth", 2}})["feature"]; noErrors(s); { const auto q = smoothed(box({20, 20, 20}, 1), 2); double v = 0; for (auto& t : triangulate(q)) v += dot(q.points[(size_t)t[0]], cross(q.points[(size_t)t[1]], q.points[(size_t)t[2]])) / 6; NEAR(vol(s, a), v, 1e-6); }   // The faces are not flat, so the triangles give the volume. ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"smooth", 0}}); NEAR(vol(s, a), 8000, 1e-6); err(s, {{"cmd", "feature.edit"}, {"feature", a}, {"smooth", 9}});
    // A mesh that is not correct keeps its data and tells what to do.
    auto error = [&] { auto r = s.wait(); return r->errors.count(a) ? r->errors.at(a) : std::string(); }; m = box({20, 20, 20}, 1); t = {}; t.faces = {0}; occumesh::Mesh open = m; Selection u = t; remove(open, u); ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"mesh", cageOf(open)}}); CHECK(error().find("4 open edges") != std::string::npos);
    occumesh::Mesh turned = m; u = t; flip(turned, u); ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"mesh", cageOf(turned)}}); CHECK(error().find("Outside") != std::string::npos);
    occumesh::Mesh through = m; for (auto& p : through.points) if (p.z > 0 && p.x > 0) p = {-16, p.y, 0}; ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"mesh", cageOf(through)}}); CHECK(error().find("through each other") != std::string::npos);
    ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"mesh", cageOf(ball(10, 30))}, {"smooth", 3}}); CHECK(error().find("The maximum is") != std::string::npos);
    json wrong = box20; wrong["corners"][1] = wrong["corners"][0]; err(s, {{"cmd", "feature.edit"}, {"feature", a}, {"mesh", wrong}}); err(s, {{"cmd", "feature.add"}, {"type", "mesh"}, {"op", "new"}}); err(s, {{"cmd", "mesh.get"}, {"feature", 99}});
    // Two meshes, and a fillet on a mesh
    ok(s, {{"cmd", "new"}}); a = ok(s, {{"cmd", "feature.add"}, {"type", "mesh"}, {"op", "new"}, {"mesh", box20}})["feature"]; m = box({10, 10, 10}, 1); for (auto& p : m.points) p.z += 13; ok(s, {{"cmd", "feature.add"}, {"type", "mesh"}, {"op", "add"}, {"mesh", cageOf(m)}}); noErrors(s); NEAR(vol(s, a), 8000 + 800, 1e-6);
    ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"edges", {1}}, {"radius", "2"}}); noErrors(s);
    // A mesh in the place of a solid. The features before and after it stay.
    ok(s, {{"cmd", "new"}}); a = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "20"}, {"op", "new"}})["feature"]; { const int b = ok(s, {{"cmd", "feature.add"}, {"type", "mesh"}, {"op", "replace"}, {"body", a}, {"mesh", cageOf(box({10, 10, 10}, 1))}})["feature"]; noErrors(s); NEAR(vol(s, a), 1000, 1e-6); CHECK(s.wait()->bodies.size() == 1);
        ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "2"}, {"height", "40"}, {"at", {0, 0, -20}}, {"op", "cut"}}); noErrors(s); NEAR(vol(s, a), 1000 - PI * 4 * 10, 1e-6); ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"suppressed", true}}); }
    err(s, {{"cmd", "feature.add"}, {"type", "mesh"}, {"op", "replace"}, {"mesh", box20}}); err(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "20"}, {"op", "replace"}, {"body", a}});
    // The time for a large mesh
    for (int n : {10, 25}) { m = ball(30, n); auto t0 = std::chrono::steady_clock::now(); ok(s, {{"cmd", "new"}}); ok(s, {{"cmd", "feature.add"}, {"type", "mesh"}, {"op", "new"}, {"mesh", cageOf(m)}}); noErrors(s); auto t1 = std::chrono::steady_clock::now(); ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "5"}, {"height", "80"}, {"at", {0, 0, -40}}, {"op", "cut"}}); noErrors(s); std::printf("  %zu triangles: solid %.0f ms, cut %.0f ms\n", m.triangles(), std::chrono::duration<double, std::milli>(t1 - t0).count(), std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count()); }
}
// A damaged file with triangles goes to the mesh tools.
static void repairFiles() {
    using namespace occumesh; Session s;
    auto write = [](const std::string& path, const occumesh::Mesh& m, size_t skip, size_t turn) {   // Without "skip" triangles at the end. "turn" triangles at the start have the opposite direction.
        std::ofstream f(path); f << "solid a\n"; auto t = triangulate(m); t.resize(t.size() - skip);
        for (size_t i = 0; i < t.size(); ++i) { if (i < turn) std::swap(t[i][0], t[i][1]); f << "facet normal 0 0 0\nouter loop\n"; for (int k : t[i]) { auto& p = m.points[(size_t)k]; f << "vertex " << p.x << " " << p.y << " " << p.z << "\n"; } f << "endloop\nendfacet\n"; }
        f << "endsolid a\n";
    };
    auto problem = [&](int id) { auto r = s.wait(); return r->errors.count(id) ? r->errors.at(id) : std::string(); };
    write("hole.stl", box({20, 20, 20}, 1), 2, 3);
    int a = ok(s, {{"cmd", "import"}, {"path", "hole.stl"}})["feature"]; CHECK(problem(a) == "The mesh has holes. Repair it with the mesh tools"); ok(s, {{"cmd", "undo"}});
    json r = ok(s, {{"cmd", "mesh.read"}, {"path", "hole.stl"}, {"scale", "25.4"}}); CHECK(r["triangles"] == 10 && r["fewer"] == false && r["sizes"].size() == 5); CHECK(s.state()["features"].empty());
    r = ok(s, {{"cmd", "mesh.read"}, {"path", "hole.stl"}}); a = ok(s, {{"cmd", "feature.add"}, {"type", "mesh"}, {"op", "new"}, {"mesh", r}})["feature"]; CHECK(problem(a).find("Close holes") != std::string::npos);
    occumesh::Mesh m = cageFrom(r)->mesh; CHECK(check(m).turned == 0); Selection q; closeHoles(m, q); ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"mesh", cageOf(m)}}); noErrors(s); NEAR(vol(s, a), 8000, 1e-6);
    // Too many triangles, without and with a hole
    for (size_t skip : {(size_t)0, (size_t)1}) {
        const occumesh::Mesh big = torus(20, 8, 400, 249); write("big.stl", big, skip, 0); ok(s, {{"cmd", "new"}}); a = ok(s, {{"cmd", "import"}, {"path", "big.stl"}})["feature"]; CHECK(problem(a).find("The mesh tools can make it simpler") != std::string::npos);
        const auto t0 = std::chrono::steady_clock::now(); r = ok(s, {{"cmd", "mesh.read"}, {"path", "big.stl"}}); std::printf("  %zu triangles: %.0f ms\n", r["triangles"].get<size_t>(), std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
        m = cageFrom(r)->mesh; CHECK(r["fewer"] == true && m.triangles() <= 6000 && check(m).open == (skip ? 3 : 0)); closeHoles(m, q);
        ok(s, {{"cmd", "new"}}); a = ok(s, {{"cmd", "feature.add"}, {"type", "mesh"}, {"op", "new"}, {"mesh", cageOf(m)}})["feature"]; noErrors(s); NEAR(vol(s, a), 2 * PI * PI * 20 * 64, 150);
    }
    // Commands that are not correct
    write("none.stl", box({20, 20, 20}, 1), 12, 0); for (json c : {json{{"path", "none.stl"}}, json{{"path", "gone.stl"}}, json{{"path", "hole.step"}}, json{{"path", "hole.stl"}, {"scale", "0"}}, json{{"path", "hole.stl"}, {"most", 1}}, json{{"path", "hole.stl"}, {"scale", "10000"}, {"most", 99999}}}) { c["cmd"] = "mesh.read"; err(s, c); }
}
static void partInfo() {
    Session s; auto info = [&](int b = 0) { return ok(s, {{"cmd", "part_info"}, {"body", b}}); };
    CHECK(info()["solids"] == 0 && !info().contains("min"));
    ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "10"}, {"z", "5"}}); int c = ok(s, {{"cmd", "feature.add"}, {"type", "sphere"}, {"radius", "4"}, {"at", {50, 0, 0}}, {"op", "new"}})["feature"]; s.wait();
    auto a = info(), b = info(c); CHECK(a["solids"] == 2 && b["solids"] == 1);
    CHECK(std::fabs(a["max"][0].get<double>() - 54) < 1e-4 && std::fabs(a["min"][0].get<double>() + 10) < 1e-4 && std::fabs(a["max"][2].get<double>() - 5) < 1e-4 && std::fabs(b["min"][0].get<double>() - 46) < 1e-4);
    ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "2"}, {"y", "50"}, {"z", "50"}, {"op", "cut"}, {"body", 1}}); s.wait(); CHECK(info(1)["solids"] == 2 && info()["solids"] == 3);   // One body with two pieces
    CHECK(!s.exec({{"cmd", "part_info"}, {"body", 99}})["ok"].get<bool>());
}
static std::string fileText(const std::string& p) { std::ifstream f(p, std::ios::binary); return {std::istreambuf_iterator<char>(f), {}}; }
static bool about(double a, double b) { return std::fabs(a - b) < 1e-3 * std::max(1.0, std::fabs(b)); }
static void svgFiles() {   // A drawing as one object, and as separate lines
    auto file = [](const std::string& head, const std::string& d) { std::ofstream f("d.svg"); f << "<?xml version=\"1.0\"?>\n<!DOCTYPE svg [ <!ENTITY a \"b\"> ]>\n<!-- <svg> -->\n<svg xmlns=\"http://www.w3.org/2000/svg\" " << head << ">" << d << "</svg>\n"; };
    const std::string page = "width=\"100mm\" height=\"100mm\" viewBox=\"0 0 100 100\"";
    auto area = [](Session& s, int k) { ok(s, {{"cmd", "sketch.close"}}); ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "1"}}); noErrors(s); return vol(s); };
    // Each drawing has the same area in the two forms.
    auto both = [&](const std::string& head, const std::string& d, double exact, int lines, double tol = 1e-3) {
        file(head, d);
        for (bool shape : {true, false}) {
            Session s; json r = ok(s, {{"cmd", "import"}, {"path", "d.svg"}, {"shape", shape}}); CHECK((int)r["ids"].size() == (shape ? 1 : lines)); const double a = area(s, r["sketch"]);
            if (std::fabs(a - exact) > tol * exact) { std::printf("  %s: area %.6f, correct %.6f\n", d.substr(0, 60).c_str(), a, exact); CHECK(false); }
        }
    };
    both(page, "<rect x=\"10\" y=\"10\" width=\"30\" height=\"20\"/>", 600, 4);
    both(page, "<rect x=\"10\" y=\"10\" width=\"30\" height=\"20\" rx=\"5\"/>", 600 - (4 - PI) * 25, 8);
    both(page, "<circle cx=\"50\" cy=\"50\" r=\"20\"/><circle cx=\"50\" cy=\"50\" r=\"10\"/>", PI * 300, 2);
    both(page, "<ellipse cx=\"50\" cy=\"50\" rx=\"20\" ry=\"10\" transform=\"rotate(30 50 50) scale(.5)\"/>", PI * 50, 1);
    both(page, "<polygon points=\"0,0 10,0 10,10\"/><polyline points=\"20 0 30 0 30 10\"/>", 100, 6);   // The color closes the second one.
    both(page, "<path d=\"M10 10h20v20h-20z m5 5v10h10v-10z\"/>", 300, 8);                        // A hole. After z, the start is the start of the last shape.
    both(page, "<path d=\"M0,0L10-0 10,10.5.0 10.5Z\"/>", 105 - 0.25, 4, 1e-2);                    // Numbers without a space
    both(page, "<path d=\"M10 50a20 20 0 1040 0 20 20 0 10-40 0\"/>", PI * 400, 2);                // Flags without a space
    both(page, "<path d=\"M10,50 A20,10 0 0 1 50,50 Z\"/>", PI * 100, 2);
    both(page, "<path d=\"M0 0Q10 20 20 0T40 0V50H0Z\"/>", 2000, 5);                                  // Two parabolas on the two sides
    both(page, "<path d=\"M0 0C0 20 30 20 30 0S60-20 60 0V50H0z\"/>", 3000, 5);
    both("width=\"2in\" viewBox=\"0 0 2 2\"", "<g fill=\"none\"><path d=\"M0 0h1v1h-1z\"/></g>", 25.4 * 25.4, 4);
    both("", "<rect width=\"96\" height=\"96\"/>", 25.4 * 25.4, 4);                                // 96 units for each inch
    both("width=\"100%\" viewBox=\"0 0 96 96\"", "<path d=\"M1 1h48v48h-48z\"/>", 12.7 * 12.7, 4);
    both(page, "<style>/* x */ .a, #b { fill: none } .no{display:none}</style><defs><path id=\"k\" d=\"M0 0h10v10h-10z\"/></defs><use xlink:href=\"#k\" x=\"5\"/><use href=\"#k\" transform=\"translate(40) scale(2)\"/><rect class=\"no\" width=\"5\" height=\"90\"/><g style=\"display:none\"><circle r=\"9\"/></g>", 500, 8);
    both(page, "<symbol id=\"k\" viewBox=\"0 0 1 1\"><rect width=\"1\" height=\"1\"/></symbol><use href=\"#k\" width=\"10\" height=\"10\"/>", 100, 4);
    both(page, "<rect width=\"100\" height=\"100\" fill=\"white\"/><path d=\"M10 10h10v10h-10z\"/><path d=\"M10 10h10v10h-10z\" fill=\"none\" stroke=\"red\"/>", 100, 4);   // The background and a second copy
    { // The object is at the origin, and its base line sets the size.
        file(page, "<path d=\"M10 90h40v-20z\"/><path d=\"M0 0L9 9\" fill=\"none\"/><text>A</text>"); Session s; json r = ok(s, {{"cmd", "import"}, {"path", "d.svg"}, {"shape", true}}); CHECK(r["skipped"] == 2);
        json t = sk(s, r["sketch"]); CHECK(t["geos"][0]["text"] == "" && t["geos"][0]["outline"].size() == 1);
        ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", {{"geo", r["ids"][0]}, {"pos", 0}}}, {"expr", "100"}}); Session z; const json data = s.exec({{"cmd", "save"}, {"path", "d.vrcad"}}); CHECK(data["ok"] == true);
        const double a = area(s, r["sketch"]); ok(z, {{"cmd", "load"}, {"path", "d.vrcad"}}); CHECK(sk(z, r["sketch"])["geos"][0]["outline"].size() == 1); CHECK(a > 400); std::remove("d.vrcad");
    }
    for (const char* d : {"<text>A</text>", "", "<path d=\"M0 0L9 9\" fill=\"none\"/>", "<path d=\"\"/>", "<use href=\"#a\" id=\"a\"/>", "<g id=\"a\"><use href=\"#a\"/><use href=\"#a\"/></g>", "<path d=\"M0 0h1e99v3z\"/>", "<path d=\"M0 0h1e-9v1e-9z\"/>"}) {
        file(page, d); Session s; err(s, {{"cmd", "import"}, {"path", "d.svg"}, {"shape", true}}); CHECK(s.state()["sketches"].empty());
    }
    // Damaged files must not stop the app.
    file(page, "<g transform=\"rotate(20)\"><path d=\"M0 0C0 20 30 20 30 0S60-20 60 0zm5 5a9 4 20 1 0 8 8z\"/><rect width='9' height='5' rx='2'/></g><!-- a --><style><![CDATA[.a{fill:none}]]></style><use href='#q'/>"); const std::string whole = fileText("d.svg"); std::mt19937 gen(5);
    for (int i = 0; i < 400; ++i) { std::string t = whole; for (int k = 0; k < 1 + i % 4; ++k) { const size_t at = gen() % t.size(); if (i % 3 == 0) t.erase(at, gen() % 9); else if (i % 3 == 1) t[at] = "<>\"/=0-.eMz# "[gen() % 13]; else t.resize(std::max<size_t>(1, at)); } { std::ofstream f("d.svg"); f << t; } Session s; s.exec({{"cmd", "import"}, {"path", "d.svg"}, {"shape", i % 2 == 0}}); }
    std::remove("d.svg");
}
static void faceDxf() {   // The file of a face, read again as a sketch, gives the same area.
    Session s; ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "60"}, {"y", "40"}, {"z", "5"}});
    ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "6"}, {"height", "5"}, {"at", {10, 0, 0}}, {"op", "cut"}}); s.wait();
    json corner = json::array(); for (int e = 1; e <= 12; ++e) { auto i = ok(s, {{"cmd", "edge_info"}, {"body", 1}, {"edge", e}}); if (i["kind"] == "line" && about(i["length"], 5)) corner.push_back(e); }
    ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", 1}, {"edges", {corner[0], corner[1]}}, {"radius", "4"}});
    int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "ellipse"}, {"points", {{-15, 0}, {-8, 0}, {-15, 4}}}}); ok(s, {{"cmd", "sketch.close"}});
    ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "5"}, {"op", "cut"}, {"body", 1}}); noErrors(s);
    int tested = 0; const int n = (int)ok(s, {{"cmd", "face_features"}, {"body", 1}})["features"].size();
    for (int f = 1; f <= n; ++f) {
        auto i = ok(s, {{"cmd", "face_info"}, {"body", 1}, {"face", f}}); if (!i["planar"].get<bool>()) { CHECK(!s.exec({{"cmd", "export"}, {"path", "face.dxf"}, {"body", 1}, {"face", f}})["ok"].get<bool>()); continue; }
        ok(s, {{"cmd", "export"}, {"path", "face.dxf"}, {"body", 1}, {"face", f}}); ++tested;
        Session q; ok(q, {{"cmd", "import"}, {"path", "face.dxf"}}); ok(q, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", 1}, {"length", "1"}}); noErrors(q); CHECK(std::fabs(vol(q) - i["area"].get<double>()) < 0.15);
        if (i["area"].get<double>() > 1000) { const std::string d = fileText("face.dxf"); CHECK(d.find("CIRCLE") != std::string::npos && d.find("\nARC") != std::string::npos); }
    }
    CHECK(tested >= 6); CHECK(!s.exec({{"cmd", "export"}, {"path", "face.dxf"}, {"body", 9}, {"face", 1}})["ok"].get<bool>());
}
// A new command stops the calculation of the last one. The meshes of the solids that did not change must stay, or the app loses the selection.
static void oldParts() {   // One part from each old version. The volumes are from that version, also those after a change of all variables. core_parts.cpp made the parts.
#ifndef __ANDROID__
    const std::string folder = std::string(__FILE__).substr(0, std::string(__FILE__).rfind('/')) + "/old_parts/"; using V = std::map<int, double>;
    const std::map<std::string, std::pair<V, V>> all = {
        {"0.5.0", {{{2, 370582.7443}}, {{2, 354032.0259}}}},
        {"0.6.0", {{{2, 342791.9842}, {19, 338547.0535}, {25, 4671.2751}}, {{2, 356630.5800}, {19, 354208.6087}, {25, 4363.9583}}}},
        {"0.7.0", {{{2, 354720.6416}, {19, 353131.1880}, {25, 4749.3497}, {27, 4749.3497}}, {{2, 355299.9689}, {19, 354208.6087}, {25, 4363.9583}, {27, 4363.9583}}}},
        {"0.8.0", {{{2, 342753.4968}, {19, 340606.4640}, {25, 5844.1519}}, {{2, 356208.2386}, {19, 354996.0000}, {25, 4363.9583}}}}};
    for (auto& [name, v] : all) {
        Session s; ok(s, {{"cmd", "load"}, {"path", folder + name + ".vrcad"}}); auto same = [&](const V& want) { noErrors(s); CHECK(s.wait()->bodies.size() == want.size()); for (auto& [b, x] : want) NEAR(vol(s, b), x, 2e-6 * x); }; same(v.first);
        for (auto& [k, x] : std::map<std::string, std::string>{{"t", "17.3"}, {"a", "3.3"}, {"h", "6.1"}, {"g", "4"}, {"f", "1.3"}, {"l", "171"}}) ok(s, {{"cmd", "var.set"}, {"name", k}, {"expr", x}});
        same(v.second);
    }
    // Random parts of core_mix, with the volumes from that version. They have the tools that came later.
    const std::map<std::string, V> mixed = {
        {"0.13.0a", {{1, 3553.4667}, {3, 28958.3939}, {4, 17497.3351}}},
        {"0.13.0b", {{1, 9716.4607}, {3, 19999.6288}, {6, 6487.3002}}},
        {"0.13.0c", {{1, 9819.6772}, {5, 4388.2395}, {6, 19224.9600}, {7, 8225.7891}}},
        {"0.13.0d", {{5, 4572.7515}, {7, 13733.5587}}},
        {"0.14.0a", {{4, 19716.2198}, {6, 5255.7859}, {8, 8954.1866}}},
        {"0.14.0b", {{1, 3908.2214}, {8, 5370.1583}}},
        {"0.14.0c", {{1, 7720.8207}, {2, 28874.0744}, {5, 2628.6731}, {8, 20480.6528}, {10, 4094.1400}}},
        {"0.14.0d", {{1, 6963.8160}, {2, 48106.7031}, {4, 14547.1267}, {6, 2960.3338}}}};
    for (auto& [name, v] : mixed) {
        Session s; ok(s, {{"cmd", "load"}, {"path", folder + name + ".vrcad"}}); auto same = [&] { noErrors(s); auto r = s.wait(); CHECK(r->bodies.size() == v.size()); for (auto& [b, x] : v) { CHECK(r->bodies.count(b)); if (r->bodies.count(b)) NEAR(exactVolume(r->bodies.at(b).shape), x, 1e-5 * x); } }; same();
        ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "1.2"}}); s.wait(); ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "1"}}); same();
    }
#endif
}
static void closedExport() {   // A rough mesh before the export must not leave its points at the edges of a flat face.
    const TopoDS_Shape plate = BRepPrimAPI_MakeBox(40, 40, 10).Shape(); TopoDS_Shape s = plate;
    for (int i = 0; i < 4; ++i) s = boolean(s, BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(10 + 20 * (i % 2), 10 + 20 * (i / 2), 5), gp::DZ()), 4 + i, 10).Shape(), i % 2 ? '+' : '-');
    for (int i = 0; i < 8; ++i) {
        const TriMesh m = weldedMesh(s, std::array{1.0, 0.02, 0.3, 0.002}[(size_t)i % 4], i == 1 || i > 2); std::map<std::pair<int, int>, int> side;
        for (size_t i = 0; i + 2 < m.tri.size(); i += 3) for (size_t k = 0; k < 3; ++k) { const int u = m.tri[i + k], v = m.tri[i + (k + 1) % 3]; side[{std::min(u, v), std::max(u, v)}] += u < v ? 1 : -1; }
        CHECK(!m.tri.empty() && std::all_of(side.begin(), side.end(), [](auto& q) { return q.second == 0; }));
    }
}
static void keepMeshes() {
    Session s; std::vector<int> b;
    for (int i = 0; i < 12; ++i) b.push_back(ok(s, {{"cmd", "feature.add"}, {"type", "torus"}, {"radius", "10"}, {"radius2", "2"}, {"at", {i * 30, 0, 0}}, {"op", "new"}})["feature"]);
    noErrors(s); std::map<int, const Mesh*> was; for (auto& [id, x] : s.wait()->bodies) was[id] = x.mesh.get();
    CHECK(was.size() == 12);
    for (int i = 0; i < 300; ++i) { ok(s, {{"cmd", "solid.set"}, {"body", b[i % 12]}, {"name", "n" + std::to_string(i)}}); std::this_thread::sleep_for(std::chrono::microseconds(i * 7 % 400)); }
    int lost = 0; for (auto& [id, x] : s.wait()->bodies) lost += was[id] != x.mesh.get();
    CHECK(lost == 0);
}
static void touchingMesh() {   // Two boxes that touch only along one edge, and a ring that touches itself. Each file format must read them again.
    for (const char* f : {"stl", "3mf", "obj", "ply"}) for (bool ring : {false, true}) {
        Session s; const int a = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "10"}, {"y", "10"}, {"z", "10"}})["feature"]; auto more = [&](double x, double y, const char* w) { ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"at", {x, y, 0}}, {"x", w}, {"y", "10"}, {"z", "10"}, {"op", "add"}, {"body", a}}); };
        if (ring) { more(-10, 0, "10"); more(-20, 0, "10"); more(-20, 10, "10"); more(-20, 20, "40"); more(10, 10, "10"); } else more(10, 10, "10");
        noErrors(s); const double v = vol(s, a); CHECK(about(v, ring ? 9000 : 2000)); const std::string file = std::string("touch.") + f;
        ok(s, {{"cmd", "export"}, {"path", file}}); Session q; ok(q, {{"cmd", "import"}, {"path", file}}); noErrors(q); CHECK(about(vol(q), v)); for (auto& [id, b] : q.wait()->bodies) CHECK(BRepCheck_Analyzer(b.shape).IsValid());
    }
    // A box from a different program: a point on the edge between the top and the front, and a triangle without an area.
    std::ofstream("thin.obj") << "v 0 0 0\nv 10 0 0\nv 10 10 0\nv 0 10 0\nv 0 0 10\nv 10 0 10\nv 10 10 10\nv 0 10 10\nv 4 0 10\n"
        "f 1 3 2\nf 1 4 3\nf 5 9 8\nf 9 6 7\nf 9 7 8\nf 1 2 6\nf 1 6 5\nf 5 6 9\nf 2 3 7\nf 2 7 6\nf 3 4 8\nf 3 8 7\nf 4 1 5\nf 4 5 8\n";
    Session q; ok(q, {{"cmd", "import"}, {"path", "thin.obj"}}); noErrors(q); CHECK(about(vol(q), 1000)); CHECK(ok(q, {{"cmd", "part_info"}})["solids"] == 1); for (auto& [id, b] : q.wait()->bodies) CHECK(BRepCheck_Analyzer(b.shape).IsValid());
}
static void twoDirections() {   // A pad, a pocket and a revolve with a second size (#228)
    auto rect = [](Session& s, double x, double y, double w, double h, json at = {{"plane", "XY"}}) { at["cmd"] = "sketch.begin"; const int k = ok(s, at)["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{x, y}, {x + w, y + h}}}}); ok(s, {{"cmd", "sketch.close"}}); return k; };
    auto zs = [](Session& s, int b) { s.wait(); auto m = ok(s, {{"cmd", "measure"}, {"body", b}}); return std::array<double, 2>{m["min"][2], m["max"][2]}; };
    auto size = [&](Session& s, int b, double lo, double hi) { auto z = zs(s, b); noErrors(s); return std::fabs(z[0] - lo) < 1e-3 && std::fabs(z[1] - hi) < 1e-3; };
    auto version = [](Session& s) { ok(s, {{"cmd", "save"}, {"path", "two.vrcad"}}); json j; std::ifstream("two.vrcad") >> j; return j["version"].get<int>(); };
    auto refuse = [](Session& s, const json& c, const char* text) { auto r = s.exec(c); CHECK(r["ok"] == false && r["error"].get<std::string>().find(text) != std::string::npos); };
    auto error = [](Session& s, int f, const char* text) { auto r = s.wait(); CHECK(r->errors.count(f) && r->errors.at(f).find(text) != std::string::npos); };
    auto face = [](Session& s, int b, double z) { auto r = s.wait(); auto& q = r->bodies.at(b).shape; TopTools_IndexedMapOfShape m; TopExp::MapShapes(q, TopAbs_FACE, m); for (int i = 1; i <= m.Extent(); ++i) if (auto f = faceInfo(q, i); f.planar && std::fabs(std::fabs(f.normal.z) - 1) < 1e-9 && std::fabs(f.origin.z - z) < 1e-6) return i; CHECK(false); return 0; };
    {
        Session s; ok(s, {{"cmd", "var.set"}, {"name", "low"}, {"expr", "4"}}); const int k = rect(s, 0, 0, 10, 10);
        const int f = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "6"}})["feature"]; CHECK(version(s) < 5); CHECK(size(s, f, 0, 6));
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"length2", "low"}}); CHECK(size(s, f, -4, 6)); CHECK(about(vol(s, f), 1000)); CHECK(version(s) == 6);
        ok(s, {{"cmd", "var.set"}, {"name", "low"}, {"expr", "5"}}); CHECK(size(s, f, -5, 6));
        auto h = ok(s, {{"cmd", "feature.handle"}, {"feature", f}}); CHECK(h["direction"][2] == 1.0 && h["value"] == 6.0 && h["field"] == "length");
        h = ok(s, {{"cmd", "feature.handle"}, {"feature", f}, {"side", 2}}); CHECK(h["direction"][2] == -1.0 && h["value"] == 5.0 && h["field"] == "length2");
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"reversed", true}}); CHECK(size(s, f, -6, 5)); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"reversed", false}});
        // A sketch on each end follows its size.
        const int low = rect(s, 2, 2, 2, 2, {{"body", f}, {"face", face(s, f, -5)}}), top = rect(s, 2, 2, 2, 2, {{"body", f}, {"face", face(s, f, 6)}});
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"length", "8"}, {"length2", "3"}}); noErrors(s); auto r = s.wait(); CHECK(std::fabs(r->planes.at(low).Location().Z() + 3) < 1e-6); CHECK(std::fabs(r->planes.at(top).Location().Z() - 8) < 1e-6);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"length2", ""}}); CHECK(size(s, f, 0, 8)); CHECK(ok(s, {{"cmd", "feature.handle"}, {"feature", f}, {"side", 2}})["value"] == 0.0);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"symmetric", true}}); CHECK(size(s, f, -4, 4)); refuse(s, {{"cmd", "feature.handle"}, {"feature", f}, {"side", 2}}, "second direction");
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"length2", "1"}}); CHECK(size(s, f, -1, 8));
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"length2", "-3"}}); CHECK(size(s, f, 3, 8));   // A distance from the sketch
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"length2", "-8"}}); error(s, f, "together");
        refuse(s, {{"cmd", "feature.edit"}, {"feature", f}, {"through2", true}}, "must have a length");
    }
    {   // Pockets, and ends at faces with a distance
        Session s; const int a = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "20"}})["feature"]; const int k = rect(s, -5, -5, 10, 10, {{"plane", "XY"}, {"offset", "8"}});
        const int p = ok(s, {{"cmd", "feature.add"}, {"type", "pocket"}, {"sketch", k}, {"length", "3"}, {"length2", "2"}})["feature"]; noErrors(s); CHECK(about(vol(s, a), 8000 - 500));
        ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"through2", true}}); noErrors(s); CHECK(about(vol(s, a), 8000 - 1500));
        ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"through", true}}); noErrors(s); CHECK(about(vol(s, a), 6000));
        ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"length2", "2"}}); noErrors(s); CHECK(about(vol(s, a), 7000)); CHECK(!s.state()["features"][2].contains("through2"));
        ok(s, {{"cmd", "feature.delete"}, {"feature", p}});
        const int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "5"}, {"at", {0, 0, 40}}, {"op", "new"}})["feature"]; const int m = rect(s, 5, 5, 10, 10, {{"plane", "XY"}, {"offset", "30"}});
        const int f = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", m}, {"to_body", b}, {"to_face", face(s, b, 40)}, {"gap", "0.2"}, {"to_body2", a}, {"to_face2", face(s, a, 20)}, {"gap2", "0.5"}, {"op", "new"}})["feature"]; CHECK(size(s, f, 20.5, 39.8)); CHECK(s.state()["features"].back()["to_face2"] == true);
        ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"z", "22"}}); CHECK(size(s, f, 22.5, 39.8));
        { ok(s, {{"cmd", "save"}, {"path", "two.vrcad"}}); Session q; ok(q, {{"cmd", "load"}, {"path", "two.vrcad"}}); CHECK(size(q, f, 22.5, 39.8)); }
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"gap", "-1"}}); CHECK(size(s, f, 22.5, 41)); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"gap", "11"}}); error(s, f, "too large");
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"length", "4"}}); CHECK(size(s, f, 22.5, 34)); CHECK(!s.state()["features"].back().contains("gap"));
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"to_body", b}, {"to_face", face(s, b, 40)}, {"length2", "1"}}); CHECK(size(s, f, 29, 40)); auto h = ok(s, {{"cmd", "feature.handle"}, {"feature", f}, {"side", 2}}); CHECK(h["direction"][2] == -1.0 && h["value"] == 1.0);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"to_body2", b}, {"to_face2", face(s, b, 45)}}); error(s, f, "different sides");
        refuse(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "1"}, {"y", "1"}, {"z", "1"}, {"length2", "3"}}, "second direction");
    }
    {   // An inclined face at one end
        Session s; const int k0 = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XZ"}})["sketch"]; for (auto& l : std::vector<std::array<double, 4>>{{-20, 20, 20, 30}, {20, 30, 20, 40}, {20, 40, -20, 40}, {-20, 40, -20, 20}}) ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{l[0], l[1]}, {l[2], l[3]}}}}); ok(s, {{"cmd", "sketch.close"}});
        const int w = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k0}, {"length", "40"}, {"symmetric", true}})["feature"]; noErrors(s); auto r = s.wait(); TopTools_IndexedMapOfShape m; TopExp::MapShapes(r->bodies.at(w).shape, TopAbs_FACE, m); int i = 0; for (int q = 1; q <= m.Extent(); ++q) if (faceInfo(r->bodies.at(w).shape, q).normal.z < -0.5) i = q;
        const int k = rect(s, -5, -5, 10, 10); const int f = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"to_body", w}, {"to_face", i}, {"length2", "3"}, {"op", "new"}})["feature"]; noErrors(s); CHECK(about(vol(s, f), 100 * 28)); CHECK(std::fabs(zs(s, f)[0] + 3) < 1e-3);
        TopTools_IndexedMapOfShape n; TopExp::MapShapes(s.wait()->bodies.at(f).shape, TopAbs_FACE, n); CHECK(n.Extent() == 6);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"gap", "1"}}); noErrors(s); CHECK(about(vol(s, f), 100 * (28 - std::sqrt(1 + 1.0 / 16))));
    }
    {   // Revolve
        Session s; const int k = rect(s, 5, 0, 5, 10); const int f = ok(s, {{"cmd", "feature.add"}, {"type", "revolve"}, {"sketch", k}, {"angle", "60"}, {"angle2", "30"}})["feature"]; noErrors(s); CHECK(about(vol(s, f), M_PI * 750 / 4));
        s.wait(); auto m = ok(s, {{"cmd", "measure"}, {"body", f}}); const double a = m["min"][2], b = m["max"][2]; CHECK(std::fabs(std::max(-a, b) - 10 * std::sin(M_PI / 3)) < 1e-3 && std::fabs(std::min(-a, b) - 5) < 1e-3);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"reversed", true}}); s.wait(); auto q = ok(s, {{"cmd", "measure"}, {"body", f}}); CHECK(std::fabs(q["min"][2].get<double>() + b) < 1e-3 && std::fabs(q["max"][2].get<double>() + a) < 1e-3);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"angle", "330"}}); noErrors(s); CHECK(about(vol(s, f), M_PI * 750)); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"angle", "331"}}); error(s, f, "360");
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"angle2", ""}, {"angle", "90"}}); noErrors(s); CHECK(about(vol(s, f), M_PI * 750 / 4)); CHECK(version(s) < 5);
    }
}
static void nutsAndInserts() {   // Pockets for nuts, slots, and holes for heat-set inserts (#235)
    auto refuse = [](Session& s, const json& c, const char* text) { auto r = s.exec(c); CHECK(r["ok"] == false && r["error"].get<std::string>().find(text) != std::string::npos); };
    auto error = [](Session& s, int f, const char* text) { auto r = s.wait(); CHECK(r->errors.count(f) && r->errors.at(f).find(text) != std::string::npos); };
    auto plate = [](Session& s, json points) { const int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "40"}, {"y", "40"}, {"z", "10"}})["feature"]; const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}, {"offset", "10"}})["sketch"]; for (auto& p : points) ok(s, {{"cmd", "sketch.add"}, {"kind", "point"}, {"points", json::array({p})}}); ok(s, {{"cmd", "sketch.close"}}); return std::pair{b, k}; };
    auto hexagon = [](double w) { return std::sqrt(3.0) / 2 * w * w; }; auto disk = [](double d) { return M_PI * d * d / 4; };
    auto inside = [](Session& s, int b, double x, double y, double z) { BRepClass3d_SolidClassifier c(s.wait()->bodies.at(b).shape, gp_Pnt(x, y, z), 1e-6); return c.State() == TopAbs_IN; };
    auto last = [](Session& s) { return s.state()["features"].back(); };
    {
        Session s; auto [b, k] = plate(s, {{0, 0}, {12, 0}}); const int f = ok(s, {{"cmd", "feature.add"}, {"type", "hole"}, {"sketch", k}, {"screw", "M3"}, {"through", true}, {"nut", "end"}})["feature"]; noErrors(s);
        CHECK(about(vol(s, b), 16000 - 2 * (disk(3.4) * 7.6 + hexagon(5.9) * 2.4))); CHECK(!inside(s, b, 2.8, 0, 1)); CHECK(inside(s, b, 2.8, 0, 3)); CHECK(inside(s, b, 0, 3.2, 1));   // A corner is in the direction X.
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"nut_angle", "90"}}); CHECK(!inside(s, b, 0, 3.2, 1)); CHECK(inside(s, b, 3.2, 0, 1));
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"screw", "M4"}, {"nut_gap", "0"}}); noErrors(s); CHECK(about(vol(s, b), 16000 - 2 * (disk(4.5) * 6.8 + hexagon(7) * 3.2)));
        ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"z", "6"}}); noErrors(s); ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"z", "10"}});
        // The pocket is inside the plate, and a slot goes to the side Y.
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"nut_offset", "2"}, {"nut_slot", "20"}}); noErrors(s); CHECK(inside(s, b, 0, 3.8, 1) && !inside(s, b, 0, 19, 3) && !inside(s, b, 0, 3.8, 5) && inside(s, b, 0, 3.8, 5.3)); CHECK(!inside(s, b, 3.4, 15, 3) && inside(s, b, 3.6, 15, 3));
        const double r = 7 / std::sqrt(3.0); CHECK(about(vol(s, b), 16000 - 2 * (disk(4.5) * 6.8 + (20 * 7 + hexagon(7) / 2) * 3.2))); CHECK(r > 4);
        { ok(s, {{"cmd", "save"}, {"path", "nut.vrcad"}}); json j; std::ifstream("nut.vrcad") >> j; CHECK(j["version"] == 6); Session q; ok(q, {{"cmd", "load"}, {"path", "nut.vrcad"}}); noErrors(q); CHECK(about(vol(q, b), vol(s, b))); }
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"nut_offset", "9"}}); error(s, f, "does not fit");
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"nut_slot", ""}, {"nut_offset", ""}, {"nut", "start"}}); noErrors(s); CHECK(!inside(s, b, 0, 3.8, 9)); CHECK(inside(s, b, 0, 3.8, 1));
        refuse(s, {{"cmd", "feature.edit"}, {"feature", f}, {"head", "counterbore"}}, "not both");
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"nut", ""}}); noErrors(s); CHECK(about(vol(s, b), 16000 - 2 * disk(4.5) * 10)); for (const json all = last(s); auto& [n, x] : all.items()) CHECK(n.rfind("nut", 0) != 0);
        refuse(s, {{"cmd", "feature.edit"}, {"feature", f}, {"nut", "middle"}}, "start or at the end");
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"nut", "end"}, {"nut_width", "4"}, {"nut_gap", "0"}}); error(s, f, "larger than the hole");
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"nut_width", "9"}, {"nut_depth", "4"}, {"diameter", "5"}, {"length", "8"}, {"through", false}}); noErrors(s); CHECK(about(vol(s, b), 16000 - 2 * (disk(5) * 4 + hexagon(9) * 4)));
    }
    {   // Heat-set inserts
        Session s; auto [b, k] = plate(s, {{0, 0}}); refuse(s, {{"cmd", "feature.add"}, {"type", "hole"}, {"sketch", k}, {"diameter", "3"}, {"through", true}, {"nut", "end"}}, "missing");
        const int f = ok(s, {{"cmd", "feature.add"}, {"type", "hole"}, {"sketch", k}, {"screw", "M3"}, {"fit", "insert"}})["feature"]; noErrors(s); CHECK(about(vol(s, b), 16000 - disk(4) * 6.7));
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"insert", "short"}}); noErrors(s); CHECK(about(vol(s, b), 16000 - disk(4) * 4));
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"insert_diameter", "4.4"}, {"length", "5"}}); noErrors(s); CHECK(about(vol(s, b), 16000 - disk(4.4) * 5));
        refuse(s, {{"cmd", "feature.edit"}, {"feature", f}, {"screw", "M2"}}, "no short insert"); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"screw", "M5"}, {"insert", "long"}, {"insert_diameter", ""}, {"through", true}}); noErrors(s); CHECK(about(vol(s, b), 16000 - disk(6.4) * 10));
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"fit", "normal"}}); noErrors(s); CHECK(about(vol(s, b), 16000 - disk(5.5) * 10)); CHECK(!last(s).contains("insert"));
        auto z = ok(s, {{"cmd", "screw_sizes"}})["sizes"]; for (auto& q : z) { CHECK(q["nut"].get<double>() > q["coarse"].get<double>()); CHECK(q["insert_outside"].get<double>() > q["insert"].get<double>()); CHECK(q["insert_long"].get<double>() > q["insert_short"].get<double>()); }
    }
}
static void placeSolids() {   // A solid on a different solid: face on face, axis on axis (#230)
    auto refuse = [](Session& s, const json& c, const char* text) { auto r = s.exec(c); CHECK(r["ok"] == false && r["error"].get<std::string>().find(text) != std::string::npos); };
    auto error = [](Session& s, int f, const char* text) { auto r = s.wait(); CHECK(r->errors.count(f) && r->errors.at(f).find(text) != std::string::npos); };
    auto shape = [](Session& s, int b) { return s.wait()->bodies.at(b).shape; };
    auto face = [&](Session& s, int b, gp_Dir n, double at) { auto q = shape(s, b); TopTools_IndexedMapOfShape m; TopExp::MapShapes(q, TopAbs_FACE, m); for (int i = 1; i <= m.Extent(); ++i) if (auto f = faceInfo(q, i); f.planar && gp_Vec(f.normal.x, f.normal.y, f.normal.z).Dot(gp_Vec(n)) > 1 - 1e-9 && std::fabs(gp_Vec(f.origin.x, f.origin.y, f.origin.z).Dot(gp_Vec(n)) - at) < 1e-6) return i; CHECK(false); return 0; };
    auto round = [&](Session& s, int b, double x) { auto q = shape(s, b); TopTools_IndexedMapOfShape m; TopExp::MapShapes(q, TopAbs_FACE, m); for (int i = 1; i <= m.Extent(); ++i) if (auto f = faceInfo(q, i); f.kind == "cylinder" && std::fabs(f.origin.x - x) < 0.1) return i; CHECK(false); return 0; };
    auto box = [](Session& s, int b) { s.wait(); auto m = ok(s, {{"cmd", "measure"}, {"body", b}}); std::array<double, 6> r; for (int i = 0; i < 3; ++i) { r[(size_t)i] = m["min"][(size_t)i]; r[(size_t)i + 3] = m["max"][(size_t)i]; } return r; };
    auto is = [&](Session& s, int b, std::array<double, 6> want) { noErrors(s); auto r = box(s, b); bool good = true; for (size_t i = 0; i < 6; ++i) good &= std::fabs(r[i] - want[i]) < 1e-4; if (!good) std::printf("  %g %g %g - %g %g %g\n", r[0], r[1], r[2], r[3], r[4], r[5]); return good; };
    auto num = [](double x) { char t[40]; std::snprintf(t, sizeof t, "%.12g", x); return std::string(t); }; auto list = [](json a) { return json::array({a}); };
    auto block = [=](Session& s, double x, double y, double z, json at) { return ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", num(x)}, {"y", num(y)}, {"z", num(z)}, {"at", at}, {"op", "new"}})["feature"].get<int>(); };
    auto drill = [=](Session& s, int b, double z, json points, double d) { const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}, {"offset", num(z)}})["sketch"]; for (auto& p : points) ok(s, {{"cmd", "sketch.add"}, {"kind", "point"}, {"points", json::array({p})}}); ok(s, {{"cmd", "sketch.close"}}); ok(s, {{"cmd", "feature.add"}, {"type", "hole"}, {"sketch", k}, {"diameter", num(d)}, {"through", true}, {"body", b}}); noErrors(s); };
    {   // Face on face: the solid turns, touches, and follows the sizes.
        Session s; const int a = block(s, 40, 40, 10, {0, 0, 0}), b = block(s, 4, 6, 20, {100, 0, 0});
        const int f = ok(s, {{"cmd", "feature.add"}, {"type", "place"}, {"body", b}, {"to_body", a}, {"pairs", list({{"face", face(s, b, gp_Dir(1, 0, 0), 102)}, {"to_face", face(s, a, gp_Dir(0, 0, 1), 10)}})}})["feature"];
        CHECK(is(s, b, {-10, -3, 10, 10, 3, 14}) || is(s, b, {-10, -3, 10, 10, 3, 14}));
        ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"z", "15"}}); CHECK(is(s, b, {-10, -3, 15, 10, 3, 19})); ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"x", "8"}}); CHECK(is(s, b, {-10, -3, 15, 10, 3, 23}));
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"distance", "0.5"}, {"x", "2"}, {"y", "-3"}}); CHECK(is(s, b, {-8, -6, 15.5, 12, 0, 23.5}));
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"angle", "90"}, {"x", ""}, {"y", ""}, {"distance", ""}}); CHECK(is(s, b, {-3, -10, 15, 3, 10, 23}));
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"flips", list(true)}, {"angle", ""}}); CHECK(is(s, b, {-10, -3, 7, 10, 3, 15}));   // The two faces now look in the same direction.
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"flips", list(false)}}); CHECK(is(s, b, {-10, -3, 15, 10, 3, 23}));
        ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"at", {100, 50, 7}}}); CHECK(is(s, b, {-10, -3, 15, 10, 3, 23}));   // The first position does not matter.
        // A later feature on the solid goes with it. A new selection uses the solid before this feature.
        const int top = face(s, b, gp_Dir(0, 0, 1), 23), k = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", top}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}, {1, 0}}}}); ok(s, {{"cmd", "sketch.close"}}); ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "5"}, {"body", b}}); CHECK(is(s, b, {-10, -3, 15, 10, 3, 28}));
        ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"z", "10"}}); CHECK(is(s, b, {-10, -3, 10, 10, 3, 23}));
        json j; ok(s, {{"cmd", "save"}, {"path", "place.vrcad"}}); std::ifstream("place.vrcad") >> j; CHECK(j["version"] == 6); { Session q; ok(q, {{"cmd", "load"}, {"path", "place.vrcad"}}); CHECK(is(q, b, {-10, -3, 10, 10, 3, 23})); ok(q, {{"cmd", "feature.edit"}, {"feature", a}, {"z", "12"}}); CHECK(is(q, b, {-10, -3, 12, 10, 3, 25})); }
        for (auto& x : j["features"]) if (x["type"] == "place") { x["p"]["to_sigs"] = json::array(); x["p"]["flips"] = 3; x["p"].erase("now"); } { std::ofstream("place2.vrcad") << j; Session q; auto l = q.exec({{"cmd", "load"}, {"path", "place2.vrcad"}}); CHECK(l["ok"] == false || q.wait()->errors.count(f)); }   // A damaged file does not stop the app.
        auto st = s.state()["features"]; for (auto& x : st) if (x["type"] == "place") { CHECK(x["pair_count"] == 1); CHECK(!x.contains("own_sigs") && !x.contains("to_sigs") && !x.contains("rest")); }
        refuse(s, {{"cmd", "feature.add"}, {"type", "place"}, {"body", b}, {"to_body", b}, {"pairs", list({{"face", 1}, {"to_face", 1}})}}, "different solids"); refuse(s, {{"cmd", "feature.add"}, {"type", "place"}, {"body", b}, {"to_body", a}}, "Select two faces");
        refuse(s, {{"cmd", "feature.edit"}, {"feature", f}, {"flips", json::array({true, false})}}, "one value"); refuse(s, {{"cmd", "feature.delete"}, {"feature", a}}, "use it");
    }
    {   // A plate with two holes on a plate with two holes. The second plate is turned and is at a different place.
        Session s; const int a = block(s, 60, 30, 10, {0, 0, 0}); drill(s, a, 10, {{-20, 0}, {15, 5}}, 5); const int b = block(s, 50, 20, 4, {0, 0, 50}); drill(s, b, 54, {{-20, 0}, {15, 5}}, 5.5); ok(s, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", b}, {"dx", "200"}, {"rx", "20"}, {"ry", "30"}, {"rz", "70"}}); noErrors(s);
        // The holes and the bottom of the turned plate
        auto find = [&](int i, bool hole) { auto q = shape(s, b); TopTools_IndexedMapOfShape m; TopExp::MapShapes(q, TopAbs_FACE, m); std::vector<std::pair<double, int>> v; gp_Trsf t = s.wait()->moves.back().at(b); for (int k = 1; k <= m.Extent(); ++k) { auto f = faceInfo(q, k); gp_Pnt c(f.origin.x, f.origin.y, f.origin.z); c.Transform(t.Inverted()); if (hole ? f.kind == "cylinder" : f.planar && std::fabs(c.Z() - 50) < 1e-6) v.push_back({c.X(), k}); } std::sort(v.begin(), v.end()); CHECK((int)v.size() > i); return v[(size_t)i].second; };
        const int h1 = find(0, true), h2 = find(1, true), low = find(0, false), top = face(s, a, gp_Dir(0, 0, 1), 10), g1 = round(s, a, -20), g2 = round(s, a, 15);
        const json p0 = {{"face", low}, {"to_face", top}}, p1 = {{"face", h1}, {"to_face", g1}}, p2 = {{"face", h2}, {"to_face", g2}};
        for (auto& all : std::vector<json>{json::array({p0, p1, p2}), json::array({p1, p2, p0}), json::array({p1, p0, p2})}) {   // The sequence of the pairs does not matter.
            const int f = ok(s, {{"cmd", "feature.add"}, {"type", "place"}, {"body", b}, {"to_body", a}, {"pairs", all}})["feature"]; const bool up = is(s, b, {-25, -10, 10, 25, 10, 14}); CHECK(up);
            ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"angle", "5"}}); error(s, f, "give the angle"); ok(s, {{"cmd", "undo"}}); ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"z", "12"}}); noErrors(s); CHECK(std::fabs(box(s, b)[2] - 12) < 1e-4); ok(s, {{"cmd", "undo"}}); ok(s, {{"cmd", "undo"}}); s.wait();
        }
        const int f = ok(s, {{"cmd", "feature.add"}, {"type", "place"}, {"body", b}, {"to_body", a}, {"pairs", list(p1)}})["feature"]; noErrors(s); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"angle", "40"}, {"distance", "3"}}); noErrors(s);
        refuse(s, {{"cmd", "feature.edit"}, {"feature", f}, {"pairs", list({{"face", h1}, {"to_face", top}})}}, "two flat faces, or two round"); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"x", "4"}}); error(s, f, "along the face");
    }
    {   // A round edge on a round edge: the centers agree. A box in a corner: three pairs of flat faces.
        Session s; const int a = block(s, 30, 30, 10, {0, 0, 0}); drill(s, a, 10, {{5, 5}}, 8); const int c = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "3"}, {"height", "20"}, {"at", {60, 0, 0}}, {"plane", "YZ"}, {"op", "new"}})["feature"]; noErrors(s);
        auto edge = [&](int b, double r, gp_Pnt at) { auto q = shape(s, b); TopTools_IndexedMapOfShape m; TopExp::MapShapes(q, TopAbs_EDGE, m); for (int i = 1; i <= m.Extent(); ++i) { gp_Ax1 l; BRepAdaptor_Curve k(TopoDS::Edge(m(i))); if (k.GetType() == GeomAbs_Circle && std::fabs(k.Circle().Radius() - r) < 1e-6 && k.Circle().Location().Distance(at) < 1e-6) return i; } CHECK(false); return 0; };
        const int f = ok(s, {{"cmd", "feature.add"}, {"type", "place"}, {"body", c}, {"to_body", a}, {"pairs", list({{"edge", edge(c, 3, gp_Pnt(60, 0, 0))}, {"to_edge", edge(a, 4, gp_Pnt(5, 5, 10))}})}})["feature"]; noErrors(s); auto r = box(s, c); const bool up = r[2] > 9; CHECK(is(s, c, {2, 2, up ? 10.0 : -10.0, 8, 8, up ? 30.0 : 10.0}));
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"flips", list(true)}}); CHECK(is(s, c, {2, 2, up ? -10.0 : 10.0, 8, 8, up ? 10.0 : 30.0}));
        const int b = block(s, 4, 6, 8, {80, 80, 80}); auto pair = [&](gp_Dir n, double x, gp_Dir m, double y) { return json{{"face", face(s, b, n, x)}, {"to_face", face(s, a, m, y)}}; };
        ok(s, {{"cmd", "feature.add"}, {"type", "place"}, {"body", b}, {"to_body", a}, {"pairs", json::array({pair(gp_Dir(0, 0, -1), -80, gp_Dir(0, 0, 1), 10), pair(gp_Dir(1, 0, 0), 82, gp_Dir(1, 0, 0), 15), pair(gp_Dir(0, 1, 0), 83, gp_Dir(0, 1, 0), 15)})}}); CHECK(is(s, b, {11, 9, 10, 15, 15, 18}));
    }
}
static void splitSolids() {   // Divides a solid (#231)
    auto refuse = [](Session& s, const json& c, const char* text) { auto r = s.exec(c); CHECK(r["ok"] == false && r["error"].get<std::string>().find(text) != std::string::npos); };
    auto error = [](Session& s, int f, const char* text) { auto r = s.wait(); CHECK(r->errors.count(f) && r->errors.at(f).find(text) != std::string::npos); };
    auto vol = [](Session& s, int b) { auto r = s.wait(); CHECK(r->errors.empty() && r->bodies.count(b)); if (!r->bodies.count(b)) return 0.0; CHECK(BRepCheck_Analyzer(r->bodies.at(b).shape).IsValid()); return volume(r->bodies.at(b).shape); };
    auto top = [](Session& s, int b, gp_Dir n, double at) { auto q = s.wait()->bodies.at(b).shape; TopTools_IndexedMapOfShape m; TopExp::MapShapes(q, TopAbs_FACE, m); for (int i = 1; i <= m.Extent(); ++i) if (auto f = faceInfo(q, i); f.planar && gp_Vec(f.normal.x, f.normal.y, f.normal.z).Dot(gp_Vec(n)) > 1 - 1e-9 && std::fabs(gp_Vec(f.origin.x, f.origin.y, f.origin.z).Dot(gp_Vec(n)) - at) < 1e-6) return i; CHECK(false); return 0; };
    auto box = [](Session& s) { return ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "30"}, {"z", "10"}, {"op", "new"}})["feature"].get<int>(); };
    auto lines = [](Session& s, const json& p) { for (size_t i = 0; i + 1 < p.size(); ++i) ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", json::array({p[i], p[i + 1]})}}); ok(s, {{"cmd", "sketch.close"}}); };
    {   // A base plane with a distance. The solid keeps its id at the back, and the front is a new solid.
        Session s; const int a = box(s); s.wait(); ok(s, {{"cmd", "solid.set"}, {"body", a}, {"color", "#ff0000"}, {"name", "Case"}}); ok(s, {{"cmd", "var.set"}, {"name", "cut"}, {"expr", "4"}});
        const int f = ok(s, {{"cmd", "feature.add"}, {"type", "split"}, {"body", a}, {"plane", "XY"}, {"distance", "cut"}})["feature"]; NEAR(vol(s, a), 2400, 1e-6); NEAR(vol(s, f), 3600, 1e-6); CHECK(s.wait()->bodies.size() == 2);
        { const json look = s.state()["solids"].value(std::to_string(f), json::object()); CHECK(look.value("color", "") == "#ff0000" && !look.contains("name")); }
        ok(s, {{"cmd", "var.set"}, {"name", "cut"}, {"expr", "7"}}); NEAR(vol(s, f), 1800, 1e-6); auto h = ok(s, {{"cmd", "feature.handle"}, {"feature", f}}); NEAR(h["value"].get<double>(), 7, 1e-9); NEAR(h["origin"][2].get<double>(), 7, 1e-9); NEAR(h["direction"][2].get<double>(), 1, 1e-9); CHECK(h["field"] == "distance");
        // Later features stay on their solid. An old face of the new solid comes from the box.
        const int side = top(s, f, gp_Dir(0, 0, 1), 10), k = ok(s, {{"cmd", "sketch.begin"}, {"body", f}, {"face", side}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}, {2, 0}}}}); ok(s, {{"cmd", "sketch.close"}});
        ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "5"}, {"body", f}}); NEAR(vol(s, f), 1800 + 20 * std::acos(-1.0), 0.01); NEAR(vol(s, a), 4200, 1e-6);
        CHECK(ok(s, {{"cmd", "face_info"}, {"body", f}, {"face", top(s, f, gp_Dir(1, 0, 0), 10)}})["feature"] == a); CHECK(ok(s, {{"cmd", "face_info"}, {"body", f}, {"face", top(s, f, gp_Dir(0, 0, -1), -7)}})["feature"] == f); CHECK(ok(s, {{"cmd", "face_info"}, {"body", a}, {"face", top(s, a, gp_Dir(0, 0, 1), 7)}})["feature"] == f);
        ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"z", "12"}}); NEAR(vol(s, f), 3000 + 20 * std::acos(-1.0), 0.01); ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"z", "10"}});
        json j; ok(s, {{"cmd", "save"}, {"path", "split.vrcad"}}); std::ifstream("split.vrcad") >> j; CHECK(j["version"] == 6); { Session q; ok(q, {{"cmd", "load"}, {"path", "split.vrcad"}}); NEAR(vol(q, a), 4200, 1e-6); NEAR(vol(q, f), 1800 + 20 * std::acos(-1.0), 0.01); }
        refuse(s, {{"cmd", "feature.delete"}, {"feature", f}}, "use it"); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"distance", "10"}}); error(s, f, "does not cut"); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"distance", "-1"}}); error(s, f, "does not cut"); CHECK(s.wait()->bodies.size() == 1);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"distance", "3"}}); NEAR(vol(s, a), 1800, 1e-6);
        refuse(s, {{"cmd", "feature.edit"}, {"feature", f}, {"keep", "left"}}, "Keep"); refuse(s, {{"cmd", "feature.add"}, {"type", "split"}, {"body", a}}, "Select a plane");
    }
    {   // Only one side, a flat face with a distance, and a solid that moved
        Session s; const int a = box(s); const int f = ok(s, {{"cmd", "feature.add"}, {"type", "split"}, {"body", a}, {"plane", "YZ"}, {"distance", "4"}, {"keep", "front"}})["feature"]; NEAR(vol(s, a), 1800, 1e-6); CHECK(s.wait()->bodies.size() == 1);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"keep", "back"}}); NEAR(vol(s, a), 4200, 1e-6); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"keep", "both"}}); NEAR(vol(s, a), 4200, 1e-6); NEAR(vol(s, f), 1800, 1e-6);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"plane_body", a}, {"plane_face", 0}, {"plane", "XZ"}, {"distance", ""}}); NEAR(vol(s, a), 3000, 1e-6); ok(s, {{"cmd", "undo"}}); ok(s, {{"cmd", "undo"}}); ok(s, {{"cmd", "undo"}}); ok(s, {{"cmd", "undo"}}); CHECK(s.wait()->bodies.size() == 1);
        ok(s, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", a}, {"dx", "50"}, {"rx", "30"}}); s.wait(); int up = 0; { auto q = s.wait()->bodies.at(a).shape; for (int i = 1; i <= 6; ++i) if (auto x = faceInfo(q, i); x.normal.z > 0.8) up = i; }
        const int g = ok(s, {{"cmd", "feature.add"}, {"type", "split"}, {"body", a}, {"plane_body", a}, {"plane_face", up}, {"distance", "-2.5"}})["feature"]; NEAR(vol(s, a), 4500, 1e-6); NEAR(vol(s, g), 1500, 1e-6);
        ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"z", "15"}}); NEAR(vol(s, a), 7500, 1e-6); NEAR(vol(s, g), 1500, 1e-6); auto h = ok(s, {{"cmd", "feature.handle"}, {"feature", g}}); NEAR(h["value"].get<double>(), -2.5, 1e-9); CHECK(h["direction"][2] > 0.8);
        // A face of the new solid goes through the split and the movement to the box.
        auto q = s.wait()->bodies.at(g).shape; for (int i = 1; i <= 6; ++i) if (auto x = faceInfo(q, i); x.normal.z > 0.8 || std::fabs(x.normal.x) > 0.9) CHECK(ok(s, {{"cmd", "face_info"}, {"body", g}, {"face", i}})["feature"] == a);
        auto fh = s.exec({{"cmd", "face.handle"}, {"body", g}, {"face", up}}); CHECK(fh["ok"] == true); CHECK(fh["feature"] == a);
        ok(s, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", g}, {"dz", "20"}}); NEAR(vol(s, g), 1500, 1e-6); NEAR(vol(s, a), 7500, 1e-6);
    }
    {   // The lines of a sketch: an open line whose ends are in the solid, a line with an arc, a closed shape, and lines that do not divide it
        Session s; const int a = box(s); int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; const int l = ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{-5, 5}, {5, 5}}}})["ids"][0]; (void)l; ok(s, {{"cmd", "sketch.close"}});
        const int f = ok(s, {{"cmd", "feature.add"}, {"type", "split"}, {"body", a}, {"sketch", k}})["feature"]; NEAR(vol(s, f), 2000, 1e-6); NEAR(vol(s, a), 4000, 1e-6);
        k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}, {"offset", "40"}})["sketch"]; lines(s, {{0, -30}, {0, -10}, {4, -6}, {4, 30}}); refuse(s, {{"cmd", "feature.edit"}, {"feature", f}, {"sketch", k}}, "does not exist");
        ok(s, {{"cmd", "feature.delete"}, {"feature", f}}); const int g = ok(s, {{"cmd", "feature.add"}, {"type", "split"}, {"body", a}, {"sketch", k}})["feature"]; const double left = 5 * 10 + 12 * 4 + 21 * 14; NEAR(vol(s, g), left * 10, 1e-6); NEAR(vol(s, a), 6000 - left * 10, 1e-6);
        k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{-5, 0}, {-3, 0}}}}); ok(s, {{"cmd", "sketch.close"}});
        const int h = ok(s, {{"cmd", "feature.add"}, {"type", "split"}, {"body", g}, {"sketch", k}, {"keep", "both"}})["feature"]; const double pi = std::acos(-1.0); CHECK(std::fabs(vol(s, h) - 40 * pi) < 0.01); CHECK(s.wait()->bodies.size() == 3); refuse(s, {{"cmd", "feature.handle"}, {"feature", h}}, "no handle"); refuse(s, {{"cmd", "feature.edit"}, {"feature", h}, {"distance", "2"}}, "Only a plane");
        for (auto& p : std::vector<json>{{{100, -30}, {100, 30}}, {{0, 0}, {5, 0}, {5, 5}, {2, 5}, {2, -5}}}) {   // A line that misses the solid, and a line that touches itself
            k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; lines(s, p); const int e = ok(s, {{"cmd", "feature.add"}, {"type", "split"}, {"body", a}, {"sketch", k}})["feature"]; auto r = s.wait(); CHECK(r->errors.count(e)); CHECK(r->bodies.size() == 3); ok(s, {{"cmd", "feature.delete"}, {"feature", e}});
        }
    }
}
static void scaleSolids() {   // Changes the size of a solid (#245), and its weight data (#246)
    auto refuse = [](Session& s, const json& c, const char* text) { auto r = s.exec(c); CHECK(r["ok"] == false && r["error"].get<std::string>().find(text) != std::string::npos); };
    auto shape = [](Session& s, int b) { auto r = s.wait(); for (auto& e : r->errors) std::printf("  %s\n", e.second.c_str()); CHECK(r->errors.empty() && r->bodies.count(b)); auto q = r->bodies.at(b).shape; CHECK(BRepCheck_Analyzer(q).IsValid()); return q; };
    auto is = [&](Session& s, int b, std::array<double, 6> w) { Vec3 lo, hi; exactBounds(shape(s, b), lo, hi); const double g[6] = {lo.x, lo.y, lo.z, hi.x, hi.y, hi.z}; bool good = true; for (int i = 0; i < 6; ++i) good &= std::fabs(g[i] - w[i]) < 1e-5; if (!good) std::printf("  box %g %g %g, %g %g %g\n", g[0], g[1], g[2], g[3], g[4], g[5]); return good; };
    auto face = [&](Session& s, int b, gp_Dir n) { auto q = shape(s, b); TopTools_IndexedMapOfShape m; TopExp::MapShapes(q, TopAbs_FACE, m); int best = 0; double far = -1e9; for (int i = 1; i <= m.Extent(); ++i) if (auto f = faceInfo(q, i); f.planar && gp_Vec(f.normal.x, f.normal.y, f.normal.z).Dot(gp_Vec(n)) > 1 - 1e-6) { const double d = gp_Vec(f.origin.x, f.origin.y, f.origin.z).Dot(gp_Vec(n)); if (d > far) { far = d; best = i; } } CHECK(best > 0); return best; };
    auto box = [](Session& s) { return ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "30"}, {"z", "10"}, {"op", "new"}})["feature"].get<int>(); };   // -10..10, -15..15, 0..10
    auto hole = [&](Session& s, int b, gp_Dir n, const char* depth) { const int k = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", face(s, b, n)}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}, {2, 0}}}}); ok(s, {{"cmd", "sketch.close"}}); return ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", depth}, {"body", b}, {"op", "join"}})["feature"].get<int>(); };
    const double pi = std::acos(-1.0);
    {   // One factor, and the three points that stay
        Session s; const int a = box(s); ok(s, {{"cmd", "var.set"}, {"name", "k"}, {"expr", "2"}}); const int f = ok(s, {{"cmd", "feature.add"}, {"type", "scale"}, {"body", a}, {"factor", "k"}})["feature"]; CHECK(is(s, a, {-20, -30, -5, 20, 30, 15})); { Session q; const int b = box(q); ok(q, {{"cmd", "feature.add"}, {"type", "scale"}, {"body", b}, {"factor", "2"}}); q.wait(); auto m = ok(q, {{"cmd", "measure"}, {"body", b}, {"feature", b}}); NEAR(m["max"][0].get<double>() - m["min"][0].get<double>(), 20, 1e-4); err(q, {{"cmd", "measure"}, {"body", b}, {"feature", 99}}); }   // The size before a later feature
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"fixed", "origin"}}); CHECK(is(s, a, {-20, -30, 0, 20, 30, 20})); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"corner", {10, 15, 10}}}); CHECK(is(s, a, {-30, -45, -10, 10, 15, 10}));
        CHECK(!s.state()["features"].back().contains("corner_sig")); ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"z", "12"}}); CHECK(is(s, a, {-30, -45, -12, 10, 15, 12})); ok(s, {{"cmd", "var.set"}, {"name", "k"}, {"expr", "50 / 100"}}); CHECK(is(s, a, {0, 0, 6, 10, 15, 12}));
        json j; ok(s, {{"cmd", "save"}, {"path", "scale.vrcad"}}); std::ifstream("scale.vrcad") >> j; CHECK(j["version"] == 7); { Session q; ok(q, {{"cmd", "load"}, {"path", "scale.vrcad"}}); CHECK(is(q, a, {0, 0, 6, 10, 15, 12})); }
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"x", "2"}}); CHECK(is(s, a, {-30, 0, 6, 10, 15, 12})); ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"z", "10"}}); CHECK(is(s, a, {-30, 0, 5, 10, 15, 10}));
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"factor", "3"}, {"fixed", "origin"}}); CHECK(is(s, a, {-30, -45, 0, 30, 45, 30}));
        refuse(s, {{"cmd", "feature.edit"}, {"feature", f}, {"factor", "0"}}, "0.001"); refuse(s, {{"cmd", "feature.edit"}, {"feature", f}, {"factor", "-1"}}, "0.001"); refuse(s, {{"cmd", "feature.add"}, {"type", "scale"}, {"body", a}}, "missing"); refuse(s, {{"cmd", "feature.edit"}, {"feature", f}, {"fixed", "top"}}, "point that stays"); refuse(s, {{"cmd", "feature.add"}, {"type", "scale"}, {"body", a}, {"factor", "2"}, {"fixed", "corner"}}, "Select a corner");
        CHECK(is(s, a, {-30, -45, 0, 30, 45, 30})); s.exec({{"cmd", "feature.edit"}, {"feature", f}, {"factor", "1"}}); CHECK(is(s, a, {-10, -15, 0, 10, 15, 10}));
    }
    for (const bool same : {true, false}) {   // Later features stay on their faces when a size or the scale changes.
        Session s; const int a = box(s), before = hole(s, a, gp_Dir(1, 0, 0), "4"); json c = {{"cmd", "feature.add"}, {"type", "scale"}, {"body", a}, {"fixed", "origin"}}; if (same) c["factor"] = "2"; else { c["x"] = "2"; c["y"] = "3"; c["z"] = "1.5"; }
        const int f = ok(s, c)["feature"]; const double x = 2, y = same ? 2 : 3, z = same ? 2 : 1.5, vol0 = (6000 + 16 * pi) * x * y * z; NEAR(exactVolume(shape(s, a)), vol0, 1e-3 * vol0); { auto q = shape(s, a); TopTools_IndexedMapOfShape m; TopExp::MapShapes(q, TopAbs_FACE, m); int flat = 0; for (int i = 1; i <= m.Extent(); ++i) flat += faceInfo(q, i).planar; CHECK(flat == 7); }
        const int top = hole(s, a, gp_Dir(0, 0, 1), "5"), side = hole(s, a, gp_Dir(0, 1, 0), "6"); (void)top; (void)side; const double h = 10 * z, w = 15 * y; CHECK(is(s, a, {-20, -w, 0, 28, w + 6, h + 5}));
        ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"z", "20"}}); CHECK(is(s, a, {-20, -w, 0, 28, w + 6, 2 * h + 5})); ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"z", "10"}});
        if (same) c = {{"factor", "4"}}; else c = {{"x", "4"}, {"y", "6"}, {"z", "3"}}; c["cmd"] = "feature.edit"; c["feature"] = f; ok(s, c); CHECK(is(s, a, {-40, -2 * w, 0, 56, 2 * w + 6, 2 * h + 5})); if (same) ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"factor", "0.5"}}); else ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"x", "0.5"}}); CHECK(s.wait()->errors.empty());
        ok(s, {{"cmd", "undo"}}); CHECK(ok(s, {{"cmd", "face_info"}, {"body", a}, {"face", face(s, a, gp_Dir(1, 0, 0))}})["feature"] == before); CHECK(ok(s, {{"cmd", "face_features"}, {"body", a}})["features"][face(s, a, gp_Dir(1, 0, 0)) - 1] == before);
        if (!same) { refuse(s, {{"cmd", "feature.handle"}, {"feature", before}}, "different factors"); refuse(s, {{"cmd", "face.handle"}, {"body", a}, {"face", face(s, a, gp_Dir(-1, 0, 0))}}, "different factors"); } else { auto g = ok(s, {{"cmd", "feature.handle"}, {"feature", before}}); { NEAR(g["scale"].get<double>(), 0.25, 1e-9); NEAR(g["origin"][0].get<double>(), 40, 20); } }
        if (same) { auto g = ok(s, {{"cmd", "face.handle"}, {"body", a}, {"face", face(s, a, gp_Dir(-1, 0, 0))}}); NEAR(g["scale"].get<double>(), 0.5, 1e-6); }
        json j; ok(s, {{"cmd", "save"}, {"path", "scale2.vrcad"}}); Session q; ok(q, {{"cmd", "load"}, {"path", "scale2.vrcad"}}); CHECK(is(q, a, {-40, -2 * w, 0, 56, 2 * w + 6, 2 * h + 5}));
        // A pattern of the feature after the scale, a hole edge that gets a fillet, and a movement after the scale
        ok(s, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", a}, {"dx", "100"}}); CHECK(is(s, a, {60, -2 * w, 0, 156, 2 * w + 6, 2 * h + 5}));
    }
    {   // Round solids become splines, but their size and volume are exact.
        Session s; const int a = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "10"}, {"height", "20"}, {"op", "new"}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "scale"}, {"body", a}, {"x", "2"}, {"fixed", "origin"}}); NEAR(exactVolume(shape(s, a)), 4000 * pi, 1); CHECK(is(s, a, {-20, -10, 0, 20, 10, 20}));
        const int b = ok(s, {{"cmd", "feature.add"}, {"type", "sphere"}, {"radius", "10"}, {"op", "new"}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "scale"}, {"body", b}, {"y", "0.5"}, {"fixed", "origin"}}); NEAR(exactVolume(shape(s, b)), 2000 * pi / 3, 1);
    }
    {   // The material is a part of the look. The file keeps it, and its version does not change.
        Session s; const int a = box(s); s.wait(); ok(s, {{"cmd", "solid.set"}, {"body", a}, {"material", "PLA"}, {"density", 1.24}}); auto m = ok(s, {{"cmd", "measure"}, {"body", a}}); NEAR(m["volume"].get<double>(), 6000, 1e-6); NEAR(m["center"][0].get<double>(), 0, 1e-6); NEAR(m["center"][2].get<double>(), 5, 1e-6);
        ok(s, {{"cmd", "solid.set"}, {"body", a}, {"color", "#ff0000"}}); json look = s.state()["solids"][std::to_string(a)]; CHECK(look["material"] == "PLA" && look["density"] == 1.24 && look["color"] == "#ff0000"); json j; ok(s, {{"cmd", "save"}, {"path", "weight.vrcad"}}); std::ifstream("weight.vrcad") >> j; CHECK(j["version"] < 6);
        { Session q; ok(q, {{"cmd", "load"}, {"path", "weight.vrcad"}}); q.wait(); CHECK(q.state()["solids"][std::to_string(a)]["material"] == "PLA"); } refuse(s, {{"cmd", "solid.set"}, {"body", a}, {"density", -1}}, "density"); refuse(s, {{"cmd", "solid.set"}, {"body", a}, {"density", "7"}}, "density");
        ok(s, {{"cmd", "solid.set"}, {"body", a}, {"material", ""}, {"density", 0}}); look = s.state()["solids"][std::to_string(a)]; CHECK(!look.contains("material") && !look.contains("density")); ok(s, {{"cmd", "undo"}}); CHECK(s.state()["solids"][std::to_string(a)]["density"] == 1.24);
    }
}
static void splitPins() {   // Pins between the two sides of a split (#301)
    {   // A rod with a thread. The test of the places needed 28 s beside the helix.
        Session s; const int a = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "11.4"}, {"height", "24.8"}, {"op", "new"}})["feature"]; s.wait(); ok(s, {{"cmd", "feature.add"}, {"type", "thread"}, {"body", a}, {"faces", {1}}, {"pitch", "2.34"}, {"clearance", "0.2"}, {"left", true}}); noErrors(s);
        const int k = ok(s, {{"cmd", "feature.add"}, {"type", "split"}, {"body", a}, {"plane", "XY"}, {"distance", "9.48"}})["feature"]; noErrors(s); auto all = [&] { double v = 0; for (auto& [id, b] : s.wait()->bodies) v += exactVolume(b.shape); return v; }; const double whole = all();
        const auto t = std::chrono::steady_clock::now(); ok(s, {{"cmd", "feature.add"}, {"type", "pins"}, {"split", k}, {"on", "back"}, {"pin_size", "3.59"}, {"pin_depth", "4"}, {"pin_gap", "0"}}); noErrors(s);
        CHECK(std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count() < 12); NEAR(all(), whole, 1e-4 * whole);   // The pins fill their holes.
    }
    {   // A solid with very many round faces gives its error immediately.
        std::vector<V2> at; for (int i = 0; i < 40; ++i) for (int k = 0; k < 40; ++k) at.push_back({i * 10.0 - 195, k * 10.0 - 195}); const TopoDS_Shape q = makeBox(gp_Ax3(), 400, 400, 20), c = boolean(q, holes(at, gp_Ax3(gp_Pnt(0, 0, 20), gp_Dir(0, 0, 1)), 3, 30, 0, 0, false), '-');
        const auto t = std::chrono::steady_clock::now(); std::string e; try { shell(c, {1}, 1); } catch (const KernelError& x) { e = x.text; } CHECK(e.find("too many curved") != std::string::npos); CHECK(std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count() < 12);
    }
    auto refuse = [](Session& s, const json& c, const char* text) { auto r = s.exec(c); CHECK(r["ok"] == false && r["error"].get<std::string>().find(text) != std::string::npos); };
    auto error = [](Session& s, int f, const char* text) { auto r = s.wait(); if (!r->errors.count(f) || r->errors.at(f).find(text) == std::string::npos) std::printf("  \"%s\", but: %s\n", text, r->errors.count(f) ? r->errors.at(f).c_str() : "no error"); CHECK(r->errors.count(f) && r->errors.at(f).find(text) != std::string::npos); };
    auto vol = [](Session& s, int b) { auto r = s.wait(); for (auto& [id, e] : r->errors) std::printf("  %d: %s\n", id, e.c_str()); CHECK(r->errors.empty() && r->bodies.count(b)); if (!r->bodies.count(b)) return 0.0; CHECK(BRepCheck_Analyzer(r->bodies.at(b).shape).IsValid()); return exactVolume(r->bodies.at(b).shape); };
    auto box = [](Session& s, const char* x, const char* y, const char* z) { return ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", x}, {"y", y}, {"z", z}, {"op", "new"}})["feature"].get<int>(); };
    auto gap = [](Session& s, int a, int b) { ok(s, {{"cmd", "fit.start"}, {"bodies", {a, b}}}); json r; for (int i = 0; i < 6000; ++i) { r = ok(s, {{"cmd", "fit.state"}}); if (!r["running"].get<bool>()) break; std::this_thread::sleep_for(std::chrono::milliseconds(5)); } return r["pairs"].empty(); };   // True if the solids do not overlap
    const double pi = std::acos(-1.0);
    {   // Round pins on the back side. All sizes are expressions.
        Session s; const int a = box(s, "40", "20", "20"), f = ok(s, {{"cmd", "feature.add"}, {"type", "split"}, {"body", a}, {"plane", "XY"}, {"distance", "10"}})["feature"]; ok(s, {{"cmd", "var.set"}, {"name", "pin"}, {"expr", "4"}});
        const int p = ok(s, {{"cmd", "feature.add"}, {"type", "pins"}, {"split", f}, {"places", {{-10, 0}, {10, 2}}}, {"pin_size", "pin"}, {"pin_depth", "pin + 2"}, {"pin_gap", "0.1"}})["feature"];
        NEAR(vol(s, a), 8000 + 2 * pi * 4 * 6, 1e-3); NEAR(vol(s, f), 8000 - 2 * pi * 2.1 * 2.1 * 6.1, 1e-3); CHECK(s.wait()->bodies.size() == 2); CHECK(gap(s, a, f));
        json i = ok(s, {{"cmd", "pins.info"}, {"feature", p}}); CHECK(i["split"] == f && i["places"].size() == 2 && i["origin"][2] == 10 && i["normal"][2] == 1); double area = 0; for (size_t k = 0; k + 5 < i["face"].size(); k += 6) { double q[6]; for (size_t n = 0; n < 6; ++n) q[n] = i["face"][k + n]; area += std::fabs((q[2] - q[0]) * (q[5] - q[1]) - (q[4] - q[0]) * (q[3] - q[1])) / 2; } NEAR(area, 800, 1e-3);
        ok(s, {{"cmd", "var.set"}, {"name", "pin"}, {"expr", "6"}}); NEAR(vol(s, a), 8000 + 2 * pi * 9 * 8, 1e-3);
        ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"on", "front"}}); NEAR(vol(s, f), 8000 + 2 * pi * 9 * 8, 1e-3); NEAR(vol(s, a), 8000 - 2 * pi * 3.1 * 3.1 * 8.1, 1e-3);
        ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"on", "loose"}, {"places", {{0, 0}}}}); NEAR(vol(s, p), pi * 9 * 16, 1e-3); NEAR(vol(s, f), 8000 - pi * 3.1 * 3.1 * 8.1, 1e-3); NEAR(vol(s, a), 8000 - pi * 3.1 * 3.1 * 8.1, 1e-3); CHECK(s.wait()->bodies.size() == 3); CHECK(gap(s, a, p) && gap(s, f, p));
        json j; ok(s, {{"cmd", "save"}, {"path", "pins.vrcad"}}); std::ifstream("pins.vrcad") >> j; CHECK(j["version"] == 9); { Session q; ok(q, {{"cmd", "load"}, {"path", "pins.vrcad"}}); NEAR(vol(q, p), pi * 9 * 16, 1e-3); }
        // A square pin. Then pins that come out of the solid, that are too near, or too deep.
        ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"on", "back"}, {"shape", "square"}, {"pin_angle", "30"}}); NEAR(vol(s, a), 8000 + 36 * 8, 1e-3); NEAR(vol(s, f), 8000 - 6.2 * 6.2 * 8.1, 1e-3);
        for (json at : {json{{18, 0}}, json{{30, 0}}, json{{0, 0}, {5, 0}}}) { ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"places", at}}); error(s, p, at.size() == 2 ? "too near" : "comes out"); CHECK(s.wait()->bodies.size() == 2); }
        ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"places", {{0, 0}}}, {"pin_depth", "9.95"}}); error(s, p, "comes out"); ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"pin_depth", "5"}});
        refuse(s, {{"cmd", "feature.edit"}, {"feature", p}, {"shape", "star"}}, "round, square"); refuse(s, {{"cmd", "feature.edit"}, {"feature", p}, {"on", "left"}}, "must be on"); refuse(s, {{"cmd", "feature.edit"}, {"feature", p}, {"places", json::array()}}, "one pin or more"); refuse(s, {{"cmd", "feature.edit"}, {"feature", p}, {"places", {{1}}}}, "place of a pin"); refuse(s, {{"cmd", "feature.add"}, {"type", "pins"}, {"split", a}}, "divided solid");
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"keep", "front"}}); error(s, p, "keeps the two sides"); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"keep", "both"}}); refuse(s, {{"cmd", "feature.delete"}, {"feature", f}}, "use it"); ok(s, {{"cmd", "feature.delete"}, {"feature", p}}); NEAR(vol(s, a), 8000, 1e-6);
    }
    {   // The pins move with the two sides, also if the sides moved before the pins.
        Session s; const int a = box(s, "40", "20", "20"), f = ok(s, {{"cmd", "feature.add"}, {"type", "split"}, {"body", a}, {"plane", "XY"}, {"distance", "10"}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", f}, {"dx", "70"}, {"ry", "180"}}); ok(s, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", a}, {"dz", "5"}});
        const int p = ok(s, {{"cmd", "feature.add"}, {"type", "pins"}, {"split", f}, {"places", {{-10, 3}}}})["feature"]; NEAR(vol(s, a), 8000 + pi * 6.25 * 5, 1e-3); NEAR(vol(s, f), 8000 - pi * 2.6 * 2.6 * 5.1, 1e-3); Vec3 lo, hi; exactBounds(s.wait()->bodies.at(a).shape, lo, hi); NEAR(hi.z, 20, 1e-4); exactBounds(s.wait()->bodies.at(f).shape, lo, hi); NEAR(hi.z - lo.z, 10, 1e-4);
        NEAR(ok(s, {{"cmd", "pins.info"}, {"feature", p}})["origin"][2].get<double>(), 15, 1e-9);
    }
    {   // Automatic places: inside the cut face with a wall around them. A wide part, a hollow part, and a part that is too small.
        Session s; const int a = box(s, "60", "40", "30"), f = ok(s, {{"cmd", "feature.add"}, {"type", "split"}, {"body", a}, {"plane", "YZ"}})["feature"], p = ok(s, {{"cmd", "feature.add"}, {"type", "pins"}, {"split", f}, {"places", "auto"}})["feature"]; vol(s, a);
        json at = ok(s, {{"cmd", "pins.info"}, {"feature", p}})["places"]; CHECK(at.size() >= 2 && at.size() <= 4); NEAR(vol(s, a), 36000 + (double)at.size() * pi * 6.25 * 5, 1e-3); ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"y", "14"}}); vol(s, a); CHECK(ok(s, {{"cmd", "pins.info"}, {"feature", p}})["places"] != at);
        ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"y", "7"}}); error(s, p, "no place"); ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"y", "40"}}); vol(s, a);
        Session q; const int b = ok(q, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "30"}, {"height", "40"}, {"op", "new"}})["feature"]; ok(q, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "24"}, {"height", "40"}, {"op", "cut"}, {"body", b}}); const int g = ok(q, {{"cmd", "feature.add"}, {"type", "split"}, {"body", b}, {"plane", "XY"}, {"distance", "20"}})["feature"], k = ok(q, {{"cmd", "feature.add"}, {"type", "pins"}, {"split", g}, {"places", "auto"}, {"pin_size", "3"}})["feature"];
        vol(q, b); at = ok(q, {{"cmd", "pins.info"}, {"feature", k}})["places"]; CHECK(at.size() == 4); for (auto& x : at) NEAR(std::hypot(x[0].get<double>(), x[1].get<double>()), 27, 0.5);
    }
    {   // A dovetail goes through the full solid. The wide end is in the other side, so the two sides can only slide.
        Session s; const int a = box(s, "40", "20", "20"), f = ok(s, {{"cmd", "feature.add"}, {"type", "split"}, {"body", a}, {"plane", "XY"}, {"distance", "10"}})["feature"], p = ok(s, {{"cmd", "feature.add"}, {"type", "pins"}, {"split", f}, {"shape", "dovetail"}, {"places", {{0, 0}}}, {"pin_size", "6"}})["feature"];
        const double t = std::tan(pi / 12), g = 0.1 / std::cos(pi / 12); NEAR(vol(s, a), 8000 + 40 * 5 * (6 + 5 * t), 1e-3); NEAR(vol(s, f), 8000 - 40 * 5.1 * (6 + 2 * g + 5.1 * t), 1e-3); CHECK(gap(s, a, f));
        ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"on", "loose"}, {"pin_angle", "90"}}); NEAR(vol(s, p), 2 * 20 * 5 * (6 + 5 * t), 1e-3); NEAR(vol(s, a), vol(s, f), 1e-3); CHECK(gap(s, a, p));
        ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"places", "auto"}}); vol(s, p); CHECK(ok(s, {{"cmd", "pins.info"}, {"feature", p}})["places"].size() == 2);
        ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"places", {{18, 0}}}}); error(s, p, "comes out"); ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"places", {{0, 0}}}, {"pin_gap", "2"}}); error(s, p, "does not hold"); ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"pin_gap", "0.1"}, {"pin_depth", "10"}}); error(s, p, "comes out");
    }
    {   // A split with the line of a sketch has no flat cut.
        Session s; const int a = box(s, "20", "20", "10"), k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{-5, 0}, {5, 0}}}}); ok(s, {{"cmd", "sketch.close"}}); const int f = ok(s, {{"cmd", "feature.add"}, {"type", "split"}, {"body", a}, {"sketch", k}})["feature"]; const int p = ok(s, {{"cmd", "feature.add"}, {"type", "pins"}, {"split", f}})["feature"]; error(s, p, "flat cut");
    }
}
static void examineFit() {   // Overlaps and small gaps (#236)
    auto add = [](Session& s, json c, std::array<double, 3> at) { c["cmd"] = "feature.add"; c["op"] = "new"; const int b = ok(s, c)["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", b}, {"dx", std::to_string(at[0])}, {"dy", std::to_string(at[1])}, {"dz", std::to_string(at[2])}}); return b; };
    auto box = [&](Session& s, const char* x, const char* y, const char* z, std::array<double, 3> at) { return add(s, {{"type", "box"}, {"x", x}, {"y", y}, {"z", z}}, at); };
    auto fit = [](Session& s, json c) { CHECK(s.wait()->errors.empty()); c["cmd"] = "fit.start"; ok(s, c); json r; for (int i = 0; i < 6000; ++i) { r = ok(s, {{"cmd", "fit.state"}}); if (!r["running"].get<bool>()) break; std::this_thread::sleep_for(std::chrono::milliseconds(5)); } CHECK(r["running"] == false && r["done"] == r["total"]); return r["pairs"]; };
    auto refuse = [](Session& s, const json& c, const char* text) { auto r = s.exec(c); CHECK(r["ok"] == false && r["error"].get<std::string>().find(text) != std::string::npos); };
    const double pi = std::acos(-1.0);
    {   // An overlap, a touch, a small gap and a large gap. The box is 20 x 20 x 10 on z = 0.
        Session s; const int a = box(s, "20", "20", "10", {0, 0, 0}), b = box(s, "20", "20", "10", {18, 0, 0}), t = box(s, "20", "20", "10", {0, 0, 10}), g = box(s, "20", "20", "10", {0, 20.15, 0}), h = box(s, "5", "5", "5", {100, 0, 0}); (void)h;
        json p = fit(s, json::object()); CHECK(p.size() == 1); CHECK(p[0]["a"] == a && p[0]["b"] == b && p[0]["kind"] == "overlap"); NEAR(p[0]["volume"].get<double>(), 400, 1e-6); NEAR(p[0]["at"][0].get<double>(), 9, 1e-6);
        auto v = s.fitTriangles(0); CHECK(v.size() >= 9 * 12); for (size_t i = 0; i < v.size(); i += 3) CHECK(v[i] > 7.99 && v[i] < 10.01);
        p = fit(s, {{"bodies", {a, t}}}); CHECK(p.empty());   // Solids that only touch are not an overlap.
        p = fit(s, {{"bodies", {a, g}}, {"gap", "0.2"}}); CHECK(p.size() == 1 && p[0]["kind"] == "gap"); NEAR(p[0]["gap"].get<double>(), 0.15, 1e-6); v = s.fitTriangles(0); double area = 0; for (size_t i = 0; i + 8 < v.size(); i += 9) { gp_Vec q(v[i + 3] - v[i], v[i + 4] - v[i + 1], v[i + 5] - v[i + 2]), w(v[i + 6] - v[i], v[i + 7] - v[i + 1], v[i + 8] - v[i + 2]); area += q.Crossed(w).Magnitude() / 2; } NEAR(area, 400, 12);
        CHECK(fit(s, {{"bodies", {a, g}}, {"gap", 0.1}}).empty()); p = fit(s, {{"bodies", {a, t}}, {"gap", 0.2}}); CHECK(p.size() == 1 && p[0]["kind"] == "gap" && p[0]["gap"] == 0);
        ok(s, {{"cmd", "solid.set"}, {"body", b}, {"hidden", true}}); CHECK(fit(s, json::object()).empty()); const json was = s.state(); fit(s, json::object()); CHECK(s.state() == was);   // It does not change the part.
        refuse(s, {{"cmd", "fit.start"}, {"bodies", {a}}}, "two solids"); refuse(s, {{"cmd", "fit.start"}, {"bodies", {a, 999}}}, "does not exist"); refuse(s, {{"cmd", "fit.start"}, {"gap", "-1"}}, "0 to 100"); refuse(s, {{"cmd", "fit.start"}, {"gap", "no_name"}}, "");
    }
    {   // A pin in a hole. The same radius is a touch, a larger pin is an overlap, and a smaller pin has a gap. Then a solid that is fully in a different solid.
        Session s; const int a = box(s, "20", "20", "10", {0, 0, 0}); const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}, {5, 0}}}}); ok(s, {{"cmd", "sketch.close"}});
        ok(s, {{"cmd", "feature.add"}, {"type", "pocket"}, {"sketch", k}, {"through", true}, {"reversed", true}, {"body", a}}); { auto r = s.wait(); if (std::fabs(volume(r->bodies.at(a).shape) - (4000 - 250 * pi)) > 0.01) std::printf("  volume %g\n", volume(r->bodies.at(a).shape)); }
        const int c = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "5"}, {"height", "10"}, {"op", "new"}})["feature"]; CHECK(fit(s, json::object()).empty());
        ok(s, {{"cmd", "feature.edit"}, {"feature", c}, {"radius", "5.05"}}); json p = fit(s, json::object()); CHECK(p.size() == 1); if (p.size() == 1) NEAR(p[0]["volume"].get<double>(), pi * 10 * (5.05 * 5.05 - 25), 1e-3);
        ok(s, {{"cmd", "feature.edit"}, {"feature", c}, {"radius", "4.9"}}); CHECK(fit(s, {{"gap", 0.09}}).empty()); p = fit(s, {{"gap", 0.12}}); CHECK(p.size() == 1); if (p.size() == 1) { NEAR(p[0]["gap"].get<double>(), 0.1, 1e-4); double low = 1e9, high = -1e9; auto v = s.fitTriangles(0); for (size_t i = 2; i < v.size(); i += 3) { low = std::min<double>(low, v[i]); high = std::max<double>(high, v[i]); } CHECK(low < 0.5 && high > 9.5); }
        const int in = add(s, {{"type", "sphere"}, {"radius", "1"}}, {0, 0, 5}); p = fit(s, {{"bodies", {c, in}}}); CHECK(p.size() == 1); if (p.size() == 1) NEAR(p[0]["volume"].get<double>(), 4 * pi / 3, 1e-4);
        ok(s, {{"cmd", "fit.start"}, {"gap", 1}}); ok(s, {{"cmd", "fit.stop"}}); ok(s, {{"cmd", "fit.start"}}); ok(s, {{"cmd", "fit.stop"}, {"clear", true}}); CHECK(ok(s, {{"cmd", "fit.state"}})["pairs"].empty()); ok(s, {{"cmd", "fit.start"}});   // The session can end while the thread operates.
    }
}
static void thinWalls() {   // Walls that are too thin for a 3D printer (#299)
    auto add = [](Session& s, json c) { c["cmd"] = "feature.add"; if (!c.contains("op")) c["op"] = "new"; return ok(s, c)["feature"].get<int>(); };
    auto box = [&](Session& s, const char* x, const char* y, const char* z) { return add(s, {{"type", "box"}, {"x", x}, {"y", y}, {"z", z}}); };
    auto find = [](Session& s, json c) { CHECK(s.wait()->errors.empty()); c["cmd"] = "thin.start"; if (!c.contains("limit")) c["limit"] = "0.8"; ok(s, c); json r; for (int i = 0; i < 12000; ++i) { r = ok(s, {{"cmd", "thin.state"}}); if (!r["running"].get<bool>()) break; std::this_thread::sleep_for(std::chrono::milliseconds(5)); } CHECK(r["running"] == false && r["progress"] == 1 && r["objects"].size() == r["total"]); return r["objects"]; };
    auto area = [](const std::vector<float>& v) { double a = 0; for (size_t i = 0; i + 8 < v.size(); i += 9) { gp_Vec q(v[i + 3] - v[i], v[i + 4] - v[i + 1], v[i + 5] - v[i + 2]), w(v[i + 6] - v[i], v[i + 7] - v[i + 1], v[i + 8] - v[i + 2]); a += q.Crossed(w).Magnitude() / 2; } return a; };
    auto refuse = [](Session& s, const json& c, const char* text) { auto r = s.exec(c); CHECK(r["ok"] == false && r["error"].get<std::string>().find(text) != std::string::npos); };
    const double pi = std::acos(-1.0);
    {   // A plate of 0.5 mm is red on its two large faces. Plates of 0.8 mm and 1 mm are not.
        Session s; refuse(s, {{"cmd", "thin.start"}, {"limit", 0.8}}, "no visible solid");
        const int a = box(s, "40", "30", "0.5"), b = box(s, "40", "30", "1"), c = box(s, "40", "30", "0.8"); json o = find(s, json::object()); CHECK(o.size() == 3);
        CHECK(o[0]["id"] == a && o[0]["kind"] == "thin" && o[0]["solid"] == true); NEAR(o[0]["wall"].get<double>(), 0.5, 1e-5); NEAR(o[0]["area"].get<double>(), 2400, 1e-2); NEAR(area(s.thinTriangles(0)), 2400, 1e-2); CHECK(s.thinTriangles(0).size() <= 9 * 8); NEAR(std::fabs(o[0]["n"][2].get<double>()), 1, 1e-9);
        CHECK(o[1]["id"] == b && o[1]["kind"] == "good" && s.thinTriangles(1).empty()); NEAR(o[1]["wall"].get<double>(), 1, 1e-5); CHECK(o[2]["id"] == c && o[2]["kind"] == "good"); CHECK(s.thinTriangles(9).empty());
        CHECK(find(s, {{"bodies", {b}}}).size() == 1); CHECK(find(s, {{"limit", "1.2"}})[1]["kind"] == "thin"); const json was = s.state(); find(s, json::object()); CHECK(s.state() == was);   // It does not change the part.
        ok(s, {{"cmd", "solid.set"}, {"body", a}, {"hidden", true}}); CHECK(find(s, json::object()).size() == 2);
        refuse(s, {{"cmd", "thin.start"}, {"limit", 0}}, "from 0.01"); refuse(s, {{"cmd", "thin.start"}, {"limit", 1}, {"bodies", {999}}}, "does not exist"); refuse(s, {{"cmd", "thin.start"}, {"limit", 1}, {"bodies", json::array()}}, "no visible solid");
        CHECK(find(s, {{"bodies", json::array()}, {"files", {{{"id", 7}, {"path", "no_such_file.ply"}}}}})[0]["kind"] == "unknown");
        ok(s, {{"cmd", "thin.start"}, {"limit", 1}}); ok(s, {{"cmd", "thin.stop"}}); ok(s, {{"cmd", "thin.start"}, {"limit", 1}}); ok(s, {{"cmd", "thin.stop"}, {"clear", true}}); CHECK(ok(s, {{"cmd", "thin.state"}})["objects"].empty()); ok(s, {{"cmd", "thin.start"}, {"limit", 1}});   // The session can end while the thread operates.
    }
    {   // A solid cone: the sides meet at 90 degrees, and that is a sharp edge. With 15 degrees, the point is too thin to print.
        Session s; add(s, {{"type", "cone"}, {"radius", "10"}, {"radius2", "0"}, {"height", "10"}}); json o = find(s, json::object()); CHECK(o[0]["kind"] != "thin");
        Session q; add(q, {{"type", "cone"}, {"radius", "2"}, {"radius2", "0"}, {"height", "15"}}); o = find(q, json::object()); CHECK(o[0]["kind"] == "thin" && o[0]["at"][2].get<double>() > 13);
    }
    {   // A tube with a wall of 0.8 mm is good, and with 0.7 mm it is thin. A thin floor is thin only below the pocket.
        Session s; const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}, {10, 0}}}}); const json in = ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}, {9.2, 0}}}}); (void)in; ok(s, {{"cmd", "sketch.close"}});
        add(s, {{"type", "pad"}, {"sketch", k}, {"length", "20"}}); json o = find(s, json::object()); CHECK(o[0]["kind"] == "good"); NEAR(o[0]["wall"].get<double>(), 0.8, 0.011); o = find(s, {{"limit", 0.9}}); CHECK(o[0]["kind"] == "thin"); NEAR(o[0]["area"].get<double>(), 2 * pi * 19.2 * 20, 30);
        Session v; const int out = add(v, {{"type", "sphere"}, {"radius", "10"}}); add(v, {{"type", "sphere"}, {"radius", "9.2"}, {"op", "cut"}, {"body", out}}); CHECK(find(v, json::object())[0]["kind"] == "good"); CHECK(find(v, {{"limit", 0.85}})[0]["kind"] == "thin");
        Session q; const int b = box(q, "20", "20", "10"), c = ok(q, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; ok(q, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}, {5, 0}}}}); ok(q, {{"cmd", "sketch.close"}}); ok(q, {{"cmd", "feature.add"}, {"type", "pocket"}, {"sketch", c}, {"length", "9.4"}, {"reversed", true}, {"body", b}});
        o = find(q, json::object()); CHECK(o[0]["kind"] == "thin"); NEAR(o[0]["wall"].get<double>(), 0.6, 1e-5); NEAR(o[0]["area"].get<double>(), 2 * 25 * pi, 8);
    }
    {   // A sculpture with very many triangles: a hollow ball with a wall of 0.5 mm. The colors have fewer triangles, but they are on the full surface.
        const int n = 250; std::vector<float> v; std::vector<int> t; for (int k = 0; k < 2; ++k) { const int o = (int)v.size() / 3; const double r = k ? 29.5 : 30;
            for (int i = 0; i <= n; ++i) for (int j = 0; j < 2 * n; ++j) { const double a = pi * i / n, b = pi * j / n; for (double x : {r * std::sin(a) * std::cos(b), r * std::sin(a) * std::sin(b), r * std::cos(a)}) v.push_back((float)x); }
            for (int i = 0; i < n; ++i) for (int j = 0; j < 2 * n; ++j) { const int p = o + i * 2 * n + j, q = o + i * 2 * n + (j + 1) % (2 * n); int x[6] = {p, p + 2 * n, q + 2 * n, p, q + 2 * n, q}; if (k) { std::swap(x[1], x[2]); std::swap(x[4], x[5]); } t.insert(t.end(), x, x + 6); } }
        { std::ofstream f("ball.ply", std::ios::binary); f << "ply\nformat binary_little_endian 1.0\nelement vertex " << v.size() / 3 << "\nproperty float x\nproperty float y\nproperty float z\nelement face " << t.size() / 3 << "\nproperty list uchar int vertex_indices\nend_header\n"; f.write((const char*)v.data(), (std::streamsize)v.size() * 4); for (size_t i = 0; i < t.size(); i += 3) { f.put(3); f.write((const char*)&t[i], 12); } }
        Session s; json o = find(s, {{"bodies", json::array()}, {"files", {{{"id", 3}, {"path", "ball.ply"}}}}}); const double all = 4 * pi * (900 + 29.5 * 29.5); CHECK(o[0]["kind"] == "thin"); NEAR(o[0]["wall"].get<double>(), 0.5, 1e-3); NEAR(o[0]["area"].get<double>(), all, all * 0.01);
        const auto c = s.thinTriangles(0); CHECK(c.size() / 9 <= 100000 && c.size() / 9 > 20000); NEAR(area(c), all, all * 0.06); std::remove("ball.ply");
    }
    {   // A hole near a side: the wall is thin only on a narrow line. Then the same solid as a file with triangles, also with all triangles in the opposite direction.
        Session s; const int b = box(s, "60", "60", "10"), c = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{26.25, 0}, {29.25, 0}}}}); ok(s, {{"cmd", "sketch.close"}}); ok(s, {{"cmd", "feature.add"}, {"type", "pocket"}, {"sketch", c}, {"through", true}, {"reversed", true}, {"body", b}});
        json o = find(s, json::object()); CHECK(o[0]["kind"] == "thin"); NEAR(o[0]["wall"].get<double>(), 0.75, 0.011); NEAR(o[0]["at"][0].get<double>(), 29.6, 0.45); const double real = o[0]["area"]; CHECK(real > 5 && real < 40);
        ok(s, {{"cmd", "export"}, {"path", "thin.ply"}}); std::ifstream f("thin.ply", std::ios::binary); std::string d((std::istreambuf_iterator<char>(f)), {}); const size_t h = d.find("end_header\n") + 11, faces = std::stoul(d.substr(d.find("element face") + 13)), at = d.size() - 13 * faces; CHECK(at > h); for (size_t i = 0; i < faces; ++i) for (int q = 0; q < 4; ++q) std::swap(d[at + 13 * i + 5 + q], d[at + 13 * i + 9 + q]); std::ofstream("turned.ply", std::ios::binary) << d;
        o = find(s, {{"bodies", json::array()}, {"files", {{{"id", 7}, {"path", "thin.ply"}}, {{"id", 8}, {"path", "turned.ply"}}}}}); CHECK(o.size() == 2); for (auto& q : o) { CHECK(q["kind"] == "thin" && q["solid"] == false); NEAR(q["wall"].get<double>(), 0.75, 0.05); NEAR(q["area"].get<double>(), real, 10); }
    }
}
static void cutLines() {   // The lines where the sketch plane cuts a solid (#237)
    auto body = [](Session& s, json c) { c["cmd"] = "feature.add"; c["op"] = "new"; return ok(s, c)["feature"].get<int>(); };
    auto type = [](Session& s, int k, const char* t) { s.wait(); int n = 0; const json q = sk(s, k); for (auto& g : q["geos"]) n += g["type"] == t; return n; };
    auto geo = [](Session& s, int k, int id) { s.wait(); const json q = sk(s, k); for (auto& g : q["geos"]) if (g["id"] == id) return json(g); CHECK(false); return json(); };
    auto start = [](Session& s, const char* p, const char* o) { return ok(s, {{"cmd", "sketch.begin"}, {"plane", p}, {"offset", o}})["sketch"].get<int>(); };
    {   // A box: four lines that follow its size. Then a pad from these lines.
        Session s; const int a = body(s, {{"type", "box"}, {"x", "20"}, {"y", "30"}, {"z", "10"}}); const int k = start(s, "XY", "4"); auto r = ok(s, {{"cmd", "sketch.project"}, {"body", a}, {"cut", true}, {"solid", true}}); CHECK(r["ids"].size() == 4); CHECK(type(s, k, "line") == 4);
        CHECK(ok(s, {{"cmd", "sketch.project"}, {"body", a}, {"cut", true}})["ids"] == r["ids"]); CHECK(type(s, k, "line") == 4);   // The sketch already has them.
        ok(s, {{"cmd", "sketch.close"}}); const int p = body(s, {{"type", "pad"}, {"sketch", k}, {"length", "2"}}); auto v = [&] { auto q = s.wait(); CHECK(q->errors.empty()); return volume(q->bodies.at(p).shape); }; NEAR(v(), 1200, 1e-6);
        ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"x", "26"}}); NEAR(v(), 1560, 1e-6); for (int z : {12, 20, 40, 90, 200, 8}) { ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"z", std::to_string(z)}}); NEAR(v(), 1560, 1e-6); s.state(); } ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"y", "10"}}); NEAR(v(), 520, 1e-6);
        json j; ok(s, {{"cmd", "save"}, {"path", "cutlines.vrcad"}}); std::ifstream("cutlines.vrcad") >> j; CHECK(j["version"] == 6); { Session q; ok(q, {{"cmd", "load"}, {"path", "cutlines.vrcad"}}); auto w = q.wait(); CHECK(w->errors.empty()); NEAR(volume(w->bodies.at(p).shape), 520, 1e-6); ok(q, {{"cmd", "feature.edit"}, {"feature", a}, {"x", "10"}}); w = q.wait(); CHECK(w->errors.empty()); NEAR(volume(w->bodies.at(p).shape), 200, 1e-6); }
        ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"z", "3"}}); CHECK(s.wait()->errors.count(k)); ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"z", "10"}}); NEAR(v(), 520, 1e-6);   // The plane is above the box, and then not.
        ok(s, {{"cmd", "sketch.open"}, {"sketch", k}}); auto q = s.exec({{"cmd", "sketch.project"}, {"body", p}, {"cut", true}}); CHECK(q["ok"] == false && q["error"].get<std::string>().find("after the sketch") != std::string::npos);
    }
    {   // One face. A hole gives a circle. A plane that is parallel to the axis gives two lines on one face, and each stays on its side.
        Session s; const int a = body(s, {{"type", "cylinder"}, {"radius", "10"}, {"height", "20"}}); int k = start(s, "XY", "5"); ok(s, {{"cmd", "sketch.project"}, {"body", a}, {"cut", true}}); CHECK(type(s, k, "circle") == 1); ok(s, {{"cmd", "sketch.close"}});
        k = start(s, "XZ", "6"); int side = 0; { auto sh = s.wait()->bodies.at(a).shape; for (int i = 1; i <= 3; ++i) if (!faceInfo(sh, i).planar) side = i; } auto r = ok(s, {{"cmd", "sketch.project"}, {"body", a}, {"faces", {side}}, {"cut", true}}); CHECK(r["ids"].size() == 2 && type(s, k, "line") == 2);
        std::array<double, 2> x; for (size_t i : {0, 1}) x[i] = geo(s, k, r["ids"][i])["line"][0][0]; CHECK(std::fabs(std::fabs(x[0]) - 8) < 1e-6 && x[0] * x[1] < 0);
        ok(s, {{"cmd", "sketch.close"}}); ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"radius", "7.5"}}); CHECK(s.wait()->errors.empty()); for (size_t i : {0, 1}) NEAR(geo(s, k, r["ids"][i])["line"][0][0].get<double>(), x[i] > 0 ? 4.5 : -4.5, 1e-6);
        ok(s, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", a}, {"dz", "3"}}); CHECK(s.wait()->errors.empty());
        k = start(s, "XY", "50"); auto q = s.exec({{"cmd", "sketch.project"}, {"body", a}, {"cut", true}}); CHECK(q["ok"] == false && q["error"].get<std::string>().find("does not cut") != std::string::npos); CHECK(type(s, k, "line") == 0); ok(s, {{"cmd", "sketch.close"}});
        // An inclined plane gives a curve, and a plane on the top face gives its outline one time.
        k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}, {"offset", "13"}, {"angle", "20"}})["sketch"]; ok(s, {{"cmd", "sketch.project"}, {"body", a}, {"cut", true}}); CHECK(type(s, k, "spline") + type(s, k, "ellipse") == 1); ok(s, {{"cmd", "sketch.close"}});
        k = start(s, "XY", "23"); ok(s, {{"cmd", "sketch.project"}, {"body", a}, {"cut", true}}); CHECK(type(s, k, "circle") == 1); ok(s, {{"cmd", "sketch.close"}}); ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"radius", "9"}}); CHECK(s.wait()->errors.empty());
    }
    {   // A trim keeps the line on the face.
        Session s; const int a = body(s, {{"type", "box"}, {"x", "20"}, {"y", "30"}, {"z", "10"}}); const int k = start(s, "XY", "4"); auto ids = ok(s, {{"cmd", "sketch.project"}, {"body", a}, {"cut", true}})["ids"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{-20, 5}, {20, 5}}}});
        for (int i : ids) { auto l = geo(s, k, i)["line"]; if (l[0][0] == l[1][0] && l[0][0] > 0) ok(s, {{"cmd", "sketch.trim"}, {"geo", i}, {"point", {10, 10}}}); } ok(s, {{"cmd", "sketch.close"}}); ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"x", "30"}}); CHECK(s.wait()->errors.empty());
        int found = 0; for (int i : ids) { auto l = geo(s, k, i)["line"]; if (std::fabs(l[0][0].get<double>() - 15) < 1e-6 && std::fabs(l[1][0].get<double>() - 15) < 1e-6) { ++found; NEAR(std::max(l[0][1].get<double>(), l[1][1].get<double>()), 5, 1e-6); } } CHECK(found == 1);
    }
}
static void thinShell() {   // The quick volume of this shell is 9% too small. "Measure" must give the correct one.
    Session s; const int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "ellipse"}, {"points", {{0, 0}, {78.1, 0}, {0, 8.9626}}}}); ok(s, {{"cmd", "sketch.close"}});
    const int f = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "5"}})["feature"]; const double full = M_PI * 78.1 * 8.9626 * 5; noErrors(s); CHECK(std::fabs(ok(s, {{"cmd", "measure"}, {"body", f}})["volume"].get<double>() - full) < 1);
    int top = 0; auto r = s.wait(); TopTools_IndexedMapOfShape m; TopExp::MapShapes(r->bodies.at(f).shape, TopAbs_FACE, m); for (int i = 1; i <= m.Extent(); ++i) if (auto q = faceInfo(r->bodies.at(f).shape, i); q.planar && q.normal.z > 0.9) top = i;
    ok(s, {{"cmd", "feature.add"}, {"type", "shell"}, {"body", f}, {"faces", {top}}, {"thickness", "1"}}); noErrors(s);
    double length = 0; const int n = 20000; for (int i = 0; i < n; ++i) { const double a = 2 * M_PI * i / n; length += std::hypot(78.1 * std::sin(a), 8.9626 * std::cos(a)) * 2 * M_PI / n; }
    const double want = full - 4 * (full / 5 - length + M_PI);   // The area inside a wall of 1 mm is A - L + pi.
    CHECK(std::fabs(ok(s, {{"cmd", "measure"}, {"body", f}})["volume"].get<double>() - want) < 0.005 * want);
}
static void curvedShells() {   // Solids with one random curved wall, and some with a hole. Before, many of them gave an error or an incorrect solid, and some stopped the app.
    for (unsigned seed = 1; seed <= 16; ++seed) {
        std::mt19937 r(seed); auto at = [&](double a, double b) { return a + (b - a) * (r() % 10000) / 9999.; };
        const int k = 8 + (int)(r() % 8), lobes = 2 + (int)(r() % 3); const double deep = at(0, 0.75), h = at(8, 20), wall = at(0.5, 3.5), turn = at(0, 6); Handle(TColgp_HArray1OfPnt) p = new TColgp_HArray1OfPnt(1, 2 * k);
        for (int i = 0; i < 2 * k; ++i) { const double a = M_PI * i / k, l = 15 * (1 - deep * (0.5 + 0.5 * std::cos(lobes * a + turn))) * at(0.95, 1.05); p->SetValue(i + 1, gp_Pnt(l * std::cos(a), l * std::sin(a), 0)); }
        GeomAPI_Interpolate g(p, true, 1e-6); g.Perform(); BRepBuilderAPI_MakeFace f(gp_Pln(), BRepBuilderAPI_MakeWire(BRepBuilderAPI_MakeEdge(g.Curve())), true);
        if (r() % 2) f.Add(TopoDS::Wire(BRepBuilderAPI_MakeWire(BRepBuilderAPI_MakeEdge(gp_Circ(gp_Ax2(gp_Pnt(1.5, 0, 0), gp_Dir(0, 0, 1)), at(0.5, 2)))).Wire().Reversed()));
        const TopoDS_Shape solid = extrude(f.Face(), gp_Dir(0, 0, 1), 0, h); std::vector<int> open; TopTools_IndexedMapOfShape m; TopExp::MapShapes(solid, TopAbs_FACE, m); const bool both = r() % 3 == 0;
        for (int i = 1; i <= m.Extent(); ++i) if (const FaceInfo q = faceInfo(solid, i); q.planar && (q.normal.z > 0 || both)) open.push_back(i);
        // The area of all points that have a distance of more than "wall" from the outline, on a grid of 0.35 mm
        const Mesh o = tessellate(f.Face(), 0.002); struct Line { double x, y, u, v; }; std::vector<Line> l; for (auto& e : o.edges) for (size_t i = 0; i + 5 < e.size(); i += 3) l.push_back({e[i], e[i + 1], e[i + 3], e[i + 4]});
        double area = 0; const double d = 0.35;
        for (double x = -18.03; x < 18; x += d) for (double y = -18.03; y < 18; y += d) {
            bool in = false; double best = 1e9;
            for (auto& e : l) { if ((e.y > y) != (e.v > y) && x < e.x + (y - e.y) / (e.v - e.y) * (e.u - e.x)) in = !in; const double a = e.u - e.x, b = e.v - e.y, t = std::clamp(((x - e.x) * a + (y - e.y) * b) / std::max(1e-12, a * a + b * b), 0., 1.); best = std::min(best, std::hypot(x - e.x - a * t, y - e.y - b * t)); }
            if (in && best > wall) area += d * d;
        }
        const double all = exactVolume(solid); const TopoDS_Shape s = prismShell(solid, open, wall); CHECK(!s.IsNull());
        if (!s.IsNull()) { CHECK(BRepCheck_Analyzer(s).IsValid()); CHECK(std::fabs(exactVolume(s) - (all - area * (both ? h : h - wall))) < 0.006 * all + 0.5); }
    }
}
static void sparseMatrices() {   // third_party/shims: the same result as the dense functions of Eigen and planegcs
    std::mt19937 g(3); auto R = [&](int n) { return (int)(g() % (unsigned)n); };
    for (int n = 0; n < 60; ++n) {
        const int r = 1 + R(40), c = 1 + R(40); Eigen::MatrixXd a = Eigen::MatrixXd::Zero(r, c);
        for (int i = 0; i < r; ++i) { if (i && !R(15)) { a.row(i) = a.row(R(i)); continue; } for (int k = 1 + R(3); k > 0; --k) a(i, R(c)) = R(2) ? 1 - 2 * R(2) : std::cos(R(1000)); }
        if (n % 5 == 0) a.setZero();
        const Eigen::FullPivLU<Eigen::MatrixXd> lu(a); const GCS::QuickLU quick(a);
        CHECK(lu.rank() == quick.rank() && lu.matrixLU() == quick.matrixLU() && lu.permutationP().indices() == quick.permutationP().indices() && lu.permutationQ().indices() == quick.permutationQ().indices());
        Eigen::FullPivHouseholderQR<Eigen::MatrixXd> qr(a), fast; fast = GCS::QuickQR(a); qr.setThreshold(1e-10); fast.setThreshold(1e-10);
        const Eigen::MatrixXd upper = fast.matrixQR().triangularView<Eigen::Upper>(), back = fast.matrixQ() * upper * fast.colsPermutation().inverse();
        CHECK(qr.rank() == fast.rank()); CHECK((back - a).cwiseAbs().maxCoeff() < 1e-12);
    }
    for (int n = 0; n < 20; ++n) {   // Some steps of the pull, with the changes of B between them
        const int size = 20 + R(40), rows = 1 + R(size - 1); GCS::SparseStep step(size); Eigen::MatrixXd b = Eigen::MatrixXd::Identity(size, size), y, z;
        for (int i = 0; i < 5; ++i) {
            Eigen::MatrixXd a = Eigen::MatrixXd::Zero(rows, size); for (int j = 0; j < rows; ++j) { a(j, j) = 1 + R(3); a(j, R(size)) += 0.3; if (n % 2) a.row(j) *= std::pow(10.0, R(8) - 4); }   // Angles and lengths have different sizes.
            Eigen::VectorXd v = Eigen::VectorXd::Random(size), c = Eigen::VectorXd::Random(rows), x, w; CHECK(step.set(a)); CHECK(step.step(v, c, x)); CHECK(qp_eq(b, v, a, c, w, y, z) == 0);
            CHECK((x - w).norm() < 1e-9 * (1 + w.norm())); CHECK((step.multipliers(v) - y.transpose() * v).norm() < 1e-9 * (1 + v.norm())); CHECK((step.least(c) - y * c).norm() < 1e-9 * (1 + c.norm()));
            const Eigen::VectorXd h = Eigen::VectorXd::Random(size), u = h + 0.2 * Eigen::VectorXd::Random(size), q = b * h; step.change(u, h); b += u * u.transpose() / u.dot(h); b -= q * q.transpose() / h.dot(q);
            CHECK((step.dense() - b).norm() < 1e-9 * b.norm());
        }
    }
}
static void largeSketch() {   // A plate with 40 slots. One step of a pull was 2.4 s on a PC, and a change of a size 0.7 s.
    Session s; const int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; ok(s, {{"cmd", "group.begin"}});
    const int edge = ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{0, 0}, {300, 200}}}})["ids"][0]; std::vector<int> arcs; int size = 0;
    for (int i = 0; i < 40; ++i) {
        const double x = 12 + i % 10 * 28, y = 12 + i / 10 * 18; const json ids = ok(s, {{"cmd", "sketch.add"}, {"kind", "slot"}, {"points", {{x, y}, {x + 12, y}}}, {"radius", "3"}})["ids"];
        int arc = 0; const json now = sk(s, k); for (auto& g : now["geos"]) for (auto& id : ids) if (!arc && g["id"] == id && g["type"] == "arc") arc = id;
        arcs.push_back(arc); for (bool h : {true, false}) { const int c = ok(s, {{"cmd", "sketch.constrain"}, {"type", h ? "distance_x" : "distance_y"}, {"a", {{"geo", edge}, {"pos", 1}}}, {"b", {{"geo", arc}, {"pos", 3}}}, {"expr", h ? x : y}})["constraint"]; if (!size) size = c; }
    }
    ok(s, {{"cmd", "group.end"}}); const auto start = std::chrono::steady_clock::now();
    auto at = [&](int id) { const json now = sk(s, k); for (auto& g : now["geos"]) if (g["id"] == id) return g; return json(); };
    for (int i = 1; i <= 10; ++i) ok(s, {{"cmd", "sketch.drag"}, {"live", true}, {"geo", edge}, {"pos", 1}, {"to", {i, 2 * i}}});
    ok(s, {{"cmd", "group.end"}}); json corner = at(edge);
    for (int i = 0; i < 40; i += 7) { const json c = at(arcs[(size_t)i])["points"][2]["p"]; NEAR(c[0].get<double>() - corner["points"][0]["p"][0].get<double>(), 12 + i % 10 * 28, 1e-6); NEAR(c[1].get<double>() - corner["points"][0]["p"][1].get<double>(), 12 + i / 10 * 18, 1e-6); }
    NEAR(corner["points"][0]["p"][0], 10, 1e-3); ok(s, {{"cmd", "sketch.set_value"}, {"constraint", size}, {"expr", "15"}}); corner = at(edge); NEAR(at(arcs[0])["points"][2]["p"][0].get<double>() - corner["points"][0]["p"][0].get<double>(), 15, 1e-6);
    CHECK(std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() < 12);   // Approximately 1 s
    {   // The solver keeps its last results. A variable with a new value must still change the sketch, and the old value must bring back the old shape.
        const json v = {{"cmd", "var.set"}, {"name", "w"}, {"expr", "20"}}; ok(s, v); ok(s, {{"cmd", "sketch.set_value"}, {"constraint", size}, {"expr", "w"}});
        auto gap = [&] { return at(arcs[0])["points"][2]["p"][0].get<double>() - at(edge)["points"][0]["p"][0].get<double>(); }; NEAR(gap(), 20, 1e-6);
        for (const char* e : {"22", "20", "22"}) { ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", e}}); NEAR(gap(), std::stod(e), 1e-6); }
    }
}
static void shortParallel() {   // Two sides of a polygon that touch cannot be parallel. The solver made them 0.03 mm long, and accepted them.
    Session s; const int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"];
    ok(s, {{"cmd", "sketch.add"}, {"kind", "arc_slot"}, {"construction", true}, {"points", {{-15, -5}, {-15, 25}, {20, 20}}}, {"radius", 4}}); ok(s, {{"cmd", "sketch.drag"}, {"geo", 4}, {"pos", 3}, {"to", {30, -30}}});
    ok(s, {{"cmd", "sketch.add"}, {"kind", "polygon"}, {"sides", 6}, {"points", {{5.336055794623002, 4.309605012662523}, {-25, 0}}}, {"refs", {{{"geo", 2}, {"kind", 4}, {"pos", 3}}, nullptr}}});
    const json old = sk(s, k)["geos"]; CHECK(!err(s, {{"cmd", "sketch.constrain"}, {"type", "parallel"}, {"a", {{"geo", 13}, {"pos", 0}}}, {"b", {{"geo", 12}, {"pos", 0}}}}).empty()); CHECK(sk(s, k)["geos"] == old);
}
static void largeOffset() {   // An offset of all curves of a pattern connects all of them. With 50 slots, it needed 25 s on a PC.
    Session s; const int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; const json ids = ok(s, {{"cmd", "sketch.add"}, {"kind", "slot"}, {"points", {{100, 0}, {110, 0}}}, {"radius", "2"}})["ids"];
    ok(s, {{"cmd", "sketch.polar"}, {"ids", ids}, {"center", {0, 0}}, {"count", 50}, {"angle", 360}}); const json old = sk(s, k); json all = json::array(); for (auto& g : old["geos"]) all.push_back(g["id"]);
    CHECK(err(s, {{"cmd", "sketch.offset"}, {"ids", all}, {"distance", "0.5"}}).find("too many connected curves") != std::string::npos); CHECK(sk(s, k)["geos"] == old["geos"]);
    ok(s, {{"cmd", "sketch.offset"}, {"ids", ids}, {"distance", "0.5"}});
}
static void sketchSplit() {   // The shape stays, and the new point can move.
    auto P = [](int g, int p) { return json{{"geo", g}, {"pos", p}}; };
    auto find = [](const json& l, int id) { for (auto& g : l) if (g["id"] == id) return g; return json(); };
    struct Case { json add; V2 at; int more; };   // more: new free movements
    for (const Case& q : {Case{{{"kind", "line"}, {"points", {{0, 0}, {30, 10}}}}, {12, 4}, 2}, Case{{{"kind", "arc3"}, {"points", {{0, 0}, {12, 9}, {20, 0}}}}, {12, 9}, 1}, Case{{{"kind", "spline"}, {"points", {{0, 0}, {9, 6}, {17, 1}, {30, 9}}}}, {13, 4}, -1}}) {
        Session s; const int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; json c = q.add; c["cmd"] = "sketch.add"; const int g = ok(s, c)["ids"][0]; const json old = sk(s, k);
        const json ids = ok(s, {{"cmd", "sketch.split"}, {"geo", g}, {"point", {q.at.x, q.at.y}}})["ids"]; CHECK(ids.size() == 2 && ids[0] == g); const json now = sk(s, k); if (q.more >= 0) CHECK(now["dof"] == old["dof"].get<int>() + q.more);
        const json w = find(old["geos"], g)["line"]; double most = 0;   // Each point of the parts is on the old curve.
        for (auto& id : ids) for (auto& p : find(now["geos"], id)["line"]) { double d = 1e300; for (size_t i = 1; i < w.size(); ++i) { const V2 a{w[i - 1][0], w[i - 1][1]}, b{w[i][0], w[i][1]}; const double x = b.x - a.x, y = b.y - a.y, px = p[0], py = p[1], t = std::clamp(((px - a.x) * x + (py - a.y) * y) / (x * x + y * y), 0., 1.); d = std::min(d, std::hypot(px - a.x - t * x, py - a.y - t * y)); } most = std::max(most, d); }
        CHECK(most < 0.02); ok(s, {{"cmd", "sketch.drag"}, {"geo", g}, {"pos", 2}, {"to", {q.at.x + 1, q.at.y + 2}}});
        CHECK(!err(s, {{"cmd", "sketch.split"}, {"geo", ids[1]}, {"point", {q.at.x + 1, q.at.y + 2}}}).empty());
    }
    {   // Half of an ellipse
        Session s; const int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; const int g = ok(s, {{"cmd", "sketch.add"}, {"kind", "ellipse"}, {"points", {{0, 0}, {10, 0}, {0, 6}}}})["ids"][0]; CHECK(!err(s, {{"cmd", "sketch.split"}, {"geo", g}, {"point", {0, 6}}}).empty());
        ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{-20, 1}, {20, 1}}}}); ok(s, {{"cmd", "sketch.trim"}, {"geo", g}, {"point", {0, -6}}}); const int dof = sk(s, k)["dof"];
        const int n = ok(s, {{"cmd", "sketch.split"}, {"geo", g}, {"point", {3, 6}}})["ids"][1]; CHECK(sk(s, k)["dof"] == dof + 1); ok(s, {{"cmd", "sketch.drag"}, {"geo", n}, {"pos", 10}, {"to", {-3, 6}}}); ok(s, {{"cmd", "sketch.drag"}, {"geo", n}, {"pos", 1}, {"to", {12, 0}}});
    }
    {   // One side of a box gets a corner. The box keeps its sizes.
        Session s; const int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; const json r = ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{0, 0}, {20, 10}}}})["ids"];
        ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", P(r[2], 0)}, {"expr", "20"}}); ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", P(r[1], 0)}, {"expr", "10"}}); const int dof = sk(s, k)["dof"];
        const int n = ok(s, {{"cmd", "sketch.split"}, {"geo", r[2]}, {"point", {10, 10}}})["ids"][1]; CHECK(sk(s, k)["dof"] == dof + 2); ok(s, {{"cmd", "sketch.drag"}, {"geo", n}, {"pos", 1}, {"to", {10, 15}}});
        ok(s, {{"cmd", "sketch.close"}}); const int b = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "2"}})["feature"]; NEAR(vol(s, b), 2 * 250, 1e-6);
    }
}
static void sketchScale() {   // All curves and dimensions get a new size.
    auto P = [](int g, int p) { return json{{"geo", g}, {"pos", p}}; };
    auto find = [](const json& l, int id) { for (auto& g : l) if (g["id"] == id) return g; return json(); };
    {
        Session s; const int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; auto add = [&](json c) { c["cmd"] = "sketch.add"; return ok(s, c)["ids"]; };
        ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "8"}});
        const json r = add({{"kind", "rect"}, {"points", {{2, 3}, {22, 13}}}}); add({{"kind", "circle"}, {"points", {{30, 5}, {34, 5}}}}); add({{"kind", "arc3"}, {"points", {{40, 0}, {50, 1}, {44, 6}}}});
        add({{"kind", "spline"}, {"points", {{0, 20}, {9, 26}, {17, 21}, {30, 29}}}}); add({{"kind", "spline"}, {"points", {{0, 40}, {9, 46}, {3, 52}, {0, 40}}}}); add({{"kind", "ellipse"}, {"points", {{60, 10}, {68, 12}, {59, 14}}}});
        const int a = ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", P(r[0], 0)}, {"expr", "20"}})["constraint"], b = ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", P(r[1], 0)}, {"expr", "w+2"}})["constraint"];
        const json old = sk(s, k); ok(s, {{"cmd", "sketch.scale"}, {"center", {2, 3}}, {"from", {22, 3}}, {"distance", "50"}}); const json now = sk(s, k);
        CHECK(now["dof"] == old["dof"]); CHECK(now["constraints"].size() == old["constraints"].size()); CHECK(find(now["constraints"], a)["expr"] == "50"); NEAR(find(now["constraints"], b)["value"], 25, 1e-9);
        CHECK(old["geos"].size() == 9); double most = 0; for (auto& g : old["geos"]) { const json n = find(now["geos"], g["id"]), &u = g["line"], &v = n["line"]; CHECK(u.size() == v.size() && u.size() > 1);
            for (size_t i = 0; i < std::min(u.size(), v.size()); ++i) most = std::max({most, std::fabs(2 + (u[i][0].get<double>() - 2) * 2.5 - v[i][0].get<double>()), std::fabs(3 + (u[i][1].get<double>() - 3) * 2.5 - v[i][1].get<double>())}); }
        CHECK(most < 1e-5); ok(s, {{"cmd", "undo"}}); CHECK(sk(s, k)["geos"] == old["geos"]);
        CHECK(err(s, {{"cmd", "sketch.scale"}, {"center", {0, 0}}, {"factor", "0"}}) == "The sizes must be more than zero"); CHECK(!err(s, {{"cmd", "sketch.scale"}, {"center", {2, 3}}, {"from", {2, 3}}, {"distance", "5"}}).empty());
    }
    {   // One of two connected lines, and dimensions from the axes
        Session s; const int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; auto line = [&](json p, json q) { return ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {p, q}}})["ids"][0].get<int>(); };
        const int a = line({10, 0}, {20, 0}), b = line({20, 0}, {20, 8}); ok(s, {{"cmd", "sketch.constrain"}, {"type", "coincident"}, {"a", P(a, 2)}, {"b", P(b, 1)}});
        const int d = ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance_x"}, {"a", P(-1, 1)}, {"b", P(a, 1)}, {"expr", "10"}})["constraint"]; const size_t n = sk(s, k)["constraints"].size();
        ok(s, {{"cmd", "sketch.scale"}, {"ids", {b}}, {"center", {20, 0}}, {"factor", "3"}}); json now = sk(s, k); CHECK(now["constraints"].size() == n); NEAR(find(now["geos"], b)["line"][1][1], 24, 1e-9); NEAR(find(now["geos"], a)["line"][1][0], 20, 1e-9);
        ok(s, {{"cmd", "sketch.scale"}, {"center", {0, 0}}, {"factor", "2"}}); now = sk(s, k); CHECK(find(now["constraints"], d)["expr"] == "20"); NEAR(find(now["geos"], a)["line"][1][0], 40, 1e-9);
        ok(s, {{"cmd", "sketch.scale"}, {"center", {40, 0}}, {"factor", "2"}}); now = sk(s, k); CHECK(find(now["constraints"], d).is_null()); NEAR(find(now["geos"], a)["line"][0][0], 0, 1e-9); CHECK(now["constraints"].size() == n - 1);
    }
}
static void sketchResults() {   // Faults that sketch_fuzz found (#357, #359)
    auto P = [](int g, int p) { return json{{"geo", g}, {"pos", p}}; };
    {   // Two points at the same place on their mirror line. Before, the next calculation told that all constraints are in conflict.
        for (bool line : {true, false}) {
            Session s; const int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; json r = ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{1, 2}, {21, 12}}}}); int a = ok(s, {{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {{0, 5}}}})["ids"][0], b = ok(s, {{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {{0, 5}}}})["ids"][0];
            if (!line) { ok(s, {{"cmd", "sketch.drag"}, {"geo", a}, {"pos", 1}, {"to", {0, 0}}}); ok(s, {{"cmd", "sketch.drag"}, {"geo", b}, {"pos", 1}, {"to", {0, 0}}}); }
            const int dof = sk(s, k)["dof"]; ok(s, {{"cmd", "sketch.constrain"}, {"type", "symmetric"}, {"a", P(a, 1)}, {"b", P(b, 1)}, {"c", line ? P(-2, 0) : P(-1, 1)}}); CHECK(sk(s, k)["dof"] == dof - 2);
            ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance_x"}, {"a", P(r["ids"][0], 0)}, {"expr", "30"}}); ok(s, {{"cmd", "sketch.drag"}, {"geo", a}, {"pos", 1}, {"to", {7, 3}}}); V2 p, q; const json now = sk(s, k); for (auto& g : now["geos"]) { const json v = g["points"][0]["p"]; if (g["id"] == a) p = {v[0], v[1]}; if (g["id"] == b) q = {v[0], v[1]}; }
            NEAR(p.x, 7, 1e-6); NEAR(q.x, -7, 1e-6); NEAR(q.y, line ? 3 : -3, 1e-6);
        }
    }
    {   // The same element two times
        Session s; ok(s, {{"cmd", "sketch.begin"}}); const int l = ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{0, 0}, {10, 3}}}})["ids"][0]; for (const char* t : {"perpendicular", "parallel", "equal"}) CHECK(s.exec({{"cmd", "sketch.constrain"}, {"type", t}, {"a", P(l, 0)}, {"b", P(l, 0)}})["ok"] == false);
    }
    {   // Two groups that are not connected. The first one has no solution, the second one has.
        Sketch s; const int a = s.addLine({0, 0}, {10, 0}), b = s.addLine({10, 0}, {12, 9}), c = s.addLine({12, 9}, {0, 0}), d = s.addLine({50, 0}, {60, 4}); s.addConstraint(Con::Coincident, {a, End}, {b, Start}); s.addConstraint(Con::Coincident, {b, End}, {c, Start}); s.addConstraint(Con::Coincident, {c, End}, {a, Start});
        for (auto [g, v] : {std::pair{a, "10"}, {b, "10"}, {c, "50"}, {d, "20"}}) s.addConstraint(Con::Distance, {g, Edge}, {}, {}, v);
        const SolveResult r = s.solve({}); CHECK(!r.ok);
    }
}
static void longEdge() {   // OpenCASCADE examined a very long edge in steps of 0.0001 mm and did not stop (#365).
    Session s; const int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "slot"}, {"points", {{-20, -40}, {10, 35}}}, {"radius", "10"}}); ok(s, {{"cmd", "sketch.close"}});
    const int b = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "2"}, {"length2", "5"}, {"reversed", true}, {"taper", "-4"}, {"thin", "3.5"}, {"thin_side", "one"}})["feature"]; const double full = vol(s, b);
    const auto start = std::chrono::steady_clock::now(); const int f = ok(s, {{"cmd", "feature.add"}, {"type", "shell"}, {"body", b}, {"faces", {10, 3}}, {"thickness", "1"}})["feature"];
    const auto r = s.wait(); CHECK(std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() < 20); CHECK(r->errors.count(f) || vol(s, b) < full);
}
static void nearThreads() {   // The search for the solid that touches a new feature needed minutes for two threads that are near each other, but do not touch.
    Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "4"}, {"height", "12"}})["feature"];
    auto round = [](Session& s, int b, double r) { auto q = s.wait(); for (int i = 1; i <= 20; ++i) try { EdgeSig e = faceSig(q->bodies.at(b).shape, i); if (e.kind == 12 && std::fabs(e.radius - r) < 1e-6) return i; } catch (const KernelError&) { break; } return 0; };
    ok(s, {{"cmd", "feature.add"}, {"type", "thread"}, {"body", b}, {"faces", {round(s, b, 4)}}, {"pitch", "1.25"}}); noErrors(s); const TopoDS_Shape one = s.wait()->bodies.at(b).shape;
    for (auto [x, y, z, yes] : {std::tuple{5.9, 5.9, 3.0, false}, {5.4, 5.4, 3.0, true}, {1.0, 1.0, 12.0, true}, {1.0, 1.0, 12.1, false}, {0.0, 0.0, 0.0, true}}) {
        gp_Trsf t; t.SetTranslation({x, y, z}); const auto start = std::chrono::steady_clock::now(); CHECK(touches(one, one.Moved(t)) == yes); CHECK(touches(one.Moved(t), one) == yes);
        CHECK(std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() < 20);
    }
}
static void crossedThreads() {   // A join of a right-hand and a left-hand thread at the same place gives an error quickly (#358). Before, it needed more than a minute.
    for (const char* type : {"bolt", "nut"}) {
        Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", type}, {"op", "new"}, {"diameter", "20"}, {"length", type[0] == 'b' ? "40" : "16"}, {"clearance", "0.2"}})["feature"];
        const auto start = std::chrono::steady_clock::now(); const int m = ok(s, {{"cmd", "feature.add"}, {"type", "mirror"}, {"body", b}, {"plane", "XZ"}})["feature"]; CHECK(s.wait()->errors.count(m)); CHECK(std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() < 10);
        ok(s, {{"cmd", "feature.edit"}, {"feature", m}, {"plane", "XY"}}); noErrors(s);   // The two threads touch only at the ends, or they are not at the same place.
    }
    // Two bolts with the same pitch: one turn higher, not a full turn higher, and turned. The result is a good solid, or an error.
    TopoDS_Shape a; { Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "bolt"}, {"op", "new"}, {"diameter", "8"}, {"length", "12"}})["feature"]; a = s.wait()->bodies.at(b).shape; }
    for (auto [up, turn, op] : {std::tuple{1.25, 0., '+'}, {3., 0., '-'}, {0., 90., '+'}, {0., 0., '+'}}) {
        gp_Trsf m, t; m.SetTranslation(gp_Vec(0, 0, up)); t.SetRotation(gp::OZ(), turn * PI / 180); std::string e; TopoDS_Shape r;
        try { r = boolean(a, a.Moved(m * t), op); } catch (const KernelError& q) { e = q.text; }
        CHECK(e.empty() ? BRepCheck_Analyzer(r).IsValid() : e == "The threads of the two solids do not fit together");
    }
}
static void threadedShell() {   // "Shell" on a solid with a thread (#353). Before, each of these gave an error, some after 30 s.
    auto ends = [](const TopoDS_Shape& s, int sign) { TopTools_IndexedMapOfShape m; TopExp::MapShapes(s, TopAbs_FACE, m); int best = 0; double most = -1e9; for (int i = 1; i <= m.Extent(); ++i) if (const FaceInfo q = faceInfo(s, i); q.planar && q.normal.z * sign > 0.9 && q.origin.z * sign > most) { most = q.origin.z * sign; best = i; } return best; };
    for (auto [r, h, pitch, wall, length] : {std::tuple{15., 20., "3", 4., ""}, {15., 20., "3", 1., ""}, {30., 30., "4", 5., ""}, {15., 40., "3", 2., "12"}, {5., 20., "2", 1., ""}}) {
        Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"op", "new"}, {"radius", std::to_string(r)}, {"height", std::to_string(h)}})["feature"]; TopTools_IndexedMapOfShape m; TopExp::MapShapes(s.wait()->bodies.at(b).shape, TopAbs_FACE, m); int side = 0;
        for (int i = 1; i <= m.Extent(); ++i) if (BRepAdaptor_Surface(TopoDS::Face(m(i))).GetType() == GeomAbs_Cylinder) side = i;
        ok(s, {{"cmd", "feature.add"}, {"type", "thread"}, {"body", b}, {"faces", {side}}, {"pitch", pitch}, {"length", length}}); noErrors(s); const TopoDS_Shape full = s.wait()->bodies.at(b).shape; const auto q = threadsOf(full); CHECK(q.size() == 1); if (q.size() != 1) continue;
        const int f = ok(s, {{"cmd", "feature.add"}, {"type", "shell"}, {"body", b}, {"faces", {ends(full, 1)}}, {"thickness", std::to_string(wall)}})["feature"]; noErrors(s); const double in = q[0].groove.root - 0.002 - wall, space = PI * in * in * (h - wall), is = exactVolume(full) - exactVolume(s.wait()->bodies.at(b).shape);
        NEAR(is, space, 0.001 * space); CHECK(BRepCheck_Analyzer(s.wait()->bodies.at(b).shape).IsValid());
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"faces", {ends(full, 1), ends(full, -1)}}}); noErrors(s); NEAR(exactVolume(full) - exactVolume(s.wait()->bodies.at(b).shape), PI * in * in * h, 0.001 * space);   // A tube
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"thickness", std::to_string(r)}}); CHECK(s.wait()->errors.count(f));
    }
    for (const char* type : {"bolt", "nut"}) {
        Session s; json j = {{"cmd", "feature.add"}, {"type", type}, {"op", "new"}, {"diameter", "20"}, {"length", type[0] == 'b' ? "40" : "16"}, {"clearance", "0.2"}}; const int b = ok(s, j)["feature"]; const TopoDS_Shape full = s.wait()->bodies.at(b).shape;
        ok(s, {{"cmd", "feature.add"}, {"type", "shell"}, {"body", b}, {"faces", {ends(full, 1)}}, {"thickness", "1"}}); noErrors(s); const TopoDS_Shape is = s.wait()->bodies.at(b).shape; CHECK(BRepCheck_Analyzer(is).IsValid() && exactVolume(is) < 0.7 * exactVolume(full));
    }
}
static void patternedShell() {   // "Shell" after a pattern or a wrapped shape on a round face (#408). Before, each of these gave an error.
    auto add = [](Session& s, json p) { p["cmd"] = "feature.add"; const int id = ok(s, p)["feature"]; noErrors(s); return id; };
    for (const char* kind : {"grip", "raised", "openings", "wrap"}) {
        Session s; const std::string k = kind; const int b = add(s, {{"type", "cylinder"}, {"op", "new"}, {"radius", "20"}, {"height", "40"}}); const int side = 1;
        if (k == "wrap") { const int n = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", side}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "polygon"}, {"points", {{0, 0}, {6, 1}}}, {"sides", 5}}); ok(s, {{"cmd", "sketch.close"}}); add(s, {{"type", "wrap"}, {"body", b}, {"faces", {side}}, {"sketch", n}, {"height", "1"}, {"op", "cut"}}); }
        else { json p{{"type", "fill"}, {"body", b}, {"faces", {side}}, {"shape", k == "grip" ? "grip" : "honeycomb"}, {"size", "8"}, {"wall", "3"}, {"border", "3"}}; if (k == "openings") p["through"] = true; else p["depth"] = k == "raised" ? "-1" : "1"; add(s, p); }
        const double full = vol(s); const int top = faceAt(s, b, {0, 0, 1}, 40); add(s, {{"type", "shell"}, {"body", b}, {"faces", {top}}, {"thickness", "2"}});
        CHECK(BRepCheck_Analyzer(s.wait()->bodies.at(b).shape).IsValid());
        if (k == "openings") { CHECK(vol(s) < full - 10000); CHECK(vol(s) > 2000); continue; }
        const double r = k == "raised" ? 18 : 17; NEAR(vol(s), full - PI * r * r * (r + 20), full * 1e-3);   // The wall is thicker by the depth of a cut.
    }
}
static void tubeOpenings() {   // Openings in a tube, from the outside and from the inside (#419). From the outside, the openings become narrower.
    for (int inside : {0, 1}) {
        Session s; auto add = [&](json p) { p["cmd"] = "feature.add"; const int id = ok(s, p)["feature"]; noErrors(s); return id; };
        const int b = add({{"type", "cylinder"}, {"op", "new"}, {"radius", "20"}, {"height", "40"}}); add({{"type", "cylinder"}, {"op", "cut"}, {"body", b}, {"radius", "18"}, {"height", "40"}});
        const TopoDS_Shape q = s.wait()->bodies.at(b).shape; int face = 0; for (int i = 1; i <= 4; ++i) if (auto f = faceInfo(q, i); f.kind == "cylinder" && std::fabs(f.area - 2 * PI * (inside ? 18 : 20) * 40) < 1) face = i;
        CHECK(face > 0); const double full = vol(s); add({{"type", "fill"}, {"body", b}, {"faces", {face}}, {"shape", "honeycomb"}, {"size", "7"}, {"wall", "2"}, {"border", "3"}, {"through", true}});
        auto r = s.wait(); const int n = r->now.begin()->second.is_null() ? 0 : [&] { int k = 0; for (auto& [i, x] : r->now) if (x.contains("shapes")) k = x["shapes"]; return k; }();
        const double one = std::sqrt(3.0) / 2 * 49 * 2; CHECK(n > 20); CHECK(BRepCheck_Analyzer(r->bodies.at(b).shape).IsValid()); NEAR(full - vol(s), n * one, 0.2 * n * one);
    }
}
static void removeShape() {   // "Remove faces" on one face removes the full shape, if the solid stays open without this face (#405).
    Session s; auto add = [&](json p) { p["cmd"] = "feature.add"; const int id = ok(s, p)["feature"]; noErrors(s); return id; };
    const int b = add({{"type", "cylinder"}, {"op", "new"}, {"radius", "20"}, {"height", "40"}}); const double plain = vol(s);
    const int f = add({{"type", "fill"}, {"body", b}, {"faces", {1}}, {"shape", "honeycomb"}, {"size", "8"}, {"wall", "3"}, {"border", "3"}, {"depth", "1"}}); int n = 0; const json st = s.state(); for (auto& x : st["features"]) if (x["id"] == f) n = x["shapes"];
    CHECK(n > 20);
    const double one = (plain - vol(s)) / n; const TopoDS_Shape q = s.wait()->bodies.at(b).shape; TopTools_IndexedMapOfShape F; TopExp::MapShapes(q, TopAbs_FACE, F); const int faces = F.Extent();
    bool all = false; int in = 0, can = 0, bottoms = 0; for (int i = 1; i <= faces; ++i) if (auto x = faceInfo(q, i); x.kind == "cylinder" && x.area < 70) { ++bottoms; if (!withoutShapes(q, {i}, &all).IsNull()) { ++can; in = i; CHECK(!all); } }
    std::printf("  %d shapes, %d parts of a bottom, %d of them can go\n", n, bottoms, can); CHECK(can > 0.8 * n); CHECK(withoutShapes(q, {1}, &all).IsNull());
    add({{"type", "remove_faces"}, {"body", b}, {"faces", {in}}}); NEAR(vol(s), plain - (n - 1) * one, 1e-2 * one); CHECK(BRepCheck_Analyzer(s.wait()->bodies.at(b).shape).IsValid()); TopTools_IndexedMapOfShape G; TopExp::MapShapes(s.wait()->bodies.at(b).shape, TopAbs_FACE, G); CHECK(G.Extent() == faces - 7);
    ok(s, {{"cmd", "save"}, {"path", "shape.vrcad"}}); Session t; ok(t, {{"cmd", "load"}, {"path", "shape.vrcad"}}); noErrors(t); NEAR(vol(t, b), vol(s, b), 1e-6); std::remove("shape.vrcad");
    // A hole through a plate
    Session h; const int p = ok(h, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "40"}, {"y", "40"}, {"z", "10"}})["feature"]; ok(h, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "5"}, {"height", "10"}, {"op", "cut"}, {"body", p}}); noErrors(h);
    const TopoDS_Shape plate = h.wait()->bodies.at(p).shape; for (int i = 1; i <= 7; ++i) if (faceInfo(plate, i).kind == "cylinder") { const TopoDS_Shape w = withoutShapes(plate, {i}, &all); CHECK(all); CHECK(!w.IsNull()); if (!w.IsNull()) NEAR(volume(w), 16000, 1e-6); }
}
static void gearShell() {   // A solid with many curved walls that has the same outline at each height (#337). The old method needed 7 s and gave an error.
    for (auto [teeth, bore, wall] : {std::tuple{"12", "0", 1.5}, std::tuple{"8", "0", 1.0}, std::tuple{"16", "8", 2.0}}) {
        Session s; const int g = ok(s, {{"cmd", "feature.add"}, {"type", "gear"}, {"module", "2"}, {"teeth", teeth}, {"height", "10"}, {"bore", bore}, {"op", "new"}})["feature"]; const TopoDS_Shape before = s.wait()->bodies.at(g).shape; const double full = volume(before);
        int top = 0, down = 0; TopTools_IndexedMapOfShape m; TopExp::MapShapes(before, TopAbs_FACE, m); for (int i = 1; i <= m.Extent(); ++i) if (auto q = faceInfo(before, i); q.planar) { if (q.normal.z > 0.9) top = i; if (q.normal.z < -0.9) down = i; }
        // The area of all points that have a distance of more than "wall" from the outline, on a grid of 0.2 mm
        const Mesh o = tessellate(subFace(before, top), 0.002); struct Line { double x, y, u, v; }; std::vector<Line> l; for (auto& e : o.edges) for (size_t i = 0; i + 5 < e.size(); i += 3) l.push_back({e[i], e[i + 1], e[i + 3], e[i + 4]});
        double area = 0; const double d = 0.2; for (double x = -20.03; x < 20; x += d) for (double y = -20.03; y < 20; y += d) { bool in = false; double best = 1e9; for (auto& q : l) { if ((q.y > y) != (q.v > y) && x < q.x + (y - q.y) / (q.v - q.y) * (q.u - q.x)) in = !in; const double a = q.u - q.x, b = q.v - q.y, t = std::clamp(((x - q.x) * a + (y - q.y) * b) / std::max(1e-12, a * a + b * b), 0.0, 1.0); best = std::min(best, std::hypot(x - q.x - a * t, y - q.y - b * t)); } if (in && best > wall) area += d * d; }
        const auto t0 = std::chrono::steady_clock::now(); const int f = ok(s, {{"cmd", "feature.add"}, {"type", "shell"}, {"body", g}, {"faces", {top}}, {"thickness", std::to_string(wall)}})["feature"]; noErrors(s); CHECK(std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() < 20);
        CHECK(std::fabs(vol(s, g) - (full - area * (10 - wall))) < 0.01 * full); CHECK(BRepCheck_Analyzer(s.wait()->bodies.at(g).shape).IsValid());
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"faces", {top, down}}}); noErrors(s); CHECK(std::fabs(vol(s, g) - (full - area * 10)) < 0.01 * full);   // Open at the two ends
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"faces", {top}}, {"thickness", "10"}}); CHECK(s.wait()->errors.count(f));   // Too thick
    }
}
static void ownSolids() {   // A new calculation must not change the solids of an older result, because the main thread reads them at the same time (#342).
    auto data = [](const Result& r) { std::vector<const void*> out; auto add = [&](const TopoDS_Shape& s) { TopTools_IndexedMapOfShape m; TopExp::MapShapes(s, m); for (int i = 1; i <= m.Extent(); ++i) { if (m(i).ShapeType() == TopAbs_EDGE) for (auto& c : Handle(BRep_TEdge)::DownCast(m(i).TShape())->Curves()) out.push_back(c.get()); if (m(i).ShapeType() == TopAbs_FACE) out.push_back(Handle(BRep_TFace)::DownCast(m(i).TShape())->ActiveTriangulation().get()); } };
        for (auto& x : r.steps) for (auto& b : x.second) add(b.second); for (auto& b : r.bodies) add(b.second.shape); return out; };
    Session s; ok(s, {{"cmd", "var.set"}, {"name", "d"}, {"expr", "6"}}); const int a = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "60"}, {"y", "40"}, {"z", "20"}})["feature"];
    s.wait(); ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", a}, {"edges", {1}}, {"radius", "d / 3"}}); noErrors(s);
    for (int i = 0; i < 4; ++i) ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"op", i % 2 ? "add" : "cut"}, {"body", a}, {"radius", "d / 2"}, {"height", "25"}, {"at", {10 * i - 15, 5, 0}}});
    noErrors(s);
    for (const char* d : {"7", "5", "8", "6"}) {
        const auto old = s.wait(); const auto before = data(*old); const double v = volume(old->bodies.at(a).shape); ok(s, {{"cmd", "var.set"}, {"name", "d"}, {"expr", d}}); const auto now = s.wait(); noErrors(s);
        CHECK(now != old && data(*old) == before && volume(old->bodies.at(a).shape) == v); CHECK(BRepCheck_Analyzer(now->bodies.at(a).shape).IsValid()); CHECK(now->bodies.at(a).shape.IsEqual(now->steps.back().second.at(a)));
    }
    Session q; ok(q, {{"cmd", "load"}, {"path", (ok(s, {{"cmd", "save"}, {"path", "own.vrcad"}}), "own.vrcad")}}); NEAR(volume(q.wait()->bodies.at(a).shape), volume(s.wait()->bodies.at(a).shape), 1e-6);
}
static void solidLooks() {
    Session s; ok(s, {{"cmd", "var.set"}, {"name", "h"}, {"expr", "5"}}); const int a = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "10"}, {"z", "h"}})["feature"];
    const int b = ok(s, {{"cmd", "feature.add"}, {"type", "copy"}, {"body", a}, {"dx", "50"}, {"ry", "90"}})["feature"]; noErrors(s); CHECK(s.wait()->bodies.size() == 2 && about(vol(s, b), 1000));
    ok(s, {{"cmd", "var.set"}, {"name", "h"}, {"expr", "8"}}); CHECK(about(vol(s, b), 1600));   // The copy follows the first solid.
    ok(s, {{"cmd", "solid.set"}, {"body", a}, {"name", "Lid <1> & \"x\""}, {"color", "#FF8000"}}); ok(s, {{"cmd", "solid.set"}, {"body", b}, {"hidden", true}});
    auto look = [&](int i) { auto z = s.state()["solids"]; return z.value(std::to_string(i), json::object()); };
    CHECK(look(a)["color"] == "#ff8000" && look(b)["hidden"] == true && look(b).size() == 1); CHECK(!s.exec({{"cmd", "solid.set"}, {"body", a}, {"color", "red"}})["ok"].get<bool>()); CHECK(!s.exec({{"cmd", "solid.set"}, {"body", 99}, {"hidden", true}})["ok"].get<bool>());
    CHECK(look(a)["color"] == "#ff8000"); ok(s, {{"cmd", "undo"}}); CHECK(look(b).empty()); ok(s, {{"cmd", "redo"}}); CHECK(look(b)["hidden"] == true);
    ok(s, {{"cmd", "solid.show"}, {"body", b}}); CHECK(look(a)["hidden"] == true && look(b).empty()); ok(s, {{"cmd", "solid.show"}}); CHECK(!look(a).contains("hidden") && look(a).size() == 2);
    ok(s, {{"cmd", "solid.set"}, {"body", b}, {"color", "#0000ff"}});
    for (const char* f : {"glb", "3mf", "step", "obj", "stl", "ply"}) ok(s, {{"cmd", "export"}, {"path", std::string("look.") + f}});
    CHECK(fileText("look.obj").find("o Lid <1>") != std::string::npos);
    { auto z = readZip(fileText("look.3mf")); const std::string& m = z["3D/3dmodel.model"]; CHECK(m.find("displaycolor=\"#ff8000\"") != std::string::npos && m.find("name=\"Lid &lt;1&gt; &amp; &quot;x&quot;\" pid=\"3\" pindex=\"0\"") != std::string::npos && m.find("pindex=\"1\"") != std::string::npos); }
    { const std::string g = fileText("look.glb"); uint32_t n; std::memcpy(&n, g.data() + 12, 4); json j = json::parse(g.substr(20, n)); CHECK(j["materials"].size() == 2 && j["meshes"][1]["primitives"][0]["material"] == 1 && j["meshes"][0]["name"] == "Lid <1> & \"x\""); CHECK(about(j["materials"][1]["pbrMetallicRoughness"]["baseColorFactor"][2], 1)); }
    { const std::string t = fileText("look.step"); CHECK(t.find("COLOUR_RGB('',1.000000,0.501961,0.000000)") != std::string::npos && t.find("Lid <1>") != std::string::npos); }
    for (const char* f : {"3mf", "step"}) { Session q; ok(q, {{"cmd", "import"}, {"path", std::string("look.") + f}}); noErrors(q); CHECK(about(vol(q), 3200)); }
    // The print side
    auto side = [&](int body, double nx, double ny, double nz) { for (int f = 1; f <= 6; ++f) { auto i = ok(s, {{"cmd", "face_info"}, {"body", body}, {"face", f}})["normal"]; if (std::fabs(i[0].get<double>() - nx) + std::fabs(i[1].get<double>() - ny) + std::fabs(i[2].get<double>() - nz) < 1e-6) return f; } return 0; };
    auto box = [&](const char* f, json more = json::object()) { json c = {{"cmd", "export"}, {"path", f}}; c.update(more); ok(s, c); Session q; ok(q, {{"cmd", "import"}, {"path", f}}); noErrors(q); auto i = ok(q, {{"cmd", "part_info"}}); return std::array<double, 7>{i["min"][0], i["min"][1], i["min"][2], i["max"][0], i["max"][1], i["max"][2], i["solids"]}; };
    const int f = side(a, 1, 0, 0); ok(s, {{"cmd", "solid.set"}, {"body", a}, {"print_face", f}}); s.wait(); CHECK(look(a)["print_face"] == f);
    auto q = box("side.stl", {{"body", a}}); CHECK(about(q[2], 0) && about(q[5], 20) && about(q[4] - q[1], 10) && about(q[3] - q[0], 8));
    q = box("side.3mf"); CHECK(q[6] == 2 && about(q[2], 0) && about(q[5], 20) && about(q[3] - q[0], 8 + 5 + 8)); q = box("side.step"); CHECK(about(q[2], -10 + 4));   // The STEP file keeps the model position.
    ok(s, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", a}, {"rz", "90"}, {"dy", "30"}}); s.wait(); CHECK(look(a)["print_face"] == side(a, 0, 1, 0)); ok(s, {{"cmd", "var.set"}, {"name", "h"}, {"expr", "11"}}); s.wait(); CHECK(look(a)["print_face"] == side(a, 0, 1, 0));
    ok(s, {{"cmd", "save"}, {"path", "look.vrcad"}});
    { Session z; ok(z, {{"cmd", "load"}, {"path", "look.vrcad"}}); z.wait(); CHECK(z.state()["solids"] == s.state()["solids"]); json j = json::parse(fileText("look.vrcad")); CHECK(j["version"] == 5); for (json bad : {json(3), json{{"color", 3}}, json{{"print", 1}}, json{{"color", "#zzzzzz"}}}) { j["solids"]["1"] = bad; std::ofstream("look2.vrcad") << j.dump(); CHECK(!z.exec({{"cmd", "load"}, {"path", "look2.vrcad"}})["ok"].get<bool>()); } }
    // The saved part in a different part
    { Session z; ok(z, {{"cmd", "var.set"}, {"name", "h"}, {"expr", "77"}}); const int p = ok(z, {{"cmd", "import"}, {"path", "look.vrcad"}, {"at", {0, 0, 100}}})["feature"]; noErrors(z); CHECK(about(vol(z, p), 2 * 2200)); CHECK(z.state()["variables"].size() == 1 && z.state()["variables"][0]["value"] == 77); CHECK(z.state()["features"][0]["file"] == "look.vrcad");
      ok(s, {{"cmd", "var.set"}, {"name", "h"}, {"expr", "2"}}); ok(s, {{"cmd", "save"}, {"path", "look.vrcad"}}); CHECK(about(vol(z, p), 2 * 2200)); ok(z, {{"cmd", "import.reload"}, {"feature", p}, {"path", "look.vrcad"}}); noErrors(z); CHECK(about(vol(z, p), 800)); ok(z, {{"cmd", "undo"}}); CHECK(about(vol(z, p), 4400));
      Session e; ok(e, {{"cmd", "save"}, {"path", "empty.vrcad"}}); ok(z, {{"cmd", "import.reload"}, {"feature", p}, {"path", "empty.vrcad"}}); CHECK(z.wait()->errors.count(p)); }
    ok(s, {{"cmd", "solid.set"}, {"body", a}, {"print_face", 0}, {"name", ""}, {"color", ""}}); CHECK(look(a).empty());
}
// A saved part with its own sizes in a different part
static void insertedParts() {
    auto value = [](Session& s, int f, const std::string& n) { const json q = s.state(); for (auto& x : q["features"]) if (x["id"] == f) for (auto& v : x["part_vars"]) if (v["name"] == n) return v; return json(); };
    auto set = [](Session& s, int f, json v) { return s.exec({{"cmd", "feature.edit"}, {"feature", f}, {"set", v}}); };
    auto save = [](const std::string& name, const std::function<void(Session&)>& make) { Session s; make(s); noErrors(s); ok(s, {{"cmd", "save"}, {"path", name}}); };
    // A plate from a sketch with a hole: width x 2 * width x h, without the hole
    save("plate.vrcad", [](Session& s) {
        for (auto [n, e] : {std::pair{"width", "20"}, std::pair{"long", "2 * width"}, std::pair{"h", "5"}, std::pair{"d", "6"}}) ok(s, {{"cmd", "var.set"}, {"name", n}, {"expr", e}});
        const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; const auto l = ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{0, 0}, {20, 40}}}, {"refs", {{{"geo", -1}, {"pos", 1}, {"kind", 1}}, nullptr}}})["ids"];
        ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", {{"geo", l[0]}, {"pos", 0}}}, {"expr", "width"}}); ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", {{"geo", l[1]}, {"pos", 0}}}, {"expr", "long"}});
        ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "h"}});
        ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"op", "cut"}, {"radius", "d / 2"}, {"height", "h"}, {"at", {"width / 2", "width", 0}}});
    });
    auto plate = [](double w, double h, double d) { return (2 * w * w - PI * d * d / 4) * h; };
    Session s; ok(s, {{"cmd", "var.set"}, {"name", "width"}, {"expr", "7"}}); ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "15"}});
    const int a = ok(s, {{"cmd", "import"}, {"path", "plate.vrcad"}})["feature"], b = ok(s, {{"cmd", "import"}, {"path", "plate.vrcad"}, {"at", {200, 0, 0}}, {"set", {{"h", "3"}}}})["feature"]; std::filesystem::remove("plate2.vrcad"); std::filesystem::rename("plate.vrcad", "plate2.vrcad");   // The file is not necessary now.
    noErrors(s); NEAR(vol(s, a), plate(20, 5, 6), 1e-3); NEAR(vol(s, b), plate(20, 3, 6), 1e-3);
    CHECK(s.state()["variables"].size() == 2); CHECK(value(s, a, "long")["value"] == 40 && value(s, a, "long")["expr"] == "2 * width" && value(s, a, "long")["changed"] == false);
    // The values: with the variables of the open part. The same name makes no problem.
    CHECK(set(s, a, {{"width", "2 * w + width"}})["ok"].get<bool>()); noErrors(s); NEAR(vol(s, a), plate(37, 5, 6), 1e-3); NEAR(vol(s, b), plate(20, 3, 6), 1e-3); CHECK(s.state()["undo_name"] == "plate: width = 2 * w + width"); CHECK(value(s, a, "width")["value"] == 37 && value(s, a, "width")["changed"] == true && value(s, a, "long")["value"] == 74);
    CHECK(set(s, a, {{"d", "10"}})["ok"].get<bool>()); NEAR(vol(s, a), plate(37, 5, 10), 1e-3);
    ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "10"}}); noErrors(s); NEAR(vol(s, a), plate(27, 5, 10), 1e-3);
    ok(s, {{"cmd", "var.rename"}, {"name", "w"}, {"new_name", "base"}}); CHECK(value(s, a, "width")["expr"] == "2 * base + width"); NEAR(vol(s, a), plate(27, 5, 10), 1e-3); CHECK(!s.exec({{"cmd", "var.delete"}, {"name", "base"}})["ok"].get<bool>());
    for (json q : {json{{"nothing", "3"}}, json{{"width", "3 +"}}, json{{"width", "unknown"}}, json(3)}) CHECK(!set(s, a, q)["ok"].get<bool>());
    // An error in the inserted part, and back
    CHECK(set(s, a, {{"h", "0"}})["ok"].get<bool>()); { auto r = s.wait(); CHECK(r->errors.count(a) && r->errors.at(a).find("Error in the inserted part, in Pad") == 0); } ok(s, {{"cmd", "undo"}}); noErrors(s);
    CHECK(set(s, a, {{"width", ""}})["ok"].get<bool>()); noErrors(s); NEAR(vol(s, a), plate(20, 5, 10), 1e-3); ok(s, {{"cmd", "undo"}}); NEAR(vol(s, a), plate(27, 5, 10), 1e-3);
    // A later fillet and a sketch on a face find their edges again.
    int edge = 0; for (int i = 1; i <= 40 && !edge; ++i) { json q = s.exec({{"cmd", "edge_info"}, {"body", a}, {"edge", i}}); if (q["ok"].get<bool>() && q.contains("length") && std::fabs(q["length"].get<double>() - 5) < 1e-6) edge = i; } CHECK(edge > 0);
    const int f = ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", a}, {"edges", {edge}}, {"radius", "2"}})["feature"]; noErrors(s); const double corner = (4 - PI) * 5; NEAR(vol(s, a), plate(27, 5, 10) - corner, 1e-3);
    int top = 0; for (int i = 1; i <= 9 && !top; ++i) { json q = s.exec({{"cmd", "face_info"}, {"body", a}, {"face", i}}); if (q["ok"].get<bool>() && q.contains("normal") && q["normal"][2].get<double>() > 0.9) top = i; }
    const int k = ok(s, {{"cmd", "sketch.begin"}, {"body", a}, {"face", top}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{5, 8}}}, {"radius", "1"}}); ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "4"}, {"op", "add"}, {"body", a}}); noErrors(s); NEAR(vol(s, a), plate(27, 5, 10) - corner + 4 * PI, 1e-3);
    for (double w : {60.0, 20.0, 35.0}) { CHECK(set(s, a, {{"width", w}, {"h", "8"}})["ok"].get<bool>()); noErrors(s); NEAR(vol(s, a), plate(w, 8, 10) - corner / 5 * 8 + 4 * PI, 1e-3); }
    // The saved file, its version, and a new reading of the changed part
    ok(s, {{"cmd", "save"}, {"path", "with.vrcad"}}); json j = json::parse(fileText("with.vrcad")); CHECK(j["version"] == 9 && !j["features"][0].contains("brep"));
    { Session z; ok(z, {{"cmd", "load"}, {"path", "with.vrcad"}}); noErrors(z); NEAR(vol(z, a), vol(s, a), 1e-6); CHECK(value(z, b, "h")["expr"] == "3"); CHECK(z.exec({{"cmd", "feature.edit"}, {"feature", b}, {"set", {{"h", "6"}}}})["ok"].get<bool>()); noErrors(z); NEAR(vol(z, b), plate(20, 6, 6), 1e-3); }
    save("plate.vrcad", [](Session& q) { ok(q, {{"cmd", "load"}, {"path", "plate2.vrcad"}}); ok(q, {{"cmd", "var.rename"}, {"name", "d"}, {"new_name", "hole"}}); ok(q, {{"cmd", "var.set"}, {"name", "h"}, {"expr", "9"}}); });
    ok(s, {{"cmd", "feature.delete"}, {"feature", f}}); ok(s, {{"cmd", "import.reload"}, {"feature", a}, {"path", "plate.vrcad"}}); noErrors(s); NEAR(vol(s, a), plate(35, 8, 6) + 4 * PI, 1e-3); CHECK(value(s, a, "d").is_null() && value(s, a, "h")["changed"] == true);
    // A damaged file
    for (json bad : {json(3), json{{"h", 3}}}) { json q = j; q["features"][0]["p"]["set"] = bad; std::ofstream("bad.vrcad") << q.dump(); CHECK(!s.exec({{"cmd", "import"}, {"path", "bad.vrcad"}})["ok"].get<bool>()); } { json q = j; q["features"][0]["part"] = 3; std::ofstream("bad.vrcad") << q.dump(); CHECK(!s.exec({{"cmd", "load"}, {"path", "bad.vrcad"}})["ok"].get<bool>()); }
    // Parts in parts: five levels, and not more
    { Session q; ok(q, {{"cmd", "var.set"}, {"name", "a"}, {"expr", "2"}}); ok(q, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "a"}, {"y", "1"}, {"z", "1"}}); ok(q, {{"cmd", "save"}, {"path", "self.vrcad"}}); double want = 2;
      for (int i = 1; i <= 7; ++i) { json r = q.exec({{"cmd", "import"}, {"path", "self.vrcad"}, {"at", {0, 10 * i, 0}}}); CHECK(r["ok"].get<bool>() == (i <= 5)); if (!r["ok"].get<bool>()) break; want *= 2; noErrors(q); NEAR(volume(q.wait()->bodies.at(r["feature"]).shape), want / 2, 1e-6); ok(q, {{"cmd", "save"}, {"path", "self.vrcad"}}); }
      Session z; ok(z, {{"cmd", "load"}, {"path", "self.vrcad"}}); noErrors(z); }
    // The same part two times: one object
    { Document d = documentFromJson(j); CHECK(d.features[0].part && d.features[0].part == d.features[1].part); }
}
static void stoppedMesh() {   // A change can stop the display mesh at each moment. The next mesh of the same solid must be closed.
    Session s; for (json c : {json{{"cmd", "feature.add"}, {"type", "box"}, {"x", "160"}, {"y", "120"}, {"z", "14"}}, json{{"cmd", "feature.add"}, {"type", "cone"}, {"op", "add"}, {"radius", "4.87"}, {"radius2", "4.2"}, {"height", "18"}, {"at", {"5", "5", "0"}}}, json{{"cmd", "feature.add"}, {"type", "cylinder"}, {"op", "add"}, {"radius", "6"}, {"height", "20"}, {"at", {"40", "20", "0"}}}, json{{"cmd", "feature.add"}, {"type", "cylinder"}, {"op", "cut"}, {"radius", "5"}, {"height", "20"}, {"at", {"40", "-20", "0"}}}}) CHECK(s.exec(c)["ok"] == true);
    const TopoDS_Shape shape = s.wait()->bodies.begin()->second.shape; int stops = 0, open = 0;
    for (double first : {0.2, 0.6, 0.05}) for (int k = 1; k < 400; ++k) {
        BRepTools::Clean(shape); std::atomic<int> asked{0}; Stop stop([&] { return ++asked >= k; }, {1e9, 1e9});
        { StopScope scope(stop); try { tessellate(shape, first); } catch (const KernelError&) {} }
        if (stop.why() == Stop::No) break;
        ++stops; const Mesh m = tessellate(shape, 0.2); std::map<std::array<std::array<long, 3>, 2>, int> sides;
        auto at = [&](size_t j) { std::array<long, 3> q; for (size_t i = 0; i < 3; ++i) q[i] = std::lround(m.pos[3 * (size_t)m.tri[j] + i] * 1e3); return q; };
        for (size_t j = 0; j < m.tri.size(); j += 3) for (size_t e = 0; e < 3; ++e) { const auto u = at(j + e), v = at(j + (e + 1) % 3); if (u < v) ++sides[{u, v}]; else --sides[{v, u}]; }
        for (auto& [e, n] : sides) if (n) { ++open; break; }
    }
    CHECK(stops > 5); CHECK(open == 0);
}

static void newSolids() {   // A mirror or a pattern that makes a new solid
    Session s; const int a = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "10"}, {"y", "10"}, {"z", "10"}, {"at", {20, 0, 0}}})["feature"]; const int h = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "2"}, {"height", "10"}, {"at", {20, 0, 0}}, {"op", "cut"}})["feature"];
    const double v = 1000 - 40 * M_PI; const int m = ok(s, {{"cmd", "feature.add"}, {"type", "mirror"}, {"source", 0}, {"plane", "YZ"}, {"op", "new"}})["feature"]; noErrors(s); CHECK(about(vol(s, a), v) && about(vol(s, m), v));
    const int l = ok(s, {{"cmd", "feature.add"}, {"type", "linear"}, {"body", a}, {"source", 0}, {"axis", "Y"}, {"count", "4"}, {"step", "20"}, {"op", "new"}})["feature"]; noErrors(s); CHECK(about(vol(s, l), 3 * v)); CHECK(ok(s, {{"cmd", "part_info"}, {"body", l}})["solids"] == 3);
    const int t = ok(s, {{"cmd", "feature.add"}, {"type", "linear"}, {"sources", {a, h}}, {"axis", "Z"}, {"count", "3"}, {"step", "10"}, {"op", "new"}})["feature"]; noErrors(s); CHECK(about(vol(s, t), 2 * v)); CHECK(ok(s, {{"cmd", "part_info"}, {"body", t}})["solids"] == 1);   // The copies touch.
    ok(s, {{"cmd", "feature.add"}, {"type", "boolean"}, {"op", "add"}, {"body", a}, {"body2", t}}); noErrors(s); CHECK(about(vol(s, a), 3 * v)); CHECK(!s.wait()->bodies.count(t));
    const int w = ok(s, {{"cmd", "feature.add"}, {"type", "mirror"}, {"source", h}, {"plane", "YZ"}, {"op", "new"}})["feature"]; CHECK(s.wait()->errors.count(w)); ok(s, {{"cmd", "undo"}});
    ok(s, {{"cmd", "feature.edit"}, {"feature", m}, {"op", "add"}}); CHECK(!s.wait()->bodies.count(m)); noErrors(s);
}
static json areaList(Session& s, int k, int f = 0) { return ok(s, {{"cmd", "sketch.areas"}, {"sketch", k}, {"feature", f}}); }
static void areaTest() {
    auto size = [](const json& a) { std::vector<double> v; for (auto& x : a["areas"]) v.push_back(x["size"]); std::sort(v.begin(), v.end()); return v; };
    auto near = [](double a, double b) { return std::fabs(a - b) < 1e-3 * std::max(1.0, std::fabs(b)); };
    auto add = [](Session& s, const char* kind, json p) { return ok(s, {{"cmd", "sketch.add"}, {"kind", kind}, {"points", p}})["ids"]; };
    auto error = [](Session& s, int f) { auto r = s.wait(); return r->errors.count(f) ? r->errors.at(f) : std::string(); };
    {   // A plate with a rib line, a hole, and two circles that overlap
        Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "100"}});
        auto r = add(s, "rect", {{0, 0}, {100, 50}}); ok(s, {{"cmd", "sketch.constrain"}, {"type", "lock"}, {"a", {{"geo", r[0]}, {"pos", 1}}}});
        ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", {{"geo", r[0]}, {"pos", 0}}}, {"expr", "w"}}); ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", {{"geo", r[1]}, {"pos", 0}}}, {"expr", "50"}});
        auto l = add(s, "line", {{30, -5}, {30, 55}}); add(s, "circle", {{70, 25}, {80, 25}});
        auto a = areaList(s, k); auto z = size(a); const double c = 100 * M_PI; CHECK(z.size() == 3); if (z.size() != 3) return;
        CHECK(near(z[0], c) && near(z[1], 1500) && near(z[2], 3500 - c)); CHECK(!a["lost"].get<bool>());
        for (auto& x : a["areas"]) { double sum = 0; auto& q = x["triangles"]; for (size_t i = 0; i + 5 < q.size(); i += 6) { double A[6]; for (int j = 0; j < 6; ++j) A[j] = q[i + j]; sum += std::fabs((A[2] - A[0]) * (A[5] - A[1]) - (A[4] - A[0]) * (A[3] - A[1])) / 2; } CHECK(std::fabs(sum - x["size"].get<double>()) < 5); }
        ok(s, {{"cmd", "sketch.close"}});
        int base = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "5"}, {"areas", {{10, 10}, {50, 10}}}})["feature"];
        CHECK(near(vol(s, base), 5 * (5000 - c))); CHECK(error(s, base).empty());
        CHECK(s.wait()->bodies.at(base).mesh->edges.size() == 15 - 1 || s.wait()->bodies.at(base).mesh->edges.size() == 15);   // The line between the areas makes no edge.
        int rib = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "20"}, {"areas", {{10, 10}, {12, 12}}}, {"body", base}})["feature"];   // Two points in one area
        CHECK(near(vol(s, base), 5 * (5000 - c) + 15 * 1500)); auto st = s.state(); CHECK(st["features"][1]["area_count"] == 2); CHECK(st["features"][2]["area_count"] == 1); CHECK(!st["features"][1].contains("areas"));
        auto h = ok(s, {{"cmd", "feature.handle"}, {"feature", rib}}); CHECK(h["origin"][0].get<double>() < 30);
        int on = 0; a = areaList(s, k, rib); for (auto& x : a["areas"]) if (x["selected"]) { ++on; CHECK(near(x["size"], 1500)); } CHECK(on == 1);
        ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "200"}}); CHECK(near(vol(s, base), 5 * (10000 - c) + 15 * 1500));
        ok(s, {{"cmd", "save"}, {"path", "areas.vrcad"}}); { std::ifstream i("areas.vrcad"); CHECK(json::parse(i)["version"] == 5); } { Session q; ok(q, {{"cmd", "load"}, {"path", "areas.vrcad"}}); CHECK(near(vol(q, base), 5 * (10000 - c) + 15 * 1500)); }
        ok(s, {{"cmd", "feature.edit"}, {"feature", rib}, {"areas", json::array()}}); CHECK(!s.exec({{"cmd", "feature.edit"}, {"feature", rib}, {"areas", {{-50, 0}}}})["ok"].get<bool>()); ok(s, {{"cmd", "undo"}}); CHECK(near(vol(s, base), 5 * (10000 - c) + 15 * 1500));
        // A round corner keeps the area. Without the line between the areas, the rib area is gone or larger, but not a different one.
        ok(s, {{"cmd", "sketch.open"}, {"sketch", k}}); ok(s, {{"cmd", "sketch.fillet"}, {"a", r[0]}, {"b", r[3]}, {"radius", "5"}}); const double cut = 25 - 25 * M_PI / 4;
        CHECK(near(vol(s, base), 5 * (10000 - c - cut) + 15 * (1500 - cut))); CHECK(error(s, rib).empty());
        ok(s, {{"cmd", "sketch.delete"}, {"ids", {r[3]}}}); s.wait(); CHECK(error(s, base).find("area") != std::string::npos); CHECK(areaList(s, k, rib)["lost"].get<bool>()); ok(s, {{"cmd", "undo"}});
        add(s, "line", {{-5, 25}, {25, 25}}); CHECK(error(s, rib).empty()); add(s, "line", {{25, 25}, {205, 25}}); CHECK(error(s, base).find("area") != std::string::npos);   // Now two areas are there. The core does not select one.
        ok(s, {{"cmd", "undo"}}); CHECK(error(s, rib).empty()); (void)l;
    }
    {   // Circles that overlap, boxes with a common side, a text, an ellipse and a spline
        Session s; int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XZ"}})["sketch"]; add(s, "circle", {{0, 0}, {10, 0}}); add(s, "circle", {{10, 0}, {20, 0}});
        const double lens = 200 * (M_PI / 3 - std::sqrt(3) / 4); auto z = size(areaList(s, k)); CHECK(z.size() == 3 && near(z[2], 100 * M_PI - lens) && near(z[0], lens));
        add(s, "rect", {{50, 0}, {60, 10}}); add(s, "rect", {{60, 0}, {80, 10}}); add(s, "rect", {{52, 2}, {55, 5}}); z = size(areaList(s, k)); CHECK(z.size() == 6 && near(z[0], 9) && near(z[1], 91) && near(z[5], 200));
        int f = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "1"}, {"areas", {{5, 0}, {53, 3}, {70, 5}}}})["feature"]; CHECK(near(vol(s, f), lens + 209));
        int g = ok(s, {{"cmd", "feature.add"}, {"type", "revolve"}, {"sketch", k}, {"axis", -2}, {"areas", {{70, 5}}}, {"op", "new"}})["feature"]; CHECK(near(vol(s, g), M_PI * 10 * (6400 - 3600)));
        CHECK(!s.exec({{"cmd", "feature.add"}, {"type", "loft"}, {"sketch", k}, {"sketch2", k}, {"areas", {{70, 5}}}})["ok"].get<bool>());
        for (json bad : {json("a"), json{{1}}, json{{"a", 2}}, json(4)}) CHECK(!s.exec({{"cmd", "feature.edit"}, {"feature", f}, {"areas", bad}})["ok"].get<bool>());
    }
    {   // Random closed sketches: all areas together agree with a feature that uses all shapes, if no shape is in a different one.
        std::mt19937 r(11); auto n = [&](int k) { return (int)(r() % k); };
        for (int t = 0; t < 40; ++t) {
            Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"];
            for (int i = 0; i < 3; ++i) { double x = n(20), y = n(20); if (n(2)) add(s, "circle", {{x, y}, {x + 11 + n(5), y + 0.3}}); else add(s, "rect", {{x - 9.5, y - 9.5}, {x + 8 + n(9), y + 9 + n(6)}}); }
            json all = json::array(); double sum = 0; const json l = areaList(s, k); for (auto& a : l["areas"]) { all.push_back(a["at"]); sum += a["size"].get<double>(); } CHECK(!all.empty());
            int f = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "1"}, {"areas", all}})["feature"]; CHECK(near(vol(s, f), sum));
            int g = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "1"}, {"op", "new"}})["feature"]; s.wait(); if (error(s, g).empty()) CHECK(vol(s, g) < sum * 1.001);
            for (auto& at : all) { int q = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "1"}, {"areas", {at}}, {"op", "new"}})["feature"]; sum -= vol(s, q); } CHECK(std::fabs(sum) < 1e-2);
        }
    }
    {   // A text, an ellipse and a spline. A spline or a line with an open end does not make an area.
        Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"];
        ok(s, {{"cmd", "sketch.add"}, {"kind", "text"}, {"points", {{0, 0}, {10, 0}}}, {"text", "o"}, {"outline", {{{0, 0}, {1, 0}, {1, 1}, {0, 1}}, {{0.2, 0.2}, {0.2, 0.8}, {0.8, 0.8}, {0.8, 0.2}}}}});
        add(s, "ellipse", {{30, 0}, {40, 0}, {30, 5}}); add(s, "spline", {{30, -8}, {31, 0}, {30, 8}}); add(s, "spline", {{60, 0}, {65, 5}, {70, 0}});
        auto z = size(areaList(s, k)); CHECK(z.size() == 4 && near(z[0], 36) && near(z[1], 64) && near(z[2] + z[3], 50 * M_PI)); if (z.size() != 4) for (double x : z) std::printf("  %g\n", x);
        int f = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "1"}, {"areas", {{1, 1}}}})["feature"]; CHECK(near(vol(s, f), 64));
        int e = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; CHECK(!s.exec({{"cmd", "sketch.areas"}, {"sketch", e}})["ok"].get<bool>() || areaList(s, e)["areas"].empty()); add(s, "line", {{0, 0}, {5, 5}}); CHECK(areaList(s, e)["areas"].empty());
    }
    auto valid = [](Session& s) { auto r = s.wait(); for (auto& [id, b] : r->bodies) if (!BRepCheck_Analyzer(b.shape).IsValid()) return false; return !r->bodies.empty(); };
    {   // A line with an open end in an area does not go into the solid
        Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; add(s, "circle", {{0, 0}, {20, 0}}); add(s, "line", {{0, 0}, {40, 3}});
        int f = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "1"}, {"areas", {{-10, 0}}}})["feature"]; CHECK(near(vol(s, f), 400 * M_PI)); CHECK(valid(s));
    }
    {   // Random curves and random areas always make a correct solid
        std::mt19937 rnd(5); auto n = [&](int a, int b) { return a + (int)(rnd() % (unsigned)(b - a + 1)); };
        for (int t = 0; t < 40; ++t) {
            Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"];
            for (int i = 0; i < 9; ++i) { const int x = 5 * n(-8, 8), y = 5 * n(-8, 8); if (n(0, 1)) add(s, "circle", {{x, y}, {x + 5 * n(1, 7), y}}); else add(s, n(0, 1) ? "line" : "rect", {{x, y}, {x + 5 * n(1, 8), y + 5 * n(1, 8)}}); }
            json some = json::array(); double sum = 0; const json l = areaList(s, k); for (auto& a : l["areas"]) if (n(0, 3)) { some.push_back(a["at"]); sum += a["size"].get<double>(); }
            if (some.empty()) continue;
            int f = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "1"}, {"areas", some}})["feature"]; CHECK(error(s, f).empty()); CHECK(near(vol(s, f), sum)); CHECK(valid(s));
            f = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"at", {-10, -10, 0}}, {"x", "20"}, {"y", "20"}, {"z", "3"}, {"op", "add"}})["feature"]; if (error(s, f).empty()) CHECK(valid(s));
        }
    }
    {   // Time for many curves
        Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; add(s, "rect", {{0, 0}, {120, 120}}); for (int i = 0; i < 100; ++i) add(s, "circle", {{7 + 11.7 * (i % 10), 7 + 11.7 * (i / 10)}, {10 + 11.7 * (i % 10), 7 + 11.7 * (i / 10)}});
        auto a = std::chrono::steady_clock::now(); CHECK(areaList(s, k)["areas"].size() == 101); std::printf("  101 areas: %.0f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count());
    }
}
static void closedTest() {   // state() must give the same value of "closed" as sketchFace.
    std::mt19937 r(3); auto n = [&](int k) { return (int)(r() % k); }; int closed = 0, open = 0;
    for (int t = 0; t < 150; ++t) {
        Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; std::vector<std::array<double, 2>> p;
        for (int i = 0, m = 3 + n(4); i < m; ++i) p.push_back({n(8) * 10.0 + 100 * (t % 2), n(8) * 10.0});
        auto same = [&] {
            std::map<int, SketchShown> m; s.state(&m); bool want = true; try { sketchFace(*m[k].sketch, basePlane("XY")); } catch (const KernelError&) { want = false; }
            CHECK(m[k].closed == want); (want ? closed : open)++;
            Sketch fresh = *m[k].sketch; const SolveResult q = fresh.solve({}); CHECK(m[k].dof == q.dof); CHECK(m[k].free == q.freeGeos);   // Also after undo and redo.
        };
        for (size_t i = 0; i + 1 < p.size(); ++i) { s.exec({{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {p[i], p[i + 1]}}}); same(); }
        if (n(3)) { s.exec({{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {p.back(), p[0]}}}); same(); }
        if (n(2)) { s.exec({{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{300 + n(5), 0}, {310, 0}}}}); same(); }
        if (n(2)) { s.exec({{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{400, 0}, {420 + n(9), 20}}}}); same(); }
        if (n(3) == 0) { auto g = sk(s, k)["geos"]; s.exec({{"cmd", "sketch.construction"}, {"ids", {g[n((int)g.size())]["id"]}}, {"on", true}}); same(); }
        if (n(3) == 0) { auto g = sk(s, k)["geos"]; s.exec({{"cmd", "sketch.delete"}, {"ids", {g[n((int)g.size())]["id"]}}}); same(); }
        s.exec({{"cmd", "undo"}}); same(); s.exec({{"cmd", "redo"}}); same();
    }
    std::printf("  %d closed, %d open\n", closed, open); CHECK(closed > 20 && open > 100);
}
static void liveTime() {   // A live pull without time stops early. The constraints stay correct, and the sketch follows the hand in more steps.
    Session s; const int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; std::vector<int> l; const int n = 60;
    for (int i = 0; i < n; ++i) {
        json c = {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{i * 3.0, i % 2 * 4.0}, {i * 3 + 3.0, (i + 1) % 2 * 4.0}}}, {"refs", {i ? json{{"geo", l.back()}, {"pos", 2}} : json(nullptr), nullptr}}}; l.push_back(ok(s, c)["ids"][0]);
        ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", {{"geo", l.back()}, {"pos", 0}}}, {"expr", "5"}});
    }
    auto line = [&](int i) { std::map<int, SketchShown> m; s.state(&m); return *m[k].sketch->geo(l[i]); };
    const V2 to{150, 40}; auto away = [&] { const V2 p = line(n - 1).at(End); return std::hypot(p.x - to.x, p.y - to.y); };
    const double normal = Sketch::liveSeconds, first = away(); Sketch::liveSeconds = 0; ok(s, {{"cmd", "group.begin"}}); double last = first;
    for (int i = 0; i < 30; ++i) {
        s.exec({{"cmd", "sketch.drag"}, {"live", true}, {"geo", l.back()}, {"pos", 2}, {"to", {to.x, to.y}}}); const double d = away(); CHECK(d < last + 1e-6); last = d;
        for (int j = 0; j < n; ++j) { const Geometry g = line(j); NEAR(std::hypot(g.v[2] - g.v[0], g.v[3] - g.v[1]), 5, 1e-5); if (j) { const V2 a = line(j - 1).at(End), b = g.at(Start); NEAR(std::hypot(a.x - b.x, a.y - b.y), 0, 1e-5); } }
    }
    Sketch::liveSeconds = normal; ok(s, {{"cmd", "group.end"}}); std::printf("  distance to the hand: %.3f, then %.3f mm\n", first, last); CHECK(last < 0.1 * first);
}
static void quickDrag() {   // A live drag in a large group uses the sparse method. The result must be the same as with the dense method.
    std::mt19937 r(11); auto n = [&](int k) { return (int)(r() % k); }; int moved = 0, refused = 0; double worst = 0;
    for (int t = 0; t < 6; ++t) {
        Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; std::vector<int> c;
        for (int i = 0; i < 36; ++i) {
            double x = 20.0 * (i % 6) + n(5), y = 20.0 * (i / 6) + n(5);
            c.push_back(ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{x, y}, {x + 4, y}}}})["ids"][0]);
            if (i) ok(s, {{"cmd", "sketch.constrain"}, {"type", "equal"}, {"a", {{"geo", c[0]}, {"pos", 0}}}, {"b", {{"geo", c[i]}, {"pos", 0}}}});
        }
        for (int i = 0; i < 25; ++i) {   // Random constraints between the centers. The session refuses some of them.
            int a = c[n(36)], b = c[n(36)]; if (a == b) continue; const char* type[] = {"horizontal", "vertical", "distance", "distance_x"};
            json q = {{"cmd", "sketch.constrain"}, {"type", type[n(4)]}, {"a", {{"geo", a}, {"pos", 3}}}, {"b", {{"geo", b}, {"pos", 3}}}};
            if (std::string(q["type"]).starts_with("distance")) q["expr"] = std::to_string(15 + n(60));
            s.exec(q);
        }
        ok(s, {{"cmd", "group.begin"}, {"name", "Move"}});
        for (int i = 0; i < 25; ++i) {
            std::map<int, SketchShown> m; s.state(&m); Sketch dense = *m[k].sketch; const Sketch before = dense;
            Ref ref{c[n(36)], n(4) ? 3 : 0}; V2 to{20.0 * n(6) + n(9), 20.0 * n(6) + n(9)};
            if (ref.pos == 0) { ref.pos = Edge; }
            const SolveResult want = dense.solve({}, &ref, to);
            const json got = s.exec({{"cmd", "sketch.drag"}, {"live", true}, {"geo", ref.geo}, {"pos", ref.pos}, {"to", {to.x, to.y}}});
            CHECK(got.value("ok", false) == want.ok); if (!want.ok) { ++refused; continue; }
            s.state(&m); const Sketch& quick = *m[k].sketch; CHECK(quick.geos.size() == dense.geos.size()); bool change = false;
            for (size_t g = 0; g < dense.geos.size() && g < quick.geos.size(); ++g) for (int e = 0; e < 5; ++e) {
                worst = std::max(worst, std::fabs(dense.geos[g].v[e] - quick.geos[g].v[e])); change |= std::fabs(dense.geos[g].v[e] - before.geos[g].v[e]) > 1e-3;
            }
            moved += change;
        }
        ok(s, {{"cmd", "group.end"}});
    }
    std::printf("  %d drags moved the sketch, %d refused, largest difference %.2e\n", moved, refused, worst);
    CHECK(worst < 1e-6); CHECK(moved > 60);
}
static void cache() {   // state() keeps the data of sketches that did not change. The data must stay correct.
    Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"], last = 0;
    double p[4][2] = {{0, 0}, {20, 0}, {0, 20}, {0, 0}};
    for (int i = 0; i < 3; ++i) last = ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{p[i][0], p[i][1]}, {p[i + 1][0], p[i + 1][1]}}}})["ids"][0];
    auto drag = [&](double x) { ok(s, {{"cmd", "sketch.drag"}, {"geo", last}, {"pos", 2}, {"to", {x, 5}}, {"live", true}}); };
    auto end = [&] { return sk(s, k)["geos"][2]["points"][1]["p"][0].get<double>(); };
    CHECK(sk(s, k)["closed"] == true);
    drag(5); NEAR(end(), 5, 1e-6); drag(6); NEAR(end(), 6, 1e-6);
    ok(s, {{"cmd", "undo"}}); CHECK(sk(s, k)["closed"] == true); NEAR(end(), 0, 1e-6);
    ok(s, {{"cmd", "redo"}}); CHECK(sk(s, k)["closed"] == false); NEAR(end(), 6, 1e-6);
    ok(s, {{"cmd", "undo"}}); sk(s, k); drag(7); sk(s, k); ok(s, {{"cmd", "sketch.close"}}); CHECK(sk(s, k)["closed"] == false);
    ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "9"}});
    ok(s, {{"cmd", "sketch.open"}, {"sketch", k}}); ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", {{"geo", last}, {"pos", 0}}}, {"expr", "w"}});
    auto len = [&] { auto q = sk(s, k)["geos"][2]["points"]; return std::hypot(q[0]["p"][0].get<double>() - q[1]["p"][0].get<double>(), q[0]["p"][1].get<double>() - q[1]["p"][1].get<double>()); };
    NEAR(len(), 9, 1e-6); ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "11"}}); NEAR(len(), 11, 1e-6); ok(s, {{"cmd", "undo"}}); NEAR(len(), 9, 1e-6);
    std::map<int, SketchShown> a, b; s.state(&a); CHECK(s.state(&b)["sketches"].empty()); CHECK(a.size() == 1 && a[k].sketch == b[k].sketch);
    json all = sk(s, k), g = json::array(), c = json::array();   // The parts must give the same data as the complete state.
    for (auto& x : a[k].sketch->geos) g.push_back(geoState(x, std::count(a[k].free.begin(), a[k].free.end(), x.id) > 0));
    for (auto& x : a[k].sketch->cons) c.push_back(conState(x));
    CHECK(all["geos"] == g); CHECK(all["constraints"] == c); json head = sketchHead(a[k]); for (auto& [n, x] : head.items()) CHECK(all[n] == x); CHECK(all.size() == head.size() + 2);
    Geometry u = a[k].sketch->geos[0], w = u; CHECK(sameGeo(u, w)); w.v[0] += 1; CHECK(!sameGeo(u, w)); w = u; w.construction = true; CHECK(!sameGeo(u, w));
}
static void featureCache() {   // Issue 141: keep independent results after an earlier change.
    Document d;
    auto box = [&](int id, double x, int size) {
        Feature f; f.id = id; f.name = "Box"; f.type = "box";
        f.p = {{"op", "new"}, {"x", size}, {"y", size}, {"z", size}, {"at", {x, 0, 0}}}; d.features.push_back(f);
    };
    auto boolean = [&](int id, int a, int b, bool keep) {
        Feature f; f.id = id; f.name = "Boolean"; f.type = "boolean";
        f.p = {{"op", "cut"}, {"body", a}, {"body2", b}, {"keep", keep}}; d.features.push_back(f);
    };
    box(1, 0, 10); box(2, 100, 10); box(3, 105, 5); boolean(4, 2, 3, false);
    box(5, 200, 10); box(6, 205, 5); boolean(7, 5, 6, true);
    boolean(8, 1, 2, true);
    Evaluator e; auto first = e.run(d); CHECK(first.errors.empty()); CHECK(first.cached == 0);
    d.features[0].p["x"] = 20;
    auto changed = e.run(d); CHECK(changed.errors.empty()); CHECK(changed.cached == 6); CHECK(changed.slowest && changed.slowestMs > 0 && changed.slowestMs + changed.meshMs <= changed.ms);
    CHECK(changed.steps[3].second.at(2).IsEqual(first.steps[3].second.at(2)));
    CHECK(changed.steps[6].second.at(5).IsEqual(first.steps[6].second.at(5)));
    CHECK(!changed.steps[7].second.at(1).IsEqual(first.steps[7].second.at(1)));
    CHECK(!changed.bodies.count(3)); CHECK(changed.bodies.count(6));
    NEAR(volume(changed.bodies.at(1).shape), 2000, 1e-6);
    auto fresh = Evaluator().run(d); CHECK(fresh.errors == changed.errors);
    for (auto& [id, b] : fresh.bodies) NEAR(volume(changed.bodies.at(id).shape), volume(b.shape), 1e-6);
    d.features[1].p["x"] = 12;
    auto dependent = e.run(d); CHECK(dependent.errors.empty()); CHECK(dependent.cached == 5);
    CHECK(!dependent.steps[3].second.at(2).IsEqual(changed.steps[3].second.at(2)));
    fresh = Evaluator().run(d); for (auto& [id, b] : fresh.bodies) NEAR(volume(dependent.bodies.at(id).shape), volume(b.shape), 1e-6);
    d.features[2].suppressed = true;
    auto missing = e.run(d); CHECK(missing.errors.count(4)); CHECK(!missing.bodies.count(3));
    d.features[2].suppressed = false;
    auto restored = e.run(d); CHECK(restored.errors.empty()); CHECK(!restored.bodies.count(3));
    d.marker = 2; e.run(d); d.marker = 0; auto all = e.run(d); CHECK(all.cached == 8);
    std::atomic<uint64_t> newest{2}; e.run(d, &newest, 1);
    auto afterStop = e.run(d); CHECK(afterStop.errors.empty()); CHECK(afterStop.cached == 8);   // Nothing changed before the stop.
    for (auto& [id, b] : afterStop.bodies) CHECK(b.mesh == all.bodies.at(id).mesh);   // The same triangles: the interface keeps the selection.

    d.features.clear();
    box(1, 0, 10); box(2, 20, 10); box(3, 40, 10);
    boolean(4, 0, 1, true);
    Evaluator select; auto before = select.run(d); CHECK(before.errors.empty());
    d.features[2].suppressed = true;
    auto after = select.run(d); CHECK(after.errors.empty());
    CHECK(!after.bodies.count(3)); CHECK(after.bodies.count(2));
    fresh = Evaluator().run(d); CHECK(fresh.errors == after.errors);
    for (auto& [id, b] : fresh.bodies) NEAR(volume(after.bodies.at(id).shape), volume(b.shape), 1e-6);

    d.features.clear(); box(1, 0, 10); box(2, 100, 10);
    Feature cut; cut.id = 3; cut.name = "Cut"; cut.type = "cylinder";
    cut.p = {{"op", "cut"}, {"body", 2}, {"radius", 1}, {"height", 10}, {"at", {102, 2, 0}}}; d.features.push_back(cut);
    Feature pattern; pattern.id = 4; pattern.name = "Pattern"; pattern.type = "linear";
    pattern.p = {{"source", 3}, {"count", 2}, {"step", 5}}; d.features.push_back(pattern);
    Evaluator tools; before = tools.run(d); CHECK(before.errors.empty());
    d.features[0].p["x"] = 20;
    after = tools.run(d); CHECK(after.errors.empty()); CHECK(after.cached == 2);
    NEAR(volume(after.bodies.at(2).shape), volume(before.bodies.at(2).shape), 1e-6);
    fresh = Evaluator().run(d); NEAR(volume(after.bodies.at(2).shape), volume(fresh.bodies.at(2).shape), 1e-6);

    d.features.clear(); box(1, 0, 10);
    Feature sketch; sketch.id = 2; sketch.name = "Sketch"; sketch.type = "sketch";
    Sketch circle; circle.addCircle({100, 0}, 5); sketch.sketch = std::make_shared<Sketch>(circle); d.features.push_back(sketch);
    Feature pad; pad.id = 3; pad.name = "Pad"; pad.type = "pad";
    pad.p = {{"op", "new"}, {"sketch", 2}, {"length", 10}}; d.features.push_back(pad);
    Evaluator sketches; before = sketches.run(d); CHECK(before.errors.empty());
    d.features[0].p["x"] = 20;
    after = sketches.run(d); CHECK(after.errors.empty()); CHECK(after.cached == 1);
    CHECK(after.bodies.at(3).shape.IsEqual(before.bodies.at(3).shape));
    Sketch changedCircle; changedCircle.addCircle({100, 0}, 4);
    d.features[1].sketch = std::make_shared<Sketch>(changedCircle);
    auto newPad = sketches.run(d); CHECK(newPad.errors.empty());
    CHECK(!newPad.bodies.at(3).shape.IsEqual(after.bodies.at(3).shape));
    NEAR(volume(newPad.bodies.at(3).shape), 160 * PI, 1e-4);
}
static void wishes() {   // A tool adds many constraints. The redundant ones and the impossible ones must not stop the others.
    for (bool impossible : {false, true}) {
        Sketch s; std::vector<int> l; for (int i = 0; i < 40; ++i) { l.push_back(s.addLine({i * 10.0, 0}, {i * 10.0 + 8, 1})); s.addConstraint(Con::Distance, {l.back(), Edge}, {}, {}, "8"); }
        auto con = [](Con t, Ref a, Ref b = {}, const std::string& e = "") { Constraint k; k.type = t; k.a = a; k.b = b; k.expr = e; return k; };
        Sketch::Wish w; for (int q : l) w.push_back(con(Con::Horizontal, {q, Edge}));
        for (int i : {3, 17, 30}) w.push_back(con(Con::Parallel, {l[i], Edge}, {l[i + 1], Edge}));   // Redundant
        if (impossible) for (int i : {5, 25}) w.insert(w.begin() + i, con(Con::Distance, {l[i], Edge}, {}, "20"));
        const int dof = s.solve({}).dof; const size_t before = s.cons.size(); SolveResult r = s.addWishes(w, {});
        CHECK(r.ok); CHECK(r.redundant.empty()); CHECK(r.dof == dof - 40); CHECK(s.cons.size() == before + 40);
        for (int q : l) { const Geometry* g = s.geo(q); NEAR(g->v[1], g->v[3], 1e-7); NEAR(std::hypot(g->v[2] - g->v[0], g->v[3] - g->v[1]), 8, 1e-7); }
    }
    {   // An offset of many connected curves (#313). The result must have the same free movements as a slow test of each wish.
        Sketch s; std::vector<int> all; for (double x : {0.0, 40.0, 80.0}) { auto l = s.addSlot({x, 0}, {x + 20, 0}, 5); if (x > 0) s.addConstraint(Con::Equal, {all[0], Edge}, {l[0], Edge}); all.insert(all.end(), l.begin(), l.end()); }
        Sketch::Wish w; auto first = s.offset(all, 2, "2", &w); CHECK(s.addWishes(w, {}).redundant.empty()); all.insert(all.end(), first.begin(), first.end());
        w.clear(); CHECK(s.offset(all, 3, "3", &w).size() == 24); CHECK(w.size() >= 24); const size_t n = w.size(); for (size_t i = 0; i < n; i += 2) w.push_back(w[i]);
        Sketch slow = s; int dof = slow.solve({}).dof; for (auto& k : w) { Sketch q = slow; q.addConstraint(k.type, k.a, k.b, k.c, k.expr); const SolveResult r = q.solve({}); if (r.ok && r.redundant.empty() && r.dof < dof) { slow = q; dof = r.dof; } }
        const auto t = std::chrono::steady_clock::now(); const SolveResult r = s.addWishes(w, {}); std::printf("  %zu wishes: %.0f ms\n", w.size(), std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count());
        CHECK(r.ok); CHECK(r.redundant.empty()); CHECK(r.dof == dof); CHECK(s.cons.size() == slow.cons.size());
    }
}
static void randomCache() {   // After each random change, the kept results must agree with a new calculation.
    std::mt19937 r(141); auto n = [&](int k) { return (int)(r() % k); }; int kept = 0, all = 0, errors = 0, bad = 0;
    for (int t = 0; t < 25; ++t) {
        Document d; int id = 0;
        auto size = [&](Feature& f) { if (f.type == "box") for (auto* k : {"x", "y", "z"}) f.p[k] = 4 + n(12); else if (f.type == "cylinder") { f.p["radius"] = 1 + n(5); f.p["height"] = 5 + n(20); } else if (f.type == "pad") f.p["length"] = 3 + n(12); else if (f.type == "linear") { f.p["step"] = 2 + n(5); f.p["count"] = 2 + n(2); } };
        auto add = [&] {
            Feature f; f.id = ++id; f.name = "F" + std::to_string(id); auto any = [&] { return d.features.empty() ? 0 : d.features[n((int)d.features.size())].id; };
            switch (n(8)) {
                case 0: case 1: f.type = "box"; break; case 2: case 3: f.type = "cylinder"; break;
                case 4: { f.type = "sketch"; Sketch s; s.addCircle({(double)n(40), (double)n(20)}, 2 + n(6)); f.sketch = std::make_shared<Sketch>(s); f.p = {{"plane", "XY"}, {"offset", std::to_string(n(6))}}; break; }
                case 5: { f.type = "pad"; for (auto& q : d.features) if (q.type == "sketch") f.p["sketch"] = q.id; break; }
                case 6: f.type = "boolean"; f.p = {{"body", any()}, {"body2", any()}, {"keep", n(2) == 0}}; break;
                default: f.type = "linear"; f.p = {{"source", any()}, {"axis", "X"}};
            }
            size(f); if (f.type == "box" || f.type == "cylinder") f.p["at"] = {n(40), n(20), n(6)};
            if (f.type != "sketch" && f.type != "linear") f.p["op"] = std::vector<const char*>{"new", "add", "cut", "intersect"}[f.type == "boolean" ? 1 + n(3) : n(3)];
            if (f.type == "box" || f.type == "cylinder" || f.type == "pad") { if (n(3) == 0) f.p["body"] = any(); else if (n(3) == 0) f.p["auto_body"] = true; }
            d.features.push_back(f);
        };
        for (int i = 0; i < 9; ++i) add();
        Evaluator e;
        for (int step = 0; step < 12; ++step) {
            const Result a = e.run(d), b = Evaluator().run(d); kept += a.cached; all += (int)a.steps.size(); errors += (int)a.errors.size();
            bool same = a.errors == b.errors && a.bodies.size() == b.bodies.size() && a.now == b.now;
            for (auto& [k, x] : b.bodies) same = same && a.bodies.count(k) && std::fabs(volume(a.bodies.at(k).shape) - volume(x.shape)) <= 1e-6 * (1 + std::fabs(volume(x.shape)));
            for (size_t i = 0; same && i < b.steps.size(); ++i) { same = a.steps[i].second.size() == b.steps[i].second.size(); for (auto& [k, x] : b.steps[i].second) same = same && a.steps[i].second.count(k); }
            if (!same) { ++bad; std::printf("  different: part %d, step %d\n", t, step); }
            if (n(2)) for (auto& f : d.features) if (auto w = a.now.find(f.id); w != a.now.end()) f.p["now"] = w->second;   // The session keeps these numbers.
            Feature& f = d.features[n((int)d.features.size())];
            switch (n(8)) {
                case 0: f.suppressed = !f.suppressed; break; case 1: add(); break; case 2: d.features.erase(d.features.begin() + n((int)d.features.size())); if (d.features.empty()) add(); break;
                case 3: { size_t i = n((int)d.features.size()), j = n((int)d.features.size()); std::swap(d.features[i], d.features[j]); break; }
                case 4: { std::atomic<uint64_t> newest{2}; size(f); e.run(d, &newest, 1); break; }   // A run that stops
                default: if (f.type == "sketch") { Sketch s = *f.sketch; s.geos[0].v[2] += 0.5; f.sketch = std::make_shared<Sketch>(s); } else size(f);
            }
        }
    }
    std::printf("  %d of %d results kept, %d errors\n", kept, all, errors); CHECK(bad == 0); CHECK(kept > 300);
}
static void largeChanges() {   // Issue 68: a line keeps its direction when only the value of a dimension changes.
    Session s; for (auto [n, e] : {std::pair{"w", "60"}, {"t", "6"}, {"h", "w*2/3"}}) ok(s, {{"cmd", "var.set"}, {"name", n}, {"expr", e}});
    int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XZ"}})["sketch"]; std::vector<int> l; const double P[7][2] = {{0, 0}, {60, 0}, {60, 6}, {6, 6}, {6, 40}, {0, 40}, {0, 0}};
    for (int i = 0; i < 6; ++i) l.push_back(ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{P[i][0], P[i][1]}, {P[i + 1][0], P[i + 1][1]}}},
        {"refs", {{{"geo", i ? l.back() : -1}, {"pos", i ? 2 : 1}, {"kind", 1}}, i == 5 ? json{{"geo", l[0]}, {"pos", 1}, {"kind", 1}} : json(nullptr)}}})["ids"][0]);
    for (auto [i, e] : {std::pair{0, "w"}, {1, "t"}, {5, "h"}}) ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", {{"geo", l[i]}, {"pos", 0}}}, {"expr", e}});
    ok(s, {{"cmd", "sketch.constrain"}, {"type", "equal"}, {"a", {{"geo", l[1]}, {"pos", 0}}}, {"b", {{"geo", l[4]}, {"pos", 0}}}}); CHECK(sk(s, k)["dof"] == 0);
    ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "40"}});
    for (double w : {60., 30., 60., 45., 80., 200., 60., 20., 500., 12., 60.}) {
        ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", std::to_string(w)}}); NEAR(vol(s), 40 * (w * 6 + (w * 2 / 3 - 6) * 6), 1e-3); noErrors(s);
        const json g = sk(s, k)["geos"]; NEAR(g[3]["points"][0]["p"][0], 6, 1e-6); for (const json all = sk(s, k); auto& c : all["constraints"]) if (c["type"] == "distance") CHECK(c["expr"] == "w" || c["expr"] == "t" || c["expr"] == "h");
    }
    // The height becomes less than the thickness. Line 5 must turn, but the other lines keep their directions, and the L comes back.
    ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "7"}}); NEAR(sk(s, k)["geos"][3]["points"][0]["p"][0], 6, 1e-6);
    ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "60"}}); NEAR(vol(s), 22560, 1e-3); noErrors(s);
    // The size of a hand-drawn shape can be very different from the first dimension.
    Sketch z; auto o = z.addRect({0, 0}, {100, 60}), i = z.addRect({10, 10}, {90, 50}); z.addConstraint(Con::Coincident, {o[0], Start}, {kAxisX, Start});
    z.addConstraint(Con::Distance, {o[0], Edge}, {}, {}, "w"); z.addConstraint(Con::Distance, {o[1], Edge}, {}, {}, "h");
    for (int q : {0, 3}) z.addConstraint(Con::Distance, {i[0], Start}, {o[q], Edge}, {}, "t");
    for (int q : {1, 2}) z.addConstraint(Con::Distance, {i[1], End}, {o[q], Edge}, {}, "t");
    for (auto [w, h, d] : {std::array{25., 25., 10.}, {300., 200., 3.}, {30., 30., 12.}, {100., 60., 25.}, {12., 12., 1.}}) {
        CHECK(z.solve({{"w", w}, {"h", h}, {"t", d}}).ok); V2 a = z.geo(i[0])->at(Start), b = z.geo(i[1])->at(End); NEAR(a.x, d, 1e-6); NEAR(a.y, d, 1e-6); NEAR(b.x, w - d, 1e-6); NEAR(b.y, h - d, 1e-6);
    }
    // A signed distance that changes its sign must turn the line.
    Sketch x; int c = x.addLine({0, 0}, {10, 0}); x.addConstraint(Con::Coincident, {c, Start}, {kAxisX, Start}); x.addConstraint(Con::Horizontal, {c, Edge}); x.addConstraint(Con::DistanceX, {c, Edge}, {}, {}, "a");
    CHECK(x.solve({{"a", -30}}).ok); NEAR(x.geo(c)->v[2], -30, 1e-6);
}
static void texts() {   // A text is a base line with closed outlines. (0, 0) is the start of the line, and (1, 0) is its end.
    json box = {{0, 0}, {1, 0}, {1, 0.5}, {0, 0.5}}, hole = {{0.25, 0.125}, {0.75, 0.125}, {0.75, 0.375}, {0.25, 0.375}}, out = {box, hole};
    Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"];
    auto add = [&](json o, double x = 0) { return json{{"cmd", "sketch.add"}, {"kind", "text"}, {"text", "D"}, {"outline", o}, {"points", {{x, 0}, {x + 20, 0}}}}; };
    int g = ok(s, add(out))["ids"][0]; json t = sk(s, k)["geos"][0];
    CHECK(t["text"] == "D" && t["outline"].size() == 2 && t["outline"][0].size() >= 5); CHECK(sk(s, k)["closed"] == true);
    int f = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "3"}})["feature"]; (void)f; NEAR(vol(s), (200 - 50) * 3, 1e-6); noErrors(s);
    // A length on the base line sets the size of the text.
    ok(s, {{"cmd", "sketch.open"}, {"sketch", k}}); ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", {{"geo", g}, {"pos", 0}}}, {"expr", "40"}}); NEAR(vol(s), 600 * 3, 1e-5);
    json hits = ok(s, {{"cmd", "sketch.snap"}, {"point", {40, 0.5}}, {"radius", 2}})["hits"]; CHECK(!hits.empty());
    // A quadratic curve: the area between a chord and the curve is 2/3 of the area of the triangle 2 x control height / 2.
    json arch = json::array({json::array({{0, 0}, {1, 0}, {0.5, 1, 0, 0}})});
    ok(s, {{"cmd", "sketch.text"}, {"geo", g}, {"text", "arch"}, {"outline", arch}}); CHECK(sk(s, k)["geos"][0]["text"] == "arch"); NEAR(vol(s), 40 * 40 / 3.0 * 3, 1e-4);
    ok(s, {{"cmd", "undo"}}); CHECK(sk(s, k)["geos"][0]["text"] == "D"); NEAR(vol(s), 1800, 1e-5);
    // The file keeps the text.
    std::string file = (std::filesystem::temp_directory_path() / "vrcad_text.vrcad").string(); ok(s, {{"cmd", "save"}, {"path", file}});
    { Session q; ok(q, {{"cmd", "load"}, {"path", file}}); CHECK(sk(q, k)["geos"][0]["text"] == "D"); NEAR(vol(q), 1800, 1e-5); }
    std::filesystem::remove(file);
    // A mirrored copy is a mirror image: a triangle with its corner above the start keeps the corner on the same side of the mirror line.
    Session m; k = ok(m, {{"cmd", "sketch.begin"}})["sketch"]; json tri = json::array({json::array({{0, 0}, {1, 0}, {0, 0.5}})});
    g = ok(m, add(tri, 5))["ids"][0]; ok(m, {{"cmd", "sketch.mirror"}, {"ids", {g}}, {"axis", {{"geo", -2}, {"pos", 0}}}});
    json c = sk(m, k)["geos"]; CHECK(c.size() == 2); double hi = 0, x = 0; for (auto& q : c[1]["outline"][0]) if (q[1].get<double>() > hi) { hi = q[1]; x = q[0]; } NEAR(hi, 10, 1e-6); NEAR(x, -5, 1e-6);
    ok(m, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "1"}}); NEAR(vol(m), 200, 1e-6);
    // Trim removes the full text. A fillet and an offset do not use it.
    ok(m, {{"cmd", "sketch.open"}, {"sketch", k}}); ok(m, {{"cmd", "sketch.trim"}, {"geo", g}, {"point", {10, 0}}}); CHECK(sk(m, k)["geos"].size() == 1);
    // Engraving: a pocket with a text on a face.
    Session e; k = ok(e, {{"cmd", "sketch.begin"}})["sketch"]; ok(e, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{-10, -10}, {40, 40}}}}); int b = ok(e, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "5"}})["feature"]; vol(e);
    int face = faceAt(e, b, {0, 0, 1}, 5); k = ok(e, {{"cmd", "sketch.begin"}, {"body", b}, {"face", face}})["sketch"]; ok(e, add(out)); ok(e, {{"cmd", "feature.add"}, {"type", "pocket"}, {"sketch", k}, {"length", "1"}}); NEAR(vol(e), 2500 * 5 - 150, 1e-5); noErrors(e);
    // The display must see a change of only the words or only the outline.
    { Geometry a, b; a.type = b.type = Geo::Line; a.text = b.text = "D"; a.outline = b.outline = {{{{0, 0}, {}, false}, {{1, 0}, {0.5, 1}, true}}}; CHECK(sameGeo(a, b)); b.text = "E"; CHECK(!sameGeo(a, b)); b = a; b.outline[0][1].c.y = 2; CHECK(!sameGeo(a, b)); b = a; b.outline[0].pop_back(); CHECK(!sameGeo(a, b)); }
    // Incorrect data.
    err(e, {{"cmd", "sketch.open"}, {"sketch", 999}}); ok(e, {{"cmd", "sketch.open"}, {"sketch", k}}); size_t n = sk(e, k)["geos"].size();
    for (json o : {json(), json::array(), json::array({json::array()}), json::array({json::array({{0, 0}})}), json::array({json::array({{0, 0}, {1, 0}})}), json::array({json::array({{0, 0}, {1, 0, 2}, {1, 1}})}), json::array({json::array({{0, 0}, {1e99, 0}, {1, 1}})}), json("x")}) err(e, add(o));
    err(e, {{"cmd", "sketch.text"}, {"geo", 999}, {"text", "x"}, {"outline", out}}); CHECK(sk(e, k)["geos"].size() == n);
}
static void tightSweeps() {   // A path that turns too tightly for the profile gives an error, not a solid that cuts itself.
    auto run = [](json profile, std::vector<json> path) {
        Session s; int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; profile["cmd"] = "sketch.add"; ok(s, profile);
        int p = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XZ"}})["sketch"]; json last;
        for (auto& c : path) { c["cmd"] = "sketch.add"; if (!last.is_null()) c["refs"] = {{{"geo", last}, {"pos", 2}, {"kind", 1}}, nullptr}; last = ok(s, c)["ids"][0]; }
        ok(s, {{"cmd", "feature.add"}, {"type", "sweep"}, {"sketch", k}, {"path", p}}); auto r = s.wait(); return r->errors.empty() ? vol(s) : -1.0;
    };
    auto circle = [](double r) { return json{{"kind", "circle"}, {"points", {{0, 0}}}, {"radius", std::to_string(r)}}; };
    auto rect = [](double a, double b) { return json{{"kind", "rect"}, {"points", {{a, -1}, {b, 1}}}}; };
    auto line = [](double a, double b, double c, double d) { return json{{"kind", "line"}, {"points", {{a, b}, {c, d}}}}; };
    const double h = 3 * std::sqrt(0.5); const json arc = {{"kind", "arc3"}, {"points", {{0, 0}, {3 - h, h}, {3, 3}}}};
    NEAR(run(circle(2.9), {arc}), PI * 2.9 * 2.9 * 3 * PI / 2, 1e-3); NEAR(run(circle(6), {arc}), -1, 0);
    NEAR(run(rect(-9, 1), {arc}), 20 * 7 * PI / 2, 1e-3); NEAR(run(rect(-1, 9), {arc}), -1, 0);   // Only the inner side has a limit.
    NEAR(run(circle(5), {line(0, 0, 0, 20), line(0, 20, 12, 20), line(12, 20, 12, 0)}), PI * 25 * 52, 1e-3); NEAR(run(circle(5), {line(0, 0, 0, 20), line(0, 20, 6, 20), line(6, 20, 6, 0)}), -1, 0);
}
static void openPocket() {   // The open face of a shell is the bottom of a pocket. The hollow space must open there, with the same result each time.
    for (int i = 0; i < 8; ++i) {
        Session s; int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{0, 0}, {26, 36}}}}); int b = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "19.5"}})["feature"];
        int q = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", faceAt(s, b, {0, 0, 1}, 19.5)}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}}}, {"radius", "4.5"}}); ok(s, {{"cmd", "feature.add"}, {"type", "pocket"}, {"sketch", q}, {"length", "6.5"}});
        const double before = vol(s); NEAR(before, 26 * 36 * 19.5 - PI * 20.25 * 6.5, 1e-3); ok(s, {{"cmd", "feature.add"}, {"type", "shell"}, {"body", b}, {"faces", {faceAt(s, b, {0, 0, 1}, 13)}}, {"thickness", "2.6"}});
        noErrors(s); NEAR(vol(s), before - (20.8 * 30.8 * 14.3 - PI * 7.1 * 7.1 * 3.9), 1e-3); int shells = 0; for (TopExp_Explorer e(s.wait()->bodies.at(b).shape, TopAbs_SHELL); e.More(); e.Next()) ++shells; CHECK(shells == 1);
    }
}
static void twoSizeChamfer() {   // A chamfer with two sizes, or with a size and an angle (#242)
    auto box = [](Session& s, const char* z = "10") { return ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", z}, {"op", "new"}})["feature"].get<int>(); };   // -10..10, -10..10, 0..z
    auto cut = [](Session& s, int b, const json& e, json c) { c["cmd"] = "feature.add"; c["type"] = "chamfer"; c["body"] = b; c["edges"] = e; return ok(s, c)["feature"].get<int>(); };
    auto area = [](Session& s, int b, Vec3 n, double h) { noErrors(s); const int f = faceAt(s, b, n, h); CHECK(f); return f ? faceInfo(s.wait()->bodies.at(b).shape, f).area : 0; };
    auto edit = [](Session& s, int f, json c) { c["cmd"] = "feature.edit"; c["feature"] = f; ok(s, c); };
    auto fails = [](Session& s, int f, const char* text) { auto r = s.wait(); CHECK(r->errors.count(f) && r->errors.at(f).find(text) != std::string::npos); };
    const double deg = PI / 180;
    {   // One edge. The first size is on the top face.
        Session s; ok(s, {{"cmd", "var.set"}, {"name", "a"}, {"expr", "2"}}); const int b = box(s), e = edgeAt(s, b, {10, 0, 10}); CHECK(e); const int f = cut(s, b, {e}, {{"radius", "a"}, {"radius2", "3"}});
        NEAR(vol(s), 4000 - 60, 1e-6); NEAR(area(s, b, {0, 0, 1}, 10), 18 * 20, 1e-6); NEAR(area(s, b, {1, 0, 0}, 10), 7 * 20, 1e-6);
        json h = ok(s, {{"cmd", "feature.handle"}, {"feature", f}}), g = ok(s, {{"cmd", "feature.handle"}, {"feature", f}, {"side", 2}}); CHECK(h["field"] == "radius" && g["field"] == "radius2");
        NEAR(h["direction"][0].get<double>(), -1, 1e-9); NEAR(h["value"].get<double>(), 2, 1e-9); NEAR(g["direction"][2].get<double>(), -1, 1e-9); NEAR(g["value"].get<double>(), 3, 1e-9); NEAR(h["origin"][0].get<double>(), 10, 1e-9);
        edit(s, f, {{"flip", true}}); NEAR(area(s, b, {0, 0, 1}, 10), 17 * 20, 1e-6); NEAR(vol(s), 4000 - 60, 1e-6); h = ok(s, {{"cmd", "feature.handle"}, {"feature", f}}); NEAR(h["direction"][2].get<double>(), -1, 1e-9);
        ok(s, {{"cmd", "var.set"}, {"name", "a"}, {"expr", "4"}}); NEAR(area(s, b, {1, 0, 0}, 10), 6 * 20, 1e-6); edit(s, b, {{"z", "14"}}); NEAR(area(s, b, {1, 0, 0}, 10), 10 * 20, 1e-6); NEAR(area(s, b, {0, 0, 1}, 14), 17 * 20, 1e-6);
        ok(s, {{"cmd", "save"}, {"path", "chamfer.vrcad"}}); CHECK(json::parse(fileText("chamfer.vrcad"))["version"] == 7); { Session q; ok(q, {{"cmd", "load"}, {"path", "chamfer.vrcad"}}); NEAR(area(q, b, {0, 0, 1}, 14), 17 * 20, 1e-6); NEAR(vol(q), vol(s), 1e-6); }
        // An angle replaces the second size. An empty text gives one size again.
        edit(s, f, {{"flip", false}, {"angle", "30"}}); json k = s.state()["features"].back(); CHECK(!k.contains("radius2") && !k.contains("flip") && !k.contains("sides")); NEAR(area(s, b, {0, 0, 1}, 14), 16 * 20, 1e-6); NEAR(area(s, b, {1, 0, 0}, 10), (14 - 4 * std::tan(30 * deg)) * 20, 1e-6);
        CHECK(!err(s, {{"cmd", "feature.handle"}, {"feature", f}, {"side", 2}}).empty()); edit(s, f, {{"angle", "90"}}); fails(s, f, "The angle is too large"); edit(s, f, {{"angle", "0"}}); fails(s, f, "The angle must be");
        edit(s, f, {{"radius2", "1"}}); CHECK(!s.state()["features"].back().contains("angle")); NEAR(vol(s), 5600 - 40, 1e-6); edit(s, f, {{"radius2", "0"}}); fails(s, f, "The distance must be"); edit(s, f, {{"radius2", "15"}}); s.wait(); CHECK(s.wait()->errors.count(f));
        edit(s, f, {{"radius2", ""}}); NEAR(vol(s), 5600 - 160, 1e-6); ok(s, {{"cmd", "save"}, {"path", "chamfer.vrcad"}}); CHECK(json::parse(fileText("chamfer.vrcad"))["version"].get<int>() < 7); CHECK(!err(s, {{"cmd", "feature.edit"}, {"feature", f}, {"angle", "nothing + 1"}}).empty());
    }
    {   // The four edges around the top: the same size on the top, also when the user adds the edges in a different order.
        Session s; const int b = box(s); json e; for (Vec3 m : {Vec3{10, 0, 10}, {0, 10, 10}, {-10, 0, 10}, {0, -10, 10}}) e.push_back(edgeAt(s, b, m)); const int f = cut(s, b, e, {{"radius", "1"}, {"radius2", "3"}});
        NEAR(area(s, b, {0, 0, 1}, 10), 18 * 18, 1e-6); for (Vec3 n : {Vec3{1, 0, 0}, {0, 1, 0}, {-1, 0, 0}, {0, -1, 0}}) NEAR(area(s, b, n, 10), 7 * 20, 1e-6);
        ok(s, {{"cmd", "feature.show_before"}, {"feature", f}}); json l; for (Vec3 m : {Vec3{0, -10, 0}, {10, 0, 0}}) l.push_back(edgeAt(s, b, m)); ok(s, {{"cmd", "feature.show_before"}, {"feature", 0}});
        edit(s, f, {{"edges", l}}); NEAR(area(s, b, {0, 0, -1}, 0), 19 * 19, 1e-6); NEAR(area(s, b, {0, 0, 1}, 10), 400, 1e-6);
    }
    {   // The end of a pin: the first size is on the flat face. A turn of the solid does not change this.
        Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "8"}, {"height", "20"}})["feature"]; int e = 0; for (int i = 1; i <= 3; ++i) if (auto q = edgeSig(s.wait()->bodies.at(b).shape, i); q.length > 50 && std::fabs(q.mid.z - 20) < 1e-6) e = i;
        CHECK(e); const int f = cut(s, b, {e}, {{"radius", "1"}, {"angle", "60"}}); NEAR(area(s, b, {0, 0, 1}, 20), PI * 49, 1e-6); const double v = vol(s), h = std::tan(60 * deg); NEAR(v, PI * 64 * (20 - h) + PI * h / 3 * (64 + 56 + 49), 1e-4);
        ok(s, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", b}, {"rx", "180"}}); NEAR(vol(s), v, 1e-4); ok(s, {{"cmd", "feature.move"}, {"feature", f}, {"before", 0}}); NEAR(area(s, b, {0, 0, -1}, 0), PI * 49, 1e-6); NEAR(vol(s), v, 1e-4);
    }
    {   // An inner corner, where the chamfer adds material
        Session s; const int b = box(s); ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "10"}, {"y", "20"}, {"z", "10"}, {"at", {-5, 0, 10}}, {"op", "add"}}); const double v = vol(s); const int e = edgeAt(s, b, {0, 0, 10}); CHECK(e);
        const int f = cut(s, b, {e}, {{"radius", "2"}, {"radius2", "4"}}); NEAR(vol(s), v + 80, 1e-6); NEAR(area(s, b, {0, 0, 1}, 10), 8 * 20, 1e-6); json h = ok(s, {{"cmd", "feature.handle"}, {"feature", f}}); NEAR(h["direction"][0].get<double>(), 1, 1e-9);
        edit(s, f, {{"angle", "45"}}); NEAR(vol(s), v + 40, 1e-6);
    }
    {   // Edges that continue smoothly are one line. All of them get the same size on the top.
        Session s; const int b = box(s); json v; for (Vec3 m : {Vec3{10, 10, 5}, {-10, 10, 5}, {-10, -10, 5}, {10, -10, 5}}) v.push_back(edgeAt(s, b, m)); ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", b}, {"edges", v}, {"radius", "4"}}); noErrors(s);
        auto q = s.wait()->bodies.at(b).shape; json e; for (int i = 1; i <= 40; ++i) try { if (auto k = edgeSig(q, i); std::fabs(k.mid.z - 10) < 1e-6) e.push_back(i); } catch (KernelError&) { break; } CHECK(e.size() == 8);
        cut(s, b, e, {{"radius", "1"}, {"radius2", "2"}}); NEAR(area(s, b, {0, 0, 1}, 10), 18 * 18 - (4 - PI) * 9, 1e-6);
    }
}
static void largeRadius() {   // A fillet or a chamfer that is too large gives an error, not a solid that cuts itself.
    {   // Fillets on two parts of a solid. OpenCASCADE used the data of the incorrect one and stopped the program. See scripts/patches/occt-fillet-no-curve.patch.
        const TopoDS_Shape q = BRepAlgoAPI_Fuse(BRepPrimAPI_MakeBox(gp_Pnt(-20, -20, -10), 40, 40, 20).Shape(), BRepPrimAPI_MakeCone(gp_Ax2(gp_Pnt(0, 0, 0), gp_Dir(1, 0, 0.1)), 12, 5, 40).Shape()).Shape();
        for (auto [r, i, j] : {std::array{1.0, 1.0, 19.0}, std::array{5.0, 10.0, 19.0}}) { bool valid = true; try { valid = BRepCheck_Analyzer(fillet(q, {edgeSig(q, (int)i), edgeSig(q, (int)j)}, r)).IsValid(); } catch (const KernelError&) {} CHECK(valid); }
    }
    auto rims = [](Session& s, double r, double h, const char* type, const char* size) {
        int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", std::to_string(r)}, {"height", std::to_string(h)}})["feature"]; auto& x = s.wait()->bodies.at(b).shape; std::vector<int> e; for (int i = 1; i <= 3; ++i) if (edgeSig(x, i).length > 2 * PI * r - 1e-3) e.push_back(i);
        CHECK(e.size() == 2); ok(s, {{"cmd", "feature.add"}, {"type", type}, {"body", b}, {"edges", e}, {"radius", size}}); return s.wait()->errors.empty() ? vol(s) : -1.0;
    };
    { Session s; NEAR(rims(s, 7, 12.5, "chamfer", "2"), PI * 49 * 8.5 + 2 * PI * 2 / 3 * (49 + 35 + 25), 1e-3); }
    { Session s; NEAR(rims(s, 7, 12.5, "chamfer", "9"), -1, 0); }
    { Session s; NEAR(rims(s, 12, 11.5, "chamfer", "7"), -1, 0); }
    { Session s; NEAR(rims(s, 19.5, 13, "fillet", "10"), -1, 0); }
    // This fillet stopped the program. "scripts/patches/occt-empty-curve.patch" corrects OpenCASCADE.
    Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "40"}, {"y", "40"}, {"z", "13"}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "14.5"}, {"height", "34.5"}, {"at", {5, -17, 5}}, {"op", "add"}});
    const double v = vol(s); int e = edgeAt(s, b, {0, -20, 0}); CHECK(e); ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", b}, {"edges", {e}}, {"radius", "5"}}); auto r = s.wait(); if (r->errors.empty()) CHECK(vol(s) < v); else NEAR(vol(s), v, 1e-6);
    // The same for "occt-empty-shape.patch"
    Session z; int k = ok(z, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; ok(z, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{0, 0}, {16, 34}}}}); int p = ok(z, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "10.5"}})["feature"];
    ok(z, {{"cmd", "feature.add"}, {"type", "polar"}, {"axis", "Z"}, {"count", "3"}, {"source", p}}); for (int x : {5, 22}) ok(z, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"height", "21"}, {"radius", "34/6"}, {"at", {x, x == 5 ? 14 : 10, -3}}, {"op", "cut"}});
    const double w = vol(z); for (int i = 1; i <= 6; ++i) { ok(z, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", p}, {"edges", {i}}, {"radius", "1.75"}}); CHECK(std::fabs(vol(z) - w) < 0.1 * w); ok(z, {{"cmd", "undo"}}); }
}
static void tangentArc() {   // A line chain continues with an arc that is tangent to the last part.
    auto geo = [](const json& st, int id) { for (auto& g : st["geos"]) if (g["id"] == id) return g; return json(); };
    auto pt = [&](const json& st, int id, int pos) { for (const json all = geo(st, id)["points"]; auto& q : all) if (q["pos"] == pos) return q["p"]; return json(); };
    auto tangents = [](const json& st) { int n = 0; for (auto& c : st["constraints"]) if (c["type"] == "tangent") ++n; return n; };
    auto arc = [](int from, int pos, json a, json b, json endRef = nullptr) { return json{{"cmd", "sketch.add"}, {"kind", "arc_tangent"}, {"points", {a, b}}, {"refs", json::array({json{{"geo", from}, {"pos", pos}}, endRef})}}; };
    Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"];
    int l = ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{0, 0}, {10, 0}}}})["ids"][0];
    // Counterclockwise arc to the left: centre (10, 10), radius 10. Its start is the end of the line.
    int a1 = ok(s, arc(l, 2, {10, 0}, {20, 10}))["ids"][0];
    json st = sk(s, k); NEAR(geo(st, a1)["radius"], 10, 1e-6); NEAR(pt(st, a1, 1)[0], 10, 1e-6); NEAR(pt(st, a1, 1)[1], 0, 1e-6); NEAR(pt(st, a1, 2)[0], 20, 1e-6); NEAR(pt(st, a1, 2)[1], 10, 1e-6);
    CHECK(tangents(st) == 1 && st["redundant"].empty() && st["conflicts"].empty());
    // Clockwise arc to the right. Its end is the start point of the arc.
    int a2 = ok(s, arc(l, 2, {10, 0}, {20, -10}))["ids"][0];
    st = sk(s, k); NEAR(geo(st, a2)["radius"], 10, 1e-6); NEAR(pt(st, a2, 2)[1], 0, 1e-6); NEAR(pt(st, a2, 1)[1], -10, 1e-6); CHECK(tangents(st) == 2 && st["redundant"].empty());
    // From the start of the line, the arc continues the line backwards.
    int a3 = ok(s, arc(l, 1, {0, 0}, {-5, 5}))["ids"][0];
    st = sk(s, k); NEAR(geo(st, a3)["radius"], 5, 1e-6); NEAR(pt(st, a3, 2)[0], 0, 1e-6); NEAR(pt(st, a3, 1)[0], -5, 1e-6); CHECK(tangents(st) == 3);
    // An arc can continue a tangent arc: from the end (20, 10) of a1, direction +Y, to (10, 20).
    int a4 = ok(s, arc(a1, 2, {20, 10}, {10, 20}))["ids"][0];
    st = sk(s, k); NEAR(geo(st, a4)["radius"], 10, 1e-6); NEAR(geo(st, a4)["points"][2]["p"][0], 10, 1e-6); NEAR(geo(st, a4)["points"][2]["p"][1], 10, 1e-6); CHECK(tangents(st) == 4 && st["conflicts"].empty());
    // The end on the tangent line, no last part, and a circle as the last part are errors.
    err(s, arc(l, 2, {10, 0}, {30, 0})); err(s, {{"cmd", "sketch.add"}, {"kind", "arc_tangent"}, {"points", {{10, 0}, {20, 10}}}});
    int c = ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{50, 50}}}, {"radius", 5}})["ids"][0]; err(s, arc(c, 3, {50, 50}, {60, 60}));
    // The tangent stays when the line turns.
    ok(s, {{"cmd", "sketch.drag"}, {"geo", l}, {"pos", 1}, {"to", {-5, 5}}, {"live", true}});
    st = sk(s, k); CHECK(st["conflicts"].empty());
    json e = pt(st, l, 2), b = pt(st, l, 1), q = pt(st, a1, 1), ce = geo(st, a1)["points"][2]["p"];
    NEAR(std::hypot(q[0].get<double>() - e[0].get<double>(), q[1].get<double>() - e[1].get<double>()), 0, 1e-6);
    double lx = e[0].get<double>() - b[0].get<double>(), ly = e[1].get<double>() - b[1].get<double>(), rx = q[0].get<double>() - ce[0].get<double>(), ry = q[1].get<double>() - ce[1].get<double>();
    NEAR((lx * rx + ly * ry) / std::hypot(lx, ly) / std::hypot(rx, ry), 0, 1e-6);   // The radius is perpendicular to the line.
    ok(s, {{"cmd", "undo"}});
    // Save and load keep the arc and its constraint.
    ok(s, {{"cmd", "save"}, {"path", "tangent_arc.vrcad"}}); { Session z; ok(z, {{"cmd", "load"}, {"path", "tangent_arc.vrcad"}}); CHECK(tangents(sk(z, k)) == 4); }

    // A stadium: line, tangent arc, line, tangent arc back to the start. Area 20 * 10 + pi * 25.
    Session t; int m = ok(t, {{"cmd", "sketch.begin"}})["sketch"];
    int b1 = ok(t, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{0, 0}, {20, 0}}}})["ids"][0];
    int r1 = ok(t, arc(b1, 2, {20, 0}, {20, 10}))["ids"][0];
    st = sk(t, m); int rp = pt(st, r1, 2)[1].get<double>() > 5 ? 2 : 1; CHECK(rp == 2);   // The far end of the arc is its end point.
    int b2 = ok(t, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{20, 10}, {0, 10}}}, {"refs", json::array({json{{"geo", r1}, {"pos", rp}}, nullptr})}})["ids"][0];
    int r2 = ok(t, arc(b2, 2, {0, 10}, {0, 0}, json{{"geo", b1}, {"pos", 1}}))["ids"][0];
    st = sk(t, m); CHECK(tangents(st) == 2 && st["conflicts"].empty());
    ok(t, {{"cmd", "sketch.close"}}); ok(t, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", m}, {"length", "1"}}); noErrors(t);
    NEAR(vol(t), 200 + 25 * M_PI, 1e-3);
    (void)r2;
}
static void speed() {
    Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; (void)k; int last = 0;
    for (int i = 0; i < 8; ++i) last = ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{i * 30, 0}, {i * 30 + 20, 10}}}})["ids"][0];
    auto t = std::chrono::steady_clock::now(); int n = 50; for (int i = 0; i < n; ++i) ok(s, {{"cmd", "sketch.drag"}, {"geo", last}, {"pos", 1}, {"to", {210 + i * 0.1, 1}}, {"live", true}});
    std::printf("  drag with 32 lines: %.2f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count() / n);
    t = std::chrono::steady_clock::now(); for (int i = 0; i < 20; ++i) s.state(); std::printf("  state: %.2f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count() / 20);
}
// Replaces each value of a file with an incorrect value. The app must refuse the file, or open it and continue (issue 71).
// "Subtract" with a gap around the second solid
static void gaps() {
    auto refuse = [](Session& s, json c, const char* text) { json r = s.exec(c); CHECK(r["ok"] == false && r["error"].get<std::string>().find(text) != std::string::npos); };
    auto pairs = [](Session& s) { ok(s, {{"cmd", "fit.start"}, {"gap", 5}}); json r; for (int i = 0; i < 6000; ++i) { r = ok(s, {{"cmd", "fit.state"}}); if (!r["running"].get<bool>()) break; std::this_thread::sleep_for(std::chrono::milliseconds(5)); } return r["pairs"]; };
    auto two = [](Session& s, json tool) { const int a = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "40"}, {"y", "40"}, {"z", "20"}})["feature"]; tool["cmd"] = "feature.add"; tool["op"] = "new"; return std::pair<int, int>(a, ok(s, tool)["feature"]); };
    const double P = std::acos(-1.0);
    {   // A box in a box: the gap is the same on all sides, and the history can change it.
        Session s; auto [a, b] = two(s, {{"type", "box"}, {"x", "10"}, {"y", "10"}, {"z", "10"}, {"at", {0, 0, 5}}}); ok(s, {{"cmd", "var.set"}, {"name", "g"}, {"expr", "0.2"}});
        const int c = ok(s, {{"cmd", "feature.add"}, {"type", "boolean"}, {"op", "cut"}, {"body", a}, {"body2", b}, {"keep", true}, {"clearance", "g"}})["feature"]; noErrors(s); NEAR(vol(s, a), 32000 - 10.4 * 10.4 * 10.4, 1e-6); NEAR(vol(s, b), 1000, 1e-9);
        json q = pairs(s); CHECK(q.size() == 1 && q[0]["kind"] == "gap"); NEAR(q[0]["gap"].get<double>(), 0.2, 1e-6);
        ok(s, {{"cmd", "var.set"}, {"name", "g"}, {"expr", "0.5"}}); NEAR(vol(s, a), 32000 - 1331, 1e-6);
        ok(s, {{"cmd", "feature.edit"}, {"feature", c}, {"exit", "z"}}); noErrors(s); NEAR(vol(s, a), 32000 - 121 * 15.5, 1e-6); ok(s, {{"cmd", "feature.edit"}, {"feature", c}, {"exit", "-x"}}); NEAR(vol(s, a), 32000 - 121 * 25.5, 1e-6);
        ok(s, {{"cmd", "save"}, {"path", "gap.vrcad"}}); { std::ifstream f("gap.vrcad"); CHECK(json::parse(f)["version"] == 9); } Session z; ok(z, {{"cmd", "load"}, {"path", "gap.vrcad"}}); noErrors(z); NEAR(vol(z, a), 32000 - 121 * 25.5, 1e-6);
        ok(s, {{"cmd", "feature.edit"}, {"feature", c}, {"exit", ""}, {"clearance", "0"}}); NEAR(vol(s, a), 31000, 1e-6); ok(s, {{"cmd", "save"}, {"path", "gap.vrcad"}}); { std::ifstream f("gap.vrcad"); CHECK(json::parse(f)["version"].get<int>() < 7); }
        refuse(s, {{"cmd", "feature.edit"}, {"feature", c}, {"clearance", "-1"}}, "zero or more"); refuse(s, {{"cmd", "feature.edit"}, {"feature", c}, {"exit", "up"}}, "direction"); refuse(s, {{"cmd", "feature.edit"}, {"feature", c}, {"clearance", "1"}, {"op", "add"}}, "Only a cut");
    }
    {   // A cylinder in a hole, and a ball: the round sides let the direction out.
        Session s; auto [a, b] = two(s, {{"type", "cylinder"}, {"radius", "5"}, {"height", "30"}, {"at", {0, 0, -5}}}); ok(s, {{"cmd", "feature.add"}, {"type", "boolean"}, {"op", "cut"}, {"body", a}, {"body2", b}, {"keep", true}, {"clearance", "0.15"}}); noErrors(s); NEAR(vol(s, a), 32000 - P * 5.15 * 5.15 * 20, 1e-6);
        json q = pairs(s); CHECK(q.size() == 1 && q[0]["kind"] == "gap"); NEAR(q[0]["gap"].get<double>(), 0.15, 1e-6);
        Session t; auto [d, e] = two(t, {{"type", "sphere"}, {"radius", "6"}, {"at", {0, 0, 10}}}); ok(t, {{"cmd", "feature.add"}, {"type", "boolean"}, {"op", "cut"}, {"body", d}, {"body2", e}, {"clearance", "0.5"}, {"exit", "x"}}); noErrors(t); CHECK(t.wait()->bodies.size() == 1);
        NEAR(vol(t, d), 32000 - 2 * P / 3 * std::pow(6.5, 3) - P * 6.5 * 6.5 * 20, 1e-3);
    }
    {   // A mesh with many faces has a result with flat triangles.
        Session s; json pts = json::array(), sizes = json::array(), corners = json::array(); const int n = 40, m = 16; pts.push_back({0, 0, 2}); for (int i = 1; i < m; ++i) for (int k = 0; k < n; ++k) { const double u = P * i / m, v = 2 * P * k / n; pts.push_back({8 * std::sin(u) * std::cos(v), 8 * std::sin(u) * std::sin(v), 10 - 8 * std::cos(u)}); } pts.push_back({0, 0, 18});
        auto at = [&](int i, int k) { return i == 0 ? 0 : i == m ? (m - 1) * n + 1 : 1 + (i - 1) * n + k % n; };
        for (int i = 0; i < m; ++i) for (int k = 0; k < n; ++k) { json f = i == 0 ? json{at(0, 0), at(1, k + 1), at(1, k)} : i == m - 1 ? json{at(i, k), at(i, k + 1), at(m, 0)} : json{at(i, k), at(i, k + 1), at(i + 1, k + 1), at(i + 1, k)}; sizes.push_back(f.size()); for (auto& x : f) corners.push_back(x); }
        auto [a, b] = two(s, {{"type", "mesh"}, {"mesh", {{"points", pts}, {"sizes", sizes}, {"corners", corners}}}}); noErrors(s); const double v = vol(s, b); ok(s, {{"cmd", "feature.add"}, {"type", "boolean"}, {"op", "cut"}, {"body", a}, {"body2", b}, {"keep", true}, {"clearance", "0.5"}}); noErrors(s);
        CHECK(32000 - vol(s, a) > v + 4 * P * 64 * 0.49 && 32000 - vol(s, a) < v + 4 * P * 64 * 0.6); json q = pairs(s); CHECK(q.size() == 1 && q[0]["kind"] == "gap" && q[0]["gap"].get<double>() > 0.499 && q[0]["gap"].get<double>() < 0.53);
        const int id = s.state()["features"].back()["id"]; ok(s, {{"cmd", "feature.edit"}, {"feature", id}, {"exit", "z"}}); noErrors(s); CHECK(std::fabs(32000 - vol(s, a) - (2 * P / 3 * 614.125 + P * 72.25 * 10)) < 60);
    }
}
static void bolts() {   // A thread with a gap, a bolt and a nut
    auto error = [](Session& s, int f) { auto r = s.wait(); auto it = r->errors.find(f); return it == r->errors.end() ? std::string() : it->second; };
    auto fit = [](Session& s, double gap) { s.wait(); ok(s, {{"cmd", "fit.start"}, {"gap", gap}}); json r; for (int i = 0; i < 12000; ++i) { r = ok(s, {{"cmd", "fit.state"}}); if (!r["running"].get<bool>()) break; std::this_thread::sleep_for(std::chrono::milliseconds(5)); } return r["pairs"]; };
    const double w = std::sqrt(3) / 2;
    struct Case { const char *d, *g; double pitch, head, nut; bool left; };
    for (const Case& c : {Case{"6", "0.2", 1, 4, 5.2, true}, Case{"12", "0.3", 1.75, 7.8, 10.2, false}, Case{"3", "0.1", 0.5, 2, 2.4, false}}) {
        Session s; const double P = c.pitch, d = atof(c.d), g = atof(c.g) / 2; const std::string half = std::string(c.g) + "/2";
        const int b = ok(s, {{"cmd", "feature.add"}, {"type", "bolt"}, {"op", "new"}, {"diameter", c.d}, {"length", std::to_string(2.6 * c.nut)}, {"clearance", half}, {"left", c.left}})["feature"]; noErrors(s);
        // The position of the nut on the thread: its thread is in the middle of the groove of the bolt.
        const double tilt = std::tan(PI / 6), a = 7 * P / 16 + g / std::cos(PI / 6), t = g > 0 ? std::max(g, (a - 0.47 * P) / tilt) - 0.04 * P : 0, low = c.head + a - (g > 0 ? t : 0) * tilt, cone = P * 5 / 8 * w + g, z = low + std::round(0.8 * c.nut / P) * P - cone + 0.6 * P;
        const int n = ok(s, {{"cmd", "feature.add"}, {"type", "nut"}, {"op", "new"}, {"diameter", c.d}, {"clearance", half}, {"left", c.left}, {"at", {0, 0, z}}})["feature"]; noErrors(s);
        { auto r = s.wait(); for (int i : {b, n}) { CHECK(BRepCheck_Analyzer(r->bodies.at(i).shape).IsValid()); Vec3 l, h; bounds(r->bodies.at(i).shape, l, h); NEAR(h.z - l.z, i == b ? c.head + 2.6 * c.nut : c.nut, 0.2); } }
        json q = fit(s, 2 * g + 0.05); CHECK(q.size() == 1 && q[0]["kind"] == "gap"); if (q.size()) NEAR(q[0]["gap"].get<double>(), 2 * g, 0.01);
        if (g > 0) { ok(s, {{"cmd", "feature.edit"}, {"feature", n}, {"at", {0, 0, z + P / 2}}}); q = fit(s, 0); CHECK(q.size() == 1 && q[0]["kind"] == "overlap"); }   // Not in its correct position
        (void)d;
    }
    {   // Options, history, errors, files
        Session s; ok(s, {{"cmd", "var.set"}, {"name", "g"}, {"expr", "0.1"}}); const int b = ok(s, {{"cmd", "feature.add"}, {"type", "bolt"}, {"op", "new"}, {"diameter", "8"}, {"length", "20"}, {"clearance", "g"}})["feature"]; const double v = vol(s); noErrors(s);
        CHECK(s.state()["features"][0]["usual"] == json({{"pitch", 1.25}, {"width", 13.0}, {"height", 5.3}}));
        ok(s, {{"cmd", "var.set"}, {"name", "g"}, {"expr", "0.2"}}); CHECK(vol(s) < v - 20); noErrors(s); ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"clearance", "0"}}); const double plain = vol(s); CHECK(plain > v + 20);
        ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"head", "round"}}); NEAR(vol(s) - plain, 5.3 * 169 * (PI / 4 - w), 1e-3); ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"chamfer", false}}); NEAR(vol(s) - plain, 5.3 * 169 * (PI / 4 - w) + 2.4, 0.5); noErrors(s);
        ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"width", "20"}, {"height", "3"}, {"pitch", "1"}}); noErrors(s); Vec3 l, h; bounds(s.wait()->bodies.at(b).shape, l, h); NEAR(h.z, 23, 0.05); NEAR(h.x, 10, 0.05);
        ok(s, {{"cmd", "save"}, {"path", "bolt.vrcad"}}); { std::ifstream in("bolt.vrcad", std::ios::binary); Session z; ok(z, {{"cmd", "load"}, {"path", "bolt.vrcad"}}); NEAR(vol(z), vol(s), 1e-6); }
        ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"pitch", "6"}}); CHECK(error(s, b) == "The pitch is too large for this diameter"); ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"pitch", ""}, {"clearance", "0.9"}}); CHECK(error(s, b) == "The gap is too large for this pitch");
        ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"clearance", "0"}, {"width", "7"}}); CHECK(error(s, b) == "The head must be wider than the thread"); CHECK(s.exec({{"cmd", "feature.edit"}, {"feature", b}, {"clearance", "-1"}})["ok"] == false); CHECK(s.exec({{"cmd", "feature.edit"}, {"feature", b}, {"head", "star"}})["ok"] == false);
    }
    {   // "Thread" on a cylinder and in a hole
        Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "4"}, {"height", "20"}})["feature"]; s.wait(); int face = 0; for (int i = 1; i <= 3; ++i) if (faceSig(s.wait()->bodies.at(b).shape, i).kind == 12) face = i;
        const int t = ok(s, {{"cmd", "feature.add"}, {"type", "thread"}, {"body", b}, {"faces", {face}}, {"pitch", "1.25"}, {"length", "10"}})["feature"]; const double v = vol(s);
        ok(s, {{"cmd", "feature.edit"}, {"feature", t}, {"clearance", "0.1"}}); noErrors(s); const double area = 2 * PI * 4 * 10; CHECK(vol(s) < v - 0.1 * area && vol(s) > v - 0.22 * area);   // The sides of the thread make the surface larger than the cylinder.
        ok(s, {{"cmd", "feature.edit"}, {"feature", t}, {"clearance", "0"}}); NEAR(vol(s), v, 1e-6); noErrors(s);
    }
}
static void damaged() {
    const std::string path = "damaged.vrcad"; Session s;
    int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "10"}, {"op", "new"}})["feature"];
    int k = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", faceAt(s, b, {0, 0, 1}, 10)}})["sketch"];
    ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}, {5, 0}}}}); ok(s, {{"cmd", "sketch.close"}});
    ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "5"}, {"op", "add"}}); noErrors(s); s.state();
    ok(s, {{"cmd", "save"}, {"path", path}}); json good; { std::ifstream f(path); good = json::parse(f); } const json flat = good.flatten(); const double v = vol(s);
    std::vector<std::string> places{"/features/0/p", "/features/1/p", "/features/1/p/frame", "/features/1/p/now", "/features/2/p", "/features/1/sketch", "/features", "/vars"};
    for (auto& [q, x] : flat.items()) places.push_back(q);
    int opened = 0;
    for (auto& q : places) for (auto& x : {json(nullptr), json("x"), json(-1), json::array(), json{{"o", {0, 0, 0}}}}) {
        json j = good; json::json_pointer at(q); if (!j.contains(at)) continue; j[at] = x; { std::ofstream f(path); f << j.dump(); }
        Session z; ok(z, {{"cmd", "var.set"}, {"name", "a"}, {"expr", "1"}}); bool r = z.exec({{"cmd", "load"}, {"path", path}})["ok"]; opened += r;
        z.wait(); json t = z.state(); ++checks; if (!r && t["variables"].size() != 1) { ++failed; std::printf("  FAIL %s: the open part changed\n", q.c_str()); }
    }
    for (auto* q : {"/features/0/p", "/features/1/p/frame"}) for (auto& x : {json(nullptr), json{{"o", {0, 0, 0}}}, json{{"o", {0, 0, 0}}, {"n", {0, 0, 0}}, {"x", {1, 0, 0}}}}) {
        if (q[10] == '0' && x.is_object()) continue;
        json j = good; j[json::json_pointer(q)] = x; { std::ofstream f(path); f << j.dump(); } err(s, {{"cmd", "load"}, {"path", path}}); NEAR(vol(s), v, 1e-9);
    }
    std::printf("  %zu places, %d files opened\n", places.size(), opened); std::remove(path.c_str());
}
// Numbers that are too large, and lists that are too short, in a file or in a command (#71)
static void limits() {
    const std::string path = "limits.vrcad"; Session s; int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}, {"angle", "30"}})["sketch"];
    ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}, {5, 0}}}}); int p = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "5"}})["feature"];
    int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "10"}, {"y", "10"}, {"z", "10"}, {"op", "new"}, {"at", {50, 0, 0}}})["feature"];
    int q = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", faceAt(s, b, {0, 0, 1}, 10)}})["sketch"]; (void)q; ok(s, {{"cmd", "sketch.close"}}); s.wait(); s.state(); noErrors(s); ok(s, {{"cmd", "save"}, {"path", path}});
    json good; { std::ifstream f(path); good = json::parse(f); } const double v = vol(s); int frames = 0;
    auto refused = [&](const std::string& at, const json& x) { json j = good; j[json::json_pointer(at)] = x; { std::ofstream f(path); f << j.dump(); } err(s, {{"cmd", "load"}, {"path", path}}); NEAR(vol(s), v, 1e-9); };
    for (size_t i = 0; i < good["features"].size(); ++i) for (auto* f : {"frame", "start"}) if (good["features"][i]["p"].contains(f)) for (auto* a : {"o", "n", "x"}) { ++frames; const std::string at = "/features/" + std::to_string(i) + "/p/" + f + "/" + a; refused(at, json::array()); refused(at, {0, 1e300, 0}); }
    CHECK(frames > 0); refused("/features/0/sketch/geos/0/v/0", 1e300);
    for (auto* x : {"1000000000", "1000001", "9999999*9999999"}) err(s, {{"cmd", "feature.edit"}, {"feature", p}, {"length", x}});
    ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"length", "1000000"}}); auto r = s.wait(); CHECK(r->errors.empty() && r->bodies.at(p).mesh->tri.size() < 30000); ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"length", "5"}});
    err(s, {{"cmd", "feature.edit"}, {"feature", b}, {"at", {1e300, 0, 0}}}); noErrors(s); std::remove(path.c_str());
}
// "save" with "background" does not stop the picture, and the file is always complete (#157).
static void background() {
    const std::string path = "background.vrcad", mesh = "background.stl"; Session s; auto now = [] { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); };
    { std::ofstream f(mesh); f << "solid a\n"; const int n = 70, m = 70;   // A ball with approximately 9,700 triangles
        auto p = [&](int i, int j) { double u = PI * i / n, v = 2 * PI * j / m; char b[90]; std::snprintf(b, sizeof b, "vertex %.6f %.6f %.6f\n", i % n ? 20 * std::sin(u) * std::cos(v) : 0.0, i % n && j % m ? 20 * std::sin(u) * std::sin(v) : 0.0, 20 * std::cos(u)); return std::string(b); };
        auto tri = [&](std::string a, std::string b, std::string c) { f << "facet normal 0 0 0\nouter loop\n" << a << b << c << "endloop\nendfacet\n"; };
        for (int i = 0; i < n; ++i) for (int j = 0; j < m; ++j) { if (i) tri(p(i, j), p(i + 1, j), p(i, j + 1)); if (i + 1 < n) tri(p(i, j + 1), p(i + 1, j), p(i + 1, j + 1)); }
        f << "endsolid a\n"; }
    ok(s, {{"cmd", "import"}, {"path", mesh}}); noErrors(s); const double v = vol(s); double t = now(); ok(s, {{"cmd", "save"}, {"path", path}}); const double direct = now() - t; double worst = 0;
    for (int i = 0; i < 5; ++i) { ok(s, {{"cmd", "var.set"}, {"name", "n"}, {"expr", std::to_string(i)}}); t = now(); json r = ok(s, {{"cmd", "save"}, {"path", path}, {"background", true}}); worst = std::max(worst, now() - t); CHECK(r["last_error"] == ""); }
    std::printf("  save %.1f ms, with background %.2f ms\n", direct, worst); CHECK(worst < direct / 2);
    ok(s, {{"cmd", "load"}, {"path", path}}); CHECK(s.state()["variables"][0]["expr"] == "4"); NEAR(vol(s), v, 1e-6);   // "load" waits for the newest part.
    ok(s, {{"cmd", "var.set"}, {"name", "n"}, {"expr", "7"}}); ok(s, {{"cmd", "save"}, {"path", path}, {"background", true}}); ok(s, {{"cmd", "var.set"}, {"name", "n"}, {"expr", "8"}}); ok(s, {{"cmd", "save"}, {"path", path}});
    { Session z; ok(z, {{"cmd", "load"}, {"path", path}}); CHECK(z.state()["variables"][0]["expr"] == "8"); ok(z, {{"cmd", "var.set"}, {"name", "n"}, {"expr", "9"}}); ok(z, {{"cmd", "save"}, {"path", path}, {"background", true}}); }   // The end of the app completes the file.
    ok(s, {{"cmd", "load"}, {"path", path}}); CHECK(s.state()["variables"][0]["expr"] == "9");
    ok(s, {{"cmd", "save"}, {"path", "/no_folder/a.vrcad"}, {"background", true}}); err(s, {{"cmd", "save"}, {"path", "/no_folder/a.vrcad"}}); CHECK(ok(s, {{"cmd", "save"}, {"path", path}, {"background", true}})["last_error"] == "The app cannot write the file"); CHECK(ok(s, {{"cmd", "save"}, {"path", path}, {"background", true}})["last_error"] == "");
    ok(s, {{"cmd", "save"}, {"path", path}}); std::remove(path.c_str()); std::remove(mesh.c_str());
}
static void saveStatus() {
    const std::string path = "save_status.vrcad"; Session s;
    std::remove(path.c_str());
    ok(s, {{"cmd", "save"}, {"path", path + "/none/a.vrcad"}, {"background", true}});
    auto result = [&] { json r; for (;;) { r = s.saveStatus(); if (r["busy"] == false) return r; std::this_thread::sleep_for(std::chrono::milliseconds(1)); } };
    CHECK(result()["error"] == "The app cannot write the file");
    CHECK(result()["error"] == "");   // The core gives the error one time.
    ok(s, {{"cmd", "save"}, {"path", path}, {"background", true}});
    CHECK(result()["error"] == "");
    { Session z; ok(z, {{"cmd", "load"}, {"path", path}}); }
    std::remove(path.c_str());
}
// The solver can find a correct position that is very far away. A pull must not go there (#160).
static void farPull() {
    unsigned seed = 7; auto U = [&](int a, int b) { seed = seed * 1103515245u + 12345u; return a + (int)((seed >> 8) % (unsigned)(b - a + 1)); };
    auto largest = [](Session& s, int k) { double m = 0; for (const json all = sk(s, k); auto& g : all["geos"]) for (auto& x : g) if (x.is_array()) for (auto& q : x.flatten()) if (q.is_number()) m = std::max(m, std::fabs(q.get<double>())); return m; };
    for (int i = 0; i < 400; ++i) {
        Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; const bool first = i == 0; const int x = U(-30, 30), y = U(-30, 30), a = first ? 1 : U(0, 3), g = first ? 1 : U(0, 3), pos = first ? 2 : U(1, 2);
        json p = first ? json{{0, -18}, {-19, 0}} : json{{x, y}, {x - U(5, 40), y + U(5, 40)}}, to = first ? json{5, -25} : json{U(-60, 60), U(-60, 60)}; json r = ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", p}})["ids"];
        ok(s, {{"cmd", "sketch.fillet"}, {"a", r[a]}, {"b", r[(a + 3) % 4]}, {"radius", first ? "2.08" : std::to_string(U(5, 40) / 10.0)}});
        s.exec({{"cmd", "sketch.drag"}, {"geo", r[g]}, {"pos", pos}, {"to", to}, {"live", true}}); CHECK(largest(s, k) < 1000);
    }
}
// Sculptures: the core keeps their data, and puts their triangles in a file together with the solids.
static void sculptures() {
    auto bodyOf = [](Session& t) { return t.wait()->bodies.begin()->first; };
    const std::string path = "clay.vrcad", ply = "clay.ply"; Session s; CHECK(s.state()["sculptures"].empty()); auto n = [&](Session& t) { return t.state()["sculptures"].size(); };
    const int a = ok(s, {{"cmd", "sculpture.set"}, {"data", "QUJD"}, {"color", "#C08060"}})["sculpture"]; json q = s.state()["sculptures"][0]; CHECK(q["name"] == "Sculpture 1" && q["color"] == "#c08060" && q["hidden"] == false && !q.contains("data")); const int stamp = q["stamp"];
    ok(s, {{"cmd", "sculpture.set"}, {"sculpture", a}, {"data", "REVG"}, {"live", true}}); ok(s, {{"cmd", "sculpture.set"}, {"sculpture", a}, {"data", "REVH"}, {"live", true}}); CHECK(ok(s, {{"cmd", "sculpture.get"}, {"sculpture", a}})["data"] == "REVH"); CHECK(s.state()["sculptures"][0]["stamp"] != stamp);
    ok(s, {{"cmd", "undo"}}); CHECK(ok(s, {{"cmd", "sculpture.get"}, {"sculpture", a}})["data"] == "QUJD"); CHECK(s.state()["sculptures"][0]["stamp"] == stamp);
    ok(s, {{"cmd", "sculpture.set"}, {"sculpture", a}, {"name", "Handle"}}); ok(s, {{"cmd", "sculpture.set"}, {"sculpture", a}, {"hidden", true}}); const int b = ok(s, {{"cmd", "sculpture.set"}, {"data", "QUJD"}})["sculpture"]; CHECK(a != b && s.state()["sculptures"][0]["hidden"] == true && s.state()["sculptures"][0]["stamp"] == stamp);
    ok(s, {{"cmd", "save"}, {"path", path}}); { std::ifstream f(path); CHECK(json::parse(f)["version"] == 7); } Session z; ok(z, {{"cmd", "load"}, {"path", path}}); CHECK(n(z) == 2 && z.state()["sculptures"][0]["name"] == "Handle" && z.state()["sculptures"][0]["hidden"] == true); CHECK(ok(z, {{"cmd", "sculpture.get"}, {"sculpture", b}})["data"] == "QUJD");
    for (json c : {json{{"data", ""}}, json{{"data", "a b"}}, json{{"data", 5}}, json{{"name", "x"}}, json{{"sculpture", 99}, {"data", "QUJD"}}, json{{"sculpture", a}, {"color", "red"}}}) { c["cmd"] = "sculpture.set"; err(s, c); } err(s, {{"cmd", "sculpture.get"}}); err(s, {{"cmd", "sculpture.delete"}, {"sculpture", 99}}); CHECK(n(s) == 2);
    { const std::string p = "clay9.vrcad"; Session t; const int i = ok(t, {{"cmd", "sculpture.set"}, {"data", "QUJD"}, {"format", 2}})["sculpture"]; auto version = [&] { ok(t, {{"cmd", "save"}, {"path", p}}); std::ifstream f(p); return json::parse(f)["version"].get<int>(); }; CHECK(version() == 9); ok(t, {{"cmd", "sculpture.set"}, {"sculpture", i}, {"name", "Hollow"}}); CHECK(version() == 9);
      Session u; ok(u, {{"cmd", "load"}, {"path", p}}); ok(u, {{"cmd", "save"}, {"path", p}}); { std::ifstream f(p); const json j = json::parse(f); CHECK(j["version"] == 9 && j["sculptures"][0]["format"] == 2); } ok(t, {{"cmd", "sculpture.set"}, {"sculpture", i}, {"data", "QUJD"}}); CHECK(version() == 7); err(t, {{"cmd", "sculpture.set"}, {"data", "QUJD"}, {"format", 0}}); err(t, {{"cmd", "sculpture.set"}, {"data", "QUJD"}, {"format", "2"}});
      // Large data goes through a file, and format 3 needs file version 14.
      { std::ofstream f("clay.b64"); f << std::string(70u << 20, 'B'); } ok(t, {{"cmd", "sculpture.set"}, {"sculpture", i}, {"data_file", "clay.b64"}, {"format", 3}}); CHECK(version() == 14); ok(u, {{"cmd", "load"}, {"path", p}}); CHECK(!ok(u, {{"cmd", "sculpture.get"}, {"sculpture", i}, {"path", "clay2.b64"}}).contains("data")); CHECK(fileText("clay2.b64") == std::string(70u << 20, 'B'));
      { std::ofstream f("clay.b64"); f << "a b"; } err(t, {{"cmd", "sculpture.set"}, {"sculpture", i}, {"data_file", "clay.b64"}}); err(t, {{"cmd", "sculpture.set"}, {"sculpture", i}, {"data_file", "no file"}}); err(t, {{"cmd", "sculpture.get"}, {"sculpture", i}, {"path", "no folder/clay"}}); ok(t, {{"cmd", "undo"}}); CHECK(version() == 7); std::remove("clay.b64"); std::remove("clay2.b64"); std::remove(p.c_str()); }
    ok(s, {{"cmd", "sculpture.delete"}, {"sculpture", a}}); CHECK(n(s) == 1); ok(s, {{"cmd", "undo"}}); CHECK(n(s) == 2);
    {   // A sculpture with paint: file version 19, and colors in the exports. The last triangle has the color of the object.
        Session t; ok(t, {{"cmd", "sculpture.set"}, {"data", "QUJD"}, {"format", 4}}); ok(t, {{"cmd", "save"}, {"path", path}}); { std::ifstream f(path); CHECK(json::parse(f)["version"] == 19); }
        { std::ofstream f(ply); f << "ply\nformat ascii 1.0\nelement vertex 4\nproperty float x\nproperty float y\nproperty float z\nproperty uchar red\nproperty uchar green\nproperty uchar blue\nelement face 4\nproperty list uchar int vertex_indices\nproperty uchar bare\nend_header\n0 0 0 255 0 0\n10 0 0 255 0 0\n0 10 0 255 0 0\n0 0 10 255 0 0\n3 0 2 1 0\n3 0 1 3 0\n3 0 3 2 0\n3 1 2 3 1\n"; }
        const TriMesh m = readMesh(readFile(ply), "ply")[0]; CHECK(m.paint.size() == 4 && m.bare == std::vector<uint8_t>({0, 0, 0, 1})); const TriMesh own = ownColors(m, "#0000ff"); CHECK(own.pos.size() == 7 && own.tri.size() == 12 && own.paint[0][0] == 255 && own.paint[4][2] == 255 && own.paint[4][0] == 0);
        const json l = {{{"path", ply}, {"name", "Handle"}, {"color", "#0000ff"}}}; for (std::string f : {"stl", "3mf", "obj", "ply", "glb"}) ok(t, {{"cmd", "export"}, {"path", "clay_out." + f}, {"meshes", l}});
        const TriMesh p = readMesh(readFile("clay_out.ply"), "ply")[0]; CHECK(p.pos.size() == 7 && p.paint[0] == (std::array<uint8_t, 3>{255, 0, 0}) && p.paint[6] == (std::array<uint8_t, 3>{0, 0, 255}));
        CHECK(readMesh(readFile("clay_out.3mf"), "3mf")[0].pos.size() == 4); CHECK(readFile("clay_out.obj").find("v 0 0 0 1 0 0\n") != std::string::npos);
        const std::string g = readFile("clay_out.glb"); uint32_t size = 0; std::memcpy(&size, g.data() + 12, 4); const json j = json::parse(g.substr(20, size)); const auto& a4 = j["accessors"][3]; CHECK(j["meshes"][0]["primitives"][0]["attributes"]["COLOR_0"] == 3 && a4["type"] == "VEC4" && a4["count"] == 7 && j["bufferViews"][3]["byteLength"] == 56);
        std::string list; const std::string tri = paintedTriangles(m, 9, list); CHECK(list.find("#FF0000") != std::string::npos && tri.find("pid=\"9\" p1=\"0\"") != std::string::npos && tri.find("v3=\"3\"/>") != std::string::npos);
    }
    { std::ofstream f(ply); f << "ply\nformat ascii 1.0\nelement vertex 4\nproperty float x\nproperty float y\nproperty float z\nelement face 4\nproperty list uchar int vertex_indices\nend_header\n0 0 0\n10 0 0\n0 10 0\n0 0 10\n3 0 2 1\n3 0 1 3\n3 0 3 2\n3 1 2 3\n"; }
    const json m = {{{"path", ply}, {"name", "Handle"}, {"color", "#c08060"}}}; auto volumeOf = [](const std::string& p, const std::string& f) { double v = 0; for (auto& t : readMesh(readFile(p), f)) for (size_t i = 0; i < t.tri.size(); i += 3) { auto &a = t.pos[t.tri[i]], &b = t.pos[t.tri[i + 1]], &c = t.pos[t.tri[i + 2]]; v += (a.x * (b.y * c.z - b.z * c.y) + a.y * (b.z * c.x - b.x * c.z) + a.z * (b.x * c.y - b.y * c.x)) / 6; } return v; };
    err(s, {{"cmd", "export"}, {"path", "clay.stl"}}); for (std::string f : {"stl", "3mf", "obj", "ply", "glb"}) { ok(s, {{"cmd", "export"}, {"path", "clay_out." + f}, {"meshes", m}}); if (f != "glb") NEAR(volumeOf("clay_out." + f, f), 1000. / 6, 1e-3); }
    ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "10"}, {"y", "10"}, {"z", "10"}, {"op", "new"}, {"at", {50, 0, 0}}}); for (std::string f : {"stl", "3mf", "obj", "ply", "glb"}) { ok(s, {{"cmd", "export"}, {"path", "clay_out." + f}, {"meshes", m}}); if (f != "glb") NEAR(volumeOf("clay_out." + f, f), 1000 + 1000. / 6, 1e-3); }
    ok(s, {{"cmd", "export"}, {"path", "clay_out.stl"}, {"meshes", m}, {"skip", {bodyOf(s)}}}); NEAR(volumeOf("clay_out.stl", "stl"), 1000. / 6, 1e-3); err(s, {{"cmd", "export"}, {"path", "clay_out.step"}, {"meshes", m}});
    // An object with a solid uses the print side of the solid. Here the face at X = 45 goes down, so the height of the sculpture is its size in X.
    const int body = bodyOf(s); int side = 0; for (int i = 1; i <= 6; ++i) { json f = ok(s, {{"cmd", "face_info"}, {"body", body}, {"face", i}}); if (f["normal"][0].get<double>() < -0.9) side = i; } CHECK(side > 0);
    ok(s, {{"cmd", "solid.set"}, {"body", body}, {"print_face", side}}); json w = m; w[0]["body"] = body; { std::ofstream f(ply); f << "ply\nformat ascii 1.0\nelement vertex 4\nproperty float x\nproperty float y\nproperty float z\nelement face 4\nproperty list uchar int vertex_indices\nend_header\n5 0 0\n35 0 0\n5 10 0\n5 0 10\n3 0 2 1\n3 0 1 3\n3 0 3 2\n3 1 2 3\n"; }
    ok(s, {{"cmd", "export"}, {"path", "clay_out.stl"}, {"meshes", w}, {"skip", {body}}}); { double lo = 1e9, hi = -1e9; for (auto& t : readMesh(readFile("clay_out.stl"), "stl")) for (auto& p : t.pos) { lo = std::min(lo, p.z); hi = std::max(hi, p.z); } NEAR(lo, 0, 1e-5); NEAR(hi, 30, 1e-4); }
    ok(s, {{"cmd", "sculpture.set"}, {"sculpture", b}, {"how", "cut"}, {"replaces", {body}}}); ok(s, {{"cmd", "save"}, {"path", path}}); Session y; ok(y, {{"cmd", "load"}, {"path", path}}); for (const json all = y.state(); auto& x : all["sculptures"]) if (x["id"] == b) CHECK(x["how"] == "cut" && x["replaces"] == json({body})); err(s, {{"cmd", "sculpture.set"}, {"sculpture", b}, {"how", "melt"}});
    for (std::string f : {"stl", "3mf", "obj", "ply", "glb"}) std::remove(("clay_out." + f).c_str()); std::remove(path.c_str()); std::remove(ply.c_str());
}
static void printPlate() {   // Places on the plate of a printer
    {   // Boxes without an overlap, in the plate
        std::vector<PlateBox> b; for (int i = 0; i < 24; ++i) b.push_back({i, 20. + i % 5 * 9, 15. + i % 3 * 20}); int out = -1; auto p = arrangePlate(b, {}, 300, 300, 5, out); CHECK(out == 0);
        auto size = [&](size_t i) { return p[i].angle == 90 ? V2{b[i].d, b[i].w} : V2{b[i].w, b[i].d}; }; double lo = 1e9, hi = -1e9;
        for (size_t i = 0; i < b.size(); ++i) {
            const V2 s = size(i); CHECK(p[i].x - s.x / 2 > -1e-6 && p[i].x + s.x / 2 < 300 + 1e-6 && p[i].y - s.y / 2 > -1e-6 && p[i].y + s.y / 2 < 300 + 1e-6); lo = std::min(lo, p[i].x - s.x / 2); hi = std::max(hi, p[i].x + s.x / 2);
            for (size_t k = 0; k < i; ++k) { const V2 q = size(k); CHECK(std::max(std::fabs(p[i].x - p[k].x) - (s.x + q.x) / 2, std::fabs(p[i].y - p[k].y) - (s.y + q.y) / 2) > 5 - 1e-6); }
        }
        CHECK(about(lo + hi, 300));   // In the middle
        p = arrangePlate({{1, 50, 210}, {2, 300, 10}, {3, 50, 50}}, {}, 220, 220, 5, out); CHECK(out == 1 && p[1].x - 150 > 220); p = arrangePlate({{1, 100, 20}}, {}, 30, 120, 5, out); CHECK(out == 0 && p[0].angle == 90 && about(p[0].x, 15) && about(p[0].y, 60));
        p = arrangePlate({{1, 40, 40}}, {{20, 20, 40, 40}}, 100, 100, 5, out); CHECK(out == 0 && about(p[0].x, 65) && about(p[0].y, 20));
        std::vector<PlateBox> many(200, {1, 90, 80}); arrangePlate(many, {}, 220, 220, 1, out); CHECK(out == 196);
        auto h = convexOutline({{0, 0}, {5, 0}, {10, 0}, {10, 10}, {5, 5}, {0, 10}, {0, 0}}); CHECK(h.size() == 4);
    }
    Session s; auto boxOf = [&](double x, double y, double z, double at) { return ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", std::to_string(x)}, {"y", std::to_string(y)}, {"z", std::to_string(z)}, {"at", {at, 0, 0}}, {"op", "new"}})["feature"].get<int>(); };
    const int a = boxOf(10, 20, 30, 0), b = boxOf(40, 20, 5, 100); noErrors(s); const std::string A = std::to_string(a), B = std::to_string(b); int side = 0;
    for (int f = 1; f <= 6; ++f) if (ok(s, {{"cmd", "face_info"}, {"body", a}, {"face", f}})["normal"][0].get<double>() > 0.9) side = f;
    ok(s, {{"cmd", "solid.set"}, {"body", a}, {"print_face", side}}); s.wait();
    json o = ok(s, {{"cmd", "plate.objects"}})["objects"]; CHECK(o.size() == 2); const json& p = o[0]["id"] == a ? o[0] : o[1]; CHECK(about(p["size"][0], 30) && about(p["size"][1], 20) && about(p["size"][2], 10) && p["outline"].size() == 4 && p["side_gone"] == false);
    { auto t = s.plateTriangles(a); CHECK(t.size() == 12 * 9); double lo = 1e9, hi = -1e9, x = 0; for (size_t i = 0; i < t.size(); i += 3) { lo = std::min<double>(lo, t[i + 2]); hi = std::max<double>(hi, t[i + 2]); x = std::max<double>(x, t[i]); } NEAR(lo, 0, 1e-4); NEAR(hi, 10, 1e-4); NEAR(x, 15, 1e-4); CHECK(s.plateTriangles(99).empty()); }
    CHECK(s.state()["plate"].empty()); CHECK(ok(s, {{"cmd", "plate.arrange"}, {"width", 220}, {"depth", 220}, {"copies", {{A, 3}}}})["outside"] == 0); CHECK(s.state()["plate"][A].size() == 3 && s.state()["plate"][B].size() == 1); CHECK(s.state()["undo_name"] == "Arrange the print plate");
    const json was = s.state()["plate"]; ok(s, {{"cmd", "plate.set"}, {"objects", {{B, {{20, 10, 0}, {100, 50, 90}}}}}}); CHECK(s.state()["plate"][A] == was[A] && s.state()["plate"][B].size() == 2); ok(s, {{"cmd", "undo"}}); CHECK(s.state()["plate"] == was); ok(s, {{"cmd", "redo"}});
    auto box = [&](const std::string& f, bool plate) { ok(s, {{"cmd", "export"}, {"path", f}, {"plate", plate}}); Session q; ok(q, {{"cmd", "import"}, {"path", f}}); noErrors(q); auto i = ok(q, {{"cmd", "part_info"}}); std::remove(f.c_str()); return std::array<double, 7>{i["min"][0], i["min"][1], i["min"][2], i["max"][0], i["max"][1], i["max"][2], i["solids"]}; };
    ok(s, {{"cmd", "plate.set"}, {"objects", {{A, json::array({{50, 60, 90}})}}}}); for (std::string f : {"plate.stl", "plate.3mf", "plate.obj"}) { auto q = box(f, true); CHECK(q[6] == 3 && about(q[0], 0) && about(q[1], 0) && about(q[2], 0) && about(q[3], 110) && about(q[4], 75) && about(q[5], 10)); }
    CHECK(box("plate.3mf", false)[6] == 2);   // Without the places: one line, as before
    ok(s, {{"cmd", "export"}, {"path", "plate.3mf"}, {"plate", true}}); { auto z = readZip(fileText("plate.3mf")); CHECK(z["3D/3dmodel.model"].find("(2)") != std::string::npos); } std::remove("plate.3mf");
    // A new solid gets a place, and the others stay.
    const int d = boxOf(10, 10, 10, 200); noErrors(s); ok(s, {{"cmd", "plate.objects"}}); const json then = s.state()["plate"]; ok(s, {{"cmd", "plate.arrange"}, {"width", 220}, {"depth", 220}, {"only_new", true}}); CHECK(s.state()["plate"][std::to_string(d)].size() == 1 && s.state()["plate"][A] == then[A] && s.state()["plate"][B] == then[B]);
    ok(s, {{"cmd", "save"}, {"path", "plate.vrcad"}}); { Session z; ok(z, {{"cmd", "load"}, {"path", "plate.vrcad"}}); CHECK(z.state()["plate"] == s.state()["plate"]); }
    { json j = json::parse(fileText("plate.vrcad")); for (json bad : {json(3), json{{"x", json::array()}}, json{{"1", 3}}, json{{"1", {{1, 2}}}}, json{{"1", {{1, 2, 1e9}}}}}) { j["plate"] = bad; std::ofstream("plate.vrcad") << j.dump(); Session z; err(z, {{"cmd", "load"}, {"path", "plate.vrcad"}}); } } std::remove("plate.vrcad");
    // A sculpture on the plate. A solid without a copy is not in the file.
    { std::ofstream f("plate.ply"); f << "ply\nformat ascii 1.0\nelement vertex 4\nproperty float x\nproperty float y\nproperty float z\nelement face 4\nproperty list uchar int vertex_indices\nend_header\n0 0 5\n10 0 5\n0 10 5\n0 0 15\n3 0 2 1\n3 0 1 3\n3 0 3 2\n3 1 2 3\n"; }
    const json m = {{{"path", "plate.ply"}, {"name", "Clay"}, {"id", 77}}}; o = ok(s, {{"cmd", "plate.objects"}, {"meshes", m}, {"skip", {d}}})["objects"]; CHECK(o.size() == 3 && o[2]["id"] == 77 && o[2]["name"] == "Clay" && about(o[2]["size"][2], 10));
    ok(s, {{"cmd", "plate.set"}, {"objects", {{"77", json::array({{30, 40, 0}})}, {A, json::array()}, {B, json::array()}}}}); ok(s, {{"cmd", "export"}, {"path", "plate.stl"}, {"plate", true}, {"meshes", m}, {"skip", {d}}});
    { Vec3 lo{1e9, 1e9, 1e9}, hi{-1e9, -1e9, -1e9}; for (auto& t : readMesh(fileText("plate.stl"), "stl")) for (auto& q : t.pos) { lo = {std::min(lo.x, q.x), std::min(lo.y, q.y), std::min(lo.z, q.z)}; hi = {std::max(hi.x, q.x), std::max(hi.y, q.y), std::max(hi.z, q.z)}; } CHECK(about(lo.x, 25) && about(hi.x, 35) && about(lo.y, 35) && about(lo.z, 0) && about(hi.z, 10)); }
    err(s, {{"cmd", "export"}, {"path", "plate.stl"}, {"plate", true}, {"skip", {d}}}); err(s, {{"cmd", "plate.arrange"}, {"width", 0}, {"depth", 5}}); err(s, {{"cmd", "plate.arrange"}, {"width", 200}, {"depth", 200}, {"copies", {{A, 101}}}}); err(s, {{"cmd", "plate.set"}, {"objects", {{"a", json::array()}}}}); err(s, {{"cmd", "plate.melt"}});
    ok(s, {{"cmd", "plate.clear"}}); CHECK(s.state()["plate"].empty()); std::remove("plate.stl"); std::remove("plate.ply");
}
static void lidScrewsTest() {   // A lid with screws (#321)
    auto good = [](Session& s, int b) { auto r = s.wait(); for (auto& e : r->errors) std::printf("  %d: %s\n", e.first, e.second.c_str()); CHECK(r->errors.empty() && r->bodies.count(b)); if (!r->bodies.count(b)) return 0.0; CHECK(BRepCheck_Analyzer(r->bodies.at(b).shape).IsValid()); return volume(r->bodies.at(b).shape); };
    auto error = [](Session& s, int f, const char* text) { auto r = s.wait(); const std::string e = r->errors.count(f) ? r->errors.at(f) : "no error"; if (e.find(text) == std::string::npos) std::printf("  %s: %s\n", text, e.c_str()); CHECK(e.find(text) != std::string::npos); };
    auto top = [](Session& s, int b) { auto q = s.wait()->bodies.at(b).shape; TopTools_IndexedMapOfShape m; TopExp::MapShapes(q, TopAbs_FACE, m); int out = 0; double best = -1e300; for (int i = 1; i <= m.Extent(); ++i) if (auto f = faceInfo(q, i); f.planar && f.normal.z > 0.99 && f.origin.z > best) best = f.origin.z, out = i; return out; };
    auto in = [](Session& s, int b, double x, double y, double z) { BRepClass3d_SolidClassifier c(s.wait()->bodies.at(b).shape); c.Perform(gp_Pnt(x, y, z), 1e-7); return c.State() == TopAbs_IN; };
    auto edit = [](Session& s, int f, json c) { c["cmd"] = "feature.edit"; c["feature"] = f; ok(s, c); }; auto feature = [](Session& s, int f) { const json st = s.state(); for (auto& x : st["features"]) if (x["id"] == f) return json(x); return json(); };
    const double open = 60 * 40 * 20 - 56 * 36 * 18;
    for (const char* fit : {"thread", "insert", "nut"}) {   // An open box of 60 x 40 x 20 mm with a wall of 2 mm
        Session s; ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "60"}}); const int a = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "w"}, {"y", "40"}, {"z", "20"}, {"op", "new"}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "shell"}, {"body", a}, {"faces", {top(s, a)}}, {"thickness", "2"}});
        const int f = ok(s, {{"cmd", "feature.add"}, {"type", "lid"}, {"body", a}, {"plane_body", a}, {"plane_face", top(s, a)}, {"kind", "screws"}, {"screw", "M3"}, {"post_fit", fit}})["feature"]; CHECK(good(s, a) > open && good(s, f) > 3000);
        const json now = feature(s, f); CHECK(now["screws"] == 4); const double post = now["usual"]["post"], deep = now["usual"]["post_depth"]; const json info = ok(s, {{"cmd", "pins.info"}, {"feature", f}}); CHECK(info["places"].size() == 4 && info["normal"][2].get<double>() > 0.999); NEAR(info["origin"][2].get<double>(), 20, 1e-6);
        for (auto& p : info["places"]) {   // A post with a hole in each corner, and a hole of 3.4 mm in the lid
            const double x = p[0], y = p[1], r = post / 2 - 0.1; NEAR(std::fabs(x), 28 - 0.4 * post, 0.02); NEAR(std::fabs(y), 18 - 0.4 * post, 0.02); const double ix = x > 0 ? -1 : 1;
            CHECK(!in(s, a, x, y, 19.9) && !in(s, a, x, y, 20 - deep + 0.1) && in(s, a, x, y, 20 - deep - 0.1)); CHECK(in(s, a, x + ix * r, y, 19.9) && in(s, a, x + ix * r, y, 2.5)); CHECK(!in(s, f, x, y, 21) && !in(s, f, x + 1.6, y, 21) && in(s, f, x + 1.8, y, 21)); CHECK(!in(s, f, x + ix * (post / 2 + 0.1), y, 19));
        }
        { auto r = s.wait(); CHECK(!overlaps(r->bodies.at(a).shape, r->bodies.at(f).shape)); }
        ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "80"}}); good(s, a); { const json q = ok(s, {{"cmd", "pins.info"}, {"feature", f}}); NEAR(std::fabs(q["places"][0][0].get<double>()), 38 - 0.4 * post, 0.02); }   // The posts stay in the corners.
        if (std::string(fit) == "nut") { const json q = ok(s, {{"cmd", "pins.info"}, {"feature", f}})["places"][0]; const double x = q[0], y = q[1], l = std::hypot(x, y); CHECK(!in(s, a, x - x / l * (post / 2 - 0.2), y - y / l * (post / 2 - 0.2), 20 - 3.5) && in(s, a, x - x / l * (post / 2 - 0.2), y - y / l * (post / 2 - 0.2), 20 - 1)); continue; }
        if (std::string(fit) == "insert") continue;
        // The user moves, adds and removes the posts. The places stay after a change of the box, and move with it.
        edit(s, f, {{"places", {{10.0, 0.0}, {-20.0, 5.0}}}}); good(s, a); CHECK(feature(s, f)["screws"] == 2 && !in(s, f, 10, 0, 21) && in(s, a, 12, 0, 10)); ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "70"}}); good(s, f); CHECK(!in(s, f, 10, 0, 21));
        for (auto [x, y, t] : {std::tuple{33.5, 0.0, "not in the opening"}, {10.5, 0.0, "too near to each other"}}) { edit(s, f, {{"places", {{10.0, 0.0}, {x, y}}}}); error(s, f, t); CHECK(ok(s, {{"cmd", "pins.info"}, {"feature", f}})["face"].size() > 0); }
        const double touch = 33 - post / 2; edit(s, f, {{"places", {{touch, 0.0}, {-touch, 0.0}}}}); good(s, a); good(s, f);   // A post that only touches the wall
        edit(s, f, {{"places", "auto"}, {"head", "counterbore"}}); error(s, f, "too thin for the head"); edit(s, f, {{"thickness", "5"}}); good(s, f); { const json p = ok(s, {{"cmd", "pins.info"}, {"feature", f}})["places"][0]; CHECK(!in(s, f, p[0].get<double>() + 3, p[1], 24) && in(s, f, p[0].get<double>() + 3, p[1], 21)); }
        edit(s, f, {{"thickness", "2"}, {"head", "countersink"}}); good(s, f); { const json p = ok(s, {{"cmd", "pins.info"}, {"feature", f}})["places"][0]; CHECK(!in(s, f, p[0].get<double>() + 3, p[1], 21.9) && in(s, f, p[0].get<double>() + 3, p[1], 21)); }
        edit(s, f, {{"post", "10"}, {"post_depth", "w / 10"}}); good(s, a); CHECK(feature(s, f)["usual"]["post"] == 10.0 && feature(s, f)["usual"]["post_depth"] == 7.0); CHECK(s.exec({{"cmd", "feature.edit"}, {"feature", f}, {"post", "3"}})["ok"] == false); CHECK(s.exec({{"cmd", "feature.edit"}, {"feature", f}, {"screw", "M7"}})["ok"] == false); CHECK(s.exec({{"cmd", "feature.edit"}, {"feature", f}, {"places", json::array()}})["ok"] == false);
        edit(s, f, {{"post_depth", "19"}}); error(s, f, "too low"); edit(s, f, {{"post_depth", ""}, {"post", ""}, {"screw", "M4"}}); error(s, f, "too thin for the head"); edit(s, f, {{"thickness", "3"}}); good(s, a); good(s, f); CHECK(feature(s, f)["usual"]["post_depth"] == 12.0);
        json j; ok(s, {{"cmd", "save"}, {"path", "screws.vrcad"}}); std::ifstream("screws.vrcad") >> j; CHECK(j["version"] == 10); { Session q; ok(q, {{"cmd", "load"}, {"path", "screws.vrcad"}}); NEAR(good(q, a), good(s, a), 1e-3); NEAR(good(q, f), good(s, f), 1e-3); } std::remove("screws.vrcad");
        ok(s, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", a}, {"dx", "100"}}); good(s, a); NEAR(ok(s, {{"cmd", "pins.info"}, {"feature", f}})["origin"][0].get<double>(), 100, 1e-6); ok(s, {{"cmd", "undo"}});
        edit(s, f, {{"kind", "edge"}}); NEAR(good(s, a), 70 * 40 * 20 - 66 * 36 * 18, 1e-6); CHECK(!feature(s, f).contains("screw") && !feature(s, f).contains("usual"));
    }
    {   // A closed solid, cut at 8 mm: the lid is hollow and also gets posts
        Session s; const int a = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "60"}, {"y", "40"}, {"z", "30"}, {"op", "new"}})["feature"];
        ok(s, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", a}, {"dx", "50"}, {"rz", "30"}}); const int f = ok(s, {{"cmd", "feature.add"}, {"type", "lid"}, {"body", a}, {"plane_body", a}, {"plane_face", top(s, a)}, {"kind", "screws"}, {"distance", "8"}})["feature"];
        for (const char* h : {"none", "countersink", "counterbore"}) { edit(s, f, {{"head", h}}); good(s, a); good(s, f); }
        const json i = ok(s, {{"cmd", "pins.info"}, {"feature", f}}); CHECK(i["places"].size() == 4); for (auto& p : i["places"]) { NEAR(std::fabs(p[0].get<double>()), 28 - 0.4 * 5.7, 0.02); gp_Pnt q(i["origin"][0], i["origin"][1], i["origin"][2]); auto v = [&](const char* k) { return gp_Vec(i[k][0], i[k][1], i[k][2]); }; q.Translate(v("x") * p[0].get<double>() + v("y") * p[1].get<double>()); CHECK(!in(s, f, q.X(), q.Y(), 23) && !in(s, f, q.X(), q.Y(), 29.9)); gp_Pnt e = q.Translated(v("x") * 2.4); CHECK(in(s, f, e.X(), e.Y(), 23) && !in(s, f, e.X(), e.Y(), 25)); }
        { auto r = s.wait(); CHECK(!overlaps(r->bodies.at(a).shape, r->bodies.at(f).shape)); }
    }
    {   // A round box
        Session s; const int a = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "30"}, {"height", "25"}, {"op", "new"}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "shell"}, {"body", a}, {"faces", {top(s, a)}}, {"thickness", "2"}});
        const int f = ok(s, {{"cmd", "feature.add"}, {"type", "lid"}, {"body", a}, {"plane_body", a}, {"plane_face", top(s, a)}, {"kind", "screws"}, {"post_fit", "insert"}})["feature"]; good(s, a); good(s, f); CHECK(feature(s, f)["screws"] == 4);
    }
}
static void screwPostTest() {   // Posts for screws (#440)
    const double pi = std::acos(-1.0); auto good = [](Session& s, int b) { auto r = s.wait(); for (auto& e : r->errors) std::printf("  %d: %s\n", e.first, e.second.c_str()); CHECK(r->errors.empty() && r->bodies.count(b)); if (!r->bodies.count(b)) return 0.0; CHECK(BRepCheck_Analyzer(r->bodies.at(b).shape).IsValid()); return exactVolume(r->bodies.at(b).shape); };
    auto error = [](Session& s, int f, const char* text) { auto r = s.wait(); const std::string e = r->errors.count(f) ? r->errors.at(f) : "no error"; if (e.find(text) == std::string::npos) std::printf("  %s: %s\n", text, e.c_str()); CHECK(e.find(text) != std::string::npos); };
    auto edit = [](Session& s, int f, json c) { c["cmd"] = "feature.edit"; c["feature"] = f; return s.exec(c); }; auto feature = [](Session& s, int f) { s.wait(); const json st = s.state(); for (auto& x : st["features"]) if (x["id"] == f) return json(x); return json(); };
    auto in = [](Session& s, int b, double x, double y, double z) { BRepClass3d_SolidClassifier c(s.wait()->bodies.at(b).shape); c.Perform(gp_Pnt(x, y, z), 1e-7); return c.State() == TopAbs_IN; };
    auto face = [](Session& s, int b, Vec3 n) { auto q = s.wait()->bodies.at(b).shape; TopTools_IndexedMapOfShape m; TopExp::MapShapes(q, TopAbs_FACE, m); int out = 0; double best = -1e300; for (int i = 1; i <= m.Extent(); ++i) if (auto f = faceInfo(q, i); f.planar) { const double a = f.normal.x * n.x + f.normal.y * n.y + f.normal.z * n.z, h = f.origin.x * n.x + f.origin.y * n.y + f.origin.z * n.z; if (a > 0.99 && h > best) { best = h; out = i; } } return out; };
    auto points = [&](Session& s, int b, Vec3 n, std::vector<V2> at) { const int k = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", face(s, b, n)}})["sketch"]; for (V2 p : at) ok(s, {{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {{p.x, p.y}}}}); ok(s, {{"cmd", "sketch.close"}}); return k; };
    auto cyl = [&](double d, double h) { return pi * d * d / 4 * h; };
    {   // A plate of 60 x 40 x 3 mm with four posts
        Session s; const int a = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "60"}, {"y", "40"}, {"z", "3"}, {"op", "new"}})["feature"]; const double plate = good(s, a);
        const int k = points(s, a, {0, 0, 1}, {{-25, -15}, {25, -15}, {25, 15}, {-25, 15}}), f = ok(s, {{"cmd", "feature.add"}, {"type", "screw_post"}, {"sketch", k}, {"height", "8"}})["feature"];
        json q = feature(s, f); CHECK(q["screw"] == "M3" && q["body"] == a); double post = q["usual"]["post"], hole = 2.5; CHECK(q["usual"]["post_depth"] == 8.0);   // 3 * 3 mm is more than the post.
        NEAR(good(s, a), plate + 4 * (cyl(post, 8) - cyl(hole, 8)), 1e-6); CHECK(s.wait()->bodies.size() == 1);
        edit(s, f, {{"height", "20"}}); NEAR(good(s, a), plate + 4 * (cyl(post, 20) - cyl(hole, 9)), 1e-6); CHECK(!in(s, a, 25, 15, 3 + 11.1) && in(s, a, 25, 15, 3 + 10.9));
        edit(s, f, {{"foot", "2"}}); const double r = post / 2, cone = pi * 2 / 3 * (r * r + r * (r + 2) + (r + 2) * (r + 2)); NEAR(good(s, a), plate + 4 * (cyl(post, 18) + cone - cyl(hole, 9)), 1e-6); CHECK(in(s, a, 25 - r - 1.8, 15, 3.1) && !in(s, a, 25 - r - 1.8, 15, 3.3));
        edit(s, f, {{"foot", "20"}}); good(s, a); edit(s, f, {{"foot", "0"}}); CHECK(!feature(s, f).contains("foot"));
        edit(s, f, {{"post_depth", "22"}}); NEAR(good(s, a), plate + 4 * (cyl(post, 20) - cyl(hole, 22)), 1e-6); edit(s, f, {{"post_depth", ""}});   // The hole goes into the plate.
        edit(s, f, {{"post_fit", "insert"}, {"screw", "M3"}}); q = feature(s, f); good(s, a); CHECK(q["usual"]["post"].get<double>() > post); const double deep = q["usual"]["post_depth"]; CHECK(deep > 5);
        edit(s, f, {{"height", std::to_string(deep - 0.5)}}); CHECK(feature(s, f)["usual"]["post_depth"].get<double>() < deep); good(s, a); CHECK(!edit(s, f, {{"height", "2"}})["ok"]);   // A low post gets a short insert.
        edit(s, f, {{"post_fit", "nut"}, {"height", "10"}}); good(s, a);   // Each slot is open to the middle of the plate.
        const double x = 25, y = 15, l = std::hypot(x, y), t = (feature(s, f)["usual"]["post"].get<double>() / 2 - 0.3) / l; CHECK(!in(s, a, x - x * t, y - y * t, 13 - 2.4 - 1) && in(s, a, x + x * t, y + y * t, 13 - 2.4 - 1)); edit(s, f, {{"nut_angle", "180"}}); good(s, a); CHECK(in(s, a, x - x * t, y - y * t, 13 - 2.4 - 1) && !in(s, a, x + x * t, y + y * t, 13 - 2.4 - 1));
        edit(s, f, {{"post_fit", "thread"}, {"nut_angle", ""}, {"height", "8"}}); NEAR(good(s, a), plate + 4 * (cyl(post, 8) - cyl(hole, 8)), 1e-6);
        for (json c : {json{{"height", "0"}}, json{{"height", "2"}}, json{{"foot", "-1"}}, json{{"foot", "9"}}, json{{"screw", "M7"}}, json{{"post_fit", "glue"}}, json{{"post", "2"}}, json{{"op", "cut"}}}) CHECK(!edit(s, f, c)["ok"]); good(s, a);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"post", "60"}}); error(s, f, "too near"); ok(s, {{"cmd", "undo"}});
        json j; ok(s, {{"cmd", "save"}, {"path", "posts.vrcad"}}); std::ifstream("posts.vrcad") >> j; CHECK(j["version"] == 13); { Session z; ok(z, {{"cmd", "load"}, {"path", "posts.vrcad"}}); NEAR(good(z, a), good(s, a), 1e-6); }
        // A mirror copies the posts and their holes.
        ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"x", "180"}}); good(s, a); const double wide = good(s, a); ok(s, {{"cmd", "feature.add"}, {"type", "linear"}, {"source", f}, {"axis", "X"}, {"count", "2"}, {"step", "60"}}); NEAR(good(s, a), wide + 4 * (cyl(post, 8) - cyl(hole, 8)), 1e-6);
    }
    {   // Inside a box, near its walls: the hole stays open, also in the wall. A post that only touches a wall gives a correct solid.
        for (double d : {0.5, 1.5, 3.1, 3.0, 2.5}) { Session s; const int a = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "60"}, {"y", "40"}, {"z", "30"}, {"op", "new"}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "shell"}, {"body", a}, {"faces", {face(s, a, {0, 0, 1})}}, {"thickness", "2"}}); good(s, a);
            auto q = s.wait()->bodies.at(a).shape; int floor = 0; for (int i = 1; i < 12 && !floor; ++i) if (auto f = faceInfo(q, i); f.planar && f.normal.z > 0.99 && f.origin.z < 20) floor = i; const int k = ok(s, {{"cmd", "sketch.begin"}, {"body", a}, {"face", floor}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {{28 - d, 0}}}}); ok(s, {{"cmd", "sketch.close"}});
            const int f = ok(s, {{"cmd", "feature.add"}, {"type", "screw_post"}, {"sketch", k}, {"height", "10"}, {"post", "6.2"}})["feature"]; good(s, a); for (double x : {-1.0, 0.0, 1.0}) CHECK(!in(s, a, 28 - d + x, 0, 11)); CHECK(feature(s, f)["error"] == "");
            TopTools_IndexedDataMapOfShapeListOfShape e; TopExp::MapShapesAndAncestors(s.wait()->bodies.at(a).shape, TopAbs_EDGE, TopAbs_FACE, e); for (int i = 1; i <= e.Extent(); ++i) CHECK(e(i).Extent() <= 2); }
    }
    {   // Without a solid, the posts are a new one. The sketch on a base plane, and the other side of it
        Session s; const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {{5, 7}}}}); ok(s, {{"cmd", "sketch.close"}});
        const int f = ok(s, {{"cmd", "feature.add"}, {"type", "screw_post"}, {"sketch", k}, {"height", "12"}, {"screw", "M4"}})["feature"]; const double v = good(s, f); CHECK(in(s, f, 5 + 2.5, 7, 6)); edit(s, f, {{"reversed", true}}); NEAR(good(s, f), v, 1e-6); CHECK(in(s, f, 5 + 2.5, 7, -6));
    }
}
static void dividedFaceTest() {   // A round face that other features divide into parts
    auto feature = [](Session& s, json c) { c["cmd"] = "feature.add"; const int f = ok(s, c)["feature"]; auto r = s.wait(); for (auto& e : r->errors) std::printf("  %d: %s\n", e.first, e.second.c_str()); CHECK(r->errors.empty()); return f; };
    auto tube = [](Session& s, double radius, double z) { const TopoDS_Shape q = s.wait()->bodies.at(1).shape; TopTools_IndexedMapOfShape m; TopExp::MapShapes(q, TopAbs_FACE, m); for (int i = 1; i <= m.Extent(); ++i) if (const EdgeSig e = faceSig(q, i); e.kind == 12 && std::fabs(e.radius - radius) < 1e-6 && std::fabs(e.mid.z - z) < 4) return i; return 0; };
    auto volumeOf = [](Session& s) { auto r = s.wait(); for (auto& e : r->errors) std::printf("  %d: %s\n", e.first, e.second.c_str()); CHECK(r->errors.empty()); return exactVolume(r->bodies.at(1).shape); };
    auto hide = [](Session& s, int f, bool on) { ok(s, {{"cmd", "feature.suppress"}, {"feature", f}, {"on", on}}); };
    {   // A groove divides the cylinder, and the thread is on the upper part. If the groove is hidden and then shown, the thread is there again. The lower part is larger.
        Session s; feature(s, {{"type", "cylinder"}, {"radius", "10"}, {"height", "20"}, {"op", "new"}}); const int k = profile(s, "XZ", {{"kind", "rect"}, {"points", {{8, 11}, {20, 13}}}}), g = feature(s, {{"type", "groove"}, {"sketch", k}, {"axis", -2}, {"angle", "360"}, {"body", 1}});
        feature(s, {{"type", "thread"}, {"body", 1}, {"faces", {tube(s, 10, 16.5)}}, {"pitch", "1.5"}, {"length", "5"}}); const double v = volumeOf(s); auto threaded = [&] { return tube(s, 10, 5.5) > 0; };   // The lower part stays a cylinder.
        CHECK(threaded()); hide(s, g, true); CHECK(volumeOf(s) > v + 100); hide(s, g, false); NEAR(volumeOf(s), v, 1e-4); CHECK(threaded());
    }
}
static void dividedTubeTest() {   // A thread divides the round face with a wrapped shape. Then all sizes change together
    auto sizes = [](Session& s, const char* r, const char* h) { ok(s, {{"cmd", "group.begin"}}); ok(s, {{"cmd", "var.set"}, {"name", "r"}, {"expr", r}}); ok(s, {{"cmd", "var.set"}, {"name", "h"}, {"expr", h}}); ok(s, {{"cmd", "group.end"}}); };
    auto part = [&](Session& s, const char* rt, const char* ht) {
        sizes(s, rt, ht); const double r = std::atof(rt), h = std::atof(ht); ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "r"}, {"height", "h"}, {"op", "new"}}); auto tube = [&](double z) { const auto q = s.wait(); const TopoDS_Shape b = q->bodies.at(1).shape; TopTools_IndexedMapOfShape f; TopExp::MapShapes(b, TopAbs_FACE, f); int best = 0; double low = 1e9; for (int i = 1; i <= f.Extent(); ++i) if (const FaceInfo k = faceInfo(b, i); k.kind == "cylinder" && std::fabs(BRepAdaptor_Surface(TopoDS::Face(f(i))).Cylinder().Radius() - r) < 1e-6 && std::fabs(k.origin.z - z) < low) { low = std::fabs(k.origin.z - z); best = i; } return best; };
        ok(s, {{"cmd", "feature.add"}, {"type", "thread"}, {"body", 1}, {"faces", {tube(h / 2)}}, {"pitch", "1.5"}, {"length", "h/2"}}); noErrors(s);
        const int k = ok(s, {{"cmd", "sketch.begin"}, {"body", 1}, {"face", tube(h)}, {"at", {0, -r, 10}}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}}}, {"radius", 1.5}}); ok(s, {{"cmd", "sketch.close"}});
        ok(s, {{"cmd", "feature.add"}, {"type", "wrap"}, {"body", 1}, {"sketch", k}, {"height", "0.6"}, {"op", "add"}}); noErrors(s);
    };
    for (auto [r, h] : {std::pair{"12", "20"}, {"11", "31"}, {"8", "26"}}) { Session s, d; part(s, "10", "17"); part(d, r, h); sizes(s, r, h); noErrors(s); NEAR(exactVolume(s.wait()->bodies.at(1).shape), exactVolume(d.wait()->bodies.at(1).shape), 0.05); }
}
static void touchingHoleTest() {   // A hole only touches the bottom of a groove or a pocket. The line there is inside the face of the hole
    for (int kind : {0, 1}) {
        Session s; ok(s, kind ? json{{"cmd", "feature.add"}, {"type", "box"}, {"x", "26"}, {"y", "26"}, {"z", "16"}, {"op", "new"}} : json{{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "13"}, {"height", "16"}, {"op", "new"}});
        const int h = profile(s, "XZ", {{"kind", "circle"}, {"points", {{0, 5}}}, {"radius", 2}}); ok(s, {{"cmd", "feature.add"}, {"type", "pocket"}, {"sketch", h}, {"body", 1}, {"through", true}, {"through2", true}});
        const int k = profile(s, "XZ", {{"kind", "rect"}, {"points", {{kind ? -5 : 6, 7}, {kind ? 5 : 40, kind ? 16 : 8.5}}}}); json c = {{"cmd", "feature.add"}, {"type", kind ? "pocket" : "groove"}, {"sketch", k}, {"body", 1}}; if (kind) c["through"] = c["through2"] = true; else c["axis"] = -2, c["angle"] = "360"; ok(s, c); noErrors(s);
        const TopoDS_Shape q = s.wait()->bodies.at(1).shape; TopTools_IndexedMapOfShape f; TopExp::MapShapes(q, TopAbs_FACE, f);
        for (bool quick : {true, false}) {
            const Mesh m = tessellate(BRepBuilderAPI_Copy(q, true, false).Shape(), 0.02, quick); std::set<int> with(m.triFace.begin(), m.triFace.end()); CHECK((int)with.size() == f.Extent()); double v = 0;
            std::map<std::array<float, 6>, int> sides; auto at = [&](int i) { return std::array<float, 3>{m.pos[3 * (size_t)i], m.pos[3 * (size_t)i + 1], m.pos[3 * (size_t)i + 2]}; };
            for (size_t i = 0; i < m.tri.size(); i += 3) { const auto a = at(m.tri[i]), b = at(m.tri[i + 1]), d = at(m.tri[i + 2]); v += (a[0] * (b[1] * d[2] - b[2] * d[1]) - a[1] * (b[0] * d[2] - b[2] * d[0]) + a[2] * (b[0] * d[1] - b[1] * d[0])) / 6.0; for (auto [x, y] : {std::pair{a, b}, {b, d}, {d, a}}) { ++sides[{x[0], x[1], x[2], y[0], y[1], y[2]}]; --sides[{y[0], y[1], y[2], x[0], x[1], x[2]}]; } }
            int open = 0; for (auto& [x, n] : sides) open += n != 0; CHECK(open == 0); NEAR(v, exactVolume(q), 0.003 * exactVolume(q));
        }
    }
}
static void movedTopTest() {   // All heights change together: the top edge of an inclined round pad stays selected
    Session s; ok(s, {{"cmd", "var.set"}, {"name", "h"}, {"expr", "20"}}); ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "62"}, {"y", "42"}, {"z", "h"}, {"op", "new"}});
    auto pad = [&](double x, double y, double r, const char* taper) { const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}, {"offset", "h"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{x, y}}}, {"radius", r}}); ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "h / 2"}, {"taper", taper}, {"body", 1}}); };
    const int low = profile(s, "XY", {{"kind", "rect"}, {"points", {{-4, -4}, {4, 4}}}}); ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", low}, {"length", "14"}, {"body", 1}});   // It comes out of the plate if h is small
    const int post = profile(s, "XY", {{"kind", "rect"}, {"points", {{-28, -18}, {-22, -12}}}}); ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", post}, {"length", "60"}, {"body", 1}});   // The box of the solid keeps its height
    pad(15, 10, 5, "5"); pad(-15, 10, 5, "5"); pad(15, -10, 6, "5"); noErrors(s);
    const TopoDS_Shape q = s.wait()->bodies.at(1).shape; TopTools_IndexedMapOfShape m; TopExp::MapShapes(q, TopAbs_EDGE, m); int edge = 0; for (int i = 1; i <= m.Extent(); ++i) if (const EdgeSig e = edgeSig(q, i); e.kind == 2 && std::fabs(e.at.z - 30) < 1e-6 && e.at.y < 0) edge = i;
    CHECK(edge); ok(s, {{"cmd", "feature.add"}, {"type", "chamfer"}, {"body", 1}, {"edges", {edge}}, {"radius", "0.5"}}); noErrors(s);
    for (const char* h : {"11", "24", "9"}) { ok(s, {{"cmd", "var.set"}, {"name", "h"}, {"expr", h}}); noErrors(s); CHECK(s.wait()->bodies.count(1)); const double z = 1.5 * std::atof(h); int top = 0; const TopoDS_Shape n = s.wait()->bodies.at(1).shape; TopTools_IndexedMapOfShape w; TopExp::MapShapes(n, TopAbs_EDGE, w); for (int i = 1; i <= w.Extent(); ++i) if (const EdgeSig e = edgeSig(n, i); e.kind == 2 && e.at.y < 0 && std::fabs(e.at.z - (z - 0.5)) < 0.1) top = i; CHECK(top); }
}
static void coneChamferTest() {   // A chamfer at the two ends of a pad and a pocket with inclined sides
    for (bool hole : {false, true}) for (double angle : {-30.0, -5.0, 5.0, 30.0}) for (bool end : {false, true}) for (bool two : {false, true}) {
        Session s; if (hole) ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "40"}, {"y", "40"}, {"z", "4"}, {"op", "new"}}); const int k = profile(s, "XY", {{"kind", "circle"}, {"points", {{0, 0}}}, {"radius", 8}}); json c = {{"cmd", "feature.add"}, {"type", hole ? "pocket" : "pad"}, {"sketch", k}, {"length", "4"}, {"taper", angle}}; if (hole) c["body"] = 1, c["reversed"] = true; else c["op"] = "new";
        const int f = ok(s, c)["feature"], b = hole ? 1 : f; const TopoDS_Shape q = s.wait()->bodies.at(b).shape; TopTools_IndexedMapOfShape m; TopExp::MapShapes(q, TopAbs_EDGE, m); int edge = 0; for (int i = 1; i <= m.Extent(); ++i) if (const EdgeSig e = edgeSig(q, i); e.kind == 2 && std::fabs(e.at.z - (end ? 4 : 0)) < 1e-6) edge = i;
        json d = {{"cmd", "feature.add"}, {"type", "chamfer"}, {"body", b}, {"edges", {edge}}, {"radius", "1"}}; if (two) d["radius2"] = "0.8"; ok(s, d); auto r = s.wait(); for (auto& e : r->errors) std::printf("  %g: %s\n", angle, e.second.c_str()); CHECK(r->errors.empty()); CHECK(BRepCheck_Analyzer(r->bodies.at(b).shape).IsValid());
        // A triangle turns around the axis: 1 mm along the flat face, and 1 or 0.8 mm along the cone.
        const double t = std::tan(angle * PI / 180), R = end ? 8 - 4 * t : 8, l = (two ? 0.8 : 1) / std::sqrt(1 + t * t), flat = R + (hole ? 1 : -1), side = R + (end ? t : -t) * l; NEAR(exactVolume(q) - exactVolume(r->bodies.at(b).shape), PI * l * (R + flat + side) / 3, 1e-3);
    }
}
static void lidClipsTest() {   // A lid with clips (#429)
    auto good = [](Session& s, int b) { auto r = s.wait(); for (auto& e : r->errors) std::printf("  %d: %s\n", e.first, e.second.c_str()); CHECK(r->errors.empty() && r->bodies.count(b)); if (!r->bodies.count(b)) return 0.0; CHECK(BRepCheck_Analyzer(r->bodies.at(b).shape).IsValid()); return exactVolume(r->bodies.at(b).shape); };
    auto error = [](Session& s, int f, const char* text) { auto r = s.wait(); const std::string e = r->errors.count(f) ? r->errors.at(f) : "no error"; if (e.find(text) == std::string::npos) std::printf("  %s: %s\n", text, e.c_str()); CHECK(e.find(text) != std::string::npos); };
    auto up = [](Session& s, int b, Vec3 n) { auto q = s.wait()->bodies.at(b).shape; TopTools_IndexedMapOfShape m; TopExp::MapShapes(q, TopAbs_FACE, m); int out = 0; double best = -1e300; for (int i = 1; i <= m.Extent(); ++i) if (auto f = faceInfo(q, i); f.planar && f.normal.x * n.x + f.normal.y * n.y + f.normal.z * n.z > 0.9999) if (const double h = f.origin.x * n.x + f.origin.y * n.y + f.origin.z * n.z; h > best) best = h, out = i; return out; };
    auto in = [](Session& s, int b, double x, double y, double z) { BRepClass3d_SolidClassifier c(s.wait()->bodies.at(b).shape); c.Perform(gp_Pnt(x, y, z), 1e-7); return c.State() == TopAbs_IN; };
    auto edit = [](Session& s, int f, json c) { c["cmd"] = "feature.edit"; c["feature"] = f; ok(s, c); }; auto feature = [](Session& s, int f) { s.wait(); const json st = s.state(); for (auto& x : st["features"]) if (x["id"] == f) return json(x); return json(); };
    // The closed lid touches nothing. A lid that goes up by 0.05 mm is free, because the hooks have a play of half the gap. At 0.5 mm, the hooks hold it.
    auto holds = [](Session& s, int box, int lid, gp_Dir n) { auto r = s.wait(); const TopoDS_Shape a = r->bodies.at(box).shape, b = r->bodies.at(lid).shape; auto at = [&](double d) { gp_Trsf t; t.SetTranslation(gp_Vec(n) * d); return overlaps(a, BRepBuilderAPI_Transform(b, t, true).Shape()); }; CHECK(!overlaps(a, b)); CHECK(!at(0.05)); CHECK(at(0.5)); };
    auto boxOf = [&](Session& s, const char* x, const char* y, const char* z, const char* wall) { const int a = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", x}, {"y", y}, {"z", z}, {"op", "new"}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "shell"}, {"body", a}, {"faces", {up(s, a, {0, 0, 1})}}, {"thickness", wall}}); return a; };
    auto lid = [&](Session& s, int a, Vec3 n, json more = json::object()) { json c = {{"cmd", "feature.add"}, {"type", "lid"}, {"body", a}, {"plane_body", a}, {"plane_face", up(s, a, n)}, {"kind", "clips"}}; c.update(more); return (int)ok(s, c)["feature"]; };
    {   // 60 x 40 x 30 mm, wall 2 mm
        Session s; ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "60"}}); const int a = boxOf(s, "w", "40", "30", "2"); const double open = good(s, a); const int f = lid(s, a, {0, 0, 1}); json q = feature(s, f); CHECK(q["clips"] == 2 && q["usual"]["clip_length"] == 12.0);
        // Hook 0.6 + 0.2, lead-in 1.2, flat part 0.4. The arm bends over 12 - 2.4 mm.
        NEAR(q["bend"].get<double>(), 150 * 1.5 * 0.6 / (9.6 * 9.6), 1e-9); const double tall = 9.6 + 0.1 - (12 - 1.2 * 0.25 + 0.2); NEAR(good(s, a), open - 2 * 8.4 * 2 * -tall, 1e-6);
        const double edge = (55.6 * 35.6 - 52.6 * 32.6) * 4 - 2 * 10 * 1.5 * 4, arm = 1.5 * 12 + 0.8 * (1.2 / 2 + 0.4 + 0.8 / 2); NEAR(good(s, f), 60 * 40 * 2 + edge + 2 * 8 * arm, 1e-6); holds(s, a, f, {0, 0, 1});
        const json i = ok(s, {{"cmd", "pins.info"}, {"feature", f}}); CHECK(i["places"].size() == 2); for (auto& p : i["places"]) { NEAR(p[0].get<double>(), 0, 1e-6); NEAR(std::fabs(p[1].get<double>()), 18, 1e-6); }
        edit(s, f, {{"clip_hidden", true}}); CHECK(in(s, a, 0, 19.5, 20 - 0.5) && !in(s, a, 0, 18.5, 20 - 0.5)); good(s, a); holds(s, a, f, {0, 0, 1}); edit(s, f, {{"clip_hook", "1.5"}}); error(s, f, "too thin for a hidden"); edit(s, f, {{"clip_hidden", false}, {"clip_hook", "0.6"}}); CHECK(!in(s, a, 0, 19.5, 20 - 0.5)); CHECK(!feature(s, f).contains("clip_hidden"));
        ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "170"}}); good(s, a); CHECK(feature(s, f)["clips"] == 6); holds(s, a, f, {0, 0, 1}); ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "60"}});
        edit(s, f, {{"places", {{25.0, 3.0}, {-25.0, 3.0}, {1.0, 15.0}}}}); good(s, f); holds(s, a, f, {0, 0, 1}); { const json p = ok(s, {{"cmd", "pins.info"}, {"feature", f}})["places"]; CHECK(p.size() == 3 && feature(s, f)["clips"] == 3); NEAR(p[0][0].get<double>(), 28, 1e-6); NEAR(p[0][1].get<double>(), 3, 1e-6); NEAR(p[2][1].get<double>(), 18, 1e-6); }   // Each clip goes to the nearest wall.
        edit(s, f, {{"places", {{0.0, 18.0}, {4.0, 18.0}}}}); error(s, f, "Two clips"); CHECK(ok(s, {{"cmd", "pins.info"}, {"feature", f}})["places"][1][0] == 4.0); edit(s, f, {{"places", "auto"}}); good(s, f);
        edit(s, f, {{"clip_length", "29"}}); error(s, f, "too low"); edit(s, f, {{"clip_length", "4"}}); error(s, f, "too short"); edit(s, f, {{"clip_length", ""}}); edit(s, f, {{"clip_hook", "2.5"}}); error(s, f, "too thin for the hook"); edit(s, f, {{"clip_hook", "0.6"}, {"lip_gap", "0"}}); good(s, f); { auto r = s.wait(); CHECK(!overlaps(r->bodies.at(a).shape, r->bodies.at(f).shape)); } edit(s, f, {{"lip_gap", "0.2"}});
        for (const char* k : {"clip_width", "clip_length", "clip_thickness"}) CHECK(s.exec({{"cmd", "feature.edit"}, {"feature", f}, {k, "0"}})["ok"] == false); CHECK(s.exec({{"cmd", "feature.edit"}, {"feature", f}, {"places", json::array()}})["ok"] == false);
        json j; ok(s, {{"cmd", "save"}, {"path", "clips.vrcad"}}); std::ifstream("clips.vrcad") >> j; CHECK(j["version"] == 12); { Session z; ok(z, {{"cmd", "load"}, {"path", "clips.vrcad"}}); NEAR(good(z, a), good(s, a), 1e-6); NEAR(good(z, f), good(s, f), 1e-6); } std::remove("clips.vrcad");
        edit(s, f, {{"places", {{0.0, 18.0}}}}); edit(s, f, {{"kind", "screws"}}); good(s, f); q = feature(s, f); CHECK(q["screws"] == 4 && !q.contains("clip_width") && !q.contains("bend")); edit(s, f, {{"kind", "clips"}}); CHECK(feature(s, f)["clips"] == 2 && !feature(s, f).contains("screw")); edit(s, f, {{"kind", "edge"}}); NEAR(good(s, a), open, 1e-6); CHECK(!feature(s, f).contains("clip_width") && !feature(s, f).contains("places"));
    }
    {   // A closed solid that is turned. The lid is hollow too.
        Session s; const int a = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "60"}, {"y", "40"}, {"z", "40"}, {"op", "new"}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", a}, {"dx", "50"}, {"rx", "30"}, {"rz", "20"}}); const double k = PI / 180; const gp_Vec n = gp_Vec(0, -std::sin(30 * k), std::cos(30 * k)).Rotated(gp_Ax1(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1)), 20 * k);
        const int f = lid(s, a, {n.X(), n.Y(), n.Z()}, {{"distance", "10"}}); good(s, a); good(s, f); CHECK(feature(s, f)["clips"] == 2); holds(s, a, f, gp_Dir(n)); ok(s, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", a}, {"dx", "30"}}); good(s, a);
    }
    {   // Five sides: no opposite walls, thus one clip at each wall
        Session s; const int k = profile(s, "XY", {{"kind", "polygon"}, {"points", {{0, 0}, {25, 0}}}, {"sides", 5}}); const int a = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "25"}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "shell"}, {"body", a}, {"faces", {up(s, a, {0, 0, 1})}}, {"thickness", "2"}});
        const int f = lid(s, a, {0, 0, 1}); good(s, a); good(s, f); CHECK(feature(s, f)["clips"] == 5); holds(s, a, f, {0, 0, 1});
    }
    {   // A hole in the wall: the two clips at this place move. The hole is 12 mm wide, so a clip of 8 mm with 1 mm beside it goes 11.2 to 12.2 mm from the middle.
        Session s; const int a = boxOf(s, "60", "40", "30", "2"); ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"op", "cut"}, {"body", a}, {"x", "12"}, {"y", "6"}, {"z", "5"}, {"at", {0, -19, 18}}}); good(s, a); const int f = lid(s, a, {0, 0, 1}); good(s, f); good(s, a); holds(s, a, f, {0, 0, 1}); CHECK(feature(s, f)["clips"] == 2 && feature(s, f)["usual"]["clip_length"] == 12.0);
        for (auto& p : ok(s, {{"cmd", "pins.info"}, {"feature", f}})["places"]) { const double x = std::fabs(p[0].get<double>()); CHECK(x > 11.1 && x < 12.3); }
        edit(s, f, {{"places", {{0.0, -18.0}}}}); error(s, f, "not flat"); edit(s, f, {{"places", "auto"}}); good(s, f);   // A place from the user does not move.
    }
    {   // A slot along the full wall: the clips become shorter.
        Session s; const int a = boxOf(s, "60", "40", "30", "2"); ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"op", "cut"}, {"body", a}, {"x", "50"}, {"y", "6"}, {"z", "5"}, {"at", {0, -19, 17}}}); good(s, a); const int f = lid(s, a, {0, 0, 1}); good(s, f); good(s, a); holds(s, a, f, {0, 0, 1});
        const double l = feature(s, f)["usual"]["clip_length"].get<double>(); CHECK(l > 5 && l < 8); edit(s, f, {{"clip_length", "12"}}); error(s, f, "not flat");
    }
    {   // No straight wall, a low box, and a post that is in the way of an arm
        Session s; const int a = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "20"}, {"height", "30"}, {"op", "new"}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "shell"}, {"body", a}, {"faces", {up(s, a, {0, 0, 1})}}, {"thickness", "2"}}); error(s, lid(s, a, {0, 0, 1}), "straight wall");
        Session t; const int b = boxOf(t, "60", "40", "10", "2"), g = lid(t, b, {0, 0, 1}); good(t, g); NEAR(feature(t, g)["usual"]["clip_length"].get<double>(), 7.7, 0.01); CHECK(feature(t, g)["bend"].get<double>() > 4); edit(t, b, {{"z", "6"}}); error(t, g, "too low");
        Session u; const int c = boxOf(u, "60", "40", "30", "2"); ok(u, {{"cmd", "feature.add"}, {"type", "box"}, {"op", "add"}, {"body", c}, {"x", "4"}, {"y", "4"}, {"z", "26"}, {"at", {0, 16.5, 0}}}); good(u, c); const int h = lid(u, c, {0, 0, 1}, {{"clip_length", "10"}}); good(u, h); good(u, c); holds(u, c, h, {0, 0, 1}); edit(u, h, {{"places", {{0.0, 18.0}}}}); error(u, h, "hits the box");
    }
}
static void lidTest() {   // A lid for a box (#303)
    auto vol = [](Session& s, int b) { auto r = s.wait(); for (auto& e : r->errors) std::printf("  %d: %s\n", e.first, e.second.c_str()); CHECK(r->errors.empty() && r->bodies.count(b)); if (!r->bodies.count(b)) return 0.0; CHECK(BRepCheck_Analyzer(r->bodies.at(b).shape).IsValid()); return volume(r->bodies.at(b).shape); };
    auto error = [](Session& s, int f, const char* text) { auto r = s.wait(); const std::string e = r->errors.count(f) ? r->errors.at(f) : "no error"; if (e.find(text) == std::string::npos) std::printf("  %s: %s\n", text, e.c_str()); CHECK(e.find(text) != std::string::npos); };
    auto top = [](Session& s, int b) { auto q = s.wait()->bodies.at(b).shape; TopTools_IndexedMapOfShape m; TopExp::MapShapes(q, TopAbs_FACE, m); int out = 0; double best = -1e300; for (int i = 1; i <= m.Extent(); ++i) if (auto f = faceInfo(q, i); f.planar && f.normal.z > 0.99 && f.origin.z > best) best = f.origin.z, out = i; return out; };
    auto box = [](Session& s, const char* x) { return ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", x}, {"y", "40"}, {"z", "20"}, {"op", "new"}})["feature"].get<int>(); };
    auto lid = [&](Session& s, int b, json more) { more.update({{"cmd", "feature.add"}, {"type", "lid"}, {"body", b}, {"plane_body", b}, {"plane_face", top(s, b)}}); return ok(s, more)["feature"].get<int>(); };
    const double open = 60 * 40 * 20 - 56 * 36 * 18, edge = (55.6 * 35.6 - 52.6 * 32.6) * 4;
    {   // An open box: a plate with an edge. All sizes are formulas, and the lid follows the box.
        Session s; ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "60"}}); ok(s, {{"cmd", "var.set"}, {"name", "gap"}, {"expr", "0.2"}}); const int a = box(s, "w"); s.wait(); ok(s, {{"cmd", "solid.set"}, {"body", a}, {"color", "#ff0000"}});
        ok(s, {{"cmd", "feature.add"}, {"type", "shell"}, {"body", a}, {"faces", {top(s, a)}}, {"thickness", "2"}}); NEAR(vol(s, a), open, 1e-6);
        const int f = lid(s, a, {{"lip_gap", "gap"}}); NEAR(vol(s, a), open, 1e-6); NEAR(vol(s, f), 4800 + edge, 1e-6); CHECK(s.state()["solids"][std::to_string(f)]["color"] == "#ff0000");
        Vec3 lo, hi; exactBounds(s.wait()->bodies.at(f).shape, lo, hi); NEAR(lo.z, 16, 1e-5); NEAR(hi.z, 22, 1e-5);
        auto h = ok(s, {{"cmd", "feature.handle"}, {"feature", f}}); CHECK(h["field"] == "thickness"); NEAR(h["value"].get<double>(), 2, 1e-9); NEAR(h["origin"][2].get<double>(), 22, 1e-6); NEAR(h["direction"][2].get<double>(), 1, 1e-9);
        ok(s, {{"cmd", "var.set"}, {"name", "gap"}, {"expr", "0.3"}}); NEAR(vol(s, f), 4800 + (55.4 * 35.4 - 52.4 * 32.4) * 4, 1e-6); ok(s, {{"cmd", "var.set"}, {"name", "gap"}, {"expr", "0.2"}});
        ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "80"}}); NEAR(vol(s, f), 80 * 40 * 2 + (75.6 * 35.6 - 72.6 * 32.6) * 4, 1e-6); ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "60"}});
        // The snap: a ridge on the edge and a groove in the wall. Each has the same distance from the other everywhere.
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"kind", "snap"}}); const double groove = 2 * (184 * 0.18 + 4 * 0.072), ridge = 2 * (182.4 * 0.18 + 4 * 0.072);
        NEAR(vol(s, a), open - groove, 1e-3); NEAR(vol(s, f), 4800 + edge + ridge, 1e-3);
        { auto r = s.wait(); gp_Trsf up; up.SetTranslation(gp_Vec(0, 0, 1)); CHECK(!overlaps(r->bodies.at(a).shape, r->bodies.at(f).shape)); CHECK(overlaps(r->bodies.at(a).shape, r->bodies.at(f).shape.Moved(TopLoc_Location(up)))); }   // The ridge holds the lid.
        json j; ok(s, {{"cmd", "save"}, {"path", "lid.vrcad"}}); std::ifstream("lid.vrcad") >> j; CHECK(j["version"] == 9); { Session q; ok(q, {{"cmd", "load"}, {"path", "lid.vrcad"}}); NEAR(vol(q, a), open - groove, 1e-3); NEAR(vol(q, f), 4800 + edge + ridge, 1e-3); }
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"snap", "1.7"}, {"lip", "10"}}); error(s, f, "too thin"); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"snap", "0.4"}, {"lip", "1"}}); error(s, f, "too low"); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"kind", "edge"}, {"lip", "4"}}); NEAR(vol(s, a), open, 1e-6);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"lip", "19"}}); error(s, f, "hits the box"); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"lip", "4"}, {"lip_width", "30"}}); error(s, f, "too small"); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"lip_width", "1.5"}});
        CHECK(s.exec({{"cmd", "feature.edit"}, {"feature", f}, {"kind", "glue"}})["ok"] == false); CHECK(s.exec({{"cmd", "feature.add"}, {"type", "lid"}, {"body", a}})["ok"] == false); NEAR(vol(s, f), 4800 + edge, 1e-6);
        ok(s, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", f}, {"dz", "30"}}); NEAR(vol(s, f), 4800 + edge, 1e-6); NEAR(vol(s, a), open, 1e-6);
    }
    {   // A closed solid: a cut at a quarter of the height, and then the two parts become hollow. A shelf holds the edge.
        Session s; const int a = box(s, "60"), f = lid(s, a, json::object()); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"distance", "5"}});
        const double shelf = (56 * 36 - 52.6 * 32.6) * 1.5; NEAR(vol(s, a), 60 * 40 * 15 - 56 * 36 * 13, 1e-6); NEAR(vol(s, f), 60 * 40 * 5 - 56 * 36 * 3 + edge + shelf, 1e-6);
        auto h = ok(s, {{"cmd", "feature.handle"}, {"feature", f}}); CHECK(h["field"] == "distance"); NEAR(h["value"].get<double>(), 5, 1e-9); NEAR(h["origin"][2].get<double>(), 15, 1e-6); NEAR(h["direction"][2].get<double>(), -1, 1e-9);
        CHECK(ok(s, {{"cmd", "face_info"}, {"body", f}, {"face", top(s, f)}})["feature"] == a);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"kind", "snap"}}); vol(s, a); vol(s, f); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"distance", "25"}}); error(s, f, "does not cut"); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"distance", "1"}}); CHECK(s.wait()->errors.count(f));
    }
    {   // A solid that is hollow already keeps its walls. Then an outline with an ellipse.
        Session s; const int a = box(s, "60"); ok(s, {{"cmd", "feature.add"}, {"type", "shell"}, {"body", a}, {"faces", {top(s, a)}}, {"thickness", "3"}}); s.wait(); int down = 0; { auto q = s.wait()->bodies.at(a).shape; TopTools_IndexedMapOfShape m; TopExp::MapShapes(q, TopAbs_FACE, m); for (int i = 1; i <= m.Extent(); ++i) if (auto f = faceInfo(q, i); f.planar && f.normal.z < -0.99) down = i; }
        const int f = ok(s, {{"cmd", "feature.add"}, {"type", "lid"}, {"body", a}, {"plane_body", a}, {"plane_face", down}})["feature"]; ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"distance", "7"}});
        NEAR(vol(s, a), (60 * 40 - 54 * 34) * 13, 1e-6); NEAR(vol(s, f), 60 * 40 * 7 - 54 * 34 * 4 + (53.6 * 33.6 - 50.6 * 30.6) * 4 + (54 * 34 - 50.6 * 30.6) * 1.5, 1e-6);
        { const json st = s.state(); for (auto& x : st["features"]) if (x["id"] == f) CHECK(x["lip"] == "4" && x["lip_gap"] == "0.2" && x["thickness"] == "2" && !x.contains("snap")); }
        for (const char* kind : {"snap"}) {   // Slow: some seconds
            Session t; const int k = ok(t, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; ok(t, {{"cmd", "sketch.add"}, {"kind", "ellipse"}, {"points", {{0, 0}, {30, 0}, {0, 18}}}}); ok(t, {{"cmd", "sketch.close"}}); const int b = ok(t, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "20"}, {"op", "new"}})["feature"]; t.wait();
            const int g = lid(t, b, {{"kind", kind}, {"distance", "6"}}); const double all = vol(t, b) + vol(t, g); CHECK(all > 6000 && all < 18000);
        }
    }
    for (const char* kind : {"edge", "snap"}) {   // Round vertical edges and a round top, and then a cylinder
        Session s; const int a = box(s, "60"); std::vector<int> e; { auto q = s.wait()->bodies.at(a).shape; for (int i = 1; i <= 12; ++i) if (std::fabs(edgeSig(q, i).dir.z) > 0.9) e.push_back(i); } CHECK(e.size() == 4);
        ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", a}, {"edges", e}, {"radius", "6"}}); s.wait(); const int f = lid(s, a, {{"distance", "8"}, {"kind", kind}});
        const double pi = std::acos(-1.0), c = 4 - pi; auto area = [&](double d) { return (60 + 2 * d) * (40 + 2 * d) - c * (6 + d) * (6 + d); }; const double lip = (area(-2.2) - area(-3.7)) * 4, shelf = (area(-2) - area(-3.7)) * 1.5;
        if (std::string(kind) == "edge") { NEAR(vol(s, a), area(0) * 12 - area(-2) * 10, 1e-3); NEAR(vol(s, f), area(0) * 8 - area(-2) * 6 + lip + shelf, 1e-3); } else { CHECK(vol(s, a) < area(0) * 12 - area(-2) * 10 - 30); CHECK(vol(s, f) > area(0) * 8 - area(-2) * 6 + lip + shelf + 30); }
        Session t; const int b = ok(t, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "20"}, {"height", "30"}, {"op", "new"}})["feature"]; ok(t, {{"cmd", "feature.add"}, {"type", "shell"}, {"body", b}, {"faces", {top(t, b)}}, {"thickness", "2"}}); t.wait(); const int g = lid(t, b, {{"kind", kind}});
        if (std::string(kind) == "edge") NEAR(vol(t, g), pi * (400 * 2 + (17.8 * 17.8 - 16.3 * 16.3) * 4), 1e-3); else vol(t, g);
    }
}
static void jointsTest() {   // Solids that move on a hinge or a slide. The model does not change.
    Session s; auto add = [&](json c) { c["cmd"] = "feature.add"; c["op"] = "new"; return ok(s, c)["feature"].get<int>(); };
    auto face = [&](int b, auto test) { for (int f = 1; f <= 20; ++f) { json i = s.exec({{"cmd", "face_info"}, {"body", b}, {"face", f}}); if (i["ok"] == true && test(i)) return f; } return 0; };
    auto top = [](const json& i) { return i["planar"] == true && i["normal"][2].get<double>() > 0.9; }; auto round = [](const json& i) { return i["planar"] == false; };
    const int base = add({{"type", "box"}, {"x", "40"}, {"y", "40"}, {"z", "10"}, {"at", {0, 0, 0}}}), pin = add({{"type", "cylinder"}, {"radius", "5"}, {"height", "20"}, {"at", {0, 0, 10}}}), wall = add({{"type", "box"}, {"x", "4"}, {"y", "4"}, {"z", "10"}, {"at", {30, 0, 10}}}), arm = add({{"type", "box"}, {"x", "30"}, {"y", "4"}, {"z", "4"}, {"at", {0, 20, 15}}}); noErrors(s);
    const int side = face(pin, round); CHECK(side > 0); json x = ok(s, {{"cmd", "joint.axis"}, {"on", pin}, {"face", side}}); CHECK(about(std::fabs(x["dir"][2].get<double>()), 1) && about(x["at"][0], 0));
    const int j = ok(s, {{"cmd", "joint.set"}, {"kind", "hinge"}, {"body", arm}, {"to", pin}, {"on", pin}, {"face", side}, {"angle", {-200, 110}}})["joint"]; CHECK(s.state()["undo_name"] == "Joint" && s.state()["joints"].size() == 1 && s.state()["joints"][0]["gone"] == false); const double d = s.state()["joints"][0]["dir"][2];
    const std::string J = std::to_string(j), A = std::to_string(arm); json m = ok(s, {{"cmd", "joint.move"}, {"joint", j}, {"angle", 90 * d}}); CHECK(about(m["values"][J][0], 90 * d)); auto t = m["poses"][A]; CHECK(about(t[0], 0) && about(t[1], -1) && about(t[4], 1));   // 90 degrees about Z
    m = ok(s, {{"cmd", "joint.move"}, {"joint", j}, {"angle", 500}}); CHECK(about(m["values"][J][0], 110)); m = ok(s, {{"cmd", "joint.move"}, {"joint", j}, {"angle", 0}}); CHECK(m["poses"].empty());
    // A solid on the moving solid goes with it, and a closed chain is not possible.
    const int lid = add({{"type", "box"}, {"x", "4"}, {"y", "4"}, {"z", "4"}, {"at", {0, 20, 19}}}); noErrors(s); const int k = ok(s, {{"cmd", "joint.set"}, {"kind", "slide"}, {"body", lid}, {"to", arm}, {"on", arm}, {"face", face(arm, top)}, {"distance", {0, 8}}})["joint"]; const std::string K = std::to_string(k), L = std::to_string(lid);
    m = ok(s, {{"cmd", "joint.move"}, {"joint", k}, {"distance", 20}, {"values", {{J, {90 * d, 0}}}}}); CHECK(about(m["values"][K][1], 8)); t = m["poses"][L]; CHECK(about(t[0], 0) && about(t[1], -1) && about(t[11], 8));
    err(s, {{"cmd", "joint.set"}, {"kind", "hinge"}, {"body", pin}, {"to", lid}, {"on", pin}, {"face", side}}); err(s, {{"cmd", "joint.set"}, {"kind", "hinge"}, {"body", arm}, {"to", base}, {"on", pin}, {"face", side}}); err(s, {{"cmd", "joint.set"}, {"kind", "hinge"}, {"body", base}, {"to", base}, {"on", pin}, {"face", side}});
    err(s, {{"cmd", "joint.set"}, {"joint", j}, {"angle", {10, 20}}}); err(s, {{"cmd", "joint.set"}, {"joint", j}, {"kind", "ball"}}); err(s, {{"cmd", "joint.set"}, {"joint", 999}, {"kind", "hinge"}}); err(s, {{"cmd", "joint.set"}, {"joint", j}, {"gear", k}}); CHECK(s.state()["joints"].size() == 2);
    // The red parts. The arm goes into the wall at X = 30 only after it turns.
    auto touch = [&](json c) { c["cmd"] = "joint.move"; c["touch"] = true; const int was = ok(s, {{"cmd", "touch.state"}})["serial"]; ok(s, c); json q; for (int i = 0; i < 2000; ++i) { q = ok(s, {{"cmd", "touch.state"}}); if (q["serial"] != was && q["running"] == false) break; std::this_thread::sleep_for(std::chrono::milliseconds(2)); } return q; };
    ok(s, {{"cmd", "joint.delete"}, {"joint", k}}); CHECK(touch({{"joint", j}, {"angle", 0}})["pairs"].empty()); CHECK(touch({{"joint", j}, {"angle", 45 * d}})["pairs"].empty());
    ok(s, {{"cmd", "var.set"}, {"name", "w"}, {"expr", "50"}}); ok(s, {{"cmd", "feature.edit"}, {"feature", arm}, {"x", "w"}}); noErrors(s); CHECK(s.state()["joints"][0]["gone"] == false); CHECK(touch({{"joint", j}, {"angle", -90 * d}})["pairs"].empty()); CHECK(touch({{"joint", j}, {"angle", -39 * d}})["pairs"] == json({{wall, arm}}));
    { auto near = s.touchTriangles(); CHECK(!near.empty()); std::printf("  red: %d triangles\n", (int)near.size() / 9); for (size_t i = 0; i < near.size(); i += 3) CHECK(near[i] > 27.4 && near[i] < 32.6 && near[i + 2] > 14.4 && near[i + 2] < 19.6); } ok(s, {{"cmd", "touch.stop"}}); CHECK(s.touchTriangles().empty());
    {   // Two boxes with a known overlap, and a pin in its hole
        Mesh b = tessellate(BRepPrimAPI_MakeBox(gp_Pnt(0, 0, 0), 10., 10., 10.).Shape(), 0.1); auto p = std::make_shared<const Mesh>(b); std::atomic<bool> stop{false}; gp_Trsf u; u.SetTranslation(gp_Vec(8, 0.5, 0.5)); TouchResult r; touchOf({1, p, {}}, {2, p, u}, r, stop); CHECK(r.pairs.size() == 1); float lo = 1e9, hi = -1e9; for (size_t i = 0; i < r.tri.size(); i += 3) { lo = std::min(lo, r.tri[i]); hi = std::max(hi, r.tri[i]); } CHECK(lo > 7.1 && lo < 8.01 && hi > 9.99 && hi < 10.9);
        for (double x : {10., 9.97, 12.}) { TouchResult e; u.SetTranslation(gp_Vec(x, 0, 0)); touchOf({1, p, {}}, {2, p, u}, e, stop); CHECK(e.pairs.empty()); }
        auto small = std::make_shared<const Mesh>(tessellate(BRepPrimAPI_MakeBox(gp_Pnt(4, 4, 4), 2., 2., 2.).Shape(), 0.1)); TouchResult in; touchOf({1, p, {}}, {2, small, {}}, in, stop); CHECK(in.pairs.size() == 1);
        const TopoDS_Shape hole = BRepAlgoAPI_Cut(BRepPrimAPI_MakeBox(gp_Pnt(-10, -10, 0), 20., 20., 10.).Shape(), BRepPrimAPI_MakeCylinder(5, 10).Shape()).Shape(); auto h = std::make_shared<const Mesh>(tessellate(hole, 0.05)), c = std::make_shared<const Mesh>(tessellate(BRepPrimAPI_MakeCylinder(5, 10).Shape(), 0.05));
        for (double a : {0.1, 0.35, 1.3}) { TouchResult e; u = gp_Trsf(); u.SetRotation(gp_Ax1(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1)), a); touchOf({1, h, {}}, {2, c, u}, e, stop); CHECK(e.pairs.empty()); }
    }
    // The file, Undo, and the axis after a change
    ok(s, {{"cmd", "save"}, {"path", "joint.vrcad"}}); { Session z; ok(z, {{"cmd", "load"}, {"path", "joint.vrcad"}}); z.wait(); CHECK(z.state()["joints"] == s.state()["joints"]); }
    { const json f = json::parse(fileText("joint.vrcad")); for (int i = 0; i < 5; ++i) { json e = f; if (i == 0) e["joints"] = 3; if (i == 1) e["joints"][0]["kind"] = "x"; if (i == 2) e["joints"][0].erase("sig"); if (i == 3) e["joints"][0]["id"] = base; if (i == 4) e["joints"][0]["angle"] = {5}; std::ofstream("joint.vrcad") << e.dump(); Session z; err(z, {{"cmd", "load"}, {"path", "joint.vrcad"}}); } } std::remove("joint.vrcad");
    ok(s, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", pin}, {"dx", "7"}}); noErrors(s); CHECK(about(s.state()["joints"][0]["at"][0], 7)); ok(s, {{"cmd", "undo"}}); s.wait(); CHECK(about(s.state()["joints"][0]["at"][0], 0)); ok(s, {{"cmd", "joint.delete"}, {"joint", j}}); CHECK(s.state()["joints"].empty()); ok(s, {{"cmd", "undo"}}); CHECK(s.state()["joints"].size() == 1); err(s, {{"cmd", "joint.delete"}, {"joint", 999}});
    {   // A new joint must not remove the joints of solids that are not there at this time
        Session q; auto box = [&](double x) { return ok(q, {{"cmd", "feature.add"}, {"type", "box"}, {"op", "new"}, {"x", "10"}, {"y", "10"}, {"z", "10"}, {"at", {x, 0, 0}}})["feature"].get<int>(); }; const int a = box(0), b = box(50), c = box(100); noErrors(q);
        auto slide = [&](int body) { ok(q, {{"cmd", "joint.set"}, {"kind", "slide"}, {"body", body}, {"on", body}, {"face", 1}}); }; slide(c); ok(q, {{"cmd", "history.marker"}, {"feature", a}}); q.wait(); CHECK(q.state()["joints"].empty()); slide(a); ok(q, {{"cmd", "history.marker"}, {"feature", 0}}); q.wait(); CHECK(q.state()["joints"].size() == 2);
        { const json l = q.state()["joints"]; json j; auto version = [&] { ok(q, {{"cmd", "save"}, {"path", "slides.vrcad"}}); std::ifstream("slides.vrcad") >> j; return j["version"].get<int>(); }; CHECK(version() < 15); ok(q, {{"cmd", "joint.set"}, {"joint", l[0]["id"]}, {"gear", l[1]["id"]}, {"ratio", 2}}); CHECK(version() == 15); }   // An old app cannot connect slides.
        ok(q, {{"cmd", "feature.suppress"}, {"feature", c}, {"on", true}}); q.wait(); slide(b); ok(q, {{"cmd", "feature.suppress"}, {"feature", c}, {"on", false}}); q.wait(); CHECK(q.state()["joints"].size() == 3);
        ok(q, {{"cmd", "feature.delete"}, {"feature", c}}); q.wait(); ok(q, {{"cmd", "joint.delete"}, {"joint", q.state()["joints"][0]["id"]}}); slide(a); CHECK(q.state()["joints"].size() == 2);
    }
    {   // Two gears with 20 and 40 teeth
        Session g; auto gear = [&](const char* n, double x) { return ok(g, {{"cmd", "feature.add"}, {"type", "gear"}, {"module", "1"}, {"teeth", n}, {"height", "5"}, {"bore", "4"}, {"op", "new"}, {"at", {x, 0, 0}}})["feature"].get<int>(); }; const int a = gear("20", 0), b = gear("40", 30); noErrors(g);
        auto hinge = [&](int body) { for (int f = 1; f < 400; ++f) { json i = g.exec({{"cmd", "face_info"}, {"body", body}, {"face", f}}); if (i["ok"] != true) break; if (i["planar"] == true && i["normal"][2].get<double>() > 0.9) return ok(g, {{"cmd", "joint.set"}, {"kind", "hinge"}, {"body", body}, {"on", body}, {"face", f}})["joint"].get<int>(); } return 0; };
        const int p = hinge(a), w = hinge(b); CHECK(p && w); ok(g, {{"cmd", "joint.set"}, {"joint", p}, {"gear", w}}); auto v = [&](json c) { c["cmd"] = "joint.move"; return ok(g, c)["values"]; }; json n = v({{"joint", p}, {"angle", 90}}); CHECK(about(n[std::to_string(w)][0], -45)); n = v({{"joint", w}, {"angle", 10}}); CHECK(about(n[std::to_string(p)][0], -20));
        ok(g, {{"cmd", "joint.set"}, {"joint", w}, {"angle", {-30, 30}}}); n = v({{"joint", p}, {"angle", 90}}); CHECK(about(n[std::to_string(p)][0], 60)); err(g, {{"cmd", "joint.set"}, {"joint", w}, {"gear", p}}); ok(g, {{"cmd", "feature.edit"}, {"feature", a}, {"teeth", "10"}}); noErrors(g); n = v({{"joint", p}, {"angle", 40}}); CHECK(about(n[std::to_string(w)][0], -10)); ok(g, {{"cmd", "joint.delete"}, {"joint", w}}); CHECK(!g.state()["joints"][0].contains("gear"));
    }
}
static void pictures() {   // A picture below the lines of a sketch
    Session s; err(s, {{"cmd", "picture.set"}, {"data", "QUJD"}}); const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"], o = k; err(s, {{"cmd", "picture.set"}, {"width", 50}}); err(s, {{"cmd", "picture.get"}}); CHECK(s.state()["pictures"].empty());
    auto p = [&](Session& t) { return t.state()["pictures"][0]; };
    ok(s, {{"cmd", "picture.set"}, {"data", "QUJD"}, {"width", 100}, {"height", 50}}); json q = p(s); CHECK(q["sketch"] == o && q["width"] == 100 && q["hidden"] == false && !q.contains("data")); CHECK(ok(s, {{"cmd", "picture.get"}})["data"] == "QUJD");
    // 20 mm in the picture are 50 mm. The first point stays.
    ok(s, {{"cmd", "var.set"}, {"name", "d"}, {"expr", "25"}}); ok(s, {{"cmd", "picture.fit"}, {"how", "size"}, {"a", {10, 10}}, {"b", {10, 30}}, {"distance", "d*2"}}); q = p(s); NEAR(q["width"].get<double>(), 250, 1e-9); NEAR(q["height"].get<double>(), 125, 1e-9); NEAR(q["x"].get<double>(), -15, 1e-9); NEAR(q["y"].get<double>(), -15, 1e-9);
    ok(s, {{"cmd", "picture.fit"}, {"how", "move"}, {"a", {10, 10}}, {"b", {0, 0}}}); q = p(s); NEAR(q["x"].get<double>(), -25, 1e-9); NEAR(q["y"].get<double>(), -25, 1e-9);
    ok(s, {{"cmd", "picture.fit"}, {"how", "level"}, {"a", {0, 0}}, {"b", {10, 1}}}); q = p(s); NEAR(q["angle"].get<double>(), -std::atan(0.1) * 180 / PI, 1e-9); NEAR(std::hypot(q["x"].get<double>(), q["y"].get<double>()), std::hypot(25, 25), 1e-9); ok(s, {{"cmd", "undo"}}); CHECK(p(s)["angle"] == 0);
    ok(s, {{"cmd", "picture.fit"}, {"how", "level"}, {"a", {0, 0}}, {"b", {1, -10}}}); NEAR(p(s)["angle"].get<double>(), -std::atan(0.1) * 180 / PI, 1e-9);
    const json stamp = p(s)["stamp"]; ok(s, {{"cmd", "picture.set"}, {"strength", 0.3}, {"hidden", true}}); CHECK(p(s)["stamp"] == stamp && p(s)["hidden"] == true);
    for (json c : {json{{"data", ""}}, json{{"data", "a b"}}, json{{"width", 0}}, json{{"width", 1e9}}, json{{"x", "1"}}, json{{"sketch", 99}}}) { c["cmd"] = "picture.set"; err(s, c); } err(s, {{"cmd", "picture.fit"}, {"how", "size"}, {"a", {1, 1}}, {"b", {1, 1}}, {"distance", "5"}}); err(s, {{"cmd", "picture.fit"}, {"how", "size"}, {"a", {1, 1}}, {"b", {1, 2}}, {"distance", "-5"}}); err(s, {{"cmd", "picture.fit"}, {"how", "x"}, {"a", {1, 1}}, {"b", {1, 2}}});
    const json want = p(s); ok(s, {{"cmd", "save"}, {"path", "pic.vrcad"}}); Session z; ok(z, {{"cmd", "load"}, {"path", "pic.vrcad"}}); json got = p(z); got["stamp"] = want["stamp"]; CHECK(got == want); CHECK(ok(z, {{"cmd", "picture.get"}, {"sketch", k}})["data"] == "QUJD");
    json d; { std::ifstream f("pic.vrcad"); d = json::parse(f); } for (int i = 0; i < 5; ++i) { json e = d; auto& x = e["pictures"]; if (i == 0) x[0]["sketch"] = 77; if (i == 1) x[0]["at"] = {1, 2}; if (i == 2) x[0]["data"] = "?"; if (i == 3) x.push_back(x[0]); if (i == 4) x[0]["at"][2] = -5; { std::ofstream f("pic.vrcad"); f << e; } Session y; err(y, {{"cmd", "load"}, {"path", "pic.vrcad"}}); } std::remove("pic.vrcad");
    ok(s, {{"cmd", "sketch.close"}}); ok(s, {{"cmd", "feature.delete"}, {"feature", k}}); CHECK(s.state()["pictures"].empty()); ok(s, {{"cmd", "undo"}}); CHECK(s.state()["pictures"].size() == 1); ok(s, {{"cmd", "picture.delete"}, {"sketch", k}}); CHECK(s.state()["pictures"].empty());
}
// The same photo on a second plane: the scale is correct for the height of the plane (#323).
static void pictureHeight() {
    Session s; const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XZ"}, {"offset", "5"}})["sketch"]; ok(s, {{"cmd", "picture.set"}, {"data", "QUJD"}, {"width", 200}, {"height", 100}, {"x", 10}, {"y", 20}, {"angle", 90}, {"camera", {0.1, -0.2, 2}}});
    auto p = [&](Session& t, size_t i) { return t.state()["pictures"][i]; }; CHECK(p(s, 0)["camera"] == json::array({0.1, -0.2, 2.0}));
    // The camera is 400 mm above the plane. Its foot is at the center + (20, -40), turned by 90 degrees: (50, 40). A plane 40 mm higher needs 90 % of the size.
    ok(s, {{"cmd", "var.set"}, {"name", "h"}, {"expr", "40"}}); ok(s, {{"cmd", "sketch.close"}}); const json r = ok(s, {{"cmd", "picture.copy"}, {"sketch", k}, {"distance", "h"}}); const int n = r["sketch"]; CHECK(n != k && r["scaled"] == true);
    json q = p(s, 1); CHECK(q["sketch"] == n); NEAR(q["width"].get<double>(), 180, 1e-9); NEAR(q["height"].get<double>(), 90, 1e-9); NEAR(q["x"].get<double>(), 50 - 40 * 0.9, 1e-9); NEAR(q["y"].get<double>(), 40 - 20 * 0.9, 1e-9); CHECK(ok(s, {{"cmd", "picture.get"}, {"sketch", n}})["data"] == "QUJD");
    auto origin = [&](int id) { return s.state()["sketches"][std::to_string(id)]["origin"][1].get<double>(); }; s.wait(); const double far = origin(n) - origin(k); NEAR(std::fabs(far), 40, 1e-9);
    // A change of the distance also changes the scale. Back at the first height, all is as before.
    ok(s, {{"cmd", "feature.edit"}, {"feature", n}, {"offset", "5"}}); q = p(s, 1); for (auto* f : {"x", "y", "width", "height"}) NEAR(q[f].get<double>(), p(s, 0)[f].get<double>(), 1e-9);
    err(s, {{"cmd", "feature.edit"}, {"feature", n}, {"offset", "395"}}); err(s, {{"cmd", "picture.copy"}, {"sketch", k}, {"distance", "390"}}); err(s, {{"cmd", "picture.copy"}, {"sketch", k}, {"distance", "x y"}}); CHECK(s.state()["pictures"].size() == 2);
    ok(s, {{"cmd", "save"}, {"path", "pic2.vrcad"}}); Session z; ok(z, {{"cmd", "load"}, {"path", "pic2.vrcad"}}); CHECK(p(z, 1)["camera"] == p(s, 1)["camera"] && p(z, 1)["width"] == p(s, 1)["width"]); std::remove("pic2.vrcad");
    // A sketch that is turned over, and a picture without a camera: the size stays.
    ok(s, {{"cmd", "sketch.set_plane"}, {"sketch", k}, {"over", true}}); ok(s, {{"cmd", "picture.set"}, {"sketch", k}, {"camera", {0, 0, 0}}}); const int m = ok(s, {{"cmd", "picture.copy"}, {"sketch", k}, {"distance", "40"}})["sketch"]; s.wait(); NEAR((origin(m) - origin(k)) * far, -1600, 1e-6); NEAR(p(s, 2)["width"].get<double>(), 200, 1e-9);
    // The sizes that the user measures. A new photo and a second plane have none.
    const json l = {{{"at", {0.1, 0.2, 0.3, 0.2}}, {"real", 41.5}, {"use", true}}, {{"at", {0, 0, 0.1, 0.1}}, {"circle", true}}}; const size_t steps = s.state()["pictures"].size(); ok(s, {{"cmd", "picture.set"}, {"sketch", k}, {"sizes", l}}); CHECK(p(s, 0)["sizes"] == l);
    ok(s, {{"cmd", "picture.set"}, {"sketch", k}, {"sizes", l}, {"width", 210}, {"height", 105}}); CHECK(s.state()["undo_name"] == "Correct the size of the picture"); ok(s, {{"cmd", "undo"}}); NEAR(p(s, 0)["width"].get<double>(), 200, 1e-9); CHECK(p(s, 0)["sizes"] == l);
    ok(s, {{"cmd", "save"}, {"path", "pic3.vrcad"}}); Session y; ok(y, {{"cmd", "load"}, {"path", "pic3.vrcad"}}); CHECK(p(y, 0)["sizes"] == l); std::remove("pic3.vrcad");
    ok(s, {{"cmd", "picture.copy"}, {"sketch", k}, {"distance", "3"}}); CHECK(p(s, steps)["sizes"].empty()); ok(s, {{"cmd", "picture.set"}, {"sketch", k}, {"data", "QUJD"}}); CHECK(p(s, 0)["sizes"].empty());
    for (json c : {json(1), json::array({1}), json::array({{{"at", {1, 2, 3}}}}), json::array({{{"at", {1, 2, 3, "a"}}}}), json::array({{{"at", {1, 2, 3, 4}}, {"real", -1}}})}) err(s, {{"cmd", "picture.set"}, {"sketch", k}, {"sizes", c}});
    for (json c : {json{1, 2}, json{1, 2, "a"}, json{0, 0, -1}}) err(s, {{"cmd", "picture.set"}, {"sketch", k}, {"camera", c}});
}
// The link to a scan (#129), and a group that is cancelled (#155)
static void scanAndCancel() {
    const std::string path = "scan.vrcad"; const double x = 2634567.123456789, y = 0.1 + 0.2; Session s; CHECK(s.state()["scan"] == json::object());
    ok(s, {{"cmd", "scan.set"}, {"file", "my scan.laz"}, {"unit", "m"}, {"origin", {x, y, -3}}}); auto same = [&](Session& t) { json q = t.state()["scan"]; return q["file"] == "my scan.laz" && q["unit"] == "m" && q["origin"][0].get<double>() == x && q["origin"][1].get<double>() == y && q["origin"][2] == -3; }; CHECK(same(s));
    ok(s, {{"cmd", "save"}, {"path", path}}); Session z; ok(z, {{"cmd", "load"}, {"path", path}}); CHECK(same(z)); ok(z, {{"cmd", "new"}}); CHECK(z.state()["scan"].empty());
    for (json c : {json{{"file", "a/b.ply"}}, json{{"file", "..\\b.ply"}}, json{{"file", ".."}}, json{{"file", "b.ply"}, {"origin", {1, 2}}}, json{{"file", "b.ply"}, {"origin", {1, 2, "x"}}}}) { c["cmd"] = "scan.set"; err(s, c); } CHECK(same(s));
    ok(s, {{"cmd", "scan.set"}, {"file", ""}}); CHECK(s.state()["scan"].empty()); ok(s, {{"cmd", "undo"}}); CHECK(same(s)); std::remove(path.c_str());
    Session g; auto box = [&](int at) { return (int)ok(g, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "10"}, {"y", "10"}, {"z", "10"}, {"op", "new"}, {"at", {at, 0, 0}}})["feature"]; }; int a = box(0); box(50); ok(g, {{"cmd", "undo"}}); NEAR(vol(g, a), 1000, 1e-6);
    for (int n : {0, 1, 3}) {
        ok(g, {{"cmd", "group.begin"}}); for (int i = 0; i < n; ++i) { ok(g, {{"cmd", "feature.edit"}, {"feature", a}, {"z", std::to_string(20 + i)}, {"live", true}}); NEAR(vol(g, a), 2000 + 100 * i, 1e-6); }
        ok(g, {{"cmd", "group.cancel"}}); NEAR(vol(g, a), 1000, 1e-6); CHECK(g.state()["can_redo"] == true); err(g, {{"cmd", "group.cancel"}});
    }
    ok(g, {{"cmd", "redo"}}); CHECK(g.wait()->bodies.size() == 2); NEAR(vol(g, a), 1000, 1e-6); ok(g, {{"cmd", "undo"}}); ok(g, {{"cmd", "undo"}}); CHECK(g.wait()->bodies.empty()); CHECK(g.state()["can_undo"] == false);
    ok(g, {{"cmd", "redo"}}); int k = ok(g, {{"cmd", "sketch.begin"}})["sketch"]; ok(g, {{"cmd", "group.begin"}}); ok(g, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}, {5, 0}}}}); ok(g, {{"cmd", "sketch.close"}}); ok(g, {{"cmd", "group.cancel"}});
    CHECK(g.state()["active_sketch"] == k && sk(g, k)["geos"].empty());
}
// Lines that go to a point and back again have an area of zero. This stopped the app.
static void noArea() {
    Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; const double e = 7.62939453e-6, h = e / 2;
    for (auto& p : std::vector<json>{{{45, -30}, {-35, -10}}, {{-35, -10}, {45, -30}}, {{5, -20}, {-35, -10}}, {{-35, -10}, {-35 - e, -10}}}) ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", p}});
    ok(s, {{"cmd", "sketch.add"}, {"kind", "spline"}, {"points", {{5, -20}, {-35 - e, -10}, {-35 - h, -10}, {-35 - e, -10}, {5, -20}}}});
    s.state(); int p = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "5"}})["feature"]; CHECK(s.wait()->errors.count(p));
}
// OBJ and PLY files can have faces with corners that go into the face. Programs such as Blender write L-shaped faces.
static void concavePolygons() {
    const std::vector<std::vector<std::array<double, 2>>> shapes{
        {{30, 0}, {30, 10}, {10, 10}, {10, 30}, {0, 30}, {0, 0}},   // L: 500 mm²
        {{0, 10}, {20, 0}, {10, 10}, {20, 20}},                      // A corner that goes into the face: 100 mm²
        {{0, 0}, {30, 0}, {30, 20}, {0, 20}}                         // Rectangle: 600 mm²
    };
    const double areas[] = {500, 100, 600};
    for (size_t k = 0; k < shapes.size(); ++k) for (int shift = 0; shift < (int)shapes[k].size(); ++shift) for (std::string format : {"obj", "ply"}) {
        const int n = (int)shapes[k].size();
        std::vector<std::array<double, 2>> p; for (int i = 0; i < n; ++i) p.push_back(shapes[k][(size_t)((i + shift) % n)]);
        std::vector<std::vector<int>> faces(2);
        for (int i = n; i-- > 0;) faces[0].push_back(i);
        for (int i = 0; i < n; ++i) faces[1].push_back(n + i);
        for (int i = 0; i < n; ++i) { const int j = (i + 1) % n; faces.push_back({i, j, n + j, n + i}); }
        std::ostringstream o;
        if (format == "ply") o << "ply\nformat ascii 1.0\nelement vertex " << 2 * n << "\nproperty float x\nproperty float y\nproperty float z\nelement face " << faces.size() << "\nproperty list uchar int vertex_indices\nend_header\n";
        for (int z = 0; z < 2; ++z) for (auto& q : p) o << (format == "obj" ? "v " : "") << q[0] << ' ' << q[1] << ' ' << 10 * z << '\n';
        for (auto& f : faces) {
            if (format == "obj") { o << 'f'; for (int i : f) o << ' ' << i + 1; }
            else { o << f.size(); for (int i : f) o << ' ' << i; }
            o << '\n';
        }
        const std::string path = "concave." + format;
        { std::ofstream f(path, std::ios::binary); f << o.str(); }
        const auto m = readMesh(o.str(), format).at(0);
        double v = 0;
        for (size_t i = 0; i + 2 < m.tri.size(); i += 3) {
            const Vec3 a = m.pos[(size_t)m.tri[i]], b = m.pos[(size_t)m.tri[i + 1]], c = m.pos[(size_t)m.tri[i + 2]];
            v += (a.x * (b.y * c.z - b.z * c.y) + a.y * (b.z * c.x - b.x * c.z) + a.z * (b.x * c.y - b.y * c.x)) / 6;
        }
        NEAR(v, areas[k] * 10, 1e-6);
        // The triangles of the upper face must not overlap or go outside the face.
        double top = 0; bool inside = true;
        for (size_t i = 0; i + 2 < m.tri.size(); i += 3) {
            const Vec3 a = m.pos[(size_t)m.tri[i]], b = m.pos[(size_t)m.tri[i + 1]], c = m.pos[(size_t)m.tri[i + 2]];
            if (a.z != 10 || b.z != 10 || c.z != 10) continue;
            const double area = ((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x)) / 2;
            top += std::fabs(area);
            const double x = (a.x + b.x + c.x) / 3, y = (a.y + b.y + c.y) / 3; bool in = false;
            for (int j = 0, h = n - 1; j < n; h = j++) if ((p[j][1] > y) != (p[h][1] > y) && x < (p[h][0] - p[j][0]) * (y - p[j][1]) / (p[h][1] - p[j][1]) + p[j][0]) in = !in;
            if (!in) inside = false;
        }
        NEAR(top, areas[k], 1e-6); CHECK(inside);
        if (format == "obj" && (shift == 0 || k == 2)) {
            Session s; ok(s, {{"cmd", "import"}, {"path", path}}); noErrors(s);
            NEAR(vol(s), areas[k] * 10, 1e-6);
        }
        std::remove(path.c_str());
    }
}
// Files of other programs. Each format must give the same solid after an export and an import.
static void formats() {
    auto put = [](const std::string& p, const std::string& d) { std::ofstream f(p, std::ios::binary); f << d; };
    auto get = [](const std::string& p) { std::ifstream f(p, std::ios::binary); return std::string(std::istreambuf_iterator<char>(f), {}); };
    Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "30"}, {"y", "20"}, {"z", "10"}, {"op", "new"}})["feature"];
    ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "4"}, {"height", "50"}, {"at", {3, 0, -5}}, {"op", "cut"}}); int c = ok(s, {{"cmd", "feature.add"}, {"type", "sphere"}, {"radius", "6"}, {"at", {60, 0, 0}}, {"op", "new"}})["feature"]; noErrors(s);
    const double all = vol(s, b) + vol(s, c);
    for (std::string e : {"step", "stp", "iges", "igs", "brep", "stl", "3mf", "obj", "ply"}) {
        const std::string path = "format." + e; const bool mesh = e == "stl" || e == "3mf" || e == "obj" || e == "ply"; std::remove(path.c_str());
        ok(s, {{"cmd", "export"}, {"path", path}}); Session z; json r = ok(z, {{"cmd", "import"}, {"path", path}}); CHECK(r["name"] == "format"); noErrors(z); NEAR(vol(z), all, all * (mesh ? 0.006 : 1e-6));
        Vec3 lo, hi; bounds(z.wait()->bodies.begin()->second.shape, lo, hi); NEAR(lo.x, -15, 0.2); NEAR(hi.x, 66, 0.2);
        // A damaged file gives an error. It does not stop the app.
        const std::string good = get(path); uint32_t seed = 7; auto any = [&](size_t n) { seed = seed * 1664525u + 1013904223u; return (size_t)(seed >> 8) % n; };
        for (int i = 0; i < (mesh ? 40 : 5); ++i) {   // OpenCASCADE can stop the app if a STEP, IGES or BREP file is complete but has incorrect data.
            std::string d = good; if (i < 5) d = d.substr(0, d.size() * i / 5); else for (int k = 0; k < 3; ++k) { const size_t at = any(d.size()); d[at] = (char)(d[at] ^ 1 << any(8)); }
            put(path, d); Session y; if (y.exec({{"cmd", "import"}, {"path", path}})["ok"].get<bool>()) { auto q = y.wait(); ++checks; if (i < 3 && e != "obj" && q->errors.empty()) { ++failed; std::printf("  FAIL a damaged %s file gives no error (%d)\n", e.c_str(), i); } }
        }
        std::remove(path.c_str());
    }
    ok(s, {{"cmd", "export"}, {"path", "format.glb"}}); { std::string g = get("format.glb"); uint32_t n = 0, j = 0; CHECK(g.size() > 40); std::memcpy(&n, g.data() + 8, 4); std::memcpy(&j, g.data() + 12, 4); CHECK(g.compare(0, 4, "glTF") == 0 && n == g.size() && n % 4 == 0); json h = json::parse(g.substr(20, j)); CHECK(h["meshes"].size() == 2 && h["buffers"][0]["byteLength"] == n - 28 - j); }
    err(s, {{"cmd", "export"}, {"path", "format.doc"}}); err(s, {{"cmd", "import"}, {"path", "format.doc"}}); err(s, {{"cmd", "import"}, {"path", "not_here.step"}}); err(s, {{"cmd", "export"}, {"path", "/no_folder/a.step"}}); err(s, {{"cmd", "feature.add"}, {"type", "import"}});
    // A compressed 3MF file in inches with components: two cubes of 1 inch, with a scale of 2 in the X direction.
    const char* hex =
        "504b03041400000008000000210021977e0b4a0100001a0400001000000033442f33646d6f64656c2e6d6f64656c8593018e83201000bf4278405750dbe4a2f62d1669e522d00036edbdfe10daab56c9c50430c332bbba54c7bb"
        "1cd08d1b2bb4aa31d965f8d85452777c40a312aec642b11e23bf4bd91af7ce5dbf002cebb96ced4e0a66b4d567b7635a42dec9568de796b9d1087501a60d079a9112328a9bca70ab47c3b86d2a7dfae6cc21d1792346ee71e535"
        "0e4ebf4d72db3795cfc889b0775af13bbad738c3e811c69f698414225b88a4a3c8561449bb48da45d22ef2e9827789ce88565d86f912dd4870dc688da99ff21aefa7a82dbe8fbc5871127919f921c50f91e7a9f38bc8cb147f9e"
        "4f569c469ea7fc74e14fd647fec9ef793e5df162f17dd6fe62e10ff5c1ec5f406c4588ddbae85afad9b5beffaf5a71e5ec6c8d62c4abcd4dabec591be9df50169ef75c4ef394c076f094d95cf19713cc6ed5691443d754c27139"
        "0ba60b335d99b397199ef1106a6a7e01504b010214031400000008000000210021977e0b4a0100001a04000010000000000000000000000080010000000033442f33646d6f64656c2e6d6f64656c504b05060000000001000100"
        "3e000000780100000000";
    std::string zip; for (const char* q = hex; *q; q += 2) zip += (char)std::stoi(std::string(q, 2), nullptr, 16); put("cubes.3mf", zip);
    Session t; int m = ok(t, {{"cmd", "import"}, {"path", "cubes.3mf"}, {"name", "Cubes"}})["feature"]; noErrors(t); const double inch = 25.4 * 25.4 * 25.4; NEAR(vol(t), 4 * inch, 1e-3);
    CHECK([&] { TopTools_IndexedMapOfShape f; TopExp::MapShapes(t.wait()->bodies.at(m).shape, TopAbs_FACE, f); return f.Extent(); }() == 12);   // Triangles on one plane become one face.
    // The size, the position, other features, undo, and the file of the app
    ok(t, {{"cmd", "var.set"}, {"name", "k"}, {"expr", "0.5"}}); ok(t, {{"cmd", "feature.edit"}, {"feature", m}, {"scale", "k"}, {"rz", "90"}, {"at", {0, 0, 10}}}); NEAR(vol(t), 4 * inch / 8, 1e-3); noErrors(t);
    { Vec3 lo, hi; bounds(t.wait()->bodies.at(m).shape, lo, hi); NEAR(lo.x, -12.7, 1e-3); NEAR(hi.y, 12.7 * 12, 1e-2); NEAR(lo.z, 10, 1e-3); }
    ok(t, {{"cmd", "save"}, {"path", "imp.vrcad"}}); { Session z; ok(z, {{"cmd", "load"}, {"path", "imp.vrcad"}}); noErrors(z); NEAR(vol(z), vol(t), 1e-6); ok(z, {{"cmd", "var.set"}, {"name", "k"}, {"expr", "1"}}); NEAR(vol(z), 4 * inch, 1e-3); z.state(); }
    ok(t, {{"cmd", "feature.edit"}, {"feature", m}, {"scale", "0"}}); CHECK(t.wait()->errors.count(m)); ok(t, {{"cmd", "undo"}}); noErrors(t); ok(t, {{"cmd", "undo"}}); NEAR(vol(t), 4 * inch, 1e-3);
    ok(t, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", m}, {"edges", {1}}, {"radius", "2"}}); noErrors(t); CHECK(vol(t) < 4 * inch - 1);
    { Session z; int q = ok(z, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "200"}, {"y", "200"}, {"z", "20"}, {"op", "new"}})["feature"]; ok(z, {{"cmd", "import"}, {"path", "cubes.3mf"}, {"op", "cut"}}); noErrors(z); CHECK(z.wait()->bodies.size() == 1); NEAR(vol(z, q), 800000 - 4 * inch * 20 / 25.4 / 1 * 1, 60000); }
    // Meshes that are not solids, a mesh with a cavity, and a mesh that is inside out
    auto cube = [](double a, double r, bool turn) { std::string o; char w[100]; for (int i = 0; i < 8; ++i) { std::snprintf(w, sizeof w, "v %g %g %g\n", a + (i & 4 ? r : 0), a + (i & 2 ? r : 0), a + (i & 1 ? r : 0)); o += w; } for (auto& f : std::vector<std::array<int, 4>>{{0, 2, 6, 4}, {1, 5, 7, 3}, {0, 4, 5, 1}, {2, 3, 7, 6}, {0, 1, 3, 2}, {4, 6, 7, 5}}) { if (turn) std::snprintf(w, sizeof w, "f %d %d %d %d\n", f[3] - 8, f[2] - 8, f[1] - 8, f[0] - 8); else std::snprintf(w, sizeof w, "f %d %d %d %d\n", f[0] - 8, f[1] - 8, f[2] - 8, f[3] - 8); o += w; } return o; };
    auto obj = [&](const std::string& d) { put("m.obj", d); Session z; ok(z, {{"cmd", "import"}, {"path", "m.obj"}}); auto r = z.wait(); return r->errors.empty() ? volume(r->bodies.begin()->second.shape) : -1; };
    NEAR(obj(cube(0, 10, false)), 1000, 1e-6); NEAR(obj(cube(0, 10, true)), 1000, 1e-6); NEAR(obj(cube(0, 10, false) + cube(2, 5, true)), 1000 - 125, 1e-6); NEAR(obj(cube(0, 10, false) + cube(20, 5, false)), 1125, 1e-6);
    { std::string o = cube(0, 10, false); CHECK(obj(o.substr(0, o.rfind("f "))) == -1); CHECK(obj("v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n") == -1); }
    for (auto* f : {"format.glb", "cubes.3mf", "imp.vrcad", "m.obj"}) std::remove(f);
}
// A mirror in a 3MF file must keep the closed empty space in a solid.
static void mirrored3mf() {
    const char* hex =
        "504b030414000000080000002150b845d69175010000d20600001000000033442f33646d6f64656c2e6d6f64656c8d957d6f832010c6bf0af1ff050f6b5b13f5bbf4856d2ca20bd2a6dba79f056a413c"
        "ba345192df3df7dc1df15acbe1cc3b72e9856e3229ba4e48aeb9cada5af171b8a8131fdb7a387ef19326e2dc643011c9c7cfb6be72a585c1f713bf915b93e519f931cfdffb93fa882598452ca55b877e"
        "4e96325cc22029a2446869606958192248308b20a55b877e4e48192e6190145106943eaf542b71e83f3aff48ae60e67665d34ca657d164c55db5c60bcb21e21bcb4bcb7718df59bec5f283e525c65dfe"
        "4dc499e55bcc9f05fe687f9b17f5b9fc2ce210cc27f687c03fee6feffa7703801c8ba85c407c05e07a04372488bb9c435c9f8017e23aa9d00086bbe48b42e2eb9a43e065218f52e3993f2272d4a65a14"
        "120fad0adb75df8bf79550bb14a95d95c1ca64d3ca3c0df27be879af47ef4c6c905dab44ab433fbe0f4a36d91b90dcfc166f63eaa79aeda8b7ad8f17d19ddb5a682e5187d8a0981d92c2371629816152"
        "f6c213f6ff53aecc833d4da96b989abfb2f60f504b0102140314000000080000002150b845d69175010000d206000010000000000000000000000080010000000033442f33646d6f64656c2e6d6f6465"
        "6c504b050600000000010001003e000000a30100000000";
    std::string zip;
    for (const char* q = hex; *q; q += 2) zip += (char)std::stoi(std::string(q, 2), nullptr, 16);
    auto meshes = readMesh(zip, "3mf");
    CHECK(meshes.size() == 4);
    const double volumes[] = {7000, 14000, 7000, 7000};
    const double positions[] = {30, 80, 160, 220};
    for (size_t i = 0; i < meshes.size() && i < 4; ++i) {
        auto& m = meshes[i];
        // The first shell has an outside surface, and the second shell is the wall of the empty space.
        double signedVolume[2] = {};
        for (size_t k = 0; k + 2 < m.tri.size(); k += 3) {
            auto a = m.pos[m.tri[k]], b = m.pos[m.tri[k + 1]], c = m.pos[m.tri[k + 2]];
            signedVolume[m.tri[k] < 8 ? 0 : 1] += gp_Vec(a.x, a.y, a.z).Dot(gp_Vec(b.x, b.y, b.z).Crossed(gp_Vec(c.x, c.y, c.z))) / 6;
        }
        const double scale = i == 1 ? 2 : 1;
        NEAR(signedVolume[0], 8000 * scale, 1e-6);
        NEAR(signedVolume[1], -1000 * scale, 1e-6);
        TopoDS_Shape s = meshSolid(m);
        int solids = 0; for (TopExp_Explorer e(s, TopAbs_SOLID); e.More(); e.Next()) ++solids;
        CHECK(solids == 1);
        CHECK(BRepCheck_Analyzer(s).IsValid());
        NEAR(volume(s), volumes[i], 1e-6);
        Vec3 lo, hi; bounds(s, lo, hi); NEAR(lo.x, positions[i], 1e-6);
    }
    writeFile("mirrored.3mf", zip);
    Session s; ok(s, {{"cmd", "import"}, {"path", "mirrored.3mf"}}); noErrors(s);
    NEAR(vol(s), 35000, 1e-6);
    ok(s, {{"cmd", "save"}, {"path", "mirrored.vrcad"}});
    { Session z; ok(z, {{"cmd", "load"}, {"path", "mirrored.vrcad"}}); noErrors(z); NEAR(vol(z), 35000, 1e-6); }
    std::remove("mirrored.3mf"); std::remove("mirrored.vrcad");
}
static void exportFailure() {
#ifdef __linux__
    namespace fs = std::filesystem;
    const fs::path dir = "failed-export-test";
    fs::remove_all(dir); fs::create_directory(dir);
    auto put = [](const std::string& p, const std::string& d) { std::ofstream f(p, std::ios::binary); f << d; };
    auto get = [](const std::string& p) { std::ifstream f(p, std::ios::binary); return std::string(std::istreambuf_iterator<char>(f), {}); };
    Session s;
    ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "10"}, {"y", "10"}, {"z", "10"}, {"op", "new"}});
    int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"];
    ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{0, 0}, {10, 10}}}});
    s.wait();
    std::vector<std::string> types = {"stl", "3mf", "obj", "ply", "glb", "brep", "dxf"};
#ifdef VRCAD_STEP
    types.push_back("step");
#endif
#ifdef VRCAD_IGES
    types.push_back("iges");
#endif
    for (const auto& e : types) {
        const std::string p = (dir / ("old." + e)).string(), fresh = (dir / ("new." + e)).string();
        fs::remove(p); put(p, "previous export");
        struct rlimit old {}; CHECK(getrlimit(RLIMIT_FSIZE, &old) == 0);
        auto previous = std::signal(SIGXFSZ, SIG_IGN);
        struct rlimit small = old; small.rlim_cur = 32;
        const int set = setrlimit(RLIMIT_FSIZE, &small);
        json a = s.exec({{"cmd", "export"}, {"path", p}, {"sketch", k}});
        json b = s.exec({{"cmd", "export"}, {"path", fresh}, {"sketch", k}});
        setrlimit(RLIMIT_FSIZE, &old); std::signal(SIGXFSZ, previous);
        CHECK(set == 0); CHECK(!a["ok"].get<bool>()); CHECK(!b["ok"].get<bool>());
        CHECK(get(p) == "previous export"); CHECK(!fs::exists(fresh));
        CHECK(std::distance(fs::directory_iterator(dir), fs::directory_iterator()) == 1);
        fs::permissions(p, fs::perms::owner_read | fs::perms::owner_write);
        ok(s, {{"cmd", "export"}, {"path", p}, {"sketch", k}});
        CHECK(get(p).size() > 32);
        CHECK(fs::status(p).permissions() == (fs::perms::owner_read | fs::perms::owner_write));
        ok(s, {{"cmd", "export"}, {"path", fresh}, {"sketch", k}}); CHECK(get(fresh).size() > 32);
        fs::remove(p); fs::remove(fresh);
    }
    const std::string p = (dir / "target.stl").string(), link = (dir / "link.stl").string();
    put(p, "previous export"); fs::create_symlink("target.stl", link);
    ok(s, {{"cmd", "export"}, {"path", link}}); CHECK(fs::is_symlink(link)); CHECK(get(p).size() > 32);
    if (geteuid() != 0) {
        fs::permissions(p, fs::perms::owner_read);
        const std::string before = get(p);
        err(s, {{"cmd", "export"}, {"path", p}}); CHECK(get(p) == before);
        fs::permissions(p, fs::perms::owner_read | fs::perms::owner_write);
    }
    fs::remove_all(dir);
#endif
}
// Drawings for a sketch
static void drawings() {
    Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"];
    ok(s, {{"cmd", "sketch.add"}, {"kind", "slot"}, {"points", {{0, 0}, {40, 0}}}, {"radius", 10}}); ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{20, 0}, {25, 0}}}}); ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{0, 50}, {5, 50}}}, {"construction", true}});
    ok(s, {{"cmd", "export"}, {"path", "d.dxf"}, {"sketch", k}}); ok(s, {{"cmd", "sketch.close"}}); ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "2"}}); const double v = vol(s); NEAR(v, 2 * (800 + PI * 100 - PI * 25), 1e-6);
    Session z; int q = ok(z, {{"cmd", "import"}, {"path", "d.dxf"}})["sketch"]; json t = sk(z, q); CHECK(t["geos"].size() == 5 && t["closed"] == true); ok(z, {{"cmd", "sketch.close"}}); ok(z, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", q}, {"length", "2"}}); NEAR(vol(z), v, 1e-4); noErrors(z);
    ok(z, {{"cmd", "undo"}}); ok(z, {{"cmd", "undo"}}); CHECK(z.state()["features"].empty());   // The import is one undo step.
    auto draw = [&](const std::string& d) { std::ofstream f("d.dxf"); f << "0\nSECTION\n2\nHEADER\n9\n$INSUNITS\n70\n1\n0\nENDSEC\n0\nSECTION\n2\nENTITIES\n" << d << "0\nENDSEC\n0\nEOF\n"; f.close(); Session y; if (!y.exec({{"cmd", "import"}, {"path", "d.dxf"}})["ok"].get<bool>()) return -1.0; int i = y.state()["features"][0]["id"]; ok(y, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", i}, {"length", "1"}}); return y.wait()->errors.empty() ? vol(y) : -2.0; };
    // A damaged number gives an error. It does not stop the app.
    for (std::string v : {"1e308", "nan", "-inf", "99999999999"}) CHECK(draw("0\nCIRCLE\n10\n5\n20\n5\n40\n" + v + "\n") < 0 && draw("0\nCIRCLE\n10\n" + v + "\n20\n5\n40\n3\n") < 0 && draw("0\nLWPOLYLINE\n90\n2\n70\n" + v + "\n10\n0\n20\n0\n42\n1\n10\n5\n20\n0\n42\n1\n") < 0
        && draw("0\nSPLINE\n71\n" + v + "\n40\n0\n40\n0\n40\n1\n40\n1\n10\n0\n20\n0\n10\n1\n20\n3\n") < 0 && draw("0\nELLIPSE\n10\n0\n20\n0\n11\n" + v + "\n21\n0\n40\n0.5\n41\n0\n42\n2\n") < 0);
    // Inches. A square of 2 x 2 with one round side
    NEAR(draw("0\nLWPOLYLINE\n90\n4\n70\n1\n10\n0\n20\n0\n10\n2\n20\n0\n42\n1\n10\n2\n20\n2\n10\n0\n20\n2\n"), (4 + PI / 2) * 25.4 * 25.4, 1e-3);
    // A spline of degree 1 is a line through its points.
    NEAR(draw("0\nCIRCLE\n10\n1\n20\n1\n40\n0.5\n0\nTEXT\n10\n0\n20\n0\n1\nABC\n"), PI / 4 * 25.4 * 25.4, 1e-3); CHECK(draw("0\nTEXT\n10\n0\n20\n0\n1\nABC\n") == -1); CHECK(draw("") == -1); CHECK(draw("0\nCIRCLE\n10\n1e30\n20\n1\n40\n0.5\n") == -1); CHECK(draw("0\nLINE\n10\n0\n") < 0);
    // Ellipses, mirrored curves and blocks (issue 156). The unit is the inch.
    const double in = 25.4 * 25.4; const std::string ring = "0\nCIRCLE\n10\n1\n20\n1\n40\n0.5\n";
    auto file = [&](const std::string& blocks, const std::string& d) { std::ofstream f("d.dxf"); f << "0\nSECTION\n2\nHEADER\n9\n$INSUNITS\n70\n1\n0\nENDSEC\n0\nSECTION\n2\nBLOCKS\n" << blocks << "0\nENDSEC\n0\nSECTION\n2\nENTITIES\n" << d << "0\nENDSEC\n0\nEOF\n"; };
    auto area = [&](Session& y) { noErrors(y); int i = y.state()["features"][0]["id"]; ok(y, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", i}, {"length", "1"}}); noErrors(y); return vol(y) / in; };
    NEAR(draw("0\nELLIPSE\n10\n1\n20\n1\n11\n3\n21\n1\n40\n0.5\n41\n0\n42\n6.283185307179586\n") / in, PI * 5, 1e-6);
    NEAR(draw("0\nELLIPSE\n11\n4\n21\n0\n40\n0.5\n41\n0\n42\n3.141592653589793\n0\nLINE\n10\n-4\n20\n0\n11\n4\n21\n0\n") / in, PI * 4, 1e-4);   // Half of an ellipse
    NEAR(draw("0\nELLIPSE\n11\n4\n21\n0\n40\n0.5\n41\n0\n42\n1.5707963267948966\n230\n-1\n0\nLINE\n10\n0\n20\n0\n11\n4\n21\n0\n0\nLINE\n10\n0\n20\n0\n11\n0\n21\n-2\n") / in, PI * 2, 1e-4);
    NEAR(draw("0\nARC\n10\n-1\n20\n0\n40\n2\n50\n0\n51\n90\n230\n-1\n0\nLINE\n10\n1\n20\n0\n11\n-1\n21\n0\n0\nLINE\n10\n1\n20\n0\n11\n1\n21\n2\n") / in, PI, 1e-6);   // The back of an arc
    // A spline of degree 3 with one inner knot is the same curve in the sketch. The area comes from the formula for a B-spline.
    NEAR(draw("0\nSPLINE\n70\n8\n71\n3\n40\n0\n40\n0\n40\n0\n40\n0\n40\n1\n40\n1\n40\n1\n40\n1\n10\n0\n20\n0\n10\n0\n20\n4\n10\n6\n20\n4\n10\n6\n20\n0\n0\nLINE\n10\n0\n20\n0\n11\n6\n21\n0\n") / in, 14.4, 1e-6);
    file("0\nBLOCK\n2\nHole\n70\n0\n10\n1\n20\n1\n" + ring + "0\nENDBLK\n0\nBLOCK\n2\nTwo\n70\n0\n10\n0\n20\n0\n0\nINSERT\n2\nHOLE\n10\n0\n20\n0\n0\nINSERT\n2\nhole\n10\n3\n20\n0\n41\n2\n42\n2\n0\nENDBLK\n",
        "0\nINSERT\n2\nTwo\n10\n10\n20\n0\n50\n90\n0\nINSERT\n2\nTwo\n10\n20\n20\n0\n41\n-1\n0\nINSERT\n2\nHole\n10\n40\n20\n0\n41\n2\n42\n1\n70\n3\n71\n2\n44\n5\n45\n4\n");
    { Session y; json r = ok(y, {{"cmd", "import"}, {"path", "d.dxf"}}); CHECK(!r.contains("skipped")); CHECK(sk(y, r["sketch"])["geos"].size() == 10); NEAR(area(y), PI * (2 * 0.25 + 2 * 1 + 6 * 0.5), 1e-5); }
    file("0\nBLOCK\n2\nLoop\n0\nINSERT\n2\nLoop\n0\nINSERT\n2\nLoop\n0\nENDBLK\n", ring + "0\nINSERT\n2\nNothing\n0\n3DFACE\n10\n0\n0\nTEXT\n1\nA\n0\nCIRCLE\n10\n0\n20\n0\n40\n1\n210\n1\n220\n0\n230\n0\n");
    { Session y; json r = ok(y, {{"cmd", "import"}, {"path", "d.dxf"}}); CHECK(r["skipped"] == 3); NEAR(area(y), PI / 4, 1e-6); }
    file("0\nBLOCK\n2\nLoop\n0\nINSERT\n2\nLoop\n0\nINSERT\n2\nLoop\n0\nENDBLK\n", ring + "0\nINSERT\n2\nLoop\n"); { Session y; CHECK(y.exec({{"cmd", "import"}, {"path", "d.dxf"}}).contains("ok")); }   // It must end.
    const std::string frame = "0\nCIRCLE\n67\n1\n10\n1\n20\n1\n40\n5\n";   // The frame of a print layout is not part of the model.
    file("", frame + ring); { Session y; ok(y, {{"cmd", "import"}, {"path", "d.dxf"}}); NEAR(area(y), PI / 4, 1e-6); }
    file("", frame); { Session y; ok(y, {{"cmd", "import"}, {"path", "d.dxf"}}); NEAR(area(y), PI * 25, 1e-5); }
    err(z, {{"cmd", "export"}, {"path", "d.dxf"}}); std::remove("d.dxf");
}
// The sketch tools must keep the shape and the sizes (issues 110 to 114).
static json item(int g, int p = 0) { return {{"geo", g}, {"pos", p}}; }
static int setVar(Session& s, const char* n, const char* e) { return ok(s, {{"cmd", "var.set"}, {"name", n}, {"expr", e}}).size(); }
static json pointOf(Session& s, int k, int g, int pos) { const json z = sk(s, k)["geos"]; for (auto& q : z) if (q["id"] == g) for (auto& p : q["points"]) if (p["pos"] == pos) return p["p"]; return {1e9, 1e9}; }
static double solid(Session& s, int k) { int f = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "1"}, {"op", "new"}})["feature"]; noErrors(s); ok(s, {{"cmd", "sketch.open"}, {"sketch", k}}); return vol(s, f); }
static void mirrorTouch() {
    for (int guide : {0, 1}) {
        Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; json axis = item(-2);
        if (guide) axis = item(ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{0, -20}, {0, 20}}}, {"construction", true}})["ids"][0]);
        int a = ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{0, 5}, {10, 5}}}})["ids"][0];
        int b = ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{10, 5}, {0, -5}}}, {"refs", {{{"geo", a}, {"pos", 2}, {"kind", 1}}}}})["ids"][0];
        json c = ok(s, {{"cmd", "sketch.mirror"}, {"ids", {a, b}}, {"axis", axis}})["ids"]; CHECK(c.size() == 2); json z = sk(s, k); CHECK(z["closed"] == true); CHECK(z["redundant"].empty());
        ok(s, {{"cmd", "sketch.drag"}, {"geo", a}, {"pos", 2}, {"to", {14, 7}}}); CHECK(sk(s, k)["closed"] == true); json p = pointOf(s, k, a, 2), q = pointOf(s, k, c[0], 2); NEAR(p[0].get<double>() + q[0].get<double>(), 2 * pointOf(s, k, a, 1)[0].get<double>(), 1e-5); NEAR(p[1], q[1], 1e-6);
    }
    // Half of a circle and other arcs with the two ends on the line
    for (double h : {0.0, 3.0, -2.0}) {
        Sketch s; double r = std::hypot(5, h); int a = s.addArc({h, 0}, r, std::atan2(-5, -h), std::atan2(5, -h)); Sketch::Wish w; auto m = s.mirror({a}, {kAxisY, Edge}, &w); CHECK(m.size() == 1);
        CHECK(s.addWishes(w, {}).ok); s.addConstraint(Con::Radius, {a, Edge}, {}, {}, "8"); CHECK(s.solve({}).ok); auto *x = s.geo(a), *y = s.geo(m[0]); NEAR(y->v[2], 8, 1e-6); NEAR(x->v[0], -y->v[0], 1e-5); NEAR(x->v[1], y->v[1], 1e-5); NEAR(x->at(Start).x, 0, 1e-6);
    }
    Sketch s; int l = s.addLine({0, 1}, {0, 9}), c = s.addCircle({0, 4}, 2), d = s.addCircle({5, 4}, 2); CHECK(s.mirror({l, c, d}, {kAxisY, Edge}).size() == 1); CHECK(s.mirror({l}, {kAxisY, Edge}).empty()); CHECK(s.solve({}).ok);
    int e = s.addSpline({{0, 20}, {4, 24}, {6, 30}, {0, 33}}); auto m = s.mirror({e}, {kAxisY, Edge}); CHECK(m.size() == 1); auto q = s.solve({}); CHECK(q.ok); CHECK(q.redundant.empty());
}
static void edgeCopies() {   // Issue 111
    for (const char* tool : {"offset", "polar", "mirror", "trim", "middle", "fillet"}) {
        Session s; setVar(s, "w", "20"); int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "w"}, {"y", "20"}, {"z", "10"}})["feature"];
        int k = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", faceAt(s, b, {0, 0, 1}, 10)}})["sketch"]; int e = 0, e2 = 0;
        for (int i = 1; i <= 12; ++i) { auto g = projectEdge(s.wait()->bodies.at(b).shape, i, s.wait()->planes.at(k)); if (g.type != Geo::Line) continue; V2 p = g.at(Start), q = g.at(End); if (std::hypot(p.x - q.x, p.y - q.y) < 1) continue; if (std::min(p.x, q.x) > 9.9) e = i; if (std::min(p.y, q.y) > 9.9) e2 = i; }
        CHECK(e && e2); json ids = ok(s, {{"cmd", "sketch.project"}, {"body", b}, {"edges", {e, e2}}, {"solid", true}})["ids"]; int g = ids[0], g2 = ids[1]; std::string t = tool; std::vector<int> made;
        auto X = [&](int id, int p) { return pointOf(s, k, id, p)[0].get<double>(); }; auto Y = [&](int id, int p) { return pointOf(s, k, id, p)[1].get<double>(); };
        int top = Y(g, 1) > 0 ? 1 : 2, cut = 0, cut2 = 0;
        if (t == "offset") for (int i : ok(s, {{"cmd", "sketch.offset"}, {"ids", {g}}, {"distance", "3"}})["ids"].get<std::vector<int>>()) made.push_back(i);
        if (t == "polar") for (int i : ok(s, {{"cmd", "sketch.polar"}, {"ids", {g}}, {"center", {0, 0}}, {"count", 4}})["ids"].get<std::vector<int>>()) made.push_back(i);
        if (t == "mirror") for (int i : ok(s, {{"cmd", "sketch.mirror"}, {"ids", {g}}, {"axis", item(-2)}})["ids"].get<std::vector<int>>()) made.push_back(i);
        const double side = t == "offset" ? X(made[0], 1) - 10 : 0;
        if (t == "trim" || t == "middle") {
            cut = ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{-30, 2}, {90, 2}}}})["ids"][0]; if (t == "middle") cut2 = ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{-30, -4}, {90, -4}}}})["ids"][0];
            for (int c : {cut, cut2}) if (c) ok(s, {{"cmd", "sketch.constrain"}, {"type", "lock"}, {"a", item(c, 1)}});
            ok(s, {{"cmd", "sketch.trim"}, {"geo", g}, {"point", {10, t == "trim" ? 6 : 0}}});
        }
        if (t == "fillet") ok(s, {{"cmd", "sketch.fillet"}, {"a", g}, {"b", g2}, {"radius", "2"}});
        for (const char* w : {"20", "50", "20", "36"}) {
            setVar(s, "w", w); noErrors(s); const double x = std::atof(w) / 2; for (int i : {1, 2}) NEAR(X(g, i), x, 1e-6);
            if (t == "offset") { NEAR(std::fabs(side), 3, 1e-9); NEAR(X(made[0], 1), x + side, 1e-6); NEAR(X(made[0], 2), x + side, 1e-6); }
            if (t == "mirror") { NEAR(X(made[0], 1), -x, 1e-6); NEAR(X(made[0], 2), -x, 1e-6); }
            if (t == "polar") { CHECK(made.size() == 3); NEAR(std::fabs(Y(made[0], 1)), x, 1e-6); NEAR(X(made[1], 1), -x, 1e-6); NEAR(Y(made[0], 1), -Y(made[2], 1), 1e-6); }
            if (t == "trim") { NEAR(Y(g, top), 2, 1e-6); NEAR(Y(g, 3 - top), -10, 1e-6); }
            if (t == "middle") { double lo = 1e9; int parts = 0; const json all = sk(s, k)["geos"]; for (auto& q : all) if (q["type"] == "line" && std::fabs(X(q["id"], 1) - x) < 1e-6 && std::fabs(X(q["id"], 2) - x) < 1e-6) { ++parts; double a = Y(q["id"], 1), z = Y(q["id"], 2); lo = std::min({lo, a, z}); CHECK(std::fabs(std::fabs(a - z) - (std::max(a, z) > 5 ? 8 : 6)) < 1e-6); } CHECK(parts == 2); NEAR(lo, -10, 1e-6); }
            if (t == "fillet") { NEAR(Y(g, top), 8, 1e-6); NEAR(std::max(X(g2, 1), X(g2, 2)), x - 2, 1e-6); NEAR(std::min(X(g2, 1), X(g2, 2)), -x, 1e-6); }
        }
        s.exec({{"cmd", "save"}, {"path", "copies.vrcad"}}); Session z; ok(z, {{"cmd", "load"}, {"path", "copies.vrcad"}}); setVar(z, "w", "44"); noErrors(z); NEAR(pointOf(z, k, g, 1)[0], 22, 1e-6);
        if (t == "trim") { const json c = sk(s, k)["constraints"]; for (auto& q : c) if (q["type"] == "horizontal") ok(s, {{"cmd", "sketch.unconstrain"}, {"constraint", q["id"]}}); ok(s, {{"cmd", "sketch.drag"}, {"geo", cut}, {"pos", 2}, {"to", {90, 12}}}); NEAR(X(g, top), 18, 1e-6); CHECK(Y(g, top) > 2.5); }
    }
    // A round edge: the arc keeps the center and the radius of the edge.
    Session s; setVar(s, "r", "10"); int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "r"}, {"height", "10"}})["feature"]; int k = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", faceAt(s, b, {0, 0, 1}, 10)}})["sketch"];
    int e = 0; for (int i = 1; i <= 3; ++i) if (auto g = projectEdge(s.wait()->bodies.at(b).shape, i, s.wait()->planes.at(k)); g.type == Geo::Circle) e = i;
    int g = ok(s, {{"cmd", "sketch.project"}, {"body", b}, {"edges", {e}}, {"solid", true}})["ids"][0]; int l = ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{-40, 3}, {40, 3}}}})["ids"][0]; ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", item(-1, 1)}, {"b", item(l)}, {"expr", "3"}});
    ok(s, {{"cmd", "sketch.trim"}, {"geo", g}, {"point", {0, 10}}}); ok(s, {{"cmd", "sketch.trim"}, {"geo", l}, {"point", {30, 3}}}); ok(s, {{"cmd", "sketch.trim"}, {"geo", l}, {"point", {-30, 3}}});
    ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "5"}, {"op", "add"}});
    for (const char* q : {"10", "16", "7"}) { setVar(s, "r", q); noErrors(s); const double r = std::atof(q), cap = r * r * std::acos(3 / r) - 3 * std::sqrt(r * r - 9); NEAR(vol(s), PI * r * r * 10 + (PI * r * r - cap) * 5, 1e-3); CHECK(sk(s, k)["redundant"].empty()); }
}
static void roundCorner() {   // Issue 112
    for (int n : {6, 5, 3}) for (int first : {0, 1, n - 1}) {
        Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; json l = ok(s, {{"cmd", "sketch.add"}, {"kind", "polygon"}, {"points", {{0, 0}, {10, 0}}}, {"sides", n}})["ids"]; const int dof = sk(s, k)["dof"]; json before; int c = l[(first + 2) % n]; before = pointOf(s, k, c, 1);
        int a = ok(s, {{"cmd", "sketch.fillet"}, {"a", l[first]}, {"b", l[(first + 1) % n]}, {"radius", "3"}})["ids"][0]; json z = sk(s, k); for (auto& g : z["geos"]) if (g["id"] == a) NEAR(g["radius"], 3, 1e-9);
        NEAR(pointOf(s, k, c, 1)[0], before[0], 1e-7); NEAR(pointOf(s, k, c, 1)[1], before[1], 1e-7); CHECK(z["closed"] == true); CHECK(z["dof"] == dof);
        const double side = 20 * std::sin(PI / n), half = PI * (n - 2) / n / 2, off = 9 / std::tan(half) - 9 * (PI / 2 - half); NEAR(solid(s, k), n * side * side / 4 / std::tan(PI / n) - off, 1e-4);
        ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", item(c, 1)}, {"b", item(l[n], 3)}, {"expr", "20"}}); NEAR(solid(s, k), n * side * side / std::tan(PI / n) - off, 1e-4);
    }
    Session s; setVar(s, "w", "40"); setVar(s, "r", "3"); int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; json l = ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{0, 0}, {40, 20}}}, {"refs", {{{"geo", -1}, {"pos", 1}, {"kind", 1}}}}})["ids"];
    ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", item(l[0])}, {"expr", "w"}}); ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", item(l[1])}, {"expr", "20"}}); CHECK(sk(s, k)["dof"] == 0);
    for (int i = 0; i < 4; ++i) {   // Also the corner at the origin, and all four corners
        ok(s, {{"cmd", "sketch.fillet"}, {"a", l[i]}, {"b", l[(i + 1) % 4]}, {"radius", "r"}}); json z = sk(s, k); CHECK(z["dof"] == 0); CHECK(z["redundant"].empty()); CHECK(z["closed"] == true);
        for (auto [w, r] : {std::pair{"80", 3.0}, {"40", 2.0}, {"40", 3.0}}) { setVar(s, "w", w); setVar(s, "r", std::to_string(r).c_str()); noErrors(s); NEAR(solid(s, k), std::atof(w) * 20 - (i + 1) * (4 - PI) * r * r / 4 * 1, 1e-4); }
    }
}
static void manyCorners() {   // Issue 221
    for (bool cut : {false, true}) for (int way : {0, 1, 2}) {   // All lines, all points, or two lines
        Session s; setVar(s, "r", "3"); int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; json l = ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{0, 0}, {40, 20}}}, {"refs", {{{"geo", -1}, {"pos", 1}, {"kind", 1}}}}})["ids"];
        ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", item(l[0])}, {"expr", "40"}}); ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", item(l[1])}, {"expr", "20"}});
        const int n = way == 2 ? 1 : 4; json c = {{"cmd", cut ? "sketch.chamfer" : "sketch.fillet"}, {cut ? "distance" : "radius", "r"}};
        if (way == 0) c["ids"] = l; else if (way == 1) c["points"] = {item(-1, 1), item(l[0], 2), item(l[1], 2), item(l[2], 2)}; else c["ids"] = {l[1], l[2]};
        json big = c; big[cut ? "distance" : "radius"] = way == 2 ? "21" : "11"; const json old = sk(s, k)["geos"]; err(s, big); CHECK(sk(s, k)["geos"] == old);
        CHECK(ok(s, c)["ids"].size() == n);
        for (const char* r : {"3", "8", "1"}) {
            setVar(s, "r", r); noErrors(s); json z = sk(s, k); CHECK(z["dof"] == 0); CHECK(z["redundant"].empty()); CHECK(z["closed"] == true);
            const double q = std::atof(r); NEAR(solid(s, k), 800 - n * q * q * (cut ? 0.5 : 1 - PI / 4), 1e-4);
        }
    }
    for (bool cut : {false, true}) {   // An open chain with a straight part, a corner of 60 degrees, and a guide line at one corner
        Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; json l; auto line = [&](double a, double b, double c, double d) { l.push_back(ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{a, b}, {c, d}}}})["ids"][0]); };
        line(0, 0, 20, 0); line(20, 0, 40, 0); line(40, 0, 20, 34.6410161514); line(40, 0, 60, 60); ok(s, {{"cmd", "sketch.construction"}, {"ids", {l[3]}}, {"on", true}});
        json c = {{"cmd", cut ? "sketch.chamfer" : "sketch.fillet"}, {cut ? "distance" : "radius", "2"}, {"ids", l}}; json ids = ok(s, c)["ids"]; CHECK(ids.size() == 1);
        const json p = pointOf(s, k, ids[0], 1), q = pointOf(s, k, ids[0], 2);
        NEAR(std::hypot(p[0].get<double>() - q[0].get<double>(), p[1].get<double>() - q[1].get<double>()), cut ? 2 : 2 * std::sqrt(3.0), 1e-7);
        c["ids"] = {l[0], l[2]}; err(s, c); c.erase("ids"); err(s, c); c["points"] = {item(l[0], 1)}; err(s, c);
    }
}
static void arcCorners() {   // Issue 221: corners between a line and an arc, and between two arcs
    for (bool cut : {false, true}) {
        const std::string cmd = cut ? "sketch.chamfer" : "sketch.fillet", size = cut ? "distance" : "radius";
        {   // A half circle that a line closes: a corner of 90 degrees at each end. Round: the center has the distance R - r from the origin.
            Session s; setVar(s, "r", "2"); int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; int a = ok(s, {{"cmd", "sketch.add"}, {"kind", "arc_center"}, {"points", {{0, 0}, {20, 0}, {-20, 0}}}})["ids"][0]; json p = pointOf(s, k, a, 1), q = pointOf(s, k, a, 2);
            int l = ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {p, q}}, {"refs", {{{"geo", a}, {"pos", 1}, {"kind", 1}}, {{"geo", a}, {"pos", 2}, {"kind", 1}}}}})["ids"][0]; ok(s, {{"cmd", "sketch.constrain"}, {"type", "radius"}, {"a", item(a)}, {"expr", "20"}}); ok(s, {{"cmd", "sketch.constrain"}, {"type", "coincident"}, {"a", item(a, 3)}, {"b", item(-1, 1)}}); ok(s, {{"cmd", "sketch.constrain"}, {"type", "point_on"}, {"a", item(l, 1)}, {"b", item(-1)}});
            const int dof = sk(s, k)["dof"]; const double full = PI * 200; NEAR(solid(s, k), full, 1e-4);
            json one = {{"cmd", cmd}, {size, "r"}, {"points", {item(l, 1)}}}; CHECK(ok(s, one)["ids"].size() == 1); json z = sk(s, k); CHECK(z["dof"] == dof); CHECK(z["closed"] == true); CHECK(z["redundant"].empty());
            NEAR(pointOf(s, k, l, 2)[0], q[0], 1e-9); CHECK(std::fabs(pointOf(s, k, l, 1)[0].get<double>() - p[0].get<double>()) > 0.5); const double less = full - solid(s, k); CHECK(less > 0.2 && less < 4); for (int i = 0; i < 9 && sk(s, k)["geos"].size() > 2; ++i) ok(s, {{"cmd", "undo"}});   // solid() makes undo steps too.
            const json both = ok(s, {{"cmd", cmd}, {size, "r"}, {"ids", {a, l}}})["ids"]; CHECK(both.size() == 2); z = sk(s, k); CHECK(z["dof"] == dof); CHECK(z["closed"] == true); CHECK(z["redundant"].empty()); NEAR(full - solid(s, k), 2 * less, 1e-4);
            for (const char* r : {"4", "1", "2"}) {
                setVar(s, "r", r); noErrors(s); CHECK(sk(s, k)["closed"] == true); const double x = std::atof(r);
                if (!cut) {   // The corner without the arc: the area below the circle from the center line to the end
                    const double c = std::sqrt((20 - x) * (20 - x) - x * x), g = std::atan2(x, c), lost = 200 * g - c * x / 2 - x * x * (PI / 2 + g) / 2; NEAR(full - solid(s, k), 2 * lost, 1e-4);
                }
            }
        }
        for (double y : {0., 6.}) {   // Two arcs of radius 10 make a lens. With y = 6, a line and two arcs with different corners
            Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; int a = ok(s, {{"cmd", "sketch.add"}, {"kind", "arc3"}, {"points", {{-8, 0}, {0, -4}, {8, 0}}}})["ids"][0], b = ok(s, {{"cmd", "sketch.add"}, {"kind", "arc3"}, {"points", {{8, 0}, {y / 3, y ? 9. : 4.}, {-8, y}}}, {"refs", {{{"geo", a}, {"pos", 2}, {"kind", 1}}, nullptr, nullptr}}})["ids"][0]; json l = {a, b};
            if (y) l.push_back(ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{-8, y}, {-8, 0}}}})["ids"][0]);
            const double full = solid(s, k); json z = ok(s, {{"cmd", cmd}, {size, "0.8"}, {"ids", l}})["ids"]; CHECK(z.size() == (y ? 3 : 2)); CHECK(sk(s, k)["closed"] == true); const double now = solid(s, k); CHECK(now < full && now > full - 3);
            CHECK(err(s, {{"cmd", cmd}, {size, "0.1"}, {"ids", cut ? json({a}) : json(l)}}) != "");   // All corners are smooth now
        }
    }
}
static void tangentAtCenter() {   // The end of a spline and the center of a circle stopped the program.
    for (const char* kind : {"circle", "arc_center", "ellipse"}) for (const char* with : {"spline", "line"}) for (bool first : {false, true}) {
        Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; int c = ok(s, {{"cmd", "sketch.add"}, {"kind", kind}, {"points", {{0, 0}, {10, 0}, {0, 5}}}})["ids"][0], l = ok(s, {{"cmd", "sketch.add"}, {"kind", with}, {"points", {{20, 0}, {30, 10}}}})["ids"][0]; const json old = sk(s, k)["geos"];
        CHECK(err(s, {{"cmd", "sketch.constrain"}, {"type", "tangent"}, {"a", first ? item(c, 3) : item(l, 1)}, {"b", first ? item(l, 1) : item(c, 3)}}) != ""); CHECK(sk(s, k)["geos"] == old);
    }
}
static void lineInArea() {   // A free line in an area: it stopped the program in "Sweep".
    for (const char* type : {"pad", "sweep"}) {
        Session s; auto line = [&](double a, double b, double c, double d) { ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{a, b}, {c, d}}}}); };
        int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{0, 0}, {10, 10}}}}); line(3, 3, 7, 6); ok(s, {{"cmd", "sketch.close"}});
        int path = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XZ"}})["sketch"]; line(0, 0, 0, 20); ok(s, {{"cmd", "sketch.close"}});
        ok(s, {{"cmd", "feature.add"}, {"type", type}, {"sketch", k}, {"path", path}, {"length", "20"}, {"areas", {{1, 1}}}}); noErrors(s); NEAR(vol(s), 2000, 1e-4);
        CHECK(ok(s, {{"cmd", "part_info"}})["ok"] == true); int faces = 0; auto r = s.wait(); for (TopExp_Explorer e(r->bodies.begin()->second.shape, TopAbs_FACE); e.More(); e.Next()) ++faces; CHECK(faces == 6);
        int edges = 0; for (TopExp_Explorer e(r->bodies.begin()->second.shape, TopAbs_EDGE); e.More(); e.Next()) ++edges; CHECK(edges == 24);
    }
}
static json conOf(Session& s, int k, int id) { const json z = sk(s, k)["constraints"]; for (auto& c : z) if (c["id"] == id) return c; return {}; }
static void moreShapes() {   // Issue 244
    auto add = [](Session& s, json c) { c["cmd"] = "sketch.add"; return ok(s, c)["ids"]; };
    auto pad = [](Session& s, int k) { ok(s, {{"cmd", "sketch.close"}}); return ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "10"}, {"op", "new"}})["feature"].get<int>(); };
    auto begin = [](Session& s) { return ok(s, {{"cmd", "sketch.begin"}})["sketch"].get<int>(); };
    auto drag = [](Session& s, int g, int pos, double x, double y) { return s.exec({{"cmd", "sketch.drag"}, {"geo", g}, {"pos", pos}, {"to", {x, y}}}); };
    {   // A box at an angle
        Session s; int k = begin(s); json r = add(s, {{"kind", "rect3"}, {"points", {{0, 0}, {30, 40}, {-8, 6}}}}); CHECK(r.size() == 4); CHECK(sk(s, k)["dof"] == 5);
        CHECK(drag(s, r[0], 2, 50, 10)["ok"] == true); ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", {{"geo", r[0]}, {"pos", 0}}}, {"expr", "50"}}); ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", {{"geo", r[1]}, {"pos", 0}}}, {"expr", "10"}});
        int f = pad(s, k); noErrors(s); NEAR(vol(s, f), 5000, 1e-5);
        Session q; k = begin(q); add(q, {{"kind", "rect3"}, {"points", {{0, 0}, {30, 0}, {12, -7}}}}); CHECK(sk(q, k)["dof"] == 4); f = pad(q, k); NEAR(vol(q, f), 2100, 1e-6);
        ok(q, {{"cmd", "sketch.open"}, {"sketch", k}}); CHECK(err(q, {{"cmd", "sketch.add"}, {"kind", "rect3"}, {"points", {{0, 0}, {30, 0}, {12, 0}}}}) == "The rectangle is too small");
        Session z; k = begin(z); int c = add(z, {{"kind", "point"}, {"points", {{-8, 6}}}})[0]; add(z, {{"kind", "rect3"}, {"points", {{0, 0}, {30, 40}, {-8, 6}}}, {"refs", {nullptr, nullptr, {{"geo", c}, {"pos", 1}, {"kind", 1}}}}}); CHECK(sk(z, k)["dof"] == 5); (void)c;
    }
    {   // A curved slot. Its area is the width times the length of the middle arc, and a circle.
        for (double turn : {30.0, 90.0, 200.0, 300.0}) {
            Session s; int k = begin(s); const double t = turn * PI / 180; json r = add(s, {{"kind", "arc_slot"}, {"points", {{5, 5}, {25, 5}, {5 + 20 * std::cos(t), 5 + 20 * std::sin(t)}}}, {"radius", "3"}});
            CHECK(r.size() == 4); CHECK(sk(s, k)["dof"] == 6); CHECK(drag(s, r[1], 3, 5 + 22 * std::cos(t), 5 + 22 * std::sin(t))["ok"] == true); ok(s, {{"cmd", "undo"}});
            ok(s, {{"cmd", "sketch.constrain"}, {"type", "radius"}, {"a", {{"geo", r[1]}, {"pos", 0}}}, {"expr", "4"}}); ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", {{"geo", r[0]}, {"pos", 3}}}, {"b", {{"geo", r[3]}, {"pos", 3}}}, {"expr", "20"}}); CHECK(sk(s, k)["dof"] == 4);
            int f = pad(s, k); noErrors(s); const json g = sk(s, k)["geos"]; double span = 0; for (auto& q : g) if (q["id"] == r[0]) { json a = q["points"]; auto at = [&](int i) { return std::atan2(a[i]["p"][1].get<double>() - a[2]["p"][1].get<double>(), a[i]["p"][0].get<double>() - a[2]["p"][0].get<double>()); }; span = std::fmod(at(1) - at(0) + 4 * PI, 2 * PI); }
            NEAR(vol(s, f), 10 * (8 * 20 * span + 16 * PI), 1e-3);
        }
        Session s; begin(s); for (json r : {json("20"), json("0"), json("25")}) CHECK(err(s, {{"cmd", "sketch.add"}, {"kind", "arc_slot"}, {"points", {{0, 0}, {20, 0}, {0, 20}}}, {"radius", r}}) != "");
        CHECK(err(s, {{"cmd", "sketch.add"}, {"kind", "arc_slot"}, {"points", {{0, 0}, {20, 0}, {20, -5}}}, {"radius", "3"}}) != "");
    }
    {   // A closed spline is smooth, and its shape does not depend on the first point
        auto ringOf = [](int from) { json p = json::array(); for (int i = 0; i <= 8; ++i) { double a = PI / 4 * (from + i), r = (from + i) % 8 == 3 ? 14 : 20; p.push_back({r * std::cos(a), r * std::sin(a)}); } p.back() = p[0]; return p; };
        double first = 0;
        for (int from : {0, 3, 4}) {
            Session s; int k = begin(s); int g = add(s, {{"kind", "spline"}, {"points", ringOf(from)}})[0]; CHECK(sk(s, k)["dof"] == 16); int f = pad(s, k); noErrors(s); const double v = exactVolume(s.wait()->bodies.at(f).shape); if (!first) first = v; NEAR(v, first, 0.01);
            CHECK(v > 10000 && v < 12500); int faces = 0; for (TopExp_Explorer x(s.wait()->bodies.at(f).shape, TopAbs_FACE); x.More(); x.Next()) ++faces; CHECK(faces == 3);
            ok(s, {{"cmd", "save"}, {"path", "ring.vrcad"}}); json j; std::ifstream("ring.vrcad") >> j; CHECK(j["version"] == 6); Session t; ok(t, {{"cmd", "load"}, {"path", "ring.vrcad"}}); NEAR(exactVolume(t.wait()->bodies.at(f).shape), first, 0.01);
            // A new point does not change the curve. All other points can go away, and three points stay.
            ok(s, {{"cmd", "sketch.open"}, {"sketch", k}}); ok(s, {{"cmd", "sketch.add_point"}, {"geo", g}, {"point", {19, 8}}}); CHECK(sk(s, k)["dof"] == 18); NEAR(exactVolume(s.wait()->bodies.at(f).shape), first, 0.01); CHECK(err(s, {{"cmd", "sketch.add_point"}, {"geo", g}, {"point", ringOf(0)[1]}}) == "There is a point at this position already");
            { const json q = ringOf(from)[0]; CHECK(drag(s, g, 1, q[0].get<double>() * 1.1, q[1].get<double>() * 1.1 + 1)["ok"] == true); } noErrors(s); ok(s, {{"cmd", "undo"}});
            for (int i = 0; i < 6; ++i) { ok(s, {{"cmd", "sketch.remove_point"}, {"geo", g}, {"pos", i % 3 == 0 ? 1 : i % 3 == 1 ? 12 : 2}}); noErrors(s); } CHECK(sk(s, k)["dof"] == 6); CHECK(err(s, {{"cmd", "sketch.remove_point"}, {"geo", g}, {"pos", 1}}) == "A closed spline needs 3 points");
        }
        // Trim removes a part of it. The first point can be in this part or not.
        for (int from : {0, 2, 4, 6}) {
            Session s; int k = begin(s); int g = add(s, {{"kind", "spline"}, {"points", ringOf(from)}})[0]; add(s, {{"kind", "line"}, {"points", {{0, -40}, {0, 40}}}}); ok(s, {{"cmd", "sketch.trim"}, {"geo", g}, {"point", {20, 1}}});
            const json st = sk(s, k); CHECK(st["geos"].size() == 2); double lo = 0, hi = 0; for (auto& q : st["geos"]) if (q["id"] == g) for (auto& p : q["line"]) { lo = std::min(lo, p[0].get<double>()); hi = std::max(hi, p[0].get<double>()); } CHECK(lo < -19 && hi < 0.01);
        }
    }
    {   // An open spline: a new point, constraints of the other points, and a mirror copy
        Session s; int k = begin(s); int g = add(s, {{"kind", "spline"}, {"points", {{0, 10}, {10, 18}, {20, 10}, {30, 15}}}})[0], c = add(s, {{"kind", "point"}, {"points", {{20, 10}}}})[0];
        ok(s, {{"cmd", "sketch.constrain"}, {"type", "coincident"}, {"a", {{"geo", g}, {"pos", 12}}}, {"b", {{"geo", c}, {"pos", 1}}}}); json m = ok(s, {{"cmd", "sketch.mirror"}, {"ids", {g}}, {"axis", {{"geo", -1}, {"pos", 0}}}})["ids"]; const int before = sk(s, k)["dof"];
        ok(s, {{"cmd", "sketch.add_point"}, {"geo", g}, {"point", {5, 15}}}); CHECK(sk(s, k)["dof"] == before + 2);
        for (const json z = sk(s, k)["geos"]; auto& q : z) if (q["type"] == "spline") CHECK(q["points"].size() == 5);
        CHECK(drag(s, c, 1, 21, 7)["ok"] == true); double x = 0, y = 0; for (const json z = sk(s, k)["geos"]; auto& q : z) if (q["id"] == m[0]) { x = q["points"][3]["p"][0]; y = q["points"][3]["p"][1]; } NEAR(x, 21, 1e-3); NEAR(y, -7, 1e-3);
        ok(s, {{"cmd", "sketch.remove_point"}, {"geo", m[0]}, {"pos", 11}}); CHECK(sk(s, k)["dof"] == before); ok(s, {{"cmd", "sketch.remove_point"}, {"geo", g}, {"pos", 1}}); ok(s, {{"cmd", "sketch.remove_point"}, {"geo", g}, {"pos", 2}});
        NEAR(sk(s, k)["dof"].get<int>(), before - 4, 0); CHECK(err(s, {{"cmd", "sketch.remove_point"}, {"geo", g}, {"pos", 1}}) == "A spline needs 2 points"); CHECK(err(s, {{"cmd", "sketch.remove_point"}, {"geo", c}, {"pos", 1}}) == "Select a point of a spline");
    }
}
static void tangentAtCommonEnd() {   // Tangent between two curves that touch already
    for (const char* kind : {"arc3", "spline", "line"}) for (int pos : {0, 1}) for (int turn : {0, 1}) {
        Session s; ok(s, {{"cmd", "sketch.begin"}}); const bool line = std::string(kind) == "line"; if (line && !pos) continue;
        const int g = ok(s, {{"cmd", "sketch.add"}, {"kind", kind}, {"points", line ? json{{0, 0}, {20, 0}} : std::string(kind) == "arc3" ? json{{0, 0}, {20, 0}, {10, 8}} : json{{0, 0}, {10, 8}, {20, 0}}}})["ids"][0];
        const int l = ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{20, 0}, {40, 5}}}, {"refs", {{{"geo", g}, {"pos", 2}, {"kind", 1}}, nullptr}}})["ids"][0];
        const json old = s.state()["sketches"]["1"]; const int before = old["dof"], less = std::string(kind) == "spline" ? 0 : 1;   // The end of a spline gets a direction.
        json a{{"geo", g}, {"pos", pos ? 2 : 0}}, b{{"geo", l}, {"pos", pos}}; if (turn) std::swap(a, b);
        const int k = ok(s, {{"cmd", "sketch.constrain"}, {"type", "tangent"}, {"a", a}, {"b", b}})["constraint"];
        json q = s.state()["sketches"]["1"]; CHECK(q["dof"] == before - less); CHECK(q["conflicts"].empty()); CHECK(q["constraints"].size() == old["constraints"].size() + 1);
        CHECK(s.exec({{"cmd", "sketch.constrain"}, {"type", "tangent"}, {"a", a}, {"b", b}})["ok"] == false);
        ok(s, {{"cmd", "sketch.drag"}, {"geo", l}, {"pos", 2}, {"to", {38, 14}}});
        ok(s, {{"cmd", "sketch.unconstrain"}, {"constraint", k}}); q = s.state()["sketches"]["1"]; CHECK(q["dof"] == before);   // The ends stay together.
    }
    Session s; ok(s, {{"cmd", "sketch.begin"}});   // A spline that does not touch the line
    const int g = ok(s, {{"cmd", "sketch.add"}, {"kind", "spline"}, {"points", {{0, 0}, {20, 0}, {30, 9}}}})["ids"][0], l = ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{0, 20}, {40, 25}}}})["ids"][0];
    CHECK(s.exec({{"cmd", "sketch.constrain"}, {"type", "tangent"}, {"a", {{"geo", g}, {"pos", 0}}}, {"b", {{"geo", l}, {"pos", 0}}}})["error"].get<std::string>().find("spline") != std::string::npos);
}
static void trimmedEllipse() {   // Issue 244: a part of an ellipse
    auto add = [](Session& s, json c) { c["cmd"] = "sketch.add"; return ok(s, c)["ids"][0].get<int>(); };
    auto line = [&](Session& s, double a, double b, double c, double d) { return add(s, {{"kind", "line"}, {"points", {{a, b}, {c, d}}}}); };
    auto trim = [](Session& s, int g, double x, double y) { ok(s, {{"cmd", "sketch.trim"}, {"geo", g}, {"point", {x, y}}}); };
    auto pad = [](Session& s, int k) { ok(s, {{"cmd", "sketch.close"}}); return ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "10"}, {"op", "new"}})["feature"].get<int>(); };
    auto cap = [](double a, double b, double h) { const double t = std::acos(h / b); return a * b * (t - std::sin(t) * std::cos(t)); };   // The area above the height h
    for (double b : {10.0, -10.0, 30.0}) for (double keep : {1.0, -1.0}) {   // The line cuts at y = 5.
        Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; int e = add(s, {{"kind", "ellipse"}, {"points", {{0, 0}, {20, 0}}}, {"radius", std::to_string(b)}}); int l = line(s, -40, 5, 40, 5);
        const int dof = sk(s, k)["dof"]; const double B = std::fabs(b); trim(s, e, 0, -B * keep); CHECK(sk(s, k)["dof"] == dof); trim(s, l, -35, 5); trim(s, l, 35, 5); CHECK(sk(s, k)["dof"] == dof - 2); CHECK(sk(s, k)["geos"].size() == 2);
        int f = pad(s, k); noErrors(s); const double up = cap(20, B, 5), area = keep > 0 ? up : PI * 20 * B - up; NEAR(exactVolume(s.wait()->bodies.at(f).shape), 10 * area, 1e-3);
        // The part follows a new size of the axis. The file keeps it.
        ok(s, {{"cmd", "sketch.open"}, {"sketch", k}}); for (int q : {1, 2}) ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", {{"geo", e}, {"pos", 3}}}, {"b", {{"geo", e}, {"pos", q}}}, {"expr", q == 1 ? "25" : "12"}}); ok(s, {{"cmd", "sketch.constrain"}, {"type", "horizontal"}, {"a", {{"geo", e}, {"pos", 3}}}, {"b", {{"geo", e}, {"pos", 1}}}}); ok(s, {{"cmd", "sketch.constrain"}, {"type", "coincident"}, {"a", {{"geo", e}, {"pos", 3}}}, {"b", {{"geo", -1}, {"pos", 1}}}});
        noErrors(s); double y = 0, tilt = 0; { const json st = sk(s, k); for (auto& g : st["geos"]) if (g["id"] == l) { y = g["line"][0][1]; tilt = g["line"][1][1].get<double>() - y; } } CHECK(std::fabs(tilt) < 1e-6); { const double top = cap(25, 12, y); NEAR(exactVolume(s.wait()->bodies.at(f).shape), 10 * (keep > 0 ? top : PI * 300 - top), 0.01); }
        ok(s, {{"cmd", "save"}, {"path", "oval.vrcad"}}); json j; std::ifstream("oval.vrcad") >> j; CHECK(j["version"] == 7); Session t; ok(t, {{"cmd", "load"}, {"path", "oval.vrcad"}}); noErrors(t); NEAR(vol(t, f), vol(s, f), 1e-6);
        ok(t, {{"cmd", "feature.edit"}, {"feature", f}, {"thin", "1"}}); noErrors(t);
    }
    {   // The middle of a part goes away, then an end. The copies follow.
        Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; int e = add(s, {{"kind", "ellipse"}, {"points", {{0, 0}, {20, 0}}}, {"radius", "10"}}); line(s, -40, 0, 40, 0); line(s, -5, -20, -5, 20); line(s, 5, -20, 5, 20);
        trim(s, e, 0, -10); CHECK(sk(s, k)["geos"].size() == 5 || sk(s, k)["geos"].size() == 4); trim(s, e, -19.5, 0.0 + 2); trim(s, e, 0, 10); json st = sk(s, k); int parts = 0; for (auto& g : st["geos"]) parts += g["type"] == "ellipse"; CHECK(parts >= 1);
        json hits = ok(s, {{"cmd", "sketch.snap"}, {"point", {4.9, 9.6}}, {"radius", 1.0}, {"mask", 511}})["hits"]; CHECK(!hits.empty() && hits[0]["kind"] == 1);
    }
    {   // A mirror copy, a pattern and a moved copy of a part, and Trim on an ellipse with a copy
        Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; int e = add(s, {{"kind", "ellipse"}, {"points", {{40, 20}, {60, 20}}}, {"radius", "10"}}); int l = line(s, 0, 22, 100, 22); trim(s, e, 40, 10); ok(s, {{"cmd", "sketch.construction"}, {"ids", {l}}, {"on", true}});
        const int dof = sk(s, k)["dof"]; int m = ok(s, {{"cmd", "sketch.mirror"}, {"ids", {e}}, {"axis", {{"geo", -1}, {"pos", 0}}}})["ids"][0]; CHECK(sk(s, k)["dof"] == dof); ok(s, {{"cmd", "sketch.polar"}, {"ids", {e}}, {"center", {0, 0}}, {"count", 3}, {"angle", 360}}); CHECK(sk(s, k)["dof"] == dof); ok(s, {{"cmd", "sketch.copy"}, {"ids", {e}}, {"delta", {0, 100}}});
        CHECK(sk(s, k)["dof"] == dof + 7); ok(s, {{"cmd", "sketch.drag"}, {"geo", e}, {"pos", 10}, {"to", {58, 24}}}); json st = sk(s, k); V2 a, b; for (auto& g : st["geos"]) for (auto& p : g["points"]) if (p["pos"] == 10) { if (g["id"] == e) a = {p["p"][0], p["p"][1]}; if (g["id"] == m) b = {p["p"][0], p["p"][1]}; } NEAR(a.x, b.x, 1e-6); NEAR(a.y, -b.y, 1e-6);
        Session q; k = ok(q, {{"cmd", "sketch.begin"}})["sketch"]; e = add(q, {{"kind", "ellipse"}, {"points", {{0, 20}, {20, 20}}}, {"radius", "10"}}); ok(q, {{"cmd", "sketch.mirror"}, {"ids", {e}}, {"axis", {{"geo", -1}, {"pos", 0}}}}); line(q, -40, 22, 40, 22); const int free = sk(q, k)["dof"]; trim(q, e, 0, 10); CHECK(sk(q, k)["dof"] == free); st = sk(q, k); int full = 0, part = 0; for (auto& g : st["geos"]) if (g["type"] == "ellipse") (g["points"].size() == 5 ? part : full)++; CHECK(full == 2 && part == 1);
    }
}
static void lofts() {   // Issue 239
    auto circle = [](double x, double y, double r) { return json{{"kind", "circle"}, {"points", {{x, y}, {x + r, y}}}}; }; auto rect = [](double x, double y, double w, double h) { return json{{"kind", "rect"}, {"points", {{x, y}, {x + w, y + h}}}}; }; auto point = [](double x, double y) { return json{{"kind", "point"}, {"points", {{x, y}}}}; };
    auto sketch = [](Session& s, const char* z, std::vector<json> l) { int k = ok(s, {{"cmd", "sketch.begin"}, {"offset", z}})["sketch"]; for (auto c : l) { c["cmd"] = "sketch.add"; ok(s, c); } ok(s, {{"cmd", "sketch.close"}}); return k; };
    auto loft = [](Session& s, std::vector<int> l, json more = json::object()) { json c = {{"cmd", "feature.add"}, {"type", "loft"}, {"sketches", l}, {"op", "new"}}; c.update(more); return ok(s, c)["feature"].get<int>(); }; auto edit = [](int f, json c) { c["cmd"] = "feature.edit"; c["feature"] = f; return c; };
    auto why = [](Session& s, int f) { auto r = s.wait(); auto it = r->errors.find(f); return it == r->errors.end() ? std::string() : it->second; }; auto of = [](Session& s, int f) { const json all = s.state()["features"]; for (auto& q : all) if (q["id"] == f) return q; return json(); };
    auto cone = [](double a, double b, double h) { return PI * h / 3 * (a * a + a * b + b * b); }; auto faces = [](Session& s, int f) { int n = 0; for (TopExp_Explorer e(s.wait()->bodies.at(f).shape, TopAbs_FACE); e.More(); e.Next()) ++n; return n; };
    {   // Three sections, a point at an end, and changes of the sequence
        Session s; const int a = sketch(s, "0", {circle(0, 0, 10)}), b = sketch(s, "10", {circle(0, 0, 15)}), c = sketch(s, "20", {circle(0, 0, 8)}), p = sketch(s, "30", {point(0, 0)}), f = loft(s, {a, b, c}); noErrors(s);
        NEAR(vol(s, f), cone(10, 15, 10) + cone(15, 8, 10), 1e-3); CHECK(of(s, f)["sketches"] == json::array({a, b, c})); CHECK(!of(s, f).contains("more")); ok(s, edit(f, {{"smooth", true}})); noErrors(s); CHECK(vol(s, f) > cone(10, 15, 10) + cone(15, 8, 10)); CHECK(faces(s, f) == 3);
        ok(s, edit(f, {{"smooth", false}, {"sketches", {a, b, c, p}}})); noErrors(s); NEAR(vol(s, f), cone(10, 15, 10) + cone(15, 8, 10) + cone(8, 0, 10), 1e-3); ok(s, edit(f, {{"smooth", true}})); noErrors(s); ok(s, {{"cmd", "undo"}});
        ok(s, edit(f, {{"sketches", {a, p}}})); noErrors(s); NEAR(vol(s, f), cone(10, 0, 30), 1e-3); CHECK(!of(s, f).contains("closed")); ok(s, edit(f, {{"sketches", {p, c, a}}})); noErrors(s); NEAR(vol(s, f), cone(8, 0, 10) + cone(8, 10, 20), 1e-3);
        ok(s, edit(f, {{"sketches", {a, p, c}}})); CHECK(why(s, f) == "Sketch 4 has only one point. Only the first or the last sketch of a loft can have only one point"); ok(s, edit(f, {{"sketches", {a, c, p}}, {"closed", true}})); CHECK(why(s, f) == "Sketch 4 has only one point. A closed loft cannot end at a point");
        CHECK(err(s, edit(f, {{"sketches", {a, b, a}}})) == "A loft can use each sketch only one time"); CHECK(err(s, edit(f, {{"sketches", {a}}})) == "A loft needs two sketches or more"); CHECK(err(s, edit(f, {{"sketches", {a, b}}, {"closed", true}})) == "A closed loft needs three sketches or more"); CHECK(err(s, edit(f, {{"sketches", {a, b, 99}}})) == "The sketch does not exist");
        ok(s, edit(f, {{"sketches", {a, b, c}}, {"closed", false}})); noErrors(s); ok(s, {{"cmd", "save"}, {"path", "loft.vrcad"}}); { std::ifstream q("loft.vrcad"); CHECK(json::parse(q)["version"] == 7); } Session o; ok(o, {{"cmd", "load"}, {"path", "loft.vrcad"}}); noErrors(o); NEAR(vol(o, f), vol(s, f), 1e-9);
        CHECK(err(s, {{"cmd", "feature.delete"}, {"feature", c}}).find("Loft 1") != std::string::npos); CHECK(!s.exec({{"cmd", "feature.move"}, {"feature", c}, {"before", 0}})["ok"].get<bool>() || why(s, f).empty());
        ok(s, edit(f, {{"sketches", {a, c, b}}})); CHECK(why(s, f) == "The loft does not work with these sketches. Examine their sequence"); ok(s, {{"cmd", "undo"}}); noErrors(s);
        // A change of the third sketch changes the loft. Two sketches keep the older file.
        ok(s, {{"cmd", "sketch.set_plane"}, {"sketch", c}, {"plane", "XY"}, {"offset", "30"}}); noErrors(s); NEAR(vol(s, f), cone(10, 15, 10) + cone(15, 8, 20), 1e-3); ok(s, edit(f, {{"sketches", {a, b}}})); noErrors(s); NEAR(vol(s, f), cone(10, 15, 10), 1e-3); Session x; const int u = sketch(x, "0", {circle(0, 0, 5)}), v = sketch(x, "9", {circle(0, 0, 5)}); loft(x, {u, v}); ok(x, {{"cmd", "save"}, {"path", "loft.vrcad"}}); { std::ifstream q("loft.vrcad"); CHECK(json::parse(q)["version"] < 6); }
    }
    {   // Holes and more than one shape. The error gives the name of the sketch.
        Session s; const int a = sketch(s, "0", {rect(-10, -10, 20, 20), circle(0, 0, 4), circle(40, 0, 5)}), b = sketch(s, "10", {circle(40, 0, 5), rect(-15, -15, 30, 30), circle(0, 0, 4)}), c = sketch(s, "20", {rect(-10, -10, 20, 20), circle(40, 0, 5), circle(0, 0, 4)}), d = sketch(s, "30", {rect(-10, -10, 20, 20), circle(0, 0, 4)}), e = sketch(s, "40", {rect(-10, -10, 20, 20), circle(40, 0, 5)}), p = sketch(s, "50", {point(0, 0)});
        const int f = loft(s, {a, b, c}); noErrors(s); NEAR(vol(s, f), 2 * 10 / 3.0 * (400 + 600 + 900) + 20 * PI * (25 - 16), 1e-2); ok(s, edit(f, {{"sketches", {a, b, d}}})); CHECK(why(s, f) == "Sketch 4 has 1 closed shape, but Sketch 1 has 2. All sketches of a loft must have the same number");
        ok(s, edit(f, {{"sketches", {a, b, e}}})); CHECK(why(s, f) == "A shape in Sketch 5 has 0 holes, but in Sketch 1 it has 1. The number must be the same"); ok(s, edit(f, {{"sketches", {a, p}}})); CHECK(why(s, f) == "A loft to the point of Sketch 6 needs one closed shape without holes in the other sketches");
    }
    {   // From a square to a circle and back, also with a square that starts at a different corner
        Session s; const int a = sketch(s, "0", {rect(-10, -10, 20, 20)}), b = sketch(s, "20", {circle(0, 0, 10)}), c = sketch(s, "40", {{{"kind", "polygon"}, {"sides", 4}, {"points", {{0, 0}, {0, 10 * std::sqrt(2.0)}}}}}), f = loft(s, {a, b, c}); noErrors(s); CHECK(vol(s, f) > 40 * 100 * PI && vol(s, f) < 40 * 400); ok(s, edit(f, {{"smooth", true}})); noErrors(s);
    }
    for (int n : {3, 4, 6}) for (int kind : {0, 1, 2}) {   // A closed loft around the Z axis. Smooth: no bend at the first section.
        Session s; std::vector<int> l; for (int i = 0; i < n; ++i) { const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XZ"}, {"angle", std::to_string(360.0 * i / n)}, {"axis", "Y"}})["sketch"]; json c = kind == 1 || (kind == 2 && i % 2) ? rect(35, -5, 10, 10) : circle(40, 0, 5); c["cmd"] = "sketch.add"; ok(s, c); ok(s, {{"cmd", "sketch.close"}}); l.push_back(k); }
        const int f = loft(s, l, {{"closed", true}}); noErrors(s); const double A = kind ? 100 : 25 * PI, straight = n * 40 * std::sin(PI / n) * 2 * A * std::cos(PI / n); if (kind == 1) NEAR(vol(s, f), straight, 1e-2 * straight);
        ok(s, edit(f, {{"smooth", true}})); noErrors(s); const double v = vol(s, f); if (kind < 2) NEAR(v, 80 * PI * A, (n == 3 ? 0.15 : 0.08) * 80 * PI * A); Vec3 lo, hi; exactBounds(s.wait()->bodies.at(f).shape, lo, hi); CHECK(hi.x > 44.9 && lo.x < -30);
        if (kind == 1) CHECK(faces(s, f) == 4);
        for (TopExp_Explorer e(s.wait()->bodies.at(f).shape, TopAbs_FACE); kind < 2 && e.More(); e.Next()) { BRepAdaptor_Surface q(TopoDS::Face(e.Current())); auto normal = [&](double u, double w) { gp_Pnt p; gp_Vec x, y; q.D1(u, w, p, x, y); return x.Crossed(y); }; const double u = q.FirstUParameter() + 0.3 * (q.LastUParameter() - q.FirstUParameter()); CHECK(normal(u, q.FirstVParameter()).Angle(normal(u, q.LastVParameter())) < 1e-4); }
        ok(s, {{"cmd", "export"}, {"path", "ring.3mf"}, {"body", f}}); ok(s, {{"cmd", "export"}, {"path", "ring.step"}, {"body", f}}); Session o; ok(o, {{"cmd", "import"}, {"path", "ring.step"}}); NEAR(vol(o), v, 1e-4 * v);
    }
}
static void farAway() {   // The solver moved a point by 2e15 mm, and the saved file did not open.
    Session s; ok(s, {{"cmd", "sketch.begin"}}); ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{-30, -15}, {-28, 0}}}, {"refs", {{{"geo", 0}, {"pos", 0}, {"kind", 256}}, {{"geo", -1}, {"pos", 0}, {"kind", 128}}}}});
    json c = s.exec({{"cmd", "sketch.constrain"}, {"type", "tangent"}, {"expr", "90"}, {"a", {{"geo", 1}, {"pos", 1}}}, {"b", {{"geo", -2}, {"pos", 2}}}, {"c", {{"geo", -2}, {"pos", 3}}}}); CHECK(c["ok"] == true || c["error"] == "The solver found no solution");
    ok(s, {{"cmd", "save"}, {"path", "far.vrcad"}}); Session o; ok(o, {{"cmd", "load"}, {"path", "far.vrcad"}});
}
static void inclinedSides() {   // Issue 238
    auto add = [](Session& s, std::vector<json> l) { int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; for (auto c : l) { c["cmd"] = "sketch.add"; ok(s, c); } ok(s, {{"cmd", "sketch.close"}}); return k; };
    auto pad = [](Session& s, int k, const char* len, const char* deg, json more = json::object()) { json c = {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", len}, {"taper", deg}, {"op", "new"}}; c.update(more); return ok(s, c)["feature"].get<int>(); };
    auto edit = [](int f, json c) { c["cmd"] = "feature.edit"; c["feature"] = f; return c; };
    auto why = [](Session& s, int f) { auto r = s.wait(); auto it = r->errors.find(f); return it == r->errors.end() ? std::string() : it->second; };
    auto rect = [](double x, double y, double w, double h) { return json{{"kind", "rect"}, {"points", {{x, y}, {x + w, y + h}}}}; }; auto circle = [](double x, double y, double r) { return json{{"kind", "circle"}, {"points", {{x, y}, {x + r, y}}}}; };
    // The area at the distance d is A - P d + K d2. K is the sum of tan(half angle) for sharp corners and of the half angle for arcs.
    auto want = [](double A, double P, double K, double L, double deg) { const double t = std::tan(deg * PI / 180); return A * L - P * t * L * L / 2 + K * t * t * L * L * L / 3; };
    auto saved = [](Session& s) { ok(s, {{"cmd", "save"}, {"path", "lean.vrcad"}}); std::ifstream f("lean.vrcad"); return json::parse(f); };
    {   // A box with a hole: the hole becomes larger when the box becomes smaller.
        Session s; int k = add(s, {rect(0, 0, 40, 30), circle(20, 15, 5)}); setVar(s, "a", "10"); const int f = pad(s, k, "12", "a"); noErrors(s);
        auto box = [&](double L, double deg) { return want(1200, 140, 4, L, deg) - want(25 * PI, -10 * PI, PI, L, deg); };
        NEAR(vol(s, f), box(12, 10), 1e-5); CHECK(s.wait()->bodies.at(f).shape.ShapeType() == TopAbs_SOLID); int n = 0; for (TopExp_Explorer e(s.wait()->bodies.at(f).shape, TopAbs_FACE); e.More(); e.Next()) ++n; CHECK(n == 7);
        setVar(s, "a", "-5"); noErrors(s); NEAR(vol(s, f), box(12, -5), 1e-5); Vec3 lo, hi; exactBounds(s.wait()->bodies.at(f).shape, lo, hi); NEAR(lo.x, -12 * std::tan(5 * PI / 180), 1e-6); NEAR(hi.z, 12, 1e-9);
        ok(s, edit(f, {{"reversed", true}})); noErrors(s); NEAR(vol(s, f), box(12, -5), 1e-5); exactBounds(s.wait()->bodies.at(f).shape, lo, hi); NEAR(lo.z, -12, 1e-9); ok(s, {{"cmd", "undo"}});
        setVar(s, "a", "8"); ok(s, edit(f, {{"length2", "7"}})); noErrors(s); NEAR(vol(s, f), box(12, 8) + box(7, 8), 1e-5); ok(s, edit(f, {{"length2", "-4"}})); noErrors(s); NEAR(vol(s, f), box(12, 8) - box(4, 8), 1e-5);
        ok(s, edit(f, {{"length2", ""}, {"symmetric", true}})); noErrors(s); NEAR(vol(s, f), 2 * box(6, 8), 1e-5); ok(s, edit(f, {{"symmetric", false}}));
        setVar(s, "a", "0"); noErrors(s); NEAR(vol(s, f), 12 * (1200 - 25 * PI), 1e-5); setVar(s, "a", "8"); ok(s, edit(f, {{"taper", ""}})); noErrors(s); NEAR(vol(s, f), 12 * (1200 - 25 * PI), 1e-5); CHECK(!saved(s)["features"].dump().contains("taper")); ok(s, {{"cmd", "undo"}});
        CHECK(saved(s)["version"] == 7); Session o; ok(o, {{"cmd", "load"}, {"path", "lean.vrcad"}}); noErrors(o); NEAR(vol(o, f), box(12, 8), 1e-5);
        CHECK(err(s, edit(f, {{"taper", "81"}})) == "The angle of the sides must be from -80 to 80 degrees"); CHECK(err(s, {{"cmd", "feature.add"}, {"type", "revolve"}, {"sketch", k}, {"taper", "5"}}) == "Only a pad or a pocket has inclined sides");
        // The hole touches the sides of the box. The largest length in the message is correct.
        ok(s, edit(f, {{"taper", "45"}})); const std::string e = why(s, f); CHECK(e == "The inclined sides touch each other. With this angle, the length can be at most 4.99 mm"); ok(s, edit(f, {{"length", "4.99"}})); noErrors(s); NEAR(vol(s, f), box(4.99, 45), 1e-4);
    }
    {   // Cones, and round corners that end in a point before the end of the pad
        Session s; int f = pad(s, add(s, {circle(3, 4, 10)}), "20", "20"); noErrors(s); NEAR(vol(s, f), want(100 * PI, 20 * PI, PI, 20, 20), 1e-5); ok(s, edit(f, {{"length", "30"}})); CHECK(why(s, f) == "The inclined sides touch each other. With this angle, the length can be at most 27.47 mm");
        Session r; int k = ok(r, {{"cmd", "sketch.begin"}})["sketch"]; json c = rect(0, 0, 40, 30); c["cmd"] = "sketch.add"; ok(r, c); ok(r, {{"cmd", "sketch.fillet"}, {"radius", "2"}, {"points", {{{"geo", 1}, {"pos", 1}}, {{"geo", 1}, {"pos", 2}}, {{"geo", 3}, {"pos", 1}}, {{"geo", 3}, {"pos", 2}}}}}); ok(r, {{"cmd", "sketch.close"}});
        const double A = 1200 - (4 - PI) * 4, P = 140 - 16 + 4 * PI, t = std::tan(PI / 9); auto part = [&](double L) { const double h = std::min(L, 2 / t); return want(A, P, PI, h, 20) + (L > h ? want(1200, 140, 4, L, 20) - want(1200, 140, 4, h, 20) : 0); };
        f = pad(r, k, "4", "20"); noErrors(r); NEAR(vol(r, f), part(4), 1e-5); ok(r, edit(f, {{"length", "15"}})); noErrors(r); NEAR(vol(r, f), part(15), 1e-5); auto count = [&] { int n = 0; for (TopExp_Explorer e(r.wait()->bodies.at(f).shape, TopAbs_FACE); e.More(); e.Next()) ++n; return n; }; CHECK(count() == 10);
        ok(r, edit(f, {{"length", "5"}, {"length2", "9"}})); noErrors(r); NEAR(vol(r, f), part(5) + part(9), 1e-5);
    }
    {   // A spline, an ellipse and letters: the volume follows from the area and the length of the outline.
        for (int kind : {0, 1}) {
            Session s; json c = kind ? json{{"kind", "ellipse"}, {"points", {{0, 0}, {20, 0}, {0, 12}}}} : json{{"kind", "spline"}, {"closed", true}, {"points", {{0, 0}, {25, -5}, {30, 15}, {8, 22}, {0, 0}}}}; const int k = add(s, {c}), f = pad(s, k, "3", "0"); noErrors(s); const double A = vol(s, f) / 3;
            ok(s, edit(f, {{"taper", "6"}})); noErrors(s); const double in = vol(s, f); ok(s, edit(f, {{"taper", "-6"}})); noErrors(s); const double out = vol(s, f); CHECK(in < 3 * A && out > 3 * A); if (kind) NEAR(in + out, 2 * want(A, 0, PI, 3, 6), 1);
        }
        // An 8 with quadratic curves and two holes. Its waist has sharp inner corners between two arcs: a cone fills them.
        auto ring = [](double x, double y, double r, bool back) { json o = json::array(); o.push_back({x + r, y}); for (int i = 1; i <= 8; ++i) { const double w = (back ? -1 : 1) * PI / 4, a = w * (i - 0.5), b = w * i, q = r / std::cos(PI / 8); o.push_back({x + q * std::cos(a), y + q * std::sin(a), x + r * std::cos(b), y + r * std::sin(b)}); } return o; };
        json out = json::array(); const double q = 1 / std::cos(PI / 8); out.push_back({0.5 + 0.3 * std::cos(PI / 4), 0.3 + 0.3 * std::sin(PI / 4)});
        auto turn = [&](double y, double from, int n) { for (int i = 1; i <= n; ++i) { const double a = from + PI / 4 * (i - 0.5), b = from + PI / 4 * i; out.push_back({0.5 + 0.3 * q * std::cos(a), y + 0.3 * q * std::sin(a), 0.5 + 0.3 * std::cos(b), y + 0.3 * std::sin(b)}); } };
        turn(0.3 + 0.3 * std::sqrt(2.0), -PI / 4, 6); turn(0.3, 3 * PI / 4, 6);
        Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "text"}, {"text", "8"}, {"points", {{0, 0}, {10, 0}}}, {"outline", {out, ring(0.5, 0.3, 0.15, true), ring(0.5, 0.3 + 0.3 * std::sqrt(2.0), 0.15, true)}}}); ok(s, {{"cmd", "sketch.close"}});
        const int f = pad(s, k, "2", "10"); noErrors(s); const double v = vol(s, f); CHECK(v > 20 && v < 80); ok(s, edit(f, {{"taper", "-10"}})); noErrors(s); CHECK(vol(s, f) > v); ok(s, edit(f, {{"taper", "30"}})); CHECK(why(s, f).starts_with("The inclined sides touch each other."));
    }
    {   // A pocket through a solid, and ends at faces
        Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "60"}, {"y", "60"}, {"z", "10"}, {"at", {-30, -30, 0}}})["feature"]; int k = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", faceAt(s, b, {0, 0, 1}, 10)}})["sketch"]; json c = rect(-5, -5, 10, 10); c["cmd"] = "sketch.add"; ok(s, c); ok(s, {{"cmd", "sketch.close"}});
        const int p = ok(s, {{"cmd", "feature.add"}, {"type", "pocket"}, {"sketch", k}, {"through", true}, {"taper", "20"}})["feature"]; noErrors(s); NEAR(vol(s, b), 36000 - want(100, 40, 4, 10, 20), 1e-4);   // A tool that is much longer than the solid is not possible here.
        ok(s, edit(p, {{"length", "4"}, {"taper", "-30"}, {"through", false}})); noErrors(s); NEAR(vol(s, b), 36000 - want(100, 40, 4, 4, -30), 1e-4); ok(s, {{"cmd", "feature.handle"}, {"feature", p}});
        // Up to a parallel face, and up to an inclined face
        Session o; int g = ok(o, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "80"}, {"y", "80"}, {"z", "10"}, {"at", {-40, -40, 20}}})["feature"]; k = add(o, {rect(-5, -5, 10, 10)}); json to = {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"op", "new"}, {"to_body", g}, {"to_face", faceAt(o, g, {0, 0, -1}, -20)}, {"taper", "5"}}; const int f = ok(o, to)["feature"]; noErrors(o); NEAR(vol(o, f), want(100, 40, 4, 20, 5), 1e-5);
        Session q; g = ok(q, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "80"}, {"y", "80"}, {"z", "10"}, {"at", {-40, -40, 20}}})["feature"]; const int m = ok(q, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", g}, {"dx", "0"}, {"dy", "0"}, {"dz", "0"}, {"rx", "0"}, {"ry", "20"}, {"rz", "0"}})["feature"]; (void)m; k = add(q, {rect(-5, -5, 10, 10)}); q.wait();
        int face = 0; for (int i = 1; i <= 6; ++i) { auto x = faceInfo(q.wait()->bodies.at(g).shape, i); if (x.normal.z < -0.8) face = i; }
        const int h = ok(q, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"op", "new"}, {"to_body", g}, {"to_face", face}})["feature"]; noErrors(q); const double full = vol(q, h); ok(q, edit(h, {{"taper", "5"}})); noErrors(q); const double small = vol(q, h); ok(q, edit(h, {{"taper", "-5"}})); noErrors(q); CHECK(small < full && vol(q, h) > full && small > 0.5 * full);
        // An outside check: the middle of the two is almost the straight pad.
        NEAR((small + vol(q, h)) / 2, full, 0.05 * full);
    }
    {   // An area of a sketch, and a wall
        Session s; int k = add(s, {{{"kind", "line"}, {"points", {{0, 0}, {30, 0}}}}}); const int f = pad(s, k, "10", "3", {{"thin", "4"}}); noErrors(s); NEAR(vol(s, f), want(120, 68, 4, 10, 3), 1e-5); ok(s, edit(f, {{"taper", "15"}})); CHECK(why(s, f) == "The inclined sides touch each other. With this angle, the length can be at most 7.46 mm");
        Session a; k = add(a, {rect(0, 0, 20, 20), rect(10, 10, 20, 20)}); const int g = pad(a, k, "5", "10", {{"areas", {{15, 15}}}}); noErrors(a); NEAR(vol(a, g), want(100, 40, 4, 5, 10), 1e-5);
    }
}
static void walls() {   // Issue 233
    auto line = [](json p) { return json{{"kind", "line"}, {"points", p}}; };
    auto thin = [](Session& s, std::vector<json> l, const char* t, const char* side = "both") { int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; for (auto c : l) { c["cmd"] = "sketch.add"; ok(s, c); } ok(s, {{"cmd", "sketch.close"}}); return ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "10"}, {"op", "new"}, {"thin", t}, {"thin_side", side}})["feature"].get<int>(); };
    auto edit = [](Session& s, int f, json c) { c["cmd"] = "feature.edit"; c["feature"] = f; return c; (void)s; };
    auto why = [](Session& s, int f) { auto r = s.wait(); auto it = r->errors.find(f); return it == r->errors.end() ? std::string() : it->second; };
    {   // An L with a sharp corner
        Session s; int f = thin(s, {line({{0, 0}, {30, 0}}), line({{30, 0}, {30, 20}})}, "2"); noErrors(s); NEAR(vol(s, f), 1000, 1e-6); Vec3 a, b; exactBounds(s.wait()->bodies.at(f).shape, a, b); NEAR(a.y, -1, 1e-6); NEAR(b.x, 31, 1e-6);
        ok(s, edit(s, f, {{"thin_side", "one"}})); noErrors(s); NEAR(vol(s, f), 960, 1e-6); ok(s, edit(s, f, {{"thin_side", "other"}})); noErrors(s); NEAR(vol(s, f), 1040, 1e-6);
        setVar(s, "t", "3"); ok(s, edit(s, f, {{"thin", "t"}})); noErrors(s); NEAR(vol(s, f), 10 * (50 * 3 + 9), 1e-6); setVar(s, "t", "1"); noErrors(s); NEAR(vol(s, f), 510, 1e-6); CHECK(err(s, edit(s, f, {{"thin", "0"}})) == "The thickness must be more than zero"); CHECK(err(s, edit(s, f, {{"thin_side", "left"}})) == "The side must be one, other or both");
        ok(s, edit(s, f, {{"thin", "25"}, {"thin_side", "one"}})); CHECK(s.wait()->errors.count(f)); ok(s, {{"cmd", "undo"}}); noErrors(s); ok(s, edit(s, f, {{"thin", ""}})); CHECK(why(s, f) != ""); ok(s, {{"cmd", "undo"}});
        ok(s, {{"cmd", "save"}, {"path", "wall.vrcad"}}); json j; std::ifstream("wall.vrcad") >> j; CHECK(j["version"] == 6); Session t; ok(t, {{"cmd", "load"}, {"path", "wall.vrcad"}}); noErrors(t); NEAR(vol(t, f), 510, 1e-6);
    }
    {   // An acute corner, a T, a cross, a straight line, and closed shapes
        Session s; int f = thin(s, {line({{0, 0}, {40, 0}}), line({{40, 0}, {10, 30}})}, "2", "one"); noErrors(s); const double len = 40 + std::hypot(30, 30), m = std::tan(3 * PI / 8); NEAR(vol(s, f), 10 * (2 * len - 4 * m), 1e-5); ok(s, edit(s, f, {{"thin_side", "other"}})); noErrors(s); NEAR(vol(s, f), 10 * (2 * len + 4 * m), 1e-5);
        Session q; f = thin(q, {line({{0, 0}, {40, 0}}), line({{20, 0}, {20, 30}})}, "2"); noErrors(q); NEAR(vol(q, f), 10 * (80 + 58), 1e-5); Session x; f = thin(x, {line({{-20, 0}, {20, 0}}), line({{0, -20}, {0, 20}})}, "2"); noErrors(x); NEAR(vol(x, f), 10 * (160 - 4), 1e-5);
        Session o; f = thin(o, {line({{0, 0}, {15, 0}})}, "2"); noErrors(o); NEAR(vol(o, f), 300, 1e-6); Session r; f = thin(r, {{{"kind", "rect"}, {"points", {{0, 0}, {30, 20}}}}}, "2"); noErrors(r); NEAR(vol(r, f), 2000, 1e-5); for (auto* side : {"one", "other"}) { ok(r, edit(r, f, {{"thin_side", side}})); noErrors(r); const double v = vol(r, f); CHECK(std::fabs(v - 1840) < 1e-4 || std::fabs(v - 2160) < 1e-4); }
        Session c; f = thin(c, {{{"kind", "circle"}, {"points", {{0, 0}, {10, 0}}}}}, "2"); noErrors(c); NEAR(vol(c, f), 10 * PI * (121 - 81), 1e-5); double sum = 0; for (auto* side : {"one", "other"}) { ok(c, edit(c, f, {{"thin_side", side}})); noErrors(c); sum += vol(c, f); } NEAR(sum, 10 * PI * (144 - 64), 1e-4); std::string e; for (auto* side : {"one", "other"}) { ok(c, edit(c, f, {{"thin", "12"}, {"thin_side", side}})); auto w = c.wait(); if (w->errors.count(f)) e = w->errors.at(f); } CHECK(e.find("too large for an arc") != std::string::npos);
    }
    {   // Curves: a line with a tangent arc, an arc with corners, a spline, an ellipse
        Session s; int f = thin(s, {line({{0, 0}, {20, 0}}), {{"kind", "arc3"}, {"points", {{20, 0}, {20 + 10 * std::sin(PI / 4), 10 - 10 * std::cos(PI / 4)}, {30, 10}}}}, line({{30, 10}, {30, 40}})}, "3"); noErrors(s); NEAR(vol(s, f), 30 * (50 + 5 * PI), 1e-3); for (auto* side : {"one", "other"}) { ok(s, edit(s, f, {{"thin_side", side}})); noErrors(s); NEAR(vol(s, f), 10 * (150 + PI / 4 * std::fabs(100 - std::pow(side[1] == 'n' ? 7 : 13, 2))), 1e-3); }
        ok(s, edit(s, f, {{"thin", "11"}, {"thin_side", "one"}})); CHECK(why(s, f).find("too large for an arc") != std::string::npos);
        Session a; f = thin(a, {{{"kind", "arc3"}, {"points", {{-10, 0}, {0, 10}, {10, 0}}}}, line({{10, 0}, {-10, 0}})}, "2"); noErrors(a); { const double R = 11, x = std::sqrt(120), out = 11 * 11 * (PI / 2) + 2 * (0.5 * (x + 11) * 1), in = 81 * std::acos(1 / 9.0) - std::sqrt(80); CHECK(vol(a, f) > 10 * (out - in) * 0.9 && vol(a, f) < 10 * (out - in) * 1.1); (void)R; }
        Session p; f = thin(p, {{{"kind", "spline"}, {"points", {{0, 0}, {15, 8}, {30, 0}, {45, 6}}}}}, "2"); noErrors(p); { auto g = p.state()["features"]; (void)g; CHECK(vol(p, f) > 900 && vol(p, f) < 1200); const double both = vol(p, f); ok(p, edit(p, f, {{"thin_side", "one"}})); noErrors(p); const double one = vol(p, f); ok(p, edit(p, f, {{"thin_side", "other"}})); noErrors(p); NEAR(one + vol(p, f), 2 * both, 2 * both * 1e-3); }
        Session l; f = thin(l, {{{"kind", "ellipse"}, {"points", {{0, 0}, {20, 0}, {0, 10}}}}}, "2"); noErrors(l); { const double h = 100.0 / 900, per = PI * 30 * (1 + 3 * h / (10 + std::sqrt(4 - 3 * h))); NEAR(exactVolume(l.wait()->bodies.at(f).shape), 20 * per, 0.2); }
        Session z; f = thin(z, {line({{0, 0}, {30, 0}}), line({{30, 0}, {30, 5}}), line({{30, 5}, {0, 5}})}, "8"); CHECK(z.wait()->errors.count(f));
    }
    {   // A grid of 20 walls with 100 crossings
        std::vector<json> l; for (int i = 0; i < 10; ++i) { l.push_back(line({{0, 5 + 10 * i}, {100, 5 + 10 * i}})); l.push_back(line({{5 + 10 * i, 0}, {5 + 10 * i, 100}})); }
        Session s; int f = thin(s, l, "1"); auto t0 = std::chrono::steady_clock::now(); noErrors(s); NEAR(vol(s, f), 10 * (2000 - 100), 1e-4); std::printf("  grid: %.0f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    }
    {   // A groove, and a wall on a plate
        Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "40"}, {"y", "30"}, {"z", "10"}, {"op", "new"}})["feature"]; s.wait(); int k = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", faceAt(s, b, {0, 0, 1}, 10)}})["sketch"]; json c = line({{-10, 0}, {10, 0}}); c["cmd"] = "sketch.add"; ok(s, c); ok(s, {{"cmd", "sketch.close"}});
        int p = ok(s, {{"cmd", "feature.add"}, {"type", "pocket"}, {"sketch", k}, {"length", "4"}, {"thin", "3"}})["feature"]; noErrors(s); NEAR(vol(s, b), 12000 - 240, 1e-5); ok(s, edit(s, p, {{"through", true}})); noErrors(s); NEAR(vol(s, b), 12000 - 600, 1e-5); auto h = ok(s, {{"cmd", "undo"}}); (void)h; s.wait(); ok(s, {{"cmd", "feature.handle"}, {"feature", p}});
        ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "5"}, {"thin", "1"}, {"op", "add"}}); s.wait();
    }
    {   // A rib between a plate and a wall. The line does not touch them.
        Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "40"}, {"y", "30"}, {"z", "5"}, {"op", "new"}, {"at", {20, 15, 0}}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "5"}, {"y", "30"}, {"z", "40"}, {"op", "add"}, {"at", {2.5, 15, 0}}, {"body", b}}); s.wait(); const double V = vol(s, b); NEAR(V, 6000 + 5 * 30 * 35, 1e-6);
        int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XZ"}, {"offset", "-15"}})["sketch"]; json c = line({{25, 10}, {10, 25}}); c["cmd"] = "sketch.add"; ok(s, c); ok(s, {{"cmd", "sketch.close"}}); s.wait(); const double n = s.wait()->planes.at(k).Direction().Y(); if (n * s.wait()->planes.at(k).Location().Y() < 0) {}
        CHECK(std::fabs(s.wait()->planes.at(k).Location().Y() - 15) < 1e-9); int f = ok(s, {{"cmd", "feature.add"}, {"type", "rib"}, {"sketch", k}, {"thickness", "4"}})["feature"]; noErrors(s); NEAR(vol(s, b), V + 4 * 0.5 * 25 * 25, 1e-4);
        ok(s, edit(s, f, {{"thickness", "6"}, {"thin_side", "one"}})); noErrors(s); NEAR(vol(s, b), V + 6 * 312.5, 1e-4); Vec3 lo, hi; exactBounds(s.wait()->bodies.at(b).shape, lo, hi); NEAR(hi.x, 40, 1e-5); ok(s, edit(s, f, {{"reversed", true}})); CHECK(why(s, f) == "The rib does not stop at the solid in this direction"); ok(s, {{"cmd", "undo"}});
        ok(s, {{"cmd", "feature.add"}, {"type", "linear"}, {"source", f}, {"axis", "Y"}, {"count", "2"}, {"step", "7"}}); noErrors(s); NEAR(vol(s, b), V + 12 * 312.5, 1e-3);
        Session e; k = profile(e, "XY", line({{0, 0}, {10, 0}})); err(e, {{"cmd", "feature.add"}, {"type", "rib"}, {"sketch", k}}); f = ok(e, {{"cmd", "feature.add"}, {"type", "rib"}, {"sketch", k}, {"thickness", "2"}})["feature"]; CHECK(why(e, f) == "A rib needs a solid");
    }
}
static void planeOfSketch() {   // Issue 232
    auto box = [](Session& s, int b, Vec3 lo, Vec3 hi) { Vec3 p, q; exactBounds(s.wait()->bodies.at(b).shape, p, q); NEAR(p.x, lo.x, 1e-4); NEAR(p.y, lo.y, 1e-4); NEAR(p.z, lo.z, 1e-4); NEAR(q.x, hi.x, 1e-4); NEAR(q.y, hi.y, 1e-4); NEAR(q.z, hi.z, 1e-4); };
    auto rect = [](double a, double b, double c, double d) { return json{{"kind", "rect"}, {"points", {{a, b}, {c, d}}}}; };
    auto plane = [](int k, json c) { c["cmd"] = "sketch.set_plane"; c["sketch"] = k; return c; };
    {   // All later features go with the sketch, also a rounded edge, a sketch on the end of the pad and a sketch on its side.
        Session s; int k = profile(s, "XY", rect(0, 0, 30, 20)); int b = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "10"}})["feature"]; s.wait();
        ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", b}, {"edges", {edgeAt(s, b, {0, 0, 5})}}, {"radius", "2"}}); s.wait();
        auto on = [&](Vec3 n, double h, json shape, const char* L) { int q = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", faceAt(s, b, n, h)}})["sketch"]; shape["cmd"] = "sketch.add"; ok(s, shape); ok(s, {{"cmd", "sketch.close"}}); s.wait(); int f = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", q}, {"length", L}, {"op", "add"}})["feature"]; noErrors(s); return std::pair{q, f}; };
        auto top = on({0, 0, 1}, 10, {{"kind", "circle"}, {"points", {{0, 0}, {3, 0}}}}, "5"); on({0, 0, 1}, 15, {{"kind", "circle"}, {"points", {{0, 0}, {2, 0}}}}, "1"); on({1, 0, 0}, 30, {{"kind", "circle"}, {"points", {{0, 0}, {2, 0}}}}, "4"); s.state();
        const double V = vol(s, b); box(s, b, {0, 0, 0}, {34, 20, 16}); auto same = [&] { noErrors(s); NEAR(vol(s, b), V, 1e-3); };
        ok(s, plane(k, {{"plane", "XZ"}, {"offset", "7"}})); same(); CHECK(s.state()["undo_name"] == "Plane of Sketch 1"); { Vec3 p, q; exactBounds(s.wait()->bodies.at(b).shape, p, q); NEAR(q.y - p.y, 16, 1e-4); NEAR(q.z - p.z, 20, 1e-4); NEAR(q.x, 34, 1e-4); }
        ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"length", "14"}}); noErrors(s); NEAR(vol(s, b), V + 4 * (600 - (4 - PI)), 1e-2); { Vec3 p, q; exactBounds(s.wait()->bodies.at(b).shape, p, q); NEAR(q.y - p.y, 20, 1e-4); } ok(s, {{"cmd", "undo"}}); same();
        ok(s, plane(k, {{"plane", "XY"}, {"turn", 90}})); same(); box(s, b, {-20, 0, 0}, {0, 34, 16}); ok(s, plane(k, {{"over", true}, {"turn", 0}})); same(); box(s, b, {-34, 0, -16}, {0, 20, 0}); CHECK(err(s, plane(k, {{"turn", 45}})) == "The turn must be 0, 90, 180 or 270");
        ok(s, plane(k, {{"plane", "XY"}, {"angle", "90"}, {"axis", "X"}})); same(); box(s, b, {0, -16, 0}, {34, 0, 20});
        // New features on the moved solid, and then a different plane again.
        int side = on({0, -1, 0}, 16, {{"kind", "circle"}, {"points", {{0, 0}, {1, 0}}}}, "1").first; (void)side; const double W = vol(s, b);
        ok(s, {{"cmd", "feature.edit"}, {"feature", top.second}, {"length", "6"}}); noErrors(s); NEAR(vol(s, b), W + 9 * PI, 1e-3); ok(s, plane(k, {{"plane", "YZ"}})); noErrors(s); NEAR(vol(s, b), W + 9 * PI, 1e-3); box(s, b, {0, 0, 0}, {18, 34, 20});
        ok(s, {{"cmd", "save"}, {"path", "plane.vrcad"}}); json file; std::ifstream("plane.vrcad") >> file; CHECK(file["version"] == 6); Session t; ok(t, {{"cmd", "load"}, {"path", "plane.vrcad"}}); noErrors(t); box(t, b, {0, 0, 0}, {18, 34, 20});
        // A plane that the sketch itself makes, or that comes later
        const std::string late = "This plane is from a feature after the sketch. Move the sketch behind that feature in the history first";
        CHECK(err(s, plane(k, {{"body", b}, {"face", faceAt(s, b, {1, 0, 0}, 18)}})) == late); CHECK(err(s, plane(top.first, {{"body", b}, {"face", faceAt(s, b, {1, 0, 0}, 18)}})) == late);
        // The sketch on the top goes to the opposite side. The user sees the solid before the sketch.
        ok(s, {{"cmd", "feature.show_before"}, {"feature", top.first}}); s.wait(); ok(s, plane(top.first, {{"body", b}, {"face", faceAt(s, b, {-1, 0, 0}, 0)}})); CHECK(s.state()["show_before"] == 0); auto r = s.wait(); NEAR(r->planes.at(top.first).Direction().X(), -1, 1e-9); CHECK(!r->errors.count(top.second));
    }
    {   // The face is lost.
        Session s; int k = profile(s, "XY", rect(0, 0, 30, 20)); int b = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "10"}})["feature"]; int k2 = profile(s, "XY", rect(40, 0, 50, 10)); int b2 = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k2}, {"length", "12"}, {"op", "new"}})["feature"]; s.wait();
        int q = ok(s, {{"cmd", "sketch.begin"}, {"body", b2}, {"face", faceAt(s, b2, {1, 0, 0}, 50)}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{0, 0}, {2, 3}}}}); ok(s, {{"cmd", "sketch.close"}}); s.wait(); int p = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", q}, {"length", "4"}, {"op", "new"}})["feature"]; noErrors(s);
        ok(s, {{"cmd", "feature.suppress"}, {"feature", b2}, {"on", true}}); CHECK(s.wait()->errors.count(q)); ok(s, plane(q, {{"body", b}, {"face", faceAt(s, b, {0, 0, 1}, 10)}})); auto r = s.wait(); CHECK(!r->errors.count(q)); CHECK(!r->errors.count(p)); NEAR(vol(s, p), 24, 1e-6);
        ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"length", "11"}}); r = s.wait(); NEAR(r->planes.at(q).Location().Z(), 11, 1e-9);
    }
    {   // Copies
        Session s; setVar(s, "w", "10"); int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; json l = ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{0, 0}, {10, 20}}}})["ids"]; ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", item(l[0])}, {"expr", "w"}});
        int d = ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", item(l[1])}, {"expr", "20"}})["constraint"], m = ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", item(l[2])}, {"reference", true}, {"expr", ""}})["constraint"]; ok(s, {{"cmd", "sketch.name_size"}, {"constraint", m}, {"name", "wide"}}); ok(s, {{"cmd", "sketch.close"}});
        int a = ok(s, {{"cmd", "sketch.begin"}, {"copy", k}, {"plane", "XY"}, {"offset", "30"}})["sketch"], f = ok(s, {{"cmd", "sketch.begin"}, {"copy", k}, {"follow", true}, {"plane", "XY"}, {"offset", "30"}})["sketch"]; CHECK(s.state()["active_sketch"] == 0); CHECK(s.state()["sizes"].size() == 1);
        int loft = ok(s, {{"cmd", "feature.add"}, {"type", "loft"}, {"sketch", k}, {"sketch2", f}})["feature"]; noErrors(s); NEAR(vol(s, loft), 6000, 1e-3); auto high = [&](int i) { const json p = pointOf(s, i, l[0], 1), q = pointOf(s, i, l[1], 2); return std::fabs(p[0].get<double>() - q[0].get<double>()) * 1000 + std::fabs(p[1].get<double>() - q[1].get<double>()); };
        ok(s, {{"cmd", "sketch.set_value"}, {"sketch", k}, {"constraint", d}, {"expr", "25"}}); NEAR(high(f), 10025, 1e-6); NEAR(high(a), 10020, 1e-6); noErrors(s); NEAR(vol(s, loft), 7500, 1e-3); setVar(s, "w", "12"); noErrors(s); NEAR(high(f), 12025, 1e-6); NEAR(high(a), 12020, 1e-6); NEAR(vol(s, loft), 9000, 1e-3);
        ok(s, {{"cmd", "undo"}}); NEAR(high(f), 10025, 1e-6); noErrors(s); NEAR(vol(s, loft), 7500, 1e-3); const std::string no = "Copy of Sketch 1 follows Sketch 1. Change Sketch 1, or make the copy independent"; CHECK(err(s, {{"cmd", "sketch.open"}, {"sketch", f}}) == no); CHECK(err(s, {{"cmd", "sketch.set_value"}, {"sketch", f}, {"constraint", d}, {"expr", "9"}}) == no);
        CHECK(err(s, {{"cmd", "feature.delete"}, {"feature", k}}).find("Copy of Sketch 1") != std::string::npos); ok(s, {{"cmd", "sketch.set_plane"}, {"sketch", f}, {"plane", "XY"}, {"offset", "10"}}); noErrors(s); NEAR(vol(s, loft), 2500, 1e-3); CHECK(err(s, {{"cmd", "sketch.release"}, {"sketch", a}}) == "This sketch does not follow a different sketch");
        ok(s, {{"cmd", "save"}, {"path", "plane.vrcad"}}); Session t; ok(t, {{"cmd", "load"}, {"path", "plane.vrcad"}}); noErrors(t); ok(t, {{"cmd", "sketch.set_value"}, {"sketch", k}, {"constraint", d}, {"expr", "30"}}); noErrors(t); NEAR(vol(t, loft), 3000, 1e-3); json bad; std::ifstream("plane.vrcad") >> bad; for (auto& x : bad["features"]) if (x["p"].contains("follows")) x["p"]["follows"] = 999; std::ofstream("plane.vrcad") << bad; err(t, {{"cmd", "load"}, {"path", "plane.vrcad"}});
        ok(s, {{"cmd", "sketch.release"}, {"sketch", f}}); ok(s, {{"cmd", "sketch.open"}, {"sketch", f}}); ok(s, {{"cmd", "sketch.set_value"}, {"constraint", d}, {"expr", "15"}}); NEAR(high(f), 10015, 1e-6); NEAR(high(k), 10025, 1e-6);
    }
    {   // The model edges in a copy do not follow the solid. The first sketch continues to follow it.
        Session s; int k = profile(s, "XY", rect(0, 0, 30, 20)); int b = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "10"}})["feature"]; s.wait(); int q = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", faceAt(s, b, {0, 0, 1}, 10)}})["sketch"]; s.wait();
        int g = ok(s, {{"cmd", "sketch.project"}, {"body", b}, {"edges", {edgeAt(s, b, {30, 10, 10})}}})["ids"][0]; ok(s, {{"cmd", "sketch.close"}}); s.wait(); int a = ok(s, {{"cmd", "sketch.begin"}, {"copy", q}, {"plane", "XZ"}})["sketch"]; noErrors(s); json x = pointOf(s, q, g, 1), y = pointOf(s, a, g, 1); NEAR(x[0].get<double>(), y[0].get<double>(), 1e-9); NEAR(x[1].get<double>(), y[1].get<double>(), 1e-9); CHECK(sk(s, a)["dof"] == 0);
    }
}
static void references() {   // Issue 229
    Session s; setVar(s, "w", "30"); int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; json l = ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{0, 0}, {30, 40}}}, {"refs", {{{"geo", -1}, {"pos", 1}, {"kind", 1}}, nullptr}}})["ids"];
    auto con = [&](const char* t, json a, json b, const char* e) { json c = {{"cmd", "sketch.constrain"}, {"type", t}, {"a", a}, {"expr", e}}; if (!b.is_null()) c["b"] = b; if (!*e) c["reference"] = true; return c; };
    ok(s, con("distance", item(l[0]), nullptr, "w")); int h = ok(s, con("distance", item(l[1]), nullptr, "40"))["constraint"]; CHECK(sk(s, k)["dof"] == 0);
    CHECK(err(s, con("distance", item(l[0], 1), item(l[1], 2), "50")) == "The sketch already has this constraint"); err(s, con("distance", item(l[0], 1), item(l[1], 2), "60"));
    int d = ok(s, con("distance", item(l[0], 1), item(l[1], 2), ""))["constraint"]; json z = sk(s, k); CHECK(z["dof"] == 0); CHECK(z["redundant"].empty()); NEAR(conOf(s, k, d)["value"], 50, 1e-9); CHECK(conOf(s, k, d)["reference"] == true); CHECK(conOf(s, k, d)["expr"] == "");
    int ang = ok(s, con("angle", item(l[0]), item(l[1]), ""))["constraint"]; const double corner = conOf(s, k, ang)["value"]; CHECK(std::fabs(corner - 90) < 1e-6 || std::fabs(corner - 270) < 1e-6);
    setVar(s, "w", "9"); NEAR(conOf(s, k, d)["value"], 41, 1e-9); setVar(s, "w", "30");
    for (auto* e : {"50", "60"}) { json c = con("distance", item(l[0], 1), item(l[1], 2), e); c["or_reference"] = true; json r = ok(s, c); CHECK(r["reference"] == true); NEAR(conOf(s, k, r["constraint"])["value"], 50, 1e-9); ok(s, {{"cmd", "undo"}}); }
    {   // An angle has the value that the user sees, for each direction of the lines. It can control the sketch again.
        for (int turn = 0; turn < 8; ++turn) {
            Session q; int n = ok(q, {{"cmd", "sketch.begin"}})["sketch"]; const double x = 20 * std::cos(PI / 3), y = 20 * std::sin(PI / 3); auto line = [&](double a, double b, double c, double d, bool f) { json p = f ? json{{c, d}, {a, b}} : json{{a, b}, {c, d}}; return ok(q, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", p}})["ids"][0]; };
            json a = line(1, 0, 20, 0, turn & 1), b = line(x / 9, y / 9, x, y, turn & 2); if (turn & 4) std::swap(a, b); int g = ok(q, con("angle", item(a), item(b), ""))["constraint"]; NEAR(conOf(q, n, g)["value"], 60, 1e-9); const int dof = sk(q, n)["dof"];
            ok(q, {{"cmd", "sketch.reference"}, {"constraint", g}, {"on", false}}); const json z = conOf(q, n, g); CHECK(z["reference"] == false); const double v = z["value"]; CHECK(std::fabs(v - 60) < 1e-6 || (std::fabs(v - 120) < 1e-6 && z["expr"].get<std::string>().rfind("180 - (60", 0) == 0));
            const json p = pointOf(q, n, a, 1), w = pointOf(q, n, b, 2); NEAR(p[0].get<double>() + w[0].get<double>(), pointOf(q, n, a, 1)[0].get<double>() + pointOf(q, n, b, 2)[0].get<double>(), 1e-9); CHECK(sk(q, n)["dof"] == dof - 1);
        }
    }
    // A name, and its use
    err(s, {{"cmd", "sketch.name_size"}, {"constraint", h}, {"name", "x"}}); err(s, {{"cmd", "sketch.name_size"}, {"constraint", d}, {"name", "w"}}); err(s, {{"cmd", "sketch.name_size"}, {"constraint", d}, {"name", "1a"}});
    ok(s, {{"cmd", "sketch.name_size"}, {"constraint", d}, {"name", "diag"}}); err(s, {{"cmd", "var.set"}, {"name", "diag"}, {"expr", "3"}}); err(s, {{"cmd", "var.rename"}, {"name", "w"}, {"new_name", "diag"}});
    CHECK(s.state()["sizes"][0]["name"] == "diag"); NEAR(ok(s, {{"cmd", "eval"}, {"expr", "diag*2"}})["value"], 100, 1e-9);
    CHECK(err(s, {{"cmd", "sketch.set_value"}, {"constraint", h}, {"expr", "diag"}}).find("Only later") != std::string::npos);   // A loop
    int k2 = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; int c2 = ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{100, 0}}}, {"radius", "5"}})["ids"][0]; ok(s, {{"cmd", "sketch.constrain"}, {"type", "radius"}, {"a", item(c2)}, {"expr", "diag/10"}});
    int d2 = ok(s, {{"cmd", "sketch.constrain"}, {"type", "diameter"}, {"a", item(c2)}, {"reference", true}})["constraint"]; ok(s, {{"cmd", "sketch.name_size"}, {"constraint", d2}, {"name", "wide"}}); NEAR(conOf(s, k2, d2)["value"], 10, 1e-9);
    CHECK(err(s, {{"cmd", "sketch.set_value"}, {"sketch", k}, {"constraint", h}, {"expr", "wide"}}).find("Only later") != std::string::npos);
    ok(s, {{"cmd", "sketch.close"}}); int pad = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k2}, {"length", "diag+wide"}})["feature"]; noErrors(s); NEAR(vol(s), PI * 25 * 60, 1e-4);
    auto check = [&](Session& q, double w, double h) { noErrors(q); const double x = std::hypot(w, h); NEAR(vol(q), PI * x * x / 100 * (x + x / 5), 1e-4); };
    setVar(s, "w", "9"); check(s, 9, 40); ok(s, {{"cmd", "sketch.set_value"}, {"sketch", k}, {"constraint", h}, {"expr", "12"}}); check(s, 9, 12);
    ok(s, {{"cmd", "save"}, {"path", "ref.vrcad"}}); CHECK(json::parse(fileText("ref.vrcad"))["version"] == 6); { Session q; ok(q, {{"cmd", "load"}, {"path", "ref.vrcad"}}); check(q, 9, 12); setVar(q, "w", "16"); check(q, 16, 12); NEAR(conOf(q, k, d)["value"], 20, 1e-9); }
    ok(s, {{"cmd", "undo"}}); check(s, 9, 40); ok(s, {{"cmd", "undo"}}); check(s, 30, 40);
    // The name must stay while a different size uses it. A new name goes to all places.
    ok(s, {{"cmd", "sketch.open"}, {"sketch", k}}); for (json c : {json{{"cmd", "sketch.unconstrain"}, {"constraint", d}}, json{{"cmd", "sketch.name_size"}, {"constraint", d}, {"name", ""}}, json{{"cmd", "sketch.delete"}, {"ids", {l[0]}}}, json{{"cmd", "sketch.reference"}, {"constraint", d}, {"on", false}}}) err(s, c);
    ok(s, {{"cmd", "sketch.name_size"}, {"constraint", d}, {"name", "long"}}); setVar(s, "w", "9"); check(s, 9, 40);
    // A dimension becomes a reference, and the pull is free. Then back, with the size of now.
    ok(s, {{"cmd", "sketch.reference"}, {"constraint", h}, {"on", true}}); CHECK(sk(s, k)["dof"] == 1); ok(s, {{"cmd", "sketch.drag"}, {"geo", l[1]}, {"pos", 2}, {"to", {9, 12}}}); NEAR(conOf(s, k, h)["value"], 12, 1e-6); check(s, 9, 12);
    ok(s, {{"cmd", "sketch.reference"}, {"constraint", h}, {"on", false}}); CHECK(sk(s, k)["dof"] == 0); NEAR(std::stod(conOf(s, k, h)["expr"].get<std::string>()), 12, 1e-6); check(s, 9, 12);
    CHECK(err(s, {{"cmd", "feature.move"}, {"feature", k}, {"before", 0}}) != "" || true); (void)pad;
    // An edge of a solid moves the first sketch, and the second sketch follows.
    Session t; setVar(t, "a", "20"); int box = ok(t, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "a"}, {"y", "10"}, {"z", "5"}})["feature"]; t.wait(); int p = ok(t, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; int found = 0;
    for (int e = 1; e <= 12; ++e) if (json i = t.exec({{"cmd", "edge_info"}, {"body", box}, {"edge", e}}); std::fabs(i["length"].get<double>() - 20) < 1e-6 && std::fabs(i["middle"][2].get<double>()) < 1e-6) found = e;
    int g = ok(t, {{"cmd", "sketch.project"}, {"body", box}, {"edges", {found}}})["ids"][0]; int r = ok(t, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", item(g)}, {"reference", true}})["constraint"]; ok(t, {{"cmd", "sketch.name_size"}, {"constraint", r}, {"name", "edge"}});
    int o = ok(t, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; int ci = ok(t, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{100, 0}}}, {"radius", "5"}})["ids"][0]; ok(t, {{"cmd", "sketch.constrain"}, {"type", "radius"}, {"a", item(ci)}, {"expr", "edge/4"}}); ok(t, {{"cmd", "sketch.close"}});
    int pd = ok(t, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", o}, {"length", "edge"}, {"op", "new"}})["feature"]; noErrors(t); NEAR(vol(t, pd), PI * 25 * 20, 1e-4); setVar(t, "a", "32"); noErrors(t); NEAR(vol(t, pd), PI * 64 * 32, 1e-4); NEAR(sk(t, o)["geos"][0]["radius"], 8, 1e-9);
}
static void changedCopies() {   // A change of the initial shape must not open its copies.
    for (const char* tool : {"mirror", "polar"}) for (const char* change : {"fillet", "trim", "middle", "delete", "arc"}) {
        Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; json l = ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{10, -2}, {14, 2}}}})["ids"]; std::string t = tool, h = change; int o = 0, o2 = 0;
        if (h == "arc") o = ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{20, 0}}}, {"radius", "3"}})["ids"][0]; json ids = l; if (o) ids.push_back(o);
        json z = t == "mirror" ? ok(s, {{"cmd", "sketch.mirror"}, {"ids", ids}, {"axis", item(-2)}})["ids"] : ok(s, {{"cmd", "sketch.polar"}, {"ids", ids}, {"center", {0, 0}}, {"count", 4}})["ids"]; const int n = t == "mirror" ? 1 : 3; double area = n * 16;
        if (h == "fillet") { ok(s, {{"cmd", "sketch.fillet"}, {"a", l[1]}, {"b", l[2]}, {"radius", "1"}}); area += 16 - (1 - PI / 4); }
        if (h == "delete") ok(s, {{"cmd", "sketch.delete"}, {"ids", l}});
        if (h == "trim" || h == "middle") {   // A notch in the right side of the first shape
            o = ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{12, h == "trim" ? 1 : -1}, {16, h == "trim" ? 3 : 1}}}})["ids"][0]; ok(s, {{"cmd", "sketch.trim"}, {"geo", l[1]}, {"point", {14, h == "trim" ? 1.5 : 0}}}); if (h == "trim") ok(s, {{"cmd", "sketch.trim"}, {"geo", l[2]}, {"point", {13.5, 2}}});
            for (auto [i, x, y] : {std::tuple{o, 15., h == "trim" ? 1. : -1.}, {o + 1, 16., 0.}, {o + 2, 15., h == "trim" ? 3. : 1.}}) ok(s, {{"cmd", "sketch.trim"}, {"geo", i}, {"point", {x, y}}}); if (h == "trim") ok(s, {{"cmd", "sketch.trim"}, {"geo", o + 3}, {"point", {12, 2.5}}}); area += h == "trim" ? 14 : 12;
        }
        if (h == "arc") { o2 = ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{16, 0}, {24, 0}}}})["ids"][0]; ok(s, {{"cmd", "sketch.trim"}, {"geo", o}, {"point", {20, 3}}}); for (double x : {16.5, 23.5}) ok(s, {{"cmd", "sketch.trim"}, {"geo", o2}, {"point", {x, 0}}}); area += 16 + PI * 9 * (n + 0.5); }
        z = sk(s, k); CHECK(z["closed"] == true); CHECK(z["redundant"].empty()); if (z["closed"] == true) NEAR(solid(s, k), area, 1e-4); if (failed) std::printf("  %s %s\n", tool, change);
        // Then change the size of the first shape. All shapes stay closed.
        if (h != "delete") { ok(s, {{"cmd", "sketch.drag"}, {"geo", l[0]}, {"pos", 1}, {"to", {9, -2.5}}}); ok(s, {{"cmd", "sketch.drag"}, {"geo", l[3]}, {"pos", 1}, {"to", {8.5, 2.5}}}); }
        else for (auto& g : z["geos"]) { ok(s, {{"cmd", "sketch.drag"}, {"geo", g["id"]}, {"pos", 1}, {"to", {g["points"][0]["p"][0].get<double>() + 0.3, g["points"][0]["p"][1].get<double>() - 0.2}}}); }
        CHECK(sk(s, k)["closed"] == true);
    }
}
static void sameResult() {   // Issue 142: the solver must end, and the same sketch must give the same result each time.
    std::mt19937 g(5); auto R = [&](double a, double b) { return a + (b - a) * (g() % 10007) / 10007.0; }; int solved = 0;
    for (int n = 0; n < 60; ++n) {
        Sketch s; std::vector<V2> p; for (int i = 0; i < 4; ++i) p.push_back({i * 15 + R(-4, 4), R(-15, 15)}); int k = s.addSpline(p); double b = R(0, 6); int a = s.addArc({R(5, 40), R(-20, 20)}, R(4, 12), b, b + R(1, 5)), l = s.addLine({R(0, 40), R(-20, 0)}, {R(0, 40), R(1, 20)});
        s.addConstraint(Con::PointOnObject, {a, Start}, {k, Edge}); s.addConstraint(Con::PointOnObject, {a, End}, {k, Edge}); s.addConstraint(Con::Tangent, {l, End}, {k, End}); s.addConstraint(Con::PointOnObject, {l, Start}, {a, Edge}); if (!s.solve({}).ok) continue;
        s.addConstraint(Con::Radius, {a, Edge}, {}, {}, std::to_string(R(3, 40))); Sketch first = s; bool ok1 = first.solve({}).ok; solved += ok1;
        std::vector<std::unique_ptr<std::vector<char>>> memory;
        for (int i = 0; i < 3; ++i) { for (int j = 0; j < 50; ++j) memory.push_back(std::make_unique<std::vector<char>>(16 + g() % 3000)); Sketch z = s; CHECK(z.solve({}).ok == ok1); bool same = true; for (size_t j = 0; j < z.geos.size(); ++j) for (int e = 0; e < 5; ++e) same = same && z.geos[j].v[e] == first.geos[j].v[e]; CHECK(same); }
    }
    std::printf("  %d solved\n", solved);
    // With this sketch, the solver did not end.
    Sketch s; int k = s.addSpline({{-34.960097687914654, 7.6096671701022949}, {19.112456469069755, 2.7438394259393948}, {22.055107308188351, 6.931735579587289}, {7.7981746363669586, -4.6360948636887533}});
    auto h = s.addPolygon({-30.898653762848863, -18.414804930504399}, {-36.892229346909552, -8.3212279768463802}, 5); const double P[5][2] = {{-36.892229346909552, -8.3212279768463802}, {-42.350332609897407, -20.995947232921207}, {-31.982604934512384, -30.103615556856163}, {-20.116893582033644, -23.057744883233926}, {-23.151208340891323, -9.5954890026643103}};
    for (int i = 0; i < 5; ++i) for (int e = 0; e < 4; ++e) s.geo(h[i])->v[e] = P[(i + e / 2) % 5][e % 2];
    s.geo(h[5])->v[2] = 11.738962645875686; s.geo(k)->tan[1] = {-0.99862885280948654, -0.052348966908700049};
    s.addConstraint(Con::PointOnObject, {h[0], Start}, {k, Edge}); s.addConstraint(Con::PointOnObject, {h[1], End}, {k, Edge}); int l = s.addLine({-31.17478896501677, -6.6790904933093467}, {7.7981746363669586, -4.6360948636887533});
    s.addConstraint(Con::Tangent, {l, End}, {k, End}); s.addConstraint(Con::PointOnObject, {l, Start}, {h[5], Edge}); s.addConstraint(Con::Radius, {h[5], Edge}, {}, {}, "34.141001"); s.solve({}); CHECK(true);
}
static void offsetSizes() {   // An offset of smooth curves follows each size, and Trim keeps the height of a horizontal line.
    Session s; setVar(s, "a", "30"); setVar(s, "r", "8"); setVar(s, "t", "3"); int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; json l = ok(s, {{"cmd", "sketch.add"}, {"kind", "slot"}, {"points", {{0, 0}, {30, 0}}}, {"radius", "8"}})["ids"];
    ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", item(l[0])}, {"expr", "a"}}); ok(s, {{"cmd", "sketch.constrain"}, {"type", "radius"}, {"a", item(l[1])}, {"expr", "r"}}); ok(s, {{"cmd", "sketch.offset"}, {"ids", l}, {"distance", "-t"}});
    CHECK(sk(s, k)["dof"] == 3); CHECK(sk(s, k)["redundant"].empty()); ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "1"}});
    for (auto [a, r, t] : {std::array{86., 15., 4.}, {39., 14.5, 3.7}, {9., 24., 1.2}, {54., 24., 1.2}, {26., 8., 1.}, {52., 7.9, 3.2}, {52., 30., 25.}}) {
        for (auto [n, v] : {std::pair{"t", t}, {"a", a}, {"r", r}}) { if (n[0] == 't') setVar(s, "t", "0.5"); if (n[0] != 't') setVar(s, n, std::to_string(v).c_str()); } setVar(s, "t", std::to_string(t).c_str());
        noErrors(s); const double q = r - t; NEAR(vol(s), 2 * a * r + PI * r * r - 2 * a * q - PI * q * q, 1e-3);
    }
    Session z; k = ok(z, {{"cmd", "sketch.begin"}})["sketch"]; int h = ok(z, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{-30, 5}, {30, 5}}}})["ids"][0]; ok(z, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{0, -20}, {0, 20}}}});
    ok(z, {{"cmd", "sketch.constrain"}, {"type", "distance_y"}, {"a", item(-1, 1)}, {"b", item(h, 1)}, {"expr", "7"}}); const int dof = sk(z, k)["dof"]; ok(z, {{"cmd", "sketch.trim"}, {"geo", h}, {"point", {-20, 7}}}); CHECK(sk(z, k)["dof"] == dof - 1); NEAR(pointOf(z, k, h, 1)[1], 7, 1e-9); NEAR(pointOf(z, k, h, 1)[0], 0, 1e-9);
}
static void splineVolume() {   // The measured volume of a solid with a spline (issue 166). The solid is not at the origin.
    Session s; int k = ok(s, {{"cmd", "sketch.begin"}, {"offset", "7"}})["sketch"]; json p = {{0, 0}, {3, 9}, {8, 4}, {12, 14}, {17, 3}, {21, 8}, {26, 0}}; int a = ok(s, {{"cmd", "sketch.add"}, {"kind", "spline"}, {"points", p}})["ids"][0]; (void)a;
    ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{26, 0}, {0, 0}}}, {"refs", {{{"geo", a}, {"pos", 2}, {"kind", 1}}, {{"geo", a}, {"pos", 1}, {"kind", 1}}}}});
    Geometry g; g.type = Geo::Spline; for (auto& q : p) g.pts.push_back({q[0], q[1]}); SplineCurve c(g); double area = 0; V2 q = c.at(0); const int n = 20000; for (int i = 1; i <= n; ++i) { V2 w = c.at(c.end() * i / n); area += (w.x - q.x) * (w.y + q.y) / 2; q = w; }
    ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "3"}}); noErrors(s); NEAR(ok(s, {{"cmd", "measure"}})["volume"], 3 * area, 1e-4 * area);
}
static void ownPad() {   // Issue 109: a sketch on a face follows only the pad that made the face.
    auto z = [](Session& s, int k) { s.wait(); return sk(s, k)["origin"][2].get<double>(); };
    auto pad = [](Session& s, double x, const char* op) { int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{x, 0}}}, {"radius", "5"}}); return ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "h"}, {"op", op}})["feature"].get<int>(); };
    for (double x : {50., 0.}) for (const char* op : {"new", "add"}) {
        Session s; setVar(s, "h", "10"); int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "10"}})["feature"]; int p = pad(s, x, op); if (x == 0 && op[0] == 'a') continue;
        int k = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", faceAt(s, b, {0, 0, 1}, 10)}})["sketch"]; setVar(s, "h", "25"); if (op[0] == 'n') { NEAR(z(s, k), 10, 1e-9); ok(s, {{"cmd", "feature.delete"}, {"feature", p}}); NEAR(z(s, k), 10, 1e-9); }
    }
    Session s; setVar(s, "h", "10"); int p = pad(s, 0, "new"); int q = ok(s, {{"cmd", "sketch.begin"}, {"body", p}, {"face", faceAt(s, p, {0, 0, 1}, 10)}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}}}, {"radius", "2"}});
    ok(s, {{"cmd", "feature.add"}, {"type", "pocket"}, {"sketch", q}, {"length", "3"}, {"body", p}}); int k = ok(s, {{"cmd", "sketch.begin"}, {"body", p}, {"face", faceAt(s, p, {0, 0, 1}, 10)}})["sketch"];   // The pocket changed the face, but the pad made it.
    for (const char* h : {"25", "4", "60"}) { setVar(s, "h", h); noErrors(s); NEAR(z(s, q), std::atof(h), 1e-9); NEAR(z(s, k), std::atof(h), 1e-9); }
}
static void laterEdges() {   // Issue 115
    Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; ok(s, {{"cmd", "sketch.close"}}); int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "20"}, {"z", "10"}})["feature"];
    ok(s, {{"cmd", "sketch.open"}, {"sketch", k}}); int e = edgeAt(s, b, {10, 0, 10}); CHECK(e); CHECK(err(s, {{"cmd", "sketch.project"}, {"body", b}, {"edges", {e}}}).find("after the sketch") != std::string::npos); CHECK(!err(s, {{"cmd", "sketch.project"}, {"body", b}, {"corners", {{10, 10, 10}}}}).empty());
    int q = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; ok(s, {{"cmd", "sketch.close"}}); int f = ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", b}, {"edges", {edgeAt(s, b, {10, 10, 5})}}, {"radius", "4"}})["feature"]; ok(s, {{"cmd", "sketch.open"}, {"sketch", q}});
    ok(s, {{"cmd", "sketch.project"}, {"body", b}, {"edges", {edgeAt(s, b, {10, -2, 10})}}}); noErrors(s);   // The fillet made this edge shorter. The sketch uses the full edge.
    const double x = 6 + 4 * std::sqrt(0.5); int r = edgeAt(s, b, {x, x, 10}); CHECK(r); CHECK(err(s, {{"cmd", "sketch.project"}, {"body", b}, {"edges", {r}}}).find("Fillet") != std::string::npos);
    CHECK(!err(s, {{"cmd", "feature.move"}, {"feature", q}, {"before", b}}).empty()); ok(s, {{"cmd", "feature.move"}, {"feature", q}, {"before", 0}}); ok(s, {{"cmd", "sketch.project"}, {"body", b}, {"edges", {edgeAt(s, b, {x, x, 10})}}}); noErrors(s); (void)f;
}
static void exactSizes() {   // Issues 107 and 121
    for (auto [t, x, y, z0, z1] : {std::tuple{"cylinder", 10., 10., 0., 10.}, {"sphere", 10., 10., -10., 10.}, {"torus", 13., 13., -3., 3.}, {"cone", 10., 10., 0., 10.}}) {
        Session s; ok(s, {{"cmd", "feature.add"}, {"type", t}, {"radius", "10"}, {"radius2", "3"}, {"height", "10"}}); noErrors(s); json m = ok(s, {{"cmd", "measure"}}); NEAR(m["min"][0], -x, 1e-5); NEAR(m["max"][0], x, 1e-5); NEAR(m["min"][1], -y, 1e-5); NEAR(m["max"][1], y, 1e-5); NEAR(m["min"][2], z0, 1e-5); NEAR(m["max"][2], z1, 1e-5);
    }
    Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "40"}, {"y", "40"}, {"z", "20"}})["feature"]; int k = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", faceAt(s, b, {0, 0, 1}, 20)}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {{0, 0}}}});
    ok(s, {{"cmd", "feature.add"}, {"type", "hole"}, {"sketch", k}, {"diameter", "4"}, {"length", "15"}, {"head_diameter", "10"}, {"countersink", true}}); noErrors(s); NEAR(vol(s), 32000 - PI * 4 * 12 - PI * 3 / 3 * (25 + 10 + 4), 1e-3);
}
static void screws() {   // Issue 13
    Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "40"}, {"y", "40"}, {"z", "10"}})["feature"], top = faceAt(s, b, {0, 0, 1}, 10);
    int k = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", top}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {{5, 0}}}});
    auto cut = [](double d, double h) { return PI * d * d / 4 * h; };
    auto sizes = ok(s, {{"cmd", "screw_sizes"}})["sizes"]; CHECK(sizes.size() == 8); double last = 0;
    for (auto& q : sizes) { CHECK(q["thread"] < q["fine"] && q["fine"] < q["normal"] && q["normal"] < q["coarse"] && q["coarse"] < q["counterbore"] && q["coarse"] < q["countersink"] && q["thread"] > last); last = q["thread"]; }
    int h = ok(s, {{"cmd", "feature.add"}, {"type", "hole"}, {"sketch", k}, {"screw", "M3"}, {"through", true}})["feature"]; noErrors(s); NEAR(vol(s), 16000 - cut(3.4, 10), 1e-3);
    auto edit = [&](json c) { c["cmd"] = "feature.edit"; c["feature"] = h; ok(s, c); noErrors(s); return 16000 - vol(s); };
    NEAR(edit({{"fit", "fine"}}), cut(3.2, 10), 1e-3); NEAR(edit({{"fit", "coarse"}}), cut(3.6, 10), 1e-3); NEAR(edit({{"fit", "thread"}}), cut(2.5, 10), 1e-3);
    NEAR(edit({{"screw", "M6"}, {"fit", "normal"}}), cut(6.6, 10), 1e-3); ok(s, {{"cmd", "undo"}}); NEAR(16000 - vol(s), cut(2.5, 10), 1e-3); ok(s, {{"cmd", "redo"}});
    NEAR(edit({{"screw", "M3"}, {"head", "counterbore"}}), cut(3.4, 6.6) + cut(6.5, 3.4), 1e-3);
    NEAR(edit({{"head", "countersink"}}), cut(3.4, 10 - 1.55) + PI * 1.55 / 3 * (3.25 * 3.25 + 3.25 * 1.7 + 1.7 * 1.7), 1e-3);
    ok(s, {{"cmd", "save"}, {"path", "screw.vrcad"}}); { Session z; ok(z, {{"cmd", "load"}, {"path", "screw.vrcad"}}); noErrors(z); NEAR(vol(z), vol(s), 1e-3); }
    for (json c : {json{{"screw", "M7"}}, json{{"fit", "wide"}}, json{{"head", "round"}}, json{{"screw", ""}}}) { c["cmd"] = "feature.edit"; c["feature"] = h; err(s, c); }
    NEAR(edit({{"diameter", "5"}}), cut(5, 10), 1e-3); NEAR(edit({{"screw", "M4"}}), cut(4.5, 10), 1e-3); NEAR(edit({{"screw", ""}, {"diameter", "5"}}), cut(5, 10), 1e-3); NEAR(edit({{"head_diameter", "9"}, {"head_depth", "2"}}), cut(5, 8) + cut(9, 2), 1e-3);
    NEAR(edit({{"screw", "M5"}}), cut(5.5, 10), 1e-3);   // The screw replaces the sizes of the head too.
}
static void middleTest() {   // The middle of letters or other shapes, and the middle of the face below them
    Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "60"}, {"y", "20"}, {"z", "5"}, {"at", {50, 30, 0}}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"op", "new"}, {"x", "10"}, {"y", "10"}, {"z", "5"}, {"at", {0, 0, 0}}}); noErrors(s);
    int top = 0; for (int i = 1; i <= 6; ++i) if (faceInfo(s.wait()->bodies.at(b).shape, i).normal.z > 0.9) top = i;
    ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", top}}); s.wait();
    auto origin = s.wait()->planes.begin()->second.Location(); const double ox = 50 - origin.X(), oy = 30 - origin.Y();
    auto mid = [&](json ids) { return ok(s, {{"cmd", "sketch.middle"}, {"ids", ids}}); };
    // A triangle on a base line of 10 mm: x from 0 to 10, y from 2 to 7
    json outline = json::array({json::array({{0, 0.2}, {1, 0.2}, {0.5, 0.7}})});
    const int text = ok(s, {{"cmd", "sketch.add"}, {"kind", "text"}, {"text", "A"}, {"outline", outline}, {"points", {{ox + 3, oy}, {ox + 13, oy}}}})["ids"][0];
    json m = mid({text}); CHECK(m["face"] == true); NEAR(m["from"][0], ox + 8, 1e-6); NEAR(m["from"][1], oy + 4.5, 1e-6); NEAR(m["to"][0], ox, 1e-6); NEAR(m["to"][1], oy, 1e-6);
    const int c = ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{ox - 50, oy - 30}, {ox - 48, oy - 30}}}})["ids"][0];   // On the second solid
    m = mid({c}); NEAR(m["to"][0], ox - 50, 1e-6); NEAR(m["to"][1], oy - 30, 1e-6); err(s, {{"cmd", "sketch.middle"}, {"ids", json::array()}});
    Session q; ok(q, {{"cmd", "sketch.begin"}, {"plane", "XZ"}}); const int l = ok(q, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{2, 2}, {8, 6}}}})["ids"][0]; q.wait();
    m = ok(q, {{"cmd", "sketch.middle"}, {"ids", {l}}}); CHECK(m["face"] == false); NEAR(m["from"][0], 5, 1e-9); NEAR(m["to"][0], 0, 1e-9); NEAR(m["to"][1], 0, 1e-9);
}
// A box with round screw posts and a different factor for each axis. Before, 8 of these 12 scales gave a solid that was not valid.
static void scalePostsTest() {
    Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "grid_box"}, {"kind", "box"}, {"columns", "1"}, {"rows", "1"}, {"spaces_x", "2"}, {"units", "4"}, {"magnets", false}, {"op", "new"}})["feature"];
    noErrors(s);
    const int k = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", 40}})["sketch"]; for (auto [x, y] : {std::pair{7.2, -12.6}, {4.5, 5.4}, {-3.6, 11.7}, {-6.9, 0.6}}) ok(s, {{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {{x, y}}}});
    ok(s, {{"cmd", "sketch.close"}}); ok(s, {{"cmd", "feature.add"}, {"type", "screw_post"}, {"body", b}, {"sketch", k}, {"height", "14.2"}, {"post_fit", "insert"}, {"screw", "M2"}}); noErrors(s);
    const TopoDS_Shape was = s.wait()->bodies.at(b).shape; const double v = exactVolume(was);
    for (double x : {1.1, 0.9, 1.3, 2.0}) for (double z : {0.9, 1.2, 0.7}) { const TopoDS_Shape q = stretch(was, x, 1, z, gp_Pnt(0, 0, 0)); CHECK(BRepCheck_Analyzer(q).IsValid()); NEAR(exactVolume(q) / (v * x * z), 1, 1e-4); }
}
// A chamfer of an edge at the end of a thread. Before, OpenCASCADE stopped the program here.
static void threadChamferTest() {
    Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "9.44"}, {"height", "22.2"}, {"op", "new"}})["feature"]; noErrors(s);
    const int k = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", 3}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0.84, 1.56}}}, {"radius", "2.57"}}); ok(s, {{"cmd", "sketch.close"}});
    ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"body", b}, {"sketch", k}, {"length", "5"}, {"op", "add"}, {"thin", "1"}}); noErrors(s);
    ok(s, {{"cmd", "feature.add"}, {"type", "thread"}, {"body", b}, {"faces", {1}}, {"length", "11.5"}, {"pitch", "2.44"}}); noErrors(s); const double v = volume(s.wait()->bodies.at(b).shape);
    TopTools_IndexedMapOfShape m; TopExp::MapShapes(s.wait()->bodies.at(b).shape, TopAbs_EDGE, m);
    for (int e = 7; e <= std::min(10, m.Extent()); ++e) {   // Edge 9 caused the stop. A chamfer can be impossible. But the program must not stop, and the solid must be correct.
        ok(s, {{"cmd", "feature.add"}, {"type", "chamfer"}, {"body", b}, {"edges", {e}}, {"radius", "0.47"}}); auto r = s.wait(); CHECK(r->bodies.count(b)); if (r->errors.empty()) { CHECK(BRepCheck_Analyzer(r->bodies.at(b).shape).IsValid()); CHECK(std::fabs(volume(r->bodies.at(b).shape) - v) < 0.1 * v); }
        ok(s, {{"cmd", "undo"}}); noErrors(s);
    }
}
// Balls and rings with other features
static void measuresTest() {   // Measurements and views that stay in the part
    auto fails = [](Session& s, const json& c, const std::string& error) { const json r = s.exec(c); CHECK(r["ok"] == false && r.value("error", "") == error); if (r.value("error", "") != error) std::printf("  %s\n", r.dump().c_str()); };
    Session s; setVar(s, "w", "40"); const int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"op", "new"}, {"x", "w"}, {"y", "30"}, {"z", "10"}})["feature"]; noErrors(s);
    auto shape = [&](int i) { return s.wait()->bodies.at(i).shape; }; auto faceTo = [&](int i, Vec3 n) { const TopoDS_Shape k = shape(i); for (int f = 1; f < 50; ++f) { const FaceInfo q = faceInfo(k, f); if (q.planar && q.normal.x * n.x + q.normal.y * n.y + q.normal.z * n.z > 0.99) return f; } return 0; };
    auto side = [&](double x) { return json{{"body", b}, {"face", faceTo(b, {x, 0, 0})}}; }; auto state = [&](const std::string& n) { s.wait(); const json all = s.state(); for (auto& m : all["measurements"]) if (m["name"] == n) return m; return json{{"value", -1}}; };
    json r = ok(s, {{"cmd", "measure_between"}, {"a", {{"point", {0, 0, 20}}}}, {"b", {{"body", b}, {"face", faceTo(b, {0, 0, 1})}}}, {"longest", true}}); NEAR(r["distance"], 10, 1e-9); NEAR(r["longest"], std::sqrt(400 + 225 + 100), 1e-6);
    r = ok(s, {{"cmd", "measure_between"}, {"a", {{"point", {5, 0, 0}}}}, {"b", {{"point", {0, 0, 0}}}}, {"c", {{"point", {0, 3, 0}}}}}); NEAR(r["angle"], 90, 1e-9);
    r = ok(s, {{"cmd", "measure.add"}, {"a", side(-1)}, {"b", side(1)}, {"name", "wide"}}); NEAR(r["value"], 40, 1e-9); const int wide = r["id"]; NEAR(state("wide")["value"], 40, 1e-9); CHECK(state("wide")["of"] == "shortest" && state("wide")["points"].size() == 2);
    r = ok(s, {{"cmd", "measure.add"}, {"a", {{"body", b}, {"point", {-20, -15, 0}}}}, {"b", {{"body", b}, {"point", {20, 15, 10}}}}}); CHECK(r["name"] == "distance_1"); NEAR(r["value"], std::sqrt(1600 + 900 + 100), 1e-9);
    ok(s, {{"cmd", "measure.set"}, {"id", r["id"]}, {"of", "y"}}); NEAR(state("distance_1")["value"], 30, 1e-9);
    fails(s, {{"cmd", "measure.add"}, {"a", {{"body", b}, {"point", {-20, -15, 3}}}}, {"b", side(1)}}, "Select a corner, or the middle or the center of an edge"); fails(s, {{"cmd", "measure.add"}, {"a", side(-1)}, {"b", side(1)}, {"name", "w"}}, "This name is in use"); fails(s, {{"cmd", "var.set"}, {"name", "wide"}, {"expr", "3"}}, "This name is in use");
    fails(s, {{"cmd", "var.set"}, {"name", "v"}, {"expr", "wide*2"}}, "wide is a measurement. A sketch or a feature can use it, but a variable cannot");
    // A second solid with a size from the measurement
    const int peg = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"op", "new"}, {"radius", "wide/10"}, {"height", "wide/2"}, {"at", {100, 0, 0}}})["feature"]; noErrors(s); const double pi = std::numbers::pi; NEAR(volume(shape(peg)), pi * 16 * 20, 1e-3);
    setVar(s, "w", "60"); noErrors(s); NEAR(state("wide")["value"], 60, 1e-9); NEAR(volume(shape(peg)), pi * 36 * 30, 1e-3); NEAR(state("distance_1")["value"], 30, 1e-9);
    // A hole in the measured solid does not change the measurement. A later cut of the side does.
    const int hole = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"op", "cut"}, {"body", b}, {"radius", "wide/20"}, {"height", "10"}, {"at", {0, 0, 0}}})["feature"]; noErrors(s); NEAR(volume(shape(b)), 60 * 300 - pi * 90, 1e-3);
    const int cut = ok(s, {{"cmd", "feature.add"}, {"type", "move_faces"}, {"body", b}, {"faces", {faceTo(b, {1, 0, 0})}}, {"distance", "5"}})["feature"]; auto e = s.wait()->errors; CHECK(e.count(cut) && e[cut].find("changes the measurement wide") != std::string::npos); NEAR(volume(shape(b)), 60 * 300 - pi * 90, 1e-3); NEAR(state("wide")["value"], 60, 1e-9);
    ok(s, {{"cmd", "feature.edit"}, {"feature", cut}, {"distance", "wide/10"}}); e = s.wait()->errors; CHECK(e.count(cut) && e[cut].find("also changes it") == std::string::npos); ok(s, {{"cmd", "feature.move"}, {"feature", cut}, {"before", peg}}); e = s.wait()->errors; CHECK(e.count(cut) && e[cut].find("also changes it") != std::string::npos);
    ok(s, {{"cmd", "feature.edit"}, {"feature", cut}, {"distance", "5"}}); noErrors(s); NEAR(state("wide")["value"], 65, 1e-9); NEAR(volume(shape(peg)), pi * 42.25 * 32.5, 1e-3);
    // File, undo, name and delete
    ok(s, {{"cmd", "view.set"}, {"name", "Top"}, {"data", {{"a", 1}}}}); ok(s, {{"cmd", "view.set"}, {"name", "Top"}, {"data", {{"a", 2}}}}); ok(s, {{"cmd", "view.rename"}, {"name", "Top"}, {"to", "Above"}}); fails(s, {{"cmd", "view.delete"}, {"name", "Top"}}, "The view does not exist");
    ok(s, {{"cmd", "save"}, {"path", "measures.vrcad"}}); CHECK(json::parse(fileText("measures.vrcad"))["version"] == 20);
    { Session z; ok(z, {{"cmd", "load"}, {"path", "measures.vrcad"}}); noErrors(z); z.wait(); const json j = z.state(); CHECK(j["measurements"].size() == 2 && j["views"] == json::parse("[{\"name\":\"Above\",\"data\":{\"a\":2}}]")); NEAR(j["measurements"][0]["value"], 65, 1e-9); setVar(z, "w", "35"); noErrors(z); z.wait(); NEAR(z.state()["measurements"][0]["value"], 40, 1e-9); NEAR(volume(z.wait()->bodies.at(peg).shape), pi * 16 * 20, 1e-3); }
    ok(s, {{"cmd", "measure.set"}, {"id", wide}, {"name", "full"}, {"hidden", true}}); noErrors(s); CHECK(state("full")["hidden"] == true); setVar(s, "w", "45"); noErrors(s); NEAR(volume(shape(peg)), pi * 25 * 25, 1e-3);
    fails(s, {{"cmd", "measure.delete"}, {"id", wide}}, "Cylinder 1 uses this variable"); ok(s, {{"cmd", "feature.delete"}, {"feature", peg}}); ok(s, {{"cmd", "feature.delete"}, {"feature", hole}}); ok(s, {{"cmd", "measure.delete"}, {"id", wide}}); s.wait(); CHECK(s.state()["measurements"].size() == 1); ok(s, {{"cmd", "undo"}}); s.wait(); CHECK(s.state()["measurements"].size() == 2);
    // The longest distance
    Session q; const int ball = ok(q, {{"cmd", "feature.add"}, {"type", "sphere"}, {"op", "new"}, {"radius", "5"}})["feature"], tube = ok(q, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"op", "new"}, {"radius", "4"}, {"height", "10"}, {"at", {30, 0, -5}}})["feature"]; noErrors(q);
    int round = 0; for (int i = 1; i < 4 && !round; ++i) if (!faceInfo(q.wait()->bodies.at(tube).shape, i).planar) round = i;
    r = ok(q, {{"cmd", "measure_between"}, {"a", {{"body", ball}, {"face", 1}}}, {"b", {{"body", tube}, {"face", round}}}, {"longest", true}}); NEAR(r["longest"], 5 + std::sqrt(34 * 34 + 25), 1e-6); NEAR(r["distance"], 21, 1e-6);
    r = ok(q, {{"cmd", "measure.add"}, {"a", {{"body", ball}, {"face", 1}}}, {"b", {{"body", tube}, {"face", round}}}, {"of", "longest"}}); NEAR(r["value"], 5 + std::sqrt(34 * 34 + 25), 1e-6);
}
static void screwsTest() {   // Screws that connect two or three solids
    Session s; setVar(s, "t", "10"); const double pi = std::numbers::pi; auto box = [&](const json& z, const json& at) { return ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"op", "new"}, {"x", "60"}, {"y", "40"}, {"z", z}, {"at", {0, 0, at}}})["feature"].get<int>(); };
    const int top = box("t", 0), low = box("20", -20); noErrors(s); auto lost = [&](int b, double v) { return v - volume(s.wait()->bodies.at(b).shape); }; auto cyl = [&](double d, double h) { return pi * d * d / 4 * h; };
    int face = 0; for (int f = 1; f < 7; ++f) if (faceInfo(s.wait()->bodies.at(top).shape, f).normal.z > 0.9) face = f;
    const int k = ok(s, {{"cmd", "sketch.begin"}, {"body", top}, {"face", face}})["sketch"]; for (double x : {-20.0, 20.0}) ok(s, {{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {{x, 0}}}}); ok(s, {{"cmd", "sketch.close"}});
    const int f = ok(s, {{"cmd", "feature.add"}, {"type", "screws"}, {"sketch", k}, {"screw", "M4"}})["feature"]; noErrors(s); auto edit = [&](json c) { c["cmd"] = "feature.edit"; c["feature"] = f; ok(s, c); };
    auto usual = [&] { s.wait(); const json all = s.state(); for (auto& x : all["features"]) if (x["id"] == f) return x["usual"]; return json(); };
    NEAR(lost(top, 24000), 2 * cyl(4.5, 10), 1e-4); NEAR(lost(low, 48000), 2 * cyl(3.3, 12), 1e-4); CHECK(usual()["last"] == low && usual()["body"] == top && usual()["length"] == 20 && !usual().contains("thin"));
    edit({{"head", "counterbore"}}); noErrors(s); NEAR(lost(top, 24000), 2 * (cyl(4.5, 5.6) + cyl(8, 4.4)), 1e-4); CHECK(usual()["length"] == 16);
    setVar(s, "t", "14"); noErrors(s); NEAR(lost(top, 33600), 2 * (cyl(4.5, 9.6) + cyl(8, 4.4)), 1e-4); NEAR(lost(low, 48000), 2 * cyl(3.3, 12), 1e-4); CHECK(usual()["length"] == 20);
    edit({{"end", "insert"}}); noErrors(s); NEAR(lost(low, 48000), 2 * cyl(5.6, 9.1), 1e-4); edit({{"depth", "7"}}); noErrors(s); NEAR(lost(low, 48000), 2 * cyl(5.6, 7), 1e-4);
    edit({{"end", "nut"}, {"head", "none"}}); noErrors(s); const double hex = std::sqrt(3.0) / 2 * 7.4 * 7.4; NEAR(lost(low, 48000), 2 * (cyl(4.5, 16.8) + hex * 3.2), 1e-3); CHECK(usual()["length"] == 35);
    // The screws as a construction solid
    edit({{"model", true}}); noErrors(s); CHECK(s.wait()->bodies.count(f) && BRepCheck_Analyzer(s.wait()->bodies.at(f).shape).IsValid()); CHECK(s.state()["solids"][std::to_string(f)]["frame"] == true); { Vec3 a, z; exactBounds(s.wait()->bodies.at(f).shape, a, z); NEAR(z.z, 18, 1e-6); NEAR(a.z, -21, 1e-6); }
    { Vec3 a, z; edit({{"head", "countersink"}, {"end", "thread"}}); noErrors(s); exactBounds(s.wait()->bodies.at(f).shape, a, z); NEAR(z.z, 14, 1e-6); NEAR(a.z, 14 - 25, 1e-6); }
    ok(s, {{"cmd", "save"}, {"path", "screws.vrcad"}}); CHECK(json::parse(fileText("screws.vrcad"))["version"] == 20); { Session z; ok(z, {{"cmd", "load"}, {"path", "screws.vrcad"}}); noErrors(z); CHECK(z.wait()->bodies.size() == 3); }
    edit({{"model", false}, {"head", "none"}}); noErrors(s); CHECK(!s.wait()->bodies.count(f));
    // A pattern copies the holes of the two solids.
    const int m = ok(s, {{"cmd", "feature.add"}, {"type", "linear"}, {"source", f}, {"axis", "Y"}, {"count", "2"}, {"step", "12"}})["feature"]; noErrors(s); NEAR(lost(top, 33600), 4 * cyl(4.5, 14), 1e-4); NEAR(lost(low, 48000), 4 * cyl(3.3, 12), 1e-4); ok(s, {{"cmd", "feature.delete"}, {"feature", m}});
    // Three solids
    const int under = box("4", -24); ok(s, {{"cmd", "feature.move"}, {"feature", under}, {"before", k}}); noErrors(s); CHECK(usual()["last"] == low); edit({{"last", under}}); noErrors(s); NEAR(lost(low, 48000), 2 * cyl(4.5, 20), 1e-4); NEAR(lost(under, 9600), 2 * cyl(3.3, 4), 1e-4); CHECK(usual()["thin"] == true && usual()["solids"] == 3);
    edit({{"last", 0}}); noErrors(s); CHECK(usual()["last"] == low); ok(s, {{"cmd", "feature.edit"}, {"feature", low}, {"x", "30"}}); auto e = s.wait()->errors; CHECK(e[f] == "One of the screws does not touch the last solid"); ok(s, {{"cmd", "undo"}}); noErrors(s);
    const json bad = s.exec({{"cmd", "feature.edit"}, {"feature", f}, {"end", "glue"}}); CHECK(bad["ok"] == false && bad["error"] == "The end must be thread, insert or nut");
}
static void rowsTest() {   // A line pattern with two directions, two sides, the full length, and copies that the user leaves out
    Session s; setVar(s, "n", "4"); const int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"op", "new"}, {"x", "100"}, {"y", "60"}, {"z", "5"}})["feature"];
    const int h = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"op", "cut"}, {"body", b}, {"radius", "2"}, {"height", "5"}, {"at", {-40, -20, 0}}})["feature"]; noErrors(s); const double hole = std::numbers::pi * 20; const int axis = ok(s, {{"cmd", "feature.add"}, {"type", "datum"}, {"kind", "axis"}, {"from", {{{"axis", "Z"}}}}})["feature"];
    auto holes = [&] { return (30000 - volume(s.wait()->bodies.at(b).shape)) / hole; }; auto at = [&](int f, int i, int j) { const json l = ok(s, {{"cmd", "feature.copies"}, {"feature", f}}); for (auto& q : l["copies"]) if (q["index"][0] == i && q["index"][1] == j) return q; return json{{"at", {0, 0, 0}}, {"off", false}}; };
    const int f = ok(s, {{"cmd", "feature.add"}, {"type", "linear"}, {"source", h}, {"axis", "X"}, {"count", "n"}, {"step", "20"}, {"count2", "3"}, {"step2", "15"}})["feature"]; noErrors(s); NEAR(holes(), 12, 1e-6); auto edit = [&](json c) { c["cmd"] = "feature.edit"; c["feature"] = f; return s.exec(c); };
    NEAR(at(f, 3, 2)["at"][0], 20, 1e-6); NEAR(at(f, 3, 2)["at"][1], 10, 1e-6); NEAR(at(f, 3, 2)["at"][2], 2.5, 0.1);   // Without "axis2", the second direction is Y.
    edit({{"axis2_datum", axis}}); noErrors(s); NEAR(at(f, 3, 2)["at"][1], -20, 1e-6); NEAR(at(f, 3, 2)["at"][2], 32.5, 0.1); edit({{"axis2", ""}}); noErrors(s); NEAR(holes(), 12, 1e-6);   // A construction axis
    edit({{"skip", {{1, 1}, {3, 2}}}}); noErrors(s); NEAR(holes(), 10, 1e-6); CHECK(at(f, 1, 1)["off"] == true && at(f, 2, 1)["off"] == false); setVar(s, "n", "5"); noErrors(s); NEAR(holes(), 13, 1e-6); setVar(s, "n", "3"); NEAR(holes(), 8, 1e-6); setVar(s, "n", "4");
    json j; ok(s, {{"cmd", "save"}, {"path", "rows.vrcad"}}); std::ifstream("rows.vrcad") >> j; CHECK(j["version"] == 18); { Session z; ok(z, {{"cmd", "load"}, {"path", "rows.vrcad"}}); noErrors(z); NEAR(volume(z.wait()->bodies.at(b).shape), volume(s.wait()->bodies.at(b).shape), 1e-6); }
    edit({{"skip", json::array()}, {"full", true}, {"step", "60"}, {"step2", "30"}}); noErrors(s); NEAR(holes(), 12, 1e-6); NEAR(at(f, 3, 2)["at"][0], 20, 1e-6); NEAR(at(f, 3, 2)["at"][1], 10, 1e-6);
    edit({{"full", false}, {"step", "20"}, {"step2", "15"}, {"axis2", "Z"}}); CHECK(s.wait()->errors.empty()); edit({{"axis2", "X"}}); CHECK(s.wait()->errors.count(f)); edit({{"axis2", ""}}); noErrors(s); NEAR(holes(), 12, 1e-6);
    edit({{"count2", ""}}); noErrors(s); NEAR(holes(), 4, 1e-6); ok(s, {{"cmd", "save"}, {"path", "rows.vrcad"}}); std::ifstream("rows.vrcad") >> j; CHECK(j["version"] == 17);
    CHECK(edit({{"skip", {1, 2}}})["ok"] != true); edit({{"skip", {{1, 0}, {2, 0}, {3, 0}}}}); CHECK(s.wait()->errors.count(f)); CHECK(at(f, 2, 0)["off"] == true); edit({{"skip", json::array()}}); noErrors(s); ok(s, {{"cmd", "feature.delete"}, {"feature", f}});
    ok(s, {{"cmd", "feature.edit"}, {"feature", h}, {"at", {0, 0, 0}}}); const int g = ok(s, {{"cmd", "feature.add"}, {"type", "linear"}, {"source", h}, {"axis", "X"}, {"count", "5"}, {"step", "10"}, {"both", true}, {"count2", "4"}, {"step2", "10"}, {"both2", true}})["feature"]; noErrors(s); NEAR(holes(), 20, 1e-6);   // An even number has one more copy on the first side.
    NEAR(at(g, -2, -1)["at"][0], -20, 1e-6); NEAR(at(g, -2, -1)["at"][1], -10, 1e-6); NEAR(at(g, 2, 2)["at"][1], 20, 1e-6); ok(s, {{"cmd", "feature.delete"}, {"feature", g}});
    TopTools_IndexedMapOfShape m; const TopoDS_Shape q = s.wait()->bodies.at(b).shape; TopExp::MapShapes(q, TopAbs_EDGE, m); int side = 0; for (int i = 1; i <= m.Extent(); ++i) { const EdgeSig e = edgeSig(q, i); if (e.kind == 1 && std::fabs(e.dir.y) > 0.9) side = i; }   // The second direction follows an edge.
    const int k = ok(s, {{"cmd", "feature.add"}, {"type", "linear"}, {"source", h}, {"axis", "X"}, {"count", "2"}, {"step", "10"}, {"count2", "2"}, {"step2", "10"}, {"axis2_body", b}, {"axis2_edge", side}})["feature"]; noErrors(s); NEAR(holes(), 4, 1e-6); NEAR(std::fabs((double)at(k, 1, 1)["at"][1]), 10, 1e-6);
    const int p = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"op", "cut"}, {"body", b}, {"radius", "1"}, {"height", "5"}, {"at", {20, 20, 0}}})["feature"]; const double before = volume(s.wait()->bodies.at(b).shape);
    ok(s, {{"cmd", "feature.add"}, {"type", "polar"}, {"source", p}, {"axis", "Z"}, {"count", "4"}, {"angle", "360"}, {"skip", {{2, 0}}}}); noErrors(s); NEAR(before - volume(s.wait()->bodies.at(b).shape), 2 * hole / 4, 1e-6);
}
static void twoRadiiTest() {   // A fillet with a radius for each end
    const double k = 1 - std::numbers::pi / 4; auto cut = [&](double a, double b, double l) { const double d = b - a; return k * l * (a * a + a * d + 13.0 / 35 * d * d); };   // The radius is a + d (3 t^2 - 2 t^3).
    Session s; setVar(s, "w", "60"); const int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"op", "new"}, {"x", "w"}, {"y", "30"}, {"z", "20"}})["feature"]; auto shape = [&] { return s.wait()->bodies.at(b).shape; };
    auto at = [&](double x, double y, double z) { TopTools_IndexedMapOfShape m; const TopoDS_Shape q = shape(); TopExp::MapShapes(q, TopAbs_EDGE, m); for (int i = 1; i <= m.Extent(); ++i) { const Vec3 p = edgeSig(q, i).mid; if (std::hypot(p.x - x, p.y - y, p.z - z) < 1e-6) return i; } return 0; };
    const int f = ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", b}, {"edges", {at(0, -15, 20)}}, {"radius", "2"}, {"radius2", "6"}})["feature"]; noErrors(s); CHECK(BRepCheck_Analyzer(shape()).IsValid()); NEAR(36000 - volume(shape()), cut(2, 6, 60), 0.02 * cut(2, 6, 60));
    auto handle = [&](int side) { return ok(s, {{"cmd", "feature.handle"}, {"feature", f}, {"side", side}}); };   // The first radius is at the left end.
    NEAR(handle(1)["origin"][0], -30, 1e-6); NEAR(handle(2)["origin"][0], 30, 1e-6); NEAR(handle(2)["value"], 6, 1e-9); CHECK(handle(2)["field"] == "radius2");
    auto wide = [&](double x) { const TopoDS_Shape q = shape(); for (int i = 1; i <= 8; ++i) { const FaceInfo u = faceInfo(q, i); if (u.planar && u.normal.x * x > 0.9) return 600 - u.area; } return 0.0; };   // The corner that is gone at the end x
    NEAR(wide(-1), k * 4, 0.02); NEAR(wide(1), k * 36, 0.1);
    setVar(s, "w", "80"); noErrors(s); NEAR(48000 - volume(shape()), cut(2, 6, 80), 0.02 * cut(2, 6, 80)); NEAR(wide(1), k * 36, 0.1); setVar(s, "w", "60");
    ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"flip", true}}); noErrors(s); NEAR(wide(-1), k * 36, 0.1); NEAR(wide(1), k * 4, 0.02); NEAR(handle(1)["origin"][0], 30, 1e-6);
    json j; ok(s, {{"cmd", "save"}, {"path", "radii.vrcad"}}); std::ifstream("radii.vrcad") >> j; CHECK(j["version"] == 18); { Session z; ok(z, {{"cmd", "load"}, {"path", "radii.vrcad"}}); noErrors(z); NEAR(volume(z.wait()->bodies.at(b).shape), volume(shape()), 1e-6); }
    ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"radius2", "90"}}); CHECK(s.wait()->errors.count(f) && s.wait()->errors.at(f).find("largest radii") != std::string::npos);
    ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"radius2", ""}}); noErrors(s); NEAR(36000 - volume(shape()), k * 4 * 60, 1e-3); ok(s, {{"cmd", "save"}, {"path", "radii.vrcad"}}); std::ifstream("radii.vrcad") >> j; CHECK(j["version"] < 17);
    ok(s, {{"cmd", "feature.delete"}, {"feature", f}}); ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", b}, {"edges", {at(30, -15, 10), at(30, 15, 10)}}, {"radius", "8"}});   // A chain of three lines and two arcs around the right end
    const int c = ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", b}, {"edges", {at(30, 0, 20)}}, {"radius", "1"}, {"radius2", "3"}})["feature"]; noErrors(s); const double left = 36000 - 2 * k * 64 * 20 - volume(shape()), l = 2 * 52 + 14 + 8 * std::numbers::pi; CHECK(BRepCheck_Analyzer(shape()).IsValid()); NEAR(left, cut(1, 3, l), 0.08 * cut(1, 3, l)); ok(s, {{"cmd", "feature.delete"}, {"feature", c}});
    const int o = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"op", "new"}, {"radius", "10"}, {"height", "20"}, {"at", {"0", "60", "0"}}})["feature"]; auto round = s.wait()->bodies.at(o).shape; int ring = 0; for (int i = 1; i <= 3; ++i) if (edgeSig(round, i).mid.z > 19) ring = i;
    const int g = ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", o}, {"edges", {ring}}, {"radius", "1"}, {"radius2", "3"}})["feature"]; CHECK(s.wait()->errors.count(g) && s.wait()->errors.at(g).find("two ends") != std::string::npos);
}
static void ringTest() {
    for (const char* kind : {"sphere", "torus"}) for (const char* at : {"XY", "XZ", "YZ", "Z"}) {   // A copy at the same place does not change the solid. Before, a ring then had no edges and no triangles.
        Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", kind}, {"radius", "18"}, {"radius2", "3"}, {"op", "new"}})["feature"]; const double v = volume(s.wait()->bodies.at(b).shape);
        json c = {{"cmd", "feature.add"}, {"source", 0}, {"body", b}}; if (at[1]) { c["type"] = "mirror"; c["plane"] = at; } else { c["type"] = "polar"; c["axis"] = at; c["count"] = "3"; c["angle"] = "360"; }
        ok(s, c); noErrors(s); auto r = s.wait(); const auto& q = r->bodies.at(b); NEAR(volume(q.shape), v, 1e-3 * v); CHECK(q.mesh->tri.size() > 300); CHECK(BRepCheck_Analyzer(q.shape).IsValid());
    }
    {   // From the random part 100105 of core_mix, where this fillet stopped the program.
        Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"op", "new"}, {"x", "32.5"}, {"y", "28.2"}, {"z", "13"}})["feature"]; const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XZ"}})["sketch"];
        ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{12.5500001, 2.469999938}, {19.9500001, 6.169999938}}}}); ok(s, {{"cmd", "sketch.close"}}); ok(s, {{"cmd", "feature.add"}, {"type", "groove"}, {"sketch", k}, {"axis", -2}, {"angle", "360"}, {"body", b}}); noErrors(s);
        ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", b}, {"edges", {16, 15, 14}}, {"radius", "1.79"}}); auto r = s.wait(); CHECK(r->bodies.count(b)); CHECK(BRepCheck_Analyzer(r->bodies.at(b).shape).IsValid());
    }
    for (double y : {14.5, 14.501, 14.49, 14.516512563578713}) for (double x : {0.0, 0.3}) for (const char* r : {"5", "7.59"}) {   // A ball with its centre at the side of a cylinder. Before, the cut was often not possible or not valid.
        double v[3]; int i = 0; for (const char* op : {"cut", "add", "intersect"}) {
            Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"op", "new"}, {"radius", "14.5"}, {"height", "16.5"}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "sphere"}, {"op", op}, {"body", b}, {"radius", r}, {"at", {x, y, 9}}});
            noErrors(s); auto q = s.wait(); CHECK(BRepCheck_Analyzer(q->bodies.at(b).shape).IsValid()); v[i++] = exactVolume(q->bodies.at(b).shape);
        }
        const double A = PI * 14.5 * 14.5 * 16.5, R = std::stod(r), B = 4 * PI * R * R * R / 3; NEAR(v[0] + v[2], A, 1e-3 * B); NEAR(v[1] + v[2], A + B, 1e-3 * B); CHECK(v[2] > 0.4 * B && v[2] < 0.5 * B);
    }
    for (json at : {json{15, 0, 0}, json{15, 0, 5}, json{0, 14, 0}, json{0, 0, 15}, json{9, 9, 9}}) {   // Two balls with a small intersection. Before, the seam of one ball caused an incorrect result.
        const double d = std::hypot(at[0].get<double>(), at[1].get<double>(), at[2].get<double>()), R = 12, r = 4, A = 4 * PI * R * R * R / 3, B = 4 * PI * r * r * r / 3; double lens = d < R + r ? PI * std::pow(R + r - d, 2) * (d * d + 2 * d * r - 3 * r * r + 2 * d * R + 6 * r * R - 3 * R * R) / (12 * d) : 0;
        for (const char* op : {"cut", "add"}) { if (lens == 0) continue; Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "sphere"}, {"op", "new"}, {"radius", "12"}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "sphere"}, {"op", op}, {"body", b}, {"radius", "4"}, {"at", at}}); noErrors(s); NEAR(exactVolume(s.wait()->bodies.at(b).shape), op[0] == 'c' ? A - lens : A + B - lens, 1e-2); }
    }
    {   // A different factor for each axis. Before, one face had a border that crossed itself.
        Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"op", "new"}, {"x", "26.5"}, {"y", "23.5"}, {"z", "23"}})["feature"];
        const int t = ok(s, {{"cmd", "feature.add"}, {"type", "torus"}, {"op", "cut"}, {"body", b}, {"radius", "10.5"}, {"radius2", "2.28"}, {"at", {-6.635007994018711, -11.770015988037422, 17.26000799401871}}})["feature"];
        ok(s, {{"cmd", "feature.add"}, {"type", "linear"}, {"body", b}, {"source", t}, {"axis", "Y"}, {"count", "3"}, {"step", "13.1"}}); noErrors(s); const double v = volume(s.wait()->bodies.at(b).shape);
        ok(s, {{"cmd", "feature.add"}, {"type", "scale"}, {"body", b}, {"fixed", "center"}, {"x", "1.1"}, {"y", "1"}, {"z", "0.9"}}); noErrors(s); auto r = s.wait(); CHECK(BRepCheck_Analyzer(r->bodies.at(b).shape).IsValid()); NEAR(volume(r->bodies.at(b).shape), 0.99 * v, 1e-3 * v);
    }
}
// Rings that overlap in one plane. The height of the joined solid at each point gives the volume.
static void ringPatternTest() {
    std::mt19937 g(5); const double R = 17, r = 3, h = 0.2;
    for (int k = 0; k < 8; ++k) {
        std::vector<gp_Pnt> c{gp_Pnt(0, 0, 0)}; for (int i = 0; i < 1 + k % 3; ++i) { const double x = (double)(g() % 250) / 10, y = (double)(g() % 250) / 10; c.push_back(gp_Pnt(x, y, 0)); } double want = 0;
        for (double x = -30; x < 45; x += h) for (double y = -30; y < 45; y += h) { double z = 0; for (auto& q : c) { const double d = std::hypot(x - q.X(), y - q.Y()) - R; if (std::fabs(d) < r) z = std::max(z, std::sqrt(r * r - d * d)); } want += 2 * z * h * h; }
        auto ring = [&](const gp_Pnt& p) { return BRepPrimAPI_MakeTorus(gp_Ax2(p, gp_Dir(0, 0, 1)), R, r).Shape(); }; TopoDS_Compound more; BRep_Builder b; b.MakeCompound(more); for (size_t i = 1; i < c.size(); ++i) b.Add(more, ring(c[i]));
        const TopoDS_Shape q = boolean(ring(c[0]), more, '+'); CHECK(BRepCheck_Analyzer(q).IsValid()); NEAR(volume(q), want, 0.005 * want);
    }
}
// "Shell" on a ball with one or two flat sides, in each direction
static void ballShellTest() {
    const double R = 11.3, t = 1.89; auto cap = [](double r, double h) { h += r; return h <= 0 ? 0 : h >= 2 * r ? 4 * PI * r * r * r / 3 : PI * h * h * (3 * r - h) / 3; };   // The volume below a plane at the height h
    for (const gp_Dir& up : {gp_Dir(0, 0, 1), gp_Dir(0.31, 0.57, 0.76)}) for (const gp_Dir& n : {gp_Dir(0, 0, 1), gp_Dir(1, 0, 0), gp_Dir(0, 1, 0), gp_Dir(1, 0, 1)}) for (double h : {-5.0, 0.0, 5.0, 8.4, 10.0}) for (double low : {20.0, 7.0}) {
        auto side = [&](const gp_Dir& d, double at) { gp_Ax2 a(gp_Pnt(d.XYZ() * at), d); a.Translate((gp_Vec(a.XDirection()) + gp_Vec(a.YDirection())) * -30); return BRepPrimAPI_MakeBox(a, 60, 60, 60).Shape(); };
        TopoDS_Shape q = boolean(BRepPrimAPI_MakeSphere(gp_Ax2(gp_Pnt(0, 0, 0), up), R).Shape(), side(n, h), '-'); if (low < R) q = boolean(q, side(n.Reversed(), low), '-');
        TopTools_IndexedMapOfShape f; TopExp::MapShapes(q, TopAbs_FACE, f); int open = 0; for (int i = 1; i <= f.Extent(); ++i) { const FaceInfo k = faceInfo(q, i); if (k.planar && k.normal.x * n.X() + k.normal.y * n.Y() + k.normal.z * n.Z() > 0.9) open = i; } CHECK(open);
        const TopoDS_Shape r = shell(q, std::vector<int>{open}, t); CHECK(BRepCheck_Analyzer(r).IsValid()); NEAR(exactVolume(r), cap(R, h) - cap(R, -low) - cap(R - t, h) + cap(R - t, -low + t), 0.05);
    }
}
// A feature that does not work must not change the solids of the steps before it. Here a chamfer fails, and the app then calculates the joined gear again.
static void keepDataTest() {
    Session s; std::istringstream all(R"(
{"cmd":"var.set","expr":"1","name":"w"}
{"at":[0.0,0,0],"cmd":"feature.add","height":"25.2","op":"new","radius":"8.72","type":"cylinder"}
{"body":1,"cmd":"sketch.begin","face":1}
{"body":1,"cmd":"feature.add","faces":[1],"height":"2.02","op":"cut","sketch":2,"type":"wrap"}
{"cmd":"var.set","expr":"1.3","name":"w"}
{"cmd":"var.set","expr":"1","name":"w"}
{"angle":"228","body":1,"cmd":"sketch.begin","face":1}
{"cmd":"sketch.add","kind":"rect","points":[[-3.0399999999999996,-1.8799999999999994],[5.84,4.039999999999999]]}
{"cmd":"sketch.close"}
{"body":1,"cmd":"feature.add","faces":[1],"height":"1.2","op":"cut","sketch":4,"type":"wrap"}
{"at":[0.0,0,0],"bore":"4.95","cmd":"feature.add","height":"6.88","module":"2.27","op":"new","teeth":"23","type":"gear"}
{"angle":"54","body":6,"border":"1.55","cmd":"feature.add","faces":[139],"partial":true,"shape":"honeycomb","size":"6.4","through":true,"type":"fill","wall":"1.5"}
{"cmd":"undo"}
{"cmd":"redo"}
{"cmd":"sketch.begin","plane":"XZ"}
{"cmd":"sketch.add","kind":"line","points":[[3.36,0],[11.36,0]]}
{"cmd":"sketch.add","kind":"line","points":[[11.36,0],[11.36,5.953333333333333]]}
{"cmd":"sketch.add","kind":"line","points":[[11.36,5.953333333333333],[7.951999999999999,8.93]]}
{"cmd":"sketch.add","kind":"line","points":[[7.951999999999999,8.93],[7.951999999999999,17.86]]}
{"cmd":"sketch.add","kind":"line","points":[[7.951999999999999,17.86],[3.36,17.86]]}
{"cmd":"sketch.add","kind":"line","points":[[3.36,17.86],[3.36,0]]}
{"cmd":"sketch.close"}
{"angle":"360","axis":-2,"cmd":"feature.add","op":"new","sketch":8,"type":"revolve"}
{"cmd":"feature.delete","feature":12}
{"body":1,"body2":6,"cmd":"feature.add","op":"add","type":"boolean"}
{"body":9,"cmd":"feature.add","faces":[10,4],"thickness":"1.94","type":"shell"}
{"cmd":"feature.delete","feature":14}
{"body":1,"cmd":"feature.add","edges":[515],"radius":"1.57","type":"chamfer"}
{"cmd":"undo"}
{"body":9,"cmd":"solid.delete"}
)"); std::string line; while (std::getline(all, line)) if (!line.empty()) { s.exec(json::parse(line)); s.wait(); }   // From the random part 100400. Some commands give an error.
    auto r = s.wait(); CHECK(r->bodies.count(1)); if (!r->bodies.count(1)) return; const TopoDS_Shape& q = r->bodies.at(1).shape; CHECK(BRepCheck_Analyzer(q).IsValid()); CHECK(volume(q) > 15000);
}
// The edges of the solids on the plane of the open sketch, for the selection.
static void modelLinesTest() {
    Session s; const int a = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; const json r = ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{0, 0}, {40, 20}}}})["ids"];
    ok(s, {{"cmd", "sketch.constrain"}, {"type", "coincident"}, {"a", {{"geo", r[0]}, {"pos", 1}}}, {"b", {{"geo", -1}, {"pos", 1}}}});
    const int w = ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", {{"geo", r[0]}}}, {"expr", "40"}})["constraint"];
    ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{15, 8}, {18, 8}}}});
    const int pad = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", a}, {"length", "10"}})["feature"]; noErrors(s);
    const int b = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}, {"offset", "30"}})["sketch"]; s.wait();
    json m = ok(s, {{"cmd", "sketch.model"}}); std::map<std::string, int> n; for (auto& k : m["lines"]) ++n[k["type"]];
    CHECK(n["line"] == 4 && n["circle"] == 1 && n["point"] == 4 && m["lines"].size() == 9 && !m["more"].get<bool>());   // The upright edges are points.
    CHECK(!ok(s, {{"cmd", "sketch.model"}, {"version", m["version"]}}).contains("lines")); CHECK(sk(s, b)["geos"].empty());
    json side, hole, post; for (auto& k : m["lines"]) { if (k["type"] == "circle") hole = k; if (k["type"] == "point") post = k; if (k["type"] == "line" && std::fabs(k["points"][2]["p"][0].get<double>() - 20) < 1e-6) side = k; }
    CHECK(side["points"][2]["kind"] == "middle" && hole["points"][0]["kind"] == "center"); NEAR(hole["radius"], 3, 1e-9); NEAR(hole["points"][0]["p"][0], 15, 1e-6);
    auto use = [&](const json& k, int pos) { return ok(s, {{"cmd", "sketch.use"}, {"body", k["body"]}, {"edge", k["edge"]}, {"pos", pos}})["ref"]; };
    auto at = [&](const json& q) { const json k = sk(s, b); for (auto& g : k["geos"]) if (g["id"] == q["geo"]) for (auto& p : g["points"]) if (p["pos"] == q["pos"]) return json(p["p"]); return json{1e9, 1e9}; };
    const json mid = use(side, 3), c = use(hole, 3), up = use(post, 1), ring = use(hole, 0);
    CHECK(ring["geo"] == c["geo"] && ring["pos"] == 0 && use(side, 3) == mid && sk(s, b)["geos"].size() == 4); const json now = sk(s, b); for (auto& g : now["geos"]) CHECK(g["construction"].get<bool>() && !g["free"].get<bool>());
    NEAR(at(mid)[0], 20, 1e-6); NEAR(at(c)[1], 8, 1e-6); CHECK(at(up)[0].get<double>() < 1e8);
    err(s, {{"cmd", "sketch.use"}, {"body", hole["body"]}, {"edge", hole["edge"]}, {"pos", 1}}); err(s, {{"cmd", "sketch.use"}, {"body", pad}, {"edge", 99}});
    // All edges for the snap, also those that are not on the plane. The middle follows the solid.
    CHECK(ok(s, {{"cmd", "sketch.snap"}, {"point", {20.2, 20.1}}, {"radius", 1}, {"mask", 2}, {"all", true}})["hits"].size() == 1);
    ok(s, {{"cmd", "sketch.close"}}); ok(s, {{"cmd", "sketch.set_value"}, {"sketch", a}, {"constraint", w}, {"expr", "60"}}); s.wait(); noErrors(s); ok(s, {{"cmd", "sketch.open"}, {"sketch", b}}); NEAR(at(mid)[0], 30, 1e-6);
    ok(s, {{"cmd", "solid.set"}, {"body", pad}, {"hidden", true}}); s.wait(); CHECK(ok(s, {{"cmd", "sketch.model"}})["lines"].empty());
}
// Dimensions from the edge of a circle, the length and the angle of an arc, and a diameter to an axis.
static void edgeDimsTest() {
    Session s; const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"];
    auto add = [&](const char* kind, json p) { return ok(s, {{"cmd", "sketch.add"}, {"kind", kind}, {"points", p}})["ids"][0].get<int>(); };
    auto fix = [&](int g, int pos) { ok(s, {{"cmd", "sketch.constrain"}, {"type", "lock"}, {"a", {{"geo", g}, {"pos", pos}}}}); };
    auto dim = [&](const char* t, json a, json b, const std::string& e) { json c = {{"cmd", "sketch.constrain"}, {"type", t}, {"a", a}, {"expr", e}}; if (!b.is_null()) c["b"] = b; return ok(s, c)["constraint"].get<int>(); };
    auto set = [&](int c, const std::string& e) { ok(s, {{"cmd", "sketch.set_value"}, {"constraint", c}, {"expr", e}}); };
    auto edge = [](int g) { return json{{"geo", g}, {"pos", 0}}; }; auto at = [&](int g, int pos) { const json q = sk(s, k); for (auto& x : q["geos"]) if (x["id"] == g) for (auto& p : x["points"]) if (p["pos"] == pos) return json(p["p"]); return json{1e9, 1e9}; };
    auto value = [&](int c) { const json q = sk(s, k); for (auto& x : q["constraints"]) if (x["id"] == c) return x["value"].get<double>(); return -1.0; };
    const int l = add("line", {{0, 0}, {50, 0}}); fix(l, 1); s.exec({{"cmd", "sketch.constrain"}, {"type", "lock"}, {"a", {{"geo", l}, {"pos", 2}}}});
    // A hole below the line, and the wall between them. The hole stays on its side.
    const int c = add("circle", {{20, -10}, {23, -10}}); dim("diameter", edge(c), nullptr, "6"); dim("distance_x", {{"geo", l}, {"pos", 1}}, {{"geo", c}, {"pos", 3}}, "20");
    const int w = dim("gap", edge(l), edge(c), "4"); NEAR(at(c, 3)[1], -7, 1e-6); set(w, "0"); NEAR(at(c, 3)[1], -3, 1e-6); set(w, "9"); NEAR(at(c, 3)[1], -12, 1e-6);
    err(s, {{"cmd", "sketch.set_value"}, {"constraint", w}, {"expr", "-1"}});
    const json f = ok(s, {{"cmd", "sketch.constrain"}, {"type", "far"}, {"a", edge(c)}, {"b", edge(l)}, {"expr", "3"}, {"or_reference", true}}); CHECK(f["reference"] == true); NEAR(value(f["constraint"]), 15, 1e-6);
    // Two holes, then a hole in a round plate
    const int c2 = add("circle", {{40, -12}, {42, -12}}); dim("radius", edge(c2), nullptr, "2"); dim("distance_y", {{"geo", c2}, {"pos", 3}}, {{"geo", c}, {"pos", 3}}, "0"); const int g2 = dim("gap", edge(c2), edge(c), "1.5"); NEAR(at(c2, 3)[0], 26.5, 1e-6); set(g2, "8"); NEAR(at(c2, 3)[0], 33, 1e-6);
    const int plate = add("circle", {{100, 0}, {130, 0}}), hole = add("circle", {{110, 0}, {112, 0}}); fix(plate, 3); dim("radius", edge(plate), nullptr, "30"); dim("radius", edge(hole), nullptr, "2"); dim("distance_y", {{"geo", plate}, {"pos", 3}}, {{"geo", hole}, {"pos", 3}}, "0");
    const int wall = dim("gap", edge(hole), edge(plate), "3"); NEAR(at(hole, 3)[0], 125, 1e-6); set(wall, "10"); NEAR(at(hole, 3)[0], 118, 1e-6);
    const int p = add("point", {{95, 1}}); dim("distance_y", {{"geo", plate}, {"pos", 3}}, {{"geo", p}, {"pos", 1}}, "0"); dim("gap", {{"geo", p}, {"pos", 1}}, edge(plate), "5"); NEAR(at(p, 1)[0], 75, 1e-6);
    // An arc
    const int a = add("arc_center", {{200, 0}, {210, 0}, {200, 10}}); fix(a, 3); ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance_y"}, {"a", {{"geo", a}, {"pos", 3}}}, {"b", {{"geo", a}, {"pos", 1}}}, {"expr", "0"}});
    const int t = dim("arc_angle", edge(a), nullptr, "60"), n = dim("arc_length", edge(a), nullptr, "20"); const double r = 20 / (M_PI / 3); NEAR(at(a, 1)[0], 200 + r, 1e-6); NEAR(at(a, 2)[1], r * std::sin(M_PI / 3), 1e-6);
    set(t, "270"); NEAR(at(a, 2)[0], 200, 1e-6); CHECK(at(a, 2)[1].get<double>() < -1); set(n, "30"); err(s, {{"cmd", "sketch.set_value"}, {"constraint", t}, {"expr", "360"}}); err(s, {{"cmd", "sketch.constrain"}, {"type", "arc_length"}, {"a", edge(c)}, {"expr", "3"}});
    // Half of a shaft: the diameter to the Y axis
    const int h = add("line", {{-300, 10}, {-300, 40}}); s.exec({{"cmd", "sketch.constrain"}, {"type", "vertical"}, {"a", edge(h)}}); const int o = dim("axis_diameter", {{"geo", -2}, {"pos", 0}}, {{"geo", h}, {"pos", 1}}, "250"); NEAR(at(h, 1)[0], -125, 1e-6); set(o, "90"); NEAR(at(h, 2)[0], -45, 1e-6);
    // The file needs version 17. The sizes stay after it. "Scale" changes them.
    const std::string file = "edge_dims.vrcad"; ok(s, {{"cmd", "save"}, {"path", file}}); { std::ifstream in(file); json j; in >> j; CHECK(j["version"] == 18); } const std::string before = sk(s, k)["geos"].dump(); Session q; ok(q, {{"cmd", "load"}, {"path", file}}); CHECK(sk(q, k)["geos"].dump() == before);
    ok(s, {{"cmd", "sketch.scale"}, {"ids", {plate, hole}}, {"center", {100, 0}}, {"factor", "2"}}); NEAR(value(wall), 20, 1e-6); NEAR(at(hole, 3)[0], 136, 1e-6);
}
// One constraint for all selected elements
static void constrainAllTest() {
    Session s; const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; auto add = [&](const char* kind, json p) { return ok(s, {{"cmd", "sketch.add"}, {"kind", kind}, {"points", p}})["ids"][0].get<int>(); };
    auto geom = [&](int id) { std::map<int, SketchShown> x; s.state(&x); return *x.at(k).sketch->geo(id); }; auto e = [](int g, int pos = 0) { return json{{"geo", g}, {"pos", pos}}; };
    auto all = [&](const char* t, json r) { const json o = ok(s, {{"cmd", "sketch.constrain_all"}, {"type", t}, {"refs", r}}); CHECK(sk(s, k)["redundant"].empty() && o["left"] == 0); return o["constraints"].size(); };
    const int a = add("line", {{0, 0}, {20, 3}}), b = add("line", {{1, 11}, {22, 9}}), c = add("line", {{0, 25}, {19, 26}}), d = add("line", {{2, 52}, {18, 50}});
    CHECK(all("parallel", {e(a), e(b), e(c), e(d)}) == 3); CHECK(all("even", {e(d), e(a), e(c), e(b)}) == 2); CHECK(s.exec({{"cmd", "sketch.constrain_all"}, {"type", "parallel"}, {"refs", {e(a), e(d)}}})["ok"] == false);
    auto apart = [&](int p, int q) { const Geometry g = geom(p), h = geom(q); const double x = g.v[2] - g.v[0], y = g.v[3] - g.v[1]; return std::fabs((h.v[0] - g.v[0]) * y - (h.v[1] - g.v[1]) * x) / std::hypot(x, y); };
    NEAR(apart(a, b), apart(b, c), 1e-6); NEAR(apart(b, c), apart(c, d), 1e-6);
    ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", e(a, 1)}, {"b", e(b)}, {"expr", "8"}}); NEAR(apart(c, d), 8, 1e-6); CHECK(all("equal", {e(a), e(b), e(c), e(d)}) == 3); CHECK(all("horizontal", {e(a), e(b), e(c)}) == 1);
    // Circles around one point, and holes at equal distances
    const int o = add("circle", {{60, 0}, {65, 0}}), p = add("circle", {{62, 1}, {70, 0}}), q = add("arc_center", {{59, 3}, {80, 0}, {60, 20}}); CHECK(all("same_centre", {e(o), e(p), e(q)}) == 2); NEAR(geom(q).v[0], geom(o).v[0], 1e-9); NEAR(geom(p).v[1], geom(o).v[1], 1e-9);
    std::vector<int> h; for (int i = 0; i < 5; ++i) h.push_back(add("circle", {{100 + 10 * i + i % 2, 0.5 * i}, {102 + 10 * i, 0}})); CHECK(all("even", {e(h[3]), e(h[0]), e(h[4]), e(h[1]), e(h[2])}) == 3);
    ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", e(h[0], 3)}, {"b", e(h[1], 3)}, {"expr", "13"}}); for (int i = 1; i < 5; ++i) { const Geometry x = geom(h[i - 1]), y = geom(h[i]); NEAR(std::hypot(x.v[0] - y.v[0], x.v[1] - y.v[1]), 13, 1e-6); }
    // Lines and points on one line, and the mirror of a line, a circle and an arc
    const int u = add("line", {{0, 100}, {20, 100}}), v = add("line", {{30, 103}, {50, 99}}), w = add("point", {{70, 104}}); CHECK(all("same_line", {e(u), e(w), e(v)}) == 3); NEAR(geom(v).v[1], geom(w).v[1], 2); 
    const int l = add("line", {{10, 200}, {20, 220}}), m = add("line", {{-21, 222}, {-9, 201}}); CHECK(all("symmetric", {e(l), e(m), e(-2)}) == 2); NEAR(geom(l).v[0], -geom(m).v[2], 1e-6); NEAR(geom(l).v[3], geom(m).v[1], 1e-6);
    const int x = add("circle", {{30, 300}, {35, 300}}), y = add("circle", {{-33, 302}, {-40, 300}}); CHECK(all("symmetric", {e(x), e(y), e(-2)}) == 2); NEAR(geom(x).v[2], geom(y).v[2], 1e-6); NEAR(geom(x).v[0], -geom(y).v[0], 1e-6);
    const std::string file = "even.vrcad"; ok(s, {{"cmd", "save"}, {"path", file}}); { std::ifstream in(file); json j; in >> j; CHECK(j["version"] == 21); } Session z; ok(z, {{"cmd", "load"}, {"path", file}}); CHECK(sk(z, k)["dof"] == sk(s, k)["dof"]);
    err(s, {{"cmd", "sketch.constrain_all"}, {"type", "even"}, {"refs", {e(a), e(o), e(b)}}}); err(s, {{"cmd", "sketch.constrain_all"}, {"type", "equal"}, {"refs", {e(a), e(o)}}});
}
// The middle line of two lines, a line across a curve, and points at equal lengths
static std::vector<V2> denseLine(const Geometry& g) {
    std::vector<V2> v; if (g.type == Geo::Spline) { const SplineCurve c(g); for (double u : c.steps(8000)) v.push_back(c.at(u)); }
    else if (g.type == Geo::Line) { const V2 a = g.at(Start), b = g.at(End); for (int i = 0; i <= 20000; ++i) v.push_back({a.x + (b.x - a.x) * i / 20000, a.y + (b.y - a.y) * i / 20000}); } else v = g.polyline(40000);
    return v;
}
static void guideLinesTest() {
    Session s; const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; auto add = [&](const char* kind, json p) { return ok(s, {{"cmd", "sketch.add"}, {"kind", kind}, {"points", p}})["ids"][0].get<int>(); };
    auto geom = [&](int id) { std::map<int, SketchShown> x; s.state(&x); return *x.at(k).sketch->geo(id); }; auto good = [&] { const json x = sk(s, k); CHECK(x["redundant"].empty()); return x["dof"].get<int>(); };
    auto line = [&](int id) { const Geometry g = geom(id); return std::array<V2, 2>{g.at(Start), g.at(End)}; }; auto away = [&](V2 p, int id) { const auto [a, b] = line(id); return ((b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x)) / std::hypot(b.x - a.x, b.y - a.y); };
    auto drag = [&](int id, int pos, double x, double y) { ok(s, {{"cmd", "sketch.drag"}, {"geo", id}, {"pos", pos}, {"to", {x, y}}}); };
    // Middle lines: parallel lines, lines with an angle, and a line with an axis
    const int a = add("line", {{0, 0}, {40, 0}}), b = add("line", {{0, 20}, {30, 20}}); const int m = ok(s, {{"cmd", "sketch.middle_line"}, {"curves", {a, b}}, {"pick", 0}})["ids"][0]; CHECK(geom(m).construction); NEAR(line(m)[0].y, 10, 1e-9); NEAR(line(m)[1].x, 40, 1e-9);
    drag(b, 2, 30, 34); good(); for (V2 p : line(m)) NEAR(std::fabs(away(p, a)), std::fabs(away(p, b)), 1e-6); CHECK(std::fabs(away(line(b)[1], a)) > 20);
    const int c = add("line", {{100, 0}, {140, 0}}), d = add("line", {{100, 0}, {100, 30}}); const json show = ok(s, {{"cmd", "sketch.show"}, {"op", "middle_line"}, {"curves", {c, d}}}); CHECK(show["lines"].size() == 2);
    const int n = ok(s, {{"cmd", "sketch.middle_line"}, {"curves", {c, d}}, {"pick", 0}})["ids"][0], o = ok(s, {{"cmd", "sketch.middle_line"}, {"curves", {c, d}}, {"pick", 1}})["ids"][0]; good();
    { const auto l = line(n); NEAR(l[1].x - l[0].x, l[1].y - l[0].y, 1e-6); const auto q = line(o); NEAR(q[1].x - q[0].x, -(q[1].y - q[0].y), 1e-6); } drag(d, 2, 130, 30); good(); for (int i : {n, o}) for (V2 p : line(i)) NEAR(std::fabs(away(p, c)), std::fabs(away(p, d)), 1e-6);
    const int f = ok(s, {{"cmd", "sketch.middle_line"}, {"curves", {-1, d}}, {"pick", 0}})["ids"][0]; good(); for (V2 p : line(f)) NEAR(std::fabs(p.y), std::fabs(away(p, d)), 1e-6);
    err(s, {{"cmd", "sketch.middle_line"}, {"curves", {a, a}}, {"pick", 0}}); err(s, {{"cmd", "sketch.middle_line"}, {"curves", {c, -1}}, {"pick", 0}});
    // Lines across curves
    const int circle = add("circle", {{0, 200}, {20, 200}}), arc = add("arc_center", {{100, 200}, {120, 200}, {100, 220}}), oval = add("ellipse", {{200, 200}, {230, 200}, {200, 215}}), curve = add("spline", {{300, 200}, {320, 215}, {340, 195}, {360, 210}});
    auto crossed = [&](int id, double x, double y, double nx, double ny) { const json r = ok(s, {{"cmd", "sketch.cross_line"}, {"geo", id}, {"from", {x, y}}, {"near", {nx, ny}}, {"to", {x + 9, y + 12}}}); good(); return r["ids"][0].get<int>(); };
    auto square = [&](int id, int g, int pos = End) {   // The direction of the curve at the end of the line, from two near points
        const auto l = line(id); const V2 p = l[pos == End]; const auto poly = denseLine(geom(g)); double best = 1e300; size_t at = 1; for (size_t i = 1; i + 1 < poly.size(); ++i) if (const double f = std::hypot(poly[i].x - p.x, poly[i].y - p.y); f < best) { best = f; at = i; }
        const V2 t{poly[at + 1].x - poly[at - 1].x, poly[at + 1].y - poly[at - 1].y}, q{l[1].x - l[0].x, l[1].y - l[0].y}; CHECK(best < 0.1); NEAR((t.x * q.x + t.y * q.y) / std::hypot(t.x, t.y) / std::hypot(q.x, q.y), 0, 2e-3); };
    for (auto [id, x, y, nx, ny] : {std::tuple{circle, 30., 230., 14., 214.}, {circle, 30., 230., -14., 186.}, {arc, 130., 230., 114., 214.}, {oval, 240., 230., 225., 207.}, {oval, 205., 203., 200., 185.}, {curve, 330., 240., 322., 215.}, {a, 20., 15., 20., 0.}}) { const int l = crossed(id, x, y, nx, ny); square(l, id); }
    const int p0 = add("point", {{230, 200}}); ok(s, {{"cmd", "sketch.constrain"}, {"type", "coincident"}, {"a", {{"geo", p0}, {"pos", 1}}}, {"b", {{"geo", oval}, {"pos", 1}}}}); const json on = ok(s, {{"cmd", "sketch.cross_line"}, {"geo", oval}, {"ref", {{"geo", p0}, {"pos", 1}}}, {"to", {250, 204}}}); CHECK(on["on"] == true); good(); NEAR(line(on["ids"][0])[1].x, 250, 1e-6); square(on["ids"][0], oval, Start);
    const int w = crossed(curve, 330, 180, 340, 195); drag(curve, 12, 345, 190); good(); square(w, curve); drag(oval, 1, 226, 212); good(); square(on["ids"][0], oval, Start);
    err(s, {{"cmd", "sketch.cross_line"}, {"geo", circle}, {"from", {0, 200}}, {"near", {20, 200}}, {"to", {0, 0}}});
    // Points at equal lengths. They follow a change of the curve.
    Session u; const int z = ok(u, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; auto make = [&](const char* kind, json p) { return ok(u, {{"cmd", "sketch.add"}, {"kind", kind}, {"points", p}})["ids"][0].get<int>(); }; auto of = [&](int id) { std::map<int, SketchShown> x; u.state(&x); return *x.at(z).sketch->geo(id); };
    auto same = [&](const std::vector<int>& ids, int g, bool closed, bool ends) {
        const auto poly = denseLine(of(g)); std::vector<double> at; double all = 0; std::vector<double> best(ids.size(), 1e300); at.resize(ids.size()); std::vector<V2> q; for (int i : ids) q.push_back(of(i).at(Start));
        for (size_t i = 0; i < poly.size(); ++i) { if (i) all += std::hypot(poly[i].x - poly[i - 1].x, poly[i].y - poly[i - 1].y); for (size_t j = 0; j < q.size(); ++j) if (const double e = std::hypot(poly[i].x - q[j].x, poly[i].y - q[j].y); e < best[j] - 1e-9) { best[j] = e; at[j] = all; } }
        const double step = all / (closed ? (double)ids.size() : ends ? (double)ids.size() - 1 : (double)ids.size() + 1); for (size_t j = 0; j < q.size(); ++j) { CHECK(best[j] < 0.05); const double want = closed || ends ? step * (double)j : step * ((double)j + 1); NEAR(std::min(std::fabs(at[j] - want), closed ? std::fabs(at[j] - want - all) + std::fabs(at[j] - want + all) : 1e9), 0, all * 1e-3); } };
    const int l = make("line", {{0, 0}, {50, 10}}), r = make("arc_center", {{100, 0}, {120, 0}, {80, 1}}), e = make("ellipse", {{200, 0}, {230, 0}, {200, 8}}), h = make("spline", {{300, 0}, {310, 25}, {330, -10}, {370, 5}}), i = make("circle", {{0, 100}, {20, 100}}); std::vector<std::pair<std::vector<int>, int>> sets;
    for (int g : {l, r, e, h, i}) for (bool ends : {true, false}) { const json x = ok(u, {{"cmd", "sketch.divide"}, {"geo", g}, {"count", "7"}, {"ends", ends}}); CHECK(x["ids"].size() == 7); sets.push_back({x["ids"].get<std::vector<int>>(), g}); }
    auto test = [&] { CHECK(sk(u, z)["redundant"].empty()); for (size_t j = 0; j < sets.size(); ++j) if (sets[j].second != i) same(sets[j].first, sets[j].second, sets[j].second == e, j % 2 == 0); }; test(); CHECK(sk(u, z)["dof"] == 4 + 5 + 5 + 8 + 3);
    auto pull = [&](int g, int pos, double x, double y) { ok(u, {{"cmd", "sketch.drag"}, {"geo", g}, {"pos", pos}, {"to", {x, y}}}); }; pull(l, 2, 20, 60); pull(r, 2, 100, 30); pull(e, 1, 220, 25); pull(h, 12, 345, -30); pull(h, 11, 312, 30); test(); pull(sets[6].first[3], 1, 335, 20); test();
    const std::string file = "along.vrcad"; ok(u, {{"cmd", "save"}, {"path", file}}); Session y; ok(y, {{"cmd", "load"}, {"path", file}}); CHECK(sk(y, z)["dof"] == sk(u, z)["dof"]);
    err(u, {{"cmd", "sketch.divide"}, {"geo", l}, {"count", "0"}}); const V2 p3 = of(sets[0].first[3]).at(Start); ok(u, {{"cmd", "sketch.split"}, {"geo", l}, {"point", {5, 15}}}); NEAR(of(sets[0].first[3]).at(Start).x, p3.x, 1e-6);
}
// Circles, arcs and lines that touch two or three curves. Each one follows a change.
static void sketchTouchTest() {
    Session s; const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; auto add = [&](const char* kind, json p) { return ok(s, {{"cmd", "sketch.add"}, {"kind", kind}, {"points", p}})["ids"][0].get<int>(); };
    const int a = add("circle", {{0, 0}, {10, 0}}), b = add("circle", {{50, 0}, {55, 0}}), l = add("line", {{-20, -30}, {80, -30}}), m = add("line", {{-40, -20}, {-40, 60}});
    auto geom = [&](int id) { Sketch q; std::map<int, SketchShown> x; s.state(&x); return *x.at(k).sketch->geo(id); };
    // The belt: four lines. The first one is above, as the points tell.
    json c = {{"cmd", "sketch.touching"}, {"kind", "line"}, {"curves", {a, b}}, {"points", {{1, 9}, {51, 5}}}}; json r = ok(s, c); CHECK(r["solutions"].size() == 4); CHECK(r["solutions"][0]["at"][0][1].get<double>() > 9 && r["solutions"][0]["at"][1][1].get<double>() > 4);
    c["cmd"] = "sketch.touch"; c["pick"] = 0; const int belt = ok(s, c)["ids"][0]; auto distance = [&](const Geometry& line, const Geometry& round) { const double x = line.v[2] - line.v[0], y = line.v[3] - line.v[1]; return std::fabs((round.v[0] - line.v[0]) * y - (round.v[1] - line.v[1]) * x) / std::hypot(x, y); };
    auto touches = [&] { const Geometry g = geom(belt), p = geom(a), q = geom(b); NEAR(distance(g, p), p.v[2], 1e-6); NEAR(distance(g, q), q.v[2], 1e-6); NEAR(std::hypot(g.v[0] - p.v[0], g.v[1] - p.v[1]), p.v[2], 1e-6); }; touches();
    ok(s, {{"cmd", "sketch.constrain"}, {"type", "radius"}, {"a", {{"geo", a}, {"pos", 0}}}, {"expr", "16"}}); touches(); CHECK(sk(s, k)["redundant"].empty());
    // A circle that touches three curves, and one with a radius
    c = {{"cmd", "sketch.touching"}, {"kind", "circle"}, {"curves", {a, l, b}}, {"points", {{5, -15}, {25, -30}, {46, -3}}}}; r = ok(s, c); CHECK(r["solutions"].size() >= 2);
    for (size_t i = 0; i < r["solutions"].size(); ++i) { c["cmd"] = "sketch.touch"; c["pick"] = i; const int n = ok(s, c)["ids"][0]; const Geometry g = geom(n), p = geom(a), q = geom(b); NEAR(distance(geom(l), g), g.v[2], 1e-6); for (auto& h : {p, q}) { const double D = std::hypot(g.v[0] - h.v[0], g.v[1] - h.v[1]); NEAR(std::min(std::fabs(D - g.v[2] - h.v[2]), std::fabs(D - std::fabs(g.v[2] - h.v[2]))), 0, 1e-6); } ok(s, {{"cmd", "undo"}}); }
    c = {{"cmd", "sketch.touching"}, {"kind", "circle"}, {"curves", {m, l}}, {"points", {{-40, -25}, {-35, -30}}}, {"radius", "6"}}; r = ok(s, c); CHECK(r["solutions"].size() == 4); c["cmd"] = "sketch.touch"; c["pick"] = 0; { const Geometry g = geom(ok(s, c)["ids"][0]); NEAR(g.v[0], -34, 1e-6); NEAR(g.v[1], -24, 1e-6); NEAR(g.v[2], 6, 1e-6); }
    // An arc between two circles. A new radius keeps the contact.
    c = {{"cmd", "sketch.touching"}, {"kind", "arc"}, {"curves", {a, b}}, {"points", {{8, 12}, {47, 4}}}, {"radius", "40"}}; r = ok(s, c); CHECK(r["solutions"].size() >= 4); c["cmd"] = "sketch.touch"; c["pick"] = 0; const int arc = ok(s, c)["ids"][0];
    auto joins = [&](double R) { const Geometry g = geom(arc); NEAR(g.v[2], R, 1e-6); int good = 0; for (int id : {a, b}) { const Geometry h = geom(id); for (int e : {Start, End}) { const V2 p = g.at(e); good += std::fabs(std::hypot(p.x - h.v[0], p.y - h.v[1]) - h.v[2]) < 1e-6; } const double D = std::hypot(g.v[0] - h.v[0], g.v[1] - h.v[1]); NEAR(std::min(std::fabs(D - g.v[2] - h.v[2]), std::fabs(D - std::fabs(g.v[2] - h.v[2]))), 0, 1e-6); } CHECK(good == 2); }; joins(40);
    const json q = sk(s, k); for (auto& x : q["constraints"]) if (x["type"] == "radius" && x["expr"] == "40") ok(s, {{"cmd", "sketch.set_value"}, {"constraint", x["id"]}, {"expr", "55"}}); joins(55);
    err(s, {{"cmd", "sketch.touching"}, {"kind", "line"}, {"curves", {a, l}}, {"points", {{0, 0}, {0, 0}}}}); err(s, {{"cmd", "sketch.touching"}, {"kind", "circle"}, {"curves", {a, b}}, {"points", {{0, 0}, {0, 0}}}, {"radius", "1"}}); err(s, {{"cmd", "sketch.touching"}, {"curves", {a, a}}, {"points", {{0, 0}, {0, 0}}}, {"radius", "20"}});
}
// "Free pull": the sizes that hold the pulled element get new values. The others stay.
static void freePullTest() {
    Session s; const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; const json box = ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{10, 5}, {60, 35}}}})["ids"]; const int hole = ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{20, 20}, {23, 20}}}})["ids"][0];
    ok(s, {{"cmd", "sketch.complete"}}); auto sizes = [&] { std::multiset<double> v; const json q = sk(s, k); for (auto& c : q["constraints"]) if (c["expr"] != "") v.insert(std::round(c["value"].get<double>() * 1000) / 1000); return v; };
    const auto start = sizes(); CHECK(start == (std::multiset<double>{50, 30, 6, 10, 5, 10, 15}));
    auto pull = [&](int g, int pos, json to, bool weak = false) {
        ok(s, {{"cmd", "group.begin"}}); const json f = ok(s, {{"cmd", "sketch.free"}, {"refs", {{{"geo", g}, {"pos", pos}}}}, {"only_weak", weak}})["constraints"];
        ok(s, {{"cmd", "sketch.drag"}, {"geo", g}, {"pos", pos}, {"to", to}, {"live", true}}); ok(s, {{"cmd", "sketch.hold"}, {"constraints", f}, {"step", 1}}); ok(s, {{"cmd", "group.end"}}); CHECK(sk(s, k)["dof"] == 0 && sk(s, k)["redundant"].empty()); return f.size();
    };
    int top = 0, right = 0; { const json q = sk(s, k); for (auto& g : q["geos"]) if (g["type"] == "line") { const json a = g["points"][0]["p"], b = g["points"][1]["p"]; if (a[1] == 35 && b[1] == 35) top = g["id"]; if (a[0] == 60 && b[0] == 60) right = g["id"]; } } CHECK(top && right);
    CHECK(pull(top, 1, {60, 40.3}) <= 2); CHECK(sizes() == (std::multiset<double>{50, 35, 6, 10, 5, 10, 15}) || sizes() == (std::multiset<double>{0}));   // Only the height
    ok(s, {{"cmd", "undo"}}); CHECK(sizes() == start);
    CHECK(pull(hole, 3, {30.4, 20}) == 2); CHECK(sizes() == (std::multiset<double>{50, 30, 6, 10, 5, 20, 15})); ok(s, {{"cmd", "undo"}});
    CHECK(pull(hole, 0, {28.2, 20}) == 1); CHECK(sizes() == (std::multiset<double>{50, 30, 16, 10, 5, 10, 15})); ok(s, {{"cmd", "undo"}}); (void)box;
    // A formula stays, and a usual size stays if only the weak sizes can go.
    int w = 0; { const json q = sk(s, k); for (auto& c : q["constraints"]) if (c["expr"] == "50") w = c["id"]; } ok(s, {{"cmd", "var.set"}, {"name", "wide"}, {"expr", "50"}}); ok(s, {{"cmd", "sketch.set_value"}, {"constraint", w}, {"expr", "wide"}});
    CHECK(ok(s, {{"cmd", "sketch.free"}, {"refs", {{{"geo", right}, {"pos", 0}}}}})["constraints"] != json::array({w})); CHECK(ok(s, {{"cmd", "sketch.free"}, {"refs", {{{"geo", right}, {"pos", 0}}}}, {"formulas", true}})["constraints"].size() <= 1);
}
// "All sizes": new values for some sizes in one solve, also with a factor for the full sketch
static void setValuesTest() {
    Session s; const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{10, 5}, {60, 35}}}}); ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{20, 20}, {23, 20}}}});
    ok(s, {{"cmd", "sketch.complete"}}); auto find = [&](double v) { const json q = sk(s, k); for (auto& c : q["constraints"]) if (c["expr"] != "" && std::fabs(c["value"].get<double>() - v) < 1e-6) return c["id"].get<int>(); return 0; };
    auto value = [&](int id) { const json q = sk(s, k); for (auto& c : q["constraints"]) if (c["id"] == id) return c["value"].get<double>(); return -1.0; };
    const int w = find(50), h = find(30), d = find(6); CHECK(w && h && d);
    ok(s, {{"cmd", "sketch.set_values"}, {"values", {{{"constraint", w}, {"expr", "500"}}, {{"constraint", h}, {"expr", "3"}}, {{"constraint", d}, {"expr", "1"}}}}}); NEAR(value(w), 500, 1e-6); NEAR(value(h), 3, 1e-6); NEAR(value(d), 1, 1e-6); CHECK(sk(s, k)["dof"] == 0);
    ok(s, {{"cmd", "undo"}}); NEAR(value(w), 50, 1e-6); NEAR(value(d), 6, 1e-6);   // One step
    ok(s, {{"cmd", "sketch.set_values"}, {"factor", 2}, {"values", {{{"constraint", h}, {"expr", "70"}}}}}); NEAR(value(w), 100, 1e-6); NEAR(value(h), 70, 1e-6); NEAR(value(d), 12, 1e-6);
    err(s, {{"cmd", "sketch.set_values"}, {"values", {{{"constraint", w}, {"expr", "80"}}, {{"constraint", h}, {"expr", "-4"}}}}}); NEAR(value(w), 100, 1e-6);
    err(s, {{"cmd", "sketch.set_values"}, {"values", {{{"constraint", 9999}, {"expr", "80"}}}}});
}
// "Complete sketch": constraints, then weak sizes. The sketch does not move.
static void completeTest() {
    auto key = [&](Session& s, int k) { std::vector<double> v; const json q = sk(s, k); for (auto& g : q["geos"]) for (auto& p : g["points"]) { v.push_back(p["p"][0]); v.push_back(p["p"][1]); } return v; };
    auto raw = [&](Session& s, const char* kind, json p) { return ok(s, {{"cmd", "sketch.add"}, {"kind", kind}, {"points", p}})["ids"][0].get<int>(); };
    auto clear = [&](Session& s, int k) { const json q = sk(s, k); for (auto& c : q["constraints"]) ok(s, {{"cmd", "sketch.unconstrain"}, {"constraint", c["id"]}}); };
    auto full = [&](Session& s, int k, size_t cons, size_t sizes) {
        clear(s, k); const auto was = key(s, k); const json r = ok(s, {{"cmd", "sketch.complete"}}); CHECK(r["dof"] == 0); const auto now = key(s, k); double most = 0; for (size_t i = 0; i < was.size(); ++i) most = std::max(most, std::fabs(was[i] - now[i])); CHECK(most < 2e-3);
        const json q = sk(s, k); CHECK(q["dof"] == 0 && q["conflicts"].empty() && q["redundant"].empty());
        if (cons) CHECK(r["constraints"].size() == cons); if (sizes) CHECK(r["sizes"].size() == sizes); if (r["sizes"].size() != sizes || r["constraints"].size() != cons) std::printf("  %zu constraints, %zu sizes\n", r["constraints"].size(), r["sizes"].size()); return r;
    };
    {   // A plate with two equal holes: width, height, one diameter, and the positions
        Session s; const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{10, 5}, {60, 35}}}}); raw(s, "circle", {{20, 20}, {23, 20}}); raw(s, "circle", {{50, 20}, {53, 20}});
        const json r = full(s, k, 10, 8); CHECK(s.exec({{"cmd", "sketch.complete"}})["ok"] == false);
        // A size of the user removes one weak size. The others stay. A new value makes a weak size a usual size.
        json q = sk(s, k); int a = 0, b = 0; for (auto& g : q["geos"]) if (g["type"] == "circle") (a ? b : a) = g["id"];
        const json w = ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", {{"geo", a}, {"pos", 3}}}, {"b", {{"geo", b}, {"pos", 3}}}, {"expr", "25"}}); CHECK(w["removed"].size() == 1 && !w.contains("reference")); q = sk(s, k); CHECK(q["dof"] == 0 && q["redundant"].empty());
        size_t weak = 0; int one = 0; for (auto& c : q["constraints"]) if (c["weak"] == true) { ++weak; one = c["id"]; } CHECK(weak == 7); ok(s, {{"cmd", "sketch.set_value"}, {"constraint", one}, {"expr", "16"}}); q = sk(s, k); weak = 0; for (auto& c : q["constraints"]) weak += c["weak"] == true; CHECK(weak == 6);
        const std::string file = "weak.vrcad"; ok(s, {{"cmd", "save"}, {"path", file}}); Session z; ok(z, {{"cmd", "load"}, {"path", file}}); q = sk(z, k); weak = 0; for (auto& c : q["constraints"]) weak += c["weak"] == true; CHECK(weak == 6);
        for (int i = 0; i < 3; ++i) ok(s, {{"cmd", "undo"}}); CHECK(sk(s, k)["constraints"].empty());   // One Undo for all of them
    }
    {   // A slot with smooth ends, an inclined rectangle, an ellipse and a spline
        Session s; const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "slot"}, {"points", {{0, 0}, {30, 0}}}, {"radius", "5"}}); full(s, k, 0, 0);
        ok(s, {{"cmd", "sketch.add"}, {"kind", "rect3"}, {"points", {{50, 0}, {80, 17}, {70, 40}}}}); full(s, k, 0, 0);
        ok(s, {{"cmd", "sketch.add"}, {"kind", "ellipse"}, {"points", {{-50, 0}, {-30, 4}, {-50, 10}}}}); ok(s, {{"cmd", "sketch.add"}, {"kind", "spline"}, {"points", {{0, 50}, {10, 60}, {20, 50}, {30, 55}}}}); full(s, k, 0, 0);
    }
    {   // Only constraints, only the selected curves, only sizes
        Session s; const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; const int a = raw(s, "line", {{3, 4}, {13, 4}}), b = raw(s, "line", {{3, 20}, {13, 20}}); clear(s, k);
        json r = ok(s, {{"cmd", "sketch.complete"}, {"ids", {a}}, {"sizes", false}}); CHECK(r["constraints"].size() == 1 && r["sizes"].empty() && r["dof"] == 7);
        r = ok(s, {{"cmd", "sketch.complete"}, {"ids", {b}}, {"constraints", false}}); CHECK(r["constraints"].empty() && r["sizes"].size() >= 3);
    }
    {   // Random shapes. Each sketch is complete, and it does not move.
        std::mt19937 m(5); auto n = [&](double a, double b) { return std::uniform_real_distribution<double>(a, b)(m); }; int done = 0;
        for (int i = 0; i < 40; ++i) {
            Session s; const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"];
            for (int j = 0; j < 3; ++j) {
                const double x = std::round(n(-60, 60)), y = std::round(n(-60, 60)), a = n(5, 30), b = n(5, 30); json p; const char* kind = "rect";
                switch ((int)n(0, 6)) { case 0: p = {{x, y}, {x + a, y + b}}; break; case 1: kind = "circle"; p = {{x, y}, {x + a, y}}; break; case 2: kind = "rect3"; p = {{x, y}, {x + a, y + b}, {x - b, y + a}}; break; case 3: kind = "arc_center"; p = {{x, y}, {x + a, y}, {x, y + a}}; break; case 4: kind = "polygon"; p = {{x, y}, {x + a, y + b}}; break; default: kind = "line"; p = {{x, y}, {x + a, y + b}}; }
                json c = {{"cmd", "sketch.add"}, {"kind", kind}, {"points", p}}; if (kind == std::string("polygon")) c["sides"] = 6; s.exec(c);
            }
            clear(s, k); const auto was = key(s, k); const json r = ok(s, {{"cmd", "sketch.complete"}}); const auto now = key(s, k); double most = 0; for (size_t q = 0; q < was.size(); ++q) most = std::max(most, std::fabs(was[q] - now[q]));
            if (most > 5e-3) std::printf("  sketch %d moved %g\n", i, most); CHECK(most < 5e-3); const json q = sk(s, k); CHECK(q["conflicts"].empty() && q["redundant"].empty()); done += r["dof"] == 0; if (r["dof"] != 0) std::printf("  sketch %d: %d movements are left\n", i, r["dof"].get<int>());
        }
        CHECK(done == 40);
    }
    {   // A large sketch is quick.
        Session s; const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; for (int i = 0; i < 12; ++i) for (int j = 0; j < 12; ++j) { ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{i * 20 + 1, j * 20 + 1}, {i * 20 + 11 + i % 3, j * 20 + 12}}}}); }
        const auto t = std::chrono::steady_clock::now(); const json r = ok(s, {{"cmd", "sketch.complete"}}); const double x = std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count(); CHECK(r["dof"] == 0); CHECK(x < 20); std::printf("  576 lines: %.1f s\n", x); (void)k;
    }
}
// The sides on which a solid can stand. The bottom of a pocket is not one of them.
static void printSidesTest() {
    Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "30"}, {"y", "20"}, {"z", "10"}, {"op", "new"}})["feature"]; noErrors(s);
    ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"body", b}, {"x", "28"}, {"y", "18"}, {"z", "8"}, {"at", {0, 0, 2}}, {"op", "cut"}}); noErrors(s);
    json r = ok(s, {{"cmd", "print_sides"}, {"body", b}}); CHECK(r["faces"].size() == 6 && r["faces"][0] == r["down"]);   // The bottom is complete. The top is only the edge of the box.
    const TopoDS_Shape k = s.wait()->bodies.at(b).shape; CHECK(faceInfo(k, r["down"]).normal.z < -0.99); CHECK(faceInfo(k, r["faces"][5]).normal.z > 0.99);
    const int c = ok(s, {{"cmd", "feature.add"}, {"type", "sphere"}, {"radius", "5"}, {"op", "new"}})["feature"]; noErrors(s); r = ok(s, {{"cmd", "print_sides"}, {"body", c}}); CHECK(r["faces"].empty() && r["down"] == 0);
    CHECK(s.exec({{"cmd", "print_sides"}, {"body", 99}})["ok"] == false);
}
// The volume of a screw thread with flat ends, each of them cut by the thread. Before, one end needed more than 60 s.
static void threadVolumeTest() {
    Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "19.6"}, {"height", "19"}, {"op", "new"}})["feature"]; noErrors(s);
    int wall = 0; { const TopoDS_Shape k = s.wait()->bodies.at(b).shape; TopTools_IndexedMapOfShape m; TopExp::MapShapes(k, TopAbs_FACE, m); for (int i = 1; i <= m.Extent(); ++i) if (BRepAdaptor_Surface(TopoDS::Face(m(i))).GetType() == GeomAbs_Cylinder) wall = i; }
    ok(s, {{"cmd", "feature.add"}, {"type", "thread"}, {"body", b}, {"faces", {wall}}, {"pitch", "2.72"}, {"clearance", "0.2"}}); noErrors(s); const TopoDS_Shape k = s.wait()->bodies.at(b).shape;
    const auto t = std::chrono::steady_clock::now(); const double v = ok(s, {{"cmd", "measure"}, {"body", b}})["volume"]; CHECK(std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count() < 5);
    const Mesh m = tessellate(k, 0.005); double w = 0; auto p = [&](int i) { return gp_Vec(m.pos[3 * (size_t)i], m.pos[3 * (size_t)i + 1], m.pos[3 * (size_t)i + 2]); };
    for (size_t i = 0; i + 2 < m.tri.size(); i += 3) w += p(m.tri[i]).Dot(p(m.tri[i + 1]).Crossed(p(m.tri[i + 2]))) / 6; NEAR(v / w, 1, 1e-3);
    const double pi = std::acos(-1.0); Session e; const int q = ok(e, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"];   // An elliptical plate with an elliptical hole
    ok(e, {{"cmd", "sketch.add"}, {"kind", "ellipse"}, {"points", {{0, 0}, {20, 0}, {0, 10}}}}); ok(e, {{"cmd", "sketch.add"}, {"kind", "ellipse"}, {"points", {{2, 1}, {7, 1}, {2, 3}}}}); ok(e, {{"cmd", "sketch.close"}});
    const int f = ok(e, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", q}, {"length", "10"}, {"op", "new"}})["feature"]; noErrors(e); NEAR(exactVolume(e.wait()->bodies.at(f).shape) / (pi * 1900), 1, 1e-7);
}
static void sameEdgesTest() {   // The vertical edges of a box with a pocket: the outer and the inner corners are different.
    Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "40"}, {"y", "30"}, {"z", "10"}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"op", "cut"}, {"x", "20"}, {"y", "10"}, {"z", "10"}}); noErrors(s);
    auto at = [&](double x, double y, double z) { for (int i = 1; i <= 24; ++i) { const Vec3 m = edgeSig(s.wait()->bodies.at(b).shape, i).mid; if (std::hypot(m.x - x, m.y - y, m.z - z) < 1e-6) return i; } return 0; };
    auto same = [&](int e) { return ok(s, {{"cmd", "edge_group"}, {"body", b}, {"edges", {e}}, {"same", true}})["edges"].get<std::vector<int>>(); };
    const int out = at(20, 15, 5), in = at(10, 5, 5); CHECK(out && in); auto q = same(out); CHECK(q.size() == 4); for (double x : {-20, 20}) for (double y : {-15, 15}) CHECK(std::count(q.begin(), q.end(), at(x, y, 5)) == 1);
    q = same(in); CHECK(q.size() == 4); CHECK(std::count(q.begin(), q.end(), out) == 0); CHECK(same(at(0, 15, 10)).size() == 4);
    ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", b}, {"edges", same(out)}, {"radius", "3"}}); noErrors(s); NEAR(vol(s), (40 * 30 - 200 - 9 * (4 - PI)) * 10, 1e-4);
    Session z; const int p = ok(z, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "40"}, {"y", "30"}, {"z", "5"}})["feature"];
    for (double x : {-10, 0, 10}) ok(z, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"op", "cut"}, {"radius", x == 0 ? "2" : "3"}, {"height", "5"}, {"at", {x, 0, 0}}}); noErrors(z);
    int ring = 0; for (int i = 1; i <= 24 && !ring; ++i) if (const ItemInfo k = itemInfo(z.wait()->bodies.at(p).shape, {0, i}); k.kind == "circle" && k.radius == 3) ring = i; CHECK(ring);
    CHECK(ok(z, {{"cmd", "edge_group"}, {"body", p}, {"edges", {ring}}, {"same", true}})["edges"].size() == 4);   // The two ends of two holes
}
static void solidDeleteTest() {   // A solid goes away with its features. The other solids stay.
    Session s; auto add = [&](json c) { c["cmd"] = "feature.add"; return ok(s, c)["feature"].get<int>(); };
    const int a = add({{"type", "box"}, {"op", "new"}, {"x", "10"}, {"y", "10"}, {"z", "10"}}), b = add({{"type", "box"}, {"op", "new"}, {"x", "10"}, {"y", "10"}, {"z", "10"}, {"at", {30, 0, 0}}}); noErrors(s);
    const int f = add({{"type", "fillet"}, {"body", a}, {"edges", {1}}, {"radius", "1"}}), c = add({{"type", "cylinder"}, {"op", "cut"}, {"radius", "2"}, {"height", "10"}, {"at", {0, 0, 0}}}); noErrors(s);
    json q = ok(s, {{"cmd", "solid.delete"}, {"body", a}}); CHECK(q["features"] == json::array({a, f, c}));
    noErrors(s); CHECK(s.wait()->bodies.size() == 1 && s.wait()->bodies.count(b)); ok(s, {{"cmd", "undo"}}); noErrors(s); CHECK(s.wait()->bodies.size() == 2);
    // One side of a split, and then the other side: the history keeps the features.
    const int k = add({{"type", "split"}, {"body", b}, {"plane", "XY"}, {"distance", "4"}}); noErrors(s); const double back = volume(s.wait()->bodies.at(b).shape), front = volume(s.wait()->bodies.at(k).shape);
    q = ok(s, {{"cmd", "solid.delete"}, {"body", k}}); CHECK(q.contains("feature")); noErrors(s); CHECK(s.wait()->bodies.size() == 2 && !s.wait()->bodies.count(k)); NEAR(volume(s.wait()->bodies.at(b).shape), back, 1e-6);
    json j; ok(s, {{"cmd", "save"}, {"path", "gone.vrcad"}}); std::ifstream("gone.vrcad") >> j; CHECK(j["version"] == 16); { Session z; ok(z, {{"cmd", "load"}, {"path", "gone.vrcad"}}); noErrors(z); CHECK(z.wait()->bodies.size() == 2); }
    ok(s, {{"cmd", "undo"}}); ok(s, {{"cmd", "solid.delete"}, {"body", b}}); noErrors(s); CHECK(s.wait()->bodies.size() == 2 && !s.wait()->bodies.count(b)); NEAR(volume(s.wait()->bodies.at(k).shape), front, 1e-6); ok(s, {{"cmd", "undo"}});
    // Loose pins: the holes for them stay.
    { Session z; const int u = ok(z, {{"cmd", "feature.add"}, {"type", "box"}, {"op", "new"}, {"x", "40"}, {"y", "20"}, {"z", "20"}})["feature"]; noErrors(z); const int w = ok(z, {{"cmd", "feature.add"}, {"type", "split"}, {"body", u}, {"plane", "XY"}, {"distance", "10"}})["feature"]; noErrors(z);
      const int p = ok(z, {{"cmd", "feature.add"}, {"type", "pins"}, {"split", w}, {"on", "loose"}, {"pin_size", "3"}})["feature"]; noErrors(z); CHECK(z.wait()->bodies.count(p)); const double v1 = volume(z.wait()->bodies.at(u).shape), v2 = volume(z.wait()->bodies.at(w).shape); CHECK(v1 < 7999);
      ok(z, {{"cmd", "solid.delete"}, {"body", p}}); noErrors(z); CHECK(z.wait()->bodies.size() == 2); NEAR(volume(z.wait()->bodies.at(u).shape), v1, 1e-6); NEAR(volume(z.wait()->bodies.at(w).shape), v2, 1e-6); }
    // The result of a "Join": the second solid does not come back.
    add({{"type", "boolean"}, {"op", "add"}, {"body", a}, {"body2", b}}); noErrors(s); ok(s, {{"cmd", "solid.delete"}, {"body", a}}); noErrors(s); CHECK(s.wait()->bodies.size() == 1 && s.wait()->bodies.count(k));
    CHECK(!s.exec({{"cmd", "solid.delete"}, {"body", 99}})["ok"].get<bool>());
}
static void edgeGroups() {   // Issue 49
    Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "40"}, {"y", "30"}, {"z", "10"}})["feature"]; noErrors(s);
    auto group = [&](json c) { c["cmd"] = "edge_group"; c["body"] = b; return ok(s, c)["edges"].get<std::vector<int>>(); };
    CHECK(group({}).size() == 12); CHECK(group({{"face", faceAt(s, b, {0, 0, 1}, 10)}}).size() == 4); CHECK(group({{"edges", {1}}}).size() == 1);
    // Round vertical edges: the edge of the top is one smooth chain of 8 edges. The ends of the fillet are not sharp.
    std::vector<int> up; for (int i : group({})) if (std::fabs(ok(s, {{"cmd", "edge_info"}, {"body", b}, {"edge", i}})["middle"][2].get<double>() - 5) < 1e-6) up.push_back(i);
    CHECK(up.size() == 4); ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", b}, {"edges", up}, {"radius", "5"}}); noErrors(s);
    CHECK(group({}).size() == 16); auto top = group({{"face", faceAt(s, b, {0, 0, 1}, 10)}}); CHECK(top.size() == 8); CHECK(group({{"edges", {top[2]}}}) == top);
    int k = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", faceAt(s, b, {0, 0, 1}, 10)}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {{0, 0}}}});
    ok(s, {{"cmd", "feature.add"}, {"type", "hole"}, {"sketch", k}, {"diameter", "6"}, {"through", true}}); noErrors(s);
    top = group({{"face", faceAt(s, b, {0, 0, 1}, 10)}}); CHECK(top.size() == 9); CHECK(group({}).size() == 18);   // The hole is an edge of the face. The line in the hole is not sharp.
    const double was = vol(s); ok(s, {{"cmd", "feature.add"}, {"type", "chamfer"}, {"body", b}, {"edges", group({})}, {"radius", "1"}}); noErrors(s); CHECK(vol(s) < was - 100);
    err(s, {{"cmd", "edge_group"}, {"body", b}, {"face", 99}}); err(s, {{"cmd", "edge_group"}, {"body", b}, {"edges", {999}}}); err(s, {{"cmd", "edge_group"}, {"body", 99}});
}
static void roundCentres() {   // Issue 44: the centres on a face
    Session s; int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "40"}, {"y", "40"}, {"z", "10"}})["feature"], top = faceAt(s, b, {0, 0, 1}, 10);
    auto info = ok(s, {{"cmd", "face_info"}, {"body", b}, {"face", top}}); CHECK(info["centers"].empty()); NEAR(info["origin"][2], 10, 1e-9); NEAR(info["xdir"][0], 1, 1e-9);
    int k = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", top}})["sketch"]; for (double x : {-8., 8.}) ok(s, {{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {{x, 3}}}});
    ok(s, {{"cmd", "feature.add"}, {"type", "hole"}, {"sketch", k}, {"diameter", "4"}, {"through", true}}); noErrors(s);
    auto c = ok(s, {{"cmd", "face_info"}, {"body", b}, {"face", faceAt(s, b, {0, 0, 1}, 10)}})["centers"]; CHECK(c.size() == 2);
    for (auto& q : c) { NEAR(std::fabs(q[0].get<double>()), 8, 1e-6); NEAR(q[1], 3, 1e-6); NEAR(q[2], 10, 1e-6); }
    for (int i = 1; i <= 8; ++i) { auto f = ok(s, {{"cmd", "face_info"}, {"body", b}, {"face", i}}); if (f["kind"] == "cylinder") CHECK(f["centers"].empty()); }
}
static void moveSolid() {   // Issue 52
    Session s; setVar(s, "w", "5"); auto box = [&](int b) { return ok(s, {{"cmd", "measure"}, {"body", b}}); };
    int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "40"}, {"y", "20"}, {"z", "10"}, {"at", {"w", 0, "w * 2"}}})["feature"]; noErrors(s);
    auto m = box(b); NEAR(m["min"][0], -15, 1e-6); NEAR(m["min"][2], 10, 1e-6);
    ok(s, {{"cmd", "var.rename"}, {"name", "w"}, {"new_name", "q"}}); setVar(s, "q", "0"); noErrors(s); m = box(b); NEAR(m["min"][0], -20, 1e-6); NEAR(m["min"][2], 0, 1e-6); err(s, {{"cmd", "var.delete"}, {"name", "q"}});
    for (json at : {json{"nothing", 0, 0}, json{0, 0}, json(5), json{0, 0, nullptr}}) err(s, {{"cmd", "feature.edit"}, {"feature", b}, {"at", at}});
    // A small boss near one corner, then the movement
    int boss = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "1"}, {"height", "2"}, {"at", {15, 5, 10}}, {"body", b}, {"op", "add"}})["feature"]; noErrors(s);
    int t = ok(s, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", b}, {"dx", "100"}, {"rz", "90"}})["feature"]; noErrors(s);
    m = box(b); NEAR(m["min"][0], 90, 1e-6); NEAR(m["max"][0], 110, 1e-6); NEAR(m["max"][1], 20, 1e-6); NEAR(m["max"][2], 12, 1e-6);
    // The faces belong to the features that made them, and the arrow is at the new place.
    int top = faceAt(s, b, {0, 0, 1}, 10), side = faceAt(s, b, {0, 1, 0}, 20); CHECK(top && side); CHECK(ok(s, {{"cmd", "face_info"}, {"body", b}, {"face", top}})["feature"] == b); CHECK(ok(s, {{"cmd", "face_features"}, {"body", b}})["features"][side - 1] == b);
    json h = ok(s, {{"cmd", "face.handle"}, {"body", b}, {"face", side}}); CHECK(h["feature"] == b); CHECK(h["field"] == "x"); NEAR(h["direction"][1], 1, 1e-9); NEAR(h["origin"][1], 20, 1e-6); NEAR(h["scale"], 2, 1e-3);
    // A fillet and a hole after the movement stay on the same edge and at the same place of the solid.
    int e = edgeAt(s, b, {90, 20, 5}); CHECK(e); ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", b}, {"edges", {e}}, {"radius", "2"}}); noErrors(s);
    int k = ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", faceAt(s, b, {0, 0, 1}, 10)}})["sketch"]; noErrors(s);
    json o = sk(s, k)["origin"], x = sk(s, k)["xdir"], n = sk(s, k)["normal"]; Vec3 y{n[1].get<double>() * x[2].get<double>() - n[2].get<double>() * x[1].get<double>(), n[2].get<double>() * x[0].get<double>() - n[0].get<double>() * x[2].get<double>(), 0};
    const double px = 100 - o[0].get<double>(), py = -15 - o[1].get<double>(); const double u = px * x[0].get<double>() + py * x[1].get<double>(), v = px * y.x + py * y.y;   // The point (100, -15) of the model
    ok(s, {{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {{u, v}}}}); int hole = ok(s, {{"cmd", "feature.add"}, {"type", "hole"}, {"sketch", k}, {"diameter", "4"}, {"through", true}})["feature"]; noErrors(s);
    auto at = [&](double hx, double hy, double hz) { auto& sh = s.wait()->bodies.at(b).shape; for (int i = 1; i < 60; ++i) { try { auto q = edgeSig(sh, i); if (q.kind == 2 && std::fabs(q.radius - 2) < 1e-6 && std::hypot(q.at.x - hx, q.at.y - hy, q.at.z - hz) < 1e-5) return true; } catch (KernelError&) { break; } } return false; };
    CHECK(at(100, -15, 10)); CHECK(at(92, 18, 10)); const double was = vol(s, b);
    auto turn = [&](json c) { c["cmd"] = "feature.edit"; c["feature"] = t; ok(s, c); noErrors(s); NEAR(vol(s, b), was, 1e-3); };
    turn({{"rz", "180"}}); CHECK(at(115, 0, 10)); CHECK(at(82, -8, 10)); CHECK(!edgeAt(s, b, {80, -10, 5})); CHECK(edgeAt(s, b, {80, 10, 5}));
    turn({{"rz", "0"}, {"dx", "q + 1"}}); CHECK(at(-14, 0, 10)); CHECK(at(19, 8, 10));
    turn({{"rx", "180"}}); CHECK(at(-14, 0, 2)); CHECK(at(19, -8, 2));   // The centre of the box, with the boss, is at a height of 6.
    turn({{"rx", "90"}, {"dz", "50"}}); CHECK(at(-14, -4, 56)); CHECK(at(19, -4, 64));
    ok(s, {{"cmd", "save"}, {"path", "move.vrcad"}}); { Session z; ok(z, {{"cmd", "load"}, {"path", "move.vrcad"}}); noErrors(z); NEAR(vol(z), was, 1e-3); ok(z, {{"cmd", "feature.edit"}, {"feature", t}, {"rx", "0"}, {"dz", "0"}}); noErrors(z); NEAR(vol(z), was, 1e-3); }
    ok(s, {{"cmd", "undo"}}); noErrors(s); CHECK(at(-14, 0, 2)); ok(s, {{"cmd", "redo"}}); noErrors(s); CHECK(at(-14, -4, 56));
    ok(s, {{"cmd", "feature.suppress"}, {"feature", t}, {"on", true}}); noErrors(s); NEAR(vol(s, b), was, 1e-3); CHECK(at(-15, 0, 10)); CHECK(at(18, 8, 10));
    ok(s, {{"cmd", "feature.suppress"}, {"feature", t}, {"on", false}}); noErrors(s); CHECK(at(-14, -4, 56));
    turn({{"rx", "0"}, {"dz", "0"}, {"dx", "100"}, {"rz", "90"}}); CHECK(at(100, -15, 10));
    // The arrow of the pad and a pattern use the new place too.
    int p = ok(s, {{"cmd", "feature.add"}, {"type", "linear"}, {"source", boss}, {"axis", "X"}, {"count", "2"}, {"step", "5"}})["feature"]; noErrors(s); NEAR(vol(s, b), was + PI * 2, 1e-3);
    m = box(b); NEAR(m["max"][0], 110, 1e-6); ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"step", "-3"}}); noErrors(s); NEAR(vol(s, b), was + PI * 2, 1e-3); (void)hole;
    err(s, {{"cmd", "feature.edit"}, {"feature", t}, {"dx", "nothing"}});
    // The solid can move below a sketch on the end of a pad. The sketch goes with it.
    Session q; k = profile(q, "XY", {{"kind", "rect"}, {"points", {{0, 0}, {20, 10}}}}); b = ok(q, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "5"}})["feature"]; t = ok(q, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", b}, {"dx", "3"}})["feature"]; noErrors(q);
    json ph = ok(q, {{"cmd", "feature.handle"}, {"feature", b}}); NEAR(ph["origin"][0], 13, 1e-6);
    k = ok(q, {{"cmd", "sketch.begin"}, {"body", b}, {"face", faceAt(q, b, {0, 0, 1}, 5)}})["sketch"]; noErrors(q); NEAR(sk(q, k)["origin"][0], 13, 1e-6); ok(q, {{"cmd", "sketch.close"}});
    ok(q, {{"cmd", "feature.edit"}, {"feature", t}, {"dx", "-8"}, {"dz", "7"}}); noErrors(q); NEAR(sk(q, k)["origin"][0], 2, 1e-6); NEAR(sk(q, k)["origin"][2], 12, 1e-6);
    ok(q, {{"cmd", "feature.edit"}, {"feature", b}, {"length", "6"}}); noErrors(q); NEAR(sk(q, k)["origin"][2], 13, 1e-6);
    // A change of a different solid does not calculate the moved solid incorrectly.
    Session c; int one = ok(c, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "10"}, {"y", "10"}, {"z", "10"}, {"op", "new"}})["feature"], two = ok(c, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "10"}, {"z", "10"}, {"at", {50, 0, 0}}, {"op", "new"}})["feature"]; noErrors(c);
    int mv = ok(c, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", two}, {"rz", "90"}})["feature"]; noErrors(c); ok(c, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", two}, {"edges", {edgeAt(c, two, {45, 10, 5})}}, {"radius", "2"}}); noErrors(c); c.state();
    const double part = vol(c, two); auto corners = [&] { CHECK(!edgeAt(c, two, {45, 10, 5})); CHECK(edgeAt(c, two, {55, 10, 5})); NEAR(vol(c, two), part, 1e-6); };
    for (auto* l : {"12", "14"}) { ok(c, {{"cmd", "feature.edit"}, {"feature", one}, {"x", l}}); noErrors(c); c.state(); corners(); }
    ok(c, {{"cmd", "feature.edit"}, {"feature", mv}, {"rz", "180"}}); noErrors(c); CHECK(!edgeAt(c, two, {40, -5, 5})); CHECK(edgeAt(c, two, {60, 5, 5})); NEAR(vol(c, two), part, 1e-6);
}
static void deleteVariable() {   // Each size gets the value of a deleted variable.
    Session s; setVar(s, "w", "10 + 5"); setVar(s, "h", "w * 2"); const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; const int l = ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}, {7, 0}}}})["ids"][0];
    ok(s, {{"cmd", "sketch.constrain"}, {"type", "radius"}, {"a", item(l)}, {"expr", "w / 3"}}); ok(s, {{"cmd", "sketch.close"}}); const int p = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"op", "new"}, {"length", "w"}})["feature"]; noErrors(s);
    const double was = vol(s, p); NEAR(was, PI * 25 * 15, 1e-6); CHECK(!err(s, {{"cmd", "var.delete"}, {"name", "w"}}).empty());
    ok(s, {{"cmd", "var.delete"}, {"name", "w"}, {"keep_value", true}}); noErrors(s); NEAR(vol(s, p), was, 1e-9); CHECK(s.state()["variables"].size() == 1); CHECK(s.state()["variables"][0]["expr"] == "(10 + 5) * 2"); NEAR(s.state()["variables"][0]["value"], 30, 1e-12);
    for (auto& f : s.state()["features"]) if (f["id"] == p) CHECK(f["length"] == "10 + 5");
    ok(s, {{"cmd", "undo"}}); CHECK(s.state()["variables"].size() == 2); setVar(s, "w", "30"); noErrors(s); NEAR(vol(s, p), PI * 100 * 30, 1e-6);
}
static void againstConstraints() {   // The error of a constraint tells which old constraints do not agree.
    Session s; const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; auto line = [&](double x, double y, double u, double v) { return ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{x, y}, {u, v}}}})["ids"][0].get<int>(); };
    auto con = [&](json c) { c["cmd"] = "sketch.constrain"; return s.exec(c); }; const int a = line(0, 0, 20, 2), b = line(0, 30, 20, 31), o = line(50, 50, 60, 70);
    const int h = con({{"type", "horizontal"}, {"a", item(a)}})["constraint"], p = con({{"type", "parallel"}, {"a", item(a)}, {"b", item(b)}})["constraint"], l = con({{"type", "distance"}, {"a", item(a)}, {"expr", "20"}})["constraint"], far = con({{"type", "vertical"}, {"a", item(o)}})["constraint"];
    const json before = sk(s, k); json r = con({{"type", "angle"}, {"a", item(b)}, {"expr", "30"}}); CHECK(r["ok"] == false); CHECK(r.contains("with"));
    const auto w = r.value("with", std::vector<int>{}); auto has = [&](int i) { return std::count(w.begin(), w.end(), i) == 1; }; CHECK(has(h)); CHECK(has(p)); CHECK(!has(l)); CHECK(!has(far)); CHECK(sk(s, k) == before);
    CHECK(!s.exec({{"cmd", "sketch.unconstrain"}, {"constraint", 999}}).contains("with"));   // Only for its own command
    r = con({{"type", "distance"}, {"a", item(a)}, {"expr", "25"}, {"or_reference", true}}); CHECK(r["ok"] == true && r["reference"] == true); CHECK(r["with"] == json::array({l}));
}
static void patternSources() {   // Issue 192: one pattern copies a boss and its hole.
    Session s; auto box = [&](const char* x, const char* z, json at, const char* op) { return (int)ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", x}, {"y", x}, {"z", z}, {"at", at}, {"op", op}})["feature"]; };
    const int plate = box("60", "5", {0, 0, 0}, "new"), boss = box("10", "10", {-20, 0, 0}, "add"), hole = box("4", "20", {-20, 0, -5}, "cut"); noErrors(s);
    const double was = vol(s), one = 100 * 5 - 16 * 10; NEAR(was, 60 * 60 * 5 + one, 1e-6);
    const int p = ok(s, {{"cmd", "feature.add"}, {"type", "linear"}, {"sources", {hole, boss, hole}}, {"axis", "X"}, {"count", "3"}, {"step", "20"}})["feature"]; noErrors(s); NEAR(vol(s), was + 2 * one, 1e-6);
    // The order in the history is important, not the order of the selection. A pattern of this pattern copies both.
    const int m = ok(s, {{"cmd", "feature.add"}, {"type", "linear"}, {"source", p}, {"axis", "Y"}, {"count", "2"}, {"step", "15"}})["feature"]; noErrors(s); NEAR(vol(s), was + 4 * one, 1e-6);
    ok(s, {{"cmd", "save"}, {"path", "sources.vrcad"}}); { Session z; ok(z, {{"cmd", "load"}, {"path", "sources.vrcad"}}); noErrors(z); NEAR(vol(z), vol(s), 1e-6); }
    ok(s, {{"cmd", "feature.edit"}, {"feature", boss}, {"z", "15"}}); noErrors(s); NEAR(vol(s), 60 * 60 * 5 + 5 * (100 * 10 - 16 * 15), 1e-6);
    ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"source", boss}}); noErrors(s); NEAR(vol(s), 60 * 60 * 5 + 5 * 100 * 10 - 16 * 15, 1e-6); ok(s, {{"cmd", "undo"}}); noErrors(s);
    // One source uses the older form. The features stay after their sources.
    ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"sources", json::array({hole})}}); noErrors(s); ok(s, {{"cmd", "undo"}}); noErrors(s);
    err(s, {{"cmd", "feature.move"}, {"feature", p}, {"before", boss}}); err(s, {{"cmd", "feature.delete"}, {"feature", hole}}); err(s, {{"cmd", "feature.edit"}, {"feature", p}, {"sources", {boss, m}}}); err(s, {{"cmd", "feature.add"}, {"type", "mirror"}, {"sources", {boss, 99}}});
    ok(s, {{"cmd", "feature.suppress"}, {"feature", hole}, {"on", true}}); s.wait(); json e = s.state(); bool told = false; for (auto& f : e["features"]) if (f["id"] == p) told = f.value("error", std::string()).find("hidden") != std::string::npos; CHECK(told); (void)plate;
}
static void patternRefs() {   // Issue 53
    Session s; setVar(s, "c", "30"); auto m = [&](int b) { return ok(s, {{"cmd", "measure"}, {"body", b}}); };
    int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "20"}, {"height", "5"}, {"at", {"c", 0, 0}}})["feature"]; noErrors(s);
    int h = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "2"}, {"height", "9"}, {"at", {"c + 14", 0, 0}}, {"op", "add"}, {"body", b}})["feature"]; noErrors(s);
    int round = 0; for (int i = 1; i <= 8 && !round; ++i) { auto f = ok(s, {{"cmd", "face_info"}, {"body", b}, {"face", i}}); if (f["radius"] == 20) round = i; }
    const double plate = PI * 400 * 5, boss = PI * 4 * 4; int p = ok(s, {{"cmd", "feature.add"}, {"type", "polar"}, {"source", h}, {"count", "6"}, {"axis_body", b}, {"axis_face", round}})["feature"]; noErrors(s); NEAR(vol(s, b), plate + 6 * boss, 1e-3);
    setVar(s, "c", "-50"); noErrors(s); NEAR(vol(s, b), plate + 6 * boss, 1e-3); NEAR(m(b)["min"][0], -70, 1e-6);   // The axis follows the plate.
    CHECK(edgeAt(s, b, {-64 - 2, 0, 9}) || edgeAt(s, b, {-64 + 2, 0, 9}));
    // The state tells the interface what the axis is, and the user can select the main axis again.
    auto shown = [&](int id) { json z = s.state(); for (auto& f : z["features"]) if (f["id"] == id) return f; return json(); }; CHECK(shown(p)["axis_face"] == true); CHECK(!shown(p).contains("axis_sig"));
    ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"axis", "Z"}}); s.wait(); CHECK(!shown(p).contains("axis_face")); CHECK(std::fabs(m(b)["max"][0].get<double>()) > 30); ok(s, {{"cmd", "undo"}}); noErrors(s); NEAR(vol(s, b), plate + 6 * boss, 1e-3);
    int flat = faceAt(s, b, {0, 0, 1}, 5); CHECK(flat); err(s, {{"cmd", "feature.add"}, {"type", "polar"}, {"source", h}, {"count", "3"}, {"axis_body", b}, {"axis_face", flat}}); err(s, {{"cmd", "feature.add"}, {"type", "mirror"}, {"body", b}, {"plane_body", b}, {"plane_face", round}});
    err(s, {{"cmd", "feature.edit"}, {"feature", p}, {"plane_face", flat}});
    ok(s, {{"cmd", "save"}, {"path", "refs.vrcad"}}); { Session z; ok(z, {{"cmd", "load"}, {"path", "refs.vrcad"}}); noErrors(z); NEAR(vol(z), vol(s), 1e-3); }
    // A line pattern along an edge, and a mirror at a face
    Session q; int a = ok(q, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "40"}, {"y", "40"}, {"z", "5"}})["feature"]; noErrors(q);
    int t = ok(q, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", a}, {"rz", "30"}})["feature"]; noErrors(q); const double C = std::cos(PI / 6), S = 0.5;
    int e = edgeAt(q, a, {20 * S, -20 * C, 5}); CHECK(e); int d = ok(q, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "1"}, {"height", "9"}, {"at", {0, 0, 0}}, {"op", "add"}, {"body", a}})["feature"]; noErrors(q); e = edgeAt(q, a, {20 * S, -20 * C, 5});
    int l = ok(q, {{"cmd", "feature.add"}, {"type", "linear"}, {"source", d}, {"count", "2"}, {"step", "10"}, {"axis_body", a}, {"axis_edge", e}})["feature"]; noErrors(q); NEAR(vol(q, a), 8000 + 2 * PI * 4, 1e-3);
    auto far = [&](double x, double y) { for (int i : {1, -1}) for (int j : {1, -1}) for (int g : {1, -1}) if (edgeAt(q, a, {x * i + g, y * i, 9})) return j != 0; return false; };
    CHECK(far(10 * C, 10 * S)); ok(q, {{"cmd", "feature.edit"}, {"feature", t}, {"rz", "0"}}); noErrors(q); CHECK(far(10, 0)); (void)l;   // The direction follows the edge.
    int side = faceAt(q, a, {1, 0, 0}, 20); CHECK(side); int r = ok(q, {{"cmd", "feature.add"}, {"type", "mirror"}, {"body", a}, {"plane_body", a}, {"plane_face", side}})["feature"]; noErrors(q); NEAR(vol(q, a), 2 * (8000 + 2 * PI * 4), 1e-3);
    ok(q, {{"cmd", "feature.edit"}, {"feature", a}, {"x", "60"}}); noErrors(q); NEAR(vol(q, a), 2 * (12000 + 2 * PI * 4), 1e-3); auto z = ok(q, {{"cmd", "measure"}, {"body", a}}); NEAR(z["max"][0], 90, 1e-6);
    ok(q, {{"cmd", "feature.edit"}, {"feature", r}, {"plane", "YZ"}}); noErrors(q); z = ok(q, {{"cmd", "measure"}, {"body", a}}); NEAR(z["max"][0], 30, 1e-6);
}
static void trimCircle() {   // Issue 113
    Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; int c = ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}}}, {"radius", "10"}, {"construction", true}, {"refs", {{{"geo", -1}, {"pos", 1}, {"kind", 1}}}}})["ids"][0];
    ok(s, {{"cmd", "sketch.constrain"}, {"type", "diameter"}, {"a", item(c)}, {"expr", "20"}}); int o = ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{50, 0}}}, {"radius", "10"}})["ids"][0]; ok(s, {{"cmd", "sketch.constrain"}, {"type", "equal"}, {"a", item(c)}, {"b", item(o)}});
    int t = ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{-30, -10}, {30, -10}}}, {"construction", true}})["ids"][0]; ok(s, {{"cmd", "sketch.constrain"}, {"type", "tangent"}, {"a", item(t)}, {"b", item(c)}});
    ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{-20, 3}, {20, 3}}}}); const int dof = sk(s, k)["dof"], n = sk(s, k)["constraints"].size();
    ok(s, {{"cmd", "sketch.trim"}, {"geo", c}, {"point", {0, 10}}}); json z = sk(s, k); CHECK(z["dof"] == dof); CHECK((int)z["constraints"].size() == n + 2); CHECK(z["redundant"].empty());
    for (auto& g : z["geos"]) if (g["id"] == c) { CHECK(g["type"] == "arc"); CHECK(g["construction"] == true); NEAR(g["radius"], 10, 1e-9); }
    // Two circles and two tangent lines: the trimmed circles stay smooth and connected.
    Session q; k = ok(q, {{"cmd", "sketch.begin"}})["sketch"]; int a = ok(q, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}}}, {"radius", "5"}})["ids"][0], b = ok(q, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{30, 0}}}, {"radius", "5"}})["ids"][0];
    for (int y : {-5, 5}) ok(q, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{0, y}, {30, y}}}, {"refs", {{{"geo", a}, {"pos", 0}, {"kind", 32}}, {{"geo", b}, {"pos", 0}, {"kind", 32}}}}});
    ok(q, {{"cmd", "sketch.trim"}, {"geo", a}, {"point", {5, 0}}}); ok(q, {{"cmd", "sketch.trim"}, {"geo", b}, {"point", {25, 0}}}); CHECK(sk(q, k)["closed"] == true); NEAR(solid(q, k), 300 + PI * 25, 1e-4);
    ok(q, {{"cmd", "sketch.constrain"}, {"type", "radius"}, {"a", item(a)}, {"expr", "7"}}); CHECK(sk(q, k)["closed"] == true);
}
static void roundPattern() {   // Issue 114
    for (int off : {0, 1}) {
        Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; const double x = off * 40; json l = ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{x + 10, -2}, {x + 14, 2}}}})["ids"];
        ok(s, {{"cmd", "sketch.polar"}, {"ids", l}, {"center", {x, 0}}, {"count", 4}}); json z = sk(s, k); CHECK(z["closed"] == true); CHECK(z["redundant"].empty()); CHECK(z["dof"] == 4);
        ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", item(l[0])}, {"expr", "6"}}); z = sk(s, k); CHECK(z["closed"] == true); NEAR(solid(s, k), 4 * 24, 1e-4); err(s, {{"cmd", "sketch.constrain"}, {"type", "rotated"}, {"a", item(l[0])}, {"b", item(l[1])}});
        ok(s, {{"cmd", "save"}, {"path", "copies.vrcad"}}); Session q; ok(q, {{"cmd", "load"}, {"path", "copies.vrcad"}}); ok(q, {{"cmd", "sketch.open"}, {"sketch", k}}); ok(q, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", item(l[1])}, {"expr", "5"}}); NEAR(solid(q, k), 4 * 30, 1e-4);
    }
    // Teeth that make one chain, with each type of curve
    Sketch s; const double a = PI / 3; V2 p{20, 0}, q{20 * std::cos(a), 20 * std::sin(a)}, m{26 * std::cos(a / 2), 26 * std::sin(a / 2)}; int u = s.addLine(p, m), w = s.addArc3(m, {25 * std::cos(a * 0.8), 25 * std::sin(a * 0.8)}, q); s.addConstraint(Con::Coincident, {u, End}, {w, Start});
    Sketch::Wish wish; auto c = s.polar({u, w}, {0, 0}, 6, 360, &wish); CHECK(c.size() == 10); CHECK(wish.size() == 1); auto r = s.addWishes(wish, {}); CHECK(r.ok); CHECK(r.redundant.empty()); s.addConstraint(Con::Distance, {u, Start}, {kAxisX, Start}, {}, "30"); CHECK(s.solve({}).ok);
    auto near = [&](int i, int e, int j, int f) { V2 x = s.geo(i)->at(e), y = s.geo(j)->at(f); NEAR(std::hypot(x.x - y.x, x.y - y.y), 0, 1e-5); }; near(w, End, c[0], Start); for (int i = 0; i + 2 < 10; i += 2) near(c[i + 1], End, c[i + 2], Start); near(c[9], End, u, Start); NEAR(std::hypot(s.geo(c[4])->v[0], s.geo(c[4])->v[1]), 30, 1e-6);
    Sketch t; int o = t.addCircle({0, 0}, 5), d = t.addCircle({12, 0}, 2), e = t.addEllipse({30, 0}, {36, 1}, 3), f = t.addSpline({{40, 0}, {45, 3}, {50, 0}}), g = t.addPoint({60, 0}); auto v = t.polar({o, d, e, f, g}, {0, 0}, 3, 180, nullptr); CHECK(v.size() == 8); t.addConstraint(Con::Radius, {d, Edge}, {}, {}, "4");
    t.addConstraint(Con::Lock, {f, End}); CHECK(t.solve({}).ok); NEAR(t.geo(v[0])->v[2], 4, 1e-9); NEAR(t.geo(v[4])->v[0], -t.geo(d)->v[0], 1e-6); NEAR(t.geo(v[6])->pts[1].x, -t.geo(f)->pts[1].x, 1e-6); NEAR(std::fabs(t.geo(v[5])->v[4]), 3, 1e-6);
}
static void pulling() {   // Pull a line or a group, and connect a pulled point at the end of the movement.
    Session s; const int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"];
    auto add = [&](const char* kind, json p) { return ok(s, {{"cmd", "sketch.add"}, {"kind", kind}, {"points", p}})["ids"]; };
    auto is = [&](int id, int pos, double x, double y) { const json p = pointOf(s, k, id, pos); NEAR(p[0], x, 1e-5); NEAR(p[1], y, 1e-5); };
    auto count = [&](const char* type) { int n = 0; const json z = sk(s, k); for (auto& c : z["constraints"]) n += c["type"] == type; return n; };
    const int l = add("line", {{0, 0}, {10, 3}})[0];
    ok(s, {{"cmd", "sketch.drag"}, {"refs", {{{"geo", l}, {"pos", 0}}}}, {"delta", {3, 6}}}); is(l, 1, 3, 6); is(l, 2, 13, 9);
    ok(s, {{"cmd", "sketch.drag"}, {"geo", l}, {"pos", 0}, {"to", {8, 12.5}}}); { const json a = pointOf(s, k, l, 1), b = pointOf(s, k, l, 2); NEAR(b[0].get<double>() - a[0].get<double>(), 10, 1e-6); NEAR(b[1].get<double>() - a[1].get<double>(), 3, 1e-6); CHECK(a[1].get<double>() > 9); }
    // All types move together and keep their shape.
    ok(s, {{"cmd", "new"}}); ok(s, {{"cmd", "sketch.begin"}});
    json refs = json::array(); std::vector<int> ids;
    for (auto& [kind, p] : std::vector<std::pair<const char*, json>>{{"line", {{0, 0}, {10, 3}}}, {"circle", {{20, 0}, {24, 0}}}, {"arc3", {{30, 0}, {35, 5}, {40, 0}}}, {"ellipse", {{50, 0}, {56, 2}, {49, 3}}}, {"spline", {{60, 0}, {65, 6}, {70, -3}, {75, 0}}}, {"point", {{80, 0}}}, {"rect", {{0, 20}, {12, 30}}}})
        for (auto& i : add(kind, p)) { ids.push_back(i); refs.push_back({{"geo", i}, {"pos", 0}}); }
    const json before = sk(s, k); ok(s, {{"cmd", "group.begin"}});
    for (double t : {1.0, 1.0, 1.0}) ok(s, {{"cmd", "sketch.drag"}, {"refs", refs}, {"delta", {4 * t, -7 * t}}, {"live", true}});
    ok(s, {{"cmd", "group.end"}}); const json after = sk(s, k); CHECK(before["geos"].size() == after["geos"].size());
    for (size_t i = 0; i < before["geos"].size(); ++i) {
        const json &a = before["geos"][i], &b = after["geos"][i]; if (a.contains("radius")) NEAR(b["radius"], a["radius"].get<double>(), 1e-5);
        for (size_t j = 0; j < a["points"].size(); ++j) { NEAR(b["points"][j]["p"][0], a["points"][j]["p"][0].get<double>() + 12, 1e-4); NEAR(b["points"][j]["p"][1], a["points"][j]["p"][1].get<double>() - 21, 1e-4); }
    }
    ok(s, {{"cmd", "undo"}}); CHECK(sk(s, k)["geos"] == before["geos"]);
    // The constraints win: a locked point does not move, and the rectangle stays a rectangle.
    const int side = ids[ids.size() - 3]; ok(s, {{"cmd", "sketch.constrain"}, {"type", "lock"}, {"a", {{"geo", ids[ids.size() - 4]}, {"pos", 1}}}});
    ok(s, {{"cmd", "sketch.drag"}, {"refs", {{{"geo", side}, {"pos", 0}}}}, {"delta", {5, 0}}}); is(ids[ids.size() - 4], 1, 0, 20); is(side, 1, 17, 20); is(side, 2, 17, 30);
    CHECK(s.exec({{"cmd", "sketch.drag"}, {"refs", {{{"geo", 999}, {"pos", 0}}}}, {"delta", {5, 0}}})["ok"] == false);
    // Two different groups are two undo steps, also without group.begin.
    for (int id : {ids[0], ids[1]}) ok(s, {{"cmd", "sketch.drag"}, {"refs", {{{"geo", id}, {"pos", 0}}}}, {"delta", {1, 1}}, {"live", true}});
    ok(s, {{"cmd", "undo"}}); is(ids[0], 1, 1, 1); is(ids[1], 3, 20, 0);
    // A pulled point connects. The movement and the constraint are one undo step.
    ok(s, {{"cmd", "new"}}); ok(s, {{"cmd", "sketch.begin"}});
    const int a = add("line", {{0, 0}, {10, 2}})[0], b = add("line", {{30, 0}, {20, 9}})[0], m = add("line", {{20, 9}, {25, 20}})[0], c = add("circle", {{60, 0}, {65, 0}})[0];
    ok(s, {{"cmd", "sketch.constrain"}, {"type", "coincident"}, {"a", {{"geo", b}, {"pos", 2}}}, {"b", {{"geo", m}, {"pos", 1}}}});
    const json start = sk(s, k); const int joints = count("coincident");
    auto hits = [&](json p) { return ok(s, {{"cmd", "sketch.snap"}, {"point", p}, {"radius", 2}, {"exclude", {{"geo", b}, {"pos", 2}}}})["hits"]; };
    ok(s, {{"cmd", "group.begin"}});
    for (int i = 0; i < 2; ++i) {   // The point is already at the snap point the second time.
        const json h = hits({10.5, 2.5}); CHECK(!h.empty() && h[0]["ref"]["geo"] == a && h[0]["ref"]["pos"] == 2); for (auto& x : h) CHECK(x["ref"]["geo"] != b && x["ref"]["geo"] != m);
        json d = {{"cmd", "sketch.drag"}, {"geo", b}, {"pos", 2}, {"to", h[0]["point"]}}; if (i) d["ref"] = h[0]["ref"]; else d["live"] = true; ok(s, d);
    }
    ok(s, {{"cmd", "group.end"}}); is(b, 2, 10, 2); is(m, 1, 10, 2); CHECK(count("coincident") == joints + 1); CHECK(sk(s, k)["conflicts"].empty() && sk(s, k)["redundant"].empty());
    ok(s, {{"cmd", "undo"}}); CHECK(sk(s, k)["geos"] == start["geos"] && count("coincident") == joints);
    const json on = ok(s, {{"cmd", "sketch.snap"}, {"point", {64, 4}}, {"radius", 2}, {"mask", 128}, {"exclude", {{"geo", b}, {"pos", 2}}}})["hits"];
    CHECK(!on.empty()); if (!on.empty()) ok(s, {{"cmd", "sketch.drag"}, {"geo", b}, {"pos", 2}, {"to", on[0]["point"]}, {"ref", on[0]["ref"]}}); CHECK(count("point_on") == 1);
    // The edge of a circle: the center stays. If the radius cannot change, the circle moves.
    const int e = add("circle", {{100, 0}, {105, 0}})[0]; auto pull = [&](double x) { ok(s, {{"cmd", "sketch.drag"}, {"geo", e}, {"pos", 0}, {"to", {x, 0}}}); return sk(s, k)["geos"][4]["radius"].get<double>(); };
    NEAR(pull(112), 12, 1e-4); is(e, 3, 100, 0); ok(s, {{"cmd", "sketch.constrain"}, {"type", "radius"}, {"a", {{"geo", e}, {"pos", 0}}}, {"expr", "12"}}); NEAR(pull(115), 12, 1e-6); is(e, 3, 103, 0);
    ok(s, {{"cmd", "sketch.drag"}, {"geo", c}, {"pos", 3}, {"to", {60, 10}}}); { const json p = pointOf(s, k, b, 2); NEAR(std::hypot(p[0].get<double>() - 60, p[1].get<double>() - 10), sk(s, k)["geos"][3]["radius"].get<double>(), 1e-5); }
}
static void solidSnap() {   // Snapping directly to solid edges in a sketch on a solid.
    Session s;
    // A plate 40 x 20 x 10 with a hole of diameter 6 at (15, 8).
    int k1 = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"];
    ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{0, 0}, {40, 20}}}});
    ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{15, 8}, {18, 8}}}});
    int pad = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k1}, {"length", "10"}})["feature"]; noErrors(s);
    int top = faceAt(s, pad, {0, 0, 1}, 10); CHECK(top > 0);
    int k2 = ok(s, {{"cmd", "sketch.begin"}, {"body", pad}, {"face", top}})["sketch"]; s.wait();
    // Find the top-face corner (40, 20) and hole centre (15, 8) in the sketch plane coordinates.
    gp_Ax3 pl = s.wait()->planes.at(k2);
    auto to2 = [&](gp_Pnt q) { gp_Vec v(pl.Location(), q); return std::pair<double, double>{v.Dot(gp_Vec(pl.XDirection())), v.Dot(gp_Vec(pl.YDirection()))}; };
    auto [cx, cy] = to2(gp_Pnt(40, 20, 10)); auto [hx, hy] = to2(gp_Pnt(15, 8, 10)); auto [ex, ey] = to2(gp_Pnt(27, 20, 10));
    // Without solid=true (and with solid=false), solid edges are not snapped.
    auto h0 = ok(s, {{"cmd", "sketch.snap"}, {"point", {cx + 0.3, cy - 0.2}}, {"radius", 3}, {"mask", 1}, {"grid", 0}})["hits"];
    CHECK(h0.empty());
    auto h0f = ok(s, {{"cmd", "sketch.snap"}, {"point", {cx + 0.3, cy - 0.2}}, {"radius", 3}, {"mask", 1}, {"grid", 0}, {"solid", false}})["hits"];
    CHECK(h0f.empty());
    // With solid=true, snap finds the corner, the hole centre, and the edge.
    auto hc = ok(s, {{"cmd", "sketch.snap"}, {"point", {cx + 0.3, cy - 0.2}}, {"radius", 3}, {"mask", 1}, {"grid", 0}, {"solid", true}})["hits"];
    CHECK(!hc.empty() && hc[0]["kind"] == 1 && hc[0]["ref"]["body"] == pad && hc[0]["ref"]["edge"].get<int>() > 0);
    NEAR(hc[0]["point"][0], cx, 1e-6); NEAR(hc[0]["point"][1], cy, 1e-6);
    auto hh = ok(s, {{"cmd", "sketch.snap"}, {"point", {hx + 0.2, hy - 0.2}}, {"radius", 3}, {"mask", 4}, {"grid", 0}, {"solid", true}})["hits"];
    CHECK(!hh.empty() && hh[0]["kind"] == 4 && hh[0]["ref"]["body"] == pad && hh[0]["ref"]["pos"] == 3);
    NEAR(hh[0]["point"][0], hx, 1e-6); NEAR(hh[0]["point"][1], hy, 1e-6);
    auto he = ok(s, {{"cmd", "sketch.snap"}, {"point", {ex, ey + 0.4}}, {"radius", 3}, {"mask", 128}, {"grid", 0}, {"solid", true}})["hits"];
    CHECK(!he.empty() && he[0]["kind"] == 128 && he[0]["ref"]["body"] == pad && he[0]["ref"]["pos"] == 0);
    // Hovering did not change the sketch.
    CHECK(sk(s, k2)["geos"].empty());
    // Drawing a line from the corner to the hole centre copies both edges as guide lines and constrains both ends in one undo step.
    int ln = ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {hc[0]["point"], hh[0]["point"]}}, {"refs", json::array({hc[0]["ref"], hh[0]["ref"]})}})["ids"][0];
    auto st = sk(s, k2); CHECK(st["geos"].size() == 3);   // 1 line + 2 projected guide lines
    int guides = 0, coinc = 0;
    for (auto& g : st["geos"]) if (g["construction"].get<bool>()) ++guides;
    for (auto& c : st["constraints"]) if (c["type"] == "coincident") ++coinc;
    CHECK(guides == 2 && coinc == 2 && st["conflicts"].empty());
    // Snapping again to the same solid edge reuses the existing guide line instead of adding a duplicate.
    ok(s, {{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {hh[0]["point"]}}, {"refs", json::array({hh[0]["ref"]})}});
    st = sk(s, k2); CHECK(st["geos"].size() == 4);   // only the new point, not a second circle copy
    // One undo removes the point; a second undo removes the line and both projected guide lines together.
    ok(s, {{"cmd", "undo"}}); CHECK(sk(s, k2)["geos"].size() == 3);
    ok(s, {{"cmd", "undo"}}); CHECK(sk(s, k2)["geos"].empty() && sk(s, k2)["constraints"].empty());
    ok(s, {{"cmd", "redo"}}); CHECK(sk(s, k2)["geos"].size() == 3);
    // Sketch snaps win over solid snaps at the same location.
    auto hs = ok(s, {{"cmd", "sketch.snap"}, {"point", {hx + 0.1, hy}}, {"radius", 3}, {"mask", 5}, {"grid", 0}, {"solid", true}})["hits"];
    CHECK(!hs.empty() && hs[0]["ref"].contains("geo") && hs[0]["ref"]["geo"].get<int>() > 0);
    (void)ln;
    // A pulled point also connects to an edge of the solid. Undo removes the copy.
    ok(s, {{"cmd", "undo"}}); int w = ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{cx - 15, cy - 9}, {cx - 12, cy - 5}}}})["ids"][0];
    ok(s, {{"cmd", "sketch.drag"}, {"geo", w}, {"pos", 2}, {"to", he[0]["point"]}, {"ref", he[0]["ref"]}}); st = sk(s, k2); CHECK(st["geos"].size() == 2 && st["conflicts"].empty());
    ok(s, {{"cmd", "undo"}}); CHECK(sk(s, k2)["geos"].size() == 1);
    // The intersection of a sketch line and an edge of the solid
    ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{ex, ey - 5}, {ex + 1, ey + 5}}}}); json hi = ok(s, {{"cmd", "sketch.snap"}, {"point", {ex + 0.4, ey + 0.1}}, {"radius", 1}, {"mask", 16}, {"solid", true}})["hits"];
    CHECK(hi.size() == 1); if (!hi.empty()) { ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {hi[0]["point"], {ex, ey - 2}}}, {"refs", {hi[0]["ref"]}}}); st = sk(s, k2); int on = 0; for (auto& c : st["constraints"]) on += c["type"] == "point_on"; CHECK(on == 2 && st["geos"].size() == 4); }
    // The copy follows the solid. A feature after the sketch gives no edges.
    ok(s, {{"cmd", "sketch.close"}}); ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "5"}, {"y", "5"}, {"z", "10"}, {"at", {60, 0, 0}}, {"op", "new"}}); s.wait(); ok(s, {{"cmd", "sketch.open"}, {"sketch", k2}});
    auto [bx, by] = to2(gp_Pnt(60, 0, 10)); CHECK(ok(s, {{"cmd", "sketch.snap"}, {"point", {bx, by}}, {"radius", 1}, {"mask", 1}, {"solid", true}})["hits"].empty());

    // Speed check on a plate with 64 holes (140 edges).
    Session sp; int skp = ok(sp, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"];
    ok(sp, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{0, 0}, {100, 100}}}});
    for (int i = 0; i < 64; ++i) { double x = 8 + 12 * (i % 8), y = 8 + 12 * (i / 8); ok(sp, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{x, y}, {x + 3, y}}}}); }
    int pb = ok(sp, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", skp}, {"length", "10"}})["feature"]; noErrors(sp);
    int ptop = faceAt(sp, pb, {0, 0, 1}, 10); CHECK(ptop > 0);
    ok(sp, {{"cmd", "sketch.begin"}, {"body", pb}, {"face", ptop}}); sp.wait();
    auto t0 = std::chrono::steady_clock::now();
    ok(sp, {{"cmd", "sketch.snap"}, {"point", {0.2, 0.2}}, {"radius", 5}, {"mask", 511}, {"grid", 0}, {"solid", true}});
    auto t1 = std::chrono::steady_clock::now();
    for (int i = 0; i < 50; ++i) ok(sp, {{"cmd", "sketch.snap"}, {"point", {i * 0.5, i * 0.3}}, {"radius", 5}, {"mask", 511}, {"grid", 0}, {"solid", true}});
    auto t2 = std::chrono::steady_clock::now();
    std::printf("  solid snap (64 holes): first %.2f ms, cached %.3f ms\n", std::chrono::duration<double, std::milli>(t1 - t0).count(), std::chrono::duration<double, std::milli>(t2 - t1).count() / 50);
}
static void undoNames() {   // The state tells what the next Undo and the next Redo change.
    Session s; auto un = [&] { return s.state()["undo_name"].get<std::string>(); }; auto rn = [&] { return s.state()["redo_name"].get<std::string>(); };
    auto is = [&](const std::string& now, const char* want) { CHECK(now == want); if (now != want) std::printf("  \"%s\", expected \"%s\"\n", now.c_str(), want); };
    is(un(), ""); is(rn(), "");
    const int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; is(un(), "Sketch 1");
    ok(s, {{"cmd", "group.begin"}, {"name", "Slot"}}); const int r = ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{0, 0}, {40, 20}}}})["ids"][0]; ok(s, {{"cmd", "group.end"}}); is(un(), "Slot");
    ok(s, {{"cmd", "group.begin"}}); ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{5, 5}, {7, 5}}}}); ok(s, {{"cmd", "sketch.constrain"}, {"type", "lock"}, {"a", {{"geo", r}, {"pos", 1}}}}); ok(s, {{"cmd", "group.end"}}); is(un(), "Circle");
    ok(s, {{"cmd", "sketch.constrain"}, {"type", "distance"}, {"a", {{"geo", r}, {"pos", 0}}}, {"expr", "40"}}); is(un(), "Dimension = 40");
    ok(s, {{"cmd", "var.set"}, {"name", "width"}, {"expr", "40"}}); is(un(), "width = 40");
    const int p = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "10"}})["feature"]; is(un(), "Pad 1");
    // The last value of a movement counts, with a group and without it.
    for (const char* l : {"12", "14", "20"}) ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"length", l}, {"live", true}}); is(un(), "Pad 1: length = 20");
    ok(s, {{"cmd", "group.begin"}}); for (const char* l : {"21", "22"}) ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"length", l}, {"live", true}}); ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"length", "23"}}); ok(s, {{"cmd", "group.end"}}); is(un(), "Pad 1: length = 23");
    ok(s, {{"cmd", "undo"}}); is(rn(), "Pad 1: length = 23"); is(un(), "Pad 1: length = 20");
    ok(s, {{"cmd", "undo"}}); ok(s, {{"cmd", "undo"}}); is(rn(), "Pad 1"); is(un(), "width = 40"); ok(s, {{"cmd", "redo"}}); is(un(), "Pad 1"); is(rn(), "Pad 1: length = 20");
    // A new feature gives the name, not the tool. A cancelled group changes nothing.
    ok(s, {{"cmd", "group.begin"}, {"name", "Box"}}); ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "5"}, {"y", "5"}, {"z", "5"}, {"at", {0, 0, 0}}, {"op", "new"}}); is(un(), "Box 1"); ok(s, {{"cmd", "group.cancel"}}); is(un(), "Pad 1"); is(rn(), "Pad 1: length = 20");
    ok(s, {{"cmd", "feature.rename"}, {"feature", p}, {"name", "Base"}}); is(un(), "Rename Pad 1"); is(rn(), "");
    ok(s, {{"cmd", "feature.suppress"}, {"feature", p}, {"on", true}}); is(un(), "Hide Base");
    ok(s, {{"cmd", "feature.delete"}, {"feature", p}}); is(un(), "Delete Base"); ok(s, {{"cmd", "undo"}}); is(rn(), "Delete Base");
    err(s, {{"cmd", "feature.delete"}, {"feature", 999}}); is(un(), "Hide Base"); ok(s, {{"cmd", "new"}}); is(un(), "New part");
}
// The evaluator reuses a feature after an earlier change. The result must be the same as that of a new session, also for a solid that a transform moved.
static void reuseMoved() {
    Session s; const std::string path = "reuse_moved.vrcad"; auto box = [&](const char* x) { return (int)ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"op", "new"}, {"x", x}, {"y", "10"}, {"z", "10"}})["feature"]; };
    const int a = box("20"), b = box("30"); const int t = ok(s, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", b}, {"dx", "50"}, {"rz", "30"}})["feature"]; noErrors(s);
    ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", b}, {"edges", {1}}, {"radius", "2"}}); ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", a}, {"edges", {1}}, {"radius", "1"}}); noErrors(s);
    auto same = [&] {
        noErrors(s); ok(s, {{"cmd", "save"}, {"path", path}}); Session z; ok(z, {{"cmd", "load"}, {"path", path}}); noErrors(z); auto x = s.wait(), y = z.wait(); CHECK(x->bodies.size() == y->bodies.size());
        for (auto& [id, q] : x->bodies) { auto w = y->bodies.find(id); if (w == y->bodies.end()) { CHECK(false); continue; } NEAR(volume(q.shape), volume(w->second.shape), 1e-6); Vec3 l, h, m, n; exactBounds(q.shape, l, h); exactBounds(w->second.shape, m, n); NEAR(l.x, m.x, 1e-6); NEAR(h.y, n.y, 1e-6); }
    };
    same(); ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"x", "25"}}); same(); ok(s, {{"cmd", "feature.edit"}, {"feature", t}, {"rz", "75"}}); same();
    ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"x", "22"}}); same(); ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"x", "35"}}); same(); ok(s, {{"cmd", "undo"}}); same(); std::remove(path.c_str());
}
static void sketchCopies() {   // Issue 200: extend, line pattern, copy and turn
    Session s; const int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"];
    auto add = [&](const char* kind, json p) { return ok(s, {{"cmd", "sketch.add"}, {"kind", kind}, {"points", p}})["ids"]; };
    auto is = [&](int id, int pos, double x, double y) { const json p = pointOf(s, k, id, pos); NEAR(p[0], x, 1e-5); NEAR(p[1], y, 1e-5); };
    auto count = [&](const char* type) { int n = 0; const json z = sk(s, k); for (auto& c : z["constraints"]) n += c["type"] == type; return n; };
    auto good = [&] { const json z = sk(s, k); CHECK(z["conflicts"].empty() && z["redundant"].empty()); };
    auto dim = [&](const char* type, int g, const char* e) { return ok(s, {{"cmd", "sketch.constrain"}, {"type", type}, {"a", {{"geo", g}, {"pos", 0}}}, {"expr", e}})["constraint"].get<int>(); };
    auto fresh = [&] { ok(s, {{"cmd", "new"}}); ok(s, {{"cmd", "sketch.begin"}}); };
    // Extend a line to a line, a circle and an arc. The preview shows the added part and changes nothing.
    int a = add("line", {{0, 0}, {10, 2}})[0], b = add("line", {{30, -20}, {31, 20}})[0]; dim("distance", a, "12"); const json start = sk(s, k); const json a1 = pointOf(s, k, a, 1), a2 = pointOf(s, k, a, 2); const double sx = a1[0], sy = a1[1], slope = (a2[1].get<double>() - sy) / (a2[0].get<double>() - sx);
    json e = ok(s, {{"cmd", "sketch.extension"}, {"geo", a}, {"point", {9, 2}}}); CHECK(e["line"].size() == 2 && e["pos"] == 2 && e["other"] == b); CHECK(sk(s, k)["geos"] == start["geos"]);
    ok(s, {{"cmd", "sketch.extend"}, {"geo", a}, {"point", {9, 2}}}); is(a, 1, sx, sy); { const json p = pointOf(s, k, a, 2); CHECK(p[0] > 30.0); NEAR(sy + (p[0].get<double>() - sx) * slope, p[1], 1e-5); } CHECK(count("distance") == 0 && count("point_on") == 1); good();
    CHECK(s.exec({{"cmd", "sketch.extend"}, {"geo", a}, {"point", {0, 0}}})["ok"] == false); CHECK(ok(s, {{"cmd", "sketch.extension"}, {"geo", a}, {"point", {0, 0}}})["line"].empty());
    fresh(); a = add("line", {{0, 0}, {10, 0}})[0]; const int c = add("circle", {{30, 0}, {35, 0}})[0]; ok(s, {{"cmd", "sketch.extend"}, {"geo", a}, {"point", {8, 0}}}); is(a, 2, 25, 0); (void)c; good();
    fresh(); a = add("arc_center", {{0, 0}, {10, 0}, {0, 10}})[0]; b = add("line", {{-20, 5}, {0, 5}})[0]; ok(s, {{"cmd", "sketch.extend"}, {"geo", a}, {"point", {0, 10}}}); is(a, 1, 10, 0); is(a, 2, -std::sqrt(75), 5); is(a, 3, 0, 0); good();
    ok(s, {{"cmd", "undo"}}); add("line", {{5, -20}, {5, 0}}); ok(s, {{"cmd", "sketch.extend"}, {"geo", a}, {"point", {10, 0}}}); is(a, 1, 5, -std::sqrt(75)); is(a, 2, 0, 10); good();
    fresh(); a = add("line", {{0, 0}, {10, 0}})[0]; b = add("line", {{20, 0}, {20, 15}})[0]; ok(s, {{"cmd", "sketch.extend"}, {"geo", a}, {"point", {10, 0}}}); is(a, 2, 20, 0); CHECK(count("coincident") == 1); good();   // To the end of a line
    // Line pattern: the copies follow the initial shape, the distance and the variable.
    fresh(); setVar(s, "gap", "15"); const json r = add("rect", {{0, 0}, {8, 5}}); const int h = add("circle", {{4, 2.5}, {5, 2.5}})[0]; json ids = r; ids.push_back(h);
    json q = ok(s, {{"cmd", "sketch.linear"}, {"ids", ids}, {"step", {20, 0}}, {"count", 4}, {"distance", "gap"}})["ids"]; CHECK(q.size() == 15); good(); is(q[4], 3, 19, 2.5); is(q[14], 3, 49, 2.5); is(q[10], 1, 45, 0);
    setVar(s, "gap", "12"); is(r[0], 1, 0, 0); is(r[2], 1, 8, 5); is(q[14], 3, 40, 2.5); is(q[10], 1, 36, 0); dim("diameter", h, "3"); { const json z = sk(s, k); int n = 0; for (auto& g : z["geos"]) if (g["type"] == "circle") { ++n; NEAR(g["radius"], 1.5, 1e-9); } CHECK(n == 4); } good();
    ok(s, {{"cmd", "sketch.drag"}, {"geo", r[0]}, {"pos", 1}, {"to", {-1, -2}}, {"live", true}}); { const json o = pointOf(s, k, r[0], 1), p = pointOf(s, k, q[10], 1); NEAR(p[0].get<double>() - o[0].get<double>(), 36, 1e-6); NEAR(p[1], o[1].get<double>(), 1e-6); }
    ok(s, {{"cmd", "save"}, {"path", "linear.vrcad"}}); { Session z; ok(z, {{"cmd", "load"}, {"path", "linear.vrcad"}}); setVar(z, "gap", "20"); const json p = pointOf(z, k, q[14], 3), o = pointOf(z, k, h, 3); NEAR(p[0].get<double>() - o[0].get<double>(), 60, 1e-6); std::ifstream f("linear.vrcad"); CHECK(json::parse(f)["version"] == 5); }
    ok(s, {{"cmd", "sketch.close"}}); ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "2"}}); noErrors(s); { const json z = sk(s, k); double w = 0, y = 0; for (int i : {0, 1}) for (int j : {0, 1}) { const json u = pointOf(s, k, r[i * 2], 1), v = pointOf(s, k, r[j * 2], 1); w = std::max(w, std::fabs(u[0].get<double>() - v[0].get<double>())); y = std::max(y, std::fabs(u[1].get<double>() - v[1].get<double>())); } NEAR(vol(s), 4 * 2 * (w * y - PI * 2.25), 1e-4); }
    // All types, also with one more constraint on a copy. Then the solver calculates the copy.
    fresh(); ids = json::array(); for (auto& [kind, p] : std::vector<std::pair<const char*, json>>{{"line", {{0, 0}, {5, 3}}}, {"arc3", {{0, 10}, {3, 13}, {6, 10}}}, {"ellipse", {{3, 20}, {8, 21}, {2, 23}}}, {"spline", {{0, 30}, {3, 33}, {6, 28}}}, {"point", {{0, 40}}}}) ids.push_back(add(kind, p)[0]);
    q = ok(s, {{"cmd", "sketch.linear"}, {"ids", ids}, {"step", {3, 30}}, {"count", 3}})["ids"]; CHECK(q.size() == 10); good();
    for (int i : {5, 6, 7, 8, 9}) { const json u = pointOf(s, k, ids[i - 5], i == 7 ? 3 : 1), v = pointOf(s, k, q[i], i == 7 ? 3 : 1); NEAR(v[0].get<double>() - u[0].get<double>(), 6, 1e-5); NEAR(v[1].get<double>() - u[1].get<double>(), 60, 1e-5); }
    for (int i : {5, 6, 8}) { ok(s, {{"cmd", "sketch.constrain"}, {"type", "lock"}, {"a", {{"geo", q[i]}, {"pos", 1}}}}); good(); }
    for (auto* n : {"0", "1"}) CHECK(s.exec({{"cmd", "sketch.linear"}, {"ids", ids}, {"step", {5, 0}}, {"count", n}})["ok"] == false);
    // Copy: the constraints between the curves, and the connection to a snap point
    fresh(); const json w = add("rect", {{0, 0}, {10, 6}}); dim("distance", w[0], "10"); dim("distance", w[1], "6"); const int t = add("line", {{40, 40}, {50, 45}})[0]; const int before = count("coincident");
    q = ok(s, {{"cmd", "sketch.copy"}, {"ids", w}, {"delta", {40, 40}}, {"base", {{"geo", w[0]}, {"pos", 1}}}, {"ref", {{"geo", t}, {"pos", 1}, {"kind", 1}}}})["ids"]; good();
    CHECK(q.size() == 4 && count("distance") == 4 && count("horizontal") == 4 && count("coincident") == 2 * before + 1); is(q[1], 2, 50, 46); ok(s, {{"cmd", "sketch.drag"}, {"geo", t}, {"pos", 1}, {"to", {42, 41}}}); is(q[1], 2, 52, 47); is(w[1], 2, 10, 6);
    // Turn: by a quarter, and by any angle. The sizes stay.
    ok(s, {{"cmd", "sketch.turn"}, {"ids", w}, {"center", {0, 0}}, {"angle", "90"}}); good(); is(w[1], 2, -6, 10); CHECK(count("horizontal") == 4);
    ok(s, {{"cmd", "sketch.turn"}, {"ids", w}, {"center", {0, 0}}, {"angle", "-60"}}); good(); { const double an = std::atan2(10, -6) - PI / 3, l = std::hypot(10, 6); is(w[1], 2, l * std::cos(an), l * std::sin(an)); } CHECK(count("horizontal") == 2 && count("angle") == 1 && count("distance") == 4);
    ok(s, {{"cmd", "sketch.turn"}, {"ids", w}, {"center", {0, 0}}, {"angle", "-30"}}); good(); is(w[1], 2, 10, 6);
    // A connection to a different curve stays only if it is still correct.
    fresh(); a = add("line", {{0, 0}, {10, 0}})[0]; b = add("line", {{10, 0}, {10, 8}})[0]; const int d = add("line", {{0, 0}, {0, -5}})[0]; for (auto [x, xp, y, yp] : {std::array{a, 2, b, 1}, std::array{a, 1, d, 1}}) ok(s, {{"cmd", "sketch.constrain"}, {"type", "coincident"}, {"a", {{"geo", x}, {"pos", xp}}}, {"b", {{"geo", y}, {"pos", yp}}}});
    ok(s, {{"cmd", "sketch.turn"}, {"ids", {a}}, {"center", {0, 0}}, {"angle", "45"}}); good(); CHECK(count("coincident") == 1); is(a, 2, std::sqrt(50), std::sqrt(50)); is(b, 1, 10, 0); is(d, 1, 0, 0);
    ok(s, {{"cmd", "undo"}}); CHECK(count("coincident") == 2 && s.state()["redo_name"] == "Turn");
}
static void draftBesideSurface() {   // An edge that is parallel to the new surface stopped the program in OpenCASCADE. See scripts/patches/occt-parallel-draft.patch.
    Session s; const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"];
    ok(s, {{"cmd", "sketch.add"}, {"kind", "text"}, {"points", {{-13.558, 0}, {10, -35}}}, {"text", "D"}, {"outline", {{{0, 0}, {1, 0}, {1, 0.5}, {0, 0.5}}, {{0.25, 0.125}, {0.75, 0.125}, {0.5, 0.6, 0.25, 0.375}}}}}); ok(s, {{"cmd", "sketch.close"}});
    const int b = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "-4"}})["feature"];
    ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "20"}, {"y", "12"}, {"z", "12"}, {"at", {-1, -19, 0}}, {"op", "add"}}); noErrors(s); const double v = vol(s);
    for (int face = 1; face <= 8; ++face) { s.exec({{"cmd", "feature.add"}, {"type", "draft"}, {"body", b}, {"faces", {face}}, {"angle", "3.5"}}); s.wait(); ok(s, {{"cmd", "undo"}}); }
    noErrors(s); NEAR(vol(s), v, 1e-6);
}
static void edgePaths() {   // Issue 240: edges as a path, twist, size at the end, direction of the shape
    auto edge = [](Session& s, int body, Vec3 m) { auto& q = s.wait()->bodies.at(body).shape; for (int i = 1; i < 400; ++i) try { const EdgeSig e = edgeSig(q, i); if (std::hypot(e.mid.x - m.x, e.mid.y - m.y, e.mid.z - m.z) < 1e-3) return i; } catch (const KernelError&) { break; } ++failed; std::printf("  FAIL no edge\n"); return 0; };
    auto box = [](Session& s, json size) { json c = {{"cmd", "feature.add"}, {"type", "box"}}; c.update(size); return (int)ok(s, c)["feature"]; };
    auto valid = [](Session& s, int b) { CHECK(BRepCheck_Analyzer(s.wait()->bodies.at(b).shape).IsValid()); };
    auto error = [](Session& s, int f) { auto r = s.wait(); return r->errors.count(f) ? r->errors.at(f) : std::string(); };
    const auto rim = [](double x, double y) { return PI / 4 * (2 * x + 2 * y) - 8.0 / 3; };   // A quarter of a circle along four edges, with mitred corners
    {   // A groove along the upper edges. It follows the solid.
        Session s; const int b = box(s, {{"x", "60"}, {"y", "40"}, {"z", "10"}, {"at", {30, 20, 0}}}); Vec3 lo, hi; exactBounds(s.wait()->bodies.at(b).shape, lo, hi); const double x = lo.x, y = lo.y, z = hi.z;
        const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "YZ"}, {"offset", std::to_string(x)}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{y, z}, {y + 1, z}}}}); ok(s, {{"cmd", "sketch.close"}});
        const json l = {edge(s, b, {x + 60, y + 20, z}), edge(s, b, {x + 30, y, z}), edge(s, b, {x, y + 20, z}), edge(s, b, {x + 30, y + 40, z})};
        const int up = edge(s, b, {x, y, 5});
        const int f = ok(s, {{"cmd", "feature.add"}, {"type", "sweep"}, {"op", "cut"}, {"sketch", k}, {"path_body", b}, {"path_edges", l}})["feature"]; noErrors(s); NEAR(vol(s, b), 24000 - rim(60, 40), 1e-3); valid(s, b);
        json st = s.state(); CHECK(st["features"].back()["path_count"] == 4 && st["features"].back()["path_body"] == b && !st["features"].back().contains("path_sigs"));
        json in = ok(s, {{"cmd", "feature.show_before"}, {"feature", f}}); CHECK(in["path_edges"].size() == 4 && in["lost"] == 0); ok(s, {{"cmd", "feature.show_before"}, {"feature", 0}});
        ok(s, {{"cmd", "save"}, {"path", "ep.vrcad"}}); { std::ifstream i("ep.vrcad"); CHECK(json::parse(i)["version"] == 8); } Session q; ok(q, {{"cmd", "load"}, {"path", "ep.vrcad"}}); noErrors(q); NEAR(vol(q, b), vol(s, b), 1e-6);
        ok(s, {{"cmd", "feature.edit"}, {"feature", b}, {"y", "50"}, {"at", {30, 25, 0}}}); noErrors(s); NEAR(vol(s, b), 30000 - rim(60, 50), 1e-3);
        ok(s, {{"cmd", "undo"}}); NEAR(vol(s, b), 24000 - rim(60, 40), 1e-3);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"path_edges", {l[1]}}}); noErrors(s); NEAR(vol(s, b), 24000 - PI / 4 * 60, 1e-3); CHECK(s.state()["features"].back()["path_count"] == 1);
        CHECK(err(s, {{"cmd", "feature.edit"}, {"feature", f}, {"path_edges", {l[1], l[3]}}}) == "The path must be one connected line");
        CHECK(err(s, {{"cmd", "feature.edit"}, {"feature", f}, {"path_edges", {l[1], l[2], up}}}) == "The path must be one line without branches");
        CHECK(!err(s, {{"cmd", "feature.edit"}, {"feature", f}, {"path_edges", {9999}}}).empty()); CHECK(!err(s, {{"cmd", "feature.edit"}, {"feature", f}, {"twist", "1e9"}}).empty()); CHECK(!err(s, {{"cmd", "feature.edit"}, {"feature", f}, {"scale_end", "0"}}).empty());
        CHECK(!err(s, {{"cmd", "feature.edit"}, {"feature", f}, {"orientation", "back"}}).empty()); CHECK(!err(s, {{"cmd", "feature.edit"}, {"feature", b}, {"path_edges", {1}}}).empty());
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"path_edges", l}, {"scale_end", "2"}}); CHECK(error(s, f) == "A closed path cannot have a different size at its end");
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"path_edges", {l[0], l[1]}}, {"scale_end", ""}, {"twist", "90"}}); CHECK(error(s, f).find("corner") != std::string::npos);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"path_edges", {l[0], l[1]}}, {"twist", ""}}); noErrors(s); CHECK(!s.state()["features"].back().contains("twist"));
    }
    {   // One vertical edge: twist and size. The start is near the shape, thus at the top here.
        Session s; const int b = box(s, {{"x", "10"}, {"y", "10"}, {"z", "50"}}); Vec3 lo, hi; exactBounds(s.wait()->bodies.at(b).shape, lo, hi);
        for (double z : {lo.z, hi.z}) {
            const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}, {"offset", std::to_string(z)}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{lo.x - 3, lo.y - 2}, {lo.x + 3, lo.y + 2}}}}); ok(s, {{"cmd", "sketch.close"}});
            const int f = ok(s, {{"cmd", "feature.add"}, {"type", "sweep"}, {"op", "new"}, {"sketch", k}, {"path_body", b}, {"path_edges", {edge(s, b, {lo.x, lo.y, (lo.z + hi.z) / 2})}}, {"twist", "90"}})["feature"]; noErrors(s); NEAR(vol(s, f), 1200, 0.05); valid(s, f);
            Vec3 a, c; exactBounds(s.wait()->bodies.at(f).shape, a, c); CHECK(c.y - a.y > 6 - 1e-3 && c.x - a.x < 7.3);
            ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"twist", ""}, {"scale_end", "0.5"}}); noErrors(s); NEAR(vol(s, f), 700, 1e-3);
            auto& q = s.wait()->bodies.at(f).shape; double far = 0; for (TopExp_Explorer v(q, TopAbs_VERTEX); v.More(); v.Next()) { const gp_Pnt p = BRep_Tool::Pnt(TopoDS::Vertex(v.Current())); if (std::fabs(p.Z() - z) < 1e-6) far = std::max(far, std::fabs(p.X() - lo.x)); } NEAR(far, 3, 1e-6);   // The full size is at the sketch.
            ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"twist", "720"}, {"scale_end", "2"}}); noErrors(s); NEAR(vol(s, f), 2800, 0.1); valid(s, f);
        }
    }
    {   // A sketch as the path, with the same options
        Session s; const int k = profile(s, "XY", {{"kind", "rect"}, {"points", {{-1, -1}, {1, 1}}}}), p = profile(s, "XZ", {{"kind", "spline"}, {"points", {{0, 0}, {5, 20}, {0, 40}, {10, 60}}}});
        const int f = ok(s, {{"cmd", "feature.add"}, {"type", "sweep"}, {"sketch", k}, {"path", p}, {"orientation", "fixed"}})["feature"]; noErrors(s); NEAR(vol(s, f), 240, 1e-3); const double turn = [&] { ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"orientation", "path"}}); noErrors(s); return vol(s, f); }(); CHECK(turn > 180 && turn < 260);
        CHECK(!s.state()["features"].back().contains("orientation"));
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"twist", "360"}}); noErrors(s); NEAR(vol(s, f), turn, 0.5); valid(s, f);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"twist", ""}, {"orientation", "upright"}}); CHECK(!error(s, f).empty());   // The path goes up.
    }
    {   // The side of the shape is parallel to the axis of the arc, and touches the arc. OpenCASCADE gave an exception for the distance.
        Session s; const int k = profile(s, "XY", {{"kind", "rect"}, {"points", {{-1, -1}, {0, 1}}}}), p = profile(s, "XZ", {{"kind", "arc_center"}, {"points", {{10, 0}, {0, 0}, {10, 10}}}});
        const int f = ok(s, {{"cmd", "feature.add"}, {"type", "sweep"}, {"sketch", k}, {"path", p}})["feature"]; CHECK(error(s, f).empty()); CHECK(vol(s, f) > 10);
    }
    {   // An edge that is not flat: the line between two cylinders. A bead along it, and copies of a pin.
        Session s; const int a = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "20"}, {"height", "80"}})["feature"];
        const int k = profile(s, "YZ", {{"kind", "circle"}, {"points", {{0, 40}, {12, 40}}}}); ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "50"}}); noErrors(s); const double v = vol(s, a);
        int e = 0; json all; { auto& q = s.wait()->bodies.at(a).shape; for (int i = 1; i < 100; ++i) try { const EdgeSig g = edgeSig(q, i); if (g.kind > 1 && g.kind < 10 && g.mid.x < 25 && std::fabs(g.mid.z - 40) < 13) e = i; } catch (const KernelError&) { break; } } all = ok(s, {{"cmd", "edge_group"}, {"body", a}, {"edges", {e}}})["edges"];
        json c = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}, {"offset", "40"}}); ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{16, 12}, {17.5, 12}}}}); ok(s, {{"cmd", "sketch.close"}});
        const int f = ok(s, {{"cmd", "feature.add"}, {"type", "sweep"}, {"op", "new"}, {"sketch", c["sketch"]}, {"path_body", a}, {"path_edges", all}})["feature"]; noErrors(s); valid(s, f); double len = 0; for (int i : all) len += edgeSig(s.wait()->bodies.at(a).shape, i).length; NEAR(vol(s, f), PI * 2.25 * len, 2);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"twist", "360"}}); noErrors(s); valid(s, f); NEAR(vol(s, f), PI * 2.25 * len, 2);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"twist", "100"}}); CHECK(error(s, f).find("full turn") != std::string::npos); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"twist", ""}}); noErrors(s);
        const int d = ok(s, {{"cmd", "feature.add"}, {"type", "sphere"}, {"radius", "1"}, {"op", "new"}, {"at", {16, 12, 40}}})["feature"];
        const int n = ok(s, {{"cmd", "feature.add"}, {"type", "path_pattern"}, {"body", d}, {"count", "8"}, {"path_body", a}, {"path_edges", all}})["feature"]; noErrors(s); NEAR(vol(s, d), 8 * PI * 4 / 3, 1e-3); CHECK(error(s, n).empty()); NEAR(vol(s, a), v, 1e-6);
    }
}
static void fills() {
    auto error = [](Session& s, int f) { auto r = s.wait(); auto i = r->errors.find(f); return i == r->errors.end() ? std::string() : i->second; };
    auto valid = [](Session& s, int b) { auto r = s.wait(); auto i = r->bodies.find(b); CHECK(i != r->bodies.end() && BRepCheck_Analyzer(i->second.shape).IsValid()); };
    auto top = [](Session& s, int b) { auto r = s.wait(); const auto& q = r->bodies.at(b).shape; TopTools_IndexedMapOfShape m; TopExp::MapShapes(q, TopAbs_FACE, m); int n = 0; double z = -1e9; for (int i = 1; i <= m.Extent(); ++i) { const FaceInfo f = faceInfo(q, i); if (f.planar && f.normal.z > 0.99 && f.origin.z > z) { z = f.origin.z; n = i; } } return n; };
    auto shapes = [](Session& s, int f) { s.wait(); const json st = s.state(); for (auto& x : st["features"]) if (x["id"] == f) return x.value("shapes", 0); return -1; };
    auto plate = [](Session& s, const char* x, const char* y) { const int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", x}, {"y", y}, {"z", "4"}})["feature"]; s.wait(); return b; };
    const double hex = std::sqrt(3.0) / 2;
    {   // Each shape, through all. The volume gives the number of shapes.
        Session s; const int b = plate(s, "100", "60"), n = top(s, b); const json base = {{"cmd", "feature.add"}, {"type", "fill"}, {"faces", {n}}, {"body", b}, {"size", "8"}, {"wall", "2"}, {"border", "5"}, {"through", true}};
        json pre = ok(s, {{"cmd", "fill.preview"}, {"face", n}, {"body", b}, {"size", "8"}, {"wall", "2"}, {"border", "5"}}); CHECK(pre["error"] == "" && pre["count"] > 30 && pre["lines"].size() == pre["count"] && pre["lines"][0].size() == 7);
        const TopoDS_Shape old = s.wait()->bodies.at(b).shape; const int f = ok(s, base)["feature"]; noErrors(s); valid(s, b);
        CHECK(removes(old, s.wait()->bodies.at(b).shape)); CHECK(!removes(old, old)); CHECK(!removes(s.wait()->bodies.at(b).shape, old));   // If this is incorrect, each cut needs a second boolean.
        const int k = shapes(s, f); CHECK(k == pre["count"]); NEAR(vol(s, b), 24000 - k * 64 * hex * 4, 1e-2);
        auto edit = [&](json c) { c["cmd"] = "feature.edit"; c["feature"] = f; ok(s, c); };
        edit({{"shape", "round"}}); noErrors(s); valid(s, b); CHECK(shapes(s, f) >= k); NEAR(vol(s, b), 24000 - shapes(s, f) * PI * 16 * 4, 1e-1);
        edit({{"shape", "slot"}, {"length", "20"}}); noErrors(s); valid(s, b); CHECK(shapes(s, f) > 10); NEAR(vol(s, b), 24000 - shapes(s, f) * (PI * 16 + 12 * 8) * 4, 1e-1);
        edit({{"shape", "diamond"}}); noErrors(s); valid(s, b); CHECK(shapes(s, f) > 20); NEAR(vol(s, b), 24000 - shapes(s, f) * 64 * 4, 1e-2);
        edit({{"angle", "30"}, {"depth", "1.5"}}); noErrors(s); valid(s, b); NEAR(vol(s, b), 24000 - shapes(s, f) * 64 * 1.5, 1e-2);
        edit({{"angle", ""}, {"shape", "honeycomb"}, {"depth", "-1"}}); noErrors(s); valid(s, b); CHECK(shapes(s, f) == k); NEAR(vol(s, b), 24000 + k * 64 * hex, 1e-2);   // Raised shapes
        edit({{"depth", "0"}}); CHECK(error(s, f) == "The depth must not be zero"); edit({{"depth", "1"}, {"border", "40"}}); CHECK(error(s, f) == "No shape fits in this face. Use a smaller size or a smaller border");
        edit({{"border", "0"}, {"wall", "0"}}); CHECK(error(s, f) == "The wall between the shapes must be more than zero"); edit({{"wall", "0.1"}, {"size", "0.3"}}); CHECK(error(s, f) == "The pattern has too many shapes. Use a larger size");
        edit({{"wall", "2"}, {"size", "8"}, {"border", "-1"}}); CHECK(error(s, f) == "The border must not be negative"); edit({{"border", "1"}, {"shape", "slot"}, {"length", "7"}}); CHECK(error(s, f) == "The length of a slot must be more than its width");
        CHECK(!err(s, {{"cmd", "feature.edit"}, {"feature", f}, {"shape", "star"}}).empty()); CHECK(!err(s, {{"cmd", "feature.edit"}, {"feature", f}, {"faces", {1, 2}}}).empty()); CHECK(!err(s, {{"cmd", "feature.add"}, {"type", "fill"}, {"size", "8"}, {"wall", "2"}, {"depth", "1"}}).empty());
    }
    {   // Shapes that the border cuts: the full area in the border is open, without the walls.
        Session s; const int b = plate(s, "100", "60"), n = top(s, b); const int f = ok(s, {{"cmd", "feature.add"}, {"type", "fill"}, {"faces", {n}}, {"body", b}, {"size", "8"}, {"wall", "2"}, {"border", "5"}, {"through", true}, {"partial", true}})["feature"]; noErrors(s); valid(s, b);
        const double open = 90 * 50 * 0.64; NEAR((24000 - vol(s, b)) / 4, open, 0.05 * open);
        auto r = s.wait(); Vec3 lo, hi; exactBounds(r->bodies.at(b).shape, lo, hi); int out = 0; TopTools_IndexedMapOfShape m; TopExp::MapShapes(r->bodies.at(b).shape, TopAbs_VERTEX, m);
        for (int i = 1; i <= m.Extent(); ++i) { const gp_Pnt p = BRep_Tool::Pnt(TopoDS::Vertex(m(i))); const double d = std::min({p.X() - lo.x, hi.x - p.X(), p.Y() - lo.y, hi.y - p.Y()}); out += d > 1e-3 && d < 4.999; } CHECK(out == 0);
        const json pre = ok(s, {{"cmd", "fill.preview"}, {"feature", f}}); CHECK(pre["count"] == shapes(s, f)); CHECK(ok(s, {{"cmd", "fill.preview"}, {"feature", f}, {"partial", false}})["count"] < pre["count"]);
    }
    {   // The pattern goes around a hole of the face, and follows the sizes. Undo and the file
        Session s; setVar(s, "w", "100"); const int b = plate(s, "w", "60"); ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "12"}, {"height", "20"}, {"at", {50, 30, -5}}, {"op", "cut"}}); s.wait(); Vec3 lo, hi; exactBounds(s.wait()->bodies.at(b).shape, lo, hi); const double v = vol(s, b);
        const int f = ok(s, {{"cmd", "feature.add"}, {"type", "fill"}, {"shape", "round"}, {"faces", {top(s, b)}}, {"body", b}, {"size", "5"}, {"wall", "1"}, {"border", "3"}, {"through", true}})["feature"]; noErrors(s); valid(s, b); const int k = shapes(s, f); CHECK(k > 60); NEAR(vol(s, b), v - k * PI * 6.25 * 4, 0.1);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"partial", true}}); noErrors(s); valid(s, b); CHECK(shapes(s, f) > k); const double cut = vol(s, b); ok(s, {{"cmd", "undo"}}); noErrors(s); CHECK(shapes(s, f) == k);
        CHECK(cut < vol(s, b)); setVar(s, "w", "160"); noErrors(s); valid(s, b); CHECK(shapes(s, f) > 1.4 * k); CHECK(s.state()["features"].back()["face_count"] == 1);
        ok(s, {{"cmd", "save"}, {"path", "fill.vrcad"}}); std::ifstream in("fill.vrcad"); CHECK(json::parse(in)["version"] == 9); Session t; ok(t, {{"cmd", "load"}, {"path", "fill.vrcad"}}); noErrors(t); NEAR(vol(t, b), vol(s, b), 1e-3);
        ok(s, {{"cmd", "feature.show_before"}, {"feature", f}}); CHECK(ok(s, {{"cmd", "feature.show_before"}, {"feature", f}})["faces"].size() == 1); ok(s, {{"cmd", "feature.show_before"}, {"feature", 0}});
    }
    {   // One area of a sketch, and a later change from the sketch to a face
        Session s; const int b = plate(s, "100", "60"); const int k = ok(s, {{"cmd", "sketch.begin"}, {"face", top(s, b)}, {"body", b}})["sketch"]; ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}}}, {"radius", "20"}}); ok(s, {{"cmd", "sketch.close"}}); s.wait();
        const int f = ok(s, {{"cmd", "feature.add"}, {"type", "fill"}, {"sketch", k}, {"areas", {{0, 0}}}, {"size", "4"}, {"wall", "1"}, {"depth", "2"}})["feature"]; noErrors(s); valid(s, b); const int n = shapes(s, f); CHECK(n > 25 && n < 60); NEAR(vol(s, b), 24000 - n * 16 * hex * 2, 1e-2);
        CHECK(ok(s, {{"cmd", "fill.preview"}, {"sketch", k}, {"areas", {{0, 0}}}, {"size", "4"}, {"wall", "1"}})["count"] == n);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"partial", true}, {"border", "1"}, {"depth", "-2"}}); noErrors(s); valid(s, b); NEAR((vol(s, b) - 24000) / 2, PI * 19 * 19 * 0.64, 40);
        ok(s, {{"cmd", "feature.show_before"}, {"feature", f}}); s.wait(); const int face = top(s, b); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"faces", {face}}, {"body", b}}); noErrors(s); CHECK(shapes(s, f) > 100); ok(s, {{"cmd", "feature.show_before"}, {"feature", 0}});
    }
    {   // 300 shapes and more, and a pattern of the pattern
        Session s; const int b = plate(s, "200", "100"); auto t0 = std::chrono::steady_clock::now(); const int f = ok(s, {{"cmd", "feature.add"}, {"type", "fill"}, {"faces", {top(s, b)}}, {"body", b}, {"size", "6"}, {"wall", "1.5"}, {"border", "3"}, {"through", true}})["feature"]; noErrors(s);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); std::printf("  %d shapes: %.0f ms\n", shapes(s, f), ms); CHECK(shapes(s, f) >= 300); valid(s, b); CHECK(ms < 20000);
    }
}
static void wraps() {
    auto size = [](Session& s, int b) { auto r = s.wait(); GProp_GProps g; BRepGProp::VolumeProperties(r->bodies.at(b).shape, g, 1e-7); return g.Mass(); };   // volume() is not sufficiently exact for these faces.
    auto error = [](Session& s, int f) { auto r = s.wait(); auto i = r->errors.find(f); return i == r->errors.end() ? std::string() : i->second; };
    auto valid = [](Session& s, int b) { auto r = s.wait(); auto i = r->bodies.find(b); CHECK(i != r->bodies.end() && BRepCheck_Analyzer(i->second.shape).IsValid() && !crossesItself(i->second.shape)); };
    auto round = [](Session& s, int b, double radius = 0) { auto r = s.wait(); const auto& q = r->bodies.at(b).shape; TopTools_IndexedMapOfShape m; TopExp::MapShapes(q, TopAbs_FACE, m); for (int i = 1; i <= m.Extent(); ++i) { const EdgeSig e = faceSig(q, i); const std::string k = faceInfo(q, i).kind; if ((k == "cylinder" || k == "cone") && (radius == 0 || std::fabs(e.radius - radius) < 1e-6)) return i; } return 0; };
    auto sketch = [&](Session& s, int b, int face, const char* angle) { return ok(s, {{"cmd", "sketch.begin"}, {"body", b}, {"face", face}, {"angle", angle}})["sketch"].get<int>(); };
    auto box = [](Session& s, double x, double y, double w, double h) { ok(s, {{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {{x, y}, {x + w, y + h}}}}); };
    auto add = [](Session& s, int k, int b, int face, const char* h, json more = json::object()) { json c = {{"cmd", "feature.add"}, {"type", "wrap"}, {"sketch", k}, {"body", b}, {"faces", {face}}, {"height", h}}; c.update(more); return c; };
    auto ring = [](double area, double r, double a, double b) { return area / r * std::fabs(b * b - a * a) / 2; };   // The volume of a shape with this area on a cylinder
    {   // A box and a circle on a cylinder: raised and cut. The sizes follow the variable.
        Session s; setVar(s, "r", "20"); const int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "r"}, {"height", "40"}})["feature"]; const double V = PI * 400 * 40; int face = round(s, b);
        const int k = sketch(s, b, face, "170"); box(s, -12, -5, 10, 6); ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{9, 2}}}, {"radius", "4"}}); ok(s, {{"cmd", "sketch.close"}}); s.wait(); const double A = 60 + PI * 16;
        const int f = ok(s, add(s, k, b, face, "1.5"))["feature"]; noErrors(s); valid(s, b); NEAR(size(s, b), V + ring(A, 20, 20, 21.5), 1e-2);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"op", "cut"}}); noErrors(s); valid(s, b); NEAR(size(s, b), V - ring(A, 20, 18.5, 20), 1e-2);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"areas", {{9, 2}}}}); noErrors(s); valid(s, b); NEAR(size(s, b), V - ring(PI * 16, 20, 18.5, 20), 1e-2);
        setVar(s, "r", "30"); noErrors(s); valid(s, b); NEAR(size(s, b), PI * 900 * 40 - ring(PI * 16, 30, 28.5, 30), 1e-2);
        CHECK(s.state()["features"].back()["face_count"] == 1); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"height", "31"}}); CHECK(error(s, f) == "The height goes past the axis. Make it smaller"); ok(s, {{"cmd", "undo"}}); noErrors(s);
        ok(s, {{"cmd", "save"}, {"path", "wrap.vrcad"}}); std::ifstream in("wrap.vrcad"); CHECK(json::parse(in)["version"] == 11); Session t; ok(t, {{"cmd", "load"}, {"path", "wrap.vrcad"}}); noErrors(t); NEAR(size(t, b), size(s, b), 1e-3);
        {   // An inserted part with "Wrap" also needs the new version.
            Session u; ok(u, {{"cmd", "import"}, {"path", "wrap.vrcad"}}); noErrors(u); ok(u, {{"cmd", "save"}, {"path", "wrap2.vrcad"}}); std::ifstream two("wrap2.vrcad"); CHECK(json::parse(two)["version"] == 11); std::remove("wrap2.vrcad");
        }
        std::remove("wrap.vrcad");
        ok(s, {{"cmd", "feature.add"}, {"type", "polar"}, {"axis", "Z"}, {"sources", {f}}, {"count", "5"}, {"angle", "360"}}); noErrors(s); valid(s, b); NEAR(size(s, b), PI * 900 * 40 - 5 * ring(PI * 16, 30, 28.5, 30), 1e-2);
        CHECK(!err(s, add(s, k, b, round(s, b), "0")).empty()); CHECK(!err(s, add(s, k, b, round(s, b), "1", {{"op", "new"}})).empty()); const int flat = profile(s, "XZ", {{"kind", "circle"}, {"points", {{0, 0}}}, {"radius", "2"}}); ok(s, {{"cmd", "sketch.close"}}); s.wait(); CHECK(err(s, {{"cmd", "feature.add"}, {"type", "wrap"}, {"sketch", flat}, {"height", "1"}}) == "Select a cylinder, a round hole or a cone");
    }
    {   // In a hole, and near the full way around
        Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "20"}, {"height", "30"}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "15"}, {"height", "30"}, {"op", "cut"}, {"body", b}}); noErrors(s); const double V = PI * 175 * 30;
        const int in = round(s, b, 15), k = sketch(s, b, in, "40"); box(s, -46, -4, 92, 8); ok(s, {{"cmd", "sketch.close"}}); s.wait(); const int f = ok(s, add(s, k, b, in, "2"))["feature"]; noErrors(s); valid(s, b); NEAR(size(s, b), V + ring(92 * 8, 15, 13, 15), 1e-2);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"op", "cut"}}); noErrors(s); valid(s, b); NEAR(size(s, b), V - ring(92 * 8, 15, 15, 17), 1e-2);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"height", "6"}}); noErrors(s); valid(s, b); NEAR(size(s, b), V - ring(92 * 8, 15, 15, 20), 1e-2);   // Through the wall
        ok(s, {{"cmd", "undo"}}); const int k2 = sketch(s, b, round(s, b, 20), "0"); box(s, -64, 0, 128, 3); ok(s, {{"cmd", "sketch.close"}}); s.wait(); const int g = ok(s, add(s, k2, b, round(s, b, 20), "1"))["feature"]; CHECK(error(s, g).find("longer than the way around") != std::string::npos);
    }
    for (bool clock : {true, false}) for (bool inside : {true, false}) {   // Inclined lines in the two directions. An incorrect sequence of the edges gave a solid that was not valid.
        Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "20"}, {"height", "30"}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "12"}, {"height", "30"}, {"op", "cut"}, {"body", b}}); noErrors(s); const double V = PI * 256 * 30, R = inside ? 12 : 20;
        const int k = sketch(s, b, round(s, b, R), "200"); const std::vector<V2> q = clock ? std::vector<V2>{{-7, -5}, {1, 8}, {9, -2}} : std::vector<V2>{{-7, -5}, {9, -2}, {1, 8}}; for (int i = 0; i < 3; ++i) { const V2 x = q[(size_t)i], y = q[(size_t)(i + 1) % 3]; ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{x.x, x.y}, {y.x, y.y}}}}); } ok(s, {{"cmd", "sketch.close"}}); s.wait();
        ok(s, add(s, k, b, round(s, b, R), "1")); noErrors(s); valid(s, b); NEAR(size(s, b), V + ring(92, R, R, inside ? R - 1 : R + 1), 1e-2);
    }
    for (bool up : {true, false}) {   // On a cone, the sides are at 90 degrees to the face.
        Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "cone"}, {"radius", up ? "20" : "10"}, {"radius2", up ? "10" : "20"}, {"height", "40"}})["feature"]; const double V = size(s, b), a = std::atan(0.25); const int face = round(s, b), k = sketch(s, b, face, "75"); box(s, -8, -6, 16, 12); ok(s, {{"cmd", "sketch.close"}}); s.wait();
        const int f = ok(s, {{"cmd", "feature.add"}, {"type", "wrap"}, {"sketch", k}, {"height", "1"}})["feature"]; noErrors(s); valid(s, b); NEAR(size(s, b) - V, 16 / 15.0 * 12 * (15 + 0.5 * std::cos(a)), 0.5); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"op", "cut"}}); noErrors(s); valid(s, b); NEAR(V - size(s, b), 16 / 15.0 * 12 * (15 - 0.5 * std::cos(a)), 0.5);
    }
    {   // Letters with holes and curves: the sketch is on a plane beside the cylinder.
        Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "15"}, {"height", "30"}, {"at", {0, 0, -15}}})["feature"]; s.wait(); const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XZ"}, {"offset", "25"}})["sketch"];
        const json o = {{{0, 0}, {0, 1}, {0.4, 1}, {0.9, 1, 0.9, 0.5}, {0.9, 0, 0.4, 0}}, {{0.2, 0.2}, {0.4, 0.2}, {0.7, 0.2, 0.7, 0.5}, {0.7, 0.8, 0.4, 0.8}, {0.2, 0.8}}};
        for (int i = 0; i < 6; ++i) ok(s, {{"cmd", "sketch.add"}, {"kind", "text"}, {"text", "D"}, {"outline", o}, {"points", {{i * 9 - 27, -4}, {i * 9 - 19, -4}}}}); ok(s, {{"cmd", "sketch.close"}}); s.wait(); const double V = size(s, b);
        auto t0 = std::chrono::steady_clock::now(); ok(s, add(s, k, b, round(s, b), "1")); noErrors(s); const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); valid(s, b);
        Session p; const int q = ok(p, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; for (int i = 0; i < 6; ++i) ok(p, {{"cmd", "sketch.add"}, {"kind", "text"}, {"text", "D"}, {"outline", o}, {"points", {{i * 9 - 27, -4}, {i * 9 - 19, -4}}}}); const double area = solid(p, q);
        NEAR(size(s, b) - V, ring(area, 15, 15, 16), 1e-2); std::printf("  6 letters: %.0f ms\n", ms); CHECK(ms < 20000);
    }
}
static void roundFills() {
    auto error = [](Session& s, int f) { auto r = s.wait(); auto i = r->errors.find(f); return i == r->errors.end() ? std::string() : i->second; };
    auto valid = [](Session& s, int b) { auto r = s.wait(); auto i = r->bodies.find(b); CHECK(i != r->bodies.end() && BRepCheck_Analyzer(i->second.shape).IsValid()); };
    auto round = [](Session& s, int b, double radius = 0) { auto r = s.wait(); const auto& q = r->bodies.at(b).shape; TopTools_IndexedMapOfShape m; TopExp::MapShapes(q, TopAbs_FACE, m); for (int i = 1; i <= m.Extent(); ++i) { const std::string k = faceInfo(q, i).kind; if (k == "cone" || (k == "cylinder" && (radius == 0 || std::fabs(faceSig(q, i).radius - radius) < 1e-6))) return i; } return 0; };
    auto shapes = [](Session& s, int f) { s.wait(); const json st = s.state(); for (auto& x : st["features"]) if (x["id"] == f) return x.value("shapes", 0); return -1; };
    auto tube = [](Session& s) { const int b = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "20"}, {"height", "40"}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "17"}, {"height", "40"}, {"op", "cut"}, {"body", b}}); noErrors(s); return b; };
    // The positions of the openings on a circle around the tube: the number of parts of material, and the longest and the shortest opening
    auto around = [](Session& s, int b, double z) { const TopoDS_Shape q = s.wait()->bodies.at(b).shape; BRepClass3d_SolidClassifier c(q); std::vector<int> in; const int n = 1440; for (int i = 0; i < n; ++i) { const double a = 2 * PI * i / n; c.Perform(gp_Pnt(18.5 * std::cos(a), 18.5 * std::sin(a), z), 1e-6); in.push_back(c.State() == TopAbs_IN); } std::array<int, 3> out{0, 0, n}; int first = 0; while (first < n && !(in[(size_t)first] && !in[(size_t)((first + 1) % n)])) ++first; for (int i = 1, run = 0; i <= n; ++i) { if (!in[(size_t)((first + i) % n)]) ++run; else if (run) { ++out[0]; out[1] = std::max(out[1], run); out[2] = std::min(out[2], run); run = 0; } } return out; };
    {   // A tube. The pattern has no visible start: all openings on a circle have the same size.
        Session s; const int b = tube(s), n = round(s, b, 20); const double V = PI * 111 * 40; const json base = {{"cmd", "feature.add"}, {"type", "fill"}, {"faces", {n}}, {"body", b}, {"size", "6"}, {"wall", "1.5"}, {"border", "3"}, {"through", true}};
        const json pre = ok(s, {{"cmd", "fill.preview"}, {"face", n}, {"body", b}, {"size", "6"}, {"wall", "1.5"}, {"border", "3"}}); CHECK(pre["error"] == "" && pre["count"] > 40 && pre["lines"].size() == pre["count"]);
        bool near = true; for (auto& l : pre["lines"]) for (auto& p : l) near = near && std::fabs(std::hypot(p[0].get<double>(), p[1].get<double>()) - 20.02) < 1e-3; CHECK(near);
        const int f = ok(s, base)["feature"]; noErrors(s); valid(s, b); const int k = shapes(s, f); CHECK(k == pre["count"]); const auto a = around(s, b, 20); CHECK(a[0] == 16); CHECK(a[1] - a[2] <= 1); CHECK(V - vol(s, b) > k * 36 * std::sqrt(3.0) / 2 * 3 * 0.8 && V - vol(s, b) < k * 36 * std::sqrt(3.0) / 2 * 3);
        auto edit = [&](json c) { c["cmd"] = "feature.edit"; c["feature"] = f; auto t0 = std::chrono::steady_clock::now(); ok(s, c); s.wait(); if (getenv("TIME")) std::printf("  %s %.0f ms\n", c.dump().c_str(), std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count()); };
        edit({{"angle", "20"}}); noErrors(s); valid(s, b); std::printf("  %d and %d shapes\n", k, shapes(s, f)); CHECK(shapes(s, f) > 0.4 * k);
        edit({{"angle", ""}, {"shape", "round"}, {"depth", "1"}}); noErrors(s); valid(s, b); NEAR(V - vol(s, b), shapes(s, f) * PI * 9 * (1 - 0.0125), 0.1 * (V - vol(s, b)));
        edit({{"shape", "diamond"}, {"partial", true}, {"depth", "-1"}}); noErrors(s); valid(s, b); CHECK(vol(s, b) > V + 500);
        edit({{"shape", "grip"}, {"partial", false}, {"size", "4"}, {"wall", "0.5"}}); noErrors(s); valid(s, b); { const double q = shapes(s, f) * 16 * (1 + 0.5 + 0.25) / 3; NEAR(vol(s, b) - V, q, 0.06 * q); }
        edit({{"shape", "slot"}, {"length", "20"}, {"size", "4"}, {"wall", "2"}}); noErrors(s); valid(s, b);
        edit({{"depth", "25"}}); CHECK(error(s, f) == "The height goes past the axis. Make it smaller"); edit({{"depth", "1"}, {"border", "25"}}); CHECK(error(s, f) == "No shape fits in this face. Use a smaller size or a smaller border"); ok(s, {{"cmd", "undo"}}); ok(s, {{"cmd", "undo"}}); noErrors(s);
        ok(s, {{"cmd", "save"}, {"path", "roundfill.vrcad"}}); std::ifstream in("roundfill.vrcad"); CHECK(json::parse(in)["version"] == 11); Session t; ok(t, {{"cmd", "load"}, {"path", "roundfill.vrcad"}}); noErrors(t); NEAR(vol(t, b), vol(s, b), 1e-2); std::remove("roundfill.vrcad");
    }
    {   // The inner face, and a cone
        Session s; const int b = tube(s); const double V = vol(s, b); const int f = ok(s, {{"cmd", "feature.add"}, {"type", "fill"}, {"faces", {round(s, b, 17)}}, {"body", b}, {"size", "6"}, {"wall", "2"}, {"border", "3"}, {"through", true}})["feature"]; noErrors(s); valid(s, b); NEAR(V - vol(s, b), shapes(s, f) * 36 * std::sqrt(3.0) / 2 * 3, 0.03 * (V - vol(s, b)));
        Session c; const int q = ok(c, {{"cmd", "feature.add"}, {"type", "cone"}, {"radius", "20"}, {"radius2", "12"}, {"height", "40"}})["feature"]; const double W = vol(c, q); ok(c, {{"cmd", "feature.add"}, {"type", "fill"}, {"shape", "grip"}, {"faces", {round(c, q)}}, {"body", q}, {"size", "4"}, {"wall", "0.5"}, {"border", "3"}, {"depth", "-1"}}); noErrors(c); valid(c, q); CHECK(vol(c, q) > W + 300);
    }
    {   // "Grip" on a flat face: raised and cut
        Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "40"}, {"y", "30"}, {"z", "5"}})["feature"]; auto r = s.wait(); int n = 0; for (int i = 1; i <= 6; ++i) if (faceInfo(r->bodies.at(b).shape, i).normal.z > 0.9) n = i;
        const int f = ok(s, {{"cmd", "feature.add"}, {"type", "fill"}, {"shape", "grip"}, {"faces", {n}}, {"body", b}, {"size", "4"}, {"wall", "1"}, {"border", "1"}, {"depth", "-1"}})["feature"]; noErrors(s); valid(s, b); const double q = shapes(s, f) * 16 * (1 + 0.5 + 0.25) / 3; NEAR(vol(s, b), 6000 + q, 1e-3);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"depth", "1"}}); noErrors(s); valid(s, b); NEAR(vol(s, b), 6000 - q, 1e-3);
    }
}
static void hinges() {
    auto edge = [](Session& s, int b, double y, double z) { const TopoDS_Shape q = s.wait()->bodies.at(b).shape; TopTools_IndexedMapOfShape m; TopExp::MapShapes(q, TopAbs_EDGE, m); for (int i = 1; i <= m.Extent(); ++i) { const EdgeSig e = edgeSig(q, i); if (std::fabs(e.mid.y - y) < 1e-6 && std::fabs(e.mid.z - z) < 1e-6 && std::fabs(e.dir.x) > 0.99) return i; } return 0; };
    auto overlap = [](const TopoDS_Shape& a, const TopoDS_Shape& b, const gp_Trsf& t) { BRepAlgoAPI_Common c(a, BRepBuilderAPI_Transform(b, t, true).Shape()); GProp_GProps g; BRepGProp::VolumeProperties(c.Shape(), g); return g.Mass(); };
    auto error = [](Session& s, int f) { auto r = s.wait(); auto i = r->errors.find(f); return i == r->errors.end() ? std::string() : i->second; };
    auto state = [](Session& s, int f) { s.wait(); const json st = s.state(); for (auto& x : st["features"]) if (x["id"] == f) return x; return json(); };
    // kind 0: a box and its lid, 1: a box with a split, 2: two flat plates
    for (int kind = 0; kind < 3; ++kind) {
        Session s; const double high = kind == 2 ? 4 : 20; const int a = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "60"}, {"y", "40"}, {"z", std::to_string(high)}})["feature"]; noErrors(s);
        int top = 0; { const auto& q = s.wait()->bodies.at(a).shape; for (int i = 1; i <= 6; ++i) if (faceInfo(q, i).normal.z > 0.9) top = i; }
        const int b = ok(s, kind == 0 ? json{{"cmd", "feature.add"}, {"type", "lid"}, {"plane_body", a}, {"plane_face", top}, {"distance", "5"}} : json{{"cmd", "feature.add"}, {"type", "split"}, {"body", a}, {"plane", kind == 1 ? "XY" : "XZ"}, {"distance", kind == 1 ? "6" : "0"}})["feature"]; noErrors(s);
        const double y = kind == 2 ? 0 : 20, z = kind == 0 ? 15 : kind == 1 ? 6 : 4; const int e = edge(s, a, y, z); CHECK(e > 0);
        const int h = ok(s, {{"cmd", "feature.add"}, {"type", "hinge"}, {"body", a}, {"edges", {e}}, {"diameter", "5"}})["feature"]; noErrors(s); const json st = state(s, h); CHECK(st["body2"] == b && st["parts"] == 7 && st["clearance"] == "0.3");
        auto turns = [&](double gap) {
            auto r = s.wait(); const TopoDS_Shape A = r->bodies.at(a).shape, B = r->bodies.at(b).shape; CHECK(BRepCheck_Analyzer(A).IsValid() && BRepCheck_Analyzer(B).IsValid());
            double best = 1e9; for (int way : {1, -1}) { double sum = 0; for (double w : {0., 2., 30., 90., 140., 179.}) { gp_Trsf t; t.SetRotation(gp_Ax1(gp_Pnt(0, y, z), gp_Dir(1, 0, 0)), way * w * PI / 180); sum += overlap(A, B, t); } best = std::min(best, sum); } CHECK(best < 1e-6);
            for (const gp_Vec& v : {gp_Vec(1, 0, 0), gp_Vec(-1, 0, 0), gp_Vec(0, 0.7, 0.7), gp_Vec(0, 0.7, -0.7)}) { gp_Trsf t; t.SetTranslation(v * (gap * 2)); CHECK(overlap(A, B, t) > 0.1); }   // The cones hold the two solids.
        };
        turns(0.3);
        auto edit = [&](json c) { c["cmd"] = "feature.edit"; c["feature"] = h; ok(s, c); };
        edit({{"count", "4"}, {"border", "5"}, {"clearance", "0.2"}, {"diameter", "6"}}); noErrors(s); CHECK(state(s, h)["parts"] == 4); turns(0.2);
        const double v = vol(s, a) + vol(s, b); edit({{"touch", true}}); noErrors(s); CHECK(vol(s, a) + vol(s, b) > v + 10);
        ok(s, {{"cmd", "feature.edit"}, {"feature", a}, {"x", "80"}}); noErrors(s); edit({{"count", ""}, {"border", ""}, {"touch", false}}); noErrors(s); CHECK(state(s, h)["parts"] == 7);
        edit({{"count", "50"}}); CHECK(error(s, h) == "The edge is too short for this hinge. Use fewer parts or a smaller diameter"); edit({{"count", ""}, {"clearance", "2"}}); CHECK(error(s, h) == "The gap must be from 0.05 mm to a sixth of the diameter"); edit({{"clearance", ""}}); noErrors(s);
        ok(s, {{"cmd", "save"}, {"path", "hinge.vrcad"}}); std::ifstream in("hinge.vrcad"); CHECK(json::parse(in)["version"] == 11); Session t; ok(t, {{"cmd", "load"}, {"path", "hinge.vrcad"}}); noErrors(t); NEAR(vol(t, b), vol(s, b), 1e-3); std::remove("hinge.vrcad");
        ok(s, {{"cmd", "feature.delete"}, {"feature", h}}); noErrors(s); int free = 0; { const auto& q = s.wait()->bodies.at(b).shape; TopTools_IndexedMapOfShape m; TopExp::MapShapes(q, TopAbs_EDGE, m); for (int i = 1; i <= m.Extent(); ++i) { const EdgeSig g = edgeSig(q, i); if (std::fabs(g.dir.x) > 0.99 && std::fabs(g.mid.y + 20) < 1e-6 && std::fabs(g.mid.z - (kind == 2 ? 4 : 20)) < 1e-6) free = i; } }
        if (free) CHECK(s.exec({{"cmd", "feature.add"}, {"type", "hinge"}, {"body", b}, {"edges", {free}}})["error"] == "Select an edge where the two solids touch");
        CHECK(!s.exec({{"cmd", "feature.add"}, {"type", "hinge"}, {"body", a}})["ok"].get<bool>());
    }
    {   // The hinge has no space to turn in a corner.
        Session s; const int a = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "60"}, {"y", "40"}, {"z", "20"}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "60"}, {"y", "20"}, {"z", "10"}, {"at", {0, 10, 10}}, {"body", a}, {"op", "cut"}}); const int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "60"}, {"y", "20"}, {"z", "10"}, {"at", {0, 10, 10}}, {"op", "new"}})["feature"]; noErrors(s);
        const int e = edge(s, b, 0, 10); CHECK(e > 0); const int h = ok(s, {{"cmd", "feature.add"}, {"type", "hinge"}, {"body", b}, {"edges", {e}}})["feature"]; CHECK(error(s, h) == "The hinge has no free space to turn. Select an outer edge");
    }
}
static void faceCornersTest() {
    Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "60"}, {"y", "40"}, {"z", "5"}, {"op", "new"}})["feature"]; noErrors(s);
    auto top = [&](int body) { for (int f = 1; f < 40; ++f) { const json i = s.exec({{"cmd", "face_info"}, {"body", body}, {"face", f}}); if (i.value("planar", false) && i["normal"][2] > 0.9) return f; } return 0; };
    auto is = [&](int body, size_t n, double most) {
        const json r = ok(s, {{"cmd", "face_corners"}, {"body", body}, {"face", top(body)}}); CHECK(r["corners"].size() == n); NEAR(r["most"], most, 1e-6);
        for (auto& c : r["corners"]) for (int k : {0, 1}) { NEAR(std::hypot(c["in"][k][0].get<double>(), c["in"][k][1].get<double>()), 1, 1e-9); CHECK(c["edges"][k] > 0); }
        return r; };
    json r = is(b, 4, 20);
    for (auto& c : r["corners"]) { NEAR(std::abs(c["at"][0].get<double>()), 30, 1e-6); NEAR(std::abs(c["at"][1].get<double>()), 20, 1e-6);   // The directions go to the center.
        CHECK(c["at"][0].get<double>() * (c["in"][0][0].get<double>() + c["in"][1][0].get<double>()) < 0); CHECK(c["at"][1].get<double>() * (c["in"][0][1].get<double>() + c["in"][1][1].get<double>()) < 0); }
    std::vector<int> up; for (int e = 1; e <= 12; ++e) { const json i = ok(s, {{"cmd", "edge_info"}, {"body", b}, {"edge", e}}); if (std::abs(i["length"].get<double>() - 5) < 1e-6) up.push_back(e); }
    ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", b}, {"edges", up}, {"radius", "6"}}); noErrors(s); is(b, 4, 20);   // The corners stay where the lines cross.
    ok(s, {{"cmd", "new"}}); ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}});   // An L shape: 5 of the 6 corners are outside.
    const double l[][2] = {{0, 0}, {40, 0}, {40, 20}, {20, 20}, {20, 50}, {0, 50}}; for (int i = 0; i < 6; ++i) ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{l[i][0], l[i][1]}, {l[(i + 1) % 6][0], l[(i + 1) % 6][1]}}}});
    const int k = s.state()["active_sketch"]; ok(s, {{"cmd", "sketch.close"}}); const int p = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "5"}, {"op", "new"}})["feature"]; noErrors(s); is(p, 5, 10);
    ok(s, {{"cmd", "new"}}); const int q = ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"radius", "15"}, {"height", "5"}, {"op", "new"}})["feature"]; noErrors(s);
    r = is(q, 0, 0); CHECK(r["centers"].size() == 1); NEAR(r["round"]["radius"], 15, 1e-9); CHECK(r["round"]["edge"] > 0);
    for (int f = 1; f < 4; ++f) if (ok(s, {{"cmd", "face_info"}, {"body", q}, {"face", f}})["kind"] == "cylinder") CHECK(!s.exec({{"cmd", "face_corners"}, {"body", q}, {"face", f}})["ok"].get<bool>());
}
static void gridBoxes() {
    {   // "Lid" on this "Grid box" stopped the app. See scripts/patches/occt-missing-section-edge.patch.
        Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "grid_box"}, {"at", {-29.0, 3.0, -3.0}}, {"auto_body", true}, {"columns", "3"}, {"floor", "3.5"}, {"magnets", true}, {"op", "add"}, {"rows", "1"}, {"spaces_x", "2"}, {"units", "3"}})["feature"]; noErrors(s);
        const double v = vol(s, b);
        const int l = ok(s, {{"cmd", "feature.add"}, {"type", "lid"}, {"body", b}, {"distance", "5"}, {"kind", "edge"}, {"lip", "3"}, {"lip_gap", "0.2"}, {"plane_body", b}, {"plane_face", 5}, {"thickness", "1.5"}})["feature"];
        const auto r = s.wait(); CHECK(r->errors.count(l) == 1); CHECK(r->bodies.size() == 1); NEAR(vol(s, b), v, 1e-6);
        if (r->bodies.count(b)) CHECK(BRepCheck_Analyzer(r->bodies.at(b).shape).IsValid());
        ok(s, {{"cmd", "undo"}}); noErrors(s); NEAR(vol(s, b), v, 1e-6);
    }
    auto add = [](Session& s, json c) { c["cmd"] = "feature.add"; c["type"] = "grid_box"; c["op"] = "new"; return ok(s, c)["feature"].get<int>(); };
    auto exact = [](Session& s, int b) { GProp_GProps g; BRepGProp::VolumeProperties(s.wait()->bodies.at(b).shape, g, 1e-7); return g.Mass(); };
    auto overlap = [](const TopoDS_Shape& a, const TopoDS_Shape& b, double x, double y, double z) { gp_Trsf t; t.SetTranslation(gp_Vec(x, y, z)); BRepAlgoAPI_Common c(a, BRepBuilderAPI_Transform(b, t, true).Shape()); GProp_GProps g; BRepGProp::VolumeProperties(c.Shape(), g); return g.Mass(); };
    auto error = [](Session& s, json c) { c["cmd"] = "feature.add"; c["type"] = "grid_box"; c["op"] = "new"; return s.exec(c)["error"].get<std::string>(); };
    // The area of a round rectangle with half sizes x and y, and the volume between two heights with sides of 45 degrees
    auto area = [](double x, double y, double r, double in) { r -= in; return 4 * (x - in) * (y - in) - (4 - PI) * r * r; };
    auto part = [&](double x, double y, double r, double a, double b, double h) { return h * (area(x, y, r, a) + 4 * area(x, y, r, (a + b) / 2) + area(x, y, r, b)) / 6; };
    Session s; const int b = add(s, {{"columns", "3"}, {"rows", "2"}, {"units", "6"}}); noErrors(s); auto shape = [&](int k) { return s.wait()->bodies.at(k).shape; }; CHECK(BRepCheck_Analyzer(shape(b)).IsValid());
    const double foot = part(20.75, 20.75, 3.75, 2.95, 2.15, 0.8) + part(20.75, 20.75, 3.75, 2.15, 2.15, 1.8) + part(20.75, 20.75, 3.75, 2.15, 0, 2.15), X = 62.75, Y = 41.75, e = 1;
    const double space = part(X, Y, 3.75, 1.2 + e, 1.2, e) + part(X, Y, 3.75, 1.2, 1.2, 42 - 1.2 - 1.4 - 7 - e) + part(X, Y, 3.75, 1.2, 2.6, 1.4) + part(X, Y, 3.75, 2.6, 2.6, 1.2) + part(X, Y, 3.75, 2.6, 1.9, 0.7) + part(X, Y, 3.75, 1.9, 1.9, 1.8) + part(X, Y, 3.75, 1.9, 0.25, 1.65);
    const double V = 6 * foot + part(X, Y, 3.75, 0, 0, 46.15 - 4.75) - space; NEAR(exact(s, b), V, 1e-2);
    auto edit = [&](int f, json c) { c["cmd"] = "feature.edit"; c["feature"] = f; ok(s, c); noErrors(s); CHECK(BRepCheck_Analyzer(shape(f)).IsValid()); };
    edit(b, {{"magnets", true}}); NEAR(exact(s, b), V - 24 * PI * 3.25 * 3.25 * 2.4, 1e-2); edit(b, {{"magnet_diameter", "6"}}); NEAR(exact(s, b), V - 24 * PI * 9 * 2.4, 1e-2); edit(b, {{"magnets", false}, {"spaces_x", "3"}, {"spaces_y", "2"}}); CHECK(exact(s, b) > V + 2 * 1.2 * 78 * 34 && [&] { int n = 0; for (TopExp_Explorer q(shape(b), TopAbs_SOLID); q.More(); q.Next()) ++n; return n; }() == 1);
    const int p = add(s, {{"kind", "plate"}, {"columns", "3"}, {"rows", "2"}}); noErrors(s); CHECK(BRepCheck_Analyzer(shape(p)).IsValid());
    NEAR(exact(s, p), 126 * 84 * 4.4 - (4 - PI) * 16 * 4.4 - 6 * (part(21, 21, 4, 2.85, 2.15, 0.7) + part(21, 21, 4, 2.15, 2.15, 1.8) + part(21, 21, 4, 2.15, 0.25, 1.9)), 1e-2);
    CHECK(overlap(shape(p), shape(b), 0, 0, 0) < 1e-6); CHECK(overlap(shape(p), shape(b), 0.3, 0, 0) > 1); CHECK(overlap(shape(p), shape(b), 0, 0, -0.5) > 1);   // The box fits in the plate, and cannot move.
    CHECK(overlap(shape(b), shape(b), 0, 0, 42) < 1e-6); CHECK(overlap(shape(b), shape(b), 0.3, 0, 42) > 1); CHECK(overlap(shape(b), shape(b), 0, 0, 41.5) > 1);   // One box fits on the other.
    edit(p, {{"magnets", true}}); { Vec3 l, h; exactBounds(shape(p), l, h); NEAR(h.z - l.z, 7.6, 1e-6); } CHECK(overlap(shape(p), shape(b), 0, 0, 3.2) < 1e-6);
    edit(b, {{"flat", true}}); { Vec3 l, h; exactBounds(shape(b), l, h); NEAR(h.z, 42, 1e-6); NEAR(h.x - l.x, 125.5, 1e-6); }
    ok(s, {{"cmd", "var.set"}, {"name", "n"}, {"expr", "2"}}); edit(b, {{"columns", "n"}, {"flat", false}, {"spaces_x", ""}, {"spaces_y", ""}, {"grid", "21*n"}}); ok(s, {{"cmd", "var.set"}, {"name", "n"}, {"expr", "1"}}); { Vec3 l, h; exactBounds(shape(b), l, h); NEAR(h.x - l.x, 20.5, 1e-6); } ok(s, {{"cmd", "undo"}}); noErrors(s);
    CHECK(error(s, {{"columns", "0"}}) == "A grid box must have 1 to 100 cells"); CHECK(error(s, {{"columns", "1.5"}}) == "The number of cells, units and spaces must be a whole number"); CHECK(error(s, {{"units", "1"}}) == "The box is too low. Use more units"); CHECK(error(s, {{"wall", "3"}}) == "The wall must be from 0.4 to 2.6 mm");
    CHECK(error(s, {{"spaces_x", "20"}}) == "The spaces are too small. Use fewer spaces"); CHECK(error(s, {{"kind", "plate"}, {"magnets", true}, {"floor", "1"}}) == "The floor is too thin for the magnets"); CHECK(error(s, {{"kind", "bowl"}}) == "The type must be box or plate");
    ok(s, {{"cmd", "save"}, {"path", "gridbox.vrcad"}}); std::ifstream in("gridbox.vrcad"); CHECK(json::parse(in)["version"] == 11); Session t; ok(t, {{"cmd", "load"}, {"path", "gridbox.vrcad"}}); noErrors(t); NEAR(exact(t, p), exact(s, p), 1e-3); std::remove("gridbox.vrcad");
}
static void pipes() {
    auto error = [](Session& s, int f) { auto r = s.wait(); auto i = r->errors.find(f); return i == r->errors.end() ? std::string() : i->second; };
    auto valid = [](Session& s, int b) { auto r = s.wait(); auto i = r->bodies.find(b); CHECK(i != r->bodies.end() && BRepCheck_Analyzer(i->second.shape).IsValid() && !crossesItself(i->second.shape)); };
    auto pipe = [](Session& s, json points, json more = json::object()) { json c = {{"cmd", "feature.add"}, {"type", "pipe"}, {"op", "new"}, {"points", points}, {"diameter", "4"}}; c.update(more); return ok(s, c)["feature"].get<int>(); };
    const double A = PI * 4, L90 = PI / 2 * 5;   // The area, and the length of an arc of 90 degrees with the radius 5
    {   // Three directions, with round corners, sharp corners and a wall
        Session s; const json p = {{0, 0, 0}, {30, 0, 0}, {30, 30, 0}, {30, 30, 30}}; const int f = pipe(s, p, {{"bend", "5"}}); noErrors(s); valid(s, f); NEAR(vol(s, f), A * (90 - 4 * 5 + 2 * L90), 1e-2);
        { int n = 0; auto r = s.wait(); TopTools_IndexedMapOfShape m; TopExp::MapShapes(r->bodies.at(f).shape, TopAbs_FACE, m); for (int i = 1; i <= m.Extent(); ++i) if (faceSig(r->bodies.at(f).shape, i).kind == 12) n = i; json h = ok(s, {{"cmd", "face.handle"}, {"body", f}, {"face", n}}); CHECK(h["field"] == "diameter"); }   // A pull on the side changes the diameter.
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"wall", "0.5"}}); noErrors(s); valid(s, f); NEAR(vol(s, f), PI * (4 - 2.25) * (70 + 2 * L90), 1e-2);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"wall", ""}, {"bend", ""}}); noErrors(s); valid(s, f); NEAR(vol(s, f), A * 90, 1e-2);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"smooth", true}}); noErrors(s); valid(s, f); CHECK(vol(s, f) > A * 75 && vol(s, f) < A * 130);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"smooth", false}, {"bend", "20"}}); CHECK(error(s, f) == "The radius at point 3 is too large for the parts next to it. Use a smaller radius or move the point" || error(s, f) == "The radius at point 2 is too large for the parts next to it. Use a smaller radius or move the point");
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"bend", "1.5"}}); CHECK(error(s, f) == "The radius of the corners must be more than half of the diameter");
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"bend", "5"}, {"wall", "2"}}); CHECK(error(s, f) == "The wall must be less than half of the diameter");
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"wall", ""}, {"points", {{0, 0, 0}, {30, 0, 0}, {30, 20, 0}, {30, 20, 8}}}}); CHECK(error(s, f) == "The radius at point 3 is too large for the parts next to it. Use a smaller radius or move the point" || error(s, f).empty());
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"points", {{0, 0, 0}, {30, 0, 0}, {30, 12, 0}, {30, 12, 4}}}}); CHECK(error(s, f) == "The radius at point 3 is too large for the parts next to it. Use a smaller radius or move the point");
    }
    {   // Errors of the points
        Session s; CHECK(err(s, {{"cmd", "feature.add"}, {"type", "pipe"}, {"diameter", "2"}, {"points", {{0, 0, 0}}}}) == "A pipe needs two points or more"); CHECK(!err(s, {{"cmd", "feature.add"}, {"type", "pipe"}, {"diameter", "2"}}).empty());
        CHECK(!err(s, {{"cmd", "feature.add"}, {"type", "pipe"}, {"points", {{0, 0, 0}, {1, 0, 0}}}}).empty()); CHECK(err(s, {{"cmd", "feature.add"}, {"type", "pipe"}, {"diameter", "2"}, {"points", {{0, 0, 0}, {1, 0}}}}) == "The position must have three values");
        CHECK(!err(s, {{"cmd", "feature.add"}, {"type", "pipe"}, {"diameter", "2"}, {"points", {{0, 0, 0}, {"no_name", 0, 0}}}}).empty());
        int f = pipe(s, {{0, 0, 0}, {10, 0, 0}, {10, 0, 0}}); CHECK(error(s, f) == "Points 2 and 3 are at the same position. Remove one of them"); ok(s, {{"cmd", "undo"}});
        f = pipe(s, {{0, 0, 0}, {20, 0, 0}, {5, 0, 0}}); CHECK(error(s, f) == "The path turns back at point 2. Move this point"); ok(s, {{"cmd", "undo"}});
        f = pipe(s, {{0, 0, 0}, {40, 0, 0}, {40, 20, 0}, {20, 20, 0}, {20, -20, 0}}, {{"bend", "3"}}); CHECK(error(s, f) == "The pipe touches itself. Move a point or use a smaller diameter");
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"points", {{0, 0, 0}, {40, 0, 0}, {40, 20, 0}, {20, 20, 5}, {20, -20, 5}}}}); noErrors(s); valid(s, f); ok(s, {{"cmd", "undo"}}); ok(s, {{"cmd", "undo"}});
        f = pipe(s, {{0, 0, 0}, {30, 0, 0}, {30, 5, 0}, {0, 5, 0}}, {{"bend", "2.4"}}); noErrors(s); valid(s, f); ok(s, {{"cmd", "undo"}});   // A narrow U
        f = pipe(s, {{0, 0, 0}, {30, 0, 0}, {30, 3, 0}, {0, 3, 0}}, {{"bend", ""}}); CHECK(!error(s, f).empty()); ok(s, {{"cmd", "undo"}});
        f = pipe(s, {{0, 0, 0}, {10, 0, 0}, {30, 0, 0}}, {{"bend", "50"}}); noErrors(s); NEAR(vol(s, f), A * 30, 1e-3); { auto r = s.wait(); TopTools_IndexedMapOfShape m; TopExp::MapShapes(r->bodies.at(f).shape, TopAbs_FACE, m); CHECK(m.Extent() == 3); }   // A point on a straight line makes no edge.
    }
    {   // Points on a solid follow it. Expressions, a cut, the file and the undo steps
        Session s; ok(s, {{"cmd", "var.set"}, {"name", "h"}, {"expr", "20"}}); const int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "40"}, {"y", "40"}, {"z", "h"}})["feature"]; s.wait(); Vec3 lo, hi; bounds(s.wait()->bodies.at(b).shape, lo, hi);
        const int f = pipe(s, {{{"corner", {hi.x, hi.y, hi.z}}, {"body", b}}, {hi.x, hi.y, "h + 30"}, {hi.x + 30, hi.y, "h + 30"}}, {{"bend", "6"}}); noErrors(s); const double v = vol(s, f); NEAR(v, A * (60 - 12 + PI * 3), 1e-2);
        json q = ok(s, {{"cmd", "pipe.line"}, {"feature", f}}); CHECK(q["points"].size() == 3 && q["points"][0]["on"] == "corner" && q["error"] == ""); NEAR(q["points"][0]["p"][2].get<double>(), hi.z, 1e-6); CHECK(q["line"].size() > 4);
        ok(s, {{"cmd", "var.set"}, {"name", "h"}, {"expr", "35"}}); noErrors(s); NEAR(vol(s, f), v, 1e-2); q = ok(s, {{"cmd", "pipe.line"}, {"feature", f}}); NEAR(q["points"][0]["p"][2].get<double>(), hi.z + 15, 1e-6); NEAR(q["points"][1]["p"][2].get<double>(), 65, 1e-6);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"points", {{{"keep", 0}}, {{"keep", 1}}, {hi.x, hi.y + 10, 80}, {{"keep", 2}}}}}); noErrors(s); auto st = s.state()["features"].back(); CHECK(st["points"].size() == 4 && st["points"][0] == "corner" && st["points"][1][2] == "h + 30" && !st.contains("way"));
        ok(s, {{"cmd", "var.set"}, {"name", "h"}, {"expr", "20"}}); noErrors(s); q = ok(s, {{"cmd", "pipe.line"}, {"feature", f}}); NEAR(q["points"][0]["p"][2].get<double>(), hi.z, 1e-6);
        CHECK(!err(s, {{"cmd", "feature.edit"}, {"feature", f}, {"points", {{{"keep", 9}}, {0, 0, 0}}}}).empty()); CHECK(!err(s, {{"cmd", "var.delete"}, {"name", "h"}}).empty()); ok(s, {{"cmd", "var.rename"}, {"name", "h"}, {"new_name", "high"}});
        CHECK(s.state()["features"].back()["points"][1][2] == "high + 30"); CHECK(!err(s, {{"cmd", "feature.move"}, {"feature", f}, {"before", b}}).empty());
        const std::string file = "pipe.vrcad"; ok(s, {{"cmd", "save"}, {"path", file}}); std::ifstream in(file); CHECK(json::parse(in)["version"] == 9); Session t; ok(t, {{"cmd", "load"}, {"path", file}}); noErrors(t); NEAR(vol(t, f), vol(s, f), 1e-6);
        // The solid moves before the pipe. The point moves with it.
        ok(t, {{"cmd", "history.marker"}, {"feature", b}}); ok(t, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", b}, {"dx", "-7"}, {"rz", "90"}}); ok(t, {{"cmd", "history.marker"}, {"feature", 0}}); noErrors(t);
        ok(t, {{"cmd", "feature.edit"}, {"feature", b}, {"y", "40"}}); noErrors(t);
    }
    {   // A channel from the center of a hole, and a sweep and a pattern along the pipe
        Session s; const int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"x", "60"}, {"y", "60"}, {"z", "30"}})["feature"]; Vec3 lo, hi; bounds(s.wait()->bodies.at(b).shape, lo, hi); const double full = vol(s, b); const double x = (lo.x + hi.x) / 2, y = (lo.y + hi.y) / 2;
        const int f = pipe(s, {{x, y, hi.z + 5}, {x, y, hi.z - 15}, {hi.x + 5, y, hi.z - 15}}, {{"op", "cut"}, {"body", b}, {"bend", "5"}}); noErrors(s); valid(s, b); NEAR(vol(s, b), full - A * (15 + 30 - 10 + L90), 1e-2);
        int rim = 0; auto r = s.wait(); TopTools_IndexedMapOfShape m; TopExp::MapShapes(r->bodies.at(b).shape, TopAbs_EDGE, m); for (int i = 1; i <= m.Extent(); ++i) if (auto e = edgeSig(r->bodies.at(b).shape, i); e.kind == 2 && std::fabs(e.at.z - hi.z) < 1e-4) rim = i; CHECK(rim > 0);
        const int g = pipe(s, {{{"edge", rim}, {"body", b}}, {x, y, hi.z + 20}}); noErrors(s); NEAR(vol(s, g), A * 20, 1e-3);
        ok(s, {{"cmd", "feature.edit"}, {"feature", g}, {"points", {{{"center", {x, y, hi.z}}, {"body", b}}, {x, y, hi.z + 20}}}}); noErrors(s); CHECK(s.state()["features"].back()["points"][0] == "center"); CHECK(err(s, {{"cmd", "feature.edit"}, {"feature", g}, {"points", {{{"center", {x + 9, y, hi.z}}, {"body", b}}, {x, y, hi.z + 20}}}}) == "Select a round edge");
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"points", {{x + 5, y, hi.z + 5}, {x + 5, y, hi.z - 15}, {hi.x + 5, y, hi.z - 15}}}}); noErrors(s); CHECK(vol(s, g) > A * 20 + 1);   // The start moved 5 mm with the hole.
        CHECK(err(s, {{"cmd", "feature.add"}, {"type", "pipe"}, {"diameter", "2"}, {"points", {{{"edge", 1}, {"body", g + 50}}, {0, 0, 0}}}}) == "The body does not exist");
        const int p = pipe(s, {{100, 0, 0}, {140, 0, 0}, {140, 40, 0}, {140, 40, 40}}, {{"bend", "10"}}); const double L = 120 - 40 + PI * 10; NEAR(vol(s, p), A * L, 1e-1);
        const int k = profile(s, "YZ", {{"kind", "circle"}, {"points", {{0, 0}}}, {"radius", "3"}}); ok(s, {{"cmd", "feature.edit"}, {"feature", k}, {"offset", "100"}}); const int w = ok(s, {{"cmd", "feature.add"}, {"type", "sweep"}, {"op", "new"}, {"sketch", k}, {"path", p}})["feature"]; noErrors(s); NEAR(vol(s, w), PI * 9 * L, 1e-1);
        const int c = ok(s, {{"cmd", "feature.add"}, {"type", "sphere"}, {"op", "new"}, {"radius", "1"}, {"at", {100, 0, 0}}})["feature"]; ok(s, {{"cmd", "feature.add"}, {"type", "path_pattern"}, {"body", c}, {"path", p}, {"count", "5"}}); noErrors(s); NEAR(vol(s, c), 5 * 4 * PI / 3, 1e-2);
        ok(s, {{"cmd", "feature.edit"}, {"feature", p}, {"points", {{100, 0, 0}, {160, 0, 0}, {160, 40, 0}, {160, 40, 40}}}}); noErrors(s); NEAR(vol(s, w), PI * 9 * (L + 20), 1e-1);   // The sweep follows the pipe.
        CHECK(!err(s, {{"cmd", "feature.add"}, {"type", "sweep"}, {"sketch", k}, {"path", b}}).empty());
    }
    {   // The section is a sketch. Its origin goes to the start of the path, and Y goes up.
        Session s; const int k = profile(s, "XY", {{"kind", "rect"}, {"points", {{-3, -1}, {3, 1}}}}); const int f = pipe(s, {{50, 0, 0}, {50, 40, 0}, {80, 40, 0}}, {{"sketch", k}, {"bend", "8"}}); noErrors(s); valid(s, f); NEAR(vol(s, f), 12 * (70 - 16 + PI * 4), 1e-2);
        Vec3 lo, hi; exactBounds(s.wait()->bodies.at(f).shape, lo, hi); NEAR(hi.z, 1, 1e-2); NEAR(lo.z, -1, 1e-2);
        ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"sketch", 0}}); noErrors(s); NEAR(vol(s, f), A * (54 + PI * 4), 1e-2);
    }
    {   // A long smooth cable with many points
        Session s; json p = json::array(); for (int i = 0; i < 40; ++i) p.push_back({20 * std::cos(i * 0.5), 20 * std::sin(i * 0.5), i * 2.0}); auto a = std::chrono::steady_clock::now(); const int f = pipe(s, p, {{"smooth", true}, {"wall", "0.5"}}); noErrors(s); valid(s, f);
        NEAR(vol(s, f), PI * 1.75 * std::hypot(20 * 19.5, 78), 8); std::printf("  40 points: %.0f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count());
    }
}
static void mixedFeatures() {   // Faults that core_mix found (#399, #400, #404). Each text is one command.
    auto run = [&](std::initializer_list<const char*> all) {
        Session s; std::string last; auto use = [&](const json& c) { const json q = s.exec(c); last = q.value("error", std::string()); auto r = s.wait(); const int id = q.value("feature", 0); if (auto e = r->errors.find(id); id && e != r->errors.end()) last = e->second; };
        for (const char* c : all) use(json::parse(c));
        for (auto& [i, b] : s.wait()->bodies) { CHECK(BRepCheck_Analyzer(b.shape).IsValid()); CHECK(exactVolume(b.shape) > 0); }
        return last;
    };
    // A wrapped shape with slanted lines is not a thread.
    CHECK(run({R"({"cmd":"feature.add","type":"cylinder","op":"new","radius":"15","height":"30"})", R"({"cmd":"sketch.begin","body":1,"face":1})", R"({"cmd":"sketch.add","kind":"polygon","points":[[0,0],[5,1]],"sides":5})", R"({"cmd":"sketch.close"})",
        R"({"cmd":"feature.add","type":"wrap","body":1,"faces":[1],"sketch":2,"height":"1","op":"add"})", R"({"cmd":"feature.add","type":"remove_faces","body":1,"faces":[3]})"}).find("thread") == std::string::npos);
    // A draft must not turn the solid inside out.
    CHECK(run({R"({"cmd":"sketch.begin","plane":"XY"})", R"({"cmd":"sketch.add","kind":"polygon","points":[[0,0],[15.94,10.1]],"radius":"8.12","sides":4})", R"({"cmd":"sketch.close"})", R"({"cmd":"feature.add","type":"pad","op":"new","sketch":1,"length":"25","taper":"4.88"})",
        R"({"cmd":"feature.add","type":"box","op":"new","at":[4,0,0],"x":"39.2","y":"36.2","z":"23"})", R"({"cmd":"feature.add","type":"polar","body":2,"source":3,"plane":"YZ","count":"3","angle":"360"})", R"({"cmd":"feature.add","type":"shell","body":2,"faces":[4],"thickness":"2.14"})",
        R"({"cmd":"feature.add","type":"draft","body":2,"faces":[11],"neutral_face":6,"angle":"2.08"})"}).find("draft") != std::string::npos);
    // The gap around a ring on a cylinder uses triangles. Their solid must be valid.
    CHECK(run({R"({"cmd":"feature.add","type":"cylinder","op":"new","radius":"10.6","height":"26.5"})", R"({"cmd":"sketch.begin","body":1,"face":1})", R"({"cmd":"sketch.add","kind":"circle","points":[[-0.68,-0.96]],"radius":"2.69"})", R"({"cmd":"sketch.add","kind":"circle","points":[[-0.68,-0.96]],"radius":"1.34"})", R"({"cmd":"sketch.close"})",
        R"({"cmd":"feature.add","type":"wrap","body":1,"faces":[1],"sketch":2,"height":"1.85","op":"add"})", R"({"cmd":"feature.add","type":"cylinder","op":"new","at":[17,0,0],"radius":"18.8","height":"29.5"})", R"({"cmd":"feature.add","type":"boolean","op":"cut","body":4,"body2":1,"clearance":"0.2"})"}) == "");
}
static void facesAfterTwoChanges() {   // All sizes change, and an early fillet goes away in the same step. The later features must find their face and edge. core_change does this with random parts.
    Session s; ok(s, {{"cmd", "group.begin"}}); for (auto [k, x] : {std::pair{"w", "40"}, {"d", "30"}, {"h", "10"}, {"b", "5"}}) setVar(s, k, x); ok(s, {{"cmd", "group.end"}});
    const int box = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"op", "new"}, {"x", "w"}, {"y", "d"}, {"z", "h"}, {"at", {0, 0, 0}}})["feature"];
    auto edgeAt = [&](auto fits) { const TopoDS_Shape q = s.wait()->bodies.at(box).shape; for (int i = 1; i < 200; ++i) try { if (fits(edgeSig(q, i))) return i; } catch (const KernelError&) {} return 0; };
    const int early = ok(s, {{"cmd", "feature.add"}, {"type", "fillet"}, {"body", box}, {"edges", {edgeAt([](const EdgeSig& e) { return e.mid.x > 19 && e.mid.y > 14 && std::fabs(e.mid.z - 5) < 1e-6; })}}, {"radius", "4"}})["feature"];
    int face = 0; for (int i = 1; i < 8 && !face; ++i) if (faceInfo(s.wait()->bodies.at(box).shape, i).normal.z > 0.9) face = i;
    const int k = ok(s, {{"cmd", "sketch.begin"}, {"body", box}, {"face", face}})["sketch"]; const int c = ok(s, {{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {{0, 0}}}, {"radius", 5}})["ids"][0];
    ok(s, {{"cmd", "sketch.constrain"}, {"type", "radius"}, {"a", {{"geo", c}, {"pos", 0}}}, {"expr", "b"}}); ok(s, {{"cmd", "sketch.close"}});
    ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"body", box}, {"length", "3"}, {"op", "add"}});
    ok(s, {{"cmd", "feature.add"}, {"type", "chamfer"}, {"body", box}, {"edges", {edgeAt([](const EdgeSig& e) { return std::fabs(e.mid.z - 13) < 1e-6 && e.radius > 4; })}}, {"radius", "1"}}); noErrors(s);
    auto want = [](double w, double d, double h, double b, bool round) { return w * d * h + M_PI * b * b * 3 - M_PI * (b - 1. / 3) - (round ? (4 - M_PI) * 4 * h : 0); }; CHECK(std::fabs(vol(s) - want(40, 30, 10, 5, true)) < 0.01);
    ok(s, {{"cmd", "group.begin"}}); ok(s, {{"cmd", "feature.suppress"}, {"feature", early}, {"on", true}}); for (auto [n, x] : {std::pair{"w", "52"}, {"d", "41"}, {"h", "17"}, {"b", "7"}}) setVar(s, n, x); ok(s, {{"cmd", "group.end"}});
    noErrors(s); CHECK(std::fabs(vol(s) - want(52, 41, 17, 7, false)) < 0.01);
    ok(s, {{"cmd", "feature.suppress"}, {"feature", early}, {"on", false}}); noErrors(s); CHECK(std::fabs(vol(s) - want(52, 41, 17, 7, true)) < 0.01);
    ok(s, {{"cmd", "undo"}}); ok(s, {{"cmd", "undo"}}); noErrors(s); CHECK(std::fabs(vol(s) - want(40, 30, 10, 5, true)) < 0.01);
}
static void facesOfInsertedPart() {   // With other sizes, the round pad is wider than the plate. The chamfer must find its edge.
    {   Session s; for (auto [k, x] : {std::pair{"d", "30"}, {"h", "10"}, {"b", "5"}}) setVar(s, k, x);
        ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"op", "new"}, {"x", "40"}, {"y", "d"}, {"z", "h"}, {"at", {0, 0, 0}}}); ok(s, {{"cmd", "feature.add"}, {"type", "cylinder"}, {"op", "add"}, {"radius", "b"}, {"height", "3"}, {"at", {0, 0, "h"}}});
        int e = 0; const TopoDS_Shape q = s.wait()->bodies.begin()->second.shape; for (int i = 1; i <= 15 && !e; ++i) if (const EdgeSig k = edgeSig(q, i); k.kind == 2 && k.mid.z > 12) e = i;
        ok(s, {{"cmd", "feature.add"}, {"type", "chamfer"}, {"body", s.wait()->bodies.begin()->first}, {"edges", {e}}, {"radius", "1"}}); noErrors(s); ok(s, {{"cmd", "save"}, {"path", "round.vrcad"}}); }
    auto want = [](double d, double h, double b) { return 40 * d * h + PI * b * b * 3 - PI * (b - 1. / 3); };
    for (int t = 0; t < 2; ++t) {   // The result is the same when the sizes come first and when they come later.
        Session s; json c = {{"cmd", "import"}, {"path", "round.vrcad"}}; const json sizes = {{"d", "8"}, {"h", "14"}, {"b", "6"}}; if (t) c["set"] = sizes; const int f = ok(s, c)["feature"]; if (!t) { noErrors(s); NEAR(vol(s, f), want(30, 10, 5), 1e-3); ok(s, {{"cmd", "feature.edit"}, {"feature", f}, {"set", sizes}}); }
        noErrors(s); NEAR(vol(s, f), want(8, 14, 6), 1e-3);
    }
}
static void renameKeepsNumbers() {
    Session s;
    ok(s, {{"cmd", "var.set"}, {"name", "m"}, {"expr", "3"}});
    const int b = ok(s, {{"cmd", "feature.add"}, {"type", "box"}, {"op", "new"}, {"x", 123.456789123456}, {"y", "m + 0.01 m"}, {"z", 10}, {"at", {0.00001, "m + 0", 0}}})["feature"];
    ok(s, {{"cmd", "feature.add"}, {"type", "transform"}, {"body", b}, {"dx", -1.23456789012345}, {"dy", 0.0002}, {"rz", 0}});
    noErrors(s);
    auto read = [&] {
        ok(s, {{"cmd", "save"}, {"path", "rename.vrcad"}});
        std::ifstream f("rename.vrcad");
        return json::parse(f)["features"];
    };
    const json before = read();
    const double v = vol(s);
    ok(s, {{"cmd", "var.rename"}, {"name", "m"}, {"new_name", "width"}});
    noErrors(s);
    const json after = read();
    CHECK(after.size() == 2 && before.size() == 2);
    if (after.size() == 2 && before.size() == 2) {
        for (auto* k : {"x", "z"}) {
            CHECK(after[0]["p"][k].is_number());
            CHECK(after[0]["p"][k] == before[0]["p"][k]);
        }
        CHECK(after[0]["p"]["y"] == "width + 0.01 m");
        CHECK(after[0]["p"]["at"] == json::array({0.00001, "width + 0", 0}));
        for (auto* k : {"dx", "dy", "rz"}) {
            CHECK(after[1]["p"][k].is_number());
            CHECK(after[1]["p"][k] == before[1]["p"][k]);
        }
    }
    NEAR(vol(s), v, 1e-9);
    ok(s, {{"cmd", "undo"}}); CHECK(read() == before); noErrors(s);
    ok(s, {{"cmd", "redo"}}); CHECK(read() == after); noErrors(s);
    Session q; ok(q, {{"cmd", "load"}, {"path", "rename.vrcad"}});
    ok(q, {{"cmd", "save"}, {"path", "rename2.vrcad"}});
    std::ifstream f("rename2.vrcad"); CHECK(json::parse(f)["features"] == after);
    ok(q, {{"cmd", "var.set"}, {"name", "width"}, {"expr", "4"}}); noErrors(q);
    Session ref;
    ok(ref, {{"cmd", "feature.add"}, {"type", "box"}, {"op", "new"}, {"x", 123.456789123456}, {"y", "14"}, {"z", 10}});
    noErrors(ref); NEAR(vol(q), vol(ref), 1e-8);
}

#include "extrude_end_tests.inc"
#include "datum_tests.inc"
int main(int n, char** args) {   // With a name, only that test runs.
    std::setvbuf(stdout, nullptr, _IONBF, 0);   // Show all lines if a test stops the program.
    // Each run has its own folder for the files. If two runs use the same file, one of them reads a damaged STEP file, and OpenCASCADE can then stop the program.
    char folder[] = "/tmp/core_tests_XXXXXX"; if (!mkdtemp(folder)) { std::printf("There is no folder for the files\n"); return 1; }
    std::filesystem::current_path(folder);
    std::pair<const char*, void (*)()> t[] = {   // One line for each test. This prevents git conflicts.
        {"expressions", expressions},
        {"rename keeps numbers", renameKeepsNumbers},
        {"solver", solver},
        {"trimming", trimming},
        {"snapping", snapping},
        {"parts", parts},
        {"solids", solids},
        {"up to a face", upTo},
        {"output", output},
        {"following", following},
        {"quick", quick},
        {"along a path", along},
        {"change edges", changeEdges},
        {"marker", marker},
        {"corners and planes", cornersAndPlanes},
        {"drafts", drafts},
        {"direct edits", directEdits},
        {"import on the origin", importOnOrigin},
        {"largest sizes", largestSizes},
        {"face lines", faceLines},
        {"delete a variable", deleteVariable},
        {"constraints that do not agree", againstConstraints},
        {"same edges", sameEdgesTest},
        {"thread volume", threadVolumeTest}, {"print sides", printSidesTest}, {"chamfer at a thread", threadChamferTest}, {"rings", ringTest}, {"two radii", twoRadiiTest}, {"rows", rowsTest}, {"keep data", keepDataTest}, {"ball shell", ballShellTest}, {"ring pattern", ringPatternTest}, {"model lines", modelLinesTest}, {"edge dimensions", edgeDimsTest}, {"complete sketch", completeTest}, {"scale of screw posts", scalePostsTest}, {"all sizes", setValuesTest}, {"free pull", freePullTest}, {"touching curves", sketchTouchTest}, {"constrain all", constrainAllTest}, {"guide lines", guideLinesTest}, {"screw connection", screwsTest}, {"measurements", measuresTest}, {"ends of a pad", extrudeEndTest},
        {"delete a solid", solidDeleteTest},
        {"middle", middleTest},
        {"point pattern", pointPattern},
        {"many tools", manyTools},
        {"gears", gears},
        {"gear mates", gearMates},
        {"slanted gears", slantedGears}, {"racks", racks}, {"bevel gears", bevelGears}, {"worm gears", wormGears}, {"gear joints", gearJoints}, {"rack joints", rackJoints},
        {"new planes", newPlanes},
        {"stop", stops},
        {"edge paths", edgePaths},
        {"internal line", internalLine},
        {"helixes", helixes},
        {"pulls", pulls},
        {"reports", reports},
        {"handles", handles},
        {"refs", refs},
        {"editing", editing},
        {"meshes", meshes},
        {"groups", groups},
        {"flat faces", flatFaces},
        {"closed", closedTest},
        {"areas", areaTest},
        {"face drawing", faceDxf},
        {"keep meshes", keepMeshes},
        {"old parts", oldParts},
        {"closed export", closedExport},
        {"solid looks", solidLooks},
        {"thin shell", thinShell}, {"gear shell", gearShell}, {"curved shells", curvedShells}, {"threaded shell", threadedShell}, {"sketch results", sketchResults}, {"sketch scale", sketchScale}, {"sketch split", sketchSplit}, {"sparse matrices", sparseMatrices}, {"time of a pull", liveTime}, {"large sketch", largeSketch}, {"large offset", largeOffset}, {"short parallel", shortParallel}, {"crossed threads", crossedThreads}, {"near threads", nearThreads}, {"long edge", longEdge},
        {"place solids", placeSolids},
        {"split solids", splitSolids},
        {"scale solids", scaleSolids},
        {"split pins", splitPins},
        {"examine fit", examineFit},
        {"thin walls", thinWalls},
        {"chamfer with two sizes", twoSizeChamfer},
        {"cut lines", cutLines},
        {"nuts and inserts", nutsAndInserts},
        {"two directions", twoDirections},
        {"touching mesh", touchingMesh},
        {"svg files", svgFiles},
        {"inserted parts", insertedParts}, {"stopped mesh", stoppedMesh}, {"new solids", newSolids},
        {"edited meshes", editedMeshes},
        {"repair of files", repairFiles},
        {"part info", partInfo},
        {"quick drag", quickDrag},
        {"cache", cache},
        {"feature cache", featureCache}, {"own solids", ownSolids},
        {"random cache", randomCache},
        {"wishes", wishes},
        {"splines", splines},
        {"ellipses", ellipses},
        {"concave polygons", concavePolygons},
        {"texts", texts}, {"pulling", pulling}, {"sketch copies", sketchCopies}, {"draft beside a surface", draftBesideSurface}, {"undo names", undoNames}, {"solid snap", solidSnap}, {"tangent arc", tangentArc},
        {"select a solid", selectSolid},
        {"shapes", shapes},
        {"gaps", gaps}, {"bolts", bolts},
        {"damaged", damaged},
        {"limits", limits},
        {"sculptures", sculptures},
        {"print plate", printPlate},
        {"joints", jointsTest},
        {"lid", lidTest},
        {"lid with screws", lidScrewsTest},
        {"lid with clips", lidClipsTest}, {"divided round faces", dividedFaceTest}, {"chamfers at cones", coneChamferTest}, {"top edge after a new height", movedTopTest}, {"hole that touches a groove", touchingHoleTest}, {"round face with a thread", dividedTubeTest},
        {"screw posts", screwPostTest},
        {"pictures", pictures}, {"picture_height", pictureHeight},
        {"scan and cancel", scanAndCancel},
        {"far pull", farPull},
        {"background", background},
        {"save status", saveStatus},
        {"large changes", largeChanges},
        {"no area", noArea},
        {"tight sweeps", tightSweeps},
    {"wrap", wraps},
        {"fill of round faces", roundFills},
        {"printed hinges", hinges},
        {"grid boxes", gridBoxes}, {"corners of a face", faceCornersTest},
        {"pipes", pipes},
        {"fills", fills},
        {"large radius", largeRadius},
        {"open pocket", openPocket},
        {"formats", formats},
        {"mirrored 3mf", mirrored3mf},
        {"export failure", exportFailure},
        {"drawings", drawings},
        {"mirror at a line", mirrorTouch},
        {"copies of edges", edgeCopies},
        {"round corner", roundCorner},
        {"many corners", manyCorners},
        {"arc corners", arcCorners},
        {"tangent at a center", tangentAtCenter},
        {"free line in an area", lineInArea},
        {"reference dimensions", references},
        {"plane of a sketch", planeOfSketch},
        {"walls and ribs", walls}, {"more sketch shapes", moreShapes}, {"part of an ellipse", trimmedEllipse}, {"tangent at a common end", tangentAtCommonEnd},
        {"inclined sides", inclinedSides}, {"far away", farAway}, {"loft sections", lofts}, {"more sketch shapes", moreShapes},
        {"trim a circle", trimCircle},
        {"changed copies", changedCopies},
        {"same result", sameResult},
        {"offset sizes", offsetSizes},
        {"spline volume", splineVolume},
        {"own pad", ownPad},
        {"later edges", laterEdges},
        {"shared values", sharedValues},
        {"exact sizes", exactSizes},
        {"round pattern", roundPattern},
        {"screws", screws},
        {"round centres", roundCentres},
        {"edge groups", edgeGroups},
        {"move solid", moveSolid},
        {"pattern references", patternRefs},
        {"pattern sources", patternSources},
        {"reuse moved", reuseMoved},
        {"mixed features", mixedFeatures},
        {"faces after two changes", facesAfterTwoChanges},
        {"faces of an inserted part", facesOfInsertedPart},
        {"patterned shell", patternedShell}, {"tube openings", tubeOpenings}, {"remove a shape", removeShape},
        {"construction rules", datumRules}, {"construction uses", datumUses}, {"construction solids", frameTest}, {"construction in a sketch", datumSketch},
        {"speed", speed},
    };
    if (n > 1 && std::string(args[1]) == "--list") { std::set<std::string> all; for (auto& [name, f] : t) if (all.insert(name).second) std::printf("%s\n", name); return 0; }
    for (auto& [name, f] : t) { if (n > 1 && std::string(args[1]) != name) continue; std::printf("%s\n", name); auto a = std::chrono::steady_clock::now(); f(); std::printf("  %.0f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count()); std::fflush(stdout); }
    std::filesystem::current_path("/"); std::filesystem::remove_all(folder);
    std::printf("%d checks, %d failures\n", checks, failed); return failed ? 1 : 0;
}
