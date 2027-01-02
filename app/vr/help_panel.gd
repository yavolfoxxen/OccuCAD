# SPDX-License-Identifier: LGPL-2.1-or-later
# The help panel: controls, left-hand option and the license notice.
extends "panel.gd"

const HandPanel := preload("hand_panel.gd")

var left_handed := false
var labels := true
var in_lesson := false
var inches := false
var times := false       # The display of the frame times is on.

const CONTROLS := [
	["Trigger", "Set a point. Select. Push a key."],
	["A, hold", "Snap. Thumbstick left or right: next point."],
	["", "Thumbstick up or down: point, tangent, line, grid."],
	["", "In a pad or a pocket: stop at a flat face."],
	["A, in a sketch", "Short push: show the geometry of the model, to select it."],
	["A, in the part", "Continue, or start the last tool again."],
	["Thumbstick, in the part", "Left or right: select items behind other items."],
	["B, push", "Go back one step."],
	["B, hold", "Open the wheel. Move the hand. Release B."],
	["Thumbstick, push in", "Type the size. Complete a spline. Repeat the last sketch tool."],
	["Grip, hold", "Slow, accurate pointer."],
	["Second hand: grip", "Move and turn the model."],
	["Two grips", "Change the size of the model."],
	["Second hand: thumbstick", "Size and turn. In a sketch: lock the direction."],
	["Second hand: push in", "Lock or unlock the view."],
	["Second hand: X, Y", "Undo, redo."],
	["Second hand: flat pad", "Hides the panel while the thumb is on it."],
	["Menu, hold", "Put everything where you look, also if you lie down."],
	["Second hand: trigger", "Hold and speak a value or a command."],
]
const VOICE := [
	["", "Hold the trigger of the second hand."],
	["", "Speak after \"Speak now\". Then release the trigger."],
	["Tools", "\"line\"  \"three point circle\"  \"tangent\"  \"finish sketch\""],
	["Tool and size", "\"circle twenty\"  \"extrude ten millimeters\""],
	["In a sketch", "\"ten millimeters forty five degrees\"  \"forty by twenty\""],
	["In a tool", "\"diameter five depth twelve\"  \"thickness two\""],
	["Variables", "\"set width to forty\""],
	["Number", "Point to it and say \"twenty\". Then say \"okay\"."],
	["Number pad", "\"twelve point five\"  \"width divided by two\""],
	["Longer words", "Short words can sound the same. These are better:"],
	["", "\"make a sphere\"  \"make a hole\"  \"draw a curve\""],
	["", "\"delete selection\"  \"save file\""],
]
const ABOUT := ["OccuCAD: \u00a9 2026 the OccuCAD contributors. The license is the GNU Lesser General Public License, version 2.1 or later.",
	"This app uses Open CASCADE Technology and the planegcs solver from FreeCAD. The GNU Lesser General Public License, version 2.1, applies to these libraries. You can change these libraries and build the app again.",
	"Open CASCADE Technology: \u00a9 Open CASCADE SAS. planegcs: \u00a9 2011 Konstantinos Poulios, \u00a9 2014 Victor Titov.",
	"This app uses Godot Engine: \u00a9 2014-present Godot Engine contributors, \u00a9 2007-2014 Juan Linietsky, Ariel Manzur.",
	"This app also uses Eigen, Boost, JSON for Modern C++, Delabella, puff (zlib, © Mark Adler), earcut.hpp, the sizes of Gridfinity (© 2023 Zachary Freedman and Voidstar Lab LLC), godot-cpp, Godot OpenXR Vendors, the controller models of WebXR Input Profiles (© 2019 Amazon), the Khronos OpenXR loader with JsonCpp, AndroidX, Kotlin and libc++ from LLVM. Voice entry uses ONNX Runtime and the speech model sherpa-onnx-zipformer-small-en-2023-06-26 (Apache License 2.0), which was trained with LibriSpeech (CC BY 4.0). The guesses for unknown words use the English word vectors wiki-news-300d-1M of fastText (Mikolov and others, 2018), which we changed. Their license is CC BY-SA 3.0 (https://creativecommons.org/licenses/by-sa/3.0/), and our changed file has the same license. Sculptures use Manifold (Apache License 2.0). Point clouds use laz-perf, nanoflann, Alembic and Imath. Files from the network use libssh and libsmb2 (GNU Lesser General Public License, version 2.1), curl and Mbed TLS (Apache License 2.0). Eigen source: https://gitlab.com/libeigen/eigen",
	"Push Licenses to read all license texts."]
