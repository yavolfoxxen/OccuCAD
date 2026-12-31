# SPDX-License-Identifier: LGPL-2.1-or-later
# The lesson: a panel that guides the user through the first part, a plate with a hole.
# It does not keep its position in the lesson. It finds the step from the part, so Undo and mistakes cannot stop it.
extends "panel.gd"

const STEPS := 9
const DONE := 10
const PICTURE := Rect2(20, 74, 150, 186)

var ui: Node3D
var on := false
var step := 0                 # 1 to STEPS, or DONE.
var key := ""                 # Control in the picture: "trigger", "B", "stick", or "".
var tools: Array = []         # Tools that the wheel and the hand panel show with a frame.
var _text := ""
var _from := {}               # The step in the list of vr_root.gd that started the lesson.
var _before := {}             # The part before the lesson: {name, dirty, path, copy}. Empty: there was no part.

func start() -> void:
	if ui.active != 0 and not ui.exec({"cmd": "sketch.close"}).get("ok", false):
		return
	var before := {}
	if not ui.state.get("features", []).is_empty() or not ui.state.get("sculptures", []).is_empty() or not ui.state.get("variables", []).is_empty() or not (ui.state.get("scan", {}) as Dictionary).is_empty():
		var n: String = ui.part_name()
		before = {"name": n, "dirty": ui._dirty or n == "", "path": ui._path(n + ".vrcad"), "copy": ""}
		if before["dirty"]:   # Keep the changes in a file. Thus the part is safe also if the app stops.
			DirAccess.make_dir_recursive_absolute(ui.files_dir)
			before["copy"] = ui._free_name("before_lesson")
			before["path"] = ui._path(before["copy"] + ".vrcad")
			if not ui.exec({"cmd": "save", "path": before["path"]}).get("ok", false):
				return
	var from: Dictionary = ui._switch_start()
	if not ui.exec({"cmd": "new"}).get("ok", false):
		return
	ui._switch_end(from, "")
	ui.part.cancel()
	ui.view.locked = false
	ui.view.fit(Vector3.ZERO, 100.0, ui.head)   # The planes must be in front of the user.
	_before = before
	_from = from
	on = true
	step = 0
	visible = true
	update()

## Stops the lesson. back: open the part again that was open before the lesson.
func stop(back: bool) -> void:
	if back and not _before.is_empty():
		var b := _before
		var from: Dictionary = ui._switch_start()
		if ui.active != 0:
			ui.exec({"cmd": "sketch.close"}, true)
		if not ui.exec({"cmd": "load", "path": b["path"]}).get("ok", false):
			return
		if b["copy"] != "":
			DirAccess.remove_absolute(b["path"])
		_before = {}
		ui._switch_end(from, b["name"], b["dirty"])   # This also ends the lesson.
		ui.part.cancel()
		ui.fit()
		ui.toast("Your part is open again.")
	leave()

## Undo brought the part before the lesson back, so its copy is not necessary.
func undone(switch_: Dictionary) -> void:
	if on and is_same(switch_, _from):
		if _before.get("copy", "") != "":
			DirAccess.remove_absolute(_before["path"])
		_before = {}
	leave()

## The user renamed (or deleted: to is "") a file in the Files panel during the lesson.
func renamed(from: String, to: String) -> void:
	# The copy contains the changes that are not saved. The original file is a different file.
	if from != "" and str(_before.get("copy", "")) != "":
		if from == _before["copy"]:
			if to == "":
				_before = {}
			else:
				_before["copy"] = to
				_before["path"] = ui._path(to + ".vrcad")
		elif from == _before["name"]:
			_before["name"] = to
			if to == "":
				_before["dirty"] = true
		return
	for k: String in ["name", "copy"]:
		if from != "" and _before.get(k, "") == from:
			if to == "":
				_before = {}
				return
			_before[k] = to
			_before["path"] = ui._path(to + ".vrcad")

