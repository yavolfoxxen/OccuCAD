# SPDX-License-Identifier: LGPL-2.1-or-later
# The table of one feature: its sizes, its options and its buttons. Also the table of the screw sizes.
# For a new feature, add its rows to feature_rows(), its buttons to BUTTONS and press(), and its sizes to SIZES.
extends RefCounted

const U := preload("util.gd")
const PartEditor := preload("part_editor.gd")
const Actions := preload("actions.gd")
const Advice := preload("advice.gd")
const Keypad := preload("keypad.gd")
const FillTool := preload("fill_tool.gd")
const Choice := preload("surface_choice.gd")
const LidTool := preload("lid_tool.gd")
const HingeTool := preload("hinge_tool.gd")
const GridBoxTool := preload("grid_box_tool.gd")
const PostTool := preload("post_tool.gd")
const ScrewTool := preload("screw_tool.gd")
const DatumTool := preload("datum_tool.gd")
const GearTool := preload("gear_tool.gd")

## Sizes and options of a feature that the user can change in the history.
const SIZES := {"begin": "Start, from the sketch", "along": "Position between the two ends", "columns": "Cells in X", "rows": "Cells in Y", "units": "Height in units", "spaces_x": "Spaces in X", "spaces_y": "Spaces in Y", "floor": "Floor", "grid": "Size of one cell", "unit": "Height of one unit", "magnet_diameter": "Diameter of a magnet", "magnet_depth": "Depth of a magnet", "size": "Size of one shape", "depth": "Depth", "border": "Border", "lip": "Height of the edge", "clip_width": "Width of a clip", "clip_length": "Length of a clip", "clip_thickness": "Thickness of a clip", "clip_hook": "Size of the hook", "lip_width": "Width of the edge", "lip_gap": "Gap on each side", "snap": "Size of the snap", "pin_size": "Diameter", "pin_depth": "Depth of the pins", "pin_gap": "Gap on each side", "pin_angle": "Angle of the pins", "foot": "Foot: wider at the bottom", "post": "Diameter of the posts", "post_depth": "Depth of the holes", "length": "Length", "length2": "Second length", "taper": "Angle of the sides", "gap": "Distance before the face", "gap2": "Distance before the second face", "clearance": "Gap", "width": "Width", "diameter": "Diameter", "head_diameter": "Head diameter", "head_depth": "Head depth", "angle": "Angle", "angle2": "Second angle",
	"insert_diameter": "Diameter for the insert", "nut_width": "Width of the nut", "nut_depth": "Depth of the nut", "nut_gap": "Gap around the nut", "nut_angle": "Angle of the nut",
	"nut_offset": "Distance of the nut", "nut_slot": "Slot for the nut",
	"radius": "Radius", "radius2": "Second radius", "height": "Height", "thickness": "Wall thickness", "thin": "Thickness of the wall", "count": "Number of copies",
	"step": "Distance between copies", "count2": "Copies in the second direction", "step2": "Distance in the second direction", "bend": "Radius of the corners", "wall": "Wall", "x": "Size X", "y": "Size Y", "z": "Size Z", "offset": "Distance from the plane", "pitch": "Pitch", "turns": "Number of turns",
	"distance": "Movement of the faces", "module": "Module", "teeth": "Number of teeth", "pressure": "Pressure angle", "backlash": "Gap between the teeth", "bore": "Diameter of the middle hole", "rim": "Width of the ring", "around": "Angle around the first gear", "helix": "Slant of the teeth", "bevel": "Bevel: teeth of the second gear", "shaft": "Angle between the axes", "scale": "Scale", "factor": "Scale factor", "dx": "Move X", "dy": "Move Y", "dz": "Move Z", "rx": "Turn about X", "ry": "Turn about Y", "rz": "Turn about Z", "twist": "Twist", "scale_end": "Scale at the end"}
## The name is different for these features.
const SIZES_OF := {"datum": {"angle": "Angle about the line"}, "screws": {"length": "Length of the screw", "depth": "Depth in the last solid", "nut_angle": "Turn of the nuts"}, "screw_post": {"height": "Height of the posts", "nut_angle": "Turn of the nuts"}, "hinge": {"clearance": "Gap between the round parts", "border": "Distance from the ends", "count": "Number of round parts"}, "bolt": {"diameter": "Diameter of the thread", "length": "Length without the head", "width": "Width of the head", "height": "Height of the head", "clearance": "Gap of this thread"},
	"nut": {"diameter": "Diameter of the thread", "width": "Width of the nut", "height": "Height of the nut", "clearance": "Gap of this thread"}, "thread": {"clearance": "Gap of this thread"}, "boolean": {"clearance": "Gap around the second solid"}, "fillet": {"radius2": "Radius at the other end"}, "chamfer": {"radius": "Size", "radius2": "Second size", "angle": "Angle from the first face"}, "gear": {"height": "Thickness", "angle": "Turn of the teeth"}, "fill": {"wall": "Wall between the shapes", "length": "Length of one slot", "angle": "Turn of the pattern"}, "scale": {"x": "Scale factor X", "y": "Scale factor Y", "z": "Scale factor Z"}, "split": {"distance": "Distance from the plane"}, "lid": {"distance": "Height of the cut, from the face", "thickness": "Thickness"}, "place": {"distance": "Distance", "x": "Move along X", "y": "Move along Y"}}
## Sizes that a feature can also have, with the value that the number pad starts with.
const MORE := {"begin": "5", "along": "0.5", "foot": "1.5", "border": "5", "count": "5", "length": "20", "bend": "5", "wall": "1", "pin_angle": "0", "taper": "3", "pressure": "20", "backlash": "0.1", "bore": "5", "rim": "3", "helix": "20", "bevel": "20", "shaft": "90", "length2": "10", "gap": "0.2", "gap2": "0.2", "angle2": "90", "insert_diameter": "4", "nut_width": "5.5", "nut_depth": "2.4", "nut_gap": "0.2", "nut_angle": "30", "nut_offset": "2", "nut_slot": "10",
	"clearance": "0.2", "distance": "0", "angle": "90", "x": "0", "y": "0", "twist": "90", "scale_end": "0.5"}
const FIXED := {"center": "Its centre", "origin": "The origin", "corner": "A corner"}   # The point that "Scale" does not move
const NUTS := {"": "None", "end": "At the end", "start": "At the start"}
const FITS := {"fine": "Fine clearance", "normal": "Normal clearance", "coarse": "Coarse clearance", "thread": "For a thread", "insert": "For a heat-set insert"}
const OPTIONS := {"to_next": "Up to the next face", "model": "Show the screws", "flat": "No edge at the top", "magnets": "Holes for magnets", "partial": "Parts of shapes at the border", "smooth": "Smooth", "closed": "Closed ring", "internal": "Teeth on the inside", "herringbone": "Herringbone teeth", "rack": "Straight bar (rack)", "reversed": "Opposite direction", "symmetric": "Two sides", "through": "Through all", "through2": "Second direction through all", "countersink": "Countersink", "keep_direction": "Copies do not turn", "left": "Left-hand", "flip": "Change the two faces", "both": "Copies on two sides", "both2": "Second direction on two sides", "full": "The distance is the full length"}
const OPTIONS_OF := {"datum": ["reversed"], "screws": ["reversed", "model"], "screw_post": ["reversed"], "grid_box": ["flat", "magnets"], "pad": ["reversed", "symmetric", "to_next"], "pocket": ["reversed", "symmetric", "to_next", "through", "through2"], "hole": ["through", "countersink"], "revolve": ["reversed"], "groove": ["reversed"], "path_pattern": ["reversed", "keep_direction"], "linear": ["both", "both2", "full"],
	"fillet": ["flip"], "chamfer": ["flip"], "rib": ["reversed"], "helix": ["left", "reversed"], "thread": ["left", "reversed"], "gear": ["internal", "rack", "herringbone"], "bolt": ["left"], "nut": ["left"], "loft": ["smooth", "closed"], "pipe": ["smooth"], "fill": ["through", "partial", "reversed"]}

