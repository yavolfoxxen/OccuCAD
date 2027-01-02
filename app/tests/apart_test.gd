# SPDX-License-Identifier: LGPL-2.1-or-later
## "Apart": the directions of the solids. This test sends commands and has no hands.
## Run: godot --headless --path app -s tests/apart_test.gd
extends SceneTree

const Ways := preload("res://vr/apart_ways.gd")
const Apart := preload("res://vr/apart_editor.gd")
var fails := 0
var count := 0
var cad: Node

func check(ok: bool, text: String) -> void:
	count += 1
	if not ok:
		fails += 1
		printerr("FAIL ", text)

func _initialize() -> void:
	run.call_deferred()

func add(c: Dictionary) -> int:
	var r: Dictionary = cad.exec({"cmd": "feature.add"}.merged(c))
	check(r.get("ok", false), str(r))
	return int(r.get("feature", 0))

func ready() -> Dictionary:
	await process_frame
	var end := Time.get_ticks_msec() + 60000   # A PC with much work needs more time.
	while Time.get_ticks_msec() < end:
		await process_frame
		if cad.calculating() == 0.0:
			break
		OS.delay_msec(5)
	var out := {}
	for b: Variant in cad.get_state()["bodies"]:
		out[int(b)] = cad.body_mesh(int(b))
	return out

func run() -> void:
	cad = ClassDB.instantiate("VrCad")
	root.add_child(cad)
	# A plate and a lid have the same hole. A pin with a head goes through the two. One more solid touches nothing.
	var plate := add({"type": "box", "x": "60", "y": "40", "z": "10", "op": "new"})
	add({"type": "cylinder", "radius": "2.2", "height": "10", "op": "cut", "body": plate})
	var lid := add({"type": "box", "x": "50", "y": "30", "z": "4", "op": "new", "at": [0, 0, 10.2]})
	add({"type": "cylinder", "radius": "2.2", "height": "4", "op": "cut", "body": lid, "at": [0, 0, 10.2]})
	var pin := add({"type": "cylinder", "radius": "2", "height": "14", "op": "new", "at": [0, 0, 0.2]})
	add({"type": "cylinder", "radius": "4", "height": "3", "op": "add", "body": pin, "at": [0, 0, 14.2]})
	var away := add({"type": "box", "x": "10", "y": "10", "z": "10", "op": "new", "at": [100, 0, 0]})
	var m: Dictionary = await ready()
	check(m.size() == 4 and absf(m[pin].get_aabb().size.z - 17.0) < 0.01, "4 solids: %s" % [m.keys()])
	var w := Ways.new()
	w.start(cad, m, [])
	var t := Time.get_ticks_usec()
	while not w.read(cad, 4.0):
		pass
	print("faces read in %.1f ms" % ((Time.get_ticks_usec() - t) / 1000.0))
	var round_: Array = w.faces[plate].filter(func(f: Dictionary) -> bool: return f.has("hole"))
	check(round_.size() == 1 and round_[0]["hole"], "the hole of the plate: %s" % [w.faces[plate]])
	check(w.faces[pin].any(func(f: Dictionary) -> bool: return f.has("hole") and not f["hole"]), "the pin is not a hole")
	check(w.faces[away].is_empty(), "no faces of a solid that touches nothing")
	var all := w.ways()
	check(all[plate]["way"] == Vector3.ZERO and all[plate]["from"] == 0, "the largest solid stays")
	check(all[lid]["from"] == plate and all[lid]["way"].normalized().is_equal_approx(Vector3.BACK), "the lid goes up: %s" % all[lid])
	check(all[pin]["from"] != 0 and all[pin]["way"].normalized().is_equal_approx(Vector3.BACK), "the pin goes out on the side of its head: %s" % all[pin])
	check(all[away]["from"] == 0 and all[away]["way"].normalized().x > 0.9, "the other solid goes away from the middle: %s" % all[away])
	var p := Ways.places(all, 1.0)
	var boxes := {}
	for b: int in p:
		boxes[b] = w.boxes[b]
		boxes[b].position += p[b]
	for a: int in boxes:
		for b: int in boxes:
			check(a >= b or not boxes[a].intersects(boxes[b]), "%d and %d are apart" % [a, b])
	check(Ways.places(all, 0.0).values().all(func(v: Vector3) -> bool: return v == Vector3.ZERO), "0 is the normal position")
	# The axis of a joint comes before the contacts.
	w.joints = [{"body": lid, "to": plate, "dir": [1, 0, 0], "gone": false}]
	check(absf(w.ways()[lid]["way"].normalized().x) > 0.99, "the joint gives the direction: %s" % w.ways()[lid])
	# A solid in a case, and a lid that does not touch it: the lid goes farther.
	cad.exec({"cmd": "new"})
	var case := add({"type": "box", "x": "60", "y": "40", "z": "30", "op": "new"})
	add({"type": "box", "x": "50", "y": "30", "z": "26", "op": "cut", "body": case, "at": [0, 0, 4]})
	lid = add({"type": "box", "x": "60", "y": "40", "z": "4", "op": "new", "at": [0, 0, 30]})
	var inside := add({"type": "box", "x": "20", "y": "20", "z": "8", "op": "new", "at": [0, 0, 4]})
	m = await ready()
	w.start(cad, m, [])
	while not w.read(cad, 50.0):
		pass
	all = w.ways()
	check(all[inside]["way"].z >= 26.0 and 30.0 + all[lid]["way"].z > 12.0 + all[inside]["way"].z, "the lid is above the solid of the case: %s" % all)
	# 50 solids in a row
	cad.exec({"cmd": "new"})
	for i in 50:
		add({"type": "box", "x": "20", "y": "20", "z": "4", "op": "new", "at": [0, 0, i * 4]})
	m = await ready()
	t = Time.get_ticks_usec()
	w.start(cad, m, [])
	while not w.read(cad, 50.0):
		pass
	var t2 := Time.get_ticks_usec()
	all = w.ways()
	var t3 := Time.get_ticks_usec()
	p = Ways.places(all, 1.0)
	print("50 solids: faces %.1f ms, ways %.1f ms, places %.2f ms" % [(t2 - t) / 1000.0, (t3 - t2) / 1000.0, (Time.get_ticks_usec() - t3) / 1000.0])
	check(all.size() == 50, "50 solids")
	check(Apart.pulled(Vector3(0, 0, 10), Vector3(3, 0, 5), 0.5, false) == Vector3(6, 0, 20), "a pull changes the direction")
	check(Apart.pulled(Vector3(0, 0, 10), Vector3(3, 0, 5), 0.5, true) == Vector3(0, 0, 20), "A keeps the direction")
	print("apart_test: %d checks, %d failures" % [count, fails])
	quit(1 if fails else 0)
