// SPDX-License-Identifier: LGPL-2.1-or-later
// Digital clay: a field of distances on a grid. Each value is the distance to the surface in grid steps:
// negative in the clay, positive in the air. The field keeps only the values near the surface.
// docs/SCULPTING.md describes the commands, docs/DESIGN.md the reasons.
#pragma once
#include "levels.h"
#include "pool.h"
#include "vector.h"
#include <array>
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
struct M3 { V3 x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1}; V3 operator*(V3 v) const { return x * v.x + y * v.y + z * v.z; } V3 back(V3 v) const { return {x.dot(v), y.dot(v), z.dot(v)}; } };   // The columns. back() is the inverse of a turn.

constexpr int kN = 16;              // A block has kN * kN * kN values.
constexpr float kBand = 4;          // The largest distance in the field, in grid steps
constexpr float kScale = 32767.f / kBand;
constexpr size_t kMostBlocks = 100000;  // At the surface. They use 800 MB. The headset does not have much more memory for an app.
constexpr size_t kMostTool = 10000;       // Blocks at the surface of a stroke. They use 80 MB.
constexpr size_t kLarge = 8000;          // Blocks at the surface. A larger sculpture has parts in the file (format 3).
struct Block { int16_t v[kN * kN * kN]; };
using BlockPtr = std::shared_ptr<const Block>;
struct Shade { uint8_t v[kN * kN * kN]; };             // The mask: 0 is free, 255 is protected.
using ShadePtr = std::shared_ptr<const Shade>;
using Shades = std::unordered_map<Key, ShadePtr, KeyHash>;   // No block: free
constexpr int kTint = kN / 2;
using Rgba = std::array<uint8_t, 4>;      // Opacity 0: no paint. The clay then has the color of the sculpture.
struct Tint { uint8_t v[kTint * kTint * kTint][4]; };  // The paint at each second grid point of each direction: color x opacity, then the opacity
using TintPtr = std::shared_ptr<const Tint>;
using Tints = std::unordered_map<Key, TintPtr, KeyHash>;     // No block: no paint
using Blocks = std::unordered_map<Key, BlockPtr, KeyHash>;   // No block: air. full(): only clay.
const BlockPtr& full();

// Values in a box of the grid. x is the fastest index.
struct Box {
    I3 lo, n;
    size_t size() const { return size_t(n.x) * size_t(n.y) * size_t(n.z); }
    I3 hi() const { return {lo.x + n.x, lo.y + n.y, lo.z + n.z}; }   // The first position after the box
};
using Dense = std::vector<float>;

struct Mesh { std::vector<V3> pos, normal; std::vector<uint32_t> tri; std::vector<uint8_t> shade; std::vector<Rgba> tint; std::vector<uint8_t> bare; };   // shade: the mask, only from area(), and empty if all of it is free. tint: the paint, or empty. bare: 1 for each triangle without paint, only from combine(). Positions in millimetres. Corners counterclockwise from outside.
// Joins corners that are near each other, until the mesh has not more than "most" triangles. Only for the display of a result.
void thin(Mesh& m, size_t most);

