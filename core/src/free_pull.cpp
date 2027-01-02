// SPDX-License-Identifier: LGPL-2.1-or-later
// "Free pull": finds the sizes that hold the pulled elements, and gives them new values after the pull.
#include "sketch.h"
#include "edge_dims.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
namespace vrcad {
// A number without a name or a function
static bool plain(const std::string& e) { return !e.empty() && e.find_first_not_of("0123456789.+-*/() ") == std::string::npos; }
// The sizes that must go, so that the elements can move. It keeps as many sizes as possible: first the distances from the origin, then those that are far from the pull.
std::vector<int> Sketch::holds(const std::vector<Ref>& refs, const std::map<std::string, double>& vars, bool formulas, bool onlyWeak) const {
    Sketch t = *this; Wish sizes, wish; std::vector<int> out;
    std::erase_if(t.cons, [&](auto& k) { const bool take = !k.expr.empty() && isDimension(k.type) && (onlyWeak ? k.weak : formulas || plain(k.expr)); if (take) sizes.push_back(k); return take; });
    if (sizes.empty()) return out;
    std::map<int, int> far; std::vector<int> next;   // The number of constraints between each curve and the pull
    for (auto& r : refs) if (r.geo > 0 && far.emplace(r.geo, 0).second) next.push_back(r.geo);
    std::map<int, std::vector<const Constraint*>> at; for (auto& k : cons) for (int g : {k.a.geo, k.b.geo, k.c.geo}) if (g > 0) at[g].push_back(&k);
    for (size_t i = 0; i < next.size(); ++i) for (auto* k : at[next[i]]) for (int g : {k->a.geo, k->b.geo, k->c.geo}) if (g > 0 && far.emplace(g, far[next[i]] + 1).second) next.push_back(g);
    auto rank = [&](const Constraint& k) { int n = 1 << 20; for (int g : {k.a.geo, k.b.geo}) if (g < 0) return -(1 << 21); else if (g > 0) if (auto i = far.find(g); i != far.end()) n = std::min(n, i->second); return -n; };
    std::stable_sort(sizes.begin(), sizes.end(), [&](auto& a, auto& b) { return rank(a) < rank(b); });
    // The movement of each element: the two directions of a point, one direction of a line, the radius of a circle
    const Ref zero{kAxisX, Start};
    auto hold = [&](Con type, Ref a, Ref b = {}) { Constraint k; k.type = type; k.a = a; k.b = b; k.expr = "1"; wish.push_back(k); };
    for (auto& r : refs) {
        const Geometry* g = geo(r.geo); if (!g) continue;
        if (r.pos == Edge && g->type == Geo::Line) hold(std::fabs(g->v[2] - g->v[0]) > std::fabs(g->v[3] - g->v[1]) ? Con::DistanceY : Con::DistanceX, zero, {r.geo, Start});
        else if (r.pos == Edge && (g->type == Geo::Circle || g->type == Geo::Arc)) hold(Con::Radius, r);
        else for (const Con c : {Con::DistanceX, Con::DistanceY}) hold(c, zero, {r.geo, r.pos == Edge ? Start : r.pos});
    }
    const size_t n = wish.size(); wish.insert(wish.end(), sizes.begin(), sizes.end());
    for (size_t i = 0; i < wish.size(); ++i) wish[i].id = (int)i;
    std::set<size_t> good; for (auto& k : t.independentOf(wish, vars)) good.insert((size_t)k.id);
    Wish all = sizes; for (size_t i = 0; i < all.size(); ++i) all[i].id = (int)i;   // A size that was redundant before the pull stays.
    std::set<size_t> before; for (auto& k : t.independentOf(all, vars)) before.insert((size_t)k.id);
    for (size_t i = 0; i < sizes.size(); ++i) if (!good.count(n + i) && before.count(i)) out.push_back(sizes[i].id);
    return out;
}
// The references control the sketch again, with the size of now. step: the new sizes follow this step, if that is possible.
SolveResult Sketch::holdAgain(const std::set<int>& ids, const std::map<std::string, double>& vars, double step) {
    auto use = [&](Sketch& s, bool round) {
        for (auto& k : s.cons) if (ids.count(k.id) && k.reference) {
            k.reference = false; k.name.clear(); k.expr = s.control(k);
            const bool inner = k.expr.starts_with("180 - ("); const double v = std::strtod(k.expr.c_str() + (inner ? 7 : 0), nullptr), by = isLength(k.type) ? step : 1, near = by > 0 ? std::round(v / by) * by : v;
            char b[48]; std::snprintf(b, sizeof b, inner ? "180 - (%.10g)" : "%.10g", round && near > 0 ? near : v); k.expr = b;
        }
        return s.solve(vars);
    };
    Sketch q = *this; if (const SolveResult r = use(q, true); r.ok && r.redundant.empty()) { *this = q; return r; }
    return use(*this, false);
}
}
