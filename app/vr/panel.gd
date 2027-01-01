# SPDX-License-Identifier: LGPL-2.1-or-later
# A flat panel in 3D. It draws its items to a texture only when something changes, so it uses one draw call.
extends Node3D

const U := preload("util.gd")
const Actions := preload("actions.gd")
const SMALL := 16   # The smallest text, in points: 8 mm at 0.5 m. See docs/INTERFACE.md.
const PPM := 2000.0   # Texture points for each metre. This agrees with the Quest 2 display at 0.5 m.

signal pressed(id: String)

## Each item: {id, rect: Rect2, text, and optionally icon, size, col, bg, align (0 left, 1 centre), off: bool, on: bool, mark: bool (a bright frame)}
var items: Array[Dictionary] = []
var size_px := Vector2(600, 400)
var hover := -1
var background := true

var _priority := 50
var _vp: SubViewport
var _canvas: Control
var _quad: MeshInstance3D
var _font: Font

func _init() -> void:
	visible = false

func setup(px: Vector2) -> void:
	size_px = px
	_font = ThemeDB.fallback_font
	if _vp == null:
		_vp = SubViewport.new()
		_vp.transparent_bg = true
		_vp.disable_3d = true
		_vp.render_target_update_mode = SubViewport.UPDATE_DISABLED
		add_child(_vp)
		_canvas = Control.new()
		_canvas.draw.connect(func() -> void: _paint(_canvas))
		_vp.add_child(_canvas)
		_quad = MeshInstance3D.new()
		_quad.mesh = QuadMesh.new()
		var m := U.flat_material(true, _priority)
		m.vertex_color_use_as_albedo = false
		m.albedo_texture = _vp.get_texture()
		m.texture_filter = BaseMaterial3D.TEXTURE_FILTER_LINEAR
		_quad.material_override = m
		add_child(_quad)
	_vp.size = Vector2i(px)
	_canvas.size = px
	(_quad.mesh as QuadMesh).size = px / PPM
	refresh()

func refresh() -> void:
	if _canvas != null:
		_canvas.queue_redraw()
		_vp.render_target_update_mode = SubViewport.UPDATE_ONCE

func set_priority(p: int) -> void:
	_priority = p
	if _quad != null:
		(_quad.material_override as StandardMaterial3D).render_priority = p

## Texture point below a ray. Gives null if the ray does not hit the panel.
func hit(o: Vector3, d: Vector3) -> Variant:
	if not is_visible_in_tree():
		return null
	var p: Variant = U.ray_plane(o, d, global_position, global_basis.z)
	if p == null or d.dot(global_basis.z) > 0.0:
		return null
	var l := to_local(p)
	var q := Vector2(l.x, -l.y) * PPM + size_px * 0.5
	return q if Rect2(Vector2.ZERO, size_px).has_point(q) else null

func item_at(q: Vector2) -> int:
	for i in range(items.size() - 1, -1, -1):
		if items[i].get("id", "") != "" and not items[i].get("off", false) and (items[i]["rect"] as Rect2).grow(3).has_point(q):
			return i
	return -1

## Moves the pointer. Gives true if the pointer went to a different item.
func point(q: Variant) -> bool:
	var h := -1 if q == null else item_at(q)
	if h == hover:
		return false
	hover = h
	refresh()
	return h >= 0

func press() -> bool:
	if hover < 0 or hover >= items.size():
		return false
	pressed.emit(items[hover]["id"])
	return true

func find(id: String) -> Dictionary:
	for it in items:
		if it.get("id", "") == id:
			return it
	return {}

func _paint(c: Control) -> void:
	if background:
		_box(c, Rect2(Vector2.ZERO, size_px), U.C_PANEL, 26)
	for i in items.size():
		var it := items[i]
		var r: Rect2 = it["rect"]
		var off: bool = it.get("off", false) or it.get("dim", false)   # A dim item tells the reason when the user pushes it.
		var bg: Color = it.get("bg", Color.TRANSPARENT)
		if it.get("on", false):
			bg = U.C_ON
		if i == hover:
			bg = U.C_ACCENT
		if bg.a > 0.0:
			_box(c, r, bg * Color(1, 1, 1, 0.4 if off else 1.0), 12)
		if it.get("mark", false):
			_box(c, r, Color.TRANSPARENT, 12, U.C_ACCENT)
		var col: Color = Color("10151d") if i == hover else it.get("col", U.C_TEXT)
		if off:
			col.a = 0.35
		var fs: int = it.get("size", 26)
		var text: String = it.get("text", "")
		if it.get("image") != null:
			var z := minf(r.size.x, r.size.y)
			c.draw_texture_rect(it["image"], Rect2(r.get_center() - Vector2(z, z) * 0.5, Vector2(z, z)), false)
		if it.has("icon"):
			var two: bool = it.has("lines")   # This row can have two lines. The icons then stay at one height.
			var s := minf(r.size.y - fs * 2.6 - 4.0 if two else r.size.y * (0.5 if text != "" else 0.62), 60)
			Actions.draw_icon(c, r.position + Vector2(r.size.x * 0.5, 4.0 + s * 0.5) if two else r.get_center() - Vector2(0, fs * 0.55 if text != "" else 0.0), s, it["icon"], col)
			if text != "":
				var lines: PackedStringArray = it.get("lines", PackedStringArray([text]))
				for n in lines.size():
					put(c, Rect2(r.position + Vector2(0, r.size.y - fs * (0.3 + 1.15 * (lines.size() - n))), Vector2(r.size.x, fs * 1.15)), lines[n], fs, col, 1)
		elif text != "":
			put(c, r, text, fs, col, it.get("align", 1))

