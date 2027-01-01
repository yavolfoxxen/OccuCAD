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

class Pad:                  # The number pad keeps one more key.
	var extra := Callable()
	func add_extra(_label: String, action: Callable) -> void:
		extra = action

class Shell extends Base.Shell:
	var keypad := Pad.new()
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

	func _label(_size: int, _px: float) -> Label3D:
		var l := Label3D.new()
		add_child(l)
		return l

	func show_info(_at: Variant, _a: String, _b: String) -> void:
		pass

	func action(t: String) -> void:
		started = t
		sketch.action(t)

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
	sizes()
	part()
	plane(first)
	directions()
	sheet()
	ui.photo.press("delete")
	ui.photo.update(0.3)
	check(ui.photo.snaps(Vector2.ZERO, 50).is_empty() and ui.photo.node.count() == 0, "no edges without a picture")
	straight()
	check(ui.errors.is_empty(), "errors: %s" % [ui.errors])
	print("photo_tools_test: %d checks, %d failures" % [count, fails])
	quit(1 if fails > 0 else 0)

func ruler() -> void:
	check(ui.photo.rows(ui.photo.picture())[0].size() == 9, "the table has all rows")
	ui.photo.press("ruler")
	calculate()
	check(ui.box.get("title", "") == "Ruler in the picture", "the app found a ruler: %s" % [ui.box])
	check(ui.push("Use 1 mm"), "the unit is 1 mm")
	near(ui.photo.picture()["width"], 900.0 / K, 0.05, "width of the picture")
	check(ui.fitted, "the view shows the full picture")
	check(ui.shown == "picture", "the table opens again after the scale")
	var row: Array = ui.photo.rows(ui.photo.picture())[0].filter(func(r: Array) -> bool: return r[-1].get("id", "") == "pic:part")[0]
	check(row[-1]["bg"] == ui.photo.GOOD, "the next step is green")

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

