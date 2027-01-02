# SPDX-License-Identifier: LGPL-2.1-or-later
# "Apart": the solids move apart, so that the user sees how they go together. It is an added mode.
# The movement is only for the view. This mode shows its own copies of the solids, so the part and the exports always have the normal positions.
# apart_ways.gd calculates the directions.
extends RefCounted

const U := preload("util.gd")
const Ways := preload("apart_ways.gd")
const NAME := "apart"
const END := "apart_done"
const ALSO := ["save", "save_as", "undo", "redo", "named_views"]
const LIST := {
	"apart_open": {"label": "Move apart", "icon": [["l", 2,5.6, 6,5.6, 6,7, 2,7, 2,5.6], ["l", 2,1, 6,1, 6,2.4, 2,2.4, 2,1], ["l", 4,5, 4,3], ["l", 3.2,3.8, 4,3, 4.8,3.8]], "hint": "Moves all solids apart."},
	"apart_home": {"label": "Put back", "icon": [["a", 4,4.4,2.8, -40,240], ["l", 1,2.2, 1.9,3.4, 3.2,2.6]], "hint": "Puts all solids back to their normal positions."},
	"apart_value": {"label": "Exact distance", "icon": [["l", 1,1.6, 1,6.4], ["l", 7,1.6, 7,6.4], ["l", 1.4,4, 6.6,4], ["d", 4,4]], "hint": "Types the distance in percent. 100 % moves all solids free."},
	"apart_reset": {"label": "First directions", "icon": [["c", 4,4,0.8], ["l", 4,2.6, 4,0.8], ["l", 5.4,4, 7.2,4], ["l", 4,5.4, 4,7.2], ["l", 2.6,4, 0.8,4]], "hint": "Removes your changes of the directions."},
	"apart_done": {"label": "Finish", "icon": [["l", 1,4.4, 3.2,6.6, 7,1.6]], "hint": "Goes back to the part. All solids are at their normal positions."},
}
const WHEEL := ["apart_open", "apart_value", "", "", "apart_done", "", "apart_reset", "apart_home"]
const SPOKEN := {
	"apart": "apart_open",
	"explode": "apart_open",
	"together": "apart_home",
	"reset": "apart_home",
	"go back": "apart_home",
	"percent": "apart_value",
	"done": "apart_done",
}
const C_WAY := Color(1.0, 0.82, 0.4, 0.8)
const START := 0.006           # The hand must move this distance, in metres, before a click becomes a pull.
const HAND := 0.25             # Metres. This movement to the right is 100 %.
const MOST := 3.0
const QUICK := 4.0             # How quickly the solids follow, for each second
const BUDGET := 3.0            # Milliseconds of each frame for the calculation

var ui: Node
var active := false
var reach := 0.3
var amount := 0.0              # 0: normal positions, 1: all solids are free
var goal := 1.0
var ways := {}                 # Refer to apart_ways.gd.
var poses := {}                # Solid -> Vector3
var can_undo: bool:
	get: return ui.state.get("can_undo", false)
var can_redo: bool:
	get: return ui.state.get("can_redo", false)

var _root: Node3D
var _lines := ArrayMesh.new()
var _nodes := {}               # Solid -> MeshInstance3D
var _mats := {}
var _key: Array = []
var _first := {}               # The ways without the changes of the user
var _reader := Ways.new()
var _reading := false
var _kept: Variant = null      # The directions of a view with a name, until the calculation is complete
var _hover := 0
var _drag := {}                # {body: 0 for all solids, from, far, was, right, moved}

func setup() -> void:
	_root = Node3D.new()
	_root.name = "Apart"
	_root.visible = false
	ui.model.add_child(_root)
	var n := MeshInstance3D.new()
	n.mesh = _lines
	n.material_override = U.flat_material(true, 3)
	n.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	_root.add_child(n)

# --- Start and end ---

func start() -> void:
	active = true
	_root.visible = true
	amount = 0.0
	goal = 1.0
	_read()
	ui.fit()

func finish() -> void:
	active = false
	_root.visible = false
	_drag = {}
	_kept = null
	_hover = 0
	_clear()
	_key = []
	ui.show_info(null, "", "")
	ui.fit()

## A view with a name has this distance and these directions. It calls this immediately after start().
func take(amount_: float, kept: Dictionary) -> void:
	goal = clampf(amount_, 0.0, MOST)
	_kept = kept

func load_state() -> void:
	if active and ui.active != 0:
		finish()

