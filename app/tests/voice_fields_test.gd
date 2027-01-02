# SPDX-License-Identifier: LGPL-2.1-or-later
## Tests which number a spoken number changes. It calls the functions directly, with the core.
## It uses no speech, and it does not simulate the headset, the hands or the controllers.
## Run: godot --headless --path app -s res://tests/voice_fields_test.gd
extends "res://tests/sketch_tools_test.gd"

const VoiceFields := preload("res://vr/voice_fields.gd")
const Keypad := preload("res://vr/keypad.gd")
const Table := preload("res://vr/table.gd")
const MeshEditor := preload("res://mesh/mesh_editor.gd")
const PartShell := preload("res://tests/part_shell.gd")


## The interface for a sketch, with the real number pad.
class PadShell extends Shell:
	var keypad := Keypad.new()
	var table := Table.new()
	var pushed := ""
	func editor() -> Object:
		return sketch
	func ask(title: String, value: String, done: Callable, unit: String = "mm", cancel: Callable = Callable(), name_: bool = false) -> void:
		keypad.open(title, value, done, cancel, unit, name_)
	func offer(title: String, value: String, done: Callable, unit: String = "mm", confirm: bool = false) -> void:
		ask(title, value, done, unit)
		keypad.optional = true
		keypad.confirm = confirm
	func ask_live(title: String, value: String, make: Callable, unit: String = "mm") -> void:
		ask(title, value, func(e: String) -> void: exec(make.call(e)), unit)
	func _on_table(id: String) -> void:
		pushed = id


var sh: PadShell


func run() -> void:
	if not ClassDB.can_instantiate("VrCad"):
		print("FAIL: the core library is not loaded")
		quit(1)
		return
	for t: String in ["pad", "table", "shape", "tools", "polygon", "copies", "dimension", "mesh", "part", "answers", "sizes", "draw", "modes"]:
		sh = PadShell.new()
		ui = sh
		sh.cad = ClassDB.instantiate("VrCad")
		for n: Node in [sh.cad, sh.keypad, sh.table]:
			sh.add_child(n)
		root.add_child(sh)
		ed = sh.sketch
		ed.ui = sh
		ed.view = SketchView.new()
		sh.add_child(ed.view)
		sh.pictures.ui = sh
		sh.exec({"cmd": "sketch.begin", "plane": "XY"})
		ed.begin(sh.active)
		await call("t_" + t)
		sh.queue_free()
	print("voice_fields_test: %d checks, %d failures" % [count, fails])
	quit(1 if fails > 0 else 0)


## The same steps as for a spoken number without a tool.
func say(e: String) -> bool:
	return VoiceFields.use(sh.keypad, VoiceFields.find(sh), e)


func mode() -> String:
	return VoiceFields.mode(sh.keypad, VoiceFields.find(sh))


func sizes(type: String) -> Array:
	return constraints(type).map(func(k: Dictionary) -> String: return str(k["expr"]))


func t_pad() -> void:
	var got: Array[String] = []
	var done := func(e: String) -> void: got.append(e)
	check(mode() == "command" and not say("20"), "without a number, only commands are possible")
	sh.ask("Size", "5", done)
	check(mode() == "value", "an open number pad gets a number, okay or cancel")
	check(say("20") and sh.keypad.visible and got.is_empty() and sh.keypad.text == "20", "the user sees the number before it has an effect")
	sh.keypad.key("ok")
	check(got == ["20"] and not sh.keypad.visible, "okay accepts the number: %s" % [got])
	sh.ask("Name", "a", done, "", Callable(), true)
	check(mode() == "name" and not say("20") and sh.keypad.text == "a", "a letter pad does not get a number")
	sh.keypad.close()
	sh.offer("Size", "5", done)
	check(mode() == "size" and say("30") and got[-1] == "30" and not sh.keypad.visible, "a pad for a new shape accepts the number immediately")
	sh.offer("Set x?", "5", done, "", true)
	check(mode() == "size" and say("40") and sh.keypad.visible and got.size() == 2, "a pad with a question waits for okay")


