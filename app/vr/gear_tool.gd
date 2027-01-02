# SPDX-License-Identifier: LGPL-2.1-or-later
# A second gear that turns with a first gear. It is on a circle around it, and the core calculates the position of its teeth.
extends RefCounted

const U := preload("util.gd")

## The buttons at the bottom of the table of a gear. A ring has no clone, because two rings do not turn together.
static func buttons(f: Dictionary) -> Array:
	if f.get("rack", false):   # The core does not put a gear beside a rack.
		return []
	var green := Color("20734a")
	var ring: bool = f.get("internal", false)
	return ([] if ring else [{"id": "clone_gear", "text": "Clone", "w": 0.2, "align": 1, "bg": green}]) + [{"id": "second_gear", "text": "Add a gear that fits", "w": 0.45, "align": 1, "bg": green}] + ([] if ring else [{"id": "second_gear:rack", "text": "Add a rack", "w": 0.3, "align": 1, "bg": green}])

## The sizes that the user can add. Without them, a second gear has the values of the first gear.
static func more_sizes(f: Dictionary) -> Array:
	return (["height", "backlash"] if f.has("mate") else ["pressure", "backlash", "helix", "angle"]) + ["rim" if f.get("internal", false) or f.get("rack", false) else "bore"]

## False if this option is not for this gear.
static func has_option(f: Dictionary, o: String) -> bool:
	match o:
		"herringbone":   # Straight teeth do not use it. A second gear has the teeth of the first gear.
			return not f.has("mate") and str(f.get("helix", "0")) != "0"
		"internal":
			return not f.get("rack", false)
		"rack":
			return not f.get("internal", false)
	return true

## A rack is a straight bar with teeth. It touches the circle of the first gear.
static func rack(all: Array, id: int, teeth: String) -> Dictionary:
	return second(all, id, teeth).merged({"rack": true})

## A gear with the same teeth and the same hole.
static func clone(all: Array, id: int) -> Dictionary:
	var f := _of(all, id)
	var c := second(all, id, str(f["teeth"]))
	for k: String in ["bore"] + (["height", "backlash"] if f.has("mate") else []):
		if str(f.get(k, "")) != "":
			c[k] = f[k]
	return c

static func second(all: Array, id: int, teeth: String) -> Dictionary:
	return {"cmd": "feature.add", "type": "gear", "op": "new", "mate": id, "teeth": teeth, "around": _free(all, id)}

static func _of(all: Array, id: int) -> Dictionary:
	for f: Dictionary in all:
		if int(f["id"]) == id:
			return f
	return {}

## A direction without a different gear of this group: in the same line as the gears before, then to the sides.
static func _free(all: Array, id: int) -> String:
	var f := _of(all, id)
	var start := str(f.get("around", "0")).to_float()
	var used: Array = []
	if f.has("mate") and not f.get("internal", false) and not _of(all, int(f["mate"])).get("internal", false):
		used.append(start + 180.0)   # The first gear is there.
	for g: Dictionary in all:
		if int(g.get("mate", 0)) == id:
			used.append(str(g.get("around", "0")).to_float())
	for space: float in [59.0, 1.0]:   # Two gears need some space between them. Without a sufficient space, the direction must only be different.
		for turn: float in [0.0, 90.0, -90.0, 180.0, 45.0, -45.0, 135.0, -135.0]:
			var at := wrapf(start + turn, -180.0, 180.0)
			if used.all(func(u: float) -> bool: return absf(wrapf(u - at, -180.0, 180.0)) > space):
				return U.num(at, 3)
	return U.num(start, 3)
