# SPDX-License-Identifier: LGPL-2.1-or-later
# The short lessons after the first part. Each one has a part (or a scan) to start with, and a function that finds the step.
# A function gets the panel of the lesson (lesson.gd) and gives [step, instruction, control, tools].
# To add a lesson: a row in LIST, its objects in `prepare`, and its steps in `find`.
extends RefCounted

const Actions := preload("actions.gd")
const U := preload("util.gd")
const LIST := {
	"part": {"title": "First part", "about": "Draw a plate and make a hole.", "minutes": 4, "steps": 9, "end": "The plate with a hole is complete. To change a size, open the history. To move the model, hold the grip of the second hand."},
	"holes": {"title": "Holes and fillets", "about": "Make a hole, round an edge.", "minutes": 3, "steps": 9, "end": "The hole and the fillet are complete. Each size stays in the history, and you can change it at any time."},
	"scan": {"title": "Scan", "about": "Make a solid from a scan.", "minutes": 4, "steps": 8, "end": "The solid has the size of the scan. The scan stays visible. To hide it, open the history."},
	"sculpture": {"title": "Sculpture", "about": "Make a clay grip for a rod.", "minutes": 5, "steps": 9, "end": "The clay has the exact space for the rod. The two objects stay separate, and you can change each one later. To combine them, open the history."},
	"print": {"title": "Print", "about": "Make a file for a 3D printer.", "minutes": 2, "steps": 6, "end": "The file is ready in the folder of the parts. Open it in the program of your 3D printer."},
}
const SCAN_FILE := "user://lesson_scan.xyz"
const OBJECT := 20000          # Points of the object in the scan, and of the table

## Makes the objects of the lesson in the new part.
static func prepare(id: String, ui: Node3D) -> bool:
	var add := func(type: String, op: String, size: Array, at: Array) -> bool:
		return ui.exec({"cmd": "feature.add", "type": type, "op": op, "x": str(size[0]), "y": str(size[1]), "z": str(size[2]), "at": at}).get("ok", false)
	match id:
		"holes":
			return add.call("box", "new", [60, 40, 10], [0, 0, 0])
		"sculpture":
			return add.call("box", "new", [12, 12, 60], [0, 0, 0])
		"print":   # The large side is at the top, so the part needs support in this position.
			return add.call("box", "new", [16, 16, 24], [0, 0, 0]) and add.call("box", "add", [60, 40, 6], [0, 0, 24])
	return true

## Writes a scan: a cylinder on a table, and some incorrect points in the air.
static func write_scan() -> void:
	var rng := RandomNumberGenerator.new()
	rng.seed = 5
	var out := PackedStringArray()
	for i in OBJECT:   # The side and the top have the same density.
		var a := rng.randf() * TAU
		var top := rng.randf() < 0.16
		var r := 15.0 * sqrt(rng.randf()) if top else 15.0
		out.append("%.3f %.3f %.3f 150 170 190" % [cos(a) * r, sin(a) * r, 40.0 if top else rng.randf() * 40.0])
	for i in OBJECT:
		out.append("%.3f %.3f %.3f 120 110 100" % [rng.randf_range(-50, 50), rng.randf_range(-50, 50), rng.randf_range(-0.05, 0.05)])
	for i in 60:
		out.append("%.3f %.3f %.3f 200 200 200" % [34 + rng.randf(), 34 + rng.randf(), 46 + rng.randf()])
	var f := FileAccess.open(SCAN_FILE, FileAccess.WRITE)
	f.store_string("\n".join(out) + "\n")
	f.close()

static func find(id: String, l: Object) -> Array:
	match id:
		"holes":
			return _holes(l)
		"scan":
			return _scan(l)
		"sculpture":
			return _sculpture(l)
		"print":
			return _print(l)
	return []

## The user must select an item of the model first, but a different tool operates.
static func _other(l: Object, n: int) -> Array:
	return [n, "This is a different tool. Push %s to stop it." % l._key("B"), "B", []]

