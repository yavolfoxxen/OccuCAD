// SPDX-License-Identifier: LGPL-2.1-or-later
// The session: the threads, the undo steps, and the general commands.
#include "session_util.h"
#include "measures.h"
#include "datum.h"
#ifdef __linux__
#include <fcntl.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <numbers>
#endif
namespace vrcad {
// ---------------------------------------------------------------- Session
Session::Session() { worker_ = std::thread([this] { loop(); }); }
Session::~Session() {
    if (writer_.joinable()) { { std::lock_guard<std::mutex> l(writeLock_); writeStop_ = true; } writeCv_.notify_all(); writer_.join(); }   // It completes the last file first.
    { std::lock_guard<std::mutex> l(m_); stop_ = true; ++newest_; } cv_.notify_all(); worker_.join();
}
static void lowPriority() {   // The other threads use all processors. A low priority keeps the frame rate of the headset.
#ifdef __linux__
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 10);
#endif
}
static void writeDocument(const Document& d, const std::string& path) {   // A file that is not complete never replaces the old file.
    const std::string tmp = path + ".tmp";
    { std::ofstream f(tmp, std::ios::binary); f << documentToJson(d).dump(); f.flush(); if (!f) bad("The app cannot write the file"); }
#ifdef __linux__   // Without this, the file can be empty after the battery stops the headset.
    if (const int fd = ::open(tmp.c_str(), O_WRONLY); fd >= 0) { ::fsync(fd); ::close(fd); }
#endif
    if (std::rename(tmp.c_str(), path.c_str())) bad("The app cannot write the file");
}
void Session::writeLoop() {
    lowPriority(); std::unique_lock<std::mutex> l(writeLock_);
    for (;;) {
        writeCv_.wait(l, [&] { return writeStop_ || writeJob_; });
        if (!writeJob_) return;
        auto job = std::move(*writeJob_); writeJob_.reset(); writing_ = true; l.unlock();
        std::string error; try { writeDocument(job.first, job.second); } catch (const KernelError& e) { error = e.text; } catch (const std::exception&) { error = "The app cannot write the file"; }
        l.lock(); writing_ = false; if (!error.empty()) writeError_ = error;
        writeCv_.notify_all();
    }
}
void Session::writeLater(const std::string& path) {
    std::unique_lock<std::mutex> l(writeLock_);
    writeCv_.wait(l, [&] { return !writeJob_ || writeJob_->second == path; });   // A newer part replaces a part that waits for the same file.
    writeJob_.emplace(doc_, path); if (!writer_.joinable()) writer_ = std::thread([this] { writeLoop(); });
    writeCv_.notify_all();
}
void Session::writeEnd() { std::unique_lock<std::mutex> l(writeLock_); writeCv_.wait(l, [&] { return !writeJob_ && !writing_; }); }
json Session::saveStatus() {
    std::lock_guard<std::mutex> l(writeLock_); const bool busy = writeJob_.has_value() || writing_; std::string error;
    if (!busy) error.swap(writeError_);
    return {{"busy", busy}, {"error", error}};
}
void Session::loop() {
    lowPriority();
    OSD_ThreadPool::DefaultPool();   // OpenCASCADE makes its threads here. They get the priority of this thread.
    Evaluator ev;
    for (;;) {
        std::pair<Document, int> d; uint64_t id;
        {
            std::unique_lock<std::mutex> l(m_);
            cv_.wait(l, [&] { return stop_ || job_; });
            if (stop_) return;
            d = std::move(*job_); job_.reset(); id = newest_;
        }
        ev.limits = limits; auto r = std::make_shared<Result>(ev.run(d.first, &newest_, id, d.second));
        { std::lock_guard<std::mutex> l(m_); if (newest_ == id) result_ = r; }
        done_.notify_all();
    }
}
void Session::absorb() {
    auto r = result(); if (r->serial == absorbed_ || r->serial != newest_) return;
    absorbed_ = r->serial;
    for (auto& [id, m] : r->moved) if (auto* f = doc_.find(id); f && f->sketch == m.first) f->sketch = m.second;
    if (!r->moved.empty()) syncCopies();
    for (auto& [id, n] : r->now) if (auto* f = doc_.find(id)) f->p["now"] = n;
    printFace_.clear();
    for (auto& [k, x] : doc_.solids.items()) if (x.contains("print")) {   // The print side follows the solid.
        const int id = std::stoi(k); auto b = r->bodies.find(id); if (b == r->bodies.end()) continue;
        const gp_Trsf now = r->shown ? moveOf(r->moves[r->shown - 1], id) : gp_Trsf();
        auto q = r->prints.find(id); if (q == r->prints.end() || q->second.from != x["print"]) continue; const EdgeSig& e = q->second.now;
        if (!q->second.item || !faceInfo(b->second.shape, e.index).planar) { printFace_[id] = 0; continue; }
        printFace_[id] = e.index; if (!r->early) x["print"] = {{"sig", sig(e)}, {"t", trsfJson(now)}};
    }
    if (!r->early) for (auto& m : doc_.measures) if (auto q = r->measures.find(num(m, "id")); q != r->measures.end() && q->second.second->error.empty() && q->second.first == m) { m["v"] = q->second.second->value; for (auto& [k, x] : q->second.second->items.items()) m[k] = x; }
    jointAxis_.clear();
    for (auto& x : doc_.joints) {   // The axis follows the solid in the same way.
        const int on = x["on"]; auto b = r->bodies.find(on); if (b == r->bodies.end()) continue;
        const gp_Trsf now = r->shown ? moveOf(r->moves[r->shown - 1], on) : gp_Trsf(); const bool face = x["face"];
        auto q = r->joints.find(x["id"]); if (q == r->joints.end() || q->second.from != x || !q->second.item) continue; const EdgeSig& e = q->second.now;
        try { Item i; (face ? i.face : i.edge) = e.index; const PlaceItem p = placeItem(b->second.shape, i); jointAxis_[x["id"]] = gp_Ax1(p.at, gp_Dir(p.dir)); } catch (...) { continue; }
        if (!r->early) { x["sig"] = sig(e); x["t"] = trsfJson(now); }
    }
}
void Session::submit() { { std::lock_guard<std::mutex> l(m_); job_ = {doc_, view_}; ++newest_; changed_ = std::chrono::steady_clock::now(); } cv_.notify_one(); }
std::shared_ptr<const Result> Session::result() { std::lock_guard<std::mutex> l(m_); return result_; }
// Waits only a short time, because the picture of the headset stops during this time.
std::shared_ptr<const Result> Session::waitShort(double seconds) {
    std::unique_lock<std::mutex> l(m_);
    if (!done_.wait_for(l, std::chrono::duration<double>(seconds), [&] { return !job_ && result_->serial == newest_; })) bad("The app calculates the solid. Try again when it is ready");
    return result_;
}
double Session::calculating() {
    std::lock_guard<std::mutex> l(m_); if (!job_ && result_->serial == newest_) return 0;
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - changed_).count();
}
std::shared_ptr<const Result> Session::wait() { std::unique_lock<std::mutex> l(m_); done_.wait(l, [&] { return !job_ && result_->serial == newest_; }); return result_; }
std::map<std::string, double> Session::vars(int before) {
    std::map<std::string, double> v; std::string e; if (!evalVariables(doc_.vars, v, e)) bad(e); addMeasures(doc_, v);
    for (auto& f : doc_.features) { if (f.id == before) break; if (f.sketch && !f.suppressed) for (auto& k : f.sketch->cons) if (!k.name.empty()) v[k.name] = k.value; }
    return v;
}
const Feature* Session::sizeOwner(const std::string& n) const { return ownerOf(doc_, n); }
void Session::resolveSketches() {   // A changed variable can move the geometry of all sketches.
    std::map<std::string, double> v; std::string err; if (!evalVariables(doc_.vars, v, err)) bad(err); addMeasures(doc_, v);
    for (auto& f : doc_.features) if (f.sketch && !f.p.contains("follows")) {
        const struct Names { std::map<std::string, double>& v; const Feature& f; ~Names() { if (!f.suppressed) for (auto& k : f.sketch->cons) if (!k.name.empty()) v[k.name] = k.value; } } names{v, f};   // For the later sketches
        bool other = false; double x; std::string e;   // Without a different value, the geometry stays the same.
        for (auto& c : f.sketch->cons) other |= !c.expr.empty() && (!evalExpr(c.expr, v, x, e) || x != c.value);
        if (!other) continue;
        Sketch s = *f.sketch; SolveResult r = s.solve(v); if (!r.ok) bad(f.name + ": " + r.error);
        f.sketch = std::make_shared<Sketch>(s); keep(f.id, f.sketch, r);
    }
}
const SolveResult& Session::solved(const Feature& f, const std::map<std::string, double>& vars) {
    Solved& q = solve_[f.id];
    if (q.sketch == f.sketch) return q.r;
    for (auto& o : solvedBefore_) if (o.sketch == f.sketch) { std::swap(q, o); if (!o.sketch) o = q; return q.r; }   // After undo or redo.
    Sketch t = *f.sketch; keep(f.id, f.sketch, t.solve(vars));
    return solve_[f.id].r;
}
void Session::keep(int id, std::shared_ptr<const Sketch> s, SolveResult r, bool old) {
    constexpr size_t kOld = 8;
    Solved& q = solve_[id];
    if (old && q.sketch && q.sketch != s) { solvedBefore_.push_back(std::move(q)); if (solvedBefore_.size() > kOld) solvedBefore_.pop_front(); }
    q = {std::move(s), std::move(r)};
}
// The name of an undo step: what the command changed. "was" is the part before the command, and r is its result.
std::string Session::stepName(const std::string& cmd, const json& c, const json& r, const Document& was) const {
    auto str = [&](const char* k) { return c.contains(k) && c[k].is_string() ? c[k].get<std::string>() : std::string(); };
    auto name = [&](const Document& d, int id) { const Feature* f = d.find(id); return f ? f->name : std::string(); };
    static const std::map<std::string, std::string> simple = {{"new", "New part"}, {"load", "Open"}, {"history.marker", "Move the marker"}, {"scan.set", "Scan"}, {"sculpture.delete", "Delete sculpture"}, {"picture.delete", "Delete picture"}, {"picture.fit", "Position of the picture"}, {"solid.show", "Show solids"}, {"joint.delete", "Delete joint"}, {"plate.set", "Print plate"}, {"plate.arrange", "Arrange the print plate"}, {"plate.clear", "Remove the print plate"}, {"import.reload", "Read again"}, {"import.zero", "Put on the origin"},
        {"sketch.delete", "Delete"}, {"sketch.construction", "Guide line"}, {"sketch.trim", "Trim"}, {"sketch.add_point", "Add a point"}, {"sketch.remove_point", "Remove a point"}, {"sketch.fillet", "Round corner"}, {"sketch.chamfer", "Cut corner"}, {"sketch.mirror", "Mirror"},
        {"sketch.middle_line", "Middle line"}, {"sketch.cross_line", "Line across curve"}, {"sketch.divide", "Equal points"}, {"sketch.polar", "Round pattern"}, {"sketch.linear", "Line pattern"}, {"sketch.copy", "Copy"}, {"sketch.turn", "Turn"}, {"sketch.scale", "Scale"}, {"sketch.split", "Split"}, {"sketch.extend", "Extend"}, {"sketch.offset", "Offset"}, {"sketch.project", "Model edges"}, {"sketch.use", "Model geometry"}, {"sketch.drag", "Move"}, {"sketch.unconstrain", "Delete constraint"}, {"sketch.text", "Text"}, {"sketch.release", "Independent copy"}};
    static const std::map<std::string, std::string> shapes = {{"line", "Line"}, {"rect", "Box"}, {"rect_center", "Box"}, {"circle", "Circle"}, {"circle3", "Circle"}, {"ellipse", "Ellipse"},
        {"arc3", "Arc"}, {"arc_center", "Arc"}, {"arc_tangent", "Tangent arc"}, {"spline", "Spline"}, {"polygon", "Polygon"}, {"slot", "Slot"}, {"arc_slot", "Curved slot"}, {"rect3", "Box"}, {"point", "Point"}, {"text", "Text"}};
    static const std::map<std::string, std::string> constraints = {{"coincident", "Same point"}, {"even", "Equal distances"}, {"point_on", "Point on line"}, {"horizontal", "Horizontal"}, {"vertical", "Vertical"}, {"parallel", "Parallel"},
        {"perpendicular", "Perpendicular"}, {"tangent", "Tangent"}, {"equal", "Equal"}, {"symmetric", "Symmetric"}, {"lock", "Lock position"}};
    auto of = [](const std::map<std::string, std::string>& m, const std::string& k, const char* other) { auto it = m.find(k); return it == m.end() ? std::string(other) : it->second; };
    if (cmd == "var.set") return str("name") + " = " + str("expr");
    if (cmd == "solid.delete") return "Delete a solid";
    if (cmd == "solid.set" && c.contains("frame")) return flag(c, "frame") ? "Construction solid" : "Usual solid";
    if (cmd == "solid.set") return c.contains("print_face") ? num(c, "print_face") ? "Print side" : "Remove the print side" : c.contains("name") ? "Name of a solid" : c.contains("color") ? "Color of a solid" : c.contains("material") || c.contains("density") ? "Material of a solid" : flag(c, "hidden") ? "Hide a solid" : "Show a solid";
    if (cmd == "measure.add") return "Keep a measurement";
    if (cmd == "measure.delete") return "Delete a measurement";
    if (cmd == "measure.set") return c.contains("name") ? "Name of a measurement" : c.contains("hidden") ? flag(c, "hidden") ? "Hide a measurement" : "Show a measurement" : "Type of a measurement";
    if (cmd == "view.set") return "Keep a view";
    if (cmd == "view.rename") return "Name of a view";
    if (cmd == "view.delete") return "Delete a view";
    if (cmd == "joint.teeth") return "Gears turn together";
    if (cmd == "joint.set") return c.contains("body") ? "Joint" : c.contains("gear") ? "Gears turn together" : c.contains("angle") || c.contains("distance") ? "Limits of a joint" : "Change a joint";
    if (cmd == "sculpture.set") return c.contains("data") || c.contains("data_file") ? "Sculpture" : c.contains("how") ? "Function of a sculpture" : c.contains("name") ? "Name of a sculpture" : c.contains("color") ? "Color of a sculpture" : flag(c, "hidden") ? "Hide a sculpture" : "Show a sculpture";
    if (cmd == "picture.copy") return "Picture on a second plane";
    if (cmd == "picture.set") return c.contains("data") ? "Picture" : c.contains("hidden") ? flag(c, "hidden") ? "Hide the picture" : "Show the picture" : c.contains("sizes") ? c.contains("width") ? "Correct the size of the picture" : "Sizes in the picture" : c.contains("strength") ? "Strength of the picture" : "Position of the picture";
    if (cmd == "var.rename") return "Rename " + str("name");
    if (cmd == "var.delete") return "Delete " + str("name");
    if (cmd == "sketch.add") return of(shapes, str("kind"), "Draw");
    if (cmd == "sketch.set_plane") return "Plane of " + name(was, num(c, "sketch"));
    if (cmd == "sketch.reference") return flag(c, "on") ? "Reference" : "Dimension";
    if (cmd == "sketch.name_size") return "Name " + str("name");
    if (cmd == "sketch.set_value") return "Dimension = " + str("expr");
    if (cmd == "sketch.constrain") return str("expr").empty() ? of(constraints, str("type"), "Constraint") : "Dimension = " + str("expr");
    if (cmd == "sketch.begin" || cmd == "feature.add" || cmd == "import") {
        const std::string made = r.contains("sketch") || r.contains("feature") ? name(doc_, num(r, r.contains("feature") ? "feature" : "sketch")) : ""; return !made.empty() ? made : cmd == "import" ? "Import" : "Feature";
    }
    if (cmd.rfind("feature.", 0) == 0) {
        const std::string n = name(was, num(c, "feature"));
        if (cmd == "feature.rename") return "Rename " + n;
        if (cmd == "feature.delete") return "Delete " + n;
        if (cmd == "feature.suppress") return (flag(c, "on") ? "Hide " : "Show ") + n;
        if (cmd == "feature.move") return "Move " + n;
        if (c.contains("set") && c["set"].is_object() && c["set"].size() == 1) { auto i = c["set"].begin(); const std::string e = text(json{{"x", i.value()}}, "x"); return n + ": " + i.key() + (e.empty() ? " as in the saved part" : " = " + e); }
        std::string key; int count = 0; for (auto& [k, x] : c.items()) if (k != "cmd" && k != "feature" && k != "live") { key = k; ++count; }
        if (count == 1 && !str(key.c_str()).empty() && key != "op" && key != "type") { std::string t = key; std::replace(t.begin(), t.end(), '_', ' '); return n + ": " + t + " = " + str(key.c_str()); }   // For example "Pad 1: length = 20"
        return n;
    }
    return of(simple, cmd, "Change");
}
json Session::exec(const json& c) {
    absorb();
    std::optional<Document> before; const int active = active_; against_.clear();
    auto rollback = [&](const std::string& t) -> json { if (before) doc_ = *before; active_ = active; json r = {{"ok", false}, {"error", t}}; if (!against_.empty()) r["with"] = against_; return r; };
    std::string cmd;
    try {
        if (!c.is_object()) bad("The command is not correct");
        cmd = text(c, "cmd");
        if (cmd == "undo" || cmd == "redo") {
            auto &from = cmd == "undo" ? undo_ : redo_, &to = cmd == "undo" ? redo_ : undo_;
            group_ = dragging_ = false;
            if (from.empty()) bad(cmd == "undo" ? "There is nothing to undo" : "There is nothing to redo");
            to.push_back({doc_, active_, "", from.back().name}); doc_ = from.back().doc; active_ = from.back().active; from.pop_back(); liveKey_.clear(); view_ = 0;
            submit();
            return {{"ok", true}};
        }
        if (cmd == "feature.show_before") {   // It changes only the view. Thus it is not an undo step.
            const int id = num(c, "feature"); json r = json::object();
            if (id) r = inputs(id);
            if (id != view_) { view_ = id; submit(); }
            r["ok"] = true; return r;
        }
        if (view_ && cmd != "new" && cmd != "load") {   // The numbers of faces and edges are for an earlier solid. Thus only the feature itself can change.
            static const std::set<std::string> look = {"eval", "sketch.areas", "sketch.wall", "sketch.preview_plane", "datum.preview", "save", "face_info", "face_corners", "face_features", "edge_info", "part_info", "pins.info", "fit.start", "fit.stop", "fit.state", "thin.start", "thin.stop", "thin.state", "measure", "measure_between", "pipe.line", "fill.preview", "screw_sizes", "edge_group", "feature.handle", "face.handle", "group.begin", "group.end", "group.cancel"};
            if (!look.count(cmd) && !(cmd == "feature.edit" && num(c, "feature") == view_) && !(cmd == "sketch.set_plane" && num(c, "sketch") == view_)) { auto* f = doc_.find(view_); bad("The app shows the solid before " + (f ? f->name : std::string("a feature")) + ". Complete that change first"); }
        }
        if (cmd == "group.begin") { if (group_) bad("A group is open"); group_ = true; groupUsed_ = false; groupActive_ = active_; groupView_ = view_; groupName_ = c.contains("name") && c["name"].is_string() ? c["name"].get<std::string>() : ""; return {{"ok", true}}; }
        if (cmd == "group.cancel") {   // Everything is again as it was at group.begin, also Redo.
            if (!group_) bad("No group is open");
            if (groupUsed_) { doc_ = std::move(undo_.back().doc); undo_.pop_back(); redo_ = std::move(groupRedo_); }
            const bool changed = groupUsed_ || view_ != groupView_; active_ = groupActive_; view_ = groupView_;
            group_ = groupUsed_ = dragging_ = false; groupRedo_.clear(); liveKey_.clear(); if (changed) submit();
            return {{"ok", true}};
        }
        if (cmd == "group.end") { const bool moved = dragging_; group_ = dragging_ = false; groupRedo_.clear(); liveKey_.clear(); if (moved) submit(); return {{"ok", true}}; }   // The solids waited for the end of the movement.
        static const std::set<std::string> readOnly = {"eval", "print_sides", "mesh.get", "mesh.read", "plate.objects", "joint.axis", "joint.move", "touch.state", "touch.stop", "sculpture.get", "picture.get", "sketch.areas", "sketch.wall", "sketch.middle", "sketch.preview_plane", "datum.preview", "screw_sizes", "edge_group", "sketch.snap", "sketch.model", "sketch.guide", "sketch.extension", "save", "export", "export_stl", "export_step", "export_3mf", "face_info", "face_corners", "face_features", "edge_info", "part_info", "pins.info", "fit.start", "fit.stop", "fit.state", "thin.start", "thin.stop", "thin.state", "measure", "measure_between", "pipe.line", "fill.preview", "feature.handle", "feature.copies", "face.handle", "sketch.touching", "sketch.show"};
        if (readOnly.count(cmd)) { json r = dispatch(c); r["ok"] = true; return r; }
        if (cmd == "sketch.open" || cmd == "sketch.close") {   // They change nothing in the part. Thus they are not undo steps, and Redo continues to operate.
            json r = dispatch(c); const bool moved = dragging_; dragging_ = false; liveKey_.clear(); if (moved) submit();
            r["ok"] = true; return r;
        }
        before = doc_;
        json r = dispatch(c); syncCopies();
        if (cmd == "load" && flag(c, "first")) {   // The part of the last session is the start of the history.
            undo_.clear(); redo_.clear(); group_ = groupUsed_ = dragging_ = false; groupRedo_.clear(); liveKey_.clear(); view_ = 0;
            submit(); r["ok"] = true; return r;
        }
        // One movement of the hand is one undo step.
        std::string key = flag(c, "live") ? cmd + text(c, "geo") + "/" + text(c, "pos") + (c.contains("refs") ? c["refs"].dump() : "") + "/" + text(c, "feature") + "/" + text(c, "constraint") + "/" + text(c, "name") + "/" + text(c, "sculpture") : "";
        const bool first = group_ ? !groupUsed_ : key.empty() || key != liveKey_;
        std::string name;
        if (group_ && cmd == "feature.add") name = groupName_ = stepName(cmd, c, r, *before);   // The name "Fillet 2" is better than the name of the tool.
        else if (group_ && !groupName_.empty()) name = groupName_;
        else if (first || cmd == nameFrom_) { name = stepName(cmd, c, r, *before); nameFrom_ = cmd; }   // During a movement, the last value counts.
        if (!first && !undo_.empty() && !name.empty()) undo_.back().name = name;
        if (first) { undo_.push_back({std::move(*before), active, key, name}); if (undo_.size() > 200) undo_.erase(undo_.begin()); }
        if (group_ && !groupUsed_) groupRedo_ = std::move(redo_);
        liveKey_ = key; groupUsed_ = true; redo_.clear();
        if (!flag(c, "live")) view_ = 0;   // The change is complete.
        // During a drag the solids wait. The next command, for example sketch.close, updates them.
        dragging_ = cmd == "sketch.drag" && flag(c, "live");
        if (!dragging_) submit();   // Also for a new name: the app saves the part when the result comes.
        r["ok"] = true;
        return r;
    } catch (const KernelError& e) {
        return rollback(before ? explained(doc_, e.text) : e.text);
    }
    catch (const std::exception&) { return rollback("The command data is not correct"); }
    catch (...) { return rollback("The command did not work"); }
}
json Session::dispatch(const json& c) {
    std::string cmd = text(c, "cmd");
    if (cmd.rfind("sketch.", 0) == 0) return sketchCmd(cmd.substr(7), c);
    if (cmd == "feature.handle") {   // The place, the direction and the value of the arrow that changes a feature
        auto r = result(); const Feature* f = doc_.find(num(c, "feature")); if (!f) bad("The feature does not exist"); auto v = vars(); Vec3 o, d; double x;
        auto step = std::find_if(r->steps.begin(), r->steps.end(), [&](auto& s) { return s.first == f->id; });
        if (f->suppressed || step == r->steps.end()) bad("This feature has no handle now");
        const bool second = num(c, "side") == 2; std::string field = f->type == "move_faces" ? f->p.contains("radius") ? "radius" : "distance" : f->type == "fillet" || f->type == "chamfer" ? "radius" : second ? "length2" : "length";
        if (second && (f->type == "chamfer" || f->type == "fillet")) { if (!f->p.contains("radius2")) bad("This feature has no handle for a second direction"); field = "radius2"; }
        else if (second && ((f->type != "pad" && f->type != "pocket") || flag(f->p, "symmetric") || flag(f->p, "through2") || f->p.contains("to_sig2") || flag(f->p, "to_next") || f->p.contains("now") && f->p["now"].contains("begin_at"))) bad("This feature has no handle for a second direction");
        if ((f->type == "pad" || f->type == "pocket") && (second || (f->p.contains("length") && !flag(f->p, "through") && !f->p.contains("to_sig")))) {
            auto a = r->planes.find(num(f->p, "sketch")); if (a == r->planes.end()) bad("This feature has no handle now");
            FaceInfo q = faceInfo(profileOf(f->p, *doc_.find(num(f->p, "sketch"))->sketch, a->second, v), 1); double k = !flag(f->p, "symmetric") && flag(f->p, "reversed") != (f->type == "pocket") ? -1 : 1;
            gp_Dir n = a->second.Direction(); o = q.origin; if (f->p.contains("now") && f->p["now"].contains("begin_at")) { const double by = f->p["now"]["begin_at"]; o = {o.x + n.X() * by, o.y + n.Y() * by, o.z + n.Z() * by}; }
            if (second) {   // Without a second length, the value is 0. Thus the user can pull it out of the sketch.
                k = -k; x = f->p.contains("length2") ? value(f->p, "length2", v) : 0;
                if (f->p.contains("to_sig")) { double h = 0; auto at = r->steps.begin() == step ? r->steps.end() : std::prev(step); const int b = num(f->p, "to_body"); json now;
                    if (at != r->steps.end() && at->second.count(b)) if (int i = findFace(at->second.at(b), sig(refs(f->p, "to_sig")))) { extrudeTo(profileOf(f->p, *doc_.find(num(f->p, "sketch"))->sketch, a->second, v), n, faceInfo(at->second.at(b), i), 0, &h); k = h > 0 ? -1 : 1; } }
            } else x = value(f->p, "length", v);
            d = {n.X() * k, n.Y() * k, n.Z() * k};
        } else if ((f->type == "fillet" || f->type == "chamfer") && step != r->steps.begin()) {   // The edge is on the body before this feature.
            auto& b = std::prev(step)->second; auto s = b.find(num(f->p, "body")); int e = s == b.end() ? 0 : findEdge(s->second, sig(refs(f->p, "edge_sigs").at(0))); if (!e) bad("This feature has no handle now");
            o = edgeSig(s->second, e).mid; d = edgeOut(s->second, e); x = value(f->p, field.c_str(), v);
            if (f->type == "fillet") {   // Each radius has its arrow at its end.
                if (f->p.contains("radius2") && f->p.contains("now") && f->p["now"].contains("sides")) { const json& n = f->p["now"]["sides"].at(0); o = filletEnd(s->second, e, {n.at(0), n.at(1), n.at(2)}, second != flag(f->p, "flip")); }
            } else if (f->p.contains("now") && f->p["now"].contains("sides")) {   // Each size has its arrow on its face.
                const json& n = f->p["now"]["sides"].at(0); auto q = edgeFaces(s->second, e); if (q.size() != 2) bad("This feature has no handle now");
                auto dot = [&](const EdgeFace& a) { return a.normal.x * n.at(0).get<double>() + a.normal.y * n.at(1).get<double>() + a.normal.z * n.at(2).get<double>(); };
                const bool first = dot(q[0]) >= dot(q[1]); d = q[first == (second == flag(f->p, "flip")) ? 0 : 1].into;
            }
        } else if (f->type == "move_faces" && step != r->steps.begin()) {   // The first face, where it is now
            const bool turn = f->p.contains("radius"); const int id = num(f->p, "body"); auto& b = std::prev(step)->second; auto s = b.find(id); const int n = s == b.end() ? 0 : findFace(s->second, sig(refs(f->p, "face_sigs").at(0))); if (!n) bad("This feature has no handle now");
            facePull(s->second, n, o, d); x = value(f->p, turn ? "radius" : "distance", v); const EdgeSig q = faceSig(s->second, n);
            if (!turn) d = faceOut(s->second, n);
            const double go = turn ? x - q.radius : x; if (!r->errors.count(f->id)) o = {o.x + d.x * go, o.y + d.y * go, o.z + d.z * go};
        } else if (f->type == "split" && !f->p.contains("sketch") && step != r->steps.begin()) {   // The arrow pulls the plane.
            auto& b = std::prev(step)->second; int k = num(f->p, "body"); if (!k && f->p.contains("now")) k = num(f->p["now"], "body"); auto s = b.find(k); if (s == b.end()) bad("This feature has no handle now");
            gp_Ax3 a; if (num(f->p, "plane_sketch")) { auto q = r->planes.find(num(f->p, "plane_sketch")); if (q == r->planes.end()) bad("This feature has no handle now"); a = q->second; } else if (!f->p.contains("plane_sig")) a = basePlane(text(f->p, "plane"));
            else { const EdgeSig e = sig(refs(f->p, "plane_sig")); a = gp_Ax3(gp_Pnt(e.mid.x, e.mid.y, e.mid.z), gp_Dir(e.dir.x, e.dir.y, e.dir.z)); if (f->p.contains("plane_sig2")) { const EdgeSig m = sig(refs(f->p, "plane_sig2")); const gp_Vec n(a.Direction()); a.Translate(n * (n.Dot(gp_Vec(a.Location(), gp_Pnt(m.mid.x, m.mid.y, m.mid.z))) / 2)); } }
            x = f->p.contains("distance") ? value(f->p, "distance", v) : 0; field = "distance"; const gp_Vec n(a.Direction()); Vec3 lo, hi; exactBounds(s->second, lo, hi);
            gp_Pnt at((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, (lo.z + hi.z) / 2); at.Translate(n * (x - gp_Vec(a.Location(), at).Dot(n))); o = {at.X(), at.Y(), at.Z()}; d = {n.X(), n.Y(), n.Z()};
        } else if (f->type == "lid" && step != r->steps.begin()) {   // The arrow pulls the cut, or the thickness of the plate.
            const EdgeSig e = sig(refs(f->p, "plane_sig")); auto s = std::prev(step)->second.find(num(f->p, "body")); if (s == std::prev(step)->second.end()) bad("This feature has no handle now");
            const bool cut = f->p.contains("distance"); field = cut ? "distance" : "thickness"; x = value(f->p, field.c_str(), v, "2"); const double k = cut ? -1 : 1; Vec3 lo, hi; exactBounds(s->second, lo, hi);
            const gp_Vec n(e.dir.x, e.dir.y, e.dir.z); gp_Pnt at((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, (lo.z + hi.z) / 2); at.Translate(n * (k * x - gp_Vec(gp_Pnt(e.mid.x, e.mid.y, e.mid.z), at).Dot(n))); o = {at.X(), at.Y(), at.Z()}; d = {n.X() * k, n.Y() * k, n.Z() * k};
        } else if (f->type == "gear" && num(f->p, "mate")) {   // The arrow goes around the first gear.
            const GearPlace g = gearPlace(doc_, *f, v, step == r->steps.begin() ? Moves{} : r->moves[(size_t)(step - r->steps.begin()) - 1]); const gp_Vec out(g.center.Location(), g.ax.Location()), n(g.center.Direction()); const gp_Vec t = n.Crossed(out).Normalized(); gp_Pnt at = g.ax.Location(); at.Translate(n * g.shape.height);
            const gp_Trsf m = movedAfter(*r, f->id, f->id); gp_Pnt c = g.center.Location(); c.Translate(n * g.shape.height); auto j = [](const gp_XYZ& q) { return json{q.X(), q.Y(), q.Z()}; };
            return {{"origin", j(at.Transformed(m).XYZ())}, {"direction", j(t.Transformed(m).Normalized().XYZ())}, {"value", g.around}, {"field", "around"}, {"scale", 180 / (std::numbers::pi * g.distance)}, {"center", j(c.Transformed(m).XYZ())}, {"axis", j(n.Transformed(m).Normalized().XYZ())}};
        } else if (f->type == "datum" && f->p["kind"] == "plane") {   // The arrow pulls the plane.
            auto a = r->planes.find(f->id); if (a == r->planes.end()) bad("This feature has no handle now");
            const gp_Pnt p = a->second.Location(); const gp_Dir n = a->second.Direction(); o = {p.X(), p.Y(), p.Z()}; d = {n.X(), n.Y(), n.Z()}; x = value(f->p, "offset", v, "0"); field = "offset";
        } else bad("This feature has no handle");
        int b = num(f->p, "body"); if (!b && f->p.contains("now")) b = num(f->p["now"], "body"); if (!b) b = f->id;
        noStretch(*r, doc_, f->id, b); const gp_Trsf t = movedAfter(*r, f->id, b); o = movedPoint(o, t); d = movedDir(d, t);
        return {{"origin", {o.x, o.y, o.z}}, {"direction", {d.x, d.y, d.z}}, {"value", x}, {"field", field}, {"scale", 1 / std::fabs(t.ScaleFactor())}};
    }
    if (cmd == "import.reload") {   // Reads the file of an import again. The later features stay.
        auto* f = doc_.find(num(c, "feature")); if (!f || f->type != "import") bad("Select an import");
        const std::string path = text(c, "path"); if (!canImport(extensionOf(path))) bad("The app cannot import this type of file"); if (!std::ifstream(path, std::ios::binary)) bad("The app cannot read the file");
        if (extensionOf(path) == "vrcad") {   // The changed values stay if the names still exist.
            f->part = readPart(path); f->solid = nullptr; if (f->p.contains("set")) { json s = json::object(); for (auto& v : f->part->doc().vars) if (f->p["set"].contains(v.name)) s[v.name] = f->p["set"][v.name]; if (s.empty()) f->p.erase("set"); else f->p["set"] = s; }
        } else { f->solid = std::make_shared<Imported>(path, ""); f->part = nullptr; f->p.erase("set"); }
        f->p["file"] = path.substr(path.find_last_of('/') + 1); return json::object();
    }
    if (cmd == "import.zero") {   // Puts an import on the origin. The face goes to the bottom.
        auto* f = doc_.find(num(c, "feature")); if (!f || f->type != "import") bad("Select an import");
        Vec3 n{}; const int face = num(c, "face");
        if (face) {
            auto r = result(); const int id = num(c, "body"); auto it = r->bodies.find(id); if (it == r->bodies.end()) bad("The body does not exist");
            const FaceInfo q = faceInfo(it->second.shape, face); if (!q.planar) bad("Select a flat face");
            n = movedDir(q.normal, (r->shown ? moveOf(r->moves[r->shown - 1], id) : gp_Trsf()).Inverted());   // The direction before the later movements
        }
        const json k = importZero(*f, vars(), face ? &n : nullptr); f->p.update(k); return json::object();
    }
    if (cmd == "solid.set") {   // The name, the color, the visibility and the print side of a solid
        auto r = result(); const int id = num(c, "body"); auto it = r->bodies.find(id); if (it == r->bodies.end()) bad("The body does not exist");
        if (c.contains("frame") && flag(c, "frame") != isFrame(doc_, id)) setFrame(id, flag(c, "frame"));
        json o = doc_.solids.value(std::to_string(id), json::object());
        for (auto* k : {"name", "color", "hidden", "material", "density"}) if (c.contains(k)) o[k] = c[k];
        if (c.contains("print_face")) {
            o.erase("print"); if (int f = num(c, "print_face")) { if (!faceInfo(it->second.shape, f).planar) bad("Select a flat face"); o["print"] = {{"sig", sig(faceSig(it->second.shape, f))}, {"t", trsfJson(r->shown ? moveOf(r->moves[r->shown - 1], id) : gp_Trsf())}}; }
        }
        o = solidLook(o); if (o.empty()) doc_.solids.erase(std::to_string(id)); else doc_.solids[std::to_string(id)] = o; return json::object();
    }
    if (cmd == "feature.copies") {   // The middle of each copy of a pattern, also of the copies that the user left out
        auto r = result(); const int id = num(c, "feature"); const Feature* f = doc_.find(id); auto it = r->copies.find(id); if (!f || it == r->copies.end()) bad("The feature is not a pattern");
        const gp_Trsf t = it->second.empty() ? gp_Trsf() : movedAfter(*r, id, it->second[0].body); json l = json::array();
        for (auto& q : it->second) { const gp_Pnt p = q.at.Transformed(t); l.push_back({{"index", {q.i, q.j}}, {"at", {p.X(), p.Y(), p.Z()}}, {"off", q.off}}); } return {{"copies", l}};
    }
    if (cmd == "datum.preview") return datumPreview(c);
    if (cmd == "print_sides") return printSides(num(c, "body"));
    if (cmd == "solid.delete") return deleteSolid(c);
    if (cmd == "solid.show") {   // Shows all solids, or only one
        auto r = result(); const int only = num(c, "body"); if (only && !r->bodies.count(only)) bad("The body does not exist");
        for (auto& [id, b] : r->bodies) { json o = doc_.solids.value(std::to_string(id), json::object()); o.erase("hidden"); if (only && id != only) o["hidden"] = true; if (o.empty()) doc_.solids.erase(std::to_string(id)); else doc_.solids[std::to_string(id)] = o; }
        return json::object();
    }
    if (cmd.rfind("measure.", 0) == 0) return measureCmd(cmd.substr(8), c);
    if (cmd.rfind("view.", 0) == 0) return viewCmd(cmd.substr(5), c);
    if (cmd.rfind("joint.", 0) == 0) return jointCmd(cmd.substr(6), c);
    if (cmd == "touch.stop") { touch_.clear(); return json::object(); }
    if (cmd == "touch.state") { const TouchResult q = touch_.result(false); json l = json::array(); for (auto& p : q.pairs) l.push_back({p.first, p.second}); return {{"serial", q.serial}, {"running", q.running}, {"pairs", l}}; }
    if (cmd.rfind("plate.", 0) == 0) return plateCmd(cmd.substr(6), c);
    if (cmd.rfind("sculpture.", 0) == 0) return sculptureCmd(cmd.substr(10), c);
    if (cmd.rfind("picture.", 0) == 0) return pictureCmd(cmd.substr(8), c);
    if (cmd == "scan.set") { doc_.scan = scanLink(c); return json::object(); }
    if (cmd == "history.marker") {   // The features after this feature do not have an effect.
        const int id = num(c, "feature"); if (id && !doc_.find(id)) bad("The feature does not exist");
        doc_.marker = id; doc_.show(doc_.visible()); if (hidden(active_)) active_ = 0;
        return json::object();
    }
    if (cmd.rfind("feature.", 0) == 0) return featureCmd(cmd.substr(8), c);
    if (cmd == "new") { doc_ = Document(); active_ = 0; solve_.clear(); solvedBefore_.clear(); return json::object(); }
    if (cmd == "eval") { double v; std::string e; if (!evalExpr(text(c, "expr"), vars(), v, e)) bad(e); return {{"value", v}}; }
    if (cmd == "save") {
        const std::string path = text(c, "path");
        if (!flag(c, "background")) { writeEnd(); writeDocument(doc_, path); return json::object(); }
        std::string before; { std::lock_guard<std::mutex> l(writeLock_); before.swap(writeError_); }
        writeLater(path); return {{"last_error", before}};
    }
    if (cmd == "load") {
        writeEnd();   // The file can be one that the app still writes.
        std::ifstream f(text(c, "path"), std::ios::binary); if (!f) bad("The app cannot read the file");
        json j = json::parse(f, nullptr, false); if (j.is_discarded()) bad("The file is damaged");
        try { doc_ = documentFromJson(j); } catch (const std::exception&) { bad("The file is damaged"); }
        active_ = 0; solve_.clear(); solvedBefore_.clear(); return json::object();
    }
    if (cmd == "export" || cmd == "export_stl" || cmd == "export_step" || cmd == "export_3mf") {
        const std::string path = text(c, "path"), format = cmd == "export" ? extensionOf(path) : cmd.substr(7);
        if (format == "dxf" && num(c, "face")) {   // The outline and the holes of a flat face
            auto r = waitShort(5); auto it = r->bodies.find(num(c, "body")); if (it == r->bodies.end()) bad("The body does not exist");
            writeDxf(faceDrawing(it->second.shape, num(c, "face")), path); return json::object();
        }
        if (format == "dxf") { auto* f = doc_.find(num(c, "sketch", active_)); if (!f || !f->sketch) bad("Select a sketch. A DXF file contains one sketch"); writeDxf(*f->sketch, path); return json::object(); }
        auto r = waitShort(5); Named v; int b = num(c, "body");
        absorb(); Colors colors; bool turn = false; std::vector<int> ids;
        const std::vector<int> skip = c.contains("skip") ? c["skip"].get<std::vector<int>>() : std::vector<int>();   // Solids that are a part of an object in "meshes"
        for (auto& [id, x] : r->bodies) if ((!b || b == id) && std::find(skip.begin(), skip.end(), id) == skip.end() && (b || !isFrame(doc_, id))) {
            const json k = doc_.solids.value(std::to_string(id), json::object()); std::string name = text(k, "name"); if (name.empty()) name = "Body" + std::to_string(id);
            v.push_back({name, x.shape}); colors.push_back(text(k, "color")); ids.push_back(id); turn |= k.contains("print");
        }
        const bool forPrint = format == "stl" || format == "3mf" || format == "obj";
        // Sculptures, and solids that are combined with sculptures. The library in sculpt/ writes each object to a PLY file. "body" is the solid in it that gives the print side.
        std::vector<NamedMesh> meshes; std::vector<int> meshIds;
        if (c.contains("meshes") && !c["meshes"].empty()) {
            if (format == "step" || format == "iges" || format == "brep") bad("This type of file cannot contain a sculpture. Use STL, 3MF, OBJ, PLY or GLB");
            for (auto& m : c["meshes"]) {
                TriMesh all = readPly(text(m, "path"));
                if (auto it = r->bodies.find(num(m, "body")); forPrint && it != r->bodies.end() && doc_.solids.value(std::to_string(it->first), json::object()).contains("print")) {
                    moveMesh(all, printTurn(it->first, it->second.shape)); turn = true;
                }
                meshes.push_back({text(m, "name"), text(solidLook(m), "color"), std::move(all)}); meshIds.push_back(num(m, "body") ? num(m, "body") : num(m, "id"));
            }
        }
        if (v.empty() && meshes.empty()) bad("There is no body to export");
        if (flag(c, "plate") && forPrint) {   // The places on the print plate, with all copies. An object without a place goes to the right of the others.
            double right = 0; size_t corners = 0; Named on; Colors onColors; std::vector<NamedMesh> onMeshes; std::vector<Vec3> lo(v.size() + meshes.size()), hi(lo.size());
            for (size_t i = 0; i < v.size(); ++i) { v[i].second = movedShape(v[i].second, printTurn(ids[i], v[i].second)); exactBounds(v[i].second, lo[i], hi[i]); }
            for (size_t i = 0; i < meshes.size(); ++i) boxOf(meshes[i].mesh, lo[v.size() + i], hi[v.size() + i]);
            auto key = [&](size_t i) { return std::to_string(i < v.size() ? ids[i] : meshIds[i - v.size()]); };
            for (size_t i = 0; i < lo.size(); ++i) if (doc_.plate.contains(key(i))) for (auto& p : doc_.plate[key(i)]) right = std::max(right, p[0].get<double>() + std::hypot(hi[i].x - lo[i].x, hi[i].y - lo[i].y) / 2 + 5);
            for (size_t i = 0; i < lo.size(); ++i) {
                json places = doc_.plate.contains(key(i)) ? doc_.plate[key(i)] : json::array({{right + (hi[i].x - lo[i].x) / 2, (hi[i].y - lo[i].y) / 2, 0}}); if (!doc_.plate.contains(key(i))) right += hi[i].x - lo[i].x + 5;
                for (size_t n = 0; n < places.size(); ++n) {
                    const gp_Trsf t = placeOf(lo[i], hi[i], places[n][0], places[n][1], places[n][2]); const std::string more = n ? " (" + std::to_string(n + 1) + ")" : "";
                    if (i < v.size()) { on.push_back({v[i].first + more, movedShape(v[i].second, t)}); onColors.push_back(colors[i]); continue; }
                    NamedMesh m = meshes[i - v.size()]; if ((corners += m.mesh.tri.size()) > 15000000) bad("The file is too large. Use fewer copies of the sculpture");
                    m.name += more; moveMesh(m.mesh, t); onMeshes.push_back(std::move(m));
                }
            }
            if (on.empty() && onMeshes.empty()) bad("The print plate is empty");
            writeSolids(on, format, path, onColors, onMeshes); return json::object();
        }
        if (turn && forPrint) {   // The print side goes to Z = 0. Two solids or more go in a line, because a turned solid can touch a different one.
            double x = 0;
            for (size_t i = 0; i < v.size(); ++i) {
                TopoDS_Shape& s = v[i].second; s = movedShape(s, printTurn(ids[i], s));
                Vec3 lo, hi; exactBounds(s, lo, hi); gp_Trsf t; t.SetTranslation(v.size() + meshes.size() > 1 ? gp_Vec(x - lo.x, -(lo.y + hi.y) / 2, -lo.z) : gp_Vec(0, 0, -lo.z)); s = movedShape(s, t); x += hi.x - lo.x + 5;
            }
        }
        if (turn && forPrint) for (auto& m : meshes) {   // In the same line, after the solids
            double x = 0; for (auto& q : v) { Vec3 lo, hi; exactBounds(q.second, lo, hi); x = std::max(x, hi.x + 5); } for (auto& o : meshes) { if (&o == &m) break; for (auto& p : o.mesh.pos) x = std::max(x, p.x + 5); }
            Vec3 lo{1e300, 1e300, 1e300}, hi{-1e300, -1e300, -1e300}; for (auto& p : m.mesh.pos) { lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)}; hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)}; }
            const bool one = v.size() + meshes.size() == 1; for (auto& p : m.mesh.pos) p = {one ? p.x : p.x - lo.x + x, one ? p.y : p.y - (lo.y + hi.y) / 2, p.z - lo.z};
        }
        writeSolids(v, format, path, colors, meshes); return json::object();
    }
    if (cmd == "import") {
        const std::string path = text(c, "path"), format = extensionOf(path);
        if (format == "dxf" || format == "svg") {   // Curves for the open sketch, or for a new sketch
            json r = json::object(); if (!active_) { json b = c; b["cmd"] = "sketch.begin"; r = dispatch(b); }
            json d = dispatch({{"cmd", "sketch.import"}, {"path", path}, {"shape", flag(c, "shape")}}); r["ids"] = d["ids"]; if (d.contains("skipped")) r["skipped"] = d["skipped"]; r["sketch"] = active_; return r;
        }
        if (!canImport(format)) bad("The app cannot import this type of file");
        if (!std::ifstream(path, std::ios::binary)) bad("The app cannot read the file");
        Feature f; f.type = "import"; if (format == "vrcad") f.part = readPart(path); else f.solid = std::make_shared<Imported>(path, "");   // The worker reads the file of a different program.
        f.id = doc_.nextId++; if (c.contains("set")) setValues(f, c["set"]);
        size_t s = path.find_last_of('/') + 1, e = path.find_last_of('.'); f.name = text(c, "name", path.substr(s, e - s)); if (f.name.empty()) f.name = "Import";
        f.p["op"] = text(c, "op", "new"); f.p["scale"] = text(c, "scale", "1"); for (auto* k : {"rx", "ry", "rz"}) f.p[k] = text(c, k, "0");
        if (c.contains("at")) f.p["at"] = c["at"];
        f.p["file"] = path.substr(s);
        if (num(c, "body")) f.p["body"] = num(c, "body"); else if (f.p["op"] != "new") f.p["auto_body"] = true;
        checkFeature(f); doc_.insert(f); return {{"feature", f.id}, {"name", f.name}};
    }
    if (cmd == "pins.info") {   // The cut face of a split and the places of its pins, for the interface
        auto r = result(); const Feature* f = doc_.find(num(c, "feature")); if (!f) bad("The feature does not exist"); const int k = f->type == "pins" ? num(f->p, "split") : f->id; const bool lid = f->type == "lid";
        auto cut = r->cuts.find(k); if (cut == r->cuts.end()) bad(lid ? "The lid has no screws and no clips" : "Pins need a split that keeps the two sides and has a flat cut");
        gp_Ax3 a = cut->second.plane; const TopoDS_Shape face = cutFace(cut->second.solid, a); const gp_Trsf t = movedAfter(*r, k, cut->second.back);
        const Mesh m = tessellate(face, displayAccuracy(diagonal(face))); json tri = json::array(), at = json::array(); auto flat = [&](int i) { const gp_Vec v(a.Location(), gp_Pnt(m.pos[3 * (size_t)i], m.pos[3 * (size_t)i + 1], m.pos[3 * (size_t)i + 2])); tri.push_back(v.Dot(a.XDirection())); tri.push_back(v.Dot(a.YDirection())); }; for (int i : m.tri) flat(i);
        if (f->type == "pins" || lid) {
            const bool walls = text(f->p, "kind") == "clips" && !r->errors.count(f->id);   // A clip goes to the nearest wall. Thus its place is different from the place that the user selected.
            if (f->p.contains("places") && f->p["places"].is_array() && !walls) at = f->p["places"]; else if (f->p.contains("now") && f->p["now"].contains("places")) at = f->p["now"]["places"]; }
        a.Transform(t); return {{"split", k}, {"origin", jv(a.Location().XYZ())}, {"x", jv(a.XDirection().XYZ())}, {"y", jv(a.YDirection().XYZ())}, {"normal", jv(a.Direction().XYZ())}, {"face", tri}, {"places", at}};
    }
    if (cmd == "fit.start") {   // Where the solids overlap, and where the gap is too small
        auto r = result(); std::vector<FitPart> parts; std::vector<int> l = ints(c, "bodies"); double gap = 0;
        if (l.empty()) for (auto& [id, b] : r->bodies) if (!isFrame(doc_, id) && !doc_.solids.value(std::to_string(id), json::object()).value("hidden", false)) l.push_back(id);
        std::sort(l.begin(), l.end()); l.erase(std::unique(l.begin(), l.end()), l.end()); if (l.size() < 2) bad("Select two solids or more");
        for (int id : l) { auto b = r->bodies.find(id); if (b == r->bodies.end()) bad("The body does not exist"); parts.push_back({id, b->second.shape}); }
        if (c.contains("gap")) { if (c["gap"].is_number()) gap = c["gap"]; else gap = value(c, "gap", vars()); } if (!(gap >= 0 && gap <= 100)) bad("The smallest gap must be from 0 to 100 mm");
        const int n = (int)parts.size(); fit_.start(std::move(parts), gap); return {{"total", n * (n - 1) / 2}};
    }
    if (cmd == "fit.stop") { if (flag(c, "clear")) fit_.clear(); else fit_.stop(); return json::object(); }
    if (cmd == "fit.state") {
        const FitState s = fit_.state(); json l = json::array(); static const char* kinds[] = {"overlap", "gap", "unknown"};
        for (auto& p : s.pairs) l.push_back({{"a", p.a}, {"b", p.b}, {"kind", kinds[p.kind]}, {"volume", p.volume}, {"gap", p.gap}, {"at", {p.at.x, p.at.y, p.at.z}}});
        return {{"running", s.running}, {"done", s.done}, {"total", s.total}, {"pairs", l}};
    }
    if (cmd == "thin.start") {   // The walls that are too thin for a 3D printer
        auto r = result(); std::vector<ThinPart> parts; std::vector<int> l = ints(c, "bodies"); const double limit = value(c, "limit", vars());
        if (!(limit >= 0.01 && limit <= 100)) bad("The smallest wall must be from 0.01 to 100 mm");
        if (!c.contains("bodies")) for (auto& [id, b] : r->bodies) if (!isFrame(doc_, id) && !doc_.solids.value(std::to_string(id), json::object()).value("hidden", false)) l.push_back(id);
        std::sort(l.begin(), l.end()); l.erase(std::unique(l.begin(), l.end()), l.end());
        for (int id : l) { auto b = r->bodies.find(id); if (b == r->bodies.end()) bad("The body does not exist"); parts.push_back({id, b->second.shape, ""}); }
        if (c.contains("files")) for (auto& f : c["files"]) { const std::string path = text(f, "path"); if (path.empty()) bad("The file does not exist"); parts.push_back({num(f, "id"), {}, path}); }   // Sculptures
        if (parts.empty()) bad("There is no visible solid and no visible sculpture");
        const int n = (int)parts.size(); thin_.start(std::move(parts), limit); return {{"total", n}};
    }
    if (cmd == "thin.stop") { if (flag(c, "clear")) thin_.clear(); else thin_.stop(); return json::object(); }
    if (cmd == "thin.state") {
        const ThinState s = thin_.state(); json l = json::array(); static const char* kinds[] = {"good", "thin", "none", "unknown"};
        for (auto& o : s.objects) l.push_back({{"id", o.id}, {"solid", o.solid}, {"kind", kinds[o.kind]}, {"wall", o.wall}, {"area", o.area}, {"at", {o.at.x, o.at.y, o.at.z}}, {"n", {o.n.x, o.n.y, o.n.z}}});
        return {{"running", s.running}, {"progress", s.progress}, {"total", s.total}, {"objects", l}};
    }
    if (cmd == "measure") {
        auto r = result(); int b = num(c, "body"); if (!b && !r->bodies.empty()) b = lastSolid(doc_, r->bodies);
        TopoDS_Shape shape;
        if (const int f = num(c, "feature")) {   // The body immediately after this feature
            auto step = std::find_if(r->steps.begin(), r->steps.end(), [&](auto& x) { return x.first == f; });
            if (step != r->steps.end() && step->second.count(b)) shape = step->second.at(b);
        } else if (auto it = r->bodies.find(b); it != r->bodies.end()) shape = it->second.shape;
        if (shape.IsNull()) bad("The body does not exist");
        Vec3 a, z; exactBounds(shape, a, z);
        Vec3 m; const double v = exactVolume(shape, &m); return {{"volume", v}, {"center", {m.x, m.y, m.z}}, {"min", {a.x, a.y, a.z}}, {"max", {z.x, z.y, z.z}}};
    }
    if (cmd == "part_info") {   // For the message before an export: the full size, and the number of pieces
        auto r = result(); const int b = num(c, "body"); if (b && !r->bodies.count(b)) bad("The body does not exist");
        int n = 0; Vec3 lo, hi; const std::vector<int> skip = ints(c, "skip");
        for (auto& [id, s] : r->bodies) if ((b ? id == b : !isFrame(doc_, id)) && !std::count(skip.begin(), skip.end(), id)) for (TopExp_Explorer e(s.shape, TopAbs_SOLID); e.More(); e.Next()) {
            Vec3 a, z; exactBounds(e.Current(), a, z);
            lo = n ? Vec3{std::min(lo.x, a.x), std::min(lo.y, a.y), std::min(lo.z, a.z)} : a; hi = n++ ? Vec3{std::max(hi.x, z.x), std::max(hi.y, z.y), std::max(hi.z, z.z)} : z;
        }
        json o = {{"solids", n}}; if (n) { o["min"] = {lo.x, lo.y, lo.z}; o["max"] = {hi.x, hi.y, hi.z}; } return o;
    }
    if (cmd == "measure_between") return measureNow(c, result()->bodies, flag(c, "longest"));   // Between two faces, edges or points, or the angle of three points
    if (cmd == "face.handle") return faceHandle(num(c, "body"), num(c, "face"));
    if (cmd == "face_info") {
        auto r = result(); auto it = r->bodies.find(num(c, "body")); if (it == r->bodies.end()) bad("The body does not exist");
        FaceInfo f = faceInfo(it->second.shape, num(c, "face"));
        json radius = itemInfo(it->second.shape, {num(c, "face"), 0}).radius;
        json centers = json::array(); for (auto& q : roundCenters(it->second.shape, num(c, "face"))) centers.push_back({q.x, q.y, q.z});
        return {{"feature", madeBy(*r, it->first, {num(c, "face"), 0})}, {"radius", radius}, {"centers", centers}, {"xdir", {f.xdir.x, f.xdir.y, f.xdir.z}}, {"planar", f.planar}, {"kind", f.kind}, {"area", f.area}, {"origin", {f.origin.x, f.origin.y, f.origin.z}}, {"normal", {f.normal.x, f.normal.y, f.normal.z}}};
    }
    if (cmd == "face_corners") {
        auto r = result(); auto it = r->bodies.find(num(c, "body")); if (it == r->bodies.end()) bad("The body does not exist");
        const FaceCorners f = faceCorners(it->second.shape, num(c, "face")); json l = json::array();
        for (auto& q : f.corners) l.push_back({{"at", {q.at.x, q.at.y}}, {"edges", {q.a, q.b}}, {"in", {{q.inA.x, q.inA.y}, {q.inB.x, q.inB.y}}}});
        json m = json::array(); for (auto& q : f.centers) m.push_back({{"edge", q.edge}, {"at", {q.center.x, q.center.y}}});
        json o = {{"corners", l}, {"most", f.most}, {"centers", m}}; if (f.edge) o["round"] = {{"edge", f.edge}, {"center", {f.center.x, f.center.y}}, {"radius", f.radius}}; return o;
    }
    if (cmd == "edge_group") {
        auto r = result(); auto it = r->bodies.find(num(c, "body")); if (it == r->bodies.end()) bad("The body does not exist");
        const std::vector<int> e = ints(c, "edges");
        return {{"edges", flag(c, "all") ? faceEdges(it->second.shape, num(c, "face")) : e.empty() ? sharpEdges(it->second.shape, num(c, "face")) : flag(c, "same") ? sameEdges(it->second.shape, e) : smoothChain(it->second.shape, e)}};
    }
    if (cmd == "pipe.line") return pipeLine(c);
    if (cmd == "fill.preview") return fillPreview(c);
    if (cmd == "screw_sizes") {
        json a = json::array(); for (auto& s : kScrews) a.push_back({{"screw", s.name}, {"fine", s.fine}, {"normal", s.normal}, {"coarse", s.coarse}, {"thread", s.thread}, {"counterbore", s.bore}, {"countersink", s.sink}, {"nut", s.nut}, {"nut_depth", s.nutHeight}, {"insert", s.insert}, {"insert_outside", s.insertOutside}, {"insert_short", s.insertShort}, {"insert_long", s.insertLong}});
        return {{"sizes", a}};
    }
    if (cmd == "mesh.read") {   // The user repairs the triangles of a file.
        const std::string path = text(c, "path"); if (!std::ifstream(path, std::ios::binary)) bad("The app cannot read the file");
        const double scale = c.contains("scale") ? value(c, "scale", vars()) : 1, most = num(c, "most", 6000); if (!(scale >= 1e-4 && scale <= 1e4)) bad("The scale must be from 0.0001 to 10000"); if (!(most >= 4 && most <= 20000)) bad("The number of triangles must be from 4 to 20000");
        return readCage(path, scale, (size_t)most);
    }
    if (cmd == "mesh.get") { const Feature* f = doc_.find(num(c, "feature")); if (!f || !f->cage) bad("Select a mesh"); json r = cageJson(*f->cage, false); r["smooth"] = num(f->p, "smooth"); return r; }
    if (cmd == "face_features") {
        auto r = result(); auto it = r->bodies.find(num(c, "body")); if (it == r->bodies.end()) bad("The body does not exist");
        return {{"features", facesMadeBy(*r, it->first)}};
    }
    if (cmd == "edge_info") {
        auto r = result(); auto it = r->bodies.find(num(c, "body")); if (it == r->bodies.end()) bad("The body does not exist");
        EdgeSig e = edgeSig(it->second.shape, num(c, "edge")); ItemInfo i = itemInfo(it->second.shape, {0, num(c, "edge")}); return {{"feature", madeBy(*r, it->first, {0, num(c, "edge")})}, {"kind", i.kind}, {"radius", i.radius}, {"length", e.length}, {"middle", {e.mid.x, e.mid.y, e.mid.z}}};
    }
    if (cmd == "var.set") {
        std::string n = text(c, "name"), e = text(c, "expr"); if (!validName(n)) bad("Use letters, numbers and _ for the name");
        auto it = std::find_if(doc_.vars.begin(), doc_.vars.end(), [&](auto& v) { return v.name == n; });
        if (it == doc_.vars.end() && (sizeOwner(n) || measureOf(doc_, n))) bad("This name is in use"); if (it == doc_.vars.end()) doc_.vars.push_back({n, e}); else it->expr = e;
        resolveSketches(); return {{"value", vars().at(n)}};
    }
    if (cmd == "var.rename") {
        std::string a = text(c, "name"), b = text(c, "new_name"); if (!validName(b)) bad("Use letters, numbers and _ for the name");
        bool found = false; for (auto& v : doc_.vars) { if (v.name == b && a != b) bad("This name is in use"); found |= v.name == a; }
        if (!found) bad("Unknown variable: " + a); if (a != b && (sizeOwner(b) || measureOf(doc_, b))) bad("This name is in use");
        renameAll(a, b); return json::object();
    }
    if (cmd == "var.delete") {
        std::string n = text(c, "name"); auto it = std::find_if(doc_.vars.begin(), doc_.vars.end(), [&](auto& v) { return v.name == n; });
        if (it == doc_.vars.end()) bad("Unknown variable: " + n);
        if (flag(c, "keep_value")) {   // Each size that uses the variable gets its expression.
            const std::string e = it->expr, in = e.find_first_not_of("0123456789.") == std::string::npos ? e : "(" + e + ")"; doc_.vars.erase(it); auto put = [&](const std::string& x) { const size_t a = x.find_first_not_of(' '), z = x.find_last_not_of(' '); return a != std::string::npos && x.substr(a, z - a + 1) == n ? e : renameIn(x, n, in); };
            for (auto& v : doc_.vars) v.expr = put(v.expr);
            for (auto& f : doc_.features) {
                eachExpr(f.type, f.p, [&](json& x, const std::string&) { if (!x.is_number()) x = put(text(json{{"x", x}}, "x")); });
                if (f.sketch) { Sketch s = *f.sketch; for (auto& k : s.cons) k.expr = put(k.expr); f.sketch = std::make_shared<Sketch>(s); }
            }
            resolveSketches(); return json::object();
        }
        doc_.vars.erase(it); mustBeFree(n); return json::object();
    }
    bad("Unknown command: " + cmd);
}
void Session::renameAll(const std::string& a, const std::string& b) {
    for (auto& v : doc_.vars) { if (v.name == a) v.name = b; v.expr = renameIn(v.expr, a, b); }
    for (auto& f : doc_.features) {
        eachExpr(f.type, f.p, [&](json& x, const std::string&) { if (!x.is_number()) x = renameIn(text(json{{"x", x}}, "x"), a, b); });   // A number has no variable and keeps its exact value.
        if (f.sketch) { Sketch s = *f.sketch; for (auto& k : s.cons) { k.expr = renameIn(k.expr, a, b); if (k.name == a) k.name = b; } f.sketch = std::make_shared<Sketch>(s); }
    }
}
void Session::mustBeFree(const std::string& n) const {
    auto uses = [&](const std::string& e) { return renameIn(e, n, "?") != e; };
    for (auto& v : doc_.vars) if (uses(v.expr)) bad("The variable " + v.name + " uses this variable");
    for (auto& f : doc_.features) {
        json p = f.p; eachExpr(f.type, p, [&](const json& x, const std::string&) { if (uses(text(json{{"x", x}}, "x"))) bad(f.name + " uses this variable"); });
        if (f.sketch) for (auto& k : f.sketch->cons) if (uses(k.expr)) bad(f.name + " uses this variable");
    }
}
}
