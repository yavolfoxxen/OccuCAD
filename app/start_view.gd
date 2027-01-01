# SPDX-License-Identifier: LGPL-2.1-or-later
## The picture while the app loads the VR interface: one text in front of the user.
extends Node3D

const COLOR := Color(0.105, 0.125, 0.155)   # The background of the VR interface
const DISTANCE := 1.5                       # In metres. The text is not at the eyes, so a slow start is comfortable.

var _camera := XRCamera3D.new()
var _label := Label3D.new()
var _placed := false


func _ready() -> void:
	var world := WorldEnvironment.new()
	world.environment = Environment.new()
	world.environment.background_mode = Environment.BG_COLOR
	world.environment.background_color = COLOR
	add_child(world)
	var origin := XROrigin3D.new()
	add_child(origin)
	origin.add_child(_camera)
	_label.pixel_size = 0.0012
	_label.font_size = 48
	_label.visible = false
	add_child(_label)
	show_text("OccuCAD starts...")


func show_text(text: String) -> void:
	_label.text = text


## The headset gives the position of the head some frames after the start.
func _process(_delta: float) -> void:
	var head := _camera.transform
	if _placed or (head.is_equal_approx(Transform3D.IDENTITY) and get_viewport().use_xr):
		return
	_placed = true
	_label.position = head.origin - head.basis.z * DISTANCE
	_label.basis = head.basis
	_label.visible = true
