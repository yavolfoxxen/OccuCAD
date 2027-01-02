# SPDX-License-Identifier: LGPL-2.1-or-later
# Draws and changes one sketch: snap, tools, selection, constraints and dimensions.
extends RefCounted

const U := preload("util.gd")
const Actions := preload("actions.gd")
const CenterShapes := preload("center_shapes.gd")
const HandPanel := preload("hand_panel.gd")
const SketchView := preload("sketch_view.gd")
const DimensionTypes := preload("dimension_types.gd")
const Letters := preload("letters.gd")
const PartOffers := preload("part_offers.gd")
const TriggerMove := preload("trigger_move.gd")
const SketchSizes := preload("sketch_sizes.gd")
const SnapTypes := preload("snap_types.gd")
const ModelLines := preload("model_lines.gd")
const CompleteSketch := preload("complete_sketch.gd")
const SizeTable := preload("size_table.gd")
const FreePull := preload("free_pull.gd")
const TouchTool := preload("touch_tool.gd")
const GuideTool := preload("guide_tool.gd")
const ConstrainAll := preload("constrain_all.gd")
const AppLog := preload("res://app_log.gd")

const AXIS_NAME := ["The direction is free.", "The direction is locked: horizontal.", "The direction is locked: vertical."]
const EXACT := 1 | 2 | 4 | 8 | 16
const TANGENT := 32
const PERP := 64
const ON := 128
const GRID := 256
const HORIZONTAL := 512     # These two kinds are only in the interface.
const VERTICAL := 1024
const PARALLEL := 2048
const SQUARE := 4096        # Perpendicular to the line that the guide shows.
const SCAN := 8192          # A point of the scan
const PHOTO := 16384        # An edge of the picture below the sketch
const KIND_NAME := {2048: "Parallel", 4096: "Perpendicular", 1: "Point", 2: "Middle", 4: "Centre", 8: "Quarter point", 16: "Intersection", 32: "Tangent", 64: "Perpendicular",
	128: "On the line", 256: "Grid", 512: "Horizontal", 1024: "Vertical", 8192: "Scan point", 16384: "Edge of the picture"}
const GROUPS := {"All": 32767, "Point": EXACT, "Tangent": TANGENT, "Line": PERP | ON | HORIZONTAL | VERTICAL | PARALLEL | SQUARE, "Scan": SCAN, "Picture": PHOTO, "Grid": GRID}

## Number of points and the instruction for each point.
const DRAW := {
	"line": ["Set the start of the line.", "Set the end of the line."],
	"rect": ["Set the first corner.", "Set the opposite corner."],
	"rect_center": ["Set the centre.", "Set a corner."],
	"rect3": ["Set the first corner.", "Set the end of the first side.", "Set the width."],
	"polygon": ["Set the centre.", "Set a corner. Thumbstick up or down: number of sides."],
	"slot": ["Set the first centre.", "Set the second centre.", "Set the width."],
	"arc_slot": ["Set the centre of the curve.", "Set the start of the slot.", "Set the end of the slot.", "Set the width."],
	"circle": ["Set the centre.", "Set the radius."],
	"circle3": ["Set the first point on the circle.", "Set the second point.", "Set the third point."],
	"ellipse": ["Set the centre.", "Set the end of the first axis.", "Set the size of the second axis."],
	"arc3": ["Set the start of the arc.", "Set the end of the arc.", "Set a point on the arc."],
	"arc_center": ["Set the centre.", "Set the start of the arc.", "Set the end of the arc."],
	"spline": ["Set the first point.", "Set the next point.", "Set the next point. Push the thumbstick in to complete, or select the first point to close the curve."],
	"point": ["Set the point."],
	"text": ["Set the start of the text.", "Set the end of the text."],
	"picture_size": ["Set the first of two points of the picture with a known distance.", "Set the second point. Then type the distance."],
	"picture_move": ["Set a point of the picture.", "Set the new position of this point, for example the origin."],
	"picture_level": ["Set the start of a line that must be horizontal or vertical.", "Set the end of the line."],
	"picture_corners": ["Set a corner of the rectangle.", "Set the next corner.", "Set the third corner.", "Set the last corner."],
	"linear2d": ["Set the first point of the direction, for example a point of the elements.", "Set the position of the next copy. Thumbstick up or down: number of copies."],
	"copy2d": ["Set a point of the elements.", "Set the new position of this point."],
	"turn2d": ["Set the centre.", "Set a point on the elements.", "Turn the elements to the new position."],
	"scale2d": ["Set the centre. It does not move.", "Set a second point, then type the real distance. Thumbstick in: type a factor."],
}
## These tools use the selected elements and do not draw a new one.
const COPIES := ["linear2d", "copy2d", "turn2d"]
## Similar tools. The thumbstick changes between them before the first point.
const VARIANTS := [["circle", "circle3", "ellipse"], ["rect", "rect_center", "polygon", "slot", "rect3", "arc_slot"], ["arc3", "arc_center", "spline"]]
const ON_PICTURE := {"picture_size": "size", "picture_move": "move", "picture_level": "level", "picture_corners": "corners"}   # They change the picture, not the lines.
const CORNERS := ["corner", "cut_corner"]   # They use one corner, or all corners of the selection.
const CUTS := ["trim", "extend", "split2d"]   # The thumbstick also changes between these.
const TURNS := ["arc_center", "arc_slot"]   # The third point sets an angle. It can be more than 180 degrees.
## Selection patterns. P: point, L: line, C: circle or arc, S: spline, E: ellipse.
const FITS := {
	"dimension": ["L", "C", "E", "PP", "PL", "LL", "PC", "CL", "CC"],
	"horizontal": ["L", "PP"], "vertical": ["L", "PP"], "parallel": ["LL"], "perpendicular": ["LL"],
	"tangent": ["LC", "CC", "PP", "LE", "PE", "LS", "CS", "SS"], "equal": ["LL", "CC", "EE"], "coincident": ["PP"], "point_on": ["PL", "PC", "PS", "PE"],
	"midpoint": ["PL"], "symmetric": ["PPL", "PPP", "LLL", "CCL", "LLP", "CCP"], "same_line": ["LL"], "same_centre": ["CC"], "even": ["PPP", "LLL", "CCC"], "lock": ["P"],
	"corner": ["LL", "LC", "CC", "P"], "cut_corner": ["LL", "LC", "CC", "P"], "distance_x": ["PP"], "distance_y": ["PP"],
}
const HOW := {
	"dimension": "Select a line, a circle, or two elements. For one element, then pull the trigger on an empty area.",
	"horizontal": "Select a line or two points.", "vertical": "Select a line or two points.",
	"parallel": "Select two or more lines.", "perpendicular": "Select two lines.",
	"tangent": "Select a line and a circle or an ellipse, two circles, two end points, or two curves with a common end.", "equal": "Select two lines, two circles or two ellipses.",
	"coincident": "Select two points.", "point_on": "Select a point and a curve.", "midpoint": "Select a point and a line.",
	"touch_circle": "Select three lines, circles or arcs. Or select two, then type the radius.", "touch_arc": "Select two lines, circles or arcs. Then type the radius.", "touch_line": "Select two circles or arcs.",
	"symmetric": "Select two points, lines, circles or arcs. Then select the mirror line.",
	"middle_line": "Select two lines.", "cross_line": "Select a point, then a line or a curve.", "divide": "Select a line or a curve. Then set the number of points.",
	"same_line": "Select two lines.", "same_centre": "Select two circles or arcs.", "even": "Select three points, circles or parallel lines.", "lock": "Select a point.", "corner": "Select a corner, or two lines or arcs that touch.",
	"cut_corner": "Select a corner, or two lines or arcs that touch.",
	"distance_x": "Select two points.", "distance_y": "Select two points.",
	"project": "Point to an edge, a corner or a face of the solid. Pull the trigger to copy it.",
	"picture_edges": "Point to an orange edge. Trigger: copy it. Thumbstick in: copy the full outline.",
	"picture_sizes": "Set two points, or point to a line or a circle. To correct a size, point to its number.",
	"picture_part": "Set two opposite corners of a rough frame around the part.",
	"trim": "Point to the part to remove. Pull the trigger. Thumbstick left or right: Extend, Split.",
	"extend": "Point to a line or an arc, near its end. Pull the trigger. Thumbstick left or right: Split, Trim.",
	"split2d": "Point to the position of the new point. Pull the trigger. Thumbstick left or right: Trim, Extend.",
	"spline_points": "Point to a spline to add a point there. Point to a point of a spline to remove it. Pull the trigger.",
	"fit_scan": "Point to the points of the scan. Thumbstick left or right: line, circle or arc.",
	"mirror2d": "Select the mirror line.", "polar2d": "Select the centre point.",
}

var ui: Node3D
var view: SketchView
var id := 0
var tool := "line"
var selection: Array[Dictionary] = []     # {geo, pos} or {constraint}
var placed: Array[Dictionary] = []        # {p, ref, kind}
var cursor := {"p": Vector2.ZERO, "ref": null, "kind": 0}
var hits: Array[Dictionary] = []
var hover: Variant = null
var sides := 6
var copies := 3               # For a line pattern, with the initial elements
var auto_snap := true
var solid_snap := true          # The snap also finds the edges, corners and hole centers of the solid.
var snaps := SnapTypes.new()
var model := ModelLines.new()
var group := "All"

## The numbers of set points at which next() opens the number pad. All other tools use it after the first point, or never ([]).
const TYPED := {"slot": [1, 2], "rect3": [1, 2], "arc_slot": [1, 2, 3], "arc_center": [2], "turn2d": [1, 2], "circle3": [], "arc3": [], "ellipse": [], "picture_size": [], "picture_level": [], "picture_move": []}
const SPOKEN_SIZE := ["line", "circle", "rect", "rect_center", "slot", "touch_circle", "touch_arc"]   # These shapes can use a spoken size.

var spoken2 := ""         # Second spoken size, for example the height of a box.
var spoken := ""          # Size from a voice command, such as "circle twenty". The next shape uses it.

var axis := 0             # Direction lock: 0 free, 1 horizontal, 2 vertical. The second thumbstick changes it.

var _swept := 0.0        # The angle of the arc or the slot that the user draws. It can be more than 180 degrees.
var _typed := false       # The user typed or said the size of this shape.
var _pick := 0
var _pinned := false
var _w := 1.0
var _drawn_w := 0.0
var _dirty := true
var _precise := false
var _precise_from := Vector2.ZERO
var _press: Variant = null
var _pressed := false       # The trigger pull started in the sketch, not on a wheel or a panel.
var _press_at := Vector2.ZERO
var _drag := false
var _drag_refs: Array[Dictionary] = []   # Curves and points that move together. Empty: only the point or the size below the pointer changes.
var _grab := Vector2.ZERO        # From the pointer to the first point of the pulled curve
var _box: Variant = null        # Second corner of the box that selects many elements.
var _trigger_move := TriggerMove.new()
var _sizes := SketchSizes.new(self)
var _clock := 0.0
var _pull_t := -1.0             # Time and element of the last selection. A fast second pull selects the chain.
var _pull_ref := {}
var _dim: Array = []            # Elements that wait for the direction or the type of their dimension.
var kinds := DimensionTypes.new()
var complete := CompleteSketch.new()
var sizes := SizeTable.new()
var free_pull := FreePull.new()
var touch := TouchTool.new()
var guides := GuideTool.new()
var divisions := 5             # For "Equal points"
var many := ConstrainAll.new()
var revision := 0               # A new number after each change of the sketch
var _dim_type := ""             # The direction that the thumbstick selected. Empty: the pointer selects it.
var _edge: Variant = null       # Edge, corner or face of the solid below the pointer.
var _first: Variant = null      # Start of the current chain of lines.
var _arc := false               # The next part of the chain of lines is a tangent arc.
var _last_key := ""
var _last_ids: Array = []
var _last_tool := ""
var _shape := "line"             # The tool "Fit to scan" finds this shape: line, circle or arc.
var _found := {}                # The shape in the points of the scan below the pointer. See find_shape() in scan_editor.gd.
var _found_at := Vector2.INF
var _found_t := 0.0
var _text := {}                 # Words and shape for the tool "Text". See letters.gd.

func begin(sketch_id: int) -> void:
	_trigger_move.reset()
	id = sketch_id
	axis = 0
	set_tool("line" if view.lines.is_empty() else "select")
	selection.clear()
	_last_ids = []

func set_tool(t: String) -> void:
	_trigger_move.reset()
	spoken = ""
	spoken2 = ""
	_dim = []
	_dim_type = ""
	if tool == "complete_sketch" and t != tool:
		view.fresh.clear()
	touch.clear()
	guides.clear()
	tool = t
	placed.clear()
	_first = null
	_found = {}
	_found_at = Vector2.INF
	_arc = false
	_dirty = true
	drop()

## Stops the current pull. The next command is not a part of it.
func drop() -> void:
	_press = null
	_pressed = false
	_box = null
	if _drag:
		_drag = false
		free_pull.finish(_precise)
		ui.exec({"cmd": "group.end"}, true)

## B during a pull: the elements go back to their start. Gives false if there is no pull.
func stop_pull() -> bool:
	if not _drag and _box == null:
		return false
	var moved := _drag
	_drag = false
	drop()
	_dirty = true
	if moved:
		free_pull.cancel()
		ui.exec({"cmd": "group.cancel"}, true)
	return true

func changed() -> void:
	_dirty = true
	revision += 1
	if tool == "complete_sketch":
		complete.changed()
	touch.changed()
	guides.changed()
	if _dim.any(func(r: Dictionary) -> bool: return int(r["geo"]) > 0 and not view.lines.has(int(r["geo"]))):
		_dim = []
	var left: Array[Dictionary] = []
	for s in selection:
		if s.has("constraint"):
			for k: Dictionary in view.data.get("constraints", []):
				if int(k["id"]) == s["constraint"]:
					left.append(s)
		elif int(s["geo"]) < 0 or view.lines.has(s["geo"]):
			left.append(s)
	selection = left
	# Undo or "Delete" removed the elements that the tool copies, or the picture that it moves.
	if (tool in COPIES + ["mirror2d", "polar2d"] and _geos().is_empty()) or ((ON_PICTURE.has(tool) or tool in ["picture_edges", "picture_sizes", "picture_part"]) and ui.pictures.of(ui.active).is_empty()):
		set_tool("select")
	# A command can remove the element below the pointer, for example Trim on a full line.
	if hover is Dictionary and int(hover.get("geo", 0)) > 0 and not view.lines.has(int(hover["geo"])):
		hover = null
	if _press is Dictionary and int(_press.get("geo", 0)) > 0 and not view.lines.has(int(_press["geo"])):
		_press = null
		if _drag:
			_drag = false
			free_pull.finish()
			ui.exec({"cmd": "group.end"}, true)
	for p in placed:
		if p["ref"] == null or int(p["ref"]["geo"]) <= 0:
			continue
		if not view.lines.has(int(p["ref"]["geo"])):
			set_tool(tool)
			_sizes.bring_back()
			break
		if int(p["ref"]["pos"]) > 0:   # A new size can move the start of the next line.
			var q: Variant = view.point_of(p["ref"])
			if q != null:
				p["p"] = q

func mm() -> float:
	return ui.view.mm()

# --- Each frame ---

