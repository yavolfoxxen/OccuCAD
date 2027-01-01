# SPDX-License-Identifier: LGPL-2.1-or-later
# The scan mode: opens a point cloud, cleans it and measures it. The VR interface calls this file in the same way as part_editor.gd.
# The scan is a child of the model, in millimetres. All slow work is in the VrCloud node (cloud/gdext).
extends RefCounted

const U := preload("res://vr/util.gd")
const SlowHand := preload("res://vr/slow_hand.gd")
const AppLog := preload("res://app_log.gd")
const LIST := {
	"scan_sphere": {"label": "Sphere tool", "icon": [["c", 4,4,3], ["d", 4,4], ["d", 1.6,2.2], ["d", 6.2,5.6]]},
	"scan_box": {"label": "Box select", "icon": [["l", 1,1, 2.4,1], ["l", 5.6,1, 7,1, 7,2.4], ["l", 7,5.6, 7,7, 5.6,7], ["l", 2.4,7, 1,7, 1,5.6], ["l", 1,2.4, 1,1], ["d", 4,4], ["d", 3,5.2]]},
	"scan_grow": {"label": "Touching points", "icon": [["d", 4,4], ["d", 2.4,3.2], ["d", 5.5,3], ["d", 4.8,5.6], ["d", 2.8,5.6], ["c", 4,4.2,3.4]]},
	"scan_cut": {"label": "Cut plane", "icon": [["l", 1,6.4, 7,1.6], ["d", 5.4,5.4], ["d", 3.6,6.4], ["d", 6.6,4]]},
	"scan_clean": {"label": "Clean", "icon": [["l", 6.8,1, 4.2,4], ["l", 2.6,3.4, 5.2,5.4], ["l", 2.6,3.4, 1,6.6], ["l", 5.2,5.4, 3.6,7.4], ["l", 1,6.6, 3.6,7.4]]},
	"scan_groups": {"label": "Small groups", "icon": [["c", 2.8,4.6,2.2], ["d", 6.4,1.6], ["d", 6.9,2.4]]},
	"scan_outliers": {"label": "Single points", "icon": [["l", 1,6.6, 7,6.6], ["l", 1,5.4, 7,5.4], ["d", 2.2,2], ["d", 5.6,3]]},
	"scan_table": {"label": "Find table", "icon": [["l", 0.8,5, 4,3.6, 7.2,5, 4,6.6, 0.8,5], ["l", 4,3.4, 4,1.2]]},
	"scan_thin": {"label": "Fewer points", "icon": [["d", 1.4,1.4], ["d", 4,1.4], ["d", 6.6,1.4], ["d", 1.4,6.6], ["d", 6.6,6.6], ["d", 4,4]]},
	"scan_smooth": {"label": "Smooth", "icon": [["l", 0.8,5, 2,3.6, 3.4,3.2, 4.8,4, 6,4.6, 7.2,3.6], ["d", 2,2], ["d", 5,6]]},
	"scan_delete": {"label": "Delete points", "icon": [["l", 1.5,2, 6.5,2], ["l", 2.2,2, 2.7,7.2, 5.3,7.2, 5.8,2], ["l", 3.2,2, 3.2,1, 4.8,1, 4.8,2]]},
	"scan_keep": {"label": "Keep only these", "icon": [["c", 4,4,2], ["l", 0.8,0.8, 1.8,1.8], ["l", 7.2,0.8, 6.2,1.8], ["l", 0.8,7.2, 1.8,6.2], ["l", 7.2,7.2, 6.2,6.2]]},
	"scan_invert": {"label": "Invert selection", "icon": [["l", 1,1, 7,1, 7,7, 1,7, 1,1], ["l", 1,7, 7,1], ["d", 5.4,5.4]]},
	"scan_clear": {"label": "Clear selection", "icon": [["c", 4,4,3.2], ["l", 2.6,2.6, 5.4,5.4], ["l", 5.4,2.6, 2.6,5.4]]},
	"scan_plane": {"label": "Fit plane", "icon": [["l", 0.8,4.4, 4,2.4, 7.2,4.4, 4,6.4, 0.8,4.4], ["d", 3,4.2], ["d", 5,4.6]]},
	"scan_solid": {"label": "Make solid", "icon": [["l", 1,2.6, 4,1, 7,2.6, 4,4.2, 1,2.6, 1,5.8, 4,7.4, 7,5.8, 7,2.6], ["l", 4,4.2, 4,7.4], ["d", 4,2.6]]},
	"scan_sketch": {"label": "Sketch on plane", "icon": [["l", 0.8,5.4, 4,3.6, 7.2,5.4, 4,7.2, 0.8,5.4], ["l", 3.4,5.2, 6.4,1.4], ["d", 3.2,5.4]]},
	"scan_cylinder": {"label": "Fit cylinder", "icon": [["l", 1.5,2, 2.6,1.2, 5.4,1.2, 6.5,2, 5.4,2.8, 2.6,2.8, 1.5,2, 1.5,6.2, 2.6,7, 5.4,7, 6.5,6.2, 6.5,2], ["d", 4,5]]},
	"scan_ball": {"label": "Fit sphere", "icon": [["c", 4,4,3.2], ["d", 2.4,3], ["d", 5.4,3.4], ["d", 4,6]]},
	"scan_level": {"label": "Set as bottom", "icon": [["l", 0.8,6.6, 7.2,6.6], ["l", 4,1, 4,5.2], ["l", 2.8,4, 4,5.2, 5.2,4]]},
	"scan_front": {"label": "Set as front", "icon": [["l", 1,6.8, 1,2.4, 5,2.4, 5,6.8, 1,6.8], ["l", 5,2.4, 7.2,1, 7.2,5.2, 5,6.8], ["l", 1,2.4, 3.2,1, 7.2,1], ["l", 2.2,4.6, 3.8,4.6]]},
	"scan_zero": {"label": "Set as zero", "icon": [["l", 4,0.8, 4,7.2], ["l", 0.8,4, 7.2,4], ["c", 4,4,1.8]]},
	"scan_scale": {"label": "Set true size", "icon": [["l", 1,2, 1,6], ["l", 7,2, 7,6], ["l", 1,4, 7,4], ["d", 1,4], ["d", 7,4]]},
	"scan_unit": {"label": "Change unit", "icon": [["l", 0.8,2.8, 7.2,2.8, 7.2,5.6, 0.8,5.6, 0.8,2.8], ["l", 2.4,2.8, 2.4,4.2], ["l", 4,2.8, 4,4.8], ["l", 5.6,2.8, 5.6,4.2]]},
	"scan_variable": {"label": "Make variable", "icon": [["l", 1,2, 4,6.5], ["l", 4,2, 1,6.5], ["l", 5.4,3.6, 7.2,3.6], ["l", 5.4,5.2, 7.2,5.2]]},
	"scan_ground": {"label": "Ground points", "icon": [["l", 0.8,6, 2.4,4.6, 4,5.6, 5.6,4, 7.2,5.2], ["l", 0.8,7.2, 7.2,7.2]]},
	"scan_compare": {"label": "Compare with part", "icon": [["l", 1,6.6, 1,3, 4,1.4, 7,3, 7,6.6, 1,6.6], ["d", 1.8,2], ["d", 4,0.6], ["d", 6.2,2], ["d", 4,4.4]]},
	"scan_range": {"label": "Color range", "icon": [["l", 0.8,3, 7.2,3, 7.2,5, 0.8,5, 0.8,3], ["l", 2.4,3, 2.4,5], ["l", 4,2.2, 4,5.8], ["l", 5.6,3, 5.6,5]]},
	"scan_area": {"label": "Open area", "icon": [["l", 1,1, 7,1, 7,7, 1,7, 1,1], ["l", 3.4,2.4, 5.8,2.4, 5.8,4.8, 3.4,4.8, 3.4,2.4], ["d", 4.2,3.2], ["d", 5,3.2], ["d", 4.2,4], ["d", 5,4], ["d", 2,6]]},
	"scan_mark": {"label": "Largest difference", "icon": [["l", 0.8,6.4, 2.6,6, 4,2.6, 5.4,6, 7.2,6.4], ["c", 4,2.6,1.6], ["d", 4,2.6]]},
	"scan_surface": {"label": "Make surface", "icon": [["a", 4,4.4,3, 180,360], ["l", 1,4.4, 1,6.8, 7,6.8, 7,4.4], ["d", 2.4,3.4], ["d", 4,2.8], ["d", 5.6,3.4]]},
	"scan_clay": {"label": "Sculpt surface", "icon": [["a", 3.6,4.6,2.6, 0,360], ["l", 5,3.2, 7.2,1]]},
	"scan_mesh": {"label": "Edit as mesh", "icon": [["l", 1,6.4, 4,1.4, 7,6.4, 1,6.4], ["d", 1,6.4], ["d", 4,1.4], ["d", 7,6.4]]},
	"scan_flat": {"label": "Flat bottom", "icon": [["a", 4,5.6,3, 180,360], ["l", 0.6,5.6, 7.4,5.6]]},
	"scan_detail": {"label": "Surface detail", "icon": [["l", 1,1, 7,1, 7,7, 1,7, 1,1], ["l", 1,4, 7,4], ["l", 4,1, 4,7], ["l", 5.5,1, 5.5,4], ["l", 4,2.5, 7,2.5]]},
	"scan_save": {"label": "Save scan", "icon": [["l", 1,1, 5.8,1, 7,2.2, 7,7, 1,7, 1,1], ["l", 2.4,7, 2.4,4.4, 5.6,4.4, 5.6,7]]},
	"scan_close": {"label": "Close scan", "icon": [["l", 1,1, 1,7, 4.4,7], ["l", 1,1, 4.4,1], ["l", 3,4, 7,4], ["l", 5.6,2.6, 7,4, 5.6,5.4]]},
}
const NAME := "scan"
const END := "scan_close"      # The tool that ends this mode
const WHEEL_SCAN := [
	"scan_sphere",
	["Clean", "scan_clean", ["scan_clean", "scan_groups", "scan_outliers", "scan_table", "scan_thin", "scan_smooth"]],
	"scan_keep",
	["Measure", "scan_cylinder", ["scan_plane", "scan_cylinder", "scan_ball", "scan_variable", "scan_compare", "scan_range", "scan_sketch", "scan_solid"]],
	["Scan", "scan_save", ["scan_save", "scan_level", "scan_front", "scan_zero", "scan_scale", "scan_unit", "scan_area", "scan_close"]],
	"scan_cut",
	"scan_delete",
	["Select", "scan_box", ["scan_box", "scan_grow", "scan_invert", "scan_clear", "scan_ground", "scan_mark", ["Surface", "scan_surface", ["scan_surface", "scan_clay", "scan_mesh", "scan_flat", "scan_detail"]]]],
]
const WHEEL := WHEEL_SCAN
## More words that a user can say in the scan mode.
const SPOKEN := {"surface": "scan_surface", "make a surface": "scan_surface", "surface from scan": "scan_surface", "sculpt": "scan_clay", "make clay": "scan_clay", "sculpt scan": "scan_clay", "make mesh": "scan_mesh", "edit mesh": "scan_mesh",
	"flat base": "scan_flat", "detail": "scan_detail", "more detail": "scan_detail",
	"sphere": "scan_sphere", "select with sphere": "scan_sphere", "clean scan": "scan_clean", "remove table": "scan_table", "find the table": "scan_table", "delete": "scan_delete", "keep": "scan_keep",
	"keep selection": "scan_keep", "keep these": "scan_keep", "keep these points": "scan_keep", "invert": "scan_invert", "select nothing": "scan_clear", "box": "scan_box", "cut": "scan_cut", "section": "scan_cut", "bottom": "scan_level", "front": "scan_front", "turn to front": "scan_front", "front side": "scan_front", "make this the front": "scan_front", "zero": "scan_zero", "set zero point": "scan_zero",
	"compare": "scan_compare", "compare with solid": "scan_compare", "show differences": "scan_compare", "colour range": "scan_range", "show largest difference": "scan_mark", "next difference": "scan_mark",
	"area": "scan_area", "load area": "scan_area", "show all points": "scan_area", "full file": "scan_area",
	"solid": "scan_solid", "make a solid": "scan_solid", "sketch": "scan_sketch", "new sketch": "scan_sketch",
	"true size": "scan_scale", "unit": "scan_unit", "fit a sphere": "scan_ball", "find sphere": "scan_ball", "smooth points": "scan_smooth", "smooth the scan": "scan_smooth", "save": "scan_save", "close": "scan_close", "finish": "scan_close", "done": "scan_close"}
