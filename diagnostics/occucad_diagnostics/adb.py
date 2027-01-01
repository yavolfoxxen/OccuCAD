# SPDX-License-Identifier: LGPL-2.1-or-later
"""Sends commands to the headset with adb (Android Debug Bridge). It only reads data, but sets the size of the Android log."""
import os
import pathlib
import re
import shutil
import subprocess
import threading

from . import PACKAGE

FILES = f"/storage/emulated/0/Android/data/{PACKAGE}/files"
LOG_BUFFER = "16M"      # The usual log of the headset is small and loses its first lines after some minutes.
# Messages of the engine, the OpenXR runtime (VrApi has one line with frame data each second), and stops of the app.
TAGS = ["godot:V", "Godot:V", "VrApi:I", "OpenXR:W", "AndroidRuntime:E", "DEBUG:V", "libc:F", "lmkd:I",
        "lowmemorykiller:I", "ActivityManager:I"]
LOGCAT = ["logcat", "-v", "threadtime", "-b", "main,system,crash"]
PROPERTIES = ["ro.product.manufacturer", "ro.product.model", "ro.build.version.release", "ro.build.version.sdk",
              "ro.build.display.id", "ro.build.version.incremental", "ro.product.cpu.abi"]

INSTALL = ("The program adb is not installed. Install it with one of these commands:\n"
           "  Ubuntu, Debian, Mint:  sudo apt install adb android-sdk-platform-tools-common\n"
           "  Fedora:  sudo dnf install android-tools\n"
           "  Arch:  sudo pacman -S android-tools android-udev")
HELP = {
    "none": "No headset found. Connect the USB cable and turn the headset on.\n"
            "The developer mode must be on. You can set it in the Meta Horizon phone app.",
    "unauthorized": "The headset does not permit the connection. Put the headset on and accept \"Allow USB debugging\".",
    "offline": "The headset does not answer. Disconnect the USB cable and connect it again.",
    "no permissions": "Linux does not permit access to the USB device. Install the udev rules, then connect the cable again:\n"
                      "  Ubuntu, Debian, Mint:  sudo apt install android-sdk-platform-tools-common\n"
                      "  Arch:  sudo pacman -S android-udev",
}


class Error(Exception):
    """A message for the user."""


def find():
    """Gives the path of adb, or None."""
    sdk = [os.environ.get(k) for k in ("ANDROID_HOME", "ANDROID_SDK_ROOT")] + [str(pathlib.Path.home() / "Android/Sdk")]
    for p in [shutil.which("adb")] + [str(pathlib.Path(s) / "platform-tools/adb") for s in sdk if s]:
        if p and os.access(p, os.X_OK):
            return p
    return None


def parse_devices(text):
    """Reads the output of "adb devices -l". Gives a list of {"serial", "state", "model"}."""
    found = []
    for line in text.splitlines():
        m = re.match(r"(\S+)\s+(device|unauthorized|offline|authorizing|connecting|recovery|sideload|no permissions)\b(.*)", line)
        if m:
            model = re.search(r"\bmodel:(\S+)", m[3])
            state = {"authorizing": "unauthorized", "connecting": "offline"}.get(m[2], m[2])
            found.append({"serial": m[1], "state": state, "model": model[1].replace("_", " ") if model else ""})
    return found


def devices():
    return parse_devices(_run([_adb(), "devices", "-l"], 15))


def choose(found, serial=None):
    """Selects the headset. A phone can be connected at the same time, so a Quest comes first. Gives (device, message)."""
    if serial:
        found = [d for d in found if d["serial"] == serial]
    found = sorted(found, key=lambda d: (d["state"] != "device", "Quest" not in d["model"]))
    if not found:
        return None, HELP["none"]
    d = found[0]
    if d["state"] != "device":
        return None, HELP.get(d["state"], f"The headset is in the state \"{d['state']}\". Start it again.")
    return d, ""


def _adb():
    path = find()
    if path is None:
        raise Error(INSTALL)
    return path


def _run(command, timeout):
    try:
        r = subprocess.run(command, stdin=subprocess.DEVNULL, capture_output=True, timeout=timeout)
    except subprocess.TimeoutExpired:
        raise Error(f"The headset did not answer in {timeout} seconds.") from None
    except OSError as e:
        raise Error(f"adb does not start: {e}") from None
    out = r.stdout.decode("utf-8", "replace").replace("\r\n", "\n")
    if r.returncode != 0:
        why = (r.stderr.decode("utf-8", "replace").strip() or out.strip() or f"code {r.returncode}").splitlines()[-1]
        raise Error(why)
    return out


