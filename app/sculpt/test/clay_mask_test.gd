# SPDX-License-Identifier: LGPL-2.1-or-later
## The mask and the stamps: the functions of the sculpt mode and the part file. This test calls the functions and has no hands.
## Run: godot --headless --path app -s sculpt/test/clay_mask_test.gd
extends SceneTree

class Part:
	var bodies := {}
	func solid_name(_b: int) -> String:
		return "Letter"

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

func volume(e: Object) -> float:
	var got := {}
	var take := func(c: String, r: Dictionary) -> void: got[c] = r
	e.node.connect("finished", take)
	e.node.call("exec", {"cmd": "mesh"})
	wait(e)
	e.node.disconnect("finished", take)
	var v := 0.0
	var p: PackedVector3Array = got["mesh"]["points"]
	var c: PackedInt32Array = got["mesh"]["corners"]
	for i in range(0, c.size(), 3):
		v += p[c[i]].dot(p[c[i + 1]].cross(p[c[i + 2]])) / 6.0
	return v

func stroke(e: Object, tool: String, at: Vector3, r: float) -> void:
	e.node.call("exec", {"cmd": "stroke.begin", "tool": tool})
	for i in 10:
		e.node.call("exec", {"cmd": "stroke.move", "pose": Transform3D(Basis.IDENTITY, at), "radius": r, "strength": 0.05})
	e.node.call("exec", {"cmd": "stroke.end"})
	wait(e)

