# SPDX-License-Identifier: LGPL-2.1-or-later
# Tests of the VR interface without a headset. The tests move simulated hands.
# Run: godot --headless --path app -s res://vr/test/run_tests.gd
# With pictures: xvfb-run godot --path app -s res://vr/test/run_tests.gd -- --shots <folder>
extends SceneTree

const Mock := preload("mock_cad.gd")
const U := preload("../util.gd")
const Wheel := preload("../wheel.gd")
const Actions := preload("../actions.gd")
const DT := 1.0 / 72.0

var ui: Node3D
var cad: Node
var fails := 0
var count := 0
var shots := ""
var cam: Camera3D

func _initialize() -> void:
	run.call_deferred()
	if get_script().resource_path.ends_with("run_tests.gd"):
		create_timer(150.0).timeout.connect(func() -> void:
			print("FAIL: the test did not complete in 150 seconds")
			quit(1))

func check(ok: bool, what: String) -> void:
	count += 1
	if not ok:
		fails += 1
		print("FAIL: ", what)

func frames(n: int = 1) -> void:
	for i in n:
		ui.frame(DT)

## Points the right hand at a place in the world.
func aim(at: Vector3) -> void:
	var o := Vector3(0.18, 1.15, -0.05)
	ui.right.aim = Transform3D(Basis.looking_at(at - o, Vector3.UP), o)
	ui.right.grip.origin = o
	frames()

func aim2(p: Vector2) -> void:
	aim(ui.sketch.view.to_global(Vector3(p.x, p.y, 0)))

func aim3(p: Vector3) -> void:
	aim(ui.model.global_transform * p)

func pull() -> void:
	ui.right.trigger = 1.0
	frames()
	ui.right.trigger = 0.0
	frames()

func click2(p: Vector2) -> void:
	aim2(p)
	pull()

func push(button: String, hand: Variant = null) -> void:
	var h: Variant = ui.right if hand == null else hand
	h.set(button, true)
	frames()
	h.set(button, false)
	frames()

func stick(v: Vector2) -> void:
	ui.right.stick = v
	frames()
	ui.right.stick = Vector2.ZERO
	frames()

func type(t: String) -> void:
	check(ui.keypad.visible, "number pad is open for " + t)
	ui.keypad.enter(t, true)
	ui.keypad.key("ok")
	frames()

func press_item(p: Node3D, id: String) -> void:
	var it: Dictionary = p.find(id)
	check(not it.is_empty(), "panel has " + id)
	if it.is_empty():
		return
	var c: Vector2 = (it["rect"] as Rect2).get_center() - p.size_px * 0.5
	aim(p.global_transform * Vector3(c.x, -c.y, 0) / 1.0 if false else p.to_global(Vector3(c.x, -c.y, 0) / p.PPM))
	pull()

## Opens the wheel, moves the hand in steps and releases B.
func flick(path: Array) -> void:
	ui.right.high = true
	frames()
	var g: Vector3 = ui.right.grip.origin
	var b := U.facing(g, ui.eye())
	for i in path.size():
		var n: int = path[i][1]
		var a: float = TAU * path[i][0] / n
		var far: float = 0.07 if i + 1 < path.size() else 0.04
		for k in 4:
			ui.right.grip.origin = g + (b.x * sin(a) + b.y * cos(a)) * far * (k + 1) / 4.0
			frames()
		g = ui.right.grip.origin
		b = ui.wheel.global_basis
	ui.right.high = false
	frames(2)

func geos() -> Array:
	return cad.get_state()["sketches"][str(ui.active)]["geos"]

func cons(t: String) -> Array:
	return cad.get_state()["sketches"][str(ui.active)]["constraints"].filter(func(k: Dictionary) -> bool: return k["type"] == t)

func last(cmd: String) -> Dictionary:
	for i in range(cad.log_.size() - 1, -1, -1):
		if cad.log_[i]["cmd"] == cmd:
			return cad.log_[i]
	return {}

func shot(name: String) -> void:
	if shots == "":
		return
	cam.global_transform = ui.head
	for i in 4:
		await process_frame
	root.get_texture().get_image().save_png(shots.path_join(name + ".png"))

func make() -> void:
	if ui != null:
		ui.queue_free()
		cad.queue_free()
		await process_frame
	cad = Mock.new()
	root.add_child(cad)
	ui = load("res://vr/vr_root.tscn").instantiate()
	ui.simulated = true
	root.add_child(ui)
	ui.set_process(false)
	ui.head = Transform3D(Basis.looking_at(Vector3(0, -0.28, -0.65)), Vector3(0, 1.5, 0))
	ui.left.grip.origin = Vector3(-0.3, 1.02, -0.42)
	ui.setup(cad)
	ui.view.pos = Vector3(0, 1.1, -0.65)
	ui.view.apply()
	frames(2)

func open_sketch() -> void:
	cad.exec({"cmd": "sketch.begin", "plane": "XY"})
	ui.view.finish()
	frames(2)

func tests() -> Array[String]:
	return ["wheel", "find_tools", "lines", "snap", "shapes", "constraints", "select", "text", "keypad", "optional", "steady", "dimension_side", "many", "feature", "behind", "view", "part", "tables", "voice", "robust"]

func run() -> void:
	var a := OS.get_cmdline_user_args()
	if a.size() == 2 and a[0] == "--shots":
		shots = a[1]
		root.size = Vector2i(1280, 960)
		cam = Camera3D.new()
		cam.fov = 78
		cam.near = 0.03
		root.add_child(cam)
	for t in tests():
		await make()
		if cam != null:
			cam.make_current()
		await call("t_" + t)
	print("%d checks, %d failures" % [count, fails])
	quit(1 if fails > 0 else 0)

func t_wheel() -> void:
	check(Wheel.sector_of(Vector2(0, 1), 8) == 0 and Wheel.sector_of(Vector2(1, 0), 8) == 2 and Wheel.sector_of(Vector2(-1, 0), 8) == 6, "wheel directions")
	for w: Array in [Actions.WHEEL_SKETCH, Actions.WHEEL_PART]:
		_walk(w)
	open_sketch()
	flick([[1, 8], [2, 4]])
	check(ui.sketch.tool == "circle3", "flick to the 3-point circle, got " + ui.sketch.tool)
	flick([[3, 8]])
	check(ui.sketch.tool == "dimension", "flick to dimension")
	push("high")
	check(ui.sketch.tool == "select" and not ui.wheel.visible, "B goes back to select")
	push("high")
	check(ui.wheel.visible and ui.wheel.sticky, "B opens a wheel that stays")
	push("high")
	check(not ui.wheel.visible, "B closes the wheel")
	aim2(Vector2(0, 0))
	ui.right.grip.origin = Vector3(0.05, 1.15, -0.45)
	ui.right.high = true
	frames(20)
	check(ui.wheel.visible, "hold B opens the wheel")
	ui.right.grip.origin += ui.wheel.global_basis.x * -0.04
	frames(2)
	await shot("wheel_sketch")
	ui.right.high = false
	frames(2)
	check(ui.wheel.visible and ui.wheel.title == "Box", "release on a group opens it, title " + ui.wheel.title)
	ui.right.stick = Vector2(0, 1)
	frames(2)
	pull()
	ui.right.stick = Vector2.ZERO
	frames(2)
	check(ui.sketch.tool == "rect", "thumbstick and trigger select an item")
	check(geos().is_empty(), "the trigger of the wheel does not draw")

