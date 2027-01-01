# SPDX-License-Identifier: LGPL-2.1-or-later
## Calls the functions of "Hole" for holes at each corner and on a circle directly, with the core. No hands, no headset.
## Run: godot --headless --path app -s res://tests/hole_places_test.gd
extends SceneTree

const Shell := preload("part_shell.gd")
var ui: Shell
var part: Object
var count := 0
var fails := 0

func _initialize() -> void:
	create_timer(100.0).timeout.connect(func() -> void:
		print("FAIL: the test did not complete in 100 seconds")
		quit(1))
	run.call_deferred()

func check(ok: bool, what: String) -> void:
	count += 1
	if not ok:
		fails += 1
		print("FAIL: " + what)

func begin(c: Dictionary) -> int:
	if ui != null:
		ui.queue_free()
	ui = Shell.new()
	ui.start(root)
	ui.view.scale = 0.01   # The grid step is 1 mm.
	part = ui.part
	var id := int(ui.exec({"cmd": "feature.add", "op": "new"}.merged(c))["feature"])
	await ui.ready_()
	return id

## The element at this position of the top
func at(x: float, y: float) -> Dictionary:
	var h: Variant = part.pick._find(Vector3(x, y, 500), Vector3(0, 0, -1))
	return h if h != null else {}

func volume(body: int) -> float:
	return float(ui.cad.exec({"cmd": "measure", "body": body}).get("volume", 0.0))

## Accepts the positions, a diameter of 4 mm and "Through all".
func make(h: Dictionary) -> void:
	part._take(h)
	check(part.want() == "diameter" and ui.pad.has("done"), "the next step is the diameter: %s" % part.want())
	ui.answer("4")
	check(part.want() == "pull", "the last step is the length: %s" % part.want())
	part.side = part.THROUGH
	part._pull_done("10")
	await ui.ready_()
	check(ui.errors.is_empty() and str(ui.state["features"][-1].get("error", "")) == "", "no error: %s %s" % [ui.errors, ui.state["features"][-1]])

## The sizes in the sketch of the last hole
func sizes() -> Array:
	var id := int(ui.state["features"][-1]["sketch"])
	return (ui.state["sketches"][str(id)]["constraints"] as Array).filter(func(c: Dictionary) -> bool: return c["type"] in ["radius", "diameter"])

func holes(body: int, all: float, n: int, high: float) -> void:
	check(absf(volume(body) - (all - n * PI * 4.0 * high)) < 0.01, "%d holes: volume %f of %f" % [n, volume(body), all])

func run() -> void:
	var b := await begin({"type": "box", "x": "60", "y": "40", "z": "5"})
	part.action("hole")
	check(part.want() == "points" and "one hole" in part.prompt(), "the text tells the type: " + part.prompt())
	var h := at(24, 13)
	check(not h.has("all") and h["at"] == [24.0, 13.0], "one hole: %s" % h)
	part.places.turn(1, 0)
	check(part.places.mode == "corners" and "each corner" in part.prompt(), "corners: " + part.prompt())
	h = at(24, 13)
	check(h["all"].size() == 4 and is_equal_approx(h["plan"]["distance"], 6.0) and h["at"] == [24.0, 14.0], "the same distance at all corners: %s" % h)
	check(at(-26, -13)["at"] == [-26.0, -16.0], "the nearest corner")
	check(is_equal_approx(at(0, 0)["plan"]["distance"], 20.0), "the largest distance")
	await make(h)
	check(part.tool == "select" and part.places.mode == "one", "the tool is complete")
	holes(b, 12000.0, 4, 5.0)
	check(sizes().size() == 1, "one dimension: %s" % [sizes()])
	# One number changes all positions.
	var s := int(ui.state["features"][-1]["sketch"])
	ui.exec({"cmd": "sketch.open", "sketch": s})
	check(int(ui.state["sketches"][str(s)].get("dof", -1)) == 0, "the sketch is fully constrained: %s" % ui.state["sketches"][str(s)].get("dof"))
	ui.exec({"cmd": "sketch.set_value", "constraint": sizes()[0]["id"], "expr": "8"})
	var p: Array = part.sketches[s].hole_points()
	check(p.size() == 4 and p.all(func(q: Vector2) -> bool: return q.abs().is_equal_approx(Vector2(22, 12))), "all holes move: %s" % [p])
	ui.exec({"cmd": "sketch.close"})
	# A larger plate: the holes stay near its corners.
	ui.exec({"cmd": "feature.edit", "feature": b, "x": "80"})
	await ui.ready_()
	p = part.sketches[s].hole_points()
	check(p.all(func(q: Vector2) -> bool: return absf(absf(q.x) - 32.0) < 1e-3), "the holes follow the plate: %s" % [p])
	holes(b, 16000.0, 4, 5.0)
	# One Undo for each step
	for i in 3:
		ui.exec({"cmd": "undo"})
	await ui.ready_()
	check(ui.state["features"].size() == 1, "the holes and the sketch are one step: %s" % ui.state["features"].size())
	# A circle around the center of the face, and around a hole
	part.action("hole")
	part.places.turn(-1, 0)
	part.places.turn(0, 2)
	check(part.places.mode == "circle" and part.places.number == 6, "six holes")
	h = at(10.2, 0.3)
	check(h["all"].size() == 6 and h["plan"]["radius"] == 10.0 and h["plan"]["angle"] == 0.0, "the circle: %s" % h)
	await make(h)
	holes(b, 12000.0, 6, 5.0)
	check(sizes().size() == 1, "one dimension of the circle: %s" % [sizes()])
	b = await begin({"type": "cylinder", "radius": "30", "height": "5"})
	ui.exec({"cmd": "feature.add", "type": "cylinder", "op": "cut", "radius": "5", "height": "9", "at": [12, 0, 0]})
	await ui.ready_()
	part.action("hole")
	h = at(12, 9)
	check(not h.is_empty() and part.places.modes() == ["one", "circle"], "a round face has no corners: %s" % [part.places.modes()])
	part.places.mode = "corners"
	check(not at(12, 9).has("all") and "no corners" in part.prompt(), "the text tells that there is one hole: " + part.prompt())
	part.places.mode = "one"
	part.places.turn(1, 0)
	h = at(12, 9)
	check((h["p"] - Vector3(12, 9, 5)).length() < 1e-3 and h["plan"]["radius"] == 9.0, "around the hole: %s" % h)
	var v := volume(b)
	await make(h)
	holes(b, v, 4, 5.0)
	print("hole_places_test: %d checks, %d failures" % [count, fails])
	quit(1 if fails else 0)
