# SPDX-License-Identifier: LGPL-2.1-or-later
# What the app does with the spoken words: it starts a tool, or it puts a number or a name in a field.
# The voice module (app/voice) changes the sound into words. voice_fields.gd finds the number that the user wants to change.
# Other files use ui.voice_command().
extends RefCounted

const U := preload("util.gd")
const Actions := preload("actions.gd")
const Keypad := preload("keypad.gd")
const PartEditor := preload("part_editor.gd")
const SketchEditor := preload("sketch_editor.gd")
const ScanEditor := preload("res://cloud/scan_editor.gd")
const ViewCube := preload("view_cube.gd")
const VoiceFields := preload("voice_fields.gd")
const VoiceTraining := preload("voice_training.gd")
const VoiceGuess := preload("voice_guess.gd")

const ELSEWHERE := "elsewhere"   # A command that does not operate in this mode
const SCULPTURE := {"delete sculpture": "clay_kill", "delete the sculpture": "clay_kill", "delete clay": "clay_kill", "edit sculpture": "clay_edit", "change sculpture": "clay_edit", "open sculpture": "clay_edit", "edit clay": "clay_edit"}

const TRAIN := {"voice training": "train_voice", "train my voice": "train_voice", "train the voice": "train_voice"}
const REFUSED := 3   # After this number of refused sounds in sequence, the app tells about the training.

var ui: Node3D:
	set(v):
		ui = v
		training.ui = v
		guess.ui = v
var training := VoiceTraining.new()
var guess := VoiceGuess.new()
var _refused := 0
var _listening := false    # The microphone is on.
var _talk := false         # The user holds the voice trigger.
var _field := Callable()   # Opens the number pad for the number that the user pointed to at the start of the words.
var _level := 0.0

func _voice(dt: float) -> void:
	if ui.voice == null:
		return
	guess.update(dt)
	if ui.off.trigger_down:   # If voice is not available, the module gives the reason with the signal "failed".
		_talk = true
		guess.close()   # One pull removes the guess and listens again.
		_field = VoiceFields.find(ui)   # The pointer can move while the user speaks.
		ui.voice.start_listening("command" if training.on() else VoiceFields.mode(ui.keypad, _field, VoiceFields.sizes(ui)))
	elif _talk and not ui.off.trigger_held:
		_talk = false
		ui.voice.stop_listening()
	ui._bar.visible = _listening
	if _listening:
		# The bar below the message shows the volume of the microphone.
		var b: Basis = ui._prompt.global_basis.orthonormalized()
		var at: Vector3 = ui._prompt.global_position - b.y * 0.035
		ui._bar.global_transform = Transform3D(b.scaled_local(Vector3(0.02 + 0.2 * _level, 1, 1)), at)
		ui._toast_t = maxf(ui._toast_t, dt * 2.0)

## The microphone needs a short time to start. Tell the user to speak only when it is ready.
func _on_listening(on: bool) -> void:
	_listening = on
	_level = 0.0
	if on:
		ui.toast("Speak now.")
		ui.tick(0.5, 0.05)

## The module refused the sound, or it cannot operate.
func _on_failed(reason: String) -> void:
	if training.on() and ui.voice.heard != "":
		training.hear(ui.voice.heard, "")
		return
	if ui.voice.heard != "":
		_refused += 1
		training.refused()
		if not ui.keypad.blocks() and guess.offer(ui.voice.heard, _guesses(), ui.voice.near):
			return
	if _refused >= REFUSED:
		_refused = 0
		reason += " If this occurs frequently, say \"voice training\", or push \"Help\", then \"Voice\"."
	ui.toast(reason, true)

