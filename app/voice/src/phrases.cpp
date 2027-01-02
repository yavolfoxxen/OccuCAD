// SPDX-License-Identifier: LGPL-2.1-or-later
#include "phrases.h"
#include "grammar.h"
#include "understand.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <sstream>
namespace occuvoice {
namespace {
using Words = std::vector<std::string>;
Words split(const std::string& s) {
    std::istringstream in(s);
    Words v;
    for (std::string w; in >> w;) v.push_back(w);
    return v;
}
std::string text(double v) {
    char b[40];
    std::snprintf(b, sizeof b, "%.9f", v);
    std::string s = b;
    s.erase(s.find_last_not_of('0') + 1);
    if (s.back() == '.') s.pop_back();
    return s;
}
const std::map<std::string, int>& numbers() {
    static const std::map<std::string, int> m = {
        {"zero", 0}, {"oh", 0}, {"nought", 0}, {"one", 1}, {"two", 2}, {"three", 3}, {"four", 4}, {"five", 5}, {"six", 6},
        {"seven", 7}, {"eight", 8}, {"nine", 9}, {"ten", 10}, {"eleven", 11}, {"twelve", 12}, {"thirteen", 13},
        {"fourteen", 14}, {"fifteen", 15}, {"sixteen", 16}, {"seventeen", 17}, {"eighteen", 18}, {"nineteen", 19},
        {"twenty", 20}, {"thirty", 30}, {"forty", 40}, {"fifty", 50}, {"sixty", 60}, {"seventy", 70}, {"eighty", 80}, {"ninety", 90}};
    return m;
}

class Parser {
public:
    Parser(const std::string& s, const std::vector<std::string>& names) : w_(split(s)) {
        for (const auto& n : names) for (const auto& f : spokenForms(n)) names_.push_back({split(f), n});
        // The longest name is first, so "wall thickness" is found before "wall".
        std::stable_sort(names_.begin(), names_.end(), [](const auto& a, const auto& b) { return a.first.size() > b.first.size(); });
    }
    bool run(std::string& out) {
        if (w_.empty() || !expression(out) || i_ != w_.size()) return false;
        if (out[0] == '(' && out.find(')') == out.size() - 1) out = out.substr(1, out.size() - 2);
        return true;
    }

private:
    bool eat(const std::string& phrase) {
        const Words p = split(phrase);
        if (i_ + p.size() > w_.size() || !std::equal(p.begin(), p.end(), w_.begin() + long(i_))) return false;
        i_ += p.size();
        return true;
    }
    std::string peek(size_t k = 0) const { return i_ + k < w_.size() ? w_[i_ + k] : std::string(); }
    int value(size_t k = 0) const {
        const auto it = numbers().find(peek(k));
        return it == numbers().end() ? -1 : it->second;
    }
    bool expression(std::string& out) {
        if (!term(out)) return false;
        for (;;) {
            const char* op = eat("plus") ? " + " : eat("minus") ? " - " : eat("times") || eat("multiplied by") ? " * "
                           : eat("divided by") || eat("over") ? " / " : nullptr;
            if (!op) return true;
            std::string r;
            if (!term(r)) return false;
            out += op + r;
        }
    }
    bool term(std::string& out) {
        const bool neg = eat("minus") || eat("negative");
        eat("the");
        const bool root = eat("square root of");
        eat("the");
        std::string v;
        if (eat("pi")) v = "pi";
        else if (variable(v)) {}
        else if (eat("twice") || eat("double")) { eat("the"); if (!variable(v)) return false; v = "2 * " + v; compound_ = true; }
        else if (!quantity(v)) return false;
        if (root) { v = "sqrt(" + v + ")"; compound_ = false; }
        if (eat("squared")) v = (compound_ || v.find(' ') != std::string::npos ? "(" + v + ")" : v) + "^2";
        else if (compound_) v = "(" + v + ")";
        compound_ = false;
        out = (neg ? "-" : "") + v;
        return true;
    }
    bool variable(std::string& out) {
        for (const auto& n : names_) {
            if (i_ + n.first.size() > w_.size()) continue;
            if (!std::equal(n.first.begin(), n.first.end(), w_.begin() + long(i_))) continue;
            i_ += n.first.size();
            out = n.second;
            return true;
        }
        return false;
    }
    bool twoDigits(int& v) {  // 1 to 99
        const int a = value();
        if (a < 1) return false;
        ++i_;
        v = a;
        if (a >= 20 && value() >= 1 && value() <= 9) v += value(), ++i_;
        return true;
    }
    bool below1000(double& v) {
        int a = 0, b = 0;
        if (peek() == "a" && peek(1) == "hundred") { a = 1; ++i_; }
        else if (!twoDigits(a)) return false;
        if (a < 20 && eat("hundred")) {
            const size_t save = i_;
            eat("and");
            // "one hundred and a half" and "one hundred and three eighths" have a fraction after "and".
            double f;
            const size_t at = i_;
            if (fraction(f)) { i_ = save; b = 0; }
            else { i_ = at; if (!twoDigits(b)) { i_ = save; b = 0; } }
            v = a * 100 + b;
            return true;
        }
        if (a <= 9) {
            if (value() >= 10) { twoDigits(b); v = a * 100 + b; return true; }  // "two fifty" is 250.
            std::string digits = std::to_string(a);                             // "one two five" is 125.
            while (value() >= 0 && value() <= 9) digits += char('0' + value()), ++i_;
            v = std::stod(digits);
            return digits.size() <= 9;
        }
        v = a;
        return true;
    }
    bool whole(double& v) {
        if (value() == 0) { ++i_; v = 0; return true; }
        if (peek() == "a" && peek(1) == "thousand") { v = 1; ++i_; }
        else if (!below1000(v)) return false;
        if (!eat("thousand")) return true;
        v *= 1000;
        const size_t save = i_;
        eat("and");
        double r, f;
        const size_t at = i_;
        if (fraction(f)) { i_ = save; return true; }
        i_ = at;
        if (below1000(r)) v += r; else i_ = save;
        return true;
    }
    bool fraction(double& v) {
        static const std::map<std::string, int> parts = {
            {"half", 2}, {"third", 3}, {"thirds", 3}, {"quarter", 4}, {"quarters", 4}, {"eighth", 8}, {"eighths", 8},
            {"sixteenth", 16}, {"sixteenths", 16}};
        const size_t save = i_;
        int n = 1;
        if (!eat("a") && !eat("an") && value() > 0) {
            // "twenty one thirty seconds": use both words, but do not use "thirty".
            n = value(); ++i_;
            if (n >= 20 && value() >= 1 && value() <= 9) n += value(), ++i_;
        }
        int d = 0;
        const auto it = parts.find(peek());
        if (it != parts.end()) { d = it->second; ++i_; }
        else if (eat("thirty second") || eat("thirty seconds")) d = 32;
        else if (eat("sixty fourth") || eat("sixty fourths")) d = 64;
        if (!d) { i_ = save; return false; }
        v = double(n) / d;
        return true;
    }
    bool unit(double& v, std::string& u) {
        static const std::map<std::string, std::string> m = {
            {"millimeter", "mm"}, {"millimetre", "mm"}, {"centimeter", "cm"}, {"centimetre", "cm"}, {"meter", "m"},
            {"metre", "m"}, {"inch", "in"}, {"inche", "in"}, {"degree", "deg"}};
        std::string w = peek();
        if (w == "thou") { ++i_; v /= 1000; u = "in"; return true; }
        if (!w.empty() && w.back() == 's') w.pop_back();
        const auto it = m.find(w);
        if (it == m.end()) return false;
        ++i_;
        u = it->second;
        return true;
    }
    bool quantity(std::string& out) {
        double v = 0, f;
        std::string u;
        const auto is = [&](const char* a, const char* b) { return peek(1) == a || peek(1) == b; };
        const bool one = (peek() == "a" || peek() == "an") && (is("inch", "inches") || is("foot", "feet"));  // "an inch"
        const auto andPart = [&](double& x) {  // "and a half"
            const size_t save = i_;
            if (eat("and") && fraction(f)) x += f; else i_ = save;
        };
        if (!one && fraction(v)) {
            const size_t save = i_;
            eat("of");
            eat("the");
            std::string n;
            if (variable(n)) { out = text(v) + " * " + n; compound_ = true; return true; }
            i_ = save;
            eat("of");
            eat("an") || eat("a");
            if (!unit(v, u)) i_ = save;
        } else {
            if (one) v = 1, ++i_;
            const bool have = one || whole(v);
            if (eat("point")) {
                std::string d = ".";
                while (value() >= 0) {
                    if (value() <= 9) { d += char('0' + value()); ++i_; continue; }
                    int x = 0;
                    twoDigits(x);
                    d += std::to_string(x);
                }
                if (d.size() < 2) return false;
                v += std::stod(d);
            } else if (!have) return false;
            else {
                andPart(v);
            }
            if (eat("foot") || eat("feet")) {
                double in = 0;
                if (below1000(in)) { andPart(in); eat("inches") || eat("inch"); }
                else andPart(v);  // "a foot and a half"
                v = v * 12 + in;
                u = "in";
            } else if (unit(v, u) && w_[i_ - 1].rfind("inch", 0) == 0) andPart(v);
        }
        out = text(v) + (u.empty() ? "" : " " + u);
        return true;
    }
    Words w_;
    std::vector<std::pair<Words, std::string>> names_;
    size_t i_ = 0;
    bool compound_ = false;
};
}
const std::vector<SizeRule>& sizeRules() {
    static const std::vector<SizeRule> v = {
        {{"rect", "rect_center"}, {{"width", ""}, {"length", ""}}, {"height", "depth", "width"}, {}},
        {{"box"}, {{"width", ""}, {"length", ""}}, {"depth", "width"}, {"height"}},
        {{"slot"}, {{"length", ""}}, {"width"}, {}},
        {{"line"}, {{"length", ""}}, {"angle"}, {}},   // The angle has degrees: "line ten forty five degrees".
        {{"cylinder"}, {{"radius", ""}, {"diameter", " / 2"}}, {"height", "length"}, {}},
        {{"chamfer"}, {{"size", ""}}, {"size"}, {}},
        {{"sphere"}, {{"radius", ""}, {"diameter", " / 2"}}, {}, {}},
        {{"circle"}, {{"diameter", ""}, {"radius", " * 2"}}, {}, {}},
        {{"hole"}, {{"diameter", ""}, {"radius", " * 2"}}, {"depth"}, {}},
        {{"pad", "pocket", "screw_post"}, {{"height", ""}, {"depth", ""}, {"length", ""}}, {}, {}},
        {{"fillet"}, {{"radius", ""}, {"size", ""}}, {"radius"}, {}},
        {{"shell", "rib"}, {{"thickness", ""}}, {}, {}},
        {{"thread"}, {{"pitch", ""}}, {}, {}},
        {{"helix"}, {{"pitch", ""}}, {"turns"}, {}},
        {{"gear"}, {{"module", ""}}, {"teeth"}, {"height", "thickness"}},
        {{"linear3d"}, {{"count", ""}}, {"distance"}, {}},
        {{"polar3d", "path3d"}, {{"count", ""}}, {}, {}}};
    return v;
}
const std::vector<std::string>& sizeNames() {
    static const std::vector<std::string> v = {"length", "width", "height", "depth", "radius", "diameter", "distance", "angle",
                                                 "thickness", "size", "count", "pitch", "turns", "gap", "teeth", "module", "border"};
    return v;
}
namespace {
bool isNumber(const std::string& s) { return !s.empty() && s.find_first_not_of("-.0123456789") == std::string::npos; }
// "two by three inches": the unit of the last number is for all numbers.
void shareUnit(const std::string& last, const std::vector<std::string*>& others) {
    const size_t space = last.find(' ');
    if (space == std::string::npos || !isNumber(last.substr(0, space)) || last.find_first_not_of("abcdefghijklmnopqrstuvwxyz", space + 1) != std::string::npos) return;
    for (const auto* o : others) if (!isNumber(*o)) return;
    for (auto* o : others) *o += last.substr(space);
}
// One size. A name is not necessary.
bool readSize(const Words& w, size_t b, size_t e, const std::vector<std::string>& vars, Size& out) {
    const auto value = [&](size_t from) {
        std::string s;
        for (size_t i = from; i < e; ++i) s += (i > from ? " " : "") + w[i];
        return wordsToExpr(s, vars, out.expr);
    };
    out.name.clear();
    if (!value(b)) {
        if (b + 1 >= e || std::find(sizeNames().begin(), sizeNames().end(), w[b]) == sizeNames().end() || !value(b + 1)) return false;
        out.name = w[b];
    }
    size_t at = out.expr.find(" deg");
    if (at == std::string::npos) return true;
    if (out.name.empty()) {
        // "ten minus forty five degrees" is a length and a negative angle. "five forty five degrees" is not 545 degrees.
        if (out.expr.find(" + ") != std::string::npos || out.expr.find(" - ") != std::string::npos) return false;
        if (isNumber(out.expr.substr(0, at)) && std::abs(std::stod(out.expr)) > 360) return false;
    } else if (out.name != "angle") return false;
    out.name = "angle";
    for (; at != std::string::npos; at = out.expr.find(" deg")) out.expr.erase(at, 4);
    return true;
}
bool hasUnit(const Words& w, size_t e) {
    static const std::vector<std::string> units = {"millimeter", "millimetre", "centimeter", "centimetre", "meter", "metre", "inch", "inche", "foot", "feet", "thou"};
    std::string u = w[e - 1];
    if (u.back() == 's') u.pop_back();
    return std::find(units.begin(), units.end(), u) != units.end();
}
bool readSizeList(const Words& w, size_t b, size_t count, const std::vector<std::string>& vars, std::vector<Size>& out) {
    Size s;
    if (count == 1) {
        if (!readSize(w, b, w.size(), vars, s)) return false;
        out.push_back(s);
        return true;
    }
    for (size_t i = b + 1; i < w.size(); ++i) {
        if (!readSize(w, b, i, vars, s)) continue;
        const bool joint = w[i] == "by" || w[i] == "and" || w[i] == "at";
        const size_t old = out.size();
        out.push_back(s);
        // Without a word between them, two numbers can sound like one. Then a unit, a name or degrees must divide them.
        if (readSizeList(w, i + joint, count - 1, vars, out) && (joint || hasUnit(w, i) || !out[old + 1].name.empty())) return true;
        out.resize(old);
    }
    return false;
}
}
bool wordsToSizes(const std::string& words, const std::vector<std::string>& vars, std::vector<Size>& out) {
    Words w = split(words);
    for (size_t i = 0; i < w.size(); ++i) {   // "at an angle of forty five" is "angle forty five".
        if (w[i] != "angle") continue;
        if (i + 1 < w.size() && w[i + 1] == "of") w.erase(w.begin() + long(i) + 1);
        if (i > 0 && w[i - 1] == "an") w.erase(w.begin() + long(--i));
        if (i > 0 && w[i - 1] == "at") w.erase(w.begin() + long(--i));
    }
    for (size_t count = 1; count <= 3; ++count) {
        out.clear();
        if (!w.empty() && readSizeList(w, 0, count, vars, out)) {
            std::vector<std::string*> lengths;
            bool named = false;
            for (auto& s : out) if (s.name != "angle") { lengths.push_back(&s.expr); named = named || !s.name.empty(); }
            if (!named && lengths.size() > 1) {
                const std::string last = *lengths.back();
                lengths.pop_back();
                shareUnit(last, lengths);
            }
            return true;
        }
    }
    out.clear();
    return false;
}
namespace {
// Reads the sizes after a tool name. A size that the user did not say stays empty.
bool readSizes(const std::string& id, const Words& w, const std::vector<std::string>& vars, Command& c) {
    const auto value = [&](size_t b, size_t e, std::string& out) {
        std::string s;
        for (size_t i = b; i < e; ++i) s += (i > b ? " " : "") + w[i];
        return wordsToExpr(s, vars, out);
    };
    if (id == "line") {
        std::string s;
        for (const auto& x : w) s += x + " ";
        std::vector<Size> z;
        if (!wordsToSizes(s, vars, z) || z.size() > 2) return false;
        for (const auto& x : z) {
            std::string& to = x.name == "angle" ? c.expr2 : c.expr;
            if (!to.empty() || (!x.name.empty() && x.name != "angle" && x.name != "length")) { c.expr.clear(); c.expr2.clear(); return false; }
            to = x.expr;
        }
        if (c.expr.empty()) c.expr2.clear();   // A direction without a length is not sufficient.
        return !c.expr.empty();
    }
    if (value(0, w.size(), c.expr)) return true;
    const SizeRule* rule = nullptr;
    for (const auto& r : sizeRules()) if (std::find(r.ids.begin(), r.ids.end(), id) != r.ids.end()) rule = &r;
    if (!rule) return false;
    const auto first = [&](size_t b, size_t e) {  // "radius ten"
        for (const auto& f : rule->first) {
            if (b >= e || w[b] != f.word || !value(b + 1, e, c.expr)) continue;
            const std::string change = f.change;
            const bool sum = c.expr.find(" + ") != std::string::npos || c.expr.find(" - ") != std::string::npos;
            if (!change.empty()) c.expr = (sum ? "(" + c.expr + ")" : c.expr) + change;
            return true;
        }
        return false;
    };
    const auto named = [&](const std::vector<std::string>& names, size_t b, size_t e, std::string& out) {  // "height thirty"
        for (const auto& s : names) if (b < e && w[b] == s && value(b + 1, e, out)) return true;
        return false;
    };
    const auto second = [&](size_t b, size_t e) { return named(rule->second, b, e, c.expr2); };
    const auto third = [&](size_t b, size_t e) { return named(rule->third, b, e, c.expr3); };
    const auto after = [&](size_t i) { return w[i] == "by" || w[i] == "and" ? i + 1 : i; };
    if (first(0, w.size())) return true;
    for (size_t i = 1; i + 1 < w.size(); ++i) {
        const size_t next = after(i);
        if (w[i] == "by" && !rule->second.empty() && value(0, i, c.expr) && value(next, w.size(), c.expr2)) {
            shareUnit(c.expr2, {&c.expr});
            return true;
        }
        if (first(0, i) && second(next, w.size())) return true;
        if (second(0, i) && first(next, w.size())) return true;
        c.expr2.clear();
        if (first(0, i) && third(next, w.size())) return true;
        if (third(0, i) && first(next, w.size())) return true;
        for (size_t j = i + 1; !rule->third.empty() && j + 1 < w.size(); ++j) {
            const size_t last = after(j);
            if (w[i] == "by" && w[j] == "by" && value(0, i, c.expr) && value(next, j, c.expr2) && value(last, w.size(), c.expr3)) {
                shareUnit(c.expr3, {&c.expr, &c.expr2});
                return true;
            }
            if (first(0, i) && second(next, j) && third(last, w.size())) return true;
        }
        c.expr3.clear();
    }
    c.expr.clear();
    c.expr2.clear();
    c.expr3.clear();
    return false;
}
}
const std::vector<std::string> kVerbs = {"draw", "add", "make", "use", "select", "start"};
bool wordsToExpr(const std::string& words, const std::vector<std::string>& v, std::string& expr) { return Parser(words, v).run(expr); }
std::string wordsToName(const std::string& words) {
    static const std::vector<std::string> reserved = {"pi", "sin", "cos", "tan", "sqrt", "abs"};
    // The model prefers these common words, but a CAD name uses the second word.
    static const std::map<std::string, std::string> cad = {
        {"whole", "hole"}, {"death", "depth"}, {"clarence", "clearance"}, {"with", "width"}, {"hight", "height"}};
    std::string n;
    for (std::string w : split(words)) {
        const auto better = cad.find(w);
        if (better != cad.end()) w = better->second;
        const auto it = numbers().find(w);
        const std::string part = !n.empty() && it != numbers().end() ? std::to_string(it->second) : w;
        std::string clean;
        for (char c : part) if (std::isalnum((unsigned char)c)) clean += c;
        if (!clean.empty()) n += (n.empty() ? "" : "_") + clean;
    }
    if (std::find(reserved.begin(), reserved.end(), n) != reserved.end()) n += "_1";
    return n;
}
bool wordsToCommand(const std::string& words, const std::vector<std::string>& vars, const Commands& commands, Command& c) {
    Words w = split(words);
    if (words == "o k") w = {"okay"};
    // Ignore "draw a" in "draw a circle" and "tool" in "line tool".
    size_t first = 0;
    for (const auto& k : kVerbs) if (first == 0 && w.size() > 1 && w[0] == k) first = 1;
    if (first + 1 < w.size() && (w[first] == "a" || w[first] == "an" || w[first] == "the")) ++first;
    // The longest phrase is used, so "center rectangle" is found before "center".
    size_t best = 0;
    for (size_t from : {size_t(0), first}) for (const auto& k : commands) {
        const Words p = split(k.first);
        if (p.size() <= best || from + p.size() > w.size() || !std::equal(p.begin(), p.end(), w.begin() + long(from))) continue;
        size_t at = from + p.size();
        if (at < w.size() && w[at] == "tool") ++at;
        Command found{k.second, "", "", "", ""};
        const Words rest(w.begin() + long(at), w.end());
        if (!rest.empty() && (!takesValue(k.second) || !readSizes(k.second, rest, vars, found))) continue;
        best = p.size();
        c = found;
    }
    if (best) return true;
    size_t b = 0;
    if (w.size() > 1 && w[0] == "new" && w[1] == "variable") b = 2;
    else if (!w.empty() && (w[0] == "set" || w[0] == "make" || w[0] == "variable")) b = 1;
    if (b < w.size() && w[b] == "the") ++b;
    for (size_t i = b + 1; i < w.size(); ++i) {
        size_t e = i + 1;
        if (w[i] == "equal" && e < w.size() && w[e] == "to") ++e;
        else if (w[i] != "equals" && w[i] != "to" && w[i] != "is") continue;
        std::string name, rest;
        for (size_t k = b; k < i; ++k) name += (k > b ? " " : "") + w[k];
        for (size_t k = e; k < w.size(); ++k) rest += (k > e ? " " : "") + w[k];
        std::string expr, id = wordsToName(name);
        for (const auto& v : vars) for (const auto& f : spokenForms(v)) if (f == name) id = v;
        if (id.empty() || !wordsToExpr(rest, vars, expr)) return false;
        c = {"var.set", id, expr, "", ""};
        return true;
    }
    return false;
}
const std::vector<std::string>& nameWords() {
    static const std::vector<std::string> v = {
        "angle", "arm", "axis", "back", "bar", "base", "beam", "bearing", "bend", "block", "body", "bolt", "bore",
        "bottom", "box", "bracket", "cap", "case", "center", "chamfer", "channel", "circle", "clearance", "clip",
        "corner", "count", "cover", "cut", "depth", "diameter", "distance", "door", "edge", "end", "face", "fillet",
        "flange", "foot", "frame", "front", "gap", "gear", "groove", "grip", "handle", "head", "height", "hinge",
        "hole", "hook", "hub", "inner", "inset", "inside", "joint", "key", "knob", "large", "layer", "left", "leg",
        "length", "lid", "lip", "lower", "main", "margin", "middle", "motor", "mount", "neck", "notch", "nozzle", "nut",
        "offset", "opening", "outer", "outside", "overlap", "pad", "panel", "peg", "pin", "pipe", "pitch", "plate",
        "pocket", "post", "radius", "rail", "ratio", "rib", "right", "rim", "ring", "rod", "roller", "rotor", "screw",
        "seat", "shaft", "shelf", "shell", "side", "size", "sleeve", "slope", "slot", "small", "socket", "space",
        "spacer", "spacing", "spring", "stand", "step", "stop", "strap", "support", "tab", "taper", "teeth",
        "thickness", "thread", "tip", "tolerance", "tooth", "top", "total", "travel", "tube", "upper", "valve", "wall",
        "washer", "web", "wheel", "width", "wing", "wire"};
    return v;
}
}
