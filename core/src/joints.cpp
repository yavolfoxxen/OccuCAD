// SPDX-License-Identifier: LGPL-2.1-or-later
#include "joints.h"
#include <algorithm>
#include <cmath>
#include <gp_Vec.hxx>
#include <set>
namespace vrcad {
static const Joint* byId(const std::vector<Joint>& all, int id) { for (auto& j : all) if (j.id == id) return &j; return nullptr; }
static const Joint* ofBody(const std::vector<Joint>& all, int body) { for (auto& j : all) if (j.body == body) return &j; return nullptr; }
std::string wrongJoints(const std::vector<Joint>& all) {
    std::set<int> seen;
    for (auto& j : all) {
        if (!seen.insert(j.body).second) return "This solid has a joint already. Change or delete that joint";
        size_t n = 0; for (const Joint* k = &j; k && k->to; k = ofBody(all, k->to)) if (k->to == j.body || ++n > all.size()) return "This joint would make a closed chain. Select a different solid";
        for (auto* l : {&j.angle, &j.distance}) if (*l && !((**l)[0] <= 0 && (**l)[1] >= 0)) return "The limits must contain 0, because 0 is the normal position";
        if (!j.gear) continue;
        const Joint* g = byId(all, j.gear); if (!g || g == &j) return "Select the joint of the second gear"; if (!j.turns || !g->turns) return "Only joints that turn can be gears";
        n = 0; for (const Joint* k = g; k; k = byId(all, k->gear)) if (k == &j || ++n > all.size()) return "These two joints turn together already";
    }
    return "";
}
void moveJoint(const std::vector<Joint>& all, JointValues& v, int id, std::optional<double> angle, std::optional<double> distance) {
    const Joint* j = byId(all, id); if (!j || !j->good) return;
    if (distance && j->slides) { double d = *distance; if (j->distance) d = std::clamp(d, (*j->distance)[0], (*j->distance)[1]); v[id].distance = d; }
    if (!angle || !j->turns) return;
    std::map<int, double> with{{id, 1}};   // The joints that turn together, and their angle divided by the angle of this joint
    for (bool more = true; more;) { more = false; for (auto& k : all) if (k.gear && k.ratio != 0) { const bool a = with.count(k.id), b = with.count(k.gear); if (a == b) continue; if (a) with[k.gear] = with[k.id] * k.ratio; else with[k.id] = with[k.gear] / k.ratio; more = true; } }
    double lo = -1e9, hi = 1e9; for (auto& [k, f] : with) if (auto* q = byId(all, k); q && q->angle) { const double a = (*q->angle)[0] / f, b = (*q->angle)[1] / f; lo = std::max(lo, std::min(a, b)); hi = std::min(hi, std::max(a, b)); }
    const double a = std::clamp(*angle, lo, hi); for (auto& [k, f] : with) v[k].angle = a * f;
}
std::map<int, gp_Trsf> jointPoses(const std::vector<Joint>& all, const JointValues& v) {
    std::map<int, gp_Trsf> out;
    for (auto& first : all) {
        gp_Trsf t; bool moved = false; size_t n = 0;
        for (const Joint* j = &first; j && n <= all.size(); j = j->to ? ofBody(all, j->to) : nullptr, ++n) {   // From the solid to the one that holds it
            auto i = v.find(j->id); if (i == v.end() || !j->good || (i->second.angle == 0 && i->second.distance == 0)) continue;
            gp_Trsf r, s; if (j->turns) r.SetRotation(j->axis, i->second.angle * 3.14159265358979323846 / 180); if (j->slides) s.SetTranslation(gp_Vec(j->axis.Direction()) * i->second.distance);
            t = s * r * t; moved = true;
        }
        if (moved) out[first.body] = t;
    }
    return out;
}
}
