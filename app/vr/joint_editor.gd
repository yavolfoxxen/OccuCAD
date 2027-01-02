# SPDX-License-Identifier: LGPL-2.1-or-later
# "Joint": solids move on a hinge or a slide, so that the user can see if a mechanism operates. Red shows where a solid goes into a different one.
# The movement is only for the view. This mode shows its own copies of the solids, so the part and the exports always have the normal positions.
# The idea comes from the joints of the Assembly workbench of FreeCAD. The core (joints.cpp, touch.cpp) calculates the positions.
extends RefCounted

const U := preload("util.gd")
const Mover := preload("joint_mover.gd")
const NAME := "joint"
const END := "joint_done"
## A joint is a step of the part, so Undo and Redo of the part operate. A movement is not a step.
const ALSO := ["save", "save_as", "undo", "redo"]
const LIST := {
	"joint_hinge": {"label": "Hinge", "icon": [["c", 2.4,5.6,1.2], ["l", 3.2,4.8, 6.6,1.4], ["a", 2.4,5.6,4.6, -75,-15], ["l", 3.6,5.6, 7.2,5.6]], "hint": "A solid turns about the axis of a hole, a pin or an edge."},
	"joint_cylinder": {"label": "Hinge and slide", "icon": [["l", 0.8,4, 7.2,4], ["l", 2.4,2.6, 5.6,2.6, 5.6,5.4, 2.4,5.4, 2.4,2.6], ["a", 4,4,3, 200,340], ["l", 6,3, 7.2,4, 6,5]], "hint": "A solid turns about an axis and also moves along it."},
	"joint_slide": {"label": "Slide", "icon": [["l", 0.8,6.6, 7.2,6.6], ["l", 1,5.6, 1,3.2, 3.6,3.2, 3.6,5.6, 1,5.6], ["l", 4.4,4.4, 7.2,4.4], ["l", 6,3.2, 7.2,4.4, 6,5.6]], "hint": "A solid moves along an axis, an edge or at a right angle to a face."},
	"joint_gear": {"label": "Turn together", "icon": [["c", 2.6,4,1.8], ["c", 5.8,4,1.4], ["l", 2.6,1.2, 2.6,2], ["l", 2.6,6, 2.6,6.8], ["l", 5.8,1.6, 5.8,2.4], ["l", 5.8,5.6, 5.8,6.4]], "hint": "Two solids with joints move together. Gears get their correct ratio."},
	"joint_value": {"label": "Exact position", "icon": [["l", 1,6.6, 7,6.6], ["l", 1,6.6, 5.8,1.8], ["a", 1,6.6,3.4, -45,0], ["d", 6.4,3.4]], "hint": "Types the angle or the distance of the selected joint."},
	"joint_play": {"label": "Play", "icon": [["l", 2,1, 7,4, 2,7, 2,1]], "hint": "Moves the selected joint between its limits. Push again to stop."},
	"joint_stop": {"label": "Stop at contact", "icon": [["l", 1,4, 4.4,4], ["l", 3.4,3, 4.4,4, 3.4,5], ["l", 5.4,1, 5.4,7], ["l", 7,1, 7,7]], "hint": "A solid stops where it touches a different one."},
	"joint_list": {"label": "List of joints", "icon": [["l", 1,1.6, 7,1.6], ["l", 1,4, 7,4], ["l", 1,6.4, 7,6.4], ["d", 2,1.6], ["d", 5,4], ["d", 3.4,6.4]], "hint": "Shows all joints, with their limits."},
	"joint_home": {"label": "Put back", "icon": [["a", 4,4.4,2.8, -40,240], ["l", 1,2.2, 1.9,3.4, 3.2,2.6]], "hint": "Puts all solids back to their normal positions."},
	"joint_done": {"label": "Finish joints", "icon": [["l", 1,4.4, 3.2,6.6, 7,1.6]], "hint": "Goes back to the part. All solids are at their normal positions."},
}
## "Play" and "Stop at contact" are on the hand panel: the wheel has no free place.
const WHEEL := ["joint_hinge", "joint_cylinder", "joint_slide", "joint_gear", "joint_done", "joint_value", "joint_home", "joint_list"]
const SPOKEN := {
	"play joint": "joint_play",
	"animate": "joint_play",
	"stop playing": "joint_play",
	"contact": "joint_stop",
	"detect contact": "joint_stop",
	"make hinge": "joint_hinge",
	"new hinge": "joint_hinge",
	"slider": "joint_slide",
	"cylinder joint": "joint_cylinder",
	"connect gears": "joint_gear",
	"gear ratio": "joint_gear",
	"exact angle": "joint_value",
	"exact distance": "joint_value",
	"joints": "joint_list",
	"limits": "joint_list",
	"reset": "joint_home",
	"go back": "joint_home",
	"finish": "joint_done",
	"done": "joint_done",
}
const KINDS := {"hinge": "Hinge", "slide": "Slide", "cylinder": "Hinge and slide"}
const RED := Color(1.0, 0.12, 0.12, 0.85)
const C_AXIS := Color(1.0, 0.82, 0.4, 0.95)
const C_HOVER := Color(0.3, 0.75, 1.0, 0.6)
const START := 0.006           # The hand must move this distance, in metres, before a click becomes a pull.

