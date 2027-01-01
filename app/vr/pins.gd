# SPDX-License-Identifier: LGPL-2.1-or-later
# "Pins": the user sets pins on the cut face of a divided solid, so that the two sides fit together.
# The feature "pins" of the core has the sizes. Each change is a step of Undo.
# The screws and the clips of a lid use the same tool.
extends RefCounted

const U := preload("util.gd")
const SHAPES := {"round": "Round", "square": "Square", "dovetail": "Dovetail"}
const ON := {"back": "On the back side", "front": "On the front side", "loose": "Loose, with two holes"}
const START := {"pin_size": "5", "pin_depth": "5", "pin_gap": "0.1"}

var ui: Node3D
var frame := Transform3D.IDENTITY   # The cut face is on its XY plane.
var face := PackedVector2Array()    # Three corners for each triangle
var places: Array = []              # The places of the pins that the user sees: Vector2
var _key: Array = []

func setup(ui_: Node3D) -> void:
	ui = ui_

## The divided solid for new pins: of the selected solid, of the last arrow, or the last one in the history. Gives 0 if there is none.
func split_of(solids: Array, pulled: int) -> int:
	var out := 0
	for f: Dictionary in ui.state.get("features", []):
		if f.get("type") != "split" or f.has("sketch") or f.get("keep", "both") != "both" or f.get("suppressed", false):
			continue
		if int(f["id"]) == pulled or int(f["id"]) in solids:
			return int(f["id"])
		if solids.is_empty() or int(f.get("body", 0)) in solids:
			out = int(f["id"])
	return out

## The feature with the pins of this divided solid. Gives 0 if there is none.
func feature_of(split: int) -> int:
	for f: Dictionary in ui.state.get("features", []):
		if f.get("type") == "pins" and int(f.get("split", 0)) == split:
			return int(f["id"])
	return 0

## Reads the cut face again after a change of the part. id: the feature with the pins
func read(id: int, now: Array) -> void:
	var f: Dictionary = ui._feature(id)
	var key: Array = [id, f, now]
	if key == _key:
		return
	_key = key
	var r: Dictionary = ui.cad.exec({"cmd": "pins.info", "feature": id})
	if not r.get("ok", false):   # The core still calculates the split, or the split has an error.
		face.clear()
		places = []
		return
	frame = Transform3D(Basis(U.v3(r["x"]), U.v3(r["y"]), U.v3(r["normal"])), U.v3(r["origin"]))
	face.resize(r["face"].size() / 2)
	for i in face.size():
		face[i] = Vector2(r["face"][2 * i], r["face"][2 * i + 1])
	places = r["places"].map(func(p: Array) -> Vector2: return U.v2(p))

func is_lid(id: int) -> bool:
	return ui._feature(id).get("type") == "lid"

## The word for an item of this feature
func item(id: int) -> String:
	return "pin" if not is_lid(id) else "clip" if ui._feature(id).get("kind") == "clips" else "screw"

## The diameter of a pin, or of the post for a screw, or the width of a clip
func _size(f: Dictionary) -> float:
	if f.get("kind") == "clips":
		return _value(f, "clip_width")
	return float(f.get("usual", {}).get("post", 6.0)) if f.get("type") == "lid" else _value(f, "pin_size")

func _value(f: Dictionary, k: String) -> float:
	return float(ui.cad.exec({"cmd": "eval", "expr": str(f.get(k, START.get(k, "0")))}).get("value", 0.0))

## The point of the cut face below the pointer. "n" is the pin at this point, or -1.
func find(id: int, o: Vector3, d: Vector3) -> Variant:
	var p: Variant = U.ray_plane(o, d, frame.origin, frame.basis.z)
	if p == null:
		return null
	var l: Vector3 = frame.affine_inverse() * (p as Vector3)
	var q := Vector2(l.x, l.y)
	var near := maxf(_size(ui._feature(id)) * 0.5, (p as Vector3).distance_to(o) * 0.02)
	var n := -1
	for i in places.size():
		if (places[i] as Vector2).distance_to(q) < near:
			near = (places[i] as Vector2).distance_to(q)
			n = i
	if n < 0 and not inside(q):
		return null
	q = places[n] if n >= 0 else q.snappedf(0.5)
	return {"kind": "pin", "n": n, "at": q, "p": frame * Vector3(q.x, q.y, 0.0)}

