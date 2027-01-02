# SPDX-License-Identifier: LGPL-2.1-or-later
# "Examine fit": shows where solids overlap, and where the gap between them is smaller than the user permits.
# The core calculates on its own thread. The part does not change.
extends RefCounted

const U := preload("util.gd")
const Weight := preload("weight.gd")
const RED := Color(1.0, 0.12, 0.12, 0.8)
const ORANGE := Color(1.0, 0.65, 0.1, 0.75)

const BUTTONS := ["fit_pair", "fit_space", "fit_gap", "fit_stop", "fit_again", "fit_end"]

var ui: Node3D
var on := false
var gap := "0"                   # The smallest permitted gap: a number or an expression in millimetres. 0: only the overlaps.
var only: Array = []             # The solids to examine. Empty: all visible solids.
var chosen := -1                 # The pair that the user selected in the list. -1: all pairs.
var state := {}                  # The last answer of "fit.state"
var stopped := false
var _key: Array = []
var _wait := 0.0
var _mesh := ArrayMesh.new()
var _node := MeshInstance3D.new()
var _mark := MeshInstance3D.new()

func setup() -> void:
	_node.mesh = _mesh
	_node.material_override = U.flat_material(true, 2)   # Visible through the solids: an overlap is in them.
	_mark.mesh = Weight.mark_mesh(Color(1.0, 0.3, 0.3))
	_mark.material_override = U.flat_material(true, 3)
	for n: Node3D in [_node, _mark]:
		n.visible = false
		ui.model.add_child(n)

func solids() -> Array:
	var all: Array = ui.part.bodies.keys().filter(func(id: int) -> bool: return ui.part.bodies[id]["solid"] and not ui.part.is_hidden(id) and not ui.part.look(id).get("frame", false))
	var some := all.filter(func(id: int) -> bool: return id in only)
	return some if some.size() > 1 else all

## bodies: the selected solids. With less than two, the check uses all visible solids.
func start(bodies: Array) -> void:
	only = bodies if bodies.size() > 1 else []
	on = true
	_key = []
	update()

func stop() -> void:
	stopped = true
	ui.cad.exec({"cmd": "fit.stop"})

func again() -> void:
	_key = []

func end() -> void:
	on = false
	_key = []
	state = {}
	ui.cad.exec({"cmd": "fit.stop", "clear": true})
	_mesh.clear_surfaces()
	_node.visible = false
	_mark.visible = false

func pairs() -> Array:
	return state.get("pairs", [])

func running() -> bool:
	return state.get("running", false)

func result(p: Dictionary) -> String:
	match p["kind"]:
		"overlap":
			var v := float(p["volume"])
			return "Overlap %s in\u00b3" % U.num(v / (U.INCH * U.INCH * U.INCH), 5) if U.inches else "Overlap %s cm\u00b3" % U.num(v / 1000.0, 2) if v >= 1000.0 else "Overlap %s mm\u00b3" % U.num(v, 2)
		"gap":
			return "They touch" if float(p["gap"]) == 0.0 else "Gap %s" % U.length(float(p["gap"]))
	return "No result"

func text() -> String:
	if solids().size() < 2:
		return "Two visible solids are necessary."
	if running():
		return "The app examines the solids: %d of %d pairs." % [state["done"], state["total"]]
	if stopped:
		return "Stopped after %d of %d pairs." % [state.get("done", 0), state.get("total", 0)]
	if pairs().is_empty():
		return "The solids do not overlap." if _gap() <= 0.0 else "No overlap, and no gap is smaller than %s." % U.length(_gap())
	return "Red: overlap.%s" % (" Orange: the gap is too small." if _gap() > 0.0 else "")

func _gap() -> float:
	var v: Dictionary = ui.cad.exec({"cmd": "eval", "expr": gap})
	return float(v.get("value", 0.0))

## Call in each frame. A change of the solids starts the check again.
func update() -> void:
	if not on:
		return
	var here: bool = ui.active == 0 and ui._mode() == null
	_node.visible = here and int(ui.state.get("show_before", 0)) == 0
	_mark.visible = _node.visible and chosen >= 0 and chosen < pairs().size()
	if not here or not _node.visible:
		return
	var key: Array = [_gap()]
	for id: int in solids():
		key.append_array([id, ui.part.bodies[id]["mesh"]])
	if key != _key:
		_key = key
		_mesh.clear_surfaces()
		chosen = -1
		_mark.visible = false
		stopped = false
		state = {"running": true, "done": 0, "total": 0, "pairs": []}
		var r: Dictionary = ui.cad.exec({"cmd": "fit.start", "bodies": solids(), "gap": key[0]}) if key.size() > 3 else {}
		if not r.get("ok", false):
			state = {}
		_wait = 0.0
		_show()
		return
	if running():
		_wait -= ui.get_process_delta_time()
		if _wait <= 0.0:   # The list changes some times in each second, not in each frame.
			_wait = 0.2
			var was := [state["done"], running()]
			state = ui.cad.exec({"cmd": "fit.state"})
			if was != [state.get("done", 0), running()]:
				_show()
	if _mark.visible:
		Weight.pose(_mark, U.v3(pairs()[chosen]["at"]), ui.eye(), 0.008)

