# SPDX-License-Identifier: LGPL-2.1-or-later
# The number pad, the letter pad and the messages with buttons. Also the names of new variables.
# Other files use ui.ask(), ui.ask_text(), ui.ask_live(), ui.offer() and ui.message().
extends RefCounted

const U := preload("util.gd")
const Actions := preload("actions.gd")
const Keypad := preload("keypad.gd")

const BUTTONS := ["answer", "new", "name", "value", "drop"]

var ui: Node3D
var _live := {}            # The number pad shows its value in the model before OK.
var _message := {}         # Text and buttons of the message panel.
var _with_unit := RegEx.create_from_string("[0-9.] *(mm|cm|m|in)\\b")   # A variable with a unit is a length.

## The message with its buttons: [title, rows, the buttons at the bottom]
func message_rows() -> Array:
	var rows: Array = []
	var foot: Array = []
	var title := ""
	title = _message["title"]
	for t: String in str(_message["text"]).split("\n"):
		for l: String in ui.hand_panel._wrap(t, 730.0, 28):
			rows.append([{"text": l, "w": 1.0}])
	var b: Array = _message["buttons"]
	for i in b.size():
		var columns: int = _message.get("columns", 0)
		if b.size() > 4 or columns > 0:   # A long list has one row for each answer, or for two of them.
			var cell := {"id": "answer:%d" % i, "text": b[i][0], "w": 1.0 / maxi(1, columns), "bg": b[i][2] if b[i].size() > 2 else U.C_KEY}
			if columns > 1 and i % columns > 0:
				rows[-1].append(cell)
			else:
				rows.append([cell])
			continue
		foot.append({"id": "answer:%d" % i, "text": b[i][0], "w": 1.0 / b.size(), "align": 1, "bg": b[i][2] if b[i].size() > 2 else U.C_KEY})
	return [title, rows, foot]

## The variables, and the results of the sketches
func variable_rows() -> Array:
	var rows: Array = []
	var foot: Array = []
	var title := ""
	title = "Variables"
	for v: Dictionary in ui.state.get("variables", []):
		var n: String = v["name"]
		var e := str(v["expr"])
		var val := U.num(float(v["value"]))
		if U.inches and _with_unit.search(e) != null:
			val = U.length(float(v["value"]))
		rows.append([{"id": "name:" + n, "text": n, "w": 0.4}, {"id": "value:" + n, "text": e if e == val else "%s = %s" % [e, val], "w": 0.42},
			{"id": "drop:" + n, "text": "Delete", "w": 0.18, "bg": Color("4a3340"), "align": 1}])
	for v: Dictionary in ui.state.get("sizes", []):   # Results of the sketches. The sketch changes them.
		var owner_: Array = ui.state.get("features", []).filter(func(f: Dictionary) -> bool: return int(f["id"]) == int(v["sketch"]))
		rows.append([{"text": v["name"], "w": 0.4}, {"text": "(%s)" % U.length(float(v["value"])) if U.inches else "(%s)" % U.num(float(v["value"])), "w": 0.3}, {"text": owner_[0]["name"] if not owner_.is_empty() else "", "w": 0.3}])
	foot = [{"id": "new", "text": "New variable", "w": 0.5, "bg": Color("20734a"), "align": 1}, {"id": "measurements", "text": "Measurements", "w": 0.35, "align": 1}]
	return [title, rows, foot]

