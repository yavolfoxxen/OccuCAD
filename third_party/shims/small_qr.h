// SPDX-License-Identifier: LGPL-2.1-or-later
// CMake includes this file before planegcs/GCS.cpp. Thus the FreeCAD file does not change.
// planegcs starts a thread for each sketch that it examines. For a small sketch, the start of a thread takes more time than the work.
#pragma once
#include <future>
#define async(function, system, matrix, ...) \
    async((matrix).size() > 20000 ? std::launch::async : std::launch::deferred, function, system, matrix, __VA_ARGS__)
