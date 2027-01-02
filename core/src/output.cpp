// SPDX-License-Identifier: LGPL-2.1-or-later
// 3MF export and measurements between two items.
#include "formats.h"
#include "kernel.h"
#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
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
TriMesh weld(const TriMesh& m) {
    Weld w; TriMesh r; std::vector<int> n; for (auto& p : m.pos) n.push_back(w.add(p));
    for (size_t i = 0; i + 2 < m.tri.size(); i += 3) { int a = n[m.tri[i]], b = n[m.tri[i + 1]], c = n[m.tri[i + 2]]; if (a != b && b != c && a != c) r.tri.insert(r.tri.end(), {a, b, c}); }
    r.pos = std::move(w.p); return r;
}
TriMesh weldedMesh(const TopoDS_Shape& s, double defl, bool quickFlat) {
    Mesh m = tessellate(ownEdges(s), defl, quickFlat); TriMesh r;
    for (size_t i = 0; i + 2 < m.pos.size(); i += 3) r.pos.push_back({m.pos[i], m.pos[i + 1], m.pos[i + 2]});
    r.tri.assign(m.tri.begin(), m.tri.end()); return weld(r);
}
bool write3mf(const Named& v, const std::string& path, double defl, const Colors& solidColors, const std::vector<NamedMesh>& meshes) {
    Colors colors = solidColors; colors.resize(v.size()); for (auto& m : meshes) colors.push_back(m.color);
    const bool paint = std::any_of(meshes.begin(), meshes.end(), [](auto& m) { return !m.mesh.paint.empty(); });
    std::string x = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<model unit=\"millimeter\" xml:lang=\"en-US\" xmlns=\"http://schemas.microsoft.com/3dmanufacturing/core/2015/02\"" + std::string(paint ? " xmlns:m=\"http://schemas.microsoft.com/3dmanufacturing/material/2015/02\"" : "") + ">\n<metadata name=\"Application\">OccuCAD</metadata>\n<resources>\n", items; char b[160]; int id = 0;
    std::string base; for (auto& c : colors) if (!c.empty()) base += "<base name=\"" + c + "\" displaycolor=\"" + c + "\"/>";   // One material for each solid with a color
    const int first = (int)(v.size() + meshes.size()) + 1; int used = 0, group = first; if (!base.empty()) x += "<basematerials id=\"" + std::to_string(first) + "\">" + base + "</basematerials>\n";
    auto add = [&](const std::string& name, const TriMesh& m) {
        std::string list, painted; if (!m.paint.empty()) { painted = paintedTriangles(m, ++group, list); x += list; }
        const std::string color = (size_t)id < colors.size() && !colors[(size_t)id].empty() ? " pid=\"" + std::to_string(first) + "\" pindex=\"" + std::to_string(used++) + "\"" : "";
        x += "<object id=\"" + std::to_string(++id) + "\" type=\"model\" name=\"" + escaped(name) + "\"" + color + "><mesh><vertices>\n";
        for (auto& p : m.pos) { std::snprintf(b, sizeof b, "<vertex x=\"%.9g\" y=\"%.9g\" z=\"%.9g\"/>\n", p.x, p.y, p.z); x += b; }
        x += "</vertices><triangles>\n";
        x += painted; if (painted.empty()) for (size_t i = 0; i + 2 < m.tri.size(); i += 3) { std::snprintf(b, sizeof b, "<triangle v1=\"%d\" v2=\"%d\" v3=\"%d\"/>\n", m.tri[i], m.tri[i + 1], m.tri[i + 2]); x += b; }
        x += "</triangles></mesh></object>\n"; items += "<item objectid=\"" + std::to_string(id) + "\"/>\n";
    };
    for (auto& [name, s] : v) add(name, weldedMesh(s, defl));
    for (auto& m : meshes) add(m.name, m.mesh);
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
bool axisOf(const TopoDS_Shape& s, const Item& i, gp_Ax1& axis) {
    TopoDS_Shape q = sub(s, i);
    try {
        if (i.face) {
            BRepAdaptor_Surface a(TopoDS::Face(q));
            switch (a.GetType()) {
                case GeomAbs_Cylinder: axis = a.Cylinder().Axis(); return true;
                case GeomAbs_Cone: axis = a.Cone().Axis(); return true;
                case GeomAbs_Torus: axis = a.Torus().Axis(); return true;
                case GeomAbs_SurfaceOfRevolution: axis = a.AxeOfRevolution(); return true;
                default: return false;
            }
        }
        BRepAdaptor_Curve c(TopoDS::Edge(q));
        if (c.GetType() == GeomAbs_Line) axis = c.Line().Position();
        else if (c.GetType() == GeomAbs_Circle) axis = c.Circle().Axis();
        else return false;
        return true;
    } catch (const Standard_Failure&) { return false; }
}
// The distance from the axis of a round item to the axis, the straight edge or the flat face of the other item
static void centers(Between& r, const TopoDS_Shape& a, const Item& ia, const ItemInfo& i, const TopoDS_Shape& b, const Item& ib, const ItemInfo& j) {
    gp_Ax1 x, y; const bool lineA = axisOf(a, ia, x), lineB = axisOf(b, ib, y), roundA = lineA && i.kind != "line", roundB = lineB && j.kind != "line"; if (!roundA && !roundB) return;
    const gp_Pnt nearA(r.a.x, r.a.y, r.a.z), nearB(r.b.x, r.b.y, r.b.z); auto on = [](const gp_Ax1& l, const gp_Pnt& p) { return l.Location().Translated(gp_Vec(l.Direction()) * gp_Vec(l.Location(), p).Dot(gp_Vec(l.Direction()))); };
    gp_Pnt p, q;
    if (lineA && lineB) {
        const gp_Vec u(x.Direction()), v(y.Direction()), n = u.Crossed(v);
        if (n.Magnitude() < 1e-9) { p = on(x, nearA); q = on(y, p); }
        else {   // The common perpendicular of the two lines
            const gp_Vec w(x.Location(), y.Location()); p = x.Location().Translated(u * (w.Crossed(v).Dot(n) / n.SquareMagnitude())); q = on(y, p);
        }
    } else {
        const ItemInfo& f = lineA ? j : i; const gp_Ax1& l = lineA ? x : y; const gp_Vec n(f.dir.x, f.dir.y, f.dir.z); if (!f.flat || std::fabs(n.Dot(gp_Vec(l.Direction()))) > 1e-9) return;   // The face must be parallel to the axis.
        const gp_Pnt c = on(l, lineA ? nearA : nearB), e = c.Translated(n * gp_Vec(c, lineA ? nearB : nearA).Dot(n)); p = lineA ? c : e; q = lineA ? e : c;
    }
    if ((r.centers = p.Distance(q)) < 1e-6) { r.centers = 0; return; }
    r.c = {p.X(), p.Y(), p.Z()}; r.d = {q.X(), q.Y(), q.Z()};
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
    centers(r, a, ia, i, b, ib, j);
    return r;
}
}
