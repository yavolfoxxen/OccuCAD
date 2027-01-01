// SPDX-License-Identifier: LGPL-2.1-or-later
// The lines around a flat area, and points on its plane. For the lid and its clips.
#pragma once
#include "kernel.h"
#include <algorithm>
#include <array>
#include <cmath>
namespace vrcad {
inline gp_Pnt on(const gp_Ax3& a, V2 p, double z) { return a.Location().Translated(gp_Vec(a.XDirection()) * p.x + gp_Vec(a.YDirection()) * p.y + gp_Vec(a.Direction()) * z); }
struct Outline {   // The lines around a flat area, in the axes of the plane
    std::vector<std::array<V2, 2>> lines;
    Outline(const TopoDS_Shape& f, const gp_Ax3& a) {
        const Mesh m = tessellate(f, std::max(0.005, diagonal(f) / 5000)); auto at = [&](const std::vector<float>& l, size_t k) { const gp_Vec v(a.Location(), gp_Pnt(l[k], l[k + 1], l[k + 2])); return V2{v.Dot(a.XDirection()), v.Dot(a.YDirection())}; };
        for (auto& l : m.edges) for (size_t i = 0; i + 5 < l.size(); i += 3) lines.push_back({at(l, i), at(l, i + 3)});
    }
    bool in(V2 p) const { bool r = false; for (auto& [a, b] : lines) if ((a.y > p.y) != (b.y > p.y) && p.x < a.x + (b.x - a.x) * (p.y - a.y) / (b.y - a.y)) r = !r; return r; }
    double edge(V2 p) const { double best = 1e300; for (auto& [a, b] : lines) { const double x = b.x - a.x, y = b.y - a.y, l = x * x + y * y, t = l > 0 ? std::clamp(((p.x - a.x) * x + (p.y - a.y) * y) / l, 0.0, 1.0) : 0; best = std::min(best, std::hypot(p.x - a.x - t * x, p.y - a.y - t * y)); } return best; }
    // The points that are the farthest in the direction of the corners of the smallest rectangle around the outline: the corners of a box, or four points of a circle
    std::vector<V2> corners() const {
        double best = 1e300, c = 1, n = 0; std::array<double, 4> r{}; const size_t skip = lines.size() / 300 + 1;
        auto box = [&](double c, double n) { std::array<double, 4> q{1e300, -1e300, 1e300, -1e300}; for (auto& l : lines) { const V2 p = l[0]; const double u = p.x * c + p.y * n, v = p.y * c - p.x * n; q = {std::min(q[0], u), std::max(q[1], u), std::min(q[2], v), std::max(q[3], v)}; } return q; };
        auto test = [&](double x, double y) { const auto q = box(x, y); const double k = (q[1] - q[0]) * (q[3] - q[2]); if (k < best * (1 - 1e-6)) { best = k; c = x; n = y; r = q; } };
        test(1, 0); for (size_t i = 0; i < lines.size(); i += skip) { const double x = lines[i][1].x - lines[i][0].x, y = lines[i][1].y - lines[i][0].y, l = std::hypot(x, y); if (l > 1e-6) test(x / l, y / l); }
        std::vector<V2> out; const double w = std::max(r[1] - r[0], 1e-9), h = std::max(r[3] - r[2], 1e-9);
        for (auto [s, t] : {std::pair{-1, -1}, {1, -1}, {1, 1}, {-1, 1}}) {
            double far = -1e300; V2 p{0, 0}; for (auto& l : lines) { const V2 q = l[0]; const double u = q.x * c + q.y * n, v = q.y * c - q.x * n, k = s * (u - (r[0] + r[1]) / 2) / w + t * (v - (r[2] + r[3]) / 2) / h; if (k > far + 1e-9) { far = k; p = q; } }
            out.push_back(p);
        }
        return out;
    }
};
}
