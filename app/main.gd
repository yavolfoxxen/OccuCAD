# SPDX-License-Identifier: LGPL-2.1-or-later
## Start scene. It starts OpenXR, loads the modules and saves the document automatically.
extends Node3D

const VR_SCENE := "res://vr/vr_root.tscn"
const VOICE_SCENE := "res://voice/voice_input.tscn"
const AUTOSAVE := "user://autosave.vrcad"
const AUTOSAVE_DELAY := 2.0
const AUTOSAVE_MOST := 30.0        # If the changes do not stop, the app saves after this time.
const AUTOSAVE_RETRY := 5.0
const AUTOSAVE_RETRY_MOST := 30.0
## This file exists while the app calculates the restored document. If it exists at the start, that document stopped the app.
const RESTORE_MARK := "user://restore.mark"
## Name of the part in the automatic file. Empty: the name is not certain. Then "Save" asks for a name and cannot replace a different part.
const AUTOSAVE_NAME := "user://autosave.name"
const LOG_TIME := 30.0
const STOP := 0.25           # Seconds. The log gets a line for a longer stop of the picture.
const AppLog := preload("res://app_log.gd")
const StartView := preload("res://start_view.gd")
const ModeLog := preload("res://mode_log.gd")

@onready var cad: Node = $Cad
var _xr: XRInterface
var _save_timer := 0.0
var _save_wait := 0.0      # The time since the first change that waits for a save
var _changed := false
var _save_check := false   # A save in a different thread has not given its result.
var _save_check_time := 0.0
var _save_retry := 0.0     # The time before the next save, if the last save did not work
var _name := ""            # The name for the save in progress
var _vr: Node
var _lost := []          # File and reason, if the last part did not open.
var _log := AppLog.new()
var _mode_log := ModeLog.new()
var _frames := 0
var _slow := 0
var _log_time := 0.0
var _longest := 0.0
var _frame_at := 0         # Time of the last frame in microseconds. 0: the app was not active.
var _step_at := 0
var _steps := PackedStringArray()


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
	_step("engine and OpenXR")
	_restore()
	_step("last part")
	cad.model_changed.connect(_on_model_changed)
	cad.state_changed.connect(func(_s: Dictionary) -> void: _changed = true)
	var voice: Node = null
	if ResourceLoader.exists(VOICE_SCENE):
		voice = (load(VOICE_SCENE) as PackedScene).instantiate()
		voice.name = "Voice"
		add_child(voice)
	_step("voice")
	_start_interface(dir, voice)


## Loads the scripts in a different thread, because they need some seconds on the headset. The user sees a text during this time.
func _start_interface(dir: String, voice: Node) -> void:
	var view := StartView.new()
	add_child(view)
	var found := ResourceLoader.exists(VR_SCENE) and ResourceLoader.load_threaded_request(VR_SCENE) == OK
	while found and ResourceLoader.load_threaded_get_status(VR_SCENE) == ResourceLoader.THREAD_LOAD_IN_PROGRESS:
		await get_tree().process_frame
	var scene: PackedScene = ResourceLoader.load_threaded_get(VR_SCENE) as PackedScene if found else null
	if scene == null or not scene.can_instantiate():
		push_error("The VR interface did not load")
		view.show_text("The interface did not start. Send the log file.")
		return
	_step("load the interface")
	remove_child(view)   # Its camera must stop before the camera of the interface starts.
	view.queue_free()
	var vr: Node = scene.instantiate()
	if dir != "":
		vr.set("files_dir", dir)
	add_child(vr)
	_step("add the interface")
	vr.call("setup", cad, voice)
	_vr = vr
	vr.connect("part_saved", _name_changed)
	vr.connect("save_needed", _autosave)
	_show_restored(vr)
	_step("prepare the interface")
	for i in 5:   # The graphics driver compiles the shaders in these frames.
		await get_tree().process_frame
	_step("first pictures")
	note("Time of the start: " + ", ".join(_steps))


## Keeps the time since the last step of the start, for the log.
func _step(what: String) -> void:
	var now := Time.get_ticks_msec()
	_steps.append("%s %d ms" % [what, now - _step_at])
	_step_at = now