const BUTTONS := ["largest", "solid", "shapes", "screws", "screw", "fit", "head", "nut", "insert", "unset", "turn_over", "size", "place", "pipe_at",
	"pipe_free", "pipe_off", "fill_shape", "pipe_section", "op", "join_copies", "pattern_way", "pattern_pick", "row_way", "row_pick", "leave_out", "bolt_head", "bolt_start", "bolt_nut", "nut_fit",
	"second_gear", "clone_gear", "bevel_gear", "gears_turn", "percent", "each_axis", "fixed", "exit", "grid_kind", "hinge_space", "lid_kind", "lid_fit", "lid_head", "lid_open", "joint_fit", "joint_end", "joint_last", "begin_at", "begin_off", "pin_shape", "pin_on",
	"pin_auto", "pin_set", "pin_new", "keep", "reload", "pvar", "pback", "repair", "full_face", "full_path", "option",
	"base_point", "elements", "wall", "chamfer_type", "section_up", "section_off", "orientation", "wall_side", "plane_axis",
	"plane_turn", "plane_over", "datum_next", "datum_move", "release", "plane_tool", "copy", "mesh_level"]

var ui: Node3D

## The table of the feature ui._shown: [title, rows, the buttons at the bottom]
func feature_rows() -> Array:
	var rows: Array = []
	var foot: Array = []
	var title := ""
	var f: Dictionary = ui._feature(ui._shown)
	title = str(f.get("name", ""))
	if str(f.get("error", "")) != "":
		for l: String in ui.hand_panel._wrap(Advice.of(str(f["error"])), 730.0, 28):
			rows.append([{"text": l, "w": 1.0, "col": U.C_BAD}])
		if Advice.largest(str(f["error"])) > 0.0:
			rows.append([{"id": "largest", "text": "Use %s" % U.length(Advice.largest(str(f["error"]))), "w": 1.0, "align": 1, "bg": Color("20734a")}])
	if f.get("type") == "import" and str(f.get("file", "")) != "":
		rows.append([{"text": "File", "w": 0.2}, {"text": f["file"], "w": 0.5, "col": U.C_DIM}, {"id": "reload", "text": "Read again", "w": 0.3, "align": 1}])
		for v: Dictionary in f.get("part_vars", []):   # The variables of an inserted part. They are not variables of this part.
			var e := str(v["expr"])
			var val := U.num(float(v["value"]))
			rows.append([{"text": v["name"], "w": 0.5}, {"id": "pvar:" + str(v["name"]), "text": e if e == val else "%s = %s" % [e, val], "w": 0.28 if v["changed"] else 0.5}] + ([{"id": "pback:" + str(v["name"]), "text": "Back", "w": 0.22, "align": 1}] if v["changed"] else []))
		if ui.exchange.can_repair(int(f["id"]), str(f.get("error", ""))):
			rows.append([{"id": "repair", "text": "Repair the mesh", "w": 1.0, "align": 1, "bg": Color("20734a")}])
	if f.has("pitch_diameter"):
		rows.append([{"text": "Pitch diameter", "w": 0.5}, {"text": U.length(float(f["pitch_diameter"])), "w": 0.5, "col": U.C_ACCENT}])
		rows.append([{"text": "Inside diameter" if f.get("internal", false) else "Outside diameter", "w": 0.5}, {"text": U.length(float(f["tip_diameter"])), "w": 0.5, "col": U.C_ACCENT}])
	elif f.get("type") == "gear" and f.has("length"):
		rows.append([{"text": "Length", "w": 0.5}, {"text": U.length(float(f["length"])), "w": 0.5, "col": U.C_ACCENT}])
	var sizes_at := rows.size()
	var its := _feature_sizes(f)
	if f.get("type") == "sketch":
		its = ["offset", "angle"] if f.get("plane_kind", "") == "tangent" or (not f.has("plane_kind") and (f.has("plane") or f.has("face_body"))) else ["offset"]   # A plane through three points has no angle.
		if f.has("plane_kind"):
			rows.append([{"text": "Plane", "w": 0.5}, {"text": {"middle": "Middle of two faces", "tangent": "On a round face", "across": "Across a line"}.get(f["plane_kind"], ""), "w": 0.5}])
		f = {"offset": "0", "angle": "0"}.merged(f, true)
	for s: String in its:
		var more := _more_sizes(f).has(s)
		rows.append([{"text": "Height" if s == "depth" and f.get("type") == "fill" and Choice.negative(ui, str(f[s])) else _size_name(f, s), "w": 0.5}, {"id": "size:" + s, "text": _size_text(f, s, ui), "w": 0.28 if more else 0.5}] + ([{"id": "unset:" + s, "text": "Remove", "w": 0.22, "align": 1}] if more else []))
	var more_rows: Array = []
	for s: String in _more_sizes(f):
		if not _feature_sizes(f).has(s):
			more_rows.append([{"text": _size_name(f, s), "w": 0.5}, {"id": "size:" + s, "text": "Automatic: %d" % int(f.get("parts", 0)) if s == "count" else "From the table" if s in ["insert_diameter", "nut_width", "nut_depth"] else "0.2 mm" if s == "nut_gap" else U.length(float(f["usual"][s])) if f.get("usual", {}).has(s) else "20\u00b0" if s == "pressure" else "2.5 modules" if s == "rim" else "Not used", "w": 0.5, "col": U.C_DIM}])
	if f.get("type") != "hole":   # In a hole, the type of the screw and of the nut is first.
		rows.append_array(more_rows)
	var flips: Array = f.get("flips", [])
	for i in flips.size():
		rows.append([{"text": "Turn over" if flips.size() == 1 else "Turn over: pair %d" % (i + 1), "w": 0.5}, {"id": "turn_over:%d" % i, "text": "Yes" if flips[i] else "No", "w": 0.5}])
	if f.has("rest"):
		rows.append([{"text": "The pairs do not agree fully. The difference is %s." % U.length(float(f["rest"]), 2), "w": 1.0, "col": U.C_BAD}])
	var where: Array = []
	if f.has("at") or f.get("type") == "import":
		for i in 3:
			where.append([{"text": "Position %s" % "XYZ"[i], "w": 0.5}, {"id": "place:%d" % i, "text": U.size_text(_place(f, i)), "w": 0.5}])
	if f.get("type") == "import":   # The position is more important than the scale.
		rows = rows.slice(0, sizes_at) + where + [ui.exchange.zero_row(ui._shown)] + ui.quarter_turn.rows(f) + rows.slice(sizes_at)
	else:
		rows.append_array(where)
		rows.append_array(ui.quarter_turn.rows(f))
	if f.get("type") == "mesh":
		rows.append([{"text": "Faces", "w": 0.5}, {"text": str(int(f.get("face_count", 0))), "w": 0.5}])
		rows.append([{"text": "Smooth level", "w": 0.5}, {"id": "mesh_level", "text": str(int(f.get("smooth", 0))) if int(f.get("smooth", 0)) > 0 else "Not smooth", "w": 0.5}])
		if f.get("op") == "replace":
			rows.append([{"text": "In the place of", "w": 0.5}, {"text": ui.part.solid_name(int(f.get("body", 0))), "w": 0.5}])
	if f.get("type") == "wrap":
		rows.append([{"text": "Operation", "w": 0.5}, {"id": "op", "text": "Cut" if f.get("op", "add") == "cut" else "Raised", "w": 0.5}])
	elif f.get("type") == "fill" and f.has("depth") and not f.get("through", false):
		rows.append([{"text": "Operation", "w": 0.5}, {"id": "op", "text": "Raised" if Choice.negative(ui, str(f["depth"])) else "Cut", "w": 0.5}])
	elif PartEditor.SHAPES.has(f.get("type")) or f.get("type") in ["import", "wrap"] or (f.get("type") == "mesh" and f.get("op") != "replace"):
		rows.append([{"text": "Operation", "w": 0.5}, {"id": "op", "text": PartEditor.OP_NAME.get(f.get("op", "new" if f["type"] != "wrap" else "add"), str(f.get("op"))), "w": 0.5}])
	if ui._uses_solid(f) and (ui.state.get("bodies", []).size() > 1 or str(f.get("error", "")) != ""):
		rows.append([{"text": "Solid that it changes", "w": 0.5}, {"id": "solid", "text": ui.part.solid_name(int(f["body"])) if ui.part.bodies.has(int(f.get("body", 0))) else "Select", "w": 0.5}])
	if f.get("type") in ["pad", "pocket"]:
		rows.append([{"text": "Thin wall", "w": 0.5}, {"id": "wall", "text": "Yes" if f.has("thin") else "No", "w": 0.5}])
	if f.has("thin") or f.get("type") == "rib":
		rows.append([{"text": "Side of the thickness", "w": 0.5}, {"id": "wall_side", "text": {"both": "Two sides", "one": "One side", "other": "Other side"}.get(f.get("thin_side", "both"), ""), "w": 0.5}])
	if ui.part.can_areas(ui._shown) and not f.has("thin"):
		rows.append([{"text": "Shapes of the sketch", "w": 0.5}, {"id": "shapes", "text": "%d selected" % int(f["area_count"]) if f.has("area_count") else "All", "w": 0.5}])
	if f.get("type") == "hole":
		var screw: bool = str(f.get("screw", "")) != ""
		rows.append([{"text": "Screw", "w": 0.5}, {"id": "screws", "text": f["screw"] if screw else "Not used", "w": 0.5}])
		if screw:
			rows.append([{"text": "Hole", "w": 0.5}, {"id": "fit", "text": FITS.get(f.get("fit", "normal"), ""), "w": 0.5}])
			if f.get("fit") == "insert":
				rows.append([{"text": "Insert", "w": 0.5}, {"id": "insert", "text": "Short" if f.get("insert") == "short" else "Long", "w": 0.5}])
			else:
				rows.append([{"text": "Nut", "w": 0.5}, {"id": "nut", "text": NUTS[f.get("nut", "")], "w": 0.5}])
			rows.append([{"text": "Head", "w": 0.5}, {"id": "head", "text": PartEditor.HEADS[PartEditor.SCREW_HEADS.find(f.get("head", "none"))], "w": 0.5}])
		rows.append_array(ui.next_hole.rows(f))
		rows.append_array(more_rows)
	var parts := PartEditor.sections(f)
	if not parts.is_empty():   # The buttons of the copies use the place at the bottom.
		rows.append([{"text": "Sections, in sequence", "w": 0.5}, {"id": "elements", "text": Actions.label("edit_sections"), "w": 0.5, "align": 1, "bg": Color("20734a")}])
	for i in parts.size():
		rows.append([{"text": "Section %d: %s" % [i + 1, ui._feature(parts[i]).get("name", "")], "w": 0.5}, {"id": "section_up:%d" % i, "text": "Up", "w": 0.2, "align": 1, "off": i == 0},
			{"id": "section_off:%d" % i, "text": "Remove", "w": 0.3, "align": 1, "off": parts.size() < (4 if f.get("closed", false) else 3)}])
	if can_begin(f) or f.get("begin_face", false):
		rows.append([{"text": "Start at a face", "w": 0.5}, {"id": "begin_at", "text": "Selected" if f.get("begin_face", false) else "Select", "w": 0.3 if f.get("begin_face", false) else 0.5}] + ([{"id": "begin_off", "text": "Remove", "w": 0.2, "align": 1}] if f.get("begin_face", false) else []))
	for o: String in OPTIONS_OF.get(f.get("type"), []):
		if o == "closed" and parts.size() < 3:
			continue
		if o == "reversed" and f.get("type") == "fill" and not f.has("sketch"):   # On a face, the cut always goes into the solid.
			continue
		if o == "flat" and f.get("kind", "box") == "plate":   # Only a box can have this edge.
			continue
		if f.get("type") == "gear" and not GearTool.has_option(f, o):
			continue
		if o == "both2" and not f.has("count2"):
			continue
		if o == "flip" and not f.has("radius2") and not f.has("angle"):
			continue
		if o == "countersink" and str(f.get("screw", "")) != "":
			continue
		if o == "through2" and f.get("symmetric", false):
			continue
		if f.get("to_face", false) and not o.begins_with("through") and o != "to_next" or o == "symmetric" and f.get("to_next", false):   # The face gives the direction.
			continue
		rows.append([{"text": "Change the two ends" if o == "flip" and f["type"] == "fillet" else OPTIONS[o], "w": 0.5}, {"id": "option:" + o, "text": "Yes" if f.get(o, false) else "No", "w": 0.5}])
	if ui._shown != int(ui.state["features"][-1]["id"]) or int(ui.state.get("marker", 0)) != 0:
		var here: bool = int(ui.state.get("marker", 0)) == ui._shown
		rows.append([{"text": "Later features", "w": 0.5}, {"id": "mark_end" if here else "mark_here", "text": "Hidden" if here else "Hide", "w": 0.5}])
	if f.get("type") in ["mirror", "polar", "linear", "path_pattern", "point_pattern"]:
		var from: Array = f.get("sources", [f["source"]] if int(f.get("source", 0)) != 0 else [])
		rows.append([{"text": "It copies", "w": 0.5}, {"text": "The full solid" if from.is_empty() else ", ".join(from.map(func(i: Variant) -> String: return str(ui._feature(int(i)).get("name", "")))), "w": 0.5}])
		rows.append_array(PartEditor.CopySources.rows(f, ui._feature(int(f.get("plane_sketch", 0))).get("type") == "datum"))
		rows.append_array(PartEditor.CopiesTool.rows(f))
		var new_: bool = f.get("op", "add") == "new"
		rows.append([{"text": "Copies", "w": 0.5}, {"id": "join_copies", "text": PartEditor.COPY_NAME["new" if new_ else "add"], "w": 0.5}])
	if f.get("type") in ["fillet", "chamfer"]:
		rows.append([{"text": "Type", "w": 0.5}, {"id": "chamfer_type", "text": (PartEditor.FILLETS if f["type"] == "fillet" else PartEditor.CHAMFERS)[_chamfer_type(f)], "w": 0.5}])
	if f.get("type") in ["bolt", "nut"]:
		rows.append([{"text": "Shape of the head" if f["type"] == "bolt" else "Shape of the nut", "w": 0.5}, {"id": "bolt_head", "text": "Round" if f.get("head", "") == "round" else "Six sides", "w": 0.5}])
		rows.append([{"text": "Chamfer, so that it starts easily", "w": 0.5}, {"id": "bolt_start", "text": "Yes" if f.get("chamfer", true) else "No", "w": 0.5}])
	if f.get("type") == "bolt" and not PartEditor.BoltTool.nut_change(ui.state.get("features", []), ui._shown).is_empty():
		rows.append([{"text": "The nut has a different thread", "w": 0.5, "col": U.C_BAD}, {"id": "nut_fit", "text": "Change the nut", "w": 0.5, "bg": Color("20734a")}])
	if f.get("type") == "boolean":
		rows.append([{"text": "Second solid", "w": 0.5}, {"id": "option:keep", "text": "Stays" if f.get("keep", false) else "Removed", "w": 0.5}])
		if f.get("op") == "cut":
			rows.append([{"text": "The space is", "w": 0.5}, {"id": "exit", "text": PartEditor.WAYS.get(f.get("exit", ""), ""), "w": 0.5}])
	if f.get("type") == "split":
		rows.append([{"text": "Sides", "w": 0.4}, {"id": "keep", "text": PartEditor.KEEP[f.get("keep", "both")], "w": 0.6}])
		rows.append_array(PartEditor.CopySources.rows(f, ui._feature(int(f.get("plane_sketch", 0))).get("type") == "datum"))
	if f.get("type") == "lid":
		rows = rows.slice(0, sizes_at) + [[{"text": "Type", "w": 0.4}, {"id": "lid_kind", "text": PartEditor.LIDS[f.get("kind", "edge")], "w": 0.6}]] + LidTool.rows(f) + rows.slice(sizes_at)   # The type is more important than the sizes.
	if f.get("type") == "grid_box":
		rows = rows.slice(0, sizes_at) + GridBoxTool.rows(f) + rows.slice(sizes_at)
	if f.get("type") == "screw_post":
		rows = rows.slice(0, sizes_at) + PostTool.rows(f) + rows.slice(sizes_at)
	if f.get("type") == "screws":
		rows = rows.slice(0, sizes_at) + ScrewTool.rows(f, ui.part.solid_name, U.length) + rows.slice(sizes_at)
	if f.has("mate"):
		rows.append([{"text": "It turns with %s" % ui._feature(int(f["mate"])).get("name", ""), "w": 0.65}, {"id": "gears_turn", "text": "Turn them", "w": 0.35, "align": 1, "bg": Color("20734a")}])
	if f.get("type") == "hinge":
		rows.append_array(HingeTool.rows(f))
	if f.get("type") == "datum":
		rows.append_array(DatumTool.rows(f))
	if f.get("type") == "pins":
		var pins: Dictionary = PartEditor.Pins.SHAPES
		rows.append([{"text": "Shape", "w": 0.4}, {"id": "pin_shape", "text": pins[f.get("shape", "round")], "w": 0.6}])
		rows.append([{"text": "Pins", "w": 0.4}, {"id": "pin_on", "text": PartEditor.Pins.ON[f.get("on", "back")], "w": 0.6}])
		rows.append([{"text": "Places", "w": 0.4}, {"id": "pin_auto", "text": "Selected: %d" % f["places"].size() if f.get("places") is Array else "Automatic", "w": 0.6}])
	if f.get("type") == "point_pattern":
		rows.append([{"text": "The first shape is at", "w": 0.5}, {"id": "base_point", "text": "Select a different point", "w": 0.5}])
	rows.append_array(ui.real_size.rows(f))
	if f.get("type") == "scale":
		if f.has("factor"):
			rows.append([{"text": "In percent", "w": 0.5}, {"id": "percent", "text": "%s %%" % U.num(_factor(f) * 100.0), "w": 0.5}])
		rows.append([{"text": "Different for X, Y and Z", "w": 0.5}, {"id": "each_axis", "text": "No" if f.has("factor") else "Yes", "w": 0.5}])
		rows.append([{"text": "Point that does not move", "w": 0.5}, {"id": "fixed", "text": FIXED[f.get("fixed", "center")], "w": 0.5}])
	if f.get("type") == "sweep":
		rows.append([{"text": "The shape", "w": 0.5}, {"id": "orientation", "text": PartEditor.TURNS[f.get("orientation", "path")], "w": 0.5}])
	if f.get("type") == "fill":
		rows.append([{"text": "Shape", "w": 0.5}, {"id": "fill_shape", "text": FillTool.SHAPES[f.get("shape", "honeycomb")], "w": 0.5}])
		rows.append([{"text": "Number of shapes", "w": 0.5}, {"text": str(int(f["shapes"])) if f.has("shapes") and str(f.get("error", "")) == "" else "", "w": 0.5, "col": U.C_ACCENT}])
	if f.get("type") == "pipe":
		rows.append([{"text": "Section", "w": 0.5}, {"id": "pipe_section", "text": "Round" if int(f.get("sketch", 0)) == 0 else ui._feature(int(f["sketch"])).get("name", ""), "w": 0.5}])
		for i: int in f["points"].size():
			var q: Variant = f["points"][i]
			rows.append([{"text": "Point %d" % (i + 1), "w": 0.19}] + _pipe_cells(i, q) + [{"id": "pipe_off:%d" % i, "text": "Remove", "w": 0.21, "align": 1, "off": f["points"].size() < 3}])
	if f.get("type") == "path_pattern":
		rows.append([{"text": "Use the full path", "w": 0.5}, {"id": "full_path", "text": "Yes" if str(f.get("step", "")) == "" else "No", "w": 0.5}])
	if f.get("type") in ["sweep", "path_pattern"]:
		rows.append([{"text": "Path: %s" % (("%d edges" if int(f["path_count"]) > 1 else "%d edge") % int(f["path_count"]) if f.has("path_count") else ui._feature(int(f.get("path", 0))).get("name", "")), "w": 0.5}, {"id": "elements", "text": Actions.label("edit_path"), "w": 0.5, "align": 1, "bg": Color("20734a")}])
	if f.get("type") == "thread":
		rows.append([{"text": "Use the full face", "w": 0.5}, {"id": "full_face", "text": "Yes" if str(f.get("length", "")) == "" else "No", "w": 0.5}])
	rows.append_array(ui.sketch_dims.rows(f))
	foot = [{"id": "history", "text": "History", "w": 0.16, "align": 1}]
	if f.get("type") == "sketch":
		if not f.has("plane_kind") and (float(str(f["angle"])) != 0.0 or not str(f["angle"]).is_valid_float()):
			rows.append([{"text": "The plane turns about", "w": 0.5}, {"text": "An edge", "w": 0.5} if f.has("edge_body") else {"id": "plane_axis", "text": "Its %s axis" % f.get("axis", "X"), "w": 0.5}])
		rows.append([{"text": "Turn on the plane", "w": 0.5}, {"id": "plane_turn", "text": "%d\u00b0" % int(f.get("turn", 0)), "w": 0.5}])
		rows.append([{"text": "Turned over", "w": 0.5}, {"id": "plane_over", "text": "Yes" if f.get("over", false) else "No", "w": 0.5}])
		if int(f.get("follows", 0)) != 0:
			rows.append([{"text": "It follows %s" % ui._feature(int(f["follows"])).get("name", ""), "w": 0.5}, {"id": "release", "text": "Make independent", "w": 0.5}])
		foot.append_array([{"id": "plane_tool:change_plane", "text": "Change plane", "w": 0.25, "align": 1, "bg": Color("20734a")}, {"id": "plane_tool:copy_sketch", "text": "Copy sketch", "w": 0.25, "align": 1}])
	if PartEditor.EDITS.has(f.get("type")) and parts.is_empty() and PartEditor.EDITS[f["type"]] != "edit_path":
		foot.append({"id": "elements", "text": Actions.label(PartEditor.EDITS[f["type"]]), "w": 0.35, "bg": Color("20734a"), "align": 1})
	if f.get("type") == "pins" or LidTool.places_button(f) != "":
		foot.append({"id": "pin_set", "text": "Set or remove pins" if f["type"] == "pins" else LidTool.places_button(f), "w": 0.4, "align": 1, "bg": Color("20734a")})
	if f.get("type") == "split" and not f.has("sketch") and f.get("keep", "both") == "both":
		foot.append({"id": "pin_new", "text": "Pins", "w": 0.2, "align": 1, "bg": Color("20734a")})
	if f.get("type") == "gear":   # The table has no place for the patterns too.
		foot.append_array(GearTool.buttons(f))
	elif f.get("type") == "bolt":
		foot.append({"id": "bolt_nut", "text": "Add a nut that fits", "w": 0.45, "align": 1, "bg": Color("20734a")})
	elif PartEditor.can_copy(f):
		foot.append_array([{"text": "Copy:", "w": 0.12, "align": 1}, {"id": "copy:mirror3d", "text": "Mirror", "w": 0.15, "align": 1}, {"id": "copy:polar3d", "text": "Round", "w": 0.15, "align": 1},
			{"id": "copy:linear3d", "text": "Line", "w": 0.13, "align": 1}, {"id": "copy:path3d", "text": "Path", "w": 0.13, "align": 1}, {"id": "copy:points3d", "text": "Points", "w": 0.15, "align": 1}])
	return [title, rows, foot]