func _solids() -> Array:
	return ui.part.bodies.keys().filter(func(b: int) -> bool: return not ui.part.is_hidden(b) and ui.part.bodies[b]["mesh"] != null)

func _now() -> Array:
	var k: Array = [ui.state.get("joints", [])]
	for b: int in _solids():
		k.append_array([b, ui.part.bodies[b]["mesh"]])
	return k

func _clear() -> void:
	for b: int in _nodes:
		_nodes[b].queue_free()
	_nodes.clear()
	_lines.clear_surfaces()
	poses = {}
	ways = {}
	_reading = false

## Makes the copies, and starts the calculation of the directions. It continues in update().
func _read() -> void:
	_clear()
	_key = _now()
	_drag = {}
	_hover = 0
	var meshes := {}
	for b: int in _solids():
		meshes[b] = ui.part.bodies[b]["mesh"]
		var n := MeshInstance3D.new()
		n.mesh = meshes[b]
		_root.add_child(n)
		var e := MeshInstance3D.new()
		e.mesh = ui.cad.body_edges(b)
		e.material_override = ui.part.edge_material()
		n.add_child(e)
		_nodes[b] = n
	_reader.start(ui.cad, meshes, ui.state.get("joints", []))
	_reading = true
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
	var b: AABB = ui.part.bounds()
	var at := Ways.places(ways, goal)
	for i: int in at:
		var q: AABB = _nodes[i].mesh.get_aabb()
		b = b.merge(AABB(q.position + at[i], q.size))
	return b

func changed() -> bool:
	return not _reading and ways != _first

func can(id: String) -> bool:
	match id:
		"apart_home":
			return goal > 0.0
		"apart_open":
			return goal < 1.0
		"apart_reset":
			return changed()
	return LIST.has(id)

func need(id: String) -> String:
	return {"apart_home": "The solids are at their normal positions.", "apart_open": "The solids are apart."}.get(id, "Pull a solid first. It then has a new direction.")

func suggestions() -> Array[String]:
	var out: Array[String] = []
	for id: String in ["apart_open", "apart_home", "apart_value", "apart_reset", "apart_done"]:
		if can(id):
			out.append(id)
	out.insert(out.size() - 1, "named_views")
	return out

func action(id: String) -> void:
	if not can(id):
		ui.toast(need(id), true)
		return
	match id:
		"apart_open":
			goal = 1.0
		"apart_home":
			goal = 0.0
		"apart_value":
			ui.ask("Distance in percent, 0 to %d" % roundi(MOST * 100.0), U.num(goal * 100.0, 0), func(e: String) -> void:
				var r: Dictionary = ui.cad.exec({"cmd": "eval", "expr": e})
				if r.get("ok", false):
					goal = clampf(float(r["value"]) / 100.0, 0.0, MOST)
				else:
					ui.toast("The value is not correct.", true), "%")
		"apart_reset":
			ways = _first.duplicate(true)
			_place()
			ui.toast("The solids have their first directions.")
		"apart_done":
			finish()

# --- Each frame ---

func stop_pull() -> bool:
	return active and not _drag.is_empty() and back()

func back() -> bool:
	if _drag.is_empty():
		return false
	if _drag["body"] == 0:
		goal = _drag["was"]
	else:
		ways[_drag["body"]]["way"] = _drag["was"]
		_place()
	_drag = {}
	return true

func next() -> void:
	action("apart_value")

func prompt() -> String:
	if _reading:
		return "The app finds the directions."
	if _nodes.size() < 2:
		return "Only one solid is visible. Show a second one."
	return "Pull to the right to move all solids apart. Pull a solid to change its direction."

## The texts at the controller. a: the name of the lower button
func labels(a: String) -> Array:
	return ["Trigger, hold: move a solid", "%s, hold: keep its direction" % a, "Thumbstick left or right: distance", "Thumbstick, push in: type the distance"]

func hint() -> String:
	return "Thumbstick left or right: distance"

