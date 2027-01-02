# SPDX-License-Identifier: LGPL-2.1-or-later
# Colors the faces that need support on a 3D printer. The print side of each solid tells which direction is down.
extends RefCounted

const U := preload("util.gd")
const COLOR := Color(1.0, 0.42, 0.15, 0.75)

var ui: Node3D
var on := false
var limit := 45.0        # Degrees between the face and the printer. A flatter face needs support.
var area := 0.0          # Sum of the faces of all visible solids, in square millimetres
var _mesh := ArrayMesh.new()
var _node := MeshInstance3D.new()
var _key: Array = []

func setup() -> void:
	_node.mesh = _mesh
	_node.material_override = U.flat_material(false, 1)   # The solid hides them: the user must look from below.
	_node.visible = false
	ui.model.add_child(_node)

## The visible solids that have a print side.
func solids() -> Array:
	return ui.part.bodies.keys().filter(func(id: int) -> bool: return ui.part.bodies[id]["solid"] and int(ui.part.look(id).get("print_face", 0)) > 0)

func text() -> String:
	if solids().is_empty():
		return "Support: select the flat face that goes on the printer, then push \"Print side\"."
	var a := "%s in\u00b2" % U.num(area / (U.INCH * U.INCH), 3) if U.inches else "%s mm\u00b2" % U.num(area, 1)
	return "Support: %s of faces are flatter than %s\u00b0." % [a, U.num(limit, 1)] if area > 0.0 else "Support: not necessary. No face is flatter than %s\u00b0." % U.num(limit, 1)

## Call in each frame, after the editors. It calculates again only after a change.
func update() -> void:
	_node.visible = on and ui.active == 0 and not ui.scan.active and not ui.mesh.active and not ui.plate.active and not ui.joint.active and not ui.apart.active and not ui.clay.hides_part() and not ui.section.active()
	if not on:
		if not _key.is_empty():
			_key = []
			_mesh.clear_surfaces()
		return
	var key: Array = [limit]
	for id: int in solids():
		key.append_array([id, ui.part.bodies[id]["mesh"], int(ui.part.look(id)["print_face"])])
	if key == _key:
		return
	_key = key
	area = 0.0
	var r := U.Ribbons.new()
	for i in range(1, key.size(), 3):
		var d: Dictionary = ui.cad.support_faces(key[i], key[i + 2], limit)
		area += d["area"]
		r.v.append_array(d["triangles"])
	r._fill(r.v.size(), COLOR)
	r.commit(_mesh)
