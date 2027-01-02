# SPDX-License-Identifier: LGPL-2.1-or-later
# The sizes of the selected element, and the distance between two elements.
extends RefCounted

const U := preload("util.gd")

var ui: Node3D
var part: RefCounted

## Sizes of the selected element, or the measurement between two elements.
func facts() -> String:
	if part.tool != "select" or part.sel.is_empty() or part.sel[0]["kind"] == "sketch":
		return ""
	if part.sel.size() == 2:
		var m := _between()
		if m.is_empty():
			return ""
		var t := "Distance %s" % U.length(m["distance"], 2)
		if m.has("centers"):   # Between two holes, this is the size that the user needs.
			t = "From the centre %s, shortest distance %s" % [U.length(m["centers"], 2), U.length(m["distance"], 2)]
		if m.has("angle"):
			t += ", parallel" if absf(m["angle"]) < 0.005 else ", angle %s\u00b0" % U.num(m["angle"], 2)
		return t
	if part.sel.size() != 1:
		return ""
	var s: Dictionary = part.sel[0]
	if not s.has("facts"):
		var r: Dictionary = ui.cad.exec({"cmd": s["kind"] + "_info", "body": s["body"], s["kind"]: s["n"]})
		var out := ""
		if r.get("ok", false):
			var radius := float(r.get("radius", 0.0))
			out = "Diameter %s, " % U.length(radius * 2.0, 2) if radius > 0.0 else ""
			s["feature"] = int(r.get("feature", 0))
			s["round"] = s["kind"] == "face" and str(r.get("kind", "")) == "cylinder"
			s["value"] = ["diameter", radius * 2.0] if radius > 0.0 else ["length", float(r["length"])] if s["kind"] == "edge" else ["area", float(r["area"])]
			if s["kind"] == "edge":
				out += "length %s" % U.length(r["length"], 2)
			else:
				out += "area %s in\u00b2" % U.num(float(r["area"]) / (U.INCH * U.INCH), 3) if U.inches else "area %s mm\u00b2" % U.num(r["area"], 1)
				var b: Dictionary = ui.cad.exec({"cmd": "measure", "body": s["body"]})
				if b.get("ok", false):
					var v := float(b["volume"])
					out += ", size of the solid %s" % U.box_size(U.v3(b["max"]) - U.v3(b["min"]))
					var g: float = ui.weight.grams(int(s["body"]))
					if g > 0.0:
						out += ", weight %s (%s)" % [ui.weight.text(g), ui.weight.name_of(part.look(int(s["body"])))]
					var f: Dictionary = ui._feature(int(s["feature"]))
					if f.has("pitch_diameter"):
						out += ", pitch diameter of the gear %s" % U.length(float(f["pitch_diameter"]))
					if U.inches:
						out += ", volume %s in\u00b3" % U.num(v / (U.INCH * U.INCH * U.INCH), 3)
					else:
						out += ", volume %s" % (U.num(v / 1000.0, 2) + " cm\u00b3" if v >= 1000.0 else U.num(v, 1) + " mm\u00b3")
			out = out.left(1).to_upper() + out.substr(1)
		s["facts"] = out
	return s["facts"]

## Name and value of the measurement, for a variable. Two elements that touch give the angle. Gives [] if there is no measurement.
func measured() -> Array:
	if facts() == "":
		return []
	if part.sel.size() == 1:
		return part.sel[0].get("value", [])
	var m := _between()
	if m.has("centers"):
		return ["distance", float(m["centers"])]
	if float(m["distance"]) < 1e-6:
		return ["angle", float(m["angle"])] if m.has("angle") else []
	return ["distance", float(m["distance"])]

## The core measures only one time for each pair.
func _between() -> Dictionary:
	if part.tool != "select" or part.sel.size() != 2 or part.sel.any(func(s: Dictionary) -> bool: return s["kind"] in ["sketch", "datum"]):
		return {}
	var key := str([part.sel[0]["kind"], part.sel[0]["body"], part.sel[0]["n"]])
	var s: Dictionary = part.sel[1]
	if s.get("pair", "") != key:
		var q: Array = part.sel.map(func(e: Dictionary) -> Dictionary: return {"body": e["body"], e["kind"]: e["n"]})
		var r: Dictionary = ui.cad.exec({"cmd": "measure_between", "a": q[0], "b": q[1]})
		s["pair"] = key
		s["between"] = r if r.get("ok", false) else {}
	return s["between"]
