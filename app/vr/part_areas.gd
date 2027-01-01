# SPDX-License-Identifier: LGPL-2.1-or-later
# The areas of a sketch: the user selects only some shapes of a sketch for a tool.
extends RefCounted

const U := preload("util.gd")
const Actions := preload("actions.gd")
const SketchView := preload("sketch_view.gd")

var ui: Node3D
var part: RefCounted

## True if this finished feature can use only some shapes of its sketch.
func can_areas(id: int) -> bool:
	var f: Dictionary = ui._feature(id)
	return f.get("type", "") in part.AREA_TOOLS and part.sketches.has(int(f.get("sketch", 0))) and _areas(int(f["sketch"])).size() > 1

## The areas between the lines of a sketch: {at, tris, box}. The result stays until the sketch changes.
func _areas(id: int) -> Array:
	var v: SketchView = part.sketches[id]
	var old: Dictionary = v.get_meta("areas", {})
	if old.is_empty() or not is_same(old["data"], v.data):
		var out: Array = []
		for a: Dictionary in ui.cad.exec({"cmd": "sketch.areas", "sketch": id}).get("areas", []):
			var l := PackedVector2Array()
			var c: Array = a["triangles"]
			for i in range(0, c.size() - 1, 2):
				l.append(Vector2(c[i], c[i + 1]))
			if l.is_empty():
				continue
			var box := Rect2(l[0], Vector2.ZERO)
			for q in l:
				box = box.expand(q)
			out.append({"at": U.v2(a["at"]), "tris": l, "box": box})
		old = {"data": v.data, "list": out}
		v.set_meta("areas", old)
	return old["list"]

## The number of the area at this point, or -1.
func _area_at(id: int, q: Vector2) -> int:
	var l := _areas(id)
	for i in l.size():
		if (l[i]["box"] as Rect2).grow(1e-6).has_point(q):
			var t: PackedVector2Array = l[i]["tris"]
			for k in range(0, t.size() - 2, 3):
				# Also accept a point on the line between two triangles. The function of Godot does not.
				var a := (t[k + 1] - t[k]).cross(q - t[k])
				var b := (t[k + 2] - t[k + 1]).cross(q - t[k + 1])
				var c := (t[k] - t[k + 2]).cross(q - t[k + 2])
				if minf(a, minf(b, c)) >= -1e-6 or maxf(a, maxf(b, c)) <= 1e-6:
					return i
	return -1

func _points_of(list: Array) -> Array:
	return list.map(func(p: Dictionary) -> Array: return U.arr(p["at"]))

## Keeps the selected areas for the next tool. An empty list means all shapes.
func _choose(id: int, areas: Array) -> void:
	part._shapes = {} if areas.is_empty() else {"sketch": id, "areas": areas, "seen": part.sketches[id].data}

## Starts the selection of areas. feature: the finished feature that gets them. then: the tool that continues after it.
func _open_areas(id: int, areas: Array, feature: int = 0, then: String = "") -> void:
	var was: String = part.op
	var words := [part.spoken, part.spoken2, part.saying.said.duplicate()]
	if feature == 0:
		part.cancel()
	part.sel.clear()
	part._no_arrows()
	part.spoken = words[0]
	part.spoken2 = words[1]
	part.saying.said = words[2]
	part.tool = "areas"
	part.step = 0
	part.data = {"sketch": id, "seen": part.sketches[id].data}
	if feature != 0:
		part.data["feature"] = feature
	if then != "":
		part.data["then"] = then
		part.data["op"] = was
	for a: Array in areas:
		var i := _area_at(id, U.v2(a))
		if i >= 0:
			part.picks.append(_area(id, i))

func _area(id: int, i: int) -> Dictionary:
	return {"kind": "area", "body": 0, "n": i, "at": _areas(id)[i]["at"]}

## Changes the areas that a finished feature uses. The model shows the solid before the feature.
func change_areas(id: int) -> void:
	var sketch := int(ui._feature(id)["sketch"])
	var now: Dictionary = ui.exec({"cmd": "sketch.areas", "sketch": sketch, "feature": id})
	part.cancel()
	if not now.get("ok", false) or not ui.exec({"cmd": "feature.show_before", "feature": id}).get("ok", false):
		return
	_open_areas(sketch, now["areas"].filter(func(a: Dictionary) -> bool: return a.get("selected", false)).map(func(a: Dictionary) -> Array: return a["at"]), id)
	if now.get("lost", false):
		ui.toast("Some of the shapes are not in the sketch now. Select new ones.", true)

## The centre of the shapes that the tool uses
func _centre(v: SketchView) -> Vector2:
	var out := Rect2()
	for a: Array in part.data.get("areas", []):
		var i := _area_at(int(part.data["sketch"]), U.v2(a))
		if i >= 0:
			var b: Rect2 = _areas(int(part.data["sketch"]))[i]["box"]
			out = b if out.size == Vector2.ZERO else out.merge(b)
	return out.get_center() if out.size != Vector2.ZERO else v.bounds().get_center()

func _areas_done() -> void:
	var at := _points_of(part.picks)
	var id := int(part.data["sketch"])
	if part.data.has("feature"):
		# The state gets show_before = 0 after a correct change. Then load_state() stops this tool.
		if ui.exec({"cmd": "feature.edit", "feature": part.data["feature"], "areas": at}).get("ok", false):
			ui.toast("The feature uses the selected shapes." if not at.is_empty() else "The feature uses all shapes.")
			ui.tick(0.6)
		return
	if at.is_empty() and not (part.sketches[id] as SketchView).closed:
		ui.toast("This sketch has open ends. Select one shape or more.", true)
		return
	var then: String = part.data.get("then", "")
	var was: String = part.data.get("op", part.op)
	var words := [part.spoken, part.spoken2, part.saying.said.duplicate()]
	part.cancel()
	_choose(id, at)
	part.select_sketch(id)
	ui.tick(0.6)
	if then != "":
		part.spoken = words[0]
		part.spoken2 = words[1]
		part.saying.next_said = words[2]
		part.action(then)
		part.op = was