const BUSY := {"surface": "Make the surface", "load": "Open the scan", "save": "Save the scan", "mark.clean": "Find bad points", "mark.small_groups": "Find small groups", "mark.outliers": "Find single points",
	"mark.plane": "Find the table", "downsample": "Remove points", "smooth": "Smooth the points", "select.grow": "Find touching points", "fit": "Find the shape", "level": "Turn the scan", "front": "Turn the scan", "compare": "Compare the scan with the part"}
const UNITS := ["mm", "cm", "m", "in", "ft"]
const C_ADD := Color("ffb22e")
const C_REMOVE := Color("6db6ff")
const C_SLICE := Color(0.62, 0.45, 0.2)   # Darker than the lines of the sketch
const MOST := 6000             # Largest number of points near a sketch.
## This file exists while the app reads a scan. If it exists at the next start, that scan stopped the app. The file contains the path.
const MARK := "user://scan.mark"
const DETAIL := [64, 128, 192]  # Grid steps along the longest side of the surface
const DETAIL_NAMES := ["Low", "Medium", "High"]
const FOR_MESH := 96           # The same for a mesh. A mesh has 6000 triangles or less, so more detail has no use.
const SURFACE := ["scan_clay", "scan_mesh", "scan_flat", "scan_detail"]   # The tools for the surface that is visible
const SIDES := ["outside", "inside"]
const SHAPES := {"scan_plane": "plane", "scan_cylinder": "cylinder", "scan_ball": "sphere"}
const CUT_STRAIGHT := 5.0      # The same for the cut plane, which the hand holds.
const STRAIGHT := 0.5          # A plane with a smaller angle to a main plane, in degrees, becomes parallel to it.

var ui: Node
var most := 5000000             # From a larger file, the app uses one point of 2, 3 or more.
var active := false
var tool := "scan_sphere"
var remove := false            # The sphere removes points from the selection.
var radius := 0.03             # Size and distance of the sphere, in metres in the room
var reach := 0.12
var node: Node3D               # VrCloud
var state := {}
var file := ""
var saved := ""                # The file that contains exactly these points, or "" if there are changes.
var can_undo := false
var shown := false             # The scan stays visible with the part.
var near := PackedVector2Array()   # Points near the plane of the open sketch, on that plane. The sequence follows x.
var can_redo := false
var live := false              # The scan has the colors of the comparison, also while the user changes the part.
var extensions: PackedStringArray = []

var _stroke := false
var _last := Vector3.ZERO      # Last position of the sphere, in the scan
var _count := 0
var _tick_t := 0.0
var _slow := SlowHand.new()
var _from: Variant = null      # First corner of the box, or first point of a distance
var _helper: MeshInstance3D    # Box, plane, cylinder or ball
var _fit := {}
var _at: Variant = null        # The point of the surface that gave the shape, or null: the selection gave it.
var _diff := {}                # The result of the last comparison with the part
var _copy := ""                # A copy of the changes that the user did not save, if the headset stops the app
var _copied := true            # The copy has the last changes.
var _copying := false
var _solids: Array = []        # The meshes of the last comparison
var _solids_t := 0             # Time of their last change
var _lent := false             # The scan is visible with the part only because of its colors.
var _old := false              # The part is different now. The app must do the comparison again.
var _auto := false             # The app does the comparison again now. The user can continue to work.
var _range := 0.0              # The distance with the full color
var _extent := 100.0           # Size of the scan
var _marks: Array[Dictionary] = []   # The largest difference outside and inside: {label, dot}
var _mark := 1                 # The mark that the view shows
var _before := {}              # The scan before the load that operates now: {file, saved, active, shown}
var _slice: MeshInstance3D     # The points in `near`
var _slice_for: Variant = null # Plane of `near`, or null
var _saved := true
var _save_to := ""             # File of the save that operates now
var _quiet := false            # The part opens its scan. The scan mode does not start.
var _skin: MeshInstance3D      # The surface through the points. The points are hidden while it is visible.
var _skin_info := {}           # Its area, the area without points, and its volume
var _detail := 1
var _flat := false             # The surface has a flat bottom.
var _more := false             # The user selected a different detail.
var _to_mesh := false          # The next surface goes to the mesh mode.
var _sure := false             # The user pushed "Close scan" one time.

