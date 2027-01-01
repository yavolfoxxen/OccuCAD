# SPDX-License-Identifier: LGPL-2.1-or-later
# Moves the model. The room does not move, so the user stays comfortable.
extends RefCounted

const U := preload("util.gd")
const SMALLEST := 0.02
const STEP := PI / 12.0         # 15 degrees
const LARGE := 0.6               # A model with this size in the room, in metres, gets a smaller size in bring().
const UPRIGHT := Quaternion(-0.70710678, 0, 0, 0.70710678)   # The Z axis of the core points up.

var root: Node3D                 # ModelRoot
var pos := Vector3(0, 1.0, -0.6)
var turn := UPRIGHT
var zoom := 2.0                  # 1.0 is the true size.
var least := SMALLEST             # Smallest zoom. A scan of a landscape needs a smaller one.
var locked := false
var plane := Transform3D.IDENTITY   # Sketch plane in the model, in millimetres.
var in_sketch := false
var near := 0.65                 # Distance from the eyes to the model in metres. Refer to posture.gd.
var low := 0.3                   # The model is this distance below the eyes.

var _a := [Vector3.ZERO, Quaternion.IDENTITY, 1.0]
var _b := [Vector3.ZERO, Quaternion.IDENTITY, 1.0]
var _t := 1.0
var _sizing := false             # The user changes the size at this time.
var _grab := 0                   # Number of hands that hold the model.
var _last_off := Transform3D.IDENTITY
var _last_main := Transform3D.IDENTITY

func mm() -> float:
	return zoom * 0.001

func apply() -> void:
	root.transform = Transform3D(Basis(turn).scaled(Vector3.ONE * mm()), pos)

func go(p: Vector3, q: Quaternion, z: float) -> void:
	_a = [pos, turn, zoom]
	_b = [p, q.normalized(), z]
	_t = 0.0

func moving() -> bool:
	return _t < 1.0

## True if lines with the width `old` must be made again for the width `now`. New lines for a large sketch need more than one frame.
## Thus the lines can be thicker or thinner while the size of the model changes, and get their correct width after that.
func other_width(old: float, now: float) -> bool:
	if old <= 0.0:
		return true
	var most := 1.6 if moving() or _sizing else 1.15
	return now / old > most or old / now > most

## Turns the model around a point in the world, with a short movement.
func turn_about(c: Vector3, q: Quaternion) -> void:
	finish()
	go(c + q * (pos - c), q * turn, zoom)

func finish() -> void:
	if _t < 1.0:
		_t = 1.0
		pos = _b[0]
		turn = _b[1]
		zoom = _b[2]
		apply()

## Turns the sketch plane to the user, centres it on a point and sets the size.
func face_plane(centre: Vector2, extent: float, head: Transform3D) -> void:
	var fwd := -head.basis.z
	fwd.y = 0.0
	fwd = fwd.normalized() if fwd.length() > 0.1 else Vector3.FORWARD
	var at := head.origin + fwd * near + Vector3.DOWN * 0.12
	# The top goes away from the user by 12 degrees. The elbows can stay down.
	var z := (-fwd).rotated(fwd.cross(Vector3.UP).normalized(), deg_to_rad(-12.0)).normalized()
	var x := Vector3.UP.cross(z).normalized()
	var want := Basis(x, z.cross(x), z)
	var q := (want * plane.basis.inverse()).get_rotation_quaternion()
	var s := clampf(0.42 / maxf(extent, 1.0) * 1000.0, least, 40.0) if extent > 0.0 else zoom
	go(at - q * (plane * Vector3(centre.x, centre.y, 0.0)) * s * 0.001, q, s)

## q: the direction of the model. Without it, the model does not turn.
func fit(centre: Vector3, extent: float, head: Transform3D, q: Quaternion = turn) -> void:
	var fwd := -head.basis.z
	fwd.y = 0.0
	fwd = fwd.normalized() if fwd.length() > 0.1 else Vector3.FORWARD
	var s := clampf(0.35 / maxf(extent, 1.0) * 1000.0, least, 40.0)
	go(head.origin + fwd * near + Vector3.DOWN * low - q * centre * s * 0.001, q, s)

## Brings the model in front of the head after a change of the room. was: the direction of the user in the world before the change.
## The side that the user saw stays in front, and the size stays if the model is not too large.
func bring(centre: Vector3, extent: float, head: Transform3D, was: Basis) -> void:
	finish()
	var s := zoom
	fit(centre, extent, head, (was.inverse().get_rotation_quaternion() * turn).normalized())
	if extent * s * 0.001 < LARGE:
		_b[0] += _b[1] * centre * (_b[2] - s) * 0.001
		_b[2] = s
	finish()   # The room changed in one step, so a movement of the model would only be a disturbance.
	_grab = 0

