# SPDX-License-Identifier: LGPL-2.1-or-later
# The selection, and the steps of the open tool for solids. At the end of the steps it sends the command for the feature.
# The lists are in part_tools.gd, the display in part_display.gd, the search in part_pick.gd and the preview in part_draw.gd.
extends "part_tools.gd"

const U := preload("util.gd")
const Actions := preload("actions.gd")
const SketchView := preload("sketch_view.gd")
const PullHandle := preload("pull_handle.gd")
const SolidTool := preload("solid_tool.gd")
const BoltTool := preload("bolt_tool.gd")
const WrapTool := preload("wrap_tool.gd")
const HingeTool := preload("hinge_tool.gd")
const GridBoxTool := preload("grid_box_tool.gd")
const PostTool := preload("post_tool.gd")
const ScrewTool := preload("screw_tool.gd")
const PipeTool := preload("pipe_tool.gd")
const CopiesTool := preload("copies_tool.gd")
const FillTool := preload("fill_tool.gd")
const HolePlaces := preload("hole_places.gd")
const SameHole := preload("same_hole.gd")
const MeasureTool := preload("measure_tool.gd")
const Pins := preload("pins.gd")
const PartDisplay := preload("part_display.gd")
const PartPick := preload("part_pick.gd")
const PartDraw := preload("part_draw.gd")
const PartAreas := preload("part_areas.gd")
const PlaceTool := preload("place_tool.gd")
const PartMeasure := preload("part_measure.gd")
const PartCommands := preload("part_commands.gd")
const PartSizes := preload("part_sizes.gd")
const SolidSizes := preload("solid_sizes.gd")
const PartOffers := preload("part_offers.gd")
const PartPrompt := preload("part_prompt.gd")
const PartSteps := preload("part_steps.gd")
const CopySources := preload("copy_sources.gd")
const DatumTool := preload("datum_tool.gd")
const DatumView := preload("datum_view.gd")

var ui: Node3D
var bodies := {}             # Body id -> {node, edges, mesh, tri, faces}
var sketches := {}           # Sketch id -> SketchView
var sel: Array[Dictionary] = []   # {kind: "sketch|face|edge", ...}
var tool := "select"
var step := 0
var data := {}               # Values of the command that is in work.
var picks: Array[Dictionary] = []
var _shapes := {}             # {sketch, areas, seen}: the selected areas of the selected sketch, for the next tool. Empty: all shapes.
var hover: Variant = null
var length := 10.0
var side := 0
var _mark := Vector3.ZERO    # The middle of the shapes to copy.
var _size := 5.0             # Diameter of the hole, for the preview.
var _screw := {}             # Sizes of the selected screw, or {}.
var _pulled := 0                     # The new "Move faces". Its arrow is visible until the user selects something.
var _last := 0                       # Result of last_feature() for the state `_last_of`.
var _last_of := {}
var marked := 0              # Feature that the pointer shows in the history, or 0.
var reach := 0.25            # Length of the visible ray, in metres.
var spoken := ""             # Size from a voice command, such as "extrude ten". The first size step uses it.

var spoken2 := ""            # Second spoken size.
var spoken3 := ""            # Third spoken size, only for a box.
var chamfer_type := 0        # A number of CHAMFERS
var loft_type := 0           # A number of LOFTS
var op := "new"              # Add, cut or new solid.
var head := 0                # Type of hole.
var wall_side := "both"      # The side of the line for the thickness of a wall
var _wall: Array[PackedVector2Array] = []   # The outline of the wall, from the core
var sources: Array[int] = []  # Features to copy with a mirror or a pattern. Empty: the full solid.
var _chosen := false          # The user already selected what the next pattern copies.
var handle := PullHandle.new()   # The arrow on a finished feature.
var handle2 := PullHandle.new()  # The arrow for its second direction.
var _pull_from: Variant = null
var _to_face := false        # The user holds A in a pad or a pocket: the shape stops at the face below the pointer.
var places := HolePlaces.new()  # The positions of "Hole" on a face
var datums := DatumView.new()  # Construction planes, axes and points
var datum := DatumTool.new()
var filling := FillTool.new()  # The last step of "Fill with pattern"
var pipe := PipeTool.new()    # The points of a pipe
var copies := CopiesTool.new()   # The copies of a pattern that the user leaves out
var own := {"pipe": pipe, "edit_points": pipe, "fill_pattern": filling, "bolt": BoltTool.new(), "wrap": WrapTool.new(), "printed_hinge": HingeTool.new(), "grid_box": GridBoxTool.new(), "same_hole": SameHole.new(), "screw_post": PostTool.new(), "screws": ScrewTool.new(), "leave_out": copies, "measure_part": MeasureTool.new(), "datum_plane": datum, "datum_axis": datum, "datum_point": datum, "edit_refs": datum}   # Tool -> its object (solid_tool.gd)
var _used := {}
var _later := {}              # Features after the marker of the history. They have no effect.
var pins := Pins.new()
var display := PartDisplay.new()
var pick := PartPick.new()
var preview := PartDraw.new()
var area_pick := PartAreas.new()
var placing := PlaceTool.new()
var sizes := PartMeasure.new()
var commands := PartCommands.new()
var asking := PartSizes.new()
var saying := SolidSizes.new()
var offers := PartOffers.new()
var texts := PartPrompt.new()
var steps := PartSteps.new()

func setup() -> void:
	for o: SolidTool in own.values():
		o.part = self
	pins.setup(ui)
	datums.ui = ui
	datums.part = self
	display.ui = ui
	display.part = self
	pick.ui = ui
	pick.part = self
	preview.ui = ui
	places.part = self
	preview.part = self
	area_pick.ui = ui
	area_pick.part = self
	placing.ui = ui
	placing.part = self
	sizes.ui = ui
	sizes.part = self
	commands.ui = ui
	commands.part = self
	asking.ui = ui
	asking.part = self
	saying.ui = ui
	saying.part = self
	offers.ui = ui
	offers.part = self
	texts.ui = ui
	texts.part = self
	steps.ui = ui
	steps.part = self
	handle.ui = ui
	handle2.ui = ui
	handle2.side = 2
	for a: Array in [[preview._face_mesh, 3], [preview._over, 4]]:
		var m := MeshInstance3D.new()
		m.mesh = a[0]
		m.material_override = U.flat_material(true, a[1])
		ui.model.add_child(m)
		if a[0] == preview._face_mesh:
			preview._face_node = m
			display._face_mat = m.material_override
	preview._ghost.material_override = U.flat_material(true, 3)
	preview._ghost.material_override.albedo_color = U.C_ACCENT
	preview._ghost.visible = false
	ui.model.add_child(preview._ghost)
	ui.model.add_child(display._edges)
	ui.model.add_child(display._whole_edges)
	display._edge_mat = StandardMaterial3D.new()
	display._edge_mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	display._edge_mat.albedo_color = EDGE_COLOR
	display._edges.material_override = display._edge_mat
	display._whole_edges.material_override = display._edge_mat

