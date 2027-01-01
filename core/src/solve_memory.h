// SPDX-License-Identifier: LGPL-2.1-or-later
// Keeps the last results of the sketch solver. A command changes only some curves, and the app solves the sketch some times for one command.
// Thus most groups of connected curves come back without a change, and the examination of a large group is slow.
#pragma once
#include "sketch.h"
#include <cctype>
#include <cstring>
#include <list>

namespace vrcad {
class SolveMemory {
    struct Item { std::string key; SolveResult result; std::vector<Geometry> geos; std::vector<double> values; };
    std::list<Item> items;   // The last used item is the first one.
    static constexpr size_t kMost = 24;
public:
    // All data that the solver reads. If you add a field that changes the result, also add it here.
    static std::string key(const Sketch& s, const std::map<std::string, double>& vars, const std::map<int, double>* fixed) {
        std::string k; bool names = false;
        auto put = [&](const auto& v) { k.append(reinterpret_cast<const char*>(&v), sizeof v); };
        auto text = [&](const std::string& t) { put(t.size()); k += t; };
        for (auto& g : s.geos) {
            put(g.id); put(g.type); put(g.v); put(g.extBody); put(g.cut); put(g.ring);
            put(g.pts.size()); for (auto& p : g.pts) { put(p.x); put(p.y); }
            for (auto& t : g.tan) { put(t.x); put(t.y); }
            put(g.pace.size()); for (double p : g.pace) put(p);
        }
        for (auto& c : s.cons) {
            put(c.id); put(c.type); for (const Ref& r : {c.a, c.b, c.c}) { put(r.geo); put(r.pos); }
            put(c.value); put(c.reference); put(c.side); text(c.expr);
            for (unsigned char q : c.expr) names |= std::isalpha(q) || q == '_' || q >= 128;
            if (fixed) if (auto it = fixed->find(c.id); it != fixed->end()) { put('f'); put(it->second); }
        }
        if (names) for (auto& [name, value] : vars) { text(name); put(value); }
        return k;
    }
    bool find(const std::string& key, Sketch& s, SolveResult& r) {
        for (auto it = items.begin(); it != items.end(); ++it) if (it->key == key) {
            items.splice(items.begin(), items, it);
            for (size_t i = 0; i < s.geos.size(); ++i) { Geometry &to = s.geos[i], &from = it->geos[i]; std::memcpy(to.v, from.v, sizeof to.v); to.pts = from.pts; to.pace = from.pace; to.tan[0] = from.tan[0]; to.tan[1] = from.tan[1]; }
            for (size_t i = 0; i < s.cons.size(); ++i) s.cons[i].value = it->values[i];
            r = it->result; return true;
        }
        return false;
    }
    void keep(std::string key, const Sketch& s, const SolveResult& r) {
        Item n{std::move(key), r, s.geos, {}}; for (auto& g : n.geos) { g.text.clear(); g.outline.clear(); }
        for (auto& c : s.cons) n.values.push_back(c.value);
        items.push_front(std::move(n)); if (items.size() > kMost) items.pop_back();
    }
};
}
