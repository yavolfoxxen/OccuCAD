# SPDX-License-Identifier: LGPL-2.1-or-later
# The tools that are possible now, and the tools on the hand panel.
extends RefCounted

const SketchView := preload("sketch_view.gd")
const U := preload("util.gd")
const SameHole := preload("same_hole.gd")

var ui: Node3D
var part: RefCounted

func can(t: String) -> bool:
	match t:
		"areas":
			if part.selected_feature() != 0:
				return part.can_areas(part.selected_feature())
			var id: int = int(part.data.get("sketch", 0)) if part.tool in part.AREA_TOOLS else part._selected_sketch()
			return part.sketches.has(id) and part.area_pick._areas(id).size() > (1 if (part.sketches[id] as SketchView).closed else 0)
		"pad", "pocket", "revolve", "groove", "helix":
			return not part.sketches.is_empty()
		"hole", "screw_post":
			return not part.sketches.is_empty() or not part.bodies.is_empty()
		"screws":
			return part.bodies.size() > 1
		"same_hole":
			return not part.bodies.is_empty() and not SameHole.last(ui.state).is_empty()
		"fill_pattern":
			return not part.bodies.is_empty()
		"sweep", "sweep_cut":   # The path is a second sketch, or edges of a solid.
			return part.sketches.size() > 1 or not part.sketches.is_empty() and not part.bodies.is_empty()
		"loft":
			return part.sketches.size() > 1
		"change_plane", "copy_sketch", "wall":
			return not part.sketches.is_empty()
		"rib", "wrap":
			return not part.sketches.is_empty() and not part.bodies.is_empty()
		"all_edges", "section", "points_sketch", "fillet", "chamfer", "shell", "draft", "thread", "remove_faces", "move_faces", "mirror3d", "polar3d", "linear3d", "path3d", "points3d", "move_solid", "copy_solid", "solids", "split", "lid", "scale", "weight", "joint":
			return not part.bodies.is_empty()
		"measure_part":   # A sculpture gives points of its surface.
			return not part.bodies.is_empty() or not ui.clay.listed().is_empty()
		"keep_measure":
			return part.tool == "measure_part" and part.picks.size() > 1 and not part.measured().is_empty()
		"named_views":
			return not part.bodies.is_empty()
		"surface_check":
			return ui.surface.on or not part.bodies.is_empty() or not ui.clay.listed().is_empty()
		"surface_type", "surface_angle":
			return ui.surface.on
		"surface_way":
			return ui.surface.on and part.flat_normal() != null
		"section_type", "section_move", "section_flat":
			return ui.section.on
		"section_whole":
			return ui.section.on and not part.selected_solids().is_empty()
		"print_plate":
			return not part.bodies.is_empty() or not ui.clay.listed().is_empty()
		"model_plane":
			return not part.bodies.is_empty() or not part.sketches.is_empty()
		"pipe":
			return true
		"join", "subtract", "common", "place", "fit_check", "printed_hinge", "apart":
			return part.bodies.size() > 1
		"thin_walls":
			return ui.thin.on or not ui.thin.solids().is_empty() or not ui.thin.clays().is_empty()
		"strength":
			return not ui.strength.solids().is_empty()
		"pins":
			return part.pins.split_of(part.selected_solids(), part._pulled) != 0
		"edit_mesh", "insert_part":
			return true
		"edit_sketch":
			return part._target_sketch() != 0
		"delete":
			return part._selected_sketch() != 0 or part.selected_feature() != 0
		"edit_feature":
			return part.target() != 0
		"hide_feature":
			return part.selected_feature() != 0
		"copy_feature":
			return not part._copied().is_empty()
		"hide_solid", "only_solid", "datum_solid":
			return not part.selected_solids().is_empty()
		"show_solids":
			return part.hidden_solids() > 0
		"supports":
			return ui.supports.on or not ui.supports.solids().is_empty() or can("print_side")
		"print_side":
			var on := {}   # One flat face of each solid
			for s: Dictionary in part.sel:
				if s["kind"] != "face" or on.has(s["body"]) or not part.pick._is_flat(s["body"], s["n"]):
					return false
				on[s["body"]] = true
			return part.tool == "select" and not on.is_empty()
		"taper":
			return part.want() == "pull" and part.tool in ["pad", "pocket", "wall"] or part.tool == "select" and ui._feature(part.target()).get("type") in ["pad", "pocket"]
		"to_next":
			return part.want() == "pull" and part.tool in ["pad", "pocket", "wall"] and not part.data.has("second") and not part.bodies.is_empty() or part.tool == "select" and ui._feature(part.target()).get("type") in ["pad", "pocket"] and not ui._feature(part.target()).get("to_next", false)
		"edit_edges", "edit_faces", "edit_sections", "edit_path", "edit_points", "edit_refs":
			return part.selected_feature() != 0 and part.EDITS.get(ui._feature(part.selected_feature()).get("type")) == t
		"leave_out":
			return part.target() != 0 and ui._feature(part.target()).get("type") in part.copies.TYPES
		"second_row":
			return part.target() != 0 and ui._feature(part.target()).get("type") == "linear"
		"smooth_edges", "same_edges":
			return part._edges_of_list().size() > 0
		"edit_body":
			return ui._uses_solid(ui._feature(part.selected_feature()))
	return true