# --- Model display ---

## changed: the solids that are different, or null if this is not known.
func load_bodies(ids: Array, changed: Variant = null) -> void:
	var keep := {}
	for b: Variant in ids:
		var id := int(b)
		keep[id] = true
		if _points_to(id) and changed is Array and changed.has(id):
			cancel()   # The point, the face or the edge that the user selected is possibly different.
		if not bodies.has(id):
			var n := MeshInstance3D.new()
			ui.model.add_child(n)
			bodies[id] = {"node": n}
			display._paint(id)
		elif changed is Array and not changed.has(id):
			continue
		var d: Dictionary = bodies[id]
		var m: ArrayMesh = ui.cad.body_mesh(id)
		d["mesh"] = m
		d["node"].mesh = m
		d["full"] = m != null and m.get_surface_count() > 0
		d["solid"] = d["full"] and not is_hidden(id)   # The core finds the triangle below the pointer (pick_ray).
		d.erase("flat")
		d.erase("edges_of")
		d.erase("corners")
		d.erase("made")
	for id: int in bodies.keys():
		if not keep.has(id):
			bodies[id]["node"].queue_free()
			bodies.erase(id)
	if ["body", "axis_body", "plane_body"].any(func(k: String) -> bool: return _points_to(int(data.get(k, 0))) and not bodies.has(int(data[k]))):
		cancel()
	pick._flat = {}
	pick._spots = {}
	places.refresh()
	pick._axes = {}
	pick._pipes = {}
	preview._face_key = ""
	# Face numbers can change, but not in a solid that is the same.
	sel = sel.filter(func(s: Dictionary) -> bool: return s["kind"] in ["sketch", "datum"] or (changed is Array and not changed.has(int(s.get("body", 0))) and bodies.has(int(s.get("body", 0)))))
	if tool == "areas":   # The sketch did not change.
		pass
	elif changing():   # The numbers are for the solid before the feature. Only the lines are new.
		for s in picks:
			s.erase("line")
	elif want() != "sketches?":   # The sections of a loft are sketches, not solids.
		picks.clear()
	pick._deep = {}
	handle.refresh()
	handle2.refresh()
	display._edges_of = [0]   # Always make the edges again.
	display._join_edges()


## True if the command in work uses a point, a face or an edge of this solid.
func _points_to(id: int) -> bool:
	return id != 0 and (((data.has("spot") or data.has("from") or want() == "other") and int(data["body"]) == id) or int(data.get("axis_body", 0)) == id or int(data.get("plane_body", 0)) == id)

## The name, the color, "hidden" and the print side of a solid. {}: nothing is set.
func look(id: int) -> Dictionary:
	return display.look(id)

func is_hidden(id: int) -> bool:
	return display.is_hidden(id)

## The name of a solid. Without a name, it is the name of its first feature.
func solid_name(id: int) -> String:
	return display.solid_name(id)

func color_of(id: int) -> Color:
	return display.color_of(id)

func hidden_solids() -> int:
	return display.hidden_solids()


## The section view gives its materials: {color: material} for the solids. null: the normal materials.
func use_materials(solid: Variant, edge: Material, face: Material, whole := {}) -> void:
	display.use_materials(solid, edge, face, whole)

func edge_material() -> Material:
	return display.edge_material()

func is_solid(n: Node) -> bool:
	return display.is_solid(n)

func is_edges(n: Node) -> bool:
	return display.is_edges(n)

func load_state(st: Dictionary) -> void:
	handle.refresh()
	handle2.refresh()
	for id: int in bodies:
		display._paint(id)
		bodies[id]["solid"] = bodies[id].get("full", false) and not is_hidden(id)
	display._join_edges()
	if not bodies.is_empty():   # The user cannot see an element of a hidden solid.
		sel = sel.filter(func(s: Dictionary) -> bool: return not is_hidden(int(s.get("body", 0))))
		if data.has("from") and is_hidden(int(data["body"])):
			cancel()
	_used.clear()
	for f: Dictionary in st.get("features", []):
		for s: int in sections(f):
			_used[s] = true
		for k: String in ["sketch", "path"]:
			if int(f.get(k, 0)) != 0 and f.get("type", "") != "sketch":
				_used[int(f[k])] = true
	var all: Dictionary = st.get("sketches", {})
	for k: Variant in all:
		var id := int(str(k))
		if not sketches.has(id):
			var v := SketchView.new()
			ui.model.add_child(v)
			sketches[id] = v
		# The core gives the same Dictionary again if the sketch did not change. Then no comparison is necessary.
		if not is_same(sketches[id].data, all[k]) and sketches[id].data != all[k]:
			sketches[id].load_sketch(all[k])
			sketches[id].set_meta("w", 0.0)
	for id: int in sketches.keys():
		if id != SPOT and not all.has(str(id)) and not all.has(id):
			sketches[id].queue_free()
			sketches.erase(id)
	sel = sel.filter(func(s: Dictionary) -> bool: return s["kind"] != "sketch" or sketches.has(s["id"]))
	sel = sel.filter(func(s: Dictionary) -> bool: return s["kind"] != "datum" or not datums.item(s["id"]).is_empty())
	picks = picks.filter(func(s: Dictionary) -> bool: return s["kind"] != "sketch" or sketches.has(s["id"]))   # "Undo" during a loft
	_later.clear()
	var mark := int(st.get("marker", 0))
	var after := false
	for f: Dictionary in st.get("features", []):
		if after:
			_later[int(f["id"])] = true
		after = after or int(f["id"]) == mark
	sel = sel.filter(func(s: Dictionary) -> bool: return s["kind"] != "sketch" or not _later.has(s["id"]))
	if data.has("sketch") and (not sketches.has(int(data["sketch"])) or _later.has(int(data["sketch"]))):
		cancel()
	if (tool == "areas" and not (sketches.has(int(data["sketch"])) and is_same(data["seen"], sketches[int(data["sketch"])].data))) \
			or (not _shapes.is_empty() and not (sketches.has(_shapes["sketch"]) and is_same(_shapes["seen"], sketches[_shapes["sketch"]].data))):
		cancel()   # The sketch changed, and thus its areas too.
	if want() in ["place?", "pin", "copies"] and ui._feature(int(data["feature"])).is_empty():   # Undo removed it.
		cancel()
	if changing() and int(st.get("show_before", 0)) != int(data["feature"]):   # Undo or a new part stopped the change.
		cancel()

