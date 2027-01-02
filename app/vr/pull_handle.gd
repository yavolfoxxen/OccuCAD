# SPDX-License-Identifier: LGPL-2.1-or-later
# The arrow on a finished feature or on a face. The user pulls it, and the solid changes before the release.
# For a face, the core finds the size that moves it: a size of the feature, a dimension of the sketch or a variable.
extends RefCounted

const U := preload("util.gd")
const WAIT := 66            # Minimum time between two changes, in milliseconds. More changes make the headset slow.
const LIMIT := 1500         # Do not wait longer than this for a solid.
const REACH := 0.09         # Length of the arrow for each metre of distance from the eye.

var ui: Node3D
var side := 1               # 2: the second direction of a pad or a pocket.
var own := false            # The arrow changes the size of the feature, not the size that controls the face.
var feature := 0
var valid := false
var held := false
var bad := false            # The core cannot make the solid with this size.
var hover := false
var value := 0.0
var face: Array = []        # [solid, face] if the arrow pulls a face, or [].

var _edit := {}             # The command that changes the size, without the size.
var _field := "length"      # The field of the size in that command.
var _expr := ""             # The text of the size now.
var _name := ""             # The name of the size for the user.
var _at := Vector3.ZERO     # Start of the line of the arrow.
var _zero := Vector3.ZERO   # Position of the tip if the size is 0.
var _dir := Vector3.BACK
var _k := 1.0               # Movement of the tip for each mm of the size. A pad with two sides moves by half of its length.
var _axis := Vector3.ZERO   # Not zero: the arrow goes around this axis, and the value is an angle in degrees.
var _center := Vector3.ZERO
var _cut := false
var _stale := false
var _start := 0.0          # The value for the position _at
var _from := 0.0
var _sent := 0.0
var _good := 0.0
var _time := 0
var _fine := false          # The grip was closed in this pull: the steps stay small.
var _wait := false          # The pointer was not on the model. The arrow continues from its position.
var _busy := false          # The core calculates the solid of the last change.
var _eye := Vector3.ZERO

## The solid or the document changed. Read the position again.
func refresh() -> void:
	_stale = true

func clear() -> void:
	stop(false)
	feature = 0
	face = []
	own = false
	valid = false
	hover = false

## Selects the feature, or one of its faces. 0 removes the arrow.
func show_feature(id: int, face_: Array = []) -> void:
	if held or (id == feature and face_ == face and not _stale):
		return
	var before := _edit if id == feature and face_ == face else {}
	feature = id
	face = face_
	_stale = false
	valid = false
	own = id != 0
	_edit = {}
	if id == 0:
		return
	var f: Dictionary = ui._feature(id)
	var r := {}
	if not face.is_empty() and not f.get("type", "") in ["fillet", "chamfer"]:
		r = ui.cad.exec({"cmd": "face.handle", "body": face[0], "face": face[1]})
		if r.get("ok", false) and r["field"] == "scale":
			r = {}   # An import: a pull of one face must not change the size of the full solid. The user can move the face.
		elif r.get("ok", false) and r["edit"]["cmd"] == "feature.edit" and r["field"] == "length" and int(r["edit"]["feature"]) == id:
			r = {}   # The arrow of the feature shows its full length.
	own = not r.get("ok", false)
	if own:
		r = ui.cad.exec({"cmd": "feature.handle", "feature": id, "side": side})
		if not r.get("ok", false):
			return
		r["edit"] = {"cmd": "feature.edit", "feature": id}
	if not before.is_empty() and before != r["edit"]:   # The solid changed, and this number is a different face now.
		clear()
		return
	valid = true
	bad = false
	value = float(r["value"])
	_edit = r["edit"]
	_field = r["field"]
	_at = U.v3(r["origin"])
	_dir = U.v3(r["direction"]).normalized()
	_axis = U.v3(r["axis"]) if r.has("axis") else Vector3.ZERO
	_center = U.v3(r["center"]) if r.has("axis") else Vector3.ZERO
	_k = (0.5 if own and f.get("symmetric", false) else 1.0) / float(r.get("scale", 1.0))   # A later "Scale" changes the distance in the model.
	_zero = _at if own else _at - _dir * value * _k
	_start = value
	if _axis != Vector3.ZERO:
		_k = 1.0
	_cut = f.get("type", "") == "pocket"
	_expr = str(f.get(_field, "0" if side == 2 else U.num(value))) if own else str(r["expr"])
	_name = ui.feature_table._size_name(ui._feature(int(_edit["feature"])), _field) if _edit["cmd"] == "feature.edit" else "Dimension"
	if _edit["cmd"] == "var.set":
		_name = _edit["name"]
		for v: Dictionary in ui.state.get("variables", []):
			if v["name"] == _name:
				_expr = str(v["expr"])

func _tip() -> Vector3:
	if _axis != Vector3.ZERO:
		return _center + (_at - _center).rotated(_axis, deg_to_rad(value - _start))
	return _zero + _dir * value * _k

## The direction of the arrow at its position now.
func _way() -> Vector3:
	return _axis.cross(_tip() - _center).normalized() if _axis != Vector3.ZERO else _dir

## The value at the pointer: a distance along the arrow, or the angle around the axis. The angle continues after a full turn.
func _read(o: Vector3, d: Vector3) -> float:
	if _axis == Vector3.ZERO:
		return U.ray_axis(o, d, _zero, _dir)
	var p := o + d * ((_center - o).dot(_axis) / d.dot(_axis)) - _center
	var a := _start + rad_to_deg((_at - _center).signed_angle_to(p, _axis))
	return a + 360.0 * roundf((value - a) / 360.0)

