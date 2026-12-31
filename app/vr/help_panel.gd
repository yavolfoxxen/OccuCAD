# SPDX-License-Identifier: LGPL-2.1-or-later
# The help panel: controls, left-hand option and the license notice.
extends "panel.gd"

var page := 0
var left_handed := false

const CONTROLS := [
	["Trigger", "Set a point. Select. Push a key."],
	["A, hold", "Snap. Thumbstick left or right: next point."],
	["", "Thumbstick up or down: point, tangent, line, grid."],
	["B, push", "Go back one step."],
	["B, hold", "Open the wheel. Move the hand. Release B."],
	["Thumbstick, push in", "Type the size. Complete a spline."],
	["Grip, hold", "Slow, accurate pointer."],
	["Second hand: grip", "Move and turn the model."],
	["Two grips", "Change the size of the model."],
	["Second hand: thumbstick", "Change the size, or turn the model."],
	["Second hand: push in", "Lock or unlock the view."],
	["Second hand: X, Y", "Undo, redo."],
	["Second hand: trigger", "Hold and speak a value or a command."],
]
const ABOUT := ["This app uses Open CASCADE Technology and the planegcs solver from FreeCAD.",
	"The GNU Lesser General Public License, version 2.1, applies to these libraries.",
	"You can change these libraries and build the app again.", "",
	"Open CASCADE Technology: (c) Open CASCADE SAS.",
	"planegcs: (c) 2011 Konstantinos Poulios, (c) 2014 Victor Titov.", "",
	"This app uses Godot Engine: (c) 2014-present Godot Engine contributors,",
	"(c) 2007-2014 Juan Linietsky, Ariel Manzur.", "",
	"This app also uses Eigen, Boost, JSON for Modern C++, Delabella, godot-cpp,",
	"Godot OpenXR Vendors, the Khronos OpenXR loader and AndroidX.",
	"Eigen source: https://gitlab.com/libeigen/eigen"]

func show_page(p: int) -> void:
	page = p
	visible = true
	items.clear()
	items.append({"rect": Rect2(24, 14, 400, 50), "text": "Controls" if p == 0 else "About", "size": 32, "align": 0})
	items.append({"id": "about", "rect": Rect2(560, 14, 160, 50), "text": "About" if p == 0 else "Controls", "bg": U.C_KEY})
	items.append({"id": "close", "rect": Rect2(730, 14, 150, 50), "text": "Close", "bg": Color("4a3340")})
	var y := 80.0
	if p == 0:
		for r: Array in CONTROLS:
			items.append({"rect": Rect2(20, y, 310, 38), "text": r[0], "size": 24, "col": U.C_ACCENT, "align": 0})
			items.append({"rect": Rect2(330, y, 550, 38), "text": r[1], "size": 24, "align": 0})
			y += 40
		items.append({"id": "swap", "rect": Rect2(20, y + 10, 420, 56), "text": "Draw with the right hand" if left_handed else "Draw with the left hand", "bg": U.C_KEY})
		y += 76
	else:
		for t: String in ABOUT:
			items.append({"rect": Rect2(20, y, 860, 34), "text": t, "size": 23, "align": 0})
			y += 36
	setup(Vector2(900, y + 14))
