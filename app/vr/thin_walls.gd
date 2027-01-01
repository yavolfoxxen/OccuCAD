# SPDX-License-Identifier: LGPL-2.1-or-later
# "Find thin walls": shows the walls that are too thin for a 3D printer, on solids, meshes and sculptures.
# The core calculates on its own thread. The part does not change.
extends RefCounted

const U := preload("util.gd")
const Weight := preload("weight.gd")
const ViewCube := preload("view_cube.gd")
const RED := Color(1.0, 0.12, 0.12, 0.85)

const BUTTONS := ["thin_go", "thin_limit", "thin_stop", "thin_again", "thin_end"]

var ui: Node3D
var on := false
var limit := "0.8"               # The smallest permitted wall: a number or an expression. 0.8 mm is two lines of a nozzle with 0.4 mm.
var only: Array = []             # The solids to examine. Empty: all visible solids and sculptures.
var chosen := -1                 # The object that the user selected in the list
var state := {}                  # The last answer of "thin.state"
var stopped := false
var _key: Array = []
var _turn := 0                   # A new start makes the answers of an old one invalid.
var _writing := false
var _files: Array = []           # The triangles of the sculptures, for the core
var _wait := 0.0
var _mesh := ArrayMesh.new()
var _node := MeshInstance3D.new()
var _mark := MeshInstance3D.new()

func setup() -> void:
	_node.mesh = _mesh
	_node.material_override = U.flat_material(false, 1)   # An object hides the thin walls behind it. The mark is always visible.
	_mark.mesh = Weight.mark_mesh(Color(1.0, 0.3, 0.3))
	_mark.material_override = U.flat_material(true, 3)
	for n: Node3D in [_node, _mark]:
		n.visible = false
		ui.model.add_child(n)

## A visible sculpture can replace a solid. Then only the sculpture is a part of the print.
func solids() -> Array:
	var all: Array = ui.part.bodies.keys().filter(func(id: int) -> bool: return ui.part.bodies[id]["solid"])
	var some := all.filter(func(id: int) -> bool: return id in only)
	return some if not some.is_empty() else all.filter(func(id: int) -> bool: return not ui.clay.replaced.has(id))

func clays() -> Array:
	return [] if ui.part.bodies.keys().any(func(id: int) -> bool: return id in only and ui.part.bodies[id]["solid"]) else ui.clay.listed()

## bodies: the selected solids. Empty: all visible solids and sculptures.
func start(bodies: Array) -> void:
	only = bodies
	on = true
	_key = []
	update()

func stop() -> void:
	stopped = true
	if _writing:
		_turn += 1
		_writing = false
		state["running"] = false
		_remove_files()
		_show()
	ui.cad.exec({"cmd": "thin.stop"})

func again() -> void:
	_key = []

func end() -> void:
	on = false
	only = []
	chosen = -1
	_key = []
	_turn += 1
	_writing = false
	state = {}
	ui.cad.exec({"cmd": "thin.stop", "clear": true})
	_remove_files()
	_mesh.clear_surfaces()
	_node.visible = false
	_mark.visible = false

func objects() -> Array:
	return state.get("objects", [])

func running() -> bool:
	return state.get("running", false)

func limit_mm() -> float:
	return float(ui.cad.exec({"cmd": "eval", "expr": limit}).get("value", 0.0))

func name_of(o: Dictionary) -> String:
	return ui.part.solid_name(int(o["id"])) if o["solid"] else str(ui.clay._data(int(o["id"])).get("name", "Sculpture"))

func result(o: Dictionary) -> String:
	match o["kind"]:
		"thin", "good":
			return "%s %s" % ["Too thin:" if o["kind"] == "thin" else "Smallest wall:", U.length(float(o["wall"]), 2)]
		"none":
			return "No thin wall"   # It has no two faces that are opposite to each other.
	return "No result"

func text() -> String:
	if solids().is_empty() and clays().is_empty():
		return "A visible solid or sculpture is necessary."
	if running():
		return "The app examines the walls: %d %%." % int(100.0 * float(state.get("progress", 0.0)))
	var bad := objects().filter(func(o: Dictionary) -> bool: return o["kind"] == "thin").size()
	var t := "Stopped after %d %%." % int(100.0 * float(state.get("progress", 0.0))) if stopped else ""
	if bad > 0:
		return (t + " Red: the wall is thinner than %s. Push a row to go to the thinnest place." % U.length(limit_mm())).strip_edges()
	return t if stopped else "The app could not examine the walls." if objects().is_empty() else "No wall is thinner than %s." % U.length(limit_mm())

## Call in each frame. A change of the solids or of the sculptures starts the calculation again.
func update() -> void:
	if not on:
		return
	var here: bool = ui.active == 0 and ui._mode() == null
	_node.visible = here and int(ui.state.get("show_before", 0)) == 0 and not ui.clay.viewing and not ui.section.active()
	_mark.visible = _node.visible and chosen >= 0 and chosen < objects().size()
	if not here or int(ui.state.get("show_before", 0)) != 0:
		return
	var key: Array = [limit_mm()]
	for id: int in solids():
		key.append_array([id, ui.part.bodies[id]["mesh"]])
	for s: Dictionary in clays():
		key.append_array([-int(s["id"]), int(s["stamp"])])
	if key != _key:
		_key = key
		_begin()
		return
	if running() and not _writing:
		_wait -= ui.get_process_delta_time()
		if _wait <= 0.0:   # The list changes some times in each second, not in each frame.
			_wait = 0.2
			var was := [objects().size(), int(100.0 * float(state.get("progress", 0.0))), running()]
			state = ui.cad.exec({"cmd": "thin.state"})
			if not running():
				_remove_files()
			if was != [objects().size(), int(100.0 * float(state.get("progress", 0.0))), running()]:
				_show()
	if _mark.visible:
		Weight.pose(_mark, U.v3(objects()[chosen]["at"]), ui.eye(), 0.008)

