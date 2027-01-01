# SPDX-License-Identifier: LGPL-2.1-or-later
# The sizes that the user says while a shape is in progress, for example "ten millimeters forty five degrees" after the first point of a line.
# It sets the remaining points of the shape and adds the dimensions.
extends RefCounted

const U := preload("util.gd")

## The sizes that each tool can use after this number of points, in the usual sequence.
## An angle of a direction starts at the horizontal line. A positive value turns to the left.
const SIZES := {
	"line": {1: ["length", "angle"]},
	"rect": {1: ["width", "height"]},
	"rect_center": {1: ["width", "height"]},
	"rect3": {1: ["length", "width", "angle"], 2: ["width"]},
	"polygon": {1: ["radius"]},
	"slot": {1: ["length", "width", "angle"], 2: ["width"]},
	"arc_slot": {1: ["radius", "angle", "width"], 2: ["angle", "width"], 3: ["width"]},
	"circle": {1: ["diameter"]},
	"ellipse": {1: ["radius", "radius", "angle"], 2: ["radius"]},
	"arc_center": {1: ["radius", "angle"], 2: ["angle"]},
	"text": {1: ["height", "angle"]},
	"linear2d": {1: ["distance", "angle"]},
	"copy2d": {1: ["distance", "angle"]},
	"turn2d": {1: ["angle"], 2: ["angle"]},
}
## Different words for the same size. The number changes the value that the user said.
const SAME := {
	"length": {"distance": "%s", "width": "%s", "height": "%s", "depth": "%s"},
	"distance": {"length": "%s"},
	"width": {"length": "%s", "height": "%s", "distance": "%s", "diameter": "%s", "radius": "(%s)*2"},
	"height": {"length": "%s", "distance": "%s", "depth": "%s", "thickness": "%s"},
	"depth": {"length": "%s", "height": "%s", "distance": "%s"},
	"thickness": {"width": "%s", "height": "%s", "size": "%s"},
	"size": {"length": "%s", "distance": "%s", "width": "%s"},
	"gap": {"distance": "%s", "size": "%s"},
	"radius": {"diameter": "(%s)/2"},
	"diameter": {"radius": "(%s)*2"},
}

## After these shapes, the user can say the sizes again. This replaces the last shape.
const AGAIN := ["circle", "rect", "rect_center", "rect3", "polygon", "slot", "ellipse", "arc_center", "arc_slot"]

var _last := {}            # The last shape with spoken sizes, and the condition before it
var ed: Variant            # The sketch editor. Variant: a preload of sketch_editor.gd here would make a loop.

func _init(editor: Variant) -> void:
	ed = editor

## The sizes that the tool can use now. Empty: no shape is in progress, or the tool uses no size.
func names() -> Array:
	return _names(_last["placed"].size()) if _can_correct() else _names(ed.placed.size())

func _names(points: int) -> Array:
	if ed.tool == "text" and ed._text.is_empty():
		return []
	if ed.tool == "line" and ed._arc and points == 1:
		return ["radius", "angle"]
	return SIZES.get(ed.tool, {}).get(points, [])

## True if no shape is in progress, and the last change made a shape with spoken sizes.
func _can_correct() -> bool:
	return not _last.is_empty() and AGAIN.has(ed.tool) and ed.tool == _last["tool"] and ed.placed.is_empty() and is_same(ed.view.data, _last["data"])

## After Undo of a line with spoken sizes, its first point comes back. The user can then say the sizes again.
func bring_back() -> void:
	if _last.get("tool", "") == "line" and ed.tool == "line" and not ed.view.lines.has(_last["geo"]) and _last["placed"].all(func(p: Dictionary) -> bool: return p["ref"] == null or ed.view.point_of(p["ref"]) != null):
		_restore()
	_last = {}

func _restore() -> void:
	ed.placed.assign(_last["placed"].duplicate(true))
	ed.cursor = _last["cursor"].duplicate(true)
	ed._swept = _last["swept"]
	ed._first = _last["first"]
	ed._arc = _last["arc"]