var keep_stick := false     # A tool uses the second thumbstick now.

func update(main: Variant, off: Variant, dt: float) -> bool:
	if _t < 1.0:
		_t = minf(1.0, _t + dt / 0.35)
		var k := _t * _t * (3.0 - 2.0 * _t)
		pos = (_a[0] as Vector3).lerp(_b[0], k)
		turn = (_a[1] as Quaternion).slerp(_b[1], k)
		zoom = exp(lerpf(log(_a[2]), log(_b[2]), k))
		apply()
	_sizing = false
	var hands := 0
	if off.squeeze_held:
		hands = 2 if main.squeeze_held else 1
	if hands > 0 and hands == _grab:
		finish()
		if hands == 1:
			_move_one(off.grip)
		else:
			_move_two(off.grip.origin, main.grip.origin)
			_sizing = true
		apply()
	elif hands == 0 and _grab > 0 and not locked:
		_level()
	elif hands == 0 and off.stick.length() > 0.25 and not off.muted and not keep_stick:
		if absf(off.stick.y) > absf(off.stick.x):
			finish()
			_scale(exp(off.stick.y * dt * 1.4), _pivot())
			_sizing = true
			apply()
		elif not locked and off.step.x != 0:
			finish()
			_step(off.step.x)
	_grab = hands
	_last_off = off.grip
	_last_main = main.grip
	return hands == 2

## Turns the model to the next step of 15 degrees.
func _step(way: int) -> void:
	var yaw := _yaw()
	var to := yaw + way * STEP
	if absf(yaw / STEP - roundf(yaw / STEP)) > 0.01:
		to = (floorf(yaw / STEP) + (1.0 if way > 0 else 0.0)) * STEP
	turn_about(_pivot(), Quaternion(Vector3.UP, to - yaw))

## Angle around the vertical axis of the most horizontal axis of the model.
func _yaw() -> float:
	var b := Basis(turn)
	var x := b.x if absf(b.x.y) < 0.7 else b.y
	return atan2(-x.z, x.x)

## After a free movement: if one axis of the model is almost vertical, make it vertical, and turn to the nearest step.
func _level() -> void:
	var b := Basis(turn)
	var best := Vector3.ZERO
	for a: Vector3 in [b.x, b.y, b.z, -b.x, -b.y, -b.z]:
		if a.y > cos(deg_to_rad(8.0)):
			best = a.normalized()
	if best == Vector3.ZERO:
		return
	var from := turn
	var q := Quaternion(best, Vector3.UP) if best.y < 0.9999999 else Quaternion.IDENTITY
	turn = (q * from).normalized()
	var yaw := _yaw()
	turn = from
	q = Quaternion(Vector3.UP, roundf(yaw / STEP) * STEP - yaw) * q
	if q.get_angle() > 0.001:
		turn_about(_pivot(), q)

func _normal() -> Vector3:
	return (turn * plane.basis.z).normalized()

func _move_one(g: Transform3D) -> void:
	var d := g.origin - _last_off.origin
	if locked:
		if in_sketch:
			d -= _normal() * d.dot(_normal())
		pos += d
		return
	var q := (g.basis.orthonormalized() * _last_off.basis.orthonormalized().inverse()).get_rotation_quaternion()
	pos = g.origin + q * (pos - _last_off.origin)
	turn = (q * turn).normalized()

func _move_two(a: Vector3, b: Vector3) -> void:
	var a0 := _last_off.origin
	var b0 := _last_main.origin
	var m := (a + b) * 0.5
	var m0 := (a0 + b0) * 0.5
	var d := m - m0
	if a0.distance_to(b0) < 0.03 or a.distance_to(b) < 0.03:
		return
	if locked and in_sketch:
		d -= _normal() * d.dot(_normal())
	pos += d
	_scale(a.distance_to(b) / a0.distance_to(b0), m)
	if not locked:
		_turn(Quaternion((b0 - a0).normalized(), (b - a).normalized()), m)

func _scale(k: float, c: Vector3) -> void:
	var z := clampf(zoom * k, least, 40.0)
	k = z / zoom
	zoom = z
	if locked and in_sketch:   # Keep the distance to the plane.
		var o := pos + turn * plane.origin * mm() / k
		c -= _normal() * (c - o).dot(_normal())
	pos = c + (pos - c) * k

func _turn(q: Quaternion, c: Vector3) -> void:
	pos = c + q * (pos - c)
	turn = (q * turn).normalized()

func _pivot() -> Vector3:
	return pos + turn * plane.origin * mm() if in_sketch else pos
