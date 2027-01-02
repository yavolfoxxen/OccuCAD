// SPDX-License-Identifier: LGPL-2.1-or-later
#include "understand.h"
#include <algorithm>
#include <map>
#include <set>
#include <sstream>
namespace occuvoice {
namespace {
// Limits for Heard::loss. They come from the tests in test/. A larger limit accepts more words, but gives more errors.
constexpr double kMaxLoss = 8, kMaxLossTool = 11, kMaxLossToolWord = 10, kMaxLossAction = 9, kMaxLossStrict = 3, kMaxLossName = 6, kMaxLossNewName = 3;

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
        out = {"var.set", id, expr, "", ""};
        return !id.empty();
    }
    return false;
}
}
namespace {
// True if one added, missing or changed letter makes the words equal.
bool oneLetter(const std::string& a, const std::string& b) {
    if (a.size() > b.size()) return oneLetter(b, a);
    if (b.size() - a.size() > 1) return false;
    size_t i = 0;
    while (i < a.size() && a[i] == b[i]) ++i;
    return a.compare(i + (a.size() == b.size() && i < a.size()), std::string::npos, b, i + (i < b.size()), std::string::npos) == 0;
}
// The consonants that a person hears: "delight", "delayed" and "delete" give "dlt".
std::string sound(const std::string& w) {
    std::string s;
    for (size_t i = 0; i < w.size(); ++i) {
        char c = w[i];
        const char next = i + 1 < w.size() ? w[i + 1] : ' ';
        if (std::string("aeiouywh'").find(c) != std::string::npos || (c == 'g' && next == 'h')) continue;
        if (c == 'p' && next == 'h') c = 'f';
        if (c == 'c') c = next == 'e' || next == 'i' || next == 'y' ? 's' : next == 'h' ? 'x' : 'k';   // x is the sound of "ch".
        if (c == 'q') c = 'k';
        if (c == 'z') c = 's';
        if (s.empty() || s.back() != c) s += c;
    }
    if (!s.empty() && s.back() == 'd') s.back() = 't';
    return s;
}
// The command whose name sounds almost the same as the one word without a grammar: "deleted" or "delight" is "delete".
// The model knows few short words alone. If two different commands are possible, there is no result.
bool nearCommand(const std::string& free, const Commands& commands, std::string& name, std::string& id) {
    if (free == "the light" || free == "day light") return nearCommand("delight", commands, name, id);
    std::string number;
    if (free.empty() || free.find(' ') != std::string::npos || wordsToExpr(free, {}, number)) return false;
    const std::string heard = sound(free);
    for (const bool letters : {true, false}) {
        id.clear();
        bool clear = true;
        for (const auto& c : commands) {
            const std::string& w = c.first;
            const bool same = letters ? (w.size() >= 5 || w == "okay") && w[0] == free[0] && oneLetter(free, w) : heard.size() >= 3 && sound(w) == heard;
            if (!same || w.find(' ') != std::string::npos) continue;
            clear = clear && (id.empty() || id == c.second);
            name = w;
            id = c.second;
        }
        if (!id.empty()) return clear;
    }
    return false;
}
}
bool isAction(const std::string& id) {
    static const std::vector<std::string> v = {
        "undo", "redo", "ok", "cancel", "save", "files", "delete", "help", "history", "variables", "select", "sketch.close",
        "finish_sketch", "view.lock", "view.unlock", "lock_view", "unlock_view", "fit_view", "auto_snap", "solid_snap", "snap_types", "model_lines"};
    return std::find(v.begin(), v.end(), id) != v.end();
}
bool takesValue(const std::string& id) {
    // A new tool that is not in this list can have a value. Then a noise after its name can become a number.
    static const std::set<std::string> no = {
        // Sketch
        "point", "horizontal", "vertical", "parallel", "perpendicular", "tangent", "equal", "coincident", "point_on", "symmetric",
        "midpoint", "lock", "trim", "extend", "mirror2d", "project", "construction", "text", "edit_text", "center_shapes", "connect_ends", "select_all",
        // Part
        "new_sketch", "edit_sketch", "points_sketch", "sweep", "sweep_cut", "loft", "join", "subtract", "common", "mirror3d",
        "move_solid", "copy_solid", "solids", "hide_solid", "only_solid", "show_solids", "print_side", "edit_feature", "edit_edges",
        "edit_faces", "edit_sections", "edit_path", "edit_body", "hide_feature", "copy_feature", "smooth_edges", "same_edges", "all_edges", "areas", "make_variable", "again",
        "datum_axis", "datum_point", "datum_solid", "show_datums", "edit_refs",
        // View and files
        "picture", "picture_edges", "picture_corners", "picture_level", "picture_move", "picture_part", "picture_sizes", "section", "lessons", "magnifier", "true_size", "real_room", "in_front", "view_front", "view_back", "view_left", "view_right", "view_top",
        "view_bottom", "view_corner", "open_part", "import", "save_as", "fit_scan"};
    if (id.rfind("scan_", 0) == 0) return id == "scan_outliers" || id == "scan_thin" || id == "scan_smooth" || id == "scan_range";
    if (id.rfind("snap_", 0) == 0) return false;
    return !isAction(id) && !no.count(id);
}
Understood understand(Mode mode, const Heard& h, const std::vector<std::string>& vars, const Commands& commands) {
    Understood u;
    const bool pad = mode == Mode::Value || mode == Mode::PadSizes;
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
    } else if (pad && (h.words == "okay" || h.words == "o k" || h.words == "cancel")) {
        // "okay" changes the part, so a noise must not start it.
        u.command.id = h.words == "cancel" ? "cancel" : "ok";
        u.ok = h.loss <= (u.command.id == "ok" ? kMaxLossStrict : kMaxLossAction);
        u.text = h.words;
    } else if (!pad && !h.words.empty() && wordsToCommand(h.words, vars, commands, u.command)) {
        // A noise can sound like "okay". Undo removes the result of all other commands, also of "delete", so their limits are larger.
        const std::string& id = u.command.id;
        const bool oneWord = h.words.find(' ') == std::string::npos;
        u.ok = h.loss <= (oneWord && id == "ok" ? kMaxLossStrict : isAction(id) ? kMaxLossAction : !u.command.expr.empty() ? kMaxLoss : oneWord ? kMaxLossToolWord : kMaxLossTool);
        u.text = h.words;
    } else if (mode == Mode::Shape && !h.words.empty() && wordsToSizes(h.words, vars, u.sizes)) {
        u.command = {kSizesId, "", "", "", ""};
        u.ok = h.loss <= kMaxLoss;
        u.text = h.words;
    } else if (mode != Mode::Command && mode != Mode::Shape && !h.words.empty() && wordsToExpr(h.words, vars, u.command.expr)) {
        u.command.id = kValueId;
        u.ok = h.loss <= kMaxLoss;
        u.text = h.words;
    } else if (mode == Mode::PadSizes && !h.words.empty() && wordsToSizes(h.words, vars, u.sizes)) {   // Not one number alone.
        u.command = {kSizesId, "", "", "", ""};
        u.ok = h.loss <= kMaxLoss;
        u.text = h.words;
    }
    // The words without a grammar are better for a name that is not in the list of words.
    Command c;
    if ((mode == Mode::Command || mode == Mode::Size || mode == Mode::Shape) && (!u.ok || h.loss > kMaxLossNewName) && newVariable(h.free, vars, c)) {
        u.command = c;
        u.ok = true;
        u.words = u.text = h.free;
    }
    std::string name, id;
    static const Commands answers = {{"okay", "ok"}, {"cancel", "cancel"}};
    // "delight" also sounds like the number "eight".
    const bool unsure = !pad && h.loss > kMaxLossStrict && (u.command.id == kValueId || u.command.id == kSizesId);
    if ((!u.ok || unsure) && mode != Mode::Number && nearCommand(h.free, pad ? answers : commands, name, id)) {
        u.command = {id, "", "", "", ""};
        u.ok = true;
        u.words = u.text = name;
    }
    if (!u.ok) { u.words = h.free; u.text.clear(); }
    if (u.command.id != kSizesId) u.sizes.clear();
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