## Hints, favorites, the last used tools, the list of all tools and the rule for modes.
func t_find_tools() -> void:
	const MyTools := preload("../my_tools.gd")
	const MockMode := preload("mock_mode.gd")
	const Scan := preload("res://cloud/scan_editor.gd")
	for w: Array in [Actions.WHEEL_SKETCH, Actions.WHEEL_PART, Scan.WHEEL, ui.clay.WHEEL, ui.mesh.WHEEL]:
		for id: String in Actions.leaves(w):
			var h := Actions.hint(id)
			check(h.length() > 8 and h.length() <= 75 and h.ends_with("."), "short hint for %s: \"%s\"" % [id, h])
	for id: String in Actions.LIST:
		check(Actions.hint(id) != "" or id.begins_with("view_"), "hint for " + id)
	for m: String in MyTools.START:
		for id: String in MyTools.START[m]:
			check(id in Actions.leaves(ui._wheel_of(m)), "%s is a tool of %s" % [id, m])
	check(ui.hand_panel.items.any(func(it: Dictionary) -> bool: return it.get("id", "") == "pad" and it.get("dim", false)), "Pad is on the panel and dim")
	press_item(ui.hand_panel, "pad")
	check(ui.part.tool == "select" and ui._toast.contains("Make a sketch first"), "a dim tool tells the reason: " + ui._toast)
	ui._toast_t = 0.0
	# The hint on the wheel, and the reason why a tool is dim.
	open_sketch()
	aim2(Vector2(0, 0))
	ui.right.grip.origin = Vector3(0.05, 1.15, -0.45)
	push("high")
	push("high")
	var g: Vector3 = ui.right.grip.origin
	check(ui.wheel.visible and ui.wheel.tip.items[0]["text"] == "Move the hand to a tool.", "the wheel tells how to select a tool")
	check(ui.wheel.tip.items[1]["text"] == "Pull the trigger to select." and Array(ui.hand_labels.main_lines()).is_empty(), "no label behind the wheel: %s %s" % [ui.wheel.tip.items[1]["text"], ui.hand_labels.main_lines()])
	ui.right.grip.origin = g + ui.wheel.global_basis.x * 0.028 - ui.wheel.global_basis.y * 0.028   # Dimension
	frames(2)
	check(ui.wheel.tip.visible and ui.wheel.tip.items[0]["text"].begins_with("Sets a length"), "hint of Dimension")
	ui.right.grip.origin = g - ui.wheel.global_basis.x * 0.028 - ui.wheel.global_basis.y * 0.028   # Change
	frames(2)
	check(ui.wheel.tip.items[0]["text"].begins_with("Trim, Corner"), "the group tells its tools: " + ui.wheel.tip.items[0]["text"])
	await shot("wheel_group")
	ui.right.grip.origin = g - ui.wheel.global_basis.x * 0.05 - ui.wheel.global_basis.y * 0.05
	frames(2)
	g = ui.right.grip.origin
	ui.right.grip.origin = g - ui.wheel.global_basis.y * 0.04   # Copy: dim, because no curve is selected
	frames(2)
	check(ui.wheel.sector == 4 and ui.wheel.tip.items[0]["text"].contains("Select a curve"), "a dim tool tells the reason: %d %s" % [ui.wheel.sector, ui.wheel.tip.items[0]["text"]])
	await shot("wheel_dim")
	pull()
	check(ui.wheel.visible, "the wheel stays open after a dim tool")
	# A favorite from the wheel.
	ui.right.grip.origin = g + ui.wheel.global_basis.x * 0.03 + ui.wheel.global_basis.y * -0.03   # Mirror
	frames(2)
	var id: String = ui.wheel.tool_of(ui.wheel.tree[ui.wheel.sector])
	push("click")
	check(ui.mine.is_favorite("sketch", id) and id in ui.mine.tools("sketch") and ui.wheel.visible, "a favorite: " + id)
	check(ui.mine.tools("sketch").size() == 7, "the row has 7 tools")
	ui.wheel.close()
	# The row on the hand panel starts a tool in one step.
	check(ui.sketch.tool == "select", "the wheel did not start a tool")
	press_item(ui.hand_panel, "circle")
	check(ui.sketch.tool == "circle", "one step starts a tool")
	await shot("panel_tools")
	var before: Array = ui.mine.tools("sketch").duplicate()
	for t: String in ["line", "rect", "dimension", "circle"]:
		ui.action(t)
	check(ui.mine.tools("sketch") == before, "a tool keeps its place")
	ui.action("spline")
	var after: Array = ui.mine.tools("sketch")
	check("spline" in after and "finish_sketch" in after and id in after and "circle" in after, "a new tool replaces the oldest one: %s" % [after])
	check(range(7).filter(func(i: int) -> bool: return after[i] != before[i]).size() == 1, "only one place changes")
	ui.action("select")
	# The thumbstick on the hand panel removes the favorite again.
	var it: Dictionary = ui.hand_panel.find(id)
	var c: Vector2 = (it["rect"] as Rect2).get_center() - ui.hand_panel.size_px * 0.5
	aim(ui.hand_panel.to_global(Vector3(c.x, -c.y, 0) / ui.hand_panel.PPM))
	check(ui.hand_panel.items[1]["text"].begins_with(Actions.label(id)) or ui.hand_panel.items[1]["text"].contains(":"), "the panel shows the hint: " + ui.hand_panel.items[1]["text"])
	push("click")
	check(not ui.mine.is_favorite("sketch", id), "the thumbstick removes a favorite")
	ui.action("finish_sketch")
	frames(2)
	# The list of all tools.
	ui.action("help")
	press_item(ui.help, "tools")
	for i in ui.help._groups().size():
		press_item(ui.help, "group:%d" % i)
	await shot("help_tools")
	press_item(ui.help, "group:3")
	press_item(ui.help, "star:cone")
	check(ui.mine.is_favorite("part", "cone") and ui.help.visible, "a favorite from the list")
	press_item(ui.help, "tool:sphere")
	check(ui.part.tool == "sphere" and not ui.help.visible, "the list starts a tool")
	ui.part.cancel()
	# Save and read again. A tool that does not exist in this version goes away.
	var f := ConfigFile.new()
	ui.mine.save(f)
	f.set_value("my_tools", "sketch", [["line", "old_tool", 5, "line", "circle"], ["circle", "old_tool"]])
	var m2 := MyTools.new()
	m2.read(f, func(mode: String, t: String) -> bool: return t in Actions.leaves(ui._wheel_of(mode)))
	check(m2.tools("sketch") == ["line", "circle"] and m2.is_favorite("sketch", "circle") and not m2.is_favorite("sketch", "line"), "the settings: %s" % [m2.tools("sketch")])
	check(m2.is_favorite("part", "cone"), "the favorite stays after a start of the app")
	for t: String in Actions.leaves(Actions.WHEEL_PART).slice(0, 12):
		if not m2.is_favorite("part", t):
			m2.toggle("part", t)
	check(m2.tools("part").size() == 7 and not m2.toggle("part", "loft"), "7 favorites or less")
	m2.used("part", "loft")
	check(not "loft" in m2.tools("part"), "favorites do not go away")
	# An error tells what to do next, and it fits on the hand panel.
	const Advice := preload("../advice.gd")
	for e: String in Advice.NEXT.keys() + Advice.INSTEAD.keys():
		check(Advice.of(e) != e and ui.hand_panel._wrap(Advice.of(e), 548.0, 25).size() <= 3, "the advice is short: " + Advice.of(e))
	check(Advice.of("The sketch has an open end.").contains("Connect ends") and Advice.of("Unknown unit: km").begins_with("Unknown unit: km. Use mm") and Advice.of("Other") == "Other", "the advice")
	# An added mode gets everything while it is active.
	var mode := MockMode.new()
	ui.add_mode(mode)
	check(ui.mode_name() == "part", "the new mode is not active")
	mode.active = true
	frames(2)
	check(ui.mode_name() == "demo" and Actions.label("demo_add") == "Add demo" and Actions.hint("demo_add") == "Adds material.", "the names of the added mode")
	check(ui.hand_panel.items[1]["text"] == "Demo.", "the text of the added mode: " + ui.hand_panel.items[1]["text"])
	press_item(ui.hand_panel, "demo_smooth")
	push("low", ui.left)
	ui.action("pad")
	check(mode.log_ == ["demo_smooth", "undo"] and ui._toast.contains("Close demo"), "the added mode gets the tools and Undo: %s %s" % [mode.log_, ui._toast])
	check("save" in ui._also() and not "save" in ui.IN_MODES, "a command of the app that this mode also has")
	flick([[2, 4]])
	check(not mode.active and ui.mode_name() == "part", "the bottom of the wheel ends the mode")
	frames(2)
	Actions.more.clear()

func _walk(w: Array) -> void:
	for i: Variant in w:
		if i is Array:
			check(Actions.LIST.has(i[1]), "icon of " + i[0])
			_walk(i[2])
		elif i != "":
			check(Actions.LIST.has(i), "command " + i)

func t_lines() -> void:
	open_sketch()
	check(ui.sketch.tool == "line", "a new sketch starts with the line tool")
	click2(Vector2(0, 0))
	click2(Vector2(40, 0.3))
	check(geos().size() == 1 and cons("horizontal").size() == 1, "a level line gets a horizontal constraint")
	click2(Vector2(40, 30))
	check(cons("vertical").size() == 1, "an upright line gets a vertical constraint")
	aim2(Vector2(20, 45))
	await shot("line")
	click2(Vector2(0, 0))
	check(geos().size() == 3 and ui.sketch.placed.is_empty(), "the chain stops at its start")
	var r: Array = last("sketch.add")["refs"]
	check(r[0] != null and r[0]["pos"] == 2 and r[1] != null, "a chain sends the snap references")
	push("low", ui.left)
	check(geos().size() == 2, "one undo removes one line and its constraint, got %d" % geos().size())
	push("high", ui.left)
	check(geos().size() == 3, "redo")
	click2(Vector2(-30, -20))
	aim2(Vector2(-60, -20))
	push("click")
	type("25")
	check(absf(U.v2(last("sketch.add")["points"][1]).x + 55.0) < 0.1, "typed length, got %s" % [last("sketch.add")["points"]])
	check(cons("distance").size() == 1 and cons("distance")[0]["expr"] == "25", "typed length makes a dimension")