func update(main: Variant, can_point: bool, dt: float) -> void:
	_clock += dt
	if model.tapped(main, ui.off, can_point, dt):
		ui.tick(0.3)
		model.toggle()
	model.update(dt)
	sizes.update()
	var centre := view.to_global(Vector3(cursor["p"].x, cursor["p"].y, 0))
	_w = clampf(ui.eye().distance_to(centre), 0.2, 3.0) * 0.0024 / mm()
	var step := U.grid_step(mm())
	if ui.view.locked and ui.off.step.x != 0 and not ui.off.squeeze_held and not main.low:
		axis = posmod(axis + ui.off.step.x, 3)
		ui.toast(AXIS_NAME[axis])
		ui.tick(0.3)
	var at: Variant = _pointer(main) if can_point else null
	var moved := _trigger_move.sample(main, at, Time.get_ticks_msec())
	if moved >= 0.0:
		var scale := view.global_basis.x.length() * 1000.0
		AppLog.write("Trigger movement: %.2f mm in the sketch, %.2f mm in the headset" % [moved, moved * scale])
	if at != null:
		_snap(at, main, step)
		if tool in TURNS and placed.size() == 2:   # Follow the pointer, also through 180 degrees.
			var c: Vector2 = placed[0]["p"]
			var turn := (placed[1]["p"] - c as Vector2).angle_to(cursor["p"] - c)
			_swept = turn + TAU * roundf((_swept - turn) / TAU)
			if absf(_swept) >= TAU:
				_swept = turn
		model.hover = null
		if placed.is_empty() or tool == "select":
			_find_hover(at)
			if _selects() and (main.trigger_down or not main.trigger_held):
				model.find(at, _radius(), hover)
		else:
			hover = null
		_buttons(main, at)
	else:
		hover = null
		model.hover = null
		hits.clear()
		if main.trigger_up:
			_end_press()
	var wide: bool = ui.view.other_width(_drawn_w, _w)
	if _dirty or wide:
		_dirty = false
		if wide:
			_drawn_w = _w   # The same width lets the view keep the curves that did not change.
		view.under = model.picture(_drawn_w)
		view.rebuild(_drawn_w, selection, false, placed.is_empty())   # No marks while the user draws.
	view.show_grid(_focus(), step, _w, true)
	_draw_overlay(at)

## Pointer on the sketch plane. A hand near the plane touches it. A hand far from the plane uses the ray.
func _pointer(main: Variant) -> Variant:
	var o: Vector3 = main.aim.origin
	var d: Vector3 = -main.aim.basis.z
	var n := view.global_basis.z.normalized()
	var at: Variant = touch_or_ray(o, d, view.global_position, n)
	if at == null:
		return null
	var l := view.to_local(at)
	var p := Vector2(l.x, l.y)
	# Hold the grip for slow, accurate movement. If the grip opens before the trigger, the pulled point must not move.
	if (main.squeeze_held or (_precise and (main.trigger_held or main.trigger_up))) and not ui.off.squeeze_held:
		if not _precise:
			_precise = true
			_precise_from = p
		return _precise_from + (p - _precise_from) * 0.2
	_precise = false
	return p

## The point on the plane below the pointer, in the world. Null: there is none.
## Nearer than 2 cm, the tip of the controller touches the plane. Farther than 5 cm, the ray points to it. Between them, the point moves from one to the other.
static func touch_or_ray(o: Vector3, d: Vector3, at: Vector3, n: Vector3) -> Variant:
	var tip := o + d * 0.05
	var far := (tip - at).dot(n)
	var k := smoothstep(0.02, 0.05, absf(far))
	var h: Variant = U.ray_plane(o, d, at, n) if k > 0.0 else null
	if h != null and (h as Vector3).distance_to(o) > 6.0:
		h = null
	if h == null:
		return null if k >= 1.0 else tip - n * far
	return (tip - n * far).lerp(h, k)

## The part of the plane in front of the user.
func _focus() -> Vector2:
	var h: Variant = U.ray_plane(ui.eye(), -ui.head.basis.z, view.global_position, view.global_basis.z)
	if h == null or (h as Vector3).distance_to(ui.eye()) > 3.0:
		return Vector2.ZERO
	var l := view.to_local(h)
	return Vector2(l.x, l.y)

func _radius() -> float:
	return _w * 9.0

## The last point, for the directions and tangents of a straight line. A tangent arc does not use them.
func anchor() -> Variant:
	if _arc:
		return null
	return placed[-1]["p"] if not placed.is_empty() and tool in ["line", "spline", "slot", "rect3", "text", "linear2d", "copy2d"] and not (tool in ["slot", "rect3"] and placed.size() > 1) else null

func _snap(p: Vector2, main: Variant, step: float) -> void:
	var held: bool = main.low
	cursor = {"p": p, "ref": null, "kind": 0}
	if main.low_down:
		_pick = 0
		group = "All"
		_pinned = false
	if (not auto_snap and not held) or (_drag and not _pulls_point()) or tool in ["trim", "extend", "split2d", "spline_points", "project", "fit_scan", "picture_edges", "picture_sizes", "picture_part"]:
		hits.clear()
		_lock_axis()
		return
	var all := _find_hits(p, step, held)
	if held:
		var turn: Vector2i = main.step if main.step != Vector2i.ZERO else ui.off.step   # It is difficult for one thumb to hold A and move its thumbstick.
		if turn.y != 0:
			var names: Array = []
			for g: String in GROUPS:
				if all.any(func(h: Dictionary) -> bool: return h["kind"] & GROUPS[g] != 0):
					names.append(g)
			if not names.is_empty():
				group = names[posmod(names.find(group) - turn.y, names.size())]
				_pick = 0
				_pinned = false
				ui.tick(0.3)
		var keep: Variant = hits[_pick] if _pinned and _pick < hits.size() else null
		hits = all.filter(func(h: Dictionary) -> bool: return h["kind"] & GROUPS[group] != 0)
		if keep != null:   # The selected snap does not change when the hand moves a little.
			var i := _same(keep)
			if i < 0 and (keep["p"] as Vector2).distance_to(p) < _radius() * 8.0:
				hits.push_front(keep)
				i = 0
			_pick = maxi(i, 0)
			_pinned = i >= 0
		if turn.x != 0 and not hits.is_empty():
			_pick = posmod(_pick + turn.x, hits.size())
			_pinned = true
			ui.tick(0.3)
	else:
		hits = all
		_pick = 0
	_pick = clampi(_pick, 0, maxi(0, hits.size() - 1))
	if not hits.is_empty():
		cursor = hits[_pick]
	_lock_axis()
	var key := "%s %s" % [cursor["kind"], cursor["ref"]]
	if key != _last_key:
		_last_key = key
		if cursor["kind"] != 0 and cursor["kind"] != GRID:
			ui.tick(0.15)

## Keeps the pointer on the horizontal or vertical line through the last point.
## A snap point at the side of this line gives only its position along the line.
func _lock_axis() -> void:
	if axis == 0 or anchor() == null:
		return
	var a: Vector2 = anchor()
	var q := _on_axis(cursor["p"], a)
	if q.distance_to(cursor["p"]) > 1e-6:
		cursor = {"p": q, "ref": null, "kind": 0}
	if cursor["ref"] == null:
		cursor.erase("guide")
		cursor["kind"] = HORIZONTAL if axis == 1 else VERTICAL

func _on_axis(p: Vector2, from: Vector2) -> Vector2:
	return p if axis == 0 else Vector2(p.x, from.y) if axis == 1 else Vector2(from.x, p.y)

## A spline with three points or more can go back to its first point.
func _can_close() -> bool:
	return tool == "spline" and placed.size() > 2

func _same(k: Dictionary) -> int:
	for i in hits.size():
		if hits[i]["kind"] == k["kind"] and (hits[i]["p"] as Vector2).distance_to(k["p"]) < 1e-4:
			return i
	return -1

## The edges of the picture near a point. Its corners and centres are in the first list.
func _photo_hits(p: Vector2, r: float) -> Array:
	var near: Array[Dictionary] = []
	var along: Array[Dictionary] = []
	for h: Dictionary in ui.photo.snaps(p, r):
		if placed.is_empty() or (h["p"] as Vector2).distance_to(placed[-1]["p"]) > 1e-6:
			(near if h["kind"] in [1, 4] else along).append({"p": h["p"], "ref": null, "kind": PHOTO, "edge": h["curve"]})
	return [near, along]

## All snap points near the pointer that the switches in "Snap types" permit. The best one is first.
func _find_hits(p: Vector2, step: float, wide: bool) -> Array[Dictionary]:
	return _all_hits(p, step, wide).filter(func(h: Dictionary) -> bool: return h.has("closes") or ON_PICTURE.has(tool) or snaps.allows(h["kind"]))

func _all_hits(p: Vector2, step: float, wide: bool) -> Array[Dictionary]:
	var r := _radius() * (3.0 if wide else 1.0)
	var photo := _photo_hits(p, r)
	if ON_PICTURE.has(tool) and not (tool == "picture_move" and not placed.is_empty()):   # These points are in the picture, not in the sketch.
		return photo[0] + photo[1]
	var a: Variant = anchor()
	var cmd := {"cmd": "sketch.snap", "point": U.arr(p), "radius": r, "mask": snaps.mask(), "grid": step if snaps.allows(GRID) else 0.0, "solid": solid_snap, "all": model.on}
	if a != null:
		cmd["anchor"] = U.arr(a)
	if _pulls_point():
		cmd["exclude"] = _point_ref(_press)   # The point must not connect to itself.
	var exact: Array[Dictionary] = []
	var curve: Array[Dictionary] = []
	var grid: Array[Dictionary] = []
	for h: Dictionary in ui.cad.exec(cmd).get("hits", []):
		var k := int(h["kind"])
		var q := U.v2(h["point"])
		if (a != null and q.distance_to(a) < 1e-6) or (_arc and q.distance_to(placed[-1]["p"]) < 1e-6):
			continue
		var ref: Variant = h.get("ref")
		if ref is Dictionary and int(ref.get("geo", 0)) == 0 and not ref.has("body"):
			ref = null
		var hit := {"p": q, "ref": ref, "kind": k}
		if h.has("line"):   # An edge of the solid. The sketch gets a copy if the user sets a point here.
			hit["line"] = h["line"]
		(grid if k == GRID else curve if k == ON else exact).append(hit)
	if _can_close() and p.distance_to(placed[0]["p"]) < r:
		exact.push_front({"p": placed[0]["p"], "ref": null, "kind": 1, "closes": true})
	var s: Variant = ui.scan.snap(p, r)
	if s != null and (a == null or (s as Vector2).distance_to(a) > 1e-6):
		grid.push_front({"p": s, "ref": null, "kind": SCAN})
	if tool != "picture_move" and not _pulls_point():
		exact.append_array(photo[0])
		grid = photo[1] + grid
	if a == null:
		return exact + curve + grid
	var from: Vector2 = a
	if wide:   # Give each tangent of the circle below the pointer, also if the tangent point is far away.
		for t in _tangents(from, p, r):
			if not exact.any(func(h: Dictionary) -> bool: return h["kind"] == TANGENT and (h["p"] as Vector2).distance_to(t["p"]) < 1e-3):
				exact.append(t)
	var level: Array[Dictionary] = []
	var round_to := func(v: float) -> float: return snappedf(v, step)
	if absf(p.y - from.y) < r * 0.6 and absf(p.x - from.x) > r:
		level.append({"p": Vector2(round_to.call(p.x), from.y), "ref": null, "kind": HORIZONTAL})
	if absf(p.x - from.x) < r * 0.6 and absf(p.y - from.y) > r:
		level.append({"p": Vector2(from.x, round_to.call(p.y)), "ref": null, "kind": VERTICAL})
	for h in level:
		if (h["p"] as Vector2).distance_to(from) < 1e-6:
			h["p"] = Vector2(p.x, from.y) if h["kind"] == HORIZONTAL else Vector2(from.x, p.y)
	if level.is_empty() and tool == "line" and exact.is_empty():
		level = _guide(from, p, step)
	return exact + level + curve + grid

## Parallel and perpendicular guides. The last line and the lines near the pointer are the references.
func _guide(from: Vector2, p: Vector2, step: float) -> Array[Dictionary]:
	var out: Array[Dictionary] = []
	var near: Array = []
	if not _last_ids.is_empty() and view.types.get(int(_last_ids[0])) == "line":
		near.append(int(_last_ids[0]))
	for g: int in view.lines:
		if near.size() < 6 and view.types[g] == "line" and not near.has(g) and view.distance(g, p, _radius() * 6.0) < INF:
			near.append(g)
	if near.is_empty():
		return out
	var g: Dictionary = ui.cad.exec({"cmd": "sketch.guide", "from": U.arr(from), "to": U.arr(p), "tolerance": 3, "near": near})
	var k: int = {"parallel": PARALLEL, "perpendicular": SQUARE}.get(g.get("type", ""), 0)
	if k != 0:
		var v := U.v2(g["point"]) - from
		var l := maxf(step, snappedf(v.length(), step))
		var q := from + v.normalized() * l
		g["point"] = U.arr(q)
		g.erase("ok")
		out.append({"p": q, "ref": null, "kind": k, "guide": g})
	return out

func _tangents(from: Vector2, p: Vector2, r: float) -> Array[Dictionary]:
	var out: Array[Dictionary] = []
	for g: int in view.lines:
		if not view.types[g] in ["circle", "arc"] or view.distance(g, p, r) == INF:
			continue
		var c: Variant = view.point_of({"geo": g, "pos": 3})
		var k := view.radius_of(g)
		if c == null or from.distance_to(c) <= k * 1.000001:
			continue
		var b := (from - c as Vector2).angle()
		var h := acos(k / from.distance_to(c))
		for s: float in [b + h, b - h]:
			var t: Vector2 = c + Vector2.from_angle(s) * k
			if U.poly_nearest(view.lines[g], t).distance_to(t) < maxf(k * 0.01, 1e-3):
				out.append({"p": t, "ref": {"geo": g, "pos": 0, "kind": TANGENT}, "kind": TANGENT})
	return out

# --- Selection ---

## True if the tool selects elements that can come from the model.
func _selects() -> bool:
	return _dim.is_empty() and (tool in ["select", "mirror2d", "polar2d"] or FITS.has(tool))

func _find_hover(p: Vector2) -> void:
	hover = null
	_edge = ui.part.edge_at(ui.main) if tool == "project" else null
	if DRAW.has(tool):
		return
	var r := _radius()
	var best := r
	for q in view.points if not TouchTool.TOOLS.has(tool) else []:
		if tool == "spline_points" and view.types.get(int(q["geo"])) != "spline":
			continue
		var d := (q["p"] as Vector2).distance_to(p)
		if d < best:
			best = d
			hover = {"geo": q["geo"], "pos": q["pos"]}
	if hover == null and p.length() < r and not tool in ["select", "spline_points"] and not TouchTool.TOOLS.has(tool):
		hover = {"geo": -1, "pos": 1}
	if hover != null:
		return
	if tool == "project":
		return
	if tool == "select":
		best = r * 1.3
		for t in view.tags:
			var d := (t["p"] as Vector2).distance_to(p)
			if d < best:
				best = d
				hover = {"constraint": t["id"]}
		if hover != null:
			return
	best = r
	for g: int in view.lines:
		if view.lines[g].size() < 2 or (tool == "spline_points" and view.types[g] != "spline"):
			continue
		var d := view.distance(g, p, best)
		if d < best:
			best = d
			hover = {"geo": g, "pos": 0}
	if hover == null and tool != "select" and not tool in CUTS and tool != "spline_points":
		if absf(p.y) < r:
			hover = {"geo": -1, "pos": 0}
		elif absf(p.x) < r:
			hover = {"geo": -2, "pos": 0}

