// SPDX-License-Identifier: LGPL-2.1-or-later
// The class that Godot uses. It has the commands of docs/PHOTOS.md. It keeps one photo and the edges in it.
// One thread does the slow commands. Thus the display never waits.
#pragma once
#include "../src/photo.h"
#include <condition_variable>
#include <deque>
#include <functional>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <memory>
#include <mutex>
#include <thread>
namespace godot {
class VrPhoto : public RefCounted {
    GDCLASS(VrPhoto, RefCounted)
public:
    VrPhoto();
    ~VrPhoto();
    Dictionary exec(const Dictionary& cmd);            // Starts a command. poll() gives its result.
    Array poll();                                      // The results since the last call: [name, result]
    void wait();                                       // Until all commands are complete. For tests
    bool is_busy();
    // These functions use the last edges. They need less than 1 ms.
    Array snaps(Vector2 at, double radius) const;
    Dictionary curve(int number) const;
    PackedInt32Array outline(int number) const;
    int count() const { return edges_ ? int(edges_->size()) : 0; }
    double focal(const PackedByteArray& file) const;   // Millimetres on a film of 35 mm, or 0
    int direction(const PackedByteArray& file) const;
protected:
    static void _bind_methods();
private:
    using Curves = std::shared_ptr<const std::vector<occuphoto::Curve>>;
    struct Done { String name; Dictionary result; Curves edges; int photo = 0; };
    using Job = std::function<void(Done&)>;
    struct Item { String name; Job job; int photo = 0; };
    void loop();
    Dictionary add(const String& name, Job job);
    // Only the thread uses these two after the start of a command.
    occuphoto::Photo photo_; occuphoto::Gray gray_;
    Curves found_;                                     // The edges of the thread, with the normal detail
    Curves edges_;                                     // The edges of the main thread
    int number_ = 0;                                   // Of the photo. The result for an old photo is not useful.
    std::mutex m_; std::condition_variable wake_, idle_; std::deque<Item> items_; std::deque<Done> done_; bool quit_ = false, busy_ = false; occuphoto::Stop stop_{false};
    std::thread thread_;
};
}
