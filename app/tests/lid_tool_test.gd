# SPDX-License-Identifier: LGPL-2.1-or-later
## Calls the functions for a lid with screws directly, with the core. It does not simulate the headset, the hands or the controllers.
## Run: godot --headless --path app -s res://tests/lid_tool_test.gd
extends SceneTree

const LidTool := preload("res://vr/lid_tool.gd")
const Pins := preload("res://vr/pins.gd")
const KINDS := ["edge", "snap", "screws", "clips"]


## The parts of the interface that the tool for the places uses
class Shell extends Node3D:
	var cad: Node
	var state := {}
	var said := ""

	func exec(c: Dictionary) -> Dictionary:
		var r: Dictionary = cad.exec(c)
		state = cad.get_state()
		return r

	func toast(t: String, _bad: bool = false) -> void:
		said = t

	func tick(_power: float) -> void:
		pass

	func _feature(id: int) -> Dictionary:
		for f: Dictionary in state.get("features", []):
			if int(f["id"]) == id:
				return f
		return {}


## Lines are not drawn here.
class Lines extends RefCounted:
	var paths: Array = []
	func quad3(_a: Vector3, _b: Vector3, _c: Vector3, _d: Vector3, _col: Color) -> void:
		pass
	func path3(l: PackedVector3Array, _w: float, _col: Color) -> void:
		paths.append(l)


var ui := Shell.new()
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


## Waits for the solids, and gives the feature of the lid.
func lid(id: int) -> Dictionary:
	var start := Time.get_ticks_msec()
	while ui.cad.calculating() > 0.0 and Time.get_ticks_msec() - start < 20000:
		await process_frame
	await process_frame
	ui.state = ui.cad.get_state()
	return ui._feature(id)


func push(id: int, row: String) -> Dictionary:
	var c: Dictionary = {"cmd": "feature.edit", "feature": id}.merged(LidTool.next(ui._feature(id), row, KINDS))
	check(ui.exec(c).get("ok", false), "the core accepts " + str(c))
	return await lid(id)