func letter(ref: Dictionary) -> String:
	if ref.has("constraint"):
		return "?"
	if int(ref["pos"]) > 0:
		return "P"
	if int(ref["geo"]) < 0:
		return "L"
	return {"line": "L", "circle": "C", "arc": "C", "spline": "S", "ellipse": "E", "point": "P"}.get(view.types.get(int(ref["geo"]), ""), "?")

## Puts the selected elements in the sequence of the pattern. Gives [] if they do not fit.
func order(refs: Array, pattern: String, partial: bool = false) -> Array:
	if refs.size() > pattern.length() or (not partial and refs.size() != pattern.length()):
		return []
	var left := refs.duplicate()
	var out: Array = []
	for c in pattern:
		for r: Dictionary in left:
			if letter(r) == c:
				out.append(r)
				left.erase(r)
				break
	return out if left.is_empty() else []

func fit(t: String) -> Array:
	if t in CORNERS and selection.size() > 1 and _has_corner():
		return selection.duplicate()
	for f: String in FITS.get(t, []):
		var o := order(selection, f)
		if not o.is_empty():
			return o
	return selection.duplicate() if ConstrainAll.fits(t, selection.map(letter)) else []

## True if two lines or arcs of `ids` make a corner at p. A line that continues smoothly makes no corner.
func _corner_at(p: Variant, ids: Array) -> bool:
	var dirs: Array[Vector2] = []
	for id: int in ids:
		if p != null and view.types.get(id) in ["line", "arc"] and not view.texts.has(id):
			var l: PackedVector2Array = view.lines[id]
			if l[0].distance_to(p) < 0.001:
				dirs.append((l[1] - l[0]).normalized())
			if l[-1].distance_to(p) < 0.001:
				dirs.append((l[-2] - l[-1]).normalized())
	return dirs.size() > 2 or (dirs.size() == 2 and dirs[0].dot(dirs[1]) > -0.99)

## True if the selection has a corner: at a selected point, or between two selected lines or arcs.
func _has_corner() -> bool:
	var g := _geos()
	return selection.any(func(r: Dictionary) -> bool: return letter(r) == "P" and _corner_at(view.point_of(r), view.lines.keys())) \
		or g.any(func(id: int) -> bool: return view.types.get(id) in ["line", "arc"] and (_corner_at(view.lines[id][0], g) or _corner_at(view.lines[id][-1], g)))

## The commands that agree with the selection. The hand panel shows them.
func suggestions() -> Array[String]:
	var out: Array[String] = []
	if _text_selected() != 0:
		return ["edit_text", "center_shapes", "dimension", "horizontal", "vertical", "mirror2d", "delete"]
	if _drawing_selected():
		return ["dimension", "center_shapes", "horizontal", "vertical", "mirror2d", "linear2d", "delete"]
	if selection.is_empty():
		if tool == "select" and not view.gaps().is_empty():
			out.append("connect_ends")
		if tool == "select" and ui.scan.below():
			out.append("fit_scan")
		if placed.is_empty() and (ui.section.in_sketch or ((tool == "select" or view.lines.is_empty()) and ui.section.in_front())):
			out.append("sketch_cut")
			if ui.section.in_sketch:
				out.append("cut_lines")
		if placed.is_empty() and out.size() < 3:   # The next step after the sketch
			var next_: Array = PartOffers.after_sketch(view, not ui.part.bodies.is_empty()).filter(func(t: String) -> bool: return t in ["pad", "pocket", "hole"])
			if not next_.is_empty():
				out.append("finish_sketch")
				out.append_array(next_)
		if tool == "select" and placed.is_empty() and not view.lines.is_empty() and int(view.data.get("dof", 0)) > 0:
			out.append("complete_sketch")
		if tool == "select" and placed.is_empty() and view.data.get("constraints", []).any(func(k: Dictionary) -> bool: return k["type"] in SketchView.DIMS):
			out.append_array(["sketch_sizes", "free_pull"])
		out.resize(mini(out.size(), HandPanel.MOST))
		return out
	var tools := FITS.keys()   # To connect two points is more frequent than a tangent.
	tools.erase("coincident")
	tools.insert(tools.find("tangent"), "coincident")
	tools.erase("distance_x")   # "Dimension" also gives these.
	tools.erase("distance_y")
	for t: String in tools:
		if t in CORNERS and (not _has_corner() or (t == "cut_corner" and not _geos().is_empty())):
			continue   # Lines have many tools. "Cut corner" is on the wheel.
		if t in ["same_line", "even"] and letter(selection[0]) == "L" and not ConstrainAll.same_direction(view.lines, selection):
			continue
		if not fit(t).is_empty():
			out.append(t)
	if selection.any(func(r: Dictionary) -> bool: return view.types.get(int(r.get("geo", 0))) == "spline"):
		out.push_front("spline_points")
	if _geos().size() > 0:
		if _geos().size() < 3 or not "corner" in out:   # There is no place for all tools.
			out.append("construction")
		out.append_array(["offset", "mirror2d", "copy2d", "linear2d", "turn2d", "scale2d", "complete_sketch"])
	out.resize(mini(out.size(), HandPanel.MOST - 1))   # The last place is for "Delete".
	if not _dimension_selected().is_empty():
		out.append("make_variable")
		out.append("reference")
	out.append("delete")
	return out

func can(t: String) -> bool:
	if t in ["project", "sketch_cut", "cut_lines"]:
		return not ui.part.bodies.is_empty()
	if t in ["construction", "polar2d", "mirror2d", "offset", "center_shapes"] or t in COPIES:
		return not _geos().is_empty()
	if t == "fit_scan":
		return ui.scan.below()
	if t == "edit_text":
		return _text_selected() != 0
	if t == "delete":
		return not selection.is_empty()
	if ON_PICTURE.has(t) or t in ["picture_edges", "picture_sizes", "picture_part"]:
		return not ui.pictures.of(ui.active).is_empty()
	return true

func _geos() -> Array:
	var out: Array = []
	for s in selection:
		if s.has("geo") and int(s["geo"]) > 0 and not out.has(s["geo"]) and (s["pos"] == 0 or view.types.get(s["geo"]) == "point"):
			out.append(s["geo"])
	return out

func _toggle(ref: Dictionary) -> void:
	for i in selection.size():
		if selection[i] == ref:
			selection.remove_at(i)
			_dirty = true
			return
	selection.append(ref)
	_dirty = true

# --- Commands ---

func action(t: String) -> void:
	match t:
		"delete":
			_delete()
		"select_all":
			set_tool("select")
			_select(view.lines.keys())
		"connect_ends":
			_connect_ends()
		"complete_sketch":
			complete.start()
		"sketch_sizes":
			sizes.open()
		"free_pull":
			free_pull.next()
		"text":
			selection.clear()
			set_tool("text")
			_ask_text("", func(s: Dictionary) -> void: _text = s)
		"edit_text":
			var g := _text_selected()
			if g == 0:
				ui.toast("Select one text first.", true)
			else:
				_ask_text(view.texts[g]["text"], _change_text.bind(g))
		"center_shapes":
			CenterShapes.run(ui, _geos())
			_dirty = true
		"size_gap", "size_far", "size_axis_diameter", "size_arc_length", "size_arc_angle":
			set_kind(t.trim_prefix("size_"))
		"reference":
			_reference()
		"construction":
			var g := _geos()
			if not g.is_empty():
				ui.exec({"cmd": "sketch.construction", "ids": g, "on": not view.guides.has(g[0])})
		"offset":
			var g := _geos()
			if g.is_empty():
				ui.toast("First, select the elements to copy.", true)
			else:
				ui.ask("Distance. A negative value goes in.", U.start_value("3", "mm"), func(e: String) -> void:
					if ui.exec({"cmd": "sketch.offset", "ids": g, "distance": e}).get("ok", false):
						selection.clear()
						_dirty = true)
		"picture_size", "picture_move", "picture_level", "picture_corners", "picture_edges", "picture_sizes", "picture_part":
			var p: Dictionary = ui.pictures.of(ui.active)
			if p.is_empty():
				ui.toast(ui.need(t), true)
				return
			if p["hidden"]:
				ui.exec({"cmd": "picture.set", "hidden": false})
			if t in ["picture_edges", "picture_sizes"] and not ui.photo.edges_on:
				ui.photo.show_edges(true)
			ui.photo.sizes.begin()
			ui.photo.part.begin()
			selection.clear()
			set_tool(t)
		"mirror2d", "polar2d", "linear2d", "copy2d", "turn2d":
			if _geos().is_empty():
				ui.toast("First, select the elements to turn." if t == "turn2d" else "First, select the elements to copy.", true)
			else:
				set_tool(t)
		"scale2d":   # Without a selection, it changes all elements.
			if _geos().is_empty():
				ui.toast("All elements get the new size.")
			set_tool(t)
		_:
			if FITS.has(t):
				var o := fit(t)
				var keep := selection
				set_tool(t)
				if not o.is_empty():
					_apply(t, o)
				elif not _can_grow(t):
					selection.clear()
				else:
					selection = keep
			else:
				var old := selection.duplicate()
				if t != "select":
					selection.clear()
				set_tool(t)
				if GuideTool.TOOLS.has(t):
					guides.start(old)

## The selected text, or 0.
func _text_selected() -> int:
	var g := _geos()
	return int(g[0]) if g.size() == 1 and selection.size() == 1 and is_text(g[0]) else 0

## The element is a text that the user can edit. The drawing of a file also has a base line and outlines, but no words.
func is_text(geo: int) -> bool:
	return view.texts.has(geo) and view.texts[geo]["text"] != ""

func _drawing_selected() -> bool:
	var g := _geos()
	return g.size() == 1 and selection.size() == 1 and view.texts.has(g[0]) and not is_text(g[0])

## Offers the width of a drawing that comes from a file. The height keeps its relation to the width.
func size_of_drawing(geo: int) -> void:
	_ask_dimension([{"geo": geo, "pos": 0}], true)

## Asks for the words. done gets the shape of the text.
func _ask_text(words: String, done: Callable) -> void:
	ui.ask_text("Type the text", words, func(t: String) -> void:
		var s := Letters.shape(t)
		if s.has("error"):
			_ask_text(t, done)
			ui.toast(s["error"], true)
		else:
			done.call(s), func() -> void:
		if tool == "text":
			set_tool("select"))

## The constraint that sets the height of the letters, or {}.
func _height_of(geo: int) -> Dictionary:
	for k: Dictionary in view.data.get("constraints", []):
		if k["type"] == "distance" and not k.get("reference", false) and int(k["a"]["geo"]) == geo and view.formula(k)["kind"] == "height":
			return k
	return {}

## Changes the words. The height of the letters stays the same, and the base line gets a new length.
func _change_text(s: Dictionary, geo: int) -> void:
	if not view.texts.has(geo):
		return
	var a: Vector2 = view.lines[geo][0]
	var x: Vector2 = view.lines[geo][1] - a
	var before := Letters.shape(view.texts[geo]["text"])
	var old: float = before.get("ratio", s["ratio"])
	if before.has("polys") and Geometry2D.is_polygon_clockwise(before["polys"][0]) != Geometry2D.is_polygon_clockwise(view.texts[geo]["lines"][0]):
		for c: Array in s["outline"]:   # This text is a mirrored copy.
			for q: Array in c:
				for i in range(1, q.size(), 2):
					q[i] = -q[i]
	var k := _height_of(geo)
	ui.exec({"cmd": "group.begin", "name": "Edit text"}, true)
	if ui.exec({"cmd": "sketch.text", "geo": geo, "text": s["text"], "outline": s["outline"]}).get("ok", false):
		if k.is_empty():
			ui.exec({"cmd": "sketch.drag", "geo": geo, "pos": 2, "to": U.arr(a + x * s["ratio"] / old), "live": true}, true)
		else:
			ui.exec({"cmd": "sketch.set_value", "constraint": k["id"], "expr": _height("(%s" % view.formula(k)["value"], s["ratio"])})
	ui.exec({"cmd": "group.end"}, true)
	selection.clear()
	_dirty = true

func _height(open: String, ratio: float) -> String:
	return "%s)*%.6f" % [open, ratio]

## Asks for the height of a capital letter. The core gets the length of the base line.
func _ask_height(geo: int, optional: bool) -> void:
	var k := _height_of(geo)
	if not k.is_empty():
		edit_constraint(int(k["id"]))
		return
	var ratio: float = Letters.shape(view.texts[geo]["text"]).get("ratio", 0.0)
	if ratio <= 0.0:
		return
	var done := func(e: String) -> void:
		_add_size({"type": "distance", "a": {"geo": geo, "pos": 0}, "expr": _height("(" + e, ratio)})
	var now := U.expr(_length({"geo": geo}) / ratio)
	if optional:
		ui.offer("Height of the letters", now, done)
	else:
		ui.ask("Height of the letters", now, done)
	selection.clear()
	_dirty = true

## Adds a dimension with a value. If the sketch sets this size already, the dimension is a reference.
func _add_size(cmd: Dictionary) -> void:
	cmd["cmd"] = "sketch.constrain"
	cmd["or_reference"] = true
	if ui.exec(cmd).get("reference", false):
		ui.toast("The sketch already sets this size. The app shows it as a reference, in parentheses.")

## Connects the open ends that are almost at the same position.
func _connect_ends() -> void:
	var pairs := view.gaps()
	if pairs.is_empty():
		var n := view.open_ends().size()
		ui.toast("There are no open ends." if n == 0 else "The %d open ends are too far apart. Pull them together, or draw a line." % n, true)
		return
	var done := 0
	ui.exec({"cmd": "group.begin", "name": "Connect ends"}, true)
	for q: Array in pairs:
		if ui.exec({"cmd": "sketch.constrain", "type": "coincident", "a": {"geo": q[0]["geo"], "pos": q[0]["pos"]}, "b": {"geo": q[1]["geo"], "pos": q[1]["pos"]}}).get("ok", false):
			done += 1
	ui.exec({"cmd": "group.end"}, true)
	_dirty = true
	if done > 0:
		var left := view.open_ends().size()
		ui.toast("Connected: %d. %s" % [done, "The shape is closed." if view.closed else "Open ends: %d." % left])

func _can_grow(t: String) -> bool:
	if selection.is_empty():
		return true
	for f: String in FITS[t]:
		if not order(selection, f, true).is_empty():
			return true
	return false

func _delete() -> void:
	if selection.is_empty():
		return
	ui.exec({"cmd": "group.begin", "name": "Delete"}, true)
	for s in selection:
		if s.has("constraint"):
			ui.exec({"cmd": "sketch.unconstrain", "constraint": s["constraint"]})
	var g: Array = []
	for s in selection:
		if s.has("geo") and int(s["geo"]) > 0 and not g.has(s["geo"]):
			g.append(s["geo"])
	if not g.is_empty():
		ui.exec({"cmd": "sketch.delete", "ids": g})
	ui.exec({"cmd": "group.end"}, true)
	selection.clear()
	_dirty = true

