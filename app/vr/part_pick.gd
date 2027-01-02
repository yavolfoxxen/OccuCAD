# SPDX-License-Identifier: LGPL-2.1-or-later
# Finds the element of the part on the line of the pointer: a solid, a face, an edge, a corner, a sketch or a plane.
# It does not change the part. A new kind of step for a tool needs a line in _find().
extends RefCounted

const U := preload("util.gd")
const SketchView := preload("sketch_view.gd")

var ui: Node3D
var part: RefCounted
var _hit := {}               # The solid below the pointer.
var _flat := {}              # The last flat face below the pointer, with the points that a hole can use.
var _deep := {}              # The element that the thumbstick selected, also behind other elements.
var _spots := {}             # The last flat face below the pointer, and its centres, for a position.
var _axes := {}              # [solid, "edge" or "face", number] -> true if a pattern can use it as an axis. Empty after a change.
var _pipes := {}             # [solid, face] -> the pipe that made the face, or 0. Empty after a change.
var _ahead := {}             # The plane that the element below the pointer gives.
var _ahead_key := ""

func _find(o: Vector3, d: Vector3) -> Variant:
	var w: String = part.want()
	match w:
		"copies":
			var i: int = part.copies.find(o, d)
			return {"kind": "copy", "n": i, "p": part.copies.place(i)} if i >= 0 else null
		"ends":
			return part.own[part.tool].find(o, d)
		"refs?":
			return part.datum.find(o, d)
		"way":
			return part.pipe.find(o, d, ui.main.low)
		"points":
			return _find_spot(o, d)
		"filled":   # A sketch on the face has priority.
			var h := _find_body(o, d)
			var s: Variant = _find_sketch(o, d, h.get("t", INF) + 0.5, true, true)
			if s != null or h.is_empty():
				return s
			var f := _face_of(h)
			return f if f["n"] > 0 and (_is_flat(f["body"], f["n"]) or _is_round(f["body"], f["n"])) else null
		"pin":
			return part.pins.find(int(part.data["feature"]), o, d)
		"sketch":
			return _find_sketch(o, d, INF, true, true)
		"path":   # An edge has priority over a sketch that a feature already uses, because this sketch is often on the same edge.
			var e: Variant = _find_edge(o, d, 0)
			var of := _find_pipe(o, d) if part.picks.is_empty() else {}
			if not of.is_empty():
				return of
			var s: Variant = _find_sketch(o, d, INF if e == null else (e["p"] as Vector3).distance_to(o) + 0.5, false)
			return e if s == null or e != null and (part._used.has(s["id"]) or not part.picks.is_empty()) else s
		"sketches?":
			return _find_sketch(o, d, INF, true)
		"sketch_any", "places":
			return _find_sketch(o, d, INF, true)
		"base":
			return _find_place(o, d)
		"line":
			return _find_line(o, d)
		"area?":
			return _find_area(o, d)
		"axis":
			var a: Variant = part.datums.find(o, d, ["axis"])
			a = a if a != null else _find_axis(o, d)
			return a if a != null else _find_round(o, d)
		"from":
			var h := _find_body(o, d)
			var q := _snap_point(o, d, h)
			if not q.is_empty() and int(q["body"]) != 0:
				return q.merged({"kind": "at"})
			return null if h.is_empty() else {"kind": "at", "body": h["body"], "p": (h["p"] as Vector3).snapped(Vector3.ONE * U.grid_step(ui.view.mm()))}
		"hinge":
			var a: Variant = _find_axis(o, d, part.PLANE_AXES[part.data["plane"]].keys()) if part.data.has("plane") else null
			return a if a != null else _find_edge(o, d, int(part.data.get("body", 0)))
		"hinge_edge":
			return _find_edge(o, d, 0)
		"corner", "corner1", "corner2", "corner3":
			return _find_corner(o, d, int(part.data.get("body", 0)))
		"at", "to":
			var h := _find_body(o, d)
			var top: bool = not h.is_empty() and (h["normal"] as Vector3).z > 0.7
			var q := _snap_point(o, d, h)
			if not q.is_empty():
				return q.merged({"kind": "at", "top": top, "body": int(h.get("body", 0))}, true)
			var p: Variant = h["p"] if not h.is_empty() else U.ray_plane(o, d, Vector3.ZERO, Vector3.BACK)
			if p == null or (p as Vector3).length() > 5000.0:
				return null
			return {"kind": "at", "body": int(h.get("body", 0)), "top": top, "p": (p as Vector3).snapped(Vector3.ONE * U.grid_step(ui.view.mm()))}
		"plane":
			var h := _find_body(o, d)
			# The base planes are visible through the solid. Thus they have priority for these tools.
			var only: bool = part.tool in ["mirror3d", "edit_plane", "far_sketch"]
			var far: float = INF if only else h.get("t", INF)
			var q: Variant = part.datums.find(o, d, ["plane"], far) if part.tool != "angle_sketch" else null
			var base: Variant = _find_plane(o, d, far if q == null else minf(far, (q["p"] as Vector3).distance_to(o) - 1e-3))
			if base != null or q != null:
				return base if base != null else q
			if h.is_empty() or part.tool == "far_sketch":
				return null
			var f := _face_of(h)
			return f if not part.tool in ["mirror3d", "edit_plane"] or (f["n"] > 0 and _is_flat(f["body"], f["n"])) else null
		"guide", "face2":
			var h := _find_body(o, d)
			var lines: bool = w == "guide" and part.tool in part.SKETCH_PLANES
			var q: Variant = _find_curve(o, d, h.get("t", INF) + 0.5) if lines else null
			if q != null:
				return q
			q = _find_edge(o, d, 0) if lines else null
			if q != null or h.is_empty():
				return q
			var f := _face_of(h)
			return f if lines or _is_flat(f["body"], f["n"]) else null
		"knife":
			var s: Variant = _find_sketch(o, d, INF, false)
			if s != null:
				return s
			var h := _find_body(o, d)
			var q: Variant = part.datums.find(o, d, ["plane"])
			if q == null:
				q = _find_plane(o, d, INF)   # The base planes are visible through the solid.
			if q != null:
				return q
			var f := _face_of(h) if not h.is_empty() else {}
			return f if not f.is_empty() and f["n"] > 0 and _is_flat(f["body"], f["n"]) else null
		"wrapped":
			var h := _find_body(o, d)
			var f := _face_of(h) if not h.is_empty() else {}
			return f if not f.is_empty() and f["n"] > 0 and _is_round(f["body"], f["n"]) else null
		"rim":
			var h := _find_body(o, d)
			var f := _face_of(h) if not h.is_empty() else {}
			return f if not f.is_empty() and f["n"] > 0 and _is_flat(f["body"], f["n"]) else null
		"body", "body2":
			var h := _find_body(o, d)
			return null if h.is_empty() else {"kind": "body", "body": h["body"], "p": h["p"]}
		"neutral":
			var h := _find_body(o, d)
			return null if h.is_empty() else _face_of(h)
		"pull":
			return _find_end(o, d) if part._to_face else null
		"":
			pass
	if w != "" and not w.ends_with("?") and not w in ["own", "other"]:
		return null
	var hit := _find_body(o, d)
	if w == "":   # The user can see an axis or a point through the solid, but the solid has priority. In front of it, a plane hides nothing.
		var q: Variant = part.datums.find(o, d, ["point", "axis", "plane"], hit.get("t", INF) + 0.5, true)
		if q != null:
			return q
	if w != "face?" and not hit.is_empty():
		var r: float = (hit["p"] as Vector3).distance_to(o) * 0.018
		var e := int(ui.cad.pick_edge(hit["body"], hit["p"], r))
		if e > 0:
			return {"kind": "edge", "body": hit["body"], "n": e, "p": hit["p"]}
	if hit.is_empty() and w != "face?":
		var e: Variant = _find_outer_edge(o, d)
		if e != null and not ui.section.hides(e["p"], int(e.get("body", 0))):
			return e
	if w == "":
		var s: Variant = _find_sketch(o, d, hit.get("t", INF) + 0.5, true)
		if s != null:
			return s
		if hit.is_empty():
			return part.datums.find(o, d, ["plane"])
	return null if hit.is_empty() else _face_of(hit)

