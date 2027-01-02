// SPDX-License-Identifier: LGPL-2.1-or-later
// The final combination: joins, cuts and intersects the triangles of solids and clay. The result keeps the edges of the solids.
#pragma once
#include "clay.h"
namespace occuclay {
struct Part { int id = 0; bool solid = true; Join how = Join::Add; bool separate = false; Mesh mesh; };   // "how" and "separate" are only for clay.
struct Object { std::vector<int> parts; bool changed = false; Mesh mesh; };   // parts: the ids, the first one gives the name. changed: it is not equal to one part. Then it has a mesh.
struct Combination { std::vector<Object> objects; std::vector<int> unused; };   // unused: clay that must cut or intersect, but touches no solid
// Clay has an effect only on the objects that it touches. The sequence of the parts is the sequence of the operations.
Combination combine(const std::vector<Part>& parts, const std::atomic<bool>& stop, std::atomic<float>& progress);
Mesh readPly(const std::string& path);                       // Only the binary files of this app
void writePly(const Mesh& m, const std::string& path);         // With colors, if the mesh has them. The core reads "bare" too.
void mixTint(Mesh& m, const Rgba& base);                     // Places without paint get this color.
void sharpNormals(Mesh& m, float degrees);                   // For the display: normals that are smooth only below this angle. Each triangle then has its own corners.
}