func t_snap() -> void:
	open_sketch()
	ui.sketch.action("circle")
	click2(Vector2(50, 0))
	click2(Vector2(70, 0))
	ui.sketch.action("line")
	click2(Vector2(0, 0))
	ui.right.low = true
	aim2(Vector2(50, 20.5))
	stick(Vector2(0, -1))
	var n := 0
	while ui.sketch.group != "Tangent" and n < 6:
		stick(Vector2(0, -1))
		n += 1
	check(ui.sketch.group == "Tangent" and ui.sketch.hits.size() == 2, "two tangent points, got %d in %s" % [ui.sketch.hits.size(), ui.sketch.group])
	var p1: Vector2 = ui.sketch.cursor["p"]
	await shot("snap_tangent")
	stick(Vector2(1, 0))
	var p2: Vector2 = ui.sketch.cursor["p"]
	check(p1.distance_to(p2) > 5.0, "thumbstick goes to the next tangent point")
	check(absf((p2 - Vector2(50, 0)).dot(p2)) < 0.01, "the line is tangent")
	aim2(Vector2(50, 21.5))
	check(ui.sketch.cursor["p"].distance_to(p2) < 1e-3, "a small movement keeps the snap")
	pull()
	ui.right.low = false
	frames()
	check(int(last("sketch.add")["refs"][1]["kind"]) == 32, "the line sends the tangent reference")
	ui.sketch.auto_snap = false
	push("high")
	aim2(Vector2(50.4, 0.4))
	check(ui.sketch.cursor["kind"] == 0, "automatic snap is off")
	ui.right.low = true
	frames()
	check(ui.sketch.cursor["kind"] == 4, "A gives snap when automatic snap is off")

## The tool "Text" and the letter pad (issue 28).
func t_text() -> void:
	open_sketch()
	flick([[7, 8], [2, 8]])
	check(ui.sketch.tool == "spline", "the tools of the group Curve keep their directions: %s" % ui.sketch.tool)
	flick([[7, 8], [2, 8], [1, 2]])
	check(ui.sketch.tool == "spline_points", "a variant is farther in the same direction: %s" % ui.sketch.tool)
	push("high")
	flick([[7, 8], [7, 8]])
	check(ui.sketch.tool == "text" and ui.keypad.visible and ui.keypad.free, "the text tool opens the letter pad: %s" % ui.sketch.tool)
	for k: String in ["k:O", "shift", "k:k", "k: ", "signs", "k:!", "signs"]:
		check(not ui.keypad.find(k).is_empty(), "the letter pad has the key " + k)
		ui.keypad.key(k)
	check(ui.keypad.text == "Ok !" and ui.keypad.find("ok").get("off", false) == false, "the pad accepts all characters: %s" % ui.keypad.text)
	await shot("text_pad")
	ui.keypad.key("ok")
	frames()
	click2(Vector2(-40, 0))
	aim2(Vector2(30, 0.2))
	await shot("text_preview")
	pull()
	var c := last("sketch.add")
	check(c["kind"] == "text" and c["text"] == "Ok !" and c["outline"].size() == 5, "a text with 5 contours: %d" % c.get("outline", []).size())
	check(cons("horizontal").size() == 1 and ui.sketch.tool == "select", "the text is horizontal, and the tool stops")
	check(ui.keypad.visible and ui.keypad.optional and ui.keypad.title == "Height of the letters", "the pad offers the height")
	type("12")
	var k: Dictionary = cons("distance")[0]
	var sv: Node3D = ui.sketch.view
	check(sv.formula(k)["value"] == "12" and sv.formula(k)["kind"] == "height", "the height is a constraint on the base line: %s" % k["expr"])
	check(sv.tags.any(func(t: Dictionary) -> bool: return t["text"].begins_with("H ")), "the dimension shows a height")
	var id := int(geos()[0]["id"])
	aim2(Vector2(100, 100))   # Not on the text
	pull()
	var l: PackedVector2Array = sv.texts[id]["lines"][2]   # The letter k. Its first point is on its edge.
	click2(l[0].lerp(l[l.size() / 2], 0.001))
	check(ui.sketch.selection == [{"geo": id, "pos": 0}], "a letter selects the text: %s" % [ui.sketch.selection])
	check("edit_text" in ui.sketch.suggestions() and not "corner" in ui.sketch.suggestions(), "the hand panel shows Edit text")
	await shot("text_selected")
	ui.action("edit_text")
	check(ui.keypad.text == "Ok !", "the pad contains the present text")
	type("Two words")
	check(last("sketch.text")["text"] == "Two words" and last("sketch.set_value")["expr"].begins_with("(12)*"), "new words keep the height: %s" % last("sketch.set_value").get("expr"))
	# A text that the app cannot make, cancel, and voice.
	ui.action("text")
	type("   ")
	check(ui.keypad.visible, "an empty text is not accepted")
	push("high")
	check(ui.sketch.tool == "select", "B stops the text tool: %s" % ui.sketch.tool)
	ui.action("text")
	ui.spoken._on_voice("name", "part_two", null)
	check(ui.keypad.text == "Part two", "a spoken text: %s" % ui.keypad.text)
	ui.keypad.key("ok")
	frames()
	click2(Vector2(-40, 40))
	aim2(Vector2(0, 40))
	push("click")
	type("8")
	check(last("sketch.constrain")["expr"].begins_with("(8)*") and last("sketch.add")["text"] == "Part two", "thumbstick push asks for the height")

func t_shapes() -> void:
	open_sketch()
	for s: Array in [["rect", 2, 4], ["rect_center", 2, 4], ["circle3", 3, 1], ["ellipse", 3, 1], ["arc3", 3, 1], ["arc_center", 3, 1], ["polygon", 2, 6], ["slot", 3, 4], ["point", 1, 1]]:
		var n := geos().size()
		ui.sketch.action(s[0])
		var p := [Vector2(-40, -30), Vector2(10, -20), Vector2(-20, 25)]
		for i: int in s[1]:
			aim2(p[i])
			if s[0] in ["arc3", "slot", "ellipse"] and i == 2:
				await shot(s[0])
			pull()
		check(geos().size() == n + s[2], "%s makes %d elements, got %d" % [s[0], s[2], geos().size() - n])
	ui.sketch.action("spline")
	for p: Vector2 in [Vector2(-50, 40), Vector2(-20, 55), Vector2(10, 35), Vector2(45, 50)]:
		click2(p)
	push("click")
	check(last("sketch.add")["kind"] == "spline" and last("sketch.add")["points"].size() == 4, "spline with 4 points")
	ui.sketch.action("rect")
	click2(Vector2(20, 0))
	aim2(Vector2(50, 20))
	push("click")
	type("32")
	type("18")
	var q: Array = last("sketch.add")["points"]
	check(absf(q[1][0] - q[0][0] - 32) < 1e-4 and absf(q[1][1] - q[0][1] - 18) < 1e-4, "typed box size")
	check(cons("distance").size() == 2, "typed box size makes two dimensions")
	ui.sketch.action("circle")
	stick(Vector2(1, 0))
	check(ui.sketch.tool == "circle3", "thumbstick changes the type of circle")
	stick(Vector2(1, 0))
	check(ui.sketch.tool == "ellipse", "thumbstick changes to the ellipse")
	for p: Vector2 in [Vector2(-50, -60), Vector2(-20, -60), Vector2(-45, -45)]:
		click2(p)
	check(ui.keypad.visible, "the pad at the side shows the first radius")
	type("25")
	check(last("sketch.constrain")["type"] == "distance" and last("sketch.constrain")["a"]["pos"] == 3 and last("sketch.constrain")["b"]["pos"] == 1, "the first radius: %s" % last("sketch.constrain"))
	type("12")
	check(last("sketch.constrain")["b"]["pos"] == 2 and last("sketch.constrain")["expr"] == "12", "the second radius: %s" % last("sketch.constrain"))
	var el: int = geos()[-1]["id"]
	var ends: int = ui.sketch.view.open_ends().size()
	check(not ui.sketch.view.open_ends().any(func(e: Dictionary) -> bool: return e["geo"] == el), "an ellipse has no open ends: %d" % ends)
	ui.sketch.set_tool("select")
	ui.sketch.selection.assign([{"geo": el, "pos": 0}])
	check("dimension" in ui.sketch.suggestions(), "the hand panel shows Dimension for an ellipse")
	ui.sketch.selection.clear()
	await shot("shapes")

