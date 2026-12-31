// SPDX-License-Identifier: LGPL-2.1-or-later
// This shim replaces the FreeCAD timer class.
#pragma once
#include <chrono>
namespace Base {
struct TimeElapsed {
    std::chrono::steady_clock::time_point t = std::chrono::steady_clock::now();
    static double diffTimeF(const TimeElapsed& a, const TimeElapsed& b) {
        return std::chrono::duration<double>(b.t - a.t).count();
    }
};
}
