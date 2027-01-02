# SPDX-License-Identifier: LGPL-2.1-or-later
# Shared geometry and drawing functions for the VR interface.
extends RefCounted

const C_TEXT := Color("e8edf4")
const C_DIM := Color("8fa0b5")
const C_PANEL := Color(0.075, 0.095, 0.13, 0.96)
const C_KEY := Color("243044")
const C_ON := Color("1b66ab")      # A button that is on.
const C_ACCENT := Color("ffb22e")   # The element below the pointer, and selected elements.
const C_FREE := Color("6db6ff")     # Sketch lines that can move.
const C_FULL := Color("62d995")     # Sketch lines that cannot move.
const C_BAD := Color("ff6b5e")
const C_SNAP := Color("ff5fd2")
const C_MODEL := Color("b58cff")    # The geometry of the model in a sketch

static func v2(a: Variant) -> Vector2:
	return a if a is Vector2 else Vector2(a[0], a[1])

static func v3(a: Variant) -> Vector3:
	return a if a is Vector3 else Vector3(a[0], a[1], a[2])

static func arr3(p: Vector3) -> Array:
	return [p.x, p.y, p.z]

static func arr(p: Vector2) -> Array:
	return [p.x, p.y]

## Text for a number: no more than 3 decimals and no zeros at the end.
static func num(v: float, decimals: int = 3) -> String:
	var s := String.num(v, decimals)
	if s.contains("."):
		s = s.rstrip("0").rstrip(".")
	return "0" if s == "-0" or s == "" else s

## True if the interface shows and reads lengths in inches. The core and the part files always use millimetres.
static var inches := false
const INCH := 25.4

## A length in millimetres as a text with the selected unit.
static func length(mm: float, decimals: int = 3) -> String:
	return (num(mm / INCH, decimals + 2) + " in") if inches else (num(mm, decimals) + " mm")

## The size of a box along X, Y and Z
static func box_size(v: Vector3) -> String:
	var s := v / (INCH if inches else 1.0)
	return "%s x %s x %s %s" % [num(s.x, 2), num(s.y, 2), num(s.z, 2), "in" if inches else "mm"]

## A length for the core. An inch step, such as 1/16 in, needs more decimals.
static func expr(mm: float) -> String:
	return num(mm, 5 if inches else 3)

## The text of a stored size. A number without a unit is in millimetres. Other expressions stay as they are.
static func size_text(e: String) -> String:
	return length(e.to_float()) if inches and e.is_valid_float() else e

## The text that the number pad shows first for a stored size.
static func pad_value(e: String, unit: String) -> String:
	return num(e.to_float() / INCH, 5) if inches and unit == "mm" and e.is_valid_float() else e

## The names in an expression, without the functions: a function has a "(".
const NAMES := "(?<![A-Za-z0-9_.])[A-Za-z_][A-Za-z0-9_]*\\b(?!\\s*\\()"

## A typed or spoken value for the core. In inches, a number or a calculation without a unit and without a variable is in inches.
static func pad_input(e: String, unit: String) -> String:
	if not inches or unit != "mm" or e == "":
		return e
	if e.is_valid_float():
		return e + " in"
	for m in RegEx.create_from_string(NAMES).search_all(e):
		if m.get_string() != "pi":
			return e
	return "(" + e + ") * 1 in"

## A first value for a tool, in millimetres. In inches, it is near and it has a usual size, such as 0.75 in.
static func start_value(e: String, unit: String) -> String:
	if not inches or unit != "mm" or not e.is_valid_float():
		return e
	var v := e.to_float() / INCH
	return expr(maxf(snappedf(v, 0.125 if v > 0.25 else 0.0625), 0.0625) * INCH)

## The distance in metres that the hand must move an element before a click becomes a pull. far: distance from the hand to the element
## The pull of the trigger turns the hand a little. At a large distance, this small turn is a large movement.
static func pull_start(least: float, far: float) -> float:
	return maxf(least, far * 0.02)

## Hit of a ray on a plane. Gives null if there is no hit in front of the ray.
static func ray_plane(o: Vector3, d: Vector3, at: Vector3, n: Vector3) -> Variant:
	var k := d.dot(n)
	if absf(k) < 1e-6:
		return null
	var t := (at - o).dot(n) / k
	return o + d * t if t > 0.0 else null

