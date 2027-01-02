# SPDX-License-Identifier: LGPL-2.1-or-later
# One constraint for all selected elements. The first element is the master. A second push of a constraint that is there removes it.
extends RefCounted

const Actions := preload("actions.gd")
const MANY := {"parallel": ["L"], "equal": ["L", "C", "E"], "horizontal": ["L", "P"], "vertical": ["L", "P"], "same_line": ["LP"], "same_centre": ["C"], "even": ["P", "L", "C"]}
const ALWAYS := ["same_line", "same_centre", "even"]   # The core needs one command for each of these, also with two elements.

var ui: Node3D
var _key := ""
var _on := {}

## True if the constraint can use all elements with these letters (see letter() in sketch_editor.gd).
static func fits(t: String, k: Array) -> bool:
	if k.size() < (3 if t == "even" else 2):
		return false
	for l: String in MANY.get(t, []):
		if k.all(func(c: String) -> bool: return c in l) and (t != "same_line" or "L" in k):
			return true
	return false

## True if all these lines have almost the same direction. Only then, the hand panel offers "Same line" and "Equal distances".
static func same_direction(lines: Dictionary, refs: Array) -> bool:
	var first := Vector2.ZERO
	for r: Dictionary in refs:
		var l: PackedVector2Array = lines.get(int(r["geo"]), PackedVector2Array())
		if l.size() < 2:
			return false
		var d := (l[-1] - l[0]).normalized()
		if first == Vector2.ZERO:
			first = d
		if absf(first.cross(d)) > 0.1:
			return false
	return true

func uses(t: String, refs: Array) -> bool:
	return t in ALWAYS or (t == "symmetric" and refs.size() == 3 and ui.sketch.letter(refs[0]) != "P") or (MANY.has(t) and refs.size() > (1 if t in ["horizontal", "vertical"] and ui.sketch.letter(refs[0]) == "L" else 2))

func apply(t: String, refs: Array) -> void:
	var r: Dictionary = ui.exec({"cmd": "sketch.constrain_all", "type": t, "refs": refs})
	if r.get("ok", false):
		var left := int(r.get("left", 0))
		ui.toast("%s: complete." % Actions.label(t) if left == 0 else "%s: %d of the elements do not agree with the other constraints." % [Actions.label(t), left], left > 0)

## The constraints of this type between the selected elements
func have(t: String) -> Array:
	var geos := {}
	for r: Dictionary in ui.sketch.selection:
		geos[int(r.get("geo", 0))] = true
	var type: String = {"same_line": "point_on", "same_centre": "coincident"}.get(t, t)
	var out: Array = []
	for k: Dictionary in ui.sketch.view.data.get("constraints", []):
		if k["type"] != type or (t == "same_centre" and not (int(k["a"]["pos"]) == 3 and int(k["b"]["pos"]) == 3)):
			continue
		if ["a", "b", "c"].all(func(f: String) -> bool: return not k.get(f) is Dictionary or int(k[f].get("geo", 0)) == 0 or geos.has(int(k[f]["geo"]))):
			out.append(int(k["id"]))
	return out

func _number(t: String, refs: Array) -> int:
	var n := refs.size()
	match t:
		"same_line":
			return refs.reduce(func(a: int, r: Dictionary) -> int: return a + (2 if ui.sketch.letter(r) == "L" else 1), 0) - 2
		"even":
			return n - 2
		"symmetric":
			return 1
		"horizontal", "vertical":
			return n if ui.sketch.letter(refs[0]) == "L" else n - 1
	return n - 1

## The constraints that all selected elements have already: {id: true}. The hand panel marks them.
func on() -> Dictionary:
	var key := "%s %d" % [ui.sketch.selection, ui.sketch.revision]
	if key == _key:
		return _on
	_key = key
	_on = {}
	if not ui.sketch.selection.is_empty():
		for t: String in MANY.keys() + ["symmetric", "perpendicular", "tangent"]:
			var r: Array = ui.sketch.fit(t)
			if not r.is_empty() and have(t).size() >= _number(t, r):
				_on[t] = true
	return _on

## Removes a marked constraint. Gives false if it has no mark.
func remove(t: String) -> bool:
	if not on().has(t):
		return false
	ui.exec({"cmd": "group.begin", "name": "Delete"}, true)
	for id: int in have(t):
		ui.exec({"cmd": "sketch.unconstrain", "constraint": id})
	ui.exec({"cmd": "group.end"}, true)
	ui.toast("%s: removed." % Actions.label(t))
	return true
