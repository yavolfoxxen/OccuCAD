# SPDX-License-Identifier: LGPL-2.1-or-later
"""Makes, writes and reads a report. A report is one zip file on the PC. This program never sends it."""
import datetime
import json
import pathlib
import re
import shutil
import tempfile
import zipfile

from . import PACKAGE, VERSION, adb, analyze

FOLDER = pathlib.Path.home() / "OccuCAD-reports"
FILTERS = {"logcat.txt": analyze.only_our_app, "recording.txt": analyze.only_our_app, "crashes.txt": analyze.only_our_crashes}
MAX_FILE = 200_000_000     # A file in a zip that is larger is not a report.


def redact(text, serial=""):
    """Removes data that identifies the headset or a person."""
    if serial:
        text = text.replace(serial, "[serial number]")
    text = re.sub(r"[\w.+-]+@[\w-]+(?:\.[\w-]+)*\.[A-Za-z]{2,}", "[email]", text)
    text = re.sub(r"\b[0-9A-Fa-f]{2}(?::[0-9A-Fa-f]{2}){5}\b", "[address]", text)
    return re.sub(r"(?<![\d.])(?:(?:10|127)\.\d{1,3}|169\.254|172\.(?:1[6-9]|2\d|3[01])|192\.168)(?:\.\d{1,3}){2}(?!\.?\d)", "[address]", text)


def collect(headset, parts=None, step=lambda text: None):
    """Gets all data. Gives (files, missing). parts: folder for the saved parts, or None."""
    files, missing = {}, []
    for name, get in headset.items():
        step(f"Getting {name}")
        try:
            files[name] = get()
        except adb.Error as e:
            missing.append((name, str(e)))
    if parts is not None:
        step("Getting the parts")
        try:
            headset.get_parts(parts)
        except adb.Error as e:
            missing.append(("parts", str(e)))
    try:   # The next report can then have more lines.
        headset.enlarge_log()
    except adb.Error:
        pass
    return files, missing


def prepare(files, serial=""):
    """Removes data of other apps and private data."""
    ours = analyze.our_processes(analyze.logcat(files.get("logcat.txt", "")))   # A recording does not always have a line that shows our process.
    filters = {**FILTERS, "recording.txt": lambda t: analyze.only_our_app(t, ours)}
    return {n: redact(filters.get(n, lambda t: t)(t), serial) for n, t in files.items()}


def write(files, missing, folder=FOLDER, parts=None):
    """Examines the files and writes the zip. Gives (path, summary)."""
    folder = pathlib.Path(folder)
    folder.mkdir(parents=True, exist_ok=True)
    result = analyze.examine(files)
    text = analyze.summary(result, missing)
    now = datetime.datetime.now()
    path = folder / f"occucad-report-{now:%Y%m%d-%H%M%S}.zip"
    n = 2
    while path.exists():
        path = folder / f"occucad-report-{now:%Y%m%d-%H%M%S}-{n}.zip"
        n += 1
    result["tool"] = {"version": VERSION, "package": PACKAGE, "missing": list(missing)}
    partly = path.with_suffix(".part")     # An interrupted report must not look like a complete one.
    with zipfile.ZipFile(partly, "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr("summary.md", text)
        z.writestr("summary.json", json.dumps(result, indent=1, ensure_ascii=False))
        for name, data in files.items():
            z.writestr("raw/" + name, data)
        if parts is not None and parts.is_dir():
            for p in sorted(parts.iterdir()):
                z.write(p, "parts/" + p.name)
    partly.rename(path)
    return path, text


def make(serial, folder=FOLDER, with_parts=False, recording=None, step=lambda text: None):
    """The full work: get, clean, examine, write. recording: a file from the Recorder."""
    temp = pathlib.Path(tempfile.mkdtemp(prefix="occucad-"))
    try:
        parts = temp / "parts" if with_parts else None
        files, missing = {}, []
        try:
            d, why = adb.choose(adb.devices(), serial)
            if d is None:
                raise adb.Error(why)
            serial = d["serial"]
            files, missing = collect(adb.Headset(serial), parts, step)
            if len(missing) >= len(files) and not files:
                raise adb.Error(missing[0][1])
        except adb.Error as e:
            if recording is None:
                raise
            missing = [("headset", str(e))]   # The recording has a value without the other data.
        if recording is not None:
            files["recording.txt"] = pathlib.Path(recording).read_text(encoding="utf-8", errors="replace")
        step("Examining the data")
        return write(prepare(files, serial or ""), missing, folder, parts)
    finally:
        shutil.rmtree(temp, ignore_errors=True)


def read(path):
    """Examines a report, or one log file, again. Gives the summary."""
    path = pathlib.Path(path)
    missing = []
    if zipfile.is_zipfile(path):
        files = {}
        with zipfile.ZipFile(path) as z:
            for i in z.infolist():
                if i.filename.startswith("raw/") and i.filename.endswith(".txt") and i.file_size < MAX_FILE:
                    files[i.filename[4:]] = z.read(i).decode("utf-8", "replace")
            if "summary.json" in z.namelist():
                missing = json.loads(z.read("summary.json")).get("tool", {}).get("missing", [])
        if not files:
            raise adb.Error("This file is not an OccuCAD report.")
    else:
        text = path.read_text(encoding="utf-8", errors="replace")
        files = {"app-log.txt" if analyze.app_log(text) else "logcat.txt": text}
        if not analyze.app_log(text) and not analyze.logcat(text):
            raise adb.Error("This file is not an OccuCAD report and not a log.")
    return analyze.summary(analyze.examine(files), missing)