## Position along the axis (at, dir) that is nearest to the ray. dir must have a length of 1.
static func ray_axis(o: Vector3, d: Vector3, at: Vector3, dir: Vector3) -> float:
	var w := at - o
	var b := dir.dot(d)
	var k := 1.0 - b * b
	if k < 1e-4:
		return 0.0
	return (b * d.dot(w) - dir.dot(w)) / k

static func seg_nearest(a: Vector2, b: Vector2, p: Vector2) -> Vector2:
	var d := b - a
	var l := d.length_squared()
	return a if l < 1e-18 else a + d * clampf((p - a).dot(d) / l, 0.0, 1.0)

static func poly_nearest(line: PackedVector2Array, p: Vector2) -> Vector2:
	var best := Vector2.INF
	var bd := INF
	for i in range(1, line.size()):
		var q := seg_nearest(line[i - 1], line[i], p)
		var d := q.distance_squared_to(p)
		if d < bd:
			bd = d
			best = q
	return best

## Circle through 3 points. Gives {} if the points are on one line.
static func circle3(a: Vector2, b: Vector2, c: Vector2) -> Dictionary:
	var u := b - a
	var v := c - a
	var d := 2.0 * u.cross(v)
	if absf(d) < 1e-6 * maxf(1e-6, u.length() * v.length()):
		return {}
	var k := Vector2(v.y * u.length_squared() - u.y * v.length_squared(), u.x * v.length_squared() - v.x * u.length_squared()) / d
	return {"c": a + k, "r": k.length()}

## Distance from p to the line. Gives INF if the distance is more than limit. box is the box around the line.
static func near(line: PackedVector2Array, box: Rect2, p: Vector2, limit: float) -> float:
	if p.x < box.position.x - limit or p.y < box.position.y - limit or p.x > box.end.x + limit or p.y > box.end.y + limit:
		return INF
	var d := poly_nearest(line, p).distance_to(p)
	return d if d <= limit else INF

static func box_of(line: PackedVector2Array) -> Rect2:
	if line.is_empty():
		return Rect2()
	var lo := line[0]
	var hi := lo
	for p in line:
		lo = lo.min(p)
		hi = hi.max(p)
	return Rect2(lo, hi - lo)

static func arc_points(c: Vector2, r: float, a0: float, sweep: float) -> PackedVector2Array:
	var out := PackedVector2Array()
	var n := maxi(6, ceili(absf(sweep) / TAU * 64.0))
	for i in n + 1:
		out.append(c + Vector2.from_angle(a0 + sweep * i / n) * r)
	return out

static func spline_points(p: PackedVector2Array, closed: bool = false) -> PackedVector2Array:
	var n := p.size()
	if n < 3:
		return p
	var h := PackedFloat64Array()
	var s := PackedVector2Array()   # The slope of each part
	for i in n - 1:
		h.append(maxf(p[i].distance_to(p[i + 1]), 1e-6))
		s.append((p[i + 1] - p[i]) / h[i])
	var d := PackedVector2Array()   # The derivative at each point
	d.append(_end_slope(p, h, 0, 1))
	for i in range(1, n - 1):
		d.append((s[i - 1] * h[i] + s[i] * h[i - 1]) / (h[i - 1] + h[i]))
	d.append(_end_slope(p, h, n - 1, -1))
	for k in 12:   # The curvature becomes the same on the two sides of each point. Each step makes the error approximately four times smaller.
		if closed:
			d[0] = (3.0 * (s[n - 2] * h[0] + s[0] * h[n - 2]) - d[n - 2] * h[0] - d[1] * h[n - 2]) / (2.0 * (h[n - 2] + h[0]))
			d[n - 1] = d[0]
		for i in range(1, n - 1):
			d[i] = (3.0 * (s[i - 1] * h[i] + s[i] * h[i - 1]) - d[i - 1] * h[i] - d[i + 1] * h[i - 1]) / (2.0 * (h[i - 1] + h[i]))
	var out := PackedVector2Array()
	for i in n - 1:
		for k in 12:
			out.append(p[i].bezier_interpolate(p[i] + d[i] * h[i] / 3.0, p[i + 1] - d[i + 1] * h[i] / 3.0, p[i + 1], k / 12.0))
	out.append(p[n - 1])
	return out

