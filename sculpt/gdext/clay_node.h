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
    struct Facts { bool can_undo = false, can_redo = false, empty = true, drawing = false; float step = 1, touch = 1e9f; size_t triangles = 0; occuclay::V3 lo, hi, origin; bool whole = false; uint64_t version = 0; occuclay::Hollow hollow; bool mask = false; };
    struct View { RID mesh, instance; size_t triangles = 0; bool shown = false; int unused = 0; };
    struct Piece { bool gone = false; occuclay::Mesh mesh; };   // gone: remove the area from the display. The thread has no triangles for it now.
    using Views = std::unordered_map<occuclay::Area, View, occuclay::KeyHash>;
    Dictionary run(const Dictionary& cmd);
    Dictionary add(const String& name, Job job);
    void loop();
    void poll();
    void publish(occuclay::Changes c);   // On the thread of the clay: new triangles for the areas that the user sees
    void show(occuclay::Area a, const occuclay::Mesh& m);
    void arrange();                     // Shows the selected areas, or others while these are not ready.
    bool fit();                         // On the thread of the clay
    bool in_need() const;               // m_ must be locked.
    void clear_views(Views& l);
    void remove(View& v);
    Facts facts() const;                // Only on the thread of the clay
    occuclay::Clay clay_;
    uint64_t version_ = 0;              // Goes up with each change of the clay
    // Shared data
    std::mutex m_;
    std::condition_variable wake_, idle_;
    std::deque<Item> items_;
    std::string running_;
    bool stop_ = false, busy_ = false, making_ = false;
    bool look_ = false, looking_ = false, hit_ = false;      // The line of the pointer that the thread must follow, and the surface that it found
    occuclay::V3 from_, to_, hit_at_, hit_normal_;
    std::unordered_map<occuclay::Area, Piece, occuclay::KeyHash> pieces_;    // For the display
    bool reset_ = false;                // The areas before these pieces are not correct now.
    std::vector<occuclay::Area> start_; // The selection after a reset
    std::unordered_map<occuclay::Area, uint32_t, occuclay::KeyHash> counts_;
    std::deque<occuclay::Area> need_;   // The display waits for these areas.
    std::vector<occuclay::Area> free_;  // The display does not need these areas now.
    occuclay::Areas used_;              // The selected areas and the visible ones
    size_t most_ = 250000;
    std::deque<std::pair<String, Dictionary>> results_;
    Facts facts_;
    occuclay::Areas made_;              // Only on the thread of the clay: the areas that the display has
    // Main thread
    Views views_, old_;                 // old_: before a reset. They stay until the new areas are ready.
    occuclay::Counts all_;
    std::vector<occuclay::Area> want_;
    occuclay::Areas empty_;             // Areas without triangles at their level
    occuclay::Look from_grid_;          // The grid of all_
    Ref<Material> material_;
    std::thread thread_;
};
}
