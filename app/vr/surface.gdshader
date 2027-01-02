// SPDX-License-Identifier: LGPL-2.1-or-later
// A solid with the colors of "Examine surface"
shader_type spatial;
#include "res://vr/surface.gdshaderinc"

void fragment() {
	vec3 n = normalize((INV_VIEW_MATRIX * vec4(NORMAL, 0.0)).xyz);
	vec3 view = (INV_VIEW_MATRIX * vec4(VIEW, 0.0)).xyz;
	ALBEDO = surface_color(vec3(0.6), n, view, (INV_VIEW_MATRIX * vec4(VERTEX, 1.0)).xyz);
	ROUGHNESS = 0.7;
	SPECULAR = 0.2;
}
