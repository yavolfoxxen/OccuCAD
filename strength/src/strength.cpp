// SPDX-License-Identifier: LGPL-2.1-or-later
#include "strength.h"
#include "solver.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <map>
namespace occustrength {
namespace {
constexpr double kHold = 100;       // A fixed face holds the solid with this stiffness, multiplied by that of a cell.
constexpr int kSurface = 24000;     // Triangles for the display, approximately
constexpr int kMostSteps = 300;
using Tri = std::array<V3, 3>;
V3 sub(const V3& a, const V3& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
V3 cross(const V3& a, const V3& b) { return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; }
double length(const V3& a) { return std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]); }
double area(const Tri& t) { return length(cross(sub(t[1], t[0]), sub(t[2], t[0]))) / 2; }

// Divides each triangle until its sides are short. Two triangles divide their common side in the same way, so there are no openings.
template <class F> void divide(const Tri& t, double side, F&& f, int depth = 0) {
    int e = 0; double most = 0; for (int i = 0; i < 3; ++i) { const double l = length(sub(t[(i + 1) % 3], t[i])); if (l > most * (1 + 1e-9)) { most = l; e = i; } }
    if (most <= side || depth > 24) { f(t); return; }
    const V3 &a = t[e], &b = t[(e + 1) % 3], &c = t[(e + 2) % 3]; const V3 m{(a[0] + b[0]) / 2, (a[1] + b[1]) / 2, (a[2] + b[2]) / 2};
    divide(Tri{a, m, c}, side, f, depth + 1); divide(Tri{m, b, c}, side, f, depth + 1);
}

// The stress near a cell: a linear function that fits the stress in the middle of the cells around it. At the middle, the stress is the most exact.
struct Field { V3 at; std::array<std::array<float, 4>, 6> c; };
}
double mises(const std::array<float, 6>& s) { const double a = s[0] - s[1], b = s[1] - s[2], c = s[2] - s[0]; return std::sqrt((a * a + b * b + c * c) / 2 + 3.0 * (double(s[3]) * s[3] + double(s[4]) * s[4] + double(s[5]) * s[5])); }

struct Calculation::Kept { Grid grid; std::vector<std::array<int, 8>> corner; std::vector<double> x; };
Calculation::~Calculation() { delete kept_; }
Calculation::Calculation(Input in) : in_(std::move(in)) {
    if (in_.triangles.empty()) throw Error("The solid is not correct");
    if (!(in_.stiffness > 0) || !(in_.poisson >= 0 && in_.poisson < 0.495)) throw Error("The material is not correct");
    if (in_.fixed.empty()) throw Error("Select a face that cannot move");
    if (in_.loads.empty()) throw Error("Select a face for a force");
    V3 a{1e30, 1e30, 1e30}, b{-1e30, -1e30, -1e30}; for (auto& t : in_.triangles) for (auto& p : t) for (int i = 0; i < 3; ++i) { if (!std::isfinite(p[i])) throw Error("The solid is not correct"); a[i] = std::min(a[i], p[i]); b[i] = std::max(b[i], p[i]); }
    // The axes change only in a circle. Thus a left hand does not become a right hand.
    const V3 size = sub(b, a); const int longest = int(std::max_element(size.begin(), size.end()) - size.begin()); for (int i = 0; i < 3; ++i) axes_[i] = (longest + 1 + i) % 3;
    auto turn = [&](V3& p) { p = V3{p[axes_[0]], p[axes_[1]], p[axes_[2]]}; };
    for (auto* l : {&in_.triangles, &in_.fixed}) for (auto& t : *l) for (auto& p : t) turn(p);
    for (auto& l : in_.loads) { turn(l.force); for (auto& t : l.at) for (auto& p : t) turn(p); }
}

