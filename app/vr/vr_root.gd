# SPDX-License-Identifier: LGPL-2.1-or-later
# The VR interface. The start scene adds this scene and calls setup(cad, voice).
# This file reads the controllers, sends the input to the correct part and shows the panels.
extends Node3D

const U := preload("util.gd")
const Actions := preload("actions.gd")
const Hand := preload("hand.gd")
const ViewControl := preload("view_control.gd")
const SketchView := preload("sketch_view.gd")
const SketchEditor := preload("sketch_editor.gd")
const PartEditor := preload("part_editor.gd")
const Wheel := preload("wheel.gd")
const Posture := preload("posture.gd")
const Keypad := preload("keypad.gd")
const Table := preload("table.gd")
const HandPanel := preload("hand_panel.gd")
const Advice := preload("advice.gd")
const MyTools := preload("my_tools.gd")
const Section := preload("section.gd")
const Magnifier := preload("magnifier.gd")
const Picture := preload("picture.gd")
const SketchPicture := preload("sketch_picture.gd")
const Transfer := preload("transfer.gd")
const ViewCube := preload("view_cube.gd")
const Room := preload("room.gd")
const Lesson := preload("lesson.gd")
const Lessons := preload("lessons.gd")
const HelpPanel := preload("help_panel.gd")
const HandLabels := preload("hand_labels.gd")
const Supports := preload("supports.gd")
const Weight := preload("weight.gd")
const FitCheck := preload("fit_check.gd")
const PlateEditor := preload("plate_editor.gd")
const JointEditor := preload("joint_editor.gd")
const ThinWalls := preload("thin_walls.gd")
const FrameTimes := preload("frame_times.gd")
const Shaders := preload("shaders.gd")
const ScanEditor := preload("res://cloud/scan_editor.gd")
const SculptEditor := preload("res://sculpt/sculpt_editor.gd")
const MeshEditor := preload("res://mesh/mesh_editor.gd")
const FillTool := preload("fill_tool.gd")
const VoiceFields := preload("voice_fields.gd")

## Sizes and options of a feature that the user can change in the history.
const SIZES := {"size": "Size of one shape", "depth": "Depth. Minus: raised", "border": "Border", "lip": "Height of the edge", "lip_width": "Width of the edge", "lip_gap": "Gap on each side", "snap": "Size of the snap", "pin_size": "Diameter", "pin_depth": "Depth of the pins", "pin_gap": "Gap on each side", "pin_angle": "Angle of the pins", "length": "Length", "length2": "Second length", "taper": "Angle of the sides", "gap": "Distance before the face", "gap2": "Distance before the second face", "clearance": "Gap", "width": "Width", "diameter": "Diameter", "head_diameter": "Head diameter", "head_depth": "Head depth", "angle": "Angle", "angle2": "Second angle",
	"insert_diameter": "Diameter for the insert", "nut_width": "Width of the nut", "nut_depth": "Depth of the nut", "nut_gap": "Gap around the nut", "nut_angle": "Angle of the nut",
	"nut_offset": "Distance of the nut", "nut_slot": "Slot for the nut",
	"radius": "Radius", "radius2": "Second radius", "height": "Height", "thickness": "Wall thickness", "thin": "Thickness of the wall", "count": "Number of copies",
	"step": "Distance between copies", "bend": "Radius of the corners", "wall": "Wall", "x": "Size X", "y": "Size Y", "z": "Size Z", "offset": "Distance from the plane", "pitch": "Pitch", "turns": "Number of turns",
	"distance": "Movement of the faces", "module": "Module", "teeth": "Number of teeth", "pressure": "Pressure angle", "backlash": "Gap between the teeth", "bore": "Diameter of the middle hole", "rim": "Width of the ring", "scale": "Scale", "factor": "Scale factor", "dx": "Move X", "dy": "Move Y", "dz": "Move Z", "rx": "Turn about X", "ry": "Turn about Y", "rz": "Turn about Z", "twist": "Twist", "scale_end": "Scale at the end"}
## The name is different for these features.
const SIZES_OF := {"bolt": {"diameter": "Diameter of the thread", "length": "Length without the head", "width": "Width of the head", "height": "Height of the head", "clearance": "Gap of this thread"},
	"nut": {"diameter": "Diameter of the thread", "width": "Width of the nut", "height": "Height of the nut", "clearance": "Gap of this thread"}, "thread": {"clearance": "Gap of this thread"}, "boolean": {"clearance": "Gap around the second solid"}, "chamfer": {"radius": "Size", "radius2": "Second size", "angle": "Angle from the first face"}, "gear": {"height": "Thickness", "angle": "Turn of the teeth"}, "fill": {"wall": "Wall between the shapes", "length": "Length of one slot", "angle": "Turn of the pattern"}, "scale": {"x": "Scale factor X", "y": "Scale factor Y", "z": "Scale factor Z"}, "split": {"distance": "Distance from the plane"}, "lid": {"distance": "Height of the cut, from the face", "thickness": "Thickness"}, "place": {"distance": "Distance", "x": "Move along X", "y": "Move along Y"}}
## Sizes that a feature can also have, with the value that the number pad starts with.
const MORE := {"length": "20", "bend": "5", "wall": "1", "pin_angle": "0", "taper": "3", "pressure": "20", "backlash": "0.1", "bore": "5", "rim": "3", "length2": "10", "gap": "0.2", "gap2": "0.2", "angle2": "90", "insert_diameter": "4", "nut_width": "5.5", "nut_depth": "2.4", "nut_gap": "0.2", "nut_angle": "30", "nut_offset": "2", "nut_slot": "10",
	"clearance": "0.2", "distance": "0", "angle": "90", "x": "0", "y": "0", "twist": "90", "scale_end": "0.5"}
const FIXED := {"center": "Its centre", "origin": "The origin", "corner": "A corner"}   # The point that "Scale" does not move
const NUTS := {"": "None", "end": "At the end", "start": "At the start"}
const WHICH := ["All solids", "Selected solid", "One file for each"]
const FITS := {"fine": "Fine clearance", "normal": "Normal clearance", "coarse": "Coarse clearance", "thread": "For a thread", "insert": "For a heat-set insert"}
const OPTIONS := {"partial": "Parts of shapes at the border", "smooth": "Smooth", "closed": "Closed ring", "internal": "Teeth on the inside", "reversed": "Opposite direction", "symmetric": "Two sides", "through": "Through all", "through2": "Second direction through all", "countersink": "Countersink", "keep_direction": "Copies do not turn", "left": "Left-hand", "flip": "Change the two faces"}
const OPTIONS_OF := {"pad": ["reversed", "symmetric"], "pocket": ["reversed", "symmetric", "through", "through2"], "hole": ["through", "countersink"], "revolve": ["reversed"], "groove": ["reversed"], "path_pattern": ["reversed", "keep_direction"],
	"chamfer": ["flip"], "rib": ["reversed"], "helix": ["left", "reversed"], "thread": ["left", "reversed"], "gear": ["internal"], "bolt": ["left"], "nut": ["left"], "loft": ["smooth", "closed"], "pipe": ["smooth"], "fill": ["through", "partial", "reversed"]}

const WHEEL_TIME := 0.2     # Hold B for this time to open the wheel.
const MARK := Color("6b4a10")   # Buttons of the marker in the history.
## The files that the app makes, and their use.
const EXPORTS := {"step": "Exact solids, for other CAD programs", "stl": "Triangles, for a 3D printer", "3mf": "Triangles with a unit, for a 3D printer", "iges": "Exact solids, for old CAD programs",
	"brep": "Exact solids, for FreeCAD", "obj": "Triangles, for 3D programs", "ply": "Triangles, for scan programs", "glb": "Triangles, for viewers and web pages", "dxf": "Lines of one sketch, for a laser cutter"}
const EXACT := ["step", "iges", "brep"]   # These files cannot contain a sculpture.
const FILE_TYPES := ["vrcad", "step", "stl", "3mf", "iges", "brep", "obj", "ply", "glb", "dxf", "svg"]
const IMPORTS := ["step", "stp", "iges", "igs", "brep", "brp", "3mf", "stl", "obj", "ply", "dxf", "svg", "jpg", "jpeg", "png", "webp"]
const DRAWINGS := ["dxf", "svg"]   # These files go into a sketch.
const MESHES := ["stl", "obj", "ply"]   # These files have no unit.
## These commands do not change the part.
const NO_CHANGE := ["eval", "group.begin", "group.end", "group.cancel", "save", "load", "new", "export", "edge_info", "face_info", "measure", "measure_between",
	"feature.handle", "feature.show_before", "sketch.open", "sketch.close", "sketch.snap", "sketch.guide", "mesh.read"]
## These commands also operate in each added mode, for example the scan mode.
const IN_MODES := ["lock_view", "fit_view", "true_size", "real_room", "in_front", "files", "variables", "help", "lessons"]
const SETTINGS := "user://vr_interface.cfg"

## Folder for the parts. The start scene can change it.
var files_dir := "user://parts"
var _clay_file := ""        # The triangles of the clay that become a solid.
const SLOW := 1.5          # Seconds. After this time, the hand panel tells the user that the app calculates.
var importing := 0          # The import feature that the core calculates now.
var _import_type := ""
var _fit_next := false      # Show the full part after the next calculation.
var _exported := {}         # Files that this session made. The app can replace them without a question.
## The start scene keeps the name of the part for the next start.
signal part_saved
signal save_needed   # The next step can stop the app. The start scene saves the part immediately.
## The tests set this to true and write the hands and the head directly.
var simulated := false

var cad: Node
var voice: Node
var state := {}
var model: Node3D
var view := ViewControl.new()
var posture := Posture.new()   # The user sits, stands or lies down.
var left := Hand.new()
var right := Hand.new()
var main: Hand = right     # The hand that draws.
var off: Hand = left       # The hand that holds the model.
var sketch := SketchEditor.new()
var part := PartEditor.new()
var section := Section.new()
var supports := Supports.new()
var weight := Weight.new()
var fits := FitCheck.new()
var joint := JointEditor.new()   # Hinges and slides. It is an added mode.
var plate := PlateEditor.new()   # The print plate. It is an added mode.
var thin := ThinWalls.new()
var magnifier := Magnifier.new()
var wheel := Wheel.new()
var keypad := Keypad.new()
var table := Table.new()
var help := HelpPanel.new()
var lesson := Lesson.new()
var lessons_done: Array = []
var last_gap := "0"          # The gap of the last "Subtract"
var room := Room.new()
var hand_panel := HandPanel.new()
var hand_labels := HandLabels.new()
var frame_times := FrameTimes.new()
var scan := ScanEditor.new()     # The scan mode. It is active while a point cloud is open.
var mesh := MeshEditor.new()     # The mesh mode: points, edges and faces
var clay := SculptEditor.new()   # The sculpt mode, and the sculptures of the part.
var cube := ViewCube.new()
var active := 0            # Sketch that is open, or 0.
var head := Transform3D(Basis.IDENTITY, Vector3(0, 1.5, 0))

var _nodes := {}
var _cam: XRCamera3D
var _ray: MeshInstance3D
var _dot: MeshInstance3D
var _prompt: Label3D
var _info: Label3D
var _toast := ""
var _toast_bad := false
var _toast_t := 0.0
var _b_time := -1.0
var _b_pos := Vector3.ZERO
var _capture := false      # A panel took this trigger pull.
var _table_kind := ""
var _file := ""            # Name of the current part, or "".
var _sure := true          # False: the part is possibly not the part with this name.
## Each "Open" and "New part": {before, after: signatures of the part, name, dirty: before the step, to, to_dirty: after the step}.
## Undo and Redo of such a step change the name of the part.
var _switches: Array[Dictionary] = []
var _lost_switch := false  # The list was too long, so the oldest step is not in it.
var _which := 0           # The solids of an export: see WHICH.
var _dirty := false        # The part has changes that are not in its file.
var _picture := Picture.new()
var pictures := SketchPicture.new()   # On the planes of the sketches
var transfer := Transfer.new()   # Files from and to the folder Download
var _pictures := {}        # Path -> [time of the file, texture]
var _shown_file := ""      # File in the table of one file.
var _message := {}         # Text and buttons of the message panel.
var _listening := false    # The microphone is on.
var _talk := false         # The user holds the voice trigger.
var _field := Callable()   # Opens the number pad for the number that the user pointed to at the start of the words.
var _level := 0.0
var _bar: MeshInstance3D
var _placed := false
var _here := false         # The headset gave the position of the head, and the room is around the user.
var _warm: Node3D          # Refer to Shaders.warm()
var _warm_n := 3           # Frames with these materials
var _shown := 0            # Feature in the table of sizes.
var _kill := 0             # Feature of the last Delete button.
var _depth := 0            # Number of open groups.
var modes: Array = [mesh, clay, scan]  # The added modes. docs/INTERFACE.md has the functions that a mode needs. add_mode() adds one.
var mine := MyTools.new()
var _mode_before: Variant = null   # The added mode of the last frame
var _with_unit := RegEx.create_from_string("[0-9.] *(mm|cm|m|in)\\b")   # A variable with a unit is a length.
var _live := {}            # The number pad shows its value in the model before OK.
var _last := {"part": "", "sketch": ""}   # Last tool, for "again".

func setup(cad_node: Node, voice_node: Node = null) -> void:
	cad = cad_node
	voice = voice_node
	_build()
	cad.connect("state_changed", _on_state)
	cad.connect("model_changed", _on_model)
	if voice != null:
		voice.connect("result", _on_voice)
		voice.connect("partial", func(t: String) -> void: toast("\"%s\"" % t))
		voice.connect("failed", func(t: String) -> void: toast(t, true))
		if voice.has_signal("listening_changed"):
			voice.connect("listening_changed", _on_listening)
		if voice.has_signal("level"):
			voice.connect("level", func(v: float) -> void: _level = v)
		if "auto_stop" in voice:   # The user holds the trigger, so a pause must not stop the microphone.
			voice.auto_stop = false
		if voice.has_method("set_commands"):
			voice.set_commands(Actions.phrases(false))
	_on_state(cad.get_state())
	part.load_bodies(state.get("bodies", []))
	var c := ConfigFile.new()
	var first := c.load(SETTINGS) != OK
	U.inches = bool(c.get_value("units", "inches", false))
	help.inches = U.inches
	if not simulated:
		mine.read(c, func(mode: String, id: String) -> bool: return id in Actions.leaves(_wheel_of(mode)))
		hand_labels.on = c.get_value("hand", "labels", true)
		frame_times.on = c.get_value("hand", "frame_times", false)
		plate.read(c)
		help.times = frame_times.on
		lessons_done = c.get_value("lessons", "done", [])
		last_gap = str(c.get_value("values", "gap", "0"))
		if c.get_value("hand", "left", false):   # The last one, because it saves all settings.
			_swap()
		if first:
			_open_help.call_deferred()

func _build() -> void:
	model = Node3D.new()
	model.name = "ModelRoot"
	add_child(model)
	view.root = model
	view.apply()
	sketch.ui = self
	part.ui = self
	part.setup()
	section.ui = self
	section.setup()
	supports.ui = self
	supports.setup()
	weight.ui = self
	weight.setup()
	fits.ui = self
	fits.setup()
	plate.ui = self
	plate.setup()
	add_mode(plate)
	joint.ui = self
	joint.setup()
	add_mode(joint)
	thin.ui = self
	thin.setup()
	magnifier.ui = self
	magnifier.setup()
	_cam = $XROrigin3D/XRCamera3D
	var xr := XRServer.find_interface("OpenXR")
	if xr != null and xr.has_signal("pose_recentered"):   # The user held the Meta button.
		xr.connect("pose_recentered", posture.reset)
	for s: String in ["left", "right"]:
		_nodes[s] = [get_node("XROrigin3D/%sAim" % s.capitalize()), get_node("XROrigin3D/%sGrip" % s.capitalize())]
		_nodes[s][1].add_child(_controller_mesh())
	add_child(wheel)
	wheel.build()
	wheel.enabled = can
	wheel.chosen.connect(action)
	wheel.favorite.connect(_favorite)
	wheel.need = need
	for p: Node3D in [keypad, table, help, hand_panel, lesson]:
		add_child(p)
	keypad.setup(Vector2(640, 600))
	keypad.set_priority(70)
	keypad.check = _check
	keypad.wants_variable.connect(_variable_for_pad)
	add_child(cube)
	cube.chosen.connect(show_side)
	table.pressed.connect(_on_table)
	table.picture = _picture_of
	pictures.ui = self
	add_child(_picture)
	hand_panel.pressed.connect(_on_hand_panel)
	hand_panel.set_priority(40)
	help.pressed.connect(_on_help)
	lesson.ui = self
	room.ui = self
	lesson.pressed.connect(func(id: String) -> void:
		if id == "lessons":
			action(id)
		else:
			lesson.stop(id == "back"))
	_ray = _line_node(Color(1, 1, 1, 0.55))
	_dot = MeshInstance3D.new()
	var b := SphereMesh.new()
	b.radius = 0.004
	b.height = 0.008
	b.radial_segments = 12
	b.rings = 6
	_dot.mesh = b
	_dot.material_override = U.flat_material(true, 90)
	add_child(_dot)
	_prompt = _label(48, 0.00055)
	_info = _label(44, 0.0004)
	hand_labels.ui = self
	scan.ui = self
	clay.ui = self
	mesh.ui = self
	hand_labels.setup()
	frame_times.ui = self
	frame_times.setup()
	_warm = Shaders.warm()
	_warm.position = Vector3(0, 0, -0.5)
	_cam.add_child(_warm)
	_bar = MeshInstance3D.new()
	var q := QuadMesh.new()
	q.size = Vector2(1, 0.008)
	_bar.mesh = q
	_bar.material_override = U.flat_material(true, 30)
	(_bar.material_override as StandardMaterial3D).albedo_color = U.C_FULL
	_bar.visible = false
	add_child(_bar)
	_info.vertical_alignment = VERTICAL_ALIGNMENT_BOTTOM

func _label(fs: int, px: float) -> Label3D:
	var l := Label3D.new()
	l.font_size = fs
	l.pixel_size = px
	l.outline_size = 16
	l.no_depth_test = true
	l.render_priority = 30
	l.outline_render_priority = 29
	l.modulate = U.C_TEXT
	add_child(l)
	return l

func _line_node(c: Color) -> MeshInstance3D:
	var n := MeshInstance3D.new()
	var m := BoxMesh.new()
	m.size = Vector3(0.0016, 0.0016, 1.0)
	n.mesh = m
	n.material_override = U.flat_material(true, 80)
	(n.material_override as StandardMaterial3D).albedo_color = c
	add_child(n)
	return n

func _controller_mesh() -> Node3D:
	var n := MeshInstance3D.new()
	var m := CapsuleMesh.new()
	m.radius = 0.016
	m.height = 0.11
	m.radial_segments = 16
	m.rings = 4
	n.mesh = m
	n.rotation_degrees = Vector3(90, 0, 0)
	var k := StandardMaterial3D.new()
	k.albedo_color = Color("2a323d")
	n.material_override = k
	return n

# --- Interface for the editors ---

func eye() -> Vector3:
	return head.origin

func exec(cmd: Dictionary, quiet: bool = false) -> Dictionary:
	var c: String = cmd["cmd"]
	# A group can contain a group. The core must see only the outer group.
	if c == "group.begin":
		_depth += 1
		if _depth > 1:
			return {"ok": true}
	elif c in ["group.end", "group.cancel"]:
		_depth = maxi(0, _depth - 1)
		if _depth > 0:
			sync()
			return {"ok": true}
	var r: Dictionary = cad.exec(cmd)
	if r.get("ok", false) and c in ["load", "new"]:   # The import belongs to the part before.
		importing = 0
	if r.get("ok", false) and not c in NO_CHANGE and not _dirty:
		_dirty = true
		if table.visible and _table_kind == "files":
			_show_table("files", false)
	if not cmd.has("live") and c != "eval" and c != "group.begin" and (_depth == 0 or c in ["group.end", "group.cancel"]):
		sync()
	if not r.get("ok", false) and not quiet:
		toast(str(r.get("error", "The command did not work.")), true)
		tick(0.9, 0.12)
	return r

## Gets the document now. The core sends its signal later, one time for each frame.
func sync() -> void:
	_on_state(cad.get_state())

func toast(t: String, bad: bool = false) -> void:
	_toast = Advice.of(t) if bad else t
	_toast_bad = bad
	_toast_t = clampf(_toast.length() * 0.06, 4.0, 9.0) if bad else 2.0   # The user must have the time to read it.

func tick(power: float, time: float = 0.02) -> void:
	if not simulated:
		(_nodes["right" if main == right else "left"][0] as XRController3D).trigger_haptic_pulse("haptic", 0.0, power, time, 0.0)

func ask(title: String, value: String, done: Callable, unit: String = "mm", cancel: Callable = Callable(), name_: bool = false) -> void:
	if not _live.is_empty():   # A different pad replaces the preview.
		_live_cancel()
	keypad.variables = _names()
	keypad.open(title, value, done, cancel, unit, name_)
	_place_panel(keypad, 0.5, 0.05, -0.14)

## Opens the letter pad for a text with all characters.
func ask_text(title: String, value: String, done: Callable, cancel: Callable = Callable()) -> void:
	ask(title, value, done, "", cancel, true)
	keypad.free = true
	keypad.shift = value == ""
	keypad.refresh_keys()

## Opens the number pad for a value that the model shows before OK. make gives the command for a value.
## The full change is one undo step. Cancel brings the old value back.
func ask_live(title: String, value: String, make: Callable, unit: String = "mm") -> void:
	if keypad.visible:
		keypad.cancel()
	ask(title, value, func(e: String) -> void:
		if exec(make.call(e)).get("ok", false):
			_live = {}
			exec({"cmd": "group.end"}, true)
		else:
			_live_cancel(), unit, _live_cancel)
	exec({"cmd": "group.begin"}, true)   # The core makes the name from the last value.
	_live = {"dirty": _dirty, "make": make, "sent": value, "seen": keypad.text, "t": 0.0, "count": unit == ""}

