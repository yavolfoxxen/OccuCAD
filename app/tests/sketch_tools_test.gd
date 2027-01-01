# SPDX-License-Identifier: LGPL-2.1-or-later
## Calls the functions of the sketch tools directly, with the core. It does not simulate the headset, the hands or the controllers.
## Run: godot --headless --path app -s res://tests/sketch_tools_test.gd
extends SceneTree

const SketchEditor := preload("res://vr/sketch_editor.gd")
const SketchView := preload("res://vr/sketch_view.gd")
const SketchPicture := preload("res://vr/sketch_picture.gd")
const PhotoTools := preload("res://photo/photo_tools.gd")


## The parts of the interface that the tools use. A number pad keeps its question until answer().
class Shell extends Node3D:
	var cad: Node
	var state := {}
	var active := 0
	var sketch := SketchEditor.new()
	var pictures := SketchPicture.new()
	var photo := PhotoTools.new()
	var part := {"sketches": {}, "bodies": {}}
	var pad := {}
	var errors: Array[String] = []
	var said := ""
	var depth := 0
	var fitted := false
	var shown := ""          # The last table

	func exec(c: Dictionary, quiet: bool = false) -> Dictionary:
		if c["cmd"] == "group.begin":
			depth += 1
			if depth > 1:
				return {"ok": true}
		elif c["cmd"] in ["group.end", "group.cancel"]:
			depth -= 1
			if depth > 0:
				sync()
				return {"ok": true}
		var r: Dictionary = cad.exec(c)
		if depth == 0:
			sync()
		if not r.get("ok", false) and not quiet:
			errors.append(r.get("error", ""))
		return r

	func sync() -> void:
		state = cad.get_state()
		active = int(state["active_sketch"])
		if active != 0:
			sketch.view.load_sketch(state["sketches"][str(active)])
			sketch.changed()

	func toast(t: String, _bad: bool = false) -> void:
		said = t

	func tick(_power: float, _time: float = 0.0) -> void:
		pass

	func fit() -> void:
		fitted = true

	func _show_table(kind: String, _place: bool = true) -> void:
		shown = kind

	func need(_id: String) -> String:
		return "need"

	func ask(title: String, value: String, done: Callable, _unit: String = "mm", _cancel: Callable = Callable(), _name: bool = false) -> void:
		pad = {"title": title, "value": value, "done": done}

	func offer(title: String, value: String, done: Callable, _unit: String = "mm", _confirm: bool = false) -> void:
		ask(title, value, done)

	func answer(t: String) -> void:
		var done: Callable = pad.get("done", Callable())
		pad = {}
		if done.is_valid():
			done.call(t)


var ui: Shell
var ed: SketchEditor
var count := 0
var fails := 0


func _initialize() -> void:
	create_timer(60.0).timeout.connect(func() -> void:
		print("FAIL: the test did not complete in 60 seconds")
		quit(1))
	run.call_deferred()


func run() -> void:
	if not ClassDB.can_instantiate("VrCad"):
		print("FAIL: the core library is not loaded")
		quit(1)
		return
	for t: String in ["size_of_wrong_shape", "typed_guide", "known_size", "axis", "axis_mark", "scale", "split", "stop_pull", "copies", "picture", "face"]:
		ui = Shell.new()
		ui.cad = ClassDB.instantiate("VrCad")
		ui.add_child(ui.cad)
		root.add_child(ui)
		ed = ui.sketch
		ed.ui = ui
		ed.view = SketchView.new()
		ui.add_child(ed.view)
		ui.pictures.ui = ui
		ui.photo.ui = ui
		ui.exec({"cmd": "sketch.begin", "plane": "XY"})
		ed.begin(ui.active)
		call("t_" + t)
		ui.queue_free()
	print("sketch_tools_test: %d checks, %d failures" % [count, fails])
	quit(1 if fails > 0 else 0)


func check(ok: bool, what: String) -> void:
	count += 1
	if not ok:
		fails += 1
		print("FAIL: ", what)


func at(x: float, y: float, ref: Variant = null, kind: int = 0) -> Dictionary:
	return {"p": Vector2(x, y), "ref": ref, "kind": kind}


func line(a: Vector2, b: Vector2) -> int:
	return int(ui.exec({"cmd": "sketch.add", "kind": "line", "points": [[a.x, a.y], [b.x, b.y]]})["ids"][0])


func constraints(type: String = "") -> Array:
	return ed.view.data.get("constraints", []).filter(func(k: Dictionary) -> bool: return type == "" or k["type"] == type)


## A typed size that makes no shape must not go to the shape before it.
func t_size_of_wrong_shape() -> void:
	for tool: String in ["line", "circle"]:
		ed.set_tool(tool)
		ed._place(at(0, 0))
		ed._place(at(30, 7))
		ed.set_tool(tool)
		ed._place(at(50, 50))
		ed.cursor = at(60, 50)
		ed.next()
		ui.answer("0.0005")
		check(constraints().is_empty(), "%s: the size went to a different shape: %s" % [tool, constraints()])


