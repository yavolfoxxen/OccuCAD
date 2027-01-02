// SPDX-License-Identifier: LGPL-2.1-or-later
// Tests of the mesh library. Usage: mesh_tests [number of random runs] [first number]
#include "mesh.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <random>
using namespace occumesh;
static int checks = 0, failed = 0;
static void ok(bool c, const std::string& t) { ++checks; if (!c) { ++failed; std::printf("FAIL %s\n", t.c_str()); } }
static void near(double a, double b, const std::string& t, double e = 1e-6) { ++checks; if (!(std::fabs(a - b) <= e * std::max(1.0, std::fabs(b)))) { ++failed; std::printf("FAIL %s: %.9g, not %.9g\n", t.c_str(), a, b); } }
static bool fails(const std::function<void()>& f) { try { f(); } catch (const Error&) { return true; } return false; }
static Selection faces(std::set<int> f) { Selection s; s.kind = Kind::Face; s.faces = std::move(f); return s; }
static Selection edges(std::set<Edge> e) { Selection s; s.kind = Kind::Edge; s.edges = std::move(e); return s; }
static Selection points(std::set<int> p) { Selection s; s.kind = Kind::Point; s.points = std::move(p); return s; }
static int faceAt(const Mesh& m, V n) { int b = 0; double d = -2; for (size_t f = 0; f < m.faces.size(); ++f) if (double k = dot(m.normal(f), n); k > d + 1e-9) { d = k; b = (int)f; } return b; }
static Edge edgeNear(const Mesh& m, V p) { Edge b; double d = 1e30; const Topology t(m); for (auto& [e, f] : t.edges) if (double k = length((m.points[(size_t)e.first] + m.points[(size_t)e.second]) * 0.5 - p); k < d) { d = k; b = e; } return b; }
static bool solid(const Mesh& m) { return check(m).closed() && m.volume() > 0; }

