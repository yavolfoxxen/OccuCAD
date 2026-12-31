# SPDX-License-Identifier: LGPL-2.1-or-later
## Moves the simulated hands at random: tools, clicks, buttons, panels and values. It finds script errors and incorrect undo steps.
## Run: godot --headless --path app -s res://tests/random_hand_test.gd -- <seed>
## Examine the output for SCRIPT ERROR. The lines with "#" show the steps before the error.
extends "res://vr/test/run_core_test.gd"

const STEPS := 500
static var ALL: Array = preload("res://vr/actions.gd").LIST.keys()
const SECONDS := 30.0
const SKETCH := ["line", "arc3", "arc_center", "circle", "circle3", "rect", "rect_center", "polygon", "slot", "spline", "point", "dimension", "horizontal", "vertical", "parallel",
	"perpendicular", "tangent", "equal", "coincident", "point_on", "symmetric", "midpoint", "lock", "trim", "extend", "linear2d", "copy2d", "turn2d", "corner", "cut_corner", "offset", "project", "mirror2d", "polar2d", "construction",
	"delete", "finish_sketch", "select", "undo", "redo", "again", "auto_snap"]
const PART := ["again", "variables", "history", "files", "undo", "redo", "fit_view", "lock_view", "delete", "edit_sketch", "make_variable", "new_sketch", "new_sketch", "new_sketch"]
const VALUES := ["5", "10", "3", "w", "0", "-4", "abc", "", "2.5", "10/3"]


func run() -> void:
	var a := OS.get_cmdline_user_args()
	var number := int(a[0]) if not a.is_empty() else 1
	seed(number)
	make()
	var dir := "user://random_hand_%d" % number
	ui.files_dir = dir
	var part: Array = ui.part.STEPS.keys() + PART
	var start := Time.get_ticks_msec()
	for i in STEPS:
		if Time.get_ticks_msec() - start > SECONDS * 1000.0:
			break
		step(i, part)
		if i % 5 == 0:   # The solids come from the second thread of the core.
			await create_timer(0.03).timeout
			frames(2)
	ui.keypad.visible = false
	var n := 0
	while cad.exec({"cmd": "undo"})["ok"]:
		n += 1
	check(st()["features"].is_empty() and st()["variables"].is_empty(), "undo of all steps gives an empty part")
	for f in DirAccess.get_files_at(dir):
		DirAccess.remove_absolute(dir.path_join(f))
	DirAccess.remove_absolute(dir)
	print("random_hand_test: seed %d, %d undo steps, %d failures" % [number, n, fails])
	quit(1 if fails > 0 else 0)


func step(i: int, part: Array) -> void:
	var k := randi() % 14
	if k < 3:
		# One of four commands is any command of the interface. Thus the test also uses new tools and tools for a different mode.
		var t: String = (ALL if randi() % 4 == 0 else SKETCH if ui.active != 0 else part).pick_random()
		print("#%d tool %s" % [i, t])
		ui.action(t)
	elif k < 8:
		var p := Vector3(randi_range(-6, 6) * 5, randi_range(-6, 6) * 5, [0, 20].pick_random())
		var drag := randi() % 6 == 0
		print("#%d %s %s" % [i, "drag" if drag else "click", p])
		_point(p)
		if drag:
			ui.right.trigger = 1.0
			frames()
			_point(Vector3(p.y, p.x, p.z))
			ui.right.trigger = 0.0
			frames()
		else:
			pull()
			if randi() % 6 == 0:   # Two fast pulls select a chain.
				pull()
	elif k < 11:
		var b: String = ["low", "high", "click"].pick_random()
		print("#%d button %s, %s hand" % [i, b, "second" if k == 10 else "first"])
		push(b, ui.left if k == 10 else ui.right)
	elif k == 11:
		print("#%d thumbstick" % i)
		stick([Vector2.RIGHT, Vector2.LEFT, Vector2.UP, Vector2.DOWN].pick_random())
	elif ui.keypad.visible:
		var v: String = VALUES.pick_random()
		print("#%d value '%s'" % [i, v])
		ui.keypad.enter(v, true)
		ui.keypad.key("ok")
	elif ui.table.visible:
		var ids: Array = ui.table.items.filter(func(q: Dictionary) -> bool: return q.has("id")).map(func(q: Dictionary) -> String: return q["id"])
		if not ids.is_empty():
			var id: String = ids.pick_random()
			print("#%d table %s" % [i, id])
			press_item(ui.table, id)
	frames(2)


func _point(p: Vector3) -> void:
	if ui.active != 0:
		aim2(Vector2(p.x, p.y))
	else:
		aim3(p)
