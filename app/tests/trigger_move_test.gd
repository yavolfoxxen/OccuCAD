# SPDX-License-Identifier: LGPL-2.1-or-later
## Calls the measurement of the pointer directly. No hands, no headset.
## Run: godot --headless --path app -s res://tests/trigger_move_test.gd
extends SceneTree

const TriggerMove := preload("res://vr/trigger_move.gd")
const Hand := preload("res://vr/hand.gd")
var _bad := 0
var m := TriggerMove.new()
var h := Hand.new()
var now := 0

func check(ok: bool, what: String) -> void:
	if not ok:
		_bad += 1
		print("FAIL ", what)

func step(t: float, p: Variant, dt := 14) -> float:
	now += dt
	h.trigger = t
	h.update(0.014)
	return m.sample(h, p, now)

func near(v: float, want: float, what: String) -> void:
	check(absf(v - want) < 0.001, "%s: %.3f, expected %.3f" % [what, v, want])

func _init() -> void:
	near(step(0.0, Vector2(0, 0)), -1.0, "open trigger")
	near(step(0.1, Vector2(0, 0)), -1.0, "start")
	near(step(0.3, Vector2(1, 1)), -1.0, "partial pull")
	near(step(0.7, Vector2(3, 4)), 5.0, "movement on the plane")
	near(step(0.9, Vector2(30, 40)), -1.0, "a longer pull writes no second line")
	near(step(0.5, Vector2(30, 40)), -1.0, "the trigger stays closed above 40 %")
	near(step(0.8, Vector2(30, 40)), -1.0, "hysteresis is not a new pull")
	near(step(0.0, Vector2.ZERO), -1.0, "open again")

	# Both limits are between two frames.
	m.reset()
	step(0.0, Vector2.ZERO)
	near(step(1.0, Vector2(10, 0)), 9.0, "one frame between 0 % and 100 %")
	step(0.0, Vector2.ZERO)
	step(0.2, Vector2(0, 2))
	# Start at 0.1 is (0, 1). The end is the position that the app uses.
	near(step(0.8, Vector2(0, 8)), 7.0, "start between frames")

	step(0.0, Vector2(1, 1))
	step(0.2, Vector2(1, 1))
	near(step(0.8, Vector2(1, 1)), 0.0, "no movement is also a measurement")

	step(0.0, Vector2.ZERO)
	step(0.3, Vector2(10, 10))
	step(0.0, Vector2(20, 20))
	step(0.1, Vector2(20, 20))
	near(step(0.7, Vector2(22, 20)), 2.0, "after a cancelled pull")

	step(0.0, Vector2.ZERO)
	step(0.3, Vector2.ZERO)
	near(step(0.4, null), -1.0, "a panel takes the pointer")
	near(step(0.7, Vector2(50, 50)), -1.0, "no measurement after a panel")

	step(0.0, Vector2.ZERO)
	step(0.3, Vector2.ZERO)
	near(step(0.7, Vector2(50, 50), 501), -1.0, "no measurement after a pause")

	step(0.0, Vector2.ZERO)
	step(0.3, Vector2.ZERO)
	h = Hand.new()
	near(step(0.7, Vector2(50, 50)), -1.0, "no measurement with a different hand")

	step(0.0, Vector2.ZERO)
	step(0.3, Vector2.ZERO)
	m.reset()
	near(step(0.7, Vector2(50, 50)), -1.0, "no measurement after a change of the sketch")

	step(0.0, Vector2.ZERO)
	step(0.7, Vector2.ONE)
	step(0.3, Vector2.ONE)
	near(step(0.7, Vector2(5, 5)), -1.0, "a new pull without a position below 10 %")

	print("trigger_move_test: %d failures" % _bad)
	quit(1 if _bad else 0)
