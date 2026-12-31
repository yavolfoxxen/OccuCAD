# SPDX-License-Identifier: LGPL-2.1-or-later
# Tests of the scan mode with simulated hands and the real VrCloud library. Build the library first: cloud/build.sh host
# Run: godot --headless --path app -s res://cloud/test/scan_editor_test.gd
# With pictures: xvfb-run godot --path app -s res://cloud/test/scan_editor_test.gd -- --shots <folder>
extends "res://vr/test/run_tests.gd"

const Scan := preload("../scan_editor.gd")

var scan: RefCounted
var dir := ""

## One frame of the scan mode, in the same sequence as in vr_root.gd.
func scan_frames(n: int = 1) -> void:
	for i in n:
		ui.right.update(DT)
		ui.view.update(ui.right, ui.left, DT)
		scan.update(ui.right, true, DT)

## Puts the hand so that the centre of the sphere tool is at a point of the scan.
func hand(p: Vector3, held: bool = false) -> void:
	var at: Vector3 = scan.node.to_global(p)
	var b := Basis.looking_at(Vector3(0, -0.3, -1).normalized())
	ui.right.aim = Transform3D(b, at + b.z * scan.reach)
	ui.right.trigger = 1.0 if held else 0.0
	scan_frames()

func finish() -> void:
	var t := Time.get_ticks_msec()
	while scan.state.get("busy", false) and Time.get_ticks_msec() - t < 30000:
		await process_frame
	check(not scan.state.get("busy", false), "the command is complete")
	for i in 3:
		await process_frame

func run() -> void:
	var args := OS.get_cmdline_user_args()
	if args.size() == 2 and args[0] == "--shots":
		shots = args[1]
	create_timer(60.0).timeout.connect(func() -> void:
		print("FAIL: the test did not complete in 60 seconds")
		quit(1))
	check(Scan.available(), "the class VrCloud exists")
	if not Scan.available():
		quit(1)
		return
	await make()
	if shots != "":
		root.size = Vector2i(1280, 960)
		cam = Camera3D.new()
		cam.fov = 45
		cam.near = 0.03
		root.add_child(cam)
		cam.make_current()
	dir = OS.get_cache_dir().path_join("occucad_scan_test")
	DirAccess.make_dir_recursive_absolute(dir)
	for f in DirAccess.get_files_at(dir):
		DirAccess.remove_absolute(dir.path_join(f))
	ui.files_dir = dir
	scan = Scan.new()
	scan.ui = ui
	scan.setup()
	check(scan.extensions.has("laz") and scan.extensions.has("ply"), "extensions")
	_table_of_tools()
	_scan_file()
	await _open()
	await _select()
	await _shapes()
	await _clean()
	await _sizes()
	await _close()
	await _position()
	await _area()
	await _stopped()
	await _noise()
	for f in DirAccess.get_files_at(dir):
		DirAccess.remove_absolute(dir.path_join(f))
	print("scan_editor_test: %d checks, %d failures" % [count, fails])
	quit(1 if fails > 0 else 0)

func _table_of_tools() -> void:
	var seen := {}
	for e: Variant in Scan.WHEEL_SCAN:
		if e is String:
			seen[e] = true
		else:
			check(e[2].size() <= 8, "a wheel has 8 items or less")
			for i: Variant in e[2]:
				for id: String in ([i] if i is String else i[2]):
					seen[id] = true
	for id: String in Scan.LIST:
		check(seen.has(id), "the wheel has " + id)
		check(id.begins_with("scan_"), "name of " + id)
	for id: String in seen:
		check(Scan.LIST.has(id), "the list has " + id)
	for id: String in Scan.phrases().values():
		check(Scan.LIST.has(id), "spoken name of " + id)

## A cylinder (radius 15, height 40) on a table, and a small group of bad points in the air.
func _scan_file() -> void:
	var rng := RandomNumberGenerator.new()
	rng.seed = 5
	var f := FileAccess.open(dir.path_join("part.xyz"), FileAccess.WRITE)
	for i in 40000:
		var a := rng.randf() * TAU
		f.store_line("%.4f %.4f %.4f 150 170 190" % [cos(a) * 15.0, sin(a) * 15.0, rng.randf() * 40.0])
	for i in 40000:
		f.store_line("%.4f %.4f %.4f 120 110 100" % [rng.randf_range(-50, 50), rng.randf_range(-50, 50), rng.randf_range(-0.05, 0.05)])
	for i in 60:
		f.store_line("%.4f %.4f %.4f 200 200 200" % [40 + rng.randf(), 40 + rng.randf(), 50 + rng.randf()])
	f.close()

