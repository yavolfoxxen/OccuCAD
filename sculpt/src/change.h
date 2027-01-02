// SPDX-License-Identifier: LGPL-2.1-or-later
// The frame of each function that changes the full clay.
#pragma once
#include "clay.h"
#include "paint.h"
namespace occuclay {
template <class F> void Clay::over(const std::vector<Key>& keys, const F& f) {
    // Large jobs have pieces, so that the user can stop them. The blocks change only at the end.
    std::vector<std::pair<bool, BlockPtr>> made(keys.size());
    const size_t piece = 256;
    for (size_t a = 0; a < keys.size(); a += piece) {
        const size_t n = std::min(piece, keys.size() - a);
        pool.run(int(n), [&](int i) { made[a + size_t(i)] = f(keys[a + size_t(i)]); });
        progress = float(a + n) / float(keys.size());
        if (stop) throw Error("The user stopped the command.");
    }
    for (size_t i = 0; i < keys.size(); ++i) if (made[i].first) put(keys[i], std::move(made[i].second));
}

template <class F> void Clay::change(const F& f) {
    if (drawing_) end();
    const auto count = [&] { size_t n = 0; for (auto& b : blocks) n += b.second != full(); return n; };
    const size_t was = count();
    startStep();
    try {
        f(); follow(true);
        if (const size_t n = count(); n > kMostBlocks && n > was) throw Error("The clay is too large for this resolution. Select \"Less fine clay\".");
    } catch (...) {
        stepping_ = false;
        for (auto& [k, b] : Blocks(std::move(now_.old))) put(k, b);
        for (auto& [k, b] : Shades(std::move(now_.shades))) putShade(k, b);
        for (auto& [k, b] : Tints(std::move(now_.tints))) putTint(k, b);
        moved_.clear(); step = now_.step; origin = now_.origin; hollow = now_.hollow; allChanged();
        throw;
    }
    endStep();
}
}
