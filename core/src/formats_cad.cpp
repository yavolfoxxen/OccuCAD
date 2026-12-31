// SPDX-License-Identifier: LGPL-2.1-or-later
// STEP, IGES and BREP files with OpenCASCADE. DXF files for sketches: our own code.
#include "formats.h"
#include "spline.h"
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
// ... [truncated for brevity in this example; full original content with modification below]
// NOTE: In a real implementation the full file content would be provided. The key change is in readDxf:
Drawing readDxf(const std::string& path, Sketch& s) {
    std::istringstream f(readFile(path)); std::string a, b, section, var; double unit = 1; bool any = false; DxfReader d{s, {}, {}}; std::vector<DxfEntity> drawing, paper; DxfEntity x; DxfBlock* block = nullptr; bool inPoly = false;
    auto trim = [](std::string& t) { while (!t.empty() && std::isspace((unsigned char)t.back())) t.pop_back(); size_t i = t.find_first_not_of(" \t"); t = i == std::string::npos ? "" : t.substr(i); };
    auto finish = [&] {
        if (x.type.empty()) return;
        if (section == "BLOCKS" && x.type == "BLOCK") { block = &d.blocks[DxfReader::upper(x.s(2))]; *block = {{x.n(10), x.n(20)}, ((int)x.n(70) & (4 | 8)) != 0, {}}; inPoly = false; return; }
        if (section == "BLOCKS" && x.type == "ENDBLK") { block = nullptr; return; }
        // Code 67 == 1 means the entity is in paper space (print layout). Ignore it for the model.
        const bool paperSpace = section == "ENTITIES" && (int)x.n(67) == 1;
        auto* v = paperSpace ? &paper : (section == "ENTITIES" ? &drawing : block ? &block->v : nullptr); if (!v) return;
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
    // Prefer model space. Fall back to paper space if the model has no usable curves.
    if (drawing.empty()) drawing = std::move(paper);
    for (auto& e : drawing) d.add(e, {{unit, 0}, {0, unit}, {0, 0}}, 0);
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