func suggestions() -> Array[String]:
	var out: Array[String] = []
	if part.tool == "select" and part.sel.is_empty() and ui.section.on:
		out.append_array(["section", "section_type", "section_move", "section_flat"])
	if part.tool == "select" and part.sel.is_empty() and ui.surface.on:
		out.append_array(["surface_check", "surface_type"] + (["surface_angle"] if ui.surface.kind == ui.surface.ANGLE else []))
	if part.tool == "select" and can("surface_way"):
		out.append("surface_way")
	if part.tool == "select" and can("section_whole"):
		out.append("section_whole")
	if part.tool == "select" and ui.supports.on and part.sel.is_empty():
		out.append_array(["supports", "support_limit"])
	if part.tool == "select" and ui.fits.on and part.sel.is_empty():   # To the list, which also ends the check.
		out.append("fit_check")
	if part.tool == "select" and ui.thin.on and part.sel.is_empty():
		out.append("thin_walls")
	if part.tool == "select" and ui.strength.on and not ui.table.visible:   # To the results. Here, the selection is for its faces.
		out.append("strength")
	if part.tool == "select" and part.sel.is_empty() and ui._feature(part._pulled).get("type") == "split" and can("pins"):
		out.append("pins")
	if part.want() == "edge?":
		out.append_array(["all_edges"] if part.picks.is_empty() else ["same_edges", "smooth_edges", "all_edges"])
	if part.tool == "areas" and not part.data.has("feature") and not part.picks.is_empty():
		out.append_array(["pad", "pocket", "revolve", "groove"])
	if part.want() == "pull" and part.tool in ["pad", "pocket"] and not part.data.has("thin") or part.tool == "areas" and not part.data.has("feature") and not (part.sketches[int(part.data["sketch"])] as SketchView).closed:
		out.append("wall")
	if part.want() in ["pull", "line"] and can("areas"):
		out.append("areas")
	if part.want() == "pull" and can("taper"):
		out.append("taper")
	if part.want() == "pull" and can("to_next"):
		out.append("to_next")
	if part.tool == "measure_part" and not part.measured().is_empty():
		out.append_array(["keep_measure", "make_variable"] if can("keep_measure") else ["make_variable"])
	if part.tool == "measure_part" and not ui.state.get("measurements", []).is_empty():
		out.append("measurements")
	if part.tool != "select":
		return out
	if part.sel.is_empty():   # The first steps, and the last feature.
		if part._lost_sketch() != 0:
			out.append("change_plane")
		if part.last_feature() == 0:
			return out + (["new_sketch", "box", "cylinder", "sculpture", "open_part", "import", "lessons"] as Array[String])
		out.append_array(["new_sketch", "files"] if part.hidden_solids() == 0 else ["show_solids", "new_sketch", "files"])
		for t: String in ["edit_feature", "edit_sketch"]:
			if can(t):
				out.append(t)
		match ui._feature(part.last_feature()).get("type", ""):   # The usual next step
			"hole":
				if can("same_hole"):
					out.push_front("same_hole")
			"shell":
				out.push_front("lid")
		return out
	match part.sel[-1]["kind"]:
		"sketch":
			if part._lost_sketch(part.sel[0]["id"]) != 0:   # First the plane. The other tools do not operate without it.
				return ["change_plane", "edit_sketch", "copy_sketch", "delete"]
			if can("wrap") and ui._feature(part.sel[0]["id"]).get("plane_kind", "") == "tangent":
				out.append("wrap")
			out.append_array(["pad", "pocket", "hole", "revolve", "areas", "edit_sketch", "delete"] if (part.sketches[part.sel[0]["id"]] as SketchView).closed else ["wall", "rib", "areas", "hole", "screw_post", "edit_sketch", "delete"])
			out.append_array(["change_plane", "copy_sketch"])
		"face":
			part.facts()
			var two: bool = part._group().size() == 2 and float(part.sizes._between().get("angle", 90.0)) < 0.01 and part._group().all(func(s: Dictionary) -> bool: return part.pick._is_flat(s["body"], s["n"]))   # The sketch is then in the middle.
			out.append_array(["thread", "shell"] if part.sel[-1].get("round", false) else ["model_plane" if two else "new_sketch", "hole", "shell", "screw_post"])
			if part.sel.size() > 1 or not part.handle.valid:   # No size controls this face, for example in an import.
				out.append_array(["move_faces", "remove_faces"])
			elif part.bodies.size() > 1:
				out.append("place")
			if _is_rim(part.sel[-1]):
				out.push_front("lid")
		"datum":
			out.append_array({"plane": ["new_sketch", "mirror3d", "split", "datum_plane"], "axis": ["polar3d", "datum_plane", "datum_point"], "point": ["datum_plane", "datum_axis"]}[part.sel[-1]["datum"]])
		"edge":
			out.append_array(["fillet", "chamfer"])
			if can("printed_hinge"):
				out.append("printed_hinge")
	if ui._feature(part.selected_feature()).get("type") == "mesh":
		out.push_front("edit_mesh")
	if part.selected_feature() != 0:   # The user points to the item that is wrong, and changes the feature that made it.
		out.append_array(["edit_feature", "edit_edges", "edit_faces", "edit_sections", "edit_path", "edit_points", "edit_refs", "leave_out", "second_row", "edit_sketch", "areas", "copy_feature", "hide_feature", "delete", "taper"])
	elif part.sel.size() > 1:
		out.append("copy_feature")
	var solids: int = part.selected_solids().size()
	if solids > 1:   # Tools for one solid are not useful here.
		for t: String in ["hole", "shell", "screw_post", "move_faces", "remove_faces", "thread"]:
			out.erase(t)
		out.push_front("join")
		if solids == 2:
			out.insert(1, "subtract")
		out.insert(mini(2, out.size()), "screws")
	if not part.measured().is_empty():
		out.append("make_variable")
	out = out.filter(func(t: String) -> bool: return can(t))
	out = fit_row(out, ui.mine.tools("part"))
	if part.is_print_side():   # The user prepares a print.
		out.push_front("supports")
		for t: String in ["hide_feature", "copy_feature", "edit_faces"]:
			if out.size() > 7:
				out.erase(t)
	elif can("print_side") and (ui.supports.on or part.sel.size() > 1 or not ui.state.get("plate", {}).is_empty()):   # The user selects the faces for the printer.
		out.push_front("print_side")
		out.resize(mini(out.size(), 7))
	for t: String in ["hide_solid", "print_side"]:   # Only if there is a free place.
		if out.size() < 7 and not out.has(t) and can(t) and (t != "hide_solid" or part.bodies.size() > 1):
			out.append(t)
	if out.size() < 7 and part.sel.size() == 1 and part.sel[0]["kind"] == "edge":
		out.append("model_plane")
	if out.size() < 7 and not out.has("lid") and part.sel.size() == 1 and can("print_side"):   # One flat face: the lid of a closed solid
		out.append("lid")
	return out

