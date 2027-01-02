# SPDX-License-Identifier: LGPL-2.1-or-later
# "Middle line", "Line across curve" and "Equal points". The core calculates the geometry (along.cpp).
extends RefCounted

const U := preload("util.gd")
const Actions := preload("actions.gd")
const TOOLS := ["middle_line", "cross_line", "divide"]

var ui: Node3D
var index := 0             # The solution of "Middle line"
var ends := true           # "Equal points": points at the two ends
var _curves: Array = []    # The selected curves
var _from: Variant = null  # "Line across curve": {"p": Vector2, "ref": Dictionary or null}
var _near := Vector2.ZERO  # Where the user pointed on the curve
var _show := {}            # The answer of the core
var _key := ""

func clear() -> void:
	index = 0
	_curves = []
	_from = null
	_show = {}
	_key = ""

func _tool() -> String:
	return ui.sketch.tool

## The selected curves are the first step.
func start(refs: Array) -> void:
	var g := refs.filter(func(r: Dictionary) -> bool: return not r.has("constraint") and int(r["pos"]) == 0).map(func(r: Dictionary) -> int: return int(r["geo"]))
	if _tool() == "middle_line" and g.size() == 2 and g.all(_is_line):
		_curves = g
	elif _tool() == "divide" and g.size() == 1 and _can_divide(g[0]):
		_curves = g
	elif _tool() == "cross_line" and refs.size() == 1 and ui.sketch.letter(refs[0]) == "P":
		_from = {"p": ui.sketch.view.point_of(refs[0]) if int(refs[0]["geo"]) > 0 else Vector2.ZERO, "ref": refs[0]}

func _is_line(g: int) -> bool:
	return g < 0 or ui.sketch.view.types.get(g, "") == "line"

func _can_divide(g: int) -> bool:
	return ui.sketch.view.types.get(g, "") in ["line", "arc", "circle", "ellipse", "spline"]

func _command(to: Vector2) -> Dictionary:
	match _tool():
		"middle_line":
			return {} if _curves.size() < 2 else {"curves": _curves, "pick": index}
		"divide":
			return {} if _curves.is_empty() else {"geo": _curves[0], "count": str(ui.sketch.divisions), "ends": ends}
	if _curves.is_empty():
		return {}
	var c := {"geo": _curves[0], "near": U.arr(_near), "to": U.arr(to), "from": U.arr(_near if _from == null else _from["p"]), "on": _from == null}
	if _from != null and _from["ref"] != null:
		c["ref"] = {"geo": _from["ref"]["geo"], "pos": _from["ref"]["pos"]}
	return c

## Asks the core for the new geometry. quiet: for the picture only
func _ask(to: Vector2, quiet: bool) -> Dictionary:
	var c := _command(to)
	if c.is_empty():
		return {}
	var key := "%s %d" % [c, ui.sketch.revision]
	if key != _key or not quiet:
		_key = key
		c.merge({"cmd": "sketch.show", "op": _tool()})
		_show = ui.exec(c, quiet)
	return _show if _show.get("ok", false) else {}

## A pull of the trigger. hover: the element below the pointer, or null
func click(hover: Variant, p: Vector2) -> void:
	var g := int(hover["geo"]) if hover != null and int(hover["pos"]) == 0 else 0
	match _tool():
		"middle_line":
			if _curves.size() == 2:
				_make(p)
			elif g != 0 and not g in _curves:
				if not _is_line(g):
					ui.toast("Select two lines.", true)
					return
				_add(g)
				if _curves.size() == 2 and _ask(p, false).is_empty():
					_curves.pop_back()
		"divide":
			if not _curves.is_empty():
				_make(p)
			elif g != 0:
				if _can_divide(g):
					_add(g)
				else:
					ui.toast("Select a line or a curve.", true)
		"cross_line":
			_cross(hover, g, p)

func _add(g: int) -> void:
	_curves.append(g)
	ui.tick(0.3)
	ui.sketch._dirty = true

