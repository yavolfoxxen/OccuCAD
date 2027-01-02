# SPDX-License-Identifier: LGPL-2.1-or-later
# The steps of the open tool: start, selected element, next step.
extends RefCounted

const U := preload("util.gd")
const Actions := preload("actions.gd")
const SketchView := preload("sketch_view.gd")
const SolidTool := preload("solid_tool.gd")
const CopySources := preload("copy_sources.gd")

var ui: Node3D
var part: RefCounted

## start: values that are known before the first step.
func _begin(t: String, start := {}) -> void:
	var sketch: int = part._sketch_now()
	part.tool = t
	part.step = 0
	part.data = start.duplicate()
	part.saying.begin()
	part.side = 0
	part.op = "add" if t in part.COPIES or t in ["pad", "wall", "revolve", "sweep", "pipe", "loft", "helix"] and not part.bodies.is_empty() else "both" if t == "split" else "edge" if t == "lid" else "new"
	part.picks.clear()
	# Use the selection for the first steps.
	part.head = 0
	for o: SolidTool in part.own.values():
		o.clear()
	if part.tool == "pipe" and sketch != 0 and (part.sketches[sketch] as SketchView).closed:   # The selected sketch is the section.
		part.data["sketch"] = sketch
	var first: String = part.want()
	if first in ["sketch", "points", "path", "places", "filled"] and sketch != 0:
		_take({"kind": "sketch", "id": sketch})
		if part.tool == "areas":   # The sketch is not closed. The user selects the shapes first.
			return
	elif first == "sketches?":
		if sketch != 0 and (part._is_tip(sketch) or (part.sketches[sketch] as SketchView).closed):
			part.picks.append({"kind": "sketch", "id": sketch})
	elif first == "sketch_any":
		if sketch == 0 and t == "change_plane":
			sketch = part._lost_sketch()
		if sketch != 0:
			_take({"kind": "sketch", "id": sketch})
	elif "path" in part.STEPS[t] and part.sources.is_empty() and not part.sel.is_empty() and part.sel[-1]["kind"] == "edge":   # The selected edges are the path.
		var l: Array[Dictionary] = part._group()
		part._add_path(l[0]["body"], l.map(func(s: Dictionary) -> int: return s["n"]))
		if first == "path":
			next()
	elif first == "edge?" or first == "face?":
		for s in part._group():
			if s["kind"] == first.left(-1) and (part.picks.is_empty() or part.picks[0]["body"] == s["body"]):
				part.picks.append(s)
			elif first == "edge?" and s["kind"] == "face" and (part.picks.is_empty() or part.picks[0]["body"] == s["body"]):
				part._add_edges(s["body"], {"face": s["n"]})
		if not part.picks.is_empty():
			next()
	elif part.tool in ["join", "subtract", "common"]:
		_take_solids(part.selected_solids())
	elif first == "from":   # Then "A" opens the table immediately.
		var l: Array[int] = part.selected_solids()
		if l.is_empty() and part.bodies.size() == 1:
			l.assign(part.bodies.keys())
		if l.size() == 1:
			part.data["body"] = l[0]
	elif part.tool in ["split", "scale"]:
		var of: Array[int] = part.selected_solids()
		if of.is_empty():
			of.assign(part.bodies.keys().filter(func(id: int) -> bool: return part.bodies[id]["solid"]))
		if of.size() == 1:
			part.data["body"] = of[0]
			if part.tool == "scale":
				_advance()   # The number pad opens.
			else:
				part.step = 1
				for s in part._group():
					if s.get("datum", "") == "plane":
						_take(s)
						break
	elif first == "rim" and part.sel.is_empty():
		var rim: Dictionary = part.offers.rim()
		if not rim.is_empty():
			_take(rim)
	elif first in ["filled", "rim"]:
		for s in part._group():
			if s["kind"] == "face" and (part.pick._is_flat(s["body"], s["n"]) or first == "filled" and part.pick._is_round(s["body"], s["n"])):
				_take(s)
				break
	elif first == "refs?":
		part.datum.start(part.sel)
	elif first == "own":
		for s in part._group():
			if s["kind"] in ["face", "edge"]:
				_take(s)
				break
	elif first == "plane":
		for s in part._group():
			if not part.sources.is_empty() and part._made(s) in part.sources:   # A feature is not its own mirror plane.
				continue
			if s["kind"] == "datum" and s["datum"] == "plane" and part.tool != "angle_sketch" or s["kind"] == "face" and (part.tool != "mirror3d" or part.pick._is_flat(s["body"], s["n"])):
				_take(s)
				break
	elif first == "axis":
		for s in part._group():
			if (part.pick._has_axis(s) or s.get("datum", "") == "axis") and (part.sources.is_empty() or not part._made(s) in part.sources):
				_take(s)
				break
	part.sel.clear()

