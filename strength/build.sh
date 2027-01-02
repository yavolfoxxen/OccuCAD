#!/bin/bash
# SPDX-License-Identifier: LGPL-2.1-or-later
# Builds the library for the strength calculation and puts it in app/strength/bin. Use: strength/build.sh host|arm64|tests
# "tests" needs no other source. Run scripts/get_deps.sh first for the others.
set -euo pipefail
T="${1:?Use: build.sh host | arm64 | tests}"; REPO=$(cd "$(dirname "$0")/.." && pwd); R=$(dirname "$REPO"); X=()
[ "$T" = tests ] || X+=(-DGODOT_CPP="$R/src/godot-cpp")
[ "$T" = arm64 ] && X+=(-DCMAKE_TOOLCHAIN_FILE="$R/tools/sdk/ndk/29.0.14206865/build/cmake/android.toolchain.cmake" -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-29 -DANDROID_STL=c++_static)
B="$R/build/strength-$T"
cmake -G Ninja -S "$REPO/strength" -B "$B" "${X[@]}" >/dev/null
if [ "$T" = tests ]; then ninja -C "$B" strength_tests; "$B/strength_tests"; else ninja -C "$B" occustrength strength_tests; fi
