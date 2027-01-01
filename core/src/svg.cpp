// SPDX-License-Identifier: LGPL-2.1-or-later
// SVG files for sketches: our own code. It reads the shapes of SVG 1.1 and their positions. It does not read texts, pictures and effects.
#include "drawing.h"
#include <map>
#include <memory>
#include <set>
namespace vrcad {
namespace {
struct Node { std::string name, text; std::map<std::string, std::string> at; std::vector<std::unique_ptr<Node>> in; };
using Style = std::map<std::string, std::string>;

// --- XML ---
std::string local(const std::string& n) { const size_t k = n.find(':'); return k == std::string::npos ? n : n.substr(k + 1); }
std::string plain(const std::string& t) {   // The entities of XML. Others are not in the data that we use.
    std::string o; for (size_t i = 0; i < t.size(); ++i) {
        bool hit = false; for (auto& [k, c] : {std::pair<const char*, char>{"&lt;", '<'}, {"&gt;", '>'}, {"&amp;", '&'}, {"&quot;", '"'}, {"&apos;", '\''}, {"&#10;", '\n'}, {"&#9;", '\t'}}) if (t.compare(i, std::char_traits<char>::length(k), k) == 0) { o += c; i += std::char_traits<char>::length(k) - 1; hit = true; break; }
        if (!hit) o += t[i];
    }
    return o;
}
std::unique_ptr<Node> parseXml(const std::string& d) {
    auto root = std::make_unique<Node>(); std::vector<Node*> open{root.get()}; size_t i = 0, n = 0;
    auto after = [&](const char* end) { const size_t k = d.find(end, i); i = k == std::string::npos ? d.size() : k + std::char_traits<char>::length(end); };
    auto space = [&](size_t k) { return std::isspace((unsigned char)d[k]) != 0; };
    while (i < d.size()) {
        if (d[i] != '<') { const size_t k = std::min(d.find('<', i), d.size()); if (open.back()->name == "style") open.back()->text += plain(d.substr(i, k - i)); i = k; continue; }
        if (d.compare(i, 4, "<!--") == 0) { after("-->"); continue; }
        if (d.compare(i, 9, "<![CDATA[") == 0) { const size_t k = i + 9; after("]]>"); if (open.back()->name == "style" && i >= k + 3) open.back()->text += d.substr(k, i - 3 - k); continue; }
        if (d.compare(i, 2, "<?") == 0) { after("?>"); continue; }
        if (d.compare(i, 2, "<!") == 0) { int deep = 0; for (++i; i < d.size(); ++i) { if (d[i] == '[') ++deep; else if (d[i] == ']') --deep; else if (d[i] == '>' && deep <= 0) { ++i; break; } } continue; }
        if (d.compare(i, 2, "</") == 0) {
            const size_t k = i + 2; after(">"); std::string name = d.substr(k, i - k); while (!name.empty() && (name.back() == '>' || std::isspace((unsigned char)name.back()))) name.pop_back();
            for (size_t q = open.size(); q-- > 1;) if (open[q]->name == local(name)) { open.resize(q); break; }
            continue;
        }
        if (++n > 200000) fail("The drawing has too many parts");
        auto e = std::make_unique<Node>(); size_t k = ++i; while (i < d.size() && !space(i) && d[i] != '>' && d[i] != '/') ++i; e->name = local(d.substr(k, i - k)); bool end = false;
        while (i < d.size()) {
            while (i < d.size() && space(i)) ++i;
            if (i >= d.size()) break;
            if (d[i] == '>') { ++i; break; }
            if (d[i] == '/') { end = true; ++i; continue; }
            k = i; while (i < d.size() && !space(i) && d[i] != '=' && d[i] != '>' && d[i] != '/') ++i; const std::string name = local(d.substr(k, i - k));
            while (i < d.size() && space(i)) ++i;
            if (i >= d.size() || d[i] != '=') { if (i == k) ++i; continue; }
            ++i; while (i < d.size() && space(i)) ++i;
            if (i >= d.size() || (d[i] != '"' && d[i] != '\'')) continue;
            const char q = d[i]; k = ++i; i = std::min(d.find(q, i), d.size()); e->at[name] = plain(d.substr(k, i - k)); if (i < d.size()) ++i;
        }
        Node* p = e.get(); open.back()->in.push_back(std::move(e)); if (!end) { if (open.size() > 200) fail("The drawing has too many parts"); open.push_back(p); }
    }
    return root;
}

// --- Numbers ---
struct Scan {
    const std::string& t; size_t i = 0;
    void gap() { while (i < t.size() && (std::isspace((unsigned char)t[i]) || t[i] == ',')) ++i; }
    bool digit(size_t k) const { return k < t.size() && std::isdigit((unsigned char)t[k]); }
    bool number(double& v) {
        gap(); size_t k = i; if (k < t.size() && (t[k] == '-' || t[k] == '+')) ++k;
        const size_t a = k; while (digit(k)) ++k; size_t n = k - a; if (k < t.size() && t[k] == '.') { const size_t b = ++k; while (digit(k)) ++k; n += k - b; } if (!n) return false;
        if (k < t.size() && (t[k] == 'e' || t[k] == 'E')) { size_t e = k + 1; if (e < t.size() && (t[e] == '-' || t[e] == '+')) ++e; if (digit(e)) { while (digit(e)) ++e; k = e; } }   // "1em" has no exponent.
        v = std::strtod(t.substr(i, k - i).c_str(), nullptr); i = k; return std::isfinite(v);
    }
    bool flag(double& v) { gap(); if (i >= t.size() || (t[i] != '0' && t[i] != '1')) return false; v = t[i++] - '0'; return true; }
};
// A length in the units of the drawing. whole: the size for a percentage
double length(const std::string& t, double whole, double def = 0) {
    Scan s{t}; double v; if (!s.number(v)) return def;
    const std::string u = t.substr(s.i, 2); if (!u.empty() && u[0] == '%') return v * whole / 100;
    static const std::map<std::string, double> size{{"mm", 96 / 25.4}, {"cm", 960 / 25.4}, {"in", 96}, {"pt", 96 / 72.0}, {"pc", 16}, {"em", 16}, {"ex", 8}};
    auto k = size.find(u); return k == size.end() ? v : v * k->second;
}
Place2 transformOf(const std::string& t) {
    Place2 m; size_t i = 0;
    while (true) {
        while (i < t.size() && !std::isalpha((unsigned char)t[i])) ++i;
        const size_t k = i; while (i < t.size() && std::isalpha((unsigned char)t[i])) ++i; const std::string f = t.substr(k, i - k); i = t.find('(', i); if (f.empty() || i == std::string::npos) return m;
        Scan s{t, i + 1}; std::vector<double> v; double x; while (v.size() < 6 && s.number(x)) v.push_back(x); i = s.i; const size_t n = v.size(); auto at = [&](size_t q, double def) { return q < n ? v[q] : def; };
        if (f == "matrix" && n == 6) m = m * Place2{{v[0], v[1]}, {v[2], v[3]}, {v[4], v[5]}};
        else if (f == "translate" && n) m = m * Place2{{1, 0}, {0, 1}, {v[0], at(1, 0)}};
        else if (f == "scale" && n) m = m * Place2{{v[0], 0}, {0, at(1, v[0])}, {0, 0}};
        else if (f == "rotate" && n) { const double c = std::cos(v[0] * kPi / 180), d = std::sin(v[0] * kPi / 180), a = at(1, 0), b = at(2, 0); m = m * Place2{{c, d}, {-d, c}, {a - c * a + d * b, b - d * a - c * b}}; }
        else if (f == "skewX" && n) m = m * Place2{{1, 0}, {std::tan(v[0] * kPi / 180), 1}, {0, 0}};
        else if (f == "skewY" && n) m = m * Place2{{1, std::tan(v[0] * kPi / 180)}, {0, 1}, {0, 0}};
    }
}

// --- Curves ---
// L: a to d. Q: control point b. C: control points b and c. A: c + u cos(t) + w sin(t) from t0 to t1, and a and d are its ends.
struct Seg { char kind; V2 a, b{}, c{}, d{}, u{}, w{}; double t0 = 0, t1 = 0; };
struct Line { std::vector<Seg> v; bool closed = false, page = false; };   // page: the background
double gap(V2 a, V2 b) { return std::hypot(a.x - b.x, a.y - b.y); }
V2 mix(V2 a, V2 b, double t) { return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t}; }
V2 on(const Seg& s, double t) {
    if (s.kind == 'L') return mix(s.a, s.d, t);
    if (s.kind == 'Q') return mix(mix(s.a, s.b, t), mix(s.b, s.d, t), t);
    if (s.kind == 'C') { V2 p = mix(s.a, s.b, t), q = mix(s.b, s.c, t), r = mix(s.c, s.d, t); return mix(mix(p, q, t), mix(q, r, t), t); }
    const double k = s.t0 + (s.t1 - s.t0) * t; return {s.c.x + s.u.x * std::cos(k) + s.w.x * std::sin(k), s.c.y + s.u.y * std::cos(k) + s.w.y * std::sin(k)};
}
V2 slope(const Seg& s, double t) {   // The derivative for t from 0 to 1
    auto sub = [](V2 a, V2 b, double k) { return V2{(a.x - b.x) * k, (a.y - b.y) * k}; };
    if (s.kind == 'L') return sub(s.d, s.a, 1);
    if (s.kind == 'Q') return mix(sub(s.b, s.a, 2), sub(s.d, s.b, 2), t);
    if (s.kind == 'C') return mix(mix(sub(s.b, s.a, 3), sub(s.c, s.b, 3), t), mix(sub(s.c, s.b, 3), sub(s.d, s.c, 3), t), t);
    const double h = s.t1 - s.t0, k = s.t0 + h * t; return {h * (s.w.x * std::cos(k) - s.u.x * std::sin(k)), h * (s.w.y * std::cos(k) - s.u.y * std::sin(k))};
}

struct SvgReader {
    std::vector<Line> lines; int skipped = 0, work = 0; size_t segs = 0;
    std::map<std::string, const Node*> ids; std::map<std::string, Style> css;
    double W = 100, H = 100;   // The size of the view, for a percentage
    Place2 m; bool filled = true;