func _restore() -> void:
	if not FileAccess.file_exists(AUTOSAVE):
		return
	if FileAccess.file_exists(RESTORE_MARK):
		_lost = [_keep_lost(".stopped"), "The last part stopped the app, so the app did not open it again."]
		DirAccess.remove_absolute(RESTORE_MARK)
		push_warning("The app did not restore the last document, because it stopped the app before.")
		return
	FileAccess.open(RESTORE_MARK, FileAccess.WRITE).close()
	var r: Dictionary = cad.exec({"cmd": "load", "path": ProjectSettings.globalize_path(AUTOSAVE), "first": true})
	if not r.ok:
		# Keep the damaged file. A person can possibly repair it.
		_lost = [_keep_lost(".damaged"), "The app cannot read the last part."]
		DirAccess.remove_absolute(RESTORE_MARK)
		push_warning("Autosave: " + str(r.error))


## Keeps files from earlier starts, which the interface did not copy to the Files panel.
func _keep_lost(suffix: String) -> String:
	var base := AUTOSAVE + suffix
	var path := base
	var i := 2
	while FileAccess.file_exists(path) or DirAccess.dir_exists_absolute(path):
		path = base + str(i)
		i += 1
	if DirAccess.rename_absolute(AUTOSAVE, path) != OK:
		push_warning("Autosave: the app cannot keep the last part as " + path)
	return path

func _show_restored(vr: Node) -> void:
	if not _lost.is_empty():
		vr.call("recover", _lost[0], _lost[1])
	elif FileAccess.file_exists(AUTOSAVE) and FileAccess.file_exists(AUTOSAVE_NAME):
		vr.call("restored", FileAccess.get_file_as_string(AUTOSAVE_NAME), AUTOSAVE)
	var shown := not _lost.is_empty()
	var files := DirAccess.get_files_at("user://")
	files.sort()
	for f in files:
		for suffix: String in [".stopped", ".damaged"]:
			var start := AUTOSAVE.get_file() + suffix
			var n := f.trim_prefix(start)
			if f == start or (f.begins_with(start) and n.is_valid_int() and str(n.to_int()) == n):
				var path := "user://" + f
				if not _lost.is_empty() and path == _lost[0]:
					continue
				var reason := "The last part stopped the app, so the app did not open it again." if suffix == ".stopped" else "The app cannot read the last part."
				vr.call("recover", path, reason, not shown)
				shown = true


## The solids are ready, so the document is safe. Save it only now.
func _on_model_changed(r: Dictionary) -> void:
	if float(r.get("ms", 0.0)) > 300.0:
		var f: Dictionary = cad.get_state().get("features", []).reduce(func(a: Dictionary, x: Dictionary) -> Dictionary: return x if int(x["id"]) == int(r.get("slowest", 0)) else a, {})
		note("Solids: %d ms, %d of %d features, slowest %s %d ms, triangles %d ms" % [int(r.ms), int(r.get("calculated", 0)), int(r.get("features", 0)), f.get("type", "none"), int(r.get("slowest_ms", 0.0)), int(r.get("mesh_ms", 0.0))])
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
## The engine makes "delta" shorter after a long stop, so this function reads the clock.
func _measure() -> void:
	var now := Time.get_ticks_usec()
	var delta := (now - _frame_at) / 1.0e6 if _frame_at > 0 else 0.0
	_frame_at = now
	_frames += 1
	_log_time += delta
	_longest = maxf(_longest, delta)
	if delta > STOP and _vr != null:
		note("The picture stopped for %d ms. Open: %s" % [int(delta * 1000.0), _vr.shown()])
	if delta > 0.018:
		_slow += 1
	if _log_time >= LOG_TIME:
		note("%d frames per second, %d slow frames of %d, longest %d ms, %d draw calls, %d MB" % [roundi(_frames / _log_time), _slow, _frames, int(_longest * 1000.0),
			Performance.get_monitor(Performance.RENDER_TOTAL_DRAW_CALLS_IN_FRAME), memory()])
		if _vr != null and _vr.frame_times.on and _vr.frame_times.text != "":   # The user wants to measure. The log then has the details also.
			note("  " + _vr.frame_times.text.replace("\n", ". "))
		_frames = 0
		_slow = 0
		_log_time = 0.0
		_longest = 0.0


## The memory of the app in MB, or 0 if it is not known.
static func memory() -> int:
	var f := FileAccess.open("/proc/self/status", FileAccess.READ)
	while f != null and not f.eof_reached():
		var l := f.get_line()
		if l.begins_with("VmRSS:"):
			return int(l.trim_prefix("VmRSS:").strip_edges().get_slice(" ", 0)) / 1024
	if OS.has_feature("android"):   # Godot possibly does not open this file there. This value has no graphics memory.
		var debug: JavaClass = JavaClassWrapper.wrap("android.os.Debug")
		if debug != null:
			return int(debug.getNativeHeapAllocatedSize()) / 1048576
	return 0