enum class Tool { Clay, Smooth, Inflate, Move, Flatten, Crease, Pinch, Twist, Mask, Build, Scrape, Nudge, Texture, Paint, Blend };
enum class Tip { Ball, Cube, Cylinder };
struct Pose { V3 at; M3 turn; float radius = 1, strength = 1; };   // Millimetres. strength: pressure (0 to 1) x time in seconds, for the tools that work continuously.
enum class Pattern { Even, Bumps, Scales, Cracks, Stone };
struct Stroke {
    Tool tool = Tool::Clay; Tip tip = Tip::Ball; bool reverse = false, mirror = false; float mirror_x = 0;
    int around = 1; float axis_x = 0, axis_y = 0;                           // The number of places around an axis with the direction Z
    Pattern pattern = Pattern::Bumps; float grain = 1;                      // For Texture. grain: the size of the pattern in millimetres
    Rgba ink{};                                                             // The color for Paint, and for new clay
};
enum class Deform { Bend, Twist, Taper, Stretch };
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
    Tints tints;                            // Only in blocks with a surface
    Rgba ink{};                             // The color of new clay from solid()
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
    void resample(float new_step);                                          // Two times the step is much faster than other values.
    void place(const M3& turn, V3 shift, float scale);                      // new position = turn * old * scale + shift
    size_t removeLoose();                                                   // Keeps only the largest piece. Gives the number of pieces that it removed.
    void invertMask();
    void clearMask();
    void growMask(int steps);                                               // Less than 0: smaller
    void softMask(int steps);                                               // Makes the border of the mask wider.
    // paint.cpp
    void paintAll(const Rgba& ink);                                         // Protected clay keeps its color. Opacity 0 removes the paint.
    Rgba colorAt(V3 p) const;
    std::vector<Rgba> colors(const std::vector<V3>& at) const;              // Empty if there is no paint
    // deform.cpp
    void pose(const M3& turn, V3 shift);                                    // Moves the clay without the mask: new position = turn * old + shift. A soft border of the mask gives a soft joint.
    Mesh freePart() const;                                                  // The surface without the mask, for the display of pose()
    void deform(Deform how, int axis, float amount);                        // The middle of the clay stays. Bend, Twist: degrees. Taper: the size at the far end. Stretch: the length.
    void divide(V3 point, V3 normal, Clay& other);                          // "other" gets the clay on the side of the normal.
    void shell(float thickness, Clay& other) const;                         // "other" gets a layer on the area with the mask.
    void setHollow(const Hollow& h);                                        // The wall must have two grid steps or more.
    bool undo();
    bool redo();
    bool canUndo() const { return !undo_.empty(); }
    bool canRedo() const { return !redo_.empty(); }
    void forget() { undo_.clear(); redo_.clear(); }

    bool empty() const { return blocks.empty(); }
    bool bounds(V3& lo, V3& hi) const;                                      // Of the surface. It is exact to one grid step.
    size_t triangles() const { return triangles_; }                         // If you set "blocks" directly, call changed() first.
    size_t surfaceBlocks() const { return surface_; }                       // At the last call of changed()
    Changes changed();                                                      // Since the last call
    const Counts& counts() const { return counts_; }
    Mesh area(Area a);                                                      // The triangles of one area. They extend a little over the next area, so that no opening is visible.
    // If there are more than "most" blocks at the surface, it calls "before" and then halve(). An open stroke continues after that.
    bool fit(size_t most, const std::function<void()>& before);
    void halve();                                                           // Keeps each second value of the grid. This is for clay that is too large: there is no undo, and a wall that is too thin for the grid goes away.
    void allChanged();
    Mesh mesh() const;                                                      // The full surface. Triangles share their corners.
    Inside inside();                                                        // The surface with the empty space and its openings
    bool ray(V3 from, V3 direction, V3& point, V3& normal) const;           // The first point of the surface on this line
    bool large() const { return surface_ > kLarge; }
    uint32_t format() const { return !tints.empty() ? 4 : large() ? 3 : hollow.wall > 0 || !mask.empty() ? 2 : 1; }   // Of the file data. An app before version 9 of the part file reads only 1, and before version 14 only 1 and 2. 4: with paint, from version 17. Large clay then also has parts.
    std::vector<uint8_t> save() const;                                      // For clay that is not large
    // For large clay: "out" gets the compressed parts. The next call compresses only the parts that changed.
    void saveParts(const std::function<std::vector<uint8_t>(const std::vector<uint8_t>&)>& compress, const std::function<void(const std::vector<uint8_t>&)>& out);
    void load(const uint8_t* data, size_t size);
    void load(const std::function<bool(std::vector<uint8_t>&)>& next);      // All parts. next gives false after the last part.

    float at(V3 g) const;                                                   // Value between the grid points. g is in grid steps.
    V3 grid(V3 p) const { return (p - origin) * (1 / step); }
