// SPDX-License-Identifier: LGPL-2.1-or-later
// "Thin walls": finds the walls that are too thin for a 3D printer. It uses its own thread and does not change the part.
#pragma once
#include "kernel.h"
#include <atomic>
#include <memory>
#include <mutex>
#include <thread>
namespace vrcad {
struct ThinPart { int id = 0; TopoDS_Shape shape; std::string path; };   // A solid, or a PLY file with the triangles of a sculpture
struct ThinObject {
    int id = 0; bool solid = true;
    enum Kind { Good, Thin, None, Unknown } kind = None;   // None: no two opposite faces. Unknown: the calculation was not possible.
    double wall = 0, area = 0;         // mm: the smallest wall; mm²: the faces that are too near to the opposite side
    Vec3 at, n;                        // a point on the face at the smallest wall, and the direction out of the object
    std::vector<float> tri;            // x y z of each corner: the parts of the faces at the thin walls
};
struct ThinState { bool running = false; double progress = 0; int total = 0; std::vector<ThinObject> objects; };
class ThinCheck {
    struct Job { std::atomic<bool> stop{false}; std::atomic<double> progress{0}; std::mutex m; ThinState s; std::thread run; };
    std::unique_ptr<Job> job_; std::vector<std::unique_ptr<Job>> old_;   // old_: stopped jobs that must complete a step first
    static void work(Job& j, std::vector<ThinPart> parts, double limit);
public:
    ~ThinCheck();
    void start(std::vector<ThinPart> parts, double limit);   // limit: the smallest permitted wall in mm
    void stop();                                             // Keeps the objects until now.
    void clear();                                            // Does not wait for the thread.
    ThinState state() const;                                 // Without the triangles
    std::vector<float> triangles(int object) const;
};
}
