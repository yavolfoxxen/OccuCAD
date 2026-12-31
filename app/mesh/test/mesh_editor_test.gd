# SPDX-License-Identifier: LGPL-2.1-or-later
# Tests of the mesh mode in the full interface, with the real CAD core and simulated hands. The library for Linux must be in app/bin/.
# Run: godot --headless --path app -s res://mesh/test/mesh_editor_test.gd
# More random steps: add -- --random <number>
# With pictures: xvfb-run godot --path app -s res://mesh/test/mesh_editor_test.gd -- --shots <folder>
extends "res://vr/test/run_core_test.gd"

const MeshEditor := preload("res://mesh/mesh_editor.gd")

var mesh: RefCounted

func run() -> void:
	var a := OS.get_cmdline_user_args()
	if a.has("--shots"):
		shots = a[a.find("--shots") + 1]
		root.size = Vector2i(1280, 960)
		cam = Camera3D.new()
		cam.fov = 60
		cam.near = 0.03
		root.add_child(cam)
	make()
	if cam != null:
		cam.make_current()
	mesh = ui.mesh
	names()
	await shape()
	await tools()
	await repair()
	await from_solid()
	await other_part()
	await random(int(a[a.find("--random") + 1]) if a.has("--random") else 1, 400)
	print("%d checks, %d failures" % [count, fails])
	quit(1 if fails > 0 else 0)

## Each tool has a label, an icon and a place on the wheel, and each group has 8 items or less.
func names() -> void:
	var found := {}
	_find(MeshEditor.WHEEL, found)
	for id: String in MeshEditor.LIST:
		check(found.has(id), "the wheel has " + id)
	for id: String in found:
		check(MeshEditor.LIST.has(id), "the list has " + id)
	for w: String in MeshEditor.SPOKEN:
		check(MeshEditor.LIST.has(MeshEditor.SPOKEN[w]), "spoken word: " + w)

func _find(items: Array, out: Dictionary) -> void:
	check(items.size() <= 8, "8 items or less")
	for it: Variant in items:
		if it is Array:
			_find(it[2], out)
		elif it != "":
			check(not out.has(it), "one time on the wheel: " + str(it))
			out[it] = true

func turned() -> void:
	ui.view.finish()
	ui.view.zoom = 5.0
	ui.view.pos = Vector3(0, 1.05, -0.6)
	ui.view.turn = Quaternion(Vector3.RIGHT, 0.6) * Quaternion(Vector3.UP, 0.5) * ui.view.UPRIGHT   # The top is visible.
	ui.view.apply()
	frames(2)

func at(what: String) -> int:
	return int(mesh.state[what])

## Releases the selection. B does the same, but without a selection it opens the wheel.
func nothing() -> void:
	mesh.node.exec({"cmd": "select.clear"})
	mesh._changed()
	frames()

func has_error() -> String:
	return str(ui._feature(mesh.feature).get("error", ""))

## Moves the hand without a change of its direction. d: in millimetres of the mesh
func shift(d: Vector3) -> void:
	ui.right.aim.origin += mesh.root.global_basis * d
	frames()

func undo_name() -> String:
	return str(st().get("undo_name", ""))

