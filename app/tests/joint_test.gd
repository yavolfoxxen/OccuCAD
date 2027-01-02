# SPDX-License-Identifier: LGPL-2.1-or-later
## Joints: the calculations, and the commands to the core. This test sends commands and has no hands.
## Run: godot --headless --path app -s tests/joint_test.gd
extends SceneTree

const Joints := preload("res://vr/joint_editor.gd")

class Part extends RefCounted:
	var bodies := {}
	var hidden: Array = []
	func is_hidden(b: int) -> bool:
		return b in hidden
	func look(_b: int) -> Dictionary:
		return {}
	func solid_name(b: int) -> String:
		return "Body%d" % b
	func color_of(_b: int) -> Color:
		return Color.GRAY
	func edge_material() -> Material:
		return null
	func bounds() -> AABB:
		return AABB(Vector3.ZERO, Vector3.ONE * 100.0)

class Ui extends Node3D:
	var cad: Node
	var model: Node3D
	var table := {"visible": false}
	var _table_kind := ""
	var state := {}
	var active := 0
	var part := Part.new()
	var editor: Object
	var last := ""
	var answer: Callable
	var first := ""
	func exec(c: Dictionary, _quiet := false) -> Dictionary:
		var r: Dictionary = cad.exec(c)
		if not c.has("live"):   # The same as in vr_root.gd
			sync()
		return r
	func sync() -> void:
		state = cad.get_state()
		editor.load_state()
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
	func eye() -> Vector3:
		return Vector3(0, 0, 500)
	func _feature(_i: int) -> Dictionary:
		return {}
	func ask(_t: String, _v: String, done: Callable, _u := "mm") -> void:
		answer = done
		first = _v
	func fit() -> void:
		pass

var fails := 0

func check(ok: bool, text: String) -> void:
	if not ok:
		fails += 1
		printerr("FAIL ", text)

