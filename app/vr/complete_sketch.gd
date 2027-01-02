# SPDX-License-Identifier: LGPL-2.1-or-later
# "Complete sketch": the core adds the missing constraints and sizes. The user looks at them, then keeps or removes them.
# Each try is one command. Thus one Undo removes all of it.
extends RefCounted

const MODES := ["Constraints and sizes", "Only constraints", "Only sizes"]

var ui: Node3D
var mode := 0
var made := {}        # {constraints, sizes, dof}. Empty: the last try added nothing.
var _ids: Array = []  # The selected curves. Empty: all

func start() -> void:
	var ed: Variant = ui.sketch
	_ids = ed._geos()
	mode = 0
	made = {}
	ed.set_tool("complete_sketch")
	_try()
	if made.is_empty():
		ed.set_tool("select")

func _try() -> void:
	var c := {"cmd": "sketch.complete", "constraints": mode != 2, "sizes": mode != 1}
	if not _ids.is_empty():
		c["ids"] = _ids
	var r: Dictionary = ui.exec(c)
	made = r if r.get("ok", false) else {}
	ui.sketch.selection.clear()
	ui.sketch.view.fresh.clear()
	for k: Variant in made.get("constraints", []) + made.get("sizes", []):
		ui.sketch.view.fresh[int(k)] = true
	ui.sketch._dirty = true

func _undo() -> void:
	if not made.is_empty():
		made = {}
		ui.exec({"cmd": "undo"})
	ui.sketch.view.fresh.clear()

func next(step: int) -> void:
	_undo()
	mode = posmod(mode + step, MODES.size())
	_try()
	ui.tick(0.3)

func keep() -> void:
	var t := text()
	if not made.is_empty():
		ui.toast(t)
	ui.sketch.set_tool("select")

func back() -> void:
	_undo()
	ui.sketch.set_tool("select")

## After a change of the sketch: an Undo can remove the new constraints.
func changed() -> void:
	if made.is_empty():
		return
	for k: Dictionary in ui.sketch.view.data.get("constraints", []):
		if ui.sketch.view.fresh.has(int(k["id"])):
			return
	made = {}
	ui.sketch.set_tool("select")

func text() -> String:
	if made.is_empty():
		return "%s: nothing to add." % MODES[mode]
	var n := int(made["dof"])
	return "New: %d constraints and %d sizes. %s" % [made["constraints"].size(), made["sizes"].size(), "The sketch is complete." if n == 0 else "%d free movements are left." % n]

func prompt() -> String:
	return text() + " Trigger: keep. B: remove. Thumbstick left or right: only constraints, only sizes."