## The selected solids, in the sequence of the selection. "Join" can use more than two.
func _take_solids(l: Array[int]) -> void:
	if part.tool == "join" and l.size() > 2:
		part.cancel()
		ui.exec({"cmd": "group.begin", "name": "Join"}, true)
		var done := l.slice(1).all(func(id: int) -> bool: return ui.exec({"cmd": "feature.add", "type": "boolean", "op": "add", "body": l[0], "body2": id}).get("ok", false))
		ui.exec({"cmd": "group.end"}, true)
		if done:
			ui.toast("Join: complete. %d solids are now one solid." % l.size())
		return
	for id: int in l.slice(0, 2):
		_take({"kind": "body", "body": id})

## Push A or the thumbstick: complete a list of elements, or type the length.
func next() -> void:
	ui.section.moving = false
	if part.own.has(part.tool) and part.own[part.tool].next(part.want()):
		return
	match part.want():
		"area?":
			part.area_pick._areas_done()
		"path":
			if part.picks.is_empty():
				ui.toast("Select a sketch or an edge first.", true)
				return
			var path := {"path_body": part.picks[0]["body"], "path_edges": part.picks.map(func(p: Dictionary) -> int: return p["n"])}
			if part.changing():
				part._new_path(path)
				return
			part.data.merge(path, true)
			part.picks.clear()
			_advance()
		"pin":   # The table has the other sizes.
			var id := int(part.data["feature"])
			part.cancel()
			ui._shown = id
			ui._show_table("feature")
			ui.tick(0.6)
		"place?":
			ui.toast("Put on solid: complete. The table of the feature has more sizes.")
			ui.tick(0.6)
			part.cancel()
		"edge?", "face?":
			if part.picks.is_empty():
				ui.toast("Select one element or more.", true)
				return
			if part.changing() and ui._feature(int(part.data["feature"])).get("type") in ["fill", "wrap", "hinge"]:
				if ui.exec({"cmd": "feature.edit", "feature": part.data["feature"], "body": part.picks[-1]["body"], "edges" if part.want() == "edge?" else "faces": [part.picks[-1]["n"]]}).get("ok", false):
					ui.toast("The feature uses the new selection.")
					ui.tick(0.6)
				return
			if part.changing():
				# The state gets show_before = 0 after a correct change. Then load_state() stops this tool.
				if ui.exec({"cmd": "feature.edit", "feature": part.data["feature"], "edges" if part.want() == "edge?" else "faces": part.picks.map(func(p: Dictionary) -> int: return p["n"])}).get("ok", false):
					ui.toast("The feature uses the new selection.")
					ui.tick(0.6)
				return
			part.data["body"] = part.picks[0]["body"]
			part.data["edges" if part.want() == "edge?" else "faces"] = part.picks.map(func(p: Dictionary) -> int: return p["n"])
			_advance()
		"sketches?":
			var l: Array = part.picks.map(func(p: Dictionary) -> int: return p["id"])
			var closed: bool = part.loft_type > 1 if part.tool == "loft" else ui._feature(int(part.data["feature"])).get("closed", false)
			if l.size() < (3 if closed else 2):
				ui.toast("A closed loft must have three sketches or more." if closed else "Select two sketches or more.", true)
			elif part.changing():
				# The state gets show_before = 0 after a correct change. Then load_state() stops this tool.
				if ui.exec({"cmd": "feature.edit", "feature": part.data["feature"], "sketches": l}).get("ok", false):
					ui.toast("The feature uses the new selection.")
					ui.tick(0.6)
			else:
				part.data["sketches"] = l
				_advance()
		"neutral":   # Without a face, the core uses the bottom.
			_advance()
		"plane", "knife" when part.tool in part.SKETCH_PLANES or part.tool in ["mirror3d", "split"]:
			part.data["guide"] = 1
		"base":
			_take({"kind": "place", "geo": part._nearest_place()})
		"from" when part.data.has("body"):
			part.data["from"] = Vector3.ZERO
			part.data["to"] = Vector3.ZERO
			part.step += 1
			_advance()
		"to":   # The table then shows the distances and the angles.
			part.data["to"] = part.data["from"]
			_advance()
		"pull":
			ui.ask("Second length" if part.data.has("second") else "Length", U.expr(absf(part.length)), func(e: String) -> void:
				if part.side in [part.THROUGH, part.TO_NEXT]:   # The typed length has priority over "Through all".
					part.side = 0
				part.data.erase("through2")
				part._pull_done(e))

