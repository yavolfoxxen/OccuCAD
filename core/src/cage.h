// SPDX-License-Identifier: LGPL-2.1-or-later
// The data of a mesh that the user edits (feature "mesh"). The library in mesh/ has the tools.
#pragma once
#include "kernel.h"
#include "mesh.h"
#include "nlohmann/json.hpp"
#include <memory>
namespace vrcad {
struct Cage { occumesh::Mesh mesh; int id; };                      // id: a different number for each change. It does not change after it is made.
std::shared_ptr<const Cage> cageFrom(const nlohmann::json& j);     // Fields: points, sizes, corners, sharp. Examines all numbers.
nlohmann::json readCage(const std::string& path, double scale, size_t most);   // A file with triangles, also if it is damaged. The same fields, and "triangles" and "fewer".
nlohmann::json cageJson(const Cage& c, bool flat);                 // flat: x, y and z without an array for each point. The file uses it.
TopoDS_Shape cageSolid(const Cage& c, int smooth);                 // The error tells what is not correct in the mesh.
}
