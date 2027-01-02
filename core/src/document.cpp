// SPDX-License-Identifier: LGPL-2.1-or-later
// The document: the version of the file, and how the core reads and writes it.
#include "session_util.h"
#include "measures.h"
#include "datum.h"
namespace vrcad {
json areasJson(const std::vector<AreaRef>& v) { json o = json::array(); for (auto& a : v) o.push_back({{"edges", a.edges}, {"at", {a.at.x, a.at.y}}}); return o; }
std::vector<AreaRef> areasOf(const json& p) { std::vector<AreaRef> v; for (auto& a : refs(p, "areas")) v.push_back({a.at("edges").get<std::set<int>>(), {a.at("at").at(0), a.at("at").at(1)}}); return v; }
// The outline of a text: contours of pieces. A piece is [x, y] for a line, or [control x, control y, x, y] for a curve.
static json outlineJson(const Geometry& g) {
    json o = json::array();
    for (auto& k : g.outline) { json l = json::array(); for (auto& q : k) l.push_back(q.curve ? json{q.c.x, q.c.y, q.p.x, q.p.y} : json{q.p.x, q.p.y}); o.push_back(l); }
    return o;
}
std::vector<std::vector<Geometry::Piece>> outlineFrom(const json& j) {
    std::vector<std::vector<Geometry::Piece>> o; size_t n = 0;
    if (!j.is_array() || j.empty()) bad("The text has no letters");
    for (auto& l : j) {
        if (!l.is_array() || l.size() < 2) bad("The outline of the text is not correct");
        if ((n += l.size()) > 20000) bad("The text is too long");
        std::vector<Geometry::Piece> k;
        for (auto& q : l) {
            if (!q.is_array() || (q.size() != 2 && q.size() != 4)) bad("The outline of the text is not correct");
            for (auto& x : q) if (!x.is_number() || !(std::fabs(x.get<double>()) < 1e6)) bad("The outline of the text is not correct");
            Geometry::Piece e; e.curve = q.size() == 4; if (e.curve) e.c = {q[0], q[1]}; e.p = {q[q.size() - 2], q[q.size() - 1]}; k.push_back(e);
        }
        if (k[0].curve || (k.size() == 2 && !k[1].curve)) bad("The outline of the text is not correct");
        o.push_back(k);
    }
    return o;
}
json sketchJson(const Sketch& s) {
    json g = json::array(), c = json::array();
    for (auto& k : s.geos) {
        json o = {{"id", k.id}, {"t", (int)k.type}, {"v", {k.v[0], k.v[1], k.v[2], k.v[3], k.v[4]}}, {"c", k.construction}};
        if (k.extBody) { o["xb"] = k.extBody; if (k.isCorner()) o["xc"] = cornerJson(k.corner); else o["xe"] = sig(k.ext); if (k.cut) o["xk"] = k.cut; }
        if (!k.pts.empty()) { o["p"] = json::array(); for (V2 q : k.pts) o["p"].push_back(jp(q)); }
        for (int e : {0, 1}) if (k.tan[e].x != 0 || k.tan[e].y != 0) o[e ? "te" : "ts"] = jp(k.tan[e]);
        if (!k.pace.empty()) o["w"] = k.pace;
        if (k.ring) o["ring"] = true;
        if (!k.outline.empty()) { o["tx"] = k.text; o["o"] = outlineJson(k); }
        g.push_back(o);
    }
    for (auto& k : s.cons) {
        c.push_back({{"id", k.id}, {"t", (int)k.type}, {"r", {k.a.geo, k.a.pos, k.b.geo, k.b.pos, k.c.geo, k.c.pos}}, {"e", k.expr}, {"v", k.value}});
        if (k.weak) c.back()["weak"] = true;
        if (k.reference) c.back()["ref"] = true;
        if (!k.name.empty()) c.back()["n"] = k.name;
    }
    json out = {{"geos", g}, {"cons", c}, {"next", s.nextId}};
    for (auto& k : s.faces) if (faceCopyOk(s, k)) out["faces"].push_back({{"b", k.body}, {"f", sig(k.face)}, {"ids", k.ids}});
    return out;
}
static Sketch sketchFrom(const json& j) {
    Sketch s; s.nextId = j.at("next");
    for (auto& o : j.at("geos")) {
        Geometry g; g.id = o.at("id"); int t = o.at("t"); if (t < 0 || t > 5) bad("The file is not correct"); g.type = (Geo)t;
        // The limit is larger than kLargest, because an arc that is almost a line has a very large radius.
        auto check = [](double x) { if (!(std::fabs(x) <= 1e9)) bad("The file is not correct"); };
        for (int i = 0; i < 5; ++i) check(g.v[i] = o.at("v").at(i));
        if (o.contains("xb")) { g.extBody = o["xb"]; if (o.contains("xc")) g.corner = corner(o["xc"]); else g.ext = sig(o.at("xe")); g.cut = o.value("xk", 0) & 3; }
        g.construction = o.at("c"); if (o.contains("p")) for (auto& q : o["p"]) g.pts.push_back(pt(q));
        for (int e : {0, 1}) if (const char* n = e ? "te" : "ts"; o.contains(n)) g.tan[e] = pt(o[n]);
        for (auto& q : g.pts) { check(q.x); check(q.y); }
        for (auto& q : g.tan) { check(q.x); check(q.y); }
        if (o.contains("w")) for (auto& q : o["w"]) { double w = q; if (!(w > 1e-6 && w < 1e6)) bad("The file is not correct"); g.pace.push_back(w); }
        g.ring = g.type == Geo::Spline && o.value("ring", false);
        if (o.contains("o")) { if (g.type != Geo::Line) bad("The file is not correct"); g.text = o.at("tx"); g.outline = outlineFrom(o["o"]); }
        if ((g.type == Geo::Spline && g.pts.size() < 2) || (g.type == Geo::Ellipse && !g.pts.empty() && !g.part())) bad("The file is not correct");
        s.geos.push_back(g);
    }
    for (auto& o : j.at("cons")) {
        Constraint c; c.id = o.at("id"); int t = o.at("t"); if (t < 0 || t > 25) bad("The file is not correct"); c.type = (Con)t; auto& r = o.at("r");
        c.a = {r.at(0), r.at(1)}; c.b = {r.at(2), r.at(3)}; c.c = {r.at(4), r.at(5)}; c.expr = o.at("e"); c.value = o.at("v");
        if (flag(o, "ref")) { c.reference = true; c.expr.clear(); c.name = text(o, "n"); if (!c.name.empty() && !validName(c.name)) bad("The file is not correct"); }
        c.weak = flag(o, "weak");
        s.cons.push_back(c);
    }
    if (j.contains("faces")) for (auto& o : j["faces"]) s.faces.push_back({o.at("b"), sig(o.at("f")), o.at("ids").get<std::vector<int>>()});
    return s;
}
std::string renameIn(const std::string& s, const std::string& a, const std::string& b) {
    std::string r;
    for (size_t i = 0; i < s.size();) {
        if (std::isalpha((unsigned char)s[i]) || s[i] == '_') {
            size_t k = i; while (k < s.size() && (std::isalnum((unsigned char)s[k]) || s[k] == '_')) ++k;
            std::string w = s.substr(i, k - i); size_t q = k; while (q < s.size() && std::isspace((unsigned char)s[q])) ++q;   // "sin (30)" is a function.
            r += w == a && (q >= s.size() || s[q] != '(') ? b : w; i = k;
        } else if (std::isdigit((unsigned char)s[i]) || s[i] == '.') {   // A unit after a number is not a variable.
            while (i < s.size() && (std::isdigit((unsigned char)s[i]) || s[i] == '.')) r += s[i++];
            while (i < s.size() && s[i] == ' ') r += s[i++];
            while (i < s.size() && std::isalpha((unsigned char)s[i])) r += s[i++];
        } else r += s[i++];
    }
    return r;
}
Feature* Document::find(int id) { for (auto& f : features) if (f.id == id) return &f; return nullptr; }
const Feature* Document::find(int id) const { for (auto& f : features) if (f.id == id) return &f; return nullptr; }
size_t Document::visible() const { if (marker) for (size_t i = 0; i < features.size(); ++i) if (features[i].id == marker) return i + 1; return features.size(); }
void Document::show(size_t n) { n = std::max<size_t>(n, 1); marker = n < features.size() ? features[n - 1].id : 0; }
void Document::insert(const Feature& f) { const size_t n = visible(); features.insert(features.begin() + (std::ptrdiff_t)n, f); if (marker) show(n + 1); }
// These features need file version 9. docs/FILE_FORMAT.md, "Versions", has the list for each version.
static const std::set<std::string> kNew9 = {
    "bolt",
    "nut",
    "lid",
    "pins",
    "pipe",
    "fill",
};
// An old app cannot read a file with a higher version. docs/FILE_FORMAT.md, "Versions", has the list.
static int fileVersion(const Document& d) {
    for (auto& f : d.features) if (f.p.contains("to_next") || f.p.contains("to_round") || (f.type != "datum" && f.p.contains("begin")) || f.p.contains("begin_sig") || f.p.contains("begin_datum") || (f.part && fileVersion(f.part->doc()) > 21)) return 22;
    for (auto& f : d.features) if ((f.sketch && std::any_of(f.sketch->cons.begin(), f.sketch->cons.end(), [](auto& k) { return k.type >= Con::Even || (k.type == Con::Perpendicular && k.a.pos != Edge); })) || (f.part && fileVersion(f.part->doc()) > 20)) return 21;
    if (!d.measures.empty() || !d.views.empty()) return 20;
    for (auto& f : d.features) if (f.type == "screws" || (f.part && fileVersion(f.part->doc()) > 19)) return 20;
    for (auto& s : d.sculptures) if (s.format > 3) return 19;
    for (auto& f : d.features) if (f.part && fileVersion(f.part->doc()) > 18) return 19;
    auto needs18 = [&](const Sketch& s) {
        return std::any_of(s.geos.begin(), s.geos.end(), [&](auto& g) { return g.extBody && isDatum(d, g.extBody); }) || std::any_of(s.cons.begin(), s.cons.end(), [](auto& k) { return k.type >= Con::Gap; });
    };
    auto rows = [](const Feature& f) { return f.p.contains("skip") || (f.type == "fillet" && f.p.contains("radius2")) || (f.type == "linear" && (f.p.contains("count2") || f.p.contains("full") || f.p.contains("both"))); };
    for (auto& f : d.features) if ((f.sketch && needs18(*f.sketch)) || rows(f) || (f.part && fileVersion(f.part->doc()) > 17)) return 18;
    if (!frames(d).empty()) return 17;
    for (auto& f : d.features) if (f.type == "datum" || (f.part && fileVersion(f.part->doc()) > 16)) return 17;
    for (auto& f : d.features) if (f.type == "remove" || (f.part && fileVersion(f.part->doc()) > 15)) return 16;
    for (auto& v : d.vars) if (newFunction(v.expr)) return 15;
    for (auto& x : d.joints) if (const int g = num(x, "gear")) for (auto& y : d.joints) if ((y["id"] == x["id"] || y["id"] == g) && y["kind"] == "slide") return 15;
    for (auto& f : d.features) {
        bool found = false; eachExpr(f.type, f.p, [&](const json& x, const std::string&) { found |= x.is_string() && newFunction(x.get<std::string>()); });
        if (f.sketch) for (auto& k : f.sketch->cons) found |= newFunction(k.expr);
        if (found || (f.type == "gear" && (num(f.p, "mate") || f.p.contains("helix") || f.p.contains("bevel") || flag(f.p, "herringbone") || flag(f.p, "rack"))) || (f.part && fileVersion(f.part->doc()) > 14)) return 15;
    }
    for (auto& f : d.features) if ((f.sketch && std::any_of(f.sketch->faces.begin(), f.sketch->faces.end(), [&](auto& k) { return faceCopyOk(*f.sketch, k); })) || (f.part && fileVersion(f.part->doc()) > 13)) return 14;
    for (auto& s : d.sculptures) if (s.format > 2) return 14;
    for (auto& f : d.features) if (f.type == "screw_post" || (f.part && fileVersion(f.part->doc()) > 12)) return 13;
    for (auto& f : d.features) if ((f.type == "lid" && text(f.p, "kind", "edge") == "clips") || (f.part && fileVersion(f.part->doc()) > 11)) return 12;
    for (auto& f : d.features) if (f.type == "wrap" || f.type == "hinge" || f.type == "grid_box" || (f.type == "fill" && (text(f.p, "shape") == "grip" || (f.p.contains("face_sigs") && f.p["face_sigs"][0].value("k", 11) != 11))) || (f.part && fileVersion(f.part->doc()) > 10)) return 11;
    for (auto& f : d.features) if (f.type == "lid" && text(f.p, "kind", "edge") == "screws") return 10;
    for (auto& f : d.features) if (f.part && fileVersion(f.part->doc()) > 9) return fileVersion(f.part->doc());
    for (auto& f : d.features) if (kNew9.count(f.type)) return 9;
    for (auto& s : d.sculptures) if (s.format > 1) return 9;
    // Version 9: one line for each type or field
    for (auto& f : d.features) if (f.type == "boolean" && (f.p.contains("clearance") || f.p.contains("exit"))) return 9;
    for (auto& f : d.features) if (f.type == "thread" && f.p.contains("clearance")) return 9;
    for (auto& f : d.features) if (f.part) return 9;
    for (auto& f : d.features) for (auto* k : {"path_sigs", "twist", "scale_end", "orientation"}) if (f.p.contains(k)) return 8;
    if (!d.sculptures.empty()) return 7;   // An older app would remove the sculptures.
    for (auto& f : d.features) { if (f.type == "scale" || f.type == "gear" || f.type == "mesh" || f.type == "point_pattern" || f.p.contains("plane_sig2") || (f.type == "chamfer" && (f.p.contains("radius2") || f.p.contains("angle")))) return 7; if (f.type == "sketch") for (auto* k : {"mid_sig", "round", "across_sig", "across_sketch"}) if (f.p.contains(k)) return 7; if (f.sketch) for (auto& g : f.sketch->geos) if (g.part()) return 7; }
    for (auto& f : d.features) if (f.p.contains("taper") || f.p.contains("more")) return 7;
    for (auto& f : d.features) if (f.type == "loft") for (int i : sectionsOf(f.p)) if (auto* k = d.find(i); k && k->sketch && onlyPoint(*k->sketch)) return 7;
    for (auto& f : d.features) if (f.sketch) for (auto& g : f.sketch->geos) if (g.isSection()) return 6;
    for (auto& f : d.features) if (f.sketch) for (auto* k : {"home", "follows"}) if (f.p.contains(k)) return 6;
    for (auto& f : d.features) if (f.sketch) for (auto& k : f.sketch->cons) if (k.reference) return 6;
    for (auto& f : d.features) if (f.type == "remove_faces" || f.type == "move_faces" || f.type == "place" || f.type == "split" || text(f.p, "fit") == "insert") return 6;
    for (auto& f : d.features) if (f.type == "rib" || f.p.contains("thin")) return 6;
    for (auto& f : d.features) if (f.sketch) for (auto& g : f.sketch->geos) if (g.ring) return 6;
    for (auto& f : d.features) for (auto* k : {"length2", "through2", "to_sig2", "gap", "gap2", "angle2", "nut"}) if (f.p.contains(k)) return 6;
    for (auto& f : d.features) if (f.sketch) for (auto& k : f.sketch->cons) if (k.type == Con::Shifted) return 5;
    for (auto& f : d.features) if (f.type == "copy" || (kPattern.count(f.type) && text(f.p, "op") == "new") || f.p.contains("sources") || f.p.contains("areas")) return 5;
    for (auto& f : d.features) {
        if (f.p.contains("screw") || f.type == "transform" || f.p.contains("plane_sig") || f.p.contains("axis_sig")) return 4;
        if (f.p.contains("at")) for (auto& x : f.p["at"]) if (x.is_string()) return 4;
    }
    for (auto& f : d.features) {
        if (f.type == "path_pattern" || f.type == "draft" || f.type == "helix" || f.type == "thread" || f.type == "import" || flag(f.p, "down")) return 3;
        if (f.sketch) { if (f.p.contains("angle") || f.p.contains("points") || f.p.contains("corners")) return 3; for (auto& g : f.sketch->geos) if (g.isCorner() || g.cut || !g.outline.empty()) return 3; for (auto& k : f.sketch->cons) if (k.type == Con::Rotated || (k.type == Con::Distance && k.a.geo && k.b.geo && k.a.pos == Edge && k.b.pos == Edge && f.sketch->geo(k.a.geo) && f.sketch->geo(k.a.geo)->type != Geo::Point)) return 3; }
    }
    for (auto& f : d.features) if (flag(f.p, "auto_body")) return 2;
    for (auto& f : d.features) if (f.sketch) {
        for (auto& g : f.sketch->geos) if (g.type == Geo::Ellipse || !g.pace.empty() || g.tan[0].x != 0 || g.tan[0].y != 0 || g.tan[1].x != 0 || g.tan[1].y != 0) return 2;
        for (auto& k : f.sketch->cons) if (k.type == Con::PointOnObject) if (auto* g = f.sketch->geo(k.b.geo); g && g->type == Geo::Spline) return 2;
    }
    return 1;
}
json documentToJson(const Document& d) {
    json v = json::array(), f = json::array();
    for (auto& x : d.vars) v.push_back({x.name, x.expr});
    for (auto& x : d.features) { json o = {{"id", x.id}, {"type", x.type}, {"name", x.name}, {"off", x.suppressed}, {"p", x.p}}; if (x.sketch) o["sketch"] = sketchJson(*x.sketch); if (x.part) o["part"] = documentToJson(x.part->doc()); else if (x.solid) o["brep"] = x.solid->brep(); if (x.cage) o["mesh"] = cageJson(*x.cage, true); f.push_back(o); }
    json out = {{"format", "vrcad"}, {"version", fileVersion(d)}, {"vars", v}, {"features", f}, {"next", d.nextId}}; if (d.marker) out["marker"] = d.marker;
    if (!d.scan.empty()) out["scan"] = d.scan;
    if (!d.solids.empty()) out["solids"] = d.solids;
    if (!d.plate.empty()) out["plate"] = d.plate;
    if (!d.joints.empty()) out["joints"] = d.joints;
    if (!d.measures.empty()) out["measures"] = d.measures;
    if (!d.views.empty()) out["views"] = d.views;
    for (auto& s : d.sculptures) { json o = {{"id", s.id}, {"name", s.name}, {"data", *s.data}}; if (!s.color.empty()) o["color"] = s.color; if (s.hidden) o["hidden"] = true; if (s.format > 1) o["format"] = s.format; if (!s.how.empty()) o["how"] = s.how; if (!s.replaces.empty()) o["replaces"] = s.replaces; out["sculptures"].push_back(std::move(o)); }
    for (auto& p : d.pictures) { json o = {{"sketch", p.sketch}, {"data", *p.data}, {"at", {p.x, p.y, p.w, p.h, p.angle}}, {"strength", p.strength}}; if (p.hidden) o["hidden"] = true; if (p.eye > 0) o["camera"] = {p.eyeX, p.eyeY, p.eye}; if (!p.sizes.empty()) o["sizes"] = sizesOf(p); out["pictures"].push_back(std::move(o)); }
    return out;
}
json scanLink(const json& j) {
    if (!j.is_object()) bad("The link to the scan is not correct");
    const std::string file = text(j, "file"); if (file.empty()) return json::object();
    if (file.find_first_of("/\\") != std::string::npos || file == "." || file == "..") bad("Give the name of the scan file without a folder");
    json at = {0.0, 0.0, 0.0};
    if (j.contains("origin")) {
        if (!j["origin"].is_array() || j["origin"].size() != 3) bad("The origin of the scan must have three numbers");
        for (int i = 0; i < 3; ++i) { if (!j["origin"][i].is_number() || !std::isfinite(j["origin"][i].get<double>())) bad("The origin of the scan must have three numbers"); at[i] = j["origin"][i].get<double>(); }
    }
    return {{"file", file}, {"unit", text(j, "unit")}, {"origin", at}};
}
json solidLook(const json& j) {
    json o = json::object(); if (!j.is_object()) bad("The data of the solid is not correct");
    if (const std::string n = text(j, "name"); !n.empty()) { if (n.size() > 100) bad("The name is too long"); o["name"] = n; }
    if (std::string c = text(j, "color"); !c.empty()) {
        if (c.size() != 7 || c[0] != '#' || c.find_first_not_of("0123456789abcdefABCDEF", 1) != std::string::npos) bad("The color must be a text such as #40a0ff");
        for (auto& x : c) x = (char)std::tolower((unsigned char)x); o["color"] = c;
    }
    if (flag(j, "hidden")) o["hidden"] = true;
    if (flag(j, "frame")) o["frame"] = true;
    if (const std::string n = text(j, "material"); !n.empty()) { if (n.size() > 100) bad("The name is too long"); o["material"] = n; }
    if (j.contains("density") && !j["density"].is_null()) { if (!j["density"].is_number() || !(j["density"].get<double>() >= 0 && j["density"].get<double>() <= 100)) bad("The density must be from 0 to 100 grams for each cubic centimetre"); if (j["density"].get<double>() > 0) o["density"] = j["density"]; }
    if (j.contains("print")) { sig(j["print"].at("sig")); if (j["print"].contains("t")) trsf(j["print"]["t"]); o["print"] = j["print"]; }
    return o;
}
static std::shared_ptr<const std::string> base64(std::string s, const std::string& what, size_t most) {
    if (s.empty() || s.size() > most) bad("The " + what + " is too large");
    static const std::array<bool, 256> good = [] { std::array<bool, 256> g{}; for (const char c : std::string("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/=")) g[(unsigned char)c] = true; return g; }();
    bool all = true; for (const char c : s) all &= good[(unsigned char)c];
    if (!all) bad("The data of the " + what + " is not correct");
    return std::make_shared<const std::string>(std::move(s));
}
std::shared_ptr<const std::string> base64(const json& j, const std::string& what, size_t most) {
    if (!j.is_string()) bad("The data of the " + what + " is not correct");
    return base64(j.get<std::string>(), what, most);
}
constexpr size_t kSculptMost = 200u << 20;   // The clay has its own limit, which is lower.
std::shared_ptr<const std::string> sculptData(const json& j) { return base64(j, "sculpture", kSculptMost); }
std::shared_ptr<const std::string> sculptFile(const std::string& path) { return base64(readFile(path), "sculpture", kSculptMost); }
json jointData(const json& j) {
    json o = json::object(); if (!j.is_object()) bad("The data of the joint is not correct");
    for (auto* k : {"id", "body", "to", "on"}) { if (!j.contains(k) || !j[k].is_number_integer()) bad("The data of the joint is not correct"); o[k] = j[k]; }
    const std::string kind = text(j, "kind"); if (kind != "hinge" && kind != "slide" && kind != "cylinder") bad("The joint must be hinge, slide or cylinder"); o["kind"] = kind;
    for (auto* k : {"angle", "distance"}) if (j.contains(k) && !j[k].empty()) {
        const json& l = j[k]; if (!l.is_array() || l.size() != 2) bad("A limit must have two numbers"); for (auto& v : l) if (!v.is_number() || !std::isfinite(v.get<double>()) || std::fabs(v.get<double>()) > 1e5) bad("A limit must have two numbers");
        if (!(l[0].get<double>() <= l[1].get<double>())) bad("The first limit must be smaller than the second limit"); o[k] = l;
    }
    if (flag(j, "flip")) o["flip"] = true;
    if (num(j, "gear")) o["gear"] = num(j, "gear");
    if (j.contains("ratio")) { if (!j["ratio"].is_number() || !(std::fabs(j["ratio"].get<double>()) <= 1e4)) bad("The ratio is not correct"); if (std::fabs(j["ratio"].get<double>()) > 1e-4) o["ratio"] = j["ratio"]; }
    sig(j.at("sig")); trsf(j.at("t")); o["sig"] = j["sig"]; o["t"] = j["t"]; o["face"] = flag(j, "face"); return o;
}
json platePlaces(const json& j) {
    json out = json::object(); if (!j.is_object()) bad("The data of the print plate is not correct");
    for (auto& [k, x] : j.items()) {
        if (k.empty() || k.size() > 9 || k.find_first_not_of("0123456789") != std::string::npos || !x.is_array()) bad("The data of the print plate is not correct");
        if (x.size() > kMostCopies) bad("An object can have 100 copies or less");
        for (auto& p : x) { if (!p.is_array() || p.size() != 3) bad("The data of the print plate is not correct"); for (auto& v : p) if (!v.is_number() || !std::isfinite(v.get<double>()) || std::fabs(v.get<double>()) > 1e5) bad("The data of the print plate is not correct"); }
        out[k] = x;
    }
    return out;
}
int sculptFormat(const json& j) { if (!j.contains("format")) return 1; if (!j["format"].is_number_integer()) bad("The format of the sculpture is not correct"); const auto n = j["format"].get<int64_t>(); if (n < 1 || n > 1000) bad("The format of the sculpture is not correct"); return int(n); }
void sculptureUse(const json& j, Sculpture& s) {
    if (j.contains("how")) { s.how = text(j, "how"); if (s.how != "" && s.how != "add" && s.how != "cut" && s.how != "common") bad("This function of the sculpture is not known"); }
    if (j.contains("replaces")) { s.replaces = j["replaces"].get<std::vector<int>>(); if (s.replaces.size() > 1000) bad("The sculpture replaces too many solids"); }
}
Document documentFromJson(const json& j, int level) {
    if (level > Inserted::kMostLevels) bad("The part has too many parts in parts");
    if (j.value("format", "") != "vrcad") bad("This is not a VR CAD file");
    if (j.at("version").get<int>() > 22) bad("The file is from a newer version of the app");
    Document d; d.nextId = j.at("next");
    for (auto& v : j.at("vars")) d.vars.push_back({v.at(0), v.at(1)});
    for (auto& o : j.at("features")) {
        Feature f; f.id = o.at("id"); f.type = o.at("type"); f.name = o.at("name"); f.suppressed = o.at("off"); f.p = o.at("p");
        if (!kNames.count(f.type)) bad("Unknown feature: " + f.type);
        if (!f.p.is_object() || (f.p.contains("now") && !f.p["now"].is_object())) bad("The file is damaged");
        if ((f.p.contains("face_sig") || f.p.contains("edge_sig") || f.p.contains("across_sig") || f.p.contains("corners") || f.p.contains("datum")) && !f.p.contains("frame") && !f.p.contains("start")) bad("The file is damaged");
        for (auto* k : {"frame", "start", "home"}) if (f.p.contains(k)) try { fromFrame(f.p[k]); } catch (...) { bad("The file is damaged"); }
        if (f.type == "sketch") f.sketch = std::make_shared<Sketch>(sketchFrom(o.at("sketch")));
        if (f.type == "import" && o.contains("part")) {
            f.part = Inserted::make(documentFromJson(o["part"], level + 1));
            if (f.p.contains("set")) { if (!f.p["set"].is_object()) bad("The file is damaged"); for (auto& [k, x] : f.p["set"].items()) if (!x.is_string()) bad("The file is damaged"); }
        } else if (f.type == "import") f.solid = std::make_shared<Imported>("", o.at("brep").get<std::string>());
        if (f.type == "datum") datumCheck(f.p);
        if (f.type == "mesh") f.cage = cageFrom(o.at("mesh"));
        if (f.p.contains("follows")) if (const Feature* q = d.find(num(f.p, "follows")); !f.sketch || !q || !q->sketch) bad("The file is damaged");
        d.features.push_back(f);
    }
    if (j.contains("scan")) d.scan = scanLink(j["scan"]);
    if (j.contains("sculptures")) for (auto& x : j["sculptures"]) {
        const json look = solidLook(x); Sculpture s{x.at("id").get<int>(), text(look, "name"), text(look, "color"), flag(look, "hidden"), sculptData(x.at("data")), "", {}, sculptFormat(x), ++sculptStamp}; sculptureUse(x, s);
        if (s.id < 1 || s.id >= d.nextId || d.find(s.id) || std::any_of(d.sculptures.begin(), d.sculptures.end(), [&](auto& q) { return q.id == s.id; })) bad("The file is damaged");
        d.sculptures.push_back(std::move(s));
    }
    if (j.contains("pictures")) for (auto& x : j["pictures"]) {
        const json& at = x.at("at"); if (!at.is_array() || at.size() != 5) bad("The file is damaged");
        Picture p{x.at("sketch").get<int>(), pictureData(x.at("data")), at[0].get<double>(), at[1].get<double>(), at[2].get<double>(), at[3].get<double>(), at[4].get<double>(), x.value("strength", 0.6), flag(x, "hidden"), ++sculptStamp}; checkPicture(p); if (x.contains("camera")) readCamera(p, x["camera"]); if (x.contains("sizes")) readSizes(p, x["sizes"]);
        const Feature* f = d.find(p.sketch); if (!f || !f->sketch || std::any_of(d.pictures.begin(), d.pictures.end(), [&](auto& q) { return q.sketch == p.sketch; })) bad("The file is damaged");
        d.pictures.push_back(std::move(p));
    }
    if (j.contains("solids")) for (auto& [k, x] : j["solids"].items()) { if (k.empty() || k.size() > 9 || k.find_first_not_of("0123456789") != std::string::npos) bad("The file is damaged"); if (json o = solidLook(x); !o.empty()) d.solids[k] = o; }
    if (j.contains("joints")) {
        if (!j["joints"].is_array() || j["joints"].size() > 1000) bad("The file is damaged"); std::set<int> seen;
        for (auto& x : j["joints"]) { json o = jointData(x); const int id = o["id"]; if (id < 1 || id >= d.nextId || d.find(id) || !seen.insert(id).second) bad("The file is damaged"); d.joints.push_back(std::move(o)); }
    }
    if (j.contains("measures")) {
        if (!j["measures"].is_array() || j["measures"].size() > 500) bad("The file is damaged"); std::set<int> seen;
        for (auto& x : j["measures"]) { json o = measureData(x); const int id = o["id"]; if (id < 1 || id >= d.nextId || d.find(id) || !seen.insert(id).second || measureOf(d, o["name"])) bad("The file is damaged"); d.measures.push_back(std::move(o)); }
    }
    if (j.contains("views")) { if (!j["views"].is_array() || j["views"].size() > 100) bad("The file is damaged"); for (auto& x : j["views"]) d.views.push_back(viewData(x)); }
    if (j.contains("plate")) d.plate = platePlaces(j["plate"]);
    d.marker = j.value("marker", 0); d.show(d.visible());
    return d;
}
}
