# SPDX-License-Identifier: LGPL-2.1-or-later
## The display of large clay gets a limited number of triangles, and the clay stays as it is. This test calls the functions and has no hands.
## Run: godot --headless --path app -s sculpt/test/clay_display_test.gd
extends SceneTree

const Display := preload("res://sculpt/clay_display.gd")
const AppLog := preload("res://app_log.gd")

var fails := 0

func check(ok: bool, text: String) -> void:
	if not ok:
		fails += 1
		printerr("FAIL ", text)

func _initialize() -> void:
	run.call_deferred()

func clay(step: float) -> Node3D:
	var n: Node3D = ClassDB.instantiate("VrClay")
	root.add_child(n)
	n.call("exec", {"cmd": "clear", "step": step})
	n.call("exec", {"cmd": "ball", "radius": 50.0})
	n.call("wait")
	return n

## The display gets the areas in many frames.
func settle(nodes: Array, eye: Vector3, forward: Vector3, most: int) -> int:
	var all := 0
	for i in 200:
		all = 0
		for n: Node3D in nodes:
			all += int(n.call("look", eye, forward, most))
			n.call("wait")
	return all

func run() -> void:
	var path := OS.get_cache_dir().path_join("clay_display_test_%d.txt" % OS.get_process_id())
	var log_ := AppLog.new()
	log_.open(path)
	var a := clay(0.4)
	var b := clay(0.8)
	b.position = Vector3(120, 0, 0)
	var eye := Vector3(60, 0, 400)
	var full := int(a.call("get_state")["triangles"]) + int(b.call("get_state")["triangles"])
	check(full > 600000, "large clay: %d" % full)
	check(settle([a], Vector3(60, 0, 200), Vector3(0, 0, -1), 10000000) == int(a.call("get_state")["triangles"]), "a large limit shows all triangles")
	settle([a, b], eye, Vector3(0, 0, -1), 100000)
	var d := Display.new()
	for i in 60:
		d._select([a, b], eye, Vector3(0, 0, -1))
		a.call("wait")
		b.call("wait")
	d.step([a, b], eye, Vector3(0, 0, -1), true, 0.2)
	check(d.shown <= Display.MOST and d.shown > Display.MOST / 6, "the limit for two sculptures: %d" % d.shown)
	check(int(a.call("get_state")["triangles"]) + int(b.call("get_state")["triangles"]) == full, "the clay does not change")
	var r := {}
	a.connect("finished", func(c: String, q: Dictionary) -> void: r[c] = q)
	a.call("exec", {"cmd": "inside", "most": 20000})
	a.call("exec", {"cmd": "write", "path": path + ".ply"})
	a.call("wait")
	check((r["inside"]["mesh"][Mesh.ARRAY_INDEX] as PackedInt32Array).size() <= 60000, "the cut view has a limit")
	check(int(r["write"]["triangles"]) > 500000, "a file gets all triangles")
	# A good rate changes nothing. A slow picture decreases the limit, but not below the lowest limit.
	for i in 300:
		check(not d.step([a, b], eye, Vector3(0, 0, -1), true, 1.0 / 72.0), "72 frames per second")
	check(d.most == Display.MOST, "the limit stays")
	check(not d.step([a, b], eye, Vector3(0, 0, -1), true, 5.0), "a pause of the app")
	var told := 0
	for i in 250:
		told += int(d.step([a, b], eye, Vector3(0, 0, -1), true, 0.1))
		a.call("wait")
		b.call("wait")
	check(told > 1 and d.most == Display.LEAST and d.shown < Display.LEAST * 1.1, "a slow picture: %d, %d, %d" % [told, d.most, d.shown])
	# A stroke at a new place: the user sees the clay immediately.
	var c := clay(0.5)
	settle([c], eye, Vector3(0, 0, -1), 1000000)
	var was := int(c.call("look", eye, Vector3(0, 0, -1), 1000000))
	c.call("exec", {"cmd": "stroke.begin", "tool": "clay"})
	for i in 5:
		c.call("exec", {"cmd": "stroke.move", "pose": Transform3D(Basis(), Vector3(0, 0, 80 + i * 10)), "radius": 8.0})
	c.call("exec", {"cmd": "stroke.end"})
	c.call("wait")
	check(int(c.call("look", eye, Vector3(0, 0, -1), 1000000)) > was, "new clay")
	c.call("exec", {"cmd": "clear", "step": 1.0})
	c.call("wait")
	check(int(c.call("look", eye, Vector3(0, 0, -1), 1000000)) == 0, "no clay")
	c.queue_free()
	a.visible = false
	b.visible = false
	d.step([a, b], eye, Vector3(0, 0, -1), true, 0.2)
	check(d.shown == 0, "hidden clay")
	check(int(b.call("look", Vector3(NAN, 0, 0), Vector3(0, 0, -1), 5)) == 0, "an incorrect position")
	var t := FileAccess.get_file_as_string(path)
	check(t.contains("triangles with a step of 0.40 mm") and t.contains("New limit: %d" % Display.LEAST), "the log has the sizes")
	log_.pause(true)
	DirAccess.remove_absolute(path)
	DirAccess.remove_absolute(path + ".ply")
	a.queue_free()
	b.queue_free()
	print("clay_display_test: ", "OK" if fails == 0 else "%d failures" % fails)
	quit(0 if fails == 0 else 1)
