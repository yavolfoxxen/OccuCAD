# SPDX-License-Identifier: LGPL-2.1-or-later
# "Screw post": posts with the correct hole for a screw, an insert or a nut. The positions are the same as for "Hole" (hole_places.gd).
extends "solid_tool.gd"

const LidTool := preload("lid_tool.gd")
const SCREWS := ["M2", "M2.5", "M3", "M4", "M5", "M6", "M8", "M10"]

var screw := "M3"   # The next posts use the same screw.

func how(step: String, text: String) -> String:
	return "Point to a flat face, or select a sketch with points or circles. Each one becomes a post." + part.places.how() if step == "points" else text

func ask(step: String) -> bool:
	if step != "height":
		return false
	_ask(U.start_value("10", "mm"))
	return true

## The purple key selects the screw.
func _ask(v: String) -> void:
	part.ui.ask("Height of the posts", v, func(e: String) -> void:
		part.data["height"] = e
		part._advance(), "mm", part.cancel)
	part.ui.keypad.add_extra("Screw: %s" % screw, func() -> void:
		screw = SCREWS[(SCREWS.find(screw) + 1) % SCREWS.size()]
		_ask(part.ui.keypad.text))

func command(_tool: String, d: Dictionary, _op: String) -> void:
	d["type"] = "screw_post"
	d["screw"] = screw

func send(d: Dictionary) -> Dictionary:
	return part.commands.on_face(d, "Screw post") if d.has("spot") else part.ui.exec(d)

## The sizes that the core can calculate, or that the user can add
static func more_sizes(f: Dictionary) -> Array:
	return ["post", "post_depth", "foot"] + (["nut_angle"] if f.get("post_fit", "thread") == "nut" else [])

static func rows(f: Dictionary) -> Array:
	return [
		[{"text": "Screw", "w": 0.4}, {"id": "screws", "text": f.get("screw", "M3"), "w": 0.6}],
		[{"text": "Holes", "w": 0.4}, {"id": "lid_fit", "text": LidTool.FITS[f.get("post_fit", "thread")], "w": 0.6}]]

## The screw sizes for the table
static func screws(all: Array, length: Callable) -> Array:
	return all.map(func(s: Dictionary) -> Array: return [{"id": "screw:%s" % s["screw"], "text": s["screw"], "w": 0.3, "align": 1}, {"text": "Hole for a thread: %s" % length.call(s["thread"]), "w": 0.7}])
