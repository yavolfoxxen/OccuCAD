# SPDX-License-Identifier: LGPL-2.1-or-later
# The section view. It hides the solids on one side of a plane, in a corner, or outside a box. The second hand moves the planes.
# In a sketch, the plane is the sketch plane, and the side near the user is hidden ("Cut at sketch").
extends RefCounted

const U := preload("util.gd")
const Shaders := preload("shaders.gd")
const Shape := preload("section_shape.gd")
const SNAP := 8.0        # Degrees. A plane near an axis of the model goes to the axis.
const INSIDE := Color("e09c61")          # The cut surface
const INSIDE_SKETCH := Color("8b98a8")   # In a sketch. The lines and the points must be clear on it.
const GAP := 0.01        # A face on the sketch plane or on a side of the box must stay visible.
const FREE := Vector4(0, 0, 0, -1)
const UNUSED := Vector4(0, 0, 0, 1)
const STEP := 1.15         # One step of the thumbstick changes the box by this factor.

var ui: Node3D
var on := false
var in_sketch := false   # The cut at the sketch plane. It stops when the sketch closes.
var moving := false      # The plane follows the second hand.
var shape := Shape.new()
var at: Vector3:         # Point of the plane, in the model.
	get: return shape.at
	set(v): shape.at = v
var normal: Vector3:     # In the model. The side in this direction is hidden.
	get: return shape.axes[0]
	set(v): shape.axes[0] = v
var whole := {}          # Solids that the section does not cut
var _free: Array[Vector3] = [Vector3.UP, Vector3.RIGHT, Vector3.BACK]   # The axes before the snap
var _last := Transform3D.IDENTITY
var _model := Transform3D.IDENTITY
var _solids := {}        # Color -> material
var _line: ShaderMaterial
var _flat: ShaderMaterial
var _mesh := ArrayMesh.new()
var _shown := false
var _side := 0.0         # Side of the sketch plane where the eye is
var _kept: Array = []    # Point, axes and type of the section view of the part, during a sketch

func setup() -> void:
	var m := MeshInstance3D.new()
	m.mesh = _mesh
	m.material_override = U.flat_material(true, 4)
	ui.model.add_child(m)

## picked: the selected elements. The plane goes through the axis of a round one, and then it does not follow the hand.
func toggle(picked := []) -> void:
	if on:
		stop()
		return
	on = true
	moving = true
	# Start with a cut through the middle of the part. The half near the user goes away.
	var inv: Transform3D = ui.model.global_transform.affine_inverse()
	at = ui.part.bounds().get_center()
	var v: Vector3 = ui.eye() - ui.model.global_transform * at
	v.y = 0.0
	var eye := (inv.basis * v).normalized() if v.length() > 0.01 else Vector3.UP
	shape.kind = Shape.PLANE
	whole = {}
	normal = near_axis(eye, 45.1)
	shape.complete(_to_eye())
	for i in 3:
		shape.half[i] = maxf(1.0, (shape.axes[i].abs() * ui.part.bounds().size).length() * 0.3)
	_free = shape.axes.duplicate()
	_last = ui.off.grip
	_model = ui.model.global_transform
	if through(_axes(picked), eye):
		moving = false
		ui.part.sel.clear()   # The hand panel then offers "Section view".
		ui.toast("The plane goes through the axis. To remove it, push \"Section view\".")

## The axes of one or two round elements: [[point, direction], ...]
func _axes(picked: Array) -> Array:
	var out: Array = []
	for s: Dictionary in picked:
		if not s["kind"] in ["face", "edge"] or s["kind"] == "edge" and ui.cad.exec({"cmd": "edge_info", "body": s["body"], "edge": s["n"]}).get("kind", "") != "circle":
			return []
		var r: Dictionary = ui.cad.exec({"cmd": "joint.axis", "on": s["body"], s["kind"]: s["n"]})
		if not r.get("ok", false) or s["kind"] == "face" and r.get("flat", false):
			return []
		out.append([U.v3(r["at"]), U.v3(r["dir"])])
	return out if out.size() < 3 else []

