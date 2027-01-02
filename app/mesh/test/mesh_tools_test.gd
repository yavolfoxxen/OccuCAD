# SPDX-License-Identifier: LGPL-2.1-or-later
## Tests the newer mesh tools with the real core. It calls the functions directly. It does not simulate the headset, the hands or the controllers.
## Run: godot --headless --path app -s res://mesh/test/mesh_tools_test.gd
extends SceneTree

const PartShell := preload("res://tests/part_shell.gd")
const MeshEditor := preload("res://mesh/mesh_editor.gd")

var count := 0
var fails := 0
var p := PartShell.new()
var m := MeshEditor.new()


func check(ok: bool, what: String) -> void:
	count += 1
	if not ok:
		fails += 1
		print("FAIL: ", what, "  ", p.said, " ", p.errors)


func _initialize() -> void:
	run.call_deferred()


func near(a: float, b: float, what: String) -> void:
	check(absf(a - b) < 1e-3, "%s: %f, not %f" % [what, a, b])


## Selects the element nearest to a line of sight.
func pick(kind: String, from: Vector3, mode: String = "add") -> Dictionary:
	m._kind(kind)
	var h := m._pick(from, Vector3(0, 0, -1), kind)
	m._toggle(h, mode)
	return h


func choose(cmd: String) -> void:
	m.node.exec({"cmd": cmd})
	m._changed()


func points() -> PackedVector3Array:
	var out := PackedVector3Array()
	for a: Array in m.node.exec({"cmd": "get"})["points"]:
		out.append(Vector3(a[0], a[1], a[2]))
	return out


func new_mesh(shape: String) -> void:
	m.finish()
	while p.exec({"cmd": "undo"}, true).get("ok", false):
		pass
	check(m.start(shape, 20.0), "a new mesh: " + shape)   # z is 0 to 20.


