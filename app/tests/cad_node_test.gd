# SPDX-License-Identifier: LGPL-2.1-or-later
## Tests the VrCad node in Godot. Run: godot --headless --path app -s tests/cad_node_test.gd
extends SceneTree

var fails := 0

func check(ok: bool, text: String) -> void:
	if not ok:
		fails += 1
		printerr("FAIL ", text)

## The parts of the interface that "Find thin walls" uses. Only data, without hands.
class Stub extends Node3D:
	class Part:
		var bodies := {}
		func solid_name(id: int) -> String:
			return "Solid %d" % id
	class Clay:
		var replaced := {}
		var views := {}
		var viewing := false
		func listed() -> Array:
			return views.keys().map(func(i: int) -> Dictionary: return _data(i))
		func _data(i: int) -> Dictionary:
			return {"id": i, "name": "Clay", "stamp": 1}
		func _result(n: Node, cmd: String) -> Dictionary:
			var a: Array = await n.finished
			while a[0] != cmd:
				a = await n.finished
			return a[1]
	class Section:
		func active() -> bool:
			return false
	var cad: Node
	var model := Node3D.new()
	var part := Part.new()
	var clay := Clay.new()
	var section := Section.new()
	var view: RefCounted = preload("res://vr/view_control.gd").new()
	var table := {"visible": false}
	var _table_kind := ""
	var state := {}
	var active := 0
	var head := Transform3D(Basis.IDENTITY, Vector3(0, 1.5, 0))
	var said: Array = []
	func _mode() -> Variant:
		return null
	func eye() -> Vector3:
		return head.origin
	func _feature(id: int) -> Dictionary:
		for f: Dictionary in state.get("features", []):
			if int(f["id"]) == id:
				return f
		return {}
	func exec(c: Dictionary, _quiet := false) -> Dictionary:
		var r: Dictionary = cad.exec(c)
		state = cad.get_state()
		return r
	func tick(_s: float) -> void:
		pass
	func toast(t: String, _bad: bool = false) -> void:
		said.append(t)

## The tool with a solid of 10 mm and a sculpture. It calls the functions directly.
func thin_tool(cad: Node, body: int) -> void:
	var ui := Stub.new()
	ui.cad = cad
	root.add_child(ui)
	ui.add_child(ui.model)
	ui.view.root = ui.model
	ui.part.bodies[body] = {"solid": true, "mesh": cad.body_mesh(body)}
	if ClassDB.class_exists("VrClay"):
		var n: Node = ClassDB.instantiate("VrClay")
		ui.model.add_child(n)
		n.call("exec", {"cmd": "ball", "radius": 10.0})
		ui.clay.views[7] = {"node": n}
	var thin: RefCounted = load("res://vr/thin_walls.gd").new()
	thin.ui = ui
	thin.setup()
	thin.limit = "12"
	thin.start([])
	check(thin.running(), "the tool starts")
	for i in 2000:
		await process_frame
		thin.update()
		if not thin.running():
			break
	check(thin.objects().size() == 1 + ui.clay.views.size() and ui.said.is_empty(), "objects of the tool %s %s" % [thin.state, ui.said])
	check(thin.result(thin.objects()[0]) == "Too thin: 10 mm" and thin.name_of(thin.objects()[0]) == "Solid %d" % body, "row " + thin.result(thin.objects()[0]))
	if thin.objects().size() > 1:
		var o: Dictionary = thin.objects()[1]
		check(o["kind"] == "good" and absf(o["wall"] - 20.0) < 1.0 and thin.name_of(o) == "Clay", "sculpture " + str(o))
	check(thin._files.is_empty() and thin._mesh.get_surface_count() == 1 and thin.text().begins_with("Red:"), "colors")
	thin.choose(0)
	ui.view.finish()
	var at: Vector3 = ui.model.transform * thin.U.v3(thin.objects()[0]["at"])
	var side: Vector3 = (ui.model.transform.basis * thin.U.v3(thin.objects()[0]["n"])).normalized()
	check(at.distance_to(Vector3(0, 1.2, -0.65)) < 0.001 and side.dot(Vector3(0, 0, 1)) > 0.99, "view %s %s" % [at, side])
	thin.start([body])
	check(thin.clays().is_empty() and thin.solids() == [body], "only the selected solid")
	thin.stop()
	check(thin.stopped, "stop")
	thin.end()
	check(not thin.on and thin.objects().is_empty(), "end")
	ui.queue_free()

