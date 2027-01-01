# SPDX-License-Identifier: LGPL-2.1-or-later
# The real sizes that the user gave in the photo become dimensions of the curves that the app copies from it.
# Thus the user does not type a size from the caliper two times.
extends RefCounted

const U := preload("res://vr/util.gd")
const PIXELS := 4.0       # The two methods for edges give positions with this difference at most.
const PART := 0.015       # Of the size

## Finds the dimension for each real size: [type, first reference, second reference or {}, size]. A reference is {geo, pos}.
## list: the curves in pixels, as VrPhoto.curve() gives them. ids: their numbers in the sketch. sizes: see list() in photo_sizes.gd. m: from the pixels to the plane
static func find(ids: Array, list: Array, sizes: Array, m: Transform2D) -> Array:
	var points: Array = []   # [position, geo, pos]
	for i in list.size():
		var c: Dictionary = list[i]
		var g := int(ids[i])
		if c["type"] != "line":
			points.append([m * (c["center"] as Vector2), g, 3])
		if c["type"] != "circle":
			var arc: bool = c["type"] == "arc"   # The core draws an arc in the opposite direction.
			points.append([m * (c["a"] as Vector2), g, 2 if arc else 1])
			points.append([m * (c["b"] as Vector2), g, 1 if arc else 2])
	var out: Array = []
	for s: Dictionary in sizes:
		if s["real"] <= 0.0:
			continue
		var near := maxf(PIXELS * m.x.length(), PART * float(s["now"]))
		var a: Vector2 = s["a"]
		var b: Vector2 = s["b"]
		if s["circle"]:
			for i in list.size():
				if list[i]["type"] == "circle" and (m * (list[i]["center"] as Vector2)).distance_to((a + b) * 0.5) < near and absf(2.0 * float(list[i]["radius"]) * m.x.length() - s["now"]) < near:
					out.append(["diameter", {"geo": int(ids[i]), "pos": 0}, {}, s["real"]])
					break
			continue
		var p: Variant = _nearest(points, a, near)
		var q: Variant = _nearest(points, b, near)
		if p == null or q == null or (p[0] as Vector2).distance_to(q[0]) < near:
			continue
		for i in list.size():   # The two ends of one line: its length
			var ends: Array = points.filter(func(k: Array) -> bool: return k[1] == int(ids[i]) and ((k[0] as Vector2).distance_to(p[0]) < 1e-3 or (k[0] as Vector2).distance_to(q[0]) < 1e-3))
			if list[i]["type"] == "line" and ends.size() == 2:
				p = ends[0]
				q = ends[1]
				break
		if p[1] == q[1] and p[2] != 3 and q[2] != 3 and list[ids.find(p[1])]["type"] == "line":
			out.append(["distance", {"geo": p[1], "pos": 0}, {}, s["real"]])
		else:
			out.append(["distance", {"geo": p[1], "pos": p[2]}, {"geo": q[1], "pos": q[2]}, s["real"]])
	return out

static func _nearest(points: Array, at: Vector2, near: float) -> Variant:
	var best: Variant = null
	for p: Array in points:
		var d := at.distance_to(p[0])
		if d < near:
			near = d
			best = p
	return best

## Adds the dimensions to the open sketch. Gives their number. A dimension that is not possible is not necessary.
static func apply(ids: Array, list: Array, sizes: Array, m: Transform2D, ui: Node) -> int:
	var n := 0
	for d: Array in find(ids, list, sizes, m):
		var cmd := {"cmd": "sketch.constrain", "type": d[0], "a": d[1], "expr": U.num(float(d[3]), 5)}
		if not d[2].is_empty():
			cmd["b"] = d[2]
		if ui.exec(cmd, true).get("ok", false):
			n += 1
	return n
