// SPDX-License-Identifier: LGPL-2.1-or-later
// Divides a curve of a sketch at a point. The two parts stay connected, and the user can then pull the new point.
#include "sketch.h"
#include "edge_dims.h"
#include "spline.h"
#include <algorithm>
#include <cmath>

namespace vrcad {
namespace {
const double kPi = std::acos(-1.0);
const char* kOther = "Split cannot use this curve";
const char* kThere = "There is a point at this position already";
double away(V2 a, V2 b) { return std::hypot(a.x - b.x, a.y - b.y); }
double round2pi(double a) { a = std::fmod(a, 2 * kPi); return a < 0 ? a + 2 * kPi : a; }
double toLine(const std::vector<V2>& l, V2 p) {
    double best = l.empty() ? 1e300 : away(l[0], p);
    for (size_t i = 1; i < l.size(); ++i) {
        const V2 a = l[i - 1], b = l[i]; const double x = b.x - a.x, y = b.y - a.y, n = x * x + y * y, t = n > 0 ? std::clamp(((p.x - a.x) * x + (p.y - a.y) * y) / n, 0.0, 1.0) : 0;
        best = std::min(best, away(p, {a.x + t * x, a.y + t * y}));
    }
    return best;
}
double apart(const Geometry& a, const Geometry& b) {   // The distance of two curves. A point has one position.
    const auto l = a.polyline(), m = b.type == Geo::Point ? std::vector<V2>{b.at(Start)} : b.polyline(); double d = 1e300;
    for (V2 p : l) d = std::min(d, toLine(m, p));
    for (V2 p : m) d = std::min(d, toLine(l, p));
    return d;
}
}
std::string Sketch::split(int id, V2 p, int& made) {
    const Geometry* g = geo(id); if (!g || g->type == Geo::Point || !g->outline.empty() || g->extBody) return kOther;
    if (!copiesOf(id).empty()) return "This curve has copies. Split it before you make the copies";
    for (auto& k : cons) if ((k.type == Con::Rotated || k.type == Con::Shifted) && (k.b.geo == id || k.c.geo == id)) return "This curve is a copy. Split the first curve before you make the copies";
    if (!g->hasEnds() || g->ring) return "Split cannot use a closed curve. Draw a line across it, and use Trim";
    const Geometry o = *g; Geometry a = o, b = o;   // The two parts
    const V2 c{o.v[0], o.v[1]};
    if (o.type == Geo::Line) {
        const double x = o.v[2] - o.v[0], y = o.v[3] - o.v[1], t = std::clamp(((p.x - o.v[0]) * x + (p.y - o.v[1]) * y) / std::max(1e-18, x * x + y * y), 0.0, 1.0);
        a.v[2] = b.v[0] = o.v[0] + t * x; a.v[3] = b.v[1] = o.v[1] + t * y;
    } else if (o.type == Geo::Arc) {
        const double mid = o.v[3] + round2pi(std::atan2(p.y - c.y, p.x - c.x) - o.v[3]); if (mid > o.v[4]) return kThere;
        a.v[4] = mid; b.v[3] = round2pi(mid); b.v[4] = b.v[3] + o.v[4] - mid;
    } else if (o.type == Geo::Ellipse) {
        const V2 s = o.at(Start), e = o.at(End), u{s.x - c.x, s.y - c.y}, w{e.x - c.x, e.y - c.y};
        auto angle = [&](V2 q) { const double x = q.x - c.x, y = q.y - c.y; return std::atan2((x * w.x + y * w.y) / (w.x * w.x + w.y * w.y), (x * u.x + y * u.y) / (u.x * u.x + u.y * u.y)); };
        auto at = [&](double t) { return V2{c.x + u.x * std::cos(t) + w.x * std::sin(t), c.y + u.y * std::cos(t) + w.y * std::sin(t)}; };
        const double t = angle(p), from = angle(o.pts[0]);
        if (round2pi(t - from) > round2pi(angle(o.pts[1]) - from)) return kThere;
        a.pts[1] = b.pts[0] = at(t);
    } else {
        const SplineCurve k(o); if (!k.ok()) return kOther; const double u = k.nearest(p, false, 64); if (!(u > 1e-9 && u < k.end() - 1e-9)) return kThere;
        int from, to; a = splinePart(o, 0, u, from, to); b = splinePart(o, u, k.end(), from, to);
    }
    b.id = nextId; if (away(a.at(a.first()), a.at(a.last())) < 1e-3 || away(b.at(b.first()), b.at(b.last())) < 1e-3) return kThere;
    ++nextId; made = b.id;
    const bool line = o.type == Geo::Line; const Ref first{id, a.first()}, last{b.id, b.last()};
    std::vector<Constraint> keep;
    for (Constraint k : cons) {
        bool good = true; const Ref old[3] = {k.a, k.b, k.c}; const bool alone = k.a.geo == id && !k.b.geo;
        if (line && alone && k.a.pos == Edge && (k.type == Con::Horizontal || k.type == Con::Vertical || k.type == Con::Distance || k.type == Con::DistanceX || k.type == Con::DistanceY)) {
            k.a = first; k.b = last; keep.push_back(k); continue;   // The two outer points keep the length and the direction.
        }
        int i = 0;
        for (Ref* r : {&k.a, &k.b, &k.c}) {
            const int n = i++; if (r->geo != id) continue;
            if (r->pos != Edge) {
                if (r->pos == Center || (o.type == Geo::Ellipse && (r->pos == Start || r->pos == End))) continue;   // The first part keeps the center and the axes.
                if (o.type == Geo::Spline) {
                    const V2 q = o.at(r->pos); double best = 1e300; const bool end = r->pos == Start || r->pos == End;
                    for (const Geometry* s : {&a, &b}) for (int j = 0; j < (int)s->pts.size(); ++j) if (const double d = away(s->pts[j], q); d < best - 1e-9) { best = d; *r = {s->id, end ? r->pos : Knot + j}; }
                } else if (r->pos == o.last()) *r = last;
                continue;
            }
            if (k.type == Con::Radius || k.type == Con::Diameter || (!line && k.type == Con::Equal)) continue;
            const Geometry* other = geo(old[n ? 0 : 1].geo); if (k.type != Con::Symmetric && !other) { good = false; continue; }   // For example a direction along an axis
            if (k.type == Con::PointOnObject || k.type == Con::Tangent || k.type == Con::Distance || k.type == Con::Gap || k.type == Con::Far || k.type == Con::Across || k.type == Con::Symmetric) {   // The part that is near the other element
                if (k.type == Con::Symmetric) continue;
                const Ref f = old[n ? 0 : 1]; Geometry point; const Geometry* to = other; if (f.pos != Edge) { const V2 q = other->at(f.pos); point.v[0] = q.x; point.v[1] = q.y; to = &point; }
                if (apart(b, *to) < apart(a, *to) - 1e-9) r->geo = b.id;
            } else good = false;   // The new lines can have different directions and lengths.
        }
        if (good) keep.push_back(k);
    }
    cons = std::move(keep); *geo(id) = a; geos.push_back(b);
    addConstraint(Con::Coincident, {id, a.last()}, {b.id, b.first()});
    // The common point gives one more size. Thus do not add a constraint for it: it would be redundant.
    if (o.type == Geo::Arc) addConstraint(Con::Coincident, {id, Center}, {b.id, Center});
    if (o.part()) {
        const V2 q = b.pts[0], s = o.at(Start), e = o.at(End); auto along = [&](V2 k) { const double x = k.x - c.x, y = k.y - c.y; return std::fabs((q.x - c.x) * x + (q.y - c.y) * y) / (x * x + y * y); };
        addConstraint(Con::Coincident, {id, Center}, {b.id, Center}); const int axis = along(s) < along(e) ? Start : End; addConstraint(Con::Coincident, {id, axis}, {b.id, axis});
    }
    return "";
}
}
