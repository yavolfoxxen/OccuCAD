# SPDX-License-Identifier: LGPL-2.1-or-later
## Calls the functions of "Clone" and "Add a gear" directly, with the core. It does not simulate the headset, the hands or the controllers.
## Run: godot --headless --path app -s res://tests/gear_tool_test.gd
extends SceneTree

const GearTool := preload("res://vr/gear_tool.gd")
const FeatureTable := preload("res://vr/feature_table.gd")
const PullHandle := preload("res://vr/pull_handle.gd")
const Joints := preload("res://vr/joint_editor.gd")
const Shell := preload("part_shell.gd")

var ui: Shell
var count := 0
var fails := 0


func _initialize() -> void:
	create_timer(60.0).timeout.connect(func() -> void:
		print("FAIL: the test did not complete in 60 seconds")
		quit(1))
	run.call_deferred()


func check(ok: bool, what: String) -> void:
	count += 1
	if not ok:
		fails += 1
		print("FAIL: " + what)


func last() -> Dictionary:
	return ui.state["features"][-1]


func add(c: Dictionary) -> Dictionary:
	check(ui.exec(c).get("ok", false), "the core makes the gear: %s" % c)
	await ui.ready_()
	check(last()["error"] == "", "the gear has no error: %s" % last())
	return last()