static func available() -> bool:
	return ClassDB.class_exists("VrCloud")

func setup() -> void:
	if not available() or node != null:
		return
	node = ClassDB.instantiate("VrCloud")
	AppLog.watch(node, "scan")
	node.name = "Scan"
	node.set("shader", load("res://cloud/points.gdshader"))
	ui.model.add_child(node)
	node.connect("finished", _on_finished)
	node.connect("changed", _read)
	extensions = node.call("get_extensions")
	_helper = MeshInstance3D.new()
	var m := StandardMaterial3D.new()
	m.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	m.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	m.cull_mode = BaseMaterial3D.CULL_DISABLED
	m.albedo_color = Color(0.38, 0.85, 0.58, 0.3)
	_helper.material_override = m
	_helper.visible = false
	node.add_child(_helper)
	for c: Color in [Color("ff7ae6"), Color("8a9dff")]:   # The colors of points outside and inside, but lighter
		var l := Label3D.new()
		l.font_size = 34
		l.pixel_size = 0.0004
		l.outline_size = 16
		l.no_depth_test = true
		l.render_priority = 20
		l.outline_render_priority = 19
		l.modulate = c
		l.visible = false
		node.add_child(l)
		var dot := MeshInstance3D.new()
		dot.mesh = SphereMesh.new()
		dot.material_override = U.flat_material(true, 18)
		(dot.material_override as StandardMaterial3D).albedo_color = c
		dot.visible = false
		node.add_child(dot)
		_marks.append({"label": l, "dot": dot})
	_skin = MeshInstance3D.new()
	var k := StandardMaterial3D.new()
	k.vertex_color_use_as_albedo = true
	k.vertex_color_is_srgb = true
	k.roughness = 0.8
	_skin.material_override = k
	_skin.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	_skin.visible = false
	ui.model.add_child(_skin)
	_slice = MeshInstance3D.new()
	var p := StandardMaterial3D.new()
	p.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	p.use_point_size = true
	p.point_size = 4.0
	p.albedo_color = C_SLICE
	_slice.material_override = p
	_slice.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	_slice.visible = false
	ui.model.add_child(_slice)
	node.visible = false

## Opens a file and starts the scan mode. Gives false if this is not possible.
func open(path: String, unit: String = "auto") -> bool:
	setup()
	if node == null:
		ui.toast("This version of the app cannot open scans.", true)
		return false
	if not _saved and file != "" and not _sure:
		_sure = true
		ui.toast("The scan has changes. Save it, or open the file again to lose them.", true)
		return false
	var was := {"file": file, "saved": saved, "active": active, "shown": shown}
	ui.save_needed.emit()   # A very large scan can stop the app.
	if not _load({"cmd": "load", "path": path, "unit": unit, "max_points": most}):
		return false
	_before = was
	_sure = false
	_quiet = false
	file = path
	saved = ""
	shown = false
	resume()
	return true

## Starts the scan mode again with the same points.
func resume() -> void:
	active = true
	node.visible = true
	_forget()
	_reset()

## Opens the scan of a part, without the scan mode. from has the fields of link().
func attach(path: String, from: Dictionary) -> void:
	setup()
	if node == null:
		return
	if saved != "" and saved == path and loaded():
		shown = true
		return
	if not _saved and loaded():
		ui.toast("The app did not open the scan of this part, because the open scan has changes. Save them first.", true)
		return
	if not FileAccess.file_exists(path):
		shown = false
		ui.toast("The scan of this part is not in the folder: %s." % path.get_file(), true)
		return
	if FileAccess.file_exists(MARK) and FileAccess.get_file_as_string(MARK) == path:   # Without this, the app could stop at each start.
		shown = false
		push_warning("The app did not open the last scan, because it stopped the app before.")
		ui.toast("The scan %s stopped the app, so it is not visible. To try again, open it from the Files panel." % path.get_file(), true)
		return
	var cmd := {"cmd": "load", "path": path}
	for k: String in ["unit", "origin"]:
		if from.has(k):
			cmd[k] = from[k]
	var was := {"file": file, "saved": saved, "active": false, "shown": false}
	if _load(cmd):
		_before = was
		file = path
		saved = ""
		shown = true
		_lent = false
		_quiet = true
		_forget()

func _load(cmd: Dictionary) -> bool:
	var f := FileAccess.open(MARK, FileAccess.WRITE)
	if f != null:
		f.store_string(cmd["path"])
		f.close()
	if _exec(cmd).get("ok", false):
		return true
	DirAccess.remove_absolute(MARK)
	return false

## The headset can stop the app at any time after a pause. This writes the changes that the user did not save to a file.
func keep_copy() -> void:
	if node == null or _saved or _copied or file == "" or state.get("busy", false):
		return
	_end_stroke()
	_copy = _copy_name()
	_copying = _exec({"cmd": "save", "path": ProjectSettings.globalize_path(_copy)}).get("ok", false)

func _copy_name() -> String:
	return ui.files_dir.path_join(_base() + "_unsaved.ply")

func _drop_copy() -> void:
	if _copy != "" and _copy != file:
		DirAccess.remove_absolute(_copy)
	_copy = ""
	_copied = true

## The data that brings the scan back to the same position: {file, unit, origin}. It is empty if the points are not in a file.
func link() -> Dictionary:
	if saved == "" or not loaded():
		return {}
	var out := {"file": saved.get_file(), "unit": str(state.get("unit", "mm"))}
	if state.has("origin"):   # 64-bit numbers. Do not use a Vector3.
		out["origin"] = state["origin"]
	return out

## True if there are points that the user can show again.
func loaded() -> bool:
	return node != null and file != "" and (_auto or not state.get("busy", false)) and int(state.get("alive", 0)) > 0

func _forget() -> void:
	near.clear()
	_slice_for = null
	if _slice != null:
		_slice.visible = false

## The scan together with the part. sketch is the view of the open sketch, or null. Call this in each frame.
## A sketch shows only the points near its plane.
func show_with(sketch: Node3D) -> void:
	if node == null or active:
		return
	var on := shown and loaded()
	node.visible = on and sketch == null
	_slice.visible = on and sketch != null
	_follow(on, sketch != null)
	_show_marks(on and sketch == null)
	if not _slice.visible:
		return
	if _slice_for == sketch.transform or state.get("busy", false):
		return
	_forget()
	_slice_for = sketch.transform
	_slice.visible = true
	var r: Dictionary = node.call("exec", {"cmd": "slice", "point": sketch.transform.origin, "normal": sketch.transform.basis.z, "max_points": MOST})
	var all: PackedVector3Array = r.get("points", PackedVector3Array())
	for p in all * sketch.transform:   # The same as the inverse of the transform for each point.
		near.append(Vector2(p.x, p.y))
	near.sort()
	var m := ArrayMesh.new()
	if not all.is_empty():
		var a := []
		a.resize(Mesh.ARRAY_MAX)
		a[Mesh.ARRAY_VERTEX] = all
		m.add_surface_from_arrays(Mesh.PRIMITIVE_POINTS, a)
	_slice.mesh = m

## Does the comparison again after a change of the part. It waits until the part does not change, and the display continues.
func _follow(on: bool, sketch: bool) -> void:
	if not live or not on:
		return
	var now: Array = ui.part.bodies.values().map(func(b: Dictionary) -> Variant: return b["mesh"])
	if now != _solids:
		_solids = now
		_solids_t = Time.get_ticks_msec()
		_old = true
	if _auto and (_old or sketch):   # The result has no use now, or the sketch needs the points.
		_old = true
		node.call("exec", {"cmd": "cancel"})
	if not _old or sketch or state.get("busy", false) or Time.get_ticks_msec() - _solids_t < 300:
		return
	_old = false
	var f := _faces()
	if f.is_empty():
		node.call("exec", {"cmd": "compare.off"})
		_diff = {}
	else:   # Two threads. The other processors stay free for the display.
		_auto = node.call("exec", {"cmd": "compare", "faces": f, "range": _range, "threads": 2}).get("ok", false)
	_read()

## True if the user must see the points in the solids.
func colored() -> bool:
	return live and shown and not active and loaded()

