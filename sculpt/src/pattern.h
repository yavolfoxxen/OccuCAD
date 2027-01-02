// SPDX-License-Identifier: LGPL-2.1-or-later
#pragma once
#include "clay.h"
namespace occuclay {
// The height of a pattern at a position, from 0 to 1. The size of its parts is approximately 1.
float patternAt(Pattern kind, V3 p);
}
