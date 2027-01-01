# SPDX-License-Identifier: LGPL-2.1-or-later
# Shows the solids and makes the features of the part: pad, pocket, sweep, patterns and other commands.
extends RefCounted

const U := preload("util.gd")
const Actions := preload("actions.gd")
const SketchView := preload("sketch_view.gd")
const PullHandle := preload("pull_handle.gd")
const PipeTool := preload("pipe_tool.gd")
const FillTool := preload("fill_tool.gd")
const Pins := preload("pins.gd")

## Steps of each command. A step with "?" at the end takes many elements.
const STEPS := {
	"pad": ["sketch", "pull"], "pocket": ["sketch", "pull"], "hole": ["points", "diameter", "pull"],
	"revolve": ["sketch", "line", "angle"], "groove": ["sketch", "line", "angle"],
	"sweep": ["sketch", "path"], "sweep_cut": ["sketch", "path"], "loft": ["sketches?"], "edit_sections": ["sketches?"], "edit_path": ["path"],
	"box": ["at", "x", "y", "z"], "cylinder": ["at", "radius", "height"], "sphere": ["at", "radius"],
	"cone": ["at", "radius", "radius2", "height"], "torus": ["at", "radius", "radius2"], "gear": ["at", "module", "teeth", "height"],
	"bolt": ["at", "diameter", "length", "clearance"],
	"far_sketch": ["plane", "offset"],
	"angle_sketch": ["plane", "hinge", "tilt"], "model_plane": ["guide"], "points_sketch": ["corner1", "corner2", "corner3"],
	"fillet": ["edge?", "radius"], "chamfer": ["edge?", "radius"], "shell": ["face?", "thickness"],
	"draft": ["face?", "neutral", "angle"], "thread": ["face?", "pitch"], "remove_faces": ["face?"], "move_faces": ["face?"], "helix": ["sketch", "line", "pitch", "turns"],
	"join": ["body", "body2"], "subtract": ["body", "body2", "clearance"], "common": ["body", "body2"],
	"mirror3d": ["plane"], "polar3d": ["axis", "count", "angle"], "linear3d": ["axis", "count", "step"], "path3d": ["path", "count"], "points3d": ["places", "base"],
	"move_solid": ["from", "to"], "place": ["own", "other", "place?"], "split": ["body", "knife"], "lid": ["rim"], "pins": ["pin"], "scale": ["body", "factor"], "edit_corner": ["corner"], "copy_solid": ["from", "to"], "new_sketch": ["plane"],
	"change_plane": ["sketch_any", "plane"], "copy_sketch": ["sketch_any", "plane"], "wall": ["sketch_any", "thin", "pull"], "rib": ["sketch_any", "thickness"],
	"pipe": ["way", "diameter", "bend", "wall"], "edit_points": ["way"],
	"fill_pattern": ["filled", "size", "wall", "border", "fill"],
	"edit_edges": ["edge?"], "edit_faces": ["face?"], "edit_body": ["body"],
	"areas": ["area?"],
}
## These tools can use only some of the areas between the lines of a sketch.
const AREA_TOOLS := ["pad", "pocket", "revolve", "groove", "sweep", "sweep_cut", "helix", "fill_pattern"]
## These tools can also use a plane on a round face, across a line, or in the middle of two faces.
const SKETCH_PLANES := ["new_sketch", "change_plane", "copy_sketch"]
const PLANE_KEYS := ["plane", "body", "face", "face2", "body2", "at", "angle", "across", "across_sketch", "end"]
const COPIES := ["mirror3d", "polar3d", "linear3d", "path3d", "points3d"]
## The user changes the edges or the faces of these features. The model then shows the solid before the feature.
const EDITS := {"fillet": "edit_edges", "chamfer": "edit_edges", "shell": "edit_faces", "draft": "edit_faces", "thread": "edit_faces", "remove_faces": "edit_faces", "move_faces": "edit_faces", "fill": "edit_faces", "loft": "edit_sections",
	"sweep": "edit_path", "path_pattern": "edit_path", "pipe": "edit_points"}
const HOW := {
	"sketch_any": "Select a sketch.", "sketch": "Select a closed sketch.", "sketches?": "Select two sketches or more, in sequence. The first or the last one can have only one point. Then push A.", "path": "Select the sketch of the path, edges of a solid, or a pipe.",
	"filled": "Point to a flat face, or select a closed sketch. The pattern fills it.",
	"fill": "Pull the trigger to accept. Push the thumbstick in to type a depth.",
	"way": "Pull the trigger at each point. Pull a point to move it. Hold A for a straight direction.",
	"points": "Point to a flat face, or select a sketch with points or circles. Each one becomes a hole.",
	"places": "Select a sketch with points or circles. Each one gets a copy.",
	"base": "Select the point of the first shape. For the pink point, push A.",
	"pull": "Pull to the length. Pull the trigger to accept. Push the thumbstick in to type a value.",
	"line": "Select the axis: a line of the sketch, or the red or green axis.",
	"at": "Set the position.", "edge?": "Select edges, or a face for all its edges. Then push A.", "face?": "Select the faces. Then push A.",
	"area?": "Point to a shape of the sketch and pull the trigger. Pull again to remove it. Then push A.",
	"body": "Select the first solid.", "body2": "Select the second solid.",
	"plane": "Select a plane or a flat face.", "guide": "Select a line or an edge for a plane across it, a round face for a plane on it, or the first of two flat faces.",
	"face2": "Select the second flat face. The plane is in the middle.", "axis": "Select the X, Y or Z axis, a straight or round edge, or a round face.",
	"from": "Select a point of the solid to move, for example a corner.", "to": "Select the new position of this point. To type the distances, push A.",
	"knife": "Select a plane, a flat face, or a line of a sketch. It divides the solid.",
	"rim": "Select the flat face around the opening of a box, or the top of a closed solid.",
	"pin": "Point to the cut face. The trigger sets a pin, or removes the pin at this place. Push A to complete.",
	"own": "Select a face, a hole or a round edge of the solid that moves.", "other": "Select the face or the hole of the other solid.",
	"place?": "Push A to accept. Thumbstick up or down: turn it over. Left or right: turn it by 90 degrees. Push the thumbstick in to type a distance. For a second hole, select the two holes.",
	"corner": "Select the corner that does not move.",
	"hinge": "Select the line that the new plane turns about: an axis or a straight edge.",
	"neutral": "Select the flat face that keeps its size. For the bottom of the solid, push A.",
	"corner1": "Select a corner of the solid. It becomes the origin.", "corner2": "Select the second corner. It gives the X direction.", "corner3": "Select the third corner.",
}
## The instruction for the faces is different for these tools.
const FACES := {"shell": "Select the faces to open. Then push A.", "draft": "Select the faces to tilt. Then push A.",
	"thread": "Select a cylinder or a round hole. Then push A.", "remove_faces": "Select all faces of a hole, a round edge or a text, or one face of a thread. Then push A.",
	"move_faces": "Select flat faces, or round faces for a new radius. Then push A."}
const CHAMFERS := ["One size", "Two sizes", "Size and angle"]
## Coarse ISO threads: outer diameter and pitch in mm.
const THREADS := [[2.0, 0.4], [2.5, 0.45], [3.0, 0.5], [4.0, 0.7], [5.0, 0.8], [6.0, 1.0], [8.0, 1.25], [10.0, 1.5], [12.0, 1.75], [14.0, 2.0], [16.0, 2.0],
	[18.0, 2.5], [20.0, 2.5], [22.0, 2.5], [24.0, 3.0], [27.0, 3.0], [30.0, 3.5]]
const ASK := {
	"module": ["Module: size of the teeth", "1", "mm"], "teeth": ["Number of teeth", "20", ""],
	"factor": ["Scale factor. 1.5 is 150 %", "2", ""],
	"angle": ["Angle", "360", "\u00b0"], "x": ["Size X", "20", "mm"], "y": ["Size Y", "20", "mm"], "z": ["Size Z", "20", "mm"],
	"radius2": ["Radius at the top", "5", "mm"], "offset": ["Distance from the plane", "20", "mm"], "tilt": ["Angle of the plane", "45", "\u00b0"],
	"thin": ["Thickness of the wall", "2", "mm"], "diameter": ["Diameter of the hole", "5", "mm"], "radius": ["Radius", "", "mm"], "height": ["Height", "20", "mm"], "thickness": ["Wall thickness", "2", "mm"],
	"clearance": ["Gap around the second solid. 0 = no gap", "0", "mm"],
	"count": ["Number of copies, with the first", "4", ""], "step": ["Distance between copies", "20", "mm"],
	"bend": ["Radius of the corners. 0: sharp corners", "", "mm"], "wall": ["Wall. 0 makes a pipe without a hole", "0", "mm"],
	"size": ["Size of one shape", "8", "mm"], "border": ["Border without shapes", "3", "mm"],
	"pitch": ["Pitch: distance between two turns", "5", "mm"], "turns": ["Number of turns", "5", ""],
}
const NOT_CLOSED := "This sketch has no closed shape, or its lines cross. Select a closed sketch."
const SIDES := ["One side", "Two sides", "Through all", "Two lengths"]
const THROUGH := 2
const TWO_LENGTHS := 3       # The user pulls the two directions, one after the other.
const OPS := ["new", "add", "cut"]
const LINK_NAME := {"new": "Independent copy", "follow": "The copy follows the first sketch"}   # For "Copy sketch"
## The number pad has these questions for "Bolt and nut".
const BOLT := {"diameter": "Diameter of the thread. 6 = M6", "length": "Length without the head", "clearance": "Gap between the threads. 0 = no gap"}
const WAYS := {"": "Closed on all sides", "z": "Open up", "-z": "Open down", "x": "Open to the X side", "-x": "Open away from X", "y": "Open to the Y side", "-y": "Open away from Y"}   # For "Subtract"
const COPY_NAME := {"add": "Join", "new": "New solid"}   # The copies of a mirror or a pattern.
const OP_NAME := {"new": "New solid", "add": "Add", "cut": "Cut"}
## The user selects add, cut or new solid for these tools.
const LIDS := {"edge": "With an edge", "snap": "With a snap", "screws": "With screws"}
const KEEP := {"both": "Keep the two sides", "front": "Keep the front", "back": "Keep the back"}
const TURNS := {"path": "Turns with the path", "fixed": "Keeps its direction", "upright": "Stays upright"}   # The shape of a sweep
const LOFTS := ["Straight", "Smooth", "Straight, closed", "Smooth, closed"]   # "Closed" connects the last sketch to the first one.
const WALL_SIDES := {"both": "Thickness on the two sides", "one": "Thickness on one side", "other": "Thickness on the other side"}
const SHAPES := ["pad", "wall", "revolve", "sweep", "pipe", "loft", "helix", "box", "cylinder", "sphere", "cone", "torus", "gear", "bolt"]
const HEADS := ["Plain", "Counterbore", "Countersink", "Nut at the end"]
const NUT := 3               # Only for a screw.
const SCREW_HEADS := ["none", "counterbore", "countersink"]   # The same types in the core.
const PLANES := {"XY": Vector3.BACK, "XZ": Vector3.UP, "YZ": Vector3.RIGHT}
const SPOT := 0              # Id of the temporary sketch for a hole on a face.
const DEEP_ANGLE := 0.035    # The pointer can move this angle (2 degrees) before it releases an element behind others.
## The axes of each base plane in the core: X and Y of the sketch.
const PLANE_AXES := {"XY": {"X": "X", "Y": "Y"}, "XZ": {"X": "X", "Z": "Y"}, "YZ": {"Y": "X", "Z": "Y"}}
const AXES := {"X": Vector3.RIGHT, "Y": Vector3.UP, "Z": Vector3.BACK}
const SOLID_COLOR := Color("9fb4c8")
const EDGE_COLOR := Color("16202c")
## The user selects one of these colors for a solid. The first one is the normal color.
const COLORS := {"Grey": SOLID_COLOR, "White": Color("e8e8e4"), "Black": Color("3c4046"), "Red": Color("d9534f"), "Orange": Color("e8923a"),
	"Yellow": Color("e6cf4a"), "Green": Color("5cb06a"), "Blue": Color("4a8fdc"), "Violet": Color("9a72d0")}
const AXIS_COL := {"X": Color("f25a5a"), "Y": Color("66d966"), "Z": Color("5a8cff")}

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
var _ahead := {}             # The plane that the element below the pointer gives.
var _ahead_key := ""
var _mark := Vector3.ZERO    # The middle of the shapes to copy.
var _size := 5.0             # Diameter of the hole, for the preview.
var _screw := {}             # Sizes of the selected screw, or {}.
var _spots := {}             # The last flat face below the pointer, and its centres, for a position.
var _axes := {}              # [solid, "edge" or "face", number] -> true if a pattern can use it as an axis. Empty after a change.
var _pipes := {}             # [solid, face] -> the pipe that made the face, or 0. Empty after a change.
var _edges := MeshInstance3D.new()   # The edges of all solids that the user can see.
var _pulled := 0                     # The new "Move faces". Its arrow is visible until the user selects something.
var _last := 0                       # Result of last_feature() for the state `_last_of`.
var _last_of := {}
var _edges_of: Array = []            # The numbers of these solids.
var _ghost_of: Array = []            # The solid of `_ghost` and its mesh.
var _ghost := MeshInstance3D.new()   # The lines of the solid at its new position.
var _flat := {}              # The last flat face below the pointer, with the points that a hole can use.
var marked := 0              # Feature that the pointer shows in the history, or 0.
var reach := 0.25            # Length of the visible ray, in metres.
var spoken := ""             # Size from a voice command, such as "extrude ten". The first size step uses it.

var spoken2 := ""            # Second spoken size.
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
var _hit := {}               # The solid below the pointer.
var _deep := {}              # The element that the thumbstick selected, also behind other elements.
var filling := FillTool.new()  # The last step of "Fill with pattern"
var pipe := PipeTool.new()    # The points of a pipe
var _over := ArrayMesh.new()
var _face_mesh := ArrayMesh.new()
var _face_key := ""
var _used := {}
var _later := {}              # Features after the marker of the history. They have no effect.
var _face_node: MeshInstance3D
var _face_mat: Material
var _other: Array = [null, null]   # Materials of the section view: {color: material} for solids, a material for edges, or null.
var _mats := {}              # Color -> material
var _edge_mat: StandardMaterial3D
var _clear := false          # The solids are transparent.
var pins := Pins.new()

func setup() -> void:
	pipe.part = self
	filling.part = self
	pins.setup(ui)
	handle.ui = ui
	handle2.ui = ui
	handle2.side = 2
	for a: Array in [[_face_mesh, 3], [_over, 4]]:
		var m := MeshInstance3D.new()
		m.mesh = a[0]
		m.material_override = U.flat_material(true, a[1])
		ui.model.add_child(m)
		if a[0] == _face_mesh:
			_face_node = m
			_face_mat = m.material_override
	_ghost.material_override = U.flat_material(true, 3)
	_ghost.material_override.albedo_color = U.C_ACCENT
	_ghost.visible = false
	ui.model.add_child(_ghost)
	ui.model.add_child(_edges)
	_edge_mat = StandardMaterial3D.new()
	_edge_mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	_edge_mat.albedo_color = EDGE_COLOR
	_edges.material_override = _edge_mat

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
			_paint(id)
		elif changed is Array and not changed.has(id):
			continue
		var d: Dictionary = bodies[id]
		var m: ArrayMesh = ui.cad.body_mesh(id)
		d["mesh"] = m
		d["node"].mesh = m
		d["full"] = m != null and m.get_surface_count() > 0
		d["solid"] = d["full"] and not is_hidden(id)   # The core finds the triangle below the pointer (pick_ray).
		d.erase("flat")
		d.erase("corners")
		d.erase("made")
	for id: int in bodies.keys():
		if not keep.has(id):
			bodies[id]["node"].queue_free()
			bodies.erase(id)
	if ["body", "axis_body", "plane_body"].any(func(k: String) -> bool: return _points_to(int(data.get(k, 0))) and not bodies.has(int(data[k]))):
		cancel()
	_flat = {}
	_spots = {}
	_axes = {}
	_pipes = {}
	_face_key = ""
	# Face numbers can change, but not in a solid that is the same.
	sel = sel.filter(func(s: Dictionary) -> bool: return s["kind"] == "sketch" or (changed is Array and not changed.has(int(s.get("body", 0))) and bodies.has(int(s.get("body", 0)))))
	if tool == "areas":   # The sketch did not change.
		pass
	elif changing():   # The numbers are for the solid before the feature. Only the lines are new.
		for s in picks:
			s.erase("line")
	elif want() != "sketches?":   # The sections of a loft are sketches, not solids.
		picks.clear()
	_deep = {}
	handle.refresh()
	handle2.refresh()
	_edges_of = [0]   # Always make the edges again.
	_join_edges()

