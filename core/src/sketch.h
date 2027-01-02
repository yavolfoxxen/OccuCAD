// SPDX-License-Identifier: LGPL-2.1-or-later
// A 2D sketch: geometry, constraints, the solver call and the snap search.
#pragma once
#include <map>
#include <set>
#include <string>
#include <vector>
namespace vrcad {
struct Vec3 { double x = 0, y = 0, z = 0; };
// Finds an edge or a face again after a change. For a face, "length" is the area.
struct EdgeSig {
    int index = 0, count = 0; Vec3 mid; double length = 0;
    int kind = 0, other = 0;              // Type of the geometry. "other" is the number of faces for an edge, or of edges for a face.
    Vec3 dir, at, rel; double radius = 0; // Direction or normal, center, and position in the box of the body (0 to 1)
};
// A corner of a solid: the common end of two edges. p is its last position.
struct Corner { EdgeSig a, b; Vec3 p; };
struct V2 { double x = 0, y = 0; };
enum class Geo : int { Point, Line, Circle, Arc, Spline, Ellipse };
// Position on a geometry. The numbers are the same as in FreeCAD.
// Knot + i is point number i of a spline.
enum Pos : int { Edge = 0, Start = 1, End = 2, Center = 3, Knot = 10 };
constexpr int kAxisX = -1, kAxisY = -2;  // The start of kAxisX is the origin.

struct Geometry {
    // If you add a field that changes the curve, also add it to sameGeo() in state.cpp. The display keeps the data of curves that are the same.
    int id = 0;
    Geo type = Geo::Point;
    // Point: x y | Line: x1 y1 x2 y2 | Circle: cx cy r | Arc: cx cy r a0 a1 (radians, counterclockwise)
    // Ellipse: cx cy ax ay b. a is the end of the first axis (Start). b is half of the second axis.
    // The end of the second axis (End) is to the left of the first axis, or to the right if b is negative.
    double v[5] = {0, 0, 0, 0, 0};
    // A part of an ellipse has two points in pts: its start and its end. Their positions are Knot and Knot + 1. The angle increases from the start
    // to the end: it goes from a to the end of the second axis.
    // Spline only. The curve goes through pts. tan is the derivative at the start and at the end.
    // Zero: the points give the direction. pace is the parameter length of each part divided by its chord. Empty: all 1.
    std::vector<V2> pts;
    V2 tan[2];
    std::vector<double> pace;
    bool ring = false;    // Spline only: the last point is the first point, and the curve is smooth there.
    bool construction = false;
    // Text only. A text is a guide line (the base line) with an outline. The outline uses the base line as its unit:
    // (0, 0) is the start, (1, 0) is the end, and +y is to the left. Each contour is closed. Its first piece is only a point.
    // Each other piece is a line to p, or a curve to p with the control point c.
    struct Piece { V2 p, c; bool curve = false; };
    std::string text;
    std::vector<std::vector<Piece>> outline;
    V2 onText(V2 q) const { double x = v[2] - v[0], y = v[3] - v[1]; return {v[0] + x * q.x - y * q.y, v[1] + y * q.x + x * q.y}; }
    int extBody = 0;      // Not 0: this geometry is a projected edge of a body and follows it.
    EdgeSig ext;          // The edge. If it is a face, this geometry is a line where the sketch plane cuts the face.
    bool isSection() const { return extBody && ext.kind >= 10; }
    int cut = 0;          // A projected edge after a trim: 1 the start is free, 2 the end is free. A free end stays on the line of the edge.
                          // Then pts has the two ends of the full edge.
    Corner corner;        // Only for a copied corner (corner.a.kind is not 0). Then ext is not used.
    bool isCorner() const { return corner.a.kind != 0; }
    V2 at(int pos) const;
    bool part() const { return type == Geo::Ellipse && pts.size() == 2; }
    bool hasEnds() const { return type == Geo::Line || type == Geo::Arc || type == Geo::Spline || part(); }
    int first() const { return part() ? Knot : Start; }   // The positions of the two ends of the curve
    int last() const { return part() ? Knot + 1 : End; }
    std::vector<V2> polyline(int arcSegments = 64) const;
};
struct Ref { int geo = 0; int pos = Edge; };
enum class Con : int {
    Coincident, PointOnObject, Horizontal, Vertical, Parallel,
    Perpendicular,        // Two lines. File version 20: or a is the end of a line on an ellipse or a spline b, and the line is perpendicular there.
    Tangent, Equal,
    Symmetric, Distance, DistanceX, DistanceY, Radius, Diameter, Angle, Lock,
    Rotated,              // b is a turned copy of curve a around point c. "value" is the angle in degrees. Only polar() makes it.
    Shifted,              // b is a moved copy of curve a. The distance is "value" times the guide line c, from its start to its end. Only linear() makes it.
    // File version 18. Refer to edge_dims.h.
    Gap, Far,             // a is a point, a circle or an arc, b is a line, a circle or an arc: the distance of the nearest or the farthest edges
    Across,               // a is a point, b is an axis: two times the distance
    ArcLength, ArcAngle,
    Even,                 // File version 20. Three points: the distances from a to b and from b to c are equal. Or b is a line, and a and c are at equal distances on its two sides.
    Middle,               // b is the middle line of the lines a and c.
    Along                 // The point a is at a part of the length of curve b. "value": 0 is the start, 1 is the end.
};
struct Constraint {
    int id = 0;
    Con type = Con::Coincident;
    Ref a, b, c;          // c is the mirror line or the center point of Symmetric.
    std::string expr;     // Value of a dimension. It can use variables.
    double value = 0;     // Last result of expr.
    bool reference = false;  // The dimension only shows its value. "expr" is empty, and the solver ignores it.
    bool weak = false;    // Only for a size that complete() made. The app removes it if it does not agree with a new constraint.
    std::string name;     // Only for a reference: later sketches and features can use its value with this name.
    int side = 0;         // Only during solve(): the side of the line for a point or a circle. 1 left, -1 right, 0 the side in the geometry now.
};
struct SolveResult { bool ok = false; int dof = -1; std::vector<int> freeGeos; std::vector<int> conflicting, redundant; std::string error; };

enum SnapKind : int { SnapNone = 0, SnapPoint = 1, SnapMid = 2, SnapCenter = 4, SnapQuadrant = 8,
    SnapIntersection = 16, SnapTangent = 32, SnapPerpendicular = 64, SnapOnCurve = 128, SnapGrid = 256 };
struct SnapHit { int kind = SnapNone; V2 p; Ref ref; double dist = 0; int geo2 = 0; };  // geo2: second curve of an intersection

struct EdgeMove { int id; Geometry now; EdgeSig sig; };   // The new position of a projected edge

struct FaceCopy { int body = 0; EdgeSig face; std::vector<int> ids; };   // The copies of all edges of a face
struct Sketch {
    std::vector<Geometry> geos;
    std::vector<FaceCopy> faces;          // See face_copy.cpp. Ignore an item if faceCopyOk() is false.
    std::vector<Constraint> cons;
    int nextId = 1;

