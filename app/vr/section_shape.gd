# SPDX-License-Identifier: LGPL-2.1-or-later
# The shape of the section view: one plane, a corner of two or three planes, or a box. It has no display.
# A plane or a corner hides the space in front of all its planes. A box shows only its inside. The shader in shaders.gd has the same rule.
extends RefCounted

enum {PLANE, CORNER, CORNER3, BOX}
const NAMES := ["One plane", "Corner of two planes", "Corner of three planes", "Box"]

var kind := PLANE
var at := Vector3.ZERO         # The point where the planes meet, or the centre of the box. In the model.
var axes: Array[Vector3] = [Vector3.UP, Vector3.RIGHT, Vector3.BACK]   # The first one is the normal of the plane.
var half := Vector3.ONE        # Half of the size of the box along the three axes

## The distances of a point along the three axes
func along(p: Vector3) -> Vector3:
	var v := p - at
	return Vector3(v.dot(axes[0]), v.dot(axes[1]), v.dot(axes[2]))

func planes() -> int:
	return 3 if kind == BOX else kind + 1

func hides(p: Vector3) -> bool:
	var s := along(p)
	if kind == BOX:
		return absf(s.x) > half.x or absf(s.y) > half.y or absf(s.z) > half.z
	return s.x > 0.0 and (kind == PLANE or s.y > 0.0) and (kind != CORNER3 or s.z > 0.0)

## The parts of a ray that the user can see: [[start, end], ...] as distances. At a start of more than 0, the ray comes through a cut.
func spans(o: Vector3, d: Vector3) -> Array:
	var from := along(o)
	var go := Vector3(d.dot(axes[0]), d.dot(axes[1]), d.dot(axes[2]))
	var a := 0.0
	var b := INF
	for i in planes():
		var near := -INF   # The part of the ray on the inner side of this axis
		var far := INF
		if kind == BOX:
			if absf(go[i]) < 1e-9:
				if absf(from[i]) > half[i]:
					return []
			else:
				near = minf((-half[i] - from[i]) / go[i], (half[i] - from[i]) / go[i])
				far = maxf((-half[i] - from[i]) / go[i], (half[i] - from[i]) / go[i])
		elif absf(go[i]) < 1e-9:
			if from[i] <= 0.0:
				return [[0.0, INF]]   # The ray does not go into the hidden space.
		elif go[i] > 0.0:
			near = -from[i] / go[i]
		else:
			far = -from[i] / go[i]
		a = maxf(a, near)
		b = minf(b, far)
	if kind == BOX:
		return [[a, b]] if a < b else []
	if a >= b:
		return [[0.0, INF]]
	return ([[0.0, a]] if a > 0.0 else []) + ([[b, INF]] if b < INF else [])

## Makes the second and the third axis from the normal. to_user: the direction to the eye, so that the corner opens there.
## Two vertical planes come first, and a horizontal one is the third.
func complete(to_user: Vector3) -> void:
	var n := axes[0]
	var best := Vector3.ZERO
	for i in 3:
		var v := Vector3.ZERO
		v[i] = 1.0
		v -= n * n.dot(v)
		if v.length() > 0.5 and (best == Vector3.ZERO or i < 2 and absf(v.normalized().dot(to_user)) > absf(best.dot(to_user)) + 0.01):
			best = v.normalized()
	axes[1] = best if best.dot(to_user) >= 0.0 else -best
	axes[2] = n.cross(axes[1])
	if axes[2].dot(to_user) < 0.0:
		axes[2] = -axes[2]
