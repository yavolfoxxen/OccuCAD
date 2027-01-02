# SPDX-License-Identifier: LGPL-2.1-or-later
## The tools of more_tools.gd, and the places of all clay tools on the wheel. This test calls the functions and has no hands.
## Run: godot --headless --path app -s sculpt/test/clay_tools_test.gd
extends SceneTree

const Base := preload("clay_mask_test.gd")
const Editor := preload("res://sculpt/sculpt_editor.gd")

var fails := 0
var ui: Base.Ui
var e: Object

func check(ok: bool, text: String) -> void:
	if not ok:
		fails += 1
		printerr("FAIL ", text)

func wait() -> void:
	for i in 3:
		e.node.call("wait")
	e._read()

func volume(faces: PackedVector3Array) -> float:   # Godot has the corners clockwise.
	var v := 0.0
	for i in range(0, faces.size(), 3):
		v -= faces[i].dot(faces[i + 1].cross(faces[i + 2])) / 6.0
	return v

func size() -> Vector3:
	return (e.node.call("get_state")["box"] as AABB).size

func stroke(tool: String, at: Vector3, r: float, more := {}) -> void:
	var c: Dictionary = e.more.fields({"cmd": "stroke.begin", "tool": tool})
	c.merge(more, true)
	check(e.node.call("exec", c)["ok"], "start of %s" % tool)
	for i in 10:
		e.node.call("exec", {"cmd": "stroke.move", "pose": Transform3D(Basis.IDENTITY, at + Vector3(0, i * 0.5, 0)), "radius": r, "strength": 0.05})
	e.node.call("exec", {"cmd": "stroke.end"})
	wait()

func leaves(l: Array) -> Array:
	var out := []
	for i: Variant in l:
		if i is Array:
			check(i[2].size() <= 8 and Editor.LIST.has(i[1]), "the group %s" % i[0])
			out.append_array(leaves(i[2]))
		elif i != "":
			out.append(i)
	return out

func _initialize() -> void:
	run.call_deferred()