## The lesson ends, and the current part stays. The file with the part before the lesson also stays.
func leave() -> void:
	if not on:
		return
	on = false
	visible = false
	tools = []
	ui.wheel.set_marks(tools)
	if str(_before.get("copy", "")) != "":
		ui.toast("Your part before the lesson is in the Files panel: %s" % _before["copy"])
	_before = {}

func _key(k: String) -> String:
	return k if ui.main == ui.right else {"A": "X", "B": "Y", "X": "A"}.get(k, k)

func _features(type: String) -> Array:
	return ui.state.get("features", []).filter(func(f: Dictionary) -> bool: return f.get("type") == type)

## Call in each frame.
func update() -> void:
	if not on:
		return
	var s := _find()
	ui.wheel.set_marks(s[3])
	if s[0] == step and s[1] == _text and s[2] == key and s[3] == tools:
		return
	if s[0] > step and step > 0:
		ui.tick(0.6, 0.05)
	step = s[0]
	_text = s[1]
	key = s[2]
	tools = s[3]
	_layout()

## Gives [step, instruction, control, tools].
func _find() -> Array:
	var bad: Array = ui.state.get("features", []).filter(func(f: Dictionary) -> bool: return str(f.get("error", "")) != "")
	if not bad.is_empty():
		return [clampi(step, 1, STEPS), "This step has an error. Push %s to undo it." % _key("X"), "", ["undo"]]
	var solid: bool = not _features("pad").is_empty()
	if not _features("hole").is_empty() and ui.active == 0:
		return [DONE, "The plate with a hole is complete. To change a size, open the history. To move the model, hold the grip of the second hand.", "", ["history"]]
	if ui.active != 0:
		return _hole_sketch() if solid else _plate_sketch()
	var part: Object = ui.part
	var want: String = part.want()
	if part.tool == "new_sketch":
		if solid:
			return [6, "Point to the top face of the plate. Pull the trigger.", "trigger", []]
		return [2, "Point to one of the three planes. Pull the trigger.", "trigger", []]
	# A sketch without a pad or a hole on it.
	var free: Array = part.sketches.keys().filter(func(id: int) -> bool: return not part._used.has(id))
	if free.is_empty():
		var again := "Hold %s. Move the hand up to \"New sketch\". Release %s." % [_key("B"), _key("B")]
		return [6 if solid else 1, ("Now make the hole. " if solid else "") + again, "B", ["new_sketch"]]
	var tool := "hole" if solid else "pad"
	var n := 9 if solid else 5
	if part.tool != tool:
		if part.tool != "select":
			return [n, "This is a different tool. Push %s to stop it." % _key("B"), "B", []]
		if part.suggestions().has(tool):
			return [n, "Push \"%s\" on the hand panel." % Actions.label(tool), "trigger", [tool]]
		if part._selected_sketch() != 0:
			return [n, "The sketch is not correct for this step. Push %s to undo it." % _key("X"), "", ["undo"]]
		return [n, "Point to a line of the sketch. Pull the trigger to select it." if not solid else "Point to the point of the sketch. Pull the trigger to select the sketch.", "trigger", []]
	if ui.keypad.blocks():
		return [n, "Type the diameter, for example 5. Push OK." if want == "diameter" else "Type the length. Push OK.", "trigger", []]
	if want == "pull":
		if solid:
			return [n, "The hole goes through the full plate. Pull the trigger to accept it.", "trigger", []]
		return [n, "Move the hand to pull the plate to its length. Pull the trigger to accept.", "trigger", []]
	return [n, "Point to the sketch. Pull the trigger.", "trigger", []]

func _finish(n: int) -> Array:
	return [n, "The sketch is complete. Hold %s. Move the hand down to \"Finish sketch\". Release %s." % [_key("B"), _key("B")], "B", ["finish_sketch"]]

