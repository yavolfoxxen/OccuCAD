# SPDX-License-Identifier: LGPL-2.1-or-later
# The print plate: the visible solids and sculptures on the plate of a 3D printer. The user pulls them to their places.
# The model does not move. The core keeps the places in the part file, and the export uses them. docs/INTERFACE.md has the rule for a mode.
extends RefCounted

const U := preload("util.gd")
const NAME := "plate"
const END := "plate_done"
## The places are steps of the part, so Undo and Redo of the part operate.
const ALSO := ["save", "save_as", "undo", "redo"]
const LIST := {
	"plate_arrange": {"label": "Arrange", "icon": [["l", 0.8,0.8, 7.2,0.8, 7.2,7.2, 0.8,7.2, 0.8,0.8], ["l", 2,2, 3.6,2, 3.6,3.6, 2,3.6, 2,2], ["l", 4.6,2, 6,2, 6,3.6, 4.6,3.6, 4.6,2], ["l", 2,4.6, 6,4.6, 6,6, 2,6, 2,4.6]], "hint": "Puts all solids on the plate, without overlaps."},
	"plate_copies": {"label": "Copies", "icon": [["l", 1,3.4, 4.6,3.4, 4.6,7, 1,7, 1,3.4], ["l", 2.2,2.2, 5.8,2.2, 5.8,5.8], ["l", 3.4,1, 7,1, 7,4.6]], "hint": "Sets how many times the selected solid is printed."},
	"plate_turn": {"label": "Turn 90\u00b0", "icon": [["a", 4,4,3, -60,210], ["l", 5.6,3, 5.4,1.2, 7.2,1.2]], "hint": "Turns the selected solid on the plate."},
	"plate_side": {"label": "Next side down", "icon": [["l", 0.8,7, 7.2,7], ["l", 2,5.6, 5,5.6, 5,2.6, 2,2.6, 2,5.6], ["a", 4.4,3.6,2.6, -80,20], ["l", 6,3.6, 6.9,4.6, 7.4,3.4]], "hint": "Puts the next flat side of the selected solid on the plate."},
	"plate_gap": {"label": "Distance", "icon": [["l", 2.4,1.6, 0.8,1.6, 0.8,6.4, 2.4,6.4], ["l", 5.6,1.6, 7.2,1.6, 7.2,6.4, 5.6,6.4], ["l", 2.6,4, 5.4,4]], "hint": "Sets the smallest distance between two solids."},
	"plate_size": {"label": "Printer size", "icon": [["l", 1,6.6, 7,6.6, 7,1, 1,1, 1,6.6], ["l", 4,1, 4,3, 3.4,3.8, 4.6,3.8, 4,3], ["l", 2,5.4, 6,5.4]], "hint": "Sets the width, the depth and the height of your printer."},
	"plate_remove": {"label": "Take off", "icon": [["l", 0.8,7, 7.2,7], ["l", 2.4,5.8, 2.4,3.6, 5.6,3.6, 5.6,5.8, 2.4,5.8], ["l", 4,2.8, 4,0.6], ["l", 3.2,1.4, 4,0.6, 4.8,1.4]], "hint": "Takes the selected copy off the plate. The part keeps the solid."},
	"plate_export": {"label": "Export plate", "icon": [["l", 1,4, 1,7, 7,7, 7,4], ["l", 4,5.4, 4,0.8], ["l", 2.6,2.2, 4,0.8, 5.4,2.2]], "hint": "Makes an STL, 3MF or OBJ file with these places."},
	"plate_done": {"label": "Finish plate", "icon": [["l", 1,4.4, 3.2,6.6, 7,1.6]], "hint": "Goes back to the part. The part keeps the places."},
}
## "Next side down" is not on the wheel: it has no free place.
const WHEEL := ["plate_arrange", "plate_copies", "plate_turn", "plate_gap", "plate_done", "plate_size", "plate_remove", "plate_export"]
const SPOKEN := {
	"place automatically": "plate_arrange",
	"auto arrange": "plate_arrange",
	"number of copies": "plate_copies",
	"more copies": "plate_copies",
	"turn": "plate_turn",
	"rotate": "plate_turn",
	"turn over": "plate_side",
	"other side": "plate_side",
	"gap": "plate_gap",
	"bed size": "plate_size",
	"plate size": "plate_size",
	"size of the printer": "plate_size",
	"remove": "plate_remove",
	"delete": "plate_remove",
	"export": "plate_export",
	"finish": "plate_done",
	"done": "plate_done",
}
## Usual sizes of printers in millimetres
const SIZES := [[180, 180, 180], [220, 220, 250], [250, 210, 220], [256, 256, 256], [300, 300, 300], [350, 350, 350]]
const BED := Color(0.16, 0.2, 0.26, 0.85)
const LINE := Color(0.45, 0.55, 0.66, 0.5)
const EDGE := Color(0.75, 0.85, 0.95, 0.95)
const C_SOLID := Color("9fb2c4")
const C_BAD := Color("e0382e")
const START := 0.008           # The hand must move this distance, in metres at the solid, before a click becomes a pull.
const SMALL := 0.01            # Millimetres. Smaller differences are not an error.

