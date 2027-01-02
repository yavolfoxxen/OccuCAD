# SPDX-License-Identifier: LGPL-2.1-or-later
# The types of dimension that a selection can have: centre or edge of a circle, the sizes of an arc, and the diameter to an axis.
# SketchEditor asks for the type and the value. SketchView draws the lines between the two ends.
extends RefCounted

const U := preload("util.gd")
const ALL := ["distance", "distance_x", "distance_y", "radius", "diameter", "angle", "gap", "far", "axis_diameter", "arc_length", "arc_angle"]
const EDGES := ["gap", "distance", "far"]
const AXIS := ["distance", "axis_diameter"]
const ARC := ["radius", "diameter", "arc_angle", "arc_length"]
const NAMES := {"distance": "Distance", "distance_x": "Distance in X", "distance_y": "Distance in Y", "radius": "Radius", "diameter": "Diameter", "angle": "Angle",
	"gap": "Nearest edge", "far": "Farthest edge", "axis_diameter": "Diameter to the axis", "arc_length": "Length of the arc", "arc_angle": "Angle of the arc"}

var last := {}   # The types of one group -> the type that the user selected last

static func unit(t: String) -> String:
	return "\u00b0" if t in ["angle", "arc_angle"] else "mm"

static func _round(view: Node3D, r: Dictionary) -> bool:
	return int(r["pos"]) == 0 and view.types.get(int(r["geo"]), "") in ["circle", "arc"]

static func _straight(view: Node3D, r: Dictionary) -> bool:
	return int(r["pos"]) == 0 and (int(r["geo"]) < 0 or view.types.get(int(r["geo"]), "") == "line")

static func _center(r: Dictionary) -> Dictionary:
	return {"geo": r["geo"], "pos": 3}

static func _same_center(view: Node3D, r: Array) -> bool:
	return (view.point_of(_center(r[0])) as Vector2).distance_to(view.point_of(_center(r[1]))) < 1e-5

## The types for these elements. Empty: the selection has only one type, or two points.
static func types(view: Node3D, r: Array) -> Array:
	if r.size() == 1:
		return ARC if _round(view, r[0]) and view.types[int(r[0]["geo"])] == "arc" else []
	if r.size() != 2:
		return []
	if _round(view, r[0]) or _round(view, r[1]):
		return [] if _round(view, r[0]) and _round(view, r[1]) and _same_center(view, r) else EDGES
	var axis: bool = r.any(func(q: Dictionary) -> bool: return _straight(view, q) and (int(q["geo"]) < 0 or view.guides.has(int(q["geo"]))))
	if not axis:
		return []
	if _straight(view, r[0]) and _straight(view, r[1]):
		var a: PackedVector2Array = view._line_of(int(r[0]["geo"]))
		var b: PackedVector2Array = view._line_of(int(r[1]["geo"]))
		return AXIS if absf((a[1] - a[0]).normalized().cross((b[1] - b[0]).normalized())) < 2e-4 else []
	return AXIS

## The two elements as the core needs them for this type.
static func refs(view: Node3D, t: String, r: Array) -> Array:
	if r.size() < 2:
		return r
	var a: Dictionary = r[0]
	var b: Dictionary = r[1]
	if t == "distance" and not (_round(view, a) and _round(view, b) and _same_center(view, r)):
		a = _center(a) if _round(view, a) else a
		b = _center(b) if _round(view, b) else b
	if _straight(view, a) and (not _straight(view, b) or int(a["geo"]) < 0 or (view.guides.has(int(a["geo"])) and int(b["geo"]) > 0)):   # The line, or the axis, is the second one.
		var s := a
		a = b
		b = s
	if _straight(view, a) and _straight(view, b):
		a = {"geo": a["geo"], "pos": 1}
	return [a, b]

## The command without a value, and the measured value
static func command(view: Node3D, t: String, r: Array) -> Dictionary:
	var q := refs(view, t, r)
	var c := {"cmd": "sketch.constrain", "type": t, "a": q[0]}
	if q.size() > 1:
		c["b"] = q[1]
	return c

static func value(view: Node3D, t: String, r: Array) -> float:
	var g := int(r[0]["geo"])
	match t:
		"radius":
			return view.radius_of(g)
		"diameter":
			return view.radius_of(g) * 2.0
		"arc_angle":
			return rad_to_deg(span(view, g))
		"arc_length":
			return span(view, g) * view.radius_of(g)
	var e := ends(view, t, refs(view, t, r))
	return e[0].distance_to(e[1]) if e.size() == 2 else 0.0

static func span(view: Node3D, g: int) -> float:
	var l: PackedVector2Array = view.lines[g]
	var o: Vector2 = view.point_of({"geo": g, "pos": 3})
	var s := fposmod((l[-1] - o).angle() - (l[0] - o).angle(), TAU)
	return s if s > 1e-9 else TAU

