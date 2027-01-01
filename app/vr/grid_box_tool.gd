# SPDX-License-Identifier: LGPL-2.1-or-later
# "Grid box": its questions, its command and its rows in the table.
extends "solid_tool.gd"

## The number pad has these questions for "Grid box".
const TEXTS := {"columns": "Cells in X. One cell is 42 mm", "rows": "Cells in Y", "units": "Height in units. One unit is 7 mm"}
const START := {"columns": "2", "rows": "1", "units": "6"}
const TYPES := {"box": "Box", "plate": "Plate for the boxes"}
## Only a box has these sizes.
const BOX_ONLY := ["units", "spaces_x", "spaces_y", "unit", "wall"]

func skips(step: String, data: Dictionary) -> bool:
	return step == "units" and data.get("kind", "box") == "plate"

func ask(step: String) -> bool:
	if not TEXTS.has(step):
		return false
	_ask(step, START[step])
	return true

## For the first number, the purple key selects a box or a plate.
func _ask(w: String, v: String) -> void:
	part.ui.ask(TEXTS[w], v, func(e: String) -> void:
		part.data[w] = e
		part._advance(), "", part.cancel)
	if w == "columns":
		var plate: bool = part.data.get("kind", "box") == "plate"
		part.ui.keypad.add_extra("Type: %s" % ("plate" if plate else "box"), func() -> void:
			part.data["kind"] = "box" if plate else "plate"
			_ask(w, part.ui.keypad.text))

func command(_tool: String, d: Dictionary, _op: String) -> void:
	d["type"] = "grid_box"
	d["op"] = "new"
	if d.get("kind", "box") == "box":
		d.merge({"spaces_x": "1", "spaces_y": "1"})

## The sizes that the table also shows, if the user did not type them
static func more_sizes(f: Dictionary) -> Array:
	return (["floor", "grid"] if f.get("kind", "box") == "plate" else ["wall", "floor", "grid", "unit"]) + (["magnet_diameter", "magnet_depth"] if f.get("magnets", false) else [])

static func rows(f: Dictionary) -> Array:
	var out := [[{"text": "Type", "w": 0.5}, {"id": "grid_kind", "text": TYPES[f.get("kind", "box")], "w": 0.5}]]
	if f.has("outside"):
		out.append([{"text": "Outside size", "w": 0.3}, {"text": " × ".join(f["outside"].map(func(x: float) -> String: return U.length(x))), "w": 0.7, "col": U.C_ACCENT}])
	return out

## The user changes a box into a plate, or back.
static func other_kind(f: Dictionary) -> Dictionary:
	return {"kind": "plate"} if f.get("kind", "box") == "box" else {"kind": "box"}
