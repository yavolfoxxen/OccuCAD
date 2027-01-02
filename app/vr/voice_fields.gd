# SPDX-License-Identifier: LGPL-2.1-or-later
# Finds the number that the user can change now with a spoken number. Nothing else is necessary: no tool name and no open number pad.
extends RefCounted

## The cells of a table that open the number pad. A new cell with a number must be in this list.
## The list has the start of the id, to the last ":". "screw:" is a full id: the other cells of that table select a screw.
const CELLS := ["size", "dim", "sketch_size", "datum_move", "place", "pipe_at", "value", "pvar", "percent", "density", "second_gear", "fit_gap", "thin_limit", "stress_force", "stress_limit", "stress_stiff", "screw:", "real_size",
	"pic:width", "pic:plane", "pic:offset", "pic:camera", "pic_real",
	"plate:x", "plate:y", "plate:z", "plate:gap", "plate:copies", "joint:value", "joint:angle0", "joint:angle1", "joint:distance0", "joint:distance1"]

## True if this cell of a table opens the number pad.
static func is_number(id: String) -> bool:
	while id != "":
		if CELLS.has(id):
			return true
		id = id.left(maxi(id.rfind(":"), 0))
	return false

## Gives the function that opens the number pad for the number that the user points to or changes now.
## It is not valid if there is no number.
static func find(ui: Node) -> Callable:
	if ui.keypad.visible:
		return Callable()
	if ui.table.visible and ui.table.hover >= 0 and ui.table.hover < ui.table.items.size():
		var id: String = ui.table.items[ui.table.hover].get("id", "")
		return ui._on_table.bind(id) if is_number(id) else Callable()
	var e: Variant = ui.editor()
	return e.number_field() if e != null and e.has_method("number_field") else Callable()

## The names of the sizes that the shape or the tool in progress can use, for example ["length", "angle"]. Empty if there is none.
## An open pad must belong to the tool: size_pad() of the editor tells this.
static func sizes(ui: Node) -> Array:
	if ui.table.visible and ui.table.hover >= 0 and (ui.active != 0 or is_number(ui.table.items[ui.table.hover].get("id", ""))):   # The user points to one number.
		return []
	var e: Variant = ui.editor()
	if ui.keypad.blocks() and (ui.keypad.name_mode or e == null or not e.has_method("size_pad") or not e.size_pad()):
		return []
	return e.size_names() if e != null and e.has_method("size_names") else []

## The mode for the voice module. field: the result of find(). names: the result of sizes()
static func mode(keypad: Variant, field: Callable, names: Array = []) -> String:
	if keypad.blocks():
		return "name" if keypad.name_mode else "value" if names.is_empty() else "pad_sizes"
	if not names.is_empty():
		return "shape"
	return "size" if keypad.visible or field.is_valid() else "command"

## Uses a number that the user said without a tool. Gives false if there is no number to change.
## The user sees the number on the pad, and then says "okay". A pad that the user can ignore accepts the number immediately.
static func use(keypad: Variant, field: Callable, expr: String) -> bool:
	if not keypad.visible and field.is_valid():
		field.call()
	if not keypad.visible or keypad.name_mode:
		return false
	var now: bool = keypad.optional and not keypad.confirm
	keypad.enter(expr, true)
	if now:
		keypad.key("ok")
	return true

## Uses the sizes that the user said for the shape in progress. Gives false if nothing used them.
## After a line, the pad for its length is open and the next line is in progress. Then one number is for the pad.
static func use_sizes(ui: Node, field: Callable, list: Array) -> bool:
	var one: bool = list.size() == 1 and list[0]["name"] == ""
	if not ui.keypad.visible or not one:
		if not sizes(ui).is_empty():
			var open: bool = ui.keypad.visible
			ui.keypad.close()
			var ok: bool = ui.editor().use_sizes(list)
			if open and not ok:   # The user can correct the sizes.
				ui.keypad.visible = true
			return ok
	return one and use(ui.keypad, field, list[0]["expr"])
