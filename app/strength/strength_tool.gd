# SPDX-License-Identifier: LGPL-2.1-or-later
# "Strength": calculates the stress and the movement of one solid. The user selects faces that cannot move, and faces with a force.
# The calculation can be slow. Thus it starts only with the button "Start", on its own thread, and the user can stop it. The part does not change.
extends RefCounted

const U := preload("res://vr/util.gd")
const Weight := preload("res://vr/weight.gd")
const BLUE := Color(0.15, 0.45, 1.0, 0.7)
const ORANGE := Color(1.0, 0.55, 0.05, 0.7)
## Typical values: stiffness and strength in MPa, Poisson's ratio, and the strength between the layers of a printed part (a part of the strength).
const MATERIALS := {"PLA": [3000, 50, 0.35, 0.5], "PETG": [2000, 45, 0.38, 0.4], "ABS": [2000, 35, 0.37, 0.3], "ASA": [2000, 40, 0.37, 0.3],
	"Nylon": [1500, 45, 0.4, 0.5], "Polycarbonate": [2300, 60, 0.37, 0.4], "Acrylic": [3000, 65, 0.37, 1.0], "Resin": [2200, 45, 0.37, 0.8], "Aluminium": [69000, 250, 0.33, 1.0],
	"Steel": [205000, 250, 0.29, 1.0], "Stainless steel": [193000, 215, 0.29, 1.0], "Brass": [100000, 150, 0.34, 1.0], "Copper": [117000, 70, 0.34, 1.0], "Titanium": [114000, 830, 0.34, 1.0]}
const WAYS := ["in", "out", "+X", "-X", "+Y", "-Y", "+Z", "-Z"]
const WARNING := "This calculation can be slow. The quick one usually needs some seconds, and the fine one much longer. You can continue to work, and you can stop it."

const BUTTONS := ["stress_fix", "stress_fix_no", "stress_add", "stress_force", "stress_way", "stress_no", "stress_mat", "stress_use", "stress_limit", "stress_stiff", "stress_fine",
	"stress_go", "stress_stop", "stress_end", "stress_see", "stress_bend", "stress_colors", "stress_back"]

var ui: Node3D
var on := false
var body := 0
var fixed: Array = []            # Faces: {n, p, d}. p: a point on the face in the model. d: the direction out of the solid at this point.
var loads: Array = []            # {faces, newton, way}. newton: a number or an expression
var material := "PLA"
var strength := 50.0
var stiffness := 3000.0
var fine := false
var bend := false                # Shows the movement much larger than it is.
var relative := false            # The colors go to the largest stress, and not to the strength of the material.
var choosing := false            # The list of the materials is open.
var state := {}
var node: RefCounted
var _mesh_of: Variant = null     # The mesh of the solid for these faces
var _given := {}                 # The values of the last start
var _cells := 0                  # Of the result that is visible
var _wait := 0.0
var _seen: Array = []
var _top := 1.0                  # The size of the solid
var _view := MeshInstance3D.new()
var _marks := MeshInstance3D.new()
var _marks_mesh := ArrayMesh.new()
var _arrows := MeshInstance3D.new()
var _arrows_mesh := ArrayMesh.new()
var _mark := MeshInstance3D.new()
var _mark_at := Vector3.INF

func setup() -> void:
	if ClassDB.class_exists("VrStrength"):
		node = ClassDB.instantiate("VrStrength")
	_view.material_override = material_()
	_marks.mesh = _marks_mesh
	_marks.material_override = U.flat_material(false, 1)
	_arrows.mesh = _arrows_mesh
	_arrows.material_override = _marks.material_override
	_mark.mesh = Weight.mark_mesh(Color(1.0, 0.3, 0.3))
	_mark.material_override = U.flat_material(true, 3)
	for n: Node3D in [_view, _marks, _arrows, _mark]:
		n.visible = false
		ui.model.add_child(n)

static func material_() -> ShaderMaterial:
	var m := ShaderMaterial.new()
	m.shader = load("res://strength/stress.gdshader")
	return m

func solids() -> Array:
	return ui.part.bodies.keys().filter(func(id: int) -> bool: return ui.part.bodies[id]["solid"] and not ui.part.is_hidden(id))

## The solid of the selection, or the only visible solid, or 0
func find_body() -> int:
	for s: Dictionary in ui.part.sel:
		if int(s.get("body", 0)) in solids():
			return int(s["body"])
	return body if body in solids() else solids()[0] if solids().size() == 1 else 0