func run() -> void:
	if not ClassDB.can_instantiate("VrCad"):
		print("FAIL: the core library is not loaded")
		quit(1)
		return
	ui = Shell.new()
	ui.start(root)
	var a := int((await add({"cmd": "feature.add", "type": "gear", "op": "new", "module": "2", "teeth": "20", "height": "6", "bore": "5"}))["id"])
	check(GearTool.buttons(last()).map(func(b: Dictionary) -> String: return b["id"]) == ["clone_gear", "second_gear", "second_gear:rack", "second_gear:worm"], "a gear has the two buttons")
	var b := await add(GearTool.clone(ui.state["features"], a))
	check(int(b["mate"]) == a and b["teeth"] == "20" and b["bore"] == "5" and b["around"] == "0" and absf(float(b["distance"]) - 40.0) < 1e-9, "the clone is beside the gear: %s" % b)
	check(FeatureTable._feature_sizes(b) == ["teeth", "bore", "around"] or FeatureTable._feature_sizes(b).has("around"), "the table has the angle: %s" % [FeatureTable._feature_sizes(b)])
	check(FeatureTable._more_sizes(b) == ["height", "backlash", "bore"] and FeatureTable._unit("around", "gear") == "\u00b0", "the table has the other sizes")
	var c := await add(GearTool.second(ui.state["features"], a, "12"))
	check(c["around"] == "90" and absf(float(c["distance"]) - 32.0) < 1e-9, "the third gear is on a different side: %s" % c)
	ui.exec({"cmd": "feature.edit", "feature": int(b["id"]), "around": "30"})
	await ui.ready_()
	var d := await add(GearTool.clone(ui.state["features"], int(b["id"])))
	check(int(d["mate"]) == int(b["id"]) and d["around"] == "30", "the clone of a clone continues the line: %s" % d)
	check((await add(GearTool.clone(ui.state["features"], int(b["id"]))))["around"] == "120", "the next clone is at the side: %s" % last())
	# Slanted teeth. The second gear has the opposite slant.
	check(not GearTool.has_option(ui.state["features"][0], "herringbone") and FeatureTable._more_sizes(ui.state["features"][0]).has("helix"), "straight teeth have no herringbone")
	ui.exec({"cmd": "feature.edit", "feature": a, "helix": "25"})
	ui.exec({"cmd": "feature.edit", "feature": a, "herringbone": true})
	await ui.ready_()
	check(ui.state["features"].all(func(f: Dictionary) -> bool: return f["error"] == ""), "all gears follow the slant")
	check(GearTool.has_option(ui.state["features"][0], "herringbone") and not GearTool.has_option(ui.state["features"][1], "herringbone"), "only the first gear has the option")
	check(float(ui.state["features"][1]["usual"]["helix"]) == -25.0 and FeatureTable._unit("helix", "gear") == "\u00b0", "the slant of the second gear")
	var bar := await add(GearTool.rack(ui.state["features"], a, "9"))
	check(bar["rack"] and bar["around"] == "-90" and absf(float(bar["length"]) - 9.0 * 2.0 * PI / cos(deg_to_rad(25.0))) < 1e-6, "the rack is at a free side of the gear: %s" % bar)
	check(GearTool.buttons(bar).is_empty() and not GearTool.has_option(bar, "internal") and FeatureTable._size_name(bar, "rim") == "Height of the bar", "the table of a rack")
	# A bevel gear. Its second gear needs no number of teeth.
	var e := await add({"cmd": "feature.add", "type": "gear", "op": "new", "module": "2", "teeth": "20", "height": "6", "bore": "5", "at": [200, 0, 0]})
	check(FeatureTable._more_sizes(e).has("bevel") and not FeatureTable._more_sizes(b).has("bevel"), "a first gear can become a bevel gear")
	ui.exec({"cmd": "feature.edit", "feature": int(e["id"]), "bevel": "15"})
	await ui.ready_()
	check(GearTool.buttons(last()).map(func(x: Dictionary) -> String: return x["id"]) == ["bevel_gear"] and FeatureTable._size_name(last(), "height") == "Length of the teeth" and not GearTool.has_option(last(), "internal"), "the table of a bevel gear")
	var g := await add(GearTool.bevel(ui.state["features"], int(e["id"])))
	check(int(g["usual"]["teeth"]) == 15 and g["bore"] == "5" and GearTool.is_bevel(g) and not FeatureTable._more_sizes(g).has("bevel"), "the second bevel gear: %s" % g)
	check((await add(GearTool.bevel(ui.state["features"], int(g["id"]))))["around"] == "180", "a third bevel gear is opposite to the first one")
	# A worm. The straight gear gets a slant.
	var k := await add({"cmd": "feature.add", "type": "gear", "op": "new", "module": "2", "teeth": "24", "height": "8", "at": [0, 300, 0]})
	for x: Dictionary in GearTool.worm(ui.state["features"], int(k["id"]), "1"):
		await add(x)
	check(last()["worm"] and absf(float(last()["pitch_diameter"]) - 20.0) < 1e-2 and GearTool.buttons(last()).is_empty() and FeatureTable._size_name(last(), "teeth") == "Number of starts", "the worm: %s" % last())
	# "Turn them" makes the joints. The table of the joints tells the movement.
	check(ui.exec({"cmd": "joint.teeth", "feature": int(bar["id"])}).get("ok", false), "the joints of a rack")
	var all: Array = ui.state["joints"]
	var line: Dictionary = all.filter(func(j: Dictionary) -> bool: return j["kind"] == "slide")[0]
	var wheel: Dictionary = all.filter(func(j: Dictionary) -> bool: return j["kind"] == "hinge")[0]
	check(Joints.link_text(line, wheel, "Gear 1").begins_with("Turns Gear 1 ") and Joints.link_text({"kind": "hinge", "ratio": 0.5}, line, "Rack").begins_with("Moves Rack 180") and Joints.question(wheel, line)[2] == 1.0 / 360.0, "the text of the movement: %s" % Joints.link_text(line, wheel, "Gear 1"))
	# The arrow goes around the first gear.
	var h := PullHandle.new()
	h._axis = Vector3.BACK
	h._center = Vector3(10, 0, 6)
	h._at = Vector3(50, 0, 6)
	h.value = 170.0
	h._start = 170.0
	check(h._tip().is_equal_approx(Vector3(50, 0, 6)) and h._way().is_equal_approx(Vector3.UP), "the arrow starts at the gear")
	check(absf(h._read(Vector3(10, 40, 100), Vector3.FORWARD) - 260.0) < 1e-3, "the angle continues after a half turn: %s" % h._read(Vector3(10, 40, 100), Vector3.FORWARD))
	h.value = 260.0
	check(h._tip().is_equal_approx(Vector3(10, 40, 6)), "the arrow moves on the circle: %s" % h._tip())
	check(h._along(Vector3.RIGHT) and not h._along(Vector3.FORWARD), "the pointer must not be in the plane of the circle")
	print("gear_tool_test: %d checks, %d failures" % [count, fails])
	quit(1 if fails > 0 else 0)
