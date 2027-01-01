# SPDX-License-Identifier: LGPL-2.1-or-later
## Tests the VrCad node in Godot. Run: godot --headless --path app -s tests/cad_node_test.gd
extends SceneTree

var fails := 0

func check(ok: bool, text: String) -> void:
	if not ok:
		fails += 1
		printerr("FAIL ", text)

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
	for i in 400:
		await process_frame
		if got[-1].bodies.has(int(made.feature)):
			volume = cad.exec({"cmd": "measure", "body": made.feature}).get("volume", 0.0)
			break
		OS.delay_msec(5)
	check(absf(volume - 972.0) < 0.01, "volume %s" % volume)
	print("cad_node_test: ", "OK" if fails == 0 else str(fails) + " failures")
	quit(1 if fails else 0)
