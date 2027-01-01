# SPDX-License-Identifier: LGPL-2.1-or-later
## Start scene. It starts OpenXR, loads the modules and saves the document automatically.
extends Node3D

const VR_SCENE := "res://vr/vr_root.tscn"
const VOICE_SCENE := "res://voice/voice_input.tscn"
const AUTOSAVE := "user://autosave.vrcad"
const AUTOSAVE_DELAY := 2.0
## This file exists while the app calculates the restored document. If it exists at the start, that document stopped the app.
const RESTORE_MARK := "user://restore.mark"
## Name of the part in the automatic file.
const AUTOSAVE_NAME := "user://autosave.name"
const LOG_TIME := 30.0
const AppLog := preload("res://app_log.gd")
const ModeLog := preload("res://mode_log.gd")

@onready var cad: Node = $Cad
var _xr: XRInterface
var _save_timer := 0.0
var _changed := false
var _vr: Node
var _lost := []          # File and reason, if the last part did not open.
var _log := AppLog.new()
var _mode_log := ModeLog.new()
var _frames := 0
var _slow := 0
var _log_time := 0.0
var _longest := 0.0


func _ready() -> void:
	var dir := "/storage/emulated/0/Android/data/io.github.occucad/files/parts"   # A PC can read this folder through USB. The app does not need a permission for it.
	if not OS.has_feature("android") or DirAccess.make_dir_recursive_absolute(dir) != OK:
		dir = ""
	var stop := AppLog.stopped_by()
	OS.add_logger(_log)
	_start_xr()
	var first := "Start of version %s on %s, OpenXR %s" % [ProjectSettings.get_setting("application/config/version"), OS.get_model_name(), "on" if get_viewport().use_xr else "off"]
	_log.open("user://log.txt" if dir == "" else dir.get_base_dir() + "/log.txt", first)
	if stop != "":
		note("Last command before the stop: " + stop)
	cad.command_started.connect(_log.command)
	cad.command_failed.connect(_log.command_error)
	_restore()
	cad.model_changed.connect(_on_model_changed)
	cad.state_changed.connect(func(_s: Dictionary) -> void: _changed = true)
	var voice: Node = null
	if ResourceLoader.exists(VOICE_SCENE):
		voice = (load(VOICE_SCENE) as PackedScene).instantiate()
		voice.name = "Voice"
		add_child(voice)
	if ResourceLoader.exists(VR_SCENE):
		var vr: Node = (load(VR_SCENE) as PackedScene).instantiate()
		if dir != "":
			vr.set("files_dir", dir)
		add_child(vr)
		vr.call("setup", cad, voice)
		_vr = vr
		vr.connect("part_saved", _save_name)
		vr.connect("save_needed", _autosave)
		if not _lost.is_empty():
			vr.call("recover", _lost[0], _lost[1])
		elif FileAccess.file_exists(AUTOSAVE) and FileAccess.file_exists(AUTOSAVE_NAME):
			vr.call("restored", FileAccess.get_file_as_string(AUTOSAVE_NAME), AUTOSAVE)
	else:
		push_error("The VR interface is not in this build")


func _restore() -> void:
	if not FileAccess.file_exists(AUTOSAVE):
		return
	if FileAccess.file_exists(RESTORE_MARK):
		DirAccess.rename_absolute(AUTOSAVE, AUTOSAVE + ".stopped")
		DirAccess.remove_absolute(RESTORE_MARK)
		_lost = [AUTOSAVE + ".stopped", "The last part stopped the app, so the app did not open it again."]
		push_warning("The app did not restore the last document, because it stopped the app before.")
		return
	FileAccess.open(RESTORE_MARK, FileAccess.WRITE).close()
	var r: Dictionary = cad.exec({"cmd": "load", "path": ProjectSettings.globalize_path(AUTOSAVE)})
	if not r.ok:
		# Keep the damaged file. A person can possibly repair it.
		DirAccess.rename_absolute(AUTOSAVE, AUTOSAVE + ".damaged")
		DirAccess.remove_absolute(RESTORE_MARK)
		_lost = [AUTOSAVE + ".damaged", "The app cannot read the last part."]
		push_warning("Autosave: " + str(r.error))