var ui: Node
var active := false
var reach := 0.3
var size := Vector3(220, 220, 250)   # Of the printer: width, depth, height
var chosen := false            # The user selected the size of the printer.
var gap := 5.0
var use := true                # The export uses the places.
var objects := {}              # id -> {name, color, size, outline, mesh, side_gone}
var places := {}               # id -> Array of [x, y, angle]
var bad := {}                  # "id/number" -> what is wrong with this copy
var sel: Array = []            # [id, number of the copy]
var can_undo: bool:
	get: return ui.state.get("can_undo", false)
var can_redo: bool:
	get: return ui.state.get("can_redo", false)

var _root: Node3D
var _bed := MeshInstance3D.new()
var _bed_key: Array = []
var _nodes := {}               # "id/number" -> MeshInstance3D
var _mats := {}
var _hover: Array = []
var _drag := {}                # {key, z, from, was, moved}
var _key: Array = []           # The solids and sculptures of the picture. After a change, the plate reads them again.
var _reading := false
var _turn := 0                 # A later start makes an older calculation useless.

func setup() -> void:
	_root = Node3D.new()
	_root.name = "PrintPlate"
	_root.visible = false
	ui.model.add_child(_root)
	_bed.material_override = U.flat_material(false, -1)
	_bed.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	_root.add_child(_bed)

# --- Calculations without a display ---

## The outline of a copy on the plate
static func on_plate(outline: PackedVector2Array, p: Array) -> PackedVector2Array:
	return Transform2D(deg_to_rad(p[2]), Vector2(p[0], p[1])) * outline

## Tells why a copy does not fit, or "". s: the size of the object in X, Y and Z. printer: width, depth and height.
static func problem(line: PackedVector2Array, s: Vector3, printer: Vector3) -> String:
	if s.z > printer.z + SMALL:
		return "Too high: %s. The printer has %s." % [U.length(s.z, 1), U.length(printer.z, 1)]
	var b := U.box_of(line)
	if b.size.x > printer.x + SMALL or b.size.y > printer.y + SMALL:
		return "Too large: %s x %s. The plate has %s x %s." % [U.length(b.size.x, 1), U.length(b.size.y, 1), U.length(printer.x, 1), U.length(printer.y, 1)]
	var out := maxf(maxf(-b.position.x, b.end.x - printer.x), maxf(-b.position.y, b.end.y - printer.y))
	return "%s outside the plate." % U.length(out, 1) if out > SMALL else ""

## True if two outlines have a common area.
static func overlap(a: PackedVector2Array, b: PackedVector2Array) -> bool:
	if not U.box_of(a).intersects(U.box_of(b)):
		return false
	for p: PackedVector2Array in Geometry2D.intersect_polygons(a, b):
		var area := 0.0
		for i in p.size():
			area += p[i].cross(p[(i + 1) % p.size()])
		if absf(area) * 0.5 > SMALL:
			return true
	return false

