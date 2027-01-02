# SPDX-License-Identifier: LGPL-2.1-or-later
## The shapes of the section view. Only calculations.
## Run: godot --headless --path app -s tests/section_test.gd
extends SceneTree

const Shape := preload("res://vr/section_shape.gd")
const Section := preload("res://vr/section.gd")
var fails := 0
var count := 0

func check(ok: bool, text: String) -> void:
	count += 1
	if not ok:
		fails += 1
		printerr("FAIL ", text)

func _initialize() -> void:
	var s := Shape.new()
	s.axes = [Vector3.UP, Vector3.RIGHT, Vector3.BACK]
	s.at = Vector3(1, 2, 3)
	s.half = Vector3(2, 3, 4)
	check(s.hides(Vector3(0, 3, 0)) and not s.hides(Vector3(0, 1, 0)), "a plane")
	check(s.spans(Vector3(0, 10, 0), Vector3.DOWN) == [[8.0, INF]], "a ray through a plane")
	s.kind = Shape.CORNER
	check(s.hides(Vector3(2, 3, -9)) and not s.hides(Vector3(0, 3, 0)) and not s.hides(Vector3(2, 1, 0)), "a corner of two planes")
	check(s.spans(Vector3(-9, 3, 0), Vector3.RIGHT) == [[0.0, 10.0]], "a ray into the corner")
	check(s.spans(Vector3(-9, 1, 0), Vector3.RIGHT) == [[0.0, INF]], "a ray below the corner")
	s.kind = Shape.CORNER3
	check(s.hides(Vector3(2, 3, 4)) and not s.hides(Vector3(2, 3, 2)), "a corner of three planes")
	s.kind = Shape.BOX
	check(not s.hides(s.at) and s.hides(Vector3(1, 4.5, 3)) and s.hides(Vector3(4.5, 2, 3)), "a box")
	check(s.spans(Vector3(1, 12, 3), Vector3.DOWN) == [[8.0, 12.0]] and s.spans(Vector3(9, 12, 3), Vector3.DOWN) == [], "a ray through a box")
	# hides() and spans() have the same rule, for all types and inclined axes.
	var r := RandomNumberGenerator.new()
	r.seed = 5
	var wrong := 0
	for n in 2000:
		s.kind = n % 4
		var q := Basis(Vector3(r.randfn(), r.randfn(), r.randfn()).normalized(), r.randf() * TAU)
		s.axes = [q.x, q.y, q.z]
		var o := Vector3(r.randfn(), r.randfn(), r.randfn()) * 5.0
		var d := Vector3(r.randfn(), r.randfn(), r.randfn()).normalized()
		var all := s.spans(o, d)
		var t := r.randf() * 15.0
		var edge: bool = all.any(func(a: Array) -> bool: return absf(a[0] - t) < 1e-3 or absf(a[1] - t) < 1e-3)
		if not edge and s.hides(o + d * t) == all.any(func(a: Array) -> bool: return t > a[0] and t < a[1]):
			wrong += 1
	check(wrong == 0, "%d different results" % wrong)
	# The corner opens to the user.
	s.axes[0] = Vector3.FORWARD
	s.complete(Vector3(2, 1, -3).normalized())
	check(str(s.axes) == str([Vector3.FORWARD, Vector3.RIGHT, Vector3.UP]), "the axes: %s" % [s.axes])
	s.axes[0] = Vector3.DOWN
	s.complete(Vector3(1, -1, 5).normalized())
	check(s.axes[1] == Vector3.RIGHT and s.axes[2] == Vector3.BACK, "the vertical planes come first: %s" % [s.axes])
	var near := Section.snapped_axes([Vector3(0.05, 1, 0).normalized(), Vector3(1, -0.05, 0.06).normalized(), Vector3(0, 0, 1)] as Array[Vector3], 8.0)
	check(near[0] == Vector3.UP and near[1] == Vector3.RIGHT and near[2] == Vector3.BACK, "near axes snap: %s" % [near])
	print("section_test: %d checks, %d failures" % [count, fails])
	quit(1 if fails else 0)
