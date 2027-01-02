// SPDX-License-Identifier: LGPL-2.1-or-later
#include "combine.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <manifold/manifold.h>
namespace occuclay {
namespace {
using manifold::Manifold;
using manifold::MeshGL;
// colored: each corner also has a color, and 1 if it is from clay with paint. The library calculates the colors at the new corners.
Manifold toManifold(const Part& p, bool colored) {
    const bool paint = colored && !p.mesh.tint.empty() && (p.separate || p.how != Join::Cut);   // The wall of a cut gets the color of the solid.
    MeshGL g; g.numProp = colored ? 7 : 3; g.vertProperties.reserve(p.mesh.pos.size() * g.numProp);
    for (size_t i = 0; i < p.mesh.pos.size(); ++i) {
        const V3& v = p.mesh.pos[i]; for (float x : {v.x, v.y, v.z}) g.vertProperties.push_back(x);
        if (colored) { for (size_t k = 0; k < 3; ++k) g.vertProperties.push_back(paint ? float(p.mesh.tint[i][k]) : 0.f); g.vertProperties.push_back(paint ? 1.f : 0.f); }
    }
    g.triVerts = p.mesh.tri;
    g.Merge();                                              // The faces of a solid have their own corners on a common edge.
    Manifold m(g);
    if (m.Status() != Manifold::Error::NoError) throw Error(p.solid ? "The surface of a solid is not closed, so the app cannot combine it." : "The surface of the clay is not closed, so the app cannot combine it.");
    return m;
}
Mesh fromManifold(const Manifold& m) {
    const MeshGL g = m.GetMeshGL(); Mesh o; o.pos.resize(g.NumVert()); o.tri = g.triVerts;
    for (size_t i = 0; i < o.pos.size(); ++i) { const float* v = &g.vertProperties[i * g.numProp]; o.pos[i] = {v[0], v[1], v[2]}; }
    if (g.numProp == 7) {
        bool any = false; o.tint.resize(o.pos.size()); o.bare.resize(o.tri.size() / 3);
        for (size_t i = 0; i < o.pos.size(); ++i) { const float* v = &g.vertProperties[i * 7]; if (v[6] < 0.5f) continue; for (size_t k = 0; k < 3; ++k) o.tint[i][k] = uint8_t(std::clamp(v[3 + k] + 0.5f, 0.f, 255.f)); o.tint[i][3] = 255; any = true; }
        for (size_t t = 0; t < o.bare.size(); ++t) o.bare[t] = !(o.tint[o.tri[3 * t]][3] && o.tint[o.tri[3 * t + 1]][3] && o.tint[o.tri[3 * t + 2]][3]);
        if (!any) { o.tint.clear(); o.bare.clear(); }
    }
    // The library gives a corner for each original mesh. Join the corners that are the same.
    if (!g.mergeFromVert.empty()) {
        std::vector<uint32_t> to(o.pos.size()); for (size_t i = 0; i < to.size(); ++i) to[i] = uint32_t(i);
        for (size_t i = 0; i < g.mergeFromVert.size(); ++i) to[g.mergeFromVert[i]] = g.mergeToVert[i];
        if (!o.tint.empty()) for (size_t i = 0; i < to.size(); ++i) { size_t k = i; while (to[k] != k) k = to[k]; if (!o.tint[k][3]) o.tint[k] = o.tint[i]; }   // A corner at the border of the paint keeps the paint. "bare" has the other side.
        std::vector<uint32_t> now(o.pos.size()); uint32_t n = 0;
        for (size_t i = 0; i < to.size(); ++i) if (to[i] == i) { now[i] = n; if (!o.tint.empty()) o.tint[n] = o.tint[i]; o.pos[n++] = o.pos[i]; }
        for (uint32_t& t : o.tri) { uint32_t k = t; while (to[k] != k) k = to[k]; t = now[k]; }
        o.pos.resize(n); if (!o.tint.empty()) o.tint.resize(n);
    }
    return o;
}
}

Combination combine(const std::vector<Part>& parts, const std::atomic<bool>& stop, std::atomic<float>& progress) {
    struct Now { std::vector<int> parts; Manifold m; bool changed; };
    std::vector<Now> now; Combination out; size_t done = 0; const bool colored = std::any_of(parts.begin(), parts.end(), [](const Part& p) { return !p.mesh.tint.empty(); });
    const auto next = [&] { if (stop) throw Error("Stopped."); progress = float(done++) / float(parts.size() * 2 + 1); };
    for (const Part& p : parts) if (p.solid) { next(); now.push_back({{p.id}, toManifold(p, colored), false}); }
    for (const Part& p : parts) if (!p.solid) {
        next(); const Manifold clay = toManifold(p, colored);
        if (p.separate) { now.push_back({{p.id}, clay, false}); continue; }
        std::vector<size_t> touched; std::vector<Manifold> common;
        const auto box = clay.BoundingBox();
        for (size_t i = 0; i < now.size(); ++i) if (now[i].m.BoundingBox().DoesOverlap(box)) {
            const Manifold c = now[i].m ^ clay; if (stop) throw Error("Stopped.");
            if (c.NumTri() && c.Volume() > 1e-6) { touched.push_back(i); common.push_back(c); }
        }
        next();
        if (p.how != Join::Add) {
            if (touched.empty()) out.unused.push_back(p.id);
            for (size_t k = 0; k < touched.size(); ++k) { Now& o = now[touched[k]]; o.m = p.how == Join::Cut ? o.m - clay : common[k]; o.parts.push_back(p.id); o.changed = true; }
        } else {
            Now o{{}, clay, !touched.empty()};
            for (size_t i : touched) { o.m += now[i].m; o.parts.insert(o.parts.end(), now[i].parts.begin(), now[i].parts.end()); }
            o.parts.push_back(p.id);
            for (size_t k = touched.size(); k-- > 1;) now.erase(now.begin() + std::ptrdiff_t(touched[k]));
            if (touched.empty()) now.push_back(std::move(o)); else now[touched[0]] = std::move(o);
        }
    }
    for (Now& o : now) {
        if (stop) throw Error("Stopped.");
        if (o.m.Status() != Manifold::Error::NoError) throw Error("The app cannot combine these objects.");
        if (o.m.NumTri() == 0) continue;                    // The clay removed all of it.
        out.objects.push_back({o.parts, o.changed, o.changed ? fromManifold(o.m) : Mesh()});
    }
    return out;
}

Mesh readPly(const std::string& path) {
    struct File { FILE* f; ~File() { if (f) std::fclose(f); } } in{std::fopen(path.c_str(), "rb")};
    const auto fail = [] { throw Error("The app cannot read the triangles."); };
    if (!in.f) fail();
    char line[256]; size_t points = 0, faces = 0, bytes = 0, color = 0; bool vertex = false, ok = false, bare = false; std::string list;
    while (std::fgets(line, sizeof line, in.f)) {
        const std::string s(line, std::strcspn(line, "\r\n"));
        if (s == "end_header") { ok = true; break; }
        if (std::sscanf(line, "element vertex %zu", &points) == 1) vertex = true;
        else if (std::sscanf(line, "element face %zu", &faces) == 1) vertex = false;
        else if (s.rfind("format ", 0) == 0 && s != "format binary_little_endian 1.0") fail();
        else if (s.rfind("property ", 0) == 0) { if (s == "property uchar red") color = bytes; if (s == "property uchar bare") bare = true; else if (vertex) bytes += s.rfind("property uchar", 0) == 0 ? 1 : 4; else list = s; }
    }
    if (!ok || bytes < 12 || points > (1u << 28) || faces > (1u << 28) || list.rfind("property list uchar", 0) != 0) fail();
    Mesh m; std::vector<char> row(bytes);
    for (size_t i = 0; i < points; ++i) { if (std::fread(row.data(), 1, bytes, in.f) != bytes) fail(); V3 p; std::memcpy(&p, row.data(), 12); m.pos.push_back(p); if (color && color + 3 <= bytes) { Rgba c{0, 0, 0, 255}; std::memcpy(c.data(), &row[color], 3); m.tint.push_back(c); } }
    for (size_t i = 0; i < faces; ++i) {
        unsigned char b[14]; const size_t one = bare ? 14 : 13; if (std::fread(b, 1, one, in.f) != one || b[0] != 3) fail();
        if (bare) m.bare.push_back(b[13]);
        uint32_t t[3]; std::memcpy(t, b + 1, 12);
        for (uint32_t k : t) { if (k >= points) fail(); m.tri.push_back(k); }
    }
    return m;
}

void writePly(const Mesh& m, const std::string& path) {
    std::string o = "ply\nformat binary_little_endian 1.0\ncomment OccuCAD. Unit: millimetre\nelement vertex " + std::to_string(m.pos.size()) + "\nproperty float x\nproperty float y\nproperty float z\n" + (m.tint.empty() ? "" : "property uchar red\nproperty uchar green\nproperty uchar blue\n") + "element face " + std::to_string(m.tri.size() / 3) + "\nproperty list uchar int vertex_indices\n" + (m.bare.empty() ? "" : "property uchar bare\n") + "end_header\n";
    for (size_t i = 0; i < m.pos.size(); ++i) { o.append(reinterpret_cast<const char*>(&m.pos[i]), 12); if (!m.tint.empty()) o.append(reinterpret_cast<const char*>(m.tint[i].data()), 3); }
    for (size_t i = 0; i < m.tri.size(); i += 3) { o += char(3); o.append(reinterpret_cast<const char*>(&m.tri[i]), 12); if (!m.bare.empty()) o += char(m.bare[i / 3]); }
    FILE* f = std::fopen(path.c_str(), "wb");
    const bool ok = f && std::fwrite(o.data(), 1, o.size(), f) == o.size();
    if ((f && std::fclose(f)) || !ok) throw Error("The app cannot write the file.");
}

void mixTint(Mesh& m, const Rgba& base) { for (Rgba& c : m.tint) { for (size_t i = 0; i < 3; ++i) c[i] = uint8_t((int(c[i]) * c[3] + int(base[i]) * (255 - c[3]) + 127) / 255); c[3] = 255; } }

void sharpNormals(Mesh& m, float degrees) {
    const float limit = std::cos(degrees * 3.14159265f / 180); const size_t n = m.tri.size() / 3;
    std::vector<V3> face(n); std::vector<uint32_t> first(m.pos.size() + 1, 0), at(m.tri.size());
    for (size_t t = 0; t < n; ++t) { const V3 a = m.pos[m.tri[t * 3]]; face[t] = (m.pos[m.tri[t * 3 + 1]] - a).cross(m.pos[m.tri[t * 3 + 2]] - a); }
    for (uint32_t v : m.tri) ++first[v + 1];
    for (size_t i = 1; i < first.size(); ++i) first[i] += first[i - 1];
    std::vector<uint32_t> fill(first.begin(), first.end() - 1);
    for (size_t c = 0; c < m.tri.size(); ++c) at[fill[m.tri[c]]++] = uint32_t(c / 3);
    Mesh o; o.pos.reserve(m.tri.size()); o.normal.reserve(m.tri.size()); o.tri.reserve(m.tri.size());
    for (size_t c = 0; c < m.tri.size(); ++c) {
        const uint32_t v = m.tri[c]; const V3 f = face[c / 3]; const float l = f.length(); V3 s;
        for (uint32_t k = first[v]; k < first[v + 1]; ++k) { const V3 g = face[at[k]]; if (g.dot(f) >= limit * l * g.length()) s = s + g; }
        const float q = s.length(); o.pos.push_back(m.pos[v]); o.normal.push_back(q > 0 ? s * (1 / q) : V3{0, 0, 1}); o.tri.push_back(uint32_t(c)); if (!m.tint.empty()) o.tint.push_back(!m.bare.empty() && m.bare[c / 3] ? Rgba{} : m.tint[v]);
    }
    m = std::move(o);
}
}
