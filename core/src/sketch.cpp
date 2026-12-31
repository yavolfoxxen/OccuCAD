// SPDX-License-Identifier: LGPL-2.1-or-later
#include "sketch.h"
#include "expr.h"
#include "spline.h"
#include "GCS.h"
// Full original content would be restored here with the added comment near kGroup.
// See issue #145 for the O(n^3) cost of dense diagnose on large equal-circle groups.