func shape() -> void:
	ui.action("mesh_inset")
	check(ui._toast_bad and ui._toast.contains("Mesh"), "a mesh tool without a mesh gives a message: " + ui._toast)
	ui.action("edit_mesh")
	press_item(ui.table, "mesh_new:Box")
	type("20")
	check(mesh.active and mesh.root.visible and at("faces") == 6, "a new box: " + ui._toast)
	await solid("new box")
	check(absf(volume() - 8000.0) < 0.01, "the box is a solid: %f" % volume())
	turned()
	check(not ui.part.bodies.values()[0]["node"].visible, "the edit mode hides the exact solid")
	# Select
	aim3(Vector3(0, 0, 20))
	check(mesh.hover.get("item", -1) >= 0 and (mesh.hover["normal"] as Vector3).is_equal_approx(Vector3.BACK), "the pointer finds the top: %s" % mesh.hover)
	pull()
	check(at("selected") == 1, "a click selects the face")
	pull()
	check(at("selected") == 0, "a second click releases it")
	pull()
	await shot("mesh_face")
	check(ui.hand_panel.find("mesh_extrude") != {}, "the hand panel shows Extrude")
	# Extrude with the hand, and then with a typed value
	var undo := undo_name()
	push("low")
	check(mesh.tool == "mesh_extrude", "A starts Extrude")
	shift(Vector3(0, 0, 7))
	check(at("faces") == 6 and absf(mesh._pull["value"] - 7.0) < 0.05, "the preview follows the hand: %s" % mesh._pull)
	check(undo_name() == undo, "a preview does not change the part")
	await shot("mesh_extrude")
	push("high")
	check(mesh.tool == "mesh_select" and mesh.node.get_state()["faces"] == 6, "B stops the tool")
	ui.action("mesh_extrude")
	frames()
	shift(Vector3(1, 1, 5))
	pull()
	check(at("faces") == 10 and undo_name() == "Extrude", "the trigger accepts: %s" % undo_name())
	ui.action("mesh_extrude")
	push("click")
	type("10 / 2")
	await solid("extrude")
	check(at("faces") == 14 and absf(volume() - 400.0 * (20.0 + mesh.bounds().size.z - 20.0)) < 0.1 and absf(mesh.bounds().size.z - 30.0) < 0.1, "typed: volume %f, box %s" % [volume(), mesh.bounds()])
	push("low", ui.left)
	check(at("faces") == 10 and mesh.active, "X is Undo: %d faces" % at("faces"))
	push("high", ui.left)
	check(at("faces") == 14, "Y is Redo")
	push("low", ui.left)
	push("low", ui.left)
	check(at("faces") == 6, "Undo of the two steps")
	ui.voice_command("extrude ten", "mesh_extrude", "", "10")
	check(ui._toast_bad, "without a selection, a spoken command gives a message: " + ui._toast)
	aim3(Vector3(0, 0, 20))
	pull()
	ui.voice_command("extrude ten", "mesh_extrude", "", "10")
	check(at("faces") == 10 and absf(mesh.bounds().size.z - 30.0) < 1e-3, "spoken size: %s" % mesh.bounds())
	ui.action("undo")

func corner(p: Vector3) -> int:
	var all: Array = mesh.node.exec({"cmd": "get"})["points"]
	for i in all.size():
		if Vector3(all[i][0], all[i][1], all[i][2]).distance_to(p) < 0.02:
			return i
	return -1

