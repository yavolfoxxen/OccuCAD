# SPDX-License-Identifier: LGPL-2.1-or-later
# A small replacement for the CAD core, for tests of the interface only. It does not solve constraints.
extends Node

signal state_changed(state: Dictionary)
signal model_changed(result: Dictionary)

const U := preload("../util.gd")
var doc := {"next": 1, "active": 0, "sketches": {}, "features": [], "variables": [], "bodies": {}}
var undo_: Array = []
var redo_: Array = []
var log_: Array[Dictionary] = []      # Commands, except snap and eval.
var group := false
var before: Variant = null

var solids := 1   # For part_info

func exec(c: Dictionary) -> Dictionary:
	var k: String = c["cmd"]
	if k == "sketch.snap":
		return {"ok": true, "hits": _snap(c)}
	if k == "sketch.guide":
		return {"ok": true, "type": ""}
	if k in ["edge_info", "face_info"]:
		var made := 0
		for f: Dictionary in doc["features"]:
			if f["type"] == "pad":
				made = f["id"]
		return {"ok": true, "length": 60.0, "area": 2400.0, "radius": 0.0, "feature": made}
	if k == "face.handle":
		return {"ok": false, "error": "No size controls this face"}
	if k == "face_features":
		var by := 0
		for f: Dictionary in doc["features"]:
			if f["type"] == "pad":
				by = f["id"]
		return {"ok": true, "features": [by, by, by, by, by, by]}
	if k == "feature.handle":
		for f: Dictionary in doc["features"]:
			if f["id"] == c["feature"] and f["type"] == "pad" and f.has("length"):
				if int(c.get("side", 1)) == 2:
					return {"ok": true, "origin": [0, 0, 0], "direction": [0, 0, -1], "value": 0.0, "field": "length2"}
				return {"ok": true, "origin": [0, 0, 0], "direction": [0, 0, 1], "value": _eval(f["length"])["value"], "field": "length"}
		return {"ok": false, "error": "This feature has no handle"}
	if k == "part_info":
		return {"ok": true, "min": [0, 0, 0], "max": [60, 40, 20.5], "solids": solids}
	if k == "measure":
		return {"ok": true, "volume": 48000.0}
	if k == "measure_between":
		return {"ok": true, "distance": 20.0, "points": [[0, 0, 0], [0, 0, 20]], "angle": 90.0}
	if k == "sketch.areas":
		return {"ok": true, "areas": []}
	if k == "eval":
		return _eval(c["expr"])
	log_.append(c.duplicate(true))
	match k:
		"group.begin":
			group = true
			before = doc.duplicate(true)
			return {"ok": true}
		"group.end":
			group = false
			if before != null and hash(before) != hash(doc):
				undo_.append(before)
				redo_.clear()
			before = null
			state_changed.emit(get_state())
			return {"ok": true}
		"group.cancel":
			group = false
			if before != null:
				doc = before
			before = null
			_changed()
			return {"ok": true}
		"undo", "redo":
			var a := undo_ if k == "undo" else redo_
			var b := redo_ if k == "undo" else undo_
			if a.is_empty():
				return {"ok": false, "error": "There is nothing to %s." % k}
			b.append(doc)
			doc = a.pop_back()
			_changed()
			return {"ok": true}
	var old := doc.duplicate(true)
	var r := _do(k, c)
	if r.get("ok", false):
		if not group:
			undo_.append(old)
			redo_.clear()
		_changed()
	else:
		doc = old
	return r

func _changed() -> void:
	state_changed.emit(get_state())
	model_changed.emit({"bodies": doc["bodies"].keys(), "errors": {}, "ms": 0.0})

func _id() -> int:
	doc["next"] += 1
	return doc["next"]

func _eval(e: String) -> Dictionary:
	e = RegEx.create_from_string("([0-9.]+) *in\\b").sub(e.replace("mm", ""), "($1*25.4)", true)
	var n := PackedStringArray()
	var v := []
	for q: Dictionary in doc["variables"]:
		n.append(q["name"])
		v.append(q["value"])
	var x := Expression.new()
	if x.parse(e, n) != OK:
		return {"ok": false, "error": "The expression is not complete."}
	var r: Variant = x.execute(v, null, false)
	return {"ok": false, "error": "The value is not known."} if x.has_execute_failed() or not (r is float or r is int) else {"ok": true, "value": float(r)}

