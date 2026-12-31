// SPDX-License-Identifier: LGPL-2.1-or-later
// Reads and writes point files. The readers are our own code, from the descriptions of the formats.
#include "sink.h"
#include "tree.h"
#include <charconv>
#include <cstdio>
#include <cstring>
#include <nlohmann/json.hpp>
namespace occucloud {
namespace {
constexpr size_t kBuf = 1u << 20;

// Reads a file with a buffer of 1 MB.
class In {
public:
    In(const std::string& path, Task& t) : t_(t), b_(kBuf) {
        f_ = std::fopen(path.c_str(), "rb");
        if (!f_) throw Error("The app cannot open the file.");
        std::fseek(f_, 0, SEEK_END);
        const off_t n = ftello(f_);
        size_ = n > 0 ? uint64_t(n) : 0;
        std::rewind(f_);
    }
    ~In() { if (f_) std::fclose(f_); }
    In(const In&) = delete;
    uint64_t size() const { return size_; }
    uint64_t left() const { return size_ - read_ + (end_ - at_); }
    int peek() { return at_ < end_ || fill() ? uint8_t(b_[at_]) : -1; }
    int get() { return at_ < end_ || fill() ? uint8_t(b_[at_++]) : -1; }
    void bytes(void* out, size_t n) {
        char* o = static_cast<char*>(out);
        while (n) {
            if (at_ == end_ && !fill()) throw Error("The file is not complete.");
            const size_t k = std::min(n, end_ - at_);
            std::memcpy(o, &b_[at_], k);
            at_ += k; o += k; n -= k;
        }
    }
    void skip(uint64_t n) {
        while (n) {
            if (at_ == end_ && !fill()) throw Error("The file is not complete.");
            const size_t k = size_t(std::min<uint64_t>(n, end_ - at_));
            at_ += k; n -= k;
        }
    }
    template <class T> T value() { T v; bytes(&v, sizeof v); return v; }
    // Gives false at the end of the file.
    bool line(std::string& s) {
        s.clear();
        if (peek() < 0) return false;
        while (at_ < end_ || fill()) {
            const char* p = &b_[at_];
            const char* e = static_cast<const char*>(std::memchr(p, '\n', end_ - at_));
            const size_t k = e ? size_t(e - p) : end_ - at_;
            if (s.size() + k > (64u << 20)) throw Error("This is not a point file.");
            s.append(p, k);
            at_ += k;
            if (e) { ++at_; break; }
        }
        if (!s.empty() && s.back() == '\r') s.pop_back();
        return true;
    }
private:
    bool fill() {
        end_ = std::fread(b_.data(), 1, b_.size(), f_);
        at_ = 0;
        read_ += end_;
        if (size_) t_.at(float(double(read_) / double(size_)));
        return end_ > 0;
    }
    Task& t_;
    std::FILE* f_ = nullptr;
    std::vector<char> b_;
    size_t at_ = 0, end_ = 0;
    uint64_t size_ = 0, read_ = 0;
};

// Reads the next number of a line. A comma, a semicolon and a tab are also separators.
bool number(const char*& p, const char* e, double& v) {
    while (p < e && (*p == ' ' || *p == '\t' || *p == ',' || *p == ';' || *p == '+')) ++p;
    if (p == e) return false;
    const auto r = std::from_chars(p, e, v);
    if (r.ec == std::errc::invalid_argument) return false;
    if (r.ec == std::errc::result_out_of_range) v = NAN;
    p = r.ptr;
    return true;
}
std::string lower(std::string s) { for (char& c : s) c = char(std::tolower(uint8_t(c))); return s; }
std::string ending(const std::string& path) {
    const size_t d = path.find_last_of("./");
    return d == std::string::npos || path[d] == '/' ? "" : lower(path.substr(d + 1));
}
std::string fileName(const std::string& path) { return lower(path.substr(path.find_last_of('/') + 1)); }
std::vector<std::string> words(const std::string& s) {
    std::vector<std::string> out;
    size_t i = 0;
    while (i < s.size()) {
        while (i < s.size() && std::isspace(uint8_t(s[i]))) ++i;
        const size_t a = i;
        while (i < s.size() && !std::isspace(uint8_t(s[i]))) ++i;
        if (i > a) out.push_back(s.substr(a, i - a));
    }
    return out;
}
size_t count(const std::string& s) {
    size_t v = 0;
    const auto r = std::from_chars(s.data(), s.data() + s.size(), v);
    if (r.ec != std::errc() || r.ptr != s.data() + s.size() || v > (1ull << 40)) throw Error("The header of the file is damaged.");
    return v;
}
template <class T> T flip(T v) {
    char* p = reinterpret_cast<char*>(&v);
    std::reverse(p, p + sizeof v);
    return v;
}

// --- PLY ---

struct Type { int size; char kind; };   // i: with sign, u: without sign, f: decimal
Type plyType(const std::string& s) {
    if (s == "char" || s == "int8") return {1, 'i'};
    if (s == "uchar" || s == "uint8") return {1, 'u'};
    if (s == "short" || s == "int16") return {2, 'i'};
    if (s == "ushort" || s == "uint16") return {2, 'u'};
    if (s == "int" || s == "int32") return {4, 'i'};
    if (s == "uint" || s == "uint32") return {4, 'u'};
    if (s == "float" || s == "float32") return {4, 'f'};
    if (s == "double" || s == "float64") return {8, 'f'};
    throw Error("The PLY file has a number type that is not known: " + s);
}
double decode(const char* p, Type t, bool big) {
    auto as = [&](auto v) { std::memcpy(&v, p, sizeof v); return double(big ? flip(v) : v); };
    if (t.kind == 'f') return t.size == 4 ? as(float()) : as(double());
    if (t.size == 1) return t.kind == 'i' ? as(int8_t()) : as(uint8_t());
    if (t.size == 2) return t.kind == 'i' ? as(int16_t()) : as(uint16_t());
    if (t.size == 8) return t.kind == 'i' ? as(int64_t()) : as(uint64_t());
    return t.kind == 'i' ? as(int32_t()) : as(uint32_t());
}
double colorScale(Type t) { return t.kind == 'f' ? 255.0 : t.size == 2 ? 255.0 / 65535.0 : 1.0; }

struct Property { std::string name; Type type; bool list; Type length; int offset; };
struct Element { std::string name; size_t count; std::vector<Property> props; };

void readPly(In& in, Sink& s, LoadInfo& info) {
    std::string l;
    std::string format;
    std::vector<Element> all;
    in.line(l);
    for (int i = 0;; ++i) {
        if (i > 10000 || !in.line(l)) throw Error("The header of the PLY file is not complete.");
        const std::vector<std::string> w = words(l);
        if (w.empty() || w[0] == "comment" || w[0] == "obj_info") {
            if (w.size() == 3 && w[1] == "unit") {
                const std::string u = lower(w[2]);
                std::string unit;
                if (u == "mm" || u == "millimeter" || u == "millimeters" || u == "millimetre" || u == "millimetres") unit = "mm";
                else if (u == "cm" || u == "centimeter" || u == "centimeters" || u == "centimetre" || u == "centimetres") unit = "cm";
                else if (u == "m" || u == "meter" || u == "meters" || u == "metre" || u == "metres") unit = "m";
                else if (u == "in" || u == "inch" || u == "inches") unit = "in";
                else if (u == "ft" || u == "foot" || u == "feet") unit = "ft";
                else if (u == "usft" || u == "us_survey_foot" || u == "us_survey_feet") unit = "usft";
                // Ignore unknown comments so the app can estimate the unit.
                if (!unit.empty()) { info.unit = unit; info.unit_known = true; }
            }
            continue;
        }
        if (w[0] == "end_header") break;
        if (w[0] == "format" && w.size() >= 2) format = w[1];
        else if (w[0] == "element" && w.size() >= 3) all.push_back({w[1], count(w[2]), {}});
        else if (w[0] == "property" && !all.empty() && w.size() >= 3) {
            if (w[1] == "list" && w.size() >= 5) all.back().props.push_back({w[4], plyType(w[3]), true, plyType(w[2]), 0});
            else all.back().props.push_back({w[2], plyType(w[1]), false, {}, 0});
        } else throw Error("The header of the PLY file is damaged.");
    }
    const bool text = format == "ascii", big = format == "binary_big_endian";
    if (!text && !big && format != "binary_little_endian") throw Error("This PLY format is not known: " + format);
    info.format = "PLY";
    for (Element& e : all) {
        bool lists = false;
        int size = 0;
        for (Property& p : e.props) { p.offset = size; size += p.type.size; lists |= p.list; }
        const bool wanted = e.name == "vertex";
        if (text) {
            if (!wanted) { for (size_t i = 0; i < e.count; ++i) if (!in.line(l)) throw Error("The file is not complete."); continue; }
        } else if (!wanted) {   // An element before the points
            if (size == 0 && !e.props.empty()) throw Error("The file is damaged.");
            for (size_t i = 0; i < e.count && !e.props.empty(); ++i)
                for (const Property& p : e.props) {
                    if (!p.list) { in.skip(uint64_t(p.type.size)); continue; }
                    char b[8];
                    in.bytes(b, size_t(p.length.size));
                    const double n = decode(b, p.length, big);
                    if (!(n >= 0)) throw Error("The file is damaged.");
                    in.skip(uint64_t(n) * uint64_t(p.type.size));
                }
            continue;
        }
        if (lists) throw Error("This PLY file has lists in its points. OccuCAD cannot read it.");
        int at[8] = {-1, -1, -1, -1, -1, -1, -1, -1};   // x y z r g b intensity class
        for (int i = 0; i < int(e.props.size()); ++i) {
            const std::string& n = e.props[size_t(i)].name;
            const char* names[8][3] = {{"x", "", ""}, {"y", "", ""}, {"z", "", ""}, {"red", "r", "diffuse_red"}, {"green", "g", "diffuse_green"},
                {"blue", "b", "diffuse_blue"}, {"intensity", "scalar_Intensity", "scalar_intensity"}, {"classification", "scalar_Classification", "class"}};
            for (int k = 0; k < 8; ++k) for (const char* m : names[k]) if (*m && n == m) at[k] = i;
        }
        if (at[0] < 0 || at[1] < 0 || at[2] < 0) throw Error("The PLY file has no x, y and z.");
        const bool rgb = at[3] >= 0 && at[4] >= 0 && at[5] >= 0;
        if (!text && uint64_t(e.count) * uint64_t(size) > in.left()) throw Error("The file is not complete.");
        if (text && e.count > in.left()) throw Error("The file is not complete.");
        info.in_file = e.count;
        s.expect(e.count);
        std::vector<char> b(static_cast<size_t>(size));
        std::vector<double> v(e.props.size());
        const double k = rgb ? colorScale(e.props[size_t(at[3])].type) : 1;
        for (size_t i = 0; i < e.count; ++i) {
            if (text) {
                if (!in.line(l)) throw Error("The file is not complete.");
                const char* p = l.data();
                for (double& d : v) if (!number(p, l.data() + l.size(), d)) d = NAN;
            } else {
                in.bytes(b.data(), b.size());
                if (!s.crop && s.seen % s.step) { ++s.seen; continue; }
                for (int j : at) if (j >= 0) v[size_t(j)] = decode(&b[size_t(e.props[size_t(j)].offset)], e.props[size_t(j)].type, big);
            }
            if (!s.add(v[size_t(at[0])], v[size_t(at[1])], v[size_t(at[2])])) continue;
            if (rgb) s.color(v[size_t(at[3])] * k, v[size_t(at[4])] * k, v[size_t(at[5])] * k);
            if (at[7] >= 0) s.cls.push_back(Sink::byte(v[size_t(at[7])]));
        }
        return;
    }
    throw Error("The PLY file has no points.");
}

// --- PCD ---

// LZF compression. The PCL program uses it for "binary_compressed".
std::vector<char> lzf(const std::vector<char>& in, size_t size) {
    std::vector<char> out(size);
    size_t i = 0, o = 0;
    auto bad = [] { throw Error("The PCD file is damaged."); };
    while (i < in.size()) {
        const unsigned c = uint8_t(in[i++]);
        if (c < 32) {
            const size_t n = c + 1;
            if (i + n > in.size() || o + n > size) bad();
            std::memcpy(&out[o], &in[i], n);
            i += n; o += n;
        } else {
            size_t n = c >> 5;
            if (n == 7) { if (i >= in.size()) bad(); n += uint8_t(in[i++]); }
            if (i >= in.size()) bad();
            const size_t back = ((c & 31u) << 8 | uint8_t(in[i++])) + 1;
            n += 2;
            if (back > o || o + n > size) bad();
            for (size_t k = 0; k < n; ++k, ++o) out[o] = out[o - back];
        }
    }
    if (o != size) bad();
    return out;
}

void readPcd(In& in, Sink& s, LoadInfo& info) {
    struct Field { std::string name; Type type; size_t n, offset; };
    std::vector<Field> f;
    size_t points = 0, wide = 0, high = 1;
    std::string l, data;
    for (int i = 0; data.empty(); ++i) {
        if (i > 200 || !in.line(l)) throw Error("The header of the PCD file is not complete.");
        const std::vector<std::string> w = words(l);
        if (w.empty() || w[0][0] == '#') continue;
        const bool list = w[0] == "SIZE" || w[0] == "TYPE" || w[0] == "COUNT";
        if (w.size() < 2 || (list && w.size() != f.size() + 1)) throw Error("The header of the PCD file is damaged.");
        if (w[0] == "FIELDS" || w[0] == "COLUMNS") for (size_t k = 1; k < w.size(); ++k) f.push_back({w[k], {4, 'f'}, 1, 0});
        else if (w[0] == "SIZE") for (size_t k = 1; k < w.size(); ++k) f[k - 1].type.size = int(count(w[k]));
        else if (w[0] == "TYPE") for (size_t k = 1; k < w.size(); ++k) f[k - 1].type.kind = char(std::tolower(uint8_t(w[k][0])));
        else if (w[0] == "COUNT") for (size_t k = 1; k < w.size(); ++k) f[k - 1].n = count(w[k]);
        else if (w[0] == "WIDTH") wide = count(w[1]);
        else if (w[0] == "HEIGHT") high = count(w[1]);
        else if (w[0] == "POINTS") points = count(w[1]);
        else if (w[0] == "DATA") data = w[1];
    }
    if (!points) points = wide * high;
    size_t size = 0;
    int at[4] = {-1, -1, -1, -1};
    size_t column[4] = {}, col = 0;
    for (size_t i = 0; i < f.size(); ++i) {
        const Type t = f[i].type;
        if ((t.size != 1 && t.size != 2 && t.size != 4 && t.size != 8) || (t.kind == 'f' && t.size < 4) || (t.kind != 'f' && t.kind != 'i' && t.kind != 'u') || f[i].n < 1 || f[i].n > 100000) throw Error("The header of the PCD file is damaged.");
        f[i].offset = size;
        size += size_t(t.size) * f[i].n;
        const char* names[4] = {"x", "y", "z", "rgb"};
        for (int k = 0; k < 4; ++k) if (f[i].name == names[k] || (k == 3 && f[i].name == "rgba")) { at[k] = int(i); column[k] = col; }
        col += f[i].n;
    }
    if (at[0] < 0 || at[1] < 0 || at[2] < 0) throw Error("The PCD file has no x, y and z.");
    if (at[3] >= 0 && f[size_t(at[3])].type.size != 4) at[3] = -1;
    info.format = "PCD";
    info.in_file = points;
    if (points > in.left() * 300 || (data == "binary" && uint64_t(points) * size > in.left())) throw Error("The file is not complete.");
    s.expect(points);
    auto color = [&](uint32_t c) { s.rgb.push_back({uint8_t(c >> 16), uint8_t(c >> 8), uint8_t(c)}); };
    if (data == "ascii") {
        std::vector<double> v(col);
        for (size_t i = 0; i < points; ++i) {
            if (!in.line(l)) throw Error("The file is not complete.");
            const char* p = l.data();
            for (double& d : v) if (!number(p, l.data() + l.size(), d)) d = NAN;
            if (!s.add(v[column[0]], v[column[1]], v[column[2]])) continue;
            if (at[3] < 0) continue;
            uint32_t c = 0;
            const double d = v[column[3]];
            if (f[size_t(at[3])].type.kind == 'f') { const float x = float(d); std::memcpy(&c, &x, 4); }   // The bits of the number are the color.
            else if (d >= 0 && d < 4294967296.0) c = uint32_t(d);
            color(c);
        }
    } else if (data == "binary" || data == "binary_compressed") {
        std::vector<char> b(size), planes;
        const bool packed = data != "binary";
        if (packed) {
            const uint32_t small = in.value<uint32_t>(), large = in.value<uint32_t>();
            if (small > in.left() || uint64_t(large) != uint64_t(points) * size) throw Error("The PCD file is damaged.");
            std::vector<char> z(small);
            in.bytes(z.data(), z.size());
            planes = lzf(z, large);
        }
        for (size_t i = 0; i < points; ++i) {
            const char* p[4] = {};
            if (!packed) in.bytes(b.data(), size);
            for (int k = 0; k < 4; ++k) if (at[k] >= 0) {
                const Field& q = f[size_t(at[k])];
                p[k] = packed ? &planes[q.offset * points + i * size_t(q.type.size) * q.n] : &b[q.offset];
            }
            if (!s.add(decode(p[0], f[size_t(at[0])].type, false), decode(p[1], f[size_t(at[1])].type, false), decode(p[2], f[size_t(at[2])].type, false))) continue;
            if (p[3]) { uint32_t c; std::memcpy(&c, p[3], 4); color(c); }
        }
    } else throw Error("This PCD format is not known: " + data);
}

// --- Text: XYZ, ASC, CSV, PTS, TXT ---

// Finds the column of the red color in a header line, for example "//X Y Z R G B Intensity". 0: the line does not tell it.
size_t redColumn(const std::string& line) {
    std::vector<std::string> w(1);
    for (char c : lower(line)) {
        if (std::isalnum(static_cast<unsigned char>(c)) || c == '_') w.back() += c;
        else if (!w.back().empty()) w.emplace_back();
    }
    if (w.back().empty()) w.pop_back();
    if (w.size() < 6 || w[0] != "x" || w[1] != "y" || w[2] != "z") return 0;
    for (size_t i = 3; i + 2 < w.size(); ++i)
        if ((w[i] == "r" || w[i] == "red" || w[i] == "rf") && (w[i + 1] == "g" || w[i + 1] == "green" || w[i + 1] == "gf") && (w[i + 2] == "b" || w[i + 2] == "blue" || w[i + 2] == "bf")) return i;
    return 0;
}
// pts: a file from a laser scanner. It has the intensity before the color.
void readText(In& in, Sink& s, LoadInfo& info, bool pts) {
    std::string l;
    // Look at the first lines to find the meaning of the columns after x, y and z.
    std::vector<std::string> head;
    std::vector<std::vector<double>> rows;
    bool colmap = false;
    size_t red = 0;
    while (rows.size() < 200 && head.size() < 1000 && in.line(l)) {
        head.push_back(l);
        if (l.find("3D point list") != std::string::npos) colmap = true;
        std::vector<double> v;
        const char* p = l.data();
        for (double d; v.size() < 12 && number(p, l.data() + l.size(), d);) v.push_back(d);
        if (v.size() >= 3) rows.push_back(v);
        else if (rows.empty() && !red) red = redColumn(l);
    }
    if (rows.empty()) throw Error("The file has no lines with x, y and z.");
    size_t first = 0, color = 0;
    double scale = 1;
    if (colmap) { first = 1; color = 4; info.format = "COLMAP"; }
    else {
        info.format = "XYZ";
        size_t n = 99;
        for (const auto& r : rows) n = std::min(n, r.size());
        auto test = [&](size_t c) {      // 1: numbers from 0 to 255. 2: from 0 to 1. 0: no color.
            bool whole = true, small = true, normal = true;
            double most = 0;
            for (const auto& r : rows) {
                double q = 0;
                for (size_t k = c; k < c + 3; ++k) {
                    if (!(r[k] >= 0 && r[k] <= 255)) return 0;
                    whole &= r[k] == std::floor(r[k]);
                    small &= r[k] <= 1;
                    most = std::max(most, r[k]);
                    q += r[k] * r[k];
                }
                normal &= std::fabs(q - 1) < 0.02;    // The direction of the surface has the length 1.
            }
            return normal ? 0 : whole && most > 1 ? 1 : small && !whole ? 2 : 0;
        };
        // "x y z rgb", "x y z intensity rgb", "x y z normal rgb". With 7 numbers, the intensity can be before or after the color.
        const bool later = pts && n == 7;
        bool direction = n >= 9;   // Columns 4 to 6 contain a direction with the length 1. Then the color is after it.
        if (direction) for (const auto& r : rows) direction &= std::fabs(r[3] * r[3] + r[4] * r[4] + r[5] * r[5] - 1) < 0.02;
        if (direction && !red) red = 6;
        for (size_t c : {red, size_t(later ? 4 : 3), size_t(later ? 3 : 4), size_t(6)})
            if (c && !color && n >= c + 3) if (const int k = test(c)) { color = c; scale = k == 2 ? 255 : 1; }
    }
    const size_t need = std::max(first + 3, color ? color + 3 : 0);
    double v[12];
    auto row = [&](const std::string& q) {
        size_t n = 0;
        const char* p = q.data();
        while (n < need && number(p, q.data() + q.size(), v[n])) ++n;
        if (n < first + 3) return;
        ++info.in_file;
        if (!s.add(v[first], v[first + 1], v[first + 2])) return;
        if (color) { if (n < need) v[color] = v[color + 1] = v[color + 2] = 0; s.color(v[color] * scale, v[color + 1] * scale, v[color + 2] * scale); }
    };
    for (const std::string& q : head) row(q);
    while (in.line(l)) row(l);
}

// --- COLMAP: points3D.bin ---

void readColmap(In& in, Sink& s, LoadInfo& info) {
    const uint64_t n = in.value<uint64_t>();
    // The smallest point has 43 + 8 bytes.
    if (n > in.left() / 51) throw Error("This is not a points3D.bin file of COLMAP, or it is not complete.");
    s.expect(size_t(n));
    info.in_file = size_t(n);
    info.format = "COLMAP";
    for (uint64_t i = 0; i < n; ++i) {
        in.skip(8);
        double p[3];
        uint8_t c[3];
        in.bytes(p, 24);
        in.bytes(c, 3);
        in.skip(8);
        const uint64_t track = in.value<uint64_t>();
        if (track > in.left() / 8) throw Error("The file is damaged.");
        in.skip(track * 8);
        if (s.add(p[0], p[1], p[2])) s.color(c[0], c[1], c[2]);
    }
}

// --- USD text: the point clouds of Meshroom ---

void readUsd(In& in, Sink& s, LoadInfo& info, const std::string& end) {
    if (end == "usdz" || end == "usdc" || in.peek() != '#') throw Error("This is a binary USD file. Make a .usda or .ply file in Meshroom with the node ConvertSfMFormat.");
    if (s.crop) throw Error("OccuCAD cannot open one area of a USD file. Make a .ply file in Meshroom with the node ConvertSfMFormat.");
    info.format = "USD";
    std::string word;
    size_t base = 0, base_seen = 0;       // Start of the last group of points
    bool have = false;
    auto array = [&](auto f) {            // Calls f(a, b, c) for each group of three numbers up to "]".
        double v[3];
        size_t n = 0;
        std::string d;
        for (int c = in.get();; c = in.get()) {
            if (c < 0) throw Error("The file is not complete.");
            if ((c >= '0' && c <= '9') || c == '-' || c == '+' || c == '.' || c == 'e' || c == 'E') { if (d.size() < 64) d.push_back(char(c)); continue; }
            if (!d.empty()) {
                const char* p = d.data();
                if (!number(p, d.data() + d.size(), v[n])) v[n] = NAN;
                d.clear();
                if (++n == 3) { f(v[0], v[1], v[2]); n = 0; }
            }
            if (c == ']') return;
        }
    };
    while (in.peek() >= 0) {
        // One line can be longer than the memory. Thus read only the words before "= [".
        std::string l;
        int c;
        while ((c = in.get()) >= 0 && c != '\n') {
            if (l.size() < 4000) l.push_back(char(c));
            if (c != '[' || l.size() < 4 || l.compare(l.size() - 3, 3, "= [") != 0) continue;
            const std::vector<std::string> w = words(l);
            const std::string name = w.size() >= 3 ? w[w.size() - 3] : "";
            if (name == "points" && (w[0] == "point3f[]" || w[0] == "point3d[]" || w[0] == "float3[]" || w[0] == "double3[]")) {
                if (have && s.rgb.size() < s.pos.size()) s.rgb.resize(s.pos.size());
                base = s.pos.size();
                base_seen = s.seen;
                have = true;
                const size_t was = s.step;
                array([&](double x, double y, double z) { s.add(x, y, z); });
                if (s.step != was) { base = 0; base_seen = base_seen ? SIZE_MAX : 0; }
            } else if (name == "primvars:displayColor" && have && base_seen != SIZE_MAX) {
                size_t i = base_seen;
                s.rgb.resize(base);
                array([&](double r, double g, double b) { if (i++ % s.step == 0 && s.rgb.size() < s.pos.size()) s.color(r * 255, g * 255, b * 255); });
                if (s.rgb.size() <= base + 1) s.rgb.resize(s.pos.size(), s.rgb.size() > base ? s.rgb.back() : Color());   // One color for all points
            } else array([](double, double, double) {});
        }
    }
    info.in_file = s.seen;
    if (!s.rgb.empty()) s.rgb.resize(s.pos.size());
}

// --- SfMData JSON: .sfm and .json files of Meshroom ---

struct SfmReader : nlohmann::json_sax<nlohmann::json> {
    Sink& s;
    int depth = 0, inside = 0;         // Depth of the list "structure"
    std::string name;
    std::vector<double> x, c;
    explicit SfmReader(Sink& k) : s(k) {}
    bool value(double v) { if (inside && depth == inside + 2) { if (name == "X") x.push_back(v); else if (name == "color") c.push_back(v); } return true; }
    bool null() override { return true; }
    bool boolean(bool) override { return true; }
    bool number_integer(number_integer_t v) override { return value(double(v)); }
    bool number_unsigned(number_unsigned_t v) override { return value(double(v)); }
    bool number_float(number_float_t v, const string_t&) override { return value(v); }
    bool string(string_t& t) override {   // Meshroom writes numbers as text.
        double v;
        const char* p = t.data();
        return number(p, t.data() + t.size(), v) ? value(v) : true;
    }
    bool binary(binary_t&) override { return true; }
    bool key(string_t& k) override { if (!inside || depth == inside + 1) name = k; return true; }
    bool start_object(size_t) override { if (++depth == inside + 1 && inside) { x.clear(); c.clear(); } return true; }
    bool end_object() override {
        if (inside && depth == inside + 1 && x.size() == 3 && s.add(x[0], x[1], x[2])) {
            if (c.size() == 3) s.color(c[0], c[1], c[2]); else s.rgb.push_back({});
        }
        --depth;
        return true;
    }
    bool start_array(size_t) override { ++depth; if (!inside && depth == 2 && name == "structure") inside = depth; return true; }
    bool end_array() override { if (depth == inside) { inside = 0; name.clear(); } --depth; return true; }
    bool parse_error(size_t, const std::string&, const nlohmann::detail::exception&) override { return false; }
};

struct It {   // The JSON library reads the file one character at a time.
    using iterator_category = std::input_iterator_tag; using value_type = char; using difference_type = std::ptrdiff_t; using pointer = const char*; using reference = char;
    In* in;
    char operator*() const { return char(in->peek()); }
    It& operator++() { in->get(); return *this; }
    bool operator==(const It& o) const { return end() == o.end(); }
    bool operator!=(const It& o) const { return !(*this == o); }
    bool end() const { return !in || in->peek() < 0; }
};
void readSfm(In& in, Sink& s, LoadInfo& info) {
    SfmReader r(s);
    if (!nlohmann::json::sax_parse(It{&in}, It{nullptr}, &r)) throw Error("The JSON file is damaged.");
    if (s.pos.empty()) throw Error("This file has cameras, but no points. Use the file of the node Meshing or StructureFromMotion.");
    info.format = "SfMData";
    info.in_file = s.seen;
}

double metres(const std::string& u) {
    if (u == "mm") return 0.001;
    if (u == "cm") return 0.01;
    if (u == "m") return 1;
    if (u == "in") return 0.0254;
    if (u == "ft") return 0.3048;
    if (u == "usft") return 1200.0 / 3937.0;
    throw Error("This unit is not known: " + u);
}
}

const std::vector<std::string>& Cloud::extensions() {
    static const std::vector<std::string> e{"ply", "xyz", "pcd", "las", "laz", "pts", "asc", "csv", "txt", "bin", "usda", "abc", "sfm"};
    return e;
}

LoadInfo Cloud::load(const std::string& path, const LoadOptions& o, Task& t) {
    LoadInfo i;
    Sink s(o.max_points);
    FileIndex index = index_;
    if (o.has_area) { s.crop = true; s.lo = o.area_lo; s.hi = o.area_hi; i.area = true; }
    const std::string e = ending(path);
    t.range(0.f, 0.6f);
    try {
        if (e == "las" || e == "laz") readLas(path, s, i, index, t);
        else if (e == "abc") readAlembic(path, s, i, t);
        else {
            In in(path, t);
            if (in.size() == 0) throw Error("The file is empty.");
            if (e == "ply") { if (in.peek() != 'p') throw Error("This is not a PLY file."); readPly(in, s, i); }
            else if (e == "pcd") readPcd(in, s, i);
            else if (e == "bin") {
                if (fileName(path).find("points3d") == std::string::npos) throw Error("From COLMAP, use the file points3D.bin or fused.ply.");
                readColmap(in, s, i);
            } else if (e == "usda" || e == "usd" || e == "usdc" || e == "usdz") readUsd(in, s, i, e);
            else if (e == "sfm" || e == "json") readSfm(in, s, i);
            else if (e == "xyz" || e == "pts" || e == "asc" || e == "csv" || e == "txt") readText(in, s, i, e == "pts");
            else throw Error("OccuCAD cannot read ." + e + " files.");
        }
    } catch (const std::bad_alloc&) {
        throw Error("There is not sufficient memory for this file.");
    }
    if (!s.rgb.empty() && s.rgb.size() != s.pos.size()) s.rgb.resize(s.pos.size());
    if (!s.cls.empty() && s.cls.size() != s.pos.size()) s.cls.resize(s.pos.size());
    size_t n = 0;                       // Remove the points without a position.
    for (size_t k = 0; k < s.pos.size(); ++k) {
        const V3 p = s.pos[k];
        if (!(std::fabs(p.x) < 1e12f && std::fabs(p.y) < 1e12f && std::fabs(p.z) < 1e12f)) continue;   // Also for numbers that are too large
        s.pos[n] = p;
        if (!s.rgb.empty()) s.rgb[n] = s.rgb[k];
        if (!s.cls.empty()) s.cls[n] = s.cls[k];
        if (!s.state.empty()) s.state[n] = s.state[k];
        ++n;
    }
    if (!n) throw Error(o.has_area ? "There are no points in this area." : "The file has no points.");
    s.pos.resize(n);
    if (!s.rgb.empty()) s.rgb.resize(n);
    if (!s.cls.empty()) s.cls.resize(n);
    if (!s.state.empty()) s.state.resize(n);
    if (std::all_of(s.cls.begin(), s.cls.end(), [](uint8_t c) { return c == 0; })) s.cls.clear();
    i.step = s.step;
    // The unit. Many files do not have one. A scan smaller than 20 is probably in metres.
    D3 lo(s.pos[0]), hi = lo;
    for (const V3& p : s.pos) {
        lo = {std::min(lo.x, double(p.x)), std::min(lo.y, double(p.y)), std::min(lo.z, double(p.z))};
        hi = {std::max(hi.x, double(p.x)), std::max(hi.y, double(p.y)), std::max(hi.z, double(p.z))};
    }
    if (o.unit != "auto") { i.unit = o.unit; i.unit_known = true; }
    else if (i.unit.empty()) i.unit = std::max({hi.x - lo.x, hi.y - lo.y, hi.z - lo.z}) < 20 ? "m" : "mm";
    const double k = metres(i.unit) * 1000;
    // Coordinates near zero stay as they are. Large map coordinates need an origin, because 32-bit numbers are not accurate there.
    const D3 a = (s.first + lo) * k, b = (s.first + hi) * k;
    const bool near = std::max({std::fabs(a.x), std::fabs(a.y), std::fabs(a.z), std::fabs(b.x), std::fabs(b.y), std::fabs(b.z)}) < 20000;
    const D3 zero = o.has_origin ? o.origin : near ? D3() : s.first * k, move = s.first * k - zero;
    for (V3& p : s.pos) p = (D3(p) * k + move).f();
    Affine to_file;
    for (D3& r : to_file.m) r = r * (1 / k);
    to_file.t = zero * (1 / k);
    // Change the scan only now. If the load stops, the last scan stays.
    t.range(0.6f, 1.f);
    t.at(0.f);
    Cloud next;
    next.pos = std::move(s.pos);
    next.has_color = !s.rgb.empty();
    next.rgb = std::move(s.rgb);
    next.cls = std::move(s.cls);
    next.build(&s.state, t);
    pos.swap(next.pos); rgb.swap(next.rgb); cls.swap(next.cls); state.swap(next.state); blocks.swap(next.blocks); dirty.swap(next.dirty);
    has_color = next.has_color; alive_ = next.alive_; selected_ = next.selected_; spacing_ = next.spacing_;
    steps_.clear(); at_ = 0; depth_ = 0; open_ = {}; clip_ = false; tree_.reset();
    origin = zero;
    to_file_ = to_file;
    index_ = std::move(index);
    info = i;
    return i;
}

LoadInfo Cloud::loadArea(const std::string& path, D3 lo, D3 hi, size_t max_points, Task& t) {
    LoadOptions o;
    o.max_points = max_points;
    o.unit = info.unit;
    o.has_area = true;
    o.area_lo = {DBL_MAX, DBL_MAX, DBL_MAX};
    o.area_hi = {-DBL_MAX, -DBL_MAX, -DBL_MAX};
    for (int c = 0; c < 8; ++c) {
        const D3 p = to_file_(D3(c & 1 ? hi.x : lo.x, c & 2 ? hi.y : lo.y, c & 4 ? hi.z : lo.z));
        o.area_lo = {std::min(o.area_lo.x, p.x), std::min(o.area_lo.y, p.y), std::min(o.area_lo.z, p.z)};
        o.area_hi = {std::max(o.area_hi.x, p.x), std::max(o.area_hi.y, p.y), std::max(o.area_hi.z, p.z)};
    }
    // On a map, the new scan gets an origin in the area. If not, the points stay where the user sees them now, also after a movement.
    const bool map = length(origin) > 0, known = info.unit_known;
    const Affine was = to_file_;
    load(path, o, t);
    if (!map) { place(inverse(was) * to_file_); origin = {}; }
    info.unit_known = known;
    return info;
}

void Cloud::setUnit(const std::string& unit) {
    const double k = metres(unit) / metres(info.unit.empty() ? "mm" : info.unit);
    if (k != 1) {
        Affine a;
        for (D3& r : a.m) r = r * k;
        const D3 o = origin;
        transform(a);
        origin = o * k;           // The map coordinates change in the same way.
    }
    info.unit = unit;
    info.unit_known = true;
}

void Cloud::save(const std::string& path, Task& t) {
    const std::string e = ending(path), part = path + ".tmp";
    if (e != "ply" && e != "xyz" && e != "pcd") throw Error("OccuCAD can write PLY, XYZ and PCD files.");
    std::FILE* f = std::fopen(part.c_str(), "wb");
    if (!f) throw Error("The app cannot write the file.");
    bool ok = true;
    try {
        const std::string unit = info.unit.empty() ? "mm" : info.unit;
        const double k = 0.001 / metres(unit);       // The new file has the same unit as the old file.
        const bool wide = std::max({std::fabs(origin.x), std::fabs(origin.y), std::fabs(origin.z)}) > 0;
        const bool cl = !cls.empty() && e == "ply";
        std::string h;
        const std::string n = std::to_string(alive_);
        if (e == "ply") {
            const std::string d = wide ? "double" : "float";
            h = "ply\nformat binary_little_endian 1.0\ncomment OccuCAD\ncomment unit " + unit + "\nelement vertex " + n + "\nproperty " + d + " x\nproperty " + d + " y\nproperty " + d + " z\n";
            if (has_color) h += "property uchar red\nproperty uchar green\nproperty uchar blue\n";
            if (cl) h += "property uchar classification\n";
            h += "end_header\n";
        } else if (e == "pcd") {
            const std::string z = wide ? "8" : "4";
            h = "# .PCD v0.7 - Point Cloud Data file format\nVERSION 0.7\nFIELDS x y z" + std::string(has_color ? " rgb" : "") + "\nSIZE " + z + " " + z + " " + z + (has_color ? " 4" : "") +
                "\nTYPE F F F" + (has_color ? " U" : "") + "\nCOUNT 1 1 1" + (has_color ? " 1" : "") + "\nWIDTH " + n + "\nHEIGHT 1\nVIEWPOINT 0 0 0 1 0 0 0\nPOINTS " + n + "\nDATA binary\n";
        }
        std::vector<char> b(h.begin(), h.end());
        auto raw = [&](const auto& v) { const char* p = reinterpret_cast<const char*>(&v); b.insert(b.end(), p, p + sizeof v); };
        for (size_t i = 0; i <= pos.size(); ++i) {
            if (i == pos.size() || b.size() > kBuf) {
                ok = ok && std::fwrite(b.data(), 1, b.size(), f) == b.size();
                b.clear();
                t.at(float(i) / float(pos.size()));
                if (!ok || i == pos.size()) break;
            }
            if (state[i] & kDeleted) continue;
            const D3 p = (origin + D3(pos[i])) * k;
            if (e == "xyz") {
                char l[128];
                const int c = has_color ? std::snprintf(l, sizeof l, "%.10g %.10g %.10g %d %d %d\n", p.x, p.y, p.z, rgb[i].r, rgb[i].g, rgb[i].b) : std::snprintf(l, sizeof l, "%.10g %.10g %.10g\n", p.x, p.y, p.z);
                b.insert(b.end(), l, l + c);
                continue;
            }
            if (wide) raw(p); else raw(p.f());
            if (has_color && e == "ply") raw(rgb[i]);
            if (has_color && e == "pcd") raw(uint32_t(rgb[i].r) << 16 | uint32_t(rgb[i].g) << 8 | rgb[i].b);
            if (cl) raw(cls[i]);
        }
    } catch (...) { std::fclose(f); std::remove(part.c_str()); throw; }
    ok = std::fclose(f) == 0 && ok;
    if (!ok || std::rename(part.c_str(), path.c_str()) != 0) { std::remove(part.c_str()); throw Error("The app cannot write the file. Examine the free memory of the headset."); }
}
}