func _open() -> void:
	scan.open(dir.path_join("missing.xyz"))
	await finish()
	check(not scan.active, "a missing file does not start the scan mode")
	check(scan.open(dir.path_join("part.xyz")) and scan.active, "open")
	check(scan.prompt().contains("%"), "the text shows the progress")
	check(scan.suggestions().is_empty() and not scan.can("scan_delete"), "no tools during the load")
	await finish()
	check(scan.state["alive"] == 80060, "points: %d" % scan.state["alive"])
	check(absf(scan.bounds().size.x - 100.0) < 0.1, "size in mm")
	ui.view.update(ui.right, ui.left, 1.0)
	check(ui.view.zoom > 1.0, "the view shows the full scan")
	check(scan.suggestions().has("scan_clean") and not scan.suggestions().has("scan_delete"), "suggestions without a selection")
	check(not scan.can_undo, "no undo after the load")
	await shot("scan_open")

func _select() -> void:
	# One trigger pull along a path is one step.
	hand(Vector3(0, -15, 10))
	hand(Vector3(0, -15, 10), true)
	hand(Vector3(0, -15, 20), true)
	hand(Vector3(0, -15, 30), true)
	hand(Vector3(0, -15, 30))
	var n: int = scan.state["selected"]
	check(n > 500, "the sphere selects points: %d" % n)
	check(scan.suggestions().has("scan_delete"), "suggestions with a selection")
	await shot("scan_select")
	push("low")
	scan.remove = false
	ui.right.low = true
	scan_frames()
	ui.right.low = false
	scan_frames()
	check(scan.remove, "A changes to remove")
	hand(Vector3(0, -15, 30))
	hand(Vector3(0, -15, 30), true)
	hand(Vector3(0, -15, 30))
	check(scan.state["selected"] < n, "the sphere removes points from the selection")
	scan.remove = false
	check(scan.undo() and scan.state["selected"] == n, "undo of one pull")
	check(scan.undo() and scan.state["selected"] == 0 and not scan.can_undo, "undo of the first pull")
	check(scan.redo() and scan.state["selected"] == n, "redo")
	scan.action("scan_delete")
	check(scan.state["alive"] == 80060 - n, "delete")
	check(scan.undo() and scan.state["alive"] == 80060, "undo of delete")
	scan.action("scan_clear")
	# The grip makes the hand slow.
	hand(Vector3(0, 0, 100))
	ui.right.squeeze = 1.0
	scan_frames()
	var from: Vector3 = scan.node.to_local(ui.right.aim.origin)
	hand(Vector3(0, 0, 150))
	var hand_move: float = (scan.node.to_local(ui.right.aim.origin) - from).length()
	var a: Vector3 = scan._last
	ui.right.trigger = 1.0
	scan_frames()
	check(absf(scan._last.z - 110.0) < 1.0, "slow movement: %s after %.0f mm" % [scan._last, hand_move])
	ui.right.trigger = 0.0
	ui.right.squeeze = 0.0
	scan_frames(2)
	# Size and distance of the sphere
	var r: float = scan.radius
	ui.right.stick = Vector2(0, 1)
	scan_frames(20)
	check(scan.radius > r * 1.2, "the thumbstick changes the size")
	ui.right.stick = Vector2(1, 0)
	var d: float = scan.reach
	scan_frames(20)
	ui.right.stick = Vector2.ZERO
	scan_frames()
	check(scan.reach > d, "the thumbstick changes the distance")
	scan.next()
	type("5")
	var mm: float = 1.0 / scan.node.global_basis.x.length()
	check(absf(scan.radius * mm - 5.0) < 0.01, "a typed radius: %.3f" % (scan.radius * mm))