## The tools of the part that can use the open sketch immediately. They also close the sketch. solid: the part has a solid.
static func after_sketch(view: SketchView, solid: bool) -> Array[String]:
	var out: Array[String] = []
	if view.closed:
		out.append_array(["pad", "pocket", "revolve", "groove"] if solid else ["pad", "revolve"])
	if solid and not view.hole_points().is_empty():
		out.append("hole")
	return out

## The panel has 7 places. The wheel or the voice also has the tools that go away.
## First the tools with little use go away, then the tools that are also in the row "My tools" (mine).
static func fit_row(tools: Array[String], mine: Array) -> Array[String]:
	var out := tools.duplicate()
	for t: String in ["taper", "copy_sketch", "change_plane", "screw_post", "screws", "place"] + mine + ["shell", "hole", "make_variable", "copy_feature", "hide_feature"]:
		if out.size() > 7:
			out.erase(t)
	return out

## The flat face around the opening of the last "Shell", as an element of the selection. {}: there is none, or more than one.
func rim() -> Dictionary:
	var id: int = part.last_feature()
	if ui._feature(id).get("type", "") != "shell":
		return {}
	var made: Array = part.preview._faces_of(id)
	if made.is_empty():
		return {}
	var out := {}
	var body: int = made[0][0]
	for i in (ui.cad.exec({"cmd": "face_features", "body": body}).get("features", []) as Array).size():
		var s := {"kind": "face", "body": body, "n": i + 1}
		if _is_rim(s):
			if not out.is_empty():
				return {}
			out = s
	return out

## True if this face is on the outside, and a face in the hollow space of a "Shell" touches its plane. The result stays in s.
func _is_rim(s: Dictionary) -> bool:
	if not s.has("rim"):
		s["rim"] = false
		var hollow: Array = []
		for f: Dictionary in ui.state.get("features", []):
			if f.get("type", "") == "shell":
				hollow.append_array(part.preview._faces_of(int(f["id"])).filter(func(q: Array) -> bool: return q[0] == s["body"]))
		var r: Dictionary = ui.cad.exec({"cmd": "face_info", "body": s["body"], "face": s["n"]}) if not hollow.is_empty() and not [s["body"], s["n"]] in hollow else {}
		if r.get("planar", false):
			var n := U.v3(r["normal"])
			var at := U.v3(r["origin"])
			var box: AABB = part.bodies[s["body"]]["mesh"].get_aabb()
			if (box.get_support(n) - at).dot(n) < 1e-2:
				s["rim"] = hollow.any(func(q: Array) -> bool:
					return Array(ui.cad.face_triangles(q[0], q[1])).any(func(p: Vector3) -> bool: return absf((p - at).dot(n)) < 1e-3))
	return s["rim"]
