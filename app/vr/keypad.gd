# SPDX-License-Identifier: LGPL-2.1-or-later
# The number pad and the letter pad. It gives a text to the function that opened it.
extends "panel.gd"

## The user wants a variable. name_ is an unknown name in the text, or "" to give a name to the value.
signal wants_variable(name_: String)

const VARIABLE := "variable"    # Unit of a pad for the value of a variable
const KNOWN := ["pi", "mm", "cm", "m", "in", "deg"]

var text := ""
var title := ""
var letters := false           # Letter pad.
var name_mode := false         # The text is a name, not a value.
var free := false              # The text can have all characters. It is for the tool "Text".
var shift := false
var signs := false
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
var choice := {}               # "raised" or "cut" for a shape on a face. The function that receives the value reads it.
var _extra: Array = []          # One more key: text and function. The function closes the pad.
var _original := ""            # The value that opened the pad, as the core has it.
var _first_text := ""          # The same value in the selected unit.

func _init() -> void:
	super()
	pressed.connect(key)

func is_open() -> bool:
	return visible

func open(title_: String, value: String, done: Callable, cancel: Callable = Callable(), unit_: String = "mm", name_: bool = false) -> void:
	title = title_
	_original = value
	_first_text = value if name_ else U.pad_value(value, unit_)
	text = _first_text
	_done = done
	_extra = []
	choice = {}
	_cancel = cancel
	unit = unit_
	name_mode = name_
	free = false
	shift = false
	signs = false
	optional = false
	confirm = false
	letters = name_
	fresh = true
	_first = 0
	visible = true
	hover = -1
	_layout()

## The text for the core. If the user did not change it, this is the first value, because a conversion can change its last decimal.
func value() -> String:
	var t := text.strip_edges()
	return t if name_mode else _original if t == _first_text else U.pad_input(t, unit)

## True if the pad stops all other work until the user accepts or cancels it.
func blocks() -> bool:
	return visible and not optional

## True if OK operates: there is a text, and the core can use it.
func accepts() -> bool:
	return text.strip_edges() != "" and _ok

func close() -> void:
	visible = false

## Adds text from a key or from the voice module.
func enter(t: String, replace: bool = false) -> void:
	if fresh or replace:
		text = ""
	fresh = false
	text += t
	_layout()

## The first key is an operator: continue with the present value. "-" is not in this list, because it starts a negative value.
func _continue(op: String) -> void:
	if not fresh or text.strip_edges() == "":
		return
	fresh = false
	if op != "+" and RegEx.create_from_string("^\\s*[A-Za-z0-9_.]+\\s*$").search(text) == null:
		text = "(%s)" % text.strip_edges()

func key(id: String) -> void:
	match id:
		"ok":
			if not accepts():
				return
			visible = false
			_done.call(value())
			return
		"cancel":
			cancel()
			return
		"choice:raised", "choice:cut":
			if not choice.is_empty():
				choice["value"] = id.trim_prefix("choice:")
		"extra":
			visible = false
			(_extra[1] as Callable).call()
			return
		"erase":
			fresh = false
			text = text.left(-1)
		"clear":
			fresh = false
			text = ""
		"more":
			_first = _first + 3 if _first + 3 < variables.size() else 0
		"make":
			wants_variable.emit("" if _ok else unknown()[0])
			return
		"unit:in", "unit:mm":   # This adds the unit to the number, or replaces its unit.
			fresh = false
			text = text.strip_edges().trim_suffix("in").trim_suffix("mm").strip_edges() + " " + id.trim_prefix("unit:")
		"shift":
			shift = not shift
			signs = false
		"signs":
			signs = not signs
		"mode":
			letters = not letters
		_:
			if id.begins_with("k:"):
				if id.substr(2) in ["+", "*", "/"] and not free and not name_mode:
					_continue(id.substr(2))
				enter(id.substr(2))
				return
	_layout()

func add_choice(c: Dictionary) -> void:
	choice = c
	_layout()

## Adds a key below the numbers.
func add_extra(label: String, action: Callable) -> void:
	_extra = [label, action]
	_layout()

## Everything that is necessary to open this pad again.
func keep() -> Dictionary:
	var d := {"transform": global_transform}
	for k: String in ["title", "text", "unit", "name_mode", "free", "letters", "optional", "confirm", "_done", "_cancel", "_original", "_first_text", "_extra"]:
		d[k] = get(k)
	d["choice"] = choice
	return d

