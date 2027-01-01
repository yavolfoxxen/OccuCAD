# SPDX-License-Identifier: LGPL-2.1-or-later
# The dimensions of a sketch in the table of its feature. Thus the user can change them, and the sketch does not open.
extends RefCounted

const U := preload("util.gd")
const SketchView := preload("sketch_view.gd")
const NAMES := {"distance": "Distance", "distance_x": "Distance in X", "distance_y": "Distance in Y", "radius": "Radius", "diameter": "Diameter", "angle": "Angle"}
const BUTTONS := ["dim"]

var ui: Node3D

## The sketches of this feature: one, or the sections of a loft. For a sketch, it is the sketch.
func _sketches(f: Dictionary) -> Array:
	var id := int(f.get("id", 0))
	var all: Array = [id] if f.get("type") == "sketch" else [int(f.get("sketch", 0))]
	all.append_array(ui.part.sections(f))
	var out: Array = []
	for s: int in all:
		if ui.part.sketches.has(s) and not out.has(s):
			out.append(s)
	return out

func rows(f: Dictionary) -> Array:
	var out: Array = []
	for s: int in _sketches(f):
		var v: SketchView = ui.part.sketches[s]
		var mine: Array = v.data.get("constraints", []).filter(func(k: Dictionary) -> bool: return k["type"] in SketchView.DIMS and not k.get("reference", false))
		if mine.is_empty():
			continue
		if f.get("type") != "sketch":
			out.append([{"text": "Dimensions of %s" % ui._feature(s).get("name", ""), "w": 1.0, "col": U.C_DIM}])
		for k: Dictionary in mine:
			out.append([{"text": _name(k, v), "w": 0.5}, {"id": "dim:%d:%d" % [s, int(k["id"])], "text": v._dimension_text(k, k["type"]), "w": 0.5}])
	return out

static func _name(k: Dictionary, v: SketchView) -> String:
	if v.formula(k)["kind"] == "height":
		return "Height of the letters"
	return "Length" if k["type"] == "distance" and _geo(k, "b") == 0 else NAMES[k["type"]]

## The curve of one end of a dimension, or 0. An axis has a negative number.
static func _geo(k: Dictionary, end: String) -> int:
	return int(k[end].get("geo", 0)) if k.get(end) is Dictionary else 0

func _find(a: String) -> Array:
	var s := int(a.get_slice(":", 0))
	if ui.part.sketches.has(s):
		for k: Dictionary in ui.part.sketches[s].data.get("constraints", []):
			if int(k["id"]) == int(a.get_slice(":", 1)):
				return [s, ui.part.sketches[s], k]
	return []

func press(_k: String, a: String) -> void:
	var found := _find(a)
	if found.is_empty():
		return
	var k: Dictionary = found[2]
	var form: Dictionary = found[1].formula(k)
	var e: String = form["value"]
	var unit := "\u00b0" if k["type"] == "angle" else "mm"
	for v: Dictionary in ui.state.get("variables", []):
		if v["name"] == e:   # The dimension has a name. A new value changes the variable, so that all sizes with it follow.
			ui.ask_live("Value of %s" % e, str(v["expr"]), func(t: String) -> Dictionary: return {"cmd": "var.set", "name": e, "expr": t}, unit)
			return
	ui.ask_live(_name(k, found[1]), e, func(t: String) -> Dictionary:
		return {"cmd": "sketch.set_value", "sketch": found[0], "constraint": int(k["id"]), "expr": form["pre"] + t + form["post"]}, unit)

## The lines on the sketch for the dimension that the pointer shows in the table: [view, lines], or []
func marked() -> Array:
	if not ui.table.visible or ui.table.hover < 0 or ui.table.hover >= ui.table.items.size():
		return []
	var id: String = ui.table.items[ui.table.hover].get("id", "")
	return lines(id.trim_prefix("dim:")) if id.begins_with("dim:") else []

func lines(a: String) -> Array:
	var found := _find(a)
	if found.is_empty():
		return []
	var v: SketchView = found[1]
	var k: Dictionary = found[2]
	var out: Array = []
	if k["type"].begins_with("distance") and _geo(k, "b") != 0:
		out.append(PackedVector2Array([v.middle_of(k["a"]), v.middle_of(k["b"])]))
	else:
		for end: String in ["a", "b"]:
			if v.lines.has(_geo(k, end)):
				out.append(v.lines[_geo(k, end)])
	return [v, out]
