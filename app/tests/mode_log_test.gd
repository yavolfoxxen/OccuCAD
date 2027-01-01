# SPDX-License-Identifier: LGPL-2.1-or-later
## The log has the commands of the clay, the mesh and the scans, and the start of a mode. This test sends commands and has no hands.
## Run: godot --headless --path app -s res://tests/mode_log_test.gd
extends SceneTree

const AppLog := preload("res://app_log.gd")
const ModeLog := preload("res://mode_log.gd")

class Mode extends RefCounted:
	var active := false

var fails := 0

func check(ok: bool, text: String) -> void:
	if not ok:
		fails += 1
		printerr("FAIL ", text)

func _initialize() -> void:
	run.call_deferred()

func run() -> void:
	var path := OS.get_cache_dir().path_join("mode_log_test_%d.txt" % OS.get_process_id())
	var log_ := AppLog.new()
	log_.open(path)
	var clay: Node3D = ClassDB.instantiate("VrClay")
	root.add_child(clay)
	AppLog.watch(clay, "clay")
	clay.call("exec", {"cmd": "clear", "step": 1.0})
	clay.call("exec", {"cmd": "ball", "radius": 20.0})
	check(AppLog.stopped_by() == "clay.ball", "the mark has the last command of the clay")
	clay.call("exec", {"cmd": "stroke.begin", "tool": "clay"})
	clay.call("exec", {"cmd": "stroke.move", "pose": Transform3D(Basis.IDENTITY, Vector3(0, 0, 20)), "radius": 5.0, "strength": 0.05})
	clay.call("exec", {"cmd": "stroke.end"})
	clay.call("exec", {"cmd": "undo"})
	clay.call("exec", {"cmd": "undo"})
	var ms := []
	clay.connect("finished", func(c: String, r: Dictionary) -> void:
		if c == "ball":
			ms.append(r.get("ms", -1)))
	clay.call("wait")
	check(ms.size() == 1 and ms[0] >= 0, "the result of a command has its time")
	var mesh: Object = ClassDB.instantiate("VrMesh")
	AppLog.watch(mesh, "mesh")
	mesh.call("exec", {"cmd": "shape", "shape": "box"})
	mesh.call("exec", {"cmd": "pick"})
	check(AppLog.stopped_by() == "mesh.shape", "the pointer does not change the mark")
	mesh.call("exec", {"cmd": "none"})
	var scan: Node = ClassDB.instantiate("VrCloud")
	root.add_child(scan)
	AppLog.watch(scan, "scan")
	scan.call("exec", {"cmd": "load", "path": "/storage/Secret/Secret scan.las"})
	for i in 200:
		if not scan.call("get_state")["busy"]:
			break
		OS.delay_msec(10)
		await process_frame
	await process_frame
	await process_frame
	var mode := Mode.new()
	var modes := ModeLog.new()
	modes.update({"clay": mode}, log_.note)
	mode.active = true
	OS.delay_msec(120)   # A stop of the picture at the start
	modes.update({"clay": mode}, log_.note)
	OS.delay_msec(5)
	modes.update({"clay": mode}, log_.note)
	mode.active = false
	modes.update({"clay": mode}, log_.note)
	var t := FileAccess.get_file_as_string(path)
	for w: String in ["Command: clay.clear", "Command: clay.ball", "Command: clay.stroke.begin", "Command error: clay.undo: ", "Command: mesh.shape", "Command error: mesh.none: ", "Command: scan.load", "Command error: scan.load: ", "Mode clay: start", "Mode clay: end"]:
		check(t.count(w) == 1, "the log has one line with \"%s\"" % w)
	for w: String in ["stroke.move", "mesh.pick", "Secret"]:
		check(not t.contains(w), "the log does not have \"%s\"" % w)
	var stop := int(t.get_slice("longest frame ", 1).get_slice(" ", 0))
	check(stop >= 120 and stop < 1000, "the log has the longest stop at the start of a mode")
	if fails > 0:
		print(t)
	log_.pause(true)
	DirAccess.remove_absolute(path)
	clay.queue_free()
	scan.queue_free()
	print("mode_log_test: ", "OK" if fails == 0 else "%d failures" % fails)
	quit(0 if fails == 0 else 1)