func _find_body(o: Vector3, d: Vector3) -> Dictionary:
	var best := {}
	for id: int in part.bodies:
		if not part.bodies[id]["solid"]:
			continue
		for part_: Array in ui.section.spans(o, d, id):
			var h: Dictionary = ui.cad.pick_ray(id, o + d * part_[0], d)
			if h.is_empty():
				continue
			var t := (h["position"] as Vector3).distance_to(o)
			if t > part_[1]:
				continue
			if best.is_empty() or t < best["t"]:
				best = {"body": id, "t": t, "p": h["position"], "normal": h["normal"], "tri": int(h["triangle"]), "cut": part_[0] > 0.0}
			break
	# A cut surface hides the part behind it, and it is not a face of the solid.
	if not best.is_empty() and best["cut"] and _from_inside(best, d):
		best = {}
	_hit = best
	return best

## True if the ray comes to the face from the inside of the solid.
func _from_inside(h: Dictionary, d: Vector3) -> bool:
	return (h["normal"] as Vector3).dot(d) > 0.0   # The normal points out of the solid.

func _face_of(h: Dictionary) -> Dictionary:
	return {"kind": "face", "body": h["body"], "n": int(ui.cad.pick_face(h["body"], h["tri"])), "p": h["p"]}

## The pipe below the pointer, for the path of a sweep or a pattern. Its edges are not a useful path.
func _find_pipe(o: Vector3, d: Vector3) -> Dictionary:
	var hit := _find_body(o, d)
	if hit.is_empty() or not ui.state.get("features", []).any(func(f: Dictionary) -> bool: return f.get("type") == "pipe"):
		return {}
	var f := _face_of(hit)
	var key := [f["body"], f["n"]]
	if not _pipes.has(key):
		var id: int = part._made(f.duplicate()) if f["n"] > 0 else 0
		_pipes[key] = id if ui._feature(id).get("type") == "pipe" else 0
	return {} if _pipes[key] == 0 else f.merged({"id": _pipes[key]})

