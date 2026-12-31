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
	return ["again", "make_variable", "section", "magnifier", "files", "fits", "views", "history", "pad_variable"]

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

func t_section() -> void:
	ui.action("section")
	check(not ui.section.on and ui._toast_bad, "a section needs a solid")
	block()
	aim3(Vector3(0, -20, 10))
	check(ui.part.hover != null, "the front face is below the pointer")
	ui.action("section")
	frames(2)
	check(ui.section.moving and ui.section.normal.is_equal_approx(Vector3(0, -1, 0)), "the section starts across the view: %s" % ui.section.normal)
	check(ui.section.hides(Vector3(0, -10, 10)) and not ui.section.hides(Vector3(0, 10, 10)), "the near half is hidden")
	await shot("section")
	var a: Vector3 = ui.section.at
	ui.left.grip.origin += ui.model.global_basis.y.normalized() * -0.03
	frames()
	check(absf(ui.section.at.y - a.y + 10.0) < 0.01, "3 cm of the hand is 10 mm in a view of 3 to 1: %s" % ui.section.at)
	ui.left.grip.basis = Basis(Vector3.UP, deg_to_rad(5))
	frames()
	check(ui.section.normal.is_equal_approx(Vector3(0, -1, 0)), "a small turn stays on the axis")
	ui.left.grip.basis = Basis(Vector3.UP, deg_to_rad(30))
	frames()
	check(absf(rad_to_deg(ui.section.normal.angle_to(Vector3(0, -1, 0))) - 30.0) < 0.1, "a large turn turns the plane")
	await shot("section_turn")
	ui.left.grip.basis = Basis.IDENTITY
	frames()
	aim3(Vector3(0, 0, 20))
	pull()
	check(ui.section.on and not ui.section.moving and ui.part.sel.is_empty(), "the trigger stops the plane and selects nothing")
	var p: Vector3 = ui.section.at
	ui.left.grip.origin += Vector3(0.1, 0, 0)
	frames()
	check(ui.section.at == p, "the plane stays")
	aim3(Vector3(0, 15, 20))
	check(ui.part.hover != null and ui.part.hover["kind"] == "face", "a face that is visible: %s" % [ui.part.hover])
	aim3(Vector3(0, -15, 20))
	check(ui.part.hover == null or not ui.section.hides(ui.part.hover["p"]), "a hidden face is not available: %s" % [ui.part.hover])
	aim3(Vector3(0, -10, 10))
	check(ui.part._hit.is_empty(), "the cut surface is not a face: %s" % [ui.part._hit])
	check(str(ui.part.suggestions()) == str(["section"]), "the hand panel has the button to stop the section")
	press_item(ui.hand_panel, "section")
	check(not ui.section.on, "stop the section")
	frames()
	check(ui.part.bodies.values()[0]["node"].material_override == ui.part._mat, "the normal material is back")
	aim3(Vector3(0, -20, 10))
	check(ui.part.hover != null, "the full solid is available again")
	ui.action("section")
	push("high")
	check(not ui.section.on, "B removes the section")
	ui.action("section")
	cad.exec({"cmd": "undo"})
	frames(2)
	check(not ui.section.on, "without a solid there is no section")

func t_magnifier() -> void:
	block()
	cad.exec({"cmd": "sketch.begin", "face": 1, "body": 1})
	cad.exec({"cmd": "sketch.add", "kind": "circle", "points": [[5, 5], [8, 5]]})
	cad.exec({"cmd": "sketch.add", "kind": "circle", "points": [[5, 5], [6, 5]]})
	ui.action("finish_sketch")
	ui.part.cancel()
	side()
	var before: Transform3D = ui.model.global_transform
	aim3(Vector3(20, -20, 20))
	press_item(ui.hand_panel, "magnifier")
	check(ui.magnifier.on, "the hand panel starts the magnifier")
	aim3(Vector3(20, -20, 19.9))
	check(ui.magnifier._back.visible and ui.magnifier.centre.distance_to(ui.model.global_transform * Vector3(20, -20, 19.9)) < 0.002, "the field is at the pointer")
	check(ui.magnifier._copies.size() >= 3 and ui.model.global_transform == before, "copies of the solid, its edges and the sketch: %d" % ui.magnifier._copies.size())
	ui._toast_t = 0.0
	frames()
	await shot("lens_part")
	aim3(Vector3(6, 4, 20))
	await shot("lens_sketch_far")
	ui.action("section")
	aim3(Vector3(20, 0.5, 20))
	pull()
	frames()
	await shot("lens_section")
	ui.section.stop()
	aim(Vector3(0.8, 1.9, -0.6))
	check(not ui.magnifier._back.visible and ui.magnifier._copies.is_empty(), "nothing below the pointer: no field")
	cad.exec({"cmd": "sketch.open", "sketch": int(cad.get_state()["features"][-1]["id"])})
	ui.view.finish()
	frames(2)
	aim2(Vector2(6, 5))
	check(ui.magnifier._back.visible and ui.magnifier.centre.distance_to(ui.sketch.view.to_global(Vector3(6, 5, 0))) < 1e-4, "in a sketch, the field follows the pointer")
	await shot("lens_sketch")
	var t := Time.get_ticks_usec()
	frames(20)
	print("One frame with the magnifier: %.2f ms on this computer" % ((Time.get_ticks_usec() - t) / 20000.0))
	ui.voice_command("magnifier", "magnifier", "", "")
	frames()
	check(not ui.magnifier.on and not ui.magnifier._back.visible, "voice stops the magnifier")

