# SPDX-License-Identifier: LGPL-2.1-or-later
# Makes the command for the core when a tool is complete, and shows the result.
extends RefCounted

const U := preload("util.gd")
const Actions := preload("actions.gd")

var ui: Node3D
var part: RefCounted

func _finish() -> void:
	if part.tool == "change_plane":
		var id := int(part.data["feature"])
		var c := {"cmd": "sketch.set_plane", "sketch": id}
		for k: String in part.PLANE_KEYS:
			if part.data.has(k):
				c[k] = part.data[k]
		# The state gets show_before = 0 after a correct change. Then load_state() stops this tool.
		if ui.exec(c).get("ok", false):
			part.cancel()
			part._show_plane(id, "The sketch is on the new plane.")
		else:   # The user can select a different plane.
			part.step -= 1
			for k: String in part.PLANE_KEYS:
				part.data.erase(k)
		return
	var t: String = part.tool
	var d: Dictionary = part.data
	var one: int = part.side
	var from: Array[int] = part.sources.duplicate()
	var typed := U.pad_input(part.spoken, "mm") if part.spoken != "" else ""
	var back_side: bool = float(d.get("second", part.length)) < 0.0
	d.erase("second")
	if d.get("through2", false):
		d.erase("length2")
	else:
		d.erase("through2")
	var op_: String = part.op
	var on := int(d.get("on", 0))
	d.erase("on")
	var top: bool = d.get("top", false)
	d.erase("top")
	part.cancel()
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
			part._show_plane(int(made["sketch"]), part.LINK_NAME[op_] + ".")
		return
	if d.has("edit"):
		ui.exec({"cmd": "feature.edit", "feature": d["edit"], "base": d["base"]})
		return
	d["cmd"] = "feature.add"
	match t:
		"pad", "pocket", "wall":
			d["type"] = "pad" if t == "wall" else t
			if d.has("thin"):
				d["thin_side"] = part.wall_side
			if not d.has("to_face"):   # The core finds the direction to a face.
				d["reversed"] = back_side
				d["symmetric"] = one == 1
				if t == "pocket" and one == part.THROUGH:
					d["through"] = true
			if t != "pocket":
				d["op"] = op_
		"hole":
			d["type"] = t
			if one == part.THROUGH:
				d["through"] = true
				d.erase("length")
			if d.has("screw"):
				d.erase("diameter")
				d["head"] = part.SCREW_HEADS[part.head % part.NUT]
				if part.head == part.NUT:
					d["nut"] = "end"
			elif part.head > 0:   # The head sizes follow the diameter.
				d["head_diameter"] = "(%s) * %s" % [d["diameter"], "1.8" if part.head == 1 else "2"]
			if part.head == 1 and not d.has("screw"):
				d["head_depth"] = "(%s)" % d["diameter"]
			if not d.has("screw"):
				d["countersink"] = part.head == 2
			if d.has("spot"):
				_hole_on_face(d)
				return
		"fill_pattern":
			d["type"] = "fill"
			d["shape"] = part.filling.shape
			d["partial"] = part.filling.partial
			d["through"] = not d.has("depth")
		"revolve", "sweep", "loft", "helix", "pipe":
			d["type"] = t
			d["op"] = op_
			if t == "loft":
				d["smooth"] = part.loft_type % 2 == 1
				d["closed"] = part.loft_type > 1
		"sweep_cut":
			d["type"] = "sweep"
			d["op"] = "cut"
		"box", "cylinder", "sphere", "cone", "torus", "gear":
			d["type"] = t
			d["op"] = op_
			if op_ != "new" and part.bodies.has(on):   # The solid below the pointer.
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
		part._pulled = int(r["feature"])
		ui.tick(0.6)
	elif r.get("ok", false):
		ui.toast("%s: complete." % Actions.label(t))
		ui.tick(0.6)
		if t == "subtract" and d["clearance"].to_float() != 0.0 or t in ["move_solid", "copy_solid", "rib", "scale", "gear", "bolt", "sweep", "sweep_cut", "fill_pattern", "lid"] or t == "chamfer" and (d.has("radius2") or d.has("angle")):   # Here the user types exact distances and turns the solid.
			ui._shown = int(r["feature"])
			ui._show_table("feature")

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