func _shapes() -> void:
	# Box around the bad points in the air
	scan.action("scan_box")
	hand(Vector3(38, 38, 48))
	hand(Vector3(38, 38, 48), true)
	hand(Vector3(43, 43, 53), true)
	await shot("scan_box")
	hand(Vector3(43, 43, 53))
	check(scan.state["selected"] == 60, "box: %d" % scan.state["selected"])
	check(scan.tool == "scan_sphere", "after the box, the sphere tool is active")
	scan.action("scan_clear")
	# Touching points
	scan.action("scan_grow")
	aim_scan(Vector3(40.5, 40.5, 50.5))
	await finish()
	check(scan.state["selected"] == 60, "touching points: %d" % scan.state["selected"])
	check(scan.back() and scan.tool == "scan_sphere", "B stops the tool")
	check(not scan.back(), "B opens the wheel when no tool is active")
	# Cut plane
	scan.action("scan_cut")
	hand(Vector3(0, 0, 20))
	check(scan.node.get_state()["clip"], "the cut plane operates")
	await shot("scan_cut")
	ui.right.trigger = 1.0
	scan_frames()
	ui.right.trigger = 0.0
	scan_frames()
	check(scan.tool == "scan_sphere" and scan.state["clip"], "the cut plane stays")
	scan.action("scan_cut")
	check(not scan.state["clip"], "the second selection stops the cut plane")

## Pulls the trigger with the pointer on a point of the scan.
func aim_scan(p: Vector3) -> void:
	var at: Vector3 = scan.node.to_global(p)
	var o := Vector3(0.18, 1.15, -0.05)
	ui.right.aim = Transform3D(Basis.looking_at(at - o, Vector3.UP), o)
	scan_frames()
	ui.right.trigger = 1.0
	scan_frames()
	ui.right.trigger = 0.0
	scan_frames()

func _clean() -> void:
	scan.action("scan_clear")
	scan.action("scan_table")
	await finish()
	check(absi(scan.state["selected"] - 40000) < 800, "table: %d" % scan.state["selected"])
	await shot("scan_table")
	scan.action("scan_delete")
	scan.action("scan_groups")
	await finish()
	check(scan.state["selected"] == 60, "small group: %d" % scan.state["selected"])
	scan.action("scan_delete")
	scan.action("scan_cylinder")
	check(scan.tool == "scan_cylinder" and scan._fit.is_empty() and scan.prompt().contains("Pull the trigger"), "without a selection, the user points to the surface: " + scan.prompt())
	aim_scan(Vector3(0, -15, 30))
	await finish()
	check(scan._at != null and absf(scan._fit.get("radius", 0.0) - 15.0) < 0.05 and scan.tool == "scan_cylinder", "the shape below the pointer: " + str(scan._fit))
	check(scan.back() and scan.tool == "scan_cylinder" and scan.back() and scan.tool == "scan_sphere", "B removes the shape, then stops the tool")
	scan.action("scan_cylinder")
	scan.next()
	await finish()
	check(scan._fit.get("shape", "") == "cylinder" and absf(scan._fit.get("radius", 0.0) - 15.0) < 0.02, "cylinder: " + str(scan._fit))
	check(scan.prompt().contains("Diameter 30"), "text: " + scan.prompt())
	check(scan.suggestions().has("scan_variable"), "a diameter can become a variable")
	await shot("scan_cylinder")
	scan.action("scan_variable")
	type("bolt_d")
	check(last("var.set").get("name", "") == "bolt_d" and float(last("var.set").get("expr", "0")) > 29.9, "variable: " + str(last("var.set")))
	# Issue 186: a second measurement does not change the first variable.
	scan.action("scan_variable")
	check(ui.keypad.text == "diameter_1", "a free name: " + ui.keypad.text)
	ui.keypad.key("ok")
	scan._fit["radius"] = 4.0
	scan.action("scan_variable")
	check(ui.keypad.text == "diameter_2", "the next free name: " + ui.keypad.text)
	type("diameter_1")
	check(ui.keypad.visible, "a name in use gives a question")
	type("diameter_2")
	var made := {}
	for v: Dictionary in cad.doc["variables"]:
		made[v["name"]] = float(v["expr"])
	check(made.get("diameter_1", 0.0) > 29.9 and is_equal_approx(made.get("diameter_2", 0.0), 8.0), "the two values: %s" % [made])
	scan.action("scan_thin")
	type("2")
	await finish()
	check(scan.state["alive"] < 3000 and scan.state["alive"] > 500, "fewer points: %d" % scan.state["alive"])
	scan.undo()
	scan.action("scan_smooth")
	type("3")
	check(scan.back(), "B stops slow work")
	await finish()

