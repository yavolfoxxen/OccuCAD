# SPDX-License-Identifier: LGPL-2.1-or-later
## Calls the two functions that calculate the direction of the thumbstick and the point below the pointer. No scene, no headset.
## Run: godot --headless --path app -s res://tests/thumbstick_test.gd
extends SceneTree

const Hand := preload("res://vr/hand.gd")
const SketchEditor := preload("res://vr/sketch_editor.gd")
var _bad := 0

func check(ok: bool, what: String) -> void:
	if not ok:
		_bad += 1
		print("FAIL ", what)

func _init() -> void:
	var none := Vector2i.ZERO
	check(Hand.stick_axis(Vector2(0.9, 0.1), none) == Vector2i(1, 0), "right")
	check(Hand.stick_axis(Vector2(0.1, -0.9), none) == Vector2i(0, -1), "down")
	check(Hand.stick_axis(Vector2(0.2, 0.2), Vector2i(1, 0)) == none, "the center")
	check(Hand.stick_axis(Vector2(0.5, 0.0), Vector2i(1, 0)) == Vector2i(1, 0), "the last direction stays on the way to the center")
	check(Hand.stick_axis(Vector2(0.5, 0.0), none) == none, "a small tilt")
	for last: Vector2i in [Vector2i(1, 0), Vector2i(0, 1)]:
		for a: float in [40.0, 44.0, 46.0, 50.0]:
			check(Hand.stick_axis(Vector2.from_angle(deg_to_rad(a)) * 0.7, last) == last, "%s stays at %s degrees" % [last, a])
	check(Hand.stick_axis(Vector2(0.2, 0.8), Vector2i(1, 0)) == Vector2i(0, 1), "a new direction")
	# The hand comes nearer to the plane. The point must move without a jump.
	var n := Vector3(0, 0, 1)
	var d := Vector3(1, 0, -1).normalized()
	var was: Variant = null
	var most := 0.0
	for i in 400:
		var q: Variant = SketchEditor.touch_or_ray(Vector3(0, 0, 0.2 - i * 0.0005), d, Vector3.ZERO, n)
		if q != null and was != null:
			most = maxf(most, (q as Vector3).distance_to(was))
		was = q
	check(most > 0.0 and most < 0.003, "the largest movement for 0.5 mm of the hand: %s" % most)
	check(SketchEditor.touch_or_ray(Vector3(0, 0, 1), n, Vector3.ZERO, n) == null, "the pointer goes away from the plane")
	check((SketchEditor.touch_or_ray(Vector3(0, 0, 1), -n, Vector3.ZERO, n) as Vector3).is_zero_approx(), "a ray from far away")
	print("thumbstick_test: %d failures" % _bad)
	quit(1 if _bad else 0)
