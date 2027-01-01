# SPDX-License-Identifier: LGPL-2.1-or-later
# Variants of a part: the name for the next one, and the variables of a saved part beside those of the open part.
extends RefCounted

const U := preload("util.gd")
const MOST := 3 << 20   # A larger file, for example with a sculpture, needs too much time to read.

var _read := {}   # Path -> [time of the file, list of variables]

## "box" gives "box_2", and "box_2" gives "box_3". used: a function that tells if a name is in use.
static func next_name(name_: String, used: Callable) -> String:
	var at := name_.rfind("_")
	var end := name_.substr(at + 1)
	var number := at > 0 and end.is_valid_int() and end.length() < 7 and not end.begins_with("0")
	var base := name_.left(at) if number else name_
	var i := int(end) + 1 if number else 2
	while used.call("%s_%d" % [base, i]):
		i += 1
	return "%s_%d" % [base, i]

## The variables of a saved part: a list of [name, expression]. null: the app cannot show them.
func variables(path: String) -> Variant:
	var t := FileAccess.get_modified_time(path)
	if _read.has(path) and _read[path][0] == t:
		return _read[path][1]
	var f := FileAccess.open(path, FileAccess.READ)
	var out: Variant = null
	if f != null and f.get_length() <= MOST:
		var json := JSON.new()
		if json.parse(f.get_as_text()) == OK and json.data is Dictionary and json.data.get("vars") is Array:
			out = json.data["vars"].filter(func(v: Variant) -> bool: return v is Array and v.size() > 1)
	_read[path] = [t, out]
	return out

## The rows for the table of a file. open_: the variables of the open part, from the state.
func rows(path: String, open_: Array) -> Array:
	var l: Variant = variables(path)
	if l == null or l.is_empty():
		return []
	var here := {}
	for v: Dictionary in open_:
		here[v["name"]] = str(v["expr"])
	var out: Array = [[{"text": "Variables", "w": 0.34, "col": U.C_DIM}, {"text": "In this file", "w": 0.33, "col": U.C_DIM}, {"text": "In the open part", "w": 0.33, "col": U.C_DIM}]]
	for v: Array in l:
		var now: String = here.get(str(v[0]), "")
		out.append([{"text": str(v[0]), "w": 0.34}, {"text": str(v[1]), "w": 0.33}, {"text": now, "w": 0.33, "col": U.C_TEXT if now == str(v[1]) else U.C_ACCENT}])
	return out
