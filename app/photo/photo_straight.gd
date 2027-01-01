# SPDX-License-Identifier: LGPL-2.1-or-later
# Constraints for the outline of a part that comes from a photo. A photo is never fully accurate, so the lines are almost straight.
# Almost horizontal and vertical lines become horizontal and vertical. If the part is turned, the lines follow its longest line.
# Holes of almost the same size become equal.
extends RefCounted

const ANGLE := 0.035       # 2 degrees
const MOST_ANGLE := 0.1    # For a short line: one pixel changes its angle more.
const SAME := 0.025        # Of the radius

## The constraints for these curves, as VrPhoto.curve() gives them. m: from the pixels to the plane. Gives [type, curve, second curve or -1].
static func find(list: Array, m: Transform2D) -> Array:
	var out: Array = []
	var dirs := {}           # Curve -> its vector on the plane
	var ref := -1
	for i in list.size():
		if list[i]["type"] == "line":
			dirs[i] = m.basis_xform((list[i]["b"] as Vector2) - (list[i]["a"] as Vector2))
			if ref < 0 or (dirs[i] as Vector2).length() > (dirs[ref] as Vector2).length():
				ref = i
	if dirs.size() > 2:
		var pixel := m.x.length()
		var main: float = (dirs[ref] as Vector2).angle()
		var level := absf(_off(main)) < ANGLE
		for i: int in dirs:
			var d: Vector2 = dirs[i]
			var turn := d.angle() - main
			if d.length() < 1e-6 or absf(_off(turn)) > minf(ANGLE + pixel / d.length(), MOST_ANGLE):
				continue
			if level:
				out.append(["vertical" if posmod(roundi(d.angle() / (PI / 2.0)), 2) == 1 else "horizontal", i, -1])
			elif i != ref:
				out.append(["perpendicular" if posmod(roundi(turn / (PI / 2.0)), 2) == 1 else "parallel", i, ref])
	var first: Array[int] = []   # One circle of each size
	for i in list.size():
		if list[i]["type"] != "circle":
			continue
		var r: float = list[i]["radius"]
		var found := -1
		for k in first:
			var q: float = list[k]["radius"]
			if absf(q - r) < maxf(1.0, q * SAME):
				found = k
				break
		if found < 0:
			first.append(i)
		else:
			out.append(["equal", i, found])
	return out

## The angle to the nearest quarter of a turn
static func _off(a: float) -> float:
	return a - roundf(a / (PI / 2.0)) * (PI / 2.0)

## Adds the constraints to the open sketch. ids: of the curves. A constraint that is not possible is not necessary.
static func apply(ids: Array, list: Array, m: Transform2D, ui: Node) -> void:
	for c: Array in find(list, m):
		var cmd := {"cmd": "sketch.constrain", "type": c[0], "a": {"geo": int(ids[c[1]]), "pos": 0}}
		if c[2] >= 0:
			cmd["b"] = {"geo": int(ids[c[2]]), "pos": 0}
		ui.exec(cmd, true)