## Puts the plane through these axes. eye: the direction to the user. Gives false if this is not possible.
func through(axes: Array, eye: Vector3) -> bool:
	if axes.is_empty():
		return false
	var dir: Vector3 = axes[0][1]
	var n := eye - dir * eye.dot(dir)
	if n.length() < 0.01:
		n = dir.cross(Vector3.RIGHT if absf(dir.x) < 0.9 else Vector3.UP)
	if axes.size() == 2:
		n = dir.cross(axes[1][0] - axes[0][0])
		if absf(dir.dot(axes[1][1])) < 0.9999 or n.length() < 0.01:   # Not parallel, or the same axis
			return false
		n *= -1.0 if n.dot(eye) < 0.0 else 1.0
	at = axes[0][0]
	n = n.normalized()
	normal = n
	if axes.size() == 1:   # A view along an axis of the model is best.
		normal = near_axis(n, 45.1)
		if absf(normal.dot(dir)) > 1e-4:
			normal = n
	shape.complete(_to_eye() if ui != null else eye)
	_free = shape.axes.duplicate()
	return true

## The direction from the planes to the eye, in the model
func _to_eye() -> Vector3:
	return ((ui.model.global_transform.affine_inverse() * (ui.eye() as Vector3)) - at).normalized()

func stop() -> void:
	on = false
	moving = false

## The second hand moves the planes again.
func move() -> void:
	moving = true
	_free = shape.axes.duplicate()
	_last = ui.off.grip
	_model = ui.model.global_transform

## The next type of cut. The planes stay at their position, and the corner opens to the user. Gives the name of the type.
func next(step := 1) -> String:
	shape.kind = posmod(shape.kind + step, Shape.NAMES.size())
	shape.complete(_to_eye())
	_free = shape.axes.duplicate()
	return Shape.NAMES[shape.kind]

func name_of() -> String:
	return Shape.NAMES[shape.kind]

func is_box() -> bool:
	return shape.kind == Shape.BOX

func resize(step: int) -> void:
	shape.half = (shape.half * pow(STEP, step)).clamp(Vector3.ONE * 0.5, Vector3.ONE * 1e5)

## The section cuts these solids, or it shows them complete.
func toggle_whole(l: Array) -> void:
	var all := l.all(func(b: int) -> bool: return whole.has(b))
	for b: int in l:
		if all:
			whole.erase(b)
		else:
			whole[b] = true

## The movement of the hand moves the plane. If the user moves the model, the plane goes with the model.
func follow() -> void:
	var g: Transform3D = ui.off.grip
	var m: Transform3D = ui.model.global_transform
	if m.is_equal_approx(_model) and not ui.off.squeeze_held:
		var inv := m.affine_inverse()
		var q := g.basis.orthonormalized() * _last.basis.orthonormalized().inverse()
		at += inv.basis * (g.origin - _last.origin)
		for i in 3:
			_free[i] = (inv.basis * (q * (m.basis * _free[i]))).normalized()
		shape.axes = snapped_axes(_free, SNAP)
	_model = m
	_last = g

## The axis of the model that is nearest to this direction, if the angle in degrees is less than the limit. If not, the direction itself.
static func near_axis(v: Vector3, limit: float) -> Vector3:
	var i := v.abs().max_axis_index()
	var a := Vector3.ZERO
	a[i] = signf(v[i])
	return a if rad_to_deg(v.angle_to(a)) < limit else v

static func snapped_axes(free: Array[Vector3], limit: float) -> Array[Vector3]:
	var n := near_axis(free[0], limit)
	var x := (free[1] - n * n.dot(free[1])).normalized()
	var a := near_axis(x, limit)
	if absf(a.dot(n)) < 1e-4:
		x = a
	var y := n.cross(x)
	return [n, x, y if y.dot(free[2]) > 0.0 else -y]

## The section view operates in the part. A sketch has its own cut.
func active() -> bool:
	return on if ui.active == 0 else in_sketch

## Shows or hides the material in front of the sketch plane.
func toggle_sketch() -> void:
	in_sketch = not in_sketch
	_side = 0.0
	update()

## True if a visible solid is in front of the sketch plane.
func in_front() -> bool:
	if ui.active == 0:
		return false
	var p: Transform3D = ui.view.plane
	var n := p.basis.z * _eye_side()
	for id: int in ui.part.bodies:
		if ui.part.bodies[id]["solid"]:
			var b: AABB = ui.part.bodies[id]["mesh"].get_aabb()
			if (b.get_support(n) - p.origin).dot(n) > 0.05:
				return true
	return false

## 1.0 if the eye is on the side of the Z axis of the sketch, if not -1.0.
func _eye_side() -> float:
	var h: float = (ui.view.plane.affine_inverse() * (ui.model.global_transform.affine_inverse() * ui.eye())).z * ui.view.mm()
	if _side == 0.0 or h * _side < -0.02:   # Not a quick change when the eye is almost on the plane.
		_side = 1.0 if h >= 0.0 else -1.0
	return _side

