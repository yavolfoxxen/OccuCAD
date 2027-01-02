# SPDX-License-Identifier: LGPL-2.1-or-later
## Calls the functions of "Fill with pattern" directly, with the core. It does not simulate the headset, the hands or the controllers.
## Run: godot --headless --path app -s res://tests/fill_tool_test.gd
extends SceneTree

const PartEditor := preload("res://vr/part_editor.gd")
const Root := preload("res://vr/vr_root.gd")
const FeatureTable := preload("res://vr/feature_table.gd")
const Shell := preload("part_shell.gd")
const Choice := preload("res://vr/surface_choice.gd")

var ui: Shell
var part: PartEditor
var count := 0
var fails := 0
var box := 0
var lo := Vector3.ZERO


func _initialize() -> void:
	create_timer(120.0).timeout.connect(func() -> void:
		print("FAIL: the test did not complete in 120 seconds")
		quit(1))
	run.call_deferred()


func run() -> void:
	if not ClassDB.can_instantiate("VrCad"):
		print("FAIL: the core library is not loaded")
		quit(1)
		return
	for t: String in ["face", "sketch", "many", "change", "table", "round", "choices"]:
		ui = Shell.new()
		ui.start(root)
		part = ui.part
		box = int(ui.exec({"cmd": "feature.add", "type": "box", "op": "new", "x": "60", "y": "40", "z": "4"})["feature"])
		await ui.ready_()
		lo = PartEditor.U.v3(ui.cad.exec({"cmd": "measure", "body": box})["min"])
		await call("t_" + t)
		ui.queue_free()
	await t_number_pad()
	print("fill_tool_test: %d checks, %d failures" % [count, fails])
	quit(1 if fails > 0 else 0)


func check(ok: bool, what: String) -> void:
	count += 1
	if not ok:
		fails += 1
		print("FAIL: " + what)


func last() -> Dictionary:
	return ui.state["features"][-1]


func volume() -> float:
	return float(ui.cad.exec({"cmd": "measure", "body": box}).get("volume", 0.0))


## Points down to the top of the box.
func top() -> Variant:
	return part.pick._find(lo + Vector3(20, 20, 100), Vector3.FORWARD)


func sizes(size: String, wall: String, border: String) -> void:
	check(ui.pad.get("title") == "Size of one shape", "first the size: %s" % ui.pad.get("title"))
	ui.answer(size)
	check(ui.pad.get("title") == "Wall between the shapes", "then the wall: %s" % ui.pad.get("title"))
	ui.answer(wall)
	check(ui.pad.get("title") == "Border without shapes", "then the border: %s" % ui.pad.get("title"))
	ui.answer(border)


func t_face() -> void:
	part.action("fill_pattern")
	check(part.want() == "filled", "the tool starts with the face: %s" % part.want())
	var h: Variant = top()
	check(h != null and h["kind"] == "face", "the pointer finds the flat face: %s" % h)
	part._take(h)
	sizes("6", "2", "3")
	check(part.want() == "fill", "the last step shows the shapes: %s" % part.want())
	part.filling.calculate(part.data)
	var n: int = part.filling.count
	check(n > 15 and part.filling._lines.size() == n, "the preview has the shapes: %d" % n)
	part.preview._draw(lo + Vector3(20, 20, 100), Vector3.FORWARD, lo + Vector3(20, 20, 100))
	check("Fill with pattern" in part.prompt() and "honeycomb" in part.prompt(), "the instruction has the type: %s" % part.prompt())
	part.filling.turn(0, 1)
	part.filling.calculate(part.data)
	check(part.filling.partial and part.filling.count > n, "parts of shapes at the border: %d" % part.filling.count)
	part.filling.turn(1, 1)
	check(part.filling.shape == "round" and not part.filling.partial, "the next type: %s" % part.filling.shape)
	check(part.filling.depth(part.data) == "Through all", "without a depth, the pattern goes through all")
	check(part.filling.accept(part.data), "the pattern is possible: %s" % ui.said)
	part._finish()
	await ui.ready_()
	check(last()["type"] == "fill" and last()["error"] == "" and last().get("through", false), "the feature is complete: %s" % last())
	n = int(last()["shapes"])
	check(absf(volume() - (9600.0 - n * PI * 9.0 * 4.0)) < 1.0, "the volume is correct: %f" % volume())
	check(part.tool == "select", "the tool is complete")


