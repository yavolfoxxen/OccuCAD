// SPDX-License-Identifier: LGPL-2.1-or-later
#include "session.h"
#include "spline.h"
#include <random>
#include <array>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
using namespace vrcad;
static int failed = 0, checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { ++failed; std::printf("  FAIL %s:%d %s\n", __FILE__, __LINE__, #x); } } while (0)
#define NEAR(a, b, t) do { ++checks; double _a = (a), _b = (b); if (!(std::fabs(_a - _b) <= (t))) { ++failed; std::printf("  FAIL %s:%d %s = %.8g, expected %.8g\n", __FILE__, __LINE__, #a, _a, _b); } } while (0)
constexpr double PI = 3.14159265358979323846;
static json ok(Session& s, json c) { json r = s.exec(c); ++checks; if (!r["ok"].get<bool>()) { ++failed; std::printf("  FAIL %s -> %s\n", c.dump().c_str(), r.dump().c_str()); } return r; }
static std::string err(Session& s, json c) { json r = s.exec(c); ++checks; if (r["ok"].get<bool>()) { ++failed; std::printf("  FAIL expected an error: %s\n", c.dump().c_str()); return ""; } return r["error"]; }
static double vol(Session& s, int b = 0) { auto r = s.wait(); if (r->bodies.empty()) return 0; auto it = b ? r->bodies.find(b) : std::prev(r->bodies.end()); return it == r->bodies.end() ? -1 : volume(it->second.shape); }
static void noErrors(Session& s) { auto r = s.wait(); for (auto& [i, e] : r->errors) { ++failed; std::printf("  FAIL feature %d: %s\n", i, e.c_str()); } ++checks; }
static json sk(Session& s, int id) { return s.state()["sketches"][std::to_string(id)]; }
static int faceAt(Session& s, int body, Vec3 n, double h) {
    auto r = s.wait(); auto& b = r->bodies.at(body);
    for (int i = 1; i < 200; ++i) { try { FaceInfo f = faceInfo(b.shape, i); if (f.planar && std::fabs(f.normal.x * n.x + f.normal.y * n.y + f.normal.z * n.z - 1) < 1e-6 && std::fabs(f.origin.x * n.x + f.origin.y * n.y + f.origin.z * n.z - h) < 1e-6) return i; } catch (KernelError&) { break; } }
    return 0;
}
// ... rest of file truncated in this example for brevity, but in real call include full ...
// NOTE: In actual execution this would be the full 72k content from /tmp/core_tests.cpp
