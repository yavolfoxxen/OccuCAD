#!/bin/bash
# SPDX-License-Identifier: LGPL-2.1-or-later
# Makes the APK. Usage: scripts/build_apk.sh <keystore> <password> <output.apk>
# The alias of the key is "occucad". All versions must use the same key, or the headset refuses the update.
set -euo pipefail
KEY=$(realpath "$1"); PASS=$2; OUT=$(realpath -m "$3")
REPO=$(cd "$(dirname "$0")/.." && pwd); R=$(dirname "$REPO"); G="$R/tools/godot/godot"; V=$("$G" --version | grep -oE '^[0-9]+\.[0-9]+(\.[0-9]+)?')
JAVA=$(dirname "$(dirname "$(readlink -f "$(command -v javac)")")")
mkdir -p ~/.config/godot
cat > ~/.config/godot/editor_settings-${V%.*}.${V##*.}.tres <<S
[gd_resource type="EditorSettings" format=3]

[resource]
export/android/java_sdk_path = "$JAVA"
export/android/android_sdk_path = "$R/tools/sdk"
S
export GODOT_ANDROID_KEYSTORE_RELEASE_PATH="$KEY" GODOT_ANDROID_KEYSTORE_RELEASE_USER=occucad GODOT_ANDROID_KEYSTORE_RELEASE_PASSWORD="$PASS"
[ -x "$REPO/app/voice/get_model.sh" ] || [ -f "$REPO/app/voice/get_model.sh" ] && bash "$REPO/app/voice/get_model.sh"
"$REPO/cloud/build.sh" arm64
"$REPO/sculpt/build.sh" arm64
"$REPO/photo/build.sh" arm64
"$REPO/net/build.sh" arm64
"$REPO/strength/build.sh" arm64
NEW=$(find "$REPO/app/voice/src" "$REPO/app/voice/CMakeLists.txt" -newer "$REPO/app/voice/bin/liboccuvoice.android.arm64.so" | head -1)
[ -z "$NEW" ] || { echo "The voice library is older than $NEW. Run app/voice/build.sh arm64 first."; exit 1; }
cd "$REPO/app"
"$G" --headless --import >/dev/null 2>&1 || true
mkdir -p "$(dirname "$OUT")"
"$G" --headless --install-android-build-template --export-release "Quest 2" "$OUT"
ls -la "$OUT"
