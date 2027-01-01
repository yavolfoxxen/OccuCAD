# SPDX-License-Identifier: LGPL-2.1-or-later
# The sizes that the user measures in the picture of a sketch. The user can give the real value of a size, for example from a caliper.
# The app then corrects the scale of the picture, so all other sizes change too. The core keeps the list in the picture ("sizes" of picture.set).
# A position in the list: x in widths of the picture and y in heights, from its centre. So the sizes follow each change of the picture.
extends RefCounted

const U := preload("res://vr/util.gd")
const GOOD := Color("20734a")
const START := 100.0       # A new picture has this length. Its scale is not known.
const WARN := 0.03         # A larger change can show that the surface has a different height.
const AGREE := 0.01        # If corrected sizes agree less than this, the app tells the user.
const C_SIZE := Color(0.35, 0.85, 1.0)
const C_REAL := Color(0.2, 0.95, 0.35)

var ui: Node
var photo: RefCounted      # photo_tools.gd
var from: Variant = null   # The first point of a new size, on the plane of the sketch
var _labels: Array[Label3D] = []

## The sizes of the picture of the open sketch: {at, circle, real, use}, and a, b, now: the two points on the plane and the measured size in mm
func list(p: Dictionary = photo.picture()) -> Array:
	var out: Array = []
	var m := _map(p) if not p.is_empty() else Transform2D()
	for q: Dictionary in p.get("sizes", []):
		var s := {"at": q["at"], "circle": q.get("circle", false), "real": float(q.get("real", 0.0)), "use": q.get("use", false)}
		s["a"] = m * Vector2(s["at"][0], s["at"][1])
		s["b"] = m * Vector2(s["at"][2], s["at"][3])
		s["now"] = (s["a"] as Vector2).distance_to(s["b"])
		out.append(s)
	return out

func _map(p: Dictionary) -> Transform2D:
	return Transform2D(deg_to_rad(p["angle"]), Vector2(p["x"], p["y"])) * Transform2D(Vector2(p["width"], 0), Vector2(0, p["height"]), Vector2.ZERO)

## The list for the core
func _data(l: Array) -> Array:
	return l.map(func(s: Dictionary) -> Dictionary:
		var q := {"at": s["at"]}
		if s["circle"]:
			q["circle"] = true
		if s["real"] > 0.0:
			q["real"] = s["real"]
			q["use"] = s["use"]
		return q)

func text(s: Dictionary) -> String:
	return ("\u2300 " if s["circle"] else "") + U.length(s["now"], 2)

# --- The tool ---

func begin() -> void:
	from = null

## The trigger at this point of the plane
func click(at: Vector2, radius: float) -> void:
	var i := -1 if from != null else label_at(at, radius)
	if i >= 0:
		ask(i)
		return
	var hits: Array = photo.snaps(at, radius)
	var near: Array = hits.filter(func(h: Dictionary) -> bool: return h["kind"] in [1, 4])
	if from != null:
		var b: Vector2 = near[0]["p"] if not near.is_empty() else hits[0]["p"] if not hits.is_empty() else at
		if b.distance_to(from) < 1e-6:
			ui.toast("Set the second point at a different position.", true)
			return
		var a: Vector2 = from
		from = null
		add(a, b, false)
		return
	if not near.is_empty():
		from = near[0]["p"]
		return
	var e: int = photo.edge_at(at, radius)
	if e < 0:
		from = at
		return
	var c: Dictionary = photo.node.curve(e)
	var m: Transform2D = photo.map(photo.picture())
	if c["type"] == "line":
		add(m * (c["a"] as Vector2), m * (c["b"] as Vector2), false)
	else:   # At 45 degrees, so that two different scales have the same effect.
		var d := Vector2.ONE.normalized() * float(c["radius"])
		add(m * (c["center"] - d as Vector2), m * (c["center"] + d as Vector2), true)

func add(a: Vector2, b: Vector2, circle: bool) -> void:
	var p: Dictionary = photo.picture()
	var back := _map(p).affine_inverse()
	var x := back * a
	var y := back * b
	var l := list(p)
	l.append({"at": [x.x, x.y, y.x, y.y], "circle": circle, "real": 0.0, "use": false})
	if ui.exec({"cmd": "picture.set", "sizes": _data(l)}).get("ok", false):
		ui.toast("%s. Point to the number and pull the trigger to give the real size." % U.length(a.distance_to(b), 2))

## B: stops a new size that has only one point. False: there is none.
func back() -> bool:
	var was := from != null
	from = null
	return was

## The size with its number near this point, or -1
func label_at(at: Vector2, radius: float) -> int:
	var l := list()
	var best := -1
	var near := radius * 1.5
	for i in l.size():
		var d := at.distance_to(_place(l[i]))
		if d < near:
			near = d
			best = i
	return best

