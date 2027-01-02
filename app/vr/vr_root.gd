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
const ControllerCheck := preload("controller_check.gd")
const PointerGuard := preload("pointer_guard.gd")
const SmallPanel := preload("panel.gd")
const Keypad := preload("keypad.gd")
const Table := preload("table.gd")
const HandPanel := preload("hand_panel.gd")
const Advice := preload("advice.gd")
const MyTools := preload("my_tools.gd")
const Section := preload("section.gd")
const Magnifier := preload("magnifier.gd")
const Picture := preload("picture.gd")
const SketchPicture := preload("sketch_picture.gd")
const PhotoTools := preload("res://photo/photo_tools.gd")
const Transfer := preload("transfer.gd")
const Network := preload("res://net/network.gd")
const ViewCube := preload("view_cube.gd")
const Room := preload("room.gd")
const Lesson := preload("lesson.gd")
const PartOffers := preload("part_offers.gd")
const Lessons := preload("lessons.gd")
const HelpPanel := preload("help_panel.gd")
const HandLabels := preload("hand_labels.gd")
const ControllerModel := preload("controller_model.gd")
const Supports := preload("supports.gd")
const SurfaceCheck := preload("surface_check.gd")
const Weight := preload("weight.gd")
const FitCheck := preload("fit_check.gd")
const PlateEditor := preload("plate_editor.gd")
const JointEditor := preload("joint_editor.gd")
const ApartEditor := preload("apart_editor.gd")
const ThinWalls := preload("thin_walls.gd")
const StrengthTool := preload("res://strength/strength_tool.gd")
const FrameTimes := preload("frame_times.gd")
const Shaders := preload("shaders.gd")
const AppLog := preload("res://app_log.gd")
const ScanEditor := preload("res://cloud/scan_editor.gd")
const SculptEditor := preload("res://sculpt/sculpt_editor.gd")
const MeshEditor := preload("res://mesh/mesh_editor.gd")
const FillTool := preload("fill_tool.gd")
const LidTool := preload("lid_tool.gd")
const FeatureTable := preload("feature_table.gd")
const ErrorWatch := preload("error_watch.gd")
const SketchDims := preload("sketch_dims.gd")
const NextHole := preload("next_hole.gd")
const RealSize := preload("real_size.gd")
const OlderFiles := preload("older_files.gd")
const QuarterTurn := preload("quarter_turn.gd")
const Repeat := preload("repeat.gd")
const PartFiles := preload("part_files.gd")
const Exchange := preload("exchange.gd")
const Questions := preload("questions.gd")
const ModuleLinks := preload("module_links.gd")
const SolidTable := preload("solid_table.gd")
const KeptMeasures := preload("kept_measures.gd")
const NamedViews := preload("named_views.gd")
const HistoryTable := preload("history_table.gd")
const VoiceCommands := preload("voice_commands.gd")
const VoiceFields := preload("voice_fields.gd")


const WHEEL_TIME := 0.2     # Hold B for this time to open the wheel.
const FILE_TYPES := ["vrcad", "step", "stl", "3mf", "iges", "brep", "obj", "ply", "glb", "dxf", "svg"]
## These commands do not change the part.
const NO_CHANGE := ["eval", "group.begin", "group.end", "group.cancel", "save", "load", "new", "export", "edge_info", "face_info", "measure", "measure_between",
	"feature.handle", "feature.show_before", "sketch.open", "sketch.close", "sketch.snap", "sketch.guide", "mesh.read"]
## These commands also operate in each added mode, for example the scan mode.
const IN_MODES := ["lock_view", "fit_view", "true_size", "real_room", "in_front", "files", "variables", "help", "lessons"]
const SETTINGS := "user://vr_interface.cfg"

