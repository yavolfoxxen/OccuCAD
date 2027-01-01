# SPDX-License-Identifier: LGPL-2.1-or-later
## Calls the functions of the pipe tool directly, with the core. It does not simulate the headset, the hands or the controllers.
## Run: godot --headless --path app -s res://tests/pipe_tool_test.gd
extends SceneTree

const PartEditor := preload("res://vr/part_editor.gd")


class Section extends RefCounted:
	var on := false
	var moving := false
	func enter(o: Vector3, _d: Vector3) -> Variant:
		return o
	func hides(_p: Vector3) -> bool:
		return false
	func stop() -> void:
		pass


class View extends RefCounted:
	func mm() -> float:
		return 0.001
	func other_width(_a: float, _b: float) -> bool:
		return false


class Clay extends RefCounted:
	var replaced := {}


## The parts of the interface that the part editor uses. A number pad keeps its question until answer().
class Shell extends Node3D:
	var cad: Node
	var state := {}
	var part := PartEditor.new()
	var model := Node3D.new()
	var section := Section.new()
	var view := View.new()
	var table := {"visible": false}
	var clay := Clay.new()
	var keypad := {"visible": false}
	var main := {"low": false}
	var _table_kind := ""
	var _shown := 0
	var pad := {}
	var errors: Array[String] = []
	var said := ""

	func exec(c: Dictionary, quiet: bool = false) -> Dictionary:
		var r: Dictionary = cad.exec(c)
		sync()
		if not r.get("ok", false) and not quiet:
			errors.append(r.get("error", ""))
		return r

	func sync() -> void:
		state = cad.get_state()
		part.load_state(state)

	func toast(t: String, _bad: bool = false) -> void:
		said = t

	func _show_table(_kind: String, _place: bool = true) -> void:
		pass

	func tick(_power: float, _time: float = 0.0) -> void:
		pass

	func _feature(id: int) -> Dictionary:
		for f: Dictionary in state.get("features", []):
			if int(f["id"]) == id:
				return f
		return {}

	func ask(title: String, value: String, done: Callable, _unit: String = "mm", _cancel: Callable = Callable(), _name: bool = false) -> void:
		pad = {"title": title, "value": value, "done": done}

	func answer(t: String) -> void:
		var done: Callable = pad.get("done", Callable())
		pad = {}
		if done.is_valid():
			done.call(t)


var ui: Shell
var part: PartEditor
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
	for t: String in ["draw", "smooth", "section", "follow", "lock", "change", "path", "table"]:
		ui = Shell.new()
		ui.cad = ClassDB.instantiate("VrCad")
		ui.add_child(ui.cad)
		ui.add_child(ui.model)
		root.add_child(ui)
		part = ui.part
		part.ui = ui
		part.setup()
		ui.sync()
		await call("t_" + t)
		ui.queue_free()
	print("pipe_tool_test: %d checks, %d failures" % [count, fails])
	quit(1 if fails > 0 else 0)


func check(ok: bool, what: String) -> void:
	count += 1
	if not ok:
		fails += 1
		print("FAIL: " + what)


## A new point at a position
func add(p: Vector3) -> void:
	part.pipe.take(part.PipeTool.at(p).merged({"kind": "pipe"}), Vector3.ZERO, Vector3.RIGHT)


## Waits for the solids.
func ready_() -> void:
	ui.cad.get_state()
	for i in 500:
		await process_frame
		if ui.cad.calculating() == 0:
			break
	await process_frame
	ui.state = ui.cad.get_state()
	part.load_bodies(ui.state["bodies"])
	part.load_state(ui.state)


func last() -> Dictionary:
	return ui.state["features"][-1]


func volume(id: int) -> float:
	return float(ui.cad.exec({"cmd": "measure", "body": id}).get("volume", 0.0))


func t_draw() -> void:
	part.action("pipe")
	check(part.want() == "way", "the tool starts with the points: %s" % part.want())
	part.next()
	check(ui.said == "A pipe needs two points or more." and part.want() == "way", "one point is not sufficient")
	for p: Vector3 in [Vector3.ZERO, Vector3(40, 0, 0), Vector3(40, 30, 0), Vector3(9, 9, 9)]:
		add(p)
	check(part.back() and part.pipe.points.size() == 3, "B removes the last point")
	part.pipe._calculate({"p": Vector3(40, 30, 30)})
	check(part.pipe._line.size() == 4 and part.pipe.error == "", "the preview shows the next part: %d" % part.pipe._line.size())
	part.next()
	check(ui.pad.get("title") == "Diameter of the pipe", "then the diameter: %s" % ui.pad.get("title"))
	ui.answer("6")
	check(str(ui.pad.get("title", "")).begins_with("Radius of the corners") and ui.pad["value"] == "6", "then the corners: %s" % ui.pad)
	ui.answer("10")
	ui.answer("1")
	await ready_()
	check(ui.errors.is_empty() and last()["type"] == "pipe" and last()["error"] == "", "the pipe is complete: %s %s" % [ui.errors, last()])
	check(part.tool == "select" and part.pipe.points.is_empty(), "the tool is complete")
	var l := 50.0 + PI * 5.0
	check(absf(volume(int(last()["id"])) - PI * (9.0 - 4.0) * l) < 0.5, "the volume is correct: %f" % volume(int(last()["id"])))
	check(int(ui.state["features"].size()) == 1, "one feature")


