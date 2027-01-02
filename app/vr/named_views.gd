# SPDX-License-Identifier: LGPL-2.1-or-later
# Views with a name: the direction and the size of the model, the hidden solids, the section view, and the solids of "Apart".
# The core keeps them in the part. The direction is in relation to the user, so a view also operates in a different room or while the user lies down.
extends RefCounted

const U := preload("util.gd")
const BUTTONS := ["vgo", "vsave", "vname", "vdelete", "vnew"]

var ui: Node3D

func all() -> Array:
	return ui.state.get("views", [])

func _find(n: String) -> Dictionary:
	for v: Dictionary in all():
		if v["name"] == n:
			return v
	return {}

## A new name that no view has
func _free() -> String:
	var i := 1
	while not _find("View %d" % i).is_empty():
		i += 1
	return "View %d" % i

func rows() -> Array:
	var out: Array = []
	var l := all()
	for i in l.size():   # A name can have each character, so the ids use the position in the list.
		out.append([{"id": "vgo:%d" % i, "text": l[i]["name"], "w": 0.4, "bg": U.C_KEY}, {"id": "vsave:%d" % i, "text": "Replace", "w": 0.2, "align": 1},
			{"id": "vname:%d" % i, "text": "Name", "w": 0.18, "align": 1}, {"id": "vdelete:%d" % i, "text": "Delete", "w": 0.22, "bg": Color("4a3340"), "align": 1}])
	if out.is_empty():
		out.append([{"text": "A view keeps the direction, the hidden solids, the cut and \"Apart\".", "w": 1.0, "col": U.C_DIM}])
	return ["Views", out, [{"id": "vnew", "text": "Keep this view", "w": 0.4, "align": 1, "bg": Color("20734a"), "off": ui.part.bodies.is_empty()}]]

func press(k: String, a: String) -> void:
	if k == "vnew":
		ui.questions.ask_text("Name of the view", _free(), func(n: String) -> void:
			if not _find(n).is_empty():
				ui.toast("The name %s is in use. Type a different name." % n, true)
			elif save(n):
				ui.toast("The view %s is in the part." % n))
		return
	if int(a) >= all().size():
		return
	var n: String = all()[int(a)]["name"]
	match k:
		"vgo":
			ui.table.visible = false
			show(n)
		"vsave":
			if save(n):
				ui.toast("%s has the present view now. Push X to undo." % n)
		"vname":
			ui.questions.ask_text("New name", n, func(to: String) -> void: ui.exec({"cmd": "view.rename", "name": n, "to": to}))
		"vdelete":
			ui.exec({"cmd": "view.delete", "name": n})

# --- Data ---

func save(n: String) -> bool:
	return ui.exec({"cmd": "view.set", "name": n, "data": data()}).get("ok", false)

## The horizontal direction of the head
func _ahead() -> Quaternion:
	var f: Vector3 = -ui.head.basis.z
	return Quaternion(Vector3.UP, atan2(-f.x, -f.z)) if Vector2(f.x, f.z).length() > 0.1 else Quaternion.IDENTITY

## The place in the room where the user looks at the model
func _spot() -> Vector3:
	return ui.head.origin + _ahead() * Vector3.FORWARD * ui.view.near + Vector3.DOWN * ui.view.low

static func _list(v: Vector3) -> Array:
	return [v.x, v.y, v.z]

## The present view, as the core keeps it
func data() -> Dictionary:
	ui.view.finish()
	var q: Quaternion = _ahead().inverse() * ui.view.turn
	var out := {"turn": [q.x, q.y, q.z, q.w], "zoom": ui.view.zoom, "at": _list(ui.view.turn.inverse() * (_spot() - ui.view.pos) / ui.view.mm()),
		"hidden": ui.part.bodies.keys().filter(ui.part.is_hidden)}
	var s: RefCounted = ui.section
	if s.on:
		out["cut"] = {"kind": s.shape.kind, "at": _list(s.shape.at), "axes": s.shape.axes.map(_list), "half": _list(s.shape.half), "whole": s.whole.keys()}
	if ui.apart.active:
		var w := {}
		for b: int in ui.apart.ways:
			w[str(b)] = _list(ui.apart.ways[b]["way"])
		out["apart"] = {"amount": ui.apart.goal, "ways": w}
	return out

## Shows a view. Only the hidden solids are a change of the part, and Undo brings them back.
func show(n: String) -> void:
	var v := _find(n)
	if v.is_empty():
		ui.toast("There is no view with the name %s." % n, true)
		return
	var d: Dictionary = v["data"]
	if ui.apart.active:
		ui.apart.finish()
	ui.part.cancel()
	_hide(d.get("hidden", []), n)
	_cut(d.get("cut", {}))
	if d.has("apart"):
		ui.apart.start()
		if ui.apart.active:
			ui.apart.take(float(d["apart"]["amount"]), d["apart"]["ways"])
	if d.has("turn"):
		var t: Array = d["turn"]
		var q := (_ahead() * Quaternion(t[0], t[1], t[2], t[3])).normalized()
		var z := clampf(float(d["zoom"]), ui.view.least, 40.0)
		ui.view.go(_spot() - q * U.v3(d["at"]) * z * 0.001, q, z)
	ui.toast("View: %s" % n)

func _hide(l: Array, n: String) -> void:
	var hidden := l.map(func(b: Variant) -> int: return int(b))
	var change: Array = ui.part.bodies.keys().filter(func(b: int) -> bool: return ui.part.is_hidden(b) != (b in hidden))
	if change.is_empty():
		return
	ui.exec({"cmd": "group.begin", "name": "View %s" % n}, true)
	for b: int in change:
		ui.exec({"cmd": "solid.set", "body": b, "hidden": b in hidden}, true)
	ui.exec({"cmd": "group.end"}, true)

func _cut(c: Dictionary) -> void:
	var s: RefCounted = ui.section
	s.stop()
	if c.is_empty():
		return
	s.shape.kind = int(c["kind"])
	s.shape.at = U.v3(c["at"])
	for i in 3:
		s.shape.axes[i] = U.v3(c["axes"][i])
	s.shape.half = U.v3(c["half"])
	s.whole = {}
	for b: Variant in c.get("whole", []):
		s.whole[int(b)] = true
	s.on = true   # The planes do not follow the hand.