## Selects all these elements. Elements that are in the selection stay there.
func _select(geos: Array) -> void:
	for g: Variant in geos:
		var ref := {"geo": int(g), "pos": 0}
		if int(g) > 0 and not selection.has(ref) and not _geos().has(int(g)):
			selection.append(ref)
	_dirty = true
	ui.tick(0.4)

## The element and all elements that touch its ends, and so on.
func _chain(from: int) -> Array:
	var ends := {}
	for q in view.points:
		if int(q["pos"]) in ([10, 11] if view.types[q["geo"]] == "ellipse" else [1, 2]) and view.guides.has(q["geo"]) == view.guides.has(from):
			var k := (q["p"] as Vector2).snappedf(1e-3)
			if not ends.has(k):
				ends[k] = []
			ends[k].append(int(q["geo"]))
	var out: Array = [from]
	var more := true
	while more:
		more = false
		for k: Vector2 in ends:
			var l: Array = ends[k]
			if l.any(func(g: int) -> bool: return out.has(g)):
				for g: int in l:
					if not out.has(g):
						out.append(g)
						more = true
				ends.erase(k)
				break
	return out

## The pointer selects the direction of a dimension between two points: above or below the points gives the
## horizontal distance, at the side gives the vertical distance, and all other positions give the direct distance.
func _dim_kind(p: Vector2) -> String:
	if _dim_type != "":
		return _dim_type
	var l := DimensionTypes.types(view, _dim)
	if not l.is_empty():
		return kinds.first(l)
	var a: Vector2 = view.point_of(_dim[0])
	var b: Vector2 = view.point_of(_dim[1])
	var r := Rect2(a, Vector2.ZERO).expand(b)
	if r.size.x < 1e-6 or r.size.y < 1e-6:
		return "distance"
	var in_x := p.x > r.position.x and p.x < r.end.x
	var in_y := p.y > r.position.y and p.y < r.end.y
	return "distance_x" if in_x and not in_y else "distance_y" if in_y and not in_x else "distance"

func _kind_name(t: String) -> String:
	return Actions.label(t) if t in ["distance_x", "distance_y"] else DimensionTypes.NAMES[t]

func _dim_value(t: String, r: Array) -> float:
	if not DimensionTypes.types(view, r).is_empty():
		return DimensionTypes.value(view, t, r)
	var d: Vector2 = view.point_of(r[1]) - view.point_of(r[0])
	return absf(d.x) if t == "distance_x" else absf(d.y) if t == "distance_y" else d.length()

## A spoken size for the dimension that waits for its type
func ask_kind() -> void:
	_ask_distance("distance" if DimensionTypes.types(view, _dim).is_empty() else _dim_kind(Vector2.ZERO), _dim)

## A spoken type: for the dimension that waits, for the selected dimension, or for the selected elements
func set_kind(t: String) -> void:
	var k := _dimension_selected()
	if not k.is_empty():
		var l := DimensionTypes.others(view, k)
		if t in l:
			change_kind(l.find(t) - l.find(k["type"]))
			return
	elif _dim.is_empty() and not fit("dimension").is_empty() and t in DimensionTypes.types(view, fit("dimension")):
		_apply("dimension", fit("dimension"))
	if not _dim.is_empty() and t in DimensionTypes.types(view, _dim):
		_next_kind(t, 0)
		_ask_distance(t, _dim)
		return
	ui.toast("Select %s first." % {"axis_diameter": "a point or a line, and a guide line or an axis", "arc_length": "an arc", "arc_angle": "an arc"}.get(t, "a circle and a second element"), true)

## Changes the type of the selected dimension, for example from a distance to a diameter.
func change_kind(step: int) -> void:
	var k := _dimension_selected()
	var n := kinds.change(ui, view, k, step) if not k.is_empty() else 0
	if n > 0:
		selection.assign([{"constraint": n}])
		_dirty = true
		ui.tick(0.3)

func _next_kind(now: String, step: int) -> void:
	var l := DimensionTypes.types(view, _dim)
	if not l.is_empty():
		_dim_type = kinds.next(l, now, step)
		return
	l = ["distance", "distance_x", "distance_y"]
	_dim_type = l[posmod(l.find(now) + step, 3)]

## Asks for the distance between two points in one direction, or for a dimension of `kinds`.
func _ask_distance(t: String, r: Array) -> void:
	if not DimensionTypes.types(view, r).is_empty():
		var c := DimensionTypes.command(view, t, r)
		ui.ask(DimensionTypes.NAMES[t], U.expr(_dim_value(t, r)), func(e: String) -> void: _add_size(c.merged({"expr": e})), DimensionTypes.unit(t))
		_dim = []
		_dim_type = ""
		selection.clear()
		_dirty = true
		return
	var a: Dictionary = r[0]
	var b: Dictionary = r[1]
	var d: Vector2 = view.point_of(b) - view.point_of(a)
	if (t == "distance_x" and d.x < 0.0) or (t == "distance_y" and d.y < 0.0):   # The core measures from a to b.
		a = r[1]
		b = r[0]
	ui.ask(Actions.label(t) if t != "distance" else "Distance", U.expr(_dim_value(t, r)), func(e: String) -> void:
		_add_size({"type": t, "a": a, "b": b, "expr": e}))
	_dim = []
	_dim_type = ""
	selection.clear()
	_dirty = true

## Rounds or cuts all corners of the selected lines and points. One size sets all of them.
func _ask_corner(cut: bool, r: Array) -> void:
	if not _has_corner():
		ui.toast("Two lines or arcs must touch at the corner.", true)
		selection.clear()
		_dirty = true
		return
	var c := {"cmd": "sketch.chamfer" if cut else "sketch.fillet",
		"ids": r.filter(func(q: Dictionary) -> bool: return letter(q) in ["L", "C"] and int(q["geo"]) > 0).map(func(q: Dictionary) -> int: return int(q["geo"])),
		"points": r.filter(func(q: Dictionary) -> bool: return letter(q) == "P" and (r.size() == 1 or _corner_at(view.point_of(q), view.lines.keys()))).map(func(q: Dictionary) -> Dictionary: return {"geo": int(q["geo"]), "pos": maxi(int(q["pos"]), 1)})}
	var key := "distance" if cut else "radius"
	selection.clear()
	_dirty = true
	if spoken != "":
		c[key] = spoken
		spoken = ""
		ui.exec(c)
		return
	var title := "Distance from the corner" if cut else "Radius of the corner"
	if r.size() > 2:
		title = "Distance from each corner" if cut else "Radius of each corner"
	ui.ask(title, U.start_value("5", "mm"), func(e: String) -> void:
		c[key] = e
		ui.exec(c))

func _apply(t: String, r: Array) -> void:
	if many.uses(t, r):
		many.apply(t, r)
		selection.clear()
		_dirty = true
		return
	if t in ["distance_x", "distance_y"]:
		_ask_distance(t, r)
		return
	if t == "dimension" and ((r.size() == 2 and letter(r[0]) == "P" and letter(r[1]) == "P") or not DimensionTypes.types(view, r).is_empty()):
		_dim = r.duplicate()
		_dim_type = ""
		return
	if t == "dimension" and r.size() == 1 and int(r[0].get("geo", 0)) < 0:
		ui.toast("An axis has no length. Select a second element.", true)
		return
	if t == "dimension" and letter(r[0]) == "E":
		_ask_ellipse(int(r[0]["geo"]), false)
		return
	if t == "dimension" and r.size() == 1 and is_text(int(r[0].get("geo", 0))):
		_ask_height(int(r[0]["geo"]), false)
		return
	if t == "dimension":
		_ask_dimension(r)
		return
	if t in CORNERS:
		_ask_corner(t == "cut_corner", r)
		return
	var cmd := {"cmd": "sketch.constrain", "type": t}
	if t == "midpoint":
		cmd["type"] = "symmetric"
		cmd["a"] = {"geo": r[1]["geo"], "pos": 1}
		cmd["b"] = {"geo": r[1]["geo"], "pos": 2}
		cmd["c"] = r[0]
	else:
		for i in r.size():
			cmd[["a", "b", "c"][i]] = r[i]
	if ui.exec(cmd).get("ok", false):
		ui.toast("%s: complete." % Actions.label(t))
	selection.clear()
	_dirty = true

## The solver measures an angle between the directions of two lines. The user sees the angle between the
## lines at their intersection. If the two angles are different, this function sends "180 - (value)".
func angle_command(a: Dictionary, b: Dictionary) -> Dictionary:
	var la := _line(a)
	var lb := _line(b)
	var da := la[1] - la[0]
	var db := lb[1] - lb[0]
	var x: Variant = Geometry2D.line_intersects_line(la[0], da, lb[0], db)
	if x == null:
		return {}
	var oa := (la[0] + la[1]) * 0.5 - x as Vector2
	var ob := (lb[0] + lb[1]) * 0.5 - x as Vector2
	var same := (oa.dot(da) >= 0.0) == (ob.dot(db) >= 0.0)
	var v := rad_to_deg(da.angle_to(db))
	var cmd := {"cmd": "sketch.constrain", "type": "angle", "a": a if v >= 0.0 else b, "b": b if v >= 0.0 else a}
	return {"cmd": cmd, "value": absf(v) if same else 180.0 - absf(v), "inner": not same}

func _line(r: Dictionary) -> PackedVector2Array:
	if int(r["geo"]) < 0:
		return PackedVector2Array([Vector2.ZERO, Vector2.RIGHT if int(r["geo"]) == -1 else Vector2.DOWN])
	return view.lines[int(r["geo"])]

## start is the value in the number pad. Without it, the pad shows the present size.
func _ask_dimension(r: Array, optional: bool = false, start: float = 0.0, reference: bool = false) -> void:
	var cmd := {"cmd": "sketch.constrain", "type": "distance", "a": r[0]}
	var value := 0.0
	var title := "Distance"
	var unit := "mm"
	var inner := false
	var k := ""
	for q: Dictionary in r:
		k += letter(q)
	match k:
		"L":
			title = "Width of the drawing" if view.texts.has(int(r[0]["geo"])) else "Length of the line"
			value = _line(r[0])[0].distance_to(_line(r[0])[1])
		"C":
			var circle: bool = view.types[int(r[0]["geo"])] == "circle"
			cmd["type"] = "diameter" if circle else "radius"
			title = "Diameter" if circle else "Radius"
			value = view.radius_of(int(r[0]["geo"])) * (2.0 if circle else 1.0)
		"LL":
			var a := angle_command(r[0], r[1])
			if a.is_empty() or a["value"] < 0.01 or a["value"] > 179.99:
				cmd["a"] = {"geo": r[0]["geo"], "pos": 1}
				cmd["b"] = r[1]
				var l := _line(r[1])
				value = absf((_line(r[0])[0] - l[0]).cross((l[1] - l[0]).normalized()))
			else:
				cmd = a["cmd"]
				value = a["value"]
				inner = a["inner"]
				title = "Angle"
				unit = "\u00b0"
		"PP":
			cmd["b"] = r[1]
			value = (view.point_of(r[0]) as Vector2).distance_to(view.point_of(r[1]))
		"PL":
			cmd["b"] = r[1]
			var l := _line(r[1])
			value = absf((view.point_of(r[0]) as Vector2 - l[0]).cross((l[1] - l[0]).normalized()))
		"PC", "CL", "CC":
			var l := DimensionTypes.types(view, r)
			var t: String = "distance" if l.is_empty() else kinds.first(l)
			cmd = DimensionTypes.command(view, t, r)
			title = "Distance between the circles" if l.is_empty() else DimensionTypes.NAMES[t]
			value = DimensionTypes.value(view, t, r)
	if reference:
		cmd["reference"] = true
		if ui.exec(cmd).get("ok", false):
			ui.toast("The size is a reference. It shows the result.")
		selection.clear()
		_dirty = true
		return
	var done := func(e: String) -> void:
		cmd["expr"] = SketchView.INNER + e + ")" if inner else e
		_add_size(cmd)
	if start > 0.0:
		value = start
	if optional:
		ui.offer(title, U.expr(value), done, unit)
	else:
		ui.ask(title, U.expr(value), done, unit)
	selection.clear()
	_dirty = true

## Asks for the two radii of an ellipse, one after the other. The distance is from the centre to the end of the axis.
func _ask_ellipse(geo: int, optional: bool) -> void:
	var one := func(pos: int, then: Callable) -> void:
		var c := {"geo": geo, "pos": 3}
		var e := {"geo": geo, "pos": pos}
		if view.point_of(c) == null or view.point_of(e) == null:
			return
		var title := "First radius of the ellipse" if pos == 1 else "Second radius of the ellipse"
		var value := U.expr((view.point_of(c) as Vector2).distance_to(view.point_of(e)))
		var done := func(t: String) -> void:
			_add_size({"type": "distance", "a": c, "b": e, "expr": t})
			then.call()
		if optional:
			ui.offer(title, value, done)
		else:
			ui.ask(title, value, done)
	one.call(1, func() -> void: one.call(2, func() -> void: pass))
	selection.clear()
	_dirty = true

## Changes a dimension to a reference, or back. With selected elements, adds a reference for them.
func _reference() -> void:
	var k := _dimension_selected()
	if k.is_empty():
		var r := fit("dimension")
		if r.is_empty() or letter(r[0]) == "E" or view.texts.has(int(r[0]["geo"])):
			ui.toast("Select a dimension, a line, a circle or two elements first.", true)
		else:
			_ask_dimension(r, false, 0.0, true)
		return
	var on: bool = not k.get("reference", false)
	if ui.exec({"cmd": "sketch.reference", "constraint": k["id"], "on": on}).get("ok", false):
		ui.toast("The size is a reference. It shows the result." if on else "The size controls the sketch again.")

func edit_constraint(cid: int) -> bool:
	for k: Dictionary in view.data.get("constraints", []):
		if int(k["id"]) == cid and k["type"] in SketchView.DIMS:
			if k.get("reference", false):
				ui.toast("This size is a result. To change it, select it and push \"Reference\".")
				return true
			var form := view.formula(k)
			var e: String = form["value"]
			if _variable(e) != null:   # The dimension has a name: a new value changes the variable, so all sizes with it follow.
				ui.ask_live("Value of %s" % e, str(_variable(e)), func(t: String) -> Dictionary:
					return {"cmd": "var.set", "name": e, "expr": t}, DimensionTypes.unit(k["type"]))
				return true
			ui.ask("New value", e, func(t: String) -> void:
				ui.exec({"cmd": "sketch.set_value", "constraint": cid, "expr": form["pre"] + t + form["post"]}), DimensionTypes.unit(k["type"]))
			return true
	return false

## The text of the variable with this name, or null.
func _variable(n: String) -> Variant:
	for v: Dictionary in ui.state.get("variables", []):
		if v["name"] == n:
			return v["expr"]
	return null

## The selected dimension, or {}.
func _dimension_selected() -> Dictionary:
	if selection.size() == 1 and selection[0].has("constraint"):
		for k: Dictionary in view.data.get("constraints", []):
			if int(k["id"]) == selection[0]["constraint"] and k["type"] in SketchView.DIMS:
				return k
	return {}

