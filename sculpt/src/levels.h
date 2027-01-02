// SPDX-License-Identifier: LGPL-2.1-or-later
// Levels of detail for the display. The surface is a tree of areas: an area of level 0 has all triangles of 4 x 4 x 4 blocks.
// An area of the next level has the size of 2 x 2 x 2 areas and uses each second value of the grid.
// The app makes triangles only for the areas that it shows. docs/DESIGN.md has the reasons.
#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>
#include "vector.h"
namespace occuclay {
constexpr int kLevels = 5;          // Level 4 uses each 16th value of the grid.
constexpr int kGroup = 4;           // Blocks on each side of an area of level 0. An area is one draw call.
using Area = uint64_t;              // The level and the position
inline Area areaOf(int level, int x, int y, int z) { return Area(level) << 60 | Area(uint32_t(x + (1 << 19)) & 0xfffff) | Area(uint32_t(y + (1 << 19)) & 0xfffff) << 20 | Area(uint32_t(z + (1 << 19)) & 0xfffff) << 40; }
inline int levelOf(Area a) { return int(a >> 60); }
inline I3 placeOf(Area a) { return {int(a & 0xfffff) - (1 << 19), int(a >> 20 & 0xfffff) - (1 << 19), int(a >> 40 & 0xfffff) - (1 << 19)}; }
inline Area parentOf(Area a) { const I3 p = placeOf(a); return areaOf(levelOf(a) + 1, p.x >> 1, p.y >> 1, p.z >> 1); }
inline Area childOf(Area a, int i) { const I3 p = placeOf(a); return areaOf(levelOf(a) - 1, p.x * 2 + (i & 1), p.y * 2 + (i >> 1 & 1), p.z * 2 + (i >> 2)); }
using Areas = std::unordered_set<Area, KeyHash>;
using Counts = std::unordered_map<Area, uint32_t, KeyHash>;   // The triangles of level 0 in each area. No number: the area has no surface.
struct Changes { bool all = false; std::vector<std::pair<Area, uint32_t>> counts; Areas areas; };   // all: forget all areas. counts: new numbers, 0 removes the area. areas: their triangles are different now.

// The position of the user for choose(). All in the space of the clay. forward: length 1, or 0 to give all areas the same detail.
struct Look { V3 eye, forward, origin; float step = 1; size_t most = 0; };
bool visible(Area a, const Look& l);   // In the view, or near it
struct Choice { std::vector<Area> areas; size_t seen = 0; };
// Selects areas that together show the full surface. Near areas get more detail. Those in the view have approximately "most" triangles or fewer.
// was: the last selection. Its areas with more detail stay a little longer, so the picture does not change all the time.
// empty: areas that have no triangles at their level, for example a very small piece of clay. Their parts show it.
// The first areas are the most important. seen: the number of triangles in the view
Choice choose(const Counts& all, const Look& l, const Areas& was, const Areas& empty);
// Selects the areas to show now: those of "want" if they are ready, or else other areas at the same place. missing: a place has nothing to show.
std::vector<Area> cover(const Counts& all, const std::vector<Area>& want, const std::function<bool(Area)>& ready, bool& missing);
}
