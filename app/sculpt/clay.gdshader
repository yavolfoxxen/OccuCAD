// SPDX-License-Identifier: LGPL-2.1-or-later
// Draws the clay, and shows the area that the brush changes.
shader_type spatial;

uniform vec3 color : source_color = vec3(0.76, 0.5, 0.38);
uniform vec4 brush = vec4(0.0);           // Centre and radius of the brush, in the clay. Radius 0: no brush
uniform vec3 brush_color : source_color = vec3(1.0, 0.7, 0.18);

varying vec3 place;

void vertex() {
	place = VERTEX;
}

void fragment() {
	vec3 c = color;
	if (brush.w > 0.0) {
		float d = distance(place, brush.xyz) / brush.w;
		c = mix(c, brush_color, d < 0.95 ? 0.35 * (1.0 - d * d) : d < 1.0 ? 0.8 : 0.0);
	}
	ALBEDO = c;
	ROUGHNESS = 0.6;
}
