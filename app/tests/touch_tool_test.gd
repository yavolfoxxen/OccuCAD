# SPDX-License-Identifier: LGPL-2.1-or-later
## Tests "Tangent circle", "Tangent arc" and "Tangent line" (touch_tool.gd). It calls the functions directly, with the core. It does not simulate the headset, the hands or the controllers.
## Run: godot --headless --path app -s res://tests/touch_tool_test.gd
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
	var a := add("circle", [[0, 0], [10, 0]])
	var b := add("circle", [[50, 0], [55, 0]])
	var l := add("line", [[-20, -30], [80, -30]])
	await process_frame
	var s: Variant = v.sketch
	s._w = 0.1   # The distance of the eye sets this width.
	v.action("touch_line")
	check(s.tool == "touch_line", "the tool starts")
	s.touch.click(l, Vector2(0, -30))
	check(s.touch._curves.is_empty(), "a line cannot touch a line")
	s.touch.click(a, Vector2(1, 9))
	s.touch.click(b, Vector2(51, 5))
	check(s.touch.list.size() == 4 and s.prompt().contains("1 of 4"), s.prompt())
	s.touch.next(-1)
	check(s.touch.index == 3, "the thumbstick selects a solution")
	s.touch.next(1)
	var r := preload("res://vr/util.gd").Ribbons.new()
	s.touch.draw(r, 0.1)
	check(not r.v.is_empty(), "the solutions show")
	s.touch.click(null, Vector2.ZERO)
	check(number("line") == 2 and s.touch._curves.is_empty(), "the trigger draws the line")
	v.action("touch_circle")
	for q: Array in [[a, Vector2(5, -9)], [b, Vector2(48, -4)], [l, Vector2(25, -30)]]:
		s.touch.click(q[0], q[1])
	check(not s.touch.list.is_empty(), "three curves give a circle")
	check(s.back() and s.touch.list.is_empty() and s.touch._curves.size() == 2, "B goes one step back")
	s.touch.click(null, Vector2(20, 20))
	check(v.keypad.visible, "an empty area asks for the radius")
	v.keypad.enter("1", true)
	v.keypad.key("ok")
	check(s.touch.list.is_empty() and s.touch._curves.size() == 2, "a radius that is not possible")
	s.touch.size("30")
	s.touch.click(null, Vector2.ZERO)
	check(number("circle") == 3, "a circle with a radius")
	check(s.view.data["constraints"].any(func(k: Dictionary) -> bool: return k["type"] == "radius" and k["expr"] == "30"), "the radius is a size")
	v.spoken.voice_command("tangent arc", v.spoken._phrases().get("tangent arc", ""), "", "")
	s.touch.click(a, Vector2(5, 9))
	s.touch.click(b, Vector2(48, 4))
	check(v.keypad.visible, "an arc asks for its radius")
	v.keypad.enter("40", true)
	v.keypad.key("ok")
	s.touch.click(null, Vector2.ZERO)
	check(number("arc") == 1, "the arc")
	s.touch.click(a, Vector2(5, 9))
	v.exec({"cmd": "sketch.delete", "ids": [a["geo"]]})
	check(s.touch._curves.is_empty(), "a deleted curve is not in the selection")
	print("%d checks, %d failures" % [count, fails])
	quit(1 if fails else 0)
