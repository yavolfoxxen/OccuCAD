# SPDX-License-Identifier: LGPL-2.1-or-later
# The automatic movement of a joint ("Play"), and the stop at a contact. joint_editor.gd uses it.
# The stop tries each position before the user sees it: the core looks for the contacts on its own thread, and the answer comes some frames later.
# If there is a contact, the next try is in the middle between this position and the last one without a contact.
extends RefCounted

const FINE := 0.05             # Millimetres. The distance to the contact is less than this.
const TIME := 3.0              # Seconds for one way

var ed: RefCounted             # joint_editor.gd
var stop := false              # Stop at a contact
var time := TIME
var playing := 0               # The joint that moves automatically, or 0
var found := {}                # Joint -> [least, most]: the values where it stopped at a contact, NAN if it did not
var blocked := false           # The last target is behind a contact.
var _way := 1.0                # Direction of the movement
var _from := 0.0
var _to := 0.0
var _phase := 0.0
var _goal: Array = []          # [joint, angle, distance] that the hand or "Play" wants
var _free: Array = []          # [angle, distance] of the last position without a contact
var _wall: Array = []          # The nearest known position with a contact, or []
var _try: Array = []           # The position that the core examines: [angle, distance, values, poses]
var _serial := -1
var _old: Array = []           # Pairs of solids that touch before the movement. They do not stop it.

func clear() -> void:
	playing = 0
	found = {}
	rest()

## The movement ends. The solids stay at the last position without a contact.
func rest() -> void:
	_goal = []
	_free = []
	_wall = []
	_try = []
	blocked = false

## The user releases the solid. It then goes only to the contact, if there is one.
func let_go() -> void:
	if _wall.is_empty():
		rest()

# --- The stop at a contact ---

## The largest movement of a point of the solid, in mm, for one unit of [degrees, mm]
func _lever(j: Dictionary) -> Vector2:
	var at := Vector3(j["at"][0], j["at"][1], j["at"][2])
	var dir := Vector3(j["dir"][0], j["dir"][1], j["dir"][2]).normalized()
	var b: AABB = ed.ui.part.bodies[int(j["body"])]["mesh"].get_aabb()
	var far := 0.0
	for i in 8:
		var v := b.get_endpoint(i) - at
		far = maxf(far, (v - dir * v.dot(dir)).length())
	return Vector2(deg_to_rad(maxf(far, 0.1)), 1.0)

## One try must not go through a solid. Half of the smallest side of all solids is safe.
func _step() -> float:
	var out := 10.0
	for b: int in ed._solids():
		var s: Vector3 = ed.ui.part.bodies[b]["mesh"].get_aabb().size
		out = minf(out, s[s.min_axis_index()] * 0.5)
	return maxf(out, 0.5)

func _length(j: Dictionary, a: Array, b: Array) -> float:
	var l := _lever(j)
	return maxf(absf(a[0] - b[0]) * l.x, absf(a[1] - b[1]) * l.y)

## The hand or "Play" wants this position.
func want(joint: int, angle: float, distance: float) -> void:
	if _goal.is_empty() or _goal[0] != joint or _free.is_empty():
		rest()
		_free = ed.value_of(joint).duplicate()
		_old = ed.touching.duplicate(true)
	if _goal != [joint, angle, distance]:
		_goal = [joint, angle, distance]
		_wall = []

## Continues to the goal. Gives true if the position changed.
func advance() -> bool:
	if _goal.is_empty():
		return false
	var j: Dictionary = ed.of(_goal[0])
	if j.is_empty() or j["gone"]:
		rest()
		return false
	var moved := false
	if not _try.is_empty():
		var r: Dictionary = ed.ui.cad.exec({"cmd": "touch.state"})
		if r["running"] or int(r["serial"]) == _serial:
			return false
		var at := [_try[0], _try[1]]
		if r["pairs"].any(func(p: Array) -> bool: return not _has(_old, p)):
			_wall = at
		else:
			moved = _free != at
			_free = at
			if moved:
				blocked = false
				ed.touching = r["pairs"]
				ed.take(_try[2], _try[3])
		_try = []
	var to := [_goal[1], _goal[2]] if _wall.is_empty() else [(_free[0] + _wall[0]) / 2.0, (_free[1] + _wall[1]) / 2.0]
	var l := _length(j, _free, to)
	if not _wall.is_empty() and l * 2.0 <= FINE:
		if not blocked:
			blocked = true
			ed.ui.tick(0.6)
		return moved
	if l < 1e-6:
		return moved
	var k := minf(1.0, _step() / l)
	_send([lerpf(_free[0], to[0], k), lerpf(_free[1], to[1], k)])
	return moved

