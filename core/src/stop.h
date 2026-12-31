// SPDX-License-Identifier: LGPL-2.1-or-later
#pragma once
// Stops a slow calculation. OpenCASCADE asks "UserBreak" many times during a boolean operation, a shell and a mesh.
#include <Message_ProgressIndicator.hxx>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <functional>
#ifdef __unix__
#include <malloc.h>
#include <unistd.h>
#endif
namespace vrcad {
// The memory that this program uses, in MB. 0 if the system does not tell it.
inline double memoryUsed() {
#ifdef __unix__
    if (FILE* f = std::fopen("/proc/self/statm", "r")) { long all = 0, used = 0; const int n = std::fscanf(f, "%ld %ld", &all, &used); std::fclose(f); if (n == 2) return (double)used * (double)sysconf(_SC_PAGESIZE) / 1048576; }
#endif
    return 0;
}
// Gives the free memory back to the system. If not, the memory of a stopped feature stays with the program.
inline void freeMemory() {
#if defined(__ANDROID__) && defined(M_PURGE)
    mallopt(M_PURGE, 0);
#elif defined(__GLIBC__)
    malloc_trim(0);
#endif
}
struct StopLimits { double seconds = 120, megabytes = 1500; };   // For one feature. The memory is the increase during the feature.
// The rules for one feature. More than one thread can ask at the same time. After the first "yes", the answer stays "yes".
class Stop {
public:
    enum Why { No, Newer, Time, Memory };
    Stop(std::function<bool()> newer, StopLimits limits) : newer_(std::move(newer)), limits_(limits), start_(now()), memory_(memoryUsed()) {}
    bool ask() {
        if (why_ != No) return true;
        if (newer_ && newer_()) return set(Newer);
        const double t = now() - start_; if (t > limits_.seconds) return set(Time);
        double last = asked_; if (t - last < 0.05 || !asked_.compare_exchange_strong(last, t)) return false;   // To read the memory is slow.
        return memoryUsed() - memory_ > limits_.megabytes && set(Memory);
    }
    Why why() const { return (Why)why_.load(); }
private:
    static double now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
    bool set(Why w) { int none = No; why_.compare_exchange_strong(none, w); return true; }
    std::function<bool()> newer_; StopLimits limits_; double start_, memory_; std::atomic<double> asked_{0}; std::atomic<int> why_{No};
};
// The rules for the present thread. Without them, a calculation has no limit.
inline Stop*& stopNow() { thread_local Stop* s = nullptr; return s; }
struct StopScope { Stop* before = stopNow(); explicit StopScope(Stop& s) { stopNow() = &s; } ~StopScope() { stopNow() = before; } StopScope(const StopScope&) = delete; };
// Give "range()" to a function of OpenCASCADE. Keep the object until the function ends.
class Progress {
    struct Indicator : Message_ProgressIndicator {
        Stop* stop; explicit Indicator(Stop* s) : stop(s) {}
        Standard_Boolean UserBreak() override { return stop && stop->ask(); }
        void Show(const Message_ProgressScope&, const Standard_Boolean) override {}
    };
    Handle(Indicator) i_ = new Indicator(stopNow());
public:
    Message_ProgressRange range() { return i_->Start(); }
};
}
