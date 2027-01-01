# SPDX-License-Identifier: LGPL-2.1-or-later
# The last step of "Fill with pattern": the user sees the shapes on the face, and selects their type. The part editor uses this.
extends RefCounted

const U := preload("util.gd")
const SHAPES := {"honeycomb": "Honeycomb", "round": "Round holes", "slot": "Slots", "diamond": "Diamonds"}
const MANY := 300   # With more shapes, the app asks before the calculation.

var part: RefCounted
var shape := "honeycomb"
var partial := false
var count := 0
var error := ""
var _sure := -1     # The user saw the warning for this number of shapes.
var _lines: Array[PackedVector3Array] = []
var _key := {}

func clear() -> void:
	count = 0
	error = ""
	_sure = -1
	_lines.clear()
	_key = {}

## The fields for the core: the face or the sketch, the sizes, and the type of the shapes
func fields(data: Dictionary) -> Dictionary:
	var c := {"shape": shape, "partial": partial}
	for k: String in ["sketch", "areas", "body", "size", "wall", "border"]:
		if data.has(k):
			c[k] = data[k]
	if data.has("faces"):
		c["face"] = data["faces"][0]
	return c

## Gets the shapes from the core, if a value changed.
func calculate(data: Dictionary) -> void:
	var c := fields(data)
	if c == _key:
		return
	_key = c
	_sure = -1
	_lines.clear()
	var r: Dictionary = part.ui.cad.exec({"cmd": "fill.preview"}.merged(c))
	error = str(r.get("error", ""))
	count = int(r.get("count", 0))
	for l: Array in r.get("lines", []):
		var out := PackedVector3Array()
		for p: Array in l:
			out.append(U.v3(p))
		_lines.append(out)

## Thumbstick left or right: the type of the shapes. Up or down: only full shapes, or also parts of shapes.
func turn(x: int, y: int) -> void:
	if x != 0:
		shape = SHAPES.keys()[posmod(SHAPES.keys().find(shape) + x, SHAPES.size())]
	if y != 0:
		partial = not partial
	if x != 0 or y != 0:
		part.ui.toast(option())
		part.ui.tick(0.3)

func option() -> String:
	return "%s, %s" % [SHAPES[shape], "also parts of shapes at the border" if partial else "only full shapes"]

static func raised(data: Dictionary) -> bool:
	return str(data.get("depth", "")).strip_edges().begins_with("-")

static func depth(data: Dictionary) -> String:
	return "Through all" if not data.has("depth") else ("Height %s" if raised(data) else "Depth %s") % U.size_text(str(data["depth"]).strip_edges().trim_prefix("-"))

## The user pulls the trigger. Gives true if the calculation can start.
func accept(data: Dictionary) -> bool:
	calculate(data)
	if error != "":
		part.ui.toast(error, true)
		return false
	if count > MANY and _sure != count:
		_sure = count
		part.ui.toast("%d shapes. The calculation can need more than one minute. Pull the trigger again to start it." % count, true)
		return false
	return true

func draw(r: U.Ribbons3, data: Dictionary, w: float) -> String:
	calculate(data)
	for l in _lines:
		r.path3(l, w * (1.0 if count > MANY else 1.5), U.C_ACCENT if raised(data) else U.C_BAD)
	return error if error != "" else "%d shapes\n%s" % [count, depth(data)]
