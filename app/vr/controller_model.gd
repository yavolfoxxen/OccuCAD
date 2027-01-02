# SPDX-License-Identifier: LGPL-2.1-or-later
## The model of a Quest 2 controller. Its buttons move with the fingers, and it can mark a button.
## The models come from WebXR Input Profiles (licenses/WebXR-controller-models-MIT.txt). Each moving part has a node for its two end positions.
extends Node3D

const U := preload("util.gd")
const COLOR := "res://vr/controllers/color.png"
## Our name of a button -> the name of its part in the models: [left, right]. The flat pad and the menu button do not move.
const PARTS := {"trigger": ["xr_standard_trigger_pressed", "xr_standard_trigger_pressed"], "grip": ["xr_standard_squeeze_pressed", "xr_standard_squeeze_pressed"],
	"stick": ["xr_standard_thumbstick_pressed", "xr_standard_thumbstick_pressed"], "low": ["x_button_pressed", "a_button_pressed"], "high": ["y_button_pressed", "b_button_pressed"]}
const TILT := ["xr_standard_thumbstick_xaxis_pressed", "xr_standard_thumbstick_yaxis_pressed"]
const MENU := Vector3(-0.0135, 0.0103, -0.0133)   # The menu button of the left model. It has no node.

static var _usual: StandardMaterial3D
static var _marked: StandardMaterial3D
static var _through: StandardMaterial3D   # For the trigger: the controller usually hides it.
var _ends := {}            # Part -> [the node that moves, first position, last position]
var _meshes := {}          # Button -> MeshInstance3D
var _at := {}              # Button -> position in this node
var _names := {}           # Button -> part
var _values := {}          # Part -> its last value

func setup(left: bool) -> void:
	var m: Node3D = (load("res://vr/controllers/%s.glb" % ("left" if left else "right")) as PackedScene).instantiate()
	add_child(m)
	materials()
	for n: MeshInstance3D in m.find_children("*", "MeshInstance3D", true, false):
		n.material_override = _usual
		n.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	for b: String in PARTS:
		_names[b] = PARTS[b][0 if left else 1]
	for p: String in _names.values() + TILT:
		_ends[p] = [m.find_child(p + "_value"), (m.find_child(p + "_min") as Node3D).transform, (m.find_child(p + "_max") as Node3D).transform]
	for b: String in _names:
		var n: MeshInstance3D = (_ends[_names[b]][0] as Node3D).find_children("*", "MeshInstance3D", true, false)[0]
		_meshes[b] = n
		_at[b] = _place(n) * n.get_aabb().get_center()
	_at["rest"] = _place(m.find_child("thumbrest_pressed_value")).origin
	_at["menu"] = MENU if left else MENU * Vector3(-1, 1, 1)   # On the right controller, this is the Meta button.

## The usual material, the material of a marked button, and the one of the marked trigger. Shaders.warm() also uses them.
static func materials() -> Array[Material]:
	if _usual == null:
		_usual = StandardMaterial3D.new()
		_usual.albedo_texture = load(COLOR)
		_usual.roughness = 0.6
		_marked = _usual.duplicate()
		_marked.emission_enabled = true
		_marked.emission = U.C_ACCENT
		_marked.emission_energy_multiplier = 0.7
		_through = U.flat_material(true, 27)
		_through.vertex_color_use_as_albedo = false
		_through.albedo_color = Color(U.C_ACCENT, 0.4)
	return [_usual, _marked, _through]

## The mesh of one button, for Shaders.warm()
static func button_mesh() -> Mesh:
	var m: Node = (load("res://vr/controllers/left.glb") as PackedScene).instantiate()
	var out: Mesh = (m.find_child("x_button") as MeshInstance3D).mesh
	m.free()
	return out

## The position of a node in this node, also before it is in the scene
func _place(n: Node3D) -> Transform3D:
	var t := n.transform
	var p := n.get_parent() as Node3D
	while p != self:
		t = p.transform * t
		p = p.get_parent() as Node3D
	return t

## h: the state of the hand (hand.gd)
func move(h: Variant) -> void:
	_turn(_names["trigger"], h.trigger)
	_turn(_names["grip"], h.squeeze)
	_turn(_names["low"], float(h.low))
	_turn(_names["high"], float(h.high))
	_turn(_names["stick"], float(h.click))
	_turn(TILT[0], 0.5 + 0.5 * h.stick.x)
	_turn(TILT[1], 0.5 - 0.5 * h.stick.y)   # The model has the direction to the user as positive.

func _turn(part: String, value: float) -> void:
	var v := snappedf(clampf(value, 0.0, 1.0), 0.02)
	if _values.get(part, -1.0) != v:
		_values[part] = v
		var e: Array = _ends[part]
		(e[0] as Node3D).transform = (e[1] as Transform3D).interpolate_with(e[2], v)

## Shows these buttons in a different color. The flat pad and the menu button have no part of their own.
func mark(buttons: Array) -> void:
	for b: String in _meshes:
		var m := _usual if not b in buttons else _through if b == "trigger" else _marked
		if _meshes[b].material_override != m:
			_meshes[b].material_override = m

## The position of a button in the world
func at(button: String) -> Vector3:
	return global_transform * (_at[button] as Vector3)
