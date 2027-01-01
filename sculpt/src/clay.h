// SPDX-License-Identifier: LGPL-2.1-or-later
// Digital clay: a field of distances on a grid. Each value is the distance to the surface in grid steps:
// negative in the clay, positive in the air. The field keeps only the values near the surface.
// docs/SCULPTING.md describes the commands, docs/DESIGN.md the reasons.
#pragma once
#include "pool.h"
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>
namespace occuclay {
struct Error : std::runtime_error { using std::runtime_error::runtime_error; };
struct V3 {
    float x = 0, y = 0, z = 0;
    V3 operator+(V3 b) const { return {x + b.x, y + b.y, z + b.z}; }
    V3 operator-(V3 b) const { return {x - b.x, y - b.y, z - b.z}; }
    V3 operator*(float k) const { return {x * k, y * k, z * k}; }
    float dot(V3 b) const { return x * b.x + y * b.y + z * b.z; }
    V3 cross(V3 b) const { return {y * b.z - z * b.y, z * b.x - x * b.z, x * b.y - y * b.x}; }
    float length() const { return std::sqrt(dot(*this)); }
    bool operator==(V3 b) const { return x == b.x && y == b.y && z == b.z; }
};
struct I3 { int x = 0, y = 0, z = 0; };
struct M3 { V3 x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1}; V3 operator*(V3 v) const { return x * v.x + y * v.y + z * v.z; } V3 back(V3 v) const { return {x.dot(v), y.dot(v), z.dot(v)}; } };   // The columns. back() is the inverse of a turn.

constexpr int kN = 16;              // A block has kN * kN * kN values.
constexpr float kBand = 4;          // The largest distance in the field, in grid steps
constexpr float kScale = 32767.f / kBand;
constexpr size_t kMostBlocks = 32000;   // At the surface. The part file can contain 256 MB for one sculpture, and one block has 8 KB.
struct Block { int16_t v[kN * kN * kN]; };
using BlockPtr = std::shared_ptr<const Block>;
using Key = uint64_t;
inline Key keyOf(int x, int y, int z) { return Key(uint32_t(x + (1 << 20)) & 0x1fffff) | Key(uint32_t(y + (1 << 20)) & 0x1fffff) << 21 | Key(uint32_t(z + (1 << 20)) & 0x1fffff) << 42; }
inline I3 cellOf(Key k) { return {int(k & 0x1fffff) - (1 << 20), int(k >> 21 & 0x1fffff) - (1 << 20), int(k >> 42 & 0x1fffff) - (1 << 20)}; }
struct KeyHash { size_t operator()(Key k) const { k ^= k >> 31; k *= 0x9e3779b97f4a7c15ull; return size_t(k ^ k >> 29); } };
struct Shade { uint8_t v[kN * kN * kN]; };             // The mask: 0 is free, 255 is protected.
using ShadePtr = std::shared_ptr<const Shade>;
using Shades = std::unordered_map<Key, ShadePtr, KeyHash>;   // No block: free
using Blocks = std::unordered_map<Key, BlockPtr, KeyHash>;   // No block: air. full(): only clay.
const BlockPtr& full();

// Values in a box of the grid. x is the fastest index.
struct Box {
    I3 lo, n;
    size_t size() const { return size_t(n.x) * size_t(n.y) * size_t(n.z); }
    I3 hi() const { return {lo.x + n.x, lo.y + n.y, lo.z + n.z}; }   // The first position after the box
};
using Dense = std::vector<float>;

struct Mesh { std::vector<V3> pos, normal; std::vector<uint32_t> tri; std::vector<uint8_t> shade; };   // shade: the mask, only from changed(), and empty if all of it is free. Positions in millimetres. Corners counterclockwise from outside.
constexpr int kLevels = 3;          // Of the display. Level 0 has all triangles, level 1 approximately 1/4 of them and level 2 1/16.
struct Piece { Key key; Mesh mesh, less[kLevels - 1]; };   // The part of the surface in one group of blocks. less: levels 1 and 2, only for the display. They extend a little over the next group, so that no opening is visible.
// Joins corners that are near each other, until the mesh has not more than "most" triangles. Only for the display of a result.
void thin(Mesh& m, size_t most);
struct Group { V3 lo, hi; size_t triangles[kLevels]; int level; };           // For chooseLevels()
// Selects the level of each group, so that the groups in the view have not more than "most" triangles. The groups far from the eye get a higher level first.
// forward: direction of the view, length 1. step: of the grid. All in the same space. Gives the number of triangles in the view.
size_t chooseLevels(std::vector<Group>& groups, V3 eye, V3 forward, float step, size_t most);

