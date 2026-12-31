# SPDX-License-Identifier: LGPL-2.1-or-later
# A small cube that turns with the model. The user points to a side or a corner to see the model from there.
extends Node3D

const U := preload("util.gd")
const SIZE := 0.05
const CORNER := 0.6        # A point farther from the middle than this part of the half size, on two axes, is a corner.
const SIDES := {"view_front": Vector3(0, -1, 0), "view_back": Vector3(0, 1, 0), "view_left": Vector3(-1, 0, 0), "view_right": Vector3(1, 0, 0),
	"view_top": Vector3(0, 0, 1), "view_bottom": Vector3(0, 0, -1), "view_corner": Vector3(1, -1, 1)}

signal chosen(side: Vector3)

var at := Vector3.ZERO     # Hit of the ray, in the world.
var side := Vector3.ZERO   # Side or corner below the pointer, or zero.
var _mark: MeshInstance3D

func _init() -> void:
	visible = false
	scale = Vector3.ONE * SIZE * 0.5
	var body := MeshInstance3D.new()
	body.mesh = BoxMesh.new()
	(body.mesh as BoxMesh).size = Vector3.ONE * 2.0
	var m := StandardMaterial3D.new()
	m.albedo_color = Color("5b6f86")
	m.roughness = 0.7
	body.material_override = m
	add_child(body)
	for k: String in SIDES:
		if k == "view_corner":
			continue
		var l := Label3D.new()
		l.text = k.trim_prefix("view_").capitalize()
		l.font_size = 64
		l.pixel_size = 0.0095
		l.outline_size = 0
		l.double_sided = false
		l.modulate = Color.WHITE
		var n: Vector3 = SIDES[k]
		var up := Vector3.BACK if absf(n.z) < 0.5 else Vector3.UP * n.z
		l.transform = Transform3D(Basis(up.cross(n), up, n), n * 1.02)
		add_child(l)
	_mark = MeshInstance3D.new()
	_mark.mesh = BoxMesh.new()
	_mark.material_override = U.flat_material(false, 1)
	(_mark.material_override as StandardMaterial3D).albedo_color = Color(U.C_ACCENT, 0.8)
	_mark.visible = false
	add_child(_mark)

func pose(where: Vector3, turn: Quaternion) -> void:
	global_transform = Transform3D(Basis(turn).scaled(Vector3.ONE * SIZE * 0.5), where)

## The same functions as in panel.gd: hit, point and press.
func hit(o: Vector3, d: Vector3) -> Variant:
	if not is_visible_in_tree():
		return null
	var p: Variant = AABB(-Vector3.ONE, Vector3.ONE * 2.0).intersects_ray(to_local(o), global_basis.inverse() * d)
	if p == null:
		return null
	at = to_global(p)
	return p

func point(q: Variant) -> bool:
	var s := Vector3.ZERO
	if q != null:
		var p: Vector3 = q
		s[p.abs().max_axis_index()] = signf(p[p.abs().max_axis_index()])
		var c := Vector3(signf(p.x), signf(p.y), signf(p.z))
		if [p.x, p.y, p.z].filter(func(v: float) -> bool: return absf(v) > CORNER).size() == 3:
			s = c
	if s == side:
		return false
	side = s
	_mark.visible = s != Vector3.ZERO
	if s.length() > 1.1:
		(_mark.mesh as BoxMesh).size = Vector3.ONE * (1.0 - CORNER) * 1.1
		_mark.position = s * (1.0 + CORNER) * 0.5
	else:
		(_mark.mesh as BoxMesh).size = Vector3.ONE * 2.0 * CORNER + s.abs() * (0.08 - 2.0 * CORNER)
		_mark.position = s
	return s != Vector3.ZERO

func press() -> bool:
	if side == Vector3.ZERO:
		return false
	chosen.emit(side)
	return true

## Direction of the model that shows this side to the user. to_user is horizontal, in the world.
static func turn_for(s: Vector3, to_user: Vector3) -> Quaternion:
	var yaw := Quaternion(Vector3.UP, atan2(to_user.x, to_user.z))
	if s.x == 0.0 and s.y == 0.0:   # Top: the Z axis points to the user, and the Y axis points up.
		return yaw * (Quaternion.IDENTITY if s.z > 0.0 else Quaternion(Vector3.RIGHT, PI))
	var upright := Quaternion(-sqrt(0.5), 0, 0, sqrt(0.5))
	var w := upright * Vector3(s.x, s.y, 0.0)
	var tilt := atan2(s.z, Vector2(s.x, s.y).length())
	return yaw * Quaternion(Vector3.RIGHT, tilt) * Quaternion(Vector3.UP, -atan2(w.x, w.z)) * upright
