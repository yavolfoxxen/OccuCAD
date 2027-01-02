// SPDX-License-Identifier: LGPL-2.1-or-later
// Solid modeling functions. This file hides OpenCASCADE from the document code.
#pragma once
#include "sketch.h"
#include <Bnd_Box.hxx>
#include <gp_Pnt.hxx>
#include <gp_Vec.hxx>
#include <gp_Trsf.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shape.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Ax3.hxx>
#include <array>
#include <cstdint>
#include <set>
#include <functional>
#include <string>
#include <vector>
class BRepFilletAPI_MakeFillet;
namespace vrcad {
// A tree of boxes around the triangles of a mesh. A node with count 0 has two children: the next node and the node "right".
struct Bvh { struct Node { float lo[3], hi[3]; int first = 0, count = 0, right = 0; }; std::vector<Node> nodes; std::vector<int> order; };
struct Mesh {
    std::vector<float> pos, nrm;                 // x y z for each vertex, in millimetres
    std::vector<int> tri;                        // three vertex numbers for each triangle
    std::vector<int> triFace;                    // face number for each triangle
    std::vector<std::vector<float>> edges;       // one polyline for each edge
    std::vector<int> edgeIds;                    // edge number for each polyline
    Bvh bvh;                                     // for rayMesh
};
struct MeshHit { int tri = -1; double t = 0; Vec3 p, n; };   // n points out of the solid. p = from + dir * t.
void buildBvh(Mesh& m);
int slowMeshCount();                                       // For tests: how many times tessellate could not use the quick method for flat faces.
MeshHit rayMesh(const Mesh& m, Vec3 from, Vec3 dir);         // Finds the nearest triangle on the ray. It hits the two sides of a triangle.
struct FaceInfo { bool planar = false; Vec3 origin, normal, xdir; double area = 0; std::string kind; };


struct Item { int face = 0, edge = 0; };                   // One face or one edge of a body
struct KernelError { std::string text; };        // All functions below throw this error.

gp_Ax3 basePlane(const std::string& name);       // "XY", "XZ" or "YZ"
TopoDS_Shape sketchFace(const Sketch& s, const gp_Ax3& plane);   // Closed regions. Inner loops become holes.
// One area of a sketch. The curves divide the plane into areas. "edges" has the ids of the curves around the area: + if the area
// is to the left of the curve, - if it is to the right. "at" is a point in the area. It selects between areas with the same curves.
struct AreaRef { std::set<int> edges; V2 at; };
struct Area { AreaRef ref; TopoDS_Shape face; double size = 0; Bnd_Box box; };
std::vector<Area> sketchAreas(const Sketch& s, const gp_Ax3& plane);
int areaAt(const std::vector<Area>& all, const gp_Ax3& plane, V2 p);   // Gives -1 if no area contains the point.
// Finds the areas again after a change of the sketch, and replaces their data. It gives false if one is gone.
bool findAreas(const std::vector<Area>& all, const Sketch& s, const gp_Ax3& plane, std::vector<AreaRef>& refs, std::vector<int>& found);
TopoDS_Shape sketchFace(const Sketch& s, const gp_Ax3& plane, std::vector<AreaRef>& areas);   // Only these areas
TopoDS_Shape sketchWire(const Sketch& s, const gp_Ax3& plane);   // One connected path.
// The movements for the copies 2 to n along a flat path. The path starts at the end (or, if it is closed, at the point) that is nearest to "from".
// step 0 divides the full path. turn: the copies turn with the path. reversed: use the other end or the other direction.
// normal: the normal of a flat path, or nullptr for each other path. Then the copies turn only as much as the path does.
std::vector<gp_Trsf> alongPath(const TopoDS_Shape& path, const gp_Dir* normal, const TopoDS_Shape& from, int n, double step, bool turn, bool reversed);
// Walls along the lines of a sketch. side: 1 left of the line, -1 right, 0 the two sides.
TopoDS_Shape thinFace(const Sketch& s, const gp_Ax3& plane, double thickness, int side);
std::vector<std::vector<V2>> outlines(const TopoDS_Shape& face);   // Points on the edges of a shape on the XY plane
// A rib: it goes from the line, along the sketch plane, to the nearest faces of the body. The thickness is normal to the plane. other: the opposite direction.
TopoDS_Shape rib(const TopoDS_Shape& body, const Sketch& s, const gp_Ax3& plane, double thickness, int side, bool other);
TopoDS_Shape extrude(const TopoDS_Shape& face, const gp_Dir& d, double from, double to);
// As extrude() along the normal of the plane, but with inclined sides. With a positive angle, the shape becomes smaller away from the plane, in the two directions.
TopoDS_Shape taper(const TopoDS_Shape& face, const gp_Ax3& plane, double from, double to, double degrees);
// Extrudes along +d or -d until the flat face "target" stops it. The plane of the face can be inclined.
// The solid between the sketch and a flat face. "gap" is the distance that stays before the face. "end" gets the signed distance along d.
TopoDS_Shape extrudeTo(const TopoDS_Shape& f, const gp_Dir& d, const FaceInfo& t, double gap = 0, double* end = nullptr, double lean = 0);   // lean: the angle of the sides
double reachOf(const TopoDS_Shape& s, const gp_Ax3& plane, double side);   // The distance from the plane to the end of the solid on one side (1 or -1), and 0.01 mm more. 0 = the solid is not there.
TopoDS_Shape revolve(const TopoDS_Shape& f, const gp_Ax1& ax, double degrees, double back = 0);   // "back" is a second angle in the opposite direction.
TopoDS_Shape edgePath(const TopoDS_Shape& solid, const std::vector<int>& edges);   // One connected path from edges of a solid, in each order
// twist: degrees along the full path. scale: the size at the end, if the size at the start is 1. The start is the end of the path that is nearest to the shape.
// The shape turns with the path, or keeps its direction ("fixed"), or turns only around the Z axis ("upright").
struct SweepStyle { double twist = 0, scale = 1; enum { Path, Fixed, Upright } turn = Path; bool plain() const { return twist == 0 && scale == 1 && turn == Path; } };
TopoDS_Shape sweep(const TopoDS_Shape& face, const TopoDS_Shape& path, const SweepStyle& style = {});
// Pipes (pipe.cpp)
constexpr size_t kMostPipePoints = 200;
TopoDS_Shape pipePath(const std::vector<Vec3>& points, double bend, bool smooth);   // A path through points. bend: the radius of the corners, 0 = sharp. smooth: one curve, without corners
TopoDS_Shape pipe(const TopoDS_Shape& path, double diameter, double wall);           // wall 0: a solid pipe
TopoDS_Shape pipeShape(const TopoDS_Shape& path, const TopoDS_Shape& face, const gp_Ax3& plane);   // A different section. The origin of its plane goes to the start of the path.
gp_Ax3 pipeStart(const TopoDS_Shape& path);                                          // The start. The normal goes along the path, and Y goes up.
std::vector<Vec3> pathLine(const TopoDS_Shape& path);                                // For the display
// A pattern that fills a flat area (fill.cpp)
constexpr size_t kMostFill = 3000;
// size: the width of a honeycomb cell or a diamond between two parallel sides, the diameter of a hole, or the width of a slot. cut: also the shapes that the border cuts
struct FillShape { enum { Honeycomb, Round, Slot, Diamond, Grip } kind = Honeycomb; double size = 0, wall = 0, border = 0, length = 0, angle = 0; bool cut = false; double spread = 1; };   // spread: a factor for the distance between the shapes
TopoDS_Shape fillFace(const TopoDS_Shape& area, const gp_Ax3& plane, const FillShape& f, int* count = nullptr, std::vector<std::vector<Vec3>>* lines = nullptr);   // One face for each shape
V2 fillStep(const FillShape& f);   // The distance between two shapes in a row, and between two rows. Each second row moves by half of the first distance.
double gripEnd(const FillShape& f, double height);   // The size of the narrow end of a shape of "Grip", divided by its size
TopoDS_Shape narrow(const TopoDS_Shape& area, const gp_Ax3& plane, double height, double end);   // As an extrusion, but the size of each shape changes to "end" times its size
// A pattern on a cylinder, a round hole or a cone: one solid for each shape. With height = 0, a cut goes through the wall. "solids" = false: only the count and the lines
TopoDS_Shape fillRound(const TopoDS_Shape& body, int face, const FillShape& f, double height, bool cut, int* count = nullptr, std::vector<std::vector<Vec3>>* lines = nullptr, bool solids = true);
TopoDS_Shape wrap(const TopoDS_Shape& area, const gp_Ax3& plane, const TopoDS_Shape& body, int face, double height, bool cut);   // The flat shape on a round face: one solid for each area
// The closed shapes of one sketch of a loft. Without a face, the section is the point "at".
struct Section { TopoDS_Shape face; gp_Pnt at; std::string name; };
TopoDS_Shape throughWires(const std::vector<TopoDS_Wire>& w, const std::vector<gp_Pnt>& at, bool smooth, bool closed);   // One solid of a loft. An empty wire is the point "at".
bool crossesItself(const TopoDS_Shape& s);   // Examines the triangles. Quick, but not exact.
TopoDS_Shape loft(const std::vector<Section>& all, bool smooth, bool closed);   // closed: the last section continues to the first one.
TopoDS_Shape boolean(const TopoDS_Shape& a, const TopoDS_Shape& b, char op, bool apart = false);  // '+' '-' '&'. apart: the solids of b do not touch each other. Not for '+', because OpenCASCADE then gives an incorrect result.
bool overlaps(const TopoDS_Shape& a, const TopoDS_Shape& b);   // True if the two solids have a common volume.
bool boxesMeet(const TopoDS_Shape& a, const TopoDS_Shape& b);
bool touches(const TopoDS_Shape& a, const TopoDS_Shape& b);    // True also if they only have a common face, edge or point.
double largestSize(double size, double seconds, const std::function<void(double)>& make);   // The largest size that works, or 0 (largest.cpp)
TopoDS_Shape fillet(const TopoDS_Shape& s, const std::vector<EdgeSig>& e, double r);
// A fillet with a radius for each end of a chain of smooth edges. "along[i]" is the direction at the middle of the edge i, from the first radius to the second one. "flip" exchanges the radii.
// "e" must have the numbers of the edges (findItems). An empty "along" gets the directions that the core selects.
TopoDS_Shape fillet(const TopoDS_Shape& s, const std::vector<EdgeSig>& e, double first, double last, bool flip, std::vector<Vec3>& along);
void addTwoRadii(BRepFilletAPI_MakeFillet& f, const TopoDS_Shape& s, const std::vector<EdgeSig>& e, double first, double last, bool flip, std::vector<Vec3>& along);   // two_radii.cpp
Vec3 filletEnd(const TopoDS_Shape& s, int edge, const Vec3& along, bool end);   // The start or the end of the chain of this edge
TopoDS_Shape chamfer(const TopoDS_Shape& s, const std::vector<EdgeSig>& e, double d);
TopoDS_Shape turnedRims(const TopoDS_Shape& s);   // The same solid, but no circle goes against its cone. A null shape if there is no such circle (rims.cpp)
// A chamfer with two sizes, or with a size and an angle in degrees (angle > 0). The first size is on the face that has the normal "sides[i]" at the edge i. "flip" uses the other face.
// "e" must have the numbers of the edges (findItems). An empty "sides" gets the normals that the core selects.
struct ChamferSize { double first = 0, second = 0, angle = 0; bool flip = false; };
TopoDS_Shape chamfer(const TopoDS_Shape& s, const std::vector<EdgeSig>& e, const ChamferSize& z, std::vector<Vec3>& sides);
// Moves a profile along a helix around an axis. The profile and the axis are on one plane.
TopoDS_Shape helixSweep(const TopoDS_Shape& face, const gp_Ax1& axis, double pitch, double turns, bool left);
// Cuts a thread into a cylinder (an outer thread) or from the wall of a hole (an inner thread). It has the ISO shape with 60 degrees.
// length 0: the full face. The thread starts at an open end. "other" starts at the other end.
// gap: each surface of the thread moves into the material by this distance. tool: gets the removed material, for a pattern.
TopoDS_Shape cutThread(const TopoDS_Shape& s, int face, double pitch, double length, bool left, bool other, double gap = 0, TopoDS_Shape* tool = nullptr);
// Tilts faces. The section at the neutral plane stays. "neutral" is the number of a flat face, or 0 for the bottom of the solid.
// A positive angle makes the solid narrower away from the neutral plane.
TopoDS_Shape draft(const TopoDS_Shape& s, const std::vector<int>& faces, int neutral, double degrees);
// Removes faces and closes the solid with the adjacent faces, for example a hole, a round edge or a text.
TopoDS_Shape removeFaces(const TopoDS_Shape& s, const std::vector<int>& faces);
TopoDS_Shape withoutShapes(const TopoDS_Shape& s, const std::set<int>& faces, bool* all);   // Removes the full holes, pockets and raised shapes that contain these faces. Null if a face is not in one. all: the faces are complete shapes.
// Moves each face by "distance" out of the solid (or into it, if negative). The adjacent faces become longer or shorter.
TopoDS_Shape moveFaces(const TopoDS_Shape& s, const std::vector<int>& faces, double distance);
TopoDS_Shape roundFaces(const TopoDS_Shape& s, const std::vector<int>& faces, double radius);   // The new radius of cylinders, round holes and balls
Vec3 faceOut(const TopoDS_Shape& s, int face);   // The direction out of the solid at the middle of a face
TopoDS_Shape needClean(const TopoDS_Shape& before, const TopoDS_Shape& r, const char* text);   // Gives the error "text" if the solid is not correct or cuts itself.
TopoDS_Shape shell(const TopoDS_Shape& s, const std::vector<int>& openFaces, double t);
struct ThreadRing { gp_Ax1 axis; bool hole = false; double top = 0, pitch = 0; struct Part { double root = 0, from = 1e300, to = -1e300; } groove, full; };   // pitch: divided by 2 pi, with a minus for a left-hand thread. root: the radius at the bottom. from, to: the ends along the axis. "full" also contains the smooth part of the cylinder and its chamfers.
std::vector<ThreadRing> threadsOf(const TopoDS_Shape& s);
int threadsCross(const TopoDS_Shape& a, const TopoDS_Shape& b);   // 2: two threads with different pitches or directions are at the same place. 1: two threads with the same pitch.
TopoDS_Shape threadShell(const TopoDS_Shape& s, const std::vector<int>& open, double t, const std::vector<ThreadRing>& threads);   // The hollow space does not follow the threads.
TopoDS_Shape patternShell(const TopoDS_Shape& s, const TopoDS_Shape& plain, const std::vector<int>& open, double t, double deep);   // plain: the solid before the pattern. deep: the depth of the pattern. The hollow space does not follow the pattern.
TopoDS_Shape prismShell(const TopoDS_Shape& s, const std::vector<int>& open, double t, bool* thick = nullptr);   // Null if the solid does not have the same outline at each height, or if the function does not work
TopoDS_Shape ballShell(const TopoDS_Shape& s, const std::vector<int>& open, double t, bool& thick);   // Null if the solid is not a ball with flat sides, or if the function does not work
bool curvedWalls(const TopoDS_Shape& s);   // True if a face is not a plane, a cylinder, a cone, a ball or a ring
TopoDS_Shape smallerArea(const TopoDS_Shape& area, double border);   // The area without its border. The result can have some faces or none.
TopoDS_Shape makeBox(const gp_Ax3& p, double x, double y, double z);
TopoDS_Shape makeCylinder(const gp_Ax3& p, double r, double h);
TopoDS_Shape makeSphere(const gp_Ax3& p, double r);
TopoDS_Shape makeCone(const gp_Ax3& p, double r1, double r2, double h);
TopoDS_Shape makeTorus(const gp_Ax3& p, double r1, double r2);
double diagonal(const TopoDS_Shape& s);
inline double displayAccuracy(double size) { return std::max(size > 500 ? 0.5 : size > 10 ? size / 1000 : 0.01, size / 10000); }   // mm. For the triangles that the user sees.
double volume(const TopoDS_Shape& s);                              // Quick. With splines, the error can be 0.3 %.
bool removes(const TopoDS_Shape& before, const TopoDS_Shape& after);  // True if a cut clearly made the solid smaller. Quick: it measures only the faces that changed.
double exactVolume(const TopoDS_Shape& s, Vec3* center = nullptr);   // For a measurement. The error is below 0.01 %. center: the centre of gravity
void bounds(const TopoDS_Shape& s, Vec3& lo, Vec3& hi);      // Quick. The box can be larger than the solid, and it uses the triangles of the display if they are there. Thus do not use it for a position in the part.
void exactBounds(const TopoDS_Shape& s, Vec3& lo, Vec3& hi); // For a size that the user sees
// quickFlat: flat faces get their triangles from the "ear" method. false is only for tests.
Mesh tessellate(const TopoDS_Shape& s, double deflection, bool quickFlat = true);   // It changes the edges of "s". Use ownEdges(s) if a different thread can read "s".
TopoDS_Shape ownEdges(const TopoDS_Shape& s);   // A copy with its own faces and edges. The curves and the surfaces are not copied.
FaceInfo faceInfo(const TopoDS_Shape& s, int face);
// The corners of the outline of a flat face (face_corners.cpp), in its own axes. in: the directions into the face from the two edges. A fillet can be between them.
// most: the largest distance from the edges, so that the points at two corners do not change places. edge: the outline is one circle.
struct FaceCorner { V2 at; int a = 0, b = 0; V2 inA, inB; };
struct RoundEdge { int edge = 0; V2 center; };
struct FaceCorners { std::vector<FaceCorner> corners; std::vector<RoundEdge> centers; double most = 0; int edge = 0; V2 center; double radius = 0; };
FaceCorners faceCorners(const TopoDS_Shape& s, int face);
// Projects an edge onto a sketch plane. The result has one line, arc, circle or spline.
Geometry projectEdge(const TopoDS_Shape& s, int edge, const gp_Ax3& plane);
std::vector<Geometry> cutFace(const TopoDS_Shape& s, int face, const gp_Ax3& plane);   // The lines where the plane cuts the face. None if the face is in the plane.
void alignTo(Geometry& g, const Geometry& old);   // The same start as "old", if the two are open lines
double farFrom(const Geometry& a, const Geometry& b);   // Compares two lines of the same type. A different type is very far.
// All edges with their numbers. onPlane: only the edges that are on the plane.
std::vector<std::pair<int, Geometry>> projectEdges(const TopoDS_Shape& s, const gp_Ax3& plane, bool onPlane);
int findEdge(const TopoDS_Shape& s, const EdgeSig& e);     // Gives 0 if the edge does not exist.
// These two do the same work for many items, and are faster. findItems replaces the data with the new data. It gives false if an item is gone.
bool findItems(const TopoDS_Shape& s, std::vector<EdgeSig>& items, bool faces);
std::pair<double, Vec3> areaAndMiddle(const TopoDS_Face& f);
void measureFaces(const TopoDS_Shape& s);   // Measures all faces at the same time, for areaAndMiddle()
std::vector<EdgeSig> itemSigs(const TopoDS_Shape& s, const std::vector<int>& items, bool faces);
EdgeSig faceSig(const TopoDS_Shape& s, int face);
// True if "old" contains this item, or a larger or smaller part of the same item.
bool hadItem(const TopoDS_Shape& old, const TopoDS_Shape& s, const Item& i);
// The edge of "s" that contains an edge of a later solid. Gives 0 if there is no such edge.
int edgeBelow(const TopoDS_Shape& s, const TopoDS_Shape& later, int edge);
bool overProfile(const TopoDS_Shape& s, int face, const TopoDS_Shape& profile, const gp_Vec& move);   // Is a face on the moved profile?
Corner cornerNear(const TopoDS_Shape& s, Vec3 p);          // The corner that is nearest to a point
bool findCorner(const TopoDS_Shape& s, Corner& c);         // Finds the corner again, and replaces its data. Gives false if it is gone.
Geometry projectCorner(const Corner& c, const gp_Ax3& plane);
// A point on a face near its middle, and the direction out of the solid there. For a cylinder, the direction goes away from its axis.
void facePull(const TopoDS_Shape& s, int face, Vec3& at, Vec3& dir);
std::vector<bool> hadItems(const TopoDS_Shape& old, const TopoDS_Shape& s, const std::vector<int>& items, bool face);   // hadItem for many faces or many edges
// The faces at an edge. At the middle of the edge: the normal out of the solid, and the direction into the face, which is perpendicular to the edge.
struct EdgeFace { TopoDS_Shape face; Vec3 normal, into; };
std::vector<EdgeFace> edgeFaces(const TopoDS_Shape& s, int edge);
// Direction out of the solid at the middle of an edge.
Vec3 edgeOut(const TopoDS_Shape& s, int edge);
int findFace(const TopoDS_Shape& s, const EdgeSig& f);     // Gives 0 if the face does not exist.
// A pocket for a nut: a hexagon with one corner in the direction "angle" (degrees). "slot" is the length of a slot in this direction, from the axis. If "outside" is true, the pocket is open at the end of the hole.
struct NutPocket { double width = 0, depth = 0, angle = 0, slot = 0; bool outside = false; std::vector<double> start; };   // "start" is the distance from the sketch, for each hole.
TopoDS_Shape holes(const std::vector<V2>& at, const gp_Ax3& plane, double d, double depth, double headD, double headDepth, bool cone, const NutPocket* nut = nullptr);
double exitOf(const TopoDS_Shape& s, const gp_Pnt& p, const gp_Dir& d);   // The distance to the last point where the line leaves the solid, or -1
std::vector<int> sameEdges(const TopoDS_Shape& s, const std::vector<int>& like);   // The edges with the same length, direction, radius and type of corner (same_edges.cpp)
// The middle of the flat face on this plane that is nearest to the point "near", on the axes of the plane (middle.cpp). Only a face that is nearer than "distance" counts.
bool faceMiddle(const TopoDS_Shape& s, const gp_Ax3& plane, V2 near, V2& at, double& distance);
std::vector<int> faceEdges(const TopoDS_Shape& s, int face);   // All edges of a face that the user sees (face_lines.cpp)
std::vector<int> sharpEdges(const TopoDS_Shape& s, int face = 0);   // The edges where the solid has an angle. face: only the edges of this face
std::vector<int> smoothChain(const TopoDS_Shape& s, const std::vector<int>& edges);   // Adds the sharp edges that continue in the same direction
std::vector<Vec3> roundCenters(const TopoDS_Shape& s, int face);   // The centres of the round edges of a flat face
EdgeSig edgeSig(const TopoDS_Shape& s, int edge);
struct ItemInfo { std::string kind; double radius = 0; Vec3 dir; bool flat = false, hasDir = false; };   // flat: "dir" is the normal of a plane. If not, "dir" is along the item.
struct Between { double distance = 0, angle = 0; bool hasAngle = false; Vec3 a, b; double centers = 0; Vec3 c, d; };   // a and b: the nearest points. centers, c and d: the same from the axis of a round item, or 0
ItemInfo itemInfo(const TopoDS_Shape& s, const Item& i);
// A hinge that a printer makes together with the two solids (hinge.cpp). "edge" of "a" must be beside an edge of "b".
struct HingeSpec { double diameter = 6, gap = 0.3, border = 0; int parts = 0; bool space = true; };   // parts: 0 is automatic. space: removes the layer of "b" that touches "a".
void makeHinge(TopoDS_Shape& a, int edge, TopoDS_Shape& b, const HingeSpec& s, int* parts = nullptr);
int hingeMate(const TopoDS_Shape& a, int edge, const std::map<int, TopoDS_Shape>& others);   // The solid with the longest edge beside this edge, or 0
// Bolts and nuts (bolt.cpp). Sizes in mm. width: across the flat sides, or the diameter of a round head. length: without the head. gap: how much smaller the thread of a bolt is, or how much larger that of a nut.
struct BoltShape { double diameter = 6, pitch = 1, length = 20, width = 10, head = 4, nut = 5.2, gap = 0; bool round = false, chamfer = true, left = false; };
double coarsePitch(double diameter);
BoltShape boltSizes(double diameter);                                 // The usual sizes for this diameter
TopoDS_Shape makeBolt(const gp_Ax3& a, const BoltShape& b);           // The head is on the base plane.
TopoDS_Shape makeNut(const gp_Ax3& a, const BoltShape& b);
// Gears (gear.cpp). Sizes in mm and degrees. backlash: how much thinner each tooth is. rim: the width of the ring outside an internal gear, or 0 for the default.
// A storage box with feet on a grid, or the plate for it (gridbox.cpp). The start values are the sizes of Gridfinity.
struct GridShape { int columns = 1, rows = 1, units = 3, spacesX = 1, spacesY = 1; double grid = 42, unit = 7, wall = 1.2, floor = 2.25, magnet = 6.5, magnetDepth = 2.4; bool plate = false, flat = false, magnets = false; };   // flat: no edge at the top
struct GridSize { double x = 0, y = 0, z = 0; };
GridSize gridSize(const GridShape& g);                                // Gives an error if a size is not possible.
TopoDS_Shape makeGrid(const gp_Ax3& ax, const GridShape& g);          // The middle of the bottom is at the origin of the axes.
struct GearShape { double module = 1; int teeth = 20; double pressure = 20, height = 5, backlash = 0, bore = 0, rim = 0, angle = 0; bool internal = false; double helix = 0; bool twice = false, rack = false; double shift = 0; int bevel = 0; double shaft = 90; bool worm = false; };   // helix: the slant of the teeth, positive for a right-hand gear. twice: the upper half has the opposite slant (herringbone). rack: a straight bar. rim is then the height of the bar below the teeth, and shift moves the teeth along the bar. bevel: the teeth of the other bevel gear, or 0. shaft: the angle between the two axes. height is then the length of the teeth. worm: a screw. teeth is then the number of its starts, and helix can be up to 89.
struct GearSize { double pitch = 0, tip = 0, root = 0; };             // Diameters
GearSize gearSize(const GearShape& g);
struct BevelSize { double cone = 0, side = 0, apex = 0; };            // The angle of the pitch cone in radians, the length of its side, and the distance from its tip to the bottom of the gear
BevelSize bevelSize(const GearShape& g);
TopoDS_Shape makeRack(const gp_Ax3& ax, const GearShape& g);          // The pitch line is the X axis, and the middle of the bar is at the origin.
TopoDS_Shape makeGear(const gp_Ax3& ax, const GearShape& g);          // The middle of a tooth is on the X axis, or on "angle".
// Sketch planes (planes.cpp)
gp_Ax3 roundFrame(const TopoDS_Shape& s, int face, const Vec3* at);   // Of a cylinder or a cone: a point of the axis, the axis, and the direction for the angle 0. The height is that of "at", or the middle.
double angleOn(const gp_Ax3& frame, Vec3 at);                         // The angle of a point around this axis, in degrees
gp_Ax3 tangentPlane(const TopoDS_Shape& s, int face, const gp_Ax3& frame, double angle, bool upright);   // The normal points out of the material. upright: Y goes along the axis. If not, X does.
struct CurveEnd { gp_Pnt at; gp_Vec in, chord; };                     // One end of an edge: the point, the direction into the edge, and the vector to the other end (0 if the edge is closed)
CurveEnd curveEnd(const TopoDS_Shape& edge, bool last);
TopoDS_Shape sketchCurve(const Sketch& s, int id, const gp_Ax3& plane);   // One curve of a sketch as an edge
TopoDS_Shape subFace(const TopoDS_Shape& s, int i);
TopoDS_Shape subEdge(const TopoDS_Shape& s, int i);
bool axisOf(const TopoDS_Shape& s, const Item& i, gp_Ax1& axis);   // The line of a straight edge, or the axis of a round edge or a round face. False: the item has no axis.
Between between(const TopoDS_Shape& a, const Item& ia, const TopoDS_Shape& b, const Item& ib);
struct TriMesh {
    std::vector<Vec3> pos; std::vector<int> tri;
    std::vector<std::array<uint8_t, 3>> paint; std::vector<uint8_t> bare;   // Only for the export of a sculpture with paint. paint: a color for each point, or empty. bare: 1 for each triangle that has the color of the object, or empty.
};
constexpr size_t kMostRead = 100000;                            // Triangles of a file that the mesh tools can open
TriMesh weld(const TriMesh& m);                                 // Joins the corners that have the same position.
TriMesh weldedMesh(const TopoDS_Shape& s, double deflection, bool quickFlat = true);   // Triangles share their corners.
bool writeStep(const std::vector<std::pair<std::string, TopoDS_Shape>>& s, const std::string& path, const std::vector<std::string>& colors = {});
// The outline and the holes of a flat face as curves, in mm. You see the face from the outside.
Sketch faceDrawing(const TopoDS_Shape& s, int face);
// ---------------------------------------------------------------- Put a solid on a solid (place.cpp)
struct PlaceItem { bool flat = false, center = false; gp_Pnt at; gp_Vec dir; };   // A flat face (its middle and normal), or an axis. "center": "at" is the center of a circle.
struct PlacePair { PlaceItem own, to; bool flip = false; };
struct Placed { gp_Trsf move; double rest = 0; };                    // "rest" is the distance that stays if the pairs do not agree exactly, in mm.
PlaceItem placeItem(const TopoDS_Shape& s, const Item& i);
Placed placeSolid(const std::vector<PlacePair>& pairs, double distance, double angle, double x, double y);
// ---------------------------------------------------------------- Divide a solid (split.cpp)
// The two sides of a solid. "front" is on the side of the plane normal, to the left of the line, or in the closed shape.
struct PinSpec {                                 // Pins between the two sides of a split
    enum Shape { Round, Square, Dovetail } shape = Round; enum On { Back, Front, Loose } on = Back;   // on: the side that has the pins. Loose: the pins are separate, and the two sides have holes.
    double size = 5, depth = 5, gap = 0.1, angle = 0;   // mm and radians. gap: the distance between the pin and the hole on each side
    bool automatic = false; std::vector<V2> at;         // The places in the axes of the plane
};
struct Pinned { TopoDS_Shape front, back, loose; std::vector<V2> at; };
TopoDS_Shape cutFace(const TopoDS_Shape& solid, const gp_Ax3& plane);   // The faces where the plane cuts the solid
Pinned addPins(const TopoDS_Shape& front, const TopoDS_Shape& back, const TopoDS_Shape& face, const gp_Ax3& plane, const PinSpec& s);
struct Halves { TopoDS_Shape front, back; };
Halves splitByPlane(const TopoDS_Shape& s, const gp_Ax3& plane);
Halves splitByShape(const TopoDS_Shape& s, const TopoDS_Shape& face, const gp_Ax3& plane);
Halves splitByLine(const TopoDS_Shape& s, const TopoDS_Shape& line, const gp_Ax3& plane);   // The ends of the line go straight on.
Halves halves(const TopoDS_Shape& s, const TopoDS_Shape& tool, const char* text);   // text: the error if the tool does not divide the solid
// ---------------------------------------------------------------- A lid for a box (lid.cpp)
// depth 0: the face is the rim of an open box, and the lid is a plate on it. More than 0: the plane at this distance below the face divides the solid.
// A solid without a hollow space becomes hollow, and "thickness" is then the wall. lip, width, gap: the edge that goes into the box. ridge: how far a snap goes into the wall, or 0.
// Posts with holes in the box, and holes above them in the lid. All sizes are in mm.
struct LidScrews {
    double post = 0, hole = 0, deep = 0;             // The diameter of a post, and the diameter and the depth of its hole. deep 0: no screws
    double through = 0, head = 0, headDepth = 0; bool cone = false;   // The hole in the lid. head 0: the head of the screw is on the lid.
    double nutWidth = 0, nutHeight = 0, nutAt = 0;   // A slot for a nut in each post, nutAt below the lid. nutWidth 0: no nut
    bool automatic = true; std::vector<V2> at;       // The places in the axes of the plane
};
struct PostShape { LidScrews screw = {}; double height = 0, foot = 0, angle = 0; };   // foot: how much wider the post is at its bottom. angle: turns the slots of the nuts
// One post at each point, and the holes that the solid gets after it has the posts (screw_post.cpp)
void screwPosts(const std::vector<V2>& at, const gp_Ax3& plane, const PostShape& q, TopoDS_Shape& posts, TopoDS_Shape& cuts);
bool lineContact(const TopoDS_Shape& s);   // True if two parts of a solid touch only at a line. A printer cannot make this.
struct LidClips {   // Arms on the lid that bend. Each one has a hook, and the box has an opening for it. (clips.cpp)
    double width = 0, length = 0, thickness = 1.5, hook = 0.6;   // width 0: no clips. length 0: 12 mm, or less in a low box. hook: how far it goes into the wall
    bool hidden = false, automatic = true; std::vector<V2> at;   // hidden: the opening does not go through the wall.
};
struct LidSpec { double thickness = 2, lip = 4, width = 1.5, gap = 0.2, depth = 0, ridge = 0; LidScrews screws = {}; LidClips clips = {}; gp_Trsf move = {}; };   // move: the movement of the solid, so that the places of the screws move with it
struct Lidded { TopoDS_Shape box, lid, opening; gp_Ax3 plane; std::vector<V2> at; double length = 0, bend = 0; };   // opening: the areas of the openings on the plane. at: the places of the screws or clips. length, bend: of the clips. bend: the largest stretch of the material in %
bool hasOpening(const TopoDS_Shape& s, int face);   // True if a flat face goes around an opening
void addClips(Lidded& out, const LidSpec& q, const std::vector<TopoDS_Shape>& holes, const gp_Ax3& a);   // For makeLid()
void makeLid(const TopoDS_Shape& s, int face, const LidSpec& q, Lidded& out);   // After an error, out has the opening and the plane if the core found them.
// ---------------------------------------------------------------- Scale (scale.cpp)
TopoDS_Shape stretch(const TopoDS_Shape& s, double x, double y, double z, const gp_Pnt& fixed);   // A different factor for each axis. Round faces become splines.
}