## The slope at an end of a spline: the polynomial through the last 4 points. The core uses the same rule.
static func _end_slope(p: PackedVector2Array, h: PackedFloat64Array, end: int, dir: int) -> Vector2:
	var t := PackedFloat64Array([0.0])   # The parameter from the end
	for i in mini(3, p.size() - 1):
		t.append(t[i] + dir * h[end + i if dir > 0 else end - 1 - i])
	var out := Vector2.ZERO
	for a in range(1, t.size()):
		var w := 1.0 / t[a]
		for b in range(1, t.size()):
			if b != a:
				w *= -t[b] / (t[a] - t[b])
		out += (p[end + dir * a] - p[end]) * w
	return out

## Grid step in millimetres: 1, 2 or 5 times a power of 10. mm is the length of 1 mm in the world, in metres.
static func grid_step(mm: float) -> float:
	var want := 0.008 / mm
	if inches:   # 1/16, 1/8, 1/4, 1/2, 1, 2 in and so on
		return INCH * pow(2.0, ceilf(log(want / INCH) / log(2.0) - 0.001))
	var p := pow(10.0, floorf(log(want) / log(10.0)))
	for k: float in [1.0, 2.0, 5.0]:
		if p * k >= want * 0.999:
			return p * k
	return p * 10.0

## A basis at a point that faces the eye. +Z goes to the eye.
static func facing(at: Vector3, eye: Vector3) -> Basis:
	var z := (eye - at).normalized()
	if z.length_squared() < 0.5:
		z = Vector3.BACK
	var up := Vector3.UP if absf(z.y) < 0.98 else Vector3.FORWARD
	var x := up.cross(z).normalized()
	return Basis(x, z.cross(x), z)

static func flat_material(on_top: bool = true, priority: int = 0) -> StandardMaterial3D:
	var m := StandardMaterial3D.new()
	m.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	m.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	m.cull_mode = BaseMaterial3D.CULL_DISABLED
	m.vertex_color_use_as_albedo = true
	m.no_depth_test = on_top
	m.render_priority = priority
	return m

