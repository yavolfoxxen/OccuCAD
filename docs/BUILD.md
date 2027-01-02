# Build steps

These steps are for Linux x86_64 (Ubuntu 24.04). The full build uses about 15 GB.

## Preparation

1. Install the system packages:
   `apt-get install build-essential clang cmake ninja-build python3 openjdk-21-jdk libboost-dev unzip curl git`
2. Make an empty work folder. Clone the repository into the subfolder `occucad`.
3. Run `occucad/scripts/get_deps.sh`. It gets all tools and libraries. If you do not build for the headset, run `occucad/scripts/get_deps.sh host`. This skips the Android parts.

| Part | Version |
|---|---|
| Godot | 4.8 stable |
| Godot OpenXR Vendors | 5.2.1 |
| godot-cpp | 10.0.1 |
| OpenCASCADE | 7.9.3. `scripts/build_occt.sh` also adds the corrections in `scripts/patches/`. After a change there, run it again. Usually, it then builds only some files. |
| planegcs | From FreeCAD 26.3. It is in `third_party/`. `GCS.cpp` and `GCS.h` have small changes, see [DESIGN.md](DESIGN.md). |
| Eigen | 3.4.0 |
| Boost (headers) | 1.83 |
| Android NDK | 29.0.14206865 |
| laz-perf, Alembic, Imath | 3.4.0, 1.8.13, 3.2.2. `cloud/build.sh` gets them and adds the corrections in `scripts/patches/`. |
| nanoflann | 1.10.0. It is in `cloud/third_party/`. |
| Manifold | 3.5.5. Only `sculpt/` uses it. |

## Build and test on a PC

**Do not use emulation.** The project owner decided this on 2027-01-01. Do not run `scripts/test_arm.sh`, and do not run the tests that simulate the hands, the controllers or the voice. These are the tests in `app/vr/test/`, `app/voice/test/`, `app/mesh/test/` and `app/sculpt/test/`, and `scan_editor_test.gd`, `random_hand_test.gd` and `number_pad_test.gd`. Their files and commands stay here for reference. `scripts/test_all.sh` and the GitHub tests run only the direct tests.

1. Run `EXTRA_TK=";TKDESTEP;TKDEIGES" scripts/build_occt.sh host`. This step takes 15 to 30 minutes with 4 processors.
2. Run `scripts/build_core.sh host`. It also runs the core tests with `scripts/test_core.sh`, some groups at the same time. The tests are in `core/tests/*_tests.cpp`, one file for each subject. To run one group, use `../build/core-host/core_tests "name"`. `--list` shows the names. To add a test, write a function in the file of its subject. Then add one line to the list at the end of that file.
3. Run `godot --headless --path app --import` one time after you get the source. Without this step, Godot does not find the core library, and the tests do not work. Godot 4.8 can stop with "Segmentation fault" at the end of the first import. This is an error in Godot. Run the command again.
4. `scripts/direct_tests.txt` has the list of the direct tests of the app, one on each line. Add each new test there. Run `godot --headless --path app -s tests/cad_node_test.gd`. Then run `tests/part_test.gd` in the same way. It makes complete parts and compares their volumes with calculated values. `tests/sketch_tools_test.gd` calls the functions of the sketch tools directly, `tests/pipe_tool_test.gd` those of the pipe tool, `tests/gap_tool_test.gd` those of "Subtract" with a gap and of "Bolt and nut", `tests/fill_tool_test.gd` those of "Fill with pattern", `tests/microphone_test.gd` those that open and close the microphone, `tests/voice_fields_test.gd` those that find the number for a spoken number, `tests/voice_training_test.gd` those of the voice training, `tests/plate_test.gd` those of the print plate, `tests/part_tools_test.gd` those of all tools for solids (if you change a tool, run it with `-- --write` and examine the changes in `part_tools.json`), and `tests/joint_test.gd` those of the joints. `tests/part_shell.gd` is the small interface that the pipe test and the pattern test use.
   For a test with random hand movements, run `godot --headless --path app -s res://tests/random_hand_test.gd -- 1`. The number selects the movements. Examine the output for `SCRIPT ERROR`.
   `tests/number_pad_test.gd` changes each size with the number pad. Cancel must bring back the same part, and OK must make one undo step.
