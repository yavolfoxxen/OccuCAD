// SPDX-License-Identifier: LGPL-2.1-or-later
// The common part of the core tests: the checks, and short functions for a Session.
// The functions are static. Thus the linker cannot mix them with a function of the core that has the same name.
// To add a test, write a function in the file of its subject. Then add one line to the list at the end of that file.
#pragma once
#include "session.h"
#include "plate.h"
#include "sparse_pivot.h"
#include "spline.h"
#include "sparse_step.h"
#include "qp_eq.h"
#include <chrono>
#include <iterator>
#include <gp_Vec.hxx>
#include <gp_Circ.hxx>
#include <gp_Pln.hxx>
#include <GeomAPI_Interpolate.hxx>
#include <Geom_BSplineCurve.hxx>
#include <TColgp_HArray1OfPnt.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <TopoDS.hxx>
#include <BRepTools.hxx>
#include <atomic>
#include <BRep_Builder.hxx>
#include <BRep_CurveRepresentation.hxx>
#include <BRep_TEdge.hxx>
#include <BRep_TFace.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepPrimAPI_MakeCone.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <ShapeUpgrade_UnifySameDomain.hxx>
#include <TopoDS_Compound.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepPrimAPI_MakeTorus.hxx>
#include <BRepPrimAPI_MakeSphere.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <TopExp_Explorer.hxx>
#include "formats.h"
#include <sstream>
#include <BRepBndLib.hxx>
#include <Bnd_Box.hxx>
#include <filesystem>
#include <random>
#include <set>
#include <array>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <fstream>
#include <functional>
#include <memory>
#ifdef __linux__
#include <csignal>
#include <sys/resource.h>
#include <unistd.h>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <numbers>
#endif
#include <string>
#include <vector>
using namespace vrcad;
struct Test { const char* name; void (*run)(); };
inline int failed = 0, checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { ++failed; std::printf("  FAIL %s:%d %s\n", __FILE__, __LINE__, #x); } } while (0)
#define NEAR(a, b, t) do { ++checks; double _a = (a), _b = (b); if (!(std::fabs(_a - _b) <= (t))) { ++failed; std::printf("  FAIL %s:%d %s = %.8g, expected %.8g\n", __FILE__, __LINE__, #a, _a, _b); } } while (0)
constexpr double PI = 3.14159265358979323846;
static inline json ok(Session& s, json c) { json r = s.exec(c); ++checks; if (!r["ok"].get<bool>()) { ++failed; std::printf("  FAIL %s -> %s\n", c.dump().c_str(), r.dump().c_str()); } return r; }
static inline std::string err(Session& s, json c) { json r = s.exec(c); ++checks; if (r["ok"].get<bool>()) { ++failed; std::printf("  FAIL expected an error: %s\n", c.dump().c_str()); return ""; } return r["error"]; }
static inline double vol(Session& s, int b = 0) { auto r = s.wait(); if (r->bodies.empty()) return 0; auto it = b ? r->bodies.find(b) : std::prev(r->bodies.end()); return it == r->bodies.end() ? -1 : volume(it->second.shape); }
static inline void noErrors(Session& s) { auto r = s.wait(); for (auto& [i, e] : r->errors) { ++failed; std::printf("  FAIL feature %d: %s\n", i, e.c_str()); } ++checks; }
static inline json sk(Session& s, int id) { return s.state()["sketches"][std::to_string(id)]; }
static inline int faceAt(Session& s, int body, Vec3 n, double h) {
    auto r = s.wait(); auto& b = r->bodies.at(body);
    for (int i = 1; i < 200; ++i) { try { FaceInfo f = faceInfo(b.shape, i); if (f.planar && std::fabs(f.normal.x * n.x + f.normal.y * n.y + f.normal.z * n.z - 1) < 1e-6 && std::fabs(f.origin.x * n.x + f.origin.y * n.y + f.origin.z * n.z - h) < 1e-6) return i; } catch (KernelError&) { break; } }
    return 0;
}
// The largest distance between a part and the old curve.
static inline double away(const Geometry& part, const Geometry& old) {
    SplineCurve c(old); double m = 0; for (V2 p : part.polyline()) { V2 q = c.at(c.nearest(p)); m = std::max(m, std::hypot(p.x - q.x, p.y - q.y)); } return m;
}
static inline double cross(V2 a, V2 b) { return (a.x * b.y - a.y * b.x) / std::hypot(a.x, a.y) / std::hypot(b.x, b.y); }
static inline double inner(V2 a, V2 b) { return (a.x * b.x + a.y * b.y) / std::hypot(a.x, a.y) / std::hypot(b.x, b.y); }
static inline int profile(Session& s, const char* plane, json add) { int k = ok(s, {{"cmd", "sketch.begin"}, {"plane", plane}})["sketch"]; add["cmd"] = "sketch.add"; ok(s, add); return k; }
static inline int edgeAt(Session& s, int body, Vec3 m) { auto& b = s.wait()->bodies.at(body); for (int i = 1; i < 200; ++i) { try { auto e = edgeSig(b.shape, i); if (std::hypot(e.mid.x - m.x, e.mid.y - m.y, e.mid.z - m.z) < 1e-6) return i; } catch (KernelError&) { break; } } return 0; }
// The outlines of a gear at Z = 0, as short lines. A turn of the full picture prevents points that have exactly the same height.
using Lines = std::vector<std::array<V2, 2>>;
static inline std::string fileText(const std::string& p) { std::ifstream f(p, std::ios::binary); return {std::istreambuf_iterator<char>(f), {}}; }
static inline bool about(double a, double b) { return std::fabs(a - b) < 1e-3 * std::max(1.0, std::fabs(b)); }
// The sketch tools must keep the shape and the sizes (issues 110 to 114).
static inline json item(int g, int p = 0) { return {{"geo", g}, {"pos", p}}; }
static inline int setVar(Session& s, const char* n, const char* e) { return ok(s, {{"cmd", "var.set"}, {"name", n}, {"expr", e}}).size(); }
static inline json pointOf(Session& s, int k, int g, int pos) { const json z = sk(s, k)["geos"]; for (auto& q : z) if (q["id"] == g) for (auto& p : q["points"]) if (p["pos"] == pos) return p["p"]; return {1e9, 1e9}; }
static inline double solid(Session& s, int k) { int f = ok(s, {{"cmd", "feature.add"}, {"type", "pad"}, {"sketch", k}, {"length", "1"}, {"op", "new"}})["feature"]; noErrors(s); ok(s, {{"cmd", "sketch.open"}, {"sketch", k}}); return vol(s, f); }
// The volume between a sketch at the height 0 and the height z(x, y), for a circle or a rectangle around (x0, y0)
static inline double under(double x0, double y0, double a, double b, bool round, const std::function<double(double, double)>& z) {
    double v = 0; const int n = 600; for (int i = 0; i < n; ++i) for (int j = 0; j < n; ++j) {
        const double p = (i + 0.5) / n, q = (j + 0.5) / n; if (round) { const double r = a * p, t = 2 * std::numbers::pi * q; v += z(x0 + r * std::cos(t), y0 + r * std::sin(t)) * r * a * 2 * std::numbers::pi; } else v += z(x0 + a * (p - 0.5), y0 + b * (q - 0.5)) * a * b;
    } return v / n / n;
}
