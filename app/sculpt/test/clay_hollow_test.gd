# SPDX-License-Identifier: LGPL-2.1-or-later
## A hollow sculpture: its wall, its openings, the part file and the final part. This test calls the functions and has no hands.
## Run: godot --headless --path app -s sculpt/test/clay_hollow_test.gd
extends SceneTree

class Part:
	var bodies := {}

class Ui extends Node3D:
	signal save_needed
	var cad: Node
	var model: Node3D
	var head := Transform3D.IDENTITY
	var state := {}
	var active := 0
	var editor: Object
	func exec(c: Dictionary, _quiet := false) -> Dictionary:
		var r: Dictionary = cad.exec(c)
		if not c.has("live"):   # The same as in vr_root.gd
			sync()
		return r
	func sync() -> void:
		state = cad.get_state()
		if editor != null:
			editor.load_state(state)
	var said := ""
	var bad := false
	var answer := ""
	var buttons: Array = []
	var part := Part.new()
	var table := Node3D.new()
	func toast(t: String, b := false) -> void:
		said = t
		bad = b
	func ask(_title: String, _value: String, done: Callable) -> void:
		done.call(answer)
	func message(_title: String, _text: String, b: Array, _columns := 0) -> void:
		buttons = b
	func tick(_a: float, _b := 0.0) -> void:
		pass
	func eye() -> Vector3:
		return Vector3(0, 0, 500)
	func show_info(_at: Variant, _a: String, _b: String) -> void:
		pass

var fails := 0

func check(ok: bool, text: String) -> void:
	if not ok:
		fails += 1
		printerr("FAIL ", text)

func _initialize() -> void:
	run.call_deferred()

func wait(e: Object) -> void:
	for i in 3:
		e.node.call("wait")
	e._read()