func _sizes() -> void:
	var z: float = scan.bounds().size.z
	scan.action("scan_unit")
	check(scan.state["unit"] == "cm" and absf(scan.bounds().size.z - z * 10.0) < 0.1, "unit: " + str(scan.state["unit"]))
	check(scan.undo(), "undo of the unit")
	check(absf(scan.bounds().size.z - z) < 0.01, "size after undo")
	check(scan.state["unit"] == "mm", "unit after undo: " + str(scan.state["unit"]))
	scan._distance(Vector3(0, 0, 0))
	scan._distance(Vector3(0, 0, 20))
	type("40")
	check(absf(scan.bounds().size.z - z * 2.0) < 0.05, "true size: %f" % scan.bounds().size.z)
	scan.undo()

## The top of a block of 60 x 40 x 20 mm with a pin (radius 6, center at 20, 10), with a turn of 27 degrees around Z.
func _position() -> void:
	var rng := RandomNumberGenerator.new()
	rng.seed = 9
	var turn := Transform3D(Basis(Vector3.BACK, deg_to_rad(27.0)), Vector3(130, -45, 7))
	var f := FileAccess.open(dir.path_join("block.xyz"), FileAccess.WRITE)
	for i in 60000:
		var u := rng.randf()
		var v := rng.randf()
		var p := Vector3(u * 60.0, v * 40.0, 20.0)
		match i % 6:
			0: p = Vector3(u * 60.0, 0.0, v * 20.0)
			1: p = Vector3(u * 60.0, 40.0, v * 20.0)
			2: p = Vector3(0.0, u * 40.0, v * 20.0)
			3: p = Vector3(20.0 + cos(u * TAU) * 6.0, 10.0 + sin(u * TAU) * 6.0, 20.0 + v * 15.0)
		p = turn * (p + Vector3(rng.randfn(), rng.randfn(), rng.randfn()) * 0.03)
		f.store_line("%.4f %.4f %.4f" % [p.x, p.y, p.z])
	f.close()
	check(scan.open(dir.path_join("block.xyz")), "open the block")
	await finish()
	var middle := func(at: Vector3, size: Vector3) -> void: scan._exec({"cmd": "select.box", "transform": turn * Transform3D(Basis.IDENTITY, at), "size": size, "mode": "replace"})
	check(not scan.can("scan_zero"), "Set as zero needs a shape or a selection")
	middle.call(Vector3(30, 0, 10), Vector3(50, 1, 16))
	scan.action("scan_plane")
	await finish()
	check(scan.suggestions().has("scan_front"), "the hand panel gives Set as front")
	scan.action("scan_front")
	await finish()
	check(scan.can_undo and scan.saved == "", "the scan has changes")
	scan.action("scan_plane")
	if scan._fit.is_empty() and not scan.state["busy"]:
		scan.next()
	await finish()
	var n: Vector3 = scan._fit["direction"]
	check(absf(rad_to_deg(atan2(n.x, absf(n.y)))) < 0.1, "the front is parallel to the main plane: %s" % n)
	var size: Vector3 = scan.bounds().size
	check(absf(size.x - 60.0) < 0.5 and absf(size.y - 40.0) < 0.5, "size after the turn: %s" % size)
	check(scan.undo(), "undo of the turn")
	check(scan.bounds().size.x > 65.0, "the scan has its first direction again")
	scan.redo()
	# Find the pin above the block, and put its axis at zero.
	var b: AABB = scan.bounds()
	scan._exec({"cmd": "select.box", "transform": Transform3D(Basis.IDENTITY, b.position + Vector3(20, 10, 28)), "size": Vector3(16, 16, 12), "mode": "replace"})
	scan.action("scan_cylinder")
	await finish()
	check(scan.suggestions().has("scan_zero"), "the hand panel gives Set as zero")
	scan.action("scan_zero")
	check(absf(scan.bounds().position.x + 20.0) < 0.3 and absf(scan.bounds().position.y + 10.0) < 0.3, "the pin is at zero: %s" % scan.bounds())
	check(absf(scan.bounds().position.z - b.position.z) < 0.001, "the height stays")
	var good: AABB = scan.bounds()
	await shot("scan_zero")
	check(scan.undo() and absf(scan.bounds().position.x - b.position.x) < 0.001, "undo of the zero point")
	scan.redo()
	# The center of a selection
	scan._exec({"cmd": "select.box", "transform": Transform3D(Basis.IDENTITY, Vector3(5, 5, good.position.z + 20.0)), "size": Vector3(4, 4, 4), "mode": "replace"})
	scan.action("scan_zero")
	check(absf(scan.bounds().position.x + 25.0) < 0.4, "the center of the selection: %s" % scan.bounds())
	scan.undo()
	# The part file keeps the new position.
	scan.action("scan_save")
	await finish()
	var l: Dictionary = scan.link()
	check(l.get("file", "") == "block_clean.ply" and l["origin"] == [0.0, 0.0, 0.0], "link: %s" % l)
	scan.action("scan_close")
	scan.saved = ""
	scan.attach(dir.path_join("block_clean.ply"), l)
	await finish()
	check((scan.bounds().position - good.position).length() < 0.01, "the same position after the load: %s" % scan.bounds())