func t_constraints() -> void:
	open_sketch()
	cad.exec({"cmd": "sketch.add", "kind": "line", "points": [[-40, 0], [20, 5]]})
	cad.exec({"cmd": "sketch.add", "kind": "line", "points": [[-40, 0], [-30, 40]]})
	cad.exec({"cmd": "sketch.add", "kind": "circle", "points": [[30, 30], [42, 30]]})
	ui.sketch.action("select")
	click2(Vector2(-5, 2.9))
	click2(Vector2(-35, 20))
	check(ui.sketch.selection.size() == 2, "two lines selected")
	var s: Array = ui.sketch.suggestions()
	check(s.has("perpendicular") and s.has("equal") and s.has("dimension") and not s.has("horizontal"), "suggestions for two lines: %s" % [s])
	frames(2)
	await shot("selection")
	press_item(ui.hand_panel, "perpendicular")
	check(cons("perpendicular").size() == 1 and ui.sketch.selection.is_empty(), "the hand panel adds a constraint")
	ui.sketch.action("dimension")
	click2(Vector2(42, 30))
	click2(Vector2(60, -40))
	check(ui.keypad.visible and ui.keypad.title == "Diameter" and absf(float(ui.keypad.text) - 24.0) < 0.01, "dimension of a circle, value " + ui.keypad.text)
	type("30")
	check(cons("diameter").size() == 1, "diameter")
	click2(Vector2(-5, 2.9))
	click2(Vector2(-35, 20))
	check(ui.keypad.title == "Angle", "two lines give an angle")
	var want: float = rad_to_deg(absf(Vector2(60, 5).angle_to(Vector2(10, 40))))
	check(absf(float(ui.keypad.text) - want) < 0.1, "angle value %s, correct %f" % [ui.keypad.text, want])
	type("60")
	check(cons("angle").size() == 1, "angle")
	ui.sketch.action("tangent")
	click2(Vector2(42, 30))
	click2(Vector2(-5, 2.9))
	check(cons("tangent").size() == 1 and int(cons("tangent")[0]["a"]["geo"]) != int(cons("diameter")[0]["a"]["geo"]), "tangent puts the line first")
	ui.sketch.action("select")
	frames(2)
	await shot("dimensions")
	var tag: Dictionary = ui.sketch.view.tags.filter(func(t: Dictionary) -> bool: return t["type"] == "diameter")[0]
	click2(tag["p"])
	click2(tag["p"])
	type("44")
	check(cons("diameter")[0]["expr"] == "44", "change a dimension")
	# An exterior angle: the lines go in opposite directions at the intersection.
	cad.exec({"cmd": "sketch.add", "kind": "line", "points": [[60, 0], [0, -60]]})
	var g: Array = geos()
	var r: Dictionary = ui.sketch.angle_command({"geo": g[0]["id"], "pos": 0}, {"geo": g[1]["id"], "pos": 0})
	check(not r["inner"] and r["value"] > 0, "angle with the same directions")

func t_select() -> void:
	open_sketch()
	cad.exec({"cmd": "sketch.add", "kind": "line", "points": [[-40, 0], [20, 5]]})
	ui.sketch.action("select")
	var u: int = cad.undo_.size()
	aim2(Vector2(20, 5))
	ui.right.trigger = 1.0
	frames()
	for i in 6:
		aim2(Vector2(20 + i * 3, 5 + i * 4))
	ui.right.trigger = 0.0
	frames(2)
	check(U.v2(geos()[0]["line"][1]).distance_to(Vector2(35, 25)) < 0.5, "a point moves with the hand")
	check(cad.undo_.size() == u + 1, "a full movement is one undo step")
	click2(Vector2(-2, 12.6))
	check(ui.sketch.selection.size() == 1, "select a line")
	push("high")
	check(ui.sketch.selection.is_empty(), "B clears the selection")
	click2(Vector2(-2, 12.6))
	ui.action("construction")
	check(geos()[0]["construction"], "guide line")
	ui.action("delete")
	check(geos().is_empty(), "delete")

func t_keypad() -> void:
	open_sketch()
	cad.exec({"cmd": "var.set", "name": "width", "expr": "40"})
	cad.exec({"cmd": "var.set", "name": "wall", "expr": "2.5"})
	for n: String in ["depth", "gap", "bolt"]:
		cad.exec({"cmd": "var.set", "name": n, "expr": "3"})
	var got := [""]
	ui.ask("Length", "12", func(e: String) -> void: got[0] = e)
	frames(2)
	press_item(ui.keypad, "more")
	check(not ui.keypad.find("k:bolt").is_empty() and ui.keypad.find("k:width").is_empty(), "more variables")
	press_item(ui.keypad, "more")
	press_item(ui.keypad, "k:width")
	press_item(ui.keypad, "k:/")
	press_item(ui.keypad, "k:2")
	check(ui.keypad.text == "width/2", "keys: " + ui.keypad.text)
	await shot("keypad")
	press_item(ui.keypad, "k:+")
	check(ui.keypad.find("ok").get("off", false), "OK is off for an incomplete value")
	press_item(ui.keypad, "erase")
	press_item(ui.keypad, "ok")
	check(got[0] == "width/2" and not ui.keypad.visible, "OK sends the value")
	check(geos().is_empty(), "the number pad does not draw below it")
	ui.ask("Name", "", func(e: String) -> void: got[0] = e, "", Callable(), true)
	frames(2)
	press_item(ui.keypad, "k:h")
	press_item(ui.keypad, "k:7")
	await shot("letters")
	press_item(ui.keypad, "ok")
	check(got[0] == "h7", "name")

## After a shape, the app asks for the size. The user can ignore it.
func t_optional() -> void:
	open_sketch()
	ui.sketch.action("circle")
	click2(Vector2(-60, 0))
	click2(Vector2(-50, 0))
	check(ui.keypad.visible and not ui.keypad.blocks() and ui.keypad.title == "Diameter", "the size of a circle")
	await shot("optional_size")
	click2(Vector2(0, 0))
	check(not ui.keypad.visible and ui.sketch.placed.size() == 1, "a pull of the trigger closes the pad and draws")
	click2(Vector2(10, 0))
	check(geos().size() == 2 and ui.keypad.visible, "two circles")
	ui.spoken._on_voice("command", "size thirty", {"id": "dimension", "name": "", "expr": "30"})
	check(cons("diameter").size() == 1 and last("sketch.constrain")["expr"] == "30" and not ui.keypad.visible, "say the size")
	ui.sketch.action("rect")
	click2(Vector2(20, 20))
	click2(Vector2(50, 40))
	check(ui.keypad.title == "Width", "width of a box")
	type("32")
	check(ui.keypad.title == "Height", "height of a box")
	type("18")
	check(cons("distance").size() == 2 and not ui.keypad.visible, "size of a box")
	ui.sketch.action("line")
	click2(Vector2(-60, -40))
	click2(Vector2(-30, -40))
	check(ui.keypad.visible and ui.sketch.placed.size() == 1, "the chain continues")
	push("high")
	check(not ui.keypad.visible and ui.sketch.placed.is_empty(), "B closes the pad and stops the chain")

func t_steady() -> void:
	open_sketch()
	ui.sketch.auto_snap = false
	ui.sketch.action("line")
	click2(Vector2(0, 0))
	ui.left.stick = Vector2(1, 0)
	frames()
	ui.left.stick = Vector2.ZERO
	aim2(Vector2(40, 13))
	check((ui.sketch.cursor["p"] as Vector2).distance_to(Vector2(40, 0)) < 0.01 and ui.sketch.axis == 1, "horizontal lock: %s" % [ui.sketch.cursor])
	await shot("lock_axis")
	pull()
	check(cons("horizontal").size() == 1, "the lock makes a constraint")
	ui.left.stick = Vector2(1, 0)
	frames()
	ui.left.stick = Vector2.ZERO
	aim2(Vector2(30, 25))
	check((ui.sketch.cursor["p"] as Vector2).distance_to(Vector2(40, 25)) < 0.01, "vertical lock: %s" % [ui.sketch.cursor])
	cad.exec({"cmd": "sketch.close"})
	frames(2)
	ui.view.finish()
	ui.view.locked = false
	ui.view.turn = Quaternion(Vector3.UP, 0.1) * ui.view.UPRIGHT
	ui.view.apply()
	for i in 2:
		ui.left.stick = Vector2(1, 0)
		frames()
		ui.left.stick = Vector2.ZERO
		frames()
		ui.view.finish()
	check(absf(rad_to_deg(ui.view._yaw()) - 30.0) < 0.01, "two steps of the thumbstick: %f" % rad_to_deg(ui.view._yaw()))
	ui.left.squeeze = 1.0
	ui.left.grip = Transform3D(Basis.IDENTITY, Vector3(-0.3, 1.0, -0.4))
	frames(2)
	ui.left.grip.basis = Basis(Vector3.UP, deg_to_rad(18)) * Basis(Vector3.RIGHT, deg_to_rad(5))
	frames()
	ui.left.squeeze = 0.0
	frames()
	ui.view.finish()
	var up := Basis(ui.view.turn).z
	check(up.is_equal_approx(Vector3.UP) and absf(rad_to_deg(ui.view._yaw()) - 45.0) < 0.01, "the model becomes level: %s %f" % [up, rad_to_deg(ui.view._yaw())])

