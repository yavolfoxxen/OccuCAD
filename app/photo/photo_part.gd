# SPDX-License-Identifier: LGPL-2.1-or-later
# The outline of one part in the picture of a sketch. The user sets a rough frame around the part, and the library finds its outline and its holes.
# The user can then move, add or remove corners, and copy the result to the sketch. All positions in this file are pixels of the picture.
extends RefCounted

const U := preload("res://vr/util.gd")
const Straight := preload("photo_straight.gd")
const C_PART := Color(0.2, 0.95, 0.35)
const C_OFF := Color(0.6, 0.6, 0.65)
const MANY := 14           # More corners than this are probably an incorrect outline.

var ui: Node
var photo: RefCounted      # photo_tools.gd
var from: Variant = null   # The first corner of the frame
var corners: Array[Vector2] = []
var bulges: Array[float] = []   # Of the curve from a corner to the next one: its height divided by the distance of its ends. 0: a line
var circles: Array = []    # [center, radius, use]
var hold := -1             # The corner that the user moves
var _before: Array = []    # The shape before this move
var _stamp := -1           # The picture of this shape

func begin() -> void:
	from = null
	_drop()

func has_shape() -> bool:
	var p: Dictionary = photo.picture()
	return not p.is_empty() and _stamp == int(p["stamp"]) and not (corners.is_empty() and circles.is_empty())

func _map() -> Transform2D:
	return photo.map(photo.picture())

## A distance on the plane, in pixels
func _pixels(mm: float) -> float:
	return mm * float(photo._size.x) / float(photo.picture()["width"])

# --- The trigger, B and the thumbstick ---

## The trigger at this point of the plane
func click(at: Vector2, radius: float) -> void:
	if not photo._open():
		ui.toast("The app cannot measure in this picture.", true)
		return
	var q := _map().affine_inverse() * at
	var r := _pixels(radius)
	if hold >= 0:
		_place(q, r)
		return
	if from == null and has_shape() and _change(q, r):
		return
	if from == null:
		from = q
		return
	var a: Vector2 = from
	if absf(a.x - q.x) < 16.0 or absf(a.y - q.y) < 16.0:
		ui.toast("The frame is too small. Set the opposite corner.", true)
		return
	from = null
	photo._start({"cmd": "part", "a": a, "b": q}, "The app looks for the outline of the part.", _found.bind(a, q, photo._stamp))

func _found(r: Dictionary, a: Vector2, b: Vector2, stamp: int) -> void:
	hold = -1
	_stamp = stamp
	corners.assign(Array(r["corners"]))
	bulges.clear()
	var mid: PackedVector2Array = r["middles"]
	for i in corners.size():
		bulges.append(_bulge(corners[i], mid[i], corners[(i + 1) % corners.size()]))
	circles = Array(r["circles"]).map(func(c: Vector3) -> Array: return [Vector2(c.x, c.y), c.z, true])
	if corners.is_empty() and circles.is_empty():
		corners.assign([a, Vector2(b.x, a.y), b, Vector2(a.x, b.y)])
		bulges.assign([0.0, 0.0, 0.0, 0.0])
		ui.toast("The app did not find the part. Move the corners of the frame to the corners of the part.", true)
	elif corners.size() > MANY:
		ui.toast("This outline has %d corners, so it is possibly not correct. Set a new frame near the part, without other objects." % corners.size(), true)
	else:
		ui.toast("%s. Move the corners that are not correct. Push the thumbstick in to copy the part." % size_text())

## Selects what is near this point: a corner, a hole, or a place for a new corner. False: nothing is near.
func _change(q: Vector2, r: float) -> bool:
	var i := _corner_at(q, r)
	if i >= 0:
		_keep()
		hold = i
		return true
	i = _circle_at(q, r)
	if i >= 0:
		circles[i][2] = not circles[i][2]
		return true
	i = _curve_at(q, r)
	if i < 0:
		return false
	_keep()
	var c := _curve(i)
	var a := corners[i]
	var b := corners[(i + 1) % corners.size()]
	var new := Geometry2D.get_closest_point_to_segment(q, a, b)
	var parts := [0.0, 0.0]
	if c["type"] == "arc":
		var o: Vector2 = c["center"]
		new = o + (q - o).normalized() * float(c["radius"])
		# Two parts of the same arc. The direction is the sign of the first bulge.
		var way := signf(bulges[i])
		parts = [_part(o, a, new, way), _part(o, new, b, way)]
	corners.insert(i + 1, new)
	bulges[i] = parts[0]
	bulges.insert(i + 1, parts[1])
	hold = i + 1
	return true

