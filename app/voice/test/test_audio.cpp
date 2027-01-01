// SPDX-License-Identifier: LGPL-2.1-or-later
// Reads WAV files (mono, 16 bit) and shows the result. Use: test_audio <model> <mode> <vars,with,commas> <wav>...
#include "../src/fbank.h"
#include "../src/understand.h"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
using namespace occuvoice;
static std::string read(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
int main(int argc, char** argv) {
    if (argc < 5) return 2;
    std::vector<std::string> vars;
    std::stringstream ss(argv[3]);
    for (std::string v; std::getline(ss, v, ',');) if (!v.empty()) vars.push_back(v);
    Recognizer r;
    std::string err;
    const std::string m = std::string(argv[1]) + "/";
    Commands commands;
    readCommands(read(m + "commands.txt"), commands);
    if (!r.load({read(m + "tokens.txt"), read(m + "encoder.onnx"), read(m + "decoder.onnx"), read(m + "joiner.onnx")}, 1, err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
    Grammar g(r.tokenizer());
    const std::string mode = argv[2];
    if (mode == "number") buildNumber(g, vars); else if (mode == "name") buildName(g); else if (mode == "value") buildValue(g, vars); else if (mode == "pad_sizes") buildPadSizes(g, vars); else buildCommand(g, vars, commands, mode == "size" ? Extra::Number : mode == "shape" ? Extra::Sizes : Extra::None);
    double cpu = 0, len = 0;
    for (int i = 4; i < argc; ++i) {
        const std::string d = read(argv[i]);
        const size_t at = d.find("data");
        if (at == std::string::npos) return 3;
        int rate;
        std::memcpy(&rate, d.data() + 24, 4);
        std::vector<float> s;
        for (size_t k = at + 8; k + 1 < d.size(); k += 2) { int16_t v; std::memcpy(&v, d.data() + k, 2); s.push_back(v / 32768.0f); }
        const auto t = std::chrono::steady_clock::now();
        const Heard h = r.hear(prepareSpeech(resampleTo16k(s, rate)), &g);
        cpu += std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count();
        len += double(s.size()) / rate;
        const Mode kind = mode == "number" ? Mode::Number : mode == "name" ? Mode::Name : mode == "value" ? Mode::Value : mode == "size" ? Mode::Size : mode == "shape" ? Mode::Shape : mode == "pad_sizes" ? Mode::PadSizes : Mode::Command;
        const Understood u = understand(kind, h, vars, commands);
        std::string out = !u.ok ? "?" : kind != Mode::Number && kind != Mode::Name ? u.command.id + "," + u.command.name + "," + u.command.expr + (u.command.expr2.empty() ? "" : "," + u.command.expr2) + (u.command.expr3.empty() ? "" : "," + u.command.expr3) : u.text;
        for (const auto& z : u.sizes) out += " " + z.name + "=" + z.expr;
        std::printf("%s|%s|%s|%s|%.1f|%s\n", argv[i], u.words.c_str(), out.c_str(), h.free.c_str(), h.loss, h.words.c_str());
    }
    std::fprintf(stderr, "time/audio %.4f\n", cpu / len);
}
