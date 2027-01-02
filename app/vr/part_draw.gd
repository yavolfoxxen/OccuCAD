# SPDX-License-Identifier: LGPL-2.1-or-later
# Draws the preview of the open tool, the selected elements and the element below the pointer.
# It does not change the part. part_editor.gd calls _draw() in each frame.
extends RefCounted

const U := preload("util.gd")
const SketchView := preload("sketch_view.gd")
const PullHandle := preload("pull_handle.gd")

var ui: Node3D
var part: RefCounted
var _over := ArrayMesh.new()
var _face_mesh := ArrayMesh.new()
var _face_key := ""
var _face_node: MeshInstance3D
var _ghost_of: Array = []            # The solid of `_ghost` and its mesh.
var _ghost := MeshInstance3D.new()   # The lines of the solid at its new position.

func _draw(o: Vector3, d: Vector3, eye: Vector3) -> void:
	var r := U.Ribbons3.new()
	r.eye = eye
	var w := 0.0011 if ui.magnifier.on else 0.0022   # The magnifier makes the lines wider.
	var w_: String = part.want()
	var act: int = int(part.data.get("sketch", 0))
	var parts: Array = part.picks.map(func(p: Dictionary) -> int: return p["id"]) if w_ == "sketches?" else []   # The sections of a loft
	var again := false
	for id: int in part.sketches:
		var v: SketchView = part.sketches[id]
		if not v.visible:
			continue
		var on: bool = id == act or id == part._selected_sketch() or parts.has(id) or (part.hover != null and part.hover["kind"] == "sketch" and part.hover["id"] == id and not part.hover.has("open"))
		var lw := eye.distance_to(v.transform.origin) * w
		var old: float = v.get_meta("w", 0.0)
		if ui.view.other_width(old, lw) and (old == 0.0 or not again):   # New lines for one sketch in each frame.
			again = true
			v.set_meta("w", lw)
			v.rebuild(lw, [], true)
			v.show_grid(Vector2.ZERO, 1.0, lw, false)
			v.overlay(U.Ribbons.new())
		if on:
			for g: int in v.lines:
				if not v.guides.has(g):
					r.path3(_lift(v, v.lines[g], 0.0), w * 1.6, U.C_ACCENT)
	if w_ == "area?" or not part._shapes.is_empty() or (w_ == "line" and part.data.has("areas")):
		var id := int(part._shapes["sketch"]) if not part._shapes.is_empty() else act
		var on: Array = part.picks.map(func(p: Dictionary) -> int: return p["n"]) if w_ == "area?" else (part._shapes["areas"] if not part._shapes.is_empty() else part.data["areas"]).map(func(a: Array) -> int: return part.area_pick._area_at(id, U.v2(a)))
		for i in part.area_pick._areas(id).size():
			var near: bool = w_ == "area?" and part.hover != null and part.hover.get("n", -1) == i
			if near or on.has(i):
				var l := _lift(part.sketches[id], part.area_pick._areas(id)[i]["tris"], 0.0)
				var c := Color(U.C_ACCENT if on.has(i) else Color.WHITE, 0.5 if near and on.has(i) else 0.35 if on.has(i) else 0.2)
				for k in range(0, l.size() - 2, 3):
					r.quad3(l[k], l[k + 1], l[k + 2], l[k + 2], c)
	if w_ == "pin":
		part.pins.draw(int(part.data["feature"]), r, w, part.hover)
	if part.marked != 0 and part.sketches.has(part._sketch_of(part.marked)):   # The sketch is possibly hidden.
		var v: SketchView = part.sketches[part._sketch_of(part.marked)]
		for g: int in v.lines:
			r.path3(_lift(v, v.lines[g], 0.0), w * 1.6, U.C_SNAP)
	var dim: Array = ui.sketch_dims.marked()
	if not dim.is_empty():   # The dimension that the pointer shows in the table
		for l: PackedVector2Array in dim[1]:
			r.path3(_lift(dim[0], l, 0.0), w * 3.0, Color.WHITE)
	var al: float = part.pick._axis_length()
	for a: String in part.AXES:
		var c: Color = part.AXIS_COL[a]
		if w_ == "axis" or (w_ == "hinge" and part.data.has("plane") and part.PLANE_AXES[part.data["plane"]].has(a)):
			var h: bool = part.hover != null and part.hover["kind"] == "axis" and part.hover["axis"] == a
			r.seg3(-part.AXES[a] * al, part.AXES[a] * al, w * (4.0 if h else 2.2), U.C_ACCENT if h else c)
		else:
			r.seg3(Vector3.ZERO, part.AXES[a] * al * 0.35, w, Color(c, 0.75))
	if part.hover != null and (w_ == "face2" or (w_ in ["plane", "guide"] and part.tool in part.SKETCH_PLANES and not part.hover["kind"] in ["plane", "datum"] and not (part.hover["kind"] == "face" and part.pick._is_flat(part.hover["body"], part.hover["n"])))):
		var p: Dictionary = part.pick._plane_ahead(part.hover)
		if p.get("ok", false):
			var t := SketchView.frame(p)
			var k: float = 0.075 / ui.view.mm()
			var c := [t * Vector3(-k, -k, 0), t * Vector3(k, -k, 0), t * Vector3(k, k, 0), t * Vector3(-k, k, 0)]
			r.quad3(c[0], c[1], c[2], c[3], Color(U.C_ACCENT, 0.4))
			for i in 4:
				r.seg3(c[i], c[(i + 1) % 4], w, U.C_ACCENT)
			r.seg3(t.origin, t * Vector3(0, 0, k * 0.5), w * 1.5, U.C_ACCENT)
	if part.hover != null and part.hover["kind"] == "curve":
		var v: SketchView = part.sketches[part.hover["id"]]
		r.path3(_lift(v, v.lines[part.hover["geo"]], 0.0), w * 3.0, Color.WHITE)
	if w_ in ["plane", "knife"]:
		for n: String in part.PLANES:
			var h: bool = part.hover != null and part.hover["kind"] == "plane" and part.hover["plane"] == n
			var c: PackedVector3Array = part.pick._plane_corners(n)
			var k: Color = U.C_ACCENT if h else part.AXIS_COL[{"XY": "Z", "XZ": "Y", "YZ": "X"}[n]]
			r.quad3(c[0], c[1], c[2], c[3], Color(k, 0.4 if h else 0.16))
			for i in 4:
				r.seg3(c[i], c[(i + 1) % 4], w, k)
	var info := ""
	var at: Variant = null
	if w_ == "line":
		var v: SketchView = part.sketches[act]
		var ext: float = part.pick._axis_length() * 0.8
		for g: int in [-1, -2]:
			var x: Vector3 = v.transform.basis.x if g == -1 else v.transform.basis.y
			r.seg3(v.transform.origin - x * ext, v.transform.origin + x * ext, w, part.AXIS_COL["X" if g == -1 else "Y"])
			if part.hover != null and part.hover.get("geo", 0) == g:
				r.seg3(v.transform.origin - x * ext, v.transform.origin + x * ext, w * 2.5, U.C_ACCENT)
		if part.hover != null and int(part.hover.get("geo", 0)) > 0:
			r.path3(_lift(v, v.lines[part.hover["geo"]], 0.0), w * 3.0, Color.WHITE)
	elif w_ == "pull":
		var v: SketchView = part.sketches[act]
		var n: float = part._way()
		var c := U.C_BAD if part.tool in ["pocket", "hole"] or (part.tool in part.SHAPES and part.op == "cut") else U.C_ACCENT
		var two: bool = part.side == 1 and not part._to_face
		var lo: float = -part.length * 0.5 * n if two else 0.0
		var hi: float = part.length * 0.5 * n if two else part.length * n
		if part.data.has("second"):   # The first length stays visible.
			lo = -absf(part.data["second"]) * n
		var shapes: Array[PackedVector2Array] = []
		if part.tool == "hole":
			for q in v.hole_points():
				shapes.append(U.arc_points(q, part._size * 0.5, 0, TAU))
				if part.head > 0:
					shapes.append(U.arc_points(q, _head_radius(), 0, TAU) if part.head != part.NUT else _hexagon(q, _head_radius()))
		elif part.data.has("thin"):
			shapes = part._wall
		elif part.data.has("areas"):
			shapes = _outline(act, part.data["areas"])
		else:
			for g: int in v.lines:
				if not v.guides.has(g) and v.lines[g].size() > 1:
					shapes.append(v.lines[g])
		for l in shapes:
			var a := _lift(v, l, lo)
			var b := _lift(v, l, hi)
			r.path3(b, w, c)
			r.path3(a, w, c)
			for i in range(1, a.size()):
				r.quad3(a[i - 1], a[i], b[i], b[i - 1], Color(c, 0.22))
			r.seg3(a[0], b[0], w * 0.7, c)
		var m: Vector2 = part.area_pick._centre(v)
		var p0: Vector3 = v.transform * Vector3(m.x, m.y, 0)
		var p1: Vector3 = v.transform * Vector3(m.x, m.y, part.length * n)
		r.seg3(p0, p1, w * 1.2, Color.WHITE)
		r.dot3(p1, w * 4.0, Color.WHITE)
		info = (("Up to this plane" if part.hover["kind"] == "datum" else "Up to this face") if part.hover != null else "Point to a face") if part._to_face else part.texts._option() if part.side in [part.THROUGH, part.TO_NEXT] or part.data.get("through2", false) else "%s   %s" % [U.length(absf(part.length)), part.texts._option()]
		if part.data.has("taper"):
			info += "\nSides: %s\u00b0" % part.data["taper"]
		at = p1
	elif w_ == "sketches?":   # A line through the sections shows their sequence.
		var l := PackedVector3Array()
		for id: int in parts.filter(func(i: int) -> bool: return part.sketches.has(i)):
			var c := _middle(id)
			l.append(part.sketches[id].transform * Vector3(c.x, c.y, 0))
			r.dot3(l[-1], w * 4.0, U.C_ACCENT)
		if l.size() > 2 and (part.loft_type > 1 if part.tool == "loft" else ui._feature(int(part.data["feature"])).get("closed", false)):
			l.append(l[0])
		if l.size() > 1:
			r.path3(l, w * 1.2, U.C_SNAP)
		if part.hover != null:
			var c := _middle(part.hover["id"])
			at = part.sketches[part.hover["id"]].transform * Vector3(c.x, c.y, 0)
			info = "Section %d" % (parts.find(part.hover["id"]) + 1) if parts.has(part.hover["id"]) else "New section %d" % (parts.size() + 1)
	elif w_ == "base":
		var v: SketchView = part.sketches[act]
		var l := v.hole_places()
		var near: int = int(part.hover["geo"]) if part.hover != null else part._nearest_place()
		for g: int in l:
			var p: Vector3 = v.transform * Vector3(l[g].x, l[g].y, 0.0)
			var s := eye.distance_to(p) * (0.014 if g == near else 0.009)
			r.path3(_lift(v, U.arc_points(l[g], s, 0, TAU), 0.0), w * (3.0 if g == near else 1.6), U.C_SNAP if g == near else U.C_ACCENT)
	elif w_ == "points" and part.hover != null and part.hover["kind"] == "spot":
		var c: Color = U.C_ACCENT if part.hover["text"].contains(",") else U.C_SNAP
		var f := SketchView.frame(part.hover)
		for a: Vector3 in [f.basis.x, f.basis.y]:
			r.seg3(part.hover["p"] - a * eye.distance_to(part.hover["p"]) * 0.03, part.hover["p"] + a * eye.distance_to(part.hover["p"]) * 0.03, w, c)
		r.dot3(part.hover["p"], w * 3.5, c)
		for q: Vector2 in part.hover.get("all", []):
			r.dot3(f * Vector3(q.x, q.y, 0.0), w * 3.5, c)
		info = part.hover["text"]
		at = part.hover["p"]
	elif w_ == "at" and part.hover != null:
		var p: Vector3 = part.hover["p"]
		r.dot3(p, w * 3.0, U.C_BAD if part.op == "cut" else U.C_ACCENT)
		r.seg3(Vector3.ZERO, p, w * 0.6, Color(U.C_ACCENT, 0.5))
		info = "%s, %s, %s" % [U.length(p.x), U.length(p.y), U.length(p.z)] if U.inches else "%s, %s, %s" % [U.num(p.x), U.num(p.y), U.num(p.z)]
		if part.hover.has("text"):
			info = part.hover["text"] + "\n" + info
		if not part.bodies.is_empty():
			info += "\n" + part.OP_NAME[part.op]
		at = p
	elif part.own.has(part.tool):
		var q: Dictionary = part.own[part.tool].preview(r, w)
		info = q.get("text", "")
		at = q.get("at", o + d * 0.3 / ui.view.mm() if info != "" else null)
	elif w_ in ["from", "to"] and part.hover != null:
		at = part.hover["p"]
		r.dot3(at, w * 3.5, U.C_SNAP if part.hover.has("text") else U.C_ACCENT)
		info = part.hover.get("text", "")
		if w_ == "to":
			var by: Vector3 = part.hover["p"] - part.data["from"]
			r.seg3(part.data["from"], at, w * 1.2, U.C_ACCENT)
			info = (info + "\n" if info != "" else "") + "%s, %s, %s" % [U.length(by.x), U.length(by.y), U.length(by.z)]
	part.datums.draw(r, w, Array(part.sel).filter(func(s: Dictionary) -> bool: return s["kind"] == "datum").map(func(s: Dictionary) -> int: return s["id"]) + [part.marked], int(part.hover["id"]) if part.hover != null and part.hover["kind"] == "datum" else 0)
	_ghost.visible = w_ == "to" and part.hover != null and part.bodies.has(int(part.data["body"]))
	if _ghost.visible:
		var of := [int(part.data["body"]), part.bodies[int(part.data["body"])]["mesh"]]
		if of != _ghost_of:
			_ghost_of = of
			_ghost.mesh = ui.cad.body_edges(of[0])
		_ghost.position = part.hover["p"] - part.data["from"]
	for s: Dictionary in Array(part.sel) + Array(part.picks) + ([part.hover] if part.hover != null else []):
		if s["kind"] == "edge":
			_edge(r, s, w * 2.4, Color.WHITE if s == part.hover else U.C_ACCENT)
	if w_.begins_with("corner"):
		var l: Array = part.data.get("points", []).map(func(a: Array) -> Vector3: return U.v3(a))
		if part.hover != null:
			l.append(part.hover["p"])
			r.dot3(part.hover["p"], w * 5.0, Color.WHITE)
		for i in l.size():
			r.dot3(l[i], w * 3.5, U.C_ACCENT)
			r.seg3(l[i], l[(i + 1) % l.size()], w * 1.2, U.C_ACCENT)
		if l.size() == 3:
			r.quad3(l[0], l[1], l[2], l[0], Color(U.C_ACCENT, 0.3))
	var m: Dictionary = part.sizes._between()
	if not m.is_empty() and (m.has("centers") or float(m["distance"]) > 1e-6):
		var ends: Array = m.get("center_points", m["points"])
		var a := U.v3(ends[0])
		var b := U.v3(ends[1])
		r.seg3(a, b, w * 1.4, U.C_SNAP)
		r.dot3(a, w * 3.0, U.C_SNAP)
		r.dot3(b, w * 3.0, U.C_SNAP)
		info = U.length(m.get("centers", m["distance"]), 2)
		at = (a + b) * 0.5
	if not part.pick._deep.is_empty() and part.hover != null:
		info = part.pick._deep["text"]
		at = part.hover["p"]
	for h: PullHandle in [part.handle2, part.handle] if part.handle2.hover or part.handle2.held else [part.handle, part.handle2]:
		var size := h.draw(r, d)
		if size != "" and at == null:
			info = size
			at = h.label_at()
	_highlight()
	r.commit(_over)
	ui.show_info(ui.model.global_transform * (at as Vector3) if at != null else null, info, "")

