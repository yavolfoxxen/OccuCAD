# SPDX-License-Identifier: LGPL-2.1-or-later
# Shaders for the section view and the magnifier. The normal display does not use them, because they need more time.
extends RefCounted

const ControllerModel := preload("controller_model.gd")
const SurfaceCheck := preload("surface_check.gd")

## The section hides all points where cut.xyz * point + cut.w is more than 0 for cut, cut2 and cut3. A plane that is not in use always gives 1.
## With a box (half_size is not 0), it hides all points that are farther from a plane than half_size. Refer to section_shape.gd.
## A ray can go into a solid through the section plane. It then finds the back of a face. The shader draws the cut surface there.
## The magnifier draws the same meshes again, larger around the point "lens", in a circle with the radius lens.w.
## It moves the depth of these meshes in front of all other solids.
const CODE := """
shader_type spatial;
render_mode skip_vertex_transform, cull_disabled, MODES;
uniform vec4 cut = vec4(0.0, 0.0, 0.0, -1.0);
uniform vec4 cut2 = vec4(0.0, 0.0, 0.0, 1.0);
uniform vec4 cut3 = vec4(0.0, 0.0, 0.0, 1.0);
uniform vec3 half_size = vec3(0.0);
uniform vec4 color : source_color = vec4(1.0);
uniform sampler2D image : source_color, hint_default_white, filter_linear;
uniform vec4 lens;
uniform vec3 axis;
uniform float grow = 1.0;
uniform vec3 inside : source_color = vec3(0.88, 0.61, 0.38);   // The cut surface
varying vec3 world;
varying vec3 shown;

vec3 sides(vec3 p) {
	return vec3(dot(cut.xyz, p) + cut.w, dot(cut2.xyz, p) + cut2.w, dot(cut3.xyz, p) + cut3.w);
}

void vertex() {
	world = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
	shown = lens.xyz + (world - lens.xyz) * grow;
	VERTEX = (VIEW_MATRIX * vec4(shown, 1.0)).xyz;
	NORMAL = normalize((VIEW_MATRIX * MODEL_MATRIX * vec4(NORMAL, 0.0)).xyz);
	vec4 p = PROJECTION_MATRIX * vec4(VERTEX, 1.0);
#ifdef LENS
	p.z = p.w * 0.9 + p.z * 0.1;
#endif
	POSITION = p;
}

void fragment() {
	vec3 eye = (INV_VIEW_MATRIX * vec4(EYE_OFFSET, 1.0)).xyz;
	vec3 side = sides(world);
	if (half_size.x > 0.0 ? any(greaterThan(abs(side), half_size)) : all(greaterThan(side, vec3(0.0)))) {
		discard;
	}
#ifdef LENS
	vec3 ray = shown - eye;
	if (distance(eye + ray * dot(lens.xyz - eye, axis) / dot(ray, axis), lens.xyz) > lens.w) {
		discard;
	}
	ALPHA = color.a;
#endif
#ifdef SOLID
	ALBEDO = color.rgb;
	ROUGHNESS = 0.55;
	DEPTH = FRAGCOORD.z;
	if (!FRONT_FACING) {
		// The ray must come through the cut. If not, the eye is in the solid. place: where the ray goes through each plane, 0 at the eye.
		vec3 start = sides(lens.xyz + (eye - lens.xyz) / grow);
		vec3 go = side - start;
		vec3 place;
		float last;
		if (half_size.x > 0.0) {
			vec3 outside = step(half_size, abs(start));
			place = mix(vec3(-1.0), (half_size * sign(start) - start) / mix(vec3(1.0), go, outside), outside);
			last = max(place.x, max(place.y, place.z));
			if (last < 0.0) {
				discard;
			}
		} else {
			vec3 leaves = step(side, vec3(0.0)) * (vec3(1.0) - step(start, vec3(0.0)));
			vec3 comes = step(start, vec3(0.0)) * (vec3(1.0) - step(side, vec3(0.0)));
			vec3 zero = -start / mix(vec3(1.0), go, max(leaves, comes));
			vec3 first = zero * comes;
			place = mix(vec3(2.0), zero, leaves);
			last = min(place.x, min(place.y, place.z));
			if (any(lessThanEqual(max(start, side), vec3(0.0))) || max(first.x, max(first.y, first.z)) >= last) {
				discard;
			}
		}
		// Move the surface a very small distance to the eye. Thus it hides the edges at the back of the solid.
		// The depth is in proportion to 1 / distance.
		DEPTH = FAR + (FRAGCOORD.z - FAR) * 1.0015;
		ALBEDO = vec3(0.0);
		SPECULAR = 0.0;
		EMISSION = inside * (place.x == last ? 1.0 : place.y == last ? 0.82 : 0.66);   // Each plane has its own brightness.
	}
#else
	vec4 c = color * COLOR * texture(image, UV);
	ALBEDO = c.rgb;
#ifdef FLAT
	ALPHA = c.a;
#endif
#endif
}
"""
const MODES := {"SOLID": "depth_draw_always", "LINE": "unshaded, depth_draw_always", "FLAT": "unshaded, depth_test_disabled"}
static var _made := {}