## The bulge of a part of an arc. way: the sign of the bulge of the full arc
static func _part(o: Vector2, a: Vector2, b: Vector2, way: float) -> float:
	var turn := fposmod(way * (a - o).angle_to(b - o), TAU)
	return way * tan(turn / 4.0) * 0.5

func _place(q: Vector2, r: float) -> void:
	var n := corners.size()
	var i := hold
	hold = -1
	var next := (i + 1) % n
	var last := posmod(i - 1, n)
	var on := next if q.distance_to(corners[next]) < r * 0.6 else last if q.distance_to(corners[last]) < r * 0.6 else -1
	if on < 0:
		corners[i] = q
		return
	if n <= 3:
		_drop_back()
		ui.toast("The outline must have three corners or more.", true)
		return
	corners.remove_at(i)
	bulges.remove_at(i if on == next else last)

func _keep() -> void:
	_before = [corners.duplicate(), bulges.duplicate()]

func _drop_back() -> void:
	if not _before.is_empty():
		corners.assign(_before[0])
		bulges.assign(_before[1])

func _drop() -> void:
	if hold >= 0:
		_drop_back()
	hold = -1

## B: stops the last step. False: there is none.
func back() -> bool:
	if hold >= 0:
		_drop()
		return true
	var was := from != null
	from = null
	return was

## Copies the outline and its holes to the sketch, in one undo step. Gives the ids.
## anyway: the user wants the copy without a scale.
func copy(anyway := false) -> Array:
	_drop()
	if not has_shape():
		ui.toast("Set a frame around the part first: two opposite corners.", true)
		return []
	if not anyway and not photo.scale_known():
		ui.message("The scale of the photo is not set", "The part now has the size %s. If this is not correct, set the scale first, for example with a ruler. The green outline stays." % size_text(),
			[["Set the scale", func() -> void: ui._show_table("picture"), Color("20734a")], ["Copy with this size", func() -> void:
				ui.table.visible = false
				copy(true)]])
		return []
	var l: Array = []
	for i in corners.size():
		l.append(_curve(i))
	for c: Array in circles:
		if c[2]:
			l.append({"type": "circle", "center": c[0], "radius": c[1], "a": c[0] + Vector2(c[1], 0), "b": c[0] + Vector2(c[1], 0)})
	if l.is_empty():
		ui.toast("All holes are off. Point to a hole and pull the trigger to use it.", true)
		return []
	var ids: Array = photo.copy_curves(l, "Part from the picture", Straight.apply.bind(l, _map(), ui))
	if not ids.is_empty():
		var n := circles.filter(func(c: Array) -> bool: return c[2]).size()
		ui.toast("Copied: the outline with %d curve%s and %d hole%s. The straight lines have constraints.%s" % [corners.size(), "" if corners.size() == 1 else "s", n, "" if n == 1 else "s", "" if photo.dims == 0 else " Dimensions from your real sizes: %d." % photo.dims] if not corners.is_empty() else "Copied: %d circle%s." % [n, "" if n == 1 else "s"])
		corners.clear()
		circles.clear()
	return ids

# --- Calculations ---

static func _bulge(a: Vector2, mid: Vector2, b: Vector2) -> float:
	var d := b - a
	var h := (mid - (a + b) * 0.5).dot(d.orthogonal()) / maxf(d.length_squared(), 1e-9)
	return h if absf(h) * d.length() > 0.05 else 0.0

## The curve from corner i to the next one, as VrPhoto.curve() gives it
func _curve(i: int) -> Dictionary:
	var a := corners[i]
	var b := corners[(i + 1) % corners.size()]
	var h := bulges[i]
	if h == 0.0 or a.is_equal_approx(b):
		return {"type": "line", "a": a, "b": b}
	var d := b - a
	var side := d.orthogonal()
	# The center is on the line through the middle. side * h is the height of the arc.
	var o := (a + b) * 0.5 + side * (h - (0.25 + h * h) / (2.0 * h))
	var c := {"type": "arc", "center": o, "radius": o.distance_to(a), "a": a, "b": b}
	if h < 0.0:
		c["a"] = b
		c["b"] = a
	c["sweep"] = 4.0 * atan(2.0 * absf(h))
	return c