## The two points between which the dimension goes, or []. q: from refs()
static func ends(view: Node3D, t: String, q: Array) -> PackedVector2Array:
	if q.size() < 2:
		return PackedVector2Array()
	var at: Array[Vector2] = []
	var radius: Array[float] = []
	for r: Dictionary in q:
		var p: Variant = view.point_of(_center(r) if _round(view, r) else r)
		radius.append(view.radius_of(int(r["geo"])) if _round(view, r) else 0.0)
		if p == null:
			var l: PackedVector2Array = view._line_of(int(r["geo"]))
			if at.is_empty() or l.size() < 2:
				return PackedVector2Array()
			p = l[0] if l[0].is_equal_approx(l[1]) else l[0] + (at[0] - l[0]).project((l[1] - l[0]).normalized())
		at.append(p)
	if t == "axis_diameter":
		return PackedVector2Array([at[0], at[1] * 2.0 - at[0]])
	if t == "distance" and radius[0] > 0.0 and radius[1] > 0.0:   # Two circles with a common centre
		return PackedVector2Array([at[0] + Vector2(radius[0], 0), at[0] + Vector2(radius[1], 0)])
	if not t in ["gap", "far"]:
		return PackedVector2Array(at)
	var d := at[1] - at[0]
	var u := d.normalized() if d.length() > 1e-9 else Vector2.RIGHT
	if d.length() < 1e-9 and _straight(view, q[1]):
		var l: PackedVector2Array = view._line_of(int(q[1]["geo"]))
		u = (l[1] - l[0]).normalized().orthogonal()
	var far := 1.0 if t == "gap" else -1.0
	if _straight(view, q[1]) or d.length() >= maxf(radius[0], radius[1]):
		return PackedVector2Array([at[0] + u * radius[0] * far, at[1] - u * radius[1] * far])
	if radius[0] >= radius[1]:   # One is in the other: the smallest or the largest wall between them
		return PackedVector2Array([at[0] + u * radius[0] * far, at[1] + u * radius[1] * far])
	return PackedVector2Array([at[0] - u * radius[0] * far, at[1] - u * radius[1] * far])

## The type to show first: the one that the user selected last, or the first one.
func first(l: Array) -> String:
	return last.get(l, l[0])

func next(l: Array, t: String, step: int) -> String:
	last[l] = l[posmod(l.find(t) + step, l.size())]
	return last[l]

## The selected dimension as elements that types() knows: the centre of a circle becomes the circle.
static func _elements(view: Node3D, k: Dictionary) -> Array:
	var r: Array = []
	for f: String in ["a", "b"]:
		if k.get(f) is Dictionary and int(k[f].get("geo", 0)) != 0:
			var q := {"geo": int(k[f]["geo"]), "pos": int(k[f].get("pos", 0))}
			if q["pos"] == 3 and view.types.get(q["geo"], "") in ["circle", "arc"]:
				q["pos"] = 0
			r.append(q)
	return r

## The types that this finished dimension can have
static func others(view: Node3D, k: Dictionary) -> Array:
	var r := _elements(view, k)
	if r.is_empty():
		return []
	var l := types(view, r)
	if l.is_empty() and r.size() == 1 and _round(view, r[0]):
		l = ["diameter", "radius"]
	return l if k["type"] in l else []

## Changes the type of a finished dimension. The sketch does not move. Gives the new id, or 0.
func change(ui: Node3D, view: Node3D, k: Dictionary, step: int) -> int:
	var r := _elements(view, k)
	var l := others(view, k)
	var old: String = k["type"]
	if l.size() < 2 or step == 0:
		return 0
	var t: String = l[posmod(l.find(old) + step, l.size())]
	var c := command(view, t, r)
	var e := str(k.get("expr", ""))
	if k.get("reference", false):
		c["reference"] = true
	elif t in ["diameter", "axis_diameter"] and old in ["radius", "distance"]:
		c["expr"] = U.num(e.to_float() * 2.0, 6) if e.is_valid_float() else "2 * (%s)" % e
	elif t in ["radius", "distance"] and old in ["diameter", "axis_diameter"]:
		c["expr"] = U.num(e.to_float() / 2.0, 6) if e.is_valid_float() else "(%s) / 2" % e
	else:
		c["expr"] = U.num(value(view, t, r), 6)
	ui.exec({"cmd": "group.begin", "name": "Change the type of a dimension"}, true)
	var ok: bool = ui.exec({"cmd": "sketch.unconstrain", "constraint": k["id"]}, true).get("ok", false)
	var got: Dictionary = ui.exec(c) if ok else {}
	ok = got.get("ok", false)
	if ok and str(k.get("name", "")) != "":
		ok = ui.exec({"cmd": "sketch.name_size", "constraint": got["constraint"], "name": k["name"]}).get("ok", false)
	ui.exec({"cmd": "group.end" if ok else "group.cancel"}, true)
	if not ok:
		return 0
	ui.toast(NAMES[t])
	return int(got["constraint"])
