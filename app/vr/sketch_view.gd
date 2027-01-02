# SPDX-License-Identifier: LGPL-2.1-or-later
# Shows one sketch: curves, points, constraint icons, dimensions, grid and the temporary preview.
extends Node3D

const U := preload("util.gd")
const Actions := preload("actions.gd")
const CELL := 72         # Pixels of one icon or one character in the picture for all marks.
const COLS := 14
const FONT := 40         # Size of the characters in that picture.
const OUTLINE := 14
const TOUCH := 2e-4      # Two ends with a smaller distance touch. The core uses almost the same value.
const INNER := "180 - ("
const DimensionTypes := preload("dimension_types.gd")
const DIMS := DimensionTypes.ALL

var lines := {}          # Geometry id -> PackedVector2Array
var boxes := {}          # Geometry id -> Rect2 around the line
var types := {}          # Geometry id -> type
var fixed := {}          # Geometry id -> true for geometry that cannot move
var texts := {}          # Geometry id -> {text, lines} for a text. Its line in `lines` is the base line.
var fresh := {}          # Constraint id -> true for the new ones of "Complete sketch"
var models := {}         # Geometry id -> true for a copy of an edge or a corner of a solid
var under: U.Ribbons     # Lines below the sketch: the geometry of the model
var guides := {}         # Geometry id -> true for construction geometry
var points: Array[Dictionary] = []   # {geo, pos, p}
var tags: Array[Dictionary] = []     # Constraint marks: {id, type, p, text}
var data := {}
var against: Array[int] = []   # The constraints that refused the last command. They are red until the sketch changes.
var closed := false

var _drawn := {}         # Geometry id -> [line, width, color, dashed], vertices and colors of the last picture.
var _at := {}            # Geometry id and position -> point
var _curves := ArrayMesh.new()
var _over := ArrayMesh.new()
var _grid := ArrayMesh.new()
var _icons := ArrayMesh.new()
var _grid_key := ""
var _ends: Variant = null     # Result of open_ends() for this sketch.
var _tips := PackedVector3Array()   # x, y and index in `points` of each end point of a curve that is not a guide line.
var _moved := {}              # Geometry id -> true if it changed after the last _tags()
var _marks := {}              # Constraint id -> Mark of the last picture
var _bounds: Variant = null   # Result of bounds() for this sketch.
static var _atlas: SubViewport
static var _chars := {}       # Character -> [position in the picture, width]

## The picture of one constraint. It stays the same until the constraint or its geometry changes.
class Mark:
	var k: Dictionary
	var refs: Array[Dictionary]
	var w: float
	var c: Color
	var tags: Array[Dictionary]        # One for a dimension. One or two for icons.
	var lines: U.Ribbons               # Only a dimension has it.
	var mid := Vector2.ZERO            # The side of a dimension: see _stale().
	var side := Vector2.ZERO
	var first := Vector2.ZERO          # The side for a dimension at the center of the sketch
	var cells: Array[Vector2i] = []    # Icons in the same cell are adjacent.
	var at: Array[int] = []            # Position of each icon in its cell
	var icons := PackedVector3Array()
	var uv := PackedVector2Array()
	var col := PackedColorArray()

func _init() -> void:
	for a: Array in [[_grid, -3, false], [_curves, 1, true], [_icons, 2, true], [_over, 5, true]]:
		var m := MeshInstance3D.new()
		m.mesh = a[0]
		m.material_override = U.flat_material(a[2], a[1])
		m.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
		add_child(m)
		if a[0] == _icons:
			m.name = "Icons"

