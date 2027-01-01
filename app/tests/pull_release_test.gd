# SPDX-License-Identifier: LGPL-2.1-or-later
## Calls the functions for the slow pointer and for the end of a pull directly, with the core. No hands, no headset.
## Run: godot --headless --path app -s res://tests/pull_release_test.gd
extends SceneTree

const SlowHand := preload("res://vr/slow_hand.gd")
const U := preload("res://vr/util.gd")
const Root := preload("res://vr/vr_root.gd")
const Shell := preload("res://tests/part_shell.gd")
var _bad := 0

func check(ok: bool, what: String) -> void:
	if not ok:
		_bad += 1
		print("FAIL ", what)

func at(x: float) -> Transform3D:
	return Transform3D(Basis.IDENTITY, Vector3(x, 0, 0))

func _initialize() -> void:
	run.call_deferred()

func slow() -> void:
	var s := SlowHand.new()
	var x := func(hand: float, grip: bool, trigger: bool, free := true) -> float: return s.pose(at(hand), grip, trigger, free).origin.x
	check(is_equal_approx(x.call(1.0, false, true), 1.0), "without the grip, the pointer is the hand")
	check(is_equal_approx(x.call(1.0, true, true), 1.0), "the slow movement starts at the hand")
	check(is_equal_approx(x.call(1.5, true, true), 1.1), "one fifth of the movement")
	check(is_equal_approx(x.call(1.5, false, true), 1.1), "the grip opens first: no jump")
	check(is_equal_approx(x.call(1.5, false, false), 1.5), "after the trigger, the pointer is the hand")
	x.call(2.0, true, false)
	check(is_equal_approx(x.call(3.0, true, false, false), 3.0), "a panel or a zoom stops the slow movement")
	check(is_equal_approx(x.call(3.0, true, false), 3.0), "the slow movement starts again at the hand")
	var turned := Transform3D(Basis(Vector3.UP, 1.0), Vector3.ZERO)
	s.pose(at(0.0), false, false, true, true)
	s.pose(at(0.0), true, false, true, true)
	check(absf(s.pose(turned, true, false, true, true).basis.get_euler().y - 0.2) < 0.001, "one fifth of the turn")
	check(is_equal_approx(U.pull_start(0.01, 0.2), 0.01) and is_equal_approx(U.pull_start(0.01, 1.5), 0.03), "a click far away")

func length(ui: Node, id: int) -> String:
	return str(ui._feature(id).get("height", ""))

func arrow() -> void:
	var ui := Shell.new()
	ui.start(root)
	var id := int(ui.exec({"cmd": "feature.add", "type": "cylinder", "op": "new", "radius": "20", "height": "10"})["feature"])
	await ui.ready_()
	var h: Object = ui.part.handle
	h.show_feature(id)
	var first := length(ui, id)
	check(first.begins_with("10"), "the cylinder: '%s' %s" % [first, ui.errors])
	for back: bool in [true, false]:
		ui.exec({"cmd": "group.begin"}, true)
		h.held = true
		h._edit = {"cmd": "feature.edit", "feature": id}
		h._field = "height"
		h._send(15.0)
		check(length(ui, id).begins_with("15"), "the pull changes the size: " + length(ui, id))
		if back:
			check(ui.part.stop_pull() and not h.held, "B stops the pull")
			check(length(ui, id) == first, "the size goes back: " + length(ui, id))
			check(not ui.part.stop_pull(), "there is no pull")
		else:
			ui.part.drop()
			check(not h.held and length(ui, id).begins_with("15"), "a command keeps the size")
			ui.exec({"cmd": "undo"})
			check(length(ui, id) == first, "the pull is one undo step")
	ui.queue_free()

func pipe() -> void:
	var ui := Shell.new()
	ui.start(root)
	ui.part.action("pipe")
	var pipe: Object = ui.part.pipe
	for x: float in [0.0, 20.0]:
		pipe.take(pipe.at(Vector3(x, 0, 0)).merged({"kind": "pipe"}), Vector3.ZERO, Vector3.RIGHT)
	check(not ui.part.stop_pull() and pipe.points.size() == 2, "a pipe without a pull")
	pipe.take({"point": 1, "p": Vector3(20, 0, 0)}, Vector3.ZERO, Vector3.RIGHT)
	pipe.update({"trigger_held": true}, pipe.at(Vector3(20, 30, 0)))
	check(pipe.points[1]["p"] == Vector3(20, 30, 0), "the point moves")
	check(ui.part.stop_pull() and pipe.held < 0 and pipe.points[1]["p"] == Vector3(20, 0, 0), "B puts the point back")
	check(pipe.points.size() == 2, "the pipe keeps its points")
	ui.queue_free()

func wheel() -> void:
	check(not Root.holds(0.1, false, false), "a short push of B")
	check(Root.holds(0.3, false, false) and Root.holds(0.1, true, false), "a long push, or a movement, opens the wheel")
	check(not Root.holds(0.3, true, true), "with a number pad, each push of B cancels the pad")

func run() -> void:
	slow()
	wheel()
	pipe()
	await arrow()
	print("pull_release_test: %d failures" % _bad)
	quit(1 if _bad else 0)