## Gives a name to the selected dimension. The name is a variable, and the dimension uses it.
## If the dimension has a name, this changes the name in all sizes.
func name_dimension(start: String = "") -> void:
	var k := _dimension_selected()
	if k.is_empty():
		ui.toast("Select one dimension first.", true)
		return
	var cid := int(k["id"])
	var form := view.formula(k)
	var result: bool = k.get("reference", false)
	var e: String = str(k.get("name", "")) if result else str(form["value"])
	var old: bool = e != "" if result else _variable(e) != null
	var first: String = start if start != "" else e if old else ui.questions._free_variable("angle" if k["type"] == "angle" else "size")
	ui.ask("New name for %s" % e if old else "Name for the dimension %s" % (U.num(float(k["value"])) if result else e), first, func(n: String) -> void:
		if n == e:
			return
		if _variable(n) != null or ui.state.get("sizes", []).any(func(s: Dictionary) -> bool: return s["name"] == n):
			name_dimension(n)
			ui.toast("The name %s is in use. Type a different name." % n, true)
			return
		var ok: bool
		if result:
			ok = ui.exec({"cmd": "sketch.name_size", "constraint": cid, "name": n}).get("ok", false)
		elif old:
			ok = ui.exec({"cmd": "var.rename", "name": e, "new_name": n}).get("ok", false)
		else:
			ui.exec({"cmd": "group.begin", "name": "Name a dimension"}, true)
			ok = ui.exec({"cmd": "var.set", "name": n, "expr": e}).get("ok", false) \
				and ui.exec({"cmd": "sketch.set_value", "constraint": cid, "expr": form["pre"] + n + form["post"]}).get("ok", false)
			ui.exec({"cmd": "group.end"}, true)
		if ok:
			ui.toast("The name is %s. Later sketches and features can use it." % n if result else "The name is %s. Other sizes can use it." % n)
			selection.clear()
			_dirty = true, "", Callable(), true)

# --- Buttons ---

func _buttons(main: Variant, p: Vector2) -> void:
	if main.trigger_down and model.hover != null:
		hover = model.take()
		if hover == null:
			return
	if DRAW.has(tool):
		if not main.low:
			if tool == "polygon" and main.step.y != 0:
				sides = clampi(sides + main.step.y, 3, 24)
				ui.tick(0.3)
			if tool == "linear2d" and main.step.y != 0:
				copies = clampi(copies + main.step.y, 2, 100)
				ui.tick(0.3)
			if main.step.x != 0 and tool == "line" and _first != null and not placed.is_empty():
				_arc = not _arc   # In a chain of lines: the next part is a tangent arc, or a line again.
				ui.tick(0.3)
				ui.toast("Tangent arc" if _arc else "Line")
			elif main.step.x != 0 and placed.is_empty():
				for v: Array in VARIANTS:
					if v.has(tool):
						set_tool(v[posmod(v.find(tool) + main.step.x, v.size())])
						ui.toast(Actions.label(tool))
						break
		if main.trigger_down:
			_place(cursor)
			_use_spoken()
		elif main.click_down:
			next()
		return
	if tool == "select" and main.step.x != 0 and not main.low and not _drag:
		change_kind(signi(main.step.x))
	if tool == "select":
		if main.trigger_down:
			_press = hover
			_pressed = true
			_press_at = p
			_box = null
		if main.trigger_held and _pressed and _press == null and (_box != null or p.distance_to(_press_at) > _radius() * 2.0):
			_box = p
		if main.trigger_held and _press != null and _press.has("geo") and int(_press["geo"]) > 0:
			if not _drag and p.distance_to(_press_at) > _radius() * 0.8:
				_drag = true
				_drag_refs = _pulled_together()
				_grab = (view.point_of(_point_ref(_press)) as Vector2) - _press_at
				ui.exec({"cmd": "group.begin", "name": "Move"}, true)
				free_pull.start(_drag_refs if not _drag_refs.is_empty() else [_point_ref(_press) if _pulls_point() else _press])
			if _drag and _drag_refs.is_empty():
				var c := {"cmd": "sketch.drag", "to": U.arr(_on_axis(cursor["p"] if _pulls_point() else p, _press_at)), "live": true}
				c.merge(_point_ref(_press) if _pulls_point() else _press)
				ui.exec(c, true)
			elif _drag:   # Measure from the present position. Thus the curves come back to the hand after a constraint stopped them.
				var d: Vector2 = _on_axis(p, _press_at) + _grab - (view.point_of(_point_ref(_press)) as Vector2)
				if d.length() > 1e-6:
					ui.exec({"cmd": "sketch.drag", "refs": _drag_refs, "delta": U.arr(d), "live": true}, true)
		if main.trigger_up:
			_end_press()
		return
	if not _dim.is_empty():
		if main.step.x != 0 and not main.low:
			_next_kind(_dim_kind(p), signi(main.step.x))
			ui.tick(0.3)
		if main.trigger_down or main.click_down:
			_ask_distance(_dim_kind(p), _dim)
		return
	if tool == "fit_scan":
		_fit_scan(main, p)
		return
	if GuideTool.TOOLS.has(tool):
		if main.step != Vector2i.ZERO and not main.low:
			guides.step(Vector2i(main.step))
		elif main.trigger_down:
			guides.click(hover, p)
		return
	if TouchTool.TOOLS.has(tool):
		if main.step.x != 0 and not main.low:
			touch.next(signi(main.step.x))
		elif main.trigger_down:
			touch.click(hover, p)
		return
	if tool == "complete_sketch":
		if main.step.x != 0 and not main.low:
			complete.next(signi(main.step.x))
		elif main.trigger_down:
			complete.keep()
		return
	if tool == "picture_sizes":
		if main.trigger_down:
			ui.photo.sizes.click(p, _radius() * 2.0)
			ui.tick(0.3)
		return
	if tool == "picture_part":
		if main.trigger_down:
			ui.photo.part.click(p, _radius() * 2.0)
			ui.tick(0.3)
		elif main.click_down:
			_last_ids = ui.photo.part.copy()
			_last_tool = tool
			_dirty = true
		return
	if tool == "picture_edges":
		if main.trigger_down or main.click_down:
			copy_edge(p, main.click_down)
		return
	if tool in CUTS and main.step.x != 0 and not main.low:
		set_tool(CUTS[posmod(CUTS.find(tool) + signi(main.step.x), CUTS.size())])
		ui.toast(Actions.label(tool))
		ui.tick(0.3)
		return
	if not main.trigger_down:
		return
	if tool == "project":
		if _edge != null:
			ui.tick(0.5)
			copy_model(_edge)
	elif tool in CUTS:
		if hover != null and int(hover["geo"]) > 0:
			cut(int(hover["geo"]), p)
	elif tool == "spline_points":
		if hover != null and view.types.get(int(hover.get("geo", 0))) == "spline":
			ui.tick(0.5)
			if int(hover["pos"]) > 0:
				ui.exec({"cmd": "sketch.remove_point", "geo": hover["geo"], "pos": hover["pos"]})
			else:
				ui.exec({"cmd": "sketch.add_point", "geo": hover["geo"], "point": U.arr(p)})
	elif tool == "mirror2d":
		if hover != null and letter(hover) == "L":
			if ui.exec({"cmd": "sketch.mirror", "ids": _geos().filter(func(g: int) -> bool: return g != int(hover["geo"])), "axis": hover}).get("ok", false):
				set_tool("select")
				selection.clear()
	elif tool == "polar2d":
		if hover != null and letter(hover) == "P":
			var c: Variant = view.point_of(hover)
			var g := _geos()
			ui.ask("Number of copies, with the first", "6", func(e: String) -> void:
				var n: Dictionary = ui.exec({"cmd": "eval", "expr": e})
				if n.get("ok", false):
					ui.exec({"cmd": "sketch.polar", "ids": g, "center": U.arr(c), "count": roundi(n["value"]), "angle": 360}), "")
			set_tool("select")
			selection.clear()
	elif FITS.has(tool):
		if hover == null:
			var o := fit(tool)
			if not o.is_empty():
				_apply(tool, o)
			return
		_toggle(hover)
		if not _can_grow(tool):
			selection = [hover]
		var o := fit(tool)
		if o.is_empty():
			ui.tick(0.4)
		elif tool != "dimension" or selection.size() == 2:   # One line can also start a pair.
			_apply(tool, o)

## Copies an edge, a corner or all edges of a face into the sketch. h: the result of edge_at()
func copy_model(h: Dictionary) -> void:
	var c := {"cmd": "sketch.project", "body": h["body"]}
	if h["kind"] == "corner":
		c["corners"] = [U.arr3(h["p"])]
	elif h["kind"] == "face":
		c["face"] = h["n"]
	else:
		c["edges"] = [h["n"]]
	var ids: Array = ui.exec(c).get("ids", [])
	if h["kind"] == "face" and not ids.is_empty():
		selection.assign(ids.map(func(g: Variant) -> Dictionary: return {"geo": int(g), "pos": 0}))
		ui.toast("%d lines from the face. They follow the solid." % ids.size())
		_dirty = true

## Makes a curve of the sketch from the edge of the picture at this point. full: also from all edges that are connected to it
func copy_edge(p: Vector2, full: bool) -> void:
	var i: int = ui.photo.edge_at(p, _radius() * 2.0)
	if i < 0:
		ui.toast("There is no edge here. Point to an orange line." if ui.photo.has_edges() else "Wait for the edges of the picture.", true)
		return
	var ids: Array = ui.photo.copy(ui.photo.outline(i) if full else PackedInt32Array([i]))
	if ids.is_empty():
		return
	ui.tick(0.5)
	_last_ids = ids
	_last_tool = tool
	_dirty = true
	if full:
		ui.toast("Copied: %d edge%s. %s" % [ids.size(), "" if ids.size() == 1 else "s", "The shape is closed." if view.closed else "The shape is open."])

## Shows the shape in the points of the scan below the pointer. The trigger adds it to the sketch.
func _fit_scan(main: Variant, p: Vector2) -> void:
	if main.step.x != 0:
		var l := ["line", "circle", "arc"]
		_shape = l[posmod(l.find(_shape) + main.step.x, 3)]
		_found_at = Vector2.INF
		_found_t = 0.0
		ui.toast(_shape.capitalize())
		ui.tick(0.3)
	# This calculation needs some milliseconds. Do it only after a movement, and not in each frame.
	if main.trigger_down or (_clock > _found_t and p.distance_to(_found_at) > _w * 2.0):
		_found_t = _clock + 0.1
		_found_at = p
		_found = ui.scan.find_shape(p, _shape, _radius() * 2.0)
	if not main.trigger_down:
		return
	if _found.is_empty():
		ui.toast("There is no %s here. Point to the points of the scan." % _shape if ui.scan.below() else "There are no points of a scan near this sketch.", true)
		return
	var f := _found
	var cmd := {"cmd": "sketch.add", "kind": {"line": "line", "circle": "circle", "arc": "arc_center"}[_shape]}
	var at: Array = [f["a"], f["b"]]
	if _shape == "circle":
		at = [f["center"], (f["center"] as Vector2) + Vector2(f["radius"], 0)]
	elif _shape == "arc":
		at.push_front(f["center"])
	cmd["points"] = at.map(func(q: Vector2) -> Array: return U.arr(q))
	ui.exec({"cmd": "group.begin", "name": Actions.label(tool)}, true)
	var r: Dictionary = ui.exec(cmd)
	var ids: Array = r.get("ids", [])
	if not ids.is_empty() and f.has("level"):
		ui.sync()
		if not _has_constraint(f["level"], int(ids[0])):
			ui.exec({"cmd": "sketch.constrain", "type": f["level"], "a": {"geo": int(ids[0]), "pos": 0}}, true)
	ui.exec({"cmd": "group.end"}, true)
	if ids.is_empty():
		return
	ui.tick(0.5)
	_last_ids = ids
	_last_tool = tool
	_found = {}
	ui.sync()
	# The ends of a line or an arc are less accurate than its position.
	var g := {"geo": int(ids[0]), "pos": 0}
	var v: float = _length(g) if _shape == "line" else f["radius"] * (2.0 if _shape == "circle" else 1.0)
	var error: float = maxf(2.0 * f["rms"], v * 0.003) + (float(ui.scan.state.get("spacing", 0.0)) if _shape == "line" else 0.0)
	_ask_dimension([g], true, ui.scan.usual(v, error))

## The point of an element that follows the hand. For a curve it is the start, or the center of a circle.
func _point_ref(ref: Dictionary) -> Dictionary:
	var pos := int(ref["pos"])
	return {"geo": int(ref["geo"]), "pos": pos if pos > 0 else 3 if view.types.get(int(ref["geo"])) == "circle" else 1}

## Gives true while the user pulls one point. Then it can connect to a different point or curve.
func _pulls_point() -> bool:
	return _drag and _drag_refs.is_empty() and _press != null and (int(_press["pos"]) > 0 or view.types.get(int(_press["geo"])) == "point")

## The elements that move together: the full selection if the pulled element is a part of it, or one line, spline or ellipse.
## The list is empty for one point, and for the edge of a circle or an arc, which changes the radius.
func _pulled_together() -> Array[Dictionary]:
	var g := int(_press["geo"])
	if selection.size() > 1 and selection.any(func(s: Dictionary) -> bool: return int(s.get("geo", 0)) == g and int(s["pos"]) in [0, int(_press["pos"])]):
		return selection.filter(func(s: Dictionary) -> bool: return int(s.get("geo", 0)) > 0)
	if int(_press["pos"]) == 0 and view.types.get(g) in ["line", "spline", "ellipse"]:
		return [{"geo": g, "pos": 0}]
	return []

func _end_press() -> void:
	if _drag:
		var to := _on_axis(cursor["p"], _press_at)
		if _pulls_point() and cursor["ref"] != null and to.distance_to(cursor["p"]) < 1e-6:
			var c := {"cmd": "sketch.drag", "to": U.arr(to), "ref": cursor["ref"]}
			c.merge(_point_ref(_press))
			if ui.exec(c, true).get("ok", false):
				ui.tick(0.5)
		free_pull.finish(_precise)
		ui.exec({"cmd": "group.end"}, true)
	elif tool == "select" and _pressed:
		if _box != null:
			var r := Rect2(_press_at, Vector2.ZERO).expand(_box)
			_select(view.lines.keys().filter(func(g: int) -> bool: return not (view.lines[g] as PackedVector2Array).is_empty() and (not view.texts.has(g) or r.encloses(view.boxes[g])) and Array(view.lines[g]).all(func(q: Vector2) -> bool: return r.has_point(q))))
		elif _press == null:
			if not selection.is_empty():
				selection.clear()
				_dirty = true
		elif _press.has("constraint") and selection.has(_press) and edit_constraint(_press["constraint"]):
			pass   # The second selection of a dimension opens the number pad.
		elif _press == _pull_ref and _clock - _pull_t < 0.45 and int(_press.get("geo", 0)) > 0 and int(_press["pos"]) == 0:
			_select(_chain(int(_press["geo"])))
		else:
			_toggle(_press)
			ui.tick(0.4)
		_pull_t = _clock
		_pull_ref = _press if _press != null else {}
	_box = null
	_drag = false
	_press = null
	_pressed = false