## The buttons of these tables. k: the first part of the id, a: the rest
func press(k: String, a: String) -> void:
	match k:
		"new":
			ask("Name of the variable", "", func(n: String) -> void:
				ask("Value of %s" % n, "10", func(e: String) -> void: ui.exec({"cmd": "var.set", "name": n, "expr": e}), Keypad.VARIABLE), "", Callable(), true)
		"name":
			ask("New name", a, func(n: String) -> void: ui.exec({"cmd": "var.rename", "name": a, "new_name": n}), "", Callable(), true)
		"value":
			for v: Dictionary in ui.state.get("variables", []):
				if v["name"] == a:
					ask_live("Value of %s" % a, str(v["expr"]), func(e: String) -> Dictionary: return {"cmd": "var.set", "name": a, "expr": e}, Keypad.VARIABLE)
		"drop":
			var r: Dictionary = ui.exec({"cmd": "var.delete", "name": a}, true)
			if r.get("ok", false):
				return
			if not str(r.get("error", "")).ends_with("uses this variable"):
				ui.toast(str(r.get("error", "")), true)
				return
			var back := func() -> void: ui._show_table("variables", false)
			message("Delete %s" % a, "%s. You can put its value in all sizes that use it. The part does not change." % str(r["error"]).replace("this variable", a),
				[["Use the value", func() -> void:
					ui.exec({"cmd": "var.delete", "name": a, "keep_value": true})
					back.call(), Color("20734a")], ["Cancel", back]])
		"answer":
			ui.table.visible = false
			(_message["buttons"][int(a)][1] as Callable).call()

func ask(title: String, value: String, done: Callable, unit: String = "mm", cancel: Callable = Callable(), name_: bool = false) -> void:
	if not _live.is_empty():   # A different pad replaces the preview.
		_live_cancel()
	ui.keypad.variables = _names()
	ui.keypad.open(title, value, done, cancel, unit, name_)
	ui._place_panel(ui.keypad, 0.5, 0.05, -0.14)

## Opens the letter pad for a text with all characters.
func ask_text(title: String, value: String, done: Callable, cancel: Callable = Callable()) -> void:
	ask(title, value, done, "", cancel, true)
	ui.keypad.free = true
	ui.keypad.shift = value == ""
	ui.keypad.refresh_keys()

## Opens the number pad for a value that the model shows before OK. make gives the command for a value.
## The full change is one undo step. Cancel brings the old value back.
func ask_live(title: String, value: String, make: Callable, unit: String = "mm") -> void:
	if ui.keypad.visible:
		ui.keypad.cancel()
	ask(title, value, func(e: String) -> void:
		if ui.exec(make.call(e)).get("ok", false):
			_live = {}
			ui.exec({"cmd": "group.end"}, true)
		else:
			_live_cancel(), unit, _live_cancel)
	ui.exec({"cmd": "group.begin"}, true)   # The core makes the name from the last value.
	_live = {"dirty": ui.part_files._dirty, "make": make, "sent": value, "seen": ui.keypad.text, "t": 0.0, "count": unit == ""}

func _live_cancel() -> void:
	var was: bool = _live.get("dirty", true)
	_live = {}
	ui.exec({"cmd": "group.cancel"}, true)   # The Redo steps come back too.
	ui.part_files._dirty = was

## The thumbstick changes the value in steps. When the value stops, the model shows it.
func _live_update(dt: float, steps: bool) -> void:
	if _live.is_empty():
		return
	if not ui.keypad.visible:
		_live_cancel()
		return
	var text: String = ui.keypad.text.strip_edges()
	if steps and ui.main.step.y != 0 and text.is_valid_float():
		var v := float(text)
		var s := 1.0 if _live["count"] else maxf(0.01, pow(10.0, floorf(log(maxf(absf(v), 0.011)) / log(10.0) + 1e-9) - 1.0))
		ui.keypad.enter(U.num(v + ui.main.step.y * s), true)
		ui.tick(0.2)
		text = ui.keypad.text
	var choice: String = str(ui.keypad.choice.get("value", ""))
	var initial: String = str(ui.keypad.choice.get("initial", ""))
	if text != _live["seen"] or choice != str(_live.get("seen_choice", initial)):
		_live["seen"] = text
		_live["seen_choice"] = choice
		_live["t"] = 0.0
		return
	_live["t"] += dt
	var e: String = ui.keypad.value()
	if _live["t"] < 0.3 or (e == _live["sent"] and choice == str(_live.get("sent_choice", initial))) or text == "" or not _valid_live(e):
		return
	_live["sent"] = e
	_live["sent_choice"] = choice
	var c: Dictionary = _live["make"].call(e)
	c["live"] = true
	ui.exec(c, true)

func _valid_live(e: String) -> bool:
	var r := _check(e, false)
	return r.get("ok", false) and (ui.keypad.choice.is_empty() or float(r.get("value", 0.0)) >= 0.0)

