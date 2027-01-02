# SPDX-License-Identifier: LGPL-2.1-or-later
# "Construction plane", "Construction axis" and "Construction point". The user selects elements, and the core finds the object that they give.
# More than one result is possible: the thumbstick shows the next one.
extends "solid_tool.gd"

const KINDS := ["datum_plane", "datum_axis", "datum_point"]
const NAME := {"datum_plane": "plane", "datum_axis": "axis", "datum_point": "point"}
const TEXTS := {"offset": ["Distance from the plane", "20", "mm"], "angle": ["Angle about the line", "45", "\u00b0"], "along": ["Position between the two ends, from 0 to 1", "0.5", ""]}

var solution := 0
var _ahead := {}             # The answers of the core for the state `_of`: fields -> answer
var _of := {}

func clear() -> void:
	solution = 0
	_ahead = {}

## The user changes what a finished object uses.
func _feature() -> Dictionary:
	return part.ui._feature(int(part.data["feature"])) if part.tool == "edit_refs" else {}

func kind() -> String:
	return str(_feature().get("kind", "plane")) if part.tool == "edit_refs" else NAME.get(part.tool, "plane")

## Uses the selection for the first elements.
func start(l: Array[Dictionary]) -> void:
	for s in l:
		if s["kind"] in ["face", "edge", "datum"]:
			part.picks.append(s)

## The element below the pointer. A point has priority over a line, and a line over a surface.
func find(o: Vector3, d: Vector3) -> Variant:
	var hit: Dictionary = part.pick._find_body(o, d)
	var c: Variant = part.pick._find_corner(o, d, 0, 0.015)
	if c != null:
		return c
	var q: Variant = part.datums.find(o, d, ["point"])
	if q == null:
		q = _sketch_point(o, d)
	if q == null:
		q = part.pick._find_edge(o, d, 0)
	if q == null:
		q = part.datums.find(o, d, ["axis"])
	if q == null:
		q = part.pick._find_curve(o, d, hit.get("t", INF) + 0.5)
	if q == null:
		q = part.pick._find_axis(o, d)
	if q != null:
		return q
	var far: float = hit.get("t", INF)   # A construction plane before the solid counts only at its border.
	for p: Variant in [part.datums.find(o, d, ["plane"], far, not hit.is_empty()), part.pick._find_plane(o, d, far)]:
		if p != null and (p["p"] as Vector3).distance_to(o) < far:
			q = p
			far = (p["p"] as Vector3).distance_to(o)
	if q != null:
		return q
	if not hit.is_empty():
		var f: Dictionary = part.pick._face_of(hit)
		return f if f["n"] > 0 else null
	if kind() == "point" and part.picks.is_empty():   # A position before the hand
		return {"kind": "free", "p": (o + d * (0.25 / part.ui.view.mm())).snappedf(U.grid_step(part.ui.view.mm()))}
	return null

func _sketch_point(o: Vector3, d: Vector3) -> Variant:
	var best := 0.015
	var out: Variant = null
	for id: int in part.sketches:
		var v: Node3D = part.sketches[id]
		if not v.visible:
			continue
		for g: Dictionary in v.points:
			var p: Vector3 = v.transform * Vector3(g["p"].x, g["p"].y, 0.0)
			var a := d.angle_to(p - o)
			if a < best:
				best = a
				out = {"kind": "sketch_point", "id": id, "n": [g["geo"], g["pos"]], "p": p}
	return out

## The item for the field "from" of the core
static func item(h: Dictionary) -> Dictionary:
	match h["kind"]:
		"face", "edge":
			return {"body": h["body"], h["kind"]: h["n"]}
		"corner":
			return {"body": h["body"], "corner": U.arr3(h["p"])}
		"datum":
			return {"datum": h["id"]}
		"plane":
			return {"plane": h["plane"]}
		"axis":
			return {"axis": h["axis"]}
		"curve":
			return {"sketch": h["id"], "geo": h["geo"]}
		"sketch_point":
			return {"sketch": h["id"], "geo": h["n"][0], "pos": h["n"][1]}
	return {"at": U.arr3(h["p"])}

static func same(a: Dictionary, b: Dictionary) -> bool:
	return str(item(a)) == str(item(b))

func fields(l: Array) -> Dictionary:
	var c := {"from": l.map(func(h: Dictionary) -> Dictionary: return item(h))}
	if part.tool == "edit_refs":
		c["feature"] = int(part.data["feature"])
	else:
		c["kind"] = kind()
	if solution != 0:
		c["solution"] = solution
	for k: String in TEXTS:
		if part.data.has(k):
			c[k] = part.data[k]
	return c

