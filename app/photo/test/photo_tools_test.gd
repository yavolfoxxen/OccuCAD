# SPDX-License-Identifier: LGPL-2.1-or-later
## Calls the functions for measured pictures directly, with the core and the photo library. It does not simulate the headset or the hands.
## The test draws a picture with a ruler (1 mm = 6 pixels), a plate of 50 x 30 mm and a hole with a diameter of 12 mm.
## Run: godot --headless --path app -s res://photo/test/photo_tools_test.gd
extends SceneTree

const Base := preload("res://tests/sketch_tools_test.gd")
const SketchPicture := preload("res://vr/sketch_picture.gd")
const SketchView := preload("res://vr/sketch_view.gd")
const K := 6

class Table extends Node3D:
	pass

class Scan:                 # There is no scan.
	func snap(_p: Vector2, _r: float) -> Variant:
		return null
	func below() -> bool:
		return false

class Shell extends Base.Shell:
	var table := Table.new()
	var scan := Scan.new()
	var main := {"low": false}
	var box := {}            # The last message
	var started := ""

	func message(title: String, text: String, buttons: Array) -> void:
		box = {"title": title, "text": text, "buttons": buttons}

	func push(label: String) -> bool:
		for b: Array in box.get("buttons", []):
			if b[0] == label:
				box = {}
				(b[1] as Callable).call()
				return true
		return false

	func show_info(_at: Variant, _a: String, _b: String) -> void:
		pass

	func action(t: String) -> void:
		started = t
		sketch.action(t)

	func _show_table(_kind: String, _place: bool = true) -> void:
		pass

	func _feature(id: int) -> Dictionary:
		for f: Dictionary in state.get("features", []):
			if int(f["id"]) == id:
				return f
		return {}

	func sync() -> void:
		super()
		if active != 0:
			sketch.id = active

var ui: Shell
var count := 0
var fails := 0

func check(ok: bool, what: String) -> void:
	count += 1
	if not ok:
		fails += 1
		print("FAIL: ", what)

func near(v: float, want: float, tol: float, what: String) -> void:
	check(absf(v - want) <= tol, "%s: %s, not %s" % [what, v, want])

func _initialize() -> void:
	create_timer(60.0).timeout.connect(func() -> void:
		print("FAIL: the test did not complete in 60 seconds")
		quit(1))
	run.call_deferred()

## Waits for the library, and gives its results to the tools.
func calculate() -> void:
	ui.photo.update(0.3)
	ui.photo.node.wait()
	ui.photo.update(0.3)

func draw() -> Image:
	var i := Image.create(900, 600, false, Image.FORMAT_RGB8)
	i.fill(Color8(70, 70, 70))
	i.fill_rect(Rect2i(60, 60, 780, 130), Color8(225, 225, 225))   # The ruler, with 120 spaces
	for n in 121:
		i.fill_rect(Rect2i(90 + n * K, 60, 2, 48 if n % 10 == 0 else 36 if n % 5 == 0 else 22), Color8(20, 20, 20))
	i.fill_rect(Rect2i(200, 300, 50 * K, 30 * K), Color8(190, 190, 190))
	for y in range(340, 440):
		for x in range(240, 340):
			if Vector2(x + 0.5, y + 0.5).distance_to(Vector2(290, 390)) < 36.0:
				i.set_pixel(x, y, Color8(70, 70, 70))
	return i

func run() -> void:
	if not ClassDB.can_instantiate("VrCad") or not ClassDB.can_instantiate("VrPhoto"):
		print("FAIL: the libraries are not loaded")
		quit(1)
		return
	ui = Shell.new()
	ui.cad = ClassDB.instantiate("VrCad")
	ui.add_child(ui.cad)
	ui.add_child(ui.table)
	root.add_child(ui)
	ui.sketch.ui = ui
	ui.sketch.view = SketchView.new()
	ui.add_child(ui.sketch.view)
	ui.pictures.ui = ui
	ui.photo.ui = ui
	ui.exec({"cmd": "sketch.begin", "plane": "XY"})
	ui.sketch.begin(ui.active)
	var first := ui.active
	ui.exec(SketchPicture.command(ui.active, SketchPicture.pack(draw()), {}))
	ruler()
	edges()
	plane(first)
	sheet()
	ui.photo.press("delete")
	ui.photo.update(0.3)
	check(ui.photo.snaps(Vector2.ZERO, 50).is_empty() and ui.photo.node.count() == 0, "no edges without a picture")
	check(ui.errors.is_empty(), "errors: %s" % [ui.errors])
	print("photo_tools_test: %d checks, %d failures" % [count, fails])
	quit(1 if fails > 0 else 0)

func ruler() -> void:
	check(ui.photo.rows(ui.photo.picture())[0].size() == 7, "the table has all rows")
	ui.photo.press("ruler")
	calculate()
	check(ui.box.get("title", "") == "Ruler in the picture", "the app found a ruler: %s" % [ui.box])
	check(ui.push("Use 1 mm"), "the unit is 1 mm")
	near(ui.photo.picture()["width"], 900.0 / K, 0.05, "width of the picture")
	check(ui.fitted, "the view shows the full picture")