## A file with too many points: a preview, then all points of one area.
func _area() -> void:
	var f := FileAccess.open(dir.path_join("field.xyz"), FileAccess.WRITE)
	for i in 40000:   # 200 x 200 points, 1 mm between them
		f.store_line("%d %d %d" % [i % 200, i / 200, (i * 7) % 5])
	f.close()
	scan.most = 5000
	scan.open(dir.path_join("part.xyz"))
	await finish()
	scan.most = 5000000
	scan.open(dir.path_join("block.xyz"))
	await finish()
	check(not scan.can("scan_area"), "a file with all its points has no areas")
	scan.most = 5000
	check(scan.open(dir.path_join("field.xyz"), "mm"), "open the field")
	await finish()
	check(scan.state["alive"] <= 5000 and scan.state["step"] > 1 and scan.suggestions().has("scan_area"), "the preview: %d" % scan.state["alive"])
	var full: AABB = scan.bounds()
	scan.action("scan_area")
	hand(Vector3(49.5, 49.5, -1))
	hand(Vector3(49.5, 49.5, -1), true)
	hand(Vector3(79.5, 89.5, 9), true)
	check(scan._helper.visible, "the box is visible")
	await shot("scan_area_box")
	hand(Vector3(79.5, 89.5, 9))
	check(scan.state["busy"], "the load starts when the user releases the trigger")
	await finish()
	# The hand is a little filtered, so the box is not exact.
	var n: int = scan.state["alive"]
	check(absi(n - 1200) < 200 and scan.state["step"] == 1 and scan.state["area"], "all points of the area: %d" % scan.state["alive"])
	var b: AABB = scan.bounds()
	check((b.position - Vector3(50, 50, 0)).length() < 3.0 and roundi((b.size.x + 1.0) * (b.size.y + 1.0)) == n, "the area stays at its position: %s" % b)
	check(scan.link().is_empty() and scan._saved, "the part cannot use the area before the user saves it")
	await shot("scan_area")
	# An error keeps the scan and its file.
	scan._load_area(AABB(Vector3(500, 500, 0), Vector3(10, 10, 10)))
	await finish()
	check(scan.active and scan.state["alive"] == n and scan.file.ends_with("field.xyz"), "an empty area keeps the scan")
	# Changes: the first time, the app asks. The second time, it opens the full file.
	scan._exec({"cmd": "select.box", "transform": Transform3D(Basis.IDENTITY, b.get_center()), "size": Vector3(5, 5, 20), "mode": "replace"})
	scan.action("scan_delete")
	scan.action("scan_area")
	check(not scan.state.get("busy", false), "the changes stay")
	scan.action("scan_area")
	await finish()
	check(not scan.state["area"] and scan.bounds().is_equal_approx(full), "the full file: %s" % scan.bounds())
	# After the save, the part can use the area.
	scan._load_area(AABB(Vector3(49.5, 49.5, -1), Vector3(30, 40, 10)))
	await finish()
	scan.action("scan_save")
	await finish()
	check(scan.link().get("file", "") == "field_clean.ply", "link: %s" % scan.link())
	scan.action("scan_close")
	check(not scan.active, "close the area")

