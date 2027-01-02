// SPDX-License-Identifier: LGPL-2.1-or-later
// "Shell" for a ball with flat sides. Such a solid is convex, so its hollow space is exactly the smaller ball, cut by the same planes after they move in.
// The general function of OpenCASCADE gives an error or an incorrect solid if the seam of the ball goes through the opening.
#include "kernel.h"
#include <BRepAdaptor_Surface.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeSphere.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <algorithm>
#include <cmath>
namespace vrcad {
TopoDS_Shape ballShell(const TopoDS_Shape& s, const std::vector<int>& open, double t, bool& thick) {
    try {
        TopTools_IndexedMapOfShape m; TopExp::MapShapes(s, TopAbs_FACE, m); if (open.empty() || m.Extent() < 2 || m.Extent() > 20 || t <= 0) return {};
        struct Side { gp_Pnt at; gp_Dir n; bool open; }; std::vector<Side> sides; gp_Pnt c; double r = 0;
        for (int i = 1; i <= m.Extent(); ++i) {
            const BRepAdaptor_Surface a(TopoDS::Face(m(i)), false); const bool opened = std::find(open.begin(), open.end(), i) != open.end();
            if (a.GetType() == GeomAbs_Plane) { const FaceInfo f = faceInfo(s, i); sides.push_back({gp_Pnt(f.origin.x, f.origin.y, f.origin.z), gp_Dir(f.normal.x, f.normal.y, f.normal.z), opened}); continue; }
            if (a.GetType() != GeomAbs_Sphere || opened) return {};
            const gp_Sphere q = a.Sphere(); if (r > 0 && (std::fabs(q.Radius() - r) > 1e-6 || q.Location().Distance(c) > 1e-6)) return {};
            r = q.Radius(); c = q.Location();
        }
        const auto first = std::find_if(sides.begin(), sides.end(), [](auto& k) { return k.open; }); if (r <= 0 || first == sides.end()) return {};
        // The ball has its axis through the first opening, so its seam does not go through this opening.
        auto cut = [&](double size, double in, bool all, double turn) {
            gp_Ax2 a(c, first->n); a.Rotate(gp_Ax1(c, first->n), turn); TopoDS_Shape q = BRepPrimAPI_MakeSphere(a, size).Solid(); const double big = 4 * r;
            for (auto& k : sides) if (all || !k.open) {
                const double far = gp_Vec(c, k.at).Dot(gp_Vec(k.n)) - (k.open ? 0 : in); if (far >= size - 1e-9) continue;   // This plane does not touch the ball.
                gp_Ax2 b(c.Translated(gp_Vec(k.n) * far), k.n); b.Translate((gp_Vec(b.XDirection()) + gp_Vec(b.YDirection())) * (-big / 2)); q = boolean(q, BRepPrimAPI_MakeBox(b, big, big, big).Shape(), '-');
            }
            return q;
        };
        const double v = volume(s); if (std::fabs(volume(cut(r, 0, true, 0)) - v) > 1e-5 * v) return {};   // A different solid
        if (t >= r) { thick = true; return {}; }
        for (double turn : {0.0, 0.9, 2.1, 4.0}) try {
            const TopoDS_Shape space = cut(r - t, t, false, turn), made = boolean(s, space, '-');
            if (BRepCheck_Analyzer(made).IsValid() && std::fabs(volume(made) - (v - volume(cut(r - t, t, true, turn)))) < 1e-5 * v) return made;
        } catch (const KernelError&) {}
    } catch (const KernelError&) {} catch (const Standard_Failure&) {}
    return {};
}
}
