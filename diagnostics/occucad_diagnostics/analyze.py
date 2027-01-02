# SPDX-License-Identifier: LGPL-2.1-or-later
"""Reads the data of a report and finds problems. This file needs no headset and no window."""
import datetime
import re
import statistics

from . import PACKAGE

LATE_PART = 0.02        # More late frames than this are visible to the user.
SLOW_SOLID = 1000       # ms
SLOW_VOICE = 1500       # ms
SHORT_SOUND = 0.5       # Seconds. A shorter sound has no word, so its time has no value.
MOST_FRAME = 111        # ms. Godot does not count more than 8 steps of 1/72 s for one frame, so a longer stop has approximately this time in the log. A version that writes the time of the start uses the clock.
SLOW_START = 2000       # ms
SLOW_PICTURE = 0.6      # Part of the usual frame rate
SLOW_TIME = 5           # Seconds with a slow picture
LONG_STOP = 300         # ms
FROZEN = 10             # Pictures that the headset showed again without a break. At 72 Hz, this is 0.14 s.
MOST_GPU = 1000         # ms. A larger time for one frame is an error of the headset.
HOT = 45.0              # Degrees Celsius. This value is an estimate.

# ---- The log of the app (app/main.gd, function note) ----
LINE = re.compile(r"(\d{4}-\d\d-\d\d)T(\d\d:\d\d:\d\d)  (.*)")
START = re.compile(r"Start of version (\S+) on (.*), OpenXR (\w+)")
FRAMES = re.compile(r"(\d+) frames per second, (\d+) slow frames of (\d+), longest (\d+) ms, (\d+) draw calls, (\d+) MB")
DETAILS = re.compile(r"\s+\d+ frames per second, \d+ slow of \d+, longest")
STOPPED = re.compile(r"The picture stopped for (\d+) ms\. Open: (.*)")
EMPTY = re.compile(r"There is nothing to (undo|redo)$")
NEAREST = re.compile(r"Voice: the nearest phrase had a difference of (-?[\d.]+)")
SOLIDS = re.compile(r"Solids: (\d+) ms")
VOICE = re.compile(r"Voice: (\d+) ms for ([\d.]+) s of sound, mode (\w+), (\w+)")


COMMAND = re.compile(r"Command: (\S+)")
FAILED = re.compile(r"Command error: (\S+): (.*)")
ERROR = re.compile(r"((?:SCRIPT |SHADER )?ERROR|WARNING)(?:, (\d+) times)?: (.*?)(?: \((res://[^()]*|[^()]*:\d+ in [^()]*)\))?$")
MARK = re.compile(r"Last command before the stop: (\S+)")   # In the log of the next start
MICROPHONE = re.compile(r"Voice: the microphone is (on|off) after (\d+) ms")
LEVEL = re.compile(r"Voice: loudest ([\d.]+), noise ([\d.]+), longest frame (\d+) ms")   # About the sound of the line before it
AFTER = re.compile(r"Voice: a frame of (\d+) ms after the answer")
WORDS = re.compile(r"Voice: refused with (\d+) words?")
WEAK, NEAR_NOISE = 0.0015, 2   # The voice library finds no speech below these limits: loudest sound, and loudest sound / noise.
LOADED = re.compile(r"Time of the start: (.*)")
# app/vr/controller_check.gd
CONTROLLERS = re.compile(r"Controllers: (found|no position)\. Left: (.*)\. Right: (.*)")
MODE = re.compile(r"Mode (\w+): (start|end)")
MODE_START = re.compile(r"Start of mode (\w+): longest frame (\d+) ms(?:, ([\d.]+) s after the start)?")
CLAY = re.compile(r"Clay: (.*), (\d+) triangles in the view")
CLAY_SIZE = re.compile(r"(\d+) triangles with a step of ([\d.]+) mm")
CLAY_TIME = re.compile(r"Clay: ([\w.]+) (\d+) ms")
CLAY_LIMIT = re.compile(r"Clay: (\d+) frames per second with (\d+) triangles in the view\. New limit: (\d+)")
PAD = re.compile(r"Thumb pad: first touch, (left|right) hand")
BUTTON = re.compile(r"Button: first touch without a push, (left|right) (trigger|stick|low|high)")
TRIGGER = re.compile(r"Trigger movement: ([\d.]+) mm in the sketch, ([\d.]+) mm in the headset")
BUTTONS = {"trigger": "trigger", "stick": "thumbstick", "low": "A or X", "high": "B or Y"}
HAND = re.compile(r'type "([^"]*)", positions "([^"]*)"')
NO_CONTROLLERS = (0, 12, 0)   # Up to this version, the app used incorrect names for the positions, and no controller operates. The first test build of 0.13.0 has the correction.
LAST = 15               # Commands before a stop


