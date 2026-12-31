// SPDX-License-Identifier: LGPL-2.1-or-later
// This shim replaces the FreeCAD console. The solver uses it only for log text.
#pragma once
#include <string>
namespace Base {
struct ConsoleShim {
    template<class... A> void log(const char*, A&&...) {}
    template<class... A> void warning(const char*, A&&...) {}
    template<class... A> void error(const char*, A&&...) {}
};
inline ConsoleShim& Console() { static ConsoleShim c; return c; }
}
