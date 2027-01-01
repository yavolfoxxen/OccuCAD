# SPDX-License-Identifier: LGPL-2.1-or-later
## The app keeps each part that did not open at the start and copies it to the Files panel later.
## Run: godot --headless --path app -s res://tests/recover_parts_test.gd
extends SceneTree

const Main := preload("res://main.gd")
const PartFiles := preload("res://vr/part_files.gd")

class TestMain extends Main:
	func _ready() -> void:
		set_process(false)
	func _exit_tree() -> void:
		pass

class View extends Node3D:
	const FILE_TYPES := ["vrcad"]
	var files_dir := ""
	var messages := []
	var files: RefCounted = PartFiles.new()
	func recover(path: String, reason: String, show := true) -> void:
		if show:
			files.recover(path, reason)
		else:
			files.call("recover", path, reason, false)
	func restored(name_: String, path: String) -> void:
		files.restored(name_, path)
	func message(title: String, text: String, _buttons: Array) -> void:
		messages.append([title, text])
	func _show_table(_name: String, _on: bool) -> void:
		pass

var fails := 0
var folder := "user://recover_parts_test"
var kept := {}

func check(ok: bool, text: String) -> void:
	if not ok:
		fails += 1
		printerr("FAIL ", text)

func write(path: String, text: String) -> void:
	var f := FileAccess.open(path, FileAccess.WRITE)
	f.store_string(text)
	f.close()

func read(path: String) -> String:
	return FileAccess.get_file_as_string(path) if FileAccess.file_exists(path) else "<none>"

func remove(path: String) -> void:
	if FileAccess.file_exists(path) or DirAccess.dir_exists_absolute(path):
		DirAccess.remove_absolute(path)

func clear_recovery() -> void:
	for f in DirAccess.get_files_at("user://"):
		if f.begins_with("autosave.vrcad.damaged") or f.begins_with("autosave.vrcad.stopped"):
			remove("user://" + f)

func clear_parts() -> void:
	if DirAccess.dir_exists_absolute(folder):
		for f in DirAccess.get_files_at(folder):
			remove(folder.path_join(f))

func parts() -> Array:
	var out := []
	if DirAccess.dir_exists_absolute(folder):
		for f in DirAccess.get_files_at(folder):
			out.append(read(folder.path_join(f)))
	out.sort()
	return out

func pending() -> Array:
	var out := []
	for f in DirAccess.get_files_at("user://"):
		if f.begins_with("autosave.vrcad.damaged") or f.begins_with("autosave.vrcad.stopped"):
			out.append(read("user://" + f))
	out.sort()
	return out

func _initialize() -> void:
	run.call_deferred()

func run() -> void:
	if FileAccess.file_exists(folder) or DirAccess.dir_exists_absolute(folder):
		printerr("FAIL The folder of the test exists")
		quit(1)
		return
	for f in DirAccess.get_files_at("user://"):
		if f.begins_with("autosave.vrcad") or f == "autosave.name" or f == "restore.mark":
			kept["user://" + f] = FileAccess.get_file_as_bytes("user://" + f)
	remove(Main.AUTOSAVE)
	remove(Main.AUTOSAVE_NAME)
	remove(Main.RESTORE_MARK)
	clear_recovery()

	var m: Node = load("res://main.tscn").instantiate()
	m.set_script(TestMain)
	root.add_child(m)
	var v := View.new()
	v.files.ui = v
	m.add_child(v)

	for suffix: String in [".damaged", ".stopped"]:
		clear_recovery()
		clear_parts()
		remove(folder)
		remove(Main.RESTORE_MARK)
		remove(Main.AUTOSAVE_NAME)
		for n in [1, 2]:
			m._lost = []
			write(Main.AUTOSAVE, "damaged part %d" % n)
			if suffix == ".stopped":
				write(Main.RESTORE_MARK, "")
			m._restore()
		# The app stopped before the interface copied the files.
		check(pending() == ["damaged part 1", "damaged part 2"], "the app keeps both parts: %s %s" % [suffix, pending()])

		# A file in the place of the folder prevents the copy.
		write(folder, "not a folder")
		v.files_dir = folder
		v.messages.clear()
		if m.has_method("_show_restored"):
			m.call("_show_restored", v)
		else:
			v.recover(m._lost[0], m._lost[1])
		check(pending() == ["damaged part 1", "damaged part 2"], "a failed copy keeps both parts: %s %s" % [suffix, pending()])
		check(v.messages.size() == 1, "one message for the user")
		remove(folder)

		# The next start loads a different part. It also copies the earlier parts.
		DirAccess.make_dir_recursive_absolute(folder)
		check(m.cad.exec({"cmd": "new"}).ok, "new part")
		check(m.cad.exec({"cmd": "save", "path": ProjectSettings.globalize_path(Main.AUTOSAVE)}).ok, "save another part")
		write(Main.AUTOSAVE_NAME, "current")
		DirAccess.copy_absolute(Main.AUTOSAVE, folder.path_join("current.vrcad"))
		var current := read(Main.AUTOSAVE)
		m._lost = []
		m._restore()
		remove(Main.RESTORE_MARK)   # The solids are ready.
		v.messages.clear()
		if m.has_method("_show_restored"):
			m.call("_show_restored", v)
		var expected := ["damaged part 1", "damaged part 2", current]
		expected.sort()
		check(parts() == expected, "the next start copies the earlier parts: %s" % [parts()])
		check(pending().is_empty(), "no files stay for another copy")
		check(read(Main.AUTOSAVE) == current, "the current part stays")
		check(v.files.part_name() == "current", "the current part keeps its name")
		check(v.messages.size() == 1, "one message for the earlier parts")

		m._lost = []
		m._restore()
		remove(Main.RESTORE_MARK)   # The solids are ready.
		v.messages.clear()
		if m.has_method("_show_restored"):
			m.call("_show_restored", v)
		check(parts() == expected and v.messages.is_empty(), "a later start does not copy the parts again")

	v.files.ui = null
	m.free()
	clear_recovery()
	remove(Main.AUTOSAVE)
	remove(Main.AUTOSAVE_NAME)
	remove(Main.RESTORE_MARK)
	for f: String in kept:
		var out := FileAccess.open(f, FileAccess.WRITE)
		out.store_buffer(kept[f])
		out.close()
	if DirAccess.dir_exists_absolute(folder):
		clear_parts()
		DirAccess.remove_absolute(folder)
	remove(folder)
	print("recover_parts_test: ", "OK" if fails == 0 else "%d failures" % fails)
	quit(0 if fails == 0 else 1)