func _marked(i: int) -> bool:
	return live and not _old and not _auto and absf(_diff.get(SIDES[i], 0.0)) > 1e-4 and (_diff[SIDES[i]] > 0.0) == (i == 0)

## The marks have the same size at each distance.
func _show_marks(on: bool) -> void:
	for i in _marks.size():
		var l: Label3D = _marks[i]["label"]
		var dot: MeshInstance3D = _marks[i]["dot"]
		l.visible = on and _marked(i)
		dot.visible = l.visible
		if not l.visible:
			continue
		l.text = "%s %s" % [_length(absf(_diff[SIDES[i]])), SIDES[i]]
		var at: Vector3 = node.to_global(_diff[SIDES[i] + "_at"])
		var d: float = maxf(0.05, ui.eye().distance_to(at)) / 0.6
		var b := U.facing(at, ui.eye())
		dot.global_transform = Transform3D(Basis.IDENTITY.scaled(Vector3.ONE * 0.006 * d), at)
		l.global_transform = Transform3D(b.scaled(Vector3.ONE * d), at + b.y * 0.016 * d)

## Moves the view to the largest difference outside, then to the largest difference inside.
func _next_mark() -> void:
	for i in [1 - _mark, _mark]:
		if _marked(i):
			_mark = i
			var v := absf(_diff[SIDES[i]])
			ui.view.fit(_diff[SIDES[i] + "_at"], clampf(v * 8.0, _extent * 0.1, maxf(_extent * 0.1, _extent)), ui.head)
			ui.toast("Largest difference %s: %s." % [SIDES[i], _length(v)])
			return

## Box around the points near the open sketch.
func near_box() -> Rect2:
	var r := Rect2()
	if _slice != null and _slice.visible and not near.is_empty():
		r = Rect2(near[0], Vector2.ZERO)
		for p in near:
			r = r.expand(p)
	return r

## The point of the scan that is nearest to p on the open sketch, or null.
func snap(p: Vector2, radius_: float) -> Variant:
	if _slice == null or not _slice.visible:
		return null
	var best: Variant = null
	var d := radius_ * radius_
	for i in range(near.bsearch(Vector2(p.x - radius_, -INF)), near.size()):
		var q := near[i]
		if q.x > p.x + radius_:
			break
		if q.distance_squared_to(p) < d:
			d = q.distance_squared_to(p)
			best = q
	return best

## True if an open sketch shows points of the scan.
func below() -> bool:
	return _slice != null and _slice.visible and not near.is_empty()

## Finds a line, a circle or an arc in the points near p on the open sketch. The result is empty if there is no such shape.
func find_shape(p: Vector2, shape: String, radius_: float) -> Dictionary:
	if not below():
		return {}
	var r: Dictionary = node.call("exec", {"cmd": "fit.flat", "points": near, "at": p, "shape": shape, "reach": radius_})
	if not r.get("ok", false):
		return {}
	if shape == "line":   # The error of the scan must not turn a horizontal or a vertical line.
		var a: Vector2 = r["a"]
		var b: Vector2 = r["b"]
		var m := (a + b) * 0.5
		var d := b - a
		if absf(d.y) < absf(d.x) * tan(deg_to_rad(STRAIGHT)):
			r.merge({"level": "horizontal", "a": Vector2(a.x, m.y), "b": Vector2(b.x, m.y)}, true)
		elif absf(d.x) < absf(d.y) * tan(deg_to_rad(STRAIGHT)):
			r.merge({"level": "vertical", "a": Vector2(m.x, a.y), "b": Vector2(m.x, b.y)}, true)
	return r

## The nearest usual size. The difference is not larger than the error of the scan.
static func usual(v: float, error: float) -> float:
	var k := U.INCH if U.inches else 1.0
	for step: float in ([1.0, 0.5, 0.25, 0.125, 0.0625, 0.03125, 0.01] if U.inches else [10.0, 5.0, 1.0, 0.5, 0.1, 0.05]):
		var q := snappedf(v / k, step) * k
		if q > 0.0 and absf(q - v) <= error:
			return q
	return snappedf(v / k, 0.001 if U.inches else 0.01) * k

## A direction that is almost a main axis becomes this axis. The error of the scan must not turn the sketch.
static func _straight(n: Vector3, angle: float) -> Vector3:
	for axis: Vector3 in [Vector3.RIGHT, Vector3.UP, Vector3.BACK]:
		if absf(n.dot(axis)) > cos(deg_to_rad(angle)):
			return axis * signf(n.dot(axis))
	return n.normalized()

## Makes a sketch on the plane that the user found, or on the cut plane. On a cylinder, the sketch is at a right angle to the axis,
## with a circle. On a sphere, it is horizontal, with a point at the center. The scan stays visible with the part.
func _sketch() -> void:
	match _fit.get("shape", "cut" if state.get("clip", false) else ""):
		"plane":
			_open_sketch(_fit["point"], _fit["direction"])
		"cut":
			_open_sketch(state["clip_point"], state["clip_normal"])
		"cylinder":
			_ask_size("Diameter", _fit["radius"] * 2.0, _error(), func(e: String) -> void: _open_sketch(_near_end(), _fit["direction"], _near_end(), e))
		"sphere":
			_open_sketch(_fit["point"], Vector3.BACK, _fit["point"])
		_:
			ui.toast("Select Fit plane first, or set the cut plane.", true)

## Makes a solid cylinder or a solid sphere from the shape that the user found.
func _solid() -> void:
	if not _fit.get("shape", "") in ["cylinder", "sphere"]:
		ui.toast("Find a cylinder or a sphere first.", true)
		return
	_ask_size("Diameter", _fit["radius"] * 2.0, _error(), func(e: String) -> void:
		if _fit["shape"] == "cylinder":
			_ask_size("Length", _fit["length"], maxf(_error(), float(state.get("spacing", 0.0)) * 2.0), func(l: String) -> void: _open_sketch(_near_end(), _fit["direction"], _near_end(), e, l))
			return
		var at: Vector3 = _fit["point"]
		_to_part()
		var r: Dictionary = ui.exec({"cmd": "feature.add", "type": "sphere", "radius": "(%s) / 2" % e, "at": [snappedf(at.x, 0.01), snappedf(at.y, 0.01), snappedf(at.z, 0.01)], "op": "new"})
		ui.exec({"cmd": "group.end" if r.get("ok", false) else "group.cancel"}, true)
		if r.get("ok", false):
			ui.toast("The sphere is a new solid. To add it or to cut with it, open its table in the history."))

## The usual error of the shape, and not less than 0.3 percent of its size.
func _error() -> float:
	return maxf(2.0 * _fit["rms"], _fit["radius"] * 0.006)

## Asks for a size and proposes the nearest usual value. The user can type an expression or a variable.
func _ask_size(title: String, v: float, error: float, done: Callable) -> void:
	ui.ask(title, U.expr(usual(v, error)), func(e: String) -> void:
		if float(ui.cad.exec({"cmd": "eval", "expr": e}).get("value", 0.0)) > 0.0:
			done.call(e)
		else:
			ui.toast("The value must be more than 0.", true))

## The end of the cylinder that is nearest to the user.
func _near_end() -> Vector3:
	var half: Vector3 = (_fit["direction"] as Vector3).normalized() * _fit["length"] * 0.5
	var a: Vector3 = _fit["point"] + half
	var b: Vector3 = _fit["point"] - half
	var eye: Vector3 = node.to_local(ui.eye())
	return a if a.distance_to(eye) < b.distance_to(eye) else b

## Stops the scan mode and keeps the scan visible with the part. This starts a group of commands.
func _to_part() -> void:
	close()
	shown = true
	_lent = false
	ui.exec({"cmd": "group.begin"})
	ui.link_scan()

