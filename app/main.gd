# SPDX-License-Identifier: LGPL-2.1-or-later
## Start scene. It starts OpenXR, loads the modules and saves the document automatically.
extends Node3D

const VR_SCENE := "res://vr/vr_root.tscn"
const VOICE_SCENE := "res://voice/voice_input.tscn"
const AUTOSAVE := "user://autosave.vrcad"
const AUTOSAVE_DELAY := 2.0

@onready var cad: Node = $Cad
var _xr: XRInterface
var _save_timer := 0.0


func _ready() -> void:
	_start_xr()
	if FileAccess.file_exists(AUTOSAVE):
		var r: Dictionary = cad.exec({"cmd": "load", "path": ProjectSettings.globalize_path(AUTOSAVE)})
		if not r.ok:
			# Keep the damaged file. A person can possibly repair it.
			DirAccess.rename_absolute(AUTOSAVE, AUTOSAVE + ".damaged")
			push_warning("Autosave: " + str(r.error))
	cad.state_changed.connect(func(_s: Dictionary) -> void: _save_timer = AUTOSAVE_DELAY)
	var voice: Node = null
	if ResourceLoader.exists(VOICE_SCENE):
		voice = (load(VOICE_SCENE) as PackedScene).instantiate()
		voice.name = "Voice"
		add_child(voice)
	if ResourceLoader.exists(VR_SCENE):
		var vr: Node = (load(VR_SCENE) as PackedScene).instantiate()
		add_child(vr)
		vr.call("setup", cad, voice)
	else:
		push_error("The VR interface is not in this build")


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