## Folder for the parts. The start scene can change it.
var files_dir := "user://parts"
const SLOW := 1.5          # Seconds. After this time, the hand panel tells the user that the app calculates.
var importing := 0          # The import feature that the core calculates now.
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
var controllers := ControllerCheck.new()   # Tells why there is no controller.
var left := Hand.new()
var right := Hand.new()
var main: Hand = right     # The hand that draws.
var off: Hand = left       # The hand that holds the model.
var sketch := SketchEditor.new()
var part := PartEditor.new()
var section := Section.new()
var supports := Supports.new()
var surface := SurfaceCheck.new()
var weight := Weight.new()
var fits := FitCheck.new()
var joint := JointEditor.new()   # Hinges and slides. It is an added mode.
var apart := ApartEditor.new()   # Solids apart. It is an added mode.
var plate := PlateEditor.new()   # The print plate. It is an added mode.
var thin := ThinWalls.new()
var strength := StrengthTool.new()
var magnifier := Magnifier.new()
var wheel := Wheel.new()
var keypad := Keypad.new()
var table := Table.new()
var feature_table := FeatureTable.new()
var sketch_dims := SketchDims.new()
var next_hole := NextHole.new()
var real_size := RealSize.new()
var older := OlderFiles.new()
var quarter_turn := QuarterTurn.new()
var _undo_held := Repeat.new()
var _redo_held := Repeat.new()
var errors := ErrorWatch.new()
var part_files := PartFiles.new()
var exchange := Exchange.new()
var network := Network.new()     # Files from a different computer
var questions := Questions.new()
var links := ModuleLinks.new()
var solid_table := SolidTable.new()
var kept := KeptMeasures.new()      # The measurements in the part
var named_views := NamedViews.new()
var history_table := HistoryTable.new()
var spoken := VoiceCommands.new()
var help := HelpPanel.new()
var lesson := Lesson.new()
var lessons_done: Array = []
var last_gap := "0"          # The gap of the last "Subtract"
var room := Room.new()
var hand_panel := HandPanel.new()
var _models: Array[ControllerModel] = []   # Left, right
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
var guard := PointerGuard.new()   # A panel does not take the pointer from a tool that operates.
var _gripped := false
var _capture := false      # A panel took this trigger pull.
var _table_kind := ""
# The tables. Each function is in the file that owns the data, and gives [title, rows, the buttons at the bottom].
var _tables := {
	"variables": questions.variable_rows,
	"history": history_table.history_rows,
	"solids": solid_table.solid_rows,
	"measurements": kept.rows,
	"views": named_views.rows,
	"colors": solid_table.color_rows,
	"materials": solid_table.material_rows,
	"screws": feature_table.screw_rows,
	"files": part_files.files_rows,
	"exports": exchange.export_rows,
	"file": part_files.file_rows,
	"older": older.rows,
	"scan_file": part_files.scan_file_rows,
	"new_mesh": links.mesh_rows,
	"message": questions.message_rows,
	"imports": exchange.import_rows.bind("imports"),
	"parts": exchange.import_rows.bind("parts"),
	"network": network.rows,
	"share": network.share.rows,
	"server": network.servers.server_rows,
	"folder": network.servers.folder_rows,
	"feature": feature_table.feature_rows,
	"fits": fits.fit_rows,
	"thin": thin.thin_rows,
	"snaps": sketch.snaps.rows,
	"sizes": sketch.sizes.rows,
	"strength": strength.rows,
}
# The objects with buttons in the tables: BUTTONS has the first part of the id, and press() has the function.
var _owners: Array = [feature_table, sketch_dims, next_hole, real_size, quarter_turn, part_files, older, exchange, network, network.servers, network.share, questions, links, solid_table, kept, named_views, history_table, fits, thin, sketch.snaps, sketch.sizes, strength]
var pictures := SketchPicture.new()   # On the planes of the sketches
var photo := PhotoTools.new()         # Measures in these pictures, and has the table "Picture"
var transfer := Transfer.new()   # Files from and to the folder Download
var _bar: MeshInstance3D
var _placed := false
var _frame_at := 0         # Time of the last frame in microseconds. 0: the app was not active.
var _here := false         # The headset gave the position of the head, and the room is around the user.
var _warm: Node3D          # Refer to Shaders.warm()
var _warm_n := 3           # Frames with these materials
var _shown := 0            # Feature in the table of sizes.
var _depth := 0            # Number of open groups.
var modes: Array = [mesh, clay, scan]  # The added modes. docs/INTERFACE.md has the functions that a mode needs. add_mode() adds one.
var mine := MyTools.new()
var _mode_before: Variant = null   # The added mode of the last frame
var _last := {"part": "", "sketch": ""}   # Last tool, for "again".