def app_log(text):
    """Gives one session for each start of the app."""
    sessions = []
    for raw in text.splitlines():
        m = LINE.match(raw)
        if not m:
            continue
        time, words = f"{m[1]} {m[2]}", m[3]
        s = START.match(words)
        if s or not sessions:
            sessions.append({"start": time, "end": time, "version": s[1] if s else "", "model": s[2] if s else "", "openxr": s[3] if s else "",
                             "frames": [], "details": [], "solids": [], "voice": [], "other": [],
                             "commands": [], "errors": [], "closed": False, "stopped_by": "", "controllers": [], "loading": [], "microphone": [], "pads": [], "buttons": [], "pulls": [], "clay": [], "limits": [], "clay_times": [], "stops": [], "empty": [], "modes": []})
        now = sessions[-1]
        now["end"] = time
        if s:
            continue
        if words in ("Pause", "Resume"):   # The headset can end the app after a pause. The app also saves the part after the line "Pause".
            now["closed"] = words == "Pause"
            continue
        if f := MARK.match(words):   # The line is about the session before this one.
            if len(sessions) > 1:
                sessions[-2]["stopped_by"] = f[1]
        elif f := LOADED.match(words):
            now["loading"] = [{"step": n, "ms": int(ms)} for n, ms in re.findall(r"(?:^|, )(.+?) (\d+) ms", f[1])]
        elif f := CONTROLLERS.match(words):
            now["controllers"].append({"time": time, "found": f[1] == "found", "left": _hand(f[2]), "right": _hand(f[3])})
        elif f := COMMAND.match(words):
            now["commands"].append({"time": time, "name": f[1], "error": ""})
        elif f := FAILED.match(words):
            now["commands"].append({"time": time, "name": f[1], "error": f[2]})
        elif f := ERROR.match(words):
            row = next((e for e in now["errors"] if (e["kind"], e["text"], e["place"]) == (f[1], f[3], f[4] or "")), None)
            if row is None:
                row = {"kind": f[1], "text": f[3], "place": f[4] or "", "count": 1, "first": time}
                now["errors"].append(row)
            row["count"] = int(f[2] or 1)
            row["last"] = time
        elif f := FRAMES.match(words):
            now["frames"].append(dict(zip(("fps", "slow", "count", "longest", "draw_calls", "mb"), map(int, f.groups())), time=time))
        elif DETAILS.match(words):
            now["details"].append({"time": time, "text": words.strip()})
        elif f := MODE.match(words):
            if f[2] == "start":
                now["modes"].append({"mode": f[1], "start": time, "end": "", "ms": None, "after": ""})
            elif now["modes"] and now["modes"][-1]["mode"] == f[1]:
                now["modes"][-1]["end"] = time
        elif f := MODE_START.match(words):
            if now["modes"] and now["modes"][-1]["mode"] == f[1]:
                now["modes"][-1].update(ms=int(f[2]), after=f[3] or "")
        elif f := CLAY_LIMIT.match(words):
            now["limits"].append({"time": time, "fps": int(f[1]), "shown": int(f[2]), "limit": int(f[3])})
        elif f := CLAY_TIME.match(words):
            now["clay_times"].append({"time": time, "name": f[1], "ms": int(f[2])})
        elif f := CLAY.match(words):
            size = CLAY_SIZE.findall(f[1])
            now["clay"].append({"time": time, "triangles": sum(int(n) for n, _ in size), "step": min((float(x) for _, x in size), default=0), "shown": int(f[2])})
        elif f := PAD.match(words):
            now["pads"].append({"time": time, "hand": f[1]})
        elif f := TRIGGER.match(words):
            now["pulls"].append({"time": time, "sketch_mm": float(f[1]), "headset_mm": float(f[2])})
        elif f := BUTTON.match(words):
            now["buttons"].append({"time": time, "hand": f[1], "button": f[2]})
        elif f := MICROPHONE.match(words):
            now["microphone"].append({"time": time, "on": f[1] == "on", "ms": int(f[2])})
        elif f := LEVEL.match(words):
            if now["voice"]:
                now["voice"][-1].update(loudest=float(f[1]), noise=float(f[2]), frame=int(f[3]))
        elif f := AFTER.match(words):
            if now["voice"]:
                v = now["voice"][-1]
                v["after"] = max(v.get("after", 0), int(f[1]))
        elif f := WORDS.match(words):
            if now["voice"]:
                now["voice"][-1]["words"] = int(f[1])
        elif f := STOPPED.match(words):
            now["stops"].append({"time": time, "ms": int(f[1]), "open": f[2], "after": (now["commands"] or [{"name": ""}])[-1]["name"]})
        elif f := EMPTY.match(words.strip()):
            now["empty"].append({"time": time, "name": f[1]})
        elif f := NEAREST.match(words):
            if now["voice"]:
                now["voice"][-1]["nearest"] = float(f[1])
        elif f := SOLIDS.match(words):
            now["solids"].append({"time": time, "ms": int(f[1])})
        elif f := VOICE.match(words):
            now["voice"].append({"time": time, "ms": int(f[1]), "sound": float(f[2]), "accepted": f[4] == "accepted"})
        else:
            now["other"].append({"time": time, "text": words})
    return sessions


