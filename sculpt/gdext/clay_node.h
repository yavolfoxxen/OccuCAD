// SPDX-License-Identifier: LGPL-2.1-or-later
// The class that Godot uses. It has the commands of docs/SCULPTING.md and shows the clay.
// One thread changes the clay. The main thread only gives it commands and gets the new triangles. Thus the display never waits.
#pragma once
#include "../src/clay.h"
#include <condition_variable>
#include <deque>
#include <godot_cpp/classes/material.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/variant/dictionary.hpp>
namespace godot {
class VrClay : public Node3D {
    GDCLASS(VrClay, Node3D)
public:
    VrClay();
    ~VrClay();
    Dictionary exec(const Dictionary& cmd);
    Dictionary get_state();
    void set_material(const Ref<Material>& m);
    Ref<Material> get_material() const { return material_; }
    int64_t look(const Vector3& eye, const Vector3& forward, int64_t most);   // Selects the triangles for the display. The display must not get more than it can draw.
    void wait();                        // Until all commands are complete. For tests, and before the app saves the part.
    void _notification(int what);
protected:
    static void _bind_methods();
private:
    using Job = std::function<Dictionary(occuclay::Clay&)>;
    struct Item { String name; Job job; bool stroke = false; std::vector<occuclay::Pose> poses; };   // stroke: positions of the brush. More positions can come until the thread takes the item.
    struct Facts { bool can_undo = false, can_redo = false, empty = true, drawing = false; float step = 1, touch = 1e9f; size_t triangles = 0; occuclay::V3 lo, hi; bool whole = false; uint64_t version = 0; occuclay::Hollow hollow; bool mask = false; };
    struct View { RID mesh[occuclay::kLevels], instance; occuclay::V3 lo, hi; size_t triangles[occuclay::kLevels] = {}; int level = 0; };
    Dictionary run(const Dictionary& cmd);
    Dictionary add(const String& name, Job job);
    void loop();
    void poll();
    void show(const occuclay::Piece& p);
    void clear_views();
    void remove(View& v);
    Facts facts() const;                // Only on the thread of the clay
    occuclay::Clay clay_;
    uint64_t version_ = 0;              // Goes up with each change of the clay
    // Shared data
    std::mutex m_;
    std::condition_variable wake_, idle_;
    std::deque<Item> items_;
    std::string running_;
    bool stop_ = false, busy_ = false;
    bool look_ = false, looking_ = false, hit_ = false;      // The line of the pointer that the thread must follow, and the surface that it found
    occuclay::V3 from_, to_, hit_at_, hit_normal_;
    std::unordered_map<occuclay::Key, occuclay::Piece, occuclay::KeyHash> pieces_;
    std::deque<std::pair<String, Dictionary>> results_;
    Facts facts_;
    // Main thread
    std::unordered_map<occuclay::Key, View, occuclay::KeyHash> views_;
    Ref<Material> material_;
    std::thread thread_;
};
}
