// SPDX-License-Identifier: LGPL-2.1-or-later
// A saved part in the open part. It keeps its own features and variables.
#include "session_util.h"
#include "datum.h"
namespace vrcad {
std::map<std::string, double> setOf(const json& p, const std::map<std::string, double>& vars) {
    std::map<std::string, double> o; if (p.contains("set")) for (auto& [k, x] : p["set"].items()) o[k] = value(p["set"], k.c_str(), vars); return o;
}
void setValues(Feature& f, const json& set) {   // An empty text gives the value of the saved part again.
    if (!f.part) bad("Only an inserted part has its own variables"); if (!set.is_object()) bad("The values must have names");
    json o = f.p.value("set", json::object());
    for (auto& [k, x] : set.items()) {
        if (std::none_of(f.part->doc().vars.begin(), f.part->doc().vars.end(), [&, n = k](auto& v) { return v.name == n; })) bad("The inserted part has no variable " + k);
        const std::string e = text(json{{"x", x}}, "x"); if (e.empty()) o.erase(k); else o[k] = e;
    }
    if (o.empty()) f.p.erase("set"); else f.p["set"] = o;
}
// ---------------------------------------------------------------- Inserted parts
static std::atomic<int> partCount{0};
Inserted::Inserted(Document d) : id(++partCount), doc_(std::move(d)) {
    doc_.sculptures.clear(); doc_.pictures.clear(); doc_.scan = json::object(); { json k = json::object(); for (auto& q : frames(doc_)) k[q.get<std::string>()] = {{"frame", true}}; doc_.solids = k; } doc_.plate = json::object(); doc_.joints = json::array(); doc_.views = json::array();
    for (auto& f : doc_.features) if (f.part) levels_ = std::max(levels_, f.part->levels() + 1);
}
std::shared_ptr<Inserted> Inserted::make(Document d) {
    static std::mutex m; static std::multimap<size_t, std::weak_ptr<Inserted>> all;
    auto p = std::make_shared<Inserted>(std::move(d)); const std::string t = documentToJson(p->doc_).dump(); const size_t h = std::hash<std::string>()(t);
    std::lock_guard<std::mutex> l(m); std::erase_if(all, [](auto& k) { return k.second.expired(); });
    for (auto [i, end] = all.equal_range(h); i != end; ++i) if (auto q = i->second.lock(); q && documentToJson(q->doc_).dump() == t) return q;
    all.emplace(h, p); return p;
}
Document Inserted::with(const std::map<std::string, double>& set) const {
    Document d = doc_; for (auto& v : d.vars) if (auto i = set.find(v.name); i != set.end()) { char b[400]; std::snprintf(b, sizeof b, "%.12f", i->second); v.expr = b; }   // A double has 309 digits or less before the point.
    return d;
}
std::map<std::string, double> Inserted::vars(const std::map<std::string, double>& set) const {
    std::map<std::string, double> v; std::string e; if (!evalVariables(with(set).vars, v, e)) bad(e); return v;
}
TopoDS_Shape Inserted::shape(const std::map<std::string, double>& set) {
    std::lock_guard<std::mutex> l(m_);
    auto stopped = [] { Stop* s = stopNow(); return s && s->why() != Stop::No; };
    for (auto& k : done_) if (k.first == set) return ownEdges(k.second);   // Two threads can use this part at the same time.
    vars(set); const Document d = with(set); run_.compare = false; Result r = run_.run(d, nullptr, 0, -1);
    // The file has the faces and edges for its own sizes. If a feature does not find them, calculate the part with these sizes first. Then the evaluator compares the solids.
    // This is only for an error, so that a part from an older version does not change.
    if (!set.empty() && !r.errors.empty() && !stopped()) { again_.run(doc_, nullptr, 0, -1); if (!stopped()) if (Result q = again_.run(d, nullptr, 0, -1); q.errors.empty()) r = q; }
    if (stopped()) bad("The calculation stopped");
    for (auto& f : d.features) if (auto e = r.errors.find(f.id); e != r.errors.end()) bad("Error in the inserted part, in " + f.name + ": " + e->second);
    std::vector<TopoDS_Shape> v; for (auto& [id, b] : r.bodies) if (!isFrame(d, id)) for (TopExp_Explorer e(b.shape, TopAbs_SOLID); e.More(); e.Next()) v.push_back(e.Current());
    if (v.empty()) bad("The saved part has no solid");
    TopoDS_Shape o = v[0]; if (v.size() > 1) { TopoDS_Compound c; BRep_Builder b; b.MakeCompound(c); for (auto& s : v) b.Add(c, s); o = c; }
    done_.push_back({set, o}); if (done_.size() > 8) done_.pop_front(); return ownEdges(o);
}
std::shared_ptr<Inserted> readPart(const std::string& path) {
    json j = json::parse(readFile(path), nullptr, false); if (j.is_discarded()) bad("The file is damaged");
    std::shared_ptr<Inserted> p; try { p = Inserted::make(documentFromJson(j)); } catch (const KernelError&) { throw; } catch (const std::exception&) { bad("The file is damaged"); }
    if (p->levels() > Inserted::kMostLevels) bad("The saved part has too many parts in parts"); return p;
}
}
