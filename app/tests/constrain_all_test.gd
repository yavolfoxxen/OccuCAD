# SPDX-License-Identifier: LGPL-2.1-or-later
## Tests one constraint for all selected elements (constrain_all.gd). It calls the functions directly, with the core. It does not simulate the headset, the hands or the controllers.
## Run: godot --headless --path app -s res://tests/constrain_all_test.gd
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


func number_of(type: String) -> int:
	return v.sketch.view.data.get("constraints", []).filter(func(k: Dictionary) -> bool: return k["type"] == type).size()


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
	var lines: Array[Dictionary] = []
	for i in 4:
		lines.append(add("line", [[0, 12 * i + i % 3], [30, 12 * i + 2]]))
	await process_frame
	s.selection.assign(lines)
	check("parallel" in s.suggestions() and s.many.on().is_empty(), "the hand panel offers Parallel for four lines")
	v.action("parallel")
	await process_frame
	check(number_of("parallel") == 3, "three constraints for four lines")
	s.selection.assign(lines)
	check(s.many.on().keys() == ["parallel"], "the mark of Parallel")
	v.action("even")
	await process_frame
	check(number_of("even") == 2, "equal distances between four lines")
	s.selection.assign(lines)
	check(s.many.on().has("even"), "the mark of Equal distances")
	v.action("parallel")
	await process_frame
	check(number_of("parallel") == 3, "a spoken tool name does not remove a constraint")
	s.selection.assign(lines)
	v.action("select")
	s.selection.assign(lines)
	v._on_hand_panel("even")
	await process_frame
	check(number_of("even") == 0 and number_of("parallel") == 3, "a push on a marked constraint removes it")
	var a := add("circle", [[60, 0], [65, 0]])
	var b := add("circle", [[62, 3], [72, 0]])
	await process_frame
	s.selection.assign([a, b])
	check("same_centre" in s.suggestions(), "the hand panel offers Same centre")
	v.action("same_centre")
	await process_frame
	check(number_of("coincident") == 1, "the same centre")
	s.selection.assign([a, b])
	check(s.many.on().has("same_centre"), "the mark of Same centre")
	s.selection.assign([lines[0], lines[1]])
	v.action("same_line")
	await process_frame
	check(number_of("point_on") > 0, "the same line")
	v.exec({"cmd": "undo"})
	s.selection.assign([a, lines[0]])
	check(s.fit("equal").is_empty() and s.fit("even").is_empty(), "elements of different types")
	var flags: Dictionary = s.many.on()
	check(flags.is_empty(), "no marks for elements of different types")
	print("%d checks, %d failures" % [count, fails])
	quit(1 if fails > 0 else 0)
