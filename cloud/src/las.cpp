// SPDX-License-Identifier: LGPL-2.1-or-later
// LAS and LAZ files, for example the lidar surveys of the USGS. The library laz-perf removes the compression.
#include "sink.h"
#include <cstring>
#include <fstream>
#include <lazperf/excepts.hpp>
#include <lazperf/lazperf.hpp>
#include <lazperf/readers.hpp>
namespace occucloud {
namespace {
template <class T> T get(const char* p) { T v; std::memcpy(&v, p, sizeof v); return v; }

struct Fields { int cls = -1, flags = -1, rgb = -1, size = 0; bool wide = false; };
Fields fieldsOf(int format) {
    Fields f;
    f.wide = format >= 6;
    f.cls = f.wide ? 16 : 15;
    f.flags = 15;
    switch (format) {
        case 0: f.size = 20; break;
        case 1: f.size = 28; break;
        case 2: f.size = 26; f.rgb = 20; break;
        case 3: f.size = 34; f.rgb = 28; break;
        case 4: f.size = 57; break;
        case 5: f.size = 63; f.rgb = 28; break;
        case 6: f.size = 30; break;
        case 7: f.size = 36; f.rgb = 30; break;
        case 8: f.size = 38; f.rgb = 30; break;
        case 9: f.size = 59; break;
        case 10: f.size = 67; f.rgb = 30; break;
        default: throw Error("This LAS point format is not known: " + std::to_string(format));
    }
    return f;
}

// Length units from the map data: metres for one unit. 0 = not found. -1 = degrees.
void unitsOf(const std::string& wkt, const std::vector<char>& keys, double& flat, double& up) {
    flat = up = 0;
    bool degrees = false;
    // In a WKT 2 text, the unit of the coordinates comes after "CS[". The units before it belong to the ellipsoid and the projection.
    const size_t axes = wkt.find(",CS[");
    for (size_t p = axes == std::string::npos ? 0 : axes; (p = wkt.find("UNIT[", p)) != std::string::npos; p += 5) {
        const size_t c = wkt.find(',', p);
        if (c == std::string::npos) break;
        const double k = std::strtod(wkt.c_str() + c + 1, nullptr);
        const bool angle = p >= 5 && wkt.compare(p - 5, 5, "ANGLE") == 0;
        if (angle || std::fabs(k - 0.0174532925) < 1e-6) { degrees = true; continue; }
        if (!(k > 1e-4 && k < 1e4)) continue;
        if (flat == 0) flat = k;
        up = k;
    }
    const bool projected = wkt.find("PROJCS[") != std::string::npos || wkt.find("PROJCRS[") != std::string::npos || wkt.find("PROJECTEDCRS[") != std::string::npos;
    if (!wkt.empty() && degrees && !projected) flat = -1;
    auto code = [](int v) { return v == 9001 ? 1.0 : v == 9002 ? 0.3048 : v == 9003 ? 1200.0 / 3937.0 : 0.0; };
    if (wkt.empty()) {   // Older files have number keys (GeoTIFF).
        int model = 0;
        for (size_t i = 8; i + 8 <= keys.size(); i += 8) {
            const int id = get<uint16_t>(&keys[i]), where = get<uint16_t>(&keys[i + 2]), v = get<uint16_t>(&keys[i + 6]);
            if (where) continue;
            if (id == 1024) model = v;
            if (id == 3076) flat = code(v);
            if (id == 4099) up = code(v);
        }
        if (model == 2) flat = -1;
    }
    if (up == 0) up = std::max(0.0, flat);
}
}

void readLas(const std::string& path, Sink& s, LoadInfo& info, Task& t) {
    try {
        lazperf::reader::named_file f(path);
        const lazperf::header14 h = f.header();
        const uint64_t n = f.pointCount();
        const int format = h.point_format_id & 0x3f;
        const Fields at = fieldsOf(format);
        const size_t len = h.point_record_length;
        std::ifstream raw(path, std::ios::binary | std::ios::ate);
        const uint64_t bytes = uint64_t(raw.tellg());
        const bool packed = f.lazVlr().valid();
        if (n == 0) throw Error("The file has no points.");
        if (len < size_t(at.size) || h.point_offset >= bytes) throw Error("The file is damaged.");
        if (packed && (format == 4 || format == 5 || format > 8)) throw Error("LAZ point format " + std::to_string(format) + " has waveforms. OccuCAD cannot read it. Change it to format 6 or 7.");
        if (!packed && n > (bytes - h.point_offset) / len) throw Error("The file is not complete.");
        // laz-perf never makes a point from less than some bits. This stops a damaged number of points.
        if (packed && n / 4000 > bytes) throw Error("The file is damaged.");
        info.in_file = size_t(n);
        s.expect(size_t(n));
        info.step = s.step;

        const std::vector<char> w = f.vlrData("LASF_Projection", 2112);
        double flat, up;
        unitsOf(std::string(w.begin(), w.end()), f.vlrData("LASF_Projection", 34735), flat, up);
        double sx = 1, sy = 1, sz = 1;
        if (flat < 0) {     // Degrees. Use metres on a plane around the centre of the file.
            const double lat = (h.miny + h.maxy) / 2 * 3.14159265358979 / 180;
            sy = 111320; sx = sy * std::cos(lat); sz = up > 0 ? up : 1;
            info.note = "The map uses degrees. The sizes are approximate.";
            flat = 1;
        } else if (flat > 0) sz = up / flat;
        info.unit_known = flat > 0;
        info.unit = flat == 0 || std::fabs(flat - 1) < 1e-6 ? "m" : std::fabs(flat - 0.3048) < 1e-9 ? "ft" : std::fabs(flat - 1200.0 / 3937.0) < 1e-9 ? "usft" : "m";
        if (info.unit == "m" && flat > 0) { sx *= flat; sy *= flat; sz *= flat; }

        // Each thread reads its own parts. A point has a fixed place, so the threads do not wait for each other.
        const size_t want = size_t((n + s.step - 1) / s.step), step = s.step;
        s.first = {std::floor((h.minx + h.maxx) / 2 * sx), std::floor((h.miny + h.maxy) / 2 * sy), std::floor(h.minz * sz)};
        if (!std::isfinite(s.first.x + s.first.y + s.first.z)) throw Error("The file is damaged.");
        s.has_first = true;
        s.pos.assign(want, V3{NAN, 0, 0});
        s.cls.assign(want, 0);
        s.state.assign(want, 0);
        std::vector<uint16_t> color(at.rgb >= 0 ? want * 3 : 0);
        std::vector<uint16_t> light(want);
        auto put = [&](const char* p, uint64_t i) {
            if (i % step) return;
            const size_t k = size_t(i / step);
            const double x = (get<int32_t>(p) * h.scale.x + h.offset.x) * sx, y = (get<int32_t>(p + 4) * h.scale.y + h.offset.y) * sy, z = (get<int32_t>(p + 8) * h.scale.z + h.offset.z) * sz;
            s.pos[k] = {float(x - s.first.x), float(y - s.first.y), float(z - s.first.z)};
            const uint8_t c = uint8_t(p[at.cls]);
            s.cls[k] = at.wide ? c : c & 31;
            const bool withheld = at.wide ? (uint8_t(p[at.flags]) & 4) : (c & 128);
            // The survey already knows its bad points: "withheld", class 7 (low noise) and class 18 (high noise).
            if (withheld || s.cls[k] == 7 || s.cls[k] == 18) s.state[k] = kSelected;
            light[k] = get<uint16_t>(p + 12);
            if (at.rgb >= 0) for (int j = 0; j < 3; ++j) color[k * 3 + size_t(j)] = get<uint16_t>(p + at.rgb + 2 * j);
        };
        if (!packed) {
            constexpr size_t kPiece = 50000;
            parallel(t, size_t(n), [&](size_t a, size_t b) {
                std::ifstream in(path, std::ios::binary);
                std::vector<char> buf((b - a) * len);
                in.seekg(std::streamoff(h.point_offset + uint64_t(a) * len));
                if (!in.read(buf.data(), std::streamsize(buf.size()))) throw Error("The file is not complete.");
                for (size_t i = a; i < b; ++i) put(&buf[(i - a) * len], i);
            }, kPiece);
        } else {
            struct Chunk { uint64_t first, count, offset, size; };
            std::vector<Chunk> chunks;
            const lazperf::laz_vlr v = f.lazVlr();
            raw.seekg(std::streamoff(h.point_offset));
            int64_t table = 0;
            raw.read(reinterpret_cast<char*>(&table), 8);
            uint32_t head[2] = {};
            if (table <= 0 || uint64_t(table) + 8 > bytes) throw Error("The file is not complete.");
            raw.seekg(table);
            raw.read(reinterpret_cast<char*>(head), 8);
            if (!raw || head[1] == 0 || head[1] > n) throw Error("The file is damaged.");
            const bool variable = v.chunk_size == UINT32_MAX;
            std::vector<char> rest(size_t(bytes - uint64_t(raw.tellg())));
            raw.read(rest.data(), std::streamsize(rest.size()));
            size_t used = 0;
            auto next = [&](unsigned char* out, size_t c) {   // After the end, laz-perf gets zeros.
                for (size_t i = 0; i < c; ++i) out[i] = used < rest.size() ? uint8_t(rest[used++]) : 0;
            };
            const std::vector<lazperf::chunk> list = lazperf::decompress_chunk_table(next, head[1], variable);
            uint64_t first = 0, pos = h.point_offset + 8;
            for (const lazperf::chunk& c : list) {
                const uint64_t count = variable ? c.count : std::min<uint64_t>(v.chunk_size, n - first);
                if (first + count > n || pos + c.offset > uint64_t(table)) throw Error("The file is damaged.");
                if (count) chunks.push_back({first, count, pos, c.offset});
                first += count;
                pos += c.offset;
            }
            if (first != n) throw Error("The file is not complete.");
            parallel(t, chunks.size(), [&](size_t a, size_t b) {
                std::ifstream in(path, std::ios::binary);
                std::vector<char> buf, p(len);
                for (size_t c = a; c < b; ++c) {
                    if (t.stop) return;
                    // After the end of the data, laz-perf gets zeros. Then a file that is too short gives bad points, not a crash.
                    const Chunk& k = chunks[c];
                    buf.assign(size_t(k.size), 0);
                    in.seekg(std::streamoff(k.offset));
                    if (!in.read(buf.data(), std::streamsize(k.size))) throw Error("The file is not complete.");
                    size_t got = 0;
                    auto cb = [&](unsigned char* out, size_t m) {
                        const size_t left = std::min(m, buf.size() - got);
                        std::memcpy(out, buf.data() + got, left);
                        std::memset(out + left, 0, m - left);
                        got += left;
                    };
                    auto d = lazperf::build_las_decompressor(cb, format, int(len) - at.size);
                    if (!d) throw Error("This LAZ point format is not known.");
                    for (uint64_t i = 0; i < k.count; ++i) { d->decompress(p.data()); put(p.data(), k.first + i); }
                }
            }, 1);
        }
        // Color: 16 bits. Some programs write only 8 bits.
        const uint16_t most = color.empty() ? 0 : *std::max_element(color.begin(), color.end());
        if (most > 0) {
            const int shift = most > 255 ? 8 : 0;
            s.rgb.resize(want);
            for (size_t k = 0; k < want; ++k) s.rgb[k] = {uint8_t(color[k * 3] >> shift), uint8_t(color[k * 3 + 1] >> shift), uint8_t(color[k * 3 + 2] >> shift)};
        }
        info.format = packed ? "LAZ" : "LAS";
    } catch (const lazperf::error& e) {
        throw Error(std::string("The LAZ file is damaged or not supported: ") + e.what());
    } catch (const std::bad_alloc&) {
        throw Error("There is not sufficient memory for this file.");
    }
}
}