func _ready() -> void:
	if _atlas == null or not is_instance_valid(_atlas):
		_atlas = SubViewport.new()
		_atlas.size = Vector2i(CELL * COLS, CELL * COLS)
		_atlas.transparent_bg = true
		_atlas.disable_3d = true
		_atlas.render_target_update_mode = SubViewport.UPDATE_ONCE
		var c := Control.new()
		c.size = _atlas.size
		c.draw.connect(func() -> void:
			for i in ICONS.size():
				Actions.draw_icon(c, Vector2(i % COLS + 0.5, floori(float(i) / COLS) + 0.5) * CELL, CELL * 0.8, Actions.LIST[ICONS[i]]["icon"], Color.WHITE)
			var f := ThemeDB.fallback_font
			var up := (f.get_ascent(FONT) - f.get_descent(FONT)) * 0.5
			for ch: String in _chars:
				var g: Array = _chars[ch]
				var p := (Vector2(g[0]) + Vector2(0.5, 0.5)) * CELL + Vector2(-g[1] * 0.5, up)
				c.draw_char_outline(f, p, ch, FONT, OUTLINE, Color.BLACK)
				c.draw_char(f, p, ch, FONT))
		_atlas.add_child(c)
		get_tree().root.add_child.call_deferred(_atlas)
	(get_node("Icons") as MeshInstance3D).material_override.albedo_texture = _atlas.get_texture()

const C_MARK := Color("c9d6e6")
const C_REFERENCE := Color("8fa3b8")   # A dimension that only shows its value
const ENDED: Array[String] = ["line", "arc", "spline"]   # The curves with two ends
const ABC: Array[String] = ["a", "b", "c"]
# The two triangles of an icon, and their positions in the icon picture.
static var _quad := PackedVector3Array([Vector3(-1, 1, 0), Vector3(1, 1, 0), Vector3(1, -1, 0), Vector3(-1, 1, 0), Vector3(1, -1, 0), Vector3(-1, -1, 0)])
static var _quad_uv := PackedVector2Array([Vector2(0, 0), Vector2(1, 0), Vector2(1, 1), Vector2(0, 0), Vector2(1, 1), Vector2(0, 1)])
const ICONS := ["horizontal", "vertical", "parallel", "perpendicular", "tangent", "equal", "symmetric", "point_on", "lock", "even", "middle_line"]

func load_sketch(sk: Dictionary) -> void:
	data = sk
	against.clear()
	var was := lines
	lines = {}
	boxes.clear()
	_bounds = null
	_ends = null
	types.clear()
	var was_text := texts
	texts = {}
	guides.clear()
	models.clear()
	fixed.clear()
	points.clear()
	var was_at := _at
	_at = {}
	_tips.clear()
	closed = sk.get("closed", false)
	transform = frame(sk)
	for g: Dictionary in sk.get("geos", []):
		var id := int(g["id"])
		var l := PackedVector2Array()
		if g.get("line") is PackedVector2Array:   # The core gives this type. The replacement for the tests gives arrays.
			l = g["line"]
		else:
			for q: Variant in g.get("line", []):
				l.append(U.v2(q))
		lines[id] = l
		boxes[id] = U.box_of(l)
		types[id] = g["type"]
		if not g.get("free", int(sk.get("dof", 1)) != 0):
			fixed[id] = true
		if g.get("model", false):
			models[id] = true
		if g.get("construction", false):
			guides[id] = true
		if g.has("outline"):
			var all: Array[PackedVector2Array] = []
			for c: Variant in g["outline"]:
				all.append(PackedVector2Array(c))
				boxes[id] = (boxes[id] as Rect2).merge(U.box_of(all[-1]))
			texts[id] = {"text": g.get("text", ""), "lines": all}
		if was.get(id) != l or was_text.has(id) != texts.has(id):
			_moved[id] = true
		var ends: bool = (g["type"] in ENDED or g["type"] == "ellipse") and not guides.has(id)
		var tip := 10 if g["type"] == "ellipse" else 1   # Only a part of an ellipse has the points 10 and 11.
		for q: Dictionary in g.get("points", []):
			var p := U.v2(q["p"])
			var key := Vector2i(id, int(q["pos"]))
			if was_at.get(key) != p:
				_moved[id] = true
			points.append({"geo": id, "pos": int(q["pos"]), "p": p})
			_at[key] = p
			if ends and (key.y == tip or key.y == tip + 1):
				_tips.append(Vector3(p.x, p.y, points.size() - 1))
	for id: int in was:
		if not lines.has(id):
			_moved[id] = true

