# SPDX-License-Identifier: LGPL-2.1-or-later
## Very large clay: its display, its file data, and a file for other programs. This test calls the functions and has no hands.
## Run: godot --headless --path app -s sculpt/test/clay_large_test.gd [-- large]   With "large", the clay has more than 25 million triangles.
extends SceneTree

var fails := 0
var results := {}

func check(ok: bool, text: String) -> void:
	if not ok:
		fails += 1
		printerr("FAIL ", text)

func make() -> Node3D:
	var n: Node3D = ClassDB.instantiate("VrClay")
	root.add_child(n)
	n.connect("finished", func(c: String, r: Dictionary) -> void: results[c] = r)
	return n

func exec(n: Node3D, c: Dictionary) -> Dictionary:
	var at := Time.get_ticks_msec()
	n.call("exec", c)
	n.call("wait")
	if OS.get_cmdline_user_args().has("large"):
		print("%s: %d ms, app memory %d MB" % [c["cmd"], Time.get_ticks_msec() - at, int(FileAccess.open("/proc/self/statm", FileAccess.READ).get_line().split(" ")[1]) / 256])
	return results.get(c["cmd"], {})

func _initialize() -> void:
	run.call_deferred()

func run() -> void:
	var path := OS.get_cache_dir().path_join("clay_large_test_%d" % OS.get_process_id())
	var a := make()
	var large := OS.get_cmdline_user_args().has("large")
	exec(a, {"cmd": "clear", "step": 0.62})
	for i in (8 if large else 2):
		exec(a, {"cmd": "ball", "center": Vector3((i & 1) * 380, (i >> 1 & 1) * 380, (i >> 2) * 380), "radius": 245.0 if large else 200.0})
	var full := int(a.call("get_state")["triangles"])
	check(full > (25000000 if large else 4500000), "the size of the clay: %d" % full)
	# The display: the headset draws less than the limit, from each position.
	for eye: Vector3 in [Vector3(0, 0, 900), Vector3(0, 0, 260), Vector3(190, 0, 100), Vector3(0, 0, 5000)]:
		var seen := 0
		for i in 60:
			seen = int(a.call("look", eye, Vector3(0, 0, -1), 250000))
			a.call("wait")
		check(seen > 20000 and seen < 300000, "triangles in the view from %s: %d" % [eye, seen])
	# The file data, two times. The second time, only the changed parts are new.
	for turn in 2:
		var d := exec(a, {"cmd": "data", "path": path})
		check(d.get("ok", false) and d["format"] == 3 and not d.has("data"), "the file data: %s" % d.get("error", ""))
		exec(a, {"cmd": "stroke.begin", "tool": "clay"})
		for i in 4:
			exec(a, {"cmd": "stroke.move", "pose": Transform3D(Basis(), Vector3(-245 if large else -200, i * 8, 0)), "radius": 30.0})
		check(exec(a, {"cmd": "stroke.end"}).get("ok", false), "a stroke")
	check(exec(a, {"cmd": "undo"}).get("ok", false), "undo")
	var was := int(a.call("get_state")["triangles"])
	var b := make()
	check(exec(b, {"cmd": "load", "path": path, "remove": true}).get("ok", false) and not FileAccess.file_exists(path), "load")
	check(absf(float(b.call("get_state")["triangles"]) / was - 1.0) < 0.001, "the same clay")
	b.queue_free()
	# A file for other programs has a limit.
	var w := exec(a, {"cmd": "write", "path": path + ".ply"})
	check(w.get("ok", false) and int(w["triangles"]) <= 4000000 and w.has("step"), "a file with fewer triangles")
	check(exec(a, {"cmd": "write", "path": path + ".ply", "most": 4000}).get("triangles", 9999) <= 4000, "a solid from the clay")
	DirAccess.remove_absolute(path + ".ply")
	check(exec(a, {"cmd": "resolution", "step": 1.24}).get("ok", false), "less fine clay")
	var i := exec(a, {"cmd": "inside", "most": 20000})
	check(i.get("ok", false), "the cut view")
	check(not exec(a, {"cmd": "load", "data": "////////////"}).get("ok", true), "damaged data")
	a.queue_free()
	print("clay_large_test: ", "OK" if fails == 0 else "%d failures" % fails)
	quit(0 if fails == 0 else 1)
