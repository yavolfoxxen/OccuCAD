# SPDX-License-Identifier: LGPL-2.1-or-later
## Tests "Model geometry" and "Snap types". It calls the functions directly, with the core. It does not simulate the headset, the hands or the controllers.
## Run: godot --headless --path app -s res://tests/model_lines_test.gd
extends SceneTree

var count := 0
var fails := 0
var v: Node


func check(ok: bool, what: String) -> void:
	count += 1
	if not ok:
		fails += 1
		print("FAIL: ", what)


func _initialize() -> void:
	create_timer(60.0).timeout.connect(func() -> void:
		print("FAIL: the test did not complete in 60 seconds")
		quit(1))
	run.call_deferred()


func ready() -> void:
	for i in 500:
		if v.cad.calculating() == 0:
			break
		await create_timer(0.02).timeout
	await process_frame


func kinds(at: Vector2) -> Array:
	return v.sketch._find_hits(at, 1.0, false).map(func(h: Dictionary) -> int: return h["kind"])


func run() -> void:
	var cad := ClassDB.instantiate("VrCad") as Node
	root.add_child(cad)
	v = load("res://vr/vr_root.tscn").instantiate()
	v.simulated = true   # Do not read the controllers.
	root.add_child(v)
	v.set_process(false)
	v.setup(cad)
	v.exec({"cmd": "sketch.begin", "plane": "XY"})
	v.exec({"cmd": "sketch.add", "kind": "rect", "points": [[0, 0], [40, 20]]})
	v.exec({"cmd": "sketch.add", "kind": "circle", "points": [[15, 8], [18, 8]]})
	var first: int = v.active
	v.action("finish_sketch")
	v.exec({"cmd": "feature.add", "type": "pad", "sketch": first, "length": "10"})
	await ready()
	v.action("model_lines")
	check(not v.sketch.model.on, "without a sketch, the geometry does not show")
	v.exec({"cmd": "sketch.begin", "plane": "XY", "offset": "30"})
	await ready()
	var s: Object = v.sketch
	s._w = 0.1   # The distance of the eye sets this width.
	s.set_tool("select")
	v.spoken.voice_command("model geometry", v.spoken._phrases().get("model geometry", ""), "", "")
	check(s.model.on and s.model.lines.size() == 9, "four lines, a circle and four corners: %d" % s.model.lines.size())
	check(s.model.picture(0.1).v.size() > 0, "the lines have triangles")
	# Middle of a side
	s.model.find(Vector2(20.2, 0.1), 1.0, null)
	check(s.model.hover != null and s.model.hover["kind"] == "middle", "the middle of a side: %s" % [s.model.hover])
	check(s.model.draw(v.U.Ribbons.new(), 0.1) == "Model: Middle, 40 mm", "the text: %s" % s.model.draw(v.U.Ribbons.new(), 0.1) if s.model.hover != null else "no text")
	var middle: Variant = s.model.take()
	check(middle != null and (s.view.point_of(middle) as Vector2).distance_to(Vector2(20, 0)) < 1e-6, "the point in the middle: %s" % [middle])
	check(s.view.models.size() == 1 and s.view.guides.size() == 2, "a violet guide line, and a guide point")
	# A point of the sketch has priority, and then the model.
	s._find_hover(Vector2(20.1, 0.1))
	s.model.find(Vector2(20.1, 0.1), 1.0, s.hover)
	check(s.model.hover == null and s.hover == middle, "the point of the sketch: %s" % [s.hover])
	s.model.find(Vector2(15.1, 8), 1.0, null)
	check(s.model.hover["kind"] == "center", "the centre of the hole")
	s.model.find(Vector2(18.1, 8), 1.0, null)
	check(s.model.draw(v.U.Ribbons.new(), 0.1) == "Model: Dia 6 mm", "the diameter: %s" % s.model.draw(v.U.Ribbons.new(), 0.1))
	var ring: Variant = s.model.take()
	check(ring != null and s.letter(ring) == "C" and int(ring["pos"]) == 0, "the circle: %s" % [ring])
	# The snap uses all edges, also those that are not on the plane.
	check(2 in kinds(Vector2(0.1, 10.1)), "the snap finds the middle of an edge: %s" % [kinds(Vector2(0.1, 10.1))])
	v.action("snap_middle")
	check(not 2 in kinds(Vector2(0.1, 10.1)) and 128 in kinds(Vector2(0.1, 10.1)), "without the middle, the line stays: %s" % [kinds(Vector2(0.1, 10.1))])
	# A construction axis on X = 50, and a construction point
	v.exec({"cmd": "sketch.close"})
	var at: int = first + 1
	for f: Dictionary in v.state["features"]:
		if f["type"] == "sketch":
			at = int(f["id"])
	for d: Dictionary in [{"kind": "axis", "from": [{"axis": "Y"}], "move": ["50", "0", "0"]}, {"kind": "point", "from": [[70, 5, 0]]}]:
		var made: Dictionary = v.exec({"cmd": "feature.add", "type": "datum"}.merged(d))
		v.exec({"cmd": "feature.move", "feature": made["feature"], "before": at})
	await ready()
	v.exec({"cmd": "sketch.open", "sketch": at})
	await ready()
	s.model.look()
	s.model.find(Vector2(50.1, 3), 1.0, null)
	check(s.model.hover != null and s.model.draw(v.U.Ribbons.new(), 0.1) == "Construction axis 1", "the name of the axis: %s" % [s.model.hover])
	check(s.model.picture(0.1).v.size() > 0, "the construction objects have triangles")
	var axis: Variant = s.model.take()
	check(axis != null and int(axis["pos"]) == 0 and s.letter(axis) == "L", "the guide line of the axis: %s" % [axis])
	s.model.look()
	s.model.find(Vector2(70.1, 5), 1.0, null)
	var spot: Variant = s.model.take() if s.model.hover != null else null
	check(spot != null and (s.view.point_of(spot) as Vector2).distance_to(Vector2(70, 5)) < 1e-6, "the guide point: %s" % [spot])
	check(128 in kinds(Vector2(50.1, 33)), "the snap finds the guide line: %s" % [kinds(Vector2(50.1, 33))])
	v.action("snap_line")
	v.action("snap_grid")
	check(kinds(Vector2(0.1, 10.1)).is_empty(), "no snap: %s" % [kinds(Vector2(0.1, 10.1))])
	# A line to the right: the switch "Level" is for the interface only.
	s.set_tool("line")
	s.placed.assign([{"p": Vector2(60, 60), "ref": null, "kind": 0}])
	check(512 in kinds(Vector2(80, 60.1)), "horizontal: %s" % [kinds(Vector2(80, 60.1))])
	v.action("snap_level")
	check(not 512 in kinds(Vector2(80, 60.1)), "not horizontal: %s" % [kinds(Vector2(80, 60.1))])
	s.set_tool("select")
	# The switches stay set.
	var c := ConfigFile.new()
	s.auto_snap = false
	s.snaps.save(c)
	s.snaps.off = []
	s.snaps.read(c)
	check(s.snaps.off == ["snap_middle", "snap_line", "snap_grid", "snap_level"] and not s.auto_snap, "the settings: %s" % [s.snaps.off])
	v.action("snap_types")
	check(v.table.visible and v._table_kind == "snaps", "the table opens")
	v._on_table("snap_type:snap_grid")
	check(s.snaps.allows(256), "the button of the grid")
	v._on_table("snap_type:solid_snap")
	check(not s.solid_snap, "the button of the solid")
	v._on_table("snap_all")
	check(s.snaps.off.is_empty(), "all types are on")
	# Each switch has a name, a sentence and a spoken word. "snap" did nothing before.
	var words: Dictionary = v.spoken._phrases()
	for id: String in s.snaps.TYPES.keys() + ["auto_snap", "solid_snap", "snap_types", "model_lines"]:
		check(v.Actions.label(id) != id and v.Actions.hint(id) != "" and words.values().has(id), "the words of %s" % id)
	v.spoken.voice_command("snap", words["snap"], "", "")
	check(s.auto_snap, "\"snap\" turns the snap on again")
	# A hidden solid does not show. After the sketch, the geometry is off.
	v.exec({"cmd": "solid.set", "body": v.part.bodies.keys()[0], "hidden": true})
	await ready()
	s.model.look()
	check(s.model.lines.size() == 2 and s.model.lines.all(func(l: Dictionary) -> bool: return l.has("datum")), "a hidden solid")
	v.action("model_lines")
	check(not s.model.on and s.model.picture(0.1) == null, "the geometry is hidden")
	print("model_lines_test: %d checks, %d failures" % [count, fails])
	quit(1 if fails > 0 else 0)
