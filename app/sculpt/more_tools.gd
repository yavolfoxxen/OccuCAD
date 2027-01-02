# SPDX-License-Identifier: LGPL-2.1-or-later
# More tools of the sculpt mode, for example "Line of clay", "Repeat around an axis", "Pose" and "Divide clay".
# sculpt_editor.gd has the list of the tools and calls this file.
extends RefCounted

const U := preload("res://vr/util.gd")
## The patterns of the library, and their names for the user
const PATTERNS := {"bumps": "Bumps: skin", "scales": "Scales", "cracks": "Plates with cracks", "stone": "Stone", "even": "Even layer"}
## Functions for all of the clay: the name in the library, the question, the first value, less than 0 is possible
const DEFORM := {"clay_bend": ["bend", "Angle of the bend", 90.0, true], "clay_twist_all": ["twist", "Angle of the twist", 90.0, true],
	"clay_taper": ["taper", "Size at the far end, 0.1 to 10", 0.5, false], "clay_stretch": ["stretch", "Factor for the length, 0.1 to 10", 1.5, false]}
const SHAPES := ["Cone", "Ring", "Capsule", "Half ball"]
const MOST_PLACES := 16
const CORD := 6.0               # The steady stroke: the part of the way to the hand for each second. A smaller number is steadier.
const GHOST := 20000            # Triangles of the clay that follows the hand in "Pose"

var e: Object:                  # sculpt_editor.gd. It owns this object, so this object must not own it.
	get: return _editor.get_ref()
var steady := false
var around := 1
var axis := Vector2.ZERO
var pattern := "bumps"
var shape := {}                 # The basic shape that is the stamp now, or {}

var _editor: WeakRef
var _at: Variant = null         # The steady brush
var _from: Variant = null       # The start of a line: {pose, radius}
var _end: Variant = null        # The end of the last line: {at, radius}
var _hold: Variant = null       # The hand at the start of a pose
var _ghost: MeshInstance3D      # The free clay
var _ghost_of := -1             # Its version. -1: none
var _ghost_wait := false
var _line: MeshInstance3D
var _axis: MeshInstance3D
var _wall := 2.0
var _values := {}               # The last value of each function of DEFORM

func _init(editor: RefCounted) -> void:
	_editor = weakref(editor)

## Gives false if the tool is not in this file.
func action(i: String) -> bool:
	match i:
		"clay_line", "clay_divide", "clay_pose":
			e.tool = i
			e.reverse = false
			_end = null
		"clay_steady":
			steady = not steady
			e.ui.toast("The brush follows your hand slowly." if steady else "The steady stroke is off.")
		"clay_around":
			if around > 1:
				around = 1
				e.ui.toast("The brush is at one place again.")
			else:
				e._ask("Number of places, 2 to %d" % MOST_PLACES, 6.0, set_around)
		"clay_pattern":
			var l := []
			for p: String in PATTERNS:
				l.append([PATTERNS[p], _set_pattern.bind(p)])
			e.ui.message("Pattern", "Select the pattern for the tool Texture. Its size follows the size of the brush.", l)
		"clay_mask_shrink":
			e.node.call("exec", {"cmd": "mask.grow", "steps": -3})
		"clay_mask_soft":
			e.node.call("exec", {"cmd": "mask.soft", "steps": 6})
		"clay_shell":
			e._ask("Thickness of the shell", _wall, func(v: float) -> void:
				_wall = v
				e.node.call("exec", {"cmd": "shell", "thickness": v, "path": _file()}))
		"say_carve", "say_fill", "say_sharpen":
			e.tool = {"say_carve": "clay_build", "say_fill": "clay_scrape", "say_sharpen": "clay_smooth"}[i]
			e.reverse = true
		_ when DEFORM.has(i):
			_ask_direction(i)
		_:
			return false
	return true

func set_around(v: float) -> void:
	around = clampi(roundi(v), 2, MOST_PLACES)
	var b: AABB = e.bounds()
	axis = Vector2(b.get_center().x, b.get_center().y)
	if axis.length() < maxf(b.size.x, b.size.y) * 0.1:   # The same as for the mirror
		axis = Vector2.ZERO
	if e.mirror:
		e._mirror_x = axis.x
	e.ui.toast("Each change is at %d places around the vertical axis." % around)