## All copies that are wrong: "id/number" -> text
static func examine(objects_: Dictionary, places_: Dictionary, printer: Vector3) -> Dictionary:
	var out := {}
	var keys: Array = []
	var lines: Array = []
	var names: Array = []
	for id: int in places_:
		if objects_.has(id):
			for i in (places_[id] as Array).size():
				var l := on_plate(objects_[id]["outline"], places_[id][i])
				var t := problem(l, objects_[id]["size"], printer)
				if t != "":
					out["%d/%d" % [id, i]] = t
				keys.append("%d/%d" % [id, i])
				lines.append(l)
				names.append(objects_[id]["name"])
	for a in keys.size():
		for b in a:
			if overlap(lines[a], lines[b]):
				if not out.has(keys[a]):
					out[keys[a]] = "It touches %s." % names[b]
				if not out.has(keys[b]):
					out[keys[b]] = "It touches %s." % names[a]
	return out

## The distance from the start of a ray to an upright prism with a convex outline, or INF. The direction has the length 1.
static func ray_prism(from: Vector3, dir: Vector3, line: PackedVector2Array, height: float) -> float:
	var near := 0.0
	var far := INF
	var planes: Array = [[Vector3.FORWARD, 0.0], [Vector3.BACK, height]]   # FORWARD is -Z. The normals point out.
	for i in line.size():
		var e := line[(i + 1) % line.size()] - line[i]
		var n := Vector3(e.y, -e.x, 0.0).normalized()
		planes.append([n, n.dot(Vector3(line[i].x, line[i].y, 0.0))])
	for p: Array in planes:
		var s := dir.dot(p[0])
		var d: float = p[1] - from.dot(p[0])
		if absf(s) < 1e-9:
			if d < 0.0:
				return INF
		elif s < 0.0:
			near = maxf(near, d / s)
		else:
			far = minf(far, d / s)
	return near if near <= far else INF

# --- Start and end ---

func start() -> void:
	sel = []
	_key = []
	_turn += 1
	_remove_nodes()
	objects = {}
	active = true
	_root.visible = true
	_read()
	if active and not chosen:
		ui._show_table("plate")

func finish() -> void:
	active = false
	_turn += 1
	_reading = false
	_root.visible = false
	_drag = {}
	_hover = []
	ui.show_info(null, "", "")
	if ui.table.visible and ui._table_kind == "plate":
		ui.table.visible = false
	ui.fit()

## The hidden solids. They are not on the plate.
func _hidden() -> Array:
	return ui.part.bodies.keys().filter(func(b: int) -> bool: return ui.part.is_hidden(b))

func _now() -> Array:
	var k: Array = []
	for b: int in ui.part.bodies:
		k.append_array([b, ui.part.bodies[b]["mesh"], ui.part.is_hidden(b), ui.part.look(b).get("print_face", -1), ui.part.solid_name(b), ui.part.look(b).get("color", "")])
	for s: Dictionary in ui.clay.listed():
		k.append_array([s["id"], s["stamp"], s["how"], s["name"], s["color"]])
	return k

## The fields for "plate.objects" and "export": the solids that do not go on the plate, and the objects with clay.
func command(r: Dictionary) -> Dictionary:
	var hidden := _hidden()
	if r.is_empty():
		return {"skip": hidden}
	var cmd := {}
	var all: Array = r["objects"].filter(func(o: Dictionary) -> bool: return not int(o["body"]) in hidden)
	ui.exchange._objects_for(cmd, all, 0)
	return cmd

## Reads the objects. With sculptures, the app first calculates the final part.
func _read() -> void:
	_key = _now()
	if ui.clay.listed().is_empty():
		_load(command({}))
		return
	if ui.clay.working:   # Try again in a later frame.
		_key = []
		return
	_reading = true
	var turn := _turn
	ui.clay.final(false, func(r: Dictionary) -> void:
		if turn != _turn:
			return
		_reading = false
		if r.is_empty():
			finish()
		else:
			_load(command(r)))

