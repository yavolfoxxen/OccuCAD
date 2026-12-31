// SPDX-License-Identifier: LGPL-2.1-or-later
#include "fbank.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
namespace occuvoice {
namespace {
constexpr int kWin = 400, kHop = 160, kFft = 512;
constexpr double kPi = 3.14159265358979323846;
double mel(double f) { return 1127.0 * std::log(1.0 + f / 700.0); }

struct Tables {
    std::array<float, kWin> window;
    std::array<std::complex<float>, kFft / 2> twiddle;
    std::array<int, kFft> reverse;
    struct Bin { int first; std::vector<float> w; };
    std::vector<Bin> bins;
    Tables() {
        for (int i = 0; i < kWin; ++i)
            window[i] = float(std::pow(0.5 - 0.5 * std::cos(2 * kPi * i / (kWin - 1)), 0.85));
        for (int i = 0; i < kFft / 2; ++i) twiddle[i] = std::polar(1.0f, float(-2 * kPi * i / kFft));
        for (int i = 0; i < kFft; ++i) {
            int r = 0;
            for (int b = 0; b < 9; ++b) if (i >> b & 1) r |= 1 << (8 - b);
            reverse[i] = r;
        }
        const double lo = mel(20), hi = mel(kSampleRate / 2 - 400), step = (hi - lo) / (kMelBins + 1);
        for (int m = 0; m < kMelBins; ++m) {
            const double l = lo + m * step, c = l + step, r = c + step;
            Bin b{-1, {}};
            for (int i = 0; i < kFft / 2; ++i) {
                const double x = mel(double(i) * kSampleRate / kFft);
                if (x <= l || x >= r) continue;
                if (b.first < 0) b.first = i;
                b.w.push_back(float(x <= c ? (x - l) / (c - l) : (r - x) / (r - c)));
            }
            bins.push_back(std::move(b));
        }
    }
};
void fft(std::array<std::complex<float>, kFft>& a, const Tables& t) {
    for (int i = 0; i < kFft; ++i) if (i < t.reverse[i]) std::swap(a[i], a[t.reverse[i]]);
    for (int n = 2; n <= kFft; n <<= 1)
        for (int i = 0; i < kFft; i += n)
            for (int k = 0; k < n / 2; ++k) {
                const auto u = a[i + k], v = a[i + k + n / 2] * t.twiddle[k * (kFft / n)];
                a[i + k] = u + v;
                a[i + k + n / 2] = u - v;
            }
}
}
std::vector<float> fbank(const std::vector<float>& s) {
    static const Tables t;
    const int n = int(s.size()), frames = (n + kHop / 2) / kHop;
    std::vector<float> out;
    if (n < kWin) return out;
    out.reserve(size_t(frames) * kMelBins);
    std::array<float, kWin> w;
    std::array<std::complex<float>, kFft> a;
    for (int f = 0; f < frames; ++f) {
        const int start = f * kHop + kHop / 2 - kWin / 2;
        float mean = 0;
        for (int i = 0; i < kWin; ++i) {
            int j = start + i;
            if (j < 0) j = -j - 1;
            if (j >= n) j = 2 * n - 1 - j;
            w[i] = s[j];
            mean += w[i];
        }
        mean /= kWin;
        for (auto& x : w) x -= mean;
        for (int i = kWin - 1; i > 0; --i) w[i] -= 0.97f * w[i - 1];
        w[0] -= 0.97f * w[0];
        a.fill(0);
        for (int i = 0; i < kWin; ++i) a[i] = w[i] * t.window[i];
        fft(a, t);
        for (const auto& b : t.bins) {
            float e = 0;
            for (size_t i = 0; i < b.w.size(); ++i) e += b.w[i] * std::norm(a[b.first + i]);
            out.push_back(std::log(std::max(e, 1.1920929e-07f)));
        }
    }
    return out;
}
std::vector<float> prepareSpeech(const std::vector<float>& s) {
    constexpr int kBlock = kSampleRate / 100;
    std::vector<float> level;
    for (size_t i = 0; i + kBlock <= s.size(); i += kBlock) {
        float mean = 0, e = 0;
        for (int k = 0; k < kBlock; ++k) mean += s[i + k];
        mean /= kBlock;
        for (int k = 0; k < kBlock; ++k) e += (s[i + k] - mean) * (s[i + k] - mean);
        level.push_back(std::sqrt(e / kBlock));
    }
    if (level.size() < 20) return {};
    std::vector<float> sorted = level;
    std::sort(sorted.begin(), sorted.end());
    const float noise = sorted[sorted.size() / 10], loud = sorted[sorted.size() * 95 / 100];
    if (loud < 0.0015f || loud < noise * 2) return {};  // Only silence or only constant noise.
    const float limit = std::max(noise * 1.8f, std::min(loud * 0.06f, 0.02f));
    int first = 0, last = int(level.size()) - 1;
    while (first < last && !(level[first] > limit && level[first + 1] > limit)) ++first;
    while (last > first && !(level[last] > limit && level[last - 1] > limit)) --last;
    // The model hears the first sound of a word better if there is silence before the word.
    constexpr int kLead = 30, kTail = 50;
    const float gain = std::min(0.1f / loud, 30.0f);
    std::vector<float> out(size_t(last + 1 - first + kLead + kTail) * kBlock);
    uint32_t seed = 1;
    for (size_t i = 0; i < out.size(); ++i) {
        const long j = long(i) + long(first - kLead) * kBlock;
        // Use quiet noise where the microphone gave no sound data.
        seed = seed * 1664525u + 1013904223u;
        const float fill = (float(seed >> 8) / 8388608.0f - 1.0f) * noise * 1.7f;
        out[i] = gain * (j >= 0 && j < long(s.size()) ? s[size_t(j)] : fill);
    }
    return out;
}
std::vector<float> resampleTo16k(const std::vector<float>& in, int rate) {
    if (rate == kSampleRate || in.empty() || rate <= 0) return in;
    const double ratio = double(rate) / kSampleRate, cut = std::min(1.0, 1.0 / ratio) * 0.95;
    const int half = int(std::ceil(12 / cut));
    const size_t n = size_t(in.size() / ratio);
    std::vector<float> out(n);
    // One table row for each fraction of a sample. 48 kHz needs 1 row. 44.1 kHz uses the nearest of 256 rows.
    constexpr int kRows = 256;
    std::vector<std::vector<float>> rows(kRows);
    for (size_t i = 0; i < n; ++i) {
        const double x = i * ratio;
        long c = long(x);
        int r = int((x - c) * kRows + 0.5);
        if (r == kRows) { r = 0; ++c; }
        auto& h = rows[r];
        if (h.empty()) {
            h.resize(2 * half + 1);
            float sum = 0;
            for (int k = -half; k <= half; ++k) {
                const double d = k - double(r) / kRows, p = kPi * d * cut;
                const double sinc = std::fabs(p) < 1e-9 ? 1 : std::sin(p) / p;
                const double hann = std::fabs(d) >= half + 1 ? 0 : 0.5 + 0.5 * std::cos(kPi * d / (half + 1));
                sum += h[k + half] = float(sinc * hann);
            }
            for (auto& v : h) v /= sum;
        }
        float y = 0;
        for (int k = -half; k <= half; ++k) {
            const long j = c + k;
            if (j >= 0 && j < long(in.size())) y += in[j] * h[k + half];
        }
        out[i] = y;
    }
    return out;
}
}
