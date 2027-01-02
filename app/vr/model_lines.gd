# SPDX-License-Identifier: LGPL-2.1-or-later
# "Model geometry": shows the edges of the solids and the construction objects on the sketch plane. The user can select them, and their corners, middles and centres.
# A selected element becomes a guide line or a guide point that follows the solid. The core gives the lines: docs/INTERFACE.md, "sketch.model".
extends RefCounted

const U := preload("util.gd")
const DatumView := preload("datum_view.gd")
const TAP := 0.25    # Seconds. A longer push of A is a snap.
const LOOK := 0.25   # Seconds between two questions to the core. The solids can change while the sketch is open.
const NAMES := {"point": "Corner", "middle": "Middle", "center": "Centre"}

var ui: Node3D
var on := false
var lines: Array = []          # {body, edge, type, line, points: [{pos, kind, p}], radius, datum}. datum: body is a construction object
var hover: Variant = null      # {line, pos, kind, p}: the element below the pointer
var _version := -1
var _sketch := 0
var _wait := 0.0
var _held := -1.0              # Seconds since the push of A. Negative: this push has a different function.
var _picture: U.Ribbons        # The same triangles for each picture, until the lines or the width change
var _width := 0.0

## True one time for each short push of A. A trigger or a thumbstick during the push makes it a snap.
func tapped(main: Variant, off: Variant, free: bool, dt: float) -> bool:
	if main.low_down:
		_held = 0.0
	if _held < 0.0:
		return false
	_held += dt
	if not free or _held > TAP or main.trigger_held or main.trigger_up or main.step != Vector2i.ZERO or off.step != Vector2i.ZERO:
		_held = -1.0
	elif main.low_up:
		_held = -1.0
		return true
	return false

func toggle() -> void:
	if ui.active == 0:
		ui.toast("Open a sketch first.", true)
		return
	on = not on
	hover = null
	_version = -1
	lines = []
	ui.sketch._dirty = true
	if not on:
		ui.toast("The geometry of the model is hidden.")
		return
	look()
	ui.toast("There is no solid and no construction object before this sketch." if lines.is_empty() else "Select lines, corners, middles and centres of the model. Push A again to hide them.", lines.is_empty())

func update(dt: float) -> void:
	_wait -= dt
	if on and _wait <= 0.0:
		look()

## Gets the lines from the core if the solids or the sketch changed.
func look() -> void:
	_wait = LOOK
	var c := {"cmd": "sketch.model"}
	if _sketch == ui.active:
		c["version"] = _version
	var r: Dictionary = ui.cad.exec(c)
	_sketch = ui.active
	_version = int(r.get("version", -1))
	if not r.has("lines"):
		return
	lines = r["lines"]
	for l: Dictionary in lines:
		var q := PackedVector2Array()
		for p: Variant in l["line"]:
			q.append(U.v2(p))
		l["line"] = q
		l["box"] = U.box_of(q)
		for p: Dictionary in l["points"]:
			p["p"] = U.v2(p["p"])
	hover = null
	_picture = null
	ui.sketch._dirty = true
	if r.get("more", false):
		ui.toast("The model has many edges. Only a part of them shows.", true)

## The triangles for the lines and the points. w: the width of a line in millimetres
func picture(w: float) -> U.Ribbons:
	if not on:
		return null
	if _picture == null or _width != w:
		_width = w
		_picture = U.Ribbons.new()
		var dots := PackedVector2Array()
		var built := PackedVector2Array()
		for l: Dictionary in lines:
			_picture.path(l["line"], w * 0.8, Color(DatumView.COLOR if l.has("datum") else U.C_MODEL, 0.75))
			for p: Dictionary in l["points"]:
				if l.has("datum"):
					built.append(p["p"])
				else:
					dots.append(p["p"])
		_picture.dots(dots, w * 1.5, U.C_MODEL)
		_picture.dots(built, w * 1.5, DatumView.COLOR)
	return _picture

## Finds the element below the pointer. own: what the sketch has there. Its points have priority, then the points of the model, then the lines of the sketch.
func find(p: Vector2, r: float, own: Variant) -> void:
	hover = null
	if not on or own != null and (own.has("constraint") or int(own["pos"]) > 0):
		return
	var best := r
	for l: Dictionary in lines:
		if not (l["box"] as Rect2).grow(r).has_point(p) and l["type"] != "arc" and l["type"] != "circle":
			continue   # The centre of an arc can be outside its box.
		for q: Dictionary in l["points"]:
			var d := (q["p"] as Vector2).distance_to(p)
			if d < best:
				best = d
				hover = {"line": l, "pos": int(q["pos"]), "kind": q["kind"], "p": q["p"]}
	if hover != null or own != null:
		return
	for l: Dictionary in lines:
		if l["line"].size() < 2:
			continue
		var d := U.near(l["line"], l["box"], p, best)
		if d < best:
			best = d
			hover = {"line": l, "pos": 0, "kind": "", "p": p}

## Makes the guide line or the guide point. Gives its reference {geo, pos} for the tools of the sketch, or null.
func take() -> Variant:
	var l: Dictionary = hover["line"]
	var r: Dictionary = ui.exec({"cmd": "sketch.use", "body": l["body"], "edge": l["edge"], "pos": hover["pos"]})
	hover = null
	if not r.get("ok", false):
		_version = -1   # The solid changed.
		return null
	return {"geo": int(r["ref"]["geo"]), "pos": int(r["ref"]["pos"])}

## Draws the element below the pointer. Gives its text.
func draw(r: U.Ribbons, w: float) -> String:
	var l: Dictionary = hover["line"]
	r.path(l["line"], w * 1.8, U.C_ACCENT)
	if int(hover["pos"]) > 0:
		r.ring(hover["p"], w * 4.5, w * 1.2, U.C_ACCENT)
	if l.has("datum"):
		return str(ui._feature(int(l["body"])).get("name", "Construction object"))
	var size := ""
	if l["type"] == "circle":
		size = "Dia %s" % U.length(float(l["radius"]) * 2.0, 2)
	elif l["type"] == "arc":
		size = "R %s" % U.length(float(l["radius"]), 2)
	elif l["type"] == "line":
		size = U.length((l["line"][0] as Vector2).distance_to(l["line"][-1]), 2)
	return "Model: %s" % ", ".join([NAMES.get(hover["kind"], ""), size].filter(func(t: String) -> bool: return t != ""))
