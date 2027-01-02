# SPDX-License-Identifier: LGPL-2.1-or-later
# "All sizes": the sizes of the open sketch in one table. The app calculates all new values together.
extends RefCounted

const U := preload("util.gd")
const DimensionTypes := preload("dimension_types.gd")
const SketchDims := preload("sketch_dims.gd")
const BUTTONS := ["sketch_size", "sizes_ok", "sizes_scale", "sizes_each"]

var ui: Node3D
var scaled := false      # "Keep proportions": the first new length changes all lengths.
var each := false        # Calculate after each change.
var _new := {}           # Constraint id -> the new text
var _factor := 0.0       # Of the first new length, or 0
var _bad := {}           # Constraint id -> true: these sizes do not agree.
var _sketch := 0
var _lit := 0            # The size that the pointer shows

func open() -> void:
	if ui.active == 0:
		ui.toast("Open a sketch first.", true)
		return
	_clear()
	_sketch = ui.active
	ui._show_table("sizes")

func _clear() -> void:
	_new.clear()
	_bad.clear()
	_factor = 0.0

func _sizes() -> Array:
	return ui.sketch.view.data.get("constraints", []).filter(func(k: Dictionary) -> bool: return k["type"] in DimensionTypes.ALL)

func _length(k: Dictionary) -> bool:
	return DimensionTypes.unit(k["type"]) == "mm"

func rows() -> Array:
	if _sketch != ui.active:
		_clear()
		_sketch = ui.active
	var out: Array = []
	var v: Variant = ui.sketch.view
	for k: Dictionary in _sizes() if _sketch != 0 else []:
		var id := int(k["id"])
		var n := SketchDims._name(k, v)
		if k.get("reference", false):
			out.append([{"text": n, "w": 0.45, "col": U.C_DIM}, {"text": v._dimension_text(k, k["type"]), "w": 0.55, "col": U.C_DIM}])
			continue
		var now: String = v._dimension_text(k, k["type"])
		if _new.has(id):
			now = "%s  (was %s)" % [_new[id], now]
		elif _factor > 0.0 and _length(k):
			now = "%s  (was %s)" % [U.length(float(k["value"]) * _factor), now]
		out.append([{"text": n, "w": 0.45}, {"id": "sketch_size:%d" % id, "text": now, "w": 0.55, "col": U.C_BAD if _bad.has(id) else U.C_ACCENT if _new.has(id) else U.C_TEXT}])
	return ["All sizes", out, [{"id": "sizes_ok", "text": "OK" if _new.is_empty() else "OK: %d new" % _new.size(), "w": 0.26, "align": 1, "bg": Color("20734a")},
		{"id": "sizes_scale", "text": "Keep proportions: %s" % ("on" if scaled else "off"), "w": 0.38, "align": 1, "on": scaled, "off": each},
		{"id": "sizes_each", "text": "Show at once: %s" % ("on" if each else "off"), "w": 0.36, "align": 1, "on": each}]]

func press(k: String, a: String) -> void:
	match k:
		"sizes_ok":
			if apply():
				ui.table.visible = false
			return
		"sizes_scale":
			scaled = not scaled and not each
			if not scaled:
				_factor = 0.0
		"sizes_each":
			each = not each
			if each:
				scaled = false
				_factor = 0.0
				apply()
		"sketch_size":
			_ask(int(a))
			return
	ui._show_table("sizes", false)

func _ask(id: int) -> void:
	for k: Dictionary in _sizes():
		if int(k["id"]) == id:
			var form: Dictionary = ui.sketch.view.formula(k)
			ui.ask(SketchDims._name(k, ui.sketch.view), _new.get(id, form["value"]), func(t: String) -> void: put(k, t), DimensionTypes.unit(k["type"]))

## Keeps a new value until OK.
func put(k: Dictionary, t: String) -> void:
	_bad.clear()
	if scaled and _factor == 0.0 and _length(k):
		var r: Dictionary = ui.exec({"cmd": "eval", "expr": t})
		var was: float = float(k["value"])
		var form: Dictionary = ui.sketch.view.formula(k)
		if not r.get("ok", false) or float(r["value"]) <= 0.0 or was <= 0.0:
			return
		_factor = float(r["value"]) * float(form.get("ratio", 1.0)) / was
	_new[int(k["id"])] = t
	if each:
		apply()
	if ui.active != 0:
		ui._show_table("sizes", false)

## Calculates all new values in one step. Gives false if they do not agree. Then the sketch stays as it was.
func apply() -> bool:
	if _new.is_empty():
		return true
	var values: Array = []
	var names: Array = []   # A size with the name of a variable changes the variable.
	for k: Dictionary in _sizes():
		if _new.has(int(k["id"])):
			var form: Dictionary = ui.sketch.view.formula(k)
			if ui.sketch._variable(form["value"]) != null:
				names.append({"cmd": "var.set", "name": form["value"], "expr": _new[int(k["id"])]})
			else:
				values.append({"constraint": int(k["id"]), "expr": form["pre"] + _new[int(k["id"])] + form["post"]})
	ui.exec({"cmd": "group.begin", "name": "All sizes"}, true)
	var r := {"ok": true}
	for c: Dictionary in names:
		if r.get("ok", false):
			r = ui.exec(c)
	if r.get("ok", false) and not values.is_empty():
		var c := {"cmd": "sketch.set_values", "values": values}
		if _factor > 0.0:
			c["factor"] = _factor
		r = ui.exec(c)
	var ok: bool = r.get("ok", false)
	ui.exec({"cmd": "group.end" if ok else "group.cancel"}, true)
	_bad.clear()
	if ok:
		_new.clear()
		_factor = 0.0
	else:
		for i: Variant in r.get("with", []):
			_bad[int(i)] = true
		ui._show_table("sizes", false)
	return ok

## The size below the pointer is bright in the sketch.
func update() -> void:
	var id := 0
	if ui.table.visible and ui._table_kind == "sizes" and ui.table.hover >= 0 and ui.table.hover < ui.table.items.size():
		var a: String = ui.table.items[ui.table.hover].get("id", "")
		if a.begins_with("sketch_size:"):
			id = int(a.get_slice(":", 1))
	if id != _lit:
		ui.sketch.view.fresh.erase(_lit)
		_lit = id
		if id != 0:
			ui.sketch.view.fresh[id] = true
		ui.sketch._dirty = true
