// SPDX-License-Identifier: LGPL-2.1-or-later
// Some threads that wait for work. A stroke needs them many times each second, so they do not start again each time.
#pragma once
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>
namespace occuclay {
class Pool {
public:
    explicit Pool(int threads) { for (int i = 1; i < threads; ++i) threads_.emplace_back([this] { loop(); }); }
    ~Pool() {
        { std::lock_guard<std::mutex> l(m_); stop_ = true; }
        wake_.notify_all();
        for (auto& t : threads_) t.join();
    }
    int threads() const { return int(threads_.size()) + 1; }
    // Calls f(i) for each i from 0 to n - 1. f must not give an exception, and must not call run().
    template <class F> void run(int n, const F& f) {
        if (n <= 1 || threads_.empty()) { for (int i = 0; i < n; ++i) f(i); return; }
        {
            std::lock_guard<std::mutex> l(m_);
            call_ = [](const void* p, int i) { (*static_cast<const F*>(p))(i); };
            data_ = &f; n_ = n; next_ = 0; left_ = int(threads_.size()); ++round_;
        }
        wake_.notify_all();
        for (int i; (i = next_.fetch_add(1)) < n;) f(i);
        std::unique_lock<std::mutex> l(m_);
        done_.wait(l, [this] { return left_ == 0; });
    }
private:
    void loop() {
        unsigned seen = 0;
        std::unique_lock<std::mutex> l(m_);
        for (;;) {
            wake_.wait(l, [&] { return stop_ || round_ != seen; });
            if (stop_) return;
            seen = round_;
            const auto call = call_; const void* data = data_; const int n = n_;
            l.unlock();
            for (int i; (i = next_.fetch_add(1)) < n;) call(data, i);
            l.lock();
            if (--left_ == 0) done_.notify_one();
        }
    }
    std::vector<std::thread> threads_;
    std::mutex m_;
    std::condition_variable wake_, done_;
    std::atomic<int> next_{0};
    void (*call_)(const void*, int) = nullptr;
    const void* data_ = nullptr;
    int n_ = 0, left_ = 0;
    unsigned round_ = 0;
    bool stop_ = false;
};
}
