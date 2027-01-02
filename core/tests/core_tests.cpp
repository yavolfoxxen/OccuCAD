// SPDX-License-Identifier: LGPL-2.1-or-later
// Runs the core tests. The tests are in the files *_tests.cpp of this folder. Without an argument, all tests run.
// With a name, only that test runs. "--list" shows the names.
#include "core_tests.h"
extern const std::vector<Test> sketchTests, featureTests, solidTests, datumTests, machineTests, fileTests, documentTests;
int main(int n, char** args) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);   // Show all lines if a test stops the program.
    // Each run has its own folder for the files. If two runs use the same file, one of them reads a damaged STEP file, and OpenCASCADE can then stop the program.
    char folder[] = "/tmp/core_tests_XXXXXX"; if (!mkdtemp(folder)) { std::printf("There is no folder for the files\n"); return 1; }
    std::filesystem::current_path(folder);
    std::vector<Test> t; for (auto* l : {&sketchTests, &featureTests, &solidTests, &datumTests, &machineTests, &fileTests, &documentTests}) t.insert(t.end(), l->begin(), l->end());
    if (n > 1 && std::string(args[1]) == "--list") { std::set<std::string> all; for (auto& [name, f] : t) if (all.insert(name).second) std::printf("%s\n", name); return 0; }
    for (auto& [name, f] : t) { if (n > 1 && std::string(args[1]) != name) continue; std::printf("%s\n", name); auto a = std::chrono::steady_clock::now(); f(); std::printf("  %.0f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count()); std::fflush(stdout); }
    std::filesystem::current_path("/"); std::filesystem::remove_all(folder);
    std::printf("%d checks, %d failures\n", checks, failed); return failed ? 1 : 0;
}