## An edge or a round face that gives the axis of a pattern.
func _find_round(o: Vector3, d: Vector3) -> Variant:
	var hit := _find_body(o, d)
	var e: Variant = _find_edge(o, d, 0)
	if e != null and _has_axis(e) and not ui.section.hides(e["p"], int(e.get("body", 0))):
		return e
	if hit.is_empty():
		return null
	var f := _face_of(hit)
	return f if _has_axis(f) else null

## A sketch with points, or a position on a flat face.
func _find_spot(o: Vector3, d: Vector3) -> Variant:
	var hit := _find_body(o, d)
	if hit.is_empty() and _flat.is_empty():
		return _find_sketch(o, d, INF, true)
	# A large closed sketch behind the solid must not hide the face. The user can still point to its lines.
	for near: bool in [true, false]:
		var s: Variant = _find_sketch(o, d, hit.get("t", INF) + 0.5 if near else INF, near)
		if s != null and not (part.sketches[s["id"]] as SketchView).hole_points().is_empty():
			return s
	if not hit.is_empty():
		var f := _face_of(hit)
		if [_flat.get("body"), _flat.get("n")] != [f["body"], f["n"]]:
			var r: Dictionary = ui.cad.exec({"cmd": "face_info", "body": f["body"], "face": f["n"]})
			if r.get("planar", false):
				_flat = {"body": f["body"], "n": f["n"], "frame": SketchView.frame(r), "origin": r["origin"], "normal": r["normal"], "xdir": r["xdir"],
					"centers": r["centers"].map(func(a: Array) -> Vector3: return U.v3(a))}
	if _flat.is_empty():
		return null
	var here: bool = not hit.is_empty() and _flat["body"] == hit["body"] and absf(((_flat["frame"] as Transform3D).affine_inverse() * (hit["p"] as Vector3)).z) < 1e-3
	# In an existing hole, the pointer does not touch the face. The centre of the hole must be available there too.
	var p: Variant = hit["p"] if here else U.ray_plane(o, d, _flat["frame"].origin, _flat["frame"].basis.z)
	if p == null:
		return null
	var best: Variant = null
	var limit := (p as Vector3).distance_to(o) * 0.03
	for q: Vector3 in _flat["centers"] + [_flat["frame"].origin]:
		if q.distance_to(p) < limit:
			limit = q.distance_to(p)
			best = q
	if best == null and not here:
		return null
	var local: Vector3 = (_flat["frame"] as Transform3D).affine_inverse() * ((best if best != null else p) as Vector3)
	var at := Vector2(local.x, local.y)
	if best == null:
		at = at.snappedf(U.grid_step(ui.view.mm()))
	var h := {"kind": "spot", "body": _flat["body"], "n": _flat["n"], "p": _flat["frame"] * Vector3(at.x, at.y, 0), "at": [at.x, at.y], "origin": _flat["origin"], "normal": _flat["normal"], "xdir": _flat["xdir"],
		"text": "%s, %s" % [U.length(at.x), U.length(at.y)] if best == null else "Centre of the face" if best == _flat["frame"].origin else "Centre of the round edge"}
	var back: Transform3D = (_flat["frame"] as Transform3D).affine_inverse()
	var exact: Vector3 = back * (p as Vector3)
	return part.places.change(h, Vector2(exact.x, exact.y)) if part.tool in part.HOLES else h