func start() -> void:
	var b := find_body()
	if b != body or not on:
		if b != body:
			fixed = []
			loads = []
		_clear()
		body = b
		_mesh_of = ui.part.bodies[b]["mesh"]
		_top = (_mesh_of as ArrayMesh).get_aabb().size.length()
		var m := str(ui.part.look(b).get("material", ""))
		if MATERIALS.has(m):
			use(m)
	on = true
	choosing = false
	_draw_marks()

func end() -> void:
	on = false
	_clear()
	for n: Node3D in [_view, _marks, _arrows, _mark]:
		n.visible = false

func _clear() -> void:
	_factor = -1.0
	if node != null:
		node.exec({"cmd": "clear"})
	state = {}
	_given = {}
	_cells = 0
	_view.mesh = null
	_mark_at = Vector3.INF

func use(m: String) -> void:
	material = m
	stiffness = MATERIALS[m][0]
	strength = MATERIALS[m][1]

func running() -> bool:
	return state.get("running", false)

func result() -> Dictionary:
	return state.get("result", {})

func newton(l: Dictionary) -> float:
	return float(ui.cad.exec({"cmd": "eval", "expr": l["newton"]}).get("value", 0.0))

func _poisson() -> float:
	return MATERIALS[material][2]

# --- Faces ---

## The selected faces of the solid. An element of a different solid is not in the list.
func picked() -> Array:
	return ui.part.sel.filter(func(s: Dictionary) -> bool: return s.get("kind", "") == "face" and int(s.get("body", 0)) == body)

func _faces() -> Array:
	var out: Array = []
	for s: Dictionary in picked():
		out.append(face(int(s["n"])))
	return out

func face(n: int) -> Dictionary:
	var t: PackedVector3Array = ui.cad.face_triangles(body, n)
	var best := 0
	var most := -1.0
	for i in range(0, t.size() - 2, 3):   # A point in the largest triangle is not near an edge.
		var a := (t[i + 1] - t[i]).cross(t[i + 2] - t[i]).length()
		if a > most:
			most = a
			best = i
	if t.is_empty():
		return {"n": n, "p": Vector3.ZERO, "d": Vector3.UP}
	return {"n": n, "p": (t[best] + t[best + 1] + t[best + 2]) / 3.0, "d": (t[best + 1] - t[best]).cross(t[best + 2] - t[best]).normalized() * _side()}

var _factor := -1.0              # Refer to factor(). Less than 0: not known
var _state_of: Variant = null
var _sides := {}
## 1 if the corners of the triangles go counterclockwise when you look from the outside. If not, -1.
func _side() -> float:
	if _sides.get("mesh") != _mesh_of:
		var v := 0.0
		var t: PackedVector3Array = ui.cad.face_triangles(body, 0)
		for i in range(0, t.size() - 2, 3):
			v += t[i].dot(t[i + 1].cross(t[i + 2]))
		_sides = {"mesh": _mesh_of, "v": 1.0 if v >= 0.0 else -1.0}
	return _sides["v"]

func _triangles(faces: Array) -> PackedVector3Array:
	var out := PackedVector3Array()
	for f: Dictionary in faces:
		out.append_array(ui.cad.face_triangles(body, f["n"]))
	return out

## The mean direction out of the solid. Zero for a full hole.
func _normal(faces: Array) -> Vector3:
	var t := _triangles(faces)
	var n := Vector3.ZERO
	var area := 0.0
	for i in range(0, t.size() - 2, 3):
		var c := (t[i + 1] - t[i]).cross(t[i + 2] - t[i])
		n += c
		area += c.length()
	return n.normalized() * _side() if n.length() > 0.1 * area else Vector3.ZERO

func direction(l: Dictionary) -> Vector3:
	if l["way"] in ["in", "out"]:
		return _normal(l["faces"]) * (-1.0 if l["way"] == "in" else 1.0)
	var v := Vector3.ZERO
	v["XYZ".find(l["way"][1])] = 1.0 if l["way"][0] == "+" else -1.0
	return v

## After a change of the part, the faces can have other numbers. The face at the same point is the same face.
func _find_again() -> void:
	var lost := 0
	for list: Array in [fixed] + loads.map(func(l: Dictionary) -> Array: return l["faces"]):
		for i in range(list.size() - 1, -1, -1):
			var f: Dictionary = list[i]
			var h: Dictionary = ui.cad.pick_ray(body, f["p"] + f["d"] * 0.05, -f["d"])
			if h.is_empty() or (h["position"] as Vector3).distance_to(f["p"]) > 0.1 or (h["normal"] as Vector3).dot(f["d"]) < 0.9:
				list.remove_at(i)
				lost += 1
			else:
				f["n"] = int(h["face"])
	loads = loads.filter(func(l: Dictionary) -> bool: return not l["faces"].is_empty())
	if lost > 0:
		ui.toast("Strength: %d of the faces moved or changed. Select them again." % lost, true)