func _do(k: String, c: Dictionary) -> Dictionary:
	var sk: Dictionary = doc["sketches"].get(doc["active"], {})
	match k:
		"sketch.begin":
			var i := _id()
			var f: Array = {"XY": [[1, 0, 0], [0, 0, 1]], "XZ": [[1, 0, 0], [0, -1, 0]], "YZ": [[0, 1, 0], [1, 0, 0]]}.get(c.get("plane", "XY"))
			doc["sketches"][i] = {"origin": [0, 0, 20 if c.has("face") else 0], "xdir": f[0], "normal": f[1], "geos": {}, "cons": []}
			doc["features"].append({"id": i, "type": "sketch", "name": "Sketch %d" % i, "suppressed": false, "error": ""})
			doc["active"] = i
			return {"ok": true, "sketch": i}
		"sketch.open":
			doc["active"] = c["sketch"]
		"sketch.close":
			doc["active"] = 0
		"sketch.text":
			var g: Dictionary = sk["geos"][int(c["geo"])]
			g["text"] = c["text"]
			g["outline"] = _letters(g["p"], c["outline"])
		"sketch.add":
			var p: Array = c["points"].map(func(q: Variant) -> Vector2: return U.v2(q))
			var ids := []
			match c["kind"]:
				"line", "spline", "point":
					ids.append(_geo(sk, c["kind"], p))
				"rect", "rect_center":
					var a: Vector2 = p[0] if c["kind"] == "rect" else p[0] * 2.0 - p[1]
					var q := [a, Vector2(p[1].x, a.y), p[1], Vector2(a.x, p[1].y)]
					for i in 4:
						ids.append(_geo(sk, "line", [q[i], q[(i + 1) % 4]]))
						sk["cons"].append({"id": _id(), "type": "horizontal" if i % 2 == 0 else "vertical", "a": {"geo": ids[i], "pos": 0}})
				"rect3", "slot", "arc_slot":   # Four lines are sufficient for the interface.
					for i in 4:
						ids.append(_geo(sk, "line", [p[i % 2], p[(i + 1) % 2]]))
				"text":
					ids.append(_geo(sk, "line", p))
					sk["geos"][ids[0]].merge({"text": c["text"], "outline": _letters(p, c["outline"]), "construction": true}, true)
				"circle":
					ids.append(_geo(sk, "circle", [p[0]], p[0].distance_to(p[1])))
				"ellipse":
					var x: Vector2 = p[1] - p[0]
					var y := x.normalized().orthogonal() * -absf(x.normalized().cross(p[2] - p[0]))
					ids.append(_geo(sk, "ellipse", [p[0], p[1], p[0] + y]))
				"circle3", "arc3":
					var z := U.circle3(p[0], p[1], p[2])
					if z.is_empty():
						return {"ok": false, "error": "The three points are on one line."}
					ids.append(_geo(sk, "circle" if c["kind"] == "circle3" else "arc", [z["c"], p[0], p[2]], z["r"], p[1]))
				"arc_center":
					var r: float = p[0].distance_to(p[1])
					var a: float = (p[1] - p[0]).angle()
					ids.append(_geo(sk, "arc", [p[0], p[1], p[0] + (p[2] - p[0]).normalized() * r], r, p[0] + Vector2.from_angle(a + fposmod((p[2] - p[0]).angle() - a, TAU) / 2) * r))
				"polygon":
					for i in int(c["sides"]):
						ids.append(_geo(sk, "line", [p[0] + (p[1] - p[0]).rotated(TAU * i / c["sides"]), p[0] + (p[1] - p[0]).rotated(TAU * (i + 1) / c["sides"])]))
				_:
					ids.append(_geo(sk, "line", [p[0], p[1]]))
			return {"ok": true, "ids": ids}
		"sketch.delete":
			for i: int in c["ids"]:
				sk["geos"].erase(i)
			sk["cons"] = sk["cons"].filter(func(q: Dictionary) -> bool:
				return ["a", "b", "c"].all(func(f: String) -> bool: return not q.has(f) or q[f]["geo"] < 0 or sk["geos"].has(q[f]["geo"])))
		"sketch.construction":
			for i: int in c["ids"]:
				sk["geos"][i]["construction"] = c["on"]
		"sketch.constrain":
			var q := c.duplicate(true)
			q.erase("cmd")
			q["id"] = _id()
			q["value"] = _eval(c.get("expr", "0")).get("value", 0.0)
			sk["cons"].append(q)
			return {"ok": true, "constraint": q["id"]}
		"sketch.set_value":
			for q: Dictionary in sk["cons"]:
				if q["id"] == c["constraint"]:
					q["expr"] = c["expr"]
					q["value"] = _eval(c["expr"])["value"]
		"sketch.unconstrain":
			sk["cons"] = sk["cons"].filter(func(q: Dictionary) -> bool: return q["id"] != c["constraint"])
		"sketch.drag" when c.has("refs"):
			for r: Dictionary in c["refs"]:
				var g: Dictionary = sk["geos"][r["geo"]]
				for i in g["p"].size():
					if r["pos"] == 0 or r["pos"] == i + 1:
						g["p"][i] += U.v2(c["delta"])
		"sketch.drag":
			var g: Dictionary = sk["geos"][c["geo"]]
			if c["pos"] in [1, 2]:
				g["p"][c["pos"] - 1] = U.v2(c["to"])
			elif c["pos"] == 3:
				g["p"][0] = U.v2(c["to"])
		"new", "load":   # A file of the mock core contains one variable with the name of the file.
			doc = {"next": doc["next"], "active": 0, "sketches": {}, "features": [], "variables": [], "bodies": {}}
			if k == "load":
				doc["variables"].append({"name": str(c["path"]).get_file().get_basename(), "expr": "1", "value": 1.0})
		"sketch.trim", "sketch.chamfer", "sketch.offset", "sketch.project", "feature.move", "sketch.mirror", "sketch.polar", "sketch.linear", "sketch.copy", "sketch.turn", "sketch.extend", "sketch.fillet", "feature.rename", "feature.suppress", "save", "export":
			return {"ok": true, "ids": []}
		"scan.set":
			doc["scan"] = {} if c["file"] == "" else {"file": c["file"], "unit": c.get("unit", ""), "origin": c.get("origin", [0.0, 0.0, 0.0])}
		"import":
			if str(c["path"]).get_extension() == "dxf":
				return {"ok": true, "sketch": doc["active"]}
			doc["features"].append({"id": _id(), "type": "import", "name": str(c["path"]).get_file().get_basename(), "op": "new", "error": "", "suppressed": false})
			return {"ok": true, "feature": doc["features"][-1]["id"]}
		"history.marker":
			doc["marker"] = c["feature"]
		"feature.add":
			var f := c.duplicate(true)
			f.erase("cmd")
			f["id"] = _id()
			f["name"] = "%s %d" % [str(c["type"]).capitalize(), f["id"]]
			f["error"] = ""
			f["suppressed"] = false
			if f.has("to_face"):
				f["to_face"] = true
				f.erase("to_body")
			doc["features"].append(f)
			if c["type"] in ["pad", "box"]:
				var a := AABB(Vector3(0, 0, 0), Vector3(20, 20, 20))
				if c.has("sketch"):
					var first := true
					for g: Dictionary in doc["sketches"][c["sketch"]]["geos"].values():
						for p: Vector2 in _line(g):
							a = AABB(Vector3(p.x, p.y, 0), Vector3.ZERO) if first else a.expand(Vector3(p.x, p.y, 0))
							first = false
					a.size.z = _eval(c.get("length", "10"))["value"]
				doc["bodies"][doc["bodies"].size() + 1] = a
			return {"ok": true, "feature": f["id"]}
		"feature.edit":
			for f: Dictionary in doc["features"]:
				if f["id"] == c["feature"]:
					f.merge(c, true)
					f.erase("cmd")
					f.erase("feature")
					f.erase("live")
		"feature.delete":
			doc["features"] = doc["features"].filter(func(f: Dictionary) -> bool: return f["id"] != c["feature"])
			doc["sketches"].erase(c["feature"])
		"var.set":
			var r := _eval(c["expr"])
			if not r["ok"]:
				return r
			for q: Dictionary in doc["variables"]:
				if q["name"] == c["name"]:
					q["expr"] = c["expr"]
					q["value"] = r["value"]
					return r
			doc["variables"].append({"name": c["name"], "expr": c["expr"], "value": r["value"]})
		"var.rename":
			for q: Dictionary in doc["variables"]:
				if q["name"] == c["name"]:
					q["name"] = c["new_name"]
		"var.delete":
			doc["variables"] = doc["variables"].filter(func(q: Dictionary) -> bool: return q["name"] != c["name"])
		_:
			return {"ok": false, "error": "The command %s is not known." % k}
	return {"ok": true}

