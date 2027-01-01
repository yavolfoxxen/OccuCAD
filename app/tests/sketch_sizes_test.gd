# SPDX-License-Identifier: LGPL-2.1-or-later
## Tests the sizes that the user says while a shape is in progress. It calls the functions directly, with the core.
## It uses no speech, and it does not simulate the headset, the hands or the controllers.
## Run: godot --headless --path app -s res://tests/sketch_sizes_test.gd
extends "res://tests/sketch_tools_test.gd"

const U := preload("res://vr/util.gd")


func run() -> void:
	if not ClassDB.can_instantiate("VrCad"):
		print("FAIL: the core library is not loaded")
		quit(1)
		return
	for t: String in ["line", "angles", "chain", "tangent", "rect", "circle", "sides", "slot", "rect3", "arcs", "ellipse", "copies_of", "text", "refuse", "before", "label", "stopped", "again", "line_again"]:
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
		check(ui.errors.is_empty(), "%s: no errors: %s" % [t, ui.errors])
		check(ui.depth == 0, "%s: each group has an end" % t)
		ui.queue_free()
	print("sketch_sizes_test: %d checks, %d failures" % [count, fails])
	quit(1 if fails > 0 else 0)


## Sets points with the tool, and then uses the sizes. A size is an expression, or [name, expression].
func say(tool: String, points: Array, sizes: Array, pointer: Vector2) -> bool:
	ed.set_tool(tool)
	ed._last_ids = []
	for p: Vector2 in points:
		ed._place(at(p.x, p.y))
	ed.cursor = at(pointer.x, pointer.y)
	return use(sizes)


func use(sizes: Array) -> bool:
	return ed.use_sizes(sizes.map(func(s: Variant) -> Dictionary: return {"name": s[0], "expr": s[1]} if s is Array else {"name": "", "expr": s}))


func exprs(type: String) -> Array:
	var l := constraints(type).map(func(k: Dictionary) -> String: return str(k["expr"]))
	l.sort()
	return l


func close(a: Vector2, b: Vector2) -> bool:
	return a.distance_to(b) < 1e-3


func ends(i: int = 0) -> PackedVector2Array:
	var l: PackedVector2Array = ed.view.lines[int(ed._last_ids[i])]
	return PackedVector2Array([l[0], l[-1]])


func clear() -> void:
	if not ed.view.lines.is_empty():
		ui.exec({"cmd": "sketch.delete", "ids": ed.view.lines.keys()})


func t_line() -> void:
	check(ed.size_names().is_empty(), "no shape is in progress")
	check(say("line", [Vector2(20, 10)], ["10 mm", ["angle", "45"]], Vector2(50, 10)), "a length and an angle")
	check(close(ends()[1], Vector2(20, 10) + Vector2.from_angle(PI / 4) * 10), "the end of the line: %s" % [ends()])
	check(exprs("distance") == ["10 mm"] and exprs("angle") == ["45"], "the two dimensions: %s %s" % [exprs("distance"), exprs("angle")])
	check(ed.placed.size() == 1 and ed.size_names() == ["length", "angle"], "the chain continues")
	check(ui.pad.is_empty(), "no number pad")
	var n: int = ui.state["undo_count"] if ui.state.has("undo_count") else 0
	ui.exec({"cmd": "undo"})
	check(ed.view.lines.is_empty(), "one Undo removes the line (%d)" % n)
	check(say("line", [Vector2(0, 0)], ["30"], Vector2(0, 5)) and close(ends()[1], Vector2(0, 30)), "the length only: the direction to the pointer")
	check(say("line", [Vector2(40, 0)], [["angle", "-30"]], Vector2(60, 0)) and close(ends()[1], Vector2(40, 0) + Vector2.from_angle(-PI / 6) * 20), "the angle only: the length to the pointer")
	check(ui.pad.get("title") == "Length of the line", "then the app offers the length")


