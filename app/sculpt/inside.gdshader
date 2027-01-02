// SPDX-License-Identifier: LGPL-2.1-or-later
// Draws the clay with its empty space, and hides one side of a plane. Where the eye looks into the clay, it sees the back of a surface. This is the cut wall.
shader_type spatial;
render_mode cull_disabled;

uniform vec3 color : source_color = vec3(0.76, 0.5, 0.38);
uniform vec3 wall : source_color = vec3(1.0, 0.7, 0.18);
uniform vec4 cut = vec4(0.0, 0.0, 0.0, -1.0);   // In the clay. It hides the points where cut.xyz * point + cut.w is more than 0.

varying vec3 place;
varying vec3 paint;

void vertex() {
	place = VERTEX;
	paint = COLOR.rgb;   // The paint. The renderer "Compatibility" uses sRGB for it and for "color". UV.x is its opacity, or 0 if the mesh has no paint.
}

void fragment() {
	if (dot(cut.xyz, place) + cut.w > 0.0) {
		discard;
	}
	ROUGHNESS = 0.6;
	if (FRONT_FACING) {
		ALBEDO = mix(color, paint, clamp(UV.x, 0.0, 1.0));
	} else {
		ALBEDO = vec3(0.0);
		SPECULAR = 0.0;
		EMISSION = wall;
	}
}
