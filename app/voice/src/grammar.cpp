// SPDX-License-Identifier: LGPL-2.1-or-later
#include "grammar.h"
#include "understand.h"
#include <algorithm>
#include <cctype>
#include <sstream>
namespace occuvoice {
namespace {
const std::string kSpace = "\xE2\x96\x81";  // The token file uses this mark for the start of a word.
std::vector<std::string> split(const std::string& s) {
    std::istringstream in(s);
    std::vector<std::string> v;
    for (std::string w; in >> w;) v.push_back(w);
    return v;
}
}
bool Tokenizer::load(const std::string& fileText) {
    std::istringstream in(fileText);
    std::string t;
    int id;
    while (in >> t >> id) {
        if (t[0] == '#') continue;
        if (id < 0 || id > 100000) return false;
        if (int(text_.size()) <= id) text_.resize(id + 1);
        text_[id] = t;
        id_[t] = id;
    }
    return text_.size() > 3;
}
const std::vector<Tokenizer::Piece>& Tokenizer::pieces(const std::string& word) const {
    const auto known = pieces_.find(word);
    if (known != pieces_.end()) return known->second;
    std::string up = kSpace;
    for (char c : word) up += char(std::toupper((unsigned char)c));
    const int mark = int(kSpace.size()), n = int(word.size()) + 1;  // Position 0 is before the mark. Position 1 is after it.
    const auto byte = [&](int i) { return i ? mark + i - 1 : 0; };
    std::vector<Piece> out;
    for (int a = 0; a < n; ++a)
        for (int b = a + 1; b <= n; ++b) {
            const auto it = id_.find(up.substr(size_t(byte(a)), size_t(byte(b) - byte(a))));
            if (it != id_.end()) out.push_back({a, b, it->second});
        }
    return pieces_[word] = std::move(out);
}
std::vector<int> Tokenizer::shortTokens() const {
    std::vector<int> out;
    for (size_t i = 3; i < text_.size(); ++i) {
        const std::string& t = text_[i];
        const bool first = t.compare(0, kSpace.size(), kSpace) == 0;
        const size_t letters = t.size() - (first ? kSpace.size() : 0);
        // A longer token at the start of a word can be a real word, such as "cut" in "sweep cut".
        if (t[0] != '#' && letters >= 1 && letters <= (first ? 2 : 3)) out.push_back(int(i));
    }
    return out;
}
std::string Tokenizer::decode(const std::vector<int>& ids) const {
    std::string s;
    for (int i : ids) if (i < Grammar::kNoise) s += text_[i];
    for (size_t p; (p = s.find(kSpace)) != std::string::npos;) s.replace(p, kSpace.size(), " ");
    for (auto& c : s) c = char(std::tolower((unsigned char)c));
    return !s.empty() && s[0] == ' ' ? s.substr(1) : s;
}

Grammar::Part Grammar::word(const std::string& w) {
    // The model can divide a word in different ways, so all the ways are permitted.
    const int first = int(nodes_.size()), n = int(w.size()) + 1;
    for (int i = 0; i <= n; ++i) node();
    for (const auto& p : tok_.pieces(w)) nodes_[first + p.from].arcs.push_back({p.id, first + p.to});
    return {first, first + n};
}
Grammar::Part Grammar::phrase(const std::string& words) {
    const int in = node();
    int at = in;
    for (const auto& w : split(words)) { const Part p = word(w); nodes_[at].eps.push_back(p.in); at = p.out; }
    return {in, at};
}
Grammar::Part Grammar::any(const std::vector<std::string>& phrases) {
    std::vector<Part> p;
    for (const auto& s : phrases) p.push_back(phrase(s));
    return alt(p);
}
Grammar::Part Grammar::seq(std::initializer_list<Part> p) {
    Part r = *p.begin();
    for (auto it = p.begin() + 1; it != p.end(); ++it) { nodes_[r.out].eps.push_back(it->in); r.out = it->out; }
    return r;
}
Grammar::Part Grammar::alt(const std::vector<Part>& p) {
    const Part r{node(), node()};
    for (const Part& x : p) { nodes_[r.in].eps.push_back(x.in); nodes_[x.out].eps.push_back(r.out); }
    return r;
}
Grammar::Part Grammar::opt(Part p) {
    const Part r = alt({p});
    nodes_[r.in].eps.push_back(r.out);
    return r;
}
Grammar::Part Grammar::repeat(Part p) {
    const Part r = alt({p});
    nodes_[p.out].eps.push_back(p.in);
    return r;
}
Grammar::Part Grammar::chain(Part item, Part joiner) {
    const Part r = alt({item});
    nodes_[item.out].eps.push_back(joiner.in);
    nodes_[joiner.out].eps.push_back(item.in);
    return r;
}
Grammar::Part Grammar::noise() {
    const Part r{node(), node()};
    const int middle = node();
    for (int id : tok_.shortTokens()) {
        nodes_[r.in].arcs.push_back({id | kNoise, middle});
        nodes_[middle].arcs.push_back({id | kNoise, r.out});
    }
    nodes_[middle].eps.push_back(r.out);
    return r;
}
int Grammar::intern(std::vector<int> v) {
    seen_.resize(nodes_.size());
    ++round_;
    std::vector<int> all;
    while (!v.empty()) {
        const int n = v.back();
        v.pop_back();
        if (seen_[n] == round_) continue;
        seen_[n] = round_;
        all.push_back(n);
        v.insert(v.end(), nodes_[n].eps.begin(), nodes_[n].eps.end());
    }
    std::sort(all.begin(), all.end());
    const auto it = index_.find(all);
    if (it != index_.end()) return it->second;
    Set s;
    s.accept = std::binary_search(all.begin(), all.end(), final_);
    s.nodes = all;
    sets_.push_back(std::move(s));
    return index_[all] = int(sets_.size()) - 1;
}
void Grammar::finish(Part p) { final_ = p.out; intern({p.in}); }
const std::vector<std::pair<int, int>>& Grammar::next(int state) {
    if (!sets_[state].expanded) {
        std::map<int, std::vector<int>> by;
        for (int n : sets_[state].nodes) for (const auto& a : nodes_[n].arcs) by[a.first].push_back(a.second);
        std::vector<std::pair<int, int>> out;
        for (auto& b : by) out.push_back({b.first, intern(b.second)});
        sets_[state].next = std::move(out);
        sets_[state].expanded = true;
    }
    return sets_[state].next;
}

std::vector<std::string> spokenForms(const std::string& name) {
    static const char* digit[] = {"zero", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine"};
    static const std::map<char, std::string> letter = {
        {'b', "bee"}, {'c', "see"}, {'d', "dee"}, {'g', "gee"}, {'j', "jay"}, {'k', "kay"}, {'l', "el"}, {'m', "em"},
        {'n', "en"}, {'p', "pee"}, {'q', "cue"}, {'r', "are"}, {'t', "tea"}, {'u', "you"}, {'x', "ex"}, {'y', "why"}};
    std::vector<std::string> words;
    char kind = 0;
    for (size_t i = 0; i < name.size(); ++i) {
        const unsigned char c = (unsigned char)name[i];
        if (std::isdigit(c)) { words.push_back(digit[c - '0']); kind = 0; continue; }
        if (!std::isalpha(c)) { kind = 0; continue; }
        const char k = std::isupper(c) ? 'A' : 'a';
        if (!kind || (kind == 'a' && k == 'A')) words.emplace_back();
        words.back() += char(std::tolower(c));
        kind = k;
    }
    std::string plain, spelled;
    for (const auto& w : words) {
        plain += (plain.empty() ? "" : " ") + w;
        const auto it = w.size() == 1 ? letter.find(w[0]) : letter.end();
        spelled += (spelled.empty() ? "" : " ") + (it == letter.end() ? w : it->second);
    }
    if (plain.empty()) return {};
    if (spelled == plain) return {plain};
    return {plain, spelled};
}

namespace {
using P = Grammar::Part;
const std::vector<std::string> kDigit = {"one", "two", "three", "four", "five", "six", "seven", "eight", "nine"};
const std::vector<std::string> kZero = {"zero", "oh"};
const std::vector<std::string> kTeen = {"ten", "eleven", "twelve", "thirteen", "fourteen", "fifteen", "sixteen",
                                        "seventeen", "eighteen", "nineteen"};
const std::vector<std::string> kTens = {"twenty", "thirty", "forty", "fifty", "sixty", "seventy", "eighty", "ninety"};

P twoDigits(Grammar& g) { return g.alt({g.any(kTeen), g.seq({g.any(kTens), g.opt(g.any(kDigit))})}); }  // 10 to 99
P below1000(Grammar& g) {
    const P rest = g.seq({g.opt(g.word("and")), g.alt({g.any(kDigit), twoDigits(g)})});
    const P hundreds = g.seq({g.alt({g.word("a"), g.any(kDigit), g.any(kTeen)}), g.word("hundred"), g.opt(rest)});
    const P fast = g.seq({g.any(kDigit), g.alt({twoDigits(g), g.seq({g.any({"oh", "zero"}), g.any(kDigit)})})});
    return g.alt({g.any(kDigit), twoDigits(g), hundreds, fast});
}
P fraction(Grammar& g) {
    std::vector<std::string> odd = {"a", "one", "three", "five", "seven", "nine", "eleven", "thirteen", "fifteen", "seventeen", "nineteen"};
    std::vector<std::string> odd32 = odd;
    for (const char* t : {"twenty", "thirty", "forty", "fifty", "sixty"})
        for (const char* o : {"one", "three", "five", "seven", "nine"}) odd.push_back(std::string(t) + " " + o);
    odd32.insert(odd32.end(), odd.begin() + long(odd32.size()), odd.begin() + long(odd32.size()) + 6);  // Up to 31.
    return g.alt({g.any({"half", "a half", "one half", "quarter", "a quarter", "one quarter", "three quarters",
                         "three quarter", "a third", "one third", "two thirds"}),
                  g.seq({g.any({"an", "one"}), g.word("eighth")}),
                  g.seq({g.any({"three", "five", "seven"}), g.any({"eighths", "eighth"})}),
                  g.seq({g.any({"a", "one", "three", "five", "seven", "nine", "eleven", "thirteen", "fifteen"}),
                         g.any({"sixteenth", "sixteenths"})}),
                  g.seq({g.any(odd32), g.word("thirty"), g.any({"second", "seconds"})}),
                  g.seq({g.any(odd), g.word("sixty"), g.any({"fourth", "fourths"})})});
}
P unit(Grammar& g) {
    return g.any({"millimeter", "millimeters", "millimetre", "millimetres", "centimeter", "centimeters", "centimetre",
                  "centimetres", "meter", "meters", "metre", "metres", "inch", "inches", "degree", "degrees", "thou"});
}
P quantity(Grammar& g) {
    std::vector<std::string> digit = kDigit;
    digit.insert(digit.end(), kZero.begin(), kZero.end());
    const P whole = g.alt({below1000(g), g.word("zero"), g.seq({g.any(kDigit), g.repeat(g.any(digit))}),
                           g.seq({g.alt({below1000(g), g.word("a")}), g.word("thousand"),
                                  g.opt(g.seq({g.opt(g.word("and")), below1000(g)}))})});
    const P digits = g.alt({g.repeat(g.any(digit)), g.seq({g.opt(g.repeat(g.any(kZero))), twoDigits(g)})});
    const P decimal = g.seq({g.opt(g.alt({whole, g.word("nought")})), g.word("point"), digits});
    const P mixed = g.seq({below1000(g), g.word("and"), fraction(g)});
    const P number = g.seq({g.alt({whole, decimal, mixed}), g.opt(unit(g))});
    const P part = g.seq({fraction(g), g.opt(g.seq({g.opt(g.any({"of a", "of an", "a", "an"})), unit(g)}))});
    const auto andPart = [&] { return g.seq({g.word("and"), fraction(g)}); };  // "an inch and a half"
    const P feet = g.seq({g.alt({below1000(g), g.word("a")}), g.any({"foot", "feet"}),
                          g.opt(g.alt({andPart(), g.seq({below1000(g), g.opt(andPart()), g.opt(g.any({"inch", "inches"}))})}))});
    const P inches = g.seq({g.alt({below1000(g), g.word("an")}), g.any({"inch", "inches"}), g.opt(andPart())});
    return g.alt({number, part, feet, inches});
}
P variable(Grammar& g, const std::vector<std::string>& names) {
    std::vector<std::string> all;
    for (const auto& n : names) for (const auto& s : spokenForms(n)) all.push_back(s);
    return g.seq({g.opt(g.word("the")), g.any(all)});
}
P expression(Grammar& g, const std::vector<std::string>& names) {
    std::vector<P> value = {quantity(g), g.word("pi")};
    if (!names.empty()) {
        value.push_back(variable(g, names));
        value.push_back(g.seq({g.alt({g.any({"twice", "double"}), g.seq({fraction(g), g.opt(g.word("of"))})}), variable(g, names)}));
    }
    const P term = g.seq({g.opt(g.any({"minus", "negative"})), g.opt(g.any({"square root of", "the square root of"})),
                          g.alt(value), g.opt(g.word("squared"))});
    return g.chain(term, g.any({"plus", "minus", "times", "multiplied by", "divided by", "over"}));
}
// "forty five degrees", "at minus thirty degrees", "angle forty five"
P angle(Grammar& g, const std::vector<std::string>& names) {
    std::vector<std::string> digit = kDigit;
    digit.insert(digit.end(), kZero.begin(), kZero.end());
    const P degrees = g.seq({g.opt(g.any({"minus", "negative"})), g.alt({below1000(g), g.word("zero")}),
                             g.opt(g.seq({g.word("point"), g.repeat(g.any(digit))})), g.any({"degrees", "degree"})});
    return g.alt({g.seq({g.opt(g.any({"and", "at"})), degrees}),
                  g.seq({g.any({"angle", "and angle", "at angle", "angle of", "an angle of", "at an angle of"}), expression(g, names)})});
}
// One to three sizes for the shape that the user draws. wordsToSizes() in phrases.cpp reads them.
P sizeList(Grammar& g, const std::vector<std::string>& v) {
    const auto named = [&] { return g.seq({g.any(sizeNames()), expression(g, v)}); };
    const auto item = [&] { return g.alt({expression(g, v), named()}); };
    const auto more = [&] { return g.alt({g.seq({g.any({"by", "and"}), item()}), named(), angle(g, v)}); };
    const P length = g.seq({below1000(g), g.opt(g.seq({g.word("point"), g.repeat(g.any(kDigit))})), unit(g)});   // The unit divides two numbers.
    return g.alt({g.seq({item(), g.opt(more()), g.opt(more())}), g.seq({length, expression(g, v)}), angle(g, v)});
}
P answer(Grammar& g) { return g.alt({g.phrase("o k"), g.word("okay"), g.seq({g.word("cancel"), g.opt(g.noise())})}); }
P newName(Grammar& g) {
    const P w = g.any(nameWords());
    const P more = g.any(nameWords()), last = g.any(nameWords());
    std::vector<std::string> numbers = kDigit;
    numbers.push_back("ten");
    return g.seq({w, g.opt(more), g.opt(last), g.opt(g.any(numbers))});
}
}
void buildNumber(Grammar& g, const std::vector<std::string>& v) { g.finish(expression(g, v)); }
void buildValue(Grammar& g, const std::vector<std::string>& v) {
    g.finish(g.alt({expression(g, v), answer(g)}));
}
void buildPadSizes(Grammar& g, const std::vector<std::string>& v) { g.finish(g.alt({sizeList(g, v), answer(g)})); }
void buildName(Grammar& g) { g.finish(newName(g)); }
void buildCommand(Grammar& g, const std::vector<std::string>& v, const std::vector<std::pair<std::string, std::string>>& commands, Extra extra) {
    std::vector<P> all, plain, noValue, tool;
    std::vector<std::vector<P>> sized(sizeRules().size());
    for (const auto& c : commands) {
        if (c.first == "ok" || c.first == "okay") plain.push_back(g.phrase("o k"));  // The model hears two letters.
        // An action, such as "undo" or "view.lock", has no value and no verb.
        auto* list = isAction(c.second) ? &plain : takesValue(c.second) ? &tool : &noValue;
        for (size_t i = 0; i < sized.size(); ++i) {
            const auto& ids = sizeRules()[i].ids;
            if (std::find(ids.begin(), ids.end(), c.second) != ids.end()) list = &sized[i];
        }
        list->push_back(g.phrase(c.first));
    }
    // The model frequently adds a short sound after a single word: "sweep" becomes "sweeper". noise() permits this.
    if (!plain.empty()) all.push_back(g.seq({g.alt(plain), g.opt(g.noise())}));
    const auto addTools = [&](const std::vector<P>& names, const std::vector<P>& sizes, bool value = true) {
        std::vector<P> after = sizes;
        if (value) after.push_back(expression(g, v));
        after.push_back(g.noise());
        all.push_back(g.seq({g.opt(g.seq({g.any(kVerbs), g.opt(g.any({"a", "an", "the"}))})), g.alt(names), g.opt(g.word("tool")),
                             g.opt(g.alt(after))}));
    };
    if (!tool.empty()) addTools(tool, {});
    if (!noValue.empty()) addTools(noValue, {}, false);
    for (size_t i = 0; i < sized.size(); ++i) {
        if (sized[i].empty()) continue;
        std::vector<std::string> first;
        for (const auto& f : sizeRules()[i].first) first.push_back(f.word);
        const auto& second = sizeRules()[i].second;
        const auto size = [&](const std::vector<std::string>& words) { return g.seq({g.any(words), expression(g, v)}); };
        std::vector<P> sizes = {size(first)};
        if (!second.empty()) {
            const auto joint = [&] { return g.opt(g.any({"by", "and"})); };
            if (second[0] == "angle") {
                sizes.push_back(g.seq({g.opt(g.any(first)), expression(g, v), angle(g, v)}));
                addTools(sized[i], sizes);
                continue;
            }
            sizes.push_back(g.seq({expression(g, v), g.word("by"), expression(g, v)}));
            sizes.push_back(g.seq({size(first), joint(), size(second)}));
            sizes.push_back(g.seq({size(second), joint(), size(first)}));
            if (const auto& third = sizeRules()[i].third; !third.empty()) {
                sizes.push_back(g.seq({expression(g, v), g.word("by"), expression(g, v), g.word("by"), expression(g, v)}));
                sizes.push_back(g.seq({size(first), g.opt(g.seq({joint(), size(second)})), joint(), size(third)}));
                sizes.push_back(g.seq({size(third), joint(), size(first)}));
            }
        }
        addTools(sized[i], sizes);
    }
    const P target = v.empty() ? newName(g) : g.alt({variable(g, v), newName(g)});
    all.push_back(g.seq({g.opt(g.any({"set", "make", "new variable", "variable"})), target,
                         g.any({"equals", "equal to", "to", "is"}), expression(g, v)}));
    if (extra == Extra::Number) all.push_back(expression(g, v));
    if (extra == Extra::Sizes) all.push_back(sizeList(g, v));
    g.finish(g.alt(all));
}
}