func t_angles() -> void:
	for v: int in [0, 20, 90, 135, 180, 200, 270, 300, 360, -20, -90, -135, -180]:
		clear()
		check(say("line", [Vector2(20, -7)], ["15", ["angle", str(v)]], Vector2(21, 30)), "the angle %d" % v)
		ui.sync()
		check(close(ends()[1], Vector2(20, -7) + Vector2.from_angle(deg_to_rad(v)) * 15), "%d: %s" % [v, ends()])
		var all := constraints("angle").size() + constraints("horizontal").size() + constraints("vertical").size()
		check(all == 1, "%d: one constraint for the direction, %d" % [v, all])
		if constraints("angle").size() == 1:   # The dimension controls the line.
			var k: Dictionary = constraints("angle")[0]
			check(not k.get("reference", false) and absf(float(k["value"]) - absf(wrapf(v, -180, 180))) < 1e-3, "%d: the value %s" % [v, k["value"]])


func t_chain() -> void:
	say("line", [Vector2(0, 0)], ["20", ["angle", "0"]], Vector2(5, 5))
	check(use(["10", ["angle", "90"]]) and use(["20", ["angle", "180"]]), "a chain of spoken lines")
	check(close(ends()[1], Vector2(0, 10)), "the position after three lines: %s" % [ends()])
	check(ed.view.lines.size() == 3 and constraints("coincident").size() == 2, "the lines have connections")


func t_tangent() -> void:
	say("line", [Vector2(0, 0)], ["20", ["angle", "0"]], Vector2(5, 5))
	ed._arc = true
	check(ed.size_names() == ["radius", "angle"], "a tangent arc has a radius and an angle")
	ed.cursor = at(30, 1)
	check(use(["5", ["angle", "90"]]), "a tangent arc")
	check(exprs("radius") == ["5"] and close(ed.placed[0]["p"], Vector2(25, 5)), "the end of the arc: %s" % [ed.placed])
	ed._arc = true
	ed.cursor = at(25, 40)
	check(not use(["5"]) and ui.said.contains("side"), "the pointer must be at the side: " + ui.said)
	ed.cursor = at(35, 15)
	check(use([["radius", "10"]]) and close(ed.placed[0]["p"], Vector2(35, 15)), "only the radius: %s" % [ed.placed])


func t_rect() -> void:
	check(say("rect", [Vector2(0, 0)], ["40", "20"], Vector2(-3, 8)), "a width and a height")
	check(exprs("distance") == ["20", "40"], "the sizes: %s" % [exprs("distance")])
	check(ed.view.lines.values().any(func(l: PackedVector2Array) -> bool: return close(l[0], Vector2(-40, 20))), "the pointer gives the side")
	clear()
	check(say("rect_center", [Vector2(0, 0)], [["height", "20"], ["width", "40"]], Vector2(3, 8)), "the names change the sequence")
	check(close(ends()[0].abs(), Vector2(20, 10)) and absf(ends()[0].x - ends()[1].x) > 39.9, "the width is horizontal: %s" % [ends()])
	clear()
	check(say("rect", [Vector2(0, 0)], ["40"], Vector2(3, 8)) and ui.pad.get("title") == "Height" and ui.pad["value"] == "8", "one size: the app asks for the other: %s" % [ui.pad])
	ui.answer("12")
	check(exprs("distance") == ["12", "40"], "the answer completes the rectangle: %s" % [exprs("distance")])


func t_circle() -> void:
	check(say("circle", [Vector2(5, 5)], ["20"], Vector2(9, 5)) and exprs("diameter") == ["20"], "a diameter")
	clear()
	check(say("circle", [Vector2(5, 5)], [["radius", "10 mm"]], Vector2(9, 5)) and absf(ed.view.radius_of(int(ed._last_ids[0])) - 10) < 1e-6, "a radius")
	clear()
	U.inches = true
	check(say("circle", [Vector2(5, 5)], ["2"], Vector2(9, 5)) and absf(ed.view.radius_of(int(ed._last_ids[0])) - 25.4) < 1e-6, "a number without a unit is in inches")
	U.inches = false


