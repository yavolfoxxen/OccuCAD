# SPDX-License-Identifier: LGPL-2.1-or-later
# The weight of the solids, and a mark at their common centre of gravity. The user selects the material of each solid.
extends RefCounted

const U := preload("util.gd")
## Typical densities in grams for each cubic centimetre. The user can change them for each solid.
const MATERIALS := {"PLA": 1.24, "PETG": 1.27, "ABS": 1.04, "ASA": 1.07, "TPU": 1.21, "Nylon": 1.14, "Polycarbonate": 1.2, "Acrylic": 1.19, "Resin": 1.18,
	"Aluminium": 2.7, "Steel": 7.85, "Stainless steel": 8.0, "Brass": 8.5, "Copper": 8.96, "Titanium": 4.43, "Pine wood": 0.5, "Oak wood": 0.7, "Plywood": 0.6}
const OWN := "Own material"
const COLOR := Color(1.0, 0.9, 0.2)

var ui: Node3D
var on := false                  # The mark is visible.
var _known := {}                 # Solid -> [mesh, volume in cubic millimetres, centre]. A measurement is slow, so each mesh has only one.
var _node := MeshInstance3D.new()
var _at: Variant = null

func setup() -> void:
	_node.mesh = mark_mesh(COLOR)
	_node.material_override = U.flat_material(true, 3)
	_node.visible = false
	ui.model.add_child(_node)

## The usual symbol: a circle with two dark quarters. Its radius is 1.
static func mark_mesh(col: Color) -> ArrayMesh:
	var r := U.Ribbons.new()
	r.dot(Vector2.ZERO, 1.0, Color(0.05, 0.05, 0.05, 0.9), 0.0, 24)
	for k: int in [0, 2]:
		for i in 6:
			var a := Vector2.from_angle(PI * 0.5 * (k + i / 6.0)) * 0.85
			var b := Vector2.from_angle(PI * 0.5 * (k + (i + 1) / 6.0)) * 0.85
			r.quad(Vector2.ZERO, a, b, Vector2.ZERO, col, 0.0)
	r.ring(Vector2.ZERO, 0.92, 0.16, col)
	var m := ArrayMesh.new()
	r.commit(m)
	return m

## Puts a mark at a point of the model. It faces the eye and always has the same size.
static func pose(node: Node3D, at: Vector3, eye: Vector3, size: float = 0.012) -> void:
	var p: Vector3 = (node.get_parent() as Node3D).global_transform * at
	node.global_transform = Transform3D(U.facing(p, eye).scaled(Vector3.ONE * maxf(eye.distance_to(p), 0.05) * size), p)

func _measure(id: int) -> Array:
	var mesh: Variant = ui.part.bodies[id]["mesh"]
	if not _known.has(id) or _known[id][0] != mesh:
		var r: Dictionary = ui.cad.exec({"cmd": "measure", "body": id})
		_known[id] = [mesh, float(r.get("volume", 0.0)), U.v3(r.get("center", [0, 0, 0]))]
	return _known[id]

static func density(look: Dictionary) -> float:
	return float(look.get("density", 0.0))

## Grams. 0 if the solid has no material.
func grams(id: int) -> float:
	var d := density(ui.part.look(id))
	return _measure(id)[1] * d / 1000.0 if d > 0.0 else 0.0

func solids() -> Array:
	return ui.part.bodies.keys().filter(func(id: int) -> bool: return ui.part.bodies[id]["solid"] and not ui.part.is_hidden(id) and not ui.part.look(id).get("frame", false))

static func name_of(look: Dictionary) -> String:
	return "" if density(look) <= 0.0 else str(look.get("material", OWN))

static func text(g: float) -> String:
	if U.inches:
		var oz := g / 28.349523125
		return "%s lb" % U.num(oz / 16.0, 3) if oz >= 16.0 else "%s oz" % U.num(oz, 3)
	return "%s kg" % U.num(g / 1000.0, 3) if g >= 1000.0 else "%s g" % U.num(g, 1 if g >= 10.0 else 2)

## The weight of all visible solids and their centre: {grams, center, without}. "without" is the number of solids that have no material.
## If no solid has a material, all have the same density for the centre.
func total() -> Dictionary:
	var all := solids()
	var with := all.filter(func(id: int) -> bool: return density(ui.part.look(id)) > 0.0)
	var sum := 0.0
	var at := Vector3.ZERO
	for id: int in all if with.is_empty() else with:
		var m := _measure(id)
		var w: float = m[1] * (1.0 if with.is_empty() else density(ui.part.look(id)) / 1000.0)
		sum += w
		at += (m[2] as Vector3) * w
	return {"grams": 0.0 if with.is_empty() else sum, "center": at / sum if sum > 0.0 else Vector3.ZERO, "without": all.size() - with.size(), "count": all.size()}

func total_text() -> String:
	var t := total()
	if t["count"] == 0:
		return "There is no visible solid."
	if t["grams"] <= 0.0:
		return "Weight: select a material for each solid."
	return "Weight of the visible solids: %s%s" % [text(t["grams"]), "" if t["without"] == 0 else ". Solids without a material: %d" % t["without"]]

func hint() -> String:
	var c: Vector3 = total()["center"]
	return "%s. Centre of gravity: X %s, Y %s, Z %s" % [total_text().trim_suffix("."), U.length(c.x, 2), U.length(c.y, 2), U.length(c.z, 2)]

func update() -> void:
	_node.visible = on and ui.active == 0 and ui._mode() == null and not solids().is_empty()
	if _node.visible:
		pose(_node, total()["center"], ui.eye())
