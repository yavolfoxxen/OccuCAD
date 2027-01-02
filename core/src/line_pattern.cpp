// SPDX-License-Identifier: LGPL-2.1-or-later
#include "line_pattern.h"
#include <gp_Vec.hxx>
#include <cmath>
namespace vrcad {
gp_Dir rightAngle(const gp_Dir& d) {
    gp_Vec v = std::fabs(d.Z()) > 0.9 ? gp_Vec(0, 1, 0).Crossed(gp_Vec(d)) : gp_Vec(0, 0, 1).Crossed(gp_Vec(d));
    const double a[3] = {v.X(), v.Y(), v.Z()}; int k = 0; for (int i = 1; i < 3; ++i) if (std::fabs(a[i]) > std::fabs(a[k]) + 1e-9) k = i;
    if (a[k] < 0) v.Reverse();
    return gp_Dir(v);
}
std::vector<RowPlace> rowPlaces(const CopyRow& a, const CopyRow& b) {
    std::vector<RowPlace> out; auto first = [](const CopyRow& r) { return r.both ? -((r.count - 1) / 2) : 0; }; auto step = [](const CopyRow& r) { return gp_Vec(r.dir) * (r.full && r.count > 1 ? r.step / (r.count - 1) : r.step); };
    const gp_Vec u = step(a), v = step(b);
    for (int j = first(b); j < first(b) + b.count; ++j) for (int i = first(a); i < first(a) + a.count; ++i) if (i || j) { RowPlace p{i, j, {}}; p.t.SetTranslation(u * i + v * j); out.push_back(p); }
    return out;
}
}
