# SPDX-License-Identifier: LGPL-2.1-or-later
# The features that have an error: the reason on the hand panel, a message for a new error, and the way to the table of the feature.
extends RefCounted

const Advice := preload("advice.gd")

var ui: Node3D
var _known := {}      # The features that had an error before
var _seen: Variant = null

## The features with an error, in the sequence of the history. The first one is usually the cause of the others.
func wrong() -> Array:
	return ui.state.get("features", []).filter(func(f: Dictionary) -> bool: return str(f.get("error", "")) != "" and not f.get("suppressed", false))

static func reason(f: Dictionary) -> String:
	return "%s: %s" % [f.get("name", ""), Advice.of(str(f["error"]))]

## The text of the button on the hand panel. It opens the table of the first feature with an error.
static func button(l: Array) -> String:
	var n: String = l[0].get("name", "")
	return "Open %s to correct the error" % n if l.size() == 1 else "%d features have an error. Open %s first" % [l.size(), n]

func open() -> void:
	var l := wrong()
	if not l.is_empty():
		ui._shown = int(l[0]["id"])
		ui._show_table("feature")

## Gives the message for a feature that gets an error now, or "". stop: the user changes a value, and the error can go away again.
func update(stop: bool) -> String:
	if stop or is_same(ui.state, _seen):
		return ""
	_seen = ui.state
	var now := {}
	var out := ""
	for f: Dictionary in wrong():
		now[int(f["id"])] = true
		if out == "" and not _known.has(int(f["id"])):
			out = reason(f)
	_known = now
	return out
