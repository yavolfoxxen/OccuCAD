# SPDX-License-Identifier: LGPL-2.1-or-later
## Calls the functions of "Screw post" directly, with the core. It does not simulate the headset, the hands or the controllers.
## Run: godot --headless --path app -s res://tests/post_tool_test.gd
extends SceneTree

const Shell := preload("part_shell.gd")
const FeatureTable := preload("res://vr/feature_table.gd")
const PostTool := preload("res://vr/post_tool.gd")
const LidTool := preload("res://vr/lid_tool.gd")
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

func last() -> Dictionary:
	return ui.state["features"][-1]

func volume(body: int) -> float:
	return float(ui.cad.exec({"cmd": "measure", "body": body}).get("volume", 0.0))

func post(d: float, high: float) -> float:
	return PI * (d * d - 2.5 * 2.5) / 4.0 * high

func at(x: float, y: float) -> Dictionary:
	return part.pick._find(Vector3(x, y, 500), Vector3(0, 0, -1))

func run() -> void:
	ui = Shell.new()
	ui.start(root)
	ui.view.scale = 0.01   # The grid step is 1 mm.
	part = ui.part
	check(not part.can("screw_post"), "without a solid and a sketch, the tool is not available")
	var b := int(ui.exec({"cmd": "feature.add", "type": "box", "x": "60", "y": "40", "z": "5", "op": "new"})["feature"])
	await ui.ready_()
	check(part.can("screw_post"), "the tool is available")
	part.action("screw_post")
	check(part.want() == "points" and "one post" in part.prompt() and not "hole" in part.prompt(), "the text: " + part.prompt())
	at(24, 13)
	part.places.turn(1, 0)
	check("a post at each corner" in part.prompt(), "the corners: " + part.prompt())
	var h := at(24, 13)
	check(h["all"].size() == 4 and "4 posts" in h["text"], "four posts: %s" % h)
	part._take(h)
	check(part.want() == "height" and ui.pad.has("done"), "the next step is the height: %s" % part.want())
	ui.answer("8")
	await ui.ready_()
	check(last()["type"] == "screw_post" and last()["error"] == "" and last()["screw"] == "M3", "the posts are complete: %s %s" % [last(), ui.errors])
	var d := float(last()["usual"]["post"])
	check(absf(volume(b) - 12000.0 - 4.0 * post(d, 8.0)) < 0.5, "four posts with holes: %f" % volume(b))
	# One dimension moves all posts.
	var s := int(last()["sketch"])
	var sizes: Array = (ui.state["sketches"][str(s)]["constraints"] as Array).filter(func(c: Dictionary) -> bool: return c["type"] == "radius")
	check(sizes.size() == 1, "one dimension: %s" % [sizes])
	# The table
	check(PostTool.rows(last())[0][1]["text"] == "M3", "the screw")
	ui.exec({"cmd": "feature.edit", "feature": last()["id"]}.merged(LidTool.next(last(), "lid_fit", [])))
	check(last()["post_fit"] == "insert" and "nut_angle" not in FeatureTable._more_sizes(last()), "the next hole is for an insert")
	ui.exec({"cmd": "feature.edit", "feature": last()["id"]}.merged(LidTool.next(last(), "lid_fit", [])))
	check(last()["post_fit"] == "nut" and "nut_angle" in FeatureTable._more_sizes(last()), "the next hole is for a nut")
	ui.exec({"cmd": "feature.edit", "feature": last()["id"]}.merged(LidTool.next(last(), "lid_fit", [])))
	check(not last().has("post_fit"), "the first hole again")
	for k: String in FeatureTable._more_sizes(last()) + FeatureTable._feature_sizes(last()):
		check(FeatureTable._size_name(last(), k) != "", "each size has a name")
	# One Undo for each step: three changes, and the sketch with the posts
	for i in 4:
		ui.exec({"cmd": "undo"})
	await ui.ready_()
	check(ui.state["features"].size() == 1, "the posts and the sketch are one step: %s" % ui.state["features"].size())
	# A sketch with points, and a height that the user said
	ui.exec({"cmd": "sketch.begin", "plane": "XY"})
	ui.exec({"cmd": "sketch.add", "kind": "point", "points": [[0, 50]]})
	s = int(ui.state["active_sketch"])
	ui.exec({"cmd": "sketch.close"})
	part.action("screw_post")
	part._take({"kind": "sketch", "id": s})
	check(part.want() == "height", "the height: %s" % part.want())
	ui.answer("12")
	await ui.ready_()
	check(last()["type"] == "screw_post" and last()["error"] == "" and last()["height"] == "12", "one post: %s" % last())
	print("post_tool_test: %d checks, %d failures" % [count, fails])
	quit(1 if fails else 0)