# ---- The Android log (logcat -v threadtime) ----
LOGCAT = re.compile(r"(\d\d-\d\d \d\d:\d\d:\d\d\.\d{3})\s+(\d+)\s+(\d+) ([VDIWEFA]) (.*?)\s*: ?(.*)")


def logcat(text):
    out = []
    for raw in text.splitlines():
        if m := LOGCAT.match(raw):
            out.append({"time": m[1], "pid": int(m[2]), "level": m[4], "tag": m[5], "text": m[6], "raw": raw})
    return out


def our_processes(lines):
    """The process numbers of our app. Another VR app, or the home of the headset, also writes VrApi lines."""
    out = {l["pid"] for l in lines if l["tag"].lower() == "godot"}
    for l in lines:
        if l["tag"] == "ActivityManager" and (m := re.search(r"Start proc (\d+):" + re.escape(PACKAGE) + r"\b", l["text"])):
            out.add(int(m[1]))
    return out


def only_our_app(text, more=()):
    """Removes lines of other apps from the Android log. They are private and do not help."""
    lines = logcat(text)
    ours = our_processes(lines) | set(more)
    # A stop of the app: the system process that writes the stack is not ours, but it writes the name of our app.
    stops = {(l["tag"], l["pid"]) for l in lines if l["tag"] in ("DEBUG", "AndroidRuntime") and PACKAGE in l["text"]}
    vrapi = any(l["tag"] == "VrApi" and l["pid"] in ours for l in lines)
    keep = []
    for l in lines:
        if l["pid"] in ours or (l["tag"], l["pid"]) in stops or PACKAGE in l["text"] or (l["tag"] == "VrApi" and not vrapi):
            keep.append(l["raw"])
    return "".join(k + "\n" for k in keep)


def only_our_crashes(text):
    """The same for the crash list. Lines of "=" divide its entries."""
    return ("=" * 40 + "\n").join(e for e in re.split(r"^={10,}\n", text, flags=re.M) if PACKAGE in e)


def vrapi(lines, ours=()):
    """The frame data of the headset: one line each second. A field that is missing stays missing."""
    fields = {"fps": r"FPS=(\d+)", "rate": r"FPS=\d+/(\d+)", "stale": r"Stale=(\d+)", "stop": r"Stale2/5/10/max=\d+/\d+/\d+/(\d+)", "tear": r"Tear=(\d+)", "gpu_ms": r"App=([\d.]+)ms",
              "gpu": r"GPU%=([\d.]+)", "cpu": r"CPU%=([\d.]+)", "temperature": r"Temp=([\d.]+)C", "free_mb": r"Free=(\d+)MB"}
    out = []
    lines = [l for l in lines if l["tag"] == "VrApi" and "FPS=" in l["text"]]
    if any(l["pid"] in ours for l in lines):
        lines = [l for l in lines if l["pid"] in ours]
    for l in lines:
        if "LCnt=0(" not in l["text"]:   # Without a layer, the app shows no picture, for example after a pause. The times have no value then.
            row = {"time": l["time"]}
            for k, r in fields.items():
                if m := re.search(r"(?<![\w&])" + r, l["text"]):
                    row[k] = float(m[1])
            if row.get("gpu_ms", 0) > MOST_GPU:
                del row["gpu_ms"]
            out.append(row)
    return out


def messages(lines):
    """Errors and warnings of the engine and of the scripts. Equal messages are one row with a count."""
    found = {}
    last = {}
    for l in lines:
        if l["tag"].lower() != "godot":
            continue
        if re.match(r"\s*at: ", l["text"]):   # The engine writes the place in the next line.
            if last.get(l["pid"]) is not None and not last[l["pid"]]["place"]:
                last[l["pid"]]["place"] = l["text"].strip()[4:]
            continue
        m = re.match(r"(?:USER )?((?:SCRIPT |SHADER )?ERROR|WARNING): (.*)", l["text"])
        if not m and l["level"] not in "EFA":
            last[l["pid"]] = None
            continue
        kind, text = (m[1], m[2]) if m else ("ERROR", l["text"].strip())
        if not m and re.match(r"(\[\d+\]|GDScript backtrace)", text):   # Lines of a call list
            continue
        row = found.setdefault((kind, text), {"kind": kind, "text": text, "place": "", "count": 0, "first": l["time"]})
        row["last"] = l["time"]
        row["count"] += 1
        row["last"] = l["time"]
        last[l["pid"]] = row
    return sorted(found.values(), key=lambda r: (r["kind"] == "WARNING", -r["count"]))


