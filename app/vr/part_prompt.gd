# SPDX-License-Identifier: LGPL-2.1-or-later
# The instruction for the step that is in work.
extends RefCounted

const Actions := preload("actions.gd")

var ui: Node3D
var part: RefCounted

func prompt() -> String:
	if ui.section.moving:
		return "%s: move and turn the second hand. %s. Pull the trigger to stop, or push B to remove the cut." % [ui.section.name_of(), "Thumbstick left or right: type of cut. Up or down: size of the box" if ui.section.is_box() else "Thumbstick left or right: type of cut"]
	if part.tool == "select":
		if part.sel.is_empty() and part.handle.valid and part._pulled != 0:
			if ui._feature(part._pulled).get("type") == "split":
				return "Split solid: pull the arrow to move the plane, or push the thumbstick in to type the distance. Push B to stop."
			if ui._feature(part._pulled).get("type") == "lid":
				return "Lid: pull the arrow to the height of the cut, or push the thumbstick in to type it. Push B to stop. The history has the other sizes."
			if ui._feature(part._pulled).get("type") == "datum":
				return "Construction plane: pull the arrow to move the plane, or push the thumbstick in to type the distance. Push B to stop."
			return "Move faces: pull the arrow, or push the thumbstick in to type the %s. Push B to stop." % ("radius" if ui._feature(part._pulled).has("radius") else "distance")
		if part.sel.is_empty() and part.handle.valid:
			return "Pull the arrow to change the size, or push the thumbstick in to type it."
		if part.sel.is_empty():
			var id: int = part.last_feature()
			return "Start with a sketch or a solid, or open a part. Hold B for more tools." if id == 0 else "Select an item, or hold B for the tools. The last feature is %s." % ui._feature(id).get("name", "")
		return "%d selected. The hand panel shows the commands that fit." % part.sel.size()
	var h: String = part.HOW.get(part.want(), "Type the value.")
	if part.want() == "face?":
		h = part.FACES.get(part.tool, h)
	elif part.want() == "plane" and part.tool in part.SKETCH_PLANES:
		h = "Select a plane or a face. For a line, an edge or the middle of two faces, push A."
	elif part.want() == "guide" and not part.tool in part.SKETCH_PLANES:
		h = "Select the first of two flat faces."
	elif part.want() in ["plane", "knife"] and part.tool in ["mirror3d", "split"]:
		h += " For the middle of two faces, push A."
	elif part.tool == "copy_solid" and part.want() == "from":
		h = "Select a point of the solid to copy, for example a corner."
	elif part.tool == "loft":
		h += "  Thumbstick left or right: %s." % part.LOFTS[part.loft_type].to_lower()
	elif part.want() == "path" and not part.picks.is_empty():
		h = "%d edges are the path. Select more edges, or push A." % part.picks.size() if part.picks.size() > 1 else "One edge is the path. Select more edges, or push A."
	elif part.tool == "edit_plane" and part.data.get("key", "") == "begin":
		h = "Select a flat face or a construction plane. It must be parallel to the sketch. The shape starts there."
	elif part.tool == "edit_body":
		h = "Select the last solid of the screws." if part.data.get("key", "") == "last" else "Select the solid that the feature changes."
	elif part.want() == "pin" and part.pins.is_lid(int(part.data["feature"])):
		h = "Point into the opening. The trigger sets a screw, or removes the screw at this place. Push A to complete."
		if part.pins.item(int(part.data["feature"])) == "clip":
			h = "Point into the opening, near a straight wall. The trigger sets a clip at this wall, or removes the clip at this place. Push A to complete."
	elif part.tool == "hole" and part.want() == "points":
		h += part.places.how()
	elif part.tool == "same_hole":
		h = part.own[part.tool].how("points", h + part.places.how())
	elif part.own.has(part.tool):
		h = part.own[part.tool].how(part.want(), h)
	if part.want() == "from" and part.data.has("body"):
		h += " To type distances or angles for %s, push A." % ui.part.solid_name(int(part.data["body"]))
	if part.want() == "pull":
		if part.tool != "hole":
			h = "Pull to the length, or hold A and point to a face. Pull the trigger to accept. Push the thumbstick in to type a value."
		h += "  Thumbstick: %s." % _option()
	if not part._ops().is_empty() and (part.tool == "copy_sketch" or not part.bodies.is_empty()):
		h += "  Thumbstick up or down: %s." % _op_names()[part.op]
	return "%s: %s" % [part.TITLES[part.tool] if part.TITLES.has(part.tool) else Actions.label("lid" if part.want() == "pin" and part.pins.is_lid(int(part.data["feature"])) else part.tool), h]

func _option() -> String:
	if part.data.has("thin"):
		return part.WALL_SIDES[part.wall_side]
	if part.data.has("second"):
		return "Second direction through all" if part.data.get("through2", false) else "Second length"
	return part.SIDES[part.side] if part.tool != "hole" else "%s, %s" % ["Through all" if part.side == 2 else "Depth", part.HEADS[part.head]]

func _op_names() -> Dictionary:
	return part.KEEP if part.tool == "split" else part.LIDS if part.tool == "lid" else part.LINK_NAME if part.tool == "copy_sketch" else part.COPY_NAME if part.tool in part.COPIES else part.OP_NAME
