// SPDX-License-Identifier: LGPL-2.1-or-later
// Linear static strength calculation of one solid. The solid is divided into a regular grid of cells, so no difficult mesh is necessary.
// Units: mm, N and MPa. docs/DESIGN.md, "Strength calculation", has the method.
#pragma once
#include <array>
#include <atomic>
#include <functional>
#include <stdexcept>
#include <string>
#include <vector>
namespace occustrength {
using V3 = std::array<double, 3>;
struct Error : std::runtime_error { using runtime_error::runtime_error; };
struct Stopped {};

using Triangles = std::vector<std::array<V3, 3>>;
struct Load { Triangles at; V3 force; };                      // The force in N. It is equal on all parts of these triangles.
struct Input {
    Triangles triangles;                                      // The closed surface. The corners go counterclockwise when you look from the outside.
    Triangles fixed;                                          // The faces that cannot move
    std::vector<Load> loads;
    double stiffness = 2000, poisson = 0.35;                  // Young's modulus in MPa, and Poisson's ratio
};
struct Point { V3 at, move; std::array<float, 6> stress; };   // Stress: XX, YY, ZZ, XY, YZ, ZX in MPa
struct Result {
    std::vector<std::array<Point, 3>> surface;
    double move = 0;                                          // The largest movement in mm
    double stress = 0;                                        // The largest von Mises stress in MPa
    V3 move_at{}, stress_at{};
    int cells = 0, steps = 0;                                 // steps: of the solver
    double size = 0;                                          // The size of a cell in mm
    double seconds = 0;
    size_t bytes = 0;                                         // The memory of the solver
    double wall = 0;                                          // The thickness of the thin walls in cells: 5 % of the surface has a thinner wall. Less than 3: the result is not exact.
    bool at_fixed = false;                                    // The largest stress is at the edge of a fixed face. There, it increases with a finer grid.
};
struct Options {
    int cells = 4000;                                         // The number of cells to use, approximately
    int threads = 2;
    std::function<void()> prepare;                            // Each new thread calls this.
    const std::atomic<bool>* stop = nullptr;
    std::atomic<float>* progress = nullptr;
};
double mises(const std::array<float, 6>& s);

// Keeps the movement of the last grid. A finer grid starts with it, so it needs fewer steps.
class Calculation {
public:
    explicit Calculation(Input in);
    ~Calculation();
    Result run(const Options& o);
private:
    struct Kept; Input in_; Kept* kept_ = nullptr;
    std::array<int, 3> axes_{0, 1, 2};                        // The longest side of the solid is the last axis.
};
}
