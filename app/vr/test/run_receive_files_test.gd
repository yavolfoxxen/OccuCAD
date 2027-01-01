# SPDX-License-Identifier: LGPL-2.1-or-later
# A file that comes from the file selector does not replace a file of the app.
# Run: godot --headless --path app -s res://vr/test/run_receive_files_test.gd
extends "run_tests.gd"

func _initialize() -> void:
	super()
	create_timer(60.0).timeout.connect(func() -> void:
		print("FAIL: the test did not complete in 60 seconds")
		quit(1))

func tests() -> Array[String]:
	return ["receive_files"]

func write(path: String, text: String) -> void:
	var f := FileAccess.open(path, FileAccess.WRITE)
	f.store_string(text)
	f.close()

func t_receive_files() -> void:
	var base := OS.get_user_data_dir().path_join("receive_files_%d" % OS.get_process_id())
	var old: String = ui.files_dir
	ui.files_dir = base.path_join("files")
	var down := base.path_join("download")
	DirAccess.make_dir_recursive_absolute(ui.files_dir)
	DirAccess.make_dir_recursive_absolute(down)
	ui.scan.extensions = PackedStringArray(["ply", "xyz", "las", "laz", "txt"])

	for ext: String in ["vrcad", "las", "laz", "xyz", "txt", "LAS"]:
		var e := ext.to_lower()
		var name := "sample_" + ("upper" if ext == "LAS" else ext)
		var first := "%s.%s" % [name, e.to_upper()]
		var second := "%s_1.%s" % [name, e]
		var third := "%s_2.%s" % [name, e]
		write(ui.part_files._path(first), "first")
		write(ui.part_files._path(second), "second")
		var source := down.path_join("%s.%s" % [name, ext])
		write(source, "new file")
		ui.exchange._receive_file(source)
		for i in 200:
			if not ui.transfer.busy:
				break
			await create_timer(0.01).timeout
		check(not ui.transfer.busy, "the copy of %s has an end" % ext)
		check(FileAccess.get_file_as_string(ui.part_files._path(first)) == "first", "the first %s file stays" % ext)
		check(FileAccess.get_file_as_string(ui.part_files._path(second)) == "second", "the second %s file stays" % ext)
		check(FileAccess.get_file_as_string(ui.part_files._path(third)) == "new file", "the new %s file gets a free name" % ext)

		var unique := down.path_join("%s_unique.%s" % [name, ext])
		write(unique, "unique")
		ui.exchange._receive_file(unique)
		for i in 200:
			if not ui.transfer.busy:
				break
			await create_timer(0.01).timeout
		check(FileAccess.get_file_as_string(ui.part_files._path("%s_unique.%s" % [name, e])) == "unique", "a %s file with a free name keeps that name" % ext)

	write(ui.part_files._path("before_lesson_1.vrcad"), "saved")
	check(ui.part_files._free_name("before_lesson") == "before_lesson_2", "the other free names stay the same")
	for d: String in [ui.files_dir, down]:
		for f in DirAccess.get_files_at(d):
			DirAccess.remove_absolute(d.path_join(f))
		DirAccess.remove_absolute(d)
	DirAccess.remove_absolute(base)
	ui.files_dir = old
