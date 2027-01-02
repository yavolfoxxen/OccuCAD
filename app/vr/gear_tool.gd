# SPDX-License-Identifier: LGPL-2.1-or-later
# A second gear that turns with a first gear. It is on a circle around it, and the core calculates the position of its teeth.
extends RefCounted

const U := preload("util.gd")

## The buttons at the bottom of the table of a gear. A ring has no clone, because two rings do not turn together.
static func buttons(f: Dictionary) -> Array:
	if f.get("rack", false) or f.get("worm", false):   # The core does not put a gear beside them.
		return []
	var green := Color("20734a")
	if is_bevel(f):   # The first gear has the number of teeth of the second one.
		return [{"id": "bevel_gear", "text": "Add the second gear", "w": 0.45, "align": 1, "bg": green}]
	var ring: bool = f.get("internal", false)
	var out := [] if ring else [{"id": "clone_gear", "text": "Clone", "w": 0.18, "align": 1, "bg": green}]
	out.append({"id": "second_gear", "text": "Add a gear", "w": 0.27, "align": 1, "bg": green})
	if not ring:
		out.append({"id": "second_gear:rack", "text": "Add a rack", "w": 0.25, "align": 1, "bg": green})
		if can_have_worm(f):
			out.append({"id": "second_gear:worm", "text": "Add a worm", "w": 0.27, "align": 1, "bg": green})
	return out

## A worm needs slanted teeth, and only the first gear can change its slant.
static func can_have_worm(f: Dictionary) -> bool:
	return not f.get("herringbone", false) and (not f.has("mate") or str(f.get("usual", {}).get("helix", 0)).to_float() != 0.0)

## The sizes that the user can add. Without them, a second gear has the values of the first gear.
static func more_sizes(f: Dictionary) -> Array:
	if f.get("worm", false):
		return ["height", "backlash", "bore"]
	if is_bevel(f):
		return ["height", "backlash", "bore"] if f.has("mate") else ["bevel", "shaft", "pressure", "backlash", "angle", "bore"]
	var bevel := ["bevel"] if has_option(f, "bevel") else []
	return bevel + (["height", "backlash"] if f.has("mate") else ["pressure", "backlash", "helix", "angle"]) + ["rim" if f.get("internal", false) or f.get("rack", false) else "bore"]

static func is_bevel(f: Dictionary) -> bool:
	return f.has("bevel") or int(f.get("usual", {}).get("bevel", 0)) > 0

## False if this option is not for this gear.
static func has_option(f: Dictionary, o: String) -> bool:
	if is_bevel(f) or f.get("worm", false):
		return false
	match o:
		"bevel":
			return not f.has("mate") and not f.get("internal", false) and not f.get("rack", false) and str(f.get("helix", "0")) == "0"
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

const SLANT := "5.739"   # The worm of a straight gear then has a diameter of 10 modules, which is usual.

## The commands for a worm. A gear with straight teeth first gets a small slant.
static func worm(all: Array, id: int, starts: String) -> Array:
	var f := _of(all, id)
	var first: Array = [{"cmd": "feature.edit", "feature": id, "helix": SLANT}] if not f.has("mate") and str(f.get("helix", "0")) == "0" else []
	return first + [second(all, id, starts).merged({"worm": true})]

## A gear with the same teeth and the same hole.
static func clone(all: Array, id: int) -> Dictionary:
	var f := _of(all, id)
	var c := second(all, id, str(f["teeth"]))
	for k: String in ["bore"] + (["height", "backlash"] if f.has("mate") else []):
		if str(f.get(k, "")) != "":
			c[k] = f[k]
	return c

static func second(all: Array, id: int, teeth: String) -> Dictionary:
	var c := {"cmd": "feature.add", "type": "gear", "op": "new", "mate": id, "around": _free(all, id)}
	return c if teeth == "" else c.merged({"teeth": teeth})

## The second gear of a bevel pair. It has the same hole.
static func bevel(all: Array, id: int) -> Dictionary:
	var c := second(all, id, "")
	return c.merged({"bore": _of(all, id)["bore"]}) if str(_of(all, id).get("bore", "")) != "" else c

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
	if f.has("mate") and is_bevel(f):   # The first gear is at its X axis.
		start = 180.0
		used.append(0.0)
	elif f.has("mate") and not f.get("internal", false) and not _of(all, int(f["mate"])).get("internal", false):
		used.append(start + 180.0)   # The first gear is there.
	for g: Dictionary in all:
		if int(g.get("mate", 0)) == id:
			used.append(str(g.get("around", "0")).to_float())
	for space: float in [59.0, 1.0]:   # Two gears need some space between them. Without a sufficient space, the direction must only be different.
		for turn: float in [0.0, 90.0, -90.0, 180.0, 45.0, -45.0, 135.0, -135.0]:
			var at := wrapf(start + turn, -180.0, 180.0)
			if used.all(func(u: float) -> bool: return absf(wrapf(u - at, -180.0, 180.0)) > space):
				return U.num(180.0 if at == -180.0 else at, 3)
	return U.num(start, 3)
