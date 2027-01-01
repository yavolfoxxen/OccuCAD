# SPDX-License-Identifier: LGPL-2.1-or-later
# The row "My tools" on the hand panel: the favorites and the last used tools of each mode.
# A tool keeps its place, so the hand learns it. A new tool goes to the place of the tool that the user did not use for the longest time.
extends RefCounted

const MOST := 7
## The first tools of a new user. The last one ends the mode, and it is a favorite from the start.
const START := {
	"sketch": ["line", "rect", "circle", "dimension", "trim", "corner", "finish_sketch"],
	"part": ["new_sketch", "pad", "pocket", "hole", "fillet", "mirror3d", "move_solid"],
	"scan": ["scan_sphere", "scan_box", "scan_delete", "scan_clean", "scan_cylinder", "scan_level", "scan_close"],
	"clay": ["clay_add", "clay_smooth", "clay_move", "clay_inflate", "clay_mirror", "clay_size", "clay_done"],
	"mesh": ["mesh_extrude", "mesh_inset", "mesh_loop_cut", "mesh_smooth", "mesh_all", "mesh_mirror", "mesh_done"],
}
const FIXED := ["finish_sketch", "scan_close", "clay_done", "mesh_done"]
## These are always on the panel, or they are not tools.
const NEVER := ["undo", "redo", "lock_view", "variables", "history", "help", "magnifier", "delete", "select", "select_all"]

var _modes := {}   # Name of the mode -> {"tools": Array, "favorites": Array, "times": {id: number}}
var _count := 0

func _of(mode: String, more: Array = []) -> Dictionary:
	if not _modes.has(mode):
		var t: Array = START.get(mode, more).slice(0, MOST)
		_modes[mode] = {"tools": t, "favorites": t.filter(func(id: String) -> bool: return id in FIXED), "times": {}}
	return _modes[mode]

## The first tools of an added mode. Without this, its row is empty until the user starts a tool.
func start(mode: String, tools: Array, end: String) -> void:
	_of(mode, tools)
	if end in _modes[mode]["tools"] and not end in _modes[mode]["favorites"]:
		_modes[mode]["favorites"].append(end)

func tools(mode: String) -> Array:
	return _of(mode)["tools"]

func is_favorite(mode: String, id: String) -> bool:
	return id in _of(mode)["favorites"]

## Gives true if the row changed.
func used(mode: String, id: String) -> bool:
	if id in NEVER:
		return false
	var m := _of(mode)
	_count += 1
	m["times"][id] = _count
	var was: Array = m["tools"].duplicate()
	_put(m, id)
	return m["tools"] != was

## Gives false if there is no place for one more favorite.
func toggle(mode: String, id: String) -> bool:
	var m := _of(mode)
	if id in m["favorites"]:
		m["favorites"].erase(id)
		return true
	if m["favorites"].size() >= MOST:
		return false
	_put(m, id)
	m["favorites"].append(id)
	return true

func _put(m: Dictionary, id: String) -> void:
	var t: Array = m["tools"]
	if id in t:
		return
	if t.size() < MOST:
		t.append(id)
		return
	var old := -1
	for i in t.size():   # Of two tools without a use, the last one goes first.
		if not t[i] in m["favorites"] and (old < 0 or m["times"].get(t[i], 0) <= m["times"].get(t[old], 0)):
			old = i
	if old >= 0:
		t[old] = id

func save(c: ConfigFile) -> void:
	for k: String in _modes:
		c.set_value("my_tools", k, [_modes[k]["tools"], _modes[k]["favorites"]])

## known(mode, id) tells if this version of the app has the tool in this mode.
func read(c: ConfigFile, known: Callable) -> void:
	for k: String in c.get_section_keys("my_tools") if c.has_section("my_tools") else PackedStringArray():
		var v: Variant = c.get_value("my_tools", k)
		if not (v is Array and v.size() == 2 and v[0] is Array and v[1] is Array):
			continue
		var t: Array = []
		for id: Variant in v[0]:
			if id is String and not id in t and known.call(k, id) and t.size() < MOST:
				t.append(id)
		if not t.is_empty():
			_modes[k] = {"tools": t, "favorites": t.filter(func(id: String) -> bool: return id in v[1]), "times": {}}