## Transform from the sketch plane to the model, in millimetres.
static func frame(sk: Dictionary) -> Transform3D:
	var x := U.v3(sk.get("xdir", [1, 0, 0])).normalized()
	var n := U.v3(sk.get("normal", [0, 0, 1])).normalized()
	return Transform3D(Basis(x, n.cross(x), n), U.v3(sk.get("origin", [0, 0, 0])))

## Distance from p to a curve, or INF if it is more than limit.
func distance(geo: int, p: Vector2, limit: float) -> float:
	var d := U.near(lines[geo], boxes[geo], p, limit)
	if not texts.has(geo) or not (boxes[geo] as Rect2).grow(limit).has_point(p):
		return d
	if _crossings(geo, p) % 2 == 1:   # In a letter
		return 0.0
	for l: PackedVector2Array in texts[geo]["lines"]:
		d = minf(d, U.near(l, boxes[geo], p, limit))
	return d

## The curves that make the solid.
func outlines(geo: int) -> Array:
	return texts[geo]["lines"] if texts.has(geo) else [] if guides.has(geo) else [lines[geo]]

## Number of curves of this element to the right of the point.
func _crossings(geo: int, p: Vector2) -> int:
	var n := 0
	for l: PackedVector2Array in outlines(geo):
		for i in range(1, l.size()):
			var a := l[i - 1]
			var b := l[i]
			if (a.y > p.y) != (b.y > p.y) and p.x < (b.x - a.x) * (p.y - a.y) / (b.y - a.y) + a.x:
				n += 1
	return n

func bounds() -> Rect2:
	if _bounds == null:
		_bounds = _find_bounds()
	return _bounds

func _find_bounds() -> Rect2:
	var r := Rect2()
	var first := true
	for id: int in lines:
		if lines[id].is_empty():
			continue
		r = boxes[id] if first else r.merge(boxes[id])
		first = false
	for p in points:   # A sketch for holes can contain only points.
		if types[p["geo"]] == "point":
			r = Rect2(p["p"], Vector2.ZERO) if first else r.expand(p["p"])
			first = false
	return r

func point_of(ref: Dictionary) -> Variant:
	var g := int(ref.get("geo", 0))
	var s := int(ref.get("pos", 0))
	if g < 0 and s > 0:
		return Vector2.ZERO
	return _at.get(Vector2i(g, 1 if s == 0 and types.get(g) == "point" else s))   # The position 1 is the start.

func middle_of(ref: Dictionary) -> Vector2:
	var p: Variant = point_of(ref)
	if p != null:
		return p
	var l: PackedVector2Array = lines.get(int(ref.get("geo", 0)), PackedVector2Array())
	if l.is_empty():
		return Vector2.ZERO
	return (l[0] + l[1]) * 0.5 if l.size() == 2 else l[l.size() / 2]

func radius_of(geo: int) -> float:
	var c: Variant = point_of({"geo": geo, "pos": 3})
	var l: PackedVector2Array = lines.get(geo, PackedVector2Array())
	return (l[0] - c).length() if c != null and not l.is_empty() else 0.0

## The end points that no other end point touches: {geo, pos, p}. Guide lines do not count.
func open_ends() -> Array:
	if _ends != null:
		return _ends
	_ends = []
	var sorted := _tips.duplicate()   # The sequence follows x. Thus only the next points can touch a point.
	sorted.sort()
	var n := sorted.size()
	var touched := {}
	for i in n:
		var a := sorted[i]
		for k in range(i + 1, n):
			var b := sorted[k]
			if b.x - a.x > TOUCH:
				break
			if absf(b.y - a.y) <= TOUCH:
				touched[a.z] = true
				touched[b.z] = true
	for q in _tips:
		if not touched.has(q.z):
			_ends.append(points[int(q.z)])
	return _ends