## One mesh has the edges of all solids that the user can see. Thus they need one draw call, not one for each solid.
func _join_edges() -> void:
	var all := bodies.keys().filter(func(id: int) -> bool: return bodies[id]["solid"])
	if all != _edges_of:
		_edges_of = all
		_edges.mesh = ui.cad.bodies_edges(PackedInt32Array(all))

## True if the command in work uses a point, a face or an edge of this solid.
func _points_to(id: int) -> bool:
	return id != 0 and (((data.has("spot") or data.has("from") or want() == "other") and int(data["body"]) == id) or int(data.get("axis_body", 0)) == id or int(data.get("plane_body", 0)) == id)

## The name, the color, "hidden" and the print side of a solid. {}: nothing is set.
func look(id: int) -> Dictionary:
	var all: Dictionary = ui.state.get("solids", {})
	return all.get(str(id), {})

func is_hidden(id: int) -> bool:
	return look(id).get("hidden", false) or ui.clay.replaced.has(id)

## The name of a solid. Without a name, it is the name of its first feature.
func solid_name(id: int) -> String:
	var n := str(look(id).get("name", ""))
	return n if n != "" else str(ui._feature(id).get("name", "Solid %d" % id))

func color_of(id: int) -> Color:
	return Color.from_string(str(look(id).get("color", "")), SOLID_COLOR)

func hidden_solids() -> int:
	var n := 0
	var all: Dictionary = ui.state.get("solids", {})
	for k: String in all:   # Only solids with a name, a color or "hidden" are in this list.
		n += int(all[k].get("hidden", false) and bodies.has(int(k)))
	return n

func _paint(id: int) -> void:
	var c := color_of(id)
	var m: Material = _other[0].get(c) if _other[0] != null else null
	if m == null:
		if not _mats.has(c):
			var s := StandardMaterial3D.new()
			s.albedo_color = c
			s.roughness = 0.55
			_mats[c] = s
			_set_clear(s)
		m = _mats[c]
	bodies[id]["node"].material_override = m

func _set_clear(m: StandardMaterial3D) -> void:
	m.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA if _clear else BaseMaterial3D.TRANSPARENCY_DISABLED
	m.albedo_color.a = 0.35 if _clear else 1.0

## The section view gives its materials: {color: material} for the solids. null: the normal materials.
func use_materials(solid: Variant, edge: Material, face: Material) -> void:
	if _other[0] == solid and _other[1] == edge:
		return
	_other = [solid.duplicate() if solid != null else null, edge]
	_face_node.material_override = face if face != null else _face_mat
	for id: int in bodies:
		_paint(id)
	_edges.material_override = edge if edge != null else _edge_mat

func edge_material() -> Material:
	return _edge_mat

func is_solid(n: Node) -> bool:
	return bodies.values().any(func(b: Dictionary) -> bool: return b["node"] == n)

func is_edges(n: Node) -> bool:
	return n == _edges

func load_state(st: Dictionary) -> void:
	handle.refresh()
	handle2.refresh()
	for id: int in bodies:
		_paint(id)
		bodies[id]["solid"] = bodies[id].get("full", false) and not is_hidden(id)
	_join_edges()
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
	if want() in ["place?", "pin"] and ui._feature(int(data["feature"])).is_empty():   # Undo removed it.
		cancel()
	if changing() and int(st.get("show_before", 0)) != int(data["feature"]):   # Undo or a new part stopped the change.
		cancel()

## active: the open sketch, 0 for the part, or -1 to hide the full part.
func show_mode(active: int) -> void:
	var looks: Dictionary = ui.state.get("solids", {})
	for id: int in bodies:
		bodies[id]["node"].visible = active != -1 and (looks.is_empty() and ui.clay.replaced.is_empty() or not is_hidden(id))
	_edges.visible = active != -1
	for id: int in sketches:
		sketches[id].visible = id == active or (active == 0 and not _later.has(id) and (not _used.has(id) or want().begins_with("sketch") or want() in ["path", "points", "filled", "places", "base", "knife", "guide"] or _selected_sketch() == id or (tool == "areas" and int(data["sketch"]) == id)))
	var clear: bool = active != 0 or ui.scan.colored() or want() == "pin"   # The points and the pins in the solid must be visible.
	if clear != _clear:
		_clear = clear
		for c: Color in _mats:
			_set_clear(_mats[c])
	if active != 0:
		_over.clear_surfaces()
		_ghost.visible = false
		_face_mesh.clear_surfaces()
		_face_key = ""

func bounds() -> AABB:
	var a := AABB()
	var first := true
	for id: int in bodies:
		if not bodies[id]["solid"]:
			continue
		var b: AABB = (bodies[id]["mesh"] as ArrayMesh).get_aabb()
		a = b if first else a.merge(b)
		first = false
	for id: int in sketches:
		if not sketches[id].visible or sketches[id].lines.is_empty():
			continue
		var r: Rect2 = sketches[id].bounds()
		for p: Vector2 in [r.position, r.end]:
			var q: Vector3 = sketches[id].transform * Vector3(p.x, p.y, 0)
			a = AABB(q, Vector3.ZERO) if first else a.expand(q)
			first = false
	return a

# --- Commands ---

func want() -> String:
	if data.has("guide"):   # The user pushed A for more planes.
		return "face2" if data["guide"] == 2 else "guide"
	return "" if tool == "select" or step >= STEPS[tool].size() else STEPS[tool][step]

func action(t: String) -> void:
	ui.section.moving = false
	var sketch := _sketch_now()
	if tool == "areas" and not data.has("feature") and t in AREA_TOOLS:   # The tool uses the areas that the user selected.
		_choose(sketch, _points_of(picks))
	if changing():
		cancel()
	match t:
		"areas":
			if tool in AREA_TOOLS and data.has("sketch") and can(t):
				_open_areas(int(data["sketch"]), data.get("areas", []), 0, tool)
			elif selected_feature() != 0 and can(t):
				change_areas(selected_feature())
			elif sketch != 0 and tool == "select" and can(t):
				_open_areas(sketch, _shapes.get("areas", []))
			elif tool != "areas":
				ui.toast("Select a sketch with two or more shapes first.", true)
			return
		"wall" when tool in ["pad", "pocket"] and want() == "pull":   # The tool continues with a wall and not with a full shape.
			_ask_wall()
			return
		"taper":
			_ask_taper()
			return
		"edit_edges", "edit_faces", "edit_sections", "edit_path", "edit_points":
			if can(t):
				change_elements(selected_feature())
			else:
				ui.toast("Select a face of a loft first." if t == "edit_sections" else "Select a face of a pipe first." if t == "edit_points" else "Select a face of a sweep or a path pattern first." if t == "edit_path" else "Select a face of a fillet, a chamfer, a shell, a draft or a thread first.", true)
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
		"smooth_edges", "all_edges":
			_more_edges(t)
			return
		"hide_feature":
			if selected_feature() != 0:
				ui._on_table("hide:%d" % selected_feature())
				ui.toast("The feature is hidden. To show it again, open the history.")
			return
		"delete":
			if _selected_sketch() != 0:
				ui.exec({"cmd": "feature.delete", "feature": _selected_sketch()})
			elif selected_feature() != 0:
				ui._on_table("kill:%d" % selected_feature())
			else:
				ui.toast("Select a sketch or a face of the feature first.", true)
			return
		"hide_solid", "only_solid", "show_solids", "print_side", "supports", "support_limit":
			_solid_action(t)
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

## True if the selected face is the print side of its solid.
func is_print_side() -> bool:
	return can("print_side") and int(look(int(sel[0]["body"])).get("print_face", 0)) == int(sel[0]["n"])

func _solid_action(t: String) -> void:
	var l := selected_solids()
	if t == "show_solids":
		ui.exec({"cmd": "solid.show"})
		ui.toast("All solids are visible.")
	elif t == "print_side":
		if not can(t):
			ui.toast("Select the flat face that goes on the printer first.", true)
			return
		var body := int(sel[0]["body"])
		var off := is_print_side()
		if ui.exec({"cmd": "solid.set", "body": body, "print_face": 0 if off else int(sel[0]["n"])}).get("ok", false):
			ui.toast("The print side of %s is removed." % solid_name(body) if off else "Print side: STL, 3MF and OBJ files have this face at the bottom. The model does not move.")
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
	elif t == "only_solid":
		if ui.exec({"cmd": "solid.show", "body": l[-1]}).get("ok", false):
			ui.toast("Only %s is visible. To see all solids, use \"Show all solids\"." % solid_name(l[-1]))
	else:
		hide_solids(l)

func hide_solids(l: Array[int]) -> void:
	var names := ", ".join(l.map(solid_name))
	ui.exec({"cmd": "group.begin", "name": "Hide a solid"}, true)
	for id in l:
		ui.exec({"cmd": "solid.set", "body": id, "hidden": true})
	ui.exec({"cmd": "group.end"}, true)
	_no_arrows()
	ui.toast("%s: hidden. The part does not change." % names)

## Starts a mirror or a pattern of these features.
func copy(t: String, l: Array[int]) -> void:
	ui.table.visible = false
	sources = l.duplicate()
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
	return out

static func can_copy(f: Dictionary) -> bool:
	return not f.is_empty() and not f.get("type") in ["sketch", "fillet", "chamfer", "shell", "boolean", "mirror", "polar", "linear", "path_pattern", "point_pattern", "draft", "thread", "transform", "place", "split", "lid", "pins", "scale", "remove_faces", "move_faces"]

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
	var sketch := _sketch_now()
	tool = t
	step = 0
	data = start.duplicate()
	side = 0
	op = "add" if t in COPIES or t in ["pad", "wall", "revolve", "sweep", "pipe", "loft", "helix"] and not bodies.is_empty() else "both" if t == "split" else "edge" if t == "lid" else "new"
	picks.clear()
	# Use the selection for the first steps.
	head = 0
	pipe.clear()
	filling.clear()
	if tool == "pipe" and sketch != 0 and (sketches[sketch] as SketchView).closed:   # The selected sketch is the section.
		data["sketch"] = sketch
	var first := want()
	if first in ["sketch", "points", "path", "places", "filled"] and sketch != 0:
		_take({"kind": "sketch", "id": sketch})
		if tool == "areas":   # The sketch is not closed. The user selects the shapes first.
			return
	elif first == "sketches?":
		if sketch != 0 and (_is_tip(sketch) or (sketches[sketch] as SketchView).closed):
			picks.append({"kind": "sketch", "id": sketch})
	elif first == "sketch_any":
		if sketch == 0 and t == "change_plane":
			sketch = _lost_sketch()
		if sketch != 0:
			_take({"kind": "sketch", "id": sketch})
	elif "path" in STEPS[t] and sources.is_empty() and not sel.is_empty() and sel[-1]["kind"] == "edge":   # The selected edges are the path.
		var l := _group()
		_add_path(l[0]["body"], l.map(func(s: Dictionary) -> int: return s["n"]))
		if first == "path":
			next()
	elif first == "edge?" or first == "face?":
		for s in _group():
			if s["kind"] == first.left(-1) and (picks.is_empty() or picks[0]["body"] == s["body"]):
				picks.append(s)
			elif first == "edge?" and s["kind"] == "face" and (picks.is_empty() or picks[0]["body"] == s["body"]):
				_add_edges(s["body"], {"face": s["n"]})
		if not picks.is_empty():
			next()
	elif tool in ["split", "scale"]:
		var of := selected_solids()
		if of.is_empty():
			of.assign(bodies.keys().filter(func(id: int) -> bool: return bodies[id]["solid"]))
		if of.size() == 1:
			data["body"] = of[0]
			if tool == "scale":
				_advance()   # The number pad opens.
			else:
				step = 1
	elif first in ["filled", "rim"]:
		for s in _group():
			if s["kind"] == "face" and _is_flat(s["body"], s["n"]):
				_take(s)
				break
	elif first == "own":
		for s in _group():
			if s["kind"] in ["face", "edge"]:
				_take(s)
				break
	elif first == "plane":
		for s in _group():
			if not sources.is_empty() and _made(s) in sources:   # A feature is not its own mirror plane.
				continue
			if s["kind"] == "face" and (tool != "mirror3d" or _is_flat(s["body"], s["n"])):
				_take(s)
				break
	elif first == "axis":
		for s in _group():
			if _has_axis(s) and (sources.is_empty() or not _made(s) in sources):
				_take(s)
				break
	sel.clear()

func can(t: String) -> bool:
	match t:
		"areas":
			if selected_feature() != 0:
				return can_areas(selected_feature())
			var id := int(data.get("sketch", 0)) if tool in AREA_TOOLS else _selected_sketch()
			return sketches.has(id) and _areas(id).size() > (1 if (sketches[id] as SketchView).closed else 0)
		"pad", "pocket", "revolve", "groove", "helix":
			return not sketches.is_empty()
		"hole":
			return not sketches.is_empty() or not bodies.is_empty()
		"fill_pattern":
			return not bodies.is_empty()
		"sweep", "sweep_cut":   # The path is a second sketch, or edges of a solid.
			return sketches.size() > 1 or not sketches.is_empty() and not bodies.is_empty()
		"loft":
			return sketches.size() > 1
		"change_plane", "copy_sketch", "wall":
			return not sketches.is_empty()
		"rib":
			return not sketches.is_empty() and not bodies.is_empty()
		"all_edges", "section", "points_sketch", "fillet", "chamfer", "shell", "draft", "thread", "remove_faces", "move_faces", "mirror3d", "polar3d", "linear3d", "path3d", "points3d", "move_solid", "copy_solid", "solids", "split", "lid", "scale", "weight", "joint":
			return not bodies.is_empty()
		"print_plate":
			return not bodies.is_empty() or not ui.clay.listed().is_empty()
		"model_plane":
			return not bodies.is_empty() or not sketches.is_empty()
		"pipe":
			return true
		"join", "subtract", "common", "place", "fit_check":
			return bodies.size() > 1
		"thin_walls":
			return ui.thin.on or not ui.thin.solids().is_empty() or not ui.thin.clays().is_empty()
		"pins":
			return pins.split_of(selected_solids(), _pulled) != 0
		"edit_mesh", "insert_part":
			return true
		"edit_sketch":
			return _target_sketch() != 0
		"delete":
			return _selected_sketch() != 0 or selected_feature() != 0
		"edit_feature":
			return target() != 0
		"hide_feature":
			return selected_feature() != 0
		"copy_feature":
			return not _copied().is_empty()
		"hide_solid", "only_solid":
			return not selected_solids().is_empty()
		"show_solids":
			return hidden_solids() > 0
		"supports":
			return ui.supports.on or not ui.supports.solids().is_empty() or can("print_side")
		"print_side":
			return tool == "select" and sel.size() == 1 and sel[0]["kind"] == "face" and _is_flat(sel[0]["body"], sel[0]["n"])
		"taper":
			return want() == "pull" and tool in ["pad", "pocket", "wall"] or tool == "select" and ui._feature(target()).get("type") in ["pad", "pocket"]
		"edit_edges", "edit_faces", "edit_sections", "edit_path", "edit_points":
			return selected_feature() != 0 and EDITS.get(ui._feature(selected_feature()).get("type")) == t
		"smooth_edges":
			return _edges_of_list().size() > 0
		"edit_body":
			return ui._uses_solid(ui._feature(selected_feature()))
	return true