## The screw sizes for a hole, a lid or a post
func screw_rows() -> Array:
	var rows: Array = []
	var foot: Array = []
	var title := ""
	title = "Screw size of the hole"
	var f: Dictionary = ui._feature(ui._shown)
	var lid: bool = ui.part.want() != "diameter" and (LidTool.has_screws(f) or f.get("type") in ["screw_post", "screws"])
	if lid:
		title = {"lid": "Screw size of the lid", "screws": "Screw size of the connection"}.get(f["type"], "Screw size of the posts")
		rows = (LidTool if f["type"] == "lid" else ScrewTool if f["type"] == "screws" else PostTool).screws(_screws(), U.length)
	for s: Dictionary in [] if lid else _screws():
		rows.append([{"text": s["screw"], "w": 0.14}, {"id": "screw:%s:normal" % s["screw"], "text": "Screw " + U.length(s["normal"]), "w": 0.3},
			{"id": "screw:%s:thread" % s["screw"], "text": "Thread " + U.length(s["thread"]), "w": 0.28}, {"id": "screw:%s:insert" % s["screw"], "text": "Insert " + U.length(s["insert"]) if float(s["insert"]) > 0.0 else "", "w": 0.28}])
	foot = [] if lid else [{"id": "screw:", "text": "Type the diameter", "w": 0.4, "align": 1}]
	return [title, rows, foot]