## The mock core does not write files, so this function makes one.
func write(n: String) -> void:
	FileAccess.open(ui.files_dir.path_join(n), FileAccess.WRITE).store_string("{}")

func t_files() -> void:
	ui.files_dir = OS.get_user_data_dir().path_join("test_%d" % OS.get_process_id())
	DirAccess.make_dir_recursive_absolute(ui.files_dir)
	write("Part_1.vrcad")
	write("part_2.stl")
	ui.action("files")
	press_item(ui.table, "save")
	check(ui.keypad.text == "part_3", "the app gives a name that is not in use: " + ui.keypad.text)
	type("part_1")
	check(ui._table_kind == "message" and last("save").is_empty(), "a used name gives a question, also with a different size of letters")
	await shot("replace")
	press_item(ui.table, "answer:0")
	check(ui.keypad.visible and ui.keypad.text == "part_3" and last("save").is_empty(), "do not replace: type a different name")
	type("part_1")
	press_item(ui.table, "answer:1")
	check(str(last("save").get("path", "")).ends_with("/part_1.vrcad") and ui.part_name() == "part_1", "replace")
	cad.log_.clear()
	press_item(ui.table, "save")
	type("part_1")
	check(not last("save").is_empty(), "the same part: no question")
	write("other.vrcad")
	write("other.stl")
	ui._show_table("files")
	press_item(ui.table, "open:other")
	check(ui.part_name() == "other", "open a part")
	ui.action("undo")
	check(ui.part_name() == "", "after undo, the name is not certain")
	cad.log_.clear()
	ui.action("files")
	press_item(ui.table, "save")
	type("other")
	check(ui._table_kind == "message" and last("save").is_empty(), "undo of \"open\", then save: a question")
	press_item(ui.table, "answer:0")
	ui.keypad.cancel()
	ui.action("files")
	press_item(ui.table, "stl")
	check(ui._table_kind == "message" and last("export_stl").is_empty(), "the same question for an STL file")
	press_item(ui.table, "answer:1")
	check(not last("export_stl").is_empty(), "replace the STL file")
	press_item(ui.table, "clear")
	ui.action("files")
	press_item(ui.table, "step")
	check(str(last("export_step").get("path", "")).ends_with("/part_3.step"), "a part without a name gets a free name: %s" % [last("export_step")])
	# The last part did not open.
	var p: String = ui.files_dir.path_join("lost.tmp")
	write("lost.tmp")
	ui.recover(p, "The app cannot read the last part.")
	frames(2)
	await shot("recover")
	check(FileAccess.file_exists(ui.files_dir.path_join("recovered_1.vrcad")) and not FileAccess.file_exists(p), "the file is in the Files panel")
	press_item(ui.table, "answer:0")
	check(not ui.table.find("open:recovered_1").is_empty(), "the user can open it")
	# More functions for one file.
	ui.table.visible = false
	ui.exec({"cmd": "feature.add", "type": "box", "x": "10", "y": "20", "z": "30"})
	ui._file = "other"
	ui._save_as("other")   # The mock core does not write the file.
	write("other.vrcad")
	check(not ui._dirty, "after Save there are no changes")
	if shots != "":
		for i in 6:
			await process_frame
		check(ui._picture_of("other.vrcad") != null, "a picture of the part")
		frames(2)
		await shot("files_list")
	ui.exec({"cmd": "var.set", "name": "w", "expr": "3"})
	check(ui._dirty and ui.table.items[0]["text"].contains("not saved"), "the panel shows that there are changes: " + ui.table.items[0]["text"])
	press_item(ui.table, "file:other")
	press_item(ui.table, "frename")
	type("Part_1")
	check(ui.keypad.visible and FileAccess.file_exists(ui.files_dir.path_join("other.vrcad")), "a used name is not possible")
	type("bolt")
	check(FileAccess.file_exists(ui.files_dir.path_join("bolt.vrcad")) and ui.part_name() == "bolt", "rename the current part")
	press_item(ui.table, "file:bolt")
	press_item(ui.table, "fcopy")
	check(ui.keypad.text == "bolt_1", "name of the copy: " + ui.keypad.text)
	ui.keypad.key("ok")
	frames()
	check(FileAccess.file_exists(ui.files_dir.path_join("bolt_1.vrcad")) and ui.part_name() == "bolt", "copy")
	press_item(ui.table, "file:bolt")
	press_item(ui.table, "fdelete")
	check(FileAccess.file_exists(ui.files_dir.path_join("bolt.vrcad")), "a question before the file goes away")
	press_item(ui.table, "answer:1")
	check(not FileAccess.file_exists(ui.files_dir.path_join("bolt.vrcad")) and ui.part_name() == "", "delete")
	ui.restored("bracket", "")
	check(ui.part_name() == "bracket", "the name of the part after a start")
	for f in DirAccess.get_files_at(ui.files_dir.path_join("pictures")):
		DirAccess.remove_absolute(ui.files_dir.path_join("pictures").path_join(f))
	DirAccess.remove_absolute(ui.files_dir.path_join("pictures"))
	for f in DirAccess.get_files_at(ui.files_dir):
		DirAccess.remove_absolute(ui.files_dir.path_join(f))
	DirAccess.remove_absolute(ui.files_dir)

