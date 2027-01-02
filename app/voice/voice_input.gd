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

const Microphone := preload("microphone.gd")
const MODEL_FOLDER := "res://voice/model"
const PERMISSION := "android.permission.RECORD_AUDIO"
const START_NOISE := 0.002
const BLOCK := 0.02   # Length of the sound for one value of the volume, in seconds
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

## What the model heard in the last sound without the list of words, for the voice training. Do not write it to the log.
var heard := ""
## Command -> similarity of its meaning to the refused words, 0 to 1. Empty without the meaning model.
var near := {}

var _engine: RefCounted
var _mic := Microphone.new()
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
var _loud := 0.0     # Largest volume of the sound, for the log.
var _frame_at := 0   # Time of the last frame, in microseconds.
var _longest := 0.0  # Longest frame from the start of the words to the answer, in milliseconds.
var _busy := false   # From the start of the words to the answer.
var _after := 0.0    # Time to measure the frames after the answer, in seconds.


func _ready() -> void:
	get_tree().on_request_permissions_result.connect(_on_permission)
	if ClassDB.class_exists(&"OccuVoiceEngine"):
		_engine = ClassDB.instantiate(&"OccuVoiceEngine")
		_engine.start(MODEL_FOLDER, threads)
	_find_cad.call_deferred()


func _exit_tree() -> void:
	cancel()
	_mic.stop()


## True when the model is ready.
func is_available() -> bool:
	return _engine != null and _engine.get_state() == 1


func is_listening() -> bool:
	return _listening


## Modes: "number", "name", "command", "value" (a number, "okay" or "cancel"), "size" (a command, or a number alone),
## "shape" (a command, or one to three sizes of the shape or the tool in progress) and "pad_sizes" ("value" and one to three sizes).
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
	_mic.open()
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
	_busy = false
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
	heard = ""
	near = {}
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
	_busy = true
	_longest = 0.0
	_loud = 0.0


func _end() -> void:
	_listening = false
	if _use_microphone:
		_mic.close()
	level.emit(0.0)
	listening_changed.emit(false)


func _process(delta: float) -> void:
	if _engine == null:
		return
	if not _was_ready and _engine.get_state() == 1:
		_was_ready = true
		_note("Voice: the model is ready")
		ready_to_listen.emit()
	var now := Time.get_ticks_usec()
	if _busy and _frame_at > 0:
		_longest = maxf(_longest, (now - _frame_at) / 1000.0)
	elif _after > 0.0:
		_after -= delta
		if now - _frame_at > 30000:
			_note("Voice: a frame of %d ms after the answer" % ((now - _frame_at) / 1000.0))
	_frame_at = now
	for t: Array in _mic.take_times():
		_note("Voice: the microphone is %s after %d ms" % ["on" if t[0] else "off", t[1]])
	if _listening:
		_open += delta
		_read_microphone()
		_examine_time()
	_read_results()


func _read_microphone() -> void:
	if not _use_microphone:
		return
	var frames := _mic.read()
	if frames.is_empty():
		return
	_rate = int(AudioServer.get_input_mix_rate())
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
	# A slow picture gives much sound at one time. Short blocks keep the pauses between the words.
	var volume := 0.0
	var n := maxi(1, int(_rate * BLOCK))
	for start in range(0, mono.size(), n):
		var end := mini(start + n, mono.size())
		var energy := 0.0
		for i in range(start, end):
			energy += mono[i] * mono[i]
		volume = sqrt(energy / (end - start))
		var seconds := float(end - start) / _rate
		_time += seconds
		_loud = maxf(_loud, volume)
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
		if _open > 3.0 or _mic.state() == Microphone.BAD:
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
		_note("Voice: loudest %.4f, noise %.4f, longest frame %d ms" % [_loud, _noise, _longest])
		_busy = false
		_after = 2.0
		heard = r.get("heard", r.words)
		near = r.get("near", {})
		if not r.ok:   # Only the number of words, because the words are private.
			_note("Voice: refused with %d words" % r.words.split(" ", false).size())
			if r.loss >= 0.0:
				_note("Voice: the nearest phrase had a difference of %.1f" % r.loss)
		if not r.ok:
			failed.emit(TEXT_NO_SPEECH if r.words == "" else TEXT_NOT_CLEAR % r.words)
			return
		var value: Variant = null
		if _mode in ["command", "value", "size", "shape", "pad_sizes"]:   # The id of a number alone is "value". The id of a list of sizes is "sizes".
			value = {"id": r.command, "name": r.name, "expr": r.expr, "expr2": r.expr2, "expr3": r.expr3, "sizes": r.sizes}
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