func t_sketch() -> void:
	ui.exec({"cmd": "sketch.begin", "face": int(top()["n"]), "body": box})
	ui.exec({"cmd": "sketch.add", "kind": "circle", "points": [[0, 0]], "radius": "15"})
	var k := int(ui.state["active_sketch"])
	ui.exec({"cmd": "sketch.close"})
	await ui.ready_()
	part.select_sketch(k)
	part.action("fill_pattern")
	check(part.data.get("sketch", 0) == k, "the selected sketch is the area: %s" % part.data)
	sizes("4", "1", "1")
	part.next()
	check(str(ui.pad.get("title", "")).begins_with("Depth"), "the thumbstick asks for the depth: %s" % ui.pad.get("title"))
	check(ui.keypad.choice.get("value") == "cut" and ui.pad.get("value") == "2", "a new depth cuts: %s" % [ui.pad])
	ui.keypad.choice["value"] = "raised"
	ui.answer("2")
	part.next()
	check(ui.keypad.choice.get("value") == "raised" and ui.pad.get("value") == "2", "the number pad shows the height and the raised operation: %s" % [ui.pad])
	ui.answer("2")
	check(part.filling.raised(part.data) and part.filling.depth(part.data).begins_with("Height 2"), "raised shapes: %s" % part.filling.depth(part.data))
	check(part.filling.accept(part.data), "the pattern is possible: %s" % ui.said)
	part._finish()
	await ui.ready_()
	check(last()["error"] == "" and str(last().get("depth", "")) == "-2" and volume() > 9700.0, "the shapes are on the solid: %s %f" % [last(), volume()])


func t_many() -> void:
	part.action("fill_pattern")
	part._take(top())
	sizes("1.5", "0.6", "1")
	part.filling.calculate(part.data)
	check(part.filling.count > 300, "many shapes: %d" % part.filling.count)
	check(not part.filling.accept(part.data) and "more than one minute" in ui.said, "the app asks first: %s" % ui.said)
	check(part.filling.accept(part.data), "the second pull accepts")
	part.filling.turn(1, 0)
	check(not part.filling.accept(part.data), "a different pattern asks again")
	part.data["border"] = "50"
	check(not part.filling.accept(part.data) and part.filling.error.begins_with("No shape fits"), "an error stops the tool: %s" % part.filling.error)
	check(part.back() and part.tool == "select", "B stops the tool")


func pattern() -> int:
	var id := int(ui.exec({"cmd": "feature.add", "type": "fill", "body": box, "faces": [int(top()["n"])], "shape": "slot", "size": "4", "wall": "2", "border": "3", "through": true}).get("feature", 0))
	await ui.ready_()
	return id


func t_change() -> void:
	var id: int = await pattern()
	check(PartEditor.EDITS["fill"] == "edit_faces", "the face can change")
	part.change_elements(id)
	await ui.ready_()
	check(part.picks.size() == 1, "the present face is selected: %s" % [part.picks])
	part.picks.append(part.pick._find(lo + Vector3(30, -100, 2), Vector3.UP))
	check(part.picks[1]["n"] != part.picks[0]["n"], "a side of the box: %s" % [part.picks])
	ui.exec({"cmd": "feature.edit", "feature": id, "size": "1", "wall": "1", "border": "0.5"})
	part.next()
	await ui.ready_()
	check(ui.errors.is_empty() and last()["error"] == "" and int(last()["shapes"]) > 5, "the pattern is on the side: %s %s" % [ui.errors, last()])


