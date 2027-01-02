# SPDX-License-Identifier: LGPL-2.1-or-later
## The print plate: the calculations, and the commands to the core. This test sends commands and has no hands.
## Run: godot --headless --path app -s tests/plate_test.gd
extends SceneTree

const Plate := preload("res://vr/plate_editor.gd")

class Part extends RefCounted:
	var bodies := {}
	var hidden: Array = []
	func is_hidden(b: int) -> bool:
		return b in hidden
	var ui: Node
	func look(b: int) -> Dictionary:
		return ui.state.get("solids", {}).get(str(b), {})
	func solid_name(b: int) -> String:
		return "Body%d" % b

class Clay extends RefCounted:
	var working := false
	func listed() -> Array:
		return []

class Ui extends Node3D:
	var cad: Node
	var model: Node3D
	var table := {"visible": false}
	var _table_kind := ""
	var _which := 0
	var state := {}
	var active := 0
	var part := Part.new()
	var clay := Clay.new()
	var plate: Object
	var last := ""
	func exec(c: Dictionary, _quiet := false) -> Dictionary:
		var r: Dictionary = cad.exec(c)
		if not c.has("live"):   # The same as in vr_root.gd
			sync()
		return r
	func sync() -> void:
		state = cad.get_state()
		plate.load_state()
	func toast(t: String, _bad := false) -> void:
		last = t
	func tick(_a: float, _b := 0.0) -> void:
		pass
	func show_info(_at: Variant, _a: String, _b: String) -> void:
		pass
	func _show_table(_k: String, _place := true) -> void:
		pass
	func _save_settings() -> void:
		pass
	func fit() -> void:
		pass

var fails := 0

func check(ok: bool, text: String) -> void:
	if not ok:
		fails += 1
		printerr("FAIL ", text)

func _initialize() -> void:
	run.call_deferred()

func calculations() -> void:
	var box := PackedVector2Array([Vector2(-10, -5), Vector2(10, -5), Vector2(10, 5), Vector2(-10, 5)])
	var s := Vector3(20, 10, 30)
	var printer := Vector3(100, 50, 40)
	check(Plate.problem(Plate.on_plate(box, [50.0, 25.0, 0.0]), s, printer) == "", "it fits")
	check(Plate.problem(Plate.on_plate(box, [95.0, 25.0, 0.0]), s, printer).begins_with("5 mm outside"), Plate.problem(Plate.on_plate(box, [95.0, 25.0, 0.0]), s, printer))
	check(Plate.problem(Plate.on_plate(box, [95.0, 25.0, 90.0]), s, printer) == "", "turned, it fits")
	check(Plate.problem(Plate.on_plate(box, [50.0, 25.0, 0.0]), Vector3(20, 10, 41), printer).begins_with("Too high: 41 mm"), "height")
	check(Plate.problem(Plate.on_plate(box, [50.0, 25.0, 0.0]), s, Vector3(15, 50, 40)).begins_with("Too large"), "width")
	check(not Plate.overlap(Plate.on_plate(box, [10.0, 10.0, 0.0]), Plate.on_plate(box, [30.0, 10.0, 0.0])), "only one common side")
	check(Plate.overlap(Plate.on_plate(box, [10.0, 10.0, 0.0]), Plate.on_plate(box, [29.0, 10.0, 0.0])), "1 mm common")
	check(not Plate.overlap(Plate.on_plate(box, [20.0, 20.0, 45.0]), Plate.on_plate(box, [32.0, 8.0, 45.0])), "the boxes around them overlap, the objects do not")
	check(absf(Plate.ray_prism(Vector3(0, 0, 50), Vector3(0, 0, -1), box, 30.0) - 20.0) < 1e-5, "ray from above")
	check(absf(Plate.ray_prism(Vector3(-30, 0, 10), Vector3(1, 0, 0), box, 30.0) - 20.0) < 1e-5, "ray from the side")
	check(Plate.ray_prism(Vector3(-30, 0, 31), Vector3(1, 0, 0), box, 30.0) == INF and Plate.ray_prism(Vector3(-30, 0, 10), Vector3(-1, 0, 0), box, 30.0) == INF, "no hit")

func bodies(ui: Ui, n: int) -> void:
	for i in 400:
		await process_frame
		var all: Array = ui.cad.get_state()["bodies"]
		if all.size() == n:
			for b: Variant in all:
				ui.part.bodies[int(b)] = {"mesh": ui.cad.body_mesh(int(b))}
			return
		OS.delay_msec(5)
	check(false, "solids")