## Edge below the pointer. body: only this solid, or 0 for all solids.
func _find_edge(o: Vector3, d: Vector3, body: int) -> Variant:
	var hit := _find_body(o, d)
	var out: Variant = null
	if hit.is_empty():
		out = _find_outer_edge(o, d)
	else:
		var e := int(ui.cad.pick_edge(hit["body"], hit["p"], hit["t"] * 0.025))
		if e > 0:
			out = {"kind": "edge", "body": hit["body"], "n": e, "p": hit["p"]}
	return out if out != null and (body == 0 or out["body"] == body) else null

## Nearest visible corner to the pointer. body: only this solid, or 0 for all solids.
func _find_corner(o: Vector3, d: Vector3, body: int, limit: float = 0.05) -> Variant:
	var near: Array[Dictionary] = []
	for id: int in part.bodies:
		if (body != 0 and id != body) or not part.bodies[id]["solid"]:
			continue
		for p in _corners(id):
			var a := d.angle_to(p - o)
			if a < limit and not ui.section.hides(p, id):
				near.append({"kind": "corner", "body": id, "p": p, "a": a})
	near.sort_custom(func(x: Dictionary, y: Dictionary) -> bool: return x["a"] < y["a"])
	for c in near:
		var l: float = (c["p"] as Vector3).distance_to(o)
		var hits := _all_hits(o, ((c["p"] as Vector3) - o) / l)
		if hits.is_empty() or hits[0]["t"] > l * 0.995:
			return c
	return null

## Finds an edge at the outer line of a solid, where the ray goes immediately past the solid.
func _find_outer_edge(o: Vector3, d: Vector3) -> Variant:
	var best := 0.018
	var out: Variant = null
	for id: int in part.bodies:
		var b: Dictionary = part.bodies[id]
		if not b["solid"]:
			continue
		var box: AABB = (b["mesh"] as ArrayMesh).get_aabb()
		if box.grow(box.get_center().distance_to(o) * best).intersects_ray(o, d) == null:
			continue
		var h: Dictionary = ui.cad.pick_edge_ray(id, o, d, best)
		if h["edge"] > 0:
			best = h["angle"]
			out = {"kind": "edge", "body": id, "n": h["edge"], "p": h["point"]}
	return out

## With `closed_only`, a closed sketch has priority, also if an open sketch is nearer. An open sketch gets
## `open`: the tool does not highlight it, and a trigger pull gives the reason.
func _find_sketch(o: Vector3, d: Vector3, far: float, area: bool, closed_only: bool = false) -> Variant:
	var best: Variant = null
	var open: Variant = null
	var open_far := far
	for id: int in part.sketches:
		var v: SketchView = part.sketches[id]
		if not v.visible or id == int(part.data.get("sketch", 0)):
			continue
		var p: Variant = U.ray_plane(o, d, v.transform.origin, v.transform.basis.z)
		if p == null:
			continue
		var t := (p as Vector3).distance_to(o)
		var is_open := closed_only and not v.closed
		if t > (open_far if is_open else far):
			continue
		var l: Vector3 = v.transform.affine_inverse() * (p as Vector3)
		var q := Vector2(l.x, l.y)
		var on := area and v.closed and v.inside(q)
		for g: int in (v.lines if not on else {}):
			if v.lines[g].size() > 1 and v.distance(g, q, t * 0.02) < INF:
				on = true
				break
		for g: Dictionary in (v.points if not on else []):
			if v.types[g["geo"]] == "point" and (g["p"] as Vector2).distance_to(q) < t * 0.03:
				on = true
				break
		if on and is_open:
			open_far = t
			open = {"kind": "sketch", "id": id, "open": true}
		elif on:
			far = t
			best = {"kind": "sketch", "id": id}
	return best if best != null else open

