# Build steps

These steps are for Linux x86_64 (Ubuntu 24.04). The full build uses about 15 GB.

## Preparation

1. Install the system packages:
   `apt-get install build-essential clang cmake ninja-build python3 openjdk-21-jdk libboost-dev unzip curl git`
2. Make an empty work folder. Clone the repository into the subfolder `occucad`.
3. Run `occucad/scripts/get_deps.sh`. It gets all tools and libraries.

| Part | Version |
|---|---|
| Godot | 4.8 stable |
| Godot OpenXR Vendors | 5.2.1 |
| godot-cpp | 10.0.1 |
| OpenCASCADE | 7.9.3 |
| planegcs | From FreeCAD 26.3. It is in `third_party/`. |
| Eigen | 3.4.0 |
| Boost (headers) | 1.83 |
| Android NDK | 29.0.14206865 |

## Build and test on a PC

1. Run `EXTRA_TK=";TKDESTEP" scripts/build_occt.sh host`. This step takes 15 to 30 minutes with 4 processors.
2. Run `scripts/build_core.sh host`. It also runs the core tests.
3. Run `godot --headless --path app -s tests/cad_node_test.gd`.
4. For a random test, build the target `core_fuzz` and run `core_fuzz 1 50`. Set `TRACE=1` to see each command.

## Build for the headset

1. Run `EXTRA_TK=";TKDESTEP" scripts/build_occt.sh arm64`.
2. Run `scripts/build_core.sh arm64`.
3. Optional: run the ARM tests on a PC with `qemu-aarch64-static ../build/core-arm64/core_tests`.
4. Set `ANDROID_NDK`. Then run `app/voice/build.sh arm64` for the voice library.
5. Run `scripts/build_apk.sh <keystore> <password> <output.apk>`.

The APK script also downloads the speech model. Before each release, change the version in `app/project.godot` and in `app/export_presets.cfg` (`version/code` and `version/name`).

All versions must have the same key. The project owner keeps the key. It is not in this repository.

If Maven Central refuses the downloads (error 429), copy `scripts/gradle/mirror.gradle` to `~/.gradle/init.d/`. It uses the copy of Maven Central that Google supplies.

## Install on the Quest 2

1. Turn on the developer mode in the Meta Horizon phone app.
2. Connect the headset to a PC with a USB cable. Accept the message in the headset.
3. Run `adb install -r OccuCAD.apk`. You can also use SideQuest.
4. Open the app library in the headset. Select "Unknown sources", then OccuCAD.

To get the messages of the app, run `adb logcat -s godot`.