func suggestions() -> Array[String]:
	var out: Array[String] = []
	if tool == "select" and sel.is_empty() and ui.section.on:
		out.append("section")
	if tool == "select" and ui.supports.on and sel.is_empty():
		out.append_array(["supports", "support_limit"])
	if tool == "select" and ui.fits.on and sel.is_empty():   # To the list, which also ends the check.
		out.append("fit_check")
	if tool == "select" and ui.thin.on and sel.is_empty():
		out.append("thin_walls")
	if tool == "select" and sel.is_empty() and ui._feature(_pulled).get("type") == "split" and can("pins"):
		out.append("pins")
	if want() == "edge?":
		out.append_array(["all_edges"] if picks.is_empty() else ["smooth_edges", "all_edges"])
	if tool == "areas" and not data.has("feature") and not picks.is_empty():
		out.append_array(["pad", "pocket", "revolve", "groove"])
	if want() == "pull" and tool in ["pad", "pocket"] and not data.has("thin") or tool == "areas" and not data.has("feature") and not (sketches[int(data["sketch"])] as SketchView).closed:
		out.append("wall")
	if want() in ["pull", "line"] and can("areas"):
		out.append("areas")
	if want() == "pull" and can("taper"):
		out.append("taper")
	if tool != "select":
		return out
	if sel.is_empty():   # The first steps, and the last feature.
		if _lost_sketch() != 0:
			out.append("change_plane")
		if last_feature() == 0:
			return out + (["new_sketch", "box", "cylinder", "sculpture", "open_part", "import", "lessons"] as Array[String])
		out.append_array(["new_sketch", "files"] if hidden_solids() == 0 else ["show_solids", "new_sketch", "files"])
		for t: String in ["edit_feature", "edit_sketch"]:
			if can(t):
				out.append(t)
		return out
	match sel[-1]["kind"]:
		"sketch":
			if _lost_sketch(sel[0]["id"]) != 0:   # First the plane. The other tools do not operate without it.
				return ["change_plane", "edit_sketch", "copy_sketch", "delete"]
			out.append_array(["pad", "pocket", "hole", "revolve", "areas", "edit_sketch", "delete"] if (sketches[sel[0]["id"]] as SketchView).closed else ["wall", "rib", "areas", "hole", "edit_sketch", "delete"])
			out.append_array(["change_plane", "copy_sketch"])
		"face":
			facts()
			var two := _group().size() == 2 and float(_between().get("angle", 90.0)) < 0.01 and _group().all(func(s: Dictionary) -> bool: return _is_flat(s["body"], s["n"]))   # The sketch is then in the middle.
			out.append_array(["thread", "shell"] if sel[-1].get("round", false) else ["model_plane" if two else "new_sketch", "hole", "shell"])
			if sel.size() > 1 or not handle.valid:   # No size controls this face, for example in an import.
				out.append_array(["move_faces", "remove_faces"])
			elif bodies.size() > 1:
				out.append("place")
			if ui._feature(_made(sel[-1])).get("type") == "shell" and _is_flat(sel[-1]["body"], sel[-1]["n"]):
				out.push_front("lid")
		"edge":
			out.append_array(["fillet", "chamfer"])
	if ui._feature(selected_feature()).get("type") == "mesh":
		out.push_front("edit_mesh")
	if selected_feature() != 0:   # The user points to the item that is wrong, and changes the feature that made it.
		out.append_array(["edit_feature", "edit_edges", "edit_faces", "edit_sections", "edit_path", "edit_points", "edit_sketch", "areas", "copy_feature", "hide_feature", "delete", "taper"])
	elif sel.size() > 1:
		out.append("copy_feature")
	if not measured().is_empty():
		out.append("make_variable")
	out = out.filter(func(t: String) -> bool: return can(t))
	out = fit_row(out, ui.mine.tools("part"))
	if is_print_side():   # The user prepares a print.
		out.push_front("supports")
		for t: String in ["hide_feature", "copy_feature", "edit_faces"]:
			if out.size() > 7:
				out.erase(t)
	for t: String in ["hide_solid", "print_side"]:   # Only if there is a free place.
		if out.size() < 7 and can(t) and (t != "hide_solid" or bodies.size() > 1):
			out.append(t)
	if out.size() < 7 and sel.size() == 1 and sel[0]["kind"] == "edge":
		out.append("model_plane")
	return out

## The panel has 7 places. The wheel or the voice also has the tools that go away.
## First the tools with little use go away, then the tools that are also in the row "My tools" (mine).
static func fit_row(tools: Array[String], mine: Array) -> Array[String]:
	var out := tools.duplicate()
	for t: String in ["taper", "copy_sketch", "change_plane", "place"] + mine + ["shell", "hole", "make_variable"]:
		if out.size() > 7:
			out.erase(t)
	return out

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
	return tool in ["edit_edges", "edit_faces", "edit_body", "edit_corner", "edit_sections", "edit_path", "edit_points"] or (tool in ["areas", "change_plane"] and data.has("feature"))

## True if this finished feature can use only some shapes of its sketch.
func can_areas(id: int) -> bool:
	var f: Dictionary = ui._feature(id)
	return f.get("type", "") in AREA_TOOLS and sketches.has(int(f.get("sketch", 0))) and _areas(int(f["sketch"])).size() > 1

## The areas between the lines of a sketch: {at, tris, box}. The result stays until the sketch changes.
func _areas(id: int) -> Array:
	var v: SketchView = sketches[id]
	var old: Dictionary = v.get_meta("areas", {})
	if old.is_empty() or not is_same(old["data"], v.data):
		var out: Array = []
		for a: Dictionary in ui.cad.exec({"cmd": "sketch.areas", "sketch": id}).get("areas", []):
			var l := PackedVector2Array()
			var c: Array = a["triangles"]
			for i in range(0, c.size() - 1, 2):
				l.append(Vector2(c[i], c[i + 1]))
			if l.is_empty():
				continue
			var box := Rect2(l[0], Vector2.ZERO)
			for q in l:
				box = box.expand(q)
			out.append({"at": U.v2(a["at"]), "tris": l, "box": box})
		old = {"data": v.data, "list": out}
		v.set_meta("areas", old)
	return old["list"]

## The number of the area at this point, or -1.
func _area_at(id: int, q: Vector2) -> int:
	var l := _areas(id)
	for i in l.size():
		if (l[i]["box"] as Rect2).grow(1e-6).has_point(q):
			var t: PackedVector2Array = l[i]["tris"]
			for k in range(0, t.size() - 2, 3):
				# Also accept a point on the line between two triangles. The function of Godot does not.
				var a := (t[k + 1] - t[k]).cross(q - t[k])
				var b := (t[k + 2] - t[k + 1]).cross(q - t[k + 1])
				var c := (t[k] - t[k + 2]).cross(q - t[k + 2])
				if minf(a, minf(b, c)) >= -1e-6 or maxf(a, maxf(b, c)) <= 1e-6:
					return i
	return -1

func _points_of(list: Array) -> Array:
	return list.map(func(p: Dictionary) -> Array: return U.arr(p["at"]))

## Keeps the selected areas for the next tool. An empty list means all shapes.
func _choose(id: int, areas: Array) -> void:
	_shapes = {} if areas.is_empty() else {"sketch": id, "areas": areas, "seen": sketches[id].data}

## Starts the selection of areas. feature: the finished feature that gets them. then: the tool that continues after it.
func _open_areas(id: int, areas: Array, feature: int = 0, then: String = "") -> void:
	var was := op
	var words := [spoken, spoken2]
	if feature == 0:
		cancel()
	sel.clear()
	_no_arrows()
	spoken = words[0]
	spoken2 = words[1]
	tool = "areas"
	step = 0
	data = {"sketch": id, "seen": sketches[id].data}
	if feature != 0:
		data["feature"] = feature
	if then != "":
		data["then"] = then
		data["op"] = was
	for a: Array in areas:
		var i := _area_at(id, U.v2(a))
		if i >= 0:
			picks.append(_area(id, i))

func _area(id: int, i: int) -> Dictionary:
	return {"kind": "area", "body": 0, "n": i, "at": _areas(id)[i]["at"]}

## Changes the areas that a finished feature uses. The model shows the solid before the feature.
func change_areas(id: int) -> void:
	var sketch := int(ui._feature(id)["sketch"])
	var now: Dictionary = ui.exec({"cmd": "sketch.areas", "sketch": sketch, "feature": id})
	cancel()
	if not now.get("ok", false) or not ui.exec({"cmd": "feature.show_before", "feature": id}).get("ok", false):
		return
	_open_areas(sketch, now["areas"].filter(func(a: Dictionary) -> bool: return a.get("selected", false)).map(func(a: Dictionary) -> Array: return a["at"]), id)
	if now.get("lost", false):
		ui.toast("Some of the shapes are not in the sketch now. Select new ones.", true)

## The area below the pointer
func _find_area(o: Vector3, d: Vector3) -> Variant:
	var id := int(data["sketch"])
	var v: SketchView = sketches[id]
	var p: Variant = U.ray_plane(o, d, v.transform.origin, v.transform.basis.z)
	if p == null:
		return null
	var l: Vector3 = v.transform.affine_inverse() * (p as Vector3)
	var i := _area_at(id, Vector2(l.x, l.y))
	return null if i < 0 else _area(id, i).merged({"p": p})

## The lines around these areas. A line between two of the areas is not in the result.
func _outline(id: int, areas: Array) -> Array[PackedVector2Array]:
	var ends := {}
	for a: Array in areas:
		var i := _area_at(id, U.v2(a))
		if i < 0:
			continue
		var t: PackedVector2Array = _areas(id)[i]["tris"]
		for k in range(0, t.size() - 2, 3):
			for e in 3:
				var p := t[k + e].snappedf(1e-3)
				var q := t[k + (e + 1) % 3].snappedf(1e-3)
				var key := [p, q] if p < q else [q, p]
				if not ends.erase(key):   # The second triangle at a line removes it. Thus only the outer lines stay.
					ends[key] = true
	var near := {}
	for k: Array in ends:
		for e in 2:
			if not near.has(k[e]):
				near[k[e]] = []
			near[k[e]].append(k[1 - e])
	var out: Array[PackedVector2Array] = []
	for k: Array in ends.keys():
		if not ends.has(k):
			continue
		var line := PackedVector2Array([k[0]])
		var at: Vector2 = k[0]
		var more := true
		while more:
			more = false
			for q: Vector2 in near[at]:
				if ends.erase([at, q] if at < q else [q, at]):
					line.append(q)
					at = q
					more = true
					break
		out.append(line)
	return out

## The centre of a sketch, or its only point
func _middle(id: int) -> Vector2:
	return (sketches[id] as SketchView).hole_points()[0] if _is_tip(id) else (sketches[id] as SketchView).bounds().get_center()

## The centre of the shapes that the tool uses
func _centre(v: SketchView) -> Vector2:
	var out := Rect2()
	for a: Array in data.get("areas", []):
		var i := _area_at(int(data["sketch"]), U.v2(a))
		if i >= 0:
			var b: Rect2 = _areas(int(data["sketch"]))[i]["box"]
			out = b if out.size == Vector2.ZERO else out.merge(b)
	return out.get_center() if out.size != Vector2.ZERO else v.bounds().get_center()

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
	if t in ["edit_body", "edit_corner", "edit_points"]:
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
	sources.assign(f.get("sources", [f["source"]] if int(f.get("source", 0)) != 0 else []).map(func(i: Variant) -> int: return int(i)))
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
	tool = "select"
	step = 0
	data = {}
	picks.clear()
	_screw = {}
	pipe.clear()
	_pulled = 0
	if sketches.has(SPOT):
		sketches[SPOT].queue_free()
		sketches.erase(SPOT)
	if ui.table.visible and ui._table_kind == "screws":
		ui.table.visible = false
	if stop:
		ui.exec({"cmd": "feature.show_before", "feature": 0}, true)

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
	ui.section.moving = false
	match want():
		"area?":
			_areas_done()
		"fill":
			ui.ask("Depth. Minus: raised shapes. 0: through all", data.get("depth", "2"), func(e: String) -> void:
				data["depth"] = e
				if e.strip_edges() == "0":
					data.erase("depth"))
		"way":
			if pipe.points.size() < 2:
				ui.toast("A pipe needs two points or more.", true)
			elif tool == "edit_points":
				# The state gets show_before = 0 after a correct change. Then load_state() stops this tool.
				if ui.exec({"cmd": "feature.edit", "feature": data["feature"], "points": pipe.sends(), "smooth": pipe.smooth}).get("ok", false):
					ui.toast("The pipe uses the new points.")
					ui.tick(0.6)
			else:
				data["points"] = pipe.sends()
				data["smooth"] = pipe.smooth
				_advance()
		"path":
			if picks.is_empty():
				ui.toast("Select a sketch or an edge first.", true)
				return
			var path := {"path_body": picks[0]["body"], "path_edges": picks.map(func(p: Dictionary) -> int: return p["n"])}
			if changing():
				_new_path(path)
				return
			data.merge(path, true)
			picks.clear()
			_advance()
		"pin":   # The table has the other sizes.
			var id := int(data["feature"])
			cancel()
			ui._shown = id
			ui._show_table("feature")
			ui.tick(0.6)
		"place?":
			ui.toast("Put on solid: complete. The table of the feature has more sizes.")
			ui.tick(0.6)
			cancel()
		"edge?", "face?":
			if picks.is_empty():
				ui.toast("Select one element or more.", true)
				return
			if changing() and ui._feature(int(data["feature"])).get("type") == "fill":
				if ui.exec({"cmd": "feature.edit", "feature": data["feature"], "body": picks[-1]["body"], "faces": [picks[-1]["n"]]}).get("ok", false):
					ui.toast("The pattern is on the selected face.")
					ui.tick(0.6)
				return
			if changing():
				# The state gets show_before = 0 after a correct change. Then load_state() stops this tool.
				if ui.exec({"cmd": "feature.edit", "feature": data["feature"], "edges" if want() == "edge?" else "faces": picks.map(func(p: Dictionary) -> int: return p["n"])}).get("ok", false):
					ui.toast("The feature uses the new selection.")
					ui.tick(0.6)
				return
			data["body"] = picks[0]["body"]
			data["edges" if want() == "edge?" else "faces"] = picks.map(func(p: Dictionary) -> int: return p["n"])
			_advance()
		"sketches?":
			var l := picks.map(func(p: Dictionary) -> int: return p["id"])
			var closed: bool = loft_type > 1 if tool == "loft" else ui._feature(int(data["feature"])).get("closed", false)
			if l.size() < (3 if closed else 2):
				ui.toast("A closed loft must have three sketches or more." if closed else "Select two sketches or more.", true)
			elif changing():
				# The state gets show_before = 0 after a correct change. Then load_state() stops this tool.
				if ui.exec({"cmd": "feature.edit", "feature": data["feature"], "sketches": l}).get("ok", false):
					ui.toast("The feature uses the new selection.")
					ui.tick(0.6)
			else:
				data["sketches"] = l
				_advance()
		"neutral":   # Without a face, the core uses the bottom.
			_advance()
		"plane", "knife" when tool in SKETCH_PLANES or tool in ["mirror3d", "split"]:
			data["guide"] = 1
		"base":
			_take({"kind": "place", "geo": _nearest_place()})
		"to":   # The table then shows the distances and the angles.
			data["to"] = data["from"]
			_advance()
		"pull":
			ui.ask("Second length" if data.has("second") else "Length", U.expr(absf(length)), func(e: String) -> void:
				if side == THROUGH:   # The typed length has priority over "Through all".
					side = 0
				data.erase("through2")
				_pull_done(e))

## The function that opens the number pad for the number that the user can change now. It is not valid if there is no number.
func number_field() -> Callable:
	if want() in ["pull", "fill"]:
		return next
	if tool == "select" and (handle.valid or handle2.hover):
		return (handle2 if handle2.hover or not handle.valid else handle).type_value
	return Callable()

func _areas_done() -> void:
	var at := _points_of(picks)
	var id := int(data["sketch"])
	if data.has("feature"):
		# The state gets show_before = 0 after a correct change. Then load_state() stops this tool.
		if ui.exec({"cmd": "feature.edit", "feature": data["feature"], "areas": at}).get("ok", false):
			ui.toast("The feature uses the selected shapes." if not at.is_empty() else "The feature uses all shapes.")
			ui.tick(0.6)
		return
	if at.is_empty() and not (sketches[id] as SketchView).closed:
		ui.toast("This sketch has open ends. Select one shape or more.", true)
		return
	var then: String = data.get("then", "")
	var was: String = data.get("op", op)
	var words := [spoken, spoken2]
	cancel()
	_choose(id, at)
	select_sketch(id)
	ui.tick(0.6)
	if then != "":
		spoken = words[0]
		spoken2 = words[1]
		action(then)
		op = was

