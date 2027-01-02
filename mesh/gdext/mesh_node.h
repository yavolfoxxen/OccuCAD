// SPDX-License-Identifier: LGPL-2.1-or-later
// The class that Godot uses to edit a mesh. It has the commands of docs/MESH_EDITING.md and makes the pictures.
#pragma once
#include "mesh.h"
#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <memory>
namespace godot {
class VrMesh : public RefCounted {
    GDCLASS(VrMesh, RefCounted)
public:
    Dictionary exec(const Dictionary& cmd);
    Dictionary get_state();
    Ref<ArrayMesh> faces_mesh(int smooth, const Color& usual, const Color& selected);   // Triangles with a color for each face
    Ref<ArrayMesh> lines_mesh(const Color& usual, const Color& selected, const Color& open, const Color& sharp);
    Ref<ArrayMesh> points_mesh(const Color& usual, const Color& selected);
protected:
    static void _bind_methods();
private:
    std::vector<char> hiddenPoints() const;             // 1: all faces of the point are hidden
    void showOnly();                                    // Takes hidden elements out of the selection
    void carry(const occumesh::Mesh& was);              // Finds the hidden faces again after a tool changed the numbers
    Dictionary run(const String& cmd, const Dictionary& c);
    occumesh::Edge edge(const Dictionary& c) const;
    occumesh::Mesh mesh_, before_;                      // before_: the mesh at the start of a movement
    occumesh::Selection sel_, keptSel_;
    occumesh::Mesh kept_;                               // The mesh before the preview of a tool
    std::vector<char> hidden_, keptHidden_;             // For each face: 1 if it is hidden. Empty: no hidden face
    std::vector<occumesh::Element> picks_;              // The last two elements that the user selected, for the path between them
    std::unique_ptr<occumesh::Mover> mover_;
    std::vector<occumesh::V> along_;                    // The directions for a movement along the normals
    occumesh::V middle_, normal_;                       // Of the selection, at the start of a movement
    bool checked_ = false, crossing_ = false;
    occumesh::Check check_;
};
}
