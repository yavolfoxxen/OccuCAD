# SPDX-License-Identifier: LGPL-2.1-or-later
## Tests the sizes that the user says while a tool for solids is in progress. It calls the functions directly, with the core.
## It uses no speech, and it does not simulate the headset, the hands or the controllers.
## Run: godot --headless --path app -s res://tests/solid_sizes_test.gd
extends SceneTree

const PartShell := preload("res://tests/part_shell.gd")
const PartEditor := preload("res://vr/part_editor.gd")
const SolidSizes := preload("res://vr/solid_sizes.gd")
const U := preload("res://vr/util.gd")

var s: PartShell
var base := 0          # The solid: 40 x 30 x 10
var count := 0
var fails := 0


func _initialize() -> void:
	create_timer(100.0).timeout.connect(func() -> void:
		print("FAIL: the test did not complete in 100 seconds")
		quit(1))
	run.call_deferred()


func run() -> void:
	s = PartShell.new()
	s.start(root)
	await s.ready_()
	t_words()
	t_pad()
	await s.ready_()
	t_areas()
	await s.ready_()
	await t_hole()
	await t_edges()
	t_solids()
	await t_finished()
	t_refuse()
	check(s.errors.is_empty(), "no errors: %s" % [s.errors])
	print("solid_sizes_test: %d checks, %d failures" % [count, fails])
	quit(1 if fails > 0 else 0)


func check(ok: bool, what: String) -> void:
	count += 1
	if not ok:
		fails += 1
		print("FAIL: ", what)


## A size is an expression, or [name, expression].
func use(l: Array) -> bool:
	s.pad = {}   # The voice module closes the pad.
	return s.part.use_sizes(l.map(func(k: Variant) -> Dictionary: return {"name": k[0], "expr": k[1]} if k is Array else {"name": "", "expr": k}))


func last() -> Dictionary:
	return s.state["features"][-1]


func sketch(a: Array, b: Array) -> int:
	var id := int(s.exec({"cmd": "sketch.begin", "plane": "XY"})["sketch"])
	s.exec({"cmd": "sketch.add", "kind": "rect", "points": [a, b]})
	s.exec({"cmd": "sketch.close"})
	return id


func face(z: float) -> int:
	for n in range(1, 30):
		var r: Dictionary = s.cad.exec({"cmd": "face_info", "body": base, "face": n})
		if r.get("ok", false) and r.get("kind") == "plane" and absf(float(r["normal"][2])) > 0.9 and absf(float(r["origin"][2]) - z) < 1e-4:
			return n
	return 0


func spot(n: int, x: float, y: float) -> Dictionary:
	return {"kind": "spot", "body": base, "n": n, "at": [x, y], "origin": [0, 0, 10], "normal": [0, 0, 1], "xdir": [1, 0, 0]}


## Each number of a tool has a word, or the tool has its own question.
func t_words() -> void:
	for tool: String in PartEditor.STEPS:
		for w: String in PartEditor.STEPS[tool]:
			if PartEditor.ASK.has(w) or w == "pull":
				check(SolidSizes.WORDS.has(w) or w == "factor", "%s: the step %s has a word" % [tool, w])


func t_pad() -> void:
	check(s.part.size_names().is_empty() and s.part.size_hint() == "", "without a tool, there is no size")
	var id := sketch([0, 0], [40, 30])
	s.part.action("pad")
	check(s.part.size_names() == ["length", "angle"], "a pad has a length and an angle: %s" % [s.part.size_names()])
	s.part._take({"kind": "sketch", "id": id})
	check(s.part.want() == "pull", "the pull is in progress")
	check(use([["angle", "5"]]) and s.part.want() == "pull" and s.part.data.get("taper") == "5", "an angle does not stop the pull")
	s.part.length = -7.0
	check(use(["10 mm"]) and s.part.tool == "select", "the length completes the pad")
	check([last()["type"], last()["length"], last()["taper"], last()["reversed"]] == ["pad", "10 mm", "5", true], "the pad keeps the direction of the pull: %s" % last())
	s.exec({"cmd": "feature.edit", "feature": last()["id"], "taper": "0", "reversed": false})
	base = int(last()["id"])


## The user says the sizes, and then selects one of two shapes.
func t_areas() -> void:
	var id := int(s.exec({"cmd": "sketch.begin", "plane": "XY"})["sketch"])
	for x: int in [200, 230]:
		s.exec({"cmd": "sketch.add", "kind": "rect", "points": [[x, 0], [x + 20, 20]]})
	s.exec({"cmd": "sketch.add", "kind": "line", "points": [[200, 50], [220, 50]]})
	s.exec({"cmd": "sketch.close"})
	s.part.action("pad")
	check(use([["length", "8"], ["angle", "4"]]), "the sizes before the sketch")
	s.part._take({"kind": "sketch", "id": id})
	check(s.part.tool == "areas", "a sketch with an open line asks for the shapes: %s" % s.part.tool)
	s.part.picks.append(s.part.area_pick._area(id, 0))
	s.part.next()
	check([last()["type"], last().get("length"), last().get("taper")] == ["pad", "8", "4"], "the pad has the sizes: %s" % last())
	s.exec({"cmd": "undo"})
	# Only open ends: the app offers a wall.
	s.exec({"cmd": "undo"})
	s.part.cancel()