## Uses the sizes for the shape in progress. Each item has "expr" and "name". An empty name: the usual sequence gives the meaning.
## A size that the user did not say comes from the pointer. Gives false if the tool cannot use the sizes.
func use(list: Array) -> bool:
	var again := _can_correct()
	var slots := names()
	if slots.is_empty() or list.is_empty():
		ed.ui.toast("Set the first point of a shape. Then say its size.", true)
		return false
	if ed.tool == "polygon" and list.size() == 1 and str(list[0].get("name", "")) == "" and str(list[0]["expr"]).is_valid_int():
		return _sides(int(list[0]["expr"]))   # A number without a unit
	var got: Variant = match_sizes(slots, list)
	if got == null:
		ed.ui.toast("Say %s." % words(slots), true)
		return false
	for i: int in got:
		var v := _eval(got[i])
		if slots[i] != "angle" and (is_nan(v) or v <= 0.0):
			ed.ui.toast("The size must be more than 0.", true)
			return false
		if is_nan(v):
			ed.ui.toast("The app cannot use this angle.", true)
			return false
	if "keypad" in ed.ui and ed.ui.keypad.visible and ed.ui.keypad.optional:   # The pad for the last shape
		ed.ui.keypad.close()
	var by := {}
	for i: int in got:
		by[slots[i] + ("2" if i > 0 and slots[i] == slots[0] else "")] = got[i]
	if again:
		by = (_last["by"] as Dictionary).merged(by, true)
		if not ed.ui.exec({"cmd": "undo"}).get("ok", false):
			return false
		_restore()
	var was := {"tool": ed.tool, "placed": ed.placed.duplicate(true), "cursor": ed.cursor.duplicate(true), "swept": ed._swept, "first": ed._first, "arc": ed._arc, "by": by}
	_last = {}
	ed._last_ids = []
	if not _make(by):
		if again:   # The old shape comes back.
			ed.ui.exec({"cmd": "redo"})
			ed.placed.clear()
		return false
	if not ed._last_ids.is_empty() and (ed.tool == "line" or ed.placed.is_empty()):   # The shape is complete.
		was["geo"] = int(ed._last_ids[0])
		was["data"] = ed.view.data
		_last = was
	return true

## Gives the expression for each position in slots, or null if an item has no position.
## lengths: for each position, true for a length. Empty: all sizes that are not an angle are lengths.
static func match_sizes(slots: Array, list: Array, lengths: Array = []) -> Variant:
	var out := {}
	for named: bool in [true, false]:   # A number without a name gets a position that stays free.
		for k: Dictionary in list:
			var n := str(k.get("name", ""))
			if (n != "") != named:
				continue
			var at := -1
			var form := "%s"
			for same: bool in [false, true]:
				for i in slots.size():
					if n == "" and slots[i] == "angle" and i > 0:
						continue   # "Ten by twenty" is not an angle: the voice module gives a name to each angle.
					if at < 0 and not out.has(i) and (n == "" or (SAME.get(slots[i], {}).has(n) if same else slots[i] == n)):
						at = i
						form = SAME[slots[i]][n] if same and n != "" else "%s"
			if at < 0:
				return null
			out[at] = _change(form, str(k["expr"]) if slots[at] == "angle" or not lengths.is_empty() and not lengths[at] else U.pad_input(str(k["expr"]), "mm"))
	return out

static func _change(form: String, e: String) -> String:
	if form == "%s":
		return e
	var n := e.get_slice(" ", 0)
	if n.is_valid_float() and (n == e or e.trim_prefix(n + " ") in ["mm", "cm", "in", "m"]):   # "radius 3 mm" becomes "6 mm".
		return U.num(n.to_float() * (2.0 if form.ends_with("2") and "*" in form else 0.5), 6) + e.substr(n.length())
	return form % e

static func words(slots: Array) -> String:
	var l := slots.duplicate()
	if l.size() == 1:
		return "one size: the " + l[0]
	if l[0] == l[1]:
		l[0] = "first " + l[0]
		l[1] = "second " + l[1]
	return "%d sizes or less: %s" % [l.size(), ", ".join(l)]

## The text for the hand panel
func hint() -> String:
	if _can_correct():
		return "To correct the shape, say the %s again." % " or the ".join(names().slice(0, 1 if names().size() < 2 or names()[0] == names()[1] else 2))
	return hint_of(names())

static func hint_of(l: Array) -> String:
	return "" if l.is_empty() else "You can say the %s." % l[0] if l.size() == 1 or l[0] == l[1] else "You can say the %s and the %s." % [l[0], l[1]]

func _eval(e: String) -> float:
	var r: Dictionary = ed.ui.exec({"cmd": "eval", "expr": e}, true)
	return float(r["value"]) if r.get("ok", false) else NAN

func _sides(n: int) -> bool:
	if n < 3 or n > 24:
		ed.ui.toast("Use 3 to 24 sides. For a size, say the unit too.", true)
		return false
	ed.sides = n
	ed.ui.toast("%d sides" % n)
	return true

