# SPDX-License-Identifier: LGPL-2.1-or-later
# The panel on the second hand. It shows the next step, the commands that fit the selection, and "My tools": the favorites and the last used tools.
extends "panel.gd"

const FIXED := ["undo", "redo", "lock_view", "auto_snap", "solid_snap", "variables", "history", "help", "magnifier"]
const TOGGLES := {"auto_snap": "Auto snap", "solid_snap": "Solid snap"}
const MOST := 7   # Commands for the selection.
const KEY := 72.0  # Height of the row "My tools"
var _key := ""

func show_state(prompt: String, bad: bool, fits: Array[String], flags: Dictionary, marks: Array = [], mine: Array = []) -> void:
	var key := "%s %s %s %s %s %s" % [prompt, bad, fits, flags, marks, mine]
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
	for i in mine.size():   # Each tool: {id, dim, favorite}. It keeps its place.
		var m: Dictionary = mine[i]
		var each := 574.0 / MOST
		items.append({"id": m["id"], "rect": Rect2(16 + i * each, y, each - 4.7, KEY), "text": Actions.label(m["id"]), "icon": Actions.icon(m["id"]), "size": 15,
			"bg": Color("5a4a1c") if m["favorite"] else Color("26313f"), "dim": m["dim"]})
	if not mine.is_empty():
		y += KEY + 8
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

## The tool below the pointer, or "".
func pointed() -> String:
	return items[hover].get("id", "") if hover >= 0 and hover < items.size() else ""