Result Calculation::run(const Options& o) {
    using Clock = std::chrono::steady_clock; const auto begin = Clock::now(); auto report = [&](double v) { if (o.progress) *o.progress = (float)v; }; report(0);
    Pool pool(std::max(1, o.threads), o.prepare); auto kept = std::make_unique<Kept>(); Grid& g = kept->grid; g = makeGrid(in_.triangles, o.cells, pool, o.stop); report(0.05);
    Element el; el.make(g.h, in_.poisson); const double least = std::min({g.h[0], g.h[1], g.h[2]});
    auto each = [&](const Triangles& l, auto&& f) { for (auto& t : l) divide(t, least * 0.7, f); };
    // A fixed face: springs on the cells at this face
    std::map<int, Matrix> added;
    each(in_.fixed, [&](const Tri& t) {
        const double w = area(t) / 3 * kHold / least;
        for (int q = 0; q < 3; ++q) { V3 p, l; for (int i = 0; i < 3; ++i) p[i] = (t[0][i] + t[1][i] + t[2][i] + 3 * t[q][i]) / 6; const int c = g.find(p, l); if (c < 0) continue; double n[8]; Element::shape(l, n);
            Matrix& m = added.try_emplace(c).first->second; for (int a = 0; a < 8; ++a) for (int b = 0; b < 8; ++b) for (int i = 0; i < 3; ++i) m[(a * 3 + i) * 24 + b * 3 + i] += w * n[a] * n[b]; }
    });
    if (added.empty()) throw Error("Select a face that cannot move");
    Solver s(g, el, {added.begin(), added.end()}, pool, o.stop); report(0.25); const Level& fine = s.fine();
    std::vector<double> f((size_t)fine.nodes * 3, 0.0);
    for (auto& load : in_.loads) {
        double all = 0; for (auto& t : load.at) all += area(t); if (!(all > 0)) throw Error("Select a face for a force");
        each(load.at, [&](const Tri& t) { const double w = area(t) / 3 / all / in_.stiffness;
            for (int q = 0; q < 3; ++q) { V3 p, l; for (int i = 0; i < 3; ++i) p[i] = (t[0][i] + t[1][i] + t[2][i] + 3 * t[q][i]) / 6; const int c = g.find(p, l); if (c < 0) continue; double n[8]; Element::shape(l, n); for (int a = 0; a < 8; ++a) for (int i = 0; i < 3; ++i) f[(size_t)fine.corner[c][a] * 3 + i] += w * n[a] * load.force[i]; } });
    }
    auto moveAt = [](const Kept& k, int c, const V3& l) { double n[8]; Element::shape(l, n); V3 u{}; for (int a = 0; a < 8; ++a) for (int i = 0; i < 3; ++i) u[i] += n[a] * k.x[(size_t)k.corner[c][a] * 3 + i]; return u; };
    if (kept_) {   // Start with the result of the grid before this one.
        kept->x.assign(f.size(), 0); std::vector<uint8_t> done(fine.nodes, 0);
        for (size_t c = 0; c < g.at.size(); ++c) for (int q = 0; q < 8; ++q) { const int n = fine.corner[c][q]; if (done[n]) continue; done[n] = 1; V3 p, l; for (int i = 0; i < 3; ++i) p[i] = g.low[i] + (g.at[c][i] + (q >> i & 1)) * g.h[i]; const int e = kept_->grid.find(p, l); if (e < 0) continue; const V3 u = moveAt(*kept_, e, l); for (int i = 0; i < 3; ++i) kept->x[(size_t)n * 3 + i] = u[i]; }
    }
    const double goal = 5e-4; Result r;
    r.steps = s.solve(f, kept->x, goal, kMostSteps, [&](double e) { report(0.3 + 0.6 * std::clamp(std::log(1 / e) / std::log(1 / goal), 0.0, 1.0)); });
    for (double v : kept->x) if (!std::isfinite(v)) throw Error("The calculation found no result");
    if (s.error > goal * 20) throw Error("The calculation found no result");
    kept->corner = fine.corner; report(0.9);
    // The stress in the middle of the material of each cell
    const size_t cells = g.at.size(); std::vector<std::array<float, 10>> value(cells);   // Position, weight, stress
    pool.each((int)cells, 1024, [&](int c0, int c1) {
        for (int c = c0; c < c1; ++c) {
            V3 m{}; double w = 0; for (int q = 0; q < 8; ++q) { w += g.fill[c][q]; for (int i = 0; i < 3; ++i) m[i] += g.fill[c][q] * (0.25 + 0.5 * (q >> i & 1)); } for (double& v : m) v /= w;
            double b[6][24], e[6]{}; el.strain(m, b); for (int a = 0; a < 8; ++a) for (int i = 0; i < 3; ++i) { const double u = kept->x[(size_t)fine.corner[c][a] * 3 + i]; for (int k = 0; k < 6; ++k) e[k] += b[k][a * 3 + i] * u; }
            auto& v = value[c]; for (int i = 0; i < 3; ++i) v[i] = float(g.at[c][i] + m[i]); v[3] = float(w / 8); for (int k = 0; k < 6; ++k) { double q = 0; for (int i = 0; i < 6; ++i) q += el.C[k][i] * e[i]; v[4 + k] = float(q * in_.stiffness); }
        }
    });
    // The surface in small triangles
    double whole = 0; for (auto& t : in_.triangles) whole += area(t); const double side = std::max(1.5 * std::cbrt(g.h[0] * g.h[1] * g.h[2]), std::sqrt(whole / kSurface * 4));
    std::vector<Tri> tris; for (auto& t : in_.triangles) divide(t, side, [&](const Tri& q) { tris.push_back(q); });
    std::vector<int> where(tris.size() * 3); std::vector<V3> local(where.size()); std::vector<int> field(cells, -1), list;
    for (size_t i = 0; i < where.size(); ++i) { const Tri& t = tris[i / 3]; where[i] = g.find(t[i % 3], local[i]); }
    for (int c : where) if (c >= 0 && field[c] < 0) { field[c] = (int)list.size(); list.push_back(c); }
    std::vector<Field> fields(list.size()); 
    pool.each((int)list.size(), 64, [&](int l0, int l1) {
        for (int i = l0; i < l1; ++i) {
            const int c = list[i]; const auto& at = g.at[c]; double a[4][4]{}, b[6][4]{}; Field& out = fields[i]; const auto& own = value[c]; out.at = {own[0], own[1], own[2]};
            for (int k = -1; k <= 1; ++k) for (int j = -1; j <= 1; ++j) for (int q = -1; q <= 1; ++q) {
                const int x = at[0] + q, y = at[1] + j, z = at[2] + k; if (x < 0 || y < 0 || z < 0 || x >= g.n[0] || y >= g.n[1] || z >= g.n[2]) continue; const int e = g.cell[g.place(x, y, z)]; if (e < 0) continue;
                const auto& v = value[e]; const double p[4] = {1, v[0] - out.at[0], v[1] - out.at[1], v[2] - out.at[2]}, w = v[3] / (1 + p[1] * p[1] + p[2] * p[2] + p[3] * p[3]);
                for (int r0 = 0; r0 < 4; ++r0) { for (int c0 = 0; c0 < 4; ++c0) a[r0][c0] += w * p[r0] * p[c0]; for (int s0 = 0; s0 < 6; ++s0) b[s0][r0] += w * p[r0] * v[4 + s0]; }
            }
            for (int q = 1; q < 4; ++q) a[q][q] += 0.002 * a[0][0];
            for (int p = 0; p < 4; ++p) { const double d = 1 / a[p][p]; for (int q = p; q < 4; ++q) a[p][q] *= d; for (auto& v : b) v[p] *= d; for (int m = 0; m < 4; ++m) if (m != p) { const double k = a[m][p]; for (int q = p; q < 4; ++q) a[m][q] -= k * a[p][q]; for (auto& v : b) v[m] -= k * v[p]; } }
            for (int s0 = 0; s0 < 6; ++s0) for (int q = 0; q < 4; ++q) out.c[s0][q] = (float)b[s0][q];
            // A wall with one layer of cells: use how the stress changes in the cell itself.
            bool single[3]; int layers = 0; for (int q = 0; q < 3; ++q) { auto there = [&](int step) { std::array<int, 3> p = at; p[q] += step; if (p[q] < 0 || p[q] >= g.n[q]) return false; const int e = g.cell[g.place(p[0], p[1], p[2])]; return e >= 0 && value[e][3] > 0.1f; }; single[q] = !there(-1) && !there(1); layers += single[q]; }
            if (layers) { double u[24], slope[3][6]; for (int q = 0; q < 24; ++q) u[q] = kept->x[(size_t)fine.corner[c][q / 3] * 3 + q % 3]; el.bend(g.fill[c], u, slope);
                for (int q = 0; q < 3; ++q) if (single[q]) for (int s0 = 0; s0 < 6; ++s0) { double v = 0; for (int j = 0; j < 6; ++j) v += el.C[s0][j] * slope[q][j]; out.c[s0][q + 1] = float(v * in_.stiffness); } }
        }
    });
    // The thickness below the surface, in cells
    std::vector<std::pair<float, float>> depth(std::min<size_t>(tris.size(), 4000)); const double size = std::cbrt(g.h[0] * g.h[1] * g.h[2]);
    pool.each((int)depth.size(), 64, [&](int i0, int i1) {
        for (int i = i0; i < i1; ++i) {
            const Tri& t = tris[(size_t)i * tris.size() / depth.size()]; const V3 m = cross(sub(t[1], t[0]), sub(t[2], t[0])); const double l = length(m); if (!(l > 0)) { depth[i] = {1e9f, 0.f}; continue; }
            double sum = 0; for (int s0 = 0; s0 < 32; ++s0) {   // Steps of a quarter of a cell, 8 cells at most
                int p[3], e = 0; for (int q = 0; q < 3; ++q) { const double v = ((t[0][q] + t[1][q] + t[2][q]) / 3 - m[q] / l * size * (s0 + 0.5) / 4 - g.low[q]) / g.h[q] * 2; p[q] = (int)std::floor(v / 2); e |= ((int)std::floor(v) & 1) << q; }
                const int c = p[0] < 0 || p[1] < 0 || p[2] < 0 || p[0] >= g.n[0] || p[1] >= g.n[1] || p[2] >= g.n[2] ? -1 : g.cell[g.place(p[0], p[1], p[2])]; const double f = c < 0 ? 0 : g.fill[c][e]; if (f < 0.05 && s0 > 1) break; sum += f / 4; }
            depth[i] = {(float)sum, (float)l};
        }
    });
    std::sort(depth.begin(), depth.end()); double areas = 0, some = 0; for (auto& d : depth) areas += d.second; for (auto& d : depth) { r.wall = d.first; if ((some += d.second) > 0.05 * areas) break; }
    r.surface.resize(tris.size()); std::array<int, 3> back; for (int i = 0; i < 3; ++i) back[axes_[i]] = i;   // Axis of the model -> axis of the grid
    pool.each((int)tris.size(), 1024, [&](int t0, int t1) {
        for (int t = t0; t < t1; ++t) for (int q = 0; q < 3; ++q) {
            Point& p = r.surface[t][q]; const V3& at = tris[t][q]; for (int i = 0; i < 3; ++i) p.at[i] = at[back[i]]; p.stress = {}; p.move = {}; const int c = where[t * 3 + q]; if (c < 0) continue;
            const V3 u = moveAt(*kept, c, local[t * 3 + q]); for (int i = 0; i < 3; ++i) p.move[i] = u[back[i]];
            const Field& k = fields[field[c]]; double d[3]; for (int i = 0; i < 3; ++i) d[i] = (at[i] - g.low[i]) / g.h[i] - k.at[i];
            std::array<double, 6> s0; for (int i = 0; i < 6; ++i) s0[i] = k.c[i][0] + k.c[i][1] * d[0] + k.c[i][2] * d[1] + k.c[i][3] * d[2];
            static const int pair[3][3] = {{0, 3, 5}, {3, 1, 4}, {5, 4, 2}}; for (int i = 0; i < 3; ++i) for (int j = i; j < 3; ++j) p.stress[pair[i][j]] = (float)s0[pair[back[i]][back[j]]];
        }
    });
    for (auto& t : r.surface) for (auto& p : t) { const double m = length(p.move), v = mises(p.stress); if (m > r.move) { r.move = m; r.move_at = p.at; } if (v > r.stress) { r.stress = v; r.stress_at = p.at; } }
    { V3 m; for (int i = 0; i < 3; ++i) m[i] = r.stress_at[axes_[i]];
      each(in_.fixed, [&](const Tri& t) { for (auto& p : t) r.at_fixed |= length(sub(p, m)) < 1.5 * size; }); }
    r.cells = (int)cells; r.size = size; r.bytes = s.bytes() + g.cell.capacity() * 4 + g.fill.capacity() * 32;
    delete kept_; kept_ = kept.release(); r.seconds = std::chrono::duration<double>(Clock::now() - begin).count(); report(1);
    return r;
}
}
