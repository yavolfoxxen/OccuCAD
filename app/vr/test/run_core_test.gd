# SPDX-License-Identifier: LGPL-2.1-or-later
# Tests of the VR interface with the real CAD core. The library for Linux must be in app/bin/.
# Run: godot --headless --path app -s res://vr/test/run_core_test.gd
# With pictures: xvfb-run godot --path app -s res://vr/test/run_core_test.gd -- --shots <folder>
extends "run_tests.gd"

var errors := {}

func make() -> void:
	cad = ClassDB.instantiate("VrCad")
	root.add_child(cad)
	cad.connect("model_changed", func(r: Dictionary) -> void: 
		errors = r.get("errors", {}))
	ui = load("res://vr/vr_root.tscn").instantiate()
	ui.simulated = true
	root.add_child(ui)
	ui.set_process(false)
	ui.head = Transform3D(Basis.looking_at(Vector3(0, -0.28, -0.65)), Vector3(0, 1.5, 0))
	ui.left.grip.origin = Vector3(-0.3, 1.02, -0.42)
	ui.setup(cad)
	frames(2)

func frames(n: int = 1) -> void:
	ui.sync()
	super(n)
	ui.sync()

func _initialize() -> void:
	super()
	create_timer(45.0).timeout.connect(func() -> void:
		print("FAIL: the test did not complete in 45 seconds")
		quit(1))

func open_sketch() -> void:
	cad.exec({"cmd": "sketch.begin", "plane": "XY"})
	ui.sync()
	ui.view.finish()
	frames(2)

func st() -> Dictionary:
	return cad.get_state()

## Waits for the second thread of the core. An export starts only after the last calculation.
func solid(what: String) -> void:
	var file := OS.get_user_data_dir().path_join("core_test_%d.stl" % OS.get_process_id())
	cad.exec({"cmd": "export_stl", "path": file})
	DirAccess.remove_absolute(file)
	for i in 4:   # The core sends its result in the next frame.
		await process_frame
	frames(2)
	check(errors.is_empty(), "%s: %s" % [what, errors])

func solid_any() -> void:
	await create_timer(0.4).timeout
	frames(2)

func volume() -> float:
	var v := 0.0
	for b: int in ui.part.bodies:
		var f: PackedVector3Array = (ui.part.bodies[b]["tri"] as TriangleMesh).get_faces()
		for i in range(0, f.size(), 3):
			v += f[i].dot(f[i + 1].cross(f[i + 2])) / 6.0
	return absf(v)

func side_view() -> void:
	ui.view.finish()
	ui.view.zoom = 3.0
	ui.view.pos = Vector3(0, 0.88, -0.6)
	ui.view.turn = Quaternion(Vector3.UP, 0.5) * ui.view.UPRIGHT
	ui.view.apply()
	frames(2)

