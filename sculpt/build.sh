#!/bin/bash
# SPDX-License-Identifier: LGPL-2.1-or-later
# Builds the sculpt library and puts it in app/sculpt/bin. Use: sculpt/build.sh host|arm64|tests
# Run scripts/get_deps.sh first. "tests" needs only Manifold.
set -euo pipefail
T="${1:?Use: build.sh host | arm64 | tests}"; REPO=$(cd "$(dirname "$0")/.." && pwd); R=$(dirname "$REPO"); X=(-DMANIFOLD="$(dirname "$REPO")/src/manifold")
[ "$T" = tests ] || X+=(-DGODOT_CPP="$R/src/godot-cpp")
[ "$T" = arm64 ] && X+=(-DCMAKE_TOOLCHAIN_FILE="$R/tools/sdk/ndk/29.0.14206865/build/cmake/android.toolchain.cmake" -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-29 -DANDROID_STL=c++_static)
B="$R/build/clay-$T"
cmake -G Ninja -S "$REPO/sculpt" -B "$B" "${X[@]}" >/dev/null
if [ "$T" = tests ]; then ninja -C "$B" clay_tests; "$B/clay_tests"; else ninja -C "$B" occuclay clay_tests; fi