func _live_cancel() -> void:
	var was: bool = _live.get("dirty", true)
	_live = {}
	exec({"cmd": "group.cancel"}, true)   # The Redo steps come back too.
	_dirty = was

## The thumbstick changes the value in steps. When the value stops, the model shows it.
func _live_update(dt: float, steps: bool) -> void:
	if _live.is_empty():
		return
	if not keypad.visible:
		_live_cancel()
		return
	var text: String = keypad.text.strip_edges()
	if steps and main.step.y != 0 and text.is_valid_float():
		var v := float(text)
		var s := 1.0 if _live["count"] else maxf(0.01, pow(10.0, floorf(log(maxf(absf(v), 0.011)) / log(10.0) + 1e-9) - 1.0))
		keypad.enter(U.num(v + main.step.y * s), true)
		tick(0.2)
		text = keypad.text
	if text != _live["seen"]:
		_live["seen"] = text
		_live["t"] = 0.0
		return
	_live["t"] += dt
	var e: String = keypad.value()
	if _live["t"] < 0.3 or e == _live["sent"] or text == "" or not _check(e, false).get("ok", false):
		return
	_live["sent"] = e
	var c: Dictionary = _live["make"].call(e)
	c["live"] = true
	exec(c, true)

## The user makes a variable while the number pad is open. Then the same pad opens again.
func _variable_for_pad(name_: String) -> void:
	var pad := keypad.keep()
	var live := _live
	if not live.is_empty():   # The new variable is a separate undo step. The preview starts again after it.
		_live_cancel()
	var again := func() -> void:
		if not live.is_empty():
			exec({"cmd": "group.begin"}, true)
			_live = live
			_live.merge({"sent": "", "seen": "", "dirty": _dirty}, true)
		keypad.variables = _names()
		keypad.open_again(pad)
	if name_ != "":
		ask("Value of %s" % name_, U.start_value("10", pad["unit"]), func(e: String) -> void:
			exec({"cmd": "var.set", "name": name_, "expr": e})
			again.call(), pad["unit"], again)
		return
	_ask_new_name(_free_variable("size"), keypad.value(), again, func(n: String) -> void:
		pad["text"] = n
		again.call())

## Opens the number pad at the side of the work area. The user can ignore it: the next pull of the trigger closes it.
func offer(title: String, value: String, done: Callable, unit: String = "mm", confirm: bool = false) -> void:
	ask(title, value, done, unit)
	keypad.optional = true
	keypad.confirm = confirm
	if not confirm:
		_place_panel(keypad, 0.45, 0.35, -0.16)

## Shows a text near the pointer. at is a point in the world, or null.
func show_info(at: Variant, info: String, snap: String) -> void:
	_info.visible = at != null and (info != "" or snap != "")
	if not _info.visible:
		return
	_info.text = info if snap == "" else (snap if info == "" else snap + "\n" + info)
	_info.modulate = U.C_SNAP.lightened(0.4) if snap != "" else U.C_TEXT
	var d := eye().distance_to(at)
	var b := U.facing(at, eye())
	# The text is above the point and on the side away from the hand, so the point and the ray stay visible.
	var side := -1.0 if main == right else 1.0
	_info.horizontal_alignment = HORIZONTAL_ALIGNMENT_RIGHT if main == right else HORIZONTAL_ALIGNMENT_LEFT
	_info.global_transform = Transform3D(b.scaled(Vector3.ONE * d / 0.6), (at as Vector3) + (b.y * 0.022 + b.x * 0.016 * side) * d / 0.6)

## Adds a mode, for example a tool set for a different type of data. docs/INTERFACE.md has the rule.
func add_mode(m: Object) -> void:
	modes.append(m)
	Actions.more.append(m.LIST)
	mine.start(m.NAME, Actions.leaves(m.WHEEL).slice(0, MyTools.MOST - 1) + [m.END], m.END)

## The added mode that is open, or null.
func added_mode() -> Object:
	for m: Object in modes:
		if m.active:
			return m
	return null

## The object that gets the tools now: an added mode, the sketch or the part.
func editor() -> Object:
	var m := added_mode()
	return m if m != null else sketch if active != 0 else part

## The mode that shows its own data: the open added mode, or a mode that only shows a result (`viewing`). Or null.
func _mode() -> Object:
	for m: Object in modes:
		if m.active or m.get("viewing") == true:
			return m
	return null

## The commands of the app that operate in the open added mode
func _also() -> Array:
	var more: Variant = added_mode().get("ALSO")
	return IN_MODES if more == null else IN_MODES + more

func mode_name() -> String:
	var m := added_mode()
	return m.NAME if m != null else "sketch" if active != 0 else "part"

func _wheel_of(mode: String) -> Array:
	for m: Object in modes:
		if m.NAME == mode:
			return m.WHEEL
	return Actions.WHEEL_SKETCH if mode == "sketch" else Actions.WHEEL_PART if mode == "part" else []

func can(id: String) -> bool:
	return scan.can(id) if id == "scan_mark" else editor().can(id)

func _on_hand_panel(id: String) -> void:
	if id in mine.tools(mode_name()) and not can(id):
		toast(need(id), true)
	else:
		action(id)

## The reason why a tool is dim.
func need(id: String) -> String:
	if added_mode() != null and added_mode().has_method("need"):
		return added_mode().need(id)
	return Actions.Hints.need(id, part.bodies.size(), part.sketches.size())

## Adds a tool to the favorites on the hand panel, or removes it.
func _favorite(id: String) -> void:
	var m := mode_name()
	if not id in Actions.leaves(_wheel_of(m)):
		return
	tick(0.5)
	if not mine.toggle(m, id):
		toast("%d favorites are the maximum. Remove one first: point to it and push the thumbstick in." % MyTools.MOST, true)
		return
	wheel.favorites = mine._of(m)["favorites"]
	toast("%s is a favorite on the hand panel." % Actions.label(id) if mine.is_favorite(m, id) else "%s is not a favorite now." % Actions.label(id))
	_save_settings()

func action(id: String) -> void:
	tick(0.5)
	sketch.drop()   # A command during a pull is a different undo step.
	if not _toast_bad:   # The user must see the text of the new tool.
		_toast_t = 0.0
	# A new command stops the number pad, because its value is for the last command.
	if keypad.visible and not id in ["lock_view", "auto_snap", "solid_snap", "fit_view", "magnifier", "true_size", "real_room", "in_front"] and not ViewCube.SIDES.has(id):
		keypad.cancel()
	if clay.viewing and not id in IN_MODES and not ViewCube.SIDES.has(id):
		clay.stop_view()
	var mode := mode_name()
	if can(id) and id in Actions.leaves(_wheel_of(mode)):
		if mine.used(mode, id):   # The row stays the same after the next start of the app.
			_save_settings()
	if added_mode() != null and not id in _also() and not ViewCube.SIDES.has(id):
		_mode_action(added_mode(), id)
		return
	match id:
		"undo", "redo":
			mesh.stop()
			var was := _signature()
			if exec({"cmd": id}).get("ok", false):
				# After Undo, the removed step is the next Redo step. After Redo, it is the next Undo step.
				var what := str(cad.get_state().get("redo_name" if id == "undo" else "undo_name", ""))
				toast("%s: %s" % [Actions.label(id), what if what != "" else "complete."])
				_follow_switch(id == "undo", was)
		"scan_mark":
			if scan.can(id) and active == 0:
				scan.action(id)
			else:
				toast("Compare a scan with the part first.", true)
		"lock_view":
			_toggle_lock()
		"auto_snap":
			sketch.auto_snap = not sketch.auto_snap
			toast("Automatic snap is on." if sketch.auto_snap else "Automatic snap is off. Hold A to snap.")
		"solid_snap":
			sketch.solid_snap = not sketch.solid_snap
			toast("The snap finds the edges of the solid." if sketch.solid_snap else "The snap finds only the sketch.")
		"sculpture":
			_ask_sculpture()
		"edit_mesh":
			_ask_mesh()
		"insert_part":
			if active != 0:
				toast("Complete the sketch first.", true)
			else:
				_show_table("parts")
		"final_part":
			if active != 0:
				toast("Complete the sketch first.", true)
			else:
				part.cancel()
				clay.view_final()
		"variables":
			_show_table("variables")
		"history":
			_show_table("history")
		"files", "open_part":
			_show_table("files")
		"solids":
			if part.bodies.is_empty():
				toast("Make a solid first.", true)
			else:
				_show_table("solids")
		"weight":
			if part.bodies.is_empty():
				toast("Make a solid first.", true)
			else:
				weight.on = not weight.on
				toast(weight.hint() if weight.on else "The mark of the centre of gravity is hidden.")
		"print_plate":
			if active != 0:
				toast("Complete the sketch first.", true)
			elif weight.solids().is_empty() and clay.listed().is_empty():
				toast("Make a solid first. The plate shows only visible solids.", true)
			else:
				part.cancel()
				plate.start()
		"joint":
			if active != 0:
				toast("Complete the sketch first.", true)
			elif weight.solids().is_empty():
				toast("Make a solid first. The joints show only visible solids.", true)
			else:
				part.cancel()
				joint.start()
		"fit_check":
			if active != 0:
				toast("Complete the sketch first.", true)
			elif weight.solids().size() < 2:
				toast("Two visible solids are necessary. Make a second solid, or select \"Show all solids\".", true)
			else:
				var l := part.selected_solids()
				part.cancel()
				fits.start(l)
				_show_table("fits")
		"thin_walls":
			if active != 0:
				toast("Complete the sketch first.", true)
			elif thin.solids().is_empty() and thin.clays().is_empty():
				toast("Make a solid or a sculpture first, or show a hidden one.", true)
			else:
				var l := part.selected_solids()
				part.cancel()
				thin.start(l)
				_show_table("thin")
		"import":
			_show_table("imports")
		"save":
			_save()
		"save_as":
			_ask_save(_new_name())
		"help":
			_open_help()
		"again":
			var t: String = _last["sketch" if active != 0 else "part"]
			if t == "":
				toast("There is no tool to repeat. Start a tool on the wheel first.", true)
			else:
				action(t)
				toast(Actions.label(t))
		"section":
			if active != 0:
				action("sketch_cut")
			elif part.bodies.is_empty():
				toast("Make a solid first.", true)
			else:
				part.cancel()
				section.toggle()
		"picture":
			if active == 0:
				toast("This command is for a sketch. Open a sketch first.", true)
			else:
				_show_table("picture")
		"sketch_cut":
			if active == 0:
				toast("This command is for a sketch. Open a sketch first.", true)
			elif part.bodies.is_empty():
				toast(need("sketch_cut"), true)
			elif not section.in_sketch and not section.in_front():
				toast("No material is in front of the sketch. Turn the model to look from the other side.", true)
			else:
				section.toggle_sketch()
				toast("The material in front of the sketch is hidden." if section.in_sketch else "The full solid is visible.")
		"cut_lines":
			if active == 0:
				toast("This command is for a sketch. Open a sketch first.", true)
			else:
				_cut_lines()
		"magnifier":
			magnifier.toggle()
			toast("The magnifier is on. Point to the model." if magnifier.on else "The magnifier is off.")
		"make_variable":
			if active != 0:
				sketch.name_dimension()
			else:
				_make_variable()
		"lessons":
			_show_table("lessons")
		"fit_view":
			fit()
		"true_size":
			_true_size()
		"in_front":
			if simulated:
				come_in_front()
			else:
				posture.soon()
		"real_room":
			if not room.show_real(not room.on):
				toast("This headset cannot show the real room. All other tools operate.", true)
			else:
				toast("The real room is visible. Start the tool again to hide it." if room.on else "The real room is hidden.")
		"finish_sketch":
			if active != 0:
				var id_ := active
				if exec({"cmd": "sketch.close"}).get("ok", false):
					part.select_sketch(id_)
					var open: String = part.sketches[id_].open_text() if part.sketches.has(id_) else ""
					if open != "":
						toast(open, true)
		_ when ViewCube.SIDES.has(id):
			if active != 0:
				toast("This view operates in the part only. Complete the sketch first.", true)
			else:
				show_side(ViewCube.SIDES[id])
		_ when ScanEditor.LIST.has(id):
			toast("This command is for a scan. Open a scan in the Files panel first.", true)
		_ when JointEditor.LIST.has(id):
			toast("This command is for joints. Start the tool Joint first.", true)
		_ when PlateEditor.LIST.has(id):
			toast("This command is for the print plate. Start the tool Print plate first.", true)
		_ when MeshEditor.LIST.has(id):
			toast("This command is for a mesh. Start the tool Mesh first.", true)
		_ when SculptEditor.LIST.has(id):
			toast("This command is for a sculpture. Start the tool Sculpture first.", true)
		_:
			if active != 0 and (SketchEditor.DRAW.has(id) or SketchEditor.HOW.has(id) or id in ["select", "select_all", "delete", "construction", "offset", "connect_ends", "edit_text", "reference"]):
				if not id in ["select", "select_all", "delete", "connect_ends", "edit_text", "reference"]:
					_last["sketch"] = id
				sketch.action(id)
			elif active == 0 and (PartEditor.STEPS.has(id) or id in ["select", "delete", "edit_sketch", "edit_feature", "hide_feature", "copy_feature", "smooth_edges", "all_edges", "taper", "hide_solid", "only_solid", "show_solids", "print_side", "supports", "support_limit"]):
				if PartEditor.STEPS.has(id) and not id in ["edit_edges", "edit_faces", "edit_body", "edit_sections", "edit_path", "edit_points", "areas"]:
					_last["part"] = id
				part.action(id)
			else:
				toast("This command is for a sketch. Open a sketch first." if active == 0 else "Complete the sketch first.", true)

## In an added mode, Undo and Redo change the data of the mode, not the part.
func _mode_action(m: Object, id: String) -> void:
	if id == "undo" or id == "redo":
		if m.undo() if id == "undo" else m.redo():
			toast("%s: complete." % Actions.label(id))
	elif m.LIST.has(id):
		m.action(id)
	else:
		toast("This command does not operate here. Select \"%s\" first." % Actions.label(m.END), true)

## A part replaces the data of an added mode. Gives false if it has changes: then the user must push the button again.
func _leave_mode() -> bool:
	mesh.finish()
	clay.stop_view()
	clay.finish()   # The part keeps a sculpture.
	if added_mode() != null:
		added_mode().action(added_mode().END)
	return added_mode() == null

# --- Meshes ---

## A mesh to edit: the selected mesh, a new shape, or a copy of a solid.
func _ask_mesh() -> void:
	if active != 0:
		toast("Complete the sketch first.", true)
	elif _feature(part.selected_feature()).get("type") == "mesh":
		_edit_mesh(part.selected_feature())
	else:
		_show_table("new_mesh")

func _edit_mesh(id: int) -> void:
	if active != 0 or scan.active or clay.active:
		toast("Complete the sketch first." if active != 0 else "Close the scan first." if scan.active else "Select Finish sculpture first.", true)
	else:
		_sculpt(mesh.edit.bind(id))

## The solid that a mesh can replace: the solid of the selection, or the only solid. 0: there is none.
func _solid_for_mesh() -> int:
	var full := part.bodies.keys().filter(func(b: int) -> bool: return part.bodies[b]["solid"])
	return _selected_body() if _selected_body() != 0 else int(full[0]) if full.size() == 1 else 0

# --- Sculptures ---

## A new sculpture: a ball of clay, or a copy of a solid.
func _ask_sculpture() -> void:
	if active != 0:
		toast("Complete the sketch first.", true)
		return
	var full := part.bodies.keys().filter(func(b: int) -> bool: return part.bodies[b]["solid"])
	if full.is_empty():
		_sculpt(clay.start)
		return
	var b := _selected_body() if _selected_body() != 0 else int(full[0]) if full.size() == 1 else 0
	var l := [["Ball of clay", _sculpt.bind(clay.start), Color("20734a")], ["Copy of %s" % part.solid_name(b) if b != 0 else "Copy of all solids", _sculpt.bind(clay.start_from.bind([b] if b != 0 else full))], ["Cancel", func() -> void: table.visible = false]]
	message("New sculpture", "Start with a ball of clay, or with clay that has the shape of a solid. The solid does not change. To change an old sculpture, open the history.", l)

func _sculpt(start: Callable) -> void:
	mesh.finish()
	if lesson.on and lesson.id != "sculpture":
		lesson.stop(false)
	part.cancel()
	part.sel.clear()
	part._no_arrows()
	section.stop()
	table.visible = false
	start.call()

## The clay becomes a solid with flat faces. The sculpture stays in the part, but it is hidden.
func import_clay(path: String) -> void:
	if importing != 0:   # The sculpture stays open.
		toast("The app still reads the last file.", true)
		return
	clay.finish(true)
	save_needed.emit()
	var r := exec({"cmd": "import", "path": path})
	if r.get("ok", false):
		_import_type = "clay"
		_clay_file = path   # The worker of the core reads the file later. _import_end() deletes it.
		importing = int(r["feature"])

func _on_clay_row(k: String, i: int) -> void:
	var s: Dictionary = clay._data(i)
	if s.is_empty():
		return
	match k:
		"clay_edit":
			if active != 0 or scan.active:
				toast("Complete the sketch first." if active != 0 else "Close the scan first.", true)
			else:
				_sculpt(clay.edit.bind(i))
		"clay_how":
			var all: Array = SculptEditor.HOW.keys()
			exec({"cmd": "sculpture.set", "sculpture": i, "how": all[(all.find(s["how"]) + 1) % all.size()]})
			_show_table("history", false)
		"clay_hide":
			exec({"cmd": "sculpture.set", "sculpture": i, "hidden": not s["hidden"]})
			_show_table("history", false)
		"clay_kill":
			exec({"cmd": "sculpture.delete", "sculpture": i})
			toast("Delete: complete. Push X to undo.")
			_show_table("history", false)
		"clay_name":
			ask_text("Name of the sculpture", s["name"], func(n: String) -> void:
				exec({"cmd": "sculpture.set", "sculpture": i, "name": n})
				_show_table("history", false))

## Opens a point cloud. The part stays open, but it is not visible.
func open_scan(path: String) -> void:
	mesh.finish()
	clay.finish()
	if active != 0:
		toast("Complete the sketch first.", true)
		return
	view.least = 0.0002   # A landscape of 1 km must fit in front of the user.
	if not scan.open(path):
		if not scan.active:
			view.least = view.SMALLEST
		return
	if lesson.on:
		lesson.stop(false)
	part.cancel()
	part.sel.clear()
	part._no_arrows()
	section.stop()
	table.visible = false
	_mode_changed()

## The scan that belongs to the part: {file, unit, origin}, or empty.
func _linked() -> Dictionary:
	return state.get("scan", {})

## The part file keeps the name of the visible scan.
func link_scan() -> void:
	var l: Dictionary = scan.link()
	if state.has("scan") and not l.is_empty() and l != _linked():
		exec(l.merged({"cmd": "scan.set"}))

## The user saved the scan in a new file.
func scan_saved() -> void:
	if scan.shown or not _linked().is_empty():
		link_scan()

## An added mode starts or stops. The scan mode also stops if the file has an error.
func _mode_changed() -> void:
	var last: Variant = _mode_before
	_mode_before = added_mode()
	if voice != null:
		voice.set_commands(_phrases())
	if last == scan:
		if not scan.shown:
			view.least = view.SMALLEST
		fit()

func _phrases() -> Dictionary:
	var out := Actions.phrases(active != 0)
	if added_mode() != null:   # The words of the mode have priority. Commands for the part are not necessary.
		for k: String in out.keys():
			if not out[k] in _also() and not out[k] in ["undo", "redo", "ok", "cancel", "unlock_view"] and not ViewCube.SIDES.has(out[k]):
				out.erase(k)
		out.merge(added_mode().phrases(), true)
	elif scan.colored() and active == 0:
		var words := ScanEditor.phrases()
		for k: String in words:
			if words[k] == "scan_mark":
				out[k] = "scan_mark"
	return out

## Makes a variable from the measurement on the hand panel. The name must be new, so no other size changes.
func _make_variable() -> void:
	var m: Array = part.measured() if active == 0 else []
	if m.is_empty():
		toast("Select a face or an edge first. You can also select two elements.", true)
		return
	_ask_new_name(_free_variable(m[0]), U.num(m[1], 6) + ("" if m[0] in ["angle", "area"] or not U.inches else " mm"))

## The variables, and the named sizes that the present sketch or feature can use.
func _names() -> Array:
	var out: Array = state.get("variables", []).duplicate()
	var before := {}
	for f: Dictionary in state.get("features", []):
		if int(f["id"]) == active:
			break
		before[int(f["id"])] = true
	return out + state.get("sizes", []).filter(func(s: Dictionary) -> bool: return before.has(int(s["sketch"])))

func _free_variable(start: String) -> String:
	var used: Array = (state.get("variables", []) + state.get("sizes", [])).map(func(v: Dictionary) -> String: return v["name"])
	var i := 1
	while used.has("%s_%d" % [start, i]):
		i += 1
	return "%s_%d" % [start, i]

func _ask_new_name(name_: String, value: String, cancel: Callable = Callable(), done: Callable = Callable()) -> void:
	ask("Name for the value %s" % U.size_text(value.trim_suffix(" mm")), name_, func(n: String) -> void:
		if state.get("variables", []).any(func(v: Dictionary) -> bool: return v["name"] == n):
			_ask_new_name(n, value, cancel, done)
			toast("The name %s is in use. Type a different name." % n, true)
		elif exec({"cmd": "var.set", "name": n, "expr": value}).get("ok", false):
			toast("%s = %s" % [n, value])
			if done.is_valid():
				done.call(n)
		elif cancel.is_valid():
			cancel.call(), "", cancel, true)