    void index(const Node& n) { auto i = n.at.find("id"); if (i != n.at.end()) ids.emplace(i->second, &n); if (n.name == "style") rules(n.text); for (auto& k : n.in) index(*k); }
    static std::string clean(const std::string& t) { size_t a = t.find_first_not_of(" \t\r\n"), b = t.find_last_not_of(" \t\r\n"); return a == std::string::npos ? "" : t.substr(a, b - a + 1); }
    static void declare(Style& o, const std::string& t) {
        for (size_t i = 0; i < t.size();) { const size_t e = std::min(t.find(';', i), t.size()), c = t.find(':', i); if (c < e) { std::string v = clean(t.substr(c + 1, e - c - 1)); if (size_t k = v.find('!'); k != std::string::npos) v = clean(v.substr(0, k)); o[clean(t.substr(i, c - i))] = v; } i = e + 1; }
    }
    void rules(std::string t) {   // Only simple names: path, .name and #name
        for (size_t a; (a = t.find("/*")) != std::string::npos;) { const size_t b = t.find("*/", a + 2); t.erase(a, b == std::string::npos ? b : b + 2 - a); }
        for (size_t i = 0; i < t.size();) {
            const size_t a = t.find('{', i), b = t.find('}', i); if (a == std::string::npos || b == std::string::npos) return;
            if (a < b) { const std::string names = t.substr(i, a - i); for (size_t k = 0; k <= names.size();) { const size_t e = std::min(names.find(',', k), names.size()); declare(css[clean(names.substr(k, e - k))], t.substr(a + 1, b - a - 1)); k = e + 1; } }
            i = b + 1;
        }
    }
    Style styleOf(const Node& n) const {
        Style o; auto take = [&](const std::string& k) { if (auto r = css.find(k); r != css.end()) for (auto& [a, b] : r->second) o[a] = b; };
        for (auto* k : {"fill", "display", "visibility"}) if (auto a = n.at.find(k); a != n.at.end()) o[k] = clean(a->second);
        if (!css.empty()) { take("*"); take(n.name); if (auto c = n.at.find("class"); c != n.at.end()) { std::istringstream l(c->second); for (std::string k; l >> k;) take("." + k); } if (auto c = n.at.find("id"); c != n.at.end()) take("#" + c->second); }
        if (auto a = n.at.find("style"); a != n.at.end()) declare(o, a->second);
        return o;
    }
    const std::string& s(const Node& n, const char* k) const { static const std::string none; auto i = n.at.find(k); return i == n.at.end() ? none : i->second; }
    double size(const Node& n, const char* k, double whole, double def = 0) const { return length(s(n, k), whole, def); }

