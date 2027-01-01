# SPDX-License-Identifier: LGPL-2.1-or-later
# Tests of the VrCloud node. Run: godot --headless --path app -s res://cloud/test/cloud_node_test.gd
# With a picture: xvfb-run godot --path app -s res://cloud/test/cloud_node_test.gd -- --shot <file.png>
extends SceneTree

var fails := 0
var count := 0
var cloud: Node3D

func _initialize() -> void:
	run.call_deferred()
	create_timer(100.0).timeout.connect(func() -> void:
		print("FAIL: the test did not complete in 100 seconds")
		quit(1))

func check(ok: bool, what: String) -> void:
	count += 1
	if not ok:
		fails += 1
		print("FAIL: ", what)

## Starts a slow command and waits for its result.
func slow(cmd: Dictionary) -> Dictionary:
	var r: Dictionary = cloud.exec(cmd)
	if not r.get("started", false):
		return r
	var out: Array = await cloud.finished
	return out[1]

func run() -> void:
	var shot := ""
	var args := OS.get_cmdline_user_args()
	if args.size() == 2 and args[0] == "--shot":
		shot = args[1]
	var cam := Camera3D.new()
	cam.position = Vector3(0, 0, 0.45)
	root.add_child(cam)
	cloud = ClassDB.instantiate("VrCloud")
	check(cloud != null, "the class VrCloud exists")
	if cloud == null:
		quit(1)
		return
	cloud.shader = load("res://cloud/points.gdshader")
	cloud.scale = Vector3.ONE * 0.001
	root.add_child(cloud)
	check(not cloud.exec({"cmd": "delete"}).ok, "a command without a scan gives an error")
	var r: Dictionary = await slow({"cmd": "test.make", "count": 300000})
	check(r.get("ok", false) and r.get("count", 0) == 300000, "test.make")
	var st: Dictionary = cloud.get_state()
	check(st.alive == 300000 and st.selected == 0 and not st.can_undo, "state after the load")
	for i in 10:
		await process_frame
	check(cloud.is_display_ready(), "the display is ready")
	check(cloud.get_drawn() > 100000 and cloud.get_drawn() <= 550000, "points on the display: %d" % cloud.get_drawn())
	# One trigger pull is one undo step.
	cloud.exec({"cmd": "group.begin"})
	r = cloud.exec({"cmd": "select.sphere", "center": Vector3(0, 0, 100), "radius": 30.0})
	cloud.exec({"cmd": "select.sphere", "center": Vector3(0, 0, 100), "to": Vector3(60, 0, 80), "radius": 30.0})
	cloud.exec({"cmd": "group.end"})
	var n: int = cloud.get_state().selected
	check(r.ok and n > 1000, "sphere: %d" % n)
	await process_frame
	if shot != "":
		cloud.set_brush(Vector3(-60, 40, 70), 25.0, Color(1.0, 0.7, 0.18))
		for i in 4:
			await process_frame
		root.get_texture().get_image().save_png(shot)
		cloud.budget = 30000      # A small limit shows the levels of detail.
		for i in 10:
			await process_frame
		check(cloud.get_drawn() <= 33000, "the limit applies: %d" % cloud.get_drawn())
		root.get_texture().get_image().save_png(shot.get_basename() + "_thin.png")
		cloud.budget = 500000
	r = cloud.exec({"cmd": "delete"})
	check(r.ok and r.count == n and cloud.get_state().alive == 300000 - n, "delete")
	await process_frame
	check(cloud.exec({"cmd": "undo"}).ok and cloud.exec({"cmd": "undo"}).ok, "undo two times")
	check(not cloud.exec({"cmd": "undo"}).ok, "no third undo")
	st = cloud.get_state()
	check(st.alive == 300000 and st.selected == 0 and st.can_redo, "state after undo")
	await process_frame
	# Undo of a large delete keeps the limit of points.
	cloud.budget = 30000
	r = cloud.exec({"cmd": "select.box", "transform": Transform3D(Basis.IDENTITY, Vector3(0, 0, 100)), "size": Vector3(60, 60, 60)})
	cloud.exec({"cmd": "group.begin"})
	cloud.exec({"cmd": "select.invert"})
	check(cloud.exec({"cmd": "delete"}).ok and cloud.get_state().alive < 100000, "keep only a small part")
	cloud.exec({"cmd": "group.end"})
	for i in 10:
		await process_frame
	check(cloud.exec({"cmd": "undo"}).ok and cloud.get_state().alive == 300000, "undo of a large delete")
	for i in 10:
		await process_frame
	check(cloud.is_display_ready() and cloud.get_drawn() > 15000 and cloud.get_drawn() <= 36000, "the limit applies after undo: %d" % cloud.get_drawn())
	cloud.exec({"cmd": "undo"})
	cloud.budget = 500000
	r = await slow({"cmd": "mark.clean"})
	check(r.get("ok", false), "mark.clean: " + str(r))
	r = cloud.exec({"cmd": "select.box", "transform": Transform3D(Basis.IDENTITY, Vector3(0, 0, 100)), "size": Vector3(170, 170, 90)})
	check(r.ok and r.count > 100, "box")
	r = await slow({"cmd": "fit", "shape": "sphere", "tolerance": 8.0})
	check(r.get("ok", false) and absf(r.get("radius", 0.0) - 100.0) < 5.0, "fit: " + str(r))
	var path := OS.get_cache_dir().path_join("occucloud_test.ply")
	r = await slow({"cmd": "save", "path": path})
	check(r.get("ok", false), "save")
	r = await slow({"cmd": "load", "path": path, "unit": "mm"})
	check(r.get("ok", false) and r.get("count", 0) == 300000 and r.get("format", "") == "PLY", "load: " + str(r))
	r = await slow({"cmd": "load", "path": path, "unit": "mm", "origin": [500000000.5, -1.0, 0.0]})
	check(r.get("ok", false) and cloud.get_state().origin == [500000000.5, -1.0, 0.0], "origin: " + str(cloud.get_state().origin))
	check(not cloud.exec({"cmd": "load", "path": path, "origin": [1.0]}).ok, "a wrong origin gives an error")
	r = await slow({"cmd": "load", "path": path, "unit": "mm"})
	check(cloud.get_state().origin == [0.0, 0.0, 0.0], "a scan near zero has the origin zero")
	r = await slow({"cmd": "load", "path": path + ".missing"})
	check(not r.get("ok", true) and cloud.get_state().alive == 300000, "a missing file gives an error and keeps the scan")
	# A closed surface, and the same triangles as clay and as a mesh
	r = await slow({"cmd": "surface", "detail": 96})
	check(r.get("ok", false) and r.points.size() == r.colors.size() and r.indices.size() == r.count * 3 and r.pieces == 1, "surface: %s" % [r.get("error", "")])
	check(absf(r.volume / (4.0 / 3.0 * PI * 1e6) - 1.0) < 0.05 and r.empty < r.area * 0.01, "volume of the surface: %f, empty %f" % [r.volume, r.empty])
	var faces: PackedVector3Array = cloud.exec({"cmd": "surface.faces"}).faces
	var v := 0.0
	for i in range(0, faces.size(), 3):
		v += faces[i].dot(faces[i + 1].cross(faces[i + 2])) / 6.0
	check(absf(v / r.volume - 1.0) < 0.001, "the corners are counterclockwise: %f" % v)
	if ClassDB.class_exists("VrMesh"):
		var mesh: Object = ClassDB.instantiate("VrMesh")
		var m: Dictionary = mesh.call("exec", {"cmd": "triangles", "triangles": faces, "join": "quads", "most": 6000})
		var state: Dictionary = mesh.call("get_state")
		check(m.ok and state.closed and not state.crossing and state.triangles <= 6000, "the mesh is closed: %s, %s" % [m, state])
		if mesh is Node:
			mesh.free()
	if ClassDB.class_exists("VrClay"):
		var clay: Node3D = ClassDB.instantiate("VrClay")
		root.add_child(clay)
		clay.call("exec", {"cmd": "clear", "step": 1.5})
		clay.call("exec", {"cmd": "solid", "faces": faces})
		clay.call("wait")
		check(not clay.call("get_state")["empty"], "the clay is not empty")
		clay.queue_free()
	cloud.exec({"cmd": "surface.clear"})
	check(cloud.exec({"cmd": "surface.faces"}).count == 0, "surface.clear")
	# Cancel
	cloud.exec({"cmd": "smooth", "radius": 20.0})
	check(not cloud.exec({"cmd": "delete"}).ok, "the node refuses a command while it is busy")
	cloud.exec({"cmd": "cancel"})
	var out: Array = await cloud.finished
	check(not out[1].ok or out[1].has("count"), "cancel")
	r = cloud.exec({"cmd": "slice", "point": Vector3.ZERO, "normal": Vector3(0, 0, 1), "thickness": 2.0})
	check(r.ok and r.points.size() > 100, "slice")
	r = cloud.exec({"cmd": "pick", "from": Vector3(0, 0, 400), "direction": Vector3(0, 0, -1)})
	check(r.ok and r.point.z > 90.0, "pick")
	check(cloud.exec({"cmd": "bounds"}).box.size.x > 190.0, "bounds")
	check(not cloud.exec({"cmd": "wrong"}).ok, "an unknown command gives an error")
	DirAccess.remove_absolute(path)
	cloud.queue_free()
	await process_frame
	print("cloud_node_test: %d checks, %d failures" % [count, fails])
	quit(1 if fails > 0 else 0)