func _place(s: Dictionary) -> Vector2:
	return ((s["a"] as Vector2) + s["b"]) * 0.5

# --- The real value ---

## Opens the number pad for the real size. The pad also takes a spoken number.
func ask(i: int) -> void:
	var l := list()
	if i < 0 or i >= l.size():
		return
	var s: Dictionary = l[i]
	ui.ask("Real size. In the photo: %s" % text(s), U.expr(s["real"] if s["real"] > 0.0 else s["now"]), set_real.bind(i))
	ui.keypad.add_extra("Remove this size" if s["real"] <= 0.0 else "Remove the real size", remove.bind(i))

func remove(i: int) -> void:
	var l := list()
	if i < l.size():
		if l[i]["real"] > 0.0:   # The other real sizes then give the scale.
			l[i]["real"] = 0.0
			l[i]["use"] = false
			_apply(l, i, false)
		else:
			l.remove_at(i)
			ui.exec({"cmd": "picture.set", "sizes": _data(l)})
	_refresh()

func set_real(expr: String, i: int) -> void:
	var v: float = ui.cad.exec({"cmd": "eval", "expr": expr}).get("value", 0.0)
	var l := list()
	if i >= l.size():
		return
	if v <= 0.0:
		ui.toast("The size must be more than 0.", true)
		return
	l[i]["real"] = v
	l[i]["use"] = false
	var p: Dictionary = photo.picture()
	var others := l.any(func(s: Dictionary) -> bool: return s["use"])
	var new := not others and absf(maxf(p["width"], p["height"]) - START) < 1e-6   # Nobody set the scale of this picture.
	var change: float = v / l[i]["now"] - 1.0
	var use := func() -> void:
		l[i]["use"] = true
		_apply(l, i)
	if new or absf(change) <= WARN:
		use.call()
		return
	ui.message("The difference is %s %%" % U.num(absf(change) * 100.0, 1),
		"The photo shows %s, and the real size is %s. Is this size at the same height as the others? A surface nearer to the camera looks too large, and it gives an incorrect scale for the others." % [U.length(l[i]["now"], 2), U.length(v, 2)],
		[["Same height: correct all", func() -> void:
			ui.table.visible = false
			use.call(), GOOD],
		["Different height: keep the scale", func() -> void:
			ui.table.visible = false
			ui.exec({"cmd": "picture.set", "sizes": _data(l)})
			_refresh()],
		["Cancel", func() -> void: ui.table.visible = false]])

## One scale for all corrected sizes. Each one has the same weight.
static func one_scale(l: Array) -> float:
	var x := 0.0
	var xx := 0.0
	for s: Dictionary in l:
		if s["use"]:
			var k: float = s["now"] / s["real"]
			x += k
			xx += k * k
	return x / xx if xx > 0.0 else 1.0

## A scale for the width and a scale for the height of the picture. ZERO: the directions of the sizes are too similar.
static func two_scales(l: Array, angle: float) -> Vector2:
	var m := [0.0, 0.0, 0.0, 0.0, 0.0]
	for s: Dictionary in l:
		if s["use"]:
			var d: Vector2 = ((s["b"] - s["a"]) as Vector2).rotated(-angle) / s["real"]
			var x := d.x * d.x
			var y := d.y * d.y
			m = [m[0] + x * x, m[1] + x * y, m[2] + y * y, m[3] + x, m[4] + y]
	var k: float = m[0] * m[2] - m[1] * m[1]
	if k < 0.1 * m[0] * m[2] or k <= 0.0:
		return Vector2.ZERO
	var u: float = (m[3] * m[2] - m[4] * m[1]) / k
	var v: float = (m[4] * m[0] - m[3] * m[1]) / k
	return Vector2(sqrt(u), sqrt(v)) if u > 0.0 and v > 0.0 else Vector2.ZERO

## The largest difference between the corrected sizes and the real ones, for example 0.01
static func worst(l: Array, k: Vector2, angle: float) -> float:
	var w := 0.0
	for s: Dictionary in l:
		if s["use"]:
			w = maxf(w, absf((((s["b"] - s["a"]) as Vector2).rotated(-angle) * k).length() / s["real"] - 1.0))
	return w