## center: the position of a circle with this diameter, or of a point if there is no diameter. length: also make a solid cylinder that goes away from the user.
func _open_sketch(o: Vector3, n: Vector3, center: Variant = null, diameter := "", length := "") -> void:
	n = _straight(n, STRAIGHT)
	if n.dot(node.to_local(ui.eye()) - o) < 0.0:   # The front of the sketch points to the user.
		n = -n
	var x := Vector3.BACK.cross(n)   # Horizontal
	x = x.normalized() if x.length() > 0.01 else Vector3.RIGHT
	var y := n.cross(x)
	var main: bool = n.abs().is_equal_approx(n.abs().round())
	if center != null and main:   # The position then has the same zero point as the part.
		o = n * n.dot(o)
	var points: Array = [o, o + x * 10.0, o + y * 10.0].map(func(p: Vector3) -> Array: return [p.x, p.y, p.z])
	var why := " The scan has changes." if not _saved else " This area does not have its own file." if saved == "" else ""
	_to_part()
	var r: Dictionary = ui.exec({"cmd": "sketch.begin", "points": points})
	if r.get("ok", false) and center != null:
		_place(Vector2((center - o).dot(x), (center - o).dot(y)), diameter)
	if r.get("ok", false) and length != "":
		var id: int = r["sketch"]
		ui.exec({"cmd": "sketch.close"})
		r = ui.exec({"cmd": "feature.add", "type": "pad", "sketch": id, "length": length, "reversed": true, "op": "new"})
	ui.exec({"cmd": "group.end" if r.get("ok", false) else "group.cancel"}, true)
	if not r.get("ok", false):
		return
	if length != "":
		ui.toast("The cylinder is a new solid.")
		return
	show_with(ui.sketch.view)
	ui.fit()
	ui.toast("The points of the scan near the sketch are visible." + (why + " Save the scan, so that the part can open it again." if why != "" else ""))

## Puts a circle or a point in the open sketch. Two dimensions give its position, so the user can change them to exact values.
func _place(p: Vector2, diameter: String) -> void:
	p = p.snapped(Vector2(0.01, 0.01))
	var cmd := {"cmd": "sketch.add", "kind": "point", "points": [p]}
	if diameter != "":
		cmd.merge({"kind": "circle", "radius": float(ui.cad.exec({"cmd": "eval", "expr": diameter}).get("value", 10.0)) * 0.5}, true)
	var ids: Array = ui.exec(cmd).get("ids", [])
	if ids.is_empty():
		return
	var at := {"geo": int(ids[0]), "pos": 3 if diameter != "" else 1}
	var zero := {"geo": -1, "pos": 1}
	for i in 2:
		if absf(p[i]) < 0.005:   # On the axis
			ui.exec({"cmd": "sketch.constrain", "type": "point_on", "a": at, "b": {"geo": -2 if i == 0 else -1, "pos": 0}})
		else:   # The core measures from a to b.
			ui.exec({"cmd": "sketch.constrain", "type": "distance_x" if i == 0 else "distance_y", "a": zero if p[i] > 0.0 else at, "b": at if p[i] > 0.0 else zero, "expr": U.num(absf(p[i]), 2)})
	if diameter != "":
		ui.exec({"cmd": "sketch.constrain", "type": "diameter", "a": {"geo": int(ids[0]), "pos": 0}, "expr": diameter})

func close() -> void:
	if state.get("busy", false):
		node.call("exec", {"cmd": "cancel"})
	elif live:
		_lent = _lent or not shown
		shown = true
		ui.toast("The colors stay with the part. To hide the scan, open the history.")
	elif _lent:
		_lent = false
		shown = false
	active = false
	_show_marks(false)
	_forget()
	_end_stroke()
	_reset()
	if node != null:
		node.visible = false
		node.call("set_brush", Vector3.ZERO, 0.0, C_ADD)
	ui.show_info(null, "", "")

func _reset() -> void:
	_drop_surface()
	tool = "scan_sphere"
	remove = false
	_from = null
	_fit = {}
	if _helper != null:
		_helper.visible = false

## Box around the visible points, in millimetres. The function "Fit view" uses it.
func bounds() -> AABB:
	var r: Dictionary = node.call("exec", {"cmd": "bounds"}) if node != null else {}
	return r.get("box", AABB(Vector3(-50, -50, -50), Vector3(100, 100, 100)))

func undo() -> bool:
	return _step("undo")
func redo() -> bool:
	return _step("redo")
func _step(cmd: String) -> bool:
	_end_stroke()
	_fit = {}
	_helper.visible = false
	_drop_surface()
	return _exec({"cmd": cmd}).get("ok", false)

static func phrases() -> Dictionary:
	var out := {}
	for id: String in LIST:
		out[(LIST[id]["label"] as String).to_lower()] = id
	out.merge(SPOKEN, true)
	return out

func _exec(cmd: Dictionary) -> Dictionary:
	var r: Dictionary = node.call("exec", cmd)
	if not r.get("ok", false):
		ui.toast(str(r.get("error", "The command did not work.")), true)
		ui.tick(0.9, 0.12)
	_read()
	if r.get("ok", false) and cmd["cmd"] in ["delete", "keep", "downsample", "smooth", "level", "front", "transform", "unit", "undo", "redo"]:
		_saved = false
		_copied = false
		saved = ""
	return r

func _read() -> void:
	state.merge(node.call("get_state"), true)   # During a slow command, the other data stay.
	if not state.get("busy", false):
		if active and not state["compared"]:   # The user moved the scan.
			live = false
		can_undo = state["can_undo"]
		can_redo = state["can_redo"]

func can(id: String) -> bool:
	if state.get("busy", false):
		return id == "scan_close"
	var n: int = state.get("selected", 0)
	match id:
		"scan_delete", "scan_keep", "scan_clear":
			return n > 0
		"scan_compare":
			return state.get("compared", false) or not ui.part.bodies.is_empty()
		"scan_range":
			return state.get("compared", false)
		"scan_mark":
			return _marked(0) or _marked(1)
		"scan_ground":
			return state.get("has_classes", false)
		"scan_clay", "scan_mesh", "scan_flat", "scan_detail":
			return not _skin_info.is_empty()
		"scan_variable":
			return _fit.get("radius", 0.0) > 0.0
		"scan_sketch":
			return not _fit.is_empty() or state.get("clip", false)
		"scan_area":
			return int(state.get("step", 1)) > 1 or state.get("area", false)
		"scan_solid":
			return _fit.get("shape", "") in ["cylinder", "sphere"]
		"scan_zero":
			return n > 0 or _fit.get("shape", "plane") != "plane"
	return LIST.has(id)

