#!/bin/bash
# SPDX-License-Identifier: LGPL-2.1-or-later
# Builds the core library and puts it in app/bin.
# Usage: scripts/build_core.sh host|arm64
set -euo pipefail
T=$1; REPO=$(cd "$(dirname "$0")/.." && pwd); R=$(dirname "$REPO"); X=()
[ "$T" = arm64 ] && X=(-DCMAKE_TOOLCHAIN_FILE="$R/tools/sdk/ndk/29.0.14206865/build/cmake/android.toolchain.cmake" -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-29 -DANDROID_STL=c++_static -DVRCAD_TESTS=ON)
cmake -G Ninja -S "$REPO" -B "$R/build/core-$T" -DOCCT_DIR="$R/build/occt-$T-install" "${X[@]}"
ninja -C "$R/build/core-$T" vrcad core_tests
[ "$T" = host ] && "$R/build/core-$T/core_tests"
exit 0
