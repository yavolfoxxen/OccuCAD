# SPDX-License-Identifier: LGPL-2.1-or-later
## Saves a part with a large sculpture with direct calls. The file must be correct, and an error must not lose the changes. Also Undo and Redo without a step.
## Run: godot --headless --path app -s res://tests/slow_save_test.gd
extends SceneTree

var _bad := 0

func check(ok: bool, what: String) -> void:
	if not ok:
		_bad += 1
		print("FAIL ", what)

func _initialize() -> void:
	run.call_deferred()

func run() -> void:
	var v: Node3D = load("res://vr/vr_root.tscn").instantiate()
	var cad: Node = ClassDB.instantiate("VrCad")
	root.add_child(cad)
	v.files_dir = "user://slow_save_test"
	DirAccess.make_dir_recursive_absolute(v.files_dir)
	for f in DirAccess.get_files_at(v.files_dir):
		DirAccess.remove_absolute(v.files_dir.path_join(f))
	root.add_child(v)
	v.set_process(false)
	v.setup(cad)
	var files: RefCounted = v.part_files
	# A small part: the file is complete immediately.
	v.exec({"cmd": "feature.add", "type": "box", "x": "20", "y": "30", "z": "10"})
	files._save_as("small")
	check(not files.slow.busy() and files._file == "small" and not files._dirty, "a small part needs no other thread")
	# A large part
	var data := PackedByteArray()
	data.resize(15000000)
	for i in range(0, data.size(), 5):
		data[i] = i * 31 % 251
	check(v.exec({"cmd": "sculpture.set", "data": Marshalls.raw_to_base64(data), "name": "s"}).get("ok", false), "the sculpture")
	check(files.slow.needed() and files._dirty, "the part is large")
	var t := Time.get_ticks_usec()
	v.exec({"cmd": "save", "path": files._path("direct.vrcad")})
	var direct := Time.get_ticks_usec() - t
	t = Time.get_ticks_usec()
	files._save_as("large")
	var later := Time.get_ticks_usec() - t
	check(files.slow.busy() and files._file == "small", "the other thread writes the file")
	v.exec({"cmd": "var.set", "name": "w", "expr": "5"})   # A change during the save
	for i in 2000:
		if not files.slow.busy():
			break
		files.slow.update()
		OS.delay_msec(2)
	check(files._file == "large" and files._dirty, "the name is new, and the change is not in the file")
	check(FileAccess.get_md5(files._path("large.vrcad")) == FileAccess.get_md5(files._path("direct.vrcad")), "the two files are equal")
	files._save_as("large")
	files.press("files", "")
	check(not files.slow.busy() and not files._dirty, "a button of the Files panel waits for the file")
	# The app cannot write the file.
	v.exec({"cmd": "var.set", "name": "w", "expr": "6"})
	files._save_as("no_folder/a")
	files.slow.finish()
	check(files._dirty and files._file == "large" and v._toast_bad, "an error keeps the changes: %s" % v._toast)
	# Undo and Redo
	v.action("redo")
	check(v._toast == "There is nothing to redo. X: undo", "redo without a step: " + v._toast)
	v.action("undo")
	check(v._has_step("redo"), "undo has one step")
	var text := "\n".join(v.hand_labels.off_lines())
	check(text.contains("Y: redo w = 6") and text.contains("X: undo w = 5"), "the texts of X and Y have the name of the step: " + text)
	print("slow_save_test: %d failures. A direct save stops the picture for %d ms, a save in the other thread for %d ms." % [_bad, direct / 1000, later / 1000])
	quit(1 if _bad else 0)
