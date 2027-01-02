# SPDX-License-Identifier: LGPL-2.1-or-later
## Calls the functions of the construction tools directly, with the core. It does not simulate the headset, the hands or the controllers.
## Run: godot --headless --path app -s res://tests/datum_tool_test.gd
extends SceneTree

const Shell := preload("part_shell.gd")
const FeatureTable := preload("res://vr/feature_table.gd")
const DatumTool := preload("res://vr/datum_tool.gd")
const CopySources := preload("res://vr/copy_sources.gd")
const Actions := preload("res://vr/actions.gd")
var ui: Shell
var part: Object
var count := 0
var fails := 0

func _initialize() -> void:
	create_timer(100.0).timeout.connect(func() -> void:
		print("FAIL: the test did not complete in 100 seconds")
		quit(1))
	run.call_deferred()

func check(ok: bool, what: String) -> void:
	count += 1
	if not ok:
		fails += 1
		print("FAIL: " + what)

func last() -> Dictionary:
	return ui.state["features"][-1]

func at(f: Dictionary) -> Vector3:
	return Vector3(f["origin"][0], f["origin"][1], f["origin"][2])

## The element on a line, and the selection of it
func find(o: Vector3, d: Vector3) -> Variant:
	part.hover = part.pick._find(o, d.normalized())
	return part.hover

func take(o: Vector3, d: Vector3) -> void:
	var h: Variant = find(o, d)
	check(h != null, "an element at %s" % o)
	if h != null:
		part.datum.pick(h)
	part.hover = null

