// SPDX-License-Identifier: LGPL-2.1-or-later
// STEP, IGES and BREP files with OpenCASCADE. DXF files for sketches: our own code.
#include "formats.h"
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
#include <array>
#include <atomic>
#include <cmath>
#include <fstream>
#include <set>
#include <sstream>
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
bool canImport(const std::string& e) {
    static const std::set<std::string> k = {"stl", "obj", "ply", "3mf", "brep",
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
void writeSolids(const Named& v, const std::string& f, const std::string& path) {
    bool ok = true;
    try {
        if (f == "stl") { std::vector<TopoDS_Shape> all; for (auto& x : v) all.push_back(x.second); ok = writeStl(compound(all), path, 0.02); }
        else if (f == "step") ok = writeStep(v, path);
        else if (f == "3mf") ok = write3mf(v, path, 0.02);
        else if (f == "obj" || f == "ply" || f == "glb") writeMesh(v, f, path);
        else if (f == "brep") { std::vector<TopoDS_Shape> all; for (auto& x : v) all.push_back(x.second); std::ostringstream o; BRepTools::Write(compound(all), o, false, false, TopTools_FormatVersion_CURRENT); writeFile(path, o.str()); }
#ifdef VRCAD_IGES
        else if (f == "iges") { IGESControl_Controller::Init(); IGESControl_Writer w("MM", 1); for (auto& x : v) w.AddShape(x.second); w.ComputeModel(); ok = w.Write(path.c_str()); }
#endif
        else fail("The app cannot make this type of file");
    } catch (const Standard_Failure&) { fail("The app cannot make this file"); }
    if (!ok) fail("The app cannot write the file");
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

void writeDxf(const Sketch& s, const std::string& path) {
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
std::vector<int> readDxf(const std::string& path, Sketch& s) {
    std::istringstream f(readFile(path)); std::string a, b; double unit = 1; std::vector<int> ids; std::string section, type, var; struct Pair { int code; std::string v; }; std::vector<Pair> e; std::vector<Pair> poly; bool inPoly = false;
    auto trim = [](std::string& t) { while (!t.empty() && std::isspace((unsigned char)t.back())) t.pop_back(); size_t i = t.find_first_not_of(" \t"); t = i == std::string::npos ? "" : t.substr(i); };
    auto keep = [&](int id) { if (id) ids.push_back(id); if (ids.size() > 500) fail("The drawing has more than 500 lines"); };
    // A list of points with a "bulge" for arcs. The bulge is tan(angle / 4).
    auto chain = [&](const std::vector<Pair>& v, bool closed) {
        std::vector<std::array<double, 3>> p; for (auto& q : v) { double x = std::strtod(q.v.c_str(), nullptr); if (q.code == 10) p.push_back({x * unit, 0, 0}); else if (p.empty()) continue; else if (q.code == 20) p.back()[1] = x * unit; else if (q.code == 42) p.back()[2] = x; }
        for (size_t i = 0; i + (closed ? 0 : 1) < p.size(); ++i) {
            auto &q = p[i], &r = p[(i + 1) % p.size()]; V2 u{q[0], q[1]}, w{r[0], r[1]}; double k = q[2], dx = w.x - u.x, dy = w.y - u.y; if (std::hypot(dx, dy) < 1e-6) continue;
            if (std::fabs(k) < 1e-6) keep(s.addLine(u, w)); else keep(s.addArc3(u, {(u.x + w.x) / 2 + dy * k / 2, (u.y + w.y) / 2 - dx * k / 2}, w));
        }
    };
    auto finish = [&] {
        auto n = [&](int c, double def = 0) { for (auto& q : e) if (q.code == c) return std::strtod(q.v.c_str(), nullptr); return def; };
        if (type == "VERTEX") { if (inPoly) { bool bulge = false; for (auto& q : e) if (q.code == 10 || q.code == 20 || q.code == 42) { poly.push_back(q); bulge |= q.code == 42; } (void)bulge; } return; }
        if (type == "SEQEND") { if (inPoly) chain(poly, !poly.empty() && poly[0].code == 70 && (std::atoi(poly[0].v.c_str()) & 1)); inPoly = false; poly.clear(); return; }
        if (type == "POLYLINE") { inPoly = true; poly = {{70, std::to_string((int)n(70))}}; return; }
        if (n(230, 1) < 0) fail("The app cannot read a drawing that is mirrored in 3D");
        if (type == "LINE") { V2 p{n(10) * unit, n(20) * unit}, q{n(11) * unit, n(21) * unit}; if (std::hypot(p.x - q.x, p.y - q.y) > 1e-6) keep(s.addLine(p, q)); }
        else if (type == "CIRCLE") keep(s.addCircle({n(10) * unit, n(20) * unit}, n(40) * unit));
        else if (type == "ARC") keep(s.addArc({n(10) * unit, n(20) * unit}, n(40) * unit, n(50) * kPi / 180, n(51) * kPi / 180));
        else if (type == "POINT") keep(s.addPoint({n(10) * unit, n(20) * unit}));
        else if (type == "LWPOLYLINE") chain(e, (int)n(70) & 1);
        else if (type == "SPLINE") {   // Points on the curve (de Boor)
            std::vector<double> kn, w; std::vector<V2> c, fit; int deg = (int)n(71, 3);
            for (auto& q : e) { double x = std::strtod(q.v.c_str(), nullptr); if (q.code == 40) kn.push_back(x); else if (q.code == 41) w.push_back(x); else if (q.code == 10) c.push_back({x * unit, 0}); else if (q.code == 20 && !c.empty()) c.back().y = x * unit; else if (q.code == 11) fit.push_back({x * unit, 0}); else if (q.code == 21 && !fit.empty()) fit.back().y = x * unit; }
            if (fit.size() < 2 && deg >= 1 && deg < 10 && (int)c.size() > deg && kn.size() == c.size() + deg + 1) {
                fit.clear(); if (w.size() != c.size()) w.assign(c.size(), 1); const double t0 = kn[deg], t1 = kn[c.size()]; int m = std::min<int>(30, 2 * (int)c.size() + 1);
                for (int i = 0; i < m; ++i) {
                    double t = t0 + (t1 - t0) * i / (m - 1); int k = deg; while (k + 1 < (int)c.size() && t >= kn[k + 1]) ++k;
                    std::vector<std::array<double, 3>> d; for (int j = 0; j <= deg; ++j) { int q = j + k - deg; d.push_back({c[q].x * w[q], c[q].y * w[q], w[q]}); }
                    for (int r = 1; r <= deg; ++r) for (int j = deg; j >= r; --j) { double lo = kn[j + k - deg], hi = kn[j + 1 + k - r], u = hi > lo ? (t - lo) / (hi - lo) : 0; for (int q = 0; q < 3; ++q) d[j][q] = (1 - u) * d[j - 1][q] + u * d[j][q]; }
                    fit.push_back({d[deg][0] / d[deg][2], d[deg][1] / d[deg][2]});
                }
            }
            if (fit.size() >= 2 && fit.size() <= 200) keep(s.addSpline(fit));
        }
    };
    bool any = false;
    while (std::getline(f, a) && std::getline(f, b)) {
        trim(a); trim(b); int code = std::atoi(a.c_str());
        if (code == 0) { if (section == "ENTITIES" && !type.empty()) finish(); type = b; e.clear(); if (b == "ENDSEC") { section.clear(); type.clear(); } any = true; continue; }
        if (type == "SECTION" && code == 2) { section = b; type.clear(); continue; }
        if (section == "HEADER") { if (code == 9) var = b; else if (var == "$INSUNITS" && code == 70) { int u = std::atoi(b.c_str()); unit = u == 1 ? 25.4 : u == 2 ? 304.8 : u == 5 ? 10 : u == 6 ? 1000 : 1; } }
        if (code < 1000 && e.size() < 100000) e.push_back({code, b});
    }
    if (!any) fail("The file is damaged");
    if (ids.empty()) fail("The drawing has no lines that the app can use");
    for (int id : ids) { auto* g = s.geo(id); for (double v : g->v) if (!std::isfinite(v) || std::fabs(v) > 1e6) fail("The file is damaged"); }
    // Connect the ends that touch.
    std::vector<Ref> ends; for (int id : ids) { auto t = s.geo(id)->type; if (t == Geo::Line || t == Geo::Arc || t == Geo::Spline) { ends.push_back({id, Start}); ends.push_back({id, End}); } }
    std::vector<bool> used(ends.size());
    for (size_t i = 0; i < ends.size(); ++i) if (!used[i]) for (size_t k = i + 1; k < ends.size(); ++k) if (!used[k] && ends[k].geo != ends[i].geo) { V2 p = s.geo(ends[i].geo)->at(ends[i].pos), q = s.geo(ends[k].geo)->at(ends[k].pos); if (std::hypot(p.x - q.x, p.y - q.y) < 1e-3) { s.addConstraint(Con::Coincident, ends[i], ends[k]); used[k] = true; } }
    return ids;
}
}
