# SPDX-License-Identifier: LGPL-2.1-or-later
## Sends commands directly to the clay, mesh and scan nodes, and reads the log. No scene, no headset.
## Run: godot --headless --path app -s res://tests/mode_log_test.gd
extends SceneTree

const AppLog := preload("res://app_log.gd")
const ModeLog := preload("res://vr/mode_log.gd")
var _bad := 0

func check(ok: bool, what: String) -> void:
	if not ok:
		_bad += 1
		print("FAIL ", what)

func _initialize() -> void:
	var path := "user://mode_log_test_%d.txt" % OS.get_process_id()
	var log_ := AppLog.new()
	log_.open(path)
	var m := ModeLog.new()
	m.log_ = log_
	var nodes := {}
	for type: String in ModeLog.MODES:
		check(ClassDB.class_exists(type), "the library of " + type)
		if ClassDB.class_exists(type):
			nodes[type] = ClassDB.instantiate(type)
			if nodes[type] is Node:
				root.add_child(nodes[type])
			m.watch(nodes[type])
			m.watch(nodes[type])   # The second call has no effect.
			check(nodes[type].is_connected("command_started", m._started), "connected: " + type)
	m.watch(Node3D.new())
	m.mode("clay")
	m.mode("clay")
	var clay: Node = nodes["VrClay"]
	clay.call("exec", {"cmd": "ball", "center": Vector3.ZERO, "radius": 10.0})
	check(log_.stopped_by() == "clay.ball", "the exact last command: " + log_.stopped_by())
	clay.call("exec", {"cmd": "stroke.begin", "tool": "clay"})
	clay.call("exec", {"cmd": "stroke.move", "pose": Transform3D(), "radius": 2.0, "strength": 1.0})
	check(log_.stopped_by() == "clay.stroke.move", "the last command of a stroke: " + log_.stopped_by())
	clay.call("exec", {"cmd": "stroke.end"})
	clay.call("exec", {"cmd": "ball", "center": Vector3.ZERO, "radius": 1.0e7})   # An error of the second thread
	clay.call("exec", {"cmd": "stroke.begin", "tool": "none"})
	clay.call("wait")
	for i in 3:
		await process_frame
	m.mode("mesh")
	nodes["VrMesh"].call("exec", {"cmd": "none"})
	m.mode("")
	nodes["VrCloud"].call("exec", {"cmd": "load", "path": "/storage/Secret/none.ply"})
	for i in 200:
		await process_frame
		if FileAccess.get_file_as_string(path).contains("Command error: scan.load"):
			break
	var t := FileAccess.get_file_as_string(path)
	for line: String in ["Command: clay.mode_start", "Command: clay.ball", "Command: clay.stroke.begin", "Command: clay.stroke.end", "Command error: clay.ball: ", "Command error: clay.stroke.begin: ",
			"Command: clay.mode_end", "Command: mesh.mode_start", "Command: mesh.none", "Command error: mesh.none: ", "Command: mesh.mode_end", "Command: scan.load", "Command error: scan.load: "]:
		check(t.count(line) == 1, "one time in the log: " + line)
	check(not t.contains("stroke.move"), "no line for each move")
	check(not t.contains("Secret"), "no private text")
	if _bad > 0:
		print(t)
	log_.pause(true)
	DirAccess.remove_absolute(path)
	for n: Variant in nodes.values():
		if n is Node:
			n.free()
	print("mode_log_test: ", "OK" if _bad == 0 else "failure")
	quit(0 if _bad == 0 else 1)
