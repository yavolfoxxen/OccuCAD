# SPDX-License-Identifier: LGPL-2.1-or-later
## Calls the functions of "Measure" directly, with the core. No hands, no headset.
## Run: godot --headless --path app -s res://tests/measure_tool_test.gd
extends "hole_places_test.gd"

var tool: Object

func near(x: float, y: float, z: float, from := Vector3(30, -40, 60)) -> Dictionary:
	var p := Vector3(x, y, z)
	var o := p + from
	var h: Variant = part.pick._find(o, (p - o).normalized())
	return h if h != null else {}

func value(what: String, v: float, text: String) -> void:
	var m: Array = part.measured()
	check(m.size() == 2 and m[0] == what and absf(m[1] - v) < 0.001, "%s: %s, not %f" % [text, m, v])

func run() -> void:
	var b := await begin({"type": "box", "x": "60", "y": "40", "z": "10"})
	part.action("measure_part")
	tool = part.own["measure_part"]
	check(part.tool == "measure_part" and part.want() == "ends" and part.measured().is_empty(), "the tool starts")
	# Two corners
	tool.add(near(30, -20, 10))
	check(part.picks.size() == 1 and part.picks[0]["text"] == "Corner" and "X 30 mm, Y -20 mm, Z 10 mm" in part.prompt(), "a corner: %s %s" % [part.picks, part.prompt()])
	tool.add(near(-30, 20, 10))
	value("distance", sqrt(60.0 * 60 + 40.0 * 40), "two corners")
	check("X 60 mm, Y 40 mm" in part.prompt() and not "Z" in part.prompt().get_slice("For an", 0), "the parts along X and Y: " + part.prompt())
	check(str(part.suggestions()) == str(["keep_measure", "make_variable"]) and tool.result()["lines"].size() == 3, "the hand panel has Make variable")
	# A third point gives an angle.
	tool.add(near(30, 20, 10))
	value("angle", rad_to_deg(atan(40.0 / 60.0)), "three points")
	tool.add(near(30, -20, 10))
	check(part.picks.size() == 1, "a fourth end starts again")
	tool.add(near(30, -20, 10))
	check(part.picks.is_empty(), "the same end again removes it")
	# The middle of an edge, and a flat face
	tool.add(near(0, -20, 10))
	check(part.picks[0]["text"] == "Middle of the edge", "the middle: %s" % [part.picks])
	var side: Dictionary = near(30, 7, 4, Vector3(60, 0, 0))
	check(side.get("kind") == "face", "the side: %s" % side)
	tool.add(side)
	value("distance", 30.0, "a point and a face")
	check("Shortest distance" in part.prompt(), "the text tells it: " + part.prompt())
	# A point of the surface
	tool.next("")
	tool.turn()
	tool.add(near(12, 7, 10, Vector3(0, 0, 60)))
	check(part.picks[0]["kind"] == "at" and (part.picks[0]["p"] as Vector3).is_equal_approx(Vector3(12, 7, 10)), "a point of the surface: %s" % [part.picks])
	tool.turn()
	# Two edges: the core measures them.
	tool.next("")
	var top: Variant = part.pick._find_edge(Vector3(15, -20, 70), Vector3(0, 0, -1), 0)
	var far: Variant = part.pick._find_edge(Vector3(15, 20, 70), Vector3(0, 0, -1), 0)
	check(top != null and far != null, "two edges")
	tool.add(top)
	value("length", 60.0, "one edge")
	tool.add(far)
	value("distance", 40.0, "two edges")
	check("Parallel" in part.prompt(), "the edges are parallel: " + part.prompt())
	# A change of the part removes the ends.
	ui.exec({"cmd": "feature.edit", "feature": b, "x": "80"})
	await ui.ready_()
	check(part.tool == "measure_part" and part.picks.is_empty() and part.measured().is_empty(), "no old result after a change")
	check(part.back() and part.tool == "select", "B stops the tool")
	# Many edges
	for h: Dictionary in [top, far, {"kind": "edge", "body": b, "n": 1}]:
		part.sel.append(h.duplicate())
	part.sel.map(func(s: Dictionary) -> void: s.erase("facts"))
	check("3 edges, full length" in part.facts() and part.measured()[0] == "length", "many edges: " + part.facts())
	part.sel.clear()
	part.sel.assign([1, 2, 3, 4, 5, 6].map(func(i: int) -> Dictionary: return {"kind": "face", "body": b, "n": i}))
	value("area", 2.0 * (80 * 40 + 80 * 10 + 40 * 10), "all faces")
	print("measure_tool_test: %d checks, %d failures" % [count, fails])
	quit(1 if fails else 0)
