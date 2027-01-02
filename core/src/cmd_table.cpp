// SPDX-License-Identifier: LGPL-2.1-or-later
// The commands for the print plate, the joints and the sculptures.
#include "session_util.h"
#include "datum.h"
#include <cmath>
#include <numbers>
#include <gp_Lin.hxx>
#include <TopoDS.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopExp.hxx>
#include <BRepAdaptor_Surface.hxx>
namespace vrcad {
// The joints. The movement is only for the view, so the interface keeps the angles and the distances.
std::vector<Joint> Session::joints(const json& all) {
    std::vector<Joint> out;
    for (auto& x : all) {
        Joint j; j.id = x["id"]; j.body = x["body"]; j.to = x["to"]; const std::string k = x["kind"]; j.turns = k != "slide"; j.slides = k != "hinge"; j.gear = num(x, "gear"); j.ratio = x.value("ratio", 0.0);
        auto a = jointAxis_.find(j.id); j.good = a != jointAxis_.end(); if (j.good) j.axis = a->second; if (flag(x, "flip")) j.axis.Reverse();
        if (x.contains("angle")) j.angle = std::array<double, 2>{x["angle"][0], x["angle"][1]}; if (x.contains("distance")) j.distance = std::array<double, 2>{x["distance"][0], x["distance"][1]};
        out.push_back(j);
    }
    for (auto& j : out) if (j.gear && j.ratio == 0) for (auto& k : out) if (k.id == j.gear) {   // From the teeth. Two outer gears turn in opposite directions.
        const Feature *f = doc_.find(j.body), *g = doc_.find(k.body); if (!f || !g || f->type != "gear" || g->type != "gear") continue;
        try {   // The direction is relative to the axis of each gear. A right-hand worm turns its gear as an outer gear does.
            const auto v = vars(); const GearPlace p = gearPlace(doc_, *f, v), q = gearPlace(doc_, *g, v); const GearShape &a = p.shape, &b = q.shape; if (!b.teeth || (a.rack && b.rack)) continue; const auto r = result();
            auto along = [&](const Joint& k, const GearPlace& o, const gp_Dir& to) { const double c = k.axis.Direction().Dot(to.Transformed(r ? movedAfter(*r, k.body, k.body) : gp_Trsf())); return o.shape.rack && std::fabs(c) < 0.999 ? 0 : c < 0 ? -1 : 1; };
            if (a.rack || b.rack) {   // The pitch line of the rack has the speed of the pitch circle of the gear.
                const Joint &bar = a.rack ? j : k, &wheel = a.rack ? k : j; const GearPlace &at = a.rack ? p : q, &w = a.rack ? q : p; if (bar.turns || !wheel.turns) continue; const double turn = at.shape.angle * std::numbers::pi / 180;
                const double f = gearSize(w.shape).pitch / 2 * std::numbers::pi / 180 * along(bar, at, gp_Dir(gp_Vec(at.ax.XDirection()) * std::cos(turn) + gp_Vec(at.ax.YDirection()) * std::sin(turn))) * along(wheel, w, w.ax.Direction()); if (f != 0) j.ratio = a.rack ? 1 / f : f; continue;
            }
            if (!j.turns || !k.turns) continue; double way = a.internal != b.internal ? 1 : -1;
            if (a.worm != b.worm || (a.bevel && b.bevel)) {
                way *= along(j, p, p.ax.Direction()) * along(k, q, q.ax.Direction()) * ((a.worm ? a : b).helix < 0 ? -1 : 1);
            } else way *= j.axis.Direction().Dot(k.axis.Direction()) < 0 ? -1 : 1;
            j.ratio = (double)a.teeth / b.teeth * way;
        } catch (...) {}
    }
    return out;
}
json Session::jointCmd(const std::string& op, const json& c) {
    auto r = result();
    auto itemOf = [&](const json& c, int& on) { Item i; on = num(c, "on"); i.face = num(c, "face"); i.edge = num(c, "edge"); if (!r->bodies.count(on)) bad("The body does not exist"); if (!i.face == !i.edge) bad("Select a face or an edge"); return i; };
    if (op == "axis") { int on; const Item i = itemOf(c, on); const PlaceItem p = placeItem(r->bodies.at(on).shape, i); return {{"at", {p.at.X(), p.at.Y(), p.at.Z()}}, {"dir", {p.dir.X(), p.dir.Y(), p.dir.Z()}}, {"flat", p.flat}}; }
    if (op == "set") {
        const int id = num(c, "joint"); json all = doc_.joints, o = json::object(); size_t at = all.size();
        if (id) { for (size_t i = 0; i < all.size(); ++i) if (all[i]["id"] == id) at = i; if (at == all.size()) bad("The joint does not exist"); o = all[at]; }
        else { o["body"] = num(c, "body"); o["to"] = num(c, "to"); o["id"] = doc_.nextId; }
        if (c.contains("to")) o["to"] = num(c, "to");
        for (auto* k : {"kind", "angle", "distance", "flip", "gear", "ratio"}) if (c.contains(k)) o[k] = c[k];
        if (!id || c.contains("face") || c.contains("edge")) {
            int on; const Item i = itemOf(c, on); const TopoDS_Shape& s = r->bodies.at(on).shape; const PlaceItem p = placeItem(s, i); o["on"] = on; o["face"] = i.face != 0; o["sig"] = sig(i.face ? faceSig(s, i.face) : edgeSig(s, i.edge));
            o["t"] = trsfJson(r->shown ? moveOf(r->moves[r->shown - 1], on) : gp_Trsf()); jointAxis_[o["id"]] = gp_Ax1(p.at, gp_Dir(p.dir));
        }
        const int body = o["body"], to = o["to"]; if (!r->bodies.count(body) || (to && !r->bodies.count(to))) bad("The body does not exist"); if (body == to) bad("Select two different solids");
        o = jointData(o); if (at == all.size()) all.push_back(o); else all[at] = o;
        for (auto i = all.begin(); i != all.end();) if (const int b = (*i)["body"], t = (*i)["to"]; doc_.find(b) && (!t || doc_.find(t))) ++i; else i = all.erase(i);   // Joints of deleted solids. A solid after the marker, or one with an error, can come back.
        for (auto& x : all) if (const int g = num(x, "gear"); g && std::none_of(all.begin(), all.end(), [&](auto& y) { return y["id"] == g; })) { if (x["id"] == o["id"] && c.contains("gear")) bad("Select the joint of the second gear"); x.erase("gear"); }
        const auto now = joints(all); if (const std::string e = wrongJoints(now); !e.empty()) bad(e);
        for (auto& j : now) if (j.id == o["id"] && j.gear && j.ratio == 0) bad("The app knows the ratio of two gears only. Type the ratio");
        doc_.joints = all; if (!id) ++doc_.nextId; return {{"joint", o["id"]}};
    }
    if (op == "teeth") {   // Makes the joints of two gears that fit, and connects them. A joint that is there already stays.
        const Feature* f = doc_.find(num(c, "feature")); if (!f || f->type != "gear" || !num(f->p, "mate")) bad("Select a gear that turns with a different gear"); const Feature* g = doc_.find(num(f->p, "mate")); if (!g) bad("The first gear does not exist before this gear"); const auto v = vars();
        auto make = [&](const Feature& k) {
            for (auto& x : doc_.joints) if (x["body"] == k.id) return x["id"].get<int>();
            const auto b = r->bodies.find(k.id); if (b == r->bodies.end()) bad("The gear is not a solid now"); const TopoDS_Shape& s = b->second.shape; const GearPlace o = gearPlace(doc_, k, v); const gp_Trsf t = movedAfter(*r, k.id, k.id); gp_Dir along = o.ax.Direction(); const gp_Pnt at = o.ax.Location().Transformed(t); const bool rack = o.shape.rack;
            if (rack) along = gp_Dir(gp_Vec(o.ax.XDirection()).Rotated(o.ax.Axis(), o.shape.angle * std::numbers::pi / 180)); along.Transform(t); TopTools_IndexedMapOfShape m; TopExp::MapShapes(s, TopAbs_FACE, m); int face = 0;
            for (int i = 1; i <= m.Extent() && !face; ++i) { const BRepAdaptor_Surface q(TopoDS::Face(m(i)), false); gp_Ax1 a; if (q.GetType() == GeomAbs_Plane ? rack && q.Plane().Axis().Direction().IsParallel(along, 1e-6) : !rack && axisOf(s, {i, 0}, a) && a.Direction().IsParallel(along, 1e-6) && gp_Lin(a).Distance(at) < 1e-5) face = i; }
            if (!face) bad("The app cannot find the axis of this gear. Make its joint with the tool Joint"); return jointCmd("set", {{"body", k.id}, {"to", 0}, {"on", k.id}, {"face", face}, {"kind", rack ? "slide" : "hinge"}})["joint"].get<int>();
        };
        const int first = make(*g), second = make(*f); jointCmd("set", {{"joint", second}, {"gear", first}, {"ratio", 0}}); return {{"joint", second}, {"first", first}};
    }
    if (op == "delete") {
        const int id = num(c, "joint"); bool found = false;
        for (auto i = doc_.joints.begin(); i != doc_.joints.end();) if ((*i)["id"] == id) { i = doc_.joints.erase(i); found = true; } else { if (num(*i, "gear") == id) { i->erase("gear"); i->erase("ratio"); } ++i; }
        if (!found) bad("The joint does not exist"); return json::object();
    }
    if (op == "move") {   // Gives the positions of the solids. "touch": also find where they go into each other.
        const auto all = joints(doc_.joints); JointValues v; std::vector<Joint> there; for (auto& j : all) if (r->bodies.count(j.body) && (!j.to || r->bodies.count(j.to))) there.push_back(j);
        if (c.contains("values")) for (auto& [k, x] : c["values"].items()) for (auto& j : there) if (std::to_string(j.id) == k) v[j.id] = {x.at(0).get<double>(), x.at(1).get<double>()};
        for (auto& [id, x] : v) if (!std::isfinite(x.angle) || !std::isfinite(x.distance)) bad("The value is not correct");
        auto one = [&](const char* k) { std::optional<double> x; if (c.contains(k)) { x = c[k].get<double>(); if (!std::isfinite(*x) || std::fabs(*x) > 1e6) bad("The value is not correct"); } return x; };
        const auto angle = one("angle"), distance = one("distance"); if (num(c, "joint")) moveJoint(there, v, num(c, "joint"), angle, distance); else for (auto& j : there) if (v.count(j.id)) moveJoint(there, v, j.id, v[j.id].angle, v[j.id].distance);
        const auto poses = jointPoses(there, v); json q = json::object(), w = json::object(); for (auto& [b, t] : poses) q[std::to_string(b)] = trsfJson(t); for (auto& [k, x] : v) w[std::to_string(k)] = {x.angle, x.distance};
        if (flag(c, "touch")) { std::vector<TouchPart> parts; for (auto& [id, b] : r->bodies) if (!isFrame(doc_, id) && !doc_.solids.value(std::to_string(id), json::object()).value("hidden", false)) { auto t = poses.find(id); parts.push_back({id, b.mesh, t == poses.end() ? gp_Trsf() : t->second}); } touch_.move(std::move(parts)); }
        return {{"values", w}, {"poses", q}};
    }
    bad("Unknown command: joint." + op);
}
// The print plate. The places are only for the print, and the model does not move.
gp_Trsf Session::printTurn(int id, const TopoDS_Shape& s) const {
    gp_Trsf t; const json k = doc_.solids.value(std::to_string(id), json::object()); if (!k.contains("print")) return t;
    const int face = printFace_.count(id) ? printFace_.at(id) : 0; if (!face) { const std::string n = text(k, "name"); bad("The print side of " + (n.empty() ? "Body" + std::to_string(id) : n) + " is gone. Select it again, or remove it"); }
    const FaceInfo q = faceInfo(s, face); const gp_Vec n(q.normal.x, q.normal.y, q.normal.z), down(0, 0, -1);
    if (n.Angle(down) > 1e-9) t.SetRotation(gp_Ax1(gp_Pnt(0, 0, 0), n.Angle(down) > kPi - 1e-9 ? gp_Dir(1, 0, 0) : gp_Dir(n.Crossed(down))), n.Angle(down));
    return t;
}
TriMesh readPly(const std::string& path) {
    TriMesh all;
    for (auto& q : readMesh(readFile(path), "ply")) { const int n = (int)all.pos.size(); all.pos.insert(all.pos.end(), q.pos.begin(), q.pos.end()); for (int i : q.tri) all.tri.push_back(n + i); all.paint = std::move(q.paint); all.bare = std::move(q.bare); }   // A PLY file has one mesh.
    if (all.tri.empty()) bad("The sculpture is empty");
    return all;
}
void boxOf(const TriMesh& m, Vec3& lo, Vec3& hi) {
    lo = {1e300, 1e300, 1e300}; hi = {-1e300, -1e300, -1e300};
    for (auto& p : m.pos) { lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)}; hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)}; }
}
void moveMesh(TriMesh& m, const gp_Trsf& t) { for (auto& p : m.pos) { gp_Pnt q(p.x, p.y, p.z); q.Transform(t); p = {q.X(), q.Y(), q.Z()}; } }
gp_Trsf placeOf(Vec3 lo, Vec3 hi, double x, double y, double angle) {
    gp_Trsf a, r, b; a.SetTranslation(gp_Vec(-(lo.x + hi.x) / 2, -(lo.y + hi.y) / 2, -lo.z)); r.SetRotation(gp_Ax1(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1)), angle * kPi / 180); b.SetTranslation(gp_Vec(x, y, 0));
    return b * r * a;
}
json Session::plateCmd(const std::string& op, const json& c) {
    if (op == "objects") {   // The objects of the print on their print sides. "skip" and "meshes" are the same as for "export".
        auto r = waitShort(5); absorb(); plate_.clear();
        const std::vector<int> skip = c.contains("skip") ? c["skip"].get<std::vector<int>>() : std::vector<int>();
        for (auto& [id, b] : r->bodies) if (!isFrame(doc_, id) && std::find(skip.begin(), skip.end(), id) == skip.end()) {
            const json k = doc_.solids.value(std::to_string(id), json::object()); PlateObject o; o.id = id; o.name = text(k, "name"); o.color = text(k, "color"); if (o.name.empty()) o.name = "Body" + std::to_string(id);
            gp_Trsf t; try { t = printTurn(id, b.shape); } catch (const KernelError&) { o.gone = true; }
            exactBounds(movedShape(b.shape, t), o.lo, o.hi);
            for (size_t i = 0; i + 2 < b.mesh->pos.size(); i += 3) o.mesh.pos.push_back({b.mesh->pos[i], b.mesh->pos[i + 1], b.mesh->pos[i + 2]});
            o.mesh.tri = b.mesh->tri; moveMesh(o.mesh, t); plate_.push_back(std::move(o));
        }
        if (c.contains("meshes")) for (auto& m : c["meshes"]) {
            PlateObject o; const int body = num(m, "body"); o.id = body ? body : num(m, "id"); o.name = text(m, "name"); o.color = text(m, "color"); o.mesh = readPly(text(m, "path"));
            if (auto it = r->bodies.find(body); it != r->bodies.end()) try { moveMesh(o.mesh, printTurn(body, it->second.shape)); } catch (const KernelError&) { o.gone = true; }
            boxOf(o.mesh, o.lo, o.hi); plate_.push_back(std::move(o));
        }
        json all = json::array();
        for (auto& o : plate_) {
            moveMesh(o.mesh, placeOf(o.lo, o.hi, 0, 0, 0)); std::vector<V2> p; for (auto& q : o.mesh.pos) p.push_back({q.x, q.y}); json line = json::array(); for (V2 q : convexOutline(std::move(p))) line.push_back({q.x, q.y});
            json x = {{"id", o.id}, {"name", o.name}, {"color", o.color}, {"size", {o.hi.x - o.lo.x, o.hi.y - o.lo.y, o.hi.z - o.lo.z}}, {"outline", line}, {"side_gone", o.gone}}; all.push_back(std::move(x));
        }
        return {{"objects", all}};
    }
    if (op == "set") { json p = platePlaces(c.at("objects")); for (auto& [k, x] : p.items()) doc_.plate[k] = x; return json::object(); }   // The other objects keep their places.
    if (op == "clear") { doc_.plate = json::object(); return json::object(); }
    if (op == "arrange") {   // For the objects of the last "plate.objects"
        const double w = c.at("width"), d = c.at("depth"), gap = c.value("gap", 5.0); const bool missing = flag(c, "only_new");
        if (!(w > 0 && w <= 1e5 && d > 0 && d <= 1e5 && gap >= 0 && gap <= 1e4)) bad("The size of the print plate is not correct");
        std::vector<PlateBox> boxes; std::vector<PlateUsed> used; size_t total = 0;
        for (auto& o : plate_) {
            const double x = o.hi.x - o.lo.x, y = o.hi.y - o.lo.y; const std::string k = std::to_string(o.id); const bool there = doc_.plate.contains(k);
            size_t n = there ? doc_.plate[k].size() : 1; if (c.contains("copies") && c["copies"].contains(k)) { const int q = num(c["copies"], k.c_str()); if (q < 0 || q > (int)kMostCopies) bad("An object can have 100 copies or less"); n = q; }
            if ((total += n) > 200) bad("The print plate can have 200 objects or less");
            if (missing && there) for (auto& p : doc_.plate[k]) { const double a = p[2].get<double>() * kPi / 180, u = std::fabs(std::cos(a)), v = std::fabs(std::sin(a)); used.push_back({p[0], p[1], x * u + y * v, x * v + y * u}); }
            else for (size_t i = 0; i < n; ++i) boxes.push_back({o.id, x, y});
        }
        int outside = 0; const auto places = arrangePlate(boxes, used, w, d, gap, outside);
        for (auto& o : plate_) if (const std::string k = std::to_string(o.id); !missing || !doc_.plate.contains(k)) { json q = json::array(); for (size_t i = 0; i < boxes.size(); ++i) if (boxes[i].id == o.id) q.push_back({places[i].x, places[i].y, places[i].angle}); doc_.plate[k] = q; }
        return {{"outside", outside}};
    }
    bad("Unknown command: plate." + op);
}
std::vector<float> Session::plateTriangles(int id) const {
    std::vector<float> out; for (auto& o : plate_) if (o.id == id) for (int i : o.mesh.tri) { const Vec3& p = o.mesh.pos[i]; out.insert(out.end(), {(float)p.x, (float)p.y, (float)p.z}); }
    return out;
}
// A sculpture has no effect on the solids.
json Session::sculptureCmd(const std::string& op, const json& c) {
    const int id = num(c, "sculpture"); auto it = std::find_if(doc_.sculptures.begin(), doc_.sculptures.end(), [&](auto& s) { return s.id == id; });
    if (id && it == doc_.sculptures.end()) bad("The sculpture does not exist");
    if (op == "set") {
        const json look = solidLook(c); Sculpture s; if (id) s = *it;
        if (c.contains("data") || c.contains("data_file")) { s.data = c.contains("data") ? sculptData(c["data"]) : sculptFile(text(c, "data_file")); s.format = sculptFormat(c); s.stamp = ++sculptStamp; } else if (!id) bad("The sculpture has no data");
        if (look.contains("name")) s.name = text(look, "name");
        if (c.contains("color")) s.color = text(look, "color");
        if (c.contains("hidden")) s.hidden = flag(c, "hidden");
        sculptureUse(c, s);
        if (id) { *it = s; return {{"sculpture", id}, {"stamp", s.stamp}}; }
        s.id = doc_.nextId++; if (s.name.empty()) for (int n = 1;; ++n) { s.name = "Sculpture " + std::to_string(n); if (std::none_of(doc_.sculptures.begin(), doc_.sculptures.end(), [&](auto& q) { return q.name == s.name; })) break; }
        doc_.sculptures.push_back(s); return {{"sculpture", s.id}, {"stamp", s.stamp}};
    }
    if (!id) bad("Select a sculpture");
    if (op == "get") {   // "path": in a file. Large data is then not in the answer.
        const std::string path = text(c, "path"); if (path.empty()) return {{"data", *it->data}};
        std::ofstream f(path, std::ios::binary); f.write(it->data->data(), (std::streamsize)it->data->size()); f.close(); if (!f) bad("The app cannot write the file");
        return json::object();
    }
    if (op == "delete") { doc_.sculptures.erase(it); return json::object(); }
    bad("Unknown command");
}
}
