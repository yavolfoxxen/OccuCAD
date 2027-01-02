// SPDX-License-Identifier: LGPL-2.1-or-later
#include "solver.h"
#include <algorithm>
#include <cmath>
#include <cstring>
namespace occustrength {
namespace {
constexpr int kSmooth = 2;      // Steps of the smoother before and after each coarser grid
constexpr int kLast = 150;      // The last grid has this number of nodes or less. Its equations are solved directly.
constexpr int kPart = 4096;

// The matrices are symmetric, so only the lower half is in the memory: blocks of 4 columns, from the diagonal down.
constexpr int packed(int n) { return n * (n + 4) / 2; }
template <class T> void pack(const T* full, int n, float* out) { for (int j = 0; j < n; j += 4) for (int c = j; c < j + 4; ++c) for (int i = j; i < n; ++i) *out++ = (float)full[c * n + i]; }
void unpack(const float* in, int n, float* full) { for (int j = 0; j < n; j += 4) for (int c = j; c < j + 4; ++c) for (int i = j; i < n; ++i) full[c * n + i] = full[i * n + c] = *in++; }
template <int N> inline void applyWhole(const float* __restrict m, const float* __restrict u, float* __restrict y) {
    for (int i = 0; i < N; ++i) y[i] = 0;
    for (int j = 0; j < N; j += 4) {
        const float a = u[j], b = u[j + 1], c = u[j + 2], d = u[j + 3], *p = m + j * N, *q = p + N, *r = q + N, *s = r + N;
        for (int i = 0; i < N; ++i) y[i] += p[i] * a + q[i] * b + r[i] * c + s[i] * d;
    }
}
template <int N> inline void apply(const float* __restrict m, const float* __restrict u, float* __restrict y) {
    for (int i = 0; i < N; ++i) y[i] = 0;
    for (int j = 0; j < N; j += 4) {
        const float a = u[j], b = u[j + 1], c = u[j + 2], d = u[j + 3]; const int n = N - j; const float *p = m, *q = p + n, *r = q + n, *s = r + n; m = s + n;
        float *z = y + j; const float* x = u + j; for (int i = 0; i < 4; ++i) z[i] += p[i] * a + q[i] * b + r[i] * c + s[i] * d;
        float e = 0, f = 0, g = 0, h = 0;
#pragma omp simd reduction(+ : e, f, g, h)
        for (int i = 4; i < n; ++i) { const float v = x[i]; z[i] += p[i] * a + q[i] * b + r[i] * c + s[i] * d; e += p[i] * v; f += q[i] * v; g += r[i] * v; h += s[i] * v; }
        z[0] += e; z[1] += f; z[2] += g; z[3] += h;
    }
}
template <int N> inline void apply(const Level& l, int matrix, const float* u, float* y) { const int w = l.often[matrix]; if (w >= 0) applyWhole<N>(&l.whole[(size_t)w * N * N], u, y); else apply<N>(&l.store[(size_t)matrix * packed(N)], u, y); }
// The part of a node that comes from the corner `a` of the coarser cell. o: the vector from this corner to the node.
struct Link { float w; float o[3]; };
Link link(const Level& l, int odd, int a) {
    Link k{1, {0, 0, 0}};
    for (int i = 0; i < 3; ++i) { const bool up = a >> i & 1, mid = odd >> i & 1; if (mid) { k.w *= 0.5f; k.o[i] = float(up ? -l.h[i] : l.h[i]); } else if (up) k.w = 0; }
    return k;
}
}
size_t Level::bytes() const { return (store.capacity() + whole.capacity() + often.capacity()) * 4 + cell.capacity() * 4 + at.capacity() * 12 + corner.capacity() * 32 + matrix.capacity() * 4 + inverse.capacity() * 4 + parent.capacity() * 32 + child.capacity() * 5 + (x.capacity() + b.capacity() + r.capacity() + p.capacity()) * 4 + factor.capacity() * 8; }
size_t Solver::bytes() const { size_t s = 0; for (auto& l : levels_) s += l.bytes(); return s; }

void Solver::nodes(Level& l) {
    const int a = l.n[0] + 1, b = l.n[1] + 1, c = l.n[2] + 1; std::vector<int> number((size_t)a * b * c, -1);
    l.corner.resize(l.at.size()); l.slab.assign(1, 0);
    for (size_t e = 0; e < l.at.size(); ++e) { if (e && l.at[e][2] != l.at[e - 1][2]) l.slab.push_back((int)e); for (int q = 0; q < 8; ++q) number[l.at[e][0] + (q & 1) + (size_t)a * (l.at[e][1] + (q >> 1 & 1) + (size_t)b * (l.at[e][2] + (q >> 2)))] = 0; }
    l.slab.push_back((int)l.at.size()); l.nodes = 0; for (int& v : number) if (v == 0) v = l.nodes++;
    for (size_t e = 0; e < l.at.size(); ++e) for (int q = 0; q < 8; ++q) l.corner[e][q] = number[l.at[e][0] + (q & 1) + (size_t)a * (l.at[e][1] + (q >> 1 & 1) + (size_t)b * (l.at[e][2] + (q >> 2)))];
}

void Solver::multiply(const Level& l, const float* x, float* y) {
    const int d = l.d;
    pool_.each(l.nodes, kPart, [&](int a, int b) { std::fill(y + (size_t)a * d, y + (size_t)b * d, 0.f); });
    const int slabs = (int)l.slab.size() - 1;
    for (int color = 0; color < 2; ++color)   // Two layers of the same color have no common node.
        pool_.each((slabs + 1 - color) / 2, 1, [&](int s0, int s1) {
            float u[48], v[48];
            for (int s = s0; s < s1; ++s) for (int e = l.slab[2 * s + color]; e < l.slab[2 * s + color + 1]; ++e) {
                const auto& c = l.corner[e];
                if (d == 3) { for (int q = 0; q < 8; ++q) for (int i = 0; i < 3; ++i) u[q * 3 + i] = x[(size_t)c[q] * 3 + i]; apply<24>(l, l.matrix[e], u, v); for (int q = 0; q < 8; ++q) for (int i = 0; i < 3; ++i) y[(size_t)c[q] * 3 + i] += v[q * 3 + i]; }
                else { for (int q = 0; q < 8; ++q) for (int i = 0; i < 6; ++i) u[q * 6 + i] = x[(size_t)c[q] * 6 + i]; apply<48>(l, l.matrix[e], u, v); for (int q = 0; q < 8; ++q) for (int i = 0; i < 6; ++i) y[(size_t)c[q] * 6 + i] += v[q * 6 + i]; }
            }
        });
}

// The matrices have 32 bits. Their rounding errors are as springs to the ground, and a thin part would then be much too stiff.
// Thus this function first removes the movement and the rotation of the full cell, and then the sum of the forces and moments. They must have no effect.
void Solver::exact(const double* x, double* y) {
    const Level& l = levels_[0]; std::fill(y, y + (size_t)l.nodes * 3, 0.0); const int slabs = (int)l.slab.size() - 1;
    const double a = l.h[0] / 2, b = l.h[1] / 2, c = l.h[2] / 2, rx = 1 / (8 * (b * b + c * c)), ry = 1 / (8 * (a * a + c * c)), rz = 1 / (8 * (a * a + b * b));
    auto clean = [&](double* u) {
        double m[3]{}, t[3]{};
        for (int q = 0; q < 8; ++q) { const double *v = u + q * 3, px = q & 1 ? a : -a, py = q & 2 ? b : -b, pz = q & 4 ? c : -c; m[0] += v[0]; m[1] += v[1]; m[2] += v[2]; t[0] += py * v[2] - pz * v[1]; t[1] += pz * v[0] - px * v[2]; t[2] += px * v[1] - py * v[0]; }
        for (double& v : m) v /= 8; t[0] *= rx; t[1] *= ry; t[2] *= rz;
        for (int q = 0; q < 8; ++q) { double *v = u + q * 3; const double px = q & 1 ? a : -a, py = q & 2 ? b : -b, pz = q & 4 ? c : -c; v[0] -= m[0] + t[1] * pz - t[2] * py; v[1] -= m[1] + t[2] * px - t[0] * pz; v[2] -= m[2] + t[0] * py - t[1] * px; }
    };
    for (int color = 0; color < 2; ++color)
        pool_.each((slabs + 1 - color) / 2, 1, [&](int s0, int s1) {
            double u[24], v[24]; float uf[24], vf[24];
            for (int s = s0; s < s1; ++s) for (int e = l.slab[2 * s + color]; e < l.slab[2 * s + color + 1]; ++e) {
                const auto& n = l.corner[e]; for (int q = 0; q < 8; ++q) for (int i = 0; i < 3; ++i) u[q * 3 + i] = x[(size_t)n[q] * 3 + i];
                clean(u); double top = 0; for (double w : u) top = std::max(top, std::abs(w)); if (!(top > 0)) continue;
                for (int i = 0; i < 24; ++i) uf[i] = float(u[i] / top); apply<24>(l, plain_[e], uf, vf); for (int i = 0; i < 24; ++i) v[i] = vf[i] * top; clean(v);
                for (int q = 0; q < 8; ++q) for (int i = 0; i < 3; ++i) y[(size_t)n[q] * 3 + i] += v[q * 3 + i];
            }
        });
    for (auto& [e, m] : added_) { const auto& n = l.corner[e]; for (int r = 0; r < 24; ++r) { double v = 0; for (int q = 0; q < 24; ++q) v += m[r * 24 + q] * x[(size_t)n[q / 3] * 3 + q % 3]; y[(size_t)n[r / 3] * 3 + r % 3] += v; } }
}

// The inverse at each node, and the largest eigenvalue for the smoother
void Solver::finish(Level& l) {
    const int d = l.d, size = d * 8; std::vector<double> block((size_t)l.nodes * d * d, 0.0);
    { std::vector<int> uses(l.store.size() / packed(size), 0); for (int m : l.matrix) ++uses[m]; l.often.assign(uses.size(), -1); int n = 0; for (size_t i = 0; i < uses.size(); ++i) if (uses[i] >= 16) l.often[i] = n++;
      l.whole.resize((size_t)n * size * size); for (size_t i = 0; i < uses.size(); ++i) if (l.often[i] >= 0) unpack(&l.store[i * packed(size)], size, &l.whole[(size_t)l.often[i] * size * size]); }
    int place[48][6]; { int p = 0; for (int j = 0; j < size; j += 4) for (int c = j; c < j + 4; ++c) for (int i = j; i < size; ++i, ++p) if (i / d == c / d) { place[i][c % d] = p; place[c][i % d] = p; } }   // Where the blocks of the corners are
    for (size_t e = 0; e < l.corner.size(); ++e) { const float* m = l.store.data() + (size_t)l.matrix[e] * packed(size); for (int q = 0; q < 8; ++q) { double* b = &block[(size_t)l.corner[e][q] * d * d]; for (int i = 0; i < d; ++i) for (int j = 0; j < d; ++j) b[i * d + j] += m[place[q * d + i][j]]; } }
    l.inverse.resize(block.size());
    pool_.each(l.nodes, kPart, [&](int n0, int n1) {
        for (int n = n0; n < n1; ++n) {
            double a[36], inv[36]{}; std::copy_n(&block[(size_t)n * d * d], d * d, a); double t = 0; for (int i = 0; i < d; ++i) { t = std::max(t, a[i * (d + 1)]); inv[i * (d + 1)] = 1; } for (int i = 0; i < d; ++i) a[i * (d + 1)] += 1e-6 * t;
            for (int i = 0; i < d; ++i) { const double p = 1 / a[i * (d + 1)]; for (int j = 0; j < d; ++j) { a[i * d + j] *= p; inv[i * d + j] *= p; } for (int k = 0; k < d; ++k) if (k != i) { const double f = a[k * d + i]; for (int j = 0; j < d; ++j) { a[k * d + j] -= f * a[i * d + j]; inv[k * d + j] -= f * inv[i * d + j]; } } }
            for (int i = 0; i < d * d; ++i) l.inverse[(size_t)n * d * d + i] = (float)inv[i];
        }
    });
    const size_t m = (size_t)l.nodes * d; l.x.resize(m); l.b.resize(m); l.r.resize(m); l.p.resize(m);
    unsigned seed = 1; for (float& v : l.x) { seed = seed * 1664525u + 1013904223u; v = float(seed >> 16) / 32768.f - 1; }
    double high = 1;
    for (int k = 0; k < 7; ++k) {
        multiply(l, l.x.data(), l.r.data()); double top = 0;
        for (int n = 0; n < l.nodes; ++n) for (int i = 0; i < d; ++i) { float v = 0; for (int j = 0; j < d; ++j) v += l.inverse[(size_t)n * d * d + i * d + j] * l.r[(size_t)n * d + j]; l.x[(size_t)n * d + i] = v; top += double(v) * v; }
        top = std::sqrt(top); if (!(top > 0)) break; high = top; const float q = float(1 / top); for (float& v : l.x) v *= q;
    }
    l.highest = float(high * 1.2);
}

// Each cell of the next grid contains 1, 2, 4 or 8 cells. Its matrix is exactly the sum of their matrices.
void Solver::coarsen(const Level& a, Level& b) {
    b.d = 6; b.turn = 1; for (int i = 0; i < 3; ++i) { b.n[i] = (a.n[i] + a.f[i] - 1) / a.f[i]; b.h[i] = a.h[i] * a.f[i]; } b.turn = (b.h[0] + b.h[1] + b.h[2]) / 3;
    b.cell.assign((size_t)b.n[0] * b.n[1] * b.n[2], -1);
    auto place = [&](const std::array<int, 3>& p) { return p[0] / a.f[0] + (size_t)b.n[0] * (p[1] / a.f[1] + (size_t)b.n[1] * (p[2] / a.f[2])); };
    for (auto& p : a.at) b.cell[place(p)] = 0;
    for (int k = 0, q = 0; k < b.n[2]; ++k) for (int j = 0; j < b.n[1]; ++j) for (int i = 0; i < b.n[0]; ++i, ++q) if (b.cell[q] == 0) { b.cell[q] = (int)b.at.size(); b.at.push_back({i, j, k}); }
    nodes(b);
    std::vector<std::array<int, 8>> parts(b.at.size()); for (auto& p : parts) p.fill(-1);
    for (size_t e = 0; e < a.at.size(); ++e) { int q = 0; for (int i = 0; i < 3; ++i) q |= (a.at[e][i] % a.f[i]) << i; parts[b.cell[place(a.at[e])]][q] = a.matrix[e]; }
    struct Hash { size_t operator()(const std::array<int, 8>& k) const { size_t h = 0; for (int v : k) h = (h ^ (unsigned)v) * 0x9E3779B97F4A7C15ull + (h >> 29); return h; } };
    std::unordered_map<std::array<int, 8>, int, Hash> known; std::vector<std::array<int, 8>> unique; b.matrix.resize(parts.size());
    for (size_t e = 0; e < parts.size(); ++e) { auto [it, added] = known.try_emplace(parts[e], (int)unique.size()); if (added) unique.push_back(parts[e]); b.matrix[e] = it->second; }
    b.store.assign(unique.size() * packed(48), 0.f);
    // For each part: which values of the coarse cell move each value of the fine cell
    struct Term { int c; float v; }; const int d = a.d, size = d * 8; std::vector<std::vector<Term>> terms(8 * 48);
    for (int part = 0; part < 8; ++part) for (int q = 0; q < 8; ++q) {
        bool real = true; V3 t; for (int i = 0; i < 3; ++i) { const int o = part >> i & 1; if (o >= a.f[i]) real = false; t[i] = (o + (q >> i & 1)) / double(a.f[i]); } if (!real) continue;
        double w[8]; Element::shape(t, w);
        for (int c = 0; c < 8; ++c) if (w[c] != 0) {
            double o[3]; for (int i = 0; i < 3; ++i) o[i] = (t[i] - (c >> i & 1)) * b.h[i] / b.turn;
            auto add = [&](int row, int col, double v) { if (v != 0) terms[part * 48 + q * d + row].push_back({c * 6 + col, (float)v}); };
            for (int i = 0; i < 3; ++i) { const int j = (i + 1) % 3, k = (i + 2) % 3; add(i, i, w[c]); add(i, 3 + j, w[c] * o[k]); add(i, 3 + k, -w[c] * o[j]); if (d == 6) add(3 + i, 3 + i, w[c] * a.turn / b.turn); }
        }
    }
    pool_.each((int)unique.size(), 16, [&](int u0, int u1) {
        std::vector<float> t((size_t)size * 48), full((size_t)size * size), out(48 * 48);
        for (int u = u0; u < u1; ++u) {
            if (stop_ && *stop_) return;
            std::fill(out.begin(), out.end(), 0.f);
            for (int part = 0; part < 8; ++part) if (unique[u][part] >= 0) {
                unpack(a.store.data() + (size_t)unique[u][part] * packed(size), size, full.data()); const float* m = full.data(); std::fill(t.begin(), t.end(), 0.f);
                // t = (m P)^T, then out += P^T t^T
                for (int r = 0; r < size; ++r) for (auto& k : terms[part * 48 + r]) { float* y = &t[(size_t)k.c * size]; const float* x = m + r * size; for (int i = 0; i < size; ++i) y[i] += k.v * x[i]; }
                for (int c = 0; c < 48; ++c) { const float* y = &t[(size_t)c * size]; float* z = &out[(size_t)c * 48]; for (int r = 0; r < size; ++r) for (auto& k : terms[part * 48 + r]) z[k.c] += k.v * y[r]; }
            }
            pack(out.data(), 48, &b.store[(size_t)u * packed(48)]);
        }
    });
}

Solver::Solver(const Grid& g, const Element& e, const std::vector<std::pair<int, Matrix>>& added, Pool& pool, const std::atomic<bool>* stop) : added_(added), pool_(pool), stop_(stop) {
    levels_.reserve(24); levels_.emplace_back(); Level& l = levels_[0];
    l.n = g.n; l.h = g.h; l.at = g.at; nodes(l); l.matrix.resize(g.at.size());
    // Equal cells have one matrix. The fill has 64 steps, so more cells are equal.
    std::unordered_map<uint64_t, int> known; std::vector<std::array<float, 8>> unique;
    for (size_t i = 0; i < g.at.size(); ++i) {
        uint64_t key = 0; std::array<float, 8> f; for (int o = 0; o < 8; ++o) { const int v = (int)std::lround(g.fill[i][o] * 64); key = key << 8 | (unsigned)v; f[o] = v / 64.f; }
        auto [it, fresh] = known.try_emplace(key, (int)unique.size()); if (fresh) unique.push_back(f); l.matrix[i] = it->second;
    }
    l.store.resize((unique.size() + added.size()) * packed(24));
    pool_.each((int)unique.size(), 64, [&](int a, int b) { for (int i = a; i < b; ++i) { const Matrix m = e.stiffness(unique[i]); pack(m.data(), 24, &l.store[(size_t)i * packed(24)]); } });
    int next = (int)unique.size(); plain_ = l.matrix;
    for (auto& [c, m] : added) { float* to = &l.store[(size_t)next * packed(24)]; pack(m.data(), 24, to); const float* own = &l.store[(size_t)l.matrix[c] * packed(24)]; for (int i = 0; i < packed(24); ++i) to[i] += own[i]; l.matrix[c] = next++; }
    check(); finish(l);
    while (levels_.back().nodes > kLast) {
        Level& a = levels_.back(); bool more = false; const double least = std::min({a.n[0] > 1 ? a.h[0] : 1e30, a.n[1] > 1 ? a.h[1] : 1e30, a.n[2] > 1 ? a.h[2] : 1e30});
        for (int i = 0; i < 3; ++i) { a.f[i] = a.n[i] > 1 && a.h[i] < 1.9 * least ? 2 : 1; more |= a.f[i] == 2; }
        if (!more) break;
        levels_.emplace_back(); Level& b = levels_.back(); coarsen(a, b); check(); finish(b); check();
        // The links between the nodes
        a.parent.assign(a.nodes, {}); a.odd.assign(a.nodes, 255);
        for (size_t c = 0; c < a.at.size(); ++c) for (int q = 0; q < 8; ++q) {
            const int n = a.corner[c][q]; if (a.odd[n] != 255) continue;
            int odd = 0; for (int i = 0; i < 3; ++i) if ((a.at[c][i] + (q >> i & 1)) % a.f[i]) odd |= 1 << i;
            std::array<int, 3> p; for (int i = 0; i < 3; ++i) p[i] = a.at[c][i] / a.f[i];
            const auto& big = b.corner[b.cell[p[0] + (size_t)b.n[0] * (p[1] + (size_t)b.n[1] * p[2])]]; a.parent[n].fill(-1); a.odd[n] = (uint8_t)odd;
            for (int v = 0; v < 8; ++v) { if (v & ~odd) continue; int k = 0; for (int i = 0; i < 3; ++i) { const int x = a.at[c][i] + (q >> i & 1); k |= (odd >> i & 1 ? v >> i & 1 : x / a.f[i] - p[i]) << i; } a.parent[n][v] = big[k]; }
        }
        a.childStart.assign(b.nodes + 1, 0); for (auto& p : a.parent) for (int v : p) if (v >= 0) ++a.childStart[v + 1];
        for (int i = 0; i < b.nodes; ++i) a.childStart[i + 1] += a.childStart[i];
        a.child.resize(a.childStart.back()); a.childPart.resize(a.child.size()); auto at = a.childStart;
        for (int n = 0; n < a.nodes; ++n) for (int v = 0; v < 8; ++v) if (a.parent[n][v] >= 0) { int& k = at[a.parent[n][v]]; a.childPart[k] = (uint8_t)v; a.child[k++] = n; }
    }
    Level& z = levels_.back(); const int n = z.nodes * z.d, s = z.d * 8; z.factor.assign((size_t)n * n, 0.0); std::vector<float> full((size_t)s * s);
    for (size_t c = 0; c < z.corner.size(); ++c) { unpack(z.store.data() + (size_t)z.matrix[c] * packed(s), s, full.data()); const float* m = full.data(); for (int i = 0; i < s; ++i) for (int j = 0; j < s; ++j) z.factor[(size_t)(z.corner[c][i / z.d] * z.d + i % z.d) * n + z.corner[c][j / z.d] * z.d + j % z.d] += m[i * s + j]; }
    double* m = z.factor.data();
    for (int i = 0; i < n; ++i) { m[(size_t)i * n + i] *= 1 + 1e-6; const double own = m[(size_t)i * n + i]; for (int j = 0; j <= i; ++j) { double v = m[(size_t)i * n + j]; for (int k = 0; k < j; ++k) v -= m[(size_t)i * n + k] * m[(size_t)j * n + k]; m[(size_t)i * n + j] = i == j ? std::sqrt(std::max(v, 1e-7 * own + 1e-300)) : v / m[(size_t)j * n + j]; } }
}

// Chebyshev steps: they remove the errors between highest / 6 and highest. Result: l.x
void Solver::smooth(Level& l, bool zero) {
    const float top = l.highest, low = top / 6, mid = (top + low) / 2, half = (top - low) / 2, sigma = mid / half; float rho = 1 / sigma; const int d = l.d;
    for (int k = 0; k < kSmooth; ++k) {
        check();   // A stop must be quick: the display waits for the end of the thread before a new start.
        if (!(zero && k == 0)) multiply(l, l.x.data(), l.r.data());
        const float next = k ? 1 / (2 * sigma - rho) : 0, c1 = k ? next * rho : 0, c2 = k ? 2 * next / half : 1 / mid; if (k) rho = next;
        pool_.each(l.nodes, kPart, [&](int a, int b) {
            for (int n = a; n < b; ++n) {
                const float* inv = &l.inverse[(size_t)n * d * d]; const size_t o = (size_t)n * d; float q[6]; for (int i = 0; i < d; ++i) q[i] = zero && k == 0 ? l.b[o + i] : l.b[o + i] - l.r[o + i];
                for (int i = 0; i < d; ++i) { float v = 0; for (int j = 0; j < d; ++j) v += inv[i * d + j] * q[j]; l.p[o + i] = (k ? c1 * l.p[o + i] : 0.f) + c2 * v; }
                for (int i = 0; i < d; ++i) l.x[o + i] = (zero && k == 0 ? 0.f : l.x[o + i]) + l.p[o + i];
            }
        });
    }
}

void Solver::cycle(size_t i) {
    Level& l = levels_[i]; const int d = l.d;
    if (i + 1 == levels_.size()) {
        const int n = l.nodes * d; const double* m = l.factor.data(); std::vector<double> y(n);
        for (int r = 0; r < n; ++r) { double v = l.b[r]; for (int k = 0; k < r; ++k) v -= m[(size_t)r * n + k] * y[k]; y[r] = v / m[(size_t)r * n + r]; }
        for (int r = n - 1; r >= 0; --r) { y[r] /= m[(size_t)r * n + r]; for (int k = 0; k < r; ++k) y[k] -= m[(size_t)r * n + k] * y[r]; l.x[r] = (float)y[r]; }
        return;
    }
    smooth(l, true); multiply(l, l.x.data(), l.r.data());
    Level& c = levels_[i + 1]; const float back = float(1 / c.turn), turn = float(l.turn / c.turn); Link links[64]; for (int o = 0; o < 8; ++o) for (int v = 0; v < 8; ++v) links[o * 8 + v] = link(l, o, v);
    pool_.each(c.nodes, kPart / 4, [&](int a, int b) {
        for (int n = a; n < b; ++n) {
            float s[6]{};
            for (int q = l.childStart[n]; q < l.childStart[n + 1]; ++q) {
                const int m = l.child[q]; const Link& k = links[l.odd[m] * 8 + l.childPart[q]]; const size_t o = (size_t)m * d; float e[3]; for (int i = 0; i < 3; ++i) { e[i] = k.w * (l.b[o + i] - l.r[o + i]); s[i] += e[i]; }
                s[3] += back * (k.o[1] * e[2] - k.o[2] * e[1]); s[4] += back * (k.o[2] * e[0] - k.o[0] * e[2]); s[5] += back * (k.o[0] * e[1] - k.o[1] * e[0]);
                if (d == 6) for (int i = 3; i < 6; ++i) s[i] += k.w * turn * (l.b[o + i] - l.r[o + i]);
            }
            std::copy_n(s, 6, &c.b[(size_t)n * 6]);
        }
    });
    cycle(i + 1);
    pool_.each(l.nodes, kPart, [&](int a, int b) {
        for (int n = a; n < b; ++n) {
            float* x = &l.x[(size_t)n * d];
            for (int v = 0; v < 8; ++v) { const int p = l.parent[n][v]; if (p < 0) continue; const Link& k = links[l.odd[n] * 8 + v]; const float *u = &c.x[(size_t)p * 6], *t = u + 3;
                x[0] += k.w * (u[0] + back * (t[1] * k.o[2] - t[2] * k.o[1])); x[1] += k.w * (u[1] + back * (t[2] * k.o[0] - t[0] * k.o[2])); x[2] += k.w * (u[2] + back * (t[0] * k.o[1] - t[1] * k.o[0]));
                if (d == 6) for (int i = 0; i < 3; ++i) x[3 + i] += k.w * turn * t[i]; }
        }
    });
    smooth(l, false);
}

int Solver::solve(const std::vector<double>& f, std::vector<double>& x, double tolerance, int most, const std::function<void(double)>& progress) {
    Level& l = levels_[0]; const int n = l.nodes * 3; std::vector<double> r(n), p(n), q(n);
    auto dot = [&](auto&& get) { std::vector<double> part(n / kPart + 1, 0.0); pool_.each(n, kPart, [&](int a, int b) { for (int s = a; s < b; s += kPart) { double v = 0; for (int i = s; i < std::min(b, s + kPart); ++i) v += get(i); part[s / kPart] = v; } }); double v = 0; for (double w : part) v += w; return v; };
    double size = 0; for (double v : f) size = std::max(size, std::abs(v)); if (!(size > 0)) { x.assign(n, 0); error = 0; return 0; }
    auto precondition = [&](const std::vector<double>& v) { double top = 0; for (double w : v) top = std::max(top, std::abs(w)); if (!(top > 0)) top = 1; for (int i = 0; i < n; ++i) l.b[i] = float(v[i] / top); cycle(0); return top; };
    double top = precondition(f); const double whole = top * dot([&](int i) { return f[i] * l.x[i]; });
    if (x.size() != (size_t)n) { x.assign(n, 0); r = f; } else { exact(x.data(), q.data()); for (int i = 0; i < n; ++i) r[i] = f[i] - q[i]; top = precondition(r); }
    for (int i = 0; i < n; ++i) p[i] = top * l.x[i];
    double rz = dot([&](int i) { return r[i] * p[i]; }); int step = 0;
    for (; step < most; ++step) {
        error = std::sqrt(std::max(0.0, rz / whole)); if (!(error > tolerance)) break;
        check(); if (progress) progress(error);
        exact(p.data(), q.data()); const double pq = dot([&](int i) { return p[i] * q[i]; }); if (!(pq > 0)) break; const double a = rz / pq;
        pool_.each(n, kPart, [&](int s, int e) { for (int i = s; i < e; ++i) { x[i] += a * p[i]; r[i] -= a * q[i]; } });
        top = precondition(r); const double now = top * dot([&](int i) { return r[i] * l.x[i]; });
        const double cross = -a * top * dot([&](int i) { return q[i] * l.x[i]; });   // The flexible form: the coarser grids have rounding errors.
        const double beta = std::max(0.0, cross / rz); rz = now; pool_.each(n, kPart, [&](int s, int e) { for (int i = s; i < e; ++i) p[i] = top * l.x[i] + beta * p[i]; });
    }
    return step;
}
}
