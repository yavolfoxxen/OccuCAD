#!/bin/bash
# SPDX-License-Identifier: LGPL-2.1-or-later
# Gets all tools and libraries into the folder next to the repository.
# Usage: scripts/get_deps.sh [host]    (Linux x86_64, about 8 GB)
# With "host", it gets only the parts for the build and the tests on a PC (about 1 GB). The automatic tests on GitHub use this.
set -euo pipefail
R=$(cd "$(dirname "$0")/../.." && pwd)
mkdir -p "$R"/{dl,src,tools/godot,tools/sdk/cmdline-tools,build}
GODOT=4.8-stable; VENDORS=5.2.1-stable
get() { [ -s "$R/dl/$2" ] || curl -fL --retry 3 -o "$R/dl/$2" "$1"; }
get https://github.com/godotengine/godot/releases/download/$GODOT/Godot_v${GODOT}_linux.x86_64.zip godot.zip
unzip -qo "$R/dl/godot.zip" -d "$R/tools/godot"
mv -f "$R/tools/godot/Godot_v${GODOT}_linux.x86_64" "$R/tools/godot/godot"
if [ "${1:-}" != host ]; then
  get https://github.com/godotengine/godot/releases/download/$GODOT/Godot_v${GODOT}_export_templates.tpz templates.tpz
  get https://github.com/GodotVR/godot_openxr_vendors/releases/download/$VENDORS/godotopenxrvendorsaddon.zip vendors.zip
  get https://dl.google.com/android/repository/commandlinetools-linux-11076708_latest.zip cmdline.zip
  T=~/.local/share/godot/export_templates/${GODOT/-/.}; mkdir -p "$T"
  unzip -qoj "$R/dl/templates.tpz" 'templates/android*' templates/version.txt -d "$T"
  rm -rf "$R/addon"; unzip -qo "$R/dl/vendors.zip" -d "$R/addon"
  mkdir -p "$R/occucad/app/addons"; cp -r "$R/addon/asset/addons/godotopenxrvendors" "$R/occucad/app/addons/"
  if [ ! -d "$R/tools/sdk/cmdline-tools/latest" ]; then
    unzip -qo "$R/dl/cmdline.zip" -d "$R/tools/sdk/cmdline-tools"
    mv "$R/tools/sdk/cmdline-tools/cmdline-tools" "$R/tools/sdk/cmdline-tools/latest"
  fi
  S="$R/tools/sdk/cmdline-tools/latest/bin/sdkmanager"
  (yes || true) 2>/dev/null | "$S" --licenses >/dev/null || true
  "$S" "platform-tools" "build-tools;36.1.0" "platforms;android-36" "ndk;29.0.14206865" >/dev/null
fi
clone() { [ -d "$R/src/$3" ] || git clone -q --depth 1 -b "$2" "$1" "$R/src/$3"; }
clone https://github.com/Open-Cascade-SAS/OCCT V7_9_3 occt
clone https://github.com/godotengine/godot-cpp 10.0.1-stable godot-cpp
clone https://github.com/elalish/manifold v3.5.5 manifold
clone https://gitlab.com/libeigen/eigen 3.4.0 eigen
clone https://github.com/curl/curl curl-8_24_0 curl
clone https://github.com/sahlberg/libsmb2 libsmb2-7.0.0 libsmb2
[ -d "$R/src/mbedtls" ] || git clone -q --depth 1 --recurse-submodules --shallow-submodules -b v3.6.8 https://github.com/Mbed-TLS/mbedtls "$R/src/mbedtls"
# The last release of libssh2 (1.11.1) has known security faults, for example CVE-2026-55200. This commit corrects them.
if [ ! -d "$R/src/libssh2" ]; then
  git init -q "$R/src/libssh2"; git -C "$R/src/libssh2" fetch -q --depth 1 https://github.com/libssh2/libssh2 6924c5e835407d860b5b5c10f234703ea16cd9b4; git -C "$R/src/libssh2" checkout -q FETCH_HEAD
fi
# The Boost headers come from the system (Ubuntu 24.04: libboost-dev, Boost 1.83).
mkdir -p "$R/src/boost_inc"; ln -sfn /usr/include/boost "$R/src/boost_inc/boost"
[ -f /usr/include/boost/version.hpp ] || echo "Install the Boost headers: apt-get install libboost-dev"