# --- Calculation ---

## The reason why the calculation cannot start, or ""
func need() -> String:
	if node == null:
		return "This version of the app does not have the library for the strength."
	if fixed.is_empty():
		return "Select the faces that cannot move, for example at the screws. Then push \"Hold\"."
	if loads.is_empty():
		return "Select the faces where a force pushes or pulls. Then push \"Force\"."
	for l: Dictionary in loads:
		if direction(l) == Vector3.ZERO:
			return "This face has no one direction. Change the direction of the force to an axis."
		if newton(l) <= 0.0:
			return "Each force must be more than 0 N."
	return ""

func go() -> void:
	_factor = -1.0
	if need() != "":
		ui.toast(need(), true)
		return
	_clear()
	_given = {"stiffness": stiffness, "poisson": _poisson(), "fixed": _numbers(fixed), "loads": _plain(), "newton": loads.map(newton), "fine": fine}
	var up := Vector3.ZERO
	var side := int(ui.part.look(body).get("print_face", 0))
	if side > 0:
		up = _normal([{"n": side}])
	node.exec({"cmd": "start", "triangles": ui.cad.face_triangles(body, 0), "fixed": _triangles(fixed), "stiffness": stiffness, "poisson": _poisson(), "layers": up, "cells": 250000 if fine else 32000,
		"loads": loads.map(func(l: Dictionary) -> Dictionary: return {"triangles": _triangles(l["faces"]), "force": direction(l) * newton(l)})})
	_given["layers"] = up != Vector3.ZERO
	state = node.exec({"cmd": "state"})
	_wait = 0.0

func _numbers(faces: Array) -> Array:
	return faces.map(func(f: Dictionary) -> int: return f["n"])

func _plain() -> Array:
	return loads.map(func(l: Dictionary) -> Array: return [_numbers(l["faces"]), direction(l)])

## The movement and the stress are in proportion to the force. Thus a new size of the force needs no new calculation.
## Gives the factor for the stress, or 0 if a new calculation is necessary.
func factor() -> float:
	if _factor < 0.0 or not is_same(_state_of, ui.state):   # A variable can change the force.
		_state_of = ui.state
		_factor = _find_factor()
	return _factor

func _find_factor() -> float:
	if _given.is_empty() or _given["poisson"] != _poisson() or _given["fixed"] != _numbers(fixed) or _given["loads"] != _plain():
		return 0.0
	var k: float = newton(loads[0]) / _given["newton"][0]
	for i in loads.size():
		if absf(newton(loads[i]) / _given["newton"][i] - k) > 1e-6 * k:
			return 0.0
	return k

func stress() -> float:
	return float(result().get("stress", 0.0)) * factor()

func move() -> float:
	return float(result().get("move", 0.0)) * factor() * _given.get("stiffness", stiffness) / stiffness

func layer_limit() -> float:
	return strength * MATERIALS[material][3] if _given.get("layers", false) else 0.0

## How many times larger the force can be before the stress is at the limit. 0: not known
func safety() -> float:
	var s := strength / stress() if stress() > 0.0 else 0.0
	var l := float(result().get("layer", 0.0)) * factor()
	return minf(s, layer_limit() / l) if layer_limit() > 0.0 and l > 0.0 else s

## The results for the table: [text, bad]
func lines() -> Array:
	var r := result()
	var out: Array = []
	if r.is_empty():
		return out
	if factor() == 0.0:
		return [["The faces, the directions or the material changed. Push \"Start\" again.", true]]
	var s := safety()
	out.append(["The part can hold approximately %s times this force." % U.num(s, 1) if s >= 1.0 else "Too weak. The part can hold only %d %% of this force." % int(s * 100.0), s < 1.0])
	if s >= 1.0 and s < 2.0:
		out.append(["This is not much. A factor of 2 or more is usual.", true])
	if layer_limit() > 0.0:
		out.append(["Pull between the layers: %s of %s MPa" % [U.num(float(r["layer"]) * factor(), 2), U.num(layer_limit(), 1)], float(r["layer"]) * factor() > layer_limit()])
	if move() > 0.1 * _top:
		out.append(["The movement is very large. The result is not exact.", true])
	if not running():
		if float(r["wall"]) < 3.0:
			out.append(["Some walls are too thin for this calculation. The real stress can be larger.%s" % ("" if fine else " Select \"Fine\"."), true])
		elif float(r["change"]) > 0.1 and not r["at_fixed"]:
			out.append(["The last two steps are different by %d %%. At a sharp inner corner, this is usual: a fillet makes the part stronger.%s" % [int(float(r["change"]) * 100.0), "" if fine else " \"Fine\" is more exact."], true])
	if r["at_fixed"]:
		out.append(["The largest stress is at the edge of a held face. There, the calculated value is usually too large.", false])
	return out

