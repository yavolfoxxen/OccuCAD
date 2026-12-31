# SPDX-License-Identifier: LGPL-2.1-or-later
# Shared geometry and drawing functions for the VR interface.
extends RefCounted

const C_TEXT := Color("e8edf4")
const C_DIM := Color("8fa0b5")
const C_PANEL := Color(0.075, 0.095, 0.13, 0.96)
const C_KEY := Color("243044")
const C_ACCENT := Color("ffb22e")   # The element below the pointer, and selected elements.
const C_FREE := Color("6db6ff")     # Sketch lines that can move.
const C_FULL := Color("62d995")     # Sketch lines that cannot move.
const C_BAD := Color("ff6b5e")
const C_SNAP := Color("ff5fd2")

static func v2(a: Variant) -> Vector2:
	return a if a is Vector2 else Vector2(a[0], a[1])

static func v3(a: Variant) -> Vector3:
	return a if a is Vector3 else Vector3(a[0], a[1], a[2])

static func arr(p: Vector2) -> Array:
	return [p.x, p.y]

## Text for a number: no more than 3 decimals and no zeros at the end.
static func num(v: float, decimals: int = 3) -> String:
	var s := String.num(v, decimals)
	if s.contains("."):
		s = s.rstrip("0").rstrip(".")
	return "0" if s == "-0" or s == "" else s

## True if the interface shows and reads lengths in inches. The core and the saved part stay in millimetres.
static var inches := false
const INCH := 25.4

## True if the text has a unit, a variable or a function name. A text without them is a number or a calculation in the selected unit.
static func has_name(t: String) -> bool:
	for c in t:
		var o := c.unicode_at(0)
		if (o >= 65 and o <= 90) or (o >= 97 and o <= 122) or c == "_" or c == "°":
			return true
	return false

## A length in millimetres, as a number in the selected unit.
static func length_num(mm: float, decimals: int = 3) -> String:
	return num(mm / INCH, decimals + 2) if inches else num(mm, decimals)

## The unit of a length in the selected unit.
static func length_unit() -> String:
	return "in" if inches else "mm"

## A length in millimetres, with its unit.
static func length(mm: float, decimals: int = 3) -> String:
	return length_num(mm, decimals) + " " + length_unit()

## The text of a stored size. A number without a unit is in millimetres. Other expressions stay as they are.
static func size_text(e: String) -> String:
	var t := e.strip_edges()
	if inches and t.is_valid_float():
		return num(t.to_float() / INCH, 5) + " in"
	return e

## The value that the number pad shows first for a length. unit is the unit of the pad.
static func pad_value(e: String, unit: String) -> String:
	var t := e.strip_edges()
	if inches and unit == "mm" and t.is_valid_float():
		return num(t.to_float() / INCH, 6)
	return e

## A value from the number pad or from the voice, for the core. In inches, a length without a unit or a name is in inches.
static func pad_input(e: String, unit: String) -> String:
	var t := e.strip_edges()
	if not inches or unit != "mm" or t == "" or has_name(t):
		return e
	return t + " in" if t.is_valid_float() else "(" + t + ") * 1 in"

## The names in an expression. A unit after a number, and a function name before (, are not names.
static func names_in(e: String) -> Array:
	var out: Array = []
	var i := 0
	while i < e.length():
		var c := e[i]
		if c == "_" or (c.to_lower() != c.to_upper()):
			var k := i
			while k < e.length() and (e[k] == "_" or e[k].to_lower() != e[k].to_upper() or e[k].is_valid_int()):
				k += 1
			if k >= e.length() or e[k] != "(":
				out.append(e.substr(i, k - i))
			i = k
		elif c.is_valid_int() or c == ".":
			while i < e.length() and (e[i].is_valid_int() or e[i] == "."):
				i += 1
			while i < e.length() and e[i] == " ":
				i += 1
			while i < e.length() and e[i].to_lower() != e[i].to_upper():
				i += 1
		else:
			i += 1
	return out