func _set_pattern(p: String) -> void:
	e.ui.table.visible = false
	if e.active:
		pattern = p
		e.tool = "clay_texture"
		e.reverse = false

## The size of the pattern in the clay. It changes in steps, so that two strokes with almost the same brush have no seam.
func grain() -> float:
	return pow(2.0, roundf(log(e.radius * e._mm() * 0.5) / log(2.0) * 2.0) / 2.0)

## More fields for a stroke or a stamp
func fields(cmd: Dictionary) -> Dictionary:
	if around > 1:
		cmd.merge({"around": around, "axis": axis})
		if e.mirror:   # The mirror goes through the axis. Without this, the two do not agree.
			cmd["mirror_x"] = axis.x
	if cmd.get("tool", "") == "texture":
		cmd.merge({"pattern": pattern, "grain": grain()})
		if pattern != "even" and grain() < float(e.state["step"]) * 3.0:
			e.ui.toast("The pattern is too small for this clay. Use a larger brush or finer clay.", true)
	return cmd

# --- Bend, twist, taper, stretch ---

func _ask_direction(i: String) -> void:
	var l := []
	for a in 3:
		l.append([["Left and right (X)", "Front and back (Y)", "Up and down (Z)"][a], _ask_amount.bind(i, a)])
	e.ui.message(e.LIST[i]["label"], "Select the long direction of the change.", l)

func _ask_amount(i: String, a: int) -> void:
	e.ui.table.visible = false
	if not e.active:
		return
	var d: Array = DEFORM[i]
	var done := func(text: String) -> void:
		var r: Dictionary = e.ui.cad.exec({"cmd": "eval", "expr": text})
		var v := float(r.get("value", 0.0))
		if not e.active or not r.get("ok", false) or v == 0.0 or (v < 0.0 and not d[3]):
			e.ui.toast("The value must be more than 0." if not d[3] else "The value must not be 0.", true)
			return
		_values[i] = v
		e.node.call("exec", {"cmd": "deform", "how": d[0], "axis": a, "amount": v})
	e.ui.ask(d[1], U.expr(_values.get(i, d[2])), done)

# --- A new sculpture from a part of this one ---

func _file() -> String:
	return OS.get_cache_dir().path_join("occucad_clay_new_%d.txt" % OS.get_process_id())

func _on_new(cmd: String, r: Dictionary) -> void:
	var old: Dictionary = e._data(e.id)
	var c: Array = e.COLORS
	var a: Dictionary = e.ui.exec({"cmd": "sculpture.set", "data_file": _file(), "color": "#" + c[(c.find(e._color) + 1) % c.size()], "how": old.get("how", "add"), "hidden": false, "format": r["format"]})
	DirAccess.remove_absolute(_file())
	if a.get("ok", false):
		e.ui.toast("The other part is a new sculpture. You continue with this one." if cmd == "divide" else "The shell is a new sculpture. To change it, finish this one, and open the history.")

func finished(cmd: String, r: Dictionary) -> void:
	match cmd:
		"divide", "shell":
			_on_new(cmd, r)
		"free":
			_ghost_wait = false
			if e.tool == "clay_pose" and int(r["version"]) == int(e.state["version"]):
				_ghost_of = int(r["version"])
				_show_ghost(r.get("mesh", []))

func failed(cmd: String) -> void:
	if cmd == "free":
		_ghost_wait = false
		e.tool = "clay_add"

# --- Each frame ---

## The brush of a steady stroke. It follows the hand as on a cord.
func follow(pose: Transform3D, dt: float) -> Transform3D:
	if not steady or not e._stroke or _at == null:
		_at = pose
		return pose
	_at = (_at as Transform3D).interpolate_with(pose, 1.0 - exp(-CORD * dt))
	return _at

func busy() -> bool:
	return _from != null or _hold != null

## Stops a line or a pose without a change.
func drop() -> void:
	_from = null
	_hold = null
	for h: MeshInstance3D in [_line, _ghost]:
		if h != null:
			h.visible = false

func close() -> void:
	drop()
	steady = false
	around = 1
	shape = {}
	_end = null
	_at = null
	for h: MeshInstance3D in [_line, _ghost, _axis]:
		if h != null:
			h.queue_free()
	_line = null
	_ghost = null
	_axis = null
	_ghost_of = -1
	_ghost_wait = false