## active: the open sketch, 0 for the part, or -1 to hide the full part.
func show_mode(active: int) -> void:
	display.show_mode(active)

func bounds() -> AABB:
	return display.bounds()

# --- Commands ---

func want() -> String:
	if data.has("guide"):   # The user pushed A for more planes.
		return "face2" if data["guide"] == 2 else "guide"
	return "" if tool == "select" or step >= STEPS[tool].size() else STEPS[tool][step]

func action(t: String) -> void:
	ui.section.moving = false
	var sketch := _sketch_now()
	if tool == "areas" and not data.has("feature") and t in AREA_TOOLS:   # The tool uses the areas that the user selected.
		area_pick._choose(sketch, area_pick._points_of(picks))
	if changing():
		cancel()
	match t:
		"areas":
			if tool in AREA_TOOLS and data.has("sketch") and can(t):
				area_pick._open_areas(int(data["sketch"]), data.get("areas", []), 0, tool)
			elif selected_feature() != 0 and can(t):
				change_areas(selected_feature())
			elif sketch != 0 and tool == "select" and can(t):
				area_pick._open_areas(sketch, _shapes.get("areas", []))
			elif tool != "areas":
				ui.toast("Select a sketch with two or more shapes first.", true)
			return
		"wall" when tool in ["pad", "pocket"] and want() == "pull":   # The tool continues with a wall and not with a full shape.
			asking._ask_wall()
			return
		"to_next":
			asking.to_next()
			return
		"taper":
			asking._ask_taper()
			return
		"edit_edges", "edit_faces", "edit_sections", "edit_path", "edit_points", "edit_refs":
			if can(t):
				change_elements(selected_feature())
			else:
				ui.toast("Select a construction object first." if t == "edit_refs" else "Select a face of a loft first." if t == "edit_sections" else "Select a face of a pipe first." if t == "edit_points" else "Select a face of a sweep or a path pattern first." if t == "edit_path" else "Select a face of a fillet, a chamfer, a shell, a draft or a thread first.", true)
			return
		"edit_body":
			if can(t):
				change_elements(selected_feature(), t)
			else:
				ui.toast("Select a face of a feature that adds to a solid or cuts it first.", true)
			return
		"pins":
			_start_pins()
			return
		"leave_out":
			copies.open(target())
			return
		"second_row":
			copies.add_row(target())
			return
		"select":
			cancel()
			return
		"edit_sketch":
			var id := _target_sketch()
			if id != 0:
				open_sketch(id)
			return
		"edit_feature":
			if target() != 0:
				ui._shown = target()
				ui._show_table("feature")
			return
		"smooth_edges", "same_edges", "all_edges":
			_more_edges(t)
			return
		"hide_feature":
			if selected_feature() != 0:
				ui._on_table("hide:%d" % selected_feature())
				if ui._feature(selected_feature()).get("type") == "datum":
					ui.toast("The construction object is hidden. To show it again, open the history.")
					sel.clear()
					return
				ui.toast("The feature is hidden. To show it again, open the history.")
			return
		"delete":
			if _selected_sketch() != 0:
				ui._on_table("kill:%d" % _selected_sketch())   # If a feature uses it, a second push deletes the two.
			elif selected_feature() != 0:
				ui._on_table("kill:%d" % selected_feature())
			else:
				ui.toast("Select a sketch or a face of the feature first.", true)
			return
		"hide_solid", "only_solid", "show_solids", "print_side", "supports", "support_limit", "datum_solid":
			_solid_action(t)
			return
		"show_datums":
			datums.shown = not datums.shown
			sel.assign(sel.filter(func(s: Dictionary) -> bool: return s["kind"] != "datum"))
			ui.toast("The construction objects are visible." if datums.shown else "The construction objects are hidden. The part does not change.")
			return
		"copy_feature":
			var l := _copied()
			if l.is_empty():
				ui.toast("Select a face of a feature that adds or cuts material first.", true)
				return
			ui.message("Copy: %s" % _names(l), "Select how to copy %s." % ("the feature" if l.size() == 1 else "the features"),
				COPIES.map(func(c: String) -> Array: return [Actions.label(c), copy.bind(c, l)]))
			return
	if t == "model_plane":
		_on_shape()
		return
	if t in COPIES and not _chosen:
		var l := _copied()
		if not l.is_empty() and _more_than(l):
			var full := {"body": int(sel[-1]["body"])}
			ui.message(Actions.label(t), "What do you want to copy? The selected %s: %s." % ["feature is" if l.size() == 1 else "features are", _names(l)],
				[["This feature" if l.size() == 1 else "These features", copy.bind(t, l), Color("20734a")],
				["Full solid", func() -> void:
					ui.table.visible = false
					sources.clear()
					_begin(t, full)], ["Cancel", func() -> void: ui.table.visible = false]])
			return
	if not _chosen:
		sources.clear()
	_begin(t)

## A new sketch on a plane from the model. It uses the selected elements.
func _on_shape() -> void:
	var l := sel.filter(func(s: Dictionary) -> bool: return s["kind"] in ["face", "edge"])
	sel.clear()
	_begin("new_sketch", {"guide": 1})
	for s: Dictionary in l:
		if want() in ["guide", "face2"] and (want() == "guide" or s["kind"] == "face"):
			_take(s)

func selected_solids() -> Array[int]:
	var out: Array[int] = []
	for s: Dictionary in sel:
		if int(s.get("body", 0)) != 0 and not int(s["body"]) in out:
			out.append(int(s["body"]))
	return out

## The direction of the selected flat face, or null
func flat_normal() -> Variant:
	if sel.size() != 1 or sel[0].get("kind") != "face":
		return null
	var r: Dictionary = ui.cad.exec({"cmd": "face_info", "body": sel[0]["body"], "face": sel[0]["n"]})
	return U.v3(r["normal"]) if r.get("ok", false) and r["planar"] else null

