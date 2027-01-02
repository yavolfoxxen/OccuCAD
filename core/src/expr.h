// SPDX-License-Identifier: LGPL-2.1-or-later
// Expressions with named variables. Lengths are in millimetres. Angles are in degrees.
#pragma once
#include <functional>
#include <map>
#include <string>
#include <vector>
namespace vrcad {
struct Variable { std::string name, expr; };
// Returns false and sets err if the text is not correct.
bool evalExpr(const std::string& text, const std::map<std::string, double>& vars, double& out, std::string& err);
// Calculates all variables in dependency order. Finds loops.
bool evalVariables(const std::vector<Variable>& v, std::map<std::string, double>& out, std::string& err);
bool newFunction(const std::string& text);   // The text uses a function that an app before file version 14 does not know.
bool validName(const std::string& n);
}