## Box, chain, all, and the direction of a dimension.
func t_many() -> void:
	open_sketch()
	cad.exec({"cmd": "sketch.add", "kind": "rect", "points": [[-60, -20], [-30, 0]]})
	cad.exec({"cmd": "sketch.add", "kind": "circle", "points": [[40, 20], [45, 20]]})
	cad.exec({"cmd": "sketch.add", "kind": "point", "points": [[0, -30]]})
	ui.sketch.action("select")
	aim2(Vector2(-70, -28))
	ui.right.trigger = 1.0
	frames()
	aim2(Vector2(-22, 8))
	await shot("box_select")
	ui.right.trigger = 0.0
	frames()
	check(ui.sketch.selection.size() == 4, "a box selects the lines in it: %s" % [ui.sketch.selection])
	click2(Vector2(10, 40))
	check(ui.sketch.selection.is_empty(), "a pull on an empty area removes the selection")
	aim2(Vector2(-45, -20))
	pull()
	pull()
	check(ui.sketch.selection.size() == 4, "two fast pulls select the chain: %s" % [ui.sketch.selection])
	ui.action("select_all")
	check(ui.sketch.selection.size() == 6, "select all: %s" % [ui.sketch.selection])
	# The trigger starts on the hand panel. Its release must not change the selection.
	ui.sketch.action("select")
	aim2(Vector2(10, 40))
	ui._capture = true
	ui.right.trigger = 1.0
	frames()
	ui.action("select_all")
	ui.right.trigger = 0.0
	frames(2)
	check(ui.sketch.selection.size() == 6, "the selection stays after a command from a panel: %s" % [ui.sketch.selection])
	click2(Vector2(10, 40))
	check(ui.sketch.selection.is_empty(), "a pull on an empty area still removes the selection")
	# A command during a pull closes its undo step.
	for c: String in ["circle", "finish_sketch"]:
		aim2(Vector2(-60, -20))
		ui.right.trigger = 1.0
		frames()
		aim2(Vector2(-70, -28))
		check(ui.sketch._drag and ui._depth == 1, "the pull of a point starts an undo step")
		ui.action(c)
		check(ui._depth == 0 and not ui.sketch._drag, "\"%s\" during a pull closes the undo step: %d" % [c, ui._depth])
		ui.right.trigger = 0.0
		frames(2)
		if c == "circle":
			ui.sketch.action("select")
	check(ui.active == 0, "finish the sketch during a pull")
	ui.action("undo")
	if ui.active == 0:
		ui.exec({"cmd": "sketch.open", "sketch": 1})
	frames()
	ui.sketch.action("select")
	ui.sketch.selection.clear()
	ui.sketch.action("dimension")
	click2(Vector2(-30, 0))
	click2(Vector2(0, -30))
	aim2(Vector2(-15, 25))
	check(ui.sketch._dim_kind(ui.sketch.cursor["p"]) == "distance_x", "above the points: horizontal distance")
	await shot("dimension_x")
	aim2(Vector2(25, -15))
	check(ui.sketch._dim_kind(ui.sketch.cursor["p"]) == "distance_y", "at the side: vertical distance")
	pull()
	check(ui.keypad.title == "Vertical distance" and ui.keypad.text == "30", "value of the vertical distance: %s" % ui.keypad.text)
	type("25")
	check(last("sketch.constrain")["type"] == "distance_y" and last("sketch.constrain")["expr"] == "25", "vertical distance")
	ui.spoken._on_voice("command", "box forty by twenty", {"id": "rect", "name": "", "expr": "40", "expr2": "20"})
	click2(Vector2(0, 40))
	check(last("sketch.add")["kind"] == "rect" and last("sketch.constrain")["expr"] == "20", "two spoken sizes: %s" % [last("sketch.add")])
	ui.spoken._on_voice("command", "slot thirty by eight", {"id": "slot", "name": "", "expr": "30", "expr2": "8"})
	click2(Vector2(0, -50))
	check(last("sketch.add")["kind"] == "slot" and absf(float(last("sketch.add")["radius"]) - 4.0) < 1e-6, "spoken slot: %s" % [last("sketch.add")])
	ui.spoken._on_voice("command", "polygon ten", {"id": "polygon", "name": "", "expr": "10"})
	check(ui._toast.contains("spoken size"), "a message for a tool without a spoken size: " + ui._toast)

## Select a face to change its feature, the number pad with a preview, and the button labels.
func t_feature() -> void:
	cad.exec({"cmd": "new"})
	ui.sync()
	ui.part.sel.clear()
	ui.part.cancel()
	ui._toast_t = 0.0
	frames()
	check(str(ui.part.suggestions()) == str(["new_sketch", "box", "cylinder", "sculpture", "open_part", "import", "lessons"]), "the first steps of an empty part: %s" % [ui.part.suggestions()])
	text_sizes()
	await shot("first_steps")
	ui.action("import")
	check(ui.table.visible and ui._table_kind == "imports", "import from the hand panel")
	ui.action("open_part")
	check(ui._table_kind == "files", "open from the hand panel")
	ui.table.visible = false
	open_sketch()
	cad.exec({"cmd": "sketch.add", "kind": "rect", "points": [[-30, -20], [30, 20]]})
	ui.action("finish_sketch")
	side()
	ui.action("pad")
	push("click")
	type("20")
	ui.view.finish()
	var pad: int = cad.doc["features"][-1]["id"]
	# Issue 197: without a selection, the hand panel has the first steps and the last feature.
	ui.part.sel.clear()
	ui._toast_t = 0.0
	frames()
	check(str(ui.part.suggestions()) == str(["new_sketch", "files", "edit_feature", "edit_sketch"]) and not ui.hand_panel.find("edit_feature").is_empty(), "the next steps without a selection: %s" % [ui.part.suggestions()])
	check(ui.part.prompt().contains(cad.doc["features"][-1].get("name", "-")), "the hand panel tells the last feature: " + ui.part.prompt())
	await shot("next_steps")
	ui.action("edit_feature")
	check(ui.table.visible and ui._shown == pad, "the sizes of the last feature")
	ui.table.visible = false
	aim3(Vector3(0, 0, 20))
	pull()
	var s: Array = ui.part.suggestions()
	check(s.has("edit_feature") and s.has("edit_sketch") and s.has("hide_feature") and s.has("delete") and s.size() <= 7, "a face gives the commands of its feature: %s" % [s])
	ui._toast_t = 0.0
	frames()
	check(not ui.hand_panel.find("edit_feature").is_empty() and str(ui.hand_panel.items[1]["text"]).begins_with("%s. " % cad.doc["features"][-1].get("name", "")), "the hand panel shows the name of the feature: %s" % ui.hand_panel.items[1]["text"])
	await shot("face_feature")
	ui.action("edit_feature")
	check(ui.table.visible and ui._table_kind == "feature" and ui._shown == pad, "Edit sizes opens the table")
	press_item(ui.table, "size:length")
	check(ui.keypad.visible and not ui.questions._live.is_empty(), "the number pad has a preview")
	stick(Vector2(0, 1))
	check(ui.keypad.text == "21", "the thumbstick changes the value: " + ui.keypad.text)
	ui.frame(0.2)
	ui.frame(0.2)
	check(last("feature.edit").get("live", false) and last("feature.edit")["length"] == "21", "the model shows the value before OK: %s" % [last("feature.edit")])
	push("high")
	check(not ui.keypad.visible and cad.log_[-1]["cmd"] == "group.cancel" and cad.doc["features"][-1]["length"] == "20", "cancel brings the old value back: %s" % [cad.log_[-1]])
	press_item(ui.table, "size:length")
	type("25")
	check(cad.log_[-1]["cmd"] == "group.end" and cad.doc["features"][-1]["length"] == "25" and ui.questions._live.is_empty(), "OK keeps the new value")
	press_item(ui.table, "size:length")   # A new variable while the preview is on.
	stick(Vector2(0, 1))
	ui.frame(0.2)
	ui.frame(0.2)
	ui.questions._variable_for_pad("wall")
	check(cad.doc["features"][-1]["length"] == "25" and ui.questions._live.is_empty(), "the preview stops while the user makes a variable")
	type("30")
	check(ui.keypad.visible and ui.keypad.title == "Length" and not ui.questions._live.is_empty(), "the size pad and its preview come back")
	push("high")
	check(cad.get_state()["variables"].any(func(v: Dictionary) -> bool: return v["name"] == "wall") and cad.doc["features"][-1]["length"] == "25", "cancel of the size keeps the new variable")
	ui.table.visible = false
	aim3(Vector3(0, 0, 20))
	pull()
	if ui.part.sel.is_empty():
		pull()
	ui.action("hide_feature")
	check(last("feature.suppress").get("on", false) and last("feature.suppress")["feature"] == pad, "hide the feature of a face")
	aim3(Vector3(0, 0, 20))
	pull()
	if ui.part.selected_feature() == 0:
		pull()
	ui.action("edit_sketch")
	check(ui.active != 0, "open the sketch of the feature")
	ui.action("finish_sketch")
	ui.view.finish()
	side()
	aim3(Vector3(0, 0, 20))
	pull()
	if ui.part.selected_feature() == 0:
		pull()
	# The texts at the controllers.
	var old: Transform3D = ui.head
	ui.right.grip.origin = Vector3(0.18, 1.15, -0.3)
	frames()
	var labels: Dictionary = ui.hand_labels._sides[1].labels
	check(not labels["high"].visible, "no button labels when the user does not look at the controller")
	ui.head = Transform3D(Basis.looking_at(ui.right.grip.origin - old.origin), old.origin)
	frames(60)   # The texts need a look of 0.5 s.
	check(labels["low"].visible and labels["low"].text.contains("A: Pad") and labels["high"].text.contains("B: go back"), "button labels of the first hand: " + labels["low"].text)
	await shot("hand_labels")
	ui._swap()
	check(ui.hand_labels.main_lines()[-2].begins_with("Y:") and "\n".join(ui.hand_labels.off_lines()).contains("A: undo"), "the labels are correct for the left hand")
	ui._swap()
	ui._on_help("labels")
	frames()
	check(not labels[0].visible, "the user can turn the labels off")
	ui._on_help("labels")
	ui.help.visible = false
	ui.head = old
	ui.action("delete")
	check(last("feature.delete").get("feature") == pad, "delete the feature of a face")

