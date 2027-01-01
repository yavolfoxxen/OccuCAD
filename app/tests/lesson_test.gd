# SPDX-License-Identifier: LGPL-2.1-or-later
## Starts the app, and goes through each lesson with its functions: the commands of the tools, and "Skip". No hands, no headset.
## Run: godot --headless --path app -s res://tests/lesson_test.gd
extends SceneTree

var ui: Node3D
var _bad := 0

func check(ok: bool, what: String) -> void:
	if not ok:
		_bad += 1
		print("FAIL ", what)

func _initialize() -> void:
	create_timer(170.0).timeout.connect(func() -> void:
		print("FAIL the test did not end")
		quit(1))
	change_scene_to_file("res://main.tscn")
	while not root.has_node("Main") or root.get_node("Main")._vr == null:   # The time limit above stops a start without an end.
		await process_frame
	ui = root.get_node("Main")._vr
	for i in 20:
		await process_frame
	await run()
	print("lesson_test: %d failures" % _bad)
	quit(1 if _bad else 0)

## Waits for the solids, the scan and the clay.
func rest() -> void:
	for i in 900:
		await process_frame
		var s: Dictionary = ui.scan.state if ui.scan.active else {}
		var c: Dictionary = ui.clay.state if ui.clay.active else {}
		if i > 8 and ui.cad.calculating() == 0 and not s.get("busy", false) and not c.get("busy", false):
			for k in 3:   # The lesson reads the result.
				await process_frame
			return
	check(false, "the app calculates too long")

func step(n: int, words: String) -> void:
	await rest()
	var l: Object = ui.lesson
	check(l.step == n and words.to_lower() in l._text.to_lower(), "%s, expected step %d with '%s': step %d, '%s'" % [l.id, n, words, l.step, l._text])

## A voice module that can only tell that it is ready
class Speech extends Node:
	func is_available() -> bool:
		return true
	func set_commands(_l: Variant) -> void:
		pass

## The lesson tells that the user can say the sizes, but only if the voice operates.
func speech() -> void:
	var was: Node = ui.voice
	ui.sketch._place({"p": Vector2.ZERO, "ref": null, "kind": 0})
	ui.voice = null
	ui.lesson.update()
	check("thumbstick" in ui.lesson._text, "without voice: " + ui.lesson._text)
	ui.voice = Speech.new()
	ui.lesson.update()
	check("say \"forty by thirty\"" in ui.lesson._text, "with voice: " + ui.lesson._text)
	check(ui.hand_panel._wrap(ui.lesson._text, 540.0, 30).size() <= 4, "the text fits on the panel of the lesson")
	ui.voice.free()
	ui.voice = was
	ui.sketch.placed.clear()

func panels() -> void:
	ui._show_table("history")
	ui._open_help()
	check(ui.help.visible and ui.help._priority > ui.table._priority, "the help shows in front of a table")
	ui._show_table("history", false)
	check(ui.help.visible, "new data in the table does not close the help")
	ui._show_table("history")
	check(ui.table.visible and not ui.help.visible, "a new table closes the help")
	ui.table.visible = false

func run() -> void:
	panels()
	# The first lesson with the commands of its tools
	ui.start_lesson("part")
	await step(1, "New sketch")
	ui.action("new_sketch")
	await step(2, "three planes")
	ui.part.cancel()
	ui.exec({"cmd": "sketch.begin", "plane": "XY"})
	await step(3, "Corner box")
	ui.action("rect")
	await step(3, "first corner")
	speech()
	ui.exec({"cmd": "sketch.add", "kind": "rect", "points": [[0, 0], [40, 30]]})
	await step(4, "Push \"Pad\"")
	check("pad" in ui.sketch.suggestions() and "finish_sketch" in ui.sketch.suggestions() and not "pocket" in ui.sketch.suggestions(), "the panel of the sketch: %s" % [ui.sketch.suggestions()])
	ui.off.rest = true
	ui.lesson.update()
	check("Lift the thumb" in ui.lesson._text, "the hand panel is hidden: " + ui.lesson._text)
	ui.off.rest = false
	ui.action("pad")
	check(ui.active == 0 and ui.part.tool == "pad" and ui.part.want() == "pull", "Pad closes the sketch and starts: %s %s" % [ui.part.tool, ui.part.want()])
	await step(5, "length")
	ui.part._pull_done("8")
	await step(6, "hole")
	ui.action("hole")
	await step(7, "top face")
	ui.part.cancel()
	ui.lesson.skip()
	await step(10, "complete")
	ui.action("new_sketch")
	await step(10, "complete")
	ui.part.cancel()
	ui.exec({"cmd": "undo"})
	await step(10, "complete")
	# The hole with a sketch. A point and then "Hole"
	ui.start_lesson("part")
	ui.lesson.update()
	ui.lesson.skip()
	await step(6, "hole")
	check(absf(ui.part.bounds().get_volume() - 16000.0) < 1.0, "the plate: %s" % ui.part.bounds())
	ui.exec({"cmd": "sketch.begin", "plane": "XY", "offset": "10"})
	await step(7, "Point")
	ui.exec({"cmd": "sketch.add", "kind": "point", "points": [[5, 5]]})
	await step(7, "Push \"Hole\"")
	check("hole" in ui.sketch.suggestions(), "the panel has Hole")
	ui.spoken.voice_command("hole five", "hole", "", "5")
	check(ui.active == 0 and ui.part.tool == "hole", "a spoken tool closes the sketch")
	ui.part.cancel()
	# An empty sketch stays open.
	ui.exec({"cmd": "sketch.begin", "plane": "XY"})
	ui.action("pad")
	check(ui.active != 0, "Pad without a shape does not close the sketch")
	# Each lesson with "Skip" only
	for id: String in ["part", "holes", "print", "scan", "sculpture"]:
		if id == "scan" and not ClassDB.class_exists("VrCloud"):
			continue
		ui.start_lesson(id)
		var seen := []
		var most: int = ui.lesson.count()
		for i in most + 4:
			await rest()
			if ui.lesson.step > most:
				break
			seen.append(ui.lesson.step)
			ui.lesson.skip()
		await rest()
		check(ui.lesson.step == most + 1 and ui.lesson.id == id, "%s with Skip: steps %s, then %d '%s'" % [id, seen, ui.lesson.step, ui.lesson._text])
		var bad: Array = ui.state["features"].filter(func(f: Dictionary) -> bool: return str(f.get("error", "")) != "")
		check(bad.is_empty(), "%s: no feature has an error: %s" % [id, bad])
		print(id, " ", seen, " ", ui.state["features"].map(func(f: Dictionary) -> String: return f["type"]))
	ui.lesson.stop(true)
	check(not ui.lesson.on, "Stop")