func _load(cmd: Dictionary) -> void:
	var r: Dictionary = ui.cad.exec(cmd.merged({"cmd": "plate.objects"}))
	if not r.get("ok", false):
		ui.toast(str(r.get("error", "")), true)
		finish()
		return
	var first := objects.is_empty() or _nodes.is_empty()
	objects = {}
	for o: Dictionary in r["objects"]:
		var line := PackedVector2Array()
		for p: Variant in o["outline"]:
			line.append(U.v2(p))
		objects[int(o["id"])] = {"name": o["name"], "color": o["color"], "size": U.v3(o["size"]), "outline": line, "side_gone": o["side_gone"], "mesh": ui.cad.plate_mesh(int(o["id"]))}
	_remove_nodes()
	if objects.is_empty():
		ui.toast("There is no visible solid for the plate.", true)
		finish()
		return
	_from_state()
	if (first or not places.is_empty()) and objects.keys().any(func(id: int) -> bool: return not places.has(id)):   # If Undo removed all places, Redo must stay possible.
		_arrange({}, true)
	if first:
		ui.fit()
	var gone: Array = objects.values().filter(func(o: Dictionary) -> bool: return o["side_gone"]).map(func(o: Dictionary) -> String: return o["name"])
	if not gone.is_empty():
		ui.toast("The print side of %s is gone. Select it again in the part." % ", ".join(gone), true)

func _remove_nodes() -> void:
	for k: String in _nodes:
		_nodes[k].queue_free()
	_nodes.clear()

## The document changed: an edit, Undo, Redo or a different part.
func load_state() -> void:
	if active:
		if ui.active != 0:
			finish()
		elif not objects.is_empty() and _drag.is_empty():
			_from_state()

func _from_state() -> void:
	places = {}
	var all: Dictionary = ui.state.get("plate", {})
	for k: String in all:
		if objects.has(int(k)):
			places[int(k)] = (all[k] as Array).map(func(p: Variant) -> Array: return [float(p[0]), float(p[1]), float(p[2])])
	if not _is(sel):
		sel = []
	_changed()

func _changed() -> void:
	bad = examine(objects, places, size)
	_show()

func _is(s: Array) -> bool:
	return s.size() == 2 and places.has(s[0]) and s[1] < places[s[0]].size()

# --- Commands ---

static func phrases() -> Dictionary:
	var out := {}
	for id: String in LIST:
		out[(LIST[id]["label"] as String).to_lower()] = id
	out["turn ninety degrees"] = "plate_turn"
	out.merge(SPOKEN, true)
	return out

func undo() -> bool:
	return false   # ALSO has the commands of the part.

func redo() -> bool:
	return false

func bounds() -> AABB:
	var b := AABB(Vector3.ZERO, Vector3(size.x, size.y, 1.0))
	for id: int in places:
		for p: Array in places[id]:
			var r := U.box_of(on_plate(objects[id]["outline"], p))
			b = b.merge(AABB(Vector3(r.position.x, r.position.y, 0), Vector3(r.size.x, r.size.y, objects[id]["size"].z)))
	return b

func can(id: String) -> bool:
	if id in ["plate_turn", "plate_remove"]:
		return _is(sel)
	if id == "plate_side":
		return _is(sel) and ui.part.bodies.has(sel[0])
	if id == "plate_copies":
		return _is(sel) or objects.size() == 1
	if id == "plate_export":
		return not _nodes.is_empty()
	return LIST.has(id)

func need(id: String) -> String:
	if id == "plate_side" and _is(sel):
		return "Only a solid can get a different side."
	return "The plate is empty." if id == "plate_export" else "Select a solid on the plate first."