## The user measures, and gives real sizes. The plate is 50 x 30 mm, and the hole has 12 mm.
func sizes() -> void:
	var s: RefCounted = ui.photo.sizes
	var before := ui.photo.picture()
	ui.photo.press("measure")
	check(ui.sketch.tool == "picture_sizes", "the tool starts")
	var corner := Vector2(200, 300) / K
	s.click(Vector2(350, 300) / K, 1.0)                     # The upper side
	s.click(corner + Vector2(0.2, 0.1), 1.0)                # Two corners: the left side
	check(s.from != null and ui.sketch.back() and s.from == null, "B stops the new size")
	s.click(corner + Vector2(0.2, 0.1), 1.0)
	s.click(Vector2(200, 600 - 480) / K, 1.0)
	s.click(Vector2(290, 600 - 390 + 36) / K, 1.0)          # The hole
	var l: Array = s.list()
	check(l.size() == 3 and l[2]["circle"], "three sizes: %s" % [l])
	near(l[0]["now"], 50.0, 0.1, "length of the plate in the photo")
	near(l[1]["now"], 30.0, 0.1, "width of the plate in the photo")
	near(l[2]["now"], 12.0, 0.1, "diameter of the hole in the photo")
	ui.photo.update(0.3)
	check(s._labels.size() == 3 and s._labels[0].visible and s._labels[0].text == s.text(l[0]), "the numbers are on the picture")
	check(s.draw(SketchView.U.Ribbons.new(), (l[0]["a"] + l[0]["b"]) * 0.5, 0.1, 1.0) != "", "the number can be selected")
	# A spoken number goes to the size below the pointer.
	ui.sketch.cursor = {"p": ((l[0]["a"] + l[0]["b"]) * 0.5)}
	check(ui.sketch.number_field().is_valid(), "a spoken number goes to this size")
	ui.sketch.cursor = {"p": Vector2(5, 5)}
	check(not ui.sketch.number_field().is_valid(), "no size is below the pointer")
	# The trigger on a number opens the pad. A small change corrects all sizes at once.
	s.click((l[0]["a"] + l[0]["b"]) * 0.5, 1.0)
	check(ui.pad.get("title", "").begins_with("Real size"), "the pad for the real size")
	ui.answer("51")
	l = s.list()
	near(l[0]["now"], 51.0, 1e-6, "the corrected size")
	near(l[1]["now"], 30.6, 0.12, "the other size changed too")
	near(l[2]["now"], 12.24, 0.12, "the hole changed too")
	check(ui.said.contains("lines of the sketch did not change") and ui.sketch.view.types.size() == 1, "the curves stay: %s" % ui.said)
	ui.exec({"cmd": "undo"})
	near(ui.photo.picture()["width"], before["width"], 1e-9, "undo in one step")
	check(s.list()[0]["real"] == 0.0, "undo removes the real size")
	# A large difference: the app asks if the height is the same.
	s.ask(2)
	ui.answer("10.8")
	check(ui.box.get("title", "").begins_with("The difference is"), "a question before a large change")
	check(ui.push("Different height: keep the scale"), "keep the scale")
	near(ui.photo.picture()["width"], before["width"], 1e-9, "the scale stays")
	check(s.list()[2]["real"] == 10.8 and not s.list()[2]["use"], "the real size stays as a note")
	# Two real sizes in two directions that do not agree
	s.ask(0)
	ui.answer("1 in + 24.6")
	s.ask(1)
	ui.answer("30.9")
	check(ui.push("Same height: correct all"), "the same height")
	check(ui.box.get("title", "") == "The real sizes do not agree", "the app tells that the sizes do not agree: %s %s" % [ui.box, ui.said])
	l = s.list()
	check(absf(l[0]["now"] - 50.0) > 0.3 and absf(l[1]["now"] - 30.9) > 0.3, "one scale is between the two")
	check(ui.push("Use two scales"), "two scales")
	l = s.list()
	near(l[0]["now"], 50.0, 0.01, "length with two scales")
	near(l[1]["now"], 30.9, 0.01, "width with two scales")
	# Without the second real size, the first one gives the scale.
	s.ask(1)
	ui.keypad.extra.call()
	near(s.list()[0]["now"], 50.0, 0.01, "the first real size stays")
	check(s.list()[1]["real"] == 0.0 and s.list().size() == 3, "the real size is removed")
	s.remove(1)
	check(s.list().size() == 2, "the size is removed")
	ui.photo.page = "sizes"
	check(ui.photo.rows(ui.photo.picture())[0].size() == 2, "the table of the sizes")
	ui.photo.press("back")
	check(ui.photo.page == "", "back to the picture")
	s.ask(0)
	ui.answer("0")
	check(ui.said.begins_with("The size must be more"), "0 is not a size")
	ui.exec({"cmd": "picture.set", "x": before["x"], "y": before["y"], "width": before["width"], "height": before["height"], "sizes": []})
	ui.sketch.set_tool("select")