## The area below the pointer
func _find_area(o: Vector3, d: Vector3) -> Variant:
	var id := int(part.data["sketch"])
	var v: SketchView = part.sketches[id]
	var p: Variant = U.ray_plane(o, d, v.transform.origin, v.transform.basis.z)
	if p == null:
		return null
	var l: Vector3 = v.transform.affine_inverse() * (p as Vector3)
	var i: int = part.area_pick._area_at(id, Vector2(l.x, l.y))
	return null if i < 0 else part.area_pick._area(id, i).merged({"p": p})

## A curve of a finished sketch, for a plane across it.
func _find_curve(o: Vector3, d: Vector3, far: float) -> Variant:
	var out: Variant = null
	for id: int in part.sketches:
		var v: SketchView = part.sketches[id]
		var p: Variant = U.ray_plane(o, d, v.transform.origin, v.transform.basis.z) if v.visible and id != int(part.data.get("sketch", 0)) else null
		if p == null or (p as Vector3).distance_to(o) > far:
			continue
		var l: Vector3 = v.transform.affine_inverse() * (p as Vector3)
		var best := (p as Vector3).distance_to(o) * 0.02
		for g: int in v.lines:
			var e := v.distance(g, Vector2(l.x, l.y), best) if v.lines[g].size() > 1 and not v.texts.has(g) else INF
			if e < best:
				best = e
				far = (p as Vector3).distance_to(o)
				out = {"kind": "curve", "id": id, "geo": g, "p": p}
	return out

func _find_line(o: Vector3, d: Vector3) -> Variant:
	var a: Variant = part.datums.find(o, d, ["axis"])
	if a != null:
		return a
	var v: SketchView = part.sketches[int(part.data["sketch"])]
	var p: Variant = U.ray_plane(o, d, v.transform.origin, v.transform.basis.z)
	if p == null:
		return null
	var l: Vector3 = v.transform.affine_inverse() * (p as Vector3)
	var q := Vector2(l.x, l.y)
	var best := (p as Vector3).distance_to(o) * 0.025
	var out: Variant = null
	for g: int in v.lines:
		if v.types[g] == "line":
			var e := v.distance(g, q, best)
			if e < best:
				best = e
				out = {"kind": "line", "geo": g}
	if out == null and minf(absf(q.x), absf(q.y)) < best:
		out = {"kind": "line", "geo": -1 if absf(q.y) < absf(q.x) else -2}
	return out

## A point of the sketch, for the first shape of a pattern.
func _find_place(o: Vector3, d: Vector3) -> Variant:
	var v: SketchView = part.sketches[int(part.data["sketch"])]
	var l := v.hole_places()
	var best := 0.04
	var out: Variant = null
	for g: int in l:
		var p: Vector3 = v.transform * Vector3(l[g].x, l[g].y, 0.0)
		var k := d.angle_to(p - o)
		if k < best:
			best = k
			out = {"kind": "place", "geo": g, "p": p}
	return out

func _find_axis(o: Vector3, d: Vector3, names: Array = part.AXES.keys()) -> Variant:
	var best := 0.04
	var out: Variant = null
	for a: String in names:
		var t := clampf(U.ray_axis(o, d, Vector3.ZERO, part.AXES[a]), -_axis_length(), _axis_length())
		var p: Vector3 = part.AXES[a] * t
		var k := d.angle_to(p - o)
		if k < best and absf(t) > _axis_length() * 0.08:
			best = k
			out = {"kind": "axis", "axis": a, "p": p}
	return out

func _axis_length() -> float:
	return 0.16 / ui.view.mm()

func _find_plane(o: Vector3, d: Vector3, far: float) -> Variant:
	var out: Variant = null
	for n: String in part.PLANES:
		var p: Variant = U.ray_plane(o, d, Vector3.ZERO, part.PLANES[n])
		if p == null:
			continue
		var c := _plane_corners(n)
		var v: Vector3 = p
		if maxf(absf(v.x), maxf(absf(v.y), absf(v.z))) <= maxf(c[2].x, maxf(c[2].y, c[2].z)) and v.distance_to(o) < far:
			far = v.distance_to(o)
			out = {"kind": "plane", "plane": n, "p": v}
	return out