var ui: Node
var active := false
var reach := 0.3
var joints: Array = []         # From the state of the part
var values := {}               # Number of the joint as text -> [angle in degrees, distance in mm]
var poses := {}                # Solid -> Transform3D. A solid at its normal position is not here.
var touching: Array = []       # Pairs of solids
var sel := 0                   # The selected joint
var making := {}               # A new joint: {kind, and then body, on, face or edge, at, dir}, or {gear: 0 or the first joint}
var can_undo: bool:
	get: return ui.state.get("can_undo", false)
var can_redo: bool:
	get: return ui.state.get("can_redo", false)

var _root: Node3D
var _red := ArrayMesh.new()
var _lines := ArrayMesh.new()
var _nodes := {}               # Solid -> MeshInstance3D
var _mats := {}
var _key: Array = []
var _hover := 0                # The solid below the pointer
var _item := {}                # The face or the edge below the pointer, for a new joint
var _axes := {}                # Known axes: text -> {at, dir} or {}
var _drag := {}                # {joint, at, dir, last, angle, distance, from, moved}
var _serial := -1
var mover := Mover.new()

func setup() -> void:
	mover.ed = self
	_root = Node3D.new()
	_root.name = "Joints"
	_root.visible = false
	ui.model.add_child(_root)
	for m: Mesh in [_red, _lines]:
		var n := MeshInstance3D.new()
		n.mesh = m
		n.material_override = U.flat_material(true, 2 if m == _red else 3)
		n.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
		_root.add_child(n)

# --- Calculations without a display ---

## The 12 numbers of the core: three rows
static func pose_of(t: Array) -> Transform3D:
	return Transform3D(Basis(Vector3(t[0], t[4], t[8]), Vector3(t[1], t[5], t[9]), Vector3(t[2], t[6], t[10])), Vector3(t[3], t[7], t[11]))

## The angle in degrees between two points, seen along an axis. 0 if a point is on the axis.
static func angle_between(at: Vector3, dir: Vector3, a: Vector3, b: Vector3) -> float:
	var x := (a - at) - dir * (a - at).dot(dir)
	var y := (b - at) - dir * (b - at).dot(dir)
	return rad_to_deg(x.signed_angle_to(y, dir)) if x.length() > 1e-3 and y.length() > 1e-3 else 0.0

# --- Start and end ---

## picked: the face or the edge that was selected in the part. It becomes the axis of a new joint.
func start(picked := {}) -> void:
	active = true
	mover.clear()
	values = {}
	poses = {}
	sel = 0
	making = {}
	_key = []
	_axes = {}
	_root.visible = true
	_build()
	load_state()
	ui.fit()
	if picked.get("kind", "") in ["face", "edge"] and _nodes.has(picked["body"]) and of_body(picked["body"]).is_empty():
		var it := _axis_of(picked["body"], picked["kind"], picked["n"])
		if not it.is_empty():
			making = {"kind": "slide" if it["flat"] else "hinge"}
			_moving(picked["body"], it)

## The solid that moves, and its axis. If there is only one other solid, that one holds it.
func _moving(body: int, it: Dictionary) -> void:
	making.merge(it)
	making["body"] = body
	var others := _solids().filter(func(b: int) -> bool: return b != body)
	if others.size() > 1:
		_show()
	else:
		make(others[0] if others.size() == 1 and int(of_body(others[0]).get("to", 0)) != body else 0)