func _cross(hover: Variant, g: int, p: Vector2) -> void:
	if not _curves.is_empty():   # The curve is known. A point gives the start of the line. An empty place gives the length.
		if _from == null and hover != null and int(hover["pos"]) != 0:
			_from = {"p": p if int(hover["geo"]) < 0 else ui.sketch.view.point_of(hover), "ref": hover}
			if _ask(p, false).is_empty():
				_from = null
			elif not _show.get("on", false):
				_make(p)
			return
		_make(p)
		return
	if g != 0:
		if g > 0 and not _can_divide(g):
			ui.toast("Select a line or a curve.", true)
			return
		_near = p
		_add(g)
		if _from != null:
			if _ask(p, false).is_empty():
				_curves.clear()
			elif not _show.get("on", false):   # If the point is on the curve, the next pull gives the length.
				_make(p)
	elif _from == null:
		_from = {"p": Vector2.ZERO if hover != null and int(hover["geo"]) < 0 else ui.sketch.view.point_of(hover) if hover != null else p, "ref": hover}
		ui.tick(0.3)
		ui.sketch._dirty = true

func _make(to: Vector2) -> void:
	var c := _command(to)
	c["cmd"] = "sketch." + _tool()
	if ui.exec(c).get("ok", false):
		clear()
		ui.sketch.selection.clear()
		ui.tick(0.5)
	ui.sketch._dirty = true

## Thumbstick: a different solution, the number of points, and points at the ends
func step(s: Vector2i) -> void:
	if _tool() == "middle_line" and s.x != 0 and _show.get("lines", []).size() > 1:
		index = posmod(index + signi(s.x), _show["lines"].size())
	elif _tool() == "divide" and s.y != 0:
		ui.sketch.divisions = clampi(ui.sketch.divisions + s.y, 2, 100)
	elif _tool() == "divide" and s.x != 0 and not _closed():
		ends = not ends
	else:
		return
	ui.tick(0.3)

func _closed() -> bool:
	if _curves.is_empty():
		return false
	var l: PackedVector2Array = ui.sketch.view.lines.get(_curves[0], PackedVector2Array())
	return l.size() > 2 and l[0].distance_to(l[-1]) < 1e-6

## B: one step back. Gives false if there is nothing to remove.
func back() -> bool:
	if _curves.is_empty() and _from == null:
		return false
	if _curves.is_empty():
		_from = null
	else:
		_curves.pop_back()
	index = 0
	_show = {}
	_key = ""
	ui.sketch._dirty = true
	return true

## Undo can remove a selected element.
func changed() -> void:
	if _curves.any(func(g: int) -> bool: return g > 0 and not ui.sketch.view.lines.has(g)) or (_from != null and _from["ref"] != null and int(_from["ref"]["geo"]) > 0 and not ui.sketch.view.lines.has(int(_from["ref"]["geo"]))):
		clear()

func prompt() -> String:
	var n := "%s: " % Actions.label(_tool())
	match _tool():
		"middle_line":
			if _curves.size() < 2:
				return n + ("select the first line." if _curves.is_empty() else "select the second line.")
			return n + ("thumbstick left or right: the other line. Trigger: draw it." if _show.get("lines", []).size() > 1 else "pull the trigger to draw it.")
		"divide":
			if _curves.is_empty():
				return n + "select a line or a curve."
			return n + "%d points. Thumbstick up or down: the number.%s Trigger: draw them." % [ui.sketch.divisions, "" if _closed() else " Left or right: with or without the ends."]
	if _curves.is_empty():
		return n + ("select a point, or the curve." if _from == null else "select the curve.")
	return n + ("select a point, or set the length." if _from == null else "set the length.")

func draw(r: U.Ribbons, w: float, hover: Variant, p: Vector2) -> String:
	for g: int in _curves:
		if ui.sketch.view.lines.has(g):
			r.path(ui.sketch.view.lines[g], w * 1.8, U.C_ACCENT)
	if _from != null:
		r.dot(_from["p"], w * 2.0, U.C_ACCENT)
	var s := {}
	if _tool() == "cross_line" and _from != null and _curves.is_empty() and hover != null and int(hover["pos"]) == 0:   # The line for the curve below the pointer
		_curves = [int(hover["geo"])]
		_near = p
		s = _ask(p, true)
		_curves = []
	else:
		s = _ask(p, true)
	var lines: Array = s.get("lines", [])
	for i in lines.size():
		r.path(PackedVector2Array(lines[i].map(U.v2)), w * (1.5 if i == index else 0.6), U.C_SNAP if i == index else Color(U.C_DIM, 0.5), 0.0, true)
	for q: Array in s.get("points", []):
		r.dot(U.v2(q), w * 2.0, U.C_SNAP)
	if _tool() == "cross_line" and not lines.is_empty():
		return U.length(U.v2(lines[0][0]).distance_to(U.v2(lines[0][1])), 2)
	return "%d points" % s["points"].size() if not s.get("points", []).is_empty() else ""