def crashes(lines):
    """Stops of the app in the Android log, with the first lines of the call list."""
    out, now = [], {}
    for l in lines:
        key = (l["tag"], l["pid"])
        if l["tag"] == "DEBUG" or l["tag"] == "AndroidRuntime":
            if re.search(r"\*\*\* \*\*\*|FATAL EXCEPTION", l["text"]):
                now[key] = {"time": l["time"], "reason": "", "stack": []}
                out.append(now[key])
            c = now.get(key)
            if c is None:
                continue
            if m := re.match(r"(signal \d+.*|Abort message: .*|[\w.$]+(?:Exception|Error)\b.*)", l["text"].strip()):
                c["reason"] = "; ".join(filter(None, [c["reason"], m[1]]))
            elif re.match(r"\s*(#\d\d pc |at )", l["text"]) and len(c["stack"]) < 12:
                c["stack"].append(l["text"].strip())
    return out


# Reasons of Android for the end of an app (ApplicationExitInfo). True: the user did not want it.
EXITS = {1: ("The app closed itself", False), 2: ("A signal of the system stopped the app", True), 3: ("The headset had too little memory", True),
         4: ("Crash in Java code", True), 5: ("Crash in native code (C++)", True), 6: ("The app did not answer", True),
         7: ("The app did not start", True), 8: ("A permission changed", False), 9: ("The app used too much of the headset", True),
         10: ("The user or an update closed the app", False), 11: ("The user account stopped", False),
         12: ("A different process stopped", True), 13: ("The system closed the app", False), 14: ("The system stopped the paused app", False), 15: ("The state of the package changed", False),
         16: ("An update closed the app", False)}


def exits(text):
    out = []
    for block in re.split(r"ApplicationExitInfo #\d+", text)[1:]:
        def field(pattern):
            m = re.search(pattern, block)
            return m[1].strip() if m else ""
        code = int(field(r"\breason=(\d+)") or 0)
        name, bad = EXITS.get(code, ("Not known", False))
        words = field(r"description=(.*?)(?:\s+state=|\n|$)")
        out.append({"time": field(r"timestamp=(\d{4}-\d\d-\d\d \d\d:\d\d:\d\d)"), "code": code, "reason": name, "bad": bad,
                    "status": field(r"status=(-?\d+)"), "memory": field(r"\brss=(\S+)"), "description": "" if words == "null" else words})
    return sorted(out, key=lambda e: e["time"], reverse=True)


def examine(files):
    """files: name of the file and its text. Gives all results in one dictionary."""
    lines = logcat(files.get("logcat.txt", ""))
    # A recording can have the same lines as the Android log. Use each line one time.
    seen = {l["raw"] for l in lines}
    lines += [l for l in logcat(files.get("recording.txt", "")) if l["raw"] not in seen]
    months = {l["time"][:2] for l in lines}   # The Android log has no year. With January and December, January is later.
    lines.sort(key=lambda l: ({"01", "12"} <= months and l["time"][:2] == "01", l["time"]))
    device = dict(re.findall(r"^(ro\.\S+?)=(.*)$", files.get("device.txt", ""), re.M))
    version = re.search(r"versionName=(\S+)", files.get("app-version.txt", ""))
    sessions = app_log(files.get("app-log.txt", ""))
    r = {"app_version": version[1] if version else sessions[-1]["version"] if sessions else "", "model": device.get("ro.product.model", ""),
         "android": device.get("ro.build.version.release", ""), "system": device.get("ro.build.display.id", ""),
         "sessions": sessions, "messages": messages(lines), "crashes": crashes(lines),
         "exits": exits(files.get("exits.txt", "")), "headset_frames": vrapi(lines, our_processes(lines)),
         "memory_mb": round(int(m[1]) / 1024) if (m := re.search(r"TOTAL PSS:\s+(\d+)", files.get("memory.txt", ""))) else 0,
         "ended": "No process found" in files.get("memory.txt", "")}   # The app did not run when the report was made.
    r["problems"] = problems(newest(r))
    return r


def newest(r):
    """Only the results of the newest version in the log. A later version possibly corrected the problems of an earlier one."""
    if not r["sessions"]:
        return r
    version = r["sessions"][-1]["version"]
    n = len(r["sessions"])
    while n and r["sessions"][n - 1]["version"] == version:
        n -= 1
    if n == 0:
        return r
    begin = r["sessions"][n]["start"]

    def later(rows, key):   # The Android log has no year.
        new_year = lambda t: (t[:2] == "01") - (t[:2] == "12")
        return [x for x in rows if (d := new_year(x[key]) - new_year(begin[5:])) == 2 or d != -2 and x[key] >= begin[5:]]

    return {**r, "sessions": r["sessions"][n:], "exits": [e for e in r["exits"] if e["time"] >= begin], "crashes": later(r["crashes"], "time"),
            "messages": later(r["messages"], "last"), "headset_frames": later(r["headset_frames"], "time")}


def _hand(text):
    m = HAND.match(text)
    return {"on": bool(m), "type": m[1] if m else "", "positions": m[2].split() if m else []}


def _hand_text(h):
    if not h["on"]:
        return "no controller"
    return f"{h['type'] or 'type not known'}, positions: {' '.join(h['positions']) or 'none'}"