func _take(h: Dictionary) -> void:
	match want():
		"points" when h["kind"] == "spot":
			var v := SketchView.new()
			ui.model.add_child(v)
			v.load_sketch({"origin": h["origin"], "normal": h["normal"], "xdir": h["xdir"], "geos": [{"id": 1, "type": "point", "points": [{"pos": 3, "p": h["at"]}]}]})
			sketches[SPOT] = v
			data["sketch"] = SPOT
			data["spot"] = h["at"]
			data["body"] = h["body"]
			data["face"] = h["n"]
		"points":
			if (sketches[h["id"]] as SketchView).hole_points().is_empty():
				ui.toast("This sketch has no points and no circles.", true)
				return
			data["sketch"] = h["id"]
		"places":
			if (sketches[h["id"]] as SketchView).hole_places().size() < 2:
				ui.toast("This sketch must have two points or more. The first shape is at one of them.", true)
				return
			data["sketch"] = h["id"]
			_mark = _sources_centre()
		"base":
			data["base"] = h["geo"]
		"filled" when h["kind"] == "face":
			data["body"] = h["body"]
			data["faces"] = [h["n"]]
		"sketch", "path", "filled":
			var some: Array = _shapes["areas"] if want() in ["sketch", "filled"] and tool in AREA_TOOLS and _shapes.get("sketch", 0) == h["id"] else []
			_shapes = {}
			if not some.is_empty():
				data["areas"] = some
			elif want() in ["sketch", "filled"] and tool in AREA_TOOLS and not (sketches[h["id"]] as SketchView).closed and not _areas(h["id"]).is_empty():
				_open_areas(h["id"], [], 0, tool)
				ui.toast("This sketch has open ends. Select the shapes to use.")
				return
			elif want() != "path" and not (sketches[h["id"]] as SketchView).closed:
				var n := (sketches[h["id"]] as SketchView).open_ends().size()
				if n > 0 and tool in ["pad", "pocket"]:
					var t := tool
					var id := int(h["id"])
					var size := spoken   # "Extrude ten"
					cancel()
					ui.message(Actions.label(t), "This sketch has %d open ends. The tool can make a wall along its lines." % n, [
						["Thin wall", func() -> void:
							ui.table.visible = false
							tool = t
							data = {"sketch": id}
							op = "new" if bodies.is_empty() else "add"
							_ask_wall(size), Color("20734a")],
						["Edit sketch", func() -> void:
							ui.table.visible = false
							open_sketch(id)], ["Cancel", func() -> void: ui.table.visible = false]])
					return
				ui.toast(NOT_CLOSED if n == 0 else "This sketch has %d open ends. Select a closed sketch, or select \"Edit sketch\" and connect them." % n, true)
				return
			if tool == "edit_path":
				_new_path({"path": h["id"]})
				return
			data["path" if want() == "path" else "sketch"] = h["id"]
		"sketch_any":
			if tool == "change_plane":   # The planes are those of the solid before the sketch.
				var r: Dictionary = ui.exec({"cmd": "feature.show_before", "feature": h["id"]})
				if not r.get("ok", false):
					cancel()
					return
				data["feature"] = h["id"]
			data["sketch"] = h["id"]
		"line":
			data["axis"] = {"geo": h["geo"], "pos": 0}
		"body" when tool == "edit_body":
			# The state gets show_before = 0 after a correct change. Then load_state() stops this tool.
			if ui.exec({"cmd": "feature.edit", "feature": data["feature"], "body": h["body"]}).get("ok", false):
				ui.toast("The feature changes the selected solid.")
				ui.tick(0.6)
			return
		"corner":
			if ui.exec({"cmd": "feature.edit", "feature": data["feature"], "corner": [h["p"].x, h["p"].y, h["p"].z]}).get("ok", false):
				ui.toast("This corner does not move.")
				ui.tick(0.6)
			return
		"body", "body2":
			if want() == "body2" and h["body"] == data["body"]:
				ui.toast("Select a different solid.", true)
				return
			data[want()] = h["body"]
		"axis":
			if h["kind"] == "axis":
				data["axis"] = h["axis"]
			else:
				data["axis_body"] = h["body"]
				data["axis_" + h["kind"]] = h["n"]
		"neutral":
			if h["body"] != data["body"]:
				ui.toast("Select a face of the same solid.", true)
				return
			data["neutral_face"] = h["n"]
		"plane":
			if h["kind"] == "plane":
				data["plane"] = h["plane"]
			elif tool == "mirror3d":
				data["plane_body"] = h["body"]
				data["plane_face"] = h["n"]
			elif tool in SKETCH_PLANES and not _is_flat(h["body"], h["n"]):
				if not _use_plane(h):
					return
			else:
				data["body"] = h["body"]
				data["face"] = h["n"]
		"guide":
			if h["kind"] == "face" and _is_flat(h["body"], h["n"]):
				data["first"] = h
				data["guide"] = 2
				ui.tick(0.6)
				return
			if not _use_plane(h):
				return
		"face2":
			if not _use_plane(h):
				return
		"knife":
			match h["kind"]:
				"plane":
					data["plane"] = h["plane"]
				"sketch":
					data["sketch"] = h["id"]
				_:
					data["plane_body"] = h["body"]
					data["plane_face"] = h["n"]
					if h["body"] == data["body"]:   # A plane at the outer side does not divide the solid. Start in the middle.
						var box: AABB = bodies[h["body"]]["mesh"].get_aabb()
						var q: Dictionary = ui.cad.exec({"cmd": "face_info", "body": h["body"], "face": h["n"]})
						var n := U.v3(q["normal"])
						data["distance"] = U.expr(-snappedf((U.v3(q["origin"]) - box.get_support(-n)).dot(n) * 0.5, 0.5))
		"rim":
			data["body"] = h["body"]
			data["plane_body"] = h["body"]
			data["plane_face"] = h["n"]
		"hinge":
			if h["kind"] == "axis":
				data["axis"] = PLANE_AXES[data["plane"]][h["axis"]]
			else:
				data["body"] = h["body"]
				data["edge"] = h["n"]
		"corner1", "corner2", "corner3":
			var l: Array = data.get("points", [])
			var q := l.map(func(a: Array) -> Vector3: return U.v3(a))
			if q.any(func(a: Vector3) -> bool: return a.distance_to(h["p"]) < 1e-4):
				ui.toast("Select a different corner.", true)
				return
			if q.size() == 2 and (q[1] - q[0]).normalized().cross((h["p"] - q[0]).normalized()).length() < 1e-4:
				ui.toast("The three corners are on one line. Select a different corner.", true)
				return
			data["points"] = l + [[h["p"].x, h["p"].y, h["p"].z]]
			data["body"] = h["body"]
		"own":
			data["body"] = h["body"]
			data["own"] = {h["kind"]: h["n"]}
			picks.append(h)
		"other":
			if h["body"] == data["body"]:
				ui.toast("Select a face or a hole of a different solid.", true)
				return
			_place(h)
			return
		"from":
			data["body"] = h["body"]
			data["from"] = h["p"]
		"to":
			data["to"] = h["p"]
		"at":
			data["at"] = [h["p"].x, h["p"].y, h["p"].z]
			data["on"] = h["body"]
			data["top"] = h["top"]
	ui.tick(0.5)
	_advance()

## Asks for the angle of the sides of the pad or the pocket: the one that the user pulls now, or a finished one.
func _ask_taper() -> void:
	var said := U.pad_input(spoken, "\u00b0") if spoken != "" else ""   # "Taper five"
	spoken = ""
	spoken2 = ""
	if not can("taper"):
		ui.toast("Select a face of a pad or a pocket first.", true)
		return
	var title := "Angle of the sides. Plus: smaller at the end"
	if tool == "select":
		var id := target()
		if said != "":
			ui.exec({"cmd": "feature.edit", "feature": id, "taper": said})
			return
		var now := str(ui._feature(id).get("taper", ""))
		ui.ask_live(title, now if now != "" else "3", func(e: String) -> Dictionary: return {"cmd": "feature.edit", "feature": id, "taper": e}, "\u00b0")
		return
	if said != "":
		data["taper"] = said
		return
	ui.ask(title, data.get("taper", "3"), func(e: String) -> void:
		data["taper"] = e
		_pull_from = null, "\u00b0")   # The pull continues from the same length.

## The sketches of a loft, in sequence. Other features have none.
static func sections(f: Dictionary) -> Array:
	return f.get("sketches", [f["sketch"], f["sketch2"]] if f.has("sketch2") else []).map(func(i: Variant) -> int: return int(i))

## True for a sketch with only one point. A loft can start or end there.
func _is_tip(id: int) -> bool:
	var v: SketchView = sketches[id]
	var l := v.types.keys().filter(func(g: int) -> bool: return not v.guides.has(g))
	return l.size() == 1 and v.types[l[0]] == "point"

## Asks for the thickness of a pad or a pocket along the lines of the sketch. Then the pull starts.
func _ask_wall(size: String = "") -> void:
	var a: Array = ASK["thin"]
	ui.ask(a[0], U.start_value(a[1], a[2]), func(e: String) -> void:
		data["thin"] = e
		data.erase("areas")
		spoken = size
		step = 0
		_advance(), a[2], cancel)

## Reads the outline of the wall from the core. Gives false if the wall is not possible.
func _show_wall() -> bool:
	_wall.clear()
	var r: Dictionary = ui.cad.exec({"cmd": "sketch.wall", "sketch": data["sketch"], "thin": data["thin"], "thin_side": wall_side})
	for c: Array in r.get("lines", []):
		var l := PackedVector2Array()
		for i in range(0, c.size() - 1, 2):
			l.append(Vector2(c[i], c[i + 1]))
		if l.size() > 1:
			_wall.append(l)
	if not r.get("ok", false):
		ui.toast(str(r.get("error", "")), true)
	return r.get("ok", false)

func _advance() -> void:
	step += 1
	while tool == "pipe" and pipe.skips(want(), data):
		step += 1
	if want() == "pull" and data.has("thin") and not _show_wall():
		if tool == "wall":
			step -= 2
			_advance()   # The user types a different thickness.
		else:
			_ask_wall()
		return
	var w := want()
	if w == "path" and not picks.is_empty():   # The user selected the edges before the tool.
		next()
	elif w == "":
		_finish()
	elif spoken != "" and (w == "pull" or ASK.has(w)):
		length = 1.0
		data["length" if w == "pull" else w] = U.pad_input(spoken, "mm" if w == "pull" else ASK[w][2])
		spoken = spoken2
		spoken2 = ""
		_advance()
	elif w == "pull":
		if data.has("diameter"):
			_size = float(_screw[data["fit"]]) if not _screw.is_empty() else float(ui.cad.exec({"cmd": "eval", "expr": data["diameter"]}).get("value", 5.0))
		length = 10.0
		side = 2 if tool == "hole" else 0
		head = 0
		_pull_from = null
		_turn_to_side()
	elif tool == "bolt" and BOLT.has(w):
		_ask_bolt(w, {"diameter": "6", "length": U.start_value("20", "mm"), "clearance": "0.2"}[w])
	elif w == "radius" and tool == "chamfer":
		chamfer_type = 0
		_ask_chamfer(U.start_value("2", "mm"))
	elif ASK.has(w):
		var a: Array = ASK[w]
		var v: String = a[1]
		if w == "radius":
			v = "2" if tool == "fillet" else "10"
		if tool == "draft":
			v = "3"
		elif w == "bend":   # Usual for a bent tube
			v = str(data.get("diameter", "5"))
		elif tool == "gear" and w == "height":
			v = "8"
		elif tool == "fill_pattern" and w == "wall":
			v = "2"
		elif tool == "thread":
			v = U.num(_pitch(data["body"], data["faces"][0]), 3)
		elif w == "clearance":
			v = ui.last_gap
		var t: String = "Radius of the tube" if tool == "torus" and w == "radius2" else "Thickness of the gear" if tool == "gear" and w == "height" else "Diameter of the pipe" if tool == "pipe" and w == "diameter" else "Wall between the shapes" if tool == "fill_pattern" and w == "wall" else a[0]
		ui.ask(t, v if tool == "thread" or w in ["bend", "clearance"] else U.start_value(v, a[2]), func(e: String) -> void:
			data[w] = e
			_advance(), a[2], cancel)
		if w == "clearance":
			_ask_keep()
		if w == "diameter" and tool == "hole":
			ui.keypad.add_extra("Screw size", ui._show_table.bind("screws"))

## For the diameter, the purple key changes the shape of the head and of the nut.
func _ask_bolt(w: String, v: String) -> void:
	ui.ask(BOLT[w], v, func(e: String) -> void:
		data[w] = e
		_advance(), "mm", cancel)
	if w == "diameter":
		var round_: bool = data.get("head", "") == "round"
		ui.keypad.add_extra("Head: %s" % ("round" if round_ else "six sides"), func() -> void:
			data["head"] = "hexagon" if round_ else "round"
			_ask_bolt(w, ui.keypad.text))

## The nut that fits to a bolt. It is beside the bolt, and its sizes are the same formulas.
static func nut_for(f: Dictionary) -> Dictionary:
	var at: Array = [0, 1, 2].map(func(i: int) -> Variant: return f["at"][i] if f.has("at") else 0)
	var side_ := 1 if f.get("plane", "XY") == "YZ" else 0
	at[side_] = "(%s) + 2.5 * (%s)" % [at[side_] if at[side_] is String else U.num(float(at[side_]), 5), f["diameter"]]
	var c := {"cmd": "feature.add", "type": "nut", "op": "new", "at": at}
	for k: String in ["plane", "diameter", "pitch", "clearance", "head", "chamfer", "left", "width"]:
		if f.has(k):
			c[k] = f[k]
	return c

## The purple key selects if the second solid stays. The user then sees the two parts together.
func _ask_keep() -> void:
	ui.keypad.add_extra("Second solid: %s" % ("stays" if data.get("keep", false) else "removed"), func() -> void:
		data["keep"] = not data.get("keep", false)
		var typed: String = ui.keypad.text
		ui.ask(ASK["clearance"][0], typed, func(e: String) -> void:
			data["clearance"] = e
			_advance(), ASK["clearance"][2], cancel)
		_ask_keep())

## The purple key changes the type of the chamfer. For two types, the pad then asks for the second value.
func _ask_chamfer(v: String) -> void:
	ui.ask("Size of the chamfer" if chamfer_type == 0 else "First size of the chamfer", v, func(e: String) -> void:
		data["radius"] = e
		if chamfer_type == 0:
			_advance()
			return
		var turn := chamfer_type == 2
		ui.ask("Angle from the first face" if turn else "Second size of the chamfer", "30" if turn else e, func(q: String) -> void:
			data["angle" if turn else "radius2"] = q
			_advance(), "\u00b0" if turn else "mm", cancel), "mm", cancel)
	ui.keypad.add_extra("Type: %s" % CHAMFERS[chamfer_type].to_lower(), func() -> void:
		chamfer_type = (chamfer_type + 1) % CHAMFERS.size()
		_ask_chamfer(ui.keypad.text))

static func _hexagon(at: Vector2, radius: float) -> PackedVector2Array:
	var out := PackedVector2Array()
	for i in 7:
		out.append(at + Vector2.from_angle(TAU * i / 6.0) * radius)
	return out

func _no_arrows() -> void:
	handle.clear()
	handle2.clear()

## The user selected a screw in the table. The core then sets the diameters. {}: type the diameter.
func use_screw(size: Dictionary, fit: String) -> void:
	_screw = size
	if size.is_empty():
		step -= 1
	else:
		data["diameter"] = ""
		data["screw"] = size["screw"]
		data["fit"] = fit
		if fit == "insert":   # The table also gives the depth.
			step += 1
			side = 0
			head = 0
	_advance()

## Radius of the head of the hole, for the preview.
func _head_radius() -> float:
	return _size * (0.9 if head == 1 else 1.0) if _screw.is_empty() else (float(_screw["nut"]) + 0.4) / sqrt(3.0) if head == NUT else float(_screw[SCREW_HEADS[head]]) * 0.5

## The standard pitch for a cylinder or a hole. A hole has the inner diameter of the thread.
func _pitch(body: int, face: int) -> float:
	var r: Dictionary = ui.cad.exec({"cmd": "face_info", "body": body, "face": face})
	var d := 2.0 * float(r.get("radius", 4.0))
	var hole: bool = ui._feature(int(r.get("feature", 0))).get("type", "") == "hole"
	var best := INF
	var out := 1.0
	for t: Array in THREADS:
		var off := absf(t[0] - 1.0825 * t[1] - d)
		if not hole:
			off = minf(off, absf(t[0] - d))
		if off < best:
			best = off
			out = t[1]
	return out

