// SPDX-License-Identifier: LGPL-2.1-or-later
// The sizes of screws, nuts, bolts and threaded inserts, and what the features make of them.
#include "session_util.h"
namespace vrcad {
BoltShape boltOf(const Feature& f, const std::map<std::string, double>& v) {
    const json& p = f.p; BoltShape b = boltSizes(value(p, "diameter", v)); auto set = [&](const char* k, double& x) { if (p.contains(k)) x = value(p, k, v); };
    set("pitch", b.pitch); set("length", b.length); set("width", b.width); set("height", f.type == "nut" ? b.nut : b.head); set("clearance", b.gap);
    if (b.gap < 0) bad("The gap must be zero or more"); const std::string h = text(p, "head", "hexagon"); if (h != "hexagon" && h != "round") bad("Unknown head: " + h);
    b.round = h == "round"; b.chamfer = !p.contains("chamfer") || flag(p, "chamfer"); b.left = flag(p, "left"); return b;
}
const Screw& screwOf(const json& p) { for (auto& q : kScrews) if (text(p, "screw") == q.name) return q; bad("Unknown screw size: " + text(p, "screw")); }
double insertDepth(const json& p) {
    const Screw& s = screwOf(p); const std::string l = p.contains("insert") ? text(p, "insert") : "long"; if (l != "short" && l != "long") bad("Unknown insert: " + l);
    const double x = l == "short" ? s.insertShort : s.insertLong; if (!x) bad(std::string("The table has no short insert for ") + s.name); return x + 1;
}
HoleSize screwHole(const json& p) {
    const Screw* s = &screwOf(p);
    const std::string fit = p.contains("fit") ? text(p, "fit") : "normal", head = p.contains("head") ? text(p, "head") : "none"; if (fit == "insert") insertDepth(p);
    HoleSize h{fit == "fine" ? s->fine : fit == "normal" ? s->normal : fit == "coarse" ? s->coarse : fit == "thread" ? s->thread : fit == "insert" ? s->insert : 0, 0, 0, false};
    if (!h.d) bad("Unknown fit: " + fit);
    if (head == "counterbore") { h.head = s->bore; h.depth = s->boreDepth; }
    else if (head == "countersink") { h.head = s->sink; h.cone = true; }   // 90 degrees. The kernel calculates the depth.
    else if (head != "none") bad("Unknown head: " + head);
    return h;
}
LidClips lidClips(const json& p, const std::map<std::string, double>& vars) {
    LidClips q; q.width = value(p, "clip_width", vars, "8"); if (!(q.width >= 2 && q.width <= 1000)) bad("The width of a clip must be from 2 to 1000 mm");
    q.thickness = value(p, "clip_thickness", vars, "1.5"); if (!(q.thickness >= 0.5 && q.thickness <= 20)) bad("The thickness of a clip must be from 0.5 to 20 mm");
    q.hook = value(p, "clip_hook", vars, "0.6"); if (!(q.hook >= 0.2 && q.hook <= 5)) bad("The hook of a clip must be from 0.2 to 5 mm");
    q.hidden = flag(p, "clip_hidden");
    if (p.contains("clip_length") && !((q.length = value(p, "clip_length", vars)) > 0)) bad("The length of a clip must be more than zero");
    q.automatic = !p.contains("places") || !p["places"].is_array(); if (!q.automatic) for (auto& x : p["places"]) q.at.push_back({x.at(0), x.at(1)}); return q;
}
LidScrews lidScrews(const json& p, const std::map<std::string, double>& vars) {
    const Screw& s = screwOf(p); const double size = std::atof(s.name + 1); const std::string fit = text(p, "post_fit", "thread"), head = text(p, "head", "none"); LidScrews q;
    auto up = [](double x) { return std::ceil(x * 10 - 1e-9) / 10; }; const double wall = std::max(1.6, size * 0.4); q.through = s.normal;
    if (fit == "thread") { q.hole = s.thread; q.deep = up(3 * size); q.post = up(q.hole + 2 * wall); }
    else if (fit == "insert") { q.hole = s.insert; q.deep = s.insertLong + 1; q.post = up(s.insertOutside + 2 * wall); }
    else if (fit == "nut") { q.hole = s.normal; q.nutWidth = s.nut + 0.4; q.nutHeight = s.nutHeight + 0.4; q.nutAt = up(std::max(2.0, size * 0.8)); q.deep = up(q.nutAt + q.nutHeight + std::max(3.0, size)); q.post = up(q.nutWidth * 2 / std::sqrt(3.0) + 2 * wall); }
    else bad("The hole of a post must be thread, insert or nut");
    if (head == "counterbore") { q.head = s.bore; q.headDepth = s.boreDepth; } else if (head == "countersink") { q.head = s.sink; q.cone = true; } else if (head != "none") bad("Unknown head: " + head);
    if (p.contains("post_depth")) { q.deep = value(p, "post_depth", vars); if (!(q.deep >= 1 && q.deep <= 1000)) bad("The depth of the hole must be from 1 to 1000 mm"); if (fit == "nut" && q.deep < q.nutAt + q.nutHeight) bad("The depth of the hole is too small for the nut"); }
    if (p.contains("post")) { q.post = value(p, "post", vars); const double least = (fit == "nut" ? q.nutWidth * 2 / std::sqrt(3.0) : fit == "insert" ? s.insertOutside : q.hole) + 0.8; if (!(q.post >= least - 1e-9 && q.post <= 1000)) { char b[90]; std::snprintf(b, sizeof b, "The diameter of the post must be %.4g mm or more for this screw", up(least)); bad(b); } }
    q.automatic = !p.contains("places") || !p["places"].is_array(); if (!q.automatic) for (auto& x : p["places"]) q.at.push_back({x.at(0), x.at(1)});
    return q;
}
PostShape postShape(const json& p, const std::map<std::string, double>& vars) {
    PostShape q; q.screw = lidScrews(p, vars); q.height = value(p, "height", vars); q.foot = value(p, "foot", vars, "0"); q.angle = value(p, "nut_angle", vars, "0"); const Screw& s = screwOf(p);
    if (!(q.height >= 1 && q.height <= 1000)) bad("The height of a post must be from 1 to 1000 mm"); if (!(q.foot >= 0 && q.foot <= std::min(q.height, 100.0))) bad("The foot of a post must be from 0 to its height, and 100 mm or less");
    if (p.contains("post_depth")) return q;   // The user wants this depth, also below the post.
    double least = std::atof(s.name + 1); LidScrews& k = q.screw;
    if (k.nutWidth > 0) least = k.nutAt + k.nutHeight; else if (text(p, "post_fit") == "insert") { least = (s.insertShort > 0 ? s.insertShort : s.insertLong) + 1; if (q.height < k.deep - 1e-9) k.deep = least; }
    if (q.height < least - 1e-9) { char b[120]; std::snprintf(b, sizeof b, "The post is too low for this screw. Use a height of %.4g mm or more", std::ceil(least * 10 - 1e-9) / 10); bad(b); }
    k.deep = std::min(k.deep, q.height); return q;
}
}
