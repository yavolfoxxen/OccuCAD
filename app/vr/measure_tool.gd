# SPDX-License-Identifier: LGPL-2.1-or-later
# "Measure": each pull of the trigger sets an end: a corner, a middle, a centre, a point of a surface, a face or an edge.
# Two ends give the distance, also along X, Y and Z. Three points give the angle at the second one. The part does not change.
extends "solid_tool.gd"

const COLORS := {"X": U.C_BAD, "Y": U.C_FULL, "Z": U.C_FREE}

var _free := false          # The pointer sets a point of the surface, not a full face or edge.
var _of := []               # The ends of `_last`
var _last := {}             # {text, lines: pairs of points, value: as part.measured()}

func clear() -> void:
	_free = false
	_of = []
	_last = {}
	if part.tool == "measure_part":   # The selected faces and edges are the first ends.
		part.picks.assign(part.sel.filter(func(s: Dictionary) -> bool: return s["kind"] in ["face", "edge"]).slice(-2))

func control(main: Variant, _o: Vector3, _d: Vector3, can_point: bool, pulls: bool) -> bool:
	if can_point and main.step.y != 0:
		turn()
	if can_point and main.trigger_down and not pulls and part.hover != null:
		add(part.hover)
	if main.low_down or main.click_down:
		next("")
	return true

func turn() -> void:
	_free = not _free
	part.ui.toast("Points of the surface" if _free else "Corners, edges and faces")
	part.ui.tick(0.3)

## The end below the pointer, or null. o, d: the ray in the axes of the part
func find(o: Vector3, d: Vector3) -> Variant:
	var hit: Dictionary = part.pick._find_body(o, d)
	var q: Dictionary = part.pick._snap_point(o, d, hit)
	if not q.is_empty():
		return {"kind": "at", "body": q["body"], "p": q["p"], "text": q["text"]}
	if _free:
		return null if hit.is_empty() else {"kind": "at", "body": hit["body"], "p": hit["p"], "text": "Point of the surface"}
	var e: Variant = part.pick._find_edge(o, d, 0)
	return e if e != null else null if hit.is_empty() else part.pick._face_of(hit)

## A third end is only for an angle between points. In other cases, it starts a new measurement.
func add(h: Dictionary) -> void:
	var l: Array = part.picks
	if l.size() > 2 or l.size() == 2 and not (l + [h]).all(func(s: Dictionary) -> bool: return s["kind"] == "at"):
		l.clear()
	if not l.is_empty() and part._same(l[-1], h) and (h["kind"] != "at" or (l[-1]["p"] as Vector3).is_equal_approx(h["p"])):
		l.pop_back()   # The same end again removes it.
	else:
		l.append(h)
	part.ui.tick(0.4)

func next(_step: String) -> bool:
	part.picks.clear()
	return true

func how(_step: String, _text: String) -> String:
	var r := result()
	if r.is_empty():
		return "Pull the trigger at a corner, an edge or a face. Thumbstick up or down: %s." % ("points of the surface" if not _free else "full faces and edges")
	var more := ""
	match part.picks.size():
		1:
			more = "Select the second end."
		2:
			more = "For an angle, select a third point. A: start again." if part.picks.all(func(s: Dictionary) -> bool: return s["kind"] == "at") else "A: start again."
		_:
			more = "A: start again."
	return "%s. %s" % [r["text"], more]

func preview(r: U.Ribbons3, w: float) -> Dictionary:
	for s: Dictionary in part.picks:
		if s["kind"] == "at":
			r.dot3(s["p"], w * 3.5, U.C_ACCENT)
	var h: Variant = part.hover
	if h != null and h["kind"] == "at":
		r.dot3(h["p"], w * 3.5, Color.WHITE)
	var m := result()
	for l: Array in m.get("lines", []):
		r.seg3(l[0], l[1], w * (1.6 if l[2] == U.C_SNAP else 1.0), l[2])
	if part.picks.size() > 1 and m.has("at"):
		return {"text": str(m["text"]).replace(". ", "\n"), "at": m["at"]}
	return {"text": h["text"], "at": h["p"]} if h != null and h["kind"] == "at" else {}

## Name and value for "Make variable", or []
func measured() -> Array:
	return result().get("value", [])

## The core measures only one time for the same ends.
func result() -> Dictionary:
	if _of != part.picks:
		_of = part.picks.duplicate()
		_last = _measure(_of)
	return _last