func suggestions() -> Array[String]:
	var out: Array[String] = ["plate_arrange"]
	if _is(sel):
		out.append_array(["plate_copies", "plate_turn"])
		if can("plate_side"):
			out.append("plate_side")
		out.append("plate_remove")
	else:
		out.append_array(["plate_gap", "plate_size"])
	out.append_array(["plate_export", "plate_done"])
	return out

func action(id: String) -> void:
	if not can(id):
		ui.toast(need(id), true)
		return
	match id:
		"plate_arrange":
			_arrange({}, false)
		"plate_copies":
			ask_copies(sel[0] if _is(sel) else objects.keys()[0])
		"plate_turn":
			var p: Array = places[sel[0]][sel[1]]
			p[2] = fposmod(p[2] + 90.0, 360.0)
			_send(sel[0])
		"plate_side":
			_next_side(sel[0])
		"plate_gap":
			ui.ask("Distance between two solids", U.start_value(U.num(gap), "mm"), func(e: String) -> void:
				var v := _value(e, 0.0)
				if v >= 0.0:
					gap = minf(v, 1000.0)
					ui._save_settings()
					_arrange({}, false))
		"plate_size":
			ui._show_table("plate")
		"plate_remove":
			var id_: int = sel[0]
			places[id_].remove_at(sel[1])
			sel = []
			_send(id_)
			ui.toast("%s is not on the plate now. \"Printer size\" has the list of all solids." % objects[id_]["name"] if places[id_].is_empty() else "The copy is gone.")
		"plate_export":
			use = true
			ui.exchange._which = 0
			ui._show_table("exports")
		"plate_done":
			finish()

## The side becomes the print side of the solid, also for its other copies.
func _next_side(body: int) -> void:
	var r: Dictionary = ui.cad.exec({"cmd": "print_sides", "body": body})
	var all: Array = r.get("faces", []).map(func(n: Variant) -> int: return int(n))
	var now := int(ui.part.look(body).get("print_face", r.get("down", 0)))
	if all.is_empty() or all == [now]:
		ui.toast("%s has no other flat side to stand on." % ui.part.solid_name(body), true)
		return
	ui.exec({"cmd": "solid.set", "body": body, "print_face": all[(all.find(now) + 1) % all.size()]})   # update() reads the objects again.

## The value of an expression, or -1 after an error. least: the smallest permitted value
func _value(e: String, least: float) -> float:
	var r: Dictionary = ui.cad.exec({"cmd": "eval", "expr": e})
	if r.get("ok", false) and float(r["value"]) >= least:
		return float(r["value"])
	ui.toast("The value must be %s or more." % U.num(least) if r.get("ok", false) else "The value is not correct.", true)
	return -1.0

func ask_copies(id: int) -> void:
	ui.ask("Copies of %s. 0: not on the plate" % objects[id]["name"], str(maxi(1, places.get(id, []).size())), func(e: String) -> void:
		var v := _value(e, 0.0)
		if v >= 0.0:
			sel = []
			_arrange({str(id): roundi(v)}, false), "")

## only_new: the other objects keep their places.
func _arrange(copies: Dictionary, only_new: bool) -> void:
	var r: Dictionary = ui.exec({"cmd": "plate.arrange", "width": size.x, "depth": size.y, "gap": gap, "copies": copies, "only_new": only_new})
	if r.get("ok", false) and int(r["outside"]) > 0:
		ui.toast("%s not fit on the plate. The red solids are next to it." % ("1 solid does" if int(r["outside"]) == 1 else "%d solids do" % int(r["outside"])), true)

func _send(id: int, live := false) -> void:
	_changed()
	var cmd := {"cmd": "plate.set", "objects": {str(id): places[id]}}
	if live:   # Many steps of the thumbstick are one step for Undo.
		cmd.merge({"live": true, "name": "%d/%d" % sel})
	ui.exec(cmd)
	if live:
		ui.sync()

# --- The table with the printer and the list of the solids ---

