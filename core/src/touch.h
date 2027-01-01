// SPDX-License-Identifier: LGPL-2.1-or-later
// Finds where moving solids go into each other. It uses the triangles of the display and its own thread, so the picture does not stop.
#pragma once
#include "kernel.h"
#include <condition_variable>
#include <gp_Trsf.hxx>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
namespace vrcad {
struct TouchPart { int body = 0; std::shared_ptr<const Mesh> mesh; gp_Trsf pose; };
struct TouchResult { int serial = 0; bool running = false; std::vector<std::pair<int, int>> pairs; std::vector<float> tri; };   // tri: x y z of each corner, at the moved position
// The parts of the faces of two solids that are in the other solid. A depth of less than 0.05 mm does not count, because the triangles are not exact.
void touchOf(const TouchPart& a, const TouchPart& b, TouchResult& out, const std::atomic<bool>& stop);
class TouchCheck {
    std::thread run_; mutable std::mutex m_; std::condition_variable cv_; std::optional<std::vector<TouchPart>> next_; TouchResult r_; bool end_ = false; std::atomic<bool> stop_{false};
    void loop();
public:
    ~TouchCheck();
    void move(std::vector<TouchPart> parts);   // The thread completes its step first, and then takes the newest positions.
    void clear();
    TouchResult result(bool triangles) const;
};
}
