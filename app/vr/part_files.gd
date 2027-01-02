# SPDX-License-Identifier: LGPL-2.1-or-later
# The files of the parts and the scans: open, save, rename, copy and delete, and the Files panel.
# It knows the name of the open part and its changes that are not saved. Undo can go back to the part before.
extends RefCounted

const U := preload("util.gd")
const Actions := preload("actions.gd")
const Picture := preload("picture.gd")
const PartVariants := preload("part_variants.gd")
const SlowSave := preload("slow_save.gd")

const BUTTONS := ["save", "save_as", "files", "file", "frename", "fcopy", "fdelete", "scan_file", "srename", "sdelete",
	"open", "clear"]

var ui: Node3D
var _file := ""            # Name of the current part, or "".
var _sure := true          # False: the part is possibly not the part with this name.
## Each "Open" and "New part": {before, after: signatures of the part, name, dirty: before the step, to, to_dirty: after the step}.
## Undo and Redo of such a step change the name of the part.
var _switches: Array[Dictionary] = []
var _lost_switch := false  # The list was too long, so the oldest step is not in it.
var _dirty := false        # The part has changes that are not in its file.
var _picture := Picture.new()
var slow := SlowSave.new()
var _variants := PartVariants.new()
var _pictures := {}        # Path -> [time of the file, texture]
var _shown_file := ""      # File in the table of one file.

## The Files panel: [title, rows, the buttons at the bottom]
func files_rows() -> Array:
	var rows: Array = []
	var foot: Array = []
	var title := ""
	title = "Files" if _file == "" else "Files: " + _file
	if _changed():
		title += " (changes not saved)"
	for f in _files():
		if f["type"] == "scan":
			rows.append([{"text": "Scan", "w": 0.09, "col": U.C_DIM}, {"id": "scan:" + f["name"], "text": f["name"], "w": 0.5},
				{"text": _date(f["time"]), "w": 0.26, "col": U.C_DIM}, {"id": "scan_file:" + f["name"], "text": "More", "w": 0.15, "align": 1}])
			continue
		rows.append([{"picture": f["path"], "w": 0.09}, {"id": "open:" + f["name"], "text": f["name"], "w": 0.5},
			{"text": _date(f["time"]), "w": 0.26, "col": U.C_DIM}, {"id": "file:" + f["name"], "text": "More", "w": 0.15, "align": 1}])
	if not ui.older.all().is_empty():
		rows.append([{"id": "older", "text": "Older and deleted files", "w": 1.0}])
	foot = [{"id": "save", "text": "Save", "w": 0.17, "bg": Color("20734a"), "align": 1}, {"id": "save_as", "text": "Save as", "w": 0.21, "align": 1}, {"id": "imports", "text": "Import", "w": 0.19, "align": 1},
		{"id": "exports", "text": "Export", "w": 0.19, "align": 1}, {"id": "clear", "text": "New part", "w": 0.24, "align": 1}]
	return [title, rows, foot]

## What the user can do with one part
func file_rows() -> Array:
	var rows: Array = []
	var foot: Array = []
	var title := ""
	title = _shown_file
	rows = [[{"id": "open:" + _shown_file, "text": "Open", "w": 1.0}], [{"id": "frename", "text": "Rename", "w": 1.0}],
		[{"id": "fcopy", "text": "Copy", "w": 1.0}], [{"id": "fdelete", "text": "Delete", "w": 1.0, "bg": Color("4a3340")}]]
	if ui.transfer.available():
		rows.insert(3, [{"id": "fsend", "text": "Copy to Download", "w": 1.0, "off": ui.transfer.busy}])
	rows.append_array(ui.older.rows_of(_shown_file))
	rows.append_array(_variants.rows(_path(_shown_file + ".vrcad"), ui.state.get("variables", [])))
	foot = [{"id": "files", "text": "Files", "w": 0.3, "align": 1}]
	return [title, rows, foot]