func choose(i: int) -> void:
	chosen = -1 if chosen == i else i
	_show()

func _show() -> void:
	var r := U.Ribbons.new()
	for i in pairs().size():
		if chosen < 0 or chosen == i:
			var t: PackedVector3Array = ui.cad.fit_triangles(i)
			r.v.append_array(t)
			r._fill(t.size(), RED if pairs()[i]["kind"] == "overlap" else ORANGE)
	r.commit(_mesh)
	if ui.table.visible and ui._table_kind == "fits":
		ui._show_table("fits", false)

## The table with the results: [title, rows, the buttons at the bottom]
func fit_rows() -> Array:
	var rows: Array = []
	var foot: Array = []
	var title := ""
	title = "Examine fit"
	for l: String in ui.hand_panel._wrap(text(), 730.0, 28):
		rows.append([{"text": l, "w": 1.0, "col": U.C_ACCENT}])
	for i in pairs().size():
		var p: Dictionary = pairs()[i]
		rows.append([{"id": "fit_pair:%d" % i, "text": "%s and %s" % [ui.part.solid_name(int(p["a"])), ui.part.solid_name(int(p["b"]))], "w": 0.6, "bg": U.C_ON if chosen == i else U.C_KEY},
			{"text": result(p), "w": 0.4, "col": U.C_BAD if p["kind"] == "overlap" else U.C_TEXT}])
		if chosen == i and p["kind"] in ["overlap", "gap"]:
			rows.append([{"text": "Make space, gap %s, in" % U.size_text(space_gap()), "w": 0.4}] + ["a", "b"].map(func(k: String) -> Dictionary: return {"id": "fit_space:" + k, "text": ui.part.solid_name(int(p[k])), "w": 0.3, "align": 1, "off": running()}))
	foot = [{"id": "fit_gap", "text": "Smallest gap: %s" % ("not used" if _gap() <= 0.0 else U.length(_gap())), "w": 0.45, "align": 1},
		{"id": "fit_stop", "text": "Stop", "w": 0.2, "align": 1} if running() else {"id": "fit_again", "text": "Again", "w": 0.2, "align": 1}, {"id": "fit_end", "text": "Complete", "w": 0.24, "align": 1, "bg": Color("20734a")}]
	return [title, rows, foot]

## The gap for a new space: the smallest permitted gap, or the gap of the last "Subtract"
func space_gap() -> String:
	return gap if _gap() > 0.0 else ui.last_gap if float(ui.last_gap) > 0.0 else "0.2"

## Removes the other solid and the gap from one solid of the selected pair. k: "a" or "b". The other solid stays.
func make_space(k: String) -> void:
	if running() or chosen < 0 or chosen >= pairs().size():
		return
	var p: Dictionary = pairs()[chosen]
	var body := int(p[k])
	if ui.exec({"cmd": "feature.add", "type": "boolean", "op": "cut", "body": body, "body2": int(p["b" if k == "a" else "a"]), "keep": true, "clearance": space_gap()}).get("ok", false):
		ui.toast("%s has space for the other solid. Push X to undo." % ui.part.solid_name(body))

## The buttons of this table. k: the first part of the id, a: the rest
func press(k: String, a: String) -> void:
	match k:
		"fit_pair":
			choose(int(a))
		"fit_space":
			make_space(a)
		"fit_gap":
			ui.ask("Smallest permitted gap. 0: not used", U.pad_value("0.2" if _gap() <= 0.0 else gap, "mm"), func(e: String) -> void:
				var v: Dictionary = ui.cad.exec({"cmd": "eval", "expr": e})
				if not v.get("ok", false) or float(v["value"]) < 0.0 or float(v["value"]) > 100.0:
					ui.toast("Type a distance from 0 to %s." % U.length(100.0), true)
					return
				gap = e)
		"fit_stop":
			stop()
		"fit_again":
			again()
		"fit_end":
			end()
			ui.table.visible = false