    void add(Line l) {
        if (l.v.empty()) return;
        if ((segs += l.v.size()) > 20000) fail("The drawing has too many curves. Make it simpler in the program that made it");
        if (gap(l.v.front().a, l.v.back().d) < 1e-9) l.closed = true;
        else if (l.closed || (filled && (l.v.size() > 1 || l.v[0].kind != 'L'))) { l.v.push_back({'L', l.v.back().d, {}, {}, l.v.front().a}); l.closed = true; }
        lines.push_back(std::move(l));
    }
    Seg arc(V2 c, V2 u, V2 w, double t0, double t1) const { Seg k{'A', {}, {}, m.at(c), {}, m.dir(u), m.dir(w), t0, t1}; k.a = on(k, 0); k.d = on(k, 1); return k; }
    Seg straight(V2 a, V2 b) const { return {'L', m.at(a), {}, {}, m.at(b)}; }

    void path(const std::string& t) {
        Scan q{t}; Line l; V2 p{}, start{}, last{}; char cmd = 0, before = 0;
        auto put = [&](Seg k) { if (gap(k.a, k.d) > 1e-12 || k.kind == 'C') l.v.push_back(k); };
        auto send = [&](bool closed) { l.closed = closed; add(std::move(l)); l = {}; };
        for (;;) {
            q.gap(); if (q.i >= t.size()) break;
            if (std::isalpha((unsigned char)t[q.i])) cmd = t[q.i++]; else if (!cmd || cmd == 'Z' || cmd == 'z') break;
            const char c = (char)std::toupper((unsigned char)cmd); const bool rel = c != cmd; const V2 o = rel ? p : V2{};
            if (c == 'Z') { send(true); p = start; before = c; continue; }
            static const std::map<char, int> need{{'M', 2}, {'L', 2}, {'H', 1}, {'V', 1}, {'C', 6}, {'S', 4}, {'Q', 4}, {'T', 2}, {'A', 7}};
            auto k = need.find(c); if (k == need.end()) break;
            double v[7]; bool ok = true; for (int i = 0; i < k->second && ok; ++i) ok = c == 'A' && (i == 3 || i == 4) ? q.flag(v[i]) : q.number(v[i]);
            if (!ok) break;   // The part before the error is correct.
            auto P = [&](int i) { return V2{o.x + v[i], o.y + v[i + 1]}; }; V2 to = p; auto mirror = [&](char a, char b) { return before == a || before == b ? V2{2 * p.x - last.x, 2 * p.y - last.y} : p; };
            if (c == 'M') { send(false); p = start = P(0); cmd = rel ? 'l' : 'L'; before = c; continue; }
            if (c == 'L') to = P(0); else if (c == 'H') to.x = o.x + v[0]; else if (c == 'V') to.y = o.y + v[0];
            if (c == 'L' || c == 'H' || c == 'V') put(straight(p, to));
            else if (c == 'C' || c == 'S') { const V2 a = c == 'C' ? P(0) : mirror('C', 'S'); last = P(c == 'C' ? 2 : 0); to = P(c == 'C' ? 4 : 2); put({'C', m.at(p), m.at(a), m.at(last), m.at(to)}); }
            else if (c == 'Q' || c == 'T') { last = c == 'Q' ? P(0) : mirror('Q', 'T'); to = P(c == 'Q' ? 2 : 0); put({'Q', m.at(p), m.at(last), {}, m.at(to)}); }
            else {   // The center of the arc: SVG 1.1, F.6.5
                to = P(5); double rx = std::fabs(v[0]), ry = std::fabs(v[1]); const double f = v[2] * kPi / 180, C = std::cos(f), S = std::sin(f);
                if (gap(p, to) > 1e-12) {
                    if (rx < 1e-12 || ry < 1e-12) put(straight(p, to));
                    else {
                        const double x = (C * (p.x - to.x) + S * (p.y - to.y)) / 2, y = (-S * (p.x - to.x) + C * (p.y - to.y)) / 2, big = x * x / (rx * rx) + y * y / (ry * ry); if (big > 1) { rx *= std::sqrt(big); ry *= std::sqrt(big); }
                        const double h = rx * rx * y * y + ry * ry * x * x, r = (v[3] != v[4] ? 1 : -1) * std::sqrt(std::max(0.0, (rx * rx * ry * ry - h) / h)), cx = r * rx * y / ry, cy = -r * ry * x / rx;
                        const double a = std::atan2((y - cy) / ry, (x - cx) / rx); double b = std::atan2((-y - cy) / ry, (-x - cx) / rx); if (v[4] != 0 && b < a) b += 2 * kPi; if (v[4] == 0 && b > a) b -= 2 * kPi;
                        Seg k = arc({C * cx - S * cy + (p.x + to.x) / 2, S * cx + C * cy + (p.y + to.y) / 2}, {C * rx, S * rx}, {-S * ry, C * ry}, a, b); k.a = m.at(p); k.d = m.at(to); put(k);
                    }
                }
            }
            p = to; before = c;
        }
        send(false);
    }
    void points(const std::string& t, bool closed) { Scan q{t}; Line l; V2 a, b; if (!q.number(a.x) || !q.number(a.y)) return; while (q.number(b.x) && q.number(b.y)) { if (gap(a, b) > 1e-12) l.v.push_back(straight(a, b)); a = b; } l.closed = closed; add(std::move(l)); }
    void rect(const Node& n) {
        const double x = size(n, "x", W), y = size(n, "y", H), w = size(n, "width", W), h = size(n, "height", H); if (!(w > 0 && h > 0)) return;
        double rx = size(n, "rx", W, -1), ry = size(n, "ry", H, -1); if (rx < 0) rx = ry; if (ry < 0) ry = rx; rx = std::min(std::max(rx, 0.0), w / 2); ry = std::min(std::max(ry, 0.0), h / 2); if (rx == 0 || ry == 0) rx = ry = 0;
        Line l; l.closed = true; auto go = [&](V2 a, V2 b) { if (gap(a, b) > 1e-12) l.v.push_back(straight(a, b)); }; auto turn = [&](double cx, double cy, double from) { if (rx > 0) l.v.push_back(arc({cx, cy}, {rx, 0}, {0, ry}, from, from + kPi / 2)); };
        go({x + rx, y}, {x + w - rx, y}); turn(x + w - rx, y + ry, -kPi / 2); go({x + w, y + ry}, {x + w, y + h - ry}); turn(x + w - rx, y + h - ry, 0);
        go({x + w - rx, y + h}, {x + rx, y + h}); turn(x + rx, y + h - ry, kPi / 2); go({x, y + h - ry}, {x, y + ry}); turn(x + rx, y + ry, kPi);
        const V2 a = m.at({x, y}), b = m.at({x + w, y + h}), c = view.at({0, 0}), d = view.at({1, 1}), e{1e-3 * std::fabs(d.x - c.x), 1e-3 * std::fabs(d.y - c.y)};
        l.page = rx == 0 && std::min(a.x, b.x) <= std::min(c.x, d.x) + e.x && std::max(a.x, b.x) >= std::max(c.x, d.x) - e.x && std::min(a.y, b.y) <= std::min(c.y, d.y) + e.y && std::max(a.y, b.y) >= std::max(c.y, d.y) - e.y;
        add(std::move(l));
    }
    Place2 view;   // From (0, 0) and (1, 1) to the corners of the page