## Pairs of open ends that are almost at the same position. The nearest pairs are first.
func gaps() -> Array:
	var ends := open_ends()
	var limit := maxf(bounds().size.x, bounds().size.y) * 0.05
	var pairs: Array = []
	if ends.size() > 200:   # Too many pairs for one frame.
		return pairs
	for i in ends.size():
		for k in range(i + 1, ends.size()):
			var a: Dictionary = ends[i]
			var b: Dictionary = ends[k]
			var d := (a["p"] as Vector2).distance_to(b["p"])
			# A connection must not make a short line disappear.
			if a["geo"] != b["geo"] and d <= limit and d < minf(boxes[a["geo"]].size.length(), boxes[b["geo"]].size.length()) * 0.5:
				pairs.append([d, a, b])
	pairs.sort_custom(func(x: Array, y: Array) -> bool: return x[0] < y[0])
	var used := {}
	var out: Array = []
	for q: Array in pairs:
		var a := "%d:%d" % [q[1]["geo"], q[1]["pos"]]
		var b := "%d:%d" % [q[2]["geo"], q[2]["pos"]]
		if not used.has(a) and not used.has(b):
			used[a] = true
			used[b] = true
			out.append([q[1], q[2]])
	return out

## The text about the open ends when the user completes the sketch. It is empty for a closed sketch and for a
## sketch of holes. It is also empty for one open line with its two ends far apart, because that can be a path.
func open_text() -> String:
	var n := open_ends().size()
	if closed or n == 0 or (n == 2 and gaps().is_empty()):
		return ""
	return "This sketch has %d open ends. To make a solid, select \"Edit sketch\" and connect them." % n

## Positions of the holes: each point and each centre of a circle.
func hole_points() -> PackedVector2Array:
	return PackedVector2Array(hole_places().values())

## The same positions. The key is the id of the point or the circle.
func hole_places() -> Dictionary:
	var out := {}
	for p in points:
		if types[p["geo"]] == "point" or (types[p["geo"]] == "circle" and not guides.has(p["geo"])):
			out[int(p["geo"])] = p["p"]
	return out

## True if the point is inside a closed profile.
func inside(p: Vector2) -> bool:
	var n := 0
	for id: int in lines:
		var box: Rect2 = boxes[id]
		if p.y < box.position.y or p.y > box.end.y or p.x > box.end.x:   # The line cannot be to the right of the point.
			continue
		n += _crossings(id, p)
	return n % 2 == 1

## The core can need a different value from the one that the user types. This separates the two:
## {kind, value, pre, post}. The expression for the core is pre + value + post.
## inner: the angle between two lines (see SketchEditor.angle_command). height: the height of the letters of a text.
func formula(k: Dictionary) -> Dictionary:
	var e := str(k.get("expr", ""))
	if k["type"] == "angle" and e.begins_with(INNER):
		return {"kind": "inner", "value": e.trim_prefix(INNER).left(-1), "pre": INNER, "post": ")"}
	var at := e.rfind(")*")
	if k["type"] == "distance" and at > 0 and e.begins_with("(") and k.get("a") is Dictionary and texts.has(int(k["a"].get("geo", 0))) and e.substr(at + 2).is_valid_float():
		return {"kind": "height", "value": e.substr(1, at - 1), "pre": "(", "post": e.substr(at), "ratio": float(e.substr(at + 2))}
	return {"kind": "", "value": e, "pre": "", "post": ""}

## The line of a curve. For an axis, it is the same unit line that SketchEditor uses for the value of an angle.
func _line_of(g: int) -> PackedVector2Array:
	return PackedVector2Array([Vector2.ZERO, Vector2.RIGHT if g == -1 else Vector2.DOWN]) if g < 0 else lines.get(g, PackedVector2Array())