func t_behind() -> void:
	open_sketch()
	cad.exec({"cmd": "sketch.add", "kind": "rect", "points": [[-30, -20], [30, 20]]})
	ui.action("finish_sketch")
	side()
	ui.action("pad")
	push("click")
	type("20")
	ui.view.finish()
	aim3(Vector3(0, 0, 20))
	var top: Dictionary = ui.part.hover
	check(top["kind"] == "face", "the pointer is on the top face")
	stick(Vector2(1, 0))
	var low: Dictionary = ui.part.hover
	check(low["kind"] == "face" and low["n"] != top["n"] and (low["p"] as Vector3).z < 19.9, "the thumbstick selects the hidden face: %s" % [low])
	check(ui._info.visible and ui._info.text.begins_with("2 of 2"), "a text shows the position in the list: " + ui._info.text)
	await shot("behind")
	frames()
	check(ui.part.hover == low, "the hidden face stays below the pointer")
	pull()
	check(ui.part.sel.size() == 1 and ui.part.sel[0]["n"] == low["n"], "the trigger selects the hidden face")
	stick(Vector2(1, 0))
	check(ui.part.hover["n"] == top["n"], "after the last item comes the first one")
	stick(Vector2(-1, 0))
	check(ui.part.hover["n"] == low["n"], "the other direction")
	aim3(Vector3(20, 10, 20))
	check(ui.part.hover["n"] == top["n"], "the normal pointer comes back after a movement")
	ui.part.sel.clear()
	ui.action("fillet")
	aim3(Vector3(0, 0, 20))
	check(ui.part.hover["kind"] == "face", "Fillet accepts a face for its edges")
	ui.part.cancel()

func t_view() -> void:
	open_sketch()
	check(ui.view.locked, "a sketch locks the view")
	var n: Vector3 = ui.sketch.view.global_basis.z.normalized()
	check(n.dot((ui.eye() - ui.sketch.view.global_position).normalized()) > 0.9, "the plane faces the user")
	var q: Quaternion = ui.view.turn
	var d0: float = (ui.sketch.view.global_position - ui.eye()).dot(n)
	ui.left.squeeze = 1.0
	frames(2)
	for i in 10:
		ui.left.grip = Transform3D(Basis(Vector3.UP, i * 0.05), Vector3(-0.3 + i * 0.02, 1.0, -0.4 + i * 0.02))
		frames()
	check(absf(ui.view.turn.dot(q)) > 0.99999, "a locked view does not turn")
	check(absf((ui.sketch.view.global_position - ui.eye()).dot(n) - d0) < 1e-4, "a locked view keeps its distance")
	push("click", ui.left)
	check(not ui.view.locked, "thumbstick push unlocks the view")
	for i in 10:
		ui.left.grip = Transform3D(Basis(Vector3.UP, 0.5 - i * 0.05), Vector3(-0.1, 1.0, -0.2))
		frames()
	check(absf(ui.view.turn.dot(q)) < 0.99, "a free view turns")
	var z: float = ui.view.zoom
	ui.right.squeeze = 1.0
	ui.right.grip.origin = Vector3(0.1, 1.0, -0.2)
	frames(2)
	ui.right.grip.origin = Vector3(0.3, 1.0, -0.2)
	frames()
	check(absf(ui.view.zoom / z - 2.0) < 0.01, "two hands change the size, got %f" % (ui.view.zoom / z))
	ui.left.squeeze = 0.0
	ui.right.squeeze = 0.0
	frames()
	ui.view.locked = true
	ui.fit()
	ui.view.finish()
	aim2(Vector2(10, 10))
	ui.sketch.auto_snap = false
	ui.right.squeeze = 1.0
	frames()
	aim2(Vector2(20, 10))
	check(absf(ui.sketch.cursor["p"].x - 12.0) < 0.2, "the grip makes the pointer slow, x = %f" % ui.sketch.cursor["p"].x)

func side() -> void:
	ui.view.finish()
	ui.view.zoom = 3.0
	ui.view.pos = Vector3(0, 0.88, -0.6)
	ui.view.turn = Quaternion(Vector3.UP, 0.5) * ui.view.UPRIGHT
	ui.view.apply()
	frames(2)

func t_part() -> void:
	ui.action("new_sketch")
	frames()
	aim3(Vector3(20, 0, 20))
	await shot("planes")
	pull()
	check(ui.active != 0 and last("sketch.begin").get("plane") == "XZ", "new sketch on XZ: %s" % [last("sketch.begin")])
	push("low", ui.left)
	check(ui.active == 0, "undo closes the new sketch")
	open_sketch()
	cad.exec({"cmd": "sketch.add", "kind": "rect", "points": [[-30, -20], [30, 20]]})
	ui.action("finish_sketch")
	side()
	check(ui.active == 0 and ui.part.suggestions().has("pad"), "the finished sketch is selected")
	ui.action("pad")
	check(ui.part.want() == "pull", "pad uses the selected sketch")
	ui.view.finish()
	aim3(Vector3(0, 0, 10))
	aim3(Vector3(0, 0, 25))
	await shot("pad_preview")
	check(ui.part.length > 20 and ui.part.length < 30, "pull gives the length, got %f" % ui.part.length)
	push("click")
	type("20")
	check(last("feature.add").get("length") == "20" and last("feature.add").get("op") == "new", "pad command")
	check(ui.part.bodies.size() == 1, "the solid is visible")
	aim3(Vector3(0, 0, 20))
	check(ui.part.hover != null and ui.part.hover["kind"] == "face", "a ray finds a face: %s %s" % [ui.part.hover, ui.part.tool])
	aim3(Vector3(0, -19.9, 20))
	check(ui.part.hover != null and ui.part.hover["kind"] == "edge", "a ray finds an edge: %s" % [ui.part.hover])
	pull()
	await shot("edge")
	check(ui.part.suggestions().has("fillet"), "an edge suggests a fillet")
	check(ui.part.facts() == "Length 60 mm", "length of an edge: %s" % ui.part.facts())
	aim3(Vector3(0, 0, 20))
	pull()
	check(ui.part.facts() == "Distance 20 mm, angle 90\u00b0", "measurement between an edge and a face: %s" % ui.part.facts())
	check(ui.part.suggestions().has("new_sketch") and not ui.part.suggestions().has("fillet"), "the tools fit the last element")
	await shot("measure")
	pull()
	check(ui.part.sel.size() == 1 and ui.part.sel[0]["kind"] == "edge", "a second pull removes the face")
	aim3(Vector3(0, 0, 20))
	pull()
	aim3(Vector3(0, -20, 10))
	pull()
	check(ui.part.sel.size() == 2 and ui.part.sel[0]["kind"] == "face", "two faces replace the edge: %s" % [ui.part.sel])
	ui.part.back()
	aim3(Vector3(0, 0, 20))
	pull()
	check(ui.part.facts() == "Area 2400 mm\u00b2, size of the solid 60 x 40 x 20 mm, volume 48 cm\u00b3", "area and volume: %s" % ui.part.facts())
	var h: RefCounted = ui.part.handle
	check(h.valid and h.value == 20.0, "a face shows the arrow of its feature")
	aim3(Vector3(0, 0, 20.0 + 0.7 * h.REACH * h._eye.distance_to(h._tip())))
	check(h.hover, "the arrow is below the pointer")
	await shot("pull_handle")
	ui.right.trigger = 1.0
	frames()
	aim3(Vector3(0, 0, 35.0 + 0.7 * h.REACH * h._eye.distance_to(h._tip())))
	OS.delay_msec(70)
	frames()
	check(last("feature.edit").get("live", false) and float(last("feature.edit")["length"]) > 25.0, "a pull changes the length: %s" % [last("feature.edit")])
	h._good = 20.0
	h.result({h.feature: "error"})
	check(h.bad, "an error makes the arrow red")
	ui.right.trigger = 0.0
	frames()
	check(not h.held and last("feature.edit")["length"] == "20", "after an error, the last correct size stays: %s" % [last("feature.edit")])
	push("click")
	type("20")
	check(not last("feature.edit").has("live"), "type the size of the arrow")
	aim3(Vector3(0, 0, 20))
	await shot("face")
	ui.part.back()
	aim3(Vector3(0, -19.9, 20))
	pull()
	ui.action("fillet")
	type("3")
	check(last("feature.add").get("type") == "fillet" and last("feature.add").get("edges").size() == 1, "fillet command")
	aim3(Vector3(0, 0, 20))
	pull()
	ui.action("new_sketch")
	frames()
	check(last("sketch.begin").has("face") and ui.active != 0, "new sketch on the selected face")
	ui.view.finish()
	cad.exec({"cmd": "sketch.add", "kind": "circle", "points": [[0, 0], [8, 0]]})
	ui.action("finish_sketch")
	ui.action("pocket")
	ui.view.finish()
	stick(Vector2(-1, 0))
	ui.frame(3.0)
	await shot("pocket")
	pull()
	check(last("feature.add").get("type") == "pocket" and last("feature.add").get("through", false), "pocket through all: %s" % [last("feature.add")])
	# A pad that stops at the top face of the solid.
	open_sketch()
	cad.exec({"cmd": "sketch.add", "kind": "circle", "points": [[60, 0], [65, 0]]})
	ui.action("finish_sketch")
	side()
	ui.action("pad")
	ui.view.finish()
	aim3(Vector3(0, 0, 20))
	ui.right.low = true
	ui.frame(0.02)
	check(not ui.keypad.visible and ui.part.hover != null and absf(ui.part.length - 20.0) < 0.01, "hold A: the length goes to the face: %f %s" % [ui.part.length, ui.part.hover])
	await shot("to_face")
	aim3(Vector3(0, -20, 10))
	check(ui.part.hover == null, "a parallel face is not possible")
	pull()
	check(ui.part.want() == "pull", "without a face, the command stays open")
	aim3(Vector3(0, 0, 20))
	pull()
	ui.right.low = false
	var to_face := last("feature.add")
	check(to_face.has("to_face") and to_face.has("to_body") and not to_face.has("length") and not to_face.has("reversed"), "pad up to a face: %s" % [to_face])
	frames(2)
	ui.action("history")
	press_item(ui.table, "sizes:%d" % int(cad.get_state()["features"][-1]["id"]))
	press_item(ui.table, "size:length")
	type("12")
	check(last("feature.edit").get("length") == "12", "the history changes the face to a length")
	ui.table.visible = false
	cad.exec({"cmd": "feature.delete", "feature": int(cad.get_state()["features"][-1]["id"])})
	cad.doc["bodies"].erase(cad.doc["bodies"].keys()[-1])
	open_sketch()
	cad.exec({"cmd": "sketch.add", "kind": "point", "points": [[20, 10]]})
	cad.exec({"cmd": "sketch.add", "kind": "point", "points": [[-20, 10]]})
	ui.sketch.action("project")
	ui.view.finish()
	aim3(Vector3(0, -20, 20))
	check(ui.sketch._edge != null, "a model edge is below the pointer in a sketch")
	pull()
	check(last("sketch.project").has("edges"), "copy a model edge")
	ui.action("finish_sketch")
	frames(2)
	ui.action("hole")
	type("4")
	stick(Vector2(0, -1))
	ui.view.finish()
	ui.frame(3.0)
	await shot("hole")
	pull()
	check(last("feature.add").get("type") == "hole" and last("feature.add").get("through", false) and last("feature.add").get("head_diameter") == "(4) * 1.8", "hole: %s" % [last("feature.add")])
	side()
	ui.action("polar3d")
	frames()
	aim3(Vector3(0, 0, 45))
	pull()
	type("6")
	type("360")
	check(last("feature.add").get("type") == "polar" and last("feature.add").get("axis") == "Z", "round pattern: %s" % [last("feature.add")])
	ui.action("box")
	aim3(Vector3(60, 0, 0))
	pull()
	type("10")
	push("high")
	check(ui.part.tool == "select" and not ui.keypad.visible, "B in the number pad stops the command")
	ui.action("join")
	check(ui.part.tool == "join", "join starts")

