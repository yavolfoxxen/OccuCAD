# SPDX-License-Identifier: LGPL-2.1-or-later
# The lesson opens the part before it again when files change their names or are deleted.
# Run: godot --headless --path app -s res://vr/test/run_lesson_files_test.gd
extends "run_tests.gd"

func _initialize() -> void:
	super()
	create_timer(60.0).timeout.connect(func() -> void:
		print("FAIL: the test did not complete in 60 seconds")
		quit(1))

func tests() -> Array[String]:
	return ["lesson_files"]

func begin(dirty: bool) -> String:
	cad.exec({"cmd": "new"})
	cad.exec({"cmd": "feature.add", "type": "box", "x": "10", "y": "20", "z": "30", "op": "new"})
	ui.sync()
	for f in DirAccess.get_files_at(ui.files_dir):
		DirAccess.remove_absolute(ui.files_dir.path_join(f))
	FileAccess.open(ui.part_files._path("gear.vrcad"), FileAccess.WRITE).store_string("saved")
	ui.part_files._file = "gear"
	ui.part_files._sure = true
	ui.part_files._dirty = dirty
	cad.log_.clear()
	ui.lesson.start()
	check(ui.lesson.on and ui.part_name() == "", "the lesson starts")
	var copy := str(last("save").get("path", ""))
	if copy != "":
		FileAccess.open(copy, FileAccess.WRITE).store_string("unsaved changes")   # The mock core writes no files.
	return copy

func t_lesson_files() -> void:
	ui.files_dir = OS.get_user_data_dir().path_join("lesson_files_%d" % OS.get_process_id())
	DirAccess.make_dir_recursive_absolute(ui.files_dir)

	# A part with changes: renaming its original file must not change the file that the lesson opens.
	var copy := begin(true)
	check(copy.ends_with("/before_lesson_1.vrcad"), "the part with changes has a copy")
	ui.part_files._rename_file("gear", "wheel")
	check(str(ui.lesson._before.get("path", "")) == copy, "renaming the original file keeps the path of the copy")
	cad.log_.clear()
	ui.lesson.stop(true)
	check(str(last("load").get("path", "")) == copy, "the lesson opens the copy with the unsaved changes")
	check(FileAccess.get_file_as_string(ui.part_files._path("wheel.vrcad")) == "saved", "the renamed original file stays")
	check(not FileAccess.file_exists(copy), "the copy is removed after the part is open")
	check(ui.part_name() == "wheel" and ui.part_files._dirty, "the restored part has the new name and its changes")
	ui.lesson.leave()

	# Deleting the original file must not lose the copy.
	copy = begin(true)
	ui.part_files._delete_file("gear")
	cad.log_.clear()
	ui.lesson.stop(true)
	check(str(last("load").get("path", "")) == copy, "after deleting the original file, the lesson opens the copy")
	check(not ui.lesson.on and ui.part_files._file == "" and ui.part_files._dirty, "the restored part has no file and has unsaved changes")
	check(not FileAccess.file_exists(copy), "the restored copy is removed")
	ui.lesson.leave()

	# Renaming the copy itself changes the file that the lesson opens.
	copy = begin(true)
	ui.part_files._rename_file("before_lesson_1", "backup")
	ui.part_files._rename_file("gear", "before_lesson_1")
	cad.log_.clear()
	ui.lesson.stop(true)
	check(str(last("load").get("path", "")) == ui.part_files._path("backup.vrcad"), "the lesson opens the renamed copy")
	check(not FileAccess.file_exists(ui.part_files._path("backup.vrcad")), "the renamed copy is removed")
	check(FileAccess.get_file_as_string(ui.part_files._path("before_lesson_1.vrcad")) == "saved", "the original file stays when it gets the old name of the copy")
	check(ui.part_name() == "before_lesson_1" and ui.part_files._dirty, "the restored part has the name of its original file")
	ui.lesson.leave()

	# A saved part without changes uses its original file.
	begin(false)
	ui.part_files._rename_file("gear", "wheel")
	cad.log_.clear()
	ui.lesson.stop(true)
	check(str(last("load").get("path", "")) == ui.part_files._path("wheel.vrcad"), "a saved part opens from its renamed file")
	check(FileAccess.file_exists(ui.part_files._path("wheel.vrcad")) and ui.part_name() == "wheel" and not ui.part_files._dirty, "the saved part stays saved under the new name")
	ui.lesson.leave()

	begin(false)
	ui.part_files._delete_file("gear")
	check(ui.lesson._before.is_empty(), "a deleted saved part cannot be opened again")
	ui.lesson.leave()

	for f in DirAccess.get_files_at(ui.files_dir):
		DirAccess.remove_absolute(ui.files_dir.path_join(f))
	DirAccess.remove_absolute(ui.files_dir)