func tools() -> void:
	turned()
	# Pull a point
	nothing()
	ui.action("mesh_point")
	frames()
	check(mesh.state["kind"] == "point", "points")
	var p := Vector3(10, -10, 20)
	aim3(p)
	check(mesh.hover.get("item", -1) == corner(p), "the pointer finds the corner")
	ui.right.trigger = 1.0
	frames()
	shift(Vector3(4, 1, 3))
	frames()
	check(not mesh._drag.is_empty(), "the pull starts")
	ui.right.low = true
	frames()
	await shot("mesh_point")
	check(mesh._drag["axis"] == 1, "A holds the movement on X")
	ui.right.low = false
	frames()
	ui.right.trigger = 0.0
	frames()
	check(undo_name() == "Move points" and corner(p + Vector3(4, 1, 3)) >= 0 and at("selected") == 1, "the point moved: %s" % [mesh.node.exec({"cmd": "get"})["points"]])
	await solid("moved point")
	check(absf(volume() - 8000.0) > 50.0, "the solid follows: %f" % volume())
	ui.action("undo")
	check(corner(p) >= 0, "Undo brings the point back")
	# B during a pull
	aim3(p)
	ui.right.trigger = 1.0
	frames()
	shift(Vector3(5, 0, 0))
	push("high")
	ui.right.trigger = 0.0
	frames()
	check(corner(p) >= 0 and undo_name() != "Move points", "B stops the pull: %s" % undo_name())
	# Mirror
	ui.action("mesh_mirror")
	check(mesh.mirror == 0, "mirror X")
	aim3(p)
	ui.right.trigger = 1.0
	frames()
	shift(Vector3(3, 0, 0))
	ui.right.trigger = 0.0
	frames()
	check(corner(p + Vector3(3, 0, 0)) >= 0 and corner(Vector3(-13, -10, 20)) >= 0, "the other side moves too: %s, %s" % [mesh.node.exec({"cmd": "get"})["points"], ui._toast])
	await shot("mesh_mirror")
	ui.action("undo")
	for i in 3:
		ui.action("mesh_mirror")
	check(mesh.mirror == -1, "mirror off")
	# Edges: loop cut and bevel
	stick(Vector2(1, 0))
	check(mesh.state["kind"] == "edge", "the thumbstick gives the next type: %s" % mesh.state["kind"])
	nothing()
	ui.action("mesh_loop_cut")
	aim3(Vector3(10, -10, 10))
	check(not mesh._preview.is_empty(), "the loop cut shows its line")
	stick(Vector2(0, 1))
	check(mesh.cuts == 2, "two cuts")
	aim3(Vector3(10, -10, 10))
	await shot("mesh_loop")
	pull()
	check(at("faces") == 14 and undo_name() == "Loop cut", "two cuts: %d faces" % at("faces"))
	push("high")
	check(mesh.tool == "mesh_select", "B stops the loop cut")
	ui.action("undo")
	mesh.cuts = 1
	aim3(Vector3(0, -10, 20))
	pull()
	check(at("selected") == 1, "an edge")
	ui.action("mesh_bevel")
	push("click")
	type("3")
	await solid("bevel")
	check(at("faces") == 7 and absf(volume() - (8000.0 - 4.5 * 20.0)) < 0.01, "bevel: %f" % volume())
	ui.action("undo")
	# Inset, turn and scale
	ui.action("mesh_face")
	nothing()
	aim3(Vector3(0, 0, 20))
	pull()
	ui.action("mesh_inset")
	push("click")
	type("4")
	check(at("faces") == 10, "inset")
	ui.action("mesh_scale")
	push("click")
	type("50")
	check(corner(Vector3(3, 3, 20)) >= 0, "scale: 50 percent")
	ui.action("mesh_turn")
	stick(Vector2(-1, 0))
	check(mesh.axis == 3, "turn about Z")
	push("click")
	type("45")
	check(corner(Vector3(0, 3 * sqrt(2.0), 20)) >= 0, "turn: 45 degrees")
	# Turn with the hand
	ui.action("mesh_turn")
	frames()
	ui.right.aim.basis = Basis(ui.right.aim.basis.z.normalized(), 0.5) * ui.right.aim.basis
	frames()
	check(absf(mesh._pull["value"] - 0.5) < 0.02, "the hand turns the face: %s" % mesh._pull["value"])
	push("high")
	await solid("inset, scale and turn")
	# The smooth surface
	ui.action("mesh_smooth")
	await solid("smooth")
	check(mesh.smooth == 1 and volume() < 7000.0, "smooth level 1: %f" % volume())
	await shot("mesh_smooth")
	for i in 3:
		ui.action("mesh_smooth")
	check(mesh.smooth == 0, "not smooth: %d" % mesh.smooth)
	# The wheel
	ui._open_wheel(ui.main.grip.origin, true)
	frames()
	check(ui.wheel.visible and ui.wheel.title == "Mesh", "the wheel of the mode")
	await shot("mesh_wheel")
	ui.wheel.visible = false

