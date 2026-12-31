# SPDX-License-Identifier: LGPL-2.1-or-later
# The number pad and the letter pad. It gives a text to the function that opened it.
extends "panel.gd"

var text := ""
var title := ""
var letters := false           # Letter pad.
var name_mode := false         # The text is a name, not a value.
var fresh := true              # The first key replaces the full text.
var check: Callable            # func(text) -> Dictionary with ok, value, error
var variables: Array = []
var unit := "mm"
var optional := false          # The user can ignore the pad and continue to work.
var confirm := false           # The pad shows a spoken value. The user must accept it.
var _done: Callable
var _cancel: Callable
var _first := 0                # First variable on the buttons.
var _info := ""
var _ok := true
var _original := ""            # The value that opened the pad, in millimetres.
var _shown := ""               # The same value, in the selected unit.

func _init() -> void:
	super()
	pressed.connect(key)

func is_open() -> bool:
	return visible

func open(title_: String, value: String, done: Callable, cancel: Callable = Callable(), unit_: String = "mm", name_: bool = false) -> void:
	title = title_
	_original = value
	_shown = value if name_ else U.pad_value(value, unit_)
	text = _shown
	_done = done
	_cancel = cancel
	unit = unit_
	name_mode = name_
	optional = false
	confirm = false
	letters = name_
	fresh = true
	_first = 0
	visible = true
	hover = -1
	_layout()

## True if the pad stops all other work until the user accepts or cancels it.
func blocks() -> bool:
	return visible and not optional

func close() -> void:
	visible = false

## Adds text from a key or from the voice module.
func enter(t: String, replace: bool = false) -> void:
	if fresh or replace:
		text = ""
	fresh = false
	text += t
	_layout()

func key(id: String) -> void:
	match id:
		"ok":
			if text.strip_edges() == "" or not _ok:
				return
			visible = false
			var t := text.strip_edges()
			# If the user did not change the value, keep the stored text. A conversion would round it.
			_done.call(_original.strip_edges() if t == _shown.strip_edges() else t if name_mode else U.pad_input(t, unit))
			return
		"cancel":
			cancel()
			return
		"erase":
			fresh = false
			text = text.left(-1)
		"clear":
			fresh = false
			text = ""
		"more":
			_first = _first + 3 if _first + 3 < variables.size() else 0
		"mode":
			letters = not letters
		_:
			if id.begins_with("k:"):
				enter(id.substr(2))
				return
	_layout()

func cancel() -> void:
	visible = false
	if _cancel.is_valid():
		_cancel.call()

func _key(x: float, y: float, w: float, h: float, id: String, label: String, col: Color = U.C_KEY, fs: int = 36) -> void:
	items.append({"id": id, "rect": Rect2(x, y, w, h), "text": label, "bg": col, "size": fs})

func _layout() -> void:
	var w := 860.0 if letters else 640.0
	_validate()
	items.clear()
	items.append({"rect": Rect2(24, 14, w - 48, 38), "text": title, "size": 26, "col": U.C_DIM, "align": 0})
	items.append({"rect": Rect2(20, 56, w - 40, 68), "text": text + ("" if fresh else "|"), "size": 42, "bg": Color("31507a") if fresh else Color("0c1118"), "align": 0})
	items.append({"rect": Rect2(24, 128, w - 48, 34), "text": _info, "size": 24, "col": U.C_DIM if _ok else U.C_BAD, "align": 0})
	var y := 172.0
	if letters:
		for row: String in ["1234567890", "qwertyuiop", "asdfghjkl_", "zxcvbnm"]:
			for i in row.length():
				_key(20 + i * 82, y, 76, 76, "k:" + row[i], row[i])
			if row.length() < 10:
				_key(20 + 7 * 82, y, 240, 76, "erase", "Erase", Color("4a3340"), 28)
			y += 82
		if not name_mode:
			_key(20, y, 158, 76, "mode", "123", U.C_KEY, 28)
			_key(184, y, 76, 76, "k:+", "+")
			_key(266, y, 76, 76, "k:-", "-")
		_key(430, y, 158, 76, "cancel", "Cancel", Color("4a3340"), 28)
		_key(594, y, 240, 76, "ok", "OK", Color("20734a"))
		y += 82
	else:
		var i := 0
		# If there are more than 4 variables, the last button shows the next ones.
		var many := variables.size() > 4
		for v: Dictionary in variables.slice(_first, _first + (3 if many else 4)):
			_key(20 + i * 150, y, 144, 54, "k:" + v["name"], v["name"], Color("3b3163"), 26)
			i += 1
		if many:
			_key(20 + 3 * 150, y, 144, 54, "more", "More", U.C_KEY, 26)
		if i > 0:
			y += 62
		for row: Array in [["7", "8", "9", "/"], ["4", "5", "6", "*"], ["1", "2", "3", "-"], ["0", ".", "(", "+"]]:
			for k in 4:
				_key(20 + k * 100, y, 94, 82, "k:" + row[k], row[k], U.C_KEY if k < 3 and row[k] != "(" else Color("33415a"))
			y += 88
		var y0 := y - 352
		_key(432, y0, 188, 82, "erase", "Erase", Color("4a3340"), 30)
		_key(432, y0 + 88, 91, 82, "clear", "Clear", Color("4a3340"), 26)
		_key(529, y0 + 88, 91, 82, "k:)", ")", Color("33415a"))
		_key(432, y0 + 176, 91, 82, "mode", "abc", U.C_KEY, 26)
		_key(529, y0 + 176, 91, 82, "cancel", "Cancel", Color("4a3340"), 24)
		_key(432, y0 + 264, 188, 82, "ok", "OK", Color("20734a"))
	if not _ok or text.strip_edges() == "":
		find("ok")["off"] = true
	setup(Vector2(w, y + 14))

func _validate() -> void:
	_ok = true
	_info = ""
	if text.strip_edges() == "" or not check.is_valid():
		return
	var t := text.strip_edges()
	var same := t == _shown.strip_edges()
	var r: Dictionary = check.call(_original.strip_edges() if same and not name_mode else t if name_mode else U.pad_input(t, unit), name_mode)
	_ok = r.get("ok", false)
	var v := float(r.get("value", 0.0))
	var u := unit
	if U.inches and unit == "mm":
		u = "in"
		v /= U.INCH
	_info = ("" if name_mode else "= %s %s" % [U.num(v, 5 if u == "in" else 3), u]) if _ok else str(r.get("error", "This value is not correct."))