enum class Tool { Clay, Smooth, Inflate, Move, Flatten, Crease, Pinch, Twist, Mask };
enum class Tip { Ball, Cube, Cylinder };
struct Pose { V3 at; M3 turn; float radius = 1, strength = 1; };   // Millimetres. strength: pressure (0 to 1) x time in seconds, for the tools that work continuously.
struct Stroke { Tool tool = Tool::Clay; Tip tip = Tip::Ball; bool reverse = false, mirror = false; float mirror_x = 0; };
enum class Join { Add, Cut, Common };
// The empty space in the clay. The grid always has the full clay. The library calculates the empty space again for each result, so it follows all changes.
struct Hole { V3 at, into; float radius = 1; bool operator==(const Hole& b) const { return at == b.at && into == b.into && radius == b.radius; } };   // An opening. into: direction into the clay
struct Hollow { float wall = 0; std::vector<Hole> holes; bool operator==(const Hollow& b) const { return wall == b.wall && holes == b.holes; } };     // Millimetres. wall 0: full clay
struct Inside { Mesh mesh; size_t closed = 0, unused = 0; bool empty = false; };   // closed: empty spaces without an opening. unused: openings that find no empty space. empty: there is an empty space.

class Clay {
public:
    explicit Clay(int threads = 1) : pool(threads) {}
    // The grid: position = origin + index * step
    float step = 1;
    V3 origin;
    Blocks blocks;
    Shades mask;                            // Only in blocks with a surface. The brushes and smoothAll() do not change protected clay.
    Hollow hollow;
    Pool pool;
    std::atomic<bool> stop{false};          // Stops a slow function. The clay is then as before.
    std::atomic<float> progress{0};

    void clear();
    void ball(V3 centre, float radius);                                     // Adds a ball. It is not an undo step.
    // Strokes. move() can come many times between begin() and end(). All of it is one undo step.
    void begin(const Stroke& s);
    void move(const Pose& p);
    void end();
    bool drawing() const { return drawing_; }
    float touch(V3 p) const { return at(grid(p)) * step; }                // The distance to the surface, up to kBand steps
    // Functions for the full clay. Each is one undo step.
    void solid(const std::vector<std::vector<V3>>& meshes, Join how, float gap, bool protect, bool masked);   // One undo step for all of them
    void solid(const std::vector<V3>& corners, Join how, float gap = 0, bool protect = false, bool masked = false) { solid(std::vector<std::vector<V3>>{corners}, how, gap, protect, masked); }   // protect: the area of the solid gets the mask. masked: protected clay does not change.
                                                                            // Three corners for each triangle. The mesh must be closed.
    void cut(V3 point, V3 normal);                                          // Removes the clay on the side of the normal.
    void smoothAll(int times);
    void resample(float new_step);
    void place(const M3& turn, V3 shift, float scale);                      // new position = turn * old * scale + shift
    size_t removeLoose();                                                   // Keeps only the largest piece. Gives the number of pieces that it removed.
    void invertMask();
    void clearMask();
    void growMask(int steps);
    void setHollow(const Hollow& h);                                        // The wall must have two grid steps or more.
    bool undo();
    bool redo();
    bool canUndo() const { return !undo_.empty(); }
    bool canRedo() const { return !redo_.empty(); }
    void forget() { undo_.clear(); redo_.clear(); }

    bool empty() const { return blocks.empty(); }
    bool bounds(V3& lo, V3& hi) const;                                      // Of the surface. It is exact to one grid step.
    size_t triangles() const { return triangles_; }                         // At the last call of changed()
    // The groups that changed since the last call. An empty mesh: the group has no surface now.
    std::vector<Piece> changed();
    void allChanged();
    Mesh mesh() const;                                                      // The full surface. Triangles share their corners.
    Inside inside();                                                        // The surface with the empty space and its openings
    bool ray(V3 from, V3 direction, V3& point, V3& normal) const;           // The first point of the surface on this line
    uint32_t format() const { return hollow.wall > 0 || !mask.empty() ? 2 : 1; }             // Of the file data. An app before version 9 of the part file reads only 1.
    std::vector<uint8_t> save() const;
    void load(const uint8_t* data, size_t size);

