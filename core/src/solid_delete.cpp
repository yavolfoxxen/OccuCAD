// SPDX-License-Identifier: LGPL-2.1-or-later
// Deletes a solid with the features that made it.
#include "session.h"
#include "session_util.h"
namespace vrcad {
// The feature and all features that use it, in the sequence of the history. now: also the features that the core connected to this solid.
std::set<int> withUsers(const Document& d, int id, bool now) {
    std::set<int> gone = {id};
    for (auto& q : d.features) {
        bool u = false; for (int i : usesOf(q.p)) u |= gone.count(i) > 0;
        if (q.sketch) for (auto& g : q.sketch->geos) u |= g.extBody && gone.count(g.extBody);
        if (now && q.p.contains("now")) u |= gone.count(num(q.p["now"], "body")) > 0;
        if (u) gone.insert(q.id);
    }
    return gone;
}
json Session::deleteSolid(const json& c) {
    auto r = result(); const int id = num(c, "body"); if (!r->bodies.count(id)) bad("The body does not exist");
    auto* f = doc_.find(id); if (!f) bad("The body does not exist");
    std::set<int> gone = withUsers(doc_, id, true);
    const bool side = f->type == "split" && text(f->p, "keep", "both") == "both";   // The other side of the split stays.
    if (side) gone.erase(id);
    json l = json::array(), other = json::array(); for (auto& q : doc_.features) if (gone.count(q.id)) { l.push_back(q.id); if (q.id != id && r->bodies.count(q.id)) other.push_back(q.id); }
    const json out = {{"features", l}, {"solids", other}, {"side", side}};
    if (flag(c, "look")) return out;
    if (side) f->p["keep"] = "back";
    dropFeatures(gone); return out;
}
void Session::dropFeatures(const std::set<int>& gone) {
    size_t shown = 0; for (size_t i = 0, n = doc_.visible(); i < n; ++i) shown += !gone.count(doc_.features[i].id);
    doc_.features.erase(std::remove_if(doc_.features.begin(), doc_.features.end(), [&](auto& q) { return gone.count(q.id) > 0; }), doc_.features.end());
    std::erase_if(doc_.pictures, [&](auto& q) { return gone.count(q.sketch) > 0; });
    doc_.show(shown); if (gone.count(active_)) active_ = 0;
}
}
