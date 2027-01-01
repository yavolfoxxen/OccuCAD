# SPDX-License-Identifier: LGPL-2.1-or-later
class_name VoiceInput
extends Node
## Changes speech to numbers, variable names and commands. It uses no internet connection.
## Read app/voice/README.md for the interface.

signal ready_to_listen
signal listening_changed(listening: bool)  ## True when the first sound arrives. Tell the user to speak then.
signal level(value: float)  ## Volume from 0 to 1, for a microphone picture.
signal partial(text: String)
signal result(mode: String, text: String, value: Variant)
signal failed(reason: String)

const MODEL_FOLDER := "res://voice/model"
const PERMISSION := "android.permission.RECORD_AUDIO"
const START_NOISE := 0.002
const TEXT_NO_LIBRARY := "Voice entry is not available. The voice library is missing."
const TEXT_LOADING := "The voice model is not ready. Wait and try again."
const TEXT_PERMISSION := "The app cannot use the microphone. Give the permission in the headset settings."
const TEXT_NO_MICROPHONE := "The app cannot get sound from the microphone."
const TEXT_NO_SPEECH := "No speech was heard. Say it again."
const TEXT_NOT_CLEAR := "\"%s\" is not clear. Say it again."

## If true, listening stops when the user stops to speak.
@export var auto_stop := true
@export var silence_seconds := 1.2
@export var max_seconds := 12.0
@export var no_speech_seconds := 5.0
@export var partial_seconds := 0.5
## The microphone stays on for this time after stop_listening(), because users release the button too early.
@export var tail_seconds := 0.25
@export var threads := 2

var _engine: RefCounted
var _was_ready := false
var _listening := false
var _open := 0.0  # Time from the start of the microphone.
var _stop_at := -1.0
var _use_microphone := true
var _mode := ""
var _wait_mode := ""  # The mode to start when the user gives the permission.
var _id := 0
var _sound := PackedFloat32Array()
var _rate := 48000
var _time := 0.0
var _partial_at := 0.0
var _speech_at := -1.0
var _noise := START_NOISE
var _cad: Node
var _seconds := 0.0  # Length of the last sound.


func _ready() -> void:
	get_tree().on_request_permissions_result.connect(_on_permission)
	if ClassDB.class_exists(&"OccuVoiceEngine"):
		_engine = ClassDB.instantiate(&"OccuVoiceEngine")
		_engine.start(MODEL_FOLDER, threads)
	_find_cad.call_deferred()


func _exit_tree() -> void:
	cancel()


## True when the model is ready.
func is_available() -> bool:
	return _engine != null and _engine.get_state() == 1


func is_listening() -> bool:
	return _listening


## Modes: "number", "name", "command", "value" (a number, "okay" or "cancel") and "size" (a command, or a number alone).
func start_listening(mode: String) -> void:
	cancel()
	if _engine == null:
		failed.emit(TEXT_NO_LIBRARY)
		return
	if _engine.get_state() != 1:
		failed.emit(TEXT_LOADING if _engine.get_state() == 0 else _engine.get_error())
		return
	if OS.get_name() == "Android" and not PERMISSION in OS.get_granted_permissions():
		_wait_mode = mode
		OS.request_permission(PERMISSION)
		return
	if AudioServer.set_input_device_active(true) != OK:
		failed.emit(TEXT_NO_MICROPHONE)
		return
	# Remove the old sound from the buffer.
	AudioServer.get_input_frames(AudioServer.get_input_frames_available())
	_begin(mode, int(AudioServer.get_input_mix_rate()), true)


## Stops the microphone and calculates the result.
func stop_listening() -> void:
	_wait_mode = ""
	if not _listening:
		return
	if _use_microphone and _stop_at < 0.0:
		_stop_at = _open + tail_seconds
	else:
		_finish()


func _finish() -> void:
	_read_microphone()
	_end()
	_seconds = float(_sound.size()) / _rate
	_engine.request(_id, _mode, _sound, _rate, true)
	_sound = PackedFloat32Array()


## Stops the microphone. There is no result.
func cancel() -> void:
	_wait_mode = ""
	_id += 1
	if _engine != null:
		_engine.clear()
	if _listening:
		_end()
	_sound = PackedFloat32Array()


## Gives the names that the user can say in a value.
func set_variables(names: PackedStringArray) -> void:
	if _engine != null:
		_engine.set_variables(names)


## Replaces the list of commands. Key: spoken phrase. Value: command id.
func set_commands(phrases: Dictionary) -> void:
	if _engine != null:
		_engine.set_commands(phrases)


