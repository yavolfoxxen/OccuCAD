# SPDX-License-Identifier: LGPL-2.1-or-later
# A turn of 90 degrees for a moved solid, a copy, an import or an inserted part: one row in the table of the feature.
extends RefCounted

const U := preload("util.gd")
const BUTTONS := ["quarter"]
const ANGLES := ["rx", "ry", "rz"]

var ui: Node3D

func rows(f: Dictionary) -> Array:
	if not f.has("rx"):
		return []
	var off: bool = ANGLES.any(func(k: String) -> bool: return not str(f.get(k, "0")).is_valid_float())   # A variable or a calculation gives the angle.
	return [[{"text": "Turn by 90\u00b0 about", "w": 0.5}] + range(3).map(func(i: int) -> Dictionary: return {"id": "quarter:%d" % i, "text": "XYZ"[i], "w": 1.0 / 6.0, "align": 1, "off": off})]

## The new angles. The core turns about X, then Y, then Z. axis: 0 to 2, an axis of the room.
static func turned(f: Dictionary, axis: int) -> Dictionary:
	var v := Vector3.ZERO
	for i in 3:
		v[i] = deg_to_rad(str(f.get(ANGLES[i], "0")).to_float())
	var dir := Vector3.ZERO
	dir[axis] = 1.0
	return angles(Basis(dir, PI / 2) * Basis.from_euler(v, EULER_ORDER_ZYX))

## The place for an import with its origin in the middle of a flat face and its Z axis away from the face. info: the result of `face_info`
static func on_face(info: Dictionary) -> Dictionary:
	var z := U.v3(info["normal"])
	var x := U.v3(info["xdir"])
	return angles(Basis(x, z.cross(x), z)).merged({"at": (info["origin"] as Array).map(func(v: float) -> float: return snappedf(v, 0.0001))})

static func angles(b: Basis) -> Dictionary:
	var q := b.orthonormalized().get_euler(EULER_ORDER_ZYX)
	var out := {}
	for i in 3:
		var a := snappedf(rad_to_deg(q[i]), 0.0001)
		if absf(a - roundf(a)) < 0.002:   # Godot calculates with small errors.
			a = roundf(a)
		out[ANGLES[i]] = U.num(0.0 if a == 0.0 else a, 4)
	return out

func press(_k: String, a: String) -> void:
	ui.exec({"cmd": "feature.edit", "feature": ui._shown}.merged(turned(ui._feature(ui._shown), int(a))))