## A rough frame around the plate. The app finds the outline and the hole, and the user corrects the corners.
func part() -> void:
	var t: RefCounted = ui.photo.part
	var n := ui.sketch.view.types.size()
	ui.photo.press("part")
	check(ui.sketch.tool == "picture_part", "the tool for a part starts")
	check(t.copy().is_empty() and ui.said.begins_with("Set a frame"), "no copy without a part")
	t.click(Vector2(180, 600 - 280) / K, 1.0)
	check(t.from != null and ui.sketch.back() and t.from == null, "B stops the frame")
	t.click(Vector2(180, 600 - 280) / K, 1.0)
	check(t.draw(SketchView.U.Ribbons.new(), Vector2(60, 20), 0.1, 1.0).begins_with("Set the opposite"), "the frame")
	t.click(Vector2(520, 600 - 500) / K, 1.0)
	calculate()
	check(t.corners.size() == 4 and t.circles.size() == 1, "the plate has 4 corners and 1 hole: %s %s" % [t.corners, t.circles])
	near(t.size().x, 50.0, 0.15, "length of the part")
	near(t.size().y, 30.0, 0.15, "width of the part")
	# Move a corner, and move it back with B
	var c := Vector2(200, 300) / K
	var q := Vector2(c.x + 3, c.y - 4)
	t.click(c + Vector2(0.2, 0.2), 1.0)
	check(t.hold >= 0, "the corner is selected")
	check(ui.sketch.back() and t.hold < 0 and t._corner_at(Vector2(200, 300), 2.0) >= 0, "B keeps the corner")
	t.click(c, 1.0)
	t.click(q, 1.0)
	check(t.corners.size() == 4 and t._corner_at(Vector2(218, 324), 0.1) >= 0, "the corner has a new position")
	t.click(q, 1.0)
	t.click(c, 1.0)
	# A new corner on a line, and remove it
	t.click(Vector2(350, 300) / K, 1.0)
	check(t.corners.size() == 5 and t.hold >= 0, "a new corner")
	t.click(c, 1.0)
	check(t.corners.size() == 4, "a corner on the next corner goes away")
	near(t.size().x, 50.0, 0.3, "the length is the same")
	# The hole off and on
	var hole := Vector2(290, 600 - 390) / K
	t.click(hole, 1.0)
	check(not t.circles[0][2], "the hole is off")
	t.click(hole, 1.0)
	check(t.draw(SketchView.U.Ribbons.new(), hole, 0.1, 1.0).contains("do not use"), "the hole is on")
	# Arcs keep their shape when the calculation divides them.
	for h: float in [0.2, -0.3, 0.5]:
		t.corners.assign([Vector2(0, 0), Vector2(100, 0), Vector2(50, 300)])
		t.bulges.assign([h, 0.0, 0.0])
		var a: Dictionary = t._curve(0)
		var pts: PackedVector2Array = t._points(0)
		near(Vector2(50, -100 * h).distance_to(pts[pts.size() / 2]), 0.0, 3.0, "the middle of the arc %s" % h)
		t._change(a["center"] + Vector2(20, -signf(h) * 100.0).normalized() * a["radius"], 5.0)
		for i in 2:
			var b: Dictionary = t._curve(i)
			near((b["center"] as Vector2).distance_to(a["center"]), 0.0, 0.05, "the center of a divided arc %s" % h)
		t.hold = -1
	# Again from the photo, and then the copy
	t.corners.clear()
	t.circles.clear()
	t.click(Vector2(520, 600 - 280) / K, 1.0)
	t.click(Vector2(180, 600 - 500) / K, 1.0)
	calculate()
	var ids: Array = t.copy()
	check(ids.size() == 5 and ui.sketch.view.types.size() == n + 5 and ui.sketch.view.closed, "the sketch has the closed part: %s" % ui.said)
	check(not t.has_shape(), "the copy completes the shape")
	var kinds: Array = ui.sketch.view.data["constraints"].map(func(c: Dictionary) -> String: return c["type"])
	check(kinds.count("horizontal") == 2 and kinds.count("vertical") == 2, "the lines of the plate are straight: %s" % [kinds])
	ui.exec({"cmd": "undo"})
	check(ui.sketch.view.types.size() == n, "the copy of the part is one undo step")
	# The real sizes of the photo become dimensions.
	var z: RefCounted = ui.photo.sizes
	z.add(Vector2(200, 300) / K, Vector2(500, 300) / K, false)
	z.add(Vector2(290, 210) / K, Vector2(200, 300) / K, false)   # From the hole to a corner
	z.add(Vector2(290 - 25.5, 210 - 25.5) / K, Vector2(290 + 25.5, 210 + 25.5) / K, true)
	var d: Array = z._data(z.list())
	for i in 3:
		d[i]["real"] = [50.2, 21.3, 12.1][i]
		d[i]["use"] = i == 0
	ui.exec({"cmd": "picture.set", "sizes": d})
	t.click(Vector2(520, 600 - 280) / K, 1.0)
	t.click(Vector2(180, 600 - 500) / K, 1.0)
	calculate()
	t.copy()
	var dims: Array = ui.sketch.view.data["constraints"].filter(func(c: Dictionary) -> bool: return c["type"] in ["distance", "diameter"]).map(func(c: Dictionary) -> String: return "%s %s" % [c["type"], c["expr"]])
	dims.sort()
	check(dims == ["diameter 12.1", "distance 21.3", "distance 50.2"] and ui.said.ends_with("real sizes: 3."), "the dimensions: %s, %s" % [dims, ui.said])
	ui.exec({"cmd": "undo"})
	# Without a scale, the app asks first.
	var was: Dictionary = ui.photo.picture()
	ui.exec({"cmd": "picture.set", "width": 100.0, "height": 75.0, "sizes": []})
	ui.photo._scaled = -1
	t.click(Vector2(520, 600 - 280) / K, 1.0)
	t.corners.assign([Vector2(200, 300), Vector2(500, 300), Vector2(500, 480)])
	t.bulges.assign([0.0, 0.0, 0.0])
	t.circles.clear()
	t._stamp = int(ui.photo.picture()["stamp"])
	t.from = null
	check(t.copy().is_empty() and ui.box.get("title", "").begins_with("The scale") and t.has_shape(), "a question without a scale: %s" % [ui.box])
	check(ui.push("Copy with this size") and ui.sketch.view.types.size() == n + 3, "the copy without a scale")
	ui.exec({"cmd": "undo"})
	check(ui.sketch.view.types.size() == n, "the end of the test")
	ui.exec({"cmd": "picture.set", "x": was["x"], "y": was["y"], "width": was["width"], "height": was["height"]})
	ui.sketch.set_tool("select")