func t_sides() -> void:
	ed.sides = 6
	check(say("polygon", [Vector2(0, 0)], ["8"], Vector2(9, 0)) and ed.sides == 8 and ed.placed.size() == 1, "a number without a unit is the number of sides")
	check(use(["10 mm"]) and exprs("radius") == ["10 mm"] and ed.view.lines.size() == 9, "a number with a unit is the radius")


func t_slot() -> void:
	check(say("slot", [Vector2(0, 0)], ["30", "8", ["angle", "90"]], Vector2(9, 0)), "a slot with an angle")
	check(exprs("distance") == ["30"] and exprs("radius") == ["(8)/2"] and constraints("vertical").size() > 0, "the sizes of the slot")
	clear()
	check(say("slot", [Vector2(0, 0)], ["30"], Vector2(9, 0)) and ed.placed.size() == 2 and ed.size_names() == ["width"], "the length only: the width is next")
	check(use([["radius", "4"]]) and exprs("radius") == ["(8)/2"], "then the width: %s" % [exprs("radius")])


func t_rect3() -> void:
	check(say("rect3", [Vector2(0, 0)], ["30", "8", ["angle", "30"]], Vector2(9, 0)), "an inclined rectangle")
	check(exprs("distance") == ["30", "8"] and exprs("angle") == ["30"], "its sizes: %s %s" % [exprs("distance"), exprs("angle")])
	clear()
	check(say("rect3", [Vector2(0, 0), Vector2(20, 0)], ["8"], Vector2(9, -4)) and exprs("distance") == ["8"], "the width only")
	check(ed.view.lines.values().any(func(l: PackedVector2Array) -> bool: return absf(l[0].y + 8) < 1e-3), "the pointer gives the side")


func t_arcs() -> void:
	check(say("arc_center", [Vector2(0, 0)], ["10", ["angle", "-90"]], Vector2(9, 0)), "an arc")
	var l: PackedVector2Array = ed.view.lines[int(ed._last_ids[0])]
	check(exprs("radius") == ["10"] and l[l.size() / 2].y < -5, "a negative angle goes to the right: %s" % [l[l.size() / 2]])
	clear()
	check(say("arc_slot", [Vector2(0, 0)], ["20", ["angle", "200"], "6"], Vector2(9, 0)), "a curved slot")
	check(exprs("distance") == ["20"] and exprs("radius") == ["(6)/2"], "its sizes: %s %s" % [exprs("distance"), exprs("radius")])
	clear()
	check(say("arc_slot", [Vector2(0, 0), Vector2(20, 0)], [["angle", "90"]], Vector2(9, 9)) and ed.placed.size() == 3, "the angle only")
	check(use(["6"]) and exprs("radius") == ["(6)/2"], "then the width")


func t_ellipse() -> void:
	check(say("ellipse", [Vector2(0, 0)], ["20", "8"], Vector2(9, 0)), "an ellipse")
	check(exprs("distance") == ["20", "8"], "the two radii: %s" % [exprs("distance")])
	clear()
	check(say("ellipse", [Vector2(0, 0), Vector2(0, 15)], ["8"], Vector2(9, 0)) and exprs("distance") == ["8"], "the second radius")


func t_copies_of() -> void:
	var g := line(Vector2(0, 0), Vector2(5, 0))
	for tool: String in ["linear2d", "copy2d", "turn2d"]:
		ed.set_tool("select")
		ed.selection.assign([{"geo": g, "pos": 0}])
		ed.tool = tool
		ed.placed.clear()
		ed._place(at(0, 0))
		ed.cursor = at(3, 0)
		var before: int = ed.view.lines.size()
		check(use([["angle", "90"]] if tool == "turn2d" else ["30", ["angle", "90"]]), tool)
		check(tool == "turn2d" or ed.view.lines.size() > before, tool + " makes copies")
	check(absf(ed.view.lines[g][1].x - ed.view.lines[g][0].x) < 1e-3, "the line has a new direction: %s" % [ed.view.lines[g]])


