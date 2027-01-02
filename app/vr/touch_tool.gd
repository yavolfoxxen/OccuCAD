# SPDX-License-Identifier: LGPL-2.1-or-later
# "Tangent circle", "Tangent arc" and "Tangent line": a new curve that touches two or three curves.
# The core gives all solutions. The thumbstick selects one of them.
extends RefCounted

const U := preload("util.gd")
const Actions := preload("actions.gd")
const TOOLS := {"touch_circle": "circle", "touch_arc": "arc", "touch_line": "line"}

var ui: Node3D
var list: Array = []       # The solutions: {line, at, radius}
var index := 0
var radius := ""           # The typed radius, for two curves
var _curves: Array = []
var _points: Array = []    # Where the user pointed on each curve

func clear() -> void:
	list = []
	index = 0
	radius = ""
	_curves = []
	_points = []

func _command(cmd: String) -> Dictionary:
	var c := {"cmd": cmd, "kind": TOOLS[ui.sketch.tool], "curves": _curves, "points": _points}
	if radius != "":
		c["radius"] = radius
	return c

func _solve() -> void:
	index = 0
	list = ui.exec(_command("sketch.touching")).get("solutions", [])
	if list.is_empty():   # The user can select a different last curve, or type a different radius.
		if radius != "":
			radius = ""
		else:
			_curves.pop_back()
			_points.pop_back()
	ui.sketch._dirty = true

## A pull of the trigger. hover: the curve below the pointer, or null
func click(hover: Variant, p: Vector2) -> void:
	if not list.is_empty():
		_make()
		return
	if hover == null:
		if _curves.size() == 2 and ui.sketch.tool != "touch_line":
			ask()
		return
	var g := int(hover["geo"])
	if g in _curves:
		return
	if g > 0 and not ui.sketch.view.types.get(g, "") in (["circle", "arc"] if ui.sketch.tool == "touch_line" else ["line", "circle", "arc"]):
		ui.toast("Select circles or arcs." if ui.sketch.tool == "touch_line" else "Select lines, circles or arcs.", true)
		return
	if g < 0 and ui.sketch.tool == "touch_line":
		return
	_curves.append(g)
	_points.append(U.arr(p))
	ui.tick(0.3)
	ui.sketch._dirty = true
	if _curves.size() == 3 or (_curves.size() == 2 and ui.sketch.tool == "touch_line"):
		_solve()
	elif _curves.size() == 2 and ui.sketch.spoken != "":
		size(ui.sketch.spoken)
		ui.sketch.spoken = ""
	elif _curves.size() == 2 and ui.sketch.tool == "touch_arc":
		ask()

func ask() -> void:
	ui.ask("Radius", U.start_value("10", "mm"), size)

func size(e: String) -> void:
	radius = e
	_solve()

func next(step: int) -> void:
	if list.size() > 1:
		index = posmod(index + step, list.size())
		ui.tick(0.3)

func _make() -> void:
	var c := _command("sketch.touch")
	c["pick"] = index
	var r: Dictionary = ui.exec(c)
	clear()
	if r.get("ok", false):
		ui.sketch.selection.clear()
		ui.tick(0.5)
	ui.sketch._dirty = true

## B: one step back. Gives false if there is nothing to remove.
func back() -> bool:
	if _curves.is_empty():
		return false
	if list.is_empty() or radius == "":
		_curves.pop_back()
		_points.pop_back()
	list = []
	radius = ""
	ui.sketch._dirty = true
	return true

## Undo can remove a selected curve.
func changed() -> void:
	if _curves.any(func(g: int) -> bool: return g > 0 and not ui.sketch.view.lines.has(g)):
		clear()

func prompt() -> String:
	var n := "%s: " % Actions.label(ui.sketch.tool)
	if list.size() > 1:
		return n + "solution %d of %d. Thumbstick left or right: a different one. Trigger: draw it." % [index + 1, list.size()]
	if list.size() == 1:
		return n + "pull the trigger to draw it."
	if _curves.is_empty():
		return n + ("select the first circle or arc." if ui.sketch.tool == "touch_line" else "select the first line, circle or arc.")
	if _curves.size() == 1:
		return n + "select the second one."
	return n + ("type the radius." if ui.sketch.tool == "touch_arc" else "select the third one, or pull the trigger on an empty area to type the radius.")

func draw(r: U.Ribbons, w: float) -> String:
	for g: int in _curves:
		if ui.sketch.view.lines.has(g):
			r.path(ui.sketch.view.lines[g], w * 1.8, U.C_ACCENT)
	if list.is_empty():
		return ""
	for i in list.size():
		if i != index:
			r.path(PackedVector2Array(list[i]["line"].map(U.v2)), w * 0.6, Color(U.C_DIM, 0.5), 0.0, true)
	var s: Dictionary = list[index]
	r.path(PackedVector2Array(s["line"].map(U.v2)), w * 1.5, U.C_SNAP, 0.0, true)
	for q: Array in s["at"]:
		r.dot(U.v2(q), w * 2.0, U.C_SNAP)
	return "" if float(s["radius"]) <= 0.0 else "R %s" % U.length(float(s["radius"]), 2)