## The function that opens the number pad for the number that the user can change now. It is not valid if there is no number.
func number_field() -> Callable:
	if tool == "select":   # The dimension below the pointer, or the selected one
		var cid: int = int(hover["constraint"]) if hover != null and hover.has("constraint") else int(_dimension_selected().get("id", 0))
		for k: Dictionary in view.data.get("constraints", []):
			if int(k["id"]) == cid and k["type"] in SketchView.DIMS:
				return edit_constraint.bind(cid)
		var r := fit("dimension")   # The selected elements get a new dimension. An axis has no length.
		if r.is_empty() or (r.size() == 1 and int(r[0]["geo"]) < 0):
			return Callable()
		if r.size() == 1:   # A line or a circle that has its dimension
			for k: Dictionary in view.data.get("constraints", []):
				if k["type"] in ["distance", "diameter", "radius"] and not k.get("reference", false) and int(k.get("b", {}).get("geo", 0)) == 0 and int(k["a"]["geo"]) == int(r[0]["geo"]):
					return edit_constraint.bind(int(k["id"]))
		return _ask_dimension.bind(r)
	if not _dim.is_empty():
		return func() -> void: _ask_distance(_dim_kind(cursor["p"]), _dim)
	if tool == "picture_sizes":   # The number of a size in the picture, below the pointer
		var n: int = ui.photo.sizes.label_at(cursor["p"], _radius() * 2.0) if not cursor.is_empty() and ui.photo.sizes.from == null else -1
		return ui.photo.sizes.ask.bind(n) if n >= 0 else Callable()
	if tool == "polygon":   # The thumbstick changes these two numbers.
		return _ask_number.bind("Number of sides", "sides", 3, 24)
	if tool == "divide":
		return _ask_number.bind("Number of points", "divisions", 2, 100)
	if tool == "linear2d" and placed.is_empty():
		return _ask_number.bind("Number of copies, with the first", "copies", 2, 100)
	if not DRAW.has(tool) or tool == "spline":
		return Callable()
	if placed.is_empty():
		if _last_ids.is_empty() or not view.lines.has(int(_last_ids[0])):
			return Callable()
		return _size_of_last if is_text(int(_last_ids[0])) or letter({"geo": int(_last_ids[0]), "pos": 0}) in ["E", "L", "C"] else Callable()
	if TYPED.get(tool, [1]).has(placed.size()):
		return next
	return Callable()

## Asks for the number of sides or copies. field is the variable of this script.
func _ask_number(title: String, field: String, least: int, most: int) -> void:
	ui.ask(title, str(get(field)), func(e: String) -> void:
		var v := _value(e)
		if v != roundf(v) or v < least or v > most:
			ui.toast("Type a whole number from %d to %d." % [least, most], true)
		else:
			set(field, int(v)), "")

## Thumbstick push. It completes a spline, or it opens the number pad for the size.
func next() -> void:
	if tool == "spline":
		if placed.size() >= 2:
			_commit()
		return
	if placed.is_empty():
		_size_of_last()
		return
	if tool == "turn2d":   # The centre is sufficient if the user types the angle.
		var angle := _turn_angle()
		ui.ask("Angle. A positive value turns to the left.", U.num(angle, 3) if absf(angle) > 1e-3 else "90", _turn, "\u00b0")
		return
	if tool == "scale2d":
		var o: Vector2 = placed[0]["p"]
		ui.ask("Factor. 2 is two times larger.", "2", func(e: String) -> void: _scale(o, {"factor": e}), "")
		return
	var a: Vector2 = placed[-1]["p"]
	var c: Vector2 = cursor["p"]
	var d := (c - a).normalized() if c.distance_to(a) > 1e-6 else Vector2.RIGHT
	if tool == "line" and _arc:
		var t := _tip_direction()
		var side := absf(t.cross(d))
		if side < 1e-3:
			ui.toast("Move the pointer to the side of the last line first.", true)
			return
		# The chord of the arc is 2 * radius * sine of its angle to the tangent.
		ui.ask("Radius", U.expr(a.distance_to(c) / (2.0 * side)), func(e: String) -> void: _sized(e, func(v: float) -> Vector2: return a + d * v * 2.0 * side, [["radius", 0]]))
		return
	match tool:
		"line":
			ui.ask("Length of the line", U.expr(a.distance_to(c)), func(e: String) -> void: _sized(e, func(v: float) -> Vector2: return a + d * v, [["distance", 0]]))
		"linear2d", "copy2d":
			ui.ask("Distance between copies" if tool == "linear2d" else "Distance", U.expr(a.distance_to(c)), func(e: String) -> void:
				var v := _value(e)
				if v <= 0.0:
					ui.toast("The size must be more than 0.", true)
				elif not placed.is_empty() and tool in COPIES:
					_copy(a + d * v, null, e))
		"circle":
			ui.ask("Diameter", U.expr(a.distance_to(c) * 2.0), func(e: String) -> void: _sized(e, func(v: float) -> Vector2: return a + d * v * 0.5, [["diameter", 0]]))
		"text":
			if _text.is_empty():
				return
			var m: float = _text["ratio"]
			ui.ask("Height of the letters", U.expr(a.distance_to(c) / m), func(e: String) -> void: _sized(e, func(v: float) -> Vector2: return a + d * v * m, [["distance", 0, _height("(" + e, m)]]))
		"slot":
			if placed.size() == 1:
				ui.ask("Distance between the centres", U.expr(a.distance_to(c)), func(e: String) -> void: _typed_point(e, func(v: float) -> Vector2: return a + d * v, ["distance", 0, e]))
			else:
				var n := (a - placed[0]["p"] as Vector2).normalized().orthogonal()
				ui.ask("Width of the slot", U.expr(U.seg_nearest(placed[0]["p"], a, c).distance_to(c) * 2.0), func(e: String) -> void: _typed_point(e, func(v: float) -> Vector2: return a + n * v * 0.5, ["radius", 1, "(%s)/2" % e]))
		"rect3":
			if placed.size() == 1:
				ui.ask("Length of the first side", U.expr(a.distance_to(c)), func(e: String) -> void: _typed_point(e, func(v: float) -> Vector2: return a + d * v, ["distance", 0, e]))
			else:
				var n := (a - placed[0]["p"] as Vector2).normalized().orthogonal()
				var w := n.dot(c - a)
				ui.ask("Width", U.expr(absf(w)), func(e: String) -> void: _typed_point(e, func(v: float) -> Vector2: return a + n * v * (1.0 if w >= 0.0 else -1.0), ["distance", 1, e]))
		"arc_slot":
			var o: Vector2 = placed[0]["p"]
			if placed.size() == 1:
				ui.ask("Radius of the curve", U.expr(o.distance_to(c)), func(e: String) -> void: _typed_point(e, func(v: float) -> Vector2: return o + d * v, ["distance", 0, e, 3, 3]))
			elif placed.size() == 2:
				ui.ask("Angle. A positive value turns to the left.", U.num(rad_to_deg(_swept), 1) if absf(_swept) > 1e-3 else "90", _typed_turn, "\u00b0")
			else:
				ui.ask("Width of the slot", U.expr(_arc_slot_width(c) * 2.0), func(e: String) -> void: _typed_point(e, func(v: float) -> Vector2: return o + (placed[1]["p"] - o as Vector2) * (1.0 + v * 0.5 / (placed[1]["p"] - o as Vector2).length()), ["radius", 1, "(%s)/2" % e]))
		"arc_center":
			if placed.size() == 2:
				ui.ask("Angle. A positive value turns to the left.", U.num(rad_to_deg(_swept), 1) if absf(_swept) > 1e-3 else "90", _typed_turn, "\u00b0")
		"rect", "rect_center":
			var k := 0.5 if tool == "rect_center" else 1.0
			ui.ask("Width", U.expr(absf(c.x - a.x) / k), func(w: String) -> void:
				ui.ask("Height", U.expr(absf(c.y - a.y) / k), func(h: String) -> void:
					var y := _value(h)
					if y > 0.0:
						_sized(w, func(v: float) -> Vector2: return a + Vector2(v * (1 if c.x >= a.x else -1), y * (1 if c.y >= a.y else -1)) * k, [["distance", 0], ["distance", 1, h]])))

## Sets the next point of the shape from a typed size. dimension: type, number of the curve, text, and for a distance between two centres the position and the second curve.
func _typed_point(e: String, at: Callable, dimension: Array) -> void:
	var v := _value(e)
	if v <= 0.0:
		ui.toast("The size must be more than 0.", true)
	elif not placed.is_empty():
		_typed = true
		_place({"p": at.call(v), "ref": null, "kind": 0, "sizes": [dimension]})
		_typed = false

## Sets the end of an arc or of a curved slot from an angle.
func _typed_turn(e: String) -> void:
	var r: Dictionary = ui.exec({"cmd": "eval", "expr": e})
	if not r.get("ok", false) or placed.size() != 2 or not tool in TURNS:
		return
	var v := float(r["value"])
	if absf(v) < 0.1 or absf(v) >= 360.0:
		ui.toast("Use an angle between 0 and 360 degrees.", true)
		return
	_swept = deg_to_rad(v)
	var o: Vector2 = placed[0]["p"]
	_place({"p": o + (placed[1]["p"] - o as Vector2).rotated(_swept), "ref": null, "kind": 0})

## Half of the width of the curved slot, if its edge goes through p.
func _arc_slot_width(p: Vector2) -> float:
	var o: Vector2 = placed[0]["p"]
	var a: Vector2 = placed[1]["p"] - o
	var turn := a.angle_to(p - o)
	if fposmod(turn * signf(_swept), TAU) <= absf(_swept):
		return absf(p.distance_to(o) - a.length())
	return minf(p.distance_to(o + a), p.distance_to(o + a.rotated(_swept)))

## The user set the start of a shape and said its size before. Make the shape in the direction of +X.
func _use_spoken() -> void:
	if spoken == "" or placed.size() != 1 or not SPOKEN_SIZE.has(tool):
		return
	var l := [{"name": "", "expr": spoken}]
	if spoken2 != "":
		l.append({"name": "angle" if tool == "line" else "", "expr": spoken2})
	spoken = ""
	spoken2 = ""
	cursor = {"p": placed[0]["p"], "ref": null, "kind": 0}   # No direction from the pointer: the shape goes to +X.
	use_sizes(l)
	if tool == "slot" and placed.size() == 2:
		next()   # It asks for the width.

## The names of the sizes that the user can say for the shape in progress, in the usual sequence. See sketch_sizes.gd.
func size_names() -> Array:
	return _sizes.names()

## True if the open number pad belongs to the shape in progress.
func size_pad() -> bool:
	return not size_names().is_empty()

## Tells the user which sizes to say. Empty if no shape is in progress.
func size_hint() -> String:
	return _sizes.hint()

## Uses spoken sizes for the shape in progress: a list of {name, expr}. The name can be empty. Gives false if the shape cannot use them.
func use_sizes(list: Array) -> bool:
	return _sizes.use(list)

func _value(e: String) -> float:
	var r: Dictionary = ui.exec({"cmd": "eval", "expr": e})
	return float(r.get("value", 0.0)) if r.get("ok", false) else 0.0

func _sized(e: String, at: Callable, dims: Array) -> void:
	var v := _value(e)
	if v <= 0.0:
		ui.toast("The size must be more than 0.", true)
		return
	_typed = true
	ui.exec({"cmd": "group.begin", "name": Actions.label(tool)}, true)
	var level: int = cursor["kind"] if cursor["kind"] in [HORIZONTAL, VERTICAL] else 0
	var c := {"p": at.call(v), "ref": null, "kind": level}
	if tool == "line" and not _arc and cursor.has("guide"):   # The line stays parallel or perpendicular.
		c["guide"] = cursor["guide"]
	_last_ids = []   # If the core refuses the shape, the sizes must not go to the shape before it.
	_place(c)
	for k: Array in dims:
		if _last_ids.size() > k[1]:
			ui.exec({"cmd": "sketch.constrain", "type": k[0], "a": {"geo": int(_last_ids[k[1]]), "pos": 0}, "expr": k[2] if k.size() > 2 else e})
	ui.exec({"cmd": "group.end"}, true)
	_typed = false

## Asks for the size of the shape that the user completed. The user can ignore this.
func _offer_size() -> void:
	if _typed or spoken != "" or _last_ids.is_empty():
		return
	var g := {"geo": int(_last_ids[0]), "pos": 0}
	if _last_tool in ["line", "circle", "circle3", "arc3", "arc_center"]:
		_ask_dimension([g], true)
	elif _last_tool == "text":
		_ask_height(int(_last_ids[0]), true)
	elif _last_tool == "ellipse":
		_ask_ellipse(int(_last_ids[0]), true)
	elif _last_tool in ["slot", "arc_slot"] and _last_ids.size() > 1:
		var end := {"geo": int(_last_ids[1]), "pos": 0}
		ui.offer("Width of the slot", U.expr(view.radius_of(end["geo"]) * 2.0), func(e: String) -> void: _add_size({"type": "radius", "a": end, "expr": "(%s)/2" % e}))
	elif _last_tool in ["rect", "rect_center", "rect3"] and _last_ids.size() > 1:
		var h := {"geo": int(_last_ids[1]), "pos": 0}
		ui.offer("Width", U.expr(_length(g)), func(e: String) -> void:
			_add_size({"type": "distance", "a": g, "expr": e})
			if view.lines.has(h["geo"]):
				ui.offer("Height", U.expr(_length(h)), func(t: String) -> void:
					_add_size({"type": "distance", "a": h, "expr": t})))

func _length(r: Dictionary) -> float:
	return _line(r)[0].distance_to(_line(r)[1])

func _size_of_last() -> void:
	if _last_ids.is_empty() or not view.lines.has(int(_last_ids[0])):
		return
	if letter({"geo": int(_last_ids[0]), "pos": 0}) == "E":
		_ask_ellipse(int(_last_ids[0]), false)
	elif is_text(int(_last_ids[0])):
		_ask_height(int(_last_ids[0]), false)
	elif letter({"geo": int(_last_ids[0]), "pos": 0}) in ["L", "C"]:
		_ask_dimension([{"geo": int(_last_ids[0]), "pos": 0}])

func _place(c: Dictionary) -> void:
	if not placed.is_empty() and (c["p"] as Vector2).distance_to(placed[-1]["p"]) < 1e-3:   # The core cannot use two points at the same position.
		return
	ui.tick(0.5)
	if tool == "turn2d" and placed.size() == 2:
		_turn(U.num(_turn_angle(), 6))
		return
	if tool in COPIES and tool != "turn2d" and placed.size() == 1:
		_copy(c["p"], c["ref"])
		return
	placed.append(c.duplicate())
	if placed.size() == 2:
		_swept = 0.0
	elif placed.size() == 3 and tool in TURNS:   # The position can be a typed one.
		var o: Vector2 = placed[0]["p"]
		var turn := (placed[1]["p"] - o as Vector2).angle_to(c["p"] - o)
		_swept = turn + TAU * roundf((_swept - turn) / TAU)
	if tool != "spline" and placed.size() >= (DRAW[tool] as Array).size():
		_commit()
	elif tool == "spline" and placed.size() > 3 and (c["p"] as Vector2).distance_to(placed[0]["p"]) < 1e-3:
		placed[-1]["p"] = placed[0]["p"]
		placed[-1]["ref"] = null
		_commit()

