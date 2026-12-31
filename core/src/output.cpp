// SPDX-License-Identifier: LGPL-2.1-or-later
// 3MF export and measurements between two items.
#include "kernel.h"
#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <set>
#include <TopoDS_Vertex.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopExp_Explorer.hxx>
#include <BRep_Tool.hxx>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <unordered_map>
namespace vrcad {
namespace {
// One corner of the mesh for each position. A 3D printer program needs triangles that share their corners.
struct Weld {
    static constexpr double kTol = 1e-4;
    std::unordered_map<uint64_t, std::vector<int>> cells; std::vector<Vec3> p;
    static uint64_t key(int64_t x, int64_t y, int64_t z) { return (uint64_t)x * 73856093u ^ (uint64_t)y * 19349663u ^ (uint64_t)z * 83492791u; }
    int add(Vec3 q) {
        int64_t c[3] = {(int64_t)std::floor(q.x / kTol), (int64_t)std::floor(q.y / kTol), (int64_t)std::floor(q.z / kTol)};
        for (int i = -1; i <= 1; ++i) for (int j = -1; j <= 1; ++j) for (int k = -1; k <= 1; ++k) {
            auto it = cells.find(key(c[0] + i, c[1] + j, c[2] + k)); if (it == cells.end()) continue;
            for (int n : it->second) if (std::hypot(p[n].x - q.x, p[n].y - q.y, p[n].z - q.z) < kTol) return n;
        }
        p.push_back(q); cells[key(c[0], c[1], c[2])].push_back((int)p.size() - 1); return (int)p.size() - 1;
    }
};
uint32_t crc32(const std::string& s) {
    uint32_t c = ~0u;
    for (unsigned char b : s) { c ^= b; for (int i = 0; i < 8; ++i) c = c >> 1 ^ (c & 1 ? 0xEDB88320u : 0); }
    return ~c;
}
void put(std::string& o, uint32_t v, int bytes) { for (int i = 0; i < bytes; ++i) o += (char)(v >> 8 * i & 255); }
// A ZIP file without compression.
bool writeZip(const std::vector<std::pair<std::string, std::string>>& files, const std::string& path) {
    FILE* f = std::fopen(path.c_str(), "wb"); if (!f) return false;
    std::string dir; uint32_t at = 0; bool ok = true;
    for (auto& [name, data] : files) {
        std::string c; put(c, 20, 2); put(c, 0, 2); put(c, 0, 2); put(c, 0, 2); put(c, 33, 2);   // Version, flags, method, time, date (1980-01-01)
        put(c, crc32(data), 4); put(c, (uint32_t)data.size(), 4); put(c, (uint32_t)data.size(), 4); put(c, (uint32_t)name.size(), 2); put(c, 0, 2);
        std::string h; put(h, 0x04034b50, 4); h += c + name;
        put(dir, 0x02014b50, 4); put(dir, 20, 2); dir += c; put(dir, 0, 2); put(dir, 0, 2); put(dir, 0, 2); put(dir, 0, 4); put(dir, at, 4); dir += name;
        ok = ok && std::fwrite(h.data(), 1, h.size(), f) == h.size() && std::fwrite(data.data(), 1, data.size(), f) == data.size();
        at += (uint32_t)(h.size() + data.size());
    }
    std::string e; put(e, 0x06054b50, 4); put(e, 0, 4); put(e, (uint32_t)files.size(), 2); put(e, (uint32_t)files.size(), 2); put(e, (uint32_t)dir.size(), 4); put(e, at, 4); put(e, 0, 2);
    dir += e; ok = ok && std::fwrite(dir.data(), 1, dir.size(), f) == dir.size();
    return std::fclose(f) == 0 && ok;
}
TopoDS_Shape sub(const TopoDS_Shape& s, const Item& i) {
    TopTools_IndexedMapOfShape m; TopExp::MapShapes(s, i.face ? TopAbs_FACE : TopAbs_EDGE, m); int k = i.face ? i.face : i.edge;
    if (k < 1 || k > m.Extent()) throw KernelError{i.face ? "The face does not exist" : "The edge does not exist"};
    return m(k);
}
}
TriMesh weldedMesh(const TopoDS_Shape& s, double defl) {
    Mesh m = tessellate(s, defl); Weld w; TriMesh r; std::vector<int> n;
    for (size_t i = 0; i + 2 < m.pos.size(); i += 3) n.push_back(w.add({m.pos[i], m.pos[i + 1], m.pos[i + 2]}));
    for (size_t i = 0; i + 2 < m.tri.size(); i += 3) { int a = n[m.tri[i]], b = n[m.tri[i + 1]], c = n[m.tri[i + 2]]; if (a != b && b != c && a != c) r.tri.insert(r.tri.end(), {a, b, c}); }
    r.pos = std::move(w.p); return r;
}
bool write3mf(const std::vector<std::pair<std::string, TopoDS_Shape>>& v, const std::string& path, double defl) {
    std::string x = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<model unit=\"millimeter\" xml:lang=\"en-US\" xmlns=\"http://schemas.microsoft.com/3dmanufacturing/core/2015/02\">\n<metadata name=\"Application\">OccuCAD</metadata>\n<resources>\n", items; char b[160]; int id = 0;
    for (auto& [name, s] : v) {
        TriMesh m = weldedMesh(s, defl); std::snprintf(b, sizeof b, "<object id=\"%d\" type=\"model\" name=\"%.60s\"><mesh><vertices>\n", ++id, name.c_str()); x += b;
        for (auto& p : m.pos) { std::snprintf(b, sizeof b, "<vertex x=\"%.9g\" y=\"%.9g\" z=\"%.9g\"/>\n", p.x, p.y, p.z); x += b; }
        x += "</vertices><triangles>\n";
        for (size_t i = 0; i + 2 < m.tri.size(); i += 3) { std::snprintf(b, sizeof b, "<triangle v1=\"%d\" v2=\"%d\" v3=\"%d\"/>\n", m.tri[i], m.tri[i + 1], m.tri[i + 2]); x += b; }
        x += "</triangles></mesh></object>\n"; items += "<item objectid=\"" + std::to_string(id) + "\"/>\n";
    }
    x += "</resources>\n<build>\n" + items + "</build>\n</model>\n";
    const std::string head = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
    return writeZip({{"[Content_Types].xml", head + "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\"><Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/><Default Extension=\"model\" ContentType=\"application/vnd.ms-package.3dmanufacturing-3dmodel+xml\"/></Types>"},
        {"_rels/.rels", head + "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\"><Relationship Target=\"/3D/3dmodel.model\" Id=\"rel0\" Type=\"http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel\"/></Relationships>"},
        {"3D/3dmodel.model", x}}, path);
}
ItemInfo itemInfo(const TopoDS_Shape& s, const Item& i) {
    TopoDS_Shape q = sub(s, i); ItemInfo r; auto v3 = [](const gp_Dir& d) { return Vec3{d.X(), d.Y(), d.Z()}; };
    try {
        if (i.face) {
            BRepAdaptor_Surface a(TopoDS::Face(q));
            if (a.GetType() == GeomAbs_Plane) { r.dir = v3(a.Plane().Axis().Direction()); r.flat = r.hasDir = true; }
            else if (a.GetType() == GeomAbs_Cylinder) { r.dir = v3(a.Cylinder().Axis().Direction()); r.hasDir = true; r.radius = a.Cylinder().Radius(); }
            else if (a.GetType() == GeomAbs_Sphere) r.radius = a.Sphere().Radius();
        } else {
            BRepAdaptor_Curve c(TopoDS::Edge(q)); r.kind = "curve";
            if (c.GetType() == GeomAbs_Line) { r.kind = "line"; r.dir = v3(c.Line().Direction()); r.hasDir = true; }
            else if (c.GetType() == GeomAbs_Circle) { r.kind = "circle"; r.radius = c.Circle().Radius(); r.dir = v3(c.Circle().Axis().Direction()); r.flat = r.hasDir = true; }
        }
    } catch (const Standard_Failure&) { throw KernelError{"The app cannot measure this item"}; }
    return r;
}
Between between(const TopoDS_Shape& a, const Item& ia, const TopoDS_Shape& b, const Item& ib) {
    TopoDS_Shape x = sub(a, ia), y = sub(b, ib); Between r;
    try {
        BRepExtrema_DistShapeShape d(x, y); if (!d.IsDone() || !d.NbSolution()) throw KernelError{"The app cannot measure these items"};
        gp_Pnt p = d.PointOnShape1(1), q = d.PointOnShape2(1); r.distance = d.Value(); r.a = {p.X(), p.Y(), p.Z()}; r.b = {q.X(), q.Y(), q.Z()};
    } catch (const Standard_Failure&) { throw KernelError{"The app cannot measure these items"}; }
    ItemInfo i = itemInfo(a, ia), j = itemInfo(b, ib);
    if (i.hasDir && j.hasDir) {   // The angle between two planes, two lines, or a line and a plane: 0 to 90 degrees
        double t = std::acos(std::clamp(std::fabs(i.dir.x * j.dir.x + i.dir.y * j.dir.y + i.dir.z * j.dir.z), 0.0, 1.0)) * 180 / 3.14159265358979323846;
        r.angle = i.flat != j.flat ? 90 - t : t; r.hasAngle = true;
    }
    return r;
}

// ---------------------------------------------------------------- Edge groups (#49)
namespace {
bool smoothAt(const TopoDS_Edge& a, const TopoDS_Edge& b, const TopoDS_Vertex& v) {   // The two edges continue smoothly at the corner v.
    try {
        auto tan = [&](const TopoDS_Edge& e) { BRepAdaptor_Curve c(e); gp_Pnt p; gp_Vec d; c.D1(BRep_Tool::Parameter(v, e), p, d); return d; };
        gp_Vec da = tan(a), db = tan(b);
        if (da.Magnitude() < 1e-9 || db.Magnitude() < 1e-9) return false;
        return da.Angle(db) < 2.0 * M_PI / 180 || da.Angle(db) > M_PI - 2.0 * M_PI / 180;
    } catch (const Standard_Failure&) { return false; }
}
}
std::vector<int> faceEdges(const TopoDS_Shape& s, int face) {
    TopTools_IndexedMapOfShape fm, em; TopExp::MapShapes(s, TopAbs_FACE, fm); TopExp::MapShapes(s, TopAbs_EDGE, em);
    if (face < 1 || face > fm.Extent()) throw KernelError{"The face does not exist"};
    std::set<int> out;
    for (TopExp_Explorer x(fm(face), TopAbs_EDGE); x.More(); x.Next()) if (!BRep_Tool::Degenerated(TopoDS::Edge(x.Current()))) out.insert(em.FindIndex(x.Current()));
    return {out.begin(), out.end()};
}
std::vector<int> allEdges(const TopoDS_Shape& s) {
    TopTools_IndexedMapOfShape em; TopExp::MapShapes(s, TopAbs_EDGE, em); std::vector<int> out;
    for (int i = 1; i <= em.Extent(); ++i) if (!BRep_Tool::Degenerated(TopoDS::Edge(em(i)))) out.push_back(i);
    return out;
}
std::vector<int> tangentChain(const TopoDS_Shape& s, const std::vector<int>& edges) {
    TopTools_IndexedMapOfShape em; TopExp::MapShapes(s, TopAbs_EDGE, em);
    TopTools_IndexedDataMapOfShapeListOfShape ve; TopExp::MapShapesAndAncestors(s, TopAbs_VERTEX, TopAbs_EDGE, ve);
    std::set<int> seen;
    for (int e : edges) { if (e < 1 || e > em.Extent() || BRep_Tool::Degenerated(TopoDS::Edge(em(e)))) throw KernelError{"The edge does not exist"}; seen.insert(e); }
    std::vector<int> todo(seen.begin(), seen.end());
    while (!todo.empty()) {
        int e = todo.back(); todo.pop_back(); TopoDS_Edge a = TopoDS::Edge(em(e));
        for (TopExp_Explorer vx(a, TopAbs_VERTEX); vx.More(); vx.Next()) {
            const TopoDS_Vertex& v = TopoDS::Vertex(vx.Current()); int vi = ve.FindIndex(v); if (!vi) continue;
            for (const TopoDS_Shape& q : ve.FindFromIndex(vi)) {
                int j = em.FindIndex(q); if (!j || seen.count(j) || BRep_Tool::Degenerated(TopoDS::Edge(q))) continue;
                if (smoothAt(a, TopoDS::Edge(q), v)) { seen.insert(j); todo.push_back(j); }
            }
        }
    }
    return {seen.begin(), seen.end()};
}
}
