# SPDX-License-Identifier: LGPL-2.1-or-later
## The app tries the automatic save again after an error, without a change of the part.
## Run: godot --headless --path app -s res://tests/autosave_retry_test.gd
extends SceneTree

const Main := preload("res://main.gd")

# The test does not start the VR interface.
class TestMain extends Main:
	func _ready() -> void:
		set_process(false)

	func _exit_tree() -> void:
		pass

class FrameTimes extends RefCounted:
	var on := false
	var text := ""

class Mode extends RefCounted:
	var active := false

class View extends Node3D:
	var importing := 0
	var said := []
	var clay := Mode.new()
	var mesh := Mode.new()
	var scan := Mode.new()
	var frame_times: Object = FrameTimes.new()
	var name_ := "Test"
	func part_name() -> String:
		return name_
	func shown() -> String:   # main.gd asks for it after a long stop of the picture.
		return ""
	func toast(t: String, _bad: bool = false) -> void:
		said.append(t)

var fails := 0
var file := ""
var kept := {}

func check(ok: bool, text: String) -> void:
	if not ok:
		fails += 1
		printerr("FAIL ", text)

func _initialize() -> void:
	run.call_deferred()

func saved() -> String:
	if not FileAccess.file_exists(Main.AUTOSAVE):
		return ""
	var d: Variant = JSON.parse_string(FileAccess.get_file_as_string(Main.AUTOSAVE))
	if not d is Dictionary:
		return ""
	return str(JSON.stringify(d))

func finish(m: Node) -> void:
	for i in 500:
		if not m._save_check:
			return
		OS.delay_msec(5)
		m._save_check_time = 0.000001
		m._process(0.000001)
	check(false, "The save ends")

func run() -> void:
	file = ProjectSettings.globalize_path(Main.AUTOSAVE)
	var block := file + ".tmp"
	if DirAccess.dir_exists_absolute(block) or FileAccess.file_exists(block):
		printerr("FAIL The temporary file of the automatic save exists")
		quit(1)
		return
	for f: String in [Main.AUTOSAVE, Main.AUTOSAVE_NAME]:
		kept[f] = FileAccess.get_file_as_bytes(f) if FileAccess.file_exists(f) else null
	var m: Node = load("res://main.tscn").instantiate()
	m.set_script(TestMain)
	root.add_child(m)
	var view := View.new()
	m.add_child(view)
	m._vr = view
	for background in [false, true]:
		check(m.cad.exec({"cmd": "new"}).ok, "new part")
		check(m.cad.exec({"cmd": "var.set", "name": "n", "expr": "1"}).ok, "first value")
		m._autosave(false)
		var before := saved()
		check(before != "", "the first part is saved")
		check(m.cad.exec({"cmd": "var.set", "name": "n", "expr": "2"}).ok, "second value")
		view.said.clear()
		DirAccess.make_dir_absolute(block)
		m._autosave(background)
		finish(m)
		check(saved() == before, "an error keeps the old file")
		check(m._save_timer > 0.0, "the app plans to save again, background %s" % background)
		check(view.said.size() == 1, "the user sees one message")
		# A second error makes the next time longer, without a second message.
		var first: float = m._save_timer
		advance(m, first + 0.01)
		finish(m)
		check(m._save_timer > first, "the app waits longer after a second error")
		check(view.said.size() == 1, "the user sees no second message")
		DirAccess.remove_absolute(block)
		# During an import, the old file stays.
		view.importing = 1
		advance(m, m._save_timer + 0.01)
		check(saved() == before and m._save_timer > 0.0, "the app does not save during an import")
		view.importing = 0
		advance(m, m._save_timer + 0.01)
		finish(m)
		check(saved() != before and m._save_timer <= 0.0 and m._save_retry == 0.0, "the next try saves the current part, background %s" % background)
		var other: Object = ClassDB.instantiate("VrCad")
		check(other.call("exec", {"cmd": "load", "path": file}).ok, "the saved part opens")
		var vars_: Array = other.call("get_state").get("variables", [])
		check(vars_.size() == 1 and str(vars_[0]["expr"]) == "2", "the saved part has the new value: %s" % [vars_])
		other.free()

	# The part changes each second. The app must also save then.
	var old := saved()
	var at := 0
	for i in 40:
		check(m.cad.exec({"cmd": "var.set", "name": "n", "expr": str(10 + i)}).ok, "a change")
		m._changed = true
		m._on_model_changed({})
		advance(m, 1.0)
		finish(m)
		if saved() != old:
			at = i + 1
			break
	check(at == 30, "the app saves during continuous changes: after %d s" % at)
	m._save_timer = 0.0

	# A pause saves the part immediately after an error.
	check(m.cad.exec({"cmd": "var.set", "name": "n", "expr": "3"}).ok, "third value")
	var previous := saved()
	DirAccess.make_dir_absolute(block)
	m._autosave(true)
	finish(m)
	DirAccess.remove_absolute(block)
	m._notification(Node.NOTIFICATION_APPLICATION_PAUSED)
	check(saved() != previous and m._save_timer <= 0.0, "a pause saves the part after an error")
	m._notification(Node.NOTIFICATION_APPLICATION_RESUMED)

	# The user opens a different part. If the app stops before the next save, the old file must not have the new name.
	m._autosave(false)
	check(FileAccess.get_file_as_string(Main.AUTOSAVE_NAME) == "Test", "the name after a save")
	previous = saved()
	check(m.cad.exec({"cmd": "feature.add", "type": "box", "op": "new", "x": "10", "y": "10", "z": "10"}).ok, "a different part")
	view.name_ = "Other"
	m._name_changed()
	check(saved() == previous and FileAccess.get_file_as_string(Main.AUTOSAVE_NAME) == "Test" or FileAccess.get_file_as_string(Main.AUTOSAVE_NAME) in ["", "Other"] and m._save_check, "the file and the name agree")
	DirAccess.make_dir_absolute(block)
	m._autosave(true)
	finish(m)
	var label := FileAccess.get_file_as_string(Main.AUTOSAVE_NAME)   # If the calculation was quick, the save before the error wrote the new part.
	check(label == "" or (saved() != previous and label == "Other"), "after an error, the old file has no name")
	DirAccess.remove_absolute(block)
	m._autosave(true)
	finish(m)
	check(saved() != previous and FileAccess.get_file_as_string(Main.AUTOSAVE_NAME) == "Other", "the new file has the new name")

	m.free()
	for f: String in kept:
		if kept[f] == null:
			DirAccess.remove_absolute(f)
		else:
			var out := FileAccess.open(f, FileAccess.WRITE)
			out.store_buffer(kept[f])
			out.close()
	print("autosave_retry_test: ", "OK" if fails == 0 else "%d failures" % fails)
	quit(0 if fails == 0 else 1)

func advance(m: Node, time: float) -> void:
	m._process(time)
