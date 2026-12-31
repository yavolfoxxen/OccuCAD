# SPDX-License-Identifier: LGPL-2.1-or-later
# Random hand movements in a sketch with the real CAD core. It finds script errors, open undo groups and
# references to elements that are gone. The library for Linux must be in app/bin/.
# Run: godot --headless --path app -s res://vr/test/run_random_test.gd -- <first number> <seconds>
# Set TRACE=1 to see each step. Also examine the output for SCRIPT ERROR.
extends "run_core_test.gd"

const SketchView := preload("res://vr/sketch_view.gd")
const SIZE := 60.0
var rng := RandomNumberGenerator.new()
var log_: Array[String] = []

func _initialize() -> void:
	run.call_deferred()

func say(t: String) -> void:
	log_.append(t)
	if log_.size() > 12:
		log_.pop_front()
	if OS.get_environment("TRACE") != "":
		print(t)

## A place in the sketch. Many places are on an element, so that the tools find one.
func place() -> Vector2:
	var v: Node3D = ui.sketch.view
	if rng.randf() < 0.6 and not v.points.is_empty():
		return v.points[rng.randi() % v.points.size()]["p"]
	if rng.randf() < 0.6 and not v.lines.is_empty():
		var l: PackedVector2Array = v.lines.values()[rng.randi() % v.lines.size()]
		if not l.is_empty():
			var i := rng.randi() % l.size()
			return (l[i] + l[(i + 1) % l.size()]) * 0.5
	return Vector2(rng.randf_range(-SIZE, SIZE), rng.randf_range(-SIZE, SIZE)).snapped(Vector2.ONE)

func near(ref: Variant) -> bool:
	return ref == null or not ref.has("geo") or int(ref["geo"]) <= 0 or ui.sketch.view.lines.has(int(ref["geo"]))

func examine() -> bool:
	if not ui.right.trigger_held and not ui.keypad.visible and ui._depth != 0:
		return complain("an undo group stays open: %d" % ui._depth)
	if ui.active == 0:
		return true
	if not near(ui.sketch.hover):
		return complain("the element below the pointer is gone: %s" % [ui.sketch.hover])
	for s: Dictionary in ui.sketch.selection:
		if not near(s):
			return complain("a selected element is gone: %s" % [s])
	for p: Dictionary in ui.sketch.placed:
		if not near(p["ref"]):
			return complain("the start of a line is gone: %s" % [p])
	for q: Dictionary in ui.sketch.view.points:
		if not (q["p"] as Vector2).is_finite():
			return complain("a point has no position: %s" % [q])
	var v: Node3D = ui.sketch.view
	var fresh: Node3D = SketchView.new()
	root.add_child(fresh)
	fresh.load_sketch(v.data)
	for q: Node3D in [v, fresh]:
		q.rebuild(ui.sketch._w, ui.sketch.selection, false, true)
	var a := picture(v)
	var b := picture(fresh)
	fresh.free()
	for i in a.size():
		if a[i] != b[i]:
			return complain("the kept marks are not correct (%d): %s and %s" % [i, str(a[i]).left(600), str(b[i]).left(600)])
	return true

## All that the view shows. The view keeps the marks that did not change, and a new view makes all of them.
func picture(v: Node3D) -> Array:
	var out: Array = [v.tags, v.open_ends()]
	for m: ArrayMesh in [v._icons, v._curves]:
		out.append(m.surface_get_arrays(0) if m.get_surface_count() > 0 else [])
	for l: Label3D in v._labels:
		if l.visible:
			out.append([l.text, l.position, l.modulate, l.pixel_size])
	out.insert(0, out.size())
	return out

func complain(t: String) -> bool:
	check(false, t)
	print("Last steps:\n  " + "\n  ".join(log_))
	return false

func run() -> void:
	var a := OS.get_cmdline_user_args()
	var first := int(a[0]) if a.size() > 0 else 1
	var seconds := float(a[1]) if a.size() > 1 else 30.0
	make()
	var ids: Array = ui.sketch.DRAW.keys() + ui.sketch.FITS.keys() + ["trim", "extend", "mirror2d", "polar2d", "offset", "construction", "delete", "select_all", "connect_ends", "make_variable", "edit_text", "select"]
	var until := Time.get_ticks_msec() + int(seconds * 1000.0)
	var steps := 0
	var number := first
	while Time.get_ticks_msec() < until and fails == 0:
		rng.seed = number
		log_.clear()
		ui.keypad.visible = false
		cad.exec({"cmd": "new"})
		ui.sync()
		open_sketch()
		for i in 120:
			steps += 1
			if ui.active == 0:
				open_sketch()
			var k := rng.randi() % 13
			if ui.keypad.visible and rng.randf() < 0.7:
				var t: String = ["%d" % rng.randi_range(1, 40), "0", "-3", "size_1", "1/0"][rng.randi() % 5]
				say("%d type %s" % [number, t])
				ui.keypad.enter(t, true)
				ui.keypad.key("ok" if rng.randf() < 0.8 else "cancel")
				frames()
			elif k < 6:
				var p := place()
				say("%d click %s with %s" % [number, p, ui.sketch.tool])
				click2(p)
			elif k == 6:
				var p := place()
				var q := place()
				say("%d pull %s to %s with %s" % [number, p, q, ui.sketch.tool])
				aim2(p)
				ui.right.trigger = 1.0
				frames()
				for n in 3:
					aim2(p.lerp(q, (n + 1) / 3.0))
				if rng.randf() < 0.15:
					ui.right.high = true
					frames()
					ui.right.high = false
				if rng.randf() < 0.15:
					ui.left.low = true
					frames()
					ui.left.low = false
				ui.right.trigger = 0.0
				frames()
			elif k < 10:
				var id: String = ids[rng.randi() % ids.size()]
				say("%d action %s, selection %s" % [number, id, ui.sketch.selection])
				ui.action(id)
				frames()
			elif k == 10:
				var b: String = ["low", "high", "click"][rng.randi() % 3]
				var h: Variant = ui.right if rng.randf() < 0.6 else ui.left
				say("%d push %s of the %s hand" % [number, b, "first" if h == ui.right else "second"])
				push(b, h)
			elif k == 11:
				var v := Vector2.from_angle(rng.randf() * TAU)
				say("%d thumbstick %s" % [number, v])
				stick(v)
			else:
				var s: Array = ui.sketch.suggestions()
				if not s.is_empty():
					var id: String = s[rng.randi() % s.size()]
					say("%d hand panel %s, selection %s" % [number, id, ui.sketch.selection])
					ui.action(id)
					frames()
			if not examine():
				break
		number += 1
	print("%d steps, seeds %d to %d, %d failures" % [steps, first, number - 1, fails])
	quit(1 if fails > 0 else 0)