func repair() -> void:
	nothing()
	turned()
	var n := at("faces")
	aim3(Vector3(9, -9, 20))
	pull()
	check(at("selected") == 1, "one face")
	ui.action("mesh_delete")
	check(at("faces") == n - 1 and at("open") > 0 and mesh.prompt().contains("Close holes"), "an open mesh tells what to do: " + mesh.prompt())
	await solid_any()
	check(has_error().contains("open edge"), "the feature has an error: " + has_error())
	check(ui.hand_panel.find("mesh_close") != {}, "the hand panel shows Close holes")
	await shot("mesh_open")
	ui.action("mesh_close")
	await solid("closed again")
	check(at("open") == 0 and at("faces") == n, "one hole closed: " + ui._toast)
	# New points and a new face
	nothing()
	aim3(Vector3(9, -9, 20))
	pull()
	ui.action("mesh_delete")
	ui.action("mesh_open")
	check(mesh.state["kind"] == "edge" and at("selected") == at("open"), "the open edges are selected: %s, %s" % [mesh.state, ui._toast])
	ui.action("mesh_fill")
	check(at("open") == 0, "Fill closes the hole")
	ui.action("mesh_add_point")
	frames()
	aim3(Vector3(10, -10, 10))
	frames()
	var was := at("points")
	pull()
	check(at("points") == was + 1, "a new point on an edge: " + ui._toast)
	push("high")
	ui.action("mesh_reduce")
	check(ui.keypad.visible, "Fewer faces asks for a number")
	push("high")
	ui.action("mesh_plane")
	aim3(Vector3(0, 0, 10))
	ui.right.low = true
	was = at("faces")
	frames()
	pull()
	ui.right.low = false
	frames()
	check(at("faces") > was, "the plane divides the faces: %d" % at("faces"))
	await solid("cut with plane")
	ui.action("mesh_done")
	frames()
	check(not mesh.active and not mesh.root.visible and ui.part.bodies.values()[0]["node"].visible, "Finish mesh shows the part")

func from_solid() -> void:
	cad.exec({"cmd": "new"})
	cad.exec({"cmd": "feature.add", "type": "box", "x": "30", "y": "30", "z": "10", "at": [0, 0, 0], "op": "new"})
	cad.exec({"cmd": "feature.add", "type": "cylinder", "radius": "5", "height": "30", "at": [0, 0, -5], "op": "cut"})
	await solid("plate")
	var exact := volume()
	ui.action("edit_mesh")
	press_item(ui.table, "mesh_from")
	check(mesh.active and at("open") == 0, "the plate is a mesh: %s" % ui._toast)
	await solid("mesh of the plate")
	check(absf(volume() - exact) < 0.01 and ui.part.bodies.size() == 1, "the same shape in the same place: %f, %f" % [volume(), exact])
	turned()
	await shot("mesh_plate")
	var f: Dictionary = ui._feature(mesh.feature)
	check(f["op"] == "replace", "it replaces the solid")
	ui.action("mesh_done")
	# An exact hole through the mesh, and the table
	cad.exec({"cmd": "feature.add", "type": "cylinder", "radius": "2", "height": "30", "at": [10, 10, -5], "op": "cut"})
	await solid("exact hole in the mesh")
	ui.action("history")
	press_item(ui.table, "sizes:%d" % int(f["id"]))
	check(ui.table.find("mesh_level") != {} and ui.table.find("op") == {}, "the table of the mesh")
	await shot("mesh_table")
	ui._show_table("history")
	press_item(ui.table, "mesh_edit:%d" % int(f["id"]))
	check(mesh.active, "Edit in the history")
	mesh.finish()
	cad.exec({"cmd": "feature.edit", "feature": int(f["id"]), "suppressed": true})
	cad.exec({"cmd": "feature.delete", "feature": int(f["id"])})
	await solid("without the mesh")
	check(absf(volume() - (exact - PI * 4.0 * 10.0)) < 4.0, "without the mesh, the exact solid is back: %f, before %f" % [volume(), exact])

