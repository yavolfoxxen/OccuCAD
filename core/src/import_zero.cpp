// SPDX-License-Identifier: LGPL-2.1-or-later
// Puts an import on the origin: its middle on the Z axis, and its lowest point on the XY plane. A selected flat face can be the bottom.
#include "session_util.h"
#include <gp_Mat.hxx>
namespace vrcad {
static std::string text9(double d) { char b[40]; std::snprintf(b, sizeof b, "%.9f", d); std::string s = b; s.erase(s.find_last_not_of('0') + 1); if (s.back() == '.') s.pop_back(); return s; }
// down: the direction out of the face that goes to the bottom, or null. Gives the new values of rx, ry, rz and at.
json importZero(const Feature& f, const std::map<std::string, double>& vars, const Vec3* down) {
    if (!f.solid && !f.part) bad("The import has no solid");
    const double k = kPi / 180; auto angle = [&](const char* n) { return value(f.p, n, vars, "0") * k; };
    double rx = angle("rx"), ry = angle("ry"), rz = angle("rz"); json out = json::object();
    if (down) {
        gp_Trsf t, r; r.SetRotation(gp::OX(), rx); t.PreMultiply(r); r.SetRotation(gp::OY(), ry); t.PreMultiply(r); r.SetRotation(gp::OZ(), rz); t.PreMultiply(r);
        const gp_Vec n(down->x, down->y, down->z), z(0, 0, -1); const double a = n.Angle(z);
        if (a > 1e-9) { r.SetRotation(gp_Ax1(gp::Origin(), a > kPi - 1e-9 ? gp::DX() : gp_Dir(n.Crossed(z))), a); t.PreMultiply(r); }
        const gp_Mat m = t.VectorialPart(); const double s = std::clamp(m(3, 1), -1.0, 1.0);   // The turn is Z * Y * X.
        ry = -std::asin(s);
        if (std::fabs(s) > 1 - 1e-12) { rz = 0; rx = std::atan2(-m(2, 3), m(2, 2)); } else { rx = std::atan2(m(3, 2), m(3, 3)); rz = std::atan2(m(2, 1), m(1, 1)); }
        for (auto& [name, q] : {std::pair<const char*, double*>{"rx", &rx}, {"ry", &ry}, {"rz", &rz}}) { double d = std::round(*q / k * 1e9) / 1e9; if (d == 0) d = 0; *q = d * k; out[name] = text9(d); }
    }
    Vec3 lo, hi; exactBounds(placed(f.part ? f.part->shape(setOf(f.p, vars)) : ownEdges(f.solid->shape()), value(f.p, "scale", vars, "1"), rx, ry, rz, gp_Pnt(0, 0, 0)), lo, hi);
    auto tidy = [](double x) { x = std::round(x * 1e6) / 1e6; return x == 0 ? 0.0 : x; };
    out["at"] = {tidy(-(lo.x + hi.x) / 2), tidy(-(lo.y + hi.y) / 2), tidy(-lo.z)}; return out;
}
}