## What the user can do with one scan
func scan_file_rows() -> Array:
	var rows: Array = []
	var foot: Array = []
	var title := ""
	title = _shown_file
	rows = [[{"id": "scan:" + _shown_file, "text": "Open", "w": 1.0}], [{"id": "srename", "text": "Rename", "w": 1.0}],
		[{"id": "sdelete", "text": "Delete", "w": 1.0, "bg": Color("4a3340")}]]
	foot = [{"id": "files", "text": "Files", "w": 0.3, "align": 1}]
	return [title, rows, foot]

## The buttons of these tables. k: the first part of the id, a: the rest
func press(k: String, a: String) -> void:
	slow.finish()
	match k:
		"save":   # Also while a scan is open. The action is then for the scan.
			_save()
		"save_as":
			ask_save_as()
		"files":
			ui._show_table("files", false)
		"file":
			_shown_file = a
			ui._show_table("file", false)
		"frename":
			var from := _shown_file
			_ask_file_name("New name", from, from, func(n: String) -> void: _rename_file(from, n))
		"fcopy":
			var from := _shown_file
			_ask_file_name("Name of the copy", _next_name(from), "", func(n: String) -> void: _copy_file(from, n))
		"fdelete":
			var n := _shown_file
			ui.message("Delete the file", "The part \"%s\" goes to \"Older and deleted files\". You can get it back there. The app keeps the 3 newest versions of each part." % n,
				[["Do not delete", func() -> void: ui._show_table("files", false)], ["Delete", func() -> void: _delete_file(n), Color("7a2f3a")]])
		"scan_file":
			_shown_file = a
			ui._show_table("scan_file", false)
		"srename":
			_ask_scan_name(_shown_file, _shown_file.get_basename())
		"sdelete":
			var n := _shown_file
			ui.message("Delete the file", "The app deletes the scan \"%s\" from the headset. Undo cannot bring it back." % n,
				[["Do not delete", func() -> void: ui._show_table("files", false)], ["Delete", func() -> void: _delete_scan(n), Color("7a2f3a")]])
		"open", "clear" when not ui._leave_mode():
			pass
		"open":
			_ask_changes(func() -> void: _open_part(a))
		"clear":
			_ask_changes(_new_part)

## Name of the current part for the start scene. Gives "" if the name is not certain.
func part_name() -> String:
	return _file if _sure else ""

## The start scene calls this function after it opens the last part again.
## path is the automatic file. If the file of the part is different, the part has changes.
func restored(name_: String, path: String) -> void:
	_file = name_
	_dirty = name_ == "" or FileAccess.get_md5(path) != FileAccess.get_md5(ui.files_dir.path_join(name_ + ".vrcad"))

## The start scene calls this function if the last part did not open. It puts the file in the Files panel.
func recover(path: String, reason: String, show := true) -> void:
	DirAccess.make_dir_recursive_absolute(ui.files_dir)
	var n := _free_name("recovered")
	var text := reason
	if DirAccess.copy_absolute(path, _path(n + ".vrcad")) == OK:
		DirAccess.remove_absolute(path)
		text += " The file is not lost. Its name is \"%s\" in the Files panel. You can try to open it there, or copy it to a PC." % n
	else:
		# A copy that stopped can leave a part of the file. The original file stays for the next start.
		if FileAccess.file_exists(_path(n + ".vrcad")):
			DirAccess.remove_absolute(_path(n + ".vrcad"))
		text += " The app cannot copy the file to the Files panel. The free storage is possibly not sufficient."
	if show:
		ui.message("The last part did not open", text, [["Files", func() -> void: ui._show_table("files", false)], ["Continue", func() -> void: ui.table.visible = false]])

## The files that the panel shows: {name, path, type, time}. The newest file is first.
func _files() -> Array[Dictionary]:
	var out: Array[Dictionary] = []
	DirAccess.make_dir_recursive_absolute(ui.files_dir)
	ui.scan.setup()   # This gives the file types. It does nothing if the library is not in the app.
	for f in DirAccess.get_files_at(ui.files_dir):
		var p: String = ui.files_dir.path_join(f)
		if f.get_extension() == "vrcad":
			out.append({"name": f.get_basename(), "path": p, "type": "vrcad", "time": FileAccess.get_modified_time(p)})
		elif f.get_extension().to_lower() in ui.scan.extensions and not ui.exchange._is_mesh(p):
			out.append({"name": f, "path": p, "type": "scan", "time": FileAccess.get_modified_time(p)})
	out.sort_custom(func(a: Dictionary, b: Dictionary) -> bool:
		return a["name"].naturalnocasecmp_to(b["name"]) < 0 if a["time"] == b["time"] else a["time"] > b["time"])
	return out

