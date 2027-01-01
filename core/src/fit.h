// SPDX-License-Identifier: LGPL-2.1-or-later
// "Examine fit": finds where solids overlap, and where the gap between them is too small. It uses its own thread and does not change the part.
#pragma once
#include "kernel.h"
#include <atomic>
#include <memory>
#include <mutex>
#include <thread>
namespace vrcad {
bool insideMesh(const Mesh& m, Vec3 p);   // The mesh must be closed and have its tree.
double meshDistance(const Mesh& m, Vec3 p, double limit);   // The distance from a point to the surface, or "limit" if it is larger
struct FitPart { int body = 0; TopoDS_Shape shape; };
struct FitPair {
    int a = 0, b = 0; enum Kind { Overlap, Gap, Unknown } kind = Overlap;
    double volume = 0, gap = 0;       // mm³ of the overlap; the smallest distance in mm
    Vec3 at;                          // a point in the overlap, or in the smallest gap
    std::vector<float> tri;           // x y z of each corner: the surface of the overlap, or the parts of the faces that are too near
};
struct FitState { bool running = false; int done = 0, total = 0; std::vector<FitPair> pairs; };
class FitCheck {
    struct Job { std::atomic<bool> stop{false}; std::mutex m; FitState s; std::thread run; };
    std::unique_ptr<Job> job_; std::vector<std::unique_ptr<Job>> old_;   // old_: stopped jobs that must complete a step first
    static void work(Job& j, std::vector<FitPart> parts, double gap);
public:
    ~FitCheck();
    void start(std::vector<FitPart> parts, double gap);   // gap: the smallest permitted gap in mm. 0: only the overlaps.
    void stop();                                          // Keeps the results until now.
    void clear();                                         // Does not wait for the thread.
    FitState state(bool triangles = false) const;
    std::vector<float> triangles(int pair) const;
};
}
