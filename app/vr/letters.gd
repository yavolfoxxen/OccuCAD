# SPDX-License-Identifier: LGPL-2.1-or-later
# Makes the shape of a text for the core. The letters come from the font of Godot (Open Sans).
# The unit is the length of the base line: (0, 0) is its start, (1, 0) is its end, and y goes up.
extends RefCounted

const SIZE := 1000         # Font size for the shapes. A large size gives accurate shapes.
const MOST := 80           # Characters in one text.

## Gives {text, outline, polys, ratio}, or {error}. outline is for the core. polys has one closed line for each
## contour, for the preview. ratio is the length of the base line divided by the height of a capital letter.
static func shape(text: String) -> Dictionary:
	if text.strip_edges() == "":
		return {"error": "The text is empty."}
	if text.length() > MOST:
		return {"error": "The text is too long. It can have %d characters." % MOST}
	var ts := TextServerManager.get_primary_interface()
	var fonts := ThemeDB.fallback_font.get_rids()
	var line := ts.create_shaped_text()
	ts.shaped_text_add_string(line, text, fonts, SIZE)
	ts.shaped_text_shape(line)
	var contours: Array[Array] = []
	var x := 0.0
	var missing := ""
	for g: Dictionary in ts.shaped_text_get_glyphs(line):
		var font: RID = g["font_rid"]
		if not font.is_valid() or int(g["index"]) == 0:
			missing = text.substr(int(g["start"]), int(g["end"]) - int(g["start"]))
			break
		for i in maxi(1, int(g["repeat"])):
			_contours(ts.font_get_glyph_contours(font, SIZE, int(g["index"])), Vector2(x, 0) + g["offset"], contours)
			x += float(g["advance"])
	ts.free_rid(line)
	if missing != "":
		return {"error": "The app does not have the character \"%s\"." % missing}
	if contours.is_empty() or x <= 0.0:
		return {"error": "The text has no letters."}
	var outline := []
	var polys: Array[PackedVector2Array] = []
	for c in contours:
		var out := []
		var poly := PackedVector2Array()
		for q: Array in c:   # [point] or [control point, point]
			var p: Vector2 = q[-1] / x
			if q.size() == 1:
				out.append([p.x, p.y])
				poly.append(p)
			else:
				var m: Vector2 = q[0] / x
				out.append([m.x, m.y, p.x, p.y])
				var a := poly[-1]
				for i in range(1, 6):
					var t := i / 5.0
					poly.append(a.lerp(m, t).lerp(m.lerp(p, t), t))
		if poly[0].distance_to(poly[-1]) > 1e-9:
			poly.append(poly[0])
		outline.append(out)
		polys.append(poly)
	return {"text": text, "outline": outline, "polys": polys, "ratio": x / _capital(ts, fonts)}

## Height of the letter H.
static func _capital(ts: TextServer, fonts: Array[RID]) -> float:
	var h := 0.0
	for p: Vector3 in ts.font_get_glyph_contours(fonts[0], SIZE, ts.font_get_glyph_index(fonts[0], SIZE, "H".unicode_at(0), 0)).get("points", []):
		h = maxf(h, -p.y)
	return h if h > 0.0 else SIZE * 0.7

## The contours of one letter. In a TrueType font, a point is on the curve (z = 1) or is a control point (z = 0).
## Between two control points there is a point in the middle that the font does not contain.
static func _contours(g: Dictionary, at: Vector2, out: Array[Array]) -> void:
	var points: PackedVector3Array = g.get("points", PackedVector3Array())
	var from := 0
	for last: int in g.get("contours", PackedInt32Array()):
		var p := PackedVector2Array()
		var on: Array[bool] = []
		for i in range(from, last + 1):
			p.append(at + Vector2(points[i].x, -points[i].y))
			on.append(int(points[i].z) == TextServer.CONTOUR_CURVE_TAG_ON)
		from = last + 1
		var n := p.size()
		if n < 3:
			continue
		var first := on.find(true)
		var start := p[first] if first >= 0 else (p[0] + p[n - 1]) * 0.5
		var c := [[start]]
		var control: Variant = null
		for k: int in range(1, n + 1) if first >= 0 else range(0, n):
			var i := (first + k) % n if first >= 0 else k
			if on[i]:
				c.append([p[i]] if control == null else [control, p[i]])
				control = null
			else:
				if control != null:
					c.append([control, ((control as Vector2) + p[i]) * 0.5])
				control = p[i]
		if control != null:
			c.append([control, start])
		out.append(c)

## Moves the lines of a shape to a base line from a to b.
static func place(polys: Array, a: Vector2, b: Vector2) -> Array[PackedVector2Array]:
	var x := b - a
	var t := Transform2D(x, Vector2(-x.y, x.x), a)
	var out: Array[PackedVector2Array] = []
	for p: PackedVector2Array in polys:
		out.append(t * p)
	return out