func t_table() -> void:
	for id: String in ["size:length", "place:1", "pipe_at:0:2", "value:wall", "pvar:w", "percent", "density", "plate:x", "plate:copies:4", "joint:angle0:3", "joint:value:2", "pic:width", "pic_real:2", "screw:"]:
		check(VoiceFields.is_number(id), "%s opens the number pad" % id)
	for id: String in ["", "close", "sizes:4", "name:size", "plate:size:2", "plate:more:1", "plate", "joint:flip:2", "pic:turn", "option:through", "drop:value", "screw:M3:normal"]:
		check(not VoiceFields.is_number(id), "%s does not open the number pad" % id)
	sh.table.show_rows("Table", [[{"id": "size:length", "text": "20 mm", "w": 0.5}, {"id": "drop:w", "text": "Delete", "w": 0.5}]], [])
	var item := func(id: String) -> int: return sh.table.items.find(sh.table.find(id))
	sh.table.hover = item.call("size:length")
	var field := VoiceFields.find(sh)
	sh.table.hover = -1   # The pointer moves while the user speaks.
	check(field.is_valid(), "the pointer is on a number")
	field.call()
	check(sh.pushed == "size:length", "the cell below the pointer at the start of the words gets the number")
	sh.table.hover = item.call("drop:w")
	check(mode() == "command", "the button Delete is not a number")


func t_shape() -> void:
	ed.set_tool("circle")
	check(mode() == "command", "before the first point of the first circle there is no number")
	ed._place(at(0, 0))
	ed.cursor = at(9, 0)
	check(mode() == "size" and say("20") and sh.keypad.visible, "after the first point, a number opens the pad")
	sh.keypad.key("ok")
	check(sizes("diameter") == ["20"], "the circle has the spoken diameter: %s" % [sizes("diameter")])
	check(ui.errors.is_empty(), "no errors: %s" % [ui.errors])
	sh.keypad.close()
	ed.set_tool("rect")
	ed._place(at(50, 0))
	ed.cursor = at(70, 12)
	check(say("40") and sh.keypad.title == "Width", "a rectangle asks for its width first")
	sh.keypad.key("ok")
	check(mode() == "value" and sh.keypad.title == "Height", "then it asks for its height")
	say("25")
	sh.keypad.key("ok")
	var l := sizes("distance")
	l.sort()
	check(l == ["25", "40"], "the rectangle has the two spoken sizes: %s" % [l])


## A tool must show a number field exactly when its number pad opens.
func t_tools() -> void:
	line(Vector2(0, 0), Vector2(10, 0))
	for tool: String in SketchEditor.DRAW:
		if tool in ["polygon", "linear2d", "text"] or tool.begins_with("picture"):
			continue
		for n in range(1, (SketchEditor.DRAW[tool] as Array).size()):
			ed.set_tool(tool)
			ed.selection.assign([{"geo": 1, "pos": 0}] if tool in SketchEditor.COPIES else [])
			ed.tool = tool
			ed.placed = []
			for p: Dictionary in [at(0, 0), at(30, 0), at(30, 30)].slice(0, n):
				ed.placed.append(p)
			ed.cursor = at(20, 20)
			var field := ed.number_field()
			sh.keypad.close()
			if tool != "spline":   # Here, the push of the thumbstick completes the curve.
				ed.next()
				check(field.is_valid() == sh.keypad.visible, "%s after %d points: number field %s, number pad %s" % [tool, n, field.is_valid(), sh.keypad.visible])
			else:
				check(not field.is_valid(), "a spline has no number")
			sh.keypad.close()
			ed.placed = []


func t_polygon() -> void:
	ed.set_tool("polygon")
	check(say("8") and sh.keypad.visible, "a number sets the sides")
	sh.keypad.key("ok")
	check(ed.sides == 8, "the polygon has 8 sides: %d" % ed.sides)
	for e: String in ["2", "25", "7.5"]:
		say(e)
		sh.keypad.key("ok")
		check(ed.sides == 8, "%s is not a correct number of sides" % e)


