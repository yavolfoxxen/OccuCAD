// SPDX-License-Identifier: LGPL-2.1-or-later
// Mesh files: STL, OBJ, PLY, 3MF and GLB. This is our own code from the public descriptions of the formats, but not the reading of the Huffman codes (see inflate).
#include "formats.h"
#include "mesh.h"
#include <BRepCheck_Analyzer.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <BRepLib_MakeEdge.hxx>
#include <BRepLib_MakeVertex.hxx>
#include <BRepLib_MakeWire.hxx>
#include <ShapeUpgrade_UnifySameDomain.hxx>
#include <Standard_Failure.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <gp_Pln.hxx>
#include <gp_Trsf.hxx>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <numeric>
#include <set>
#include <sstream>
#include <unordered_map>
namespace vrcad {
namespace {
[[noreturn]] void fail(const std::string& t) { throw KernelError{t}; }
[[noreturn]] void damaged() { fail("The file is damaged"); }
constexpr size_t kMaxTriangles = 20000;   // More triangles make the solid functions too slow for the headset.
constexpr size_t kMaxData = 400u << 20;
template <class T> T get(const std::string& d, size_t at) { if (at > d.size() || d.size() - at < sizeof(T)) damaged(); T v; std::memcpy(&v, d.data() + at, sizeof v); return v; }
template <class T> void put(std::string& o, T v) { o.append((const char*)&v, sizeof v); }
bool finite(const Vec3& p) { return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z) && std::fabs(p.x) + std::fabs(p.y) + std::fabs(p.z) < 1e7; }

TriMesh readStl(const std::string& d) {
    TriMesh m; auto add = [&](Vec3 p) { m.tri.push_back((int)m.pos.size()); m.pos.push_back(p); };
    if (d.size() >= 84 && (d.size() - 84) / 50 >= get<uint32_t>(d, 80) && get<uint32_t>(d, 80) > 0 && (d.size() == 84 + 50 * (size_t)get<uint32_t>(d, 80) || d.compare(0, 5, "solid"))) {
        size_t n = get<uint32_t>(d, 80); if (n > 40 * kMaxTriangles) fail("The mesh has too many triangles");
        for (size_t i = 0; i < n; ++i) for (int k = 0; k < 3; ++k) { size_t a = 84 + 50 * i + 12 + 12 * k; add({get<float>(d, a), get<float>(d, a + 4), get<float>(d, a + 8)}); }
        return m;
    }
    std::istringstream f(d); std::string w; while (f >> w) if (w == "vertex") { Vec3 p; if (!(f >> p.x >> p.y >> p.z)) damaged(); add(p); }
    if (m.pos.empty() || m.pos.size() % 3) damaged();
    return m;
}
// OBJ and PLY can write a face with more than three corners. A PLY file can have the points after the faces.
struct Polygons {
    struct Face { size_t at, count; };   // The corners are in the triangles from the first corner.
    std::vector<Face> list;
    void add(TriMesh& m, const std::vector<int>& c) {
        if (c.size() > 3) list.push_back({m.tri.size(), c.size()});
        for (size_t i = 2; i < c.size(); ++i) m.tri.insert(m.tri.end(), {c[0], c[i - 1], c[i]});
    }
    // Triangles from the first corner can overlap or go outside a face with a corner that goes into the face.
    void divide(TriMesh& m) {
        double work = 0;
        for (auto& f : list) {
            std::vector<int> c{m.tri[f.at]};
            for (size_t i = 1; i < f.count - 1; ++i) { const size_t t = f.at + 3 * (i - 1); c.push_back(m.tri[t + 1]); }
            c.push_back(m.tri[f.at + 3 * (f.count - 2) - 1]);
            bool known = true;
            for (int i : c) if (i < 0 || i >= (int)m.pos.size() || !finite(m.pos[(size_t)i])) { known = false; break; }
            if (!known) continue;   // The reader or readMesh refuses these points later.
            occumesh::Mesh face; face.faces.resize(1);
            for (int i : c) { const auto& q = m.pos[(size_t)i]; face.points.push_back({q.x, q.y, q.z}); face.faces[0].push_back((int)face.faces[0].size()); }
            const auto& v = face.points; occumesh::V n;
            for (size_t i = 1; i + 1 < v.size(); ++i) n += occumesh::cross(v[i] - v[0], v[i + 1] - v[0]);
            const double l = occumesh::length(n); if (!(l > 1e-12)) continue;
            n = n * (1 / l);
            auto reversed = [&](occumesh::V a, occumesh::V b, occumesh::V d) { const auto x = b - a, y = d - b; return occumesh::dot(occumesh::cross(x, y), n) < -1e-9 * occumesh::length(x) * occumesh::length(y); };
            bool concave = false;
            for (size_t i = 0; i < v.size() && !concave; ++i) concave = reversed(v[(i + v.size() - 1) % v.size()], v[i], v[(i + 1) % v.size()]);
            if (!concave) continue;
            bool good = true;
            for (size_t i = 2; i < v.size() && good; ++i) {
                const auto x = v[i - 1] - v[0], y = v[i] - v[0];
                good = occumesh::dot(occumesh::cross(x, y), n) >= -1e-9 * occumesh::length(x) * occumesh::length(y);
            }
            if (good) continue;
            const double count = (double)v.size(); work += count == 4 ? 16 : count * count * count / 3;
            // A very large face keeps the first triangles, so that the headset does not stop for a long time.
            if (work > 2e8) continue;
            const auto t = occumesh::triangulate(face);
            for (size_t i = 0; i < t.size(); ++i) for (size_t k = 0; k < 3; ++k) m.tri[f.at + 3 * i + k] = c[(size_t)t[i][k]];
        }
    }
};
TriMesh readObj(const std::string& d) {
    TriMesh m; Polygons polygons; std::istringstream f(d); std::string line;
    while (std::getline(f, line)) {
        std::istringstream l(line); std::string w; l >> w;
        if (w == "v") { Vec3 p; if (!(l >> p.x >> p.y >> p.z)) damaged(); m.pos.push_back(p); }
        else if (w == "f") {
            std::vector<int> c; while (l >> w) { int i = std::atoi(w.c_str()); i = i < 0 ? (int)m.pos.size() + i : i - 1; if (i < 0 || i >= (int)m.pos.size()) damaged(); c.push_back(i); }
            polygons.add(m, c);
        }
    }
    polygons.divide(m); return m;
}
TriMesh readPly(const std::string& d) {
    struct Prop { std::string name; int size, count; bool real, sign; }; struct El { std::string name; size_t n; std::vector<Prop> p; };
    std::vector<El> els; size_t at = d.find("end_header"); if (d.compare(0, 3, "ply") || at == std::string::npos) damaged();
    std::istringstream h(d.substr(0, at)); std::string line, fmt; at = d.find('\n', at); if (at == std::string::npos) damaged(); ++at;
    auto type = [](const std::string& t, Prop& p) {
        static const std::map<std::string, std::array<int, 3>> k = {{"char", {1, 0, 1}}, {"int8", {1, 0, 1}}, {"uchar", {1, 0, 0}}, {"uint8", {1, 0, 0}}, {"short", {2, 0, 1}}, {"int16", {2, 0, 1}}, {"ushort", {2, 0, 0}}, {"uint16", {2, 0, 0}},
            {"int", {4, 0, 1}}, {"int32", {4, 0, 1}}, {"uint", {4, 0, 0}}, {"uint32", {4, 0, 0}}, {"float", {4, 1, 1}}, {"float32", {4, 1, 1}}, {"double", {8, 1, 1}}, {"float64", {8, 1, 1}}};
        auto i = k.find(t); if (i == k.end()) damaged(); p.size = i->second[0]; p.real = i->second[1]; p.sign = i->second[2];
    };
    while (std::getline(h, line)) {
        std::istringstream l(line); std::string w; l >> w;
        if (w == "format") l >> fmt; else if (w == "element") { El e; if (!(l >> e.name >> e.n)) damaged(); els.push_back(e); }
        else if (w == "property") { if (els.empty()) damaged(); Prop p{}; std::string t; l >> t; if (t == "list") { Prop c{}; l >> t; type(t, c); p.count = c.size; l >> t; } type(t, p); l >> p.name; els.back().p.push_back(p); }
    }
    const bool text = fmt == "ascii", big = fmt == "binary_big_endian"; std::istringstream f(text ? d.substr(at) : "");
    auto read = [&](int size, bool real, bool sign) -> double {
        if (text) { double v; if (!(f >> v)) damaged(); return v; }
        if (at > d.size() || d.size() - at < (size_t)size) damaged();
        char b[8]; std::memcpy(b, d.data() + at, size); at += size; if (big) std::reverse(b, b + size);
        auto as = [&](auto v) { std::memcpy(&v, b, sizeof v); return (double)v; };
        if (real) return size == 4 ? as(0.f) : as(0.0);
        if (size == 1) return sign ? as((int8_t)0) : as((uint8_t)0);
        if (size == 2) return sign ? as((int16_t)0) : as((uint16_t)0);
        return sign ? as((int32_t)0) : as((uint32_t)0);
    };
    TriMesh m; Polygons polygons;
    for (auto& e : els) for (size_t i = 0; i < e.n; ++i) {
        Vec3 v; bool any = false, color = false; std::array<uint8_t, 3> paint{}; const size_t before = m.tri.size() / 3;
        for (auto& p : e.p) {
            if (!p.count) {
                double x = read(p.size, p.real, p.sign); any = true;
                if (p.size == 1 && !p.real) { const int k = p.name == "red" ? 0 : p.name == "green" ? 1 : p.name == "blue" ? 2 : -1; if (k >= 0) { paint[(size_t)k] = (uint8_t)x; color = true; } if (p.name == "bare") m.bare.resize(std::max(before, m.tri.size() / 3), x != 0); }
                if (p.name == "x") v.x = x; else if (p.name == "y") v.y = x; else if (p.name == "z") v.z = x; continue; }
            any = true; double n = read(p.count, false, false); if (n < 0 || n > 1000) damaged();
            std::vector<int> c; for (int k = 0; k < (int)n; ++k) c.push_back((int)read(p.size, p.real, p.sign));
            if (e.name == "face" && p.name.rfind("vert", 0) == 0) polygons.add(m, c);
        }
        if (!any) break;
        if (e.name == "vertex") { m.pos.push_back(v); if (color) m.paint.push_back(paint); }
    }
    for (int i : m.tri) if (i < 0 || i >= (int)m.pos.size()) damaged();
    polygons.divide(m);
    if (m.tri.empty() && !m.pos.empty()) fail("This file has only points, and no triangles");
    return m;
}

// Decompression of "deflate" data (RFC 1951)
// The reading of the Huffman codes is a changed version of puff.c 2.3, Copyright (C) 2002-2013 Mark Adler (zlib license, see app/licenses/zlib-puff.txt).
std::string inflate(const std::string& d, size_t at, size_t size, size_t want) {
    if (want > kMaxData || size > d.size() || at > d.size() - size) damaged();
    std::string o; o.reserve(want); size_t bit = 0; const size_t bits = size * 8;
    auto next = [&](int n) { int v = 0; for (int i = 0; i < n; ++i, ++bit) { if (bit >= bits) damaged(); v |= ((unsigned char)d[at + bit / 8] >> bit % 8 & 1) << i; } return v; };
    struct Table { int count[16] = {}; std::vector<int> sym; explicit Table(const std::vector<int>& len) : sym(len.size()) { for (int l : len) ++count[l]; count[0] = 0; int off[17] = {}; for (int i = 1; i < 16; ++i) off[i + 1] = off[i] + count[i]; for (size_t i = 0; i < len.size(); ++i) if (len[i]) sym[off[len[i]]++] = (int)i; } };
    auto symbol = [&](const Table& t) { int code = 0, first = 0, index = 0; for (int l = 1; l < 16; ++l) { code |= next(1); if (code - first < t.count[l]) return t.sym[index + code - first]; index += t.count[l]; first = (first + t.count[l]) << 1; code <<= 1; } damaged(); };
    static const int lb[] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258}, le[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static const int db[] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577}, de[] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
    for (bool last = false; !last;) {
        last = next(1); int kind = next(2);
        if (kind == 0) { bit = (bit + 7) / 8 * 8; int n = next(16); next(16); for (int i = 0; i < n; ++i) o += (char)next(8); continue; }
        if (kind == 3) damaged();
        std::vector<int> l, s;
        if (kind == 1) { for (int i = 0; i < 288; ++i) l.push_back(i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8); s.assign(30, 5); }
        else {
            int a = next(5) + 257, b = next(5) + 1, c = next(4) + 4; static const int order[] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
            std::vector<int> k(19), all; for (int i = 0; i < c; ++i) k[order[i]] = next(3);
            Table t(k); while ((int)all.size() < a + b) { int v = symbol(t); if (v < 16) all.push_back(v); else { if (v == 16 && all.empty()) damaged(); int r = v == 16 ? all.back() : 0, n = v == 16 ? 3 + next(2) : v == 17 ? 3 + next(3) : 11 + next(7); all.insert(all.end(), n, r); } }
            if ((int)all.size() != a + b) damaged(); l.assign(all.begin(), all.begin() + a); s.assign(all.begin() + a, all.end());
        }
        Table tl(l), ts(s);
        for (;;) {
            int v = symbol(tl); if (v == 256) break;
            if (v < 256) o += (char)v;
            else {
                if ((v -= 257) >= 29) damaged();
                int n = lb[v] + next(le[v]), q = symbol(ts); if (q >= 30) damaged();
                size_t back = db[q] + next(de[q]); if (back > o.size()) damaged();
                for (int i = 0; i < n; ++i) o += o[o.size() - back];
            }
            if (o.size() > want) damaged();
        }
    }
    return o;
}
// Goes through the tags of an XML text. "end" is true for a closing tag.
struct Tag { std::string name, all; bool end = false;
    std::string operator[](const char* k) const {
        for (size_t i = all.find(k); i != std::string::npos; i = all.find(k, i + 1)) {
            size_t e = i + std::strlen(k); if (!i || !std::isspace((unsigned char)all[i - 1])) continue;
            while (e < all.size() && std::isspace((unsigned char)all[e])) ++e;
            if (e >= all.size() || all[e] != '=') continue;
            size_t a = all.find_first_of("\"'", e); if (a == std::string::npos) return ""; size_t b = all.find(all[a], a + 1); return b == std::string::npos ? "" : all.substr(a + 1, b - a - 1);
        }
        return "";
    } };
