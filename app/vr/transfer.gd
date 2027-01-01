# SPDX-License-Identifier: LGPL-2.1-or-later
# Moves files between the folder of the app and the folder Download of the headset. No cable and no permission is necessary.
# Android lets an app add its own files to Download. To read a file of a different app, the user must select it in the file selector of the system.
extends RefCounted

const FOLDER := "/storage/emulated/0/Download/OccuCAD"
const BLOCK := 4 << 20
const WAIT := 4.0   # Seconds after the app comes back. Then the file selector has probably no answer.

var folder := FOLDER if OS.has_feature("android") else ""   # Empty: this device has no folder Download.
var show_selector := _show_selector   # The tests replace this function.
var picking := false     # The file selector is open.
var busy := false        # A file is on its way.
var _done: Callable
var _wait := 0.0
var _task := -1

func available() -> bool:
	return folder != ""

## Copies files of the app to Download/OccuCAD in a different thread. done: a function with the names of the files that did not go there.
func send(paths: Array, done: Callable) -> void:
	busy = true
	_run(func() -> void:
		DirAccess.make_dir_recursive_absolute(folder)
		var bad := paths.filter(func(p: String) -> bool: return not copy(p, folder.path_join(p.get_file())))
		_end.call_deferred(done, bad.map(func(p: String) -> String: return p.get_file())))

## Opens the file selector. done: a function with the address of the file, or "" if there is no file.
func pick(done: Callable) -> bool:
	_done = done
	_wait = 0.0
	picking = true
	if int(show_selector.call(_picked)) != OK:
		picking = false
		return false
	return true

func _show_selector(back: Callable) -> int:
	if not DisplayServer.has_feature(DisplayServer.FEATURE_NATIVE_DIALOG_FILE):
		return ERR_UNAVAILABLE
	# Android does not know the types of CAD files, so the selector shows all files.
	return DisplayServer.file_dialog_show("", folder.get_base_dir(), "", false, DisplayServer.FILE_DIALOG_MODE_OPEN_FILE, PackedStringArray(["*/*"]), back)

func _picked(ok: bool, paths: PackedStringArray, _filter: int) -> void:
	picking = false
	_wait = 0.0
	if _done.is_valid():
		_done.call(paths[0] if ok and not paths.is_empty() else "")

## The app is visible again after the file selector.
func resumed() -> void:
	if picking:
		_wait = WAIT

## Gives true one time if the app came back and the selector gave no answer. A late answer continues to operate.
func lost(delta: float) -> bool:
	if _wait <= 0.0:
		return false
	_wait -= delta
	return _wait <= 0.0

## Copies the selected file to the path in a different thread. done: a function with true or false.
func receive(uri: String, to: String, done: Callable) -> void:
	busy = true
	_run(func() -> void: _end.call_deferred(done, copy(uri, to)))

func _run(work: Callable) -> void:
	if _task >= 0:
		WorkerThreadPool.wait_for_task_completion(_task)
	_task = WorkerThreadPool.add_task(work)

func _end(done: Callable, result: Variant) -> void:
	busy = false
	if done.is_valid():
		done.call(result)

## The full file must arrive. If not, no part of it stays, and a file that is there does not change.
static func copy(from: String, to: String) -> bool:
	var a := FileAccess.open(from, FileAccess.READ)
	if a == null:
		return false
	var temp := to + ".copy"
	var i := 1
	while FileAccess.file_exists(temp) or DirAccess.dir_exists_absolute(temp):
		temp = "%s.copy%d" % [to, i]
		i += 1
	var b := FileAccess.open(temp, FileAccess.WRITE)
	if b == null:
		return false
	var ok := true
	var n := 0
	while ok:
		var d := a.get_buffer(BLOCK)
		if d.is_empty():
			break
		ok = b.store_buffer(d)
		n += d.size()
	ok = ok and n > 0 and n >= a.get_length()
	b.close()
	a.close()
	if ok and DirAccess.rename_absolute(temp, to) == OK:
		return true
	# The shared memory of the headset can refuse to replace a file. The new copy is complete, so remove the old file first.
	if ok and FileAccess.file_exists(to) and DirAccess.remove_absolute(to) == OK:
		return DirAccess.rename_absolute(temp, to) == OK
	DirAccess.remove_absolute(temp)
	return false

## The name of a file from the selector. The address does not always contain it.
static func name_of(uri: String) -> String:
	var n := ""
	if uri.begins_with("content://") and Engine.has_singleton("AndroidRuntime"):
		n = _asked_name(uri)
	if n == "":
		n = uri.uri_decode().get_file().get_slice(":", uri.uri_decode().get_file().get_slice_count(":") - 1)
	n = n.get_file().validate_filename().strip_edges().trim_prefix(".")
	if n.get_extension() == "" or n.get_basename() == "":
		var t := type_of(uri)
		n = "%s.%s" % [n if n != "" else "file", t] if t != "" else n
	return n

static func _asked_name(uri: String) -> String:
	var context: Variant = Engine.get_singleton("AndroidRuntime").call("getApplicationContext")
	var address: Variant = JavaClassWrapper.wrap("android.net.Uri").call("parse", uri)
	if context == null or address == null:
		return ""
	var rows: Variant = context.call("getContentResolver").call("query", address, PackedStringArray(["_display_name"]), "", PackedStringArray(), "")
	if rows == null:
		return ""
	var out: Variant = rows.call("getString", 0) if rows.call("moveToFirst") else ""
	rows.call("close")
	return out if out is String else ""

## The type of a file without a name, from its first bytes. "" if it is not known.
static func type_of(path: String) -> String:
	var f := FileAccess.open(path, FileAccess.READ)
	if f == null:
		return ""
	var size := f.get_length()
	var d := f.get_buffer(1024)
	var t := d.get_string_from_ascii()
	if d.size() >= 84 and size == 84 + 50 * d.decode_u32(80):
		return "stl"
	var head := d.slice(0, 12).hex_encode()
	if head.begins_with("ffd8ff") or head.begins_with("89504e47"):
		return "jpg" if head.begins_with("ff") else "png"
	if head.begins_with("52494646") and head.ends_with("57454250"):
		return "webp"
	for k: Array in [["ISO-10303-21", "step"], ["LASF", "las"], ["ply", "ply"], ["solid", "stl"], ["DBRep_DrawableShape", "brep"], ["CASCADE Topology", "brep"], ["{", "vrcad"], ["PK", "3mf"]]:
		if t.strip_edges(true, false).begins_with(k[0]):
			return "laz" if k[1] == "las" and d.size() > 104 and d[104] & 0x80 else k[1]
	if t.contains("<svg") or t.contains("<!DOCTYPE svg"):
		return "svg"
	return "dxf" if t.contains("SECTION") and t.contains("HEADER") else ""
