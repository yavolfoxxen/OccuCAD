// SPDX-License-Identifier: LGPL-2.1-or-later
// The Godot node "VrCad". See docs/INTERFACE.md.
#pragma once
#include "session.h"
#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/classes/node.hpp>
namespace godot {
class VrCad : public Node {
    GDCLASS(VrCad, Node)
    std::unique_ptr<vrcad::Session> session_ = std::make_unique<vrcad::Session>();
    uint64_t shown_ = 0;
    bool dirty_ = true;
    std::map<int, std::shared_ptr<const vrcad::Mesh>> known_;   // This keeps the meshes, so a new mesh cannot get the same address.
    // The last result of get_state(). It stays correct until a command or a new solid changes the document.
    Dictionary state_;
    bool stale_ = true;
    uint64_t state_serial_ = 0;
    std::map<int, std::pair<vrcad::SketchShown, Dictionary>> sketches_;
protected:
    static void _bind_methods();
public:
    void _process(double delta) override;
    void _ready() override { set_process(true); }
    Dictionary exec(const Dictionary& cmd);
    Dictionary get_state();
    Ref<ArrayMesh> body_mesh(int body);
    Ref<ArrayMesh> body_edges(int body);
    Dictionary support_faces(int body, int face, double limit);
    Ref<ArrayMesh> bodies_edges(const PackedInt32Array& bodies);
    PackedVector3Array edge_points(int body, int edge);
    int pick_face(int body, int triangle) { return session_->pickFace(body, triangle); }
    PackedVector3Array face_triangles(int body, int face);
    PackedVector3Array fit_triangles(int pair);
    PackedVector3Array touch_triangles();
    Ref<ArrayMesh> plate_mesh(int object);
    PackedVector3Array thin_triangles(int object);
    double calculating();
    Dictionary save_status();
    Dictionary pick_ray(int body, const Vector3& from, const Vector3& dir);
    Dictionary pick_edge_ray(int body, const Vector3& from, const Vector3& dir, double angle);
    int pick_edge(int body, const Vector3& p, double radius) { return session_->pickEdge(body, {p.x, p.y, p.z}, radius); }
};
}
