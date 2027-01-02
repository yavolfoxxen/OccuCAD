#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Tests of the analysis and of the report file. They read text only. They use no headset and do not simulate one.

Usage: python3 diagnostics/test_diagnostics.py
"""
import pathlib
import re
import sys
import tempfile
import unittest
import zipfile

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from occucad_diagnostics import adb, analyze, report  # noqa: E402

APP_LOG = """2027-01-01T10:00:00  Start of version 0.9.0 on Quest 2, OpenXR on
2027-01-01T10:00:03  Voice: the model is ready
2027-01-01T10:00:30  72 frames per second, 0 slow frames of 2160, longest 14 ms, 60 draw calls, 210 MB
2027-01-01T10:00:41  Solids: 2400 ms
2027-01-01T10:00:50  Voice: 900 ms for 1.5 s of sound, mode command, accepted
2027-01-01T10:01:00  48 frames per second, 400 slow frames of 1440, longest 2413 ms, 190 draw calls, 260 MB
2027-01-01T10:01:00    48 frames per second, 7 slow of 24, longest 31 ms. Interface 5.1 ms (longest 9.0), drawing 3.0 ms. Graphics processor 9.5 ms, 190 draw calls. 12 solids
2027-01-01T11:00:00  Start of version 0.9.0 on Quest 2, OpenXR off
"""
LOGCAT = """--------- beginning of main
01-01 10:00:00.100  4321  4350 I godot   : Godot Engine v4.8.stable.official
01-01 10:00:01.000  4321  4350 E godot   : SCRIPT ERROR: Invalid access to property 'x' on a null instance.
01-01 10:00:01.000  4321  4350 E godot   :    at: _process (res://vr/hand.gd:12)
01-01 10:00:02.000  4321  4350 E godot   : SCRIPT ERROR: Invalid access to property 'x' on a null instance.
01-01 10:00:02.000  4321  4350 E godot   :    at: _process (res://vr/hand.gd:12)
01-01 10:00:03.000  4321  4350 W godot   : USER WARNING: Autosave: no space
01-01 10:00:04.000  4321  4400 I VrApi   : FPS=71/72,Prd=38ms,Tear=0,Early=0,Stale=3,VSnc=1,Lat=-1,Fov=2D,CPU4/GPU=4/3,1478/490MHz,OC=FF,TA=0/E0/0,SP=N/N/N,Mem=2092MHz,Free=900MB,PLS=0,Temp=46.0C/0.0C,TW=3.10ms,App=12.50ms,GD=0.00ms,CPU&GPU=12.96ms,LCnt=1(DR72,LM0),GPU%=0.91,CPU%=0.37(W0.50)
01-01 10:00:05.000  9999  9999 I ActivityManager: Start proc 7777:com.private.other/u0a12
01-01 10:00:05.100  7777  7777 E AndroidRuntime: FATAL EXCEPTION: main
01-01 10:00:05.100  7777  7777 E AndroidRuntime: Process: com.private.other, PID: 7777
01-01 10:00:06.000  5555  5555 F DEBUG   : *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** ***
01-01 10:00:06.000  5555  5555 F DEBUG   : pid: 4321, tid: 4350, name: GLThread  >>> io.github.occucad <<<
01-01 10:00:06.000  5555  5555 F DEBUG   : signal 11 (SIGSEGV), code 1 (SEGV_MAPERR), fault addr 0x0
01-01 10:00:06.000  5555  5555 F DEBUG   :       #00 pc 0000000000123456  /data/app/lib/arm64/libvrcad.android.arm64.so (BuildId: abc)
"""
EXITS = """ACTIVITY MANAGER PROCESS EXIT INFO (dumpsys activity exit-info)
  package: io.github.occucad
    Historical Process Exit for uid=10123
        ApplicationExitInfo #0:
          timestamp=2027-01-01 10:01:20.500 pid=4321 realUid=10123 packageUid=10123 definingUid=10123 user=0
          process=io.github.occucad reason=5 (CRASH(NATIVE)) subreason=0 (UNKNOWN) status=11
          importance=100 pss=0.00 rss=1.1GB description=crash state=empty trace=null
        ApplicationExitInfo #1:
          timestamp=2026-12-31 09:00:00.000
          pid=99
          reason=10 (USER REQUESTED)
          subreason=0 (UNKNOWN)
          status=0
          description=null
          state=empty
"""
FILES = {"app-log.txt": APP_LOG, "logcat.txt": LOGCAT, "exits.txt": EXITS, "device.txt": "ro.product.model=Quest 2\nro.build.version.release=12\n"}


class Analysis(unittest.TestCase):
    def test_app_log(self):
        a, b = analyze.app_log(APP_LOG)
        self.assertEqual((a["version"], a["model"], a["openxr"], b["openxr"]), ("0.9.0", "Quest 2", "on", "off"))
        self.assertEqual([f["slow"] for f in a["frames"]], [0, 400])
        self.assertEqual((a["solids"][0]["ms"], a["voice"][0]["ms"], len(a["details"]), len(a["other"])), (2400, 900, 1, 1))

    def test_app_writes_what_we_read(self):
        """A change of these texts in the headset app must also change this app."""
        main = (HERE / "../app/main.gd").read_text(encoding="utf-8")
        voice = (HERE / "../app/voice/voice_input.gd").read_text(encoding="utf-8")
        texts = re.findall(r'(?:note\(|first := )"([^"]*%[^"]*)"', main + voice)
        filled = [t.replace("%.1f", "1.5").replace("%d", "7").replace("%s", "accepted") for t in texts]
        for pattern in (analyze.START, analyze.FRAMES, analyze.SOLIDS, analyze.VOICE):
            self.assertTrue(any(pattern.match(t) for t in filled), pattern.pattern)
        self.assertIn('note("Last command before the stop: " + ', main)
        self.assertIn(adb.FILES.replace("/files", "/files/parts"), main)

    def test_other_apps_are_removed(self):
        text = analyze.only_our_app(LOGCAT)
        self.assertNotIn("com.private.other", text)
        self.assertIn("libvrcad", text)
        self.assertIn("VrApi", text)
        text = analyze.only_our_crashes("Drop box\n" + "=" * 40 + "\nProcess: io.github.occucad\n" + "=" * 40 + "\nProcess: com.private.other\n")
        self.assertIn("occucad", text)
        self.assertNotIn("private", text)

    def test_messages(self):
        m = analyze.messages(analyze.logcat(LOGCAT))
        self.assertEqual([(x["kind"], x["count"]) for x in m], [("SCRIPT ERROR", 2), ("WARNING", 1)])
        self.assertEqual(m[0]["place"], "_process (res://vr/hand.gd:12)")

    def test_headset_frames(self):
        f, = analyze.vrapi(analyze.logcat(LOGCAT))
        self.assertEqual((f["fps"], f["rate"], f["stale"], f["gpu_ms"], f["gpu"], f["cpu"], f["temperature"], f["free_mb"]), (71, 72, 3, 12.5, 0.91, 0.37, 46, 900))

    def test_first_real_report(self):
        """Lines as in the first report from a headset (Quest 2, Android 14, 2027-01-01)."""
        line = "01-01 06:5%d:00.000 %5d 21525 I VrApi   : FPS=%d/72,Prd=24ms,Stale=0,App=%sms,LCnt=%d(DR72,LM0),GPU%%=0.17\n"
        log = "01-01 06:45:28.991  1528  1565 I ActivityManager: Start proc 20695:io.github.occucad/u0a80 for next-top-activity\n"
        record = line % (1, 20695, 12, "2635249221632.00", 0) + line % (2, 20695, 72, "0.93", 1) + line % (3, 3014, 67, "2.00", 1)
        files = report.prepare({"logcat.txt": log, "recording.txt": record, "memory.txt": "           TOTAL PSS:   434060            TOTAL RSS:   590412"})
        self.assertNotIn(" 3014 ", files["recording.txt"])
        r = analyze.examine(files)
        self.assertEqual([(f["fps"], f["gpu_ms"]) for f in r["headset_frames"]], [(72, 0.93)])
        self.assertEqual(r["memory_mb"], 424)
        s, = analyze.app_log("2027-01-01T06:45:30  Start of version 0.12.0 on Quest 2, OpenXR on\n2027-01-01T06:46:04  70 frames per second, 21 slow frames of 2109, longest 120 ms, 3 draw calls, 0 MB\n"
                             "2027-01-01T06:46:05  Voice: 1 ms for 0.1 s of sound, mode command, refused\n2027-01-01T06:46:09  Voice: 120 ms for 2.1 s of sound, mode command, refused\n")
        self.assertEqual((analyze._longest(s), analyze._voice(s)), ("120 or more", 120))

    def test_time_of_the_start(self):
        text = ("2027-01-01T10:00:00  Start of version 0.13.0 on Quest 2, OpenXR on\n"
                "2027-01-01T10:00:03  Time of the start: engine and OpenXR 130 ms, last part 3 ms, voice 10 ms, load the interface 2143 ms, add the interface 2 ms, prepare the interface 10 ms, first pictures 29 ms\n"
                "2027-01-01T10:00:30  70 frames per second, 9 slow frames of 2100, longest 900 ms, 60 draw calls, 420 MB\n"
                "2027-01-01T10:01:00  70 frames per second, 9 slow frames of 2100, longest 1200 ms, 60 draw calls, 430 MB\n")
        s, = analyze.app_log(text)
        self.assertEqual([(x["step"], x["ms"]) for x in s["loading"]], [("engine and OpenXR", 130), ("last part", 3), ("voice", 10), ("load the interface", 2143),
                                                                         ("add the interface", 2), ("prepare the interface", 10), ("first pictures", 29)])
        self.assertEqual(analyze._longest(s), 1200)
        r = analyze.examine({"app-log.txt": text})
        self.assertIn("2027-01-01 10:00:00: the start needed 2.3 s. The slowest step: load the interface, 2.1 s.", r["problems"])
        self.assertIn("The picture stopped for more than 0.3 s. Number of periods of 30 s with such a stop: 1. The longest: 1.2 s, before 2027-01-01 10:01:00.", r["problems"])
        self.assertIn("| 2327 |", analyze.summary(r))

    def test_voice_level(self):
        text = ("2027-01-01T10:00:00  Voice: the microphone is on after 95 ms\n2027-01-01T10:00:02  Voice: the microphone is off after 20 ms\n"
                "2027-01-01T10:00:02  Voice: 120 ms for 1.6 s of sound, mode command, accepted\n2027-01-01T10:00:02  Voice: loudest 0.0312, noise 0.0011, longest frame 14 ms\n"
                "2027-01-01T10:00:09  Voice: 5 ms for 1.8 s of sound, mode command, refused\n2027-01-01T10:00:09  Voice: loudest 0.0020, noise 0.0011, longest frame 15 ms\n"
                "2027-01-01T10:00:09  Voice: refused with 0 words\n2027-01-01T10:00:09  Voice: the nearest phrase had a difference of 4.2\n2027-01-01T10:00:10  Voice: a frame of 80 ms after the answer\n2027-01-01T10:00:10  Voice: a frame of 40 ms after the answer\n")
        s, = analyze.app_log(text)
        self.assertEqual([(m["on"], m["ms"]) for m in s["microphone"]], [(True, 95), (False, 20)])
        self.assertEqual([(v["loudest"], v["noise"], v["frame"], analyze._weak(v)) for v in s["voice"]], [(0.0312, 0.0011, 14, False), (0.002, 0.0011, 15, True)])
        self.assertEqual(s["other"], [])
        self.assertEqual([(v.get("words"), v.get("after")) for v in s["voice"]], [(None, None), (0, 80)])
        out = analyze.summary(analyze.examine({"app-log.txt": text}))
        self.assertIn("too weak: 1 of 2", out)
        self.assertIn("| too weak | 0 | 4.2 |", out)
        self.assertIn("The limit is 3", out)
        self.assertIn("usually 95 ms", out)

    def test_second_real_report(self):
        """Lines as in the second report (0.13.0-test1)."""
        line = "01-01 07:05:%02d.000 22323 21525 I VrApi   : FPS=%d/72,Prd=24ms,Tear=0,Early=0,Stale=%d,Stale2/5/10/max=%s,App=%sms,LCnt=1(DR72,LM0)\n"
        r = analyze.examine({"logcat.txt": line % (3, 1, 0, "0/0/0/0", "158186.52") + line % (21, 45, 47, "0/0/1/110", "2.95") + line % (24, 72, 4, "2/0/0/4", "4.10"),
                             "exits.txt": "ApplicationExitInfo #0:\n timestamp=2027-01-01 06:59:26.393 pid=1\n reason=16 (PACKAGE UPDATED) status=0\n"})
        self.assertEqual(["gpu_ms" in f for f in r["headset_frames"]], [False, True, True])
        self.assertEqual(analyze.freezes(r), [{"time": "01-01 07:05:21.000", "ms": 1528}])
        self.assertEqual(r["problems"], ["Stops of the picture of 139 ms or more: 1. The longest: 1.5 s at 01-01 07:05:21.000."])
        self.assertEqual(r["exits"][0]["reason"], "An update closed the app")

    def test_third_real_report(self):
        """Lines as in the third report (0.16.0): a long time with few pictures, and an app that Android removed in the background."""
        line = "01-01 13:53:%02d.000 28272 21525 I VrApi   : FPS=%d/72,Stale=%d,Stale2/5/10/max=0/0/0/%d,App=1.18ms,LCnt=1(DR72,LM0),GPU%%=%s\n"
        log = "".join(line % (n, 7, 72, 0, "1.00") for n in range(20, 50)) + line % (50, 38, 40, 7747, "0.36") + line % (51, 72, 0, 0, "0.20") + line % (52, 50, 20, 12, "0.20")
        text = "2027-01-01T13:46:35  Start of version 0.16.0 on Quest 2, OpenXR on\n2027-01-01T13:47:09  Command: save\n2027-01-01T13:47:09  Pause\n"
        later = "2027-01-01T13:47:50  Start of version 0.16.0 on Quest 2, OpenXR on\n2027-01-01T13:48:07  Mode clay: start\n2027-01-01T13:54:54  Mode clay: end\n"
        ends = "ApplicationExitInfo #0:\n timestamp=2027-01-01 13:47:10.057 pid=1\n reason=2 (SIGNALED) status=9 procState=19\n"
        r = analyze.examine({"logcat.txt": log, "app-log.txt": text + later, "exits.txt": ends})
        self.assertEqual(analyze.freezes(r), [{"time": "01-01 13:53:52.000", "ms": 167}])
        self.assertEqual(r["problems"], ["The picture was slow for 31 s. The longest period: 31 s from 01-01 13:53:20, usually 7 frames per second, mode clay. The graphics processor had too much work.",
                                         "Stops of the picture of 139 ms or more: 1. The longest: 0.2 s at 01-01 13:53:52.000."])
        self.assertIn("## Periods with a slow picture", analyze.summary(r))
        r = analyze.examine({"app-log.txt": text.replace("Pause", "Command: undo") + later, "exits.txt": ends})
        self.assertIn("A signal of the system", r["problems"][0])

    def test_only_the_newest_version(self):
        start = "%sT10:00:00  Start of version %s on Quest 2, OpenXR on\n"
        line = "%s 10:00:05.000 1 2 I VrApi   : FPS=70/72,Stale=20,Stale2/5/10/max=0/0/0/20,App=1.18ms,LCnt=1(DR72,LM0)\n"
        error = "%s 10:00:06.000 1 2 E godot   : ERROR: Something\n"
        both = lambda new: analyze.examine({"app-log.txt": start % ("2026-12-31", "1.1.0") + start % ("2027-01-01", new), "logcat.txt": line % "12-31" + error % "12-31"})
        r = both("1.2.0")
        self.assertEqual((r["problems"], len(r["headset_frames"])), ([], 1))
        self.assertIn("Only for the newest version, 1.2.0", analyze.summary(r))
        self.assertEqual(len(both("1.1.0")["problems"]), 2)
        text = start % ("2026-12-30", "1.1.0") + start % ("2026-12-31", "1.2.0")
        r = analyze.examine({"app-log.txt": text, "logcat.txt": line % "12-30" + error % "12-30" + line % "01-01" + error % "01-01"})
        self.assertEqual(len(r["problems"]), 2)   # An error that comes again stays in the list.

    def test_modes(self):
        text = ("2027-01-01T10:00:00  Mode clay: start\n2027-01-01T10:00:00  Command: clay.ball\n2027-01-01T10:00:01  Clay: ball 90 ms\n"
                "2027-01-01T10:00:02  Start of mode clay: longest frame 1500 ms\n2027-01-01T10:05:00  Mode clay: end\n2027-01-01T10:06:00  Mode mesh: start\n")
        r = analyze.examine({"app-log.txt": text})
        self.assertEqual([(m["mode"], m["end"][11:], m["ms"]) for m in r["sessions"][0]["modes"]], [("clay", "10:05:00", 1500), ("mesh", "", None)])
        self.assertEqual(r["sessions"][0]["commands"][0]["name"], "clay.ball")
        self.assertIn("The start of the mode clay stopped the picture for 1.5 s at 2027-01-01 10:00:00.", r["problems"])
        self.assertIn("| clay | 2027-01-01 10:00:00 | 10:05:00 | 1500 |  |", analyze.summary(r))

    def test_stop_of_the_picture(self):
        text = "2027-01-01T10:00:00  Command: sketch.close\n2027-01-01T10:00:03  The picture stopped for 1329 ms. Open: part, button texts\n"
        out = analyze.summary(analyze.examine({"app-log.txt": text}))
        self.assertIn("| 2027-01-01 10:00:03 | 1329 | part, button texts | sketch.close |", out)

    def test_nothing_to_undo(self):
        text = "".join(f"2027-01-01T10:00:0{n}  There is nothing to {w}\n" for n, w in enumerate(("redo", "undo", "redo")))
        r = analyze.examine({"app-log.txt": text})
        self.assertEqual(r["sessions"][0]["other"], [])
        self.assertIn("undo 1 times, redo 2 times. The last one: 2027-01-01 10:00:02.", analyze.summary(r))

    def test_clay_triangles(self):
        text = ("2027-01-01T10:00:00  Mode clay: start\n2027-01-01T10:00:03  Start of mode clay: longest frame 159 ms, 1.4 s after the start\n"
                "2027-01-01T10:00:09  Clay: 588588 triangles with a step of 0.40 mm, 245496 triangles in the view\n"
                "2027-01-01T10:00:12  Clay: 11 frames per second with 245496 triangles in the view. New limit: 147297\n"
                "2027-01-01T10:00:14  Clay: none, 0 triangles in the view\n2027-01-01T10:00:15  Clay: stroke.end 130 ms\n"
                "2027-01-01T10:00:20  Clay: 100 triangles with a step of 1.00 mm, 50 triangles with a step of 0.50 mm, 150 triangles in the view\n")
        r = analyze.examine({"app-log.txt": text})
        s, = r["sessions"]
        self.assertEqual([(c["triangles"], c["step"], c["shown"]) for c in s["clay"]], [(588588, 0.4, 245496), (0, 0, 0), (150, 0.5, 150)])
        self.assertEqual([(x["fps"], x["limit"]) for x in s["limits"]], [(11, 147297)])
        out = analyze.summary(r)
        self.assertIn("| clay | 2027-01-01 10:00:00 |  | 159 | 1.4 |", out)
        self.assertIn("Largest number: 588588. Largest number in the view: 245496.", out)
        out = analyze.summary(analyze.examine({"app-log.txt": "2027-01-01T09:00:00  Start of version 0.1.0 on Quest 2, OpenXR on\n" + text + "2027-01-01T10:00:30  Clay: stroke.end 19698 ms\n2027-01-01T10:00:31  Clay: coarser 900 ms\n"}))
        self.assertIn("| 0.1.0 | stroke.end | 2 | 19698 | 2027-01-01 10:00:30 |", out)
        self.assertIn("| 0.1.0 | coarser | 1 | 900 |", out)
        source = HERE / "../app/sculpt/clay_display.gd"
        if source.exists():   # It comes with pull request 460.
            self.assertIn('"Clay: %s, %d triangles in the view"', source.read_text(encoding="utf-8"))

    def test_crash_and_exit(self):
        c, = analyze.crashes(analyze.logcat(analyze.only_our_app(LOGCAT)))
        self.assertIn("SIGSEGV", c["reason"])
        self.assertEqual(len(c["stack"]), 1)
        a, b = analyze.exits(EXITS)
        self.assertEqual((a["code"], a["bad"], a["description"], a["memory"], a["status"]), (5, True, "crash", "1.1GB", "11"))
        self.assertEqual((b["code"], b["bad"], b["description"]), (10, False, ""))

    def test_problems(self):
        text = "\n".join(analyze.examine(FILES)["problems"])
        for words in ("Crash in native code", "error messages: 1.", "11.1 % of the frames", "2.4 s", "46 °C", "OpenXR was off"):
            self.assertIn(words, text)
        self.assertEqual(analyze.examine({})["problems"], [])
        self.assertIn("no data", analyze.summary(analyze.examine({})))


class Report(unittest.TestCase):
    def test_private_data(self):
        text = report.redact("1WMHH000 a.b@mail.example.com 192.168.1.20 10.0.0.7 aa:bb:cc:dd:ee:ff OpenXR 1.1.0 10.0.1", "1WMHH000")
        self.assertEqual(text, "[serial number] [email] [address] [address] [address] OpenXR 1.1.0 10.0.1")

    def test_write_and_read(self):
        with tempfile.TemporaryDirectory() as d:
            d = pathlib.Path(d)
            (d / "parts").mkdir()
            (d / "parts/a.vrcad").write_text("{}")
            files = report.prepare(FILES)
            path, text = report.write(files, [("memory.txt", "no answer")], d, d / "parts")
            again, _ = report.write(files, [], d)
            self.assertNotEqual(path, again)
            self.assertEqual(report.read(path), text)
            with zipfile.ZipFile(path) as z:
                self.assertTrue({"summary.md", "summary.json", "raw/logcat.txt", "parts/a.vrcad"} <= set(z.namelist()))
            (d / "log.txt").write_text(APP_LOG)
            self.assertIn("2.4 s", report.read(d / "log.txt"))
            (d / "bad.txt").write_text("hello")
            with self.assertRaises(adb.Error):
                report.read(d / "bad.txt")


class Connection(unittest.TestCase):
    def test_devices(self):
        found = adb.parse_devices("List of devices attached\nAB12  device usb:1-1 product:x model:Pixel_8 device:y\n"
                                  "CD34  device usb:1-2 model:Quest_2 device:hollywood\nEF56  unauthorized usb:1-3\n"
                                  "GH78  no permissions (user in plugdev group; are your udev rules wrong?); see [http://x]\n")
        self.assertEqual([d["state"] for d in found], ["device", "device", "unauthorized", "no permissions"])
        self.assertEqual(adb.choose(found)[0]["serial"], "CD34")
        self.assertIn("Allow USB debugging", adb.choose(found[2:3])[1])
        self.assertIn("udev", adb.choose(found[3:])[1])
        self.assertIsNone(adb.choose([])[0])

    def test_continue_after_a_break(self):
        a, b, c = "01-01 10:00:00.100 a", "01-01 10:00:00.100 b", "01-01 10:00:00.200 c"
        j = adb.Join()
        self.assertEqual([j.is_new(x) for x in ("--------- beginning of main", a, b)], [False, True, True])
        j.again()
        self.assertEqual([j.is_new(x) for x in (a, b, c)], [False, False, True])
        self.assertEqual(j.time, "01-01 10:00:00.200")

    def test_controllers(self):
        start = "2027-01-01T10:00:00  Start of version %s on Quest 2, OpenXR on\n"
        line = "2027-01-01T10:00:0%d  Controllers: %s. Left: %s. Right: %s\n"
        touch, blind, hand, lost = ('type "%s", positions "%s"' % x for x in (("touch_controller", "default aim grip"), ("touch_controller", ""), ("hand_interaction_ext", "default"), ("none", "")))
        none = "no controller"
        say = lambda text: analyze.controllers(analyze.app_log(text))
        s, = analyze.app_log(start % "0.14.0" + line % (5, "found", touch, none))
        self.assertEqual(s["controllers"], [{"time": "2027-01-01 10:00:05", "found": True, "left": {"on": True, "type": "touch_controller", "positions": ["default", "aim", "grip"]},
                                             "right": {"on": False, "type": "", "positions": []}}])
        for left, words in ((touch, "error in the app"), (blind, "sufficient light"), (hand, "followed the hands"), (none, "batteries"), (lost, "batteries")):
            text = start % "0.14.0" + line % (5, "no position", left, none)
            self.assertIn(words, say(text))
            self.assertEqual(say(text + line % (9, "found", touch, touch)), "")
        out = analyze.summary(analyze.examine({"app-log.txt": text}))
        self.assertIn("got no position of a controller", out)
        self.assertIn("## Controllers", out)
        self.assertIn("no touch in the log", out)
        out = analyze.summary(analyze.examine({"app-log.txt": text + "2027-01-01T10:00:20  Thumb pad: first touch, left hand\n"}))
        self.assertIn("left hand touched at 10:00:20", out)
        self.assertNotIn("Buttons touched", out)
        out = analyze.summary(analyze.examine({"app-log.txt": text + "".join(f"2027-01-01T10:00:21  Button: first touch without a push, {b}\n" for b in ("left trigger", "left high"))}))
        self.assertIn("| left | trigger, B or Y | thumbstick, A or X |", out)
        self.assertIn("| right |  | trigger, thumbstick, A or X, B or Y |", out)
        self.assertIn("Install a later version", say(start % "0.12.0"))
        self.assertEqual(say(start % "0.13.0"), "")
        source = HERE / "../app/vr/controller_check.gd"
        if source.exists():   # It comes with pull request 377.
            self.assertIn('"Controllers: %s. Left: %s. Right: %s" % ["found" if valid else "no position"', source.read_text(encoding="utf-8"))

    def test_trigger(self):
        text = "2027-01-01T10:00:00  Start of version 0.15.0 on Quest 2, OpenXR on\n"
        self.assertNotIn("pull of the trigger", analyze.summary(analyze.examine({"app-log.txt": text})))
        text += "".join(f"2027-01-01T10:00:0{n}  Trigger movement: {a} mm in the sketch, {b} mm in the headset\n" for n, a, b in ((1, "0.50", "1.00"), (2, "2.00", "4.00"), (3, "5.00", "10.00")))
        out = analyze.summary(analyze.examine({"app-log.txt": text}))
        self.assertIn("| 0.15.0 | 3 | In the sketch | 2.0 | 5.0 | 1 |", out)
        self.assertIn("| 0.15.0 | 3 | In the headset | 4.0 | 10.0 | 2 |", out)
        source = HERE / "../app/vr/sketch_editor.gd"
        if source.exists():
            self.assertIn('"Trigger movement: %.2f mm in the sketch, %.2f mm in the headset"', source.read_text(encoding="utf-8"))

    def test_commands_and_errors(self):
        text = """2027-01-01T10:00:00  Start of version 0.10.0 on Quest 2, OpenXR on
2027-01-01T10:00:02  Command: feature.add
2027-01-01T10:00:03  Command error: feature.edit: This fillet is too large
2027-01-01T10:00:04  SCRIPT ERROR: Invalid access (res://vr/hand.gd:12 in _process)
2027-01-01T10:00:05  SCRIPT ERROR, 10 times: Invalid access (res://vr/hand.gd:12 in _process)
2027-01-01T10:00:06  Command: import
2027-01-01T11:00:00  Start of version 0.10.0 on Quest 2, OpenXR on
2027-01-01T11:00:02  Command: undo
2027-01-01T11:00:03  Pause
2027-01-01T11:00:03  Command: save
2027-01-01T12:00:00  Start of version 0.10.0 on Quest 2, OpenXR on
"""
        s = analyze.app_log(text)
        self.assertEqual([x["closed"] for x in s], [False, True, False])
        self.assertEqual(s[0]["errors"], [{"kind": "SCRIPT ERROR", "text": "Invalid access", "place": "res://vr/hand.gd:12 in _process", "count": 10,
                                           "first": "2027-01-01 10:00:04", "last": "2027-01-01 10:00:05"}])
        r = analyze.examine({"app-log.txt": text})
        self.assertEqual(len([p for p in r["problems"] if "without a pause" in p and '"import"' in p]), 1)
        out = analyze.summary(r)
        self.assertIn("This fillet is too large", out)
        # From 0.10.0, the next start writes the exact last command of the session before it.
        mark = text.replace("2027-01-01T11:00:02", "2027-01-01T11:00:00  Last command before the stop: sketch.drag\n2027-01-01T11:00:02")
        r = analyze.examine({"app-log.txt": mark})
        self.assertEqual([x["stopped_by"] for x in r["sessions"]], ["sketch.drag", "", ""])
        self.assertEqual([p for p in r["problems"] if "without a pause" in p], ["2027-01-01 10:00:06: the app stopped without a pause. The last command was \"sketch.drag\"."])
        self.assertIn("| At the stop | sketch.drag |", analyze.summary(r))
        # The report comes directly after the stop, and nobody started the app again.
        one = text[:text.index("2027-01-01T11")]
        count = lambda **more: len(analyze.stopped(analyze.examine({"app-log.txt": one, **{k + ".txt": v for k, v in more.items()}})))
        self.assertEqual(count(memory="Applications Memory Usage (in Kilobytes):"), 0)
        self.assertEqual(count(memory="No process found for: io.github.occucad"), 1)
        end = "ApplicationExitInfo #0:\n timestamp=2027-01-01 10:00:07.000 pid=1\n reason=%s\n"
        self.assertEqual((count(exits=end % "5 (CRASH)"), count(exits=end % "10 (USER REQUESTED)")), (1, 0))
        self.assertIn("hand.gd:12", out)


if __name__ == "__main__":
    unittest.main()
