// SPDX-License-Identifier: LGPL-2.1-or-later
// Measures in photos: the marks of a ruler, a sheet of paper, the perspective, and the edges. It does not use Godot or a different library.
// Positions are in pixels. X points to the right and Y points down. The top left corner of the picture is (0, 0), and the centre of its first pixel is (0.5, 0.5).
#pragma once
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <vector>
namespace occuphoto {
struct Error : std::runtime_error { using std::runtime_error::runtime_error; };
struct Stopped : Error { Stopped() : Error("Stopped.") {} };

struct P2 { double x = 0, y = 0; };
inline P2 operator+(P2 a, P2 b) { return {a.x + b.x, a.y + b.y}; }
inline P2 operator-(P2 a, P2 b) { return {a.x - b.x, a.y - b.y}; }
inline P2 operator*(P2 a, double k) { return {a.x * k, a.y * k}; }
inline double dot(P2 a, P2 b) { return a.x * b.x + a.y * b.y; }
inline double cross(P2 a, P2 b) { return a.x * b.y - a.y * b.x; }
inline double length(P2 a) { return std::hypot(a.x, a.y); }
inline P2 unit(P2 a) { const double l = length(a); return l > 0 ? a * (1 / l) : P2{1, 0}; }
inline P2 side(P2 a) { return {-a.y, a.x}; }

// Four bytes for each pixel: red, green, blue, alpha
struct Photo { int w = 0, h = 0; std::vector<uint8_t> rgba; };
// The brightness, 0 to 255
struct Gray {
    int w = 0, h = 0; std::vector<float> v;
    float at(int x, int y) const { return v[size_t(y) * size_t(w) + size_t(x)]; }
    float sample(P2 p) const;              // Between the pixels. Outside of the picture, it gives the nearest pixel.
    bool inside(P2 p) const { return p.x >= 0 && p.y >= 0 && p.x <= w && p.y <= h; }
};
Gray gray(const Photo& p);
Gray blur(const Gray& g, double sigma);
Gray half(const Gray& g);                  // The half size

using Stop = std::atomic<bool>;

// --- Edges ---
struct Curve {
    enum Type { Line, Arc, Circle } type = Line;
    P2 a, b;                               // The two ends. For an arc, the direction from a to b is the direction in which the angle of the picture becomes larger.
    P2 center; double radius = 0;
    double size() const;                   // The length
    double sweep() const;                  // Of an arc, 0 to 2 pi
    P2 middle() const;
    P2 nearest(P2 p) const;
    double distance(P2 p) const { return length(nearest(p) - p); }
};
struct EdgeOptions {
    double detail = 0.5;                   // 0: only strong edges. 1: also weak edges
    double smallest = 0;                   // The shortest curve. 0: 1 % of the longer side
    size_t most = 2000;                    // If there are more curves, only the longest ones
};
std::vector<Curve> edges(const Gray& g, const EdgeOptions& o = {}, const Stop* stop = nullptr);

// All curves that are connected to this one at their ends
std::vector<int> outline(const std::vector<Curve>& c, int first);

struct Snap { enum Kind { End = 1, Middle = 2, Center = 4, On = 128 } kind = End; P2 p; int curve = -1; };
// The places near p on the curves. The best one is first: ends, centres, middles, and then the nearest place on a curve.
std::vector<Snap> snaps(const std::vector<Curve>& c, P2 p, double radius);

// A closed line of points becomes the smallest number of lines and arcs. Each curve ends exactly where the next one starts. noise: the usual distance of a point from the shape
std::vector<Curve> shapeOf(std::vector<P2> closed, double noise);

// --- A part on a background ---
struct Part {
    std::vector<Curve> outline;            // Closed, and without the holes
    std::vector<Curve> circles;            // Inside the outline, the largest one first
    std::vector<P2> line;                  // The points of the outline before the curves
};
// a, b: two opposite corners of a rough frame around the part. It uses the colors, so the part must have a different color than the area around the frame.
Part partOf(const Photo& p, P2 a, P2 b, const Stop* stop = nullptr);

// --- Ruler ---
struct Ruler {
    P2 a, b;                               // The first and the last mark
    int count = 0;                         // The number of spaces between a and b
    double step = 0;                       // The proposed distance between two marks in mm. 0: not known
    double sure = 0;                       // 0 to 1: how well the lengths of the marks agree with the step
    double stretch = 1;                    // The largest space divided by the smallest one. 1: the camera is straight above the ruler.
    double pixels = 0;                     // The middle distance between two marks
    double bend = 0;                       // The perspective along the row. 0: all spaces are equal
    P2 ta, tb;                             // The direction of the marks at a and at b, from the line where they start
    int zero = 0, period = 1;              // The longest marks are at zero, zero + period and so on.
    struct Place { int n; P2 p; }; std::vector<Place> places;   // All marks that agree, with their numbers
    P2 at(double n) const { const double t = n / count; return a + (b - a) * (t * (1 + bend) / (1 + bend * t)); }   // The position of a mark
    double number(P2 p) const { const P2 d = b - a; const double t = dot(p - a, d) / dot(d, d); return count * t / (1 + bend * (1 - t)); }   // The opposite
};
std::vector<Ruler> rulers(const Gray& g, const Stop* stop = nullptr);   // The best one is first.

// --- Perspective ---
struct Matrix { std::array<double, 9> m{1, 0, 0, 0, 1, 0, 0, 0, 1}; P2 operator()(P2 p) const; double depth(P2 p) const { return m[6] * p.x + m[7] * p.y + m[8]; } };
Matrix inverse(const Matrix& a);
Matrix fromFour(const std::array<P2, 4>& from, const std::array<P2, 4>& to);
// A rectangle between two rows of marks of the same ruler. It gives the perspective without a sheet. focal: in pixels, or 0 for a usual telephone
struct Frame { bool found = false; std::array<P2, 4> corners; P2 size; double tilt = 0, wrong = 0; int row = 0, other = 0; };   // size in mm, tilt of the camera in radians, wrong: the middle error of the marks in pixels
Frame frameOf(const std::vector<Ruler>& r, int w, int h, double focal = 0);
// The corners of sheets of paper or of other rectangles. The best one is first. The sequence of the corners is clockwise on the picture.
std::vector<std::array<P2, 4>> sheets(const std::vector<Curve>& c, int w, int h);
// Moves each corner to the exact corner of the two edges near it, if there is one.
std::array<P2, 4> refine(const std::array<P2, 4>& corners, const std::vector<Curve>& c, double radius);

struct Camera { bool known = false; double x = 0, y = 0, distance = 0, focal = 0; };   // Above the plane, in mm. focal: in pixels
// "plane" changes millimetres on the plane (Y points down) to pixels. focal: from the file of the photo, or 0
Camera camera(const Matrix& plane, int w, int h, double focal = 0);

struct Flat {
    Photo photo;
    double left = 0, top = 0, width = 0, height = 0;   // The position on the plane in mm. The first corner of the sheet is (0, 0). Y points down.
    Camera camera;                         // The same coordinates
};
// Shows the plane of the sheet from above. size: the lengths of the side from corner 0 to 1, and from corner 1 to 2
Flat flatten(const Photo& p, const std::array<P2, 4>& corners, P2 size, double focal = 0, int most = 2048, const Stop* stop = nullptr);
// True if the longer side of a sheet is from corner 0 to 1
bool lies(const std::array<P2, 4>& corners, double ratio, int w, int h, double focal = 0);

// The focal length in the data of a JPG file, as millimetres on a film of 35 mm. 0: not known
double focalOf(const uint8_t* file, size_t size);
// How the camera stored the picture, 1 to 8. 1: not turned. 3: turn it by 180 degrees. 6: turn it clockwise by 90 degrees. 8: counterclockwise
int directionOf(const uint8_t* file, size_t size);
inline double focalPixels(double film, int w, int h) { return film * std::hypot(w, h) / 43.267; }
}