func t_hole() -> void:
	base = s.part.bodies.keys()[0]
	var top := face(10)
	check(top != 0, "the top of the solid")
	s.part.action("hole")
	check(s.part.size_names() == ["diameter", "depth"] and not s.part.size_pad(), "a hole has a diameter and a depth")
	check(use([["diameter", "5"], ["depth", "6"]]) and s.part.want() == "points" and s.said.contains("diameter 5"), "the sizes before the position: " + s.said)
	s.part._take(spot(top, 5, 5))
	check(s.part.tool == "select" and [last()["type"], last()["diameter"], last()["length"]] == ["hole", "5", "6"], "the position completes the hole: %s" % last())
	await s.ready_()
	s.part.action("hole")
	check(s.part.saying.said.is_empty(), "the next hole does not use the last sizes")
	s.part._take(spot(face(10), 20, 5))
	check(s.part.size_pad() and s.pad["title"] == "Diameter of the hole", "the pad asks for the diameter")
	check(use([["depth", "4"]]) and s.pad.get("title") == "Diameter of the hole", "with the depth, it asks again for the diameter: %s" % [s.pad])
	check(use([["radius", "3"]]) and [last()["diameter"], last()["length"]] == ["6", "4"], "a radius: %s" % last())
	await s.ready_()
	s.part.action("hole")
	s.part._take(spot(face(10), 30, 5))
	s.answer("4")
	check(s.part.want() == "pull" and s.part.side == 2 and use(["7"]) and last()["length"] == "7" and not last().get("through", false), "during the pull: %s" % last())
	await s.ready_()
	# The table of the screws is open. A spoken depth must not open the number pad behind it.
	s.part.action("hole")
	s.part._take(spot(face(10), 35, 25))
	s.table["visible"] = true
	s._table_kind = "screws"
	check(use([["depth", "3"]]) and s.pad.is_empty() and s.table["visible"] and s.part.saying.said.get("pull") == "3", "the table stays open, and the depth waits")
	check(use([["diameter", "4"]]) and not s.table["visible"] and last()["diameter"] == "4" and last()["length"] == "3", "a diameter closes the table: %s" % last())
	await s.ready_()
	s.part.action("screw_post")
	s.part._take(spot(face(10), 30, 20))
	check(s.part.size_names() == ["height"] and use([["height", "8"]]) and last()["type"] == "screw_post" and last()["height"] == "8", "a screw post: %s" % last())
	await s.ready_()


func t_edges() -> void:
	for k: Array in [["fillet", ["2"], {"radius": "2"}], ["fillet", ["1", "2"], {"radius": "1", "radius2": "2"}], ["chamfer", ["1", "2"], {"radius": "1", "radius2": "2"}], ["chamfer", ["1", ["angle", "30"]], {"radius": "1", "angle": "30"}]]:
		s.part.action(k[0])
		s.part.picks.append({"kind": "edge", "body": base, "n": 1, "p": Vector3.ZERO})
		s.part.next()
		check(s.part.size_pad(), "%s: the pad is open" % k[0])
		check(use(k[1]) and s.part.tool == "select", "%s with %s" % [k[0], k[1]])
		for f: String in k[2]:
			check(last().get(f) == k[2][f], "%s: %s of %s" % [k[0], f, last()])
		s.exec({"cmd": "undo"})
		await s.ready_()
	s.part.action("shell")
	check(use([["thickness", "2"]]), "the thickness before the faces")
	s.part.picks.append({"kind": "face", "body": base, "n": face(0), "p": Vector3.ZERO})
	s.part.next()
	check(last()["type"] == "shell" and last()["thickness"] == "2", "a shell: %s" % last())
	s.exec({"cmd": "undo"})
	await s.ready_()


