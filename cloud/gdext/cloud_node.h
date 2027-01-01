// SPDX-License-Identifier: LGPL-2.1-or-later
// The class that Godot uses. It has the commands of docs/POINT_CLOUDS.md and shows the points.
#pragma once
#include "../src/cloud.h"
#include <functional>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/shader.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <thread>
namespace godot {
class VrCloud : public Node3D {
    GDCLASS(VrCloud, Node3D)
public:
    VrCloud();
    ~VrCloud();
    Dictionary exec(const Dictionary& cmd);
    Dictionary get_state() const;
    PackedStringArray get_extensions() const;
    // Display
    void set_shader(const Ref<Shader>& s);
    Ref<Shader> get_shader() const { return shader_; }
    void set_budget(int n);
    int get_budget() const { return int(budget_); }
    void set_point_scale(double k);
    double get_point_scale() const { return scale_; }
    void set_param(const StringName& name, const Variant& value);                 // A uniform of the shader, for all levels
    void set_brush(const Vector3& centre, double radius, const Color& color);   // Radius 0: no sphere
    int get_drawn() const { return int(drawn_); }
    bool is_display_ready() const { return next_ >= views_.size(); }
    void _notification(int what);
protected:
    static void _bind_methods();
private:
    struct Level { RID mesh, instance; uint32_t first = 0, count = 0; bool on = false, stale = false; };
    struct View { std::vector<uint32_t> shown; std::vector<Level> levels; AABB box; size_t dead = 0; int now = -1; };
    using Job = std::function<Dictionary(occucloud::Cloud&, occucloud::Task&)>;
    Dictionary run(const Dictionary& cmd);
    Dictionary start(const String& name, Job job);
    void finish();
    void poll();
    void clear_view(View& v);
    void clear_display();
    void restart_display();
    void build_view(size_t block);
    PackedByteArray colors(const View& v, const Level& l) const;
    void flush();
    void choose();
    void uniforms();
    occucloud::Cloud cloud_;
    occucloud::Task task_;
    std::thread worker_;
    std::atomic<bool> done_{false};
    bool busy_ = false, changed_ = false;
    String job_name_, path_;
    Dictionary result_;
    PackedVector3Array faces_;          // The triangles of the last surface, three corners for each one, counterclockwise from outside
    std::string error_;
    float told_ = -1;
    Ref<Shader> shader_;
    std::vector<RID> materials_;        // One for each level, because the points of a thin level must be larger.
    std::vector<View> views_;
    size_t next_ = 0;                   // Next block to build
    size_t budget_ = 500000, built_alive_ = 0, drawn_ = 0;
    double scale_ = 1, first_part_ = 1;
    Vector3 brush_; double brush_r_ = 0; Color brush_color_;
    Dictionary params_;
};
}
