# SPDX-License-Identifier: LGPL-2.1-or-later
# Tests of the sculpt mode in the full interface, with the core and simulated hands.
# Build the libraries first: scripts/build_core.sh host and sculpt/build.sh host.
# Run: godot --headless --path app -s res://sculpt/test/sculpt_editor_test.gd    For pictures: -- --shots <folder>
extends "res://vr/test/run_core_test.gd"

const Clay := preload("res://sculpt/sculpt_editor.gd")
const BALL := 4.0 / 3.0 * PI

func tool_at(p: Vector3) -> void:   # The brush, not the pointer, is at this position of the model.
	ui.right.aim = Transform3D(Basis.IDENTITY, ui.model.global_transform * p + Vector3(0, 0, ui.clay.reach))

func drag(a: Vector3, b: Vector3, n: int, force := 1.0) -> void:
	tool_at(a)
	frames()
	for i in n + 1:
		tool_at(a.lerp(b, float(i) / n))
		ui.right.trigger = force
		frames()
	ui.right.trigger = 0.0
	frames()
	ready()

func ready() -> void:   # Until the thread of the clay is ready
	for i in 3:
		if ui.clay.node != null:
			ui.clay.node.call("wait")
		frames()

func wait_for(done: Callable, what: String) -> void:
	var t := Time.get_ticks_msec()
	while not done.call() and Time.get_ticks_msec() - t < 60000:
		await process_frame
		frames()
	check(done.call(), what)

static func stl_volume(path: String) -> float:
	var f := FileAccess.open(path, FileAccess.READ)
	if f == null:
		return -1.0
	f.seek(80)
	var v := 0.0
	for i in f.get_32():
		for k in 3:
			f.get_float()
		var p: Array[Vector3] = []
		for k in 3:
			var x := f.get_float()
			var y := f.get_float()
			p.append(Vector3(x, y, f.get_float()))
		v += p[0].dot(p[1].cross(p[2])) / 6.0
		f.get_16()
	return v

func clay_volume() -> float:
	var p := OS.get_cache_dir().path_join("clay_test_%d.ply" % OS.get_process_id())
	ui.clay.node.call("exec", {"cmd": "write", "path": p})
	ui.clay.node.call("wait")
	var s := p.replace(".ply", ".stl")
	cad.exec({"cmd": "export", "path": s, "meshes": [{"path": p, "name": "a"}], "skip": ui.part.bodies.keys()})
	var v := stl_volume(s)
	DirAccess.remove_absolute(p)
	DirAccess.remove_absolute(s)
	return v

func near(v: float, want: float, part: float, what: String) -> void:
	check(absf(v - want) <= absf(want) * part, "%s: %.1f, correct %.1f" % [what, v, want])

func clays() -> Array:
	return st()["sculptures"]

func run() -> void:
	var a := OS.get_cmdline_user_args()
	if a.has("--shots"):
		shots = a[a.find("--shots") + 1]
		root.size = Vector2i(1280, 960)
		cam = Camera3D.new()
		cam.fov = 55
		cam.near = 0.03
		root.add_child(cam)
	make()
	if cam != null:
		cam.make_current()
	var dir := OS.get_cache_dir().path_join("occucad_sculpt_%d" % OS.get_process_id())
	DirAccess.make_dir_recursive_absolute(dir)
	ui.files_dir = dir
	ui.action("clay_smooth")
	check(ui._toast_bad and ui._toast.contains("Sculpture"), "a clay tool without clay gives a message: " + ui._toast)
	if not Clay.available():
		ui.action("sculpture")
		check(not ui.clay.active and ui._toast_bad, "a message without the library: " + ui._toast)
	else:
		await brushes()
		await with_solids()
		await saved()
	for n in DirAccess.get_files_at(dir):
		DirAccess.remove_absolute(dir.path_join(n))
	DirAccess.remove_absolute(dir)
	print("%d checks, %d failures" % [count, fails])
	quit(1 if fails > 0 else 0)

