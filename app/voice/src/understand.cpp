// SPDX-License-Identifier: LGPL-2.1-or-later
#include "understand.h"
#include <algorithm>
#include <map>
#include <sstream>
namespace occuvoice {
namespace {
// Limits for Heard::loss. They come from the tests in test/. A larger limit accepts more words, but gives more errors.
constexpr double kMaxLoss = 8, kMaxLossTool = 11, kMaxLossAction = 9, kMaxLossStrict = 3, kMaxLossName = 6, kMaxLossNewName = 3;

// Reads "set antenna to forty" from the words without a grammar. Thus a new name can use all words.
bool newVariable(const std::string& free, const std::vector<std::string>& vars, Command& out) {
    static const std::map<std::string, std::string> same = {{"for", "four"}, {"fore", "four"}, {"to", "two"}, {"too", "two"}, {"won", "one"}, {"ate", "eight"}};
    std::istringstream in(free);
    std::vector<std::string> w;
    for (std::string x; in >> x;) w.push_back(x);
    size_t b = 0;
    if (w.size() > 1 && w[0] == "new" && w[1] == "variable") b = 2;
    else if (!w.empty() && (w[0] == "set" || w[0] == "variable")) b = 1;
    if (!b) return false;
    if (b < w.size() && w[b] == "the") ++b;
    for (size_t i = b + 1; i + 1 < w.size() && i <= b + 4; ++i) {
        if (w[i] != "to" && w[i] != "equals" && w[i] != "is") continue;
        std::string name, value;
        for (size_t k = b; k < i; ++k) name += (k > b ? " " : "") + w[k];
        for (size_t k = i + 1; k < w.size(); ++k) {
            const auto it = same.find(w[k]);
            value += (value.empty() ? "" : " ") + (it == same.end() ? w[k] : it->second);
        }
        std::string expr;
        if (!wordsToExpr(value, vars, expr)) continue;
        std::string id = wordsToName(name);
        for (const auto& v : vars) for (const auto& f : spokenForms(v)) if (f == name) id = v;
        out = {"var.set", id, expr, ""};
        return !id.empty();
    }
    return false;
}
}
bool isAction(const std::string& id) {
    static const std::vector<std::string> v = {
        "undo", "redo", "ok", "cancel", "save", "files", "delete", "help", "history", "variables", "select", "sketch.close",
        "finish_sketch", "view.lock", "view.unlock", "lock_view", "unlock_view", "fit_view", "auto_snap", "solid_snap"};
    return std::find(v.begin(), v.end(), id) != v.end();
}
Understood understand(Mode mode, const Heard& h, const std::vector<std::string>& vars, const Commands& commands) {
    Understood u;
    u.words = h.words.empty() ? h.free : h.words;
    if (mode == Mode::Name) {
        // A name can have a word that is not in the list. Then use the words without a grammar.
        if (h.words.empty() || h.loss > kMaxLossName) u.words = h.free;
        const auto spaces = std::count(u.words.begin(), u.words.end(), ' ');
        u.text = wordsToName(u.words);
        u.ok = !u.text.empty() && spaces < 5;
        return u;
    }
    if (mode == Mode::Number) {
        u.ok = !h.words.empty() && h.loss <= kMaxLoss && wordsToExpr(h.words, vars, u.text);
    } else if (!h.words.empty() && wordsToCommand(h.words, vars, commands, u.command)) {
        // A noise can sound like "okay", and "delete" removes work. The user can easily undo an incorrect tool, so its limit is larger.
        const std::string& id = u.command.id;
        const bool oneWord = h.words.find(' ') == std::string::npos;
        u.ok = h.loss <= (oneWord && (id == "ok" || id == "delete") ? kMaxLossStrict : isAction(id) ? kMaxLossAction : u.command.expr.empty() ? kMaxLossTool : kMaxLoss);
        u.text = h.words;
    }
    // The words without a grammar are better for a name that is not in the list of words.
    Command c;
    if (mode == Mode::Command && (!u.ok || h.loss > kMaxLossNewName) && newVariable(h.free, vars, c)) {
        u.command = c;
        u.ok = true;
        u.words = u.text = h.free;
    }
    if (!u.ok) { u.words = h.free; u.text.clear(); }
    return u;
}
bool readCommands(const std::string& text, Commands& out) {
    out.clear();
    std::istringstream in(text);
    for (std::string l; std::getline(in, l);) {
        if (!l.empty() && l.back() == '\r') l.pop_back();
        const size_t e = l.find(" = ");
        if (l.empty() || l[0] == '#' || e == std::string::npos) continue;
        out.push_back({l.substr(0, e), l.substr(e + 3)});
    }
    return !out.empty();
}
}
