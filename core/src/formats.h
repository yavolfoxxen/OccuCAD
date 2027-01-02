// SPDX-License-Identifier: LGPL-2.1-or-later
// Reads and writes files of other programs. All functions throw KernelError.
#pragma once
#include "kernel.h"
#include <map>
#include <mutex>
namespace vrcad {
using Named = std::vector<std::pair<std::string, TopoDS_Shape>>;
using Colors = std::vector<std::string>;                          // "#rrggbb" or "" for each solid of a Named. It can be empty.
std::string escaped(const std::string& s, bool json = false);     // A name for an XML or a JSON file
std::string extensionOf(const std::string& path);                 // Lower case, without the dot
bool canImport(const std::string& extension);                     // True if this build can make solids from such a file
std::string readFile(const std::string& path);
void writeFile(const std::string& path, const std::string& data);
// Makes solids from a file. The extension of the path tells the format.
TopoDS_Shape readSolids(const std::string& path);
// Writes "stl", "step", "iges", "brep", "3mf", "obj", "ply" or "glb".
struct NamedMesh { std::string name, color; TriMesh mesh; };       // A sculpture. Its triangles must share their corners.
void writeSolids(const Named& bodies, const std::string& format, const std::string& path, const Colors& colors = {}, const std::vector<NamedMesh>& meshes = {});   // meshes: only for triangle formats
std::vector<TriMesh> readMesh(const std::string& data, const std::string& format);   // "stl", "obj", "ply" or "3mf"
TopoDS_Shape meshSolid(const TriMesh& m);                         // The mesh must be closed.
std::map<std::string, std::string> readZip(const std::string& data);
std::array<uint8_t, 3> rgbOf(const std::string& color);          // "#rrggbb", or the usual gray for ""
TriMesh ownColors(const TriMesh& m, const std::string& color);   // Each point has one color, so a point at the border of the paint is there two times. color: of the triangles without paint
std::string paintedTriangles(const TriMesh& m, int group, std::string& colors);   // For a 3MF file. colors: the list with the number "group"
void writeMesh(const Named& bodies, const std::string& format, const std::string& path, const Colors& colors = {}, const std::vector<NamedMesh>& meshes = {});
bool write3mf(const Named& s, const std::string& path, double deflection, const Colors& colors = {}, const std::vector<NamedMesh>& meshes = {});   // colors: "#rrggbb" or "" for each solid
bool writeStl(const TopoDS_Shape& s, const std::string& path, double deflection, const std::vector<NamedMesh>& meshes = {});
void writeDxf(const Sketch& s, const std::string& path);
struct Drawing { std::vector<int> ids; int skipped = 0; };        // skipped: the number of curves that the app cannot read
Drawing readDxf(const std::string& path, Sketch& s);              // Adds the curves to the sketch.
// shape: the closed lines become one object, in the same way as a text. Its center, or the center of the curves, is at the origin.
Drawing readSvg(const std::string& path, Sketch& s, bool shape);

// The solid of an "import" feature. All copies of the document share it. The worker thread reads the file.
TopoDS_Shape placed(const TopoDS_Shape& s, double scale, double rx, double ry, double rz, const gp_Pnt& at);   // Angles in radians. It turns around X, then Y, then Z.
class Imported {
public:
    Imported(std::string path, std::string brep);                 // Give only one of them.
    const TopoDS_Shape& shape();                                  // Reads the file the first time.
    std::string brep();                                           // Text of the solid. Empty if the import did not work.
    const int id;                                                 // Different for each import
private:
    void load();
    std::once_flag once_; std::string path_, text_, error_; TopoDS_Shape shape_;
};
}