func t_smooth() -> void:
	part.action("pipe")
	for p: Vector3 in [Vector3.ZERO, Vector3(40, 0, 0), Vector3(40, 30, 0)]:
		add(p)
	part.pipe.smooth = true
	part.next()
	ui.answer("4")
	check(str(ui.pad["title"]).begins_with("Wall"), "a smooth pipe has no corners: %s" % ui.pad["title"])
	ui.answer("0")
	await ready_()
	check(last().get("smooth", false) and last()["error"] == "", "the pipe is smooth")
	part.action("pipe")
	check(not part.pipe.smooth, "a new pipe starts with straight parts")
	check(part.back() and part.tool == "select", "B without a point stops the tool")


func t_section() -> void:
	ui.exec({"cmd": "sketch.begin", "plane": "XY"})
	ui.exec({"cmd": "sketch.add", "kind": "rect", "points": [[-2, -1], [2, 1]]})
	var k := int(ui.state["active_sketch"])
	ui.exec({"cmd": "sketch.close"})
	part.select_sketch(k)
	part.action("pipe")
	add(Vector3(20, 0, 0))
	add(Vector3(20, 50, 0))
	part.next()
	await ready_()
	check(ui.pad.is_empty() and last().get("type") == "pipe" and int(last().get("sketch", 0)) == k, "the selected sketch is the section: %s" % last())
	check(absf(volume(int(last()["id"])) - 400.0) < 1e-3, "the volume with this section: %f" % volume(int(last()["id"])))


## The ray points straight down at a position of a box.
func below(x: float, y: float) -> Variant:
	return part.pipe.find(Vector3(x, y, 200), Vector3(0, 0, -1), false)


func box() -> int:
	var id := int(ui.exec({"cmd": "feature.add", "type": "box", "x": "40", "y": "40", "z": "20"})["feature"])
	await ready_()
	return id



func t_follow() -> void:
	var b := await box()
	var lo: Vector3 = part.bodies[b]["mesh"].get_aabb().position
	part.action("pipe")
	var eye := lo + Vector3(80, 70, 90)
	var h: Dictionary = part.pipe.find(eye, (lo + Vector3(40, 40, 20) - eye).normalized(), false)
	check(h.get("on") == "corner" and (h["p"] as Vector3).is_equal_approx(lo + Vector3(40, 40, 20)), "the pointer snaps to the corner: %s" % h)
	part.pipe.take(h, Vector3.ZERO, Vector3.RIGHT)
	add(lo + Vector3(40, 40, 60))
	part.next()
	ui.answer("4")
	ui.answer("0")
	await ready_()
	check(last()["error"] == "" and last()["points"][0] == "corner", "the first point is on the corner: %s" % last())
	var id := int(last()["id"])
	ui.exec({"cmd": "feature.edit", "feature": b, "z": "30"})
	await ready_()
	var r: Dictionary = ui.cad.exec({"cmd": "pipe.line", "feature": id})
	check(absf(float(r["points"][0]["p"][2]) - lo.z - 30.0) < 1e-4, "the point follows the solid: %s" % r["points"][0])
	part.action("pipe")
	h = below(lo.x + 13, lo.y + 11)
	check(h.get("on") == "" and absf((h["p"] as Vector3).z - lo.z - 30.0) < 1e-3, "on a face, the point is on the surface: %s" % h)
	h = part.pipe.find(Vector3(500, 500, 500), Vector3(1, 0, 0), false)
	check(absf((h["p"] as Vector3).x - 620.0) < 5.0, "in free space, the point is 120 mm before the hand: %s" % h)


func t_lock() -> void:
	part.action("pipe")
	add(Vector3(10, 10, 10))
	var h: Dictionary = part.pipe.find(Vector3(41, 13, 200), Vector3(0, 0, -1), true)
	check(h["text"] == "Parallel to X" and (h["p"] as Vector3).is_equal_approx(Vector3(40, 10, 10)), "hold A: along X: %s" % h)
	part.pipe._normal = Vector3(0, 0.6, 0.8)
	h = part.pipe._locked(Vector3.ZERO, Vector3.RIGHT, {"p": Vector3(10, 22, 27), "snap": true}, Vector3(10, 10, 10))
	check(h["text"] == "Perpendicular to the face", "hold A: perpendicular to the first face: %s" % h)


func make(points: Array) -> int:
	var id := int(ui.exec({"cmd": "feature.add", "type": "pipe", "op": "new", "diameter": "4", "points": points}).get("feature", 0))
	await ready_()
	return id