class Headset:
    """One connected headset."""

    def __init__(self, serial):
        self.serial = serial
        self.base = [_adb(), "-s", serial]

    def shell(self, command, timeout=30):
        return _run(self.base + ["shell", command], timeout)

    def items(self):
        """The data of a report: file name, and a function that gets the text. One that fails does not stop the others."""
        return [
            ("app-log.txt", lambda: self.shell(f"cat {FILES}/log.old.txt 2>/dev/null; cat {FILES}/log.txt")),
            ("logcat.txt", lambda: _run(self.base + LOGCAT + ["-d", "-s"] + TAGS, 90)),
            ("exits.txt", lambda: self.shell(f"dumpsys activity exit-info {PACKAGE}")),
            ("crashes.txt", lambda: self.shell("dumpsys dropbox --print data_app_native_crash; dumpsys dropbox --print data_app_crash; "
                                               "dumpsys dropbox --print data_app_anr", 60)),
            ("device.txt", lambda: self.shell("; ".join(f"echo {p}=$(getprop {p})" for p in PROPERTIES))),
            ("app-version.txt", lambda: self.shell(f"dumpsys package {PACKAGE} | grep -E 'versionName|versionCode|InstallTime|UpdateTime|RECORD_AUDIO'")),
            ("memory.txt", lambda: self.shell(f"dumpsys meminfo {PACKAGE}; cat /proc/meminfo")),
            ("battery.txt", lambda: self.shell("dumpsys battery; dumpsys thermalservice")),
            ("storage.txt", lambda: self.shell("df -h /data /storage/emulated")),
        ]

    def enlarge_log(self):
        """A larger Android log keeps more lines. The headset goes back to the usual size when it starts again."""
        _run(self.base + ["logcat", "-G", LOG_BUFFER], 15)

    def get_parts(self, folder):
        """Copies the saved parts. Scans and exports stay on the headset, because they can be very large."""
        names = [n for n in self.shell(f"ls -1 {FILES}/parts").splitlines() if n.endswith(".vrcad") and "/" not in n]
        folder.mkdir(parents=True, exist_ok=True)
        for n in names:
            _run(self.base + ["pull", f"{FILES}/parts/{n}", str(folder / n)], 120)
        return names


class Recorder:
    """Writes the Android log to a file while the user works in the headset. If the cable is out, it waits and continues."""

    def __init__(self, serial, path, on_line=lambda line: None, on_state=lambda text: None):
        self.headset = Headset(serial)
        self.path, self.on_line, self.on_state = path, on_line, on_state
        self._stop = threading.Event()
        self._process = None
        self._lock = threading.Lock()
        self._thread = threading.Thread(target=self._loop, daemon=True)

    def start(self):
        self._thread.start()

    def stop(self):
        self._stop.set()
        with self._lock:
            if self._process:
                self._process.terminate()
        self._thread.join(20)

    def _loop(self):
        try:
            self.headset.enlarge_log()
        except Error as e:
            self.on_state(f"The size of the Android log did not change: {e}")
        join = Join()
        with open(self.path, "w", encoding="utf-8") as out:
            while not self._stop.is_set():
                # "-T 1" starts at the last line. After a break, the time of the last line gets the lines that we missed.
                command = self.headset.base + LOGCAT + ["-T", join.time or "1", "-s"] + TAGS
                try:
                    with self._lock:
                        if self._stop.is_set():
                            return
                        self._process = subprocess.Popen(command, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
                    first = True    # adb waits until the headset is there, so only a line shows that the recording operates.
                    for raw in self._process.stdout:
                        if first:
                            self.on_state("Recording")
                            first = False
                        line = raw.decode("utf-8", "replace").rstrip("\r\n")
                        if join.is_new(line):
                            out.write(line + "\n")
                            out.flush()
                            self.on_line(line)
                    self._process.wait()
                except OSError as e:
                    self.on_state(f"The recording stopped: {e}")
                    return
                if not self._stop.is_set():
                    self.on_state("The headset is not connected. The recording continues when it is back.")
                    join.again()
                    self._stop.wait(3)


class Join:
    """Finds the lines that are new after a break, because logcat gives the lines of the last moment again."""

    def __init__(self):
        self.time = ""
        self._last = set()     # Lines with the last time
        self._repeat = set()   # Lines that can come again

    def again(self):
        self._repeat = set(self._last)

    def is_new(self, line):
        m = re.match(r"\d\d-\d\d \d\d:\d\d:\d\d\.\d{3}", line)
        if not m:
            return not line.startswith("--------- ")
        if line in self._repeat:
            return False
        if m[0] != self.time:
            self.time = m[0]
            self._last = set()
        self._last.add(line)
        return True
