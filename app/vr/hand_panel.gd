# SPDX-License-Identifier: LGPL-2.1-or-later
# The panel on the second hand. It shows the next step and the commands that fit the selection.
extends "panel.gd"

const FIXED := ["undo", "redo", "lock_view", "auto_snap", "solid_snap", "variables", "history", "help", "magnifier"]
const MOST := 7   # Commands for the selection.
var _key := ""

func show_state(prompt: String, bad: bool, fits: Array[String], flags: Dictionary, marks: Array = []) -> void:
	var key := "%s %s %s %s %s" % [prompt, bad, fits, flags, marks]
	if key == _key:
		return
	_key = key
	items.clear()
	items.append({"rect": Rect2(16, 10, 568, 96), "text": "", "bg": Color("0c1118")})
	var lines := _wrap(prompt, 548.0, 25)
	for i in mini(lines.size(), 3):
		items.append({"rect": Rect2(18, 12 + i * 31 + (16 if lines.size() == 2 else 31 if lines.size() == 1 else 0), 564, 30), "text": lines[i], "size": 25, "col": U.C_BAD if bad else U.C_TEXT, "align": 0})
	var y := 114.0
	var wide := 570.0 / clampi(fits.size(), 6, MOST)
	for i in mini(fits.size(), MOST):
		items.append({"id": fits[i], "rect": Rect2(16 + i * wide, y, wide - 4, 84), "text": Actions.label(fits[i]), "icon": Actions.icon(fits[i]), "size": 17, "bg": Color("20734a")})
	if fits.is_empty() and flags.has("alert"):
		items.append({"id": "history", "rect": Rect2(16, y, 568, 84), "text": flags["alert"], "size": 24, "col": U.C_BAD, "bg": Color("4a3340")})
	elif fits.is_empty() and flags.has("note") and not flags.get("fact", false):
		items.append({"id": "history", "rect": Rect2(16, y, 568, 84), "text": flags["note"], "size": 24, "bg": Color("6b4a10")})
	elif fits.is_empty():
		items.append({"rect": Rect2(16, y, 568, 84), "text": flags.get("hint", ""), "size": 24, "col": U.C_TEXT if flags.get("fact", false) else U.C_DIM})
	y += 92
	var w := 574.0 / FIXED.size()
	for i in FIXED.size():
		var id: String = FIXED[i]
		var it := {"id": id, "rect": Rect2(16 + i * w, y, w - 4.7, 84), "size": 15, "bg": U.C_KEY, "on": flags.get(id, false), "off": flags.get("no_" + id, false)}
		if id == "auto_snap":
			it["text"] = "Auto snap"
			it["icon"] = Actions.LIST["coincident"]["icon"]
		elif id == "solid_snap":
			it["text"] = "Solid snap"
			it["icon"] = Actions.LIST["project"]["icon"]
		else:
			it["text"] = Actions.label(id)
			it["icon"] = Actions.LIST[id]["icon"]
		items.append(it)
	for it in items:
		it["mark"] = it.get("id", "") in marks
	setup(Vector2(600, y + 98))

func _wrap(t: String, w: float, fs: int) -> PackedStringArray:
	var out := PackedStringArray()
	var l := ""
	for k in t.split(" ", false):
		var n := k if l == "" else l + " " + k
		if ThemeDB.fallback_font.get_string_size(n, HORIZONTAL_ALIGNMENT_LEFT, -1, fs).x > w and l != "":
			out.append(l)
			l = k
		else:
			l = n
	out.append(l)
	return out
