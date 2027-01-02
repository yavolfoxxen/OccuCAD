# SPDX-License-Identifier: LGPL-2.1-or-later
# The table of the solids: names, colors, materials, weight, and which solids are visible.
extends RefCounted

const U := preload("util.gd")
const PartEditor := preload("part_editor.gd")
const Weight := preload("weight.gd")

const BUTTONS := ["bname", "bcolor", "color", "bmaterial", "material", "density", "weight", "bhide", "bonly", "bshow", "bdelete",
	"bprint", "bside", "solids", "supports"]

var ui: Node3D

## The solids: [title, rows, the buttons at the bottom]
func solid_rows() -> Array:
	var rows: Array = []
	var foot: Array = []
	var title := ""
	title = "Solids"
	var chosen: Array[int] = ui.part.selected_solids()
	for id: int in ui.part.bodies:
		var i := str(id)
		var look: Dictionary = ui.part.look(id)
		var hid: bool = ui.part.is_hidden(id)
		var print_ := int(look.get("print_face", -1))
		rows.append([{"id": "bname:" + i, "text": ui.part.solid_name(id), "w": 0.27 if print_ < 0 else 0.2, "bg": U.C_ON if id in chosen else U.C_KEY, "col": U.C_DIM if hid and not id in chosen else U.C_TEXT},
			{"id": "bcolor:" + i, "text": "Color", "w": 0.11 if print_ < 0 else 0.1, "align": 1, "bg": ui.part.color_of(id), "col": ui._on_color(ui.part.color_of(id))},
			{"id": "bmaterial:" + i, "text": "Material" if ui.weight.grams(id) <= 0.0 else "%s, %s" % [Weight.name_of(look), Weight.text(ui.weight.grams(id))], "w": 0.28 if print_ < 0 else 0.25, "align": 1},
			{"id": "bhide:" + i, "text": "Show" if hid else "Hide", "w": 0.1, "align": 1}, {"id": "bonly:" + i, "text": "Only", "w": 0.09, "align": 1},
			{"id": "bdelete:" + i, "text": "Delete", "w": 0.15 if print_ < 0 else 0.11, "bg": Color("4a3340"), "align": 1}])
		if print_ >= 0:
			rows[-1].append({"id": "bprint:" + i, "text": "Side: off" if print_ > 0 else "Side lost", "w": 0.15, "align": 1, "col": U.C_TEXT if print_ > 0 else U.C_BAD})
	for l: String in ui.hand_panel._wrap(ui.weight.total_text(), 730.0, 28):
		rows.append([{"text": l, "w": 1.0, "col": U.C_ACCENT}])
	foot = [{"id": "weight", "text": "Centre of gravity", "w": 0.3, "align": 1, "on": ui.weight.on, "bg": U.C_KEY, "off": ui.part.bodies.is_empty()}, {"id": "bshow", "text": "Show all", "w": 0.17, "align": 1, "off": ui.part.hidden_solids() == 0}]
	if ui.supports.on or not ui.supports.solids().is_empty():
		foot.append({"id": "supports", "text": "Support faces", "w": 0.24, "align": 1, "on": ui.supports.on, "bg": U.C_KEY})
	if ui.part.can("print_side"):
		foot.append({"id": "bside", "text": "Print side: this face", "w": 0.29, "align": 1, "bg": Color("20734a")})
	return [title, rows, foot]

## The colors for a solid
func color_rows() -> Array:
	var rows: Array = []
	var foot: Array = []
	var title := ""
	title = "Color of %s" % ui.part.solid_name(ui._shown)
	for c: String in PartEditor.COLORS:
		var cell := {"id": "color:" + c, "text": c, "w": 1.0 / 3.0, "align": 1, "bg": PartEditor.COLORS[c], "col": ui._on_color(PartEditor.COLORS[c])}
		if rows.is_empty() or rows[-1].size() == 3:
			rows.append([])
		rows[-1].append(cell)
	foot = [{"id": "solids", "text": "Solids", "w": 0.25, "align": 1}]
	return [title, rows, foot]