func finish() -> void:
	active = false
	mover.clear()
	_root.visible = false
	making = {}
	_drag = {}
	_hover = 0
	values = {}
	poses = {}
	ui.cad.exec({"cmd": "touch.stop"})
	_red.clear_surfaces()
	ui.show_info(null, "", "")
	if ui.table.visible and ui._table_kind == "joint":
		ui.table.visible = false
	ui.fit()

func _solids() -> Array:
	return ui.part.bodies.keys().filter(func(b: int) -> bool: return not ui.part.is_hidden(b))

func _now() -> Array:
	var k: Array = []
	for b: int in _solids():
		k.append_array([b, ui.part.bodies[b]["mesh"]])
	return k

func _build() -> void:
	_key = _now()
	_axes = {}
	_drag = {}
	_hover = 0
	_item = {}
	for b: int in _nodes:
		_nodes[b].queue_free()
	_nodes.clear()
	for b: int in _solids():
		var n := MeshInstance3D.new()
		n.mesh = ui.part.bodies[b]["mesh"]
		_root.add_child(n)
		var e := MeshInstance3D.new()
		e.mesh = ui.cad.body_edges(b)
		e.material_override = ui.part.edge_material()
		n.add_child(e)
		_nodes[b] = n

## The document changed: an edit, Undo, Redo or a different part.
func load_state() -> void:
	if not active:
		return
	if ui.active != 0:
		finish()
		return
	joints = ui.state.get("joints", [])
	mover.clear()
	for k: String in values.keys():
		if of(int(k)).is_empty():
			values.erase(k)
	if of(sel).is_empty():
		sel = 0
	_move({})

func of(id: int) -> Dictionary:
	for j: Dictionary in joints:
		if int(j["id"]) == id:
			return j
	return {}

func of_body(body: int) -> Dictionary:
	for j: Dictionary in joints:
		if int(j["body"]) == body:
			return j
	return {}

func name_of(j: Dictionary) -> String:
	return ui.part.solid_name(int(j["body"])) + (" on " + ui.part.solid_name(int(j["to"])) if int(j["to"]) != 0 else "")

func value_of(id: int) -> Array:
	return values.get(str(id), [0.0, 0.0])

## Moves a joint. The core keeps the limits, and turns the gears. more: joint, and angle or distance
func _move(more: Dictionary) -> void:
	var r: Dictionary = ui.cad.exec({"cmd": "joint.move", "values": values, "touch": true}.merged(more))
	if not r.get("ok", false):
		ui.toast(str(r.get("error", "")), true)
		return
	take(r["values"], r["poses"])

## New values and positions from the core
func take(values_: Dictionary, poses_: Dictionary) -> void:
	values = values_
	poses = {}
	for k: String in poses_:
		poses[int(k)] = pose_of(poses_[k])
	_show()

# --- Commands ---

static func phrases() -> Dictionary:
	var out := {}
	for id: String in LIST:
		out[(LIST[id]["label"] as String).to_lower()] = id
	out.merge(SPOKEN, true)
	return out

func undo() -> bool:
	return false   # ALSO has the commands of the part.

func redo() -> bool:
	return false

func bounds() -> AABB:
	return ui.part.bounds()

func can(id: String) -> bool:
	match id:
		"joint_gear":
			return joints.size() > 1
		"joint_play":
			return mover.playing != 0 or sel != 0 or joints.size() == 1
		"joint_stop":
			return not joints.is_empty()
		"joint_value":
			return sel != 0 or joints.size() == 1
		"joint_list", "joint_home":
			return not joints.is_empty()
	return LIST.has(id)

func need(id: String) -> String:
	if id == "joint_gear":
		return "Make a joint for each of the two solids first."
	return "Pull a solid on its joint first." if id in ["joint_value", "joint_play"] and not joints.is_empty() else "Make a hinge or a slide first."

func suggestions() -> Array[String]:
	var out: Array[String] = ["joint_hinge", "joint_slide", "joint_cylinder"]
	if making.is_empty() and not joints.is_empty():
		out.clear()
		for id: String in ["joint_play", "joint_stop", "joint_value", "joint_list", "joint_home", "joint_hinge"]:
			if can(id):
				out.append(id)
	out.append("joint_done")
	return out

