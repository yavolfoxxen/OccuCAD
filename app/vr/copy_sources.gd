# SPDX-License-Identifier: LGPL-2.1-or-later
# The features that a mirror or a pattern can copy. The axis or the plane of a mirror, a pattern or a split.
extends RefCounted

const U := preload("util.gd")

const NO := ["sketch", "datum", "fillet", "chamfer", "shell", "boolean", "draft", "thread", "transform", "place", "split", "lid", "pins", "hinge", "scale", "remove", "remove_faces", "move_faces"]
const PATTERNS := ["mirror", "polar", "linear", "path_pattern", "point_pattern"]
const WAYS := {
	"linear": {"text": "Direction", "field": "axis", "all": ["X", "Y", "Z"], "first": "X"},
	"polar": {"text": "Axis", "field": "axis", "all": ["X", "Y", "Z"], "first": "Z"},
	"mirror": {"text": "Plane", "field": "plane", "all": ["XY", "XZ", "YZ"], "first": "YZ"},
	"split": {"text": "Plane", "field": "plane", "all": ["XY", "XZ", "YZ"], "first": "XY"},
}

## The sources of a pattern. Empty: it copies the full solid.
static func of(f: Dictionary) -> Array[int]:
	var out: Array[int] = []
	out.assign(f.get("sources", [f["source"]] if int(f.get("source", 0)) != 0 else []).map(func(i: Variant) -> int: return int(i)))
	return out

## A pattern of a full solid, or with a new solid, is not a part that the user can copy alone.
static func can(f: Dictionary) -> bool:
	if f.get("type") in PATTERNS:
		return f.get("op", "add") != "new" and not of(f).is_empty()
	return not f.is_empty() and not f.get("type") in NO

## Adds the first shape of each pattern. Thus two line patterns make rows and columns.
static func full(ui: Variant, l: Array[int]) -> Array[int]:
	var out: Array[int] = []
	for id in l:
		var f: Dictionary = ui._feature(id)
		for i: int in (full(ui, of(f)) if f.get("type") in PATTERNS else [] as Array[int]) + ([id] as Array[int]):
			if not i in out:
				out.append(i)
	return out

## The row of the table for the axis or the plane. Each push gives the next one. "Select" uses an element of the model.
## datum: the plane is a construction plane.
static func rows(f: Dictionary, datum := false) -> Array:
	var type := str(f.get("type", ""))
	if not WAYS.has(type):
		return []
	var w: Dictionary = WAYS[type]
	var k: String = w["field"]
	var now := "A face" if f.has("plane_body") or f.has("axis_face") else "An edge" if f.has("axis_body") else "Construction" if f.has("axis_datum") or datum else "A sketch" if int(f.get("plane_sketch", 0)) != 0 or type == "split" and int(f.get("sketch", 0)) != 0 else str(f.get(k, w["first"]))
	return [[{"text": w["text"], "w": 0.5}, {"id": "pattern_way", "text": now, "w": 0.25}, {"id": "pattern_pick", "text": "Select", "w": 0.25, "align": 1}]]

## The fields for the next axis or plane. After an edge, a face or a sketch, the first one comes.
static func next_way(f: Dictionary) -> Dictionary:
	var w: Dictionary = WAYS[f["type"]]
	var k: String = w["field"]
	var all: Array = w["all"]
	var other: bool = f.has("axis_datum") or f.has("plane_body") or f.has("axis_body") or int(f.get("plane_sketch", 0)) != 0 or f["type"] == "split" and int(f.get("sketch", 0)) != 0
	return {k: w["first"] if other else all[(all.find(str(f.get(k, w["first"]))) + 1) % all.size()]}

## The fields for the element h that the user selects for a finished feature.
static func changed(ui: Variant, part: Variant, h: Dictionary) -> Dictionary:
	var f: Dictionary = ui._feature(int(part.data["feature"]))
	var split: bool = f.get("type", "") == "split"
	match str(h["kind"]):
		"datum":
			return {"axis2_datum" if part.data.has("second") else "axis_datum": h["id"]} if h["datum"] == "axis" else {"plane_sketch": h["id"]}.merged({"distance": "0"} if split else {})
		"axis":
			return {"axis2" if part.data.has("second") else "axis": h["axis"]}
		"plane":
			return {"plane": h["plane"]}.merged({"distance": "0"} if split else {})
		_ when part.want() == "axis":
			var k := "axis2_" if part.data.has("second") else "axis_"
			return {k + "body": h["body"], k + str(h["kind"]): h["n"]}
	return {"plane_body": h["body"], "plane_face": h["n"]}.merged({"distance": to_middle(ui, part, h) if h["body"] == int(f["body"]) else "0"} if split else {})

## A plane at the outer side does not divide the solid. This is the distance from the face h to the middle.
static func to_middle(ui: Variant, part: Variant, h: Dictionary) -> String:
	var box: AABB = part.bodies[h["body"]]["mesh"].get_aabb()
	var q: Dictionary = ui.cad.exec({"cmd": "face_info", "body": h["body"], "face": h["n"]})
	var n := U.v3(q["normal"])
	return U.expr(-snappedf((U.v3(q["origin"]) - box.get_support(-n)).dot(n) * 0.5, 0.5))
