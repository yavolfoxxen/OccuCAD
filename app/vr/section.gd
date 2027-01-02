# SPDX-License-Identifier: LGPL-2.1-or-later
# The section view. It hides the solids on one side of a plane. The second hand moves the plane.
# In a sketch, the plane is the sketch plane, and the side near the user is hidden ("Cut at sketch").
extends RefCounted

const U := preload("util.gd")
const Shaders := preload("shaders.gd")
const SNAP := 8.0        # Degrees. A plane near an axis of the model goes to the axis.
const INSIDE := Color("e09c61")          # The cut surface
const INSIDE_SKETCH := Color("8b98a8")   # In a sketch. The lines and the points must be clear on it.
const GAP := 0.01        # A face on the sketch plane must stay visible.
const FREE := Vector4(0, 0, 0, -1)

var ui: Node3D
var on := false
var in_sketch := false   # The cut at the sketch plane. It stops when the sketch closes.
var moving := false      # The plane follows the second hand.
var at := Vector3.ZERO   # Point of the plane, in the model.
var normal := Vector3.UP # In the model. The side in this direction is hidden.
var _free := Vector3.UP  # Normal before the snap.
var _last := Transform3D.IDENTITY
var _model := Transform3D.IDENTITY
var _solids := {}        # Color -> material
var _line: ShaderMaterial
var _flat: ShaderMaterial
var _mesh := ArrayMesh.new()
var _shown := false
var _side := 0.0         # Side of the sketch plane where the eye is
var _kept: Array = []    # Point and normal of the section view of the part, during a sketch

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
	_free = (inv.basis * v).normalized() if v.length() > 0.01 else Vector3.UP
	_snap(45.1)
	_free = normal
	_last = ui.off.grip
	_model = ui.model.global_transform
	if through(_axes(picked), (inv.basis * v).normalized() if v.length() > 0.01 else Vector3.UP):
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
	_free = n.normalized()
	normal = _free
	if axes.size() == 1:   # A view along an axis of the model is best.
		_snap(45.1)
		if absf(normal.dot(dir)) > 1e-4:
			normal = _free
	return true

func stop() -> void:
	on = false
	moving = false

## The movement of the hand moves the plane. If the user moves the model, the plane goes with the model.
func follow() -> void:
	var g: Transform3D = ui.off.grip
	var m: Transform3D = ui.model.global_transform
	if m.is_equal_approx(_model) and not ui.off.squeeze_held:
		var inv := m.affine_inverse()
		var q := g.basis.orthonormalized() * _last.basis.orthonormalized().inverse()
		at += inv.basis * (g.origin - _last.origin)
		_free = (inv.basis * (q * (m.basis * _free))).normalized()
		_snap(SNAP)
	_model = m
	_last = g

func _snap(limit: float) -> void:
	normal = _free
	var i := _free.abs().max_axis_index()
	var a := Vector3.ZERO
	a[i] = signf(_free[i])
	if rad_to_deg(_free.angle_to(a)) < limit:
		normal = a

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

func hides(p: Vector3) -> bool:
	return active() and (p - at).dot(normal) > 0.0

## Start of a ray in the part that the user can see. Gives null if the ray does not go there.
func enter(o: Vector3, d: Vector3) -> Variant:
	if not hides(o):
		return o
	return U.ray_plane(o, d, at, normal)

## The plane in the world, for the shaders.
func plane() -> Vector4:
	if not active():
		return FREE
	var m: Transform3D = ui.model.global_transform
	var n := (m.basis * normal).normalized()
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
			normal = _kept[1]
			_kept = []
	elif in_sketch:
		if _kept.is_empty():
			_kept = [at, normal]
		normal = ui.view.plane.basis.z * _eye_side()
		at = ui.view.plane.origin + normal * GAP
	if not active():
		if _shown:
			_shown = false
			ui.part.use_materials(null, null, null)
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
	var p := plane()
	for m: ShaderMaterial in _solids.values():
		m.set_shader_parameter("inside", INSIDE if ui.active == 0 else INSIDE_SKETCH)
	for m: ShaderMaterial in _solids.values() + [_line, _flat]:
		m.set_shader_parameter("cut", p)
	ui.part.use_materials(_solids, _line, _flat)
	_draw()

func _draw() -> void:
	var r := U.Ribbons3.new()
	r.eye = ui.model.global_transform.affine_inverse() * ui.eye()
	if moving:
		var b: AABB = ui.part.bounds()
		var x := normal.cross(Vector3.UP if absf(normal.y) < 0.9 else Vector3.RIGHT).normalized()
		var y := normal.cross(x)
		var c := b.get_center()
		c -= normal * (c - at).dot(normal)
		var s := b.size.length() * 0.55
		var q := [c - (x + y) * s, c + (x - y) * s, c + (x + y) * s, c + (y - x) * s]
		r.quad3(q[0], q[1], q[2], q[3], Color(U.C_SNAP, 0.08))
		for i in 4:
			r.seg3(q[i], q[(i + 1) % 4], 0.003, U.C_SNAP)
	r.commit(_mesh)
