// SPDX-License-Identifier: LGPL-2.1-or-later
// The edges of the solids on the plane of the open sketch, for the display and for the selection.
#include "session.h"
#include "session_util.h"
#include <array>
#include <cmath>
#include <set>
namespace vrcad {
// Two edges at different heights can give the same line. The result then has only the first one.
json Session::modelLines(const json& c) {
    constexpr size_t most = 3000;   // More lines are not useful, and the headset would be slow.
    const SolidEdges& e = solidEdges(true); json o = {{"version", e.version}}; if (c.value("version", -1) == e.version) return o;
    std::set<std::array<long long, 8>> seen; json all = json::array(); bool more = false;
    for (size_t i = 0; i < e.geos.size() && !more; ++i) {
        const Geometry& g = e.geos[i]; const bool line = g.type == Geo::Line, round = g.type == Geo::Circle || g.type == Geo::Arc;
        V2 a = g.at(Start), b = g.type == Geo::Circle || g.type == Geo::Point ? a : g.at(End), m = round || line ? g.at(Center) : g.type == Geo::Spline ? g.pts[g.pts.size() / 2] : a;
        auto r = [](double v) { return std::llround(v * 1e4); };
        if (std::pair(r(a.x), r(a.y)) > std::pair(r(b.x), r(b.y)) && g.type != Geo::Arc) std::swap(a, b);
        if (!seen.insert({(long long)g.type, r(a.x), r(a.y), r(b.x), r(b.y), r(m.x), r(m.y), round ? r(g.v[2]) : 0}).second) continue;
        json l = json::array(), p = json::array(); for (V2 q : g.polyline()) l.push_back(jp(q));
        auto add = [&](int pos, const char* kind) { p.push_back({{"pos", pos}, {"kind", kind}, {"p", jp(g.at(pos))}}); };
        const bool built = !e.source[i].second;   // The line of a construction object has no end and no middle.
        if (built && line) {} else if (g.type == Geo::Point) add(Start, "point"); else if (g.type != Geo::Circle) { add(Start, "point"); add(End, "point"); }
        if (line && !built) add(Center, "middle"); else if (round) add(Center, "center");
        json k = {{"body", e.source[i].first}, {"edge", e.source[i].second}, {"type", g.type == Geo::Point ? "point" : line ? "line" : g.type == Geo::Circle ? "circle" : g.type == Geo::Arc ? "arc" : "spline"}, {"line", l}, {"points", p}};
        if (built) k["datum"] = true; if (round) k["radius"] = g.v[2]; all.push_back(k); more = all.size() >= most && i + 1 < e.geos.size();
    }
    o["lines"] = all; o["more"] = more; return o;
}
}
