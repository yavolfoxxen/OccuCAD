// SPDX-License-Identifier: LGPL-2.1-or-later
// Deletes a solid: with the features that made it, or with a step in the history.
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
    const std::set<int> gone = withUsers(doc_, id, true);
    // The features can go away if they make or change only this solid. If not, a step at the end removes the solid, and the other solids stay as they are.
    auto only = [&](const Feature& q) {
        if (q.type == "sketch" || q.type == "datum") return true;
        if (num(q.p, "body2")) return false;
        for (size_t i = 0; i < r->steps.size(); ++i) if (r->steps[i].first == q.id) {   // For example, loose pins also make holes in the two solids.
            static const std::map<int, TopoDS_Shape> none; const auto &was = i ? r->steps[i - 1].second : none, &now = r->steps[i].second;
            for (auto& [b, shape] : now) if (b != id) { auto o = was.find(b); if (o == was.end() || !o->second.IsSame(shape)) return false; }
            for (auto& [b, shape] : was) if (b != id && !now.count(b)) return false;
        }
        if (kPattern.count(q.type)) for (int i : usesOf(q.p)) if (!gone.count(i)) return false;   // It copies a feature of a different solid, and changes that solid.
        if (q.id == id) return q.type == "copy" || text(q.p, "op") == "new" || !(num(q.p, "body") || (q.p.contains("now") && num(q.p["now"], "body")));
        if (std::any_of(r->steps.begin(), r->steps.end(), [&](auto& k) { return k.second.count(q.id) > 0; })) return false;
        const int b = num(q.p, "body"); return (b ? b : q.p.contains("now") ? num(q.p["now"], "body") : 0) == id;
    };
    if (doc_.find(id) && std::all_of(doc_.features.begin(), doc_.features.end(), [&](auto& q) { return !gone.count(q.id) || only(q); })) {
        json l = json::array(); for (auto& q : doc_.features) if (gone.count(q.id)) l.push_back(q.id);
        dropFeatures(gone); return {{"features", l}};
    }
    return featureCmd("add", {{"type", "remove"}, {"body", id}});
}
void Session::dropFeatures(const std::set<int>& gone) {
    size_t shown = 0; for (size_t i = 0, n = doc_.visible(); i < n; ++i) shown += !gone.count(doc_.features[i].id);
    doc_.features.erase(std::remove_if(doc_.features.begin(), doc_.features.end(), [&](auto& q) { return gone.count(q.id) > 0; }), doc_.features.end());
    std::erase_if(doc_.pictures, [&](auto& q) { return gone.count(q.sketch) > 0; });
    doc_.show(shown); if (gone.count(active_)) active_ = 0;
}
}
