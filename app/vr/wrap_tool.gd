# SPDX-License-Identifier: LGPL-2.1-or-later
# "Wrap": puts a sketch or a text on a round face.
extends "solid_tool.gd"

const Choice := preload("surface_choice.gd")

## A sketch that touches a round face already gives this face.
func skips(step: String, data: Dictionary) -> bool:
	return step == "wrapped" and part.ui._feature(int(data.get("sketch", 0))).get("plane_kind", "") == "tangent"

func question(step: String) -> Array:
	return ["Height", "1", "mm"] if step == "height" else []

func ask(step: String) -> bool:
	if step != "height":
		return false
	var c := Choice.make("raised")
	part.ui.ask("Height", U.start_value("1", "mm"), func(e: String) -> void:
		if Choice.refused(part.ui, e):
			part.cancel()
			return
		part.data["height"] = e
		part.data["op"] = "cut" if c["value"] == "cut" else "add"
		part._advance(), "mm", part.cancel)
	part.ui.keypad.add_choice(c)
	return true

func command(_tool: String, d: Dictionary, _op: String) -> void:
	d["type"] = "wrap"
	d.merge(height(d["height"], d.get("op", "add")), true)

## The number that the user typed -> the fields for the core
static func height(typed: String, op: String = "add") -> Dictionary:
	return {"height": typed.strip_edges(), "op": op}
