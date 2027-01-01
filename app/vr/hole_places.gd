# SPDX-License-Identifier: LGPL-2.1-or-later
# The positions of "Hole" and "Screw post" on a flat face: one hole, one at each corner, or some on a circle. The pointer sets the distance for all of them.
# The sketch of the holes gets guide lines and one dimension, so that one number changes all positions later.
extends RefCounted

const U := preload("util.gd")
const SketchView := preload("sketch_view.gd")
const NAMES := {"one": "One hole", "corners": "A hole at each corner", "circle": "Holes on a circle"}
const MOST := 24

var part: Object
var mode := "one"
var number := 4
var _key := []             # The face of `_info`: [solid, face]
var _info := {}            # The result of `face_corners`

func clear() -> void:
	mode = "one"
	refresh()

## The solid changed.
func refresh() -> void:
	_key = []
	_info = {}

func _read(body: int, face: int) -> void:
	if _key != [body, face]:
		_key = [body, face]
		_info = part.ui.cad.exec({"cmd": "face_corners", "body": body, "face": face})

func modes() -> Array:
	return NAMES.keys() if not (_info.get("corners", []) as Array).is_empty() else ["one", "circle"]

## Thumbstick left or right: the type. Up or down: the number of holes on a circle.
func turn(x: int, y: int) -> void:
	if x != 0:
		var l := modes()
		mode = l[posmod(l.find(mode) + x, l.size())]
	elif y != 0 and mode == "circle":
		number = clampi(number + y, 2, MOST)
	else:
		return
	part.ui.toast(say(text()))
	part.ui.tick(0.3)

func text() -> String:
	return "%d holes on a circle" % number if mode == "circle" else NAMES[mode] if mode in modes() or _info.is_empty() else "One hole, because this face has no corners"

## "Screw post" uses the same positions.
func say(t: String) -> String:
	return t if part.tool != "screw_post" else t.replace("hole", "post").replace("Hole", "Post")

func how() -> String:
	return "  Thumbstick left or right: %s.%s" % [say(text()).to_lower(), " Up or down: the number." if mode == "circle" else ""]

## Changes the position below the pointer (`_find_spot()` in part_pick.gd) into the positions of all holes.
## Adds `all` (the positions) and `plan` (what `sketch()` needs). exact: the pointer before the snap.
func change(h: Dictionary, exact: Vector2) -> Dictionary:
	_read(h["body"], h["n"])
	if mode == "one" or not mode in modes():
		return h
	var at := Vector2(h["at"][0], h["at"][1])
	var grid: float = U.grid_step(part.ui.view.mm())
	var all := []
	var plan := {"mode": mode}
	if mode == "corners":
		var near := {}
		for c: Dictionary in _info["corners"]:
			if near.is_empty() or _v(c["at"]).distance_to(exact) < _v(near["at"]).distance_to(exact):
				near = c
		var d := minf((exact - _v(near["at"])).dot(_v(near["in"][0])), (exact - _v(near["at"])).dot(_v(near["in"][1])))
		var most := float(_info["most"])
		d = clampf(snappedf(d, grid), minf(grid, most), most)
		for c: Dictionary in _info["corners"]:
			all.append(corner(c, d))
			if c == near:
				at = all[-1]
		plan.merge({"distance": d, "corners": _info["corners"]})
		h["text"] = say("%d holes\n%s from the edges") % [all.size(), U.length(d)]
	else:
		var middle := Vector2.ZERO   # The center of the face is the origin of the sketch.
		var edge := 0
		if _info.has("round"):       # A hole in a round face moves the center of the face, but not the center of its outline.
			middle = _v(_info["round"]["center"])
			edge = int(_info["round"]["edge"])
		for c: Dictionary in _info.get("centers", []):
			if _v(c["at"]).distance_to(exact) < middle.distance_to(exact) - 1e-6:
				middle = _v(c["at"])
				edge = int(c["edge"])
		var r := maxf(snappedf(middle.distance_to(exact), grid), grid)
		var a := snappedf((exact - middle).angle(), deg_to_rad(15.0))
		for i in number:
			all.append(middle + Vector2.from_angle(a + TAU * i / number) * r)
		at = all[0]
		plan.merge({"center": middle, "edge": edge, "radius": r, "angle": a, "number": number})
		h["text"] = say("%d holes\nCircle %s") % [number, U.length(r * 2.0)]
	var t: Transform3D = SketchView.frame(h)
	h["at"] = [at.x, at.y]
	h["p"] = t * Vector3(at.x, at.y, 0.0)
	h["all"] = all
	h["plan"] = plan
	return h