func _take(h: Dictionary) -> void:
	match part.want():
		"points" when h["kind"] == "spot":
			var v := SketchView.new()
			ui.model.add_child(v)
			v.load_sketch({"origin": h["origin"], "normal": h["normal"], "xdir": h["xdir"], "geos": h.get("all", [Vector2(h["at"][0], h["at"][1])]).map(func(p: Vector2) -> Dictionary: return {"id": 1, "type": "point", "points": [{"pos": 3, "p": [p.x, p.y]}]})})
			part.sketches[part.SPOT] = v
			part.data["sketch"] = part.SPOT
			part.data["spot"] = h["at"]
			if h.has("plan"):
				part.data["plan"] = h["plan"]
			part.data["body"] = h["body"]
			part.data["face"] = h["n"]
		"points":
			if (part.sketches[h["id"]] as SketchView).hole_points().is_empty():
				ui.toast("This sketch has no points and no circles.", true)
				return
			part.data["sketch"] = h["id"]
		"places":
			if (part.sketches[h["id"]] as SketchView).hole_places().size() < 2:
				ui.toast("This sketch must have two points or more. The first shape is at one of them.", true)
				return
			part.data["sketch"] = h["id"]
			part._mark = part._sources_centre()
		"base":
			part.data["base"] = h["geo"]
		"wrapped", "filled" when h["kind"] == "face":
			part.data["body"] = h["body"]
			part.data["faces"] = [h["n"]]
		"sketch", "path", "filled":
			var some: Array = part._shapes["areas"] if part.want() in ["sketch", "filled"] and part.tool in part.AREA_TOOLS and part._shapes.get("sketch", 0) == h["id"] else []
			part._shapes = {}
			if not some.is_empty():
				part.data["areas"] = some
			elif part.want() in ["sketch", "filled"] and part.tool in part.AREA_TOOLS and not (part.sketches[h["id"]] as SketchView).closed and not part.area_pick._areas(h["id"]).is_empty():
				part.area_pick._open_areas(h["id"], [], 0, part.tool)
				ui.toast("This sketch has open ends. Select the shapes to use.")
				return
			elif part.want() != "path" and not (part.sketches[h["id"]] as SketchView).closed:
				var n := (part.sketches[h["id"]] as SketchView).open_ends().size()
				if n > 0 and part.tool in ["pad", "pocket"]:
					var t: String = part.tool
					var id := int(h["id"])
					var size: String = part.spoken if part.spoken != "" else part.saying.take("pull")   # "Extrude ten"
					part.cancel()
					ui.message(Actions.label(t), "This sketch has %d open ends. The tool can make a wall along its lines." % n, [
						["Thin wall", func() -> void:
							ui.table.visible = false
							part.tool = t
							part.data = {"sketch": id}
							part.op = "new" if part.bodies.is_empty() else "add"
							part.asking._ask_wall(size), Color("20734a")],
						["Edit sketch", func() -> void:
							ui.table.visible = false
							part.open_sketch(id)], ["Cancel", func() -> void: ui.table.visible = false]])
					return
				ui.toast(part.NOT_CLOSED if n == 0 else "This sketch has %d open ends. Select a closed sketch, or select \"Edit sketch\" and connect them." % n, true)
				return
			if part.tool == "edit_path":
				part._new_path({"path": h["id"]})
				return
			part.data["path" if part.want() == "path" else "sketch"] = h["id"]
		"sketch_any":
			if part.tool == "change_plane":   # The planes are those of the solid before the sketch.
				var r: Dictionary = ui.exec({"cmd": "feature.show_before", "feature": h["id"]})
				if not r.get("ok", false):
					part.cancel()
					return
				part.data["feature"] = h["id"]
			part.data["sketch"] = h["id"]
		"line" when h["kind"] == "datum":
			part.data["axis_datum"] = h["id"]
		"line":
			part.data["axis"] = {"geo": h["geo"], "pos": 0}
		"body" when part.tool == "edit_body":
			# The state gets show_before = 0 after a correct change. Then load_state() stops this tool.
			if ui.exec({"cmd": "feature.edit", "feature": part.data["feature"], part.data.get("key", "body"): h["body"]}).get("ok", false):
				ui.toast("The feature changes the selected solid.")
				ui.tick(0.6)
			return
		"plane", "axis" when part.changing() and part.tool != "change_plane":   # Of a mirror, a pattern or a split
			var c := CopySources.changed(ui, part, h) if part.data.get("key", "") != "begin" else _begin_at(h)
			if c.is_empty():
				ui.toast("Select a flat face of a solid or a construction plane.", true)
				return
			if ui.exec({"cmd": "feature.edit", "feature": part.data["feature"]}.merged(c)).get("ok", false):
				ui.toast("The feature uses the new selection.")
				ui.tick(0.6)
			return
		"corner":
			if ui.exec({"cmd": "feature.edit", "feature": part.data["feature"], "corner": [h["p"].x, h["p"].y, h["p"].z]}).get("ok", false):
				ui.toast("This corner does not move.")
				ui.tick(0.6)
			return
		"body", "body2":
			if part.want() == "body2" and h["body"] == part.data["body"]:
				ui.toast("Select a different solid.", true)
				return
			part.data[part.want()] = h["body"]
		"axis":
			if h["kind"] == "datum":
				part.data["axis_datum"] = h["id"]
			elif h["kind"] == "axis":
				part.data["axis"] = h["axis"]
			else:
				part.data["axis_body"] = h["body"]
				part.data["axis_" + h["kind"]] = h["n"]
		"neutral":
			if h["body"] != part.data["body"]:
				ui.toast("Select a face of the same solid.", true)
				return
			part.data["neutral_face"] = h["n"]
		"plane":
			if h["kind"] == "plane":
				part.data["plane"] = h["plane"]
			elif h["kind"] == "datum":
				part.data["plane_sketch" if part.tool == "mirror3d" else "datum"] = h["id"]
			elif part.tool == "mirror3d":
				part.data["plane_body"] = h["body"]
				part.data["plane_face"] = h["n"]
			elif part.tool in part.SKETCH_PLANES and not part.pick._is_flat(h["body"], h["n"]):
				if not part._use_plane(h):
					return
			else:
				part.data["body"] = h["body"]
				part.data["face"] = h["n"]
		"guide":
			if h["kind"] == "face" and part.pick._is_flat(h["body"], h["n"]):
				part.data["first"] = h
				part.data["guide"] = 2
				ui.tick(0.6)
				return
			if not part._use_plane(h):
				return
		"face2":
			if not part._use_plane(h):
				return
		"knife":
			match h["kind"]:
				"plane":
					part.data["plane"] = h["plane"]
				"datum":
					part.data["plane_sketch"] = h["id"]
				"sketch":
					part.data["sketch"] = h["id"]
				_:
					part.data["plane_body"] = h["body"]
					part.data["plane_face"] = h["n"]
					if h["body"] == part.data["body"]:
						part.data["distance"] = CopySources.to_middle(ui, part, h)
		"rim":
			part.data["body"] = h["body"]
			part.data["plane_body"] = h["body"]
			part.data["plane_face"] = h["n"]
		"hinge_edge":
			part.data["body"] = h["body"]
			part.data["edges"] = [h["n"]]
		"hinge":
			if h["kind"] == "axis":
				part.data["axis"] = part.PLANE_AXES[part.data["plane"]][h["axis"]]
			else:
				part.data["body"] = h["body"]
				part.data["edge"] = h["n"]
		"corner1", "corner2", "corner3":
			var l: Array = part.data.get("points", [])
			var q := l.map(func(a: Array) -> Vector3: return U.v3(a))
			if q.any(func(a: Vector3) -> bool: return a.distance_to(h["p"]) < 1e-4):
				ui.toast("Select a different corner.", true)
				return
			if q.size() == 2 and (q[1] - q[0]).normalized().cross((h["p"] - q[0]).normalized()).length() < 1e-4:
				ui.toast("The three corners are on one line. Select a different corner.", true)
				return
			part.data["points"] = l + [[h["p"].x, h["p"].y, h["p"].z]]
			part.data["body"] = h["body"]
		"own":
			part.data["body"] = h["body"]
			part.data["own"] = {h["kind"]: h["n"]}
			part.picks.append(h)
		"other":
			if h["body"] == part.data["body"]:
				ui.toast("Select a face or a hole of a different solid.", true)
				return
			part.placing._place(h)
			return
		"from":
			part.data["body"] = h["body"]
			part.data["from"] = h["p"]
		"to":
			part.data["to"] = h["p"]
		"at":
			part.data["at"] = [h["p"].x, h["p"].y, h["p"].z]
			part.data["on"] = h["body"]
			part.data["top"] = h["top"]
	ui.tick(0.5)
	_advance()