## The steps to make a hole directly on the top face: the tool, the position, the size. n: the number of the first step
static func hole(l: Object, n: int) -> Array:
	var ui: Node3D = l.ui
	var part: Object = ui.part
	if part.tool != "hole":
		return l.start_tool(n, "hole", "Now make a hole. ") if part.tool == "select" else _other(l, n)
	if part.want() == "points":
		return [n + 1, "Point to the large top face, near a corner. Pull the trigger.", "trigger", []]
	if ui.table.visible and ui._table_kind == "screws":
		return [n + 2, "The table has the usual screws. Push \"Screw\" in the row \"M5\".", "trigger", []]
	if part.want() == "diameter" and ui.can_speak():
		return [n + 2, "Type the diameter, or hold the trigger of the second hand and say it: \"%s\". Then push OK." % ("zero point two" if U.inches else "five"), "trigger", []]
	if part.want() == "diameter":
		return [n + 2, "Type the diameter and push OK. For a screw, push \"Screw size\" on the number pad.", "trigger", []]
	return [n + 3, "The hole goes through the full plate. Pull the trigger to accept it.", "trigger", []]

static func _holes(l: Object) -> Array:
	var ui: Node3D = l.ui
	var part: Object = ui.part
	if ui.active != 0:
		return [2, "This lesson needs no sketch. Push %s to undo it." % l._key("X"), "X", ["undo"]]
	var fillets: Array = l._features("fillet")
	if l._features("hole").is_empty():
		if ui.view._grab > 0:
			l.did["move"] = true
		if not l.did.has("move"):
			return [1, "This plate is the start. Hold the grip of the second hand and move your hand. The model moves with it.", "grip", []]
		return hole(l, 2)
	if fillets.is_empty():
		l.did.erase("radius")
		if part.tool == "fillet":
			if ui.keypad.blocks():
				return [8, "Type the radius, for example %s. Push OK." % ("0.1" if U.inches else "3"), "trigger", []]
			if part.picks.is_empty():
				return [6, "Point to an outer edge of the plate. Pull the trigger.", "trigger", []]
			return [7, "The edge is selected. Push %s to continue." % l._key("A"), "A", []]
		if part.tool != "select":
			return _other(l, 6)
		if not part.sel.is_empty() and part.sel[-1]["kind"] == "edge":
			return l.start_tool(7, "fillet")
		return [6, "Now round an edge. Point to an outer edge of the plate. Pull the trigger to select it.", "trigger", []]
	var now := str(fillets[-1].get("radius", ""))
	if not l.did.has("radius"):
		l.did["radius"] = now
	if l.did["radius"] != now and not part.handle.held and not ui.keypad.visible:
		return [l.count() + 1]
	if part.tool != "select":
		return _other(l, 9)
	if ui.keypad.visible:
		return [9, "Type the new radius. Push OK.", "trigger", []]
	if part.handle.held:
		return [9, "Move your hand. The radius changes. Release the trigger to accept it.", "trigger", []]
	if part.selected_feature() == int(fillets[-1]["id"]) and part.handle.valid:
		return [9, "Point to the arrow. Hold the trigger and pull the arrow to change the radius.", "trigger", []]
	return [9, "You can change each size later. Point to the round face. Pull the trigger to select it.", "trigger", []]

static func _scan(l: Object) -> Array:
	var ui: Node3D = l.ui
	var s: Object = ui.scan
	if not l._features("pad").is_empty():
		return [l.count() + 1]
	if not s.active:
		return [maxi(l.step, 1), "The scan is closed. Push \"Stop\", and start the lesson again.", "trigger", []]
	if s.state.get("busy", false) or s.state.is_empty():
		return [maxi(l.step, 1), "Wait. The app calculates.", "", []]
	var n := int(s.state.get("alive", 0))
	var red := int(s.state.get("selected", 0))
	if n < OBJECT * 0.9:
		return [maxi(l.step, 1), "Too many points are gone. Push %s to undo it." % l._key("X"), "X", ["undo"]]
	if n > OBJECT * 1.5:   # The table is there.
		l.did.erase("loose")
		if red == 0:
			return l.start_tool(1, "scan_table", "This scan shows a cylinder on a table. ")
		return l.start_tool(2, "scan_delete", "The points of the table are red. ")
	if not l.did.has("loose"):
		l.did["loose"] = n
	if n >= l.did["loose"]:   # The incorrect points are there.
		if red == 0:
			return l.start_tool(3, "scan_clean", "Some points in the air are not correct. ")
		return l.start_tool(4, "scan_delete", "The incorrect points are red. ")
	if ui.keypad.blocks():
		return [8, "The app proposes a usual size. Push OK for the diameter and for the length.", "trigger", []]
	if s._fit.get("shape", "") == "cylinder":
		return l.start_tool(7, "scan_solid", "The app found the cylinder. ")
	if s.tool == "scan_cylinder":
		return [6, "Point to the side of the cylinder. Pull the trigger.", "trigger", []]
	return l.start_tool(5, "scan_cylinder")

