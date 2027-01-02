// SPDX-License-Identifier: LGPL-2.1-or-later
// Colors the surface by its stress, and bends it. VrStrength.mesh() gives CUSTOM0 (movement and stress) and UV.x (the pull between the layers).
shader_type spatial;
render_mode cull_disabled;

uniform float limit = 50.0;          // The stress in MPa that is red
uniform float layer_limit = 1.0e9;   // The same for the pull between the layers
uniform float bend = 0.0;            // The movement is multiplied by this.

varying float part;

void vertex() {
	VERTEX += CUSTOM0.xyz * bend;
	part = max(CUSTOM0.w / limit, UV.x / layer_limit);
}

void fragment() {
	// Blue, cyan, green, yellow and red at 0, 0.25, 0.5, 0.75 and 1
	float p = clamp(part, 0.0, 1.0) * 4.0;
	vec3 c = vec3(clamp(p - 2.0, 0.0, 1.0), clamp(min(p, 4.0 - p), 0.0, 1.0), clamp(2.0 - p, 0.0, 1.0));
	ALBEDO = mix(c, vec3(dot(c, vec3(0.33))), 0.12);
	vec3 n = normalize(cross(dFdx(VERTEX), dFdy(VERTEX)));
	NORMAL = dot(n, VERTEX) > 0.0 ? -n : n;
	ROUGHNESS = 0.7;
}