func run() -> void:
	var ui := Ui.new()
	ui.cad = ClassDB.instantiate("VrCad")
	ui.model = Node3D.new()
	root.add_child(ui)
	ui.add_child(ui.cad)
	ui.add_child(ui.model)
	ui.add_child(ui.table)
	var e: Object = load("res://sculpt/sculpt_editor.gd").new()
	e.ui = ui
	ui.editor = e
	e._new(1.0)
	e.node.call("exec", {"cmd": "ball", "center": Vector3.ZERO, "radius": 30.0})
	e.node.call("wait")
	e._enter()
	check(not e.can("clay_hole") and e.can("clay_hollow"), "an opening needs a hollow sculpture")
	e.action("clay_hole")
	check(ui.bad and "hollow" in ui.said, "the reason: " + ui.said)
	# A wall that is too thin for the grid: the app proposes a finer grid.
	ui.answer = "1.5"
	e.action("clay_hollow")
	check(ui.buttons.size() == 2 and e.state["wall"] == 0.0, "the app proposes finer clay")
	(ui.buttons[0][1] as Callable).call()
	wait(e)
	check(is_equal_approx(e.state["wall"], 1.5) and e.state["step"] < 0.75, "finer clay with the wall: %s, %s" % [e.state["wall"], e.state["step"]])
	check(e.tool == "clay_inside", "the view of the wall")
	for i in 400:
		e._look_inside(null, false, Transform3D.IDENTITY)
		await process_frame
		e._read()
		if e._sees_inside():
			break
		OS.delay_msec(5)
	check(e._sees_inside() and e._cut_at.is_equal_approx(Vector4(0, 0, 1, -e.bounds().get_center().z)), "the cut is near the user: %s" % e._cut_at)
	check("Resin stays inside" in ui.said and "Resin stays inside" in e.prompt(), "a text about the resin: " + ui.said)
	# An opening
	ui.answer = "1"
	e.action("clay_hole")
	check(ui.bad and e._hole == 4.0, "an opening that is too small: " + ui.said)
	ui.answer = "6"
	e.action("clay_hole")
	check(e.tool == "clay_hole" and e._hole == 6.0, "diameter of the opening")
	e.node.call("exec", {"cmd": "point", "from": Vector3(0, 0, 90), "direction": Vector3(0, 0, -1)})
	wait(e)
	check(e.state["hit"] and absf(e.state["point"].z - 30.0) < 0.1 and e.state["normal"].z > 0.99, "the pointer finds the clay")
	e.node.call("exec", {"cmd": "hole", "point": e.state["point"], "direction": -e.state["normal"], "radius": 3.0})
	wait(e)
	check(e.state["holes"].size() == 1 and e._hole_at(Vector3(1, 0, 30)) == 0 and e._hole_at(Vector3(9, 0, 30)) == -1, "one opening")
	e._show_holes(e.state["holes"])
	check(e._rings.size() == 1, "a ring at the opening")
	var got := {}
	var take := func(c: String, r: Dictionary) -> void: got[c] = r
	e.node.connect("finished", take)
	var ply := OS.get_cache_dir().path_join("hollow_test_%d.ply" % OS.get_process_id())
	e.node.call("exec", {"cmd": "inside"})
	e.node.call("exec", {"cmd": "mesh"})
	e.node.call("exec", {"cmd": "write", "path": ply, "most": 2000})
	wait(e)
	check(got["inside"]["closed"] == 0 and got["inside"]["space"] and e.inside_text(got["inside"]) == "", "the resin can go out")
	check(got["write"]["ok"] and got["write"]["full"] and got["write"]["triangles"] <= 2000, "few triangles have no space for the wall")
	DirAccess.remove_absolute(ply)
	check(got["mesh"]["closed"] == 0 and not got["mesh"]["full"], "the mesh has the empty space")
	var volume := 0.0
	var p: PackedVector3Array = got["mesh"]["points"]
	var c: PackedInt32Array = got["mesh"]["corners"]
	for i in range(0, c.size(), 3):
		volume += p[c[i]].dot(p[c[i + 1]].cross(p[c[i + 2]])) / 6.0
	var want := 4.0 / 3.0 * PI * (27000.0 - pow(28.5, 3)) - PI * 9.0 * 1.5
	check(absf(volume - want) < want * 0.03, "volume of the wall: %f, not %f" % [volume, want])
	# Undo, and the part file
	e.undo()
	wait(e)
	check(e.state["holes"].is_empty(), "undo of the opening")
	e.redo()
	wait(e)
	check(e.can("clay_hole"), "redo")
	e.finish()
	check(not e.active and e._rings.is_empty() and e._inside == null, "the mode stops")
	var path := OS.get_cache_dir().path_join("hollow_test_%d.vrcad" % OS.get_process_id())
	check(ui.cad.exec({"cmd": "save", "path": path}).get("ok", false), "save")
	check(int(JSON.parse_string(FileAccess.get_file_as_string(path))["version"]) == 9, "an older app does not open this part")
	check(ui.cad.exec({"cmd": "load", "path": path}).get("ok", false), "open")
	DirAccess.remove_absolute(path)
	ui.sync()
	var id: int = ui.state["sculptures"][0]["id"]
	e.views[id]["node"].call("wait")
	check(is_equal_approx(e.views[id]["node"].call("get_state")["wall"], 1.5), "the part keeps the wall")
	# The final part
	var out: Array = []
	e.final(false, func(r: Dictionary) -> void: out.append(r))
	for i in 1000:
		if not out.is_empty():
			break
		OS.delay_msec(5)
		await process_frame
	check(out.size() == 1 and out[0].get("closed", [0]).is_empty() and out[0]["objects"].size() == 1 and e.unused_text(out[0]) == "", "the final part")
	check(e.unused_text({"unused": [], "closed": ["Cat"]}).ends_with("Cat."), "the text about the resin in a file")
	# Push "Hollow" again: the clay is full.
	e.edit(id)
	e.action("clay_hollow")
	wait(e)
	check(e.state["wall"] == 0.0 and e.state["holes"].is_empty(), "the clay is full again")
	e.finish()
	# Data that this version cannot read stays in the part.
	var data := Marshalls.raw_to_base64(PackedByteArray([1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12]))
	var odd: int = ui.cad.exec({"cmd": "sculpture.set", "data": data, "format": 3})["sculpture"]
	ui.sync()
	e.views[odd]["node"].call("wait")
	e.edit(odd)
	check(not e.active and ui.bad and "keeps its data" in ui.said, "a newer sculpture: " + ui.said)
	check(ui.cad.exec({"cmd": "sculpture.get", "sculpture": odd})["data"] == data, "the data is the same")
	print("clay_hollow_test: ", "OK" if fails == 0 else str(fails) + " failures")
	quit(1 if fails > 0 else 0)