func _plate_sketch() -> Array:
	var sk: Object = ui.sketch
	if ui.keypad.blocks():
		return [3, "Type the %s of the plate, for example %s. Push OK." % ["height" if ui.keypad.title == "Height" else "width", "2" if U.inches else "40"], "trigger", []]
	if sk.view.closed and sk.placed.is_empty():
		return _finish(4)
	if not sk.view.lines.is_empty():
		return [3, "The shape is not closed. Push %s to undo it." % _key("X"), "", ["undo"]]
	if not sk.tool in ["rect", "rect_center"]:
		return [3, "Hold %s. Move the hand to \"Box\", then to \"Corner box\". Release %s." % [_key("B"), _key("B")], "B", ["rect"]]
	if sk.placed.is_empty():
		return [3, "Point to the grid. Pull the trigger to set the first corner.", "trigger", []]
	return [3, "Push the thumbstick in to type the size. As an alternative, pull the trigger at the opposite corner.", "stick", []]

func _hole_sketch() -> Array:
	var sk: Object = ui.sketch
	if not sk.view.hole_points().is_empty():
		return _finish(8)
	if sk.tool != "point":
		return [7, "Hold %s. Move the hand to \"Curve\", then to \"Point\". Release %s." % [_key("B"), _key("B")], "B", ["point"]]
	return [7, "Point to the position of the hole on the plate. Pull the trigger.", "trigger", []]

# --- Display ---

func _layout() -> void:
	items.clear()
	var end := step == DONE
	items.append({"rect": Rect2(20, 14, 400, 46), "text": "Lesson: complete" if end else "Lesson: step %d of %d" % [step, STEPS], "size": 26, "col": U.C_DIM, "align": 0})
	if end and not _before.is_empty():
		items.append({"id": "back", "rect": Rect2(330, 210, 200, 50), "text": "Open my part", "size": 24, "bg": Color("20734a")})
	if end:
		items.append({"id": "leave", "rect": Rect2(540, 210, 200, 50), "text": "Keep the plate", "size": 24, "bg": U.C_KEY})
	else:
		items.append({"id": "back", "rect": Rect2(580, 14, 160, 46), "text": "Stop", "size": 24, "bg": Color("4a3340")})
	var x := 20.0 if key == "" else PICTURE.end.x + 20
	var y := 78.0
	for l in ui.hand_panel._wrap(_text, 730.0 - x, 30):
		items.append({"rect": Rect2(x, y, 740 - x, 38), "text": l, "size": 30, "align": 0})
		y += 42
	setup(Vector2(760, 274))

func _paint(c: Control) -> void:
	super(c)
	if key == "":
		return
	# The controller of the first hand, from the front. The control for this step has a bright color.
	var m := 1.0 if ui.main == ui.right else -1.0
	var o := PICTURE.position + Vector2(PICTURE.size.x * 0.5, 74)
	var body := Color("33415a")
	var at := func(x: float, y: float) -> Vector2: return o + Vector2(x * m, y)
	var col := func(k: String) -> Color: return U.C_ACCENT if key == k else Color("55657d")
	c.draw_line(at.call(4, 30), at.call(22, 108), body, 44.0, true)
	c.draw_circle(at.call(22, 108), 22.0, body)
	c.draw_line(at.call(-22, -56), at.call(6, -56), col.call("trigger"), 22.0, true)
	c.draw_circle(at.call(0, 0), 52.0, body)
	c.draw_circle(at.call(-20, -8), 19.0, col.call("stick"))
	c.draw_circle(at.call(20, 14), 13.0, col.call("A"))
	c.draw_circle(at.call(24, -18), 13.0, col.call("B"))
	for k: Array in [["A", 20, 14], ["B", 24, -18]]:
		put(c, Rect2(at.call(k[1], k[2]) - Vector2(13, 13), Vector2(26, 26)), _key(k[0]), 19, Color("10151d") if key == k[0] else U.C_TEXT)