func _finish() -> void:
	if tool == "change_plane":
		var id := int(data["feature"])
		var c := {"cmd": "sketch.set_plane", "sketch": id}
		for k: String in PLANE_KEYS:
			if data.has(k):
				c[k] = data[k]
		# The state gets show_before = 0 after a correct change. Then load_state() stops this tool.
		if ui.exec(c).get("ok", false):
			cancel()
			_show_plane(id, "The sketch is on the new plane.")
		else:   # The user can select a different plane.
			step -= 1
			for k: String in PLANE_KEYS:
				data.erase(k)
		return
	var t := tool
	var d := data
	var one := side
	var from := sources.duplicate()
	var typed := U.pad_input(spoken, "mm") if spoken != "" else ""
	var back_side: bool = float(d.get("second", length)) < 0.0
	d.erase("second")
	if d.get("through2", false):
		d.erase("length2")
	else:
		d.erase("through2")
	var op_ := op
	var on := int(d.get("on", 0))
	d.erase("on")
	var top: bool = d.get("top", false)
	d.erase("top")
	cancel()
	if t in ["new_sketch", "far_sketch", "angle_sketch", "points_sketch"]:
		if d.has("tilt"):
			d["angle"] = d["tilt"]
			d.erase("tilt")
		d["cmd"] = "sketch.begin"
		ui.exec(d)
		return
	if t == "copy_sketch":
		d["cmd"] = "sketch.begin"
		d["copy"] = d["sketch"]
		d["follow"] = op_ == "follow"
		d.erase("sketch")
		var made: Dictionary = ui.exec(d)
		if made.get("ok", false):
			_show_plane(int(made["sketch"]), LINK_NAME[op_] + ".")
		return
	if d.has("edit"):
		ui.exec({"cmd": "feature.edit", "feature": d["edit"], "base": d["base"]})
		return
	d["cmd"] = "feature.add"
	match t:
		"pad", "pocket", "wall":
			d["type"] = "pad" if t == "wall" else t
			if d.has("thin"):
				d["thin_side"] = wall_side
			if not d.has("to_face"):   # The core finds the direction to a face.
				d["reversed"] = back_side
				d["symmetric"] = one == 1
				if t == "pocket" and one == THROUGH:
					d["through"] = true
			if t != "pocket":
				d["op"] = op_
		"hole":
			d["type"] = t
			if one == THROUGH:
				d["through"] = true
				d.erase("length")
			if d.has("screw"):
				d.erase("diameter")
				d["head"] = SCREW_HEADS[head % NUT]
				if head == NUT:
					d["nut"] = "end"
			elif head > 0:   # The head sizes follow the diameter.
				d["head_diameter"] = "(%s) * %s" % [d["diameter"], "1.8" if head == 1 else "2"]
			if head == 1 and not d.has("screw"):
				d["head_depth"] = "(%s)" % d["diameter"]
			if not d.has("screw"):
				d["countersink"] = head == 2
			if d.has("spot"):
				_hole_on_face(d)
				return
		"fill_pattern":
			d["type"] = "fill"
			d["shape"] = filling.shape
			d["partial"] = filling.partial
			d["through"] = not d.has("depth")
		"revolve", "sweep", "loft", "helix", "pipe":
			d["type"] = t
			d["op"] = op_
			if t == "loft":
				d["smooth"] = loft_type % 2 == 1
				d["closed"] = loft_type > 1
		"sweep_cut":
			d["type"] = "sweep"
			d["op"] = "cut"
		"box", "cylinder", "sphere", "cone", "torus", "gear":
			d["type"] = t
			d["op"] = op_
			if op_ != "new" and bodies.has(on):   # The solid below the pointer.
				d["body"] = on
			if op_ == "cut" and top and t in ["box", "cylinder", "cone", "gear"]:   # On a top face, the cut goes down into the solid.
				d["down"] = true   # A new height then changes the depth, also with a variable.
			if t == "gear":
				d["backlash"] = "0.1"   # Printed gears need a small gap. The table shows it.
		"bolt":   # Each thread gets half of the gap.
			d["type"] = t
			d["op"] = "new"
			d["clearance"] = "(%s) / 2" % d["clearance"] if d["clearance"].to_float() != 0.0 or not d["clearance"].trim_suffix(" in").is_valid_float() else "0"
		"join", "subtract", "common":
			d["type"] = "boolean"
			d["op"] = {"join": "add", "subtract": "cut", "common": "intersect"}[t]
			if t == "subtract":
				ui.remember_gap(str(d["clearance"]))
		"mirror3d", "polar3d", "linear3d", "path3d", "points3d":   # Without "step", the copies divide the full path.
			d["type"] = {"mirror3d": "mirror", "polar3d": "polar", "linear3d": "linear", "path3d": "path_pattern", "points3d": "point_pattern"}[t]
			if from.size() > 1:
				d["sources"] = from
			else:
				d["source"] = from[0] if from.size() == 1 else 0
			if op_ == "new":
				d["op"] = op_
		"move_solid", "copy_solid":
			d["type"] = "transform" if t == "move_solid" else "copy"
			var by: Vector3 = d["to"] - d["from"]
			d.erase("from")
			d.erase("to")
			for i in 3:
				d["dx dy dz".get_slice(" ", i)] = U.num(by[i], 5)
				d["rx ry rz".get_slice(" ", i)] = "0"
		"split":   # With a plane, the user then pulls the arrow of the feature.
			d["type"] = t
			d["keep"] = op_
			if not d.has("sketch"):
				d["distance"] = typed if typed != "" else d.get("distance", "0")
		"lid":   # The core finds if the solid needs a cut. Then the user pulls the arrow of the cut.
			d["type"] = t
			d["kind"] = op_
			if typed != "":   # "Lid one": the gap
				d["lip_gap"] = typed
		"move_faces":   # The user then pulls the arrow of the feature.
			d["type"] = t
			var radius := _one_radius(d["body"], d["faces"])
			d["radius" if radius > 0.0 else "distance"] = typed if typed != "" else U.expr(radius)
		"chamfer":   # "Chamfer two by three"
			d["type"] = t
			if typed != "":
				d["radius2"] = typed
		_:
			d["type"] = t
	if t == "bolt":
		ui.exec({"cmd": "group.begin", "name": "Bolt and nut"}, true)
	var r: Dictionary = ui.exec(d)
	if t == "bolt":
		var both: bool = r.get("ok", false) and ui.exec(nut_for(d)).get("ok", false)
		ui.exec({"cmd": "group.end" if both else "group.cancel"}, true)
		r["ok"] = both
	if r.get("ok", false) and (t == "move_faces" or t == "split" and not d.has("sketch") or t == "lid" and ui._feature(int(r["feature"])).has("distance")):
		_pulled = int(r["feature"])
		ui.tick(0.6)
	elif r.get("ok", false):
		ui.toast("%s: complete." % Actions.label(t))
		ui.tick(0.6)
		if t == "subtract" and d["clearance"].to_float() != 0.0 or t in ["move_solid", "copy_solid", "rib", "scale", "gear", "bolt", "sweep", "sweep_cut", "fill_pattern", "lid"] or t == "chamfer" and (d.has("radius2") or d.has("angle")):   # Here the user types exact distances and turns the solid.
			ui._shown = int(r["feature"])
			ui._show_table("feature")

## The solid moves immediately, so the user sees the new position. Then the user can change it.
func _place(h: Dictionary) -> void:
	var pair := _pair(data["own"], h)
	var r: Dictionary = ui.exec({"cmd": "feature.add", "type": "place", "body": data["body"], "to_body": h["body"], "pairs": [pair]})
	if not r.get("ok", false):
		return
	picks.clear()
	data = {"body": data["body"], "to_body": h["body"], "feature": int(r["feature"]), "pairs": [pair], "good": [pair]}
	ui._toast_t = 0.0   # The instruction must be visible.
	step += 1
	ui.tick(0.6)

static func _pair(own: Dictionary, h: Dictionary) -> Dictionary:
	return own.merged({"to_" + str(h["kind"]): h["n"], "flip": false})

## The second and the third pair. The movement of the solid does not change the numbers of its faces.
func _next_pair(h: Dictionary) -> void:
	if not h["body"] in [data["body"], data["to_body"]]:
		ui.toast("Select one of the two solids.", true)
		return
	if data["pairs"].size() == 3:
		ui.toast("Three pairs are the maximum.", true)
		return
	var own: bool = h["body"] == data["body"]
	var first: Dictionary = data.get("half", {})
	if first.is_empty() or (first["body"] == data["body"]) == own:   # The user can start with one of the two solids.
		data["half"] = h
		picks.assign([h])
		ui.tick(0.4)
		return
	var mine := h if own else first
	data.erase("half")
	picks.clear()
	var all: Array = data["pairs"] + [_pair({mine["kind"]: mine["n"]}, first if own else h)]
	if ui.exec({"cmd": "feature.edit", "feature": data["feature"], "pairs": all}).get("ok", false):
		data["pairs"] = all
		ui.tick(0.6)

func _adjust(main: Variant) -> void:
	var id := int(data["feature"])
	if main.step.y != 0:   # The last pair turns over.
		var all: Array = data["pairs"].duplicate(true)
		all[-1]["flip"] = not all[-1]["flip"]
		if ui.exec({"cmd": "feature.edit", "feature": id, "flips": all.map(func(p: Dictionary) -> bool: return p["flip"])}).get("ok", false):
			data["pairs"] = all
			ui.tick(0.3)
	elif main.step.x != 0:
		var was := str(ui._feature(id).get("angle", ""))
		if was != "" and not was.is_valid_float():
			ui.toast("The angle is an expression. Change it in the table of the feature.", true)
			return
		var a := fposmod(float(was) + 90.0 * main.step.x, 360.0)
		if ui.exec({"cmd": "feature.edit", "feature": id, "angle": "" if a == 0.0 else U.num(a)}).get("ok", false):
			ui.tick(0.3)
	elif main.click_down:
		ui.ask_live("Distance", str(ui._feature(id).get("distance", "0")), func(e: String) -> Dictionary: return {"cmd": "feature.edit", "feature": id, "distance": e})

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

## The radius of these faces, if all are round and have the same radius. If not, 0.
func _one_radius(body: int, faces: Array) -> float:
	var out := 0.0
	for n: int in faces:
		var r: Dictionary = ui.cad.exec({"cmd": "face_info", "body": body, "face": n})
		var x := float(r.get("radius", 0.0))
		if not str(r.get("kind", "")) in ["cylinder", "sphere"] or (out > 0.0 and absf(x - out) > 1e-4):
			return 0.0
		out = x
	return out

## Makes the sketch on the face, its point and the hole. This is one undo step.
func _hole_on_face(d: Dictionary) -> void:
	var at: Array = d["spot"]
	d.erase("spot")
	ui.exec({"cmd": "group.begin", "name": "Hole"}, true)
	var r: Dictionary = ui.exec({"cmd": "sketch.begin", "body": d["body"], "face": d["face"]})
	d.erase("face")
	d["sketch"] = r.get("sketch", 0)
	for c: Dictionary in [{"cmd": "sketch.add", "kind": "point", "points": [at]}, {"cmd": "sketch.close"}, d]:
		if r.get("ok", false):
			r = ui.exec(c)
	ui.exec({"cmd": "group.end" if r.get("ok", false) else "group.cancel"}, true)
	if r.get("ok", false):
		ui.toast("Hole: complete. To set exact distances, open its sketch.")
		ui.tick(0.6)

func _option() -> String:
	if data.has("thin"):
		return WALL_SIDES[wall_side]
	if data.has("second"):
		return "Second direction through all" if data.get("through2", false) else "Second length"
	return SIDES[side] if tool != "hole" else "%s, %s" % ["Through all" if side == 2 else "Depth", HEADS[head]]

## The operations that the thumbstick can select for this tool.
func _ops() -> Array:
	return KEEP.keys() if tool == "split" else LIDS.keys() if tool == "lid" else LINK_NAME.keys() if tool == "copy_sketch" else OPS if tool in SHAPES else COPY_NAME.keys() if tool in COPIES else []

func _op_names() -> Dictionary:
	return KEEP if tool == "split" else LIDS if tool == "lid" else LINK_NAME if tool == "copy_sketch" else COPY_NAME if tool in COPIES else OP_NAME

func prompt() -> String:
	if ui.section.moving:
		return "Section view: move and turn the second hand. Pull the trigger to stop the plane. Push B to remove it."
	if tool == "select":
		if sel.is_empty() and handle.valid and _pulled != 0:
			if ui._feature(_pulled).get("type") == "split":
				return "Split solid: pull the arrow to move the plane, or push the thumbstick in to type the distance. Push B to stop."
			if ui._feature(_pulled).get("type") == "lid":
				return "Lid: pull the arrow to the height of the cut, or push the thumbstick in to type it. Push B to stop. The history has the other sizes."
			return "Move faces: pull the arrow, or push the thumbstick in to type the %s. Push B to stop." % ("radius" if ui._feature(_pulled).has("radius") else "distance")
		if sel.is_empty() and handle.valid:
			return "Pull the arrow to change the size, or push the thumbstick in to type it."
		if sel.is_empty():
			var id := last_feature()
			return "Start with a sketch or a solid, or open a part. Hold B for more tools." if id == 0 else "Select an item, or hold B for the tools. The last feature is %s." % ui._feature(id).get("name", "")
		return "%d selected. The hand panel shows the commands that fit." % sel.size()
	var h: String = HOW.get(want(), "Type the value.")
	if want() == "face?":
		h = FACES.get(tool, h)
	elif want() == "plane" and tool in SKETCH_PLANES:
		h = "Select a plane or a face. For a line, an edge or the middle of two faces, push A."
	elif want() == "guide" and not tool in SKETCH_PLANES:
		h = "Select the first of two flat faces."
	elif want() in ["plane", "knife"] and tool in ["mirror3d", "split"]:
		h += " For the middle of two faces, push A."
	elif tool == "copy_solid" and want() == "from":
		h = "Select a point of the solid to copy, for example a corner."
	elif tool == "loft":
		h += "  Thumbstick left or right: %s." % LOFTS[loft_type].to_lower()
	elif want() == "path" and not picks.is_empty():
		h = "%d edges are the path. Select more edges, or push A." % picks.size() if picks.size() > 1 else "One edge is the path. Select more edges, or push A."
	elif tool == "edit_body":
		h = "Select the solid that the feature changes."
	elif want() == "pin" and pins.is_lid(int(data["feature"])):
		h = "Point into the opening. The trigger sets a screw, or removes the screw at this place. Push A to complete."
	elif want() == "way":
		h = ("Pull a point to move it, or pull the trigger on the line for a new point. Push the thumbstick in on a point to remove it, or in a free place to accept." if pipe.changes
			else "Pull the trigger at the first point." if pipe.points.is_empty() else h if pipe.points.size() == 1 else "%d points. Push the thumbstick in to complete the path. B removes the last point." % pipe.points.size())
		h += "  Hold A: along an axis.  Thumbstick left or right: %s." % ("smooth curve" if pipe.smooth else "straight parts")
	elif want() == "fill":
		h += "  Thumbstick left, right, up or down: %s." % filling.option().to_lower()
	if want() == "pull":
		if tool != "hole":
			h = "Pull to the length, or hold A and point to a flat face. Pull the trigger to accept. Push the thumbstick in to type a value."
		h += "  Thumbstick: %s." % _option()
	if not _ops().is_empty() and (tool == "copy_sketch" or not bodies.is_empty()):
		h += "  Thumbstick up or down: %s." % _op_names()[op]
	return "%s: %s" % [Actions.label("lid" if want() == "pin" and pins.is_lid(int(data["feature"])) else tool), h]

# --- Each frame ---

func update(main: Variant, can_point: bool) -> void:
	var inv: Transform3D = ui.model.global_transform.affine_inverse()
	var o: Vector3 = inv * main.aim.origin
	var d: Vector3 = (inv.basis * -main.aim.basis.z).normalized()
	var eye: Vector3 = inv * ui.eye()
	var was := want()
	_hit = {}
	if ui.section.moving:
		ui.section.follow()
		if can_point and main.trigger_down:
			ui.section.moving = false
			ui.tick(0.5)
		hover = null
		_draw(o, d, eye)
		return
	var before := _to_face
	_to_face = can_point and main.low and want() == "pull" and tool in ["pad", "pocket", "wall"]
	if before and not _to_face:
		_pull_from = null   # The pull continues from the length of the last face.
	if was == "pin":   # After a change of the solids
		pins.read(int(data["feature"]), bodies.values().map(func(b: Dictionary) -> Variant: return b.get("mesh")))
	hover = _find(o, d) if can_point else null
	if can_point:
		_go_behind(o, d, main.step.x)
	reach = 0.3 if hover == null else 0.6
	if hover != null and _hit.has("t"):
		reach = _hit["t"] * ui.view.mm()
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
		ui.toast(_op_names()[op])
		ui.tick(0.3)
	if want() == "fill":
		if can_point:
			filling.turn(main.step.x, main.step.y)
			if main.trigger_down and not pulls and filling.accept(data):
				_finish()
	elif want() == "way":
		if can_point and main.trigger_down and not pulls and hover != null:
			pipe.take(hover, o, d)
		pipe.update(main, hover if can_point else null)
		if can_point and main.click_down and pipe.held < 0:
			if hover != null and hover.has("point") and (pipe.changes or hover["point"] < pipe.points.size() - 1):
				pipe.remove(hover["point"])
			else:
				next()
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
			_adjust(main)
		elif tool != "select" and ((main.low_down and not _to_face) or main.click_down):
			next()
	if want() != was:   # The element below the pointer was for the last step.
		hover = null
	_draw(o, d, eye)

## The element below the pointer, in the world. Gives null if there is no element.
func pointed(main: Variant) -> Variant:
	if not _hit.is_empty():
		return ui.model.global_transform * (_hit["p"] as Vector3)
	if hover == null:
		return null
	if hover.has("p"):
		return ui.model.global_transform * (hover["p"] as Vector3)
	if hover["kind"] == "sketch":
		var v: SketchView = sketches[hover["id"]]
		return U.ray_plane(main.aim.origin, -main.aim.basis.z, v.global_position, v.global_basis.z)
	return null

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
	handle2.show_feature(id if id != 0 and handle.own and (ui._feature(id).get("type", "") in ["pad", "pocket"] or ui._feature(id).get("type", "") == "chamfer" and ui._feature(id).has("radius2")) else 0)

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
		_next_pair(hover)
	elif want() == "pin":
		pins.flip(int(data["feature"]), hover)
	elif want() == "area?":
		_flip(picks, _area(int(data["sketch"]), hover["n"]))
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
	if body == 0 or (t == "smooth_edges" and edges.is_empty()):
		ui.toast("Select one edge first.", true)
		return
	_add_edges(body, {} if t == "all_edges" else {"edges": edges.map(func(s: Dictionary) -> int: return s["n"])})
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
	var c := _centre(v)
	var n := v.transform.basis.z * _way()
	var t := U.ray_axis(o, d, v.transform * Vector3(c.x, c.y, 0), n)
	var s := U.grid_step(ui.view.mm()) * (0.1 if main.squeeze_held and not ui.off.squeeze_held else 0.5)
	if main.step.x != 0 and data.has("thin"):
		var was_side := wall_side
		wall_side = WALL_SIDES.keys()[posmod(WALL_SIDES.keys().find(wall_side) + main.step.x, 3)]
		if not _show_wall():
			wall_side = was_side
			_show_wall()
		ui.tick(0.3)
	elif main.step.x != 0:
		if data.has("second"):
			if tool == "pocket":
				data["through2"] = not data.get("through2", false)
		elif tool == "hole":
			side = THROUGH - side
		else:
			var all := [0, 1, TWO_LENGTHS, THROUGH] if tool == "pocket" else [0, 1, TWO_LENGTHS]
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
		if absf(length) < 1e-6 and side != THROUGH and not data.get("through2", false):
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
		ui.toast("Point to a flat face that the shape can stop at.", true)
		return
	var k := "2" if data.has("second") else ""
	data["to_body" + k] = hover["body"]
	data["to_face" + k] = hover["n"]
	_pull_done("")