func t_table() -> void:
	var id: int = await pattern()
	var f := last()
	check(FeatureTable._feature_sizes(f) == ["size", "border", "wall"], "sizes in the table: %s" % [FeatureTable._feature_sizes(f)])
	check(FeatureTable._more_sizes(f) == ["angle", "length"], "a slot also has a length: %s" % [FeatureTable._more_sizes(f)])
	check(FeatureTable._size_name(f, "wall") == "Wall between the shapes", "name of the wall")
	for k: String in FeatureTable._more_sizes(f):
		check(FeatureTable.MORE.has(k), "the number pad has a first value for %s" % k)
	check(not Root._uses_solid(f), "a pattern on a face has its solid")
	ui.exec({"cmd": "feature.edit", "feature": id, "depth": "1"})
	check(not last().has("through") and str(last()["depth"]) == "1", "a depth replaces \"Through all\": %s" % last())
	ui.exec({"cmd": "feature.edit", "feature": id, "through": true})
	check(not last().has("depth"), "\"Through all\" replaces the depth")


## The side of a cylinder gets a grip.
func t_round() -> void:
	var knob := int(ui.exec({"cmd": "feature.add", "type": "cylinder", "op": "new", "radius": "15", "height": "20", "at": [200, 0, 0]})["feature"])
	await ui.ready_()
	part.action("fill_pattern")
	var h: Variant = part.pick._find(Vector3(400, 0, 10), Vector3.LEFT)
	check(h != null and h["body"] == knob, "the pointer finds the round face: %s" % h)
	part._take(h)
	sizes("4", "0.5", "2")
	part.filling.turn(-1, 0)
	check(part.filling.shape == "grip", "the last type is the grip: %s" % part.filling.shape)
	part.filling.calculate(part.data)
	check(part.filling.error == "" and part.filling.count > 30, "the preview has the shapes: %d %s" % [part.filling.count, part.filling.error])
	part.data["depth"] = "-0.8"
	part._finish()
	await ui.ready_()
	check(last()["type"] == "fill" and last()["error"] == "" and int(last()["shapes"]) == part.filling.count, "the feature is complete: %s" % last())

func t_choices() -> void:
	part.action("fill_pattern")
	part._take(top())
	sizes("8", "2", "3")
	part.filling.turn(1, 0)
	part.next()
	ui.answer("1")
	check(part.filling.depth(part.data) == "Depth 1", "Cut makes a depth: %s" % part.filling.depth(part.data))
	part.next()
	ui.answer("-1")
	check(str(part.data.get("depth")) == "1" and ui.said == Choice.ERROR, "a negative depth does not change the pattern: %s" % ui.said)
	part.next()
	ui.answer("0")
	check(not part.data.has("depth"), "0 goes through all")
	part.next()
	ui.answer("1")
	part._finish()
	await ui.ready_()
	var cut := volume()
	check(last()["error"] == "" and str(last()["depth"]) == "1" and cut < 9600.0, "a positive depth with Cut cuts the solid: %s %f" % [last(), cut])

	var table := FeatureTable.new()
	table.ui = ui
	var id := int(last()["id"])
	ui._shown = id
	table.press("size", "depth")
	ui.keypad.choice["value"] = "raised"
	ui.answer("1")
	await ui.ready_()
	check(str(last()["depth"]) == "-1" and volume() > 9600.0, "Raised in the table adds shapes: %s" % last())
	table.press("op", "")
	await ui.ready_()
	check(str(last()["depth"]) == "1" and absf(volume() - cut) < 0.01, "Operation in the table makes a cut again: %s" % last())

	ui.exec({"cmd": "feature.edit", "feature": id, "through": true})
	table.press("option", "through")
	check(ui.keypad.choice.get("value") == "cut", "a depth after \"Through all\" starts with Cut")
	ui.keypad.choice["value"] = "raised"
	ui.answer("1 + 1")
	await ui.ready_()
	check(str(last().get("depth")) == "-(1 + 1)" and volume() > 9600.0, "a formula with Raised: %s" % last())

	# Older files keep the sign in the depth.
	for old: String in ["-1", "-(0.5 + 0.5)", "1 - 2", "1"]:
		ui.exec({"cmd": "feature.edit", "feature": id, "depth": old})
		await ui.ready_()
		var before := volume()
		var file := "user://fill_choice_test.vrcad"
		check(ui.exec({"cmd": "save", "path": ProjectSettings.globalize_path(file)}).get("ok", false), "the part is saved")
		check(ui.exec({"cmd": "load", "path": ProjectSettings.globalize_path(file)}).get("ok", false), "the part is loaded")
		await ui.ready_()
		check(absf(volume() - before) < 0.01, "the loaded part has the same solid for %s" % old)
		ui._shown = id
		table.press("size", "depth")
		var raised := old != "1"
		check(ui.keypad.choice.get("value") == ("raised" if raised else "cut"), "the saved pattern shows its operation for %s: %s" % [old, ui.keypad.choice])
		check(not Choice.negative(ui, str(ui.pad.get("value"))), "the number pad shows a positive size for %s: %s" % [old, ui.pad])
		check(not Choice.negative(ui, FeatureTable._size_text(last(), "depth", ui)), "the table shows a positive size for %s" % old)
		ui.answer(str(ui.pad.get("value")))
		await ui.ready_()
		check(str(last()["depth"]) == old and absf(volume() - before) < 0.01, "OK keeps the saved expression %s: %s" % [old, last()])
		DirAccess.remove_absolute(ProjectSettings.globalize_path(file))


