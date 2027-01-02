# SPDX-License-Identifier: LGPL-2.1-or-later
# "Free pull": during a pull, the sizes that hold the pulled elements only show their value. At the end they control the sketch again, with the new value.
# The automatic sizes of "Complete sketch" always do this.
extends RefCounted

const U := preload("util.gd")
const MODES := ["Free pull is off. Only automatic sizes change.", "Free pull: sizes with a number change.", "Free pull: sizes with a formula or a name change too."]

var ui: Node3D
var mode := 0
var _ids: Array = []   # The sizes that are free now

func next() -> void:
	mode = posmod(mode + 1, MODES.size())
	ui.toast(MODES[mode])
	ui.sketch._dirty = true

## At the start of a pull, after the group for Undo started
func start(refs: Array) -> void:
	_ids = []
	if mode == 0 and not ui.sketch.view.data.get("constraints", []).any(func(k: Dictionary) -> bool: return k.get("weak", false)):
		return
	_ids = ui.exec({"cmd": "sketch.free", "refs": refs, "only_weak": mode == 0, "formulas": mode == 2}, true).get("constraints", [])

## At the end of a pull, before the group for Undo ends. fine: the hand moved slowly.
func finish(fine: bool = false) -> void:
	if _ids.is_empty():
		return
	var step := minf(U.grid_step(ui.sketch.mm()), 25.4 / 16.0 if U.inches else 1.0)
	ui.exec({"cmd": "sketch.hold", "constraints": _ids, "step": step * 0.1 if fine else step}, true)
	_ids = []

func cancel() -> void:
	_ids = []
