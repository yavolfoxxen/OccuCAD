# SPDX-License-Identifier: LGPL-2.1-or-later
## Tests "All sizes" (size_table.gd). It calls the functions directly, with the core. It does not simulate the headset, the hands or the controllers.
## Run: godot --headless --path app -s res://tests/size_table_test.gd
extends SceneTree

var count := 0
var fails := 0
var v: Node


func check(ok: bool, what: String) -> void:
	count += 1
	if not ok:
		fails += 1
		print("FAIL: ", what)


func _initialize() -> void:
	create_timer(60.0).timeout.connect(func() -> void:
		print("FAIL: the test did not complete in 60 seconds")
		quit(1))
	run.call_deferred()


func size(value: float) -> Dictionary:
	for k: Dictionary in v.sketch.view.data["constraints"]:
		if k["expr"] != "" and absf(float(k["value"]) - value) < 1e-4:
			return k
	return {}


## Pushes the row of this size in the table, and types the value.
func type(value: float, text: String) -> void:
	v._on_table("sketch_size:%d" % int(size(value)["id"]))
	check(v.keypad.visible, "the number pad is open")
	v.keypad.enter(text, true)
	v.keypad.key("ok")


func run() -> void:
	var cad := ClassDB.instantiate("VrCad") as Node
	root.add_child(cad)
	v = load("res://vr/vr_root.tscn").instantiate()
	v.simulated = true   # Do not read the controllers.
	root.add_child(v)
	v.set_process(false)
	v.setup(cad)
	v.exec({"cmd": "sketch.begin", "plane": "XY"})
	v.exec({"cmd": "sketch.add", "kind": "rect", "points": [[10, 5], [60, 35]]})
	v.exec({"cmd": "sketch.add", "kind": "circle", "points": [[20, 20], [23, 20]]})
	v.exec({"cmd": "sketch.complete"})
	await process_frame
	var s: Variant = v.sketch
	s._w = 0.1   # The distance of the eye sets this width.
	s.set_tool("select")
	check("sketch_sizes" in s.suggestions(), "the hand panel offers it")
	v.action("sketch_sizes")
	check(v.table.visible and v.table.rows.size() == 7, "one row for each size: %d" % v.table.rows.size())
	type(50, "500")
	type(30, "3")
	check(not size(50).is_empty() and not size(30).is_empty(), "the sketch does not change before OK")
	check(v.table.rows.any(func(l: Array) -> bool: return l[1]["text"].begins_with("500  (was 50")), "the row shows the new value")
	v._on_table("sizes_ok")
	check(not size(500).is_empty() and not size(3).is_empty() and not v.table.visible, "OK changes the two sizes")
	v.exec({"cmd": "undo"})
	check(not size(50).is_empty() and not size(30).is_empty(), "one Undo")
	# Keep proportions
	v.action("sketch_sizes")
	v._on_table("sizes_scale")
	type(50, "100")
	check(v.table.rows.any(func(l: Array) -> bool: return l[1]["text"].begins_with("60")), "the other lengths show their new value")
	type(30, "70")
	v._on_table("sizes_ok")
	check(not size(100).is_empty() and not size(70).is_empty() and not size(12).is_empty(), "all lengths get the factor, and the second value replaces it")
	# Values that are not possible: nothing changes.
	v.action("sketch_sizes")
	v._on_table("sizes_scale")
	type(100, "90")
	type(70, "-5")
	v._on_table("sizes_ok")
	check(v.table.visible and not size(100).is_empty() and not size(70).is_empty(), "the sketch stays as it was")
	# At once, and a size with a name
	v.action("sketch_sizes")
	v._on_table("sizes_each")
	type(12, "9")
	check(not size(9).is_empty(), "the size changes immediately")
	v._on_table("sizes_each")
	v.exec({"cmd": "var.set", "name": "wide", "expr": "100"})
	v.exec({"cmd": "sketch.set_value", "constraint": size(100)["id"], "expr": "wide"})
	v.action("sketch_sizes")
	type(100, "120")
	v._on_table("sizes_ok")
	check(size(120).get("expr", "") == "wide", "a size with a name changes its variable")
	# The pointer on a row
	v.action("sketch_sizes")
	v.table.hover = v.table.items.find(v.table.items.filter(func(i: Dictionary) -> bool: return str(i.get("id", "")).begins_with("sketch_size:"))[0])
	s.sizes.update()
	check(s.view.fresh.size() == 1, "the size below the pointer is bright")
	v.table.hover = -1
	s.sizes.update()
	check(s.view.fresh.is_empty(), "and then not")
	v.spoken.voice_command("all sizes", v.spoken._phrases().get("all sizes", ""), "", "")
	check(v.table.visible and v._table_kind == "sizes", "the spoken words")
	print("%d checks, %d failures" % [count, fails])
	quit(1 if fails else 0)