func update(main: Variant, free: bool, pose: Transform3D) -> void:
	match e.tool:
		"clay_line":
			_draw_line(main, free, pose)
		"clay_pose":
			_move_free(main, free, pose)
	if e.tool != "clay_line" and _line != null:
		_line.visible = false
	if e.tool != "clay_pose" and _ghost != null:
		_ghost.queue_free()
		_ghost = null
		_ghost_of = -1
	_show_axis()

func _show_axis() -> void:
	var on: bool = around > 1 and (e.BRUSH.has(e.tool) or e.tool == "clay_line")
	if on and _axis == null:
		_axis = e._helper(15)
		var m := CylinderMesh.new()
		m.top_radius = 0.004
		m.bottom_radius = 0.004
		m.height = 1.0
		m.radial_segments = 8
		_axis.mesh = m
		(_axis.material_override as StandardMaterial3D).albedo_color = Color(1, 1, 1, 0.5)
	if _axis != null:
		_axis.visible = on
		if on:
			var b: AABB = e.bounds()
			var s := b.get_longest_axis_size() * 1.3
			_axis.transform = Transform3D(Basis(Vector3.RIGHT, PI / 2.0) * s, Vector3(axis.x, axis.y, b.get_center().z))

## The trigger makes the start. The release makes the end. The size of the brush at these two moments gives the two sizes.
func _draw_line(main: Variant, free: bool, pose: Transform3D) -> void:
	var r: float = e.radius * e._mm()
	if _from == null:
		if free and main.trigger_down:
			if _end != null and pose.origin.distance_to(_end["at"]) < maxf(r, _end["radius"]) * 1.5:   # Continue the last line.
				_from = {"pose": Transform3D(pose.basis, _end["at"]), "radius": _end["radius"]}
			else:
				_from = {"pose": pose, "radius": r}
		return
	if not main.trigger_held:
		put_line(_from["pose"], _from["radius"], pose, r)
		_end = {"at": pose.origin, "radius": r}
		drop()
		e.ui.tick(0.5)
		return
	var a: Vector3 = _from["pose"].origin
	var d := pose.origin - a
	if _line == null:
		_line = e._helper(16)
		_line.mesh = CylinderMesh.new()
	_line.visible = d.length() > 0.001
	if not _line.visible:
		return
	var m := _line.mesh as CylinderMesh
	m.bottom_radius = _from["radius"]
	m.top_radius = r
	m.height = d.length()
	var y := d.normalized()
	var x := (Vector3.RIGHT if absf(y.x) < 0.9 else Vector3.UP).cross(y).normalized()
	_line.transform = Transform3D(Basis(x, y, x.cross(y)), a + d * 0.5)
	(_line.material_override as StandardMaterial3D).albedo_color = Color(e.C_REMOVE if e.reverse else e.C_ADD, 0.3)

func put_line(from: Transform3D, r1: float, to: Transform3D, r2: float) -> void:
	e.node.call("exec", e.paint.fields(fields({"cmd": "stroke.begin", "tool": "clay", "tip": "ball", "reverse": e.reverse, "mirror": e.mirror, "mirror_x": e._mirror_x})))
	e.node.call("exec", {"cmd": "stroke.move", "pose": from, "radius": r1})
	e.node.call("exec", {"cmd": "stroke.move", "pose": to, "radius": r2})
	e.node.call("exec", {"cmd": "stroke.end"})

func _show_ghost(mesh: Array) -> void:
	if _ghost == null:
		_ghost = e._helper(16)
		var m := _ghost.material_override as StandardMaterial3D
		m.shading_mode = BaseMaterial3D.SHADING_MODE_PER_PIXEL
		m.albedo_color = Color(e.C_ADD, 0.45)
	if mesh.is_empty():
		_ghost.mesh = null
		e.ui.toast("The mask protects all of the clay.", true)
		return
	var a := ArrayMesh.new()
	a.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, mesh)
	_ghost.mesh = a