## The buttons of these tables. k: the first part of the id, a: the rest
func press(k: String, a: String) -> void:
	match k:
		"solid":
			ui.table.visible = false
			ui.part.change_elements(ui._shown, "edit_body")
		"shapes":
			ui.table.visible = false
			ui.part.change_areas(ui._shown)
		"screws":
			ui._show_table("screws", false)
		"screw":
			var name_ := a.get_slice(":", 0)
			var size: Dictionary = {} if a == "" else _screws().filter(func(s: Dictionary) -> bool: return s["screw"] == name_)[0]
			if ui.part.want() == "diameter":
				ui.table.visible = false
				ui.part.use_screw(size, a.get_slice(":", 1))
			elif a == "":
				var hid: int = ui._shown
				ui.ask(SIZES["diameter"], str(ui._feature(hid).get("diameter", U.start_value("5", "mm"))), func(e: String) -> void: ui.exec({"cmd": "feature.edit", "feature": hid, "diameter": e}))
				ui._show_table("feature", false)
			else:
				var f: Dictionary = ui._feature(ui._shown)
				var cmd := {"cmd": "feature.edit", "feature": ui._shown, "screw": name_}
				if f["type"] == "hole":
					cmd.merge(_fit(f, a.get_slice(":", 1)))
				if str(f.get("screw", "")) == "":   # Keep the type of the head.
					cmd["head"] = "countersink" if f.get("countersink", false) else "counterbore" if str(f.get("head_diameter", "")) != "" else "none"
				ui.exec(cmd)
				ui._show_table("feature", false)
		"fit", "head", "nut":   # Each push gives the next one.
			var f: Dictionary = ui._feature(ui._shown)
			var all: Array = FITS.keys() if k == "fit" else PartEditor.SCREW_HEADS if k == "head" else NUTS.keys()
			if k == "head" and f.get("nut") == "start" or k == "nut" and f.get("head", "none") != "none":   # The start of the hole has a head or a nut.
				all = all.filter(func(x: String) -> bool: return x != "start") if k == "nut" else ["none"]
				if k == "head":
					ui.toast("The nut is at the start of the hole. Move it to the end first.", true)
					return
			if k == "fit" and _screws().any(func(s: Dictionary) -> bool: return s["screw"] == f.get("screw") and float(s["insert"]) <= 0.0):
				all.erase("insert")
			var to: String = all[(all.find(f.get(k, "normal" if k == "fit" else "none" if k == "head" else "")) + 1) % all.size()]
			var cmd := {"cmd": "feature.edit", "feature": ui._shown}
			cmd.merge(_fit(f, to) if k == "fit" else {k: to})
			ui.exec(cmd)
		"insert":
			ui.exec({"cmd": "feature.edit", "feature": ui._shown, "insert": "long" if ui._feature(ui._shown).get("insert") == "short" else "short"})
		"grid_kind":
			ui.exec({"cmd": "feature.edit", "feature": ui._shown}.merged(GridBoxTool.other_kind(ui._feature(ui._shown))))
		"hinge_space":
			ui.exec({"cmd": "feature.edit", "feature": ui._shown, "touch": not ui._feature(ui._shown).get("touch", false)})
		"unset":
			ui.exec({"cmd": "feature.edit", "feature": ui._shown, a: ""})
		"turn_over":
			var flips: Array = ui._feature(ui._shown)["flips"].duplicate()
			flips[int(a)] = not flips[int(a)]
			ui.exec({"cmd": "feature.edit", "feature": ui._shown, "flips": flips})
		"size":
			var id_: int = ui._shown
			var selected: Dictionary = ui._feature(id_)
			if selected.get("type") == "fill" and a == "depth":
				var c := Choice.from_fill(ui, str(selected["depth"]))
				ui.ask_live("Depth", c["shown"], func(e: String) -> Dictionary: return {"cmd": "feature.edit", "feature": id_, "depth": Choice.fill_value(c, e)})
				ui.keypad.add_choice(c)
				return
			if selected.get("type") == "wrap" and a == "height":
				var c := Choice.make("cut" if selected.get("op", "add") == "cut" else "raised")
				ui.ask_live("Height", str(selected["height"]), func(e: String) -> Dictionary: return {"cmd": "feature.edit", "feature": id_, "height": e, "op": "cut" if c["value"] == "cut" else "add"})
				ui.keypad.add_choice(c)
				return
			ui.ask_live(_size_name(ui._feature(id_), a), str(ui._feature(id_).get(a, "1" if a == "scale" else U.num(float(ui._feature(id_)["usual"][a])) if ui._feature(id_).get("usual", {}).has(a) else "0" if a in ["rx", "ry", "rz"] or ui._feature(id_).get("type") == "sketch" else MORE.get(a, "10"))), func(e: String) -> Dictionary: return {"cmd": "feature.edit", "feature": id_, a: e}, _unit(a, str(ui._feature(id_).get("type"))))
		"place":
			var pid: int = ui._shown
			var i := int(a)
			var at: Array = ui._feature(pid).get("at", [0, 0, 0]).duplicate()
			ui.ask_live("Position %s" % "XYZ"[i], _place(ui._feature(pid), i), func(e: String) -> Dictionary:
				at[i] = float(e) if e.is_valid_float() else e
				return {"cmd": "feature.edit", "feature": pid, "at": at.duplicate()})
		"pipe_at":
			var pipe_id: int = ui._shown
			var n := int(a.get_slice(":", 0))
			var i := int(a.get_slice(":", 1))
			var at: Array = ui._feature(pipe_id)["points"][n].duplicate()
			ui.ask_live("Point %d, position %s" % [n + 1, "XYZ"[i]], str(at[i]), func(e: String) -> Dictionary:
				at[i] = float(e) if e.is_valid_float() else e
				return {"cmd": "feature.edit", "feature": pipe_id, "points": _pipe_points(pipe_id, n, {"at": at.duplicate()})})
		"pipe_free":   # The point stays at its position, and does not follow the solid now.
			var r: Dictionary = ui.cad.exec({"cmd": "pipe.line", "feature": ui._shown})
			if r.get("ok", false):
				ui.exec({"cmd": "feature.edit", "feature": ui._shown, "points": _pipe_points(ui._shown, int(a), {"at": r["points"][int(a)]["p"]})})
		"pipe_off":
			ui.exec({"cmd": "feature.edit", "feature": ui._shown, "points": _pipe_points(ui._shown, int(a), null)})
		"fill_shape":
			var kinds: Array = FillTool.SHAPES.keys()
			ui.exec({"cmd": "feature.edit", "feature": ui._shown, "shape": kinds[(kinds.find(ui._feature(ui._shown).get("shape", "honeycomb")) + 1) % kinds.size()]})
		"pipe_section":   # Each push gives the next closed sketch before the pipe.
			var f: Dictionary = ui._feature(ui._shown)
			var all: Array = [0]
			for q: Dictionary in ui.state["features"]:
				if int(q["id"]) == ui._shown:
					break
				if ui.part.sketches.has(int(q["id"])) and ui.part.sketches[int(q["id"])].closed:
					all.append(int(q["id"]))
			if all.size() == 1:
				ui.toast("For a different section, make a closed sketch before the pipe. Its origin goes to the path.", true)
				return
			var to: int = all[(all.find(int(f.get("sketch", 0))) + 1) % all.size()]
			ui.exec({"cmd": "feature.edit", "feature": ui._shown, "sketch": to, "diameter": f.get("diameter", "5")})
		"op":   # Each push gives the next operation.
			var pattern: Dictionary = ui._feature(ui._shown)
			if pattern.get("type") == "fill":
				ui.exec({"cmd": "feature.edit", "feature": ui._shown, "depth": Choice.opposite(str(pattern["depth"]))})
				return
			var ops: Array = PartEditor.OPS if ui._feature(ui._shown).get("type") != "wrap" else ["add", "cut"]
			ui.exec({"cmd": "feature.edit", "feature": ui._shown, "op": ops[(ops.find(str(ui._feature(ui._shown).get("op", "new" if ops.size() > 2 else "add"))) + 1) % ops.size()]})
		"join_copies":
			ui.exec({"cmd": "feature.edit", "feature": ui._shown, "op": "add" if ui._feature(ui._shown).get("op", "add") == "new" else "new"})
		"pattern_way":
			ui.exec({"cmd": "feature.edit", "feature": ui._shown}.merged(PartEditor.CopySources.next_way(ui._feature(ui._shown))))
		"row_way":
			ui.exec({"cmd": "feature.edit", "feature": ui._shown}.merged(PartEditor.CopiesTool.next_way(ui._feature(ui._shown))))
		"row_pick":   # The second direction must be there before the user selects its element.
			if not ui._feature(ui._shown).has("count2"):
				ui.exec({"cmd": "feature.edit", "feature": ui._shown}.merged(PartEditor.CopiesTool.next_way(ui._feature(ui._shown))))
			ui.table.visible = false
			ui.part.change_elements(ui._shown, "edit_axis")
			if ui.part.tool == "edit_axis":
				ui.part.data["second"] = true
		"leave_out":
			ui.table.visible = false
			ui.part.copies.open(ui._shown)
		"pattern_pick":
			ui.table.visible = false
			ui.part.change_elements(ui._shown, "edit_" + PartEditor.CopySources.WAYS[ui._feature(ui._shown)["type"]]["field"])
		"bolt_head":
			ui.exec({"cmd": "feature.edit", "feature": ui._shown, "head": "hexagon" if ui._feature(ui._shown).get("head", "") == "round" else "round"})
		"bolt_start":
			ui.exec({"cmd": "feature.edit", "feature": ui._shown, "chamfer": not ui._feature(ui._shown).get("chamfer", true)})
		"nut_fit":
			var change: Dictionary = PartEditor.BoltTool.nut_change(ui.state["features"], ui._shown)
			if not change.is_empty() and ui.exec(change).get("ok", false):
				ui.toast("The nut fits the bolt.")
		"bolt_nut":
			var made: Dictionary = ui.exec(PartEditor.BoltTool.nut_for(ui._feature(ui._shown)))
			if made.get("ok", false):
				ui._shown = int(made["feature"])
				ui._show_table("feature", false)
		"second_gear":
			var gid: int = ui._shown
			if a == "worm":
				ui.ask("Number of starts of the worm", "1", func(e: String) -> void:
					var r := {}
					ui.exec({"cmd": "group.begin"})   # One step for Undo
					for c: Dictionary in GearTool.worm(ui.state["features"], gid, e):
						r = ui.exec(c)
						if not r.get("ok", false):
							ui.exec({"cmd": "group.cancel"})
							return
					ui.exec({"cmd": "group.end"})
					_made(r), "")
				return
			ui.ask("Number of teeth of the rack" if a == "rack" else "Number of teeth of the second gear", "20" if not ui._feature(gid).get("internal", false) else "12", func(e: String) -> void:
				_made(ui.exec(GearTool.rack(ui.state["features"], gid, e) if a == "rack" else GearTool.second(ui.state["features"], gid, e))), "")
		"gears_turn":
			var turn: Dictionary = ui.exec({"cmd": "joint.teeth", "feature": ui._shown})
			if turn.get("ok", false):
				ui.table.visible = false
				ui.action("joint")
				ui.toast("Pull a gear. The other one moves with it.")
		"bevel_gear":
			_made(ui.exec(GearTool.bevel(ui.state["features"], ui._shown)))
		"clone_gear":
			_made(ui.exec(GearTool.clone(ui.state["features"], ui._shown)))
		"percent":
			var id_: int = ui._shown
			ui.ask_live("Scale in percent", U.num(_factor(ui._feature(id_)) * 100.0), func(e: String) -> Dictionary: return {"cmd": "feature.edit", "feature": id_, "factor": "(%s) / 100" % e}, "%")
		"each_axis":
			var f: Dictionary = ui._feature(ui._shown)
			if f.has("factor"):
				ui.exec({"cmd": "feature.edit", "feature": ui._shown, "x": f["factor"], "y": f["factor"], "z": f["factor"]})
			else:
				ui.exec({"cmd": "feature.edit", "feature": ui._shown, "factor": f.get("x", "1")})
		"fixed":   # Each push gives the next one. The user selects the corner in the model.
			match str(ui._feature(ui._shown).get("fixed", "center")):
				"center":
					ui.exec({"cmd": "feature.edit", "feature": ui._shown, "fixed": "origin"})
				"origin":
					ui.table.visible = false
					ui.part.change_elements(ui._shown, "edit_corner")
				_:
					ui.exec({"cmd": "feature.edit", "feature": ui._shown, "fixed": "center"})
		"exit":   # The direction in which the second solid goes in
			var ways: Array = PartEditor.WAYS.keys()
			ui.exec({"cmd": "feature.edit", "feature": ui._shown, "exit": ways[(ways.find(ui._feature(ui._shown).get("exit", "")) + 1) % ways.size()]})
		"lid_kind", "lid_fit", "lid_head", "lid_open":
			ui.exec({"cmd": "feature.edit", "feature": ui._shown}.merged(LidTool.next(ui._feature(ui._shown), k, PartEditor.LIDS.keys())))
		"joint_fit", "joint_end":
			ui.exec({"cmd": "feature.edit", "feature": ui._shown}.merged(ScrewTool.edit_for(ui._feature(ui._shown), k)))
		"joint_last":
			ui.table.visible = false
			ui.part.change_elements(ui._shown, "edit_body")
			ui.part.data["key"] = "last"
		"begin_at":
			ui.table.visible = false
			ui.part.change_elements(ui._shown, "edit_plane")
			ui.part.data["key"] = "begin"
		"begin_off":
			ui.exec({"cmd": "feature.edit", "feature": ui._shown, "begin": ""})
		"pin_shape", "pin_on":
			var key := k.trim_prefix("pin_")
			var all: Array = (PartEditor.Pins.SHAPES if key == "shape" else PartEditor.Pins.ON).keys()
			ui.exec({"cmd": "feature.edit", "feature": ui._shown, key: all[(all.find(ui._feature(ui._shown).get(key, all[0])) + 1) % all.size()]})
		"pin_auto":   # Without automatic places, the pins stay where they are.
			if ui._feature(ui._shown).get("places") is Array:
				ui.exec({"cmd": "feature.edit", "feature": ui._shown, "places": "auto"})
			else:
				var now: Array = ui.cad.exec({"cmd": "pins.info", "feature": ui._shown}).get("places", [])
				if now.is_empty():
					ui.toast("There are no places. Use a smaller size, or push the green button at the bottom.", true)
				else:
					ui.exec({"cmd": "feature.edit", "feature": ui._shown, "places": now})
		"pin_set":
			ui.part._start_pins(ui._shown)
		"pin_new":
			var made: int = ui.part.pins.feature_of(ui._shown)
			ui.part.sel.clear()
			ui.part._pulled = ui._shown
			ui.part._start_pins(made)
		"keep":
			var sides := PartEditor.KEEP.keys()
			ui.exec({"cmd": "feature.edit", "feature": ui._shown, "keep": sides[(sides.find(ui._feature(ui._shown).get("keep", "both")) + 1) % 3]})
		"largest":
			var most := Advice.largest(str(ui._feature(ui._shown).get("error", "")))
			if most > 0.0:
				ui.exec({"cmd": "feature.edit", "feature": ui._shown, "radius": U.num(most)})
		"reload":
			ui.exchange._read_again(ui._shown)
		"pvar":
			var part_id: int = ui._shown
			for v: Dictionary in ui._feature(part_id).get("part_vars", []):
				if v["name"] == a:
					ui.ask_live("Value of %s in %s" % [a, ui._feature(part_id)["name"]], str(v["expr"]) if v["changed"] else U.num(float(v["value"])), func(e: String) -> Dictionary: return {"cmd": "feature.edit", "feature": part_id, "set": {a: e}}, Keypad.VARIABLE)
		"pback":   # The value of the saved part again
			ui.exec({"cmd": "feature.edit", "feature": ui._shown, "set": {a: ""}})
		"repair":
			ui.exchange._repair_mesh(ui._shown)
		"full_face":   # With a length, the thread does not use the full face.
			var tid: int = ui._shown
			if str(ui._feature(tid).get("length", "")) != "":
				ui.exec({"cmd": "feature.edit", "feature": tid, "length": ""})
			else:
				ui.ask(SIZES["length"], U.start_value("10", "mm"), func(e: String) -> void: ui.exec({"cmd": "feature.edit", "feature": tid, "length": e}))
		"full_path":   # With a distance, the copies do not use the full path.
			var pid: int = ui._shown
			if str(ui._feature(pid).get("step", "")) != "":
				ui.exec({"cmd": "feature.edit", "feature": pid, "step": ""})
			else:
				ui.ask(SIZES["step"], U.start_value("10", "mm"), func(e: String) -> void: ui.exec({"cmd": "feature.edit", "feature": pid, "step": e}))
		"option":
			var now: bool = ui._feature(ui._shown).get(a, false)
			var cmd := {"cmd": "feature.edit", "feature": ui._shown, a: not now}
			if a == "through" and now and ui._feature(ui._shown).get("type") == "fill":
				var fill_id: int = ui._shown
				var c := Choice.make("cut")
				ui.ask("Depth", U.start_value("2", "mm"), func(e: String) -> void:
					if not Choice.refused(ui, e):
						ui.exec({"cmd": "feature.edit", "feature": fill_id, "depth": Choice.fill_value(c, e)}))
				ui.keypad.add_choice(c)
			elif a in ["through", "to_next"] and now and str(ui._feature(ui._shown).get("length", "")) == "":
				ui.ask("Length", U.start_value("10", "mm"), func(e: String) -> void:
					cmd["length"] = e
					ui.exec(cmd))
			else:
				ui.exec(cmd)
		"base_point":
			ui.table.visible = false
			ui.part.change_base(ui._shown)
		"elements":
			ui.table.visible = false
			ui.part.change_elements(ui._shown)
		"wall":
			var wid: int = ui._shown
			if ui._feature(wid).has("thin"):
				ui.exec({"cmd": "feature.edit", "feature": wid, "thin": ""})
			else:
				ui.ask_live(SIZES["thin"], U.start_value("2", "mm"), func(e: String) -> Dictionary: return {"cmd": "feature.edit", "feature": wid, "thin": e})
		"chamfer_type":   # The shape stays the same until the user changes the new value.
			var bevel: Dictionary = ui._feature(ui._shown)
			if bevel.get("type") == "fillet" and bevel.has("radius2"):
				ui.exec({"cmd": "feature.edit", "feature": ui._shown, "radius2": ""})
			else:
				ui.exec([{"cmd": "feature.edit", "feature": ui._shown, "radius2": str(bevel.get("radius", "2"))}, {"cmd": "feature.edit", "feature": ui._shown, "angle": "45"}, {"cmd": "feature.edit", "feature": ui._shown, "angle": ""}][_chamfer_type(bevel)])
		"section_up", "section_off":
			var parts := PartEditor.sections(ui._feature(ui._shown))
			var part_: int = parts.pop_at(int(a))
			if k == "section_up":
				parts.insert(int(a) - 1, part_)
			ui.exec({"cmd": "feature.edit", "feature": ui._shown, "sketches": parts})
		"orientation":   # Only a shape that turns with the path can have a twist.
			var turns: Array = PartEditor.TURNS.keys()
			var next: String = turns[(turns.find(ui._feature(ui._shown).get("orientation", "path")) + 1) % turns.size()]
			ui.exec({"cmd": "feature.edit", "feature": ui._shown, "orientation": next}.merged({"twist": ""} if next != "path" and ui._feature(ui._shown).has("twist") else {}))
		"wall_side":
			var sides := ["both", "one", "other"]
			ui.exec({"cmd": "feature.edit", "feature": ui._shown, "thin_side": sides[(sides.find(ui._feature(ui._shown).get("thin_side", "both")) + 1) % 3]})
		"plane_axis":
			ui.exec({"cmd": "feature.edit", "feature": ui._shown, "angle": ui._feature(ui._shown).get("angle", "0"), "axis": "Y" if ui._feature(ui._shown).get("axis", "X") == "X" else "X"})
		"plane_turn":
			ui.exec({"cmd": "sketch.set_plane", "sketch": ui._shown, "turn": (int(ui._feature(ui._shown).get("turn", 0)) + 90) % 360})
		"datum_next":   # Each push gives the next result of the selection.
			ui.exec({"cmd": "feature.edit", "feature": ui._shown, "solution": (int(ui._feature(ui._shown).get("solution", 0)) + 1) % maxi(1, int(ui._feature(ui._shown).get("solutions", 1)))})
		"datum_move":
			var did: int = ui._shown
			var i := int(a)
			var move: Array = ui._feature(did).get("move", ["0", "0", "0"]).duplicate()
			ui.ask_live("Movement %s" % "XYZ"[i], DatumTool.text(move[i]), func(e: String) -> Dictionary:
				move[i] = e
				return {"cmd": "feature.edit", "feature": did, "move": move.duplicate()})
		"plane_over":
			ui.exec({"cmd": "sketch.set_plane", "sketch": ui._shown, "over": not ui._feature(ui._shown).get("over", false)})
		"release":
			ui.exec({"cmd": "sketch.release", "sketch": ui._shown})
		"plane_tool":
			ui.table.visible = false
			ui.part.cancel()
			ui.part.select_sketch(ui._shown)
			ui.action(a)
		"copy":
			ui.part.copy(a, [ui._shown] as Array[int])
		"mesh_level":
			ui.MeshEditor.set_smooth(ui, ui._shown, (int(ui._feature(ui._shown).get("smooth", 0)) + 1) % 4)

