# SPDX-License-Identifier: LGPL-2.1-or-later
## Starts the full app and examines the modules. Run: godot --headless --path app -s res://tests/start_test.gd
extends SceneTree


func _initialize() -> void:
	change_scene_to_file("res://main.tscn")
	await create_timer(1.0).timeout
	var ok := false
	for i in 60:   # A PC with much other work needs more time to load the voice files.
		var voice := root.get_node_or_null("Main/Voice")
		ok = root.has_node("Main/Cad") and voice != null and voice.is_available()
		if ok:
			break
		await create_timer(1.0).timeout
	var main := root.get_node("Main")
	main.note("Test line")
	ok = ok and FileAccess.get_file_as_string("user://log.txt").contains("Test line")
	ok = ok and test_log(main)
	print("start_test: ", "OK" if ok else "failure")
	quit(0 if ok else 1)


## The log has commands and errors, but no private text.
func test_log(main: Node) -> bool:
	var log_: RefCounted = main._log
	var path := "user://log_test_%d.txt" % OS.get_process_id()
	log_.open(path)
	log_._last.clear()   # At the start, the app possibly opened the last part, and the log does not repeat this command for 1 second.
	for i in 30:
		main.cad.exec({"cmd": "sketch.add"})
		push_warning("A test warning for \"Secret part\" in /storage/emulated/0/My Secret parts/a Secret file.vrcad")
	main.cad.exec({"cmd": "load", "path": "/storage/Secret/none.vrcad"})
	var t := FileAccess.get_file_as_string(path)
	var last: String = log_.stopped_by()
	log_.pause(true)
	main.cad.exec({"cmd": "sketch.add"})
	var ends: bool = log_.stopped_by() == ""
	log_.pause(false)
	var good := last == "load" and ends and t.count("Command: sketch.add") == 1 and t.count("Command error: sketch.add: ") == 1 and t.contains("Command: load") and not t.contains("Secret")
	good = good and t.count("A test warning") == 2 and t.contains("WARNING, 10 times: A test warning") and t.contains("start_test.gd")
	var line := "x".repeat(1000)
	for i in 520:
		main.note(line)
	var old := path.replace(".txt", ".old.txt")
	good = good and FileAccess.file_exists(old) and FileAccess.get_file_as_bytes(path).size() < 60000
	log_.open("user://log.txt")
	if not good:
		print(t)
	DirAccess.remove_absolute(path)
	DirAccess.remove_absolute(old)
	return good