func run() -> void:
	var a := OS.get_cmdline_user_args()
	if a.size() == 2 and a[0] == "--shots":
		shots = a[1]
		root.size = Vector2i(1280, 960)
		cam = Camera3D.new()
		cam.fov = 78
		cam.near = 0.03
		root.add_child(cam)
	make()
	if cam != null:
		cam.make_current()
	cad.exec({"cmd": "var.set", "name": "width", "expr": "60"})
	# A plate of width x 40, by hand.
	ui.action("new_sketch")
	frames()
	aim3(Vector3(20, -20, 0))
	pull()
	check(ui.active != 0 and ui.sketch.view.transform.basis.z.is_equal_approx(Vector3.BACK), "new sketch on XY")
	ui.view.finish()
	frames(2)
	ui.sketch.action("rect_center")
	click2(Vector2(0, 0))
	aim2(Vector2(28, 17))
	push("click")
	type("width")
	type("40")
	check(cons("distance").size() == 2, "typed box: %d dimensions" % cons("distance").size())
	var r: Rect2 = ui.sketch.view.bounds()
	check(absf(r.size.x - 60) < 0.01 and absf(r.size.y - 40) < 0.01, "size of the box is %s" % r.size)
	cad.exec({"cmd": "var.set", "name": "width", "expr": "70"})
	frames()
	check(absf(ui.sketch.view.bounds().size.x - 70) < 0.01, "a variable changes the sketch: %s" % ui.sketch.view.bounds().size)
	print("dof ", ui.sketch.view.data["dof"], " conflicts ", ui.sketch.view.data["conflicts"], " redundant ", ui.sketch.view.data["redundant"])
	frames(2)
	await shot("core_sketch")
	ui.action("finish_sketch")
	check(ui.active == 0, "the sketch is closed")
	ui.action("pad")
	push("click")
	type("10")
	await solid("pad")
	check(absf(volume() - 28000) < 10, "volume of the plate is %f" % volume())
	var plate: int = st()["features"].filter(func(f: Dictionary) -> bool: return f["type"] == "pad")[0]["id"]
	check(ui.part._faces_of(plate).size() == 6 and ui.part._sketch_of(plate) != 0, "the core tells the faces of the pad: %d" % ui.part._faces_of(plate).size())
	# A hole near one corner.
	side_view()
	aim3(Vector3(5, 3, 10))
	check(ui.part.hover != null and ui.part.hover["kind"] == "face", "the top face is below the pointer: %s" % [ui.part.hover])
	pull()
	ui.action("new_sketch")
	check(ui.active != 0, "sketch on the face")
	ui.view.finish()
	frames(2)
	ui.sketch.action("circle")
	var c := Vector2(24, 12)
	click2(c)
	aim2(c + Vector2(3, 0))
	push("click")
	type("6")
	check(cons("diameter").size() == 1, "typed diameter")
	ui.action("finish_sketch")
	ui.action("pocket")
	stick(Vector2(-1, 0))
	ui.view.finish()
	frames(2)
	pull()
	await solid("pocket")
	check(absf(volume() - (28000 - PI * 90)) < 15, "volume with one hole is %f, correct %f" % [volume(), 28000 - PI * 90])
	# Mirror the solid, then undo it.
	var v := volume()
	ui.action("mirror3d")
	side_view()
	aim3(Vector3(0, 15, 15))
	if ui.part.hover != null:
		pull()
		await solid("mirror")
		check(volume() >= v - 1.0 and volume() <= 2.0 * v + 1.0, "mirror: volume %f" % volume())
		push("low", ui.left)
		await solid("undo of mirror")
		check(absf(volume() - v) < 1.0, "undo gives the volume before")
	# Fillet of a vertical edge.
	side_view()
	aim3(Vector3(35, -20, 5))
	check(ui.part.hover != null and ui.part.hover["kind"] == "edge", "an edge is below the pointer: %s" % [ui.part.hover])
	pull()
	var edge := str(ui.part.sel)
	ui.action("fillet")
	type("5")
	await solid("fillet")
	check(volume() < v - 40 and volume() > v - 70, "fillet removes %f of %s" % [v - volume(), edge])
	aim3(Vector3(10, 0, 10))
	await shot("core_part")
	cad.exec({"cmd": "var.set", "name": "width", "expr": "100"})
	await solid("change of the variable")
	check(volume() > v + 11000, "the variable changes the solid: %f" % volume())
	# Change the second value of a feature in the history, and make a cone and a pattern of one feature.
	v = volume()
	ui.action("history")
	frames(2)
	var pad: int = st()["features"].filter(func(f: Dictionary) -> bool: return f["type"] == "pad")[0]["id"]
	press_item(ui.table, "sizes:%d" % pad)
	press_item(ui.table, "size:length")
	type("12")
	await solid("longer pad")
	check(volume() > v + 7000, "the history changes the pad: %f" % (volume() - v))
	push("low", ui.left)
	await solid("undo")
	ui.table.visible = false
	cad.exec({"cmd": "group.begin", "name": "test"})
	ui.action("cone")
	side_view()
	aim3(Vector3(0, -60, 0))
	pull()
	type("10")
	type("5")
	type("20")
	await solid("cone")
	check(absf(volume() - v - PI * 20.0 / 3.0 * 175.0) < 60.0, "cone: volume %f" % (volume() - v))
	cad.exec({"cmd": "group.end"})
	push("low", ui.left)
	await solid("undo of the cone")
	# A sketch at a distance: the history changes the distance.
	ui.action("far_sketch")
	side_view()
	aim3(Vector3(20, -20, 0))
	pull()
	type("15")
	check(ui.active != 0, "sketch at a distance")
	var far: int = ui.active
	ui.action("finish_sketch")
	ui.action("history")
	ui.table.scroll(20)
	frames(2)
	press_item(ui.table, "sizes:%d" % far)
	press_item(ui.table, "size:offset")
	type("25")
	check(absf(U.v3(st()["sketches"][str(far)]["origin"]).length() - 25.0) < 0.01, "the history changes the distance: %s" % [st()["sketches"][str(far)]["origin"]])
	ui.table.visible = false
	cad.exec({"cmd": "feature.delete", "feature": far})
	frames(2)
	# Two holes at points, and a copy of a model edge.
	v = volume()
	side_view()
	aim3(Vector3(-20, 0, 10))
	pull()
	ui.action("new_sketch")
	await solid("sketch for the holes")   # The core knows the plane of the sketch only after its calculation.
	ui.view.finish()
	frames(2)
	ui.sketch.action("project")
	aim3(Vector3(-30, -20, 10))
	check(ui.sketch._edge != null, "a model edge is below the pointer")
	pull()
	check(geos().size() == 1, "copy of a model edge")
	ui.sketch.action("point")
	click2(Vector2(-30, 5))
	click2(Vector2(-15, 5))
	check(geos().size() == 3, "two points")
	ui.action("finish_sketch")
	ui.action("hole")
	type("4")
	stick(Vector2(0, -1))
	ui.view.finish()
	frames(2)
	pull()
	await solid("holes")
	var want := 2.0 * PI * (4.0 * 6.0 + 3.6 * 3.6 * 4.0)
	check(absf(v - volume() - want) < 10.0, "two holes with a counterbore remove %f, correct %f" % [v - volume(), want])
	side_view()
	await shot("core_holes")
	# Parallel guide and offset.
	open_sketch()
	click2(Vector2(-60, -30))
	click2(Vector2(-20, -10))
	push("high")
	click2(Vector2(-60, 0))
	aim2(Vector2(-20, 20.8))
	check(ui.sketch.cursor["kind"] == 2048, "parallel guide, kind %d" % ui.sketch.cursor["kind"])
	await shot("core_guide")
	pull()
	check(cons("parallel").size() == 1, "the guide makes a parallel constraint")
	push("high")
	ui.sketch.action("circle")
	click2(Vector2(40, 30))
	click2(Vector2(50, 30))
	ui.sketch.action("select")
	click2(Vector2(40, 40))
	ui.action("offset")
	type("3")
	check(geos().size() == 4 and absf(ui.sketch.view.radius_of(int(geos()[-1]["id"])) - 13.0) < 0.1, "offset")
	ui.action("finish_sketch")
	# Snap: a tangent line to a circle, then chain and close.
	open_sketch()
	ui.sketch.action("circle")
	click2(Vector2(50, 0))
	click2(Vector2(70, 0))
	ui.sketch.action("line")
	click2(Vector2(0, 0))
	ui.right.low = true
	aim2(Vector2(50, 20.4))
	for i in 5:
		if ui.sketch.group != "Tangent":
			stick(Vector2(0, -1))
	check(ui.sketch.hits.size() == 2, "two tangent points: %d" % ui.sketch.hits.size())
	pull()
	ui.right.low = false
	frames()
	check(cons("tangent").size() == 1 and cons("point_on").size() + cons("tangent").size() >= 1, "the core adds the tangent constraint: %s" % [st()["sketches"][str(ui.active)]["constraints"]])
	push("high")
	ui.sketch.action("line")
	click2(Vector2(-60, 20))
	click2(Vector2(-20, 20.2))
	click2(Vector2(-20.1, 50))
	click2(Vector2(-60, 20))
	check(ui.sketch.placed.is_empty(), "the triangle is closed")
	check(cons("coincident").size() >= 3 and cons("horizontal").size() == 1 and cons("vertical").size() == 1, "constraints of the triangle")
	var n := geos().size()
	push("low", ui.left)
	check(geos().size() == n - 1, "one undo removes one line")
	for s: Array in [["arc3", 3], ["arc_center", 3], ["circle3", 3], ["polygon", 2], ["slot", 3], ["point", 1]]:
		n = geos().size()
		ui.sketch.action(s[0])
		for i: int in s[1]:
			click2([Vector2(-70, -60), Vector2(-30, -50), Vector2(-50, -25)][i])
		check(geos().size() > n, "%s with the core" % s[0])
		if geos().size() > n:
			push("low", ui.left)
			check(geos().size() == n, "undo of %s" % s[0])
	ui.action("finish_sketch")
	# A pad that stops at the top face of a box, and follows it.
	cad.exec({"cmd": "new"})
	var box: int = cad.exec({"cmd": "feature.add", "type": "box", "x": "30", "y": "30", "z": "20"})["feature"]
	await solid("box")
	open_sketch()
	cad.exec({"cmd": "sketch.add", "kind": "circle", "points": [[60, 0], [65, 0]]})
	ui.action("finish_sketch")
	side_view()
	ui.action("pad")
	ui.view.finish()
	aim3(Vector3(5, 5, 20))
	ui.right.low = true
	ui.frame(0.02)
	check(ui.part.hover != null and absf(ui.part.length - 20.0) < 0.01, "the length goes to the face: %f" % ui.part.length)
	pull()
	ui.right.low = false
	await solid("pad up to a face")
	check(st()["features"][-1].get("to_face", false) and absf(volume() - 18000.0 - PI * 500.0) < 30.0, "volume up to the face: %f" % volume())
	cad.exec({"cmd": "feature.edit", "feature": box, "z": "30"})
	await solid("higher box")
	check(absf(volume() - 27000.0 - PI * 750.0) < 45.0, "the pad follows the face: %f" % volume())
	ui.action("history")
	frames(2)
	press_item(ui.table, "sizes:%d" % int(st()["features"][-1]["id"]))
	press_item(ui.table, "size:length")
	type("8")
	await solid("length and no face")
	check(absf(volume() - 27000.0 - PI * 200.0) < 15.0, "a length removes the face: %f" % volume())
	# Measurements, and a 3MF file.
	ui.table.visible = false
	side_view()
	aim3(Vector3(60, 0, 8))
	pull()
	check(ui.part.facts().begins_with("Area 78.5 mm"), "area: %s" % ui.part.facts())
	aim3(Vector3(5, 5, 30))
	pull()
	check(ui.part.facts() == "Distance 45.65 mm, parallel", "between two faces: %s" % ui.part.facts())
	ui.part.sel.clear()
	aim3(Vector3(60, -4.95, 8))
	pull()
	check(ui.part.facts().begins_with("Diameter 10 mm"), "round edge: %s" % ui.part.facts())
	var file := ProjectSettings.globalize_path("user://test.3mf")
	check(cad.exec({"cmd": "export_3mf", "path": file}).get("ok", false) and FileAccess.file_exists(file), "3MF file")
	DirAccess.remove_absolute(file)
	# The arrow on a finished pad: the solid changes before the release, and one undo is sufficient.
	aim3(Vector3(60, 0, 8))
	ui.part.sel.clear()
	pull()
	var h: RefCounted = ui.part.handle
	check(h.valid and absf(h.value - 8.0) < 0.01, "the pad has an arrow: %f" % h.value)
	await shot("pull_handle")
	aim3(h._tip() + Vector3(0, 0, 0.7 * h.REACH * h._eye.distance_to(h._tip())))
	check(h.hover, "the arrow is below the pointer")
	ui.right.trigger = 1.0
	frames()
	aim3(h._tip() + Vector3(0, 0, 0.7 * h.REACH * h._eye.distance_to(h._tip()) + 12.0))
	await solid("pull")
	check(h.held and h.value > 15.0 and h.value < 25.0, "the arrow follows the hand: %f" % h.value)
	check(absf(volume() - 27000.0 - PI * 25.0 * h.value) < 40.0, "the solid changes before the release: %f" % volume())
	ui.right.trigger = 0.0
	frames(2)
	await solid("release")
	check(not h.held and h.valid, "the arrow stays")
	push("low", ui.left)
	await solid("undo of the pull")
	check(absf(volume() - 27000.0 - PI * 200.0) < 15.0, "one undo for the full pull: %f" % volume())
	# The number pad shows the value in the model before OK. Cancel brings the old value back.
	aim3(Vector3(60, 0, 8))
	pull()
	check(ui.part.suggestions().has("edit_feature") and ui.part.selected_feature() == h.feature, "the face gives its feature: %d" % ui.part.selected_feature())
	ui.action("edit_feature")
	frames(2)
	press_item(ui.table, "size:length")
	ui.keypad.enter("16", true)
	ui.frame(0.02)
	ui.frame(0.2)
	ui.frame(0.2)
	await solid("preview")
	check(absf(volume() - 27000.0 - PI * 400.0) < 25.0, "the solid shows the value before OK: %f" % volume())
	push("high")
	await solid("cancel of the number pad")
	check(absf(volume() - 27000.0 - PI * 200.0) < 15.0 and not ui.keypad.visible, "cancel brings the old solid back: %f" % volume())
	ui.table.visible = false
	# A cylinder that cuts, and the same pad as a new solid.
	var plain := volume()
	ui.action("cylinder")
	check(ui.part.op == "new", "a cylinder is a new solid first")
	aim3(Vector3(5, 5, 30))
	stick(Vector2(0, 1))
	check(ui.part.op == "cut", "the thumbstick selects cut: %s" % ui.part.op)
	await shot("cut_at")
	pull()
	type("4")
	type("10")
	await solid_any()
	check(st()["features"][-1].get("op") == "cut" and absf(plain - volume() - PI * 160.0) < 6.0, "the cylinder cuts down into the solid: %f" % (plain - volume()))
	var id_c: int = st()["features"][-1]["id"]
	ui._shown = id_c
	ui._show_table("feature")
	frames(2)
	press_item(ui.table, "op")
	await solid_any()
	check(st()["features"][-1]["op"] == "new" and errors.is_empty(), "the table changes the operation: %s" % [errors])
	check(absf(volume() - plain - PI * 160.0) < 6.0, "volume with a new solid: %f" % (volume() - plain))
	press_item(ui.table, "op")
	await solid_any()
	check(st()["features"][-1]["op"] == "add" and errors.is_empty(), "add: %s" % [errors])
	ui.table.visible = false
	cad.exec({"cmd": "feature.delete", "feature": id_c})
	await solid_any()
	# Horizontal distance and a spoken slot with the core.
	open_sketch()
	cad.exec({"cmd": "sketch.add", "kind": "point", "points": [[50, 10]]})
	frames(2)
	var pt: int = geos()[-1]["id"]
	ui.sketch._ask_distance("distance_x", [{"geo": pt, "pos": 1}, {"geo": -1, "pos": 1}])
	type("35")
	check(absf(ui.sketch.view.point_of({"geo": pt, "pos": 1}).x - 35.0) < 1e-3, "horizontal distance: %s" % [ui.sketch.view.point_of({"geo": pt, "pos": 1})])
	ui.voice_command("slot thirty by eight", "slot", "", "30", "8")
	click2(Vector2(0, -50))
	check(cons("radius").size() == 1 and cons("distance").size() == 1 and (ui.sketch.view.data["conflicts"] as Array).is_empty(), "spoken slot: %s" % [cons("distance")])
	ui.action("finish_sketch")
	cad.exec({"cmd": "feature.delete", "feature": int(st()["features"][-1]["id"])})
	await solid_any()
	# A fillet with a size that is too large.
	var solid_id: int = ui.part.bodies.keys()[0]
	var edge_n := int(cad.pick_edge(solid_id, Vector3(15, -15, 15), 0.5))
	var made: Dictionary = cad.exec({"cmd": "feature.add", "type": "fillet", "body": solid_id, "edges": [edge_n], "radius": "3"})
	check(made.get("ok", false), "fillet: %s" % [made])
	await solid("fillet")
	h.show_feature(int(made["feature"]))
	check(h.valid and absf(h.value - 3.0) < 0.01, "the fillet has an arrow")
	var before := volume()
	aim3(h._tip() + h._dir * 0.7 * h.REACH * h._eye.distance_to(h._tip()))
	check(h.hover, "the arrow of the fillet is below the pointer")
	await shot("pull_fillet")
	ui.right.trigger = 1.0
	frames()
	aim3(h._tip() + h._dir * (0.7 * h.REACH * h._eye.distance_to(h._tip()) + 60.0))
	await solid_any()
	check(h.bad, "the arrow is red for a size that is too large: %f" % h.value)
	ui.right.trigger = 0.0
	frames(2)
	await solid_any()
	frames(2)
	check(not h.held and errors.is_empty() and absf(volume() - before) < 1.0, "the last correct size stays: %s %f" % [errors, volume() - before])
	await names()
	print("%d checks, %d failures" % [count, fails])
	quit(1 if fails > 0 else 0)


