# OccuCAD diagnostics

This app for a Linux PC gets logs and measurements of OccuCAD from the headset. It examines them and writes a report.
The report is one zip file. Give it to a person or to an AI tool for further analysis.

The first report from a Quest 2 came on 2027-01-01 and was correct. The automatic tests use text only.

## Install

**Ubuntu, Debian, Mint:** download the `.deb` file. Then run this command in its folder:

`sudo apt install ./occucad-diagnostics_1.16.0_all.deb`

It also installs `adb`, Tk and the rules for the USB access. Start "OccuCAD diagnostics" from the list of programs.

**Other systems:** install Python 3.8 or later, Tk and `adb`. Then run `chmod +x occucad-diagnostics` and start this file with `./occucad-diagnostics`. If a part is missing, the app shows the command for it.

- Fedora: `sudo dnf install python3-tkinter android-tools`
- Arch: `sudo pacman -S tk android-tools android-udev`

To make the two files from the source, run `diagnostics/build.sh`.

## Use

1. Turn on the developer mode of the headset in the Meta Horizon phone app.
2. Connect the USB cable. Put the headset on and accept "Allow USB debugging".
3. Start the app. It shows the name of the headset when it is connected.

| Button | Function |
|---|---|
| "Get report" | Gets all data that the headset has now. Do this soon after a problem, because the Android log loses its old lines. |
| "Start recording" | Gets each message during a test. Use OccuCAD in the headset, then push "Stop recording". The app then makes a report that includes the recording. If the cable comes out, the recording continues when it is back. |
| "Open report" | Examines a report or a log file again. |
| "Show folder" | Opens the folder of the reports, `OccuCAD-reports` in your home folder. |
| "Include my saved parts" | Adds your `.vrcad` files to the report. This is off at the start. |

For more detail, turn on "Show the frame times" in the help panel of OccuCAD before the test.

The same functions in a terminal:

- `occucad-diagnostics status`
- `occucad-diagnostics report [--parts] [--out FOLDER]`
- `occucad-diagnostics record [--seconds N]`
- `occucad-diagnostics read FILE`

## Contents of a report

| File | Contents |
|---|---|
| `summary.md` | The problems, each start of the app, frame data, errors and stops. Read this first. |
| `summary.json` | The same results as data |
| `raw/app-log.txt` | The log of OccuCAD: frame rate every 30 seconds, slow solids and voice times. Also the names of the commands, errors, warnings, the state of the controllers and the time of the start. The log also has the movement of the pointer during a pull of the trigger in a sketch. It has no part names, no paths and no spoken words |
| `raw/logcat.txt`, `raw/recording.txt` | The Android log: messages and errors of the engine, the frame data of the headset each second, and stops |
| `raw/exits.txt` | The last ends of the app and their reasons, from Android |
| `raw/crashes.txt` | Call lists of stops |
| `raw/device.txt`, `raw/app-version.txt`, `raw/memory.txt`, `raw/battery.txt`, `raw/storage.txt` | Headset model, versions, memory, temperature and free space |
| `parts/` | Your saved parts, if you included them |

If the headset does not give one of these items, the report names it in "Data that is missing".

## Private data

- The app sends nothing. The report stays on your PC.
- The app removes the lines of other headset apps from the logs. It also removes the serial number, email addresses and local network addresses.
- A message can contain the name of a part. Examine a report before you put it in a public place, for example a GitHub issue.

## Effect on the headset

The app only reads data. There is one exception: it makes the Android log larger (16 MB), so that the next report has more lines. The headset goes back to the usual size when it starts again.

## Limits

- The app cannot get the automatic save of the open part, because Android protects it.
- A call list of a stop has addresses, but no names of functions in the C++ libraries, if the library does not contain them.

## For developers

`occucad_diagnostics/adb.py` sends the commands. `analyze.py` reads the text and finds the problems. `report.py` removes private data and writes the zip file. `window.py` is the window. The app uses only the standard library of Python.

`analyze.py` reads the lines that `note()` writes in `app/main.gd` and `app/voice/voice_input.gd`. If you change these texts, also change the patterns. The test `test_app_writes_what_we_read` finds a difference.