func text() -> String:
	if running():
		var t := "Step %d of %d: %d %%." % [int(state.get("grid", 0)) + 1, 3 if _given["fine"] else 2, int(100.0 * float(state["progress"]))]
		var left := float(state.get("next_seconds", 0.0)) * (1.0 - float(state["progress"]))
		return t + (" Approximately %d s more for this step." % ceili(left) if left > 1.0 else "") + ("" if result().is_empty() else " The colors show the result of the last step.")
	if str(state.get("failure", "")) != "":
		return state["failure"] + "."
	return need()

## Call in each frame, after the function that shows the solids.
func update() -> void:
	if not on:
		return
	if not ui.part.bodies.has(body) or not ui.part.bodies[body]["solid"]:
		end()
		if ui.table.visible and ui._table_kind == "strength":
			ui.table.visible = false
		return
	if ui.part.bodies[body]["mesh"] != _mesh_of:
		var had := not _given.is_empty()
		_clear()
		_mesh_of = ui.part.bodies[body]["mesh"]
		_top = (_mesh_of as ArrayMesh).get_aabb().size.length()
		_find_again()
		_draw_marks()
		if had:
			ui.toast("The part changed. Start the strength calculation again.")
		_show()
	if running():
		_wait -= ui.get_process_delta_time()
		if _wait <= 0.0:
			_wait = 0.2
			state = node.exec({"cmd": "state"})
			if int(result().get("cells", 0)) != _cells:
				_cells = int(result()["cells"])
				_view.mesh = node.mesh()
				_view.custom_aabb = (_mesh_of as ArrayMesh).get_aabb().grow(_top * 0.1)
	var seen: Array = [picked().size(), running(), int(100.0 * float(state.get("progress", 0.0))), _cells]
	if seen != _seen:
		_seen = seen
		_show()
	var here: bool = ui.active == 0 and ui._mode() == null and int(ui.state.get("show_before", 0)) == 0 and not ui.section.active() and not ui.surface.on and not ui.part.is_hidden(body) and not ui.clay.hides_part()
	_view.visible = here and _view.mesh != null and factor() > 0.0
	_marks.visible = here and not _view.visible   # They would hide the colors of the stress.
	_arrows.visible = here
	_mark.visible = _view.visible and _mark_at != Vector3.INF
	if _view.visible:
		ui.part.bodies[body]["node"].visible = false   # The colored surface is at the same place.
		var m: ShaderMaterial = _view.material_override
		var k := factor()
		m.set_shader_parameter("limit", maxf((stress() if relative else strength) / k, 1e-6))
		m.set_shader_parameter("layer_limit", layer_limit() / k if layer_limit() > 0.0 and not relative else 1.0e9)
		m.set_shader_parameter("bend", 0.08 * _top / maxf(float(result()["move"]), 1e-9) if bend else 0.0)
	if _mark.visible:
		Weight.pose(_mark, _mark_at, ui.eye(), 0.008)

## Colors the held faces blue, and the faces with a force orange. An arrow shows each force.
func _draw_marks() -> void:
	var r := U.Ribbons.new()
	for g: Array in [[fixed, BLUE]] + loads.map(func(l: Dictionary) -> Array: return [l["faces"], ORANGE]):
		var t := _triangles(g[0])
		for i in range(0, t.size() - 2, 3):   # A small distance in front of the face
			var n := (t[i + 1] - t[i]).cross(t[i + 2] - t[i]).normalized() * _side() * _top * 0.0005
			for c in 3:
				r.v.append(t[i + c] + n)
		r._fill(t.size(), g[1])
	r.commit(_marks_mesh)
	r = U.Ribbons.new()
	for l: Dictionary in loads:
		var d := direction(l)
		if d == Vector3.ZERO or l["faces"].is_empty():
			continue
		var long := _top * 0.2
		var at: Vector3 = l["faces"][0]["p"]
		if d.dot(l["faces"][0]["d"]) < 0.0:   # The point of the arrow is at the face.
			at -= d * long
		_arrow(r, at, d, long)
	r.commit(_arrows_mesh)