## Makes the copies for "Line pattern" and "Copy". to is the position of the first copy. typed is the distance that the user typed.
func _copy(to: Vector2, ref: Variant, typed: String = "") -> void:
	var g := _geos()
	var step: Vector2 = to - placed[0]["p"]
	if g.is_empty() or step.length() < 1e-6:
		return
	if tool == "copy2d":   # The tool stays on, for the next copy.
		var c := {"cmd": "sketch.copy", "ids": g, "delta": U.arr(step), "ref": ref}
		if placed[0]["ref"] is Dictionary and placed[0]["ref"].has("geo"):
			c["base"] = {"geo": int(placed[0]["ref"]["geo"]), "pos": int(placed[0]["ref"].get("pos", 0))}
		ui.exec(c)
		_dirty = true
		return
	var e := typed if typed != "" else U.expr(step.length())
	var ok: bool = ui.exec({"cmd": "sketch.linear", "ids": g, "step": U.arr(step), "count": copies, "distance": e}).get("ok", false)
	set_tool("select")
	selection.clear()
	if not ok or typed != "":
		return
	ui.sync()
	var k := {}   # The newest distance is the distance between the copies.
	for q: Dictionary in view.data.get("constraints", []):
		if q["type"] == "distance" and int(q["id"]) > int(k.get("id", 0)):
			k = q
	if not k.is_empty():
		ui.offer("Distance between copies", e, func(t: String) -> void: ui.exec({"cmd": "sketch.set_value", "constraint": int(k["id"]), "expr": t}))

## The angle from the second point to the pointer. Without a snap point, it is a full number of degrees.
func _turn_angle() -> float:
	if tool != "turn2d" or placed.size() < 2:
		return 0.0
	var c: Vector2 = placed[0]["p"]
	var v := rad_to_deg((placed[1]["p"] - c as Vector2).angle_to(cursor["p"] - c))
	return v if cursor["ref"] != null else roundf(v)

func _turn(angle: String) -> void:
	var g := _geos()
	if g.is_empty() or placed.is_empty() or tool != "turn2d":
		return
	if ui.exec({"cmd": "sketch.turn", "ids": g, "center": U.arr(placed[0]["p"]), "angle": angle}).get("ok", false):
		set_tool("select")   # The elements stay in the selection, for the next step.
	else:
		placed.resize(1)

## Trim, Extend or Split at a point of a curve.
func cut(geo: int, p: Vector2) -> void:
	var ok: bool = ui.exec({"cmd": "sketch." + tool.trim_suffix("2d"), "geo": geo, "point": U.arr(p)}).get("ok", false)
	if ok and tool == "split2d":   # The next step is a pull of the new point.
		ui.toast("Pull the new point to move it.")
		set_tool("select")

## Changes the size of the selected elements, or of all elements. how: factor, or from and distance.
func _scale(center: Vector2, how: Dictionary) -> void:
	if tool == "scale2d":
		set_tool("select")
	var cmd := {"cmd": "sketch.scale", "center": U.arr(center)}
	var g := _geos()
	if not g.is_empty():
		cmd["ids"] = g
	cmd.merge(how)
	if ui.exec(cmd).get("ok", false):
		_dirty = true
		ui.fit()   # The size on the display can be very different now.

func _has_constraint(t: String, geo: int) -> bool:
	return view.data.get("constraints", []).any(func(k: Dictionary) -> bool: return k["type"] == t and int(k["a"]["geo"]) == geo)

## The two points of the picture are complete.
func _fit_picture() -> void:
	if tool == "picture_corners":
		var l := placed.map(func(q: Dictionary) -> Vector2: return q["p"])
		set_tool("select")
		ui.photo.corners(l)
		return
	var cmd := {"cmd": "picture.fit", "sketch": ui.active, "how": ON_PICTURE[tool], "a": U.arr(placed[0]["p"]), "b": U.arr(placed[1]["p"])}
	var now: float = (placed[0]["p"] as Vector2).distance_to(placed[1]["p"])
	set_tool("select")
	if cmd["how"] != "size":
		ui.exec(cmd)
		return
	ui.ask("Distance between the two points", U.expr(now), func(e: String) -> void:
		cmd["distance"] = e
		if ui.exec(cmd).get("ok", false) and ui.active == cmd["sketch"]:
			ui.photo.has_scale())

func _commit() -> void:
	if ON_PICTURE.has(tool):
		_fit_picture()
		return
	if tool == "scale2d":
		var o: Vector2 = placed[0]["p"]
		var p: Vector2 = placed[1]["p"]
		placed.resize(1)   # If the user closes the pad, the centre stays.
		ui.ask("Real distance between the two points", U.expr(o.distance_to(p)), func(e: String) -> void: _scale(o, {"from": U.arr(p), "distance": e}))
		return
	if tool == "text" and _text.is_empty():   # The user closed the pad.
		set_tool("select")
		return
	var pts := placed.duplicate()
	var cmd := {"cmd": "sketch.add", "kind": tool}
	var arc := tool == "line" and _arc and _first != null and placed.size() == 2
	if arc:
		cmd["kind"] = "arc_tangent"
	if tool == "arc3":   # The user sets the end before the point on the arc.
		pts = [placed[0], placed[2], placed[1]]
	elif tool == "slot":
		pts = [placed[0], placed[1]]
		cmd["radius"] = U.num(maxf(0.01, U.seg_nearest(placed[0]["p"], placed[1]["p"], placed[2]["p"]).distance_to(placed[2]["p"])))
	elif tool == "arc_slot":
		pts = [placed[0], placed[1], placed[2]] if _swept >= 0.0 else [placed[0], placed[2], placed[1]]
		cmd["radius"] = U.num(maxf(0.01, _arc_slot_width(placed[3]["p"])))
	elif tool == "polygon":
		cmd["sides"] = sides
	elif tool == "text":
		cmd["text"] = _text["text"]
		cmd["outline"] = _text["outline"]
	elif tool == "arc_center":   # The core draws counterclockwise. Change the sequence for a clockwise arc.
		if _swept < 0.0:
			pts = [placed[0], placed[2], placed[1]]
	cmd["points"] = pts.map(func(q: Dictionary) -> Array: return U.arr(q["p"]))
	cmd["refs"] = pts.map(func(q: Dictionary) -> Variant: return q["ref"])
	var end: Dictionary = placed[-1]
	if tool == "line" and not arc and end.has("guide"):
		cmd["guide"] = end["guide"]
	ui.exec({"cmd": "group.begin", "name": Actions.label(tool)}, true)
	var r: Dictionary = ui.exec(cmd)
	var ok: bool = r.get("ok", false)
	if ok:
		_last_ids = r.get("ids", [])
		_last_tool = "arc3" if arc else tool
		if tool in ["line", "text"] and not arc and end["kind"] in [HORIZONTAL, VERTICAL] and not _last_ids.is_empty():
			var t := "horizontal" if end["kind"] == HORIZONTAL else "vertical"
			ui.sync()
			if not _has_constraint(t, int(_last_ids[0])):   # The core can add it too.
				ui.exec({"cmd": "sketch.constrain", "type": t, "a": {"geo": int(_last_ids[0]), "pos": 0}}, true)
	if ok:
		for q in placed:   # The sizes that the user typed
			for k: Array in q.get("sizes", []):
				if k[0] == "direction":
					_sizes.direct(int(_last_ids[k[1]]), k[2])
					continue
				var c := {"type": k[0], "a": {"geo": int(_last_ids[k[1]]), "pos": k[3] if k.size() > 3 else 0}, "expr": k[2]}
				if k.size() > 4:
					c["b"] = {"geo": int(_last_ids[k[4]]), "pos": k[5] if k.size() > 5 else k[3]}
				_add_size(c)
	ui.exec({"cmd": "group.end"}, true)
	if not ok:
		placed.pop_back()
		return
	var chain := tool == "line" and not _last_ids.is_empty()
	var tip_pos := 2
	if arc and chain:   # A clockwise arc has its end at the start point of the arc.
		ui.sync()
		var ps: Variant = view.point_of({"geo": int(_last_ids[0]), "pos": 1})
		var pe: Variant = view.point_of({"geo": int(_last_ids[0]), "pos": 2})
		if ps != null and pe != null and (ps as Vector2).distance_to(end["p"]) < (pe as Vector2).distance_to(end["p"]):
			tip_pos = 1
	_arc = false   # After the arc, the chain continues with a line.
	if chain and _first == null:
		_first = {"geo": int(_last_ids[0]), "pos": 1}
	placed.clear()
	if chain:
		# The chain stops when it comes back to its start.
		var e: Variant = end["ref"]
		var start: Variant = view.point_of(_first)
		var tip_at: Variant = view.point_of({"geo": int(_last_ids[0]), "pos": tip_pos})
		if (e != null and int(e["geo"]) == _first["geo"] and int(e["pos"]) == _first["pos"]) \
				or (start != null and tip_at != null and (start as Vector2).distance_to(tip_at) < 1e-5):
			_first = null
			ui.toast("The shape is closed.")
		else:
			var tip := {"geo": int(_last_ids[0]), "pos": tip_pos, "kind": 1}
			var q: Variant = view.point_of(tip)
			placed.append({"p": q if q != null else end["p"], "ref": tip, "kind": 1})
	_dirty = true
	if tool == "text":   # One text for each start of the tool.
		set_tool("select")
	_offer_size()

## B: goes back one step. Gives false if there is nothing to stop.
func back() -> bool:
	if not _dim.is_empty():
		_dim = []
		_dim_type = ""
		selection.clear()
		_dirty = true
		return true
	if not placed.is_empty():
		var chain := tool == "line"
		placed.pop_back()
		if chain:
			placed.clear()
			_first = null
			_arc = false
		_dirty = true
		return true
	if GuideTool.TOOLS.has(tool) and guides.back():
		return true
	if TouchTool.TOOLS.has(tool) and touch.back():
		return true
	if tool == "complete_sketch":
		complete.back()
		return true
	if (tool == "picture_sizes" and ui.photo.sizes.back()) or (tool == "picture_part" and ui.photo.part.back()):
		return true
	if tool != "select":
		set_tool("select")
		selection.clear()
		return true
	if not selection.is_empty():
		selection.clear()
		_dirty = true
		return true
	return false

func prompt() -> String:
	if DRAW.has(tool):
		var d: Array = DRAW[tool]
		if tool == "line" and _first != null and not placed.is_empty():
			if _arc:
				return "Tangent arc: Set the end of the arc. Thumbstick left or right: line again."
			return "Line: Set the end of the line. Thumbstick left or right: tangent arc."
		return "%s: %s" % [Actions.label(tool), d[mini(placed.size(), d.size() - 1)]]
	if not _dim.is_empty():
		if not DimensionTypes.types(view, _dim).is_empty():
			return "Dimension: %s. Thumbstick left or right: a different type. Pull the trigger." % _kind_name(_dim_kind(Vector2.ZERO)).to_lower()
		return "Dimension: move above, below or to the side of the points. Pull the trigger."
	if GuideTool.TOOLS.has(tool):
		return guides.prompt()
	if TouchTool.TOOLS.has(tool):
		return touch.prompt()
	if tool == "complete_sketch":
		return complete.prompt()
	if tool == "select":
		var k := _dimension_selected()
		if not k.is_empty() and DimensionTypes.others(view, k).size() > 1:
			return "%s. Thumbstick left or right: a different type of dimension." % DimensionTypes.NAMES[k["type"]]
		if not selection.is_empty():
			return "%d selected. The hand panel shows the commands that fit." % selection.size()
		return "Select an element, or pull it to move it. Hold B for the tools."
	return "%s: %s" % [Actions.label(tool), HOW.get(tool, "")]

# --- Preview ---

## The direction in which the last part of the chain leaves its end. The length is 1, or 0 if there is no last part.
func _tip_direction() -> Vector2:
	var tip: Variant = placed[0]["ref"] if not placed.is_empty() else null
	if tip == null or not view.lines.has(int(tip["geo"])):
		return Vector2.ZERO
	var g := int(tip["geo"])
	var end := int(tip["pos"]) == 2
	if view.types[g] == "arc":   # The line on the display has short straight parts, so it is not accurate.
		var r: Vector2 = view.point_of(tip) - view.point_of({"geo": g, "pos": 3})
		return (r.orthogonal() * (-1.0 if end else 1.0)).normalized()
	var l: PackedVector2Array = view.lines[g]
	return ((l[-1] - l[-2]) if end else (l[0] - l[1])).normalized()

## The arc from "a", the end of the last part of the chain, to "b" that is tangent there. Empty if there is no such arc.
func _tangent_arc(a: Vector2, b: Vector2) -> Dictionary:
	var t := _tip_direction()
	var d := b - a
	var side := t.cross(d)
	if t.length() < 1e-9 or d.length() < 1e-9 or absf(side) < 1e-6 * d.length() * t.length():
		return {}
	var n := -t.orthogonal()   # To the left
	if side < 0.0:
		n = -n
	var rr := d.length_squared() / (2.0 * absf(side) / t.length())
	var o := a + n * rr
	var a0 := (a - o).angle()
	var sweep := fposmod((b - o).angle() - a0, TAU)
	if Vector2.from_angle(a0).orthogonal().dot(t) > 0.0:   # The arc goes clockwise.
		sweep -= TAU
	return {"c": o, "r": rr, "a0": a0, "sweep": sweep}

