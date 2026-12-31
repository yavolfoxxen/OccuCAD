#!/bin/bash
# SPDX-License-Identifier: LGPL-2.1-or-later
# Builds the point cloud library and puts it in app/cloud/bin. Use: cloud/build.sh host|arm64|tests
# Run scripts/get_deps.sh first.
set -euo pipefail
T="${1:?Use: build.sh host | arm64 | tests}"; REPO=$(cd "$(dirname "$0")/.." && pwd); R=$(dirname "$REPO"); D="$R/src/cloud"; X=()
mkdir -p "$D"
clone() { [ -d "$D/$3" ] || git clone -q --depth 1 -b "$2" "https://github.com/$1" "$D/$3"; }
clone hobuinc/laz-perf 3.4.0 laz-perf
clone alembic/alembic 1.8.13 alembic
clone AcademySoftwareFoundation/Imath v3.2.2 imath
for L in laz-perf alembic; do   # Corrections, so that a damaged file does not stop the app
  P="$REPO/scripts/patches/$L-damaged-file.patch"
  git -C "$D/$L" apply --reverse --check "$P" 2>/dev/null || { git -C "$D/$L" checkout -q -- . && git -C "$D/$L" apply "$P"; }
done
[ "$T" = tests ] || X+=(-DGODOT_CPP="$R/src/godot-cpp")
[ "$T" = arm64 ] && X+=(-DCMAKE_TOOLCHAIN_FILE="$R/tools/sdk/ndk/29.0.14206865/build/cmake/android.toolchain.cmake" -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-29 -DANDROID_STL=c++_static)
B="$R/build/cloud-$T"
cmake -G Ninja -S "$REPO/cloud" -B "$B" -DDEPS="$D" "${X[@]}" >/dev/null
if [ "$T" = tests ]; then ninja -C "$B" cloud_tests; "$B/cloud_tests"; else ninja -C "$B" occucloud cloud_tests; fi