func _measure(l: Array) -> Dictionary:
	if l.is_empty():
		return {}
	if l.size() == 1:
		if l[0]["kind"] == "at":
			var p: Vector3 = l[0]["p"]
			return {"text": "%s: X %s, Y %s, Z %s" % [l[0]["text"], U.length(p.x, 2), U.length(p.y, 2), U.length(p.z, 2)]}
		return {"text": part.sizes.facts_of([l[0]]), "value": part.sizes.value_of([l[0]])}
	if l.size() == 3:
		var a: Vector3 = l[0]["p"] - l[1]["p"]
		var b: Vector3 = l[2]["p"] - l[1]["p"]
		if a.length() < 1e-6 or b.length() < 1e-6:
			return {"text": "Two points are at the same position"}
		var angle := rad_to_deg(a.angle_to(b))
		return {"text": "Angle %s\u00b0" % U.num(angle, 2), "value": ["angle", angle], "at": l[1]["p"], "lines": [[l[1]["p"], l[0]["p"], U.C_SNAP], [l[1]["p"], l[2]["p"], U.C_SNAP]]}
	var points: int = l.filter(func(s: Dictionary) -> bool: return s["kind"] == "at").size()
	if points == 2:
		return _line(l[0]["p"], l[1]["p"], "Distance")
	if points == 1:
		var i := 0 if l[0]["kind"] == "at" else 1
		var q := _nearest(l[i]["p"], l[1 - i])
		return {"text": "The app cannot measure these two ends. Use a flat face, an edge or two points"} if q.is_empty() else _line(l[i]["p"], q["p"], q["text"])
	var m: Dictionary = part.sizes.between(l[0], l[1])
	if m.is_empty():
		return {"text": "The app cannot measure these two ends"}
	var ends: Array = m.get("center_points", m["points"])
	var out := _line(U.v3(ends[0]), U.v3(ends[1]), "From the centre" if m.has("centers") else "Shortest distance")
	if m.has("centers"):
		out["text"] += ". Shortest distance %s" % U.length(m["distance"], 2)
	if m.has("angle"):
		out["text"] += ". Parallel" if absf(m["angle"]) < 0.005 else ". Angle %s\u00b0" % U.num(m["angle"], 2)
		if float(m["distance"]) < 1e-6 and not m.has("centers"):
			out["value"] = ["angle", float(m["angle"])]
	return out

## The distance between two points, with its parts along X, Y and Z
func _line(a: Vector3, b: Vector3, name_: String) -> Dictionary:
	var d := b - a
	var out := {"text": "%s %s" % [name_, U.length(d.length(), 2)], "at": (a + b) * 0.5, "lines": [[a, b, U.C_SNAP]], "value": ["distance", d.length()] if d.length() > 1e-6 else []}
	var parts := []
	var from := a
	for i in 3:
		if absf(d[i]) < 0.005:
			continue
		var to := from
		to[i] = b[i]
		out["lines"].append([from, to, COLORS["XYZ"[i]]])
		parts.append("%s %s" % ["XYZ"[i], U.length(absf(d[i]), 2)])
		from = to
	if parts.size() > 1:   # A line along one axis has only one value.
		out["text"] += ". " + ", ".join(parts)
	else:
		out["lines"].resize(1)
	return out

## The nearest point of a flat face or an edge: {p, text}, or {} if the face is not flat.
func _nearest(p: Vector3, s: Dictionary) -> Dictionary:
	if s["kind"] == "edge":   # An edge is a line of short straight parts.
		var best := INF
		var out := {}
		var l: PackedVector3Array = part.ui.cad.edge_points(s["body"], s["n"])
		for i in l.size() - 1:
			var q := Geometry3D.get_closest_point_to_segment(p, l[i], l[i + 1])
			if q.distance_to(p) < best:
				best = q.distance_to(p)
				out = {"p": q, "text": "Distance from the edge" if l.size() == 2 else "Distance from the edge, approximately"}
		return out
	var r: Dictionary = part.ui.cad.exec({"cmd": "face_info", "body": s["body"], "face": s["n"]})
	if not r.get("planar", false):
		return {}
	var n := U.v3(r["normal"]).normalized()
	return {"p": p - n * (p - U.v3(r["origin"])).dot(n), "text": "Distance from the plane of the face"}
