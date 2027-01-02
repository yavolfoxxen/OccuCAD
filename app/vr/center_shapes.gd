# SPDX-License-Identifier: LGPL-2.1-or-later
# "Centre on face": moves the selected shapes to the middle of the flat face below them, or to the origin if there is no face.
extends RefCounted

const U := preload("util.gd")
const Actions := preload("actions.gd")

static func run(ui: Object, geos: Array) -> bool:
	if geos.is_empty():
		ui.toast("Select the shapes first.", true)
		return false
	var m: Dictionary = ui.cad.exec({"cmd": "sketch.middle", "ids": geos})
	if not m.get("ok", false):
		ui.toast(str(m.get("error", "")), true)
		return false
	var d := U.v2(m["to"]) - U.v2(m["from"])
	var place := "in the middle of the face" if m["face"] else "at the origin of the sketch"
	if d.length() < 1e-4:
		ui.toast("The selection is already %s." % place)
		return true
	ui.exec({"cmd": "group.begin", "name": Actions.label("center_shapes")}, true)
	var ok: bool = ui.exec({"cmd": "sketch.drag", "refs": geos.map(func(g: int) -> Dictionary: return {"geo": g, "pos": 0}), "delta": U.arr(d)}).get("ok", false)
	ui.exec({"cmd": "group.end"}, true)
	if not ok:
		return false
	m = ui.cad.exec({"cmd": "sketch.middle", "ids": geos})
	if U.v2(m.get("from", [0, 0])).distance_to(U.v2(m.get("to", [0, 0]))) > 0.01:
		ui.toast("The constraints do not let the selection go to the middle.", true)
		return false
	ui.toast("The selection is %s." % place)
	return true