func _along(d: Vector3) -> bool:   # The movement is not visible in this direction.
	return absf(d.dot(_axis)) < 0.1 if _axis != Vector3.ZERO else absf(d.dot(_dir)) > 0.97

## Gives true if the arrow uses the pointer.
func update(o: Vector3, d: Vector3, eye: Vector3, main: Variant, can_point: bool) -> bool:
	_eye = eye
	if held:
		if main.trigger_held and not can_point:
			_wait = true
		else:
			_drag(o, d, main)
		return true
	hover = false
	if not valid or not can_point or _along(d):
		return false
	# The arrow starts at a small distance from the face, so the user can also select the face.
	var l := _eye.distance_to(_tip()) * REACH
	var c := Geometry3D.get_closest_points_between_segments(o, o + d * 1.0e4, _tip() + _way() * l * 0.3, _tip() + _way() * l * 1.1)
	hover = c[0].distance_to(c[1]) < c[1].distance_to(o) * 0.02
	if hover and main.trigger_down:
		held = true
		bad = false
		_from = _read(o, d) - value * _k
		_sent = value
		_good = value
		_busy = false
		_fine = false
		_wait = false
		ui.tick(0.5)
		if not _expr.trim_suffix("mm").trim_suffix("in").strip_edges().is_valid_float():
			ui.toast("This replaces the expression %s. Undo puts it back." % _expr)
		elif _edit["cmd"] == "var.set":
			ui.toast("This changes the variable %s." % _name)
		ui.exec({"cmd": "group.begin"}, true)   # The core makes the name from the last size.
	return hover

func _drag(o: Vector3, d: Vector3, main: Variant) -> void:
	if main.trigger_held:
		if not _along(d):
			if _wait:
				_wait = false
				_from = _read(o, d) - value * _k
			_fine = _fine or (main.squeeze_held and not ui.off.squeeze_held)
			var s := (0.1 if _fine else 1.0) if _axis != Vector3.ZERO else U.grid_step(ui.view.mm()) * (0.1 if _fine else 0.5)
			var v := clampf(snappedf((_read(o, d) - _from) / _k, s), -5000.0 if _axis != Vector3.ZERO or _field in ["offset", "distance", "length2"] else s, 5000.0)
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

## Stops the pull. back: the size from the start of the pull comes back.
func stop(back: bool) -> void:
	if not held:
		return
	held = false
	_busy = false
	bad = false
	_stale = true
	ui.exec({"cmd": "group.cancel" if back else "group.end"}, true)

func _waits() -> bool:
	return _busy and Time.get_ticks_msec() - _time < LIMIT

func _send(v: float) -> void:
	_busy = true
	_time = Time.get_ticks_msec()
	_sent = v
	var c := _edit.duplicate()
	c[_field] = "" if side == 2 and v == 0.0 else U.num(wrapf(v, -180.0, 180.0), 3) if _axis != Vector3.ZERO else U.expr(v)   # Without a second length, the shape has one direction again.
	c["live"] = true
	if not ui.exec(c, true).get("ok", false):   # The sketch cannot have this size. Thus there is no new solid.
		_busy = false
		bad = true

## A new solid is ready. Each change waits for the solid before it, so the result is for the last change.
func result(errors: Dictionary) -> void:
	if held:
		_busy = false
		bad = false
		for id: int in [feature, int(_edit.get("sketch", 0))]:
			bad = bad or errors.has(id) or errors.has(str(id))
		if not bad:
			_good = _sent
	_stale = true

## Opens the number pad for the size.
func type_value() -> void:
	var c := _edit
	var k := _field
	ui.ask_live(_name if c["cmd"] != "var.set" else "Value of %s" % _name, _expr, func(e: String) -> Dictionary: return c.merged({k: e}), "\u00b0" if _axis != Vector3.ZERO else "mm")

## Draws the arrow. Gives the text for the pointer, or "".
func draw(r: U.Ribbons3, d: Vector3) -> String:
	if not valid or (_along(d) and not held):
		return ""
	var c := U.C_BAD if bad or _cut else U.C_ACCENT
	if side == 2 and value == 0.0 and not held:   # There is no second direction. The arrow only shows that it is possible.
		c = Color(c, 0.45)
	if hover and not held:
		c = Color.WHITE
	var t := _tip()
	var l := _eye.distance_to(t) * REACH
	var w := _way()
	if _axis != Vector3.ZERO:   # The circle on which the solid moves
		for i in 48:
			r.seg3(_center + (_at - _center).rotated(_axis, TAU * i / 48.0), _center + (_at - _center).rotated(_axis, TAU * (i + 1) / 48.0), 0.0015, Color(c, 0.6))
	else:
		r.seg3(_at, t, 0.0015, Color(c, 0.6))
	r.seg3(t, t + w * l * 0.7, 0.006, c)
	for i in 5:   # The point of the arrow.
		r.seg3(t + w * l * (0.7 + i * 0.08), t + w * l * (0.78 + i * 0.08), 0.024 - i * 0.0045, c)
	if _axis != Vector3.ZERO:
		return "%s %s\u00b0" % [_name, U.num(wrapf(value, -180.0, 180.0), 1)]
	return "%s %s" % [_name, U.length(value, 2)] if value != 0.0 or side == 1 or held else "Pull for a second direction" if hover else ""

func label_at() -> Vector3:
	return _tip() + _way() * _eye.distance_to(_tip()) * REACH
