# SPDX-License-Identifier: LGPL-2.1-or-later
# The questions of a tool that are more than one number: taper, wall, bolt, gap, chamfer and screw.
extends RefCounted

const U := preload("util.gd")

var ui: Node3D
var part: RefCounted

## Asks for the angle of the sides of the pad or the pocket: the one that the user pulls now, or a finished one.
func _ask_taper() -> void:
	var said := U.pad_input(part.spoken, "\u00b0") if part.spoken != "" else ""   # "Taper five"
	part.spoken = ""
	part.spoken2 = ""
	if not part.can("taper"):
		ui.toast("Select a face of a pad or a pocket first.", true)
		return
	var title := "Angle of the sides. Plus: smaller at the end"
	if part.tool == "select":
		var id: int = part.target()
		if said != "":
			ui.exec({"cmd": "feature.edit", "feature": id, "taper": said})
			return
		var now := str(ui._feature(id).get("taper", ""))
		ui.ask_live(title, now if now != "" else "3", func(e: String) -> Dictionary: return {"cmd": "feature.edit", "feature": id, "taper": e}, "\u00b0")
		return
	if said != "":
		part.data["taper"] = said
		return
	ui.ask(title, part.data.get("taper", "3"), func(e: String) -> void:
		part.data["taper"] = e
		part._pull_from = null, "\u00b0")   # The pull continues from the same length.

## The pad or the pocket that the user pulls now, or a finished one, stops at the next face.
func to_next() -> void:
	if not part.can("to_next"):
		ui.toast("Select a face of a pad or a pocket first.", true)
	elif part.tool == "select":
		if ui.exec({"cmd": "feature.edit", "feature": part.target(), "to_next": true}).get("ok", false):
			ui.toast("The shape stops at the next face.")
			ui.tick(0.6)
	else:
		part.side = part.TO_NEXT
		part._pull_done("")

## Asks for the thickness of a pad or a pocket along the lines of the sketch. Then the pull starts.
func _ask_wall(size: String = "") -> void:
	var a: Array = part.ASK["thin"]
	ui.ask(a[0], U.start_value(a[1], a[2]), func(e: String) -> void:
		part.data["thin"] = e
		part.data.erase("areas")
		part.spoken = size
		part.step = 0
		part._advance(), a[2], part.cancel)

## Reads the outline of the wall from the core. Gives false if the wall is not possible.
func _show_wall() -> bool:
	part._wall.clear()
	var r: Dictionary = ui.cad.exec({"cmd": "sketch.wall", "sketch": part.data["sketch"], "thin": part.data["thin"], "thin_side": part.wall_side})
	for c: Array in r.get("lines", []):
		var l := PackedVector2Array()
		for i in range(0, c.size() - 1, 2):
			l.append(Vector2(c[i], c[i + 1]))
		if l.size() > 1:
			part._wall.append(l)
	if not r.get("ok", false):
		ui.toast(str(r.get("error", "")), true)
	return r.get("ok", false)

## The purple key selects if the second solid stays. The user then sees the two parts together.
func _ask_keep() -> void:
	ui.keypad.add_extra("Second solid: %s" % ("stays" if part.data.get("keep", false) else "removed"), func() -> void:
		part.data["keep"] = not part.data.get("keep", false)
		var typed: String = ui.keypad.text
		ui.ask(part.ASK["clearance"][0], typed, func(e: String) -> void:
			part.data["clearance"] = e
			part._advance(), part.ASK["clearance"][2], part.cancel)
		_ask_keep())

## The purple key changes the type of the fillet or the chamfer. For two types, the pad then asks for the second value.
func _ask_chamfer(v: String) -> void:
	var what := "Radius" if part.tool == "fillet" else "Size of the chamfer"
	var types: Array = part.FILLETS if part.tool == "fillet" else part.CHAMFERS
	ui.ask(what if part.chamfer_type == 0 else "First " + what.to_lower(), v, func(e: String) -> void:
		part.data["radius"] = e
		if part.chamfer_type == 0:
			part._advance()
			return
		var turn: bool = part.chamfer_type == 2
		ui.ask("Angle from the first face" if turn else "Radius at the other end" if part.tool == "fillet" else "Second size of the chamfer", "30" if turn else e, func(q: String) -> void:
			part.data["angle" if turn else "radius2"] = q
			part.data.erase("radius2" if turn else "angle")   # The user can say the other one first.
			part._advance(), "\u00b0" if turn else "mm", part.cancel), "mm", part.cancel)
	ui.keypad.add_extra("Type: %s" % types[part.chamfer_type].to_lower(), func() -> void:
		part.chamfer_type = (part.chamfer_type + 1) % types.size()
		_ask_chamfer(ui.keypad.text))

## The user selected a screw in the table. The core then sets the diameters. {}: type the diameter.
func use_screw(size: Dictionary, fit: String) -> void:
	part._screw = size
	if size.is_empty():
		part.step -= 1
	else:
		part.data["diameter"] = ""
		part.data["screw"] = size["screw"]
		part.data["fit"] = fit
		if fit == "insert":   # The table also gives the depth.
			part.step += 1
			part.side = 0
			part.head = 0
	part._advance()

## The standard pitch for a cylinder or a hole. A hole has the inner diameter of the thread.
func _pitch(body: int, face: int) -> float:
	var r: Dictionary = ui.cad.exec({"cmd": "face_info", "body": body, "face": face})
	var d := 2.0 * float(r.get("radius", 4.0))
	var hole: bool = ui._feature(int(r.get("feature", 0))).get("type", "") == "hole"
	var best := INF
	var out := 1.0
	for t: Array in part.THREADS:
		var off := absf(t[0] - 1.0825 * t[1] - d)
		if not hole:
			off = minf(off, absf(t[0] - d))
		if off < best:
			best = off
			out = t[1]
	return out