## Collects flat lines on the XY plane and makes one mesh from them.
class Ribbons:
	var v := PackedVector3Array()
	var c := PackedColorArray()
	static var _discs := {}   # Number of sides -> triangles of a disc with radius 1.

	# These functions operate in each frame. Thus they do not make temporary arrays.
	func quad(a: Vector2, b: Vector2, d: Vector2, e: Vector2, col: Color, z: float) -> void:
		four(Vector3(a.x, a.y, z), Vector3(b.x, b.y, z), Vector3(d.x, d.y, z), Vector3(e.x, e.y, z), col)

	func four(a: Vector3, b: Vector3, d: Vector3, e: Vector3, col: Color) -> void:
		v.append(a)
		v.append(b)
		v.append(d)
		v.append(a)
		v.append(d)
		v.append(e)
		_color(6, col)

	func _color(n: int, col: Color) -> void:
		var k := c.size()
		c.resize(k + n)
		for i in range(k, k + n):
			c[i] = col

	func seg(a: Vector2, b: Vector2, w: float, col: Color, z: float = 0.0) -> void:
		var d := (b - a).normalized() * w * 0.5
		var s := Vector2(-d.y, d.x)
		quad(a - s - d * 0.5, b - s + d * 0.5, b + s + d * 0.5, a + s - d * 0.5, col, z)

	func path(p: PackedVector2Array, w: float, col: Color, z: float = 0.0, dashed: bool = false) -> void:
		if not dashed:
			_solid(p, w, col, z)
			return
		for i in range(1, p.size()):
			var l := p[i - 1].distance_to(p[i])
			var n := clampi(ceili(l / (w * 7.0)), 1, 400)
			for k in n:
				seg(p[i - 1].lerp(p[i], (k + 0.2) / n), p[i - 1].lerp(p[i], (k + 0.8) / n), w, col, z)

	## The same result as seg() for each part of the line.
	func _solid(p: PackedVector2Array, w: float, col: Color, z: float) -> void:
		var n := p.size() - 1
		if n < 1:
			return
		var k := v.size()
		v.resize(k + n * 6)
		_fill(n * 6, col)
		var a := p[0]
		for i in range(1, n + 1):
			var b := p[i]
			var d := (b - a).normalized() * w * 0.5
			var s := Vector3(-d.y, d.x, 0)
			var e := Vector3(d.x * 0.5, d.y * 0.5, 0)
			var a3 := Vector3(a.x, a.y, z) - e
			var b3 := Vector3(b.x, b.y, z) + e
			v[k] = a3 - s
			v[k + 1] = b3 - s
			v[k + 2] = b3 + s
			v[k + 3] = v[k]
			v[k + 4] = v[k + 2]
			v[k + 5] = a3 + s
			k += 6
			a = b

	func dot(p: Vector2, r: float, col: Color, z: float = 0.0, sides: int = 10) -> void:
		dots(PackedVector2Array([p]), r, col, z, sides)

	func dots(all: PackedVector2Array, r: float, col: Color, z: float = 0.0, sides: int = 10) -> void:
		if not _discs.has(sides):
			var d := PackedVector3Array()
			for i in sides:
				var a := Vector2.from_angle(TAU * i / sides)
				var b := Vector2.from_angle(TAU * (i + 1) / sides)
				d.append_array([Vector3.ZERO, Vector3(a.x, a.y, 0), Vector3(b.x, b.y, 0)])
			_discs[sides] = d
		var disc: PackedVector3Array = _discs[sides]
		var size := Basis.from_scale(Vector3(r, r, r))
		for p in all:
			v.append_array(Transform3D(size, Vector3(p.x, p.y, z)) * disc)
		_fill(all.size() * sides * 3, col)

	func _fill(n: int, col: Color) -> void:
		var f := PackedColorArray()
		f.resize(n)
		f.fill(col)
		c.append_array(f)

	func ring(p: Vector2, r: float, w: float, col: Color, z: float = 0.0) -> void:
		var q := PackedVector2Array()
		for i in 21:
			q.append(p + Vector2.from_angle(TAU * i / 20) * r)
		path(q, w, col, z)

	func commit(m: ArrayMesh) -> void:
		m.clear_surfaces()
		if v.is_empty():
			return
		var a := []
		a.resize(Mesh.ARRAY_MAX)
		a[Mesh.ARRAY_VERTEX] = v
		a[Mesh.ARRAY_COLOR] = c
		m.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, a)

## Collects lines in 3D. Each line faces the eye, and its width is an angle.
class Ribbons3 extends Ribbons:
	var eye := Vector3.ZERO

	func seg3(a: Vector3, b: Vector3, w: float, col: Color) -> void:
		var s := (b - a).cross(eye - (a + b) * 0.5).normalized()
		var sa := s * (eye.distance_to(a) * w * 0.5)
		var sb := s * (eye.distance_to(b) * w * 0.5)
		four(a - sa, b - sb, b + sb, a + sa, col)

	func path3(p: PackedVector3Array, w: float, col: Color) -> void:
		for i in range(1, p.size()):
			seg3(p[i - 1], p[i], w, col)

	func quad3(a: Vector3, b: Vector3, d: Vector3, e: Vector3, col: Color) -> void:
		four(a, b, d, e, col)

	func dot3(p: Vector3, w: float, col: Color) -> void:
		var z := (eye - p).normalized()
		var x := (Vector3.UP if absf(z.y) < 0.98 else Vector3.FORWARD).cross(z).normalized()
		var f := Basis(x, z.cross(x), z)
		var r := eye.distance_to(p) * w
		for i in 12:
			for q: Vector3 in [p, p + (f.x * cos(TAU * i / 12) + f.y * sin(TAU * i / 12)) * r, p + (f.x * cos(TAU * (i + 1) / 12) + f.y * sin(TAU * (i + 1) / 12)) * r]:
				v.append(q)
				c.append(col)
