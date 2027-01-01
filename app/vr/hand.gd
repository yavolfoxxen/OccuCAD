# SPDX-License-Identifier: LGPL-2.1-or-later
# The state of one controller. The tests write the same values, so a headset is not necessary for them.
extends RefCounted

const Steady := preload("steady_pull.gd")

var valid := false
var aim := Transform3D.IDENTITY      # -Z is the pointer direction.
var grip := Transform3D.IDENTITY
var trigger := 0.0
var squeeze := 0.0
var stick := Vector2.ZERO            # x: right, y: up.
var low := false                     # A or X.
var high := false                    # B or Y.
var click := false                   # Thumbstick push.
var menu := false
var rest := false                    # The thumb is on the flat pad beside the buttons.
var on_trigger := false              # A finger is on this button. The grip and the menu button cannot feel a finger.
var on_stick := false
var on_low := false
var on_high := false

# True only in the frame of the change.
var trigger_down := false
var trigger_up := false
var low_down := false
var low_up := false
var high_down := false
var high_up := false
var click_down := false
var menu_down := false
var trigger_held := false
var squeeze_held := false
## A thumbstick push to one side gives one step. A longer push repeats the step.
var step := Vector2i.ZERO
## The thumbstick does nothing until it goes back to its center. A push of the thumbstick also tilts it.
var muted := false

var _low := false
var _high := false
var _click := false
var _menu := false
var _axis := Vector2i.ZERO
var _wait := 0.0
var _pos := Vector3.ZERO
var _dir := Vector3.ZERO
var _seen := false
var _steady := Steady.new()

func update(dt: float) -> void:
	var t := trigger > (0.4 if trigger_held else 0.6)
	trigger_down = t and not trigger_held
	trigger_up = trigger_held and not t
	trigger_held = t
	aim = _steady.pose(aim, trigger, trigger_down, dt)
	squeeze_held = squeeze > (0.4 if squeeze_held else 0.6)
	low_down = low and not _low
	low_up = _low and not low
	high_down = high and not _high
	high_up = _high and not high
	click_down = click and not _click
	menu_down = menu and not _menu
	_low = low
	_high = high
	_click = click
	_menu = menu
	muted = click or (muted and stick.length() >= 0.35)
	var a := Vector2i.ZERO if muted else stick_axis(stick, _axis)
	step = Vector2i.ZERO
	_wait -= dt
	if a != Vector2i.ZERO and (a != _axis or _wait <= 0.0):
		step = a
		_wait = 0.45 if a != _axis else 0.16
	_axis = a

## The direction of the thumbstick: left, right, up, down or none. last: the direction before.
## Between two directions, the last one stays. Thus a small movement of the thumb does not give many steps.
static func stick_axis(at: Vector2, last: Vector2i) -> Vector2i:
	if at.length() < 0.35:
		return Vector2i.ZERO
	if at.length() <= 0.65:
		return last
	var k := 1.5 if last.y != 0 else 1.0 / 1.5 if last.x != 0 else 1.0
	return Vector2i(int(signf(at.x)), 0) if absf(at.x) > absf(at.y) * k else Vector2i(0, int(signf(at.y)))

## The buttons with a finger on them: name -> true if the user also pushes the button.
func touched() -> Dictionary:
	var out := {}
	for b: Array in [["trigger", on_trigger, trigger > 0.15], ["stick", on_stick, click or stick.length() > 0.35], ["low", on_low, low], ["high", on_high, high], ["rest", rest, false]]:
		if b[1] or b[2]:
			out[b[0]] = b[2]
	return out

## Removes hand vibration. Slow movement gets a strong filter and fast movement gets a weak filter.
func set_aim(raw: Transform3D, dt: float) -> void:
	var d := -raw.basis.z.normalized()
	if not _seen or dt <= 0.0 or raw.origin.distance_to(_pos) > 0.3:
		_seen = true
		_pos = raw.origin
		_dir = d
	else:
		_pos = _pos.lerp(raw.origin, _alpha(raw.origin.distance_to(_pos) / dt, 3.0, 40.0, dt))
		_dir = _dir.lerp(d, _alpha(d.distance_to(_dir) / dt, 1.8, 14.0, dt)).normalized()
	var x := raw.basis.y.cross(-_dir).normalized()
	aim = Transform3D(Basis(x, (-_dir).cross(x), -_dir), _pos)

## The room moved around the user.
func shift(t: Transform3D) -> void:
	aim = t * aim
	grip = t * grip
	_pos = t * _pos
	_dir = t.basis * _dir
	_steady.clear()

static func _alpha(speed: float, cutoff: float, gain: float, dt: float) -> float:
	var r := TAU * (cutoff + gain * speed) * dt
	return r / (r + 1.0)
