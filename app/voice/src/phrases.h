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
struct Command { std::string id, name, expr, expr2, expr3; };  // id "var.set" uses name and expr.
using Commands = std::vector<std::pair<std::string, std::string>>;  // Spoken phrase and command id.
extern const std::vector<std::string> kVerbs;
// The words for the sizes of a tool: "box width forty height twenty", or "box forty by twenty". Only a solid has `third`.
struct SizeWord { const char* word; const char* change; };  // `change` is " * 2" or " / 2" if the core uses the other size.
struct SizeRule { std::vector<std::string> ids; std::vector<SizeWord> first; std::vector<std::string> second, third; };
const std::vector<SizeRule>& sizeRules();
bool wordsToCommand(const std::string& words, const std::vector<std::string>& variables, const Commands& commands, Command& c);
// The sizes of a shape that the user draws now: "ten millimeters forty five degrees", "forty by twenty", "radius ten".
// `name` is one of sizeNames(), or empty if the user did not say it. Degrees always give "angle", and `expr` is then without a unit.
struct Size { std::string name, expr; };
const std::vector<std::string>& sizeNames();
bool wordsToSizes(const std::string& words, const std::vector<std::string>& variables, std::vector<Size>& sizes);  // One to three sizes.
const std::vector<std::string>& nameWords();
}