func run() -> void:
	ui = Shell.new()
	ui.start(root)
	ui.view.scale = 0.01
	part = ui.part
	var b := int(ui.exec({"cmd": "feature.add", "type": "box", "x": "60", "y": "40", "z": "20", "op": "new"})["feature"])   # Its middle is the origin.
	await ui.ready_()
	# A plane at a distance from the top face. The user says "construction plane twenty".
	part.action("datum_plane")
	check(part.want() == "refs?" and "Construction plane" in part.prompt(), "the text: " + part.prompt())
	check(find(Vector3(13, 9, 100), Vector3(0, 0, -1))["kind"] == "face", "a face below the pointer")
	check(part.datum._shown().get("ok", false), "the preview has a plane before the trigger")
	take(Vector3(13, 9, 100), Vector3(0, 0, -1))
	check(part.datum.values() == (["offset"] as Array[String]), "a face: only a distance: %s" % [part.datum.values()])
	part.spoken = "20"
	part.next()
	await ui.ready_()
	var p := last()
	check(p["type"] == "datum" and p["kind"] == "plane" and at(p).is_equal_approx(Vector3(0, 0, 40)), "a plane 20 mm above: %s %s" % [p, ui.errors])
	check(part._pulled == int(p["id"]) and "Construction plane" in part.prompt(), "its arrow is ready: " + part.prompt())
	part.handle.show_feature(int(p["id"]))
	check(part.handle.valid and is_equal_approx(part.handle.value, 20.0), "the arrow has the distance")
	part._pulled = 0
	# An inclined plane: a face and an edge, and the angle on the number pad
	part.action("datum_plane")
	take(Vector3(13, 9, 100), Vector3(0, 0, -1))
	take(Vector3(30, 9, 100), Vector3(0, 0, -1))
	check(part.picks.size() == 2 and part.picks[1]["kind"] == "edge" and part.datum.values()[0] == "angle", "a face and an edge: %s" % [part.picks])
	part.datum.type_value()
	ui.answer("30")
	part.next()
	await ui.ready_()
	check(last()["kind"] == "plane" and absf(absf(float(last()["normal"][2])) - cos(PI / 6.0)) < 1e-6, "30 degrees: %s" % last())
	ui.exec({"cmd": "undo"})
	# The thumbstick selects the next result and a different kind.
	part.action("datum_plane")
	take(Vector3(13, 9, 100), Vector3(0, 0, -1))
	take(Vector3(110, 9, 5), Vector3(-1, 0, 0))
	check("2 results" in part.prompt(), "two results: " + part.prompt())
	part.datum.turn(1)
	check(part.datum.solution == 1, "the second result")
	part.datum.other_kind(1)
	check(part.tool == "datum_axis" and "axis" in part.prompt(), "now an axis")
	part.next()
	await ui.ready_()
	var x := last()
	check(x["kind"] == "axis" and absf(absf(float(x["normal"][1])) - 1.0) < 1e-6 and absf(at(x).x - 30.0) < 1e-6 and absf(at(x).z - 20.0) < 1e-6, "the axis where two faces meet: %s" % x)
	# A point on a corner, and a free point
	part.action("datum_point")
	take(Vector3(30, 20, 100), Vector3(0, 0, -1))
	check(part.picks[0]["kind"] == "corner", "a corner: %s" % [part.picks])
	part.next()
	await ui.ready_()
	var t := last()
	check(t["kind"] == "point" and at(t).is_equal_approx(Vector3(30, 20, 20)), "a point on the corner: %s" % t)
	part.action("datum_point")
	check(find(Vector3(500, 500, 500), Vector3(1, 1, 1))["kind"] == "free", "a free position")
	part.cancel()
	# The objects are elements of the selection.
	part.sel.clear()
	check(part.datums.items().size() == 3, "three objects in the display")
	var h: Variant = find(Vector3(36, 0, 100), Vector3(0, 0, -1))   # Its border, before the solid
	check(h != null and h["kind"] == "datum" and h["id"] == p["id"], "the border of the plane, beside the solid: %s" % [h])
	part.sel = [part.datums._hit(part.datums.item(int(p["id"])), at(p))] as Array[Dictionary]
	check(part.selected_feature() == int(p["id"]) and part.can("edit_feature") and part.can("edit_refs") and "new_sketch" in part.suggestions() and "mirror3d" in part.suggestions(), "the tools for a plane: %s" % [part.suggestions()])
	check(part.suggestions().size() <= 7, "the panel has 7 places: %s" % [part.suggestions()])
	# A sketch on the plane
	part.action("new_sketch")
	var s: Array = ui.state["features"].filter(func(f: Dictionary) -> bool: return f["type"] == "sketch")
	check(s.size() == 1 and int(s[0].get("datum", 0)) == int(p["id"]), "a sketch on the plane: %s" % [s])
	ui.exec({"cmd": "sketch.add", "kind": "rect", "points": [[-5, -5], [5, 5]]})
	ui.exec({"cmd": "sketch.close"})
	await ui.ready_()
	# A mirror at a selected plane, and its row in the table
	var side := int(ui.exec({"cmd": "feature.add", "type": "datum", "kind": "plane", "from": [{"plane": "YZ"}], "offset": "50"})["feature"])
	await ui.ready_()
	part.sel = [part.datums._hit(part.datums.item(side), Vector3(50, 0, 0))] as Array[Dictionary]
	part.action("mirror3d")
	await ui.ready_()
	check(last()["type"] == "mirror" and int(last().get("plane_sketch", 0)) == side and str(last()["error"]) == "", "a mirror at the plane: %s" % last())
	check(CopySources.rows(last(), true)[0][1]["text"] == "Construction", "the plane in the table")
	ui.exec({"cmd": "undo"})
	# A pattern around the axis
	part.sel = [part.datums._hit(part.datums.item(int(x["id"])), at(x))] as Array[Dictionary]
	part.action("polar3d")
	check(part.data.get("axis_datum", 0) == int(x["id"]) and part.want() == "count", "the axis of a pattern: %s" % part.data)
	part.cancel()
	# A pad to a construction plane
	part.select_sketch(int(s[0]["id"]))
	part.action("pad")
	check(part.want() == "pull", "the pad: " + part.want())
	ui.exec({"cmd": "feature.add", "type": "datum", "kind": "plane", "from": [{"plane": "XY"}], "offset": "70"})
	await ui.ready_()
	h = part.pick._find_end(Vector3(1, 1, 100), Vector3(0, 0, -1))
	check(h != null and h["kind"] == "datum" and is_equal_approx(h["length"], 30.0), "the end of the pad: %s" % [h])
	part.cancel()
	# The table: the next result, the movement, visible
	check(FeatureTable._feature_sizes(p).has("offset") and FeatureTable._more_sizes(p).has("angle"), "the sizes of a plane")
	check(DatumTool.rows(t).size() == 5, "a point has three movements: %s" % [DatumTool.rows(t)])
	ui.exec({"cmd": "feature.edit", "feature": p["id"], "hidden": true})
	check(part.datums.item(int(p["id"])).is_empty(), "a hidden plane is not in the display")
	# New elements for a finished object
	part.change_elements(int(t["id"]))
	check(part.tool == "edit_refs" and part.want() == "refs?" and part.datum.kind() == "point", "the change starts: %s" % part.tool)
	await ui.ready_()
	part.picks.clear()
	take(Vector3(-30, -20, 100), Vector3(0, 0, -1))
	part.next()
	await ui.ready_()
	t = ui._feature(int(t["id"]))
	check(at(t).is_equal_approx(Vector3(-30, -20, 20)) and part.tool == "select", "the point is on the new corner: %s %s" % [t, ui.errors])
	# A construction solid
	part.sel = [{"kind": "face", "body": b, "n": 1}] as Array[Dictionary]
	check(part.can("datum_solid"), "a face gives the solid")
	part.action("datum_solid")
	check(part.look(b).get("frame", false) and part.bodies[b]["node"].material_override == part.display.frame_material(), "the solid is a construction solid")
	part.sel = [{"kind": "face", "body": b, "n": 1}] as Array[Dictionary]
	part.action("datum_solid")
	check(not part.look(b).get("frame", false) and part.bodies[b]["node"].material_override != part.display.frame_material(), "the solid is usual again")
	part.action("show_datums")
	check(part.datums.find(Vector3(0, 0, 100), Vector3(0, 0, -1), ["plane"]) == null, "hidden construction")
	part.action("show_datums")
	# The display does not stop with an error.
	part.action("datum_plane")
	part.hover = part.pick._find(Vector3(13, 9, 100), Vector3(0, 0, -1))
	part.preview._draw(Vector3(13, 9, 100), Vector3(0, 0, -1), ui.eye())
	check(Actions.label("datum_plane") == "Construction plane", "the name")
	check(ui.errors.is_empty(), "no errors: %s" % [ui.errors])
	print("%d checks, %d failures" % [count, fails])
	quit(1 if fails > 0 else 0)
