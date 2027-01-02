# SPDX-License-Identifier: LGPL-2.1-or-later
# The points of a pipe in space: the user adds, pulls and removes them. The part editor uses this for "Pipe" and "Change points".
extends "solid_tool.gd"

const REACH := 0.12          # In free space, a new point is at this distance from the hand, in metres.
const NEAR := 0.02           # The pointer selects a point of the pipe in this angle.
const AXES := [Vector3.RIGHT, Vector3.UP, Vector3.BACK]

## Each point: p (position), send (the data for the core), on ("" or the element of a solid that it follows)
var points: Array[Dictionary] = []
var smooth := false
var changes := false         # A finished pipe. The user can also put a point between two points.
var bend := "0"
var held := -1               # The point that the user pulls
var error := ""
var _undo: Array = []
var _from := {}              # The point and the pointer at the start of a pull
var _normal := Vector3.ZERO  # The normal of the face where the pipe starts
var _line := PackedVector3Array()
var _key := []

func clear() -> void:
	points.clear()
	_undo.clear()
	_key = []
	_line = PackedVector3Array()
	smooth = false
	changes = false
	bend = "0"
	held = -1
	error = ""
	_normal = Vector3.ZERO

## Gets the points of a finished pipe. Call this before the model shows the solid without the pipe.
func open(f: Dictionary) -> bool:
	clear()
	var r: Dictionary = part.ui.cad.exec({"cmd": "pipe.line", "feature": int(f["id"])})
	if not r.get("ok", false):
		part.ui.toast(str(r.get("error", "")), true)
		return false
	for i: int in r["points"].size():
		points.append({"p": U.v3(r["points"][i]["p"]), "send": {"keep": i}, "on": r["points"][i]["on"]})
	smooth = f.get("smooth", false)
	bend = str(f.get("bend", "0"))
	changes = true
	return true

## The section has the sizes. Only corners need a radius.
func skips(step: String, data: Dictionary) -> bool:
	return step in ["diameter", "wall"] and data.has("sketch") or step == "bend" and (smooth or points.size() < 3)

func sends() -> Array:
	return points.map(func(q: Dictionary) -> Variant: return q["send"])

static func at(p: Vector3) -> Dictionary:
	var q := p.snappedf(1e-5)
	return {"p": q, "send": [q.x, q.y, q.z], "on": ""}

func _grid() -> float:
	return U.grid_step(part.ui.view.mm())

# --- Pointer ---

## The element below the pointer: a point of the pipe, its line, or a new position.
func find(o: Vector3, d: Vector3, lock: bool) -> Variant:
	if held >= 0:
		return _pulled(o, d, lock)
	if not lock:
		var best := NEAR
		var n := -1
		for i in points.size():
			var a := d.angle_to((points[i]["p"] as Vector3) - o)
			if a < best:
				best = a
				n = i
		if n >= 0:
			return {"kind": "pipe", "point": n, "p": points[n]["p"], "text": "Point %d" % (n + 1)}
		if changes:
			var l: Variant = _on_line(o, d)
			if l != null:
				return l
	var q := _position(o, d, null)
	if lock and not points.is_empty():
		q = _locked(o, d, q, points[_end(q["p"])]["p"])
	return q.merged({"kind": "pipe"})

## The position below the pointer: an element of a solid, a surface, or a position before the hand. depth: the distance along the ray in free space
func _position(o: Vector3, d: Vector3, depth: Variant) -> Dictionary:
	var hit: Dictionary = part.pick._find_body(o, d)
	var s: Dictionary = part.pick._snap_point(o, d, hit)
	if not s.is_empty():
		var out := at(s["p"])
		out["text"] = s["text"]
		out["snap"] = true
		var kind: String = {"Corner": "corner", "Centre of the round edge": "center"}.get(s["text"], "")
		if kind != "" and int(s["body"]) != 0:   # This point follows the solid.
			out["send"] = {kind: U.arr3(s["p"]), "body": int(s["body"])}
			out["on"] = kind
		if s.has("datum"):   # The pipe follows the construction point.
			out["send"] = {"datum": s["datum"]}
			out["on"] = "construction point"
		if not hit.is_empty():
			out["normal"] = hit["normal"]
		return out
	if depth == null and not hit.is_empty():
		var out := at((hit["p"] as Vector3).snappedf(_grid()))
		out["normal"] = hit["normal"]
		return out
	return at((o + d * (float(depth) if depth != null else REACH / part.ui.view.mm())).snappedf(_grid()))