    float at(V3 g) const;                                                   // Value between the grid points. g is in grid steps.
    V3 grid(V3 p) const { return (p - origin) * (1 / step); }
private:
    struct Step { Blocks old; float step; V3 origin; Hollow hollow; Shades shades; };                     // A block pointer can be null: the block did not exist.
    void read(const Blocks& from, const Box& b, Dense& out) const;
    void write(const Box& b, const Dense& d, int margin = 0);               // Does not write the outer "margin" layers.
    void put(Key k, BlockPtr b);
    void putShade(Key k, ShadePtr s);
    std::vector<Key> besideMask(const std::vector<Key>& keys) const;        // The blocks where guard() can have an effect
    void paint(const Pose& a, const Pose& b);
    Dense guard(const Blocks& from, const Box& b, Pool* p) const;            // The protection of each value (0 to 1). Empty if all is free.
    void startStep();
    void endStep();
    bool swapStep(std::vector<Step>& from, std::vector<Step>& to);
    static void redistance(const Box& b, Dense& d);
    static void soften(const Box& b, Dense& d, Dense& t, int times);
    template <class F> void over(const std::vector<Key>& keys, const F& f);
    template <class F> void change(const F& f);                             // One undo step. After an error, the clay is as before.
    void repair(const std::vector<Key>& keys);                              // Corrects the distances in these blocks and near them.
    void stamp(const Pose& a, const Pose& b);
    void dab(const Pose& p, float amount);
    void drag(const Pose& p);
    void applyDrag(const Pose& from, const Pose& p);
    template <class F> void warp(const Box& b, const Blocks& base, const F& back);
    bool normalAt(V3 c, float r, V3& point, V3& normal) const;
    void put(const std::vector<V3>& corners, Join how, float gap, bool protect, bool masked);
    void checkWall(const Hollow& h) const;
    Blocks emptied();                                                       // The blocks without the clay that is deeper than the wall
    bool open(Blocks& b, const Hole& h) const;
    Mesh mesh(const Blocks& from) const;
    void rebuild(float new_step, V3 new_origin, const M3& turn, V3 shift, float scale);
    Pose toGrid(const Pose& p) const;
    Pose mirrored(const Pose& p) const;                                     // Of a pose in grid steps
    struct BlockMesh { std::vector<V3> pos, normal; std::vector<uint32_t> tri; std::vector<uint16_t> cell; std::vector<uint8_t> shade; };
    struct Levels { BlockMesh m[kLevels]; };
    void coarse(Key k, int level, BlockMesh& m) const;
    void meshBlock(const Blocks& from, Key k, BlockMesh& m) const;
    void shadeOf(Key k, BlockMesh& m) const;

    std::vector<Step> undo_, redo_;
    Step now_;
    bool stepping_ = false, drawing_ = false;
    Stroke stroke_;
    Pose last_;
    bool first_ = true, has_plane_ = false;
    float saved_ = 0;                                                       // Strength that waits until it moves the surface sufficiently
    V3 plane_[2], plane_normal_[2];
    Blocks base_, tool_;                                                    // The clay at the start of the stroke, and the shape of the stroke
    std::unordered_set<Key, KeyHash> dirty_;
    std::unordered_map<Key, Levels, KeyHash> meshes_;
    size_t triangles_ = 0;
};
// The triangles of a closed mesh as distances. A point is inside if two of three test lines agree, so a small hole in the mesh does no damage.
class Voxels {
public:
    Voxels(const std::vector<V3>& corners_in_grid);
    void block(Key key, float* out) const;                                  // All distances of one block, up to kBand
    V3 lo, hi;
private:
    struct Tri { V3 a, b, c; };
    std::vector<Tri> tris_;
    std::unordered_map<Key, std::vector<uint32_t>, KeyHash> near_;           // The triangles near each block
    struct Lines { int u0 = 0, v0 = 0, nu = 0, nv = 0; std::vector<uint32_t> first; std::vector<float> hits; }; Lines lines_[3];   // The points of line i are hits[first[i]] to hits[first[i + 1]].
};
}