## The position that these elements give. It asks the core only after a change.
func _place(l: Array) -> Dictionary:
	if l.is_empty():
		return {}
	var c := fields(l)
	var key := str(c)
	if not is_same(_of, part.ui.state) or _ahead.size() > 50:
		_of = part.ui.state
		_ahead = {}
	if not _ahead.has(key):
		_ahead[key] = part.ui.cad.exec({"cmd": "datum.preview"}.merged(c))
	return _ahead[key]

## The selection, with the element below the pointer if they give a result together
func _shown() -> Dictionary:
	var l: Array = part.picks.duplicate()
	if part.hover != null and not l.any(func(h: Dictionary) -> bool: return same(h, part.hover)):
		var r := _place(l + [part.hover])
		if r.get("ok", false) or l.is_empty():
			return r
	return _place(l)

func control(main: Variant, _o: Vector3, _d: Vector3, can_point: bool, _pulls: bool) -> bool:
	if not can_point:
		return true
	if main.step.x != 0:
		turn(main.step.x)
	if main.step.y != 0 and part.tool != "edit_refs":
		other_kind(-main.step.y)
	if main.trigger_down and part.hover != null:
		pick(part.hover)
	elif main.click_down:
		type_value()
	elif main.low_down:
		part.next()
	return true

## The next result of the same selection
func turn(by: int) -> void:
	var n := int(_shown().get("solutions", 1))
	if n > 1:
		solution = posmod(solution + by, n)
		part.ui.tick(0.3)

func other_kind(by: int) -> void:
	part.tool = KINDS[posmod(KINDS.find(part.tool) + by, 3)]
	for k: String in ["offset", "angle"]:
		part.data.erase(k)
	solution = 0
	part.ui.tick(0.3)

func pick(h: Dictionary) -> void:
	var was: int = part.picks.size()
	part.picks.assign(part.picks.filter(func(s: Dictionary) -> bool: return not same(s, h)))
	if part.picks.size() == was:
		part.picks.append(h)   # The result stays the one that the preview shows.
	else:
		solution = 0
	part.ui.tick(0.4)

func next(step: String) -> bool:
	if step != "refs?":
		return false
	var ui: Node = part.ui
	if part.picks.is_empty():
		ui.toast("Select one element or more.", true)
		return true
	if part.spoken != "" and part.tool == "datum_plane":   # "Construction plane twenty"
		part.data["offset"] = U.pad_input(part.spoken, "mm")
	var c := fields(part.picks)
	if part.tool == "edit_refs":   # The state gets show_before = 0 after a correct change. Then load_state() stops this tool.
		if ui.exec({"cmd": "feature.edit"}.merged(c)).get("ok", false):
			ui.toast("The construction object uses the new selection.")
			ui.tick(0.6)
		return true
	var t: String = part.tool
	var r: Dictionary = ui.exec({"cmd": "feature.add", "type": "datum"}.merged(c))
	if not r.get("ok", false):
		return true
	part.cancel()
	part.datums.shown = true
	if t == "datum_plane":   # Its arrow is visible.
		part._pulled = int(r["feature"])
	else:
		ui.toast("%s: complete." % ui._feature(int(r["feature"])).get("name", "Construction object"))
	ui.tick(0.6)
	return true

## The values that this selection can use
func values() -> Array[String]:
	var out: Array[String] = []
	if kind() == "plane":
		out.append("offset")
		if part.picks.any(func(h: Dictionary) -> bool: return h["kind"] in ["edge", "axis", "curve"] or h.get("datum", "") == "axis") and part.picks.any(func(h: Dictionary) -> bool: return h["kind"] in ["face", "plane"] or h.get("datum", "") == "plane"):
			out.push_front("angle")
	if part.picks.size() == 2 and kind() != "axis" or part.picks.size() == 1 and part.picks[0]["kind"] in ["edge", "curve"]:
		out.append("along")
	return out

## The number pad. The purple key selects a different value.
func type_value(n := 0) -> void:
	var all := values()
	if part.picks.is_empty() or all.is_empty():
		part.ui.toast("Select one element or more." if part.picks.is_empty() else "This object has no size.", true)
		return
	var k := all[n % all.size()]
	part.ui.ask(TEXTS[k][0], str(part.data.get(k, U.start_value(TEXTS[k][1], "mm") if k == "offset" else TEXTS[k][1])), func(e: String) -> void:
		part.data[k] = e
		part.ui.tick(0.3), TEXTS[k][2])
	if all.size() > 1:
		part.ui.keypad.add_extra(TEXTS[all[(n + 1) % all.size()]][0].get_slice(" ", 0), type_value.bind(n + 1))