def controllers(sessions):
    """A sentence about the controllers in the newest session, or "". The app can have the same reasons, see controller_check.gd."""
    if not sessions:
        return ""
    s = sessions[-1]
    number = tuple(int(n) for n in re.findall(r"\d+", s["version"])[:3])
    if number and number <= NO_CONTROLLERS and not s["controllers"]:
        return f"No controller operates in version {s['version']} of OccuCAD, because of an error in the app. Install a later version."
    if not s["controllers"] or any(c["found"] for c in s["controllers"]):   # A controller that sleeps for some time is not a problem.
        return ""
    c = s["controllers"][-1]
    both = (c["left"], c["right"])
    if any("hand" in h["type"] for h in both):
        why = "The headset followed the hands. Hold the controllers, and push a button on each one."
    elif any(h["positions"] for h in both):
        why = "The headset knew their position, but the app did not get it. This is an error in the app."
    elif any(h["on"] and h["type"] not in ("", "none") for h in both):
        why = "The headset did not see them. Hold them in front of you, in a room with sufficient light."
    else:
        why = "The app did not find them. Push a button on each controller, and examine the batteries."
    return f"{c['time']}: OccuCAD got no position of a controller. {why}"


def stopped(r):
    """The sessions that ended without a pause. The last one is in the list only if the app does not run now."""
    out = []
    for i, s in enumerate(r["sessions"]):
        last = i + 1 == len(r["sessions"])
        ends = [e for e in r["exits"] if e["time"] >= s["start"] and (last or e["time"] <= r["sessions"][i + 1]["start"])]
        # Android gives the newest reason. If the user closed the app, or an update did it, this is not a problem.
        if (s["stopped_by"] or s["commands"] and not s["closed"]) and (ends[0]["code"] not in (10, 16) if ends else not last or r["ended"]):
            out.append(s)
    return out


def freezes(r):
    """Stops of the picture, from the frame data of the headset. This is more exact than the log of the app."""
    out = []
    before = {}
    for f in r["headset_frames"]:
        # After a long time with few pictures, the headset gives all this time as one stop. slow_periods() has this time.
        slow = before.get("fps", 0) > 1 and before.get("stale", 0) >= before.get("rate", 72)
        if f.get("stop", 0) >= FROZEN and not slow:
            out.append({"time": f["time"], "ms": round(1000 * f["stop"] / f.get("rate", 72))})
        before = f
    return out


def slow_periods(r):
    """Times with few pictures for SLOW_TIME seconds or more. A break of two seconds does not end a period."""
    out, now, last = [], [], None
    for f in r["headset_frames"] + [None]:
        at = f and datetime.datetime.strptime("2000-" + f["time"][:14], "%Y-%m-%d %H:%M:%S")
        if now and (f is None or (at - last).total_seconds() > 3):
            if len(now) >= SLOW_TIME:
                begin, end = now[0]["time"], now[-1]["time"]
                out.append({"start": begin, "end": end, "seconds": len(now), "fps": statistics.median(x["fps"] for x in now), "gpu": statistics.median(x.get("gpu", 0) for x in now),
                            "modes": sorted({m["mode"] for s in r["sessions"] for m in s["modes"] if m["start"][5:] <= end and (not m["end"] or m["end"][5:] >= begin[:14])})})
            now = []
        if f and 1 < f.get("fps", 0) < SLOW_PICTURE * f.get("rate", 72):
            now.append(f)
            last = at
    return out


def closed_by_system(r, e):
    """Android also uses signal 9 to remove an app that is in the background. This is not a fault."""
    before = [s for s in r["sessions"] if s["start"] <= e["time"]]
    return e["code"] == 2 and e["status"] == "9" and bool(before) and before[-1]["closed"]


