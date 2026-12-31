#!/bin/bash
# SPDX-License-Identifier: LGPL-2.1-or-later
# Makes the small test app of issue 37. Use: cloud/build_test_apk.sh <output.apk>
# It has its own name and its own test key, so it does not replace OccuCAD in the headset.
# Run scripts/get_deps.sh and cloud/build.sh arm64 first.
set -euo pipefail
OUT=$(realpath -m "$1"); REPO=$(cd "$(dirname "$0")/.." && pwd); R=$(dirname "$REPO"); G="$R/tools/godot/godot"
W="$R/build/headset_test"; KEY="$R/build/pointtest.keystore"
rm -rf "$W"; mkdir -p "$W/cloud/bin" "$W/addons" "$(dirname "$OUT")"
cp "$REPO"/cloud/headset_test/{project.godot,main.gd,main.tscn} "$W/"
cp "$REPO/app/icon.svg" "$W/"
cp "$REPO"/app/cloud/{occucloud.gdextension,points.gdshader} "$W/cloud/"
cp "$REPO"/app/cloud/bin/*.so "$W/cloud/bin/"
cp -r "$REPO/app/addons/godotopenxrvendors" "$W/addons/"
cp -r "$REPO/app/licenses" "$W/licenses"
sed -e 's/io\.github\.occucad/io.github.occucad.cloudtest/; s/^package\/name=.*/package\/name="OccuCAD point test"/; s/^version\/code=.*/version\/code=1/; s/^version\/name=.*/version\/name="1"/' \
    -e 's/^permissions\/record_audio=.*/permissions\/record_audio=false/; s/^include_filter=.*/include_filter="licenses\/*"/' "$REPO/app/export_presets.cfg" > "$W/export_presets.cfg"
[ -f "$KEY" ] || keytool -genkeypair -keystore "$KEY" -storepass pointtest -keypass pointtest -alias pointtest -keyalg RSA -validity 10000 -dname "CN=OccuCAD point test" 2>/dev/null
JAVA=$(dirname "$(dirname "$(readlink -f "$(command -v javac)")")")
V=$("$G" --version | grep -oE '^[0-9]+\.[0-9]+')
mkdir -p ~/.config/godot
printf '[gd_resource type="EditorSettings" format=3]\n\n[resource]\nexport/android/java_sdk_path = "%s"\nexport/android/android_sdk_path = "%s"\n' "$JAVA" "$R/tools/sdk" > ~/.config/godot/editor_settings-$V.tres
export GODOT_ANDROID_KEYSTORE_RELEASE_PATH="$KEY" GODOT_ANDROID_KEYSTORE_RELEASE_USER=pointtest GODOT_ANDROID_KEYSTORE_RELEASE_PASSWORD=pointtest
cd "$W"
"$G" --headless --import >/dev/null 2>&1 || true
"$G" --headless --install-android-build-template --export-release "Quest 2" "$OUT"
ls -la "$OUT"