func action(id: String) -> void:
	if not can(id):
		ui.toast(need(id), true)
		return
	making = {}
	var played := mover.playing
	if id != "joint_stop":
		mover.playing = 0
		mover.rest()
	match id:
		"joint_hinge", "joint_slide", "joint_cylinder":
			home()   # The user selects at the normal positions.
			making = {"kind": id.trim_prefix("joint_")}
		"joint_gear":
			making = {"gear": 0}
		"joint_play":
			if played != 0:
				var t := mover.result(played)
				ui.toast("The movement stops." if t == "" else t)
				if ui.table.visible and ui._table_kind == "joint":
					ui._show_table("joint", false)
				return
			sel = sel if sel != 0 else int(joints[0]["id"])
			mover.play(sel)
		"joint_stop":
			mover.stop = not mover.stop
			mover.rest()
			_red.clear_surfaces()
			if not mover.stop:
				_move({})   # The red parts of the present position
			ui.toast("A solid stops where it touches a different solid." if mover.stop else "The solids can go into each other. Red shows where.")
		"joint_value":
			ask_value(sel if sel != 0 else int(joints[0]["id"]))
		"joint_list":
			ui._show_table("joint")
		"joint_home":
			home()
			ui.toast("All solids are at their normal positions.")
		"joint_done":
			finish()

func home() -> void:
	values = {}
	_drag = {}
	_move({})

func ask_value(id: int) -> void:
	var j := of(id)
	sel = id
	var now := value_of(id)
	var slide := func() -> void:
		ui.ask("Distance of %s" % name_of(j), U.start_value(U.num(now[1]), "mm"), func(e: String) -> void:
			var v: Variant = _value(e)
			if v != null:
				_exact(id, "distance", v))
	if j["kind"] == "slide":
		slide.call()
		return
	ui.ask("Angle of %s" % name_of(j), U.num(now[0], 2), func(e: String) -> void:
		var v: Variant = _value(e)
		if v != null:
			_exact(id, "angle", v)
			if j["kind"] == "cylinder":
				slide.call(), "\u00b0")

func _exact(id: int, what: String, v: float) -> void:
	_move({"joint": id, what: v})
	var got: float = value_of(id)[0 if what == "angle" else 1]
	if absf(got - v) > 1e-3:
		ui.toast("The limit is %s." % (_angle(got) if what == "angle" else U.length(got)), true)

func _value(e: String) -> Variant:
	var r: Dictionary = ui.cad.exec({"cmd": "eval", "expr": e})
	if r.get("ok", false):
		return float(r["value"])
	ui.toast("The value is not correct.", true)
	return null

## One value of a joint as a text
func amount_text(j: Dictionary, v: float) -> String:
	return U.length(v, 2) if j["kind"] == "slide" else _angle(v)

static func _angle(a: float) -> String:
	return "%s\u00b0" % U.num(a, 1)

func value_text(j: Dictionary) -> String:
	var v := value_of(int(j["id"]))
	return U.length(v[1], 2) if j["kind"] == "slide" else _angle(v[0]) if j["kind"] == "hinge" else "%s, %s" % [_angle(v[0]), U.length(v[1], 2)]

## Makes the joint of `making`. to: the solid that holds it, or 0
func make(to: int) -> void:
	var cmd := {"cmd": "joint.set", "kind": making["kind"], "body": making["body"], "to": to, "on": making["on"]}
	for k: String in ["face", "edge"]:
		if making.has(k):
			cmd[k] = making[k]
	making = {}
	var r: Dictionary = ui.exec(cmd)
	if r.get("ok", false):
		sel = int(r["joint"])
		ui._show_table("joint")
		ui.toast("The joint is ready. Set its limits, or close the table and pull the solid.")
	_show()

## Connects two joints. The core calculates the ratio of two gears. For other solids, the user types it.
func connect_gears(a: int, b: int) -> void:
	making = {}
	if [a, b].all(func(i: int) -> bool: return ui._feature(int(of(i)["body"])).get("type") == "gear"):
		if ui.exec({"cmd": "joint.set", "joint": a, "gear": b, "ratio": 0}).get("ok", false):
			ui.toast("The gears turn together.")
		return
	var q := question(of(a), of(b))
	ui.ask(q[0], q[1], func(e: String) -> void:
		var v: Variant = _value(e)
		if v != null and ui.exec({"cmd": "joint.set", "joint": a, "gear": b, "ratio": v * q[2]}).get("ok", false):
			ui.toast("The solids move together."), "")

