// SPDX-License-Identifier: LGPL-2.1-or-later
#include "element.h"
#include <algorithm>
#include <cmath>
#include <cstring>
namespace occustrength {
namespace { constexpr double kEmpty = 0.001; }   // The stiffness of the empty part of a cell. Without it, a corner could be nearly free.

void Element::shape(const V3& p, double* n) { for (int a = 0; a < 8; ++a) n[a] = (a & 1 ? p[0] : 1 - p[0]) * (a & 2 ? p[1] : 1 - p[1]) * (a & 4 ? p[2] : 1 - p[2]); }
void Element::strain(const V3& p, double (*b)[24]) const {
    std::memset(b, 0, sizeof(double) * 144);
    for (int a = 0; a < 8; ++a) {
        double f[3], d[3]; for (int i = 0; i < 3; ++i) { const bool up = a >> i & 1; f[i] = up ? p[i] : 1 - p[i]; d[i] = (up ? 1 : -1) / h[i]; }
        const double x = d[0] * f[1] * f[2], y = f[0] * d[1] * f[2], z = f[0] * f[1] * d[2]; const int c = a * 3;
        b[0][c] = x; b[1][c + 1] = y; b[2][c + 2] = z; b[3][c] = y; b[3][c + 1] = x; b[4][c + 1] = z; b[4][c + 2] = y; b[5][c] = z; b[5][c + 2] = x;
    }
}
void Element::make(const V3& size, double nu) {
    h = size; const double k = 1 / ((1 + nu) * (1 - 2 * nu));
    for (int i = 0; i < 3; ++i) { for (int j = 0; j < 3; ++j) C[i][j] = k * (i == j ? 1 - nu : nu); C[i + 3][i + 3] = 0.5 / (1 + nu); }
    const double w = h[0] * h[1] * h[2] / 64, q = 0.5 / std::sqrt(3.0);
    for (int o = 0; o < 8; ++o) for (int s = 0; s < 8; ++s) {
        V3 p; for (int i = 0; i < 3; ++i) p[i] = ((o >> i & 1) + 0.5 + (s >> i & 1 ? q : -q)) / 2;
        double b[6][24], g6[6][9]{}; strain(p, b);
        static const int shear[3][3] = {{-1, 3, 5}, {3, -1, 4}, {5, 4, -1}};
        for (int dir = 0; dir < 3; ++dir) { const double d = (1 - 2 * p[dir]) * 4 / h[dir]; for (int c = 0; c < 3; ++c) g6[c == dir ? c : shear[c][dir]][dir * 3 + c] = d; }   // The movement 4 t (1 - t) along each direction
        double cb[6][24]{}, cg[6][9]{};
        for (int i = 0; i < 6; ++i) for (int j = 0; j < 6; ++j) if (C[i][j] != 0) { for (int c = 0; c < 24; ++c) cb[i][c] += C[i][j] * b[j][c]; for (int c = 0; c < 9; ++c) cg[i][c] += C[i][j] * g6[j][c]; }
        for (int i = 0; i < 6; ++i) {
            for (int r = 0; r < 24; ++r) { if (b[i][r] != 0) { for (int c = 0; c < 24; ++c) uu[o][r * 24 + c] += w * b[i][r] * cb[i][c]; for (int c = 0; c < 9; ++c) ua[o][r * 9 + c] += w * b[i][r] * cg[i][c]; } su[o][i * 24 + r] += w * cb[i][r]; }
            for (int r = 0; r < 9; ++r) { for (int c = 0; c < 9; ++c) aa[o][r * 9 + c] += w * g6[i][r] * cg[i][c]; g[o][i * 9 + r] += w * g6[i][r]; }
        }
    }
}
void Element::bend(const std::array<float, 8>& fill, const double* u, double (*slope)[6]) const {
    double a[81]{}, v[9]{}, s[6]{}, mean[54]{}, all = 0;
    for (int o = 0; o < 8; ++o) {
        const double f = std::max<double>(fill[o], kEmpty); all += f;
        for (int r = 0; r < 24; ++r) for (int c = 0; c < 9; ++c) v[c] -= f * ua[o][r * 9 + c] * u[r];
        for (int i = 0; i < 81; ++i) a[i] += f * aa[o][i];
        for (int i = 0; i < 6; ++i) for (int r = 0; r < 24; ++r) s[i] += f * su[o][i * 24 + r] * u[r];
        for (int i = 0; i < 54; ++i) mean[i] += f * g[o][i];
    }
    const double volume = all * h[0] * h[1] * h[2] / 8; for (double& m : mean) m /= volume;
    for (int i = 0; i < 6; ++i) for (int c = 0; c < 9; ++c) { v[c] += s[i] * mean[i * 9 + c]; for (int j = 0; j < 6; ++j) for (int r = 0; r < 9; ++r) a[r * 9 + c] -= volume * mean[i * 9 + r] * C[i][j] * mean[j * 9 + c]; }
    for (int p = 0; p < 9; ++p) { const double d = 1 / a[p * 10]; for (int q = p; q < 9; ++q) a[p * 9 + q] *= d; v[p] *= d; for (int m = 0; m < 9; ++m) if (m != p) { const double k = a[m * 9 + p]; for (int q = p; q < 9; ++q) a[m * 9 + q] -= k * a[p * 9 + q]; v[m] -= k * v[p]; } }
    static const int shear[3][3] = {{-1, 3, 5}, {3, -1, 4}, {5, 4, -1}};
    for (int dir = 0; dir < 3; ++dir) {
        V3 p{0.5, 0.5, 0.5}; double b0[6][24], b1[6][24]; p[dir] = 0; strain(p, b0); p[dir] = 1; strain(p, b1);
        for (int i = 0; i < 6; ++i) { slope[dir][i] = 0; for (int c = 0; c < 24; ++c) slope[dir][i] += (b1[i][c] - b0[i][c]) * u[c]; }
        for (int c = 0; c < 3; ++c) slope[dir][c == dir ? c : shear[c][dir]] -= 8 / h[dir] * v[dir * 3 + c];
    }
}
Matrix Element::stiffness(const std::array<float, 8>& fill) const {
    Matrix m{}; double a[81]{}, x[216]{}, s[144]{}, mean[54]{}, all = 0;
    for (int o = 0; o < 8; ++o) {
        const double f = std::max<double>(fill[o], kEmpty); all += f;
        for (int i = 0; i < 576; ++i) m[i] += f * uu[o][i];
        for (int i = 0; i < 216; ++i) x[i] += f * ua[o][i];
        for (int i = 0; i < 81; ++i) a[i] += f * aa[o][i];
        for (int i = 0; i < 144; ++i) s[i] += f * su[o][i];
        for (int i = 0; i < 54; ++i) mean[i] += f * g[o][i];
    }
    const double volume = all * h[0] * h[1] * h[2] / 8; for (double& v : mean) v /= volume;
    // The mean of the added strains must be zero. Then a constant stress is exact, also in a cell that is not full.
    double cm[54]{}; for (int i = 0; i < 6; ++i) for (int j = 0; j < 6; ++j) if (C[i][j] != 0) for (int c = 0; c < 9; ++c) cm[i * 9 + c] += C[i][j] * mean[j * 9 + c];
    for (int i = 0; i < 6; ++i) { for (int r = 0; r < 24; ++r) for (int c = 0; c < 9; ++c) x[r * 9 + c] -= s[i * 24 + r] * mean[i * 9 + c]; for (int r = 0; r < 9; ++r) for (int c = 0; c < 9; ++c) a[r * 9 + c] -= volume * mean[i * 9 + r] * cm[i * 9 + c]; }
    // m -= x a^-1 x^T, with a = L L^T
    double most = 0; for (int i = 0; i < 9; ++i) most = std::max(most, a[i * 10]); for (int i = 0; i < 9; ++i) a[i * 10] += 1e-9 * most;
    for (int i = 0; i < 9; ++i) for (int j = 0; j <= i; ++j) { double v = a[i * 9 + j]; for (int k = 0; k < j; ++k) v -= a[i * 9 + k] * a[j * 9 + k]; a[i * 9 + j] = i == j ? std::sqrt(std::max(v, 1e-12 * most)) : v / a[j * 10]; }
    for (int r = 0; r < 24; ++r) { double* y = x + r * 9; for (int i = 0; i < 9; ++i) { for (int k = 0; k < i; ++k) y[i] -= a[i * 9 + k] * y[k]; y[i] /= a[i * 10]; } }
    for (int r = 0; r < 24; ++r) for (int c = 0; c < 24; ++c) { double v = 0; for (int i = 0; i < 9; ++i) v += x[r * 9 + i] * x[c * 9 + i]; m[r * 24 + c] -= v; }
    return m;
}
}
