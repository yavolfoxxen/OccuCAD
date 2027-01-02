# SPDX-License-Identifier: LGPL-2.1-or-later
## Starts the app and examines the values in the log: the time of the start, a long stop and the memory. No headset and no voice is necessary.
## Run: godot --headless --path app -s res://tests/start_time_test.gd
extends SceneTree

const StartView := preload("res://start_view.gd")

var _bad := 0

func check(ok: bool, what: String) -> void:
	if not ok:
		_bad += 1
		print("FAIL ", what)

func _initialize() -> void:
	change_scene_to_file("res://main.tscn")
	await process_frame
	await process_frame
	var main := root.get_node("Main")
	check(main._vr == null and main.get_children().any(func(n: Node) -> bool: return n.get_script() == StartView), "a text shows while the interface loads")
	for i in 2000:
		if main._steps.size() > 6:
			break
		await create_timer(0.01).timeout
	check(main._vr != null and not main.get_children().any(func(n: Node) -> bool: return n.get_script() == StartView), "the interface replaces the text")
	check(main._steps.size() == 7, "seven steps: %s" % [main._steps])
	check(main.memory() > 20, "the memory: %d MB" % main.memory())
	check(main._vr.shown().begins_with("part"), "what the log shows at a stop: " + main._vr.shown())
	OS.delay_msec(700)
	await process_frame
	await process_frame
	check(main._longest >= 0.7, "a long stop: %f s" % main._longest)
	print("start_time_test: %d failures. %s" % [_bad, ", ".join(main._steps)])
	quit(1 if _bad else 0)
