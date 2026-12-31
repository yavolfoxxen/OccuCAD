#!/bin/bash
# usage: build_occt.sh host|arm64
set -e
T=$1; R=/home/user
X=()
[ $T = arm64 ] && X=(-DCMAKE_TOOLCHAIN_FILE=$R/tools/sdk/ndk/29.0.14206865/build/cmake/android.toolchain.cmake -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-29 -DANDROID_STL=c++_static)
OFF=(); for m in FoundationClasses ModelingData ModelingAlgorithms Visualization ApplicationFramework DataExchange Draw DETools; do OFF+=(-DBUILD_MODULE_$m=OFF); done
cmake -G Ninja -S $R/src/occt -B $R/build/occt-$T "${X[@]}" "${OFF[@]}" -DCMAKE_BUILD_TYPE=Release -DBUILD_LIBRARY_TYPE=Static -DCMAKE_POSITION_INDEPENDENT_CODE=ON \
 -DBUILD_ADDITIONAL_TOOLKITS="TKFillet;TKOffset;TKBool;TKFeat;TKMesh;TKPrim${EXTRA_TK}" -DUSE_FREETYPE=OFF -DUSE_TK=OFF -DUSE_OPENGL=OFF -DUSE_GLES2=OFF -DUSE_XLIB=OFF \
 -DBUILD_DOC_Overview=OFF -DINSTALL_DIR=$R/build/occt-$T-install -DCMAKE_INSTALL_PREFIX=$R/build/occt-$T-install
[ -n "$CFG" ] || ninja -C $R/build/occt-$T install
