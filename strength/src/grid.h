// SPDX-License-Identifier: LGPL-2.1-or-later
// The regular grid: which part of each cell is in the solid.
#pragma once
#include "pool.h"
#include "strength.h"
#include <cstdint>
namespace occustrength {
struct Grid {
    std::array<int, 3> n{};                         // Cells on each side
    V3 low{}, h{};                                  // The corner, and the size of a cell
    std::vector<int> cell;                          // Place in the grid -> number of the cell, or -1
    std::vector<std::array<int, 3>> at;             // The place of each cell. They are in the sequence of the grid.
    std::vector<std::array<float, 8>> fill;         // How full each eighth of a cell is, 0 to 1
    int place(int i, int j, int k) const { return i + n[0] * (j + n[1] * k); }
    int find(const V3& p, V3& local) const;         // The nearest full cell, and the position in it (0 to 1, or a small distance outside). -1: there is none.
};
Grid makeGrid(const std::vector<std::array<V3, 3>>& tris, int cells, Pool& pool, const std::atomic<bool>* stop);
}
