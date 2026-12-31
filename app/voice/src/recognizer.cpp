// SPDX-License-Identifier: LGPL-2.1-or-later
#include "recognizer.h"
#include "fbank.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <onnxruntime_cxx_api.h>
namespace occuvoice {
namespace {
double logAdd(double a, double b) { return a > b ? a + std::log1p(std::exp(b - a)) : b + std::log1p(std::exp(a - b)); }
}
struct Recognizer::Impl {
    Ort::Env env{ORT_LOGGING_LEVEL_ERROR, "occuvoice"};
    Ort::MemoryInfo mem = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
    std::unique_ptr<Ort::Session> encoder, decoder, joiner;
    Tokenizer tok;
    int vocab = 0, dim = 0;
    std::map<std::pair<int, int>, std::vector<float>> context;  // Decoder output for the last two tokens.

    std::unique_ptr<Ort::Session> open(const std::string& data, int threads) {
        Ort::SessionOptions o;
        o.SetIntraOpNumThreads(threads);
        o.SetInterOpNumThreads(1);
        o.AddConfigEntry("session.intra_op.allow_spinning", "0");  // Idle threads must not use the processor.
        return std::make_unique<Ort::Session>(env, data.data(), data.size(), o);
    }
    const std::vector<float>& decode(int a, int b) {
        auto& v = context[{a, b}];
        if (v.empty()) {
            int64_t y[2] = {a, b};
            const int64_t shape[2] = {1, 2};
            Ort::Value in = Ort::Value::CreateTensor<int64_t>(mem, y, 2, shape, 2);
            const char *names[] = {"y"}, *outs[] = {"decoder_out"};
            auto out = decoder->Run(Ort::RunOptions{nullptr}, names, &in, 1, outs, 1);
            const float* p = out[0].GetTensorData<float>();
            v.assign(p, p + dim);
        }
        return v;
    }
    struct Hyp { std::vector<int> ids; int state = 0; double score = 0; };

