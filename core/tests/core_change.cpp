// SPDX-License-Identifier: LGPL-2.1-or-later
// Changes early sizes and features of a usual part, and compares it with the same part that is made directly with these sizes.
// A difference shows that a later feature lost its face or edge, or uses an incorrect one. Each feature selects its face or edge at a calculated point.
// Usage: core_change <first seed> <number of seeds> [features]    TRACE=1 shows the commands.
#include "session.h"
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRep_Tool.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <array>
#include <cstdio>
#include <functional>
#include <random>
#include <set>
#include <unistd.h>
using namespace vrcad;
using Sizes = std::map<std::string, double>;
enum Kind { Boss, Pocket, Hole, SideHole, CornerEdges, TopEdges, Shell, BossTop, BossFoot, BossHole, PocketCorners, Row, Mirror, Block, BlockEdge, Draft, Kinds,
    OpenTop, Posts, Vents, VentRow, Skirt, Lid };   // The last line: only for a box with a lid
struct Op { Kind kind; int cell, option, on; bool round; };   // on: the number of the feature that this one uses, or -1
struct Skip { std::string why; };
static std::string text(double v) { char b[40]; std::snprintf(b, 40, "%.6g", v); return b; }
struct Builder {
    Session& s; Sizes v; bool middle;   // middle: the sizes grow to all sides. If not, they grow from a corner.
    int body = 0, sketch = 0; std::vector<int> id, last; std::function<json(double, double, double)> to;
    json run(const json& c) { if (getenv("TRACE")) std::printf("  %s\n", c.dump().substr(0, 300).c_str()); json q = s.exec(c); if (q["ok"] != true) throw Skip{q.value("error", "")}; return q; }
    double x(int i) { return (middle ? i - 0.5 : i) * v["len"]; }
    double y(int i) { return (middle ? i - 0.5 : i) * v["wid"]; }
    std::array<double, 2> center(int c) { return {(c % 3 - 1) * 11.0 + (middle ? 0 : 20), (c / 3 - 0.5) * 12.0 + (middle ? 0 : 15)}; }
    template <class Use> int nearest(TopAbs_ShapeEnum kind, gp_Pnt p, double far, Use use) {
        auto z = s.wait(); auto b = z->bodies.find(body); if (b == z->bodies.end()) throw Skip{"no solid"};
        TopTools_IndexedMapOfShape m; TopExp::MapShapes(b->second.shape, kind, m); const auto at = BRepBuilderAPI_MakeVertex(p).Vertex(); int best = 0;
        for (int i = 1; i <= m.Extent(); ++i) if (use(b->second.shape, m(i), i)) { BRepExtrema_DistShapeShape d(at, m(i)); if (d.IsDone() && d.Value() < far) { far = d.Value(); best = i; } }
        if (!best) throw Skip{"no item"}; return best;
    }
    int edge(gp_Pnt p) { return nearest(TopAbs_EDGE, p, 1e-3, [](auto&, auto& e, int) { return !BRep_Tool::Degenerated(TopoDS::Edge(e)); }); }
    int face(gp_Pnt p, gp_Dir n) {
        return nearest(TopAbs_FACE, p, 1e300, [&](auto& solid, auto&, int i) { FaceInfo f; try { f = faceInfo(solid, i); } catch (const KernelError&) { return false; }
            return f.planar && gp_Vec(f.normal.x, f.normal.y, f.normal.z).Dot(gp_Vec(n)) > 0.999999 && std::fabs(gp_Vec(gp_Pnt(f.origin.x, f.origin.y, f.origin.z), p).Dot(gp_Vec(n))) < 1e-5; });
    }
    void open(gp_Pnt p, gp_Dir n) {
        sketch = run({{"cmd", "sketch.begin"}, {"body", body}, {"face", face(p, n)}})["sketch"]; last.back() = sketch; const gp_Ax3 a = s.wait()->planes.at(sketch);
        to = [a](double x, double y, double z) { gp_Vec d(a.Location(), gp_Pnt(x, y, z)); return json{d.Dot(gp_Vec(a.XDirection())), d.Dot(gp_Vec(a.YDirection()))}; };
    }
    void circle(const json& at, const std::string& radius, double now) {
        const int g = run({{"cmd", "sketch.add"}, {"kind", "circle"}, {"points", {at}}, {"radius", now}})["ids"][0]; run({{"cmd", "sketch.constrain"}, {"type", "lock"}, {"a", {{"geo", g}, {"pos", 3}}}});
        run({{"cmd", "sketch.constrain"}, {"type", "radius"}, {"a", {{"geo", g}, {"pos", 0}}}, {"expr", radius}}); run({{"cmd", "sketch.close"}});
    }
    void rect(const json& a, const json& b) { run({{"cmd", "sketch.add"}, {"kind", "rect"}, {"points", {a, b}}}); run({{"cmd", "sketch.close"}}); }
    int add(json c) { c["cmd"] = "feature.add"; if (body) c["body"] = body; const int k = run(c)["feature"]; last.back() = k; auto z = s.wait(); if (!z->errors.empty()) throw Skip{z->errors.begin()->second}; return k; }
    void base() { last.push_back(0); body = add({{"type", "box"}, {"x", "len"}, {"y", "wid"}, {"z", "hgt"}, {"at", {middle ? "0" : "len/2", middle ? "0" : "wid/2", 0}}, {"op", "new"}}); }
    void make(const std::vector<Op>& ops, size_t n) {
        const Op& o = ops[n]; last.push_back(0); const double H = v["hgt"], r = v["bd"] / 2, K = v["kd"], h = v["bh"]; const auto c = center(o.on >= 0 ? ops[(size_t)o.on].cell : o.cell); const int side = o.option & 1; const double out = side ? 1 : -1;
        auto on = [&](double z) { return gp_Pnt(c[0] + r * std::cos(0.7), c[1] + r * std::sin(0.7), z); };
        auto some = [&](auto at) { json e = json::array(); for (int i = 0; i < 4; ++i) if ((o.option + 1) >> i & 1) e.push_back(edge(at(i))); return e; };
        auto cut = [&](const char* length) { return add({{"type", "pocket"}, {"sketch", sketch}, {"length", length}}); };
        auto block = [&] { return add({{"type", "pad"}, {"sketch", sketch}, {"length", "bh"}, {"op", "add"}}); };
        auto bevel = [&](const json& e, const char* size) { return add({{"type", o.round ? "fillet" : "chamfer"}, {"edges", e}, {"radius", size}}); };
        int f = 0; const gp_Pnt top(c[0], c[1], H); const gp_Dir up(0, 0, 1);
        switch (o.kind) {
            case Boss: open(top, up); circle(to(c[0], c[1], H), "bd/2", r); f = block(); break;
            case Pocket: open(top, up); rect(to(c[0] - 4, c[1] - 3, H), to(c[0] + 4, c[1] + 3, H)); f = cut("kd"); break;
            case Hole: open(top, up); circle(to(c[0], c[1], H), "bd/4", r / 2); f = side ? add({{"type", "pocket"}, {"sketch", sketch}, {"through", true}}) : cut("kd"); break;
            case SideHole: open({x(side), c[1], H / 2}, {out, 0, 0}); circle(to(x(side), c[1], 4), "bd/4", r / 2); f = cut("kd"); break;
            case CornerEdges: f = bevel(some([&](int i) { return gp_Pnt(x(i & 1), y(i >> 1), H / 2); }), "fr"); break;
            case TopEdges: f = bevel(some([&](int i) { return i < 2 ? gp_Pnt(c[0], y(i), H) : gp_Pnt(x(i - 2), c[1], H); }), "fr/2"); break;
            case Shell: f = add({{"type", "shell"}, {"faces", {face({c[0], c[1], 0}, {0, 0, -1})}}, {"thickness", "1.5"}}); break;
            case BossTop: f = bevel({edge(on(H + h))}, "fr/3"); break;
            case BossFoot: f = bevel({edge(on(H))}, "fr/3"); break;
            case BossHole: open({c[0], c[1], H + h}, up); circle(to(c[0], c[1], H + h), "bd/5", r / 2.5); f = cut(side ? "bh+1" : "bh/2"); break;
            case PocketCorners: f = add({{"type", "fillet"}, {"edges", some([&](int i) { return gp_Pnt(c[0] + (i & 1 ? 4 : -4), c[1] + (i & 2 ? 3 : -3), H - K / 2); })}, {"radius", "fr/2"}}); break;
            case Row: f = add({{"type", "linear"}, {"source", id[(size_t)o.on]}, {"axis", side ? "X" : "Y"}, {"count", "2"}, {"step", side ? "11" : "12"}}); break;
            case Mirror: f = add({{"type", "mirror"}, {"source", id[(size_t)o.on]}, {"plane_body", body}, {"plane_face", face({x(0), c[1], H / 2}, {-1, 0, 0})}, {"plane_face2", face({x(1), c[1], H / 2}, {1, 0, 0})}}); break;
            case Block: open({c[0], y(side), H / 2}, {0, out, 0}); rect(to(c[0] - 3, y(side), 2), to(c[0] + 3, y(side), 6)); f = block(); break;
            case BlockEdge: f = bevel({edge({c[0], y(side) + out * h, 6})}, "fr/3"); break;
            case Draft: f = add({{"type", "draft"}, {"faces", {face({x(side), c[1], H / 2}, {out, 0, 0})}}, {"angle", "3"}, {"neutral_face", 0}}); break;
            case OpenTop: f = add({{"type", "shell"}, {"faces", {face({c[0], c[1], H}, up)}}, {"thickness", "wall"}}); break;
            case Posts: open({c[0], c[1], v["wall"]}, up); for (double k : {-7.0, 7.0}) run({{"cmd", "sketch.add"}, {"kind", "point"}, {"points", {to(c[0] + k, c[1], v["wall"])}}}); run({{"cmd", "sketch.close"}});
                f = add({{"type", "screw_post"}, {"sketch", sketch}, {"height", "hgt/2"}, {"screw", o.round ? "M3" : "M2.5"}, {"foot", side ? "1" : ""}, {"op", "add"}}); break;
            case Vents: f = add({{"type", "fill"}, {"faces", {face({x(side), c[1], H / 2}, {out, 0, 0})}}, {"shape", o.round ? "round" : "honeycomb"}, {"size", "6"}, {"wall", "2"}, {"border", "4"}, {"depth", "wall"}}); break;
            case VentRow: open({c[0], y(side), H / 2}, {0, out, 0}); circle(to(c[0] - 8, y(side), 6), "fr/2", v["fr"] / 2); f = cut("wall"); last.push_back(0); f = add({{"type", "linear"}, {"source", f}, {"axis", "X"}, {"count", "cnt"}, {"step", "4"}}); last.erase(last.end() - 2); break;   // At 6 mm, because the sketch stays at its position. At H / 3, a larger box could then have the hole behind a clip.
            case Skirt: open({c[0], c[1], 0}, {0, 0, -1}); run({{"cmd", "sketch.construction"}, {"on", false}, {"ids", run({{"cmd", "sketch.project"}, {"body", body}, {"face", face({c[0], c[1], 0}, {0, 0, -1})}})["ids"]}}); run({{"cmd", "sketch.close"}}); f = block(); break;
            case Lid: { const char* kinds[] = {"edge", "snap", "screws", "clips"}; f = add({{"type", "lid"}, {"plane_body", body}, {"plane_face", face({x(0), c[1], H}, up)}, {"kind", kinds[o.option % 4]}}); break; }
            case Kinds: break;
        }
        id[n] = f;
    }
};
// A box with a lid
static std::vector<Op> boxOps(const std::function<int(int)>& R, size_t many) {
    std::vector<Op> ops; auto put = [&](Kind k) { ops.push_back({k, 1 + 3 * R(2), R(15), -1, R(2) > 0}); }; auto has = [&](Kind k, int side) { return std::any_of(ops.begin(), ops.end(), [&](auto& o) { return o.kind == k && (side < 0 || (o.option & 1) == side); }); };
    if (R(3)) put(CornerEdges); if (R(4) == 0) put(Skirt); put(OpenTop);
    for (int t = 0; t < 40 && ops.size() + 1 < many; ++t) {
        const Kind l[] = {Posts, Vents, VentRow, SideHole, Block, Skirt}; const Kind k = l[R(6)]; put(k); const Op o = ops.back(); ops.pop_back();
        if (has(k, k == Posts || k == Skirt ? -1 : o.option & 1) || ((k == SideHole || k == Vents) && has(k == Vents ? SideHole : Vents, o.option & 1)) || (k == VentRow && has(Block, o.option & 1)) || (k == Block && has(VentRow, o.option & 1))) continue;
        ops.push_back(o);
    }
    put(Lid); return ops;
}
// A list of features that fit together
static std::vector<Op> randomOps(const std::function<int(int)>& R, size_t many) {
    std::vector<Op> ops; std::set<int> cells; std::set<std::pair<int, int>> used;
    auto one = [&](Kind k) { std::vector<int> l; for (size_t i = 0; i < ops.size(); ++i) if (ops[i].kind == k) l.push_back((int)i); return l.empty() ? -1 : l[(size_t)R((int)l.size())]; };
    auto has = [&](Kind k) { return std::any_of(ops.begin(), ops.end(), [&](auto& o) { return o.kind == k; }); };
    for (int t = 0; t < 300 && ops.size() < many; ++t) {
        Op o{(Kind)R(Kinds), R(6), R(15), -1, R(2) > 0}; const int side = o.option & 1;
        switch (o.kind) {
            case Pocket: if (has(Shell)) continue; [[fallthrough]];   // A pocket through a thin wall has two edges at each corner. Then a test does not know the correct one.
            case Boss: case Hole: if (!cells.insert(o.cell).second) continue; break;
            case Block: o.cell %= 3; [[fallthrough]];
            case SideHole: if (!used.insert({o.kind * 2 + side, o.cell}).second) continue; break;
            case CornerEdges: case TopEdges: if (has(o.kind)) continue; break;
            case Shell: if (has(Shell) || has(Pocket) || R(3)) continue; break;
            case Draft: if (R(3) || !used.insert({o.kind * 2 + side, 0}).second) continue; break;
            case Row: case Mirror: {
                o.on = one((Kind)R(3)); if (o.on < 0 || R(2)) continue; const int c = ops[(size_t)o.on].cell; if (o.kind == Row && (side ? c % 3 == 2 : c > 2)) continue;
                if (!cells.insert(o.kind == Mirror ? 2 - c % 3 + c / 3 * 3 : side ? c + 1 : c + 3).second) continue; break; }
            default: o.on = one(o.kind == PocketCorners ? Pocket : o.kind == BlockEdge ? Block : Boss); if (o.on < 0 || !used.insert({o.kind * 2, o.on}).second) continue; if (o.kind == BlockEdge) o.option = ops[(size_t)o.on].option;
        }
        ops.push_back(o);
    }
    return ops;
}
static void setSizes(Session& s, const Sizes& v) { s.exec({{"cmd", "group.begin"}}); for (auto& [k, x] : v) s.exec({{"cmd", "var.set"}, {"name", k}, {"expr", text(x)}}); s.exec({{"cmd", "group.end"}}); }
struct State { double volume = 0; std::string errors; };
static State state(Session& s) { State r; auto z = s.wait(); for (auto& [i, e] : z->errors) r.errors += std::to_string(i) + ": " + e + "; "; for (auto& [i, b] : z->bodies) r.volume += exactVolume(b.shape); return r; }
// Makes the part. It gives the number of the feature that is not possible, or -1. "without" is a feature to leave out.
static int makePart(Builder& b, const std::vector<Op>& ops, int without = -1) {
    setSizes(b.s, b.v); b.id.assign(ops.size(), 0); size_t n = 0;
    try { b.base(); for (; n < ops.size(); ++n) if ((int)n != without) b.make(ops, n); else b.last.push_back(0); } catch (const Skip& k) { if (getenv("TRACE")) std::printf("  not possible: %s\n", k.why.c_str()); return (int)n; }
    return -1;
}
int main(int n, char** a) {
    const int first = n > 1 ? atoi(a[1]) : 1, count = n > 2 ? atoi(a[2]) : 10, many = n > 3 ? atoi(a[3]) : 14; int faults = 0, changes = 0, skipped = 0; const std::string file = "/tmp/change" + std::to_string(getpid()) + ".vrcad";
    for (int seed = first; seed < first + count; ++seed) {
        std::mt19937 r((unsigned)seed); auto R = [&](int m) { return (int)(r() % (unsigned)m); };
        const bool box = R(3) == 0;
        auto pick = [&] { Sizes v; v["len"] = 42 + R(20); v["wid"] = 32 + R(14); v["hgt"] = 9 + R(10); v["bd"] = 5 + R(8) * 0.5; v["bh"] = 2 + R(10) * 0.5; v["kd"] = 2 + R(9) * 0.5; v["fr"] = 1 + R(5) * 0.25; v["wall"] = 1.6 + R(5) * 0.3; v["cnt"] = 2 + R(3); if (box) v["hgt"] += 12; return v; };
        const Sizes A = pick(); const bool middle = R(2); std::vector<Op> ops = box ? boxOps(R, (size_t)many) : randomOps(R, (size_t)many);
        for (;;) {   // Remove the features that are not possible with the first sizes, and the features that use them.
            Session s; Builder b{s, A, middle}; const int bad = makePart(b, ops); if (bad < 0) break; std::vector<Op> l; std::vector<int> now(ops.size(), -1);
            for (size_t i = 0; i < ops.size(); ++i) { Op o = ops[i]; if ((int)i == bad || (o.on >= 0 && now[(size_t)o.on] < 0)) continue; if (o.on >= 0) o.on = now[(size_t)o.on]; now[i] = (int)l.size(); l.push_back(o); } ops = l;
        }
        if (ops.size() < 2) continue;
        Session s; Builder b{s, A, middle}; makePart(b, ops); const double start = state(s).volume;
        auto compare = [&](const std::string& what, const State& got, double want) { ++changes; if (got.errors.empty() && std::fabs(got.volume - want) < 1e-5 * want) return true; ++faults; std::printf("FAULT seed %d, %s: volume %.4f, not %.4f. %s\n", seed, what.c_str(), got.volume, want, got.errors.substr(0, 300).c_str()); std::fflush(stdout); return false; };
        auto alone = [&](int k) { return ops[(size_t)k].kind != VentRow && std::none_of(ops.begin(), ops.end(), [&](auto& o) { return o.on == k; }); };
        bool good = true;   // After a fault, the part is different. Then the next comparisons show nothing new.
        for (int t = 0; t < 4 && good; ++t) {   // Other sizes, and the first sizes again
            const Sizes P = pick(); Sizes B = t == 3 ? P : A; std::string what = "sizes"; if (t < 3) for (int i = R(2); i >= 0; --i) { auto k = P.begin(); std::advance(k, R((int)P.size())); B[k->first] = k->second; what += " " + k->first + "=" + text(k->second); }
            Session f; Builder g{f, B, middle}; if (makePart(g, ops) >= 0) { ++skipped; continue; }
            setSizes(s, B); good = compare(what, state(s), state(f).volume); setSizes(s, A); good = good && compare(what + " and back", state(s), start);
        }
        for (int t = 0; t < 3 && good; ++t) {   // Hide a feature. Then make a part without it, and add it later.
            const int k = R((int)ops.size()); if (!alone(k)) continue; const std::string name = "feature " + std::to_string(b.id[(size_t)k]); Session f; Builder g{f, A, middle}; if (makePart(g, ops, k) >= 0) { ++skipped; continue; }
            s.exec({{"cmd", "feature.suppress"}, {"feature", b.id[(size_t)k]}, {"on", true}}); good = compare(name + " hidden", state(s), state(f).volume); s.exec({{"cmd", "feature.suppress"}, {"feature", b.id[(size_t)k]}, {"on", false}}); good = good && compare(name + " shown again", state(s), start);
            int before = 0; for (int i = 0; i <= k; ++i) if (g.last[(size_t)i]) before = g.last[(size_t)i]; f.exec({{"cmd", "history.marker"}, {"feature", before}}); f.wait();
            try { g.make(ops, (size_t)k); } catch (const Skip&) { ++skipped; continue; } f.exec({{"cmd", "history.marker"}, {"feature", 0}}); compare(name + " added later", state(f), start);
        }
        for (int t = 0; t < 3 && good; ++t) {   // Two changes together, also in an opened file
            const int k = R((int)ops.size()); if (!alone(k)) continue; const Sizes B = pick(); Session f; Builder g{f, B, middle}; if (makePart(g, ops, k) >= 0) { ++skipped; continue; }
            Session o; Session& q = t ? s : o; if (!t) { s.exec({{"cmd", "save"}, {"path", file}}); o.exec({{"cmd", "load"}, {"path", file}}); o.wait(); }
            q.exec({{"cmd", "group.begin"}}); q.exec({{"cmd", "feature.suppress"}, {"feature", b.id[(size_t)k]}, {"on", true}}); setSizes(q, B); q.exec({{"cmd", "group.end"}});
            good = compare(std::string(t ? "" : "opened file, ") + "all sizes, and feature " + std::to_string(b.id[(size_t)k]) + " hidden", state(q), state(f).volume); q.exec({{"cmd", "undo"}}); good = good && compare("undo", state(q), start);
        }
    }
    unlink(file.c_str()); std::printf("%d changes, %d not possible, %d faults\n", changes, skipped, faults); return faults != 0;
}
