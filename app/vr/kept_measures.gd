# SPDX-License-Identifier: LGPL-2.1-or-later
# The measurements that stay in the part: their lines and texts in the model, and their table.
# The core keeps them, and calculates them again after each change (docs/INTERFACE.md, "Kept measurements").
extends RefCounted

const U := preload("util.gd")
const BUTTONS := ["mname", "mtype", "mhide", "mdelete", "mstart", "mshow", "measurements"]
const TYPES := {"shortest": "Shortest", "longest": "Longest", "centers": "From the centre", "angle": "Angle", "x": "Along X", "y": "Along Y", "z": "Along Z"}
const AXIS_COLORS := {"x": U.C_BAD, "y": U.C_FULL, "z": U.C_FREE}
const COLOR := U.C_SNAP
const MOST := 40             # Texts at the same time. Each one needs two draw calls.
const TEXT_SIZE := 0.00042   # Metres for each pixel of the letters, at a distance of 1 m
const FIXED := ["Point of the surface", "Point of the sculpture", "Construction point"]   # The core cannot follow these points.

var ui: Node3D
var shown := true            # "Hide all" changes this. The part does not change.
var _root: Node3D
var _mesh := ArrayMesh.new()
var _labels: Array[Label3D] = []
var _places: Array[Vector3] = []
var _key: Array = []
var _eye := Vector3.INF

func setup() -> void:
	_root = Node3D.new()
	_root.name = "Measurements"
	ui.model.add_child(_root)
	var n := MeshInstance3D.new()
	n.mesh = _mesh
	n.material_override = U.flat_material(true, 3)
	n.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	_root.add_child(n)

func all() -> Array:
	return ui.state.get("measurements", [])

func _find(id: int) -> Dictionary:
	for m: Dictionary in all():
		if int(m["id"]) == id:
			return m
	return {}

# --- Keep ---

## Keeps the measurement between these ends. Refer to measure_tool.gd for the ends. Gives the answer of the core.
func keep(picks: Array) -> Dictionary:
	var free := FIXED.duplicate()
	var r := _add(picks, free)
	if not r.get("ok", false) and picks.any(func(s: Dictionary) -> bool: return s.get("text", "") == "Centre of the face"):
		free.append("Centre of the face")   # The centre of a flat face without a round edge
		r = _add(picks, free)
	if not r.get("ok", false):
		ui.toast(str(r.get("error", "")), true)
		return r
	shown = true
	var fixed: bool = picks.any(func(s: Dictionary) -> bool: return s["kind"] == "at" and (int(s["body"]) == 0 or s["text"] in free))
	ui.toast("%s: the measurement stays in the part.%s" % [r["name"], " A point of a surface does not move with the part." if fixed else ""])
	return r

func _add(picks: Array, free: Array) -> Dictionary:
	var c := {"cmd": "measure.add"}
	for i in picks.size():
		c["abc"[i]] = ui.part.sizes.side(picks[i], not picks[i].get("text", "") in free)
	return ui.exec(c, true)

# --- Table ---

## The value with its unit
static func text(m: Dictionary) -> String:
	return U.num(float(m["value"]), 2) + "\u00b0" if m["of"] == "angle" else U.length(float(m["value"]), 2)

## The types of value that these ends can have
static func types(m: Dictionary) -> Array:
	var out: Array = []
	if m.has("distance"):
		out = ["shortest", "longest"] + (["centers"] if m.has("centers") else [])
	if m.has("angle"):
		out.append("angle")
	return out + (["x", "y", "z"] if m.has("distance") else [])

func rows() -> Array:
	var out: Array = []
	for m: Dictionary in all():
		var i := str(int(m["id"]))
		var bad: bool = str(m.get("error", "")) != ""
		var hid: bool = m.get("hidden", false)
		out.append([{"id": "mname:" + i, "text": m["name"], "w": 0.28, "col": U.C_DIM if hid else U.C_TEXT},
			{"text": "Lost" if bad else text(m), "w": 0.2, "col": U.C_BAD if bad else U.C_ACCENT},
			{"id": "mtype:" + i, "text": TYPES.get(m["of"], ""), "w": 0.24, "align": 1, "off": bad or types(m).size() < 2},
			{"id": "mhide:" + i, "text": "Show" if hid else "Hide", "w": 0.12, "align": 1},
			{"id": "mdelete:" + i, "text": "Delete", "w": 0.16, "bg": Color("4a3340"), "align": 1}])
		if bad:
			out.append([{"text": str(m["error"]), "w": 1.0, "col": U.C_BAD}])
	if out.is_empty():
		out.append([{"text": "Start \"Measure\", set two ends, and push \"Keep\".", "w": 1.0, "col": U.C_DIM}])
	return ["Measurements", out, [{"id": "mstart", "text": "Measure", "w": 0.3, "align": 1, "bg": Color("20734a"), "off": ui.part.bodies.is_empty()},
		{"id": "mshow", "text": "Hide all" if shown else "Show all", "w": 0.25, "align": 1, "off": all().is_empty()}]]

