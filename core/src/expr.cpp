// SPDX-License-Identifier: LGPL-2.1-or-later
#include "expr.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <set>
namespace vrcad {
namespace {
const std::set<std::string> kFunctions = {"sin", "cos", "tan", "sqrt", "abs"};
// Functions of file version 14. A variable in an older file can have one of these names. Thus only a name before a "(" is the function.
const std::set<std::string> kNewFunctions = {"floor", "ceil", "round", "min", "max"};
constexpr double kPi = 3.14159265358979323846;
using Lookup = std::function<bool(const std::string&, double&, std::string&)>;
struct Parser {
    const std::string& s; const Lookup& look; std::string& err; size_t i = 0;
    int depth = 0; bool divisor = false;
    static double unit(const std::string& u) { return u == "mm" || u == "deg" ? 1 : u == "cm" ? 10 : u == "m" ? 1000 : u == "in" ? 25.4 : 0; }
    // "3/8 in" and "1 1/2 in": the unit belongs to the full fraction. After "/", the first number is a divisor, and this rule is not applicable.
    bool fraction(double& v) {
        size_t p = i; auto space = [&] { while (p < s.size() && std::isspace((unsigned char)s[p])) ++p; };
        auto number = [&](double& x, bool whole) { size_t b = p; while (p < s.size() && (std::isdigit((unsigned char)s[p]) || (!whole && s[p] == '.'))) ++p; const std::string n = s.substr(b, p - b); if (n.empty() || n == ".") return false; char* e = nullptr; x = std::strtod(n.c_str(), &e); return !*e; };
        double whole = 0, a = 0, b = 0; if (!number(a, false)) return false;
        const bool wide = p < s.size() && std::isspace((unsigned char)s[p]); space();
        if (p < s.size() && std::isdigit((unsigned char)s[p])) { if (!wide || a != std::floor(a)) return false; whole = a; if (!number(a, true)) return false; space(); }
        if (p >= s.size() || s[p] != '/') return false;
        ++p; space(); if (!number(b, false)) return false;
        space(); size_t w = p; while (p < s.size() && std::isalpha((unsigned char)s[p])) ++p;
        const double u = unit(s.substr(w, p - w)); if (u == 0 || b == 0 || (p < s.size() && (std::isalnum((unsigned char)s[p]) || s[p] == '_'))) return false;
        v = (whole + a / b) * u; i = p; return true;
    }
    void ws() { while (i < s.size() && std::isspace((unsigned char)s[i])) ++i; }
    bool eat(char c) { ws(); if (i < s.size() && s[i] == c) { ++i; return true; } return false; }
    bool fail(const std::string& m) { if (err.empty()) err = m; return false; }
    bool sum(double& v) {
        if (!product(v)) return false;
        for (;;) {
            double r;
            if (eat('+')) { if (!product(r)) return false; v += r; }
            else if (eat('-')) { if (!product(r)) return false; v -= r; }
            else return true;
        }
    }
    bool product(double& v) {
        if (!unary(v)) return false;
        for (;;) {
            double r;
            if (eat('*')) { if (!unary(r)) return false; v *= r; }
            else if (eat('/')) { divisor = true; const bool ok = unary(r); divisor = false; if (!ok) return false; if (r == 0) return fail("Division by zero"); v /= r; }
            else return true;
        }
    }
    bool unary(double& v) {
        if (++depth > 200) return fail("Expression is too long");
        bool ok;
        if (eat('-')) { ok = unary(v); v = -v; }
        else if (eat('+')) ok = unary(v);
        else ok = power(v);
        --depth;
        return ok;
    }
    bool power(double& v) {
        if (!atom(v)) return false;
        if (eat('^')) { double e; if (!unary(e)) return false; v = std::pow(v, e); }
        return true;
    }
    bool atom(double& v) {
        ws();
        if (i >= s.size()) return fail("A value is missing");
        if (eat('(')) { divisor = false; if (!sum(v)) return false; return eat(')') || fail("A ) is missing"); }
        if (std::isdigit((unsigned char)s[i]) || s[i] == '.') {
            if (!divisor && fraction(v)) return true;
            divisor = false; size_t b = i;
            while (i < s.size() && (std::isdigit((unsigned char)s[i]) || s[i] == '.')) ++i;
            std::string n = s.substr(b, i - b);
            char* e = nullptr;
            v = std::strtod(n.c_str(), &e);
            if (*e) return fail("Incorrect number: " + n);
            size_t save = i; ws(); b = i;
            while (i < s.size() && std::isalpha((unsigned char)s[i])) ++i;
            std::string u = s.substr(b, i - b);
            if (u.empty()) i = save;
            else if (unit(u) != 0) v *= unit(u);
            else return fail("Unknown unit: " + u);
            return true;
        }
        if (std::isalpha((unsigned char)s[i]) || s[i] == '_') {
            size_t b = i;
            while (i < s.size() && (std::isalnum((unsigned char)s[i]) || s[i] == '_')) ++i;
            std::string n = s.substr(b, i - b);
            if (eat('(')) {
                divisor = false; double a; if (!sum(a)) return false;
                if (n == "min" || n == "max") {
                    int count = 1; while (eat(',')) { double b; if (!sum(b)) return false; a = n == "min" ? std::min(a, b) : std::max(a, b); ++count; }
                    if (count < 2) return fail("Write two or more values with a comma, for example " + n + "(5, 8)");
                }
                if (!eat(')')) return fail("A ) is missing");
                if (n == "sin") v = std::sin(a * kPi / 180); else if (n == "cos") v = std::cos(a * kPi / 180);
                else if (n == "tan") v = std::tan(a * kPi / 180); else if (n == "sqrt") v = std::sqrt(a);
                else if (n == "abs") v = std::fabs(a);
                // The sum of 0.1 and 0.2 is not exactly 0.3. Such a small error must not change the result.
                else if (n == "floor") v = std::floor(a + 1e-9); else if (n == "ceil") v = std::ceil(a - 1e-9); else if (n == "round") v = std::round(a + (a < 0 ? -1e-9 : 1e-9));
                else if (n == "min" || n == "max") v = a;
                else return fail("Unknown function: " + n);
                return true;
            }
            if (n == "pi") { v = kPi; return true; }
            return look(n, v, err);
        }
        return fail(std::string("Unexpected character: ") + s[i]);
    }
};
bool evalWith(const std::string& t, const Lookup& l, double& out, std::string& err) {
    Parser p{t, l, err};
    if (!p.sum(out)) return false;
    p.ws();
    if (p.i != t.size()) return p.fail("Unexpected text: " + t.substr(p.i));
    if (!std::isfinite(out)) return p.fail("The result is not a number");
    return true;
}
}
bool newFunction(const std::string& t) {
    for (size_t i = 0; i < t.size();) {
        if (!(std::isalnum((unsigned char)t[i]) || t[i] == '_')) { ++i; continue; }
        size_t k = i; while (k < t.size() && (std::isalnum((unsigned char)t[k]) || t[k] == '_')) ++k;
        size_t q = k; while (q < t.size() && std::isspace((unsigned char)t[q])) ++q;
        if (q < t.size() && t[q] == '(' && kNewFunctions.count(t.substr(i, k - i))) return true;
        i = k;
    }
    return false;
}
bool validName(const std::string& n) {
    if (n.empty() || !(std::isalpha((unsigned char)n[0]) || n[0] == '_')) return false;
    for (char c : n) if (!(std::isalnum((unsigned char)c) || c == '_')) return false;
    return n != "pi" && !kFunctions.count(n);
}
bool evalExpr(const std::string& t, const std::map<std::string, double>& vars, double& out, std::string& err) {
    err.clear();
    return evalWith(t, [&](const std::string& n, double& v, std::string& e) {
        auto it = vars.find(n);
        if (it == vars.end()) { e = "Unknown variable: " + n; return false; }
        v = it->second; return true;
    }, out, err);
}
bool evalVariables(const std::vector<Variable>& vs, std::map<std::string, double>& out, std::string& err) {
    out.clear(); err.clear();
    std::map<std::string, std::string> src;
    for (auto& v : vs) src[v.name] = v.expr;
    std::set<std::string> active;
    std::function<bool(const std::string&, double&, std::string&)> get;
    Lookup look = [&](const std::string& n, double& v, std::string& e) { return get(n, v, e); };
    get = [&](const std::string& n, double& v, std::string& e) {
        if (auto it = out.find(n); it != out.end()) { v = it->second; return true; }
        auto s = src.find(n);
        if (s == src.end()) { e = "Unknown variable: " + n; return false; }
        if (!active.insert(n).second) { e = "Variable loop: " + n; return false; }
        bool ok = evalWith(s->second, look, v, e);
        active.erase(n);
        if (ok) out[n] = v;
        return ok;
    };
    for (auto& v : vs) { double x; if (!get(v.name, x, err)) return false; }
    return true;
}
}