func t_tables() -> void:
	ui.action("variables")
	frames(2)
	press_item(ui.table, "new")
	type("width")
	type("40")
	check(cad.doc["variables"].size() == 1 and cad.doc["variables"][0]["name"] == "width", "new variable")
	press_item(ui.table, "value:width")
	type("55")
	press_item(ui.table, "name:width")
	type("breadth")
	check(cad.doc["variables"][0]["name"] == "breadth" and cad.doc["variables"][0]["value"] == 55.0, "change and rename a variable")
	for i in 9:
		cad.exec({"cmd": "var.set", "name": "v%d" % i, "expr": "breadth/%d" % (i + 2)})
	frames(2)
	await shot("variables")
	aim(ui.table.global_position)
	stick(Vector2(0, -1))
	check(ui.table.top == 1, "the thumbstick moves the list")
	press_item(ui.table, "close")
	check(not ui.table.visible, "close")
	ui.action("files")
	frames(2)
	await shot("files")
	press_item(ui.table, "exports")
	frames(2)
	await shot("exports")
	press_item(ui.table, "export:3mf")
	check(str(last("export").get("path", "")).ends_with(".3mf"), "make a 3MF file")
	open_sketch()
	cad.exec({"cmd": "sketch.close"})
	open_sketch()
	cad.exec({"cmd": "sketch.close"})
	ui.action("history")
	frames(2)
	await shot("history")
	var id: int = cad.doc["features"][0]["id"]
	press_item(ui.table, "down:%d" % id)
	check(last("feature.move").get("before", -1) == 0 and last("feature.move")["feature"] == id, "move a feature")
	cad.exec({"cmd": "feature.add", "type": "box", "x": "10", "y": "20", "z": "30"})
	cad.exec({"cmd": "feature.add", "type": "pad", "sketch": id, "length": "5"})
	frames(2)
	var box: int = cad.doc["features"][-2]["id"]
	var pad: int = cad.doc["features"][-1]["id"]
	press_item(ui.table, "sizes:%d" % box)
	press_item(ui.table, "size:y")
	type("25")
	check(last("feature.edit").get("y") == "25" and last("feature.edit")["feature"] == box, "change the second size of a box")
	await shot("feature")
	press_item(ui.table, "history")
	press_item(ui.table, "sizes:%d" % pad)
	press_item(ui.table, "option:symmetric")
	check(last("feature.edit").get("symmetric", false), "change an option")
	press_item(ui.table, "copy:polar3d")
	check(ui.part.sources == ([pad] as Array[int]) and ui.part.tool == "polar3d", "pattern of one feature")
	side()
	aim3(Vector3(0, 0, 45))
	pull()
	type("3")
	type("360")
	check(last("feature.add").get("source") == pad, "the pattern has its source")
	ui.action("far_sketch")
	side()
	aim3(Vector3(20, -20, 0))
	pull()
	type("15")
	check(last("sketch.begin").get("offset") == "15", "sketch at a distance: %s" % [last("sketch.begin")])
	cad.exec({"cmd": "sketch.close"})
	ui.action("cone")
	aim3(Vector3(20, -20, 0))
	pull()
	type("10")
	type("5")
	type("20")
	check(last("feature.add").get("type") == "cone" and last("feature.add").get("radius2") == "5", "cone")
	ui.action("history")
	frames(2)
	press_item(ui.table, "edit:%d" % id)
	check(ui.active == id and not ui.table.visible, "open a sketch from the history")
	ui.action("help")
	frames(2)
	await shot("help")
	press_item(ui.help, "about")
	await shot("about")
	press_item(ui.help, "licenses")
	check(ui.help.files().has("LGPL-2.1.txt"), "license files")
	press_item(ui.help, "next")
	ui.help.go("LGPL-2.1.txt")
	frames(2)
	press_item(ui.help, "next")
	await shot("license")
	check(ui.help.part == 1 and ui.help._lines.size() > 400, "read a license, %d lines" % ui.help._lines.size())
	press_item(ui.help, "controls")
	press_item(ui.help, "swap")
	check(ui.main == ui.left, "change the drawing hand")

