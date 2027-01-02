# SPDX-License-Identifier: LGPL-2.1-or-later
# Calls the functions of "Strength" directly, with a beam from the core, and compares the results with the formulas.
# Run: godot --headless --path app -s res://tests/strength_test.gd
extends SceneTree

const U := preload("res://vr/util.gd")
const Tool_ := preload("res://strength/strength_tool.gd")

class Part:
	extends RefCounted
	var bodies := {}
	var sel: Array = []
	var looks := {}
	func look(id: int) -> Dictionary:
		return looks.get(id, {})
	func is_hidden(_id: int) -> bool:
		return false
	func solid_name(id: int) -> String:
		return "Solid %d" % id
class Clay:
	func hides_part() -> bool:
		return false
class Section:
	func active() -> bool:
		return false
class HandPanel:
	func _wrap(t: String, _w: float, _s: int) -> Array:
		return [t]
class Stub:
	extends Node3D
	var cad: Node
	var model := Node3D.new()
	var part := Part.new()
	var clay := Clay.new()
	var section := Section.new()
	var surface := {"on": false}
	var hand_panel := HandPanel.new()
	var view: RefCounted = preload("res://vr/view_control.gd").new()
	var table := {"visible": true}
	var _table_kind := "strength"
	var state := {}
	var active := 0
	var head := Transform3D(Basis.IDENTITY, Vector3(0, 1.5, 0))
	var said: Array = []
	var type_ := ""          # The text that the number pad gives
	func _mode() -> Variant:
		return null
	func eye() -> Vector3:
		return head.origin
	func ask(_title: String, _value: String, done: Callable, _unit := "mm") -> void:
		done.call(type_)
	func toast(t: String, _bad := false) -> void:
		said.append(t)
	func _show_table(_kind: String, _place := true) -> void:
		pass

var cad: Node
var ui: Stub
var tool_: RefCounted
var checks := 0
var faults := 0

func check(ok: bool, what: String) -> void:
	checks += 1
	if not ok:
		faults += 1
		print("FAIL ", what)

func near(a: float, b: float, part: float, what: String) -> void:
	check(absf(a - b) <= part * absf(b), "%s: %s, formula %s" % [what, a, b])

func _initialize() -> void:
	run.call_deferred()

func ready_body(id: int) -> void:
	for i in 3000:
		await process_frame
		if cad.calculating() == 0.0 and id in cad.get_state().get("bodies", []):
			break
	ui.state = cad.get_state()
	ui.part.bodies[id] = {"solid": true, "mesh": cad.body_mesh(id), "node": ui.part.bodies.get(id, {}).get("node", Node3D.new())}

## The face of a solid in a direction
func face(id: int, from: Vector3, d: Vector3) -> Dictionary:
	return {"kind": "face", "body": id, "n": cad.pick_ray(id, from, d)["face"]}

func wait() -> void:
	for i in 6000:
		await process_frame
		tool_.update()
		if not tool_.running():
			return
	check(false, "the calculation did not end")

