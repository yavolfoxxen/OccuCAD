// SPDX-License-Identifier: LGPL-2.1-or-later
// Solves the equations of the grid: conjugate gradients, with coarser grids that remove the slow errors (multigrid).
#pragma once
#include "element.h"
#include "grid.h"
#include <memory>
#include <unordered_map>
namespace occustrength {
// One grid. The finest grid has 3 values at each corner: the movement. The coarser grids also have 3 rotations, or a thin wall could not bend in them.
struct Level {
    int d = 3; std::array<int, 3> n{}, f{}; V3 h{}; double turn = 1;   // f: cells of this grid in a cell of the next one. turn: the rotations have this scale.
    int nodes = 0;
    std::vector<std::array<int, 3>> at; std::vector<int> cell;
    std::vector<std::array<int, 8>> corner;      // Cell -> nodes
    std::vector<int> matrix;                     // Cell -> matrix. Equal cells have the same matrix.
    std::vector<float> store;                    // The matrices: 8d x 8d each, only the lower half
    std::vector<int> often; std::vector<float> whole;   // The full form of the matrices that many cells use: it is quicker. often: matrix -> its place in `whole`, or -1
    std::vector<int> slab;                       // The first cell of each layer
    std::vector<float> inverse;                  // For each node: d x d
    std::vector<std::array<int, 8>> parent; std::vector<uint8_t> odd;   // Node -> nodes of the next grid, and which directions are between two of them
    std::vector<int> childStart, child; std::vector<uint8_t> childPart;
    float highest = 1;                           // The largest eigenvalue of inverse * matrix
    std::vector<float> x, b, r, p;
    std::vector<double> factor;                  // Only the last grid: Cholesky
    size_t bytes() const;
};
class Solver {
public:
    Solver(const Grid& g, const Element& e, const std::vector<std::pair<int, Matrix>>& added, Pool& pool, const std::atomic<bool>* stop);
    // Returns the number of steps. `f` and `x`: 3 values for each node of the first level.
    int solve(const std::vector<double>& f, std::vector<double>& x, double tolerance, int most, const std::function<void(double)>& progress);
    const Level& fine() const { return levels_[0]; }
    size_t bytes() const;
    double error = 1;                            // Of the result
private:
    void nodes(Level& l); void finish(Level& l); void coarsen(const Level& a, Level& b);
    void multiply(const Level& l, const float* x, float* y);
    void exact(const double* x, double* y);      // The same for the finest grid, with the accuracy of 64 bits
    void smooth(Level& l, bool zero); void cycle(size_t i); void check() const { if (stop_ && *stop_) throw Stopped(); }
    std::vector<std::pair<int, Matrix>> added_; std::vector<int> plain_;   // The springs, and the matrix of each cell without them
    std::vector<Level> levels_; Pool& pool_; const std::atomic<bool>* stop_;
};
}
