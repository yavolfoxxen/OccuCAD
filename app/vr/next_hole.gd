# SPDX-License-Identifier: LGPL-2.1-or-later
# A screw goes through one solid into a different solid. The table of its hole gets a row that makes the hole for the thread there.
# The two holes use one sketch, so they stay in line.
extends RefCounted

const U := preload("util.gd")
const SketchView := preload("sketch_view.gd")
const BUTTONS := ["next_hole"]
const DEPTH := 3.0          # The length of the thread in screw diameters, the same as in "Lid" and "Screw post"
const LET_THROUGH := ["fine", "normal", "coarse"]

var ui: Node3D

## The next solid on the line of a hole: {body, start, thick}, or {}. start: the distance from the sketch. thick: the length of the line in the solid
func find(f: Dictionary) -> Dictionary:
	var sk := int(f.get("sketch", 0))
	if f.get("type", "") != "hole" or str(f.get("screw", "")) == "" or not f.get("fit", "normal") in LET_THROUGH or not f.get("through", false) \
			or str(f.get("nut", "")) != "" or f.get("suppressed", false) or not ui.part.sketches.has(sk):
		return {}
	var used := [int(f.get("body", 0))]   # The solids that have a hole from this sketch
	for g: Dictionary in ui.state.get("features", []):
		if g.get("type", "") == "hole" and int(g.get("sketch", 0)) == sk:
			used.append(int(g.get("body", 0)))
	var v: SketchView = ui.part.sketches[sk]
	var t := SketchView.frame(v.data)
	var d := -t.basis.z
	var far: float = _size(int(f.get("body", 0)))
	var best := {}
	for p: Dictionary in v.points:
		var kind: String = v.types.get(p["geo"], "")
		if kind != "point" and not (kind == "circle" and p["pos"] == 3 and not v.guides.has(p["geo"])):
			continue
		var o := t * Vector3(p["p"].x, p["p"].y, 0.0)
		for b: int in ui.part.bodies:
			if b in used or not ui.part.bodies[b]["solid"] or ui.part.is_hidden(b):
				continue
			var a: Dictionary = ui.cad.pick_ray(b, o, d)
			if a.is_empty() or (a["normal"] as Vector3).dot(d) > 0.0:   # The sketch is in this solid.
				continue
			var start := o.distance_to(a["position"])
			if start > far or (not best.is_empty() and start >= best["start"]):
				continue
			var e: Dictionary = ui.cad.pick_ray(b, a["position"] + d * 1e-2, d)
			if not e.is_empty():
				best = {"body": b, "start": start, "thick": (a["position"] as Vector3).distance_to(e["position"])}
	return best

func _size(body: int) -> float:
	return (ui.part.bodies[body]["mesh"] as ArrayMesh).get_aabb().size.length() if ui.part.bodies.has(body) else 0.0

## The row for the table of this hole
func rows(f: Dictionary) -> Array:
	var n := find(f)
	if n.is_empty():
		return []
	return [[{"text": "Below: " + ui.part.solid_name(n["body"]), "w": 0.5}, {"id": "next_hole", "text": "Make the thread hole", "w": 0.5, "align": 1, "bg": Color("20734a")}]]

## The text after a new hole, or ""
func hint(f: Dictionary) -> String:
	var n := find(f)
	return "" if n.is_empty() else " The table of this hole can also make the thread hole in %s." % ui.part.solid_name(n["body"])

## A cell of the table. Gives the result of the core.
func press(_k: String, _a: String) -> Dictionary:
	return make(ui._feature(ui._shown))

func make(f: Dictionary) -> Dictionary:
	var n := find(f)
	if n.is_empty():
		return {}
	var c := {"cmd": "feature.add", "type": "hole", "sketch": int(f["sketch"]), "body": n["body"], "screw": f["screw"], "fit": "thread"}
	var deep := DEPTH * str(f["screw"]).trim_prefix("M").to_float()
	if n["thick"] <= deep + 1.0:   # A bottom of less than 1 mm is too thin.
		c["through"] = true
	else:
		c["length"] = U.num(n["start"] + deep, 3)
	var r: Dictionary = ui.exec(c)
	if r.get("ok", false):
		ui.toast("%s has a hole for the thread of %s, %s." % [ui.part.solid_name(n["body"]), f["screw"], "through all" if c.has("through") else U.length(deep) + " deep"])
	return r
