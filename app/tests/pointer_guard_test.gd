# SPDX-License-Identifier: LGPL-2.1-or-later
## Calls the function that decides if a panel or the tool gets the pointer. No scene, no headset.
## Run: godot --headless --path app -s res://tests/pointer_guard_test.gd
extends SceneTree

const Guard := preload("res://vr/pointer_guard.gd")
const DT := 0.014
var _bad := 0

func check(ok: bool, what: String) -> void:
	if not ok:
		_bad += 1
		print("FAIL ", what)

## Calls it for this time. Gives the last answer.
func go(g: Guard, time: float, hit: bool, carried: bool, held: bool) -> bool:
	var out := false
	for i in ceili(time / DT):
		out = g.panel_gets(hit, carried, false, held, DT)
	return out

func _init() -> void:
	var g := Guard.new()
	check(not go(g, 0.1, true, true, false), "a short crossing of the hand panel")
	check(go(g, 0.1, true, true, false), "the pointer stays on the hand panel")
	go(g, 0.5, false, false, false)
	check(g.panel_gets(true, true, true, true, DT) and not g.tool_has, "a quick pull on a button")
	go(g, 0.5, false, false, false)
	check(not g.panel_gets(false, false, true, true, DT) and g.tool_has, "the tool starts")
	check(not go(g, 3.0, true, true, true), "the tool keeps the hand on the hand panel")
	check(not go(g, 3.0, true, false, true), "and on each other panel")
	check(not g.panel_gets(true, true, false, false, DT), "the tool gets the release")
	check(not go(g, 0.2, true, true, false), "a pause between two strokes")
	check(not g.panel_gets(true, true, true, true, DT) and g.tool_has, "the next stroke")
	g.panel_gets(true, true, false, false, DT)
	check(go(g, 0.5, true, true, false), "after the last stroke, the panel gets the pointer")
	g = Guard.new()
	g.panel_gets(false, false, true, true, DT)
	g.panel_gets(false, false, false, false, DT)
	check(g.panel_gets(true, false, false, false, DT), "the number pad gets the pointer immediately")
	print("pointer_guard_test: %d failures" % _bad)
	quit(1 if _bad else 0)