5. For a random test, build the target `core_fuzz` and run `core_fuzz 1 50`. Set `TRACE=1` to see each command. Set `STOP=1` to measure how long Undo waits for a slow command. Set `DEEP=1` to examine each solid, and to compare it after a load and after undo and redo. It also writes each solid to each file format and reads it again. This is slower.
   `core_parts 1 10` makes useful parts from random features. It compares each volume with a formula that does not use OpenCASCADE, and examines that each mesh is closed. Between the features it changes variables, uses undo, stops calculations, and saves, opens and exports the part. After a fault, the part is in `/tmp/part_fault<seed>.vrcad`. Set `TRACE=1` to see the commands and the times.
   `core_mix 1 50` puts wrapped shapes, patterns, hinges, grid boxes, holes, lids, screw posts, drafts and booleans on the same solids. Seeds from 100000 also use balls, rings, gears, bolts, turned solids and line patterns. Seeds from 200000 also use lofts, sweeps, pipes, springs, ribs and patterns along a path or at points. It examines each solid after each feature, after undo and redo, and after it opens the part again. Set `TRACE=1` to see the commands. Set `USED=1` to count the results. After a fault, the part is in `/tmp/mix_fault<seed>.vrcad`.
   `core_change 1 20` makes random usual parts. It changes early sizes, and it hides or adds early features. It also adds a circle to an early sketch, and moves a feature to the end. It compares each result with the same part that is made directly. It also opens the saved part and compares it. Set `TRACE=1` to see the commands, `GEARS=1` for gears, `ROUND=1` for turned parts, `BRACKET=1` for brackets, and `SHAPES=1` for lofts, sweeps and other shapes.
   `sketch_fuzz 1 100` draws random sketches and calculates each constraint again after each command. It also compares the sketch after undo, redo and load. Set `TRACE=1` to see the commands, and `ERRORS=1` to count the results of each command.
   To find memory faults and code that is different on ARM, build `core_tests`, `core_fuzz`, `mesh_tests`, `clay_tests` or `cloud_tests` in a separate folder with these flags: `-funsigned-char -mfma -ffp-contract=fast -fsanitize=address,undefined,float-cast-overflow -fno-sanitize=vptr -g1`. Set `ASAN_OPTIONS=detect_leaks=0`. This is a direct test on the PC, not an emulation. It does not show all differences of ARM. Ignore the alignment messages from `NCollection_TListNode` of OpenCASCADE.
6. To measure the speed, build the target `core_bench` and run `core_bench`. For the interface, run `godot --headless --path app -s res://vr/test/run_bench.gd`. To see the number of draw calls also, use `xvfb-run` and no `--headless`. Compare the times before and after a change on the same PC.
7. For the voice library, run `app/voice/build.sh host`. `app/voice/README.md` has the tests.
8. For the point cloud library, run `cloud/build.sh tests` and `cloud/build.sh host`. Then run `godot --headless --path app -s res://cloud/test/cloud_node_test.gd` and `res://cloud/test/scan_editor_test.gd`. To examine one file, run `../build/cloud-tests/cloud_tests <file>`.
9. For the sculpt library, run `sculpt/build.sh tests` and `sculpt/build.sh host`. Then run `godot --headless --path app -s res://sculpt/test/sculpt_editor_test.gd`. To measure the speed, run `../build/clay-tests/clay_tests bench`.
10. For the photo library, run `photo/build.sh tests` and `photo/build.sh host`. Then run `godot --headless --path app -s res://photo/test/photo_tools_test.gd`. `../build/photo-tests/photo_tests sweep 0 50` tries 50 random rulers, and `read <file.ppm>` shows what the library finds in a picture.
11. For the network library, run `net/build.sh tests` and `net/build.sh host`. Then run `net/tests/share.sh ../build/net-host/net_tests`. It uses the SFTP server of the app with the programs of OpenSSH. Then run `sudo net/tests/servers.sh ../build/net-host/net_tests`. It starts OpenSSH, vsftpd and Samba on this PC for a short time. To test the tables also, add `godot --headless --path app -s res://tests/servers_test.gd` at the end of this command.
12. The mesh library is a part of the core library. To test it alone, build the target `mesh_tests` and run `mesh_tests 500 1`: 500 random tests from number 1. For the headset tools, run `godot --headless --path app -s res://mesh/test/mesh_editor_test.gd`. With `-- --random 7`, the number selects the random steps.
13. For the strength library, run `strength/build.sh tests` and `strength/build.sh host`. Then run `godot --headless --path app -s res://tests/strength_test.gd`. To measure the speed, run `../build/strength-tests/strength_tests bench 2`. The number is the number of threads.
14. To run all tests of steps 2 to 5 at the same time, run `scripts/test_all.sh`.
15. Run `python3 scripts/check_docs.py`. It finds documents that do not agree with the code. It needs no build.

