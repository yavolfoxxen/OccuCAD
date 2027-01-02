# SPDX-License-Identifier: LGPL-2.1-or-later
## The part must get all changes of the clay, also if the app saves the clay at the same time. This test sends commands and has no hands.
## Run: godot --headless --path app -s sculpt/test/clay_keep_test.gd
extends SceneTree

class Part extends RefCounted:
	var bodies := {}

class View extends RefCounted:
	func fit(_at: Vector3, _size: float, _head: Transform3D) -> void:
		pass

class Ui extends Node3D:
	signal save_needed
	var cad: Node
	var model: Node3D
	var head := Transform3D.IDENTITY
	var state := {}
	var active := 0
	var editor: Object
	var part := Part.new()
	var view := View.new()
	func exec(c: Dictionary, _quiet := false) -> Dictionary:
		var r: Dictionary = cad.exec(c)
		if not c.has("live"):   # The same as in vr_root.gd
			sync()
		return r
	func sync() -> void:
		state = cad.get_state()
		if editor != null:
			editor.load_state(state)
	func toast(_t: String, _bad := false) -> void:
		pass
	func tick(_a: float, _b := 0.0) -> void:
		pass
	func show_info(_at: Variant, _a: String, _b: String) -> void:
		pass

var fails := 0

func check(ok: bool, text: String) -> void:
	if not ok:
		fails += 1
		printerr("FAIL ", text)

func _initialize() -> void:
	run.call_deferred()

func add_clay(e: Object, x: float) -> void:
	e.node.call("exec", {"cmd": "stroke.begin", "tool": "clay", "tip": "ball"})
	for i in 5:
		e.node.call("exec", {"cmd": "stroke.move", "pose": Transform3D(Basis.IDENTITY, Vector3(x, 0, i * 2.0)), "radius": 12.0, "strength": 0.05})
	e.node.call("exec", {"cmd": "stroke.end"})

func run() -> void:
	var ui := Ui.new()
	ui.cad = ClassDB.instantiate("VrCad")
	ui.model = Node3D.new()
	root.add_child(ui)
	ui.add_child(ui.cad)
	ui.add_child(ui.model)
	var e: Object = load("res://sculpt/sculpt_editor.gd").new()
	e.ui = ui
	ui.editor = e
	for how: String in ["finish", "action", "copy"]:
		e._new(1.0)
		e.node.call("exec", {"cmd": "ball", "center": Vector3.ZERO, "radius": 30.0})
		e.node.call("wait")
		e._enter()
		e._keep("keep")   # The app saves the clay. The user continues to work.
		add_clay(e, 34.0)
		var n: Node = e.node
		match how:
			"finish":
				e.finish()
			"copy":
				e.keep_copy()
			"action":
				e.action("clay_done")
				for i in 400:
					await process_frame
					if not e.active:
						break
					OS.delay_msec(5)
		check(e.active == (how == "copy"), "%s: the mode" % how)
		var id: int = e._last
		var now: AABB = n.call("get_state")["box"]
		var d: Dictionary = ui.cad.exec({"cmd": "sculpture.get", "sculpture": id})
		var other: Node = ClassDB.instantiate("VrClay")
		root.add_child(other)
		other.call("exec", {"cmd": "load", "data": d.get("data", "")})
		other.call("wait")
		var kept: AABB = other.call("get_state")["box"]
		check(now.end.x > 32.0 and absf(now.end.x - kept.end.x) < 0.01, "%s: the part has the last stroke: %s, %s" % [how, now.end.x, kept.end.x])
		other.queue_free()
		if e.active:
			e.finish()
	# The user works without a stop of 20 seconds. The part must get the clay after 2 minutes, but not during a stroke.
	e._new(1.0)
	e.node.call("exec", {"cmd": "ball", "center": Vector3.ZERO, "radius": 30.0})
	e.node.call("wait")
	e._enter()
	var first := -1
	for i in 40:   # A stroke each 5 seconds
		add_clay(e, 30.0 + i * 0.1)
		e.node.call("wait")
		e._keep_in_time(0.01)
		e._stroke = true
		e._keep_in_time(4.0)
		check(e._commit == "", "no save during a stroke")
		e._stroke = false
		e._keep_in_time(0.99)
		if e._commit != "":
			first = i * 5
			break
	e._wait()
	check(first >= 110 and first <= 130, "the part has the clay after 2 minutes: %d s" % first)
	check(e.id != 0 and e._kept == int(e.node.call("get_state")["version"]), "the part has the last version")
	e.finish()
	# The start must not wait for the ball. If the user stops the mode immediately, the part gets the full ball.
	var old: AABB = e.box()
	e.start()
	check(e.active and e.node.call("get_state")["busy"], "the start does not wait for the ball")
	e.finish()
	var all: Array = ui.cad.get_state()["sculptures"]
	check(not e.active and all.size() == 5, "the part has the new ball")
	e.node = e.views[int(all[-1]["id"])]["node"]
	var ball: AABB = e.node.call("get_state")["box"]
	check(absf(ball.size.x - old.get_longest_axis_size() * 0.5) < 1.0, "the ball is complete")
	check(old.size != Vector3.ZERO and ball.position.z > old.end.z - 1.0, "the ball is above the other sculptures")
	e.node = null
	# The command "delete sculpture" gives the last strokes to the part first. One Undo gives all of the clay back.
	e.edit(int(all[-1]["id"]))
	add_clay(e, 42.0)
	e.node.call("wait")
	var wide: AABB = e.node.call("get_state")["box"]
	e.action("say_delete")
	check(not e.active and ui.cad.get_state()["sculptures"].size() == 4, "delete: the part does not have the sculpture")
	ui.exec({"cmd": "undo"})
	var back: Node = ClassDB.instantiate("VrClay")
	root.add_child(back)
	back.call("exec", {"cmd": "load", "data": ui.cad.exec({"cmd": "sculpture.get", "sculpture": int(all[-1]["id"])}).get("data", "")})
	back.call("wait")
	check(absf((back.call("get_state")["box"] as AABB).end.x - wide.end.x) < 0.01, "delete, then undo: the last stroke is also back")
	back.queue_free()
	# The sizes of the brush, and the brush that removes
	var r: float = e.radius
	e.action("say_larger")
	check(is_equal_approx(e.radius, r * 1.5), "a larger brush")
	e.action("say_smaller")
	check(is_equal_approx(e.radius, r), "a smaller brush")
	e.action("say_remove")
	check(e.tool == "clay_add" and e.reverse, "the brush removes clay")
	# Clay that this version cannot read. The user opens it immediately, before the app knows this. The part must keep the data.
	var odd: Dictionary = ui.exec({"cmd": "sculpture.set", "data": "QUJDREVGR0g=", "name": "Odd", "how": "add"})
	check(odd.get("ok", false), "the part keeps data that the app cannot read")
	e.edit(int(odd.get("sculpture", 0)))
	if e.active:
		e.finish()
	for i in 20:
		await process_frame
		OS.delay_msec(5)
	check(not e.active, "the mode stops")
	check(ui.cad.get_state()["sculptures"].any(func(q: Dictionary) -> bool: return q["name"] == "Odd"), "the sculpture is not deleted")
	print("clay_keep_test: ", "OK" if fails == 0 else str(fails) + " failures")
	quit(1 if fails > 0 else 0)
