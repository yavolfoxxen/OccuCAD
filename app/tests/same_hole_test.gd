# SPDX-License-Identifier: LGPL-2.1-or-later
## Calls the functions of "Same hole", and of "Lid" after "Shell", directly with the core. No hands, no headset.
## Run: godot --headless --path app -s res://tests/same_hole_test.gd
extends "hole_places_test.gd"

## From near, so that the pointer does not find a center that is far away
func at(x: float, y: float) -> Dictionary:
	var h: Variant = part.pick._find(Vector3(x, y, 50), Vector3(0, 0, -1))
	return h if h != null else {}

func last_hole() -> Dictionary:
	return ui.state["features"][-1]

## The hole for the thread in the solid below
func below() -> void:
	var lid := await begin({"type": "box", "x": "60", "y": "40", "z": "5"})
	var base := int(ui.exec({"cmd": "feature.add", "type": "box", "op": "new", "x": "60", "y": "40", "z": "30", "down": true})["feature"])
	await ui.ready_()
	var full := volume(base)
	check(absf(full - 72000.0) < 0.01, "the second solid: %f" % full)
	part.action("hole")
	at(24, 14)   # The app reads the corners of this face.
	part.places.turn(1, 0)
	part._take(at(24, 14))
	part.use_screw(ui.cad.exec({"cmd": "screw_sizes"})["sizes"].filter(func(s: Dictionary) -> bool: return s["screw"] == "M4")[0], "normal")
	part.side = part.THROUGH
	part._pull_done("10")
	check("thread hole in" in ui.said, "the text tells it: " + ui.said)
	await ui.ready_()
	check(absf(volume(base) - full) < 0.01, "the hole cuts one solid: %f %f" % [volume(base), volume(lid)])
	var f := last_hole()
	check(ui.next_hole.rows(f).size() == 1, "the table has the row")
	var r: Dictionary = ui.next_hole.make(f)
	await ui.ready_()
	var t := last_hole()
	check(r.get("ok", false) and t["sketch"] == f["sketch"] and t["fit"] == "thread" and t["length"] == "17", "the same sketch: %s" % t)
	var cut := (full - volume(base)) / (4.0 * 12.0 * PI)
	check(absf(cut - pow(1.65, 2)) < 0.1, "four blind holes: %f" % cut)
	check(ui.next_hole.rows(f).is_empty() and ui.next_hole.rows(t).is_empty(), "one time only")
	ui.exec({"cmd": "undo"})
	await ui.ready_()
	check(ui.next_hole.rows(f).size() == 1, "one Undo")
	ui.exec({"cmd": "feature.edit", "feature": base, "z": "10"})
	await ui.ready_()
	ui.next_hole.make(f)
	check(last_hole().get("through", false), "a thin solid gets a hole through all: %s" % last_hole())
	check(volume(lid) > 0.0 and ui.errors.is_empty(), "no error: %s" % [ui.errors])