def problems(r):
    """The most important results, in full sentences. The worst comes first."""
    out = []
    for e in r["exits"]:
        if e["bad"] and not closed_by_system(r, e):
            out.append(f"{e['time']}: the app stopped. {e['reason']}." + (f" {e['description']}" if e["description"] else ""))
    if r["crashes"] and not any(e["bad"] for e in r["exits"]):
        out += [f"{c['time']}: the app stopped. {c['reason']}" for c in r["crashes"]]
    for s in stopped(r):
        if s["stopped_by"]:   # The log leaves out a command that comes again quickly, but this name is exact.
            out.append(f"{s['end']}: the app stopped without a pause. The last command was \"{s['stopped_by']}\".")
            continue
        c = s["commands"][-1]
        out.append(f"{s['end']}: the app stopped without a pause. The last command in the log is \"{c['name']}\" at {c['time'][11:]}.")
    if text := controllers(r["sessions"]):
        out.append(text)
    errors = [m for m in r["messages"] if m["kind"] != "WARNING"] or sorted((e for s in r["sessions"] for e in s["errors"] if e["kind"] != "WARNING"), key=lambda e: -e["count"])
    if errors:
        out.append(f"Different error messages: {len(errors)}. The most frequent ({errors[0]['count']} times): {errors[0]['text']}")
    frames = [f for s in r["sessions"] for f in s["frames"]]
    count = sum(f["count"] for f in frames)
    slow = sum(f["slow"] for f in frames)
    if count and slow / count > LATE_PART:
        worst = max(frames, key=lambda f: f["slow"] / max(1, f["count"]))
        out.append(f"{100 * slow / count:.1f} % of the frames were late. Worst period: {worst['time']}, {worst['fps']} frames per second, {worst['draw_calls']} draw calls.")
    loads = [(sum(x["ms"] for x in s["loading"]), s) for s in r["sessions"] if s["loading"]]
    if loads and max(loads, key=lambda x: x[0])[0] > SLOW_START:
        ms, s = max(loads, key=lambda x: x[0])
        slow = max(s["loading"], key=lambda x: x["ms"])
        out.append(f"{s['start']}: the start needed {ms / 1000:.1f} s. The slowest step: {slow['step']}, {slow['ms'] / 1000:.1f} s.")
    stops = [f for s in r["sessions"] if s["loading"] for f in s["frames"][1:] if f["longest"] > LONG_STOP]   # The first period has the start.
    if stops:
        worst = max(stops, key=lambda f: f["longest"])
        out.append(f"The picture stopped for more than {LONG_STOP / 1000:g} s. Number of periods of 30 s with such a stop: {len(stops)}. The longest: {worst['longest'] / 1000:.1f} s, before {worst['time']}.")
    slow = [m for s in r["sessions"] for m in s["modes"] if (m["ms"] or 0) > LONG_STOP]
    if slow:
        worst = max(slow, key=lambda m: m["ms"])
        out.append(f"The start of the mode {worst['mode']} stopped the picture for {worst['ms'] / 1000:.1f} s at {worst['start']}.")
    slow = slow_periods(r)
    if slow:
        worst = max(slow, key=lambda p: p["seconds"])
        out.append(f"The picture was slow for {sum(p['seconds'] for p in slow)} s. The longest period: {worst['seconds']} s from {worst['start'][:14]}, usually {worst['fps']:.0f} frames per second"
                   + (f", mode {', '.join(worst['modes'])}" if worst["modes"] else "") + "." + (" The graphics processor had too much work." if worst["gpu"] > 0.9 else ""))
    frozen = freezes(r)
    if frozen:
        worst = max(frozen, key=lambda f: f["ms"])
        out.append(f"Stops of the picture of {1000 * FROZEN / 72:.0f} ms or more: {len(frozen)}. The longest: {worst['ms'] / 1000:.1f} s at {worst['time']}.")
    solids = [s for x in r["sessions"] for s in x["solids"] if s["ms"] > SLOW_SOLID]
    if solids:
        worst = max(solids, key=lambda s: s["ms"])
        out.append(f"Calculations of solids longer than {SLOW_SOLID / 1000:g} s: {len(solids)}. The longest: {worst['ms'] / 1000:.1f} s at {worst['time']}.")
    voice = [v["ms"] for s in r["sessions"] for v in s["voice"] if v["sound"] >= SHORT_SOUND]
    if voice and statistics.median(voice) > SLOW_VOICE:
        out.append(f"The voice answer is slow: usually {statistics.median(voice):.0f} ms.")
    hot = [f["temperature"] for f in r["headset_frames"] if f.get("temperature", 0) >= HOT]
    if hot:
        out.append(f"The headset was hot: {max(hot):.0f} °C.")
    if any(s["openxr"] == "off" for s in r["sessions"]):
        out.append("At one or more starts, OpenXR was off. The app was then not in 3D.")
    return out


def _table(head, rows):
    clean = lambda v: str(v).replace("|", "\\|").replace("\n", " ")
    return ["| " + " | ".join(head) + " |", "|" + "---|" * len(head)] + ["| " + " | ".join(map(clean, x)) + " |" for x in rows] + [""]


def _weak(v):
    return v["loudest"] < WEAK or v["loudest"] < NEAR_NOISE * v["noise"]


def _longest(s):
    most = max((x["longest"] for x in s["frames"]), default="")
    return f"{most} or more" if s["frames"] and most >= MOST_FRAME and not s["loading"] else most


def _voice(s):
    v = [x["ms"] for x in s["voice"] if x["sound"] >= SHORT_SOUND]
    return round(statistics.median(v)) if v else ""


