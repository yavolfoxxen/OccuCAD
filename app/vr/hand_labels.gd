# SPDX-License-Identifier: LGPL-2.1-or-later
# Short texts at each controller. They tell the function of each button at this time.
# The user sees them only when the user looks at the controller.
extends RefCounted

const U := preload("util.gd")
const Actions := preload("actions.gd")
const SketchEditor := preload("sketch_editor.gd")
const PartEditor := preload("part_editor.gd")
const CONE := 0.84          # Cosine of the angle between the view direction and the controller (33 degrees).
const FAR := 0.8            # Maximum distance from the eye, in metres.

var ui: Node3D
var on := true
var _nodes: Array[Label3D] = []

func setup() -> void:
	for i in 2:
		var l: Label3D = ui._label(30, 0.00034)
		l.vertical_alignment = VERTICAL_ALIGNMENT_TOP
		l.line_spacing = 4.0
		l.visible = false
		_nodes.append(l)

func update() -> void:
	var eye: Vector3 = ui.eye()
	var look: Vector3 = -ui.head.basis.z.normalized()
	var hands := [ui.main, ui.off]
	for i in 2:
		var l := _nodes[i]
		var h: Variant = hands[i]
		var g: Vector3 = h.grip.origin
		var to := g - eye
		l.visible = on and (h.valid or ui.simulated) and to.length() < FAR and look.dot(to.normalized()) > CONE
		if not l.visible:
			continue
		var t := "\n".join(main_lines() if i == 0 else off_lines())
		if l.text != t:
			l.text = t
		# The text is at the outer side of the controller, so it does not cover the hand panel or the work.
		var out := -1.0 if h == ui.left else 1.0
		var b := U.facing(g, eye)
		l.horizontal_alignment = HORIZONTAL_ALIGNMENT_LEFT if out > 0.0 else HORIZONTAL_ALIGNMENT_RIGHT
		l.global_transform = Transform3D(b, g + b.x * 0.06 * out + b.y * 0.03)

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
	elif ui.active != 0:
		var s: SketchEditor = ui.sketch
		if SketchEditor.DRAW.has(s.tool):
			l.append("Trigger: set a point")
			l.append("%s, hold: snap" % a)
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
			l.append("Thumbstick left or right: %s" % p._option().to_lower())
			if p.tool == "hole":
				l.append("Thumbstick up or down: type of head")
			else:
				l.append("%s, hold: stop at a face" % a)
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
		if w == "knife":
			l.append("Thumbstick up or down: %s" % (PartEditor.KEEP[p.op] as String).to_lower())
		if w == "rim":
			l.append("Thumbstick up or down: %s" % (PartEditor.LIDS[p.op] as String).to_lower())
		if p.tool in PartEditor.SHAPES and not p.bodies.is_empty():
			l.append("Thumbstick up or down: %s" % (PartEditor.OP_NAME[p.op] as String).to_lower())
	l.append("%s: go back. Hold: tools" % b)
	l.append("Grip: slow pointer")
	return l

func off_lines() -> PackedStringArray:
	var n := _names(ui.off)
	var l := PackedStringArray(["Trigger, hold: speak", "Grip: move the model", "Thumbstick up or down: size", "Thumb on the flat pad: hide the panel"])
	if not ui.view.locked:
		l.append("Thumbstick left or right: turn")
	elif ui.active != 0:
		l.append("Thumbstick left or right: %s" % ["free direction", "horizontal", "vertical"][ui.sketch.axis])
	l.append("Thumbstick, push in: %s the view" % ("unlock" if ui.view.locked else "lock"))
	l.append("%s: undo.  %s: redo" % [n[0], n[1]])
	if ui.off == ui.left:
		l.append("Menu: help.  Hold: in front of me")
	return l