func rows() -> Array:
	var out: Array = [[{"text": "Size of the printer: width x depth x height", "w": 1.0, "col": U.C_ACCENT}]]
	var mine := [roundi(size.x), roundi(size.y), roundi(size.z)]
	for i in SIZES.size():
		if i % 3 == 0:
			out.append([])
		out[-1].append({"id": "plate:size:%d" % i, "text": "%d x %d x %d" % SIZES[i], "w": 1.0 / 3.0, "align": 1, "bg": U.C_ON if SIZES[i] == mine else U.C_KEY})
	out.append([{"id": "plate:x", "text": "Width %s" % U.length(size.x, 1), "w": 0.34}, {"id": "plate:y", "text": "Depth %s" % U.length(size.y, 1), "w": 0.33}, {"id": "plate:z", "text": "Height %s" % U.length(size.z, 1), "w": 0.33}])
	out.append([{"id": "plate:gap", "text": "Distance between the solids: %s" % U.length(gap, 2), "w": 1.0}])
	out.append([{"text": "Solids", "w": 0.6, "col": U.C_ACCENT}, {"text": "Copies", "w": 0.4, "col": U.C_ACCENT, "align": 1}])
	for id: int in objects:
		var n: int = places.get(id, []).size()
		var wrong := range(n).any(func(i: int) -> bool: return bad.has("%d/%d" % [id, i]))
		out.append([{"text": objects[id]["name"], "w": 0.6, "col": U.C_BAD if wrong else U.C_DIM if n == 0 else U.C_TEXT}, {"id": "plate:less:%d" % id, "text": "-", "w": 0.12, "align": 1, "off": n == 0},
			{"id": "plate:copies:%d" % id, "text": str(n), "w": 0.16, "align": 1}, {"id": "plate:more:%d" % id, "text": "+", "w": 0.12, "align": 1}])
	return out

func pressed(a: String) -> void:
	var what := a.get_slice(":", 0)
	var i := int(a.get_slice(":", 1))
	match what:
		"size":
			_set_size(Vector3(SIZES[i][0], SIZES[i][1], SIZES[i][2]))
		"x", "y", "z":
			var k := ["x", "y", "z"].find(what)
			ui.ask("%s of the printer" % ["Width", "Depth", "Height"][k], U.start_value(U.num(size[k]), "mm"), func(e: String) -> void:
				var v := _value(e, 1.0)
				if v >= 1.0:
					var s := size
					s[k] = minf(v, 10000.0)
					_set_size(s))
		"gap":
			action("plate_gap")
		"less", "more":
			if objects.has(i):
				sel = []
				_arrange({str(i): clampi(places.get(i, []).size() + (1 if what == "more" else -1), 0, 100)}, false)
		"copies":
			if objects.has(i):
				ask_copies(i)
		"end":
			ui.table.visible = false

func _set_size(s: Vector3) -> void:
	size = s
	chosen = true
	ui._save_settings()
	_arrange({}, false)
	_changed()
	ui._show_table("plate", false)
	ui.fit()

func save(c: ConfigFile) -> void:
	if chosen:
		c.set_value("printer", "size", size)
	c.set_value("printer", "gap", gap)

func read(c: ConfigFile) -> void:
	var s: Variant = c.get_value("printer", "size", Vector3.ZERO)
	if s is Vector3 and minf(s.x, minf(s.y, s.z)) >= 1.0:
		size = s
		chosen = true
	var g: Variant = c.get_value("printer", "gap", 5.0)
	gap = clampf(g, 0.0, 1000.0) if g is float else 5.0

# --- Each frame ---

func stop_pull() -> bool:
	return active and not _drag.is_empty() and back()

func back() -> bool:
	if not _drag.is_empty():
		_drag = {}
		_from_state()
		return true
	if not sel.is_empty():
		sel = []
		_show()
		return true
	return false

func next() -> void:
	if can("plate_copies"):
		action("plate_copies")

func prompt() -> String:
	if _reading:
		return "The app calculates the final part."
	var s := sel if _is(sel) else _hover
	if _is(s):
		return _about(s)
	if _nodes.is_empty():
		return "The plate is empty. \"Arrange\" puts the solids on it."
	return "Pull a solid to move it. Thumbstick left or right: turn. \"Arrange\" puts all solids on the plate."

