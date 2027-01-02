# SPDX-License-Identifier: LGPL-2.1-or-later
# Short texts at each controller. A finger on a button, without a push, shows the function of this button at this time.
# The user sees them only when the user looks at the controller. The grip and the menu button cannot feel a finger.
# Their texts come when the user looks directly at the controller for a short time.
extends RefCounted

const U := preload("util.gd")
const Actions := preload("actions.gd")
const SketchEditor := preload("sketch_editor.gd")
const PartEditor := preload("part_editor.gd")
const ControllerModel := preload("controller_model.gd")
const CONE := 0.84          # Cosine of the angle between the view direction and the controller (33 degrees).
const DIRECT := 0.94        # The same for a direct look (20 degrees).
const FAR := 0.8            # Maximum distance from the eye, in metres.
const WAIT := 0.25          # Seconds. A quick push of a button shows no text.
const STAY := 4.0           # The fingers stay on the buttons during the work, so the text goes away after this time.
const LOOK := 0.5           # Seconds of a direct look
const LINE := 0.0125        # Height of a line of text, in metres
const BUTTONS := ["trigger", "stick", "low", "high", "rest", "grip", "menu"]

var ui: Node3D
var on := true
var over: Node3D             # The panel below the pointer, or null
var _sides: Array[Texts] = []   # Left, right

## The texts of one controller
class Texts:
	var times := {}            # Button -> seconds since the finger is on it, or -1 if the user pushed it after that
	var look := 0.0            # Seconds of a direct look
	var labels := {}           # Button -> Label3D
	var lines := {}            # Button -> MeshInstance3D, from the button to its text

## Gives the buttons that show their text. touched: refer to hand.gd. near: the user sees the controller. direct: the user looks directly at it.
static func shown(s: Texts, touched: Dictionary, near: bool, direct: bool, dt: float) -> Array:
	for b: String in s.times.keys():
		if not touched.has(b):
			s.times.erase(b)
	for b: String in touched:
		var t: float = s.times.get(b, 0.0)
		s.times[b] = -1.0 if touched[b] or t < 0.0 else t + dt
	s.look = s.look + dt if direct and not touched.values().has(true) else 0.0
	if not near:
		return []
	if s.look >= LOOK:
		return BUTTONS.filter(func(b: String) -> bool: return touched.is_empty() or touched.has(b) or b in ["grip", "menu"])
	return s.times.keys().filter(func(b: String) -> bool: return s.times[b] >= WAIT and s.times[b] < STAY)

func setup() -> void:
	var m := U.flat_material(true, 28)
	m.albedo_color = Color(U.C_ACCENT, 0.8)
	var box := BoxMesh.new()
	box.size = Vector3(0.0008, 0.0008, 1.0)
	for i in 2:
		var s := Texts.new()
		for b: String in BUTTONS:
			var l: Label3D = ui._label(30, 0.00034)
			l.line_spacing = 4.0
			l.visible = false
			s.labels[b] = l
			var n := MeshInstance3D.new()
			n.mesh = box
			n.material_override = m
			n.visible = false
			ui.add_child(n)
			s.lines[b] = n
		_sides.append(s)

func showing() -> bool:
	return _sides.any(func(s: Texts) -> bool: return s.labels.values().any(func(l: Label3D) -> bool: return l.visible))

## models: the controller models, left and right
func update(models: Array, dt: float) -> void:
	var eye: Vector3 = ui.eye()
	var look: Vector3 = -ui.head.basis.z.normalized()
	for i in 2:
		var h: Variant = [ui.left, ui.right][i]
		var s := _sides[i]
		var model: ControllerModel = models[i]
		model.visible = h.valid or ui.simulated
		model.move(h)
		var to: Vector3 = h.grip.origin - eye
		var angle := look.dot(to.normalized())
		var near: bool = on and model.visible and to.length() < FAR
		var touched: Dictionary = h.touched()
		var list := shown(s, touched, near and angle > CONE, near and angle > DIRECT, dt)
		var t := {}
		if not list.is_empty():
			t = by_button(main_lines() if h == ui.main else off_lines(), _names(h))
			if h == ui.main and ui.wheel.visible:
				list = []   # The panel below the wheel has the text. A label here is behind the wheel.
		list = list.filter(func(b: String) -> bool: return t.has(b) or touched.has(b))
		model.mark(list.filter(func(b: String) -> bool: return touched.has(b) or b == "trigger"))
		_place(s, list, t, h, model, eye)

