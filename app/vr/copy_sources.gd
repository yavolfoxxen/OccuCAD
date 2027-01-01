# SPDX-License-Identifier: LGPL-2.1-or-later
# The features that a mirror or a pattern can copy.
extends RefCounted

const NO := ["sketch", "fillet", "chamfer", "shell", "boolean", "draft", "thread", "transform", "place", "split", "lid", "pins", "hinge", "scale", "remove_faces", "move_faces"]
const PATTERNS := ["mirror", "polar", "linear", "path_pattern", "point_pattern"]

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