func _begin(mode: String, rate: int, use_microphone: bool) -> void:
	_mode = mode
	_rate = rate
	_use_microphone = use_microphone
	_id += 1
	_sound = PackedFloat32Array()
	_time = 0.0
	_partial_at = partial_seconds
	_speech_at = -1.0
	_noise = START_NOISE
	_open = 0.0
	_stop_at = -1.0
	_listening = true


func _end() -> void:
	_listening = false
	if _use_microphone:
		AudioServer.set_input_device_active(false)
	level.emit(0.0)
	listening_changed.emit(false)


func _process(delta: float) -> void:
	if _engine == null:
		return
	if not _was_ready and _engine.get_state() == 1:
		_was_ready = true
		_note("Voice: the model is ready")
		ready_to_listen.emit()
	if _listening:
		_open += delta
		_read_microphone()
		_examine_time()
	_read_results()


func _read_microphone() -> void:
	if not _use_microphone:
		return
	var count := AudioServer.get_input_frames_available()
	if count <= 0:
		return
	var frames := AudioServer.get_input_frames(count)
	var mono := PackedFloat32Array()
	mono.resize(frames.size())
	for i in frames.size():
		mono[i] = (frames[i].x + frames[i].y) * 0.5
	_add_sound(mono)


## Adds sound data. The tests use this function in place of the microphone.
func _add_sound(mono: PackedFloat32Array) -> void:
	if mono.is_empty():
		return
	if _sound.is_empty():
		listening_changed.emit(true)
	_sound.append_array(mono)
	var seconds := float(mono.size()) / _rate
	_time += seconds
	var energy := 0.0
	for v in mono:
		energy += v * v
	var volume := sqrt(energy / mono.size())
	# The noise value goes down quickly and up slowly, so it follows the quiet parts.
	_noise = volume if volume < _noise else lerpf(_noise, volume, minf(0.3 * seconds, 1.0))
	if volume > maxf(_noise * 3.0, 0.004):
		_speech_at = _time
	level.emit(clampf(volume * 8.0, 0.0, 1.0))


func _examine_time() -> void:
	if _stop_at >= 0.0:
		if _open >= _stop_at:
			_finish()
		return
	if _use_microphone and _sound.is_empty():
		if _open > 3.0:
			cancel()
			failed.emit(TEXT_NO_MICROPHONE)
		return
	if _speech_at < 0.0:
		if _time > no_speech_seconds:
			cancel()
			failed.emit(TEXT_NO_SPEECH)
		return
	if (auto_stop and _time - _speech_at > silence_seconds) or _time > max_seconds:
		_finish()
	elif _time > _partial_at:
		_partial_at = _time + partial_seconds
		_engine.request(_id, _mode, _sound, _rate, false)


func _read_results() -> void:
	while true:
		var r: Dictionary = _engine.take_result()
		if r.is_empty():
			return
		if r.id != _id:
			continue
		if not r.last:
			if _listening and r.words != "":
				partial.emit(r.words)
			continue
		_note("Voice: %d ms for %.1f s of sound, mode %s, %s" % [r.ms, _seconds, _mode, "accepted" if r.ok else "refused"])
		if not r.ok:
			failed.emit(TEXT_NO_SPEECH if r.words == "" else TEXT_NOT_CLEAR % r.words)
			return
		var value: Variant = null
		if _mode in ["command", "value", "size"]:   # The id of a number alone is "value".
			value = {"id": r.command, "name": r.name, "expr": r.expr, "expr2": r.expr2}
		elif _mode == "number":
			value = _evaluate(r.text)
		result.emit(_mode, r.text, value)


## Writes to the log of the app. Do not write the spoken words, because they are private.
func _note(text: String) -> void:
	var main := get_node_or_null(^"/root/Main")
	if main != null and main.has_method(&"note"):
		main.call(&"note", text)


func _evaluate(expr: String) -> Variant:
	if _cad != null:
		var answer: Dictionary = _cad.exec({"cmd": "eval", "expr": expr})
		if answer.get("ok", false):
			return answer.get("value")
	return null


func _find_cad() -> void:
	_cad = get_node_or_null(^"/root/Main/Cad")
	if _cad == null or not _cad.has_signal(&"state_changed"):
		return
	_cad.connect(&"state_changed", _on_state_changed)
	_on_state_changed(_cad.get_state())


func _on_state_changed(state: Dictionary) -> void:
	var names := PackedStringArray()
	for v: Dictionary in state.get("variables", []):
		names.append(v.name)
	set_variables(names)


func _on_permission(permission: String, granted: bool) -> void:
	if permission != PERMISSION or _wait_mode == "":
		return
	var mode := _wait_mode
	_wait_mode = ""
	if granted:
		start_listening(mode)
	else:
		failed.emit(TEXT_PERMISSION)
