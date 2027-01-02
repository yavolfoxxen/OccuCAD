# SPDX-License-Identifier: LGPL-2.1-or-later
# The history: the features of the part in their sequence, the place for new features, and the rows of the scan and the sculptures.
extends RefCounted

const U := preload("util.gd")
const SculptEditor := preload("res://sculpt/sculpt_editor.gd")
const FeatureTable := preload("feature_table.gd")
const Actions := preload("actions.gd")

const MARK := Color("6b4a10")   # Buttons of the marker in the history.

const BUTTONS := ["fname", "sizes", "history", "edit", "hide", "kill", "mark_up", "mark_down", "mark_here", "mark_end",
	"up", "down", "final_part", "find", "find_bad", "find_all"]

var ui: Node3D
var find := ""             # Only the features with this text in the name or the type
var only_bad := false      # Only the features with an error
var _kill := 0             # Feature of the last Delete button.

## True if the list shows this feature.
func fits(f: Dictionary) -> bool:
	if only_bad and str(f.get("error", "")) == "":
		return false
	var type := str(f.get("type", ""))
	return find == "" or ("%s %s %s" % [f.get("name", ""), type, Actions.label(type)]).to_lower().contains(find.to_lower())

## The features: [title, rows, the buttons at the bottom]
func history_rows() -> Array:
	var rows: Array = []
	var foot: Array = []
	var title := ""
	title = "History"
	# The row of the selected face or edge has a different color.
	var chosen: int = ui.part.selected_feature() if ui.part.has_method("selected_feature") else ui.part.handle.feature
	var all: Array = ui.state.get("features", [])
	var mark := int(ui.state.get("marker", 0))
	var later := false
	var linked := str(ui.links._linked().get("file", ""))
	if not ui.scan.active and (ui.scan.loaded() or linked != ""):
		rows.append([{"text": "Scan: " + (ui.scan.file.get_file() if ui.scan.loaded() else linked), "w": 0.46}, {"id": "scan_edit", "text": "Edit", "w": 0.15, "off": ui.active != 0 or not ui.scan.loaded()},
			{"id": "scan_show", "text": "Hide" if ui.scan.shown else "Show", "w": 0.16, "align": 1, "off": not ui.scan.loaded()},
			{"id": "scan_drop", "text": "Remove", "w": 0.23, "align": 1, "bg": Color("4a3340"), "off": linked == ""}])
	for c: Dictionary in ui.state.get("sculptures", []):
		var i := str(int(c["id"]))
		rows.append([{"id": "clay_name:" + i, "text": c["name"], "w": 0.34, "col": U.C_DIM if c["hidden"] else U.C_TEXT}, {"id": "clay_edit:" + i, "text": "Edit", "w": 0.12, "off": ui.active != 0 or ui.clay.active or not SculptEditor.available()},
			{"id": "clay_how:" + i, "text": SculptEditor.HOW[c["how"]], "w": 0.2, "align": 1}, {"id": "clay_hide:" + i, "text": "Show" if c["hidden"] else "Hide", "w": 0.16, "align": 1}, {"id": "clay_kill:" + i, "text": "Delete", "w": 0.18, "align": 1, "bg": Color("4a3340")}])
	if not ui.clay.listed().is_empty():
		foot = [{"id": "final_part", "text": "Show the final part", "w": 0.6, "align": 1, "bg": Color("20734a"), "off": ui.active != 0 or ui.clay.working}]
	var some := find != "" or only_bad
	if some:
		var text := " and ".join((["\"%s\"" % find] if find != "" else []) + (["with an error"] if only_bad else []))
		rows = [[{"text": "%d of %d: %s" % [all.filter(fits).size(), all.size(), text], "w": 0.7, "col": U.C_ACCENT}, {"id": "find_all", "text": "Show all", "w": 0.3, "align": 1, "bg": MARK}]]
	elif all.size() > 1:
		var bad := all.filter(func(f: Dictionary) -> bool: return str(f.get("error", "")) != "").size()
		foot.append({"id": "find", "text": "Find", "w": 0.2, "align": 1, "bg": U.C_KEY})
		if bad > 0:
			foot.append({"id": "find_bad", "text": "1 error" if bad == 1 else "%d errors" % bad, "w": 0.2, "align": 1, "bg": Color("4a3340")})
	for f: Dictionary in all:
		if some and not fits(f):
			later = later or int(f["id"]) == mark
			continue
		var i := str(int(f["id"]))
		var sizes := FeatureTable._feature_sizes(f)
		var text := "" if f.get("type") == "import" else ", ".join(sizes.map(func(s: String) -> String: return FeatureTable._size_text(f, s, ui)))
		var sk: bool = f.get("type") == "sketch"
		var err := str(f.get("error", "")) != ""
		var hide: bool = f.get("suppressed", false) or f.get("hidden", false)
		var dim := U.C_TEXT if not (hide or later) else U.C_DIM
		# A sketch at a distance has two buttons: open the sketch, and change the distance.
		var main_cells: Array = [{"id": ("edit:" if sk else "sizes:") + i, "text": "Edit" if sk or text == "" else text, "w": 0.2}]
		if sk and text != "":
			main_cells = [{"id": "edit:" + i, "text": "Edit", "w": 0.1}, {"id": "sizes:" + i, "text": text, "w": 0.1}]
		elif sk:
			main_cells = [{"id": "edit:" + i, "text": "Edit", "w": 0.1}, {"id": "sizes:" + i, "text": "Plane", "w": 0.1}]
		elif f.get("type") == "mesh":
			main_cells = [{"id": "mesh_edit:" + i, "text": "Edit", "w": 0.1, "off": ui.active != 0 or later or hide}, {"id": "sizes:" + i, "text": "Sizes", "w": 0.1}]
		if sk and later:   # The core opens only the sketches before the marker.
			main_cells[0]["off"] = true
		rows.append([{"id": "fname:" + i, "text": str(f.get("name", f.get("type", ""))), "w": 0.34, "bg": U.C_ON if int(f["id"]) == chosen else U.C_KEY, "col": U.C_TEXT if int(f["id"]) == chosen else U.C_BAD if err and not later else dim}] + main_cells + [
			{"id": "up:" + i, "text": "Up", "w": 0.08, "align": 1}, {"id": "down:" + i, "text": "Down", "w": 0.11, "align": 1},
			{"id": "hide:" + i, "text": "Show" if hide else "Hide", "w": 0.12, "align": 1},
			{"id": "kill:" + i, "text": "Delete", "w": 0.15, "bg": Color("4a3340"), "align": 1}])
		if int(f["id"]) == mark or (mark == 0 and f == all[-1]):
			later = true
			if some:
				continue
			rows.append([{"text": "New features go here", "w": 0.4, "col": U.C_ACCENT}, {"id": "mark_up", "text": "Up", "w": 0.15, "align": 1, "bg": MARK, "off": f == all[0]},
				{"id": "mark_down", "text": "Down", "w": 0.15, "align": 1, "bg": MARK, "off": mark == 0}, {"id": "mark_end", "text": "To the end", "w": 0.3, "align": 1, "bg": MARK, "off": mark == 0}])
	return [title, rows, foot]

