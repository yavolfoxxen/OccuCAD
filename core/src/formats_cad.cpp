// SPDX-License-Identifier: LGPL-2.1-or-later
// STEP, IGES and BREP files with OpenCASCADE. DXF files for sketches: our own code.
#include "formats.h"
#include "spline.h"
#include <BRepBuilderAPI_Copy.hxx>
#include <BRepBuilderAPI_MakeSolid.hxx>
#include <BRepBuilderAPI_Sewing.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRep_Tool.hxx>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <ShapeFix_Shape.hxx>
#include <Standard_Failure.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <gp.hxx>
#include <gp_Trsf.hxx>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <fstream>
#include <functional>
#include <set>
#include <sstream>
#ifdef __linux__
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
#ifdef VRCAD_STEP
#include <STEPControl_Reader.hxx>
#endif
#ifdef VRCAD_IGES
#include <IGESControl_Controller.hxx>
#include <IGESControl_Reader.hxx>
#include <IGESControl_Writer.hxx>
#include <IGESData_IGESModel.hxx>
#include <Interface_Check.hxx>
#endif
namespace vrcad {
namespace {
[[noreturn]] void fail(const std::string& t) { throw KernelError{t}; }
constexpr double kPi = 3.14159265358979323846;
TopoDS_Shape compound(const std::vector<TopoDS_Shape>& v) { if (v.size() == 1) return v[0]; TopoDS_Compound c; BRep_Builder b; b.MakeCompound(c); for (auto& s : v) b.Add(c, s); return c; }
// Keeps the solids. If there are only surfaces, it tries to connect them.
TopoDS_Shape solidsOf(const TopoDS_Shape& s) {
    if (s.IsNull()) fail("The file has no solid");
    std::vector<TopoDS_Shape> v; for (TopExp_Explorer e(s, TopAbs_SOLID); e.More(); e.Next()) v.push_back(e.Current());
    if (v.empty()) {
        BRepBuilderAPI_Sewing w(1e-3); w.Add(s); w.Perform();
        for (TopExp_Explorer e(w.SewedShape(), TopAbs_SHELL); e.More(); e.Next()) if (e.Current().Closed() || BRep_Tool::IsClosed(e.Current())) { TopoDS_Shape k = BRepBuilderAPI_MakeSolid(TopoDS::Shell(e.Current())).Shape(); if (volume(k) < 0) k.Reverse(); v.push_back(k); }
    }
    if (v.empty()) fail("The file has no solid");
    for (auto& k : v) { ShapeFix_Shape f(k); f.Perform(); if (!f.Shape().IsNull() && std::fabs(volume(f.Shape())) > 1e-9) k = f.Shape(); }
    TopoDS_Shape r = compound(v); if (std::fabs(volume(r)) < 1e-9) fail("The file has no solid");
    return r;
}
template <class R> TopoDS_Shape transfer(R& r, const std::string& path) { if (r.ReadFile(path.c_str()) != IFSelect_RetDone) fail("The file is damaged"); r.TransferRoots(); return r.NbShapes() ? r.OneShape() : TopoDS_Shape(); }
}
// OpenCASCADE reads a file that is not complete again and again at its end. Thus the end of the text must cause an error.
static TopoDS_Shape readBrep(const std::string& d) {
    TopoDS_Shape s; std::istringstream f(d + "\n\n"); f.exceptions(std::ios::eofbit | std::ios::failbit | std::ios::badbit);
    try { BRepTools::Read(s, f, BRep_Builder()); } catch (const std::exception&) { fail("The file is damaged"); } catch (const Standard_Failure&) { fail("The file is damaged"); }
    return s;
}
#ifdef VRCAD_IGES
// Each line of an IGES file has a letter for its section, and a number. The last line contains the number of lines of each section.
static void checkIges(const std::string& d) {
    int n[4] = {}; std::string last, line; std::istringstream f(d); const std::string k = "SGDP";
    while (std::getline(f, line)) { if (line.size() < 73) continue; if (size_t i = k.find(line[72]); i != std::string::npos) ++n[i]; else if (line[72] == 'T') last = line; }
    if (last.empty()) fail("The file is damaged");
    for (int i = 0; i < 4; ++i) if (std::toupper((unsigned char)last[8 * i]) != k[i] || std::atoi(last.substr(8 * i + 1, 7).c_str()) != n[i]) fail("The file is damaged");
}
#endif
std::string extensionOf(const std::string& p) { size_t i = p.find_last_of("./"); std::string e = i == std::string::npos || p[i] == '/' ? "" : p.substr(i + 1); for (auto& c : e) c = (char)std::tolower((unsigned char)c); return e == "stp" ? "step" : e == "igs" ? "iges" : e == "brp" ? "brep" : e; }
std::string readFile(const std::string& p) { std::ifstream f(p, std::ios::binary | std::ios::ate); if (!f || f.tellg() < 0) fail("The app cannot read the file"); if (f.tellg() > (200 << 20)) fail("The file is too large"); std::string s((size_t)f.tellg(), 0); f.seekg(0); f.read(s.data(), (std::streamsize)s.size()); if (!f) fail("The app cannot read the file"); return s; }
void writeFile(const std::string& p, const std::string& d) { std::ofstream f(p, std::ios::binary); f.write(d.data(), (std::streamsize)d.size()); f.flush(); if (!f) fail("The app cannot write the file"); }
std::string escaped(const std::string& s, bool json) {
    std::string o; for (char c : s) { if ((unsigned char)c < 32) o += ' '; else if (json) { if (c == '"' || c == '\\') o += '\\'; o += c; } else if (c == '&') o += "&amp;"; else if (c == '<') o += "&lt;"; else if (c == '>') o += "&gt;"; else if (c == '"') o += "&quot;"; else o += c; }
    return o;
}
bool canImport(const std::string& e) {
    static const std::set<std::string> k = {"stl", "obj", "ply", "3mf", "brep", "vrcad",
#ifdef VRCAD_STEP
        "step",
#endif
#ifdef VRCAD_IGES
        "iges",
#endif
    };
    return k.count(e) > 0;
}
TopoDS_Shape placed(const TopoDS_Shape& s, double k, double rx, double ry, double rz, const gp_Pnt& at) {
    if (!(k >= 1e-4 && k <= 1e4)) fail("The scale must be from 0.0001 to 10000");
    gp_Trsf t, r; t.SetScale(gp::Origin(), k);
    r.SetRotation(gp::OX(), rx); t.PreMultiply(r); r.SetRotation(gp::OY(), ry); t.PreMultiply(r); r.SetRotation(gp::OZ(), rz); t.PreMultiply(r);
    r.SetTranslation(gp_Vec(gp::Origin(), at)); t.PreMultiply(r);
    if (t.Form() == gp_Identity) return s;
    try { return BRepBuilderAPI_Transform(s, t, true).Shape(); } catch (const Standard_Failure&) { fail("The app cannot move this solid"); }
}
TopoDS_Shape readSolids(const std::string& path) {
    const std::string e = extensionOf(path);
    try {
        if (e == "stl" || e == "obj" || e == "ply" || e == "3mf") { std::vector<TopoDS_Shape> v; for (auto& m : readMesh(readFile(path), e)) v.push_back(meshSolid(m)); return compound(v); }
        if (e == "vrcad") return readPart(path);
        if (e == "brep") { return solidsOf(readBrep(readFile(path))); }
        readFile(path);   // Checks the size and the access.
#ifdef VRCAD_STEP
        if (e == "step") { STEPControl_Reader r; return solidsOf(transfer(r, path)); }
#endif
#ifdef VRCAD_IGES
        if (e == "iges") {
            checkIges(readFile(path)); IGESControl_Controller::Init(); IGESControl_Reader r; if (r.ReadFile(path.c_str()) != IFSelect_RetDone) fail("The file is damaged");
            // OpenCASCADE stops the app if an entity is not complete.
            Handle(IGESData_IGESModel) m = r.IGESModel(); if (m.IsNull()) fail("The file is damaged");
            for (int i = 1; i <= m->NbEntities(); ++i) if (m->IsErrorEntity(i) || (!m->Check(i, true).IsNull() && m->Check(i, true)->HasFailed())) fail("The file is damaged");
            r.TransferRoots(); return solidsOf(r.NbShapes() ? r.OneShape() : TopoDS_Shape());
        }
#endif
    } catch (const Standard_Failure&) { fail("The app cannot read this file"); } catch (const std::exception&) { fail("The app cannot read this file"); }
    fail("The app cannot import this type of file");
}
// Writes a complete export before it replaces the old file.
#ifdef __linux__
namespace {
void completeExport(const std::string& path, const std::string& format, const std::function<void(const std::string&)>& write) {
    std::string target = path;
    struct stat old {};
    if (::lstat(target.c_str(), &old) == 0) {
        if (S_ISLNK(old.st_mode)) {
            char* real = ::realpath(target.c_str(), nullptr);
            if (!real) { write(path); return; }   // A link without a target keeps the previous behavior.
            target = real; std::free(real);
        }
        if (::stat(target.c_str(), &old) != 0) fail("The app cannot write the file");
        if (!S_ISREG(old.st_mode)) {
            if (S_ISDIR(old.st_mode)) fail("The app cannot write the file");
            write(path); return;   // Devices keep the previous behavior.
        }
        if (::access(target.c_str(), W_OK) != 0) fail("The app cannot write the file");
    } else {
        if (errno != ENOENT) fail("The app cannot write the file");
        old.st_mode = 0;
    }
    const bool exists = S_ISREG(old.st_mode);
    const size_t slash = target.find_last_of('/');
    const std::string dir = slash == std::string::npos ? "" : target.substr(0, slash + 1);
    static std::atomic<unsigned long long> count{0};
    std::string tmp;
    for (int i = 0; i < 100; ++i) {
        std::string next = dir + ".occucad-export-" + std::to_string((long long)::getpid()) + "-" + std::to_string(count++) + "." + format;
        const int fd = ::open(next.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0666);
        if (fd >= 0) {
            tmp = next;
            if (::close(fd) != 0) { std::remove(tmp.c_str()); fail("The app cannot write the file"); }
            break;
        }
        if (errno != EEXIST) fail("The app cannot write the file");
    }
    if (tmp.empty()) fail("The app cannot write the file");
    try {
        write(tmp);
        if (exists) {
            struct stat now {};
            if (::stat(tmp.c_str(), &now) != 0) fail("The app cannot write the file");
            if ((now.st_mode & 0777) != (old.st_mode & 0777) && ::chmod(tmp.c_str(), old.st_mode & 0777) != 0) fail("The app cannot write the file");
        }
        if (std::rename(tmp.c_str(), target.c_str()) != 0) fail("The app cannot write the file");
    } catch (...) {
        std::remove(tmp.c_str());
        throw;
    }
}
}
#else
namespace {
void completeExport(const std::string& path, const std::string&, const std::function<void(const std::string&)>& write) { write(path); }
}
#endif
static void writeSolidsFile(const Named& v, const std::string& f, const std::string& path, const Colors& colors, const std::vector<NamedMesh>& meshes) {
    bool ok = true;
    try {
        if (f == "stl") { std::vector<TopoDS_Shape> all; for (auto& x : v) all.push_back(x.second); ok = writeStl(compound(all), path, 0.02, meshes); }
        else if (f == "step") ok = writeStep(v, path, colors);
        else if (f == "3mf") ok = write3mf(v, path, 0.02, colors, meshes);
        else if (f == "obj" || f == "ply" || f == "glb") writeMesh(v, f, path, colors, meshes);
        else if (f == "brep") { std::vector<TopoDS_Shape> all; for (auto& x : v) all.push_back(x.second); std::ostringstream o; BRepTools::Write(compound(all), o, false, false, TopTools_FormatVersion_CURRENT); writeFile(path, o.str()); }
#ifdef VRCAD_IGES
        else if (f == "iges") { IGESControl_Controller::Init(); IGESControl_Writer w("MM", 1); for (auto& x : v) {
                TopoDS_Shape s = x.second;   // A line inside a face, where a different part of the solid touches it, makes an IGES loop without edges. OpenCASCADE cannot read this loop.
                bool inside = false; for (TopExp_Explorer e(s, TopAbs_EDGE); e.More() && !inside; e.Next()) inside = e.Current().Orientation() == TopAbs_INTERNAL || e.Current().Orientation() == TopAbs_EXTERNAL;
                if (inside) { s = BRepBuilderAPI_Copy(s).Shape(); BRepTools::RemoveInternals(s, true); }
                w.AddShape(s);
            }
            w.ComputeModel(); ok = w.Write(path.c_str()); }
#endif
        else fail("The app cannot make this type of file");
    } catch (const Standard_Failure&) { fail("The app cannot make this file"); }
    if (!ok) fail("The app cannot write the file");
}

void writeSolids(const Named& v, const std::string& f, const std::string& path, const Colors& colors, const std::vector<NamedMesh>& meshes) {
    bool known = f == "stl" || f == "step" || f == "3mf" || f == "obj" || f == "ply" || f == "glb" || f == "brep";
#ifdef VRCAD_IGES
    known = known || f == "iges";
#endif
    if (!known) fail("The app cannot make this type of file");
    completeExport(path, f, [&](const std::string& tmp) { writeSolidsFile(v, f, tmp, colors, meshes); });
}

static std::atomic<int> importCount{0};
Imported::Imported(std::string p, std::string b) : id(++importCount), path_(std::move(p)), text_(std::move(b)) {}
void Imported::load() {
    std::call_once(once_, [&] {
        try {
            if (path_.empty()) { shape_ = readBrep(text_); if (shape_.IsNull() || std::fabs(volume(shape_)) < 1e-9) { shape_.Nullify(); error_ = "The import has no solid"; } }
            else { shape_ = readSolids(path_); std::ostringstream o; BRepTools::Write(shape_, o, false, false, TopTools_FormatVersion_CURRENT); text_ = o.str(); }
        } catch (const KernelError& e) { error_ = e.text; } catch (const Standard_Failure&) { error_ = "The app cannot read this file"; } catch (const std::exception&) { error_ = "The app cannot read this file"; }
    });
}
const TopoDS_Shape& Imported::shape() { load(); if (!error_.empty()) fail(error_); return shape_; }
std::string Imported::brep() { load(); return error_.empty() ? text_ : ""; }

static void writeDxfFile(const Sketch& s, const std::string& path) {
    std::string o = "0\nSECTION\n2\nHEADER\n9\n$ACADVER\n1\nAC1009\n9\n$INSUNITS\n70\n4\n0\nENDSEC\n0\nSECTION\n2\nENTITIES\n"; char b[200]; int n = 0;
    auto add = [&](const char* t, std::initializer_list<std::pair<int, double>> v) { o += std::string("0\n") + t + "\n8\n0\n"; for (auto& [c, x] : v) { std::snprintf(b, sizeof b, "%d\n%.9f\n", c, x); o += b; } ++n; };
    for (auto& g : s.geos) {
        for (auto& k : g.outline) {   // The letters of a text
            o += "0\nPOLYLINE\n8\n0\n66\n1\n70\n1\n";
            for (size_t i = 0; i < k.size(); ++i) for (int e = k[i].curve ? 1 : 5; e <= 5; ++e) { const double t = e / 5.0, u = 1 - t; const V2 a = k[i ? i - 1 : 0].p, m = k[i].c, b = k[i].p; const V2 q = g.onText(k[i].curve ? V2{u * u * a.x + 2 * u * t * m.x + t * t * b.x, u * u * a.y + 2 * u * t * m.y + t * t * b.y} : b); add("VERTEX", {{10, q.x}, {20, q.y}}); }
            o += "0\nSEQEND\n";
        }
        if (g.construction) continue;
        const double* v = g.v;
        switch (g.type) {
            case Geo::Point: add("POINT", {{10, v[0]}, {20, v[1]}}); break;
            case Geo::Line: add("LINE", {{10, v[0]}, {20, v[1]}, {11, v[2]}, {21, v[3]}}); break;
            case Geo::Circle: add("CIRCLE", {{10, v[0]}, {20, v[1]}, {40, v[2]}}); break;
            case Geo::Arc: add("ARC", {{10, v[0]}, {20, v[1]}, {40, v[2]}, {50, v[3] * 180 / kPi}, {51, std::fmod(v[4] * 180 / kPi, 360)}}); break;
            case Geo::Ellipse: case Geo::Spline: o += "0\nPOLYLINE\n8\n0\n66\n1\n70\n0\n"; for (V2 p : g.polyline()) add("VERTEX", {{10, p.x}, {20, p.y}}); o += "0\nSEQEND\n"; break;
        }
    }
    if (!n) fail("The sketch has no lines to export");
    writeFile(path, o + "0\nENDSEC\n0\nEOF\n");
}
void writeDxf(const Sketch& s, const std::string& path) {
    completeExport(path, "dxf", [&](const std::string& tmp) { writeDxfFile(s, tmp); });
}
namespace {
// A position in a DXF drawing. It moves, turns, scales and mirrors: p = x * X + y * Y + O.
struct Place2 {
    V2 X{1, 0}, Y{0, 1}, O{0, 0};
    V2 dir(V2 p) const { return {X.x * p.x + Y.x * p.y, X.y * p.x + Y.y * p.y}; }
    V2 at(V2 p) const { V2 d = dir(p); return {d.x + O.x, d.y + O.y}; }
    Place2 operator*(const Place2& b) const { return {dir(b.X), dir(b.Y), at(b.O)}; }
};
struct DxfPair { int code; std::string v; };
struct DxfEntity {
    std::string type; std::vector<DxfPair> e; std::vector<DxfPair> chain;   // chain: the points of a POLYLINE
    double n(int c, double def = 0) const { for (auto& q : e) if (q.code == c) return std::strtod(q.v.c_str(), nullptr); return def; }
    std::string s(int c) const { for (auto& q : e) if (q.code == c) return q.v; return ""; }
};
struct DxfBlock { V2 base; bool other = false; std::vector<DxfEntity> v; };   // other: the block is in a different file
// Puts the curves of a drawing in a sketch.
struct DxfReader {
    Sketch& s; Drawing out; std::map<std::string, DxfBlock> blocks; int work = 0;
    void keep(int id) { if (id) out.ids.push_back(id); if (out.ids.size() > 500) fail("The drawing has more than 500 lines"); }
    void line(V2 a, V2 b) { if (std::hypot(a.x - b.x, a.y - b.y) > 1e-6) keep(s.addLine(a, b)); }
    // Sends a curve that a function gives. end(t) gives the derivative at the ends.
    void curve(const std::vector<double>& knots, bool exact, const std::function<V2(double)>& at, const std::function<V2(double)>& slope) {
        std::vector<double> t = knots; Geometry g; g.type = Geo::Spline;
        for (;;) {
            g.pts.clear(); g.pace.clear(); for (double u : t) g.pts.push_back(at(u));
            for (size_t i = 1; i < t.size(); ++i) { const double c = std::hypot(g.pts[i].x - g.pts[i - 1].x, g.pts[i].y - g.pts[i - 1].y); if (c < 2e-3) { if (t.size() == 2) return; g.pace.clear(); break; } g.pace.push_back((t[i] - t[i - 1]) / c); }
            if (g.pace.size() + 1 == t.size()) { g.tan[0] = slope(t.front()); g.tan[1] = slope(t.back()); }
            else {   // Points that are too near: use fewer of them.
                std::vector<double> q{t[0]}; for (size_t i = 1; i < t.size(); ++i) { V2 a = at(q.back()), b = at(t[i]); if (std::hypot(a.x - b.x, a.y - b.y) >= 2e-3) q.push_back(t[i]); }
                if (q.size() < 2) return; q.back() = t.back(); if (q.size() == t.size()) return; t = q; exact = false; continue;
            }
            if (exact || t.size() > 100) break;
            SplineCurve c(g); double off = 0; std::vector<double> q{t[0]};
            for (size_t i = 1; i < t.size(); ++i) { const double u = (t[i - 1] + t[i]) / 2; V2 a = at(u), b = c.at(u - t[0]); off = std::max(off, std::hypot(a.x - b.x, a.y - b.y)); q.push_back(u); q.push_back(t[i]); }
            if (off < 1e-3) break;   // One micrometre
            t = q;
        }
        const int id = s.addSpline(g.pts); keep(id); if (Geometry* k = s.geo(id); k && k->pts.size() == g.pts.size()) { k->tan[0] = g.tan[0]; k->tan[1] = g.tan[1]; k->pace = g.pace; }
    }
    // The curve c + u cos(t) + w sin(t), from t0 to t1. This is a part of a circle or of an ellipse.
    void round(V2 c, V2 u, V2 w, double t0, double t1) {
        const double a = std::hypot(u.x, u.y), b = std::hypot(w.x, w.y), dot = u.x * w.x + u.y * w.y, turn = u.x * w.y - u.y * w.x; const bool full = t1 - t0 > 2 * kPi - 1e-9;
        if (std::fabs(a - b) < 1e-6 * a && std::fabs(dot) < 1e-6 * a * a) {
            const double at = std::atan2(u.y, u.x);
            if (full) keep(s.addCircle(c, a)); else if (turn > 0) keep(s.addArc(c, a, at + t0, at + t1)); else keep(s.addArc(c, a, at - t1, at - t0));
            return;
        }
        if (std::fabs(turn) < 1e-9 * a * b || !(a > 0 && b > 0)) { ++out.skipped; return; }
        auto at = [=](double t) { return V2{c.x + u.x * std::cos(t) + w.x * std::sin(t), c.y + u.y * std::cos(t) + w.y * std::sin(t)}; };
        auto slope = [=](double t) { return V2{w.x * std::cos(t) - u.x * std::sin(t), w.y * std::cos(t) - u.y * std::sin(t)}; };
        if (full) { const double t = std::atan2(2 * dot, a * a - b * b) / 2; V2 k = at(t), d = slope(t); keep(s.addEllipse(c, k, std::hypot(d.x, d.y))); return; }
        std::vector<double> t; const int m = std::max(2, (int)std::ceil((t1 - t0) / (kPi / 8))); for (int i = 0; i <= m; ++i) t.push_back(t0 + (t1 - t0) * i / m);
        curve(t, false, at, slope);
    }
    static double span(double a0, double a1) { double d = std::fmod(a1 - a0, 2 * kPi); if (d < 0) d += 2 * kPi; return d < 1e-9 ? 2 * kPi : d; }
    // A list of points with a "bulge" for arcs. The bulge is tan(angle / 4).
    void chain(const std::vector<DxfPair>& v, bool closed, const Place2& m) {
        std::vector<std::array<double, 3>> p; for (auto& q : v) { double x = std::strtod(q.v.c_str(), nullptr); if (q.code == 10) p.push_back({x, 0, 0}); else if (p.empty()) continue; else if (q.code == 20) p.back()[1] = x; else if (q.code == 42) p.back()[2] = x; }
        const double a = std::hypot(m.X.x, m.X.y), b = std::hypot(m.Y.x, m.Y.y); const bool same = std::fabs(a - b) < 1e-6 * a && std::fabs(m.X.x * m.Y.x + m.X.y * m.Y.y) < 1e-6 * a * a;
        for (size_t i = 0; i + (closed ? 0 : 1) < p.size(); ++i) {
            auto &q = p[i], &r = p[(i + 1) % p.size()]; const V2 u{q[0], q[1]}, w{r[0], r[1]}, U = m.at(u), W = m.at(w); const double k = q[2], dx = w.x - u.x, dy = w.y - u.y; if (std::hypot(U.x - W.x, U.y - W.y) < 1e-6) continue;
            if (std::fabs(k) < 1e-6) { line(U, W); continue; }
            if (same) { if (int id = s.addArc3(U, m.at({(u.x + w.x) / 2 + dy * k / 2, (u.y + w.y) / 2 - dx * k / 2}), W)) keep(id); else line(U, W); continue; }
            const double h = (1 - k * k) / (4 * k); const V2 c{(u.x + w.x) / 2 - dy * h, (u.y + w.y) / 2 + dx * h}, d{u.x - c.x, u.y - c.y}; const V2 e = k > 0 ? V2{-d.y, d.x} : V2{d.y, -d.x};
            round(m.at(c), m.dir(d), m.dir(e), 0, 4 * std::atan(std::fabs(k)));
        }
    }
    void spline(const DxfEntity& f, const Place2& m) {
        std::vector<double> kn, w; std::vector<V2> c, fit; const int deg = (int)f.n(71, 3);
        for (auto& q : f.e) { double x = std::strtod(q.v.c_str(), nullptr); if (q.code == 40) kn.push_back(x); else if (q.code == 41) w.push_back(x); else if (q.code == 10) c.push_back({x, 0}); else if (q.code == 20 && !c.empty()) c.back().y = x; else if (q.code == 11) fit.push_back({x, 0}); else if (q.code == 21 && !fit.empty()) fit.back().y = x; }
        for (auto* v : {&c, &fit}) for (V2& p : *v) p = m.at(p);
        const int n = (int)c.size();
        if (deg < 1 || deg > 9 || n <= deg || (int)kn.size() != n + deg + 1 || !std::is_sorted(kn.begin(), kn.end()) || !(kn[n] > kn[deg])) { if (fit.size() >= 2 && fit.size() <= 200) keep(s.addSpline(fit)); else ++out.skipped; return; }
        if ((int)w.size() != n) w.assign(n, 1);
        for (double x : w) if (!(x > 0)) { ++out.skipped; return; }
        // The point and the derivative at t, in the knot part k (de Boor)
        auto eval = [&](double t, int k, bool slope) {
            std::vector<std::array<double, 3>> d; for (int j = 0; j <= deg; ++j) { int q = j + k - deg; d.push_back({c[q].x * w[q], c[q].y * w[q], w[q]}); }
            std::array<double, 3> D{0, 0, 0};
            for (int r = 1; r <= deg; ++r) {
                if (r == deg) { const double h = kn[k + 1] - kn[k]; for (int q = 0; q < 3; ++q) D[q] = deg * (d[deg][q] - d[deg - 1][q]) / h; }
                for (int j = deg; j >= r; --j) { double lo = kn[j + k - deg], hi = kn[j + 1 + k - r], u = hi > lo ? (t - lo) / (hi - lo) : 0; for (int q = 0; q < 3; ++q) d[j][q] = (1 - u) * d[j - 1][q] + u * d[j][q]; }
            }
            const double W = d[deg][2]; const V2 p{d[deg][0] / W, d[deg][1] / W}; return slope ? V2{(D[0] - p.x * D[2]) / W, (D[1] - p.y * D[2]) / W} : p;
        };
        const double eps = 1e-9 * (kn[n] - kn[deg]); const bool even = std::all_of(w.begin(), w.end(), [&](double x) { return std::fabs(x - w[0]) < 1e-12 * w[0]; });
        std::vector<double> t{kn[deg]}; bool exact = deg == 3 && even;
        auto send = [&] {
            const double a = t.front(), b = t.back();
            auto at = [&, a, b](double u, bool sl) { int k = deg; while (k + 1 < n && (kn[k + 1] <= u || kn[k + 1] <= a + eps) && kn[k + 1] < b - eps) ++k; while (kn[k + 1] - kn[k] <= eps && k > deg) --k; return eval(u, k, sl); };
            if (deg == 1) line(at(a, false), at(b, false));
            else curve(t, exact, [&](double u) { return at(u, false); }, [&](double u) { return at(u, true); });
            t = {b}; exact = deg == 3 && even;
        };
        for (int k = deg + 1; k <= n;) {   // A knot that occurs "deg" times can be a corner. The curve becomes two curves there.
            int many = 1; while (k + many <= n && kn[k + many] - kn[k] <= eps) ++many;
            if (kn[k] > t.back() + eps) { t.push_back(kn[k]); if (many > 1 && k + many <= n) exact = false; if (many >= deg || k + many > n || t.size() > 100) send(); }
            k += many;
        }
        if (t.size() > 1) send();
    }
    void add(const DxfEntity& f, Place2 m, int depth) {
        static const std::set<std::string> quiet{"TEXT", "MTEXT", "ATTRIB", "ATTDEF", "DIMENSION", "ARC_DIMENSION", "LARGE_RADIAL_DIMENSION", "LEADER", "MULTILEADER", "TOLERANCE", "ACAD_TABLE", "HATCH", "VIEWPORT", "XLINE", "RAY", "SEQEND", "IMAGE", "WIPEOUT", "OLE2FRAME"};
        if (++work > 100000) fail("The drawing has too many blocks");
        if (quiet.count(f.type)) return;
        const std::string& t = f.type; const double up = f.n(230, 1);
        if (t == "LINE") { line(m.at({f.n(10), f.n(20)}), m.at({f.n(11), f.n(21)})); return; }
        if (t == "POINT") { keep(s.addPoint(m.at({f.n(10), f.n(20)}))); return; }
        if (t == "SPLINE") { spline(f, m); return; }
        if (std::fabs(up) < 1 - 1e-6) { ++out.skipped; return; }   // The curve is not parallel to the drawing.
        if (t == "ELLIPSE") {
            const V2 a{f.n(11), f.n(21)}; const double k = f.n(40, 1) * (up < 0 ? -1 : 1), t0 = f.n(41, 0);
            round(m.at({f.n(10), f.n(20)}), m.dir(a), m.dir({-a.y * k, a.x * k}), t0, t0 + span(t0, f.n(42, 2 * kPi))); return;
        }
        if (up < 0) m = m * Place2{{-1, 0}, {0, 1}, {0, 0}};   // The drawing shows the back of these curves.
        if (t == "CIRCLE" || t == "ARC") {
            const double r = f.n(40), a = f.n(50) * kPi / 180;
            if (r > 0) round(m.at({f.n(10), f.n(20)}), m.dir({r, 0}), m.dir({0, r}), t == "ARC" ? a : 0, t == "ARC" ? a + span(a, f.n(51) * kPi / 180) : 2 * kPi);
        }
        else if (t == "LWPOLYLINE") chain(f.e, (int)f.n(70) & 1, m);
        else if (t == "POLYLINE") { if ((int)f.n(70) & (16 | 64)) ++out.skipped; else chain(f.chain, (int)f.n(70) & 1, m); }
        else if (t == "INSERT") {
            auto b = blocks.find(upper(f.s(2))); if (b == blocks.end() || b->second.other || depth > 15) { ++out.skipped; return; }
            const double a = f.n(50) * kPi / 180, c = std::cos(a), d = std::sin(a), x = f.n(41, 1), y = f.n(42, 1); const int cols = std::max(1, (int)f.n(70, 1)), rows = std::max(1, (int)f.n(71, 1));
            for (int i = 0; i < cols; ++i) for (int k = 0; k < rows; ++k) {
                if (++work > 100000) fail("The drawing has too many blocks");
                const Place2 q = m * Place2{{c, d}, {-d, c}, {f.n(10), f.n(20)}} * Place2{{x, 0}, {0, y}, {i * f.n(44), k * f.n(45)}} * Place2{{1, 0}, {0, 1}, {-b->second.base.x, -b->second.base.y}};
                for (auto& g : b->second.v) add(g, q, depth + 1);
            }
        }
        else ++out.skipped;
    }
    static std::string upper(std::string t) { for (char& c : t) c = (char)std::toupper((unsigned char)c); return t; }
};
}
Drawing readDxf(const std::string& path, Sketch& s) {
    std::istringstream f(readFile(path)); std::string a, b, section, var; double unit = 1; bool any = false; DxfReader d{s, {}, {}}; std::vector<DxfEntity> drawing; DxfEntity x; DxfBlock* block = nullptr; bool inPoly = false;
    auto trim = [](std::string& t) { while (!t.empty() && std::isspace((unsigned char)t.back())) t.pop_back(); size_t i = t.find_first_not_of(" \t"); t = i == std::string::npos ? "" : t.substr(i); };
    auto finish = [&] {
        if (x.type.empty()) return;
        if (section == "BLOCKS" && x.type == "BLOCK") { block = &d.blocks[DxfReader::upper(x.s(2))]; *block = {{x.n(10), x.n(20)}, ((int)x.n(70) & (4 | 8)) != 0, {}}; inPoly = false; return; }
        if (section == "BLOCKS" && x.type == "ENDBLK") { block = nullptr; return; }
        auto* v = section == "ENTITIES" ? &drawing : block ? &block->v : nullptr; if (!v) return;
        if (x.type == "VERTEX") { if (inPoly && !((int)x.n(70) & 16)) for (auto& q : x.e) if (q.code == 10 || q.code == 20 || q.code == 42) v->back().chain.push_back(q); return; }   // 16: a point that is not on the curve
        inPoly = x.type == "POLYLINE"; if (x.type != "SEQEND") v->push_back(std::move(x));
    };
    while (std::getline(f, a) && std::getline(f, b)) {
        trim(a); trim(b); const int code = std::atoi(a.c_str());
        if (code == 0) { finish(); x = {b, {}, {}}; if (b == "ENDSEC") { section.clear(); x.type.clear(); block = nullptr; inPoly = false; } any = true; continue; }
        if (x.type == "SECTION" && code == 2) { section = b; x.type.clear(); continue; }
        if (section == "HEADER") {
            if (code == 9) var = b;
            else if (var == "$INSUNITS" && code == 70) { static const std::map<int, double> size{{1, 25.4}, {2, 304.8}, {5, 10}, {6, 1000}, {8, 25.4e-6}, {9, 0.0254}, {10, 914.4}, {13, 0.001}, {14, 100}}; auto u = size.find(std::atoi(b.c_str())); unit = u == size.end() ? 1 : u->second; }
        }
        if (code < 1000 && x.e.size() < 100000) x.e.push_back({code, b});
    }
    if (!any) fail("The file is damaged");
    // Code 67: the curve is on the paper of a print layout, for example the frame. Use the paper only if the model has no curves.
    for (int paper : {0, 1}) if (d.out.ids.empty()) for (auto& e : drawing) if (((int)e.n(67) == 1) == (paper == 1)) d.add(e, {{unit, 0}, {0, unit}, {0, 0}}, 0);
    const std::vector<int>& ids = d.out.ids;
    if (ids.empty()) fail("The drawing has no lines that the app can use");
    for (int id : ids) { auto* g = s.geo(id); for (double v : g->v) if (!std::isfinite(v) || std::fabs(v) > 1e6) fail("The file is damaged"); for (V2 p : g->pts) if (!(std::fabs(p.x) < 1e6 && std::fabs(p.y) < 1e6)) fail("The file is damaged"); }
    // Connect the ends that touch.
    std::vector<Ref> ends; for (int id : ids) { auto t = s.geo(id)->type; if (t == Geo::Line || t == Geo::Arc || t == Geo::Spline) { ends.push_back({id, Start}); ends.push_back({id, End}); } }
    std::vector<bool> used(ends.size());
    for (size_t i = 0; i < ends.size(); ++i) if (!used[i]) for (size_t k = i + 1; k < ends.size(); ++k) if (!used[k] && ends[k].geo != ends[i].geo) { V2 p = s.geo(ends[i].geo)->at(ends[i].pos), q = s.geo(ends[k].geo)->at(ends[k].pos); if (std::hypot(p.x - q.x, p.y - q.y) < 1e-3) { s.addConstraint(Con::Coincident, ends[i], ends[k]); used[k] = true; } }
    return d.out;
}
}
