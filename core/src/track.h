// SPDX-License-Identifier: LGPL-2.1-or-later
#pragma once
#include "kernel.h"
#include <array>
#include <map>
#include <memory>
#include <vector>
namespace vrcad {
// While an object of this class exists, findItems() in the same thread compares the new solid with the old solids of the feature.
class Track {
public:
    using Past = std::map<int, TopoDS_Shape>;      // The solids before the feature in an earlier calculation
    explicit Track(std::vector<Past> past);        // The newest first
    ~Track();
    Track(const Track&) = delete; Track& operator=(const Track&) = delete;
    static int find(const TopoDS_Shape& s, const EdgeSig& e, bool face);   // 0: no old solid has this item, or its place on the new solid is not certain
private:
    struct Map;
    std::vector<Past> past_; Track* outer_; std::map<std::pair<const void*, const void*>, std::shared_ptr<Map>> maps_; std::map<const void*, std::array<int, 2>> counts_;
    static thread_local Track* now_;
};
}
