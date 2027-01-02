# SPDX-License-Identifier: LGPL-2.1-or-later
# The calculation for "Apart": the direction and the distance in which each solid leaves the solid that holds it. It has no display.
# A flat contact blocks one direction. A pin in a hole permits only its axis. A joint of the user gives its own axis.
extends RefCounted

const U := preload("util.gd")
const NEAR := 0.5              # Millimetres. Two faces with a smaller gap are a contact. Printed parts have a gap.
const INTO := 0.1              # Millimetres. Two faces can also go into each other by this distance.
const FEW := 400               # Faces of one solid. The app does not read more of them.
const AXES := [Vector3.BACK, Vector3.FORWARD, Vector3.RIGHT, Vector3.LEFT, Vector3.UP, Vector3.DOWN]

var boxes := {}                # Solid -> AABB
var faces := {}                # Solid -> [{box, and n and d of a flat face, or at, dir, r and hole of a round one}]
var joints: Array = []
var _work: Array = []          # [solid, number of its next face, number of its last face]

## meshes: solid -> Mesh. Call read() until it gives true.
func start(cad: Object, meshes: Dictionary, joints_: Array) -> void:
	boxes = {}
	faces = {}
	_work = []
	joints = joints_
	for b: int in meshes:
		if meshes[b] == null or meshes[b].get_surface_count() == 0:
			continue
		boxes[b] = meshes[b].get_aabb()
		faces[b] = []
		@warning_ignore("integer_division")
		var t: int = maxi(meshes[b].surface_get_array_index_len(0), 0) / 3
		if t == 0:
			@warning_ignore("integer_division")
			t = meshes[b].surface_get_array_len(0) / 3
		_work.append([b, 1, mini(int(cad.pick_face(b, t - 1)), FEW)])

## Reads faces for this number of milliseconds. Gives true when all are ready.
func read(cad: Object, ms: float) -> bool:
	var end := Time.get_ticks_usec() + int(ms * 1000.0)
	while not _work.is_empty():
		var w: Array = _work[-1]
		if w[1] > w[2]:
			_work.pop_back()
			continue
		_face(cad, w[0], w[1])
		w[1] += 1
		if Time.get_ticks_usec() > end:
			break
	return _work.is_empty()

func _face(cad: Object, b: int, n: int) -> void:
	var t: PackedVector3Array = cad.face_triangles(b, n)
	if t.size() < 3:
		return
	var box := AABB(t[0], Vector3.ZERO)
	for p: Vector3 in t:
		box = box.expand(p)
	var wide := box.grow(NEAR)
	if not boxes.keys().any(func(o: int) -> bool: return o != b and wide.intersects(boxes[o])):
		return   # Most faces are not near a different solid.
	var i: Dictionary = cad.exec({"cmd": "face_info", "body": b, "face": n})
	if not i.get("ok", false):
		return
	if i["planar"]:
		var d := U.v3(i["normal"])
		faces[b].append({"box": box, "n": d, "d": d.dot(U.v3(i["origin"]))})
	elif i["kind"] == "cylinder":
		var a: Dictionary = cad.exec({"cmd": "joint.axis", "on": b, "face": n})
		if a.get("ok", false):
			var at := U.v3(a["at"])
			var dir := U.v3(a["dir"])
			var out := (t[1] - t[0]).cross(t[2] - t[0])   # It points out of the solid.
			var mid := (t[0] + t[1] + t[2]) / 3.0 - at
			faces[b].append({"box": box, "at": at, "dir": dir, "r": float(i["radius"]), "hole": out.dot(mid - dir * mid.dot(dir)) < 0.0})

## The contacts of two solids: {blocked: normals that point from the first solid to the second one, axes: of pins in holes, weight}
func contacts(a: int, b: int) -> Dictionary:
	var out := {"blocked": [], "axes": [], "weight": 0.0}
	if not boxes[a].grow(NEAR).intersects(boxes[b]):
		return out
	for p: Dictionary in faces[a]:
		for q: Dictionary in faces[b]:
			if p.has("n") != q.has("n"):
				continue
			var both: AABB = p["box"].grow(NEAR).intersection(q["box"])
			if both.size == Vector3.ZERO:
				continue
			if p.has("n"):
				var gap: float = -q["d"] - p["d"]
				var s := [both.size.x, both.size.y, both.size.z]
				s.sort()
				if p["n"].dot(q["n"]) < -0.999 and gap > -INTO and gap < NEAR and s[1] > NEAR * 1.2:
					out["blocked"].append([p["n"], s[1] * s[2]])
					out["weight"] += s[1] * s[2]
			elif p["hole"] != q["hole"] and absf(p["dir"].dot(q["dir"])) > 0.9999 and absf(p["r"] - q["r"]) < maxf(1.0, p["r"] * 0.15):
				var v: Vector3 = q["at"] - p["at"]
				if (v - p["dir"] * v.dot(p["dir"])).length() < NEAR:
					out["axes"].append(p["dir"])
					out["weight"] += 2.0 * PI * minf(p["r"], q["r"]) * both.size.length()
	return out

## The distance along d after which the box b is past the box a
static func past(a: AABB, b: AABB, d: Vector3) -> float:
	return maxf(0.0, a.get_support(d).dot(d) - b.get_support(-d).dot(d))

