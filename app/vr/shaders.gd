# SPDX-License-Identifier: LGPL-2.1-or-later
# Shaders for the section view and the magnifier. The normal display does not use them, because they need more time.
extends RefCounted

## The section hides all points where cut.xyz * point + cut.w is more than 0.
## A ray can go into a solid through the section plane. It then finds the back of a face. The shader draws the cut surface there.
## The magnifier draws the same meshes again, larger around the point "lens", in a circle with the radius lens.w.
## It moves the depth of these meshes in front of all other solids.
const CODE := """
shader_type spatial;
render_mode skip_vertex_transform, cull_disabled, MODES;
uniform vec4 cut = vec4(0.0, 0.0, 0.0, -1.0);
uniform vec4 color : source_color = vec4(1.0);
uniform sampler2D image : source_color, hint_default_white, filter_linear;
uniform vec4 lens;
uniform vec3 axis;
uniform float grow = 1.0;
varying vec3 world;
varying vec3 shown;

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
	float side = dot(cut.xyz, world) + cut.w;
	if (side > 0.0) {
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
		float start = dot(cut.xyz, lens.xyz + (eye - lens.xyz) / grow) + cut.w;
		if (start <= 0.0) {
			discard;
		}
		// Move the surface a very small distance to the eye. Thus it hides the edges at the back of the solid.
		// The depth is in proportion to 1 / distance.
		DEPTH = FAR + (FRAGCOORD.z - FAR) * 1.0015;
		ALBEDO = vec3(0.0);
		SPECULAR = 0.0;
		EMISSION = vec3(0.75, 0.33, 0.12);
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