## Finds a flat face that the shape can stop at, and the length to it from the center of the sketch.
func _find_end(o: Vector3, d: Vector3) -> Variant:
	var hit := _find_body(o, d)
	if hit.is_empty():
		return null
	var v: SketchView = sketches[int(data["sketch"])]
	var c := _centre(v)
	var n := v.transform.basis.z * _way()
	var m: Vector3 = hit["normal"]
	if absf(n.dot(m)) < 1e-3:   # The face is parallel to the pull direction.
		return null
	var l: float = ((hit["p"] as Vector3) - v.transform * Vector3(c.x, c.y, 0)).dot(m) / n.dot(m)
	if absf(l) < 1e-3 or absf(l) > 5000.0:
		return null
	var h := _face_of(hit)
	if h["n"] <= 0 or not _is_flat(h["body"], h["n"]):
		return null
	h["length"] = l
	return h

## Examines all triangles of a face. The result stays until the solid changes.
func _is_flat(body: int, face: int) -> bool:
	var b: Dictionary = bodies[body]
	if not b.has("flat"):
		b["flat"] = {}
	if not b["flat"].has(face):
		var f: PackedVector3Array = ui.cad.face_triangles(body, face)
		var first := Vector3.ZERO
		var flat := true
		for i in range(0, f.size(), 3):
			var m := (f[i + 1] - f[i]).cross(f[i + 2] - f[i]).normalized()
			if first == Vector3.ZERO:
				first = m
			elif m != Vector3.ZERO and m.dot(first) < 0.99999:
				flat = false
				break
		b["flat"][face] = flat
	return b["flat"][face]

## If the user looks along the pull direction, the length is not visible. Turn the model.
func _turn_to_side() -> void:
	var v: SketchView = sketches[int(data["sketch"])]
	var c := _centre(v)
	var at := v.to_global(Vector3(c.x, c.y, 0))
	var to_eye: Vector3 = (ui.eye() - at).normalized()
	if absf(v.global_basis.z.normalized().dot(to_eye)) > 0.8:
		ui.view.turn_about(at, Quaternion(Vector3.UP, deg_to_rad(-40.0)))

func _find(o: Vector3, d: Vector3) -> Variant:
	var w := want()
	match w:
		"way":
			return pipe.find(o, d, ui.main.low)
		"points":
			return _find_spot(o, d)
		"filled":   # A sketch on the face has priority.
			var h := _find_body(o, d)
			var s: Variant = _find_sketch(o, d, h.get("t", INF) + 0.5, true, true)
			if s != null or h.is_empty():
				return s
			var f := _face_of(h)
			return f if _is_flat(f["body"], f["n"]) else null
		"pin":
			return pins.find(int(data["feature"]), o, d)
		"sketch":
			return _find_sketch(o, d, INF, true, true)
		"path":   # An edge has priority over a sketch that a feature already uses, because this sketch is often on the same edge.
			var e: Variant = _find_edge(o, d, 0)
			var of := _find_pipe(o, d) if picks.is_empty() else {}
			if not of.is_empty():
				return of
			var s: Variant = _find_sketch(o, d, INF if e == null else (e["p"] as Vector3).distance_to(o) + 0.5, false)
			return e if s == null or e != null and (_used.has(s["id"]) or not picks.is_empty()) else s
		"sketches?":
			return _find_sketch(o, d, INF, true)
		"sketch_any", "places":
			return _find_sketch(o, d, INF, true)
		"base":
			return _find_place(o, d)
		"line":
			return _find_line(o, d)
		"area?":
			return _find_area(o, d)
		"axis":
			var a: Variant = _find_axis(o, d)
			return a if a != null else _find_round(o, d)
		"from":
			var h := _find_body(o, d)
			var q := _snap_point(o, d, h)
			if not q.is_empty() and int(q["body"]) != 0:
				return q.merged({"kind": "at"})
			return null if h.is_empty() else {"kind": "at", "body": h["body"], "p": (h["p"] as Vector3).snapped(Vector3.ONE * U.grid_step(ui.view.mm()))}
		"hinge":
			var a: Variant = _find_axis(o, d, PLANE_AXES[data["plane"]].keys()) if data.has("plane") else null
			return a if a != null else _find_edge(o, d, int(data.get("body", 0)))
		"corner", "corner1", "corner2", "corner3":
			return _find_corner(o, d, int(data.get("body", 0)))
		"at", "to":
			var h := _find_body(o, d)
			var top: bool = not h.is_empty() and (h["normal"] as Vector3).z > 0.7
			var q := _snap_point(o, d, h)
			if not q.is_empty():
				return q.merged({"kind": "at", "top": top, "body": int(h.get("body", 0))}, true)
			var p: Variant = h["p"] if not h.is_empty() else U.ray_plane(o, d, Vector3.ZERO, Vector3.BACK)
			if p == null or (p as Vector3).length() > 5000.0:
				return null
			return {"kind": "at", "body": int(h.get("body", 0)), "top": top, "p": (p as Vector3).snapped(Vector3.ONE * U.grid_step(ui.view.mm()))}
		"plane":
			var h := _find_body(o, d)
			# The base planes are visible through the solid. Thus they have priority for these tools.
			var only: bool = tool in ["mirror3d", "far_sketch"]
			var q: Variant = _find_plane(o, d, INF if only else h.get("t", INF))
			if q != null:
				return q
			if h.is_empty() or tool == "far_sketch":
				return null
			var f := _face_of(h)
			return f if tool != "mirror3d" or (f["n"] > 0 and _is_flat(f["body"], f["n"])) else null
		"guide", "face2":
			var h := _find_body(o, d)
			var lines: bool = w == "guide" and tool in SKETCH_PLANES
			var q: Variant = _find_curve(o, d, h.get("t", INF) + 0.5) if lines else null
			if q != null:
				return q
			q = _find_edge(o, d, 0) if lines else null
			if q != null or h.is_empty():
				return q
			var f := _face_of(h)
			return f if lines or _is_flat(f["body"], f["n"]) else null
		"knife":
			var s: Variant = _find_sketch(o, d, INF, false)
			if s != null:
				return s
			var h := _find_body(o, d)
			var q: Variant = _find_plane(o, d, INF)   # The base planes are visible through the solid.
			if q != null:
				return q
			var f := _face_of(h) if not h.is_empty() else {}
			return f if not f.is_empty() and f["n"] > 0 and _is_flat(f["body"], f["n"]) else null
		"rim":
			var h := _find_body(o, d)
			var f := _face_of(h) if not h.is_empty() else {}
			return f if not f.is_empty() and f["n"] > 0 and _is_flat(f["body"], f["n"]) else null
		"body", "body2":
			var h := _find_body(o, d)
			return null if h.is_empty() else {"kind": "body", "body": h["body"], "p": h["p"]}
		"neutral":
			var h := _find_body(o, d)
			return null if h.is_empty() else _face_of(h)
		"pull":
			return _find_end(o, d) if _to_face else null
		"":
			pass
	if w != "" and not w.ends_with("?") and not w in ["own", "other"]:
		return null
	var hit := _find_body(o, d)
	if w != "face?" and not hit.is_empty():
		var r: float = (hit["p"] as Vector3).distance_to(o) * 0.018
		var e := int(ui.cad.pick_edge(hit["body"], hit["p"], r))
		if e > 0:
			return {"kind": "edge", "body": hit["body"], "n": e, "p": hit["p"]}
	if hit.is_empty() and w != "face?":
		var e: Variant = _find_outer_edge(o, d)
		if e != null and not ui.section.hides(e["p"]):
			return e
	if w == "":
		var s: Variant = _find_sketch(o, d, hit.get("t", INF) + 0.5, true)
		if s != null:
			return s
	return null if hit.is_empty() else _face_of(hit)

## The pipe below the pointer, for the path of a sweep or a pattern. Its edges are not a useful path.
func _find_pipe(o: Vector3, d: Vector3) -> Dictionary:
	var hit := _find_body(o, d)
	if hit.is_empty() or not ui.state.get("features", []).any(func(f: Dictionary) -> bool: return f.get("type") == "pipe"):
		return {}
	var f := _face_of(hit)
	var key := [f["body"], f["n"]]
	if not _pipes.has(key):
		var id := _made(f.duplicate()) if f["n"] > 0 else 0
		_pipes[key] = id if ui._feature(id).get("type") == "pipe" else 0
	return {} if _pipes[key] == 0 else f.merged({"id": _pipes[key]})

## The nearest exact point to the pointer: a corner, the middle of an edge, or the centre of a face or of a round edge.
## hit: the solid below the pointer, or {}. Gives {p, text, body}, or {}.
func _snap_point(o: Vector3, d: Vector3, hit: Dictionary) -> Dictionary:
	var best := 0.015   # 15 mm at a distance of 1 m
	var out := {}
	var list: Array = []
	var c: Variant = _find_corner(o, d, 0, best)
	if c != null:
		list.append({"p": c["p"], "text": "Corner", "body": c["body"]})
	if not hit.is_empty():
		var f := _face_of(hit)
		if f["n"] > 0 and [_spots.get("body"), _spots.get("n")] != [f["body"], f["n"]]:
			var r: Dictionary = ui.cad.exec({"cmd": "face_info", "body": f["body"], "face": f["n"]})
			if r.get("planar", false):   # In a hole, the last flat face stays. Thus the centre of the hole is available there.
				_spots = {"body": f["body"], "n": f["n"], "list": r["centers"].map(func(a: Array) -> Dictionary: return {"p": U.v3(a), "text": "Centre of the round edge", "body": f["body"]})
					+ [{"p": U.v3(r["origin"]), "text": "Centre of the face", "body": f["body"]}]}
	list.append_array(_spots.get("list", []))
	var e: Variant = _find_edge(o, d, 0)
	if e != null:
		var r: Dictionary = ui.cad.exec({"cmd": "edge_info", "body": e["body"], "edge": e["n"]})
		if r.has("middle") and not (r.get("kind", "") == "circle" and float(r["length"]) > TAU * float(r["radius"]) * 0.999):
			list.append({"p": U.v3(r["middle"]), "text": "Middle of the edge", "body": e["body"]})
	for q: Dictionary in list:
		var a := d.angle_to((q["p"] as Vector3) - o)
		if a < best and not ui.section.hides(q["p"]):
			best = a
			out = q
	return out

## True if a pattern can use the edge or the face as its axis.
func _has_axis(h: Dictionary) -> bool:
	if not h["kind"] in ["edge", "face"] or int(h.get("n", 0)) <= 0:
		return false
	var key := [h["body"], h["kind"], h["n"]]
	if not _axes.has(key):
		_axes[key] = str(ui.cad.exec({"cmd": h["kind"] + "_info", "body": h["body"], h["kind"]: h["n"]}).get("kind", "")) in ["line", "circle", "cylinder", "cone"]
	return _axes[key]

## An edge or a round face that gives the axis of a pattern.
func _find_round(o: Vector3, d: Vector3) -> Variant:
	var hit := _find_body(o, d)
	var e: Variant = _find_edge(o, d, 0)
	if e != null and _has_axis(e) and not ui.section.hides(e["p"]):
		return e
	if hit.is_empty():
		return null
	var f := _face_of(hit)
	return f if _has_axis(f) else null

## A sketch with points, or a position on a flat face.
func _find_spot(o: Vector3, d: Vector3) -> Variant:
	var hit := _find_body(o, d)
	if hit.is_empty() and _flat.is_empty():
		return _find_sketch(o, d, INF, true)
	# A large closed sketch behind the solid must not hide the face. The user can still point to its lines.
	for near: bool in [true, false]:
		var s: Variant = _find_sketch(o, d, hit.get("t", INF) + 0.5 if near else INF, near)
		if s != null and not (sketches[s["id"]] as SketchView).hole_points().is_empty():
			return s
	if not hit.is_empty():
		var f := _face_of(hit)
		if [_flat.get("body"), _flat.get("n")] != [f["body"], f["n"]]:
			var r: Dictionary = ui.cad.exec({"cmd": "face_info", "body": f["body"], "face": f["n"]})
			if r.get("planar", false):
				_flat = {"body": f["body"], "n": f["n"], "frame": SketchView.frame(r), "origin": r["origin"], "normal": r["normal"], "xdir": r["xdir"],
					"centers": r["centers"].map(func(a: Array) -> Vector3: return U.v3(a))}
	if _flat.is_empty():
		return null
	var here: bool = not hit.is_empty() and _flat["body"] == hit["body"] and absf(((_flat["frame"] as Transform3D).affine_inverse() * (hit["p"] as Vector3)).z) < 1e-3
	# In an existing hole, the pointer does not touch the face. The centre of the hole must be available there too.
	var p: Variant = hit["p"] if here else U.ray_plane(o, d, _flat["frame"].origin, _flat["frame"].basis.z)
	if p == null:
		return null
	var best: Variant = null
	var limit := (p as Vector3).distance_to(o) * 0.03
	for q: Vector3 in _flat["centers"] + [_flat["frame"].origin]:
		if q.distance_to(p) < limit:
			limit = q.distance_to(p)
			best = q
	if best == null and not here:
		return null
	var local: Vector3 = (_flat["frame"] as Transform3D).affine_inverse() * ((best if best != null else p) as Vector3)
	var at := Vector2(local.x, local.y)
	if best == null:
		at = at.snappedf(U.grid_step(ui.view.mm()))
	return {"kind": "spot", "body": _flat["body"], "n": _flat["n"], "p": _flat["frame"] * Vector3(at.x, at.y, 0), "at": [at.x, at.y], "origin": _flat["origin"], "normal": _flat["normal"], "xdir": _flat["xdir"],
		"text": "%s, %s" % [U.length(at.x), U.length(at.y)] if best == null else "Centre of the face" if best == _flat["frame"].origin else "Centre of the round edge"}

## The thumbstick goes through all elements on the ray, also through the elements that the solid hides.
## The element stays below the pointer until the pointer moves away from it.
func _go_behind(o: Vector3, d: Vector3, move: int) -> void:
	var w := want()
	if not _deep.is_empty() and (_deep["want"] != w or d.angle_to((_deep["item"]["p"] as Vector3) - o) > DEEP_ANGLE):
		_deep = {}
	if move != 0 and (w in ["", "face?", "edge?", "body", "body2", "axis", "own", "other"] or (w == "plane" and tool == "mirror3d")):
		var list := _all_on_ray(o, d, w)
		if list.size() > 1:
			var i := 0
			var now: Variant = hover if _deep.is_empty() else _deep["item"]
			for k in list.size():
				if now != null and _same(list[k], now):
					i = k
			i = posmod(i + move, list.size())
			_deep = {"item": list[i], "want": w, "text": "%d of %d" % [i + 1, list.size()]}
			ui.tick(0.3)
	if not _deep.is_empty():
		hover = _deep["item"]
		_hit = {}   # The pointer ends at the element, not at the surface before it.

## All elements on the ray that the current step can use. The nearest element is the first one.
func _all_on_ray(o: Vector3, d: Vector3, w: String) -> Array[Dictionary]:
	var out: Array[Dictionary] = []
	if hover != null and hover.has("p") and (hover["kind"] != "body" or w.begins_with("body")):
		out.append(hover)   # This is possibly an edge at the outer line, which the ray does not hit.
	var add := func(e: Dictionary) -> void:
		if not out.any(func(x: Dictionary) -> bool: return _same(x, e)):
			out.append(e)
	if w == "plane":
		var q: Variant = _find_plane(o, d, INF)
		if q != null:
			add.call(q)
	for h: Dictionary in _all_hits(o, d):
		if w == "plane":
			var f := _face_of(h)
			if f["n"] > 0 and _is_flat(f["body"], f["n"]):
				add.call(f)
			continue
		if w.begins_with("body"):
			add.call({"kind": "body", "body": h["body"], "p": h["p"]})
			continue
		if w != "face?":
			var e := int(ui.cad.pick_edge(h["body"], h["p"], h["t"] * 0.018))
			if e > 0:
				add.call({"kind": "edge", "body": h["body"], "n": e, "p": h["p"]})
		if w != "edge?":
			var f := _face_of(h)
			if f["n"] > 0:
				add.call(f)
	if w == "axis":
		out = out.filter(func(e: Dictionary) -> bool: return e["kind"] == "axis" or _has_axis(e))
	return out