func open_again(d: Dictionary) -> void:
	for k: String in d:
		if k != "transform":
			set(k, d[k])
	global_transform = d["transform"]
	fresh = false
	visible = true
	hover = -1
	_layout()

## Names in the text that are not variables, functions or units.
func unknown() -> PackedStringArray:
	var out := PackedStringArray()
	var used := variables.map(func(v: Dictionary) -> String: return v["name"])
	for m in RegEx.create_from_string(U.NAMES).search_all(text):
		if not used.has(m.get_string()) and not KNOWN.has(m.get_string()):
			out.append(m.get_string())
	return out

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
	if not name_mode and not confirm:
		var u := unknown()
		var number := _ok and text.strip_edges() != "" and RegEx.create_from_string("[A-Za-z_]").search(text) == null
		if number or not u.is_empty():
			items[-1]["rect"] = Rect2(24, 128, w - 298, 34)
			_key(w - 262, 126, 242, 40, "make", "Name this value" if number else "Make \"%s\"" % u[0], Color("3b3163"), 24)
	var y := 172.0
	if not choice.is_empty():
		var half := (w - 46) / 2.0
		for i in 2:
			var id: String = ["raised", "cut"][i]
			_key(20 + i * (half + 6), y, half, 60, "choice:" + id, ["Raised", "Cut"][i], U.C_KEY, 28)
			items[-1]["on"] = choice["value"] == id
		y += 66
	if letters:
		var rows := ["1234567890", "qwertyuiop", "asdfghjkl_", "zxcvbnm"]
		if free:
			rows[2] = "asdfghjkl-"
			if signs:
				rows = ["1234567890", "!?&%#@$*+=", "()[]/\\<>|~", ".,:;'\"_"]
			elif shift:
				rows = rows.map(func(q: String) -> String: return q.to_upper())
		for row: String in rows:
			for i in row.length():
				_key(20 + i * 82, y, 76, 76, "k:" + row[i], row[i])
			if row.length() < 10:
				_key(20 + 7 * 82, y, 240, 76, "erase", "Erase", Color("4a3340"), 28)
			y += 82
		if free:
			_key(20, y, 120, 76, "shift", "abc" if shift else "ABC", U.C_KEY, 28)
			_key(146, y, 120, 76, "signs", "Letters" if signs else "#&?", U.C_KEY, 26)
			_key(272, y, 152, 76, "k: ", "Space", U.C_KEY, 26)
		elif not name_mode:
			_key(20, y, 158, 76, "mode", "123", U.C_KEY, 28)
			_key(184, y, 76, 76, "k:+", "+")
			_key(266, y, 76, 76, "k:-", "-")
			_key(348, y, 76, 76, "k:,", ",")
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
		if U.inches and unit in ["mm", VARIABLE]:   # A length can always have the other unit too.
			_key(20, y, 194, 60, "unit:in", "in", Color("33415a"), 28)
			_key(220, y, 194, 60, "unit:mm", "mm", Color("33415a"), 28)
			y += 66
		if not _extra.is_empty():
			_key(20, y, 600, 60, "extra", _extra[0], Color("3b3163"), 28)
			y += 66
		_key(432, y0 + 176, 91, 82, "mode", "abc", U.C_KEY, 26)
		_key(529, y0 + 176, 91, 82, "cancel", "Cancel", Color("4a3340"), 24)
		_key(432, y0 + 264, 188, 82, "ok", "OK", Color("20734a"))
	if not _ok or text.strip_edges() == "":
		find("ok")["off"] = true
	setup(Vector2(w, y + 14))

func refresh_keys() -> void:
	_layout()

func _validate() -> void:
	_ok = true
	_info = ""
	if free or text.strip_edges() == "" or not check.is_valid():
		return
	var r: Dictionary = check.call(text if name_mode else value(), name_mode)
	_ok = r.get("ok", false)
	var v: float = r.get("value", 0.0)
	if _ok and not choice.is_empty() and v < 0.0:
		_ok = false
		r = {"error": preload("surface_choice.gd").ERROR}
	if not _ok:
		_info = str(r.get("error", "This value is not correct."))
	elif unit == VARIABLE:   # The app does not know if a variable is a length.
		_info = "= " + U.num(v) + (". As a length: " + U.length(v) if U.inches else "")
	elif not name_mode:
		_info = "= " + (U.length(v) if unit == "mm" else "%s %s" % [U.num(v), unit])