## w is the line width in millimetres on the plane.
func rebuild(w: float, selected: Array, dimmed: bool = false, show_ends: bool = false) -> void:
	var r := U.Ribbons.new()
	if under != null:
		r.v.append_array(under.v)
		r.c.append_array(under.c)
	var sel := {}
	for s: Dictionary in selected:
		if s.has("geo"):
			sel["%d:%d" % [s["geo"], s["pos"]]] = true
	var now := {}
	for id: int in lines:
		var s := sel.has("%d:0" % id)
		var base := Color(0.55, 0.62, 0.72, 0.8) if dimmed else U.C_MODEL if models.has(id) else U.C_FULL if fixed.has(id) else U.C_FREE
		var c := U.C_ACCENT if s else (Color(base.r, base.g, base.b, 0.6) if guides.has(id) else base)
		var look := [lines[id], w * (1.7 if s else 1.0), c, guides.has(id), texts.get(id, {})]
		var old: Array = _drawn.get(id, [])
		if old.is_empty() or old[0] != look:   # During a drag, most curves stay the same.
			var one := U.Ribbons.new()
			one.path(look[0], look[1], c, 0.0, look[3])
			if texts.has(id):
				for l: PackedVector2Array in texts[id]["lines"]:
					one.path(l, look[1], U.C_ACCENT if s else base)
			old = [look, one.v, one.c]
		now[id] = old
		r.v.append_array(old[1])
		r.c.append_array(old[2])
	_drawn = now
	if not dimmed:
		var some := not sel.is_empty()
		var plain := PackedVector2Array()
		var chosen := PackedVector2Array()
		for p in points:
			if some and sel.has("%d:%d" % [p["geo"], p["pos"]]):
				chosen.append(p["p"])
			else:
				plain.append(p["p"])
		r.dots(plain, w * 1.7, Color.WHITE)
		r.dots(chosen, w * 2.6, U.C_ACCENT)
	else:
		for p in points:
			if types[p["geo"]] == "point":
				r.dot(p["p"], w * 2.0, Color.WHITE)
	if show_ends:
		for q: Dictionary in open_ends():
			r.ring(q["p"], w * 5.0, w * 1.2, U.C_BAD)
	_tags(r, w, selected, not dimmed)
	r.commit(_curves)

## ids: the constraints that do not agree with a command. Only those with a mark are useful for the user.
func show_against(ids: Array) -> void:
	against.clear()
	for k: Dictionary in data.get("constraints", []):
		if (k["type"] in DIMS or k["type"] in ICONS) and ids.any(func(i: Variant) -> bool: return int(i) == int(k["id"])):
			against.append(int(k["id"]))

func _tags(r: U.Ribbons, w: float, selected: Array, on: bool) -> void:
	tags.clear()
	var stack := {}
	var now := {}
	var icons: Array[Mark] = []
	var same := true   # The icons are the same as in the last picture.
	var bad := {}
	for i: Variant in data.get("conflicts", []) + against:
		bad[int(i)] = true
	for i: Variant in data.get("redundant", []):
		bad[int(i)] = true
	var picked := {}
	for s: Dictionary in selected:
		if s.has("constraint"):
			picked[int(s["constraint"])] = true
	for k: Dictionary in (data.get("constraints", []) if on else []):
		var t: String = k["type"]
		var dim := t in DIMS
		if not dim and not t in ICONS:   # No mark, for example for two points that touch.
			continue
		var id := int(k["id"])
		var c := U.C_BAD if bad.has(id) else (U.C_ACCENT if picked.has(id) else U.C_SNAP if fresh.has(id) else C_REFERENCE if k.get("reference", false) else Color(C_MARK, 0.65) if k.get("weak", false) else C_MARK)
		var m: Mark = _marks.get(id)
		if m == null or m.w != w or m.c != c or m.k != k or _stale(m):
			m = _new_mark(k, id, t, dim, w, c)
			same = false
		if m.refs.is_empty():
			continue
		now[id] = m
		if dim:
			r.v.append_array(m.lines.v)
			r.c.append_array(m.lines.c)
		elif not _place(m, stack):
			same = false
		icons.append(m)
		tags.append_array(m.tags)
	for id: int in _marks:
		same = same and now.has(id)
	_marks = now
	_moved.clear()
	if same:
		return
	_icons.clear_surfaces()
	if icons.is_empty():
		return
	var a := []
	a.resize(Mesh.ARRAY_MAX)
	var v := PackedVector3Array()
	var uv := PackedVector2Array()
	var col := PackedColorArray()
	for m in icons:
		v.append_array(m.icons)
		uv.append_array(m.uv)
		col.append_array(m.col)
	a[Mesh.ARRAY_VERTEX] = v
	a[Mesh.ARRAY_TEX_UV] = uv
	a[Mesh.ARRAY_COLOR] = col
	_icons.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, a)

