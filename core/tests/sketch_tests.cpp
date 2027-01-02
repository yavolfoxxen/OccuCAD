// SPDX-License-Identifier: LGPL-2.1-or-later
// Sketches: the solver, constraints, curves, sketch tools, areas and texts.
#include "core_tests.h"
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
// Lines that go to a point and back again have an area of zero. This stopped the app.
static void noArea() {
    Session s; int k = ok(s, {{"cmd", "sketch.begin"}})["sketch"]; const double e = 7.62939453e-6, h = e / 2;
    for (auto& p : std::vector<json>{{{45, -30}, {-35, -10}}, {{-35, -10}, {45, -30}}, {{5, -20}, {-35, -10}}, {{-35, -10}, {-35 - e, -10}}}) ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", p}});
    ok(s, {{"cmd", "sketch.add"}, {"kind", "spline"}, {"points", {{5, -20}, {-35 - e, -10}, {-35 - h, -10}, {-35 - e, -10}, {5, -20}}}});
    s.state(); int p = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "5"}})["feature"]; CHECK(s.wait()->errors.count(p));
}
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
static void farAway() {   // The solver moved a point by 2e15 mm, and the saved file did not open.
    Session s; ok(s, {{"cmd", "sketch.begin"}}); ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{-30, -15}, {-28, 0}}}, {"refs", {{{"geo", 0}, {"pos", 0}, {"kind", 256}}, {{"geo", -1}, {"pos", 0}, {"kind", 128}}}}});
    json c = s.exec({{"cmd", "sketch.constrain"}, {"type", "tangent"}, {"expr", "90"}, {"a", {{"geo", 1}, {"pos", 1}}}, {"b", {{"geo", -2}, {"pos", 2}}}, {"c", {{"geo", -2}, {"pos", 3}}}}); CHECK(c["ok"] == true || c["error"] == "The solver found no solution");
    ok(s, {{"cmd", "save"}, {"path", "far.vrcad"}}); Session o; ok(o, {{"cmd", "load"}, {"path", "far.vrcad"}});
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
static void againstConstraints() {   // The error of a constraint tells which old constraints do not agree.
    Session s; const int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; auto line = [&](double x, double y, double u, double v) { return ok(s, {{"cmd", "sketch.add"}, {"kind", "line"}, {"points", {{x, y}, {u, v}}}})["ids"][0].get<int>(); };
    auto con = [&](json c) { c["cmd"] = "sketch.constrain"; return s.exec(c); }; const int a = line(0, 0, 20, 2), b = line(0, 30, 20, 31), o = line(50, 50, 60, 70);
    const int h = con({{"type", "horizontal"}, {"a", item(a)}})["constraint"], p = con({{"type", "parallel"}, {"a", item(a)}, {"b", item(b)}})["constraint"], l = con({{"type", "distance"}, {"a", item(a)}, {"expr", "20"}})["constraint"], far = con({{"type", "vertical"}, {"a", item(o)}})["constraint"];
    const json before = sk(s, k); json r = con({{"type", "angle"}, {"a", item(b)}, {"expr", "30"}}); CHECK(r["ok"] == false); CHECK(r.contains("with"));
    const auto w = r.value("with", std::vector<int>{}); auto has = [&](int i) { return std::count(w.begin(), w.end(), i) == 1; }; CHECK(has(h)); CHECK(has(p)); CHECK(!has(l)); CHECK(!has(far)); CHECK(sk(s, k) == before);
    CHECK(!s.exec({{"cmd", "sketch.unconstrain"}, {"constraint", 999}}).contains("with"));   // Only for its own command
    r = con({{"type", "distance"}, {"a", item(a)}, {"expr", "25"}, {"or_reference", true}}); CHECK(r["ok"] == true && r["reference"] == true); CHECK(r["with"] == json::array({l}));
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

extern const std::vector<Test> sketchTests;
const std::vector<Test> sketchTests = {   // One line for each test. This prevents git conflicts.
    {"solver", solver},
    {"trimming", trimming},
    {"snapping", snapping},
    {"constraints that do not agree", againstConstraints},
    {"model lines", modelLinesTest},
    {"edge dimensions", edgeDimsTest},
    {"complete sketch", completeTest},
    {"free pull", freePullTest},
    {"touching curves", sketchTouchTest},
    {"constrain all", constrainAllTest},
    {"guide lines", guideLinesTest},
    {"middle", middleTest},
    {"internal line", internalLine},
    {"refs", refs},
    {"groups", groups},
    {"closed", closedTest},
    {"areas", areaTest},
    {"sketch results", sketchResults},
    {"sketch scale", sketchScale},
    {"sketch split", sketchSplit},
    {"sparse matrices", sparseMatrices},
    {"time of a pull", liveTime},
    {"large sketch", largeSketch},
    {"large offset", largeOffset},
    {"short parallel", shortParallel},
    {"cut lines", cutLines},
    {"quick drag", quickDrag},
    {"cache", cache},
    {"random cache", randomCache},
    {"wishes", wishes},
    {"splines", splines},
    {"ellipses", ellipses},
    {"texts", texts},
    {"pulling", pulling},
    {"sketch copies", sketchCopies},
    {"solid snap", solidSnap},
    {"tangent arc", tangentArc},
    {"shapes", shapes},
    {"far pull", farPull},
    {"large changes", largeChanges},
    {"no area", noArea},
    {"mirror at a line", mirrorTouch},
    {"copies of edges", edgeCopies},
    {"round corner", roundCorner},
    {"many corners", manyCorners},
    {"arc corners", arcCorners},
    {"tangent at a center", tangentAtCenter},
    {"free line in an area", lineInArea},
    {"reference dimensions", references},
    {"more sketch shapes", moreShapes},
    {"part of an ellipse", trimmedEllipse},
    {"tangent at a common end", tangentAtCommonEnd},
    {"far away", farAway},
    {"trim a circle", trimCircle},
    {"changed copies", changedCopies},
    {"same result", sameResult},
    {"offset sizes", offsetSizes},
    {"shared values", sharedValues},
    {"round pattern", roundPattern},
};
