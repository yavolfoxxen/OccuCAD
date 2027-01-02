// SPDX-License-Identifier: LGPL-2.1-or-later
// The position of a gear. A gear with "mate" takes its module, its pressure angle and the slant of its teeth from a first gear. It is on a circle around it, and its teeth fit.
#include "session_util.h"
#include <cmath>
#include <numbers>
namespace vrcad {
GearPlace gearPlace(const Document& d, const Feature& f, const std::map<std::string, double>& v, const Moves& moves) {
    const json& p = f.p; GearPlace o; GearShape& g = o.shape; const int mate = num(p, "mate");
    if (mate) {   // The first gear is before this gear in the history. Thus this recursion stops.
        const Feature* q = nullptr; for (auto& k : d.features) { if (k.id == f.id) break; if (k.id == mate) q = &k; }
        if (!q || q->type != "gear") bad("The first gear does not exist before this gear"); const GearPlace first = gearPlace(d, *q, v, moves); g = first.shape; o.ax = o.center = first.ax;
    }
    auto size = [&](const char* k, double def) { if (!p.contains(k)) return def; const double x = value(p, k, v); if (x < 0) bad("The sizes of a gear must not be negative"); return x; };
    const GearShape first = g; if (first.bevel && p.contains("teeth")) bad("The first bevel gear gives the number of teeth of the second one"); const double n = first.bevel ? first.bevel : value(p, "teeth", v); if (std::fabs(n - std::round(n)) > 1e-6) bad("The number of teeth must be a whole number"); g.teeth = (int)std::lround(std::clamp(n, -1e6, 1e6));
    if (!mate) { g.module = value(p, "module", v); g.pressure = value(p, "pressure", v, "20"); g.angle = value(p, "angle", v, "0"); g.helix = value(p, "helix", v, "0"); g.twice = flag(p, "herringbone");
        if (p.contains("bevel")) { const double k = value(p, "bevel", v); if (std::fabs(k - std::round(k)) > 1e-6) bad("The number of teeth must be a whole number"); g.bevel = (int)std::lround(std::clamp(k, 1.0, 1e6)); g.shaft = value(p, "shaft", v, "90"); }
    } else if (first.bevel) g.bevel = first.teeth;
    if (!mate || p.contains("height")) g.height = value(p, "height", v); else if (flag(p, "worm")) g.height = 16 * g.module;
    g.backlash = size("backlash", mate ? first.backlash : 0); g.bore = size("bore", 0); g.rim = size("rim", 0); g.internal = flag(p, "internal"); g.rack = flag(p, "rack"); if (g.rack && g.internal) bad("A rack cannot have its teeth on the inside");
    if (first.rack || first.worm) bad(first.rack ? "A gear cannot be on a circle around a rack" : "A gear cannot be on a circle around a worm"); g.worm = flag(p, "worm"); if (g.worm && !mate) bad("Select a gear for the worm");
    if (!mate) {
        o.ax = basePlane(text(p, "plane", "XY")); o.ax.Translate(position(p, v)); if (flag(p, "down")) o.ax = gp_Ax3(o.ax.Location(), o.ax.Direction().Reversed(), o.ax.XDirection()); o.center = o.ax;
    } else if (first.bevel) {   // The two pitch cones have the same tip, and they touch along a line in the direction "around".
        if (g.internal || g.rack || g.worm) bad("A bevel gear has straight teeth on the outside"); gearSize(g); o.around = value(p, "around", v, "0"); const double rad = std::numbers::pi / 180, way = o.around * rad; const BevelSize a = bevelSize(first), b = bevelSize(g);
        const gp_Vec z(o.ax.Direction()), e = gp_Vec(o.ax.XDirection()) * std::cos(way) + gp_Vec(o.ax.YDirection()) * std::sin(way), up = z * std::cos(g.shaft * rad) - e * std::sin(g.shaft * rad), line = e * std::sin(a.cone) - z * std::cos(a.cone);
        gp_Pnt at = o.ax.Location(); at.Translate(z * a.apex - up * b.apex); o.ax = gp_Ax3(at, gp_Dir(up), gp_Dir(line - up * line.Dot(up))); g.angle = ((o.around - first.angle) * first.teeth - 180) / g.teeth; g.angle = std::fmod(g.angle, 360.0 / std::max(g.teeth, 1)); o.distance = b.apex * std::sin(g.shaft * rad);
    } else if (g.worm) {   // Its axis is perpendicular to the axis of the gear. The diameter comes from the slant of the teeth, so that they have the direction of the thread.
        if (first.internal || g.internal || g.rack || first.twice) bad("A worm needs a gear with slanted teeth on the outside"); const double rad = std::numbers::pi / 180, lead = std::fabs(first.helix) * rad; if (!(lead > 0.5 * rad && lead < 45.001 * rad)) bad("A worm needs a gear with slanted teeth. Use a slant of the teeth from 3 to 20 degrees");
        const double r1 = first.module / std::cos(lead) * first.teeth / 2, r2 = first.module * g.teeth / std::sin(lead) / 2, middle = first.height / 2, hand = first.helix < 0 ? -1 : 1; if (g.teeth > 0 && r2 < 1.75 * first.module) bad("The slant of the teeth is too large for this worm. Use more starts, or a smaller slant");
        g.helix = hand * (90 - std::fabs(first.helix)); g.twice = false; o.around = value(p, "around", v, "0"); o.distance = r1 + r2; const double way = o.around * rad, turn = std::tan(g.helix * rad) / r2;
        const double tooth = std::remainder(first.angle * rad + std::tan(first.helix * rad) / r1 * middle - way, 2 * std::numbers::pi / first.teeth) * r1;   // The nearest tooth of the gear, along the worm. There, the worm has a space.
        const gp_Vec z(o.ax.Direction()), e = gp_Vec(o.ax.XDirection()) * std::cos(way) + gp_Vec(o.ax.YDirection()) * std::sin(way), along = z.Crossed(e); gp_Pnt at = o.ax.Location(); at.Translate(e * o.distance + z * middle - along * (g.height / 2)); o.ax = gp_Ax3(at, gp_Dir(along), gp_Dir(-e));
        g.angle = std::remainder(180.0 / std::max(g.teeth, 1) - turn * (tooth + g.height / 2) / rad, 360.0);
    } else {
        if (first.internal && g.internal) bad("Two gears with internal teeth do not fit together"); const bool ring = first.internal || g.internal; const int a = first.teeth, b = g.teeth;
        if (ring && (first.internal ? a - b : b - a) < 8) bad("The gear inside must have at least 8 teeth less than the ring");
        // The teeth touch at the angle "to", from the center of each gear. There, a tooth of the one is in the middle of a space of the other.
        o.around = value(p, "around", v, "0"); if (!ring) g.helix = -first.helix; if (g.twice && g.helix != 0 && std::fabs(g.height - first.height) > 1e-6) bad("Herringbone gears must have the same height, because the middles of their teeth must be at the same height");
        o.distance = g.module / std::cos(g.helix * std::numbers::pi / 180) * (ring ? std::abs(a - b) : a + b) / 2; const double way = o.around * std::numbers::pi / 180, to = g.internal ? o.around + 180 : o.around;
        if (g.rack) {   // The teeth point to the first gear. A space of the rack is at the nearest tooth of the gear.
            if (ring) bad("A rack does not fit in a ring"); o.distance = g.module / std::cos(g.helix * std::numbers::pi / 180) * a / 2; const double turn = 360.0 / a, pitch = 2 * std::numbers::pi * o.distance / a;
            g.shift = std::remainder(first.angle - o.around, turn) * std::numbers::pi / 180 * o.distance + (b % 2 ? pitch / 2 : 0); g.shift = std::remainder(g.shift, pitch); g.angle = o.around + 90;
        } else { g.angle = ring ? to - ((to - first.angle) * a + 180) / b : o.around + 180 + ((o.around - first.angle) * a - 180) / b; g.angle = std::fmod(g.angle, 360.0 / std::max(b, 1)); }
        o.ax.Translate((gp_Vec(o.ax.XDirection()) * std::cos(way) + gp_Vec(o.ax.YDirection()) * std::sin(way)) * o.distance);
    }
    if (const std::string op = text(p, "op", "new"); op == "new" && moves.count(f.id)) {   // The user moved this gear. The next gear goes with it.
        const gp_Trsf t = moves.at(f.id); if (std::fabs(t.ScaleFactor() - 1) > 1e-9) bad("The first gear has a different scale. Change its module, not its scale"); o.ax.Transform(t); o.center.Transform(t);
    }
    return o;
}
}
