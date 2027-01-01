// SPDX-License-Identifier: LGPL-2.1-or-later
// Places objects on the print plate. The method is "bottom left": the largest box goes first, and each box goes as near to the front as possible.
#include "plate.h"
#include <algorithm>
#include <cmath>
#include <numeric>
namespace vrcad {
namespace {
constexpr double kTol = 1e-6;
struct Rect { double x, y, w, d; };   // x, y: the front left corner
void addSorted(std::vector<double>& v, double a) { auto i = std::lower_bound(v.begin(), v.end(), a - kTol); if (i == v.end() || *i > a + kTol) v.insert(i, a); }
}
std::vector<PlatePlace> arrangePlate(const std::vector<PlateBox>& boxes, const std::vector<PlateUsed>& used, double width, double depth, double gap, int& outside) {
    std::vector<PlatePlace> out(boxes.size()); std::vector<Rect> there; std::vector<double> xs{0}, ys{0}; outside = 0;
    double right = width + 2 * gap;   // The start of the line for the boxes that do not fit
    auto put = [&](const Rect& r) { there.push_back(r); addSorted(xs, r.x + r.w + gap); addSorted(ys, r.y + r.d + gap); };
    for (auto& u : used) { put({u.x - u.w / 2, u.y - u.d / 2, u.w, u.d}); right = std::max(right, u.x + u.w / 2 + gap); }
    std::vector<size_t> order(boxes.size()); std::iota(order.begin(), order.end(), 0);
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { const double p = std::max(boxes[a].w, boxes[a].d), q = std::max(boxes[b].w, boxes[b].d); return p != q ? p > q : boxes[a].w * boxes[a].d > boxes[b].w * boxes[b].d; });
    // The position with the smallest y, and then with the smallest x
    auto find = [&](double w, double d, Rect& best) {
        for (double y : ys) {
            if (y < -kTol) continue;
            if (y + d > depth + kTol) break;
            for (double x : xs) {
                if (x < -kTol) continue;
                if (x + w > width + kTol) break;
                if (std::none_of(there.begin(), there.end(), [&](const Rect& r) { return x < r.x + r.w + gap - kTol && r.x < x + w + gap - kTol && y < r.y + r.d + gap - kTol && r.y < y + d + gap - kTol; })) { best = {x, y, w, d}; return true; }
            }
        }
        return false;
    };
    std::vector<size_t> on; std::vector<std::pair<double, double>> no;   // no: sizes that do not fit. A larger box does not fit either.
    for (size_t i : order) {
        const auto& b = boxes[i]; const double s = std::min(b.w, b.d), l = std::max(b.w, b.d); Rect r{}, q{}; bool a = false, t = false;
        if (std::none_of(no.begin(), no.end(), [&](auto& k) { return s >= k.first - kTol && l >= k.second - kTol; })) {
            a = find(b.w, b.d, r); t = std::fabs(b.w - b.d) > kTol && find(b.d, b.w, q);
            if (!a && !t) no.push_back({s, l});
        }
        const bool turned = t && (!a || q.y + q.d < r.y + r.d - kTol); if (turned) r = q;
        if (!a && !t) { r = {right, 0, b.w, b.d}; right += b.w + gap; ++outside; } else { put(r); on.push_back(i); }
        out[i] = {r.x + r.w / 2, r.y + r.d / 2, turned ? 90. : 0.};
    }
    if (used.empty() && !there.empty()) {   // The group goes to the middle of the plate, because the printer heats the middle better.
        double w = 0, d = 0; for (auto& r : there) { w = std::max(w, r.x + r.w); d = std::max(d, r.y + r.d); }
        for (size_t i : on) { out[i].x += (width - w) / 2; out[i].y += (depth - d) / 2; }
    }
    return out;
}
std::vector<V2> convexOutline(std::vector<V2> p) {
    std::sort(p.begin(), p.end(), [](V2 a, V2 b) { return a.x != b.x ? a.x < b.x : a.y < b.y; });
    p.erase(std::unique(p.begin(), p.end(), [](V2 a, V2 b) { return a.x == b.x && a.y == b.y; }), p.end()); if (p.size() < 3) return p;
    std::vector<V2> h(2 * p.size()); size_t k = 0; auto left = [](V2 a, V2 b, V2 c) { return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x) > 1e-9; };
    for (size_t i = 0; i < p.size(); h[k++] = p[i++]) while (k >= 2 && !left(h[k - 2], h[k - 1], p[i])) --k;
    for (size_t i = p.size() - 1, t = k + 1; i-- > 0; h[k++] = p[i]) while (k >= t && !left(h[k - 2], h[k - 1], p[i])) --k;
    h.resize(k - 1); return h;
}
}