## The constraints for an outline that is not exact
func straight() -> void:
	var f: GDScript = load("res://photo/photo_straight.gd")
	var line := func(a: Vector2, b: Vector2) -> Dictionary: return {"type": "line", "a": a, "b": b}
	var shape := func(turn: float) -> Array:
		var p: Array = [Vector2(0, 0), Vector2(300, 3), Vector2(302, 200), Vector2(260, 240), Vector2(-1, 239)].map(func(q: Vector2) -> Vector2: return q.rotated(turn))
		var l: Array = range(5).map(func(i: int) -> Dictionary: return line.call(p[i], p[(i + 1) % 5]))
		for r: float in [20.0, 20.4, 30.0, 19.7]:
			l.append({"type": "circle", "center": Vector2(100, 100), "radius": r})
		return l
	var m := Transform2D(Vector2(0.2, 0), Vector2(0, -0.2), Vector2.ZERO)
	check(f.find(shape.call(0.0), m) == [["horizontal", 0, -1], ["vertical", 1, -1], ["horizontal", 3, -1], ["vertical", 4, -1], ["equal", 6, 5], ["equal", 8, 5]], "straight lines, a cut corner and holes: %s" % [f.find(shape.call(0.0), m)])
	check(f.find(shape.call(0.5), m).slice(0, 3) == [["perpendicular", 1, 0], ["parallel", 3, 0], ["perpendicular", 4, 0]], "a part that is turned: %s" % [f.find(shape.call(0.5), m)])
	# In the core: one dimension is sufficient for the width.
	ui.exec({"cmd": "sketch.close"})
	ui.exec({"cmd": "sketch.begin", "plane": "XY"})
	ui.sketch.begin(ui.active)
	for turn: float in [0.0, 0.5]:
		var l: Array = shape.call(turn)
		var lines: Array = l.slice(0, 5)
		var ids: Array = []
		for c: Dictionary in lines:
			ids.append(int(ui.exec({"cmd": "sketch.add", "kind": "line", "points": [SketchView.U.arr(m * (c["a"] as Vector2)), SketchView.U.arr(m * (c["b"] as Vector2))]})["ids"][0]))
		for i in 5:
			ui.exec({"cmd": "sketch.constrain", "type": "coincident", "a": {"geo": ids[i], "pos": 2}, "b": {"geo": ids[(i + 1) % 5], "pos": 1}})
		f.apply(ids, lines, m, ui)
		var dir := func(i: int) -> Vector2:
			var q: PackedVector2Array = ui.sketch.view.lines[ids[i]]
			return q[-1] - q[0]
		near(absf((dir.call(0) as Vector2).angle_to(dir.call(1))), PI / 2.0, 1e-6, "the corner is exact")
		near((dir.call(0) as Vector2).length(), 60.0, 0.5, "the length stays")

## A file with the eight directions of a camera
func directions() -> void:
	var i := Image.create(4, 2, false, Image.FORMAT_RGB8)
	i.set_pixel(0, 0, Color.RED)
	i.save_png("user://direction.png")
	var want := {1: [4, 0, 0], 2: [4, 3, 0], 3: [4, 3, 1], 4: [4, 0, 1], 5: [2, 0, 0], 6: [2, 1, 0], 7: [2, 1, 3], 8: [2, 0, 3]}
	for d: int in want:
		var got: Image = SketchPicture.load_turned("user://direction.png", d)
		check(got.get_width() == want[d][0] and got.get_pixel(want[d][1], want[d][2]).is_equal_approx(Color.RED), "direction %d" % d)
	DirAccess.remove_absolute("user://direction.png")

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
