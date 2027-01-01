# SPDX-License-Identifier: LGPL-2.1-or-later
"""Starts the window, or does one command in a terminal."""
import argparse
import pathlib
import sys
import tempfile
import time

from . import VERSION, adb, report


def command_record(a):
    d, why = adb.choose(adb.devices(), a.serial)
    if d is None:
        raise adb.Error(why)
    path = pathlib.Path(tempfile.mkstemp(prefix="occucad-recording-", suffix=".txt")[1])
    state = lambda text: print(text, file=sys.stderr)
    recorder = adb.Recorder(d["serial"], path, print, state)
    print("Use OccuCAD in the headset. Push Ctrl+C here to stop.", file=sys.stderr)
    recorder.start()
    end = time.monotonic() + a.seconds if a.seconds else float("inf")
    try:
        while time.monotonic() < end:
            time.sleep(0.2)
    except KeyboardInterrupt:
        pass
    recorder.stop()
    try:
        out, text = report.make(d["serial"], a.out, a.parts, path, state)
    except (adb.Error, OSError):
        print(f"The recording is in {path}", file=sys.stderr)
        raise
    path.unlink(missing_ok=True)
    print(f"\n{text}\nReport: {out}")


def main():
    p = argparse.ArgumentParser(prog="occucad-diagnostics", description="Gets logs and diagnostic data of OccuCAD from the headset. Without a command, it opens a window.")
    p.add_argument("--version", action="version", version=VERSION)
    sub = p.add_subparsers(dest="command")
    sub.add_parser("status", help="tell if the headset is connected")
    for name, text in (("report", "get all data and write a report"), ("record", "record the messages during a test, then write a report")):
        s = sub.add_parser(name, help=text)
        s.add_argument("--out", type=pathlib.Path, default=report.FOLDER, help=f"folder for the report (usually {report.FOLDER})")
        s.add_argument("--parts", action="store_true", help="include the saved parts")
        s.add_argument("--serial", help="use this device, if more than one is connected")
        if name == "record":
            s.add_argument("--seconds", type=float, help="stop after this time")
    s = sub.add_parser("read", help="examine a report or a log file again")
    s.add_argument("file", type=pathlib.Path)
    a = p.parse_args()
    try:
        if a.command == "status":
            d, why = adb.choose(adb.devices())
            print(f"Connected: {d['model'] or d['serial']}" if d else why)
            return 0 if d else 1
        if a.command == "report":
            path, text = report.make(a.serial, a.out, a.parts, step=lambda s: print(s, file=sys.stderr))
            print(f"{text}\nReport: {path}")
        elif a.command == "record":
            command_record(a)
        elif a.command == "read":
            print(report.read(a.file))
        else:
            try:
                from . import window
            except ImportError:
                print("The window needs Tk. Install it:\n  Ubuntu, Debian, Mint:  sudo apt install python3-tk\n  Fedora:  sudo dnf install python3-tkinter\n"
                      "  Arch:  sudo pacman -S tk\nThe commands operate without it. See: occucad-diagnostics --help", file=sys.stderr)
                return 1
            window.run()
    except (adb.Error, OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