## The texts at the controller. a: the name of the lower button
func labels(a: String) -> Array:
	return ["Trigger, hold: move a solid", "%s, hold: steps of 5 mm" % a, "Thumbstick left or right: turn"] + (["Thumbstick, push in: %s" % (LIST["plate_copies"]["label"] as String).to_lower()] if can("plate_copies") else [])

func hint() -> String:
	var n := _nodes.size()
	if n == 0:
		return "Hold B for the plate tools"
	if bad.is_empty():
		return "%s on the plate. All fit." % ("1 solid" if n == 1 else "%d solids" % n)
	return "Red: 1 of %d solids does not fit." % n if bad.size() == 1 else "Red: %d of %d solids do not fit." % [bad.size(), n]

func _about(s: Array) -> String:
	var o: Dictionary = objects[s[0]]
	return "%s: %s x %s x %s. %s" % [o["name"], U.length(o["size"].x, 1), U.length(o["size"].y, 1), U.length(o["size"].z, 1), bad.get("%d/%d" % s, "It fits.")]

func _local(p: Vector3) -> Vector3:
	return _root.global_transform.affine_inverse() * p

func update(main: Variant, free: bool, _dt: float) -> void:
	if not active:
		return
	if not _reading and _drag.is_empty() and _now() != _key:
		_read()
		if not active:
			return
	var o: Vector3 = main.aim.origin
	var inv := _root.global_transform.affine_inverse()
	var from := inv * o
	var dir: Vector3 = (inv.basis * -main.aim.basis.z).normalized()
	if not free:
		if not _drag.is_empty():
			_drop()
		_hover = []
		_show_info()
		return
	if _drag.is_empty():
		_find(from, dir, o)
		if main.trigger_down:
			sel = _hover.duplicate()
			if _is(sel):
				var p: Array = places[sel[0]][sel[1]]
				var at := from + dir * _hit(sel, from, dir)
				_drag = {"at": at, "was": p.duplicate(), "moved": false}
			_show()
	else:
		_pull(main, from, dir)
	var turn := sel if not _drag.is_empty() else _hover if _is(_hover) else sel
	if main.step.x != 0 and _is(turn):
		var p: Array = places[turn[0]][turn[1]]
		p[2] = fposmod(snappedf(p[2], 15.0) - main.step.x * 15.0, 360.0)
		sel = turn.duplicate()
		ui.tick(0.3)
		if _drag.is_empty():
			_send(sel[0], true)
		else:
			_drag["moved"] = true
			_changed()
	_show_info()

func _hit(s: Array, from: Vector3, dir: Vector3) -> float:
	return ray_prism(from, dir, on_plate(objects[s[0]]["outline"], places[s[0]][s[1]]), objects[s[0]]["size"].z)

func _find(from: Vector3, dir: Vector3, o: Vector3) -> void:
	var was := _hover
	_hover = []
	var best := INF
	for id: int in places:
		for i in places[id].size():
			var t := _hit([id, i], from, dir)
			if t < best:
				best = t
				_hover = [id, i]
	if best == INF and dir.z < -1e-6:
		best = -from.z / dir.z
	reach = clampf(o.distance_to(_root.global_transform * (from + dir * best)), 0.05, 3.0) if best < INF else 0.3
	if was != _hover:
		if not _hover.is_empty():
			ui.tick(0.2)
		_show()