static func _feature_sizes(f: Dictionary) -> Array:
	return SIZES.keys().filter(func(k: String) -> bool:
		if k == "length" and f.get("to_face", false) or f.get("type") == "import" and k in ["scale", "rx", "ry", "rz"]:
			return true
		if k == "length2" and f.get("to_face2", false):
			return true
		if f.get("kind", "") == "plate" and k in GridBoxTool.BOX_ONLY:
			return false
		return f.has(k) and str(f[k]) != "" and not (k == "length" and f.get("through", false)))

## True if this pad or pocket can start at a different place than its sketch.
static func can_begin(f: Dictionary) -> bool:
	return f.get("type") in ["pad", "pocket"] and not f.get("symmetric", false) and not f.get("through2", false) and not f.has("length2") and not f.get("to_face2", false) and not f.get("begin_face", false)

## The sizes that the user can also add to this feature, or remove from it.
static func _more_sizes(f: Dictionary) -> Array:
	match f.get("type"):
		"pad", "pocket":
			return (["length2"] if not f.get("symmetric", false) and not f.get("through2", false) else []) + ["taper"] + (["gap"] if f.get("to_face", false) or f.get("to_next", false) else []) + (["begin"] if can_begin(f) else []) + (["gap2"] if f.get("to_face2", false) else [])
		"revolve", "groove":
			return ["angle2"]
		"pipe":
			return (["bend"] if not f.get("smooth", false) and f["points"].size() > 2 else []) + (["wall"] if int(f.get("sketch", 0)) == 0 else [])
		"bolt", "nut":
			return ["pitch", "width", "height", "clearance"]
		"thread":
			return ["clearance"]
		"boolean":
			return ["clearance"] if f.get("op") == "cut" else []
		"fill":
			return ["angle"] + (["length"] if f.get("shape") == "slot" else [])
		"place":
			return ["distance", "angle", "x", "y"]
		"hinge":
			return ["border", "count"]
		"grid_box":
			return GridBoxTool.more_sizes(f)
		"lid":
			return LidTool.more_sizes(f)
		"datum":
			return DatumTool.more_sizes(f)
		"screws":
			return ScrewTool.more_sizes(f)
		"screw_post":
			return PostTool.more_sizes(f)
		"pins":
			return ["pin_angle"] if f.get("shape", "round") != "round" else []
		"sweep":
			return (["twist"] if f.get("orientation", "path") == "path" else []) + ["scale_end"]
		"gear":
			return GearTool.more_sizes(f)
		"hole":
			return ["insert_diameter"] if f.get("fit") == "insert" else ["nut_gap", "nut_angle", "nut_offset", "nut_slot", "nut_width", "nut_depth"] if str(f.get("nut", "")) != "" and str(f.get("screw", "")) != "" else []
	return []