## A different part or Undo must stop the mode.
func other_part() -> void:
	ui.table.visible = false
	check(mesh.start("cylinder", 10.0), "a second mesh")
	frames()
	check(mesh.root.visible and ui.part.bodies.size() >= 1, "the other solid stays visible")
	ui.action("undo")
	frames()
	check(not mesh.active, "Undo of the new mesh stops the mode")
	check(mesh.start("ball", 10.0), "a ball")
	ui.action("files")
	press_item(ui.table, "clear")
	frames()
	if ui._table_kind == "message":
		press_item(ui.table, "answer:1")
	frames()
	check(not mesh.active and ui.part.bodies.is_empty() or not mesh.active, "a new part stops the mode")

## Random tools, clicks and pulls. After each step, the core and the editor must have the same mesh, and Undo must bring the first mesh back.
func random(number: int, steps: int) -> void:
	seed(number)
	cad.exec({"cmd": "new"})
	frames()
	check(mesh.start(["box", "cylinder", "ball"].pick_random(), 20.0), "a mesh for the random steps")
	turned()
	var tools_: Array = MeshEditor.LIST.keys().filter(func(t: String) -> bool: return t != "mesh_done")
	var first := JSON.stringify(cad.exec({"cmd": "mesh.get", "feature": mesh.feature}))
	var log_: Array = []
	var start_ := undo_name()
	for i in steps:
		var k := randi() % 10
		if ui.keypad.visible:
			var v: String = ["1", "2.5", "-3", "0", "40", "200"].pick_random()
			log_.append("type " + v)
			ui.keypad.enter(v, true)
			ui.keypad.key("ok")
			frames()
			if ui.keypad.visible:
				ui.keypad.cancel()
		elif k < 4:
			log_.append(tools_.pick_random())
			ui.action(log_[-1])
			frames()
		elif k < 7:
			var b: AABB = mesh.bounds()
			var p := b.position + b.size * Vector3(randf(), randf(), randf())
			log_.append("aim %s" % p)
			aim3(p)
			if k > 4:
				pull()
		elif k == 7:
			log_.append("drag")
			ui.right.trigger = 1.0
			frames()
			for j in 3:
				shift(Vector3(randf_range(-4, 4), randf_range(-4, 4), randf_range(-4, 4)))
			ui.right.low = randi() % 2 == 0
			frames()
			ui.right.trigger = 0.0
			frames()
			ui.right.low = false
			frames()
		elif k == 8:
			var b: String = ["click", "low"].pick_random()
			log_.append(b)
			push(b)
		else:
			log_.append("stick")
			stick([Vector2.RIGHT, Vector2.LEFT, Vector2.UP, Vector2.DOWN].pick_random())
		if not mesh.active:
			check(false, "seed %d, step %d: the mode stopped after %s" % [number, i, log_.slice(-4)])
			return
		if mesh._pull.is_empty() and mesh._drag.is_empty():
			var here: Dictionary = mesh.node.exec({"cmd": "get"})
			var there: Dictionary = cad.exec({"cmd": "mesh.get", "feature": mesh.feature})
			if here["points"].size() != there["points"].size() or Array(here["corners"]) != Array(there["corners"]).map(func(c: Variant) -> int: return int(c)):
				check(false, "seed %d, step %d: a different mesh after %s" % [number, i, log_.slice(-4)])
				return
		if int(mesh.state["faces"]) > 3000 or i % 60 == 59:
			mesh.stop()
			if ui.keypad.visible:
				ui.keypad.cancel()
			var n := 0
			while undo_name() != start_ and n < 200:
				cad.exec({"cmd": "undo"})
				n += 1
			frames()
			if JSON.stringify(cad.exec({"cmd": "mesh.get", "feature": mesh.feature})) != first:
				check(false, "seed %d, step %d: Undo does not bring the first mesh back" % [number, i])
				return
	check(true, "random steps")