## body: the solid of this point, or 0
func hides(p: Vector3, body := 0) -> bool:
	return active() and not whole.has(body) and shape.hides(p)

## The parts of a ray that the user can see on this solid. Refer to section_shape.gd.
func spans(o: Vector3, d: Vector3, body := 0) -> Array:
	return shape.spans(o, d) if active() and not whole.has(body) else [[0.0, INF]]

## One plane in the world, for the shaders.
func plane(i := 0) -> Vector4:
	if not active():
		return FREE if i == 0 else UNUSED
	if i >= shape.planes():
		return UNUSED
	var m: Transform3D = ui.model.global_transform
	var n := (m.basis * shape.axes[i]).normalized()
	return Vector4(n.x, n.y, n.z, -n.dot(m * at))

## Call in each frame, after the editors.
func update() -> void:
	if ui.part.bodies.is_empty():
		stop()
		in_sketch = false
	if ui.active == 0:
		in_sketch = false
		if not _kept.is_empty():
			at = _kept[0]
			shape.axes = _kept[1]
			shape.kind = _kept[2]
			whole = _kept[3]
			_kept = []
	elif in_sketch:
		if _kept.is_empty():
			_kept = [at, shape.axes.duplicate(), shape.kind, whole]
			shape.kind = Shape.PLANE
			whole = {}
		normal = ui.view.plane.basis.z * _eye_side()
		at = ui.view.plane.origin + normal * GAP
	if not active():
		if _shown:
			_shown = false
			ui.part.use_materials(null, null, null, {})
			_mesh.clear_surfaces()
		return
	if _line == null:
		_line = Shaders.material("LINE", false)
		_flat = Shaders.material("FLAT", false, 3)
		_line.set_shader_parameter("color", ui.part.EDGE_COLOR)
	for id: int in ui.part.bodies:
		var c: Color = ui.part.color_of(id)
		if not _solids.has(c):
			_solids[c] = Shaders.material("SOLID", false)
			_solids[c].set_shader_parameter("color", c)
	_shown = true
	for b: int in whole.keys():
		if not ui.part.bodies.has(b):
			whole.erase(b)
	var size: Vector3 = (shape.half + Vector3.ONE * GAP) * ui.model.global_basis.x.length() if shape.kind == Shape.BOX else Vector3.ZERO
	for m: ShaderMaterial in _solids.values():
		m.set_shader_parameter("inside", INSIDE if ui.active == 0 else INSIDE_SKETCH)
	for m: ShaderMaterial in _solids.values() + [_line, _flat]:
		m.set_shader_parameter("cut", plane())
		m.set_shader_parameter("cut2", plane(1))
		m.set_shader_parameter("cut3", plane(2))
		m.set_shader_parameter("half_size", size)
	ui.part.use_materials(_solids, _line, _flat, whole)
	_draw()

func _draw() -> void:
	var r := U.Ribbons3.new()
	r.eye = ui.model.global_transform.affine_inverse() * ui.eye()
	if moving:
		var size: float = ui.part.bounds().size.length() * 0.55
		var c: Vector3 = ui.part.bounds().get_center()
		for i in shape.planes():
			var a := (i + 1) % 3
			var b := (i + 2) % 3
			# The start and the end of this plane along the other two axes
			var ends: Array = []
			for k: int in [a, b]:
				var mid := 0.0 if shape.kind == Shape.BOX or k < shape.planes() else (c - at).dot(shape.axes[k])
				var far: float = shape.half[k] if shape.kind == Shape.BOX else size
				ends.append([mid if shape.kind != Shape.BOX and k < shape.planes() else mid - far, mid + far])
			for side: float in ([-1.0, 1.0] if shape.kind == Shape.BOX else [0.0]):
				var o: Vector3 = at + shape.axes[i] * side * shape.half[i]
				var q: Array = []
				for e: Array in [[0, 0], [1, 0], [1, 1], [0, 1]]:
					q.append(o + shape.axes[a] * ends[0][e[0]] + shape.axes[b] * ends[1][e[1]])
				r.quad3(q[0], q[1], q[2], q[3], Color(U.C_SNAP, 0.08))
				for n in 4:
					r.seg3(q[n], q[(n + 1) % 4], 0.003, U.C_SNAP)
	r.commit(_mesh)