func run() -> void:
	var ui := Ui.new()
	ui.cad = ClassDB.instantiate("VrCad")
	ui.model = Node3D.new()
	root.add_child(ui)
	ui.add_child(ui.cad)
	ui.add_child(ui.model)
	ui.add_child(ui.table)
	var box := BoxMesh.new()
	box.size = Vector3(4, 8, 2)
	ui.part.bodies[7] = {"mesh": box, "solid": true, "full": true}
	var e: Object = load("res://sculpt/sculpt_editor.gd").new()
	e.stamps_path = OS.get_cache_dir().path_join("stamps_test_%d.dat" % OS.get_process_id())
	e.ui = ui
	ui.editor = e
	e._new(1.0)
	e.node.call("exec", {"cmd": "ball", "center": Vector3.ZERO, "radius": 30.0})
	e.node.call("wait")
	e._enter()
	var ball := volume(e)
	# The mask
	e.action("clay_mask_grow")
	check(ui.bad and "Mask" in ui.said, "grow without a mask: " + ui.said)
	e.action("clay_mask")
	check(e.tool == "clay_mask" and "protect" in e.prompt(), "the tool Mask: " + e.prompt())
	stroke(e, "mask", Vector3(0, 0, 30), 16.0)
	check(e.state["mask"] and e.can("clay_mask_grow"), "the clay has a mask")
	stroke(e, "inflate", Vector3(0, 0, 30), 8.0)
	check(absf(volume(e) - ball) < 0.5, "the protected area does not change: %f, %f" % [volume(e), ball])
	e.action("clay_mask_grow")
	e.action("clay_mask_invert")
	wait(e)
	stroke(e, "inflate", Vector3(0, 0, 30), 8.0)
	check(volume(e) > ball + 50.0, "the area is free after Invert mask")
	e.undo()
	e.undo()
	e.undo()
	wait(e)
	# Stamps
	e.action("clay_tip")
	check(ui.buttons.size() == 8, "three shapes, four basic shapes and a new stamp")
	(ui.buttons[7][1] as Callable).call()
	check(e.tip == e.STAMP and e.stamps.size() == 1 and "stamp" in e.prompt(), "the only solid is the stamp: " + e.prompt())
	e.put_stamp(Transform3D(Basis.from_scale(Vector3.ONE * 8.0), Vector3(0, 0, 30)))
	wait(e)
	check(absf(volume(e) - ball) < 0.5, "a stamp obeys the mask")
	e.action("clay_mask_clear")
	wait(e)
	check(not e.state["mask"], "no mask")
	e.put_stamp(Transform3D(Basis.from_scale(Vector3.ONE * 8.0), Vector3(0, 0, 60)))
	wait(e)
	check(absf(volume(e) - ball - 450.0) < 65.0,   # 8 x 16 x 4 mm. The grid of 1 mm makes its edges round.
		 "the size of a stamp: %f" % (volume(e) - ball))
	e.undo()
	e.reverse = true
	e.put_stamp(Transform3D(Basis.from_scale(Vector3.ONE * 8.0), Vector3(0, 0, 25)))
	wait(e)
	check(volume(e) < ball - 400.0, "a stamp removes clay")
	e.undo()
	e.reverse = false
	e.mirror = true
	e.put_stamp(Transform3D(Basis.from_scale(Vector3.ONE * 8.0), Vector3(50, 0, 0)))
	wait(e)
	check(absf(volume(e) - ball - 900.0) < 130.0 and e.state["box"].position.x < -50.0, "a stamp on the two sides: %f" % (volume(e) - ball))
	e.undo()
	wait(e)
	check(absf(volume(e) - ball) < 0.5, "the two sides are one step")
	# The stamp follows the surface, or the hand.
	e.node.call("exec", {"cmd": "point", "from": Vector3(0, 90, 0), "direction": Vector3(0, -1, 0)})
	wait(e)
	var t: Transform3D = e._stamp_pose(Transform3D(Basis.IDENTITY, Vector3(5, 5, 5)), 3.0)
	check(t.origin.distance_to(Vector3(0, 30, 0)) < 0.1 and t.basis.z.normalized().y > 0.99 and is_equal_approx(t.basis.x.length(), 3.0) and t.basis.determinant() > 0.0, "direction of the surface: %s" % t)
	e.action("clay_tip")
	check(ui.buttons.size() == 10 and "Letter" in ui.buttons[7][0], "the stamp is in the list")
	(ui.buttons[9][1] as Callable).call()
	t = e._stamp_pose(Transform3D(Basis.IDENTITY, Vector3(5, 5, 5)), 3.0)
	check(t.origin == Vector3(5, 5, 5) and t.basis.is_equal_approx(Basis.from_scale(Vector3.ONE * 3.0)), "direction of the hand")
	for i in 7:
		e.add_stamp(box.get_faces(), "Shape %d" % i)
	check(e.stamps.size() == 5 and e.stamps[0]["name"] == "Shape 6", "the last five stamps")
	# The end of a movement of all clay
	for way in 3:
		e.tool = "clay_place"
		e._hold = Transform3D.IDENTITY
		e.node.transform = Transform3D(Basis.IDENTITY, Vector3(40, 0, 0))
		if way == 0:
			check(e.stop_pull(), "B stops the movement")
		elif way == 1:
			e.action("clay_add")
		else:
			e.redo()
		check(e._hold == null and e.node.transform == Transform3D.IDENTITY, "the clay goes back, way %d" % way)
	check(not e.stop_pull(), "there is no movement")
	wait(e)
	var f: Object = load("res://sculpt/sculpt_editor.gd").new()
	f.stamps_path = e.stamps_path
	f._read_stamps()
	check(f.stamps.size() == 5 and f.stamps[4]["name"] == "Shape 2" and f.stamps[0]["faces"] == e.stamps[0]["faces"], "the stamps are there after a new start")
	DirAccess.remove_absolute(e.stamps_path)
	# A solid that protects its area, and the part file
	e._use_solid(7, "clay_solid")
	(ui.buttons[0][1] as Callable).call()
	wait(e)
	check(not e.state["mask"], "a solid in the middle of the clay has no surface to protect")
	e.node.call("exec", {"cmd": "solid", "faces": Transform3D(Basis.IDENTITY, Vector3(0, 0, 30)) * box.get_faces(), "protect": true})
	wait(e)
	check(e.state["mask"], "the solid protects its area")
	e.finish()
	var path := OS.get_cache_dir().path_join("mask_test_%d.vrcad" % OS.get_process_id())
	ui.cad.exec({"cmd": "save", "path": path})
	check(int(JSON.parse_string(FileAccess.get_file_as_string(path))["version"]) == 9, "an older app does not open this part")
	ui.cad.exec({"cmd": "load", "path": path})
	DirAccess.remove_absolute(path)
	ui.sync()
	var id: int = ui.state["sculptures"][0]["id"]
	e.views[id]["node"].call("wait")
	check(e.views[id]["node"].call("get_state")["mask"], "the part keeps the mask")
	print("clay_mask_test: ", "OK" if fails == 0 else str(fails) + " failures")
	quit(1 if fails > 0 else 0)