    std::string control(Constraint& k) const;   // The expression that makes a reference control its size of now. Can exchange a and b.
    void measureReferences();             // Calculates the value of each reference dimension from the geometry.
    int addPoint(V2 p);
    int addLine(V2 a, V2 b);
    int addCircle(V2 c, double r);
    int addArc(V2 c, double r, double a0, double a1);
    int addArc3(V2 a, V2 mid, V2 b);      // Returns 0 if the points are on one line.
    int addTangentArc(Ref from, V2 end);  // Arc from the end point "from" of a line or an arc to "end", tangent there. Adds the tangent constraint. Returns 0 if not possible.
    int addCircle3(V2 a, V2 b, V2 c);     // Returns 0 if the points are on one line.
    std::vector<int> addRect(V2 a, V2 b); // Four lines with coincident, horizontal and vertical constraints.
    int addEllipse(V2 center, V2 axisEnd, double b);
    int addSpline(const std::vector<V2>& pts);
    std::vector<int> addPolygon(V2 center, V2 corner, int sides);  // The last id is the construction circle.
    std::vector<int> addSlot(V2 a, V2 b, double r);
    std::vector<int> addArcSlot(V2 center, V2 from, V2 to, double r);   // Counterclockwise. Gives the outer arc, the end cap, the inner arc and the start cap. Returns {} if the size is not possible.
    std::vector<int> addRect3(V2 a, V2 b, V2 side);   // The first side is from a to b. "side" gives the width.
    // Adds or removes one point of a spline. The other points and their constraints stay. The copies change too. The text is the error, or empty.
    std::string addKnot(int id, V2 p);
    std::string removeKnot(int id, int pos);
    bool turnRing(int id, int first);     // Point number "first" becomes the start of a closed spline. The curve does not change.
    // "wish" gets constraints that are good, but that can be redundant. The caller examines each one with addWishes().
    using Wish = std::vector<Constraint>;
    // Rounds the corner of two lines or arcs. If they have two common ends, "place" selects one. Returns the new arc. A point at the old corner keeps the constraints of the corner.
    // With "guide", the corner becomes a straight line with the distance r from the corner. "guide" gets the line that has the dimension.
    int addFillet(int lineA, int lineB, double r, const std::string& text = "", int* guide = nullptr, const V2* place = nullptr);
    // Rounds or cuts each corner between two of the lines, and the corners at the points. One dimension sets all of them. Returns {} if one corner is not possible.
    std::vector<int> addCorners(const std::vector<int>& lines, const std::vector<Ref>& points, double r, const std::string& text, bool cut);
    bool trim(int id, V2 p, Wish* wish = nullptr);                 // Removes the part of the curve that is near p.
    bool trimOnGuide(int id, V2 p, Wish* wish);
    std::vector<int> copiesOf(int id) const;                       // The curves that mirror() or polar() connected to this curve
    void reconnect(const std::vector<int>& ids, Wish& wish) const; // After the initial curve is gone, connects the ends of its copies.
    std::vector<int> mirror(const std::vector<int>& ids, Ref axis, Wish* wish = nullptr); // Adds copies with symmetric constraints.
    std::vector<int> polar(const std::vector<int>& ids, V2 center, int count, double totalDeg, Wish* wish = nullptr);
    // Copies in one direction. A guide line gives the distance between them. Its length gets the dimension "text".
    std::vector<int> linear(const std::vector<int>& ids, V2 step, int count, const std::string& text = "", Wish* wish = nullptr);
    // Copies the curves and the constraints between them. "made" gives the copy of each curve.
    std::vector<int> copy(const std::vector<int>& ids, V2 delta, std::map<int, int>* made = nullptr);
    // Turns the curves around a point. The constraints between them stay correct. A constraint to a different curve goes away if it is not correct now.
    bool turn(const std::vector<int>& ids, V2 center, double degrees);
    // Divides a curve at the nearest point to p. The two parts stay connected. Gives an error text, or "" and the id of the new part.
    std::string split(int id, V2 p, int& made);
    // Makes the curves larger or smaller, from a center. The dimensions between them get new values. Without ids: all curves.
    bool scale(const std::vector<int>& ids, V2 center, double factor);
    // Finds the part that extend() adds: from the end of the curve that is near p to the next curve.
    struct Extension { bool found = false; int pos = 0, other = 0; V2 to; Geometry part; };
    Extension extension(int id, V2 p) const;
    bool extend(int id, V2 p);
    void connectEnd(int id, int pos, int other);   // The end is on the curve "other" now. Adds the constraint.
    void freeEnd(int id, int pos, bool copies);    // Removes the constraints that hold this end. copies: keep the constraints of its copies.
    std::vector<int> offset(const std::vector<int>& ids, double d, const std::string& text = "", Wish* wish = nullptr); // Copies closed or open chains at a distance. + is out.
    // Those that are not redundant, in the sequence of the list. least: a larger value also refuses those that are almost redundant.
    Wish independentOf(const Wish& wish, const std::map<std::string, double>& vars, double least = 1e-7) const;
    struct Completed { SolveResult result; std::vector<int> constraints, sizes; };
    // Adds the missing constraints, then the missing sizes. It uses only these curves. Empty: all. The sketch does not move.
    Completed complete(const std::map<std::string, double>& vars, const std::set<int>& ids, bool constraints, bool sizes);
    std::vector<int> holds(const std::vector<Ref>& refs, const std::map<std::string, double>& vars, bool formulas, bool onlyWeak) const;
    SolveResult holdAgain(const std::set<int>& ids, const std::map<std::string, double>& vars, double step);
    Wish forAll(const std::string& type, std::vector<Ref> refs) const;   // See constrain_all.cpp.
    std::vector<int> dropWeak(const Wish& add, const std::map<std::string, double>& vars);
    SolveResult addWishes(const Wish& wish, const std::map<std::string, double>& vars); // Solves, then adds each constraint that removes a free movement.
    bool trimSpline(const Geometry& o, V2 p);
    bool trimEllipse(const Geometry& o, V2 p);
    void sameEllipse(int id, int other);   // Constraints: the two parts have the same center and axes.
    void lockEdge(int id);        // Locks a projected edge again after a change of "cut".
    int addConstraint(Con t, Ref a, Ref b = {}, Ref c = {}, const std::string& expr = "");
    bool removeGeo(int id);
    bool removeConstraint(int id);
    void releaseAlong(int curve);   // Before a trim: the points at equal lengths stay where they are on the curve.
    bool commonEnd(int a, int b, Ref& ra, Ref& rb) const;   // The ends of two curves that constraints connect
    // Puts new values in a projected edge. Gives true if something changed.
    bool updateExternal(int id, const Geometry& now, const EdgeSig& sig);
    const Geometry* geo(int id) const;
    Geometry* geo(int id);
    // Calculates the constraint values, then moves the geometry. It changes nothing if the solver fails.
    // A dimension has no side. Thus, if a large change of a dimension turns a line over, solve() changes the dimensions in small steps.
    // last: the result for this sketch before the drag. With it, a drag in a large sketch is quicker.
    // "moves" gives new positions of projected edges. The geometry follows them, and each part keeps its side of the edges.
    SolveResult solve(const std::map<std::string, double>& vars, const Ref* drag = nullptr, V2 target = {}, const SolveResult* last = nullptr, const std::vector<EdgeMove>* moves = nullptr);
    struct Pull { Ref r; V2 to; bool hold = false; };   // A point that the hand moves, or the edge of a circle or an arc, and its target
    using Pulls = std::vector<Pull>;
    // Moves points and complete curves (position Edge) by the same distance. The constraints stay correct.
    SolveResult move(const std::map<std::string, double>& vars, const std::vector<Ref>& refs, V2 delta, const SolveResult* last = nullptr);
    // The solver without the small steps. "fixed" replaces the results of the expressions (constraint id to value). Use solve().
    SolveResult solveOnce(const std::map<std::string, double>& vars, const Pulls& pulls, const std::map<int, double>* fixed = nullptr);
    SolveResult dragOnce(const std::map<std::string, double>& vars, const Pulls& pulls, const SolveResult* last);
    SolveResult dragTo(const std::map<std::string, double>& vars, const Pulls& pulls, const SolveResult* last);
    static inline double liveSeconds = 0.25;   // The longest time of one live pull. Only a very dense sketch needs more.
    static inline thread_local size_t mostEquations = 0;   // Not 0: solve() refuses a group of connected curves with more equations.
    static inline thread_local bool shareValues = true;   // Only a test sets this to false.
    SolveResult solveGroup(const std::map<std::string, double>& vars, const Pulls& pulls, const std::map<int, double>* fixed = nullptr);   // The solver for one group. Use solve().
    SolveResult examineGroup(const std::map<std::string, double>& vars, const Pulls& pulls, const std::map<int, double>* fixed = nullptr);
    struct Shared;
    SolveResult solveValues(const std::map<std::string, double>& vars, const Pulls& pulls, const std::map<int, double>* fixed, Shared* shared);
    // Gives all snap points near p. The nearest strong snap is first. anchor is the start point of the current line.
    // Finds a direction that the user possibly wants: horizontal, vertical, parallel or perpendicular.
    struct Guide { Con type = Con::Horizontal; int geo = 0; V2 p; bool found = false; };
    Guide guide(V2 from, V2 to, double toleranceDeg, const std::vector<int>& near) const;
    std::vector<SnapHit> snap(V2 p, double radius, int mask, double grid, const V2* anchor = nullptr, const std::vector<const Geometry*>* only = nullptr) const;   // only: use this list and not geos
};
bool shapesMiddle(const Sketch& s, const std::vector<int>& ids, V2& at);   // The middle of the box around these curves (middle.cpp). Gives false if there is none.
}