static func _v(a: Array) -> Vector2:
	return Vector2(a[0], a[1])

## The point in the face that has the distance d from the two edges of a corner
static func corner(c: Dictionary, d: float) -> Vector2:
	var a := _v(c["in"][0])
	var b := _v(c["in"][1])
	return _v(c["at"]) + (a + b) * (d / (1.0 + a.dot(b)))

## Adds the points, the guide lines and the dimension to the open sketch. Gives the last result of the core.
func sketch(d: Dictionary, plan: Dictionary) -> Dictionary:
	return _corners(int(d["body"]), plan) if plan["mode"] == "corners" else _circle(int(d["body"]), plan)

func _run(c: Dictionary) -> Dictionary:
	return part.ui.exec(c)

## A guide circle at each corner touches the two edges. All circles are equal, so their radius is the distance from all edges.
func _corners(body: int, plan: Dictionary) -> Dictionary:
	var ids := {}
	for c: Dictionary in plan["corners"]:
		for e: float in c["edges"]:
			if not ids.has(int(e)):
				var r := _run({"cmd": "sketch.project", "body": body, "edges": [int(e)]})
				if not r.get("ok", false):
					return r
				ids[int(e)] = int(r["ids"][0])
	var first := 0
	var out := {}
	for c: Dictionary in plan["corners"]:
		var p := corner(c, plan["distance"])
		out = _run({"cmd": "sketch.add", "kind": "circle", "points": [[p.x, p.y]], "radius": plan["distance"], "construction": true})
		if not out.get("ok", false):
			return out
		var g := int(out["ids"][0])
		var l: Array = [{"type": "tangent", "a": {"geo": g, "pos": 0}, "b": {"geo": ids[int(c["edges"][0])], "pos": 0}}, {"type": "tangent", "a": {"geo": g, "pos": 0}, "b": {"geo": ids[int(c["edges"][1])], "pos": 0}}]
		l.append({"type": "radius", "a": {"geo": g, "pos": 0}, "expr": U.expr(plan["distance"])} if first == 0 else {"type": "equal", "a": {"geo": first, "pos": 0}, "b": {"geo": g, "pos": 0}})
		if first == 0:
			first = g
		for k: Dictionary in l:
			out = _run({"cmd": "sketch.constrain"}.merged(k))
			if not out.get("ok", false):
				return out
		out = _run({"cmd": "sketch.add", "kind": "point", "points": [[p.x, p.y]], "refs": [{"geo": g, "pos": 3}]})
		if not out.get("ok", false):
			return out
	return out

func _circle(body: int, plan: Dictionary) -> Dictionary:
	var m: Vector2 = plan["center"]
	var middle := {"geo": -1, "pos": 1}
	if plan["edge"] > 0:   # The holes follow the center of the round edge.
		var r := _run({"cmd": "sketch.project", "body": body, "edges": [plan["edge"]]})
		if not r.get("ok", false):
			return r
		middle = {"geo": int(r["ids"][0]), "pos": 3}
	var p := m + Vector2.from_angle(plan["angle"]) * float(plan["radius"])
	var out := _run({"cmd": "sketch.add", "kind": "circle", "points": [[m.x, m.y]], "refs": [middle], "radius": plan["radius"], "construction": true})
	if not out.get("ok", false):
		return out
	var ring := int(out["ids"][0])
	out = _run({"cmd": "sketch.constrain", "type": "diameter", "a": {"geo": ring, "pos": 0}, "expr": U.expr(float(plan["radius"]) * 2.0)})
	if out.get("ok", false):
		out = _run({"cmd": "sketch.add", "kind": "point", "points": [[p.x, p.y]]})
	if not out.get("ok", false):
		return out
	var one := int(out["ids"][0])
	out = _run({"cmd": "sketch.constrain", "type": "point_on", "a": {"geo": one, "pos": 3}, "b": {"geo": ring, "pos": 0}})
	var quarter := roundi(rad_to_deg(plan["angle"]) / 15.0)
	if out.get("ok", false) and quarter % 6 == 0:   # 0, 90, 180 or 270 degrees
		out = _run({"cmd": "sketch.constrain", "type": "horizontal" if quarter % 12 == 0 else "vertical", "a": {"geo": one, "pos": 3}, "b": {"geo": ring, "pos": 3}})
	if out.get("ok", false):
		out = _run({"cmd": "sketch.polar", "ids": [one], "center": [m.x, m.y], "count": plan["number"]})
	return out