## Colours the selected faces and the face below the pointer. Builds the mesh only after a change.
func _highlight() -> void:
	var list: Array = []
	for s: Dictionary in Array(part.sel) + Array(part.picks):
		if s["kind"] == "face":
			list.append([s["body"], s["n"], Color(U.C_ACCENT, 0.55)])
	if part.data.has("body") and part.tool in ["join", "subtract", "common"]:
		list.append([part.data["body"], 0, Color(U.C_ACCENT, 0.4)])
	if part.hover != null and part.hover["kind"] in ["face", "body"]:
		list.append([part.hover["body"], part.hover.get("n", 0), Color(1, 1, 1, 0.3)])
	for id: int in ([part.marked] if part.marked != 0 else []) + (part.sources if part.tool in part.COPIES else []):
		for f: Array in _faces_of(id):
			list.append([f[0], f[1], Color(U.C_SNAP, 0.35)])
	var key := str(list)
	if key == _face_key:
		return
	_face_key = key
	var r := U.Ribbons.new()
	for h: Array in list:
		if not part.bodies.has(h[0]) or part.bodies[h[0]]["mesh"] == null:
			continue
		var p: PackedVector3Array = ui.cad.face_triangles(h[0], h[1])
		var c := PackedColorArray()
		c.resize(p.size())
		c.fill(h[2])
		r.v.append_array(p)
		r.c.append_array(c)
	r.commit(_face_mesh)