## The user makes a variable while the number pad is open. Then the same pad opens again.
func _variable_for_pad(name_: String) -> void:
	var pad: Dictionary = ui.keypad.keep()
	var live := _live
	if not live.is_empty():   # The new variable is a separate undo step. The preview starts again after it.
		_live_cancel()
	var again := func() -> void:
		if not live.is_empty():
			ui.exec({"cmd": "group.begin"}, true)
			_live = live
			_live.merge({"sent": "", "seen": "", "dirty": ui.part_files._dirty}, true)
		ui.keypad.variables = _names()
		ui.keypad.open_again(pad)
	if name_ != "":
		ask("Value of %s" % name_, U.start_value("10", pad["unit"]), func(e: String) -> void:
			ui.exec({"cmd": "var.set", "name": name_, "expr": e})
			again.call(), pad["unit"], again)
		return
	_ask_new_name(_free_variable("size"), ui.keypad.value(), again, func(n: String) -> void:
		pad["text"] = n
		again.call())

## Opens the number pad at the side of the work area. The user can ignore it: the next pull of the trigger closes it.
func offer(title: String, value: String, done: Callable, unit: String = "mm", confirm: bool = false) -> void:
	ask(title, value, done, unit)
	ui.keypad.optional = true
	ui.keypad.confirm = confirm
	if not confirm:
		ui._place_panel(ui.keypad, 0.45, 0.35, -0.16)

## columns: 2 or more puts the buttons beside each other.
func message(title: String, text: String, buttons: Array, columns := 0) -> void:
	if not ui._toast_bad:   # A text such as "Wait" is not correct now.
		ui._toast_t = 0.0
	_message = {"title": title, "text": text, "buttons": buttons, "columns": columns}
	ui._show_table("message")

func _check(t: String, is_name: bool) -> Dictionary:
	if is_name:
		var ok := t.is_valid_ascii_identifier()
		return {"ok": ok, "error": "Start with a letter. Use letters, numbers and _ only."}
	return ui.cad.exec({"cmd": "eval", "expr": t})

## Makes a variable from the measurement on the hand panel. The name must be new, so no other size changes.
func _make_variable() -> void:
	var m: Array = ui.part.measured() if ui.active == 0 else []
	if m.is_empty():
		ui.toast("Select a face or an edge first. You can also select two elements.", true)
		return
	_ask_new_name(_free_variable(m[0]), U.num(m[1], 6) + ("" if m[0] in ["angle", "area"] or not U.inches else " mm"))

## The variables, and the named sizes that the present sketch or feature can use.
func _names() -> Array:
	var out: Array = ui.state.get("variables", []).duplicate()
	var before := {}
	for f: Dictionary in ui.state.get("features", []):
		if int(f["id"]) == ui.active:
			break
		before[int(f["id"])] = true
	return out + ui.state.get("sizes", []).filter(func(s: Dictionary) -> bool: return before.has(int(s["sketch"]))) + ui.state.get("measurements", [])

func _free_variable(start: String) -> String:
	var used: Array = (ui.state.get("variables", []) + ui.state.get("sizes", []) + ui.state.get("measurements", [])).map(func(v: Dictionary) -> String: return v["name"])
	var i := 1
	while used.has("%s_%d" % [start, i]):
		i += 1
	return "%s_%d" % [start, i]

func _ask_new_name(name_: String, value: String, cancel: Callable = Callable(), done: Callable = Callable()) -> void:
	ask("Name for the value %s" % U.size_text(value.trim_suffix(" mm")), name_, func(n: String) -> void:
		if ui.state.get("variables", []).any(func(v: Dictionary) -> bool: return v["name"] == n):
			_ask_new_name(n, value, cancel, done)
			ui.toast("The name %s is in use. Type a different name." % n, true)
		elif ui.exec({"cmd": "var.set", "name": n, "expr": value}).get("ok", false):
			ui.toast("%s = %s" % [n, value])
			if done.is_valid():
				done.call(n)
		elif cancel.is_valid():
			cancel.call(), "", cancel, true)