## True if each selected face is the print side of its solid.
func is_print_side() -> bool:
	return can("print_side") and sel.all(func(s: Dictionary) -> bool: return int(look(int(s["body"])).get("print_face", 0)) == int(s["n"]))

func _solid_action(t: String) -> void:
	var l := selected_solids()
	if t == "show_solids":
		ui.exec({"cmd": "solid.show"})
		ui.toast("All solids are visible.")
	elif t == "print_side":
		if not can(t):
			ui.toast("Select one flat face of each solid first. These faces go on the printer.", true)
			return
		var off := is_print_side()
		var faces := sel.duplicate()
		var done := true
		if faces.size() > 1:
			ui.exec({"cmd": "group.begin", "name": "Print side"}, true)
		for s: Dictionary in faces:
			done = ui.exec({"cmd": "solid.set", "body": int(s["body"]), "print_face": 0 if off else int(s["n"])}).get("ok", false) and done
		if faces.size() > 1:
			ui.exec({"cmd": "group.end"}, true)
		if done:
			ui.toast("The print side of %s is removed." % ", ".join(faces.map(func(s: Dictionary) -> String: return solid_name(int(s["body"])))) if off else "Print side of %d solids: STL, 3MF and OBJ files have these faces at the bottom. The model does not move." % faces.size() if faces.size() > 1 else "Print side: STL, 3MF and OBJ files have this face at the bottom. The model does not move.")
	elif t == "supports":
		if not ui.supports.on and ui.supports.solids().is_empty() and can("print_side"):
			_solid_action("print_side")
		ui.supports.on = not ui.supports.on
		ui.toast("Orange faces need support on a 3D printer. Look at the part from below." if ui.supports.on else "The support faces have their normal color.")
	elif t == "support_limit":
		ui.ask("A face needs support below this angle", U.num(ui.supports.limit), func(e: String) -> void:
			var v: Dictionary = ui.cad.exec({"cmd": "eval", "expr": e})
			if not v.get("ok", false) or float(v["value"]) <= 0.0 or float(v["value"]) > 90.0:
				ui.toast("Type an angle from 1 to 90 degrees.", true)
				return
			ui.supports.limit = float(v["value"])
			ui.supports.on = true, "\u00b0")
	elif l.is_empty():
		ui.toast("Select a face of the solid first.", true)
	elif t == "datum_solid":
		var on: bool = not l.all(func(id: int) -> bool: return look(id).get("frame", false))
		ui.exec({"cmd": "group.begin", "name": "Construction solid"}, true)
		for id in l:
			ui.exec({"cmd": "solid.set", "body": id, "frame": on})
		ui.exec({"cmd": "group.end"}, true)
		sel.clear()
		_no_arrows()
		ui.toast("%s: construction solid. Build on it. The files for the printer do not have it." % ", ".join(l.map(solid_name)) if on else "%s: usual solid again." % ", ".join(l.map(solid_name)))
	elif t == "only_solid":
		if ui.exec({"cmd": "solid.show", "body": l[-1]}).get("ok", false):
			ui.toast("Only %s is visible. To see all solids, use \"Show all solids\"." % solid_name(l[-1]))
	else:
		hide_solids(l)

func hide_solids(l: Array[int]) -> void:
	display.hide_solids(l)

## Starts a mirror or a pattern of these features.
func copy(t: String, l: Array[int]) -> void:
	ui.table.visible = false
	sources = CopySources.full(ui, l)
	_chosen = true
	ui.action(t)
	_chosen = false

## The features of the selected faces that a pattern can copy.
func _copied() -> Array[int]:
	var out: Array[int] = []
	if tool != "select":
		return out
	for s: Dictionary in sel:
		var id := _made(s) if s["kind"] == "face" else 0
		if id != 0 and not id in out and can_copy(ui._feature(id)):
			out.append(id)
	return CopySources.full(ui, out)

static func can_copy(f: Dictionary) -> bool:
	return CopySources.can(f)

## The feature that made a face or an edge, or 0.
func _made(s: Dictionary) -> int:
	if not s.has("feature"):
		s["feature"] = int(ui.cad.exec({"cmd": s["kind"] + "_info", "body": s["body"], s["kind"]: s["n"]}).get("feature", 0))
	return s["feature"]

func _names(l: Array[int]) -> String:
	return ", ".join(l.map(func(id: int) -> String: return str(ui._feature(id).get("name", ""))))

## True if the part has other features. Without them, the features are the same as the full solid.
func _more_than(l: Array[int]) -> bool:
	return ui.state.get("features", []).any(func(f: Dictionary) -> bool: return f.get("type") != "sketch" and not int(f["id"]) in l)

## Pins for a divided solid. New pins get automatic places, so that the user sees a result immediately.
func _start_pins(feature := 0) -> void:
	var split := 0 if feature != 0 else pins.split_of(selected_solids(), _pulled)
	if feature == 0 and split == 0:
		ui.toast("Use \"Split solid\" with a plane or a flat face first, and keep the two sides.", true)
		return
	var id := feature if feature != 0 else pins.feature_of(split)
	if id == 0:
		var r: Dictionary = ui.exec({"cmd": "feature.add", "type": "pins", "split": split, "places": "auto"}.merged(Pins.START))
		if not r.get("ok", false):
			return
		id = int(r["feature"])
	cancel()
	sel.clear()
	_no_arrows()
	tool = "pins"
	step = 0
	data = {"feature": id}
	ui.table.visible = false
	ui._toast_t = 0.0   # The instruction must be visible.
	ui.tick(0.6)

## start: values that are known before the first step.
func _begin(t: String, start := {}) -> void:
	steps._begin(t, start)

func can(t: String) -> bool:
	return offers.can(t)

func suggestions() -> Array[String]:
	return offers.suggestions()


## The feature that made the selected face or edge, or 0.
func selected_feature() -> int:
	if tool != "select" or sel.size() != 1 or sel[0]["kind"] == "sketch":
		return 0
	facts()   # This also reads the feature.
	return int(sel[0].get("feature", 0))

## No tool operates, and nothing is selected.
func is_free() -> bool:
	return tool == "select" and sel.is_empty()

## The last feature that the model shows, or 0.
func last_feature() -> int:
	if is_same(ui.state, _last_of):   # Many functions ask for it in each frame. The core gives the same state until a change.
		return _last
	var out := 0
	for f: Dictionary in ui.state.get("features", []):
		if not f.get("suppressed", false):
			out = int(f["id"])
		if int(f["id"]) == int(ui.state.get("marker", 0)):
			break
	_last_of = ui.state
	_last = out
	return out