func _process(delta: float) -> void:
	_measure()
	if _vr != null:
		_mode_log.update({"clay": _vr.clay, "mesh": _vr.mesh, "scan": _vr.scan}, note)
	if _save_check:
		_save_check_time -= delta
		if _save_check_time <= 0.0:
			_save_check_time = 0.5
			_read_save_status()
	if _save_timer > 0.0:
		_save_timer -= delta
		_save_wait += delta
		if _save_timer <= 0.0 or (_save_wait >= AUTOSAVE_MOST and _save_retry == 0.0):
			_save_timer = 0.0
			_autosave()


func _notification(what: int) -> void:
	if what == NOTIFICATION_APPLICATION_PAUSED or what == NOTIFICATION_WM_CLOSE_REQUEST:
		_log.pause(true)
	elif what == NOTIFICATION_APPLICATION_RESUMED:
		_log.pause(false)
		_frame_at = 0
	# The headset can stop the app at any time after a pause.
	if what in [NOTIFICATION_APPLICATION_PAUSED, NOTIFICATION_WM_CLOSE_REQUEST, NOTIFICATION_APPLICATION_FOCUS_OUT]:
		if _vr != null and _vr.get("part_files") != null:
			_vr.part_files.slow.finish()
		_read_save_status()
		if _save_timer > 0.0 or _changed:
			_save_timer = 0.0
			_changed = false
			_autosave(false)


# With "background", a different thread writes the file, because a part with a large mesh needs much time.
func _autosave(background := true) -> void:
	_save_wait = 0.0
	var files: Object = _vr.get("part_files") if _vr != null else null
	if files != null and files.slow.busy():   # The user saves the part. Refer to vr/slow_save.gd.
		if background:
			_save_timer = 0.5
			return
		files.slow.finish()
	# A file from a different program can stop the app. Keep the part before the import until the file is read.
	if _vr != null and _vr.get("importing") != 0:
		_save_timer = AUTOSAVE_DELAY
		return
	# The file and its name must agree after each stop of the app. Thus the old name goes away before the save, and the new name comes after it.
	_name = str(_vr.call("part_name")) if _vr != null else ""
	if _name != _kept_name():
		_keep_name("")
	var r: Dictionary = cad.exec({"cmd": "save", "path": ProjectSettings.globalize_path(AUTOSAVE), "background": background})
	if r.get("last_error", "") != "" and _save_retry == 0.0:
		push_warning("Autosave: " + str(r.last_error))
	if not r.ok:
		_save_check = false
		_retry_save(str(r.error))
	else:
		_save_check = background and cad.has_method("save_status")
		_save_check_time = 0.5
		if not _save_check:
			_keep_name(_name)
			if cad.has_method("save_status"):
				cad.call("save_status")   # The file now has the current part. An earlier error does not need a new save.
			_save_retry = 0.0


## True if an automatic save in the other thread is not complete.
func saving() -> bool:
	_read_save_status()
	return _save_check


func _read_save_status() -> void:
	if not _save_check:
		return
	var s: Dictionary = cad.call("save_status")
	if s.busy:
		return
	_save_check = false
	if s.error != "":
		_retry_save(str(s.error))
	else:
		_keep_name(_name)
		_save_retry = 0.0


## The user can make free space without a change of the part, so the app saves again.
func _retry_save(error: String) -> void:
	if _save_retry == 0.0:
		push_warning("Autosave: " + error)
		if _vr != null:
			_vr.call("toast", "The app cannot save the part automatically. It tries again. The storage is possibly full.", true)
		_save_retry = AUTOSAVE_RETRY
	else:
		_save_retry = minf(_save_retry * 2.0, AUTOSAVE_RETRY_MOST)
	_save_timer = _save_retry if _save_timer <= 0.0 else minf(_save_timer, _save_retry)


## The open part has a different name, or it is a different part. The automatic file possibly has the part before, so its name stays until the next save.
func _name_changed() -> void:
	if cad.calculating() > 0.0:
		_changed = true   # The save comes after the calculation.
	else:
		_autosave()


static func _kept_name() -> String:
	return FileAccess.get_file_as_string(AUTOSAVE_NAME) if FileAccess.file_exists(AUTOSAVE_NAME) else ""


static func _keep_name(n: String) -> void:
	if n == _kept_name() and FileAccess.file_exists(AUTOSAVE_NAME):
		return
	var f := FileAccess.open(AUTOSAVE_NAME, FileAccess.WRITE)
	if f != null:
		f.store_string(n)