## The app used a spoken size, or the user did not say this one.
func next_size() -> void:
	if part.spoken != "":
		part.saying.heard()
	part.spoken = part.spoken2
	part.spoken2 = part.spoken3
	part.spoken3 = ""

func _advance() -> void:
	var own: SolidTool = part.own.get(part.tool)
	part.step += 1
	while own != null and own.skips(part.want(), part.data):
		part.step += 1
	if part.want() == "pull" and part.data.has("thin") and not part.asking._show_wall():
		if part.tool == "wall":
			part.step -= 2
			_advance()   # The user types a different thickness.
		else:
			part.asking._ask_wall()
		return
	var w: String = part.want()
	if w == "path" and not part.picks.is_empty():   # The user selected the edges before the tool.
		next()
	elif w == "":
		part._finish()
	elif part.saying.said.has(w):
		part.length = 1.0
		part.data["length" if w == "pull" else w] = part.saying.take(w)
		_advance()
	elif part.tool == "wrap" and w == "height" and part.spoken != "" and preload("surface_choice.gd").negative(ui, U.pad_input(part.spoken, "mm")):
		var said: String = part.spoken
		next_size()
		own.ask(w)
		ui.keypad.enter(said, true)
	elif part.spoken != "" and (w == "pull" or part.ASK.has(w)):
		part.length = 1.0
		part.data["length" if w == "pull" else w] = U.pad_input(part.spoken, "mm" if w == "pull" else part.ASK[w][2])
		next_size()
		_advance()
	elif w == "pull":
		if part.data.has("diameter"):
			part._size = float(part._screw[part.data["fit"]]) if not part._screw.is_empty() else float(ui.cad.exec({"cmd": "eval", "expr": part.data["diameter"]}).get("value", 5.0))
		part.length = 10.0
		part.side = 2 if part.tool == "hole" else 0
		part.head = 0
		part._pull_from = null
		part._turn_to_side()
	elif own != null and own.ask(w):
		pass
	elif w == "radius" and part.tool in ["fillet", "chamfer"]:
		part.chamfer_type = 0
		part.asking._ask_chamfer(U.start_value("2", "mm"))
	elif part.ASK.has(w):
		var a: Array = own.question(w) if own != null else []
		if a.is_empty():
			a = part.ASK[w]
		var v: String = a[1]
		if w == "radius":
			v = "2" if part.tool == "fillet" else "10"
		if part.tool == "draft":
			v = "3"
		elif w == "bend":   # Usual for a bent tube
			v = str(part.data.get("diameter", "5"))
		elif part.tool == "gear" and w == "height":
			v = "8"
		elif part.tool == "thread":
			v = U.num(part.asking._pitch(part.data["body"], part.data["faces"][0]), 3)
		elif w == "clearance":
			v = ui.last_gap
		var t: String = "Radius of the tube" if part.tool == "torus" and w == "radius2" else "Thickness of the gear" if part.tool == "gear" and w == "height" else a[0]
		next_size()   # "Box width sixty height twenty": the app asks only for the second size.
		ui.ask(t, v if part.tool == "thread" or w in ["bend", "clearance"] else U.start_value(v, a[2]), func(e: String) -> void:
			part.data[w] = e
			_advance(), a[2], part.cancel)
		if w == "clearance":
			part.asking._ask_keep()
		if w == "diameter" and part.tool == "hole":
			ui.keypad.add_extra("Screw size", ui._show_table.bind("screws"))

## The start of a pad or a pocket is at this face or construction plane.
static func _begin_at(h: Dictionary) -> Dictionary:
	if h["kind"] == "datum":
		return {"begin_datum": h["id"]}
	return {"begin_face": h["n"], "begin_body": h["body"]} if h["kind"] == "face" else {}
