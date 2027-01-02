// SPDX-License-Identifier: LGPL-2.1-or-later
// Draws random sketches with direct commands to the core, and examines each result with its own calculation.
// Usage: sketch_fuzz <first seed> <number of seeds> [steps]    TRACE=1 shows the commands. LOAD=1 saves and loads after each step. JUMP=1 also shows small changes of a size that move a point far.
#include "session.h"
#include "along.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <set>
#include <unistd.h>
using namespace vrcad;
namespace {
constexpr double kPi = 3.14159265358979323846;
double len(V2 a) { return std::hypot(a.x, a.y); }
V2 sub(V2 a, V2 b) { return {a.x - b.x, a.y - b.y}; }
double cross(V2 a, V2 b) { return a.x * b.y - a.y * b.x; }
double dot(V2 a, V2 b) { return a.x * b.x + a.y * b.y; }
struct Examine {
    const Sketch& s;
    bool line(Ref r, V2& a, V2& b) const {
        if (r.pos != Edge) return false;
        if (r.geo == kAxisX || r.geo == kAxisY) { a = {0, 0}; b = r.geo == kAxisX ? V2{1, 0} : V2{0, 1}; return true; }
        const Geometry* g = s.geo(r.geo); if (!g || g->type != Geo::Line) return false;
        a = g->at(Start); b = g->at(End); return true;
    }
    bool point(Ref r, V2& p) const {
        if (r.geo == kAxisX || r.geo == kAxisY) { if (r.pos != Start) return false; p = {0, 0}; return true; }
        const Geometry* g = s.geo(r.geo); if (!g || (r.pos == Edge && g->type != Geo::Point) || (g->type == Geo::Circle && r.pos != Center)) return false;
        p = g->at(r.pos); return true;
    }
    const Geometry* round(Ref r) const { const Geometry* g = r.pos == Edge ? s.geo(r.geo) : nullptr; return g && (g->type == Geo::Circle || g->type == Geo::Arc) ? g : nullptr; }
    // The error of one constraint in mm, or in radians for a direction. 0 if this test does not know the combination.
    double error(const Constraint& k) const {
        if (k.reference) return 0;   // It only shows its value.
        V2 a, b, c, d, e, f, p, q, m; const bool la = line(k.a, a, b), lb = line(k.b, c, d), lc = line(k.c, e, f), pa = point(k.a, p), pb = point(k.b, q), pc = point(k.c, m); const Geometry *ca = round(k.a), *cb = round(k.b);
        auto beside = [](V2 p, V2 a, V2 b) { return std::fabs(cross(sub(b, a), sub(p, a))) / std::max(1e-12, len(sub(b, a))); };
        switch (k.type) {
            case Con::Coincident: return pa && pb ? len(sub(p, q)) : 0;
            case Con::PointOnObject: return pa && lb ? beside(p, c, d) : pa && cb ? std::fabs(len(sub(p, {cb->v[0], cb->v[1]})) - cb->v[2]) : 0;
            case Con::Horizontal: return la ? std::fabs(a.y - b.y) : pa && pb ? std::fabs(p.y - q.y) : 0;
            case Con::Vertical: return la ? std::fabs(a.x - b.x) : pa && pb ? std::fabs(p.x - q.x) : 0;
            case Con::Parallel: return la && lb ? std::fabs(cross(sub(b, a), sub(d, c))) / std::max(1e-9, std::max(len(sub(b, a)), len(sub(d, c)))) : 0;
            case Con::Perpendicular: return la && lb ? std::fabs(dot(sub(b, a), sub(d, c))) / std::max(1e-9, std::max(len(sub(b, a)), len(sub(d, c)))) : 0;
            case Con::Tangent:
                if (la && cb) return std::fabs(beside({cb->v[0], cb->v[1]}, a, b) - cb->v[2]);
                if (lb && ca) return std::fabs(beside({ca->v[0], ca->v[1]}, c, d) - ca->v[2]);
                if (ca && cb) { const double x = len(sub({ca->v[0], ca->v[1]}, {cb->v[0], cb->v[1]})); return std::min(std::fabs(x - ca->v[2] - cb->v[2]), std::fabs(x - std::fabs(ca->v[2] - cb->v[2]))); }
                return pa && pb ? len(sub(p, q)) : 0;
            case Con::Equal: return la && lb ? std::fabs(len(sub(a, b)) - len(sub(c, d))) : ca && cb ? std::fabs(ca->v[2] - cb->v[2]) : 0;
            case Con::Symmetric:
                if (!pa || !pb) return 0;
                if (lc) return std::max(beside({(p.x + q.x) / 2, (p.y + q.y) / 2}, e, f), std::fabs(dot(sub(q, p), sub(f, e))) / std::max(1e-9, len(sub(f, e))));
                return pc ? len(sub({(p.x + q.x) / 2, (p.y + q.y) / 2}, m)) : 0;
            case Con::Distance: return std::fabs((ca && cb ? std::fabs(ca->v[2] - cb->v[2]) : la && !k.b.geo ? len(sub(a, b)) : pa && pb ? len(sub(p, q)) : pa && lb ? beside(p, c, d) : k.value) - k.value);
            case Con::DistanceX: return la && !k.b.geo ? std::fabs(b.x - a.x - k.value) : pa && pb ? std::fabs(q.x - p.x - k.value) : 0;
            case Con::DistanceY: return la && !k.b.geo ? std::fabs(b.y - a.y - k.value) : pa && pb ? std::fabs(q.y - p.y - k.value) : 0;
            case Con::Radius: return ca ? std::fabs(ca->v[2] - k.value) : 0;
            case Con::Diameter: return ca ? std::fabs(2 * ca->v[2] - k.value) : 0;
            case Con::Angle: { if (!la) return 0; double x = std::atan2(b.y - a.y, b.x - a.x); if (lb) x = std::atan2(d.y - c.y, d.x - c.x) - x; else if (k.b.geo) return 0;
                return std::fabs(std::remainder(x - k.value * kPi / 180, 2 * kPi)); }
            case Con::Gap: case Con::Far: {
                if (!(pa || ca) || !(cb || lb)) return 0; if (ca) p = {ca->v[0], ca->v[1]}; if (cb) q = {cb->v[0], cb->v[1]}; const double D = cb ? len(sub(p, q)) : beside(p, c, d), x = ca ? ca->v[2] : 0, y = cb ? cb->v[2] : 0, w = k.value; double e = 1e9;
                if (k.type == Con::Far) return std::min(std::fabs(D + x + y - w), cb ? std::fabs(std::fabs(x - y) + D - w) : 1e9);
                for (double v : {D - x - y, cb ? std::fabs(x - y) - D : 1e9}) e = std::min(e, std::fabs(v - w)); return e;
            }
            case Con::Even: return pa && pb && pc ? std::fabs(len(sub(p, q)) - len(sub(q, m))) : lb && (pa || la) && (pc || lc) ? std::fabs(beside(pa ? p : a, c, d) - beside(pc ? m : e, c, d)) : 0;
            case Con::Middle: { if (!la || !lb || !lc) return 0; double w = 0; for (V2 z : {a, b}) { const V2 u = sub(d, c); const double t = dot(sub(z, c), u) / dot(u, u); w = std::max(w, beside({2 * (c.x + t * u.x) - z.x, 2 * (c.y + t * u.y) - z.y}, e, f)); } return w; }
            case Con::Along: { const Geometry* g = s.geo(k.b.geo); if (!pa || !g) return 0; const auto v = along(*g, {k.value}); return v.empty() ? 0 : len(sub(p, v[0])); }
            case Con::Across: return pa && lb ? std::fabs(2 * beside(p, c, d) - k.value) : 0;
            case Con::ArcLength: case Con::ArcAngle: { if (!ca || ca->type != Geo::Arc) return 0; double t = std::fmod(ca->v[4] - ca->v[3], 2 * kPi); if (t <= 0) t += 2 * kPi; return k.type == Con::ArcLength ? std::fabs(t * ca->v[2] - k.value) : std::fabs(t - k.value * kPi / 180); }
            default: return 0;
        }
    }
};
}
int main(int n, char** a) {
    const int first = n > 1 ? atoi(a[1]) : 1, count = n > 2 ? atoi(a[2]) : 100, steps = n > 3 ? atoi(a[3]) : 40; int bad = 0; long done = 0, good = 0; double worst = 0; std::map<std::string, std::pair<int, int>> used; std::map<std::string, int> errors;
    for (int seed = first; seed < first + count; ++seed) {
        std::mt19937 r(seed); auto R = [&](int m) { return (int)(r() % (unsigned)m); }; auto U = [&](double x, double y) { return x + (y - x) * R(10001) / 10000; }; auto X = [&] { return R(3) ? 5. * (R(17) - 8) : U(-40, 40); };
        Session s; s.exec({{"cmd", "var.set"}, {"name", "w"}, {"expr", "12"}}); int id = s.exec({{"cmd", "sketch.begin"}, {"plane", "XY"}})["sketch"]; json c; int step = 0; bool broken = false;
        auto fault = [&](const std::string& what) { ++bad; broken = true; s.exec({{"cmd", "save"}, {"path", "/tmp/sketch_fault" + std::to_string(seed) + ".vrcad"}}); std::printf("%s: seed %d step %d %s\n", what.c_str(), seed, step, c.dump().substr(0, 300).c_str()); std::fflush(stdout); };
        auto shown = [&](Session& x) { std::map<int, SketchShown> m; x.state(&m); return m.count(id) ? m.at(id) : SketchShown(); };
        auto text = [&](Session& x) { json j = x.state(); return j["sketches"].dump() + j["variables"].dump(); };
        auto near = [](const Sketch& p, const Sketch& q) {   // The largest distance between the same points of two sketches. 1e9 if the curves are different.
            if (p.geos.size() != q.geos.size() || p.cons.size() != q.cons.size()) return 1e9; double d = 0;
            for (size_t i = 0; i < p.geos.size(); ++i) { const Geometry &g = p.geos[i], &h = q.geos[i]; if (g.id != h.id || g.type != h.type || g.pts.size() != h.pts.size() || g.construction != h.construction) return 1e9; for (int j = 0; j < 5; ++j) { double e = std::fabs(g.v[j] - h.v[j]); if (g.type == Geo::Arc && j > 2) e = std::fabs(std::remainder(e, 2 * kPi)) * g.v[2]; d = std::max(d, e); } for (size_t j = 0; j < g.pts.size(); ++j) d = std::max(d, len(sub(g.pts[j], h.pts[j]))); }
            return d;
        };
        for (; step < steps && !broken; ++step) {
            const SketchShown was = shown(s); const Sketch& k = *was.sketch; std::vector<int> g, co; for (auto& x : k.geos) g.push_back(x.id); for (auto& x : k.cons) co.push_back(x.id);
            auto pick = [&](const std::vector<int>& v) { return v.empty() ? 1 : v[(size_t)R((int)v.size())]; };
            auto typed = [&](Geo t) { std::vector<int> v; for (auto& x : k.geos) if (x.type == t) v.push_back(x.id); return pick(v.empty() ? g : v); };
            auto end = [&]() -> json { if (!R(8)) return {{"geo", -1}, {"pos", 1}}; const Geometry* q = k.geo(pick(g)); if (!q) return {{"geo", -1}, {"pos", 1}}; const int pos = q->type == Geo::Point ? 1 : q->type == Geo::Circle ? 3 : q->type == Geo::Arc ? 1 + R(3) : q->type == Geo::Spline && q->pts.size() > 2 && R(2) ? 10 + R((int)q->pts.size()) : 1 + R(2); return {{"geo", q->id}, {"pos", pos}}; };
            auto edge = [&](int id) -> json { return {{"geo", id}, {"pos", 0}}; }; auto ids = [&] { std::set<int> v; if (!R(4)) v.insert(g.begin(), g.end()); else for (int i = 1 + R(4); i > 0; --i) v.insert(pick(g)); return json(v); };
            auto number = [&](double v) { char b[40]; std::snprintf(b, sizeof b, "%.3f", v); return std::string(b); };
            auto snapped = [&](json& p, json& q) { const double x = X(), y = X(); json h = s.exec({{"cmd", "sketch.snap"}, {"point", {x, y}}, {"radius", 4}, {"grid", 5}}); if (R(3) && h["ok"] == true && !h["hits"].empty()) { p.push_back(h["hits"][0]["point"]); q.push_back(h["hits"][0]["ref"]); } else { p.push_back({x, y}); q.push_back(nullptr); } };
            const int kind = g.size() < 3 ? 0 : R(30); c = json(); bool small = false; int sized = 0; double wanted = 0;
            if (kind < 7 && g.size() < 60) {
                static const std::pair<const char*, int> t[] = {{"line", 2}, {"line", 2}, {"line", 2}, {"rect", 2}, {"rect_center", 2}, {"circle", 2}, {"circle3", 3}, {"arc3", 3}, {"arc_center", 3}, {"rect3", 3}, {"arc_slot", 3}, {"spline", 4}, {"ellipse", 3}, {"polygon", 2}, {"slot", 2}, {"point", 1}};
                const auto [name, m] = t[R(16)]; json p = json::array(), q = json::array(); for (int i = 0; i < m; ++i) snapped(p, q); c = {{"cmd", "sketch.add"}, {"kind", name}, {"points", p}, {"refs", q}, {"radius", 1 + R(6)}, {"sides", 3 + R(6)}, {"construction", !R(8)}};
                if (!R(4) && !g.empty()) if (const Geometry* l = k.geo(pick(g)); l && (l->type == Geo::Line || l->type == Geo::Arc)) { const int e = 1 + R(2); const V2 z = l->at(e); const bool arc = R(2); c = {{"cmd", "sketch.add"}, {"kind", arc ? "arc_tangent" : "line"}, {"points", {{z.x, z.y}, {X(), X()}}}, {"refs", {{{"geo", l->id}, {"pos", e}}, nullptr}}}; }
            } else if (kind < 15) {
                static const char* t[] = {"coincident", "point_on", "horizontal", "vertical", "parallel", "perpendicular", "tangent", "equal", "symmetric", "distance", "distance", "distance", "distance_x", "distance_y", "radius", "diameter", "angle", "lock", "gap", "gap", "far", "axis_diameter", "arc_length", "arc_angle"}; const std::string q = t[R(seed < 10000 ? 18 : 24)];   // The seeds from 10000 use all types.
                 c = {{"cmd", "sketch.constrain"}, {"type", q}};
                if (q == "coincident") { c["a"] = end(); c["b"] = end(); } else if (q == "point_on") { c["a"] = end(); c["b"] = edge(R(8) ? pick(g) : -1 - R(2)); }
                else if (q == "parallel" || q == "perpendicular" || q == "angle") { c["a"] = edge(typed(Geo::Line)); if (q != "angle" || R(3)) c["b"] = edge(R(8) ? typed(Geo::Line) : -1 - R(2)); }
                else if (q == "tangent" || q == "equal") { c["a"] = edge(pick(g)); c["b"] = edge(pick(g)); if (q == "tangent" && !R(4)) c["a"] = end(); }
                else if (q == "symmetric") { c["a"] = end(); c["b"] = end(); c["c"] = R(2) ? edge(R(3) ? typed(Geo::Line) : -1 - R(2)) : end(); }
                else if (q == "radius" || q == "diameter") c["a"] = edge(typed(R(2) ? Geo::Circle : Geo::Arc)); else if (q == "lock") c["a"] = end();
                else if (R(2)) c["a"] = edge(typed(Geo::Line)); else { c["a"] = end(); c["b"] = q == "distance" && !R(3) ? edge(typed(Geo::Line)) : end(); }
                if (q.find("distance") == 0 || q == "angle" || q == "radius" || q == "diameter") {   // The size of now, a near size, or a random size
                    json z = c; z["reference"] = true; const json o = s.exec(z); double v = X(); if (o["ok"] == true) { const int made = o.value("constraint", 0); for (auto& x : shown(s).sketch->cons) if (x.id == made) v = x.value; s.exec({{"cmd", "undo"}}); } const int m = R(4); if (m == 1) v *= U(0.8, 1.25); if (m == 2) v *= U(0.3, 3); if (m == 3 && !R(3)) v = X();
                    c["expr"] = R(12) ? number(v) : "w"; if (!R(6)) c["or_reference"] = true;
                }
            } else if (kind < 18 && !co.empty()) {
                std::vector<int> v; for (auto& x : k.cons) if (!x.expr.empty() && !x.reference) v.push_back(x.id);
                if (v.empty()) continue; sized = pick(v); for (auto& x : k.cons) if (x.id == sized) { small = R(2); wanted = small ? x.value * 1.01 : x.value * U(0.4, 2.5); } c = {{"cmd", "sketch.set_value"}, {"constraint", sized}, {"expr", number(wanted)}};
            } else if (kind < 21) { c = {{"cmd", "sketch.drag"}, {"geo", pick(g)}, {"pos", R(4)}, {"to", {X(), X()}}}; if (!R(3)) c = {{"cmd", "sketch.drag"}, {"refs", {end(), end()}}, {"delta", {X() / 4, X() / 4}}}; if (!R(4)) c["live"] = true; }
            else if (kind == 21) { const V2 z{X(), X()}; c = {{"cmd", "sketch.trim"}, {"geo", pick(g)}, {"point", {z.x, z.y}}}; }
            else if (kind == 22) { const char* t[] = {"fillet", "chamfer"}; const std::string e = number(U(0.5, 5)); c = {{"cmd", std::string("sketch.") + t[R(2)]}, {"radius", e}, {"distance", e}}; if (R(2)) c["points"] = {end()}; else c["ids"] = ids(); }
            else if (kind == 23) c = {{"cmd", "sketch.mirror"}, {"ids", ids()}, {"axis", edge(R(2) ? typed(Geo::Line) : -1 - R(2))}};
            else if (kind == 24) { if (R(2)) c = {{"cmd", "sketch.polar"}, {"ids", ids()}, {"center", {X(), X()}}, {"count", 2 + R(4)}, {"angle", R(2) ? 360 : 90}}; else c = {{"cmd", "sketch.linear"}, {"ids", ids()}, {"step", {X(), R(2) ? 0. : X()}}, {"count", 2 + R(3)}, {"distance", R(2) ? number(U(2, 30)) : ""}}; }
            else if (kind == 25) { if (!R(4)) c = {{"cmd", "sketch.split"}, {"geo", pick(g)}, {"point", {X(), X()}}}; else if (!R(3)) { c = {{"cmd", "sketch.scale"}, {"center", R(2) ? json{0, 0} : json{X(), X()}}, {"factor", number(U(0.3, 3))}}; if (R(2)) c["ids"] = ids(); } else if (R(2)) c = {{"cmd", "sketch.copy"}, {"ids", ids()}, {"delta", {X(), X()}}}; else c = {{"cmd", "sketch.turn"}, {"ids", ids()}, {"center", {X(), X()}}, {"angle", R(2) ? "90" : number(U(-180, 180))}}; }
            else if (kind == 26) { if (R(2)) c = {{"cmd", "sketch.offset"}, {"ids", ids()}, {"distance", number(U(-5, 5))}}; else c = {{"cmd", "sketch.extend"}, {"geo", pick(g)}, {"point", {X(), X()}}}; }
            else if (kind == 27) { if (R(2)) c = {{"cmd", "sketch.delete"}, {"ids", ids()}}; else c = {{"cmd", "sketch.unconstrain"}, {"constraint", pick(co)}}; if (R(2)) c = {{"cmd", "sketch.construction"}, {"ids", ids()}, {"on", R(2) > 0}}; }
            else if (kind == 28) { if (R(2)) c = {{"cmd", "sketch.add_point"}, {"geo", typed(Geo::Spline)}, {"point", {X(), X()}}}; else c = {{"cmd", "sketch.remove_point"}, {"geo", typed(Geo::Spline)}, {"pos", R(2) ? 1 + R(2) : 10 + R(4)}}; if (!R(3)) c = {{"cmd", "sketch.reference"}, {"constraint", pick(co)}, {"on", R(2) > 0}}; }
            else c = {{"cmd", "var.set"}, {"name", "w"}, {"expr", number(U(3, 40))}};
            if (seed >= 20000 && !g.empty() && !R(7)) switch (R(8)) {   // "Complete sketch", "All sizes" and "Free pull"
                case 0: c = {{"cmd", "sketch.complete"}, {"constraints", R(4) > 0}, {"sizes", R(4) > 0}}; if (!R(3)) c["ids"] = ids(); break;
                case 1: { json v = json::array(); const double f = U(0.7, 1.4); for (auto& x : k.cons) if (!x.expr.empty() && !x.reference && R(2)) v.push_back({{"constraint", x.id}, {"expr", number(x.value * (R(3) ? f : U(0.8, 1.2)))}}); if (v.empty()) continue; c = {{"cmd", "sketch.set_values"}, {"values", v}}; if (!R(3)) c["factor"] = f; break; }
                case 3: { static const char* t[] = {"parallel", "equal", "horizontal", "vertical", "same_line", "same_centre", "symmetric", "even", "even"}; json v = json::array(); const int kind = R(3); for (int i = 2 + R(4); i > 0; --i) v.push_back(kind == 0 ? end() : edge(typed(kind == 1 ? Geo::Line : Geo::Circle))); c = {{"cmd", "sketch.constrain_all"}, {"type", t[R(9)]}, {"refs", v}}; break; }
                case 4: c = {{"cmd", "sketch.middle_line"}, {"curves", {typed(Geo::Line), R(6) ? typed(Geo::Line) : -1 - R(2)}}, {"pick", R(2)}}; break;
                case 5: { const int q = pick(g); const Geometry* o = k.geo(q); const V2 z = o ? o->at(Start) : V2{}; c = {{"cmd", "sketch.cross_line"}, {"geo", q}, {"from", {X(), X()}}, {"near", {z.x, z.y}}, {"to", {X(), X()}}, {"on", R(2) == 1}}; if (R(2)) c["ref"] = end(); break; }
                case 6: c = {{"cmd", "sketch.divide"}, {"geo", pick(g)}, {"count", std::to_string(1 + R(7))}, {"ends", R(2) == 1}}; break;
                case 2: c = {{"cmd", "sketch.free"}, {"refs", {end()}}, {"formulas", R(2) > 0}}; break;
                default: { json v = json::array(); for (auto& x : k.cons) if (x.reference) v.push_back(x.id); if (v.empty()) continue; c = {{"cmd", "sketch.hold"}, {"constraints", v}, {"step", R(2)}}; }
            }
            if (c.is_null()) continue;
            const std::string before = text(s); if (getenv("TRACE")) { std::printf("%d/%d %s\n", seed, step, c.dump().c_str()); std::fflush(stdout); }
            const auto t = std::chrono::steady_clock::now(); const json o = s.exec(c); const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(); const bool ok = o["ok"] == true;
            auto& u = used[c["cmd"].get<std::string>() + (c.contains("type") ? " " + c["type"].get<std::string>() : c.contains("kind") ? " " + c["kind"].get<std::string>() : "")]; ++u.first; u.second += ok; ++done; good += ok; if (!ok) ++errors[c["cmd"].get<std::string>() + ": " + o.value("error", "")]; else if (getenv("TRACE")) std::printf("   ok %.0f ms\n", ms);
            worst = std::max(worst, ms); if (ms > 1000) std::printf("slow %.0f ms: seed %d step %d, %zu curves, %zu constraints, %s\n", ms, seed, step, g.size(), co.size(), c.dump().substr(0, 250).c_str());
            if (c.contains("live")) s.exec({{"cmd", "group.end"}});
            const std::string after = text(s); if (!ok) { if (before != after) fault("changed by an error"); continue; }
            const SketchShown is = shown(s); const Sketch& q = *is.sketch; std::set<int> known; for (auto& x : q.geos) { if (!known.insert(x.id).second) fault("two curves with one id"); for (double v : x.v) if (!std::isfinite(v) || std::fabs(v) > 1e6) { fault("no number, or too large"); break; } if (x.type == Geo::Line && len(sub(x.at(1), x.at(2))) < 1e-6) { fault("line without length"); break; } if ((x.type == Geo::Circle || x.type == Geo::Arc) && x.v[2] < 1e-6) { fault("radius is not more than zero"); break; } }
            if (c["cmd"] == "sketch.complete" || c["cmd"] == "sketch.free") for (size_t i = 0; i < k.geos.size(); ++i) for (int e : {Start, End, Center}) if (const double d = len(sub(k.geos[i].at(e), q.geos[i].at(e))); d > 0.2) { fault("the sketch moved " + std::to_string(d)); break; }
            if (broken) break;
            const Examine ex{q}; for (auto& x : q.cons) {
                for (Ref z : {x.a, x.b, x.c}) if (z.geo > 0 && !known.count(z.geo)) { fault("constraint without its curve"); break; } if (broken) break;
                double size = 1; for (Ref z : {x.a, x.b, x.c}) if (const Geometry* w = q.geo(z.geo)) for (double v : w->v) size = std::max(size, std::fabs(v));
                if (const double e = ex.error(x); e > 1e-5 * size) { fault("constraint " + std::to_string(x.id) + " " + conState(x).dump() + " has the error " + std::to_string(e) + ", dof " + std::to_string(is.dof) + ", conflicts " + json(is.conflicts).dump()); break; }
            }
            if (broken) break;
            if (small && getenv("JUMP")) if (const double d = near(k, q); d < 1e8 && d > 10 + 30 * std::fabs(wanted) * 0.01) std::printf("jump %.1f mm: seed %d step %d %s\n", d, seed, step, c.dump().c_str());
            if (!c.contains("live") && !R(3)) {
                if (before != after) { if (s.exec({{"cmd", "undo"}})["ok"] != true || text(s) != before) fault("undo is different"); else if (s.exec({{"cmd", "redo"}})["ok"] != true || text(s) != after) fault("redo is different"); }
            }
            if (!broken && (!R(8) || getenv("LOAD"))) {   // Save and load. A second calculation must not move the curves.
                const std::string path = "/tmp/sketch_fuzz" + std::to_string(getpid()) + ".vrcad"; s.exec({{"cmd", "save"}, {"path", path}}); Session b; if (b.exec({{"cmd", "load"}, {"path", path}})["ok"] != true) fault("load failed"); else { const SketchShown z = shown(b); if (!z.sketch) fault("no sketch after load"); else if (const double d = near(q, *z.sketch); d > 1e-4) fault("moved by load: " + std::to_string(d)); else if (std::abs(z.dof - is.dof) > 2)   // In a special position, one constraint more can seem redundant.
                    fault("free movements after load: " + std::to_string(is.dof) + " and " + std::to_string(z.dof)); } std::remove(path.c_str());
            }
        }
        if (!broken) { int i = 0; while (s.exec({{"cmd", "undo"}})["ok"] == true && ++i < 10000) {} if (!s.state()["features"].empty()) fault("undo of all steps failed"); }
    }
    std::printf("%ld commands, %ld correct, %d faults, slowest %.0f ms\n", done, good, bad, worst);
    if (getenv("ERRORS")) { for (auto& [k, v] : used) std::printf("%6d %6d %s\n", v.first, v.second, k.c_str()); for (auto& [k, v] : errors) std::printf("%6d %s\n", v, k.c_str()); }
    return bad ? 1 : 0;
}