func _pull(main: Variant, from: Vector3, dir: Vector3) -> void:
	var at: Vector3 = _drag["at"]
	var t := (at.z - from.z) / dir.z if absf(dir.z) > 0.02 else -1.0   # The solid moves on the plane through the point that the user holds.
	if t > 0.0:
		var d := from + dir * t - at
		var p: Array = places[sel[0]][sel[1]]
		if _drag["moved"] or d.length() * _root.global_basis.x.length() > U.pull_start(START, reach):
			_drag["moved"] = true
			var q := Vector2(_drag["was"][0] + d.x, _drag["was"][1] + d.y)
			if main.low:   # A holds steps of 5 mm.
				q = q.snapped(Vector2(5, 5))
			q = q.clamp(Vector2(-size.x, -size.y), Vector2(size.x, size.y) * 2.0)
			if q != Vector2(p[0], p[1]):
				p[0] = q.x
				p[1] = q.y
				_changed()
	if not main.trigger_held:
		_drop()

func _drop() -> void:
	var moved: bool = _drag["moved"]
	_drag = {}
	if moved and _is(sel):
		_send(sel[0])

func _show_info() -> void:
	var s := sel if not _drag.is_empty() else _hover
	if not _is(s):
		ui.show_info(null, "", "")
		return
	var p: Array = places[s[0]][s[1]]
	ui.show_info(_root.global_transform * Vector3(p[0], p[1], objects[s[0]]["size"].z), _about(s), "")

func _material(col: Color) -> StandardMaterial3D:
	if not _mats.has(col):
		var m := StandardMaterial3D.new()
		m.albedo_color = col
		m.roughness = 0.6
		_mats[col] = m
	return _mats[col]

## Puts the solids at their places.
func _show() -> void:
	var there := {}
	for id: int in places:
		for i in places[id].size():
			var k := "%d/%d" % [id, i]
			there[k] = true
			if not _nodes.has(k):
				var n := MeshInstance3D.new()
				n.mesh = objects[id]["mesh"]
				_root.add_child(n)
				_nodes[k] = n
			var col: Color = C_BAD if bad.has(k) else Color(objects[id]["color"]) if objects[id]["color"] != "" else C_SOLID
			_nodes[k].material_override = _material(col.lightened(0.35) if sel == [id, i] else col.lightened(0.15) if _hover == [id, i] else col)
			var p: Array = places[id][i]
			_nodes[k].transform = Transform3D(Basis(Vector3.BACK, deg_to_rad(p[2])), Vector3(p[0], p[1], 0.0))
	for k: String in _nodes.keys():
		if not there.has(k):
			_nodes[k].queue_free()
			_nodes.erase(k)
	_show_bed()

## The plate with lines each 10 mm, and the height of the printer at its corners. The thick line is the front.
func _show_bed() -> void:
	if _bed_key == [size]:
		return
	_bed_key = [size]
	var r := U.Ribbons.new()
	var w := maxf(size.x, size.y) / 500.0
	r.quad(Vector2.ZERO, Vector2(size.x, 0), Vector2(size.x, size.y), Vector2(0, size.y), BED, -0.3)
	var step := 10.0 if maxf(size.x, size.y) <= 500.0 else 50.0
	for a in [0, 1]:
		for i in range(1, ceili(size[a] / step)):
			var p := Vector2.ZERO
			p[a] = i * step
			var q := p
			q[1 - a] = size[1 - a]
			r.seg(p, q, w * (1.0 if i % 5 == 0 else 0.4), LINE, -0.2)
	var c: Array = [Vector2.ZERO, Vector2(size.x, 0), Vector2(size.x, size.y), Vector2(0, size.y)]
	for i in 4:
		r.seg(c[i], c[(i + 1) % 4], w * (4.0 if i == 0 else 1.5), EDGE, -0.1)
		r.seg(c[i], c[(i + 1) % 4], w, LINE, size.z)
		for s: Vector2 in [Vector2(w, 0), Vector2(0, w)]:   # Two thin strips, so that the line is visible from all sides.
			r.four(Vector3(c[i].x - s.x, c[i].y - s.y, 0), Vector3(c[i].x + s.x, c[i].y + s.y, 0), Vector3(c[i].x + s.x, c[i].y + s.y, size.z), Vector3(c[i].x - s.x, c[i].y - s.y, size.z), LINE)
	var m := ArrayMesh.new()
	r.commit(m)
	_bed.mesh = m
