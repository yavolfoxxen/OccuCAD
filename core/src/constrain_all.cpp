// SPDX-License-Identifier: LGPL-2.1-or-later
// One constraint for all selected elements: parallel, equal, same line, same center, symmetric and equal distances.
#include "sketch.h"
#include <algorithm>
#include <cmath>
namespace vrcad {
namespace {
double dist(V2 a, V2 b) { return std::hypot(a.x - b.x, a.y - b.y); }
Constraint wish(Con t, Ref a, Ref b = {}, Ref c = {}) { Constraint k; k.type = t; k.a = a; k.b = b; k.c = c; return k; }
}
// Gives the constraints, or {} if the elements do not fit. The first element is the master.
Sketch::Wish Sketch::forAll(const std::string& type, std::vector<Ref> r) const {
    Wish w; if (r.size() < 2 && type != "horizontal" && type != "vertical") return w;
    auto kind = [&](Ref q) { if (q.pos != Edge) return 'P'; if (q.geo < 0) return 'L'; const Geometry* g = geo(q.geo); if (!g) return '?'; switch (g->type) { case Geo::Point: return 'P'; case Geo::Line: return 'L'; case Geo::Circle: case Geo::Arc: return 'C'; case Geo::Ellipse: return 'E'; default: return 'S'; } };
    auto at = [&](Ref q) { const Geometry* g = geo(q.geo); return g ? g->at(q.pos == Edge ? Start : q.pos) : V2{0, 0}; };
    auto ends = [&](Ref q, V2& a, V2& b) { const Geometry* g = geo(q.geo); a = g ? g->at(Start) : V2{0, 0}; b = g ? g->at(End) : q.geo == kAxisX ? V2{1, 0} : V2{0, 1}; };
    auto count = [&](const char* k) { return (size_t)std::count_if(r.begin(), r.end(), [&](Ref q) { return std::string(k).find(kind(q)) != std::string::npos; }); };
    const size_t n = r.size();
    if (type == "parallel" && count("L") == n) for (size_t i = 1; i < n; ++i) w.push_back(wish(Con::Parallel, r[0], r[i]));
    else if (type == "equal" && (count("L") == n || count("C") == n || count("E") == n)) { if (count("L") == n && std::any_of(r.begin(), r.end(), [](Ref q) { return q.geo < 0; })) return w; for (size_t i = 1; i < n; ++i) w.push_back(wish(Con::Equal, r[0], r[i])); }
    else if (type == "horizontal" || type == "vertical") {
        const Con t = type == "horizontal" ? Con::Horizontal : Con::Vertical;
        if (count("L") == n) { for (Ref q : r) if (q.geo > 0) w.push_back(wish(t, q)); }
        else if (count("P") == n) for (size_t i = 1; i < n; ++i) w.push_back(wish(t, r[0], r[i]));
    } else if (type == "same_line" && count("LP") == n && count("L")) {
        std::stable_partition(r.begin(), r.end(), [&](Ref q) { return q.geo < 0; }); auto first = std::find_if(r.begin(), r.end(), [&](Ref q) { return kind(q) == 'L'; }); const Ref l = *first; r.erase(first);
        for (Ref q : r) { if (kind(q) == 'P') w.push_back(wish(Con::PointOnObject, q.pos == Edge ? Ref{q.geo, Start} : q, l)); else if (q.geo > 0) for (int e : {Start, End}) w.push_back(wish(Con::PointOnObject, {q.geo, e}, l)); }
    } else if (type == "same_centre" && count("CEP") == n && count("P") <= 1) {
        std::stable_partition(r.begin(), r.end(), [&](Ref q) { return kind(q) == 'P'; });
        auto center = [&](Ref q) { return kind(q) == 'P' ? (q.pos == Edge ? Ref{q.geo, Start} : q) : Ref{q.geo, Center}; }; for (size_t i = 1; i < n; ++i) w.push_back(wish(Con::Coincident, center(r[i]), center(r[0])));
    } else if (type == "symmetric" && n == 3) {
        auto axis = [&](Ref q) { return kind(q) == 'L' || kind(q) == 'P'; }; const char k = kind(r[0]); if (!axis(r[2]) || k != kind(r[1]) || r[0].geo < 0 || r[1].geo < 0) return w;
        if (k == 'P') return {wish(Con::Symmetric, r[0], r[1], r[2])};
        if (k != 'L' && k != 'C') return w;
        const Geometry &g = *geo(r[0].geo), &h = *geo(r[1].geo); if (g.type != h.type) return w;
        V2 a, b; if (kind(r[2]) == 'L') ends(r[2], a, b); else a = b = at(r[2]);
        auto mirrored = [&](V2 p) { if (kind(r[2]) == 'P') return V2{2 * a.x - p.x, 2 * a.y - p.y}; const double x = b.x - a.x, y = b.y - a.y, t = ((p.x - a.x) * x + (p.y - a.y) * y) / std::max(1e-18, x * x + y * y); return V2{2 * (a.x + t * x) - p.x, 2 * (a.y + t * y) - p.y}; };
        if (g.type != Geo::Line) w.push_back(wish(Con::Symmetric, {g.id, Center}, {h.id, Center}, r[2]));
        if (g.type == Geo::Circle) w.push_back(wish(Con::Equal, r[0], r[1]));
        else { const V2 p = mirrored(g.at(Start)), q = mirrored(g.at(End)); const bool turned = dist(p, h.at(End)) + dist(q, h.at(Start)) < dist(p, h.at(Start)) + dist(q, h.at(End)); w.push_back(wish(Con::Symmetric, {g.id, Start}, {h.id, turned ? End : Start}, r[2])); w.push_back(wish(Con::Symmetric, {g.id, End}, {h.id, turned ? Start : End}, r[2])); }
    } else if (type == "even" && n >= 3 && (count("LP") == n || count("CP") == n)) {
        const bool lines = count("L") == n; if (!lines && count("L")) return w;
        if (!lines) for (Ref& q : r) q = kind(q) == 'C' ? Ref{q.geo, Center} : q.pos == Edge ? Ref{q.geo, Start} : q;
        V2 d{0, 0}; if (lines) { V2 a, b; ends(r[0], a, b); const double l = std::max(1e-12, dist(a, b)); d = {-(b.y - a.y) / l, (b.x - a.x) / l}; }   // The sequence along this direction
        else { double most = 0; for (size_t i = 0; i < n; ++i) for (size_t j = 0; j < i; ++j) if (const double l = dist(at(r[i]), at(r[j])); l > most) { most = l; d = {(at(r[i]).x - at(r[j]).x) / l, (at(r[i]).y - at(r[j]).y) / l}; } if (!(most > 1e-6)) return w; }
        auto key = [&](Ref q) { V2 p = at(q); if (lines) { V2 a, b; ends(q, a, b); p = {(a.x + b.x) / 2, (a.y + b.y) / 2}; if (q.geo < 0) p = {0, 0}; } return p.x * d.x + p.y * d.y; };
        if (lines) for (size_t i = 1; i < n; ++i) w.push_back(wish(Con::Parallel, r[0], r[i]));
        std::stable_sort(r.begin(), r.end(), [&](Ref a, Ref b) { return key(a) < key(b); }); for (size_t i = 2; i < n; ++i) w.push_back(wish(Con::Even, r[i - 2], r[i - 1], r[i]));
    }
    return w;
}
}
