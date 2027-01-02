// SPDX-License-Identifier: LGPL-2.1-or-later
// The class that Godot uses for the strength calculation. docs/STRENGTH.md has the commands.
// The calculation has its own thread. Thus the display never waits.
#pragma once
#include "strength.h"
#include <atomic>
#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <mutex>
#include <thread>
namespace godot {
class VrStrength : public RefCounted {
    GDCLASS(VrStrength, RefCounted)
public:
    ~VrStrength();
    Dictionary exec(const Dictionary& cmd);
    Ref<ArrayMesh> mesh();                    // The surface with the last result. CUSTOM0: movement and stress. UV.x: the pull between the layers
protected:
    static void _bind_methods();
private:
    void stop(); void work(occustrength::Input in, int cells, int64_t most, occustrength::V3 up, int threads);
    std::thread thread_; std::atomic<bool> stop_{false}, running_{false}; std::atomic<float> progress_{0};
    std::mutex m_; Dictionary result_; Array arrays_; String error_; double next_ = 0; int grid_ = 0;   // The thread writes these values.
};
}
