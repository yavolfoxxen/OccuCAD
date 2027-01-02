// SPDX-License-Identifier: LGPL-2.1-or-later
// The fields and the preview of construction planes, axes and points, and the switch of a construction solid.
#include "datum.h"
#include "session_util.h"
namespace vrcad {
void Session::datumFields(Feature& f, const json& c, bool edit) {
    static const std::set<std::string> known = {"cmd", "type", "feature", "live", "kind", "from", "offset", "angle", "along", "solution", "reversed", "move", "hidden"};
    for (auto& [k, x] : c.items()) if (!known.count(k)) bad("A construction object has no field " + k);
    for (auto* k : {"kind", "offset", "angle", "along", "move"}) if (c.contains(k)) f.p[k] = c[k];
    for (auto* k : {"reversed", "hidden"}) if (c.contains(k)) { f.p.erase(k); if (flag(c, k)) f.p[k] = true; }
    if (c.contains("solution")) { f.p.erase("solution"); if (const int n = num(c, "solution")) f.p["solution"] = n; }
    for (auto* k : {"offset", "angle", "along"}) if (f.p.contains(k) && text(f.p, k).empty()) f.p.erase(k);   // An empty text removes a value.
    if (f.p.contains("offset") && text(f.p, "offset") == "0") f.p.erase("offset");
    if (f.p.contains("move") && f.p["move"].is_array() && f.p["move"].empty()) f.p.erase("move");
    datumKind(f.p); size_t pos = doc_.visible(); for (size_t i = 0; i < doc_.features.size(); ++i) if (doc_.features[i].id == f.id) pos = i;
    auto r = result(); auto at = std::find_if(r->steps.begin(), r->steps.end(), [&](auto& q) { return q.first == f.id; });
    if (c.contains("from")) {
        const json from = datumFrom(c["from"], f.p, doc_, pos, [&](int b) -> TopoDS_Shape {   // At a change, the solid before this feature
            if (edit) { if (at == r->steps.begin() || at == r->steps.end()) bad("The body does not exist"); auto& m = std::prev(at)->second; auto i = m.find(b); if (i == m.end()) bad("The body does not exist"); return i->second; }
            auto i = r->bodies.find(b); if (i == r->bodies.end()) bad("The body does not exist"); return i->second.shape; });
        f.p["from"] = from; if (f.p.contains("now")) f.p["now"].erase("from"); if (!c.contains("solution")) f.p.erase("solution");
    }
    if (!f.p.contains("from")) bad("Select something for the construction object");
    // An error now is better than an error in the calculation. The solids that the interface shows are those before a new feature.
    if (edit && at == r->steps.end()) return;
    std::map<int, TopoDS_Shape> b; Moves moves; if (edit) { if (at != r->steps.begin()) { b = std::prev(at)->second; moves = r->moves[size_t(at - r->steps.begin()) - 1]; } } else { for (auto& [i, q] : r->bodies) b[i] = q.shape; if (r->shown) moves = r->moves[r->shown - 1]; }
    for (int i : usesOf(f.p)) if (const Feature* q = doc_.find(i); q && !b.count(i) && !r->planes.count(i) && !q->suppressed) return;   // The worker does not have this object yet.
    json now = json::object(); datumPlace(doc_, f, vars(f.id), r->planes, b, now, moves);
}
json Session::datumPreview(const json& c) {
    Feature f; f.id = doc_.nextId; f.type = "datum"; const int id = num(c, "feature"); if (id) { const Feature* q = doc_.find(id); if (!q || q->type != "datum") bad("The construction object does not exist"); f = *q; }
    auto r = result(); json k = c; datumFields(f, k, id != 0);
    std::map<int, TopoDS_Shape> b; Moves moves; if (id) { auto at = std::find_if(r->steps.begin(), r->steps.end(), [&](auto& q) { return q.first == id; }); if (at == r->steps.end()) bad("The solid is not ready. Try again"); if (at != r->steps.begin()) { b = std::prev(at)->second; moves = r->moves[size_t(at - r->steps.begin()) - 1]; } } else { for (auto& [i, q] : r->bodies) b[i] = q.shape; if (r->shown) moves = r->moves[r->shown - 1]; }
    json now = json::object(); const Datum q = datumPlace(doc_, f, vars(f.id), r->planes, b, now, moves);
    return {{"origin", jv(q.ax.Location().XYZ())}, {"normal", jv(q.ax.Direction().XYZ())}, {"xdir", jv(q.ax.XDirection().XYZ())}, {"size", q.size}, {"solutions", q.solutions}};
}
// The features that select their solid automatically must keep it. If not, a construction solid would lose the features that made it, and a usual solid would get new ones.
void Session::setFrame(int body, bool on) {
    auto r = result();
    for (size_t i = 0; i < r->steps.size(); ++i) {
        Feature* f = doc_.find(r->steps[i].first); if (!f || !kSolid.count(f->type) || num(f->p, "body") || text(f->p, "op") == "new") continue;
        const auto& now = r->steps[i].second; static const std::map<int, TopoDS_Shape> none; const auto& was = i ? r->steps[i - 1].second : none;
        if (now.count(f->id) && !was.empty()) { f->p["op"] = "new"; f->p.erase("auto_body"); continue; }   // It made its own solid beside construction solids.
        for (auto& [id, s] : now) if (auto o = was.find(id); o != was.end() && !o->second.IsSame(s)) { f->p["body"] = id; f->p.erase("auto_body"); break; }
    }
    json o = doc_.solids.value(std::to_string(body), json::object()); o.erase("frame"); if (on) o["frame"] = true; if (o.empty()) doc_.solids.erase(std::to_string(body)); else doc_.solids[std::to_string(body)] = o;
}
}