private:
    struct Step { Blocks old; float step; V3 origin; Hollow hollow; Shades shades; Tints tints; };                     // A block pointer can be null: the block did not exist.
    void read(const Blocks& from, const Box& b, Dense& out) const;
    std::vector<uint8_t> write(std::vector<Key> part, std::vector<Key> solid, uint32_t version, bool rest) const;
    static void read(const uint8_t* data, size_t size, Blocks& m, Hollow& hole, Shades& shades, Tints& tints, float& s, V3& o);
    void write(const Box& b, const Dense& d, int margin = 0);               // Does not write the outer "margin" layers.
    void put(Key k, BlockPtr b);
    void putShade(Key k, ShadePtr s);
    void putTint(Key k, TintPtr s);
    template <class F> void settle(const std::vector<Key>& keys, int rounds, const F& make);   // paint.h
    void follow(bool flow);
    void tintShape(const Box& b, const Dense& start, const Dense& shape, const Dense& safe, bool add);
    void carry(const Blocks& old, const Tints& colors, const std::vector<Key>& edge, const std::function<V3(V3)>& back);
    std::vector<Key> blocksIn(V3 lo, V3 hi) const;
    void color(const Pose& from, const Pose& to);
    void blendColors(const Pose& p, float amount);
    std::vector<Key> besideMask(const std::vector<Key>& keys) const;        // The blocks where guard() can have an effect
    void paint(const Pose& a, const Pose& b);
    void spread(int steps, int way);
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
    void warp(const Box& b, const Blocks& base, const std::function<V3(V3)>& back, int margin = 1);
    bool normalAt(V3 c, float r, V3& point, V3& normal) const;
    void put(const std::vector<V3>& corners, Join how, float gap, bool protect, bool masked, bool overlap = false);
    void carry(const Shades& shades, const std::vector<Key>& edge, const std::function<V3(V3)>& back);   // The mask after a change of the grid. back() gives the old position.
    float shadeAt(V3 g) const;                                              // The mask between the grid points, from 0 to 1
    void cutAt(V3 point, V3 normal);
    void checkWall(const Hollow& h) const;
    Blocks emptied();                                                       // The blocks without the clay that is deeper than the wall
    bool open(Blocks& b, const Hole& h) const;
    Mesh mesh(const Blocks& from) const;
    void rebuild(float new_step, V3 new_origin, const M3& turn, V3 shift, float scale);
    Pose toGrid(const Pose& p) const;
    struct Copy { bool flip = false; float c = 1, s = 0; };                  // A place of the brush: the other side of the mirror, then a turn around the axis
    struct Places { Box box; std::vector<int> who; };
    V3 way(const Copy& k, V3 v) const;                                      // Of a direction
    V3 spot(const Copy& k, V3 g) const;                                     // Of a position in grid steps
    V3 unspot(const Copy& k, V3 g) const;                                   // The opposite
    Pose at(const Copy& k, const Pose& p) const;
    std::vector<Pose> all(const Pose& p) const;
    std::vector<Places> groups(const std::vector<Pose>& c, float more) const;
    void each(const std::vector<Pose>& c, int margin, const std::function<void(const Box&, Dense&)>& change);   // change() uses only the places in who_.
    void surface(const Pose& p, float amount);                              // brush.cpp
    void keepShape(const Box& b, const Dense& d);                           // Writes tool_.
    struct BlockMesh { std::vector<V3> pos, normal; std::vector<uint32_t> tri; std::vector<uint16_t> cell; std::vector<uint8_t> shade; std::vector<Rgba> tint; };
    void meshBlock(const Blocks& from, Key k, BlockMesh& m) const;
    void coarse(const Blocks& from, float size, int side, Key k, int level, BlockMesh& m) const;
    void shadeOf(BlockMesh& m) const;
    BlockPtr shrink(const Blocks& from, Key k, int factor) const;
    void coarser(int factor);
    void updateFar(const std::vector<Key>& keys);
    struct Group { uint64_t has = 0; uint16_t edges[kGroup * kGroup * kGroup] = {}; uint32_t sum = 0; };   // The edges of the grid that go through the surface, for each block. Each edge gives two triangles.

    std::vector<Step> undo_, redo_;
    Step now_;
    bool stepping_ = false, drawing_ = false;
    Stroke stroke_;
    Pose last_;
    bool first_ = true, has_plane_ = false;
    float saved_ = 0;                                                       // Strength that waits until it moves the surface sufficiently
    std::vector<Copy> copies_; std::vector<int> who_;
    std::vector<V3> plane_, plane_normal_;
    V3 push_;
    Blocks base_, tool_;                                                    // base_: the old blocks of those that the stroke changed. With "blocks", they are the clay at the start of the stroke. tool_: the shape of the stroke
    Tints tint_base_;                                                       // The same for the paint
    Blocks moved_;                                                          // The old blocks since the last call of follow()
    using Cover = std::array<uint8_t, kTint * kTint * kTint>; std::unordered_map<Key, Cover, KeyHash> cover_;
    size_t tool_surface_ = 0;                                               // Blocks of tool_ that use memory
    std::unordered_set<Key, KeyHash> dirty_;                                // Blocks that changed
    bool all_dirty_ = true;
    size_t triangles_ = 0, surface_ = 0;
    std::unordered_map<Key, Group, KeyHash> groups_;
    Counts counts_;
    std::unordered_map<Key, BlockMesh, KeyHash> cache_;                     // The last blocks of level 0, because the next movement of the brush changes only some of them
    Blocks far_;                                                            // The clay with each fourth value, for levels 3 and 4
    std::unordered_set<Key, KeyHash> far_dirty_;
    std::unordered_map<Key, std::vector<uint8_t>, KeyHash> packs_;          // Compressed file data. Each part has 16 x 16 x 16 blocks.
    std::unordered_set<Key, KeyHash> unsaved_;
};
Rgba plain(const float c[4]);               // From color x opacity
// The file data as text, because the part file is a text.
void writeBase64(const std::vector<uint8_t>& data, const std::string& path);
std::vector<uint8_t> readBase64(const std::string& path);
// The triangles of a closed mesh as distances. A point is inside if two of three test lines agree, so a small hole in the mesh does no damage.
class Voxels {
public:
    Voxels(const std::vector<V3>& corners_in_grid, bool overlap = false);   // overlap: parts of the mesh can be in each other. The corners must then be counterclockwise from outside.
    void block(Key key, float* out) const;                                  // All distances of one block, up to kBand
    V3 lo, hi;
private:
    struct Tri { V3 a, b, c; };
    std::vector<Tri> tris_;
    std::unordered_map<Key, std::vector<uint32_t>, KeyHash> near_;           // The triangles near each block
    struct Hit { float at; int way; };                                       // way: into the mesh (-1) or out of it
    bool overlap_;
    struct Lines { int u0 = 0, v0 = 0, nu = 0, nv = 0; std::vector<uint32_t> first; std::vector<Hit> hits; }; Lines lines_[3];   // The points of line i are hits[first[i]] to hits[first[i + 1]].
};
}
