// SPDX-License-Identifier: LGPL-2.1-or-later
// The stiffness of one cell. Each cell has 8 corners, and 9 more values that let it bend correctly.
#pragma once
#include "strength.h"
namespace occustrength {
using Matrix = std::array<double, 576>;   // 24 x 24, symmetric
struct Element {
    V3 h{}; double C[6][6]{};
    double uu[8][576]{}, ua[8][216]{}, aa[8][81]{}, su[8][144]{}, g[8][54]{};   // For each eighth of the cell. su: C B (6 x 24), g: G (6 x 9)
    void make(const V3& size, double poisson);                                 // Young's modulus is 1.
    Matrix stiffness(const std::array<float, 8>& fill) const;
    void bend(const std::array<float, 8>& fill, const double* u, double (*slope)[6]) const;   // How the strain in the cell changes along each axis. u: 24 values
    static void shape(const V3& p, double* n);                                 // p: 0 to 1
    void strain(const V3& p, double (*b)[24]) const;                           // 6 x 24. Strain: XX, YY, ZZ, XY, YZ, ZX
};
}
