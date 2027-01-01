# SPDX-License-Identifier: LGPL-2.1-or-later
# "Same hole": each pull of the trigger on a flat face makes a hole with all sizes of an earlier hole. The tool stays on until B.
# The earlier hole is the one that the user selected, or the last one in the history.
extends "solid_tool.gd"

const Hints := preload("hints.gd")

const SIZES := ["diameter", "length", "through", "head_diameter", "head_depth", "countersink", "screw", "fit", "head", "insert", "insert_diameter",
	"nut", "nut_width", "nut_depth", "nut_gap", "nut_angle", "nut_offset", "nut_slot"]

var _from := 0             # The selected hole, or 0

func clear() -> void:
	_from = 0
	if part.tool == "same_hole":
		for s: Dictionary in part.sel:
			if s["kind"] == "face" and part.ui._feature(part._made(s)).get("type", "") == "hole":
				_from = part._made(s)

## The hole with the sizes, or {}
func source() -> Dictionary:
	var f: Dictionary = part.ui._feature(_from)
	return f if not f.is_empty() else last(part.ui.state)

static func last(state: Dictionary) -> Dictionary:
	var out := {}
	for f: Dictionary in state.get("features", []):
		if f.get("type", "") == "hole" and not f.get("suppressed", false):
			out = f
		if int(f["id"]) == int(state.get("marker", 0)):   # The later features have no effect now.
			break
	return out

## For example "M4, through all"
static func text(f: Dictionary) -> String:
	var size := str(f.get("screw", ""))
	if size == "":
		size = str(f.get("diameter", ""))
		size = "\u2300 " + (U.length(size.to_float()) if size.is_valid_float() else size)
	elif f.get("fit", "") == "insert":
		size += " insert"
	elif f.get("fit", "") == "thread":
		size += " thread"
	return size + (", through all" if f.get("through", false) else "")

func how(_step: String, usual: String) -> String:
	return "%s. %s Push B to stop." % [text(source()), usual]

func command(_tool: String, d: Dictionary, _op: String) -> void:
	var f := source()
	for k: String in SIZES:
		if f.has(k):
			d[k] = f[k]
	d["type"] = "hole"

func send(d: Dictionary) -> Dictionary:
	if source().is_empty():   # Undo removed the hole.
		part.ui.toast(Hints.NEEDS["same_hole"], true)
		return {}
	var mode: String = d.get("plan", {}).get("mode", "one")
	var from := _from
	var r: Dictionary = part.commands._hole_on_face(d) if d.has("spot") else part.ui.exec(d)
	if r.get("ok", false):   # The next hole
		part._begin("same_hole")
		part.places.mode = mode
		_from = from
	return r