func _plane_corners(n: String) -> PackedVector3Array:
	var s: float = 0.075 / ui.view.mm()
	var x := Vector3.RIGHT if n != "YZ" else Vector3.UP
	var y := Vector3.UP if n == "XY" else Vector3.BACK
	return PackedVector3Array([(-x - y) * s, (x - y) * s, (x + y) * s, (y - x) * s])

## Finds a flat face that the shape can stop at, and the length to it from the center of the sketch.
func _find_end(o: Vector3, d: Vector3) -> Variant:
	var hit := _find_body(o, d)
	var q: Variant = part.datums.find(o, d, ["plane"], hit.get("t", INF))
	if hit.is_empty() and q == null:
		return null
	var v: SketchView = part.sketches[int(part.data["sketch"])]
	var c: Vector2 = part.area_pick._centre(v)
	var n: Vector3 = v.transform.basis.z * part._way()
	var from: Vector3 = v.transform * Vector3(c.x, c.y, 0)
	var h: Dictionary = _face_of(hit) if q == null else q
	if q == null and h["n"] <= 0:
		return null
	if q == null and not _is_flat(h["body"], h["n"]):   # The core finds the exact end on a round face. This is the length at the pointer.
		h["round"] = true
		h["length"] = ((h["p"] as Vector3) - from).dot(n)
		return h
	var m: Vector3 = hit["normal"] if q == null else part.datums.item(q["id"])["frame"].basis.z
	if absf(n.dot(m)) < 1e-3:   # The face is parallel to the pull direction.
		return null
	var l: float = ((h["p"] as Vector3) - from).dot(m) / n.dot(m)
	if absf(l) < 1e-3 or absf(l) > 5000.0:
		return null
	h["length"] = l
	return h

## The nearest exact point to the pointer: a corner, the middle of an edge, or the centre of a face or of a round edge.
## hit: the solid below the pointer, or {}. Gives {p, text, body}, or {}.
func _snap_point(o: Vector3, d: Vector3, hit: Dictionary) -> Dictionary:
	var best := 0.015   # 15 mm at a distance of 1 m
	var out := {}
	var list: Array = []
	var c: Variant = _find_corner(o, d, 0, best)
	if c != null:
		list.append({"p": c["p"], "text": "Corner", "body": c["body"]})
	var built: Variant = part.datums.find(o, d, ["point"])
	if built != null:
		list.append({"p": built["p"], "text": "Construction point", "body": 0, "datum": built["id"]})
	if not hit.is_empty():
		var f := _face_of(hit)
		if f["n"] > 0 and [_spots.get("body"), _spots.get("n")] != [f["body"], f["n"]]:
			var r: Dictionary = ui.cad.exec({"cmd": "face_info", "body": f["body"], "face": f["n"]})
			if r.get("planar", false):   # In a hole, the last flat face stays. Thus the centre of the hole is available there.
				_spots = {"body": f["body"], "n": f["n"], "list": r["centers"].map(func(a: Array) -> Dictionary: return {"p": U.v3(a), "text": "Centre of the round edge", "body": f["body"]})
					+ [{"p": U.v3(r["origin"]), "text": "Centre of the face", "body": f["body"]}]}
	list.append_array(_spots.get("list", []))
	var e: Variant = _find_edge(o, d, 0)
	if e != null:
		var r: Dictionary = ui.cad.exec({"cmd": "edge_info", "body": e["body"], "edge": e["n"]})
		if r.has("middle") and not (r.get("kind", "") == "circle" and float(r["length"]) > TAU * float(r["radius"]) * 0.999):
			list.append({"p": U.v3(r["middle"]), "text": "Middle of the edge", "body": e["body"]})
	for q: Dictionary in list:
		var a := d.angle_to((q["p"] as Vector3) - o)
		if a < best and not ui.section.hides(q["p"], int(q.get("body", 0))):
			best = a
			out = q
	return out

## The ends of all edges that are not closed. The result stays until the solid changes.
func _corners(id: int) -> PackedVector3Array:
	var b: Dictionary = part.bodies[id]
	if not b.has("corners"):
		var all := {}
		var empty := 0
		var n := 0
		while empty < 8:   # Some edges have no line, for example at the pole of a sphere.
			n += 1
			var l: PackedVector3Array = ui.cad.edge_points(id, n)
			if l.is_empty():
				empty += 1
				continue
			empty = 0
			if l[0].distance_to(l[-1]) > 1e-4 or l.size() == 2:
				for p: Vector3 in [l[0], l[-1]]:
					all[p.snappedf(1e-4)] = p
		b["corners"] = PackedVector3Array(all.values())
	return b["corners"]