## The feature for "Edit sizes": the feature of the selection. Without a selection, the last feature.
func target() -> int:
	var id := last_feature() if is_free() else selected_feature()
	return id if ui._feature(id).get("type", "sketch") != "sketch" else 0

func _target_sketch() -> int:
	if _selected_sketch() != 0:
		return _selected_sketch()
	var id := last_feature() if is_free() else selected_feature()
	return _sketch_of(id) if id != 0 else 0

## The sketch that has no plane now, for example because its face is gone. 0: there is none. id: examine only this sketch.
func _lost_sketch(id: int = 0) -> int:
	for f: Dictionary in ui.state.get("features", []):
		var e := str(f.get("error", ""))
		if f.get("type") == "sketch" and e != "" and (id == 0 or int(f["id"]) == id) and sketches.has(int(f["id"])) and not _later.has(int(f["id"])) \
				and ("sketch" in e.to_lower() and "is lost" in e or "is not flat" in e or "is hidden" in e):
			return int(f["id"])
	return 0

## Opens a sketch. For a copy that follows a different sketch, it opens that sketch.
func open_sketch(id: int) -> void:
	var from := id
	while int(ui._feature(from).get("follows", 0)) != 0:
		from = int(ui._feature(from)["follows"])
	if ui.exec({"cmd": "sketch.open", "sketch": from}).get("ok", false) and from != id:
		ui.toast("%s follows %s. Thus %s is open now." % [ui._feature(id).get("name", ""), ui._feature(from).get("name", ""), ui._feature(from).get("name", "")])

## Shows the distance, the angle and the turn of a sketch on its new plane.
func _show_plane(id: int, text: String) -> void:
	select_sketch(id)
	ui._shown = id
	ui._show_table("feature")
	ui.toast(text)
	ui.tick(0.6)

## The sketch for the next tool: the selected one, or the one with the selected shapes.
func _sketch_now() -> int:
	return int(data["sketch"]) if tool == "areas" and not data.has("feature") else _selected_sketch()

func _selected_sketch() -> int:
	return sel[0]["id"] if not sel.is_empty() and sel[0]["kind"] == "sketch" else 0

## True while the user changes the edges or the faces of a finished feature.
func changing() -> bool:
	return tool in ["edit_edges", "edit_faces", "edit_body", "edit_corner", "edit_plane", "edit_axis", "edit_sections", "edit_path", "edit_points", "edit_refs"] or (tool in ["areas", "change_plane"] and data.has("feature"))

## True if this finished feature can use only some shapes of its sketch.
func can_areas(id: int) -> bool:
	return area_pick.can_areas(id)


## Changes the areas that a finished feature uses. The model shows the solid before the feature.
func change_areas(id: int) -> void:
	area_pick.change_areas(id)


## Shows the solid before the feature, with its edges or faces selected. The user adds or removes some, and pushes A.
func change_elements(id: int, t: String = EDITS.get(ui._feature(id).get("type"), "")) -> void:
	if t == "":
		return
	cancel()
	if t == "edit_points" and not pipe.open(ui._feature(id)):
		return
	var r: Dictionary = ui.exec({"cmd": "feature.show_before", "feature": id})
	if not r.get("ok", false):
		return
	sel.clear()
	_no_arrows()
	tool = t
	step = 0
	data = {"feature": id, "body": int(r.get("body", 0))}
	if t == "edit_path":   # The first sketch of the sweep cannot be the path.
		data["sketch"] = int(ui._feature(id).get("sketch", 0))
		data["body"] = int(r.get("path_body", 0))
	if t in ["edit_body", "edit_corner", "edit_plane", "edit_axis", "edit_points", "edit_refs"]:
		return
	if t == "edit_sections":
		for s: int in sections(ui._feature(id)):
			if sketches.has(s):
				picks.append({"kind": "sketch", "id": s})
		return
	var edges := t in ["edit_edges", "edit_path"]
	for n: Variant in r.get("path_edges" if t == "edit_path" else "edges" if edges else "faces", []):
		picks.append({"kind": "edge" if edges else "face", "body": data["body"], "n": int(n), "p": Vector3.ZERO})
	if int(r.get("lost", 0)) > 0:
		ui.toast("%d of the %s are not in the model now. Select new ones." % [int(r["lost"]), "edges" if edges else "faces"], true)

## The user selects a different point for the first shape of a finished pattern.
func change_base(id: int) -> void:
	cancel()
	var f: Dictionary = ui._feature(id)
	if not sketches.has(int(f.get("sketch", 0))) or bodies.is_empty():
		return
	sel.clear()
	_no_arrows()
	sources = CopySources.of(f)
	tool = "points3d"
	step = 1
	op = f.get("op", "add")
	data = {"sketch": int(f["sketch"]), "edit": id}
	_mark = _sources_centre()

func select_sketch(id: int) -> void:
	sel = [{"kind": "sketch", "id": id}]

func cancel() -> void:
	var stop: bool = changing() and int(ui.state.get("show_before", 0)) != 0
	_shapes = {}
	sources.clear()
	spoken = ""
	spoken2 = ""
	spoken3 = ""
	saying.said.clear()
	tool = "select"
	step = 0
	data = {}
	picks.clear()
	_screw = {}
	pipe.clear()
	places.clear()
	_pulled = 0
	if sketches.has(SPOT):
		sketches[SPOT].queue_free()
		sketches.erase(SPOT)
	if ui.table.visible and ui._table_kind == "screws":
		ui.table.visible = false
	if stop:
		ui.exec({"cmd": "feature.show_before", "feature": 0}, true)

## A command during a pull of an arrow is a different undo step.
func drop() -> void:
	handle.stop(false)
	handle2.stop(false)

## B during a pull of an arrow: the size goes back. Gives false if there is no pull.
func stop_pull() -> bool:
	var pulls := handle.held or handle2.held
	handle.stop(true)
	handle2.stop(true)
	if want() == "way" and pipe.held >= 0:
		return pipe.back()
	return pulls

## True if the tool follows the hand without the trigger
func follows() -> bool:
	return want() == "pull"