func t_voice() -> void:
	open_sketch()
	for w: String in ["line", "circle", "three point circle", "three point arc", "tangent", "box", "spline", "finish sketch"]:
		check(Actions.LIST.has(Actions.phrases(true).get(w, "")), "sketch word " + w)
	for w: String in ["extrude", "pocket", "revolve", "sweep", "mirror", "round pattern", "fillet", "new sketch"]:
		check(ui.PartEditor.STEPS.has(Actions.phrases(false).get(w, "")), "part word " + w)
	ui.spoken._on_voice("command", "circle twenty", {"id": "circle", "name": "", "expr": "20"})
	check(ui.sketch.tool == "circle", "a word starts a tool")
	click2(Vector2(10, 10))
	check(cons("diameter").size() == 1 and geos().size() == 1, "the spoken size makes the circle")
	ui.spoken._on_voice("command", "line", {"id": "line", "name": "", "expr": ""})
	ui.spoken._on_voice("command", "line", {"id": "line", "name": "", "expr": ""})
	check(ui.sketch.tool == "line", "line, line")
	ui.spoken._on_voice("command", "set width to forty", {"id": "var.set", "name": "width", "expr": "40"})
	check(cad.doc["variables"].is_empty() and ui.keypad.visible and ui.keypad.text == "40", "the app shows a spoken variable first")
	ui.spoken._on_voice("command", "cancel", {"id": "cancel", "name": "", "expr": ""})
	check(cad.doc["variables"].is_empty() and not ui.keypad.visible, "cancel a spoken variable")
	ui.spoken._on_voice("command", "set width to forty", {"id": "var.set", "name": "width", "expr": "40"})
	await shot("spoken_variable")
	ui.spoken._on_voice("command", "okay", {"id": "ok", "name": "", "expr": ""})
	check(cad.doc["variables"].size() == 1, "accept a spoken variable")
	ui.spoken._on_voice("command", "finish", {"id": "finish_sketch", "name": "", "expr": ""})
	ui.spoken._on_voice("command", "extrude ten", {"id": "pad", "name": "", "expr": "10 mm"})
	check(last("feature.add").get("length") == "10 mm", "extrude ten")
	ui.spoken._on_voice("command", "hello", {"id": "", "name": "", "expr": ""})
	check(ui._toast_bad, "an unknown word gives a message")

	# The microphone button.
	ui.queue_free()
	await process_frame
	var v := FakeVoice.new()
	root.add_child(v)
	ui = load("res://vr/vr_root.tscn").instantiate()
	ui.simulated = true
	root.add_child(ui)
	ui.set_process(false)
	ui.head = Transform3D(Basis.looking_at(Vector3(0, -0.28, -0.65)), Vector3(0, 1.5, 0))
	ui.setup(cad, v)
	frames(2)
	check(not v.auto_stop, "a pause does not stop the microphone")
	ui.left.trigger = 1.0
	frames()
	check(v.mode == "command" and ui._toast != "Speak now.", "wait for the microphone")
	v.listening_changed.emit(true)
	v.level.emit(0.6)
	frames(400)
	check(ui._toast == "Speak now." and ui._bar.visible and ui._toast_t > 0.0, "the message stays while the user speaks")
	await shot("speak")
	ui.left.trigger = 0.0
	frames()
	v.listening_changed.emit(false)
	frames()
	check(v.mode == "" and not ui._bar.visible, "release stops the microphone")
	v.reason = "The voice model is not ready."
	ui.left.trigger = 1.0
	frames()
	check(ui._toast == v.reason and ui._toast_bad, "the user sees the reason")
	ui.left.trigger = 0.0
	frames()
	v.queue_free()
	ui.voice = null
	ui.help.go("voice")
	ui._place_panel(ui.help, 0.6, 0.0, -0.08)
	frames(2)
	await shot("voice_help")

class FakeVoice extends Node:
	signal listening_changed(on: bool)
	signal level(v: float)
	@warning_ignore("unused_signal")
	signal partial(t: String)
	@warning_ignore("unused_signal")
	signal result(mode: String, t: String, v: Variant)
	signal failed(t: String)
	var auto_stop := true
	var mode := ""
	var reason := ""
	func is_available() -> bool:
		return reason == ""
	func start_listening(m: String) -> void:
		mode = m
		if reason != "":
			failed.emit(reason)
	func stop_listening() -> void:
		mode = ""

## Random input. The interface must not stop, and each error is visible in the output.
func t_robust() -> void:
	var rng := RandomNumberGenerator.new()
	rng.seed = 7
	open_sketch()
	var ids := Actions.LIST.keys()
	for i in 4000:
		match rng.randi() % 9:
			0, 1, 2:
				aim(Vector3(rng.randf_range(-0.3, 0.3), rng.randf_range(0.8, 1.5), -0.65))
			3, 4:
				pull()
			5:
				if rng.randf() < 0.5:
					ui.action(ids[rng.randi() % ids.size()])
			6:
				push(["low", "high", "click"][rng.randi() % 3], ui.right if rng.randf() < 0.6 else ui.left)
			7:
				stick(Vector2.from_angle(rng.randf() * TAU))
			8:
				if ui.keypad.visible:
					ui.keypad.enter("%d" % rng.randi_range(1, 50), true)
					ui.keypad.key("ok")
				elif ui.table.visible and rng.randf() < 0.5:
					ui.table.visible = false
	check(true, "random input")
	# Time of one frame with a large sketch.
	await make()
	open_sketch()
	for i in 40:
		cad.exec({"cmd": "sketch.add", "kind": "rect" if i % 2 else "circle", "points": [[i * 5 - 100, -40], [i * 5 - 96, -30 + i]]})
	aim2(Vector2(3, 3))
	var t := Time.get_ticks_usec()
	for i in 200:
		aim2(Vector2(i * 0.3, 3))
	print("One frame with %d elements: %.2f ms on this computer" % [geos().size(), (Time.get_ticks_usec() - t) / 200000.0])

## The rules for text in docs/INTERFACE.md: 16 points or more, and a contrast of 4.5 or more.
## A dimension in the middle of the sketch always goes to the same side, also if a deleted line was above it or below it.
func t_dimension_side() -> void:
	var at: Array[Vector2] = []
	for y: float in [-30.0, 30.0]:
		var v: Node3D = load("res://vr/sketch_view.gd").new()
		root.add_child(v)
		var line := {"id": 1, "type": "line", "line": [[0, 0], [40, 0]]}
		var other := {"id": 2, "type": "line", "line": [[0, y], [40, y]]}
		var k := {"id": 5, "type": "distance", "a": {"geo": 1, "pos": 0}, "value": 40.0}
		for all: Array in [[line, other], [line]]:
			v.load_sketch({"geos": all, "constraints": [k]})
			v.rebuild(1.0, [], false, true)
			at.append(v.tags[0]["p"])
		v.queue_free()
	check(at[0].y * at[2].y < 0.0, "the dimension is on the outer side: %s" % [at])
	check(at[1] == at[3], "the dimension in the middle has one side: %s" % [at])

func text_sizes() -> void:
	var P: GDScript = load("res://vr/hand_panel.gd")
	var widest: Array = []   # Five of the widest names of each mode are in "My tools", with two usual tools. Seven of the widest names can have 15 points.
	for w: Array in [Actions.WHEEL_SKETCH, Actions.WHEEL_PART, ui.scan.WHEEL, ui.clay.WHEEL, ui.mesh.WHEEL]:
		var ids := Actions.leaves(w)
		for id: String in ids:
			for l: String in ui.wheel.name_lines(Actions.label(id)):
				check(ui.wheel._width(l, 20) <= 148.0, "%s is not too wide for the wheel" % Actions.label(id))
		ids.sort_custom(func(a: String, b: String) -> bool: return ui.wheel._width(Actions.label(a), 16) > ui.wheel._width(Actions.label(b), 16))
		widest.append((ids.slice(0, 5) + ids.slice(-2)).map(func(t: String) -> Dictionary: return {"id": t, "dim": false, "favorite": false}))
	for tools: Array in [["perpendicular", "make_variable", "horizontal", "dimension", "same_point", "symmetric", "invert_selection"],
			["sketch_at_distance", "taper", "move_faces", "remove_faces", "support_faces", "print_face", "material"],
			["box"], [], []]:
		var p: Node3D = P.new()
		root.add_child(p)
		var fits: Array[String] = []
		fits.assign(tools.filter(func(t: String) -> bool: return Actions.LIST.has(t)))
		p.show_state("Text", false, fits, {}, [], widest.pop_back())
		var end := 0.0
		var top := -1.0
		for it: Dictionary in p.items:
			if not it.has("icon"):
				continue
			var r: Rect2 = it["rect"]
			end = end if r.position.y == top else 0.0
			top = r.position.y
			check(int(it["size"]) >= P.SMALL, "%s has %d points" % [it["text"], it["size"]])
			check(r.position.x >= end and r.end.x <= p.size_px.x - 8.0, "%s is in its row: %s" % [it["text"], r])
			for l: String in it["lines"]:
				check(p._width(l, it["size"]) <= r.size.x - 4.0, "%s is not too wide" % l)
			end = r.end.x
		p.queue_free()
	for c: Array in [[U.C_TEXT, U.C_PANEL], [U.C_TEXT, U.C_KEY], [U.C_TEXT, U.C_ON], [U.C_TEXT, Color("20734a")], [U.C_TEXT, Color("4a3340")], [U.C_TEXT, Color("6b4a10")],
			[U.C_DIM, U.C_PANEL], [U.C_DIM, U.C_KEY], [U.C_BAD, U.C_PANEL], [U.C_BAD, U.C_KEY], [Color("10151d"), U.C_ACCENT], [U.C_TEXT, Color("5a4a1c")], [U.C_TEXT, Color("26313f")]]:
		var a: float = c[0].srgb_to_linear().get_luminance() + 0.05
		var b: float = c[1].srgb_to_linear().get_luminance() + 0.05
		check(maxf(a, b) / minf(a, b) >= 4.5, "contrast of %s on %s: %.1f" % [c[0].to_html(false), c[1].to_html(false), maxf(a, b) / minf(a, b)])