## The question for the ratio, its first value, and the factor from the answer to the ratio of the core (degrees or mm of the second joint for each unit of the first one)
static func question(a: Dictionary, b: Dictionary) -> Array:
	if b["kind"] == "slide":
		return ["Movement of the second solid in mm for 1 mm of the first. Minus: opposite direction", "-1", 1.0] if a["kind"] == "slide" else ["Movement of the second solid in mm for 1 turn of the first. Minus: opposite direction", "10", 1.0 / 360.0]
	return ["Turns of the second solid for 1 mm of the first. Minus: opposite direction", "0.1", 360.0] if a["kind"] == "slide" else ["Turns of the second solid for 1 turn of the first. Minus: opposite direction", "-1", 1.0]

## The row of two joints that move together. name: the second solid
static func link_text(a: Dictionary, b: Dictionary, name: String) -> String:
	var r := float(a["ratio"])
	if b["kind"] == "slide":
		return "Moves %s %s times" % [name, U.num(r, 3)] if a["kind"] == "slide" else "Moves %s %s for 1 turn" % [name, U.length(r * 360.0, 2)]
	return "Turns %s %s\u00b0 for %s" % [name, U.num(r, 2), U.length(1.0, 2)] if a["kind"] == "slide" else "Turns %s %s times" % [name, U.num(r, 3)]

# --- The table ---

func rows() -> Array:
	var out: Array = []
	for j: Dictionary in joints:
		var id := int(j["id"])
		out.append([{"id": "joint:select:%d" % id, "text": name_of(j), "w": 0.5, "bg": U.C_ON if id == sel else U.C_KEY}, {"id": "joint:value:%d" % id, "text": value_text(j), "w": 0.32, "align": 1}, {"id": "joint:delete:%d" % id, "text": "Delete", "w": 0.18, "align": 1, "bg": Color("4a3340")}])
		if j["gone"]:
			out.append([{"text": "The axis is gone. Delete this joint, and make it again.", "w": 1.0, "col": U.C_BAD}])
		if id != sel:
			continue
		out.append([{"text": "Type", "w": 0.3}, {"id": "joint:kind:%d" % id, "text": KINDS[j["kind"]], "w": 0.4, "align": 1}, {"id": "joint:flip:%d" % id, "text": "Opposite direction", "w": 0.3, "align": 1, "on": j.get("flip", false), "bg": U.C_KEY}])
		out.append([{"text": "Play: seconds for one way", "w": 0.4}, {"id": "joint:time:%d" % id, "text": "%s s" % U.num(mover.time, 1), "w": 0.3, "align": 1}, {"text": mover.result(id), "w": 0.3, "col": U.C_ACCENT}])
		for k: String in ["angle", "distance"]:
			if j["kind"] == {"angle": "slide", "distance": "hinge"}[k]:
				continue
			var l: Array = j.get(k, [])
			var show_ := func(v: float) -> String: return _angle(v) if k == "angle" else U.length(v, 2)
			out.append([{"text": "Limits of the %s" % k, "w": 0.4}, {"id": "joint:%s0:%d" % [k, id], "text": "From " + show_.call(l[0]) if not l.is_empty() else "From: no limit", "w": 0.3, "align": 1},
				{"id": "joint:%s1:%d" % [k, id], "text": "To " + show_.call(l[1]) if not l.is_empty() else "To: no limit", "w": 0.3, "align": 1}])
			if not l.is_empty():
				out.append([{"text": "", "w": 0.4}, {"id": "joint:%sfree:%d" % [k, id], "text": "Remove the limits", "w": 0.6, "align": 1}])
		if int(j.get("gear", 0)) != 0 and not of(int(j["gear"])).is_empty():
			out.append([{"text": link_text(j, of(int(j["gear"])), name_of(of(int(j["gear"])))), "w": 0.7}, {"id": "joint:ungear:%d" % id, "text": "Disconnect", "w": 0.3, "align": 1}])
	if out.is_empty():
		out.append([{"text": "There is no joint. Select Hinge or Slide on the wheel.", "w": 1.0}])
	return out

