# SPDX-License-Identifier: LGPL-2.1-or-later
## Calls the functions of "Printed hinge" directly, with the core. It does not simulate the headset, the hands or the controllers.
## Run: godot --headless --path app -s res://tests/hinge_tool_test.gd
extends SceneTree

const PartEditor := preload("res://vr/part_editor.gd")
const FeatureTable := preload("res://vr/feature_table.gd")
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


func edge(y: float, z: float, body: int) -> int:
	for n in range(1, 40):
		var r: Dictionary = ui.cad.exec({"cmd": "edge_info", "body": body, "edge": n})
		if r.has("middle") and absf(r["middle"][1] - y) < 0.01 and absf(r["middle"][2] - z) < 0.01 and absf(r["middle"][0]) < 0.01:
			return n
	return 0


func run() -> void:
	if not ClassDB.can_instantiate("VrCad"):
		print("FAIL: the core library is not loaded")
		quit(1)
		return
	ui = Shell.new()
	ui.start(root)
	part = ui.part
	var box := int(ui.exec({"cmd": "feature.add", "type": "box", "op": "new", "x": "60", "y": "40", "z": "20"})["feature"])
	await ui.ready_()
	check(not part.offers.can("printed_hinge"), "one solid cannot get a hinge")
	var lid := int(ui.exec({"cmd": "feature.add", "type": "split", "body": box, "plane": "XY", "distance": "15"})["feature"])
	await ui.ready_()
	check(part.offers.can("printed_hinge"), "two solids can get a hinge")
	part.action("printed_hinge")
	check(part.want() == "hinge_edge", "the tool asks for an edge: %s" % part.want())
	var h: Variant = part.pick._find(Vector3(0, 300, 14.9), Vector3.DOWN)
	check(h != null and h["kind"] == "edge", "the pointer finds the edge: %s" % h)
	part._take({"kind": "edge", "body": box, "n": edge(20, 15, box), "p": Vector3(0, 20, 15)})
	await ui.ready_()
	check(last()["type"] == "hinge" and last()["error"] == "" and int(last()["body2"]) in [box, lid], "the hinge is complete: %s" % last())
	check(int(last().get("parts", 0)) == 5, "the state has the number of parts: %s" % last())
	check(FeatureTable._more_sizes(last()) == ["border", "count"], "the table has the other sizes")
	check(not part.changing() and part.tool == "select", "the tool is complete")
	var id := int(last()["id"])
	part.change_elements(id, "edit_edges")
	await ui.ready_()
	part.picks.assign([{"kind": "edge", "body": box, "n": edge(-20, 15, box), "p": Vector3(0, -20, 15)}])
	part.next()
	await ui.ready_()
	check(last()["error"] == "", "the hinge moves to a different edge: %s" % last())
	print("hinge_tool_test: %d checks, %d failures" % [count, fails])
	quit(1 if fails > 0 else 0)