func action(id: String) -> void:
	_end_stroke()
	if state.get("busy", false) and id != "scan_close":
		ui.toast("Wait until this step is complete, or push B to stop it.", true)
		return
	if not id in ["scan_close", "scan_area"]:
		_sure = false
	var at: Variant = _at if _fit.get("shape", "") == "plane" else null
	if not id in ["scan_variable", "scan_sketch", "scan_solid", "scan_zero", "scan_mark"]:
		_fit = {}
		_helper.visible = false
	if not id in SURFACE and id != "scan_close":
		_drop_surface()
	match id:
		"scan_surface":
			_surface(DETAIL[_detail])
		"scan_flat":
			_flat = not _flat
			_surface(DETAIL[_detail])
		"scan_detail":
			_detail = (_detail + 1) % DETAIL.size()
			_more = true
			_surface(DETAIL[_detail])
		"scan_clay":
			_sculpt()
		"scan_mesh":
			_to_mesh = true
			_surface(mini(DETAIL[_detail], FOR_MESH))
		"scan_sphere", "scan_box", "scan_grow", "scan_scale":
			tool = id
			_from = null
		"scan_area":
			if not _saved and not _sure:
				_sure = true
				ui.toast("The scan has changes. Save it, or select Open area again to lose them.", true)
			elif state.get("area", false) and int(state["step"]) == 1:   # All points of the area are visible. Go back to the full file.
				_saved = true
				_drop_copy()
				open(file, state["unit"])
			else:
				tool = id
				_from = null
		"scan_cut":
			if state.get("clip", false):
				_exec({"cmd": "clip", "on": false})
				tool = "scan_sphere"
			else:
				tool = id
		"scan_clean":
			_exec({"cmd": "mark.clean"})
		"scan_groups":
			_exec({"cmd": "mark.small_groups"})
		"scan_outliers":
			_ask("Strength of the filter: 1 (many points) to 10 (few points)", "6", func(v: float) -> void: _exec({"cmd": "mark.outliers", "n": clampf(v, 0.5, 30.0)}), "")
		"scan_table":
			_exec({"cmd": "mark.plane"})
		"scan_thin":
			_ask("Smallest distance between points", _text(float(state["spacing"]) * 2.0), func(v: float) -> void: _exec({"cmd": "downsample", "cell": v}))
		"scan_smooth":
			_ask("Radius for the smooth function" if int(state.get("selected", 0)) == 0 else "Radius for the smooth function (red points only)", _text(float(state["spacing"]) * 3.0), func(v: float) -> void: _exec({"cmd": "smooth", "radius": v}))
		"scan_delete":
			var r := _exec({"cmd": "delete"})
			if r.get("ok", false):
				ui.toast("%s points deleted. Push X to undo." % _many(r["count"]))
		"scan_keep":
			var r := _exec({"cmd": "keep"})
			if r.get("ok", false):
				ui.toast("%s points deleted. Push X to undo." % _many(r["count"]))
		"scan_invert":
			_exec({"cmd": "select.invert"})
		"scan_clear":
			_exec({"cmd": "select.clear"})
		"scan_ground":
			_exec({"cmd": "select.class", "classes": [2]})
		"scan_plane", "scan_cylinder", "scan_ball":
			if int(state.get("selected", 0)) > 0:
				_find_shape(id)
			else:   # The user points to the surface.
				tool = id
				_from = null
		"scan_sketch":
			_sketch()
		"scan_solid":
			_solid()
		"scan_level", "scan_front":
			_exec({"cmd": id.trim_prefix("scan_")}.merged({"point": at} if at != null else {}))
		"scan_zero":
			_zero()
		"scan_compare":
			if state.get("compared", false):
				live = false
				_exec({"cmd": "compare.off"})
			else:
				_compare()
		"scan_range":
			_ask("Difference with the full color", _text(float(state["range"])), func(v: float) -> void:
				if _exec({"cmd": "compare.range", "range": v}).get("ok", false):
					_range = v)
		"scan_mark":
			_next_mark()
		"scan_unit":
			var u: String = UNITS[(UNITS.find(state.get("unit", "mm")) + 1) % UNITS.size()]
			if _exec({"cmd": "unit", "unit": u}).get("ok", false):
				_fit_view()
				ui.toast("Unit of the file: %s. Size: %s%s" % [u, _size(), _stay()])
		"scan_variable":
			var v := _text(_fit["radius"] * 2.0) + (" mm" if U.inches else "")
			ui.questions._ask_new_name(ui.questions._free_variable("diameter"), v)   # A name in use belongs to the part. Thus it does not change here.
		"scan_save":
			_save_to = ProjectSettings.globalize_path(_free_name())
			_exec({"cmd": "save", "path": _save_to})
		"scan_close":
			if not _saved and not _sure:
				_sure = true
				ui.toast("The scan has changes. Save it, or select Close scan again.", true)
			else:
				_saved = true
				_drop_copy()
				_sure = false
				close()

## Makes a closed surface through all visible points.
func _surface(detail: int) -> void:
	if not _exec({"cmd": "surface", "detail": detail, "flat": _flat}).get("ok", false):
		_to_mesh = false

func _show_surface(r: Dictionary) -> void:
	var a := []
	a.resize(Mesh.ARRAY_MAX)
	a[Mesh.ARRAY_VERTEX] = r["points"]
	a[Mesh.ARRAY_NORMAL] = r["normals"]
	a[Mesh.ARRAY_COLOR] = r["colors"]
	a[Mesh.ARRAY_INDEX] = r["indices"]
	var m := ArrayMesh.new()
	m.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, a)
	_skin.mesh = m
	_skin.visible = true
	_skin_info = {"empty": r["empty"] / r["area"], "volume": r["volume"], "pieces": r["pieces"]}
	node.visible = false
	tool = "scan_surface"

## The points are visible again.
func _drop_surface() -> void:
	if _skin_info.is_empty():
		return
	_skin_info = {}
	_skin.visible = false
	_skin.mesh = null
	node.call("exec", {"cmd": "surface.clear"})
	node.visible = true
	if tool == "scan_surface":
		tool = "scan_sphere"

## Stops the scan mode and gives the triangles of the surface. The scan stays open, but it is hidden.
func _take_surface() -> PackedVector3Array:
	var f: PackedVector3Array = node.call("exec", {"cmd": "surface.faces"}).get("faces", PackedVector3Array())
	close()
	shown = false
	return f

func _sculpt() -> void:
	if ui.clay.start_from_faces(_take_surface(), _base()):
		ui.toast("The clay has the shape of the scan. The scan did not change, but it is hidden now.")

func _edit_mesh() -> void:
	if ui.mesh.start_with(_take_surface()):
		ui.toast("The mesh has the shape of the scan, with fewer triangles. The scan did not change, but it is hidden now.")

## Finds a shape. at: a point on its surface. null: use the selection, or all points.
func _find_shape(id: String, at: Variant = null) -> void:
	_fit = {}
	_helper.visible = false
	_at = at
	_exec({"cmd": "fit", "shape": SHAPES[id]}.merged({"point": at} if at != null else {}))

## Moves the center of the shape that the user found, or of the selection, to X = 0 and Y = 0. The height stays.
func _zero() -> void:
	var c: Vector3
	if _fit.get("shape", "plane") != "plane":
		c = _fit["point"]
	elif int(state.get("selected", 0)) > 0:
		c = (node.call("exec", {"cmd": "bounds", "selected": true})["box"] as AABB).get_center()
	else:
		ui.toast("Find a cylinder or a sphere first, or select points.", true)
		return
	_fit = {}
	_helper.visible = false
	if _exec({"cmd": "transform", "transform": Transform3D(Basis.IDENTITY, Vector3(-c.x, -c.y, 0.0))}).get("ok", false):
		_fit_view()
		ui.toast("The center is now at X = 0 and Y = 0." + _stay())

## Colors the points by their distance from the solids of the part.
func _compare() -> void:
	var faces := _faces()
	if faces.is_empty():
		ui.toast("Make a solid first. Then compare it with the scan.", true)
		return
	_solids = ui.part.bodies.values().map(func(b: Dictionary) -> Variant: return b["mesh"])
	_old = false
	_exec({"cmd": "compare", "faces": faces})

func _faces() -> PackedVector3Array:
	var faces := PackedVector3Array()
	for b: Dictionary in ui.part.bodies.values():
		if b.get("solid", false):
			faces.append_array((b["mesh"] as Mesh).get_faces())
	return faces

func _base() -> String:
	return file.get_file().get_basename().trim_suffix("_unsaved").trim_suffix("_clean")

## Never changes the original file: part.ply, part_clean.ply, part_clean_2.ply
func _free_name() -> String:
	var base := _base()
	var out: String = ui.files_dir.path_join(base + "_clean.ply")
	var i := 2
	while FileAccess.file_exists(out):
		out = ui.files_dir.path_join("%s_clean_%d.ply" % [base, i])
		i += 1
	return out

## The user renamed or deleted a file. An open scan stays open. If its file is not there, the scan has changes to save.
func file_moved(from: String, to: String) -> void:
	if saved == from:
		saved = to
	if file != from or not loaded():
		return
	if to == "":
		_saved = saved != ""
	else:
		file = to

## Asks for a size. The user can type an expression with variables.
func _ask(title: String, value: String, done: Callable, unit: String = "mm") -> void:
	ui.ask(title, value, func(e: String) -> void:
		var r: Dictionary = ui.cad.exec({"cmd": "eval", "expr": e})
		if r.get("ok", false) and float(r.get("value", 0.0)) > 0.0:
			done.call(float(r["value"]))
		else:
			ui.toast("The value must be more than 0.", true), unit)