const LICENSES := "res://licenses"
const LINES := 24          # Lines on one page of a license.
const TOOLS := 9           # Tools on one page of the list.
const FILES := 9           # Files on one page of the list.

var wheel: Array = []      # The tools of the open mode
var mode := "Part"
var group := 0
var favorites: Array = []

## "controls", "tools", "voice", "about", "licenses", or the name of a license file.
var view := "controls"
var part := 0
var _lines := PackedStringArray()

func go(id: String) -> void:
	match id:
		"previous", "next":
			part += -1 if id == "previous" else 1
		_:
			view = id
			part = 0
			if not id in ["controls", "tools", "voice", "about", "licenses"]:
				_lines = _cut_text(FileAccess.get_file_as_string(LICENSES.path_join(id)), 100)
	show_page()

func show_page() -> void:
	visible = true
	items.clear()
	items.append({"rect": Rect2(20, 14, 185, 50), "text": {"controls": "Controls", "tools": "Tools", "voice": "Voice", "about": "About", "licenses": "Licenses"}.get(view, view.get_basename()), "size": 30, "align": 0})
	var x := 170.0
	for b: Array in [["controls", "Controls"], ["tools", "Tools"], ["voice", "Voice"], ["about", "About"], ["licenses", "Licenses"]]:
		items.append({"id": b[0], "rect": Rect2(x, 14, 112, 50), "text": b[1], "size": 23, "bg": U.C_KEY, "on": b[0] == view})
		x += 117
	items.append({"id": "close", "rect": Rect2(x + 8, 14, 124, 50), "text": "Close", "size": 23, "bg": Color("4a3340")})
	var y := 80.0
	match view:
		"controls":
			for r: Array in CONTROLS:
				items.append({"rect": Rect2(20, y, 310, 38), "text": r[0], "size": 24, "col": U.C_ACCENT, "align": 0})
				items.append({"rect": Rect2(330, y, 550, 38), "text": r[1], "size": 24, "align": 0})
				y += 40
			items.append({"id": "swap", "rect": Rect2(20, y + 10, 420, 56), "text": "Draw with the right hand" if left_handed else "Draw with the left hand", "bg": U.C_KEY})
			items.append({"id": "labels", "rect": Rect2(460, y + 10, 420, 56), "text": "Hide the button labels" if labels else "Show the button labels", "bg": U.C_KEY})
			items.append({"id": "lesson", "rect": Rect2(20, y + 76, 860, 56), "text": "Stop the lesson" if in_lesson else "Lessons: 2 to 5 minutes each", "bg": Color("4a3340") if in_lesson else Color("20734a")})
			items.append({"id": "units", "rect": Rect2(20, y + 142, 420, 56), "text": "Show sizes in millimetres" if inches else "Show sizes in inches", "bg": U.C_KEY})
			items.append({"id": "times", "rect": Rect2(460, y + 142, 420, 56), "text": "Hide the frame times" if times else "Show the frame times", "bg": U.C_KEY})
			y += 208
		"tools":
			var g := _groups()
			group = clampi(group, 0, g.size() - 1)
			var w := 860.0 / g.size()
			for i in g.size():
				items.append({"id": "group:%d" % i, "rect": Rect2(20 + i * w, y, w - 5, 50), "text": g[i][0], "size": 21, "bg": U.C_KEY, "on": i == group})
			y += 62
			var n := ceili(g[group][1].size() / float(TOOLS))
			part = clampi(part, 0, maxi(0, n - 1))
			for t: Array in g[group][1].slice(part * TOOLS, (part + 1) * TOOLS):
				items.append({"id": "tool:" + t[0], "rect": Rect2(20, y, 64, 50), "icon": Actions.icon(t[0]), "bg": Color("20734a")})
				items.append({"id": "tool:" + t[0], "rect": Rect2(90, y, 236, 50), "text": Actions.label(t[0]), "size": 23, "bg": U.C_KEY, "align": 0})
				items.append({"rect": Rect2(334, y, 420, 28), "text": Actions.hint(t[0]), "size": 19, "align": 0})
				items.append({"rect": Rect2(334, y + 27, 420, 22), "text": "Wheel: %s" % t[1], "size": 16, "col": U.C_DIM, "align": 0})
				if not t[0] in HandPanel.FIXED:   # These are always on the hand panel.
					items.append({"id": "star:" + t[0], "rect": Rect2(762, y, 118, 50), "text": "Favorite", "size": 19, "bg": U.C_KEY, "on": t[0] in favorites})
				y += 56
			items.append({"rect": Rect2(20, y, 860, 36), "text": "%s tools. Push a name to start a tool. A favorite stays on the hand panel." % mode, "size": 19, "col": U.C_DIM})
			y += 36
			if n > 1:
				y = _pages(y, n)
		"voice":
			for r: Array in VOICE:
				items.append({"rect": Rect2(20, y, 210, 40), "text": r[0], "size": 24, "col": U.C_ACCENT, "align": 0})
				items.append({"rect": Rect2(230, y, 650, 40), "text": r[1], "size": 23, "align": 0})
				y += 44
			items.append({"id": "train", "rect": Rect2(20, y + 6, 860, 56), "text": "Voice training: teach the app how you say the tools", "bg": Color("20734a")})
			y += 66
		"about":
			for t: String in ABOUT:
				for l in _cut_text(t, 76):
					items.append({"rect": Rect2(20, y, 860, 32), "text": l, "size": 23, "align": 0})
					y += 32
				y += 10
		"licenses":
			var f := files()
			part = clampi(part, 0, maxi(0, ceili(f.size() / float(FILES)) - 1))
			for n in f.slice(part * FILES, (part + 1) * FILES):
				items.append({"id": "file:" + n, "rect": Rect2(20, y, 860, 48), "text": n.get_basename(), "size": 25, "bg": U.C_KEY, "align": 0})
				y += 54
			y = _pages(80.0 + 54 * FILES, ceili(f.size() / float(FILES)))
		_:
			var n := ceili(_lines.size() / float(LINES))
			part = clampi(part, 0, maxi(0, n - 1))
			for l in _lines.slice(part * LINES, (part + 1) * LINES):
				if l != "":
					items.append({"rect": Rect2(16, y, 868, 23), "text": l, "size": 17, "align": 0})
				y += 23
			y = _pages(80.0 + 23 * LINES, n)
	setup(Vector2(900, y + 14))