func t_copies() -> void:
	var g := line(Vector2(0, 0), Vector2(10, 0))
	ed.selection.assign([{"geo": g, "pos": 0}])
	ed.set_tool("linear2d")
	say("5")
	sh.keypad.key("ok")
	check(ed.copies == 5, "before the first point, a number sets the copies: %d" % ed.copies)
	ed._place(at(0, 0))
	ed.cursor = at(0, 9)
	check(say("20") and sh.keypad.title == "Distance between copies", "after the first point, a number sets the distance: %s" % sh.keypad.title)


func t_dimension() -> void:
	var g := line(Vector2(0, 0), Vector2(10, 0))
	var k: int = ui.exec({"cmd": "sketch.constrain", "type": "distance", "a": {"geo": g, "pos": 0}, "expr": "10"}).get("constraint", 0)
	check(k != 0, "the dimension is ready: %s" % [ui.errors])
	ed.set_tool("select")
	ed.selection.clear()
	ed.hover = null
	check(mode() == "command", "without a dimension, there is no number")
	ed.hover = {"constraint": k}
	check(say("30") and sh.keypad.visible, "a number changes the dimension below the pointer")
	sh.keypad.key("ok")
	check(sizes("distance") == ["30"], "the dimension has the spoken value: %s" % [sizes("distance")])
	ed.hover = null
	ed.selection.assign([{"constraint": k}])
	check(say("35"), "a number changes the selected dimension")
	sh.keypad.cancel()
	check(sizes("distance") == ["30"], "cancel keeps the value")
	var new := line(Vector2(0, 20), Vector2(10, 20))
	ed.selection.assign([{"geo": new, "pos": 0}])
	check(say("45") and sh.keypad.visible, "a number makes a dimension for the selected line")
	sh.keypad.key("ok")
	check(sizes("distance") == ["30", "45"], "the line has the new dimension: %s" % [sizes("distance")])
	ed.selection.assign([{"geo": new, "pos": 0}])
	check(say("50") and sh.keypad.title == "New value", "a second number changes this dimension: %s" % sh.keypad.title)
	sh.keypad.key("ok")
	check(sizes("distance") == ["30", "50"], "the line has the new value: %s" % [sizes("distance")])
	ed.selection.assign([{"geo": -1, "pos": 0}])
	check(mode() == "command", "an axis has no number")
	ui.exec({"cmd": "sketch.constrain", "type": "horizontal", "a": {"geo": g, "pos": 0}})
	for c: Dictionary in constraints("horizontal"):
		ed.selection.assign([{"constraint": int(c["id"])}])
		check(mode() == "command", "a constraint without a size has no number")


func t_mesh() -> void:
	var m := MeshEditor.new()
	check(not m.number_field().is_valid(), "without a pull, a mesh has no number")
	m._pull = {"value": 1.0}
	check(m.number_field().is_valid(), "the pull has a number")
	m._pull = {}
	m.tool = "mesh_loop_cut"
	check(m.number_field().is_valid(), "the number of cuts is a number")