## True if the geometry of the mark moved, or if its dimension must go to the other side of the sketch.
func _stale(m: Mark) -> bool:
	for f in m.refs:
		if _moved.has(int(f["geo"])):
			return true
	return m.side != Vector2.ZERO and _outer(m.mid, m.first) != m.side

## The outer side of the sketch for a dimension at mid. s: the side if the dimension is at the center.
func _outer(mid: Vector2, s: Vector2) -> Vector2:
	return -s if (mid - bounds().get_center()).dot(s) < -1e-3 else s

func _new_mark(k: Dictionary, id: int, t: String, dim: bool, w: float, c: Color) -> Mark:
	var m := Mark.new()
	m.k = k
	m.w = w
	m.c = c
	for f: String in ABC:
		if k.get(f) is Dictionary and int(k[f].get("geo", 0)) != 0:
			m.refs.append(k[f])
	if m.refs.is_empty():
		return m
	if dim:
		m.lines = U.Ribbons.new()
		var at := _dimension(m.lines, t, m.refs, w, c, m, -1 if formula(k)["kind"] == "inner" else 1)
		m.tags.append({"id": id, "type": t, "p": at, "text": _dimension_text(k, t)})
		_write(m)
		return m
	var n := ICONS.find(t)
	var d := Vector2.ONE / COLS
	var one := Transform2D(0.0, d, 0.0, Vector2(n % COLS, floori(float(n) / COLS)) * d) * _quad_uv
	for i in mini(m.refs.size(), 1 if t in ["tangent", "symmetric", "point_on"] else 2):
		var p := middle_of(m.refs[i])
		m.cells.append(Vector2i(int(p.x / (w * 10)), int(p.y / (w * 10))))
		m.at.append(0)
		m.tags.append({"id": id, "type": t, "p": p, "text": Actions.label(t)})
		m.uv.append_array(one)
	m.col.resize(m.uv.size())
	m.col.fill(c)
	return m

## Puts the icons of a mark adjacent to the icons before it. Gives false if one of them moved.
func _place(m: Mark, stack: Dictionary) -> bool:
	var at: Array[int] = []
	for cell in m.cells:
		stack[cell] = stack.get(cell, 0) + 1
		at.append(stack[cell])
	if at == m.at:
		return true
	m.icons.clear()
	for i in at.size():
		var p: Vector2 = middle_of(m.refs[i]) + Vector2(-3.0 + 15.0 * at[i], 12.0) * m.w
		m.tags[i]["p"] = p
		var h := m.w * 7.5
		m.icons.append_array(Transform3D(Basis.from_scale(Vector3(h, h, 1)), Vector3(p.x, p.y, 0)) * _quad)   # One call for the 6 corners.
	m.at = at
	return false

func _dimension_text(k: Dictionary, t: String) -> String:
	var val := float(k.get("value", 0.0))
	var form := formula(k)
	var e: String = form["value"]
	if form["kind"] == "inner":
		val = 180.0 - val
	elif form["kind"] == "height":
		val /= form["ratio"]
	var txt := ("H " if form["kind"] == "height" else "") + (U.length(val) if U.inches and DimensionTypes.unit(t) == "mm" else U.num(val))
	if DimensionTypes.unit(t) != "mm":
		txt += "\u00b0"
	elif t == "radius":
		txt = "R " + txt
	elif t in ["diameter", "axis_diameter"]:
		txt = "Dia " + txt
	elif t == "arc_length":
		txt = "Arc " + txt
	if k.get("reference", false):
		return "(%s)" % txt if str(k.get("name", "")) == "" else "(%s = %s)" % [k["name"], txt]
	if e != "" and not e.is_valid_float():
		txt += "  (%s)" % e
	return txt

