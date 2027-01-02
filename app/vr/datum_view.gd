# SPDX-License-Identifier: LGPL-2.1-or-later
# Shows the construction planes, axes and points of the part, and finds the one below the pointer.
# The core calculates their position (the features "datum"). datum_tool.gd makes them.
extends RefCounted

const U := preload("util.gd")
const COLOR := Color("35c9c0")
const NEAR := {"point": 0.02, "axis": 0.018}   # The angle between the pointer and the item, in radians

var ui: Node3D
var part: RefCounted
var shown := true            # "Show construction" changes this. The part does not change.
var _items: Array[Dictionary] = []
var _of := {}                # The state of `_items`
var _before := 0             # `_items` has only the objects before this feature. 0: all

## The objects that the user can see: {id, kind, frame, size}
func items() -> Array[Dictionary]:
	var before: int = int(part.data["feature"]) if part.changing() else 0
	if is_same(ui.state, _of) and before == _before:
		return _items
	_of = ui.state
	_before = before
	_items = []
	for f: Dictionary in ui.state.get("features", []):
		if int(f["id"]) == before:
			break
		if f.get("type") == "datum" and f.has("origin") and not f.get("hidden", false) and not f.get("suppressed", false) and str(f.get("error", "")) == "" and not part._later.has(int(f["id"])):
			_items.append({"id": int(f["id"]), "kind": f["kind"], "frame": frame(f), "size": float(f.get("size", 0.0))})
	return _items

static func frame(r: Dictionary) -> Transform3D:
	var z := U.v3(r["normal"])
	var x := U.v3(r["xdir"])
	return Transform3D(Basis(x, z.cross(x), z), U.v3(r["origin"]))

func item(id: int) -> Dictionary:
	for q in items():
		if q["id"] == id:
			return q
	return {}

## Half of the size in the display. A small object stays visible.
func half(size: float) -> float:
	return maxf(size * 0.6, 0.05 / ui.view.mm())

func corners(t: Transform3D, size: float) -> PackedVector3Array:
	var s := half(size)
	return PackedVector3Array([t * Vector3(-s, -s, 0), t * Vector3(s, -s, 0), t * Vector3(s, s, 0), t * Vector3(-s, s, 0)])

## The nearest object of these kinds: {kind: "datum", id, datum, p}, or null. far: the distance of the solid on the ray.
## border: a plane counts only at its border. Thus it does not hide the items behind it.
func find(o: Vector3, d: Vector3, kinds: Array, far := INF, border := false) -> Variant:
	if not shown:
		return null
	var out: Variant = null
	for kind: String in ["point", "axis"]:   # A point has priority over an axis, and an axis over a plane.
		var best: float = NEAR[kind]
		for q in items():
			if q["kind"] != kind or not kind in kinds:
				continue
			var t: Transform3D = q["frame"]
			var p := t.origin
			if kind == "axis":
				p += t.basis.z * clampf(U.ray_axis(o, d, t.origin, t.basis.z), -half(q["size"]), half(q["size"]))
			var a := d.angle_to(p - o)
			if a < best and p.distance_to(o) < far and not ui.section.hides(p):
				best = a
				out = _hit(q, p)
		if out != null:
			return out
	for q in items() if "plane" in kinds else [] as Array[Dictionary]:
		var t: Transform3D = q["frame"]
		var p: Variant = U.ray_plane(o, d, t.origin, t.basis.z)
		if p == null:
			continue
		var l := t.affine_inverse() * (p as Vector3)
		var s := half(q["size"])
		var side := maxf(absf(l.x), absf(l.y))
		var away := (p as Vector3).distance_to(o)
		if side < s + away * 0.01 and away < far and (not border or side > s - away * 0.015) and not ui.section.hides(p):
			far = away
			out = _hit(q, p)
	return out

static func _hit(q: Dictionary, p: Vector3) -> Dictionary:
	return {"kind": "datum", "id": q["id"], "datum": q["kind"], "feature": q["id"], "facts": "", "p": p if q["kind"] != "point" else q["frame"].origin}

## on: the numbers of the selected objects. hot: the object below the pointer, or 0
func draw(r: U.Ribbons3, w: float, on: Array, hot: int) -> void:
	for q in items() if shown else [] as Array[Dictionary]:
		var c: Color = Color.WHITE if q["id"] == hot else U.C_ACCENT if q["id"] in on else COLOR
		mark(r, w * (1.8 if c != COLOR else 1.0), q["kind"], q["frame"], q["size"], c)

## Draws one object. datum_tool.gd uses it for the preview.
func mark(r: U.Ribbons3, w: float, kind: String, t: Transform3D, size: float, c: Color) -> void:
	match kind:
		"plane":
			var l := corners(t, size)
			r.quad3(l[0], l[1], l[2], l[3], Color(c, 0.12 if c == COLOR else 0.25))
			for i in 4:
				r.seg3(l[i], l[(i + 1) % 4], w, c)
		"axis":
			var a := t.basis.z * half(size)
			for i in 9:   # A long and a short part, as on a drawing
				r.seg3(t.origin + a * (-1.0 + i * 2.0 / 9.0), t.origin + a * (-1.0 + (i + (0.8 if i % 2 == 0 else 0.35)) * 2.0 / 9.0), w, c)
		"point":
			var s: float = 0.006 / ui.view.mm()
			for a: Vector3 in [t.basis.x, t.basis.y, t.basis.z]:
				r.seg3(t.origin - a * s, t.origin + a * s, w, c)
			r.dot3(t.origin, w * 2.5, c)

## The fields of a feature that uses this plane as its mirror plane, its cut or its axis
static func field(h: Dictionary) -> Dictionary:
	return {"axis_datum": h["id"]} if h["datum"] == "axis" else {"plane_sketch": h["id"]}