## The solids are ready, so the document is safe. Save it only now.
func _on_model_changed(r: Dictionary) -> void:
	if float(r.get("ms", 0.0)) > 300.0:
		note("Solids: %d ms" % int(r.ms))
	DirAccess.remove_absolute(RESTORE_MARK)
	if _changed:
		_changed = false
		_save_timer = AUTOSAVE_DELAY


func _start_xr() -> void:
	_xr = XRServer.find_interface("OpenXR")
	if _xr == null or not (_xr.is_initialized() or _xr.initialize()):
		push_warning("OpenXR is not available. The app uses the window.")
		return
	DisplayServer.window_set_vsync_mode(DisplayServer.VSYNC_DISABLED)
	get_viewport().use_xr = true
	# 72 Hz gives more time for each frame than 90 Hz.
	if "display_refresh_rate" in _xr:
		_xr.set("display_refresh_rate", 72.0)
	Engine.physics_ticks_per_second = 72


## Writes one line to the log. Each module can use it: get_node("/root/Main").note("text")
func note(text: String) -> void:
	_log.note(text)


func _exit_tree() -> void:
	_log.pause(true)
	OS.remove_logger(_log)


## Frame times for the log. The headset needs 72 frames each second.
func _measure(delta: float) -> void:
	_frames += 1
	_log_time += delta
	_longest = maxf(_longest, delta)
	if delta > 0.018:
		_slow += 1
	if _log_time >= LOG_TIME:
		note("%d frames per second, %d slow frames of %d, longest %d ms, %d draw calls, %d MB" % [roundi(_frames / _log_time), _slow, _frames, int(_longest * 1000.0),
			Performance.get_monitor(Performance.RENDER_TOTAL_DRAW_CALLS_IN_FRAME), int(Performance.get_monitor(Performance.MEMORY_STATIC) / 1048576.0)])
		if _vr != null and _vr.frame_times.on and _vr.frame_times.text != "":   # The user wants to measure. The log then has the details also.
			note("  " + _vr.frame_times.text.replace("\n", ". "))
		_frames = 0
		_slow = 0
		_log_time = 0.0
		_longest = 0.0


func _process(delta: float) -> void:
	_measure(delta)
	if _vr != null:
		_mode_log.update({"clay": _vr.clay, "mesh": _vr.mesh, "scan": _vr.scan}, note)
	if _save_timer > 0.0:
		_save_timer -= delta
		if _save_timer <= 0.0:
			_autosave()


func _notification(what: int) -> void:
	if what == NOTIFICATION_APPLICATION_PAUSED or what == NOTIFICATION_WM_CLOSE_REQUEST:
		_log.pause(true)
	elif what == NOTIFICATION_APPLICATION_RESUMED:
		_log.pause(false)
	# The headset can stop the app at any time after a pause.
	if what in [NOTIFICATION_APPLICATION_PAUSED, NOTIFICATION_WM_CLOSE_REQUEST, NOTIFICATION_APPLICATION_FOCUS_OUT] and (_save_timer > 0.0 or _changed):
		_save_timer = 0.0
		_changed = false
		_autosave(false)


# With "background", a different thread writes the file, because a part with a large mesh needs much time.
func _autosave(background := true) -> void:
	# A file from a different program can stop the app. Keep the part before the import until the file is read.
	if _vr != null and _vr.get("importing") != 0:
		_save_timer = AUTOSAVE_DELAY
		return
	var r: Dictionary = cad.exec({"cmd": "save", "path": ProjectSettings.globalize_path(AUTOSAVE), "background": background})
	if r.get("last_error", "") != "":
		push_warning("Autosave: " + str(r.last_error))
	if not r.ok:
		push_warning("Autosave: " + str(r.error))
	else:
		_save_name()


func _save_name() -> void:
	var f := FileAccess.open(AUTOSAVE_NAME, FileAccess.WRITE)
	if f != null and _vr != null:
		f.store_string(_vr.call("part_name"))