## The best direction of b away from a
func direction(a: int, b: int, c: Dictionary, joint: Variant = null) -> Vector3:
	var all := {}   # Direction -> weight
	for n: Array in c["blocked"]:
		all[n[0]] = float(all.get(n[0], 0.0)) + n[1]
	for d: Vector3 in c["axes"]:
		all[d] = all.get(d, 0.0) + 1e6
		all[-d] = all.get(-d, 0.0) + 1e6
	if joint != null:
		all[joint] = all.get(joint, 0.0) + 1e9
		all[-joint] = all.get(-joint, 0.0) + 1e9
	for d: Vector3 in AXES:
		if not all.has(d):
			all[d] = 0.001
	var best := Vector3.BACK
	var most := [-1, -1.0, -INF]
	for d: Vector3 in all:
		var free: bool = c["blocked"].all(func(n: Array) -> bool: return d.dot(n[0]) > -0.01) and c["axes"].all(func(x: Vector3) -> bool: return absf(d.dot(x)) > 0.99)
		var v := [int(free), snappedf(all[d], 0.001), -snappedf(past(boxes[a], boxes[b], d), 0.01)]
		if v > most:
			most = v
			best = d
	return best

## Solid -> {from: the solid that holds it or 0, way: Vector3 in millimetres}. Each solid also moves with the solid that holds it.
func ways() -> Dictionary:
	var out := {}
	if boxes.is_empty():
		return out
	var whole: AABB = boxes.values()[0]
	for b: AABB in boxes.values():
		whole = whole.merge(b)
	var gap := maxf(3.0, whole.size.length() * 0.06)
	var links := {}   # Solid -> {other solid: contacts}
	var axis := {}    # [solid, other solid] -> axis of the joint
	for b: int in boxes:
		links[b] = {}
	for j: Dictionary in joints:
		if not j.get("gone", false):
			axis[[int(j["body"]), int(j["to"])]] = U.v3(j["dir"]).normalized()
	var ids := boxes.keys()
	for i in ids.size():
		for k in i:
			var c := contacts(ids[i], ids[k])
			var joined: bool = axis.has([ids[i], ids[k]]) or axis.has([ids[k], ids[i]])
			if c["weight"] > 0.0 or joined:
				if joined:
					c["weight"] += 1e9
				links[ids[i]][ids[k]] = c
				links[ids[k]][ids[i]] = {"blocked": c["blocked"].map(func(n: Array) -> Array: return [-n[0], n[1]]), "axes": c["axes"], "weight": c["weight"]}
	ids.sort_custom(func(x: int, y: int) -> bool: return boxes[x].get_volume() > boxes[y].get_volume())
	# The largest solid of each group stays. Then the solid with the largest contact comes next.
	for first: int in ids:
		if out.has(first):
			continue
		var d: Vector3 = boxes[first].get_center() - whole.get_center()
		out[first] = {"from": 0, "way": Vector3.ZERO if first == ids[0] else (d.normalized() if d.length() > 0.01 else Vector3.BACK) * (d.length() + gap)}
		var group := [first]
		while true:
			var best := [0.0, 0, 0]
			for a: int in group:
				for b: int in links[a]:
					if not out.has(b) and links[a][b]["weight"] > best[0]:
						best = [links[a][b]["weight"], a, b]
			if best[1] == 0:
				break
			var a: int = best[1]
			var b: int = best[2]
			var way := direction(a, b, links[a][b], axis.get([b, a], axis.get([a, b])))
			out[b] = {"from": a, "way": way * (past(boxes[a], boxes[b], way) + gap)}
			group.append(b)
	_order(out, links, gap)
	return out

## Some solids must go farther than a different one in the same direction: the head of a screw on a lid, or a lid above the solids in a case.
func _order(all: Dictionary, links: Dictionary, gap: float) -> void:
	var pairs: Array = []   # [near solid, far solid, direction of the far one, pin: the sequence can change]
	for b: int in all:
		var d: Vector3 = all[b]["way"].normalized()
		if all[b]["from"] == 0:
			continue
		for a: int in all:
			if a == b:
				continue
			var c: Dictionary = links[a].get(b, {"blocked": [], "axes": []})
			var level: Vector3 = d * (boxes[a].get_center() - boxes[b].get_center()).dot(d)
			if c["blocked"].any(func(n: Array) -> bool: return d.dot(n[0]) > 0.9) or past(boxes[a], boxes[b], d) < NEAR and boxes[a].intersects(AABB(boxes[b].position + level, boxes[b].size)):
				pairs.append([a, b, d, false])
			elif c["axes"].any(func(x: Vector3) -> bool: return absf(d.dot(x)) > 0.9):
				pairs.append([a, b, d, true])
	for turn in all.size():
		var at := places(all, 1.0)
		var changed := false
		for p: Array in pairs:
			var a: int = p[0]
			var b: int = p[1]
			var d: Vector3 = p[2]
			if p[3] and at[b].dot(d) <= at[a].dot(d):
				continue
			var more := past(AABB(boxes[a].position + at[a], boxes[a].size), AABB(boxes[b].position + at[b], boxes[b].size), d)
			if more > 0.01:
				all[b]["way"] += d * (more + gap)
				at = places(all, 1.0)
				changed = true
		if not changed:
			return

## The movement of each solid at this amount: 0 is the normal position, 1 is the full distance.
static func places(all: Dictionary, amount: float) -> Dictionary:
	var out := {}
	for b: int in all:
		var v := Vector3.ZERO
		var i := b
		while i != 0:
			v += all[i]["way"]
			i = all[i]["from"]
		out[b] = v * amount
	return out