func t_text() -> void:
	ed.set_tool("text")
	ed._place(at(0, 0))
	check(ed.size_names().is_empty(), "a text without words has no size")
	ed._text = preload("res://vr/letters.gd").shape("Hi")
	ed._text["text"] = "Hi"
	ed.cursor = at(30, 0)
	check(use(["10", ["angle", "90"]]), "a text")
	check(constraints("distance").size() == 1 and constraints("vertical").size() == 1, "its sizes: %s" % [constraints()])


func t_refuse() -> void:
	check(not use(["10"]) and ui.said != "", "no shape")
	check(not say("circle", [Vector2(0, 0)], ["10", "20"], Vector2(9, 0)) and ed.placed.size() == 1, "too many sizes: " + ui.said)
	check(not say("rect", [Vector2(0, 0)], ["10", ["angle", "20"]], Vector2(9, 0)), "a rectangle has no angle: " + ui.said)
	check(not say("line", [Vector2(0, 0)], ["10", "20"], Vector2(9, 0)), "a line has one length: " + ui.said)
	check(not say("line", [Vector2(0, 0)], ["0", ["angle", "20"]], Vector2(9, 0)), "no length: " + ui.said)
	check(not say("line", [Vector2(0, 0)], [["angle", "20"]], Vector2(0, 0)) and ui.said.contains("pointer"), "no distance to the pointer: " + ui.said)
	check(not say("arc_slot", [Vector2(0, 0)], ["10", ["width", "5"]], Vector2(9, 0)) and ed.placed.size() == 1, "no angle: " + ui.said)
	check(ed.view.lines.is_empty(), "nothing changed")


## The sizes that the user says before the first point: "line ten millimeters forty five degrees"
func t_before() -> void:
	for k: Array in [["line", "10 mm", "45"], ["rect", "40", "20"], ["slot", "30", "8"], ["circle", "20", ""]]:
		clear()
		ed.set_tool(k[0])
		ed.spoken = k[1]
		ed.spoken2 = k[2]
		ed._place(at(3, 4))
		ed._use_spoken()
		check(not ed.view.lines.is_empty() and ed.spoken == "", "%s with its sizes" % k[0])
		if k[0] == "line":
			check(exprs("angle") == ["45"], "the line has its angle")
	ed.set_tool("rect")
	ed.spoken = "40"
	ed._place(at(3, 4))
	ed._use_spoken()
	check(ui.pad.get("title") == "Height" and ui.pad["value"] == "10", "the app asks for the height: %s" % [ui.pad])


## The arc of an angle from the X axis must show the angle that the text tells.
func t_label() -> void:
	for v: int in [45, 135, -45, -135]:
		clear()
		say("line", [Vector2(20, 10)], ["5", ["angle", str(v)]], Vector2(50, 10))
		var k: Dictionary = constraints("angle")[0]
		var refs: Array[Dictionary] = [k["a"], k["b"]]
		var x: Variant = Geometry2D.line_intersects_line(Vector2.ZERO, Vector2.RIGHT, Vector2(20, 10), Vector2.from_angle(deg_to_rad(v)))
		var text_at: Vector2 = ed.view._dimension(U.Ribbons.new(), "angle", refs, 1.0, Color.WHITE, null, 1) - x
		var turn := absf(rad_to_deg(text_at.angle_to(Vector2.from_angle(deg_to_rad(v)))))
		check(absf(minf(turn, 180.0 - turn) - absf(v) * 0.5) < 0.1, "%d: the text is in the middle of the angle, %s" % [v, turn])


