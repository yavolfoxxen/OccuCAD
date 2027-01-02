// SPDX-License-Identifier: LGPL-2.1-or-later
// Direct editing of a mesh: points, edges and faces. This library does not use Godot or OpenCASCADE. See docs/MESH_EDITING.md.
#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>
namespace occumesh {
struct Error : std::runtime_error { using std::runtime_error::runtime_error; };
struct V {
    double x = 0, y = 0, z = 0;
    V operator+(const V& b) const { return {x + b.x, y + b.y, z + b.z}; }
    V operator-(const V& b) const { return {x - b.x, y - b.y, z - b.z}; }
    V operator*(double k) const { return {x * k, y * k, z * k}; }
    V& operator+=(const V& b) { x += b.x; y += b.y; z += b.z; return *this; }
    double& operator[](int i) { return i == 0 ? x : i == 1 ? y : z; }
    double operator[](int i) const { return i == 0 ? x : i == 1 ? y : z; }
};
inline double dot(const V& a, const V& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V cross(const V& a, const V& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline double length(const V& a) { return std::sqrt(dot(a, a)); }
inline V unit(const V& a) { const double l = length(a); return l > 1e-300 ? a * (1 / l) : V{}; }

using Edge = std::pair<int, int>;                       // The smaller number is first.
inline Edge edgeOf(int a, int b) { return a < b ? Edge{a, b} : Edge{b, a}; }
using Face = std::vector<int>;                          // Counterclockwise when you look from the outside

// A movement: 3 rows for the turn and the size, and the distance.
struct Affine { V row[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}, t; V operator()(const V& p) const { return V{dot(row[0], p), dot(row[1], p), dot(row[2], p)} + t; } };

struct Mesh {
    std::vector<V> points;
    std::vector<Face> faces;
    std::set<Edge> sharp;                               // These edges stay sharp in the smooth surface.
    V normal(size_t f) const;                           // Unit normal
    V center(size_t f) const;
    double volume() const;
    size_t triangles() const;                           // Number of triangles without the smooth surface
};
enum class Kind { Point, Edge, Face };
struct Selection {
    Kind kind = Kind::Face;
    std::set<int> points, faces;
    std::set<Edge> edges;
    bool empty() const { return kind == Kind::Point ? points.empty() : kind == Kind::Edge ? edges.empty() : faces.empty(); }
    size_t size() const { return kind == Kind::Point ? points.size() : kind == Kind::Edge ? edges.size() : faces.size(); }
    void clear() { points.clear(); faces.clear(); edges.clear(); }
};
// The neighbours of each element. It is correct only for the mesh from which it was made.
struct Topology {
    explicit Topology(const Mesh& m);
    std::map<Edge, std::vector<int>> edges;             // The faces of each edge
    std::vector<std::vector<int>> pointFaces;
    std::vector<std::vector<int>> pointPoints;          // The points at the other ends of the edges
};
struct Check {
    int open = 0;                                       // Edges with one face
    int crowded = 0;                                    // Edges with more than two faces
    int turned = 0;                                     // Edges with two faces that have opposite sides
    int loose = 0;                                      // Points without a face
    bool closed() const { return !open && !crowded && !turned; }
};
Check check(const Mesh& m);
// True if faces go through each other. It examines the triangles. limit: do not examine a mesh with more triangles.
bool crossing(const Mesh& m, size_t limit = 20000);

// --- Shapes and other sources ---
Mesh box(V size, int parts);                            // The center is at 0.
Mesh cylinder(double radius, double height, int sides);
Mesh cone(double radius, double height, int sides);
Mesh ball(double radius, int parts);                    // Six sides of a box on a ball. All faces have four corners.
Mesh torus(double radius, double tube, int sides, int around);
Mesh sheet(double x, double y, int parts);
Mesh fromTriangles(const std::vector<V>& corners, double weld);   // Three corners for each triangle. Joins equal corners.
void joinFlat(Mesh& m, double degrees);                 // Joins faces on one plane to larger faces
void joinQuads(Mesh& m, double degrees);                // Joins pairs of triangles to faces with four corners
void reduce(Mesh& m, size_t faces);                     // Makes a mesh of triangles with fewer faces. A closed mesh stays closed.

// --- Results ---
std::vector<std::array<int, 3>> triangulate(const Mesh& m, std::vector<int>* face = nullptr);
Mesh smoothed(const Mesh& m, int levels);               // Catmull-Clark surface
constexpr int kMostLevels = 3;

// --- Selection. A tool uses the selection, and then selects the result. ---
Selection converted(const Mesh& m, const Selection& s, Kind kind);
std::set<int> pointsOf(const Mesh& m, const Selection& s);
void selectAll(const Mesh& m, Selection& s);
void selectInvert(const Mesh& m, Selection& s);
void selectGrow(const Mesh& m, Selection& s);
void selectShrink(const Mesh& m, Selection& s);
void selectLinked(const Mesh& m, Selection& s);
void selectOpen(const Mesh& m, Selection& s);           // The open edges. The selection becomes edges.
void selectLoop(const Mesh& m, Selection& s);           // Edges: the line of edges through each one. Points: the line through two adjacent points. Faces: the strip through two adjacent faces.
void selectFlat(const Mesh& m, Selection& s, double degrees);      // The connected faces with almost the same direction
void selectCorners(const Mesh& m, Selection& s, double degrees);   // The edges where the surface has a corner. The selection becomes edges.
struct Element { int item = -1; Edge edge{-1, -1}; };   // A point or a face, or an edge
void selectSimilar(const Mesh& m, Selection& s, double part);   // Points with the same number of edges, edges with the same length, faces with the same area and corners
void selectSecond(const Mesh& m, Selection& s, Element from);   // Keeps every second element of the selection, counted from "from"
void selectBorder(const Mesh& m, Selection& s);         // The edges around the selected faces
void selectPath(const Mesh& m, Selection& s, Element from, Element to);   // Adds the shortest path
Selection loopAt(const Mesh& m, Kind kind, Element at, V from, V dir);    // The loop through this element. The ray selects one of its edges.
void selectRing(const Mesh& m, Selection& s);           // The edges that a loop cut would divide
void selectMirror(const Mesh& m, Selection& s, int axis);
void selectSphere(const Mesh& m, Selection& s, V center, double radius, bool add);

// --- Movement ---
struct Mover {                                          // Keeps the start, so that each movement begins from there.
    std::vector<std::pair<int, double>> points;         // Number and weight
    std::vector<V> from;
    std::vector<char> mirrored;                         // This point does the mirrored movement.
    std::vector<char> middle;                           // This point stays on the mirror plane.
    int axis = -1;
    // radius: points near the selection also move, but less. axis: the mirror plane, or -1. grab: a point on the side that the user holds.
    Mover(const Mesh& m, const Selection& s, double radius, int axis, V grab);
    void apply(Mesh& m, const Affine& a) const;
    void slide(Mesh& m, const std::vector<V>& directions, double d) const;
};
std::vector<V> pointNormals(const Mesh& m, const Selection& s);   // For each point: the direction that moves all its selected faces by the same distance

// --- Tools. Each tool gives an Error and changes nothing if it is not possible. ---
void extrude(Mesh& m, Selection& s, double distance, bool each);
void inset(Mesh& m, Selection& s, double distance, bool each);
void bevel(Mesh& m, Selection& s, double width, int steps = 1);   // steps: with 2 or more, the result is round.
double largestBevel(const Mesh& m, const Selection& s);
void loopCut(Mesh& m, Selection& s, Edge at, int cuts, double position);     // position: 0 to 1 from the first point of "at", only for one cut
std::vector<std::vector<V>> loopCutLines(const Mesh& m, Edge at, int cuts, double position);
// Moves points along their edges, and a line of edges between its two sides. hand: the movement from "grab". part: 0 to 1, or -1 to use the length of "hand". Gives the part; it is negative on the second side.
double slide(Mesh& m, const Selection& s, V grab, V hand, double part, int axis);
int knife(Mesh& m, Selection& s, int from, int item, Edge e, double t, int axis);   // A cut from a point to a point or an edge of the same face. Gives the number of the new point.
double circleRadius(const Mesh& m, const Selection& s);
void circle(Mesh& m, const Selection& s, double radius);   // Puts the points of each closed line on a circle
void poke(Mesh& m, Selection& s);                       // A point in the middle of each face, with triangles around it
void splitTriangles(Mesh& m, Selection& s);             // The selected faces, or all
// Turns the selected faces or edges about an axis and makes faces on their way. rise: the movement along the axis.
void spin(Mesh& m, Selection& s, V point, V axis, double degrees, int steps, double rise);
void thicken(Mesh& m, Selection& s, double d);          // The selected faces, or all, become a plate. d is less than 0: to the outside
void wireFrame(Mesh& m, Selection& s, double width);    // Bars at the edges. Only the selected faces, or all, get an opening.
void gridFill(Mesh& m, Selection& s);                   // Faces with four corners in a hole or in place of one face
void rip(Mesh& m, Selection& s);                        // Opens the mesh along the selected edges, or around the selected faces
Mesh separate(Mesh& m, Selection& s);                   // Takes the selected faces out of the mesh and gives them back.
enum class Form { Bend, Twist, Taper, Lean, Ball };
// Changes the form along an axis. value: degrees, or for Taper and Ball a part. other: to the other side direction
void deform(Mesh& m, const Selection& s, Form form, int axis, bool other, double value);
void connect(Mesh& m, Selection& s);                    // Divides faces between two selected points
void divide(Mesh& m, Selection& s);                     // Four faces from one, or a point in the middle of each edge
void planeCut(Mesh& m, Selection& s, V point, V normal);   // New edges where a plane cuts the faces
void remove(Mesh& m, Selection& s);                     // Deletes the elements and the faces that use them
void dissolve(Mesh& m, Selection& s);                   // Deletes the elements and joins the faces around them
void merge(Mesh& m, Selection& s);                      // Points: one point in the middle. Edges and faces: one point for each connected group
int weld(Mesh& m, Selection& s, double distance);       // Joins near points. Gives the number of points that are gone.
void fill(Mesh& m, Selection& s, V view);               // A new face between the selected elements. view: the direction to the user
int closeHoles(Mesh& m, Selection& s);
void bridge(Mesh& m, Selection& s);
void flip(Mesh& m, Selection& s);
void outward(Mesh& m);                                  // All faces point to the outside.
void flatten(Mesh& m, const Selection& s);
void relax(Mesh& m, const Selection& s, double strength);
void duplicate(Mesh& m, Selection& s);
void symmetrize(Mesh& m, Selection& s, int axis, bool positive);   // Keeps one side and makes the other side from it
void setSharp(Mesh& m, const Selection& s, bool on);
int addPoint(Mesh& m, Selection& s, V p);
int cutEdge(Mesh& m, Selection& s, Edge e, double t);   // A new point on an edge
void joinMesh(Mesh& m, Selection& s, Mesh other);     // "other" can be the same mesh.

// --- Pointer ---
struct Hit { Kind kind = Kind::Face; int item = -1; Edge edge{-1, -1}; V at; double distance = 0; explicit operator bool() const { return item >= 0 || edge.first >= 0; } };
// The element that is nearest to the ray. angle: the largest distance from the ray, divided by the distance from "from". A face in front hides points and edges.
Hit pick(const Mesh& m, Kind kind, V from, V dir, double angle);
void clean(Mesh& m, Selection* s = nullptr, const std::vector<char>* loose = nullptr);   // Removes faces without an area in the sense of the numbers, and points that lost their faces
}
