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
    struct Link { int body, item; bool face; int from, back; };   // In this calculation, the item had the number "from" before, in the calculation that is "back" places after this one in the list.
    struct Past { std::map<int, TopoDS_Shape> bodies; std::vector<Link> links; };   // The solids before the feature in an earlier calculation
    explicit Track(std::vector<Past> past);        // The newest first
    ~Track();
    Track(const Track&) = delete; Track& operator=(const Track&) = delete;
    static int find(const TopoDS_Shape& s, const EdgeSig& e, bool face, int found = 0);   // 0: no old solid has this item, or its place on the new solid is not certain. found: a different search found this item, so keep only the link
    static double tube(const TopoDS_Shape& s, const EdgeSig& e);   // The new radius of the cylinder that had the lost face e, from its other faces. 0: not certain
    const std::vector<Link>& links() const { return links_; }   // For the next calculation: the items that this object found
private:
    struct Map;
    int find(size_t at, int body, int item, const TopoDS_Shape& s, bool face);
    std::vector<Past> past_; std::vector<Link> links_; Track* outer_; std::map<std::pair<const void*, const void*>, std::shared_ptr<Map>> maps_; std::map<const void*, std::array<int, 2>> counts_;
    static thread_local Track* now_;
};
}