## A line with a typed length stays parallel to the line of the guide.
func t_typed_guide() -> void:
	var g := line(Vector2(0, 0), Vector2(30, 10))
	ed.set_tool("line")
	ed._place(at(0, 20))
	ed.cursor = at(30, 30)
	ed.cursor["guide"] = {"type": "parallel", "geo": g, "point": [30, 30]}
	ed.next()
	ui.answer("40")
	check(constraints("parallel").size() == 1 and constraints("distance").size() == 1, "the typed length keeps the guide: %s" % [constraints()])


## The sketch sets a size already. Then the app shows it as a reference, and gives no error.
func t_known_size() -> void:
	var g := line(Vector2(0, 0), Vector2(30, 0))
	ui.exec({"cmd": "sketch.constrain", "type": "distance", "a": {"geo": g, "pos": 0}, "expr": "30"})
	ed._ask_distance("distance", [{"geo": g, "pos": 1}, {"geo": g, "pos": 2}])
	ui.answer("30")
	check(ui.errors.is_empty() and constraints("distance").size() == 2 and ui.said.contains("reference"), "two points of a line with a length: %s %s" % [ui.errors, ui.said])
	ed.set_tool("rect")
	ed._place(at(100, 0))
	ed._place(at(150, 20))
	ui.exec({"cmd": "sketch.constrain", "type": "distance", "a": {"geo": int(ed._last_ids[2]), "pos": 0}, "expr": "50"})
	ui.answer("50")
	check(ui.errors.is_empty(), "the width of a box that has this size: %s" % [ui.errors])


## One axis has no length.
func t_axis() -> void:
	ed.set_tool("dimension")
	ed.selection = [{"geo": -1, "pos": 0}]
	ed._apply("dimension", ed.fit("dimension"))
	check(ui.pad.is_empty(), "the pad asks for the length of an axis: %s" % [ui.pad])


## The mark of a dimension to an axis is between the element and this axis.
func t_axis_mark() -> void:
	var g := line(Vector2(40, 10), Vector2(60, 40))
	for k: Array in [[-1, Vector2(40, 5)], [-2, Vector2(20, 10)]]:
		var at_: Vector2 = ed.view._dimension(preload("res://vr/util.gd").Ribbons.new(), "distance", [{"geo": g, "pos": 1}, {"geo": k[0], "pos": 0}] as Array[Dictionary], 0.01, Color.WHITE)
		check(at_.distance_to(k[1]) < 1.0, "the distance to axis %d is at %s" % [k[0], at_])
	# The line meets the Y axis at (0, -50). The angle is between the line and the Y axis.
	var a: Vector2 = ed.view._dimension(preload("res://vr/util.gd").Ribbons.new(), "angle", [{"geo": g, "pos": 0}, {"geo": -2, "pos": 0}] as Array[Dictionary], 0.01, Color.WHITE)
	var d := a - Vector2(0, -50)
	check(d.x > 0.0 and d.y > 0.0 and d.angle() > Vector2(40, 60).angle(), "the angle to the Y axis is at %s" % a)
	var b: Vector2 = ed.view._dimension(preload("res://vr/util.gd").Ribbons.new(), "angle", [{"geo": -2, "pos": 0}, {"geo": g, "pos": 0}] as Array[Dictionary], 0.01, Color.WHITE)
	check(a.distance_to(b) < 1e-3, "the sequence of the lines: %s %s" % [a, b])


## One typed size changes the full sketch, or only the selection.
func t_scale() -> void:
	var g := line(Vector2(5, 0), Vector2(25, 0))
	var h := line(Vector2(5, 20), Vector2(25, 20))
	var x := func(l: int) -> float: return (ed.view.lines[l] as PackedVector2Array)[-1].x
	ed.selection.clear()
	ed.action("scale2d")
	check(ed.tool == "scale2d", "the tool starts without a selection")
	ed._place(at(5, 0))
	ed._place(at(25, 0))
	ui.answer("50")
	check(absf(x.call(g) - 55.0) < 1e-3 and absf(x.call(h) - 55.0) < 1e-3, "all lines are longer: %s %s %s" % [x.call(g), x.call(h), ui.errors])
	check(ed.tool == "select", "the tool stops after the change")
	ed.selection = [{"geo": h, "pos": 0}]
	ed.action("scale2d")
	ed._place(at(5, 50))
	ed.next()
	ui.answer("0.5")
	check(absf(x.call(g) - 55.0) < 1e-3 and absf(x.call(h) - 30.0) < 1e-3, "only the selected line changes: %s %s %s" % [x.call(g), x.call(h), ui.errors])


