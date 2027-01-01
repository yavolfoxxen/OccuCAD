// SPDX-License-Identifier: LGPL-2.1-or-later
// Posts for screws: a post at each point, with the hole for a thread, a heat-set insert or a nut.
#include "outline.h"
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepPrimAPI_MakeRevol.hxx>
#include <BRep_Builder.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopoDS_Compound.hxx>
#include <gp_Ax1.hxx>
namespace vrcad {
namespace {
TopoDS_Shape group(const std::vector<TopoDS_Shape>& l) { if (l.size() == 1) return l[0]; TopoDS_Compound c; BRep_Builder b; b.MakeCompound(c); for (auto& x : l) b.Add(c, x); return c; }
// A post and its foot in one solid of rotation. Thus no boolean is necessary.
TopoDS_Shape onePost(const gp_Ax3& a, V2 p, double r, double height, double foot) {
    BRepBuilderAPI_MakePolygon k; auto add = [&](double x, double z) { k.Add(on(a, p, z).Translated(gp_Vec(a.XDirection()) * x)); };
    add(0, 0); add(r + foot, 0); if (foot > 0) add(r, foot); if (height - foot > 1e-6) add(r, height); add(0, height); k.Close();
    return BRepPrimAPI_MakeRevol(BRepBuilderAPI_MakeFace(k.Wire(), true).Face(), gp_Ax1(on(a, p, 0), a.Direction())).Shape();
}
}
bool lineContact(const TopoDS_Shape& s) {
    TopTools_IndexedDataMapOfShapeListOfShape e; TopExp::MapShapesAndAncestors(s, TopAbs_EDGE, TopAbs_FACE, e);
    for (int i = 1; i <= e.Extent(); ++i) if (e(i).Extent() > 2) return true;
    return false;
}
void screwPosts(const std::vector<V2>& at, const gp_Ax3& a, const PostShape& q, TopoDS_Shape& posts, TopoDS_Shape& cuts) {
    if (at.empty()) throw KernelError{"The sketch has no points for the posts"};
    const LidScrews& s = q.screw; V2 m{0, 0}; for (V2 p : at) { m.x += p.x / (double)at.size(); m.y += p.y / (double)at.size(); }
    std::vector<TopoDS_Shape> all, holes; gp_Ax3 top = a; top.Translate(gp_Vec(a.Direction()) * q.height);
    for (size_t i = 0; i < at.size(); ++i) {
        const V2 p = at[i]; all.push_back(onePost(a, p, s.post / 2, q.height, q.foot));
        for (size_t k = 0; k < i; ++k) if (std::hypot(at[k].x - p.x, at[k].y - p.y) < s.post + 0.02) throw KernelError{"Two posts are too near to each other"};
        NutPocket nut; if (s.nutWidth > 0) {   // The slot is open to the middle of all posts.
            const double x = m.x - p.x, y = m.y - p.y; nut.width = s.nutWidth; nut.depth = s.nutHeight; nut.start = {s.nutAt}; nut.slot = s.post / 2 + q.foot + 1;
            nut.angle = (std::hypot(x, y) > 1e-6 ? std::atan2(y, x) * 180 / std::acos(-1.0) : 0) + q.angle;
        }
        holes.push_back(vrcad::holes({p}, top, s.hole, s.deep, 0, 0, false, s.nutWidth > 0 ? &nut : nullptr));
    }
    double least = 1e300; for (size_t i = 0; i < at.size(); ++i) for (size_t k = 0; k < i; ++k) least = std::min(least, std::hypot(at[k].x - at[i].x, at[k].y - at[i].y));
    if (least > s.post + 2 * q.foot + 0.02) posts = group(all); else { posts = all[0]; for (size_t i = 1; i < all.size(); ++i) posts = boolean(posts, all[i], '+'); }   // The feet touch.
    if (s.nutWidth > 0 && least <= s.post + 2 * (q.foot + 1) + 0.02) { cuts = holes[0]; for (size_t i = 1; i < holes.size(); ++i) cuts = boolean(cuts, holes[i], '+'); } else cuts = group(holes);   // The slots touch.
}
}
