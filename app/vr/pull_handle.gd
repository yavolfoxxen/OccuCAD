# SPDX-License-Identifier: LGPL-2.1-or-later
# The arrow on a finished feature. The user pulls it, and the solid changes before the release.
extends RefCounted

const U := preload("util.gd")
const WAIT := 66            # Minimum time between two changes, in milliseconds. More changes make the headset slow.
const LIMIT := 1500         # Do not wait longer than this for a solid.
const REACH := 0.09         # Length of the arrow for each metre of distance from the eye.

var ui: Node3D
var feature := 0
var valid := false
var held := false
var bad := false            # The core cannot make the solid with this size.
var hover := false
var value := 0.0

var _field := "length"
var _at := Vector3.ZERO
var _dir := Vector3.BACK
var _half := 1.0            # A pad with two sides moves by half of its length.
var _cut := false
var _stale := false
var _from := 0.0
var _sent := 0.0
var _good := 0.0
var _time := 0
var _busy := false          # The core calculates the solid of the last change.
var _eye := Vector3.ZERO

## The solid or the document changed. Read the position again.
func refresh() -> void:
	_stale = true

func clear() -> void:
	feature = 0
	valid = false
	hover = false

## Selects the feature. 0 removes the arrow.
func show_feature(id: int) -> void:
	if held or (id == feature and not _stale):
		return
	feature = id
	_stale = false
	valid = false
	if id == 0:
		return
	var r: Dictionary = ui.cad.exec({"cmd": "feature.handle", "feature": id})
	if not r.get("ok", false):
		return
	var f: Dictionary = ui._feature(id)
	valid = true
	bad = false
	value = float(r["value"])
	_at = U.v3(r["origin"])
	_dir = U.v3(r["direction"]).normalized()
	_field = r["field"]
	_half = 0.5 if f.get("symmetric", false) else 1.0
	_cut = f.get("type", "") == "pocket"

func _tip() -> Vector3:
	return _at + _dir * value * _half

func _along(d: Vector3) -> bool:   # The movement is not visible in this direction.
	return absf(d.dot(_dir)) > 0.97

## Gives true if the arrow uses the pointer.
func update(o: Vector3, d: Vector3, eye: Vector3, main: Variant, can_point: bool) -> bool:
	_eye = eye
	if held:
		_drag(o, d, main)
		return true
	hover = false
	if not valid or not can_point or _along(d):
		return false
	# The arrow starts at a small distance from the face, so the user can also select the face.
	var l := _eye.distance_to(_tip()) * REACH
	var c := Geometry3D.get_closest_points_between_segments(o, o + d * 1.0e4, _tip() + _dir * l * 0.3, _tip() + _dir * l * 1.1)
	hover = c[0].distance_to(c[1]) < c[1].distance_to(o) * 0.02
	if hover and main.trigger_down:
		held = true
		bad = false
		_from = U.ray_axis(o, d, _at, _dir) - value * _half
		_sent = value
		_good = value
		_busy = false
		ui.tick(0.5)
		var old := str(ui._feature(feature).get(_field, ""))
		if not old.trim_suffix("mm").strip_edges().is_valid_float():
			ui.toast("This replaces the expression %s. Undo puts it back." % old)
		ui.exec({"cmd": "group.begin", "name": "Pull"}, true)
	return hover

func _drag(o: Vector3, d: Vector3, main: Variant) -> void:
	if main.trigger_held:
		if not _along(d):
			var s := U.grid_step(ui.view.mm()) * (0.1 if main.squeeze_held and not ui.off.squeeze_held else 0.5)
			var v := clampf(snappedf((U.ray_axis(o, d, _at, _dir) - _from) / _half, s), s, 5000.0)
			if v != value:
				value = v
				ui.tick(0.08)
		if value != _sent and not _waits() and Time.get_ticks_msec() - _time >= WAIT:
			_send(value)
		return
	# After the release, the last size must also be correct.
	if _waits():
		return
	if bad:
		value = _good
		bad = false
		ui.toast("This size is not possible. The last correct size stays.", true)
		_send(value)
	elif value != _sent:
		_send(value)
		if _waits():
			return
	held = false
	_stale = true
	ui.exec({"cmd": "group.end"}, true)

func _waits() -> bool:
	return _busy and Time.get_ticks_msec() - _time < LIMIT

func _send(v: float) -> void:
	_busy = true
	_time = Time.get_ticks_msec()
	_sent = v
	ui.exec({"cmd": "feature.edit", "feature": feature, _field: U.num(v), "live": true}, true)

## A new solid is ready. Each change waits for the solid before it, so the result is for the last change.
func result(errors: Dictionary) -> void:
	if held:
		_busy = false
		bad = errors.has(feature) or errors.has(str(feature))
		if not bad:
			_good = _sent
	_stale = true

## Opens the number pad for the size.
func type_value() -> void:
	var id := feature
	var k := _field
	ui.ask_live(ui.SIZES[k], str(ui._feature(id).get(k, U.num(value))), func(e: String) -> Dictionary:
		return {"cmd": "feature.edit", "feature": id, k: e})

## Draws the arrow. Gives the text for the pointer, or "".
func draw(r: U.Ribbons3, d: Vector3) -> String:
	if not valid or (_along(d) and not held):
		return ""
	var c := U.C_BAD if bad or _cut else U.C_ACCENT
	if hover and not held:
		c = Color.WHITE
	var t := _tip()
	var l := _eye.distance_to(t) * REACH
	r.seg3(_at, t, 0.0015, Color(c, 0.6))
	r.seg3(t, t + _dir * l * 0.7, 0.006, c)
	for i in 5:   # The point of the arrow.
		r.seg3(t + _dir * l * (0.7 + i * 0.08), t + _dir * l * (0.78 + i * 0.08), 0.024 - i * 0.0045, c)
	return "%s %s mm" % [ui.SIZES[_field], U.num(value, 2)]

func label_at() -> Vector3:
	return _tip() + _dir * _eye.distance_to(_tip()) * REACH