## The pointer on the model or on the sketch plane, in the world. Gives null if the pointer is not there.
func _focus() -> Variant:
	if added_mode() != null:
		return main.aim.origin - main.aim.basis.z.normalized() * added_mode().reach
	if active != 0:
		var p: Variant = sketch._pointer(main)
		return sketch.view.to_global(Vector3(p.x, p.y, 0)) if p != null else null
	return part.pointed(main)

## True if the user pushes the button that starts the last tool again.
func _repeats() -> bool:
	if _mode() != null or main.trigger_held or section.moving or _last["sketch" if active != 0 else "part"] == "":
		return false
	return main.click_down and sketch.tool == "select" if active != 0 else main.low_down and part.tool == "select"

func fit() -> void:
	if active != 0:
		var r := _sketch_box()
		if sketch.view.lines.is_empty() and not r.has_area():   # A new sketch on a scan
			r = scan.near_box()
		view.face_plane(r.get_center(), maxf(r.size.x, r.size.y) * 1.25, head)
	else:
		var b := _bounds()
		view.fit(b.get_center(), b.get_longest_axis_size(), head)

## The box around the open sketch and its picture
func _sketch_box() -> Rect2:
	var r: Rect2 = sketch.view.bounds()
	var p := SketchPicture.box(pictures.of(active))
	return r if not p.has_area() else p if sketch.view.lines.is_empty() else r.merge(p)

func _bounds() -> AABB:
	if added_mode() != null:
		return added_mode().bounds()
	var c: AABB = clay.box()
	if c.size != Vector3.ZERO:
		return c if part.bodies.is_empty() and part.sketches.is_empty() else c.merge(part.bounds())
	return scan.bounds() if (scan.shown and part.bodies.is_empty()) else part.bounds()

## The centre of the part or of the sketch stays in its position.
func _true_size() -> void:
	view.finish()
	var c := model.global_transform * _bounds().get_center()
	if active != 0:
		var m: Vector2 = sketch.view.bounds().get_center()
		c = sketch.view.to_global(Vector3(m.x, m.y, 0))
	view.go(c + (view.pos - c) / view.zoom, view.turn, 1.0)
	toast("True size. To put the part on a table, hold the grip of the second hand.")

## Turns the model so that this side points to the user. The centre of the part stays in its position.
func show_side(side: Vector3) -> void:
	view.finish()
	var c: Vector3 = model.global_transform * _bounds().get_center()
	var to := eye() - c
	view.turn_about(c, ViewCube.turn_for(side, Vector3(to.x, 0, to.z)) * view.turn.inverse())

## Turns the full room, so that the direction of the view is the front, also if the user lies down. Then it brings the model and
## the open panels in front of the user.
func come_in_front() -> void:
	var was := Posture.level(head.basis)
	_turn_room()
	if active != 0:
		view.finish()
		view.face_plane(_sketch_box().get_center(), 0.0, head)
		view.finish()
	else:
		var b := _bounds()
		view.bring(b.get_center(), b.get_longest_axis_size(), head, was)
	for p: Node3D in [keypad, table, help, lesson]:
		if p.visible and p.has_meta("place"):
			var l: Array = p.get_meta("place")
			_place_panel(p, l[0], l[1], l[2])

func _turn_room() -> void:
	var origin: Node3D = $XROrigin3D
	var old := origin.transform
	var t := posture.set_for(old.affine_inverse() * head)
	origin.transform = t
	var by := t * old.affine_inverse()
	head = by * head
	left.shift(by)
	right.shift(by)
	view.near = posture.reach()
	view.low = posture.low()

func _toggle_lock() -> void:
	view.locked = not view.locked
	if view.locked and active != 0:
		var c := _sketch_box().get_center()
		view.face_plane(c, 0.0, head)
	toast("The view is locked." if view.locked else "The view is free.")

# --- Core signals ---

func _on_state(st: Dictionary) -> void:
	if st == state:
		return
	var scan_was := _linked()
	state = st
	var was := active
	active = int(st.get("active_sketch", 0))
	clay.load_state(st)
	part.load_state(st)
	pictures.load_state(st)
	if importing != 0 and _feature(importing).is_empty():   # The user removed the import.
		importing = 0
	if active != 0 and part.sketches.has(active):
		sketch.view = part.sketches[active]
		view.plane = sketch.view.transform
		view.in_sketch = true
		if was != active:
			part.cancel()
			sketch.begin(active)
			view.locked = true
			var r := _sketch_box()
			view.face_plane(r.get_center(), maxf(maxf(r.size.x, r.size.y) * 1.25, 120.0), head)
		sketch.changed()
	else:
		active = 0
		view.in_sketch = false
		if was != 0:
			sketch.drop()
			view.locked = false
			_info.visible = false
			for id: int in part.sketches:
				part.sketches[id].set_meta("w", 0.0)
	if _linked() != scan_was:   # A different part, a new scan, or undo.
		if _linked().is_empty():
			scan.shown = false
		elif not scan.active:
			scan.attach(_path(_linked()["file"]), _linked())
			view.least = 0.0002
	mesh.load_state()
	plate.load_state()
	joint.load_state()
	if table.visible:
		_show_table(_table_kind, false)
	if voice != null and voice.has_method("set_variables"):
		var names := PackedStringArray()
		for v: Dictionary in st.get("variables", []):
			names.append(v["name"])
		voice.set_variables(names)
		if (was != 0) != (active != 0):
			voice.set_commands(_phrases())

func _on_model(r: Dictionary) -> void:
	part.load_bodies(r.get("bodies", []), r.get("changed"))
	var e: Dictionary = r.get("errors", {})
	part.result(e)
	if _fit_next:
		_fit_next = false
		fit()
	if importing != 0 and (e.has(importing) or part.bodies.has(importing)):
		_import_end(str(e.get(importing, "")))
		return
	for k: Variant in e:
		if part.handle.held or part.handle2.held:   # The arrow becomes red.
			break
		if mesh.active and int(k) == mesh.feature:   # The mode shows what is wrong.
			continue
		toast(str(e[k]), true)
		tick(0.9, 0.12)
		break

func _check(t: String, is_name: bool) -> Dictionary:
	if is_name:
		var ok := t.is_valid_ascii_identifier()
		return {"ok": ok, "error": "Start with a letter. Use letters, numbers and _ only."}
	return cad.exec({"cmd": "eval", "expr": t})

# --- Panels ---

func _place_panel(p: Node3D, dist: float, right_: float, up: float) -> void:
	p.set_meta("place", [dist, right_, up])
	if p == table and lesson.on:   # The table must not hide the lesson.
		right_ += 0.08
	var fwd := -head.basis.z
	fwd.y = 0.0
	fwd = fwd.normalized() if fwd.length() > 0.1 else Vector3.FORWARD
	var side := fwd.cross(Vector3.UP).normalized() * (1.0 if main == right else -1.0)
	var at := head.origin + fwd * dist + side * right_ + Vector3.UP * up
	p.global_transform = Transform3D(U.facing(at, head.origin), at)

func _open_help() -> void:
	help.left_handed = main == left
	help.labels = hand_labels.on
	help.in_lesson = lesson.on
	help.wheel = _wheel_of(mode_name())
	help.mode = mode_name().capitalize()
	help.favorites = mine._of(mode_name())["favorites"]
	help.group = 0
	help.go("controls")
	_place_panel(help, 0.6, 0.0, -0.08)
	_save_settings()

func start_lesson(id: String) -> void:
	table.visible = false
	if keypad.visible:
		keypad.cancel()
	if lesson.on:
		lesson._close_mode()
	if not _leave_mode():
		return
	lesson.start(id)
	if lesson.on:
		_place_panel(lesson, 0.62, -0.36, 0.0)

func _on_help(id: String) -> void:
	match id:
		"close":
			help.visible = false
		"about", "controls", "tools", "voice", "licenses", "previous", "next":
			help.go(id)
		"lesson":
			help.visible = false
			if lesson.on:
				lesson.stop(true)
			else:
				_show_table("lessons")
		"swap":
			_swap()
			help.show_page()
		"labels":
			hand_labels.on = not hand_labels.on
			help.labels = hand_labels.on
			_save_settings()
			help.show_page()
		"times":
			frame_times.on = not frame_times.on
			help.times = frame_times.on
			_save_settings()
			help.show_page()
		"units":
			if keypad.visible:   # The open pad shows the last unit.
				keypad.cancel()
			U.inches = not U.inches
			help.inches = U.inches
			_save_settings()
			for s: Dictionary in part.sel:
				s.erase("facts")
			if active != 0:
				sketch.view._marks.clear()
				sketch._dirty = true
			if table.visible:
				_show_table(_table_kind, false)
			help.show_page()
		_:
			if id.begins_with("file:"):
				help.go(id.substr(5))
			elif id.begins_with("group:"):
				help.group = int(id.substr(6))
				help.part = 0
				help.show_page()
			elif id.begins_with("star:"):
				_favorite(id.substr(5))
				help.favorites = mine._of(mode_name())["favorites"]
				help.show_page()
			elif id.begins_with("tool:"):
				var t := id.substr(5)
				if can(t):
					help.visible = false
					action(t)
				else:
					toast(need(t), true)

func _swap() -> void:
	main = left if main == right else right
	off = left if main == right else right
	help.left_handed = main == left
	_save_settings()

## The next "Subtract" starts with this gap. A variable can be absent in the next part.
func remember_gap(e: String) -> void:
	if e.trim_suffix(" in").is_valid_float() and e != last_gap:
		last_gap = e
		_save_settings()

func _save_settings() -> void:
	if simulated:
		return
	var c := ConfigFile.new()
	c.set_value("hand", "left", main == left)
	c.set_value("hand", "labels", hand_labels.on)
	c.set_value("hand", "frame_times", frame_times.on)
	c.set_value("units", "inches", U.inches)
	c.set_value("lessons", "done", lessons_done)
	plate.save(c)
	c.set_value("values", "gap", last_gap)
	mine.save(c)
	c.save(SETTINGS)

