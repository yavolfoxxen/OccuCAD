// SPDX-License-Identifier: LGPL-2.1-or-later
// The colors of a sculpture with paint, for the export.
#include "formats.h"
#include <cstdio>
#include <map>
namespace vrcad {
std::array<uint8_t, 3> rgbOf(const std::string& color) {
    std::array<uint8_t, 3> o{217, 219, 224}; if (color.size() == 7) for (size_t i = 0; i < 3; ++i) o[i] = (uint8_t)std::stoi(color.substr(1 + 2 * i, 2), nullptr, 16);
    return o;
}
TriMesh ownColors(const TriMesh& m, const std::string& color) {
    TriMesh r = m; r.bare.clear(); const std::array<uint8_t, 3> own = rgbOf(color);
    if (r.paint.empty()) { r.paint.assign(r.pos.size(), own); return r; }
    if (m.bare.empty()) return r;
    std::vector<char> used(m.pos.size()); for (size_t i = 0; i < m.tri.size(); ++i) if (!m.bare[i / 3]) used[(size_t)m.tri[i]] = 1;
    std::vector<int> copy(m.pos.size(), -1);
    for (size_t i = 0; i < m.tri.size(); ++i) if (m.bare[i / 3]) {
        const size_t k = (size_t)m.tri[i]; if (!used[k]) { r.paint[k] = own; continue; }
        if (copy[k] < 0) { copy[k] = (int)r.pos.size(); r.pos.push_back(m.pos[k]); r.paint.push_back(own); }
        r.tri[i] = copy[k];
    }
    return r;
}
// The triangles share their points, and each corner has a number in a list of colors. 64 steps for each of red, green and blue are sufficient for a printer.
std::string paintedTriangles(const TriMesh& m, int group, std::string& colors) {
    std::map<std::array<uint8_t, 3>, int> number; std::string o; char b[200]; std::vector<int> at(m.pos.size());
    colors = "<m:colorgroup id=\"" + std::to_string(group) + "\">\n";
    for (size_t i = 0; i < m.pos.size(); ++i) {
        std::array<uint8_t, 3> c = m.paint[i]; for (auto& v : c) v = (uint8_t)((v >> 2) * 255 / 63);
        const auto r = number.emplace(c, (int)number.size()); at[i] = r.first->second; if (!r.second) continue;
        std::snprintf(b, sizeof b, "<m:color color=\"#%02X%02X%02X\"/>\n", c[0], c[1], c[2]); colors += b;
    }
    colors += "</m:colorgroup>\n";
    for (size_t i = 0; i + 2 < m.tri.size(); i += 3) {
        const int *t = &m.tri[i];
        if (!m.bare.empty() && m.bare[i / 3]) std::snprintf(b, sizeof b, "<triangle v1=\"%d\" v2=\"%d\" v3=\"%d\"/>\n", t[0], t[1], t[2]);   // It has the color of the object.
        else std::snprintf(b, sizeof b, "<triangle v1=\"%d\" v2=\"%d\" v3=\"%d\" pid=\"%d\" p1=\"%d\" p2=\"%d\" p3=\"%d\"/>\n", t[0], t[1], t[2], group, at[(size_t)t[0]], at[(size_t)t[1]], at[(size_t)t[2]]);
        o += b;
    }
    return o;
}
}
