# SPDX-License-Identifier: LGPL-2.1-or-later
## Examines the controller models and the texts of the buttons. It calls the functions directly with fixed values.
## It does not simulate the headset, the hands or the controllers.
## Run: godot --headless --path app -s res://tests/controller_labels_test.gd
extends SceneTree

const Labels := preload("res://vr/hand_labels.gd")
const Model := preload("res://vr/controller_model.gd")
const Hand := preload("res://vr/hand.gd")

var count := 0
var fails := 0

func check(ok: bool, what: String) -> void:
	count += 1
	if not ok:
		fails += 1
		print("FAIL: ", what)

func _initialize() -> void:
	run.call_deferred()

func run() -> void:
	models()
	times()
	await texts()
	print("controller_labels_test: %d checks, %d failures" % [count, fails])
	quit(1 if fails > 0 else 0)

func models() -> void:
	var at := []
	for left: bool in [true, false]:
		var m := Model.new()
		root.add_child(m)
		m.setup(left)
		for b: String in Labels.BUTTONS:
			check(m.at(b).length() > 0.005 and m.at(b).length() < 0.07, "%s is on the controller: %s" % [b, m.at(b)])
		check(m.at("trigger").y < m.at("low").y and m.at("stick").z < m.at("grip").z, "the trigger is below the buttons, and the grip is behind the thumbstick")
		at.append(Labels.BUTTONS.map(m.at))
		m.mark(["low"])
		check(m._meshes["low"].material_override == Model._marked and m._meshes["trigger"].material_override == Model._usual, "only one button has the color")
		var h := Hand.new()
		m.move(h)
		var before: Transform3D = m._ends[m._names["trigger"]][0].transform
		h.trigger = 1.0
		m.move(h)
		check(not before.is_equal_approx(m._ends[m._names["trigger"]][0].transform), "the trigger moves")
		m.free()
	for i in Labels.BUTTONS.size():
		check(((at[0][i] as Vector3) * Vector3(-1, 1, 1)).distance_to(at[1][i]) < 0.002, "the two controllers are mirrored: %s %s" % [at[0][i], at[1][i]])

func times() -> void:
	var s: Variant = Labels.Texts.new()
	check(Labels.shown(s, {"low": false}, true, false, 0.1).is_empty(), "a quick touch shows no text")
	check(Labels.shown(s, {"low": false}, true, false, 0.2) == ["low"], "a finger on a button shows its text")
	check(Labels.shown(s, {"low": false}, false, false, 0.1).is_empty(), "no text if the user does not see the controller")
	check(Labels.shown(s, {"low": false}, true, false, 5.0).is_empty(), "the text goes away")
	Labels.shown(s, {}, true, false, 0.1)
	check(Labels.shown(s, {"low": false}, true, false, 0.3) == ["low"], "a new touch shows the text again")
	check(Labels.shown(s, {"low": true}, true, false, 0.1).is_empty() and Labels.shown(s, {"low": false}, true, false, 1.0).is_empty(), "no text after a push")
	check(Labels.shown(s, {"low": false}, true, true, 0.6) == ["low", "grip", "menu"], "a direct look also shows the grip and the menu button")
	s = Labels.Texts.new()
	check(Labels.shown(s, {}, true, true, 0.6) == Labels.BUTTONS, "a direct look without a finger shows all buttons")
	var h := Hand.new()
	h.on_trigger = true
	h.trigger = 0.05
	h.low = true
	check(h.touched() == {"trigger": false, "low": true}, "the touched buttons: %s" % h.touched())

func lines(v: Node, what: String) -> Dictionary:
	var out := {}
	for main: bool in [true, false]:
		var l: PackedStringArray = v.hand_labels.main_lines() if main else v.hand_labels.off_lines()
		var t: Dictionary = Labels.by_button(l, v.hand_labels._names(v.main if main else v.off))
		check("\n".join(t.values()).count("\n") + 1 == l.size(), "%s: each line has a button: %s" % [what, l])
		if main:
			out = t
	return out

func texts() -> void:
	var cad := ClassDB.instantiate("VrCad") as Node
	root.add_child(cad)
	var v: Node = load("res://vr/vr_root.tscn").instantiate()
	v.simulated = true   # Do not read the controllers.
	root.add_child(v)
	v.set_process(false)
	v.setup(cad)
	v.exec({"cmd": "feature.add", "type": "box", "x": "40", "y": "30", "z": "20", "at": [20, 15, 0], "op": "new"})
	for i in 200:
		await process_frame
		if cad.calculating() == 0:
			break
	await process_frame
	check(lines(v, "part")["trigger"] == "Trigger: select", "the trigger in the part")
	for t: String in v.part.STEPS:
		v.part.action(t)
		for i in maxi(1, (v.part.STEPS[t] as Array).size()):
			v.part.step = i
			lines(v, "%s %d" % [t, i])
		v.part.cancel()
		v.keypad.close()
	v.exec({"cmd": "sketch.begin", "plane": "XY"})
	check(v.active != 0, "a sketch is open")
	for t: String in v.sketch.DRAW.keys() + ["select", "trim", "picture_sizes", "picture_part", "picture_edges", "fit_scan"]:
		v.sketch.tool = t
		lines(v, t)
	v.main.low = true
	check(lines(v, "snap")["stick"].contains("next point"), "the thumbstick during the snap")
	v.main.low = false
	v.sketch.tool = "select"
	v.exec({"cmd": "sketch.close"})
	v.hand_labels.over = v.table
	check(lines(v, "panel")["trigger"] == "Trigger: push the button", "the trigger on a panel")
	v.hand_labels.over = null
	v.mesh.start(v.MeshEditor.SHAPES.values()[0], 20.0)
	lines(v, "mesh")
	v.mesh.finish()
	for m: Object in [v.joint, v.plate, v.apart]:
		m.active = true
		check(lines(v, m.NAME)["trigger"] == "Trigger, hold: move a solid", "the trigger in the mode " + m.NAME)
		m.active = false
	v._swap()
	check(lines(v, "left hand")["high"].begins_with("Y: go back"), "the letters of the left controller")
