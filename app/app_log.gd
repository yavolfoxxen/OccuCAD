# SPDX-License-Identifier: LGPL-2.1-or-later
## The log of the app: log.txt. It stays on the headset, and the app does not send it. diagnostics/ reads it.
## It has no names of parts, no paths of the user and no spoken words.
## The engine also writes its errors and the errors of scripts here. Any thread can do this.
extends Logger

const SIZE := 500000        # Bytes. A larger file becomes log.old.txt.
const AGAIN := 1000         # ms. In this time, the log does not show an equal command again. A pull sends one in each frame.
const MARK := "user://last_command.txt"   # Always the exact last command, or nothing after a usual end.
const MOST := 500           # Different errors

static var _app: WeakRef    # The log of the app, for watch()

var path := ""
var _file: FileAccess
var _lock := Mutex.new()
var _mark: FileAccess
var _marked := ""
var _paused := false
var _waiting: Array[String] = []
var _busy := false          # An error of this file must not start this file again.
var _errors := {}           # Text -> count
var _last := {}             # Command -> time
var _quoted := RegEx.create_from_string("\"[^\"]*\"|'[^']*'")
var _paths := RegEx.create_from_string("(user://|(?<![\\w/:])/)([^\"]*\\.\\w{2,5}|[^\\s'\",)]+)")

## Writes the commands of a node of an added mode, for example "clay.ball". The node has the same signals as the node of the CAD core.
static func watch(node: Object, mode: String) -> void:
	var app: Object = _app.get_ref() if _app != null else null
	if app != null and node != null and node.has_signal("command_started"):   # An old library does not have the signal.
		node.connect("command_started", func(n: String) -> void: app.command(mode + "." + n))
		node.connect("command_failed", func(n: String, e: String) -> void: app.command_error(mode + "." + n, e))

## Writes one line in the log of the app, if there is one.
static func write(text: String) -> void:
	var app: Object = _app.get_ref() if _app != null else null
	if app != null:
		app.note(text)

## Before this call, the log keeps its lines. They come after the first line.
func open(to: String, first := "") -> void:
	_app = weakref(self)
	_lock.lock()
	path = to
	_file = null
	if first != "":
		_write(first)
	for t in _waiting:
		_write(t)
	_waiting.clear()
	_lock.unlock()

## Writes one line.
func note(text: String) -> void:
	_lock.lock()
	if not _busy:
		_busy = true
		_write(text)
		_busy = false
	_lock.unlock()

## The app writes the name before the command starts. Thus the last line shows the command that stopped the app.
func command(name: String) -> void:
	if not _paused:
		_set_mark(name)
	var now := Time.get_ticks_msec()
	var before: int = _last.get(name, -AGAIN)
	_last[name] = now
	if now - before >= AGAIN:
		note("Command: " + name)

## The headset can end the app after a pause. This is a usual end.
func pause(on: bool) -> void:
	note("Pause" if on else "Resume")
	_paused = on
	if on:
		_set_mark("")

## The command that stopped the app before this start, or "".
static func stopped_by() -> String:
	return FileAccess.get_file_as_string(MARK).strip_edges() if FileAccess.file_exists(MARK) else ""

## The text has always 40 characters, so that one short write replaces it.
func _set_mark(name: String) -> void:
	if name == _marked and _mark != null:   # A tool can send the same command in each frame.
		return
	if _mark == null:
		_mark = FileAccess.open(MARK, FileAccess.WRITE)
		if _mark == null:
			return
	_marked = name
	_mark.seek(0)
	_mark.store_string(name.left(40).rpad(40))
	_mark.flush()

func command_error(name: String, text: String) -> void:
	if name == "eval":   # The user types. An incomplete value is not an error of the app.
		return
	var t := "Command error: %s: %s" % [name, clean(text, true)]
	var now := Time.get_ticks_msec()
	var before: int = _last.get(t, -AGAIN)
	_last[t] = now
	if now - before >= AGAIN:
		note(t)

## Removes private text: paths, and the names in quotation marks.
func clean(text: String, names: bool) -> String:
	var t := text.replace("\n", " ")
	return _paths.sub(_quoted.sub(t, "\"...\"", true) if names else t, "<path>", true).left(400)

func _log_error(function: String, file: String, line: int, code: String, rationale: String, _notify: bool, type: int, backtraces: Array[ScriptBacktrace]) -> void:
	var kind: String = {ERROR_TYPE_WARNING: "WARNING", ERROR_TYPE_SCRIPT: "SCRIPT ERROR", ERROR_TYPE_SHADER: "SHADER ERROR"}.get(type, "ERROR")
	var place := "%s:%d in %s" % [file, line, function]
	for b in backtraces:   # The place in our script, and not in the engine
		if b.get_frame_count() > 0:
			place = "%s:%d in %s" % [b.get_frame_file(0), b.get_frame_line(0), b.get_frame_function(0)]
			break
	var text := "%s (%s)" % [clean(rationale if rationale != "" else code, true), place]
	_lock.lock()
	if not _busy and (_errors.has(text) or _errors.size() < MOST):
		_busy = true
		var n: int = _errors.get(text, 0) + 1
		_errors[text] = n
		if n in [1, 10, 100, 1000, 10000]:   # An error in each frame must not fill the file.
			_write("%s: %s" % [kind, text] if n == 1 else "%s, %d times: %s" % [kind, n, text])
		_busy = false
	_lock.unlock()

func _write(text: String) -> void:
	if path == "":
		if _waiting.size() < 50:
			_waiting.append(text)
		return
	if _file == null or not _file.is_open():
		_file = FileAccess.open(path, FileAccess.READ_WRITE if FileAccess.file_exists(path) else FileAccess.WRITE)
		if _file == null:
			return
		_file.seek_end()
	if _file.get_position() > SIZE:
		_file.close()
		var old := path.get_basename() + ".old.txt"
		DirAccess.remove_absolute(old)
		DirAccess.rename_absolute(path, old)
		_file = FileAccess.open(path, FileAccess.WRITE)
		if _file == null:
			return
	_file.store_line(Time.get_datetime_string_from_system() + "  " + text)
	_file.flush()   # If the app stops, the line is in the file.