## Undo and Redo of "Open" keep the correct name of the part. The part has sketches with constraints, so the solver calculates again.
func names() -> void:
	ui.files_dir = OS.get_user_data_dir().path_join("core_names_%d" % OS.get_process_id())
	DirAccess.make_dir_recursive_absolute(ui.files_dir)
	ui.table.visible = false
	ui.keypad.visible = false
	ui._save_as("b_part")
	ui.exec({"cmd": "new"})
	ui.exec({"cmd": "feature.add", "type": "box", "x": "10", "y": "20", "z": "30", "op": "new"})
	await solid("box")
	ui._save_as("a_part")
	ui._on_table("open:b_part")
	await solid("open")
	var v := volume()
	check(ui.part_name() == "b_part" and v > 6100.0, "open the first part: %s %f" % [ui.part_name(), v])
	ui._on_table("open:a_part")
	await solid("open the box")
	check(ui.part_name() == "a_part" and absf(volume() - 6000.0) < 1.0, "open the second part")
	ui.action("undo")
	await solid("undo of open")
	check(ui.part_name() == "b_part" and absf(volume() - v) < 1.0, "undo of \"open\": the name is %s" % ui.part_name())
	ui.action("redo")
	await solid("redo of open")
	check(ui.part_name() == "a_part", "redo of \"open\": the name is %s" % ui.part_name())
	for f in DirAccess.get_files_at(ui.files_dir.path_join("pictures")):
		DirAccess.remove_absolute(ui.files_dir.path_join("pictures").path_join(f))
	DirAccess.remove_absolute(ui.files_dir.path_join("pictures"))
	for f in DirAccess.get_files_at(ui.files_dir):
		DirAccess.remove_absolute(ui.files_dir.path_join(f))
	DirAccess.remove_absolute(ui.files_dir)
