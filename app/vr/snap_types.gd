# SPDX-License-Identifier: LGPL-2.1-or-later
# "Snap types": a switch for each type of snap in a sketch. The switches stay set after the next start of the app.
extends RefCounted

const U := preload("util.gd")
const Actions := preload("actions.gd")

const BUTTONS := ["snap_type", "snap_all"]
## Each switch: the kinds of snap in sketch_editor.gd that it permits.
const TYPES := {"snap_point": 1, "snap_middle": 2, "snap_center": 4, "snap_quarter": 8, "snap_cross": 16, "snap_tangent": 32, "snap_square": 64 | 4096,
	"snap_parallel": 2048, "snap_line": 128, "snap_level": 512 | 1024, "snap_grid": 256, "snap_scan": 8192, "snap_picture": 16384}

var ui: Node3D
var off: Array = []   # The switches that are off

func allows(kind: int) -> bool:
	return not off.any(func(id: String) -> bool: return TYPES[id] & kind != 0)

## The kinds that the core must find
func mask() -> int:
	var m := 511
	for id: String in off:
		m &= ~int(TYPES[id])
	return m

func toggle(id: String) -> void:
	var on := id in off
	if on:
		off.erase(id)
	else:
		off.append(id)
	_changed("%s is %s." % [Actions.label(id), "on" if on else "off"])

func _changed(text: String) -> void:
	ui.toast(text)
	ui._save_settings()
	if ui.table.visible and ui._table_kind == "snaps":
		ui._show_table("snaps", false)

func rows() -> Array:
	var all := TYPES.keys() + ["solid_snap"]
	var out: Array = []
	for i in range(0, all.size(), 2):
		out.append(all.slice(i, i + 2).map(func(id: String) -> Dictionary: return _cell(id, 0.5, ui.sketch.solid_snap if id == "solid_snap" else not id in off)))
	return ["Snap types", out, [_cell("auto_snap", 0.3, ui.sketch.auto_snap), _cell("model_lines", 0.4, ui.sketch.model.on), {"id": "snap_all", "text": "All on", "w": 0.3, "align": 1, "off": off.is_empty()}]]

func _cell(id: String, w: float, on: bool) -> Dictionary:
	return {"id": "snap_type:" + id, "text": "%s: %s" % [Actions.label(id), "on" if on else "off"], "w": w, "on": on, "align": 1}

func press(k: String, a: String) -> void:
	if k == "snap_all":
		off.clear()
		_changed("All types of snap are on.")
	else:
		ui.action(a)
		ui._show_table("snaps", false)

func read(c: ConfigFile) -> void:
	off = (c.get_value("snap", "off", []) as Array).filter(func(id: Variant) -> bool: return TYPES.has(id))
	ui.sketch.auto_snap = bool(c.get_value("snap", "auto", true))
	ui.sketch.solid_snap = bool(c.get_value("snap", "solid", true))

func save(c: ConfigFile) -> void:
	c.set_value("snap", "off", off)
	c.set_value("snap", "auto", ui.sketch.auto_snap)
	c.set_value("snap", "solid", ui.sketch.solid_snap)
