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
	print("start_test: ", "OK" if ok else "failure")
	quit(0 if ok else 1)