## A copy of the free clay follows the hand. At the release, the library calculates the clay.
func _move_free(main: Variant, free: bool, pose: Transform3D) -> void:
	if not e.state.get("mask", false):   # For example after Undo
		e.tool = "clay_mask"
		drop()
		return
	var version := int(e.state["version"])
	if _ghost_of != version and not e.state["busy"] and not _ghost_wait and _hold == null:
		_ghost_wait = true
		e.node.call("exec", {"cmd": "free", "most": GHOST})
	if _hold == null:
		if _ghost != null:
			_ghost.visible = _ghost_of == version
			_ghost.transform = Transform3D.IDENTITY
		if free and main.trigger_down:
			if _ghost_of == version and _ghost != null and _ghost.mesh != null:
				_hold = pose.orthonormalized()
			else:
				e.ui.toast("The app calculates the free clay. Wait a moment.")
		return
	_ghost.visible = true
	_ghost.transform = pose.orthonormalized() * (_hold as Transform3D).affine_inverse()
	if main.trigger_held:
		return
	_hold = null
	_ghost_of = -1
	e.node.call("exec", {"cmd": "pose", "transform": _ghost.transform})

# --- Basic shapes for the tip ---

func set_shape(title: String) -> void:
	e.ui.table.visible = false
	if not e.active:
		return
	var f := faces(title)
	var a := []
	a.resize(Mesh.ARRAY_MAX)
	a[Mesh.ARRAY_VERTEX] = f
	var m := ArrayMesh.new()
	m.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, a)
	shape = {"name": title, "faces": f, "mesh": m}
	e.tool = "clay_add"
	e.tip = e.STAMP
	e._stamp_at = null

## The shape turns around Z. Its largest size is 2, the same as for a stamp.
static func faces(title: String) -> PackedVector3Array:
	var line := PackedVector2Array()   # Distance from the axis, and height
	match title:
		"Cone":
			line = [Vector2(0, -1), Vector2(0.7, -1), Vector2(0, 1)]
		"Ring":
			for i in 17:
				line.append(Vector2(0.72 + 0.28 * cos(TAU * i / 16.0), 0.28 * sin(TAU * i / 16.0)))
		"Capsule":
			for i in 9:
				line.append(Vector2(0.45 * sin(PI / 2.0 * i / 8.0), -0.55 - 0.45 * cos(PI / 2.0 * i / 8.0)))
			for i in 9:
				line.append(Vector2(0.45 * cos(PI / 2.0 * i / 8.0), 0.55 + 0.45 * sin(PI / 2.0 * i / 8.0)))
		_:
			line = [Vector2(0, 0)]
			for i in 17:
				line.append(Vector2(cos(PI / 2.0 * i / 16.0), sin(PI / 2.0 * i / 16.0)))
	var out := PackedVector3Array()
	const N := 48
	for i in line.size() - 1:
		for k in N:
			var at := func(p: Vector2, n: int) -> Vector3: return Vector3(p.x * cos(TAU * (n % N) / N), p.x * sin(TAU * (n % N) / N), p.y)
			var a: Vector3 = at.call(line[i], k)
			var b: Vector3 = at.call(line[i], k + 1)
			var c: Vector3 = at.call(line[i + 1], k + 1)
			var d: Vector3 = at.call(line[i + 1], k)
			if line[i].x > 0.0001:
				out.append_array([a, c, b])
			if line[i + 1].x > 0.0001:
				out.append_array([a, d, c])
	return out

# --- Texts ---

func prompt() -> String:
	match e.tool:
		"clay_line":
			return "Move to the end of the line. Thumbstick up or down: size of the end. Release the trigger." if _from != null else "Hold the trigger at the start of the line. A: %s clay." % ("add" if e.reverse else "remove")
		"clay_pose":
			return "Release the trigger to move the clay. B: stop." if _hold != null else "Hold the trigger. All clay without the mask follows your hand."
		"clay_divide":
			return "Move the plane with your hand. The trigger makes a new sculpture from %s side. A: the other side." % ("your" if e.reverse else "the far")
	return ""

func labels(a: String) -> Array:
	match e.tool:
		"clay_line":
			return ["Trigger, hold: draw the line", "Thumbstick up or down: size", "Thumbstick left or right: distance", "%s: %s clay" % [a, "add" if e.reverse else "remove"]]
		"clay_pose":
			return ["Trigger, hold: move the free clay"]
		"clay_divide":
			return ["Trigger: divide", "%s: other side" % a, "Thumbstick left or right: distance"]
	return []
