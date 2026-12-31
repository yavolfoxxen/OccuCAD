# SPDX-License-Identifier: LGPL-2.1-or-later
extends SceneTree
## Sends WAV files to the voice module in place of the microphone.
## The text "?" means that the module must refuse the words.
## Use: godot --headless --path app --script res://voice/test/voice_test.gd -- <mode> <text that you expect> <wav> ...

class MockCad extends Node:
	signal state_changed(state: Dictionary)
	func get_state() -> Dictionary:
		return {"variables": [{"name": "width"}, {"name": "height"}, {"name": "length"}, {"name": "wall_thickness"}]}
	func exec(cmd: Dictionary) -> Dictionary:
		return {"ok": true, "value": 1.0} if cmd.cmd == "eval" else {"ok": false}

class MockMain extends Node:
	func note(text: String) -> void:
		print("Log: ", text)

var _answer: Variant = null
var _partials := 0
var _longest_frame := 0.0


func _initialize() -> void:
	_run.call_deferred()


func _run() -> void:
	var main := MockMain.new()
	main.name = "Main"
	root.add_child(main)
	var cad := MockCad.new()
	cad.name = "Cad"
	main.add_child(cad)
	var voice: Node = load("res://voice/voice_input.tscn").instantiate()
	main.add_child(voice)
	voice.result.connect(func(_m: String, t: String, v: Variant) -> void: _answer = v if v is Dictionary else t)
	voice.failed.connect(func(r: String) -> void: _answer = "FAILED: " + r)
	voice.partial.connect(func(_t: String) -> void: _partials += 1)
	voice.start_listening("number")
	var early: Variant = _answer
	var t := Time.get_ticks_msec()
	while not voice.is_available() and Time.get_ticks_msec() - t < 20000:
		await process_frame
	print("Load time: %d ms. Request before the load: %s" % [Time.get_ticks_msec() - t, early])
	var args := OS.get_cmdline_user_args()
	var errors := 0
	for i in range(0, args.size() - 2, 3):
		var got: Variant = await _say(voice, args[i], args[i + 2])
		var text: String = "%s,%s,%s" % [got.id, got.name, got.expr] if got is Dictionary else str(got)
		var ok := text == args[i + 1] or (args[i + 1] == "?" and text.begins_with("FAILED"))
		errors += 0 if ok else 1
		print("%s: %s" % ["ok" if ok else "ERROR, expected " + args[i + 1], text])
	# Silence must give an error text and must stop the microphone.
	voice._begin("number", 48000, false)
	_answer = null
	while _answer == null:
		var quiet := PackedFloat32Array()
		quiet.resize(4800)
		voice._add_sound(quiet)
		await process_frame
	print("Silence: ", _answer)
	errors += 0 if str(_answer).begins_with("FAILED") and not voice.is_listening() else 1
	# A result after a cancel must not arrive.
	_answer = null
	if args.size() >= 3:
		voice._begin("number", 48000, false)
		voice._add_sound(_read(args[2]))
		voice.stop_listening()
		voice.cancel()
		for k in 60:
			await create_timer(0.01).timeout
		errors += 0 if _answer == null else 1
	print("Early results: %d. Longest frame: %.1f ms. Errors: %d" % [_partials, _longest_frame, errors])
	main.queue_free()
	await process_frame
	quit(1 if errors else 0)


func _read(path: String) -> PackedFloat32Array:
	var data := FileAccess.get_file_as_bytes(path)
	var out := PackedFloat32Array()
	for i in range(44, data.size() - 1, 2):
		out.append(data.decode_s16(i) / 32768.0)
	return out


func _say(voice: Node, mode: String, path: String) -> Variant:
	var rate := FileAccess.get_file_as_bytes(path).decode_s32(24)
	var sound := _read(path)
	for i in rate * 2:
		sound.append(randf_range(-0.001, 0.001))
	_answer = null
	voice._begin(mode, rate, false)
	var block := rate / 30
	var at := 0
	while _answer == null:
		var t := Time.get_ticks_usec()
		if voice.is_listening() and at < sound.size():
			voice._add_sound(sound.slice(at, at + block))
			at += block
		await process_frame
		_longest_frame = maxf(_longest_frame, (Time.get_ticks_usec() - t) / 1000.0)
	return _answer
