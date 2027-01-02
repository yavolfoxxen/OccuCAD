# SPDX-License-Identifier: LGPL-2.1-or-later
## The measurements and the views that stay in the part. It calls the functions directly, with the core. No hands, no headset.
## Run: godot --headless --path app -s tests/kept_test.gd
extends SceneTree

const Kept := preload("res://vr/kept_measures.gd")
var count := 0
var fails := 0
var v: Node
var cad: Node

func check(ok: bool, what: String) -> void:
	count += 1
	if not ok:
		fails += 1
		print("FAIL: ", what)

func _initialize() -> void:
	run.call_deferred()

func ready_() -> void:
	for i in 800:
		await process_frame
		if i > 2 and cad.calculating() == 0.0:
			break
		OS.delay_msec(3)
	await process_frame

func at(x: float, y: float, z: float, body: int, text := "Corner") -> Dictionary:
	return {"kind": "at", "body": body, "p": Vector3(x, y, z), "text": text}

func m(i: int) -> Dictionary:
	return v.state["measurements"][i]

func run() -> void:
	cad = ClassDB.instantiate("VrCad") as Node
	root.add_child(cad)
	v = load("res://vr/vr_root.tscn").instantiate()
	v.simulated = true   # Do not read the controllers.
	root.add_child(v)
	v.set_process(false)
	v.setup(cad)
	var f := int(v.exec({"cmd": "feature.add", "type": "box", "x": "60", "y": "40", "z": "10", "op": "new"})["feature"])
	await ready_()
	var b := int(v.part.bodies.keys()[0])
	check(not v.part.can("keep_measure"), "nothing to keep")
	v.action("measure_part")
	var tool: Object = v.part.own["measure_part"]
	tool.add(at(30, -20, 10, b))
	check(not v.part.can("keep_measure"), "one end is not sufficient")
	tool.add(at(-30, 20, 10, b))
	check("keep_measure" in v.part.suggestions() and "Keep" in v.part.prompt(), "the button Keep: " + v.part.prompt())
	v.action("keep_measure")
	check(v.state["measurements"].size() == 1 and absf(float(m(0)["value"]) - sqrt(5200.0)) < 0.001, "two corners stay: %s" % [v.state["measurements"]])
	check(v.part.tool == "measure_part" and v.part.picks.is_empty() and v.part.suggestions().has("measurements"), "the tool continues")
	v.exec({"cmd": "feature.edit", "feature": f, "x": "90"})
	await ready_()
	check(absf(float(m(0)["value"]) - sqrt(90.0 * 90 + 1600)) < 0.001, "the value follows the part: %s" % m(0))
	# A point of the surface stays at its position.
	v.kept.keep([at(0, 0, 10, b, "Point of the surface"), at(45, -20, 10, b)])
	check(absf(float(m(1)["value"]) - sqrt(45.0 * 45 + 400)) < 0.001 and "does not move" in v._toast, "a point of the surface")
	v.kept.keep([at(0, 0, 10, b, "Centre of the face"), at(45, -20, 10, b)])
	check(v.state["measurements"].size() == 3, "the centre of a flat face")
	v.kept.keep([at(45, 20, 10, b), at(45, -20, 10, b), at(-45, -20, 10, b)])
	await ready_()
	check(m(3)["of"] == "angle" and Kept.text(m(3)) == "90\u00b0" and Kept.types(m(3)) == ["angle"], "three points: %s" % m(3))
	# Two faces
	var side := []
	for n in range(1, 7):
		if absf(v.part.ui.cad.exec({"cmd": "face_info", "body": b, "face": n}).get("normal", [0, 0, 0])[0]) > 0.9:
			side.append({"kind": "face", "body": b, "n": n})
	tool.add(side[0])
	tool.add(side[1])
	check("Shortest distance 90 mm" in v.part.prompt() and "Longest distance %s" % v.U.length(sqrt(8100.0 + 1600 + 100), 2) in v.part.prompt(), "two faces: " + v.part.prompt())
	v.kept.keep(v.part.picks)
	await ready_()
	check(float(m(4)["value"]) == 90.0, "two faces stay")
	# The table
	var t: Array = v.kept.rows()
	check(t[1].size() == 5 and t[1][0][1]["text"] == "98.49 mm", "the table: %s" % [t[1][0]])
	var id := str(int(m(4)["id"]))
	v._on_table("mtype:" + id)
	await ready_()
	check(m(4)["of"] == "longest" and float(m(4)["value"]) > 98.9, "the longest distance: %s" % m(4))
	for i in 3:
		v._on_table("mtype:" + id)
		await ready_()
	check(m(4)["of"] == "y", "along Y: %s" % m(4))
	for i in 2:
		v._on_table("mtype:" + id)
		await ready_()
	check(m(4)["of"] == "shortest", "the first type again: %s" % m(4))
	v.exec({"cmd": "measure.set", "id": int(id), "name": "wide"})
	check(v.questions._names().any(func(q: Dictionary) -> bool: return q["name"] == "wide"), "the number pad has the name")
	v.part.cancel()
	var c := int(v.exec({"cmd": "feature.add", "type": "box", "x": "wide/2", "y": "10", "z": "10", "at": [0, 0, 50], "op": "new"}).get("feature", 0))
	await ready_()
	check(c > 0 and v.part.bodies.size() == 2, "a size with the name")
	v._on_table("mdelete:" + id)
	check(v.state["measurements"].size() == 5, "a size uses the name, so it stays")
	# The display
	v.kept.update()
	check(v.kept._root.visible and v.kept._places.size() == 5 and v.kept._labels[4].text == "wide\n90 mm", "the texts in the model: %s" % v.kept._labels[4].text)
	v._on_table("mhide:" + id)
	v.kept.update()
	check(v.kept._places.size() == 4 and not v.kept._labels[4].visible, "a hidden measurement")
	v._on_table("mshow")
	v.kept.update()
	check(not v.kept._root.visible and not v.kept._labels[0].visible, "hide all")
	v._on_table("mshow")
	v._on_table("mdelete:" + str(int(m(3)["id"])))
	check(v.state["measurements"].size() == 4, "delete")
	var y := Kept.lines({"of": "y", "points": [[0, 0, 0], [3, 4, 0]]})
	check(y["lines"][0][1] == Vector3(0, 4, 0) and y["lines"].size() == 2, "the line along Y")
	await views(b)
	print("kept_test: %d checks, %d failures" % [count, fails])
	quit(1 if fails else 0)

