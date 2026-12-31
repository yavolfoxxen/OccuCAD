# SPDX-License-Identifier: LGPL-2.1-or-later
## Start scene. It starts OpenXR, loads the modules and saves the document automatically.
extends Node3D

const VR_SCENE := "res://vr/vr_root.tscn"
const VOICE_SCENE := "res://voice/voice_input.tscn"
const AUTOSAVE := "user://autosave.vrcad"
const AUTOSAVE_DELAY := 2.0
## This file exists while the app calculates the restored document. If it exists at the start, that document stopped the app.
const RESTORE_MARK := "user://restore.mark"

@onready var cad: Node = $Cad
var _xr: XRInterface
var _save_timer := 0.0
var _changed := false


func _ready() -> void:
	_start_xr()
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
		if OS.has_feature("android"):
			# A PC can read this folder through USB. The app does not need a permission for it.
			var dir := "/storage/emulated/0/Android/data/io.github.occucad/files/parts"
			if DirAccess.make_dir_recursive_absolute(dir) == OK:
				vr.set("files_dir", dir)
		add_child(vr)
		vr.call("setup", cad, voice)
	else:
		push_error("The VR interface is not in this build")


func _restore() -> void:
	if not FileAccess.file_exists(AUTOSAVE):
		return
	if FileAccess.file_exists(RESTORE_MARK):
		DirAccess.rename_absolute(AUTOSAVE, AUTOSAVE + ".stopped")
		DirAccess.remove_absolute(RESTORE_MARK)
		push_warning("The app did not restore the last document, because it stopped the app before.")
		return
	FileAccess.open(RESTORE_MARK, FileAccess.WRITE).close()
	var r: Dictionary = cad.exec({"cmd": "load", "path": ProjectSettings.globalize_path(AUTOSAVE)})
	if not r.ok:
		# Keep the damaged file. A person can possibly repair it.
		DirAccess.rename_absolute(AUTOSAVE, AUTOSAVE + ".damaged")
		DirAccess.remove_absolute(RESTORE_MARK)
		push_warning("Autosave: " + str(r.error))


## The solids are ready, so the document is safe. Save it only now.
func _on_model_changed(_r: Dictionary) -> void:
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


func _process(delta: float) -> void:
	if _save_timer > 0.0:
		_save_timer -= delta
		if _save_timer <= 0.0:
			_autosave()


func _notification(what: int) -> void:
	# The headset can stop the app at any time after a pause.
	if what in [NOTIFICATION_APPLICATION_PAUSED, NOTIFICATION_WM_CLOSE_REQUEST, NOTIFICATION_APPLICATION_FOCUS_OUT] and _save_timer > 0.0:
		_save_timer = 0.0
		_autosave()


func _autosave() -> void:
	var r: Dictionary = cad.exec({"cmd": "save", "path": ProjectSettings.globalize_path(AUTOSAVE)})
	if not r.ok:
		push_warning("Autosave: " + str(r.error))