func back() -> bool:
	if ui.section.moving:
		ui.section.stop()
		return true
	if want() == "place?":   # B removes the full movement.
		var id := int(data["feature"])
		cancel()
		for i in 60:
			if ui._feature(id).is_empty() or not ui.exec({"cmd": "undo"}, true).get("ok", false):
				break
		return true
	if want() == "way" and pipe.back():
		return true
	if tool != "select":
		cancel()
		return true
	var moved: Dictionary = ui._feature(_pulled) if _pulled != 0 else {}
	if str(moved.get("error", "")) != "" or (moved.get("type") == "move_faces" and str(moved.get("distance", "")) == "0"):   # The user does not want the movement.
		_pulled = 0
		_no_arrows()
		ui.exec({"cmd": "undo"})
		return true
	_pulled = 0
	if not sel.is_empty() or handle.valid:
		_shapes = {}
		sel.clear()
		_no_arrows()
		return true
	return false

## Push A or the thumbstick: complete a list of elements, or type the length.
func next() -> void:
	steps.next()

## The function that opens the number pad for the number that the user can change now. It is not valid if there is no number.
func number_field() -> Callable:
	if want() in ["pull", "fill"]:
		return next
	if tool == "select" and (handle.valid or handle2.hover):
		return (handle2 if handle2.hover or not handle.valid else handle).type_value
	return Callable()


## The names of the sizes that the user can say for the tool in progress. See solid_sizes.gd.
func size_names() -> Array:
	return saying.names()

## True if the open number pad asks for a size of the tool.
func size_pad() -> bool:
	return saying.pad()

func size_hint() -> String:
	return saying.hint()

## Uses spoken sizes for the tool in progress: a list of {name, expr}. Gives false if the tool cannot use them.
func use_sizes(list: Array) -> bool:
	return saying.use(list)


func _take(h: Dictionary) -> void:
	steps._take(h)


## The sketches of a loft, in sequence. Other features have none.
static func sections(f: Dictionary) -> Array:
	return f.get("sketches", [f["sketch"], f["sketch2"]] if f.has("sketch2") else []).map(func(i: Variant) -> int: return int(i))

## True for a sketch with only one point. A loft can start or end there.
func _is_tip(id: int) -> bool:
	var v: SketchView = sketches[id]
	var l := v.types.keys().filter(func(g: int) -> bool: return not v.guides.has(g))
	return l.size() == 1 and v.types[l[0]] == "point"


func _advance() -> void:
	steps._advance()


func _no_arrows() -> void:
	handle.clear()
	handle2.clear()

## The user selected a screw in the table. The core then sets the diameters. {}: type the diameter.
func use_screw(size: Dictionary, fit: String) -> void:
	asking.use_screw(size, fit)


func _finish() -> void:
	commands._finish()


## A new solid is ready. If a change of the position is not possible, the last correct position comes back.
func result(errors: Dictionary) -> void:
	handle.result(errors)
	handle2.result(errors)
	if want() != "place?":
		return
	var id := int(data["feature"])
	if not errors.has(id) and not errors.has(str(id)):
		data["good"] = data["pairs"]
	elif not ui.keypad.visible:   # The number pad has its own Undo.
		data["pairs"] = data["good"]
		ui.exec({"cmd": "undo"}, true)


## The operations that the thumbstick can select for this tool.
func _ops() -> Array:
	return KEEP.keys() if tool == "split" else LIDS.keys() if tool == "lid" else LINK_NAME.keys() if tool == "copy_sketch" else OPS if tool in SHAPES else COPY_NAME.keys() if tool in COPIES else []


func prompt() -> String:
	return texts.prompt()

# --- Each frame ---

func update(main: Variant, can_point: bool) -> void:
	var inv: Transform3D = ui.model.global_transform.affine_inverse()
	var o: Vector3 = inv * main.aim.origin
	var d: Vector3 = (inv.basis * -main.aim.basis.z).normalized()
	var eye: Vector3 = inv * ui.eye()
	var was := want()
	pick._hit = {}
	if ui.section.moving:
		ui.section.follow()
		if main.step.x != 0:
			ui.toast("%s." % ui.section.next(main.step.x))
			ui.tick(0.3)
		if main.step.y != 0 and ui.section.is_box():
			ui.section.resize(main.step.y)
			ui.tick(0.2)
		if can_point and main.trigger_down:
			ui.section.moving = false
			ui.tick(0.5)
		hover = null
		preview._draw(o, d, eye)
		return
	var before := _to_face
	_to_face = can_point and main.low and want() == "pull" and tool in ["pad", "pocket", "wall"]
	if before and not _to_face:
		_pull_from = null   # The pull continues from the length of the last face.
	if was == "pin":   # After a change of the solids
		pins.read(int(data["feature"]), bodies.values().map(func(b: Dictionary) -> Variant: return b.get("mesh")))
	hover = pick._find(o, d) if can_point else null
	if can_point and tool in HOLES and want() == "points" and (hover == null or hover["kind"] == "spot"):
		places.turn(main.step.x, main.step.y)
	elif can_point:
		pick._go_behind(o, d, main.step.x)
	reach = 0.3 if hover == null else 0.6
	if hover != null and pick._hit.has("t"):
		reach = pick._hit["t"] * ui.view.mm()
	elif hover != null and hover.has("p"):
		reach = (hover["p"] as Vector3).distance_to(o) * ui.view.mm()
	_select_handle()
	var arrow := handle2 if handle2.held else handle
	var pulls := arrow.update(o, d, eye, main, can_point)
	if not pulls and arrow == handle:
		arrow = handle2
		pulls = arrow.update(o, d, eye, main, can_point)
	if pulls:
		hover = null
		reach = arrow.label_at().distance_to(o) * ui.view.mm()
	var ops := _ops()
	if can_point and not ops.is_empty() and main.step.y != 0 and (tool == "copy_sketch" or not bodies.is_empty()):
		op = ops[posmod(ops.find(op) - main.step.y, ops.size())]
		ui.toast(texts._op_names()[op])
		ui.tick(0.3)
	if own.has(tool) and own[tool].control(main, o, d, can_point, pulls):
		pass
	elif can_point:
		if want() == "pull":
			if _to_face:
				_pull_to_face(main)
			else:
				_pull(o, d, main)
		elif main.trigger_down and not pulls:
			_click()
		elif main.click_down and tool == "select" and (handle.valid or handle2.hover):
			(handle2 if handle2.hover or not handle.valid else handle).type_value()
		if tool == "loft" and main.step.x != 0:
			loft_type = posmod(loft_type + main.step.x, LOFTS.size())
			ui.toast(LOFTS[loft_type])
			ui.tick(0.3)
		if want() == "place?" and not main.low_down:
			placing._adjust(main)
		elif tool != "select" and ((main.low_down and not _to_face) or main.click_down):
			next()
	if want() != was:   # The element below the pointer was for the last step.
		hover = null
	preview._draw(o, d, eye)

