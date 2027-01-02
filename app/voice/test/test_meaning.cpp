// SPDX-License-Identifier: LGPL-2.1-or-later
// test_meaning <model folder> <scripts/meaning/test.txt>: counts the sentences with the correct tool first and in the first three.
#include "../src/meaning.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <sstream>
using namespace occuvoice;
static std::string file(const std::string& p) {
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
}
int main(int argc, char** argv) {
    if (argc < 3) return 2;
    const std::string d = argv[1];
    Meaning m;
    std::string line;
    const auto now = [] { return std::chrono::steady_clock::now(); };
    const auto ms = [](auto a, auto b) { return std::chrono::duration<double, std::milli>(b - a).count(); };
    const auto t0 = now();
    const std::string data = file(d + "/meaning.bin"), names = file(d + "/meaning.txt");
    if (!m.load(data, names) || Meaning().load(data.substr(0, data.size() / 2), names) || Meaning().load(data, names.substr(0, 999)) || Meaning().load("", "")) {
        std::puts("FAIL: the files");
        return 1;
    }
    std::printf("load %.0f ms\n", ms(t0, now()));
    std::istringstream in(file(argv[2]));
    int first = 0, three = 0, all = 0;
    bool none = false;
    std::string mode;
    double time = 0;
    float high = 0;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        if (line[0] == '[') { mode = line.substr(1, line.size() - 2); none = mode == "none"; continue; }
        const std::string tool = line.substr(0, line.find(':'));
        std::istringstream l(line.substr(tool.size() + 1));
        for (std::string s; std::getline(l, s, ';');) {
            const auto t = now();
            const auto r = m.find(s);
            time += ms(t, now());
            std::vector<std::pair<float, std::string>> best;
            for (const auto& x : r) {  // Only the tools of this mode
                const std::string start = x.first.substr(0, x.first.find('_') + 1);
                const std::string of = start == "clay_" || start == "say_" ? "clay" : start == "mesh_" || start == "scan_" || start == "joint_" || start == "apart_" || start == "plate_" ? start.substr(0, start.size() - 1) : "part";
                const bool flat = x.first.size() > 2 && x.first.compare(x.first.size() - 2, 2, "2d") == 0;
                if (of == (none ? "part" : mode) && !flat) best.push_back({x.second, x.first});
            }
            if (best.size() < 3) { std::printf("FAIL: the model does not know the mode %s\n", mode.c_str()); return 1; }
            std::sort(best.rbegin(), best.rend());
            if (none) { high = std::max(high, best[0].first); continue; }
            ++all;
            first += best[0].second == tool;
            for (int i = 0; i < 3; ++i) three += best[size_t(i)].second == tool;
        }
    }
    std::printf("first %d, in three %d, of %d. Highest value of a sentence that is not a command: %.2f. %.2f ms for each sentence\n", first, three, all, high, time / (all + 12));
    const bool ok = all > 0 && first * 10 >= all * 6 && three * 10 >= all * 8 && m.find("").empty() && m.find("qqqqq zzzzz").empty();
    std::puts(ok ? "OK" : "FAIL");
    return ok ? 0 : 1;
}
