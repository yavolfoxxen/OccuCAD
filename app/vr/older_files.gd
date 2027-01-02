# SPDX-License-Identifier: LGPL-2.1-or-later
# Older versions of the saved parts, and the deleted parts. They are in the folder "older", and the name has the time of the file: box~1767312000.vrcad
extends RefCounted

const U := preload("util.gd")
const BUTTONS := ["older", "get_back"]
const FOLDER := "older"
const MOST := 3                 # Versions of each part
const MOST_BYTES := 300 << 20   # All versions together

var ui: Node3D
var _done := {}   # The parts that have their version from before this session: small letters -> true

func _folder() -> String:
	return ProjectSettings.globalize_path(ui.files_dir.path_join(FOLDER))

func _source(n: String) -> String:
	return ui.part_files._path(n + ".vrcad")

## Call this before the app saves the part n. Only the first save of a session keeps the old file. always: the old file is a different part.
func before_save(n: String, always := false) -> void:
	var first := not _done.has(n.to_lower())
	_done[n.to_lower()] = true
	if (first or always) and FileAccess.file_exists(_source(n)):
		_keep(n, false)

## Moves the file of a deleted part. Gives false if this is not possible.
func remove(n: String) -> bool:
	_done.erase(n.to_lower())
	return _keep(n, true)

func _keep(n: String, move: bool) -> bool:
	DirAccess.make_dir_recursive_absolute(_folder())
	var time := FileAccess.get_modified_time(_source(n))
	var to := _folder().path_join("%s~%d.vrcad" % [n, time])
	while FileAccess.file_exists(to) and FileAccess.get_md5(to) != FileAccess.get_md5(_source(n)):   # Two versions in one second
		time += 1
		to = _folder().path_join("%s~%d.vrcad" % [n, time])
	var ok := (DirAccess.rename_absolute(_source(n), to) if move else DirAccess.copy_absolute(_source(n), to)) == OK
	if not ok and not move and FileAccess.file_exists(to):   # A part of a file is not useful. The storage is possibly full.
		DirAccess.remove_absolute(to)
	_clean()
	return ok

## {name, time, file, size}. The newest version is first. n: only the versions of this part
func all(n := "") -> Array[Dictionary]:
	var out: Array[Dictionary] = []
	if not DirAccess.dir_exists_absolute(_folder()):
		return out
	for f in DirAccess.get_files_at(_folder()):
		var at := f.rfind("~")
		if at < 1 or f.get_extension() != "vrcad" or n != "" and f.left(at).to_lower() != n.to_lower():
			continue
		out.append({"name": f.left(at), "time": int(f.substr(at + 1).get_basename()), "file": f, "size": FileAccess.get_size(_folder().path_join(f))})
	out.sort_custom(func(a: Dictionary, b: Dictionary) -> bool: return a["time"] > b["time"])
	return out

## Removes the oldest versions. The newest one always stays.
func _clean() -> void:
	var count := {}
	var bytes := 0
	var l := all()
	for i in l.size():
		var n: String = l[i]["name"].to_lower()
		count[n] = count.get(n, 0) + 1
		bytes += int(l[i]["size"])
		if count[n] > MOST or i > 0 and bytes > MOST_BYTES:
			DirAccess.remove_absolute(_folder().path_join(l[i]["file"]))
			bytes -= int(l[i]["size"])

func renamed(from: String, to: String) -> void:
	for v in all(from):
		DirAccess.rename_absolute(_folder().path_join(v["file"]), _folder().path_join("%s~%d.vrcad" % [to, v["time"]]))
	_done[to.to_lower()] = _done.has(from.to_lower())
	if not _done[to.to_lower()]:
		_done.erase(to.to_lower())
	_done.erase(from.to_lower())

## The rows for the table of one part
func rows_of(n: String) -> Array:
	return all(n).map(func(v: Dictionary) -> Array:
		return [{"text": "Version of %s" % ui.part_files._date(v["time"]), "w": 0.7}, {"id": "get_back:" + v["file"], "text": "Get back", "w": 0.3, "align": 1}])

## The table of all versions
func rows() -> Array:
	var out: Array = all().map(func(v: Dictionary) -> Array:
		return [{"text": v["name"], "w": 0.44}, {"text": ui.part_files._date(v["time"]), "w": 0.3, "col": U.C_DIM}, {"id": "get_back:" + v["file"], "text": "Get back", "w": 0.26, "align": 1}])
	if out.is_empty():
		out = [[{"text": "There are no older files.", "w": 1.0}]]
	return ["Older and deleted files", out, [{"id": "files", "text": "Files", "w": 0.3, "align": 1}]]

func press(k: String, a: String) -> void:
	if k == "older":
		ui._show_table("older", false)
	else:
		get_back(a)

## Copies a version to a new file. It replaces no file. Gives the new name, or "".
func get_back(file: String) -> String:
	var n := file.left(file.rfind("~"))
	if ui.part_files._in_use(n):
		n = ui.part_files._next_name(n)
	if DirAccess.copy_absolute(_folder().path_join(file), _source(n)) != OK:
		if FileAccess.file_exists(_source(n)):
			DirAccess.remove_absolute(_source(n))
		ui.toast("The app cannot copy the file.", true)
		return ""
	ui.toast("The part is back. Its name is \"%s\"." % n)
	ui._show_table("files", false)
	return n
