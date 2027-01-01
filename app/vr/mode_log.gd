# SPDX-License-Identifier: LGPL-2.1-or-later
## Writes the commands of the clay, mesh and scan modes to the log, for example "clay.ball". The start scene does this for the core.
extends RefCounted

const MODES := {"VrClay": "clay", "VrCloud": "scan", "VrMesh": "mesh"}
## The app sends these while the user points or moves. Only the exact last command (app_log.gd) shows them.
const QUIET := ["pick", "point", "inside", "selection", "loop.lines", "bevel.most", "bounds", "slice", "fit.flat", "stroke.move", "move.to"]

var log_: Object                 # app_log.gd, or null if there is no log
var _mode := ""

## node: an object that has the signals "command_started" and "command_failed".
func watch(node: Object) -> void:
	if node == null or not MODES.has(node.get_class()) or not node.has_signal("command_started") or node.is_connected("command_started", _started):
		return
	var mode: String = MODES[node.get_class()]
	node.connect("command_started", _started.bind(mode))
	node.connect("command_failed", _failed.bind(mode))
	if node.has_signal("finished"):   # The result of a command on a second thread
		node.connect("finished", _finished.bind(mode))

## The name of the added mode that is open, or "".
func mode(name: String) -> void:
	if log_ != null and name != _mode:
		for t: String in [_mode + ".mode_end" if _mode != "" else "", name + ".mode_start" if name != "" else ""]:
			if t != "":
				log_.note("Command: " + t)
	_mode = name

func _started(name: String, of: String) -> void:
	if log_ != null:
		log_.command(of + "." + name, name in QUIET)

func _failed(name: String, error: String, of: String) -> void:
	if log_ != null and not name in QUIET:
		log_.command_error(of + "." + name, error)

func _finished(name: String, result: Dictionary, of: String) -> void:
	if not result.get("ok", false):
		_failed(name, str(result.get("error", "")), of)