## Puts the texts at the outer side of the controller, so that they do not cover the hand panel or the work. The highest button has the highest text.
func _place(s: Texts, list: Array, texts: Dictionary, h: Variant, model: ControllerModel, eye: Vector3) -> void:
	for b: String in BUTTONS:
		s.labels[b].visible = b in list
		s.lines[b].visible = b in list
	if list.is_empty():
		return
	var out := -1.0 if h == ui.left else 1.0
	var b := U.facing(h.grip.origin, eye)
	var up := b.y.normalized()
	var side := b.x.normalized() * out
	list.sort_custom(func(p: String, q: String) -> bool: return model.at(p).dot(up) > model.at(q).dot(up))
	var high := 0.0
	for k: String in list:
		var l: Label3D = s.labels[k]
		var text: String = texts.get(k, "%s: not used now" % name_of(k, _names(h)))
		if l.text != text:
			l.text = text
		high += (text.count("\n") + 1.6) * LINE
	var y := high * 0.5 + 0.02
	for k: String in list:
		var l: Label3D = s.labels[k]
		var size := (l.text.count("\n") + 1.6) * LINE
		var at: Vector3 = h.grip.origin + side * 0.075 + up * (y - size * 0.5)
		y -= size
		l.horizontal_alignment = HORIZONTAL_ALIGNMENT_LEFT if out > 0.0 else HORIZONTAL_ALIGNMENT_RIGHT
		l.global_transform = Transform3D(b, at)
		var from := model.at(k)
		var d := at - side * 0.003 - from
		var z := d.normalized()
		var x := (Vector3.UP if absf(z.y) < 0.98 else Vector3.RIGHT).cross(z).normalized()
		s.lines[k].global_transform = Transform3D(Basis(x, z.cross(x), z * d.length()), from + d * 0.5)

static func name_of(button: String, names: Array) -> String:
	return {"trigger": "Trigger", "stick": "Thumbstick", "low": names[0], "high": names[1], "rest": "Flat pad", "grip": "Grip", "menu": "Menu"}[button]

## Divides the lines between the buttons. A line starts with the name of its button. names: the two letters of the controller
static func by_button(lines: PackedStringArray, names: Array) -> Dictionary:
	var out := {}
	for l in lines:
		for b: String in BUTTONS:
			var n := name_of(b, names)
			if l.begins_with(n + ":") or l.begins_with(n + ",") or l.begins_with(n + " "):
				out[b] = out[b] + "\n" + l if out.has(b) else l
				break
	return out

## The names of the buttons are different on the two controllers.
func _names(h: Variant) -> Array:
	return ["X", "Y"] if h == ui.left else ["A", "B"]