## The row that the user sees first: the selected feature, or the marker. The marker is usually at the last feature.
static func first_row(rows: Array) -> int:
	var out := 0
	for i in rows.size():
		if rows[i][0].get("bg") == U.C_ON:
			return i
		if rows[i][-1].get("id", "") == "mark_end":
			out = i
	return out

## The buttons of these tables. k: the first part of the id, a: the rest
func press(k: String, a: String) -> void:
	match k:
		"fname":
			ui.ask("New name", str(ui._feature(int(a)).get("name", "")).replace(" ", "_"), func(n: String) -> void: ui.exec({"cmd": "feature.rename", "feature": int(a), "name": n}), "", Callable(), true)
		"sizes":
			ui._shown = int(a)
			ui._show_table("feature", false)
		"history":
			ui._show_table("history", false)
		"find":
			ui.ask_text("Name or type of the feature", "", func(t: String) -> void:
				find = t.strip_edges()
				ui._show_table("history", false))
		"find_bad", "find_all":
			only_bad = k == "find_bad"
			find = ""
			ui._show_table("history", false)
		"edit":
			ui.table.visible = false
			ui.part.open_sketch(int(a))
		"hide":
			var of: Dictionary = ui._feature(int(a))
			if of.get("type") == "datum" and not of.get("suppressed", false):   # It stays in the calculation, because other features can use it.
				ui.exec({"cmd": "feature.edit", "feature": int(a), "hidden": not of.get("hidden", false)})
				return
			ui.exec({"cmd": "feature.suppress", "feature": int(a), "on": not of.get("suppressed", false)})
		"kill":
			# If other features use this feature, the user must push the button two times.
			var again: bool = _kill == int(a) and ui._toast_t > 0.0
			_kill = int(a)
			var r: Dictionary = ui.exec({"cmd": "feature.delete", "feature": int(a), "with_dependents": again}, true)
			if r.get("ok", false):
				_kill = 0
				ui.toast("Delete: complete. Push X to undo.")
			elif str(r.get("error", "")).begins_with("These features use it"):
				ui.toast(str(r["error"]).trim_suffix(".") + ". Push Delete again to delete all of them.", true)
			else:
				_kill = 0
				ui.toast(str(r.get("error", "")), true)
		"mark_up", "mark_down", "mark_here", "mark_end":
			_move_marker(k)
		"up", "down":
			_move_feature(int(a), k == "up")
		"final_part":
			ui.table.visible = false
			ui.action("final_part")

## Moves the marker of the history. The model shows only the features before it.
func _move_marker(to: String) -> void:
	var ids: Array = ui.state.get("features", []).map(func(f: Dictionary) -> int: return int(f["id"]))
	var mark := int(ui.state.get("marker", 0))
	var i := ids.size() - 1 if mark == 0 else ids.find(mark)
	match to:
		"mark_up":
			i -= 1
		"mark_down":
			i += 1
		"mark_here":
			i = ids.find(ui._shown)
	if i < 0 or i >= ids.size():
		return
	ui.part.cancel()
	ui.exec({"cmd": "history.marker", "feature": 0 if to == "mark_end" or i == ids.size() - 1 else ids[i]})

func _move_feature(id: int, up: bool) -> void:
	var ids: Array = ui.state.get("features", []).map(func(f: Dictionary) -> int: return int(f["id"]))
	var i := ids.find(id)
	if i < 0 or (up and i == 0) or (not up and i == ids.size() - 1):
		return
	var before: int = ids[i - 1] if up else (ids[i + 2] if i + 2 < ids.size() else 0)
	ui.exec({"cmd": "feature.move", "feature": id, "before": before})
