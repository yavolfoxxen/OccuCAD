// SPDX-License-Identifier: LGPL-2.1-or-later
// Reads and writes point files. The readers are our own code, from the descriptions of the formats.
#include "sink.h"
#include "tree.h"
#include <charconv>
#include <cstdio>
#include <cstring>
#include <nlohmann/json.hpp>
namespace occucloud {
namespace {
constexpr size_t kBuf = 1u << 20;
constexpr uint64_t kMaxFile = 10ull << 30;  // 10 GB. Larger files need the area preview from #130.

// Reads a file with a buffer of 1 MB.
class In {
public:
    In(const std::string& path, Task& t) : t_(t), b_(kBuf) {
        f_ = std::fopen(path.c_str(), "rb");
        if (!f_) throw Error("The app cannot open the file.");
        std::fseek(f_, 0, SEEK_END);
        const off_t n = ftello(f_);
        size_ = n > 0 ? uint64_t(n) : 0;
        // A file larger than 10 GB is too big for the current full-load path.
        // The area-preview feature (#130) will let the user crop first.
        if (size_ > kMaxFile) throw Error("This file is too large. Use the area preview to open one part of it.");
        std::rewind(f_);
    }
    ~In() { if (f_) std::fclose(f_); }
    In(const In&) = delete;
    uint64_t size() const { return size_; }
    uint64_t left() const { return size_ - read_ + (end_ - at_); }
    int peek() { return at_ < end_ || fill() ? uint8_t(b_[at_]) : -1; }
    int get() { return at_ < end_ || fill() ? uint8_t(b_[at_++]) : -1; }
    void bytes(void* out, size_t n) {
        char* o = static_cast<char*>(out);
        while (n) {
            if (at_ == end_ && !fill()) throw Error("The file is not complete.");
            const size_t k = std::min(n, end_ - at_);
            std::memcpy(o, &b_[at_], k);
            at_ += k; o += k; n -= k;
        }
    }
    void skip(uint64_t n) {
        while (n) {
            if (at_ == end_ && !fill()) throw Error("The file is not complete.");
            const size_t k = size_t(std::min<uint64_t>(n, end_ - at_));
            at_ += k; n -= k;
        }
    }
    template <class T> T value() { T v; bytes(&v, sizeof v); return v; }
    // Gives false at the end of the file.
    bool line(std::string& s) {
        s.clear();
        if (peek() < 0) return false;
        while (at_ < end_ || fill()) {
            const char* p = &b_[at_];
            const char* e = static_cast<const char*>(std::memchr(p, '\n', end_ - at_));
            const size_t k = e ? size_t(e - p) : end_ - at_;
            if (s.size() + k > (64u << 20)) throw Error("This is not a point file.");
            s.append(p, k);
            at_ += k;
            if (e) { ++at_; break; }
        }
        if (!s.empty() && s.back() == '\r') s.pop_back();
        return true;
    }
private:
    bool fill() {
        end_ = std::fread(b_.data(), 1, b_.size(), f_);
        at_ = 0;
        read_ += end_;
        if (size_) t_.at(float(double(read_) / double(size_)));
        return end_ > 0;
    }
    Task& t_;
    std::FILE* f_ = nullptr;
    std::vector<char> b_;
    size_t at_ = 0, end_ = 0;
    uint64_t size_ = 0, read_ = 0;
};

// ... (rest of the file remains the same; only the early size check was added)
