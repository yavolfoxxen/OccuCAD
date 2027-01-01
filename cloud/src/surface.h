// SPDX-License-Identifier: LGPL-2.1-or-later
// A closed surface through the points of a scan. This file does not use Godot.
#pragma once
#include "geom.h"
#include "parallel.h"
#include <cstddef>
#include <cstdint>
#include <vector>
namespace occucloud {
struct SurfaceOptions {
    int detail = 128;              // Grid steps along the longest side of the scan. Too few points or a very large grid make the steps larger.
    bool flat = false;             // The surface stops at the lowest point, with a flat bottom.
};
struct Skin {
    std::vector<V3> pos;
    std::vector<uint32_t> tri;     // Three corners for each triangle, counterclockwise from outside
    std::vector<float> away;       // For each corner: the distance to the nearest point of the scan
    double step = 0;               // The size of a grid step
    double limit = 0;              // An area has no points if its distance is larger than this.
    double area = 0, empty = 0;    // The full area, and the area without points
    double volume = 0;
    size_t pieces = 0;             // The number of closed pieces
    size_t memory = 0;             // Bytes of the grid
    std::vector<V3> normals() const;
};
// Makes a surface that is always closed. `spacing` is the usual distance between the points.
Skin makeSurface(const std::vector<V3>& points, double spacing, const SurfaceOptions& o, Task& t);
}
