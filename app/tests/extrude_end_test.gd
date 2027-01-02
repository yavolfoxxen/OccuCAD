# SPDX-License-Identifier: LGPL-2.1-or-later
## Calls the functions for the ends of a pad directly, with the core: a round face, the next face and the start. It does not simulate the headset, the hands or the controllers.
## Run: godot --headless --path app -s res://tests/extrude_end_test.gd
extends SceneTree

const Shell := preload("part_shell.gd")
const FeatureTable := preload("res://vr/feature_table.gd")
var ui: Shell
var part: Object
var count := 0
var fails := 0

func _initialize() -> void:
	create_timer(40.0).timeout.connect(func() -> void:
		print("FAIL: the test did not complete in 40 seconds")
		quit(1))
	run.call_deferred()

func check(ok: bool, what: String) -> void:
	count += 1
	if not ok:
		fails += 1
		print("FAIL: " + what)

func last() -> Dictionary:
	return ui.state["features"][-1]

func volume(body: int) -> float:
	return float(ui.cad.exec({"cmd": "measure", "body": body}).get("volume", 0.0))

## Starts "Pad" with a circle with a radius of 3 mm on the XY plane.
func pad(sketch: int) -> void:
	part.cancel()
	part.action("pad")
	part._take({"kind": "sketch", "id": sketch})
	part.op = "new"
	part.side = 0

func run() -> void:
	ui = Shell.new()
	ui.start(root)
	ui.view.scale = 0.01
	part = ui.part
	var b := int(ui.exec({"cmd": "feature.add", "type": "sphere", "radius": "10", "at": [0, 0, 30], "op": "new"})["feature"])
	var roof := int(ui.exec({"cmd": "feature.add", "type": "box", "x": "10", "y": "10", "z": "5", "at": [40, 0, 20], "op": "new"})["feature"])
	ui.exec({"cmd": "sketch.begin", "plane": "XY"})
	ui.exec({"cmd": "sketch.add", "kind": "circle", "points": [[0, 0]], "radius": 3})
	var s := int(ui.state["active_sketch"])
	ui.exec({"cmd": "sketch.close"})
	ui.exec({"cmd": "sketch.begin", "plane": "XY"})
	ui.exec({"cmd": "sketch.add", "kind": "circle", "points": [[40, 0]], "radius": 3})
	var s2 := int(ui.state["active_sketch"])
	ui.exec({"cmd": "sketch.close"})
	await ui.ready_()
	pad(s)
	check(part.want() == "pull", "the pull starts: %s" % part.want())
	# The ball below the pointer
	var h: Variant = part.pick._find_end(Vector3(1, 0, 0), Vector3(0, 0, 1))
	check(h != null and h.get("round", false) and int(h["body"]) == b and absf(float(h["length"]) - 20.0) < 0.2, "the ball: %s" % [h])
	check(part.pick._find_end(Vector3(100, 0, 0), Vector3(0, 0, 1)) == null, "no solid")
	part.data["to_body"] = b
	part.data["to_face"] = h["n"]
	part._pull_done("")
	await ui.ready_()
	check(last()["type"] == "pad" and last()["error"] == "" and last().get("to_face", false) and not last().has("length"), "the pad stops at the ball: %s %s" % [last(), ui.errors])
	check(absf(volume(int(last()["id"])) - 571.95) < 0.05, "the volume: %f" % volume(int(last()["id"])))
	# The next face
	pad(s2)
	check("to_next" in part.suggestions(), "the hand panel has the tool: %s" % [part.suggestions()])
	part.action("to_next")
	await ui.ready_()
	var f := last()
	check(f["type"] == "pad" and f["error"] == "" and f.get("to_next", false) and not f.has("length") and absf(volume(int(f["id"])) - PI * 180.0) < 0.1, "the pad stops at the box: %s %s" % [f, ui.errors])
	check("gap" in FeatureTable._more_sizes(f) and "begin" in FeatureTable._more_sizes(f) and FeatureTable._size_name(f, "begin") != "", "the sizes of the table")
	# The start
	var table := FeatureTable.new()
	table.ui = ui
	ui._shown = int(f["id"])
	table.press("begin_at", "")
	check(part.tool == "edit_plane" and "starts there" in part.prompt(), "the user selects the start: %s" % part.prompt())
	part._take({"kind": "plane", "plane": "XY"})
	check(not last().get("begin_face", false), "a base plane is not possible")
	ui.cad.exec({"cmd": "feature.show_before", "feature": 0})
	part.cancel()
	ui.exec({"cmd": "feature.edit", "feature": f["id"], "begin": "5"})
	await ui.ready_()
	check(last()["begin"] == "5" and absf(volume(int(f["id"])) - PI * 135.0) < 0.1, "the start: %s" % last())
	table.press("begin_off", "")
	await ui.ready_()
	check(not last().has("begin") and absf(volume(int(f["id"])) - PI * 180.0) < 0.1, "the start is at the sketch again")
	ui.exec({"cmd": "feature.edit", "feature": f["id"], "length": "4"})
	await ui.ready_()
	check(not last().has("to_next") and absf(volume(int(f["id"])) - PI * 36.0) < 0.1 and roof > 0, "a length again: %s" % last())
	part.sel.assign([{"kind": "face", "body": int(f["id"]), "n": 1, "p": Vector3.ZERO}])
	check(part.can("to_next"), "a finished pad")
	part.action("to_next")
	await ui.ready_()
	check(last().get("to_next", false) and last()["error"] == "", "the finished pad stops at the next face: %s" % last())
	print("extrude_end_test: %d checks, %d failures" % [count, fails])
	quit(1 if fails else 0)
