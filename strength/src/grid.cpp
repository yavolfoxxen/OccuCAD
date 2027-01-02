// SPDX-License-Identifier: LGPL-2.1-or-later
#include "grid.h"
#include <algorithm>
#include <cmath>
namespace occustrength {
namespace {
constexpr int kRays = 8;          // Rays on each side of a cell
constexpr float kLeast = 0.01f;   // A cell with less material than this is not in the calculation.
}

int Grid::find(const V3& p, V3& local) const {
    int c[3]; for (int a = 0; a < 3; ++a) c[a] = std::clamp((int)std::floor((p[a] - low[a]) / h[a]), 0, n[a] - 1);
    int best = -1; double d2 = 1e30;
    for (int r = 0; r <= 2 && best < 0; ++r)
        for (int k = std::max(0, c[2] - r); k <= std::min(n[2] - 1, c[2] + r); ++k) for (int j = std::max(0, c[1] - r); j <= std::min(n[1] - 1, c[1] + r); ++j) for (int i = std::max(0, c[0] - r); i <= std::min(n[0] - 1, c[0] + r); ++i) {
            const int e = cell[place(i, j, k)]; if (e < 0) continue;
            double d = 0; const int q[3] = {i, j, k}; V3 l; for (int a = 0; a < 3; ++a) { l[a] = (p[a] - low[a]) / h[a] - q[a]; const double o = std::max({0.0, -l[a], l[a] - 1}); d += o * o; }
            if (d < d2) { d2 = d; best = e; local = l; }
        }
    return best;
}

Grid makeGrid(const std::vector<std::array<V3, 3>>& tris, int cells, Pool& pool, const std::atomic<bool>* stop) {
    Grid g; V3 a{1e30, 1e30, 1e30}, b{-1e30, -1e30, -1e30}; double volume = 0;
    for (auto& t : tris) {
        for (auto& p : t) for (int i = 0; i < 3; ++i) { a[i] = std::min(a[i], p[i]); b[i] = std::max(b[i], p[i]); }
        volume += (t[0][0] * (t[1][1] * t[2][2] - t[1][2] * t[2][1]) + t[0][1] * (t[1][2] * t[2][0] - t[1][0] * t[2][2]) + t[0][2] * (t[1][0] * t[2][1] - t[1][1] * t[2][0])) / 6;
    }
    V3 size; double box = 1; for (int i = 0; i < 3; ++i) { size[i] = b[i] - a[i]; box *= size[i]; }
    if (tris.empty() || !(volume > 0) || !(box > 0)) throw Error("The solid is not correct");
    // The number of cells in the solid is volume / h^3. The box of a thin solid can have many more places: they have a limit also.
    const double side = std::cbrt(std::max(volume / cells, box / 24e6));
    size_t places = 1; g.low = a;
    for (int i = 0; i < 3; ++i) { g.n[i] = std::max(1, (int)std::lround(size[i] / side)); g.h[i] = size[i] / g.n[i]; places *= g.n[i]; }   // The cells agree with the sides of the box. Thus flat sides are exact.
    const int nx = g.n[0], ny = g.n[1], nz = g.n[2];
    // Triangles of each row of rays
    const int rows = ny * kRays; const double dx = g.h[0] / kRays, dy = g.h[1] / kRays;
    std::vector<int> start(rows + 1, 0), list;
    auto range = [&](const std::array<V3, 3>& t, int& lo, int& hi) {
        const double y0 = std::min({t[0][1], t[1][1], t[2][1]}), y1 = std::max({t[0][1], t[1][1], t[2][1]});
        lo = std::max(0, (int)std::floor((y0 - a[1]) / dy - 1)); hi = std::min(rows - 1, (int)std::ceil((y1 - a[1]) / dy + 1));
    };
    for (auto& t : tris) { int lo, hi; range(t, lo, hi); for (int r = lo; r <= hi; ++r) ++start[r + 1]; }
    for (int r = 0; r < rows; ++r) start[r + 1] += start[r];
    list.resize(start[rows]); { auto at = start; for (int i = 0; i < (int)tris.size(); ++i) { int lo, hi; range(tris[i], lo, hi); for (int r = lo; r <= hi; ++r) list[at[r]++] = i; } }
    std::vector<std::array<uint16_t, 8>> part(places);   // 65535: full. The rays of one eighth add to it.
    const float unit = 65535.f / (kRays * kRays / 4);
    pool.each(ny, 1, [&](int j0, int j1) {
        std::vector<std::vector<std::pair<double, int>>> hits(nx * kRays);
        std::vector<float> sum((size_t)nx * nz * 8);
        for (int j = j0; j < j1; ++j) {
            if (stop && *stop) return;
            std::fill(sum.begin(), sum.end(), 0.f);
            for (int s = 0; s < kRays; ++s) {
                const int row = j * kRays + s; const double y = a[1] + (row + 0.5 + 0.0137) * dy; for (auto& x : hits) x.clear();
                for (int q = start[row]; q < start[row + 1]; ++q) {
                    const auto& t = tris[list[q]];
                    // The part of the line y = constant in the triangle
                    double x[2], z[2]; int m = 0, up = 0;
                    for (int e = 0; e < 3 && m < 2; ++e) {
                        const V3 *p = &t[e], *o = &t[(e + 1) % 3]; const bool rise = (*p)[1] < (*o)[1];
                        if (!rise) std::swap(p, o);   // The same edge of two triangles gives exactly the same point.
                        if ((*p)[1] <= y && (*o)[1] > y) { const double f = (y - (*p)[1]) / ((*o)[1] - (*p)[1]); x[m] = (*p)[0] + f * ((*o)[0] - (*p)[0]); z[m] = (*p)[2] + f * ((*o)[2] - (*p)[2]); if (m == 0) up = rise ? 1 : -1; ++m; }
                    }
                    if (m < 2 || x[0] == x[1]) continue;
                    // The solid is on the left of a rising edge. The normal points up (+Z) if the rising edge is at the larger X.
                    const int dir = (x[0] > x[1]) == (up > 0) ? 1 : -1;
                    if (x[0] > x[1]) { std::swap(x[0], x[1]); std::swap(z[0], z[1]); }
                    const double shift = 0.5 + 0.0171; const int r0 = std::max(0, (int)std::ceil((x[0] - a[0]) / dx - shift)), r1 = std::min(nx * kRays - 1, (int)std::ceil((x[1] - a[0]) / dx - shift) - 1);
                    for (int r = r0; r <= r1; ++r) { const double f = (a[0] + (r + shift) * dx - x[0]) / (x[1] - x[0]); hits[r].push_back({z[0] + f * (z[1] - z[0]), dir}); }
                }
                for (int r = 0; r < nx * kRays; ++r) {
                    auto* v = &hits[r]; std::sort(v->begin(), v->end()); int w = 0; for (auto& c : *v) w += c.second;
                    if (w != 0) { if (r == 0) continue; v = &hits[r - 1]; hits[r] = *v; }   // A very small opening between two triangles: use the ray beside it.
                    w = 0; double from = 0;
                    for (auto& c : *v) {
                        const int was = w; w -= c.second;   // A face that points down (-Z) starts the solid.
                        if (was <= 0 && w > 0) from = c.first;
                        if (was > 0 && w <= 0) {
                            const double u0 = std::max(0.0, (from - a[2]) / g.h[2] * 2), u1 = std::min(2.0 * nz, (c.first - a[2]) / g.h[2] * 2);
                            const int i = r / kRays, ox = (r % kRays) * 2 / kRays, oy = s * 2 / kRays;
                            for (int q = (int)u0; q < 2 * nz && q < u1; ++q) sum[((size_t)i * nz + q / 2) * 8 + ox + 2 * oy + 4 * (q & 1)] += (float)(std::min<double>(q + 1, u1) - std::max<double>(q, u0));
                        }
                    }
                }
            }
            for (int i = 0; i < nx; ++i) for (int k = 0; k < nz; ++k) for (int o = 0; o < 8; ++o) part[g.place(i, j, k)][o] = (uint16_t)std::min(65535.f, sum[((size_t)i * nz + k) * 8 + o] * unit + 0.5f);
        }
    });
    if (stop && *stop) throw Stopped();
    g.cell.assign(places, -1);
    for (int k = 0; k < nz; ++k) for (int j = 0; j < ny; ++j) for (int i = 0; i < nx; ++i) {
        const int p = g.place(i, j, k); float s = 0; std::array<float, 8> f;
        for (int o = 0; o < 8; ++o) { f[o] = part[p][o] / 65535.f; if (f[o] > 0.998f) f[o] = 1; s += f[o]; }
        if (s / 8 < kLeast) continue;
        g.cell[p] = (int)g.at.size(); g.at.push_back({i, j, k}); g.fill.push_back(f);
    }
    if (g.at.empty()) throw Error("The solid is not correct");
    return g;
}
}