func run() -> void:
	calculations()
	var ui := Ui.new()
	ui.cad = ClassDB.instantiate("VrCad")
	ui.part.ui = ui
	ui.model = Node3D.new()
	root.add_child(ui)
	ui.add_child(ui.cad)
	ui.add_child(ui.model)
	var p: Object = Plate.new()
	p.ui = ui
	ui.plate = p
	p.setup()
	p.chosen = true
	var a := int(ui.exec({"cmd": "feature.add", "type": "box", "x": "60", "y": "40", "z": "10", "op": "new"})["feature"])
	var b := int(ui.exec({"cmd": "feature.add", "type": "box", "x": "20", "y": "20", "z": "50", "op": "new", "at": [100, 0, 0]})["feature"])
	await bodies(ui, 2)
	p.start()
	check(p.active and p.objects.size() == 2 and p.places[a].size() == 1 and p._nodes.size() == 2 and p.bad.is_empty(), "start %s %s" % [p.places, p.bad])
	var m: ArrayMesh = p.objects[a]["mesh"]
	check(m.get_aabb().is_equal_approx(AABB(Vector3(-30, -20, 0), Vector3(60, 40, 10))), "the object is at zero %s" % m.get_aabb())
	var arrays := m.surface_get_arrays(0)
	var v: PackedVector3Array = arrays[Mesh.ARRAY_VERTEX]
	check((v[2] - v[0]).cross(v[1] - v[0]).dot(arrays[Mesh.ARRAY_NORMAL][0]) > 0.0, "direction of the faces")
	p.pressed("more:%d" % b)
	check(p.places[b].size() == 2 and p._nodes.size() == 3 and p.bad.is_empty(), "two copies")
	p.sel = [b, 1]
	p.places[b][1][0] = 215.0   # 5 mm outside the plate
	p._send(b)
	check(p.bad.size() == 1 and str(p.bad["%d/1" % b]).contains("outside") and p.hint().begins_with("Red: 1 of 3"), "outside %s" % p.bad)
	p.places[b][1] = p.places[a][0].duplicate()
	p._send(b)
	check(p.bad.size() == 2 and str(p.bad["%d/0" % a]).contains("touches Body%d" % b), "overlap %s" % p.bad)
	check(p.rows().size() >= 8, "table")
	p.action("plate_arrange")
	check(p.bad.is_empty() and p.places[b].size() == 2, "arrange")
	p.sel = [b, 1]
	var was: float = p.places[b][1][2]
	p.action("plate_turn")
	check(absf(fposmod(p.places[b][1][2] - was, 360.0) - 90.0) < 0.001, "turn")
	ui.exec({"cmd": "undo"})
	check(absf(p.places[b][1][2] - was) < 0.001, "undo")
	p.sel = [b, 1]
	p.action("plate_remove")
	check(p.places[b].size() == 1 and p._nodes.size() == 2, "one copy is gone")
	p.sel = [a, 0]
	var heights := []
	for i in 6:   # Each side of the box, and then the first one again
		p.action("plate_side")
		while ui.cad.calculating() > 0.0:
			await process_frame
		await process_frame
		ui.sync()
		p._read()
		heights.append(roundi(p.objects[a]["size"].z))
	heights.sort()
	check(heights == [10, 10, 40, 40, 60, 60] and p._is(p.sel), "the sides of a box: %s" % [heights])
	p.pressed("size:0")
	p.size = Vector3(180, 180, 45)
	p._changed()
	check(p.bad.size() == 1 and str(p.bad["%d/0" % b]).begins_with("Too high: 50 mm"), "too high %s" % p.bad)
	check(p.command({}) == {"skip": []}, "fields of the export")
	ui.part.hidden = [b]
	p._read()
	check(p.objects.keys() == [a] and p.command({}) == {"skip": [b]} and p._nodes.size() == 1, "a hidden solid is not on the plate")
	while not p.places.is_empty():   # Undo also removes the first places.
		if not ui.exec({"cmd": "undo"}).get("ok", false):
			break
	check(p._nodes.is_empty() and p.prompt().begins_with("The plate is empty"), "the plate is empty")
	p.action("plate_done")
	check(not p.active, "finish")
	var c := ConfigFile.new()
	p.save(c)
	var q: Object = Plate.new()
	q.read(c)
	check(q.size == p.size and q.chosen and q.gap == p.gap, "settings")
	for id: String in Plate.LIST:
		check((Plate.LIST[id]["hint"] as String).length() <= 75, "hint " + id)
	print("plate_test: ", "OK" if fails == 0 else str(fails) + " failures")
	quit(1 if fails else 0)