func _points(i: int) -> PackedVector2Array:
	var c := _curve(i)
	return PackedVector2Array([c["a"], c["b"]]) if c["type"] == "line" else U.arc_points(c["center"], c["radius"], (c["a"] - c["center"] as Vector2).angle(), c["sweep"])

func _corner_at(q: Vector2, r: float) -> int:
	var best := -1
	for i in corners.size():
		var d := q.distance_to(corners[i])
		if d < r:
			r = d
			best = i
	return best

func _circle_at(q: Vector2, r: float) -> int:
	for i in circles.size():
		var d := q.distance_to(circles[i][0])
		if absf(d - circles[i][1]) < r * 0.5 or d < minf(r, circles[i][1]):
			return i
	return -1

func _curve_at(q: Vector2, r: float) -> int:
	var best := -1
	for i in corners.size():
		var l := _points(i)
		for k in l.size() - 1:
			var d := q.distance_to(Geometry2D.get_closest_point_to_segment(q, l[k], l[k + 1]))
			if d < r:
				r = d
				best = i
	return best

## The size of the outline, in the direction of its longest line
func size() -> Vector2:
	var m := _map()
	var dir := Vector2.ZERO
	var l := PackedVector2Array()
	for i in corners.size():
		l.append_array(m * _points(i))
		var d: Vector2 = m.basis_xform(corners[(i + 1) % corners.size()] - corners[i])
		if bulges[i] == 0.0 and d.length() > dir.length():
			dir = d
	if l.is_empty():
		return Vector2.ZERO
	var box := Rect2(Transform2D(-dir.angle(), Vector2.ZERO) * l[0], Vector2.ZERO)
	for q in l:
		box = box.expand(Transform2D(-dir.angle(), Vector2.ZERO) * q)
	return box.size

func size_text() -> String:
	if corners.is_empty():
		return "Diameter %s" % U.length(2.0 * circles[0][1] * _map().x.length(), 2)
	var s := size()
	var n := circles.size()
	return "%s x %s, %d hole%s" % [U.length(s.x, 2), U.length(s.y, 2), n, "" if n == 1 else "s"]

# --- The display ---

## The frame or the shape. Gives the text for the hand.
func draw(r: U.Ribbons, at: Vector2, w: float, radius: float) -> String:
	r.ring(at, w * 3.0, w * 0.8, U.C_ACCENT)
	if photo._size.x == 0:
		return ""
	var m := _map()
	var q := m.affine_inverse() * at
	if from != null:
		var a: Vector2 = from
		r.path(m * PackedVector2Array([a, Vector2(q.x, a.y), q, Vector2(a.x, q.y), a]), w, U.C_SNAP, 0, true)
		return "Set the opposite corner of the frame"
	if not has_shape():
		return ""
	var near := _pixels(radius)
	var hot := _corner_at(q, near) if hold < 0 else hold
	var hole := _circle_at(q, near) if hot < 0 else -1
	var on := _curve_at(q, near) if hot < 0 and hole < 0 else -1
	var was := corners[hold] if hold >= 0 else Vector2.ZERO
	if hold >= 0:
		corners[hold] = q   # Only for this picture
	for i in corners.size():
		r.path(m * _points(i), w * (1.8 if i == on else 1.2), C_PART)
	for i in corners.size():
		r.dot(m * corners[i], w * (3.0 if i == hot else 2.0), U.C_ACCENT if i == hot else C_PART)
	for i in circles.size():
		r.path(m * U.arc_points(circles[i][0], circles[i][1], 0.0, TAU), w * (1.8 if i == hole else 1.2), C_PART if circles[i][2] else C_OFF)
	if hold >= 0:
		corners[hold] = was
		return "Trigger: set the corner. On the next corner: remove it"
	if hot >= 0:
		return "Trigger: move this corner"
	if hole >= 0:
		return "%s. Trigger: %s" % ["\u2300 " + U.length(2.0 * circles[hole][1] * m.x.length(), 2), "do not use" if circles[hole][2] else "use"]
	return "Trigger: add a corner" if on >= 0 else size_text()