    // The position of the view box in an area with the size w and h. The shape keeps its proportions.
    Place2 window(const Node& n, double w, double h) {
        Scan q{s(n, "viewBox")}; double v[4]; for (double& k : v) if (!q.number(k)) return {}; if (!(v[2] > 0 && v[3] > 0)) return {};
        double a = w / v[2], b = h / v[3]; if (s(n, "preserveAspectRatio").find("none") == std::string::npos) a = b = std::min(a, b);
        W = v[2]; H = v[3]; return Place2{{a, 0}, {0, b}, {(w - a * v[2]) / 2 - a * v[0], (h - b * v[3]) / 2 - b * v[1]}};
    }
    void walk(const Node& n, int depth) {
        if (++work > 100000 || depth > 100) fail("The drawing has too many parts");
        static const std::set<std::string> quiet{"defs", "clipPath", "mask", "marker", "pattern", "symbol", "style", "metadata", "title", "desc", "script", "linearGradient", "radialGradient", "filter", "namedview", "animate", "animateTransform", "set", "font"};
        if (quiet.count(n.name)) return;
        const Style y = styleOf(n); auto is = [&](const char* k, const char* v) { auto i = y.find(k); return i != y.end() && i->second == v; }; if (is("display", "none") || is("visibility", "hidden")) return;
        const Place2 old = m; const bool was = filled; const double w0 = W, h0 = H; if (auto f = y.find("fill"); f != y.end() && f->second != "inherit") filled = f->second != "none" && f->second != "transparent";
        m = m * transformOf(s(n, "transform")); const std::string& t = n.name;
        auto inside = [&](const Node& k) { for (auto& c : k.in) walk(*c, depth + 1); };
        if (t == "path") path(s(n, "d"));
        else if (t == "rect") rect(n);
        else if (t == "circle" || t == "ellipse") { const double r = size(n, "r", std::hypot(W, H) / std::sqrt(2)), a = t == "circle" ? r : size(n, "rx", W), b = t == "circle" ? r : size(n, "ry", H); if (a > 0 && b > 0) { Line l; l.closed = true; l.v.push_back(arc({size(n, "cx", W), size(n, "cy", H)}, {a, 0}, {0, b}, 0, 2 * kPi)); l.v[0].d = l.v[0].a; add(std::move(l)); } }
        else if (t == "line") { const V2 a{size(n, "x1", W), size(n, "y1", H)}, b{size(n, "x2", W), size(n, "y2", H)}; Line l; if (gap(a, b) > 1e-12) l.v.push_back(straight(a, b)); add(std::move(l)); }
        else if (t == "polyline" || t == "polygon") points(s(n, "points"), t == "polygon");
        else if (t == "svg") { m = m * Place2{{1, 0}, {0, 1}, {size(n, "x", W), size(n, "y", H)}}; m = m * window(n, size(n, "width", W, W), size(n, "height", H, H)); inside(n); }
        else if (t == "use") {
            const std::string& h = s(n, "href"); auto k = h.empty() || h[0] != '#' ? ids.end() : ids.find(h.substr(1)); if (k == ids.end()) ++skipped;
            else { m = m * Place2{{1, 0}, {0, 1}, {size(n, "x", W), size(n, "y", H)}}; if (k->second->name == "symbol") { m = m * window(*k->second, size(n, "width", W, W), size(n, "height", H, H)); inside(*k->second); } else walk(*k->second, depth + 1); }
        }
        else if (t == "text" || t == "image" || t == "foreignObject") ++skipped;
        else inside(n);   // A group, a link, or a switch
        m = old; filled = was; W = w0; H = h0;
    }
};
}
Drawing readSvg(const std::string& path, Sketch& s, bool shape) {
    const std::string data = readFile(path); if (data.size() > 50000000) fail("The file is too large"); if (data.size() > 1 && ((unsigned char)data[0] == 0xff || (unsigned char)data[0] == 0xfe || (unsigned char)data[0] == 0x1f)) fail("The app cannot read this type of SVG file. Save it as a plain SVG file with the encoding UTF-8");
    auto root = parseXml(data); const Node* svg = nullptr; for (auto& k : root->in) if (k->name == "svg") { svg = k.get(); break; } if (!svg) fail("The file is damaged");
    SvgReader r; r.index(*svg);
    // One unit is 1/96 inch. The height and the width of the page with the view box give a different scale.
    Scan q{r.s(*svg, "viewBox")}; double v[4] = {0, 0, 0, 0}; const bool box = q.number(v[0]) && q.number(v[1]) && q.number(v[2]) && q.number(v[3]) && v[2] > 0 && v[3] > 0;
    auto side = [&](const char* k) { const std::string& t = r.s(*svg, k); return t.find('%') != std::string::npos ? 0.0 : length(t, 0); }; double w = side("width"), h = side("height");
    if (box) { if (!(w > 0)) w = h > 0 ? h * v[2] / v[3] : v[2]; if (!(h > 0)) h = w * v[3] / v[2]; } else { if (!(w > 0)) w = 100; if (!(h > 0)) h = 100; }
    const double mm = 25.4 / 96; r.W = w; r.H = h; r.m = {{mm, 0}, {0, -mm}, {0, 0}}; r.view = r.m * Place2{{w, 0}, {0, h}, {0, 0}}; r.m = r.m * transformOf(r.s(*svg, "transform")) * r.window(*svg, w, h);
    const Style y = r.styleOf(*svg); if (auto f = y.find("fill"); f != y.end() && f->second == "none") r.filled = false;
    for (auto& k : svg->in) r.walk(*k, 0);

    auto& all = r.lines; if (std::any_of(all.begin(), all.end(), [](auto& l) { return !l.page; })) all.erase(std::remove_if(all.begin(), all.end(), [](auto& l) { return l.page; }), all.end());
    V2 lo{1e300, 1e300}, hi{-1e300, -1e300}; for (auto& l : all) for (auto& g : l.v) for (int i = 0; i <= 16; ++i) { const V2 p = on(g, i / 16.0); if (!(std::fabs(p.x) < 1e6 && std::fabs(p.y) < 1e6)) fail("The drawing is too large"); lo = {std::min(lo.x, p.x), std::min(lo.y, p.y)}; hi = {std::max(hi.x, p.x), std::max(hi.y, p.y)}; }
    const double W = hi.x - lo.x, H = hi.y - lo.y, big = std::max(W, H); if (all.empty()) fail("The drawing has no lines that the app can use. If it has a text, change the text to paths in the program that made it");
    if (!(big > 1e-2)) fail("The drawing is too small");
    // Many programs write a shape two times: the color and the border.
    { std::set<std::vector<long long>> seen; std::vector<Line> one; for (auto& l : all) { std::vector<long long> key; for (auto& g : l.v) for (double t : {0.0, 0.4}) { const V2 p = on(g, t); key.push_back(std::llround((p.x - lo.x) / big * 1e6)); key.push_back(std::llround((p.y - lo.y) / big * 1e6)); } if (seen.insert(key).second) one.push_back(std::move(l)); } all = std::move(one); }
    const V2 mid{(lo.x + hi.x) / 2, (lo.y + hi.y) / 2}; for (auto& l : all) for (auto& g : l.v) for (V2* p : {&g.a, &g.b, &g.c, &g.d}) *p = {p->x - mid.x, p->y - mid.y};

    CurveWriter c{s, {}}; c.out.skipped = r.skipped;
    if (!shape) {
        for (auto& l : all) for (auto& g : l.v) {
            if (g.kind == 'L') c.line(g.a, g.d);
            else if (g.kind == 'A') { if (g.t1 >= g.t0) c.round(g.c, g.u, g.w, g.t0, g.t1); else c.round(g.c, g.u, {-g.w.x, -g.w.y}, -g.t0, -g.t1); }
            else { std::vector<double> t{0, 1}; if (gap(g.a, g.d) < 0.01) t = {0, 0.5, 1}; c.curve(t, true, [&](double k) { return on(g, k); }, [&](double k) { return slope(g, k); }); }
        }
        finishDrawing(s, c.out.ids); return c.out;
    }
    // One object: the base line is the lower side of the drawing, and its length is the unit of the outline.
    std::vector<std::vector<Geometry::Piece>> o; const double unit = W > big * 1e-3 ? W : big, near = 1e-4 * big; size_t n = 0;   // near: the largest distance from the exact curve
    auto P = [&](V2 p) { return V2{(p.x + W / 2) / unit, (p.y + H / 2) / unit}; };
    for (auto& l : all) {
        V2 a{1e300, 1e300}, b{-1e300, -1e300}; for (auto& g : l.v) for (int i = 0; i <= 8; ++i) { const V2 p = on(g, i / 8.0); a = {std::min(a.x, p.x), std::min(a.y, p.y)}; b = {std::max(b.x, p.x), std::max(b.y, p.y)}; }
        if (!l.closed || std::min(b.x - a.x, b.y - a.y) < 1e-5 * big) { ++c.out.skipped; continue; }
        std::vector<Geometry::Piece> k; k.push_back({P(l.v[0].a), {}});
        for (auto& g : l.v) {
            if (g.kind == 'L') { k.push_back({P(g.d), {}}); continue; }
            int parts = 1;   // A curve of the third degree or an ellipse becomes some curves of the second degree with the same directions at their ends.
            if (g.kind == 'C') { const V2 e{g.d.x - 3 * g.c.x + 3 * g.b.x - g.a.x, g.d.y - 3 * g.c.y + 3 * g.b.y - g.a.y}; parts = std::max(gap(g.a, g.d) < near ? 2 : 1, (int)std::ceil(std::cbrt(0.0482 * std::hypot(e.x, e.y) / near))); }
            if (g.kind == 'A') { const double size = std::max(std::hypot(g.u.x, g.u.y), std::hypot(g.w.x, g.w.y)); parts = std::max(1, (int)std::ceil(std::fabs(g.t1 - g.t0) / std::min(1.0, std::pow(128 * near / size, 0.25)))); }
            V2 p = g.a; for (int i = 1; i <= parts; ++i) {
                const double u = double(i - 1) / parts, w_ = double(i) / parts; const V2 q = i == parts ? g.d : on(g, w_), A = slope(g, u), B = slope(g, w_); V2 m = g.b;
                if (g.kind != 'Q') m = {(p.x + q.x) / 2 + (A.x - B.x) / parts / 4, (p.y + q.y) / 2 + (A.y - B.y) / parts / 4};
                if (g.kind == 'A') { const double h = std::tan((g.t1 - g.t0) / parts / 2) / (g.t1 - g.t0); m = {p.x + A.x * h, p.y + A.y * h}; }
                k.push_back({P(q), P(m), true}); p = q;
            }
        }
        if ((n += k.size()) > 20000) fail("The drawing has too many curves. Make it simpler in the program that made it");
        o.push_back(std::move(k));
    }
    if (o.empty()) fail("The drawing has no closed shape. Use its separate lines");
    const int id = s.addLine({-W / 2, -H / 2}, {-W / 2 + unit, -H / 2}); Geometry* g = s.geo(id); g->construction = true; g->outline = std::move(o); c.out.ids = {id}; return c.out;
}
}