static void shapes() {
    near(box({10, 20, 30}, 1).volume(), 6000, "box"); near(box({10, 20, 30}, 4).volume(), 6000, "box with parts"); ok(box({1, 1, 1}, 3).faces.size() == 54, "faces of the box");
    for (auto& m : {box({1, 2, 3}, 3), ball(5, 6), cylinder(3, 4, 12), cone(3, 4, 12), torus(10, 3, 16, 8)}) { ok(solid(m), "shape is closed"); ok(!crossing(m), "shape does not cross itself"); ok(check(m).loose == 0, "no loose points"); }
    near(ball(5, 40).volume(), 4.0 / 3 * 3.14159265 * 125, "ball", 0.003); near(cylinder(3, 4, 6).volume(), 6 * 0.5 * 9 * std::sin(3.14159265358979 / 3) * 4, "six sides");
    ok(check(sheet(4, 4, 2)).open == 8, "open edges of a sheet"); ok(fails([] { box({0, 1, 1}, 1); }), "size 0");
}
static void moving() {
    Mesh m = box({10, 10, 10}, 1); const int top = faceAt(m, {0, 0, 1}); Affine up; up.t = {0, 0, 5};
    Mover(m, faces({top}), 0, -1, {}).apply(m, up); near(m.volume(), 1500, "move a face");
    Mover(m, points({m.faces[(size_t)top][0]}), 0, -1, {}).apply(m, up); near(m.volume(), 1500 + 500.0 / 3, "move a point", 0.26);
    m = box({10, 10, 10}, 4); const auto was = m; Selection s = points({}); for (size_t i = 0; i < m.points.size(); ++i) if (length(m.points[i] - V{0, 0, 5}) < 1e-9) s.points.insert((int)i);
    Mover(m, s, 6, -1, {}).apply(m, up); double most = 0; int n = 0; for (size_t i = 0; i < m.points.size(); ++i) { const double d = m.points[i].z - was.points[i].z; most = std::max(most, d); n += d > 0; ok(d >= 0 && d <= 5, "weight"); } near(most, 5, "middle of the soft movement"); ok(n > 5 && n < 40, "points near the selection");
    // Mirror: the other side does the mirrored movement, and points in the middle stay there.
    m = box({10, 10, 10}, 2); s = faces({}); for (size_t f = 0; f < m.faces.size(); ++f) if (length(m.center(f) - V{5, 2.5, 2.5}) < 1e-9) s.faces.insert((int)f);
    Affine side; side.t = {3, 1, 0}; Mover(m, s, 0, 0, {5, 0, 0}).apply(m, side); for (auto& p : m.points) { bool found = false; for (auto& q : m.points) found |= length(V{-p.x, p.y, p.z} - q) < 1e-9; ok(found, "mirrored point"); }
    s = points({}); selectAll(m, s); Mover(m, s, 0, 0, {-5, 0, 0}).apply(m, side); double lo = 0, hi = 0; for (auto& p : m.points) { lo = std::min(lo, p.x); hi = std::max(hi, p.x); } near(lo, -hi, "all points with the mirror"); near(hi, 5, "the held side moves to the middle");
    m = box({10, 10, 10}, 1); s = {}; selectAll(m, s); auto d = pointNormals(m, s); const Mover k(m, s, 0, -1, {}); k.slide(m, d, 1); near(m.volume(), 1728, "larger by the same distance on each side");
}
static void extruding() {
    Mesh m = box({10, 10, 10}, 1); Selection s = faces({faceAt(m, {0, 0, 1})}); extrude(m, s, 5, false); near(m.volume(), 1500, "extrude"); ok(solid(m) && m.faces.size() == 10 && s.size() == 1, "extrude is closed");
    extrude(m, s, -2, false); near(m.volume(), 1300, "extrude into the solid");
    m = box({10, 10, 10}, 2); s = faces({}); for (size_t f = 0; f < m.faces.size(); ++f) if (m.normal(f).z > 0.9) s.faces.insert((int)f);
    Mesh one = m, each = m; Selection a = s, b = s; extrude(one, a, 4, false); near(one.volume(), 1400, "extrude four faces together"); ok(solid(one) && one.faces.size() == 24 + 8, "faces of the group"); extrude(each, b, 4, true); near(each.volume(), 1400, "extrude four faces, each"); ok(each.faces.size() == 24 + 16, "walls between the faces");
    m = sheet(10, 10, 2); selectAll(m, s = faces({})); extrude(m, s, 3, false); near(m.volume(), 300, "a sheet becomes a solid"); ok(solid(m) && check(m).loose == 0, "the solid from a sheet is closed");
    m = sheet(10, 10, 2); selectAll(m, s = faces({})); extrude(m, s, -3, false); near(m.volume(), 300, "a sheet, down"); ok(solid(m), "the solid down is closed");
    m = sheet(10, 10, 1); s = edges({edgeNear(m, {5, 0, 0})}); extrude(m, s, 5, false); ok(m.faces.size() == 2 && check(m).turned == 0 && s.size() == 1, "extrude an open edge"); near(m.normal(1).z, 1, "direction of the new face"); double hi = 0; for (auto& p : m.points) hi = std::max(hi, p.x); near(hi, 10, "length of the new face");
    m = box({1, 1, 1}, 1); s = edges({edgeNear(m, {0.5, 0.5, 0})}); ok(fails([&] { extrude(m, s, 1, false); }), "extrude a closed edge"); selectAll(m, s = faces({})); ok(fails([&] { extrude(m, s, 1, false); }), "extrude all");
}
static void insetting() {
    Mesh m = box({10, 10, 10}, 1); Selection s = faces({faceAt(m, {0, 0, 1})}); inset(m, s, 2, false); near(m.volume(), 1000, "inset"); ok(solid(m) && m.faces.size() == 10, "inset faces"); extrude(m, s, -5, false); near(m.volume(), 1000 - 36 * 5, "pocket"); ok(solid(m) && !crossing(m), "pocket is closed");
    ok(fails([&] { inset(m, s, 3, false); }), "inset too large"); ok(fails([&] { inset(m, s, 0, false); }), "inset 0");
    m = box({10, 10, 10}, 2); s = faces({}); for (size_t f = 0; f < m.faces.size(); ++f) if (m.normal(f).z > 0.9) s.faces.insert((int)f); Mesh e = m; Selection t = s; inset(m, s, 1, false); extrude(m, s, 1, false); near(m.volume(), 1064, "inset of a group"); inset(e, t, 1, true); extrude(e, t, 1, true); near(e.volume(), 1000 + 4 * 9, "inset of each face"); ok(solid(m) && solid(e), "groups are closed");
}
static void bevelling() {
    Mesh m = box({10, 10, 10}, 1); Selection s = edges({edgeNear(m, {5, 5, 0})}); near(largestBevel(m, s), 9.8, "largest width"); bevel(m, s, 2); near(m.volume(), 1000 - 20, "bevel one edge"); ok(solid(m) && m.faces.size() == 7 && s.size() == 1, "faces of one bevel");
    m = box({10, 10, 10}, 1); selectAll(m, s = edges({})); bevel(m, s, 1); ok(solid(m) && m.faces.size() == 26 && !crossing(m), "bevel all edges"); near(m.volume(), 1000 - 12 * 8 * 0.5 - 8 * (1 - 1.0 / 6), "volume of all bevels");   // At each corner, 1/6 of the small cube stays.
    m = box({10, 10, 10}, 1); s = faces({faceAt(m, {0, 0, 1})}); bevel(m, s, 1); ok(solid(m) && m.faces.size() == 10, "bevel the edges of a face"); near(m.volume(), 1000 - 10 * (100 - (100 + 81 + 64 + 0.0) / 3) / 10 + 0, "volume of the top bevel", 0.05);
    m = box({10, 10, 10}, 2); s = edges({edgeNear(m, {0, 2.5, 5})}); bevel(m, s, 1); ok(solid(m), "bevel an edge in a flat side"); near(m.volume(), 1000, "a flat bevel does not change the volume");
    m = box({10, 10, 10}, 2); s = edges({edgeNear(m, {5, 2.5, 5}), edgeNear(m, {5, -2.5, 5})}); bevel(m, s, 1); ok(solid(m), "bevel a line of edges"); near(m.volume(), 995, "volume of the line");
    m = box({10, 10, 10}, 1); s = edges({edgeNear(m, {5, 5, 0})}); ok(fails([&] { bevel(m, s, 9.9); }), "bevel too large"); ok(m.faces.size() == 6, "an error changes nothing");
    m = sheet(1, 1, 1); s = edges({edgeNear(m, {0.5, 0, 0})}); ok(fails([&] { bevel(m, s, 0.1); }), "bevel an open edge");
}
static void cutting() {
    Mesh m = box({10, 10, 10}, 1); Selection s; const Edge e = edgeNear(m, {5, 5, 0}); ok(loopCutLines(m, e, 2, 0.5).size() == 2 && loopCutLines(m, e, 1, 0.5)[0].size() == 5, "lines of the loop cut"); loopCut(m, s, e, 1, 0.5); near(m.volume(), 1000, "loop cut"); ok(solid(m) && m.faces.size() == 10 && s.size() == 4, "faces of the loop cut");
    loopCut(m, s, edgeNear(m, {5, 0, 5}), 3, 0.5); near(m.volume(), 1000, "three cuts"); ok(solid(m) && m.faces.size() == 10 + 18, "faces of three cuts");
    m = cylinder(5, 10, 8); loopCut(m, s, edgeNear(m, {5, 0, 0}), 1, 0.25); ok(solid(m) && m.faces.size() == 18, "loop cut around a cylinder"); loopCut(m, s, edgeNear(m, m.points[0] * 0.5 + m.points[1] * 0.5), 1, 0.5); ok(solid(m), "the cut stops at the end faces"); near(m.volume(), cylinder(5, 10, 8).volume(), "volume of the cylinder");
    m = box({10, 10, 10}, 1); auto& top = m.faces[(size_t)faceAt(m, {0, 0, 1})]; s = points({top[0], top[2]}); connect(m, s); ok(solid(m) && m.faces.size() == 7 && s.size() == 1, "connect two corners"); s = points({m.faces[0][0], m.faces[0][1]}); ok(fails([&] { connect(m, s); }), "connect adjacent corners");
    m = box({10, 10, 10}, 1); s = faces({0}); divide(m, s); ok(solid(m) && m.faces.size() == 9 && s.size() == 4, "divide a face"); near(m.volume(), 1000, "divide");
    m = box({10, 10, 10}, 1); s = edges({edgeNear(m, {5, 5, 0})}); divide(m, s); ok(solid(m) && m.points.size() == 9 && s.kind == Kind::Point && s.size() == 1, "divide an edge"); const int p = *s.points.begin(); dissolve(m, s); ok(solid(m) && m.points.size() == 8, "dissolve the point again"); ok(p == 8, "number of the new point");
    m = box({10, 10, 10}, 1); planeCut(m, s, {0, 0, 1}, {0, 0, 1}); ok(solid(m) && m.faces.size() == 10 && s.size() == 4, "plane cut"); planeCut(m, s, {1, 0, 0}, {1, 0.3, 0.2}); ok(solid(m), "inclined cut"); near(m.volume(), 1000, "volume after cuts");
    m = ball(5, 6); planeCut(m, s, {0.1, 0.2, 0.3}, {1, 2, 3}); ok(solid(m), "cut a ball"); m = box({10, 10, 10}, 1); ok(fails([&] { planeCut(m, s, {0, 0, 20}, {0, 0, 1}); }), "cut beside the mesh");
    m = box({10, 10, 10}, 1); planeCut(m, s, {0, 0, 0}, {1, 1, 0}); ok(solid(m) && m.faces.size() == 8, "cut through corners");
}
static void deleting() {
    Mesh m = box({10, 10, 10}, 1); Selection s = faces({faceAt(m, {0, 0, 1})}); remove(m, s); ok(check(m).open == 4 && m.points.size() == 8 && s.empty(), "delete a face"); selectOpen(m, s); ok(s.size() == 4, "select open edges"); Mesh k = m; Selection t = s; fill(m, s, {0, 0, 1}); ok(solid(m) && s.size() == 1, "fill the hole from edges"); near(m.volume(), 1000, "filled"); t = converted(k, t, Kind::Point); fill(k, t, {0, 0, -1}); ok(solid(k), "fill the hole from points");
    s = points({0}); remove(m, s); ok(m.faces.size() == 3 && m.points.size() == 7, "delete a point"); ok(closeHoles(m, s) == 1 && solid(m), "close holes"); m = box({1, 1, 1}, 1); s = edges({edgeNear(m, {0.5, 0.5, 0})}); remove(m, s); ok(m.faces.size() == 4, "delete an edge"); ok(closeHoles(m, s) > 0 && solid(m), "close the hole of two faces"); near(m.volume(), 1, "a corner over an edge comes back", 0.6);
    m = box({10, 10, 10}, 2); s = edges({}); for (Edge e : {edgeNear(m, {2.5, 0, 5}), edgeNear(m, {-2.5, 0, 5}), edgeNear(m, {0, 2.5, 5}), edgeNear(m, {0, -2.5, 5})}) s.edges.insert(e); dissolve(m, s); ok(solid(m) && m.faces.size() == 21, "dissolve edges"); near(m.volume(), 1000, "dissolve");
    m = box({10, 10, 10}, 2); s = faces({}); for (size_t f = 0; f < m.faces.size(); ++f) if (m.normal(f).z > 0.9) s.faces.insert((int)f); dissolve(m, s); ok(solid(m) && m.faces.size() == 21 && s.size() == 1, "dissolve faces");
    m = box({10, 10, 10}, 1); s = points({0}); dissolve(m, s); ok(solid(m) && m.faces.size() == 4, "dissolve a corner"); m = box({1, 1, 1}, 1); selectAll(m, s = faces({})); ok(fails([&] { dissolve(m, s); }), "dissolve all");
    m = box({10, 10, 10}, 1); s = edges({edgeNear(m, {5, 5, 0})}); merge(m, s); ok(solid(m) && m.points.size() == 7 && m.faces.size() == 6, "merge an edge"); m = box({10, 10, 10}, 1); s = faces({0}); merge(m, s); ok(solid(m) && m.points.size() == 5 && m.faces.size() == 5, "merge a face to a point"); near(m.volume(), 1000.0 / 3, "pyramid");
    m = box({1, 1, 1}, 1); s = points({0, 7}); merge(m, s); ok(m.points.size() == 7, "merge distant points");
    m = box({10, 10, 10}, 1); joinMesh(m, s, m); s = {}; ok(weld(m, s, 0.01) == 8, "weld"); ok(m.points.size() == 8, "points after weld");
}
static void joining() {
    Mesh m = box({10, 10, 10}, 1), o = box({4, 4, 10}, 1); for (auto& p : o.points) p.z += 20; Selection s; joinMesh(m, s, o); ok(s.size() == 6, "the new mesh is selected"); s = faces({}); for (size_t f = 0; f < m.faces.size(); ++f) { const V c = m.center(f); if (std::fabs(c.z - 5) < 1e-6 && m.normal(f).z > 0.9) s.faces.insert((int)f); if (std::fabs(c.z - 15) < 1e-6 && m.normal(f).z < -0.9) s.faces.insert((int)f); }
    Mesh a = m; Selection t = s; bridge(m, s); ok(solid(m) && m.faces.size() == 14 && s.size() == 4, "bridge two faces"); near(m.volume(), 1000 + 160 + 10.0 / 3 * (100 + 16 + 40), "volume of the bridge");
    remove(a, t); selectOpen(a, t); bridge(a, t); ok(solid(a), "bridge two holes"); near(a.volume(), m.volume(), "the same bridge");
    m = cylinder(5, 2, 12); o = cylinder(3, 2, 7); for (auto& p : o.points) p.z += 10; joinMesh(m, s, o); s = faces({}); for (size_t f = 0; f < m.faces.size(); ++f) { const V c = m.center(f); if ((std::fabs(c.z - 1) < 1e-6 && m.normal(f).z > 0.9) || (std::fabs(c.z - 9) < 1e-6 && m.normal(f).z < -0.9)) s.faces.insert((int)f); } bridge(m, s); ok(solid(m) && s.size() == 19 && !crossing(m), "bridge 12 to 7 sides");
    m = box({10, 10, 10}, 3); s = faces({}); for (size_t f = 0; f < m.faces.size(); ++f) if (length(m.center(f) - V{0, 0, 5}) < 1e-6 || length(m.center(f) - V{0, 0, -5}) < 1e-6) s.faces.insert((int)f); bridge(m, s); ok(solid(m), "a hole through a box"); near(m.volume(), 1000 - 1000.0 / 9, "volume with the hole");
}
static void other() {
    Mesh m = box({10, 10, 10}, 1); Selection s = faces({0, 3}); flip(m, s); ok(check(m).turned > 0, "turned faces"); outward(m); ok(solid(m), "outward"); selectAll(m, s); flip(m, s); near(m.volume(), -1000, "inside out"); outward(m); near(m.volume(), 1000, "outward again");
    m = box({10, 10, 10}, 4); s = faces({}); for (size_t f = 0; f < m.faces.size(); ++f) if (m.normal(f).z > 0.9) s.faces.insert((int)f); Mesh w = m; int k = 0; for (int i : pointsOf(m, s)) m.points[(size_t)i].z += ((k++ * 7) % 5 - 2) * 0.05; flatten(m, s); double lo = 1e9, hi = -1e9; for (int i : pointsOf(m, s)) { lo = std::min(lo, m.points[(size_t)i].z); hi = std::max(hi, m.points[(size_t)i].z); } ok(hi - lo < 1e-9, "flatten");
    relax(m, s, 0.5); ok(solid(m), "relax");
    m = box({10, 10, 10}, 1); s = faces({faceAt(m, {1, 0, 0})}); extrude(m, s, 5, false); near(m.volume(), 1500, "one side"); symmetrize(m, s, 0, true); ok(solid(m), "symmetric"); near(m.volume(), 2000, "two sides"); m = box({10, 10, 10}, 1); Affine a; a.t = {20, 0, 0}; for (auto& p : m.points) p = a(p); symmetrize(m, s, 0, true); ok(solid(m) && m.points.size() == 16, "a copy without contact"); near(m.volume(), 2000, "two boxes");
    m = box({10, 10, 10}, 1); s = faces({0, 1}); duplicate(m, s); ok(m.faces.size() == 8 && s.size() == 2, "duplicate");
    m = box({10, 10, 10}, 1); s = {}; addPoint(m, s, {0, 0, 20}); ok(check(m).loose == 1, "loose point"); { Selection top = faces({faceAt(m, {0, 0, 1})}); const Edge side = edgeNear(m, {5, 0, 5}); const V p = m.points[8]; remove(m, top); ok(check(m).loose == 1, "a loose point stays"); int i = 0; while (length(m.points[(size_t)i] - p) > 1e-9) ++i; s = points({i, side.first, side.second}); } fill(m, s, {0, 0, 1}); ok(m.faces.size() == 6 && check(m).loose == 0, "a face from three points");
    cutEdge(m = box({10, 10, 10}, 1), s, edgeNear(box({10, 10, 10}, 1), {5, 5, 0}), 0.2); ok(solid(m) && m.points.size() == 9, "a point on an edge");
    m = box({10, 10, 10}, 1); for (auto& p : m.points) if (p.z > 0 && p.x > 0) p = {-8, p.y, 0}; ok(crossing(m), "crossing faces");
}
static void selecting() {
    Mesh m = box({10, 10, 10}, 4); Selection s = edges({edgeNear(m, {1.25, 0, 5})}); selectLoop(m, s); ok(s.size() == 16, "loop of edges: " + std::to_string(s.size())); s = edges({edgeNear(m, {1.25, 0, 5})}); selectRing(m, s); ok(s.size() == 16, "ring of edges");
    m = torus(10, 3, 16, 8); s = faces({0}); selectLoop(m, s); ok(s.size() == 16, "strip of faces"); s = faces({0, 1}); selectLoop(m, s); ok(s.size() == 8, "strip through two faces"); s = faces({0}); selectGrow(m, s); ok(s.size() == 9, "grow"); selectShrink(m, s); ok(s.size() == 1, "shrink"); selectInvert(m, s); ok(s.size() == 127, "invert"); selectInvert(m, s); selectLinked(m, s); ok(s.size() == 128, "linked");
    s = faces({faceAt(m, {1, 0, 0})}); const auto e = converted(m, s, Kind::Edge), p = converted(m, s, Kind::Point); ok(e.size() == 4 && p.size() == 4 && converted(m, e, Kind::Face).size() == 1 && converted(m, p, Kind::Face).size() == 1, "change the type");
    m = box({10, 10, 10}, 2); s = faces({}); for (size_t f = 0; f < m.faces.size(); ++f) if (length(m.center(f) - V{5, 2.5, 2.5}) < 1e-9) s.faces.insert((int)f); selectMirror(m, s, 0); ok(s.size() == 2, "mirrored selection"); s = points({}); selectSphere(m, s, {5, 5, 5}, 1, true); ok(s.size() == 1, "sphere");
    m = box({10, 10, 10}, 1); auto h = pick(m, Kind::Face, {0, 0, 50}, {0, 0, -1}, 0.1); ok(h && h.item == faceAt(m, {0, 0, 1}), "pick a face"); near(h.distance, 45, "distance"); h = pick(m, Kind::Point, {5.5, 5.5, 50}, {0, 0, -1}, 0.1); ok(h && m.points[(size_t)h.item].z == 5, "pick the point in front"); h = pick(m, Kind::Edge, {5.2, 0, 50}, {0, 0, -1}, 0.1); ok(h && h.at.z == 5, "pick the edge in front"); h = pick(m, Kind::Point, {0, 0, 50}, {0, 0, -1}, 0.01); ok(!h, "nothing near the ray");
}
static void surfaces() {
    Mesh m = box({10, 10, 10}, 1), s = smoothed(m, 3); ok(solid(s) && s.faces.size() == 6 * 64, "smooth surface"); ok(s.volume() < 600 && s.volume() > 300, "smooth volume"); for (auto& [e, f] : Topology(m).edges) m.sharp.insert(e); near(smoothed(m, 2).volume(), 1000, "all edges are sharp");
    m = cylinder(5, 10, 8); const Topology t(m); for (auto& [e, f] : t.edges) if (std::fabs(m.points[(size_t)e.first].z - m.points[(size_t)e.second].z) < 1e-9) m.sharp.insert(e); s = smoothed(m, 3); ok(solid(s), "smooth cylinder"); double hi = 0; for (auto& p : s.points) hi = std::max(hi, p.z); near(hi, 5, "the end stays flat"); ok(smoothed(sheet(1, 1, 1), 2).faces.size() == 16, "smooth sheet");
    auto soup = [](const Mesh& q) { std::vector<V> c; for (auto& x : triangulate(q)) for (int i : x) c.push_back(q.points[(size_t)i]); return c; };
    for (auto& q : {box({10, 10, 10}, 3), cylinder(5, 10, 24)}) { Mesh r = fromTriangles(soup(q), 1e-4); ok(solid(r), "from triangles"); near(r.volume(), q.volume(), "volume from triangles"); joinFlat(r, 0.5); ok(solid(r) && r.faces.size() == (q.points.size() == 48 ? 26u : 6u), "flat faces: " + std::to_string(r.faces.size())); near(r.volume(), q.volume(), "volume of flat faces"); }
    { Mesh q = box({10, 10, 10}, 3); Selection k = faces({}); for (size_t f = 0; f < q.faces.size(); ++f) if (std::fabs(q.center(f).z) > 4.9 && std::fabs(q.center(f).x) < 1 && std::fabs(q.center(f).y) < 1) k.faces.insert((int)f); bridge(q, k); Mesh r = fromTriangles(soup(q), 1e-4); joinFlat(r, 0.5); ok(solid(r) && !crossing(r), "flat faces with a hole"); near(r.volume(), q.volume(), "volume with a hole"); }
    { Mesh r = fromTriangles(soup(torus(10, 3, 24, 12)), 1e-4); joinQuads(r, 30); ok(solid(r) && r.faces.size() == 24 * 12, "faces with four corners: " + std::to_string(r.faces.size())); }
    { Mesh q = smoothed(ball(50, 30), 1), r = q; auto t0 = std::chrono::steady_clock::now(); reduce(r, 2000); const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); ok(solid(r) && r.faces.size() <= 2000 && !crossing(r), "reduce"); near(r.volume(), q.volume(), "volume after reduce", 0.01); std::printf("  reduce %zu triangles: %.0f ms\n", q.triangles(), ms); }
    { Mesh q = smoothed(box({20, 20, 20}, 6), 0), r = q; reduce(r, 12); ok(solid(r), "reduce a box"); near(r.volume(), 8000, "the box stays exact", 1e-3); }
    // A face that is not convex
    Mesh l; l.points = {{0, 0, 0}, {10, 0, 0}, {10, 2, 0}, {2, 2, 0}, {2, 10, 0}, {0, 10, 0}}; l.faces = {{0, 1, 2, 3, 4, 5}}; Selection k = faces({0}); extrude(l, k, 1, false); near(l.volume(), 36, "L shape"); double a = 0; Mesh tr; tr.points = l.points; for (auto& x : triangulate(l)) { a += length(cross(l.points[(size_t)x[1]] - l.points[(size_t)x[0]], l.points[(size_t)x[2]] - l.points[(size_t)x[0]])) / 2; } near(a, 72 + 40, "area of its triangles"); Mesh u = l; planeCut(u, k, {5, 0, 0}, {1, 0, 0}); planeCut(u, k, {0, 1, 0}, {0, 1, 0}); ok(solid(u) && !crossing(u), "cut the L shape"); near(u.volume(), 36, "volume of the cut L shape");
    Mesh c; c.points = {{0, 0, 0}, {10, 0, 0}, {10, 10, 0}, {7, 10, 0}, {7, 3, 0}, {3, 3, 0}, {3, 10, 0}, {0, 10, 0}}; c.faces = {{0, 1, 2, 3, 4, 5, 6, 7}}; planeCut(c, k, {0, 6, 0}, {0, 1, 0}); ok(c.faces.size() == 3 && check(c).crowded == 0, "cut a U shape: " + std::to_string(c.faces.size())); double area = 0; for (size_t f = 0; f < c.faces.size(); ++f) { Mesh q; q.points = c.points; q.faces = {c.faces[f]}; for (auto& x : triangulate(q)) area += dot(cross(q.points[(size_t)x[1]] - q.points[(size_t)x[0]], q.points[(size_t)x[2]] - q.points[(size_t)x[0]]), {0, 0, 1}) / 2; } near(area, 100 - 28, "area of the U shape");
}
static void sliding() {
    Mesh m = box({10, 10, 10}, 1); Selection s; loopCut(m, s, edgeNear(m, {5, 5, 0}), 1, 0.5); const Mesh was = m;   // A line around the box at z = 0
    near(std::fabs(slide(m, s, {5, 0, 0}, {0, 0, 2}, -1, -1)), 0.4, "slide up, part"); for (int i : pointsOf(m, s)) near(m.points[(size_t)i].z, 2, "slide up"); near(m.volume(), 1000, "slide keeps the shape"); ok(solid(m), "slide is closed");
    m = was; slide(m, s, {5, 0, 0}, {1, 0, -3}, -1, -1); for (int i : pointsOf(m, s)) near(m.points[(size_t)i].z, -3, "slide down");
    m = was; slide(m, s, {5, 0, 0}, {0, 0, 2}, 0.5, -1); for (int i : pointsOf(m, s)) near(m.points[(size_t)i].z, 2.5, "slide a typed part"); m = was; slide(m, s, {5, 0, 0}, {0, 0, 50}, -1, -1); ok(solid(m) && !crossing(m), "slide stops before the next edge");
    m = box({10, 10, 10}, 1); s = faces({faceAt(m, {0, 0, 1})}); selectBorder(m, s); ok(s.size() == 4, "border of a face"); Mesh k = m; slide(k, s, {5, 0, 5}, {0, 0, -2}, -1, -1); near(k.volume(), 800, "slide the top border down"); k = m; slide(k, s, {5, 0, 5}, {-1, 0, 0}, -1, -1); ok(solid(k), "slide the top border inwards"); near(k.volume(), 10.0 / 3 * (100 + 80 + 64), "a smaller top");
    m = box({10, 10, 10}, 1); s = points({m.faces[(size_t)faceAt(m, {0, 0, 1})][0]}); const V p = m.points[(size_t)*s.points.begin()]; slide(m, s, p, {0.1, 0.2, -3}, -1, -1); near(m.points[(size_t)*s.points.begin()].z, 2, "slide a point"); near(length(m.points[(size_t)*s.points.begin()] - p), 3, "the point stays on the edge"); ok(fails([&] { slide(m, s, p, {}, 0.5, -1); }), "slide without a direction");
    m = box({10, 10, 10}, 2); s = edges({edgeNear(m, {2.5, 0, 5}), edgeNear(m, {-2.5, 0, 5}), edgeNear(m, {0, 2.5, 5})}); ok(fails([&] { slide(m, s, {}, {1, 0, 0}, -1, -1); }), "slide edges with a branch"); ok(fails([&] { Selection f = faces({0}); slide(m, f, {}, {1, 0, 0}, -1, -1); }), "slide faces");
    // Mirror: the two lines at x = +-2.5 move in opposite directions.
    m = box({10, 10, 10}, 4); s = edges({edgeNear(m, {2.5, 1.25, 5})}); selectLoop(m, s); selectMirror(m, s, 0); ok(s.size() == 32, "two lines"); slide(m, s, {2.5, 0, 5}, {1, 0, 0}, -1, 0); for (int i : pointsOf(m, s)) near(std::fabs(m.points[(size_t)i].x), 3.5, "slide with the mirror"); ok(solid(m), "the mirrored slide is closed");
    m = sheet(10, 10, 2); s = edges({edgeNear(m, {5, 2.5, 0}), edgeNear(m, {5, -2.5, 0})}); slide(m, s, {5, 0, 0}, {-2, 0, 0}, -1, -1); for (int i : pointsOf(m, s)) near(m.points[(size_t)i].x, 3, "slide the border of a sheet");
}
static void knifing() {
    Mesh m = box({10, 10, 10}, 1); Selection s; const Edge a = edgeNear(m, {5, 0, 5}), b = edgeNear(m, {-5, 0, 5}), c = edgeNear(m, {0, 0, -5}); const int p = knife(m, s, -1, -1, a, 0.5, -1); ok(m.points.size() == 9 && m.faces.size() == 6, "knife: the first point"); const int q = knife(m, s, p, -1, b, 0.5, -1); ok(m.faces.size() == 7 && solid(m) && s.points == std::set<int>{q}, "knife: a cut"); near(m.volume(), 1000, "volume after the knife");
    ok(fails([&] { knife(m, s, p, -1, c, 0.5, -1); }) && m.points.size() == 10, "knife: a different face"); knife(m, s, q, a.first, {-1, -1}, 0, -1); ok(m.faces.size() == 8 && solid(m), "knife to a point"); knife(m, s, a.first, p, {-1, -1}, 0, -1); ok(m.faces.size() == 8, "knife along an edge"); ok(fails([&] { knife(m, s, a.first, a.second, {-1, -1}, 0, -1); }), "knife with no area");
    m = box({10, 10, 10}, 2); int k = knife(m, s, -1, -1, edgeNear(m, {2.5, 5, 5}), 0.3, 0); knife(m, s, k, -1, edgeNear(m, {2.5, 0, 5}), 0.7, 0); ok(solid(m) && m.faces.size() == 26, "knife with the mirror: " + std::to_string(m.faces.size())); for (auto& u : m.points) { bool found = false; for (auto& v : m.points) found |= length(V{-u.x, u.y, u.z} - v) < 1e-9; ok(found, "mirrored point of the knife"); }
    m = box({10, 10, 10}, 1); k = knife(m, s, -1, -1, edgeNear(m, {0, 5, 5}), 0.3, 0); ok(m.points.size() == 10, "the two points on one edge"); knife(m, s, k, -1, edgeNear(m, {0, -5, 5}), 0.3, 0); ok(solid(m) && m.faces.size() == 8, "two cuts in one face: " + std::to_string(m.faces.size()));
}
static void rounding() {
    Mesh m = box({10, 10, 10}, 4); Selection s = faces({}); for (size_t f = 0; f < m.faces.size(); ++f) if (const V c = m.center(f); c.z > 4.9 && std::fabs(c.x) < 2.5 && std::fabs(c.y) < 2.5) s.faces.insert((int)f); ok(s.size() == 4, "four faces");
    const double r = circleRadius(m, s); near(r, (2.5 + 2.5 * std::sqrt(2)) / 2, "mean radius"); circle(m, s, 3); Selection b = s; selectBorder(m, b); for (int i : pointsOf(m, b)) { near(std::hypot(m.points[(size_t)i].x, m.points[(size_t)i].y), 3, "on the circle"); near(m.points[(size_t)i].z, 5, "in the plane"); } extrude(m, s, 2, false); ok(solid(m), "a round pin"); near(m.volume(), 1000 + 2 * 8 * 0.5 * 9 * std::sin(3.14159265358979 / 4), "volume of the pin");
    m = box({10, 10, 10}, 4); circle(m, converted(m, b, Kind::Point), 3); ok(solid(m), "a circle from points"); ok(fails([&] { circle(m, edges({edgeNear(m, {1.25, 0, 5})}), 3); }), "a circle from one edge"); ok(fails([&] { circle(m, s, 0); }), "radius 0");
    m = box({10, 10, 10}, 1); s = faces({faceAt(m, {0, 0, 1})}); poke(m, s); ok(solid(m) && m.faces.size() == 9 && s.kind == Kind::Point && s.size() == 1, "point in a face"); m.points[(size_t)*s.points.begin()].z += 3; near(m.volume(), 1100, "pyramid on the box");
    m = box({10, 10, 10}, 2); s = {}; splitTriangles(m, s); ok(solid(m) && m.faces.size() == 48, "all triangles"); near(m.volume(), 1000, "volume of the triangles"); m = box({10, 10, 10}, 2); s = faces({0, 5}); splitTriangles(m, s); ok(solid(m) && m.faces.size() == 26 && s.size() == 4, "triangles of two faces");
}
static void choosing() {
    Mesh m = box({10, 10, 10}, 4); Selection s = faces({faceAt(m, {0, 0, 1})}); selectFlat(m, s, 5); ok(s.size() == 16, "flat area"); m = cylinder(5, 10, 24); s = faces({faceAt(m, {1, 0, 0})}); selectFlat(m, s, 20); ok(s.size() == 3, "flat area of a round surface: " + std::to_string(s.size())); selectCorners(m, s, 30); ok(s.size() == 48 && s.kind == Kind::Edge, "corner edges"); m = ball(5, 8); ok(fails([&] { selectCorners(m, s, 60); }), "no corner edges");
    m = box({10, 10, 10}, 4); auto point = [&](V p) { int b = 0; for (size_t i = 0; i < m.points.size(); ++i) if (length(m.points[i] - p) < 1e-9) b = (int)i; return b; }; s = points({point({-5, 0, 5}), point({5, 0, 5})}); selectPath(m, s, {point({-5, 0, 5})}, {point({5, 0, 5})}); ok(s.size() == 5, "path of points"); for (int i : s.points) near(m.points[(size_t)i].y, 0, "a straight path");
    const Edge a = edgeNear(m, {-3.75, 0, 5}), b = edgeNear(m, {3.75, 0, 5}); s = edges({a, b}); selectPath(m, s, {-1, a}, {-1, b}); ok(s.size() == 4, "path of edges"); auto face = [&](V p) { int q = 0; for (size_t f = 0; f < m.faces.size(); ++f) if (length(m.center(f) - p) < 1e-9) q = (int)f; return q; }; s = faces({}); selectPath(m, s, {face({-3.75, 1.25, 5})}, {face({3.75, 1.25, 5})}); ok(s.size() == 4, "path of faces"); joinMesh(m, s, box({1, 1, 1}, 1)); s = points({}); ok(fails([&] { selectPath(m, s, {0}, {(int)m.points.size() - 1}); }), "no path");
    m = box({10, 10, 10}, 4); s = points({point({0, 0, 5}), point({2.5, 0, 5})}); selectLoop(m, s); ok(s.size() == 16, "loop of points"); s = points({0}); ok(fails([&] { selectLoop(m, s); }), "loop from one point");
    // A ray near the edge: it tells the direction of the loop.
    const V d{0, 0, -1}; s = loopAt(m, Kind::Point, {point({0, 0, 5})}, {0.1, 0.02, 50}, d); ok(s.size() == 16, "loop at a point"); for (int i : s.points) near(m.points[(size_t)i].y, 0, "direction of the loop"); s = loopAt(m, Kind::Point, {point({0, 0, 5})}, {0.02, -0.1, 50}, d); for (int i : s.points) near(m.points[(size_t)i].x, 0, "the other direction");
    s = loopAt(m, Kind::Face, {face({1.25, 1.25, 5})}, {2.4, 1.25, 50}, d); ok(s.size() == 16 && s.kind == Kind::Face, "strip at a face"); for (int f : s.faces) near(m.center((size_t)f).y, 1.25, "direction of the strip"); s = loopAt(m, Kind::Edge, {-1, edgeNear(m, {1.25, 0, 5})}, {1, 0, 50}, d); ok(s.size() == 16 && s.kind == Kind::Edge, "loop at an edge");
}
// Random tools on random selections. A tool that is not possible must change nothing. A closed mesh stays closed, but not after "delete" and similar tools.
static void manyCorners() {   // A round plate with many corners must be quick, because the pointer needs the triangles in each frame.
    Mesh m; Face f; const int n = 2000; for (int i = 0; i < n; ++i) { const double a = 2 * 3.14159265358979 * i / n, r = i % 40 < 20 ? 50 : 48; m.points.push_back({r * std::cos(a), r * std::sin(a), 0}); f.push_back(i); } m.faces.push_back(f);
    const auto t0 = std::chrono::steady_clock::now(); const auto t = triangulate(m); const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); ok(t.size() == (size_t)n - 2, "all triangles"); std::printf("a face with %d corners: %.1f ms\n", n, ms);
    double area = 0, want = 0; for (auto& q : t) { const double k = cross(m.points[(size_t)q[1]] - m.points[(size_t)q[0]], m.points[(size_t)q[2]] - m.points[(size_t)q[0]]).z / 2; ok(k > -1e-9, "no turned triangle"); area += k; } for (int i = 0; i < n; ++i) want += cross(m.points[(size_t)i], m.points[(size_t)((i + 1) % n)]).z / 2; near(area, want, "area of the face");
}
static void randomRun(unsigned seed) {
    std::mt19937 r(seed); auto n = [&](int k) { return (int)(r() % (unsigned)k); }; auto x = [&] { return (double)r() / 4294967296.0; };
    Mesh m = seed % 4 == 0 ? box({10, 10, 10}, 2) : seed % 4 == 1 ? cylinder(5, 10, 7) : seed % 4 == 2 ? ball(6, 2) : torus(8, 3, 7, 5); Selection s; std::string log;
    for (int step = 0; step < 40; ++step) {
        s = {}; s.kind = (Kind)n(3); const int many = 1 + n(4);
        for (int i = 0; i < many; ++i) { if (s.kind == Kind::Point) s.points.insert(n((int)m.points.size())); else { const int f = n((int)m.faces.size()); if (s.kind == Kind::Face) s.faces.insert(f); else { auto& c = m.faces[(size_t)f]; const size_t k = (size_t)n((int)c.size()); s.edges.insert(edgeOf(c[k], c[(k + 1) % c.size()])); } } }
        const Mesh was = m; const Check before = check(m); const int t = n(30); std::string error; bool keeps = true;
        const Edge e = [&] { auto& c = m.faces[(size_t)n((int)m.faces.size())]; return edgeOf(c[0], c[1]); }();
        try {
            switch (t) {
                case 0: extrude(m, s, x() * 4 - 1, n(2)); break; case 1: inset(m, s, x(), n(2)); break; case 2: bevel(m, s, x()); break; case 3: loopCut(m, s, e, 1 + n(3), x()); break; case 4: connect(m, s); break; case 5: divide(m, s); break;
                case 6: planeCut(m, s, {x(), x(), x()}, {x() - 0.5, x() - 0.5, x()}); break; case 7: remove(m, s); keeps = false; break; case 8: dissolve(m, s); keeps = false; break; case 9: merge(m, s); keeps = false; break; case 10: weld(m, s, x()); keeps = false; break; case 11: fill(m, s, {0, 0, 1}); keeps = false; break;
                case 12: closeHoles(m, s); keeps = false; break; case 13: bridge(m, s); keeps = false; break; case 14: outward(m); keeps = false; break; case 15: relax(m, s, x()); break; case 16: symmetrize(m, s, n(3), n(2)); keeps = false; break; case 17: cutEdge(m, s, e, x()); break; case 18: setSharp(m, s, n(3) > 0); break;
                case 19: { Affine a; a.t = {x() * 2 - 1, x() * 2 - 1, x() * 2 - 1}; Mover(m, s, n(2) * 5, n(4) - 1, {x() - 0.5, 0, 0}).apply(m, a); break; } case 20: selectLoop(m, s); selectRing(m, s); selectGrow(m, s); break; case 22: slide(m, s, {x(), x(), x()}, {x() * 4 - 2, x() * 4 - 2, x() * 4 - 2}, n(2) ? x() : -1, n(4) - 1); break;
                case 23: knife(m, s, n(4) ? n((int)m.points.size()) : -1, n(2) ? n((int)m.points.size()) : -1, e, x(), n(4) - 1); break; case 24: circle(m, s, circleRadius(m, s)); break; case 25: poke(m, s); break; case 26: splitTriangles(m, s); break;
                case 27: if (n(2)) selectFlat(m, s, 20); else selectBorder(m, s); break; case 28: selectPath(m, s, {n((int)std::min(m.points.size(), m.faces.size())), e}, {n((int)std::min(m.points.size(), m.faces.size())), e}); break; case 29: { const V o{x() * 20, x() * 20, 30}, d = V{} - o; if (const Hit h = pick(m, s.kind, o, d, 0.2)) s = loopAt(m, s.kind, {h.item, h.edge}, o, d); break; }
                default: joinFlat(m, 1); s = {}; keeps = false;
            }
        } catch (const Error& q) { error = q.what(); } catch (const std::exception& q) { ok(false, "random " + std::to_string(seed) + ", tool " + std::to_string(t) + ": " + q.what()); return; }
        log += " " + std::to_string(t) + (error.empty() ? "" : "-"); const std::string name = "random " + std::to_string(seed) + ", steps" + log;
        if (!error.empty()) { bool same = m.faces == was.faces && m.sharp == was.sharp && m.points.size() == was.points.size(); if (!same) { ok(false, name + ": the error changed the mesh"); return; } continue; }
        bool good = true; std::vector<char> used(m.points.size()); for (auto& f : m.faces) { std::set<int> c(f.begin(), f.end()); good &= f.size() >= 3 && c.size() == f.size() && *c.begin() >= 0 && *c.rbegin() < (int)m.points.size(); } for (auto& p : m.points) good &= std::isfinite(p.x + p.y + p.z);
        const Topology g(m); for (auto& k : m.sharp) good &= g.edges.count(k) > 0; for (int i : s.points) good &= i < (int)m.points.size(); for (int i : s.faces) good &= i < (int)m.faces.size(); for (auto& k : s.edges) good &= g.edges.count(k) > 0;
        if (!good) { ok(false, name + ": the mesh has incorrect numbers"); return; }
        const Check now = check(m); if (keeps && before.closed() && !now.closed()) { ok(false, name + ": the mesh is not closed (" + std::to_string(now.open) + " open, " + std::to_string(now.crowded) + " crowded, " + std::to_string(now.turned) + " turned)"); return; }
        if (keeps && now.crowded && !before.crowded) { ok(false, name + ": an edge has too many faces"); return; }
        triangulate(m); if (m.faces.size() < 600) check(smoothed(m, 1)); crossing(m, 3000);
        if (m.faces.size() > 1500 || m.faces.size() < 3) break;
    }
    ++checks;
}
int main(int argc, char** argv) {
    const std::vector<std::pair<const char*, void (*)()>> all = {{"shapes", shapes}, {"moving", moving}, {"extruding", extruding}, {"insetting", insetting}, {"bevelling", bevelling}, {"cutting", cutting}, {"deleting", deleting}, {"joining", joining}, {"other", other}, {"selecting", selecting}, {"sliding", sliding}, {"knifing", knifing}, {"rounding", rounding}, {"choosing", choosing}, {"many corners", manyCorners}, {"surfaces", surfaces}};
    for (auto& [name, f] : all) try { f(); } catch (const std::exception& e) { ok(false, std::string(name) + " stopped after " + std::to_string(checks) + " checks: " + e.what()); }
    const int runs = argc > 1 ? std::atoi(argv[1]) : 300, start = argc > 2 ? std::atoi(argv[2]) : 1; for (int i = start; i < start + runs && failed < 10; ++i) randomRun((unsigned)i);
    { Mesh m = smoothed(ball(50, 14), 1); auto time = [&](const char* n, const std::function<void()>& f) { auto t0 = std::chrono::steady_clock::now(); f(); std::printf("  %s: %.1f ms\n", n, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count()); }; std::printf("  %zu faces\n", m.faces.size()); Selection s = faces({0}); time("extrude", [&] { extrude(m, s, 1, false); }); time("check", [&] { check(m); }); time("triangles", [&] { triangulate(m); }); time("smooth", [&] { smoothed(m, 1); }); time("crossing", [&] { crossing(m); }); time("pick an edge", [&] { pick(m, Kind::Edge, {0, 0, 200}, {0, 0, -1}, 0.02); }); time("soft movement", [&] { Mover k(m, s, 20, 0, {}); k.apply(m, {}); }); }
    std::printf("%d checks, %d failed\n", checks, failed); return failed ? 1 : 0;
}