## All points where the ray goes through a visible surface, in sequence.
func _all_hits(o: Vector3, d: Vector3) -> Array[Dictionary]:
	var out: Array[Dictionary] = []
	var from: Variant = ui.section.enter(o, d)
	if from == null:
		return out
	for id: int in bodies:
		if not bodies[id]["solid"]:
			continue
		var at: Vector3 = from
		for i in 64:
			var h: Dictionary = ui.cad.pick_ray(id, at, d)
			if h.is_empty():
				break
			var q: Vector3 = h["position"]
			if ui.section.hides(q):
				break
			var t := q.distance_to(o)
			out.append({"body": id, "t": t, "p": q, "normal": h["normal"], "tri": int(h["triangle"])})
			at = q + d * maxf(1e-3, t * 1e-5)
	out.sort_custom(func(a: Dictionary, b: Dictionary) -> bool: return a["t"] < b["t"])
	return out

static func _same(a: Dictionary, b: Dictionary) -> bool:
	return a["kind"] == b["kind"] and a.get("body") == b.get("body") and a.get("n") == b.get("n") and a.get("id") == b.get("id") and a.get("axis") == b.get("axis") and a.get("plane") == b.get("plane")

## Edge below the pointer. body: only this solid, or 0 for all solids.
func _find_edge(o: Vector3, d: Vector3, body: int) -> Variant:
	var hit := _find_body(o, d)
	var out: Variant = null
	if hit.is_empty():
		out = _find_outer_edge(o, d)
	else:
		var e := int(ui.cad.pick_edge(hit["body"], hit["p"], hit["t"] * 0.025))
		if e > 0:
			out = {"kind": "edge", "body": hit["body"], "n": e, "p": hit["p"]}
	return out if out != null and (body == 0 or out["body"] == body) else null

## The ends of all edges that are not closed. The result stays until the solid changes.
func _corners(id: int) -> PackedVector3Array:
	var b: Dictionary = bodies[id]
	if not b.has("corners"):
		var all := {}
		var empty := 0
		var n := 0
		while empty < 8:   # Some edges have no line, for example at the pole of a sphere.
			n += 1
			var l: PackedVector3Array = ui.cad.edge_points(id, n)
			if l.is_empty():
				empty += 1
				continue
			empty = 0
			if l[0].distance_to(l[-1]) > 1e-4 or l.size() == 2:
				for p: Vector3 in [l[0], l[-1]]:
					all[p.snappedf(1e-4)] = p
		b["corners"] = PackedVector3Array(all.values())
	return b["corners"]

## Nearest visible corner to the pointer. body: only this solid, or 0 for all solids.
func _find_corner(o: Vector3, d: Vector3, body: int, limit: float = 0.05) -> Variant:
	var near: Array[Dictionary] = []
	for id: int in bodies:
		if (body != 0 and id != body) or not bodies[id]["solid"]:
			continue
		for p in _corners(id):
			var a := d.angle_to(p - o)
			if a < limit and not ui.section.hides(p):
				near.append({"kind": "corner", "body": id, "p": p, "a": a})
	near.sort_custom(func(x: Dictionary, y: Dictionary) -> bool: return x["a"] < y["a"])
	for c in near:
		var l: float = (c["p"] as Vector3).distance_to(o)
		var hits := _all_hits(o, ((c["p"] as Vector3) - o) / l)
		if hits.is_empty() or hits[0]["t"] > l * 0.995:
			return c
	return null

## Finds an edge at the outer line of a solid, where the ray goes immediately past the solid.
func _find_outer_edge(o: Vector3, d: Vector3) -> Variant:
	var best := 0.018
	var out: Variant = null
	for id: int in bodies:
		var b: Dictionary = bodies[id]
		if not b["solid"]:
			continue
		var box: AABB = (b["mesh"] as ArrayMesh).get_aabb()
		if box.grow(box.get_center().distance_to(o) * best).intersects_ray(o, d) == null:
			continue
		var h: Dictionary = ui.cad.pick_edge_ray(id, o, d, best)
		if h["edge"] > 0:
			best = h["angle"]
			out = {"kind": "edge", "body": id, "n": h["edge"], "p": h["point"]}
	return out

## Edge or corner of a solid below the pointer, for the sketch editor.
func edge_at(main: Variant) -> Variant:
	var inv: Transform3D = ui.model.global_transform.affine_inverse()
	var o: Vector3 = inv * main.aim.origin
	var d: Vector3 = (inv.basis * -main.aim.basis.z).normalized()
	var corner: Variant = _find_corner(o, d, 0, 0.015)   # Near a corner, the corner has priority.
	if corner != null:
		return corner
	var hit := _find_body(o, d)
	if hit.is_empty():
		return _find_outer_edge(o, d)
	var e := int(ui.cad.pick_edge(hit["body"], hit["p"], (hit["p"] as Vector3).distance_to(o) * 0.025))
	return {"kind": "edge", "body": hit["body"], "n": e, "p": hit["p"]} if e > 0 else null

## Sizes of the selected element, or the measurement between two elements.
func facts() -> String:
	if tool != "select" or sel.is_empty() or sel[0]["kind"] == "sketch":
		return ""
	if sel.size() == 2:
		var m := _between()
		if m.is_empty():
			return ""
		var t := "Distance %s" % U.length(m["distance"], 2)
		if m.has("angle"):
			t += ", parallel" if absf(m["angle"]) < 0.005 else ", angle %s\u00b0" % U.num(m["angle"], 2)
		return t
	if sel.size() != 1:
		return ""
	var s := sel[0]
	if not s.has("facts"):
		var r: Dictionary = ui.cad.exec({"cmd": s["kind"] + "_info", "body": s["body"], s["kind"]: s["n"]})
		var out := ""
		if r.get("ok", false):
			var radius := float(r.get("radius", 0.0))
			out = "Diameter %s, " % U.length(radius * 2.0, 2) if radius > 0.0 else ""
			s["feature"] = int(r.get("feature", 0))
			s["round"] = s["kind"] == "face" and str(r.get("kind", "")) == "cylinder"
			s["value"] = ["diameter", radius * 2.0] if radius > 0.0 else ["length", float(r["length"])] if s["kind"] == "edge" else ["area", float(r["area"])]
			if s["kind"] == "edge":
				out += "length %s" % U.length(r["length"], 2)
			else:
				out += "area %s in\u00b2" % U.num(float(r["area"]) / (U.INCH * U.INCH), 3) if U.inches else "area %s mm\u00b2" % U.num(r["area"], 1)
				var b: Dictionary = ui.cad.exec({"cmd": "measure", "body": s["body"]})
				if b.get("ok", false):
					var v := float(b["volume"])
					var g: float = ui.weight.grams(int(s["body"]))
					if g > 0.0:
						out += ", weight of the solid %s (%s)" % [ui.weight.text(g), ui.weight.name_of(look(int(s["body"])))]
					var f: Dictionary = ui._feature(int(s["feature"]))
					if f.has("pitch_diameter"):
						out += ", pitch diameter of the gear %s" % U.length(float(f["pitch_diameter"]))
					if U.inches:
						out += ", volume of the solid %s in\u00b3" % U.num(v / (U.INCH * U.INCH * U.INCH), 3)
					else:
						out += ", volume of the solid %s" % (U.num(v / 1000.0, 2) + " cm\u00b3" if v >= 1000.0 else U.num(v, 1) + " mm\u00b3")
			out = out.left(1).to_upper() + out.substr(1)
		s["facts"] = out
	return s["facts"]

## Name and value of the measurement, for a variable. Two elements that touch give the angle. Gives [] if there is no measurement.
func measured() -> Array:
	if facts() == "":
		return []
	if sel.size() == 1:
		return sel[0].get("value", [])
	var m := _between()
	if float(m["distance"]) < 1e-6:
		return ["angle", float(m["angle"])] if m.has("angle") else []
	return ["distance", float(m["distance"])]

## The core measures only one time for each pair.
func _between() -> Dictionary:
	if tool != "select" or sel.size() != 2 or sel[0]["kind"] == "sketch":
		return {}
	var key := str([sel[0]["kind"], sel[0]["body"], sel[0]["n"]])
	var s := sel[1]
	if s.get("pair", "") != key:
		var q := sel.map(func(e: Dictionary) -> Dictionary: return {"body": e["body"], e["kind"]: e["n"]})
		var r: Dictionary = ui.cad.exec({"cmd": "measure_between", "a": q[0], "b": q[1]})
		s["pair"] = key
		s["between"] = r if r.get("ok", false) else {}
	return s["between"]

## Two different elements can be in the selection for a measurement. The tools use only the last kind.
func _group() -> Array[Dictionary]:
	return sel.filter(func(s: Dictionary) -> bool: return _same_kind(s, sel[-1]))

static func _same_kind(a: Dictionary, b: Dictionary) -> bool:
	return a["kind"] == b["kind"] and a.get("body") == b.get("body")

func _find_body(o: Vector3, d: Vector3) -> Dictionary:
	var best := {}
	var from: Variant = ui.section.enter(o, d)
	if from == null:
		_hit = {}
		return best
	for id: int in bodies:
		if not bodies[id]["solid"]:
			continue
		var h: Dictionary = ui.cad.pick_ray(id, from, d)
		if h.is_empty():
			continue
		var t := (h["position"] as Vector3).distance_to(o)
		if best.is_empty() or t < best["t"]:
			best = {"body": id, "t": t, "p": h["position"], "normal": h["normal"], "tri": int(h["triangle"])}
	# The section plane hides the part behind it. The cut surface is not a face of the solid.
	if not best.is_empty() and (ui.section.hides(best["p"]) or (from != o and _from_inside(best, d))):
		best = {}
	_hit = best
	return best

## True if the ray comes to the face from the inside of the solid.
func _from_inside(h: Dictionary, d: Vector3) -> bool:
	return (h["normal"] as Vector3).dot(d) > 0.0   # The normal points out of the solid.

func _face_of(h: Dictionary) -> Dictionary:
	return {"kind": "face", "body": h["body"], "n": int(ui.cad.pick_face(h["body"], h["tri"])), "p": h["p"]}

## With `closed_only`, a closed sketch has priority, also if an open sketch is nearer. An open sketch gets
## `open`: the tool does not highlight it, and a trigger pull gives the reason.
func _find_sketch(o: Vector3, d: Vector3, far: float, area: bool, closed_only: bool = false) -> Variant:
	var best: Variant = null
	var open: Variant = null
	var open_far := far
	for id: int in sketches:
		var v: SketchView = sketches[id]
		if not v.visible or id == int(data.get("sketch", 0)):
			continue
		var p: Variant = U.ray_plane(o, d, v.transform.origin, v.transform.basis.z)
		if p == null:
			continue
		var t := (p as Vector3).distance_to(o)
		var is_open := closed_only and not v.closed
		if t > (open_far if is_open else far):
			continue
		var l: Vector3 = v.transform.affine_inverse() * (p as Vector3)
		var q := Vector2(l.x, l.y)
		var on := area and v.closed and v.inside(q)
		for g: int in (v.lines if not on else {}):
			if v.lines[g].size() > 1 and v.distance(g, q, t * 0.02) < INF:
				on = true
				break
		for g: Dictionary in (v.points if not on else []):
			if v.types[g["geo"]] == "point" and (g["p"] as Vector2).distance_to(q) < t * 0.03:
				on = true
				break
		if on and is_open:
			open_far = t
			open = {"kind": "sketch", "id": id, "open": true}
		elif on:
			far = t
			best = {"kind": "sketch", "id": id}
	return best if best != null else open

## A curve of a finished sketch, for a plane across it.
func _find_curve(o: Vector3, d: Vector3, far: float) -> Variant:
	var out: Variant = null
	for id: int in sketches:
		var v: SketchView = sketches[id]
		var p: Variant = U.ray_plane(o, d, v.transform.origin, v.transform.basis.z) if v.visible and id != int(data.get("sketch", 0)) else null
		if p == null or (p as Vector3).distance_to(o) > far:
			continue
		var l: Vector3 = v.transform.affine_inverse() * (p as Vector3)
		var best := (p as Vector3).distance_to(o) * 0.02
		for g: int in v.lines:
			var e := v.distance(g, Vector2(l.x, l.y), best) if v.lines[g].size() > 1 and not v.texts.has(g) else INF
			if e < best:
				best = e
				far = (p as Vector3).distance_to(o)
				out = {"kind": "curve", "id": id, "geo": g, "p": p}
	return out

## The plane that an element gives: [the fields for sketch.begin, origin, normal and xdir]. Empty if there is none.
func _plane_ahead(h: Dictionary) -> Dictionary:
	var c := {}
	var grid := U.grid_step(ui.view.mm())
	var at: Vector3 = (h.get("p", Vector3.ZERO) as Vector3).snapped(Vector3.ONE * grid)   # The plane does not follow small movements of the hand.
	if data.has("first"):
		c = {"body": data["first"]["body"], "face": data["first"]["n"], "face2": h["n"]}
		if h["body"] != c["body"]:
			c["body2"] = h["body"]
	elif h["kind"] == "curve":
		c = {"across_sketch": h["id"], "across": h["geo"], "at": [at.x, at.y, at.z]}
	else:
		c = {"body": h["body"], "across" if h["kind"] == "edge" else "face": h["n"], "at": [at.x, at.y, at.z]}
	var key := str(c)
	if key == _ahead_key:
		return _ahead
	_ahead_key = key
	var ask := c.merged({"cmd": "sketch.preview_plane"})
	if tool == "change_plane":
		ask["sketch"] = data["feature"]
	var r: Dictionary = ui.cad.exec(ask)
	if r.has("angle"):   # The angle changes in steps of 5 degrees. The table of the sketch accepts each angle.
		c["angle"] = U.num(snappedf(float(str(r["angle"])), 5.0))
		r = ui.cad.exec(ask.merged({"angle": c["angle"]}))
	if r.has("end"):
		c["end"] = int(r["end"])
	r["fields"] = c
	_ahead = r
	return r

## Uses the plane of this element for the tool. False if there is no such plane.
func _use_plane(h: Dictionary) -> bool:
	_ahead_key = ""
	var r := _plane_ahead(h)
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

func _find_line(o: Vector3, d: Vector3) -> Variant:
	var v: SketchView = sketches[int(data["sketch"])]
	var p: Variant = U.ray_plane(o, d, v.transform.origin, v.transform.basis.z)
	if p == null:
		return null
	var l: Vector3 = v.transform.affine_inverse() * (p as Vector3)
	var q := Vector2(l.x, l.y)
	var best := (p as Vector3).distance_to(o) * 0.025
	var out: Variant = null
	for g: int in v.lines:
		if v.types[g] == "line":
			var e := v.distance(g, q, best)
			if e < best:
				best = e
				out = {"kind": "line", "geo": g}
	if out == null and minf(absf(q.x), absf(q.y)) < best:
		out = {"kind": "line", "geo": -1 if absf(q.y) < absf(q.x) else -2}
	return out

## A point of the sketch, for the first shape of a pattern.
func _find_place(o: Vector3, d: Vector3) -> Variant:
	var v: SketchView = sketches[int(data["sketch"])]
	var l := v.hole_places()
	var best := 0.04
	var out: Variant = null
	for g: int in l:
		var p: Vector3 = v.transform * Vector3(l[g].x, l[g].y, 0.0)
		var k := d.angle_to(p - o)
		if k < best:
			best = k
			out = {"kind": "place", "geo": g, "p": p}
	return out

## The middle of the shapes to copy.
func _sources_centre() -> Vector3:
	var box: Variant = null
	for id in sources:
		for f: Array in _faces_of(id):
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

func _axis_length() -> float:
	return 0.16 / ui.view.mm()

func _find_axis(o: Vector3, d: Vector3, names: Array = AXES.keys()) -> Variant:
	var best := 0.04
	var out: Variant = null
	for a: String in names:
		var t := clampf(U.ray_axis(o, d, Vector3.ZERO, AXES[a]), -_axis_length(), _axis_length())
		var p: Vector3 = AXES[a] * t
		var k := d.angle_to(p - o)
		if k < best and absf(t) > _axis_length() * 0.08:
			best = k
			out = {"kind": "axis", "axis": a, "p": p}
	return out

func _plane_corners(n: String) -> PackedVector3Array:
	var s: float = 0.075 / ui.view.mm()
	var x := Vector3.RIGHT if n != "YZ" else Vector3.UP
	var y := Vector3.UP if n == "XY" else Vector3.BACK
	return PackedVector3Array([(-x - y) * s, (x - y) * s, (x + y) * s, (y - x) * s])

