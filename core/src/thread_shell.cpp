// SPDX-License-Identifier: LGPL-2.1-or-later
// "Shell" on a solid with threads. OpenCASCADE cannot move the sides of a thread: it calculates for some seconds and then gives an error.
// Thus the threads become smooth rings at the bottom of their grooves, and this smooth solid gives the hollow space.
// It is the same for a pattern or a wrapped shape on a round face. There, the solid before the pattern gives the hollow space.
#include "kernel.h"
#include "stop.h"
#include <BRepAdaptor_Surface.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <gp_Ax2.hxx>
#include <gp_Pln.hxx>
#include <cmath>
namespace vrcad {
namespace {
constexpr double kGap = 0.002;   // The ring is a small distance larger than the groove, because a boolean with surfaces that touch is slow.
TopoDS_Shape smoothThread(const TopoDS_Shape& s, const ThreadRing& q, const ThreadRing::Part& p) {
    const double in = q.hole ? q.top - kGap : p.root - kGap, out = q.hole ? p.root + kGap : q.top + kGap; if (!(in > 0.01)) throw KernelError{"Shell did not work. Use a thinner wall"};
    const gp_Ax2 a(q.axis.Location().Translated(gp_Vec(q.axis.Direction()) * p.from), q.axis.Direction()); const double h = p.to - p.from;
    const TopoDS_Shape full = BRepPrimAPI_MakeCylinder(a, out, h).Solid();
    return boolean(s, q.hole ? full : boolean(full, BRepPrimAPI_MakeCylinder(a, in, h).Solid(), '-'), '-');
}
// The same face after the change of the threads: the face itself, or the nearest face on the same plane.
int faceIn(const TopoDS_Shape& smooth, const TopoDS_Shape& s, int face) {
    TopTools_IndexedMapOfShape a, b; TopExp::MapShapes(s, TopAbs_FACE, a); TopExp::MapShapes(smooth, TopAbs_FACE, b); if (face < 1 || face > a.Extent()) throw KernelError{"The face does not exist"};
    if (const int k = b.FindIndex(a(face))) return k;
    const FaceInfo f = faceInfo(s, face); int best = 0; double least = 1e300; if (!f.planar) throw KernelError{"Select a flat face to open. The hollow space does not follow the thread or the pattern"};
    for (int i = 1; i <= b.Extent(); ++i) {
        const FaceInfo q = faceInfo(smooth, i); if (!q.planar || q.normal.x * f.normal.x + q.normal.y * f.normal.y + q.normal.z * f.normal.z < 1 - 1e-9) continue;
        const gp_Vec d(q.origin.x - f.origin.x, q.origin.y - f.origin.y, q.origin.z - f.origin.z); if (std::fabs(d.Dot(gp_Vec(f.normal.x, f.normal.y, f.normal.z))) > 1e-5) continue;
        if (d.Magnitude() < least) { least = d.Magnitude(); best = i; }
    }
    if (!best) throw KernelError{"Select a flat face to open. The hollow space does not follow the thread or the pattern"};
    return best;
}
}
TopoDS_Shape threadShell(const TopoDS_Shape& s, const std::vector<int>& open, double t, const std::vector<ThreadRing>& threads) {
    // First, the wall has the same thickness everywhere. OpenCASCADE often cannot make the small steps and chamfers at the ends of a thread. Then the full cylinder gets the radius of the groove, and the wall is thicker beside the thread.
    for (bool full : {false, true}) try {
        TopoDS_Shape smooth = s; for (auto& q : threads) {
            ThreadRing::Part p = full ? q.full : q.groove; if (p.from - q.full.from < t) p.from = q.full.from; if (q.full.to - p.to < t) p.to = q.full.to;   // No steps that are shorter than the wall
            smooth = smoothThread(smooth, q, p);
        }
        std::vector<int> at; for (int i : open) at.push_back(faceIn(smooth, s, i));
        const TopoDS_Shape space = boolean(smooth, shell(smooth, at, t), '-'), r = boolean(s, space, '-');
        if (!BRepCheck_Analyzer(r).IsValid() || std::fabs(exactVolume(s) - exactVolume(space) - exactVolume(r)) > 1e-4 * exactVolume(s)) throw KernelError{"Shell did not work. Use a thinner wall"};
        return r;
    } catch (const KernelError&) { auto* q = stopNow(); if (full || (q && q->ask())) throw; } catch (const Standard_Failure&) { if (full) break; }
    throw KernelError{"Shell did not work. Use a thinner wall"};
}
TopoDS_Shape patternShell(const TopoDS_Shape& s, const TopoDS_Shape& plain, const std::vector<int>& open, double t, double deep) {
    TopTools_IndexedMapOfShape faces; TopExp::MapShapes(s, TopAbs_FACE, faces); int round = 0;
    for (int i = 1; i <= faces.Extent(); ++i) round += BRepAdaptor_Surface(TopoDS::Face(faces(i)), false).GetType() >= GeomAbs_BezierSurface;
    if (round == 0 && faces.Extent() <= 60) try   // Then the usual function is quick, and it often operates.
        { return shell(s, open, t); } catch (const KernelError&) { if (auto* q = stopNow(); q && q->ask()) throw; }
    try {
        std::vector<int> at; for (int i : open) at.push_back(faceIn(plain, s, i));
        const TopoDS_Shape space = boolean(plain, shell(plain, at, t + deep), '-'), r = boolean(s, space, '-');
        auto solids = [](const TopoDS_Shape& x) { int n = 0; for (TopExp_Explorer e(x, TopAbs_SOLID); e.More(); e.Next()) ++n; return n; };
        const double v = exactVolume(s), all = exactVolume(space), rest = exactVolume(r);
        if (!BRepCheck_Analyzer(r).IsValid() || solids(r) != solids(s) || rest < v - all - 1e-4 * v || rest > v - 1e-6 * v) throw KernelError{"Shell did not work. Use a thinner wall"};
        return r;
    } catch (const Standard_Failure&) { throw KernelError{"Shell did not work. Use a thinner wall"}; }   // The usual function is slow here, and it did not operate for 60 of 60 solids.
}
}