## Sets the next point. dims: the dimensions, see "sizes" in _commit() of the sketch editor. Gives false if the point was not possible.
func _go(p: Vector2, dims: Array, more: Dictionary = {}) -> bool:
	var before: int = ed.placed.size()
	var c := {"p": p, "ref": null, "kind": 0, "sizes": dims}
	c.merge(more, true)
	ed._typed = true
	ed._last_ids = []
	ed._place(c)
	ed._typed = false
	if ed.placed.size() > before or not ed._last_ids.is_empty():
		return true
	if p.distance_to(ed.placed[-1]["p"] if not ed.placed.is_empty() else Vector2.INF) < 1e-3:
		ed.ui.toast("The size is too small, or the pointer is on the last point.", true)
	return false

## The direction dimension of the first line of the shape
func _turned(by: Dictionary) -> Array:
	return [["direction", 0, by["angle"]]] if by.has("angle") else []

func _make(by: Dictionary) -> bool:
	var tool: String = ed.tool
	var n: int = ed.placed.size()
	var o: Vector2 = ed.placed[0]["p"]
	var c: Vector2 = ed.cursor["p"]
	var far := o.distance_to(c)
	var d := (c - o).normalized() if far > 1e-6 else Vector2.RIGHT
	if by.has("angle") and not tool in ed.TURNS:
		d = Vector2.from_angle(deg_to_rad(_eval(by["angle"])))
	match tool:
		"line":
			return _tangent(by, o, d, far) if ed._arc else _line(by, o, d, far)
		"circle":
			return _go(o + d * _eval(by["diameter"]) * 0.5, [["diameter", 0, by["diameter"]]])
		"rect", "rect_center":
			return _rect(by, o, c)
		"polygon":
			return _go(o + d * _eval(by["radius"]), [["radius", ed.sides, by["radius"]]])
		"text":
			var m: float = ed._text["ratio"]
			var dims := [["distance", 0, ed._height("(" + by["height"], m)]] if by.has("height") else []
			return _go(o + d * (_eval(by["height"]) * m if by.has("height") else far), dims + _turned(by))
		"linear2d", "copy2d":
			var v := _eval(by["distance"]) if by.has("distance") else far
			if v < 1e-3:
				ed.ui.toast("Say the distance too.", true)
				return false
			ed._copy(o + d * v, null, by.get("distance", ""))
			return true
		"turn2d":
			ed._turn(by["angle"])
			return true
		"slot", "rect3":
			return _first_side(by, n, o, d, far)
		"ellipse":
			var b: Vector2 = ed.placed[1]["p"] if n > 1 else o + d * (_eval(by["radius"]) if by.has("radius") else far)
			if n == 1 and not _go(b, [["distance", 0, by["radius"], 3, 0, 1]] if by.has("radius") else []):
				return false
			var e: String = by.get("radius2", "") if n == 1 else by["radius"]
			return e == "" or _go(o + (b - o).normalized().orthogonal() * _eval(e), [["distance", 0, e, 3, 0, 2]])
		"arc_center", "arc_slot":
			return _round(by, n, o, d, far)
	return false

func _line(by: Dictionary, o: Vector2, d: Vector2, far: float) -> bool:
	var more := {}
	if not by.has("angle"):   # The line stays horizontal, vertical, parallel or perpendicular, as the pointer shows.
		if ed.cursor["kind"] in [ed.HORIZONTAL, ed.VERTICAL]:
			more["kind"] = ed.cursor["kind"]
		if ed.cursor.has("guide"):
			more["guide"] = ed.cursor["guide"]
	var dims := [["distance", 0, by["length"]]] if by.has("length") else []
	if not _go(o + d * (_eval(by["length"]) if by.has("length") else far), dims + _turned(by), more):
		return false
	if not by.has("length"):
		ed._ask_dimension([{"geo": int(ed._last_ids[0]), "pos": 0}], true)
	return true

## The angle is the part of the circle that the arc makes. A positive value turns to the left.
func _tangent(by: Dictionary, o: Vector2, d: Vector2, far: float) -> bool:
	var t: Vector2 = ed._tip_direction()
	var sweep := 2.0 * t.angle_to((ed.cursor["p"] - o as Vector2).normalized() if far > 1e-6 else t)
	if by.has("angle"):
		sweep = deg_to_rad(_eval(by["angle"]))
	if absf(sweep) < 2e-3 or absf(sweep) > TAU - 2e-3:
		ed.ui.toast("Use an angle between 0 and 360 degrees." if by.has("angle") else "Move the pointer to the side of the last line first.", true)
		return false
	var chord := _eval(by["radius"]) * 2.0 * sin(absf(sweep) * 0.5) if by.has("radius") else far
	return _go(o + t.rotated(sweep * 0.5) * chord, [["radius", 0, by["radius"]]] if by.has("radius") else [])