func _show_table(kind: String, place: bool = true) -> void:
	_table_kind = kind
	var rows: Array = []
	var foot: Array = []
	var title := ""
	match kind:
		"variables":
			title = "Variables"
			for v: Dictionary in state.get("variables", []):
				var n: String = v["name"]
				var e := str(v["expr"])
				var val := U.num(float(v["value"]))
				if U.inches and _with_unit.search(e) != null:
					val = U.length(float(v["value"]))
				rows.append([{"id": "name:" + n, "text": n, "w": 0.4}, {"id": "value:" + n, "text": e if e == val else "%s = %s" % [e, val], "w": 0.42},
					{"id": "drop:" + n, "text": "Delete", "w": 0.18, "bg": Color("4a3340"), "align": 1}])
			for v: Dictionary in state.get("sizes", []):   # Results of the sketches. The sketch changes them.
				var owner_: Array = state.get("features", []).filter(func(f: Dictionary) -> bool: return int(f["id"]) == int(v["sketch"]))
				rows.append([{"text": v["name"], "w": 0.4}, {"text": "(%s)" % U.length(float(v["value"])) if U.inches else "(%s)" % U.num(float(v["value"])), "w": 0.3}, {"text": owner_[0]["name"] if not owner_.is_empty() else "", "w": 0.3}])
			foot = [{"id": "new", "text": "New variable", "w": 0.5, "bg": Color("20734a"), "align": 1}]
		"history":
			title = "History"
			# The row of the selected face or edge has a different color.
			var chosen: int = part.selected_feature() if part.has_method("selected_feature") else part.handle.feature
			var all: Array = state.get("features", [])
			var mark := int(state.get("marker", 0))
			var later := false
			var linked := str(_linked().get("file", ""))
			if not scan.active and (scan.loaded() or linked != ""):
				rows.append([{"text": "Scan: " + (scan.file.get_file() if scan.loaded() else linked), "w": 0.46}, {"id": "scan_edit", "text": "Edit", "w": 0.15, "off": active != 0 or not scan.loaded()},
					{"id": "scan_show", "text": "Hide" if scan.shown else "Show", "w": 0.16, "align": 1, "off": not scan.loaded()},
					{"id": "scan_drop", "text": "Remove", "w": 0.23, "align": 1, "bg": Color("4a3340"), "off": linked == ""}])
			for c: Dictionary in state.get("sculptures", []):
				var i := str(int(c["id"]))
				rows.append([{"id": "clay_name:" + i, "text": c["name"], "w": 0.34, "col": U.C_DIM if c["hidden"] else U.C_TEXT}, {"id": "clay_edit:" + i, "text": "Edit", "w": 0.12, "off": active != 0 or clay.active or not SculptEditor.available()},
					{"id": "clay_how:" + i, "text": SculptEditor.HOW[c["how"]], "w": 0.2, "align": 1}, {"id": "clay_hide:" + i, "text": "Show" if c["hidden"] else "Hide", "w": 0.16, "align": 1}, {"id": "clay_kill:" + i, "text": "Delete", "w": 0.18, "align": 1, "bg": Color("4a3340")}])
			if not clay.listed().is_empty():
				foot = [{"id": "final_part", "text": "Show the final part", "w": 0.6, "align": 1, "bg": Color("20734a"), "off": active != 0 or clay.working}]
			for f: Dictionary in all:
				var i := str(int(f["id"]))
				var sizes := _feature_sizes(f)
				var text := "" if f.get("type") == "import" else ", ".join(sizes.map(func(s: String) -> String: return _size_text(f, s)))
				var sk: bool = f.get("type") == "sketch"
				var err := str(f.get("error", "")) != ""
				var hide: bool = f.get("suppressed", false)
				var dim := U.C_TEXT if not (hide or later) else U.C_DIM
				# A sketch at a distance has two buttons: open the sketch, and change the distance.
				var main_cells: Array = [{"id": ("edit:" if sk else "sizes:") + i, "text": "Edit" if sk or text == "" else text, "w": 0.2}]
				if sk and text != "":
					main_cells = [{"id": "edit:" + i, "text": "Edit", "w": 0.1}, {"id": "sizes:" + i, "text": text, "w": 0.1}]
				elif sk:
					main_cells = [{"id": "edit:" + i, "text": "Edit", "w": 0.1}, {"id": "sizes:" + i, "text": "Plane", "w": 0.1}]
				elif f.get("type") == "mesh":
					main_cells = [{"id": "mesh_edit:" + i, "text": "Edit", "w": 0.1, "off": active != 0 or later or hide}, {"id": "sizes:" + i, "text": "Sizes", "w": 0.1}]
				if sk and later:   # The core opens only the sketches before the marker.
					main_cells[0]["off"] = true
				rows.append([{"id": "fname:" + i, "text": str(f.get("name", f.get("type", ""))), "w": 0.34, "bg": U.C_ON if int(f["id"]) == chosen else U.C_KEY, "col": U.C_TEXT if int(f["id"]) == chosen else U.C_BAD if err and not later else dim}] + main_cells + [
					{"id": "up:" + i, "text": "Up", "w": 0.08, "align": 1}, {"id": "down:" + i, "text": "Down", "w": 0.11, "align": 1},
					{"id": "hide:" + i, "text": "Show" if hide else "Hide", "w": 0.12, "align": 1},
					{"id": "kill:" + i, "text": "Delete", "w": 0.15, "bg": Color("4a3340"), "align": 1}])
				if int(f["id"]) == mark or (mark == 0 and f == all[-1]):
					later = true
					rows.append([{"text": "New features go here", "w": 0.4, "col": U.C_ACCENT}, {"id": "mark_up", "text": "Up", "w": 0.15, "align": 1, "bg": MARK, "off": f == all[0]},
						{"id": "mark_down", "text": "Down", "w": 0.15, "align": 1, "bg": MARK, "off": mark == 0}, {"id": "mark_end", "text": "To the end", "w": 0.3, "align": 1, "bg": MARK, "off": mark == 0}])
		"feature":
			var f := _feature(_shown)
			if f.is_empty():
				_table_kind = "history"
				_show_table("history", place)
				return
			title = str(f.get("name", ""))
			if str(f.get("error", "")) != "":
				for l: String in hand_panel._wrap(Advice.of(str(f["error"])), 730.0, 28):
					rows.append([{"text": l, "w": 1.0, "col": U.C_BAD}])
			if f.get("type") == "import" and str(f.get("file", "")) != "":
				rows.append([{"text": "File", "w": 0.2}, {"text": f["file"], "w": 0.5, "col": U.C_DIM}, {"id": "reload", "text": "Read again", "w": 0.3, "align": 1}])
				for v: Dictionary in f.get("part_vars", []):   # The variables of an inserted part. They are not variables of this part.
					var e := str(v["expr"])
					var val := U.num(float(v["value"]))
					rows.append([{"text": v["name"], "w": 0.5}, {"id": "pvar:" + str(v["name"]), "text": e if e == val else "%s = %s" % [e, val], "w": 0.28 if v["changed"] else 0.5}] + ([{"id": "pback:" + str(v["name"]), "text": "Back", "w": 0.22, "align": 1}] if v["changed"] else []))
				if can_repair(int(f["id"]), str(f.get("error", ""))):
					rows.append([{"id": "repair", "text": "Repair the mesh", "w": 1.0, "align": 1, "bg": Color("20734a")}])
			if f.has("pitch_diameter"):
				rows.append([{"text": "Pitch diameter", "w": 0.5}, {"text": U.length(float(f["pitch_diameter"])), "w": 0.5, "col": U.C_ACCENT}])
				rows.append([{"text": "Inside diameter" if f.get("internal", false) else "Outside diameter", "w": 0.5}, {"text": U.length(float(f["tip_diameter"])), "w": 0.5, "col": U.C_ACCENT}])
			var sizes_at := rows.size()
			var its := _feature_sizes(f)
			if f.get("type") == "sketch":
				its = ["offset", "angle"] if f.get("plane_kind", "") == "tangent" or (not f.has("plane_kind") and (f.has("plane") or f.has("face_body"))) else ["offset"]   # A plane through three points has no angle.
				if f.has("plane_kind"):
					rows.append([{"text": "Plane", "w": 0.5}, {"text": {"middle": "Middle of two faces", "tangent": "On a round face", "across": "Across a line"}.get(f["plane_kind"], ""), "w": 0.5}])
				f = {"offset": "0", "angle": "0"}.merged(f, true)
			for s: String in its:
				var more := _more_sizes(f).has(s)
				rows.append([{"text": _size_name(f, s), "w": 0.5}, {"id": "size:" + s, "text": _size_text(f, s), "w": 0.28 if more else 0.5}] + ([{"id": "unset:" + s, "text": "Remove", "w": 0.22, "align": 1}] if more else []))
			var more_rows: Array = []
			for s: String in _more_sizes(f):
				if not _feature_sizes(f).has(s):
					more_rows.append([{"text": _size_name(f, s), "w": 0.5}, {"id": "size:" + s, "text": "From the table" if s in ["insert_diameter", "nut_width", "nut_depth"] else "0.2 mm" if s == "nut_gap" else U.length(float(f["usual"][s])) if f.get("usual", {}).has(s) else "20\u00b0" if s == "pressure" else "2.5 modules" if s == "rim" else "Not used", "w": 0.5, "col": U.C_DIM}])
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
				rows = rows.slice(0, sizes_at) + where + rows.slice(sizes_at)
			else:
				rows.append_array(where)
			if f.get("type") == "mesh":
				rows.append([{"text": "Faces", "w": 0.5}, {"text": str(int(f.get("face_count", 0))), "w": 0.5}])
				rows.append([{"text": "Smooth level", "w": 0.5}, {"id": "mesh_level", "text": str(int(f.get("smooth", 0))) if int(f.get("smooth", 0)) > 0 else "Not smooth", "w": 0.5}])
				if f.get("op") == "replace":
					rows.append([{"text": "In the place of", "w": 0.5}, {"text": part.solid_name(int(f.get("body", 0))), "w": 0.5}])
			if PartEditor.SHAPES.has(f.get("type")) or f.get("type") == "import" or (f.get("type") == "mesh" and f.get("op") != "replace"):
				rows.append([{"text": "Operation", "w": 0.5}, {"id": "op", "text": PartEditor.OP_NAME.get(f.get("op", "new"), str(f.get("op"))), "w": 0.5}])
			if _uses_solid(f) and (state.get("bodies", []).size() > 1 or str(f.get("error", "")) != ""):
				rows.append([{"text": "Solid that it changes", "w": 0.5}, {"id": "solid", "text": part.solid_name(int(f["body"])) if part.bodies.has(int(f.get("body", 0))) else "Select", "w": 0.5}])
			if f.get("type") in ["pad", "pocket"]:
				rows.append([{"text": "Thin wall", "w": 0.5}, {"id": "wall", "text": "Yes" if f.has("thin") else "No", "w": 0.5}])
			if f.has("thin") or f.get("type") == "rib":
				rows.append([{"text": "Side of the thickness", "w": 0.5}, {"id": "wall_side", "text": {"both": "Two sides", "one": "One side", "other": "Other side"}.get(f.get("thin_side", "both"), ""), "w": 0.5}])
			if part.can_areas(_shown) and not f.has("thin"):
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
				rows.append_array(more_rows)
			var parts := PartEditor.sections(f)
			if not parts.is_empty():   # The buttons of the copies use the place at the bottom.
				rows.append([{"text": "Sections, in sequence", "w": 0.5}, {"id": "elements", "text": Actions.label("edit_sections"), "w": 0.5, "align": 1, "bg": Color("20734a")}])
			for i in parts.size():
				rows.append([{"text": "Section %d: %s" % [i + 1, _feature(parts[i]).get("name", "")], "w": 0.5}, {"id": "section_up:%d" % i, "text": "Up", "w": 0.2, "align": 1, "off": i == 0},
					{"id": "section_off:%d" % i, "text": "Remove", "w": 0.3, "align": 1, "off": parts.size() < (4 if f.get("closed", false) else 3)}])
			for o: String in OPTIONS_OF.get(f.get("type"), []):
				if o == "closed" and parts.size() < 3:
					continue
				if o == "reversed" and f.get("type") == "fill" and not f.has("sketch"):   # On a face, the cut always goes into the solid.
					continue
				if o == "flip" and not f.has("radius2") and not f.has("angle"):
					continue
				if o == "countersink" and str(f.get("screw", "")) != "":
					continue
				if o == "through2" and f.get("symmetric", false):
					continue
				if f.get("to_face", false) and not o.begins_with("through"):   # The face gives the direction.
					continue
				rows.append([{"text": OPTIONS[o], "w": 0.5}, {"id": "option:" + o, "text": "Yes" if f.get(o, false) else "No", "w": 0.5}])
			if _shown != int(state["features"][-1]["id"]) or int(state.get("marker", 0)) != 0:
				var here := int(state.get("marker", 0)) == _shown
				rows.append([{"text": "Later features", "w": 0.5}, {"id": "mark_end" if here else "mark_here", "text": "Hidden" if here else "Hide", "w": 0.5}])
			if f.get("type") in ["mirror", "polar", "linear", "path_pattern", "point_pattern"]:
				var from: Array = f.get("sources", [f["source"]] if int(f.get("source", 0)) != 0 else [])
				rows.append([{"text": "It copies", "w": 0.5}, {"text": "The full solid" if from.is_empty() else ", ".join(from.map(func(i: Variant) -> String: return str(_feature(int(i)).get("name", "")))), "w": 0.5}])
				var new_: bool = f.get("op", "add") == "new"
				rows.append([{"text": "Copies", "w": 0.5}, {"id": "join_copies", "text": PartEditor.COPY_NAME["new" if new_ else "add"], "w": 0.5}])
			if f.get("type") == "chamfer":
				rows.append([{"text": "Type", "w": 0.5}, {"id": "chamfer_type", "text": PartEditor.CHAMFERS[_chamfer_type(f)], "w": 0.5}])
			if f.get("type") in ["bolt", "nut"]:
				rows.append([{"text": "Shape of the head" if f["type"] == "bolt" else "Shape of the nut", "w": 0.5}, {"id": "bolt_head", "text": "Round" if f.get("head", "") == "round" else "Six sides", "w": 0.5}])
				rows.append([{"text": "Chamfer, so that it starts easily", "w": 0.5}, {"id": "bolt_start", "text": "Yes" if f.get("chamfer", true) else "No", "w": 0.5}])
			if f.get("type") == "boolean":
				rows.append([{"text": "Second solid", "w": 0.5}, {"id": "option:keep", "text": "Stays" if f.get("keep", false) else "Removed", "w": 0.5}])
				if f.get("op") == "cut":
					rows.append([{"text": "The space is", "w": 0.5}, {"id": "exit", "text": PartEditor.WAYS.get(f.get("exit", ""), ""), "w": 0.5}])
			if f.get("type") == "split":
				rows.append([{"text": "Sides", "w": 0.4}, {"id": "keep", "text": PartEditor.KEEP[f.get("keep", "both")], "w": 0.6}])
			if f.get("type") == "lid":
				rows.append([{"text": "Type", "w": 0.5}, {"id": "lid_kind", "text": PartEditor.LIDS[f.get("kind", "edge")], "w": 0.5}])
			if f.get("type") == "pins":
				var pins: Dictionary = PartEditor.Pins.SHAPES
				rows.append([{"text": "Shape", "w": 0.4}, {"id": "pin_shape", "text": pins[f.get("shape", "round")], "w": 0.6}])
				rows.append([{"text": "Pins", "w": 0.4}, {"id": "pin_on", "text": PartEditor.Pins.ON[f.get("on", "back")], "w": 0.6}])
				rows.append([{"text": "Places", "w": 0.4}, {"id": "pin_auto", "text": "Selected: %d" % f["places"].size() if f.get("places") is Array else "Automatic", "w": 0.6}])
			if f.get("type") == "point_pattern":
				rows.append([{"text": "The first shape is at", "w": 0.5}, {"id": "base_point", "text": "Select a different point", "w": 0.5}])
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
				rows.append([{"text": "Section", "w": 0.5}, {"id": "pipe_section", "text": "Round" if int(f.get("sketch", 0)) == 0 else _feature(int(f["sketch"])).get("name", ""), "w": 0.5}])
				for i: int in f["points"].size():
					var q: Variant = f["points"][i]
					rows.append([{"text": "Point %d" % (i + 1), "w": 0.19}] + _pipe_cells(i, q) + [{"id": "pipe_off:%d" % i, "text": "Remove", "w": 0.21, "align": 1, "off": f["points"].size() < 3}])
			if f.get("type") == "path_pattern":
				rows.append([{"text": "Use the full path", "w": 0.5}, {"id": "full_path", "text": "Yes" if str(f.get("step", "")) == "" else "No", "w": 0.5}])
			if f.get("type") in ["sweep", "path_pattern"]:
				rows.append([{"text": "Path: %s" % (("%d edges" if int(f["path_count"]) > 1 else "%d edge") % int(f["path_count"]) if f.has("path_count") else _feature(int(f.get("path", 0))).get("name", "")), "w": 0.5}, {"id": "elements", "text": Actions.label("edit_path"), "w": 0.5, "align": 1, "bg": Color("20734a")}])
			if f.get("type") == "thread":
				rows.append([{"text": "Use the full face", "w": 0.5}, {"id": "full_face", "text": "Yes" if str(f.get("length", "")) == "" else "No", "w": 0.5}])
			foot = [{"id": "history", "text": "History", "w": 0.16, "align": 1}]
			if f.get("type") == "sketch":
				if not f.has("plane_kind") and (float(str(f["angle"])) != 0.0 or not str(f["angle"]).is_valid_float()):
					rows.append([{"text": "The plane turns about", "w": 0.5}, {"text": "An edge", "w": 0.5} if f.has("edge_body") else {"id": "plane_axis", "text": "Its %s axis" % f.get("axis", "X"), "w": 0.5}])
				rows.append([{"text": "Turn on the plane", "w": 0.5}, {"id": "plane_turn", "text": "%d\u00b0" % int(f.get("turn", 0)), "w": 0.5}])
				rows.append([{"text": "Turned over", "w": 0.5}, {"id": "plane_over", "text": "Yes" if f.get("over", false) else "No", "w": 0.5}])
				if int(f.get("follows", 0)) != 0:
					rows.append([{"text": "It follows %s" % _feature(int(f["follows"])).get("name", ""), "w": 0.5}, {"id": "release", "text": "Make independent", "w": 0.5}])
				foot.append_array([{"id": "plane_tool:change_plane", "text": "Change plane", "w": 0.25, "align": 1, "bg": Color("20734a")}, {"id": "plane_tool:copy_sketch", "text": "Copy sketch", "w": 0.25, "align": 1}])
			if PartEditor.EDITS.has(f.get("type")) and parts.is_empty() and PartEditor.EDITS[f["type"]] != "edit_path":
				foot.append({"id": "elements", "text": Actions.label(PartEditor.EDITS[f["type"]]), "w": 0.35, "bg": Color("20734a"), "align": 1})
			if f.get("type") == "pins":
				foot.append({"id": "pin_set", "text": "Set or remove pins", "w": 0.4, "align": 1, "bg": Color("20734a")})
			if f.get("type") == "split" and not f.has("sketch") and f.get("keep", "both") == "both":
				foot.append({"id": "pin_new", "text": "Pins", "w": 0.2, "align": 1, "bg": Color("20734a")})
			if f.get("type") == "gear" and f.get("plane", "XY") == "XY" and not f.get("down", false):   # The table has no place for the patterns too.
				foot.append({"id": "second_gear", "text": "Add a gear that fits", "w": 0.45, "align": 1, "bg": Color("20734a")})
			elif f.get("type") == "bolt":
				foot.append({"id": "bolt_nut", "text": "Add a nut that fits", "w": 0.45, "align": 1, "bg": Color("20734a")})
			elif PartEditor.can_copy(f):
				foot.append_array([{"text": "Copy:", "w": 0.12, "align": 1}, {"id": "copy:mirror3d", "text": "Mirror", "w": 0.15, "align": 1}, {"id": "copy:polar3d", "text": "Round", "w": 0.15, "align": 1},
					{"id": "copy:linear3d", "text": "Line", "w": 0.13, "align": 1}, {"id": "copy:path3d", "text": "Path", "w": 0.13, "align": 1}, {"id": "copy:points3d", "text": "Points", "w": 0.15, "align": 1}])
		"solids":
			title = "Solids"
			var chosen: Array[int] = part.selected_solids()
			for id: int in part.bodies:
				var i := str(id)
				var look: Dictionary = part.look(id)
				var hid: bool = part.is_hidden(id)
				var print_ := int(look.get("print_face", -1))
				rows.append([{"id": "bname:" + i, "text": part.solid_name(id), "w": 0.27, "bg": U.C_ON if id in chosen else U.C_KEY, "col": U.C_DIM if hid and not id in chosen else U.C_TEXT},
					{"id": "bcolor:" + i, "text": "Color", "w": 0.11, "align": 1, "bg": part.color_of(id), "col": _on_color(part.color_of(id))},
					{"id": "bmaterial:" + i, "text": "Material" if weight.grams(id) <= 0.0 else "%s, %s" % [Weight.name_of(look), Weight.text(weight.grams(id))], "w": 0.28, "align": 1},
					{"id": "bhide:" + i, "text": "Show" if hid else "Hide", "w": 0.1, "align": 1}, {"id": "bonly:" + i, "text": "Only", "w": 0.09, "align": 1},
					{"text": ""} if print_ < 0 else {"id": "bprint:" + i, "text": "Side: off" if print_ > 0 else "Side lost", "w": 0.15, "align": 1, "col": U.C_TEXT if print_ > 0 else U.C_BAD}])
				if print_ < 0:
					rows[-1].pop_back()
			for l: String in hand_panel._wrap(weight.total_text(), 730.0, 28):
				rows.append([{"text": l, "w": 1.0, "col": U.C_ACCENT}])
			foot = [{"id": "weight", "text": "Centre of gravity", "w": 0.3, "align": 1, "on": weight.on, "bg": U.C_KEY, "off": part.bodies.is_empty()}, {"id": "bshow", "text": "Show all", "w": 0.17, "align": 1, "off": part.hidden_solids() == 0}]
			if supports.on or not supports.solids().is_empty():
				foot.append({"id": "supports", "text": "Support faces", "w": 0.24, "align": 1, "on": supports.on, "bg": U.C_KEY})
			if part.can("print_side"):
				foot.append({"id": "bside", "text": "Print side: this face", "w": 0.29, "align": 1, "bg": Color("20734a")})
		"colors":
			title = "Color of %s" % part.solid_name(_shown)
			for c: String in PartEditor.COLORS:
				var cell := {"id": "color:" + c, "text": c, "w": 1.0 / 3.0, "align": 1, "bg": PartEditor.COLORS[c], "col": _on_color(PartEditor.COLORS[c])}
				if rows.is_empty() or rows[-1].size() == 3:
					rows.append([])
				rows[-1].append(cell)
			foot = [{"id": "solids", "text": "Solids", "w": 0.25, "align": 1}]
		"materials":
			title = "Material of %s" % part.solid_name(_shown)
			var look: Dictionary = part.look(_shown)
			for m: String in Weight.MATERIALS:
				if rows.is_empty() or rows[-1].size() == 3:
					rows.append([])
				rows[-1].append({"id": "material:" + m, "text": "%s %s" % [m, U.num(Weight.MATERIALS[m], 2)], "w": 1.0 / 3.0, "align": 1, "bg": U.C_ON if look.get("material", "") == m else U.C_KEY})
			rows.append([{"text": "The number is the density in g/cm\u00b3.%s" % (" This solid: %s." % U.num(Weight.density(look), 3) if Weight.density(look) > 0.0 else ""), "w": 1.0, "col": U.C_ACCENT}])
			foot = [{"id": "solids", "text": "Solids", "w": 0.22, "align": 1}, {"id": "density", "text": "Type the density", "w": 0.35, "align": 1}, {"id": "material:", "text": "No material", "w": 0.28, "align": 1, "off": Weight.density(look) <= 0.0}]
		"fits":
			title = "Examine fit"
			for l: String in hand_panel._wrap(fits.text(), 730.0, 28):
				rows.append([{"text": l, "w": 1.0, "col": U.C_ACCENT}])
			for i in fits.pairs().size():
				var p: Dictionary = fits.pairs()[i]
				rows.append([{"id": "fit_pair:%d" % i, "text": "%s and %s" % [part.solid_name(int(p["a"])), part.solid_name(int(p["b"]))], "w": 0.6, "bg": U.C_ON if fits.chosen == i else U.C_KEY},
					{"text": fits.result(p), "w": 0.4, "col": U.C_BAD if p["kind"] == "overlap" else U.C_TEXT}])
			foot = [{"id": "fit_gap", "text": "Smallest gap: %s" % ("not used" if fits._gap() <= 0.0 else U.length(fits._gap())), "w": 0.45, "align": 1},
				{"id": "fit_stop", "text": "Stop", "w": 0.2, "align": 1} if fits.running() else {"id": "fit_again", "text": "Again", "w": 0.2, "align": 1}, {"id": "fit_end", "text": "Complete", "w": 0.24, "align": 1, "bg": Color("20734a")}]
		"thin":
			title = "Find thin walls"
			for l: String in hand_panel._wrap(thin.text(), 730.0, 28):
				rows.append([{"text": l, "w": 1.0, "col": U.C_ACCENT}])
			for i in thin.objects().size():
				var o: Dictionary = thin.objects()[i]
				var found: bool = o["kind"] in ["thin", "good"]
				rows.append([{"id": "thin_go:%d" % i if found else "", "text": thin.name_of(o), "w": 0.5, "bg": U.C_ON if thin.chosen == i else U.C_KEY, "off": not found},
					{"text": thin.result(o), "w": 0.5, "col": U.C_BAD if o["kind"] == "thin" else U.C_TEXT}])
			foot = [{"id": "thin_limit", "text": "Smallest wall: %s" % U.length(thin.limit_mm()), "w": 0.45, "align": 1},
				{"id": "thin_stop", "text": "Stop", "w": 0.2, "align": 1} if thin.running() else {"id": "thin_again", "text": "Again", "w": 0.2, "align": 1}, {"id": "thin_end", "text": "Complete", "w": 0.24, "align": 1, "bg": Color("20734a")}]
		"screws":
			title = "Screw size of the hole"
			for s: Dictionary in _screws():
				rows.append([{"text": s["screw"], "w": 0.14}, {"id": "screw:%s:normal" % s["screw"], "text": "Screw " + U.length(s["normal"]), "w": 0.3},
					{"id": "screw:%s:thread" % s["screw"], "text": "Thread " + U.length(s["thread"]), "w": 0.28}, {"id": "screw:%s:insert" % s["screw"], "text": "Insert " + U.length(s["insert"]) if float(s["insert"]) > 0.0 else "", "w": 0.28}])
			foot = [{"id": "screw:", "text": "Type the diameter", "w": 0.4, "align": 1}]
		"files":
			title = "Files" if _file == "" else "Files: " + _file
			if _changed():
				title += " (changes not saved)"
			for f in _files():
				if f["type"] == "scan":
					rows.append([{"text": "Scan", "w": 0.09, "col": U.C_DIM}, {"id": "scan:" + f["name"], "text": f["name"], "w": 0.5},
						{"text": _date(f["time"]), "w": 0.26, "col": U.C_DIM}, {"id": "scan_file:" + f["name"], "text": "More", "w": 0.15, "align": 1}])
					continue
				rows.append([{"picture": f["path"], "w": 0.09}, {"id": "open:" + f["name"], "text": f["name"], "w": 0.5},
					{"text": _date(f["time"]), "w": 0.26, "col": U.C_DIM}, {"id": "file:" + f["name"], "text": "More", "w": 0.15, "align": 1}])
			foot = [{"id": "save", "text": "Save", "w": 0.17, "bg": Color("20734a"), "align": 1}, {"id": "save_as", "text": "Save as", "w": 0.21, "align": 1}, {"id": "imports", "text": "Import", "w": 0.19, "align": 1},
				{"id": "exports", "text": "Export", "w": 0.19, "align": 1}, {"id": "clear", "text": "New part", "w": 0.24, "align": 1}]
		"picture":
			title = "Picture below the sketch"
			var p: Dictionary = pictures.of(active)
			if p.is_empty():
				for l: String in hand_panel._wrap("Put a photo or a plan on the plane of the sketch, and draw over it. The file can be a JPG, PNG or WebP picture." if active != 0 else "Open a sketch first.", 730.0, 28):
					rows.append([{"text": l, "w": 1.0}])
				foot = [{"id": "imports", "text": "Select a file", "w": 0.4, "align": 1, "bg": Color("20734a"), "off": active == 0}]
			else:
				rows.append([{"text": "Size", "w": 0.3}, {"id": "pic:size", "text": "From a distance that you know", "w": 0.7, "bg": Color("20734a")}])
				rows.append([{"text": "Width", "w": 0.3}, {"id": "pic:width", "text": U.length(float(p["width"]), 2), "w": 0.7}])
				rows.append([{"text": "Position", "w": 0.3}, {"id": "pic:move", "text": "Move a point of the picture", "w": 0.7}])
				rows.append([{"text": "Direction", "w": 0.3}, {"id": "pic:level", "text": "Make a line straight", "w": 0.45}, {"id": "pic:turn", "text": "Turn 90\u00b0", "w": 0.25, "align": 1}])
				var cells: Array = [{"text": "Strength", "w": 0.3}]
				for s: int in [25, 50, 75, 100]:
					cells.append({"id": "pic_strength:%d" % s, "text": "%d %%" % s, "w": 0.175, "align": 1, "on": absf(float(p["strength"]) * 100.0 - s) < 1.0, "bg": U.C_KEY})
				rows.append(cells)
				foot = [{"id": "pic:hide", "text": "Show" if p["hidden"] else "Hide", "w": 0.22, "align": 1}, {"id": "imports", "text": "Different file", "w": 0.3, "align": 1}, {"id": "pic:delete", "text": "Delete", "w": 0.22, "align": 1, "bg": Color("4a3340")}]
		"imports", "parts":
			title = "Import a file" if kind == "imports" else "Insert a saved part"
			for f in _import_files().filter(func(f: Dictionary) -> bool: return kind == "imports" or f["type"] == "vrcad"):
				var saved: bool = f["type"] == "vrcad"
				rows.append([{"picture": f["name"], "w": 0.11} if saved else {"text": str(f["type"]).to_upper(), "w": 0.11, "col": U.C_DIM}, {"id": "import:" + f["name"], "text": f["name"].get_basename() if saved else f["name"], "w": 0.61}, {"text": _date(f["time"]), "w": 0.28, "col": U.C_DIM}])
			if rows.is_empty():
				for l: String in hand_panel._wrap("There is no saved part. Save a part, and make a new part. Then you can insert the saved part." if kind == "parts" else "There is no file to import. Save a part to use it again in a different part. Or copy a STEP, IGES, BREP, 3MF, STL, OBJ, PLY, DXF, SVG, JPG or PNG file to the folder of the parts on the headset.", 730.0, 28):
					rows.append([{"text": l, "w": 1.0}])
			foot = [{"id": "files", "text": "Files", "w": 0.3, "align": 1}]
			if transfer.available():
				foot.append({"id": "pick", "text": "From Download", "w": 0.4, "align": 1, "bg": Color("20734a"), "off": transfer.busy})
		"exports":
			title = "Export the part" if active == 0 else "Export the sketch"
			var info := _part_info() if active == 0 else {}
			var types := EXPORTS.keys() if active == 0 else ["dxf"]   # In a sketch, the user wants the sketch.
			if not _export_face().is_empty():
				types.erase("dxf")
				types.push_front("dxf")
			for t: String in types:
				var face: bool = t == "dxf" and not _export_face().is_empty()
				var off: bool = t == "dxf" and _export_sketch() == 0 and not face
				rows.append([{"id": "export:" + t, "text": t.to_upper(), "w": 0.16, "align": 1, "off": off}, {"text": "Outline and holes of the selected face" if face else EXPORTS[t] + (". Without the sculptures" if t in EXACT and not clay.listed().is_empty() else "") if not off else "Select a sketch or a flat face first.", "w": 0.84, "col": U.C_DIM if off else U.C_TEXT}])
			if active == 0:   # The print side is important at this step.
				var with_side := part.bodies.keys().filter(func(b: int) -> bool: return part.look(b).has("print_face"))
				if part.can("print_side"):
					var down: bool = part.is_print_side()
					rows.push_front([{"text": "Selected face at the bottom, for a printer", "w": 0.7}, {"id": "bside", "text": "Yes" if down else "No", "w": 0.3, "align": 1, "bg": Color("20734a") if down else U.C_KEY}])
				elif not with_side.is_empty() and not _plate_used():
					rows.push_front([{"text": "STL, 3MF and OBJ: the print side is at the bottom.", "w": 0.7, "col": U.C_ACCENT}, {"id": "solids", "text": "Solids", "w": 0.3, "align": 1}])
				if not state.get("plate", {}).is_empty():
					rows.push_front([{"text": "STL, 3MF and OBJ: places and copies of the print plate" if _which_now() == 0 else "The places of the print plate are only for a file with all solids.", "w": 0.7, "col": U.C_ACCENT}, {"id": "plate_use", "text": "Yes" if _plate_used() else "No", "w": 0.3, "align": 1, "bg": Color("20734a") if _plate_used() else U.C_KEY, "off": _which_now() != 0}])
				elif part.bodies.size() + clay.listed().size() > 1:
					rows.push_front([{"text": "Put the solids on the plate of your printer first", "w": 0.7}, {"id": "print_plate", "text": "Print plate", "w": 0.3, "align": 1, "off": added_mode() != null}])
			foot = [{"id": "files", "text": "Files", "w": 0.15, "align": 1}]
			if active == 0 and part.bodies.size() + clay.listed().size() > 1:
				foot.append({"id": "which", "text": WHICH[_which_now()], "w": 0.28, "align": 1, "bg": Color("20734a")})
			if not info.is_empty():
				foot.append({"text": "%s, %s" % [info["size"], _solids_text(info["solids"])], "w": 0.56, "col": U.C_TEXT if info["solids"] == 1 else U.C_ACCENT})
		"joint":
			title = "Joints"
			rows = joint.rows()
			foot = [{"id": "joint:end", "text": "Show the solids", "w": 0.4, "align": 1, "bg": Color("20734a")}]
		"plate":
			title = "Print plate"
			rows = plate.rows()
			foot = [{"id": "plate:end", "text": "Show the plate", "w": 0.4, "align": 1, "bg": Color("20734a")}]
		"file":
			title = _shown_file
			rows = [[{"id": "open:" + _shown_file, "text": "Open", "w": 1.0}], [{"id": "frename", "text": "Rename", "w": 1.0}],
				[{"id": "fcopy", "text": "Copy", "w": 1.0}], [{"id": "fdelete", "text": "Delete", "w": 1.0, "bg": Color("4a3340")}]]
			if transfer.available():
				rows.insert(3, [{"id": "fsend", "text": "Copy to Download", "w": 1.0, "off": transfer.busy}])
			foot = [{"id": "files", "text": "Files", "w": 0.3, "align": 1}]
		"scan_file":
			title = _shown_file
			rows = [[{"id": "scan:" + _shown_file, "text": "Open", "w": 1.0}], [{"id": "srename", "text": "Rename", "w": 1.0}],
				[{"id": "sdelete", "text": "Delete", "w": 1.0, "bg": Color("4a3340")}]]
			foot = [{"id": "files", "text": "Files", "w": 0.3, "align": 1}]
		"new_mesh":
			title = "Mesh"
			for f: Dictionary in state.get("features", []):
				if f.get("type") == "mesh" and not f.get("suppressed", false):
					rows.append([{"id": "mesh_edit:%d" % int(f["id"]), "text": "Edit %s" % f["name"], "w": 1.0}])
			if _solid_for_mesh() != 0:
				rows.append([{"id": "mesh_from", "text": "Change %s into a mesh" % part.solid_name(_solid_for_mesh()), "w": 1.0}])
			elif not part.bodies.is_empty():
				rows.append([{"text": "To change a solid into a mesh, select one of its faces first.", "w": 1.0, "col": U.C_DIM}])
			rows.append([{"text": "New mesh:", "w": 1.0, "col": U.C_ACCENT}])
			for n: String in MeshEditor.SHAPES:
				if rows[-1].size() == 3 or rows[-1][0].has("col"):
					rows.append([])
				rows[-1].append({"id": "mesh_new:" + n, "text": n, "w": 1.0 / 3.0, "align": 1})
		"lessons":
			title = "Lessons"
			for l: String in Lessons.LIST:
				var row: Dictionary = Lessons.LIST[l]
				rows.append([{"id": "learn:" + l, "text": row["title"], "w": 0.3, "bg": U.C_KEY if lessons_done.has(l) else Color("20734a")}, {"text": row["about"], "w": 0.56}, {"text": "Done" if lessons_done.has(l) else "%d min" % row["minutes"], "w": 0.14, "col": U.C_ACCENT if lessons_done.has(l) else U.C_DIM}])
			rows.append([{"text": "The app keeps your part safe, and opens it again after the lesson.", "w": 1.0, "col": U.C_DIM}])
		"message":
			title = _message["title"]
			for l: String in hand_panel._wrap(_message["text"], 730.0, 28):
				rows.append([{"text": l, "w": 1.0}])
			var b: Array = _message["buttons"]
			for i in b.size():
				if b.size() > 4:   # A long list has one row for each answer.
					rows.append([{"id": "answer:%d" % i, "text": b[i][0], "w": 1.0, "bg": b[i][2] if b[i].size() > 2 else U.C_KEY}])
					continue
				foot.append({"id": "answer:%d" % i, "text": b[i][0], "w": 1.0 / b.size(), "align": 1, "bg": b[i][2] if b[i].size() > 2 else U.C_KEY})
	table.show_rows(title, rows, foot)
	if place:
		table.top = 0
		if kind == "history":   # Show the row of the selected feature.
			for i in rows.size():
				if rows[i][0].get("bg") == U.C_ON:
					table.top = maxi(0, i - 3)
					break
				if int(state.get("marker", 0)) != 0 and rows[i][-1].get("id") == "mark_end":
					table.top = maxi(0, i - 3)
		_place_panel(table, 0.58, 0.0, -0.1)