func t_change() -> void:
	var b := await box()
	var id := await make([[0, 0, 40], ["20 + 30", 0, 40], [50, 40, 40]])
	part.change_elements(id)
	await ready_()
	check(part.tool == "edit_points" and part.pipe.points.size() == 3 and part.changing(), "the points of the pipe are ready: %s" % part.tool)
	var h: Variant = part.pipe.find(Vector3(25, 0.5, 200), Vector3(0, 0, -1), false)
	check(h == null or not h.has("before"), "the line is not calculated before the first picture")
	part.pipe._calculate(null)
	h = part.pipe.find(Vector3(25, 0.5, 200), Vector3(0, 0, -1), false)
	check(h.get("before", 0) == 1, "a new point on the line: %s" % h)
	part.pipe.take(h, Vector3(25, 0.5, 200), Vector3(0, 0, -1))
	check(part.pipe.held == 1 and part.pipe.points.size() == 4, "the hand holds the new point")
	part.pipe.update({"step": Vector2i.ZERO, "trigger_held": true}, part.pipe.find(Vector3(25, 20.5, 200), Vector3(0, 0, -1), false))
	part.pipe.update({"step": Vector2i.ZERO, "trigger_held": false}, null)
	check(part.pipe.held == -1 and absf((part.pipe.points[1]["p"] as Vector3).y - 20.0) < 1.0, "the point moved: %s" % part.pipe.points[1])
	h = part.pipe.find(Vector3(50, 40, 200), Vector3(0, 0, -1), false)
	check(h.get("point", -1) == 3, "the pointer finds the last point: %s" % h)
	part.pipe.take(h, Vector3(50, 40, 200), Vector3(0, 0, -1))
	part.pipe.update({"step": Vector2i.ZERO, "trigger_held": false}, h)
	check(part.pipe._undo.size() == 1, "a short pull of the trigger changes nothing")
	part.pipe.remove(3)
	part.next()
	await ready_()
	check(ui.errors.is_empty() and part.tool == "select", "the change is complete: %s" % str(ui.errors))
	check(last()["points"].size() == 3 and last()["points"][2][0] == "20 + 30", "the other points keep their formulas: %s" % str(last()["points"]))
	check(int(ui.state["show_before"]) == 0 and part.bodies.size() == 2, "the full part is visible again")
	ui.exec({"cmd": "undo"})
	check(last()["points"].size() == 3 and last()["points"][1][0] == "20 + 30", "one undo step: %s" % str(last()["points"]))
	part.change_elements(id)
	await ready_()
	check(part.back() and part.tool == "select" and int(ui.state["show_before"]) == 0, "B without a change stops the tool")
	check(b != 0, "the box stays")


func t_path() -> void:
	var id := await make([[0, 0, 0], [60, 0, 0], [60, 0, 60]])
	var h: Variant = part._find_pipe(Vector3(30, 0, 200), Vector3(0, 0, -1))
	check(h.get("id", 0) == id, "the pointer finds the pipe: %s" % h)
	ui.exec({"cmd": "sketch.begin", "plane": "YZ"})
	ui.exec({"cmd": "sketch.add", "kind": "circle", "points": [[0, 0]], "radius": "5"})
	var k := int(ui.state["active_sketch"])
	ui.exec({"cmd": "sketch.close"})
	part.select_sketch(k)
	part.action("sweep")
	check(part.want() == "path", "the sweep asks for the path")
	part._take(h)
	await ready_()
	check(ui.errors.is_empty() and last()["type"] == "sweep" and int(last()["path"]) == id and last()["error"] == "", "the pipe is the path of the sweep: %s %s" % [ui.errors, last()])


func t_table() -> void:
	var v: Node = load("res://vr/vr_root.gd").new()
	var id := await make([[0, 0, 0], ["30", 0, 0], [30, 30, 0]])
	v.state = ui.state
	var cells: Array = v._pipe_cells(1, ui._feature(id)["points"][1])
	check(cells.size() == 3 and cells[0]["id"] == "pipe_at:1:0" and cells[0]["text"] == "30", "the cells of a point: %s" % str(cells))
	check(v._pipe_cells(0, "corner").size() == 1, "one cell for a point on a corner")
	check(v._pipe_points(id, 1, {"at": [35, 0, 0]}) == [{"keep": 0}, {"at": [35, 0, 0]}, {"keep": 2}], "a new position of one point")
	ui.exec({"cmd": "feature.edit", "feature": id, "points": v._pipe_points(id, 2, null)})
	await ready_()
	check(ui.errors.is_empty() and last()["points"].size() == 2, "the table removes a point")
	check(v._more_sizes(last()) == ["wall"] and v._feature_sizes(last()) == ["diameter"], "the sizes: %s %s" % [v._more_sizes(last()), v._feature_sizes(last())])
	v.free()
