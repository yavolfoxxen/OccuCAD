# SPDX-License-Identifier: LGPL-2.1-or-later
## Calls the functions of "Wrap" directly, with the core. It does not simulate the headset, the hands or the controllers.
## Run: godot --headless --path app -s res://tests/wrap_tool_test.gd
extends SceneTree

const PartEditor := preload("res://vr/part_editor.gd")
const WrapTool := preload("res://vr/wrap_tool.gd")
const Shell := preload("part_shell.gd")
const FeatureTable := preload("res://vr/feature_table.gd")

var ui: Shell
var part: PartEditor
var count := 0
var fails := 0
var knob := 0


func _initialize() -> void:
	create_timer(60.0).timeout.connect(func() -> void:
		print("FAIL: the test did not complete in 60 seconds")
		quit(1))
	run.call_deferred()


func run() -> void:
	if not ClassDB.can_instantiate("VrCad"):
		print("FAIL: the core library is not loaded")
		quit(1)
		return
	check(WrapTool.height(" 2 ") == {"height": "2", "op": "add"}, "a height")
	check(WrapTool.height("0.5", "cut") == {"height": "0.5", "op": "cut"}, "a depth")
	check(WrapTool.height("a + 1", "cut") == {"height": "a + 1", "op": "cut"}, "a depth with a formula")
	for t: String in ["touching", "beside"]:
		ui = Shell.new()
		ui.start(root)
		part = ui.part
		knob = int(ui.exec({"cmd": "feature.add", "type": "cylinder", "op": "new", "radius": "20", "height": "30"})["feature"])
		await ui.ready_()
		await call("t_" + t)
		ui.queue_free()
	print("wrap_tool_test: %d checks, %d failures" % [count, fails])
	quit(1 if fails > 0 else 0)


func check(ok: bool, what: String) -> void:
	count += 1
	if not ok:
		fails += 1
		print("FAIL: " + what)


func last() -> Dictionary:
	return ui.state["features"][-1]


## The volume that the shape of 10 x 6 mm adds or removes, if its other radius is r.
func volume_is(r: float, what: String) -> void:
	var v := float(ui.cad.exec({"cmd": "measure", "body": knob}).get("volume", 0.0))
	check(absf(v - (PI * 400.0 * 30.0 + 60.0 / 20.0 * (r * r - 400.0) / 2.0)) < 0.5, "%s: the volume is %f" % [what, v])


## The element below the pointer: the side of the cylinder, or its top
func side() -> Variant:
	return part.pick._find(Vector3(200, 0, 15), Vector3.LEFT)


func sketch(plane: Dictionary) -> int:
	ui.exec({"cmd": "sketch.begin"}.merged(plane))
	ui.exec({"cmd": "sketch.add", "kind": "rect", "points": [[-5, -3], [5, 3]]})
	var k := int(ui.state["active_sketch"])
	ui.exec({"cmd": "sketch.close"})
	return k


## A sketch on the round face: the tool does not ask for the face.
func t_touching() -> void:
	check(not part.can("wrap"), "without a sketch, the tool is not available")
	var n := 0
	for i in range(1, 4):
		if ui.cad.exec({"cmd": "face_info", "body": knob, "face": i}).get("kind") == "cylinder":
			n = i
	var k := sketch({"body": knob, "face": n, "angle": "0"})
	await ui.ready_()
	part.select_sketch(k)
	check(part.offers.suggestions()[0] == "wrap", "the hand panel has the tool first: %s" % [part.offers.suggestions()])
	part.action("wrap")
	check(ui.pad.get("title") == "Height" and ui.keypad.choice.get("value") == "raised", "only the height is necessary, and the shape is raised: %s" % ui.pad.get("title"))
	ui.keypad.choice["value"] = "cut"
	ui.answer("1.5")
	await ui.ready_()
	check(last()["type"] == "wrap" and last()["error"] == "" and last()["op"] == "cut", "the feature is complete: %s" % last())
	volume_is(18.5, "cut")
	var table := FeatureTable.new()
	table.ui = ui
	ui._shown = int(last()["id"])
	table.press("size", "height")
	check(ui.keypad.choice.get("value") == "cut" and ui.pad.get("value") == "1.5", "the table shows the cut: %s" % [ui.pad])
	ui.keypad.choice["value"] = "raised"
	ui.answer("1.5")
	await ui.ready_()
	check(last()["error"] == "" and last().get("op", "add") == "add", "the table changes the cut to a raised shape: %s" % last())
	volume_is(21.5, "raised")


## A sketch on a plane beside the cylinder: the user selects the round face. Then the user changes it.
func t_beside() -> void:
	var k := sketch({"plane": "YZ", "offset": "30"})
	await ui.ready_()
	part.action("wrap")
	check(part.want() == "sketch", "first the sketch: %s" % part.want())
	part._take({"kind": "sketch", "id": k})
	check(part.want() == "wrapped", "then the face: %s" % part.want())
	check(part.pick._find(Vector3(5, 5, 200), Vector3.FORWARD) == null, "the flat top is not possible")
	part._take(part.pick._find(Vector3(0, 200, 15), Vector3.DOWN))
	ui.answer("1")
	await ui.ready_()
	check(last()["type"] == "wrap" and last()["error"] == "", "the feature is complete: %s" % last())
	check(part.can("wrap"), "the tool is available again")
