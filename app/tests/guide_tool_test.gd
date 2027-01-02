# SPDX-License-Identifier: LGPL-2.1-or-later
## Tests "Middle line", "Line across curve" and "Equal points" (guide_tool.gd). It calls the functions directly, with the core. It does not simulate the headset, the hands or the controllers.
## Run: godot --headless --path app -s res://tests/guide_tool_test.gd
extends SceneTree

var count := 0
var fails := 0
var v: Node


func check(ok: bool, what: String) -> void:
	count += 1
	if not ok:
		fails += 1
		print("FAIL: ", what)


func _initialize() -> void:
	create_timer(60.0).timeout.connect(func() -> void:
		print("FAIL: the test did not complete in 60 seconds")
		quit(1))
	run.call_deferred()


func add(kind: String, points: Array) -> Dictionary:
	return {"geo": int(v.exec({"cmd": "sketch.add", "kind": kind, "points": points})["ids"][0]), "pos": 0}


func number(type: String) -> int:
	return v.sketch.view.types.values().count(type)


func run() -> void:
	var cad := ClassDB.instantiate("VrCad") as Node
	root.add_child(cad)
	v = load("res://vr/vr_root.tscn").instantiate()
	v.simulated = true   # Do not read the controllers.
	root.add_child(v)
	v.set_process(false)
	v.setup(cad)
	v.exec({"cmd": "sketch.begin", "plane": "XY"})
	var s: Variant = v.sketch
	s._w = 0.1   # The distance of the eye sets this width.
	var a := add("line", [[0, 0], [40, 0]])
	var b := add("line", [[0, 0], [0, 30]])
	var c := add("circle", [[100, 0], [120, 0]])
	await process_frame
	var r := preload("res://vr/util.gd").Ribbons.new()
	v.action("middle_line")
	check(s.tool == "middle_line", "the tool starts")
	s.guides.click(c, Vector2(120, 0))
	check(s.guides._curves.is_empty(), "a circle has no middle line")
	s.guides.click(a, Vector2(10, 0))
	s.guides.click(b, Vector2(0, 10))
	s.guides.draw(r, 0.1, null, Vector2.ZERO)
	check(not r.v.is_empty() and s.prompt().contains("the other line"), s.prompt())
	s.guides.step(Vector2i(1, 0))
	s.guides.click(null, Vector2.ZERO)
	await process_frame
	check(number("line") == 3 and s.guides._curves.is_empty(), "the middle line")
	check(s.view.data["constraints"].any(func(k: Dictionary) -> bool: return k["type"] == "middle_line"), "the constraint of the middle line")
	v.action("select")
	s.selection.assign([a, b])
	v.action("middle_line")
	check(s.guides._curves.size() == 2, "the selected lines are the first step")
	check(s.guides.back() and s.guides._curves.size() == 1, "B goes one step back")
	# A point, then the curve
	v.action("cross_line")
	s.guides.click(null, Vector2(130, 30))
	s.guides.draw(r, 0.1, c, Vector2(117, 9))
	check(s.guides._curves.is_empty() and s.guides._show.get("lines", []).size() == 1, "the line shows before the pull")
	s.guides.click(c, Vector2(117, 9))
	await process_frame
	check(number("line") == 4 and s.guides._from == null, "a line across the circle")
	# A place on the curve, then the length
	s.guides.click(a, Vector2(20, 0.3))
	check(s.prompt().contains("length"), s.prompt())
	s.guides.click(null, Vector2(22, 15))
	await process_frame
	check(number("line") == 5, "a line from the first line")
	var l: PackedVector2Array = s.view.lines[s.view.lines.keys().max()]
	check(l[0].distance_to(Vector2(20, 0)) < 1e-3 and l[1].distance_to(Vector2(20, 15)) < 1e-3, "its position: %s" % l)
	# Points
	v.action("divide")
	s.guides.click(a, Vector2(10, 0))
	s.guides.step(Vector2i(0, 1))
	s.guides.step(Vector2i(1, 0))
	check(s.divisions == 6 and not s.guides.ends, "the number of points, and no points at the ends")
	check(s.guides.draw(r, 0.1, null, Vector2.ZERO) == "6 points", "the points show")
	s.guides.click(null, Vector2.ZERO)
	await process_frame
	check(number("point") == 6, "six points")
	v.exec({"cmd": "undo"})
	await process_frame
	check(number("point") == 0, "one undo step")
	print("%d checks, %d failures" % [count, fails])
	quit(1 if fails > 0 else 0)