func setup(cad_node: Node, voice_node: Node = null) -> void:
	cad = cad_node
	voice = voice_node
	_build()
	cad.connect("state_changed", _on_state)
	cad.connect("model_changed", _on_model)
	if not simulated:
		spoken.training.read()
	if voice != null:
		voice.connect("result", spoken._on_voice)
		voice.connect("partial", func(t: String) -> void: toast("\"%s\"" % t))
		voice.connect("failed", spoken._on_failed)
		if voice.has_signal("listening_changed"):
			voice.connect("listening_changed", spoken._on_listening)
		if voice.has_signal("level"):
			voice.connect("level", func(v: float) -> void: spoken._level = v)
		if "auto_stop" in voice:   # The user holds the trigger, so a pause must not stop the microphone.
			voice.auto_stop = false
		if voice.has_method("set_commands"):
			voice.set_commands(spoken._phrases())
	_on_state(cad.get_state())
	part.load_bodies(state.get("bodies", []))
	var c := ConfigFile.new()
	var first := c.load(SETTINGS) != OK
	U.inches = bool(c.get_value("units", "inches", false))
	help.inches = U.inches
	if not simulated:
		sketch.snaps.read(c)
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
	sketch.snaps.ui = self
	sketch.model.ui = self
	sketch.complete.ui = self
	sketch.sizes.ui = self
	sketch.free_pull.ui = self
	sketch.touch.ui = self
	sketch.many.ui = self
	sketch.guides.ui = self
	part.ui = self
	feature_table.ui = self
	sketch_dims.ui = self
	next_hole.ui = self
	real_size.ui = self
	errors.ui = self
	part_files.ui = self
	part_files.slow.ui = self
	older.ui = self
	quarter_turn.ui = self
	exchange.ui = self
	network.ui = self
	network.setup()
	questions.ui = self
	links.ui = self
	solid_table.ui = self
	named_views.ui = self
	history_table.ui = self
	spoken.ui = self
	part.setup()
	section.ui = self
	section.setup()
	surface.ui = self
	supports.ui = self
	supports.setup()
	weight.ui = self
	weight.setup()
	kept.ui = self
	kept.setup()
	fits.ui = self
	fits.setup()
	plate.ui = self
	plate.setup()
	add_mode(plate)
	joint.ui = self
	joint.setup()
	add_mode(joint)
	apart.ui = self
	apart.setup()
	add_mode(apart)
	thin.ui = self
	thin.setup()
	strength.ui = self
	strength.setup()
	magnifier.ui = self
	magnifier.setup()
	_cam = $XROrigin3D/XRCamera3D
	var xr := XRServer.find_interface("OpenXR")
	if xr != null and xr.has_signal("pose_recentered"):   # The user held the Meta button.
		xr.connect("pose_recentered", posture.reset)
	for s: String in ["left", "right"]:
		_nodes[s] = [get_node("XROrigin3D/%sAim" % s.capitalize()), get_node("XROrigin3D/%sGrip" % s.capitalize())]
		var m := ControllerModel.new()
		m.setup(s == "left")
		_nodes[s][1].add_child(m)
		_models.append(m)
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
	keypad.check = questions._check
	keypad.wants_variable.connect(questions._variable_for_pad)
	add_child(cube)
	cube.chosen.connect(show_side)
	table.pressed.connect(_on_table)
	table.picture = part_files._picture_of
	pictures.ui = self
	photo.ui = self
	add_child(part_files._picture)
	hand_panel.pressed.connect(_on_hand_panel)
	hand_panel.set_priority(40)
	help.set_priority(55)   # In front of a table, because the help also gets the pointer first.
	help.pressed.connect(_on_help)
	lesson.ui = self
	room.ui = self
	lesson.pressed.connect(func(id: String) -> void:
		if id == "skip":
			lesson.skip()
		elif id == "lessons":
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
	controllers.ui = self
	scan.ui = self
	clay.ui = self
	mesh.ui = self
	hand_labels.setup()
	frame_times.ui = self
	frame_times.setup()
	_warm = Shaders.warm()
	_warm.position = Vector3(0, 0, -0.5)
	_cam.add_child(_warm)
	var small := SmallPanel.new()   # The first panel is slow also.
	small.items = [{"rect": Rect2(0, 0, 90, 90), "text": "A", "icon": Actions.LIST["circle"]["icon"], "mark": true}]
	small.setup(Vector2(100, 100))
	small.scale = Vector3.ONE * 0.001
	small.visible = true
	_warm.add_child(small)
	part_files._picture.prepare()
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
	if r.get("ok", false) and not c in NO_CHANGE and not part_files._dirty:
		part_files._dirty = true
		if table.visible and _table_kind == "files":
			_show_table("files", false)
	if not cmd.has("live") and c != "eval" and c != "group.begin" and (_depth == 0 or c in ["group.end", "group.cancel"]):
		sync()
	if active != 0 and r.has("with"):
		sketch.view.show_against(r["with"])
		sketch._dirty = true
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
	_toast_t = clampf(_toast.length() * 0.06, 4.0 if bad else 2.0, 9.0 if bad else 6.0)   # The user must have the time to read it.

func tick(power: float, time: float = 0.02) -> void:
	if not simulated:
		(_nodes["right" if main == right else "left"][0] as XRController3D).trigger_haptic_pulse("haptic", 0.0, power, time, 0.0)

func ask(title: String, value: String, done: Callable, unit: String = "mm", cancel: Callable = Callable(), name_: bool = false) -> void:
	questions.ask(title, value, done, unit, cancel, name_)

## Opens the letter pad for a text with all characters.
func ask_text(title: String, value: String, done: Callable, cancel: Callable = Callable()) -> void:
	questions.ask_text(title, value, done, cancel)

## Opens the number pad for a value that the model shows before OK. make gives the command for a value.
## The full change is one undo step. Cancel brings the old value back.
func ask_live(title: String, value: String, make: Callable, unit: String = "mm") -> void:
	questions.ask_live(title, value, make, unit)


## Opens the number pad at the side of the work area. The user can ignore it: the next pull of the trigger closes it.
func offer(title: String, value: String, done: Callable, unit: String = "mm", confirm: bool = false) -> void:
	questions.offer(title, value, done, unit, confirm)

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

## The mode and what the user sees now, for the log
func shown() -> String:
	var out := PackedStringArray([mode_name()])
	var all := {"wheel": wheel, "number pad": keypad, "help": help, "table " + _table_kind: table, "lesson": lesson}
	for n: String in all:
		if all[n].visible:
			out.append(n)
	if hand_labels.showing():
		out.append("button texts")
	return ", ".join(out)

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
	elif not (active != 0 and added_mode() == null and sketch.tool == "select" and sketch.many.remove(id)):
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

## Closes the sketch if this tool of the part can use it immediately, for example "Pad" for a closed shape.
func finish_for(id: String) -> void:
	if active != 0 and added_mode() == null and id in PartOffers.after_sketch(sketch.view, true):
		action("finish_sketch")

func action(id: String) -> void:
	spoken.training.used(id)
	finish_for(id)
	tick(0.5)
	sketch.drop()   # A command during a pull is a different undo step.
	part.drop()
	if not _toast_bad:   # The user must see the text of the new tool.
		_toast_t = 0.0
	# A new command stops the number pad, because its value is for the last command.
	if keypad.visible and not id in ["lock_view", "auto_snap", "solid_snap", "model_lines", "fit_view", "magnifier", "true_size", "real_room", "in_front"] and not ViewCube.SIDES.has(id):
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
		"show_error":
			errors.open()
		"undo", "redo":
			mesh.stop()
			if not _has_step(id):
				var k: Array = hand_labels._names(off)   # The two buttons are near each other.
				toast("There is nothing to redo. %s: undo" % k[0] if id == "redo" else "There is nothing to undo.", true)
				AppLog.write("There is nothing to %s" % id)
				return
			var was := part_files._signature()
			if exec({"cmd": id}).get("ok", false):
				# After Undo, the removed step is the next Redo step. After Redo, it is the next Undo step.
				var what := str(cad.get_state().get("redo_name" if id == "undo" else "undo_name", ""))
				toast("%s: %s" % [Actions.label(id), what if what != "" else "complete."])
				part_files._follow_switch(id == "undo", was)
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
			_save_settings()
		"solid_snap":
			sketch.solid_snap = not sketch.solid_snap
			toast("The snap finds the edges of the solid." if sketch.solid_snap else "The snap finds only the sketch.")
			_save_settings()
		"snap_types":
			_show_table("snaps")
		"model_lines":
			sketch.model.toggle()
		_ when sketch.snaps.TYPES.has(id):
			sketch.snaps.toggle(id)
		"sculpture":
			links._ask_sculpture()
		"edit_mesh":
			links._ask_mesh()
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
		"history", "find_feature":
			history_table.find = ""
			history_table.only_bad = false
			_show_table("history")
			if id == "find_feature":
				history_table.press("find", "")
		"files", "open_part":
			_show_table("files")
		"solids":
			if part.bodies.is_empty():
				toast("Make a solid first.", true)
			else:
				_show_table("solids")
		"measurements":
			_show_table("measurements")
		"keep_measure":
			if not part.can("keep_measure"):
				toast("Start \"Measure\" and set two ends first.", true)
			elif kept.keep(part.picks).get("ok", false):
				part.picks.clear()
		"named_views":
			if active != 0:
				toast("Complete the sketch first.", true)
			else:
				_show_table("views")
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
				var picked: Dictionary = part.sel[0] if part.sel.size() == 1 else {}
				part.cancel()
				joint.start(picked)
		"apart":
			if active != 0:
				toast("Complete the sketch first.", true)
			elif weight.solids().size() < 2:
				toast("Two visible solids are necessary. Make a second solid, or select \"Show all solids\".", true)
			else:
				part.cancel()
				apart.start()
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
		"strength":
			if active != 0:
				toast("Complete the sketch first.", true)
			elif strength.solids().is_empty():
				toast("Make a solid first, or show a hidden one.", true)
			elif strength.find_body() == 0:
				toast("Select a face of the solid first.", true)
			else:
				surface.on = false   # Its colors replace the colors of the stress.
				strength.start()
				_show_table("strength")
		"import":
			_show_table("imports")
		"save":
			part_files._save()
		"save_as":
			part_files.ask_save_as()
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
				var picked: Array = part.sel.duplicate()
				part.cancel()
				section.toggle(picked)
		"surface_check":
			if active != 0:
				toast("Complete the sketch first.", true)
			else:
				part.cancel()
				surface.toggle()
				toast("%s. Push \"Type of colors\" for curvature or angle." % surface.NAMES[surface.kind] if surface.on else "The surfaces have their normal color.")
		"surface_type", "surface_way", "surface_angle":
			if active != 0 or not surface.on:
				toast("Start \"Examine surface\" in the part first.", true)
			elif id == "surface_type":
				toast("%s." % surface.next())
			elif id == "surface_way":
				var d: Variant = part.flat_normal()
				if d == null:
					toast("Select one flat face first. Its direction is then the direction for the angle.", true)
				else:
					surface.way = d
					surface.kind = surface.ANGLE
					part.sel.clear()
			else:
				ask("Smallest angle to the direction", U.num(surface.limit), func(e: String) -> void:
					var r: Dictionary = cad.exec({"cmd": "eval", "expr": e})
					if r.get("ok", false) and float(r["value"]) >= 0.0 and float(r["value"]) < 90.0:
						surface.limit = float(r["value"])
						surface.kind = surface.ANGLE
					else:
						toast("Type an angle from 0 to 90 degrees.", true), "\u00b0")
		"section_type", "section_move", "section_flat", "section_whole":
			if active != 0 or not section.on:
				toast("Start \"Section view\" in the part first.", true)
			elif id == "section_type":
				toast("%s." % section.next())
			elif id == "section_move":
				part.cancel()
				section.move()
			elif id == "section_flat":
				show_side(section.normal)
			elif part.selected_solids().is_empty():
				toast("Select a face of a solid first.", true)
			else:
				section.toggle_whole(part.selected_solids())
				part.sel.clear()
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
				questions._make_variable()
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
			if active != 0 and (SketchEditor.DRAW.has(id) or SketchEditor.HOW.has(id) or id in ["select", "select_all", "delete", "construction", "offset", "connect_ends", "complete_sketch", "sketch_sizes", "free_pull", "edit_text", "center_shapes", "reference"] or id.begins_with("size_")):
				if not id in ["select", "select_all", "delete", "connect_ends", "complete_sketch", "sketch_sizes", "free_pull", "edit_text", "center_shapes", "reference"] and not id.begins_with("size_"):
					_last["sketch"] = id
				sketch.action(id)
			elif active == 0 and (PartEditor.STEPS.has(id) and not PartEditor.TITLES.has(id) or id in ["select", "delete", "second_row", "edit_sketch", "edit_feature", "hide_feature", "copy_feature", "smooth_edges", "same_edges", "all_edges", "taper", "to_next", "hide_solid", "only_solid", "show_solids", "print_side", "supports", "support_limit", "datum_solid", "show_datums"]):
				if PartEditor.STEPS.has(id) and not id in ["edit_edges", "edit_faces", "edit_body", "edit_sections", "edit_path", "edit_points", "edit_refs", "leave_out", "areas"]:
					_last["part"] = id
				part.action(id)
			else:
				toast("This command is for a sketch. Open a sketch first." if active == 0 else "Complete the sketch first.", true)

## True if Undo or Redo ("undo" or "redo") has one more step.
func _has_step(id: String) -> bool:
	var m: Object = _mode()
	return m.get("can_" + id) == true if m != null else state.get("can_" + id, false)

## In an added mode, Undo and Redo change the data of the mode, not the part.
func _mode_action(m: Object, id: String) -> void:
	if id == "undo" or id == "redo":
		if m.undo() if id == "undo" else m.redo():
			toast("%s: complete." % Actions.label(id))
	elif m.LIST.has(id) or (m.get("SPOKEN_ONLY") != null and id in m.get("SPOKEN_ONLY").values()):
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


# --- Sculptures ---


## The clay becomes a solid with flat faces. The sculpture stays in the part, but it is hidden.
func import_clay(path: String) -> void:
	links.import_clay(path)


## Opens a point cloud. The part stays open, but it is not visible.
func open_scan(path: String) -> void:
	links.open_scan(path)


## The part file keeps the name of the visible scan.
func link_scan() -> void:
	links.link_scan()

## The user saved the scan in a new file.
func scan_saved() -> void:
	links.scan_saved()

## An added mode starts or stops. The scan mode also stops if the file has an error.
func _mode_changed() -> void:
	var last: Variant = _mode_before
	_mode_before = added_mode()
	if voice != null:
		voice.set_commands(spoken._phrases())
	if last == scan:
		if not scan.shown:
			view.least = view.SMALLEST
		fit()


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
	var scan_was := links._linked()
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
	if links._linked() != scan_was:   # A different part, a new scan, or undo.
		if links._linked().is_empty():
			scan.shown = false
		elif not scan.active:
			scan.attach(part_files._path(links._linked()["file"]), links._linked())
			view.least = 0.0002
	mesh.load_state()
	plate.load_state()
	joint.load_state()
	apart.load_state()
	if table.visible:
		_show_table(_table_kind, false)
	if voice != null and voice.has_method("set_variables"):
		var names := PackedStringArray()
		for v: Dictionary in st.get("variables", []):
			names.append(v["name"])
		for m: Dictionary in st.get("measurements", []):
			names.append(m["name"])
		voice.set_variables(names)
		if (was != 0) != (active != 0):
			voice.set_commands(spoken._phrases())

func _on_model(r: Dictionary) -> void:
	part.load_bodies(r.get("bodies", []), r.get("changed"))
	var e: Dictionary = r.get("errors", {})
	part.result(e)
	if exchange._fit_next:
		exchange._fit_next = false
		fit()
	if importing != 0 and (e.has(importing) or part.bodies.has(importing)):
		exchange._import_end(str(e.get(importing, "")))
		return
	for k: Variant in e:
		if part.handle.held or part.handle2.held:   # The arrow becomes red.
			break
		if mesh.active and int(k) == mesh.feature:   # The mode shows what is wrong.
			continue
		toast(str(e[k]), true)
		tick(0.9, 0.12)
		break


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
		"train":
			help.visible = false
			spoken.training.open()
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
	sketch.snaps.save(c)
	c.save(SETTINGS)

func _show_table(kind: String, place: bool = true) -> void:
	if kind == "feature" and _feature(_shown).is_empty():
		kind = "history"
	_table_kind = kind
	var rows: Array = []
	var foot: Array = []
	var title := ""
	if _tables.has(kind):
		var r: Array = _tables[kind].call()
		title = r[0]
		rows = r[1]
		foot = r[2]
	match kind:
		"picture":
			title = "Picture below the sketch"
			var p: Dictionary = pictures.of(active)
			if p.is_empty():
				for l: String in hand_panel._wrap("Put a photo or a plan on the plane of the sketch, and draw over it. The file can be a JPG, PNG or WebP picture." if active != 0 else "Open a sketch first.", 730.0, 28):
					rows.append([{"text": l, "w": 1.0}])
				foot = [{"id": "imports", "text": "Select a file", "w": 0.4, "align": 1, "bg": Color("20734a"), "off": active == 0}]
			else:
				var l: Array = photo.rows(p)
				rows = l[0]
				foot = l[1]
		"joint":
			title = "Joints"
			rows = joint.rows()
			foot = [{"id": "joint:end", "text": "Show the solids", "w": 0.4, "align": 1, "bg": Color("20734a")}]
		"plate":
			title = "Print plate"
			rows = plate.rows()
			foot = [{"id": "plate:end", "text": "Show the plate", "w": 0.4, "align": 1, "bg": Color("20734a")}]
		"lessons":
			title = "Lessons"
			for l: String in Lessons.LIST:
				var row: Dictionary = Lessons.LIST[l]
				rows.append([{"id": "learn:" + l, "text": row["title"], "w": 0.3, "bg": U.C_KEY if lessons_done.has(l) else Color("20734a")}, {"text": row["about"], "w": 0.56}, {"text": "Done" if lessons_done.has(l) else "%d min" % row["minutes"], "w": 0.14, "col": U.C_ACCENT if lessons_done.has(l) else U.C_DIM}])
			rows.append([{"text": "The app keeps your part safe, and opens it again after the lesson.", "w": 1.0, "col": U.C_DIM}])
	if place:
		help.visible = false
		table.show_row(history_table.first_row(rows) if kind == "history" else 0)
	table.show_rows(title, rows, foot)
	if place:
		_place_panel(table, 0.58, 0.0, -0.1)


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


func message(title: String, text: String, buttons: Array, columns := 0) -> void:
	questions.message(title, text, buttons, columns)

## Name of the current part for the start scene. Gives "" if the name is not certain.
func part_name() -> String:
	return part_files.part_name()

## The start scene calls this function after it opens the last part again.
## path is the automatic file. If the file of the part is different, the part has changes.
func restored(name_: String, path: String) -> void:
	part_files.restored(name_, path)

## The start scene calls this function if the last part did not open. It puts the file in the Files panel.
func recover(path: String, reason: String, show := true) -> void:
	part_files.recover(path, reason, show)


## The text on a button with this color.
static func _on_color(c: Color) -> Color:
	return Color.BLACK if c.get_luminance() > 0.3 else Color.WHITE


## The solid of the selected face or edge, or 0.
func _selected_body() -> int:
	return int(part.sel[-1].get("body", 0)) if not part.sel.is_empty() else 0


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
	for o: Object in _owners:
		if k in o.BUTTONS:
			o.press(k, a)
			return
	match k:
		"close":
			table.visible = false
			if _table_kind == "screws" and part.want() == "diameter":
				part.cancel()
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
		"learn":
			start_lesson(a)
		"pic":
			photo.press(a)
		"pic_real":
			photo.sizes.ask(a.to_int())
		"pic_remove":
			photo.sizes.remove(a.to_int())
		"pic_strength":
			exec({"cmd": "picture.set", "strength": a.to_float() / 100.0})

# --- Voice ---


## True if the user can speak now: the model for the speech operates.
func can_speak() -> bool:
	return voice != null and voice.has_method("is_available") and voice.is_available()

## A spoken command does the same as a selection on the wheel. expr is the size, if the user said one.
func voice_command(text: String, id: String, name_: String, expr: String, expr2: String = "", expr3: String = "") -> void:
	spoken.voice_command(text, id, name_, expr, expr2, expr3)

# --- Each frame ---

func _notification(what: int) -> void:
	if what == NOTIFICATION_EXIT_TREE and network != null:
		network.share.stop()   # A thread must end before its object.
	if what in [NOTIFICATION_APPLICATION_RESUMED, NOTIFICATION_APPLICATION_FOCUS_IN]:
		transfer.resumed()
		_frame_at = 0
	if scan != null and what in [NOTIFICATION_APPLICATION_PAUSED, NOTIFICATION_APPLICATION_FOCUS_OUT]:
		scan.keep_copy()
		clay.keep_copy()

func _process(dt: float) -> void:
	if cad == null:
		return
	if not simulated:
		_read_controllers(dt)
		controllers.update(left.valid or right.valid, dt)
		controllers.note_rest(left.rest, right.rest)
		controllers.note_touch("left", left.touched())
		controllers.note_touch("right", right.touched())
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
	frame_times.update((t - _frame_at) / 1.0e6 if _frame_at > 0 else dt, (Time.get_ticks_usec() - t) / 1000.0)   # After a long stop, dt is too short.
	_frame_at = t

## The front is where the user looks at the start, after a reset of the view, or after a long push of the menu button.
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
		h.rest = a.is_button_pressed("thumbrest_touch")
		h.on_trigger = a.is_button_pressed("trigger_touch")
		h.on_stick = a.is_button_pressed("primary_touch")
		h.on_low = a.is_button_pressed("ax_touch")
		h.on_high = a.is_button_pressed("by_touch")

## One step of the interface. The tests call this function directly.
func frame(dt: float) -> void:
	if transfer.lost(dt):
		message("There is no file from the selector", "The headset did not give the file to the app. Open the selector again. If it does not operate, connect the USB cable and copy the file to the folder of the parts: %s" % part_files._path("").trim_prefix("/storage/emulated/0/"),
			[["Try again", exchange._pick_file, Color("20734a")], ["Close", func() -> void: table.visible = false]])
	part_files.slow.update()
	left.update(dt)
	right.update(dt)
	_toast_t -= dt
	view.keep_stick = active != 0 and _mode() == null and main.low   # It selects the snap.
	clay.update_display()
	var two := view.update(main, off, dt)
	_pose_hand_panel()
	var back := _undo_held.due(off.low, dt)
	var forward := _redo_held.due(off.high, dt)
	if off.low_down or back and _has_step("undo"):
		action("undo")
	if off.high_down or forward and _has_step("redo"):
		action("redo")
	if off.click_down:
		action("lock_view")
	if left.menu_down or right.menu_down:
		if help.visible:
			help.visible = false
		else:
			_open_help()
	spoken._voice(dt)
	_wheel(dt)
	var o := main.aim.origin
	var d := -main.aim.basis.z.normalized()
	var over: Node3D = null
	var hit_at := o + d * 1.5
	var panels: Array[Node3D] = [keypad, help, table, lesson, hand_panel, cube]
	var hits: Array = panels.map(func(p: Node3D) -> Variant: return null if wheel.visible else p.hit(o, d))
	var first := hits.find_custom(func(q: Variant) -> bool: return q != null)
	var grip_down: bool = main.squeeze_held and not _gripped
	_gripped = main.squeeze_held
	if not guard.panel_gets(first >= 0, first >= 0 and panels[first] in [hand_panel, cube], main.trigger_down or grip_down, main.trigger_held or main.squeeze_held, dt):
		first = -1
	for i in panels.size():
		var p := panels[i]
		var q: Variant = hits[i] if i == first else null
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
	if over == table and main.step.y != 0 and questions._live.is_empty():
		table.step(-main.step.y, Time.get_ticks_msec())
	questions._live_update(dt, over != help)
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
	photo.update(sketch._w)
	if added_mode() != _mode_before:
		_mode_changed()
	part.show_mode(-1 if clay.hides_part() or (added_mode() != null and added_mode() != clay) else active)
	mesh.show()
	clay.show_with(scan.active or plate.active or joint.active or apart.active)
	scan.show_with(sketch.view if active != 0 else null)
	section.update()
	surface.update()
	supports.update()
	weight.update()
	kept.update()
	fits.update()
	thin.update()
	strength.update()
	network.update()
	magnifier.update(_focus() if over == null and not wheel.visible and (main.valid or simulated) else null)
	if not main.trigger_held:
		_capture = false
	_draw_pointer(o, d, over, hit_at)
	_show_prompt(dt)
	hand_labels.over = over
	hand_labels.update(_models, dt)

func _wheel(dt: float) -> void:
	var p := main.grip.origin
	if wheel.visible:
		main.muted = true   # A tilt that selects an item must not also change the new tool.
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
	if main.high_down and editor().has_method("stop_pull") and editor().stop_pull():
		tick(0.3)
	elif main.high_down:
		_b_time = 0.0
		_b_pos = p
	elif _b_time >= 0.0:
		_b_time += dt
		# While a size follows the hand, the hand always moves. Thus only the time opens the wheel.
		var moves: bool = p.distance_to(_b_pos) > Wheel.DEAD and not (editor().has_method("follows") and editor().follows())
		if main.high and holds(_b_time, moves, keypad.blocks()):
			_b_time = -1.0
			_open_wheel(_b_pos, false)
			wheel.move(p, main.stick, dt)
		elif main.high_up:
			_b_time = -1.0
			_back(p)

## True if the push of B opens the wheel. If not, its release is "back". An open number pad prevents the wheel, so a long push also cancels it.
static func holds(time: float, moves: bool, pad: bool) -> bool:
	return not pad and (time > WHEEL_TIME or moves)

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
	hand_panel.visible = (off.valid or simulated) and not off.rest   # With the thumb on the flat pad, no panel is in the way of the tool.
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
	var news := errors.update(keypad.visible or _depth > 0 or cad.calculating() > 0.0)
	if news != "" and active == 0 and _mode() == null:
		toast(news, true)
		tick(0.9, 0.12)
	var t: String = _toast if _toast_t > 0.0 else "The app reads the file. This can take some time." if importing != 0 else (_mode() if _mode() != null else editor()).prompt()
	var bad := _toast_t > 0.0 and _toast_bad
	if controllers.text != "":
		t = controllers.text
		bad = true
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
	_prompt.visible = controllers.text != "" or not keypad.blocks() and (_toast_t > 0.0 or importing != 0 or not (off.valid or simulated))
	var hint := "Hold B for the tools"
	if active != 0:
		var n := int(sketch.view.data.get("dof", -1))
		var c: int = (sketch.view.data.get("conflicts", []) as Array).size() + (sketch.view.data.get("redundant", []) as Array).size()
		hint = "Red constraints are in conflict. Select one and delete it." if c > 0 else "The sketch is fully constrained." if n == 0 else "Free movements: %d" % n if n > 0 else ""
		if c == 0 and not sketch.view.against.is_empty():
			hint = "The red constraints do not agree with the last change. To permit it, delete one of them."
		elif can_speak() and c == 0 and not keypad.visible and not sketch.size_names().is_empty():
			hint = sketch.size_hint()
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
	if can_speak() and active == 0 and mode == null and part.size_hint() != "":
		hint = part.size_hint() if not part.listing() else "%s. %s" % [hint, part.size_hint()]
	if weight.on and active == 0 and mode == null and part.tool == "select" and part.sel.is_empty():
		fact = weight.hint()
	if supports.on and active == 0 and mode == null and part.tool == "select" and (part.sel.is_empty() or part.is_print_side()):
		fact = supports.text() if fact == "" else "%s. %s" % [fact, supports.text()]
	if surface.on and active == 0 and mode == null and part.tool == "select" and part.sel.is_empty() and not section.active():
		fact = surface.text(part.pick._hit)
	var row := _feature(part.marked) if part.marked != 0 else {}
	if str(row.get("error", "")) != "" and _toast_t <= 0.0:
		t = "%s: %s" % [row.get("name", ""), Advice.of(row["error"])]
		bad = true
	elif fact != "":
		var made: int = part.selected_feature()
		if made != 0:
			fact = "%s. %s" % [_feature(made).get("name", ""), fact]
		t = fact if _toast_t <= 0.0 else t
	if can_speak() and active == 0 and mode == null and part.tool == "select" and _toast_t <= 0.0 and not bad and part.size_hint() != "":   # The tools have the place of the hint.
		t += (" " if t.ends_with(".") else ". ") + part.size_hint()
	if importing != 0 and _toast_t <= 0.0:
		t = "The app reads the file. This can take some time."
		bad = false
	var flags := {"hint": hint, "lock_view": view.locked, "auto_snap": sketch.auto_snap, "free_pull": sketch.free_pull.mode > 0, "snap_types": not sketch.snaps.off.is_empty() or sketch.model.on, "magnifier": magnifier.on,
		"no_undo": not (mode.can_undo if mode != null else state.get("can_undo", false)), "no_redo": not (mode.can_redo if mode != null else state.get("can_redo", false))}
	if active != 0 and mode == null and sketch.tool == "select":
		flags.merge(sketch.many.on())
	if int(state.get("marker", 0)) != 0 and active == 0 and mode == null:
		flags["note"] = "Later features are hidden. Open the history to show them."
	var wrong := errors.wrong()
	if mode != null:   # These commands are for the part.
		for id: String in ["auto_snap", "snap_types", "magnifier"] + ([] if mesh.active else ["history"]):
			flags["no_" + id] = true
	elif not wrong.is_empty() and active == 0 and part.tool == "select":
		flags["alert"] = ErrorWatch.button(wrong)
		if part.sel.is_empty() and _toast_t <= 0.0 and not table.visible:
			t = ErrorWatch.reason(wrong[0])
			bad = true
	if part.is_free() and active == 0 and mode == null:
		if flags.has("alert") or flags.has("note"):   # These messages are more important than the first steps.
			s.clear()
		if _toast_t <= 0.0 and _last["part"] != "" and importing == 0 and not bad:
			t += " Push A to repeat: %s." % Actions.label(_last["part"])
	lesson.update()
	var at_ := hand_panel.pointed()   # The user points to a tool of the panel.
	if at_ != "" and not bad and Actions.hint(at_) != "":
		t = "%s: %s" % [Actions.label(at_), Actions.hint(at_) if can(at_) or not at_ in mine.tools(mode_name()) else need(at_)]
	var name_ := mode_name()
	hand_panel.show_state(t, bad, s, flags, lesson.tools, mine.tools(name_).map(func(id: String) -> Dictionary: return {"id": id, "dim": not can(id), "favorite": mine.is_favorite(name_, id)}))
