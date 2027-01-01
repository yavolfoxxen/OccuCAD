# SPDX-License-Identifier: LGPL-2.1-or-later
# The lesson keeps a part that has only a scan, and warns before another part replaces its changes.
extends "run_tests.gd"

func _initialize() -> void:
	super()
	create_timer(60.0).timeout.connect(func() -> void:
		print("FAIL: the test did not complete in 60 seconds")
		quit(1))

func tests() -> Array[String]:
	return ["lesson_scan"]

func t_lesson_scan() -> void:
	ui.files_dir = OS.get_user_data_dir().path_join("lesson_scan_%d" % OS.get_process_id())
	DirAccess.make_dir_recursive_absolute(ui.files_dir)

	for saved in [false, true]:
		ui.lesson.leave()
		cad.exec({"cmd": "new"})
		ui.exec({"cmd": "scan.set", "file": "rocks.ply", "unit": "mm"})
		ui.sync()
		ui.part_files._file = "rocks_part" if saved else ""
		ui.part_files._sure = true
		ui.part_files._dirty = not saved
		cad.log_.clear()
		ui.start_lesson("part")
		check(ui.lesson.on, "the lesson starts")
		var copy := str(last("save").get("path", ""))
		if saved:
			check(copy == "", "a saved part does not need a copy")
		else:
			check(copy != "", "the lesson saves the unsaved scan link")
		cad.log_.clear()
		ui.lesson.stop(true)
		var expected: String = ui.part_files._path("rocks_part.vrcad") if saved else copy
		check(expected != "" and str(last("load").get("path", "")) == expected, "the lesson opens the previous part with the scan")
		check(ui.part_files._file == ("rocks_part" if saved else "") and ui.part_files._dirty == (not saved), "the previous part keeps its name and change status")
		ui.lesson.leave()

	cad.exec({"cmd": "new"})
	ui.exec({"cmd": "scan.set", "file": "rocks.ply", "unit": "mm"})
	ui.sync()
	ui.part_files._file = "rocks_part"
	ui.part_files._sure = true
	ui.part_files._dirty = true
	var proceeded := [false]
	ui.part_files._ask_changes(func() -> void: proceeded[0] = true)
	check(not proceeded[0], "the app asks before it removes an unsaved scan link")

	# An empty part still needs no copy and no question.
	cad.exec({"cmd": "new"})
	ui.sync()
	ui.part_files._file = ""
	ui.part_files._dirty = true
	proceeded = [false]
	ui.part_files._ask_changes(func() -> void: proceeded[0] = true)
	check(proceeded[0], "an empty part needs no question")
	cad.log_.clear()
	ui.lesson.start()
	check(ui.lesson.on and last("save").is_empty() and ui.lesson._before.is_empty(), "an empty part starts the lesson without a copy")
	ui.lesson.leave()
	ui.lesson.stop(true)

	for f in DirAccess.get_files_at(ui.files_dir):
		DirAccess.remove_absolute(ui.files_dir.path_join(f))
	DirAccess.remove_absolute(ui.files_dir)