## The thumbstick goes through all elements on the ray, also through the elements that the solid hides.
## The element stays below the pointer until the pointer moves away from it.
func _go_behind(o: Vector3, d: Vector3, move: int) -> void:
	var w: String = part.want()
	if not _deep.is_empty() and (_deep["want"] != w or d.angle_to((_deep["item"]["p"] as Vector3) - o) > part.DEEP_ANGLE):
		_deep = {}
	if move != 0 and (w in ["", "face?", "edge?", "body", "body2", "axis", "own", "other"] or (w == "plane" and part.tool in ["mirror3d", "edit_plane"])):
		var list := _all_on_ray(o, d, w)
		if list.size() > 1:
			var i := 0
			var now: Variant = part.hover if _deep.is_empty() else _deep["item"]
			for k in list.size():
				if now != null and part._same(list[k], now):
					i = k
			i = posmod(i + move, list.size())
			_deep = {"item": list[i], "want": w, "text": "%d of %d" % [i + 1, list.size()]}
			ui.tick(0.3)
	if not _deep.is_empty():
		part.hover = _deep["item"]
		_hit = {}   # The pointer ends at the element, not at the surface before it.

## All elements on the ray that the current step can use. The nearest element is the first one.
func _all_on_ray(o: Vector3, d: Vector3, w: String) -> Array[Dictionary]:
	var out: Array[Dictionary] = []
	if part.hover != null and part.hover.has("p") and (part.hover["kind"] != "body" or w.begins_with("body")):
		out.append(part.hover)   # This is possibly an edge at the outer line, which the ray does not hit.
	var add := func(e: Dictionary) -> void:
		if not out.any(func(x: Dictionary) -> bool: return part._same(x, e)):
			out.append(e)
	if w == "plane":
		var q: Variant = _find_plane(o, d, INF)
		if q != null:
			add.call(q)
	for h: Dictionary in _all_hits(o, d):
		if w == "plane":
			var f := _face_of(h)
			if f["n"] > 0 and _is_flat(f["body"], f["n"]):
				add.call(f)
			continue
		if w.begins_with("body"):
			add.call({"kind": "body", "body": h["body"], "p": h["p"]})
			continue
		if w != "face?":
			var e := int(ui.cad.pick_edge(h["body"], h["p"], h["t"] * 0.018))
			if e > 0:
				add.call({"kind": "edge", "body": h["body"], "n": e, "p": h["p"]})
		if w != "edge?":
			var f := _face_of(h)
			if f["n"] > 0:
				add.call(f)
	if w == "axis":
		out = out.filter(func(e: Dictionary) -> bool: return e["kind"] == "axis" or _has_axis(e))
	return out

## All points where the ray goes through a visible surface, in sequence.
func _all_hits(o: Vector3, d: Vector3) -> Array[Dictionary]:
	var out: Array[Dictionary] = []
	for id: int in part.bodies:
		if not part.bodies[id]["solid"]:
			continue
		for part_: Array in ui.section.spans(o, d, id):
			var at: Vector3 = o + d * part_[0]
			for i in 64:
				var h: Dictionary = ui.cad.pick_ray(id, at, d)
				if h.is_empty():
					break
				var q: Vector3 = h["position"]
				var t := q.distance_to(o)
				if t > part_[1]:
					break
				out.append({"body": id, "t": t, "p": q, "normal": h["normal"], "tri": int(h["triangle"])})
				at = q + d * maxf(1e-3, t * 1e-5)
	out.sort_custom(func(a: Dictionary, b: Dictionary) -> bool: return a["t"] < b["t"])
	return out

## Edge, corner or face of a solid below the pointer, for the sketch editor.
func edge_at(main: Variant) -> Variant:
	var inv: Transform3D = ui.model.global_transform.affine_inverse()
	var o: Vector3 = inv * main.aim.origin
	var d: Vector3 = (inv.basis * -main.aim.basis.z).normalized()
	var corner: Variant = _find_corner(o, d, 0, 0.015)   # Near a corner, the corner has priority.
	if corner != null:
		return corner
	var hit := _find_body(o, d)
	if hit.is_empty():
		return _find_outer_edge(o, d)
	var e := int(ui.cad.pick_edge(hit["body"], hit["p"], (hit["p"] as Vector3).distance_to(o) * 0.025))
	if e > 0:
		return {"kind": "edge", "body": hit["body"], "n": e, "p": hit["p"]}
	var f := _face_of(hit)
	return f if f["n"] > 0 else null

