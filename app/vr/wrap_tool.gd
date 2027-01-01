# SPDX-License-Identifier: LGPL-2.1-or-later
# "Wrap": puts a sketch or a text on a round face.
extends "solid_tool.gd"

## A sketch that touches a round face already gives this face.
func skips(step: String, data: Dictionary) -> bool:
	return step == "wrapped" and part.ui._feature(int(data.get("sketch", 0))).get("plane_kind", "") == "tangent"

func question(step: String) -> Array:
	return ["Height. Minus: cut into the solid", "1", "mm"] if step == "height" else []

func command(_tool: String, d: Dictionary, _op: String) -> void:
	d["type"] = "wrap"
	d.merge(height(d["height"]), true)

## The number that the user typed -> the fields for the core. Minus is a cut.
static func height(typed: String) -> Dictionary:
	var h := typed.strip_edges()
	if not h.begins_with("-"):
		return {"height": h, "op": "add"}
	var rest := h.trim_prefix("-")
	return {"height": "-(%s)" % h if "+" in rest or "-" in rest else rest, "op": "cut"}