func _on_finished(cmd: String, r: Dictionary) -> void:
	if cmd == "load":
		DirAccess.remove_absolute(MARK)
	if _copying and cmd == "save":
		_copying = false
		_copied = r.get("ok", false)
		_read()
		return
	var again := _auto and cmd == "compare"
	_auto = false
	_read()
	if again:   # The user does other work. A result that is too old or an error gives no message.
		_diff = r if r.get("ok", false) else {}
		return
	if not r.get("ok", false):
		_to_mesh = false
		ui.toast(str(r.get("error", "")), true)
		ui.tick(0.9, 0.12)
		_quiet = false
		if cmd == "load":   # The node keeps the points of the last scan.
			file = _before["file"] if int(state.get("points", 0)) > 0 else ""
			saved = _before["saved"] if file != "" else ""
			shown = _before["shown"] and file != ""
			if file == "" or not _before["active"]:
				close()
		return
	ui.tick(0.5, 0.05)
	match cmd:
		"load":
			_saved = true
			_drop_copy()
			live = false
			_diff = {}
			saved = "" if r.get("area", false) else file
			if _quiet:
				_quiet = false
				ui.toast("The scan of the part is visible: %s." % file.get_file())
				return
			_fit_view()
			var t := "%s points. Size: %s." % [_many(r["count"]), _size()]
			if r.get("area", false):
				t = "The area has %s points. Size: %s." % [_many(r["count"]), _size()]
				if r["step"] > 1:
					t = "The area has too many points. The app uses 1 of %d. Use Open area again for a smaller area." % r["step"]
			elif r.get("step", 1) > 1:
				t = "The file has %s points. The app uses 1 of %d. To see all points of one area, select Open area." % [_many(r["in_file"]), r["step"]]
			elif not r.get("unit_known", true):
				t += " If the size is wrong, select Change unit."
			if int(state.get("selected", 0)) > 0:
				t += " Red points: %s. The survey marks them as noise. To remove them, select Delete points." % _many(state["selected"])
			if FileAccess.file_exists(_copy_name()) and file != _copy_name():
				t += " The file %s has changes that you did not save." % _copy_name().get_file()
			ui.toast(t)
		"save":
			_saved = true
			_drop_copy()
			saved = _save_to
			ui.scan_saved()
			ui.toast("The scan is saved: %s points." % _many(r["count"]))
		"mark.clean", "mark.small_groups", "mark.outliers", "mark.plane":
			ui.toast("Red points: %s. Examine them. Then select Delete points." % _many(r["count"]) if r["count"] > 0 else "There are no such points.")
		"downsample":
			ui.toast("%s points removed." % _many(r["count"]))
		"surface":
			if not active:
				_to_mesh = false
				return
			if _to_mesh:
				_to_mesh = false
				_edit_mesh()
				return
			_show_surface(r)
			var part := float(_skin_info["empty"])
			var t := "The surface is closed."
			if _more and float(r["step"]) > bounds().get_longest_axis_size() / DETAIL[_detail] * 1.05:
				t = "The scan does not have sufficient points for this detail. The surface uses the largest possible detail."
			_more = false
			if part > 0.005:
				t += " Orange: there are no points here, %d %% of the surface. The app closed these areas with a smooth shape." % ceili(part * 100.0)
			if _skin_info["pieces"] > 1:
				t += " It has %d separate pieces." % _skin_info["pieces"]
			ui.toast(t)
		"level":
			_fit_view()
			ui.toast("The bottom of the scan is now at Z = 0." + _stay())
		"front":
			_fit_view()
			ui.toast("This surface is now the front of the scan." + _stay())
		"fit":
			_show_fit(r)
		"compare":
			_diff = r
			_range = r["range"]
			_extent = maxf(1.0, bounds().get_longest_axis_size())
			_mark = 1
			live = true
			ui.toast("Usual difference: %s. Largest: %s outside, %s inside." % [_length(r["usual"]), _length(maxf(0.0, r["outside"])), _length(maxf(0.0, -float(r["inside"])))])

func _show_fit(r: Dictionary) -> void:
	_fit = r
	var n: Vector3 = r["direction"]
	var size := maxf(10.0, bounds().get_longest_axis_size())
	var x := (Vector3.RIGHT if absf(n.x) < 0.9 else Vector3.UP).cross(n).normalized()
	var b := Basis(x, n, x.cross(n)) if r["shape"] != "sphere" else Basis.IDENTITY   # The axis of the mesh is Y.
	match r["shape"]:
		"plane":
			var m := PlaneMesh.new()
			m.size = Vector2.ONE * size * 0.6
			_helper.mesh = m
		"cylinder":
			var m := CylinderMesh.new()
			m.top_radius = r["radius"]
			m.bottom_radius = r["radius"]
			m.height = r["length"] * 1.1
			_helper.mesh = m
		"sphere":
			var m := SphereMesh.new()
			m.radius = r["radius"]
			m.height = r["radius"] * 2.0
			_helper.mesh = m
	_helper.transform = Transform3D(b, r["point"])
	_helper.visible = true

func _fit_view() -> void:
	var b := bounds()
	ui.view.fit(b.get_center(), b.get_longest_axis_size(), ui.head)

# --- Each frame ---

func update(main: Variant, free: bool, dt: float) -> void:
	if not active or node == null:
		return
	_follow(not _stroke, false)   # A variable can change the part.
	_show_marks(true)
	if state.get("busy", false):
		state["progress"] = node.call("get_state")["progress"]
		free = false
	var o: Vector3 = _slow.pose(main.aim, main.squeeze_held, main.trigger_held or main.trigger_up, free).origin
	var d: Vector3 = -main.aim.basis.z.normalized()
	if free and not _stroke and not main.muted:
		if absf(main.stick.y) > 0.3 and absf(main.stick.y) > absf(main.stick.x):
			radius = clampf(radius * exp(main.stick.y * dt * 1.6), 0.003, 0.3)
		elif absf(main.stick.x) > 0.3:
			reach = clampf(reach + main.stick.x * dt * 0.3, 0.03, 1.0)
	var tip := o + d * reach
	var at: Vector3 = node.to_local(tip)
	var mm: float = 1.0 / node.global_basis.x.length()   # Millimetres in the scan for each metre in the room
	var show_ball: bool = tool == "scan_sphere" and not state.get("busy", false) and (free or _stroke)
	node.call("set_brush", at, radius * mm if show_ball else 0.0, C_REMOVE if remove else C_ADD)
	if main.low_down and free and not _stroke and tool == "scan_sphere":
		remove = not remove
		ui.tick(0.4)
	match tool:
		"scan_sphere":
			_sphere(main, free, at, radius * mm, dt)
		"scan_box", "scan_area":
			_box(main, free, at)
		"scan_cut":
			_cut(main, free, o, d)
		"scan_grow":
			if free and main.trigger_down:
				var hit: Variant = _pick(o, d)
				if hit != null:
					_exec({"cmd": "select.grow", "point": hit})
		"scan_plane", "scan_cylinder", "scan_ball":
			if free and main.trigger_down:
				var hit: Variant = _pick(o, d)
				if hit != null:
					_find_shape(tool, hit)
		"scan_scale":
			if free and main.trigger_down:
				_distance(_pick(o, d))
	_info(tip)

func _sphere(main: Variant, free: bool, at: Vector3, r: float, dt: float) -> void:
	if not _stroke:
		if not free or not main.trigger_down:
			return
		_stroke = true
		_last = at
		_count = state["selected"]
		node.call("exec", {"cmd": "group.begin"})
	elif not free or not main.trigger_held:
		_end_stroke()
		return
	var res: Dictionary = node.call("exec", {"cmd": "select.sphere", "center": _last, "to": at, "radius": r, "mode": "remove" if remove else "add"})
	_last = at
	_tick_t -= dt
	if res.get("ok", false) and res["count"] != _count:
		_count = res["count"]
		state["selected"] = _count
		if _tick_t <= 0.0:
			ui.tick(0.2)
			_tick_t = 0.06

func _end_stroke() -> void:
	if _stroke:
		_stroke = false
		node.call("exec", {"cmd": "group.end"})
		_read()

func _box(main: Variant, free: bool, at: Vector3) -> void:
	if _from == null:
		if free and main.trigger_down:
			_from = at
			_helper.mesh = BoxMesh.new()
		return
	var box := AABB(_from, Vector3.ZERO).expand(at)
	if tool == "scan_area" and state.get("format", "") in ["LAS", "LAZ"]:   # In a survey, the height has no effect.
		var all := bounds()
		box.position.z = all.position.z
		box.size.z = all.size.z
	_helper.visible = true
	_helper.transform = Transform3D(Basis.from_scale(box.size.max(Vector3.ONE * 0.001)), box.get_center())
	if not free:
		_from = null
		_helper.visible = false
	elif not main.trigger_held:
		_from = null
		_helper.visible = false
		if tool == "scan_area":
			_load_area(box)
		elif box.size.x * box.size.y * box.size.z > 0.0:
			_exec({"cmd": "select.box", "transform": Transform3D(Basis.IDENTITY, box.get_center()), "size": box.size, "mode": "replace"})
			tool = "scan_sphere"