func run() -> void:
	await below()
	var b := await begin({"type": "box", "x": "60", "y": "40", "z": "5"})
	check(not part.can("same_hole") and not "same_hole" in part.suggestions(), "there is no hole")
	# A hole for a screw, with a head
	part.action("hole")
	part._take(at(12, 2))
	var m4: Dictionary = ui.cad.exec({"cmd": "screw_sizes"})["sizes"].filter(func(s: Dictionary) -> bool: return s["screw"] == "M4")[0]
	part.use_screw(m4, "normal")
	part.side = part.THROUGH
	part.head = 2
	part._pull_done("10")
	await ui.ready_()
	var one := 12000.0 - volume(b)
	check(ui.errors.is_empty() and one > 50.0, "the first hole: %s %f" % [ui.errors, one])
	check(part.suggestions()[0] == "same_hole", "the hand panel has the tool first: %s" % [part.suggestions()])
	part.action("same_hole")
	check("M4, through all" in part.prompt(), "the text tells the size: " + part.prompt())
	# Each pull of the trigger makes one hole.
	for x: float in [-12.0, 0.0]:
		part._take(at(x, 2))
		check(part.tool == "same_hole" and part.want() == "points", "the tool stays on")
		await ui.ready_()
	check(absf(12000.0 - volume(b) - 3.0 * one) < 0.01, "three equal holes: %f" % volume(b))
	check(last_hole()["screw"] == "M4" and last_hole()["head"] == "countersink" and last_hole()["through"], "all sizes: %s" % last_hole())
	# One Undo for each hole. The tool also makes a hole at each corner.
	ui.exec({"cmd": "undo"})
	await ui.ready_()
	check(absf(12000.0 - volume(b) - 2.0 * one) < 0.01, "one Undo")
	at(24, -14)   # The app reads the corners of this face.
	part.places.turn(1, 0)
	part._take(at(24, -14))
	await ui.ready_()
	check(part.places.mode == "corners" and absf(12000.0 - volume(b) - 6.0 * one) < 0.01, "a hole at each corner: %f, one is %f" % [volume(b), one])
	check(part.back() and part.tool == "select", "B stops the tool")
	# A different hole, and then the sizes of the first one: the user selects its face.
	part.action("hole")
	part._take(at(5, -12))
	ui.answer("3")
	part.side = 0
	part._pull_done("2")
	await ui.ready_()
	part.action("same_hole")
	check("3" in part.prompt() and not "through" in part.prompt(), "the last hole: " + part.prompt())
	part.cancel()
	var first := int(ui.state["features"].filter(func(f: Dictionary) -> bool: return f["type"] == "hole")[0]["id"])
	var f: Array = part.preview._faces_of(first)[0]
	part.sel.append({"kind": "face", "body": f[0], "n": f[1], "p": Vector3.ZERO})
	part.action("same_hole")
	check("M4" in part.prompt(), "the selected hole: " + part.prompt())
	part.cancel()
	check(ui.errors.is_empty(), "no errors: %s" % [ui.errors])
	# Undo removes the first hole while the tool is on.
	b = await begin({"type": "box", "x": "60", "y": "40", "z": "5"})
	part.action("same_hole")
	part._take(at(12, 2))
	check(part.tool == "select" and "first hole" in ui.said and ui.state["features"].size() == 1, "no hole to copy: " + ui.said)
	# "Lid" after "Shell" finds the face around the opening.
	b = await begin({"type": "box", "x": "60", "y": "40", "z": "20"})
	var top := at(5, 5)
	ui.exec({"cmd": "feature.add", "type": "shell", "body": b, "faces": [top["n"]], "thickness": "2"})
	await ui.ready_()
	check(part.suggestions()[0] == "lid", "the hand panel has Lid first: %s" % [part.suggestions()])
	part.sel.append(part.offers.rim())
	check(is_equal_approx(ui.cad.exec({"cmd": "face_info", "body": b, "face": part.sel[0]["n"]})["origin"][2], 20.0) and part.suggestions()[0] == "lid" and part.suggestions().size() <= 7, "the face around the opening is selected: %s" % [part.suggestions()])
	part.sel.clear()
	part.action("lid")
	await ui.ready_()
	check(part.tool == "select" and last_hole()["type"] == "lid" and str(last_hole().get("error", "")) == "" and ui.state["bodies"].size() == 2, "the lid is complete: %s" % last_hole())
	# With two openings, the user selects.
	b = await begin({"type": "box", "x": "60", "y": "40", "z": "20"})
	top = at(5, 5)
	var under: Dictionary = part.pick._find(Vector3(5, 5, -500), Vector3(0, 0, 1))
	ui.exec({"cmd": "feature.add", "type": "shell", "body": b, "faces": [top["n"], under["n"]], "thickness": "2"})
	await ui.ready_()
	part.action("lid")
	check(part.tool == "lid" and part.want() == "rim", "two openings: the app asks")
	check(ui.errors.is_empty(), "no errors: %s" % [ui.errors])
	print("same_hole_test: %d checks, %d failures" % [count, fails])
	quit(1 if fails else 0)