static func _sculpture(l: Object) -> Array:
	var ui: Node3D = l.ui
	var clay: Object = ui.clay
	if ui.active != 0:
		return [1, "This lesson needs no sketch. Push %s to undo it." % l._key("X"), "X", ["undo"]]
	var kept: Array = ui.state.get("sculptures", [])
	if not clay.active:
		if not kept.is_empty():
			if l.did.has("cut"):
				return [l.count() + 1]
			return [maxi(l.step, 3), "The sculpture is not complete. Open the history. Push \"Edit\" in the row of the sculpture.", "trigger", ["history"]]
		if ui.table.visible and ui._table_kind == "message":
			return [2, "Push \"Ball of clay\".", "trigger", []]
		return l.start_tool(1, "sculpture", "This rod needs a grip for the hand. ") if ui.part.tool == "select" else _other(l, 1)
	var version := int(clay.state.get("version", 0))
	if clay._stroke or clay._hold != null or clay.state.is_empty():   # The step changes after the movement.
		return [l.step, l._text, l.key, l.tools]
	if not l.did.has("clay"):
		if not clay.can_undo:
			return [3, "Move the ball of the pointer to the clay. Hold the trigger and move your hand to add clay.", "trigger", []]
		l.did["clay"] = true
	if not l.did.has("smooth"):
		if clay.tool != "clay_smooth":
			l.did["smooth_from"] = version
			return l.start_tool(4, "clay_smooth", "The trigger adds clay, and %s removes it. " % l._key("A"))
		if version == l.did["smooth_from"]:
			return [4, "Hold the trigger and move along the surface. The surface becomes smooth.", "trigger", []]
		l.did["smooth"] = true
	if not l.did.has("cut"):
		if ui.keypad.blocks():
			l.did["cut_from"] = version
			return [8, "Type the space around the rod, for example %s. Push OK." % ("0.01" if U.inches else "0.2"), "trigger", []]
		if l.did.has("cut_from") and version > l.did["cut_from"]:
			l.did["cut"] = true
		else:
			var rod: AABB = ui.part.bounds()
			var b: AABB = clay.bounds()
			if b.intersection(rod).size.z > 8.0 and b.has_point(Vector3(0, 0, (b.position.z + minf(b.end.z, rod.end.z)) * 0.5)):
				return l.start_tool(7, "clay_subtract", "Now the clay gets a space for the rod. ")
			if clay.tool != "clay_place":
				return l.start_tool(5, "clay_place", "The clay must be around the rod. ")
			return [6, "Hold the trigger. Move the clay down until the end of the rod is in it. Release the trigger.", "trigger", []]
	return l.start_tool(9, "clay_done")

static func _print(l: Object) -> Array:
	var ui: Node3D = l.ui
	var part: Object = ui.part
	if ui.active != 0:
		return [1, "This lesson needs no sketch. Push %s to undo it." % l._key("X"), "X", ["undo"]]
	for f: String in ui.exchange._exported:
		if f.get_extension() in ["3mf", "stl", "obj"] and not l.did["files"].has(f):
			return [l.count() + 1]
	var sides: Array = ui.supports.solids()
	if sides.is_empty() or (ui.supports.on and ui.supports.area > 1.0):
		if ui.supports.on and not sides.is_empty() and not (part.can("print_side") and not part.is_print_side()):
			return [1, "Orange faces need support, so a different side is better. Point to the large top face. Pull the trigger.", "trigger", []]
		if part.tool != "select":
			return _other(l, 1)
		if part.can("print_side"):
			return l.start_tool(2, "print_side", "This face goes on the printer. ")
		return [1, "The large face at the top must go on the printer. Point to it. Pull the trigger to select it.", "trigger", []]
	if not ui.supports.on:
		if part.suggestions().has("supports"):
			return l.start_tool(3, "supports", "Now examine this side. ")
		if part.tool != "select":
			return _other(l, 3)
		return l.start_tool(3, "supports")
	if ui.table.visible and ui._table_kind == "exports":
		return [6, "Push \"3MF\". Most programs for 3D printers can open it.", "trigger", []]
	if ui.table.visible and ui._table_kind == "files":
		return [5, "Push \"Export\" at the bottom of the panel.", "trigger", []]
	if ui.table.visible and ui._table_kind == "message":
		return [6, "Read the question on the panel. Push one of the buttons.", "trigger", []]
	return l.start_tool(4, "files", "No face is orange, so this side needs no support. ")
