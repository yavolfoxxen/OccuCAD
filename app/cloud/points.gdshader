// SPDX-License-Identifier: LGPL-2.1-or-later
// Draws one square for each point. The alpha value of the color is the state: 0 deleted, 0.5 selected, 1 visible.
shader_type spatial;
render_mode unshaded, shadows_disabled, fog_disabled;

uniform float point_mm = 1.0;             // Size of a point in the scan
uniform float min_px = 1.5;
uniform float max_px = 14.0;
uniform vec4 brush = vec4(0.0);           // Centre and radius of the sphere in the hand
uniform vec4 brush_color : source_color = vec4(1.0, 0.7, 0.18, 1.0);
uniform vec4 selected_color : source_color = vec4(1.0, 0.16, 0.1, 1.0);
uniform vec4 cut = vec4(0.0, 0.0, 0.0, 1.0);   // Hides the points with dot(cut.xyz, p) > cut.w

varying flat vec3 tint;

void vertex() {
	float state = COLOR.a;
	vec3 p = VERTEX;
	tint = OUTPUT_IS_SRGB ? COLOR.rgb : pow(COLOR.rgb, vec3(2.2));
	if (state < 0.75) {
		tint = mix(tint, selected_color.rgb, 0.85);
	}
	if (distance(p, brush.xyz) < brush.w) {
		tint = mix(tint, brush_color.rgb, 0.7);
	}
	vec4 v = MODELVIEW_MATRIX * vec4(p, 1.0);
	float mm = length(MODELVIEW_MATRIX[0].xyz);
	POINT_SIZE = clamp(point_mm * mm * PROJECTION_MATRIX[1][1] * VIEWPORT_SIZE.y * 0.5 / max(-v.z, 0.01), min_px, max_px);
	if (state < 0.25 || dot(cut.xyz, p) > cut.w) {
		VERTEX = vec3(1e9);               // Outside the view. The graphics processor does not draw it.
		POINT_SIZE = 0.0;
	}
}

void fragment() {
	ALBEDO = tint;
}