func _pulled(o: Vector3, d: Vector3, lock: bool) -> Dictionary:
	var was: Dictionary = _from["point"]
	if not _from["moves"] and d.angle_to(_from["d"]) < 0.006 and o.distance_to(_from["o"]) * part.ui.view.mm() < 0.004:   # A short pull of the trigger does not move the point.
		return was.merged({"kind": "pipe"})
	_from["moves"] = true
	var q := _position(o, d, _from["depth"])
	if lock:
		q = _locked(o, d, q, was["p"])
	return q.merged({"kind": "pipe"})

## Hold A: the next part is parallel to an axis, or perpendicular to the face where the pipe starts.
func _locked(o: Vector3, d: Vector3, q: Dictionary, base: Vector3) -> Dictionary:
	var best := INF
	var out := q
	var dirs: Array = AXES.duplicate()
	if _normal != Vector3.ZERO and base.is_equal_approx(points[0]["p"]) and not dirs.any(func(a: Vector3) -> bool: return absf(a.dot(_normal)) > 0.9999):
		dirs.append(_normal)
	for a: Vector3 in dirs:
		var t := ((q["p"] as Vector3) - base).dot(a)   # An exact point gives the length.
		if not q.get("snap", false):
			var c := a.dot(d)
			if absf(c) > 0.98:
				continue
			var w := base - o
			t = snappedf((c * d.dot(w) - a.dot(w)) / (1.0 - c * c), _grid())
		var p := base + a * t
		var far := p.distance_to(q["p"]) if q.get("snap", false) else d.angle_to(p - o)
		if far < best and absf(t) > 1e-3:
			best = far
			out = at(p)
			out["text"] = "Parallel to %s" % "XYZ"[dirs.find(a)] if a in AXES else "Perpendicular to the face"
			out["axis"] = a
	return out

## The end of the pipe that gets a new point. Only a finished pipe can grow at its start.
func _end(p: Vector3) -> int:
	return 0 if changes and p.distance_to(points[0]["p"]) < p.distance_to(points[-1]["p"]) else points.size() - 1

## A position on the line of the pipe, with the number of the point after it
func _on_line(o: Vector3, d: Vector3) -> Variant:
	var best := NEAR * 0.7
	var out: Variant = null
	for i in range(1, _line.size()):
		var s := Geometry3D.get_closest_points_between_segments(_line[i - 1], _line[i], o, o + d * 1e5)
		var a := d.angle_to(s[0] - o)
		if a < best:
			best = a
			out = s[0]
	if out == null:
		return null
	var n := 1
	var low := INF
	for i in range(1, points.size()):   # The line is between the two points that give the smallest detour.
		var a: Vector3 = points[i - 1]["p"]
		var b: Vector3 = points[i]["p"]
		var more: float = (out as Vector3).distance_to(a) + (out as Vector3).distance_to(b) - a.distance_to(b)
		if more < low:
			low = more
			n = i
	return at(out).merged({"kind": "pipe", "before": n, "text": "New point"})

# --- Changes ---

func _keep() -> void:
	_undo.append([points.duplicate(), _normal])

## The user pulls the trigger.
func take(h: Dictionary, o: Vector3, d: Vector3) -> void:
	var n := -1
	if h.has("point"):
		n = h["point"]
		_keep()
	else:
		if points.size() >= 200:
			part.ui.toast("A pipe can have 200 points or less.", true)
			return
		_keep()
		var q := {"p": h["p"], "send": h["send"], "on": h["on"]}
		if h.has("before"):
			n = h["before"]
			points.insert(n, q)
		elif not points.is_empty() and _end(h["p"]) == 0 and points.size() > 1:
			points.push_front(q)
			_normal = h.get("normal", Vector3.ZERO)
		else:
			if points.is_empty():
				_normal = h.get("normal", Vector3.ZERO)
			points.append(q)
	if n >= 0:
		held = n
		_from = {"point": points[n], "o": o, "d": d, "depth": (points[n]["p"] as Vector3).distance_to(o), "moves": false}
	part.ui.tick(0.4)

## Each frame, with the element below the pointer
func update(main: Variant, h: Variant) -> void:
	if held < 0:
		return
	if h != null and h.has("send"):
		points[held] = {"p": h["p"], "send": h["send"], "on": h["on"]}
	if not main.trigger_held:
		if not _from["moves"] and points == _undo[-1][0]:   # The user did not change a point.
			_undo.pop_back()
		held = -1

func turn() -> void:
	smooth = not smooth
	part.ui.toast("Smooth curve" if smooth else "Straight parts with round corners")
	part.ui.tick(0.3)

func remove(n: int) -> void:
	if changes and points.size() <= 2:
		part.ui.toast("A pipe needs two points or more.", true)
		return
	_keep()
	points.remove_at(n)
	part.ui.tick(0.4)