## The real number pad and its live preview.
func t_number_pad() -> void:
	var cad := ClassDB.instantiate("VrCad") as Node
	root.add_child(cad)
	var v: Node = load("res://vr/vr_root.tscn").instantiate()
	v.simulated = true
	root.add_child(v)
	v.set_process(false)
	v.setup(cad)
	var b := int(v.exec({"cmd": "feature.add", "type": "box", "op": "new", "x": "60", "y": "40", "z": "4"})["feature"])
	for i in 1500:
		await process_frame
		if cad.calculating() == 0:
			break
	await process_frame   # The node reads the result in this frame.
	var face := 0
	for i in range(1, 7):
		if cad.exec({"cmd": "face_info", "body": b, "face": i}).get("kind") == "plane":
			face = i
			break
	var r: Dictionary = v.exec({"cmd": "feature.add", "type": "fill", "body": b, "faces": [face], "shape": "round", "size": "8", "wall": "4", "border": "3", "depth": "-1"})
	var id := int(r.get("feature", 0))
	check(id != 0, "the pattern for the number pad: %s" % [r])
	v._shown = id
	v.feature_table.press("size", "depth")
	check(not v.keypad.find("choice:raised").is_empty() and v.keypad.find("choice:raised").get("on", false), "the number pad shows Raised as selected")
	check(not v.keypad.find("choice:cut").is_empty() and v.keypad.text == "1", "the number pad shows Cut and a positive size: %s" % v.keypad.text)
	v.keypad.key("choice:cut")
	v.questions._live_update(0.1, false)
	v.questions._live_update(0.4, false)
	v.sync()
	check(str(v._feature(id).get("depth")) == "1", "the selection changes the model before OK: %s" % [v._feature(id)])
	v.keypad.key("cancel")
	check(str(v._feature(id).get("depth")) == "-1", "Cancel brings the raised shapes back: %s" % [v._feature(id)])
	v.feature_table.press("size", "depth")
	v.keypad.enter("-2", true)
	check(not v.keypad.accepts(), "the number pad refuses a negative size")
	v.keypad.enter("2", true)
	v.keypad.key("choice:cut")
	v.keypad.key("ok")
	check(str(v._feature(id).get("depth")) == "2", "OK keeps the size and the selection: %s" % [v._feature(id)])
	v.ask("Size", "1", func(_e: String) -> void: pass)
	check(v.keypad.find("choice:cut").is_empty(), "other number pads have no selection")
	v.keypad.key("cancel")
	v.queue_free()
	cad.queue_free()