func _find_plane(o: Vector3, d: Vector3, far: float) -> Variant:
	var out: Variant = null
	for n: String in PLANES:
		var p: Variant = U.ray_plane(o, d, Vector3.ZERO, PLANES[n])
		if p == null:
			continue
		var c := _plane_corners(n)
		var v: Vector3 = p
		if maxf(absf(v.x), maxf(absf(v.y), absf(v.z))) <= maxf(c[2].x, maxf(c[2].y, c[2].z)) and v.distance_to(o) < far:
			far = v.distance_to(o)
			out = {"kind": "plane", "plane": n, "p": v}
	return out

# --- Drawing ---

func _draw(o: Vector3, d: Vector3, eye: Vector3) -> void:
	var r := U.Ribbons3.new()
	r.eye = eye
	var w := 0.0011 if ui.magnifier.on else 0.0022   # The magnifier makes the lines wider.
	var w_ := want()
	var act: int = int(data.get("sketch", 0))
	var parts: Array = picks.map(func(p: Dictionary) -> int: return p["id"]) if w_ == "sketches?" else []   # The sections of a loft
	var again := false
	for id: int in sketches:
		var v: SketchView = sketches[id]
		if not v.visible:
			continue
		var on: bool = id == act or id == _selected_sketch() or parts.has(id) or (hover != null and hover["kind"] == "sketch" and hover["id"] == id and not hover.has("open"))
		var lw := eye.distance_to(v.transform.origin) * w
		var old: float = v.get_meta("w", 0.0)
		if ui.view.other_width(old, lw) and (old == 0.0 or not again):   # New lines for one sketch in each frame.
			again = true
			v.set_meta("w", lw)
			v.rebuild(lw, [], true)
			v.show_grid(Vector2.ZERO, 1.0, lw, false)
			v.overlay(U.Ribbons.new())
		if on:
			for g: int in v.lines:
				if not v.guides.has(g):
					r.path3(_lift(v, v.lines[g], 0.0), w * 1.6, U.C_ACCENT)
	if w_ == "area?" or not _shapes.is_empty() or (w_ == "line" and data.has("areas")):
		var id := int(_shapes["sketch"]) if not _shapes.is_empty() else act
		var on: Array = picks.map(func(p: Dictionary) -> int: return p["n"]) if w_ == "area?" else (_shapes["areas"] if not _shapes.is_empty() else data["areas"]).map(func(a: Array) -> int: return _area_at(id, U.v2(a)))
		for i in _areas(id).size():
			var near: bool = w_ == "area?" and hover != null and hover.get("n", -1) == i
			if near or on.has(i):
				var l := _lift(sketches[id], _areas(id)[i]["tris"], 0.0)
				var c := Color(U.C_ACCENT if on.has(i) else Color.WHITE, 0.5 if near and on.has(i) else 0.35 if on.has(i) else 0.2)
				for k in range(0, l.size() - 2, 3):
					r.quad3(l[k], l[k + 1], l[k + 2], l[k + 2], c)
	if w_ == "pin":
		pins.draw(int(data["feature"]), r, w, hover)
	if marked != 0 and sketches.has(_sketch_of(marked)):   # The sketch is possibly hidden.
		var v: SketchView = sketches[_sketch_of(marked)]
		for g: int in v.lines:
			r.path3(_lift(v, v.lines[g], 0.0), w * 1.6, U.C_SNAP)
	var al := _axis_length()
	for a: String in AXES:
		var c: Color = AXIS_COL[a]
		if w_ == "axis" or (w_ == "hinge" and data.has("plane") and PLANE_AXES[data["plane"]].has(a)):
			var h: bool = hover != null and hover["kind"] == "axis" and hover["axis"] == a
			r.seg3(-AXES[a] * al, AXES[a] * al, w * (4.0 if h else 2.2), U.C_ACCENT if h else c)
		else:
			r.seg3(Vector3.ZERO, AXES[a] * al * 0.35, w, Color(c, 0.75))
	if hover != null and (w_ == "face2" or (w_ in ["plane", "guide"] and tool in SKETCH_PLANES and hover["kind"] != "plane" and not (hover["kind"] == "face" and _is_flat(hover["body"], hover["n"])))):
		var p := _plane_ahead(hover)
		if p.get("ok", false):
			var t := SketchView.frame(p)
			var k: float = 0.075 / ui.view.mm()
			var c := [t * Vector3(-k, -k, 0), t * Vector3(k, -k, 0), t * Vector3(k, k, 0), t * Vector3(-k, k, 0)]
			r.quad3(c[0], c[1], c[2], c[3], Color(U.C_ACCENT, 0.4))
			for i in 4:
				r.seg3(c[i], c[(i + 1) % 4], w, U.C_ACCENT)
			r.seg3(t.origin, t * Vector3(0, 0, k * 0.5), w * 1.5, U.C_ACCENT)
	if hover != null and hover["kind"] == "curve":
		var v: SketchView = sketches[hover["id"]]
		r.path3(_lift(v, v.lines[hover["geo"]], 0.0), w * 3.0, Color.WHITE)
	if w_ in ["plane", "knife"]:
		for n: String in PLANES:
			var h: bool = hover != null and hover["kind"] == "plane" and hover["plane"] == n
			var c := _plane_corners(n)
			var k: Color = U.C_ACCENT if h else AXIS_COL[{"XY": "Z", "XZ": "Y", "YZ": "X"}[n]]
			r.quad3(c[0], c[1], c[2], c[3], Color(k, 0.4 if h else 0.16))
			for i in 4:
				r.seg3(c[i], c[(i + 1) % 4], w, k)
	var info := ""
	var at: Variant = null
	if w_ == "line":
		var v: SketchView = sketches[act]
		var ext := _axis_length() * 0.8
		for g: int in [-1, -2]:
			var x: Vector3 = v.transform.basis.x if g == -1 else v.transform.basis.y
			r.seg3(v.transform.origin - x * ext, v.transform.origin + x * ext, w, AXIS_COL["X" if g == -1 else "Y"])
			if hover != null and hover["geo"] == g:
				r.seg3(v.transform.origin - x * ext, v.transform.origin + x * ext, w * 2.5, U.C_ACCENT)
		if hover != null and int(hover["geo"]) > 0:
			r.path3(_lift(v, v.lines[hover["geo"]], 0.0), w * 3.0, Color.WHITE)
	elif w_ == "pull":
		var v: SketchView = sketches[act]
		var n := _way()
		var c := U.C_BAD if tool in ["pocket", "hole"] or (tool in SHAPES and op == "cut") else U.C_ACCENT
		var two := side == 1 and not _to_face
		var lo := -length * 0.5 * n if two else 0.0
		var hi := length * 0.5 * n if two else length * n
		if data.has("second"):   # The first length stays visible.
			lo = -absf(data["second"]) * n
		var shapes: Array[PackedVector2Array] = []
		if tool == "hole":
			for q in v.hole_points():
				shapes.append(U.arc_points(q, _size * 0.5, 0, TAU))
				if head > 0:
					shapes.append(U.arc_points(q, _head_radius(), 0, TAU) if head != NUT else _hexagon(q, _head_radius()))
		elif data.has("thin"):
			shapes = _wall
		elif data.has("areas"):
			shapes = _outline(act, data["areas"])
		else:
			for g: int in v.lines:
				if not v.guides.has(g) and v.lines[g].size() > 1:
					shapes.append(v.lines[g])
		for l in shapes:
			var a := _lift(v, l, lo)
			var b := _lift(v, l, hi)
			r.path3(b, w, c)
			r.path3(a, w, c)
			for i in range(1, a.size()):
				r.quad3(a[i - 1], a[i], b[i], b[i - 1], Color(c, 0.22))
			r.seg3(a[0], b[0], w * 0.7, c)
		var m := _centre(v)
		var p0: Vector3 = v.transform * Vector3(m.x, m.y, 0)
		var p1: Vector3 = v.transform * Vector3(m.x, m.y, length * n)
		r.seg3(p0, p1, w * 1.2, Color.WHITE)
		r.dot3(p1, w * 4.0, Color.WHITE)
		info = ("Up to this face" if hover != null else "Point to a flat face") if _to_face else _option() if side == THROUGH or data.get("through2", false) else "%s   %s" % [U.length(absf(length)), _option()]
		if data.has("taper"):
			info += "\nSides: %s\u00b0" % data["taper"]
		at = p1
	elif w_ == "sketches?":   # A line through the sections shows their sequence.
		var l := PackedVector3Array()
		for id: int in parts.filter(func(i: int) -> bool: return sketches.has(i)):
			var c := _middle(id)
			l.append(sketches[id].transform * Vector3(c.x, c.y, 0))
			r.dot3(l[-1], w * 4.0, U.C_ACCENT)
		if l.size() > 2 and (loft_type > 1 if tool == "loft" else ui._feature(int(data["feature"])).get("closed", false)):
			l.append(l[0])
		if l.size() > 1:
			r.path3(l, w * 1.2, U.C_SNAP)
		if hover != null:
			var c := _middle(hover["id"])
			at = sketches[hover["id"]].transform * Vector3(c.x, c.y, 0)
			info = "Section %d" % (parts.find(hover["id"]) + 1) if parts.has(hover["id"]) else "New section %d" % (parts.size() + 1)
	elif w_ == "base":
		var v: SketchView = sketches[act]
		var l := v.hole_places()
		var near := int(hover["geo"]) if hover != null else _nearest_place()
		for g: int in l:
			var p: Vector3 = v.transform * Vector3(l[g].x, l[g].y, 0.0)
			var s := eye.distance_to(p) * (0.014 if g == near else 0.009)
			r.path3(_lift(v, U.arc_points(l[g], s, 0, TAU), 0.0), w * (3.0 if g == near else 1.6), U.C_SNAP if g == near else U.C_ACCENT)
	elif w_ == "points" and hover != null and hover["kind"] == "spot":
		var c: Color = U.C_ACCENT if hover["text"].contains(",") else U.C_SNAP
		var f := SketchView.frame(hover)
		for a: Vector3 in [f.basis.x, f.basis.y]:
			r.seg3(hover["p"] - a * eye.distance_to(hover["p"]) * 0.03, hover["p"] + a * eye.distance_to(hover["p"]) * 0.03, w, c)
		r.dot3(hover["p"], w * 3.5, c)
		info = hover["text"]
		at = hover["p"]
	elif w_ == "at" and hover != null:
		var p: Vector3 = hover["p"]
		r.dot3(p, w * 3.0, U.C_BAD if op == "cut" else U.C_ACCENT)
		r.seg3(Vector3.ZERO, p, w * 0.6, Color(U.C_ACCENT, 0.5))
		info = "%s, %s, %s" % [U.length(p.x), U.length(p.y), U.length(p.z)] if U.inches else "%s, %s, %s" % [U.num(p.x), U.num(p.y), U.num(p.z)]
		if hover.has("text"):
			info = hover["text"] + "\n" + info
		if not bodies.is_empty():
			info += "\n" + OP_NAME[op]
		at = p
	elif tool == "fill_pattern" and data.has("wall"):
		info = filling.draw(r, data, w)
		at = o + d * 0.3 / ui.view.mm()
	elif tool in ["pipe", "edit_points"]:
		var q := pipe.draw(r, hover if w_ == "way" else null, w)
		info = q.get("text", "")
		at = q.get("at", pipe.points[-1]["p"] if info != "" else null)
	elif w_ in ["from", "to"] and hover != null:
		at = hover["p"]
		r.dot3(at, w * 3.5, U.C_SNAP if hover.has("text") else U.C_ACCENT)
		info = hover.get("text", "")
		if w_ == "to":
			var by: Vector3 = hover["p"] - data["from"]
			r.seg3(data["from"], at, w * 1.2, U.C_ACCENT)
			info = (info + "\n" if info != "" else "") + "%s, %s, %s" % [U.length(by.x), U.length(by.y), U.length(by.z)]
	_ghost.visible = w_ == "to" and hover != null and bodies.has(int(data["body"]))
	if _ghost.visible:
		var of := [int(data["body"]), bodies[int(data["body"])]["mesh"]]
		if of != _ghost_of:
			_ghost_of = of
			_ghost.mesh = ui.cad.body_edges(of[0])
		_ghost.position = hover["p"] - data["from"]
	for s: Dictionary in Array(sel) + Array(picks) + ([hover] if hover != null else []):
		if s["kind"] == "edge":
			_edge(r, s, w * 2.4, Color.WHITE if s == hover else U.C_ACCENT)
	if w_.begins_with("corner"):
		var l: Array = data.get("points", []).map(func(a: Array) -> Vector3: return U.v3(a))
		if hover != null:
			l.append(hover["p"])
			r.dot3(hover["p"], w * 5.0, Color.WHITE)
		for i in l.size():
			r.dot3(l[i], w * 3.5, U.C_ACCENT)
			r.seg3(l[i], l[(i + 1) % l.size()], w * 1.2, U.C_ACCENT)
		if l.size() == 3:
			r.quad3(l[0], l[1], l[2], l[0], Color(U.C_ACCENT, 0.3))
	var m := _between()
	if not m.is_empty() and float(m["distance"]) > 1e-6:
		var a := U.v3(m["points"][0])
		var b := U.v3(m["points"][1])
		r.seg3(a, b, w * 1.4, U.C_SNAP)
		r.dot3(a, w * 3.0, U.C_SNAP)
		r.dot3(b, w * 3.0, U.C_SNAP)
		info = U.length(m["distance"], 2)
		at = (a + b) * 0.5
	if not _deep.is_empty() and hover != null:
		info = _deep["text"]
		at = hover["p"]
	for h: PullHandle in [handle2, handle] if handle2.hover or handle2.held else [handle, handle2]:
		var size := h.draw(r, d)
		if size != "" and at == null:
			info = size
			at = h.label_at()
	_highlight()
	r.commit(_over)
	ui.show_info(ui.model.global_transform * (at as Vector3) if at != null else null, info, "")

func _edge(r: U.Ribbons3, s: Dictionary, w: float, c: Color) -> void:
	if not s.has("line"):
		s["line"] = ui.cad.edge_points(s["body"], s["n"]) if ui.cad.has_method("edge_points") else PackedVector3Array()
	if (s["line"] as PackedVector3Array).is_empty():
		r.dot3(s["p"], w * 2.0, c)
	else:
		r.path3(s["line"], w, c)

func _lift(v: SketchView, l: PackedVector2Array, z: float) -> PackedVector3Array:
	var out := PackedVector3Array()
	for p in l:
		out.append(v.transform * Vector3(p.x, p.y, z))
	return out

## Colours the selected faces and the face below the pointer. Builds the mesh only after a change.
func _highlight() -> void:
	var list: Array = []
	for s: Dictionary in Array(sel) + Array(picks):
		if s["kind"] == "face":
			list.append([s["body"], s["n"], Color(U.C_ACCENT, 0.55)])
	if data.has("body") and tool in ["join", "subtract", "common"]:
		list.append([data["body"], 0, Color(U.C_ACCENT, 0.4)])
	if hover != null and hover["kind"] in ["face", "body"]:
		list.append([hover["body"], hover.get("n", 0), Color(1, 1, 1, 0.3)])
	for id: int in ([marked] if marked != 0 else []) + (sources if tool in COPIES else []):
		for f: Array in _faces_of(id):
			list.append([f[0], f[1], Color(U.C_SNAP, 0.35)])
	var key := str(list)
	if key == _face_key:
		return
	_face_key = key
	var r := U.Ribbons.new()
	for h: Array in list:
		if not bodies.has(h[0]) or bodies[h[0]]["mesh"] == null:
			continue
		var p: PackedVector3Array = ui.cad.face_triangles(h[0], h[1])
		var c := PackedColorArray()
		c.resize(p.size())
		c.fill(h[2])
		r.v.append_array(p)
		r.c.append_array(c)
	r.commit(_face_mesh)

## The faces that a feature made: [solid, face]. The result stays until the solid changes.
func _faces_of(feature: int) -> Array:
	var out := []
	for id: int in bodies:
		var b: Dictionary = bodies[id]
		if not b["solid"]:   # Also a hidden solid
			continue
		if not b.has("made"):
			var made := {}
			var by: Array = ui.cad.exec({"cmd": "face_features", "body": id}).get("features", [])   # One command for all faces.
			for i in by.size():
				var f := int(by[i])
				if not made.has(f):
					made[f] = []
				made[f].append([id, i + 1])
			b["made"] = made
		out.append_array(b["made"].get(feature, []))
	return out

## The sketch of a feature. A sketch gives itself. 0: there is no sketch.
func _sketch_of(feature: int) -> int:
	var f: Dictionary = ui._feature(feature)
	var l := sections(f)
	return feature if sketches.has(feature) else l[0] if not l.is_empty() else int(f.get("sketch", 0))