## The faces that a feature made: [solid, face]. The result stays until the solid changes.
func _faces_of(feature: int) -> Array:
	var out := []
	for id: int in part.bodies:
		var b: Dictionary = part.bodies[id]
		if not b["solid"]:   # Also a hidden solid
			continue
		if not b.has("made"):
			var made := {}
			var by: Array = ui.cad.exec({"cmd": "face_features", "body": id}).get("features", [])   # One command for all faces.
			for i in by.size():
				var f := int(by[i])
				if not made.has(f):
					made[f] = []
				made[f].append([id, i + 1])
			b["made"] = made
		out.append_array(b["made"].get(feature, []))
	return out

## The lines around these areas. A line between two of the areas is not in the result.
func _outline(id: int, areas: Array) -> Array[PackedVector2Array]:
	var ends := {}
	for a: Array in areas:
		var i: int = part.area_pick._area_at(id, U.v2(a))
		if i < 0:
			continue
		var t: PackedVector2Array = part.area_pick._areas(id)[i]["tris"]
		for k in range(0, t.size() - 2, 3):
			for e in 3:
				var p := t[k + e].snappedf(1e-3)
				var q := t[k + (e + 1) % 3].snappedf(1e-3)
				var key := [p, q] if p < q else [q, p]
				if not ends.erase(key):   # The second triangle at a line removes it. Thus only the outer lines stay.
					ends[key] = true
	var near := {}
	for k: Array in ends:
		for e in 2:
			if not near.has(k[e]):
				near[k[e]] = []
			near[k[e]].append(k[1 - e])
	var out: Array[PackedVector2Array] = []
	for k: Array in ends.keys():
		if not ends.has(k):
			continue
		var line := PackedVector2Array([k[0]])
		var at: Vector2 = k[0]
		var more := true
		while more:
			more = false
			for q: Vector2 in near[at]:
				if ends.erase([at, q] if at < q else [q, at]):
					line.append(q)
					at = q
					more = true
					break
		out.append(line)
	return out

