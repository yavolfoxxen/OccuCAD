# SPDX-License-Identifier: LGPL-2.1-or-later
# Tests of the scan mode in the full interface, with simulated hands. The tools have their own test in res://cloud/test/.
# Build the library first: cloud/build.sh host. Without the library, this test examines only the messages.
# Run: godot --headless --path app -s res://vr/test/run_scan_test.gd
extends "res://vr/test/run_tests.gd"

const Scan := preload("res://cloud/scan_editor.gd")

func finish() -> void:
	var t := Time.get_ticks_msec()
	frames()
	while ui.scan.state.get("busy", false) and Time.get_ticks_msec() - t < 30000:
		await process_frame
		frames()
	frames()

func run() -> void:
	var args := OS.get_cmdline_user_args()
	if args.size() == 2 and args[0] == "--shots":
		shots = args[1]
	create_timer(60.0).timeout.connect(func() -> void:
		print("FAIL: the test did not complete in 60 seconds")
		quit(1))
	await make()
	if shots != "":
		root.size = Vector2i(1280, 960)
		cam = Camera3D.new()
		cam.fov = 45
		cam.near = 0.03
		root.add_child(cam)
		cam.make_current()
	var dir := OS.get_cache_dir().path_join("occucad_scan_ui_%d" % OS.get_process_id())
	DirAccess.make_dir_recursive_absolute(dir)
	ui.files_dir = dir
	ui.action("scan_clean")
	check(ui._toast_bad and ui._toast.contains("Open a scan"), "a scan tool without a scan gives a message: " + ui._toast)
	var f := FileAccess.open(dir.path_join("plate.xyz"), FileAccess.WRITE)
	for i in 10000:
		f.store_line("%.3f %.3f %.3f" % [(i % 100) * 0.5 - 25.0, i / 100 * 0.5 - 25.0, 0.0])
	for i in 20:
		f.store_line("%.3f 40 60" % (i * 0.1))
	f.close()
	FileAccess.open(dir.path_join("wrong.ply"), FileAccess.WRITE).store_string("This is not a scan.")
	if not Scan.available():
		check(ui._files().is_empty(), "no scan in the list without the library")
		ui.open_scan(dir.path_join("plate.xyz"))
		check(not ui.scan.active and ui._toast_bad, "a message without the library: " + ui._toast)
	else:
		await scan_mode()
	for n in DirAccess.get_files_at(dir):
		DirAccess.remove_absolute(dir.path_join(n))
	DirAccess.remove_absolute(dir)
	print("%d checks, %d failures" % [count, fails])
	quit(1 if fails > 0 else 0)

func scan_mode() -> void:
	open_sketch()
	cad.exec({"cmd": "sketch.add", "kind": "rect", "points": [[-30, -20], [30, 20]]})
	ui.action("files")
	press_item(ui.table, "scan:plate.xyz")
	check(not ui.scan.active and ui._toast.contains("sketch"), "an open sketch stops the scan mode: " + ui._toast)
	ui.table.visible = false
	ui.action("finish_sketch")
	side()
	ui.action("pad")
	push("click")
	type("20")
	ui.view.finish()
	var body: Node3D = ui.part.bodies.values()[0]["node"]
	ui.action("files")
	press_item(ui.table, "scan:wrong.ply")
	await finish()
	check(not ui.scan.active and body.visible and is_equal_approx(ui.view.least, ui.view.SMALLEST), "a wrong file brings the part back: " + ui._toast)
	ui.action("files")
	press_item(ui.table, "scan:plate.xyz")
	check(ui.scan.active and not ui.table.visible and not body.visible, "a scan hides the part")
	await finish()
	ui.view.finish()
	frames()
	check(int(ui.scan.state["alive"]) == 10020, "all points are open")
	check(not ui.hand_panel.find("scan_clean").is_empty(), "the hand panel shows the scan tools")
	check(ui._phrases().get("save") == "scan_save" and ui._phrases().get("undo") == "undo" and not ui._phrases().has("pad"), "spoken words of the scan mode")
	await shot("scan_mode")
	ui._open_wheel(ui.main.grip.origin, true)
	frames()
	check(ui.wheel.visible, "the wheel of the scan mode")
	await shot("scan_wheel")
	push("high")
	ui.wheel.visible = false
	var undos: int = cad.log_.filter(func(c: Dictionary) -> bool: return c["cmd"] == "undo").size()
	ui.action("scan_groups")
	await finish()
	check(int(ui.scan.state["selected"]) == 20, "the bad points are selected: %d" % ui.scan.state["selected"])
	ui.voice_command("delete", "scan_delete", "", "")
	check(int(ui.scan.state["alive"]) == 10000, "a spoken command deletes the points")
	push("low", ui.left)
	check(int(ui.scan.state["alive"]) == 10020, "X brings the points back")
	push("high", ui.left)
	check(int(ui.scan.state["alive"]) == 10000, "Y deletes them again")
	check(cad.log_.filter(func(c: Dictionary) -> bool: return c["cmd"] == "undo").size() == undos, "undo of the scan does not change the part")
	ui.action("pad")
	check(ui._toast.contains("Close scan") and ui.part.tool == "select", "a part tool gives a message: " + ui._toast)
	push("click")
	check(ui.keypad.visible, "the thumbstick opens the size of the sphere")
	type("3")
	ui.action("true_size")
	ui.action("fit_view")
	ui.view.finish()
	ui.action("help")
	check(ui.help.visible, "help in the scan mode")
	push("high")
	check(not ui.help.visible and ui.scan.active, "B closes the help")
	# Rename and delete while the scan is open
	ui.action("files")
	press_item(ui.table, "scan_file:plate.xyz")
	press_item(ui.table, "srename")
	type("base")
	check(FileAccess.file_exists(ui.files_dir.path_join("base.xyz")) and not FileAccess.file_exists(ui.files_dir.path_join("plate.xyz")), "rename: " + ui._toast)
	check(ui.scan.file.ends_with("base.xyz"), "the open scan has the new name")
	press_item(ui.table, "scan_file:base.xyz")
	press_item(ui.table, "sdelete")
	check(FileAccess.file_exists(ui.files_dir.path_join("base.xyz")), "the app asks before it deletes a scan")
	press_item(ui.table, "answer:0")
	check(FileAccess.file_exists(ui.files_dir.path_join("base.xyz")), "Do not delete")
	press_item(ui.table, "scan_file:base.xyz")
	press_item(ui.table, "sdelete")
	press_item(ui.table, "answer:1")
	check(not FileAccess.file_exists(ui.files_dir.path_join("base.xyz")) and ui.scan.active, "delete: " + ui._toast)
	check(int(ui.scan.state["alive"]) == 10000, "the points of the open scan stay")
	ui.table.visible = false
	ui.action("scan_close")
	check(ui.scan.active, "the first Close scan gives a message about the changes")
	ui.action("scan_close")
	frames()
	check(not ui.scan.active and body.visible, "the part comes back")
	ui.view.finish()
	check(ui.view.zoom >= ui.view.SMALLEST and is_equal_approx(ui.view.least, ui.view.SMALLEST), "the normal zoom comes back")
	aim3(Vector3(0, 0, 20))
	check(ui.part.hover != null, "the part tools operate again")