static func _arrow(r: U.Ribbons, at: Vector3, d: Vector3, long: float) -> void:
	var x := d.cross(Vector3.RIGHT if absf(d.x) < 0.7 else Vector3.UP).normalized() * long
	var y := d.cross(x)
	var n := r.v.size()
	for i in 8:
		var a := x * cos(TAU * i / 8.0) + y * sin(TAU * i / 8.0)
		var b := x * cos(TAU * (i + 1) / 8.0) + y * sin(TAU * (i + 1) / 8.0)
		var mid := at + d * long * 0.65
		r.v.append_array([at + a * 0.03, at + b * 0.03, mid + b * 0.03, at + a * 0.03, mid + b * 0.03, mid + a * 0.03, mid + a * 0.1, mid + b * 0.1, at + d * long, mid + a * 0.1, mid, mid + b * 0.1])
	r._fill(r.v.size() - n, Color(ORANGE, 1.0))

# --- Table ---

func _show() -> void:
	if ui.table.visible and ui._table_kind == "strength":
		ui._show_table("strength", false)

static func _count(n: int) -> String:
	return "1 face" if n == 1 else "%d faces" % n

func rows() -> Array:
	if choosing:
		return _material_rows()
	var out: Array = []
	var some := picked().size()
	var t := text()
	if t != "":
		for l: String in ui.hand_panel._wrap(t, 730.0, 28):
			out.append([{"text": l, "w": 1.0, "col": U.C_ACCENT}])
	var found := lines()
	for l: Array in found:
		for w: String in ui.hand_panel._wrap(l[0], 730.0, 28):
			out.append([{"text": w, "w": 1.0, "col": U.C_BAD if l[1] else U.C_FULL}])
	if not found.is_empty() and factor() > 0.0:
		out.append([{"id": "stress_see:stress", "text": "Largest stress: %s MPa" % U.num(stress(), 2), "w": 0.5}, {"id": "stress_see:move", "text": "Largest movement: %s" % U.length(move(), 3), "w": 0.5}])
		out.append([{"id": "stress_colors", "text": "Red: %s" % ("the largest stress" if relative else "the strength"), "w": 0.5}, {"id": "stress_bend", "text": "Show the movement larger", "w": 0.5, "bg": U.C_ON if bend else U.C_KEY}])
	out.append([{"text": "Held faces (blue): %d" % fixed.size(), "w": 0.4}, {"id": "stress_fix", "text": "Hold %s" % _count(some) if some > 0 else "Hold", "w": 0.35, "align": 1, "off": some == 0, "bg": Color("20734a") if some > 0 and fixed.is_empty() else U.C_KEY},
		{"id": "stress_fix_no", "text": "Remove", "w": 0.25, "align": 1, "off": fixed.is_empty()}])
	for i in loads.size():
		var l: Dictionary = loads[i]
		out.append([{"id": "stress_force:%d" % i, "text": "%s N on %s" % [U.num(newton(l), 2), _count(l["faces"].size())], "w": 0.4},
			{"id": "stress_way:%d" % i, "text": {"in": "Into the face", "out": "Out of the face"}.get(l["way"], "Along %s" % l["way"]), "w": 0.35, "align": 1}, {"id": "stress_no:%d" % i, "text": "Remove", "w": 0.25, "align": 1}])
	out.append([{"text": "Forces (orange): %d" % loads.size(), "w": 0.4}, {"id": "stress_add", "text": "Force on %s" % _count(some) if some > 0 else "Force", "w": 0.35, "align": 1, "off": some == 0, "bg": Color("20734a") if some > 0 and not fixed.is_empty() and loads.is_empty() else U.C_KEY}])
	out.append([{"id": "stress_mat", "text": material, "w": 0.3}, {"id": "stress_limit", "text": "Strength: %s MPa" % U.num(strength, 1), "w": 0.35}, {"id": "stress_stiff", "text": "Stiffness: %s MPa" % U.num(stiffness, 0), "w": 0.35}])
	if not running():
		if result().is_empty():
			for l: String in ui.hand_panel._wrap(WARNING, 730.0, 28):
				out.append([{"text": l, "w": 1.0, "col": U.C_ACCENT}])
		for l: String in ui.hand_panel._wrap("This is an estimate for a solid part without empty spaces in it. It is not a proof that the part is safe.%s" % ("" if layer_limit() > 0.0 or MATERIALS[material][3] == 1.0 else " A printed part is weaker between its layers. To include this, set its print side first."), 730.0, 28):
			out.append([{"text": l, "w": 1.0, "col": U.C_DIM}])
	var foot: Array = [{"id": "stress_fine", "text": "Fine (slow)" if fine else "Quick", "w": 0.3, "align": 1, "off": running()},
		{"id": "stress_stop", "text": "Stop", "w": 0.25, "align": 1} if running() else {"id": "stress_go", "text": "Start", "w": 0.25, "align": 1, "off": need() != "", "bg": Color("20734a")},
		{"id": "stress_end", "text": "Complete", "w": 0.28, "align": 1}]
	return ["Strength of %s" % ui.part.solid_name(body), out, foot]

