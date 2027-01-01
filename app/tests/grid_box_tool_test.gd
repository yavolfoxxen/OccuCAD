# SPDX-License-Identifier: LGPL-2.1-or-later
## Calls the functions of "Grid box" directly, with the core. It does not simulate the headset, the hands or the controllers.
## Run: godot --headless --path app -s res://tests/grid_box_tool_test.gd
extends SceneTree

const PartEditor := preload("res://vr/part_editor.gd")
const FeatureTable := preload("res://vr/feature_table.gd")
const GridBoxTool := preload("res://vr/grid_box_tool.gd")
const Shell := preload("part_shell.gd")

var ui: Shell
var part: PartEditor
var count := 0
var fails := 0


func _initialize() -> void:
	create_timer(60.0).timeout.connect(func() -> void:
		print("FAIL: the test did not complete in 60 seconds")
		quit(1))
	run.call_deferred()


func check(ok: bool, what: String) -> void:
	count += 1
	if not ok:
		fails += 1
		print("FAIL: " + what)


func last() -> Dictionary:
	return ui.state["features"][-1]


func run() -> void:
	if not ClassDB.can_instantiate("VrCad"):
		print("FAIL: the core library is not loaded")
		quit(1)
		return
	ui = Shell.new()
	ui.start(root)
	part = ui.part
	part.action("grid_box")
	check(part.want() == "at", "the tool asks for the position: %s" % part.want())
	part._take({"kind": "at", "body": 0, "top": false, "p": Vector3.ZERO})
	for w: String in ["columns", "rows", "units"]:
		check(part.want() == w, "the tool asks for %s: %s" % [w, part.want()])
		ui.answer({"columns": "2", "rows": "1", "units": "6"}[w])
	await ui.ready_()
	check(last()["type"] == "grid_box" and last()["error"] == "" and last()["columns"] == "2" and last()["units"] == "6", "the box is complete: %s" % last())
	check(absf(float(last()["outside"][0]) - 83.5) < 0.01, "the outside size: %s" % [last()["outside"]])
	check(part.bodies.size() == 1, "the box is a new solid")
	check(FeatureTable._feature_sizes(last()) == ["columns", "rows", "units", "spaces_x", "spaces_y"], "the sizes of a box: %s" % [FeatureTable._feature_sizes(last())])
	check(FeatureTable._more_sizes(last()) == ["wall", "floor", "grid", "unit"], "the other sizes of a box")
	ui.exec({"cmd": "feature.edit", "feature": last()["id"], "magnets": true}.merged(GridBoxTool.other_kind(last())))
	await ui.ready_()
	check(last()["kind"] == "plate" and last()["error"] == "" and absf(float(last()["outside"][2]) - 7.6) < 0.01, "the plate for this box: %s" % last())
	check(FeatureTable._feature_sizes(last()) == ["columns", "rows"], "the sizes of a plate: %s" % [FeatureTable._feature_sizes(last())])
	part.action("grid_box")
	part._take({"kind": "at", "body": 0, "top": false, "p": Vector3(200, 0, 0)})
	ui.keypad.extra.call()
	ui.answer("2")
	ui.answer("2")
	await ui.ready_()
	check(last()["type"] == "grid_box" and last().get("kind", "") == "plate" and part.bodies.size() == 2, "a plate needs no height: %s" % last())
	print("grid_box_tool_test: %d checks, %d failures" % [count, fails])
	quit(1 if fails > 0 else 0)