func _on_voice(mode: String, text: String, value: Variant) -> void:
	_refused = 0
	if training.on():
		training.hear(ui.voice.heard, str(value["id"]) if value is Dictionary else "")
		return
	text = training.shown(text)
	var last: String = "" if guess.ids.is_empty() else guess.ids[0]
	guess.ids = []
	if last != "" and mode in ["command", "size", "shape"] and value is Dictionary and value["id"] == "ok":
		guess.accept(last)
		return
	if mode in ["value", "pad_sizes"] and value["id"] != "sizes":   # The number pad is open.
		if ui.keypad.blocks() and not ui.keypad.name_mode:
			match str(value["id"]):
				"cancel":
					ui.keypad.key("cancel")
				"ok":
					var title: String = ui.keypad.title
					if not ui.keypad.accepts():
						ui.toast("The value for \"%s\" is not correct. Say it again." % title, true)
					ui.keypad.key("ok")
				_:
					ui.keypad.enter(value["expr"], true)
		return
	if mode in ["shape", "pad_sizes"] and value["id"] == "sizes":
		ui._toast_t = 0.0
		if VoiceFields.use_sizes(ui, _field, value["sizes"]):
			if ui._toast_t <= 0.0:
				ui.toast("\"%s\"" % text)
		elif ui._toast_t <= 0.0:   # If not, the editor told the reason.
			ui.toast("The app cannot use these sizes now.", true)
		return
	if mode == "size" and value["id"] == "value":
		if VoiceFields.use(ui.keypad, _field, value["expr"]):
			ui.toast("\"%s\"%s" % [text, ". Say \"okay\", or push OK." if ui.keypad.blocks() or ui.keypad.visible and ui.keypad.confirm else ""])
		elif not _field.is_valid():   # If not, the tool told the reason.
			ui.toast("There is no number to change now.", true)
		return
	if not mode in ["command", "size", "shape"]:
		if ui.keypad.visible:
			if ui.keypad.free:   # The voice module gives a name, such as "part_two".
				text = text.replace("_", " ")
				text = text.left(1).to_upper() + text.substr(1)
			ui.keypad.enter(text, true)
		return
	var v: Dictionary = value if value is Dictionary else {"id": _phrases().get(text.to_lower(), "")}
	voice_command(text, str(v.get("id", "")), str(v.get("name", "")), str(v.get("expr", "")), str(v.get("expr2", "")), str(v.get("expr3", "")))