func t_solids() -> void:
	var at := {"kind": "place", "p": Vector3(100, 0, 0), "body": 0, "top": false}
	s.part.action("box")
	s.part._take(at)
	check(use([["height", "20"], ["width", "60"]]) and s.pad.get("title") == "Size Y", "the app asks for the missing size: %s" % [s.pad])
	s.answer("15")
	check([last()["x"], last()["y"], last()["z"]] == ["60", "15", "20"], "a box: %s" % last())
	U.inches = true
	s.part.action("gear")
	s.part._take(at)
	check(use(["0.1", ["teeth", "16"], "0.5"]) and [last()["module"], last()["teeth"], last()["height"]] == ["0.1 in", "16", "0.5 in"], "the number of teeth is not a length: %s" % last())
	U.inches = false
	s.part.action("bolt")
	s.part._take(at)
	check(use(["6", "20", ["gap", "0.2"]]), "a bolt")
	var bolt: Dictionary = s.state["features"][-2]   # The nut is the last one.
	check([bolt["type"], bolt["diameter"], bolt["length"], bolt["clearance"]] == ["bolt", "6", "20", "(0.2) / 2"], "the sizes of the bolt: %s" % bolt)


func t_refuse() -> void:
	check(not use(["5"]), "no tool: " + s.said)
	s.part.action("sphere")
	s.part._take({"kind": "place", "p": Vector3(0, 100, 0), "body": 0, "top": false})
	check(not use(["5", "6"]) and s.part.tool == "sphere", "too many sizes: " + s.said)
	check(not use([["angle", "6"]]) and not use([["radius", "1/0"]]), "no angle, and no incorrect value: " + s.said)
	use([["radius", "5"]])
	check(last()["type"] == "sphere", "the tool operates after that")
	s.part.action("hole")
	use([["depth", "5"]])
	s.part.cancel()
	check(s.part.saying.said.is_empty(), "B removes the spoken sizes")


## The user selects a finished feature, or opens its table, and says its new sizes.
func t_finished() -> void:
	s.exec({"cmd": "var.set", "name": "w", "expr": "5"})
	s.part.action("hole")
	use([["diameter", "5"]])
	s.part._take(spot(face(10), 20, 15))
	s.part.side = 2
	s.part._pull_done("")
	var hole := int(last()["id"])
	check(last().get("through", false), "a hole through all: %s" % last())
	await s.ready_()
	check(s.part.size_names() == ["diameter", "depth"], "the last feature has spoken sizes")
	s.part.action("hole")
	s.part.cancel()
	s.exec({"cmd": "undo"})
	check(s.part.size_names().is_empty(), "nothing is selected")
	s.exec({"cmd": "redo"})
	s.table["visible"] = true   # The table of the feature
	s.part.marked = hole
	check(s.part.size_names() == ["diameter", "depth"], "the sizes of the hole: %s" % [s.part.size_names()])
	check(use([["diameter", "6"], ["depth", "4"]]) and [s._feature(hole)["diameter"], s._feature(hole)["length"], s._feature(hole).get("through", false)] == ["6", "4", false], "new sizes: %s" % s._feature(hole))
	s.exec({"cmd": "undo"})
	check(s._feature(hole)["diameter"] == "5" and s._feature(hole).get("through", false), "one Undo puts the two sizes back")
	s.exec({"cmd": "feature.edit", "feature": hole, "diameter": "w"})
	check(use([["diameter", "6"]]) and s.said.contains("Before, it was \"w\""), "the app tells that the variable is gone: " + s.said)
	check(not use(["6"]) and s.said.contains("name"), "a number alone is not clear: " + s.said)
	check(not use([["radius", "1/0"]]) and not use([["teeth", "4"]]), "incorrect sizes: " + s.said)
	s.part.marked = 0
	s.table["visible"] = false
	await s.ready_()
	# A selected face of the pad: a number alone is for its arrow.
	s.part.sel.assign([{"kind": "face", "body": s.part.bodies.keys()[0], "n": face(0), "p": Vector3(5, 5, 0)}])
	var pad := s.part.selected_feature()
	check(s._feature(pad).get("type") == "pad" and s.part.size_names() == ["length", "angle"], "the pad: %s" % [s.part.size_names()])
	check(use([["length", "12"]]) and s._feature(pad)["length"] == "12", "the length of the pad: %s" % s._feature(pad))
	s.part.sel.clear()
	s.exec({"cmd": "undo"})
	# The app understood an incorrect number. The user says it again, without a selection.
	s.part.action("hole")
	use([["diameter", "5"], ["depth", "3"]])
	s.part._take(spot(face(10), 30, 20))
	check(last()["type"] == "hole" and s.part.size_names() == ["diameter", "depth"] and s.part.size_hint().begins_with("To correct"), "the last feature can change: %s %s" % [last(), s.part.size_hint()])
	check(use([["diameter", "6"]]) and last()["diameter"] == "6" and last()["length"] == "3", "the corrected hole: %s" % last())
	s.exec({"cmd": "undo"})
	s.exec({"cmd": "undo"})
	check(s.part.size_names().is_empty(), "the hole is gone")
	# Each word must belong to a size of the core.
	for k: String in SolidSizes.FIELDS:
		check(preload("res://vr/feature_table.gd").SIZES.has(k), "the table has the size %s" % k)