## Moves the marker of the history. The model shows only the features before it.
func _move_marker(to: String) -> void:
	var ids: Array = state.get("features", []).map(func(f: Dictionary) -> int: return int(f["id"]))
	var mark := int(state.get("marker", 0))
	var i := ids.size() - 1 if mark == 0 else ids.find(mark)
	match to:
		"mark_up":
			i -= 1
		"mark_down":
			i += 1
		"mark_here":
			i = ids.find(_shown)
	if i < 0 or i >= ids.size():
		return
	part.cancel()
	exec({"cmd": "history.marker", "feature": 0 if to == "mark_end" or i == ids.size() - 1 else ids[i]})

func _move_feature(id: int, up: bool) -> void:
	var ids: Array = state.get("features", []).map(func(f: Dictionary) -> int: return int(f["id"]))
	var i := ids.find(id)
	if i < 0 or (up and i == 0) or (not up and i == ids.size() - 1):
		return
	var before: int = ids[i - 1] if up else (ids[i + 2] if i + 2 < ids.size() else 0)
	exec({"cmd": "feature.move", "feature": id, "before": before})

# --- Files ---

## A panel with a text that stays until the user pushes a button. Each button: [text, function, color].
## Copies the lines where the sketch plane cuts the visible solids. This is one undo step.
func _cut_lines() -> void:
	var n := 0
	var error := "There is no solid."
	exec({"cmd": "group.begin", "name": Actions.label("cut_lines")}, true)
	for id: int in part.bodies:
		if part.bodies[id].get("full", false) and not part.is_hidden(id):
			var r := exec({"cmd": "sketch.project", "body": id, "cut": true}, true)
			n += r.get("ids", []).size()
			error = str(r.get("error", error))
	exec({"cmd": "group.end" if n > 0 else "group.cancel"}, true)
	if n == 0:
		toast(error, true)
	else:
		toast("%d lines from the solid. They follow it when it changes." % n)
		tick(0.6)

## The fields for a new type of hole. An insert has its own depth, so the hole then needs a new one.
static func _fit(f: Dictionary, fit: String) -> Dictionary:
	var out := {"fit": fit}
	if fit == "insert":
		out["nut"] = ""
	elif f.get("fit") == "insert" and str(f.get("length", "")) == "":
		out["through"] = true
	return out

func _screws() -> Array:
	return cad.exec({"cmd": "screw_sizes"}).get("sizes", [])

func message(title: String, text: String, buttons: Array) -> void:
	if not _toast_bad:   # A text such as "Wait" is not correct now.
		_toast_t = 0.0
	_message = {"title": title, "text": text, "buttons": buttons}
	_show_table("message")

## Name of the current part for the start scene. Gives "" if the name is not certain.
func part_name() -> String:
	return _file if _sure else ""

## The start scene calls this function after it opens the last part again.
## path is the automatic file. If the file of the part is different, the part has changes.
func restored(name_: String, path: String) -> void:
	_file = name_
	_dirty = name_ == "" or FileAccess.get_md5(path) != FileAccess.get_md5(files_dir.path_join(name_ + ".vrcad"))

## The start scene calls this function if the last part did not open. It puts the file in the Files panel.
func recover(path: String, reason: String) -> void:
	DirAccess.make_dir_recursive_absolute(files_dir)
	var n := _free_name("recovered")
	var text := reason
	if DirAccess.copy_absolute(path, _path(n + ".vrcad")) == OK:
		DirAccess.remove_absolute(path)
		text += " The file is not lost. Its name is \"%s\" in the Files panel. You can try to open it there, or copy it to a PC." % n
	else:
		text += " The app cannot copy the file to the Files panel. The free storage is possibly not sufficient."
	message("The last part did not open", text, [["Files", func() -> void: _show_table("files", false)], ["Continue", func() -> void: table.visible = false]])

## The files that the panel shows: {name, path, type, time}. The newest file is first.
func _files() -> Array[Dictionary]:
	var out: Array[Dictionary] = []
	DirAccess.make_dir_recursive_absolute(files_dir)
	scan.setup()   # This gives the file types. It does nothing if the library is not in the app.
	for f in DirAccess.get_files_at(files_dir):
		var p := files_dir.path_join(f)
		if f.get_extension() == "vrcad":
			out.append({"name": f.get_basename(), "path": p, "type": "vrcad", "time": FileAccess.get_modified_time(p)})
		elif f.get_extension().to_lower() in scan.extensions and not _is_mesh(p):
			out.append({"name": f, "path": p, "type": "scan", "time": FileAccess.get_modified_time(p)})
	out.sort_custom(func(a: Dictionary, b: Dictionary) -> bool:
		return a["name"].naturalnocasecmp_to(b["name"]) < 0 if a["time"] == b["time"] else a["time"] > b["time"])
	return out

## A PLY file can contain points (a scan) or triangles (a solid). The start of the file tells it.
static func _is_mesh(path: String) -> bool:
	if path.get_extension().to_lower() != "ply":
		return false
	var f := FileAccess.open(path, FileAccess.READ)
	var head_ := f.get_buffer(4096).get_string_from_ascii() if f != null else ""
	var i := head_.find("element face ")
	return i >= 0 and head_.substr(i + 13).to_int() > 0

## The text on a button with this color.
static func _on_color(c: Color) -> Color:
	return Color.BLACK if c.get_luminance() > 0.3 else Color.WHITE

## The files that the core can import, and the saved parts without the open part: {name, type, time}. The newest file is first.
func _import_files() -> Array[Dictionary]:
	var out: Array[Dictionary] = []
	DirAccess.make_dir_recursive_absolute(files_dir)
	for f in DirAccess.get_files_at(files_dir):
		var t := f.get_extension().to_lower()
		if t == "vrcad" and f.get_basename() != _file or t in IMPORTS and (t != "ply" or _is_mesh(files_dir.path_join(f))):
			out.append({"name": f, "type": t, "time": FileAccess.get_modified_time(files_dir.path_join(f))})
	out.sort_custom(func(a: Dictionary, b: Dictionary) -> bool:
		return a["name"].naturalnocasecmp_to(b["name"]) < 0 if a["time"] == b["time"] else a["time"] > b["time"])
	return out

## The core reads the file later. A file with incorrect data can stop the app, so the start scene saves the part first.
## shape is only for an SVG file: one object (true) or separate lines (false). Without it, the app asks.
func _import(f: String, shape: Variant = null) -> void:
	var t := f.get_extension().to_lower()
	if importing != 0:
		toast("The app still reads the last file.", true)
		return
	if t in SketchPicture.TYPES:
		_import_picture(f)
		return
	if active != 0 and not t in DRAWINGS:
		toast("Complete the sketch first.", true)
		return
	if t == "svg" and shape == null:
		message("How do you want to use %s?" % f, "\"One shape\" is best for a logo. You move it and change its size as one object. \"Separate lines\" lets you change each line, but a drawing can have 500 lines or less.",
			[["One shape", _import.bind(f, true), Color("20734a")], ["Separate lines", _import.bind(f, false)], ["Cancel", func() -> void: table.visible = false]])
		return
	if not _leave_mode():   # The user must see the import. A sketch cannot be open together with a scan, a sculpture or a mesh.
		return
	part.cancel()
	save_needed.emit()
	var was_open := active != 0
	var r := exec({"cmd": "import", "path": _path(f), "shape": shape == true})
	if not r.get("ok", false):
		return
	table.visible = false
	if t in DRAWINGS:
		fit()
		var skipped := int(r.get("skipped", 0))
		toast(("The curves of %s are in the sketch." % f if was_open else "%s is a new sketch." % f) + ("" if skipped == 0 else " The app did not import %d curve%s." % [skipped, "" if skipped == 1 else "s"]), skipped > 0)
		if shape == true:
			sketch.size_of_drawing(int(r["ids"][0]))
		return
	_import_type = t
	importing = int(r["feature"])

## Puts a picture on the plane of the open sketch, or on a new sketch.
func _import_picture(f: String) -> void:
	var file := SketchPicture.read(_path(f))
	if file.is_empty():
		message("The app cannot read this picture", "The file \"%s\" is damaged, or it has a different type than its name. Save it as a JPG or PNG file." % f, [["Close", func() -> void: table.visible = false]])
		return
	if not _leave_mode():
		return
	part.cancel()
	exec({"cmd": "group.begin", "name": "Picture"}, true)
	if active == 0:
		exec({"cmd": "sketch.begin", "plane": "XY"})
		sync()
	var ok: bool = active != 0 and exec(SketchPicture.command(active, file, pictures.of(active))).get("ok", false)
	exec({"cmd": "group.end"}, true)
	if ok:
		sync()
		fit()
		_show_table("picture")

## The buttons of the table for the picture.
func _change_picture(what: String) -> void:
	var p: Dictionary = pictures.of(active)
	if p.is_empty():
		return
	match what:
		"size", "move", "level":
			table.visible = false
			action("picture_" + what)
		"width":
			var ratio: float = float(p["height"]) / float(p["width"])
			ask("Width of the picture", U.expr(float(p["width"])), func(e: String) -> void:
				var v: float = cad.exec({"cmd": "eval", "expr": e}).get("value", 0.0)
				exec({"cmd": "picture.set", "width": v, "height": v * ratio}))
		"turn":
			exec({"cmd": "picture.set", "angle": float(p["angle"]) + 90.0})
		"hide":
			exec({"cmd": "picture.set", "hidden": not p["hidden"]})
		"delete":
			exec({"cmd": "picture.delete"})

## Copies files of the app to Download/OccuCAD.
func _send_files(names: Array) -> void:
	table.visible = false
	toast("The app copies the file. Wait.")
	transfer.send(names.map(_path), func(bad: Array) -> void:
		if bad.is_empty():
			message("The copy is complete", "%s: Files app of the headset, folder Download, then OccuCAD. The browser can also select it there." % (names[0] if names.size() == 1 else "%d files" % names.size()),
				[["Close", func() -> void: table.visible = false, Color("20734a")], ["Files", func() -> void: _show_table("files", false)]])
		else:
			message("The copy did not work", "The app cannot write to the folder Download: %s. The storage is possibly full. The file is still in the folder of the app. With a USB cable, you can copy it to a PC." % ", ".join(bad.slice(0, 3)),
				[["Try again", _send_files.bind(bad), Color("20734a")], ["Close", func() -> void: table.visible = false]]))

## The user selects a file of a different app, for example from the browser.
func _pick_file() -> void:
	if transfer.busy:
		toast("The app still copies the last file.", true)
		return
	table.visible = false
	save_needed.emit()
	if transfer.pick(_receive_file):
		toast("Select the file. If the app stays dark after that, push the Meta button.")
	else:
		message("The file selector does not open", "This headset does not let the app open the file selector. Connect the USB cable, and copy the file to the folder of the parts.", [["Close", func() -> void: table.visible = false]])

func _receive_file(uri: String) -> void:
	if uri == "":
		toast("No file is selected.")
		return
	var n: String = Transfer.name_of(uri)
	var t := n.get_extension().to_lower()
	scan.setup()   # This gives the file types.
	if not (t == "vrcad" or t in IMPORTS or t in scan.extensions):
		message("The app cannot read this file", "The name of the file is \"%s\". The app reads parts, CAD files and scans: %s." % [n, ", ".join(["vrcad"] + IMPORTS + Array(scan.extensions).filter(func(e: String) -> bool: return not e in IMPORTS))],
			[["Select a different file", _pick_file, Color("20734a")], ["Close", func() -> void: table.visible = false]])
		return
	var base := n.get_basename()
	if _in_use(base, [t]):
		base = _free_name(base, [t])
	n = "%s.%s" % [base, t]
	toast("The app copies %s. Wait." % n)
	transfer.receive(uri, _path(n), func(ok: bool) -> void:
		if not ok:
			message("The copy did not work", "The app cannot read the file, or the storage is full.", [["Try again", _pick_file, Color("20734a")], ["Close", func() -> void: table.visible = false]])
		elif t in IMPORTS and (t != "ply" or _is_mesh(_path(n))):
			_show_table("imports")
			_import(n)
		else:   # A part or a scan
			_show_table("files")
			toast("%s is in the list. Select it to open it." % n))

## Reads the file of an import again, because the file changed. The later features stay.
func _read_again(id: int) -> void:
	var f := str(_feature(id).get("file", ""))
	if not FileAccess.file_exists(_path(f)):
		toast("The file %s is not in the folder of the parts." % f, true)
		return
	save_needed.emit()
	if exec({"cmd": "import.reload", "feature": id, "path": _path(f)}).get("ok", false):
		toast("The app reads %s again." % f)

## True if the mesh tools can open the file of an import that did not work.
func can_repair(id: int, error: String) -> bool:
	return "mesh tools" in Advice.of(error) and _feature(id).get("type") == "import" and FileAccess.file_exists(_path(str(_feature(id).get("file", ""))))

## The triangles of the file take the place of the import, so that the user can correct them.
func _repair_mesh(id: int) -> void:
	if active != 0 or scan.active or clay.active:
		toast("Complete the sketch first." if active != 0 else "Close the scan first." if scan.active else "Select Finish sculpture first.", true)
		return
	var f := str(_feature(id).get("file", ""))
	var r := exec({"cmd": "mesh.read", "path": _path(f)})
	if not r.get("ok", false):
		return
	var open := func(k: float) -> void:
		r["points"] = r["points"].map(func(p: Array) -> Array: return [p[0] * k, p[1] * k, p[2] * k])
		_sculpt(mesh.start_file.bind(id, f.get_basename(), r))
	if not f.get_extension().to_lower() in MESHES:
		open.call(1.0)
		return
	var box := AABB(U.v3(r["points"][0]), Vector3.ZERO)
	for p: Array in r["points"]:
		box = box.expand(U.v3(p))
	message("Select the unit of the file", "This type of file has no unit. With millimetres, the size is %s x %s x %s mm." % [U.num(box.size.x), U.num(box.size.y), U.num(box.size.z)],
		[["Millimetre", open.bind(1.0), Color("20734a")], ["Inch", open.bind(25.4)], ["Metre", open.bind(1000.0)]])

## The core has the solid of the file, or an error.
func _import_end(error: String) -> void:
	var id := importing
	importing = 0
	if _clay_file != "":
		DirAccess.remove_absolute(_clay_file)
		_clay_file = ""
	if error != "":
		_toast_t = 0.0
		var l := [["Repair the mesh", _repair_mesh.bind(id), Color("20734a")]] if can_repair(id, error) else []
		message("The import did not work", Advice.of(error), l + [["Remove the import", func() -> void: exec({"cmd": "feature.delete", "feature": id}), Color("20734a") if l.is_empty() else U.C_KEY], ["Keep it", func() -> void: table.visible = false]])
		tick(0.9, 0.12)
		return
	fit()
	toast("The solid is in the part. The sculpture is hidden." if _import_type == "clay" else "The import is complete.")
	if _import_type == "vrcad":   # Here the user types the position and the sizes.
		_shown = id
		_show_table("feature")
	if _import_type in MESHES:
		var m: Dictionary = cad.exec({"cmd": "measure", "body": id})
		var size := (U.v3(m["max"]) - U.v3(m["min"])) if m.get("ok", false) else Vector3.ZERO
		var set_ := func(k: String) -> void:
			table.visible = false
			if exec({"cmd": "feature.edit", "feature": id, "scale": k}).get("ok", false):
				_fit_next = true
		message("Select the unit of the file", "This type of file has no unit. With millimetres, the size is %s x %s x %s mm. You can change the scale later in the history." % [U.num(size.x), U.num(size.y), U.num(size.z)],
			[["Millimetre", func() -> void: table.visible = false, Color("20734a")], ["Inch", set_.bind("25.4")], ["Metre", set_.bind("1000")]])

static func _date(time: int) -> String:
	return Time.get_datetime_string_from_unix_time(time + int(Time.get_time_zone_from_system()["bias"]) * 60, true).left(16)

func _picture_path(n: String) -> String:
	return files_dir.path_join("pictures").path_join(n + ".png")

## Texture for a file of the list, or null.
func _picture_of(path: String) -> Texture2D:
	var p := _picture_path(path.get_file().get_basename())
	if not FileAccess.file_exists(p):
		return null
	var t := FileAccess.get_modified_time(p)
	if not _pictures.has(p) or _pictures[p][0] != t:
		var i := Image.load_from_file(p)
		_pictures[p] = [t, ImageTexture.create_from_image(i) if i != null else null]
	return _pictures[p][1]

func _take_picture(n: String) -> void:
	var full := part.bodies.keys().filter(func(b: int) -> bool: return part.bodies[b]["full"])
	var seen := full.filter(func(b: int) -> bool: return part.bodies[b]["solid"])
	if not seen.is_empty():
		full = seen
	var meshes := full.map(func(b: int) -> Variant: return part.bodies[b]["mesh"])
	var p := _picture_path(n)
	_picture.take(meshes, full.map(part.color_of), p, func() -> void:
		_pictures.erase(p)
		if table.visible and _table_kind in ["files", "imports", "parts"]:
			_show_table(_table_kind, false))

func _ask_file_name(title: String, start: String, own: String, done: Callable) -> void:
	ask(title, start, func(n: String) -> void:
		if _in_use(n) and n.to_lower() != own.to_lower():
			_ask_file_name(title, n, own, done)
			toast("The name %s is in use. Type a different name." % n, true)
		else:
			done.call(n), "", Callable(), true)

