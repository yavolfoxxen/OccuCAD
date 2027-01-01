# SPDX-License-Identifier: LGPL-2.1-or-later
# Tests of the VR interface with the real CAD core. The library for Linux must be in app/bin/.
# Run: godot --headless --path app -s res://vr/test/run_core_test.gd
# With pictures: xvfb-run godot --path app -s res://vr/test/run_core_test.gd -- --shots <folder>
extends "run_tests.gd"

const Letters := preload("../letters.gd")
const SculptEditor := preload("res://sculpt/sculpt_editor.gd")
const ScanEditor := preload("res://cloud/scan_editor.gd")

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
	create_timer(150.0).timeout.connect(func() -> void:
		print("FAIL: the test did not complete in 150 seconds")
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
	var end := Time.get_ticks_msec() + 30000
	await create_timer(0.1).timeout
	while cad.calculating() > 0.0 and Time.get_ticks_msec() < end:   # A PC with much work needs more time.
		await process_frame
	await create_timer(0.1).timeout
	frames(2)

func volume() -> float:
	var v := 0.0
	for b: int in ui.part.bodies:
		var f: PackedVector3Array = cad.face_triangles(b, 0)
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
	if a.has("--shots"):
		shots = a[a.find("--shots") + 1]
		root.size = Vector2i(1280, 960)
		cam = Camera3D.new()
		cam.fov = 78
		cam.near = 0.03
		root.add_child(cam)
	make()
	if cam != null:
		cam.make_current()
	if a.has("--only"):   # For example: -- --only nuts,put_on
		for t in a[a.find("--only") + 1].split(","):
			await call(t)
		print("%d checks, %d failures" % [count, fails])
		quit(1 if fails > 0 else 0)
		return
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
	check(ui.part.preview._faces_of(plate).size() == 6 and ui.part._sketch_of(plate) != 0, "the core tells the faces of the pad: %d" % ui.part.preview._faces_of(plate).size())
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
	var tip := U.v2(geos()[0]["points"][0]["p"])   # A corner of the box is at the end of its edge (issue 11).
	aim3(Vector3(tip.x, tip.y, 10))
	check(ui.sketch._edge != null and ui.sketch._edge["kind"] == "corner", "a corner is below the pointer: %s" % [ui.sketch._edge])
	await shot("copy_corner")
	pull()
	check(geos().size() == 2 and geos()[1]["type"] == "point" and U.v2(geos()[1]["points"][0]["p"]).distance_to(tip) < 1e-3 and not geos()[1]["free"], "copy of a corner: %s" % [geos()])
	cad.exec({"cmd": "sketch.delete", "ids": [int(geos()[1]["id"])]})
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
	cad.exec({"cmd": "feature.edit", "feature": id_c, "height": "14"})
	ui.sync()
	await solid_any()
	check(absf(plain - volume() - PI * 224.0) < 8.0, "a new height makes the cut deeper: %f" % (plain - volume()))
	pick_face(Vector3(5, 5, 200), Vector3(0, 0, -1))
	check(ui.part.handle.valid and ui.part.handle._field == "height" and ui.part.handle._dir.z * ui.part.handle._k < -0.9, "a pull down makes the cut deeper: %s %s %f" % [ui.part.handle._field, ui.part.handle._dir, ui.part.handle._k])
	ui.part.sel.clear()
	ui.part.handle.clear()
	cad.exec({"cmd": "feature.edit", "feature": id_c, "height": "10"})
	ui.sync()
	await solid_any()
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
	# Trim removes a full line. The pointer must not keep the number of that line (issue 79).
	open_sketch()
	ui.sketch.action("line")
	click2(Vector2(-40, 70))
	click2(Vector2(40, 70))
	push("high")
	var before_trim := geos().size()
	ui.sketch.action("trim")
	aim2(Vector2(0, 70))
	check(ui.sketch.hover != null and int(ui.sketch.hover["geo"]) > 0, "Trim finds the line below the pointer")
	pull()
	frames(2)
	check(geos().size() == before_trim - 1, "Trim removes a full line: %d" % (geos().size() - before_trim))
	check(ui.sketch.hover == null, "no removed line stays below the pointer: %s" % [ui.sketch.hover])
	# Pad does not accept a sketch that is not closed (issue 80).
	ui.sketch.action("line")
	click2(Vector2(-40, 70))
	click2(Vector2(40, 70))
	push("high")
	var open_id: int = ui.active
	ui.action("finish_sketch")
	frames(2)
	check(not (ui.part.sketches[open_id] as Node3D).get("closed"), "a sketch with one line is not closed")
	ui.part.sel.clear()
	ui.action("pad")
	aim3(Vector3(0, 70, 0))
	check(ui.part.hover != null and ui.part.hover.get("id") == open_id and ui.part.hover.has("open"), "Pad marks the open sketch: %s" % [ui.part.hover])
	pull()
	# Pad offers a wall along the open lines (issue 233).
	check(ui.part.tool == "select" and ui.table.visible and "2 open ends" in ui.questions._message["text"], "Pad offers a wall for the open sketch")
	press_item(ui.table, "answer:2")
	check(not ui.table.visible and ui.part.tool == "select", "Cancel closes the question")
	ui.part.select_sketch(open_id)
	ui.action("pad")
	check(ui.table.visible and not ui.part.data.has("sketch"), "Pad offers a wall for a selected open sketch")
	press_item(ui.table, "answer:2")
	ui.part.sel.clear()
	ui.action("revolve")
	aim3(Vector3(0, 70, 0))
	pull()
	check(ui.part.want() == "sketch" and not ui.part.data.has("sketch") and ui._toast.begins_with("This sketch has 2 open ends"), "Revolve refuses the open sketch: %s" % ui._toast)
	ui.part.select_sketch(open_id)
	ui.action("revolve")
	check(ui.part.want() == "sketch" and not ui.part.data.has("sketch"), "Revolve refuses a selected open sketch")
	ui.action("sweep")
	ui.part.data["sketch"] = int(st()["features"][0]["id"])
	ui.part.step = 1
	aim3(Vector3(0, 70, 0))
	check(ui.part.want() == "path" and ui.part.hover != null and not ui.part.hover.has("open"), "the path of a sweep can be open: %s" % [ui.part.hover])
	pull()
	check(int(ui.part.data.get("path", 0)) == open_id or ui.part.tool == "select", "Sweep accepts the open path: %s" % [ui.part.data])
	ui.part.cancel()
	frames()
	# Ellipse with the core: two radii, a tangent line and a solid (issue 22).
	open_sketch()
	ui.sketch.action("ellipse")
	for p: Vector2 in [Vector2(0, 0), Vector2(28, 0), Vector2(5, 13)]:
		click2(p)
	type("30")
	type("15")
	var oval: int = geos()[-1]["id"]
	var osv: Node3D = ui.sketch.view
	check(absf((osv.point_of({"geo": oval, "pos": 1}) as Vector2).distance_to(osv.point_of({"geo": oval, "pos": 3})) - 30.0) < 1e-3 and absf((osv.point_of({"geo": oval, "pos": 2}) as Vector2).distance_to(osv.point_of({"geo": oval, "pos": 3})) - 15.0) < 1e-3, "the two radii of the ellipse: %s" % [cons("distance")])
	check(osv.closed and osv.open_ends().is_empty() and (osv.data["conflicts"] as Array).is_empty(), "an ellipse is a closed sketch")
	push("high")
	cad.exec({"cmd": "sketch.add", "kind": "line", "points": [[-30, 18], [30, 17]]})
	ui.sync()
	ui.sketch.selection.assign([{"geo": oval, "pos": 0}, {"geo": int(geos()[-1]["id"]), "pos": 0}])
	ui.action("tangent")
	check(cons("tangent").size() == 1 and (ui.sketch.view.data["conflicts"] as Array).is_empty(), "a line is tangent to the ellipse: %s" % ui._toast)
	var oval_id: int = ui.active
	cad.exec({"cmd": "sketch.delete", "ids": [int(geos()[-1]["id"])]})
	ui.action("finish_sketch")
	var full := volume()
	cad.exec({"cmd": "feature.add", "type": "pad", "sketch": oval_id, "length": "10", "op": "new"})
	await solid("a pad of an ellipse")
	check(absf(volume() - full - PI * 30.0 * 15.0 * 10.0) < 60.0, "volume of the oval solid: %f" % (volume() - full))
	cad.exec({"cmd": "feature.delete", "feature": oval_id, "with_dependents": true})

	await solid_any()
	# A dimension gets a name, and other sizes use it (issue 19).
	open_sketch()
	cad.exec({"cmd": "var.set", "name": "used_name", "expr": "7"})
	cad.exec({"cmd": "sketch.add", "kind": "rect", "points": [[-20, -20], [20, 20]]})
	ui.sync()
	push("high")
	ui.sketch.set_tool("select")
	var side_a: int = geos()[0]["id"]
	var side_b: int = geos()[1]["id"]
	for g: int in [side_a, side_b]:
		cad.exec({"cmd": "sketch.constrain", "type": "distance", "a": {"geo": g, "pos": 0}, "expr": "40"})
	ui.sync()
	ui.action("make_variable")
	check(ui._toast.contains("Select one dimension"), "a name needs a dimension: " + ui._toast)
	ui.sketch.selection.assign([{"constraint": int(cons("distance")[0]["id"])}])
	check(ui.sketch.suggestions() == ["make_variable", "reference", "delete"], "the hand panel for a dimension: %s" % [ui.sketch.suggestions()])
	ui.action("make_variable")
	type("used_name")
	check(ui.keypad.visible and ui.sketch._variable("used_name") == "7" and ui._toast.contains("in use"), "a name in use does not change that variable: " + ui._toast)
	ui.keypad.enter("plate", true)
	ui.keypad.key("ok")
	frames()
	check(cons("distance")[0]["expr"] == "plate" and ui.sketch._variable("plate") == "40", "the dimension has a name: %s" % [cons("distance")[0]])
	cad.exec({"cmd": "sketch.set_value", "constraint": int(cons("distance")[1]["id"]), "expr": "plate / 2"})
	ui.sync()
	check(ui.sketch.edit_constraint(int(cons("distance")[0]["id"])), "the named dimension opens the pad")
	type("50")
	frames(2)
	var plate_box: Rect2 = ui.sketch.view.bounds()
	check(ui.sketch._variable("plate") == "50" and absf(plate_box.size.x - 50.0) < 0.01 and absf(plate_box.size.y - 25.0) < 0.01, "a new value changes all sizes with the name: %s" % plate_box.size)
	ui.sketch.selection.assign([{"constraint": int(cons("distance")[0]["id"])}])
	ui.action("make_variable")
	type("plate_w")
	check(cons("distance")[0]["expr"] == "plate_w" and str(cons("distance")[1]["expr"]).contains("plate_w") and ui.sketch._variable("plate") == null, "a new name goes to all sizes: %s" % [cons("distance")[1]["expr"]])
	push("low", ui.left)
	push("low", ui.left)
	push("low", ui.left)
	push("low", ui.left)
	check(cons("distance")[0]["expr"] == "40" and ui.sketch._variable("plate") == null, "one undo removes the name and its variable: %s" % [cons("distance")[0]])
	var named_id: int = ui.active
	ui.action("finish_sketch")
	cad.exec({"cmd": "feature.delete", "feature": named_id})
	await solid_any()
	# Copies of one feature along a path (issue 24).
	var before_path := volume()
	open_sketch()
	cad.exec({"cmd": "sketch.add", "kind": "line", "points": [[-60, 100], [60, 100]]})
	ui.sync()
	var line_id: int = ui.active
	ui.action("finish_sketch")
	var cube: Dictionary = cad.exec({"cmd": "feature.add", "type": "box", "at": [-65, 95, 0], "x": "10", "y": "10", "z": "10", "op": "new"})
	await solid("a box at the start of the path")
	ui.part.sel.clear()
	ui.action("path3d")
	ui.part.sources = [int(cube["feature"])] as Array[int]
	ui.view.fit(Vector3(0, 60, 0), 200.0, ui.head)
	ui.view.finish()
	frames(2)
	aim3(Vector3(30, 100, 0))
	check(ui.part.hover != null and ui.part.hover.get("id") == line_id, "the path is below the pointer: %s" % [ui.part.hover])
	pull()
	type("4")
	await solid("path pattern")
	check(absf(volume() - before_path - 4000.0) < 1.0, "four copies along the path: %f" % (volume() - before_path))
	var pattern: Dictionary = st()["features"][-1]
	ui._shown = int(pattern["id"])
	ui._show_table("feature")
	frames(2)
	await shot("path_pattern")
	press_item(ui.table, "full_path")
	type("20")
	await solid("path pattern with a distance")
	check(str(st()["features"][-1].get("step", "")) == "20", "the table sets a distance: %s" % [st()["features"][-1]])
	press_item(ui.table, "full_path")
	await solid("path pattern on the full path")
	check(str(st()["features"][-1].get("step", "")) == "", "the table removes the distance: %s" % [st()["features"][-1]])
	press_item(ui.table, "option:keep_direction")
	check(st()["features"][-1].get("keep_direction", false), "the copies do not turn")
	ui.table.visible = false
	cad.exec({"cmd": "feature.delete", "feature": int(cube["feature"]), "with_dependents": true})
	cad.exec({"cmd": "feature.delete", "feature": line_id, "with_dependents": true})
	await solid_any()
	# Open ends: marks, the text at the end, and one button that connects them (issue 46).
	open_sketch()
	var gap_box: Array = [[-20, -20], [20, -20], [20, 20], [-20, 20], [-20, -19]]
	for i in 4:
		cad.exec({"cmd": "sketch.add", "kind": "line", "points": [gap_box[i], gap_box[i + 1]]})
	ui.sync()
	push("high")
	ui.sketch.set_tool("select")
	frames(2)
	var sv: Node3D = ui.sketch.view
	check(sv.open_ends().size() == 2 and sv.gaps().size() == 1, "a box with a gap has 2 open ends: %d, %d" % [sv.open_ends().size(), sv.gaps().size()])
	check(sv.open_text().contains("2 open ends"), "the text tells the number of open ends: " + sv.open_text())
	check("connect_ends" in ui.sketch.suggestions(), "the hand panel shows Connect ends")
	await shot("open_ends")
	ui.action("connect_ends")
	frames(2)
	check(ui.sketch.view.closed and ui.sketch.view.open_ends().is_empty() and not ui.sketch.suggestions().has("connect_ends"), "Connect ends closes the box: %s" % ui._toast)
	push("low", ui.left)
	check(ui.sketch.view.open_ends().size() == 2, "one undo opens the box again")
	var box_id: int = ui.active
	ui.action("finish_sketch")
	check(ui._toast.contains("2 open ends"), "the end of the sketch gives a message: " + ui._toast)
	cad.exec({"cmd": "feature.delete", "feature": box_id})
	open_sketch()
	cad.exec({"cmd": "sketch.add", "kind": "line", "points": [[0, 0], [30, 0]]})
	cad.exec({"cmd": "sketch.add", "kind": "line", "points": [[30, 0], [30, 30]]})
	ui.sync()
	check(ui.sketch.view.open_ends().size() == 2 and ui.sketch.view.open_text() == "", "a path gives no message: " + ui.sketch.view.open_text())
	var path_id: int = ui.active
	ui.action("finish_sketch")
	cad.exec({"cmd": "feature.delete", "feature": path_id})
	open_sketch()
	cad.exec({"cmd": "sketch.add", "kind": "circle", "points": [[0, 0], [5, 0]]})
	cad.exec({"cmd": "sketch.add", "kind": "point", "points": [[20, 0]]})
	ui.sync()
	check(ui.sketch.view.open_ends().is_empty() and ui.sketch.view.open_text() == "", "a sketch for holes gives no message")
	ui.action("finish_sketch")
	frames()
	# The thumbstick goes through all items on the ray (issue 15). A box with a hole has 4 faces on this line.
	cad.exec({"cmd": "new"})
	cad.exec({"cmd": "feature.add", "type": "box", "x": "40", "y": "40", "z": "20", "op": "new"})
	cad.exec({"cmd": "feature.add", "type": "cylinder", "radius": "5", "height": "40", "op": "cut"})
	ui.sync()
	await solid("box with a hole")
	ui.part.action("select")
	var found: Array[Dictionary] = ui.part.pick._all_on_ray(Vector3(1, -200, 10), Vector3(0, 1, 0), "face?")
	check(found.size() == 3 or found.size() == 4, "faces on the ray: %s" % [found])
	check(ui.part.pick._all_hits(Vector3(1, -200, 10), Vector3(0, 1, 0)).size() == 4, "4 surfaces on the ray")
	await change_elements()
	await planes()
	await pull_faces()
	await names()
	tool_during_pull()
	await files()
	await letters()
	await arcs_in_chain()
	await pull_elements()
	await sketch_copies()
	await sketch_areas()
	await sketch_corners()
	await reference_sizes()
	await plane_of_sketch()
	await thin_walls()
	await more_shapes()
	await point_pattern()
	await shape_planes()
	await snap_to_solid()
	await lesson()
	await marker()
	await draft_and_thread()
	await typed_and_solid()
	marks()
	await sketch_on_scan()
	await from_scan()
	await cancel_pad()
	await hole_on_face()
	await many_edges()
	await positions()
	await pattern_axes()
	await solid_looks()
	await saved_part()
	await downloads()
	await full_task()
	await frame_cost()
	await support_faces()
	await cut_at_sketch()
	await direct_faces()
	await two_directions()
	await nuts()
	await put_on()
	await split_solid()
	await weights()
	await scale_solid()
	await examine_fit()
	await gears()
	await inclined_sides()
	await loft_sections()
	await edge_paths()
	await short_lessons()
	await cut_lines()
	print("%d checks, %d failures" % [count, fails])
	quit(1 if fails > 0 else 0)

## Area of a shape from letters.gd on a base line with this length. Holes have the opposite direction.
func area_of(shape: Dictionary, length: float) -> float:
	var sum := 0.0
	for c: Array in shape["outline"]:
		var a := Vector2(c[0][0], c[0][1])
		var first := a
		for q: Array in c.slice(1):
			var b := Vector2(q[-2], q[-1])
			sum += a.cross(b) * 0.5
			if q.size() == 4:   # Between a curve and its chord: 2/3 of the triangle with the control point.
				var m := Vector2(q[0], q[1])
				sum += (m - a).cross(b - a) / 3.0
			a = b
		sum += a.cross(first) * 0.5
	return absf(sum) * length * length

## A tangent arc in a chain of lines (issue 62).
func arcs_in_chain() -> void:
	cad.exec({"cmd": "new"})
	ui.sync()
	open_sketch()
	var sk: RefCounted = ui.sketch
	ui.action("line")
	stick(Vector2(1, 0))
	check(not sk._arc, "the first part of a chain is a line")
	ui.action("line")
	click2(Vector2(0, 0))
	stick(Vector2(1, 0))
	check(not sk._arc, "an arc needs a line before it")
	if sk.tool != "line":
		ui.action("line")
		click2(Vector2(0, 0))
	click2(Vector2(30, 0))
	for to: Vector2 in [Vector2(45, 15), Vector2(65, 40), Vector2(80, 20)]:   # Left, then right after a line and after an arc
		ui.keypad.close()   # The pad for the last size can be in front of the point.
		stick(Vector2(1, 0))
		check(sk._arc and "Tangent arc" in sk.prompt(), "the thumbstick starts an arc: %s" % sk.prompt())
		aim2(to)
		var a: Vector2 = sk.placed[0]["p"]
		var k: Dictionary = sk._tangent_arc(a, sk.cursor["p"])
		if to.x == 45.0:
			await shot("tangent_arc")
		pull()
		var g: Dictionary = geos()[-1]
		var id := int(g["id"])
		check(g["type"] == "arc" and absf(k["r"] - g["radius"]) < 1e-3 and (k["c"] as Vector2).distance_to(sk.view.point_of({"geo": id, "pos": 3})) < 1e-3, "the preview is the same as the arc: %s, %s" % [k, g["points"]])
		var line: PackedVector2Array = sk.view.lines[id]
		var middle := U.arc_points(k["c"], k["r"], k["a0"], k["sweep"])
		check(U.poly_nearest(line, middle[middle.size() / 2]).distance_to(middle[middle.size() / 2]) < 0.1, "the preview is on the correct side")
		check(not sk._arc and sk.placed.size() == 1 and (sk.placed[0]["p"] as Vector2).distance_to(to) < 0.5, "the chain continues with a line at the end of the arc: %s" % [sk.placed])
		if to.x == 45.0:
			click2(Vector2(45, 30))
	check(cons("tangent").size() == 3 and (sk.view.data["conflicts"] as Array).is_empty(), "three tangents")
	# The radius with the number pad
	click2(Vector2(80, -20))
	stick(Vector2(-1, 0))
	aim2(Vector2(70, -30))
	push("click")
	type("8")
	check(cons("radius").size() == 1 and absf(geos()[-1]["radius"] - 8.0) < 1e-4, "a typed radius: %s" % geos()[-1])
	stick(Vector2(1, 0))
	push("high")
	check(not sk._arc and sk.placed.is_empty(), "B stops the arc and the chain")
	ui.action("undo")
	check(cons("radius").is_empty(), "the arc and its radius are one undo step")

## Moves the hand from one point to a different point while the trigger is held.
func drag2(from: Vector2, to: Vector2, release := true) -> void:
	aim2(from)
	frames(3)
	ui.right.trigger = 1.0
	frames()
	for i in 6:
		aim2(from.lerp(to, (i + 1) / 6.0))
		frames()
	if release:
		ui.right.trigger = 0.0
		frames(2)

## Pull a line or a group, and connect a pulled point (issue 61).
func pull_elements() -> void:
	cad.exec({"cmd": "new"})
	ui.sync()
	open_sketch()
	var sk: RefCounted = ui.sketch
	var add := func(kind: String, p: Array) -> int: return int(ui.exec({"cmd": "sketch.add", "kind": kind, "points": p})["ids"][0])
	var a: int = add.call("line", [[0, 0], [20, 5]])
	var b: int = add.call("line", [[40, 0], [60, 10]])
	var c: int = add.call("circle", [[80, 30], [90, 30]])
	sk.set_tool("select")
	var at := func(g: int, pos: int) -> Vector2: return sk.view.point_of({"geo": g, "pos": pos})
	var start := {"a": at.call(a, 1), "b": at.call(b, 1), "c": at.call(c, 3)}
	drag2(Vector2(10, 2.5), Vector2(15, 32.5))
	check((at.call(a, 1) as Vector2).distance_to(Vector2(5, 30)) < 0.2 and (at.call(a, 2) as Vector2).distance_to(Vector2(25, 35)) < 0.2, "a pulled line moves: %s" % at.call(a, 1))
	check((at.call(b, 1) as Vector2).distance_to(start["b"]) < 1e-6 and sk.selection.is_empty(), "the other lines stay")
	ui.action("undo")
	check((at.call(a, 1) as Vector2).distance_to(start["a"]) < 1e-6, "the movement is one undo step")
	check(ui.sketch.prompt() != "" and ui._toast == "Undo: Move", "the text tells what Undo changed: %s" % ui._toast)
	# All selected elements move. The radius stays.
	sk._select([a, b, c])
	drag2(Vector2(50, 5), Vector2(45, 25))
	for k: Array in [[a, 1, "a"], [b, 1, "b"], [c, 3, "c"]]:
		check((at.call(k[0], k[1]) as Vector2).distance_to(start[k[2]] + Vector2(-5, 20)) < 0.2, "the group moves: %s %s" % [k, at.call(k[0], k[1])])
	check(absf(geos()[2]["radius"] - 10.0) < 1e-6 and sk.selection.size() == 3, "the shape and the selection stay")
	ui.action("undo")
	sk.selection.clear()
	drag2(Vector2(90, 30), Vector2(95, 30))
	check(absf(geos()[2]["radius"] - 15.0) < 0.2 and (at.call(c, 3) as Vector2).distance_to(start["c"]) < 1e-6, "the edge of a circle changes its radius, and the center stays")
	# A pulled point connects.
	var undo_a: Vector2 = at.call(a, 2)
	drag2(Vector2(20, 5), Vector2(40.3, 0.3), false)
	check(sk.cursor["kind"] == 1 and not sk.hits.any(func(h: Dictionary) -> bool: return h["ref"] != null and int(h["ref"]["geo"]) == a), "the snap finds the point of the other line, not the pulled line")
	await shot("pull_point")
	ui.right.trigger = 0.0
	frames(2)
	check(cons("coincident").size() == 1 and (at.call(a, 2) as Vector2).distance_to(Vector2(40, 0)) < 1e-6, "the released point connects: %s" % at.call(a, 2))
	ui.action("undo")
	check(cons("coincident").is_empty() and (at.call(a, 2) as Vector2).distance_to(undo_a) < 1e-6, "one undo removes the movement and the constraint")
	# The start stays on the vertical axis: the line cannot follow fully, and it comes back to the hand.
	var d: int = add.call("line", [[0, -40], [120, -45]])
	ui.exec({"cmd": "sketch.constrain", "type": "vertical", "a": {"geo": d, "pos": 1}, "b": {"geo": -1, "pos": 1}})
	drag2(Vector2(96, -44), Vector2(116, -24), false)
	var q: Vector2 = at.call(d, 1)
	check(absf(q.x) < 1e-6 and absf(q.y + 20.0) < 0.3, "the constraint stays correct during the pull: %s" % q)
	aim2(Vector2(96, -44))
	frames(2)
	ui.right.trigger = 0.0
	frames(2)
	check((at.call(d, 1) as Vector2).distance_to(Vector2(0, -40)) < 0.3, "the line comes back with the hand: %s" % at.call(d, 1))

## Extend, line pattern, copy and turn in a sketch (issue 200).
func sketch_copies() -> void:
	cad.exec({"cmd": "new"})
	ui.sync()
	open_sketch()
	var sk: RefCounted = ui.sketch
	var add := func(kind: String, p: Array) -> Array: return ui.exec({"cmd": "sketch.add", "kind": kind, "points": p})["ids"]
	var at := func(g: int, pos: int) -> Vector2: return sk.view.point_of({"geo": g, "pos": pos})
	var starts := func(p: Vector2) -> int: return sk.view.points.filter(func(q: Dictionary) -> bool: return int(q["pos"]) == 1 and (q["p"] as Vector2).distance_to(p) < 1e-5).size()
	var a := int(add.call("line", [[-40, 0], [-10, 3]])[0])
	add.call("line", [[30, -30], [30, 40]])
	ui.action("trim")
	aim2(Vector2(-15, 2.5))
	ui.right.stick = Vector2(1, 0)
	frames()
	ui.right.stick = Vector2.ZERO
	frames()
	check(sk.tool == "extend" and sk.prompt().begins_with("Extend"), "the thumbstick changes Trim to Extend: %s" % sk.tool)
	aim2(Vector2(-15, 2.5))
	await shot("extend")
	pull()
	check((at.call(a, 2) as Vector2).distance_to(Vector2(30, 7)) < 1e-3 and (at.call(a, 1) as Vector2).distance_to(Vector2(-40, 0)) < 1e-6, "the line goes to the other line: %s" % at.call(a, 2))
	check(cons("point_on").size() == 1, "the end stays on the other line")
	aim2(Vector2(-38, 0))
	check(ui._info.text == "No curve in this direction", "a text tells that there is no curve: %s" % ui._info.text)
	# Line pattern: the direction from two points, the number with the thumbstick, the distance on the pad
	cad.exec({"cmd": "new"})
	ui.sync()
	open_sketch()
	ui.action("linear2d")
	check(ui._toast_bad and sk.tool != "linear2d", "the pattern needs a selection")
	var r: Array = add.call("rect", [[-50, -10], [-40, 0]])
	sk.set_tool("select")
	sk._select(r)
	check(sk.suggestions().has("linear2d") and sk.suggestions().has("turn2d"), "the hand panel shows the copy tools: %s" % [sk.suggestions()])
	ui.action("linear2d")
	click2(Vector2(-50, -10))
	check(sk.placed.size() == 1 and sk.placed[0]["ref"] != null, "the first point is a corner")
	aim2(Vector2(-30, -10))
	ui.right.stick = Vector2(0, 1)
	frames()
	ui.right.stick = Vector2.ZERO
	frames()
	check(sk.copies == 4 and ui._info.text.contains("4 in total"), "the thumbstick changes the number: %s" % ui._info.text)
	await shot("line_pattern")
	pull()
	check(sk.tool == "select" and cons("shifted").size() == 12 and geos().size() == 17, "four copies with one guide line: %d" % geos().size())
	check(ui.keypad.visible and ui.keypad.optional, "the pad offers the distance")
	ui.keypad.enter("25", true)
	ui.keypad.key("ok")
	frames(2)
	check((at.call(r[0], 1) as Vector2).distance_to(Vector2(-50, -10)) < 1e-6 and starts.call(Vector2(25, -10)) == 1, "the distance moves the copies, and the first shape stays")
	check(ui.sketch.view.data["conflicts"].is_empty() and ui.sketch.view.data["redundant"].is_empty(), "the pattern has no conflict")
	ui.action("undo")
	ui.action("undo")
	check(geos().size() == 4, "one undo removes the pattern: %d" % geos().size())
	# Copy: from a corner to a snap point. The tool stays on.
	var l := int(add.call("line", [[20, 20], [50, 30]])[0])
	sk._select(r)
	ui.action("copy2d")
	click2(Vector2(-50, -10))
	aim2(Vector2(20, 20))
	await shot("copy")
	pull()
	check(geos().size() == 9 and sk.tool == "copy2d" and sk.placed.size() == 1, "the copy is there, and the tool stays on")
	ui.exec({"cmd": "sketch.drag", "geo": l, "pos": 1, "to": [22, 24]})
	check(starts.call(Vector2(22, 24)) == 2, "the copy is connected to the snap point")
	aim2(Vector2(-50, 30))
	push("click")
	check(ui.keypad.visible, "the thumbstick push asks for the distance")
	ui.keypad.enter("50", true)
	ui.keypad.key("ok")
	frames(2)
	check(geos().size() == 13 and starts.call(Vector2(-50, 40)) == 1, "a copy at an exact distance: %d" % geos().size())
	push("high")
	check(sk.placed.is_empty() and sk.tool == "copy2d", "B removes the first point")
	# Turn: with the hand and with the pad
	sk.selection.clear()
	sk._select(r)
	ui.action("turn2d")
	click2(Vector2(-50, -10))
	click2(Vector2(-40, -10))
	aim2(Vector2(-50, 0.4))
	await shot("turn")
	pull()
	check((at.call(r[0], 2) as Vector2).distance_to(Vector2(-50, 0)) < 1e-3 and sk.selection.size() == 4 and sk.tool == "select", "the hand turns the shape by 90 degrees: %s" % at.call(r[0], 2))
	ui.action("turn2d")
	click2(Vector2(-50, -10))
	push("click")
	ui.keypad.enter("-90", true)
	ui.keypad.key("ok")
	frames(2)
	check((at.call(r[0], 2) as Vector2).distance_to(Vector2(-40, -10)) < 1e-3, "the pad turns the shape back: %s" % at.call(r[0], 2))
	check(ui.sketch.view.data["conflicts"].is_empty() and ui.sketch.view.data["redundant"].is_empty(), "the copies have no conflict")

## A pad and a cut with only some shapes of a sketch (issue 187).
## Round and cut corners: one corner, and all corners in one step (issue 221).
func sketch_corners() -> void:
	cad.exec({"cmd": "new"})
	ui.sync()
	open_sketch()
	var sk: RefCounted = ui.sketch
	var arcs := func() -> Array: return geos().filter(func(g: Dictionary) -> bool: return g["type"] == "arc")
	var l: Array = ui.exec({"cmd": "sketch.add", "kind": "rect_center", "points": [[0, 0], [30, 20]]})["ids"]
	ui.action("select_all")
	check(sk.suggestions().has("corner") and sk.suggestions().has("turn2d"), "the hand panel shows the tool for all corners: %s" % [sk.suggestions()])
	ui.action("corner")
	check(ui.keypad.blocks() and ui.keypad.title.contains("each corner"), "the pad asks for one radius: %s" % ui.keypad.title)
	type("4")
	check(arcs.call().size() == 4 and cons("radius").size() == 1 and cons("equal").size() >= 3, "four round corners have one radius: %d" % arcs.call().size())
	await shot("round_corners")
	ui.exec({"cmd": "sketch.set_value", "constraint": cons("radius")[0]["id"], "expr": "6"})
	check(arcs.call().all(func(g: Dictionary) -> bool: return absf(float(g["radius"]) - 6.0) < 1e-6), "one change sets all corners")
	ui.exec({"cmd": "undo"})
	ui.exec({"cmd": "undo"})
	check(arcs.call().is_empty() and st()["sketches"].values()[0]["constraints"].size() > 0, "one undo step removes the four corners")
	# One corner, with one pull of the trigger.
	ui.action("cut_corner")
	var tip: Vector2 = sk.view.point_of({"geo": l[0], "pos": 2})
	aim2(tip)
	pull()
	check(ui.keypad.blocks() and not ui.keypad.title.contains("each"), "one corner is sufficient: %s" % ui.keypad.title)
	type("5")
	check(cons("distance").size() == 1 and geos().filter(func(g: Dictionary) -> bool: return (g["points"][0]["p"] as Array).size() == 2 and absf(U.v2(g["points"][0]["p"]).distance_to(U.v2(g["points"][mini(1, g["points"].size() - 1)]["p"])) - 5.0 * sqrt(2.0)) < 1e-4).size() == 1, "the corner is cut")
	await shot("cut_corner")
	# Two lines that do not touch
	sk._select([l[0], l[2]])
	check(not sk.suggestions().has("corner"), "no corner tool for lines that do not touch")
	ui.action("corner")
	check(not ui.keypad.blocks() and ui._toast_bad, "the app tells that the lines do not touch: %s" % ui._toast)
	# A line that closes an arc
	ui.exec({"cmd": "sketch.delete", "ids": geos().map(func(g: Dictionary) -> int: return g["id"])})
	ui.exec({"cmd": "sketch.add", "kind": "arc_center", "points": [[0, 0], [20, 0], [-20, 0]]})
	ui.exec({"cmd": "sketch.add", "kind": "line", "points": [[20, 0], [-20, 0]]})
	sk._select(sk.view.lines.keys())
	check(sk.suggestions().has("corner"), "the tool operates on a line and an arc: %s" % [sk.suggestions()])
	ui.action("corner")
	type("3")
	check(arcs.call().size() == 3, "the two corners are round: %d %s" % [arcs.call().size(), ui._toast])
	await shot("round_arc")
	sk._select(sk.view.lines.keys())
	check(not sk.suggestions().has("corner"), "a round corner is not a corner")
	check(Actions.phrases(true)["fillet"] == "corner" and Actions.phrases(false)["fillet"] == "fillet", "\"Fillet\" operates in a sketch too")

## Walls and ribs from an open line (issue 233)
func thin_walls() -> void:
	var enter := func(v: String) -> void:
		check(ui.keypad.visible, "the pad is open for %s" % v)
		ui.keypad.text = v
		ui.keypad.key("ok")
		frames(2)
	ui.part.cancel()
	ui.table.visible = false
	cad.exec({"cmd": "new"})
	cad.exec({"cmd": "sketch.begin", "plane": "XY"})
	cad.exec({"cmd": "sketch.add", "kind": "line", "points": [[0, 0], [30, 0]]})
	cad.exec({"cmd": "sketch.add", "kind": "line", "points": [[30, 0], [30, 20]], "refs": [{"geo": 1, "pos": 2, "kind": 1}, null]})
	cad.exec({"cmd": "sketch.close"})
	ui.sync()
	await solid_any()
	ui.part.select_sketch(1)
	check("wall" in ui.part.suggestions() and not "rib" in ui.part.suggestions(), "the hand panel has the wall: %s" % [ui.part.suggestions()])
	# Pad finds the open ends and offers a wall.
	ui.action("pad")
	check(ui.table.visible and ui.part.tool == "select", "the app offers a wall")
	await shot("wall_offer")
	press_item(ui.table, "answer:0")
	enter.call("2")
	check(ui.part.tool == "pad" and ui.part.want() == "pull" and ui.part._wall.size() == 6, "the pull shows the wall: %s %d" % [ui.part.want(), ui.part._wall.size()])
	await shot("wall_pull")
	ui.right.stick = Vector2(1, 0)
	frames(2)
	ui.right.stick = Vector2.ZERO
	frames(1)
	check(ui.part.wall_side == "one" and "one side" in ui.part.prompt(), "the thumbstick changes the side: %s %s" % [ui.part.wall_side, ui.part.prompt()])
	ui.part.next()
	enter.call("10")
	await solid("a wall")
	var f: Dictionary = st()["features"][-1]
	check(f["type"] == "pad" and f.get("thin", "") == "2" and f.get("thin_side", "") == "one", "the pad has a thickness: %s" % [f])
	check(absf(volume() - 960.0) < 0.5 or absf(volume() - 1040.0) < 0.5, "volume of the wall: %f" % volume())
	var pad := int(f["id"])
	ui._shown = pad
	ui._show_table("feature")
	await shot("wall_table")
	press_item(ui.table, "wall_side")
	press_item(ui.table, "wall_side")
	check(ui._feature(pad).get("thin_side", "") == "both", "the table changes the side")
	press_item(ui.table, "size:thin")
	enter.call("3")
	await solid("a wall of 3 mm")
	check(absf(volume() - 1500.0) < 0.5, "volume with 3 mm: %f" % volume())
	# The tool "Thin wall" with a closed shape. A thickness that is too large gives an error, and the pad opens again.
	ui.table.visible = false
	cad.exec({"cmd": "sketch.begin", "plane": "XY"})
	cad.exec({"cmd": "sketch.add", "kind": "circle", "points": [[60, 0], [70, 0]]})
	cad.exec({"cmd": "sketch.close"})
	ui.sync()
	var ring := int(st()["features"][-1]["id"])
	ui.part.select_sketch(ring)
	ui.action("wall")
	ui.part.wall_side = "both"
	enter.call("30")
	check(ui.keypad.visible and "too large" in ui._toast, "the thickness is too large: " + ui._toast)
	enter.call("2")
	check(ui.part.want() == "pull" and ui.part._wall.size() == 2, "a ring has two circles: %d" % ui.part._wall.size())
	ui.part.op = "new"
	ui.part.next()
	enter.call("10")
	await solid("a tube")
	check(absf(volume() - 1500.0 - 400.0 * PI) < 5.0, "volume with a tube: %f" % volume())
	# Pad with a closed shape: the hand panel changes it to a wall.
	ui.part.select_sketch(ring)
	ui.action("pocket")
	check(ui.part.want() == "pull" and "wall" in ui.part.suggestions(), "the panel has the wall during the pull")
	ui.action("wall")
	enter.call("1")
	check(ui.part.tool == "pocket" and ui.part.data.get("thin", "") == "1", "the pocket is a groove now")
	push("high")
	# A rib between a plate and a wall
	cad.exec({"cmd": "new"})
	cad.exec({"cmd": "feature.add", "type": "box", "x": "40", "y": "30", "z": "5", "op": "new", "at": [20, 0, 0]})
	cad.exec({"cmd": "feature.add", "type": "box", "x": "5", "y": "30", "z": "40", "op": "add", "at": [2.5, 0, 0]})
	cad.exec({"cmd": "sketch.begin", "plane": "XZ"})
	cad.exec({"cmd": "sketch.add", "kind": "line", "points": [[25, 10], [10, 25]]})
	cad.exec({"cmd": "sketch.close"})
	ui.sync()
	await solid("a plate with a wall")
	var full := volume()
	ui.part.select_sketch(int(st()["features"][-1]["id"]))
	check("rib" in ui.part.suggestions(), "the hand panel has the rib")
	ui.action("rib")
	enter.call("4")
	await solid("a rib")
	check(absf(volume() - full - 1250.0) < 1.0, "volume of the rib: %f" % (volume() - full))
	check(ui.table.visible and ui._feature(ui._shown).get("type") == "rib", "the table of the rib is open")
	await shot("rib")
	ui.table.visible = false
	errors.clear()

## A box at an angle, a curved slot, and a closed spline (issue 244)
func more_shapes() -> void:
	var enter := func(v: String) -> void:
		check(ui.keypad.visible, "the pad is open for %s" % v)
		ui.keypad.text = v
		ui.keypad.key("ok")
		frames(2)
	ui.part.cancel()
	ui.table.visible = false
	cad.exec({"cmd": "new"})
	ui.sync()
	open_sketch()
	var s = ui.sketch
	s.auto_snap = false
	var geos := func() -> Array: return st()["sketches"][str(ui.active)]["geos"]
	# A box at an angle: the sizes are typed, and the direction is from the pointer.
	ui.action("rect3")
	click2(Vector2(0, 0))
	aim2(Vector2(30, 40))
	await shot("rect3_side")
	s.next()
	enter.call("50")
	aim2(Vector2(0, 40))
	await shot("rect3")
	s.next()
	enter.call("20")
	check(geos.call().size() == 4, "a box at an angle: %d" % geos.call().size())
	check(absf(s._length({"geo": geos.call()[0]["id"], "pos": 0}) - 50.0) < 1e-4 and absf(s._length({"geo": geos.call()[1]["id"], "pos": 0}) - 20.0) < 1e-4, "the box has its sizes")
	ui.exec({"cmd": "undo"})
	check(geos.call().is_empty(), "one step of undo removes the box")
	# A curved slot of more than 180 degrees, clockwise
	ui.action("arc_slot")
	click2(Vector2(0, 0))
	click2(Vector2(40, 0))
	for a in [-60, -120, -170, -200, -230]:
		aim2(Vector2.from_angle(deg_to_rad(a)) * 40.0)
		frames(1)
	check(absf(rad_to_deg(s._swept) + 230.0) < 1.0, "the angle follows the pointer: %f" % rad_to_deg(s._swept))
	click2(Vector2.from_angle(deg_to_rad(-230)) * 40.0)
	aim2(Vector2(0, -46))
	await shot("arc_slot")
	click2(Vector2(0, -46))
	check(geos.call().size() == 4 and absf(s.view.radius_of(int(geos.call()[1]["id"])) - 6.0) < 0.2, "a curved slot: %s" % [geos.call().map(func(g: Dictionary) -> Variant: return g.get("radius"))])
	check(ui.keypad.visible, "the pad offers the width")
	enter.call("10")
	check(absf(s.view.radius_of(int(geos.call()[1]["id"])) - 5.0) < 1e-4, "the typed width sets the slot")
	ui.exec({"cmd": "sketch.delete", "ids": geos.call().map(func(g: Dictionary) -> int: return int(g["id"]))})
	ui.sync()
	ui.action("arc_slot")
	click2(Vector2(0, 0))
	aim2(Vector2(20, 0))
	for v: String in ["30", "270", "8"]:
		s.next()
		enter.call(v)
	check(geos.call().size() == 4 and absf(s.view.radius_of(int(geos.call()[0]["id"])) - 34.0) < 1e-3, "a curved slot from typed sizes")
	ui.exec({"cmd": "sketch.delete", "ids": geos.call().map(func(g: Dictionary) -> int: return int(g["id"]))})
	ui.sync()
	# A closed spline
	s.auto_snap = true
	ui.action("spline")
	for q: Vector2 in [Vector2(-30, 0), Vector2(0, 30), Vector2(30, 0)]:
		click2(q)
	aim2(Vector2(3, -28))
	click2(Vector2(0, -30))
	aim2(Vector2(-30.5, 0.5))
	await shot("spline_close")
	pull()
	check(geos.call().size() == 1 and s.placed.is_empty() and s.view.closed, "the spline is closed")
	var error := func(ps: PackedVector2Array, closed: bool, line: Array) -> float:   # The preview and the curve must be the same.
		var most := 0.0
		for q in U.spline_points(ps, closed):
			most = maxf(most, U.poly_nearest(PackedVector2Array(line.map(U.v2)), q).distance_to(q))
		return most
	check(error.call(PackedVector2Array([Vector2(-30, 0), Vector2(0, 30), Vector2(30, 0), Vector2(0, -30), Vector2(-30, 0)]), true, geos.call()[0]["line"]) < 0.1, "the preview of a closed spline is correct")
	var open := PackedVector2Array([Vector2(100, 0), Vector2(110, 25), Vector2(150, 30), Vector2(160, 5), Vector2(190, 12)])
	ui.exec({"cmd": "sketch.add", "kind": "spline", "points": Array(open).map(U.arr)})
	check(error.call(open, false, geos.call()[1]["line"]) < 0.1, "the preview of an open spline is correct")
	ui.exec({"cmd": "undo"})
	ui.sync()
	# Add and remove its points.
	s.selection.assign([{"geo": int(geos.call()[0]["id"]), "pos": 0}])
	check("spline_points" in s.suggestions(), "the hand panel offers the points of the spline: %s" % [s.suggestions()])
	ui.action("spline_points")
	var l: Array = geos.call()[0]["line"]
	aim2(U.v2(l[l.size() / 8]))
	await shot("spline_add")
	pull()
	check(geos.call()[0]["points"].size() == 6, "a new point: %d" % geos.call()[0]["points"].size())
	aim2(U.v2(geos.call()[0]["points"][2]["p"]))
	await shot("spline_remove")
	pull()
	check(geos.call()[0]["points"].size() == 5, "a point is gone")
	aim2(Vector2(0, 0))
	pull()
	check(geos.call()[0]["points"].size() == 5, "the origin is not a point of the spline")
	ui.action("finish_sketch")
	await solid_any()
	ui.part.select_sketch(ui.part.sketches.keys()[0])
	check("pad" in ui.part.suggestions(), "Pad can use the closed spline")
	# Trim removes a part of an ellipse.
	cad.exec({"cmd": "new"})
	ui.sync()
	open_sketch()
	s = ui.sketch
	ui.exec({"cmd": "sketch.add", "kind": "ellipse", "points": [[0, 0], [40, 0]], "radius": "20"})
	ui.exec({"cmd": "sketch.add", "kind": "line", "points": [[-60, 8], [60, 8]]})
	ui.sync()
	ui.action("trim")
	click2(Vector2(0, -20))
	check(s.view.open_ends().size() == 4, "the part and the line have open ends: %d" % s.view.open_ends().size())
	click2(Vector2(-55, 8))
	click2(Vector2(55, 8))
	check(s.view.closed and s.view.open_ends().is_empty(), "the part of the ellipse and the line are closed")
	await shot("ellipse_part")
	ui.action("select")
	check(s._chain(1).size() == 2, "the line continues the part of the ellipse")
	# Tangent uses the common end of two selected curves.
	cad.exec({"cmd": "new"})
	ui.sync()
	open_sketch()
	s = ui.sketch
	ui.exec({"cmd": "sketch.add", "kind": "spline", "points": [[-40, 0], [-20, 20], [0, 0]]})
	ui.exec({"cmd": "sketch.add", "kind": "line", "points": [[0, 0], [40, 10]], "refs": [{"geo": 1, "pos": 2, "kind": 1}, null]})
	ui.sync()
	s.selection.assign([{"geo": 1, "pos": 0}, {"geo": 2, "pos": 0}])
	check("tangent" in s.suggestions(), "the panel shows Tangent for a spline and a line")
	ui.action("tangent")
	check(cons("tangent").size() == 1 and int(cons("tangent")[0]["b"]["pos"]) == 2, "the spline is tangent at its end: %s" % [errors])
	errors.clear()

## Copies of a feature at each point of a sketch (issue 243)
func point_pattern() -> void:
	cad.exec({"cmd": "new"})
	ui.sync()
	cad.exec({"cmd": "feature.add", "type": "box", "at": [0, 0, 0], "x": "80", "y": "60", "z": "5", "op": "new"})
	var pin: Dictionary = cad.exec({"cmd": "feature.add", "type": "cylinder", "at": [10, 10, 5], "radius": "3", "height": "8", "op": "add"})
	await solid("a plate with a pin")
	var id: int = int(cad.exec({"cmd": "sketch.begin", "plane": "XY", "offset": "5"})["sketch"])
	for q: Array in [[25, 18], [10, 10], [-20, 20]]:
		cad.exec({"cmd": "sketch.add", "kind": "point", "points": [q]})
	cad.exec({"cmd": "sketch.add", "kind": "circle", "points": [[-25, -15]], "radius": "4"})
	ui.sync()
	ui.action("finish_sketch")
	await solid_any()
	var before := volume()
	var one := PI * 9.0 * 8.0
	ui.part.copy("points3d", [int(pin["feature"])] as Array[int])
	check(ui.part.want() == "base" and int(ui.part.data["sketch"]) == id, "Point pattern uses the only sketch, and asks for the point of the first shape: " + ui.part.want())
	ui.view.fit(Vector3(0, 0, 5), 120.0, ui.head)
	ui.view.finish()
	frames(3)
	check(ui.part._nearest_place() == 2, "the nearest point is the one below the pin: %d" % ui.part._nearest_place())
	aim3(Vector3(-20, 20, 5))
	check(ui.part.hover != null and ui.part.hover.get("geo") == 3, "a point is below the pointer: %s" % [ui.part.hover])
	await shot("point_pattern_base")
	push("low")
	await solid("point pattern")
	check(absf(volume() - before - 3.0 * one) < 6.0, "three more pins: %f, correct %f" % [volume() - before, 3.0 * one])
	var f: Dictionary = st()["features"][-1]
	check(f["type"] == "point_pattern" and int(f.get("base", 0)) == 2, "the pattern keeps its first point: %s" % [f])
	ui._shown = int(f["id"])
	ui._show_table("feature")
	frames(2)
	await shot("point_pattern")
	press_item(ui.table, "base_point")
	check(ui.part.want() == "base", "the table starts the selection of a different point")
	aim3(Vector3(25, 18, 5))
	pull()
	await solid("a different first point")
	check(int(st()["features"][-1].get("base", 0)) == 1, "the pattern has a different first point: %s" % [st()["features"][-1]])
	ui._shown = int(pin["feature"])
	ui._show_table("feature")
	frames(2)
	await shot("copy_buttons")
	ui.table.visible = false
	# One point is not sufficient.
	id = int(cad.exec({"cmd": "sketch.begin", "plane": "XY"})["sketch"])
	cad.exec({"cmd": "sketch.add", "kind": "point", "points": [[5, 5]]})
	ui.sync()
	ui.action("finish_sketch")
	ui.part.copy("points3d", [int(pin["feature"])] as Array[int])
	ui.part._take({"kind": "sketch", "id": id})
	check(ui.part.want() == "places", "a sketch with one point gives an instruction")
	ui.part.cancel()
	errors.clear()

## A different plane for a finished sketch, and a copy of a sketch (issue 232)
func plane_of_sketch() -> void:
	cad.exec({"cmd": "new"})
	cad.exec({"cmd": "sketch.begin", "plane": "XY"})
	cad.exec({"cmd": "sketch.add", "kind": "rect", "points": [[0, 0], [30, 20]]})
	cad.exec({"cmd": "sketch.close"})
	var first := int(cad.exec({"cmd": "feature.add", "type": "pad", "sketch": 1, "length": "10"})["feature"])
	ui.sync()
	await solid("pad for a new plane")
	check("change_plane" in Actions.phrases(false).values() and Actions.phrases(false).get("move sketch") == "change_plane", "the user can say the tool names")
	ui.part.sel.clear()
	# Copy the sketch on the top of the pad. The thumbstick selects the type of copy.
	ui.action("copy_sketch")
	frames(1)
	check(ui.part.want() == "sketch_any" and ui.part.sketches[1].visible, "the used sketch is visible for the selection")
	ui.part._take({"kind": "sketch", "id": 1})
	check(ui.part.want() == "plane" and "Independent" in ui.part.prompt(), "the second step is the plane: " + ui.part.prompt())
	ui.part.op = "follow"
	await shot("copy_sketch")
	var top := 0
	for n in range(1, 7):
		if cad.exec({"cmd": "face_info", "body": first, "face": n}).get("normal", [0, 0, 0])[2] > 0.9:
			top = n
	ui.part._take({"kind": "face", "body": first, "n": top})
	var copy := int(st()["features"][-1]["id"])
	check(ui.part.tool == "select" and int(ui._feature(copy).get("follows", 0)) == 1 and ui.active == 0, "the copy follows the first sketch: %s" % [ui._feature(copy)])
	check(ui.table.visible and ui._shown == copy, "the table shows the new sketch")
	await shot("copy_table")
	ui.part.open_sketch(copy)
	check(ui.active == 1 and "follows" in ui._toast, "the app opens the first sketch: " + ui._toast)
	ui.exec({"cmd": "sketch.close"})
	ui._shown = copy
	ui._show_table("feature")
	press_item(ui.table, "release")
	check(int(ui._feature(copy).get("follows", 0)) == 0, "the copy is independent now")
	press_item(ui.table, "plane_turn")
	press_item(ui.table, "plane_over")
	check(int(ui._feature(copy).get("turn", 0)) == 90 and ui._feature(copy).get("over", false), "the sketch turned and turned over: %s" % [ui._feature(copy)])
	press_item(ui.table, "size:offset")
	check(ui.keypad.visible, "the pad opens for the distance")
	ui.keypad.text = "7"
	ui.keypad.key("ok")
	frames(2)
	await solid("the copy at a distance")
	check(str(ui._feature(copy).get("offset", "")) == "7", "the distance: %s" % [ui._feature(copy)])
	# Change the plane of the first sketch. The pad follows it.
	var full := volume()
	ui.table.visible = false
	ui.part.select_sketch(1)
	check("change_plane" in ui.part.suggestions(), "the hand panel has the tool: %s" % [ui.part.suggestions()])
	ui.action("change_plane")
	check(ui.part.want() == "plane" and int(st()["show_before"]) == 1, "the model shows the part before the sketch")
	await solid_any()
	check(ui.part.bodies.is_empty(), "the pad is not visible")
	push("high")
	check(ui.part.tool == "select" and int(st()["show_before"]) == 0, "B stops the tool")
	ui.part.select_sketch(1)
	ui.action("change_plane")
	ui.part._take({"kind": "plane", "plane": "XZ"})
	check(ui.part.tool == "select" and int(st()["show_before"]) == 0 and ui._feature(1).get("plane") == "XZ", "the sketch has a new plane: " + ui._toast)
	await solid("the pad on the new plane")
	check(absf(volume() - full) < 1.0 and absf((ui.part.bodies[first]["node"] as MeshInstance3D).get_aabb().size.y - 10.0) < 0.1, "the pad moved: %s" % (ui.part.bodies[first]["node"] as MeshInstance3D).get_aabb())
	await shot("plane_table")
	# The face of a sketch is lost. The panel offers the tool, and the tool uses this sketch.
	cad.exec({"cmd": "feature.add", "type": "box", "x": "5", "y": "5", "z": "5", "op": "new", "at": [60, 0, 0]})
	ui.sync()
	await solid("a second solid")
	var box_ := int(st()["features"][-1]["id"])
	var lost := int(cad.exec({"cmd": "sketch.begin", "body": box_, "face": 1})["sketch"])
	cad.exec({"cmd": "sketch.add", "kind": "circle", "points": [[0, 0], [1, 0]]})
	cad.exec({"cmd": "sketch.close"})
	cad.exec({"cmd": "feature.suppress", "feature": box_, "on": true})
	await solid_any()
	ui.sync()
	ui.part.cancel()
	ui.part.sel.clear()
	ui.table.visible = false
	check(ui.part._lost_sketch() == lost and ui.part.suggestions()[0] == "change_plane", "the panel offers a new plane: %s %s" % [ui._feature(lost).get("error", ""), ui.part.suggestions()])
	ui.action("change_plane")
	check(ui.part.want() == "plane" and int(ui.part.data["feature"]) == lost, "the tool uses the lost sketch")
	ui.part._take({"kind": "plane", "plane": "XY"})
	await solid_any()
	ui.sync()
	check(str(ui._feature(lost).get("error", "")) == "" and ui.part._lost_sketch() == 0, "the sketch is correct again: %s" % [ui._feature(lost)])
	ui._show_table("history")
	await shot("history_planes")
	ui.table.visible = false
	errors.clear()

## A dimension that only shows its value (issue 229).
func reference_sizes() -> void:
	cad.exec({"cmd": "new"})
	ui.sync()
	open_sketch()
	var sk: RefCounted = ui.sketch
	var l: Array = ui.exec({"cmd": "sketch.add", "kind": "rect", "points": [[0, 0], [30, 40]]})["ids"]
	var pick := func(id: int) -> void: sk.selection.assign([{"constraint": id}])
	for i: int in 2:
		ui.exec({"cmd": "sketch.constrain", "type": "distance", "a": {"geo": l[i], "pos": 0}, "expr": ["30", "40"][i]})
	# A size that the sketch has already
	sk.selection.assign([{"geo": l[0], "pos": 1}, {"geo": l[1], "pos": 2}])
	ui.sketch._ask_dimension(sk.selection.duplicate())
	check(ui.keypad.text == "50", "the pad shows the present distance: %s" % ui.keypad.text)
	ui.keypad.key("ok")
	frames()
	var refs := func() -> Array: return st()["sketches"].values()[0]["constraints"].filter(func(k: Dictionary) -> bool: return k["reference"])
	check(refs.call().size() == 1 and absf(refs.call()[0]["value"] - 50.0) < 1e-6 and not ui._toast_bad, "the app adds a reference: %s" % ui._toast)
	var text := func(id: int) -> String: return sk.view.tags.filter(func(t: Dictionary) -> bool: return t["id"] == id)[0]["text"]
	var id: int = refs.call()[0]["id"]
	check(text.call(id) == "(50)", "a reference has parentheses: %s" % text.call(id))
	sk.edit_constraint(id)
	check(not ui.keypad.blocks(), "a reference has no pad")
	pick.call(id)
	check(sk.suggestions() == ["make_variable", "reference", "delete"], "the hand panel for a reference: %s" % [sk.suggestions()])
	ui.action("make_variable")
	type("diag")
	check(text.call(id) == "(diag = 50)", "a reference with a name: %s" % text.call(id))
	await shot("reference")
	check(ui.questions._names().is_empty() and ui.state["sizes"].size() == 1, "this sketch cannot use its own result")
	# A dimension becomes a reference, and back
	var d: int = st()["sketches"].values()[0]["constraints"].filter(func(k: Dictionary) -> bool: return k["expr"] == "40")[0]["id"]
	pick.call(d)
	ui.action("reference")
	frames()
	check(refs.call().size() == 2 and text.call(d) == "(40)", "the dimension is a reference: %s" % ui._toast)
	pick.call(d)
	ui.action("reference")
	frames()
	check(refs.call().size() == 1 and text.call(d) == "40", "the dimension controls the sketch again: %s %d %s %s" % [text.call(d), refs.call().size(), ui._toast, sk.selection])
	# With selected elements
	sk.selection.clear()
	sk._select([l[2]])
	ui.action("reference")
	check(refs.call().size() == 2, "a reference for the selected line")
	ui.action("finish_sketch")
	frames()
	check(ui.questions._names().size() == 1, "a feature can use the name")
	ui.action("variables")
	await shot("reference_table")
	ui.table.visible = false
	ui.exec({"cmd": "feature.add", "type": "pad", "sketch": int(st()["sketches"].keys()[0]), "length": "diag/10"})
	await solid("a pad with the length of a reference")
	check(absf(volume() - 30 * 40 * 5) < 0.1, "the pad uses the size: %f %s %s" % [volume(), errors, ui._toast])

func sketch_areas() -> void:
	cad.exec({"cmd": "new"})
	ui.sync()
	cad.exec({"cmd": "sketch.begin", "plane": "XY"})
	cad.exec({"cmd": "sketch.add", "kind": "rect", "points": [[-30, -20], [30, 20]]})
	cad.exec({"cmd": "sketch.add", "kind": "line", "points": [[0, -20], [0, 20]]})
	cad.exec({"cmd": "sketch.add", "kind": "circle", "points": [[15, 0], [20, 0]]})
	cad.exec({"cmd": "sketch.close"})
	ui.sync()
	frames()
	var p: RefCounted = ui.part
	var id: int = p.sketches.keys()[0]
	ui.action("fit_view")
	ui.view.finish()
	p.select_sketch(id)
	check(p.suggestions().has("areas"), "the hand panel shows the tool: %s" % [p.suggestions()])
	ui.action("areas")
	aim3(Vector3(-15, 5, 0))
	pull()
	check(p.want() == "area?" and p.picks.size() == 1, "one shape is selected: %s" % [p.picks])
	aim3(Vector3(25, 15, 0))
	pull()
	aim3(Vector3(15, 1, 0))
	await shot("areas")
	pull()
	check(p.picks.size() == 3, "three shapes are selected")
	pull()
	aim3(Vector3(-15, 5, 0))
	pull()
	check(p.picks.size() == 1, "a second pull removes a shape")
	check(p.suggestions().has("pad"), "the hand panel shows the tools for the shapes")
	ui.action("pad")
	check(p.want() == "pull" and p.data["areas"].size() == 1, "Pad uses the selected shape: %s" % [p.data])
	await shot("areas_pad")
	push("click")
	type("10")
	await solid("a pad of one shape")
	var ring := 30.0 * 40.0 - PI * 25.0
	check(absf(volume() - ring * 10.0) < 10.0, "the half with the hole has a height of 10: %f" % volume())
	check(errors.is_empty() and p._shapes.is_empty(), "no error: %s" % [errors])
	# The same sketch in a second pad. 
	ui.action("pad")
	aim3(Vector3(-30, 0, 0))
	p._take({"kind": "sketch", "id": id})
	check(p.tool == "areas" and not ui._toast_bad, "the line that divides the box has free ends, so the app asks for the shapes: %s" % p.tool)
	aim3(Vector3(-15, 5, 0))
	pull()
	push("low")
	check(p.tool == "pad" and p.want() == "pull" and p.data["areas"].size() == 1, "A goes back to Pad: %s %s" % [p.tool, p.data])
	push("click")
	type("4")
	await solid("the second pad")
	check(absf(volume() - ring * 10.0 - 1200.0 * 4.0) < 10.0, "two heights from one sketch: %f" % volume())
	var pads: Array = st()["features"].filter(func(f: Dictionary) -> bool: return f["type"] == "pad")
	check(pads.size() == 2 and int(pads[1].get("area_count", 0)) == 1, "the state gives the number of shapes")
	# Change the shapes of the finished pad
	pick_face(Vector3(-15, 5, 100), Vector3(0, 0, -1))
	check(p.selected_feature() == int(pads[1]["id"]) and p.suggestions().has("areas"), "a face of the pad gives the tool: %s" % [p.suggestions()])
	ui.action("edit_feature")
	await shot("areas_table")
	ui._on_table("shapes")
	check(p.want() == "area?" and p.picks.size() == 1 and p.changing(), "the shape of the pad is selected: %s %s" % [p.picks, ui._toast])
	await solid_any()
	check(p.want() == "area?" and p.picks.size() == 1, "the selection stays when the earlier solid comes")
	aim3(Vector3(15, 1, 0))
	pull()
	push("low")
	check(p.tool == "select" and not ui._toast_bad, "A completes the change: %s" % ui._toast)
	await solid("the pad with two shapes")
	check(absf(volume() - ring * 10.0 - 1200.0 * 4.0 - PI * 25.0 * 4.0) < 10.0, "the pad now fills the hole too: %f" % volume())
	ui.action("undo")
	check(ui._toast.begins_with("Undo: Pad"), "the text of Undo: %s" % ui._toast)
	await solid("undo")
	# A sketch with open ends and one closed shape
	cad.exec({"cmd": "new"})
	cad.exec({"cmd": "sketch.begin", "plane": "XY"})
	cad.exec({"cmd": "sketch.add", "kind": "rect", "points": [[-30, -20], [30, 20]]})
	cad.exec({"cmd": "sketch.add", "kind": "line", "points": [[0, -20], [0, 35]]})
	cad.exec({"cmd": "sketch.close"})
	ui.sync()
	id = p.sketches.keys()[0]
	check(not p.sketches[id].closed, "the sketch has open ends")
	p.select_sketch(id)
	ui.action("pad")
	check(p.tool == "areas", "the app asks for the shapes: %s" % p.tool)
	push("low")
	check(p.tool == "areas" and ui._toast_bad, "without a shape, the tool does not continue")
	aim3(Vector3(-15, 5, 0))
	pull()
	push("low")
	check(p.tool == "pad" and p.want() == "pull", "Pad continues: %s" % ui._toast)
	push("click")
	type("5")
	await solid("a pad from an open sketch")
	check(absf(volume() - 1200.0 * 5.0) < 1.0, "the volume of one half: %f" % volume())
	# A closed sketch uses all shapes. The user can open the shapes from the pull step.
	cad.exec({"cmd": "new"})
	cad.exec({"cmd": "sketch.begin", "plane": "XY"})
	cad.exec({"cmd": "sketch.add", "kind": "rect", "points": [[-30, -20], [30, 20]]})
	cad.exec({"cmd": "sketch.add", "kind": "rect", "points": [[-10, -10], [10, 10]]})
	cad.exec({"cmd": "sketch.close"})
	ui.sync()
	p.select_sketch(p.sketches.keys()[0])
	ui.action("pad")
	check(p.want() == "pull" and p.suggestions() == ["wall", "areas", "taper"], "the hand panel shows the shapes in the pull step: %s" % [p.suggestions()])
	ui.action("areas")
	aim3(Vector3(0, 0, 0))
	pull()
	push("low")
	check(p.want() == "pull", "A goes back to the pull step")
	push("click")
	type("5")
	await solid("a pad of the inner shape")
	check(absf(volume() - 400.0 * 5.0) < 1.0, "only the inner shape: %f" % volume())
	check(p._outline(p.sketches.keys()[0], [[0.0, 0.0], [20.0, 0.0]]).size() == 1, "two shapes with a common line have one outline: %s" % [p._outline(p.sketches.keys()[0], [[0.0, 0.0], [20.0, 0.0]])])

## The snap finds the edges of the solid, and a point there makes a guide line (issue 54).
func snap_to_solid() -> void:
	cad.exec({"cmd": "new"})
	cad.exec({"cmd": "feature.add", "type": "box", "x": "60", "y": "40", "z": "10", "at": [30, 20, -10], "op": "new"})
	cad.exec({"cmd": "sketch.begin", "plane": "XY"})
	cad.exec({"cmd": "sketch.add", "kind": "circle", "points": [[20, 20], [25, 20]]})
	cad.exec({"cmd": "feature.add", "type": "pocket", "sketch": int(cad.get_state()["active_sketch"]), "through": true})
	var box: int = cad.get_state()["features"][0]["id"]
	await solid("a box with a hole")
	var top := 0
	for n in 20:
		var f: Dictionary = cad.exec({"cmd": "face_info", "body": box, "face": n + 1})
		if f.get("ok", false) and f.get("type", "") == "plane" and U.v3(f["normal"]).z > 0.9:
			top = n + 1
	ui.sync()
	ui.exec({"cmd": "sketch.begin", "body": box, "face": top})
	await solid("a sketch on the box")
	ui.sync()
	ui.view.finish()
	frames(2)
	var sk: RefCounted = ui.sketch
	var plane := func(p: Vector3) -> Vector2:
		var l: Vector3 = sk.view.transform.affine_inverse() * p
		return Vector2(l.x, l.y)
	var corner: Vector2 = plane.call(Vector3(60, 40, 0))
	var hole: Vector2 = plane.call(Vector3(20, 20, 0))
	sk.set_tool("line")
	aim2(corner + Vector2(0.4, 0.3))
	frames(2)
	check(sk.cursor["p"].distance_to(corner) < 1e-4 and sk.cursor.has("line"), "the pointer goes to the corner of the solid: %s, %s" % [sk.cursor, corner])
	await shot("snap_solid")
	pull()
	aim2(hole + Vector2(0.3, 0.4))
	frames(2)
	check(sk.cursor["p"].distance_to(hole) < 1e-4, "the pointer goes to the center of the hole: %s" % sk.cursor)
	check(geos().is_empty(), "the pointer does not change the sketch")
	pull()
	check(geos().size() == 3 and cons("coincident").size() == 2, "the line and two guide lines")
	ui.action("undo")
	check(geos().is_empty(), "the line and the guide lines are one undo step")
	ui.action("solid_snap")
	sk.set_tool("line")
	aim2(corner + Vector2(0.4, 0.3))
	frames(2)
	check(not sk.cursor.has("line"), "Solid snap is off")
	ui.action("solid_snap")

## Text: solid letters, an engraving, a named height, and a mirrored copy (issue 28).
func letters() -> void:
	cad.exec({"cmd": "new"})
	ui.sync()
	open_sketch()
	ui.action("text")
	type("OccuCAD 8&@")
	click2(Vector2(-60, 0))
	click2(Vector2(60, 0))
	type("10")
	var id := int(geos()[0]["id"])
	var sv: Node3D = ui.sketch.view
	var top := 0.0
	for p: Vector2 in sv.texts[id]["lines"][0]:   # The letter O
		top = maxf(top, p.y)
	check(sv.closed and top > 9.5 and top < 10.6, "the letters are 10 mm high: %f" % top)
	var shape: Dictionary = Letters.shape("OccuCAD 8&@")
	var sketch_id: int = ui.active
	var length: float = 10.0 * shape["ratio"]
	check(absf(sv.lines[id][0].distance_to(sv.lines[id][1]) - length) < 1e-3, "length of the base line")
	ui.action("finish_sketch")
	cad.exec({"cmd": "feature.add", "type": "pad", "sketch": sketch_id, "length": "2", "op": "new"})
	await solid("solid letters")
	check(absf(volume() - area_of(shape, length) * 2.0) < area_of(shape, length) * 0.04, "volume of the letters: %f, %f" % [volume(), area_of(shape, length) * 2.0])
	# The height gets a name. The variable changes the letters.
	ui.part.action("select")
	cad.exec({"cmd": "sketch.open", "sketch": sketch_id})
	ui.sync()
	ui.sketch.selection.assign([{"constraint": int(cons("distance")[0]["id"])}])
	ui.action("make_variable")
	type("letter_height")
	check(cons("distance")[0]["expr"].begins_with("(letter_height)*"), "a name for the height: %s" % cons("distance")[0]["expr"])
	cad.exec({"cmd": "var.set", "name": "letter_height", "expr": "5"})
	ui.sync()
	check(absf(sv.lines[id][0].distance_to(sv.lines[id][1]) - length / 2.0) < 1e-3, "the variable changes the size")
	# New words in a mirrored copy.
	cad.exec({"cmd": "sketch.mirror", "ids": [id], "axis": {"geo": -2, "pos": 0}})
	ui.sync()
	var copy := int(geos()[-1]["id"])
	ui.sketch.selection.assign([{"geo": copy, "pos": 0}])
	ui.action("edit_text")
	type("L")
	var low := INF
	for p: Vector2 in sv.texts[copy]["lines"][0]:
		low = minf(low, p.y)
	check(sv.texts[copy]["text"] == "L" and low > -1e-3 and Geometry2D.is_polygon_clockwise(sv.texts[copy]["lines"][0]) != Geometry2D.is_polygon_clockwise(Letters.shape("L")["polys"][0]), "new words in a mirrored text stay mirrored: %s, %f" % [sv.texts[copy]["text"], low])
	ui.action("finish_sketch")
	# Each character makes a solid with the correct volume.
	var bad := ""
	for i in range(33, 127):
		shape = Letters.shape(char(i))
		cad.exec({"cmd": "new"})
		var s: int = cad.exec({"cmd": "sketch.begin", "plane": "XY"})["sketch"]
		cad.exec({"cmd": "sketch.add", "kind": "text", "text": char(i), "outline": shape["outline"], "points": [[0, 0], [20, 0]]})
		cad.exec({"cmd": "feature.add", "type": "pad", "sketch": s, "length": "1", "op": "new"})
		ui.sync()
		await solid("solid character " + char(i))
		if absf(volume() / area_of(shape, 20.0) - 1.0) > 0.02:
			bad += " %s (%f, %f)" % [char(i), volume(), area_of(shape, 20.0)]
	check(bad == "", "solids of all characters:" + bad)
	cad.exec({"cmd": "new"})
	ui.sync()

## Change the edges of a finished fillet, and the faces of a shell (issue 50).
func change_elements() -> void:
	cad.exec({"cmd": "new"})
	cad.exec({"cmd": "feature.add", "type": "box", "x": "40", "y": "40", "z": "20", "op": "new"})
	ui.sync()
	await solid("box for a fillet")
	var full := volume()
	var body_: int = ui.part.bodies.keys()[0]
	cad.exec({"cmd": "feature.add", "type": "fillet", "body": body_, "edges": [1], "radius": "3"})
	ui.sync()
	await solid("fillet of one edge")
	var one := full - volume()
	var round_id: int = st()["features"][-1]["id"]
	ui._shown = round_id
	ui._show_table("feature")
	press_item(ui.table, "elements")
	check(ui.part.tool == "edit_edges" and ui.part.picks.size() == 1 and int(ui.part.picks[0]["n"]) == 1, "the edges of the fillet are selected: %s" % [ui.part.picks])
	await solid_any()
	check(absf(volume() - full) < 1.0 and ui.part.picks.size() == 1, "the model shows the solid before the fillet")
	await shot("change_edges")
	ui.exec({"cmd": "feature.add", "type": "sphere", "radius": "5"})
	check(ui._toast_bad and ui.part.tool == "edit_edges", "other changes must wait: " + ui._toast)
	ui.part._flip(ui.part.picks, {"kind": "edge", "body": body_, "n": 3, "p": Vector3.ZERO})
	push("low")
	check(ui.part.tool == "select" and int(st()["show_before"]) == 0, "A completes the change: " + ui._toast)
	await solid("fillet of two edges")
	check(full - volume() > one * 1.5, "the fillet has two edges: %f %f" % [one, full - volume()])
	push("low", ui.left)
	await solid("undo of the edges")
	check(absf(full - volume() - one) < 0.5, "one undo brings the old edges back")
	ui.part.change_elements(round_id)
	push("high")
	check(ui.part.tool == "select" and int(st()["show_before"]) == 0, "B stops the change")
	ui.part.change_elements(round_id)
	push("low", ui.left)
	check(ui.part.tool == "select" and ui.part.picks.is_empty(), "undo stops the change")
	ui.action("redo")
	await solid("the fillet is back")
	ui.part.change_elements(round_id)
	ui.action("box")
	check(ui.part.tool == "box" and int(st()["show_before"]) == 0, "a different tool stops the change")
	ui.part.cancel()
	cad.exec({"cmd": "feature.delete", "feature": round_id})
	cad.exec({"cmd": "feature.add", "type": "shell", "body": body_, "faces": [1], "thickness": "2"})
	ui.sync()
	await solid("shell")
	var walls := volume()
	ui.part.change_elements(int(st()["features"][-1]["id"]))
	check(ui.part.tool == "edit_faces" and ui.part.picks.size() == 1, "the open face of the shell is selected")
	await solid_any()
	ui.part._flip(ui.part.picks, {"kind": "face", "body": body_, "n": 2, "p": Vector3.ZERO})
	push("low")
	await solid("shell with two open faces")
	check(volume() < walls - 10.0, "the shell has two open faces: %f %f" % [walls, volume()])

## Sketch planes at an angle and through three corners (issue 23).
func planes() -> void:
	cad.exec({"cmd": "new"})
	cad.exec({"cmd": "feature.add", "type": "box", "x": "40", "y": "40", "z": "20", "op": "new"})
	ui.sync()
	await solid("box for the planes")
	var body_: int = ui.part.bodies.keys()[0]
	check(ui.part.pick._corners(body_).size() == 8, "a box has 8 corners: %s" % [ui.part.pick._corners(body_)])
	var box: AABB = ui.part.bounds()
	var top := box.end.z
	# Around the X axis of the base plane.
	ui.action("angle_sketch")
	ui.part._take({"kind": "plane", "plane": "XZ"})
	check(ui.part.want() == "hinge", "the second step is the line")
	ui.part._take({"kind": "axis", "axis": "Z"})
	check(ui.keypad.visible and ui.keypad.text == "45", "the pad asks for the angle")
	type("30")
	check(ui.active != 0, "the sketch on the inclined plane is open: " + ui._toast)
	var n: Vector3 = ui.sketch.view.transform.basis.z.normalized()
	check(absf(n.z) < 1e-4 and absf(absf(n.y) - cos(deg_to_rad(30.0))) < 1e-4, "the plane turns about Z: %s" % n)
	ui.action("finish_sketch")
	cad.exec({"cmd": "feature.delete", "feature": int(st()["features"][-1]["id"])})
	ui.sync()
	# Around an edge of the top face.
	var face := 0
	for h: Dictionary in ui.part.pick._all_hits(Vector3(box.get_center().x, box.get_center().y, top + 50.0), Vector3(0, 0, -1)):
		if face == 0:
			face = ui.part.pick._face_of(h)["n"]
	var edge := int(ui.cad.pick_edge(body_, Vector3(box.position.x, box.get_center().y, top), 0.5))
	check(face > 0 and edge > 0, "the top face and its edge")
	ui.part.sel.assign([{"kind": "face", "body": body_, "n": face, "p": Vector3.ZERO}])
	ui.action("angle_sketch")
	check(ui.part.want() == "hinge", "the selected face is the plane")
	ui.part._take({"kind": "edge", "body": body_, "n": edge, "p": Vector3.ZERO})
	type("45")
	n = ui.sketch.view.transform.basis.z.normalized() if ui.active != 0 else Vector3.ZERO
	check(absf(absf(n.z) - sqrt(0.5)) < 1e-4, "the plane has 45 degrees to the face: %s %s" % [n, ui._toast])
	ui.action("finish_sketch")
	cad.exec({"cmd": "feature.delete", "feature": int(st()["features"][-1]["id"])})
	ui.sync()
	# Through three corners, with the pointer.
	ui.part.sel.clear()
	ui.action("fit_view")
	ui.view.finish()
	ui.action("points_sketch")
	var picked: Array[Vector3] = []
	for c: Vector3 in ui.part.pick._corners(body_):
		if picked.size() == 3:
			break
		aim3(c)
		if ui.part.hover == null or not (ui.part.hover["p"] as Vector3).is_equal_approx(c):   # This corner is behind the solid.
			continue
		if picked.size() == 2:
			await shot("points_sketch")
		pull()
		picked.append(c)
		if picked.size() == 1:
			pull()
			check(ui.part.want() == "corner2" and ui._toast_bad, "the same corner is not possible two times")
	check(picked.size() == 3 and ui.active != 0, "the sketch through three corners is open: %s %s" % [picked, ui._toast])
	if ui.active != 0:
		n = ui.sketch.view.transform.basis.z.normalized()
		var want_ := (picked[1] - picked[0]).cross(picked[2] - picked[0]).normalized()
		check(absf(n.dot(want_)) > 0.9999, "the plane goes through the corners")
	ui.action("finish_sketch")

## Planes across a line, on a round face, and between two faces (issue 241)
func shape_planes() -> void:
	cad.exec({"cmd": "new"})
	cad.exec({"cmd": "feature.add", "type": "box", "x": "40", "y": "30", "z": "10", "at": [0, 0, 0], "op": "new"})
	var rod: int = int(cad.exec({"cmd": "feature.add", "type": "cylinder", "at": [60, 0, 0], "radius": "10", "height": "30", "op": "new"})["feature"])
	ui.sync()
	await solid("a box and a cylinder")
	var look := func() -> void:   # The view moves back after a sketch.
		ui.view.finish()
		ui.view.turn = ui.view.UPRIGHT
		ui.view.fit(Vector3(25, 0, 10), 110.0, ui.head)
		ui.view.finish()
		frames(2)
	look.call()
	# New sketch on the round face, at 5 degree steps.
	ui.action("new_sketch")
	var p := Vector3(60, 0, 0) + Vector3(cos(deg_to_rad(-88.0)), sin(deg_to_rad(-88.0)), 0) * 10.0 + Vector3(0, 0, 14)
	aim3(p)
	check(ui.part.hover != null and ui.part.hover["kind"] == "face" and ui.part.hover["body"] == rod, "the round face is below the pointer: %s" % [ui.part.hover])
	await shot("plane_round")
	pull()
	check(ui.active != 0 and ui.sketch.view.transform.basis.z.normalized().is_equal_approx(Vector3(0, -1, 0)), "the sketch touches the round face: %s" % ui._toast)
	var id: int = ui.active
	ui.action("finish_sketch")
	ui._shown = id
	ui._show_table("feature")
	frames(2)
	await shot("plane_round_table")
	press_item(ui.table, "size:angle")
	type("0")
	await solid_any()
	check(ui.part.sketches[id].transform.basis.z.normalized().is_equal_approx(Vector3.RIGHT), "the table changes the angle")
	ui.table.visible = false
	# Across an edge: A gives the other planes.
	ui.action("new_sketch")
	push("low")
	look.call()
	check(ui.part.want() == "guide", "A shows the other planes: " + ui.part.want())
	aim3(Vector3(-15, -15, 10))
	check(ui.part.hover != null and ui.part.hover["kind"] == "edge", "an edge is below the pointer: %s" % [ui.part.hover])
	await shot("plane_across")
	aim3(Vector3(-15, -15, 10))
	pull()
	check(ui.active != 0 and ui.sketch.view.transform.basis.z.normalized().is_equal_approx(Vector3.RIGHT) and ui.sketch.view.transform.origin.is_equal_approx(Vector3(-20, -15, 10)), "the sketch is across the near end of the edge: %s" % ui.sketch.view.transform)
	ui.exec({"cmd": "sketch.add", "kind": "line", "points": [[0, 0], [0, 12]]})
	var line_: int = ui.active
	ui.action("finish_sketch")
	# Across the line of a sketch.
	ui.part.sel.clear()
	ui.action("model_plane")
	look.call()
	var v: Node3D = ui.part.sketches[line_]
	aim3(v.transform * Vector3(0, 10, 0))
	check(ui.part.hover != null and ui.part.hover["kind"] == "curve", "a line of a sketch is below the pointer: %s" % [ui.part.hover])
	pull()
	check(ui.active != 0 and ui.sketch.view.transform.origin.is_equal_approx(v.transform * Vector3(0, 12, 0)), "the sketch is at the near end of the line: %s" % ui._toast)
	ui.action("finish_sketch")
	# The middle of two faces: with the selection, and in a mirror.
	var b: int = ui.part.bodies.keys().filter(func(i: int) -> bool: return i != rod)[0]
	var left := face_at(Vector3(-20, 0, 5), Vector3(-1, 0, 3))
	var right := face_at(Vector3(20, 0, 5), Vector3(1, 0, 3))
	ui.part.sel.assign([{"kind": "face", "body": b, "n": left, "p": Vector3(-20, 0, 5)}, {"kind": "face", "body": b, "n": right, "p": Vector3(20, 0, 5)}])
	check("model_plane" in ui.part.suggestions(), "two flat faces show Sketch on shape")
	ui.action("model_plane")
	check(ui.active != 0 and ui.sketch.view.transform.origin.is_equal_approx(Vector3(0, 0, 5)), "the sketch is in the middle: %s" % ui._toast)
	ui.action("finish_sketch")
	var pin: int = int(cad.exec({"cmd": "feature.add", "type": "box", "at": [-12, 0, 10], "x": "4", "y": "4", "z": "5", "op": "add", "body": b})["feature"])
	await solid("a pin")
	left = face_at(Vector3(-20, 0, 5), Vector3(-1, 0, 3))
	right = face_at(Vector3(20, 0, 5), Vector3(1, 0, 3))
	var before := volume()
	ui.part.sel.clear()
	ui.part.copy("mirror3d", [pin] as Array[int])
	push("low")
	ui.part._take({"kind": "face", "body": b, "n": left, "p": Vector3(-20, 0, 5)})
	check(ui.part.want() == "face2", "the mirror asks for the second face: " + ui.part.want())
	ui.part._take({"kind": "face", "body": b, "n": right, "p": Vector3(20, 0, 5)})
	await solid("a mirror in the middle")
	check(absf(volume() - before - 80.0) < 0.5, "the mirror adds a pin: %f" % (volume() - before))
	# Change plane, to the round face.
	ui.part.sel.clear()
	ui.part.select_sketch(line_)
	ui.action("change_plane")
	ui.part._take({"kind": "face", "body": rod, "n": face_at(Vector3(70, 0, 15), Vector3(1, 0, 0)), "p": Vector3(70, 0, 15)})
	await solid_any()
	check(ui.part.sketches[line_].transform.basis.z.normalized().is_equal_approx(Vector3.RIGHT) and ui.part.sketches[line_].transform.origin.is_equal_approx(Vector3(70, 0, 15)), "the sketch goes to the round face: %s %s" % [ui.part.sketches[line_].transform, ui._toast])
	ui.table.visible = false
	errors.clear()

## Selects the first face that the ray hits. The view does not change.
func pick_face(from: Vector3, d: Vector3) -> void:
	ui.part.sel.clear()
	ui.part.handle.clear()
	var h: Dictionary = ui.part.pick._all_hits(from, d)[0]
	ui.part.sel.assign([ui.part.pick._face_of(h)])
	ui.right.aim = Transform3D(Basis.looking_at(Vector3(0, 1, 0.01)), Vector3(0, 1.0, 0.5))
	frames()

## Pulls the arrow by a distance in mm of the part.
func pull_by(mm: float) -> void:
	var a: RefCounted = ui.part.handle
	var at: Vector3 = a._tip() + a._dir * a._eye.distance_to(a._tip()) * 0.09 * 0.7
	aim3(at)
	check(a.hover, "the pointer is on the arrow")
	ui.right.trigger = 1.0
	frames()
	aim3(at + a._dir * mm)
	for i in 10:
		await process_frame
		frames()
	ui.right.trigger = 0.0
	for i in 40:
		await process_frame
		frames()
	check(not a.held, "the pull is complete")

## Pull a face: a size of a solid, a dimension of a sketch, and a variable (issue 29).
func pull_faces() -> void:
	ui.part.sel.clear()
	ui.part.handle.clear()
	cad.exec({"cmd": "new"})
	cad.exec({"cmd": "feature.add", "type": "box", "x": "40", "y": "30", "z": "20", "op": "new"})
	ui.sync()
	await solid("box for the pull")
	side_view()
	var c: Vector3 = ui.part.bounds().get_center()
	pick_face(c + Vector3(100, 0, 0), Vector3(-1, 0, 0))
	var a: RefCounted = ui.part.handle
	check(a.valid and a._field == "x" and absf(a.value - 40.0) < 1e-6, "the side of a box has its size: %s %s" % [a._field, a.value])
	await shot("pull_face")
	await pull_by(5.0)
	var x := float(st()["features"][-1]["x"])
	check(x > 41.0 and absf(a.value - x) < 1e-6 and a.valid, "the pull changes the size of the box, and the arrow stays: %f %f" % [x, a.value])
	var length_x: float = ui.part.bounds().size.x
	check(absf(length_x - x) < 0.01, "the solid has the new size: %f" % length_x)
	push("low", ui.left)
	check(str(st()["features"][-1]["x"]).to_float() == 40.0, "one undo puts the size back")
	# A sketch with a dimension, and then with a variable.
	cad.exec({"cmd": "new"})
	cad.exec({"cmd": "var.set", "name": "wide", "expr": "30"})
	var sk: int = cad.exec({"cmd": "sketch.begin", "plane": "XY"})["sketch"]
	var ids: Array = cad.exec({"cmd": "sketch.add", "kind": "rect", "points": [[0, 0], [30, 20]], "refs": [{"geo": -1, "pos": 1}, null]})["ids"]
	check(ids.size() >= 4, "the rectangle: %s" % [ids])
	cad.exec({"cmd": "sketch.constrain", "type": "distance", "a": {"geo": ids[0], "pos": 0}, "expr": "wide"})
	cad.exec({"cmd": "sketch.constrain", "type": "distance", "a": {"geo": ids[1], "pos": 0}, "expr": "20"})
	cad.exec({"cmd": "sketch.close"})
	cad.exec({"cmd": "feature.add", "type": "pad", "sketch": sk, "length": "10"})
	ui.sync()
	await solid("pad with dimensions")
	side_view()
	c = ui.part.bounds().get_center()
	pick_face(c + Vector3(100, 0, 0), Vector3(-1, 0, 0))
	check(a.valid and a._edit["cmd"] == "var.set" and a._name == "wide", "the face uses the variable: %s" % [a._edit])
	await pull_by(5.0)
	var wide := float(st()["variables"][0]["value"])
	check(wide > 31.0 and absf(ui.part.bounds().size.x - wide) < 0.01, "the pull changes the variable: %f" % wide)
	pick_face(c + Vector3(0, 100, 0), Vector3(0, -1, 0))
	check(a.valid and a._edit["cmd"] == "sketch.set_value", "the face uses the dimension: %s" % [a._edit])
	a.type_value()
	type("25")
	await solid("typed dimension")
	check(absf(ui.part.bounds().size.y - 25.0) < 0.01, "a typed value changes the dimension: %f" % ui.part.bounds().size.y)
	pick_face(c + Vector3(0, 0, 100), Vector3(0, 0, -1))
	check(a.valid and a._field == "length" and a._edit["cmd"] == "feature.edit", "the end of the pad has the arrow of its length")

## Undo and Redo of "Open" keep the correct name of the part. The part has sketches with constraints, so the solver calculates again.
## A tool change during a pull must not join the later work into one undo step (#117).
func tool_during_pull() -> void:
	ui.keypad.visible = false
	ui.table.visible = false
	ui.exec({"cmd": "new"})
	open_sketch()
	ui.exec({"cmd": "sketch.add", "kind": "line", "points": [[-30, -20], [20, 10]]})
	ui.action("select")
	ui.sketch._press = {"geo": ui.sketch.view.lines.keys()[-1], "pos": 2}
	ui.sketch._drag = true
	ui.exec({"cmd": "group.begin", "name": "Move"}, true)
	ui.action("circle")
	check(ui._depth == 0, "a tool change during a pull closes the undo step")
	var n: int = ui.sketch.view.lines.size()
	ui.exec({"cmd": "sketch.add", "kind": "circle", "points": [[40, 20], [45, 20]]})
	ui.exec({"cmd": "sketch.add", "kind": "circle", "points": [[60, 20], [65, 20]]})
	ui.action("undo")
	check(ui.sketch.view.lines.size() == n + 1, "undo removes only the last circle: %d of %d" % [ui.sketch.view.lines.size(), n + 2])
	ui.action("finish_sketch")

## Export and import of files (#27). Each file goes out and comes back.
func files() -> void:
	ui.keypad.visible = false
	ui.files_dir = OS.get_user_data_dir().path_join("core_files_%d" % OS.get_process_id())
	DirAccess.make_dir_recursive_absolute(ui.files_dir)
	ui.exec({"cmd": "new"})
	ui.exec({"cmd": "feature.add", "type": "box", "x": "10", "y": "20", "z": "30", "op": "new"})
	await solid("box for the files")
	ui.part_files._save_as("cube")
	var saves := [0]
	ui.save_needed.connect(func() -> void: saves[0] += 1)
	for t: String in ["step", "iges", "brep", "3mf", "stl", "obj", "ply", "glb"]:
		ui._show_table("exports")
		if t == "glb":
			aim(ui.table.global_position)
			stick(Vector2(0, -1))
			stick(Vector2(0, -1))
		press_item(ui.table, "export:" + t)
		check(FileAccess.file_exists(ui.files_dir.path_join("cube." + t)), "export of " + t)
	check(ui.part_files._files().size() == 1, "a PLY file with triangles is not a scan: %s" % [ui.part_files._files()])
	for t: String in ["step", "iges", "brep", "3mf", "stl", "obj", "ply"]:
		ui.exec({"cmd": "new"})
		ui.action("files")
		press_item(ui.table, "imports")
		press_item(ui.table, "import:cube." + t)
		check(ui.importing != 0, "the app reads the %s file" % t)
		for i in 300:
			await process_frame
			if ui.importing == 0:
				break
		check(ui.importing == 0 and absf(volume() - 6000.0) < 1.0, "import of %s: %f" % [t, volume()])
		check((ui.table.visible and ui._table_kind == "message") == ui.exchange.MESHES.has(t), "a question about the unit only for a mesh: " + t)
	check(saves[0] == 7, "the app saves the part before each import")
	await shot("import_unit")
	press_item(ui.table, "answer:1")
	await solid_any()
	check(absf(volume() / 6000.0 - pow(25.4, 3)) < 1.0, "inch: %f" % volume())
	frames(60)
	check(ui.view.mm() * 762.0 < 0.4, "the view shows the full part after a new unit: %f" % ui.view.mm())
	var id: int = st()["features"][-1]["id"]
	ui._shown = id
	ui._show_table("feature")
	frames(2)
	await shot("import_table")
	press_item(ui.table, "size:scale")
	type("1")
	await solid_any()
	check(absf(volume() - 6000.0) < 1.0, "a new scale: %f" % volume())
	ui._show_table("feature")
	press_item(ui.table, "place:0")
	type("50")
	await solid_any()
	check(absf(ui.part.bounds().get_center().x - 50.0) < 0.1, "a new position: %s" % ui.part.bounds())
	# A file that is not correct.
	var f := FileAccess.open(ui.files_dir.path_join("bad.stl"), FileAccess.WRITE)
	f.store_string("solid bad")
	f.close()
	var n: int = st()["features"].size()
	ui.exchange._import("bad.stl")
	for i in 300:
		await process_frame
		if ui.importing == 0:
			break
	check(ui._table_kind == "message" and ui.table.visible and st()["features"].size() == n + 1, "a message for a bad file")
	print("  message: ", ui.questions._message["text"])
	await shot("import_error")
	press_item(ui.table, "answer:0")
	check(st()["features"].size() == n, "remove the bad import")
	# The user opens a different part before the core reads the file (#175). Its box has the same number as the import.
	var other: String = ui.files_dir.path_join("other.vrcad")
	ui.exec({"cmd": "new"})
	ui.exec({"cmd": "feature.add", "type": "box", "x": "5", "y": "5", "z": "5"})
	ui.exec({"cmd": "save", "path": other})
	ui.exec({"cmd": "new"})
	ui.table.visible = false
	ui.exchange._import("cube.stl")
	check(ui.importing == 1, "the import is feature 1")
	ui.exec({"cmd": "load", "path": other})
	check(ui.importing == 0, "a different part forgets the import")
	await solid("the box of the other part")
	check(absf(volume() - 125.0) < 0.1 and not ui.table.visible, "no question about the unit for the other part")
	DirAccess.remove_absolute(other)
	# The curves of a sketch.
	ui.exec({"cmd": "new"})
	open_sketch()
	ui.exec({"cmd": "sketch.add", "kind": "rect", "points": [[0, 0], [30, 20]]})
	ui._show_table("exports")
	press_item(ui.table, "export:dxf")
	var dxf := ""
	for x in DirAccess.get_files_at(ui.files_dir):
		if x.get_extension() == "dxf":
			dxf = x
	check(dxf != "", "export of the sketch")
	# Issue 196: one file for each solid, or only the selected solid.
	ui.exec({"cmd": "new"})
	for i in 2:
		ui.exec({"cmd": "feature.add", "type": "box", "x": "10", "y": "10", "z": "10", "at": [i * 30, 0, 0], "op": "new"})
	await solid("two solids for the export")
	ui.part_files._file = "pair"
	ui._show_table("exports")
	press_item(ui.table, "which")
	check(ui.table.find("which")["text"] == "One file for each", "without a selection, the next type is one file for each solid")
	press_item(ui.table, "export:stl")
	var have := DirAccess.get_files_at(ui.files_dir)
	check(have.has("pair_Box_1.stl") and have.has("pair_Box_2.stl") and not have.has("pair.stl"), "two files: %s" % [have])
	var second: int = ui.part.bodies.keys()[1]
	ui.part.sel.assign([{"kind": "face", "body": second, "n": 1, "p": Vector3.ZERO}])
	ui.exchange._which = 1
	ui._show_table("exports")
	check(ui.table.find("which")["text"] == "Selected solid", "the selected solid")
	press_item(ui.table, "export:brep")
	have = DirAccess.get_files_at(ui.files_dir)
	check(have.has("pair_Box_2.brep") and not have.has("pair_Box_1.brep"), "one file: %s" % [have])
	ui.part.sel.clear()
	ui.exchange._which = 0
	ui.table.visible = false
	ui.part_files._file = ""
	ui.exec({"cmd": "new"})
	ui.exchange._import(dxf)
	check(ui.active != 0 and ui.sketch.view.lines.size() == 4, "import of a DXF file makes a sketch: %d" % ui.sketch.view.lines.size())
	check(not ui._toast.contains("did not import"), "all curves came in: " + ui._toast)
	# A file with two items that the core cannot read.
	var text_ := FileAccess.get_file_as_string(ui.files_dir.path_join(dxf))
	var at := text_.rfind("ENDSEC")
	at = text_.rfind("0", at)
	var g := FileAccess.open(ui.files_dir.path_join("part_skip.dxf"), FileAccess.WRITE)
	g.store_string(text_.left(at) + "0\n3DSOLID\n8\n0\n0\n3DSOLID\n8\n0\n" + text_.substr(at))
	g.close()
	ui.exchange._import("part_skip.dxf")
	check(ui._toast.ends_with("The app did not import 2 curves.") and ui._toast_bad, "the number of curves that did not come in: " + ui._toast)
	ui.exchange._import("cube.step")
	check(ui.importing == 0, "a solid cannot come into an open sketch")
	ui.action("finish_sketch")
	for x in DirAccess.get_files_at(ui.files_dir):
		DirAccess.remove_absolute(ui.files_dir.path_join(x))

func names() -> void:
	ui.files_dir = OS.get_user_data_dir().path_join("core_names_%d" % OS.get_process_id())
	DirAccess.make_dir_recursive_absolute(ui.files_dir)
	ui.table.visible = false
	ui.keypad.visible = false
	ui.part_files._save_as("b_part")
	ui.exec({"cmd": "new"})
	ui.exec({"cmd": "feature.add", "type": "box", "x": "10", "y": "20", "z": "30", "op": "new"})
	await solid("box")
	ui.part_files._save_as("a_part")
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

## The full lesson by hand, with the real wheel. Each action does only what the panel tells.
func lesson() -> void:
	ui.files_dir = OS.get_user_data_dir().path_join("core_lesson_%d" % OS.get_process_id())
	ui.exec({"cmd": "new"})
	ui.exec({"cmd": "feature.add", "type": "box", "x": "10", "y": "20", "z": "30", "op": "new"})
	await solid("part before the lesson")
	var at := func(n: int, words: String) -> void:
		frames(2)
		check(ui.lesson.step == n and ui.lesson._text.contains(words), "lesson step %d, %s: step %d, %s" % [n, words, ui.lesson.step, ui.lesson._text])
	ui.start_lesson("part")
	await solid("empty part")
	at.call(1, "New sketch")
	check(DirAccess.get_files_at(ui.files_dir).has("before_lesson_1.vrcad"), "the part before the lesson is in a file")
	flick([[0, 8]])
	at.call(2, "three planes")
	side_view()
	aim3(Vector3(15, -15, 0))
	pull()
	ui.view.finish()
	at.call(3, "Corner box")
	flick([[6, 8], [0, 4]])
	at.call(3, "first corner")
	click2(Vector2(-20, -20))
	at.call(3, "thumbstick")
	aim2(Vector2(0, 0))
	push("click")
	at.call(3, "width")
	type("40")
	at.call(3, "height")
	type("40")
	at.call(4, "Finish sketch")
	flick([[4, 8]])
	at.call(5, "Push \"Pad\"")
	press_item(ui.hand_panel, "pad")
	at.call(5, "pull the plate")
	aim(Vector3(0.3, 1.3, -0.6))
	push("click")
	at.call(5, "length")
	type("10")
	await solid("plate")
	at.call(6, "New sketch")
	flick([[0, 8]])
	at.call(6, "top face")
	side_view()
	aim3(Vector3(5, 5, 10))
	pull()
	ui.view.finish()
	at.call(7, "Curve")
	flick([[7, 8], [3, 4]])
	at.call(7, "position of the hole")
	click2(Vector2(0, 0))
	at.call(8, "Finish sketch")
	flick([[4, 8]])
	at.call(9, "Push \"Hole\"")
	press_item(ui.hand_panel, "hole")
	at.call(9, "diameter")
	type("5")
	at.call(9, "accept")
	side_view()
	aim(Vector3(0.3, 1.3, -0.6))
	pull()
	await solid("hole")
	at.call(10, "complete")
	check(absf(volume() - (16000.0 - PI * 62.5)) < 5.0, "volume of the plate with a hole: %f" % volume())
	press_item(ui.lesson, "back")
	await solid("part after the lesson")
	check(absf(volume() - 6000.0) < 1.0 and ui.part_files._dirty and not ui.lesson.on, "the part before the lesson is open: %f" % volume())
	check(not DirAccess.get_files_at(ui.files_dir).has("before_lesson_1.vrcad"), "the copy is gone")
	ui.action("undo")
	await solid("undo after the lesson")
	check(absf(volume() - (16000.0 - PI * 62.5)) < 5.0, "Undo brings the plate back: %f" % volume())
	DirAccess.remove_absolute(ui.files_dir)

## The marker of the history: an earlier state, and a new feature at this position.
func marker() -> void:
	ui.exec({"cmd": "new"})
	for x: String in ["10", "20", "30"]:
		ui.exec({"cmd": "feature.add", "type": "box", "x": x, "y": "10", "z": "10", "op": "new"})
	await solid("three boxes")
	check(ui.part.bodies.size() == 3, "three solids")
	ui.action("history")
	press_item(ui.table, "mark_up")
	press_item(ui.table, "mark_up")
	await solid("marker")
	check(ui.part.bodies.size() == 1 and absf(volume() - 1000.0) < 0.1, "only the first box: %f" % volume())
	ui.exec({"cmd": "feature.add", "type": "box", "x": "40", "y": "10", "z": "10", "op": "new"})
	await solid("new box at the marker")
	check(absf(volume() - 5000.0) < 0.1 and int(st()["marker"]) == int(st()["features"][1]["id"]), "the new box is at the marker: %f" % volume())
	press_item(ui.table, "mark_end")
	await solid("end")
	check(int(st()["marker"]) == 0 and absf(volume() - 10000.0) < 0.1, "all features: %f" % volume())

## The number of the face at this point of the model.
func face_at(p: Vector3, from: Vector3) -> int:
	var h: Dictionary = ui.part.pick._find_body(p + from * 50.0, -from)
	return int(ui.part.pick._face_of(h)["n"]) if not h.is_empty() else 0

## Draft, thread and helix (issues 25 and 26).
func draft_and_thread() -> void:
	ui.table.visible = false
	ui.exec({"cmd": "new"})
	ui.exec({"cmd": "feature.add", "type": "box", "x": "20", "y": "20", "z": "10", "op": "new"})
	await solid("box for a draft")
	var b: int = ui.part.bodies.keys()[0]
	var c: Vector3 = ui.part.bounds().get_center()
	ui.part.sel.assign([{"kind": "face", "body": b, "n": face_at(c, Vector3.RIGHT), "p": c}])
	ui.action("draft")
	check(ui.part.want() == "neutral" and ui.part.prompt().contains("bottom"), "the draft uses the selected face: " + ui.part.prompt())
	side_view()
	aim(Vector3(0.6, 1.5, -0.3))
	push("low")
	check(ui.keypad.text == "3", "A takes the bottom: " + ui.keypad.text)
	type("10")
	await solid("draft")
	check(absf(volume() - (4000.0 - 0.5 * 100.0 * tan(deg_to_rad(10)) * 20.0)) < 1.0, "volume with one inclined face: %f" % volume())
	var id: int = st()["features"][-1]["id"]
	ui._shown = id
	ui._show_table("feature")
	press_item(ui.table, "size:angle")
	type("5")
	await solid("other angle")
	check(absf(volume() - (4000.0 - 1000.0 * tan(deg_to_rad(5)))) < 1.0, "the table changes the angle: %f" % volume())
	press_item(ui.table, "elements")
	check(ui.part.tool == "edit_faces" and ui.part.picks.size() == 1, "change the faces of a draft")
	push("high")
	# The top keeps its size, so the solid becomes larger below it.
	ui.exec({"cmd": "feature.delete", "feature": id})
	await solid("no draft")
	b = ui.part.bodies.keys()[0]
	ui.part.sel.assign([{"kind": "face", "body": b, "n": face_at(c, Vector3.RIGHT), "p": c}])
	ui.action("draft")
	side_view()
	aim3(Vector3(c.x, c.y, 10))
	check(ui.part.hover != null and ui.part.hover["kind"] == "face", "a face for the neutral position")
	pull()
	type("10")
	await solid("draft from the top")
	check(int(st()["features"][-1].get("neutral_face", 0)) != 0 or st()["features"][-1]["error"] == "", "neutral face: %s" % [st()["features"][-1]])
	check(absf(volume() - 4000.0) > 100.0, "the draft changes the solid: %f" % volume())
	await shot("draft")
	# An M8 thread on a cylinder.
	ui.exec({"cmd": "new"})
	ui.exec({"cmd": "feature.add", "type": "cylinder", "radius": "4", "height": "12", "op": "new"})
	await solid("cylinder")
	b = ui.part.bodies.keys()[0]
	var v := volume()
	ui.part.sel.assign([{"kind": "face", "body": b, "n": face_at(Vector3(0, 0, 6), Vector3.RIGHT), "p": Vector3(4, 0, 6)}])
	check(ui.part.suggestions().has("thread") and not ui.part.suggestions().has("new_sketch"), "a round face gives the thread: %s" % [ui.part.suggestions()])
	ui.action("thread")
	check(ui.keypad.text == "1.25", "the pitch of M8 is ready: " + ui.keypad.text)
	type("1.25")
	await solid("thread")
	check(volume() < v - 50.0, "the thread removes material: %f %f" % [v, volume()])
	await shot("thread")
	id = st()["features"][-1]["id"]
	var full := volume()
	ui._shown = id
	ui._show_table("feature")
	press_item(ui.table, "full_face")
	type("5")
	await solid("short thread")
	check(volume() > full + 10.0, "a short thread removes less: %f %f" % [full, volume()])
	press_item(ui.table, "full_face")
	await solid("full thread")
	check(absf(volume() - full) < 0.5, "the full face again")
	press_item(ui.table, "option:left")
	await solid("left-hand thread")
	check(st()["features"][-1].get("left", false), "left-hand thread")
	check(ui.part.THREADS.all(func(t: Array) -> bool: return t[1] < t[0]) , "table of threads")
	# A spring.
	ui.table.visible = false
	ui.exec({"cmd": "new"})
	cad.exec({"cmd": "sketch.begin", "plane": "XZ"})
	cad.exec({"cmd": "sketch.add", "kind": "circle", "points": [[10, 0], [11, 0]]})
	ui.sync()
	ui.action("finish_sketch")
	ui.action("helix")
	check(ui.part.want() == "line", "the helix asks for the axis: " + ui.part.want())
	ui.part._take({"kind": "line", "geo": -2})
	type("4")
	type("3")
	await solid("helix")
	check(absf(volume() - PI * 3.0 * Vector2(TAU * 10.0, 4.0).length()) < 20.0, "volume of the spring: %f" % volume())
	await shot("helix")

## A typed length has priority over "Through all" (issue 108), and the user selects the solid of a feature (issue 125).
## Issue 202: sketches and solids from the shapes of a scan. The shapes are known here, because run_scan_test.gd examines the search.
func from_scan() -> void:
	if not ui.scan.available():
		print("  the scan library is not here: from_scan is not possible")
		return
	var file := OS.get_cache_dir().path_join("occucad_shapes_%d.xyz" % OS.get_process_id())
	var files_was: String = ui.files_dir
	ui.files_dir = file.get_base_dir()
	ui.scan.file = ""
	var f := FileAccess.open(file, FileAccess.WRITE)
	for i in 4000:
		var a := i * 0.7
		f.store_line("%.4f %.4f %.4f" % [30.0 + cos(a) * 4.0, 20.0 + sin(a) * 4.0, (i % 200) * 0.05])
	f.close()
	var start := func(fit: Dictionary) -> void:
		ui.exec({"cmd": "new"})
		if ui.scan.loaded():
			ui.scan.resume()
		else:
			ui.open_scan(file)
			while ui.scan.state.get("busy", false):
				await process_frame
				frames()
		frames(2)
		ui.scan._fit = fit
	var hole := {"shape": "cylinder", "point": Vector3(30, 20, 5), "direction": Vector3(0.001, 0, 1).normalized(), "radius": 4.003, "length": 9.98, "rms": 0.03}
	await start.call(hole)
	check(ui.scan.can("scan_solid") and ui.scan.can("scan_sketch"), "a cylinder can become a solid or a sketch")
	ui.action("scan_solid")
	check(ui.keypad.visible and ui.keypad.text == "8", "the usual diameter: " + ui.keypad.text)
	ui.keypad.key("ok")
	check(ui.keypad.visible and ui.keypad.text == "10", "the usual length: " + ui.keypad.text)
	ui.keypad.key("ok")
	await solid("a cylinder from the scan")
	check(not ui.scan.active and ui.active == 0 and absf(volume() - PI * 160.0) < 4.0, "the solid cylinder: %f" % volume())
	var b: AABB = ui.part.bounds()
	check(b.get_center().distance_to(Vector3(30, 20, 5)) < 0.1, "its position: %s" % b)
	ui.action("undo")
	check(st()["features"].is_empty(), "one undo step: %d" % st()["features"].size())
	await start.call(hole)
	ui.action("scan_sketch")
	ui.keypad.key("ok")
	frames(2)
	check(ui.active != 0 and ui.scan.shown and int(ui.sketch.view.data.get("dof", -1)) == 0, "the sketch has a circle with all dimensions: %s" % [ui.sketch.view.data.get("constraints", [])])
	ui.exec({"cmd": "sketch.close"})
	# An inclined cylinder
	var n := Vector3(0, 1, 1).normalized()
	await start.call({"shape": "cylinder", "point": Vector3(30, 20, 5), "direction": n, "radius": 4.003, "length": 9.98, "rms": 0.03})
	ui.action("scan_solid")
	ui.keypad.key("ok")
	ui.keypad.key("ok")
	await solid("an inclined cylinder")
	check(absf(volume() - PI * 160.0) < 4.0 and ui.part.bounds().get_center().distance_to(Vector3(30, 20, 5)) < 0.1, "its position: %s" % ui.part.bounds())
	var ball := {"shape": "sphere", "point": Vector3(-10, 0, 7), "direction": Vector3.BACK, "radius": 5.01, "length": 0.0, "rms": 0.03}
	await start.call(ball)
	ui.action("scan_solid")
	ui.keypad.key("ok")
	await solid("a sphere from the scan")
	check(absf(volume() - 523.6) < 12.0 and ui.part.bounds().get_center().distance_to(Vector3(-10, 0, 7)) < 0.1, "the solid sphere: %f, %s" % [volume(), ui.part.bounds()])
	await start.call(ball)
	ui.action("scan_sketch")
	frames(2)
	check(ui.active != 0 and int(ui.sketch.view.data.get("dof", -1)) == 0, "a sketch with the center of the sphere: %s" % [ui.sketch.view.data.get("constraints", [])])
	ui.exec({"cmd": "sketch.close"})
	# The cut plane
	await start.call({})
	check(not ui.scan.can("scan_sketch"), "a sketch needs a shape or the cut plane")
	ui.scan._exec({"cmd": "clip", "on": true, "point": Vector3(0, 0, 4), "normal": Vector3(0, 0, 1)})
	check(ui.scan.can("scan_sketch") and ui.scan.suggestions().has("scan_sketch"), "the cut plane gives a sketch")
	ui.action("scan_sketch")
	frames(2)
	check(ui.active != 0 and is_equal_approx(ui.sketch.view.transform.origin.z, 4.0) and ui.scan.near.size() > 10, "the sketch on the cut plane: %s" % ui.sketch.view.transform)
	ui.exec({"cmd": "sketch.close"})
	ui.exec({"cmd": "new"})
	ui.scan.shown = false
	frames(2)
	DirAccess.remove_absolute(file)
	ui.files_dir = files_was

func typed_and_solid() -> void:
	ui.exec({"cmd": "new"})
	ui.exec({"cmd": "feature.add", "type": "box", "x": "40", "y": "40", "z": "20", "op": "new"})
	cad.exec({"cmd": "sketch.begin", "offset": "20", "plane": "XY"})
	cad.exec({"cmd": "sketch.add", "kind": "point", "points": [[5, 5]]})
	ui.sync()
	ui.action("finish_sketch")
	await solid("box for a hole")
	var full := volume()
	ui.action("hole")
	type("4")
	aim(Vector3(0.6, 1.5, -0.3))
	check(ui.part.side == 2, "a hole starts with \"Through all\"")
	push("click")
	type("5")
	await solid("hole with a depth")
	check(not st()["features"][-1].get("through", false) and absf(full - volume() - PI * 4.0 * 5.0) < 2.0, "the hole has a depth of 5 mm: %f" % (full - volume()))
	# Two boxes, and a pocket through the two.
	ui.exec({"cmd": "new"})
	ui.exec({"cmd": "feature.add", "type": "box", "x": "20", "y": "20", "z": "10", "at": [0, 0, 0], "op": "new"})
	ui.exec({"cmd": "feature.add", "type": "box", "x": "20", "y": "20", "z": "10", "at": [0, 0, 30], "op": "new"})
	cad.exec({"cmd": "sketch.begin", "offset": "60", "plane": "XY"})
	cad.exec({"cmd": "sketch.add", "kind": "circle", "points": [[0, 0], [5, 0]]})
	ui.sync()
	ui.action("finish_sketch")
	var sk := int(st()["features"][-1]["id"])
	ui.exec({"cmd": "feature.add", "type": "pocket", "sketch": sk, "through": true})
	await solid_any()
	var id := int(st()["features"][-1]["id"])
	check(errors.has(id) or errors.has(str(id)), "the shape touches two solids: %s" % [errors])
	ui._shown = id
	ui._show_table("feature")
	await shot("select_solid")
	press_item(ui.table, "solid")
	check(ui.part.tool == "edit_body" and ui.part.prompt().contains("Select the solid"), "the app asks for the solid: " + ui.part.prompt())
	await solid_any()
	side_view()
	aim3(Vector3(2, -10, 35))
	check(ui.part.hover != null and ui.part.hover["kind"] == "body", "a solid is below the pointer: %s" % [ui.part.hover])
	pull()
	check(ui.part.tool == "select" and int(st()["show_before"]) == 0, "the selection completes the change: " + ui._toast)
	await solid("pocket in one solid")
	check(absf(volume() - (8000.0 - PI * 250.0)) < 12.0, "the pocket cuts only one box: %f" % volume())
	ui.part.change_elements(id, "edit_body")
	push("high")
	check(ui.part.tool == "select" and int(st()["show_before"]) == 0, "B stops the selection")
	await solid("the full model after B")   # The core shows the full model again on its second thread.
	# The voice command (issue 144).
	ui.action("edit_body")
	check(ui.part.tool == "select" and ui._toast_bad, "\"select solid\" without a feature gives a message: " + ui._toast)
	await solid("the pocket again")   # The core calculates the solid in a second thread.
	for n in range(1, 8):
		if int(cad.exec({"cmd": "face_info", "body": 2, "face": n}).get("feature", 0)) == id:
			ui.part.sel.assign([{"kind": "face", "body": 2, "n": n, "p": Vector3.ZERO}])
	ui.action("edit_body")
	check(ui.part.tool == "edit_body" and int(ui.part.data["feature"]) == id, "\"select solid\" uses the feature of the selected face")
	push("high")

## The view keeps the marks that did not change (issue 140).
func marks() -> void:
	ui.exec({"cmd": "new"})
	open_sketch()
	var l: int = cad.exec({"cmd": "sketch.add", "kind": "line", "points": [[0, 0], [20, 0]]})["ids"][0]
	cad.exec({"cmd": "sketch.constrain", "type": "distance", "a": {"geo": l, "pos": 0}, "expr": "20"})
	cad.exec({"cmd": "sketch.add", "kind": "circle", "points": [[10, 30], [12, 30]]})
	ui.sync()
	var v: Node3D = ui.sketch.view
	v.rebuild(0.3, [])
	var tag: Dictionary = v.tags.filter(func(t: Dictionary) -> bool: return t["type"] == "distance")[0]
	check(tag["p"].y < 0.0, "the dimension is on the outer side: %s" % tag["p"])
	v.rebuild(0.3, [])
	check(is_same(v.tags.filter(func(t: Dictionary) -> bool: return t["type"] == "distance")[0], tag), "the view keeps the mark")
	cad.exec({"cmd": "sketch.add", "kind": "circle", "points": [[10, -90], [12, -90]]})
	ui.sync()
	v = ui.sketch.view
	v.rebuild(0.3, [])
	tag = v.tags.filter(func(t: Dictionary) -> bool: return t["type"] == "distance")[0]
	check(tag["p"].y > 0.0 and v._marks[int(tag["id"])].icons[0].y > 0.0, "the dimension goes to the other side: %s" % tag["p"])

## A sketch on an inclined plane of a scan (issue 129). It needs the point cloud library.
func sketch_on_scan() -> void:
	if not ui.scan.available():
		print("No point cloud library: the test of a sketch on a scan does not run.")
		return
	ui.exec({"cmd": "new"})
	var path := OS.get_cache_dir().path_join("occucad_scan_core_%d.xyz" % OS.get_process_id())
	var f := FileAccess.open(path, FileAccess.WRITE)
	var t := Transform3D(Basis(Vector3.RIGHT, deg_to_rad(30.0)), Vector3(50, 20, 40))
	for i in 10000:   # The top of a round post, and its side.
		var a := TAU * fposmod(i * 0.618034, 1.0)
		var p := t * (Vector3(cos(a), sin(a), 0) * 20.0 * sqrt(i / 10000.0) if i % 4 else Vector3(cos(a) * 20.0, sin(a) * 20.0, -30.0 * i / 10000.0))
		f.store_line("%.4f %.4f %.4f" % [p.x, p.y, p.z])
	f.close()
	var files: String = ui.files_dir
	ui.files_dir = path.get_base_dir()
	ui.open_scan(path)
	var wait := func() -> void:
		var start := Time.get_ticks_msec()
		frames()
		while ui.scan.state.get("busy", false) and Time.get_ticks_msec() - start < 20000:
			await process_frame
			frames()
		frames()
	await wait.call()
	ui.action("scan_plane")
	ui.scan.next()
	await wait.call()
	ui.action("scan_sketch")
	frames(2)
	ui.view.finish()
	frames(2)
	check(ui.active != 0, "a sketch on the scan: " + ui._toast)
	var pl: Transform3D = ui.sketch.view.transform
	check(absf(pl.basis.z.dot(t.basis.z)) > 0.9999 and absf((pl.origin - t.origin).dot(t.basis.z)) < 0.02, "the sketch is on the inclined plane: %s" % pl)
	var box: Rect2 = ui.scan.near_box()
	check(absf(box.size.x - 40.0) < 1.0 and absf(box.size.y - 40.0) < 1.0, "the points show the circle: %s" % box)
	await shot("scan_sketch_core")
	var c := box.get_center()
	cad.exec({"cmd": "sketch.add", "kind": "circle", "points": [[c.x, c.y], [c.x + 20.0, c.y]]})
	ui.sync()
	frames(2)
	await shot("scan_sketch_circle")
	ui.action("finish_sketch")
	ui.exec({"cmd": "feature.add", "type": "pad", "sketch": int(st()["features"][-1]["id"]), "length": "30", "reversed": pl.basis.z.dot(t.basis.z) > 0.0, "op": "new"})
	await solid("a post on the scan")
	ui.fit()
	ui.view.finish()
	frames(2)
	check(ui.scan.node.visible and absf(volume() - PI * 400.0 * 30.0) < 400.0, "the solid and the scan are visible: %f" % volume())
	await shot("scan_and_solid")
	# The part file keeps the link. The open closes the old scan first.
	var link: Dictionary = st()["scan"].duplicate(true)
	var where: AABB = ui.scan.bounds()
	check(link.get("file", "") == path.get_file(), "the part has a link: %s" % link)
	var part_file := path.get_basename() + ".vrcad"
	check(ui.exec({"cmd": "save", "path": part_file}).get("ok", false), "save")
	ui.exec({"cmd": "new"})
	frames()
	check(st()["scan"].is_empty() and not ui.scan.node.visible, "a new part has no scan")
	ui.scan.saved = ""   # As after a start of the app: the scan is not in memory.
	ui.exec({"cmd": "load", "path": part_file})
	await wait.call()
	check(st()["scan"] == link and ui.scan.node.visible and not ui.scan.active, "the part opens its scan: %s, %s" % [st()["scan"], ui._toast])
	check(ui.scan.bounds().position.distance_to(where.position) < 0.01, "the scan has the same position")
	DirAccess.remove_absolute(part_file)
	DirAccess.remove_absolute(path)
	ui.files_dir = files
	ui.scan.shown = false
	frames()

## Cancel in the number pad changes nothing, also not the Redo steps (issue 155).
func cancel_pad() -> void:
	ui.exec({"cmd": "new"})
	for i in 2:
		ui.exec({"cmd": "feature.add", "type": "box", "x": "10", "y": "10", "z": "10", "at": [i * 30, 0, 0], "op": "new"})
	ui.exec({"cmd": "undo"})
	await solid("one box")
	ui.part_files._dirty = false
	ui._shown = int(st()["features"][0]["id"])
	ui._show_table("feature")
	press_item(ui.table, "size:z")
	ui.keypad.enter("30", true)
	frames(60)
	check(st()["features"][0]["z"] == "30", "the model shows the new value")
	ui.keypad.key("cancel")
	frames()
	check(st()["features"][0]["z"] == "10" and st()["can_redo"] and not ui.part_files._dirty and ui.questions._live.is_empty(), "the old value and Redo come back: %s" % st()["features"][0])
	ui.table.visible = false
	ui.action("redo")
	await solid("Redo after Cancel")
	check(st()["features"].size() == 2 and st()["features"][0]["z"] == "10" and absf(volume() - 2000.0) < 1.0, "two boxes: %f" % volume())

## A hole directly on a flat face (issue 44), with a screw size (issue 13).
func hole_on_face() -> void:
	ui.exec({"cmd": "new"})
	ui.exec({"cmd": "feature.add", "type": "box", "x": "40", "y": "40", "z": "10", "at": [10, 0, 0], "op": "new"})
	await solid("plate for a hole")
	side_view()
	ui.view.finish()
	check(ui.part.can("hole"), "Hole needs no sketch")
	var steps: int = st()["features"].size()
	ui.action("hole")
	aim3(Vector3(10.4, -0.3, 10))
	check(ui.part.hover != null and ui.part.hover.get("text", "") == "Centre of the face" and ui.part.hover["p"].is_equal_approx(Vector3(10, 0, 10)), "snap to the centre of the face: %s" % [ui.part.hover])
	await shot("hole_face")
	pull()
	check(ui.part.want() == "diameter" and ui.keypad.visible, "the pad asks for the diameter")
	await shot("hole_pad")
	press_item(ui.keypad, "extra")
	check(not ui.keypad.visible and ui.table.visible and ui._table_kind == "screws", "the table of the screws")
	frames(2)
	await shot("hole_screws")
	press_item(ui.table, "screw:M6:normal")
	check(ui.part.want() == "pull" and not ui.table.visible and is_equal_approx(ui.part._size, 6.6), "M6 gives the diameter: %f" % ui.part._size)
	stick(Vector2(0, -1))
	aim(Vector3(0.6, 1.5, -0.3))
	frames(2)
	await shot("hole_preview")
	pull()
	await solid("a hole on a face")
	var cut := PI * (3.3 * 3.3 * 3.6 + 5.5 * 5.5 * 6.4)
	check(absf(16000.0 - volume() - cut) < 6.0, "a counterbore for M6: %f, not %f" % [16000.0 - volume(), cut])
	check(st()["features"].size() == steps + 2 and ui.active == 0 and not ui.part.sketches.has(0) and ui._depth == 0, "a sketch and a hole: %s" % [st()["features"].map(func(f: Dictionary) -> String: return f["type"])])
	var sk := int(st()["features"][-2]["id"])
	ui.action("undo")
	await solid("undo of the hole")
	check(st()["features"].size() == steps, "one undo step")
	ui.action("redo")
	await solid("redo of the hole")
	# The history changes the screw.
	ui._shown = int(st()["features"][-1]["id"])
	ui._show_table("feature")
	frames(2)
	await shot("hole_history")
	check(ui.table.find("size:diameter").is_empty() and ui.table.find("option:countersink").is_empty(), "the screw gives the sizes")
	press_item(ui.table, "head")
	press_item(ui.table, "head")
	press_item(ui.table, "fit")
	await solid("coarse, no head")
	check(absf(16000.0 - volume() - PI * 3.5 * 3.5 * 10.0) < 4.0, "coarse clearance for M6: %f" % (16000.0 - volume()))
	press_item(ui.table, "screws")
	press_item(ui.table, "screw:M3:thread")
	await solid("M3 thread")
	check(absf(16000.0 - volume() - PI * 1.25 * 1.25 * 10.0) < 2.0 and ui._table_kind == "feature", "a hole for an M3 thread: %f" % (16000.0 - volume()))
	var round := 0
	for n in range(1, 9):
		if cad.exec({"cmd": "face_info", "body": 1, "face": n}).get("kind", "") == "cylinder":
			round = n
	check(is_equal_approx(ui.part.asking._pitch(1, round), 0.5), "the pitch is for M3, not for M2.5: %f" % ui.part.asking._pitch(1, round))
	press_item(ui.table, "screws")
	press_item(ui.table, "screw:")
	type("8")
	await solid("a typed diameter")
	check(not st()["features"][-1].has("screw") and absf(16000.0 - volume() - PI * 160.0) < 5.0, "the diameter replaces the screw: %f" % (16000.0 - volume()))
	ui.table.visible = false
	# The sketch stays, and the point can move.
	ui.exec({"cmd": "sketch.open", "sketch": sk})
	check(ui.active == sk and ui.sketch.view.points.size() == 1, "the sketch of the hole opens")
	ui.action("finish_sketch")
	# In the hole, the pointer finds the centre. On the side, it finds the grid.
	ui.part.sel.clear()
	side_view()
	ui.view.finish()
	ui.action("hole")
	aim3(Vector3(20, 0, 10))
	check(ui.part.hover != null and ui.part.hover["text"].contains(","), "a free position: %s" % [ui.part.hover])
	ui.exec({"cmd": "feature.add", "type": "cylinder", "radius": "3", "height": "10", "at": [0, 10, 0], "op": "cut"})
	await solid("a second hole")
	aim3(Vector3(20, 0, 10))
	aim3(Vector3(0, 10, 10))
	check(ui.part.hover != null and ui.part.hover.get("text", "") == "Centre of the round edge" and ui.part.hover["p"].is_equal_approx(Vector3(0, 10, 10)), "the centre of a hole: %s" % [ui.part.hover])
	aim3(Vector3(20, 0, 10))
	pull()
	ui.keypad.key("cancel")
	frames()
	check(ui.part.tool == "select" and not ui.part.sketches.has(0) and st()["features"].size() == steps + 3, "Cancel changes nothing")
	# Close on the table of the screws stops the tool.
	ui.action("hole")
	aim3(Vector3(20, 0, 10))
	pull()
	press_item(ui.keypad, "extra")
	press_item(ui.table, "screw:")
	check(ui.keypad.visible and ui.part.want() == "diameter" and not ui.table.visible, "back to the number pad")
	press_item(ui.keypad, "extra")
	push("high")
	check(ui.part.tool == "select" and not ui.table.visible, "B stops the tool and closes the table")

## Fillet and Chamfer use the edges of a face, a smooth chain, or all edges (issue 49).
func many_edges() -> void:
	ui.exec({"cmd": "new"})
	ui.exec({"cmd": "feature.add", "type": "box", "x": "40", "y": "40", "z": "10", "at": [0, 0, 0], "op": "new"})
	await solid("plate for edges")
	side_view()
	ui.view.finish()
	ui.action("chamfer")
	frames(2)
	check(ui.part.suggestions() == ["all_edges"], "the panel offers all edges: %s" % [ui.part.suggestions()])
	aim3(Vector3(5, 5, 10))
	check(ui.part.hover != null and ui.part.hover["kind"] == "face", "a face for its edges")
	pull()
	check(ui.part.picks.size() == 4, "the edges of a face: %d" % ui.part.picks.size())
	await shot("edges_face")
	pull()
	check(ui.part.picks.is_empty(), "the second pull removes them")
	press_item(ui.hand_panel, "all_edges")
	check(ui.part.picks.size() == 12, "all edges: %d" % ui.part.picks.size())
	push("low")
	type("1")
	await solid("chamfer of all edges")
	check(volume() < 15900.0 and volume() > 15700.0 and st()["features"].size() == 2, "12 chamfers: %f" % volume())
	# Change the edges of the finished feature.
	ui.part.change_elements(int(st()["features"][-1]["id"]))
	await solid("the solid before the chamfer")
	frames(2)
	aim3(Vector3(5, 5, 10))
	pull()
	check(ui.part.picks.size() == 8, "the face removes its 4 edges: %d" % ui.part.picks.size())
	push("low")
	await solid("chamfer of 8 edges")
	check(ui.part.tool == "select" and volume() > 15750.0, "8 chamfers: %f" % volume())
	# Issue 242: a chamfer with two sizes, or with a size and an angle
	ui.exec({"cmd": "new"})
	ui.exec({"cmd": "feature.add", "type": "box", "x": "40", "y": "40", "z": "10", "at": [0, 0, 0], "op": "new"})
	await solid("plate for a chamfer with two sizes")
	side_view()
	aim3(Vector3(0, -20, 10))
	pull()
	ui.action("chamfer")
	check(ui.keypad.visible and ui.keypad._extra[0] == "Type: one size", "the pad shows the type of the chamfer: %s" % [ui.keypad._extra])
	ui.keypad.key("extra")
	check(ui.keypad.visible and ui.keypad._extra[0] == "Type: two sizes" and ui.keypad.title.begins_with("First size"), "the key changes the type: %s" % ui.keypad.title)
	type("1")
	check(ui.keypad.visible and ui.keypad.title.begins_with("Second size"), "the pad asks for the second size: %s" % ui.keypad.title)
	type("4")
	await solid("chamfer with two sizes")
	frames(2)
	check(absf(volume() - 15920.0) < 0.01, "a chamfer of 1 and 4 mm: %f" % volume())
	check(ui._table_kind == "feature" and ui.table.visible, "the table of the chamfer opens")
	var cut_: int = int(st()["features"][-1]["id"])
	check(ui.part.handle.valid and ui.part.handle2.valid and absf(ui.part.handle._dir.y) > 0.99 and ui.part.handle2._dir.z < -0.99, "one arrow on each face: %s, %s" % [ui.part.handle._dir, ui.part.handle2._dir])
	check(ui.part.handle._name == "Size" and ui.part.handle2._name == "Second size", "the names of the arrows: %s, %s" % [ui.part.handle._name, ui.part.handle2._name])
	await shot("chamfer_two_sizes")
	press_item(ui.table, "option:flip")
	await solid("the other face has the first size")
	frames(2)
	check(st()["features"][-1].get("flip", false) and ui.part.handle._dir.z < -0.99 and absf(volume() - 15920.0) < 0.01, "one button changes the two faces")
	press_item(ui.table, "chamfer_type")
	await solid("chamfer with an angle")
	frames(2)
	check(str(st()["features"][-1].get("angle", "")) == "45" and absf(volume() - 15980.0) < 0.01 and not ui.part.handle2.valid, "a size and an angle: %f" % volume())
	press_item(ui.table, "chamfer_type")
	await solid("chamfer with one size")
	check(not st()["features"][-1].has("angle") and not st()["features"][-1].has("flip") and absf(volume() - 15980.0) < 0.01, "one size again")
	ui.exec({"cmd": "feature.delete", "feature": cut_})
	await solid("no chamfer")
	aim3(Vector3(0, -20, 10))
	pull()
	ui.voice_command("chamfer two by three", "chamfer", "", "2", "3")
	await solid("a spoken chamfer")
	check(absf(volume() - 15880.0) < 0.01 and str(st()["features"][-1].get("radius2", "")).begins_with("3"), "a spoken chamfer with two sizes: %f" % volume())
	# A smooth chain around round corners
	ui.exec({"cmd": "new"})
	ui.exec({"cmd": "feature.add", "type": "box", "x": "40", "y": "40", "z": "10", "at": [0, 0, 0], "op": "new"})
	await solid("plate for a chain")
	var up := range(1, 13).filter(func(n: int) -> bool: return absf(cad.exec({"cmd": "edge_info", "body": 1, "edge": n})["middle"][2] - 5.0) < 1e-6)
	ui.exec({"cmd": "feature.add", "type": "fillet", "body": 1, "edges": up, "radius": "5"})
	await solid("round corners")
	side_view()
	aim3(Vector3(5, 5, 10))
	pull()
	ui.action("chamfer")
	check(ui.part.want() == "radius" and ui.part.data["edges"].size() == 8, "a selected face gives its edges: %s" % [ui.part.data])
	ui.keypad.key("cancel")
	aim3(Vector3(0, -20, 10))
	pull()
	check(ui.part.sel.size() == 1 and ui.part.sel[0]["kind"] == "edge", "one edge: %s" % [ui.part.sel])
	ui.voice_command("smooth edges", "smooth_edges", "", "")
	check(ui.part.sel.size() == 8, "the chain has 8 edges: %d" % ui.part.sel.size())
	ui.action("fillet")
	check(ui.part.want() == "radius", "the fillet uses the selected chain")
	await shot("edges_chain")
	type("1")
	await solid("fillet of the chain")
	aim3(Vector3(5, 5, 10))
	pull()
	check(ui.part.sel.size() == 1 and ui.part.sel[0]["kind"] == "face", "a face: %s" % [ui.part.sel])
	ui.action("chamfer")
	check(ui.part.want() == "edge?" and ui._toast.begins_with("This face has no edges"), "a fillet leaves no sharp edge on the face: %s" % ui._toast)
	ui.part.cancel()

## Issues 52 and 53: exact positions, a moved solid, and patterns around an edge or a face.
func positions() -> void:
	ui.exec({"cmd": "new"})
	ui.exec({"cmd": "feature.add", "type": "box", "x": "40", "y": "40", "z": "10", "at": [0, 0, 0], "op": "new"})
	await solid("plate for the positions")
	side_view()
	ui.view.finish()
	ui.action("box")
	for a: Array in [[Vector3(20, 20, 10), "Corner"], [Vector3(0, 20, 10), "Middle of the edge"], [Vector3(0, 0, 10), "Centre of the face"]]:
		aim3(a[0] + Vector3(-0.4, -0.3, 0))
		check(ui.part.hover != null and ui.part.hover.get("text", "") == a[1] and (ui.part.hover["p"] as Vector3).is_equal_approx(a[0]), "%s: %s" % [a[1], ui.part.hover])
	aim3(Vector3(9.8, 10.1, 10))
	check(ui.part.hover != null and not ui.part.hover.has("text"), "a free place on the grid: %s" % [ui.part.hover])
	aim3(Vector3(20, 20, 10))
	await shot("position_corner")
	pull()
	for v: String in ["10", "10", "10"]:
		ui.keypad.text = v
		ui.keypad.key("ok")
	await solid("a box on the corner")
	var small := int(st()["features"][-1]["id"])
	check(ui.part.bodies.size() == 2, "two solids")
	# The table accepts a variable for the position.
	ui.exec({"cmd": "var.set", "name": "px", "expr": "5"})
	ui._shown = small
	ui._show_table("feature")
	press_item(ui.table, "place:0")
	ui.keypad.text = "px * 2"
	ui.keypad.key("ok")
	await solid("a variable for the position")
	check(st()["features"][-1]["at"][0] == "px * 2" and is_equal_approx(ui.part.bodies[small]["mesh"].get_aabb().position.x, 5.0), "position X uses the variable: %s" % [st()["features"][-1]["at"]])
	check(not ui.table.find("place:0").is_empty() and ui.table.find("place:0")["text"] == "px * 2", "the table shows the expression")
	ui.table.visible = false
	# A corner of the small box goes to a corner of the plate.
	ui.action("move_solid")
	aim3(Vector3(5, 25, 20))
	check(ui.part.hover != null and ui.part.hover.get("text", "") == "Corner" and ui.part.hover["body"] == small, "a corner of the small box: %s" % [ui.part.hover])
	pull()
	aim3(Vector3(-20, 20, 10))
	check(ui.part.want() == "to" and ui.part.preview._ghost.visible and ui.part.preview._ghost.position.is_equal_approx(Vector3(-25, -5, -10)), "the lines show the new position: %s" % ui.part.preview._ghost.position)
	await shot("move_ghost")
	pull()
	await solid("a moved solid")
	var move: Dictionary = st()["features"][-1]
	check(move["type"] == "transform" and move["dx"] == "-25" and move["dy"] == "-5" and move["dz"] == "-10", "the distances: %s" % [move])
	check(ui.part.bodies[small]["mesh"].get_aabb().position.is_equal_approx(Vector3(-20, 10, 0)), "the new place: %s" % ui.part.bodies[small]["mesh"].get_aabb())
	frames(2)
	check(ui.table.visible and ui._shown == int(move["id"]) and not ui.table.find("size:rz").is_empty() and ui.table.find("copy:mirror3d").is_empty() and not ui.part.preview._ghost.visible, "the table has the distances and the angles")
	await shot("move_table")
	press_item(ui.table, "size:rz")
	ui.keypad.text = "45"
	ui.keypad.key("ok")
	await solid("a turned solid")
	check(absf(ui.part.bodies[small]["mesh"].get_aabb().size.x - 10.0 * sqrt(2.0)) < 1e-3, "turned by 45 degrees: %s" % ui.part.bodies[small]["mesh"].get_aabb())
	ui.table.visible = false
	# A without a second point: only the table
	ui.action("move_solid")
	aim3(Vector3(20, 20, 10))
	pull()
	ui.right.low = true
	frames()
	ui.right.low = false
	frames()
	await solid("a movement of zero")
	check(st()["features"][-1]["type"] == "transform" and st()["features"][-1]["dx"] == "0" and ui.table.visible, "A gives the table: %s" % [st()["features"][-1]])
	ui.table.visible = false

func pattern_axes() -> void:
	ui.exec({"cmd": "new"})
	ui.exec({"cmd": "feature.add", "type": "cylinder", "radius": "20", "height": "10", "at": [30, 0, 0], "op": "new"})
	var plate := int(st()["features"][-1]["id"])
	await solid("round plate")
	ui.exec({"cmd": "feature.add", "type": "cylinder", "radius": "2", "height": "10", "at": [42, 0, 0], "op": "cut", "body": plate})
	await solid("one hole")
	var hole := int(st()["features"][-1]["id"])
	var one := volume()
	side_view()
	ui.view.finish()
	ui._shown = hole
	ui._show_table("feature")
	press_item(ui.table, "copy:polar3d")
	check(ui.part.tool == "polar3d" and ui.part.sources == ([hole] as Array[int]), "a round pattern of the hole")
	aim3(Vector3(30, 20, 10))
	check(ui.part.hover != null and ui.part.hover["kind"] in ["edge", "face"], "the round edge is the axis: %s" % [ui.part.hover])
	await shot("pattern_axis")
	pull()
	for v: String in ["6", "360"]:
		ui.keypad.text = v
		ui.keypad.key("ok")
	await solid("a circle of holes")
	check(absf(one - volume() - PI * 200.0) < 8.0 and st()["features"][-1].get("axis_edge", st()["features"][-1].get("axis_face", false)), "six holes: %f, not %f" % [one - volume(), PI * 200.0])
	# A mirror at a flat face, and a line pattern along an edge
	ui.exec({"cmd": "new"})
	ui.exec({"cmd": "feature.add", "type": "box", "x": "20", "y": "20", "z": "20", "at": [60, 0, 0], "op": "new"})
	await solid("a box for the mirror")
	side_view()
	ui.view.finish()
	ui.action("mirror3d")
	aim3(Vector3(62, 3, 20))
	check(ui.part.hover != null and ui.part.hover["kind"] == "face", "a flat face for the mirror: %s" % [ui.part.hover])
	pull()
	await solid("mirror at a face")
	check(absf(volume() - 16000.0) < 1.0 and is_equal_approx(ui.part.bounds().size.z, 40.0), "the box is two times as high: %s" % ui.part.bounds())
	ui.action("undo")
	await solid("undo of the mirror")
	ui.action("linear3d")
	aim3(Vector3(60, 10, 20))
	check(ui.part.hover != null and ui.part.hover["kind"] == "edge", "a straight edge for the direction: %s" % [ui.part.hover])
	pull()
	for v: String in ["2", "30"]:
		ui.keypad.text = v
		ui.keypad.key("ok")
	await solid("line pattern along an edge")
	check(absf(volume() - 16000.0) < 1.0 and is_equal_approx(ui.part.bounds().size.x, 50.0), "a copy along the edge: %s" % ui.part.bounds())
	# Issue 192: the user points to the faces of a boss and its hole, and copies both.
	ui.exec({"cmd": "new"})
	for c: Dictionary in [{"x": "60", "y": "60", "z": "5", "at": [0, 0, 0], "op": "new"}, {"x": "10", "y": "10", "z": "10", "at": [-20, 0, 0], "op": "add"}, {"x": "4", "y": "4", "z": "20", "at": [-20, 0, -5], "op": "cut"}]:
		c.merge({"cmd": "feature.add", "type": "box"})
		ui.exec(c)
	await solid("a plate with a boss and a hole")
	var three: Array = st()["features"].map(func(f: Dictionary) -> int: return int(f["id"]))
	var plate_id: int = three[0]
	var face_of := func(id: int) -> Dictionary: return {"kind": "face", "body": plate_id, "n": ui.part.preview._faces_of(id)[0][1], "p": Vector3.ZERO}
	ui.part.sel.assign([face_of.call(three[2])])
	check(ui.part.suggestions().has("copy_feature") and ui.part.suggestions().size() <= 7, "the hand panel can copy the feature: %s" % [ui.part.suggestions()])
	ui.action("linear3d")
	check(ui.table.visible and ui._table_kind == "message" and ui.part.tool == "select", "the app asks what to copy")
	press_item(ui.table, "answer:1")
	check(ui.part.tool == "linear3d" and ui.part.sources.is_empty() and ui.part.data.get("body") == plate_id, "the full solid")
	ui.action("select")
	var was_volume := volume()
	ui.part.sel.assign([face_of.call(three[2]), face_of.call(three[1])])
	ui.action("copy_feature")
	await shot("copy_feature")
	press_item(ui.table, "answer:2")
	check(ui.part.tool == "linear3d" and ui.part.sources.size() == 2 and ui.part.want() == "axis", "two features for one pattern: %s" % [ui.part.sources])
	ui.part._take({"kind": "axis", "axis": "X"})
	for v: String in ["3", "20"]:
		ui.keypad.text = v
		ui.keypad.key("ok")
	await solid("two features, three times")
	check(absf(volume() - was_volume - 2.0 * (500.0 - 160.0)) < 1.0, "each copy has its hole: %f" % (volume() - was_volume))
	ui._shown = int(st()["features"][-1]["id"])
	ui._show_table("feature")
	await shot("pattern_table")
	check(ui.table.items.any(func(i: Dictionary) -> bool: return str(i.get("text", "")) == "Box 2, Box 3"), "the table tells what the pattern copies")
	ui.table.visible = false
	# A main axis is still available, and the last element of the selection is the axis.
	ui.action("polar3d")
	aim3(Vector3(0, 0, ui.part.pick._axis_length() * 0.7))
	check(ui.part.hover != null and ui.part.hover["kind"] == "axis", "the Z axis: %s" % [ui.part.hover])
	ui.action("cancel")

func box_of(id: int) -> AABB:
	return ui.part.bodies[id]["mesh"].get_aabb()

## Hide, name, color, copy, print side and the export of a flat face.
func solid_looks() -> void:
	ui.table.visible = false
	ui.action("select")
	ui.files_dir = OS.get_user_data_dir().path_join("look_files_%d" % OS.get_process_id())
	DirAccess.make_dir_recursive_absolute(ui.files_dir)
	ui.exec({"cmd": "new"})
	ui.exec({"cmd": "feature.add", "type": "box", "x": "40", "y": "40", "z": "10", "op": "new", "at": [0, 0, 0]})
	var a := int(st()["features"][-1]["id"])
	ui.exec({"cmd": "feature.add", "type": "box", "x": "10", "y": "10", "z": "10", "op": "new", "at": [0, 0, 10]})
	var b := int(st()["features"][-1]["id"])
	await solid("two boxes")
	side_view()
	var part: RefCounted = ui.part
	aim3(Vector3(2, -2.5, 20))
	check(part.hover != null and part.hover.get("body", 0) == b, "the small box is in front: %s" % [part.hover])
	pull()
	frames()
	check(part.suggestions().has("hide_solid"), "the panel can hide the solid: %s" % [part.suggestions()])
	ui.action("hide_solid")
	frames()
	check(part.is_hidden(b) and not part.bodies[b]["node"].visible and part.sel.is_empty(), "the small box is hidden")
	check(part.bounds().is_equal_approx(box_of(a)), "the view uses the visible solids only")
	aim3(Vector3(2, -2.5, 10))
	check(part.hover != null and part.hover["body"] == a, "a hidden solid does not stop the pointer: %s" % [part.hover])
	check(part.suggestions()[0] == "show_solids", "the panel can show the solids: %s" % [part.suggestions()])
	pull()
	ui.action("only_solid")
	check(part.hidden_solids() == 1 and not part.is_hidden(a), "only the plate")
	ui.action("show_solids")
	frames()
	check(part.hidden_solids() == 0 and part.bodies[b]["node"].visible, "all solids")
	cad.exec({"cmd": "undo"})
	frames()
	check(part.is_hidden(b) and not part.bodies[b]["node"].visible, "undo hides it again")
	# The table: name, color, show
	ui.action("solids")
	press_item(ui.table, "bhide:%d" % b)
	check(part.hidden_solids() == 0, "Show in the table")
	press_item(ui.table, "bname:%d" % b)
	ui.keypad.text = "lid"
	ui.keypad.key("ok")
	press_item(ui.table, "bcolor:%d" % b)
	await shot("solid_colors")
	press_item(ui.table, "color:Red")
	frames()
	check(part.solid_name(b) == "lid" and part.color_of(b).is_equal_approx(part.COLORS["Red"]) and part.color_of(a) == part.SOLID_COLOR, "a name and a color")
	check(part.bodies[b]["node"].material_override.albedo_color.is_equal_approx(part.COLORS["Red"]) and part.bodies[a]["node"].material_override != part.bodies[b]["node"].material_override, "the color is on the solid")
	check(ui._table_kind == "solids" and ui.table.find("bname:%d" % b)["text"] == "lid", "the table has the name")
	await shot("solids_table")
	ui.action("section")
	frames(2)
	check(part.bodies[b]["node"].material_override.get_shader_parameter("color").is_equal_approx(part.COLORS["Red"]), "the section view keeps the color")
	ui.section.stop()
	frames(2)
	check(part.bodies[b]["node"].material_override is StandardMaterial3D, "the color after the section view")
	# Print side of the plate: its side face at y = -20
	ui.table.visible = false
	part.sel.clear()
	aim3(Vector3(9, -20, 5))
	pull()
	check(part.can("print_side"), "a flat face: %s" % [part.sel])
	ui.action("print_side")
	await solid("the print side")
	check(int(part.look(a).get("print_face", 0)) == int(part.sel[0]["n"]) and box_of(a).size.is_equal_approx(Vector3(40, 40, 10)), "the print side: %s" % [part.look(a)])
	ui._show_table("exports")
	check(ui.table.find("export:dxf").get("off", true) == false, "a flat face can be a DXF file")
	await shot("export_face")
	ui.part_files._file = "plate"
	press_item(ui.table, "export:dxf")
	check(FileAccess.get_file_as_string(ui.files_dir.path_join("plate.dxf")).count("LINE") >= 4, "the DXF file has the outline")
	ui._show_table("exports")
	ui.exchange._which = 1
	press_item(ui.table, "export:stl")
	var made := DirAccess.get_files_at(ui.files_dir)
	check(made.size() == 2, "the STL file: %s" % [made])
	for f in made:
		if f.ends_with(".stl"):
			var bytes := FileAccess.get_file_as_bytes(ui.files_dir.path_join(f))
			var low := INF
			var high := -INF
			for i in bytes.decode_u32(80):
				for j in 3:
					var z := bytes.decode_float(84 + i * 50 + 12 + j * 12 + 8)
					low = minf(low, z)
					high = maxf(high, z)
			check(absf(low) < 1e-3 and absf(high - 40.0) < 1e-3, "the plate stands on its side: %s to %s" % [low, high])
	ui.exchange._which = 0
	ui._show_table("solids")
	press_item(ui.table, "bprint:%d" % a)
	check(not part.look(a).has("print_face"), "no print side")
	ui.table.visible = false
	# Copy solid: the lid beside the plate. The copy follows the first solid.
	part.sel.clear()
	ui.action("copy_solid")
	aim3(Vector3(5, 5, 20))
	pull()
	aim3(Vector3(20, 20, 10))
	check(part.want() == "to" and part.preview._ghost.visible, "the lines show the copy")
	pull()
	await solid("a copied solid")
	var c := int(st()["features"][-1]["id"])
	check(st()["features"][-1]["type"] == "copy" and part.bodies.size() == 3 and box_of(c).position.is_equal_approx(Vector3(10, 10, 0)) and ui.table.visible, "the copy: %s" % box_of(c))
	ui.exec({"cmd": "feature.edit", "feature": b, "x": "12"})
	await solid("a new size")
	check(is_equal_approx(box_of(c).size.x, 12.0), "the copy follows the first solid: %s" % box_of(c))
	ui.table.visible = false
	# A line pattern as a new solid, with the thumbstick
	part.sel.clear()
	ui.action("linear3d")
	check(part.op == "add" and part.prompt().contains("Join"), "a pattern joins its copies: %s" % part.prompt())
	ui.action("select")
	ui.exec({"cmd": "feature.add", "type": "linear", "body": b, "axis": "Z", "count": "3", "step": "20", "op": "new"})
	await solid("a pattern as a new solid")
	var l := int(st()["features"][-1]["id"])
	check(part.bodies.has(l) and part.bodies.size() == 4, "the copies are a new solid: %s" % [part.bodies.keys()])
	ui._shown = l
	ui._show_table("feature")
	check(ui.table.find("join_copies")["text"] == "New solid", "the table tells it")
	press_item(ui.table, "join_copies")
	await solid("a joined pattern")
	check(not part.bodies.has(l) and part.bodies.size() == 3, "Join: %s" % [part.bodies.keys()])
	press_item(ui.table, "join_copies")
	await solid("new solid again")
	check(part.bodies.has(l), "New solid")
	ui.table.visible = false

## A saved part in the open part.
func saved_part() -> void:
	ui.exec({"cmd": "new"})
	ui.part_files._file = ""
	ui.exec({"cmd": "var.set", "name": "h", "expr": "8"})
	ui.exec({"cmd": "feature.add", "type": "box", "x": "10", "y": "10", "z": "h", "op": "new"})
	await solid("a part for the library")
	ui.part_files._save_as("knob")
	ui.exec({"cmd": "new"})
	ui.part_files._file = ""
	ui.exec({"cmd": "var.set", "name": "h", "expr": "3"})
	ui._show_table("imports")
	check(ui.table.find("import:knob.vrcad").get("text", "") == "knob", "the list has the saved part")
	await shot("imports")
	press_item(ui.table, "import:knob.vrcad")
	await solid("the saved part")
	frames(2)
	var id := int(st()["features"][-1]["id"])
	check(st()["features"].size() == 1 and ui.part.bodies.has(id) and is_equal_approx(box_of(id).size.z, 8.0), "one feature with the solid")
	check(st()["variables"].size() == 1 and is_equal_approx(st()["variables"][0]["value"], 3.0), "the variable of the open part does not change")
	check(ui.table.visible and ui._table_kind == "feature" and not ui.table.find("place:0").is_empty() and not ui.table.find("reload").is_empty(), "the table has the position and \"Read again\"")
	await shot("saved_part")
	# The saved part changes.
	ui.part_files._save_as("open_one")
	ui.part_files._open_part("knob")
	ui.exec({"cmd": "var.set", "name": "h", "expr": "15"})
	ui.part_files._save_as("knob")
	ui.part_files._open_part("open_one")
	await solid("the open part again")
	check(is_equal_approx(box_of(id).size.z, 8.0), "the open part keeps the old solid")
	ui._shown = id
	ui._show_table("feature")
	press_item(ui.table, "reload")
	await solid("read again")
	check(is_equal_approx(box_of(id).size.z, 15.0), "the new solid: %s" % box_of(id))
	DirAccess.remove_absolute(ui.files_dir.path_join("knob.vrcad"))
	press_item(ui.table, "reload")
	check(ui._toast_bad, "a lost file gives a message")
	ui._show_table("imports")
	check(ui.table.find("import:open_one.vrcad").is_empty(), "the open part is not in the list")
	ui.table.visible = false

## Files to and from the folder Download, with a normal folder and a false file selector.
func downloads() -> void:
	ui.table.visible = false
	ui._show_table("imports")
	check(ui.table.find("pick").is_empty(), "a device without Download has no button")
	var down := OS.get_user_data_dir().path_join("download_%d" % OS.get_process_id())
	ui.transfer.folder = down.path_join("OccuCAD")
	ui.exec({"cmd": "new"})
	ui.part_files._file = "peg"
	ui.exec({"cmd": "feature.add", "type": "box", "x": "10", "y": "10", "z": "4", "op": "new"})
	await solid("a part for the download")
	ui._show_table("exports")
	press_item(ui.table, "export:stl")
	check(ui._table_kind == "message", "the export asks about Download")
	await shot("to_download")
	press_item(ui.table, "answer:0")
	check(await copied(), "the copy has an end")
	check(FileAccess.get_md5(down.path_join("OccuCAD/peg.stl")) == FileAccess.get_md5(ui.files_dir.path_join("peg.stl")) and ui.questions._message["title"] == "The copy is complete", "the file is in Download")
	# A copy that does not work keeps the file that is there.
	var TC: GDScript = ui.transfer.get_script()
	var destination := down.path_join("OccuCAD/kept.vrcad")
	var source := down.path_join("copy_source.vrcad")
	var existing_temp := destination + ".copy"
	for pair: Array in [[destination, "old copy"], [source, ""], [existing_temp, "other file"]]:
		var f := FileAccess.open(pair[0], FileAccess.WRITE)
		f.store_string(pair[1])
		f.close()
	check(not TC.copy(source, destination) and FileAccess.get_file_as_string(destination) == "old copy", "an empty source keeps the old copy")
	var absent := down.path_join("OccuCAD/absent.vrcad")
	check(not TC.copy(source, absent) and not FileAccess.file_exists(absent), "an empty source makes no new file")
	var sf := FileAccess.open(source, FileAccess.WRITE)
	sf.store_string("new copy")
	sf.close()
	check(TC.copy(source, destination) and FileAccess.get_file_as_string(destination) == "new copy", "a complete copy replaces the old copy")
	check(TC.copy(destination, destination) and FileAccess.get_file_as_string(destination) == "new copy", "a copy to the same file keeps it")
	check(FileAccess.get_file_as_string(existing_temp) == "other file" and not FileAccess.file_exists(destination + ".copy1") and not FileAccess.file_exists(absent + ".copy"), "the copy leaves no temporary file and keeps other files")
	# A file that is there from the browser. The selector gives an address with special characters.
	var got := down.path_join("my knob.stl")
	DirAccess.copy_absolute(ui.files_dir.path_join("peg.stl"), got)
	ui.transfer.show_selector = func(back: Callable) -> int:
		back.call_deferred(true, PackedStringArray([got]), 0)
		return OK
	ui.exec({"cmd": "new"})
	ui._show_table("imports")
	await shot("from_download")
	press_item(ui.table, "pick")
	check(ui.transfer.picking, "the selector is open")
	await process_frame
	check(await copied(), "the file arrives")
	await solid("an import from Download")
	check(FileAccess.file_exists(ui.files_dir.path_join("my knob.stl")) and st()["features"].size() == 1 and st()["features"][0]["type"] == "import", "the import: %s" % [st()["features"]])
	# No file, a different type, no selector, no answer
	ui.exchange._receive_file("")
	check(ui._toast == "No file is selected.", "no file")
	FileAccess.open(down.path_join("a.pdf"), FileAccess.WRITE).store_string("text")
	ui.exchange._receive_file(down.path_join("a.pdf"))
	check(ui.questions._message["title"] == "The app cannot read this file", "a type that the app cannot read")
	ui.exchange._receive_file(down.path_join("lost.stl"))
	check(await copied(), "the end of a bad copy")
	check(ui.questions._message["title"] == "The copy did not work" and not FileAccess.file_exists(ui.files_dir.path_join("lost.stl")), "a lost file")
	ui.transfer.show_selector = func(_b: Callable) -> int: return ERR_UNAVAILABLE
	ui.exchange._pick_file()
	check(ui.questions._message["title"] == "The file selector does not open" and not ui.transfer.picking, "no selector")
	ui.transfer.show_selector = func(_b: Callable) -> int: return OK
	ui.exchange._pick_file()
	ui.notification(Node.NOTIFICATION_APPLICATION_RESUMED)
	ui.frame(5.0)
	check(ui.table.visible and ui.questions._message["title"] == "There is no file from the selector", "no answer from the selector")
	ui.transfer._picked(false, PackedStringArray(), 0)
	check(not ui.transfer.picking and ui._toast == "No file is selected.", "a late answer")
	var T: GDScript = ui.transfer.get_script()
	check(T.name_of("content://com.android.externalstorage.documents/document/primary%3ADownload%2Fbig%20part.step") == "big part.step", "the name in an address")
	check(T.name_of("content://x/document/primary%3Acube.stl") == "cube.stl", "a name without a folder")
	check(T.type_of(ui.files_dir.path_join("peg.stl")) == "stl" and T.type_of(ui.files_dir.path_join("plate.dxf")) == "dxf" and T.type_of(ui.files_dir.path_join("open_one.vrcad")) == "vrcad", "the types without a name")
	ui.transfer.folder = ""
	ui.table.visible = false

func copied() -> bool:
	for i in 200:
		if not ui.transfer.busy:
			return true
		await create_timer(0.01).timeout
	return false

## One full task with the hands only: a plate and a copy, hide, print side, export and save.
## Many solids and many dimensions must not need more drawings for each frame.
func frame_cost() -> void:
	ui.table.visible = false
	ui.action("select")
	ui.exec({"cmd": "new"})
	for i in 3:
		ui.exec({"cmd": "feature.add", "type": "box", "x": "8", "y": "8", "z": "8", "op": "new", "at": [12 * i, 0, 0]})
	await solid("three boxes")
	var part: RefCounted = ui.part
	var lines := func() -> int: return part.display._edges.mesh.surface_get_arrays(0)[Mesh.ARRAY_VERTEX].size() if part.display._edges.mesh.get_surface_count() > 0 else 0
	check(lines.call() == 3 * 24, "one mesh has the edges of all solids: %d" % lines.call())
	check(part.is_edges(part.display._edges) and part.display._edges.get_parent() == ui.model, "the edges move with the model")
	var one: int = part.bodies.keys()[1]
	ui.exec({"cmd": "solid.set", "body": one, "hidden": true})
	frames()
	check(lines.call() == 2 * 24, "without the edges of a hidden solid: %d" % lines.call())
	ui.exec({"cmd": "solid.set", "body": one, "hidden": false})
	frames()
	check(lines.call() == 3 * 24, "the edges are there again")
	ui.exec({"cmd": "new"})
	await solid("empty part")
	check(lines.call() == 0, "no edges without a solid")
	open_sketch()
	for i in 6:
		var id: int = cad.exec({"cmd": "sketch.add", "kind": "line", "points": [[i * 10, 0], [i * 10, 20 + i]]})["ids"][0]
		cad.exec({"cmd": "sketch.constrain", "type": "distance", "a": {"geo": id, "pos": 0}, "expr": str(20 + i)})
	frames(2)
	var v: Node3D = ui.sketch.view
	var texts: Array = v.tags.filter(func(t: Dictionary) -> bool: return t["type"] == "distance").map(func(t: Dictionary) -> String: return t["text"])
	check(texts.has("25") and texts.size() == 6 and v.find_children("*", "Label3D", true, false).is_empty() and v._chars.has("5"), "the texts of the dimensions are one mesh: %s" % [texts])
	# The lines stay the same while the size changes.
	ui.sketch._drawn_w = 0.0   # New lines for the present size: the tests before this one can change it.
	frames(2)
	var w: float = ui.sketch._drawn_w
	ui.left.stick = Vector2(0, 1)
	frames(20)   # 1.5 times larger. The limit is 1.6.
	check(ui.sketch._drawn_w == w and ui.view._sizing, "no new lines during a change of the size")
	ui.left.stick = Vector2.ZERO
	frames(2)
	check(ui.sketch._drawn_w != w, "new lines after it")
	ui.action("finish_sketch")
	# The display of the frame times
	ui._on_help("times")
	for i in 40:
		ui.frame_times.update(0.02 if i == 3 else 0.0139, 1.5)
	var t: String = ui.frame_times.text
	check(ui.frame_times._node.visible and t.contains("71 frames per second") and t.contains("1 slow") and t.contains("Interface 1.5 ms") and t.contains("0 solids"), "the frame times: %s" % t)
	await shot("frame_times")
	ui._on_help("times")
	ui.help.visible = false
	ui.frame_times.update(0.0139, 1.5)
	check(not ui.frame_times._node.visible and ui.frame_times.text == "", "the frame times are off")

## A table with a T shape: the faces below its top need support (#247).
func support_faces() -> void:
	ui.table.visible = false
	ui.exec({"cmd": "new"})
	ui.exec({"cmd": "feature.add", "type": "box", "x": "10", "y": "10", "z": "20", "op": "new", "at": [0, 0, 0]})
	ui.exec({"cmd": "feature.add", "type": "box", "x": "40", "y": "10", "z": "5", "op": "add", "at": [0, 0, 20]})
	await solid("T")
	side_view()
	var part: RefCounted = ui.part
	var body: int = part.bodies.keys()[0]
	ui.action("supports")
	check(not ui.supports.on or ui.supports.text().contains("Print side"), "a print side is necessary: %s" % ui.supports.text())
	ui.supports.on = false
	var face := func(z: float) -> int:
		for f in range(1, 20):
			var t: PackedVector3Array = ui.cad.face_triangles(body, f)
			if not t.is_empty() and Array(t).all(func(p: Vector3) -> bool: return absf(p.z - z) < 1e-4):
				return f
		return 0
	var bottom: int = face.call(0.0)
	var top: int = face.call(25.0)
	part.sel = [{"kind": "face", "body": body, "n": bottom, "p": Vector3.ZERO}] as Array[Dictionary]
	ui.action("print_side")
	await solid("print side")   # The core gives the face number with the next result.
	check(part.is_print_side() and part.suggestions()[0] == "supports", "the panel has the tool: %s" % [part.suggestions()])
	ui.action("supports")
	frames()
	check(absf(ui.supports.area - 300.0) < 0.01 and ui.supports._node.visible and ui.supports._mesh.get_surface_count() == 1, "300 mm2 below the top: %s" % ui.supports.area)
	ui._toast_t = 0.0
	frames()
	check(ui.hand_panel._key.contains("Support: 300"), "the panel shows the area: %s" % ui.hand_panel._key.left(200))
	part.sel = [{"kind": "face", "body": body, "n": top, "p": Vector3.ZERO}] as Array[Dictionary]
	ui.action("print_side")
	await solid("print side")   # The core gives the face number with the next result.
	check(ui.supports.area == 0.0 and ui.supports.text().contains("not necessary"), "upside down, no support: %s" % ui.supports.text())
	cad.exec({"cmd": "undo"})
	await solid("undo of the print side")
	check(absf(ui.supports.area - 300.0) < 0.01, "undo brings the colors back: %s" % ui.supports.area)
	ui.head = Transform3D(Basis.looking_at(Vector3(0, 0.5, -0.6)), Vector3(0, 0.6, 0))
	part.sel.clear()
	frames()
	await shot("supports")
	ui.head = Transform3D(Basis.looking_at(Vector3(0, -0.28, -0.65)), Vector3(0, 1.5, 0))
	# The colors change with the part.
	ui.exec({"cmd": "feature.edit", "feature": int(st()["features"][-1]["id"]), "x": "50"})
	await solid("a wider top")
	check(absf(ui.supports.area - 400.0) < 0.01, "the area changes with the part: %s" % ui.supports.area)
	# A chamfer of 45 degrees needs no support with the usual limit.
	ui.exec({"cmd": "new"})
	ui.exec({"cmd": "feature.add", "type": "cone", "radius": "5", "radius2": "15", "height": "10", "op": "new"})
	await solid("cone")
	body = part.bodies.keys()[0]
	ui.exec({"cmd": "solid.set", "body": body, "print_face": face.call(0.0)})
	await solid("print side of the cone")
	check(ui.supports.area < 0.01, "45 degrees is not flatter than 45 degrees: %s" % ui.supports.area)
	part.sel.clear()
	ui.action("support_limit")
	ui.keypad.text = "50"
	ui.keypad.key("ok")
	frames()
	check(ui.supports.limit == 50.0 and absf(ui.supports.area - PI * 20.0 * 10.0 * sqrt(2.0)) < 20.0, "a limit of 50 degrees: %s" % ui.supports.area)
	ui.supports.limit = 45.0
	ui.action("supports")
	frames()
	check(not ui.supports._node.visible and ui.supports._mesh.get_surface_count() == 0, "the colors are off")

## A sketch in the middle of a box (#237).
func cut_at_sketch() -> void:
	ui.exec({"cmd": "new"})
	ui.exec({"cmd": "feature.add", "type": "box", "x": "40", "y": "40", "z": "20", "op": "new", "at": [0, 0, -10]})
	ui.exec({"cmd": "feature.add", "type": "cylinder", "radius": "8", "height": "30", "op": "cut", "at": [0, 0, -15]})
	await solid("a plate with a hole")
	open_sketch()
	await solid("open sketch")
	check(ui.section.in_front() and ui.sketch.suggestions().has("sketch_cut"), "the panel can cut the model: %s" % [ui.sketch.suggestions()])
	check(not ui.section.active(), "the full solid is visible first")
	ui.action("sketch_cut")
	frames()
	var s: RefCounted = ui.section
	check(s.active() and s.hides(Vector3(15, 15, 5)) and not s.hides(Vector3(15, 15, -5)) and not s.hides(Vector3(15, 15, 0)), "the material near the user is hidden")
	check(ui.part.display._other[0] != null, "the solids have the material with the cut")
	cad.exec({"cmd": "sketch.add", "kind": "rect", "points": [[-15, -15], [15, 15]]})
	frames(2)
	await shot("cut_at_sketch")
	# From the other side, the other half goes away.
	var old: Transform3D = ui.head
	ui.head.origin = ui.model.global_transform * Vector3(0, 0, -300)
	frames()
	check(s.hides(Vector3(15, 15, -5)) and not s.hides(Vector3(15, 15, 5)), "the side of the eye is hidden")
	ui.head = old
	frames()
	ui.action("project")
	aim3(Vector3(20, 3, -10))
	check(ui.sketch._edge == null or not s.hides(ui.sketch._edge["p"]), "Model edges finds only visible edges")
	ui.action("finish_sketch")
	frames()
	check(not s.active() and not s.in_sketch and ui.part.display._other[0] == null, "the view is normal after the sketch")
	open_sketch()
	check(not s.active(), "a new sketch shows the full solid")
	ui.action("section")
	check(s.active() and s.in_sketch, "the words \"section view\" also operate in a sketch")
	ui.action("sketch_cut")
	check(not s.active(), "off")
	ui.action("finish_sketch")

## Remove and move faces of an imported solid (#234).
func direct_faces() -> void:
	ui.exec({"cmd": "new"})
	ui.exec({"cmd": "feature.add", "type": "box", "x": "40", "y": "30", "z": "10", "op": "new", "at": [0, 0, 0]})
	ui.exec({"cmd": "feature.add", "type": "cylinder", "radius": "4", "height": "30", "op": "cut", "at": [0, 0, -5]})
	await solid("a plate with a hole")
	var file := OS.get_user_data_dir().path_join("direct_%d.step" % OS.get_process_id())
	cad.exec({"cmd": "export", "format": "step", "path": file})
	ui.exec({"cmd": "new"})
	ui.exec({"cmd": "import", "path": file})
	await solid("import")
	DirAccess.remove_absolute(file)
	side_view()
	var part: RefCounted = ui.part
	var body: int = part.bodies.keys()[0]
	var face := func(kind: String, z: float) -> int:
		for f in range(1, 20):
			var r: Dictionary = ui.cad.exec({"cmd": "face_info", "body": body, "face": f})
			var t: PackedVector3Array = ui.cad.face_triangles(body, f)
			if r.get("ok", false) and r["kind"] == kind and (kind != "plane" or Array(t).all(func(p: Vector3) -> bool: return absf(p.z - z) < 1e-4)):
				return f
		return 0
	var pick := func(n: int) -> void:
		part.sel = [{"kind": "face", "body": body, "n": n, "p": ui.cad.face_triangles(body, n)[0]}] as Array[Dictionary]
		frames(2)
	pick.call(face.call("plane", 10.0))
	check(not part.handle.valid and part.suggestions().has("move_faces") and part.suggestions().has("remove_faces"), "no size controls the face, so the panel has the tools: %s" % [part.suggestions()])
	var was := volume()
	ui.action("move_faces")
	await solid("move faces")
	check(part.tool == "select" and part.handle.valid and part.handle.value == 0.0 and part.prompt().contains("distance"), "the arrow of the new feature: %s" % part.prompt())
	push("click")
	check(ui.keypad.visible, "the thumbstick opens the number pad")
	ui.keypad.text = "5"
	ui.keypad.key("ok")
	await solid("the top moves")
	check(absf(volume() - was * 1.5) < 0.5, "the plate is 15 mm high: %s" % volume())
	push("high")
	check(part._pulled == 0 and str(st()["features"][-1]["distance"]) == "5", "B keeps the movement")
	# Without a movement, B removes the feature.
	var n: int = st()["features"].size()
	pick.call(face.call("plane", 0.0))
	ui.action("move_faces")
	await solid("move the bottom")
	check(st()["features"].size() == n + 1, "a new feature")
	push("high")
	await solid("stop")
	check(st()["features"].size() == n, "B removes a movement of 0")
	# A new radius for the hole, then no hole.
	was = volume()
	pick.call(face.call("cylinder", 0.0))
	ui.action("move_faces")
	await solid("radius of the hole")
	check(part.handle.valid and absf(part.handle.value - 4.0) < 1e-3 and st()["features"][-1].has("radius"), "the arrow has the radius: %s" % part.handle.value)
	ui.exec({"cmd": "feature.edit", "feature": part._pulled, "radius": "6"})
	await solid("a larger hole")
	check(volume() < was - 100.0, "less material")
	pick.call(face.call("cylinder", 0.0))
	ui.action("remove_faces")
	await solid("no hole")
	check(absf(volume() - 40.0 * 30.0 * 15.0) < 0.5, "the plate has no hole: %s" % volume())
	check(st()["features"][-1]["type"] == "remove_faces", "one step in the history")
	ui.action("select")

## Pads, pockets and revolves with a second size (issue 228).
func two_directions() -> void:
	var part: RefCounted = ui.part
	ui.exec({"cmd": "new"})
	open_sketch()
	cad.exec({"cmd": "sketch.add", "kind": "rect", "points": [[-10, -10], [10, 10]]})
	ui.exec({"cmd": "sketch.close"})
	await solid("a square")
	side_view()
	ui.action("pad")
	part._take({"kind": "sketch", "id": int(st()["features"][-1]["id"])}) if part.want() == "sketch" else null
	check(part.want() == "pull", "the pad waits for its length: %s" % part.want())
	aim3(Vector3(0, 0, 12))
	frames(2)
	stick(Vector2(-1, 0))
	check(part.texts._option() == "Two lengths", "the thumbstick has two lengths: %s" % part.texts._option())
	push("click")
	ui.keypad.text = "15"
	ui.keypad.key("ok")
	check(part.want() == "pull" and part.data.has("second") and part.texts._option() == "Second length", "the second length is next")
	frames(2)
	push("click")
	ui.keypad.text = "5"
	ui.keypad.key("ok")
	await solid("two lengths")
	var f: Dictionary = st()["features"][-1]
	check(f["type"] == "pad" and str(f["length"]) == "15" and str(f["length2"]) == "5" and absf(volume() - 400.0 * 20.0) < 0.1, "15 mm up and 5 mm down: %s" % [f])
	var b := box_of(part.bodies.keys()[0])
	check(absf(b.position.z + 5.0) < 1e-3 and absf(b.end.z - 15.0) < 1e-3, "the two ends: %s" % b)
	# The two arrows.
	ui._shown = int(f["id"])
	ui._show_table("feature")
	frames(3)
	check(part.handle.valid and part.handle2.valid and part.handle2._field == "length2" and part.handle2.value == 5.0, "the second arrow: %s" % part.handle2.value)
	part.handle2._send(8.0)
	ui.exec({"cmd": "feature.edit", "feature": f["id"], "length2": "8"})
	await solid("a longer second length")
	check(absf(volume() - 400.0 * 23.0) < 0.1, "23 mm: %s" % volume())
	part.handle2._send(0.0)
	await solid("no second length")
	check(not st()["features"][-1].has("length2") and absf(volume() - 400.0 * 15.0) < 0.1, "the arrow at 0 removes the second direction: %s" % [st()["features"][-1]])
	# The table adds the size and removes it.
	press_table("size:length2")
	check(ui.keypad.visible, "the number pad for the second length")
	ui.keypad.text = "3"
	ui.keypad.key("ok")
	await solid("the table adds the size")
	check(str(st()["features"][-1].get("length2", "")) == "3", "the second length is 3")
	await shot("two_directions")
	press_table("unset:length2")
	await solid("the table removes the size")
	check(not st()["features"][-1].has("length2"), "no second length")
	ui.action("select")

func press_table(id: String) -> void:
	ui._show_table("feature")
	ui._on_table(id)
	frames(2)

## Pockets for nuts, and holes for inserts (issue 235).
func nuts() -> void:
	var part: RefCounted = ui.part
	ui.exec({"cmd": "new"})
	ui.exec({"cmd": "feature.add", "type": "box", "x": "40", "y": "40", "z": "10", "op": "new", "at": [0, 0, 0]})
	await solid("a plate")
	var full := volume()
	cad.exec({"cmd": "sketch.begin", "plane": "XY", "offset": "10"})
	ui.sync()
	frames(2)
	cad.exec({"cmd": "sketch.add", "kind": "point", "points": [[0, 0]]})
	ui.exec({"cmd": "sketch.close"})
	await solid("a point")
	var sk := int(st()["features"][-1]["id"])
	side_view()
	var screw: Dictionary = ui.feature_table._screws().filter(func(s: Dictionary) -> bool: return s["screw"] == "M3")[0]
	part.select_sketch(sk)
	ui.action("hole")
	check(part.want() == "diameter", "the diameter is next: %s" % part.want())
	ui.keypad.visible = false
	ui._show_table("screws")
	frames(2)
	await shot("screws")
	ui._on_table("screw:M3:normal")
	aim3(Vector3(0, 0, 5))
	frames(2)
	stick(Vector2(0, 1))
	check(part.head == part.NUT and part.texts._option().contains("Nut"), "the thumbstick has the nut: %s" % part.texts._option())
	pull()
	await solid("a hole with a nut")
	var f: Dictionary = st()["features"][-1]
	check(f["type"] == "hole" and f.get("nut") == "end" and f["head"] == "none" and str(f.get("error", "")) == "", "a hole with a nut: %s" % [f])
	var less := full - volume()
	check(less > PI * 1.7 * 1.7 * 10.0 + 20.0, "the pocket removes more material: %s" % less)
	ui._shown = int(f["id"])
	ui._show_table("feature")
	frames(2)
	await shot("nut_table")
	press_table("nut")
	await solid("the nut at the start")
	check(st()["features"][-1].get("nut") == "start", "the table moves the nut to the start")
	press_table("head")
	check(st()["features"][-1]["head"] == "none", "no head at the nut")
	press_table("nut")
	await solid("no nut")
	check(not st()["features"][-1].has("nut"), "no nut")
	ui._show_table("screws")
	ui._on_table("screw:M3:insert")
	await solid("an insert")
	f = st()["features"][-1]
	check(f["fit"] == "insert" and str(f.get("error", "")) == "", "the hole is for an insert: %s" % [f])
	press_table("fit")
	await solid("again for a screw")
	check(st()["features"][-1]["fit"] == "fine" and str(st()["features"][-1].get("error", "")) == "", "a hole for a screw again")
	ui.exec({"cmd": "feature.delete", "feature": f["id"]})
	await solid("no hole")
	part.sel.clear()
	part.select_sketch(sk)
	ui.action("hole")
	part.use_screw(screw, "insert")
	ui.keypad.visible = false
	await solid("a hole for an insert")
	f = st()["features"][-1]
	check(f["fit"] == "insert" and part.tool == "select" and absf(full - volume() - PI * 0.25 * float(screw["insert"]) ** 2 * (float(screw["insert_long"]) + 1.0)) < 0.5, "the table gives the depth: %s" % (full - volume()))
	ui.action("select")

## A solid on a different solid (issue 230).
func put_on() -> void:
	var part: RefCounted = ui.part
	ui.exec({"cmd": "new"})
	ui.exec({"cmd": "feature.add", "type": "box", "x": "40", "y": "40", "z": "10", "op": "new", "at": [0, 0, 0]})
	ui.exec({"cmd": "feature.add", "type": "box", "x": "10", "y": "20", "z": "30", "op": "new", "at": [80, 0, 5]})
	await solid("two solids")
	side_view()
	var ids: Array = part.bodies.keys()
	var a: int = ids[0]
	var b: int = ids[1]
	var flat := func(body: int, n: Vector3) -> Dictionary:
		for i in range(1, 7):
			var r: Dictionary = ui.cad.exec({"cmd": "face_info", "body": body, "face": i})
			if U.v3(r["normal"]).dot(n) > 0.99:
				return {"kind": "face", "body": body, "n": i, "p": U.v3(r["origin"])}
		return {}
	var where := box_of(b)
	ui.table.visible = false
	ui.action("place")
	check(part.want() == "own", "the solid that moves is first")
	part._take(flat.call(b, Vector3.RIGHT))
	part._take(flat.call(b, Vector3.UP))
	check(part.want() == "other", "the same solid is not possible")
	part._take(flat.call(a, Vector3.BACK))
	await solid("the solid moves")
	var q := box_of(b)
	check(part.want() == "place?" and absf(q.position.z - box_of(a).end.z) < 1e-3 and absf(q.size.z - 10.0) < 1e-3, "the face is on the top: %s" % q)
	await shot("put_on")
	stick(Vector2(0, 1))
	await solid("turned over")
	check(absf(box_of(b).end.z - box_of(a).end.z) < 1e-3, "the solid is on the other side: %s" % box_of(b))
	stick(Vector2(0, 1))
	await solid("turned back")
	var was := box_of(b)
	stick(Vector2(1, 0))
	await solid("a quarter turn")
	check(absf(box_of(b).size.x - was.size.y) < 1e-3 and absf(was.size.x - was.size.y) > 1.0, "turned by 90 degrees: %s %s" % [was, box_of(b)])
	push("click")
	check(ui.keypad.visible, "the number pad for the distance")
	ui.keypad.text = "2"
	ui.keypad.key("ok")
	await solid("a distance")
	check(absf(box_of(b).position.z - box_of(a).end.z - 2.0) < 1e-3, "2 mm between the faces: %s" % box_of(b))
	# A pair that is not possible: the last position comes back.
	var good := box_of(b)
	part.placing._next_pair(flat.call(b, Vector3.RIGHT))
	part.placing._next_pair(flat.call(a, Vector3.BACK))
	await solid("a second pair")
	await solid("the last position")
	check(part.want() == "place?" and str(st()["features"][-1].get("error", "")) == "" and part.data["pairs"].size() == part.data["good"].size(), "no error stays: %s" % [st()["features"][-1]])
	check(box_of(b).size.is_equal_approx(good.size), "the solid stays")
	var n: int = st()["features"].size()
	push("high")
	await solid("B stops")
	check(st()["features"].size() == n - 1 and box_of(b).is_equal_approx(where) and part.tool == "select", "B removes the movement: %s" % box_of(b))
	ui.action("place")
	part._take(flat.call(b, Vector3.RIGHT))
	part._take(flat.call(a, Vector3.BACK))
	await solid("the solid moves again")
	push("low")
	check(part.tool == "select" and st()["features"][-1]["type"] == "place", "A accepts")
	ui._shown = int(st()["features"][-1]["id"])
	press_table("turn_over:0")
	await solid("the table turns it over")
	check(st()["features"][-1]["flips"] == [true], "the table turns the pair over")
	ui.action("select")

## One solid becomes two (issue 231).
func split_solid() -> void:
	var part: RefCounted = ui.part
	ui.table.visible = false
	ui.exec({"cmd": "new"})
	ui.exec({"cmd": "feature.add", "type": "box", "x": "40", "y": "20", "z": "10", "op": "new", "at": [0, 0, 0]})
	await solid("a box")
	side_view()
	var id: int = part.bodies.keys()[0]
	ui.action("split")
	check(part.want() == "knife" and part.op == "both", "there is only one solid, so the plane is next: %s" % part.want())
	stick(Vector2(0, -1))
	check(part.op == "front", "the thumbstick selects the sides: %s" % part.op)
	stick(Vector2(0, 1))
	part._take({"kind": "plane", "plane": "YZ", "p": Vector3.ZERO})
	await solid("two solids")
	check(part.bodies.size() == 2 and absf(volume() - 8000.0) < 0.1, "the box is two solids: %s %s" % [part.bodies.size(), volume()])
	check(part.handle.valid and part.handle._field == "distance" and part.prompt().begins_with("Split"), "the arrow moves the plane: %s" % part.prompt())
	var f := int(st()["features"][-1]["id"])
	push("click")
	ui.keypad.text = "10"
	ui.keypad.key("ok")
	await solid("the plane moves")
	check(absf(minf(box_of(id).size.x, box_of(f).size.x) - 10.0) < 1e-3, "one side is 10 mm: %s" % box_of(f))
	push("high")
	check(part._pulled == 0 and st()["features"].size() == 2, "B keeps the split")
	ui._shown = f
	press_table("keep")
	await solid("one side")
	check(part.bodies.size() == 1 and st()["features"][-1]["keep"] == "front", "the table keeps the front")
	ui.table.visible = false
	ui.exec({"cmd": "feature.delete", "feature": f})
	await solid("one box again")
	# A face of the solid: the plane starts in the middle of the solid.
	for i in range(1, 7):
		if U.v3(ui.cad.exec({"cmd": "face_info", "body": id, "face": i})["normal"]).z > 0.9:
			ui.action("split")
			part._take({"kind": "face", "body": id, "n": i, "p": Vector3(0, 0, 10)})
			break
	await solid("two solids from a face")
	check(part.bodies.size() == 2 and str(st()["features"][-1]["distance"]) == "-5", "the plane is in the middle: %s" % [st()["features"][-1]])
	push("click")
	ui.keypad.text = "50"
	ui.keypad.key("ok")
	await solid_any()
	check(str(st()["features"][-1].get("error", "")) != "", "the plane does not touch the solid")
	push("high")
	errors.clear()
	await solid("B removes the error")
	check(str(st()["features"][-1].get("error", "")) == "", "no error stays: %s" % [st()["features"][-1]])
	ui.action("select")

## The lines where the sketch plane cuts the solid (issue 237).
func cut_lines() -> void:
	ui.exec({"cmd": "new"})
	for x in [0, 60]:
		ui.exec({"cmd": "feature.add", "type": "box", "x": "40", "y": "20", "z": "10", "op": "new", "at": [x, 0, 0]})
	await solid("two boxes")
	cad.exec({"cmd": "sketch.begin", "plane": "XY", "offset": "4"})
	ui.sync()
	frames(2)
	ui.action("cut_lines")
	check(ui.sketch.view.lines.size() == 8, "four lines from each box: %d" % ui.sketch.view.lines.size())
	ui.action("undo")
	check(ui.sketch.view.lines.size() == 0, "one undo step")
	ui.exec({"cmd": "sketch.close"})
	cad.exec({"cmd": "sketch.begin", "plane": "XY", "offset": "50"})
	ui.sync()
	frames(2)
	ui.action("cut_lines")
	check(ui.sketch.view.lines.size() == 0 and ui._toast_bad, "the plane does not cut a solid: %s" % ui._toast)
	ui.exec({"cmd": "sketch.close"})

func full_task() -> void:
	var part: RefCounted = ui.part
	ui.files_dir = OS.get_user_data_dir().path_join("task_files_%d" % OS.get_process_id())
	DirAccess.make_dir_recursive_absolute(ui.files_dir)
	ui.transfer.folder = ui.files_dir.path_join("Download")
	ui.part_files._new_part()
	ui.action("select")
	await solid("an empty part")
	side_view()
	press_item(ui.hand_panel, "new_sketch")
	ui._toast_t = 0.0
	aim3(Vector3(20, -20, 0))
	pull()
	check(ui.active != 0, "a sketch on the plane")
	ui.view.finish()
	flick([[6, 8], [0, 4]])
	check(ui.sketch.tool == "rect", "the box tool: %s" % ui.sketch.tool)
	for p: Vector2 in [Vector2(-20, -15), Vector2(20, 15)]:
		click2(p)
	flick([[4, 8]])
	check(ui.active == 0, "the sketch is complete")
	side_view()
	press_item(ui.hand_panel, "pad")
	push("click")
	type("10")
	await solid("the plate")
	# Copy solid
	flick([[6, 8], [7, 8]])
	check(part.tool == "copy_solid", "the wheel has Copy solid: %s" % part.tool)
	aim3(Vector3(20, -15, 10))
	check(part.hover != null and part.hover.get("text", "") == "Corner", "a corner of the plate: %s" % [part.hover])
	pull()
	aim3(Vector3(20, -15, 10))
	pull()
	await solid("a copy at the same place")
	press_item(ui.table, "size:dz")
	type("30")
	await solid("the copy above")
	press_item(ui.table, "close")
	check(part.bodies.size() == 2, "two solids")
	# The copy hides the plate, so hide the copy.
	aim3(Vector3(5, -5, 40))
	pull()
	check(part.sel.size() == 1 and part.sel[0]["kind"] == "face", "the top of the copy: %s" % [part.sel])
	flick([[5, 8], [3, 8]])
	check(part.hidden_solids() == 1, "the wheel hides the solid")
	press_item(ui.hand_panel, "show_solids")
	check(part.hidden_solids() == 0, "the panel shows it")
	# Print side at the export
	aim3(Vector3(10, -15, 5))
	pull()
	check(part.can("print_side"), "the front face: %s" % [part.sel])
	ui._show_table("files")
	press_item(ui.table, "exports")
	await shot("task_export")
	press_item(ui.table, "bside")
	await solid("the print side")
	check(ui._table_kind == "exports" and part.is_print_side() and ui.table.find("bside")["text"] == "Yes", "the export shows the print side")
	press_item(ui.table, "which")
	press_item(ui.table, "export:stl")
	await shot("task_ready")
	press_item(ui.table, "answer:0")
	check(await copied(), "the copy to Download")
	press_item(ui.table, "answer:0")
	flick([[7, 8], [2, 8]])
	press_item(ui.table, "save")
	check(ui.keypad.visible, "the name of the part")
	ui.keypad.key("ok")
	frames()
	check(ui.part_files._files().size() == 1 and not ui.part_files._changed(), "the part is saved")
	ui.table.visible = false
	ui.transfer.folder = ""

## Weight and centre of gravity (#246)
func weights() -> void:
	var part: RefCounted = ui.part
	ui.table.visible = false
	ui.exec({"cmd": "new"})
	ui.exec({"cmd": "feature.add", "type": "box", "x": "40", "y": "20", "z": "10", "op": "new", "at": [0, 0, 0]})
	await solid("a box")
	ui.exec({"cmd": "feature.add", "type": "box", "x": "10", "y": "10", "z": "10", "op": "new", "at": [100, 0, 0]})
	await solid("two boxes")
	side_view()
	var a: int = part.bodies.keys()[0]
	var b: int = part.bodies.keys()[1]
	ui.action("weight")
	check(ui.weight.on and ui.weight.hint().contains("select a material"), "no material yet: %s" % ui.weight.hint())
	ui.action("weight")
	ui.action("solids")
	press_table("bmaterial:%d" % a)
	press_table("material:Steel")
	check(absf(ui.weight.grams(a) - 62.8) < 0.01, "8 cm3 of steel is 62.8 g: %s" % ui.weight.grams(a))
	check(ui.weight.total_text().contains("Solids without a material: 1"), "one solid has no material: %s" % ui.weight.total_text())
	press_table("bmaterial:%d" % b)
	await shot("materials")
	press_table("density")
	ui.keypad.text = "7.85"
	ui.keypad.key("ok")
	check(part.look(b)["material"] == "Own material" and absf(ui.weight.grams(b) - 7.85) < 1e-3, "an own density: %s" % [part.look(b)])
	ui.action("solids")
	press_table("weight")
	await frames(2)
	check(ui.weight._node.visible, "the mark is visible")
	var c: Vector3 = ui.weight.total()["center"]
	var want: Vector3 = (part.bodies[a]["mesh"].get_aabb().get_center() * 8.0 + part.bodies[b]["mesh"].get_aabb().get_center()) / 9.0
	check(c.distance_to(want) < 1e-3, "the common centre: %s %s" % [c, want])
	await shot("weight")
	ui.table.visible = false
	ui.exec({"cmd": "solid.set", "body": b, "hidden": true})
	check(absf(ui.weight.total()["grams"] - 62.8) < 0.01, "a hidden solid has no weight in the sum")
	ui.exec({"cmd": "solid.show"})
	part.sel.assign([{"kind": "face", "body": a, "n": 1, "p": Vector3.ZERO}])
	check(part.facts().contains("weight of the solid 62.8 g (Steel)"), "the hand panel has the weight: %s" % part.facts())
	part.sel.clear()
	ui.exec({"cmd": "undo"})
	ui.exec({"cmd": "feature.edit", "feature": a, "z": "20"})
	await solid("a higher box")
	check(absf(ui.weight.grams(a) - 125.6) < 0.01, "the weight follows the size: %s" % ui.weight.grams(a))
	ui.action("weight")
	await frames(1)
	check(not ui.weight._node.visible, "the mark is hidden")

## Change the scale of a solid (#245)
func scale_solid() -> void:
	var part: RefCounted = ui.part
	ui.table.visible = false
	ui.exec({"cmd": "new"})
	ui.exec({"cmd": "feature.add", "type": "box", "x": "40", "y": "20", "z": "10", "op": "new", "at": [0, 0, 0]})
	await solid("a box")
	side_view()
	var id: int = part.bodies.keys()[0]
	var was: AABB = box_of(id)
	ui.action("scale")
	check(ui.keypad.visible, "there is only one solid, so the factor is next")
	ui.keypad.text = "2"
	ui.keypad.key("ok")
	await solid("two times larger")
	check(box_of(id).size.distance_to(was.size * 2.0) < 1e-3 and box_of(id).get_center().distance_to(was.get_center()) < 1e-3, "the centre stays: %s" % box_of(id))
	check(ui.table.visible and ui._table_kind == "feature", "the table has the options")
	await shot("scale")
	press_table("percent")
	check(ui.keypad.text == "200", "the pad starts with the percentage: %s" % ui.keypad.text)
	ui.keypad.text = "150"
	ui.keypad.key("ok")
	await solid("150 %")
	check(box_of(id).size.distance_to(was.size * 1.5) < 1e-3, "150 percent: %s" % box_of(id))
	press_table("fixed")
	await solid("the origin stays")
	check(st()["features"][-1]["fixed"] == "origin", "the origin does not move")
	press_table("fixed")
	await solid("the solid before the scale")
	check(part.tool == "edit_corner" and box_of(id).size.distance_to(was.size) < 1e-3, "the model shows the solid before the scale: %s" % box_of(id))
	check(part.prompt().contains("corner"), "the text asks for a corner: %s" % part.prompt())
	part._take({"kind": "corner", "body": id, "p": was.position})
	await solid("the corner stays")
	check(part.tool == "select" and st()["features"][-1]["fixed"] == "corner" and box_of(id).position.distance_to(was.position) < 1e-3, "the corner does not move: %s %s" % [box_of(id), part.tool])
	ui._shown = int(st()["features"][-1]["id"])
	ui._show_table("feature")
	press_table("each_axis")
	press_table("size:z")
	ui.keypad.text = "3"
	ui.keypad.key("ok")
	await solid("a different factor for Z")
	check(box_of(id).size.distance_to(was.size * Vector3(1.5, 1.5, 3.0)) < 1e-3, "X, Y and Z are different: %s" % box_of(id))
	press_table("each_axis")
	await solid("one factor")
	check(box_of(id).size.distance_to(was.size * 1.5) < 1e-3, "one factor again: %s" % box_of(id))
	# The arrow of an earlier size moves with the scale.
	ui.table.visible = false
	part.handle.show_feature(int(st()["features"][0]["id"]), [id, 1])
	check(part.handle.valid and absf(part.handle._k - 0.75) < 1e-3, "the arrow uses the scale: %s" % part.handle._k)
	part._no_arrows()

## Overlap and small gaps (#236)
func examine_fit() -> void:
	var part: RefCounted = ui.part
	ui.table.visible = false
	ui.exec({"cmd": "new"})
	for x: float in [0.0, 18.0, 38.1]:
		ui.exec({"cmd": "feature.add", "type": "box", "x": "20", "y": "20", "z": "10", "op": "new", "at": [x, 0, 0]})
		await solid("a box at %s" % x)
	side_view()
	var steps: int = st()["features"].size()
	ui.action("fit_check")
	check(ui.fits.on and ui._table_kind == "fits", "the list opens")
	await fit_done()
	check(ui.fits.pairs().size() == 1 and absf(float(ui.fits.pairs()[0]["volume"]) - 400.0) < 1e-3, "one overlap of 400 mm3: %s" % [ui.fits.state])
	check(ui.fits._mesh.get_surface_count() == 1 and ui.fits._node.visible, "the overlap is red")
	press_table("fit_gap")
	ui.keypad.text = "0.2"
	ui.keypad.key("ok")
	await frames(2)
	await fit_done()
	check(ui.fits.pairs().size() == 2 and ui.fits.result(ui.fits.pairs()[1]).contains("0.1"), "and one small gap: %s" % [ui.fits.state])
	press_table("fit_pair:0")
	await frames(2)
	check(ui.fits.chosen == 0 and ui.fits._mark.visible, "a mark shows the pair")
	ui._show_table("fits")
	await shot("examine_fit")
	press_table("fit_pair:0")
	check(ui.fits.chosen == -1, "all pairs again")
	check(st()["features"].size() == steps, "the part does not change")
	ui.exec({"cmd": "feature.edit", "feature": part.bodies.keys()[0], "at": [-1, 0, 0]})
	await solid("the first box moves")
	await frames(2)
	await fit_done()
	check(ui.fits.pairs().size() == 2 and absf(float(ui.fits.pairs()[0]["volume"]) - 200.0) < 1e-3, "the check follows the part: %s" % [ui.fits.state])
	press_table("fit_again")
	ui.fits.update()
	ui.fits.stop()
	await fit_done()
	check(ui.fits.text().begins_with("Stopped") or not ui.fits.running(), "the user can stop it: %s" % ui.fits.text())
	press_table("fit_end")
	check(not ui.fits.on and not ui.table.visible and not ui.fits._node.visible, "the colors go away")
	ui.fits.gap = "0"

func fit_done() -> void:
	var end := Time.get_ticks_msec() + 30000   # The check needs time, not frames.
	while Time.get_ticks_msec() < end:
		await frames(1)
		if not ui.fits.running():
			return
	check(false, "the check does not end")

## Gears, and a second gear that fits (#248)
func gears() -> void:
	var part: RefCounted = ui.part
	ui.table.visible = false
	ui.exec({"cmd": "new"})
	await frames(2)
	side_view()
	ui.action("gear")
	part._take({"kind": "at", "body": 0, "top": false, "p": Vector3(10, 5, 0)})
	for v: String in ["2", "15", "6"]:
		check(ui.keypad.visible, "the pad asks for the values")
		ui.keypad.text = v
		ui.keypad.key("ok")
	await solid("a gear")
	var f: Dictionary = st()["features"][-1]
	check(f["type"] == "gear" and absf(float(f["pitch_diameter"]) - 30.0) < 1e-6 and f["backlash"] == "0.1", "the gear: %s" % [f])
	check(ui.table.visible and ui._table_kind == "feature", "the table shows the pitch diameter")
	await shot("gear")
	for inside: bool in [false, true]:
		if inside:
			ui.exec({"cmd": "new"})
			await frames(2)
			ui.exec({"cmd": "feature.add", "type": "gear", "module": "2", "teeth": "40", "height": "6", "op": "new", "at": [3, 0, 0], "backlash": "0.1", "angle": "7"})
			await solid("a gear")
			ui._shown = int(st()["features"][-1]["id"])
			press_table("option:internal")
			await solid("a gear with internal teeth")
			check(st()["features"][-1]["internal"] == true, "the teeth are inside")
		else:
			ui._shown = int(f["id"])
			press_table("size:angle")
			ui.keypad.text = "10"
			ui.keypad.key("ok")
			await solid("the gear turns")
		press_table("second_gear")
		ui.keypad.text = "17"
		ui.keypad.key("ok")
		await solid("two gears")
		check(part.bodies.size() == 2, "there are two gears")
		ui.fits.gap = "0.2"
		ui.action("fit_check")
		await fit_done()
		var l: Array = ui.fits.pairs()
		check(l.size() == 1 and l[0]["kind"] == "gap" and float(l[0]["gap"]) > 0.02, "the teeth are near, and do not overlap: %s" % [l])
		await shot("gears_inside" if inside else "gears")
		ui.fits.end()
		ui.fits.gap = "0"
		ui.table.visible = false
	part.sel.assign([{"kind": "face", "body": part.bodies.keys()[1], "n": 1, "p": Vector3.ZERO}])
	check(part.facts().contains("pitch diameter of the gear 34"), "the hand panel has the pitch diameter: %s" % part.facts())
	part.sel.clear()

## A pad with inclined sides, during the pull and later (issue 238).
func inclined_sides() -> void:
	var part: RefCounted = ui.part
	ui.table.visible = false
	ui.exec({"cmd": "new"})
	cad.exec({"cmd": "sketch.begin", "plane": "XY"})
	cad.exec({"cmd": "sketch.add", "kind": "rect", "points": [[-20, -10], [20, 10]]})
	cad.exec({"cmd": "sketch.close"})
	ui.sync()
	await frames(2)
	side_view()
	part.select_sketch(part.sketches.keys()[0])
	ui.action("pad")
	check("taper" in part.suggestions(), "the hand panel has the tool during the pull: %s" % [part.suggestions()])
	ui.action("taper")
	check(ui.keypad.visible and part.want() == "pull", "the pad asks for the angle")
	ui.keypad.text = "45"
	ui.keypad.key("ok")
	check(part.want() == "pull" and part.data["taper"] == "45", "the pull continues: %s" % [part.data])
	aim3(Vector3(0, 0, 5))
	await frames(2)
	await shot("taper_pull")
	push("click")
	ui.keypad.text = "4"
	ui.keypad.key("ok")
	await solid("inclined sides")
	check(absf(volume() - 4.0 / 6.0 * (800.0 + 4.0 * 36.0 * 16.0 + 32.0 * 12.0)) < 0.5, "the volume with inclined sides: %s" % volume())
	ui.action("select")
	check(part.target() != 0, "the last feature is the pad")
	ui.action("taper")
	check(ui.keypad.visible and ui.keypad.text == "45", "the pad shows the angle: %s" % ui.keypad.text)
	ui.keypad.text = "-45"
	ui.keypad.key("ok")
	await solid("the sides go out")
	check(absf(volume() - 4.0 / 6.0 * (800.0 + 4.0 * 44.0 * 24.0 + 48.0 * 28.0)) < 0.5, "a negative angle: %s" % volume())
	ui.voice_command("taper five", "taper", "", "5")
	await solid("five degrees")
	check(st()["features"][-1].get("taper") == "5" and part.spoken == "", "the voice gives the angle: %s" % [st()["features"][-1]])
	ui._shown = part.target()
	press_table("unset:taper")
	await solid("straight sides")
	check(absf(volume() - 3200.0) < 0.5 and not st()["features"][-1].has("taper"), "the table removes the angle: %s" % volume())

## A loft through many sketches, to a point, and its sections in the history (issue 239).
func loft_sections() -> void:
	var part: RefCounted = ui.part
	ui.table.visible = false
	ui.exec({"cmd": "new"})
	var half := [15, 8, 12]
	var ids: Array[int] = []
	for i in 4:
		cad.exec({"cmd": "sketch.begin", "plane": "XY", "offset": str(i * 20)})
		if i < 3:
			cad.exec({"cmd": "sketch.add", "kind": "rect", "points": [[-half[i], -half[i]], [half[i], half[i]]]})
		else:
			cad.exec({"cmd": "sketch.add", "kind": "point", "points": [[0, 0]]})
		cad.exec({"cmd": "sketch.close"})
		ids.append(int(st()["features"][-1]["id"]))
	ui.sync()
	await frames(2)
	side_view()
	part.select_sketch(ids[0])
	ui.action("loft")
	check(part.want() == "sketches?" and part.picks.size() == 1, "the selected sketch is the first section: %s" % [part.picks])
	push("low")
	check(part.tool == "loft" and ui._toast_bad, "one section is not sufficient")
	for i in [1, 2, 3]:
		aim3(Vector3(half[i] if i < 3 else 0, half[i] if i < 3 else 0, i * 20))
		check(part.hover != null and part.hover["id"] == ids[i], "the pointer finds the sketch %d: %s" % [i, part.hover])
		pull()
	check(part.picks.map(func(p: Dictionary) -> int: return p["id"]) == ids, "the sequence of the sections: %s" % [part.picks])
	await shot("loft_select")
	push("low")
	await solid("a loft with four sections")
	var f: Dictionary = st()["features"][-1]
	check(f["type"] == "loft" and part.sections(f) == ids, "the loft: %s %s" % [f, ui._toast])
	var frustum := func(a: float, b: float) -> float: return 20.0 / 3.0 * (a * a + b * b + a * b)
	var straight: float = frustum.call(30.0, 16.0) + frustum.call(16.0, 24.0) + frustum.call(24.0, 0.0)
	check(absf(volume() - straight) < 1.0, "straight sides: %s, not %s" % [volume(), straight])
	check(not part.sketches[ids[2]].visible, "the model hides all sketches of the loft")
	ui._shown = int(f["id"])
	press_table("option:smooth")
	await solid("a smooth loft")
	check(absf(volume() - straight) > 10.0, "the sides are curves: %s" % volume())
	await shot("loft_smooth")
	press_table("option:smooth")
	press_table("section_off:3")
	await solid("without the point")
	check(absf(volume() - frustum.call(30.0, 16.0) - frustum.call(16.0, 24.0)) < 1.0, "the table removes a section: %s" % volume())
	press_table("section_up:2")
	await solid("a different sequence")
	check(part.sections(st()["features"][-1]) == [ids[0], ids[2], ids[1]], "the table moves a section")
	press_table("elements")
	await frames(2)
	check(part.tool == "edit_sections" and part.picks.size() == 3, "the user selects the sections again: %s" % [part.picks])
	check(part.sketches[ids[1]].visible, "the sketches are visible")
	aim3(Vector3(half[2], half[2], 40))
	pull()
	check(part.picks.size() == 2, "a second pull removes the section: %s" % [part.picks])
	push("low")
	await solid("two sections")
	check(part.tool == "select" and part.sections(st()["features"][-1]) == [ids[0], ids[1]], "the loft has two sections: %s" % [st()["features"][-1]])
	# A closed loft with two sections is not possible.
	ui.action("select")
	part.select_sketch(ids[0])
	ui.action("loft")
	part.loft_type = 2
	aim3(Vector3(half[1], half[1], 20))
	pull()
	push("low")
	check(part.tool == "loft" and ui._toast_bad, "a closed loft needs three sections")
	part.loft_type = 0
	ui.action("select")

## Does what the lesson tells: starts the tool on the hand panel or on the wheel.
func follow(n: int, tool: String) -> void:
	step_is(n, "")
	check(ui.lesson.tools == [tool], "the lesson shows %s: %s, %s" % [tool, ui.lesson.tools, ui.lesson._text])
	if ui.lesson.key == "trigger":
		press_item(ui.hand_panel, tool)
		return
	check(ui.lesson.key == "B", "the button for the wheel: %s" % ui.lesson.key)
	var path: Array = []
	var list: Array = SculptEditor.WHEEL if ui.clay.active else ScanEditor.WHEEL_SCAN if ui.scan.active else Actions.WHEEL_PART
	while true:
		var i := -1
		for k in list.size():
			if list[k] is Array and str(list[k]).contains("\"%s\"" % tool) or list[k] is String and list[k] == tool:
				i = k
		path.append([i, list.size()])
		if not list[i] is Array:
			break
		list = list[i][2]
	flick(path)

func step_is(n: int, words: String) -> void:
	frames(2)
	check(ui.lesson.step == n and (words == "" or ui.lesson._text.contains(words)), "%s, step %d, %s: step %d, %s" % [ui.lesson.id, n, words, ui.lesson.step, ui.lesson._text])

func scan_ready() -> void:
	for i in 1500:
		await create_timer(0.02).timeout
		frames(1)
		if not ui.scan.state.get("busy", false):
			break
	frames(2)

## The lessons after the first one. The hand does only what the panel tells.
func short_lessons() -> void:
	var part: RefCounted = ui.part
	ui.files_dir = OS.get_user_data_dir().path_join("core_lessons_%d" % OS.get_process_id())
	ui.table.visible = false
	ui.exec({"cmd": "new"})
	ui.exec({"cmd": "feature.add", "type": "box", "x": "10", "y": "20", "z": "30", "op": "new"})
	await solid("part before the lessons")
	ui.lessons_done = []
	ui.action("lessons")
	await shot("lessons")
	press_item(ui.table, "learn:holes")
	await solid("the plate of the lesson")
	step_is(1, "grip")
	check(ui.lesson.key == "grip", "the picture shows the grip")
	await shot("lesson_grip")
	ui.left.squeeze = 1.0
	frames(3)
	ui.left.squeeze = 0.0
	follow(2, "hole")
	step_is(3, "top face")
	side_view()
	aim3(Vector3(20, 10, 10))
	pull()
	step_is(4, "Screw size")
	press_item(ui.keypad, "extra")
	step_is(4, "M5")
	press_item(ui.table, "screw:M5:normal")
	step_is(5, "accept")
	aim(Vector3(0.3, 1.3, -0.6))
	pull()
	await solid("a hole")
	side_view()
	step_is(6, "edge")
	aim3(Vector3(0, -20, 10))
	pull()
	follow(7, "fillet")
	step_is(8, "radius")
	type("3")
	await solid("a fillet")
	step_is(9, "round face")
	aim3(Vector3(0, -20 + 3 * (1 - sqrt(0.5)), 10 - 3 * (1 - sqrt(0.5))))
	pull()
	step_is(9, "arrow")
	push("click")
	step_is(9, "Type")
	type("5")
	await solid("a larger fillet")
	step_is(10, "complete")
	check(ui.lessons_done == ["holes"], "the app knows the complete lesson")
	await shot("lesson_end")
	# The next lesson keeps the part from before the first one.
	press_item(ui.lesson, "lessons")
	press_item(ui.table, "learn:print")
	await solid("the part for the printer")
	step_is(1, "at the top")
	side_view()
	aim3(Vector3(5, 5, 30))
	pull()
	follow(2, "print_side")
	follow(3, "supports")
	await solid("support faces")
	follow(4, "files")
	step_is(5, "Export")
	press_item(ui.table, "exports")
	step_is(6, "3MF")
	press_item(ui.table, "export:3mf")
	step_is(7, "ready")
	check(DirAccess.get_files_at(ui.files_dir).has("part_1.3mf"), "the file for the printer: %s" % [DirAccess.get_files_at(ui.files_dir)])
	press_item(ui.lesson, "lessons")
	press_item(ui.table, "learn:scan")
	await scan_ready()
	follow(1, "scan_table")
	await scan_ready()
	await shot("lesson_scan")
	follow(2, "scan_delete")
	await scan_ready()
	follow(3, "scan_clean")
	await scan_ready()
	follow(4, "scan_delete")
	await scan_ready()
	# Undo goes one step back.
	push("low", ui.left)
	await scan_ready()
	step_is(4, "red")
	push("high", ui.left)
	await scan_ready()
	follow(5, "scan_cylinder")
	step_is(6, "side")
	var c: Vector3 = ui.scan.node.to_global(Vector3(0, 0, 20))
	aim(c)
	pull()
	await scan_ready()
	follow(7, "scan_solid")
	step_is(8, "OK")
	ui.keypad.key("ok")
	step_is(8, "OK")
	ui.keypad.key("ok")
	await solid("the cylinder of the scan")
	step_is(9, "size of the scan")
	check(absf(volume() - PI * 225.0 * 40.0) < 600.0, "the solid agrees with the scan: %s" % volume())
	await shot("lesson_scan_end")
	press_item(ui.lesson, "lessons")
	press_item(ui.table, "learn:sculpture")
	await solid("the rod")
	follow(1, "sculpture")
	step_is(2, "Ball")
	press_item(ui.table, "answer:0")
	ui.view.finish()
	clay_ready()
	step_is(3, "add clay")
	var r := 15.0
	clay_drag(Vector3(-5, 0, 60 + 2 * r), Vector3(5, 0, 60 + 2 * r))
	follow(4, "clay_smooth")
	step_is(4, "smooth")
	clay_drag(Vector3(-5, 0, 60 + 2 * r), Vector3(5, 0, 60 + 2 * r))
	await shot("lesson_clay")
	follow(5, "clay_place")
	step_is(6, "around" if ui.lesson.step == 5 else "down")
	clay_drag(Vector3(0, 0, 60 + r), Vector3(0, 0, 40 + r))
	follow(7, "clay_subtract")
	step_is(8, "0.2")
	type("0.2")
	clay_ready()
	follow(9, "clay_done")
	for i in 200:
		clay_ready()
		if not ui.clay.active:
			break
		await create_timer(0.02).timeout
	step_is(10, "exact space")
	check(st()["sculptures"].size() == 1, "the part has the sculpture")
	await shot("lesson_clay_end")
	press_item(ui.lesson, "back")
	await solid("the part before the lessons")
	check(absf(volume() - 6000.0) < 1.0 and not ui.lesson.on and not ui.scan.active, "the part before the first lesson is open: %s" % volume())
	# "Stop" in the scan mode asks nothing.
	ui.start_lesson("scan")
	await scan_ready()
	press_item(ui.lesson, "back")
	await solid("stop in the scan mode")
	check(absf(volume() - 6000.0) < 1.0 and not ui.scan.active, "stop in the scan: %s" % volume())
	ui.exec({"cmd": "new"})
	for f in DirAccess.get_files_at(ui.files_dir):
		DirAccess.remove_absolute(ui.files_dir.path_join(f))

func clay_ready() -> void:   # Until the thread of the clay is ready
	for i in 3:
		if ui.clay.node != null:
			ui.clay.node.call("wait")
		frames()

## The brush, not the pointer, moves from a to b in the model.
func clay_drag(a: Vector3, b: Vector3) -> void:
	for i in 22:
		ui.right.aim = Transform3D(Basis.IDENTITY, ui.model.global_transform * a.lerp(b, clampf((i - 1) / 20.0, 0, 1)) + Vector3(0, 0, ui.clay.reach))
		ui.right.trigger = 1.0 if i > 0 else 0.0
		frames()
	ui.right.trigger = 0.0
	frames()
	clay_ready()

## A sweep and a pattern along the edges of a solid (issue 240).
func edge_paths() -> void:
	var part: RefCounted = ui.part
	ui.table.visible = false
	ui.exec({"cmd": "new"})
	cad.exec({"cmd": "feature.add", "type": "box", "x": "60", "y": "40", "z": "20", "at": [0, 0, 0], "op": "new"})
	await solid("a plate")
	var plate := int(st()["features"][0]["id"])
	var upright := []
	for n in range(1, 13):
		var l: PackedVector3Array = cad.edge_points(plate, n)
		if absf(l[0].z - l[-1].z) > 1.0:
			upright.append(n)
	cad.exec({"cmd": "feature.add", "type": "fillet", "body": plate, "edges": upright, "radius": "8"})
	cad.exec({"cmd": "sketch.begin", "plane": "YZ"})
	cad.exec({"cmd": "sketch.add", "kind": "circle", "points": [[-20, 20], [-18, 20]]})
	cad.exec({"cmd": "sketch.close"})
	var ring := int(st()["features"][-1]["id"])
	ui.sync()
	await solid_any()
	side_view()
	await frames(2)
	var full := volume()
	part.sel.clear()
	check(part.can("sweep") and part.can("sweep_cut") and not part.can("loft"), "one sketch and a solid are sufficient for a sweep")
	part.select_sketch(ring)
	ui.action("sweep_cut")
	check(part.want() == "path", "the next step is the path")
	push("low")
	check(part.want() == "path" and ui._toast_bad, "A without a path gives a message: " + ui._toast)
	aim3(Vector3(12, -20, 20))
	check(part.hover != null and part.hover["kind"] == "edge", "the pointer finds the edge: %s" % [part.hover])
	pull()
	check(part.picks.size() == 8 and part.prompt().contains("8 edges"), "one pull selects the smooth line: %s" % part.prompt())
	await shot("sweep_edges")
	pull()
	check(part.picks.is_empty(), "a second pull removes it")
	pull()
	push("low")
	await solid("a groove along the edges")
	var f: Dictionary = st()["features"][-1]
	check(f["type"] == "sweep" and int(f.get("path_count", 0)) == 8, "the path has 8 edges: %s" % [f])
	var gone := full - volume()
	check(absf(gone - 568.4) < 6.0, "volume of the groove: %s" % gone)
	check(ui.table.visible and ui._table_kind == "feature" and ui.table.items.any(func(i: Dictionary) -> bool: return i.get("text") == "Path: 8 edges"), "the table shows the path")
	await shot("sweep_table")
	# The path follows the solid.
	cad.exec({"cmd": "feature.edit", "feature": plate, "x": "80"})
	await solid("a longer plate")
	check(volume() > full and str(st()["features"][-1].get("error", "")) == "", "the groove follows the plate")
	# A different path: one edge at the bottom. The user removes the old edges first.
	ui._shown = int(f["id"])
	ui._show_table("feature")
	press_table("elements")
	await frames(2)
	check(part.tool == "edit_path" and part.picks.size() == 8, "the old path is selected: %s" % [part.picks])
	aim3(Vector3(12, -20, 20))
	pull()
	check(part.picks.is_empty(), "the pull removes the old path")
	ui.action("select")
	await solid_any()
	check(int(st().get("show_before", 0)) == 0 and part.tool == "select", "the change stops")
	# A bar with a twist and a smaller end, along one edge of a box.
	ui.table.visible = false
	ui.exec({"cmd": "new"})
	cad.exec({"cmd": "feature.add", "type": "box", "x": "40", "y": "40", "z": "20", "at": [0, 0, 0], "op": "new"})
	cad.exec({"cmd": "sketch.begin", "plane": "YZ", "offset": "20"})
	cad.exec({"cmd": "sketch.add", "kind": "rect", "points": [[-23, 17], [-17, 23]]})
	cad.exec({"cmd": "sketch.close"})
	var bar := int(st()["features"][-1]["id"])
	ui.sync()
	await solid("a box")
	side_view()
	await frames(2)
	# First the edge, then the tool, then the sketch.
	aim3(Vector3(5, -20, 20))
	pull()
	check(part.sel.size() == 1 and part.sel[0]["kind"] == "edge", "the edge is selected: %s" % [part.sel])
	part.op = "new"
	ui.action("sweep")
	check(part.want() == "sketch" and part.picks.size() == 1, "the selected edge is the path: %s" % [part.picks])
	part.op = "new"
	part._take({"kind": "sketch", "id": bar})
	await solid("a bar along one edge")
	f = st()["features"][-1]
	var body := int(f["id"])
	var bar_volume := func() -> float: return float(cad.exec({"cmd": "measure", "body": body}).get("volume", 0.0))
	check(f["type"] == "sweep" and int(f.get("path_count", 0)) == 1 and absf(bar_volume.call() - 1440.0) < 1.0, "the bar: %s %s" % [f, bar_volume.call()])
	press_table("size:scale_end")
	type("0.5")
	await solid("a smaller end")
	check(absf(bar_volume.call() - 840.0) < 2.0, "volume with a smaller end: %s" % bar_volume.call())
	press_table("size:twist")
	type("90")
	await solid("a twist")
	f = st()["features"][-1]
	check(str(f.get("twist", "")) == "90" and str(f.get("error", "")) == "" and absf(bar_volume.call() - 840.0) < 12.0, "the bar has a twist: %s %s" % [f, bar_volume.call()])
	ui.view.finish()
	await shot("sweep_twist")
	press_table("orientation")
	await solid("a fixed direction")
	f = st()["features"][-1]
	check(f.get("orientation", "") == "fixed" and not f.has("twist"), "a fixed shape has no twist: %s" % [f])
	check(ui.table.find("size:twist").is_empty(), "the table does not offer a twist now")
	press_table("orientation")
	press_table("orientation")
	press_table("unset:scale_end")
	await solid("the first bar")
	check(absf(bar_volume.call() - 1440.0) < 1.0 and not st()["features"][-1].has("orientation"), "all options are removed: %s" % [st()["features"][-1]])
	# A pattern of a hole along an edge
	ui.table.visible = false
	ui.exec({"cmd": "new"})
	cad.exec({"cmd": "feature.add", "type": "box", "x": "60", "y": "40", "z": "10", "at": [0, 0, 0], "op": "new"})
	cad.exec({"cmd": "feature.add", "type": "cylinder", "radius": "2", "height": "10", "at": [-25, -15, 0], "op": "cut", "body": int(st()["features"][0]["id"])})
	ui.sync()
	await solid("a plate with a hole")
	side_view()
	await frames(2)
	part.sel.clear()
	var hole := int(st()["features"][-1]["id"])
	part.copy("path3d", [hole] as Array[int])
	check(part.want() == "path", "Path pattern asks for the path")
	aim3(Vector3(5, -20, 10))
	pull()
	check(part.picks.size() == 1, "one edge for the pattern: %s" % [part.picks])
	push("low")
	check(part.want() == "count" and ui.keypad.visible, "then it asks for the number")
	type("3")
	await solid("three holes")
	f = st()["features"][-1]
	check(f["type"] == "path_pattern" and int(f.get("path_count", 0)) == 1, "the pattern uses the edge: %s %s" % [f, ui._toast])
	ui.table.visible = false
	ui.exec({"cmd": "new"})
