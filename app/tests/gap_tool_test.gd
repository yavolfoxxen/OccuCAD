# SPDX-License-Identifier: LGPL-2.1-or-later
## Calls the functions of "Subtract" with a gap and of "Bolt and nut" directly, with the core. It does not simulate the headset, the hands or the controllers.
## Run: godot --headless --path app -s res://tests/gap_tool_test.gd
extends SceneTree

const PartEditor := preload("res://vr/part_editor.gd")


class Section extends RefCounted:
	var on := false
	var moving := false
	func spans(_o: Vector3, _d: Vector3, _body := 0) -> Array:
		return [[0.0, INF]]
	func hides(_p: Vector3, _body := 0) -> bool:
		return false
	func stop() -> void:
		pass


class View extends RefCounted:
	func mm() -> float:
		return 0.001
	func other_width(_a: float, _b: float) -> bool:
		return false


class Clay extends RefCounted:
	var replaced := {}


class Pad extends RefCounted:
	var visible := false
	var text := ""
	var extra: Array = []
	func add_extra(label: String, done: Callable) -> void:
		extra = [label, done]


## The parts of the interface that the part editor uses. A number pad keeps its question until answer().
class Shell extends Node3D:
	var cad: Node
	var state := {}
	var part := PartEditor.new()
	var model := Node3D.new()
	var section := Section.new()
	var view := View.new()
	var table := {"visible": false}
	var clay := Clay.new()
	var keypad := Pad.new()
	var last_gap := "0"
	var main := {"low": false}
	var _table_kind := ""
	var tables: Array[String] = []
	var _shown := 0
	var pad := {}
	var errors: Array[String] = []
	var said := ""

	func exec(c: Dictionary, quiet: bool = false) -> Dictionary:
		var r: Dictionary = cad.exec(c)
		sync()
		if not r.get("ok", false) and not quiet:
			errors.append(r.get("error", ""))
		return r

	func sync() -> void:
		state = cad.get_state()
		part.load_state(state)

	func toast(t: String, _bad: bool = false) -> void:
		said = t

	func _show_table(kind: String, _place: bool = true) -> void:
		tables.append(kind)

	func remember_gap(e: String) -> void:
		last_gap = e

	func tick(_power: float, _time: float = 0.0) -> void:
		pass

	func _feature(id: int) -> Dictionary:
		for f: Dictionary in state.get("features", []):
			if int(f["id"]) == id:
				return f
		return {}

	func ask(title: String, value: String, done: Callable, _unit: String = "mm", _cancel: Callable = Callable(), _name: bool = false) -> void:
		pad = {"title": title, "value": value, "done": done}
		keypad.text = value
		keypad.extra = []

	func answer(t: String) -> void:
		var done: Callable = pad.get("done", Callable())
		pad = {}
		if done.is_valid():
			done.call(t)


var ui: Shell
var part: PartEditor
var count := 0
var fails := 0


func _initialize() -> void:
	create_timer(60.0).timeout.connect(func() -> void:
		print("FAIL: the test did not complete in 60 seconds")
		quit(1))
	run.call_deferred()


func run() -> void:
	if not ClassDB.can_instantiate("VrCad"):
		print("FAIL: the core library is not loaded")
		quit(1)
		return
	for t: String in ["gap", "keep", "table", "bolt", "bolt_table"]:
		ui = Shell.new()
		ui.cad = ClassDB.instantiate("VrCad")
		ui.add_child(ui.cad)
		ui.add_child(ui.model)
		root.add_child(ui)
		part = ui.part
		part.ui = ui
		part.setup()
		ui.sync()
		await call("t_" + t)
		ui.queue_free()
	print("gap_tool_test: %d checks, %d failures" % [count, fails])
	quit(1 if fails > 0 else 0)


func check(ok: bool, what: String) -> void:
	count += 1
	if not ok:
		fails += 1
		print("FAIL: " + what)


## Waits for the solids.
func ready_() -> void:
	ui.cad.get_state()
	for i in 500:
		await process_frame
		if ui.cad.calculating() == 0:
			break
	await process_frame
	ui.state = ui.cad.get_state()
	part.load_bodies(ui.state["bodies"])
	part.load_state(ui.state)


func last() -> Dictionary:
	return ui.state["features"][-1]


func volume(id: int) -> float:
	return float(ui.cad.exec({"cmd": "measure", "body": id}).get("volume", 0.0))


func box(size: String, z: float) -> int:
	return int(ui.exec({"cmd": "feature.add", "type": "box", "op": "new", "x": size, "y": size, "z": "20", "at": [0, 0, z]})["feature"])


## Starts the tool and selects the two solids.
func start() -> Array[int]:
	var a := box("40", 0)
	var b := box("10", 10)
	await ready_()
	part.action("subtract")
	part._take({"kind": "body", "body": a, "face": 1})
	part._take({"kind": "body", "body": b, "face": 1})
	return [a, b]