static func _chamfer_type(f: Dictionary) -> int:
	return 1 if f.has("radius2") else 2 if f.has("angle") else 0

static func _size_name(f: Dictionary, k: String) -> String:
	if f.get("type") == "gear" and k == "height" and GearTool.is_bevel(f):
		return "Length of the teeth"
	if f.get("type") == "gear" and f.get("worm", false) and k in ["teeth", "height"]:
		return "Number of starts" if k == "teeth" else "Length"
	if f.get("full", false) and k in ["step", "step2"]:
		return "Full length" if k == "step" else "Full length of the second direction"
	return "Height of the bar" if k == "rim" and f.get("rack", false) else "Width" if k == "pin_size" and f.get("shape", "round") != "round" else SIZES_OF.get(f.get("type"), {}).get(k, SIZES[k])

## Shows the table of a new feature.
func _made(r: Dictionary) -> void:
	if r.get("ok", false):
		ui._shown = int(r["feature"])
		ui._show_table("feature", false)

func _factor(f: Dictionary) -> float:
	return float(ui.cad.exec({"cmd": "eval", "expr": str(f.get("factor", "1"))}).get("value", 1.0))

## A pad or a pocket that stops at a face has no length.
static func _size_text(f: Dictionary, k: String, ui: Node = null) -> String:
	if k == "depth" and f.get("type") == "fill" and Choice.negative(ui, str(f.get(k, ""))):
		return U.size_text(Choice.opposite(str(f[k])))
	return "Up to a face" if k == "length" and f.get("to_face", false) or k == "length2" and f.get("to_face2", false) else U.size_text(str(f[k])) if _unit(k, str(f.get("type"))) == "mm" else str(f.get(k, "1" if k == "scale" else "0"))