func _rename_file(from: String, to: String) -> void:
	if from == to:
		return
	if DirAccess.rename_absolute(_path(from + ".vrcad"), _path(to + ".vrcad")) != OK:
		toast("The app cannot rename the file.", true)
		return
	if FileAccess.file_exists(_picture_path(from)):
		DirAccess.rename_absolute(_picture_path(from), _picture_path(to))
	for s in _switches:
		for k: String in ["name", "to"]:
			if s[k] == from:
				s[k] = to
	lesson.renamed(from, to)
	if _file == from:
		_file = to
		part_saved.emit()
	toast("The new name is %s." % to)
	_show_table("files", false)

func _copy_file(from: String, to: String) -> void:
	if DirAccess.copy_absolute(_path(from + ".vrcad"), _path(to + ".vrcad")) != OK:
		toast("The app cannot copy the file.", true)
		return
	if FileAccess.file_exists(_picture_path(from)):
		DirAccess.copy_absolute(_picture_path(from), _picture_path(to))
	toast("The copy is %s." % to)
	_show_table("files", false)

## The type of a scan file does not change, so the user types only the name.
func _ask_scan_name(from: String, start: String) -> void:
	# Files from a PC can have spaces and other characters. The number pad does not accept them.
	start = RegEx.create_from_string("[^A-Za-z0-9_]").sub(start, "_", true)
	if not start.is_valid_ascii_identifier():
		start = "scan_" + start
	ask("New name", start, func(n: String) -> void:
		var to := n + "." + from.get_extension()
		if to == from:
			return
		for f in DirAccess.get_files_at(files_dir):
			if f.to_lower() == to.to_lower() and f != from:
				_ask_scan_name(from, n)
				toast("The name %s is in use. Type a different name." % to, true)
				return
		if DirAccess.rename_absolute(_path(from), _path(to)) != OK:
			toast("The app cannot rename the file.", true)
			return
		scan.file_moved(_path(from), _path(to))
		if _linked().get("file", "") == from:
			exec(_linked().merged({"cmd": "scan.set", "file": to}, true))
		toast("The new name is %s." % to)
		_show_table("files", false), "", Callable(), true)

func _delete_scan(n: String) -> void:
	if DirAccess.remove_absolute(_path(n)) != OK:
		toast("The app cannot delete the file.", true)
		return
	scan.file_moved(_path(n), "")
	toast("The file is deleted.")
	_show_table("files", false)

func _delete_file(n: String) -> void:
	if DirAccess.remove_absolute(_path(n + ".vrcad")) != OK:
		toast("The app cannot delete the file.", true)
		return
	DirAccess.remove_absolute(_picture_path(n))
	for s in _switches:
		for k: String in ["name", "to"]:
			if s[k] == n:
				s[k] = ""
	lesson.renamed(n, "")
	if _file == n:   # The part stays open, but it has no file.
		_file = ""
		_dirty = true
		part_saved.emit()
	toast("The file is deleted.")
	_show_table("files", false)

## A number that is the same for the same part. It does not use calculated values, because they can change by a very small quantity.
func _signature() -> int:
	var a: Array = []
	for f: Dictionary in state.get("features", []):
		var d := f.duplicate()
		d.erase("error")
		a.append(d)
	for v: Dictionary in state.get("variables", []):
		a.append([v["name"], str(v["expr"])])
	a.append(_linked())
	a.append(state.get("sculptures", []))
	var all: Dictionary = state.get("sketches", {})
	for k: Variant in all:
		var sk: Dictionary = all[k]
		a.append([str(k), (sk.get("geos", []) as Array).size(), (sk.get("constraints", []) as Array).map(func(c: Dictionary) -> Array: return [c.get("type"), str(c.get("expr", ""))])])
	return hash(a)

func _switch_start() -> Dictionary:
	return {"before": _signature(), "name": _file, "dirty": _dirty}

## The app opened a file or started a new part. One Undo brings the part before back, with its name.
func _switch_end(step: Dictionary, name_: String, dirty := false) -> void:
	lesson.leave()
	_file = name_
	_sure = true
	_dirty = dirty
	step["to_dirty"] = dirty
	step["after"] = _signature()
	step["to"] = name_
	_switches.append(step)
	if _switches.size() > 50:
		_switches.pop_front()
		_lost_switch = true
	part_saved.emit()

## Call after Undo or Redo. was is the signature before it.
func _follow_switch(undo: bool, was: int) -> void:
	var now := _signature()
	for i in range(_switches.size() - 1, -1, -1):
		var s := _switches[i]
		if was == s["after" if undo else "before"] and now == s["before" if undo else "after"]:
			_file = s["name"] if undo else s["to"]
			_dirty = s["dirty" if undo else "to_dirty"]
			_sure = true
			if undo:
				lesson.undone(s)
			else:
				lesson.leave()
			part_saved.emit()
			toast("%s: the part is %s again." % [Actions.label("undo" if undo else "redo"), "\"%s\"" % _file if _file != "" else "the part without a name"])
			if table.visible and _table_kind == "files":
				_show_table("files", false)
			return
	if _lost_switch:
		_sure = false

## The storage of the headset does not find a difference between "Part" and "part".
func _in_use(name_: String, types: Array = FILE_TYPES) -> bool:
	for f in DirAccess.get_files_at(files_dir):
		if f.get_basename().to_lower() == name_.to_lower() and f.get_extension().to_lower() in types:
			return true
	return false

func _free_name(start: String, types: Array = FILE_TYPES) -> String:
	var i := 1
	while _in_use("%s_%d" % [start, i]) or (types != FILE_TYPES and _in_use("%s_%d" % [start, i], types)):
		i += 1
	return "%s_%d" % [start, i]

## Writes the file again without a question if the part has a name.
func _save() -> void:
	if part_name() != "":
		_save_as(_file, Callable(), table.visible)
	else:
		_ask_save(_new_name())

func _new_name() -> String:
	return _file if _file != "" else _free_name("part")

func _changed() -> bool:
	return _dirty and not (state.get("features", []).is_empty() and state.get("sculptures", []).is_empty() and state.get("variables", []).is_empty() and _linked().is_empty())

## "Open" and "New part" remove the part. If it has changes, the user can save them first.
func _ask_changes(go: Callable) -> void:
	if not _changed():
		go.call()
		return
	message("Save the changes?", "%s has changes that are not saved." % ("The part \"%s\"" % _file if _file != "" else "The part"),
		[["Save", func() -> void:
			if part_name() != "":
				_save_as(_file, go)
			else:
				_ask_save(_new_name(), go), Color("20734a")],
		["Do not save", go], ["Cancel", func() -> void: _show_table("files", false)]])

## then: the step after a correct save.
func _ask_save(name_: String, then := Callable()) -> void:
	ask("Name of the part", name_, func(n: String) -> void: _save_as(n, then), "", Callable(), true)

func _save_as(n: String, then := Callable(), show := true) -> void:
	clay.keep_copy()
	var save := func() -> void:
		if exec({"cmd": "save", "path": _path(n + ".vrcad")}).get("ok", false):
			_file = n
			_sure = true
			_dirty = false
			part_saved.emit()
			_take_picture(n)
			toast("The part \"%s\" is saved." % n)
			if show:
				_show_table("files", false)
			if then.is_valid():
				then.call()
	if _in_use(n) and not (_sure and n.to_lower() == _file.to_lower()):
		_ask_replace(n, save, func() -> void: _ask_save(_free_name("part"), then))
	else:
		save.call()

func _open_part(n: String) -> void:
	var from := _switch_start()
	if exec({"cmd": "load", "path": _path(n + ".vrcad")}).get("ok", false):
		_switch_end(from, n)
		scan.shown = not _linked().is_empty()
		table.visible = false
		fit()

func _new_part() -> void:
	var from := _switch_start()
	if exec({"cmd": "new"}).get("ok", false):
		_switch_end(from, "")
		scan.shown = false
		table.visible = false
		toast("New part. Use Undo to go back.")

## The sketch for a DXF file: the open sketch or the selected one. 0: there is no such sketch.
func _export_sketch() -> int:
	return active if active != 0 else part._selected_sketch()

## The selected flat face for a DXF file: {body, face}, or {}.
func _export_face() -> Dictionary:
	return {"body": part.sel[0]["body"], "face": part.sel[0]["n"]} if active == 0 and part.can("print_side") else {}

## The full size and the number of separate solids in the next file, or {} without a solid.
func _part_info() -> Dictionary:
	var cmd := {"cmd": "part_info"}
	if _which_now() == 1:
		cmd["body"] = _selected_body()
	var r: Dictionary = cad.exec(cmd) if not part.bodies.is_empty() else {}
	if int(r.get("solids", 0)) < 1:
		return {}
	var s := (U.v3(r["max"]) - U.v3(r["min"])) / (U.INCH if U.inches else 1.0)
	return {"solids": int(r["solids"]), "size": "%s x %s x %s %s" % [U.num(s.x, 2), U.num(s.y, 2), U.num(s.z, 2), "in" if U.inches else "mm"]}

## The solid of the selected face or edge, or 0.
func _selected_body() -> int:
	return int(part.sel[-1].get("body", 0)) if not part.sel.is_empty() else 0

## The selected type of export. The app exports all solids if there is only one, or if no solid is selected.
func _which_now() -> int:
	return 0 if part.bodies.size() + clay.listed().size() < 2 or (_which == 1 and _selected_body() == 0) else _which

## The next STL, 3MF or OBJ file uses the places of the print plate.
func _plate_used() -> bool:
	return plate.use and _which_now() == 0 and not state.get("plate", {}).is_empty()

## The files of one export: [name, solid]. Solid 0 is all solids.
func _export_files(n: String, type: String) -> Array:
	var w := _which_now() if type != "dxf" else 0
	if w == 0:
		return [["%s.%s" % [n, type], 0]]
	var out: Array = []
	var used := {}
	for b: int in ([_selected_body()] if w == 1 else part.bodies.keys()):
		var name_ := "%s_%s" % [n, part.solid_name(b).validate_filename().replace(" ", "_")]
		if used.has(name_.to_lower()):
			name_ += "_%d" % b
		used[name_.to_lower()] = true
		out.append(["%s.%s" % [name_, type], b])
	return out

## The same, for the objects of the final part: [name, number of the object from 1]
func _object_files(n: String, type: String, objects: Array) -> Array:
	var w := _which_now()
	if w == 0:
		return [["%s.%s" % [n, type], 0]]
	var out: Array = []
	var used := {}
	for i in objects.size():
		if w == 1 and not _selected_body() in objects[i]["parts"].map(func(p: Variant) -> int: return int(p)):
			continue
		var name_ := "%s_%s" % [n, str(objects[i]["name"]).validate_filename().replace(" ", "_")]
		if used.has(name_.to_lower()):
			name_ += "_%d" % (i + 1)
		used[name_.to_lower()] = true
		out.append(["%s.%s" % [name_, type], i + 1])
	return out

## The core writes the solids that did not change. The other objects are in files with triangles.
func _objects_for(cmd: Dictionary, objects: Array, only: int) -> void:
	var skip: Array = part.bodies.keys()
	var meshes: Array = []
	for i in objects.size():
		var o: Dictionary = objects[i]
		if only != 0 and only != i + 1:
			continue
		if o["path"] == "":
			skip.erase(int(o["body"]))
		else:
			meshes.append({"path": o["path"], "name": o["name"], "color": o["color"], "body": o["body"], "id": int(o["parts"][0])})
	cmd.merge({"skip": skip, "meshes": meshes})

static func _solids_text(n: int) -> String:
	return "1 solid" if n == 1 else "%d solids" % n

## The visible features that have an error. The file does not contain them.
func _failed() -> Array:
	var out: Array = []
	for f: Dictionary in state.get("features", []):
		if str(f.get("error", "")) != "" and not f.get("suppressed", false):
			out.append(f)
		if int(f["id"]) == int(state.get("marker", 0)):
			break
	return out

## all_: the user knows that the marker hides some features. wrong: the user knows that some features have an error.
func _export(type: String, all_ := false, wrong := false) -> void:
	clay.keep_copy()   # The file must have the last changes of the clay.
	var n := _file if _file != "" else _free_name("part")
	var files := _export_files(n, type)
	var face := _export_face()
	var write := func(r: Dictionary) -> void:   # r: the final part with the sculptures, or {}
		for f: Array in files:
			var cmd := {"cmd": "export", "path": _path(f[0])}
			if _plate_used() and type in ["stl", "3mf", "obj"]:   # Only the objects that the plate shows
				cmd["plate"] = true
				cmd.merge(plate.command(r))
			elif not r.is_empty():
				_objects_for(cmd, r["objects"], f[1])
			elif type == "dxf" and _export_sketch() != 0:
				cmd["sketch"] = _export_sketch()
			elif type == "dxf":
				cmd.merge(face)
			elif f[1] != 0:
				cmd["body"] = f[1]
			if not exec(cmd).get("ok", false):
				return
			_exported[f[0]] = true
		if files.size() > 1:
			toast("%d files are ready: %s, ..." % [files.size(), files[0][0]])
		elif not r.is_empty():
			toast("The file is ready: %s.%s" % [files[0][0], SculptEditor.unused_text(r)])
		else:
			var info := _part_info() if type != "dxf" else {}
			toast("The file is ready: %s%s" % [files[0][0], ". It has %d separate solids." % info["solids"] if int(info.get("solids", 1)) > 1 else ""])
		_show_table("files", false)
		if transfer.available():
			var names := files.map(func(f: Array) -> String: return f[0])
			message("The file is ready" if files.size() == 1 else "%d files are ready" % files.size(), "%s. To send it with the browser of the headset, or to open it in a different app, copy it to the folder Download." % ", ".join(names.slice(0, 3)) if files.size() == 1 else "%s. To send them with the browser of the headset, copy them to the folder Download." % (", ".join(names.slice(0, 3)) + (", ..." if files.size() > 3 else "")),
				[["Copy to Download", _send_files.bind(names), Color("20734a")], ["Files", func() -> void: _show_table("files", false)]])
	if not type in EXACT and type != "dxf" and not clay.listed().is_empty():
		var only := write
		write = func(_r: Dictionary) -> void:
			table.visible = false
			toast("The app calculates the final part.")
			clay.final(false, func(r: Dictionary) -> void:
				if not r.is_empty():
					files.assign(_object_files(n, type, r["objects"]))
					only.call(r))
	var there := files.filter(func(f: Array) -> bool: return _in_use((f[0] as String).get_basename(), [type]) and not _exported.has(f[0]))
	if int(state.get("marker", 0)) != 0 and not all_ and type != "dxf":
		message("Some features are hidden", "The marker is not at the end of the history. The file will contain only the part that you see.",
			[["Export all", func() -> void:
				_move_marker("mark_end")
				_export(type, true, wrong), Color("20734a")],
			["Export this part", func() -> void: _export(type, true, wrong)], ["Cancel", func() -> void: _show_table("files", false)]])
	elif type != "dxf" and not wrong and not _failed().is_empty():
		var bad := _failed()
		var names := ", ".join(bad.slice(0, 3).map(func(f: Dictionary) -> String: return str(f["name"]))) + (", ..." if bad.size() > 3 else "")
		message("The part has an error" if bad.size() == 1 else "The part has %d errors" % bad.size(), "The file will not contain: %s. %s" % [names, str(bad[0]["error"]).trim_suffix(".") + "."],
			[["Show the feature", func() -> void:
				_shown = int(bad[0]["id"])
				_show_table("feature"), Color("20734a")],
			["Export without it" if bad.size() == 1 else "Export without them", func() -> void: _export(type, all_, true)], ["Cancel", func() -> void: _show_table("files", false)]])
	elif not there.is_empty():   # The file can be from a different program.
		_ask_replace(there[0][0], write.bind({}), func() -> void: _show_table("files", false))
	else:
		write.call({})

func _ask_replace(n: String, yes: Callable, no: Callable) -> void:
	message("The name is in use", "There is already a file with the name \"%s\". It is possibly a different part. If you replace it, Undo cannot bring it back." % n,
		[["Do not replace", no], ["Replace", yes, Color("7a2f3a")]])

func _path(f: String) -> String:
	return ProjectSettings.globalize_path(files_dir.path_join(f))

static func _feature_sizes(f: Dictionary) -> Array:
	return SIZES.keys().filter(func(k: String) -> bool:
		if k == "length" and f.get("to_face", false) or f.get("type") == "import" and k in ["scale", "rx", "ry", "rz"]:
			return true
		if k == "length2" and f.get("to_face2", false):
			return true
		return f.has(k) and str(f[k]) != "" and not (k == "length" and f.get("through", false)))

## The sizes that the user can also add to this feature, or remove from it.
static func _more_sizes(f: Dictionary) -> Array:
	match f.get("type"):
		"pad", "pocket":
			return (["length2"] if not f.get("symmetric", false) and not f.get("through2", false) else []) + ["taper"] + (["gap"] if f.get("to_face", false) else []) + (["gap2"] if f.get("to_face2", false) else [])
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
		"pins":
			return ["pin_angle"] if f.get("shape", "round") != "round" else []
		"sweep":
			return (["twist"] if f.get("orientation", "path") == "path" else []) + ["scale_end"]
		"gear":
			return ["pressure", "backlash", "rim" if f.get("internal", false) else "bore", "angle"]
		"hole":
			return ["insert_diameter"] if f.get("fit") == "insert" else ["nut_gap", "nut_angle", "nut_offset", "nut_slot", "nut_width", "nut_depth"] if str(f.get("nut", "")) != "" and str(f.get("screw", "")) != "" else []
	return []

static func _chamfer_type(f: Dictionary) -> int:
	return 1 if f.has("radius2") else 2 if f.has("angle") else 0

static func _size_name(f: Dictionary, k: String) -> String:
	return "Width" if k == "pin_size" and f.get("shape", "round") != "round" else SIZES_OF.get(f.get("type"), {}).get(k, SIZES[k])

## A gear that turns with this gear. It is on the X side of it, or inside a gear with internal teeth. All its sizes are formulas.
static func _second_gear(f: Dictionary, teeth: String) -> Dictionary:
	var in_: bool = f.get("internal", false)
	var at: Array = [0, 1, 2].map(func(i: int) -> Variant: return f["at"][i] if f.has("at") else 0)
	at[0] = "(%s) + (%s) * ((%s) %s (%s)) / 2" % [_place(f, 0), f["module"], f["teeth"], "-" if in_ else "+", teeth]
	var turn := str(f.get("angle", "0"))
	var c := {"cmd": "feature.add", "type": "gear", "op": "new", "at": at, "module": f["module"], "teeth": teeth, "height": f["height"],
		"angle": "((%s) * (%s) - 180) / (%s)" % [turn, f["teeth"], teeth] if in_ else "180 + (180 - (%s) * (%s)) / (%s)" % [turn, f["teeth"], teeth]}
	for k: String in ["pressure", "backlash"]:
		if str(f.get(k, "")) != "":
			c[k] = f[k]
	return c

func _factor(f: Dictionary) -> float:
	return float(cad.exec({"cmd": "eval", "expr": str(f.get("factor", "1"))}).get("value", 1.0))

## A pad or a pocket that stops at a face has no length.
static func _size_text(f: Dictionary, k: String) -> String:
	return "Up to a face" if k == "length" and f.get("to_face", false) or k == "length2" and f.get("to_face2", false) else U.size_text(str(f[k])) if _unit(k, str(f.get("type"))) == "mm" else str(f.get(k, "1" if k == "scale" else "0"))

## The position of a solid in one direction: a number or an expression.
static func _place(f: Dictionary, i: int) -> String:
	var v: Variant = f.get("at", [0, 0, 0])[i]
	return v if v is String else U.num(float(v))

static func _unit(size: String, type: String = "") -> String:
	return "" if type == "scale" else "\u00b0" if size in ["taper", "angle", "angle2", "nut_angle", "pin_angle", "pressure", "twist", "rx", "ry", "rz"] else "" if size in ["count", "turns", "teeth", "scale", "factor", "scale_end"] else "mm"

## The cells for the position of one point of a pipe
static func _pipe_cells(n: int, q: Variant) -> Array:
	if q is String:   # The point follows a solid.
		return [{"id": "pipe_free:%d" % n, "text": "On a corner. Make free" if q == "corner" else "On a centre. Make free", "w": 0.6}]
	return [0, 1, 2].map(func(k: int) -> Dictionary: return {"id": "pipe_at:%d:%d" % [n, k], "text": U.size_text(str(q[k]) if q[k] is String else U.num(float(q[k]))), "w": 0.2})

## The points of a pipe for the core. The point n gets a new position, or goes away.
func _pipe_points(id: int, n: int, to: Variant) -> Array:
	var out: Array = []
	for i: int in _feature(id)["points"].size():
		if i != n:
			out.append({"keep": i})
		elif to != null:
			out.append(to)
	return out

## True for a feature that adds to a solid or cuts it.
static func _uses_solid(f: Dictionary) -> bool:
	return f.get("type") in ["pocket", "groove", "hole", "rib"] or (f.get("type") == "fill" and int(f.get("sketch", 0)) != 0) or ((PartEditor.SHAPES.has(f.get("type")) or f.get("type") in ["import", "mesh"]) and not f.get("op", "new") in ["new", "replace"])

func _feature(id: int) -> Dictionary:
	for f: Dictionary in state.get("features", []):
		if int(f["id"]) == id:
			return f
	return {}

