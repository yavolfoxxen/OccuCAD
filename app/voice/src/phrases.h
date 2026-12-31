// SPDX-License-Identifier: LGPL-2.1-or-later
// Changes recognized words to text for the CAD core.
#pragma once
#include <string>
#include <utility>
#include <vector>
namespace occuvoice {
// "twelve point five millimeters" gives "12.5 mm". Returns false if the words are not a correct value.
bool wordsToExpr(const std::string& words, const std::vector<std::string>& variables, std::string& expr);
// "wall thickness" gives "wall_thickness". Returns an empty text if no name is possible.
std::string wordsToName(const std::string& words);
struct Command { std::string id, name, expr; };  // id "var.set" uses name and expr.
using Commands = std::vector<std::pair<std::string, std::string>>;  // Spoken phrase and command id.
extern const std::vector<std::string> kVerbs;
bool wordsToCommand(const std::string& words, const std::vector<std::string>& variables, const Commands& commands, Command& c);
const std::vector<std::string>& nameWords();
}