func _material_rows() -> Array:
	var out: Array = []
	for m: String in MATERIALS:
		if out.is_empty() or out[-1].size() == 3:
			out.append([])
		out[-1].append({"id": "stress_use:" + m, "text": m, "w": 1.0 / 3.0, "align": 1, "bg": U.C_ON if m == material else U.C_KEY})
	for l: String in ui.hand_panel._wrap("These materials have typical values. Your material can be different: type the values of its data sheet.", 730.0, 28):
		out.append([{"text": l, "w": 1.0, "col": U.C_DIM}])
	return ["Material for the strength", out, [{"id": "stress_back", "text": "Back", "w": 0.25, "align": 1}]]

## Opens the number pad. use_: gets the text of a number from `least` to `most`.
func _ask(title: String, value: String, least: float, most: float, use_: Callable) -> void:
	ui.ask(title, value, func(e: String) -> void:
		var v: Dictionary = ui.cad.exec({"cmd": "eval", "expr": e})
		if not v.get("ok", false) or float(v["value"]) < least or float(v["value"]) > most:
			ui.toast("Type a value from %s to %s." % [U.num(least), U.num(most, 0)], true)
			return
		use_.call(e, float(v["value"]))
		_factor = -1.0
		_draw_marks()
		_show(), "")

func press(k: String, a: String) -> void:
	_factor = -1.0
	match k:
		"stress_fix":
			var have := _numbers(fixed)
			fixed.append_array(_faces().filter(func(f: Dictionary) -> bool: return not f["n"] in have))
			ui.part.sel.clear()
		"stress_fix_no":
			fixed = []
		"stress_add":
			var l := _faces()
			if not l.is_empty():
				_ask("Force in N (10 N is approximately 1 kg)", "10", 0.001, 1.0e7, func(e: String, _v: float) -> void:
					loads.append({"faces": l, "newton": e, "way": "-Z" if _normal(l) == Vector3.ZERO else "in"})
					ui.part.sel.clear())
		"stress_force":
			_ask("Force in N (10 N is approximately 1 kg)", loads[int(a)]["newton"], 0.001, 1.0e7, func(e: String, _v: float) -> void: loads[int(a)]["newton"] = e)
		"stress_way":
			var l: Dictionary = loads[int(a)]
			l["way"] = WAYS[(WAYS.find(l["way"]) + 1) % WAYS.size()]
			if direction(l) == Vector3.ZERO:   # A full hole has no "into the face".
				l["way"] = "+X"
		"stress_no":
			loads.remove_at(int(a))
		"stress_mat":
			choosing = true
		"stress_back":
			choosing = false
		"stress_use":
			use(a)
			choosing = false
		"stress_limit":
			_ask("Strength in MPa", U.num(strength, 2), 0.01, 10000.0, func(_e: String, v: float) -> void: strength = v)
		"stress_stiff":
			_ask("Stiffness (Young's modulus) in MPa", U.num(stiffness, 2), 0.1, 1.0e6, func(_e: String, v: float) -> void: stiffness = v)
		"stress_fine":
			fine = not fine
		"stress_go":
			go()
			if running():
				ui.toast("The calculation started. It can be slow. Push \"Stop\" to end it.")
		"stress_stop":
			node.exec({"cmd": "stop"})
		"stress_end":
			end()
			ui.table.visible = false
			return
		"stress_see":
			_mark_at = result()["%s_at" % a]
			ui.view.finish()
			ui.view.fit(_mark_at, maxf(_top * 0.4, 20.0), ui.head)
		"stress_colors":
			relative = not relative
		"stress_bend":
			bend = not bend
	_draw_marks()
	_show()