func pressed(a: String) -> void:
	var what := a.get_slice(":", 0)
	var id := int(a.get_slice(":", 1))
	if what == "end":
		ui.table.visible = false
		return
	var j := of(id)
	if j.is_empty():
		return
	sel = id
	var cmd := {"cmd": "joint.set", "joint": id}
	match what:
		"value":
			ask_value(id)
		"delete":
			ui.exec({"cmd": "joint.delete", "joint": id})
		"kind":
			ui.exec(cmd.merged({"kind": KINDS.keys()[(KINDS.keys().find(j["kind"]) + 1) % KINDS.size()]}))
		"flip":
			values.erase(str(id))
			ui.exec(cmd.merged({"flip": not j.get("flip", false)}))
		"time":
			ui.ask("Seconds for one way, 0.5 to 60", U.num(mover.time, 1), func(e: String) -> void:
				var v: Variant = _value(e)
				if v != null:
					mover.time = clampf(v, 0.5, 60.0), "s")
		"ungear":
			ui.exec(cmd.merged({"gear": 0, "ratio": 0}))
		"anglefree", "distancefree":
			ui.exec(cmd.merged({what.trim_suffix("free"): []}))
		"angle0", "angle1", "distance0", "distance1":
			_ask_limit(j, what.left(-1), int(what.right(1)))
	_show()
	ui._show_table("joint", false)

func _ask_limit(j: Dictionary, k: String, i: int) -> void:
	var most := 180.0 if k == "angle" else 100.0
	var l: Array = j.get(k, [0.0, most]).duplicate()
	var now: float = value_of(int(j["id"]))[0 if k == "angle" else 1]   # The user can pull the solid to its limit first.
	if not j.has(k) and now * (i - 0.5) > 1e-3:
		l[i] = snappedf(now, 0.1)
	ui.ask("%s %s of %s" % ["Smallest" if i == 0 else "Largest", k, name_of(j)], U.num(l[i], 2) if k == "angle" else U.pad_value(U.num(l[i]), "mm"), func(e: String) -> void:
		var v: Variant = _value(e)
		if v != null:
			l[i] = v
			ui.exec({"cmd": "joint.set", "joint": int(j["id"]), k: l}), "\u00b0" if k == "angle" else "mm")

# --- Each frame ---

func stop_pull() -> bool:
	return active and not _drag.is_empty() and back()

func back() -> bool:
	if mover.playing != 0:
		action("joint_play")
		return true
	if not _drag.is_empty():
		var j: int = _drag["joint"]
		var was: Array = _drag["was"]
		_drag = {}
		mover.rest()
		_move({"joint": j, "angle": was[0], "distance": was[1]})
		return true
	if making.has("body") or int(making.get("gear", 0)) != 0:   # One step back
		making = {"kind": making["kind"]} if making.has("kind") else {"gear": 0}
		_show()
		return true
	if not making.is_empty():
		making = {}
		_show()
		return true
	return false

func next() -> void:
	if making.is_empty() and can("joint_value"):
		action("joint_value")

func prompt() -> String:
	if making.has("body"):
		return "Select the solid that holds it. If no solid holds it, push A."
	if making.has("kind"):
		return "On the solid that moves, select a face or an edge for the direction." if making["kind"] == "slide" else "On the solid that moves, select a hole, a pin or an edge for the axis."
	if making.has("gear"):
		return "Select the second gear." if making["gear"] != 0 else "Select the first gear."
	if joints.is_empty():
		return "Hold B and select Hinge or Slide."
	if mover.playing != 0:
		return ("%s: %s. %s Push B to stop." % [name_of(of(mover.playing)), value_text(of(mover.playing)), mover.result(mover.playing)]).replace("  ", " ")
	if mover.stop and mover.blocked:
		return "Contact at %s." % value_text(of(sel))
	if not touching.is_empty() and not mover.stop:
		return "Red: %s." % ", ".join(touching.slice(0, 3).map(func(p: Array) -> String: return "%s goes into %s" % [ui.part.solid_name(int(p[1])), ui.part.solid_name(int(p[0]))]))
	return "Pull a solid to move it on its joint. Hold A for steps."

