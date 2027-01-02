// SPDX-License-Identifier: LGPL-2.1-or-later
// Some threads that divide a loop between them.
#pragma once
#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>
namespace occustrength {
class Pool {
public:
    explicit Pool(int threads, std::function<void()> prepare = {}) {
        for (int i = 1; i < threads; ++i) threads_.emplace_back([this, prepare] { if (prepare) prepare(); work(); });
    }
    ~Pool() { { std::lock_guard l(m_); end_ = true; } go_.notify_all(); for (auto& t : threads_) t.join(); }
    // Calls f(begin, end) for the parts of 0..n. A part has `step` items or less.
    template <class F> void each(int n, int step, F&& f) {
        if (n <= 0) return;
        if (threads_.empty() || n <= step) { f(0, n); return; }
        std::atomic<int> next{0};
        const std::function<void()> job = [&] { for (int a; (a = next.fetch_add(step)) < n;) f(a, std::min(n, a + step)); };
        { std::lock_guard l(m_); job_ = &job; ++turn_; left_ = (int)threads_.size(); }
        go_.notify_all(); job();
        std::unique_lock l(m_); done_.wait(l, [&] { return left_ == 0; }); job_ = nullptr;
    }
private:
    void work() {
        for (unsigned seen = 0;;) {
            const std::function<void()>* j;
            { std::unique_lock l(m_); go_.wait(l, [&] { return end_ || turn_ != seen; }); if (end_) return; seen = turn_; j = job_; }
            (*j)();
            { std::lock_guard l(m_); if (--left_ == 0) done_.notify_one(); }
        }
    }
    std::vector<std::thread> threads_; std::mutex m_; std::condition_variable go_, done_;
    const std::function<void()>* job_ = nullptr; unsigned turn_ = 0; int left_ = 0; bool end_ = false;
};
}
