# SPDX-License-Identifier: LGPL-2.1-or-later
# "Printed hinge": joins two solids along an edge. The core finds the second solid and the number of round parts.
extends "solid_tool.gd"

func command(_tool: String, d: Dictionary, _op: String) -> void:
	d["type"] = "hinge"

static func rows(f: Dictionary) -> Array:
	return [[{"text": "Space between the solids", "w": 0.5}, {"id": "hinge_space", "text": "No" if f.get("touch", false) else "Yes", "w": 0.5}]]