## Undo and B between two sizes
func t_stopped() -> void:
	say("line", [Vector2(0, 0)], ["20", ["angle", "30"]], Vector2(5, 5))
	ui.exec({"cmd": "undo"})
	check(ed.view.lines.is_empty() and ed.placed.size() == 1 and ed.size_names() == ["length", "angle"], "after Undo, the first point stays for a correction")
	ed.back()
	check(ed.placed.is_empty() and ed.size_names().is_empty() and not use(["10"]), "B removes it")
	check(say("line", [Vector2(0, 0)], ["20", ["angle", "30"]], Vector2(5, 5)) and ed.view.lines.size() == 1, "a new line after that")
	ed.back()
	check(ed.size_names().is_empty(), "B stops the chain")
	check(say("slot", [Vector2(0, 0)], ["30"], Vector2(9, 0)) and ed.back() and ed.size_names() == ["length", "width", "angle"], "B goes back to the length of a slot")
	check(use(["25", "8"]) and exprs("distance").has("25") and not exprs("distance").has("30"), "the slot has only the new length: %s" % [exprs("distance")])


## The app understood an incorrect number. The user says the sizes again, and this replaces the shape.
func t_again() -> void:
	check(say("rect", [Vector2(5, 5)], ["40", "20"], Vector2(50, 50)), "a box")
	check(ed.size_names() == ["width", "height"] and ed.size_hint().begins_with("To correct"), "the box can change: %s" % ed.size_hint())
	check(use([["width", "50"]]), "a new width")
	check(exprs("distance") == ["20", "50"] and ed.view.lines.size() == 4, "one box, and the height stays: %s, %d" % [exprs("distance"), ed.view.lines.size()])
	check(use(["60", "30"]) and exprs("distance") == ["30", "60"], "two new sizes: %s" % [exprs("distance")])
	check(not use([["width", "0"]]) and exprs("distance") == ["30", "60"], "an incorrect size changes nothing: %s" % [exprs("distance")])
	ui.exec({"cmd": "undo"})
	check(ed.view.lines.is_empty() and ed.size_names().is_empty(), "one Undo removes the box")
	check(say("circle", [Vector2(0, 0)], ["10"], Vector2(5, 0)) and use(["12"]) and exprs("diameter") == ["12"], "a circle: %s" % [exprs("diameter")])
	line(Vector2(100, 0), Vector2(120, 0))
	check(ed.size_names().is_empty(), "after a different change, the sizes are for a new shape")
	clear()
	for q: Array in [["slot", ["30", "8"], ["40"], 1], ["rect3", ["30", "8"], ["20", "10"], 1], ["ellipse", ["20", "10"], ["30"], 1], ["arc_center", ["10", ["angle", "90"]], ["15"], 1], ["polygon", ["10 mm"], ["12 mm"], 1]]:
		check(say(q[0], [Vector2(0, 0)], q[1], Vector2(20, 5)), "%s: the shape" % q[0])
		var n: int = ed.view.lines.size()
		var all: int = constraints().size()
		check(use(q[2]) and ed.view.lines.size() == n and constraints().size() == all, "%s: the new shape replaces it: %d, %d" % [q[0], ed.view.lines.size(), constraints().size()])
		clear()


func t_line_again() -> void:
	check(say("line", [Vector2(5, 5)], ["10", ["angle", "0"]], Vector2(50, 5)), "a line")
	check(use(["20", ["angle", "90"]]), "the next line")
	ui.exec({"cmd": "undo"})
	check(ed.view.lines.size() == 1 and ed.placed.size() == 1 and close(ed.placed[0]["p"], Vector2(15, 5)), "Undo brings the start of the second line back: %s" % [ed.placed])
	check(use(["30", ["angle", "90"]]) and close(ends()[1], Vector2(15, 35)) and exprs("distance") == ["10", "30"], "the correct line: %s" % [ends()])
