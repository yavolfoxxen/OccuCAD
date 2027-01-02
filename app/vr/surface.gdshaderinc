// SPDX-License-Identifier: LGPL-2.1-or-later
// The colors of "Examine surface": stripes, curvature or the angle to a direction. The solids and the clay use this file.
uniform int check = 0;                    // 0: normal color, 1: stripes, 2: curvature, 3: angle
uniform vec3 way = vec3(0.0, 1.0, 0.0);   // The direction for the angle, in the room
uniform float least = 0.05;               // Sine of the smallest angle
uniform float unit = 0.001;               // Metres of 1 mm of the model in the room

const float LAMPS = 24.0;                 // Number of dark stripes around the user

// The largest curvature at a pixel. The changes of the normal and of the position to the next pixels give it.
float curvature(vec3 p, vec3 n) {
	vec3 px = dFdx(p);
	vec3 py = dFdy(p);
	vec3 nx = dFdx(n);
	vec3 ny = dFdy(n);
	float e = dot(px, px);
	float f = dot(px, py);
	float g = dot(py, py);
	float l = dot(nx, px);
	float m = 0.5 * (dot(nx, py) + dot(ny, px));
	float o = dot(ny, py);
	float d = max(e * g - f * f, 1e-20);
	float mean = 0.5 * (l * g - 2.0 * m * f + o * e) / d;
	return abs(mean) + sqrt(max(mean * mean - (l * o - m * m) / d, 0.0));
}

// c: the normal color. n and view: in the room. p: the position
vec3 surface_color(vec3 c, vec3 n, vec3 view, vec3 p) {
	if (check == 1) {   // The lamps are long and horizontal. They do not move with the head or the model.
		vec3 r = reflect(-view, n);
		float a = atan(r.y, r.z) / 6.2831853 * LAMPS;
		float w = LAMPS / 6.2831853 * length(fwidth(r.yz)) / max(length(r.yz), 0.05);
		float s = abs(fract(a) - 0.5) * 2.0;
		return mix(vec3(0.03), vec3(0.85), mix(smoothstep(0.5 - w, 0.5 + w, s), 0.5, clamp(w - 0.5, 0.0, 1.0)));
	}
	if (check == 2) {   // Red: a radius of 1 mm or less. Yellow: 10 mm. Green: 100 mm. Blue: 1 m or more, or flat.
		float t = clamp(1.0 + log(max(curvature(p, n) * unit, 1e-6)) / 6.9077553, 0.0, 1.0) * 3.0;
		return t > 2.0 ? mix(vec3(0.9, 0.75, 0.1), vec3(0.85, 0.1, 0.08), t - 2.0) : t > 1.0 ? mix(vec3(0.15, 0.6, 0.25), vec3(0.9, 0.75, 0.1), t - 1.0) : mix(vec3(0.15, 0.3, 0.75), vec3(0.15, 0.6, 0.25), t);
	}
	if (check == 3) {
		float s = dot(n, way);
		return s > least ? vec3(0.15, 0.6, 0.25) : s < -least ? vec3(0.15, 0.3, 0.75) : vec3(0.85, 0.12, 0.08);
	}
	return c;
}