## The groups of the wheel: [name, [[tool, its way on the wheel], ...]]. The tools without a group are in the first one.
func _groups() -> Array:
	var out: Array = [["Usual", []]]
	for it: Variant in wheel:
		if it is Array:
			out.append([it[0], _ways(it[2], it[0])])
		elif it != "":
			out[0][1].append([it, Actions.label(it)])
	return out

static func _ways(l: Array, way: String) -> Array:
	var out: Array = []
	for it: Variant in l:
		if it is Array:
			out.append_array(_ways(it[2], "%s > %s" % [way, it[0]]))
		elif it != "":
			out.append([it, "%s > %s" % [way, Actions.label(it)]])
	return out

func _pages(y: float, n: int) -> float:
	items.append({"id": "previous", "rect": Rect2(20, y + 8, 180, 50), "text": "Previous", "size": 24, "bg": U.C_KEY, "off": part == 0})
	items.append({"rect": Rect2(220, y + 8, 460, 50), "text": "Page %d of %d" % [part + 1, maxi(1, n)], "size": 24, "col": U.C_DIM})
	items.append({"id": "next", "rect": Rect2(700, y + 8, 180, 50), "text": "Next", "size": 24, "bg": U.C_KEY, "off": part >= n - 1})
	return y + 64

static func files() -> PackedStringArray:
	var out := PackedStringArray()
	for f in DirAccess.get_files_at(LICENSES):
		if f.ends_with(".txt"):
			out.append(f)
	return out

static func _cut_text(t: String, w: int) -> PackedStringArray:
	var out := PackedStringArray()
	for l in t.replace("\r", "").replace("\t", "    ").split("\n"):
		while l.length() > w:
			var cut := l.rfind(" ", w)
			if cut < w / 3:
				cut = w
			out.append(l.left(cut))
			l = l.substr(cut).strip_edges(true, false)
		out.append(l)
	return out