## Reads the file again, but only the points in the box.
func _load_area(box: AABB) -> void:
	if box.size.x <= 0.0 or box.size.y <= 0.0:
		return
	var was := {"file": file, "saved": saved, "active": active, "shown": shown}
	if _load({"cmd": "load.area", "path": file, "box": box, "max_points": most}):
		_before = was
		_sure = false
		shown = false
		tool = "scan_sphere"

## The plane follows the hand. It hides the points between the plane and the user.
func _cut(main: Variant, free: bool, o: Vector3, d: Vector3) -> void:
	if state.get("busy", false) or not free:   # While the hand is on a panel, the plane stays.
		return
	var inv := node.global_transform.affine_inverse()
	node.call("exec", {"cmd": "clip", "on": true, "point": inv * (o + d * reach), "normal": _straight(inv.basis * -d, CUT_STRAIGHT)})
	if main.trigger_down:
		tool = "scan_sphere"
		_read()
		ui.tick(0.5)
		ui.toast("The tools do not change hidden points. Select Cut plane to show them again.")

func _pick(o: Vector3, d: Vector3) -> Variant:
	var inv := node.global_transform.affine_inverse()
	var r: Dictionary = node.call("exec", {"cmd": "pick", "from": inv * o, "direction": (inv.basis * d).normalized(), "angle": 0.02})
	if not r.get("ok", false):
		ui.toast("Point to the scan.", true)
		return null
	ui.tick(0.4)
	return r["point"]

func _distance(p: Variant) -> void:
	if p == null:
		return
	if _from == null:
		_from = p
		return
	var a: Vector3 = _from
	var l := a.distance_to(p)
	_from = null
	if l <= 0.0:
		return
	_ask("True distance between the two points", _text(l), func(v: float) -> void:
		var k := v / l
		if _exec({"cmd": "transform", "transform": Transform3D(Basis.from_scale(Vector3.ONE * k), Vector3.ZERO)}).get("ok", false):
			_fit_view()
			tool = "scan_sphere"
			ui.toast("New size: %s.%s" % [_size(), _stay()]))

func _info(tip: Vector3) -> void:
	var t := ""
	if _stroke:
		t = _many(_count)
	elif tool == "scan_sphere" and remove:
		t = "Remove"
	elif tool == "scan_scale" and _from != null:
		t = "Second point"
	ui.show_info(tip if t != "" else null, t, "")

## The function that opens the number pad for the number that the user can change now. It is not valid if there is no number.
func number_field() -> Callable:
	return next if tool == "scan_sphere" and not state.get("busy", false) else Callable()

## Push of the thumbstick: type the size of the sphere, or find a shape in all points.
func next() -> void:
	if SHAPES.has(tool) and not state.get("busy", false):
		_find_shape(tool)
	if tool == "scan_sphere" and not state.get("busy", false):
		var mm: float = 1.0 / node.global_basis.x.length()
		_ask("Radius of the sphere", _text(radius * mm), func(v: float) -> void:
			radius = clampf(v * node.global_basis.x.length(), 0.003, 0.3))

## B while the trigger operates. Gives false if there is no stroke and no box.
func stop_pull() -> bool:
	return active and (_stroke or (tool in ["scan_box", "scan_area"] and _from != null)) and back()

## Gives true if it stopped something. If not, the wheel opens.
func back() -> bool:
	if state.get("busy", false):
		node.call("exec", {"cmd": "cancel"})
		return true
	if _stroke:
		_end_stroke()
		return true
	if not _skin_info.is_empty():
		_drop_surface()
		return true
	if _helper != null and _helper.visible:
		_fit = {}
		_from = null
		_helper.visible = false
		return true
	if _from != null:
		_from = null
		return true
	if tool != "scan_sphere":
		if tool == "scan_cut":
			_exec({"cmd": "clip", "on": false})
		tool = "scan_sphere"
		return true
	return false

func prompt() -> String:
	if state.get("busy", false):
		return "%s: %d %%. Push B to stop." % [BUSY.get(state["command"], "Wait"), int(float(state["progress"]) * 100.0)]
	if not _skin_info.is_empty():
		return "Surface. Detail: %s. Volume: %s. Select Sculpt surface or Edit as mesh. B: back to the points." % [DETAIL_NAMES[_detail].to_lower(), _volume(_skin_info["volume"])]
	if not _fit.is_empty():
		var e := "Usual error %s." % _length(_fit["rms"])
		match _fit["shape"]:
			"plane":
				var n: Vector3 = _fit["direction"]
				return "Plane. Angle to horizontal: %s\u00b0. %s" % [_text(rad_to_deg(acos(clampf(absf(n.z), 0.0, 1.0)))), e]
			"cylinder":
				return "Cylinder. Diameter %s, length %s. %s" % [_length(_fit["radius"] * 2.0), _length(_fit["length"]), e]
			_:
				return "Sphere. Diameter %s. %s" % [_length(_fit["radius"] * 2.0), e]
	match tool:
		"scan_plane", "scan_cylinder", "scan_ball":
			return "Point to the surface of the %s. Pull the trigger. To use all points, push the thumbstick in." % {"scan_plane": "plane", "scan_cylinder": "cylinder or the hole", "scan_ball": "sphere"}[tool]
		"scan_box":
			return "Hold the trigger at one corner. Move to the opposite corner. Release."
		"scan_area":
			return "Hold the trigger at one corner of the area. Move to the opposite corner. Release."
		"scan_cut":
			return "Move the plane with your hand. Pull the trigger to keep it."
		"scan_grow":
			return "Point to a group of points. Pull the trigger."
		"scan_scale":
			return "Select the first point of a known distance." if _from == null else "Select the second point."
	var n: int = state.get("selected", 0)
	if n > 0:
		return "%s of %s points selected. A: %s." % [_many(n), _many(state["alive"]), "add" if remove else "remove"]
	if state.get("compared", false):
		var k := _length(state["range"])
		return "Green: on the part. Pink: %s outside. Blue: %s inside. Largest: %s and %s." % [k, k, _length(maxf(0.0, _diff.get("outside", 0.0))), _length(maxf(0.0, -float(_diff.get("inside", 0.0))))]
	return "Hold the trigger and move the sphere through bad points. Or select Clean."

func suggestions() -> Array[String]:
	var out: Array[String] = []
	if state.get("busy", false) or state.is_empty():
		return out
	if not _skin_info.is_empty():
		out.append_array(["scan_clay", "scan_mesh", "scan_flat", "scan_detail"])
	elif not _fit.is_empty():
		out.append_array(["scan_solid", "scan_sketch", "scan_variable", "scan_zero"] if _fit["shape"] != "plane" else ["scan_sketch", "scan_level", "scan_front"])
	elif state.get("selected", 0) > 0:
		out.append_array(["scan_delete", "scan_keep", "scan_invert", "scan_clear", "scan_plane", "scan_cylinder", "scan_zero"])
	else:
		if state.get("compared", false):
			out.append_array(["scan_mark", "scan_range", "scan_compare"])
		if state.get("clip", false):
			out.append("scan_sketch")
		out.append("scan_area")
		out.append_array(["scan_clean", "scan_table", "scan_surface", "scan_cut", "scan_level", "scan_save", "scan_close"])
	return out.filter(func(t: String) -> bool: return can(t))

## A sketch on the scan has a fixed position.
func _stay() -> String:
	return " The sketches do not move with the scan." if shown else ""

func _size() -> String:
	var s := bounds().size
	if U.inches:
		return "%s x %s x %s" % [_length(s.x), _length(s.y), _length(s.z)]
	var k := 0.001 if s[s.max_axis_index()] > 5000.0 else 1.0
	return "%s x %s x %s %s" % [_text(s.x * k), _text(s.y * k), _text(s.z * k), "m" if k < 1.0 else "mm"]

static func _volume(v: float) -> String:
	return _text(v / pow(U.INCH, 3.0)) + " in\u00b3" if U.inches else _text(v / 1000.0) + " cm\u00b3"

## Three important digits are sufficient for a scan.
static func _length(v: float) -> String:
	return _text(v / U.INCH) + " in" if U.inches else _text(v) + " mm"

static func _text(v: float) -> String:
	return String.num(v, 0 if absf(v) >= 1000.0 else 1 if absf(v) >= 100.0 else 2 if absf(v) >= 1.0 else 4)

static func _many(n: int) -> String:
	return "%.1f million" % (n / 1000000.0) if n >= 1000000 else str(n) if n < 10000 else "%d %03d" % [n / 1000, n % 1000]
