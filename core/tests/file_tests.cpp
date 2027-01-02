// SPDX-License-Identifier: LGPL-2.1-or-later
// Files and triangles: import, export, pictures, sculptures, the plate of the printer and parts of older versions.
#include "core_tests.h"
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

extern const std::vector<Test> fileTests;
const std::vector<Test> fileTests = {   // One line for each test. This prevents git conflicts.
    {"import on the origin", importOnOrigin},
    {"meshes", meshes},
    {"flat faces", flatFaces},
    {"face drawing", faceDxf},
    {"keep meshes", keepMeshes},
    {"old parts", oldParts},
    {"closed export", closedExport},
    {"solid looks", solidLooks},
    {"touching mesh", touchingMesh},
    {"svg files", svgFiles},
    {"inserted parts", insertedParts},
    {"stopped mesh", stoppedMesh},
    {"edited meshes", editedMeshes},
    {"repair of files", repairFiles},
    {"part info", partInfo},
    {"concave polygons", concavePolygons},
    {"damaged", damaged},
    {"limits", limits},
    {"sculptures", sculptures},
    {"print plate", printPlate},
    {"picture_height", pictureHeight},
    {"scan and cancel", scanAndCancel},
    {"save status", saveStatus},
    {"formats", formats},
    {"mirrored 3mf", mirrored3mf},
    {"export failure", exportFailure},
    {"drawings", drawings},
    {"faces of an inserted part", facesOfInsertedPart},
};
