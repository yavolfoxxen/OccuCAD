# SPDX-License-Identifier: LGPL-2.1-or-later
## Measures how far the pointer moves on the sketch plane during a pull of the trigger.
## The measurement starts at 10 %. It ends in the frame in which the app uses the point, above 60 %.
extends RefCounted

const START := 0.1
const PAUSE := 500          # ms. After a longer time without an update, the old position does not belong to this pull.

var _seen := false
var _active := false
var _last := Vector2.ZERO
var _last_t := 0.0
var _start := Vector2.ZERO
var _hand := 0
var _before := 0

func reset() -> void:
	_seen = false
	_active = false

## Returns the distance in mm of the sketch at the start of the action, or -1. The app does not change the point.
func sample(hand: Object, p: Variant, now: int) -> float:
	if p == null or not (p as Vector2).is_finite() or not is_finite(hand.trigger):
		reset()
		return -1.0
	var at: Vector2 = p
	var t: float = hand.trigger
	var who := hand.get_instance_id()
	if _seen and (who != _hand or now - _before > PAUSE):
		reset()
	var distance := -1.0
	if t < START:
		_active = false
	elif _seen:
		if _last_t < START and not (hand.trigger_held and not hand.trigger_down):
			_start = _cross(t, at, START)
			_active = true
		if hand.trigger_down:
			if _active:
				distance = _start.distance_to(at)   # The app uses the position of this frame.
			_active = false
	_seen = true
	_last = at
	_last_t = t
	_hand = who
	_before = now
	return distance

func _cross(t: float, p: Vector2, limit: float) -> Vector2:
	if t <= _last_t:
		return p
	return _last.lerp(p, clampf((limit - _last_t) / (t - _last_t), 0.0, 1.0))