func t_part() -> void:
	var p := PartShell.new()
	p.start(root)
	var base := int(p.exec({"cmd": "sketch.begin", "plane": "XY"})["sketch"])
	p.exec({"cmd": "sketch.add", "kind": "rect", "points": [[0, 0], [40, 30]]})
	p.exec({"cmd": "sketch.close"})
	var pad := int(p.exec({"cmd": "feature.add", "type": "pad", "sketch": base, "length": "10"})["feature"])
	await p.ready_()
	check(not p.part.number_field().is_valid(), "without an arrow, the part has no number")
	p.part.handle.show_feature(pad)
	check(p.part.handle.valid and p.part.number_field().is_valid(), "the arrow of a feature has a number")
	p.part.tool = "pad"
	p.part.step = 1
	check(p.part.want() == "pull" and p.part.number_field().is_valid(), "the pull has a number")
	p.part.length = 10.0
	p.part.number_field().call()
	check(p.pad.get("title", "") == "Length", "the pull opens the pad for its length: %s" % [p.pad])
	p.part.step = 0
	check(not p.part.number_field().is_valid(), "the selection of a sketch has no number")
	p.part.cancel()
	# A box with three spoken sizes, and one without its second size
	for s: Array in [["60", "40", "20"], ["60", "", "20"]]:
		p.part.spoken = s[0]
		p.part.spoken2 = s[1]
		p.part.spoken3 = s[2]
		p.pad = {}
		p.part.action("box")
		p.part._take({"kind": "place", "p": Vector3(100, 0, 0), "body": 0, "top": false})
		if s[1] == "":
			check(p.part.want() == "y" and p.pad.get("title", "") == "Size Y", "the app asks for the missing size: %s %s" % [p.part.want(), p.pad])
			p.answer("15")
		check(p.part.tool == "select" and p.pad.is_empty(), "the box is complete")
		var f: Dictionary = p.state["features"][-1]
		check([f["type"], f["x"], f["y"], f["z"]] == ["box", "60", s[1] if s[1] != "" else "15", "20"], "the sizes of the box: %s" % f)
	check(p.part.spoken + p.part.spoken2 + p.part.spoken3 == "", "no size stays for the next tool")
	p.queue_free()


## The answers of the voice module, with the full interface. There is no movement and no frame.
func t_answers() -> void:
	var cad := ClassDB.instantiate("VrCad") as Node
	root.add_child(cad)
	var v: Node = load("res://vr/vr_root.tscn").instantiate()
	v.simulated = true   # Do not read the controllers.
	root.add_child(v)
	v.set_process(false)
	v.setup(cad)
	v.exec({"cmd": "var.set", "name": "w", "expr": "40"})
	var w := func() -> String: return str(cad.get_state()["variables"][0]["expr"])
	var number := func(e: String) -> Dictionary: return {"id": "value", "name": "", "expr": e, "expr2": ""}
	v.spoken._field = v._on_table.bind("value:w")
	v.spoken._on_voice("size", "fifty", number.call("50"))
	check(v.keypad.visible and v.keypad.text == "50", "the pad shows the spoken number")
	v.spoken._on_voice("value", "sixty", number.call("60"))
	check(v.keypad.text == "60", "a second number replaces the first one")
	v.spoken._on_voice("value", "okay", {"id": "ok", "name": "", "expr": "", "expr2": ""})
	check(not v.keypad.visible and w.call() == "60", "okay changes the variable: %s" % w.call())
	v.spoken._on_voice("size", "one over zero", number.call("1 / 0"))
	v.spoken._on_voice("value", "okay", {"id": "ok", "name": "", "expr": "", "expr2": ""})
	check(v.keypad.visible and w.call() == "60" and "Say it again" in v._toast, "okay does not accept an incorrect value, and the user sees the reason")
	v.keypad.cancel()
	v.spoken._on_voice("size", "seventy", number.call("70"))
	v.spoken._on_voice("value", "cancel", {"id": "cancel", "name": "", "expr": "", "expr2": ""})
	check(not v.keypad.visible and w.call() == "60", "cancel keeps the value: %s" % w.call())
	v.spoken._field = Callable()
	v.spoken._on_voice("size", "seventy", number.call("70"))
	check(not v.keypad.visible and w.call() == "60", "without a field, a number has no effect")
	v.spoken._on_voice("size", "set w to eighty", {"id": "var.set", "name": "w", "expr": "80", "expr2": ""})
	check(v.keypad.visible and v.keypad.confirm, "a command operates in the mode size")
	v.spoken._on_voice("size", "okay", {"id": "ok", "name": "", "expr": "", "expr2": ""})
	check(w.call() == "80", "okay accepts the variable: %s" % w.call())
	v.spoken._on_voice("command", "box sixty by forty by twenty", {"id": "box", "name": "", "expr": "60", "expr2": "40", "expr3": "20"})
	check(v.part.tool == "box" and [v.part.spoken, v.part.spoken2, v.part.spoken3] == ["60", "40", "20"], "the tool gets three sizes")
	v.queue_free()
	cad.queue_free()


