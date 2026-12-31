// SPDX-License-Identifier: LGPL-2.1-or-later
#include "understand.h"
#include <algorithm>
#include <sstream>
namespace occuvoice {
namespace {
// Limits for Heard::loss. They come from the tests in test/. A larger limit accepts more words, but gives more errors.
constexpr double kMaxLoss = 8, kMaxLossTool = 10, kMaxLossAction = 7, kMaxLossStrict = 3, kMaxLossName = 6;
}
bool isAction(const std::string& id) {
    static const std::vector<std::string> v = {
        "undo", "redo", "ok", "cancel", "save", "files", "delete", "help", "history", "variables", "select", "sketch.close",
        "finish_sketch", "view.lock", "view.unlock", "lock_view", "unlock_view", "fit_view", "auto_snap"};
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
        u.ok = h.loss <= (id == "ok" || id == "delete" ? kMaxLossStrict : isAction(id) ? kMaxLossAction : u.command.expr.empty() ? kMaxLossTool : kMaxLoss);
        u.text = h.words;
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