## B: the last change goes away. Gives false if there is no change.
func back() -> bool:
	held = -1
	if _undo.is_empty():
		return false
	var l: Array = _undo.pop_back()
	points = l[0]
	_normal = l[1]
	part.ui.tick(0.3)
	return true

# --- Display ---

## Gets the line from the core, if a point changed.
func _calculate(h: Variant) -> void:
	var l: Array = points.map(func(q: Dictionary) -> Array: return U.arr3(q["p"]))
	if h != null and held < 0 and not h.has("point") and not h.has("before"):
		if not points.is_empty() and points.size() > 1 and _end(h["p"]) == 0:
			l.push_front(U.arr3(h["p"]))
		elif points.is_empty() or (h["p"] as Vector3).distance_to(points[-1]["p"]) > 1e-3:
			l.append(U.arr3(h["p"]))
	var key := [l, smooth, bend]
	if key == _key:
		return
	_key = key
	error = ""
	_line = PackedVector3Array()
	if l.size() < 2:
		return
	var r: Dictionary = part.ui.cad.exec({"cmd": "pipe.line", "points": l, "smooth": smooth, "bend": bend})
	error = str(r.get("error", ""))
	for p: Array in r.get("line", []):
		_line.append(U.v3(p))

func draw(r: U.Ribbons3, h: Variant, w: float) -> Dictionary:
	_calculate(h)
	r.path3(_line, w * 2.0, U.C_BAD if error != "" else U.C_ACCENT)
	for i in points.size():
		r.dot3(points[i]["p"], w * (4.5 if h != null and (h.get("point", -1) == i or held == i) else 3.0), U.C_SNAP if points[i]["on"] != "" else U.C_ACCENT)
	if h == null:
		return {"text": error} if error != "" else {}
	var p: Vector3 = h["p"]
	r.dot3(p, w * 3.5, U.C_SNAP if h.has("text") else Color.WHITE)
	if h.has("axis"):
		var a: Vector3 = h["axis"] * p.distance_to(r.eye) * 0.15
		r.seg3(p - a, p + a, w * 0.7, U.C_SNAP)
	var info: Array = [h["text"]] if h.has("text") else []
	info.append("%s, %s, %s" % [U.length(p.x), U.length(p.y), U.length(p.z)])
	if not points.is_empty() and held < 0 and not h.has("point") and not h.has("before"):
		info.append("Length %s" % U.length(p.distance_to(points[_end(p)]["p"])))
	if error != "":
		info.append(error)
	return {"at": p, "text": "\n".join(info)}

# --- Functions of solid_tool.gd ---

func question(step: String) -> Array:
	return ["Diameter of the pipe", "5", "mm"] if step == "diameter" else []

func next(step: String) -> bool:
	if step != "way":
		return false
	if points.size() < 2:
		part.ui.toast("A pipe needs two points or more.", true)
	elif part.tool == "edit_points":
		# The state gets show_before = 0 after a correct change. Then load_state() stops this tool.
		if part.ui.exec({"cmd": "feature.edit", "feature": part.data["feature"], "points": sends(), "smooth": smooth}).get("ok", false):
			part.ui.toast("The pipe uses the new points.")
			part.ui.tick(0.6)
	else:
		part.data["points"] = sends()
		part.data["smooth"] = smooth
		part._advance()
	return true

func how(step: String, text: String) -> String:
	if step != "way":
		return text
	if changes:
		text = "Pull a point to move it, or pull the trigger on the line for a new point. Push the thumbstick in on a point to remove it, or in a free place to accept."
	elif points.is_empty():
		text = "Pull the trigger at the first point."
	elif points.size() > 1:
		text = "%d points. Push the thumbstick in to complete the path. B removes the last point." % points.size()
	return "%s  Hold A: along an axis.  Thumbstick left or right: %s." % [text, "smooth curve" if smooth else "straight parts"]

func control(main: Variant, o: Vector3, d: Vector3, can_point: bool, pulls: bool) -> bool:
	if part.want() != "way":
		return false
	var h: Variant = part.hover
	if can_point and main.trigger_down and not pulls and h != null:
		take(h, o, d)
	if can_point and main.step.x != 0 and held < 0:
		turn()
	update(main, h if can_point else null)
	if can_point and main.click_down and held < 0:
		if h != null and h.has("point") and (changes or h["point"] < points.size() - 1):
			remove(h["point"])
		else:
			part.next()
	return true

func preview(r: U.Ribbons3, w: float) -> Dictionary:
	var q := draw(r, part.hover if part.want() == "way" else null, w)
	if q.has("text") and not q.has("at"):
		q["at"] = points[-1]["p"]
	return q

func command(_tool: String, d: Dictionary, op: String) -> void:
	d["type"] = "pipe"
	d["op"] = op
