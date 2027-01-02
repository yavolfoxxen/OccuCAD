// SPDX-License-Identifier: LGPL-2.1-or-later
// Functions for the files of the session: session.cpp, document.cpp, evaluate.cpp, state.cpp and cmd_*.cpp. Other files use session.h.
#pragma once
#include "session.h"
#include "gap.h"
#include "plate.h"
#include <functional>
#include <optional>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRep_Builder.hxx>
#include <OSD_ThreadPool.hxx>
#include <TopExp_Explorer.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS_Compound.hxx>
#include <gp_Trsf.hxx>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <numeric>
#include <set>
namespace vrcad {
// ---------------------------------------------------------------- session_util.cpp
inline constexpr double kPi = 3.14159265358979323846;
[[noreturn]] void bad(const std::string& t);
inline const char* const kGeo[] = {"point", "line", "circle", "arc", "spline", "ellipse"};
inline const char* const kCon[] = {"coincident", "point_on", "horizontal", "vertical", "parallel", "perpendicular", "tangent", "equal",
    "symmetric", "distance", "distance_x", "distance_y", "radius", "diameter", "angle", "lock", "rotated", "shifted", "gap", "far", "axis_diameter", "arc_length", "arc_angle", "even", "middle_line", "along"};
Con conFrom(const std::string& s);
V2 pt(const json& j);
json jp(V2 p);
json jv(const gp_XYZ& p);
Ref ref(const json& c, const char* k);
json jr(Ref r);
// Numbers from the interface can be floats, for example 3.0.
int num(const json& c, const char* k, int def = 0);
bool flag(const json& c, const char* k);
std::string text(const json& c, const char* k, const std::string& def = "");
std::vector<int> ints(const json& c, const char* k);
// The largest size or coordinate. OpenCASCADE can calculate without an end, or stop the app, if a number is very large.
inline constexpr double kLargest = 1e6;
// The accuracy of the triangles that the app shows. A solid that is larger than 5 m gets less accurate triangles. If not, it needs too many.
double value(const json& p, const char* k, const std::map<std::string, double>& v, const char* def = nullptr);
json sig(const EdgeSig& e);
EdgeSig sig(const json& j);
// The newest data of the references. The core writes it in "now" after each calculation. "p" keeps the selection of the user.
json cornerJson(const Corner& c);
Corner corner(const json& j);
const json& refs(const json& p, const char* k);
// ---------------------------------------------------------------- Moved solids
// "moves" has the full movement of each solid that a transform moved. "now" keeps the movement at the last calculation in "t".
// Thus a face that a feature uses is found again when the user changes the movement, also after a turn.
json trsfJson(const gp_Trsf& t);
gp_Trsf trsf(const json& j);
gp_Trsf moveOf(const Moves& m, int body);
bool sameMove(const gp_Trsf& a, const gp_Trsf& b);
// The movement of a body after the last calculation of a feature
gp_Trsf movedSince(const json& p, int body, const Moves& m);
TopoDS_Shape movedShape(const TopoDS_Shape& s, const gp_Trsf& t);
Vec3 movedPoint(Vec3 p, const gp_Trsf& t);
Vec3 movedDir(Vec3 p, const gp_Trsf& t);
EdgeSig movedSig(EdgeSig e, const gp_Trsf& t);
Corner movedCorner(Corner c, const gp_Trsf& t);
// The movement for the data of refs(p, k). The user selected the data in "p" on the solid as it is now.
gp_Trsf refMove(const json& p, const char* k, int body, const Moves& m);
std::vector<EdgeSig> refSigs(const json& p, const char* k, int body, const Moves& m);
// Finds a face or an edge, and keeps its new data.
int faceOf(const TopoDS_Shape& s, const json& p, const char* k, json& now, int body, const Moves& m, bool face = true);
EdgeSig sameTube(const TopoDS_Shape& s, const EdgeSig& e, bool sameRadius);   // The index is 0 if there is none
int sameTube(const TopoDS_Shape& s, const json& p, const char* k, json& now, int body, const Moves& m, bool sameRadius);   // If faceOf() finds nothing: a cylinder or a round hole with the same axis, for example a part of the old face. 0: none
// ---------------------------------------------------------------- document.cpp
// The selected areas of a sketch. The point of an area can move when a size changes, so the newest data is in "now".
json areasJson(const std::vector<AreaRef>& v);
std::vector<AreaRef> areasOf(const json& p);
inline const std::map<std::string, std::vector<const char*>> kExprs = {   // One line for each item. This prevents git conflicts.
    {"pipe", {"diameter", "wall", "bend"}},
    {"wrap", {"height"}},
    {"fill", {"size", "wall", "border", "depth", "length", "angle"}},
    {"pad", {"length", "length2", "begin", "gap", "gap2", "thin", "taper"}},
    {"pocket", {"length", "length2", "begin", "gap", "gap2", "thin", "taper"}},
    {"rib", {"thickness"}},
    {"revolve", {"angle", "angle2"}},
    {"groove", {"angle", "angle2"}},
    {"box", {"x", "y", "z"}},
    {"cylinder", {"radius", "height"}},
    {"sphere", {"radius"}},
    {"hole", {"diameter", "length", "head_diameter", "head_depth", "insert_diameter", "nut_width", "nut_depth", "nut_gap", "nut_angle", "nut_offset", "nut_slot"}},
    {"cone", {"radius", "radius2", "height"}},
    {"torus", {"radius", "radius2"}},
    {"sweep", {"twist", "scale_end"}},
    {"gear", {"module", "teeth", "pressure", "height", "backlash", "bore", "rim", "angle", "helix", "bevel", "shaft", "around"}},
    {"screw_post", {"height", "post", "post_depth", "foot", "nut_angle"}},
    {"grid_box", {"columns", "rows", "units", "spaces_x", "spaces_y", "grid", "unit", "wall", "floor", "magnet_diameter", "magnet_depth"}},
    {"boolean", {"clearance"}},
    {"bolt", {"diameter", "length", "pitch", "width", "height", "clearance"}},
    {"nut", {"diameter", "pitch", "width", "height", "clearance"}},
    {"fillet", {"radius", "radius2"}},
    {"chamfer", {"radius", "radius2", "angle"}},
    {"shell", {"thickness"}},
    {"draft", {"angle"}},
    {"move_faces", {"distance", "radius"}},
    {"helix", {"pitch", "height", "turns"}},
    {"thread", {"pitch", "length", "clearance"}},
    {"polar", {"count", "angle"}},
    {"linear", {"count", "step", "count2", "step2"}},
    {"path_pattern", {"count", "step"}},
    {"transform", {"dx", "dy", "dz", "rx", "ry", "rz"}},
    {"copy", {"dx", "dy", "dz", "rx", "ry", "rz"}},
    {"place", {"distance", "angle", "x", "y"}},
    {"scale", {"factor", "x", "y", "z"}},
    {"split", {"distance"}},
    {"lid", {"thickness", "distance", "lip", "lip_width", "lip_gap", "snap", "post", "post_depth", "clip_width", "clip_length", "clip_thickness", "clip_hook"}},
    {"hinge", {"diameter", "clearance", "border", "count"}},
    {"screws", {"depth", "length", "insert_diameter", "nut_gap", "nut_angle"}},
    {"pins", {"pin_size", "pin_depth", "pin_gap", "pin_angle"}},
    {"datum", {"offset", "angle", "along"}},
    {"sketch", {"offset", "angle"}},
    {"import", {"scale", "rx", "ry", "rz"}},
};
inline const std::map<std::string, std::string> kNames = {   // One line for each item. This prevents git conflicts.
    {"nut", "Nut"},
    {"bolt", "Bolt"},
    {"fill", "Fill"},
    {"wrap", "Wrap"},
    {"pipe", "Pipe"},
    {"rib", "Rib"},
    {"pad", "Pad"},
    {"pocket", "Pocket"},
    {"revolve", "Revolve"},
    {"groove", "Groove"},
    {"sweep", "Sweep"},
    {"loft", "Loft"},
    {"hole", "Hole"},
    {"box", "Box"},
    {"cylinder", "Cylinder"},
    {"sphere", "Sphere"},
    {"cone", "Cone"},
    {"torus", "Torus"},
    {"gear", "Gear"},
    {"screw_post", "Screw post"},
    {"grid_box", "Grid box"},
    {"boolean", "Boolean"},
    {"import", "Import"},
    {"mesh", "Mesh"},
    {"fillet", "Fillet"},
    {"chamfer", "Chamfer"},
    {"shell", "Shell"},
    {"draft", "Draft"},
    {"remove_faces", "Remove faces"},
    {"move_faces", "Move faces"},
    {"helix", "Helix"},
    {"thread", "Thread"},
    {"mirror", "Mirror"},
    {"polar", "Polar pattern"},
    {"linear", "Linear pattern"},
    {"path_pattern", "Path pattern"},
    {"point_pattern", "Point pattern"},
    {"transform", "Move"},
    {"copy", "Copy"},
    {"place", "Place"},
    {"split", "Split"},
    {"lid", "Lid"},
    {"pins", "Pins"},
    {"hinge", "Printed hinge"},
    {"screws", "Screw connection"},
    {"scale", "Scale"},
    {"remove", "Delete solid"},
    {"sketch", "Sketch"},
    {"datum", "Construction"},
};
// Calls f for each expression of a feature. The three numbers of "at" can also be expressions.
template<class P, class F> void eachExpr(const std::string& type, P& p, F f) {
    if (auto it = kExprs.find(type); it != kExprs.end()) for (auto* k : it->second) if (p.contains(k)) f(p[k], std::string(k));
    if (p.contains("at") && p["at"].is_array()) for (auto& x : p["at"]) if (x.is_string()) f(x, std::string("at"));
    for (auto* l : {"way", "from"}) if (p.contains(l) && p[l].is_array()) for (auto& q : p[l]) if (q.contains("at") && q["at"].is_array()) for (auto& x : q["at"]) if (x.is_string()) f(x, std::string(l));
    if (type == "datum" && p.contains("move") && p["move"].is_array()) for (auto& x : p["move"]) if (x.is_string()) f(x, std::string("move"));
    if (type == "import" && p.contains("set")) for (auto i = p["set"].begin(); i != p["set"].end(); ++i) f(i.value(), std::string("set"));   // The values of an inserted part
}
std::vector<std::vector<Geometry::Piece>> outlineFrom(const json& j);
json sketchJson(const Sketch& s);
// Changes the words in an expression. Used when a variable gets a new name.
std::string renameIn(const std::string& s, const std::string& a, const std::string& b);
// The link to a scan. It has only the name of the file, because the folder is different on each device.
json scanLink(const json& j);
// Examines the display data of one solid.
inline constexpr size_t kMostCopies = 100;   // Copies of one object on the print plate
json solidLook(const json& j);
// The data of a sculpture is a text in the format Base64. Only the library in sculpt/ reads it.
inline std::atomic<int> sculptStamp{0};
std::shared_ptr<const std::string> base64(const json& j, const std::string& what, size_t most);
std::shared_ptr<const std::string> sculptData(const json& j);
std::shared_ptr<const std::string> sculptFile(const std::string& path);   // The same text from a file
// A joint in the document: id, body, to, kind, on (the solid of the axis), face, sig, t, and optional angle, distance, flip, gear, ratio
json jointData(const json& j);
// The places of the objects on the print plate. An empty list: the object is not on the plate.
json platePlaces(const json& j);
int sculptFormat(const json& j);
void sculptureUse(const json& j, Sculpture& s);
// ---------------------------------------------------------------- evaluate.cpp
GridShape gridOf(const json& p, const std::map<std::string, double>& v);
// A gear with its position. A gear with "mate" is on a circle around the gear "mate", and their teeth fit together. See gear_mate.cpp.
struct GearPlace { gp_Ax3 ax; GearShape shape; gp_Ax3 center; double distance = 0, around = 0; };   // center: the first gear. distance: between the two centers
GearPlace gearPlace(const Document& d, const Feature& f, const std::map<std::string, double>& v, const Moves& moves = {});
// The points of a pipe. An item of "way" is a position, a corner of a solid, or the center of a round edge.
inline const char* const kLostPoint = " is lost. Move this point";
template<class B> std::vector<Vec3> wayPoints(const json& p, const std::map<std::string, double>& vars, const B& bodies, const Moves& m, json& now, const std::map<int, gp_Ax3>& planes) {
    std::vector<Vec3> out; json next = json::array(); bool any = false;
    for (auto& x : refs(p, "way")) {
        const size_t i = out.size(); const std::string name = "Point " + std::to_string(i + 1); json n = x;
        if (x.contains("at")) {
            const json& at = p["way"].at(i).at("at"); double q[3]; std::string e;   // The newest expressions
            for (size_t k = 0; k < 3; ++k) { const json& t = at.at(k); if (!t.is_string()) q[k] = t.get<double>(); else if (!evalExpr(t.get<std::string>(), vars, q[k], e)) bad(e); if (!(std::fabs(q[k]) <= kLargest)) bad("The position is too large"); }
            out.push_back({q[0], q[1], q[2]});
        } else if (const int id = num(x, "datum")) {   // A construction point
            auto a = planes.find(id); if (a == planes.end()) bad(name + kLostPoint); const gp_Pnt o = a->second.Location(); out.push_back({o.X(), o.Y(), o.Z()});
        } else {
            any = true; const int b = num(x, "body"); auto it = bodies.find(b); if (it == bodies.end()) bad(name + kLostPoint); const gp_Trsf t = refMove(p, "way", b, m);
            if (x.contains("corner")) { Corner c = movedCorner(corner(x.at("corner")), t); if (!findCorner(it->second, c)) bad(name + kLostPoint); n["corner"] = cornerJson(c); out.push_back(c.p); }
            else {
                std::vector<EdgeSig> e{movedSig(sig(x.at("edge")), t)}; if (!findItems(it->second, e, false) || e[0].kind != 2) bad(name + kLostPoint);
                n["edge"] = sig(e[0]); out.push_back(e[0].at);
            }
        }
        next.push_back(n);
    }
    if (any) now["way"] = next;
    return out;
}
// A pattern that fills a face or a closed shape of a sketch
FillShape fillOf(const json& p, const std::map<std::string, double>& vars);
gp_Ax3 fillPlane(const TopoDS_Shape& body, int face);
TopoDS_Shape wayLine(const json& p, const std::map<std::string, double>& vars, const std::vector<Vec3>& points);
SweepStyle sweepStyle(const json& p, const std::map<std::string, double>& vars);
// The shape that a feature uses: the selected areas of its sketch, or all closed shapes
int thinSide(const json& p);
TopoDS_Shape profileOf(const json& p, const Sketch& s, const gp_Ax3& a, const std::map<std::string, double>& vars, json* now = nullptr);
// The points that a hole or a pattern uses: points, model points and the centers of circles, but not guide points.
bool givesPoint(const Geometry& g);
inline const std::set<std::string> kPattern = {"mirror", "polar", "linear", "path_pattern", "point_pattern"};
inline const std::set<std::string> kAreas = {"pad", "pocket", "revolve", "groove", "helix", "sweep", "fill", "wrap"};
// All features that this feature uses. One feature can be in the list two times.
const Geometry* onlyPoint(const Sketch& s);
std::vector<int> sectionsOf(const json& p);
std::vector<int> usesOf(const json& p);
std::set<int> withUsers(const Document& d, int id, bool now);
inline const std::set<std::string> kSolid = {   // One line for each item. This prevents git conflicts.
    "fill",
    "wrap",
    "pipe",
    "pad",
    "pocket",
    "revolve",
    "groove",
    "sweep",
    "loft",
    "helix",
    "hole",
    "rib",
    "box",
    "cylinder",
    "sphere",
    "cone",
    "torus",
    "gear",
    "screw_post",
    "grid_box",
    "bolt",
    "nut",
    "import",
    "mesh",
};
Vec3 wayOf(const std::string& k);
bool toFace(const json& p);
// The lower and the upper end of a pad, along the normal of its sketch
std::pair<double, double> padEnds(const json& p, const std::map<std::string, double>& vars);
// A position with numbers or expressions
gp_Vec position(const json& p, const std::map<std::string, double>& vars);
gp_Ax3 fromFrame(const json& f);
bool onlyHome(const Document& d, int body, const Moves& m, const std::map<int, gp_Ax3>& planes);
json frameJson(const gp_Ax3& a);
gp_Vec halfWay(const gp_Ax3& a, const FaceInfo& q);
gp_Ax3 sketchPlane(const Document& d, const Feature& f, const std::map<std::string, double>& vars, const std::map<int, gp_Ax3>& planes, const std::map<int, TopoDS_Shape>& bodies, json& now, const Moves& moves = {}, const std::map<int, std::shared_ptr<const Sketch>>* solved = nullptr);
const Feature* ownerOf(const Document& d, const std::string& n);
std::string explained(const Document& d, const std::string& error);
// ---------------------------------------------------------------- screws.cpp
BoltShape boltOf(const Feature& f, const std::map<std::string, double>& v);
// ---------------------------------------------------------------- Screw sizes
// Holes for ISO metric screws, in millimetres. docs/research/SCREW_SIZES.md has the sources.
struct Screw { const char* name; double fine, normal, coarse, thread, bore, boreDepth, sink, nut, nutHeight, insert, insertOutside, insertShort, insertLong, head; };   // An insert length of 0: the table has none. head: the diameter of the head of a socket screw
inline const Screw kScrews[] = {
    {"M2", 2.2, 2.4, 2.6, 1.6, 4.4, 2.4, 4.5, 4, 1.6, 3.2, 3.6, 0, 3, 3.8}, {"M2.5", 2.7, 2.9, 3.1, 2.05, 5.5, 2.9, 5.6, 5, 2, 4, 4.6, 0, 4, 4.5},
    {"M3", 3.2, 3.4, 3.6, 2.5, 6.5, 3.4, 6.5, 5.5, 2.4, 4, 4.6, 3, 5.7, 5.5}, {"M4", 4.3, 4.5, 4.8, 3.3, 8, 4.4, 9.6, 7, 3.2, 5.6, 6.3, 4, 8.1, 7},
    {"M5", 5.3, 5.5, 5.8, 4.2, 10, 5.4, 10.65, 8, 4.7, 6.4, 7.1, 5.8, 9.5, 8.5}, {"M6", 6.4, 6.6, 7, 5, 11, 6.4, 12.85, 10, 5.2, 8, 8.7, 6.8, 12.7, 10},
    {"M8", 8.4, 9, 10, 6.8, 15, 8.6, 17.55, 13, 6.8, 9.7, 10.2, 6.8, 12.7, 13}, {"M10", 10.5, 11, 12, 8.5, 18, 10.6, 20.3, 16, 8.4, 12, 12.6, 0, 12.7, 16}};
inline const char* const kNut[] = {"nut", "nut_width", "nut_depth", "nut_gap", "nut_angle", "nut_offset", "nut_slot"};
struct HoleSize { double d, head, depth; bool cone; };
const Screw& screwOf(const json& p);
// The depth of a hole for a heat-set insert: 1 mm more than the insert
double insertDepth(const json& p);
// The sizes of a hole with the field "screw". A later change of the screw thus changes all of them.
HoleSize screwHole(const json& p);
// The posts and the holes of a lid with screws. A size that the user did not type comes from the table.
LidScrews lidScrews(const json& p, const std::map<std::string, double>& vars);
PostShape postShape(const json& p, const std::map<std::string, double>& vars);
LidClips lidClips(const json& p, const std::map<std::string, double>& vars);
// ---------------------------------------------------------------- inserted.cpp
// The values that the user changed in an inserted part, with the variables of the open part
std::map<std::string, double> setOf(const json& p, const std::map<std::string, double>& vars);
json importZero(const Feature& f, const std::map<std::string, double>& vars, const Vec3* down);   // import_zero.cpp
void setValues(Feature& f, const json& set);
std::shared_ptr<Inserted> readPart(const std::string& path);
// ---------------------------------------------------------------- pictures.cpp
json sizesOf(const Picture& p);
std::shared_ptr<const std::string> pictureData(const json& j);
// Examines the position and the size of a picture.
void checkPicture(Picture& p);
void readSizes(Picture& p, const json& c);
void readCamera(Picture& p, const json& c);
// The plane of the picture goes up by this distance, in the direction of the camera. An object on the higher plane is nearer to the camera, so the photo shows it too large.
// The lines from the camera give the correct size. The point below the camera stays.
void liftPicture(Picture& p, double up);
// ---------------------------------------------------------------- cmd_sketch.cpp
// A copy of a sketch for a different plane. Its model edges do not follow the solid, and it has no named sizes.
Sketch freeCopy(const Sketch& s);
void fixGeo(Sketch& s, const Geometry& g);
std::vector<std::pair<int, Geometry>> faceLines(const TopoDS_Shape& s, int face, const gp_Ax3& plane);   // All edges of a face as different lines on the plane
bool faceCopyOk(const Sketch& s, const FaceCopy& c);   // False if a line is gone or trimmed. Then the sketch does not follow the full face.
// Adds and removes lines of copied faces. "since" gives the movement of a solid after the last calculation. Gives 2 if lines changed, 1 if only the data of a face changed, or 0.
int followFaces(Sketch& s, const std::map<int, TopoDS_Shape>& bodies, const gp_Ax3& plane, const std::function<gp_Trsf(int)>& since);
// ---------------------------------------------------------------- cmd_feature.cpp
// The movement of a body after a feature, until the step that the app shows
gp_Trsf movedAfter(const Result& r, int feature, int body);
void noStretch(const Result& r, const Document& d, int feature, int body);
// Finds the feature that made a face or an edge.
int madeBy(const Result& r, int body, const Item& i);
// The same result as madeBy for each face of a body. One search through the history does all faces.
std::vector<int> facesMadeBy(const Result& r, int body);
// ---------------------------------------------------------------- cmd_table.cpp
// A PLY file from the library in sculpt/
TriMesh readPly(const std::string& path);
void boxOf(const TriMesh& m, Vec3& lo, Vec3& hi);
void moveMesh(TriMesh& m, const gp_Trsf& t);
// From the turned object to its place: the center of its box goes to the place, and its bottom to Z = 0.
gp_Trsf placeOf(Vec3 lo, Vec3 hi, double x, double y, double angle);
}