func _on_table(id: String) -> void:
	var cut := id.find(":")
	var k := id if cut < 0 else id.left(cut)
	var a := "" if cut < 0 else id.substr(cut + 1)
	match k:
		"close":
			table.visible = false
			if _table_kind == "screws" and part.want() == "diameter":
				part.cancel()
		"screws":
			_show_table("screws", false)
		"screw":
			var name_ := a.get_slice(":", 0)
			var size: Dictionary = {} if a == "" else _screws().filter(func(s: Dictionary) -> bool: return s["screw"] == name_)[0]
			if part.want() == "diameter":
				table.visible = false
				part.use_screw(size, a.get_slice(":", 1))
			elif a == "":
				var hid := _shown
				ask(SIZES["diameter"], str(_feature(hid).get("diameter", U.start_value("5", "mm"))), func(e: String) -> void: exec({"cmd": "feature.edit", "feature": hid, "diameter": e}))
				_show_table("feature", false)
			else:
				var f := _feature(_shown)
				var cmd := {"cmd": "feature.edit", "feature": _shown, "screw": name_}
				cmd.merge(_fit(f, a.get_slice(":", 1)))
				if str(f.get("screw", "")) == "":   # Keep the type of the head.
					cmd["head"] = "countersink" if f.get("countersink", false) else "counterbore" if str(f.get("head_diameter", "")) != "" else "none"
				exec(cmd)
				_show_table("feature", false)
		"fit", "head", "nut":   # Each push gives the next one.
			var f := _feature(_shown)
			var all: Array = FITS.keys() if k == "fit" else PartEditor.SCREW_HEADS if k == "head" else NUTS.keys()
			if k == "head" and f.get("nut") == "start" or k == "nut" and f.get("head", "none") != "none":   # The start of the hole has a head or a nut.
				all = all.filter(func(x: String) -> bool: return x != "start") if k == "nut" else ["none"]
				if k == "head":
					toast("The nut is at the start of the hole. Move it to the end first.", true)
					return
			if k == "fit" and _screws().any(func(s: Dictionary) -> bool: return s["screw"] == f.get("screw") and float(s["insert"]) <= 0.0):
				all.erase("insert")
			var to: String = all[(all.find(f.get(k, "normal" if k == "fit" else "none" if k == "head" else "")) + 1) % all.size()]
			var cmd := {"cmd": "feature.edit", "feature": _shown}
			cmd.merge(_fit(f, to) if k == "fit" else {k: to})
			exec(cmd)
		"insert":
			exec({"cmd": "feature.edit", "feature": _shown, "insert": "long" if _feature(_shown).get("insert") == "short" else "short"})
		"unset":
			exec({"cmd": "feature.edit", "feature": _shown, a: ""})
		"turn_over":
			var flips: Array = _feature(_shown)["flips"].duplicate()
			flips[int(a)] = not flips[int(a)]
			exec({"cmd": "feature.edit", "feature": _shown, "flips": flips})
		"new":
			ask("Name of the variable", "", func(n: String) -> void:
				ask("Value of %s" % n, "10", func(e: String) -> void: exec({"cmd": "var.set", "name": n, "expr": e}), Keypad.VARIABLE), "", Callable(), true)
		"name":
			ask("New name", a, func(n: String) -> void: exec({"cmd": "var.rename", "name": a, "new_name": n}), "", Callable(), true)
		"value":
			for v: Dictionary in state.get("variables", []):
				if v["name"] == a:
					ask_live("Value of %s" % a, str(v["expr"]), func(e: String) -> Dictionary: return {"cmd": "var.set", "name": a, "expr": e}, Keypad.VARIABLE)
		"drop":
			exec({"cmd": "var.delete", "name": a})
		"fname":
			ask("New name", str(_feature(int(a)).get("name", "")).replace(" ", "_"), func(n: String) -> void: exec({"cmd": "feature.rename", "feature": int(a), "name": n}), "", Callable(), true)
		"size":
			var id_ := _shown
			ask_live(_size_name(_feature(id_), a), str(_feature(id_).get(a, "1" if a == "scale" else U.num(float(_feature(id_)["usual"][a])) if _feature(id_).get("usual", {}).has(a) else "0" if a in ["rx", "ry", "rz"] or _feature(id_).get("type") == "sketch" else MORE.get(a, "10"))), func(e: String) -> Dictionary: return {"cmd": "feature.edit", "feature": id_, a: e}, _unit(a, str(_feature(id_).get("type"))))
		"place":
			var pid := _shown
			var i := int(a)
			var at: Array = _feature(pid).get("at", [0, 0, 0]).duplicate()
			ask_live("Position %s" % "XYZ"[i], _place(_feature(pid), i), func(e: String) -> Dictionary:
				at[i] = float(e) if e.is_valid_float() else e
				return {"cmd": "feature.edit", "feature": pid, "at": at.duplicate()})
		"pipe_at":
			var pipe_id := _shown
			var n := int(a.get_slice(":", 0))
			var i := int(a.get_slice(":", 1))
			var at: Array = _feature(pipe_id)["points"][n].duplicate()
			ask_live("Point %d, position %s" % [n + 1, "XYZ"[i]], str(at[i]), func(e: String) -> Dictionary:
				at[i] = float(e) if e.is_valid_float() else e
				return {"cmd": "feature.edit", "feature": pipe_id, "points": _pipe_points(pipe_id, n, {"at": at.duplicate()})})
		"pipe_free":   # The point stays at its position, and does not follow the solid now.
			var r: Dictionary = cad.exec({"cmd": "pipe.line", "feature": _shown})
			if r.get("ok", false):
				exec({"cmd": "feature.edit", "feature": _shown, "points": _pipe_points(_shown, int(a), {"at": r["points"][int(a)]["p"]})})
		"pipe_off":
			exec({"cmd": "feature.edit", "feature": _shown, "points": _pipe_points(_shown, int(a), null)})
		"fill_shape":
			var kinds: Array = FillTool.SHAPES.keys()
			exec({"cmd": "feature.edit", "feature": _shown, "shape": kinds[(kinds.find(_feature(_shown).get("shape", "honeycomb")) + 1) % kinds.size()]})
		"pipe_section":   # Each push gives the next closed sketch before the pipe.
			var f := _feature(_shown)
			var all: Array = [0]
			for q: Dictionary in state["features"]:
				if int(q["id"]) == _shown:
					break
				if part.sketches.has(int(q["id"])) and part.sketches[int(q["id"])].closed:
					all.append(int(q["id"]))
			if all.size() == 1:
				toast("For a different section, make a closed sketch before the pipe. Its origin goes to the path.", true)
				return
			var to: int = all[(all.find(int(f.get("sketch", 0))) + 1) % all.size()]
			exec({"cmd": "feature.edit", "feature": _shown, "sketch": to, "diameter": f.get("diameter", "5")})
		"op":   # Each push gives the next operation.
			var ops := PartEditor.OPS
			exec({"cmd": "feature.edit", "feature": _shown, "op": ops[(ops.find(str(_feature(_shown).get("op", "new"))) + 1) % ops.size()]})
		"join_copies":
			exec({"cmd": "feature.edit", "feature": _shown, "op": "add" if _feature(_shown).get("op", "add") == "new" else "new"})
		"bolt_head":
			exec({"cmd": "feature.edit", "feature": _shown, "head": "hexagon" if _feature(_shown).get("head", "") == "round" else "round"})
		"bolt_start":
			exec({"cmd": "feature.edit", "feature": _shown, "chamfer": not _feature(_shown).get("chamfer", true)})
		"bolt_nut":
			var made := exec(PartEditor.nut_for(_feature(_shown)))
			if made.get("ok", false):
				_shown = int(made["feature"])
				_show_table("feature", false)
		"second_gear":
			var gid := _shown
			ask("Number of teeth of the second gear", "20" if not _feature(gid).get("internal", false) else "12", func(e: String) -> void:
				var r := exec(_second_gear(_feature(gid), e))
				if r.get("ok", false):
					_shown = int(r["feature"])
					_show_table("feature", false), "")
		"percent":
			var id_ := _shown
			ask_live("Scale in percent", U.num(_factor(_feature(id_)) * 100.0), func(e: String) -> Dictionary: return {"cmd": "feature.edit", "feature": id_, "factor": "(%s) / 100" % e}, "%")
		"each_axis":
			var f := _feature(_shown)
			if f.has("factor"):
				exec({"cmd": "feature.edit", "feature": _shown, "x": f["factor"], "y": f["factor"], "z": f["factor"]})
			else:
				exec({"cmd": "feature.edit", "feature": _shown, "factor": f.get("x", "1")})
		"fixed":   # Each push gives the next one. The user selects the corner in the model.
			match str(_feature(_shown).get("fixed", "center")):
				"center":
					exec({"cmd": "feature.edit", "feature": _shown, "fixed": "origin"})
				"origin":
					table.visible = false
					part.change_elements(_shown, "edit_corner")
				_:
					exec({"cmd": "feature.edit", "feature": _shown, "fixed": "center"})
		"exit":   # The direction in which the second solid goes in
			var ways: Array = PartEditor.WAYS.keys()
			exec({"cmd": "feature.edit", "feature": _shown, "exit": ways[(ways.find(_feature(_shown).get("exit", "")) + 1) % ways.size()]})
		"lid_kind":
			exec({"cmd": "feature.edit", "feature": _shown, "kind": "edge" if _feature(_shown).get("kind", "edge") == "snap" else "snap"})
		"pin_shape", "pin_on":
			var key := k.trim_prefix("pin_")
			var all: Array = (PartEditor.Pins.SHAPES if key == "shape" else PartEditor.Pins.ON).keys()
			exec({"cmd": "feature.edit", "feature": _shown, key: all[(all.find(_feature(_shown).get(key, all[0])) + 1) % all.size()]})
		"pin_auto":   # Without automatic places, the pins stay where they are.
			if _feature(_shown).get("places") is Array:
				exec({"cmd": "feature.edit", "feature": _shown, "places": "auto"})
			else:
				var now: Array = cad.exec({"cmd": "pins.info", "feature": _shown}).get("places", [])
				if now.is_empty():
					toast("There are no places. Use a smaller size, or push \"Set or remove pins\".", true)
				else:
					exec({"cmd": "feature.edit", "feature": _shown, "places": now})
		"pin_set":
			part._start_pins(_shown)
		"pin_new":
			var made: int = part.pins.feature_of(_shown)
			part.sel.clear()
			part._pulled = _shown
			part._start_pins(made)
		"keep":
			var sides := PartEditor.KEEP.keys()
			exec({"cmd": "feature.edit", "feature": _shown, "keep": sides[(sides.find(_feature(_shown).get("keep", "both")) + 1) % 3]})
		"reload":
			_read_again(_shown)
		"pvar":
			var part_id := _shown
			for v: Dictionary in _feature(part_id).get("part_vars", []):
				if v["name"] == a:
					ask_live("Value of %s in %s" % [a, _feature(part_id)["name"]], str(v["expr"]) if v["changed"] else U.num(float(v["value"])), func(e: String) -> Dictionary: return {"cmd": "feature.edit", "feature": part_id, "set": {a: e}}, Keypad.VARIABLE)
		"pback":   # The value of the saved part again
			exec({"cmd": "feature.edit", "feature": _shown, "set": {a: ""}})
		"repair":
			_repair_mesh(_shown)
		"bname":
			var bid := int(a)
			ask("Name of the solid", part.solid_name(bid).replace(" ", "_"), func(n: String) -> void: exec({"cmd": "solid.set", "body": bid, "name": n}), "", Callable(), true)
		"bcolor":
			_shown = int(a)
			_show_table("colors", false)
		"color":
			var c: Color = PartEditor.COLORS[a]
			exec({"cmd": "solid.set", "body": _shown, "color": "" if c == PartEditor.SOLID_COLOR else "#" + c.to_html(false)})
			_show_table("solids", false)
		"bmaterial":
			_shown = int(a)
			_show_table("materials", false)
		"material":
			exec({"cmd": "solid.set", "body": _shown, "material": a, "density": Weight.MATERIALS.get(a, 0.0)})
			_show_table("solids", false)
		"density":
			var bid := _shown
			var look: Dictionary = part.look(bid)
			ask("Density in g/cm\u00b3", U.num(Weight.density(look), 3) if Weight.density(look) > 0.0 else "1.24", func(e: String) -> void:
				var v: Dictionary = cad.exec({"cmd": "eval", "expr": e})
				if not v.get("ok", false) or float(v["value"]) <= 0.0 or float(v["value"]) > 100.0:
					toast("Type a density from 0 to 100 g/cm\u00b3.", true)
					return
				var name_: String = look.get("material", "")
				exec({"cmd": "solid.set", "body": bid, "density": float(v["value"]), "material": name_ if name_ != "" else Weight.OWN}), "")
		"weight":
			action("weight")
			_show_table("solids", false)
		"joint":
			joint.pressed(a)
		"plate":
			plate.pressed(a)
		"plate_use":
			plate.use = not plate.use
			_show_table("exports", false)
		"print_plate":
			table.visible = false
			action("print_plate")
		"fit_pair":
			fits.choose(int(a))
		"fit_gap":
			ask("Smallest permitted gap. 0: not used", U.pad_value("0.2" if fits._gap() <= 0.0 else fits.gap, "mm"), func(e: String) -> void:
				var v: Dictionary = cad.exec({"cmd": "eval", "expr": e})
				if not v.get("ok", false) or float(v["value"]) < 0.0 or float(v["value"]) > 100.0:
					toast("Type a distance from 0 to %s." % U.length(100.0), true)
					return
				fits.gap = e)
		"fit_stop":
			fits.stop()
		"fit_again":
			fits.again()
		"fit_end":
			fits.end()
			table.visible = false
		"thin_go":
			thin.choose(int(a))
		"thin_limit":
			ask("Smallest permitted wall", U.pad_value(thin.limit, "mm"), func(e: String) -> void:
				var v: Dictionary = cad.exec({"cmd": "eval", "expr": e})
				if not v.get("ok", false) or float(v["value"]) < 0.01 or float(v["value"]) > 100.0:
					toast("Type a thickness from %s to %s." % [U.length(0.01), U.length(100.0)], true)
					return
				thin.limit = e)
		"thin_stop":
			thin.stop()
		"thin_again":
			thin.again()
		"thin_end":
			thin.end()
			table.visible = false
		"bhide":
			if part.is_hidden(int(a)):
				exec({"cmd": "solid.set", "body": int(a), "hidden": false})
			else:
				part.hide_solids([int(a)] as Array[int])
		"bonly":
			exec({"cmd": "solid.show", "body": int(a)})
		"bshow":
			exec({"cmd": "solid.show"})
		"bprint":
			exec({"cmd": "solid.set", "body": int(a), "print_face": 0})
		"bside":
			part.action("print_side")
			_show_table(_table_kind, false)
		"solids":
			_show_table("solids", false)
		"supports":
			part.action("supports")
			_show_table(_table_kind, false)
		"learn":
			start_lesson(a)
		"full_face":   # With a length, the thread does not use the full face.
			var tid := _shown
			if str(_feature(tid).get("length", "")) != "":
				exec({"cmd": "feature.edit", "feature": tid, "length": ""})
			else:
				ask(SIZES["length"], U.start_value("10", "mm"), func(e: String) -> void: exec({"cmd": "feature.edit", "feature": tid, "length": e}))
		"full_path":   # With a distance, the copies do not use the full path.
			var pid := _shown
			if str(_feature(pid).get("step", "")) != "":
				exec({"cmd": "feature.edit", "feature": pid, "step": ""})
			else:
				ask(SIZES["step"], U.start_value("10", "mm"), func(e: String) -> void: exec({"cmd": "feature.edit", "feature": pid, "step": e}))
		"option":
			var now: bool = _feature(_shown).get(a, false)
			var cmd := {"cmd": "feature.edit", "feature": _shown, a: not now}
			if a == "through" and now and _feature(_shown).get("type") == "fill":
				var fill_id := _shown
				ask("Depth. Minus: raised shapes", U.start_value("2", "mm"), func(e: String) -> void: exec({"cmd": "feature.edit", "feature": fill_id, "depth": e}))
			elif a == "through" and now and str(_feature(_shown).get("length", "")) == "":
				ask("Length", U.start_value("10", "mm"), func(e: String) -> void:
					cmd["length"] = e
					exec(cmd))
			else:
				exec(cmd)
		"sizes":
			_shown = int(a)
			_show_table("feature", false)
		"history":
			_show_table("history", false)
		"solid":
			table.visible = false
			part.change_elements(_shown, "edit_body")
		"shapes":
			table.visible = false
			part.change_areas(_shown)
		"base_point":
			table.visible = false
			part.change_base(_shown)
		"elements":
			table.visible = false
			part.change_elements(_shown)
		"wall":
			var wid := _shown
			if _feature(wid).has("thin"):
				exec({"cmd": "feature.edit", "feature": wid, "thin": ""})
			else:
				ask_live(SIZES["thin"], U.start_value("2", "mm"), func(e: String) -> Dictionary: return {"cmd": "feature.edit", "feature": wid, "thin": e})
		"chamfer_type":   # The shape stays the same until the user changes the new value.
			var bevel := _feature(_shown)
			exec([{"cmd": "feature.edit", "feature": _shown, "radius2": str(bevel.get("radius", "2"))}, {"cmd": "feature.edit", "feature": _shown, "angle": "45"}, {"cmd": "feature.edit", "feature": _shown, "angle": ""}][_chamfer_type(bevel)])
		"section_up", "section_off":
			var parts := PartEditor.sections(_feature(_shown))
			var part_: int = parts.pop_at(int(a))
			if k == "section_up":
				parts.insert(int(a) - 1, part_)
			exec({"cmd": "feature.edit", "feature": _shown, "sketches": parts})
		"orientation":   # Only a shape that turns with the path can have a twist.
			var turns: Array = PartEditor.TURNS.keys()
			var next: String = turns[(turns.find(_feature(_shown).get("orientation", "path")) + 1) % turns.size()]
			exec({"cmd": "feature.edit", "feature": _shown, "orientation": next}.merged({"twist": ""} if next != "path" and _feature(_shown).has("twist") else {}))
		"wall_side":
			var sides := ["both", "one", "other"]
			exec({"cmd": "feature.edit", "feature": _shown, "thin_side": sides[(sides.find(_feature(_shown).get("thin_side", "both")) + 1) % 3]})
		"plane_axis":
			exec({"cmd": "feature.edit", "feature": _shown, "angle": _feature(_shown).get("angle", "0"), "axis": "Y" if _feature(_shown).get("axis", "X") == "X" else "X"})
		"plane_turn":
			exec({"cmd": "sketch.set_plane", "sketch": _shown, "turn": (int(_feature(_shown).get("turn", 0)) + 90) % 360})
		"plane_over":
			exec({"cmd": "sketch.set_plane", "sketch": _shown, "over": not _feature(_shown).get("over", false)})
		"release":
			exec({"cmd": "sketch.release", "sketch": _shown})
		"plane_tool":
			table.visible = false
			part.cancel()
			part.select_sketch(_shown)
			action(a)
		"copy":
			part.copy(a, [_shown] as Array[int])
		"edit":
			table.visible = false
			part.open_sketch(int(a))
		"hide":
			exec({"cmd": "feature.suppress", "feature": int(a), "on": not _feature(int(a)).get("suppressed", false)})
		"kill":
			# If other features use this feature, the user must push the button two times.
			var again := _kill == int(a) and _toast_t > 0.0
			_kill = int(a)
			var r := exec({"cmd": "feature.delete", "feature": int(a), "with_dependents": again}, true)
			if r.get("ok", false):
				_kill = 0
				toast("Delete: complete. Push X to undo.")
			else:
				toast(str(r.get("error", "")).trim_suffix(".") + ". Push Delete again to delete all of them.", true)
		"mark_up", "mark_down", "mark_here", "mark_end":
			_move_marker(k)
		"up", "down":
			_move_feature(int(a), k == "up")
		"save":   # Also while a scan is open. The action is then for the scan.
			_save()
		"save_as":
			_ask_save(_new_name())
		"mesh_edit":
			_edit_mesh(int(a))
		"mesh_from":
			if _solid_for_mesh() != 0:
				_sculpt(mesh.start_from.bind(_solid_for_mesh()))
		"mesh_new":
			table.visible = false
			ask("Size of the mesh", U.start_value("20", "mm"), func(e: String) -> void:
				var v := float(cad.exec({"cmd": "eval", "expr": e}).get("value", 0.0))
				if v > 0.0:
					_sculpt(mesh.start.bind(MeshEditor.SHAPES[a], v))
				else:
					toast("The value must be more than 0.", true))
		"mesh_level":
			MeshEditor.set_smooth(self, _shown, (int(_feature(_shown).get("smooth", 0)) + 1) % 4)
		"clay_edit", "clay_how", "clay_hide", "clay_kill", "clay_name":
			_on_clay_row(k, int(a))
		"final_part":
			table.visible = false
			action("final_part")
		"files":
			_show_table("files", false)
		"file":
			_shown_file = a
			_show_table("file", false)
		"fsend":
			_send_files([_shown_file + ".vrcad"])
		"pick":
			_pick_file()
		"frename":
			var from := _shown_file
			_ask_file_name("New name", from, from, func(n: String) -> void: _rename_file(from, n))
		"fcopy":
			var from := _shown_file
			_ask_file_name("Name of the copy", _free_name(from), "", func(n: String) -> void: _copy_file(from, n))
		"fdelete":
			var n := _shown_file
			message("Delete the file", "The app deletes the part \"%s\" from the headset. Undo cannot bring it back." % n,
				[["Do not delete", func() -> void: _show_table("files", false)], ["Delete", func() -> void: _delete_file(n), Color("7a2f3a")]])
		"scan_file":
			_shown_file = a
			_show_table("scan_file", false)
		"srename":
			_ask_scan_name(_shown_file, _shown_file.get_basename())
		"sdelete":
			var n := _shown_file
			message("Delete the file", "The app deletes the scan \"%s\" from the headset. Undo cannot bring it back." % n,
				[["Do not delete", func() -> void: _show_table("files", false)], ["Delete", func() -> void: _delete_scan(n), Color("7a2f3a")]])
		"answer":
			table.visible = false
			(_message["buttons"][int(a)][1] as Callable).call()
		"scan_show":
			scan.shown = not scan.shown
			if scan.shown:
				view.least = 0.0002
				link_scan()
			_show_table("history", false)
		"scan_drop":
			exec({"cmd": "scan.set", "file": ""})
		"scan_edit":
			if active != 0:
				toast("Complete the sketch first.", true)
			else:
				mesh.finish()
				clay.finish()
				part.cancel()
				section.stop()
				table.visible = false
				view.least = 0.0002
				scan.resume()
				_mode_changed()
		"scan":
			open_scan(ProjectSettings.globalize_path(files_dir.path_join(a)))
		"open", "clear" when not _leave_mode():
			pass
		"open":
			_ask_changes(func() -> void: _open_part(a))
		"imports", "exports":
			_show_table(k)
		"pic":
			_change_picture(a)
		"pic_strength":
			exec({"cmd": "picture.set", "strength": a.to_float() / 100.0})
		"import":
			_import(a)
		"export":
			_export(a)
		"which":
			_which = posmod(_which_now() + 1, 3)
			if _which == 1 and _selected_body() == 0:
				_which = 2
			_show_table("exports", false)
		"clear":
			_ask_changes(_new_part)