func _begin() -> void:
	_turn += 1
	var turn := _turn
	_mesh.clear_surfaces()
	_mark.visible = false
	chosen = -1
	stopped = false
	_wait = 0.0
	state = {}
	_remove_files()
	ui.cad.exec({"cmd": "thin.stop", "clear": true})
	var bodies := solids()
	var l := clays()
	if bodies.is_empty() and l.is_empty():
		_show()
		return
	state = {"running": true, "progress": 0.0, "objects": []}
	_writing = not l.is_empty()
	_show()
	var given: Array = []
	for s: Dictionary in l:   # The thread of each sculpture writes its triangles to a file.
		var n: Node = ui.clay.views[int(s["id"])]["node"]
		var path := OS.get_cache_dir().path_join("occucad_thin_%d_%d.ply" % [turn, int(s["id"])])
		n.call("exec", {"cmd": "write", "path": path})
		var w: Dictionary = await ui.clay._result(n, "write")
		if turn != _turn:
			DirAccess.remove_absolute(path)
			return
		_files.append(path)
		given.append({"id": int(s["id"]), "path": path})   # An empty sculpture has no file. The core then gives "unknown".
		if not w.get("ok", false):
			ui.toast(str(w.get("error", "")), true)
	_writing = false
	var r: Dictionary = ui.cad.exec({"cmd": "thin.start", "bodies": bodies, "files": given, "limit": limit})
	if not r.get("ok", false):
		state = {}
		ui.toast(str(r.get("error", "")), true)
		_show()

func _remove_files() -> void:
	for p: String in _files:
		DirAccess.remove_absolute(p)
	_files.clear()

## Moves the view to the smallest wall of an object. The face at this place points to the user.
func choose(i: int) -> void:
	if i < 0 or i >= objects().size():
		return
	chosen = i
	var at := U.v3(objects()[i]["at"])
	ui.view.finish()
	var back: Vector3 = ui.head.basis.z   # From the place in front of the user to the user
	ui.view.fit(at, clampf(float(objects()[i]["wall"]) * 25.0, 20.0, 200.0), ui.head, ViewCube.turn_for(U.v3(objects()[i]["n"]), Vector3(back.x, 0, back.z)))
	_show()

func _show() -> void:
	var r := U.Ribbons.new()
	for i in objects().size():
		if objects()[i]["kind"] == "thin":
			var t: PackedVector3Array = ui.cad.thin_triangles(i)
			r.v.append_array(t)
			r._fill(t.size(), RED)
	r.commit(_mesh)
	if ui.table.visible and ui._table_kind == "thin":
		ui._show_table("thin", false)

## The table with the results: [title, rows, the buttons at the bottom]
func thin_rows() -> Array:
	var rows: Array = []
	var foot: Array = []
	var title := ""
	title = "Find thin walls"
	for l: String in ui.hand_panel._wrap(text(), 730.0, 28):
		rows.append([{"text": l, "w": 1.0, "col": U.C_ACCENT}])
	for i in objects().size():
		var o: Dictionary = objects()[i]
		var found: bool = o["kind"] in ["thin", "good"]
		rows.append([{"id": "thin_go:%d" % i if found else "", "text": name_of(o), "w": 0.5, "bg": U.C_ON if chosen == i else U.C_KEY, "off": not found},
			{"text": result(o), "w": 0.5, "col": U.C_BAD if o["kind"] == "thin" else U.C_TEXT}])
	foot = [{"id": "thin_limit", "text": "Smallest wall: %s" % U.length(limit_mm()), "w": 0.45, "align": 1},
		{"id": "thin_stop", "text": "Stop", "w": 0.2, "align": 1} if running() else {"id": "thin_again", "text": "Again", "w": 0.2, "align": 1}, {"id": "thin_end", "text": "Complete", "w": 0.24, "align": 1, "bg": Color("20734a")}]
	return [title, rows, foot]

## The buttons of this table. k: the first part of the id, a: the rest
func press(k: String, a: String) -> void:
	match k:
		"thin_go":
			choose(int(a))
		"thin_limit":
			ui.ask("Smallest permitted wall", U.pad_value(limit, "mm"), func(e: String) -> void:
				var v: Dictionary = ui.cad.exec({"cmd": "eval", "expr": e})
				if not v.get("ok", false) or float(v["value"]) < 0.01 or float(v["value"]) > 100.0:
					ui.toast("Type a thickness from %s to %s." % [U.length(0.01), U.length(100.0)], true)
					return
				limit = e)
		"thin_stop":
			stop()
		"thin_again":
			again()
		"thin_end":
			end()
			ui.table.visible = false