func _draw_overlay(at: Variant) -> void:
	var r := U.Ribbons.new()
	var info := ""
	if at != null and DRAW.has(tool):
		var c: Vector2 = cursor["p"]
		var g := U.C_ACCENT
		var pts := placed.map(func(q: Dictionary) -> Vector2: return q["p"])
		for q: Vector2 in pts:
			r.dot(q, _w * 2.0, g)
		if not pts.is_empty():
			var a: Vector2 = pts[0]
			var b: Vector2 = pts[1] if pts.size() > 1 else c
			match tool:
				"line":
					var k := _tangent_arc(a, c) if _arc else {}
					if k.is_empty():
						r.seg(a, c, _w, g)
						info = "%s   %s\u00b0" % [U.length(a.distance_to(c), 2), U.num(rad_to_deg((c - a).angle()), 1)]
					else:
						r.path(U.arc_points(k["c"], k["r"], k["a0"], k["sweep"]), _w, g)
						info = "R %s" % U.length(k["r"], 2)
				"text":
					r.path(PackedVector2Array([a, c]), _w * 0.6, g, 0, true)
					if not _text.is_empty():
						for l in Letters.place(_text["polys"], a, c):
							r.path(l, _w, g)
						info = "Height %s" % U.length(a.distance_to(c) / _text["ratio"], 2)
				"rect", "rect_center":
					var o := a if tool == "rect" else a * 2.0 - c
					r.path(PackedVector2Array([o, Vector2(c.x, o.y), c, Vector2(o.x, c.y), o]), _w, g)
					info = "%s x %s" % [U.length(absf(c.x - o.x), 2), U.length(absf(c.y - o.y), 2)]
				"circle":
					r.path(U.arc_points(a, a.distance_to(c), 0, TAU), _w, g)
					r.seg(a, c, _w * 0.5, g)
					info = "Dia %s" % U.length(a.distance_to(c) * 2.0, 2)
				"rect3":
					if pts.size() < 2:
						r.seg(a, c, _w, g)
						info = "%s   %s\u00b0" % [U.length(a.distance_to(c), 2), U.num(rad_to_deg((c - a).angle()), 1)]
					else:
						var n := (b - a).normalized().orthogonal()
						var w := n * n.dot(c - b)
						r.path(PackedVector2Array([a, b, b + w, a + w, a]), _w, g)
						info = "%s x %s" % [U.length(a.distance_to(b), 2), U.length(w.length(), 2)]
				"arc_slot":
					r.path(PackedVector2Array([a, b]), _w * 0.6, g, 0, true)
					info = "R %s" % U.length(a.distance_to(b), 2)
					if pts.size() > 1:
						var from := (b - a).angle()
						r.path(U.arc_points(a, a.distance_to(b), from, _swept), _w * 0.6 if pts.size() > 2 else _w, g, 0, pts.size() > 2)
						info += "   %s\u00b0" % U.num(rad_to_deg(absf(_swept)), 1)
					if pts.size() > 2:
						var k := _arc_slot_width(c)
						var way := signf(_swept)
						var from := (b - a).angle()
						var l := U.arc_points(a, a.distance_to(b) + k, from, _swept)
						l.append_array(U.arc_points(a + (b - a).rotated(_swept), k, from + _swept, PI * way))
						l.append_array(U.arc_points(a, maxf(a.distance_to(b) - k, 0.0), from + _swept, -_swept))
						l.append_array(U.arc_points(b, k, from + PI, PI * way))
						var fits := k < a.distance_to(b)
						r.path(l, _w, g if fits else U.C_BAD)
						info = "Width %s" % U.length(k * 2.0, 2) if fits else "The width is too large"
				"polygon":
					var l := PackedVector2Array()
					for i in sides + 1:
						l.append(a + (c - a).rotated(TAU * i / sides))
					r.path(l, _w, g)
					info = "%d sides   R %s" % [sides, U.length(a.distance_to(c), 2)]
				"slot":
					var k := 0.0 if pts.size() < 2 else U.seg_nearest(a, b, c).distance_to(c)
					var s := (b - a).angle()
					if k > 0.0:
						var l := U.arc_points(a, k, s + PI / 2, PI)
						l.append_array(U.arc_points(b, k, s - PI / 2, PI))
						l.append(l[0])
						r.path(l, _w, g)
						info = "Width %s" % U.length(k * 2.0, 2)
					r.path(PackedVector2Array([a, b]), _w * 0.6, g, 0, true)
				"circle3":
					var k := U.circle3(a, b, c) if pts.size() == 2 else {}
					if k.is_empty():
						r.path(PackedVector2Array([a, c]), _w * 0.6, g, 0, true)
					else:
						r.path(U.arc_points(k["c"], k["r"], 0, TAU), _w, g)
						info = "Dia %s" % U.length(k["r"] * 2.0, 2)
				"ellipse":
					r.path(PackedVector2Array([a * 2.0 - b, b]), _w * 0.6, g, 0, true)
					info = "Radius %s" % U.length(a.distance_to(b), 2)
					if pts.size() == 2 and a.distance_to(b) > 1e-6:
						var x := b - a
						var k := absf(x.normalized().cross(c - a))
						var y := x.normalized().orthogonal() * k
						var l := PackedVector2Array()
						for i in 65:
							l.append(a + x * cos(TAU * i / 64.0) + y * sin(TAU * i / 64.0))
						r.path(l, _w, g)
						info = "Radius %s and %s" % [U.length(x.length(), 2), U.length(k, 2)]
				"arc3":
					var k := U.circle3(a, c, b) if pts.size() == 2 else {}
					if k.is_empty():
						r.path(PackedVector2Array([a, c]), _w * 0.6, g, 0, true)
					else:
						var a0 := (a - k["c"] as Vector2).angle()
						var s := fposmod((b - k["c"] as Vector2).angle() - a0, TAU)
						if fposmod((c - k["c"] as Vector2).angle() - a0, TAU) > s:
							s -= TAU
						r.path(U.arc_points(k["c"], k["r"], a0, s), _w, g)
						info = "R %s" % U.length(k["r"], 2)
				"arc_center":
					var k := a.distance_to(b)
					r.path(PackedVector2Array([a, b]), _w * 0.6, g, 0, true)
					if pts.size() == 2:
						var s := _swept
						r.path(U.arc_points(a, k, (b - a).angle(), s), _w, g)
						info = "R %s   %s\u00b0" % [U.length(k, 2), U.num(rad_to_deg(absf(s)), 1)]
				"spline":
					pts.append(c)
					var closes: bool = _can_close() and c.distance_to(a) < 1e-3
					r.path(U.spline_points(PackedVector2Array(pts), closes), _w, g)
					if closes:
						info = "Close the curve"
				"picture_size", "picture_move", "picture_level", "scale2d":
					r.path(PackedVector2Array([a, c]), _w * 0.6, U.C_SNAP, 0, true)
					info = "%s\u00b0" % U.num(rad_to_deg((c - a).angle()), 1) if tool == "picture_level" else U.length(a.distance_to(c), 2)
				"picture_corners":
					r.path(PackedVector2Array(pts + [c] + ([a] if pts.size() > 1 else [])), _w, U.C_SNAP)
				"linear2d", "copy2d":
					r.path(PackedVector2Array([a, c]), _w * 0.6, U.C_SNAP, 0, true)
					info = U.length(a.distance_to(c), 2)
					var n := 1 if tool == "copy2d" else copies - 1
					if tool == "linear2d":
						info += "   %d in total" % copies
					for i in n:
						if not _ghost(r, Transform2D(0.0, (c - a) * (i + 1)), n):
							break
				"turn2d":
					r.path(PackedVector2Array([b, a, c] if pts.size() == 2 else [a, c]), _w * 0.6, U.C_SNAP, 0, true)
					if pts.size() == 2:
						var v := _turn_angle()
						_ghost(r, Transform2D(0.0, a) * Transform2D(deg_to_rad(v), Vector2.ZERO) * Transform2D(0.0, -a), 1)
						info = "%s\u00b0" % U.num(v, 1)
		_draw_snaps(r, at)
	elif at != null and _pulls_point():
		_draw_snaps(r, at)
	elif at != null and tool == "project":
		var inv := view.transform.affine_inverse()
		if _edge != null and _edge["kind"] == "corner":
			var q: Vector3 = inv * (_edge["p"] as Vector3)
			r.ring(Vector2(q.x, q.y), _w * 4.5, _w * 1.2, U.C_ACCENT)
			info = "Corner"
		elif _edge != null:
			var face: bool = _edge["kind"] == "face"
			var edges: Array = ui.part.pick.edges_of(_edge["body"], _edge["n"]) if face else [_edge["n"]]
			for e: int in edges:
				var l := PackedVector2Array()
				for q: Vector3 in ui.cad.edge_points(_edge["body"], e):
					var z := inv * q
					l.append(Vector2(z.x, z.y))
				r.path(l, _w * 2.0, U.C_ACCENT)
			info = "All edges of the face" if face else ""
	elif at != null and tool == "picture_sizes":
		info = ui.photo.sizes.draw(r, at, _w, _radius() * 2.0)
	elif at != null and tool == "picture_part":
		info = ui.photo.part.draw(r, at, _w, _radius() * 2.0)
	elif at != null and tool == "picture_edges":
		r.ring(at, _w * 3.0, _w * 0.8, U.C_ACCENT)
		var i: int = ui.photo.edge_at(at, _radius() * 2.0)
		if i >= 0:
			var full: PackedInt32Array = ui.photo.outline(i)
			for l: PackedVector2Array in ui.photo.lines(full):
				r.path(l, _w, Color(U.C_SNAP, 0.55))
			r.path(ui.photo.lines(PackedInt32Array([i]))[0], _w * 1.8, U.C_ACCENT)
			info = "Push the thumbstick in: all %d edges" % full.size() if full.size() > 1 else ""
	elif at != null and GuideTool.TOOLS.has(tool):
		if hover != null and view.lines.has(int(hover["geo"])):
			r.path(view.lines[int(hover["geo"])], _w * 1.8, U.C_SNAP)
		info = guides.draw(r, _w, hover, at)
	elif at != null and TouchTool.TOOLS.has(tool):
		info = touch.draw(r, _w)
		if hover != null and view.lines.has(int(hover["geo"])) and touch.list.is_empty():
			r.path(view.lines[int(hover["geo"])], _w * 1.8, U.C_SNAP)
	elif at != null and tool == "fit_scan":
		r.ring(at, _w * 3.0, _w * 0.8, U.C_ACCENT)
		if not _found.is_empty():
			if _shape == "line":
				r.seg(_found["a"], _found["b"], _w * 1.4, U.C_ACCENT)
				info = U.length((_found["a"] as Vector2).distance_to(_found["b"]), 2)
			else:
				r.path(U.arc_points(_found["center"], _found["radius"], _found["start"] if _shape == "arc" else 0.0, _found["span"] if _shape == "arc" else TAU), _w * 1.4, U.C_ACCENT)
				r.dot(_found["center"], _w * 1.5, U.C_ACCENT)
				info = ("Dia %s" if _shape == "circle" else "R %s") % U.length(_found["radius"] * (2.0 if _shape == "circle" else 1.0), 2)
			info += "   error %s" % U.length(_found["rms"], 3)
	elif at != null and not _dim.is_empty():
		var k := _dim_kind(at)
		var refs: Array[Dictionary] = []
		refs.assign(_dim)
		if not DimensionTypes.types(view, _dim).is_empty():
			refs.assign(DimensionTypes.refs(view, k, _dim))
		var c := view._dimension(r, k, refs, _w * 1.4, U.C_ACCENT)
		info = "%s %s" % [_kind_name(k), U.length(_dim_value(k, _dim), 2) if DimensionTypes.unit(k) == "mm" else U.num(_dim_value(k, _dim), 2) + "\u00b0"]
		r.dot(c, _w * 1.5, U.C_ACCENT)
	elif at != null and _box != null:
		var b := Rect2(_press_at, Vector2.ZERO).expand(at)
		r.path(PackedVector2Array([b.position, Vector2(b.end.x, b.position.y), b.end, Vector2(b.position.x, b.end.y), b.position]), _w, U.C_SNAP, 0, true)
	elif at != null:
		r.ring(at, _w * 3.0, _w * 0.8, U.C_ACCENT)
		if hover != null:
			if hover.has("constraint"):
				for t in view.tags:
					if t["id"] == hover["constraint"]:
						r.ring(t["p"], _w * 8.0, _w, U.C_ACCENT)
						info = t["text"]
			elif int(hover["pos"]) > 0:
				var q: Variant = view.point_of(hover)
				if q != null:
					r.ring(q, _w * 4.5, _w * 1.2, U.C_BAD if tool == "spline_points" else U.C_ACCENT)
				if tool == "spline_points":
					info = "Remove this point"
			elif int(hover["geo"]) < 0:
				var d := Vector2.RIGHT if hover["geo"] == -1 else Vector2.DOWN
				r.seg(d * -_w * 200, d * _w * 200, _w * 1.6, U.C_ACCENT)
			elif view.lines.has(hover["geo"]):
				for l: PackedVector2Array in [view.lines[hover["geo"]]] + (view.texts[hover["geo"]]["lines"] if view.texts.has(hover["geo"]) else []):
					r.path(l, _w * 1.8, U.C_BAD if tool == "trim" else U.C_ACCENT)
				if tool == "split2d":
					r.dot(U.poly_nearest(view.lines[hover["geo"]], at), _w * 2.6, U.C_SNAP)
					info = "New point"
				if tool == "spline_points":
					r.dot(U.poly_nearest(view.lines[hover["geo"]], at), _w * 2.6, U.C_SNAP)
					info = "Add a point"
			if tool == "extend" and int(hover.get("geo", 0)) > 0:   # The new part of the line
				var l: Array = ui.cad.exec({"cmd": "sketch.extension", "geo": hover["geo"], "point": U.arr(at)}).get("line", [])
				if l.size() > 1:
					r.path(PackedVector2Array(l.map(U.v2)), _w * 1.8, U.C_SNAP, 0, true)
				else:
					info = "No curve in this direction"
	if at != null and model.hover != null:
		info = model.draw(r, _w)
	view.overlay(r)
	var name := ""
	if cursor["kind"] != 0 and at != null and (DRAW.has(tool) or _pulls_point()):
		name = KIND_NAME.get(cursor["kind"], "") if cursor["kind"] != GRID or ui.main.low else ""
		if ui.main.low and hits.size() > 0:
			name = "%s  %d of %d  [%s]" % [name, _pick + 1, hits.size(), group]
	ui.show_info(view.to_global(Vector3(cursor["p"].x, cursor["p"].y, 0)) if at != null else null, info, name)

## Draws the selected elements at a new position. parts is the number of these previews. Gives false if there are too many points.
func _ghost(r: U.Ribbons, at: Transform2D, parts: int) -> bool:
	var most := 4000 / parts   # A preview of a very large selection shows only its first elements.
	for g: int in _geos():
		for l: PackedVector2Array in [view.lines.get(g, PackedVector2Array())] + (view.texts[g]["lines"] if view.texts.has(g) else []):
			most -= l.size()
			if most < 0:
				return parts > 1
			if l.size() > 1:
				r.path(at * l, _w, U.C_ACCENT)
	return true

func _draw_snaps(r: U.Ribbons, _at: Vector2) -> void:
	var c: Vector2 = cursor["p"]
	var k: int = cursor["kind"]
	if ui.main.low:   # Show each possible snap.
		for h in hits:
			r.ring(h["p"], _w * 2.6, _w * 0.7, Color(U.C_SNAP, 0.6))
	if c != null and cursor.has("guide") and view.lines.has(int(cursor["guide"].get("geo", 0))):
		r.path(view.lines[int(cursor["guide"]["geo"])], _w * 1.6, Color(U.C_SNAP, 0.55))
	if cursor.has("line"):
		r.path(PackedVector2Array(cursor["line"].map(U.v2)), _w * 1.6, Color(U.C_SNAP, 0.55))
	if k in [HORIZONTAL, VERTICAL, PARALLEL, SQUARE] and anchor() != null:
		var a: Vector2 = anchor()
		var d := (c - a).normalized()
		r.path(PackedVector2Array([a - d * _w * 40, c + d * _w * 60]), _w * 0.6, U.C_SNAP, 0, true)
	if k & (TANGENT | PERP | ON) and cursor["ref"] != null and view.lines.has(int(cursor["ref"]["geo"])):
		r.path(view.lines[int(cursor["ref"]["geo"])], _w * 1.6, Color(U.C_SNAP, 0.55))
	if k == 0 or k == GRID:
		r.seg(c - Vector2(_w * 6, 0), c + Vector2(_w * 6, 0), _w * 0.8, U.C_ACCENT)
		r.seg(c - Vector2(0, _w * 6), c + Vector2(0, _w * 6), _w * 0.8, U.C_ACCENT)
	else:
		r.ring(c, _w * 5.0, _w * 1.3, U.C_SNAP)
		r.dot(c, _w * 1.6, U.C_SNAP)