func _geo(sk: Dictionary, t: String, p: Array, r: float = 0.0, mid: Vector2 = Vector2.ZERO) -> int:
	var i := _id()
	sk["geos"][i] = {"type": t, "p": p, "r": r, "mid": mid, "construction": false}
	return i

func _line(g: Dictionary) -> PackedVector2Array:
	match g["type"]:
		"circle":
			return U.arc_points(g["p"][0], g["r"], 0, TAU)
		"arc":
			var a0: float = (g["p"][1] - g["p"][0]).angle()
			var s := fposmod((g["p"][2] - g["p"][0]).angle() - a0, TAU)
			if fposmod((g["mid"] - g["p"][0]).angle() - a0, TAU) > s:
				s -= TAU
			return U.arc_points(g["p"][0], g["r"], a0, s)
		"ellipse":
			var l := PackedVector2Array()
			for i in 65:
				l.append(g["p"][0] + (g["p"][1] - g["p"][0]) * cos(TAU * i / 64.0) + (g["p"][2] - g["p"][0]) * sin(TAU * i / 64.0))
			return l
		"spline":
			return U.spline_points(PackedVector2Array(g["p"]))
	return PackedVector2Array(g["p"])

func _points(g: Dictionary) -> Array:
	match g["type"]:
		"circle":
			return [[3, g["p"][0]]]
		"arc", "ellipse":
			return [[1, g["p"][1]], [2, g["p"][2]], [3, g["p"][0]]]
		"point":
			return [[1, g["p"][0]]]
	return [[1, g["p"][0]], [2, g["p"][-1]]]