## An editor with a shape in progress. It keeps the sizes that it gets.
class ShapeEditor extends RefCounted:
	var names: Array = ["length", "angle"]
	var pad := false
	var works := true
	var got: Array = []
	func size_names() -> Array:
		return names
	func use_sizes(list: Array) -> bool:
		got = list
		return works
	func size_pad() -> bool:
		return pad


class ShapeShell extends PadShell:
	var shape := ShapeEditor.new()
	func editor() -> Object:
		return shape


func t_sizes() -> void:
	var s := ShapeShell.new()
	for n: Node in [s.keypad, s.table]:
		s.add_child(n)
	var mode_now := func() -> String: return VoiceFields.mode(s.keypad, VoiceFields.find(s), VoiceFields.sizes(s))
	var both := [{"name": "", "expr": "10 mm"}, {"name": "angle", "expr": "45"}]
	var one := [{"name": "", "expr": "20"}]
	check(mode_now.call() == "shape" and VoiceFields.use_sizes(s, Callable(), both) and s.shape.got == both, "a shape in progress gets its sizes: %s" % [s.shape.got])
	check(VoiceFields.use_sizes(s, Callable(), one) and s.shape.got == one, "a shape in progress gets one size")
	var got: Array[String] = []
	s.offer("Length", "5", func(e: String) -> void: got.append(e))
	check(mode_now.call() == "shape" and VoiceFields.use_sizes(s, Callable(), one) and got == ["20"], "after a line, one number is for the open pad: %s" % [got])
	s.offer("Length", "5", func(e: String) -> void: got.append(e))
	s.shape.got = []
	check(VoiceFields.use_sizes(s, Callable(), both) and s.shape.got == both and not s.keypad.visible, "two sizes are for the next line")
	s.ask("Height", "5", func(_e: String) -> void: pass)
	check(mode_now.call() == "value", "a pad that waits for a value has priority")
	s.shape.pad = true
	check(mode_now.call() == "pad_sizes" and VoiceFields.use_sizes(s, Callable(), both) and not s.keypad.visible, "the pad of a tool gets the sizes")
	s.ask("Height", "5", func(_e: String) -> void: pass)
	s.shape.works = false
	check(not VoiceFields.use_sizes(s, Callable(), both) and s.keypad.visible and s.keypad.title == "Height", "the pad stays open if the tool cannot use the sizes")
	check(VoiceFields.use_sizes(s, Callable(), one) and s.keypad.text == "20" and s.keypad.visible, "one number goes to the pad")
	s.ask("Name", "a", func(_e: String) -> void: pass, "", Callable(), true)
	check(mode_now.call() == "name", "a letter pad gets a name")
	s.keypad.close()
	s.shape.names = []
	s.shape.got = []
	check(mode_now.call() == "command" and not VoiceFields.use_sizes(s, Callable(), both) and s.shape.got.is_empty(), "without a shape, the sizes have no effect")
	s.free()