func _rect(by: Dictionary, o: Vector2, c: Vector2) -> bool:
	var k := 0.5 if ed.tool == "rect_center" else 1.0
	for m: String in ["width", "height"]:
		if not by.has(m):   # The pad shows the size to the pointer.
			var now: float = absf(c.x - o.x if m == "width" else c.y - o.y) / k
			var tool: String = ed.tool
			ed.ui.ask(m.capitalize(), U.expr(now) if now > 1e-3 else U.start_value("10", "mm"), func(e: String) -> void:
				if ed.tool == tool and ed.placed.size() == 1 and ed.placed[0]["p"] == o:
					var all := by.duplicate()
					all[m] = e
					if ed._value(e) > 0.0:
						_rect(all, o, c)
					else:
						ed.ui.toast("The size must be more than 0.", true))
			return true
	var p := Vector2(_eval(by["width"]) * (1 if c.x >= o.x else -1), _eval(by["height"]) * (1 if c.y >= o.y else -1)) * k
	return _go(o + p, [["distance", 0, by["width"]], ["distance", 1, by["height"]]])

## The first line of a slot or an inclined rectangle, and then the width
func _first_side(by: Dictionary, n: int, o: Vector2, d: Vector2, far: float) -> bool:
	var c: Vector2 = ed.cursor["p"]
	if n == 1:
		var dims := [["distance", 0, by["length"]]] if by.has("length") else []
		if not _go(o + d * (_eval(by["length"]) if by.has("length") else far), dims + _turned(by)):
			return false
	if not by.has("width"):
		return true
	var b: Vector2 = ed.placed[1]["p"]
	var side := -(b - o).normalized().orthogonal()   # To the left
	if side.dot(c - o) < -1e-6:
		side = -side
	var w: String = by["width"]
	return _go(b + side * _eval(w) * 0.5, [["radius", 1, "(%s)/2" % w]]) if ed.tool == "slot" else _go(b + side * _eval(w), [["distance", 1, w]])

func _round(by: Dictionary, n: int, o: Vector2, d: Vector2, far: float) -> bool:
	var slot: bool = ed.tool == "arc_slot"
	var turn := _eval(by["angle"]) if by.has("angle") else rad_to_deg(ed._swept) if n == 2 else 0.0
	if n < 3 and (by.has("angle") or by.has("width")) and (absf(turn) < 0.1 or absf(turn) >= 360.0):
		ed.ui.toast("Use an angle between 0 and 360 degrees." if by.has("angle") else "Say the angle before the width.", true)
		return false
	if n == 1:
		var r: String = by.get("radius", "")
		if not _go(o + d * (_eval(r) if r != "" else far), [] if r == "" else [["distance", 0, r, 3, 3]] if slot else [["radius", 0, r]]):
			return false
	if n < 3 and (by.has("angle") or by.has("width")):
		ed._swept = deg_to_rad(turn)
		if not _go(o + (ed.placed[1]["p"] - o as Vector2).rotated(ed._swept), []):
			return false
	if not by.has("width"):
		return true
	var a: Vector2 = ed.placed[1]["p"] - o
	return _go(o + a * (1.0 + _eval(by["width"]) * 0.5 / a.length()), [["radius", 1, "(%s)/2" % by["width"]]])

## Sets the direction of a line: horizontal, vertical or an angle from the X axis.
func direct(geo: int, e: String) -> void:
	var v := _eval(e)
	var turn := wrapf(v, -180.0, 180.0)
	var flat := absf(turn) < 1e-4 or absf(turn) > 180.0 - 1e-4
	if flat or absf(absf(turn) - 90.0) < 1e-4:
		var t := "horizontal" if flat else "vertical"
		ed.ui.sync()
		if not ed._has_constraint(t, geo):
			ed.ui.exec({"cmd": "sketch.constrain", "type": t, "a": {"geo": geo, "pos": 0}}, true)
		return
	# The core measures from "a" to "b", to the left. The value is always positive.
	var axis := {"geo": -1, "pos": 0}
	var l := {"geo": geo, "pos": 0}
	ed._add_size({"type": "angle", "a": axis if turn > 0.0 else l, "b": l if turn > 0.0 else axis, "expr": e if turn == v and turn > 0.0 else U.num(absf(turn), 6)})