## The pins of a divided solid. It calls the functions of app/vr/pins.gd directly.
func pin_tool(cad: Node) -> void:
	var ui := Stub.new()
	ui.cad = cad
	root.add_child(ui)
	var pins: RefCounted = load("res://vr/pins.gd").new()
	pins.setup(ui)
	var box: int = cad.exec({"cmd": "feature.add", "type": "box", "x": "40", "y": "20", "z": "20", "op": "new"}).feature
	var split: int = cad.exec({"cmd": "feature.add", "type": "split", "body": box, "plane": "XY", "distance": "10"}).feature
	ui.state = cad.get_state()
	check(pins.split_of([], 0) == split and pins.split_of([box], 0) == split and pins.split_of([999], 0) == 0 and pins.feature_of(split) == 0, "divided solid")
	var id: int = cad.exec({"cmd": "feature.add", "type": "pins", "split": split, "places": "auto"}.merged(pins.START)).feature
	for i in 4000:   # The other tests use the processor at the same time.
		await process_frame
		ui.state = cad.get_state()
		pins.read(id, [i])
		if pins.places.size() > 1:
			break
		OS.delay_msec(5)
	check(pins.feature_of(split) == id and pins.places.size() >= 2 and pins.inside(Vector2(3, 3)) and not pins.inside(Vector2(21, 0)), "automatic pins %s" % [pins.places])
	var down := Vector3(0, 0, -1)
	var h: Variant = pins.find(id, Vector3(3.1, 2.2, 100), down)
	check(h != null and h["n"] == -1 and h["at"] == Vector2(3, 2), "free place " + str(h))
	check(pins.find(id, Vector3(30, 0, 100), down) == null, "no place")
	var n: int = pins.places.size()
	pins.flip(id, h)
	check(pins.places.size() == n + 1, "new pin")
	h = pins.find(id, Vector3(3.5, 2, 100), down)
	check(h != null and h["n"] == n, "pin below the pointer " + str(h))
	pins.flip(id, h)
	check(pins.places.size() == n and cad.get_state().features[-1].places.size() == n, "removed pin")
	for s: String in pins.SHAPES:
		check(pins.outline(s, Vector2.ZERO, 5.0, 0.5).size() > 4, "outline " + s)
	ui.queue_free()

func _initialize() -> void:
	run.call_deferred()

