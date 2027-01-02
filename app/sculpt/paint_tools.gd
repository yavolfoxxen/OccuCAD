# SPDX-License-Identifier: LGPL-2.1-or-later
# The colors of the sculpt mode: "Paint", "Select a color", "Pick a color", "Soften colors" and "Paint all".
# sculpt_editor.gd has the list of the tools and calls this file.
extends RefCounted

const COLORS := {"Red": "c8352b", "Orange": "e07b2a", "Yellow": "e8c53a", "Green": "4f9a46", "Light blue": "6fb3dc", "Blue": "2f5fc4",
	"Purple": "7d4bb0", "Pink": "e38fae", "Skin": "e2ab8a", "Brown": "7a4a2c", "White": "f2f0ea", "Gray": "8b8f94", "Black": "26262a"}
## A spoken color. "no paint" and "remove paint" have their own words.
const SAY := {"say_red": "Red", "say_orange": "Orange", "say_yellow": "Yellow", "say_green": "Green", "say_blue": "Blue", "say_purple": "Purple", "say_pink": "Pink",
	"say_brown": "Brown", "say_white": "White", "say_black": "Black"}

var e: Object:                  # sculpt_editor.gd. It owns this object, so this object must not own it.
	get: return _editor.get_ref()
var ink: Variant = null         # The selected color, or null for the color of the clay

var _editor: WeakRef
var _mark: MeshInstance3D       # The point of "Pick a color"

func _init(editor: RefCounted) -> void:
	_editor = weakref(editor)

## Gives false if the tool is not in this file.
func action(i: String) -> bool:
	match i:
		"clay_paint":
			if ink == null:
				ask()
			else:
				_paint()
		"clay_ink":
			ask()
		"clay_pick":
			e.tool = i
		"clay_paint_all":
			if ink == null:
				ask(_paint_all)
			else:
				_paint_all()
		"say_no_paint":
			e.tool = "clay_paint"
			e.reverse = true
		_ when SAY.has(i):
			use(Color(COLORS[SAY[i]]))
		_:
			return false
	return true

func _paint() -> void:
	e.tool = "clay_paint"
	e.reverse = false

func _paint_all() -> void:
	e.node.call("exec", {"cmd": "paint.all", "color": ink})
	e.ui.toast("All clay without the mask has the color now." if e.state.get("mask", false) else "All of the clay has the color now.")

## The palette. done: what to do after the selection. Usually, this is the tool Paint.
func ask(done: Callable = _paint) -> void:
	var l := []
	for n: String in COLORS:
		l.append([n, _select.bind(Color(COLORS[n]), done), Color(COLORS[n])])
	if ink != null:
		l.append(["Lighter", _select.bind((ink as Color).lerp(Color.WHITE, 0.25), done), (ink as Color).lerp(Color.WHITE, 0.25)])
		l.append(["Darker", _select.bind((ink as Color).lerp(Color.BLACK, 0.25), done), (ink as Color).lerp(Color.BLACK, 0.25)])
	l.append(["Color of the clay (no paint)", func() -> void:
		e.ui.table.visible = false
		ink = null
		if e.active:
			e.tool = "clay_add"
			e.reverse = false])
	e.ui.message("Select a color", "For the brush Paint, and for new clay.", l, 2)

func _select(c: Color, done: Callable) -> void:
	e.ui.table.visible = false
	if e.active:
		ink = c
		done.call()

func use(c: Color) -> void:
	ink = c
	_paint()

## More fields for a stroke or a stamp: the color of the brush, or of the new clay
func fields(cmd: Dictionary) -> Dictionary:
	if ink != null and (cmd.get("tool", "") in ["paint", "clay"] or cmd["cmd"] == "solid"):
		cmd["color"] = ink
	return cmd

func update(main: Variant, free: bool, from: Vector3, direction: Vector3) -> void:
	if e.tool != "clay_pick":
		if _mark != null:
			_mark.visible = false
		return
	var inv: Transform3D = e.ui.model.global_transform.affine_inverse()
	e.node.call("exec", {"cmd": "point", "from": inv * from, "direction": inv.basis * direction})
	if _mark == null:
		_mark = e._helper(16)
		var m := SphereMesh.new()
		m.radial_segments = 16
		m.rings = 8
		_mark.mesh = m
	_mark.visible = free and e.state["hit"]
	_mark.transform = Transform3D(Basis.from_scale(Vector3.ONE * 0.008 * e._mm()), e.state["point"])
	if free and main.trigger_down:
		if e.state["hit"]:
			e.node.call("exec", {"cmd": "paint.pick", "point": e.state["point"]})
			e.ui.tick(0.5)
		else:
			e.ui.toast("Point to the clay.", true)

func finished(cmd: String, r: Dictionary) -> void:
	if cmd == "paint.pick":
		if r.has("color"):
			use(r["color"])
			e.ui.toast("The brush has this color now.")
		else:
			e.ui.toast("There is no paint at this point.", true)

func close() -> void:
	if _mark != null:
		_mark.queue_free()
		_mark = null

func prompt() -> String:
	return "Point to a color on the clay, and pull the trigger." if e.tool == "clay_pick" else ""

func labels() -> Array:
	return ["Trigger: take this color"] if e.tool == "clay_pick" else []
