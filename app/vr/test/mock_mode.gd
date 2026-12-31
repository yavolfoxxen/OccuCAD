# SPDX-License-Identifier: LGPL-2.1-or-later
# The smallest mode that agrees with the rule in docs/INTERFACE.md. A test uses it.
extends RefCounted

const NAME := "demo"
const END := "demo_close"
const ALSO := ["save"]
const LIST := {
	"demo_add": {"label": "Add demo", "icon": [["c", 4,4,3]], "hint": "Adds material."},
	"demo_smooth": {"label": "Smooth demo", "icon": [["l", 1,4, 7,4]], "hint": "Makes the surface smooth."},
	"demo_close": {"label": "Close demo", "icon": [["l", 1,1, 7,7]], "hint": "Goes back to the part."},
}
const WHEEL := ["demo_add", "demo_smooth", "demo_close", ""]

var active := false
var reach := 0.1
var can_undo := false
var can_redo := false
var log_: Array = []

func can(id: String) -> bool:
	return LIST.has(id)
func action(id: String) -> void:
	log_.append(id)
	if id == END:
		active = false
func back() -> bool:
	return false
func next() -> void:
	log_.append("next")
func prompt() -> String:
	return "Demo."
func suggestions() -> Array[String]:
	return ["demo_smooth"]
func phrases() -> Dictionary:
	return {"smooth": "demo_smooth"}
func undo() -> bool:
	log_.append("undo")
	return true
func redo() -> bool:
	return false
func bounds() -> AABB:
	return AABB(Vector3.ZERO, Vector3.ONE)
func update(_main: Variant, _free: bool, _dt: float) -> void:
	pass
