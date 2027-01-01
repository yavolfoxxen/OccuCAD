// SPDX-License-Identifier: LGPL-2.1-or-later
// The pictures on the sketches: their place, their scale, the camera and the measured sizes.
#include "session_util.h"
namespace vrcad {
json sizesOf(const Picture& p) { json out = json::array(); for (auto& s : p.sizes) { json o = {{"at", {s.at[0], s.at[1], s.at[2], s.at[3]}}}; if (s.circle) o["circle"] = true; if (s.real > 0) o["real"] = s.real; if (s.use) o["use"] = true; out.push_back(std::move(o)); } return out; }
std::shared_ptr<const std::string> pictureData(const json& j) { return base64(j, "picture", 16u << 20); }
void checkPicture(Picture& p) {
    for (double k : {p.x, p.y, p.w, p.h, p.angle, p.strength}) if (!std::isfinite(k)) bad("The position of the picture is not correct");
    if (std::fabs(p.x) > 1e6 || std::fabs(p.y) > 1e6 || std::max(p.w, p.h) > 1e5) bad("The picture is too large or too far away");
    if (std::min(p.w, p.h) < 0.01) bad("The picture is too small");
    p.angle = std::remainder(p.angle, 360.0); p.strength = std::clamp(p.strength, 0.05, 1.0);
}
void readSizes(Picture& p, const json& c) {
    if (!c.is_array() || c.size() > 200) bad("The sizes of the picture are not correct");
    std::vector<Picture::Size> out;
    for (auto& q : c) {
        Picture::Size s{{}, false, 0, false}; const auto fine = [&](const json& v, double most) { return v.is_number() && std::fabs(v.get<double>()) <= most; };
        if (!q.is_object() || !q.contains("at") || !q["at"].is_array() || q["at"].size() != 4) bad("The sizes of the picture are not correct");
        for (size_t i = 0; i < 4; ++i) { if (!fine(q["at"][i], 10)) bad("The sizes of the picture are not correct"); s.at[i] = q["at"][i]; }
        if (q.contains("real")) { if (!fine(q["real"], 1e6) || q["real"].get<double>() < 0) bad("The sizes of the picture are not correct"); s.real = q["real"]; }
        s.circle = flag(q, "circle"); s.use = flag(q, "use") && s.real > 0; out.push_back(s);
    }
    p.sizes = std::move(out);
}
void readCamera(Picture& p, const json& c) {
    if (!c.is_array() || c.size() != 3 || !c[0].is_number() || !c[1].is_number() || !c[2].is_number()) bad("The position of the camera is not correct");
    p.eyeX = c[0]; p.eyeY = c[1]; p.eye = c[2]; if (!(std::fabs(p.eyeX) < 1e3 && std::fabs(p.eyeY) < 1e3 && p.eye >= 0 && p.eye < 1e3)) bad("The position of the camera is not correct");
}
void liftPicture(Picture& p, double up) {
    if (!(p.eye > 0) || up == 0) return;
    const double far = p.eye * p.w, k = (far - up) / far, t = p.angle * M_PI / 180; if (!(k > 0.05)) bad("The plane is too near to the camera of the picture");
    const double x = (p.eyeX * std::cos(t) - p.eyeY * std::sin(t)) * p.w, y = (p.eyeX * std::sin(t) + p.eyeY * std::cos(t)) * p.w;
    p.x += x * (1 - k); p.y += y * (1 - k); p.w *= k; p.h *= k; checkPicture(p);
}
// A picture has no effect on the solids or on the curves. Without "sketch", the command is for the open sketch.
json Session::pictureCmd(const std::string& op, const json& c) {
    const int id = c.contains("sketch") ? num(c, "sketch") : active_; const Feature* f = doc_.find(id); if (!f || !f->sketch) bad("Select a sketch for the picture");
    auto it = std::find_if(doc_.pictures.begin(), doc_.pictures.end(), [&](auto& p) { return p.sketch == id; }); const bool have = it != doc_.pictures.end();
    auto number = [&](const char* k, double& to) { if (c.contains(k)) { if (!c[k].is_number()) bad("The position of the picture is not correct"); to = c[k].get<double>(); } };
    if (op == "set") {
        Picture p; if (have) p = *it; p.sketch = id;
        if (c.contains("data")) { p.data = pictureData(c["data"]); p.stamp = ++sculptStamp; } else if (!have) bad("The sketch has no picture");
        number("x", p.x); number("y", p.y); number("width", p.w); number("height", p.h); number("angle", p.angle); number("strength", p.strength); if (c.contains("hidden")) p.hidden = flag(c, "hidden");
        if (c.contains("camera")) readCamera(p, c["camera"]); else if (c.contains("data")) p.eye = 0; if (c.contains("sizes")) readSizes(p, c["sizes"]); else if (c.contains("data")) p.sizes.clear();
        checkPicture(p); if (have) *it = p; else doc_.pictures.push_back(p); return {{"sketch", id}, {"stamp", p.stamp}};
    }
    if (!have) bad("The sketch has no picture");
    if (op == "get") return {{"data", *it->data}};
    if (op == "delete") { doc_.pictures.erase(it); return json::object(); }
    if (op == "copy") {   // The same picture on a new sketch, on a parallel plane
        if (hidden(id)) bad("The sketch is after the marker in the history. Move the marker first");
        Feature n; n.id = doc_.nextId; n.type = "sketch"; n.sketch = std::make_shared<Sketch>(); int k = 1; for (auto& x : doc_.features) k += x.type == "sketch"; n.name = "Sketch " + std::to_string(k);
        n.p = f->p; for (auto* q : {"follows", "home"}) n.p.erase(q);
        const double up = value(c, "distance", vars(f->id)); const std::string was = text(f->p, "offset"), by = text(c, "distance"), sign = flag(f->p, "over") ? " - " : " + ";   // "over": the front is on the other side.
        n.p["offset"] = (was.empty() ? "0" : "(" + was + ")") + sign + "(" + by + ")"; if (was.empty() && sign == " + ") n.p["offset"] = by; value(n.p, "offset", vars(f->id));
        Picture p = *it; p.sketch = n.id; p.hidden = false; p.sizes.clear(); liftPicture(p, up); ++doc_.nextId; doc_.insert(n); doc_.pictures.push_back(p); return {{"sketch", n.id}, {"scaled", p.eye > 0}};
    }
    if (op == "fit") {   // The user knows two points of the picture: a and b.
        const V2 a = pt(c.at("a")), b = pt(c.at("b")); const double x = b.x - a.x, y = b.y - a.y, now = std::hypot(x, y); if (!(now > 1e-6)) bad("The two points are at the same position");
        Picture p = *it; const std::string how = text(c, "how");
        if (how == "move") { p.x += x; p.y += y; }
        else if (how == "size") { const double k = value(c, "distance", vars()) / now; if (!(k > 0)) bad("The distance must be more than 0"); p.x = a.x + (p.x - a.x) * k; p.y = a.y + (p.y - a.y) * k; p.w *= k; p.h *= k; }
        else if (how == "level") {   // The line from a to b becomes horizontal or vertical.
            const double was = std::atan2(y, x), t = std::round(was / (M_PI / 2)) * (M_PI / 2) - was, u = p.x - a.x, v = p.y - a.y; p.x = a.x + u * std::cos(t) - v * std::sin(t); p.y = a.y + u * std::sin(t) + v * std::cos(t); p.angle += t * 180 / M_PI;
        } else bad("Unknown command");
        checkPicture(p); *it = p; return json::object();
    }
    bad("Unknown command");
}
}