## Each selection in FITS must show its tools on the hand panel.
func t_fits() -> void:
	open_sketch()
	for y: int in [0, 20, 40]:
		cad.exec({"cmd": "sketch.add", "kind": "line", "points": [[-40, y], [0, y + 5]]})
	for x: int in [20, 50]:
		cad.exec({"cmd": "sketch.add", "kind": "circle", "points": [[x, 0], [x + 8, 0]]})
	frames(2)
	var of := {"L": [], "C": [], "P": []}
	for g: Dictionary in geos():
		of["L" if g["type"] == "line" else "C"].append({"geo": g["id"], "pos": 0})
		if g["type"] == "line":
			of["P"].append({"geo": g["id"], "pos": 1})
	for t: String in ui.sketch.FITS:
		if t in ["distance_x", "distance_y"]:   # "Dimension" gives these.
			continue
		for f: String in ui.sketch.FITS[t]:
			if f.contains("S"):   # The mock test has no spline.
				continue
			var n := {"L": 0, "C": 0, "P": 0}
			ui.sketch.selection.clear()
			for c in f:
				ui.sketch.selection.append(of[c][n[c]])
				n[c] += 1
			var s: Array = ui.sketch.suggestions()
			check(s.has(t) and s.has("delete") and s.size() <= 7, "%s for %s: %s" % [t, f, s])
			if f == "PP":
				check(s.find("coincident") < s.find("tangent"), "\"Same point\" is before \"Tangent\"")
				ui._toast_t = 0.0
				frames(2)
				check(not ui.hand_panel.find(t).is_empty(), "the hand panel shows " + t)
	ui.sketch.selection.assign([of["L"][0], of["L"][1]])
	frames(2)
	await shot("fits")
	ui.sketch.selection.clear()

func t_views() -> void:
	for k: String in ui.ViewCube.SIDES:
		var n: Vector3 = ui.ViewCube.SIDES[k].normalized()
		for to: Vector3 in [Vector3(0, 0, 1), Vector3(1, 0, 0.5)]:
			var q: Quaternion = ui.ViewCube.turn_for(ui.ViewCube.SIDES[k], to)
			check((q * n).is_equal_approx(to.normalized()), "%s points to the user: %s" % [k, q * n])
			if absf(n.z) < 0.9:
				check((q * Vector3.BACK).dot(Vector3.UP) > 0.8 and absf((q * Vector3.BACK).dot(Vector3.UP.cross(to).normalized())) < 1e-4, "%s: the Z axis is up" % k)
	block()
	check(ui.cube.visible, "the cube is visible")
	var c: Vector3 = ui.model.global_transform * ui.part.bounds().get_center()
	ui._toast_t = 0.0
	frames()
	# Point to the visible side of the cube that is nearest to the front.
	aim(ui.cube.to_global(Vector3(0, -1, 0)))
	await shot("cube")
	check(ui.cube.side == Vector3(0, -1, 0), "the front side is below the pointer: %s" % ui.cube.side)
	pull()
	check(ui.view.moving(), "the turn is a short movement")
	ui.view.finish()
	frames()
	var to: Vector3 = ui.eye() - c
	check((ui.view.turn * Vector3(0, -1, 0)).is_equal_approx(Vector3(to.x, 0, to.z).normalized()), "front view")
	check((ui.model.global_transform * ui.part.bounds().get_center()).distance_to(c) < 1e-4, "the centre does not move")
	check(ui.part.sel.is_empty() and ui.part.tool == "select", "the cube does not select an element")
	ui.voice_command("top view", "view_top", "", "")
	ui.view.finish()
	frames()
	check((ui.view.turn * Vector3.BACK).y < 0.01, "voice: top view")
	ui.cube.point(Vector3(0.9, -1, 0.9))
	check(ui.cube.side == Vector3(1, -1, 1), "a corner")
	ui.action("view_corner")
	ui.view.finish()
	frames(2)
	await shot("cube_corner")
	check(Actions.phrases(false).get("front view") == "view_front" and not Actions.phrases(true).has("front view"), "the words operate in the part only")
	open_sketch()
	check(not ui.cube.visible, "no cube in a sketch")