## Draws the lines of a dimension. Gives the position of the text. m gets the side of the dimension.
## same: for an angle with an axis. 1: the angle between the two directions, -1: the other angle, 0: not known.
func _dimension(r: U.Ribbons, t: String, refs: Array[Dictionary], w: float, c: Color, m: Mark = null, same: int = 0) -> Vector2:
	var g := int(refs[0]["geo"])
	var thin := w * 0.55
	if t == "radius" or t == "diameter":
		var o: Variant = point_of({"geo": g, "pos": 3})
		if o == null:
			return Vector2.ZERO
		var d := Vector2.from_angle(PI / 4)
		var l: PackedVector2Array = lines[g]
		if types[g] == "arc":
			d = (l[l.size() / 2] - o).normalized()
		var e: Vector2 = o + d * radius_of(g)
		r.seg(o if t == "radius" else o * 2.0 - e, e + d * w * 9, thin, c)
		return e + d * w * 24
	if t == "angle":
		var l1 := _line_of(g)
		var l2 := _line_of(int(refs[1]["geo"])) if refs.size() > 1 else l1
		if refs.size() < 2 or l1.size() < 2 or l2.size() < 2:
			return middle_of(refs[0]) + Vector2(0, w * 16)
		var x: Variant = Geometry2D.line_intersects_line(l1[0], l1[1] - l1[0], l2[0], l2[1] - l2[0])
		if x == null:
			return middle_of(refs[0])
		var d1 := (((l1[0] + l1[1]) * 0.5) - x as Vector2).normalized()
		var d2 := (((l2[0] + l2[1]) * 0.5) - x as Vector2).normalized()
		if same != 0 and (g < 0) != (int(refs[1]["geo"]) < 0):   # An axis goes in the two directions. Show the side that agrees with the value.
			if g < 0:
				d1 = l1[1] * (1.0 if d2.dot(l2[1] - l2[0]) >= 0.0 else -1.0) * same
			else:
				d2 = l2[1] * (1.0 if d1.dot(l1[1] - l1[0]) >= 0.0 else -1.0) * same
		r.path(U.arc_points(x, w * 20, d1.angle(), d1.angle_to(d2)), thin, c)
		var d := d1 + d2
		return x + (d.normalized() if d.length() > 0.01 else d1.orthogonal()) * w * 34
	if t in ["arc_length", "arc_angle"]:
		var o: Variant = point_of({"geo": g, "pos": 3})
		if o == null or lines[g].size() < 2:
			return middle_of(refs[0])
		var from := (lines[g][0] - o as Vector2).angle()
		var s := DimensionTypes.span(self, g)
		var far := radius_of(g) + w * 16 if t == "arc_length" else minf(w * 20, radius_of(g) * 0.7)
		r.path(U.arc_points(o, far, from, s), thin, c)
		for i in 2:
			var d := Vector2.from_angle(from + s * i)
			r.seg(o + d * (radius_of(g) + w * 3 if t == "arc_length" else 0.0), o + d * far * 1.1, thin, c)
		return o + Vector2.from_angle(from + s * 0.5) * (far + w * 12)
	var a: Vector2
	var b: Vector2
	var two := DimensionTypes.ends(self, t, refs) if t in ["gap", "far", "axis_diameter"] or (t == "distance" and refs.size() == 2 and point_of(refs[0]) == null and point_of(refs[1]) == null) else PackedVector2Array()
	if two.size() == 2:
		a = two[0]
		b = two[1]
	elif refs.size() == 1:
		var l: PackedVector2Array = lines.get(g, PackedVector2Array())
		if l.size() < 2:
			return middle_of(refs[0])
		a = l[0]
		b = l[l.size() - 1]
	else:
		var pa: Variant = point_of(refs[0])
		var pb: Variant = point_of(refs[1])
		if pa == null and pb == null:
			return middle_of(refs[0])
		if pa == null or pb == null:   # A point and a line.
			var p: Vector2 = pa if pa != null else pb
			var l := _line_of(int(refs[1 if pa != null else 0]["geo"]))
			if l.size() < 2:
				return p
			a = p
			b = l[0] if l[0].is_equal_approx(l[1]) else l[0] + (p - l[0]).project((l[1] - l[0]).normalized())   # The constraints can make a line very short.
		else:
			a = pa
			b = pb
	if t == "distance_x":
		b.y = a.y
	elif t == "distance_y":
		b.x = a.x
	var s := (b - a).normalized().orthogonal()
	# Put the dimension on the outer side of the sketch.
	var mid := (a + b) * 0.5
	var start := s
	s = _outer(mid, s)
	if m != null:
		m.mid = mid
		m.first = start
		m.side = s
	var o := s * w * 16
	r.seg(a + s * w * 3, a + o * 1.15, thin, c)
	r.seg(b + s * w * 3, b + o * 1.15, thin, c)
	r.seg(a + o, b + o, thin, c)
	return mid + o + s * w * 9

