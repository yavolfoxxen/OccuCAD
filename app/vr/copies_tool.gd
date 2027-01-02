# SPDX-License-Identifier: LGPL-2.1-or-later
# "Leave out copies": the user points to the copies of a finished pattern, to remove them or to bring them back.
# Also the rows of the table for the second direction of a line pattern.
extends "solid_tool.gd"

const NEAR := 0.03           # The pointer selects a copy in this angle.
const TYPES := ["linear", "polar", "path_pattern"]
const AXES := ["", "X", "Y", "Z"]

var copies: Array = []       # From the core: index, at, off
var _state: Variant = null   # The state for which the list is correct

## Starts the tool for a finished pattern. Gives false if there are no copies.
func open(id: int) -> bool:
	if not part.ui._feature(id).get("type", "") in TYPES:
		part.ui.toast("Select a face of a line, round or path pattern first.", true)
		return false
	part.cancel()
	part.sel.clear()
	part._no_arrows()
	part.tool = "leave_out"
	part.step = 0
	part.data = {"feature": id}
	_state = null
	_read()
	if copies.is_empty():
		part.cancel()
		return false
	return true

func _read() -> void:
	if is_same(_state, part.ui.state):
		return
	_state = part.ui.state
	var r: Dictionary = part.ui.cad.exec({"cmd": "feature.copies", "feature": int(part.data["feature"])})
	copies = r.get("copies", [])

## The copy below the pointer, or -1
func find(o: Vector3, d: Vector3) -> int:
	var best := NEAR
	var out := -1
	for i in copies.size():
		var a := d.angle_to(U.v3(copies[i]["at"]) - o)
		if a < best:
			best = a
			out = i
	return out

func place(i: int) -> Vector3:
	return U.v3(copies[i]["at"])

## Removes a copy, or brings it back.
func turn(i: int) -> void:
	var skip: Array = copies.filter(func(q: Dictionary) -> bool: return q["off"] != (q == copies[i])).map(func(q: Dictionary) -> Array: return q["index"])
	if skip.size() == copies.size():
		part.ui.toast("The pattern must have one copy or more.", true)
		return
	# The numbers of copies that the pattern does not have now stay in the list.
	var all: Array = copies.map(func(q: Dictionary) -> Array: return q["index"])
	for q: Array in part.ui._feature(int(part.data["feature"])).get("skip", []):
		if not q in all:
			skip.append(q)
	if part.ui.exec({"cmd": "feature.edit", "feature": int(part.data["feature"]), "skip": skip}).get("ok", false):
		part.ui.tick(0.4)

func control(main: Variant, o: Vector3, d: Vector3, can_point: bool, pulls: bool) -> bool:
	_read()
	var i := find(o, d) if can_point else -1
	if can_point and main.trigger_down and not pulls and i >= 0:
		turn(i)
	if can_point and (main.low_down or main.click_down):
		part.cancel()
	return true

func next(_step: String) -> bool:
	part.cancel()
	return true

func preview(r: U.Ribbons3, w: float) -> Dictionary:
	_read()
	var on: int = part.hover["n"] if part.hover != null and part.hover.get("kind", "") == "copy" else -1
	for i in copies.size():
		r.dot3(U.v3(copies[i]["at"]), w * (5.0 if i == on else 3.0), U.C_BAD if copies[i]["off"] else U.C_ACCENT)
	if on < 0:
		return {}
	return {"at": U.v3(copies[on]["at"]), "text": "Bring this copy back" if copies[on]["off"] else "Leave out this copy"}

# --- Table ---

## The direction of the second row of copies. Each push gives the next one. "Select" uses an element of the model.
static func rows(f: Dictionary) -> Array:
	var out: Array = []
	if f.get("type") == "linear":
		var now := "None" if not f.has("count2") else "A face" if f.has("axis2_face") else "An edge" if f.has("axis2_body") else "Construction" if f.has("axis2_datum") else str(f.get("axis2", "Right angle"))
		out.append([{"text": "Second direction", "w": 0.5}, {"id": "row_way", "text": now, "w": 0.25}, {"id": "row_pick", "text": "Select", "w": 0.25, "align": 1}])
	if f.get("type") in TYPES:
		var n: int = f.get("skip", []).size()
		out.append([{"text": "Copies", "w": 0.5}, {"id": "leave_out", "text": "Leave out copies" if n == 0 else "Left out: %d" % n, "w": 0.5, "align": 1}])
	return out

## The fields for the next second direction
static func next_way(f: Dictionary) -> Dictionary:
	if not f.has("count2"):
		return {"count2": "2", "step2": str(f.get("step", "10"))}
	var i := AXES.find(str(f.get("axis2", ""))) + 1 if not (f.has("axis2_body") or f.has("axis2_datum")) else AXES.size()
	if i < AXES.size() and not f.has("axis_body") and AXES[i] == str(f.get("axis", "X")):   # Not the first direction
		i += 1
	return {"axis2": AXES[i]} if i < AXES.size() else {"count2": ""}

## The user says "second direction".
func add_row(id: int) -> void:
	var f: Dictionary = part.ui._feature(id)
	if f.get("type", "") != "linear":
		part.ui.toast("Select a face of a line pattern first.", true)
		return
	if not f.has("count2"):
		part.ui.exec({"cmd": "feature.edit", "feature": id}.merged(next_way(f)))
	part.ui._shown = id
	part.ui._show_table("feature")
