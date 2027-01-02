// SPDX-License-Identifier: LGPL-2.1-or-later
// The data of the clay for a file:
// "OCLY", version, step, origin, number of blocks, number of full blocks, the keys, then the values.
// After that, versions 2 and 3 have: a name of four letters, the number of bytes, and the data. "HOLL": the wall, and 7 numbers for each opening. "MASK": the keys of its blocks, then the values. "TINT": the keys, then the paint: all red values, then green, blue and the opacity.
// Each value is the difference from the value that its neighbours predict. All low bytes come first, then all high bytes. Thus the data compresses well.
// Version 3 is for large clay. It has a lower precision, and many parts: each part is such data, with some of the blocks.
#include "clay.h"
#include "reader.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
namespace occuclay {
namespace {
int dropOf(uint32_t format) { return format == 3 ? 8 : 5; }   // The file keeps 1/256 of a grid step, or 1/32 for a large sculpture.
template <class T> void push(std::vector<uint8_t>& o, T v) { uint8_t b[sizeof v]; std::memcpy(b, &v, sizeof v); o.insert(o.end(), b, b + sizeof v); }
int predict(const int* v, int x, int y, int z) {
    const auto at = [&](int a, int b, int c) { return a < 0 || b < 0 || c < 0 ? 0 : v[c * kNN + b * kN + a]; };
    if (!y && !z) return at(x - 1, 0, 0);
    if (!z) return at(x - 1, y, 0) + at(x, y - 1, 0) - at(x - 1, y - 1, 0);
    if (!x) return y ? at(0, y - 1, z) + at(0, y, z - 1) - at(0, y - 1, z - 1) : at(0, 0, z - 1);
    if (!y) return at(x - 1, 0, z) + at(x, 0, z - 1) - at(x - 1, 0, z - 1);
    return at(x - 1, y, z) + at(x, y - 1, z) + at(x, y, z - 1) - at(x - 1, y - 1, z) - at(x - 1, y, z - 1) - at(x, y - 1, z - 1) + at(x - 1, y - 1, z - 1);
}
Key partOf(Key k) { const I3 c = cellOf(k); return keyOf(c.x >> 4, c.y >> 4, c.z >> 4); }
}
std::vector<uint8_t> Clay::write(std::vector<Key> part, std::vector<Key> solid, uint32_t version, bool rest) const {
    const int drop = dropOf(version);
    std::sort(part.begin(), part.end()); std::sort(solid.begin(), solid.end());
    std::vector<uint8_t> o{'O', 'C', 'L', 'Y'};
    push(o, version); push(o, step); push(o, origin.x); push(o, origin.y); push(o, origin.z); push(o, uint32_t(part.size())); push(o, uint32_t(solid.size()));
    for (Key k : part) push(o, k);
    for (Key k : solid) push(o, k);
    const size_t at = o.size(), n = part.size() * kN * kNN;
    o.resize(at + 2 * n);
    size_t w = at;
    for (Key k : part) {
        const Block& b = *blocks.find(k)->second; int v[kN * kNN];
        for (int i = 0; i < kN * kNN; ++i) v[i] = (b.v[i] + (1 << (drop - 1))) >> drop;
        for (int i = 0; i < kN * kNN; ++i, ++w) { const int d = v[i] - predict(v, i % kN, i / kN % kN, i / kNN); const uint32_t z = d < 0 ? uint32_t(-d) * 2 - 1 : uint32_t(d) * 2; o[w] = uint8_t(z); o[w + n] = uint8_t(z >> 8); }
    }
    if (rest && hollow.wall > 0) {
        o.insert(o.end(), {'H', 'O', 'L', 'L'}); push(o, uint32_t(4 + hollow.holes.size() * 28)); push(o, hollow.wall);
        for (const Hole& h : hollow.holes) for (float v : {h.at.x, h.at.y, h.at.z, h.into.x, h.into.y, h.into.z, h.radius}) push(o, v);
    }
    std::vector<Key> k; if (!mask.empty()) for (Key q : part) if (mask.count(q)) k.push_back(q);   // The mask is only in blocks with a surface.
    if (!k.empty()) {
        o.insert(o.end(), {'M', 'A', 'S', 'K'}); push(o, uint32_t(k.size() * (8 + kN * kNN)));
        for (Key q : k) push(o, q);
        for (Key q : k) { const Shade& s = *mask.find(q)->second; o.insert(o.end(), s.v, s.v + kN * kNN); }
    }
    k.clear(); if (!tints.empty()) for (Key q : part) if (tints.count(q)) k.push_back(q);
    if (!k.empty()) {
        o.insert(o.end(), {'T', 'I', 'N', 'T'}); push(o, uint32_t(k.size() * (8 + sizeof(Tint))));
        for (Key q : k) push(o, q);
        for (int c = 0; c < 4; ++c) for (Key q : k) for (const auto& v : tints.find(q)->second->v) o.push_back(v[c]);
    }
    return o;
}
std::vector<uint8_t> Clay::save() const {
    std::vector<Key> part, solid; for (auto& [k, b] : blocks) (b == full() ? solid : part).push_back(k);
    return write(std::move(part), std::move(solid), std::min(2u, format()), true);
}
void Clay::saveParts(const std::function<std::vector<uint8_t>(const std::vector<uint8_t>&)>& compress, const std::function<void(const std::vector<uint8_t>&)>& out) {
    if (packs_.empty()) { unsaved_.clear(); for (auto& b : blocks) unsaved_.insert(partOf(b.first)); }
    const std::vector<Key> list(unsaved_.begin(), unsaved_.end());
    for (Key q : list) {                         // Only the parts that changed after the last call
        const I3 c = cellOf(q); std::vector<Key> part, solid;
        for (int i = 0; i < 4096; ++i) { const Key k = keyOf(c.x * 16 + (i & 15), c.y * 16 + (i >> 4 & 15), c.z * 16 + (i >> 8)); if (const auto it = blocks.find(k); it != blocks.end()) (it->second == full() ? solid : part).push_back(k); }
        if (part.empty() && solid.empty()) packs_.erase(q); else packs_[q] = compress(write(std::move(part), std::move(solid), 3, false));
        unsaved_.erase(q);
    }
    for (auto& p : packs_) out(p.second);
    out(compress(write({}, {}, 3, true)));
}
void Clay::load(const uint8_t* p, size_t size) { bool first = true; load([&](std::vector<uint8_t>& o) { if (!first) return false; first = false; o.assign(p, p + size); return true; }); }
void Clay::load(const std::function<bool(std::vector<uint8_t>&)>& next) {
    Blocks m; Hollow hole; Shades shades; Tints paint; float s = 0; V3 o; std::vector<uint8_t> d; bool first = true;
    while (next(d)) { float s1; V3 o1; read(d.data(), d.size(), m, hole, shades, paint, s1, o1); if (!first && (s1 != s || !(o1 == o))) throw Error("The data of the sculpture is damaged."); s = s1; o = o1; first = false; }
    if (first) throw Error("The data of the sculpture is damaged.");
    clear(); step = s; origin = o; blocks = std::move(m); hollow = std::move(hole); mask = std::move(shades); tints = std::move(paint); allChanged();
}
void Clay::read(const uint8_t* p, size_t size, Blocks& m, Hollow& hole, Shades& shades, Tints& paint, float& s, V3& o) {
    const auto bad = [] { throw Error("The data of the sculpture is damaged."); };
    if (size < 32 || std::memcmp(p, "OCLY", 4)) bad();
    const auto get = [&](size_t at, auto& v) { std::memcpy(&v, p + at, sizeof v); };
    uint32_t version, np, ns; get(4, version); get(8, s); get(12, o.x); get(16, o.y); get(20, o.z); get(24, np); get(28, ns);
    if (version < 1 || version > 3) throw Error("A newer version of the app made this sculpture.");
    if (!(s > 1e-6f && s < 1e6f) || !(std::fabs(o.x) + std::fabs(o.y) + std::fabs(o.z) < 1e9f)) bad();
    const size_t n = size_t(np) * kN * kNN;
    if (np > 400000 || ns > 4000000 || size < 32 + (size_t(np) + ns) * 8 + 2 * n || (version == 1 && size != 32 + (size_t(np) + ns) * 8 + 2 * n)) bad();
    const int drop = dropOf(version), most = 4 << (13 - drop); size_t at = 32, r = 32 + (size_t(np) + ns) * 8;
    for (uint32_t b = 0; b < np; ++b, at += 8) {
        Key k; get(at, k); int v[kN * kNN]; auto q = std::make_shared<Block>();
        for (int i = 0; i < kN * kNN; ++i, ++r) {
            const int z = p[r] | p[r + n] << 8; v[i] = std::clamp(predict(v, i % kN, i / kN % kN, i / kNN) + (z & 1 ? -(z + 1) / 2 : z / 2), -most, most);
            q->v[i] = int16_t(std::clamp(v[i] * (1 << drop), -32767, 32767));
        }
        m[k] = q;
    }
    for (uint32_t b = 0; b < ns; ++b, at += 8) { Key k; get(at, k); m[k] = full(); }
    for (at = 32 + (size_t(np) + ns) * 8 + 2 * n; at < size;) {
        uint32_t bytes; if (size - at < 8) bad(); get(at + 4, bytes); if (size - at - 8 < bytes) bad();
        if (!std::memcmp(p + at, "MASK", 4)) {
            const size_t one = 8 + kN * kNN, all = bytes / one; if (bytes % one) bad();
            for (size_t i = 0; i < all; ++i) { Key k; get(at + 8 + i * 8, k); auto q = std::make_shared<Shade>(); std::memcpy(q->v, p + at + 8 + all * 8 + i * kN * kNN, kN * kNN); if (m.count(k)) shades[k] = q; }
            at += 8 + bytes; continue;
        }
        if (!std::memcmp(p + at, "TINT", 4)) {
            const size_t one = 8 + sizeof(Tint), all = bytes / one, n1 = sizeof(Tint) / 4; if (bytes % one) bad();
            for (size_t i = 0; i < all; ++i) {
                Key k; get(at + 8 + i * 8, k); if (!m.count(k)) continue;
                auto q = std::make_shared<Tint>(); for (size_t c = 0; c < 4; ++c) for (size_t j = 0; j < n1; ++j) q->v[j][c] = p[at + 8 + all * 8 + (c * all + i) * n1 + j];
                paint[k] = q;
            }
            at += 8 + bytes; continue;
        }
        if (std::memcmp(p + at, "HOLL", 4)) throw Error("A newer version of the app made this sculpture.");
        if (bytes < 4 || (bytes - 4) % 28 || bytes > 4 + 200 * 28) bad();
        get(at + 8, hole.wall); hole.holes.resize((bytes - 4) / 28);
        for (size_t i = 0; i < hole.holes.size(); ++i) { Hole& h = hole.holes[i]; float v[7]; get(at + 12 + i * 28, v); for (float x : v) if (!(std::fabs(x) < 1e9f)) bad(); h = {{v[0], v[1], v[2]}, {v[3], v[4], v[5]}, v[6]}; if (!(std::fabs(h.into.length() - 1) < 1e-2f) || !(h.radius >= 1.4f * s && h.radius < 1e6f)) bad(); }
        if (!(hole.wall >= 1.9f * s && hole.wall <= 130 * s)) bad();
        at += 8 + bytes;
    }
}

namespace {
constexpr char kLetters[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
struct File { FILE* f; File(const std::string& path, const char* mode) : f(std::fopen(path.c_str(), mode)) {} ~File() { if (f) std::fclose(f); } };
}
void writeBase64(const std::vector<uint8_t>& d, const std::string& path) {
    File out(path, "wb"); bool good = out.f; std::string t;
    for (size_t i = 0; i < d.size() && good; i += 3) {
        const size_t n = std::min<size_t>(3, d.size() - i); const uint32_t v = uint32_t(d[i]) << 16 | (n > 1 ? uint32_t(d[i + 1]) << 8 : 0) | (n > 2 ? d[i + 2] : 0);
        t += kLetters[v >> 18]; t += kLetters[v >> 12 & 63]; t += n > 1 ? kLetters[v >> 6 & 63] : '='; t += n > 2 ? kLetters[v & 63] : '=';
        if (t.size() > 1 << 20) { good = std::fwrite(t.data(), 1, t.size(), out.f) == t.size(); t.clear(); }
    }
    good = good && std::fwrite(t.data(), 1, t.size(), out.f) == t.size() && std::fflush(out.f) == 0;
    if (!good) throw Error("The app cannot write the sculpture. Possibly the storage is full.");
}
std::vector<uint8_t> readBase64(const std::string& path) {
    static const std::vector<int> value = [] { std::vector<int> v(256, -1); for (int i = 0; i < 64; ++i) v[size_t(kLetters[i])] = i; return v; }();
    File in(path, "rb"); if (!in.f) throw Error("The app cannot read the sculpture.");
    std::vector<uint8_t> o; std::vector<unsigned char> t(1 << 20); uint32_t v = 0; int bits = 0;
    for (size_t n; (n = std::fread(t.data(), 1, t.size(), in.f)) > 0;) for (size_t i = 0; i < n; ++i) { const int q = value[t[i]]; if (q < 0) continue; v = v << 6 | uint32_t(q); if ((bits += 6) >= 8) { bits -= 8; o.push_back(uint8_t(v >> bits)); } }
    return o;
}
}
