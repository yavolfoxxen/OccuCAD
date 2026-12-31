// SPDX-License-Identifier: LGPL-2.1-or-later
// Receives the points of a file. If there are too many points, it keeps one point in 2, 4, 8 and so on.
#pragma once
#include "cloud.h"
#include <cfloat>
#include <limits>
namespace occucloud {
struct Sink {
    explicit Sink(size_t most) : most_(std::max<size_t>(1000, most)) {}
    std::vector<V3> pos;               // Relative to `first`
    std::vector<Color> rgb;
    std::vector<uint8_t> cls, state;
    D3 first;
    size_t step = 1, seen = 0;
    bool has_first = false;

    void expect(size_t n) {            // The reader knows the number of points before it starts.
        if (n > most_) step = (n + most_ - 1) / most_;
        fixed_ = true;
        pos.reserve(n / step + 1);
    }
    // Gives true if the sink keeps the point. The color and the class must follow immediately.
    bool add(double x, double y, double z) {
        if (seen++ % step || !std::isfinite(x + y + z)) return false;
        if (!has_first) { first = {std::floor(x), std::floor(y), std::floor(z)}; has_first = true; }
        if (pos.size() >= most_ && !fixed_) {
            thin(pos); thin(rgb); thin(cls); thin(state);
            step *= 2;
            if ((seen - 1) % step) return false;
        }
        pos.push_back({float(x - first.x), float(y - first.y), float(z - first.z)});
        return true;
    }
    void color(double r, double g, double b) { rgb.push_back({byte(r), byte(g), byte(b)}); }
    static uint8_t byte(double v) { return uint8_t(v < 0 ? 0 : v > 255 ? 255 : v + 0.5); }
private:
    size_t most_;
    bool fixed_ = false;
    template <class T> static void thin(std::vector<T>& v) {
        for (size_t i = 0; i * 2 < v.size(); ++i) v[i] = v[i * 2];
        v.resize((v.size() + 1) / 2);
    }
};
void readLas(const std::string& path, Sink& s, LoadInfo& info, Task& t);         // las.cpp
void readAlembic(const std::string& path, Sink& s, LoadInfo& info, Task& t);     // alembic.cpp
}