## The texts at the controller. a: the name of the lower button
func labels(a: String) -> Array:
	if making.has("body"):
		return ["Trigger: select the solid that holds it", "%s: no solid holds it" % a]
	if not making.is_empty():
		return ["Trigger: select"]
	return ["Trigger, hold: move a solid", "%s, hold: steps" % a] + (["Thumbstick, push in: type a position"] if can("joint_value") else [])

func hint() -> String:
	return "Push the thumbstick in to type a position" if making.is_empty() and can("joint_value") else "Hold B for the joint tools"

func update(main: Variant, free: bool, _dt: float) -> void:
	if not active:
		return
	if _now() != _key:
		_build()
		_move({})
	mover.update(_dt)
	if not mover.stop:
		_read_touch()
	var inv := _root.global_transform.affine_inverse()
	var from: Vector3 = inv * (main.aim.origin as Vector3)
	var dir: Vector3 = (inv.basis * -main.aim.basis.z).normalized()
	if not free:
		_drag = {}
		if _hover != 0 or not _item.is_empty():
			_hover = 0
			_item = {}
			_show()
		ui.show_info(null, "", "")
		return
	if not _drag.is_empty():
		if main.trigger_held:
			_pull(from + dir * float(_drag["far"]), main.low)
		else:
			_drag = {}
			mover.let_go()
			if ui.table.visible and ui._table_kind == "joint":
				ui._show_table("joint", false)
		return
	var hit := _find(from, dir)
	var was := [_hover, _item]
	_hover = hit.get("body", 0)
	_item = _item_at(hit) if making.has("kind") and not making.has("body") else {}
	reach = clampf((hit["t"] if not hit.is_empty() else 0.3 / _root.global_basis.x.length()) * _root.global_basis.x.length(), 0.05, 3.0)
	if was != [_hover, _item]:
		ui.tick(0.2)
		_show()
	if making.has("body") and main.low_down:
		make(0)
	elif main.trigger_down:
		_select(hit)
	var j := of_body(_hover)
	ui.show_info(_root.global_transform * (hit["p"] as Vector3) if not hit.is_empty() else null, ui.part.solid_name(_hover) + ("" if j.is_empty() or not making.is_empty() else ": " + value_text(j)) if _hover != 0 else "", "")

func _select(hit: Dictionary) -> void:
	if hit.is_empty():
		return
	if making.has("body"):
		if _hover == making["body"]:
			ui.toast("Select a different solid, or push A.", true)
		else:
			make(_hover)
	elif making.has("kind"):
		if _item.is_empty():
			ui.toast("This face has no axis. Select a flat or a round face, or an edge.", true)
		else:
			_moving(_hover, _item)
	elif making.has("gear"):
		var j := of_body(_hover)
		if j.is_empty():
			ui.toast("This solid has no joint. Make the joint first.", true)
		elif making["gear"] == 0:
			making["gear"] = int(j["id"])
		elif making["gear"] != int(j["id"]):
			connect_gears(making["gear"], int(j["id"]))
	else:
		grab(_hover, hit["p"], hit["t"])

## Starts a pull at a point of a solid. far: the distance from the hand
func grab(body: int, p: Vector3, far: float) -> void:
	var j := of_body(body)
	if j.is_empty() or j["gone"]:
		ui.toast("%s has no joint. Select Hinge or Slide first." % ui.part.solid_name(body) if j.is_empty() else "The axis of this joint is gone. Make the joint again.", true)
		return
	sel = int(j["id"])
	mover.playing = 0
	mover.rest()
	var t: Transform3D = poses.get(int(j["to"]), Transform3D.IDENTITY)
	var v := value_of(sel)
	_drag = {"joint": sel, "at": t * U.v3(j["at"]), "dir": (t.basis * U.v3(j["dir"])).normalized(), "from": p, "last": p, "far": far, "angle": v[0], "distance": v[1], "was": v.duplicate(), "moved": false}
	_show()

func _pull(tip: Vector3, steps: bool) -> void:
	if not _drag["moved"] and tip.distance_to(_drag["from"]) * _root.global_basis.x.length() < U.pull_start(START, reach):
		return
	_drag["moved"] = true
	# The angle adds the small steps, so that it can be more than half a turn.
	_drag["angle"] += angle_between(_drag["at"], _drag["dir"], _drag["last"], tip)
	_drag["last"] = tip
	var d: float = _drag["distance"] + (tip - _drag["from"]).dot(_drag["dir"])
	var a: float = _drag["angle"]
	if steps:
		a = snappedf(a, 5.0)
		d = snappedf(d, 1.0)
	if mover.stop:
		mover.want(_drag["joint"], a, d)
	else:
		_move({"joint": _drag["joint"], "angle": a, "distance": d})

