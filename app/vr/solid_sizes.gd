# SPDX-License-Identifier: LGPL-2.1-or-later
# The sizes that the user says while a tool for solids is in progress, for example "diameter five depth twelve" for "Hole".
# It keeps them for the steps of the tool. Thus the tool asks only for the sizes that the user did not say.
# Without a tool, the sizes change the finished feature that the user selected, or that the table shows.
extends RefCounted

const U := preload("util.gd")
const Sizes := preload("sketch_sizes.gd")
const FeatureTable := preload("feature_table.gd")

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
const MORE := {"pad": [["taper", "angle"]], "pocket": [["taper", "angle"]], "fillet": [["radius2", "radius"]], "chamfer": [["radius2", "size"], ["angle", "angle"]]}
## These values are not lengths.
const PLAIN := ["angle", "tilt", "taper", "turns", "count", "teeth"]
## The words for the sizes of a finished feature, in the usual sequence. The other sizes are only in the table.
const FIELDS := {"diameter": "diameter", "radius": "radius", "radius2": "radius", "module": "module", "teeth": "teeth", "count": "count", "step": "distance",
	"pin_size": "diameter", "pin_depth": "depth", "x": "width", "y": "depth", "z": "height", "length": "length", "height": "height", "thickness": "thickness", "thin": "thickness",
	"bend": "radius", "wall": "thickness", "size": "size", "border": "border", "pitch": "pitch", "turns": "turns", "offset": "distance", "distance": "distance", "angle": "angle", "taper": "angle"}
const FIELDS_OF := {"pocket": {"length": "depth"}, "hole": {"length": "depth"}, "chamfer": {"radius": "size", "radius2": "size"}}
## These features have no sizes of this type, or their values have a different meaning.
const NO_FIELDS := ["import", "scale", "place", "transform", "copy", "mesh"]
## These tools have their own question, with more than a number.
const NOT := ["wrap"]

var ui: Node3D
var part: RefCounted
var said := {}        # The values that wait for their step: field and expression
var _heard := false    # The user said a size for the tool in progress.
var _before := 0       # The last feature before this tool
var _made := 0         # The feature that the spoken sizes made
var next_said := {}   # The same for the next start of a tool

## The fields that can get a value now, in the sequence of the steps. Each item: field, word.
func _fields() -> Array:
	var out := []
	if part.tool == "select":
		return _feature_fields()
	if part.changing() or part.data.has("edit") or NOT.has(part.tool):
		return out
	var steps: Array = part.STEPS.get(part.tool, [])
	for i in range(part.step, steps.size()):
		var w: String = steps[i]
		if WORDS.has(w) and not (w == "pull" and part.data.has("second")):
			out.append([w, OTHER.get(part.tool, {}).get(w, WORDS[w])])
	return out + MORE.get(part.tool, []) if not out.is_empty() else out

## A tool starts.
func begin() -> void:
	_heard = false
	_before = part.last_feature()
	said = next_said
	next_said = {}
	for f: Array in MORE.get(part.tool, []):   # The user said it before the selection of the shapes.
		if said.has(f[0]):
			part.data[f[0]] = take(f[0])

## The finished feature that the spoken sizes change, or {}
func feature() -> Dictionary:
	if part.tool != "select":
		return {}
	if ui.table.visible and part.marked != 0:
		return ui._feature(part.marked)
	return ui._feature(part.selected_feature() if not part.sel.is_empty() else _last_made() if not ui.table.visible else 0)

func heard() -> void:
	_heard = true

## The last feature, if spoken sizes made it. The user can say the sizes again, for example if the app understood an incorrect number. Or 0.
func _last_made() -> int:
	var l: int = part.last_feature()
	if _heard and l != _before:
		_made = l
		_heard = false
	return _made if _made != 0 and _made == l else 0

