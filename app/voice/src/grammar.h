// SPDX-License-Identifier: LGPL-2.1-or-later
// Grammars that limit the speech model to phrases that the app can use.
#pragma once
#include <map>
#include <string>
#include <utility>
#include <vector>
namespace occuvoice {
// Divides words into the tokens of the speech model.
class Tokenizer {
public:
    bool load(const std::string& fileText);
    struct Piece { int from, to, id; };
    // All tokens that are in the word. It keeps the result, because a grammar uses each word many times. Use it on one thread only.
    const std::vector<Piece>& pieces(const std::string& lowerCaseWord) const;
    std::string decode(const std::vector<int>& ids) const;                // Lower-case text.
    std::vector<int> shortTokens() const;                                 // Tokens with one to three letters.
    int size() const { return int(text_.size()); }
private:
    std::vector<std::string> text_;
    std::map<std::string, int> id_;
    mutable std::map<std::string, std::vector<Piece>> pieces_;
};

// A network of words. `State` numbers are indexes into `nodes_`.
class Grammar {
public:
    struct Part { int in, out; };
    explicit Grammar(const Tokenizer& t) : tok_(t) {}
    Part word(const std::string& w);
    Part phrase(const std::string& words);
    Part any(const std::vector<std::string>& phrases);
    Part seq(std::initializer_list<Part> p);
    Part alt(const std::vector<Part>& p);
    Part opt(Part p);
    Part repeat(Part p);                 // One time or more.
    Part chain(Part item, Part joiner);  // item (joiner item)*
    Part noise();                        // One or two short tokens that are not part of the phrase.
    void finish(Part p);

    // This value in a token number shows that the token is noise. The decoder removes the token from the words.
    static constexpr int kNoise = 1 << 20;

    // The decoder uses these functions. Each state is a set of nodes, made when it is necessary.
    int start() const { return 0; }
    const std::vector<std::pair<int, int>>& next(int state);  // (token, new state)
    bool accepts(int state) const { return sets_[state].accept; }
private:
    struct Node { std::vector<int> eps; std::vector<std::pair<int, int>> arcs; };
    struct Set { std::vector<int> nodes; bool accept = false, expanded = false; std::vector<std::pair<int, int>> next; };
    int node() { nodes_.emplace_back(); return int(nodes_.size()) - 1; }
    int intern(std::vector<int> nodes);
    const Tokenizer& tok_;
    std::vector<Node> nodes_;
    std::vector<Set> sets_;
    std::vector<int> seen_;  // The last round of intern() that found this node. Thus intern() does not clear a large list.
    int round_ = 0;
    std::map<std::vector<int>, int> index_;
    int final_ = -1;
};

// The spoken words for a variable name. "wall_thickness" gives "wall thickness".
std::vector<std::string> spokenForms(const std::string& name);
// What the user can say without a tool name.
enum class Extra { None, Number, Sizes };
void buildNumber(Grammar& g, const std::vector<std::string>& variables);
void buildValue(Grammar& g, const std::vector<std::string>& variables);  // A number, "okay" or "cancel".
void buildPadSizes(Grammar& g, const std::vector<std::string>& variables);  // The same, and also one to three sizes.
void buildName(Grammar& g);
void buildCommand(Grammar& g, const std::vector<std::string>& variables,
                  const std::vector<std::pair<std::string, std::string>>& commands, Extra extra = Extra::None);
}