func run() -> void:
	cad = ClassDB.instantiate("VrCad")
	root.add_child(cad)
	ui = Stub.new()
	ui.cad = cad
	root.add_child(ui)
	ui.add_child(ui.model)
	ui.view.root = ui.model
	tool_ = Tool_.new()
	tool_.ui = ui
	tool_.setup()
	var box: int = cad.exec({"cmd": "feature.add", "type": "box", "x": "100", "y": "10", "z": "10", "op": "new"}).feature
	await ready_body(box)
	var at: AABB = cad.body_mesh(box).get_aabb()
	var c := at.get_center()
	tool_.start()
	check(tool_.on and tool_.body == box and tool_.need().begins_with("Select the faces that cannot move"), "start: " + tool_.need())
	check(str(tool_.rows()).contains("This calculation can be slow"), "the warning is in the table")
	ui.part.sel = [face(box, c + Vector3(-200, 0, 0), Vector3.RIGHT)]
	tool_.press("stress_fix", "")
	check(tool_.fixed.size() == 1 and ui.part.sel.is_empty() and tool_.need().contains("force"), "held face")
	ui.part.sel = [face(box, c + Vector3(200, 0, 0), Vector3.LEFT)]
	ui.type_ = "10"
	tool_.press("stress_add", "")
	check(tool_.loads.size() == 1 and tool_.direction(tool_.loads[0]).is_equal_approx(Vector3.LEFT) and tool_.need() == "", "force into the face: %s" % [tool_.loads])
	while tool_.loads[0]["way"] != "-Z":
		tool_.press("stress_way", "0")
	tool_.stiffness = 2000.0
	check(not tool_.running() and tool_.result().is_empty(), "nothing starts without the button")
	tool_.press("stress_go", "")
	check(tool_.running() and ui.said[-1].contains("slow"), "start of the calculation")
	await wait()
	var beam := 10.0 * 1e6 / (3.0 * 2000.0 * 10000.0 / 12.0)   # F L^3 / 3 E I
	near(tool_.move(), beam, 0.03, "movement")
	check(tool_.stress() > 5.7 and tool_.stress() < 9.0, "stress at the held face: %s, formula 6" % tool_.stress())
	check(tool_.result()["at_fixed"] and (tool_.result()["move_at"] as Vector3).x > at.end.x - 1.0, "places %s" % [tool_.result()])
	near(tool_.safety(), 50.0 / tool_.stress(), 0.001, "factor")
	check(tool_._view.visible and not ui.part.bodies[box]["node"].visible and tool_._view.mesh.get_surface_count() == 1, "colors")
	check(tool_._view.mesh.get_aabb().is_equal_approx(at), "the colored surface is at the place of the solid")
	ui.surface["on"] = true
	tool_.update()
	check(not tool_._view.visible, "\"Examine surface\" hides the colors of the stress")
	ui.surface["on"] = false
	tool_.update()
	# A different size of the force or of the strength needs no new calculation.
	var was: float = tool_.stress()
	ui.type_ = "200"
	tool_.press("stress_force", "0")
	near(tool_.stress(), was * 20.0, 0.001, "stress after a change of the force")
	near(tool_.move(), beam * 20.0, 0.03, "movement after a change of the force")
	check(tool_.safety() < 1.0 and tool_.lines()[0][0].begins_with("Too weak"), "too weak: %s" % [tool_.lines()])
	tool_.press("stress_way", "0")
	check(tool_.factor() == 0.0 and tool_.lines()[0][0].contains("Start"), "a different direction needs a new calculation")
	# The layers of a print: the part stands on the held face, and the force pulls it.
	ui.part.looks[box] = {"print_face": tool_.fixed[0]["n"]}
	while tool_.loads[0]["way"] != "out":
		tool_.press("stress_way", "0")
	tool_.press("stress_go", "")
	await wait()
	check(float(tool_.result()["layer"]) * tool_.factor() > 1.9 and float(tool_.result()["layer"]) * tool_.factor() < 4.0 and tool_.layer_limit() == 25.0, "pull between the layers %s" % [tool_.result()])
	tool_.press("stress_see", "stress")
	tool_.press("stress_bend", "")
	tool_.update()
	check(tool_._mark.visible and float(tool_._view.material_override.get_shader_parameter("bend")) > 1.0, "larger movement")
	# A change of the part: the faces stay, and the old result goes away.
	cad.exec({"cmd": "feature.edit", "feature": box, "y": "20"})
	await ready_body(box)
	tool_.update()
	check(tool_.result().is_empty() and tool_.fixed.size() == 1 and tool_.loads.size() == 1 and not tool_._view.visible, "the part changed: %s" % [ui.said])
	# Stop
	tool_.fine = true
	tool_.press("stress_go", "")
	var t := Time.get_ticks_msec()
	tool_.press("stress_stop", "")
	await wait()
	check(Time.get_ticks_msec() - t < 1500 and tool_.state["failure"] == "", "stop: %d ms" % (Time.get_ticks_msec() - t))
	tool_.press("stress_mat", "")
	check(str(tool_.rows()).contains("Steel"), "materials")
	tool_.press("stress_use", "Steel")
	check(tool_.stiffness == 205000.0 and tool_.layer_limit() == 0.0 or tool_.strength == 250.0, "steel")
	tool_.press("stress_end", "")
	check(not tool_.on and not tool_._view.visible and not tool_._marks.visible, "end")
	print("%d checks, %d faults" % [checks, faults])
	quit(1 if faults > 0 else 0)
