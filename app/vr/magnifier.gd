# SPDX-License-Identifier: LGPL-2.1-or-later
# The magnifier. It draws the area near the pointer again, larger, in a round field. The model itself does not change.
extends RefCounted

const U := preload("util.gd")
const Shaders := preload("shaders.gd")
const GROW := 3.0
const RADIUS := 0.09         # Radius of the field for each metre between the eye and the pointer.
const ON_TOP := 10           # Render priority. The field covers the drawings of the model, but not the texts and the panels.

var ui: Node3D
var on := false
var centre := Vector3.ZERO   # The pointer, in the world.
var _copies := {}            # Mesh of the model -> its copy
var _back: MeshInstance3D
var _seen := false

func setup() -> void:
	# A disk behind the copies hides the model in the field.
	_back = MeshInstance3D.new()
	var r := U.Ribbons.new()
	r.dot(Vector2.ZERO, 1.06, U.C_ACCENT, 0.0, 48)
	r.dot(Vector2.ZERO, 1.0, Color(0.105, 0.125, 0.155), 0.0, 48)
	var m := ArrayMesh.new()
	r.commit(m)
	_back.mesh = m
	_back.material_override = U.flat_material(true, ON_TOP)
	_back.visible = false
	ui.add_child(_back)

func toggle() -> void:
	on = not on

## Call in each frame, after the editors. at is the pointer on the model in the world, or null.
func update(at: Variant) -> void:
	var show_: bool = on and at != null
	_back.visible = show_
	if not show_:
		if _seen:
			_seen = false
			_clear()
		return
	_seen = true
	centre = at
	var eye: Vector3 = ui.eye()
	var radius := eye.distance_to(centre) * RADIUS
	_back.global_transform = Transform3D(U.facing(centre, eye).scaled(Vector3.ONE * radius), centre)
	var axis := (centre - eye).normalized()
	var now := {}
	_collect(ui.model, now)
	for n: MeshInstance3D in now:
		var c: MeshInstance3D = _copies.get(n)
		if c == null:
			c = MeshInstance3D.new()
			c.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
			c.set_meta("source", 0)
			ui.add_child(c)
			_copies[n] = c
		if c.mesh != n.mesh:
			c.mesh = n.mesh
		c.global_transform = n.global_transform
		c.custom_aabb = AABB(Vector3.ONE * -1.0e5, Vector3.ONE * 2.0e5)   # The copy is not at the position of its mesh.
		_dress(n, c)
		var m: ShaderMaterial = c.material_override
		m.set_shader_parameter("lens", Vector4(centre.x, centre.y, centre.z, radius))
		m.set_shader_parameter("axis", axis)
		m.set_shader_parameter("grow", GROW)
	for n: Variant in _copies.keys():
		if not is_instance_valid(n) or not now.has(n):
			_copies[n].queue_free()
			_copies.erase(n)

func _collect(n: Node, out: Dictionary) -> void:
	if n is Node3D and not (n as Node3D).visible or n.is_queued_for_deletion():
		return
	if n is MeshInstance3D and n.mesh != null and n.mesh.get_surface_count() > 0:
		out[n] = true
	for c in n.get_children():
		_collect(c, out)

## Gives the copy a material that looks the same as the material of the source.
func _dress(n: MeshInstance3D, c: MeshInstance3D) -> void:
	var from := n.material_override
	if c.get_meta("source") != from.get_instance_id():
		c.set_meta("source", from.get_instance_id())
		if ui.part.is_solid(n):
			c.material_override = Shaders.material("SOLID", true, ON_TOP + 1)
		elif ui.part.is_edges(n):
			c.material_override = Shaders.material("LINE", true, ON_TOP + 2)
		else:
			c.material_override = Shaders.material("FLAT", true, ON_TOP + 6 + from.render_priority)
	var m: ShaderMaterial = c.material_override
	if from is ShaderMaterial:   # The section view is on.
		m.set_shader_parameter("color", from.get_shader_parameter("color") if from.get_shader_parameter("color") != null else Color.WHITE)
		m.set_shader_parameter("cut", from.get_shader_parameter("cut"))
		if from.get_shader_parameter("inside") != null:
			m.set_shader_parameter("inside", from.get_shader_parameter("inside"))
	else:
		m.set_shader_parameter("color", from.albedo_color)
		m.set_shader_parameter("image", from.albedo_texture)

func _clear() -> void:
	for n: Variant in _copies:
		_copies[n].queue_free()
	_copies.clear()