## The element below the pointer, in the world. Gives null if there is no element.
func pointed(main: Variant) -> Variant:
	return pick.pointed(main)

## The arrow is on the feature of the selected face or edge, or on the feature that the table shows.
## When the solid changes, the selection becomes empty, but the arrow stays.
func _select_handle() -> void:
	var id := handle.feature
	var face: Array = handle.face
	if tool != "select":
		id = 0
		face = []
	elif ui.table.visible and ui._table_kind == "feature":
		id = ui._shown
		face = []
	elif sel.is_empty() and _pulled != 0:
		id = _pulled if not ui._feature(_pulled).is_empty() else 0
		face = []
	elif not sel.is_empty():
		_pulled = 0
		facts()   # This also reads the feature.
		id = int(sel[0].get("feature", 0)) if sel.size() == 1 else 0
		face = [sel[0]["body"], sel[0]["n"]] if id != 0 and sel[0]["kind"] == "face" else []
	handle.show_feature(id, face)
	handle2.show_feature(id if id != 0 and handle.own and (ui._feature(id).get("type", "") in ["pad", "pocket"] or ui._feature(id).get("type", "") in ["fillet", "chamfer"] and ui._feature(id).has("radius2")) else 0)

func _click() -> void:
	if tool == "select":
		_shapes = {}
		if hover == null:
			sel.clear()
			_no_arrows()
			return
		ui.tick(0.4)
		if hover["kind"] == "sketch":
			var same: bool = _selected_sketch() == hover["id"]
			sel.clear()
			if not same:
				sel.append(hover)
			return
		_flip(sel, hover)
		return
	if hover == null:
		return
	if want() == "place?":
		placing._next_pair(hover)
	elif want() == "pin":
		pins.flip(int(data["feature"]), hover)
	elif want() == "area?":
		_flip(picks, area_pick._area(int(data["sketch"]), hover["n"]))
		ui.tick(0.4)
	elif want() == "sketches?":
		if not _is_tip(hover["id"]) and not (sketches[hover["id"]] as SketchView).closed:
			ui.toast("This sketch has no closed shape. Select a closed sketch, or a sketch with only one point.", true)
			return
		_flip(picks, hover)
		ui.tick(0.4)
	elif want() == "path" and hover["kind"] == "edge":
		if not picks.is_empty() and picks[0]["body"] != hover["body"]:
			ui.toast("Select edges of the same solid.", true)
			return
		_add_path(hover["body"], [hover["n"]], true)
		ui.tick(0.4)
	elif want().ends_with("?"):
		if changing() and hover["body"] != data["body"]:
			ui.toast("Select elements of the same solid.", true)
			return
		if want() == "edge?" and hover["kind"] == "face":
			_add_edges(hover["body"], {"face": hover["n"]}, true)
		else:
			_flip(picks, hover)
		ui.tick(0.4)
	else:
		_take(hover)

## Adds edges to the path, with the edges that continue smoothly.
func _add_path(body: int, edges: Array, flip := false) -> void:
	_add_edges(body, {"edges": edges}, flip, picks)

func _new_path(path: Dictionary) -> void:
	# The state gets show_before = 0 after a correct change. Then load_state() stops this tool.
	if ui.exec({"cmd": "feature.edit", "feature": data["feature"]}.merged(path)).get("ok", false):
		ui.toast("The feature uses the new path.")
		ui.tick(0.6)

## True if the user selects many elements, and A completes the list.
func listing() -> bool:
	return want().ends_with("?") or want() == "path" and not picks.is_empty()

func _edges_of_list() -> Array:
	return (picks if want() == "edge?" else sel).filter(func(s: Dictionary) -> bool: return s["kind"] == "edge")

## Adds a group of edges to the list: the edges of a face, the edges that continue smoothly, or all edges.
## flip: if the list already has all of them, this removes them.
func _add_edges(body: int, group: Dictionary, flip: bool = false, list: Array[Dictionary] = picks if want() == "edge?" else sel) -> void:
	var r: Dictionary = ui.exec({"cmd": "edge_group", "body": body}.merged(group))
	if not r.get("ok", false):
		return
	if not list.is_empty() and (list[0]["kind"] != "edge" or list[0]["body"] != body):
		list.clear()
	var have := list.map(func(s: Dictionary) -> int: return s["n"])
	var all: Array = r["edges"].map(func(n: Variant) -> int: return int(n))
	if all.is_empty():
		ui.toast("This face has no edges that the tool can use.", true)
	elif flip and all.all(func(n: int) -> bool: return have.has(n)):
		list.assign(list.filter(func(s: Dictionary) -> bool: return not all.has(s["n"])))
	else:
		for n: int in all:
			if not have.has(n):
				list.append({"kind": "edge", "body": body, "n": n, "p": Vector3.ZERO})

func _more_edges(t: String) -> void:
	var edges := _edges_of_list()
	var body := int(data.get("body", 0))
	if not edges.is_empty():
		body = edges[-1]["body"]
	elif body == 0 and bodies.size() == 1:
		body = bodies.keys()[0]
	if body == 0 or (t != "all_edges" and edges.is_empty()):
		ui.toast("Select one edge first.", true)
		return
	_add_edges(body, {} if t == "all_edges" else {"edges": edges.map(func(s: Dictionary) -> int: return s["n"]), "same": t == "same_edges"})
	ui.toast("%d edges selected." % _edges_of_list().size())
	ui.tick(0.5)

func _flip(list: Array[Dictionary], h: Dictionary) -> void:
	for i in list.size():
		if _same(list[i], h):
			list.remove_at(i)
			return
	if is_same(list, sel) and not list.is_empty() and list[0]["kind"] != "sketch":
		if _same_kind(list[-1], h):   # The first element can be of a different kind.
			if not _same_kind(list[0], h):
				list.remove_at(0)
		else:   # Keep one element for a measurement.
			list.assign([list[-1]])
	elif not list.is_empty() and not _same_kind(list[0], h):
		list.clear()
	list.append(h)