## The place of a character in the picture for all marks, and its width.
static func _char(ch: String) -> Array:
	if not _chars.has(ch):
		var n := ICONS.size() + _chars.size()
		if n >= COLS * COLS:   # No more room. The parameters use a small number of different characters.
			return _chars.values()[0]
		_chars[ch] = [Vector2i(n % COLS, floori(float(n) / COLS)), ThemeDB.fallback_font.get_char_size(ch.unicode_at(0), FONT).x]
		if is_instance_valid(_atlas):
			(_atlas.get_child(0) as Control).queue_redraw()
			_atlas.render_target_update_mode = SubViewport.UPDATE_ONCE
	return _chars[ch]

## Makes the rectangles for the text of a dimension. All texts and icons are one mesh, so the sketch needs one draw call for them.
## A Label3D needs two draw calls for each text.
func _write(m: Mark) -> void:
	var t: String = m.tags[0]["text"]
	var size := m.w * 0.3   # Millimetres for each pixel
	var all: Array = []
	var x := 0.0
	for ch in t:
		all.append(_char(ch))
		x -= all[-1][1] * 0.5
	for i in all.size():
		var wide: float = all[i][1]
		var a := -OUTLINE * 0.5 if i == 0 else 0.0   # Only the ends show the outline at the side.
		var b := wide + (OUTLINE * 0.5 if i == all.size() - 1 else 0.0)
		var at: Vector2 = m.tags[0]["p"] + Vector2(x + (a + b) * 0.5, 0) * size
		var left: float = (all[i][0].x + 0.5) * CELL - wide * 0.5
		var place := Transform2D(0.0, Vector2(b - a, CELL) / (CELL * COLS), 0.0, Vector2(left + a, all[i][0].y * CELL) / (CELL * COLS))
		m.icons.append_array(Transform3D(Basis.from_scale(Vector3((b - a) * 0.5 * size, CELL * 0.5 * size, 1)), Vector3(at.x, at.y, 0)) * _quad)
		m.uv.append_array(place * _quad_uv)
		x += wide
	m.col.resize(m.uv.size())
	m.col.fill(m.c)

func overlay(r: U.Ribbons) -> void:
	r.commit(_over)

func show_grid(centre: Vector2, step: float, w: float, on: bool) -> void:
	var c := (centre / (step * 5.0)).round() * step * 5.0
	var key := "%s %s %s" % [c, step, on]
	if key == _grid_key:
		return
	_grid_key = key
	var r := U.Ribbons.new()
	if on:
		var h := step * 25.0
		for i in range(-25, 26):
			var major := i % 5 == 0
			var col := Color(0.6, 0.7, 0.85, 0.22 if major else 0.09)
			r.seg(c + Vector2(i * step, -h), c + Vector2(i * step, h), w * 0.5, col)
			r.seg(c + Vector2(-h, i * step), c + Vector2(h, i * step), w * 0.5, col)
		if absf(c.y) <= h:
			r.seg(Vector2(c.x - h, 0), Vector2(c.x + h, 0), w * 0.8, Color(0.95, 0.35, 0.35, 0.7))
		if absf(c.x) <= h:
			r.seg(Vector2(0, c.y - h), Vector2(0, c.y + h), w * 0.8, Color(0.4, 0.85, 0.4, 0.7))
	r.commit(_grid)
