// SPDX-License-Identifier: LGPL-2.1-or-later
// The points of one scan, the selection, the filters and the list of undo steps. This file does not use Godot.
// All sizes are in millimetres. Positions are relative to `origin`.
#pragma once
#include "geom.h"
#include "parallel.h"
#include "surface.h"
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>
namespace occucloud {
enum : uint8_t { kSelected = 1, kDeleted = 2 };          // Bits of the state of a point.
enum : uint8_t { kStateChanged = 1, kShapeChanged = 2 };  // What the display must do for a block.
enum class Mode { Add, Remove, Replace };

struct Color { uint8_t r = 190, g = 190, b = 190; };
struct Block { uint32_t first = 0, count = 0; V3 lo, hi; };

struct LoadOptions {
    std::string unit = "auto";     // auto, mm, cm, m, in, ft, usft
    size_t max_points = 5000000;   // A larger file is thinned.
    bool has_origin = false;       // Use this origin. Without it, the load selects one, and it can be different for the same points in a different sequence.
    D3 origin;                     // In millimetres
    bool has_area = false;         // Read only the points in this box. The numbers are the coordinates in the file.
    D3 area_lo, area_hi;
};
struct LoadInfo {
    std::string format, unit;
    bool unit_known = false;       // false: the file does not tell its unit. The app must ask the user.
    size_t in_file = 0, step = 1;  // The app keeps one point in `step` points.
    std::string note;
    bool area = false;             // The app read only one area of the file.
};
// The box around each part of a LAS or LAZ file. The first load writes it. Then the app reads one area without the other parts.
struct FileIndex {
    std::string path;
    int64_t bytes = 0, time = 0;
    std::vector<std::array<int32_t, 4>> boxes;   // The smallest x and y, then the largest x and y, as in the file
};
struct FitResult {
    std::string shape;
    D3 point, dir;                 // Plane: a point and the normal. Cylinder: a point on the axis and the direction. Sphere: the centre.
    double radius = 0, rms = 0, length = 0;
    size_t used = 0, given = 0;
};
struct Comparison {                // Distances to a solid. More than 0: outside.
    size_t count = 0;
    double outside = 0, inside = 0; // The largest and the smallest distance, and their positions
    D3 outside_at, inside_at;
    double usual = 0, mean = 0;    // The median of the absolute distances, and the mean of the distances
    double range = 1;              // The distance with the full color
};
struct FlatFit {
    std::string shape;             // line, circle or arc
    D3 a, b, center;               // The two ends. An arc goes counterclockwise from a to b.
    double radius = 0, start = 0, span = 0, rms = 0;   // Angles in radians
    size_t used = 0;
};
// Finds a shape in points on a plane (z is 0), near the position (x, y). `reach` is the largest distance from the position to the shape.
bool fitFlat(const std::vector<V3>& points, double x, double y, double reach, const std::string& shape, double spacing, FlatFit& out);
struct Tree;  // Search structure for near points.

class Cloud {
public:
    Cloud();
    ~Cloud();

    // Files
    LoadInfo load(const std::string& path, const LoadOptions& o, Task& t);
    // Reads all points of the file in this box of the scan. `path` is the open file. In a lidar file, the height of the box has no effect.
    LoadInfo loadArea(const std::string& path, D3 lo, D3 hi, size_t max_points, Task& t);
    void save(const std::string& path, Task& t);                          // PLY, XYZ or PCD, from the extension.
    static const std::vector<std::string>& extensions();
    void set(std::vector<V3> pos, std::vector<Color> rgb, Task& t);        // For the tests and for artificial data.

    // Selection. Points that the cut plane hides do not change.
    void sphere(D3 a, D3 b, double radius, Mode m);                       // A sphere that moves from a to b.
    void box(const Affine& to_box, D3 half, Mode m);                      // Points with |to_box(p)| <= half.
    void half(D3 point, D3 normal, Mode m);                               // Points on the side of the normal.
    void classes(const std::vector<int>& list, Mode m);                   // Classes of a lidar survey.
    void grow(D3 seed, double distance, Mode m, Task& t);                 // All points that touch the point at the seed.
    void invert();
    void clearSelection();
    void clip(bool on, D3 point = {}, D3 normal = {});                    // The side of the normal is hidden.
    bool clipped() const { return clip_; }
    D3 clipPoint() const { return clip_p_; }
    D3 clipNormal() const { return clip_n_; }

    // Changes
    size_t erase();                                                       // Deletes the selected points.
    size_t keep();                                                        // Deletes all other visible points.
    void transform(const Affine& a);                                      // Turn, movement and equal scale.
    void setUnit(const std::string& unit);                                // The numbers of the file stay. The size changes.
    size_t downsample(double cell, Task& t);                              // Keeps one point in each cube.
    void smooth(double radius, Task& t);
    FitResult level(Task& t, const D3* at = nullptr);                                   // Turns the scan. The plane of the selection becomes Z = 0.
    FitResult front(Task& t, const D3* at = nullptr);                                   // Turns the scan around Z. The flat surface then points to -Y, the front.