# --- Voice ---

func _voice(dt: float) -> void:
	if voice == null:
		return
	if off.trigger_down:   # If voice is not available, the module gives the reason with the signal "failed".
		_talk = true
		_field = VoiceFields.find(self)   # The pointer can move while the user speaks.
		voice.start_listening(VoiceFields.mode(keypad, _field))
	elif _talk and not off.trigger_held:
		_talk = false
		voice.stop_listening()
	_bar.visible = _listening
	if _listening:
		# The bar below the message shows the volume of the microphone.
		var b := _prompt.global_basis.orthonormalized()
		var at := _prompt.global_position - b.y * 0.035
		_bar.global_transform = Transform3D(b.scaled_local(Vector3(0.02 + 0.2 * _level, 1, 1)), at)
		_toast_t = maxf(_toast_t, dt * 2.0)

## The microphone needs a short time to start. Tell the user to speak only when it is ready.
func _on_listening(on: bool) -> void:
	_listening = on
	_level = 0.0
	if on:
		toast("Speak now.")
		tick(0.5, 0.05)

func _on_voice(mode: String, text: String, value: Variant) -> void:
	if mode == "value":   # The number pad is open.
		if keypad.blocks() and not keypad.name_mode:
			match str(value["id"]):
				"cancel":
					keypad.key("cancel")
				"ok":
					var title: String = keypad.title
					if not keypad.accepts():
						toast("The value for \"%s\" is not correct. Say it again." % title, true)
					keypad.key("ok")
				_:
					keypad.enter(value["expr"], true)
		return
	if mode == "size" and value["id"] == "value":
		if VoiceFields.use(keypad, _field, value["expr"]):
			toast("\"%s\"%s" % [text, ". Say \"okay\", or push OK." if keypad.blocks() or keypad.visible and keypad.confirm else ""])
		elif not _field.is_valid():   # If not, the tool told the reason.
			toast("There is no number to change now.", true)
		return
	if not mode in ["command", "size"]:
		if keypad.visible:
			if keypad.free:   # The voice module gives a name, such as "part_two".
				text = text.replace("_", " ")
				text = text.left(1).to_upper() + text.substr(1)
			keypad.enter(text, true)
		return
	var v: Dictionary = value if value is Dictionary else {"id": _phrases().get(text.to_lower(), "")}
	voice_command(text, str(v.get("id", "")), str(v.get("name", "")), str(v.get("expr", "")), str(v.get("expr2", "")))

## A spoken command does the same as a selection on the wheel. expr is the size, if the user said one.
func voice_command(text: String, id: String, name_: String, expr: String, expr2: String = "") -> void:
	if keypad.visible and keypad.optional:
		if id == "ok" or (id == "dimension" and expr != ""):   # "okay", or "size twenty"
			if expr != "":
				keypad.enter(expr, true)
			toast("\"%s\"" % text)
			keypad.key("ok")
			return
		if id == "cancel" and keypad.confirm:
			keypad.cancel()
			return
	match id:
		"":
			toast("No command agrees with \"%s\". \"Help\", then \"Tools\" shows the names." % text, true)
			return
		"var.set":   # The module can hear a wrong value. Thus the user must accept it.
			offer("Set %s? Say \"okay\", or push OK." % name_, expr, func(e: String) -> void:
				if exec({"cmd": "var.set", "name": name_, "expr": e}).get("ok", false):
					toast("%s = %s" % [name_, e]), Keypad.VARIABLE, true)
			return
		"ok":
			if active != 0:
				sketch.next()
			elif mesh.active:
				mesh.accept()
			elif added_mode() == null:
				part.next()
		"cancel":
			_back(main.grip.origin)
		"unlock_view", "lock_view":
			if view.locked != (id == "lock_view"):
				_toggle_lock()
		_ when added_mode() != null:
			_toast_t = 0.0
			action(id)
			if mesh.active and expr != "" and not keypad.blocks():   # For example "extrude ten"
				mesh.size(float(cad.exec({"cmd": "eval", "expr": U.pad_input(expr, "mm") if id in ["mesh_extrude", "mesh_inset", "mesh_bevel"] else expr}).get("value", 0.0)))
			if expr != "" and keypad.blocks():   # The tool asks for its size immediately.
				keypad.enter(expr, true)
				keypad.key("ok")
		_:
			if not Actions.LIST.has(id):
				toast("No command agrees with \"%s\"." % text, true)
				return
			_toast_t = 0.0
			var uses := true
			if active == 0:
				uses = PartEditor.STEPS.get(id, []).any(func(k: String) -> bool: return k == "pull" or PartEditor.ASK.has(k)) or id in ["move_faces", "split", "taper", "lid"]
				part.spoken = expr if uses else ""
				part.spoken2 = expr2 if uses else ""
				action(id)
			else:
				action(id)
				if expr != "" and id == "dimension" and not sketch._dim.is_empty():
					sketch._ask_distance("distance", sketch._dim)
				if expr != "" and keypad.blocks():   # The tool asks for its size immediately.
					keypad.enter(expr, true)
					keypad.key("ok")
				elif sketch.tool == id and (SketchEditor.SPOKEN_SIZE.has(id) or id in SketchEditor.CORNERS):
					sketch.spoken = U.pad_input(expr, "mm")
					sketch.spoken2 = U.pad_input(expr2, "mm")
				else:
					uses = false
			if expr != "" and not uses:
				toast("%s does not use the spoken size now." % Actions.label(id), true)
	if _toast_t <= 0.0:
		toast("\"%s\"" % text)

# --- Each frame ---

func _notification(what: int) -> void:
	if what in [NOTIFICATION_APPLICATION_RESUMED, NOTIFICATION_APPLICATION_FOCUS_IN]:
		transfer.resumed()
	if scan != null and what in [NOTIFICATION_APPLICATION_PAUSED, NOTIFICATION_APPLICATION_FOCUS_OUT]:
		scan.keep_copy()
		clay.keep_copy()

func _process(dt: float) -> void:
	if cad == null:
		return
	if not simulated:
		_read_controllers(dt)
	if not simulated:
		_follow_posture(dt)
	if not _placed and (simulated or _here):
		_placed = true
		view.pos = head.origin + Vector3(0, -view.low - 0.1, 0) + (-head.basis.z * Vector3(1, 0, 1)).normalized() * view.near
		view.apply()
		if help.visible:
			_place_panel(help, 0.6, 0.0, -0.08)
		if table.visible:
			_place_panel(table, 0.58, 0.0, -0.1)
	if _placed and _warm_n > 0:
		_warm_n -= 1
		_warm.visible = _warm_n > 0
	var t := Time.get_ticks_usec()
	frame(dt)
	frame_times.update(dt, (Time.get_ticks_usec() - t) / 1000.0)

## At the start, after a reset of the view by the headset, and when the user holds the menu button, the front is where the user looks.
func _follow_posture(dt: float) -> void:
	var raw: Transform3D = _cam.transform   # In the space of the headset
	var free := not (left.trigger_held or right.trigger_held or left.squeeze_held or right.squeeze_held)
	if posture.due(raw, free, dt):
		if _here:
			come_in_front()
		else:
			_turn_room()
		_here = true
	if posture.held(left.menu or right.menu, dt):
		help.visible = false   # The start of the push opened it.
		posture.soon()
		tick(0.6)
	if _here and posture.notice(raw, dt):
		toast("To put everything in front of you, hold the menu button.")
		_toast_t = 8.0

func _read_controllers(dt: float) -> void:
	head = _cam.global_transform
	for s: String in ["left", "right"]:
		var h: Hand = left if s == "left" else right
		var a: XRController3D = _nodes[s][0]
		h.valid = a.get_is_active()
		h.set_aim(a.global_transform, dt)
		h.grip = (_nodes[s][1] as Node3D).global_transform
		h.trigger = a.get_float("trigger")
		h.squeeze = a.get_float("grip")
		h.stick = a.get_vector2("primary")
		h.low = a.is_button_pressed("ax_button")
		h.high = a.is_button_pressed("by_button")
		h.click = a.is_button_pressed("primary_click")
		h.menu = a.is_button_pressed("menu_button")

## One step of the interface. The tests call this function directly.
func frame(dt: float) -> void:
	if transfer.lost(dt):
		message("There is no file from the selector", "The headset did not give the file to the app. Open the selector again. If it does not operate, connect the USB cable and copy the file to the folder of the parts: %s" % _path("").trim_prefix("/storage/emulated/0/"),
			[["Try again", _pick_file, Color("20734a")], ["Close", func() -> void: table.visible = false]])
	left.update(dt)
	right.update(dt)
	_toast_t -= dt
	var two := view.update(main, off, dt)
	_pose_hand_panel()
	if off.low_down:
		action("undo")
	if off.high_down:
		action("redo")
	if off.click_down:
		action("lock_view")
	if left.menu_down or right.menu_down:
		if help.visible:
			help.visible = false
		else:
			_open_help()
	_voice(dt)
	_wheel(dt)
	var o := main.aim.origin
	var d := -main.aim.basis.z.normalized()
	var over: Node3D = null
	var hit_at := o + d * 1.5
	for p: Node3D in [keypad, help, table, lesson, hand_panel, cube]:
		var q: Variant = null if over != null or wheel.visible else p.hit(o, d)
		if q != null:
			over = p
			hit_at = cube.at if p == cube else U.ray_plane(o, d, p.global_position, p.global_basis.z)
		if p.point(q):
			tick(0.12)
	part.marked = _marked(over)
	if main.trigger_down and over != keypad and keypad.visible and keypad.optional:
		keypad.close()
	if main.trigger_down and over != null:
		_capture = true
		if over.press():
			tick(0.5)
	if over == help and main.step.y != 0:
		help.go("previous" if main.step.y > 0 else "next")
	if over == table and main.step.y != 0 and _live.is_empty():
		table.scroll(-main.step.y)
	_live_update(dt, over != help)
	# The number pad stops the drawing tools until the user accepts or cancels it.
	var free: bool = over == null and not _capture and not wheel.visible and not keypad.blocks() and not two and (main.valid or simulated)
	if active != 0 and sketch.tool != "select":
		_last["sketch"] = sketch.tool   # The thumbstick can also change the tool.
	# The user pushed a button of the panel, such as "All edges" or "Pad", and continues without a movement of the hand.
	if over == hand_panel and active == 0 and _mode() == null and not keypad.blocks() and (main.low_down and part.listing() or main.click_down and part.want() == "pull"):
		part.next()
	if over == hand_panel and main.click_down and hand_panel.pointed() != "" and not keypad.blocks() and not (active == 0 and part.want() == "pull"):
		_favorite(hand_panel.pointed())
	if free and _repeats():
		action("again")   # The editors must not use the same push of the button.
	elif _mode() != null:
		var m: Variant = _mode()
		m.update(main, free, dt)
		if free and main.click_down:
			m.next()
	elif active != 0:
		sketch.update(main, free, dt)
	else:
		part.update(main, free)
	if added_mode() != _mode_before:
		_mode_changed()
	part.show_mode(-1 if clay.hides_part() or (added_mode() != null and added_mode() != clay) else active)
	mesh.show()
	clay.show_with(scan.active or plate.active or joint.active)
	scan.show_with(sketch.view if active != 0 else null)
	section.update()
	supports.update()
	weight.update()
	fits.update()
	thin.update()
	magnifier.update(_focus() if over == null and not wheel.visible and (main.valid or simulated) else null)
	if not main.trigger_held:
		_capture = false
	_draw_pointer(o, d, over, hit_at)
	_show_prompt(dt)
	hand_labels.update()

func _wheel(dt: float) -> void:
	var p := main.grip.origin
	if wheel.visible:
		if wheel.move(p, main.stick, dt):
			tick(0.35)
		if main.click_down:
			wheel.mark_favorite()
		if (not wheel.sticky and main.high_up) or (wheel.sticky and (main.trigger_down or main.high_up)):
			if main.trigger_down:
				_capture = true
			wheel.release(p)
			if not wheel.visible:
				_b_time = -1.0
		return
	if main.high_down:
		_b_time = 0.0
		_b_pos = p
	elif _b_time >= 0.0:
		_b_time += dt
		if main.high and (_b_time > WHEEL_TIME or p.distance_to(_b_pos) > Wheel.DEAD):
			_b_time = -1.0
			_open_wheel(_b_pos, false)
			wheel.move(p, main.stick, dt)
		elif main.high_up:
			_b_time = -1.0
			_back(p)

func _open_wheel(at: Vector3, sticky: bool) -> void:
	if keypad.blocks():
		return
	keypad.close()
	tick(0.4)
	var mode := mode_name()
	wheel.fits = editor().suggestions()
	wheel.favorites = mine._of(mode)["favorites"]
	wheel.select = "Pull the trigger to select." if sticky else "Release %s to select." % ("B" if main == right else "Y")
	wheel.open(_wheel_of(mode), mode.capitalize(), at, eye(), sticky)

func _back(p: Vector3) -> void:
	tick(0.3)
	if keypad.visible and keypad.optional and not keypad.confirm:
		keypad.close()
	if keypad.visible:
		keypad.cancel()
	elif help.visible:
		help.visible = false
	elif table.visible:
		_on_table("close")
	elif not (_mode() if _mode() != null else editor()).back():
		_open_wheel(p, true)

func _pose_hand_panel() -> void:
	hand_panel.visible = off.valid or simulated
	var g := off.grip.origin
	var at := g + Vector3.UP * 0.13 + (eye() - g).normalized() * 0.02
	hand_panel.global_transform = Transform3D(U.facing(at, eye()).scaled(Vector3.ONE * 0.95), at)
	cube.visible = hand_panel.visible and active == 0 and (added_mode() != null or not part.bodies.is_empty() or not clay.views.is_empty())
	if cube.visible:
		cube.pose(at + hand_panel.global_basis.y.normalized() * 0.135, view.turn)

## The feature that the table shows, or the feature of the row below the pointer. The model shows it in a different color.
func _marked(over: Node3D) -> int:
	if not table.visible or active != 0 or _mode() != null:
		return 0
	if _table_kind == "feature":
		return _shown
	if _table_kind != "history" or over != table or table.hover < 0 or table.hover >= table.items.size():
		return 0
	var id: String = table.items[table.hover]["id"]
	return int(id.get_slice(":", 1)) if id.contains(":") else 0

func _draw_pointer(o: Vector3, d: Vector3, over: Node3D, hit_at: Vector3) -> void:
	var show_ := (main.valid or simulated) and not wheel.visible
	_ray.visible = show_
	_dot.visible = show_ and over != null
	if not show_:
		return
	var e := hit_at if over != null else o + d * 0.25
	if over == null and active != 0 and sketch.view != null:
		var h: Variant = U.ray_plane(o, d, sketch.view.global_position, sketch.view.global_basis.z)
		if h != null and (h as Vector3).distance_to(o) < 3.0:
			e = h
	elif over == null and added_mode() != null:
		e = o + d * added_mode().reach
	elif over == null and active == 0:
		e = o + d * clampf(part.reach, 0.05, 2.0)
	var l := maxf(0.02, o.distance_to(e))
	_ray.global_transform = Transform3D(main.aim.basis.orthonormalized() * Basis.from_scale(Vector3(1, 1, l)), o + d * l * 0.5)
	_dot.global_position = e

func _show_prompt(dt: float) -> void:
	var t: String = _toast if _toast_t > 0.0 else "The app reads the file. This can take some time." if importing != 0 else (_mode() if _mode() != null else editor()).prompt()
	var bad := _toast_t > 0.0 and _toast_bad
	if _prompt.text != t:
		_prompt.text = t
	_prompt.modulate = U.C_BAD if bad else U.C_TEXT
	# This text follows the head slowly and stays above the work area. The hand panel always shows the next step.
	# Thus this text shows only messages, or the next step if the second controller is off.
	var fwd := -head.basis.z
	if absf(fwd.y) < 0.7 or not posture.changed(($XROrigin3D as Node3D).basis.inverse() * head.basis):   # After a change of the position, the text is where the user looks.
		fwd.y = 0.0
	fwd = fwd.normalized() if fwd.length() > 0.1 else Vector3.FORWARD
	var want := head.origin + fwd * 0.85 + Vector3.UP * 0.2
	var at := want if _prompt.position.distance_to(want) > 1.0 else _prompt.position.lerp(want, 1.0 - exp(-dt * 4.0))
	_prompt.global_transform = Transform3D(U.facing(at, eye()), at)
	_prompt.visible = not keypad.blocks() and (_toast_t > 0.0 or importing != 0 or not hand_panel.visible)
	var hint := "Hold B for the tools"
	if active != 0:
		var n := int(sketch.view.data.get("dof", -1))
		var c: int = (sketch.view.data.get("conflicts", []) as Array).size() + (sketch.view.data.get("redundant", []) as Array).size()
		hint = "Red constraints are in conflict. Select one and delete it." if c > 0 else "The sketch is fully constrained." if n == 0 else "Free movements: %d" % n if n > 0 else ""
	var mode := _mode()
	if added_mode() != null:
		hint = mode.hint() if mode.has_method("hint") else "Hold B for the %s tools" % mode.NAME
	elif active != 0 and sketch.tool == "select" and _last["sketch"] != "" and not hint.begins_with("Red"):
		hint += "%s Push the thumbstick in to repeat: %s." % ["" if hint == "" or hint.ends_with(".") else ".", Actions.label(_last["sketch"])]
	if mode == null and importing == 0 and cad.calculating() > SLOW:
		hint = "The app calculates the solid. Undo stops it."
	var s: Array[String] = (mode if mode != null else editor()).suggestions()
	if mode == null and active == 0 and scan.colored() and scan.can("scan_mark") and part.tool == "select" and part.sel.is_empty():
		s.insert(0, "scan_mark")
	if active == 0 and mode == null and part.listing():
		hint = "Push A to continue"
	var fact: String = part.facts() if active == 0 and mode == null else ""
	if weight.on and active == 0 and mode == null and part.tool == "select" and part.sel.is_empty():
		fact = weight.hint()
	if supports.on and active == 0 and mode == null and part.tool == "select" and (part.sel.is_empty() or part.is_print_side()):
		fact = supports.text() if fact == "" else "%s. %s" % [fact, supports.text()]
	var row := _feature(part.marked) if part.marked != 0 else {}
	if str(row.get("error", "")) != "" and _toast_t <= 0.0:
		t = "%s: %s" % [row.get("name", ""), Advice.of(row["error"])]
		bad = true
	elif fact != "":
		var made: int = part.selected_feature()
		if made != 0:
			fact = "%s. %s" % [_feature(made).get("name", ""), fact]
		t = fact if _toast_t <= 0.0 else t
	if importing != 0 and _toast_t <= 0.0:
		t = "The app reads the file. This can take some time."
		bad = false
	var flags := {"hint": hint, "lock_view": view.locked, "auto_snap": sketch.auto_snap, "solid_snap": sketch.solid_snap, "magnifier": magnifier.on,
		"no_undo": not (mode.can_undo if mode != null else state.get("can_undo", false)), "no_redo": not (mode.can_redo if mode != null else state.get("can_redo", false))}
	if int(state.get("marker", 0)) != 0 and active == 0 and mode == null:
		flags["note"] = "Later features are hidden. Open the history to show them."
	var wrong := 0
	for f: Dictionary in state.get("features", []):
		wrong += int(f.get("error", "") != "")
	if mode != null:   # These commands are for the part.
		for id: String in ["auto_snap", "solid_snap", "magnifier"] + ([] if mesh.active else ["history"]):
			flags["no_" + id] = true
	elif wrong > 0 and active == 0 and part.tool == "select":
		flags["alert"] = "1 feature has an error. Open the history." if wrong == 1 else "%d features have an error. Open the history." % wrong
	if part.is_free() and active == 0 and mode == null:
		if flags.has("alert") or flags.has("note"):   # These messages are more important than the first steps.
			s.clear()
		if _toast_t <= 0.0 and _last["part"] != "" and importing == 0:
			t += " Push A to repeat: %s." % Actions.label(_last["part"])
	lesson.update()
	var at_ := hand_panel.pointed()   # The user points to a tool of the panel.
	if at_ != "" and not bad and Actions.hint(at_) != "":
		t = "%s: %s" % [Actions.label(at_) if Actions.label(at_) != at_ else HandPanel.TOGGLES.get(at_, at_), Actions.hint(at_) if can(at_) or not at_ in mine.tools(mode_name()) else need(at_)]
	var name_ := mode_name()
	hand_panel.show_state(t, bad, s, flags, lesson.tools, mine.tools(name_).map(func(id: String) -> Dictionary: return {"id": id, "dim": not can(id), "favorite": mine.is_favorite(name_, id)}))