## Gives the picture the scale of the real sizes, in one undo step. The first point of size i stays at its position.
func _apply(l: Array, i: int, tell := true) -> void:
	var p: Dictionary = photo.picture()
	var turn := deg_to_rad(p["angle"])
	var n := l.filter(func(s: Dictionary) -> bool: return s["use"]).size()
	var k := one_scale(l)
	if not _scale(l, i, Vector2(k, k)) or n == 0 or not tell:
		return
	var off := worst(l, Vector2(k, k), turn)
	var two := two_scales(l, turn) if n > 1 else Vector2.ZERO
	var lines: bool = not ui.sketch.view.types.is_empty()
	var note := " The lines of the sketch did not change." if lines and absf(k - 1.0) > 1e-4 else ""
	if off > AGREE and two != Vector2.ZERO and absf(two.x / two.y - 1.0) < 0.15:
		# The sizes are from before the change, and the two scales too.
		ui.message("The real sizes do not agree", "With one scale, the largest error is %s %%. The photo is possibly from an angle. Two different scales, for the width and for the height of the photo, give an error of %s %%.%s" % [U.num(off * 100.0, 1), U.num(worst(l, two, turn) * 100.0, 1), note],
			[["Use two scales", func() -> void:
				ui.table.visible = false
				var now := list()
				if now.size() == l.size():
					_scale(now, i, two / k), GOOD],
			["Keep one scale", func() -> void: ui.table.visible = false]])
	elif n > 1:
		ui.toast("The app changed all sizes. The %d real sizes agree within %s %%.%s" % [n, U.num(off * 100.0, 1), note], off > AGREE)
	else:
		ui.toast("The app changed all sizes by %s %%.%s" % [U.num((k - 1.0) * 100.0, 1), note])

func _scale(l: Array, i: int, k: Vector2) -> bool:
	var p: Dictionary = photo.picture()
	var turn := deg_to_rad(p["angle"])
	var a: Vector2 = l[i]["a"]
	var c := a + ((Vector2(p["x"], p["y"]) - a).rotated(-turn) * k).rotated(turn)
	var ok: bool = ui.exec({"cmd": "picture.set", "x": c.x, "y": c.y, "width": float(p["width"]) * k.x, "height": float(p["height"]) * k.y, "sizes": _data(l)}).get("ok", false)
	_refresh()
	return ok

# --- The table ---

func _refresh() -> void:
	if ui.table.visible and photo.page == "sizes":
		ui._show_table("picture", false)

func rows() -> Array:
	var out: Array = []
	var l := list()
	for i in l.size():
		var s: Dictionary = l[i]
		var real := "Give the real size"
		if s["real"] > 0.0:
			real = "Real: %s" % U.length(s["real"], 2) + ("  (%s %%)" % U.num((s["now"] / s["real"] - 1.0) * 100.0, 1) if s["use"] else "  (different height)")
		out.append([{"text": "%d" % (i + 1), "w": 0.08}, {"text": text(s), "w": 0.27}, {"id": "pic_real:%d" % i, "text": real, "w": 0.48, "align": 1, "on": s["use"]}, {"id": "pic_remove:%d" % i, "text": "Remove", "w": 0.17, "align": 1}])
	if l.is_empty():
		out.append([{"text": "There are no sizes. Push \"Measure\".", "w": 1.0}])
	return [out, [{"id": "pic:measure", "text": "Measure", "w": 0.3, "align": 1, "bg": GOOD}, {"id": "pic:back", "text": "Back", "w": 0.25, "align": 1}]]

# --- The display ---

## The sizes and the new size. Gives the text for the hand.
func draw(r: U.Ribbons, at: Vector2, w: float, radius: float) -> String:
	var l := list()
	var hot := -1 if from != null else label_at(at, radius)
	for i in l.size():
		var c := C_REAL if l[i]["use"] else C_SIZE
		r.seg(l[i]["a"], l[i]["b"], w * (1.8 if i == hot else 1.0), c)
		for e: Vector2 in [l[i]["a"], l[i]["b"]]:
			r.dot(e, w * 1.8, c)
	r.ring(at, w * 3.0, w * 0.8, U.C_ACCENT)
	if from != null:
		var hits: Array = photo.snaps(at, radius)
		var b: Vector2 = hits[0]["p"] if not hits.is_empty() else at
		r.path(PackedVector2Array([from, b]), w * 0.8, U.C_SNAP, 0, true)
		r.dot(b, w * 1.8, U.C_SNAP)
		return U.length((from as Vector2).distance_to(b), 2)
	if hot >= 0:
		return "Trigger: give the real size"
	var e: int = photo.edge_at(at, radius)
	if e >= 0:
		r.path(photo.lines(PackedInt32Array([e]))[0], w * 1.8, U.C_ACCENT)
	return ""

## Each frame: the numbers on the picture
func update(on: bool) -> void:
	var l := list() if on else []
	while _labels.size() < l.size():
		_labels.append(ui._label(32, 0.0005))
	for i in _labels.size():
		_labels[i].visible = i < l.size()
		if i < l.size():
			var q := _place(l[i])
			var view: Node3D = ui.sketch.view
			var t: String = text(l[i])
			if _labels[i].text != t:
				_labels[i].text = t
			_labels[i].modulate = C_REAL if l[i]["use"] else C_SIZE
			_labels[i].global_transform = Transform3D(view.global_basis.orthonormalized(), view.global_transform * Vector3(q.x, q.y, 0))
