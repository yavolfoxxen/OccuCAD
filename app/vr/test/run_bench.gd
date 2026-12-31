# SPDX-License-Identifier: LGPL-2.1-or-later
# Measures the processor time of the interface and the core for one frame. It does not measure the graphics processor.
# Compare the numbers before and after a change on the same PC. The library for Linux must be in app/bin/.
# Run: godot --headless --path app -s res://vr/test/run_bench.gd
extends "run_core_test.gd"

## Prints the median and the longest time of n frames. each(i) moves the hand and must call frames() one time.
## state: the core sends the new state in each frame, for example while the user pulls a point.
func bench(what: String, n: int, each: Callable, state: bool = false) -> void:
	var t := PackedFloat64Array()
	for i in n:
		var a := Time.get_ticks_usec()
		each.call(i)
		if state:
			ui.sync()
		t.append((Time.get_ticks_usec() - a) / 1000.0)
	t.sort()
	print("%-52s %8.3f ms   (longest %.3f)" % [what, t[n / 2], t[n - 1]])

## The tests read the state in each frame. The app does not do this.
func frames(n: int = 1) -> void:
	for i in n:
		ui.frame(DT)

func shapes(n: int, dims: bool) -> void:
	for i in n:
		var p := Vector2(30 * (i % 5), 30 * (i / 5))
		var r: Dictionary = cad.exec({"cmd": "sketch.add", "kind": "rect", "points": [p, p + Vector2(20, 20)]})
		if dims:
			cad.exec({"cmd": "sketch.constrain", "type": "distance", "a": {"geo": r["ids"][0], "pos": 0}, "expr": "20"})
		cad.exec({"cmd": "sketch.add", "kind": "circle", "points": [p + Vector2(10, 10), p + Vector2(14, 10)]})

func run() -> void:
	make()
	for i in 9:
		cad.exec({"cmd": "sketch.begin", "plane": "XY"})
		shapes(5, false)
		cad.exec({"cmd": "sketch.close"})
	cad.exec({"cmd": "sketch.begin", "plane": "XY"})
	shapes(10, true)
	ui.sync()
	ui.view.finish()
	frames(2)
	print("10 sketches. The open sketch has %d curves." % ui.sketch.view.lines.size())
	ui.sketch.set_tool("select")
	bench("move the pointer, select", 100, func(i: int) -> void: aim2(Vector2(0.7 * i, 0.4 * i)))
	ui.sketch.set_tool("line")
	click2(Vector2(3, 3))
	bench("move the pointer, draw a line", 100, func(i: int) -> void: aim2(Vector2(0.7 * i + 4, 0.4 * i)))
	ui.sketch.set_tool("select")
	aim2(Vector2(10, 10))
	ui.right.trigger = 1.0
	frames()
	aim2(Vector2(16, 10))
	check(ui.sketch._drag, "the circle moves")
	bench("pull a circle", 60, func(i: int) -> void: aim2(Vector2(16 + 0.05 * i, 10)), true)
	ui.right.trigger = 0.0
	frames()
	bench("one command (construction)", 20, func(i: int) -> void:
		ui.exec({"cmd": "sketch.construction", "ids": [ui.sketch.view.lines.keys()[0]], "on": i % 2 == 0})
		frames(), true)
	ui.exec({"cmd": "new"})
	cad.exec({"cmd": "sketch.begin", "plane": "XY"})
	cad.exec({"cmd": "sketch.add", "kind": "rect", "points": [[0, 0], [120, 120]]})
	for i in 100:
		var p := Vector2(7 + 11.7 * (i % 10), 7 + 11.7 * (i / 10))
		cad.exec({"cmd": "sketch.add", "kind": "circle", "points": [p, p + Vector2(3, 0)]})
	var id: int = cad.get_state()["active_sketch"]
	var t := Time.get_ticks_usec()
	var done := [false]
	cad.connect("model_changed", func(_r: Dictionary) -> void: done[0] = true)
	cad.exec({"cmd": "feature.add", "type": "pad", "sketch": id, "length": "10"})
	while not done[0] or ui.part.bodies.is_empty():
		await process_frame
	var b: int = ui.part.bodies.keys()[0]
	ui.sync()
	side_view()
	print("Plate with 100 holes: %d triangles. Ready after %.0f ms." % [cad.face_triangles(b, 0).size() / 3, (Time.get_ticks_usec() - t) / 1000.0])
	bench("new solid: meshes", 5, func(_i: int) -> void: ui.part.load_bodies([b]))
	t = Time.get_ticks_usec()
	aim3(Vector3(60, 1, 10))
	print("%-52s %8.3f ms" % ["first time on a face", (Time.get_ticks_usec() - t) / 1000.0])
	check(ui.part.hover != null, "the pointer is on the solid")
	bench("move the pointer on a face", 100, func(i: int) -> void: aim3(Vector3(10 + i, 1.0, 10)))
	bench("move the pointer from face to face", 40, func(i: int) -> void: aim3(Vector3(60, 1, 10) if i % 2 else Vector3(0, 61, 5)))
	bench("move the pointer near the solid", 60, func(i: int) -> void: aim3(Vector3(i, 121, 10)))
	await large()
	quit(0)

## The number of drawings for one frame. It needs a window: start the test with xvfb-run and without --headless.
func draws(what: String) -> void:
	if DisplayServer.get_name() == "headless":
		return
	cam.current = true
	cam.global_transform = ui.head
	for i in 4:
		await process_frame
	print("%-52s %8d draw calls, %d triangles" % [what, Performance.get_monitor(Performance.RENDER_TOTAL_DRAW_CALLS_IN_FRAME), Performance.get_monitor(Performance.RENDER_TOTAL_PRIMITIVES_IN_FRAME)])

## A part with 40 solids, and a sketch with 300 curves and 60 dimensions.
func large() -> void:
	if cam == null:
		cam = Camera3D.new()
		cam.near = 0.02
		root.add_child(cam)
	ui.exec({"cmd": "new"})
	for i in 40:
		cad.exec({"cmd": "feature.add", "type": "cylinder" if i % 2 else "box", "x": "8", "y": "8", "z": "8", "radius": "4", "height": "9", "at": [12.0 * (i % 8), 12.0 * (i / 8), 0], "op": "new"})
	await solid("40 solids")
	ui.sync()
	side_view()
	bench("40 solids: move the pointer", 100, func(i: int) -> void: aim3(Vector3(i, 26, 8)))
	bench("40 solids: text and buttons of the hand panel", 100, func(_i: int) -> void: ui._show_prompt(DT))
	await draws("40 solids")
	ui.action("section")
	bench("40 solids: move the section view", 60, func(i: int) -> void: aim3(Vector3(i, 26, 8)))
	ui.section.stop()
	ui.action("magnifier")
	bench("40 solids: magnifier", 60, func(i: int) -> void: aim3(Vector3(i, 26, 8)))
	await draws("40 solids: magnifier")
	ui.action("magnifier")
	ui.exec({"cmd": "new"})
	cad.exec({"cmd": "sketch.begin", "plane": "XY"})
	shapes(60, true)
	ui.sync()
	ui.view.finish()
	frames(2)
	print("The sketch has %d curves." % ui.sketch.view.lines.size())
	ui.sketch.set_tool("select")
	bench("large sketch: move the pointer", 60, func(i: int) -> void: aim2(Vector2(0.7 * i, 0.4 * i)))
	ui.left.stick = Vector2(0, 0.5)
	bench("large sketch: change the size of the view", 60, func(_i: int) -> void: frames())
	ui.left.stick = Vector2.ZERO
	await draws("large sketch")