func views(b: int) -> void:
	var other: int = v.part.bodies.keys().filter(func(i: int) -> bool: return i != b)[0]
	v.head = Transform3D(Basis(Vector3.UP, 0.4), Vector3(0.2, 1.5, 0.1))
	v.view.turn = Quaternion(Vector3(1, 2, 3).normalized(), 1.0)
	v.view.zoom = 3.0
	v.view.apply()
	v.part.hide_solids([other] as Array[int])
	v.section.toggle()
	v.section.shape.kind = 1
	var cut: Vector3 = v.section.at
	check(v.named_views.save("Cut"), "a view stays: %s" % [v.named_views.data()])
	check(v.named_views.rows()[1].size() == 1, "the table of the views")
	var d0: Dictionary = v.named_views.data()
	# A different view, and a user who looks in a different direction
	v.section.stop()
	v.exec({"cmd": "solid.show"})
	v.head = Transform3D(Basis(Vector3.UP, 2.0), Vector3(-1, 0.4, 2))
	v.view.turn = Quaternion.IDENTITY
	v.view.zoom = 1.0
	v._on_table("vgo:0")
	v.view.finish()
	check(v.part.is_hidden(other) and not v.part.is_hidden(b), "the hidden solids")
	check(v.section.on and not v.section.moving and v.section.shape.kind == 1 and v.section.at.is_equal_approx(cut), "the cut")
	var d1: Dictionary = v.named_views.data()
	check(absf(d1["zoom"] - 3.0) < 1e-4 and U3(d1["at"]).distance_to(U3(d0["at"])) < 0.01 and absf(Quaternion(d1["turn"][0], d1["turn"][1], d1["turn"][2], d1["turn"][3]).dot(Quaternion(d0["turn"][0], d0["turn"][1], d0["turn"][2], d0["turn"][3]))) > 0.99999, "the direction in front of the user: %s %s" % [d0, d1])
	# The solids apart
	v.exec({"cmd": "solid.show"})
	v.action("apart")
	while not v.apart.calculate(50.0):
		pass
	check("named_views" in v.apart.suggestions(), "the command in Apart")
	v.apart.goal = 0.5
	v.apart.ways[other]["way"] = Vector3(0, 0, 77)
	check(v.named_views.save("Apart"), "a view of the solids apart")
	v.named_views.show("Cut")
	check(not v.apart.active, "a view without Apart")
	v.named_views.show("Apart")
	check(v.apart.active and v.section.on, "a view with Apart and the cut")
	while not v.apart.calculate(50.0):
		pass
	check(absf(v.apart.goal - 0.5) < 1e-6 and v.apart.ways[other]["way"].is_equal_approx(Vector3(0, 0, 77)), "the directions: %s" % [v.apart.ways])
	v.apart.finish()
	v._on_table("vdelete:0")
	check(v.named_views.all().size() == 1, "delete a view")
	# The part file keeps them.
	var path := OS.get_cache_dir().path_join("kept_test.vrcad")
	check(v.exec({"cmd": "save", "path": path}).get("ok", false) and v.exec({"cmd": "load", "path": path}).get("ok", false), "save and open")
	check(v.state["views"].size() == 1 and v.state["measurements"].size() == 4, "the file has both")
	DirAccess.remove_absolute(path)
	v.named_views.show("Apart")
	check(v.apart.active, "a view from the file")

func U3(a: Array) -> Vector3:
	return Vector3(a[0], a[1], a[2])
