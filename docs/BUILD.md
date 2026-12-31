# Build steps

Status: the scripts are in work. This file will change.

1. Install JDK 17 or higher, CMake, Ninja, clang and Python 3.
2. Install the Android SDK packages: `platform-tools`, `build-tools;36.1.0`, `platforms;android-36`, `ndk;29.0.14206865`.
3. Get OpenCASCADE, tag `V7_9_3`, from https://github.com/Open-Cascade-SAS/OCCT.
4. Get godot-cpp, tag `10.0.1-stable`, from https://github.com/godotengine/godot-cpp.
5. Get Eigen 3.4.0 and the Boost headers.
6. Run `scripts/build_occt.sh host` for tests on a PC. Run `scripts/build_occt.sh arm64` for the headset.