## The units written after numbers in an expression.
static func units_in(e: String) -> Array:
	var out: Array = []
	var i := 0
	while i < e.length():
		if e[i].is_valid_int() or e[i] == ".":
			while i < e.length() and (e[i].is_valid_int() or e[i] == "."):
				i += 1
			while i < e.length() and e[i] == " ":
				i += 1
			var k := i
			while k < e.length() and e[k].to_lower() != e[k].to_upper():
				k += 1
			if k > i:
				out.append(e.substr(i, k - i))
			i = k
		else:
			i += 1
	return out

const LENGTH_FIELDS := {"pad": ["length"], "pocket": ["length"], "box": ["x", "y", "z"], "cylinder": ["radius", "height"], "sphere": ["radius"],
	"hole": ["diameter", "length", "head_diameter", "head_depth"], "cone": ["radius", "radius2", "height"], "torus": ["radius", "radius2"],
	"fillet": ["radius"], "chamfer": ["radius"], "shell": ["thickness"], "linear": ["step"], "sketch": ["offset"]}
const OTHER_FIELDS := {"revolve": ["angle"], "groove": ["angle"], "polar": ["count", "angle"], "linear": ["count"]}
const LENGTH_DIMS := ["distance", "distance_x", "distance_y", "radius", "diameter"]

## The names of the variables that are lengths. A variable is a length if it has a length unit, or if it is used,
## directly or through other variables, only in length fields and length dimensions, and never in an angle or a count.
## A variable with no known use is not in the list.
static func length_variables(st: Dictionary) -> Array:
	var kind := {}   # name -> {"length": bool, "other": bool}
	var mark := func(n: String, length: bool) -> void:
		if not kind.has(n):
			kind[n] = {"length": false, "other": false}
		kind[n]["length" if length else "other"] = true
	var vars: Array = st.get("variables", [])
	for v: Dictionary in vars:
		for u: String in units_in(str(v["expr"])):
			mark.call(str(v["name"]), u != "deg")
	for f: Dictionary in st.get("features", []):
		var t := str(f.get("type", ""))
		for k: String in LENGTH_FIELDS.get(t, []):
			for n: String in names_in(str(f.get(k, ""))):
				mark.call(n, true)
		for k: String in OTHER_FIELDS.get(t, []):
			for n: String in names_in(str(f.get(k, ""))):
				mark.call(n, false)
	var sketches: Dictionary = st.get("sketches", {})
	for key: Variant in sketches:
		for c: Dictionary in (sketches[key] as Dictionary).get("constraints", []):
			var t := str(c.get("type", ""))
			if t in LENGTH_DIMS or t == "angle":
				for n: String in names_in(str(c.get("expr", ""))):
					mark.call(n, t != "angle")
	# A variable that is used by another variable gets the kind of that variable.
	for _pass in vars.size() + 1:
		for v: Dictionary in vars:
			var n := str(v["name"])
			if kind.has(n):
				for m: String in names_in(str(v["expr"])):
					if m != n:
						mark.call(m, kind[n]["length"])
						if kind[n]["other"]:
							mark.call(m, false)
	var out: Array = []
	for n: String in kind:
		if kind[n]["length"] and not kind[n]["other"]:
			out.append(n)
	return out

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

static func spline_points(p: PackedVector2Array) -> PackedVector2Array:
	if p.size() < 3:
		return p
	var out := PackedVector2Array()
	for i in p.size() - 1:
		var a := p[i - 1] if i > 0 else p[0] * 2.0 - p[1]
		var d := p[i + 2] if i + 2 < p.size() else p[i + 1] * 2.0 - p[i]
		for k in 12:
			out.append(p[i].cubic_interpolate(p[i + 1], a, d, k / 12.0))
	out.append(p[p.size() - 1])
	return out

## Grid step in millimetres: 1, 2 or 5 times a power of 10. mm is the length of 1 mm in the world, in metres.
static func grid_step(mm: float) -> float:
	var want := 0.008 / mm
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
		var fill := PackedColorArray()
		fill.resize(n * 6)
		fill.fill(col)
		c.append_array(fill)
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
		var m := Vector3(p.x, p.y, z)
		var last := m + Vector3(r, 0, 0)
		for i in range(1, sides + 1):
			var q := Vector2.from_angle(TAU * i / sides) * r
			var next := m + Vector3(q.x, q.y, 0)
			v.append(m)
			v.append(last)
			v.append(next)
			last = next
		_color(sides * 3, col)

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