## Draws each material one time, too small to see. The graphics driver compiles a shader at its first use, and the picture
## then stops for some frames. Thus this must occur at the start, not when the user opens the section view or the magnifier.
## Keep the node: the shaders stay in memory with it.
static func warm() -> Node3D:
	var all: Array[Material] = []
	var plain := {}   # Material -> type of the mesh. The meshes of the CAD core have no texture coordinates, and a driver can compile again for this.
	for lens: bool in [false, true]:
		for kind: String in MODES:
			all.append(material(kind, lens))
			all[-1].set_shader_parameter("lens", Vector4(0, 0, 0, 1.0e6))
	for clear: bool in [false, true]:   # The materials of a solid, refer to part_editor.gd.
		var m := StandardMaterial3D.new()
		m.roughness = 0.55
		m.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA if clear else BaseMaterial3D.TRANSPARENCY_DISABLED
		all.append(m)
		plain[m] = Mesh.PRIMITIVE_TRIANGLES
	var surface := SurfaceCheck.material()
	all.append(surface)
	plain[surface] = Mesh.PRIMITIVE_TRIANGLES
	for f: String in ["clay", "inside"]:   # The sculpture, refer to sculpt_editor.gd.
		var m := ShaderMaterial.new()
		m.shader = load("res://sculpt/%s.gdshader" % f)
		all.append(m)
	var stress := ShaderMaterial.new()   # The colors of the strength calculation
	stress.shader = load("res://strength/stress.gdshader")
	all.append(stress)
	var brush := StandardMaterial3D.new()
	brush.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	brush.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	brush.cull_mode = BaseMaterial3D.CULL_DISABLED
	all.append(brush)
	var edge := StandardMaterial3D.new()   # The edges of the solids, refer to part_editor.gd.
	edge.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	all.append(edge)
	plain[edge] = Mesh.PRIMITIVE_LINES
	all.append_array(ControllerModel.materials())
	var top := Node3D.new()
	for m in all:
		var n := MeshInstance3D.new()
		if plain.has(m):
			n.mesh = small_mesh(plain[m])
		elif m in ControllerModel.materials():
			n.mesh = ControllerModel.button_mesh()
			n.scale = Vector3.ONE * 0.001
		else:
			n.mesh = BoxMesh.new()
			(n.mesh as BoxMesh).size = Vector3.ONE * 1.0e-4
		n.material_override = m
		n.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
		n.custom_aabb = AABB(Vector3.ONE * -0.1, Vector3.ONE * 0.2)
		top.add_child(n)
	var l := Label3D.new()   # The letters of the texts at the controllers, refer to _label() in vr_root.gd.
	l.text = "".join(range(33, 127).map(func(c: int) -> String: return String.chr(c)))
	l.font_size = 30
	l.outline_size = 16
	l.no_depth_test = true
	l.pixel_size = 1.0e-6
	top.add_child(l)
	return top

## A very small mesh with the same data as a solid or its edges
static func small_mesh(type: Mesh.PrimitiveType) -> ArrayMesh:
	var a := []
	a.resize(Mesh.ARRAY_MAX)
	a[Mesh.ARRAY_VERTEX] = PackedVector3Array([Vector3.ZERO, Vector3.RIGHT * 1.0e-4, Vector3.UP * 1.0e-4])
	if type == Mesh.PRIMITIVE_TRIANGLES:
		a[Mesh.ARRAY_NORMAL] = PackedVector3Array([Vector3.BACK, Vector3.BACK, Vector3.BACK])
		a[Mesh.ARRAY_INDEX] = PackedInt32Array([0, 1, 2, 0, 2, 1])
	else:
		a[Mesh.ARRAY_VERTEX].resize(2)
	var m := ArrayMesh.new()
	m.add_surface_from_arrays(type, a)
	return m

## kind: "SOLID", "LINE" (edges of a solid) or "FLAT" (drawings that are always on top).
static func material(kind: String, in_lens: bool, priority: int = 0) -> ShaderMaterial:
	var key := kind + str(in_lens)
	if not _made.has(key):
		var s := Shader.new()
		var head := "shader_type spatial;\n#define %s\n%s" % [kind, "#define LENS\n#define FAR 0.9\n" if in_lens else "#define FAR 0.0\n"]
		s.code = CODE.strip_edges().replace("shader_type spatial;\n", head).replace("MODES", MODES[kind])
		_made[key] = s
	var m := ShaderMaterial.new()
	m.shader = _made[key]
	m.render_priority = priority
	return m
