# SPDX-License-Identifier: LGPL-2.1-or-later
## Calls the function that finds the pointer at the start of a pull of the trigger, with fixed numbers. No scene, no headset.
## Run: godot --headless --path app -s res://tests/steady_pull_test.gd
extends SceneTree

const Steady := preload("res://vr/steady_pull.gd")
const DT := 1.0 / 72.0
var _bad := 0

func check(ok: bool, what: String) -> void:
	if not ok:
		_bad += 1
		print("FAIL ", what)

static func at(angle: float, x := 0.0) -> Transform3D:
	return Transform3D(Basis(Vector3.RIGHT, angle), Vector3(x, 1, 0))

## Gives the pointer of each value. The last value closes the trigger.
func go(values: Array) -> Array:
	var s := Steady.new()
	var out := []
	for i in values.size():
		out.append(s.pose(values[i][1], values[i][0], i == values.size() - 1, DT))
	return out

func _initialize() -> void:
	var r := go([[0.0, at(0.0)], [0.0, at(0.001)], [0.3, at(0.005)], [0.7, at(0.01)]])
	check(r[3].is_equal_approx(at(0.001)), "a quick pull uses the pointer from its start")
	check(r[2].is_equal_approx(at(0.005)), "before that, the pointer does not change")
	r = go([[0.2, at(0.0)], [0.21, at(0.002)], [0.5, at(0.004)], [0.7, at(0.006)]])
	check(r[3].is_equal_approx(at(0.002)), "a finger that already pushes a little")
	r = go([[0.0, at(0.0)], [0.3, at(0.05)], [0.7, at(0.1)]])
	check(r[2].is_equal_approx(at(0.1)), "a large turn is a movement that the user wants")
	r = go([[0.0, at(0.0)], [0.7, at(0.0, 0.02)]])
	check(r[1].is_equal_approx(at(0.0, 0.02)), "a large movement is a movement that the user wants")
	var slow := []
	for i in 73:
		slow.append([0.7 * i / 72.0, at(0.0005 * i)])
	r = go(slow)
	check(r[72].basis.z.angle_to(slow[72][1].basis.z) < 0.0005 * 19 + 1e-4, "a slow pull does not use an old pointer")
	r = go([[0.7, at(0.01)]])
	check(r[0].is_equal_approx(at(0.01)), "no older pointer")
	print("steady_pull_test: ", "OK" if _bad == 0 else "failure")
	quit(0 if _bad == 0 else 1)