## The outline in the sketch. The replacement for the core has no curves.
func _letters(p: Array, outline: Array) -> Array:
	return outline.map(func(c: Array) -> PackedVector2Array: return PackedVector2Array(c.map(func(q: Array) -> Vector2: return p[0] + (p[1] - p[0]) * q[-2] - (p[1] - p[0] as Vector2).orthogonal() * q[-1])))

func get_state() -> Dictionary:
	var s := {}
	for i: int in doc["sketches"]:
		var sk: Dictionary = doc["sketches"][i]
		var geos := []
		for g: int in sk["geos"]:
			var q: Dictionary = sk["geos"][g]
			geos.append({"id": g, "type": q["type"], "construction": q["construction"], "line": Array(_line(q)).map(func(p: Vector2) -> Array: return [p.x, p.y]),
				"points": _points(q).map(func(p: Array) -> Dictionary: return {"pos": p[0], "p": [p[1].x, p[1].y]})})
			if q.has("outline"):
				geos[-1].merge({"text": q["text"], "outline": q["outline"]})
		s[str(i)] = {"origin": sk["origin"], "xdir": sk["xdir"], "normal": sk["normal"], "dof": 3, "closed": geos.size() > 0, "conflicts": [], "redundant": [], "geos": geos, "constraints": sk["cons"].duplicate(true)}
	return {"can_undo": not undo_.is_empty(), "can_redo": not redo_.is_empty(), "active_sketch": doc["active"], "variables": doc["variables"].duplicate(true),
		"marker": doc.get("marker", 0), "scan": doc.get("scan", {}).duplicate(true), "features": doc["features"].duplicate(true), "bodies": doc["bodies"].keys(), "sketches": s}

