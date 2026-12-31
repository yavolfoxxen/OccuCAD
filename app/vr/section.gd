# SPDX-License-Identifier: LGPL-2.1-or-later
# The section view. It hides the solids on one side of a plane. The second hand moves the plane.
extends RefCounted

const U := preload("util.gd")
const Shaders := preload("shaders.gd")
const SNAP := 8.0        # Degrees. A plane near an axis of the model goes to the axis.
const FREE := Vector4(0, 0, 0, -1)

var ui: Node3D
var on := false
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

func setup() -> void:
	var m := MeshInstance3D.new()
	m.mesh = _mesh
	m.material_override = U.flat_material(true, 4)
	ui.model.add_child(m)

func toggle() -> void:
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

## The section operates in the part only. A sketch shows the full solid.
func active() -> bool:
	return on and ui.active == 0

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
