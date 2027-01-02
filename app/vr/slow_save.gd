# SPDX-License-Identifier: LGPL-2.1-or-later
# Saves a part with a sculpture or a picture in a different thread, because the large file stops the picture of the headset.
# The automatic save of main.gd uses the same thread, and the core gives each error only one time. Thus the two do not operate together.
extends RefCounted

var ui: Node3D
var _path := ""
var _done := Callable()
var _started := false

## True if the file of this part is large.
func needed() -> bool:
	return ui.cad.has_method("save_status") and not (ui.state.get("sculptures", []).is_empty() and ui.state.get("pictures", []).is_empty())

func busy() -> bool:
	return _path != ""

## done: gets the error, or "".
func start(path: String, done: Callable) -> void:
	finish()
	_path = path
	_done = done
	_started = false
	update()

## Call in each frame.
func update() -> void:
	if _path == "":
		return
	if not _started:
		var main := ui.get_node_or_null("/root/Main") if ui.is_inside_tree() else null
		if main != null and main.saving():   # First, the automatic save must be complete.
			return
		_started = true
		var r: Dictionary = ui.exec({"cmd": "save", "path": _path, "background": true}, true)
		if not r.get("ok", false):
			_end(str(r.get("error", "The app cannot write the file")))
		return
	var s: Dictionary = ui.cad.call("save_status")
	if not s["busy"]:
		_end(s["error"])

func _end(error: String) -> void:
	var done := _done
	_path = ""
	done.call(error)

## Waits until the file is complete.
func finish() -> void:
	while _path != "":
		update()
		if _path != "":
			OS.delay_msec(2)
