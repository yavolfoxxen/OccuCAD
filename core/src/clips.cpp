// SPDX-License-Identifier: LGPL-2.1-or-later
// A lid with clips. Each clip is an arm that goes down along a straight wall of the box and has a hook at its end.
// In the axes of a clip, X goes along the wall, Y goes out through the wall (the wall starts at 0), and Z goes up (the rim is at 0).
#include "outline.h"
#include <BRepAdaptor_Curve.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRepTools.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <gp_Ax2.hxx>
namespace vrcad {
namespace {
[[noreturn]] void fail(const std::string& s) { throw KernelError{s}; }
struct Side {   // A straight side of an opening
    V2 a, b, out; double length() const { return std::hypot(b.x - a.x, b.y - a.y); }
    V2 dir() const { const double l = length(); return {(b.x - a.x) / l, (b.y - a.y) / l}; }
    double along(V2 p) const { const V2 d = dir(); return (p.x - a.x) * d.x + (p.y - a.y) * d.y; }
    V2 at(double t) const { const V2 d = dir(); return {a.x + d.x * t, a.y + d.y * t}; }
};
struct Clip { V2 p; Side side; };
struct Group { std::vector<Clip> clips; double free = 0; };   // Clips that move together along their walls. free: the largest distance from the usual place
std::vector<Side> sidesOf(const TopoDS_Shape& hole, const gp_Ax3& a) {
    std::vector<Side> l; auto flat = [&](const gp_Pnt& p) { const gp_Vec v(a.Location(), p); return V2{v.Dot(a.XDirection()), v.Dot(a.YDirection())}; }; auto near = [](V2 p, V2 q) { return std::hypot(p.x - q.x, p.y - q.y) < 1e-5; };
    for (TopExp_Explorer e(BRepTools::OuterWire(TopoDS::Face(hole)), TopAbs_EDGE); e.More(); e.Next()) { BRepAdaptor_Curve c(TopoDS::Edge(e.Current())); if (c.GetType() == GeomAbs_Line) { Side s{flat(c.Value(c.FirstParameter())), flat(c.Value(c.LastParameter())), {}}; if (s.length() > 1e-4) l.push_back(s); } }
    for (bool again = true; again;) {   // Two edges on one line are one side.
        again = false;
        for (size_t i = 0; i < l.size() && !again; ++i) for (size_t k = 0; k < l.size() && !again; ++k) if (i != k) {
            Side t = l[k]; if (near(l[i].b, t.b) || near(l[i].a, t.a)) std::swap(t.a, t.b); const V2 x = l[i].dir(), y = t.dir();
            if (near(l[i].b, t.a) && std::fabs(x.x * y.y - x.y * y.x) < 1e-6 && x.x * y.x + x.y * y.y > 0) { l[i].b = t.b; l.erase(l.begin() + (std::ptrdiff_t)k); again = true; }
        }
    }
    const Outline o(hole, a); for (auto& s : l) { const V2 d = s.dir(), m = s.at(s.length() / 2); s.out = {d.y, -d.x}; if (o.in({m.x + s.out.x * 0.01, m.y + s.out.y * 0.01})) s.out = {-d.y, d.x}; }
    return l;
}
}
void addClips(Lidded& out, const LidSpec& s, const std::vector<TopoDS_Shape>& holes, const gp_Ax3& a) {
    const LidClips& q = s.clips; const double gap = s.gap, reach = q.hook + gap, lead = 1.5 * reach, flat = 0.4, hook = lead + flat + reach, least = 3;   // least: the shortest part of the arm that bends
    if (q.length != 0 && !(q.length >= hook + least && q.length <= 1000)) fail("The clip is too short for its hook. Use a longer clip or a smaller hook");
    const double need = q.width + 3, deep = q.thickness + gap + q.hook;   // need: the length of the wall, with the spaces beside the arm. deep: the space for the arm when it bends
    std::vector<Side> sides; std::vector<size_t> from; for (size_t i = 0; i < holes.size(); ++i) for (auto& x : sidesOf(holes[i], a)) if (x.length() >= need) { sides.push_back(x); from.push_back(i); }
    if (sides.empty()) fail("A clip needs a straight wall. Use a narrower clip or a different type of lid");
    std::vector<Clip> all; std::vector<Group> groups;
    if (q.automatic) {   // The two opposite walls with the largest common length
        double best = 0; size_t one = 0, two = 0; double lo = 0, hi = 0;
        for (size_t i = 0; i < sides.size(); ++i) for (size_t k = i + 1; k < sides.size(); ++k) if (from[i] == from[k] && sides[i].out.x * sides[k].out.x + sides[i].out.y * sides[k].out.y < -0.9999) {
            const double u = sides[i].along(sides[k].a), v = sides[i].along(sides[k].b), l = std::max(0.0, std::min(u, v)), h = std::min(sides[i].length(), std::max(u, v)); const V2 m = sides[i].at((l + h) / 2), n = sides[k].at(sides[k].along(m));
            if (h - l >= need && h - l > best + 1e-6 && std::hypot(m.x - n.x, m.y - n.y) > 2 * deep + 1) { best = h - l; one = i; two = k; lo = l; hi = h; }
        }
        if (best <= 0) for (size_t i = 0; i < holes.size() && all.size() < 3; ++i) { all.clear(); for (size_t k = 0; k < sides.size(); ++k) if (from[k] == i) all.push_back({sides[k].at(sides[k].length() / 2), sides[k]}); }   // For example a box with three or five sides: one clip at each wall
        if (best <= 0 && all.size() < 3) fail("There are no two opposite straight walls for the clips. Set the places of the clips, or use a different type of lid");
        const int n = best <= 0 ? 0 : std::max(1, (int)((hi - lo) / 80) + ((hi - lo) >= 80 ? 1 : 0));   // One clip for a short wall, and two or more for a long wall
        for (int i = 0; i < n; ++i) { const V2 p = sides[one].at(lo + (hi - lo) * (i + 0.5) / n); all.push_back({p, sides[one]}); all.push_back({sides[two].at(sides[two].along(p)), sides[two]}); groups.push_back({{all.end() - 2, all.end()}, ((hi - lo) / n - need) / 2}); }
        if (!n) for (auto& c : all) groups.push_back({{c}, (c.side.length() - need) / 2});
    } else for (V2 p : q.at) {   // Each clip goes to the nearest wall that is long enough.
        double best = 1e300; Clip c{}; for (auto& x : sides) { const V2 m = x.at(std::clamp(x.along(p), need / 2, x.length() - need / 2)); if (const double d = std::hypot(m.x - p.x, m.y - p.y); d < best) { best = d; c = {m, x}; } }
        all.push_back(c);
    }
    if (all.empty()) fail("Set one clip or more");
    out.at.clear(); for (auto& c : all) out.at.push_back(c.p);
    auto frame = [&](const Clip& c) { return gp_Ax2(on(a, c.p, 0), gp_Dir(a.Direction()), gp_Dir(gp_Vec(a.XDirection()) * -c.side.out.y + gp_Vec(a.YDirection()) * c.side.out.x).Reversed()); };   // Y = Z x X goes out.
    auto block = [&](const gp_Ax2& f, double x, double y0, double y1, double z0, double z1) { gp_Ax2 at = f; at.Translate(gp_Vec(f.XDirection()) * -x + gp_Vec(f.YDirection()) * y0 + gp_Vec(f.Direction()) * z0); return TopoDS_Shape(BRepPrimAPI_MakeBox(at, 2 * x, y1 - y0, z1 - z0).Shape()); };
    auto point = [&](const gp_Ax2& f, double x, double y, double z) { return f.Location().Translated(gp_Vec(f.XDirection()) * x + gp_Vec(f.YDirection()) * y + gp_Vec(f.Direction()) * z); };
    Mesh box = tessellate(out.box, 0.02); if (box.bvh.nodes.empty()) buildBvh(box); auto ray = [&](const gp_Pnt& p, const gp_Vec& d) { return rayMesh(box, {p.X(), p.Y(), p.Z()}, {d.X(), d.Y(), d.Z()}); };
    struct Space { double low = 1e300, high = 0; };   // The space below an arm
    auto below = [&](const Clip& c) { Space o; const gp_Ax2 f = frame(c); for (int i = -4; i <= 4; ++i) for (int k = 0; k <= 4; ++k) { const MeshHit h = ray(point(f, q.width / 2 * i / 4, -gap - 1e-3 - (deep - gap) * k / 4, -1e-3), -gp_Vec(f.Direction())); if (h.tri >= 0) { o.low = std::min(o.low, h.t); o.high = std::max(o.high, h.t); } } return o; };
    // The opening. The upper side of the hook goes through Y = 0 at -bends - gap.
    auto topOf = [&](double length) { return hook - length - gap + gap / 2; }; auto bottomOf = [&](double length) { return -length + lead * gap / reach - gap; };
    struct Wall { const char* error = nullptr; double far = 0; TopoDS_Shape space; };
    auto wallAt = [&](const Clip& c, double length, double beside = 0) {
        Wall o; const gp_Ax2 f = frame(c); const gp_Vec y(f.YDirection()); double wall = 1e300; const double top = topOf(length), bottom = bottomOf(length);
        for (int i = -3; i <= 3; ++i) for (double z : {top, (top + bottom) / 2, bottom}) {
            const double x = (q.width / 2 + gap + beside) * i / 3; const MeshHit in = ray(point(f, x, -0.05, z), y), end = ray(point(f, x, 0.05, z), y);
            if (in.tri < 0 || std::fabs(in.t - 0.05) > 0.03 || end.tri < 0 || end.n.x * y.X() + end.n.y * y.Y() + end.n.z * y.Z() < 0) { o.error = "The wall behind a clip is not flat. Move the clip or use a shorter clip"; return o; } wall = std::min(wall, end.t + 0.05); o.far = std::max(o.far, end.t + 0.05);
        }
        if (wall < (q.hidden ? reach + 0.4 : q.hook)) { o.error = q.hidden ? "The wall is too thin for a hidden opening. Use a smaller hook or an opening through the wall" : "The wall is too thin for the hook. Use a smaller hook"; return o; }
        o.space = block(f, q.width / 2, -deep, std::min(-gap / 2, -1e-3), -length, -1e-3); if (overlaps(out.box, o.space)) o.error = "A clip hits the box when it bends. Move the clip or use a shorter clip";
        return o;
    };
    Space room; for (auto& c : all) { const Space o = below(c); room.low = std::min(room.low, o.low); room.high = std::max(room.high, o.high); }
    double length = q.length > 0 ? q.length : std::min(12.0, room.low - 0.3);
    auto fits = [&](const Clip& c, double l, double beside) { return l <= below(c).low - 0.1 && !wallAt(c, l, beside).error; };
    if (!groups.empty() && (length < hook + least || std::any_of(all.begin(), all.end(), [&](auto& c) { return !fits(c, length, 0); }))) {   // A hole or a rib is at a usual place. Look for the nearest good places, and then for a shorter clip.
        constexpr double kMove = 1; const double low = hook + least + 0.01, high = std::min(12.0, room.high - 0.3);
        for (double l : q.length > 0 ? std::vector{q.length} : std::vector{high, (high + low) / 2, low}) {
            if (l < hook + least) continue;
            std::vector<Clip> found;
            for (auto& g : groups) {
                const V2 d = g.clips[0].side.dir(); const size_t had = found.size();
                for (int i = 0; i <= 2 * (int)(g.free / kMove) && found.size() == had; ++i) {
                    const double t = (i % 2 ? 1 : -1) * ((i + 1) / 2) * kMove; std::vector<Clip> now = g.clips; for (auto& c : now) c.p = {c.p.x + d.x * t, c.p.y + d.y * t};
                    if (std::all_of(now.begin(), now.end(), [&](auto& c) { return fits(c, l, 1); })) found.insert(found.end(), now.begin(), now.end());
                }
                if (found.size() == had) break;
            }
            if (found.size() == all.size()) { all = found; length = l; room = {1e300, 0}; out.at.clear(); for (auto& c : all) out.at.push_back(c.p); break; }
        }
    }
    if (length < hook + least || length > room.low - 0.1) fail(room.high > hook + least + 0.3 && room.high > room.low + 0.5 && (q.length <= 0 || q.length < room.high - 0.1) ? "A clip hits the box when it bends. Move the clip or use a shorter clip" : "The box is too low for this clip. Use a shorter clip or a smaller hook");
    const double bends = length - hook, top = topOf(length), bottom = bottomOf(length); out.length = length; out.bend = 150 * q.thickness * q.hook / (bends * bends);   // The stretch at the root of an arm with a constant section
    std::vector<TopoDS_Shape> spaces;
    for (auto& c : all) {
        const gp_Ax2 f = frame(c); const Wall wall = wallAt(c, length); if (wall.error) fail(wall.error); const double far = wall.far; const TopoDS_Shape& space = wall.space;
        for (auto& o : spaces) if (overlaps(o, space)) fail("Two clips are too near to each other"); spaces.push_back(space);
        out.lid = boolean(out.lid, block(f, q.width / 2 + 1, -gap - s.width - 0.1, 0.1, -s.lip - 1, 0), '-');   // The edge has a space at each arm, so that the full arm bends.
        BRepBuilderAPI_MakePolygon w; const double x = -q.width / 2; for (auto [u, v] : {std::pair{-gap - q.thickness, 0.0}, {-gap - q.thickness, -length}, {-gap, -length}, {q.hook, lead - length}, {q.hook, lead + flat - length}, {-gap, hook - length}, {-gap, 0.0}}) w.Add(point(f, x, u, v));
        w.Close(); out.lid = boolean(out.lid, BRepPrimAPI_MakePrism(BRepBuilderAPI_MakeFace(w.Wire(), true).Face(), gp_Vec(f.XDirection()) * q.width).Shape(), '+');
        out.box = boolean(out.box, block(f, q.width / 2 + std::max(gap, 0.1), -0.01, q.hidden ? reach : far + 0.1, bottom, top), '-');
    }
}
}
