# SPDX-License-Identifier: LGPL-2.1-or-later
# "Screw connection": one step makes the holes in all solids that the screws go through. The positions are the same as for "Hole" (hole_places.gd).
extends "solid_tool.gd"

const LidTool := preload("lid_tool.gd")
const ENDS := {"thread": "A thread in the last solid", "insert": "A heat-set insert", "nut": "A nut behind the last solid"}
const FITS := {"fine": "Fine clearance", "normal": "Normal clearance", "coarse": "Coarse clearance"}
const HEADS := {"none": "On the surface", "counterbore": "Counterbore", "countersink": "Countersink"}
const KEEP := ["screw", "fit", "head", "end", "insert"]

func how(step: String, text: String) -> String:
	return "Point to a flat face of the first solid, where the heads of the screws are. Or select a sketch with points or circles." + part.places.how() if step == "points" else text

func command(_tool: String, d: Dictionary, _op: String) -> void:
	d["type"] = "screws"
	for f: Dictionary in part.ui.state.get("features", []):   # The next connection uses the same screw, head and end as the last one.
		if f.get("type", "") == "screws":
			for k: String in KEEP:
				d.erase(k)
				if f.has(k):
					d[k] = f[k]

func send(d: Dictionary) -> Dictionary:
	return part.commands.on_face(d, "Screw connection") if d.has("spot") else part.ui.exec(d)

## The sizes that the core can calculate, or that the user can add
static func more_sizes(f: Dictionary) -> Array:
	match f.get("end", "thread"):
		"nut":
			return ["length", "nut_gap", "nut_angle"]
		"insert":
			return ["length", "depth", "insert_diameter"]
	return ["length", "depth"]

## solid: gives the name of a solid.
static func rows(f: Dictionary, solid: Callable, length: Callable) -> Array:
	var now: Dictionary = f.get("usual", {})
	var out := [
		[{"text": "Screw", "w": 0.4}, {"id": "screws", "text": _screw(f, now, length), "w": 0.6}],
		[{"text": "Head", "w": 0.4}, {"id": "lid_head", "text": HEADS[f.get("head", "none")], "w": 0.6}],
		[{"text": "Hole", "w": 0.4}, {"id": "joint_fit", "text": FITS[f.get("fit", "normal")], "w": 0.6}],
		[{"text": "End", "w": 0.4}, {"id": "joint_end", "text": ENDS[f.get("end", "thread")], "w": 0.6}]]
	if f.get("end", "thread") == "insert":
		out.append([{"text": "Insert", "w": 0.4}, {"id": "insert", "text": "Short" if f.get("insert") == "short" else "Long", "w": 0.6}])
	out.append([{"text": "First solid", "w": 0.4}, {"id": "solid", "text": _name(int(f.get("body", now.get("body", 0))), solid), "w": 0.6}])
	out.append([{"text": "Last solid", "w": 0.4}, {"id": "joint_last", "text": _name(int(f.get("last", now.get("last", 0))), solid), "w": 0.6}])
	if now.get("thin", false):
		out.append([{"text": "The last solid is thin for this screw. Use a shorter depth, or a nut.", "w": 1.0, "col": U.C_BAD}])
	return out

static func _name(id: int, solid: Callable) -> String:
	return solid.call(id) if id != 0 else "Select"

static func _screw(f: Dictionary, now: Dictionary, length: Callable) -> String:
	var l := float(now.get("length", 0.0))
	return "%s, length %s" % [f.get("screw", "M3"), length.call(l)] if l > 0.0 else "%s, no usual length fits" % f.get("screw", "M3") if now.has("length") else str(f.get("screw", "M3"))

## The edit for a push on one of these rows
static func edit_for(f: Dictionary, row: String) -> Dictionary:
	return {"fit": LidTool._after(FITS.keys(), f.get("fit", "normal"))} if row == "joint_fit" else {"end": LidTool._after(ENDS.keys(), f.get("end", "thread"))}

## The screw sizes for the table
static func screws(all: Array, length: Callable) -> Array:
	return all.map(func(s: Dictionary) -> Array: return [{"id": "screw:%s" % s["screw"], "text": s["screw"], "w": 0.3, "align": 1}, {"text": "Hole for the screw: %s" % length.call(s["normal"]), "w": 0.7}])
