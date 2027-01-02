# SPDX-License-Identifier: LGPL-2.1-or-later
## Tests the types of a dimension (dimension_types.gd). It calls the functions directly, with the core. It does not simulate the headset, the hands or the controllers.
## Run: godot --headless --path app -s res://tests/dimension_types_test.gd
extends SceneTree

const T := preload("res://vr/dimension_types.gd")
var count := 0
var fails := 0
var v: Node


func check(ok: bool, what: String) -> void:
	count += 1
	if not ok:
		fails += 1
		print("FAIL: ", what)


func near(a: float, b: float, what: String) -> void:
	check(absf(a - b) < 1e-3, "%s: %s, not %s" % [what, a, b])


func _initialize() -> void:
	create_timer(60.0).timeout.connect(func() -> void:
		print("FAIL: the test did not complete in 60 seconds")
		quit(1))
	run.call_deferred()


func add(kind: String, points: Array) -> int:
	return int(v.exec({"cmd": "sketch.add", "kind": kind, "points": points})["ids"][0])


func e(g: int, pos: int = 0) -> Dictionary:
	return {"geo": g, "pos": pos}


## Selects, starts "Dimension", takes the type and types the value. Gives the new constraint.
func size(refs: Array, t: String, text: String) -> Dictionary:
	var s: Variant = v.sketch
	s.selection.assign(refs)
	s._apply("dimension", s.fit("dimension"))
	check(not s._dim.is_empty(), "the tool waits for a type: " + t)
	check(s.prompt().contains("Thumbstick"), "the prompt names the thumbstick")
	for i in 5:
		if s._dim_kind(Vector2.ZERO) != t:
			s._next_kind(s._dim_kind(Vector2.ZERO), 1)
	check(s._dim_kind(Vector2.ZERO) == t, "the type " + t)
	s.ask_kind()
	check(v.keypad.visible, "the number pad is open: " + t)
	v.keypad.enter(text, true)
	v.keypad.key("ok")
	return last(t)


func tags() -> Array:
	v.sketch.view.rebuild(0.1, [])
	return v.sketch.view.tags


func last(t: String) -> Dictionary:
	var l: Array = v.sketch.view.data["constraints"]
	check(l[-1]["type"] == t, "the new constraint is %s, not %s" % [t, l[-1]["type"]])
	return l[-1]