## The full way from the voice module to the sketch, without speech
func t_draw() -> void:
	ed.set_tool("line")
	check(mode() == "command" and VoiceFields.sizes(sh).is_empty(), "before the first point, only commands")
	ed._place(at(0, 0))
	ed.cursor = at(9, 0)
	var both := [{"name": "", "expr": "10 mm"}, {"name": "angle", "expr": "45"}]
	check(VoiceFields.mode(sh.keypad, VoiceFields.find(sh), VoiceFields.sizes(sh)) == "shape" and VoiceFields.use_sizes(sh, VoiceFields.find(sh), both), "a line with a length and an angle")
	check(sizes("distance") == ["10 mm"] and sizes("angle") == ["45"], "the dimensions of the line: %s %s" % [sizes("distance"), sizes("angle")])
	ed._place(at(30, 7))
	check(sh.keypad.visible and sh.keypad.optional, "after the next line, the pad for its length is open")
	check(VoiceFields.use_sizes(sh, VoiceFields.find(sh), [{"name": "", "expr": "25"}]) and sizes("distance").has("25") and ed.view.lines.size() == 2, "one number is for this pad")
	check(VoiceFields.use_sizes(sh, VoiceFields.find(sh), both) and ed.view.lines.size() == 3 and not sh.keypad.visible, "two sizes are for the next line")
	check(ui.errors.is_empty(), "no errors: %s" % [ui.errors])
	# The user pushed the thumbstick in, and the pad for the width is open.
	sh.keypad.close()
	ed.set_tool("rect")
	ed._place(at(100, 0))
	ed.cursor = at(110, 10)
	ed.next()
	check(VoiceFields.mode(sh.keypad, VoiceFields.find(sh), VoiceFields.sizes(sh)) == "pad_sizes", "the pad of a shape accepts all sizes")
	var box := [{"name": "", "expr": "40"}, {"name": "", "expr": "20"}]
	check(VoiceFields.use_sizes(sh, VoiceFields.find(sh), box) and not sh.keypad.blocks() and sizes("distance").has("40") and sizes("distance").has("20"), "a width and a height at the pad: %s" % [sizes("distance")])


## The interface in the sculpture or in the part
class ModeShell extends Node3D:
	class Scan extends RefCounted:
		func colored() -> bool:
			return false
	class NoMesh extends RefCounted:
		var active := false
	var mode: Object
	var mesh := NoMesh.new()
	var active := 0
	var scan := Scan.new()
	var keypad := Keypad.new()
	var state := {}
	var said: Array = []
	var did: Array = []
	var _toast_t := 0.0
	func added_mode() -> Object:
		return mode
	func _also() -> Array:
		return ["files", "save"]
	func toast(t: String, _bad := false) -> void:
		said.append(t)
		_toast_t = 1.0
	func action(id: String) -> void:
		did.append(id)
	func exec(c: Dictionary) -> Dictionary:
		did.append(c["cmd"])
		return {"ok": true}


## A word of the part in a mode: the app tells how to close the mode.
func t_modes() -> void:
	var m := ModeShell.new()
	m.mode = load("res://sculpt/sculpt_editor.gd").new()
	var v: Object = load("res://vr/voice_commands.gd").new()
	v.ui = m
	var l: Dictionary = v._phrases()
	check(l["fillet"] == "elsewhere" and l["files"] == "files" and l["undo"] == "undo", "the words of the part are known in the sculpture")
	check(l["smooth"] == "clay_smooth" and l["clay"] == "clay_add" and l["delete"] == "say_delete" and l["done"] == "clay_done" and l["new sculpture"] == "say_new", "the words of the sculpture have priority")
	v.voice_command("fillet", l["fillet"], "", "")
	check(m.did.is_empty() and m.said == ["\"fillet\" does not operate here. Say \"finish sculpture\" first."], "the text: %s" % [m.said])
	v.voice_command("delete all", l["delete all"], "", "")
	check(m.did == ["say_delete"], "delete in the sculpture")
	m.mode = null
	m.did.clear()
	l = v._phrases()
	check(l["delete"] == "delete" and l["fillet"] == "fillet", "the words of the part")
	v.voice_command("delete sculpture", l["delete sculpture"], "", "")
	check(m.did.is_empty(), "without a sculpture, nothing changes")
	m.state = {"sculptures": [{"id": 3}]}
	v.voice_command("delete sculpture", l["delete sculpture"], "", "")
	check(m.did == ["sculpture.delete"], "delete the only sculpture in the part")
	m.keypad.queue_free()
	m.queue_free()