func press(k: String, a: String) -> void:
	var m := _find(int(a))
	match k:
		"mstart":
			ui.table.visible = false
			ui.action("measure_part")
			return
		"measurements":
			ui._show_table("measurements", false)
			return
		"mshow":
			shown = not shown
			ui._show_table("measurements", false)
			return
	if m.is_empty():
		return
	match k:
		"mname":
			ui.ask("New name", m["name"], func(n: String) -> void: ui.exec({"cmd": "measure.set", "id": m["id"], "name": n}), "", Callable(), true)
		"mtype":
			var l := types(m)
			if l.is_empty():   # The core calculates it now.
				return
			ui.exec({"cmd": "measure.set", "id": m["id"], "of": l[(l.find(m["of"]) + 1) % l.size()]})
		"mhide":
			ui.exec({"cmd": "measure.set", "id": m["id"], "hidden": not m.get("hidden", false)})
		"mdelete":
			ui.exec({"cmd": "measure.delete", "id": m["id"]})

# --- Display ---

## The measurements that the user can see
func visible() -> Array:
	return all().filter(func(m: Dictionary) -> bool: return not m.get("hidden", false) and str(m.get("error", "")) == "" and not m.get("bodies", []).any(func(b: Variant) -> bool: return int(b) != 0 and ui.part.is_hidden(int(b))))

## The lines of a measurement: [[from, to, color, width], ...], and the place of its text
static func lines(m: Dictionary) -> Dictionary:
	var of: String = m["of"]
	var p: Array = m.get({"centers": "center_points", "longest": "longest_points"}.get(of, "center_points" if of in ["x", "y", "z"] and m.has("center_points") else "points"), []).map(func(a: Array) -> Vector3: return U.v3(a))
	if p.size() == 3:
		return {"lines": [[p[1], p[0], COLOR, 1.3], [p[1], p[2], COLOR, 1.3]], "at": p[1]}
	if p.size() != 2:
		return {}
	if not AXIS_COLORS.has(of):
		return {"lines": [[p[0], p[1], COLOR, 1.3]], "at": (p[0] + p[1]) * 0.5}
	var to: Vector3 = p[0]
	to["xyz".find(of)] = p[1]["xyz".find(of)]
	return {"lines": [[p[0], to, AXIS_COLORS[of], 1.3], [to, p[1], Color(COLOR, 0.6), 0.6]], "at": (p[0] + to) * 0.5}

## Each frame. The lines face the eye, so a large movement of the eye makes them again.
func update() -> void:
	_root.visible = shown and ui.active == 0 and ui._mode() == null and not ui.clay.hides_part() and not all().is_empty()
	if not _root.visible:
		for l in _labels:
			l.visible = false
		return
	var t: Transform3D = ui.model.global_transform
	var eye: Vector3 = t.affine_inverse() * ui.eye()
	var key := [all(), U.inches, ui.state.get("solids", {})]
	if key != _key or _eye == Vector3.INF or eye.distance_to(_eye) > 0.04 * eye.distance_to(_middle()):
		if key != _key:
			_key = key.duplicate()
			_write(visible())
		_eye = eye
		_draw(eye)
	for i in _places.size():
		var p := t * _places[i]
		_labels[i].global_transform = Transform3D(U.facing(p, ui.eye()).scaled(Vector3.ONE * maxf(p.distance_to(ui.eye()), 0.1)), p)
		_labels[i].visible = true
	for i in range(_places.size(), _labels.size()):
		_labels[i].visible = false

func _middle() -> Vector3:
	return _places[0] if not _places.is_empty() else Vector3.ZERO

func _write(l: Array) -> void:
	_places.clear()
	for m: Dictionary in l.slice(-MOST):
		var q := lines(m)
		if q.is_empty():
			continue
		if _labels.size() <= _places.size():
			_labels.append(ui._label(32, TEXT_SIZE))
		var automatic: bool = str(m["name"]).get_slice("_", 0) in ["distance", "angle"] and str(m["name"]).get_slice("_", 1).is_valid_int()
		_labels[_places.size()].text = text(m) if automatic else "%s\n%s" % [m["name"], text(m)]
		_places.append(q["at"])

func _draw(eye: Vector3) -> void:
	var r := U.Ribbons3.new()
	r.eye = eye
	for m: Dictionary in visible():
		for l: Array in lines(m).get("lines", []):
			r.seg3(l[0], l[1], 0.0022 * l[3], l[2])
			r.dot3(l[0], 0.0055, l[2])
			r.dot3(l[1], 0.0055, l[2])
	r.commit(_mesh)
