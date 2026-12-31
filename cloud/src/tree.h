// SPDX-License-Identifier: LGPL-2.1-or-later
// Search structures: a tree for the nearest points (nanoflann), and cubes in a hash table.
#pragma once
#include "geom.h"
#include "parallel.h"
#include "../third_party/nanoflann.hpp"
namespace occucloud {
struct Tree {
    struct Data {
        const std::vector<V3>* pos; std::vector<uint32_t> ids;
        size_t kdtree_get_point_count() const { return ids.size(); }
        float kdtree_get_pt(size_t i, size_t d) const { return (*pos)[ids[i]][int(d)]; }
        template <class B> bool kdtree_get_bbox(B&) const { return false; }
    } data;
    using Index = nanoflann::KDTreeSingleIndexAdaptor<nanoflann::L2_Simple_Adaptor<float, Data>, Data, 3, uint32_t>;
    std::unique_ptr<Index> index;
    Tree(const std::vector<V3>& pos, std::vector<uint32_t> ids, int threads) {
        data.pos = &pos; data.ids = std::move(ids);
        index = std::make_unique<Index>(3, data, nanoflann::KDTreeSingleIndexAdaptorParams(16, nanoflann::KDTreeSingleIndexAdaptorFlags::None, unsigned(threads)));
    }
    // Gives the number of points. `out` has places in data.ids. The nearest point is first.
    size_t nearest(const V3& p, size_t k, uint32_t* out, float* d2) const {
        const float q[3] = {p.x, p.y, p.z};
        return index->knnSearch(q, k, out, d2);
    }
    // The same, but only points with a square of the distance less than r2. This is quicker.
    size_t nearest(const V3& p, size_t k, uint32_t* out, float* d2, float r2) const {
        const float q[3] = {p.x, p.y, p.z};
        return index->rknnSearch(q, k, out, d2, r2);
    }
};

struct Grid {
    // Each point has the number of its cube. Empty cubes do not use memory.
    std::vector<uint32_t> cell;      // For each point of the list
    std::vector<uint64_t> keys;      // For each cube
    // Some points can be very far away, for example in scans from pictures. Each of them gets its own cube without neighbours.
    Grid(const std::vector<V3>& pos, const std::vector<uint32_t>& list, double size, Task& t) {
        if (!(size > 0)) throw Error("The distance must be more than 0.");
        float hi[3] = {};
        if (!list.empty()) for (int d = 0; d < 3; ++d) lo_[d] = hi[d] = pos[list[0]][d];
        for (uint32_t i : list) for (int d = 0; d < 3; ++d) { lo_[d] = std::min(lo_[d], pos[i][d]); hi[d] = std::max(hi[d], pos[i][d]); }
        k_ = 1.0 / size;
        for (int d = 0; d < 3; ++d) if ((double(hi[d]) - lo_[d]) * k_ > kMost) {   // Use the space around 98 percent of the points.
            std::vector<float> v(list.size());
            for (size_t i = 0; i < list.size(); ++i) v[i] = pos[list[i]][d];
            const size_t skip = v.size() / 100;
            std::nth_element(v.begin(), v.begin() + ptrdiff_t(skip), v.end());
            const double a = v[skip];
            std::nth_element(v.begin(), v.end() - 1 - ptrdiff_t(skip), v.end());
            const double b = v[v.size() - 1 - skip];
            // With fewer than 100 points, there is no such range. Then use the space around the middle point.
            if (skip && (b - a) * k_ > kMost * 0.9) throw Error("The distance is too small for this scan. Use a larger distance.");
            std::nth_element(v.begin(), v.begin() + ptrdiff_t(v.size() / 2), v.end());
            lo_[d] = float((skip ? (a + b) / 2 : double(v[v.size() / 2])) - kMost / 2 * size);
        }
        table_.assign(1024, 0);
        cell.resize(list.size());
        for (size_t i = 0; i < list.size(); ++i) {
            if (i % 65536 == 0) t.at(float(i) / float(list.size()));
            cell[i] = add(key(pos[list[i]], i));
        }
    }
    int64_t find(uint64_t k) const {
        for (size_t h = hash(k) & (table_.size() - 1);; h = (h + 1) & (table_.size() - 1)) {
            if (!table_[h]) return -1;
            if (keys[table_[h] - 1] == k) return table_[h] - 1;
        }
    }
    // Calls f(cube) for the cubes around a cube.
    template <class F> void around(uint32_t c, F f) const {
        const uint64_t k = keys[c];
        if (k & kFar) return;
        const int64_t x = int64_t(k & M), y = int64_t((k >> 21) & M), z = int64_t((k >> 42) & M);
        for (int64_t a = x - 1; a <= x + 1; ++a) for (int64_t b = y - 1; b <= y + 1; ++b) for (int64_t d = z - 1; d <= z + 1; ++d) {
            if (a < 0 || b < 0 || d < 0 || (a == x && b == y && d == z)) continue;
            const int64_t n = find(uint64_t(a) | uint64_t(b) << 21 | uint64_t(d) << 42);
            if (n >= 0) f(uint32_t(n));
        }
    }
private:
    static constexpr uint64_t M = (1u << 21) - 1, kFar = uint64_t(1) << 63;
    static constexpr double kMost = 2000000;   // Cubes in each direction
    float lo_[3] = {}; double k_ = 1;
    std::vector<uint32_t> table_;    // Number of the cube + 1, or 0.
    uint64_t key(const V3& p, size_t i) const {
        uint64_t r = 0;
        for (int d = 0; d < 3; ++d) {
            const double c = (double(p[d]) - lo_[d]) * k_;
            if (!(c > -1 && c < kMost + 1)) return kFar | uint64_t(i);
            r |= uint64_t(std::max(0.0, c)) << (21 * d);
        }
        return r;
    }
    static size_t hash(uint64_t k) { k ^= k >> 31; k *= 0x9E3779B97F4A7C15ull; return size_t(k ^ (k >> 29)); }
    uint32_t add(uint64_t k) {
        if ((keys.size() + 1) * 2 > table_.size()) {
            table_.assign(table_.size() * 2, 0);
            for (size_t i = 0; i < keys.size(); ++i) {
                size_t h = hash(keys[i]) & (table_.size() - 1);
                while (table_[h]) h = (h + 1) & (table_.size() - 1);
                table_[h] = uint32_t(i + 1);
            }
        }
        size_t h = hash(k) & (table_.size() - 1);
        for (; table_[h]; h = (h + 1) & (table_.size() - 1))
            if (keys[table_[h] - 1] == k) return table_[h] - 1;
        keys.push_back(k);
        table_[h] = uint32_t(keys.size());
        return uint32_t(keys.size() - 1);
    }
};
}
