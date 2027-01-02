// SPDX-License-Identifier: LGPL-2.1-or-later
// The document and the command interface. See docs/INTERFACE.md.
#pragma once
#include "cage.h"
#include "expr.h"
#include "formats.h"
#include "fit.h"
#include "joints.h"
#include "line_pattern.h"
#include "track.h"
#include "touch.h"
#include "thin.h"
#include "kernel.h"
#include "own_copy.h"
#include "nlohmann/json.hpp"
#include <array>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include "stop.h"
#include <thread>
namespace vrcad {
using json = nlohmann::json;

class Inserted;
struct Measured;   // measures.h
struct Feature {
    int id = 0;
    std::string type, name;
    bool suppressed = false;
    json p = json::object();      // Fields from the interface document.
    // Only for sketches:
    std::shared_ptr<const Sketch> sketch;
    // Only for "import":
    std::shared_ptr<Imported> solid;
    // Only for "import" of a saved part. Then "solid" is empty.
    std::shared_ptr<Inserted> part;
    // Only for "mesh":
    std::shared_ptr<const Cage> cage;
};
// A sculpture of digital clay. The library in sculpt/ makes the data, and the core only keeps it. All copies of the document share the data.
struct Sculpture {
    int id = 0;
    std::string name, color;
    bool hidden = false;
    std::shared_ptr<const std::string> data;
    std::string how;              // Its function in the final part: "" (a separate object), "add", "cut" or "common"
    std::vector<int> replaces;    // Solids that are not in the final part, because this sculpture is a copy of them
    int format = 1;               // Of the data. The core does not read the data, but an old app cannot read a format of 2 or more.
    int stamp = 0;                // Different for each data. It tells the interface that the clay is different.
};
// A picture on the plane of a sketch, to draw over it. The core only keeps the data. All copies of the document share it.
struct Picture {
    int sketch = 0;
    std::shared_ptr<const std::string> data;
    double x = 0, y = 0, w = 100, h = 100, angle = 0;   // The center, the size in mm, and the angle in degrees
    double strength = 0.6;        // 0 to 1. 1: the picture is not transparent.
    bool hidden = false;
    int stamp = 0;                // Different for each data
    struct Size { double at[4]; bool circle; double real; bool use; };   // Two points: x in widths and y in heights, from the center. real: the true size in mm, or 0. use: the scale uses it
    std::vector<Size> sizes;      // Sizes that the user measures in the picture
    double eyeX = 0, eyeY = 0, eye = 0;   // The camera above the picture: from the center, along the sides of the picture, and the distance. The unit is the width. 0: not known
};
struct Document {
    std::vector<Variable> vars;
    std::vector<Feature> features;
    int nextId = 1;
    int marker = 0;               // The last visible feature. 0: all features are visible.
    json scan = json::object();   // The link to a scan: file, unit, origin. The core only keeps it.
    // The display data of the solids. The key is the id of the solid. Each item can have name, color, hidden, and print (the face that goes on the printer).
    json solids = json::object();
    std::vector<Sculpture> sculptures;
    std::vector<Picture> pictures;   // One or none for each sketch
    json joints = json::array();     // The joints between solids. The movement is only for the view.
    json measures = json::array();   // The kept measurements: id, name, of, the ends a, b and c, and v, the last value
    json views = json::array();      // The kept views: name, data. The core only keeps the data.
    json plate = json::object();     // The print plate: the id of a solid or a sculpture, and the places of its copies, [[x, y, angle], ...]
    size_t visible() const;       // The number of visible features
    void show(size_t n);          // Puts the marker after n features
    void insert(const Feature& f);   // Puts a new feature at the marker
    Feature* find(int id);
    const Feature* find(int id) const;
};
struct BodyResult { TopoDS_Shape shape; std::shared_ptr<const Mesh> mesh; };
using Moves = std::map<int, gp_Trsf>;      // body to the sum of its movements (feature "transform")
struct Cut { int back = 0; gp_Ax3 plane; TopoDS_Shape solid; gp_Trsf move; };   // A flat split: the solid before it, and the movement of this solid at that time
struct Result {
    std::map<int, BodyResult> bodies;
    std::map<int, std::string> errors;     // feature id to text
    std::map<int, gp_Ax3> planes;          // sketch id to plane. Also the construction objects: the Z direction is the normal or the axis
    struct DatumInfo { double size = 0; int solutions = 1; };
    std::map<int, DatumInfo> datums;
    std::map<int, json> now;               // feature id to the newest data of its faces and edges
    // Sketches that moved because a projected edge moved: the old sketch and the new sketch.
    std::map<int, std::pair<std::shared_ptr<const Sketch>, std::shared_ptr<const Sketch>>> moved;
    std::vector<std::pair<int, std::map<int, TopoDS_Shape>>> steps;   // The bodies after each feature
    std::vector<Moves> moves;              // The movements after each feature. The sequence is the same as in "steps".
    std::map<int, std::array<double, 6>> stretched;   // A scale with different factors: the feature, its factors and the point that stays
    std::map<int, Cut> cuts;               // The flat splits that keep the two sides
    std::map<int, std::vector<CopyPlace>> copies;   // For each pattern: where its copies are
    std::map<int, std::pair<json, std::shared_ptr<const Measured>>> measures;   // For each kept measurement: its data in the document, and the result
    struct Follow { json from; int item = 0; EdgeSig now; };   // "from" is the data in the document. item: the number of the face or the edge now, or 0
    bool early = false;                    // The bodies are from an earlier point of the history. Then the document keeps its data of the joints and the print sides.
    std::map<int, Follow> joints, prints;  // The axis of each joint, and the print side of each solid
    std::map<int, int> partOf;             // A solid that a split made: the solid before the split
    size_t shown = 0;                      // "bodies" are the bodies after this number of steps
    double ms = 0;
    double meshMs = 0;                     // The part of this time for the triangles
    int slowest = 0; double slowestMs = 0; // The feature that needed the most time in this run
    uint64_t serial = 0;
    int cached = 0;                        // number of features that the evaluator did not calculate again
};
// Calculates the solids. It keeps the result of each step.
class Evaluator {
public:
    StopLimits limits;                     // A feature that needs more time or more memory gets an error.
    bool compare = true;                   // Compare the new solids with the old solids, to find faces and edges again.
    Result run(const Document& d, const std::atomic<uint64_t>* newest = nullptr, uint64_t mine = 0, int view = 0);   // view: show the bodies before this feature
    // Calculates one feature again with other sizes. It gives the solids after the feature. Not for a feature that repeats another feature.
    static std::map<int, TopoDS_Shape> redo(const Document& d, const Feature& f, const std::map<std::string, double>& vars, const std::map<int, TopoDS_Shape>& before, const std::map<int, gp_Ax3>& planes, const Moves& moves);
private:
    struct Tool { std::vector<TopoDS_Shape> shapes; char op = '+'; int body = 0; std::vector<Tool> more = {}; TopoDS_Shape line = {}; };   // line: the path of a pipe, for a sweep or a pattern.   // more: a pattern of more than one feature.
    struct Step { std::string key; std::map<int, TopoDS_Shape> bodies; std::map<int, Tool> tools; std::map<int, std::string> sketchDeps; std::string error; json now = json::object(), inputNow; Moves moves; std::map<int, Cut> cuts = {}; std::map<int, std::vector<CopyPlace>> copies = {}; };
    std::vector<Step> steps_;
    struct Past { std::map<int, TopoDS_Shape> bodies; Moves moves; std::vector<Track::Link> links; };
    static constexpr size_t kPast = 3;
    std::map<int, std::vector<Past>> past_;   // For each feature that uses a face or an edge: the solids before it in the last correct calculations. The newest is first.
    std::map<int, std::vector<Past>> ends_;   // The same for the solid of each joint (its id) and of each print side (-1 * the solid)
    static std::vector<Track::Past> movedPast(const std::vector<Past>& all, const Moves& moved);
    std::map<int, std::pair<std::shared_ptr<const Sketch>, std::string>> keys_;   // The key text of each sketch, for the same pointer.
    std::map<int, std::pair<TopoDS_Shape, std::shared_ptr<const Mesh>>> meshes_;
    struct Kept { json from; std::vector<Past> past; std::map<int, TopoDS_Shape> on; std::shared_ptr<const Measured> r; bool used = false; };
    std::map<std::pair<int, int>, Kept> kept_;   // For each measurement and each place in the history where a feature uses it (0: the end)
    std::shared_ptr<const Measured> measured(const json& m, int place, const std::map<int, TopoDS_Shape>& solids, const Moves& moved);
    OwnCopies copies_;                     // The solids of a result are copies, because a different thread reads them.
    TopoDS_Shape beforePattern(const Document& d, int body, const std::map<std::string, double>& vars, double& deep) const;
    void apply(const Document& d, const Feature& f, const std::map<std::string, double>& vars, Step& s, const std::map<int, gp_Ax3>& planes, const std::map<int, std::shared_ptr<const Sketch>>& solved);
};
// A saved part that is in the open part. It keeps its own features and variables. All copies of the document share it.
class Inserted {
public:
    static constexpr int kMostLevels = 5;  // A part in a part in a part. This stops a part that contains itself.
    explicit Inserted(Document d);         // It removes the data that gives no solid: clay, pictures, the scan and the looks.
    const Document& doc() const { return doc_; }
    int levels() const { return levels_; }
    std::map<std::string, double> vars(const std::map<std::string, double>& set) const;   // All variables of the part, with these values
    TopoDS_Shape shape(const std::map<std::string, double>& set);   // Its solids. It keeps the steps, so the next change is quicker.
    const int id;                          // Different for each part
    static std::shared_ptr<Inserted> make(Document d);   // Gives the same object again for the same part, so its data is in the memory one time.
private:
    Document with(const std::map<std::string, double>& set) const;
    Document doc_; int levels_ = 1;
    std::mutex m_; Evaluator run_, again_; std::deque<std::pair<std::map<std::string, double>, TopoDS_Shape>> done_;
};
// The data of one sketch for the display. Session::state fills it.
struct SketchShown { std::shared_ptr<const Sketch> sketch; gp_Ax3 plane; bool closed = false; int dof = -1; std::vector<int> conflicts, redundant, free; };
json sketchHead(const SketchShown& s);                    // The data of a sketch in state(), without "geos" and "constraints".
json geoState(const Geometry& g, bool free);              // One item of "geos".
json conState(const Constraint& c);                       // One item of "constraints".
bool sameGeo(const Geometry& a, const Geometry& b);       // True if geoState gives the same data for the two.
bool sameCon(const Constraint& a, const Constraint& b);   // True if conState gives the same data for the two.
class Session {
public:
    StopLimits limits;                     // Change it only before the first command.
    Session();
    ~Session();
    json exec(const json& cmd);            // Does not throw.
    // The document for the interface. If "sketches" is not null, the function puts the sketches there and not in the result.
    // It gives the same pointer again if a sketch did not change.
    // With "sketches", the result has no data in "sketches". The caller gets the sketches, and makes data only for the parts that changed.
    json state(std::map<int, SketchShown>* sketches = nullptr);
    std::shared_ptr<const Result> result();      // The newest finished result.
    std::shared_ptr<const Result> waitShort(double seconds);   // The same as wait(), but an error after this time.
    json saveStatus();                            // Gives an error of a save with "background" only one time.
    double calculating();                         // The seconds since the last change of the solids, or 0 if the result is ready.
    std::shared_ptr<const Result> wait();        // Waits for the calculation. For tests and export.
    int pickFace(int body, int triangle);
    std::vector<float> faceTriangles(int body, int face);   // x y z for each corner. Face 0 is the full body.
    std::vector<float> edgePoints(int body, int edge);   // x y z for each point
    int pickEdge(int body, Vec3 p, double radius);
    // Finds the edge that is nearest to a ray. "angle" is the largest distance, divided by the distance from the start of the ray.
    struct RayHit { int edge = 0; Vec3 p; double angle = 0; };
    RayHit pickEdgeRay(int body, Vec3 from, Vec3 dir, double angle);
    std::vector<float> fitTriangles(int pair) const { return fit_.triangles(pair); }   // For "fit.state": x y z for each corner
    std::vector<float> plateTriangles(int id) const;   // For "plate.objects": x y z for each corner. The object is on its print side, and its center is at X = Y = 0.
    std::vector<float> touchTriangles() const { return touch_.result(true).tri; }   // For "touch.state"
    std::vector<float> thinTriangles(int object) const { return thin_.triangles(object); }   // For "thin.state"
    MeshHit pickRay(int body, Vec3 from, Vec3 dir);   // The nearest triangle of the body on the ray. tri is -1 if there is none.
private:
    struct Undo { Document doc; int active; std::string liveKey; std::string name; };   // name: what the step changed
    std::pair<std::shared_ptr<const Sketch>, std::vector<Area>> areas_;   // The last sketch and its areas
    const std::vector<Area>& areasNow(const std::shared_ptr<const Sketch>& s);
    Document doc_;
    int active_ = 0;                       // The open sketch.
    int view_ = 0;                         // The result shows the solids before this feature. 0: the full model.
    std::vector<Undo> undo_, redo_;
    std::vector<int> against_;    // The constraints of the sketch that do not agree with the last command
    std::string liveKey_;
    // Results for one version of a sketch. A sketch does not change after it is made, so its pointer tells the version.
    struct Solved { std::shared_ptr<const Sketch> sketch; SolveResult r; };
    struct Shown { std::shared_ptr<const Sketch> tested; bool closed = false; };   // The sketch that had the test for a closed shape, and its result.
    std::map<int, Solved> solve_;
    std::deque<Solved> solvedBefore_;   // Results of earlier versions, for undo and redo.
    void keep(int id, std::shared_ptr<const Sketch> s, SolveResult r, bool old = true);
    std::map<int, Shown> shown_;
    std::string groupName_, nameFrom_;     // The name from group.begin, and the command that gave the name of the last undo step
    std::string stepName(const std::string& cmd, const json& c, const json& r, const Document& was) const;
    // The edges of the solids before the open sketch, on its plane. The snap uses them.
    struct SolidEdges { int sketch = 0; bool all = false; int version = 0; gp_Ax3 plane; std::map<int, TopoDS_Shape> bodies; std::vector<Geometry> geos; std::vector<std::pair<int, int>> source; std::vector<std::pair<int, Geometry>> built; };   // source: body and edge, or a construction object and 0. built: the construction objects
    SolidEdges solidEdges_;
    const SolidEdges& solidEdges(bool all = false);   // all: also the edges that are not on the plane
    std::optional<Geometry> guideOf(int id);           // Of a construction object, in the open sketch
    json modelLines(const json& c);                    // model_lines.cpp
    bool dragging_ = false;   // A live drag keeps the last value of "closed". The test for a closed shape is slow.
    const SolveResult& solved(const Feature& f, const std::map<std::string, double>& vars);
    bool group_ = false, groupUsed_ = false;
    std::vector<Undo> groupRedo_;          // For group.cancel: the Redo steps, the open sketch and the view at group.begin
    int groupActive_ = 0, groupView_ = 0;
    ThinCheck thin_;                       // "Find thin walls". It has its own thread.
    FitCheck fit_;                         // "Examine fit". It has its own thread.
    // Worker thread
    std::thread worker_;
    std::mutex m_;
    std::condition_variable cv_, done_;
    std::optional<std::pair<Document, int>> job_;
    std::atomic<uint64_t> newest_{0}; std::chrono::steady_clock::time_point changed_;
    bool stop_ = false;
    std::shared_ptr<const Result> result_ = std::make_shared<Result>();
    uint64_t absorbed_ = 0;
    // Writes the part for "save" with "background". It starts with the first such command.
    std::thread writer_;
    std::mutex writeLock_;
    std::condition_variable writeCv_;
    std::optional<std::pair<Document, std::string>> writeJob_;
    bool writing_ = false, writeStop_ = false;
    std::string writeError_;
    void writeLoop();
    void writeLater(const std::string& path);
    void writeEnd();                       // Waits until all files are complete.
    std::map<int, int> printFace_;         // The number of the print face on each solid in the newest result. 0: the face is gone.
    void absorb();                         // Puts the moved sketches of the result into the document.
    void loop();
    void submit();
    json dispatch(const json& c);
    json sketchCmd(const std::string& op, const json& c);
    json featureCmd(const std::string& op, const json& c);
    void resolveSketches();
    void checkFeature(const Feature& f);
    json inputs(int feature);
    json faceHandle(int body, int face);
    json pipeLine(const json& c);
    json fillPreview(const json& c);
    json sculptureCmd(const std::string& op, const json& c);
    // The print plate
    struct PlateObject { int id = 0; std::string name, color; bool gone = false; TriMesh mesh; Vec3 lo, hi; };   // gone: the print side is gone. lo, hi: the box
    std::vector<PlateObject> plate_;       // The result of the last "plate.objects"
    gp_Trsf printTurn(int id, const TopoDS_Shape& s) const;   // The turn that puts the print side of a solid down
    json plateCmd(const std::string& op, const json& c);
    // The joints
    TouchCheck touch_;                     // Its own thread
    std::map<int, gp_Ax1> jointAxis_;      // The axes in the newest result. An axis that is gone is not here.
    std::vector<Joint> joints(const json& all);
    json jointCmd(const std::string& op, const json& c);
    json measureCmd(const std::string& op, const json& c);   // measures.cpp
    json viewCmd(const std::string& op, const json& c);
    json printSides(int body);   // print_sides.cpp
    void datumFields(Feature& f, const json& c, bool edit);   // cmd_datum.cpp
    json datumPreview(const json& c);
    void setFrame(int body, bool on);
    json deleteSolid(const json& c); void dropFeatures(const std::set<int>& gone);   // solid_delete.cpp
    json pictureCmd(const std::string& op, const json& c);
    bool hidden(int feature) const { for (size_t i = doc_.visible(); i < doc_.features.size(); ++i) if (doc_.features[i].id == feature) return true; return false; }
    std::map<std::string, double> vars(int before = 0);   // Also the named sizes of the sketches before this feature.
    const Feature* sizeOwner(const std::string& name) const;   // The sketch that has a reference dimension with this name
    void namedSizes(const Feature& f, const Sketch& old);
    void renameAll(const std::string& from, const std::string& to);
    gp_Ax3 setPlane(Feature& f, const json& c, bool change, bool look = false);   // look: calculate the plane in each case, and return it
    void keepHome(Feature& f);
    void mayChange(const Feature& f) const;   // Gives an error for a copy that follows a different sketch.
    std::map<int, std::pair<std::shared_ptr<const Sketch>, std::shared_ptr<const Sketch>>> copies_;   // The versions that syncCopies() compared
    void syncCopies();
    void mustBeFree(const std::string& name) const;   // Gives an error if a variable, a sketch or a feature uses the name.
};
json documentToJson(const Document& d);
Document documentFromJson(const json& j, int level = 0);   // level: the number of parts around this part
}