func t_history() -> void:
	block()
	var pad: int = cad.get_state()["features"][-1]["id"]
	var sk: int = cad.get_state()["features"][0]["id"]
	ui.action("history")
	frames(2)
	var it: Dictionary = ui.table.find("fname:%d" % pad)
	var m: Vector2 = (it["rect"] as Rect2).get_center() - ui.table.size_px * 0.5
	aim(ui.table.to_global(Vector3(m.x, -m.y, 0) / ui.table.PPM))
	check(ui.part.marked == pad and ui.part._faces_of(pad).size() == 6, "the row marks the faces of the pad: %d, %d faces" % [ui.part.marked, ui.part._faces_of(pad).size()])
	check(ui.part._face_mesh.get_surface_count() == 1, "the model shows the faces in color")
	await shot("history_mark")
	check(ui.part._sketch_of(pad) == sk and ui.part._sketch_of(sk) == sk, "the sketch of a feature")
	aim(Vector3(0.8, 1.9, -0.6))
	check(ui.part.marked == 0, "no row, no mark")
	cad.doc["features"][-1]["error"] = "The solid is not correct. Use a smaller length."
	ui.table.visible = false
	ui.sync()
	frames(2)
	check(ui.hand_panel.find("history").get("text", "") == "1 feature has an error. Open the history.", "the hand panel tells the number of errors")
	press_item(ui.hand_panel, "history")
	press_item(ui.table, "sizes:%d" % pad)
	frames()
	check(ui.table.items.any(func(q: Dictionary) -> bool: return q.get("text", "").contains("smaller length")), "the table shows the reason")
	ui._toast_t = 0.0
	frames()
	await shot("history_error")

func t_pad_variable() -> void:
	block()
	var got := [""]
	ui.ask("Length", "12", func(e: String) -> void: got[0] = e)
	frames()
	check(ui.keypad.find("make").get("text", "") == "Name this value", "a number can get a name")
	await shot("pad_name")
	ui.keypad.enter("wall * 2 + 3 mm", true)
	frames()
	check(ui.keypad.unknown() == PackedStringArray(["wall"]), "unknown names: %s" % [ui.keypad.unknown()])
	press_item(ui.keypad, "make")
	check(ui.keypad.title == "Value of wall", "the pad asks for the value: " + ui.keypad.title)
	type("2.5")
	check(ui.keypad.visible and ui.keypad.title == "Length" and ui.keypad.text == "wall * 2 + 3 mm", "the same pad opens again: %s %s" % [ui.keypad.title, ui.keypad.text])
	check(cad.get_state()["variables"].size() == 1 and ui.keypad.find("make").is_empty(), "the variable is ready")
	ui.keypad.key("ok")
	check(got[0] == "wall * 2 + 3 mm", "OK gives the text to the first question")
	ui.ask("Length", "40", func(e: String) -> void: got[0] = e)
	ui.keypad.key("make")
	ui.keypad.cancel()
	check(ui.keypad.visible and ui.keypad.text == "40", "cancel goes back to the pad")
	ui.keypad.key("make")
	type("wall")
	check(ui.keypad.name_mode and ui._toast_bad, "a used name is not possible")
	type("width")
	check(ui.keypad.title == "Length" and ui.keypad.text == "width" and last("var.set").get("expr") == "40", "the size uses the new variable")
	ui.keypad.key("ok")
	check(got[0] == "width", "OK gives the name")
	# A pad that the user can ignore keeps this property.
	ui.offer("Radius", "5", func(e: String) -> void: got[0] = e)
	var at: Vector3 = ui.keypad.global_position
	ui.keypad.enter("rim", true)
	ui.keypad.key("make")
	check(ui.keypad.blocks(), "the question for the value stops other work")
	type("7")
	check(ui.keypad.optional and ui.keypad.title == "Radius" and ui.keypad.text == "rim" and ui.keypad.global_position.is_equal_approx(at), "the optional pad opens again at its position")
	ui.keypad.key("ok")
	check(got[0] == "rim", "the optional pad gives the name")
	for t: String in ["12 mm", "sin(30)", "pi * 2", "1.5in"]:
		ui.ask("Length", t, func(_e: String) -> void: pass)
		check(ui.keypad.unknown().is_empty(), "no unknown name in " + t)
	ui.keypad.cancel()