## The numbers of all edges of a face. The result stays until the solid changes.
func edges_of(body: int, face: int) -> Array:
	var b: Dictionary = part.bodies[body]
	if b.get("edges_of", [0])[0] != face:
		b["edges_of"] = [face, ui.cad.exec({"cmd": "edge_group", "body": body, "face": face, "all": true}).get("edges", [])]
	return b["edges_of"][1]

## Examines all triangles of a face. The result stays until the solid changes.
func _is_round(body: int, face: int) -> bool:
	return not _is_flat(body, face) and ui.cad.exec({"cmd": "face_info", "body": body, "face": face}).get("kind", "") in ["cylinder", "cone"]

func _is_flat(body: int, face: int) -> bool:
	var b: Dictionary = part.bodies[body]
	if not b.has("flat"):
		b["flat"] = {}
	if not b["flat"].has(face):
		var f: PackedVector3Array = ui.cad.face_triangles(body, face)
		var first := Vector3.ZERO
		var flat := true
		for i in range(0, f.size(), 3):
			var m := (f[i + 1] - f[i]).cross(f[i + 2] - f[i]).normalized()
			if first == Vector3.ZERO:
				first = m
			elif m != Vector3.ZERO and m.dot(first) < 0.99999:
				flat = false
				break
		b["flat"][face] = flat
	return b["flat"][face]

## True if a pattern can use the edge or the face as its axis.
func _has_axis(h: Dictionary) -> bool:
	if not h["kind"] in ["edge", "face"] or int(h.get("n", 0)) <= 0:
		return false
	var key := [h["body"], h["kind"], h["n"]]
	if not _axes.has(key):
		_axes[key] = str(ui.cad.exec({"cmd": h["kind"] + "_info", "body": h["body"], h["kind"]: h["n"]}).get("kind", "")) in ["line", "circle", "cylinder", "cone"]
	return _axes[key]

## The element below the pointer, in the world. Gives null if there is no element.
func pointed(main: Variant) -> Variant:
	if not _hit.is_empty():
		return ui.model.global_transform * (_hit["p"] as Vector3)
	if part.hover == null:
		return null
	if part.hover.has("p"):
		return ui.model.global_transform * (part.hover["p"] as Vector3)
	if part.hover["kind"] == "sketch":
		var v: SketchView = part.sketches[part.hover["id"]]
		return U.ray_plane(main.aim.origin, -main.aim.basis.z, v.global_position, v.global_basis.z)
	return null

## The plane that an element gives: [the fields for sketch.begin, origin, normal and xdir]. Empty if there is none.
func _plane_ahead(h: Dictionary) -> Dictionary:
	var c := {}
	var grid := U.grid_step(ui.view.mm())
	var at: Vector3 = (h.get("p", Vector3.ZERO) as Vector3).snapped(Vector3.ONE * grid)   # The plane does not follow small movements of the hand.
	if part.data.has("first"):
		c = {"body": part.data["first"]["body"], "face": part.data["first"]["n"], "face2": h["n"]}
		if h["body"] != c["body"]:
			c["body2"] = h["body"]
	elif h["kind"] == "curve":
		c = {"across_sketch": h["id"], "across": h["geo"], "at": [at.x, at.y, at.z]}
	else:
		c = {"body": h["body"], "across" if h["kind"] == "edge" else "face": h["n"], "at": [at.x, at.y, at.z]}
	var key := str(c)
	if key == _ahead_key:
		return _ahead
	_ahead_key = key
	var ask := c.merged({"cmd": "sketch.preview_plane"})
	if part.tool == "change_plane":
		ask["sketch"] = part.data["feature"]
	var r: Dictionary = ui.cad.exec(ask)
	if r.has("angle"):   # The angle changes in steps of 5 degrees. The table of the sketch accepts each angle.
		c["angle"] = U.num(snappedf(float(str(r["angle"])), 5.0))
		r = ui.cad.exec(ask.merged({"angle": c["angle"]}))
	if r.has("end"):
		c["end"] = int(r["end"])
	r["fields"] = c
	_ahead = r
	return r