func run() -> void:
	var cad: Node = ClassDB.instantiate("VrCad")
	root.add_child(cad)
	var got := []
	cad.model_changed.connect(func(r: Dictionary) -> void: got.append(r))
	var k: Dictionary = cad.exec({"cmd": "sketch.begin", "plane": "XY"})
	check(k.ok, str(k))
	check(cad.exec({"cmd": "sketch.add", "kind": "rect", "points": [Vector2(0, 0), [40, 20]]}).ok, "rect")
	check(cad.exec({"cmd": "feature.add", "type": "pad", "sketch": k.sketch, "length": "10"}).ok, "pad")
	for i in 200:
		await process_frame
		if not got.is_empty() and not got[-1].bodies.is_empty():
			break
		OS.delay_msec(5)
	check(got.size() > 0 and got[-1].bodies.size() == 1, "model_changed " + str(got))
	var body: int = got[-1].bodies[0]
	var m: ArrayMesh = cad.body_mesh(body)
	check(m.get_surface_count() == 1 and m.get_aabb().size.is_equal_approx(Vector3(40, 20, 10)), "mesh " + str(m.get_aabb()))
	# The front faces must point out. Godot uses the clockwise direction.
	var a := m.surface_get_arrays(0)
	var v: PackedVector3Array = a[Mesh.ARRAY_VERTEX]
	var ix: PackedInt32Array = a[Mesh.ARRAY_INDEX]
	var n: PackedVector3Array = a[Mesh.ARRAY_NORMAL]
	check((v[ix[2]] - v[ix[0]]).cross(v[ix[1]] - v[ix[0]]).dot(n[ix[0]]) > 0.0, "direction of the faces")
	check(cad.body_edges(body).get_surface_count() == 1, "edges")
	var e: int = cad.pick_edge(body, Vector3(20, 0, 10), 1.0)
	check(e > 0 and cad.edge_points(body, e).size() >= 2, "pick_edge")
	check(cad.pick_face(body, 0) > 0, "pick_face")
	check(cad.get_state().sketches[str(k.sketch)].closed, "closed")
	check(not cad.exec({"cmd": "no"}).ok, "unknown command")
	# A damaged file goes to the mesh tools, and back to the part. These are only commands.
	var path := OS.get_cache_dir().path_join("cad_node_test.obj")
	var file := FileAccess.open(path, FileAccess.WRITE)
	file.store_string("v 0 0 0\nv 9 0 0\nv 0 9 0\nv 0 0 9\nf 1 3 2\nf 1 2 4\nf 1 4 3\n")   # Without the last side
	file.close()
	var q: Dictionary = cad.exec({"cmd": "mesh.read", "path": path})
	DirAccess.remove_absolute(path)
	check(q.get("ok", false) and q["points"].size() == 4 and q["points"][0] is Array and q["sizes"].size() == 3, "mesh.read " + str(q))
	q["points"] = q["points"].map(func(p: Array) -> Array: return [p[0] * 2.0, p[1] * 2.0, p[2] * 2.0])
	var made: Dictionary = cad.exec({"cmd": "feature.add", "type": "mesh", "op": "new", "mesh": q})
	check(made.get("ok", false), "mesh with a hole " + str(made))
	var tools: RefCounted = ClassDB.instantiate("VrMesh")
	check(tools.exec({"cmd": "set", "mesh": cad.exec({"cmd": "mesh.get", "feature": made.feature})}).ok and tools.exec({"cmd": "close"}).ok, "close the hole")
	check(cad.exec({"cmd": "feature.edit", "feature": made.feature, "mesh": tools.exec({"cmd": "get"})}).ok, "closed mesh")
	var volume := 0.0
	for i in 4000:   # The other tests use the processor at the same time.
		await process_frame
		if got[-1].bodies.has(int(made.feature)):
			volume = cad.exec({"cmd": "measure", "body": made.feature}).get("volume", 0.0)
			break
		OS.delay_msec(5)
	check(absf(volume - 972.0) < 0.01, "volume %s" % volume)
	# Walls that are too thin: the same commands as in app/vr/thin_walls.gd
	check(cad.exec({"cmd": "thin.start", "bodies": [body], "files": [], "limit": "12"}).get("total", 0) == 1, "thin.start")
	var found := {"running": true}
	for i in 4000:   # The other tests use the processor at the same time.
		found = cad.exec({"cmd": "thin.state"})
		if not found.get("running", false):
			break
		OS.delay_msec(5)
	var one: Dictionary = found["objects"][0] if found.get("objects", []).size() == 1 else {}
	check(one.get("kind", "") == "thin" and absf(one["wall"] - 10.0) < 0.001 and cad.thin_triangles(0).size() >= 12 and cad.thin_triangles(1).is_empty(), "thin.state " + str(found))
	check(cad.exec({"cmd": "thin.stop", "clear": true}).ok and cad.exec({"cmd": "thin.state"})["objects"].is_empty(), "thin.stop")
	await thin_tool(cad, body)
	await pin_tool(cad)
	print("cad_node_test: ", "OK" if fails == 0 else str(fails) + " failures")
	quit(1 if fails else 0)
