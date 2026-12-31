# SPDX-License-Identifier: LGPL-2.1-or-later
# The selection wheel. Hold B, move the hand to an item, and release B.
# After practice, a fast flick is sufficient: it is not necessary to look at the wheel.
extends "panel.gd"

const DEAD := 0.02        # Movement in metres before an item becomes active.
const OPEN_SUB := 0.062   # Movement that opens a sub-wheel.
const R_OUT := 268.0      # Texture points.
const R_IN := 82.0

signal chosen(id: String)

var tree: Array = []
var title := ""
var enabled: Callable          # func(id: String) -> bool
var sector := -1
var marks: Array = []        # Tools that the lesson shows with a frame.
var sticky := false            # The wheel stays open. The trigger selects.
var _start := Vector3.ZERO     # Hand position at the centre of the wheel.
var _dwell := 0.0
var _parents: Array = []

func _init() -> void:
	super()
	background = false

func build() -> void:
	setup(Vector2(600, 600))
	set_priority(60)

func open(items_: Array, title_: String, hand: Vector3, eye: Vector3, sticky_: bool = false) -> void:
	tree = items_
	title = title_
	sticky = sticky_
	sector = -1
	_dwell = 0.0
	_parents.clear()
	_start = hand
	global_transform = Transform3D(U.facing(hand, eye), hand)
	visible = true
	refresh()

func set_marks(m: Array) -> void:
	if marks != m:
		marks = m
		refresh()

## True for a tool with a frame, and for each group that contains it.
func is_marked(it: Variant) -> bool:
	return it[2].any(is_marked) if it is Array else it in marks

func close() -> void:
	visible = false

## Direction of an item: 0 is up, then clockwise.
static func sector_of(v: Vector2, n: int) -> int:
	return posmod(roundi(atan2(v.x, v.y) / TAU * n), n)

## The item in this direction. An empty place gives the nearest item.
func item_at(v: Vector2) -> int:
	var n := tree.size()
	var s := sector_of(v, n)
	if tree[s] is Array or tree[s] != "":
		return s
	var best := s
	var near := INF
	for i in n:
		var d := absf(angle_difference(atan2(v.x, v.y), TAU * i / n))
		if (tree[i] is Array or tree[i] != "") and d < near:
			near = d
			best = i
	return best

## Call in each frame while the wheel is open. Gives true if the active item changed.
func move(hand: Vector3, stick: Vector2, dt: float) -> bool:
	var l := global_basis.inverse() * (hand - _start)
	var v := Vector2(l.x, l.y)
	var s := -1
	var use_stick := stick.length() > 0.6
	if use_stick:
		s = item_at(stick)
	elif v.length() > DEAD:
		s = item_at(v)
	var changed := s != sector
	_dwell = 0.0 if changed else _dwell + dt
	sector = s
	if s >= 0 and tree[s] is Array and ((use_stick and _dwell > 0.35) or (not use_stick and v.length() > OPEN_SUB)):
		_enter(tree[s], hand)
		return true
	if changed:
		refresh()
	return changed and s >= 0

func _enter(it: Array, hand: Vector3) -> void:
	_parents.append([tree, title])
	tree = it[2]
	title = it[0]
	_start = hand
	global_position = hand
	sector = -1
	_dwell = -0.25
	refresh()

## B is released (or the trigger is pulled in a sticky wheel).
func release(hand: Vector3) -> void:
	if sector < 0:
		if sticky and not _parents.is_empty():
			var p: Array = _parents.pop_back()
			tree = p[0]
			title = p[1]
			refresh()
			return
		close()
		return
	var it: Variant = tree[sector]
	if it is Array and not _parents.is_empty() and it[0] == Actions.label(it[1]):   # A tool and its variants, for example "Pad". Move farther for the variants.
		it = it[1]
	if it is Array:
		sticky = true
		_enter(it, hand)
		return
	if enabled.is_valid() and not enabled.call(it):
		return
	close()
	chosen.emit(it)

func _paint(c: Control) -> void:
	var o := size_px * 0.5
	var n := tree.size()
	for i in n:
		var a := TAU * i / n - PI / 2
		var h := PI / n - 0.018
		var p := PackedVector2Array()
		for k in 13:
			p.append(o + Vector2.from_angle(a - h + 2 * h * k / 12) * R_OUT)
		for k in 13:
			p.append(o + Vector2.from_angle(a + h - 2 * h * k / 12) * R_IN)
		var it: Variant = tree[i]
		if it is String and it == "":
			continue
		var ok: bool = it is Array or not enabled.is_valid() or enabled.call(it)
		var active := i == sector
		c.draw_colored_polygon(p, U.C_ACCENT if active and ok else U.C_PANEL)
		if is_marked(it):
			p.append(p[0])
			c.draw_polyline(p, U.C_ACCENT, 6.0, true)
		var col := Color("10151d") if active and ok else U.C_TEXT
		if not ok:
			col.a = 0.35
		var m := o + Vector2.from_angle(a) * (R_IN + R_OUT) * 0.52
		Actions.draw_icon(c, m - Vector2(0, 16), 50, Actions.item_icon(it), col)
		put(c, Rect2(m + Vector2(-76, 14), Vector2(152, 30)), Actions.item_label(it), 23, col, 1)
		if it is Array:
			var e := o + Vector2.from_angle(a) * (R_OUT + 13)
			var d := Vector2.from_angle(a) * 9.0
			var s := Vector2(-d.y, d.x)
			c.draw_colored_polygon(PackedVector2Array([e + d, e + s, e - s]), U.C_ACCENT)
	c.draw_circle(o, R_IN - 8, U.C_PANEL)
	put(c, Rect2(o - Vector2(R_IN - 12, 20), Vector2(2 * R_IN - 24, 40)), title, 24, U.C_DIM, 1)