func update(main: Variant, free: bool, dt: float) -> void:
	if not active:
		return
	if _now() != _key:
		_read()
	if _reading and not calculate(BUDGET):
		return
	var inv := _root.global_transform.affine_inverse()
	var from: Vector3 = inv * (main.aim.origin as Vector3)
	var dir: Vector3 = (inv.basis * -main.aim.basis.z).normalized()
	if not free:
		_drag = {}
		_over(0)
		ui.show_info(null, "", "")
	elif not _drag.is_empty():
		if main.trigger_held:
			_pull(main, from + dir * float(_drag["far"]))
		else:
			_drag = {}
	else:
		if main.step.x != 0:
			goal = clampf(snappedf(goal, 0.1) + main.step.x * 0.1, 0.0, MOST)
			ui.tick(0.3)
		var hit := _find(from, dir)
		_over(hit.get("body", 0))
		reach = clampf((hit["t"] if not hit.is_empty() else 0.3 / _root.global_basis.x.length()) * _root.global_basis.x.length(), 0.05, 3.0)
		if main.trigger_down:
			grab(_hover if amount > 0.05 else 0, main.aim.origin, main.aim.basis.x, from + dir * float(hit.get("t", 0.0)), hit.get("t", 0.0))
		ui.show_info(_root.global_transform * (hit["p"] as Vector3) if not hit.is_empty() else null, ui.part.solid_name(_hover) if _hover != 0 else "", "")
	if amount != goal:
		amount = move_toward(amount, goal, maxf(absf(goal - amount), 0.1) * minf(1.0, QUICK * dt))
		_place()

## Continues the calculation of the directions for this number of milliseconds. Gives true when it is complete.
func calculate(ms: float) -> bool:
	if not _reader.read(ui.cad, ms):
		return false
	_reading = false
	_first = _reader.ways()
	ways = _first.duplicate(true)
	if _kept == null:
		ui.fit()
	for b: int in ways:
		if _kept != null and _kept.has(str(b)):   # A view with a name
			ways[b]["way"] = U.v3(_kept[str(b)])
	_kept = null
	return true

## Starts a pull. body: one solid, or 0 for the distance of all solids. hand, right: in the room. at: the point of the solid
func grab(body: int, hand: Vector3, right: Vector3, at: Vector3, far: float) -> void:
	_drag = {"body": body, "hand": hand, "right": right, "from": at, "far": far, "was": ways[body]["way"] if body != 0 else goal, "moved": false}

func _pull(main: Variant, tip: Vector3) -> void:
	var b: int = _drag["body"]
	if b == 0:
		var d: float = (main.aim.origin - _drag["hand"]).dot(_drag["right"])
		if _drag["moved"] or absf(d) > START:
			_drag["moved"] = true
			goal = clampf(_drag["was"] + d / HAND, 0.0, MOST)
		return
	if _drag["moved"] or tip.distance_to(_drag["from"]) * _root.global_basis.x.length() > U.pull_start(START, reach):
		_drag["moved"] = true
		ways[b]["way"] = pulled(_drag["was"], tip - _drag["from"], amount, main.low)
		_place()

## The new way of a solid after a pull. keep: only the distance changes.
static func pulled(way: Vector3, move: Vector3, amount_: float, keep: bool) -> Vector3:
	if keep and way.length() > 0.001:
		var d := way.normalized()
		return d * maxf(0.0, way.length() + move.dot(d) / amount_)
	return way + move / amount_

func _over(b: int) -> void:
	if b == _hover:
		return
	_hover = b
	if b != 0:
		ui.tick(0.2)
	_show()

## The nearest solid on a ray, at its present position
func _find(from: Vector3, dir: Vector3) -> Dictionary:
	var out := {}
	for b: int in _nodes:
		var v: Vector3 = poses.get(b, Vector3.ZERO)
		var h: Dictionary = ui.cad.pick_ray(b, from - v, dir)
		if not h.is_empty():
			var p: Vector3 = (h["position"] as Vector3) + v
			if out.is_empty() or from.distance_to(p) < out["t"]:
				out = {"body": b, "p": p, "t": from.distance_to(p)}
	return out

func _place() -> void:
	poses = Ways.places(ways, amount)
	for b: int in poses:
		_nodes[b].position = poses[b]
	_draw()

func _show() -> void:
	for b: int in _nodes:
		var c: Color = ui.part.color_of(b)
		c = c.lightened(0.15) if b == _hover else c
		if not _mats.has(c):
			var m := StandardMaterial3D.new()
			m.albedo_color = c
			m.roughness = 0.55
			_mats[c] = m
		_nodes[b].material_override = _mats[c]

## A thin line from the place of each solid on the solid that holds it, to its present position
func _draw() -> void:
	var r := U.Ribbons3.new()
	r.eye = _root.global_transform.affine_inverse() * ui.eye()
	for b: int in poses:
		var way: Vector3 = ways[b]["way"] * amount
		if way.length() > 0.5:
			var c: Vector3 = _nodes[b].mesh.get_aabb().get_center() + poses[b]
			r.seg3(c - way, c, 0.002, C_WAY)
	r.commit(_lines)