static func _has(l: Array, p: Array) -> bool:
	return l.any(func(q: Array) -> bool: return int(q[0]) == int(p[0]) and int(q[1]) == int(p[1]) or int(q[0]) == int(p[1]) and int(q[1]) == int(p[0]))

func _send(at: Array) -> void:
	_serial = int(ed.ui.cad.exec({"cmd": "touch.state"})["serial"])
	var r: Dictionary = ed.ui.cad.exec({"cmd": "joint.move", "values": ed.values, "touch": true, "joint": _goal[0], "angle": at[0], "distance": at[1]})
	if not r.get("ok", false):
		rest()
		return
	var v: Array = r["values"].get(str(_goal[0]), [0.0, 0.0])   # The limits of the joints can change the values.
	if _length(ed.of(_goal[0]), v, _free) < 1e-6:   # At a limit. There is nothing to wait for.
		_goal = [_goal[0], v[0], v[1]]
		_wall = []
		return
	_try = [v[0], v[1], r["values"], r["poses"]]

# --- "Play" ---

func play(joint: int) -> void:
	rest()
	playing = joint
	var j: Dictionary = ed.of(joint)
	var turns: bool = j["kind"] != "slide"
	var l: Array = j.get("angle" if turns else "distance", [])
	var most: float = 180.0 if turns else ed.bounds().get_longest_axis_size()
	_from = l[0] if not l.is_empty() else -most
	_to = l[1] if not l.is_empty() else most
	_way = 1.0
	_phase = clampf((ed.value_of(joint)[0 if turns else 1] - _from) / maxf(_to - _from, 1e-6), 0.0, 1.0)
	found[joint] = [NAN, NAN]

## Full turns without limits do not go back.
func _round() -> bool:
	var j: Dictionary = ed.of(playing)
	return not stop and j["kind"] != "slide" and not j.has("angle")

## Call in each frame. Gives true if the position changed.
func update(dt: float) -> bool:
	if playing == 0:
		return stop and advance()
	var j: Dictionary = ed.of(playing)
	if j.is_empty() or j["gone"]:
		playing = 0
		return false
	var i := 1 if j["kind"] == "slide" else 0
	if stop and not _goal.is_empty():   # The goal waits for the solid.
		var moved := advance()
		if blocked:
			found[playing][1 if _way > 0.0 else 0] = _free[i]
			_phase = (_free[i] - _from) / maxf(_to - _from, 1e-6)
			_way = -_way
			blocked = false
			_goal = []
			return moved
		if absf(_free[i] - _goal[i + 1]) * _lever(j)[i] > FINE:
			return moved
	_phase += _way * dt / time
	if _round():
		_phase = fposmod(_phase, 1.0)
	elif _phase >= 1.0 or _phase <= 0.0:
		_phase = clampf(_phase, 0.0, 1.0)
		_way = -_way
	var v: Array = ed.value_of(playing).duplicate()
	v[i] = lerpf(_from, _to, _phase)
	if stop:
		want(playing, v[0], v[1])
		return advance()
	ed._move({"joint": playing, "angle": v[0], "distance": v[1]})
	return true

## Where the solid stopped at a contact, or ""
func result(joint: int) -> String:
	var l: Array = found.get(joint, [NAN, NAN])
	var show_ := func(v: float) -> String: return ed.amount_text(ed.of(joint), v)
	if not is_nan(l[0]) and not is_nan(l[1]):
		return "No contact from %s to %s." % [show_.call(l[0]), show_.call(l[1])]
	return "" if is_nan(l[0]) and is_nan(l[1]) else "Contact at %s." % show_.call(l[1] if is_nan(l[0]) else l[0])
