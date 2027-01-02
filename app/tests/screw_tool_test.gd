# SPDX-License-Identifier: LGPL-2.1-or-later
## Calls the functions of "Screw connection" directly, with the core. It does not simulate the headset, the hands or the controllers.
## Run: godot --headless --path app -s res://tests/screw_tool_test.gd
extends SceneTree

const Shell := preload("part_shell.gd")
const FeatureTable := preload("res://vr/feature_table.gd")
const ScrewTool := preload("res://vr/screw_tool.gd")
const U := preload("res://vr/util.gd")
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

func at(x: float, y: float) -> Dictionary:
	return part.pick._find(Vector3(x, y, 500), Vector3(0, 0, -1))

func run() -> void:
	ui = Shell.new()
	ui.start(root)
	ui.view.scale = 0.01   # The grid step is 1 mm.
	part = ui.part
	var b := int(ui.exec({"cmd": "feature.add", "type": "box", "x": "60", "y": "40", "z": "15", "op": "new"})["feature"])
	await ui.ready_()
	check(not part.can("screws"), "one solid is not sufficient")
	var c := int(ui.exec({"cmd": "feature.add", "type": "box", "x": "60", "y": "40", "z": "5", "at": [0, 0, 15], "op": "new"})["feature"])
	await ui.ready_()
	check(part.can("screws"), "the tool is available")
	part.action("screws")
	check(part.want() == "points" and "heads of the screws" in part.prompt(), "the text: " + part.prompt())
	at(24, 13)
	part.places.turn(1, 0)
	var h := at(24, 13)
	check(h["all"].size() == 4 and int(h["body"]) == c, "four screws: %s" % h)
	part._take(h)
	await ui.ready_()
	check(last()["type"] == "screws" and last()["error"] == "", "the connection is complete: %s %s" % [last(), ui.errors])
	check(last()["usual"]["body"] == c and last()["usual"]["last"] == b, "the two solids: %s" % last()["usual"])
	check(absf(volume(c) - 12000.0 + 4.0 * PI * 1.7 * 1.7 * 5.0) < 0.5, "four holes for M3: %f" % volume(c))
	check(volume(b) < 36000.0, "holes for the threads: %f" % volume(b))
	# The table
	var id := int(last()["id"])
	ui._shown = id
	var table := FeatureTable.new()
	table.ui = ui
	var words := ""
	for r: Array in ScrewTool.rows(last(), part.solid_name, U.length):
		for x: Dictionary in r:
			words += "%s|" % x.get("text", "")
	for w: String in ["M3, length", "On the surface", "Normal clearance", "A thread in the last solid", "First solid", "Last solid"]:
		check(w in words, "the table has \"%s\": %s" % [w, words])
	check(table.screw_rows()[0] == "Screw size of the connection" and table.screw_rows()[1].size() > 5, "the screw sizes")
	table.press("lid_head", "")
	check(last()["head"] == "counterbore", "the next head")
	table.press("joint_fit", "")
	check(last()["fit"] == "coarse", "the next hole")
	table.press("joint_end", "")
	check(last()["end"] == "insert" and "insert_diameter" in FeatureTable._more_sizes(last()), "the end is an insert")
	table.press("insert", "")
	check(last()["insert"] == "short", "a short insert")
	table.press("joint_end", "")
	check(last()["end"] == "nut" and "nut_angle" in FeatureTable._more_sizes(last()), "the end is a nut")
	table.press("screw", "M4")
	check(last()["screw"] == "M4" and last()["error"] == "", "the next screw: %s" % last())
	for k: String in FeatureTable._more_sizes(last()) + FeatureTable._feature_sizes(last()):
		check(FeatureTable._size_name(last(), k) != "", "each size has a name")
	ui.exec({"cmd": "feature.edit", "feature": id, "model": true})
	await ui.ready_()
	check(part.bodies.has(id) and last()["error"] == "", "the screws are visible: %s" % last())
	table.press("joint_last", "")
	check(part.tool == "edit_body" and "last solid" in part.prompt(), "the user selects the last solid: %s" % part.prompt())
	part._take({"kind": "body", "body": b, "n": 0})
	check(last()["last"] == b, "the last solid: %s" % last())
	part.cancel()
	# A second connection from a sketch: the same screw and head
	ui.exec({"cmd": "sketch.begin", "plane": "XY", "offset": "20"})
	ui.exec({"cmd": "sketch.add", "kind": "point", "points": [[0, 0]]})
	var s := int(ui.state["active_sketch"])
	ui.exec({"cmd": "sketch.close"})
	await ui.ready_()
	part.action("screws")
	part._take({"kind": "sketch", "id": s})
	await ui.ready_()
	check(last()["type"] == "screws" and last()["error"] == "" and last()["screw"] == "M4" and last()["end"] == "nut" and not last().get("model", false), "the same screw: %s" % last())
	print("screw_tool_test: %d checks, %d failures" % [count, fails])
	quit(1 if fails else 0)
