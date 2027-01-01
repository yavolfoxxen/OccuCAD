# SPDX-License-Identifier: LGPL-2.1-or-later
# "Bolt and nut": its questions, its command and the nut that fits.
extends "solid_tool.gd"

## The number pad has these questions for "Bolt and nut".
const TEXTS := {"diameter": "Diameter of the thread. 6 = M6", "length": "Length without the head", "clearance": "Gap between the threads. 0 = no gap"}

func ask(step: String) -> bool:
	if not TEXTS.has(step):
		return false
	_ask(step, {"diameter": "6", "length": U.start_value("20", "mm"), "clearance": "0.2"}[step])
	return true

## For the diameter, the purple key changes the shape of the head and of the nut.
func _ask(w: String, v: String) -> void:
	part.ui.ask(TEXTS[w], v, func(e: String) -> void:
		part.data[w] = e
		part._advance(), "mm", part.cancel)
	if w == "diameter":
		var round_: bool = part.data.get("head", "") == "round"
		part.ui.keypad.add_extra("Head: %s" % ("round" if round_ else "six sides"), func() -> void:
			part.data["head"] = "hexagon" if round_ else "round"
			_ask(w, part.ui.keypad.text))

## Each thread gets half of the gap.
func command(_tool: String, d: Dictionary, _op: String) -> void:
	d["type"] = "bolt"
	d["op"] = "new"
	d["clearance"] = "(%s) / 2" % d["clearance"] if d["clearance"].to_float() != 0.0 or not d["clearance"].trim_suffix(" in").is_valid_float() else "0"

## The bolt and its nut are one undo step.
func send(d: Dictionary) -> Dictionary:
	part.ui.exec({"cmd": "group.begin", "name": "Bolt and nut"}, true)
	var r: Dictionary = part.ui.exec(d)
	var both: bool = r.get("ok", false) and part.ui.exec(nut_for(d)).get("ok", false)
	part.ui.exec({"cmd": "group.end" if both else "group.cancel"}, true)
	r["ok"] = both
	return r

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
