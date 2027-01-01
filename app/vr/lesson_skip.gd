# SPDX-License-Identifier: LGPL-2.1-or-later
# "Skip" in a lesson: the app does the step for the user, and the lesson continues with the next one.
# It changes the part with the usual commands, so Undo also operates.
extends RefCounted

const Lessons := preload("lessons.gd")

## Gives the number of steps to go on. 0: the lesson finds the next step from the part. l: the panel of the lesson.
static func run(l: Object) -> int:
	var ui: Node3D = l.ui
	if ui.keypad.visible:
		ui.keypad.cancel()
	if not ui.table.visible or ui._table_kind != "files":
		ui.table.visible = false
	match str(l.id):
		"part":
			_free(ui)
			if l._features("pad").is_empty():
				_plate(ui)
			else:
				_hole(ui, "5")
		"holes":
			if l._features("hole").is_empty():
				if not l.did.has("move"):
					l.did["move"] = true
					return 0
				_free(ui)
				_hole(ui, "5.5")
			elif l._features("fillet").is_empty():
				_free(ui)
				_fillet(ui)
			else:
				_free(ui)
				return 1   # The user can change the size later.
		"scan":
			_scan(l)
		"sculpture":
			_sculpture(l)
		"print":
			return _print(l)
	return 0

## Stops the tool and closes the sketch.
static func _free(ui: Node3D) -> void:
	if ui.active != 0:
		ui.exec({"cmd": "sketch.close"}, true)
	ui.part.cancel()
	ui.part.sel.clear()

## All commands are one Undo step. If one of them is not possible, nothing changes.
static func _group(ui: Node3D, name: String, make: Callable) -> void:
	ui.exec({"cmd": "group.begin", "name": name}, true)
	var ok: bool = make.call()
	ui.exec({"cmd": "group.end" if ok else "group.cancel"}, true)

static func _plate(ui: Node3D) -> void:
	_group(ui, "Plate", func() -> bool:
		var s: Dictionary = ui.exec({"cmd": "sketch.begin", "plane": "XY"})
		return s.get("ok", false) and ui.exec({"cmd": "sketch.add", "kind": "rect", "points": [[-20, -20], [20, 20]]}).get("ok", false) \
			and ui.exec({"cmd": "sketch.close"}).get("ok", false) \
			and ui.exec({"cmd": "feature.add", "type": "pad", "sketch": s["sketch"], "length": "10", "op": "new"}).get("ok", false))

## The face that the user sees from the top: {body, n, p}. {}: the solid is not ready.
static func _top(ui: Node3D) -> Dictionary:
	var c: Vector3 = ui.part.bounds().get_center()
	for at: Vector3 in [Vector3.ZERO, Vector3(7, 5, 0)]:   # The second position, if a hole is in the middle
		var from := c + at + Vector3(0, 0, 1000)
		for id: int in ui.part.bodies:
			var h: Dictionary = ui.cad.pick_ray(id, from, Vector3.FORWARD)
			if not h.is_empty():
				return {"body": id, "n": int(h["face"]), "p": h["position"]}
	ui.toast("Wait. The app calculates.", true)
	return {}

static func _hole(ui: Node3D, diameter: String) -> void:
	var f := _top(ui)
	if f.is_empty():
		return
	_group(ui, "Hole", func() -> bool:
		var s: Dictionary = ui.exec({"cmd": "sketch.begin", "body": f["body"], "face": f["n"]})
		if not s.get("ok", false):
			return false
		var to: Transform3D = (ui.view.plane as Transform3D).affine_inverse()
		var p := to * (f["p"] as Vector3)
		return ui.exec({"cmd": "sketch.add", "kind": "point", "points": [[p.x, p.y]]}).get("ok", false) \
			and ui.exec({"cmd": "sketch.close"}).get("ok", false) \
			and ui.exec({"cmd": "feature.add", "type": "hole", "sketch": s["sketch"], "diameter": diameter, "through": true}).get("ok", false))

static func _fillet(ui: Node3D) -> void:
	var b: AABB = ui.part.bounds()
	var at := Vector3(b.get_center().x, b.position.y, b.end.z)   # The middle of an outer edge
	for id: int in ui.part.bodies:
		var h: Dictionary = ui.cad.pick_edge_ray(id, at + Vector3(0, -100, 100), Vector3(0, 1, -1).normalized(), 0.02)
		if int(h.get("edge", 0)) != 0:
			ui.exec({"cmd": "feature.add", "type": "fillet", "body": id, "edges": [int(h["edge"])], "radius": "3"})
			return
	ui.toast("Wait. The app calculates.", true)

static func _scan(l: Object) -> void:
	var s: Object = l.ui.scan
	if not s.active or s.state.get("busy", false) or s.state.is_empty():
		l.ui.toast("Wait. The app calculates.", true)
		return
	match int(l.step):
		1:
			s.action("scan_table")
		3:
			s.action("scan_clean")
		2, 4:
			s.action("scan_delete")
		5, 6:
			s.tool = "scan_sphere"
			s._find_shape("scan_cylinder", Vector3(15, 0, 20))   # See write_scan().
		_:
			s._open_sketch(s._near_end(), s._fit["direction"], s._near_end(), "30", "40")

static func _sculpture(l: Object) -> void:
	var ui: Node3D = l.ui
	var clay: Object = ui.clay
	if ui.active != 0:
		_free(ui)
		return
	if not clay.active:
		if ui.state.get("sculptures", []).is_empty():
			ui.links._sculpt(clay.start)
		else:
			ui.links._sculpt(clay.edit.bind(int(ui.state["sculptures"][0]["id"])))
		return
	if clay.state.get("busy", false) or clay.state.get("empty", true):
		ui.toast("Wait. The app calculates.", true)
		return
	clay.back()   # A stroke or a movement stops.
	if not l.did.has("clay"):
		l.did["clay"] = true
	elif not l.did.has("smooth"):
		l.did["smooth"] = true
	elif not l.did.has("cut"):
		var rod: AABB = ui.part.bounds()
		if int(l.step) < 7:
			var b: AABB = clay.bounds()
			var to := Vector3(rod.get_center().x, rod.get_center().y, rod.end.z) - b.get_center()
			clay.node.call("exec", {"cmd": "place", "transform": Transform3D(Basis.IDENTITY, to)})
			return
		var faces := PackedVector3Array()
		for id: int in ui.part.bodies:
			faces.append_array((ui.part.bodies[id]["mesh"] as Mesh).get_faces())
		clay.node.call("exec", {"cmd": "solid", "faces": faces, "how": "cut", "gap": 0.2})
		l.did["cut"] = true
	else:
		ui.action("clay_done")

static func _print(l: Object) -> int:
	var ui: Node3D = l.ui
	_free(ui)
	if int(l.step) < 3:
		var f := _top(ui)
		if not f.is_empty():
			ui.exec({"cmd": "solid.set", "body": f["body"], "print_face": f["n"]})
		return 0
	if int(l.step) == 3:
		if not ui.supports.on:
			ui.action("supports")
		return 0
	return Lessons.LIST["print"]["steps"]   # The user does not want a file.