func _box(c: Control, r: Rect2, col: Color, radius: int, frame := Color.TRANSPARENT) -> void:
	var s := StyleBoxFlat.new()
	s.bg_color = col
	s.set_corner_radius_all(radius)
	if frame.a > 0.0:
		s.border_color = frame
		s.set_border_width_all(5)
	c.draw_style_box(s, r)

## Puts a row of buttons with an icon and a name between x and x + w. A name can have two lines, and a long name gets a wider button.
## So the names stay at SMALL points or more. `least` is the number of places if the row has fewer buttons.
func row(buttons: Array, x: float, y: float, w: float, h: float, least := 1) -> void:
	const GAP := 4.0
	var fs := SMALL
	var need: Array[float] = []
	var sum := 0.0
	while true:
		need.clear()
		sum = 0.0
		for it: Dictionary in buttons:
			var best := split_name(it["text"], fs)
			var wide := 0.0
			for l in best:
				wide = maxf(wide, _width(l, fs))
			it["lines"] = best
			it["size"] = fs
			need.append(wide + 4.0 + GAP)
			sum += wide + 4.0 + GAP
		if sum <= w or fs <= 10:
			break
		fs -= 1
	# The buttons are equal, but a button with a long name takes space from the others.
	var each := w / maxi(least, buttons.size())
	for _i in 12:
		var more := 0.0
		var free := 0
		for n in need:
			if n > each:
				more += n
			else:
				free += 1
		var e := minf(each, (w - more) / free) if free > 0 else each
		if absf(e - each) < 0.01:
			break
		each = e
	for i in buttons.size():
		var b := maxf(need[i], each)
		buttons[i]["rect"] = Rect2(x, y, b - GAP, h)
		items.append(buttons[i])
		x += b

## The name on two lines, at the space that gives the smallest width. One word stays on one line.
func split_name(t: String, fs: int) -> PackedStringArray:
	var best := PackedStringArray([t])
	var words := t.split(" ")
	var wide := _width(t, fs)
	for k in range(1, words.size()):
		var two := PackedStringArray([" ".join(words.slice(0, k)), " ".join(words.slice(k))])
		var z := maxf(_width(two[0], fs), _width(two[1], fs))
		if z < wide:
			wide = z
			best = two
	return best

func _width(t: String, fs: int) -> float:
	return ThemeDB.fallback_font.get_string_size(t, HORIZONTAL_ALIGNMENT_LEFT, -1, fs).x

## Text in a box. The text becomes smaller if it is too wide.
func put(c: Control, r: Rect2, text: String, fs: int, col: Color, align: int = 1) -> void:
	var room := r.size.x - (12.0 if fs > 20 else 4.0)
	var w := _font.get_string_size(text, HORIZONTAL_ALIGNMENT_LEFT, -1, fs).x
	if w > room:
		fs = maxi(10, int(fs * room / w))
		w = _font.get_string_size(text, HORIZONTAL_ALIGNMENT_LEFT, -1, fs).x
	var x := r.position.x + (6.0 if align == 0 else (r.size.x - w) * 0.5)
	var y := r.get_center().y + (_font.get_ascent(fs) - _font.get_descent(fs)) * 0.5
	c.draw_string(_font, Vector2(x, y), text, HORIZONTAL_ALIGNMENT_LEFT, room + 2, fs, col)

## Divides a text into lines.
func _wrap(t: String, w: float, fs: int) -> PackedStringArray:
	var out := PackedStringArray()
	var l := ""
	for k in t.split(" ", false):
		var n := k if l == "" else l + " " + k
		if ThemeDB.fallback_font.get_string_size(n, HORIZONTAL_ALIGNMENT_LEFT, -1, fs).x > w and l != "":
			out.append(l)
			l = k
		else:
			l = n
	out.append(l)
	return out
