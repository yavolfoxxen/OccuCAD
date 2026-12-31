// SPDX-License-Identifier: LGPL-2.1-or-later
// LAS and LAZ files, for example the lidar surveys of the USGS. The library laz-perf removes the compression.
#include "sink.h"
#include <cstring>
#include <filesystem>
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

void readLas(const std::string& path, Sink& s, LoadInfo& info, FileIndex& index, Task& t) {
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

        double x0 = h.minx * sx, x1 = h.maxx * sx, y0 = h.miny * sy, y1 = h.maxy * sy;
        if (s.crop) { x0 = std::max(x0, s.lo.x); x1 = std::min(x1, s.hi.x); y0 = std::max(y0, s.lo.y); y1 = std::min(y1, s.hi.y); }
        s.first = {std::floor((x0 + x1) / 2), std::floor((y0 + y1) / 2), std::floor(h.minz * sz)};
        if (!std::isfinite(s.first.x + s.first.y + s.first.z)) throw Error("The file is damaged.");
        s.has_first = true;
        std::vector<uint16_t> color;
        auto room = [&](size_t want) {
            s.pos.assign(want, V3{NAN, 0, 0});
            s.cls.assign(want, 0);
            s.state.assign(want, 0);
            if (at.rgb >= 0) color.assign(want * 3, 0);
        };
        auto put = [&](const char* p, size_t k) {
            const double x = (get<int32_t>(p) * h.scale.x + h.offset.x) * sx, y = (get<int32_t>(p + 4) * h.scale.y + h.offset.y) * sy, z = (get<int32_t>(p + 8) * h.scale.z + h.offset.z) * sz;
            s.pos[k] = {float(x - s.first.x), float(y - s.first.y), float(z - s.first.z)};
            const uint8_t c = uint8_t(p[at.cls]);
            s.cls[k] = at.wide ? c : c & 31;
            const bool withheld = at.wide ? (uint8_t(p[at.flags]) & 4) : (c & 128);
            // The survey already knows its bad points: "withheld", class 7 (low noise) and class 18 (high noise).
            if (withheld || s.cls[k] == 7 || s.cls[k] == 18) s.state[k] = kSelected;
            if (at.rgb >= 0) for (int j = 0; j < 3; ++j) color[k * 3 + size_t(j)] = get<uint16_t>(p + at.rgb + 2 * j);
        };
        // The parts of the file. A thread can read each part without the other parts.
        struct Chunk { uint64_t first, count, offset, size; };
        std::vector<Chunk> chunks;
        if (!packed) {
            constexpr uint64_t kPiece = 50000;
            for (uint64_t i = 0; i < n; i += kPiece) {
                const uint64_t c = std::min(kPiece, n - i);
                chunks.push_back({i, c, h.point_offset + i * len, c * len});
            }
        } else {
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
        }
        // Calls f(record, number in the file) for each point of a part.
        auto each = [&](const Chunk& k, auto f) {
            std::ifstream in(path, std::ios::binary);
            std::vector<char> buf(size_t(k.size), 0), p(len);
            in.seekg(std::streamoff(k.offset));
            if (!in.read(buf.data(), std::streamsize(k.size))) throw Error("The file is not complete.");
            if (!packed) { for (uint64_t i = 0; i < k.count; ++i) f(&buf[size_t(i) * len], k.first + i); return; }
            // After the end of the data, laz-perf gets some zeros. Then a file that is too short gives an error or bad points, not a crash.
            size_t got = 0, over = 0;
            auto cb = [&](unsigned char* out, size_t m) {
                const size_t left = std::min(m, buf.size() - got);
                if ((over += m - left) > 4096) throw Error("The file is damaged.");
                std::memcpy(out, buf.data() + got, left);
                std::memset(out + left, 0, m - left);
                got += left;
            };
            auto d = lazperf::build_las_decompressor(cb, format, int(len) - at.size);
            if (!d) throw Error("This LAZ point format is not known.");
            for (uint64_t i = 0; i < k.count; ++i) { d->decompress(p.data()); f(p.data(), k.first + i); }
        };
        std::error_code none;
        const int64_t time = int64_t(std::filesystem::last_write_time(path, none).time_since_epoch().count());
        const bool same = index.path == path && index.bytes == int64_t(bytes) && index.time == time && index.boxes.size() == chunks.size();
        std::vector<std::array<int32_t, 4>> boxes(chunks.size(), {INT32_MAX, INT32_MAX, INT32_MIN, INT32_MIN});
        auto measure = [](std::array<int32_t, 4>& b, const char* p) {
            const int32_t x = get<int32_t>(p), y = get<int32_t>(p + 4);
            b = {std::min(b[0], x), std::min(b[1], y), std::max(b[2], x), std::max(b[3], y)};
        };
        if (!s.crop) {
            // A point has a fixed place, so the threads do not wait for each other.
            const size_t step = s.step;
            room(size_t((n + step - 1) / step));
            parallel(t, chunks.size(), [&](size_t c, size_t) {
                std::array<int32_t, 4> box = boxes[c];
                each(chunks[c], [&](const char* p, uint64_t i) { measure(box, p); if (i % step == 0) put(p, size_t(i / step)); });
                boxes[c] = box;
            }, 1);
        } else {
            // The number of points in the area is not known before the end. If there are too many, keep one point in 2, 4, 8 and so on.
            auto inside = [&](double x, double y) {
                x = (x * h.scale.x + h.offset.x) * sx; y = (y * h.scale.y + h.offset.y) * sy;
                return x >= s.lo.x && x <= s.hi.x && y >= s.lo.y && y <= s.hi.y;
            };
            const size_t used = std::min(len, size_t(at.size));
            struct Part { std::vector<uint32_t> id; std::vector<char> data; };
            std::vector<Part> parts(chunks.size());
            std::mutex lock;
            std::atomic<size_t> gap{1};
            std::vector<size_t> finished;
            size_t total = 0;
            auto thin = [&](size_t c) {
                Part& p = parts[c];
                size_t m = 0;
                for (size_t k = 0; k < p.id.size(); ++k) {
                    if ((chunks[c].first + p.id[k]) % gap) continue;
                    if (m != k) { p.id[m] = p.id[k]; std::memcpy(&p.data[m * used], &p.data[k * used], used); }
                    ++m;
                }
                p.id.resize(m); p.data.resize(m * used);
            };
            parallel(t, chunks.size(), [&](size_t c, size_t) {
                if (same) {      // Does the box of this part touch the area?
                    const auto& b = index.boxes[c];
                    const double x0 = (b[0] * h.scale.x + h.offset.x) * sx, x1 = (b[2] * h.scale.x + h.offset.x) * sx, y0 = (b[1] * h.scale.y + h.offset.y) * sy, y1 = (b[3] * h.scale.y + h.offset.y) * sy;
                    if (std::max(x0, x1) < s.lo.x || std::min(x0, x1) > s.hi.x || std::max(y0, y1) < s.lo.y || std::min(y0, y1) > s.hi.y) return;
                }
                Part& mine = parts[c];
                std::array<int32_t, 4> box = boxes[c];
                each(chunks[c], [&](const char* p, uint64_t i) {
                    measure(box, p);
                    if (i % gap || !inside(get<int32_t>(p), get<int32_t>(p + 4))) return;
                    mine.id.push_back(uint32_t(i - chunks[c].first));
                    mine.data.insert(mine.data.end(), p, p + used);
                    if (mine.id.size() > s.most()) { std::lock_guard<std::mutex> l(lock); thin(c); if (mine.id.size() > s.most()) { gap = gap * 2; thin(c); } }
                });
                boxes[c] = box;
                std::lock_guard<std::mutex> l(lock);
                thin(c);
                finished.push_back(c);
                total += mine.id.size();
                while (total > s.most()) {
                    gap = gap * 2;
                    total = 0;
                    for (size_t q : finished) { thin(q); parts[q].data.shrink_to_fit(); total += parts[q].id.size(); }
                }
            }, 1);
            total = 0;
            for (size_t c = 0; c < parts.size(); ++c) { thin(c); total += parts[c].id.size(); }
            if (!total) throw Error("There are no points in this area.");
            room(total);
            size_t k = 0;
            for (Part& p : parts) {
                for (size_t q = 0; q < p.id.size(); ++q) put(&p.data[q * used], k++);
                p = Part();
            }
            s.step = gap;
        }
        if (!same) {
            index.path = path; index.bytes = int64_t(bytes); index.time = time; index.boxes = std::move(boxes);
        }
        // Color: 16 bits. Some programs write only 8 bits.
        const uint16_t most = color.empty() ? 0 : *std::max_element(color.begin(), color.end());
        if (most > 0) {
            const int shift = most > 255 ? 8 : 0;
            s.rgb.resize(s.pos.size());
            for (size_t k = 0; k < s.rgb.size(); ++k) s.rgb[k] = {uint8_t(color[k * 3] >> shift), uint8_t(color[k * 3 + 1] >> shift), uint8_t(color[k * 3 + 2] >> shift)};
        }
        info.format = packed ? "LAZ" : "LAS";
    } catch (const lazperf::error& e) {
        throw Error(std::string("The LAZ file is damaged or not supported: ") + e.what());
    } catch (const std::bad_alloc&) {
        throw Error("There is not sufficient memory for this file.");
    }
}
}