def summary(r, missing=()):
    """Writes the results as Markdown."""
    o = ["# OccuCAD diagnostic report", ""]
    o += [f"- App: {r['app_version'] or 'not known'}", f"- Headset: {r['model'] or 'not known'}, Android {r['android'] or 'not known'}, system {r['system'] or 'not known'}"]
    o += ([f"- Memory of the app at the time of the report: {r['memory_mb']} MB"] if r["memory_mb"] else []) + [""]
    o += ["## Problems", ""]
    if len({s["version"] for s in r["sessions"]}) > 1:
        o += [f"Only for the newest version, {r['sessions'][-1]['version']}. The tables below also have earlier versions.", ""]
    if r["problems"]:
        o += [f"{i}. {p}" for i, p in enumerate(r["problems"], 1)]
    elif r["sessions"] or r["headset_frames"]:
        o += ["The analysis found no problem in this data."]
    else:
        o += ["There is no data of the app to examine."]
    o += [""]
    if missing:
        o += ["## Data that is missing", ""] + [f"- `{n}`: {why}" for n, why in missing] + [""]
    if r["sessions"]:
        o += ["## Starts of the app", ""]
        rows = []
        for s in r["sessions"][-20:][::-1]:
            f = s["frames"]
            n = sum(x["count"] for x in f)
            rows.append([s["start"], s["end"][11:], s["version"], round(statistics.median(x["fps"] for x in f)) if f else "", f"{100 * sum(x['slow'] for x in f) / n:.1f} %" if n else "",
                         _longest(s), max((x["draw_calls"] for x in f), default=""), max((x["mb"] for x in f), default="") or "",
                         max((x["ms"] for x in s["solids"]), default=""), _voice(s)])
        o += _table(["Start", "Last line", "Version", "Frames per second", "Late frames", "Longest frame (ms)", "Draw calls", "Memory (MB)", "Slowest solid (ms)", "Voice (ms)"], rows)
    loads = [s for s in r["sessions"] if s["loading"]][-5:][::-1]
    if loads:
        o += ["## Time of the start", ""] + _table(["Start", "Total (ms)", "Steps (ms)"], [[s["start"], sum(x["ms"] for x in s["loading"]), ", ".join(f"{x['step']} {x['ms']}" for x in s["loading"])] for s in loads])
    hands = [c for s in r["sessions"] for c in s["controllers"]]
    if hands:
        o += ["## Controllers", ""] + _table(["Time", "State", "Left", "Right"], [[c["time"], "found" if c["found"] else "no position", _hand_text(c["left"]), _hand_text(c["right"])] for c in hands[-20:]])
        pads = r["sessions"][-1]["pads"]
        o += ["Thumb pad, newest start: " + (", ".join(f"{p['hand']} hand touched at {p['time'][11:]}" for p in pads) or "no touch in the log") + ".", ""]
        seen = {(b["hand"], b["button"]) for b in r["sessions"][-1]["buttons"]}
        if seen:
            o += ["Buttons touched without a push, newest start:", ""] + _table(["Hand", "In the log", "Not in the log"], [[h, *(", ".join(n for b, n in BUTTONS.items() if ((h, b) in seen) == yes) for yes in (True, False))] for h in ("left", "right")])
    pulls = {}
    for s in r["sessions"][::-1]:
        pulls.setdefault(s["version"], []).extend(s["pulls"])
    if any(pulls.values()):
        o += ["## Movement of the pointer during a pull of the trigger", ""]
        o += _table(["Version", "Pulls", "Distance", "Usual (mm)", "Maximum (mm)", "More than 3 mm"],
                    [[v, len(p), name, f"{statistics.median(d):.1f}", f"{max(d):.1f}", sum(x > 3 for x in d)]
                     for v, p in pulls.items() if p for name, d in (("In the sketch", [x["sketch_mm"] for x in p]), ("In the headset", [x["headset_mm"] for x in p]))])
    modes = [m for s in r["sessions"] for m in s["modes"]]
    if modes:
        o += ["## Clay, mesh and scan", ""] + _table(["Mode", "Start", "End", "Longest frame at the start (ms)", "Seconds after the start"], [[m["mode"], m["start"], m["end"][11:], "" if m["ms"] is None else m["ms"], m["after"]] for m in modes[-30:]])
    clay = [(c, f) for s in r["sessions"] for c in s["clay"] for f in [next((f for f in s["frames"] if f["time"] >= c["time"]), {})]]
    if clay:
        rows = clay[-20:]
        o += ["### Triangles of the clay", "", f"Largest number: {max(c['triangles'] for c, _ in clay)}. Largest number in the view: {max(c['shown'] for c, _ in clay)}.", ""]
        o += _table(["Time", "Triangles", "Step (mm)", "In the view", "Frames per second"], [[c["time"], c["triangles"], c["step"] or "", c["shown"], f.get("fps", "")] for c, f in rows])
    times = {}
    for s in r["sessions"][::-1]:
        for x in s["clay_times"]:
            times.setdefault((s["version"], x["name"]), []).append(x)
    if times:
        o += ["### Time of the clay commands", "", "The log has only the slow commands. \"coarser\" means that the memory limit made the clay less fine.", ""]
        o += _table(["Version", "Command", "Number", "Longest (ms)", "Time of the longest"], [[v, n, len(x), (m := max(x, key=lambda y: y["ms"]))["ms"], m["time"]] for (v, n), x in times.items()])
    limits = [x for s in r["sessions"] for x in s["limits"]]
    if limits:
        o += ["The app made the display of the clay simpler:", ""] + _table(["Time", "Frames per second", "Triangles in the view", "New limit"], [[x["time"], x["fps"], x["shown"], x["limit"]] for x in limits[-20:]])
    voice = [v for s in r["sessions"] for v in s["voice"] if "loudest" in v]
    if voice:
        o += ["## Voice", ""]
        for on, name in ((True, "on"), (False, "off")):
            ms = [m["ms"] for s in r["sessions"] for m in s["microphone"] if m["on"] == on]
            if ms:
                o += [f"- Time until the microphone is {name}: usually {statistics.median(ms):.0f} ms, maximum {max(ms)} ms"]
        o += [f"- Sounds that were too weak: {sum(map(_weak, voice))} of {len(voice)}", ""]
        if any("nearest" in v for v in voice):
            o += ["A small difference means that the sound was near to a phrase. The limit is 3 for \"okay\", 8 for a number, 9 for an action, and 10 or 11 for a tool.", ""]
        o += _table(["Time", "Sound (s)", "Answer (ms)", "Result", "Words", "Difference to the nearest phrase", "Loudest", "Noise", "Longest frame (ms)", "Longest frame after the answer (ms)"],
                    [[v["time"], v["sound"], v["ms"], "accepted" if v["accepted"] else "too weak" if _weak(v) else "refused", v.get("words", ""), v.get("nearest", ""), v["loudest"], v["noise"], v["frame"], v.get("after", "")] for v in voice[-40:]])
    if r["headset_frames"]:
        o += ["## Frame data of the headset", "", "The system writes one line each second. A stale frame is a picture that the headset showed again, because the next one was late.", ""]
        rows = []
        for k, name in (("fps", "Frames per second"), ("stale", "Stale frames in one second"), ("gpu_ms", "Graphics time for one frame (ms)"),
                        ("gpu", "Use of the graphics processor (0 to 1)"), ("cpu", "Use of the processor (0 to 1)"), ("temperature", "Temperature (°C)"), ("free_mb", "Free memory (MB)")):
            v = [x[k] for x in r["headset_frames"] if k in x]
            if v:
                rows.append([name, f"{min(v):g}", f"{statistics.median(v):g}", f"{max(v):g}"])
        o += _table(["Value", "Smallest", "Usual", "Largest"], rows)
    if slow := slow_periods(r):
        o += ["## Periods with a slow picture", ""] + _table(["Start", "End", "Slow seconds", "Frames per second", "Use of the graphics processor (0 to 1)", "Mode"],
                                                             [[p["start"][:14], p["end"][6:14], p["seconds"], round(p["fps"]), p["gpu"], ", ".join(p["modes"])] for p in slow[-20:]])
    if r["sessions"] and (empty := r["sessions"][-1]["empty"]):
        count = {n: sum(e["name"] == n for e in empty) for n in ("undo", "redo")}
        o += ["## Undo and redo without a step", "", f"Newest start: undo {count['undo']} times, redo {count['redo']} times. The last one: {empty[-1]['time']}.", ""]
    if stops := [x for s in r["sessions"] for x in s["stops"]]:
        o += ["## Stops in the log of the app", ""] + _table(["Time", "Length (ms)", "Open", "Last command"], [[x["time"], x["ms"], x["open"], x["after"]] for x in stops[-40:]])
    if frozen := freezes(r):
        o += ["## Stops of the picture", "", "The headset writes the line up to two seconds after the stop.", ""] + _table(["Time", "Length (ms)"], [[f["time"], f["ms"]] for f in frozen[-40:]])
    details = [d for s in r["sessions"] for d in s["details"]]
    if details:
        o += ["## Frame times with details", "", "The user set \"Show the frame times\" to on.", ""] + _table(["Time", "Data"], [[d["time"], d["text"]] for d in details[-40:]])
    if r["exits"]:
        o += ["## Ends of the app", ""] + _table(["Time", "Reason", "Status", "Memory", "Description"], [[e["time"], e["reason"], e["status"], e["memory"], e["description"]] for e in r["exits"]])
    for c in r["crashes"]:
        o += [f"## Stop of the app at {c['time']}", "", c["reason"], "", "```"] + c["stack"] + ["```", ""]
    for s in stopped(r)[-5:]:
        o += [f"## Last commands before the stop at {s['end']}", ""] + _table(["Time", "Command", "Error"], [[c["time"], c["name"], c["error"]] for c in s["commands"][-LAST:]] + ([["At the stop", s["stopped_by"], ""]] if s["stopped_by"] else []))
    own = [e for s in r["sessions"] for e in s["errors"]]
    if own:
        o += ["## Errors and warnings in the log of the app", ""] + _table(["Type", "Count", "First time", "Message", "Place"], [[e["kind"], e["count"], e["first"], e["text"], e["place"]] for e in own[-60:]])
    if r["messages"]:
        o += ["## Errors and warnings", ""] + _table(["Type", "Count", "First time", "Message", "Place"], [[m["kind"], m["count"], m["first"], m["text"], m["place"]] for m in r["messages"][:60]])
    return "\n".join(o)