func _initialize() -> void:
	run.call_deferred()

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
	check(absf(Joints.angle_between(Vector3(5, 5, 0), Vector3.BACK, Vector3(10, 5, 3), Vector3(5, 9, -7)) - 90.0) < 1e-3, "angle")
	check(Joints.angle_between(Vector3.ZERO, Vector3.BACK, Vector3(0, 0, 4), Vector3(1, 0, 0)) == 0.0, "a point on the axis")
	check((Joints.pose_of([0, -1, 0, 7, 1, 0, 0, 8, 0, 0, 1, 9]) * Vector3(1, 0, 0)).is_equal_approx(Vector3(7, 9, 9)), "pose")
	var ui := Ui.new()
	ui.cad = ClassDB.instantiate("VrCad")
	ui.model = Node3D.new()
	root.add_child(ui)
	ui.add_child(ui.cad)
	ui.add_child(ui.model)
	var p: Object = Joints.new()
	p.ui = ui
	ui.editor = p
	p.setup()
	var box := int(ui.exec({"cmd": "feature.add", "type": "box", "x": "60", "y": "40", "z": "10", "op": "new"})["feature"])
	var lid := int(ui.exec({"cmd": "feature.add", "type": "box", "x": "60", "y": "40", "z": "4", "op": "new", "at": [0, 0, 10]})["feature"])
	await bodies(ui, 2)
	p.start()
	check(p.active and p._nodes.size() == 2 and p.rows().size() == 1 and not p.can("joint_value"), "start")
	p.action("joint_hinge")
	# The lower edge of the lid at Y = 20 is the axis.
	var hit: Dictionary = p._find(Vector3(0, 100, 10.05), Vector3(0, -1, 0))
	check(hit.get("body") == lid and absf(hit["p"].y - 20.0) < 1e-3, "ray %s" % hit)
	p._item = p._item_at(hit)
	p._hover = lid
	check(p._item.has("edge") and absf(absf(p._item["dir"].x) - 1.0) < 1e-4, "edge %s" % p._item)
	var edge: Dictionary = p._item
	var top := int(hit["face"])
	p._select(hit)   # There are only two solids, so the box holds the lid.
	check(p.joints.size() == 1 and p.sel != 0 and p.making.is_empty(), "joint %s %s" % [p.joints, ui.last])
	var j: int = p.sel
	# A pull of the front side of the lid. The lid opens when it goes up.
	p.grab(lid, Vector3(0, -20, 12), 50.0)
	for i in 19:
		var a := deg_to_rad(5.0 * i)
		p._pull(Vector3(0, 20, 10) + Vector3(0, -40.0 * cos(a) + 2.0 * sin(a), 2.0 * cos(a) + 40.0 * sin(a)), false)
	p._drag = {}
	check(absf(absf(p.value_of(j)[0]) - 90.0) < 0.01, "90 degrees: %s" % p.value_of(j)[0])
	check((p.poses[lid] * Vector3(0, -20, 10)).is_equal_approx(Vector3(0, 20, 50)), "the lid is open %s" % (p.poses[lid] * Vector3(0, -20, 10)))
	check(not ui.state["undo_name"].is_empty() and ui.state["undo_name"] == "Joint", "a movement is not a step")
	await touch(p)
	check(p.touching.is_empty(), "the open lid touches nothing")
	p._exact(j, "angle", 20.0 * signf(p.value_of(j)[0]) * -1.0)   # Into the box
	await touch(p)
	check(p.touching.size() == 1 and p._red.get_surface_count() == 1 and p.prompt().begins_with("Red"), "red %s" % [p.touching])
	p.values[str(j)] = [-30.04, 0.0]
	p._ask_limit(p.of(j), "angle", 0)
	check(ui.first == "-30", "the limit starts at the position: %s" % ui.first)
	ui.answer.call("-110")
	check((p.of(j)["angle"] as Array).size() == 2 and p.rows().size() >= 4, "limits %s" % p.of(j))
	p.pressed("anglefree:%d" % j)
	check(not p.of(j).has("angle"), "no limits")
	p.pressed("kind:%d" % j)
	check(p.of(j)["kind"] == "slide", "type")
	p._exact(j, "distance", 12.0)
	check(absf(absf(p.poses[lid].origin.x) - 12.0) < 1e-3, "slide")
	p.action("joint_home")
	check(p.poses.is_empty() and p.value_of(j) == [0.0, 0.0], "all solids are back")
	p.pressed("delete:%d" % j)
	check(p.joints.is_empty() and p.sel == 0, "delete")
	ui.exec({"cmd": "undo"})
	check(p.joints.size() == 1, "undo")
	p.action("joint_done")
	check(not p.active and p._red.get_surface_count() == 0, "finish")
	# The selected edge of the part makes a hinge, and a flat face makes a slide.
	for k: Array in [["edge", edge["edge"], "hinge"], ["face", top, "slide"]]:
		ui.exec({"cmd": "joint.delete", "joint": int(ui.state["joints"][0]["id"])})
		p.start({"kind": k[0], "body": lid, "n": k[1]})
		check(p.joints.size() == 1 and p.joints[0]["kind"] == k[2] and int(p.joints[0]["to"]) == box, "a selected %s %s" % [k[0], p.joints])
		p.finish()
	# With a third solid, the user selects the solid that holds it.
	ui.exec({"cmd": "joint.delete", "joint": int(ui.state["joints"][0]["id"])})
	ui.exec({"cmd": "feature.add", "type": "box", "x": "5", "y": "5", "z": "5", "op": "new", "at": [90, 0, 0]})
	await bodies(ui, 3)
	p.start({"kind": "edge", "body": lid, "n": edge["edge"]})
	check(p.joints.is_empty() and p.making.get("body") == lid and p.prompt().contains("push A"), "first step")
	p._hover = box
	p._select({"p": Vector3.ZERO, "t": 1.0})
	check(p.joints.size() == 1, "three solids")
	# A post stops the open lid at 134 degrees. The corner of the post is 25 mm behind the axis and 20 mm higher.
	# 180 - atan(20 / 25) - asin(4 / 32.02) = 134.16
	ui.exec({"cmd": "feature.add", "type": "box", "x": "5", "y": "5", "z": "30", "op": "new", "at": [0, 47.5, 0]})
	await bodies(ui, 4)
	p.load_state()
	j = int(p.joints[0]["id"])
	var open := 1.0 if (Transform3D(Basis((Joints.U.v3(p.joints[0]["dir"])).normalized(), deg_to_rad(90.0)), Vector3.ZERO) * Vector3(0, -1, 0)).z > 0.0 else -1.0
	p.action("joint_stop")
	check(p.mover.stop, "the stop is on")
	p.mover.want(j, 170.0 * open, 0.0)
	var tries := 0
	while not p.mover.blocked and tries < 5000:
		tries += 1
		p.mover.update(0.01)
		OS.delay_msec(1)
	check(p.mover.blocked and absf(p.value_of(j)[0] * open - 134.16) < 0.4, "the lid stops at the post: %s after %d frames" % [p.value_of(j)[0], tries])
	p.mover.want(j, 20.0 * open, 0.0)
	for i in 3000:
		p.mover.update(0.01)
		OS.delay_msec(1)
		if absf(p.value_of(j)[0] - 20.0 * open) < 0.01:
			break
	check(absf(p.value_of(j)[0] - 20.0 * open) < 0.01, "the lid goes back: %s" % p.value_of(j)[0])
	# "Play" finds the two contacts: the post and the box.
	p.sel = j
	p.action("joint_play")
	for i in 20000:
		p.mover.update(0.01)
		OS.delay_msec(1)
		if not is_nan(p.mover.found[j][0]) and not is_nan(p.mover.found[j][1]):
			break
	var range_: Array = p.mover.found[j].map(func(v: float) -> float: return v * open)
	range_.sort()
	check(absf(range_[0]) < 0.3 and absf(range_[1] - 134.16) < 0.4, "the two contacts: %s, %s" % [range_, p.mover.result(j)])
	p.action("joint_play")
	check(p.mover.playing == 0, "play stops")
	p.action("joint_stop")
	p.pressed("anglefree:%d" % j)
	p.action("joint_play")
	p.mover.update(0.3)
	p.mover.update(0.3)
	check(not p.mover.stop and p.value_of(j)[0] != 0.0, "play without a stop")
	check(p.back() and p.mover.playing == 0, "B stops it")
	p.finish()
	for id: String in Joints.LIST:
		check((Joints.LIST[id]["hint"] as String).length() <= 75, "hint " + id)
	print("joint_test: ", "OK" if fails == 0 else str(fails) + " failures")
	quit(1 if fails else 0)

## Waits for the red parts of the last position.
func touch(p: Object) -> void:
	for i in 400:
		await process_frame
		var r: Dictionary = p.ui.cad.exec({"cmd": "touch.state"})
		p._read_touch()
		if not r["running"]:
			return
		OS.delay_msec(5)