static func _date(time: int) -> String:
	return Time.get_datetime_string_from_unix_time(time + int(Time.get_time_zone_from_system()["bias"]) * 60, true).left(16)

func _picture_path(n: String) -> String:
	return ui.files_dir.path_join("pictures").path_join(n + ".png")

## Texture for a file of the list, or null.
func _picture_of(path: String) -> Texture2D:
	var p := _picture_path(path.get_file().get_basename())
	if not FileAccess.file_exists(p):
		return null
	var t := FileAccess.get_modified_time(p)
	if not _pictures.has(p) or _pictures[p][0] != t:
		var i := Image.load_from_file(p)
		_pictures[p] = [t, ImageTexture.create_from_image(i) if i != null else null]
	return _pictures[p][1]

func _take_picture(n: String) -> void:
	var full: Array = ui.part.bodies.keys().filter(func(b: int) -> bool: return ui.part.bodies[b]["full"])
	var seen: Array = full.filter(func(b: int) -> bool: return ui.part.bodies[b]["solid"])
	if not seen.is_empty():
		full = seen
	var meshes: Array = full.map(func(b: int) -> Variant: return ui.part.bodies[b]["mesh"])
	var p := _picture_path(n)
	_picture.take(meshes, full.map(ui.part.color_of), p, func() -> void:
		_pictures.erase(p)
		if ui.table.visible and ui._table_kind in ["files", "imports", "parts"]:
			ui._show_table(ui._table_kind, false))

func _ask_file_name(title: String, start: String, own: String, done: Callable) -> void:
	ui.ask(title, start, func(n: String) -> void:
		if _in_use(n) and n.to_lower() != own.to_lower():
			_ask_file_name(title, n, own, done)
			ui.toast("The name %s is in use. Type a different name." % n, true)
		else:
			done.call(n), "", Callable(), true)

func _rename_file(from: String, to: String) -> void:
	if from == to:
		return
	if DirAccess.rename_absolute(_path(from + ".vrcad"), _path(to + ".vrcad")) != OK:
		ui.toast("The app cannot rename the file.", true)
		return
	if FileAccess.file_exists(_picture_path(from)):
		DirAccess.rename_absolute(_picture_path(from), _picture_path(to))
	ui.older.renamed(from, to)
	for s in _switches:
		for k: String in ["name", "to"]:
			if s[k] == from:
				s[k] = to
	ui.lesson.renamed(from, to)
	if _file == from:
		_file = to
		ui.part_saved.emit()
	ui.toast("The new name is %s." % to)
	ui._show_table("files", false)

func _copy_file(from: String, to: String) -> void:
	if DirAccess.copy_absolute(_path(from + ".vrcad"), _path(to + ".vrcad")) != OK:
		ui.toast("The app cannot copy the file.", true)
		return
	if FileAccess.file_exists(_picture_path(from)):
		DirAccess.copy_absolute(_picture_path(from), _picture_path(to))
	ui.toast("The copy is %s." % to)
	ui._show_table("files", false)

## The type of a scan file does not change, so the user types only the name.
func _ask_scan_name(from: String, start: String) -> void:
	# Files from a PC can have spaces and other characters. The number pad does not accept them.
	start = RegEx.create_from_string("[^A-Za-z0-9_]").sub(start, "_", true)
	if not start.is_valid_ascii_identifier():
		start = "scan_" + start
	ui.ask("New name", start, func(n: String) -> void:
		var to := n + "." + from.get_extension()
		if to == from:
			return
		for f in DirAccess.get_files_at(ui.files_dir):
			if f.to_lower() == to.to_lower() and f != from:
				_ask_scan_name(from, n)
				ui.toast("The name %s is in use. Type a different name." % to, true)
				return
		if DirAccess.rename_absolute(_path(from), _path(to)) != OK:
			ui.toast("The app cannot rename the file.", true)
			return
		ui.scan.file_moved(_path(from), _path(to))
		if ui.links._linked().get("file", "") == from:
			ui.exec(ui.links._linked().merged({"cmd": "scan.set", "file": to}, true))
		ui.toast("The new name is %s." % to)
		ui._show_table("files", false), "", Callable(), true)