## The headset stops the app: a scan that is too large, and changes that the user did not save.
func _stopped() -> void:
	var path := dir.path_join("block.xyz")
	var f := FileAccess.open(Scan.MARK, FileAccess.WRITE)
	f.store_string(path)
	f.close()
	scan.saved = ""
	scan.attach(path, {})
	check(not scan.state.get("busy", false) and not scan.shown and ui._toast.contains("stopped the app"), "a scan that stopped the app does not open again: " + ui._toast)
	check(scan.open(path), "the user can try again")
	check(FileAccess.get_file_as_string(Scan.MARK) == path, "the mark exists during the load")
	await finish()
	check(not FileAccess.file_exists(Scan.MARK), "no mark after the load")
	scan.keep_copy()
	check(not scan.state.get("busy", false), "no copy without changes")
	scan._exec({"cmd": "select.half", "point": scan.bounds().get_center(), "normal": Vector3.RIGHT})
	scan.action("scan_delete")
	var n: int = scan.state["alive"]
	scan.keep_copy()
	await finish()
	var copy := dir.path_join("block_unsaved.ply")
	check(FileAccess.file_exists(copy) and not scan._saved and scan.saved == "", "a copy of the changes")
	scan.keep_copy()
	check(not scan.state.get("busy", false), "one copy is sufficient")
	# The next start: the user opens the original file, and then the copy.
	scan._saved = true
	scan._copy = ""
	scan.open(path)
	await finish()
	check(ui._toast.contains("block_unsaved.ply"), "the app tells the user about the copy: " + ui._toast)
	scan.open(copy)
	await finish()
	check(scan.state["alive"] == n and FileAccess.file_exists(copy), "the copy has the changes")
	check(scan._free_name().get_file().begins_with("block_clean"), "name: " + scan._free_name())
	# After a save, the copy is not necessary.
	scan.open(path)
	await finish()
	scan.action("scan_invert")
	scan._exec({"cmd": "select.half", "point": scan.bounds().get_center(), "normal": Vector3.RIGHT, "mode": "replace"})
	scan.action("scan_delete")
	scan.keep_copy()
	await finish()
	scan.action("scan_save")
	await finish()
	check(not FileAccess.file_exists(copy) and scan._saved, "the save removes the copy")
	scan.action("scan_close")

## A lidar file (LAS 1.2) in which the survey marks 3 of 100 points as noise (class 7)
func _noise() -> void:
	var b := PackedByteArray()
	b.resize(227 + 100 * 20)
	for i in 4:
		b[i] = "LASF".unicode_at(i)
	b[24] = 1
	b[25] = 2
	b.encode_u16(94, 227)
	b.encode_u32(96, 227)
	b.encode_u16(105, 20)
	b.encode_u32(107, 100)
	for k in 3:
		b.encode_double(131 + 8 * k, 0.001)
		b.encode_double(179 + 16 * k, 10.0)   # Maximum. The minimum is 0.
	for i in 100:
		var at := 227 + 20 * i
		b.encode_s32(at, (i % 10) * 1000)
		b.encode_s32(at + 4, (i / 10) * 1000)
		b[at + 15] = 7 if i < 3 else 2
	var f := FileAccess.open(dir.path_join("survey.las"), FileAccess.WRITE)
	f.store_buffer(b)
	f.close()
	check(scan.open(dir.path_join("survey.las")), "open the lidar file")
	await finish()
	check(int(scan.state["alive"]) == 100 and int(scan.state["selected"]) == 3, "the noise is selected: %s" % [scan.state])
	check(ui._toast.contains("Red points: 3."), "the message tells about the noise: %s" % ui._toast)
	scan.action("scan_smooth")
	check(ui.keypad.title.contains("red points only"), "the pad tells that only the red points move: %s" % ui.keypad.title)
	ui.keypad.key("cancel")
	scan.action("scan_delete")
	check(int(scan.state["alive"]) == 97, "without the noise")

func _close() -> void:
	scan.action("scan_close")
	check(scan.active, "a scan with changes stays open the first time")
	scan.action("scan_save")
	await finish()
	check(FileAccess.file_exists(dir.path_join("part_clean.ply")) and FileAccess.file_exists(dir.path_join("part.xyz")), "the original file stays")
	scan.action("scan_close")
	check(not scan.active and not scan.node.visible, "close")
	check(scan.open(dir.path_join("part_clean.ply")), "open the clean file")
	await finish()
	check(scan._free_name().ends_with("part_clean_2.ply"), "the next name is free: " + scan._free_name())
	scan.action("scan_close")
	check(not scan.active, "a scan without changes closes immediately")