## A spoken command does the same as a selection on the wheel. expr is the size, if the user said one.
func voice_command(text: String, id: String, name_: String, expr: String, expr2: String = "", expr3: String = "") -> void:
	if ui.keypad.visible and ui.keypad.optional:
		if id == "ok" or (id == "dimension" and expr != ""):   # "okay", or "size twenty"
			if expr != "":
				ui.keypad.enter(expr, true)
			ui.toast("\"%s\"" % text)
			ui.keypad.key("ok")
			return
		if id == "cancel" and ui.keypad.confirm:
			ui.keypad.cancel()
			return
	match id:
		"":
			ui.toast("No command agrees with \"%s\". \"Help\", then \"Tools\" shows the names." % text, true)
			return
		ELSEWHERE:
			ui.toast("\"%s\" does not operate here. Say \"%s\" first." % [text, (ui.added_mode().LIST[ui.added_mode().END]["label"] as String).to_lower()], true)
			return
		"train_voice":
			training.open()
			return
		"clay_kill", "clay_edit":
			_sculpture(id)
			return
		"var.set":   # The module can hear a wrong value. Thus the user must accept it.
			ui.offer("Set %s? Say \"okay\", or push OK." % name_, expr, func(e: String) -> void:
				if ui.exec({"cmd": "var.set", "name": name_, "expr": e}).get("ok", false):
					ui.toast("%s = %s" % [name_, e]), Keypad.VARIABLE, true)
			return
		"ok":
			if ui.active != 0:
				ui.sketch.next()
			elif ui.mesh.active:
				ui.mesh.accept()
			elif ui.added_mode() == null:
				ui.part.next()
		"cancel":
			ui._back(ui.main.grip.origin)
		"unlock_view", "lock_view":
			if ui.view.locked != (id == "lock_view"):
				ui._toggle_lock()
		_ when ui.added_mode() != null:
			ui._toast_t = 0.0
			ui.action(id)
			if ui.mesh.active and expr != "" and not ui.keypad.blocks():   # For example "extrude ten"
				ui.mesh.size(float(ui.cad.exec({"cmd": "eval", "expr": U.pad_input(expr, "mm") if id in ["mesh_extrude", "mesh_inset", "mesh_bevel"] else expr}).get("value", 0.0)))
			if expr != "" and ui.keypad.blocks():   # The tool asks for its size immediately.
				ui.keypad.enter(expr, true)
				ui.keypad.key("ok")
		_:
			if not Actions.LIST.has(id):
				ui.toast("No command agrees with \"%s\"." % text, true)
				return
			ui._toast_t = 0.0
			ui.finish_for(id)   # For example "extrude ten" in a sketch
			var uses := true
			if ui.active == 0:
				uses = PartEditor.STEPS.get(id, []).any(func(k: String) -> bool: return k == "pull" or PartEditor.ASK.has(k)) or id in ["move_faces", "split", "taper", "lid"]
				ui.part.spoken = expr if uses else ""
				ui.part.spoken2 = expr2 if uses else ""
				ui.part.spoken3 = expr3 if uses else ""
				ui.action(id)
			else:
				ui.action(id)
				if expr != "" and id == "dimension" and not ui.sketch._dim.is_empty():
					ui.sketch._ask_distance("distance", ui.sketch._dim)
				if expr != "" and ui.keypad.blocks():   # The tool asks for its size immediately.
					ui.keypad.enter(expr, true)
					ui.keypad.key("ok")
				elif ui.sketch.tool == id and (SketchEditor.SPOKEN_SIZE.has(id) or id in SketchEditor.CORNERS):
					ui.sketch.spoken = U.pad_input(expr, "mm")
					ui.sketch.spoken2 = expr2 if id == "line" else U.pad_input(expr2, "mm")   # A line has an angle.
				else:
					uses = false
			if expr != "" and not uses:
				ui.toast("%s does not use the spoken size now." % Actions.label(id), true)
	if ui._toast_t <= 0.0:
		ui.toast("\"%s\"" % text)

## "delete sculpture" and "edit sculpture" in the part. With more than one, the user selects it in the history.
func _sculpture(id: String) -> void:
	var all: Array = ui.state.get("sculptures", [])
	if all.is_empty():
		ui.toast("There is no sculpture in the part.", true)
	elif all.size() > 1:
		ui._show_table("history")
		ui.toast("Select the sculpture in this list.")
	elif id == "clay_edit":
		ui.links._on_clay_row(id, int(all[0]["id"]))
	elif ui.exec({"cmd": "sculpture.delete", "sculpture": all[0]["id"]}).get("ok", false):
		ui.toast("The sculpture is deleted. Push X to undo.")

## The commands that can be a guess: all that operate now
func _guesses() -> Dictionary:
	var out := _phrases()
	for k: String in out.keys():
		if out[k] in [ELSEWHERE, "ok", "cancel"] or training.words.has(k):
			out.erase(k)
	return out

func _phrases() -> Dictionary:
	var out := Actions.phrases(ui.active != 0)
	if ui.added_mode() != null:   # The words of the mode have priority. The app knows the other words also, so that it can tell where they operate.
		for k: String in out.keys():
			if not out[k] in ui._also() and not out[k] in ["undo", "redo", "ok", "cancel", "unlock_view"] and not ViewCube.SIDES.has(out[k]):
				out[k] = ELSEWHERE
		out.merge(ui.added_mode().phrases(), true)
	elif ui.active == 0:
		out.merge(SCULPTURE, true)
		if ui.scan.colored():
			var words := ScanEditor.phrases()
			for k: String in words:
				if words[k] == "scan_mark":
					out[k] = "scan_mark"
	out.merge(TRAIN)
	return training.add_to(out)