func preview(r: U.Ribbons3, w: float) -> Dictionary:
	var view: RefCounted = part.datums
	for a: String in part.AXES:   # The base planes and the axes are also available.
		r.seg3(-part.AXES[a] * part.pick._axis_length(), part.AXES[a] * part.pick._axis_length(), w, Color(part.AXIS_COL[a], 0.8))
	for n: String in part.PLANES:
		var c: PackedVector3Array = part.pick._plane_corners(n)
		for i in 4:
			r.seg3(c[i], c[(i + 1) % 4], w * 0.7, Color(part.AXIS_COL[{"XY": "Z", "XZ": "Y", "YZ": "X"}[n]], 0.6))
	for h: Dictionary in part.picks + ([part.hover] if part.hover != null else []):
		_mark(r, w, h, Color.WHITE if h == part.hover else U.C_ACCENT)
	var q := _shown()
	if q.is_empty():
		return {}
	var at: Vector3 = part.hover["p"] if part.hover != null else part.picks[-1].get("p", Vector3.ZERO)
	if not q.get("ok", false):
		return {"text": str(q.get("error", "")), "at": at}
	var t: Transform3D = view.frame(q)
	view.mark(r, w * 1.6, kind(), t, float(q["size"]), U.C_SNAP)
	if kind() == "plane":
		r.seg3(t.origin, t * Vector3(0, 0, view.half(float(q["size"])) * 0.4), w * 1.5, U.C_SNAP)
	var n := int(q.get("solutions", 1))
	return {"text": "%s%s" % [kind().capitalize(), ": result %d of %d" % [posmod(solution, n) + 1, n] if n > 1 else ""], "at": t.origin}

## Faces and edges get their color from part_draw.gd.
func _mark(r: U.Ribbons3, w: float, h: Dictionary, c: Color) -> void:
	match h["kind"]:
		"corner", "sketch_point", "free":
			r.dot3(h["p"], w * 4.0, c)
		"axis":
			r.seg3(-part.AXES[h["axis"]] * part.pick._axis_length(), part.AXES[h["axis"]] * part.pick._axis_length(), w * 3.0, c)
		"plane":
			var l: PackedVector3Array = part.pick._plane_corners(h["plane"])
			r.quad3(l[0], l[1], l[2], l[3], Color(c, 0.3))
		"curve":
			var v: Node3D = part.sketches.get(h["id"])
			if v != null and v.lines.has(h["geo"]):
				r.path3(part.preview._lift(v, v.lines[h["geo"]], 0.0), w * 3.0, c)

func how(_step: String, _text: String) -> String:
	var out := "Select the elements that give the %s: points, lines, faces or planes. Then push A." % kind()
	if not part.picks.is_empty():
		var n := int(_place(part.picks).get("solutions", 1))
		out = "Push A to accept, or select more elements."
		if n > 1:
			out += " Thumbstick left or right: the next of %d results." % n
		if not values().is_empty():
			out += " Push the thumbstick in to type the %s." % {"offset": "distance", "angle": "angle", "along": "position"}[values()[0]]
	return out + ("" if part.tool == "edit_refs" else " Thumbstick up or down: plane, axis or point.")

## The rows for the table of the feature
static func rows(f: Dictionary) -> Array:
	var out := [[{"text": "It uses", "w": 0.3}, {"text": ", ".join(f.get("from", [])).left(1).to_upper() + ", ".join(f.get("from", [])).substr(1), "w": 0.7, "col": U.C_DIM}]]
	if int(f.get("solutions", 1)) > 1:
		var n := int(f["solutions"])
		out.append([{"text": "Result", "w": 0.5}, {"id": "datum_next", "text": "%d of %d" % [posmod(int(f.get("solution", 0)), n) + 1, n], "w": 0.5}])
	var move: Array = f.get("move", ["0", "0", "0"])
	for i in 3 if f.get("kind") == "point" else 0:
		out.append([{"text": "Movement %s" % "XYZ"[i], "w": 0.5}, {"id": "datum_move:%d" % i, "text": U.size_text(text(move[i])), "w": 0.5}])
	out.append([{"text": "Visible", "w": 0.5}, {"id": "option:hidden", "text": "No" if f.get("hidden", false) else "Yes", "w": 0.5}])
	return out

static func text(v: Variant) -> String:
	return v if v is String else U.num(float(v))

## The sizes that the user can also add
static func more_sizes(f: Dictionary) -> Array:
	return (["offset", "angle"] if f.get("kind", "") == "plane" else []) + ["along"]