## A line gets a new point, and the user can pull it.
func t_split() -> void:
	var g := line(Vector2(0, 0), Vector2(30, 0))
	ed.action("split2d")
	check(ed.tool == "split2d", "the tool starts")
	ed.cut(g, Vector2(10, 0.2))
	check(ui.errors.is_empty() and ed.view.lines.size() == 2 and ed.tool == "select", "two lines: %s %s" % [ed.view.lines.size(), ui.errors])
	check((ed.view.lines[g] as PackedVector2Array)[-1].distance_to(Vector2(10, 0)) < 1e-3, "the new point is on the line")
	check(constraints("coincident").size() == 1, "the two parts are connected")
	for tool: String in ["trim", "extend"]:
		ed.set_tool(tool)
		var h := line(Vector2(0, 50), Vector2(30, 50))
		line(Vector2(20, 40), Vector2(20, 60))
		ed.cut(h, Vector2(25, 50))
		check(ed.tool == tool, "%s stays on" % tool)


## B stops a pull. The line goes back, and there is no new undo step.
func t_stop_pull() -> void:
	check(not ed.stop_pull(), "there is no pull")
	var g := line(Vector2(0, 0), Vector2(30, 0))
	var before: String = ui.state.get("undo_name", "")
	ed.set_tool("select")
	ui.exec({"cmd": "group.begin", "name": "Move"}, true)
	ed._drag = true
	ui.exec({"cmd": "sketch.drag", "refs": [{"geo": g, "pos": 0}], "delta": [0, 15], "live": true}, true)
	check(ed.stop_pull() and not ed._drag, "the pull stops")
	check((ed.view.lines[g] as PackedVector2Array)[0].length() < 1e-6, "the line is at its start: %s" % [ed.view.lines[g]])
	check(ui.state.get("undo_name", "") == before and ui.depth == 0, "no undo step: %s" % ui.state.get("undo_name", ""))


## The elements to copy are gone. Then the tool stops.
func t_copies() -> void:
	for tool: String in ["copy2d", "linear2d", "turn2d", "mirror2d", "polar2d"]:
		var g := line(Vector2(0, 0), Vector2(30, 10))
		ed.selection = [{"geo": g, "pos": 0}]
		ed.action(tool)
		check(ed.tool == tool, "the tool %s starts" % tool)
		ui.exec({"cmd": "undo"})
		check(ed.tool == "select", "%s stays on without an element" % tool)
		ed.set_tool("select")


## The tools for the picture need a picture that the user can see.
func t_picture() -> void:
	ed.action("picture_size")
	check(ed.tool != "picture_size" and ui.said == "need", "the tool starts without a picture")
	ui.exec({"cmd": "picture.set", "data": "QUJD", "hidden": true})
	ed.action("picture_size")
	check(ed.tool == "picture_size" and not ui.pictures.of(ui.active)["hidden"], "the tool shows a hidden picture")
	ed._place(at(0, 0))
	ed._place(at(10, 0))
	ui.exec({"cmd": "sketch.close"})
	ui.answer("20")
	check(ui.errors.is_empty() and ui.pictures.of(ed.id)["width"] == 200.0, "the size of the picture: %s" % [ui.errors])
	ui.exec({"cmd": "sketch.open", "sketch": ed.id})
	ed.action("picture_size")
	ed._place(at(0, 0))
	ed._place(at(10, 0))
	ui.answer("5")
	check(ui.fitted and ui.shown == "picture", "the view shows the full picture after a new size, and the table opens again")
	ui.exec({"cmd": "picture.set", "x": 100, "y": 50, "width": 40, "height": 20, "angle": 90})
	check(SketchPicture.box(ui.pictures.of(ui.active)).is_equal_approx(Rect2(90, 30, 20, 40)), "the box of the picture: %s" % SketchPicture.box(ui.pictures.of(ui.active)))
	ed.action("picture_move")
	ui.exec({"cmd": "picture.delete"})
	check(ed.tool == "select", "the tool stays on without the picture")


## All edges of a face in one step, then a parallel copy. The pointer of the stub shows no solid.
func t_face() -> void:
	ui.exec({"cmd": "sketch.close"})
	var b := int(ui.exec({"cmd": "feature.add", "type": "box", "op": "new", "x": "30", "y": "20", "z": "10"})["feature"])
	while ui.cad.calculating() > 0.0:
		OS.delay_msec(5)
	var top := 0
	for f in range(1, 7):
		var r: Dictionary = ui.cad.exec({"cmd": "face_info", "body": b, "face": f})
		if r.get("normal", [0, 0, 0])[2] > 0.9:
			top = f
	ui.exec({"cmd": "sketch.begin", "body": b, "face": top})
	ed.begin(ui.active)
	ed.copy_model({"kind": "face", "body": b, "n": top, "p": Vector3.ZERO})
	check(ui.errors.is_empty() and ed.view.lines.size() == 4 and ed.selection.size() == 4, "the edges of the face: %s %s" % [ui.errors, ui.said])
	check("offset" in ed.suggestions(), "the panel shows Offset: %s" % [ed.suggestions()])
	ed.action("offset")
	ui.answer("-2")
	check(ed.view.lines.size() == 8 and ui.errors.is_empty(), "a parallel copy of the edges: %s" % [ui.errors])