func edges() -> void:
	var ed := ui.sketch
	ui.exec({"cmd": "picture.set", "x": 75, "y": 50})   # The bottom left corner of the picture is the origin.
	ui.action("picture_edges")
	check(ed.tool == "picture_edges" and ui.photo.edges_on, "the tool shows the edges")
	calculate()
	var corner := Vector2(200, 600 - 300) / K
	var s: Array = ui.photo.snaps(corner + Vector2(0.2, 0.3), 1.0)
	check(not s.is_empty() and s[0]["kind"] == 1, "a corner of the plate")
	near((s[0]["p"] as Vector2).distance_to(corner), 0.0, 0.05, "position of the corner")
	# A line of the sketch snaps to the picture.
	ed.set_tool("line")
	var h: Array = ed._find_hits(corner + Vector2(0.1, 0.1), 1.0, true)
	check(h.any(func(q: Dictionary) -> bool: return q["kind"] == ed.PHOTO and (q["p"] as Vector2).distance_to(corner) < 0.05), "the line finds the corner")
	ed.placed.append({"p": s[0]["p"], "ref": null, "kind": 1})
	h = ed._find_hits(corner, 1.0, true)
	check(not h.any(func(q: Dictionary) -> bool: return q["kind"] == ed.PHOTO and (q["p"] as Vector2).distance_to(s[0]["p"]) < 1e-6), "the line does not end at its start")
	ed.placed.clear()
	ui.action("picture_edges")
	ed._w = 0.1
	ed.copy_edge(Vector2(290, 600 - 390 + 36) / K, false)
	check(ed.view.types.values() == ["circle"], "the hole is a circle: %s" % [ed.view.types])
	ed.copy_edge(Vector2(350, 600 - 300) / K, true)
	check(ed.view.types.values().count("line") == 4 and ed.view.closed, "the plate has four connected lines: %s" % ui.said)
	var b: Rect2 = ed.view.bounds()
	near(b.size.x, 50.0, 0.1, "length of the plate")
	near(b.size.y, 30.0, 0.1, "width of the plate")
	ui.exec({"cmd": "undo"})
	check(ed.view.types.size() == 1, "the copy is one undo step")
	ed.copy_edge(Vector2(10, 5), false)
	check(ui.said.begins_with("There is no edge here"), "no edge at this place")
	ed._draw_overlay(Vector2(350, 300) / K)

func plane(first: int) -> void:
	ui.photo.press("plane")
	check(ui.push("Type the distance"), "the app asks for the camera")
	ui.answer("300")
	check(ui.pad.get("title", "").begins_with("Distance of the new plane"), "the app asks for the distance")
	ui.answer("30")
	check(ui.active != first and ui.state["pictures"].size() == 2, "a second sketch with the picture")
	near(ui.photo.picture()["width"], 150.0 * 0.9, 0.05, "the scale on the higher plane")
	near(ui.photo.picture()["x"], 75.0, 1e-6, "the camera is above the middle")
	ui.photo.press("offset")
	ui.answer("60")
	near(ui.photo.picture()["width"], 150.0 * 0.8, 0.05, "the scale after a move of the plane")
	ui.exec({"cmd": "undo"})
	ui.exec({"cmd": "undo"})
	check(ui.state["pictures"].size() == 1, "the second plane is one undo step")

## A photo from an angle: a sheet of 100 x 60 mm with a disk. The pixels come from a projection that we know.
func sheet() -> void:
	if ui.active == 0:
		ui.exec({"cmd": "sketch.open", "sketch": int(ui.state["pictures"][0]["sketch"])})
	var i := Image.create(900, 700, false, Image.FORMAT_RGB8)
	# The camera is 250 mm above the sheet and 120 mm in front of its middle.
	var eye := Vector3(50, -90, 250)
	var z := (Vector3(50, 30, 0) - eye).normalized()
	var x := z.cross(Vector3.BACK).normalized()
	var y := x.cross(z)
	for v in 700:
		for u in 900:
			var d := z * 900.0 + x * (u + 0.5 - 450.0) + y * (350.0 - v - 0.5)
			var q := eye + d * (-eye.z / d.z)
			var on := q.x > 0 and q.x < 100 and q.y > 0 and q.y < 60
			var c := 60
			if on:
				c = 110 if Vector2(q.x, q.y).distance_to(Vector2(40, 30)) < 15.0 else 225
			i.set_pixel(u, v, Color8(c, c, c))
	ui.exec(SketchPicture.command(ui.active, SketchPicture.pack(i), ui.photo.picture()))
	ui.photo.press("sheet")
	check(ui.push("Other rectangle"), "the question for the size")
	ui.answer("100")
	ui.answer("60")
	calculate()
	check(ui.box.get("title", "").begins_with("Is the green frame"), "the app found the sheet: %s" % [ui.box])
	check(ui.push("Yes"), "the frame is correct")
	calculate()
	var p := ui.photo.picture()
	near(float(p["camera"][2]) * float(p["width"]), 250.0, 8.0, "distance of the camera")
	calculate()
	var found := false
	for k: int in ui.photo.node.count():
		var c: Dictionary = ui.photo.node.curve(k)
		if c["type"] == "circle":
			found = true
			near(c["radius"] * float(p["width"]) / ui.photo._size.x, 15.0, 0.15, "radius of the disk")
	check(found, "the disk is a circle now")
