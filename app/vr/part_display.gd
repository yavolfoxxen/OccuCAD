# SPDX-License-Identifier: LGPL-2.1-or-later
# How the user sees the solids: colors, edges, hidden solids, the transparent view and the section.
# part_editor.gd owns the lists of the solids and the sketches. Other files call it with ui.part.solid_name() and similar.
extends RefCounted

const U := preload("util.gd")
const DatumView := preload("datum_view.gd")

var ui: Node3D
var part: RefCounted
var _edges := MeshInstance3D.new()   # The edges of all solids that the user can see.
var _edges_of: Array = []            # The numbers of these solids.
var _whole_edges := MeshInstance3D.new()   # The edges of the solids that the section does not cut.
var _whole := {}                     # These solids
var _other: Array = [null, null]   # Materials of the section view: {color: material} for solids, a material for edges, or null.
var _mats := {}              # Color -> material
var _edge_mat: StandardMaterial3D
static var _frame_mat: StandardMaterial3D
var _clear := false          # The solids are transparent.
var _face_mat: Material

## One mesh has the edges of all solids that the user can see. Thus they need one draw call, not one for each solid.
func _join_edges() -> void:
	var all: Array = part.bodies.keys().filter(func(id: int) -> bool: return part.bodies[id]["solid"])
	var cut := all.filter(func(id: int) -> bool: return not _whole.has(id))
	var whole := all.filter(func(id: int) -> bool: return _whole.has(id))
	if [cut, whole] != _edges_of:
		_edges_of = [cut, whole]
		_edges.mesh = ui.cad.bodies_edges(PackedInt32Array(cut))
		_whole_edges.mesh = ui.cad.bodies_edges(PackedInt32Array(whole)) if not whole.is_empty() else null

## The name, the color, "hidden" and the print side of a solid. {}: nothing is set.
func look(id: int) -> Dictionary:
	var all: Dictionary = ui.state.get("solids", {})
	return all.get(str(id), {})

func is_hidden(id: int) -> bool:
	return look(id).get("hidden", false) or ui.clay.replaced.has(id)

## The name of a solid. Without a name, it is the name of its first feature.
func solid_name(id: int) -> String:
	var n := str(look(id).get("name", ""))
	return n if n != "" else str(ui._feature(id).get("name", "Solid %d" % id))

func color_of(id: int) -> Color:
	return Color.from_string(str(look(id).get("color", "")), part.SOLID_COLOR)

func hidden_solids() -> int:
	var n := 0
	var all: Dictionary = ui.state.get("solids", {})
	for k: String in all:   # Only solids with a name, a color or "hidden" are in this list.
		n += int(all[k].get("hidden", false) and part.bodies.has(int(k)))
	return n

func _paint(id: int) -> void:
	if look(id).get("frame", false) and _other[0] == null:   # A construction solid is always transparent.
		part.bodies[id]["node"].material_override = frame_material()
		return
	var c := color_of(id)
	var m: Material = _other[0].get(c) if _other[0] != null and not _whole.has(id) else null
	if m == null:
		if not _mats.has(c):
			var s := StandardMaterial3D.new()
			s.albedo_color = c
			s.roughness = 0.55
			_mats[c] = s
			_set_clear(s)
		m = _mats[c]
	part.bodies[id]["node"].material_override = m

static func frame_material() -> StandardMaterial3D:
	if _frame_mat == null:
		_frame_mat = StandardMaterial3D.new()
		_frame_mat.albedo_color = Color(DatumView.COLOR, 0.35)
		_frame_mat.roughness = 0.55
		_frame_mat.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	return _frame_mat

func _set_clear(m: StandardMaterial3D) -> void:
	m.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA if _clear else BaseMaterial3D.TRANSPARENCY_DISABLED
	m.albedo_color.a = 0.35 if _clear else 1.0

## The section view gives its materials: {color: material} for the solids. null: the normal materials.
## whole: the solids that keep their normal materials
func use_materials(solid: Variant, edge: Material, face: Material, whole := {}) -> void:
	if _other[0] == solid and _other[1] == edge and _whole == whole:
		return
	_whole = whole.duplicate()
	_join_edges()
	_other = [solid.duplicate() if solid != null else null, edge]
	part.preview._face_node.material_override = face if face != null else _face_mat
	for id: int in part.bodies:
		_paint(id)
	_edges.material_override = edge if edge != null else _edge_mat

func edge_material() -> Material:
	return _edge_mat

func is_solid(n: Node) -> bool:
	return part.bodies.values().any(func(b: Dictionary) -> bool: return b["node"] == n)

func is_edges(n: Node) -> bool:
	return n == _edges or n == _whole_edges

## active: the open sketch, 0 for the part, or -1 to hide the full part.
func show_mode(active: int) -> void:
	var looks: Dictionary = ui.state.get("solids", {})
	for id: int in part.bodies:
		part.bodies[id]["node"].visible = active != -1 and (looks.is_empty() and ui.clay.replaced.is_empty() or not is_hidden(id))
	_edges.visible = active != -1
	_whole_edges.visible = active != -1
	for id: int in part.sketches:
		part.sketches[id].visible = id == active or (active == 0 and not part._later.has(id) and (not part._used.has(id) or part.want().begins_with("sketch") or part.want() in ["path", "points", "filled", "places", "base", "knife", "guide"] or part._selected_sketch() == id or (part.tool == "areas" and int(part.data["sketch"]) == id)))
	var clear: bool = active != 0 or ui.scan.colored() or part.want() == "pin"   # The points and the pins in the solid must be visible.
	if clear != _clear:
		_clear = clear
		for c: Color in _mats:
			_set_clear(_mats[c])
	if active != 0:
		part.preview._over.clear_surfaces()
		part.preview._ghost.visible = false
		part.preview._face_mesh.clear_surfaces()
		part.preview._face_key = ""

func bounds() -> AABB:
	var a := AABB()
	var first := true
	for id: int in part.bodies:
		if not part.bodies[id]["solid"]:
			continue
		var b: AABB = (part.bodies[id]["mesh"] as ArrayMesh).get_aabb()
		a = b if first else a.merge(b)
		first = false
	for id: int in part.sketches:
		if not part.sketches[id].visible or part.sketches[id].lines.is_empty():
			continue
		var r: Rect2 = part.sketches[id].bounds()
		for p: Vector2 in [r.position, r.end]:
			var q: Vector3 = part.sketches[id].transform * Vector3(p.x, p.y, 0)
			a = AABB(q, Vector3.ZERO) if first else a.expand(q)
			first = false
	return a

func hide_solids(l: Array[int]) -> void:
	var names: String = ", ".join(l.map(solid_name))
	ui.exec({"cmd": "group.begin", "name": "Hide a solid"}, true)
	for id in l:
		ui.exec({"cmd": "solid.set", "body": id, "hidden": true})
	ui.exec({"cmd": "group.end"}, true)
	part._no_arrows()
	ui.toast("%s: hidden. The part does not change." % names)
