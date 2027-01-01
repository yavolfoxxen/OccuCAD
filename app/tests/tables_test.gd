# SPDX-License-Identifier: LGPL-2.1-or-later
## Tests the tables of the interface: each table opens, each button has one owner, and the buttons of a mesh operate.
## It calls the functions directly, with the core. It does not simulate the headset, the hands or the controllers.
## Run: godot --headless --path app -s res://tests/tables_test.gd
extends SceneTree

var count := 0
var fails := 0


func check(ok: bool, what: String) -> void:
	count += 1
	if not ok:
		fails += 1
		print("FAIL: ", what)


func _initialize() -> void:
	run.call_deferred()


func run() -> void:
	var cad := ClassDB.instantiate("VrCad") as Node
	root.add_child(cad)
	var v: Node = load("res://vr/vr_root.tscn").instantiate()
	v.simulated = true   # Do not read the controllers.
	root.add_child(v)
	v.set_process(false)
	v.setup(cad)
	v.controllers.update(false, 5.0)   # This computer has no controller.
	check(v.controllers.text.begins_with("OccuCAD does not find the controllers"), "the text without a controller: " + v.controllers.text)
	v.controllers.update(true, 0.1)
	check(v.controllers.text == "", "no text with a controller")
	var owner_of := {}
	for o: Object in v._owners:
		for b: String in o.BUTTONS:
			check(not owner_of.has(b), "the button %s has two owners" % b)
			owner_of[b] = o
	v.mesh.start(v.MeshEditor.SHAPES.values()[0], 20.0)
	v.mesh.finish()
	var id := int(v.state["features"][-1]["id"])
	check(v._feature(id).get("type") == "mesh", "a mesh")
	v._shown = id
	v.part_files._shown_file = "test.xyz"
	v.message("Title", "Text", [["OK", func() -> void: pass]])
	for k: String in v._tables:
		v._show_table(k)
		check(v.table.visible and v._table_kind == k and v.table.title != "", "the table %s opens" % k)
	v._shown = id
	v._show_table("feature")
	v._on_table("mesh_level")
	check(int(v._feature(id).get("smooth", 0)) == 1, "the button for the smooth level: %s" % [v._feature(id)])
	v._shown = 9999
	v._show_table("feature")
	check(v._table_kind == "history", "a feature that does not exist gives the history")
	print("tables_test: %d checks, %d failures" % [count, fails])
	quit(1 if fails > 0 else 0)