## The materials for a solid
func material_rows() -> Array:
	var rows: Array = []
	var foot: Array = []
	var title := ""
	title = "Material of %s" % ui.part.solid_name(ui._shown)
	var look: Dictionary = ui.part.look(ui._shown)
	for m: String in Weight.MATERIALS:
		if rows.is_empty() or rows[-1].size() == 3:
			rows.append([])
		rows[-1].append({"id": "material:" + m, "text": "%s %s" % [m, U.num(Weight.MATERIALS[m], 2)], "w": 1.0 / 3.0, "align": 1, "bg": U.C_ON if look.get("material", "") == m else U.C_KEY})
	rows.append([{"text": "The number is the density in g/cm\u00b3.%s" % (" This solid: %s." % U.num(Weight.density(look), 3) if Weight.density(look) > 0.0 else ""), "w": 1.0, "col": U.C_ACCENT}])
	foot = [{"id": "solids", "text": "Solids", "w": 0.22, "align": 1}, {"id": "density", "text": "Type the density", "w": 0.35, "align": 1}, {"id": "material:", "text": "No material", "w": 0.28, "align": 1, "off": Weight.density(look) <= 0.0}]
	return [title, rows, foot]

## The buttons of these tables. k: the first part of the id, a: the rest
func press(k: String, a: String) -> void:
	match k:
		"bname":
			var bid := int(a)
			ui.ask("Name of the solid", ui.part.solid_name(bid).replace(" ", "_"), func(n: String) -> void: ui.exec({"cmd": "solid.set", "body": bid, "name": n}), "", Callable(), true)
		"bcolor":
			ui._shown = int(a)
			ui._show_table("colors", false)
		"color":
			var c: Color = PartEditor.COLORS[a]
			ui.exec({"cmd": "solid.set", "body": ui._shown, "color": "" if c == PartEditor.SOLID_COLOR else "#" + c.to_html(false)})
			ui._show_table("solids", false)
		"bmaterial":
			ui._shown = int(a)
			ui._show_table("materials", false)
		"material":
			ui.exec({"cmd": "solid.set", "body": ui._shown, "material": a, "density": Weight.MATERIALS.get(a, 0.0)})
			ui._show_table("solids", false)
		"density":
			var bid: int = ui._shown
			var look: Dictionary = ui.part.look(bid)
			ui.ask("Density in g/cm\u00b3", U.num(Weight.density(look), 3) if Weight.density(look) > 0.0 else "1.24", func(e: String) -> void:
				var v: Dictionary = ui.cad.exec({"cmd": "eval", "expr": e})
				if not v.get("ok", false) or float(v["value"]) <= 0.0 or float(v["value"]) > 100.0:
					ui.toast("Type a density from 0 to 100 g/cm\u00b3.", true)
					return
				var name_: String = look.get("material", "")
				ui.exec({"cmd": "solid.set", "body": bid, "density": float(v["value"]), "material": name_ if name_ != "" else Weight.OWN}), "")
		"weight":
			ui.action("weight")
			ui._show_table("solids", false)
		"bhide":
			if ui.part.is_hidden(int(a)):
				ui.exec({"cmd": "solid.set", "body": int(a), "hidden": false})
			else:
				ui.part.hide_solids([int(a)] as Array[int])
		"bonly":
			ui.exec({"cmd": "solid.show", "body": int(a)})
		"bshow":
			ui.exec({"cmd": "solid.show"})
		"bdelete":
			_delete(int(a))
		"bprint":
			ui.exec({"cmd": "solid.set", "body": int(a), "print_face": 0})
		"bside":
			ui.part.action("print_side")
			ui._show_table(ui._table_kind, false)
		"solids":
			ui._show_table("solids", false)
		"supports":
			ui.part.action("supports")
			ui._show_table(ui._table_kind, false)

## The app asks first if other features or other solids also go away.
func _delete(id: int) -> void:
	var r: Dictionary = ui.cad.exec({"cmd": "solid.delete", "body": id, "look": true})
	if not r.get("ok", false):
		ui.toast(str(r.get("error", "")), true)
		return
	var go := func() -> void:
		if ui.exec({"cmd": "solid.delete", "body": id}).get("ok", false):
			ui.toast("Delete: complete. Push X to undo.")
		ui._show_table("solids", false)
	var l: Array = r["features"]
	if l.size() < 2 and not r["side"]:
		go.call()
		return
	var text := ""
	if not l.is_empty():
		text = "The app also deletes these features: %s%s." % [", ".join(l.slice(0, 8).map(func(f: float) -> String: return str(ui._feature(int(f)).get("name", "")))), " and %d more" % (l.size() - 8) if l.size() > 8 else ""]
	if r["side"]:
		text += " The split then keeps only the other side."
	if not r["solids"].is_empty():
		text += " These solids also go away: %s." % ", ".join(r["solids"].map(func(b: float) -> String: return ui.part.solid_name(int(b))))
	ui.message("Delete %s" % ui.part.solid_name(id), text.strip_edges(), [["Delete", go, Color("7a2f3a")], ["Cancel", func() -> void: ui._show_table("solids", false)]])