func run() -> void:
	if not ClassDB.can_instantiate("VrCad"):
		print("FAIL: the core library is not loaded")
		quit(1)
		return
	ui.cad = ClassDB.instantiate("VrCad")
	ui.add_child(ui.cad)
	root.add_child(ui)
	var box := int(ui.exec({"cmd": "feature.add", "type": "box", "x": "60", "y": "40", "z": "20", "op": "new"})["feature"])
	await lid(box)
	var top := 0
	for i in range(1, 7):
		var n: Variant = ui.cad.exec({"cmd": "face_info", "body": box, "face": i}).get("normal")
		if n != null and float(n[2]) > 0.9:
			top = i
	var r: Dictionary = ui.exec({"cmd": "feature.add", "type": "lid", "plane_body": box, "plane_face": top})
	check(r.get("ok", false), "the lid: " + str(r))
	var id := int(r.get("feature", 0))
	var f := await lid(id)
	check(LidTool.rows(f).is_empty(), "a lid with an edge has no rows for screws")
	f = await push(id, "lid_kind")
	check(f["kind"] == "snap" and LidTool.rows(f).is_empty(), "the type after an edge is a snap")
	f = await push(id, "lid_kind")
	check(f["kind"] == "screws" and str(f.get("error", "")) == "", "the type after a snap is screws: " + str(f.get("error", "")))
	check(LidTool.rows(f).map(func(l: Array) -> String: return l[1]["text"]) == ["M3", "For a thread", "On the lid", "Automatic: 4"], "the rows: " + str(LidTool.rows(f)))
	for l: Array in LidTool.rows(f) + LidTool.screws(ui.cad.exec({"cmd": "screw_sizes"})["sizes"], str):
		check(is_equal_approx(l.reduce(func(a: float, c: Dictionary) -> float: return a + float(c["w"]), 0.0), 1.0), "a row uses the full width")
	for fit: String in ["insert", "nut", "thread"]:
		f = await push(id, "lid_fit")
		check(f.get("post_fit", "thread") == fit and str(f.get("error", "")) == "" and float(f["usual"]["post"]) > 5.0, "the holes: " + fit)
	for head: String in ["counterbore", "countersink", "none"]:
		f = await push(id, "lid_head")
		check(f.get("head", "none") == head and float(f["usual"]["post_depth"]) == 9.0, "the head: " + head)

	# The places
	var pins := Pins.new()
	pins.setup(ui)
	pins.read(id, [1])
	check(pins.places.size() == 4 and not pins.face.is_empty(), "the tool finds the four screws")
	var z := Vector3(0, 0, -1)
	var at: Vector3 = pins.frame * Vector3(pins.places[0].x, pins.places[0].y, 0.0)
	var h: Variant = pins.find(id, at + Vector3(0, 0, 100), z)
	check(h != null and h["n"] == 0, "the ray finds the first screw")
	check(pins.find(id, Vector3(500, 0, 100), z) == null, "there is no place out of the opening")
	pins.flip(id, h)
	f = await lid(id)
	check(f["places"].size() == 3 and int(f["screws"]) == 3 and LidTool.rows(f)[3][1]["text"] == "Selected: 3", "the trigger removes a screw")
	var middle: Vector3 = pins.frame * Vector3.ZERO
	pins.read(id, [2])
	h = pins.find(id, pins.frame.origin + Vector3(0, 0, 100), z)
	check(h != null and h["n"] == -1 and (h["p"] as Vector3).distance_to(middle) < 0.01, "there is a place in the middle")
	pins.flip(id, h)
	f = await lid(id)
	check(f["places"].size() == 4 and str(f.get("error", "")) == "", "the trigger sets a screw: " + str(f.get("error", "")))
	pins.read(id, [3])
	var lines := Lines.new()
	pins.draw(id, lines, 0.001, h)
	check(lines.paths.size() == 5 and absf((lines.paths[0][0] as Vector3).distance_to(lines.paths[0][12]) - float(f["usual"]["post"])) < 0.01, "the circles have the size of the posts")
	pins.set_places(id, [pins.places[0]])
	await lid(id)
	pins.read(id, [4])
	pins.flip(id, {"n": 0})
	check(ui.said.begins_with("One screw is necessary"), "the last screw stays")
	pins.set_places(id, [Vector2.ZERO, Vector2(1, 0)])   # Too near to each other. The user can correct it.
	f = await lid(id)
	pins.read(id, [5])
	check(str(f.get("error", "")).begins_with("Two screws are too near") and not pins.face.is_empty() and pins.places.size() == 2, "the places stay after an error")
	f = await push(id, "lid_kind")
	check(f["kind"] == "clips" and not f.has("screw") and str(f.get("error", "")) == "", "the type after screws is clips: " + str(f.get("error", "")))
	check(LidTool.rows(f).map(func(l: Array) -> String: return l[1]["text"]) == ["Through the wall", "Automatic: 2", "1.5 % when the lid closes"], "the rows of the clips: " + str(LidTool.rows(f)))
	check(LidTool.more_sizes(f) == ["clip_length"] and LidTool.places_button(f) == "Set or remove clips", "the sizes and the button of the clips")
	f = await push(id, "lid_open")
	check(f.get("clip_hidden", false) and LidTool.rows(f)[0][1]["text"] == "Hidden in the wall", "the openings are hidden")
	pins.read(id, [6])
	check(pins.item(id) == "clip" and pins.places.size() == 2, "the tool finds the two clips")
	h = pins.find(id, pins.frame * Vector3(27, 4, 100), z)
	pins.flip(id, h)
	f = await lid(id)
	pins.read(id, [7])
	check(str(f.get("error", "")) == "" and pins.places.size() == 3 and pins.places[2].is_equal_approx(Vector2(28, 4)), "the new clip goes to the wall: " + str(pins.places))
	pins.set_places(id, [pins.places[2]])
	await lid(id)
	pins.read(id, [8])
	pins.flip(id, {"n": 0})
	check(ui.said.begins_with("One clip is necessary"), "the last clip stays")
	f = await push(id, "lid_kind")
	check(not f.has("kind") and not f.has("clip_width") and not f.has("screw") and str(f.get("error", "")) == "", "the type after clips is an edge")
	print("lid_tool_test: %d checks, %d failures" % [count, fails])
	quit(1 if fails > 0 else 0)