## Diagnostics app for a Linux PC

1. Run `diagnostics/build.sh`. It needs Python 3 and `dpkg-deb`. It makes one program file and one `.deb` package in `../build/diagnostics/`.
2. Run `python3 diagnostics/test_diagnostics.py`. These tests read text only. They use no headset and do not simulate one.

## Automatic tests on GitHub

GitHub does these tests for each pull request and for each push to `main`. The file is `.github/workflows/test.yml`.

1. It runs `scripts/check_docs.py` and the tests of the diagnostics app.
2. It builds OpenCASCADE, the core and all other libraries for a PC. It keeps the OpenCASCADE build. Thus only the first run, or a run after a change of `scripts/build_occt.sh` or of a file in `scripts/patches/`, is slow.
3. It runs the core tests, 20 random tests, the text tests of the voice library, and all Godot tests. It also runs the tests of the scan, sculpt, photo, mesh, network and strength libraries.

It does not build the APK, and it cannot do a test in the headset.

`tests/part_test.gd` has a list of bugs with an open issue (`KNOWN`). These bugs do not stop the test. When you correct one of them, remove its number from the list. The test then prevents the same bug in the future.

## Build for the headset

1. Run `EXTRA_TK=";TKDESTEP;TKDEIGES" scripts/build_occt.sh arm64`.
2. Run `scripts/build_core.sh arm64`.
3. Do not run `scripts/test_arm.sh`, because it uses an emulator.
4. Set `ANDROID_NDK`. Then run `app/voice/build.sh arm64` for the voice library.
5. Run `cloud/build.sh arm64` for the point cloud library, `sculpt/build.sh arm64` for the sculpt library, `photo/build.sh arm64` for the photo library, `net/build.sh arm64` for the network library, and `strength/build.sh arm64` for the strength library.
6. Run `scripts/build_apk.sh <keystore> <password> <output.apk>`.

To make the separate app that measures the display of points, run `cloud/build_test_apk.sh <output.apk>`. It makes its own key.

The APK script also downloads the speech model. Before each release, change the version in `app/project.godot` and in `app/export_presets.cfg` (`version/code` and `version/name`). Also change it in `README.md`, `CHANGELOG.md` and `docs/USER_GUIDE.md`. The script `scripts/check_docs.py` examines this.

All versions must have the same key. The project owner keeps the key. It is not in this repository.

If Maven Central refuses the downloads (error 429), copy `scripts/gradle/mirror.gradle` to `~/.gradle/init.d/`. It uses the copy of Maven Central that Google supplies.

## Install on the Quest 2

1. Turn on the developer mode in the Meta Horizon phone app.
2. Connect the headset to a PC with a USB cable. Accept the message in the headset.
3. Run `adb install -r OccuCAD.apk`. You can also use SideQuest.
4. Open the app library in the headset. Select "Unknown sources", then OccuCAD.

To get the messages of the app, the frame rate and the reason of a stop, use the [diagnostics app](../diagnostics/README.md). To see only the messages, run `adb logcat -s godot`.

To get the parts from the headset, run `adb pull /sdcard/Android/data/io.github.occucad/files/parts`. Do this before you remove the app, because the headset then also removes the parts.