func run() -> void:
	# Each tool has one place on the wheel.
	var all := leaves(Editor.WHEEL)
	all.sort()
	var names := Editor.LIST.keys()
	names.sort()
	check(all == names, "the wheel has each tool one time")
	var phrases := Editor.phrases()
	for p: String in ["build up", "carve", "line of clay", "repeat around an axis", "shell from the mask", "divide clay"]:
		check(phrases.has(p), "the words: " + p)
	# The basic shapes are closed, and their size is 2.
	for s: String in Editor.More.SHAPES:
		var f := Editor.More.faces(s)
		var want: float = {"Cone": PI * 0.49 * 2.0 / 3.0, "Ring": TAU * 0.72 * PI * 0.28 * 0.28, "Capsule": PI * 0.45 * 0.45 * 1.1 + 4.0 / 3.0 * PI * pow(0.45, 3.0), "Half ball": TAU / 3.0}[s]
		check(absf(volume(f) / want - 1.0) < 0.03, "volume of %s: %f, %f" % [s, volume(f), want])
		var edges := {}
		for i in range(0, f.size(), 3):
			for k in 3:
				var a := f[i + k].snappedf(0.0001)
				var b := f[i + (k + 1) % 3].snappedf(0.0001)
				edges[[a, b]] = edges.get([a, b], 0) + 1
				edges[[b, a]] = edges.get([b, a], 0) - 1
		check(edges.values().all(func(n: int) -> bool: return n == 0), "%s is closed" % s)
	ui = Base.Ui.new()
	ui.cad = ClassDB.instantiate("VrCad")
	ui.model = Node3D.new()
	root.add_child(ui)
	for n: Node in [ui.cad, ui.model, ui.table]:
		ui.add_child(n)
	e = Editor.new()
	e.stamps_path = OS.get_cache_dir().path_join("tools_test_%d.dat" % OS.get_process_id())
	e.ui = ui
	ui.editor = e
	e._new(1.0)
	e.node.call("exec", {"cmd": "ball", "center": Vector3.ZERO, "radius": 30.0})
	e.node.call("wait")
	e._enter()
	wait()
	# The brushes
	for i: String in ["clay_build", "clay_scrape", "clay_nudge", "clay_texture"]:
		e.action(i)
		check(e.tool == i and "Hold the trigger" in e.prompt() and e.labels("A").size() >= 4, "the tool %s: %s" % [i, e.prompt()])
		var was := int(e.state["version"])
		stroke(Editor.BRUSH[i][0], Vector3(30, 0, 0), 12.0)
		check(int(e.state["version"]) > was, "%s changes the clay" % i)
		e.undo()
		wait()
	for i: String in ["say_carve", "say_fill", "say_sharpen"]:
		e.action(i)
		check(e.reverse and e.BRUSH.has(e.tool), i)
	e.action("clay_pattern")
	check(ui.buttons.size() == 5, "five patterns")
	(ui.buttons[1][1] as Callable).call()
	check(e.tool == "clay_texture" and e.more.pattern == "scales", "a pattern")
	e.radius = 0.002
	e.more.fields({"tool": "texture"})
	check(ui.bad and "too small" in ui.said, "a pattern that is too small: " + ui.said)
	e.radius = 0.02
	# A line, also with many places
	e.action("clay_line")
	check("start of the line" in e.prompt(), "the tool line: " + e.prompt())
	e.more.put_line(Transform3D(Basis.IDENTITY, Vector3(28, 0, 0)), 6.0, Transform3D(Basis.IDENTITY, Vector3(80, 0, 0)), 3.0)
	wait()
	check(absf(size().x - 113.0) < 1.5, "the length of the line: %s" % size())
	e.undo()
	wait()
	ui.answer = "4"
	e.action("clay_around")
	check(e.more.around == 4 and e.more.axis == Vector2.ZERO, "four places")
	e.more.put_line(Transform3D(Basis.IDENTITY, Vector3(28, 0, 0)), 6.0, Transform3D(Basis.IDENTITY, Vector3(80, 0, 0)), 3.0)
	wait()
	check(absf(size().x - 166.0) < 2.0 and absf(size().y - 166.0) < 2.0, "four lines: %s" % size())
	e.undo()
	wait()
	check(absf(size().x - 60.0) < 1.5, "four lines are one step: %s" % size())
	(func() -> void:
		e.action("clay_tip")
		(ui.buttons[4][1] as Callable).call()).call()
	check(e.tip == e.STAMP and e.more.shape["name"] == "Ring" and e.stamps.is_empty() and "stamp" in e.prompt(), "a basic shape is the tip")
	e.put_stamp(Transform3D(Basis.from_scale(Vector3.ONE * 8.0), Vector3(50, 0, 0)))
	wait()
	check(absf(size().x - 116.0) < 1.5 and absf(size().y - 116.0) < 1.5, "four rings: %s" % size())
	e.undo()
	e._set_tip(0)
	check(e.more.shape.is_empty(), "the ball again")
	e.action("clay_around")
	check(e.more.around == 1, "one place")
	e.action("clay_steady")
	e._stroke = true
	e.more._at = null
	e.more.follow(Transform3D.IDENTITY, 0.014)
	var p: Transform3D = e.more.follow(Transform3D(Basis.IDENTITY, Vector3(10, 0, 0)), 0.014)
	check(p.origin.x > 0.1 and p.origin.x < 3.0, "the steady brush comes later: %s" % p.origin)
	e._stroke = false
	check(e.more.follow(Transform3D(Basis.IDENTITY, Vector3(10, 0, 0)), 0.014).origin.x == 10.0, "without a stroke, the brush is at the hand")
	e.action("clay_steady")
	# Bend, twist, taper, stretch
	ui.answer = "1.5"
	e.action("clay_stretch")
	check(ui.buttons.size() == 3, "three directions")
	(ui.buttons[2][1] as Callable).call()
	wait()
	check(absf(size().z - 90.0) < 1.5 and absf(size().x - 60.0) < 1.5, "stretch: %s" % size())
	ui.answer = "-60"
	var before := int(e.state["version"])
	e.action("clay_bend")
	(ui.buttons[2][1] as Callable).call()
	wait()
	check(int(e.state["version"]) > before and size().z > 90.5, "bend: %s %s" % [size(), ui.said])
	e.action("clay_taper")
	(ui.buttons[2][1] as Callable).call()
	check(ui.bad and "more than 0" in ui.said, "a factor below 0: " + ui.said)
	e.undo()
	e.undo()
	wait()
	check(absf(size().z - 60.0) < 1.5, "undo: %s" % size())
	# The mask: pose, shell
	e.action("clay_pose")
	check(ui.bad and "Mask" in ui.said and e.tool != "clay_pose", "pose without a mask: " + ui.said)
	stroke("mask", Vector3(0, 0, -30), 30.0)
	e.action("clay_mask_soft")
	e.action("clay_mask_shrink")
	wait()
	check(e.state["mask"], "the clay has a mask")
	e.action("clay_pose")
	check("follows your hand" in e.prompt(), "the tool pose: " + e.prompt())
	var got := {}
	e.node.connect("finished", func(c: String, r: Dictionary) -> void: got[c] = r)
	e.node.call("exec", {"cmd": "free", "most": 2000})
	wait()
	check(got["free"]["ok"] and got["free"].has("mesh") and e.more._ghost != null and e.more._ghost.mesh != null, "the free clay")
	e.node.call("exec", {"cmd": "pose", "transform": Transform3D(Basis.IDENTITY, Vector3(0, 0, 20))})
	wait()
	check(absf(size().z - 80.0) < 2.0, "pose: %s" % size())
	ui.answer = "3"
	e.action("clay_shell")
	wait()
	check(ui.cad.get_state()["sculptures"].size() == 1 and "new sculpture" in ui.said, "the shell is a new sculpture: " + ui.said)
	check(e.active and e.id == 0, "the user continues with the first clay")
	# Divide
	e.action("clay_mask_clear")
	e.action("clay_divide")
	check("new sculpture" in e.prompt(), "the tool divide: " + e.prompt())
	var high := size().z
	e.node.call("exec", {"cmd": "divide", "point": Vector3.ZERO, "normal": Vector3(0, 0, 1), "path": e.more._file()})
	wait()
	var l: Array = ui.cad.get_state()["sculptures"]
	check(l.size() == 2 and absf(size().z - 30.0) < 1.5, "the clay is divided: %s" % size())
	var n: Node = e.views[int(l[1]["id"])]["node"]
	n.call("wait")
	check(absf((n.call("get_state")["box"] as AABB).size.z + 30.0 - high) < 2.0, "the other part")
	e.node.call("exec", {"cmd": "divide", "point": Vector3(0, 0, 500), "normal": Vector3(0, 0, 1), "path": e.more._file()})
	wait()
	check(ui.bad and "does not cut" in ui.said and ui.cad.get_state()["sculptures"].size() == 2, "a plane beside the clay: " + ui.said)
	e.finish()
	check(not e.active and ui.cad.get_state()["sculptures"].size() == 3 and e.more._ghost == null, "the part has three sculptures")
	var weak: WeakRef = weakref(e)
	ui.editor = null
	e.node = null
	e = null
	check(weak.get_ref() == null, "the editor is free")
	print("clay_tools_test: ", "OK" if fails == 0 else "%d failures" % fails)
	quit(1 if fails > 0 else 0)