func _feature_fields() -> Array:
	var f := feature()
	if f.is_empty() or f.get("type") in NO_FIELDS:
		return []
	var its := FeatureTable._feature_sizes(f)
	if f["type"] in ["hole", "pocket"] and f.get("fit", "") != "insert":   # A depth replaces "Through all".
		its.append("length")
	its.append_array(MORE.get(f["type"], []).map(func(m: Array) -> String: return m[0]))
	var words: Dictionary = FIELDS.merged(FIELDS_OF.get(f["type"], {}), true)
	return FIELDS.keys().filter(func(k: String) -> bool: return its.has(k)).map(func(k: String) -> Array: return [k, words[k]])

func names() -> Array:
	return _fields().map(func(f: Array) -> String: return f[1])

## True if the open number pad belongs to the step of the tool.
func pad() -> bool:
	return WORDS.has(part.want()) and not _fields().is_empty()

func use(list: Array) -> bool:
	var fields := _fields()
	var done := feature()
	if not done.is_empty() and list.size() == 1 and str(list[0].get("name", "")) == "":   # A number without a name is for the arrow.
		var field: Callable = part.number_field() if not ui.table.visible else Callable()
		if field.is_valid():
			field.call()
			ui.keypad.enter(str(list[0]["expr"]), true)
			ui.toast("%s. Say \"okay\", or push OK." % list[0]["expr"])
			return true
		if fields.size() > 1:
			ui.toast("Say the name of the size too: %s." % ", ".join(names()), true)
			return false
	if fields.is_empty() or list.is_empty():
		ui.toast("Start a tool first. Then say its sizes.", true)
		return false
	var slots := names()
	var extra: Array = MORE.get(part.tool, [])
	var got: Variant = Sizes.match_sizes(slots, list, fields.map(func(f: Array) -> bool: return _is_length(f[0])))
	if got == null:
		ui.toast("Say %s." % Sizes.words(slots), true)
		return false
	for i: int in got:
		var r: Dictionary = ui.exec({"cmd": "eval", "expr": got[i]}, true)
		if not r.get("ok", false) or _is_length(fields[i][0]) and float(r["value"]) < 0.0:
			ui.toast("The app cannot use the %s." % slots[i], true)
			return false
	if not done.is_empty():
		return _edit(done, fields, got)
	heard()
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
		tell.append("%s %s" % [slots[i], U.size_text(got[i]) if _is_length(fields[i][0]) else got[i]])
	if now == "pull":
		part._pull_from = null   # An angle of the sides changes the shape. The pull continues from the same length.
		if said.has("pull"):
			if part.side in [part.THROUGH, part.TO_NEXT]:   # The spoken length has priority over "Through all".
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

static func _is_length(field: String) -> bool:
	return not field in PLAIN

## Changes the sizes of a finished feature. This is one undo step.
func _edit(f: Dictionary, fields: Array, got: Dictionary) -> bool:
	var c := {"cmd": "feature.edit", "feature": int(f["id"])}
	var tell := PackedStringArray()
	var lost := ""
	for i: int in got:
		var k: String = fields[i][0]
		c[k] = got[i]
		tell.append("%s %s" % [fields[i][1], U.size_text(got[i]) if _is_length(k) else got[i]])
		var was := str(f.get(k, ""))
		if k == "length" and f.get("through", false):
			c["through"] = false
		elif was != "" and RegEx.create_from_string("[A-Za-z_]").search(was.trim_suffix(" mm").trim_suffix(" in")) != null:
			lost = was
	if not ui.exec(c).get("ok", false):
		return false
	ui.toast("%s: %s.%s" % [f.get("name", ""), ", ".join(tell), " Before, it was \"%s\". Undo puts it back." % lost if lost != "" else ""])
	return true

## Gives the value for this step, and removes it from the list.
func take(step: String) -> String:
	var e: String = said.get(step, "")
	said.erase(step)
	return e

func hint() -> String:
	if part.is_free() and not ui.table.visible and not names().is_empty():
		return "To correct %s, say the %s again." % [feature().get("name", ""), " or the ".join(names().slice(0, 2))]
	return Sizes.hint_of(names().slice(0, 3))