func _pull(o: Vector3, d: Vector3, main: Variant) -> void:
	var v: SketchView = sketches[int(data["sketch"])]
	var c := area_pick._centre(v)
	var n := v.transform.basis.z * _way()
	var t := U.ray_axis(o, d, v.transform * Vector3(c.x, c.y, 0), n)
	var s := U.grid_step(ui.view.mm()) * (0.1 if main.squeeze_held and not ui.off.squeeze_held else 0.5)
	if main.step.x != 0 and data.has("thin"):
		var was_side := wall_side
		wall_side = WALL_SIDES.keys()[posmod(WALL_SIDES.keys().find(wall_side) + main.step.x, 3)]
		if not asking._show_wall():
			wall_side = was_side
			asking._show_wall()
		ui.tick(0.3)
	elif main.step.x != 0:
		if data.has("second"):
			if tool == "pocket":
				data["through2"] = not data.get("through2", false)
		elif tool == "hole":
			side = THROUGH - side
		else:
			var all := [0, 1, TWO_LENGTHS, TO_NEXT, THROUGH] if tool == "pocket" else [0, 1, TWO_LENGTHS, TO_NEXT]
			side = all[posmod(all.find(side) + main.step.x, all.size())]
		ui.tick(0.3)
	if main.step.y != 0 and tool == "hole":
		head = posmod(head - main.step.y, HEADS.size() if not _screw.is_empty() else NUT)
		ui.tick(0.3)
	if _pull_from == null:   # The length starts at 10 mm and follows the movement of the ray.
		if ui.view.moving():
			return
		_pull_from = t - length
	var was := length
	length = clampf(snappedf(t - _pull_from, s), -5000.0, 5000.0)
	if length != was:
		ui.tick(0.08)
	if main.trigger_down:
		if absf(length) < 1e-6 and not side in [THROUGH, TO_NEXT] and not data.get("through2", false):
			ui.toast("The length must be more than 0.", true)
			return
		_pull_done(U.expr(length if data.has("second") else maxf(absf(length), 0.001)))

## The positive direction of the pull: 1 is the front of the sketch, and -1 is the back.
func _way() -> float:
	var n := -1.0 if tool in ["pocket", "hole"] else 1.0
	return n if not data.has("second") else -n if float(data["second"]) >= 0.0 else n

## The user accepted a length, or a face if e is "". With two lengths, the second one is next.
func _pull_done(e: String) -> void:
	if e != "":
		data["length2" if data.has("second") else "length"] = e
	if side != TWO_LENGTHS or data.has("second"):
		_advance()
		return
	data["second"] = length
	length = 10.0
	_pull_from = null
	ui.tick(0.5)

## The length follows the face below the pointer. The trigger accepts the face.
func _pull_to_face(main: Variant) -> void:
	if hover != null:
		length = hover["length"]
	if not main.trigger_down:
		return
	if hover == null:
		ui.toast("Point to a face or a construction plane that the shape can stop at.", true)
		return
	var k := "2" if data.has("second") else ""
	if hover["kind"] == "datum":
		data["to_datum" + k] = hover["id"]
	else:
		data["to_body" + k] = hover["body"]
		data["to_face" + k] = hover["n"]
		if hover.has("round") and length < 0.0 and k == "":   # The surface can be on the two sides of the sketch.
			data["reversed"] = true
	_pull_done("")


## If the user looks along the pull direction, the length is not visible. Turn the model.
func _turn_to_side() -> void:
	var v: SketchView = sketches[int(data["sketch"])]
	var c := area_pick._centre(v)
	var at := v.to_global(Vector3(c.x, c.y, 0))
	var to_eye: Vector3 = (ui.eye() - at).normalized()
	if absf(v.global_basis.z.normalized().dot(to_eye)) > 0.8:
		ui.view.turn_about(at, Quaternion(Vector3.UP, deg_to_rad(-40.0)))


static func _same(a: Dictionary, b: Dictionary) -> bool:
	return a["kind"] == b["kind"] and a.get("body") == b.get("body") and a.get("n") == b.get("n") and a.get("id") == b.get("id") and a.get("axis") == b.get("axis") and a.get("plane") == b.get("plane")


## Edge or corner of a solid below the pointer, for the sketch editor.
func edge_at(main: Variant) -> Variant:
	return pick.edge_at(main)

## Sizes of the selected element, or the measurement between two elements.
func facts() -> String:
	return sizes.facts()

## Name and value of the measurement, for a variable. Two elements that touch give the angle. Gives [] if there is no measurement.
func measured() -> Array:
	return sizes.measured()


## Two different elements can be in the selection for a measurement. The tools use only the last kind.
func _group() -> Array[Dictionary]:
	return sel.filter(func(s: Dictionary) -> bool: return _same_kind(s, sel[-1]))

static func _same_kind(a: Dictionary, b: Dictionary) -> bool:
	return a["kind"] == b["kind"] and a.get("body") == b.get("body")


## Uses the plane of this element for the tool. False if there is no such plane.
func _use_plane(h: Dictionary) -> bool:
	pick._ahead_key = ""
	var r := pick._plane_ahead(h)
	if not r.get("ok", false):
		ui.toast(str(r.get("error", "Select a different element.")), true)
		return false
	var c: Dictionary = r["fields"]
	if tool in SKETCH_PLANES:
		data.merge(c, true)
	else:   # A mirror or a split
		data["plane_body"] = c["body"]
		data["plane_face"] = c["face"]
		data["plane_face2"] = c["face2"]
		if c.has("body2"):
			data["plane_body2"] = c["body2"]
	data.erase("guide")
	data.erase("first")
	return true


## The middle of the shapes to copy.
func _sources_centre() -> Vector3:
	var box: Variant = null
	for id in sources:
		for f: Array in preview._faces_of(id):
			for p: Vector3 in ui.cad.face_triangles(f[0], f[1]):
				box = AABB(p, Vector3.ZERO) if box == null else (box as AABB).expand(p)
	if box == null:   # The full solid
		var id: int = data.get("body", bodies.keys()[-1])
		box = bodies[id]["mesh"].get_aabb()
	return (box as AABB).get_center()

func _nearest_place() -> int:
	var v: SketchView = sketches[int(data["sketch"])]
	var q := v.transform.affine_inverse() * _mark
	var l := v.hole_places()
	return l.keys().reduce(func(a: int, b: int) -> int: return a if l[a].distance_to(Vector2(q.x, q.y)) <= l[b].distance_to(Vector2(q.x, q.y)) else b)


# --- Drawing ---


## The sketch of a feature. A sketch gives itself. 0: there is no sketch.
func _sketch_of(feature: int) -> int:
	var f: Dictionary = ui._feature(feature)
	var l := sections(f)
	return feature if sketches.has(feature) else l[0] if not l.is_empty() else int(f.get("sketch", 0))
