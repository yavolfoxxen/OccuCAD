// SPDX-License-Identifier: LGPL-2.1-or-later
// After a fillet or a chamfer that does not work: the largest size that works, for the text of the error.
#include "kernel.h"
#include "stop.h"
#include <chrono>
#include <cmath>
namespace vrcad {
// Makes the interval between a size that works and a size that does not work smaller. A change of the part stops the search.
// Gives a round number that works, or 0. "seconds" limits only the start of each try.
double largestSize(double size, double seconds, const std::function<void(double)>& make) {
    const auto start = std::chrono::steady_clock::now();
    auto stopped = [] { Stop* q = stopNow(); return q && q->ask(); };
    auto works = [&](double r) { try { make(r); return !stopped(); } catch (const KernelError&) { return false; } };
    auto late = [&] { return stopped() || std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() > seconds; };
    auto round = [](double r) { const double step = r >= 10 ? 0.5 : r >= 1 ? 0.1 : 0.01; return std::floor(r / step + 1e-6) * step; };
    double good = 0, wrong = size;
    for (int i = 0; i < 14 && !late() && round(wrong * 0.999999) > round(good) + 1e-9 && wrong > 0.02; ++i) {
        double r = round(good > 0 ? (good + wrong) / 2 : wrong / 2); if (r <= good + 1e-9) r = round(wrong * 0.999999); if (r <= good + 1e-9) break;
        if (works(r)) good = r; else wrong = r;
    }
    return stopped() ? 0 : good;
}
}
