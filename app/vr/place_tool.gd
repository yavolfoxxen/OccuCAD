# SPDX-License-Identifier: LGPL-2.1-or-later
# "Put on solid": puts an element of a solid on an element of a different solid.
extends RefCounted

const U := preload("util.gd")

var ui: Node3D
var part: RefCounted

## The solid moves immediately, so the user sees the new position. Then the user can change it.
func _place(h: Dictionary) -> void:
	var pair := _pair(part.data["own"], h)
	var r: Dictionary = ui.exec({"cmd": "feature.add", "type": "place", "body": part.data["body"], "to_body": h["body"], "pairs": [pair]})
	if not r.get("ok", false):
		return
	part.picks.clear()
	part.data = {"body": part.data["body"], "to_body": h["body"], "feature": int(r["feature"]), "pairs": [pair], "good": [pair]}
	ui._toast_t = 0.0   # The instruction must be visible.
	part.step += 1
	ui.tick(0.6)

static func _pair(own: Dictionary, h: Dictionary) -> Dictionary:
	return own.merged({"to_" + str(h["kind"]): h["n"], "flip": false})

## The second and the third pair. The movement of the solid does not change the numbers of its faces.
func _next_pair(h: Dictionary) -> void:
	if not h["body"] in [part.data["body"], part.data["to_body"]]:
		ui.toast("Select one of the two solids.", true)
		return
	if part.data["pairs"].size() == 3:
		ui.toast("Three pairs are the maximum.", true)
		return
	var own: bool = h["body"] == part.data["body"]
	var first: Dictionary = part.data.get("half", {})
	if first.is_empty() or (first["body"] == part.data["body"]) == own:   # The user can start with one of the two solids.
		part.data["half"] = h
		part.picks.assign([h])
		ui.tick(0.4)
		return
	var mine := h if own else first
	part.data.erase("half")
	part.picks.clear()
	var all: Array = part.data["pairs"] + [_pair({mine["kind"]: mine["n"]}, first if own else h)]
	if ui.exec({"cmd": "feature.edit", "feature": part.data["feature"], "pairs": all}).get("ok", false):
		part.data["pairs"] = all
		ui.tick(0.6)

func _adjust(main: Variant) -> void:
	var id := int(part.data["feature"])
	if main.step.y != 0:   # The last pair turns over.
		var all: Array = part.data["pairs"].duplicate(true)
		all[-1]["flip"] = not all[-1]["flip"]
		if ui.exec({"cmd": "feature.edit", "feature": id, "flips": all.map(func(p: Dictionary) -> bool: return p["flip"])}).get("ok", false):
			part.data["pairs"] = all
			ui.tick(0.3)
	elif main.step.x != 0:
		var was := str(ui._feature(id).get("angle", ""))
		if was != "" and not was.is_valid_float():
			ui.toast("The angle is an expression. Change it in the table of the feature.", true)
			return
		var a := fposmod(float(was) + 90.0 * main.step.x, 360.0)
		if ui.exec({"cmd": "feature.edit", "feature": id, "angle": "" if a == 0.0 else U.num(a)}).get("ok", false):
			ui.tick(0.3)
	elif main.click_down:
		ui.ask_live("Distance", str(ui._feature(id).get("distance", "0")), func(e: String) -> Dictionary: return {"cmd": "feature.edit", "feature": id, "distance": e})
