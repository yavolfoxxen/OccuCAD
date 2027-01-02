// SPDX-License-Identifier: LGPL-2.1-or-later
// The brushes that follow the surface: build up, scrape, fill, sharpen, nudge and texture. The ideas come from other programs
// (docs/SCULPTING.md), the code is our own.
#include "box.h"
#include "pattern.h"
#include "reader.h"
#include <algorithm>
namespace occuclay {
void Clay::surface(const Pose& p, float amount) {
    const float r = p.radius, rr = r * r; const std::vector<Pose> c = all(p); const bool back = stroke_.reverse;
    const auto weightAt = [&](V3 g) { float w = 0; for (int j : who_) { const V3 v = g - c[size_t(j)].at; w = std::max(w, fall(v.dot(v) / rr)); } return w; };
    if (stroke_.tool == Tool::Smooth) {          // Sharpen: hills become higher and hollows deeper. A stroke has a limit, so that the surface does not break.
        const float s = std::min(1.f, amount * 30); const int times = std::clamp(int(r / 5), 2, 5);
        each(c, times + 2, [&](const Box& b, Dense& d) {
            Dense mid = d, low, t, start; blur(b, mid, t, 1, &pool); low = mid; blur(b, low, t, times, &pool); read(base_, b, start);   // mid does not have the smallest differences, because these are only errors of the grid.
            points(pool, b, [&](size_t i, V3 g) {
                if (std::fabs(d[i]) > 3) return;
                const float w = weightAt(g); if (w > 0) d[i] = std::clamp(d[i] + std::clamp((mid[i] - low[i]) * s, -0.3f, 0.3f) * w, start[i] - 2.5f, start[i] + 2.5f);
            });
            correct(b, d, &pool);
        });
        return;
    }
    if (stroke_.tool == Tool::Texture) {         // tool_ has the part of the full height that each position already got.
        const float size = std::max(1.f, stroke_.grain / step), high = size * 0.35f * (back ? -1.f : 1.f), most = 1.2f / std::fabs(high); const bool even = stroke_.pattern == Pattern::Even;
        each(c, int(kBand) + 2, [&](const Box& b, Dense& d) {
            Dense t; read(tool_, b, t);
            points(pool, b, [&](size_t i, V3 g) {
                float w = 0; int who = 0; for (int j : who_) { const V3 v = g - c[size_t(j)].at; const float q = fall(v.dot(v) / rr); if (q > w) { w = q; who = j; } }
                if (w <= 0) return;
                const float had = 1 - t[i] / kBand, now = std::max(had, std::min({had + std::min(most, amount * 6), std::min(1.f, (even ? 4.f : 2.f) * w)}));
                t[i] = kBand * (1 - now);
                if (now > had && std::fabs(d[i]) < kBand) d[i] -= (now - had) * high * patternAt(stroke_.pattern, (origin + unspot(copies_[size_t(who)], g) * step) * (1 / stroke_.grain));
            });
            correct(b, d, &pool); keepShape(b, t);
        });
        if (tool_surface_ > kMostTool) { tool_.clear(); tool_surface_ = 0; }
        return;
    }
    // The mean plane of the surface at each place
    std::vector<V3> at(c.size()), n(c.size()); std::vector<char> found(c.size()); bool any = false;
    for (size_t j = 0; j < c.size(); ++j) { found[j] = normalAt(c[j].at, r, at[j], n[j]); any |= found[j] != 0; }
    if (!any) return;
    if (stroke_.tool == Tool::Nudge) {
        for (Places& g : groups(c, r + 1)) {
            who_ = std::move(g.who);
            warp(g.box, blocks, [&](V3 q) {
                V3 sum; for (int i : who_) {
                    const size_t j = size_t(i); const V3 v = q - c[j].at; const float w = fall(v.dot(v) / rr); if (w <= 0 || !found[j]) continue;
                    const V3 m = way(copies_[j], push_); sum = sum - (m - n[j] * m.dot(n[j])) * (w * 0.6f);
                }
                return sum;
            });
        }
        return;
    }
    const bool build = stroke_.tool == Tool::Build; const float s = std::min(1.f, amount * (build ? 14 : 18));
    each(c, int(kBand) + 2, [&](const Box& b, Dense& d) {
        points(pool, b, [&](size_t i, V3 g) {
            for (int a : who_) {
                const size_t j = size_t(a); const V3 v = g - c[j].at; const float q = v.dot(v) / rr; if (q >= 1 || !found[j]) continue;
                const float h = (g - at[j]).dot(n[j]), up = v.dot(n[j]), side = std::max(0.f, q - up * up / rr), w = s * std::min(1.f, 3 * (1 - q));
                if (build) {                     // A low hill on the mean plane. It fills the hollows first.
                    const float turn = back ? -1.f : 1.f, e = h * turn - r * 0.72f * square(1 - side) - 0.5f + r * 0.5f, was = d[i] * turn;
                    if (e < was) d[i] = (was + (std::max(e, -kBand) - was) * w) * turn;
                } else if (!back) {              // Scrape only removes clay.
                    const float e = std::min(kBand, h - r * 0.15f * side); if (e > d[i]) d[i] += (e - d[i]) * w;
                } else {                         // Fill only adds clay, and only in hollows that are narrower than the brush. It starts at the surface, so that no closed space stays below it.
                    const float e = std::max(-kBand, h + r * 0.5f * side); if (e < d[i]) d[i] += (e - d[i]) * w * std::clamp(2 - d[i] / 1.75f, 0.f, 1.f);
                }
            }
        });
        correct(b, d, &pool);
    });
}
}
