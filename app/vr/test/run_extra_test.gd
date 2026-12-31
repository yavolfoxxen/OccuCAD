# SPDX-License-Identifier: LGPL-2.1-or-later
# Tests of the functions that help the user: repeat, variable from a measurement, section view and magnifier.
# Run: godot --headless --path app -s res://vr/test/run_extra_test.gd
# With pictures: xvfb-run godot --path app -s res://vr/test/run_extra_test.gd -- --shots <folder>
extends "run_tests.gd"

func _initialize() -> void:
	super()
	create_timer(60.0).timeout.connect(func() -> void:
		print("FAIL: the test did not complete in 60 seconds")
		quit(1))

func tests() -> Array[String]:
	return ["again", "make_variable"]

## A block of 60 x 40 x 20 mm.
func block() -> void:
	open_sketch()
	cad.exec({"cmd": "sketch.add", "kind": "rect", "points": [[-30, -20], [30, 20]]})
	ui.action("finish_sketch")
	ui.part.cancel()
	ui.part.sel.clear()
	cad.exec({"cmd": "feature.add", "type": "pad", "sketch": int(cad.get_state()["features"][0]["id"]), "length": "20", "op": "new"})
	side()

func t_again() -> void:
	push("low")
	check(ui.part.tool == "select", "A does nothing before the first tool")
	ui.action("again")
	check(ui._toast_bad, "a message comes if there is no tool to repeat")
	block()
	ui.action("cylinder")
	push("high")
	check(ui.part.tool == "select", "B stops the tool")
	aim(Vector3(0.5, 1.6, -0.6))
	push("low")
	check(ui.part.tool == "cylinder" and ui.part.step == 0, "A starts the last tool again, step %d" % ui.part.step)
	push("high")
	aim3(Vector3(0, -19.9, 20))
	pull()
	ui.action("fillet")
	type("3")
	aim3(Vector3(0, -19.9, 20))
	pull()
	push("low")
	check(ui.part.want() == "radius" and ui.keypad.visible, "the repeated tool uses the selection: " + ui.part.want())
	ui.keypad.cancel()
	frames()
	ui.voice_command("again", "again", "", "")
	check(ui.part.tool == "fillet", "the word \"again\"")
	push("high")
	open_sketch()
	ui.sketch.action("select")
	frames()
	ui.sketch.action("circle")
	stick(Vector2(1, 0))
	push("high")
	check(ui.sketch.tool == "select", "B stops the sketch tool")
	aim2(Vector2(0, 0))
	push("low")
	check(ui.sketch.tool == "select", "A stays snap in a sketch")
	push("click")
	check(ui.sketch.tool == "circle3" and ui.sketch.placed.is_empty(), "thumbstick push starts the last sketch tool: " + ui.sketch.tool)
	ui.action("finish_sketch")
	check(ui._last["part"] == "fillet", "the part and the sketch keep different tools")
	for w: String in ["again", "do it again"]:
		check(Actions.phrases(true).get(w) == "again" and Actions.phrases(false).get(w) == "again", "phrase " + w)
	check(Actions.phrases(false)["repeat"] == "linear3d", "\"repeat\" is still the line pattern")

func t_make_variable() -> void:
	ui.action("make_variable")
	check(ui._toast_bad and not ui.keypad.visible, "nothing is selected")
	block()
	aim3(Vector3(0, -19.9, 20))
	pull()
	check(ui.part.suggestions().has("make_variable"), "a measurement gives the button")
	check(ui.part.measured() == ["length", 60.0], "length of an edge: %s" % [ui.part.measured()])
	frames(2)
	await shot("make_variable")
	press_item(ui.hand_panel, "make_variable")
	check(ui.keypad.visible and ui.keypad.name_mode and ui.keypad.text == "length_1", "the name is ready: " + ui.keypad.text)
	ui.keypad.key("ok")
	frames()
	check(last("var.set").get("name") == "length_1" and last("var.set").get("expr") == "60", "variable: %s" % [last("var.set")])
	ui.part.sel.clear()   # The new variable can remove the selection.
	aim3(Vector3(0, -19.9, 20))
	pull()
	aim3(Vector3(0, 0, 20))
	pull()
	check(ui.part.measured() == ["distance", 20.0], "distance between two elements: %s" % [ui.part.measured()])
	ui.action("make_variable")
	var n: int = cad.get_state()["variables"].size()
	type("length_1")
	check(ui.keypad.visible and ui._toast_bad and cad.get_state()["variables"].size() == n, "a used name does not change the variable")
	type("gap")
	check(last("var.set").get("name") == "gap" and last("var.set").get("expr") == "20", "second variable")
	push("low", ui.left)
	check(cad.get_state()["variables"].size() == n, "undo removes the variable")