func main_lines() -> PackedStringArray:
	var n := _names(ui.main)
	var a: String = n[0]
	var b: String = n[1]
	var l := PackedStringArray()
	if ui.wheel.visible:
		return l   # The panel below the wheel has the text. A label here is behind the wheel.
	if ui.keypad.blocks():
		l.append("Trigger: push a key")
		if not ui.questions._live.is_empty():
			l.append("Thumbstick up or down: change the value")
		l.append("%s: cancel" % b)
		return l
	if over != null:
		l.append("Trigger: push the button")
		if over == ui.table or over == ui.help:
			l.append("Thumbstick up or down: %s" % ("more rows" if over == ui.table else "other page"))
		elif over == ui.hand_panel:
			l.append("Thumbstick, push in: add or remove a favorite")
		l.append("%s: go back. Hold: tools" % b)
		return l
	if ui.mesh.active:
		l.append_array(ui.mesh.labels(a))
	elif ui.clay.active or ui.clay.viewing:
		l.append_array(ui.clay.labels(a))
	elif ui.scan.active:
		match ui.scan.tool:
			"scan_sphere":
				l.append_array(["Trigger, hold: select points", "Thumbstick up or down: size of the sphere", "Thumbstick left or right: distance", "Thumbstick, push in: type the size",
					"%s: %s" % [a, "add points" if ui.scan.remove else "remove points"]])
			"scan_box", "scan_area":
				l.append("Trigger, hold: pull a box")
			"scan_cut":
				l.append_array(["Trigger: keep the plane", "Thumbstick left or right: distance"])
			_:
				l.append("Trigger: select")
	elif ui.added_mode() != null and ui.added_mode().has_method("labels"):
		l.append_array(ui.added_mode().labels(a))
	elif ui.active != 0 and ui.main.low:
		l.append("Trigger: use this point")
		l.append_array(["Thumbstick left or right: next point", "Thumbstick up or down: type of point"])
	elif ui.active != 0:
		var s: SketchEditor = ui.sketch
		if SketchEditor.DRAW.has(s.tool):
			l.append("Trigger: set a point")
			l.append("%s, hold: snap" % a)
			l.append("%s: %s the model" % [a, "hide" if s.model.on else "show"])
			l.append("Thumbstick, push in: %s" % ("complete the curve" if s.tool == "spline" else "type the size"))
			if s.tool == "polygon":
				l.append("Thumbstick up or down: number of sides")
			if s.tool == "linear2d":
				l.append("Thumbstick up or down: number of copies")
			if s.placed.is_empty() and SketchEditor.VARIANTS.any(func(v: Array) -> bool: return v.has(s.tool)):
				l.append("Thumbstick left or right: type of tool")
		elif s.tool == "select":
			l.append("Trigger: select, or pull to move")
			l.append("Trigger on an empty area: box")
			l.append("%s, hold: snap" % a)
			l.append("%s: %s the model" % [a, "hide" if s.model.on else "show"])
			if ui._last["sketch"] != "":
				l.append("Thumbstick, push in: %s" % Actions.label(ui._last["sketch"]))
		elif s.tool == "picture_sizes":
			l.append("Trigger: set a point, or select a line, a circle or a number")
		elif s.tool == "picture_part":
			l.append("Trigger: set a corner of the frame, or move a corner of the outline")
			l.append("Thumbstick, push in: copy the part to the sketch")
		elif s.tool == "picture_edges":
			l.append("Trigger: copy the edge")
			l.append("Thumbstick, push in: copy the full outline")
		elif s.tool == "fit_scan":
			l.append_array(["Trigger: add the shape", "Thumbstick left or right: line, circle or arc"])
		else:
			l.append("Trigger: select")
			if s.tool in SketchEditor.CUTS:
				l.append("Thumbstick left or right: trim, extend or split")
	else:
		var p: PartEditor = ui.part
		var w := p.want()
		if p.tool == "select":
			l.append("Trigger: select" + (", or pull the arrow" if p.handle.valid else ""))
			if not p.bodies.is_empty():
				l.append("Thumbstick left or right: items behind")
			if p.handle.valid:
				l.append("Thumbstick, push in: type the size")
			if ui._last["part"] != "":
				l.append("%s: %s" % [a, Actions.label(ui._last["part"])])
		elif w == "pull":
			l.append("Trigger: accept")
			l.append("Thumbstick, push in: type the length")
			l.append("Thumbstick left or right: %s" % p.texts._option().to_lower())
			if p.tool == "hole":
				l.append("Thumbstick up or down: type of head")
			else:
				l.append("%s, hold: stop at a face" % a)
		elif w == "fill":
			l.append_array(["Trigger: accept", "Thumbstick left or right: pattern", "Thumbstick up or down: shapes at the border"])
		elif w == "way":
			l.append_array(["Trigger: set a point, or pull a point", "Thumbstick left or right: smooth or straight", "Thumbstick, push in: continue, or remove a point"])
		elif w == "points" and p.tool in p.HOLES:
			l.append_array(["Trigger: select", "Thumbstick left or right: %s" % p.places.text(), "Thumbstick up or down: number of holes", "%s: continue" % a])
		elif w == "ends":
			l.append_array(["Trigger: set an end", "Thumbstick up or down: points of the surface", "%s: start again" % a])
		elif w == "place?":
			l.append("Trigger: select a second pair")
			l.append("Thumbstick up or down: turn over")
			l.append("Thumbstick left or right: turn by 90°")
			l.append("Thumbstick, push in: type the distance")
			l.append("%s: accept" % a)
		else:
			l.append("Trigger: select")
			if w in ["face?", "edge?", "body", "body2", "own", "other"]:
				l.append("Thumbstick left or right: items behind")
			if w.ends_with("?"):
				l.append("%s: continue" % a)
		if p.tool == "loft":
			l.append("Thumbstick left or right: %s" % PartEditor.LOFTS[p.loft_type].to_lower())
		if not p._ops().is_empty() and (p.tool == "copy_sketch" or not p.bodies.is_empty()):
			l.append("Thumbstick up or down: %s" % str(p.texts._op_names()[p.op]).to_lower())
	l.append("%s: go back. Hold: tools" % b)
	l.append("Grip: slow pointer")
	if ui.main == ui.left:
		l.append("Menu: help.  Hold: in front of me")
	return l

func off_lines() -> PackedStringArray:
	var n := _names(ui.off)
	var l := PackedStringArray(["Trigger, hold: speak", "Grip: move the model", "Thumbstick up or down: size", "Flat pad: hides the panel"])
	if not ui.view.locked:
		l.append("Thumbstick left or right: turn")
	elif ui.active != 0:
		l.append("Thumbstick left or right: %s" % ["free direction", "horizontal", "vertical"][ui.sketch.axis])
	l.append("Thumbstick, push in: %s the view" % ("unlock" if ui.view.locked else "lock"))
	for i in 2:   # The name of the step prevents a push on the incorrect button.
		var id: String = ["undo", "redo"][i]
		var what := str(ui.state.get(id + "_name", "")) if ui._mode() == null else ""
		l.append("%s: %s" % [n[i], "nothing to " + id if not ui._has_step(id) else id + ("" if what == "" else " " + what.left(24))])
	if ui.off == ui.left:
		l.append("Menu: help.  Hold: in front of me")
	return l