func brushes() -> void:
	ui.action("sculpture")
	frames()
	check(ui.clay.active and clays().is_empty(), "an empty part starts with a ball immediately")
	ui.view.finish()
	frames(2)
	var ball := BALL * 64000.0
	near(clay_volume(), ball, 0.01, "the ball")
	check(ui.clay.radius * ui.clay._mm() > 1.0 and ui.clay.radius * ui.clay._mm() < 40.0, "the brush is smaller than the ball: %f mm" % (ui.clay.radius * ui.clay._mm()))
	var got: Array = []
	var take := func(c: String, r: Dictionary) -> void:
		if c == "mesh":
			got.append(r)
	ui.clay.node.connect("finished", take)
	ui.clay.node.call("exec", {"cmd": "mesh", "most": 2000})
	ready()
	ui.clay.node.disconnect("finished", take)
	var v6 := 0.0
	var pts: PackedVector3Array = got[0]["points"]
	var c3: PackedInt32Array = got[0]["corners"]
	for i in range(0, c3.size(), 3):
		v6 += pts[c3[i]].dot(pts[c3[i + 1]].cross(pts[c3[i + 2]])) / 6.0
	near(v6, ball, 0.03, "the mesh with few triangles")
	check(c3.size() <= 6000 and got[0]["sizes"].size() * 3 == c3.size(), "number of triangles: %d" % (c3.size() / 3))
	await shot("sculpt_start")
	drag(Vector3(-15, 0, 42), Vector3(15, 0, 42), 30)
	var v := clay_volume()
	check(v > ball * 1.005, "the trigger adds clay: %f" % (v / ball))
	check(ui.clay.can_undo and not ui.clay.can_redo, "undo of the clay")
	push("low", ui.left)
	ready()
	near(clay_volume(), ball, 0.01, "X removes the last stroke")
	push("high", ui.left)
	ready()
	near(clay_volume(), v, 0.001, "Y brings the stroke back")
	push("low")
	check(ui.clay.reverse and ui.clay.prompt().begins_with("Remove"), "A removes clay")
	drag(Vector3(0, -20, 38), Vector3(0, 20, 38), 30)
	check(clay_volume() < v, "the brush removes clay")
	push("high")
	check(not ui.clay.reverse and not ui.wheel.visible, "B stops the second function")
	ui.action("undo")
	ui.action("undo")
	ready()
	near(clay_volume(), ball, 0.01, "undo of all strokes")
	# Mirror
	ui.action("clay_mirror")
	drag(Vector3(38, 0, 0), Vector3(38, 0, 12), 20)
	var b: AABB = ui.clay.bounds()
	check(absf(b.position.x + b.end.x) < 1.0 and b.size.x > 82.0, "the mirror makes the two sides: %s" % b)
	await shot("sculpt_mirror")
	ui.action("clay_mirror")
	for t: String in ["clay_smooth", "clay_move", "clay_inflate", "clay_flatten", "clay_crease", "clay_pinch", "clay_twist"]:
		ui.action(t)
		check(ui.clay.tool == t and ui.clay.prompt() != "", "tool " + t)
		var was := int(ui.clay.state["version"])
		drag(Vector3(0, -10, 40), Vector3(0, 10, 44), 15)
		check(int(ui.clay.state["version"]) > was, t + " changes the clay")
	await shot("sculpt_tools")
	# The thumbstick changes the size and the distance of the brush.
	var r: float = ui.clay.radius
	ui.right.stick = Vector2(0, 1)
	frames(10)
	check(ui.clay.radius > r, "a larger brush")
	r = ui.clay.reach
	ui.right.stick = Vector2(1, 0)
	frames(10)
	check(ui.clay.reach > r, "a larger distance")
	ui.right.stick = Vector2.ZERO
	frames()
	push("click")
	type("8")
	near(ui.clay.radius * ui.clay._mm(), 8.0, 0.001, "typed radius")
	# Full clay
	ui.action("clay_size")
	type("50")
	ready()
	near(ui.clay.bounds().get_longest_axis_size(), 50.0, 0.03, "typed size")
	ui.action("undo")
	ready()
	var step: float = ui.clay.state["step"]
	ui.action("clay_finer")
	ready()
	near(ui.clay.state["step"], step / 1.4, 0.001, "finer clay")
	ui.action("clay_coarser")
	ready()
	ui.action("clay_place")
	var c: Vector3 = ui.clay.bounds().get_center()
	drag(Vector3(0, 0, 0), Vector3(30, 0, 0), 10)
	check(absf(ui.clay.bounds().get_center().x - c.x - 30.0) < 1.0 and ui.clay.node.transform == Transform3D.IDENTITY, "all of the clay moves: %s" % ui.clay.bounds().get_center())
	ui.action("undo")
	ready()
	ui.action("clay_cut")
	v = clay_volume()
	tool_at(Vector3(0, 0, 0))
	frames()
	await shot("sculpt_cut")
	pull()
	ready()
	near(clay_volume(), v / 2.0, 0.15, "the cut removes one half")
	ui.action("undo")
	ready()
	ui.action("clay_color")
	ui.action("pad")
	check(ui._toast_bad and ui.clay.active, "a tool of the part does not operate: " + ui._toast)
	ui.action("clay_done")
	ready()
	check(not ui.clay.active and clays().size() == 1 and clays()[0]["color"] == "#" + Clay.COLORS[1] and clays()[0]["how"] == "add", "the part has the sculpture: %s" % [clays()])
	check(ui.clay.views.size() == 1 and ui.clay.views.values()[0]["node"].visible, "the sculpture stays visible")
	ui.action("undo")
	check(clays().is_empty() and ui.clay.views.is_empty(), "one undo step of the part removes the sculpture")
	ui.action("redo")
	check(clays().size() == 1 and ui.clay.views.size() == 1, "redo")
	ui.clay.views.values()[0]["node"].call("wait")
	check(ui.clay.box().size.x > 80.0, "redo loads the clay again: %s" % ui.clay.box())
	# Change it again from the history, and stop without a change.
	ui.action("history")
	press_item(ui.table, "clay_edit:%d" % clays()[0]["id"])
	check(ui.clay.active, "Edit in the history")
	ready()
	var stamp: int = clays()[0]["stamp"]
	ui.action("clay_done")
	ready()
	check(not ui.clay.active and clays()[0]["stamp"] == stamp, "no change, no new undo step")
	ui.action("history")
	press_item(ui.table, "clay_kill:%d" % clays()[0]["id"])
	check(clays().is_empty(), "Delete in the history")
	ui.table.visible = false

