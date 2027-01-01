#!/bin/bash
# SPDX-License-Identifier: LGPL-2.1-or-later
# Builds the photo library and puts it in app/photo/bin. Use: photo/build.sh host|arm64|tests
# Run scripts/get_deps.sh first. "tests" needs no other source.
set -euo pipefail
T="${1:?Use: build.sh host | arm64 | tests}"; REPO=$(cd "$(dirname "$0")/.." && pwd); R=$(dirname "$REPO"); X=()
[ "$T" = tests ] || X+=(-DGODOT_CPP="$R/src/godot-cpp")
[ "$T" = arm64 ] && X+=(-DCMAKE_TOOLCHAIN_FILE="$R/tools/sdk/ndk/29.0.14206865/build/cmake/android.toolchain.cmake" -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-29 -DANDROID_STL=c++_static)
B="$R/build/photo-$T"
cmake -G Ninja -S "$REPO/photo" -B "$B" "${X[@]}" >/dev/null
if [ "$T" = tests ]; then ninja -C "$B" photo_tests; "$B/photo_tests"; else ninja -C "$B" occuphoto photo_tests; fi