    Decoded search(const float* enc, int frames, Grammar* g) {
        const size_t kBeam = g ? 30 : 6;
        std::vector<Hyp> beam(1);
        std::vector<float> e, d;
        for (int t = 0; t < frames; ++t) {
            const int n = int(beam.size());
            e.clear();
            d.clear();
            for (const auto& h : beam) {
                const float* frame = enc + size_t(t) * dim;
                const size_t k = h.ids.size();
                const auto id = [&](size_t i) { return h.ids[i] & ~Grammar::kNoise; };
                const auto& c = decode(k > 1 ? id(k - 2) : k ? 0 : -1, k ? id(k - 1) : 0);
                e.insert(e.end(), frame, frame + dim);
                d.insert(d.end(), c.begin(), c.end());
            }
            const int64_t shape[2] = {n, dim};
            Ort::Value in[2] = {Ort::Value::CreateTensor<float>(mem, e.data(), e.size(), shape, 2),
                                Ort::Value::CreateTensor<float>(mem, d.data(), d.size(), shape, 2)};
            const char *names[] = {"encoder_out", "decoder_out"}, *outs[] = {"logit"};
            auto out = joiner->Run(Ort::RunOptions{nullptr}, names, in, 2, outs, 1);
            float* logit = out[0].GetTensorMutableData<float>();

            for (int row = 0; row < n; ++row) {  // Change the values to natural logs of probabilities.
                float* p = logit + size_t(row) * vocab;
                const float top = *std::max_element(p, p + vocab);
                float sum = 0;
                for (int v = 0; v < vocab; ++v) sum += std::exp(p[v] - top);
                const float base = top + std::log(sum);
                for (int v = 0; v < vocab; ++v) p[v] -= base;
            }

            struct Cand { double score; int hyp, token, state; };
            std::vector<Cand> cands;
            for (int i = 0; i < n; ++i) {
                const float* p = logit + size_t(i) * vocab;
                const double base = beam[i].score;
                cands.push_back({base + p[0], i, 0, beam[i].state});
                if (g) for (const auto& a : g->next(beam[i].state)) {
                    const double cost = a.first & Grammar::kNoise ? 2 : 0;  // Prefer a word to noise.
                    cands.push_back({base - cost + p[a.first & ~Grammar::kNoise], i, a.first, a.second});
                }
                else for (int v = 3; v < vocab; ++v) if (p[v] > -12) cands.push_back({base + p[v], i, v, 0});
            }
            const size_t keep = std::min(cands.size(), kBeam * 2);
            std::partial_sort(cands.begin(), cands.begin() + long(keep), cands.end(), [](const Cand& a, const Cand& b) { return a.score > b.score; });
            std::map<std::vector<int>, Hyp> merged;
            for (size_t i = 0; i < keep; ++i) {
                Hyp h = beam[cands[i].hyp];
                if (cands[i].token) h.ids.push_back(cands[i].token);
                h.state = cands[i].state;
                h.score = cands[i].score;
                const auto it = merged.find(h.ids);
                if (it == merged.end()) merged.emplace(h.ids, h);
                else it->second.score = logAdd(it->second.score, h.score);
            }
            beam.clear();
            for (auto& m : merged) beam.push_back(std::move(m.second));
            std::sort(beam.begin(), beam.end(), [](const Hyp& a, const Hyp& b) { return a.score > b.score; });
            if (beam.size() > kBeam) beam.resize(kBeam);
        }
        for (const auto& h : beam) {
            if (h.ids.empty() || (g && !g->accepts(h.state))) continue;
            return {true, tok.decode(h.ids), h.score};
        }
        return {};
    }
};
Recognizer::Recognizer() : d_(new Impl) {}
Recognizer::~Recognizer() = default;
const Tokenizer& Recognizer::tokenizer() const { return d_->tok; }
bool Recognizer::load(Files files, int threads, std::string& error) {
    try {
        if (!d_->tok.load(files.tokens)) throw std::runtime_error("The token file is not correct.");
        d_->encoder = d_->open(files.encoder, threads);
        d_->decoder = d_->open(files.decoder, 1);
        d_->joiner = d_->open(files.joiner, 1);
        d_->vocab = int(d_->joiner->GetOutputTypeInfo(0).GetTensorTypeAndShapeInfo().GetShape()[1]);
        d_->dim = int(d_->joiner->GetInputTypeInfo(0).GetTensorTypeAndShapeInfo().GetShape()[1]);
        if (d_->vocab != d_->tok.size() || d_->dim <= 0) throw std::runtime_error("The model files do not agree.");
    } catch (const std::exception& e) {
        error = e.what();
        d_->encoder.reset();
        return false;
    }
    return true;
}
Heard Recognizer::hear(const std::vector<float>& samples, Grammar* grammar) {
    Heard r;
    if (!d_->encoder) return r;
    if (samples.size() < size_t(kSampleRate / 5)) return r;
    std::vector<float> x = fbank(samples);
    const int64_t frames = int64_t(x.size() / kMelBins);
    if (d_->context.size() > 20000) d_->context.clear();
    const int64_t shape[3] = {1, frames, kMelBins}, one[1] = {1};
    int64_t len[1] = {frames};
    Ort::Value in[2] = {Ort::Value::CreateTensor<float>(d_->mem, x.data(), x.size(), shape, 3),
                        Ort::Value::CreateTensor<int64_t>(d_->mem, len, 1, one, 1)};
    const char *names[] = {"x", "x_lens"}, *outs[] = {"encoder_out", "encoder_out_lens"};
    auto out = d_->encoder->Run(Ort::RunOptions{nullptr}, names, in, 2, outs, 2);
    const float* enc = out[0].GetTensorData<float>();
    const int n = int(out[1].GetTensorData<int64_t>()[0]);
    const Decoded f = d_->search(enc, n, nullptr);
    r.free = f.words;
    if (!grammar) return r;
    const Decoded g = d_->search(enc, n, grammar);
    if (g.ok) { r.words = g.words; r.loss = f.ok ? f.score - g.score : 0; }
    return r;
}
}