func _delete_scan(n: String) -> void:
	if DirAccess.remove_absolute(_path(n)) != OK:
		ui.toast("The app cannot delete the file.", true)
		return
	ui.scan.file_moved(_path(n), "")
	ui.toast("The file is deleted.")
	ui._show_table("files", false)

func _delete_file(n: String) -> void:
	if not ui.older.remove(n):
		ui.toast("The app cannot delete the file.", true)
		return
	DirAccess.remove_absolute(_picture_path(n))
	for s in _switches:
		for k: String in ["name", "to"]:
			if s[k] == n:
				s[k] = ""
	ui.lesson.renamed(n, "")
	if _file == n:   # The part stays open, but it has no file.
		_file = ""
		_dirty = true
		ui.part_saved.emit()
	ui.toast("The file is deleted.")
	ui._show_table("files", false)

## A number that is the same for the same part. It does not use calculated values, because they can change by a very small quantity.
func _signature() -> int:
	var a: Array = []
	for f: Dictionary in ui.state.get("features", []):
		var d := f.duplicate()
		d.erase("error")
		a.append(d)
	for v: Dictionary in ui.state.get("variables", []):
		a.append([v["name"], str(v["expr"])])
	a.append(ui.links._linked())
	a.append(ui.state.get("sculptures", []))
	var all: Dictionary = ui.state.get("sketches", {})
	for k: Variant in all:
		var sk: Dictionary = all[k]
		a.append([str(k), (sk.get("geos", []) as Array).size(), (sk.get("constraints", []) as Array).map(func(c: Dictionary) -> Array: return [c.get("type"), str(c.get("expr", ""))])])
	return hash(a)

func _switch_start() -> Dictionary:
	slow.finish()
	return {"before": _signature(), "name": _file, "dirty": _dirty}

## The app opened a file or started a new part. One Undo brings the part before back, with its name.
func _switch_end(step: Dictionary, name_: String, dirty := false) -> void:
	ui.lesson.leave()
	_file = name_
	_sure = true
	_dirty = dirty
	step["to_dirty"] = dirty
	step["after"] = _signature()
	step["to"] = name_
	_switches.append(step)
	if _switches.size() > 50:
		_switches.pop_front()
		_lost_switch = true
	ui.part_saved.emit()

## Call after Undo or Redo. was is the signature before it.
func _follow_switch(undo: bool, was: int) -> void:
	slow.finish()
	var now := _signature()
	for i in range(_switches.size() - 1, -1, -1):
		var s := _switches[i]
		if was == s["after" if undo else "before"] and now == s["before" if undo else "after"]:
			_file = s["name"] if undo else s["to"]
			_dirty = s["dirty" if undo else "to_dirty"]
			_sure = true
			if undo:
				ui.lesson.undone(s)
			else:
				ui.lesson.leave()
			ui.part_saved.emit()
			ui.toast("%s: the part is %s again." % [Actions.label("undo" if undo else "redo"), "\"%s\"" % _file if _file != "" else "the part without a name"])
			if ui.table.visible and ui._table_kind == "files":
				ui._show_table("files", false)
			return
	if _lost_switch:
		_sure = false

## The storage of the headset does not find a difference between "Part" and "part".
func _in_use(name_: String, types: Array = ui.FILE_TYPES) -> bool:
	for f in DirAccess.get_files_at(ui.files_dir):
		if f.get_basename().to_lower() == name_.to_lower() and f.get_extension().to_lower() in types:
			return true
	return false