func inside(q: Vector2) -> bool:
	for i in range(0, face.size() - 2, 3):
		if Geometry2D.point_is_inside_triangle(q, face[i], face[i + 1], face[i + 2]):
			return true
		for k in 3:   # A point on the line between two triangles is also in the face.
			if Geometry2D.get_closest_point_to_segment(q, face[i + k], face[i + (k + 1) % 3]).distance_to(q) < 0.001:
				return true
	return false

## Sets a pin at a new place, or removes the pin at this place.
func flip(id: int, h: Dictionary) -> void:
	var l := places.duplicate()
	if h["n"] >= 0:
		if l.size() == 1:
			ui.toast("One %s is necessary. For a lid without %ss, change its type in the table." % [item(id), item(id)] if is_lid(id) else "One pin is necessary. To remove all pins, delete the feature.", true)
			return
		l.remove_at(h["n"])
	else:
		l.append(h["at"])
	set_places(id, l)

func set_places(id: int, l: Array) -> void:
	if ui.exec({"cmd": "feature.edit", "feature": id, "places": l.map(func(p: Vector2) -> Array: return [p.x, p.y])}).get("ok", false):
		places = l   # The user sees the change immediately. The core needs more time for the solids.
		ui.tick(0.5)

## r: the lines of the part editor. w: their width
func draw(id: int, r: Variant, w: float, hover: Variant) -> void:
	for i in range(0, face.size() - 2, 3):
		var c := [0, 1, 2].map(func(k: int) -> Vector3: return frame * Vector3(face[i + k].x, face[i + k].y, 0.0))
		r.quad3(c[0], c[1], c[2], c[2], Color(U.C_ACCENT, 0.2))
	var f: Dictionary = ui._feature(id)
	var size := _size(f)
	var turn := deg_to_rad(float(ui.cad.exec({"cmd": "eval", "expr": str(f.get("pin_angle", "0"))}).get("value", 0.0)))
	for i in places.size():
		var on: bool = hover != null and hover["kind"] == "pin" and hover["n"] == i
		r.path3(outline(f.get("shape", "round"), places[i], size, turn), w * 2.0, U.C_BAD if on else U.C_SNAP)   # Red: the trigger removes it.
	if hover != null and hover["kind"] == "pin" and hover["n"] < 0:
		r.path3(outline(f.get("shape", "round"), hover["at"], size, turn), w * 2.0, Color.WHITE)

func outline(shape: String, at: Vector2, size: float, turn: float) -> PackedVector3Array:
	var l := PackedVector2Array()
	var k := size * 0.5
	match shape:
		"square":
			l = [Vector2(-k, -k), Vector2(k, -k), Vector2(k, k), Vector2(-k, k), Vector2(-k, -k)]
		"dovetail":   # Two lines through the face
			var box := Rect2(face[0] if not face.is_empty() else at, Vector2.ZERO)
			for p in face:
				box = box.expand(p)
			var u := Vector2.from_angle(turn)
			var side := u.orthogonal() * k
			var a := at
			var b := at
			for i in range(1, 101):   # The line stops at the end of the face.
				var s: float = box.size.length() * i / 100.0
				if inside(at + u * s):
					b = at + u * s
				if inside(at - u * s):
					a = at - u * s
			return PackedVector3Array([a - side, b - side, b + side, a + side, a - side].map(func(p: Vector2) -> Vector3: return frame * Vector3(p.x, p.y, 0.0)))
		_:
			for i in 25:
				l.append(Vector2.from_angle(TAU * i / 24.0) * k)
	var out := PackedVector3Array()
	for p in l:
		var q := at + p.rotated(turn)
		out.append(frame * Vector3(q.x, q.y, 0.0))
	return out
