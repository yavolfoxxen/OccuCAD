# SPDX-License-Identifier: LGPL-2.1-or-later
# A list with rows, for the variables and for the history.
extends "panel.gd"

const ROWS := 7
const NEXT := 250         # The thumbstick stays in its position if the next step comes in this time, in milliseconds.
var title := ""
var rows: Array = []     # Each row: Array of cells {id, text, w (part of the width), off, col}
var footer: Array = []   # Cells below the rows.
var top := 0
var _steps := 0          # The steps since the user started to hold the thumbstick
var _step_at := -NEXT
var picture: Callable    # Gives the texture for the "picture" of a cell. The table reads only the pictures that are visible.

func show_rows(title_: String, rows_: Array, footer_: Array) -> void:
	title = title_
	rows = rows_
	footer = footer_
	visible = true
	_layout()

func scroll(n: int) -> void:
	top += n
	_layout()

## One step of the thumbstick. If the user holds it, the list moves quicker after 4 steps.
func step(way: int, now: int) -> void:
	_steps = _steps + 1 if now - _step_at <= NEXT else 0
	_step_at = now
	scroll(way * (1 if _steps < 4 else 3))

## Shows the row i, with some rows before it.
func show_row(i: int) -> void:
	top = maxi(0, i - 3)

func _cells(cells: Array, y: float, h: float) -> void:
	var x := 20.0
	for c: Dictionary in cells:
		var w: float = 760.0 * c["w"]
		items.append({"id": c.get("id", ""), "rect": Rect2(x, y, w - 6, h), "text": c.get("text", ""), "image": picture.call(c["picture"]) if c.has("picture") else null, "size": 28, "off": c.get("off", false), "on": c.get("on", false),
			"bg": c.get("bg", U.C_KEY if c.get("id", "") != "" else Color.TRANSPARENT), "col": c.get("col", U.C_TEXT), "align": c.get("align", 0)})
		x += w

func _layout() -> void:
	top = clampi(top, 0, maxi(0, rows.size() - ROWS))
	items.clear()
	items.append({"rect": Rect2(24, 14, 500, 50), "text": title, "size": 32, "align": 0})
	items.append({"id": "close", "rect": Rect2(634, 14, 140, 50), "text": "Close", "size": 26, "bg": Color("4a3340")})
	var y := 78.0
	if rows.is_empty():
		items.append({"rect": Rect2(24, y, 740, 60), "text": "The list is empty.", "size": 26, "col": U.C_DIM, "align": 0})
	for r: Array in rows.slice(top, top + ROWS):
		_cells(r, y, 60)
		y += 66
	y = 78.0 + 66 * ROWS
	if rows.size() > ROWS:
		items.append({"rect": Rect2(24, y, 740, 30), "text": "%d to %d of %d. Use the thumbstick to move the list." % [top + 1, mini(rows.size(), top + ROWS), rows.size()], "size": 22, "col": U.C_DIM, "align": 0})
	_cells(footer, y + 36, 62)
	setup(Vector2(800, y + 112))