func _free_name(start: String, types: Array = ui.FILE_TYPES) -> String:
	var i := 1
	while _in_use("%s_%d" % [start, i]) or (types != ui.FILE_TYPES and _in_use("%s_%d" % [start, i], types)):
		i += 1
	return "%s_%d" % [start, i]

## Writes the file again without a question if the part has a name.
func _save() -> void:
	if part_name() != "":
		_save_as(_file, Callable(), ui.table.visible)
	else:
		_ask_save(_new_name())

## "Save as" makes a variant. The pad starts with the next free name, so that the user does not replace the first part.
func ask_save_as() -> void:
	_ask_save(_next_name(_file) if _file != "" else _free_name("part"))

func _next_name(n: String) -> String:
	return PartVariants.next_name(n, _in_use)

func _new_name() -> String:
	return _file if _file != "" else _free_name("part")

func _changed() -> bool:
	return _dirty and not (ui.state.get("features", []).is_empty() and ui.state.get("sculptures", []).is_empty() and ui.state.get("variables", []).is_empty() and ui.links._linked().is_empty())

## "Open" and "New part" remove the part. If it has changes, the user can save them first.
func _ask_changes(go: Callable) -> void:
	if not _changed():
		go.call()
		return
	ui.message("Save the changes?", "%s has changes that are not saved." % ("The part \"%s\"" % _file if _file != "" else "The part"),
		[["Save", func() -> void:
			if part_name() != "":
				_save_as(_file, go)
			else:
				_ask_save(_new_name(), go), Color("20734a")],
		["Do not save", go], ["Cancel", func() -> void: ui._show_table("files", false)]])

## then: the step after a correct save.
func _ask_save(name_: String, then := Callable()) -> void:
	ui.ask("Name of the part", name_, func(n: String) -> void: _save_as(n, then), "", Callable(), true)

func _save_as(n: String, then := Callable(), show := true) -> void:
	slow.finish()
	ui.clay.keep_copy()
	var was := _file if _sure and _file.to_lower() != n.to_lower() and _in_use(_file, ["vrcad"]) else ""
	var other := _in_use(n) and not (_sure and n.to_lower() == _file.to_lower())   # The old file is a different part.
	var save := func() -> void:
		ui.older.before_save(n, other)
		var path := _path(n + ".vrcad")
		var done := func() -> void:
			_file = n
			_sure = true
			ui.part_saved.emit()
			_take_picture(n)
			ui.toast("The part \"%s\" is saved.%s" % [n, " The file \"%s\" stays the same." % was if was != "" else ""])
			if show:
				ui._show_table("files", false)
			if then.is_valid():
				then.call()
		if slow.needed():
			_dirty = false   # The file gets the part as it is now.
			ui.toast("The app saves the part \"%s\"." % n)
			slow.start(path, func(error: String) -> void:
				if error == "":
					done.call()
				else:
					_dirty = true
					ui.toast(error, true))
		elif ui.exec({"cmd": "save", "path": path}).get("ok", false):
			_dirty = false
			done.call()
	if other:
		_ask_replace(n, save, func() -> void: _ask_save(_next_name(n), then), "You can get the old file back in \"Older and deleted files\".")
	else:
		save.call()

func _open_part(n: String) -> void:
	var from := _switch_start()
	if ui.exec({"cmd": "load", "path": _path(n + ".vrcad")}).get("ok", false):
		_switch_end(from, n)
		ui.scan.shown = not ui.links._linked().is_empty()
		ui.table.visible = false
		ui.fit()

func _new_part() -> void:
	var from := _switch_start()
	if ui.exec({"cmd": "new"}).get("ok", false):
		_switch_end(from, "")
		ui.scan.shown = false
		ui.table.visible = false
		ui.toast("New part. Use Undo to go back.")

func _ask_replace(n: String, yes: Callable, no: Callable, after := "Undo cannot bring it back.") -> void:
	ui.message("The name is in use", "There is already a file with the name \"%s\". It is possibly a different part. %s" % [n, after],
		[["Do not replace", no], ["Replace", yes, Color("7a2f3a")]])

func _path(f: String) -> String:
	return ProjectSettings.globalize_path(ui.files_dir.path_join(f))