void tags(const std::string& x, const std::function<void(const Tag&)>& f) {
    for (size_t i = x.find('<'); i != std::string::npos; i = x.find('<', i + 1)) {
        if (!x.compare(i, 4, "<!--")) { i = x.find("-->", i); if (i == std::string::npos) return; continue; }
        size_t e = x.find('>', i); if (e == std::string::npos) return;
        Tag t; t.end = x[i + 1] == '/'; size_t a = i + 1 + t.end, b = x.find_first_of(" \t\r\n/>", a); t.name = x.substr(a, b - a); t.all = x.substr(b, e - b);
        if (size_t c = t.name.find(':'); c != std::string::npos) t.name.erase(0, c + 1);
        f(t); i = e;
    }
}
struct Place { double m[12] = {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0}; Vec3 operator()(Vec3 p) const { return {p.x * m[0] + p.y * m[3] + p.z * m[6] + m[9], p.x * m[1] + p.y * m[4] + p.z * m[7] + m[10], p.x * m[2] + p.y * m[5] + p.z * m[8] + m[11]}; } };
Place place(const std::string& t) { Place p; if (!t.empty()) { std::istringstream f(t); for (double& v : p.m) if (!(f >> v)) damaged(); } return p; }
std::vector<TriMesh> read3mf(const std::string& d) {
    auto files = readZip(d); std::string model; for (auto& [n, x] : files) if (n.size() > 6 && !n.compare(n.size() - 6, 6, ".model") && x.size() > model.size()) model = x;
    if (model.empty()) damaged();
    struct Part { std::string id; Place at; }; struct Object { TriMesh m; std::vector<Part> parts; };
    std::map<std::string, Object> objects; std::vector<Part> build; Object* o = nullptr; double unit = 1;
    auto n = [](const std::string& s) { return std::strtod(s.c_str(), nullptr); };
    tags(model, [&](const Tag& t) {
        if (t.end) { if (t.name == "object") o = nullptr; return; }
        if (t.name == "model") { std::string u = t["unit"]; unit = u == "micron" ? 0.001 : u == "centimeter" ? 10 : u == "inch" ? 25.4 : u == "foot" ? 304.8 : u == "meter" ? 1000 : 1; }
        else if (t.name == "object") o = &objects[t["id"]];
        else if (t.name == "vertex" && o) o->m.pos.push_back({n(t["x"]), n(t["y"]), n(t["z"])});
        else if (t.name == "triangle" && o) for (auto* k : {"v1", "v2", "v3"}) { int i = std::atoi(t[k].c_str()); if (i < 0 || i >= (int)o->m.pos.size()) damaged(); o->m.tri.push_back(i); }
        else if (t.name == "component" && o) o->parts.push_back({t["objectid"], place(t["transform"])});
        else if (t.name == "item") build.push_back({t["objectid"], place(t["transform"])});
    });
    std::vector<TriMesh> out; size_t total = 0;
    std::function<void(const Part&, std::vector<Place>, int)> add = [&](const Part& p, std::vector<Place> way, int depth) {
        auto it = objects.find(p.id); if (it == objects.end() || depth > 8) damaged(); way.push_back(p.at);
        if (!it->second.m.tri.empty()) {
            TriMesh m = it->second.m; if ((total += m.tri.size() / 3) > 40 * kMaxTriangles) fail("The mesh has too many triangles");
            for (auto& q : m.pos) { for (size_t i = way.size(); i-- > 0;) q = way[i](q); q = {q.x * unit, q.y * unit, q.z * unit}; }
            // A mirror changes the direction of the triangles. Reverse them to keep the inside and the cavities.
            bool mirror = false;
            for (auto& w : way) {
                const double* a = w.m;
                const double det = a[0] * (a[4] * a[8] - a[5] * a[7]) - a[1] * (a[3] * a[8] - a[5] * a[6]) + a[2] * (a[3] * a[7] - a[4] * a[6]);
                if (det < 0) mirror = !mirror;
            }
            if (mirror) for (size_t i = 0; i + 2 < m.tri.size(); i += 3) std::swap(m.tri[i + 1], m.tri[i + 2]);
            out.push_back(m);
        }
        for (auto& c : it->second.parts) add(c, way, depth + 1);
    };
    if (build.empty()) for (auto& [id, x] : objects) build.push_back({id, {}});
    for (auto& b : build) add(b, {}, 0);
    return out;
}
}
std::map<std::string, std::string> readZip(const std::string& d) {
    size_t e = d.rfind("PK\5\6"); if (e == std::string::npos) damaged();
    int n = get<uint16_t>(d, e + 10); size_t at = get<uint32_t>(d, e + 16), total = 0; std::map<std::string, std::string> r;
    for (int i = 0; i < n; ++i) {
        if (get<uint32_t>(d, at) != 0x02014b50) damaged();
        int kind = get<uint16_t>(d, at + 10), ln = get<uint16_t>(d, at + 28), lx = get<uint16_t>(d, at + 30), lc = get<uint16_t>(d, at + 32); size_t size = get<uint32_t>(d, at + 20), full = get<uint32_t>(d, at + 24), local = get<uint32_t>(d, at + 42);
        if (at + 46 + ln > d.size()) damaged();
        std::string name = d.substr(at + 46, ln); at += 46 + ln + lx + lc;
        if (get<uint32_t>(d, local) != 0x04034b50) damaged();
        size_t data = local + 30 + get<uint16_t>(d, local + 26) + get<uint16_t>(d, local + 28);
        if (data > d.size() || size > d.size() - data || (total += full) > kMaxData) damaged();
        if (name.size() < 6 || name.compare(name.size() - 6, 6, ".model")) continue;   // Pictures are not necessary.
        if (kind == 0) r[name] = d.substr(data, size); else if (kind == 8) r[name] = inflate(d, data, size, full); else fail("The app cannot open this type of compressed file");
    }
    return r;
}
std::vector<TriMesh> readMesh(const std::string& d, const std::string& format) {
    std::vector<TriMesh> r; if (format == "3mf") r = read3mf(d); else r.push_back(format == "stl" ? readStl(d) : format == "obj" ? readObj(d) : readPly(d));
    size_t n = 0; for (auto& m : r) { n += m.tri.size() / 3; for (auto& p : m.pos) if (!finite(p)) damaged(); }
    if (!n) fail("The file has no triangles");
    return r;
}
// Some programs write triangles with three points on one line. Such a triangle has no plane.
// The triangle on the other side of its longest side (a, b) then gets the point c on this side. Thus two triangles with an area replace the two.
static void flattenThin(TriMesh& m) {
    auto at = [&](int k) { auto& p = m.pos[(size_t)k]; return gp_Vec(p.x, p.y, p.z); };
    auto thin = [&](size_t t, int& longest) {   // The height is less than 1e-5 mm.
        double best = 0; for (int k = 0; k < 3; ++k) { const double l = (at(m.tri[3 * t + (k + 1) % 3]) - at(m.tri[3 * t + k])).Magnitude(); if (l > best) { best = l; longest = k; } }
        const gp_Vec o = at(m.tri[3 * t]); return (at(m.tri[3 * t + 1]) - o).Crossed(at(m.tri[3 * t + 2]) - o).Magnitude() < 1e-5 * best;
    };
    std::vector<size_t> todo; int k = 0; for (size_t t = 0; t < m.tri.size() / 3; ++t) if (thin(t, k)) todo.push_back(t);
    if (todo.empty()) return;
    std::map<std::pair<int, int>, std::set<size_t>> of; std::vector<bool> gone(m.tri.size() / 3);
    auto note = [&](size_t t, bool add) { for (int i = 0; i < 3; ++i) { auto& s = of[{m.tri[3 * t + i], m.tri[3 * t + (i + 1) % 3]}]; if (add) s.insert(t); else s.erase(t); } };
    for (size_t t = 0; t < gone.size(); ++t) note(t, true);
    for (size_t left = 20 * todo.size() + 100; !todo.empty() && left > 0; --left) {
        const size_t t = todo.back(); todo.pop_back(); if (gone[t] || !thin(t, k)) continue;
        const int a = m.tri[3 * t + k], b = m.tri[3 * t + (k + 1) % 3], c = m.tri[3 * t + (k + 2) % 3]; auto& near = of[{b, a}]; if (near.empty()) continue;
        size_t o = *near.begin(); int j; for (size_t q : near) if (!thin(q, j)) { o = q; break; }
        int d = a; for (int i = 0; i < 3; ++i) if (int q = m.tri[3 * o + i]; q != a && q != b) d = q;
        note(t, false); note(o, false);
        if (d == c) { gone[t] = gone[o] = true; continue; }   // The two are the same triangle with opposite directions.
        const int one[3] = {c, a, d}, two[3] = {c, d, b}; for (int i = 0; i < 3; ++i) { m.tri[3 * t + i] = one[i]; m.tri[3 * o + i] = two[i]; }
        note(t, true); note(o, true); todo.push_back(t); todo.push_back(o);
    }
    std::vector<int> r; for (size_t t = 0; t < gone.size(); ++t) if (!gone[t]) r.insert(r.end(), m.tri.begin() + (std::ptrdiff_t)(3 * t), m.tri.begin() + (std::ptrdiff_t)(3 * t + 3)); m.tri = std::move(r);
}
TopoDS_Shape meshSolid(const TriMesh& raw) {
    TriMesh m = weld(raw); if (m.tri.size() / 3 <= kMaxTriangles) flattenThin(m); const int n = (int)m.tri.size() / 3;
    if (n < 4) fail("The mesh is not a solid");
    if ((size_t)n > kMaxTriangles) fail("The mesh has " + std::to_string(n) + " triangles. The maximum is " + std::to_string(kMaxTriangles) + (raw.tri.size() / 3 > kMostRead ? ". Make it simpler on a PC" : ". The mesh tools can make it simpler"));
    // Each edge must have two triangles.
    std::map<std::pair<int, int>, std::vector<int>> sides; for (int i = 0; i < n; ++i) for (int k = 0; k < 3; ++k) { int a = m.tri[3 * i + k], b = m.tri[3 * i + (k + 1) % 3]; sides[std::minmax(a, b)].push_back(i); }
    // "pair" is the number of the edge of each side of a triangle. If two parts touch along one edge, this edge has four triangles or more.
    // Then sort them by their angle around the edge. The two triangles with material between them make one edge.
    std::vector<std::array<int, 2>> two; std::vector<std::pair<int, int>> ends; std::vector<int> pair(3 * n);
    auto side = [&](int t, std::pair<int, int> e) { for (int k = 0; k < 3; ++k) if (std::minmax(m.tri[3 * t + k], m.tri[3 * t + (k + 1) % 3]) == std::pair<const int&, const int&>(e.first, e.second)) return 3 * t + k; return -1; };
    auto join = [&](std::pair<int, int> e, int a, int b) { pair[(size_t)side(a, e)] = pair[(size_t)side(b, e)] = (int)two.size(); two.push_back({a, b}); ends.push_back(e); };
    for (auto& [e, t] : sides) {
        if (t.size() < 2) fail("The mesh has holes. Repair it with the mesh tools");
        if (t.size() == 2) { join(e, t[0], t[1]); continue; }
        const char* bad = "More than two triangles use one edge of the mesh. Repair it with the mesh tools"; if (t.size() % 2) fail(bad);
        auto at = [&](int k) { auto& p = m.pos[(size_t)k]; return gp_Vec(p.x, p.y, p.z); };
        const gp_Vec o = at(e.first); gp_Vec d = at(e.second) - o; if (d.Magnitude() < 1e-12) fail(bad); d.Normalize();
        struct Turn { double angle; bool ahead; int t; }; std::vector<Turn> v; gp_Vec x, y;
        for (int f : t) {
            const int k = side(f, e); gp_Vec u = at(m.tri[3 * (k / 3) + (k + 2) % 3]) - o; u -= d * u.Dot(d); if (u.Magnitude() < 1e-12) fail(bad);
            if (v.empty()) { x = u.Normalized(); y = d.Crossed(x); }
            v.push_back({v.empty() ? 0 : std::atan2(u.Dot(y), u.Dot(x)), m.tri[(size_t)k] == e.first, f});
        }
        std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.angle < b.angle; });
        if (2 * std::count_if(v.begin(), v.end(), [](auto& q) { return q.ahead; }) != (std::ptrdiff_t)v.size()) fail(bad);
        // The material is before a triangle that goes ahead. Thus its partner is the nearest free triangle before it. Two turns are sufficient, because the sequence is a circle.
        std::vector<int> open; std::vector<bool> used(v.size());
        for (size_t i = 0; i < 2 * v.size(); ++i) {
            const size_t k = i % v.size(); if (used[k]) continue;
            if (!v[k].ahead) { if (i < v.size()) open.push_back((int)k); }
            else if (!open.empty()) { const size_t b = (size_t)open.back(); open.pop_back(); used[k] = used[b] = true; join(e, v[k].t, v[b].t); }
        }
    }
    // Connected parts. All triangles of a part get the same orientation.
    std::vector<int> part(n, -1); int parts = 0; auto has = [&](int t, int a, int b) { for (int k = 0; k < 3; ++k) if (m.tri[3 * t + k] == a && m.tri[3 * t + (k + 1) % 3] == b) return true; return false; };
    for (int s = 0; s < n; ++s) if (part[s] < 0) {
        std::vector<int> todo{s}; part[s] = parts;
        while (!todo.empty()) { int t = todo.back(); todo.pop_back(); for (int k = 0; k < 3; ++k) { int a = m.tri[3 * t + k], b = m.tri[3 * t + (k + 1) % 3]; auto& q = two[(size_t)pair[3 * t + k]]; int o = q[0] == t ? q[1] : q[0]; bool same = has(o, a, b); if (part[o] < 0) { if (same) { std::swap(m.tri[3 * o], m.tri[3 * o + 1]); std::swap(pair[3 * o + 1], pair[3 * o + 2]); } part[o] = parts; todo.push_back(o); } else if (same && o != t) fail("The mesh has no inside. Repair it with the mesh tools"); } }
        ++parts;
    }
    try {
        BRep_Builder bb; std::vector<TopoDS_Vertex> v; for (auto& p : m.pos) v.push_back(BRepLib_MakeVertex(gp_Pnt(p.x, p.y, p.z)));
        std::vector<TopoDS_Edge> edges; for (auto& e : ends) { BRepLib_MakeEdge k(v[e.first], v[e.second]); if (!k.IsDone()) fail("The mesh has triangles that are too small"); edges.push_back(k.Edge()); }
        std::vector<TopoDS_Shell> shells(parts); std::vector<double> vol(parts, 0); for (auto& s : shells) bb.MakeShell(s);
        for (int i = 0; i < n; ++i) {
            const int* t = &m.tri[3 * i]; gp_Pnt p[3]; for (int k = 0; k < 3; ++k) p[k] = gp_Pnt(m.pos[t[k]].x, m.pos[t[k]].y, m.pos[t[k]].z);
            gp_Vec c = gp_Vec(p[0], p[1]).Crossed(gp_Vec(p[0], p[2])); vol[part[i]] += p[0].XYZ() * (p[1].XYZ() ^ p[2].XYZ()) / 6;
            if (c.Magnitude() < 1e-12) fail("The mesh has triangles without an area. Repair it with the mesh tools");
            TopoDS_Wire w; bb.MakeWire(w); for (int k = 0; k < 3; ++k) { int a = t[k], b = t[(k + 1) % 3]; TopoDS_Edge e = edges[(size_t)pair[3 * i + k]]; bb.Add(w, a < b ? e : TopoDS::Edge(e.Reversed())); } w.Closed(true);
            BRepBuilderAPI_MakeFace f(gp_Pln(p[0], gp_Dir(c)), w, true); if (!f.IsDone()) fail("The mesh is not a solid"); bb.Add(shells[part[i]], f.Face());
        }
        // A part inside a different part, with the opposite direction, is a cavity.
        std::vector<int> order(parts); std::iota(order.begin(), order.end(), 0); std::sort(order.begin(), order.end(), [&](int a, int b) { return std::fabs(vol[a]) > std::fabs(vol[b]); });
        std::vector<std::pair<TopoDS_Solid, int>> solids;
        std::vector<int> first(parts, 0); for (int i = n; i-- > 0;) first[part[i]] = m.tri[3 * i];
        for (int s : order) {
            if (std::fabs(vol[s]) < 1e-9) continue;
            shells[s].Closed(true); bool cavity = false;
            if (vol[s] < 0) for (size_t i = solids.size(); i-- > 0 && !cavity;) { BRepClass3d_SolidClassifier in(solids[i].first, BRep_Tool::Pnt(v[first[s]]), 1e-6); if (in.State() == TopAbs_IN) { bb.Add(solids[i].first, shells[s]); cavity = true; } }
            if (!cavity) { TopoDS_Solid o; bb.MakeSolid(o); bb.Add(o, vol[s] < 0 ? shells[s].Reversed() : TopoDS_Shape(shells[s])); solids.push_back({o, s}); }
        }
        if (solids.empty()) fail("The mesh is not a solid");
        TopoDS_Compound all; bb.MakeCompound(all); for (auto& s : solids) bb.Add(all, s.first);
        TopoDS_Shape r = solids.size() == 1 ? TopoDS_Shape(solids[0].first) : TopoDS_Shape(all);
        // Triangles on one plane become one face.
        ShapeUpgrade_UnifySameDomain u(r, true, true, false); u.SetAngularTolerance(1e-4); u.SetLinearTolerance(1e-4); u.Build(); TopoDS_Shape q = u.Shape();
        // Rarely, the union of the faces has an incorrect border. Then the triangles stay.
        return !q.IsNull() && std::fabs(volume(q) - volume(r)) < 1e-4 * std::fabs(volume(r)) && BRepCheck_Analyzer(q).IsValid() ? q : r;
    } catch (const Standard_Failure&) { fail("The app cannot make a solid from this mesh"); }
}
// A mesh with a normal in each corner, for a viewer. A sculpture has no sharp edges.
static Mesh shaded(const TriMesh& t) {
    Mesh m; std::vector<Vec3> n(t.pos.size());
    for (size_t i = 0; i + 2 < t.tri.size(); i += 3) {
        const Vec3 &a = t.pos[(size_t)t.tri[i]], &b = t.pos[(size_t)t.tri[i + 1]], &c = t.pos[(size_t)t.tri[i + 2]]; const Vec3 u{b.x - a.x, b.y - a.y, b.z - a.z}, v{c.x - a.x, c.y - a.y, c.z - a.z}, w{u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x};
        for (int k = 0; k < 3; ++k) { Vec3& q = n[(size_t)t.tri[i + (size_t)k]]; q = {q.x + w.x, q.y + w.y, q.z + w.z}; }
    }
    for (size_t i = 0; i < n.size(); ++i) { const double l = std::hypot(n[i].x, n[i].y, n[i].z), k = l > 0 ? 1 / l : 0; const Vec3& p = t.pos[i]; for (double x : {p.x, p.y, p.z}) m.pos.push_back((float)x); for (double x : {n[i].x * k, n[i].y * k, l > 0 ? n[i].z * k : 1}) m.nrm.push_back((float)x); }
    m.tri.assign(t.tri.begin(), t.tri.end()); return m;
}
void writeMesh(const Named& bodies, const std::string& format, const std::string& path, const Colors& solidColors, const std::vector<NamedMesh>& meshes) {
    Colors colors = solidColors; colors.resize(bodies.size()); for (auto& m : meshes) colors.push_back(m.color);
    std::string o; char b[500];
    if (format == "glb") {   // Binary glTF 2.0. Its unit is the metre, and Y is up.
        std::string bin, views, acc, shapes, nodes, list, materials; int k = 0, count = 0; size_t at = 0;   // count: accessors. Each has its own view.
        auto view = [&](const std::string& data, int target) { std::snprintf(b, sizeof b, "%s{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":%zu,\"target\":%d}", at ? "," : "", at, data.size(), target); views += b; bin += data; at += data.size(); };
        auto add = [&](const std::string& name, const Mesh& m, const std::vector<std::array<uint8_t, 3>>& paint = {}) {
            std::string p((const char*)m.pos.data(), m.pos.size() * 4), q((const char*)m.nrm.data(), m.nrm.size() * 4), t; for (int i : m.tri) put(t, (uint32_t)i);
            float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f}; for (size_t i = 0; i < m.pos.size(); ++i) { lo[i % 3] = std::min(lo[i % 3], m.pos[i]); hi[i % 3] = std::max(hi[i % 3], m.pos[i]); }
            const int f = count; count += paint.empty() ? 3 : 4; view(p, 34962); view(q, 34962); view(t, 34963); size_t n = m.pos.size() / 3; const char* c = k ? "," : "";
            std::snprintf(b, sizeof b, "%s{\"bufferView\":%d,\"componentType\":5126,\"count\":%zu,\"type\":\"VEC3\",\"min\":[%.9g,%.9g,%.9g],\"max\":[%.9g,%.9g,%.9g]}", c, f, n, lo[0], lo[1], lo[2], hi[0], hi[1], hi[2]); acc += b;
            std::snprintf(b, sizeof b, ",{\"bufferView\":%d,\"componentType\":5126,\"count\":%zu,\"type\":\"VEC3\"},{\"bufferView\":%d,\"componentType\":5125,\"count\":%zu,\"type\":\"SCALAR\"}", f + 1, n, f + 2, m.tri.size()); acc += b; std::string color;
            if (!paint.empty()) {   // glTF uses linear colors.
                std::string v; for (auto& x : paint) for (int i = 0; i < 4; ++i) put(v, (uint16_t)std::lround(i < 3 ? 65535 * std::pow(x[(size_t)i] / 255.0, 2.2) : 65535));
                view(v, 34962); std::snprintf(b, sizeof b, ",{\"bufferView\":%d,\"componentType\":5123,\"normalized\":true,\"count\":%zu,\"type\":\"VEC4\"}", f + 3, n); acc += b; color = ",\"COLOR_0\":" + std::to_string(f + 3);
            }
            std::snprintf(b, sizeof b, "\",\"primitives\":[{\"attributes\":{\"POSITION\":%d,\"NORMAL\":%d%s},\"indices\":%d,\"material\":%d}]}", f, f + 1, color.c_str(), f + 2, k); shapes += c + ("{\"name\":\"" + escaped(name, true)) + b;
            nodes += ",{\"name\":\"" + escaped(name, true) + "\",\"mesh\":" + std::to_string(k) + "}";
            double rgb[3] = {0.7, 0.72, 0.75}; if (!paint.empty()) rgb[0] = rgb[1] = rgb[2] = 1; else if ((size_t)k < colors.size() && !colors[(size_t)k].empty()) for (int i = 0; i < 3; ++i) rgb[i] = std::pow(std::stoi(colors[(size_t)k].substr(1 + 2 * (size_t)i, 2), nullptr, 16) / 255.0, 2.2);
            std::snprintf(b, sizeof b, "%s{\"pbrMetallicRoughness\":{\"baseColorFactor\":[%.4f,%.4f,%.4f,1],\"metallicFactor\":0.1,\"roughnessFactor\":0.6}}", c, rgb[0], rgb[1], rgb[2]); materials += b;
            list += (k ? "," : "") + std::to_string(k + 1); ++k;
        };
        for (auto& [name, s] : bodies) add(name, tessellate(ownEdges(s), 0.02));
        for (auto& m : meshes) { if (m.mesh.paint.empty()) { add(m.name, shaded(m.mesh)); continue; } const TriMesh own = ownColors(m.mesh, m.color); add(m.name, shaded(own), own.paint); }
        std::string j = "{\"asset\":{\"version\":\"2.0\",\"generator\":\"OccuCAD\"},\"scene\":0,\"scenes\":[{\"nodes\":[0]}],\"nodes\":[{\"name\":\"Part\",\"rotation\":[-0.70710678,0,0,0.70710678],\"scale\":[0.001,0.001,0.001],\"children\":[" + list + "]}" + nodes +
            "],\"meshes\":[" + shapes + "],\"materials\":[" + materials + "],\"accessors\":[" + acc + "],\"bufferViews\":[" + views + "],\"buffers\":[{\"byteLength\":" + std::to_string(bin.size()) + "}]}";
        while (j.size() % 4) j += ' ';
        put(o, 0x46546C67u); put(o, 2u); put(o, (uint32_t)(28 + j.size() + bin.size())); put(o, (uint32_t)j.size()); put(o, 0x4E4F534Au); o += j; put(o, (uint32_t)bin.size()); put(o, 0x004E4942u); o += bin;
    } else {
        std::vector<TriMesh> all; size_t nv = 0, nt = 0; for (auto& [name, s] : bodies) { all.push_back(weldedMesh(s, 0.02)); nv += all.back().pos.size(); nt += all.back().tri.size() / 3; }
        std::vector<std::string> names; for (auto& x : bodies) names.push_back(x.first);
        for (auto& m : meshes) { all.push_back(m.mesh); names.push_back(m.name); nv += m.mesh.pos.size(); nt += m.mesh.tri.size() / 3; }
        const bool paint = std::any_of(meshes.begin(), meshes.end(), [](auto& m) { return !m.mesh.paint.empty(); });   // Without paint, the file has no colors.
        if (paint) { nv = 0; for (size_t i = 0; i < all.size(); ++i) { all[i] = ownColors(all[i], colors[i]); nv += all[i].pos.size(); } }
        const bool ply = format == "ply"; if (ply) o = "ply\nformat binary_little_endian 1.0\ncomment OccuCAD. Unit: millimetre\nelement vertex " + std::to_string(nv) + "\nproperty float x\nproperty float y\nproperty float z\n" + (paint ? "property uchar red\nproperty uchar green\nproperty uchar blue\n" : "") + "element face " + std::to_string(nt) + "\nproperty list uchar int vertex_indices\nend_header\n";
        else o = "# OccuCAD. Unit: millimetre\n";
        if (ply) for (auto& m : all) for (size_t i = 0; i < m.pos.size(); ++i) { const Vec3& p = m.pos[i]; put(o, (float)p.x); put(o, (float)p.y); put(o, (float)p.z); if (paint) for (uint8_t v : m.paint[i]) put(o, v); }
        int base = 0;
        for (size_t i = 0; i < all.size(); ++i) {
            auto& m = all[i];
            if (!ply) { o += "o " + escaped(names[i], true) + "\n"; for (size_t k = 0; k < m.pos.size(); ++k) { const Vec3& p = m.pos[k]; std::snprintf(b, sizeof b, "v %.9g %.9g %.9g", p.x, p.y, p.z); o += b; if (paint) { std::snprintf(b, sizeof b, " %.4g %.4g %.4g", m.paint[k][0] / 255.0, m.paint[k][1] / 255.0, m.paint[k][2] / 255.0); o += b; } o += '\n'; } }
            for (size_t k = 0; k < m.tri.size(); k += 3) { if (ply) { put(o, (uint8_t)3); for (int j = 0; j < 3; ++j) put(o, (int32_t)(base + m.tri[k + j])); } else { std::snprintf(b, sizeof b, "f %d %d %d\n", base + m.tri[k] + 1, base + m.tri[k + 1] + 1, base + m.tri[k + 2] + 1); o += b; } }
            base += (int)m.pos.size();
        }
    }
    writeFile(path, o);
}
bool writeStl(const TopoDS_Shape& s, const std::string& path, double defl, const std::vector<NamedMesh>& meshes) {
    Mesh m; size_t n = 0; TopExp_Explorer some(s, TopAbs_FACE); if (some.More()) { m = tessellate(ownEdges(s), defl); n = m.tri.size() / 3; }
    for (auto& x : meshes) n += x.mesh.tri.size() / 3;
    FILE* f = std::fopen(path.c_str(), "wb"); if (!f) return false;
    char head[80] = "VR CAD binary STL. Units: millimetres"; const uint32_t count = (uint32_t)n;
    bool ok = std::fwrite(head, 1, 80, f) == 80 && std::fwrite(&count, 4, 1, f) == 1;
    auto put3 = [&](const float (&p)[9]) {
        float v[12]; std::copy(p, p + 9, v + 3);
        gp_Vec a(v[6] - v[3], v[7] - v[4], v[8] - v[5]), b(v[9] - v[3], v[10] - v[4], v[11] - v[5]), c = a.Crossed(b);
        if (c.Magnitude() > 0) c.Normalize();
        v[0] = (float)c.X(); v[1] = (float)c.Y(); v[2] = (float)c.Z(); const uint16_t z = 0;
        ok = ok && std::fwrite(v, 4, 12, f) == 12 && std::fwrite(&z, 2, 1, f) == 1;
    };
    float p[9];
    for (size_t i = 0; i + 2 < m.tri.size(); i += 3) { for (size_t k = 0; k < 9; ++k) p[k] = m.pos[3 * (size_t)m.tri[i + k / 3] + k % 3]; put3(p); }
    for (auto& x : meshes) for (size_t i = 0; i + 2 < x.mesh.tri.size(); i += 3) { for (size_t k = 0; k < 3; ++k) { const Vec3& q = x.mesh.pos[(size_t)x.mesh.tri[i + k]]; p[3 * k] = (float)q.x; p[3 * k + 1] = (float)q.y; p[3 * k + 2] = (float)q.z; } put3(p); }
    return std::fclose(f) == 0 && ok;
}
}
