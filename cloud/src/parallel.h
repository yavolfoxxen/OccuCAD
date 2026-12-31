// SPDX-License-Identifier: LGPL-2.1-or-later
// Progress, stop and threads for the slow functions.
#pragma once
#include <algorithm>
#include <atomic>
#include <cstddef>
#include <exception>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <vector>
namespace occucloud {
struct Error : std::runtime_error { using std::runtime_error::runtime_error; };
struct Stopped : Error { Stopped() : Error("The user stopped the command.") {} };

struct Task {
    std::atomic<bool> stop{false};
    std::atomic<float> progress{0.f};
    int threads = 1;
    // A function with more than one part gives each part a range of the progress bar.
    void range(float from, float to) { from_ = from; to_ = to; at(0.f); }
    void at(float part) {
        progress = from_ + (to_ - from_) * part;
        if (stop) throw Stopped();
    }
private:
    float from_ = 0.f, to_ = 1.f;
};

// Calls f(first, end) for pieces of 0..n on some threads. f must not write to shared data.
template <class F> void parallel(Task& t, size_t n, F f, size_t piece = 4096) {
    std::atomic<size_t> next{0}, done{0};
    std::exception_ptr error;
    std::mutex lock;
    auto work = [&](bool first) {
        try {
            for (;;) {
                const size_t a = next.fetch_add(piece);
                if (a >= n || t.stop) return;
                const size_t b = std::min(n, a + piece);
                f(a, b);
                const size_t d = done.fetch_add(b - a) + (b - a);
                if (first) t.at(float(d) / float(n));
            }
        } catch (...) {
            std::lock_guard<std::mutex> l(lock);
            if (!error) error = std::current_exception();
            next = n;
        }
    };
    std::vector<std::thread> pool;
    for (int i = 1; i < t.threads && size_t(i) * piece < n; ++i) pool.emplace_back(work, false);
    work(true);
    for (auto& p : pool) p.join();
    if (error) std::rethrow_exception(error);
    t.at(1.f);
}
}
