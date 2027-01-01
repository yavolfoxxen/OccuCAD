#!/bin/bash
# SPDX-License-Identifier: LGPL-2.1-or-later
# Builds the static OpenCASCADE libraries.
# Usage: scripts/build_occt.sh host|arm64
# With EXTRA_TK=";TKDESTEP;TKDEIGES" the build includes STEP and IGES files. This adds about 3000 files.
set -eo pipefail
T=$1; R=$(cd "$(dirname "$0")/../.." && pwd)
# Our corrections of OpenCASCADE. Two patches can change the same file, so if one is not in the source, apply all of them again to the initial files.
P=("$(cd "$(dirname "$0")" && pwd)"/patches/occt-*.patch)
for p in "${P[@]}"; do
  git -C "$R/src/occt" apply --reverse --check "$p" 2>/dev/null && continue
  sed -n 's#^+++ b/##p' "${P[@]}" | sort -u | xargs git -C "$R/src/occt" checkout --
  git -C "$R/src/occt" apply "${P[@]}"
  break
done
X=()
[ $T = arm64 ] && X=(-DCMAKE_TOOLCHAIN_FILE=$R/tools/sdk/ndk/29.0.14206865/build/cmake/android.toolchain.cmake -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-29 -DANDROID_STL=c++_static)
OFF=(); for m in FoundationClasses ModelingData ModelingAlgorithms Visualization ApplicationFramework DataExchange Draw DETools; do OFF+=(-DBUILD_MODULE_$m=OFF); done
cmake -G Ninja -S $R/src/occt -B $R/build/occt-$T "${X[@]}" "${OFF[@]}" -DCMAKE_BUILD_TYPE=Release -DBUILD_LIBRARY_TYPE=Static -DCMAKE_POSITION_INDEPENDENT_CODE=ON \
 -DBUILD_ADDITIONAL_TOOLKITS="TKFillet;TKOffset;TKBool;TKFeat;TKMesh;TKPrim${EXTRA_TK}" -DUSE_FREETYPE=OFF -DUSE_TK=OFF -DUSE_OPENGL=OFF -DUSE_GLES2=OFF -DUSE_XLIB=OFF \
 -DBUILD_DOC_Overview=OFF -DINSTALL_DIR=$R/build/occt-$T-install -DCMAKE_INSTALL_PREFIX=$R/build/occt-$T-install
[ -n "$CFG" ] || ninja -C $R/build/occt-$T install
