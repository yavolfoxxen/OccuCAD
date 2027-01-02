#!/usr/bin/env bash
# SPDX-License-Identifier: LGPL-2.1-or-later
# Builds the voice library. Use: build.sh host | arm64
# DEPS is a folder for downloads. ANDROID_NDK is the folder of NDK 29.0.14206865 (only for arm64).
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
target="${1:?Use: build.sh host | arm64}"
DEPS="${DEPS:-$here/../../../voice-deps}"
ORT=1.28.2
mkdir -p "$DEPS"
[ -d "$DEPS/godot-cpp" ] || git clone -q --depth 1 -b 10.0.1-stable https://github.com/godotengine/godot-cpp "$DEPS/godot-cpp"
linux="$DEPS/onnxruntime-linux-x64-$ORT"
# The headers of the Linux package are also correct for Android.
[ -d "$linux" ] || curl -fL --retry 3 "https://github.com/microsoft/onnxruntime/releases/download/v$ORT/onnxruntime-linux-x64-$ORT.tgz" | tar xz --no-same-owner -C "$DEPS"
if [ "$target" = arm64 ]; then
  # The sherpa-onnx package contains ONNX Runtime 1.28.2 for Android. We use only that file from the package.
  android="$DEPS/ort-android"
  if [ ! -f "$android/libonnxruntime.so" ]; then
    mkdir -p "$android"
    curl -fL --retry 3 -o "$android/a.tar.bz2" https://github.com/k2-fsa/sherpa-onnx/releases/download/v2.0.4/sherpa-onnx-v2.0.4-android.tar.bz2
    echo "f173fd0253aba5a2258816a72dc2789e34f9a7ac27d29994e347adb9bdfe7305  $android/a.tar.bz2" | sha256sum --check --quiet
    tar xjf "$android/a.tar.bz2" -C "$android" --no-same-owner --strip-components=3 --wildcards '*/arm64-v8a/libonnxruntime.so'
  fi
  cmake -S "$here" -B "$DEPS/build-arm64" -G Ninja -DGODOT_CPP="$DEPS/godot-cpp" -DORT_INCLUDE="$linux/include" \
    -DORT_LIBRARY="$android/libonnxruntime.so" -DCMAKE_TOOLCHAIN_FILE="${ANDROID_NDK:?}/build/cmake/android.toolchain.cmake" \
    -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-29 -DANDROID_STL=c++_static
  cmake --build "$DEPS/build-arm64" --target occuvoice
  mkdir -p "$here/bin/android" && cp "$android/libonnxruntime.so" "$here/bin/android/"
else
  cmake -S "$here" -B "$DEPS/build-host" -G Ninja -DGODOT_CPP="$DEPS/godot-cpp" -DORT_INCLUDE="$linux/include" -DORT_LIBRARY="$linux/lib/libonnxruntime.so"
  cmake --build "$DEPS/build-host" --target occuvoice test_phrases test_meaning test_audio
  mkdir -p "$here/bin/linux" && cp -L "$linux/lib/libonnxruntime.so.1" "$here/bin/linux/"
fi
