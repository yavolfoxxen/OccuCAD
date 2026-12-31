// SPDX-License-Identifier: LGPL-2.1-or-later
#include "expr.h"
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <set>
namespace vrcad {
namespace {
constexpr double kPi = 3.14159265358979323846;
using Lookup = std::function<bool(const std::string&, double&, std::string&)>;
struct Parser {
    const std::string& s; const Lookup& look; std::string& err; size_t i = 0;
    int depth = 0;
    void ws() { while (i < s.size() && std::isspace((unsigned char)s[i])) ++i; }
    bool eat(char c) { ws(); if (i < s.size() && s[i] == c) { ++i; return true; } return false; }
    bool fail(const std::string& m) { if (err.empty()) err = m; return false; }
    // Apply a trailing unit to the current product value, if present.
    // Consumes the unit only when it is known; unknown letters are left for the caller.
    bool applyUnitIfPresent(double& v) {
        size_t save = i;
        ws();
        size_t b = i;
        while (i < s.size() && std::isalpha((unsigned char)s[i])) ++i;
        std::string u = s.substr(b, i - b);
        if (u.empty()) { i = save; return true; }
        if (u == "mm" || u == "deg") return true;
        if (u == "cm") { v *= 10; return true; }
        if (u == "m") { v *= 1000; return true; }
        if (u == "in") { v *= 25.4; return true; }
        // Not a unit; restore position so the outer parser can report unexpected text.
        i = save;
        return true;
    }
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
            if (!applyUnitIfPresent(v)) return false;
            double r;
            if (eat('*')) { if (!unary(r)) return false; v *= r; }
            else if (eat('/')) { if (!unary(r)) return false; if (r == 0) return fail("Division by zero"); v /= r; }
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
        if (eat('(')) { if (!sum(v)) return false; return eat(')') || fail("A ) is missing"); }
        if (std::isdigit((unsigned char)s[i]) || s[i] == '.') {
            size_t b = i;
            while (i < s.size() && (std::isdigit((unsigned char)s[i]) || s[i] == '.')) ++i;
            std::string n = s.substr(b, i - b);
            char* e = nullptr;
            v = std::strtod(n.c_str(), &e);
            if (*e) return fail("Incorrect number: " + n);
            return true;
        }
        if (std::isalpha((unsigned char)s[i]) || s[i] == '_') {
            size_t b = i;
            while (i < s.size() && (std::isalnum((unsigned char)s[i]) || s[i] == '_')) ++i;
            std::string n = s.substr(b, i - b);
            if (eat('(')) {
                double a; if (!sum(a)) return false;
                if (!eat(')')) return fail("A ) is missing");
                if (n == "sin") v = std::sin(a * kPi / 180); else if (n == "cos") v = std::cos(a * kPi / 180);
                else if (n == "tan") v = std::tan(a * kPi / 180); else if (n == "sqrt") v = std::sqrt(a);
                else if (n == "abs") v = std::fabs(a);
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
bool validName(const std::string& n) {
    if (n.empty() || !(std::isalpha((unsigned char)n[0]) || n[0] == '_')) return false;
    for (char c : n) if (!(std::isalnum((unsigned char)c) || c == '_')) return false;
    return n != "pi";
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