func run() -> void:
	p.start(root)
	p.main["aim"] = Transform3D(Basis.IDENTITY, Vector3(0, 0, 0.3))
	m.ui = p
	# Each tool on the wheel exists, has a hint, and gives a reason if it is dim.
	new_mesh("box")
	for id: String in MeshEditor.LIST:
		check((MeshEditor.LIST[id]["hint"] as String).length() <= 75, "the hint of %s is short" % id)
		check(m.need(id) != "", "a reason for " + id)
	for w: String in MeshEditor.SPOKEN:
		check(MeshEditor.LIST.has(MeshEditor.SPOKEN[w]), "the word " + w)
	# Slide: the new line around the box goes up by half of the distance to the top.
	check(m._do({"cmd": "loop", "edge": m._pick(Vector3(0, 0, 100), Vector3(0.1, 0, -1).normalized(), "edge").get("edge", Vector2i(0, 1)), "cuts": 1, "position": 0.5}, "Loop cut").get("ok", false), "a loop cut")
	m.action("mesh_slide")
	check(m.tool == "mesh_slide", "slide starts")
	m.size(50.0)
	check(m.tool == "mesh_select" and p.state["can_undo"], "slide is accepted")
	check(m.node.get_state()["closed"] and not m.node.get_state()["crossing"], "the mesh is closed after the slide")
	m._kind("face")
	check(not m.can("mesh_slide") and "points or edges" in m.need("mesh_slide"), "slide needs points or edges")
	# Slide with the movement of the hand. A corner follows its edge.
	new_mesh("box")
	pick("point", Vector3(10, 10, 100), "replace")
	m._begin("mesh_slide")
	m._pull["tip"] = Vector3(10, 10, 20)
	m._slide(Vector3(0.5, 0.2, -5), -1.0)
	near(float(m._pull["value"]), 0.25, "the part of the edge")
	m._slide(Vector3(0, 0, -4.6), -1.0, true)
	near(float(m._pull["value"]), 0.2, "steps of 10 percent")
	m.accept()
	check(points().has(Vector3(10, 10, 16)), "the corner is on its edge")
	m.undo()
	m.load_state()
	check(points().has(Vector3(10, 10, 20)), "undo of the slide")
	# Two quick clicks select the loop, and two more remove it.
	new_mesh("torus")
	m._kind("edge")
	choose("select.clear")
	var from := Vector3(7.4, 1.0, 100)
	var h := m._pick(from, Vector3(0, 0, -1), "edge")
	m._click(h, from, Vector3(0, 0, -1))
	check(m._count() == 1, "one click selects one edge")
	m._click(h, from, Vector3(0, 0, -1))
	check(m._count() in [8, 16], "two clicks select the loop: %d" % m._count())
	h["selected"] = true
	m._click(h, from, Vector3(0, 0, -1))
	m._click(h, from, Vector3(0, 0, -1))
	check(m._count() == 0, "two clicks remove the loop")
	for kind: String in ["point", "face"]:
		m._kind(kind)
		h = m._pick(from, Vector3(0, 0, -1), kind)
		check(not h.is_empty(), "the pointer finds a " + kind)
		m._click(h, from, Vector3(0, 0, -1))
		m._click(h, from, Vector3(0, 0, -1))
		check(m._count() in [8, 16], "a loop of %ss: %d" % [kind, m._count()])
		choose("select.clear")
	# Select path, and continue it.
	new_mesh("box")
	m._kind("face")
	choose("select.all")
	m.action("mesh_divide")
	m._kind("point")
	choose("select.clear")
	pick("point", Vector3(-10, 10, 100))
	pick("point", Vector3(10, 10, 100))
	m.action("mesh_path")
	check(m._count() == 3, "a path of three points: %d" % m._count())
	pick("point", Vector3(10, -10, 100))
	m.action("mesh_path")
	check(m._count() == 5, "the path continues: %d" % m._count())
	# Flat area, border, circle.
	pick("face", Vector3(5, 5, 100), "replace")
	m.action("mesh_flat_area")
	check(m._count() == 4, "the top of the box")
	m.action("mesh_circle")
	check(not p.pad.is_empty(), "the circle asks for a radius")
	p.answer("8")
	check(Array(points()).filter(func(q: Vector3) -> bool: return absf(Vector2(q.x, q.y).length() - 8.0) < 1e-3 and absf(q.z - 20.0) < 1e-3).size() == 8, "eight points on the circle")
	m.action("mesh_border")
	check(m.state["kind"] == "edge" and m._count() == 8, "the border")
	m.action("mesh_corners")
	check(m._count() > 8, "the corner edges")
	# Scale with 0 in one direction makes the selection flat.
	m._kind("face")
	pick("face", Vector3(3, 3, 100), "replace")
	m.action("mesh_poke")
	check(m.state["kind"] == "point" and m._count() == 1, "the point in the face is selected")
	m._kind("edge")
	m.action("mesh_scale")
	check(m.tool == "mesh_select", "scale needs a selection")
	m._kind("point")
	choose("select.all")
	m.action("mesh_scale")
	m.axis = 3
	m.size(0.0)
	check(is_zero_approx(m.bounds().size.z), "a flat mesh")
	# Knife: two cuts from edge to edge. The third point is on a different face.
	new_mesh("box")
	m.action("mesh_knife")
	check(m.tool == "mesh_knife", "the knife starts")
	m.stop()
	check(m._from == -1, "the knife has no start")
	var r: Dictionary = m.node.exec({"cmd": "knife", "edge": m._pick(Vector3(10, 0, 100), Vector3(0, 0, -1), "edge")["edge"]})
	check(r["ok"] and r["changed"], "the first point of the knife")
	r = m.node.exec({"cmd": "knife", "from": r["point"], "edge": m._pick(Vector3(-10, 0, 100), Vector3(0, 0, -1), "edge")["edge"]})
	check(r["ok"] and r["changed"] and int(m.node.get_state()["faces"]) == 7, "a cut")
	m.action("mesh_triangles")
	check(int(m.node.get_state()["faces"]) == int(m.node.get_state()["triangles"]), "only triangles")
	# The ball
	m._kind("face")
	m.action("mesh_ball")
	check(m.tool == "mesh_ball" and m._ball > 0.0, "the ball has a size")
	check(m.back() and m.tool == "mesh_select", "B closes the ball")
	for id: String in ["mesh_knife", "mesh_ball", "mesh_slide", "mesh_spin"]:
		m.tool = id
		check(m.prompt() != "" and not m.labels("A").is_empty(), "the texts of " + id)
	# The tools with a movement of the hand: each one gives a mesh that is a solid.
	for c: Array in [["mesh_bevel", 2.0], ["mesh_wire", 2.0], ["mesh_thick", 1.0], ["mesh_twist", 20.0], ["mesh_taper", 50.0], ["mesh_lean", 20.0], ["mesh_bend", 10.0], ["mesh_to_ball", 50.0]]:
		new_mesh("box")
		m._kind("face")
		choose("select.all")
		m.action(c[0])
		check(m.tool == c[0], "%s starts" % c[0])
		check(m.prompt() != "" and not m.labels("A").is_empty(), "the texts of " + c[0])
		if c[0] == "mesh_bevel":
			m.rounds = 3
		m.size(c[1])
		check(m.tool == "mesh_select" and m.node.get_state()["closed"] and p.state["can_undo"], "%s is accepted" % c[0])
		if c[0] == "mesh_bevel":
			check(int(m.node.get_state()["faces"]) > 40, "a round bevel: %d" % int(m.node.get_state()["faces"]))
	# A form follows the hand, and B stops it.
	new_mesh("cylinder")
	m._kind("face")
	choose("select.all")
	m.action("mesh_twist")
	m._form(m._form_value(0.1))
	near(float(m._pull["value"]), 60.0, "10 cm are 60 degrees")
	m.back()
	check(m.tool == "mesh_select" and points().has(Vector3(10, 0, 0)), "B stops the twist")
	# Hide and show: the pointer goes through hidden faces, and the selection does not contain them.
	new_mesh("box")
	m._kind("face")
	pick("face", Vector3(1, 1, 100), "replace")
	m.action("mesh_hide")
	check(int(m.state["hidden"]) == 1 and m._count() == 0, "one face is hidden")
	near((m._pick(Vector3(1, 1, 100), Vector3(0, 0, -1), "face")["at"] as Vector3).z, 0.0, "the pointer goes through the hidden face")
	choose("select.all")
	check(m._count() == 5, "five visible faces")
	check(m.node.faces_mesh(0, Color.WHITE, Color.RED).surface_get_array_len(0) == 30, "ten triangles in the picture")
	check(m.node.faces_mesh(1, Color.WHITE, Color.RED).surface_get_array_len(0) == 5 * 4 * 2 * 3, "the smooth picture hides the face too")
	m._kind("face")
	choose("select.clear")
	pick("face", Vector3(1, 1, 100), "replace")
	m.action("mesh_divide")
	check(int(m.state["hidden"]) == 1, "the hidden face stays hidden after a change: %d" % int(m.state["hidden"]))
	m.action("mesh_show")
	check(int(m.state["hidden"]) == 0 and not m.can("mesh_show"), "all faces are visible")
	pick("face", Vector3(1, 1, 100), "replace")
	m.action("mesh_hide_others")
	check(int(m.state["hidden"]) == int(m.state["faces"]) - 1, "only one face is visible")
	m._kind("point")
	choose("select.all")
	check(m._count() == 4, "four visible points: %d" % m._count())
	check(m.node.points_mesh(Color.WHITE, Color.RED).surface_get_array_len(0) == 16, "four points in the picture")
	# Rip, separate, fill with a grid
	new_mesh("box")
	m._kind("face")
	pick("face", Vector3(1, 1, 100), "replace")
	m.action("mesh_rip")
	check(int(m.state["open"]) == 8, "the face is separate")
	m.undo()
	m.load_state()
	pick("face", Vector3(1, 1, 100), "replace")
	var features: int = p.state["features"].size()
	m.action("mesh_separate")
	check(p.state["features"].size() == features + 1 and int(m.state["faces"]) == 5, "a new mesh feature")
	m.undo()
	m.load_state()
	check(p.state["features"].size() == features and int(m.state["faces"]) == 6, "one undo of separate")
	new_mesh("cylinder")
	m._kind("face")
	pick("face", Vector3(1, 1, 100), "replace")
	m.action("mesh_grid")
	check(m._count() == 9 and m.node.get_state()["closed"], "a grid in the round face")
	m.action("mesh_second")
	check(m._count() == 5, "every second face: %d" % m._count())
	# Spin: a face of the box about a line at its side
	new_mesh("box")
	m._kind("face")
	pick("face", Vector3(1, 1, 100), "replace")
	m.action("mesh_spin")
	m.hover = {"points": PackedVector3Array([Vector3(30, 0, 20), Vector3(30, 1, 20)])}
	var l := m._spin_axis(false)
	check(l[1] == Vector3.UP, "the axis is the edge")
	m._ask_spin(l[0], l[1])
	for a: String in ["90", "0", "6"]:
		p.answer(a)
	check(m.tool == "mesh_select" and int(m.node.get_state()["faces"]) == 6 + 24 and m.node.get_state()["closed"], "the spin: %d" % int(m.node.get_state()["faces"]))
	m.tool = "mesh_select"
	m._draw()
	await p.ready_()
	check(p.errors.is_empty(), "no errors of the core")
	print("mesh_tools_test: %d checks, %d failures" % [count, fails])
	quit(1 if fails else 0)