func with_solids() -> void:
	ui.part_files._file = "part"
	cad.exec({"cmd": "new"})
	var plate: int = cad.exec({"cmd": "feature.add", "type": "box", "x": "60", "y": "60", "z": "20", "op": "new"})["feature"]
	await solid("plate")
	ui.action("sculpture")
	check(ui.table.visible and not ui.clay.active, "the app asks for the start shape")
	press_item(ui.table, "answer:0")
	frames()
	check(ui.clay.active, "a ball beside a solid")
	near(ui.clay.bounds().size.x, 30.0, 0.05, "the ball has a size that fits the solid")
	ready()
	# Half of the ball goes into the plate.
	var top: float = ui.part.bounds().end.z
	ui.clay.node.call("exec", {"cmd": "place", "transform": Transform3D(Basis.IDENTITY, Vector3(0, 0, -15))})
	ready()
	near(ui.clay.bounds().get_center().z, top, 0.05, "the ball is on the surface")
	ui.action("clay_done")
	ready()
	var id := str(int(clays()[0]["id"]))
	var half := BALL * 3375.0 / 2.0
	for how: Array in [["add", 72000.0 + half], ["cut", 72000.0 - half], ["common", half], ["", 72000.0 + 2.0 * half]]:
		check(clays()[0]["how"] == how[0], "function of the sculpture: " + how[0])
		ui.action("exports")
		ui._show_table("exports")
		press_item(ui.table, "export:stl")
		if ui.table.visible and ui._table_kind == "message":   # The file is from the last export. This session made it, so there must be no question.
			check(false, "no question: %s" % ui.questions._message)
		await wait_for(func() -> bool: return not ui.clay.working, "the export is complete")
		near(stl_volume(ui.files_dir.path_join("part.stl")), how[1], 0.01, "volume with \"%s\"" % how[0])
		ui.table.visible = false
		ui.action("history")
		press_item(ui.table, "clay_how:" + id)
	ui.table.visible = false
	await wait_for(func() -> bool: return true, "")
	# The final part in the headset
	ui.action("final_part")
	await wait_for(func() -> bool: return ui.clay.viewing, "the final part is visible")
	check(not ui.part.bodies[plate]["node"].visible and not ui.clay.views.values()[0]["node"].visible and ui.clay.prompt().contains("1 object"), "only the final part is visible: " + ui.clay.prompt())
	ui.view.finish()
	await shot("sculpt_final")
	tool_at(Vector3(500, 0, 0))
	pull()
	check(not ui.clay.viewing and ui.part.bodies[plate]["node"].visible, "the trigger brings the parts back")
	# One file for each object
	ui.action("history")
	press_item(ui.table, "clay_how:" + id)
	press_item(ui.table, "clay_how:" + id)
	press_item(ui.table, "clay_how:" + id)
	check(clays()[0]["how"] == "", "separate")
	ui.exchange._which = 2
	ui.exchange._export("stl")
	await wait_for(func() -> bool: return not ui.clay.working, "the second export is complete")
	near(stl_volume(ui.files_dir.path_join("part_Sculpture_1.stl")), 2.0 * half, 0.01, "file of the sculpture")
	near(stl_volume(ui.files_dir.path_join("part_%s.stl" % ui.part.solid_name(plate).replace(" ", "_"))), 72000.0, 0.001, "file of the solid")
	ui.exchange._which = 0
	ui.exchange._export("step")
	check(FileAccess.file_exists(ui.files_dir.path_join("part.step")), "a STEP file has only the solids: " + ui._toast)
	# A solid that cuts the clay, with a space around it
	ui.action("history")
	press_item(ui.table, "clay_edit:" + id)
	ready()
	ui.action("clay_subtract")
	type("0.5")
	ready()
	check(clay_volume() < half and clay_volume() > half * 0.8, "the solid cuts the clay: %f" % (clay_volume() / half))
	# A solid from the clay
	ui.action("clay_to_solid")
	for i in 600:
		if ui.importing != 0:
			break
		await process_frame
		frames()
	var clay_file: String = ui.exchange._clay_file
	check(ui.part.bodies.size() == 2 or clay_file != "" and FileAccess.file_exists(clay_file), "the file stays until the core reads it")
	await wait_for(func() -> bool: return ui.part.bodies.size() == 2 and ui.importing == 0, "the clay is a solid: " + ui._toast)
	check(clay_file != "" and not FileAccess.file_exists(clay_file), "then the app deletes the file")
	check(not ui.clay.active and clays()[0]["hidden"], "the sculpture is hidden after that")
	near(volume(), 72000.0 + half * 0.93, 0.05, "volume of the two solids")
	ui.action("undo")
	ui.action("undo")
	# Clay with the shape of a solid
	cad.exec({"cmd": "new"})
	plate = cad.exec({"cmd": "feature.add", "type": "box", "x": "60", "y": "60", "z": "20", "op": "new"})["feature"]
	await solid("plate")
	ui.action("sculpture")
	press_item(ui.table, "answer:1")
	ready()
	check(ui.clay.active and clays().size() == 1 and clays()[0]["replaces"] == [plate], "the copy replaces the solid: %s" % [clays()])
	check(not ui.part.bodies[plate]["node"].visible, "the solid is hidden")
	near(clay_volume(), 72000.0, 0.01, "volume of the copy")
	near(volume(), 72000.0, 0.0001, "the solid did not change")
	ui.action("clay_add")
	drag(Vector3(0, 0, 21), Vector3(20, 0, 21), 20)
	await shot("sculpt_copy")
	var v := clay_volume()
	ui.action("clay_done")
	ready()
	ui.exchange._export("stl")
	await wait_for(func() -> bool: return not ui.clay.working, "export of the copy")
	near(stl_volume(ui.files_dir.path_join("part.stl")), v, 0.001, "the file has the clay, but not the solid below it")
	ui.table.visible = false
	press_history("clay_hide:%d" % clays()[0]["id"])
	frames()
	check(ui.part.bodies[plate]["node"].visible and not ui.clay.views.values()[0]["node"].visible, "a hidden sculpture brings the solid back")
	press_history("clay_hide:%d" % clays()[0]["id"])