## The nearest solid on a ray, at its present position
func _find(from: Vector3, dir: Vector3) -> Dictionary:
	var out := {}
	for b: int in _nodes:
		var t: Transform3D = poses.get(b, Transform3D.IDENTITY)
		var inv := t.affine_inverse()
		var h: Dictionary = ui.cad.pick_ray(b, inv * from, inv.basis * dir)
		if h.is_empty():
			continue
		var p: Vector3 = t * (h["position"] as Vector3)
		if out.is_empty() or from.distance_to(p) < out["t"]:
			out = {"body": b, "p": p, "t": from.distance_to(p), "face": h["face"]}
	return out

## The edge or the face at a hit, if it can give an axis. All solids are at their normal positions now.
func _item_at(hit: Dictionary) -> Dictionary:
	if hit.is_empty():
		return {}
	var e := int(ui.cad.pick_edge(hit["body"], hit["p"], hit["t"] * 0.018))
	for k: Array in [["edge", e], ["face", hit["face"]]]:
		if int(k[1]) <= 0:
			continue
		var it := _axis_of(hit["body"], k[0], k[1])
		if not it.is_empty():
			return it
	return {}

## kind: "face" or "edge"
func _axis_of(body: int, kind: String, n: int) -> Dictionary:
	var key := "%d %s %d" % [body, kind, n]
	if not _axes.has(key):
		var r: Dictionary = ui.cad.exec({"cmd": "joint.axis", "on": body, kind: n})
		_axes[key] = {"on": body, kind: n, "at": U.v3(r["at"]), "dir": U.v3(r["dir"]), "flat": r["flat"]} if r.get("ok", false) else {}
	return _axes[key]

func _read_touch() -> void:
	var r: Dictionary = ui.cad.exec({"cmd": "touch.state"})
	if int(r.get("serial", 0)) == _serial:
		return
	_serial = int(r["serial"])
	touching = r["pairs"]
	var b := U.Ribbons.new()
	b.v.append_array(ui.cad.touch_triangles())
	b._fill(b.v.size(), RED)
	b.commit(_red)

func _material(col: Color) -> StandardMaterial3D:
	if not _mats.has(col):
		var m := StandardMaterial3D.new()
		m.albedo_color = col
		m.roughness = 0.55
		_mats[col] = m
	return _mats[col]

func _show() -> void:
	for b: int in _nodes:
		_nodes[b].transform = poses.get(b, Transform3D.IDENTITY)
		var c: Color = ui.part.color_of(b)
		_nodes[b].material_override = _material(c.lightened(0.3) if b == int(making.get("body", 0)) else c.lightened(0.15) if b == _hover else c)
	var r := U.Ribbons3.new()
	r.eye = _root.global_transform.affine_inverse() * ui.eye()
	var l: float = maxf(5.0, bounds().get_longest_axis_size() * 0.2)
	for j: Dictionary in joints:
		if not j["gone"]:
			var t: Transform3D = poses.get(int(j["to"]), Transform3D.IDENTITY)
			_axis(r, t * U.v3(j["at"]), t.basis * U.v3(j["dir"]), l, C_AXIS if int(j["id"]) == sel else C_AXIS.darkened(0.4))
	var it := making if making.has("at") else _item
	if it.has("at"):
		_axis(r, it["at"], it["dir"], l, C_HOVER)
		if it.has("edge"):
			r.path3(ui.cad.edge_points(it["on"], it["edge"]), 0.006, C_HOVER)
		else:
			var t: PackedVector3Array = ui.cad.face_triangles(it["on"], it["face"])
			var n := r.v.size()
			r.v.append_array(t)
			r._color(r.v.size() - n, Color(C_HOVER, 0.4))
	r.commit(_lines)

func _axis(r: U.Ribbons3, at: Vector3, dir: Vector3, l: float, col: Color) -> void:
	r.seg3(at - dir * l, at + dir * l, 0.004, col)
	r.dot3(at + dir * l, 0.007, col)
