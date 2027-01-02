# SPDX-License-Identifier: LGPL-2.1-or-later
## Tests "Complete sketch" (complete_sketch.gd). It calls the functions directly, with the core. It does not simulate the headset, the hands or the controllers.
## Run: godot --headless --path app -s res://tests/complete_sketch_test.gd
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


func number() -> int:
	return v.sketch.view.data["constraints"].size()


func run() -> void:
	var cad := ClassDB.instantiate("VrCad") as Node
	root.add_child(cad)
	v = load("res://vr/vr_root.tscn").instantiate()
	v.simulated = true   # Do not read the controllers.
	root.add_child(v)
	v.set_process(false)
	v.setup(cad)
	v.exec({"cmd": "sketch.begin", "plane": "XY"})
	v.exec({"cmd": "sketch.add", "kind": "rect", "points": [[10, 5], [60, 35]]})
	v.exec({"cmd": "sketch.add", "kind": "circle", "points": [[20, 20], [23, 20]]})
	await process_frame
	var s: Variant = v.sketch
	s._w = 0.1   # The distance of the eye sets this width.
	s.set_tool("select")
	check("complete_sketch" in s.suggestions(), "the hand panel offers it")
	var before := number()
	v.action("complete_sketch")
	check(s.tool == "complete_sketch", "the tool waits for an answer")
	check(int(s.view.data["dof"]) == 0 and s.view.fresh.size() == number() - before, "the sketch is complete, and the new items have a colour")
	check(s.prompt().contains("7 sizes"), s.prompt())
	var all := number()
	s.complete.next(1)
	check(s.complete.made.is_empty() and number() == before, "only constraints: there is nothing to add")
	s.complete.next(1)
	check(number() == all, "only sizes")
	s.back()
	check(number() == before and s.tool == "select" and s.view.fresh.is_empty(), "B removes all")
	v.spoken.voice_command("complete sketch", v.spoken._phrases().get("complete sketch", ""), "", "")
	check(number() == all, "the spoken words")
	s.complete.keep()
	check(number() == all and s.tool == "select" and s.view.fresh.is_empty(), "the trigger keeps them")
	check(not "complete_sketch" in s.suggestions(), "a complete sketch does not need it")
	v.exec({"cmd": "undo"})
	check(number() == before, "one Undo")
	v.action("complete_sketch")
	v.exec({"cmd": "undo"})
	check(s.tool == "select", "an Undo stops the tool")
	s.selection.assign([{"geo": int(s.view.data["geos"][-1]["id"]), "pos": 0}])
	v.action("complete_sketch")
	check(s.complete.made["sizes"].size() == 3, "only the selected circle")
	s.back()
	print("%d checks, %d failures" % [count, fails])
	quit(1 if fails else 0)