    // Filters. Each one selects the points that it finds, and gives their number.
    size_t markOutliers(int k, double n, Mode m, Task& t);
    size_t markSmallGroups(double cell, size_t min_points, Mode m, Task& t);
    size_t markPlane(double tolerance, Mode m, Task& t, FitResult* plane = nullptr);
    size_t markClean(Task& t);                                            // Small groups, then outliers.

    // Measurement
    FitResult fit(const std::string& shape, double tolerance, Task& t) const;
    FitResult fitAt(const std::string& shape, D3 seed, double tolerance, Task& t) const;   // The shape that contains the point at the seed, and the points that touch.
    Skin surface(const SurfaceOptions& o, Task& t) const;                // A closed surface through all visible points. The selection has no effect, because it often contains bad points.
    std::vector<V3> slice(D3 point, D3 normal, double thickness, size_t max_points) const;
    // Three corners for each triangle, counterclockwise from outside. The display shows the distances as colors until the points move.
    Comparison compare(const std::vector<V3>& triangles, Task& t, double range = 0);   // Range 0: automatic
    void compareRange(double range);                                      // The distance with the full color
    void compareOff();
    bool compared() const { return !away_.empty(); }
    double compareRange() const { return range_; }
    Color shown(size_t i) const;                                          // The color on the display
    bool pick(D3 from, D3 dir, double angle, D3& hit) const;              // Nearest point in a narrow cone.

    // Undo. All changes between begin() and end() are one step.
    void begin();
    void end();
    bool canUndo() const { return at_ > 0; }
    bool canRedo() const { return at_ < steps_.size(); }
    bool undo();
    bool redo();

    // Data for the display
    size_t size() const { return pos.size(); }
    size_t alive() const { return alive_; }
    size_t selected() const { return selected_; }
    double spacing() const { return spacing_; }                           // Usual distance between points on the surface.
    void bounds(D3& lo, D3& hi, bool chosen = false) const;               // Visible points, or only the selected points.
    std::map<int, size_t> classCounts() const;
    void shade(Task& t);                                                  // Gives colors from the direction of the surface.
    std::vector<V3> pos;
    std::vector<Color> rgb;
    std::vector<uint8_t> state, cls;                                      // cls is empty if the file has no classes.
    std::vector<Block> blocks;
    std::vector<uint8_t> dirty;                                           // For each block. The display clears it.
    bool has_color = false;
    D3 origin;
    LoadInfo info;
    size_t undo_limit = 200u << 20;                                       // Bytes

private:
    struct Flip { uint8_t bits; bool dense; size_t count; std::vector<uint32_t> data; };
    struct Step {
        std::vector<Flip> flips;
        std::vector<uint32_t> moved; std::vector<V3> old_pos;
        bool turned = false; Affine back; D3 old_origin; std::string old_unit;
        double old_spacing = 0;       // The distance between points on the other side of the step. 0: not known.
        size_t bytes() const;
    };
    void build(std::vector<uint8_t>* raw_state, Task& t);                 // Makes the blocks after a load.
    void change(std::vector<uint32_t> list, uint8_t bits);                // Changes bits and writes the undo step.
    void apply(const std::vector<uint32_t>& list, uint8_t bits);
    void swapStep(Step& s);
    double sideOf(const FitResult& f) const;                              // More than 0: more points are on the side of the direction.
    void push(Step s);
    void place(const Affine& a);
    void boxes(size_t block);
    bool hidden(const V3& p) const;
    template <class Test, class Near> void select(Mode m, Near near, Test test);
    void selectList(const std::vector<uint8_t>& found, Mode m);
    std::vector<uint32_t> living() const;
    void removeHidden(std::vector<uint32_t>& list) const;
    void clearEditedSelection();                                          // Keeps the selection of hidden points.
    const Tree& tree(Task& t) const;
    FitResult fitList(const std::vector<uint32_t>& ids, const std::string& shape, double tolerance, Task& t, const D3* seed, const FitResult* start) const;
    void estimateSpacing();
    void recolor();
    std::vector<uint32_t> chosen() const;                                 // Selected points, or all if none is selected.

    size_t alive_ = 0, selected_ = 0, at_ = 0;
    double spacing_ = 1, range_ = 1;
    Affine to_file_;                                                      // From a position in the scan to the coordinates in the file
    FileIndex index_;
    std::vector<float> away_;                                             // The distance of each point to the solid, or empty
    bool clip_ = false; D3 clip_p_, clip_n_;
    std::deque<Step> steps_;
    int depth_ = 0; Step open_;
    mutable std::unique_ptr<Tree> tree_;
};
}