func _lift(v: SketchView, l: PackedVector2Array, z: float) -> PackedVector3Array:
	var out := PackedVector3Array()
	for p in l:
		out.append(v.transform * Vector3(p.x, p.y, z))
	return out

static func _hexagon(at: Vector2, radius: float) -> PackedVector2Array:
	var out := PackedVector2Array()
	for i in 7:
		out.append(at + Vector2.from_angle(TAU * i / 6.0) * radius)
	return out

## Radius of the head of the hole, for the preview.
func _head_radius() -> float:
	return part._size * (0.9 if part.head == 1 else 1.0) if part._screw.is_empty() else (float(part._screw["nut"]) + 0.4) / sqrt(3.0) if part.head == part.NUT else float(part._screw[part.SCREW_HEADS[part.head]]) * 0.5

func _edge(r: U.Ribbons3, s: Dictionary, w: float, c: Color) -> void:
	if not s.has("line"):
		s["line"] = ui.cad.edge_points(s["body"], s["n"]) if ui.cad.has_method("edge_points") else PackedVector3Array()
	if (s["line"] as PackedVector3Array).is_empty():
		r.dot3(s["p"], w * 2.0, c)
	else:
		r.path3(s["line"], w, c)

## The centre of a sketch, or its only point
func _middle(id: int) -> Vector2:
	return (part.sketches[id] as SketchView).hole_points()[0] if part._is_tip(id) else (part.sketches[id] as SketchView).bounds().get_center()
