// SPDX-License-Identifier: LGPL-2.1-or-later
#include "cage.h"
#include "formats.h"
#include <algorithm>
#include <atomic>
#include <cmath>
namespace vrcad {
using json = nlohmann::json;
[[noreturn]] static void bad(const std::string& t) { throw KernelError{t}; }
static std::string many(int n, const char* one, const char* more) { return std::to_string(n) + " " + (n == 1 ? one : more); }
std::shared_ptr<const Cage> cageFrom(const json& j) {
    static std::atomic<int> count{0}; const char* damaged = "The data of the mesh is not correct"; constexpr size_t kMost = 200000;
    auto list = [&](const char* k) -> const json& { static const json none = json::array(); if (!j.is_object()) bad(damaged); auto i = j.find(k); if (i == j.end()) return none; if (!i->is_array()) bad(damaged); return *i; };
    auto number = [&](const json& x) { if (!x.is_number()) bad(damaged); const double v = x.get<double>(); if (!(std::fabs(v) <= 1e6)) bad("The position is too large"); return v; };
    auto c = std::make_shared<Cage>(); auto& m = c->mesh; const json &p = list("points"), &s = list("sizes"), &k = list("corners"), &e = list("sharp");
    if (p.size() > 3 * kMost || k.size() > 4 * kMost) bad("The mesh is too large");
    if (!p.empty() && p[0].is_array()) for (auto& q : p) { if (!q.is_array() || q.size() != 3) bad(damaged); m.points.push_back({number(q[0]), number(q[1]), number(q[2])}); }
    else { if (p.size() % 3) bad(damaged); for (size_t i = 0; i < p.size(); i += 3) m.points.push_back({number(p[i]), number(p[i + 1]), number(p[i + 2])}); }
    auto index = [&](const json& x) { if (!x.is_number_integer()) bad(damaged); const int64_t v = x.get<int64_t>(); if (v < 0 || v >= (int64_t)m.points.size()) bad(damaged); return (int)v; };
    size_t at = 0;
    for (auto& x : s) {
        if (!x.is_number_integer()) bad(damaged); const int64_t n = x.get<int64_t>(); if (n < 3 || n > (int64_t)(k.size() - at)) bad(damaged);
        occumesh::Face f; for (int64_t i = 0; i < n; ++i) f.push_back(index(k[at++]));
        auto q = f; std::sort(q.begin(), q.end()); if (std::adjacent_find(q.begin(), q.end()) != q.end()) bad(damaged);
        m.faces.push_back(std::move(f));
    }
    if (at != k.size() || e.size() % 2) bad(damaged);
    for (size_t i = 0; i < e.size(); i += 2) m.sharp.insert(occumesh::edgeOf(index(e[i]), index(e[i + 1])));
    c->id = ++count; return c;
}
json cageJson(const Cage& c, bool flat) {
    json p = json::array(), s = json::array(), k = json::array(), e = json::array();
    for (auto& q : c.mesh.points) { if (flat) { p.push_back(q.x); p.push_back(q.y); p.push_back(q.z); } else p.push_back({q.x, q.y, q.z}); }
    for (auto& f : c.mesh.faces) { s.push_back(f.size()); for (int i : f) k.push_back(i); }
    for (auto& q : c.mesh.sharp) { e.push_back(q.first); e.push_back(q.second); }
    json o = {{"points", p}, {"sizes", s}, {"corners", k}}; if (!e.empty()) o["sharp"] = e; return o;
}
// A file with more triangles stops the picture for too long: 40 000 need 0.3 seconds on a PC.
json readCage(const std::string& path, double scale, size_t most) {
    const std::string e = extensionOf(path); if (e != "stl" && e != "obj" && e != "ply" && e != "3mf") bad("The app cannot edit this type of file as a mesh");
    std::vector<occumesh::V> p; double size = 1;
    for (auto& m : readMesh(readFile(path), e)) for (int i : m.tri) { const auto& q = m.pos.at((size_t)i); p.push_back({q.x * scale, q.y * scale, q.z * scale}); size = std::max({size, std::fabs(p.back().x), std::fabs(p.back().y), std::fabs(p.back().z)}); }
    const size_t all = p.size() / 3; if (all > kMostRead) bad("The mesh has too many triangles"); if (size > 1e6) bad("The position is too large");
    try {
        Cage c{occumesh::fromTriangles(p, std::max(1e-4, size * 2e-6)), 0}; auto& m = c.mesh; if (m.faces.empty()) bad("The file has no triangles");
        occumesh::outward(m); occumesh::joinFlat(m, 0.5); const bool fewer = m.triangles() > most; if (fewer) occumesh::reduce(m, most); occumesh::joinQuads(m, 30);
        json r = cageJson(c, false); r["triangles"] = all; r["fewer"] = fewer; return r;
    } catch (const occumesh::Error& x) { bad(x.what()); }
}
TopoDS_Shape cageSolid(const Cage& c, int smooth) {
    const occumesh::Check k = occumesh::check(c.mesh);
    if (c.mesh.faces.empty()) bad("The mesh has no faces");
    if (k.open) bad("The mesh is not closed. It has " + many(k.open, "open edge", "open edges") + ". Edit the mesh and select Close holes");
    if (k.crowded) bad("The mesh has " + many(k.crowded, "edge", "edges") + " with more than two faces. Edit the mesh and delete the faces that are not necessary");
    if (k.turned) bad("Some faces of the mesh have opposite sides. Edit the mesh and select Outside");
    const size_t n = c.mesh.triangles() * (smooth > 0 ? 0 : 1); size_t corners = 0; for (auto& f : c.mesh.faces) corners += f.size();
    if (const size_t all = smooth > 0 ? corners * 2 * ((size_t)1 << (2 * (smooth - 1))) : n; all > 20000) bad("The mesh has " + std::to_string(all) + " triangles. The maximum is 20000. Use fewer faces" + (smooth > 0 ? " or a lower smooth level" : ""));
    const occumesh::Mesh m = occumesh::smoothed(c.mesh, smooth); if (occumesh::crossing(m)) bad("Some faces of the mesh go through each other. Edit the mesh and move them apart");
    TriMesh t; for (auto& p : m.points) t.pos.push_back({p.x, p.y, p.z}); for (auto& x : occumesh::triangulate(m)) t.tri.insert(t.tri.end(), x.begin(), x.end());
    return meshSolid(t);   // It also turns a mesh that is inside out.
}
}