func press_history(id: String) -> void:
	ui.action("history")
	press_item(ui.table, id)
	ui.table.visible = false

func saved() -> void:
	var id: int = clays()[0]["id"]
	press_history("clay_edit:%d" % id)
	ready()
	drag(Vector3(0, 0, 21), Vector3(-20, 0, 21), 20)
	var v := clay_volume()
	ui._notification(Node.NOTIFICATION_APPLICATION_PAUSED)
	var p: String = ui.files_dir.path_join("sculpted.vrcad")
	check(cad.exec({"cmd": "save", "path": p}).get("ok", false) and ui.clay.active, "a pause keeps the clay, and the mode continues")
	ui.part_files._new_part()
	frames()
	check(not ui.clay.active and clays().is_empty() and ui.clay.views.is_empty(), "a new part has no sculpture")
	cad.exec({"cmd": "load", "path": p})
	frames()
	press_history("clay_edit:%d" % id)
	ready()
	near(clay_volume(), v, 0.0001, "the file has the sculpture")
	await shot("sculpt_loaded")
	ui.voice_command("smooth", ui.spoken._phrases().get("smooth", ""), "", "")
	check(ui.clay.tool == "clay_smooth", "a spoken tool")
	ui.voice_command("done", ui.spoken._phrases().get("done", ""), "", "")
	ready()
	check(not ui.clay.active, "a spoken end")
	check(ui.spoken._phrases().get("smooth", "") != "clay_smooth", "the words of the part after that")