func t_gap() -> void:
	var s := await start()
	check(str(ui.pad.get("title", "")).begins_with("Gap around") and ui.pad["value"] == "0", "the tool asks for the gap: %s" % ui.pad)
	ui.answer("0.5")
	await ready_()
	check(ui.errors.is_empty() and last()["type"] == "boolean" and last()["clearance"] == "0.5" and last()["error"] == "", "the cut is complete: %s %s" % [ui.errors, last()])
	check(absf(volume(s[0]) - (32000.0 - 11.0 * 11.0 * 10.5)) < 1e-3, "the volume has the gap: %f" % volume(s[0]))
	check(ui.state["bodies"].size() == 1 and ui.tables == ["feature"] and ui._shown == int(last()["id"]), "the second solid is removed, and the table opens")
	check(ui.last_gap == "0.5", "the app remembers the gap")


func t_keep() -> void:
	ui.last_gap = "0"
	var s := await start()
	check(ui.keypad.extra[0] == "Second solid: removed", "the purple key: %s" % ui.keypad.extra[0])
	ui.keypad.text = "0.3"
	ui.keypad.extra[1].call()
	check(ui.keypad.extra[0] == "Second solid: stays" and ui.pad["value"] == "0.3", "the key keeps the typed gap: %s" % ui.pad)
	ui.answer("0")
	await ready_()
	check(ui.state["bodies"].size() == 2 and not last().has("clearance") and ui.tables.is_empty(), "no gap, the second solid stays: %s" % last())
	check(absf(volume(s[0]) - 31000.0) < 1e-3, "the volume without a gap: %f" % volume(s[0]))


func t_table() -> void:
	var s := await start()
	ui.answer("0.5")
	await ready_()
	var v: RefCounted = load("res://vr/feature_table.gd").new()
	v.ui = ui
	check(v._feature_sizes(last()) == ["clearance"] and v._more_sizes(last()) == ["clearance"], "the size in the table: %s" % str(v._feature_sizes(last())))
	check(v._size_name(last(), "clearance") == "Gap around the second solid", "its name")
	for w: String in PartEditor.WAYS:
		check(ui.exec({"cmd": "feature.edit", "feature": last()["id"], "exit": w}).get("ok", false), "the core knows the direction " + w)
	ui.exec({"cmd": "feature.edit", "feature": last()["id"], "exit": "z", "clearance": "0"})
	await ready_()
	check(absf(volume(s[0]) - 31000.0) < 1e-3, "the space is open to the top: %f" % volume(s[0]))


func t_bolt() -> void:
	part.action("bolt")
	part.data["at"] = [5, 0, 0]
	part._advance()
	check(ui.pad["title"] == PartEditor.BoltTool.TEXTS["diameter"] and ui.keypad.extra[0] == "Head: six sides", "the diameter and the head: %s" % ui.pad)
	ui.keypad.extra[1].call()
	check(ui.keypad.extra[0] == "Head: round", "the key changes the head")
	ui.keypad.extra[1].call()
	for v: String in ["8", "16", "0.2"]:
		ui.answer(v)
	await ready_()
	var f: Array = ui.state["features"]
	check(ui.errors.is_empty() and f.size() == 2 and f[0]["type"] == "bolt" and f[1]["type"] == "nut", "two solids: %s" % str(ui.errors))
	check(f.all(func(q: Dictionary) -> bool: return q["error"] == "" and q["clearance"] == "(0.2) / 2" and q["diameter"] == "8"), "the same sizes: %s" % str(f))
	check(f[1]["at"][0] == "(5) + 2.5 * (8)", "the nut is beside the bolt: %s" % str(f[1]["at"]))
	check(ui.tables == ["feature"] and ui._shown == int(f[0]["id"]), "the table of the bolt opens")
	ui.exec({"cmd": "undo"})
	check(ui.state["features"].is_empty(), "one undo step")


func t_bolt_table() -> void:
	ui.exec({"cmd": "feature.add", "type": "bolt", "op": "new", "diameter": "6", "length": "12", "plane": "YZ", "at": [1, 2, 3], "left": true})
	await ready_()
	var v: RefCounted = load("res://vr/feature_table.gd").new()
	v.ui = ui
	var b := last()
	check(v._feature_sizes(b) == ["length", "diameter"] and v._more_sizes(b) == ["pitch", "width", "height", "clearance"], "the sizes: %s" % str(v._feature_sizes(b)))
	check(float(b["usual"]["width"]) == 10.0 and float(b["usual"]["pitch"]) == 1.0, "the usual sizes: %s" % str(b["usual"]))
	var n := PartEditor.BoltTool.nut_for(b)
	check(n["at"][1] == "(2) + 2.5 * (6)" and n["at"][0] == 1.0 and n["left"] and n["plane"] == "YZ", "the nut in a different plane: %s" % str(n))
	ui.exec(n)
	await ready_()
	check(ui.errors.is_empty() and last()["error"] == "", "the core makes the nut: %s" % str(ui.errors))
