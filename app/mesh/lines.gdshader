// SPDX-License-Identifier: LGPL-2.1-or-later
// The edges and the points of a mesh in the edit mode. Each one has the same width at all distances, because a line of one pixel is too thin in the headset.
shader_type spatial;
render_mode unshaded, cull_disabled, shadows_disabled;

uniform bool is_point = false;        // A point, not a line
uniform float width = 0.0016;    // Half of the width for each metre of distance

void vertex() {
	vec3 at = (MODELVIEW_MATRIX * vec4(VERTEX, 1.0)).xyz;
	float size = length(at) * width;
	if (is_point) {
		at.xy += UV * size;
	} else {
		vec3 along = normalize((MODELVIEW_MATRIX * vec4(NORMAL, 0.0)).xyz);
		vec3 side = cross(along, normalize(at));
		at += side / max(length(side), 0.001) * UV.x * size + along * UV.y * size * 0.5;
	}
	at *= is_point ? 0.994 : 0.996;   // Nearer to the eye than the face below it
	POSITION = PROJECTION_MATRIX * vec4(at, 1.0);
}

void fragment() {
	ALBEDO = COLOR.rgb;
}
