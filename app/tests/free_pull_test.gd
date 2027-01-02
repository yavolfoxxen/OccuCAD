# SPDX-License-Identifier: LGPL-2.1-or-later
## Tests "Free pull" (free_pull.gd). It calls the functions directly, with the core. It does not simulate the headset, the hands or the controllers.
## Run: godot --headless --path app -s res://tests/free_pull_test.gd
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


func size(value: float) -> Dictionary:
	for k: Dictionary in v.sketch.view.data["constraints"]:
		if k["expr"] != "" and absf(float(k["value"]) - value) < 1e-4:
			return k
	return {}


## The commands of one pull of a circle centre, without a controller
func pull(hole: int, to: Array) -> void:
	v.exec({"cmd": "group.begin", "name": "Move"})
	v.sketch.free_pull.start([{"geo": hole, "pos": 3}])
	v.exec({"cmd": "sketch.drag", "geo": hole, "pos": 3, "to": to, "live": true}, true)
	v.sketch.free_pull.finish()
	v.exec({"cmd": "group.end"})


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
	v.exec({"cmd": "sketch.complete"})
	await process_frame
	var s: Variant = v.sketch
	s._w = 0.1   # The distance of the eye sets this width.
	s.set_tool("select")
	check("free_pull" in s.suggestions(), "the hand panel offers it")
	var hole: int = s.view.types.find_key("circle")
	var at := func() -> Vector2: return s.view.point_of({"geo": hole, "pos": 3})
	pull(hole, [30.3, 20])
	check(at.call().is_equal_approx(Vector2(30, 20)) and int(s.view.data["dof"]) == 0, "an automatic size changes, in full millimetres")
	v.exec({"cmd": "undo"})
	check(at.call().is_equal_approx(Vector2(20, 20)), "one Undo")
	for k: Dictionary in s.view.data["constraints"]:   # Now the sizes belong to the user.
		if k["expr"] != "":
			v.exec({"cmd": "sketch.set_value", "constraint": k["id"], "expr": k["expr"]})
	pull(hole, [30.3, 20])
	check(at.call().is_equal_approx(Vector2(20, 20)), "a size of the user holds the circle")
	v.action("free_pull")
	check(s.free_pull.mode == 1, "on")
	pull(hole, [30.3, 24.6])
	check(at.call().is_equal_approx(Vector2(30, 25)) and int(s.view.data["dof"]) == 0, "the sizes of the user change")
	check(s.view.data["constraints"].all(func(k: Dictionary) -> bool: return not k["reference"]), "all sizes control the sketch again")
	v.spoken.voice_command("free pull", v.spoken._phrases().get("free pull", ""), "", "")
	check(s.free_pull.mode == 2, "the spoken words")
	v.action("free_pull")
	check(s.free_pull.mode == 0, "off")
	print("%d checks, %d failures" % [count, fails])
	quit(1 if fails else 0)
