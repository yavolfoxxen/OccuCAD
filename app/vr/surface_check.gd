# SPDX-License-Identifier: LGPL-2.1-or-later
# "Examine surface": stripes, curvature or angle on the solids and the clay. Only the material changes. surface.gdshaderinc has the colors.
# The tools of the part continue to operate. The section view hides these colors.
extends RefCounted

const U := preload("util.gd")
const SHADER := preload("surface.gdshader")
enum {STRIPES = 1, CURVATURE, ANGLE}
const NAMES := {STRIPES: "Stripes", CURVATURE: "Curvature", ANGLE: "Angle"}
const FEW := 600000            # Corners of triangles. For a larger solid, the app does not read the mesh: this stops the picture.

var ui: Node3D
var on := false
var kind := STRIPES
var limit := 3.0               # Degrees. A smaller angle to the direction is red.
var way := Vector3.BACK        # The direction for the angle, in the model
var _mat: ShaderMaterial
var _shown := false
var _mesh: Array = []          # [mesh, its positions, its normals, its index]
var _at: Array = []            # [body, triangle, radius] of the last answer

static func material() -> ShaderMaterial:
	var m := ShaderMaterial.new()
	m.shader = SHADER
	return m

func toggle() -> void:
	on = not on

func next() -> String:
	kind = kind % NAMES.size() + 1
	return NAMES[kind]

## Call in each frame, after the section view.
func update() -> void:
	var here: bool = on and ui.active == 0 and ui._mode() == null and not ui.section.active()
	if here:
		if _mat == null:
			_mat = material()
		_apply(_mat, kind)
		var all := {}
		for b: int in ui.part.bodies:
			all[ui.part.color_of(b)] = _mat
		ui.part.use_materials(all, null, null)
	elif _shown and not ui.section.active():
		ui.part.use_materials(null, null, null)
	_shown = here
	var clay: bool = on and not ui.section.active()
	for v: Dictionary in ui.clay.views.values():
		_apply(v["node"].get("material"), kind if clay else 0)

func _apply(m: ShaderMaterial, check: int) -> void:
	if check == 0 and not m.get_shader_parameter("check"):
		return
	m.set_shader_parameter("check", check)
	if check == 0:
		return
	m.set_shader_parameter("way", (ui.model.global_basis * way).normalized())
	m.set_shader_parameter("least", sin(deg_to_rad(limit)))
	m.set_shader_parameter("unit", ui.model.global_basis.x.length())

## The text for the hand panel. hit: the solid and the triangle below the pointer, or {}
func text(hit: Dictionary) -> String:
	match kind:
		STRIPES:
			return "Stripes: a bend or a step in a stripe shows an edge between two faces."
		ANGLE:
			return "Green: more than %s\u00b0. Red: less. Blue: the opposite side." % U.num(limit, 1)
	var r := radius_at(hit)
	return "Red: radius of 1 mm or less. Yellow: 10 mm. Green: 100 mm. Blue: flat." if r == 0.0 else "Flat here." if r > 1e5 else "Smallest radius here: %s." % U.length(r, 1)

## The smallest radius at the triangle below the pointer. 0: not known. More than 1e5: flat
func radius_at(hit: Dictionary) -> float:
	if hit.is_empty() or not ui.part.bodies.has(hit["body"]):
		return 0.0
	var m: ArrayMesh = ui.part.bodies[hit["body"]]["mesh"]
	if _mesh.is_empty() or _mesh[0] != m:
		if m.surface_get_array_index_len(0) > FEW or m.surface_get_array_len(0) > FEW:
			return 0.0
		var a := m.surface_get_arrays(0)
		_mesh = [m, a[Mesh.ARRAY_VERTEX], a[Mesh.ARRAY_NORMAL], a[Mesh.ARRAY_INDEX] if a[Mesh.ARRAY_INDEX] != null else PackedInt32Array()]
		_at = []
	if _at.is_empty() or _at[0] != hit["tri"]:
		var i: Array = [0, 1, 2].map(func(k: int) -> int: return _mesh[3][hit["tri"] * 3 + k] if not _mesh[3].is_empty() else hit["tri"] * 3 + k)
		_at = [hit["tri"], radius_of(i.map(func(k: int) -> Vector3: return _mesh[1][k]), i.map(func(k: int) -> Vector3: return _mesh[2][k]))]
	return _at[1]

## The smallest radius of a surface, from the corners of a triangle and the normals there. The same rule as in the shader.
static func radius_of(p: Array, n: Array) -> float:
	var px: Vector3 = p[1] - p[0]
	var py: Vector3 = p[2] - p[0]
	var nx: Vector3 = n[1] - n[0]
	var ny: Vector3 = n[2] - n[0]
	var e := px.dot(px)
	var f := px.dot(py)
	var g := py.dot(py)
	var d := e * g - f * f
	if d < 1e-12:
		return 0.0
	var l := nx.dot(px)
	var m := 0.5 * (nx.dot(py) + ny.dot(px))
	var o := ny.dot(py)
	var mean := 0.5 * (l * g - 2.0 * m * f + o * e) / d
	var k := absf(mean) + sqrt(maxf(mean * mean - (l * o - m * m) / d, 0.0))
	return 1.0 / maxf(k, 1e-6)