## The position of a solid in one direction: a number or an expression.
static func _place(f: Dictionary, i: int) -> String:
	var v: Variant = f.get("at", [0, 0, 0])[i]
	return v if v is String else U.num(float(v))

static func _unit(size: String, type: String = "") -> String:
	return "" if type == "scale" else "\u00b0" if size in ["taper", "angle", "around", "angle2", "nut_angle", "pin_angle", "pressure", "helix", "shaft", "twist", "rx", "ry", "rz"] else "" if size in ["along", "columns", "rows", "units", "spaces_x", "spaces_y", "count", "turns", "teeth", "bevel", "scale", "factor", "scale_end"] else "mm"

## The cells for the position of one point of a pipe
static func _pipe_cells(n: int, q: Variant) -> Array:
	if q is String:   # The point follows a solid.
		return [{"id": "pipe_free:%d" % n, "text": "On a corner. Make free" if q == "corner" else "On construction. Make free" if q == "construction point" else "On a centre. Make free", "w": 0.6}]
	return [0, 1, 2].map(func(k: int) -> Dictionary: return {"id": "pipe_at:%d:%d" % [n, k], "text": U.size_text(str(q[k]) if q[k] is String else U.num(float(q[k]))), "w": 0.2})

## The points of a pipe for the core. The point n gets a new position, or goes away.
func _pipe_points(id: int, n: int, to: Variant) -> Array:
	var out: Array = []
	for i: int in ui._feature(id)["points"].size():
		if i != n:
			out.append({"keep": i})
		elif to != null:
			out.append(to)
	return out

## The fields for a new type of hole. An insert has its own depth, so the hole then needs a new one.
static func _fit(f: Dictionary, fit: String) -> Dictionary:
	var out := {"fit": fit}
	if fit == "insert":
		out["nut"] = ""
	elif f.get("fit") == "insert" and str(f.get("length", "")) == "":
		out["through"] = true
	return out

func _screws() -> Array:
	return ui.cad.exec({"cmd": "screw_sizes"}).get("sizes", [])