func run() -> void:
	var cad := ClassDB.instantiate("VrCad") as Node
	root.add_child(cad)
	v = load("res://vr/vr_root.tscn").instantiate()
	v.simulated = true   # Do not read the controllers.
	root.add_child(v)
	v.set_process(false)
	v.setup(cad)
	v.exec({"cmd": "sketch.begin", "plane": "XY"})
	await process_frame
	var s: Variant = v.sketch
	s._w = 0.1   # The distance of the eye sets this width.
	var w: Variant = s.view
	s.set_tool("dimension")
	# A hole and an edge
	var l := add("line", [[0, 0], [50, 0]])
	for i in 2:
		v.exec({"cmd": "sketch.constrain", "type": "lock", "a": e(l, i + 1)})
	var c := add("circle", [[20, -10], [23, -10]])
	near(T.value(w, "gap", [e(c), e(l)]), 7, "nearest edge")
	near(T.value(w, "far", [e(c), e(l)]), 13, "farthest edge")
	near(T.value(w, "distance", [e(c), e(l)]), 10, "centre")
	var k := size([e(l), e(c)], "gap", "5")
	near(w.point_of(e(c, 3)).y, -5.0 - w.radius_of(c), "the hole is below the line")
	check(tags().any(func(t: Dictionary) -> bool: return t["type"] == "gap" and t["text"] == "5"), "the mark of the size")
	# The type changes later. The sketch does not move.
	var y: float = w.point_of(e(c, 3)).y
	s.set_tool("select")
	s.selection.assign([{"constraint": k["id"]}])
	s.change_kind(1)
	near(last("distance")["value"], absf(y), "the distance of the centre")
	near(w.point_of(e(c, 3)).y, y, "the hole did not move")
	s.change_kind(1)
	near(last("far")["value"], absf(y) + w.radius_of(c), "the farthest edge")
	# A hole in a round plate
	var plate := add("circle", [[100, 0], [130, 0]])
	var hole := add("circle", [[110, 0], [112, 0]])
	near(T.value(w, "gap", [e(hole), e(plate)]), 18, "the smallest wall")
	near(T.value(w, "far", [e(plate), e(hole)]), 38, "the largest wall")
	near(T.value(w, "gap", [e(plate), e(-2)]), 70, "a circle and an axis")
	size([e(plate), e(hole)], "gap", "3")
	var d: float = (w.point_of(e(plate, 3)) as Vector2).distance_to(w.point_of(e(hole, 3)))
	near(w.radius_of(plate) - d - w.radius_of(hole), 3, "the wall")
	# Two circles with a common centre have one type only.
	var ring := add("circle", [[300, 0], [310, 0]])
	var ring2 := add("circle", [[300, 0], [304, 0]])
	check(T.types(w, [e(ring), e(ring2)]).is_empty(), "a common centre")
	s.selection.assign([e(ring), e(ring2)])
	s._apply("dimension", s.fit("dimension"))
	v.keypad.enter("2", true)
	v.keypad.key("ok")
	near(w.radius_of(ring) - w.radius_of(ring2), 2, "the wall of a ring")
	# An arc
	var a := add("arc_center", [[200, 0], [210, 0], [200, 10]])
	near(T.value(w, "arc_length", [e(a)]), 10 * PI / 2, "the length of an arc")
	size([e(a)], "arc_angle", "120")
	near(rad_to_deg(T.span(w, a)), 120, "the angle of the arc")
	check(tags().any(func(t: Dictionary) -> bool: return t["type"] == "arc_angle" and t["text"] == "120\u00b0"), "the mark has degrees")
	size([e(a)], "arc_length", "30")
	near(T.span(w, a) * w.radius_of(a), 30, "the new length")
	# The diameter of a shaft
	var h := add("line", [[-30, 10], [-30, 40]])
	k = size([e(h), e(-2)], "axis_diameter", "50")
	near(w.point_of(e(h, 1)).x, -25, "half of the diameter")
	check(tags().any(func(t: Dictionary) -> bool: return t["type"] == "axis_diameter" and t["text"] == "Dia 50"), "the mark has the sign")
	s.set_tool("select")
	s.selection.assign([{"constraint": k["id"]}])
	check(s.prompt().contains("Thumbstick"), "the prompt for a selected dimension")
	s.change_kind(-1)
	check(last("distance")["expr"] == "25", "half of the value")
	s.change_kind(1)
	check(last("axis_diameter")["expr"] == "50", "the full value again")
	# A new dimension starts with the type that the user selected last. Undo removes one change.
	s.set_tool("dimension")
	s.selection.assign([e(h, 2), e(-2)])
	s._apply("dimension", s.fit("dimension"))
	check(s._dim_kind(Vector2.ZERO) == "axis_diameter", "the last type is the first one")
	s.back()
	check(s._dim.is_empty(), "B stops the dimension")
	v.exec({"cmd": "undo"})
	check(last("distance")["expr"] == "25", "Undo gives the type before")
	# Spoken types
	s.set_tool("select")
	s.selection.assign([e(a)])
	v.action("size_arc_length")
	check(v.keypad.visible, "the number pad for the length of the arc")
	v.keypad.key("cancel")
	s.selection.assign([e(c), e(l)])
	v.spoken.voice_command("farthest edge", v.spoken._phrases().get("farthest edge", ""), "", "")
	check(v.keypad.visible, "the spoken words \"farthest edge\"")
	print("%d checks, %d failures" % [count, fails])
	quit(1 if fails else 0)