func _snap(c: Dictionary) -> Array:
	var out := []
	var p := U.v2(c["point"])
	var add := func(k: int, q: Vector2, g: int, pos: int) -> void:
		if q.distance_to(p) <= c["radius"] and not out.any(func(h: Dictionary) -> bool: return U.v2(h["point"]).distance_to(q) < 1e-6):
			out.append({"kind": k, "point": [q.x, q.y], "ref": {"geo": g, "pos": pos, "kind": k}})
	add.call(1, Vector2.ZERO, -1, 1)
	var geos: Dictionary = doc["sketches"][doc["active"]]["geos"]
	for i: int in geos:
		for q: Array in _points(geos[i]):
			add.call(4 if q[0] == 3 else 1, q[1], i, q[0])
	for i: int in geos:
		if geos[i]["type"] == "line":
			add.call(2, (geos[i]["p"][0] + geos[i]["p"][1]) * 0.5, i, 0)
	for i: int in geos:
		if geos[i]["type"] != "point":
			add.call(128, U.poly_nearest(_line(geos[i]), p), i, 0)
	add.call(256, p.snapped(Vector2.ONE * c["grid"]), 0, 0)
	return out

func body_mesh(b: int) -> ArrayMesh:
	var a: AABB = doc["bodies"][b]
	var m := BoxMesh.new()
	m.size = a.size
	var s := SurfaceTool.new()
	s.append_from(m, 0, Transform3D(Basis.IDENTITY, a.get_center()))
	return s.commit()

func body_edges(b: int) -> ArrayMesh:
	return bodies_edges([b])

func support_faces(_b: int, _f: int, _limit: float) -> Dictionary:
	return {"area": 0.0, "triangles": PackedVector3Array()}

func bodies_edges(all: PackedInt32Array) -> ArrayMesh:
	var v := PackedVector3Array()
	for b in all:
		for e in range(1, 13):
			v.append_array(edge_points(b, e))
	var a := []
	a.resize(Mesh.ARRAY_MAX)
	a[Mesh.ARRAY_VERTEX] = v
	var m := ArrayMesh.new()
	m.add_surface_from_arrays(Mesh.PRIMITIVE_LINES, a)
	return m

func edge_points(b: int, e: int) -> PackedVector3Array:
	if e > 12:   # A box has 12 edges.
		return PackedVector3Array()
	var a: AABB = doc["bodies"][b]
	var ax := (e - 1) / 4
	var k := (e - 1) % 4
	var p := Vector3.ZERO
	p[(ax + 1) % 3] = k & 1
	p[(ax + 2) % 3] = k >> 1
	var q := p
	q[ax] = 1
	return PackedVector3Array([a.position + p * a.size, a.position + q * a.size])

func pick_edge(b: int, p: Vector3, r: float) -> int:
	for e in range(1, 13):
		var l := edge_points(b, e)
		if Geometry3D.get_closest_point_to_segment(p, l[0], l[1]).distance_to(p) < r:
			return e
	return 0

func pick_ray(b: int, from: Vector3, dir: Vector3) -> Dictionary:
	var m := body_mesh(b)
	var h := m.generate_triangle_mesh().intersect_ray(from, dir)
	if h.is_empty():
		return {}
	var f := m.get_faces()
	var i: int = h["face_index"] * 3
	return {"position": h["position"], "normal": (f[i + 2] - f[i]).cross(f[i + 1] - f[i]).normalized(), "triangle": h["face_index"], "face": pick_face(b, h["face_index"])}

func pick_edge_ray(b: int, from: Vector3, dir: Vector3, angle: float) -> Dictionary:
	var out := {"edge": 0, "point": Vector3.ZERO, "angle": angle}
	for e in range(1, 13):
		var l := edge_points(b, e)
		var c := Geometry3D.get_closest_points_between_segments(from, from + dir * 1.0e4, l[0], l[1])
		var k := c[0].distance_to(c[1]) / maxf(c[1].distance_to(from), 1.0)
		if k < out["angle"]:
			out = {"edge": e, "point": c[1], "angle": k}
	return out

func face_triangles(b: int, face: int) -> PackedVector3Array:
	var t := body_mesh(b).get_faces()
	return t if face == 0 else t.slice((face - 1) * 6, face * 6)

func pick_face(_b: int, t: int) -> int:
	return t / 2 + 1

func calculating() -> float:
	return 0.0
