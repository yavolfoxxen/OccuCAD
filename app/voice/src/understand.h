// SPDX-License-Identifier: LGPL-2.1-or-later
// Decides if the app can use the words, and changes them to the result for one mode.
#pragma once
#include "phrases.h"
#include "recognizer.h"
namespace occuvoice {
// Value: a number, "okay" or "cancel", for an open number pad. Size: all commands, and also a number alone.
enum class Mode { Number, Name, Command, Value, Size };
constexpr const char* kValueId = "value";  // The command id for a number without a tool.
struct Understood { bool ok = false; std::string words, text; Command command; };
Understood understand(Mode mode, const Heard& h, const std::vector<std::string>& variables, const Commands& commands);
bool isAction(const std::string& commandId);  // True for commands that do something immediately, such as "undo".
bool takesValue(const std::string& commandId); // True for tools that can use a spoken value, such as "extrude ten".
bool readCommands(const std::string& fileText, Commands& out);
}
