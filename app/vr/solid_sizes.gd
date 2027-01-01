# SPDX-License-Identifier: LGPL-2.1-or-later
# The sizes that the user says while a tool for solids is in progress, for example "diameter five depth twelve" for "Hole".
# It keeps them for the steps of the tool. Thus the tool asks only for the sizes that the user did not say.
extends RefCounted

const U := preload("util.gd")
const Sizes := preload("sketch_sizes.gd")

## The word for the size of a step. A step without a word here has no number, or the user cannot say it in this way.
const WORDS := {
	"pull": "length", "diameter": "diameter", "radius": "radius", "radius2": "radius", "height": "height", "length": "length",
	"x": "width", "y": "depth", "z": "height", "thickness": "thickness", "thin": "thickness", "wall": "thickness", "bend": "radius",
	"angle": "angle", "tilt": "angle", "offset": "distance", "clearance": "gap", "pitch": "pitch", "turns": "turns",
	"count": "count", "step": "distance", "module": "module", "teeth": "teeth", "size": "size", "border": "border",
}
## Different words for a tool
const OTHER := {"pocket": {"pull": "depth"}, "hole": {"pull": "depth"}, "chamfer": {"radius": "size"}}
## Values that are not a step. The user can say them only with their name. Each item: field of the feature, word.
const MORE := {"pad": [["taper", "angle"]], "pocket": [["taper", "angle"]], "chamfer": [["radius2", "size"], ["angle", "angle"]]}
## These values are not lengths.
const PLAIN := ["angle", "tilt", "taper", "turns", "count", "teeth"]
## These tools have their own question, with more than a number.
const NOT := ["wrap"]

var ui: Node3D
var part: RefCounted
var said := {}        # The values that wait for their step: field and expression
var next_said := {}   # The same for the next start of a tool

## The fields that can get a value now, in the sequence of the steps. Each item: field, word.
func _fields() -> Array:
	var out := []
	if part.tool == "select" or part.changing() or part.data.has("edit") or NOT.has(part.tool):
		return out
	var steps: Array = part.STEPS.get(part.tool, [])
	for i in range(part.step, steps.size()):
		var w: String = steps[i]
		if WORDS.has(w) and not (w == "pull" and part.data.has("second")):
			out.append([w, OTHER.get(part.tool, {}).get(w, WORDS[w])])
	return out + MORE.get(part.tool, []) if not out.is_empty() else out

## A tool starts.
func begin() -> void:
	said = next_said
	next_said = {}
	for f: Array in MORE.get(part.tool, []):   # The user said it before the selection of the shapes.
		if said.has(f[0]):
			part.data[f[0]] = take(f[0])

func names() -> Array:
	return _fields().map(func(f: Array) -> String: return f[1])

## True if the open number pad belongs to the step of the tool.
func pad() -> bool:
	return WORDS.has(part.want()) and not _fields().is_empty()

func use(list: Array) -> bool:
	var fields := _fields()
	if fields.is_empty() or list.is_empty():
		ui.toast("Start a tool first. Then say its sizes.", true)
		return false
	var slots := names()
	var extra: Array = MORE.get(part.tool, [])
	var got: Variant = Sizes.match_sizes(slots, list, fields.map(func(f: Array) -> bool: return not f[0] in PLAIN))
	if got == null:
		ui.toast("Say %s." % Sizes.words(slots), true)
		return false
	for i: int in got:
		var r: Dictionary = ui.exec({"cmd": "eval", "expr": got[i]}, true)
		if not r.get("ok", false) or not fields[i][0] in PLAIN and float(r["value"]) < 0.0:
			ui.toast("The app cannot use the %s." % slots[i], true)
			return false
	var now: String = part.want()
	var tell := PackedStringArray()
	for i: int in got:
		if extra.has(fields[i]):
			part.data[fields[i][0]] = got[i]
			if fields[i][0] == "angle":
				part.data.erase("radius2")
			elif fields[i][0] == "radius2":
				part.data.erase("angle")
		else:
			said[fields[i][0]] = got[i]
		tell.append("%s %s" % [slots[i], U.size_text(got[i]) if not fields[i][0] in PLAIN else got[i]])
	if now == "pull":
		part._pull_from = null   # An angle of the sides changes the shape. The pull continues from the same length.
		if said.has("pull"):
			if part.side == part.THROUGH:   # The spoken length has priority over "Through all".
				part.side = 0
			part.data.erase("through2")
			part._pull_done(take("pull"))
	elif WORDS.has(now):   # The pad or the table of the screws was open for this step.
		if ui.table.visible and ui._table_kind == "screws":
			if not said.has(now):
				ui.toast(", ".join(tell))
				return true
			ui.table.visible = false
		part.step -= 1
		part._advance()
	else:
		ui.toast("%s. %s" % [", ".join(tell), part.HOW.get(now, "")])
	return true

## All values that the user said, for the next start of the tool
func all() -> Dictionary:
	var out := said.duplicate()
	for f: Array in MORE.get(part.tool, []):
		if part.data.has(f[0]):
			out[f[0]] = part.data[f[0]]
	return out

## Gives the value for this step, and removes it from the list.
func take(step: String) -> String:
	var e: String = said.get(step, "")
	said.erase(step)
	return e

func hint() -> String:
	return Sizes.hint_of(names().slice(0, 3))
